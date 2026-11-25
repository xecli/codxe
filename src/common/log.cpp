#include "pch.h"
#include "log.h"
#include "../version.h"

namespace codxe_log
{
namespace
{
const char LOG_PATH[] = "codxe:\\codxe.log";
const char PREVIOUS_PATH[] = "codxe:\\codxe.prev.log";
const char CLEAN_EXIT[] = "clean exit";
const DWORD FILE_CAP = 256u * 1024u; // per launch; at the cap one line says so and file writes stop
const DWORD RING_SIZE = 64u * 1024u;
const DWORD TICK_MS = 500u;  // the writer looks for lines and flush requests this often
const DWORD WRITE_MS = 2000u; // and writes buffered lines at least this often
const DWORD FLUSH_MS = 5000u;
const DWORD STOP_WAIT_MS = 3000u;
const NTSTATUS WAIT_TIMEOUT_STATUS = 0x102;

CRITICAL_SECTION g_lock;
char g_ring[RING_SIZE];
DWORD g_head = 0;    // next byte to write into the ring
DWORD g_used = 0;    // bytes in the ring
LONG g_dropped = 0;  // lines that did not fit
bool g_started = false;
volatile LONG g_stop = 0;
volatile LONG g_busy = 0;
volatile LONG g_flushWanted = 0;
// The plugin is a system DLL: it loads and unloads on system threads, and the file handle it opens there belongs to
// the system process. The writer is a system thread too (a title thread could not use that handle), woken by a
// kernel event and a flag rather than by handles.
HANDLE g_file = INVALID_HANDLE_VALUE;
KEVENT g_stopEvent;
PVOID g_thread = nullptr;
DWORD g_startTick = 0;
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

void Push(const char *bytes, DWORD size)
{
    EnterCriticalSection(&g_lock);
    if (g_used + size > RING_SIZE)
    {
        ++g_dropped;
        LeaveCriticalSection(&g_lock);
        return;
    }
    for (DWORD i = 0; i < size; ++i)
        g_ring[(g_head + i) % RING_SIZE] = bytes[i];
    g_head = (g_head + size) % RING_SIZE;
    g_used += size;
    LeaveCriticalSection(&g_lock);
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
    static char chunk[RING_SIZE];
    EnterCriticalSection(&g_lock);
    const DWORD size = g_used;
    const DWORD tail = (g_head + RING_SIZE - g_used) % RING_SIZE;
    for (DWORD i = 0; i < size; ++i)
        chunk[i] = g_ring[(tail + i) % RING_SIZE];
    g_used = 0;
    const LONG dropped = g_dropped;
    g_dropped = 0;
    LeaveCriticalSection(&g_lock);

    WriteRaw(chunk, size);
    if (dropped)
    {
        char line[96];
        const int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%08.3f W [Log] dropped %ld line(s): the buffer was full\r\n",
                                  (GetTickCount() - g_startTick) / 1000.0, dropped);
        if (n > 0)
            WriteRaw(line, static_cast<DWORD>(n));
    }
}

DWORD WINAPI Writer(void *)
{
    DWORD lastWrite = GetTickCount(), lastFlush = lastWrite;
    bool pending = false;
    for (;;)
    {
        LARGE_INTEGER timeout;
        timeout.QuadPart = -static_cast<LONGLONG>(TICK_MS) * 10000;
        const bool stop = KeWaitForSingleObject(&g_stopEvent, Executive, KernelMode, FALSE, &timeout) != WAIT_TIMEOUT_STATUS;
        if (stop)
            break;
        const bool flush = InterlockedExchange(&g_flushWanted, 0) != 0;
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
    }
    // Stop: the rest of the lines (the clean exit among them), then close.
    Drain();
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

bool Start(const char *product)
{
    if (g_started)
        return g_file != INVALID_HANDLE_VALUE;
    g_started = true;
    g_startTick = GetTickCount();
    InitializeCriticalSection(&g_lock);

    char unclean[256];
    PreviousUncleanEnd(unclean, sizeof(unclean));
    DeleteFileA(PREVIOUS_PATH);
    MoveFileA(LOG_PATH, PREVIOUS_PATH);

    g_file = CreateFileA(LOG_PATH, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE)
    {
        DbgPrint("[codxe][Log] cannot open %s (error %u); the log stays on the debug link only\n", LOG_PATH, GetLastError());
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
        DbgPrint("[codxe][Log] cannot start the log writer; the log stays on the debug link only\n");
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
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "%08.3f %c %s", (GetTickCount() - g_startTick) / 1000.0, level,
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
    DbgPrint("%s", text);
    Line('I', text);
}

void Flush()
{
    InterlockedExchange(&g_flushWanted, 1);
}

void SetBusy(bool busy)
{
    InterlockedExchange(&g_busy, busy ? 1 : 0);
    if (!busy)
        Flush();
}

void Stop()
{
    if (!g_started || g_file == INVALID_HANDLE_VALUE)
        return;
    Line('I', "[Log] clean exit");
    InterlockedExchange(&g_stop, 1);
    if (!g_thread)
        return;
    // The writer writes the rest and closes the file. It must be gone before the plugin's code is unloaded.
    KeSetEvent(&g_stopEvent, 0, FALSE);
    LARGE_INTEGER timeout;
    timeout.QuadPart = -static_cast<LONGLONG>(STOP_WAIT_MS) * 10000;
    if (KeWaitForSingleObject(g_thread, Executive, KernelMode, FALSE, &timeout) == WAIT_TIMEOUT_STATUS)
        DbgPrint("[codxe][Log] the log writer did not stop in %u ms\n", STOP_WAIT_MS);
    ObDereferenceObject(g_thread);
    g_thread = nullptr;
}
} // namespace codxe_log
