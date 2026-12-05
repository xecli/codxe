#include "pch.h"
#include "log.h"
#include "../version.h"

// This file alone reaches the kernel's DbgPrint (in PrintDebugLines); its own messages are queued like any other.
#undef DbgPrint

namespace codxe_log
{
namespace
{
const char LOG_PATH[] = "codxe:\\codxe.log";
const char PREVIOUS_PATH[] = "codxe:\\codxe.prev.log";
const char CLEAN_EXIT[] = "clean exit";
// Per launch. Past the soft cap the periodic profiler lines ("[DevTools]") are left out of the file, so the planner,
// load and warning lines of a long session still reach it; at the hard cap one line says so and file writes stop.
const DWORD FILE_SOFT_CAP = 512u * 1024u;
const DWORD FILE_CAP = 2u * 1024u * 1024u;
const char PERIODIC_TAG[] = "[DevTools]";
const DWORD RING_SIZE = 64u * 1024u;
const DWORD DRAIN_CHUNK = 4u * 1024u; // the writer takes this much of the ring at a time
const DWORD TICK_MS = 500u;  // the writer looks for lines and flush requests this often
const DWORD WRITE_MS = 2000u; // and writes buffered lines at least this often
const DWORD FLUSH_MS = 5000u;
const DWORD STOP_WAIT_MS = 2000u;  // how long Stop waits at title exit
const DWORD START_WAIT_MS = 5000u; // how long Start waits for the previous launch's writer
const NTSTATUS WAIT_TIMEOUT_STATUS = 0x102;

CRITICAL_SECTION g_lock;
char g_ring[RING_SIZE];
DWORD g_head = 0;    // next byte to write into the ring
DWORD g_used = 0;    // bytes in the ring
volatile LONG g_dropped = 0; // lines that did not fit or found the lock busy
bool g_started = false;
bool g_lockReady = false; // the lock is set up once and kept: a late Line may still take it after Stop
volatile LONG g_stop = 0;
volatile LONG g_busy = 0;
volatile LONG g_flushWanted = 0;
// FlushNow: the number of the last request, and the last request the writer has put on disk.
volatile LONG g_flushRequest = 0, g_flushServed = 0;
// The plugin is a system DLL: it loads and unloads on system threads, and the file handle it opens there belongs to
// the system process. The writer is a system thread too (a title thread could not use that handle), woken by a
// kernel event and a flag rather than by handles.
HANDLE g_file = INVALID_HANDLE_VALUE;
KEVENT g_stopEvent;
PVOID g_thread = nullptr;
DWORD g_startTick = 0;

// Time since Start as seconds and milliseconds. Whole numbers only: the CRT's floating-point formatting allocates from
// the plugin heap, and a title thread killed inside that allocation at a title exit left the heap lock held, so the
// teardown and the writer waited on it for ever.
unsigned long Seconds()
{
    return (GetTickCount() - g_startTick) / 1000u;
}
unsigned long Millis()
{
    return (GetTickCount() - g_startTick) % 1000u;
}
DWORD g_written = 0;
bool g_capped = false;

// A line that reports something going wrong is flushed promptly, so it survives a crash shortly after.
bool Urgent(char level, const char *text)
{
    if (level == 'E' || level == 'W')
        return true;
    static const char *const words[] = {"refused", "failed", "error", "disabled", "not found", "cannot", "unexpected"};
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        if (strstr(text, words[i]))
            return true;
    return false;
}

// The text the debug link shows starts with "[codxe]"; the file keeps the rest of the tags.
const char *WithoutProduct(const char *text)
{
    return strncmp(text, "[codxe]", 7) == 0 ? text + 7 : text;
}

// Game threads must never wait on the writer: a low-priority writer that lost the CPU while holding the lock froze the
// game, whose thread waited here. Try a while, then drop the line (it is counted and reported as dropped).
bool TryLock()
{
    for (int i = 0; i < 64; ++i)
    {
        if (RtlTryEnterCriticalSection(&g_lock))
            return true;
        YieldProcessor();
    }
    return false;
}

void Push(const char *bytes, DWORD size)
{
    if (!TryLock())
    {
        InterlockedIncrement(&g_dropped);
        return;
    }
    if (g_used + size > RING_SIZE)
    {
        InterlockedIncrement(&g_dropped);
        LeaveCriticalSection(&g_lock);
        return;
    }
    for (DWORD i = 0; i < size; ++i)
        g_ring[(g_head + i) % RING_SIZE] = bytes[i];
    g_head = (g_head + size) % RING_SIZE;
    g_used += size;
    LeaveCriticalSection(&g_lock);
}

void WriteRaw(const char *bytes, DWORD size);

// True when line [p, p + n) holds the periodic tag.
bool PeriodicLine(const char *p, DWORD n)
{
    const DWORD tag = sizeof(PERIODIC_TAG) - 1u;
    for (DWORD i = 0; i + tag <= n; ++i)
        if (!std::memcmp(p + i, PERIODIC_TAG, tag))
            return true;
    return false;
}

// Past the soft cap: writes the chunk's lines without the periodic ones (one note the first time).
void WriteFiltered(const char *bytes, DWORD size)
{
    static bool noted = false;
    if (!noted)
    {
        static const char note[] =
            "-------- I [Log] soft size limit reached; periodic [DevTools] lines go to the debug link only\r\n";
        noted = true;
        WriteRaw(note, sizeof(note) - 1);
    }
    for (DWORD at = 0; at < size;)
    {
        DWORD stop = at;
        while (stop < size && bytes[stop] != '\n')
            ++stop;
        const DWORD n = (stop < size ? stop + 1u : stop) - at;
        if (!PeriodicLine(bytes + at, n))
            WriteRaw(bytes + at, n);
        at += n;
    }
}

void WriteRaw(const char *bytes, DWORD size)
{
    if (g_file == INVALID_HANDLE_VALUE || g_capped || !size)
        return;
    if (g_written + size > FILE_CAP)
    {
        static const char cap[] = "-------- I [Log] log size limit reached; further lines go to the debug link only\r\n";
        DWORD done = 0;
        WriteFile(g_file, cap, sizeof(cap) - 1, &done, nullptr);
        g_capped = true;
        return;
    }
    DWORD done = 0;
    if (WriteFile(g_file, bytes, size, &done, nullptr))
        g_written += done;
}

// Moves what is in the ring to the file. Only the writer thread (and Stop, after the writer has ended) calls this.
void Drain()
{
    // In pieces of whole lines (the ring only ever holds whole lines), so the copy outside the lock stays small: the
    // image is resident system memory.
    static char chunk[DRAIN_CHUNK];
    LONG dropped = 0;
    for (;;)
    {
        EnterCriticalSection(&g_lock);
        const DWORD tail = (g_head + RING_SIZE - g_used) % RING_SIZE;
        DWORD size = g_used < DRAIN_CHUNK ? g_used : DRAIN_CHUNK;
        for (DWORD i = 0; i < size; ++i)
            chunk[i] = g_ring[(tail + i) % RING_SIZE];
        if (size < g_used)
        {
            DWORD whole = size;
            while (whole && chunk[whole - 1] != '\n')
                --whole;
            if (whole)
                size = whole;
        }
        g_used -= size;
        const bool last = g_used == 0;
        if (last)
            dropped = InterlockedExchange(&g_dropped, 0);
        LeaveCriticalSection(&g_lock);

        if (g_written >= FILE_SOFT_CAP)
            WriteFiltered(chunk, size);
        else
            WriteRaw(chunk, size);
        if (last)
            break;
    }
    if (dropped)
    {
        char line[96];
        const int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%04lu.%03lu W [Log] dropped %ld line(s): the buffer was full\r\n",
                                  Seconds(), Millis(), dropped);
        if (n > 0)
            WriteRaw(line, static_cast<DWORD>(n));
    }
}

DWORD WINAPI Writer(void *)
{
    // Normal priority: it only holds the lock for a copy, and must not lose the CPU for long while it does.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    DWORD lastWrite = GetTickCount(), lastFlush = lastWrite;
    bool pending = false;
    for (;;)
    {
        LARGE_INTEGER timeout;
        timeout.QuadPart = -static_cast<LONGLONG>(TICK_MS) * 10000;
        const bool stop = KeWaitForSingleObject(&g_stopEvent, Executive, KernelMode, FALSE, &timeout) != WAIT_TIMEOUT_STATUS;
        if (stop)
            break;
        // Read before the lines are taken: every line logged before this request is in the ring by now.
        const LONG request = g_flushRequest;
        const bool flush = InterlockedExchange(&g_flushWanted, 0) != 0 || request != g_flushServed;
        if (g_busy && !flush)
            continue;
        if (g_used && (flush || GetTickCount() - lastWrite >= WRITE_MS))
        {
            Drain();
            lastWrite = GetTickCount();
            pending = true;
        }
        if (pending && (flush || GetTickCount() - lastFlush >= FLUSH_MS))
        {
            FlushFileBuffers(g_file);
            lastFlush = GetTickCount();
            pending = false;
        }
        InterlockedExchange(&g_flushServed, request);
    }
    // Stop: the rest of the lines, then the clean exit line, then close. That line is written here, past the ring and
    // the size limit, so it is the last line whenever the plugin was taken down in order (the next launch reads it).
    Drain();
    char line[64];
    const int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%04lu.%03lu I [Log] %s\r\n",
                              Seconds(), Millis(), CLEAN_EXIT);
    DWORD done = 0;
    if (n > 0)
        WriteFile(g_file, line, static_cast<DWORD>(n), &done, nullptr);
    FlushFileBuffers(g_file);
    CloseHandle(g_file);
    g_file = INVALID_HANDLE_VALUE;
    return 0;
}

// The last line of the previous log, when it does not report a clean exit. Empty when it did, or there is none.
void PreviousUncleanEnd(char *out, size_t capacity)
{
    out[0] = '\0';
    HANDLE file = CreateFileA(LOG_PATH, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    char tail[512] = {};
    const DWORD size = GetFileSize(file, nullptr);
    DWORD read = 0;
    if (size != INVALID_FILE_SIZE && size > 0)
    {
        SetFilePointer(file, size > sizeof(tail) - 1 ? static_cast<LONG>(size - (sizeof(tail) - 1)) : 0, nullptr, FILE_BEGIN);
        ReadFile(file, tail, sizeof(tail) - 1, &read, nullptr);
    }
    CloseHandle(file);
    if (!read)
        return;
    tail[read] = '\0';
    // The last non-empty line.
    int end = static_cast<int>(read);
    while (end > 0 && (tail[end - 1] == '\r' || tail[end - 1] == '\n'))
        tail[--end] = '\0';
    int start = end;
    while (start > 0 && tail[start - 1] != '\n')
        --start;
    if (strstr(tail + start, CLEAN_EXIT))
        return;
    strncpy_s(out, capacity, tail + start, _TRUNCATE);
}
} // namespace

// ---- Debug link ----
// A fixed queue of lines: any thread puts a line in with interlocked operations only (no lock, no kernel call), and
// one system thread prints them with the kernel's DbgPrint. A plugin that hooks debug output may hold that thread for
// as long as it likes; the queue then fills and further lines are dropped and counted.
namespace
{
const DWORD DEBUG_SLOTS = 128u;
const DWORD DEBUG_TEXT = 512u; // the kernel's own DbgPrint buffer size
const DWORD DEBUG_TICK_MS = 25u;
const DWORD DEBUG_STALL_TICKS = 40u; // a slot taken but not filled for this long (1 s) is given up

struct DebugSlot
{
    volatile LONG state; // Filling(ticket) or Ready(ticket) of the line it holds
    char text[DEBUG_TEXT];
};
DebugSlot g_debugSlots[DEBUG_SLOTS];
volatile LONG g_debugNext = 0;    // ticket of the next line to queue
volatile LONG g_debugPrinted = 0; // ticket of the next line to print; only the debug-link thread advances it
volatile LONG g_debugDropped = 0;
volatile LONG g_debugClosed = 0; // set when the thread is told to end: later lines are dropped
KEVENT g_debugStopEvent;
PVOID g_debugThread = nullptr;

LONG Filling(LONG ticket)
{
    return static_cast<LONG>((static_cast<DWORD>(ticket) << 2) | 1u);
}
LONG Ready(LONG ticket)
{
    return static_cast<LONG>((static_cast<DWORD>(ticket) << 2) | 2u);
}

// Prints the queued lines in order. Only the debug-link thread calls this.
void PrintDebugLines(bool last)
{
    static DWORD stalled = 0;
    char text[DEBUG_TEXT];
    for (;;)
    {
        const LONG ticket = g_debugPrinted;
        if (ticket == g_debugNext)
            break;
        DebugSlot &slot = g_debugSlots[static_cast<DWORD>(ticket) % DEBUG_SLOTS];
        if (slot.state != Ready(ticket))
        {
            // Taken but not filled yet, normally for a few instructions. A thread that was ended at that point would
            // hold every later line back, so its slot is given up after a while.
            if (!last && ++stalled < DEBUG_STALL_TICKS)
                break;
            stalled = 0;
            InterlockedIncrement(&g_debugDropped);
            InterlockedIncrement(&g_debugPrinted);
            continue;
        }
        stalled = 0;
        memcpy(text, slot.text, DEBUG_TEXT);
        text[DEBUG_TEXT - 1] = '\0';
        InterlockedIncrement(&g_debugPrinted); // the slot may be taken again from here
        DbgPrint("%s", text);
    }
    const LONG dropped = InterlockedExchange(&g_debugDropped, 0);
    if (dropped)
    {
        char line[96];
        _snprintf_s(line, sizeof(line), _TRUNCATE, "[codxe][Log] debug link: dropped %ld line(s): the queue was full\n",
                    dropped);
        DbgPrint("%s", line);
        Line('W', line);
    }
}

DWORD WINAPI DebugLinkThread(void *)
{
    for (;;)
    {
        LARGE_INTEGER timeout;
        timeout.QuadPart = -static_cast<LONGLONG>(DEBUG_TICK_MS) * 10000;
        if (KeWaitForSingleObject(&g_debugStopEvent, Executive, KernelMode, FALSE, &timeout) != WAIT_TIMEOUT_STATUS)
            break;
        PrintDebugLines(false);
    }
    PrintDebugLines(true);
    return 0;
}

// Tells the debug-link thread to print what is queued and end, and waits for it: its code is about to be unloaded.
void StopDebugLink()
{
    InterlockedExchange(&g_debugClosed, 1);
    if (!g_debugThread)
        return;
    KeSetEvent(&g_debugStopEvent, 0, FALSE);
    KeWaitForSingleObject(g_debugThread, Executive, KernelMode, FALSE, nullptr);
    ObDereferenceObject(g_debugThread);
    g_debugThread = nullptr;
}
} // namespace

void StartDebugLink()
{
    if (g_debugThread)
        return;
    InterlockedExchange(&g_debugClosed, 0);
    KeInitializeEvent(&g_debugStopEvent, EventNotificationObject, FALSE);
    // Without the thread nothing is printed: lines queue until the queue is full and are then dropped.
    if (!NT_SUCCESS(ExCreateThread(&g_debugThread, 0, nullptr, nullptr, DebugLinkThread, nullptr,
                                   EX_CREATE_FLAG_SYSTEM | EX_CREATE_FLAG_RETURN_KTHREAD)))
        g_debugThread = nullptr;
}

void DebugLine(const char *text)
{
    if (!text)
        return;
    if (g_debugClosed)
    {
        InterlockedIncrement(&g_debugDropped);
        return;
    }
    LONG ticket = 0;
    for (int tries = 0;; ++tries)
    {
        ticket = g_debugNext;
        if (tries >= 64 || static_cast<DWORD>(ticket - g_debugPrinted) >= DEBUG_SLOTS)
        {
            InterlockedIncrement(&g_debugDropped);
            return;
        }
        if (InterlockedCompareExchange(&g_debugNext, ticket + 1, ticket) == ticket)
            break;
    }
    DebugSlot &slot = g_debugSlots[static_cast<DWORD>(ticket) % DEBUG_SLOTS];
    InterlockedExchange(&slot.state, Filling(ticket));
    DWORD i = 0;
    for (; i < DEBUG_TEXT - 1 && text[i]; ++i)
        slot.text[i] = text[i];
    slot.text[i] = '\0';
    // Fails only when the thread gave this slot up meanwhile; the line is then lost (and was counted).
    InterlockedCompareExchange(&slot.state, Ready(ticket), Filling(ticket));
}

static bool WaitForWriter(DWORD milliseconds)
{
    if (!g_thread)
        return true;
    LARGE_INTEGER timeout;
    timeout.QuadPart = -static_cast<LONGLONG>(milliseconds) * 10000;
    if (KeWaitForSingleObject(g_thread, Executive, KernelMode, FALSE,
                              milliseconds == INFINITE ? nullptr : &timeout) == WAIT_TIMEOUT_STATUS)
        return false;
    ObDereferenceObject(g_thread);
    g_thread = nullptr;
    return true;
}

bool Start(const char *product)
{
    if (g_started)
        return g_file != INVALID_HANDLE_VALUE;
    // The previous launch's writer may still be closing its file (see Stop). Its file and ring are reused below.
    if (!WaitForWriter(START_WAIT_MS))
    {
        CodxeDbgPrint("[codxe][Log] the previous log writer has not finished; no log file this launch\n");
        return false;
    }
    g_started = true;
    g_startTick = GetTickCount();
    if (!g_lockReady)
    {
        InitializeCriticalSection(&g_lock);
        g_lockReady = true;
    }
    // A plugin is built again for each title launch while the DLL stays loaded: every launch starts a fresh log.
    EnterCriticalSection(&g_lock);
    g_head = g_used = 0;
    g_dropped = 0;
    LeaveCriticalSection(&g_lock);
    g_written = 0;
    g_capped = false;
    InterlockedExchange(&g_busy, 0);
    InterlockedExchange(&g_flushWanted, 0);
    InterlockedExchange(&g_flushServed, g_flushRequest);
    InterlockedExchange(&g_stop, 0);

    char unclean[256];
    PreviousUncleanEnd(unclean, sizeof(unclean));
    DeleteFileA(PREVIOUS_PATH);
    MoveFileA(LOG_PATH, PREVIOUS_PATH);

    g_file = CreateFileA(LOG_PATH, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE)
    {
        CodxeDbgPrint("[codxe][Log] cannot open %s (error %u); the log stays on the debug link only\n", LOG_PATH, GetLastError());
        return false;
    }

    char header[512];
    const int n = _snprintf_s(header, sizeof(header), _TRUNCATE,
                              "CodXe %s %s (built %s %s)\r\n"
                              "This file holds what CodXe loaded, refused and did; it holds no gamertag, XUID, console ID or "
                              "network address. The previous launch is in codxe.prev.log.\r\n",
                              product ? product : "", GIT_VERSION, __DATE__, __TIME__);
    if (n > 0)
        WriteRaw(header, static_cast<DWORD>(n));
    if (unclean[0])
    {
        char line[400];
        const int m = _snprintf_s(line, sizeof(line), _TRUNCATE,
                                  "0000.000 W [Log] the previous launch did not exit cleanly; its last line: %s\r\n", unclean);
        if (m > 0)
            WriteRaw(line, static_cast<DWORD>(m));
    }
    FlushFileBuffers(g_file);

    KeInitializeEvent(&g_stopEvent, EventNotificationObject, FALSE);
    if (!NT_SUCCESS(ExCreateThread(&g_thread, 0, nullptr, nullptr, Writer, nullptr, EX_CREATE_FLAG_SYSTEM | EX_CREATE_FLAG_RETURN_KTHREAD)))
        g_thread = nullptr;
    if (!g_thread)
    {
        CodxeDbgPrint("[codxe][Log] cannot start the log writer; the log stays on the debug link only\n");
        CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
}

void Line(char level, const char *text)
{
    if (!g_started || g_file == INVALID_HANDLE_VALUE || g_stop || !text)
        return;
    char line[448];
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%04lu.%03lu %c %s", Seconds(), Millis(), level,
                        WithoutProduct(text));
    if (n < 0)
        n = static_cast<int>(strlen(line));
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
        --n;
    if (n > static_cast<int>(sizeof(line)) - 3)
        n = static_cast<int>(sizeof(line)) - 3;
    line[n++] = '\r';
    line[n++] = '\n';
    Push(line, static_cast<DWORD>(n));
    if (Urgent(level, text))
        Flush();
}

void Print(const char *format, ...)
{
    char text[384];
    va_list args;
    va_start(args, format);
    const int written = _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    if (written < 0)
        text[sizeof(text) - 2] = '\n';
    DebugLine(text);
    Line('I', text);
}

void Flush()
{
    InterlockedExchange(&g_flushWanted, 1);
}

void FlushNow(unsigned waitMs)
{
    if (!g_started || g_file == INVALID_HANDLE_VALUE)
        return;
    const LONG ticket = InterlockedIncrement(&g_flushRequest);
    const DWORD start = GetTickCount();
    while (g_flushServed - ticket < 0 && GetTickCount() - start < waitMs)
        Sleep(10);
}

void SetBusy(bool busy)
{
    InterlockedExchange(&g_busy, busy ? 1 : 0);
    if (!busy)
        Flush();
}

void Stop()
{
    if (!g_started)
        return;
    InterlockedExchange(&g_stop, 1);
    if (g_thread)
    {
        // At title exit this runs inside the kernel's title-terminate callback, where the writer's last file calls
        // can wait for the teardown to finish: an unbounded wait here froze the console. The DLL stays loaded
        // between titles, so the writer may finish after this returns; Start and Shutdown wait for it.
        KeSetEvent(&g_stopEvent, 0, FALSE);
        if (!WaitForWriter(STOP_WAIT_MS))
            CodxeDbgPrint("[codxe][Log] the log writer is still closing the file; it finishes after the title exits\n");
    }
    g_started = false; // the next Start opens and rotates the log again
}

void Shutdown()
{
    Stop();
    // The DLL is about to unload: the writer must be gone before its code is.
    WaitForWriter(INFINITE);
    StopDebugLink();
}
} // namespace codxe_log

// Every DbgPrint in CodXe (see debug_link.h): formatted here, on the caller's stack, and queued.
extern "C" void CodxeDbgPrint(const char *format, ...)
{
    if (!format)
        return;
    char text[512];
    va_list args;
    va_start(args, format);
    const int written = _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    if (written < 0)
        text[sizeof(text) - 2] = '\n';
    codxe_log::DebugLine(text);
}
