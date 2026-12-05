#include "pch.h"
#include "common/log.h"
#include "devtools.h"
#include "host_stats.h"
#include "script_replace.h"
extern "C" void *_ReturnAddress();
#pragma intrinsic(_ReturnAddress)

// Server-side numbers for the cx_drawfps overlay and the log.
//
// TU24 runs the server in its own thread (0x822CF528): each turn of its loop reads the clients' packets, runs the
// game frame (G_RunFrame, 0x82245228: entities, players, and the script threads that are due) and sends the
// snapshots. One turn is one server frame of 50 ms game time; a turn that takes longer than 50 ms of real time puts
// the server behind, and the clients see it as rubber-banding even while they draw at full frame rate.
//
// What is measured, all on the server thread:
// - the game frame: time inside G_RunFrame (performance counter);
// - the script machine: time inside its run routine (0x822C0950, entered for every script thread that starts or
//   resumes and for every notify), outermost calls only, added up from the end of one game frame to the end of the
//   next (so script run for client commands between two frames is counted too);
// - the trace functions of the scripts (bullettrace, bullettracepassed, sighttracepassed, physicstrace,
//   playerphysicstrace): calls and time, only while cx_drawfps is on (their entries in the game's function table are
//   swapped for counting wrappers and put back when it goes off);
// - the whole turn: the loop keeps its own count, total, longest turn and number of turns over 50 ms, in whole
//   milliseconds (0x83C916C0..CC); they are read, and the longest is set back to 0 once a second;
// - the snapshot gap: real time from the end of one game frame to the end of the next (the snapshots are sent right
//   after it), shortest and longest; a client expects one every 50 ms;
// - the server clock: how far the game time has fallen behind real time since the first frame of the map. A client
//   runs its own clock ahead between snapshots and is set back when the server's time arrives late (the match timer
//   that steps backwards). The client's own clock is not read.
//
// - the rest of the turn, outside the game frame: SV_CalcPings (0x822CE380, timed by bots.cpp, which hooks it),
//   SV_UpdateBots (0x822CF150, a think for every test client) and the send phase (0x822CEBF0: SV_CheckTimeouts and
//   SV_SendClientMessages, which builds and sends the snapshots).
//
// Test clients' snapshots (cx_bot_nosnap): SV_SendClientMessages (0x822D61A0) builds a snapshot for every client
// whose next snapshot time (client_t + 0x2149C) has come (SV_BuildClientSnapshot 0x822D2808), writes it and sends it
// (SV_SendMessageToClient 0x822D5978, which sets the next time). A test client sends nothing back and has no
// connection; its packets go nowhere. Before the send phase, a test client in a connected state (3 to 5) gets its
// next snapshot time set one second ahead, every turn, so the routine passes it by. What a test client still needs
// does not come from its snapshots: its reliable commands are acknowledged by the think hook in bots.cpp, the
// archive the killcam replays from is written once per frame for all clients (0x822D5EF0, called by the same
// routine whatever the clients), and the player who watches a killcam is not a test client. Zombie slots (state 1)
// keep the stock path.
//
// On the main thread: the time the main thread waits in SV_WaitServer (0x822D0260) for the server thread to reach
// its target time (Sleep(1) in a loop), by caller. Its callers are a dvar setter, the command buffer, the deferred
// command executor and the client's server message parser, so a slow server turn can stall the client's frame too.
//
// The server thread only adds numbers up and, once a second and once every ten seconds, copies a finished record for
// the main thread. Text is formatted and logged on the main thread, with integers only.
//
// Script profile (cx_drawfps_scripts, only while cx_drawfps is on): which script functions take the script time.
// - Every function of every script is noted as the game's loader registers its label (0x822B1690, called by the
//   loader of one script file, 0x822C0358): position of its first bytecode byte, name, script file.
// - Each entry into the run routine starts at the position the game keeps at 0x83447E9C (the routine reads its
//   first instruction from there): for a thread that resumes after a wait or waittill this lies in the function
//   that waited. The time until the routine returns is credited to that position, less the time of runs nested in
//   it (a notify that wakes other threads), which are credited to their own positions.
// - Script calls are counted by the function entered (script_replace.cpp patches its call place while counting).
// - Every ten seconds the server thread adds the positions up by function (the registered function at or before
//   each position), keeps the ten largest of each kind with their names, and the main thread logs two lines.
// Names: a name the compiler kept as text is read from the game's table of canonical strings
// (0x831027DC, valid until the game shuts the map down); a name kept as a number is printed as _id_XXXX, as the
// gsc-tool listings print it. Each name also carries its file and its place in the file (#n, from 0), the order of
// the functions in a listing of that file.

namespace iw5
{
namespace mp
{
namespace
{
typedef void (*G_RunFrame_t)(int levelTime);
// The run routine takes its state from globals; the four argument registers are passed through as they come.
typedef unsigned int (*VM_Run_t)(unsigned int a, unsigned int b, unsigned int c, unsigned int d);
typedef void (*ScriptFunction_t)();
typedef void (*VoidFunction_t)();

const uint32_t G_RUNFRAME = 0x82245228;
const uint32_t G_RUNFRAME_WORDS[4] = {0x7D8802A6, 0x48313089, 0xDBE1FF88, 0x9421F720};
const uint32_t VM_RUN = 0x822C0950;
const uint32_t VM_RUN_WORDS[4] = {0x7D8802A6, 0x4829794D, 0xDBA1FF50, 0xDBC1FF58};

// The rest of the server turn (server thread) and the main thread's wait for the server.
const uint32_t SV_UPDATE_BOTS = 0x822CF150;
const uint32_t SV_UPDATE_BOTS_WORDS[4] = {0x7D8802A6, 0x48289161, 0xDBC1FF80, 0xDBE1FF88};
const uint32_t SV_SEND_PHASE = 0x822CEBF0;
const uint32_t SV_SEND_PHASE_WORDS[8] = {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0,
                                         0x9421FF90, 0x83CD0000, 0x3BE00014, 0x7D7FF02E};
const uint32_t SV_WAIT_SERVER = 0x822D0260;
const uint32_t SV_WAIT_SERVER_WORDS[8] = {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0,
                                          0x9421FF90, 0x3D40836D, 0x816A2F90, 0x2F0B0000};
const unsigned WAIT_CALLERS = 8;
// svs.time, and the next snapshot time in client_t (read by SV_SendClientMessages, set by SV_SendMessageToClient).
const volatile int *const SVS_TIME = reinterpret_cast<const volatile int *>(0x836C6300);
const unsigned CLIENT_NEXT_SNAPSHOT_TIME = 0x2149C;
const int CLIENT_STATE_CONNECTED = 3;
const int BOT_SNAPSHOT_HOLD_MS = 1000;

// The server loop's own numbers, and the code that keeps them (checked before the longest turn is set back).
volatile uint32_t *const LOOP_TOTAL_MS = reinterpret_cast<volatile uint32_t *>(0x83C916C0);
volatile uint32_t *const LOOP_TURNS = reinterpret_cast<volatile uint32_t *>(0x83C916C4);
volatile uint32_t *const LOOP_LONGEST_MS = reinterpret_cast<volatile uint32_t *>(0x83C916C8);
volatile uint32_t *const LOOP_LATE = reinterpret_cast<volatile uint32_t *>(0x83C916CC);
const uint32_t LOOP_CODE = 0x822CF708;
const uint32_t LOOP_CODE_WORDS[4] = {0x815F09CC, 0x813F09C8, 0x7D7D1850, 0x811F09D0};

// The game's table of script functions, by number less one.
int *const SCRIPT_FUNCTIONS = reinterpret_cast<int *>(0x831027F8);
const unsigned TRACE_FUNCTIONS = 5;
const unsigned TRACE_TOKENS[TRACE_FUNCTIONS] = {0x23, 0x24, 0x25, 0x26, 0x27};

const unsigned STAT_CLIENTS = 18;
const unsigned SHORT_MS = 1000;
const unsigned LONG_WINDOWS = 10; // ten short windows make one log line
const unsigned STALE_MS = 3000;   // no record for this long: no server is running here

// Script profile.
typedef unsigned int (*Scr_AddLabel_t)(unsigned int name, const unsigned char *pos);
typedef unsigned int (*Scr_LoadScriptFile_t)(const char *name, unsigned int b, unsigned int c, unsigned int d);
const uint32_t SCR_ADD_LABEL = 0x822B1690;
const uint32_t SCR_ADD_LABEL_WORDS[4] = {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0};
const uint32_t SCR_LOAD_FILE = 0x822C0358;
const uint32_t SCR_LOAD_FILE_WORDS[4] = {0x7D8802A6, 0x48297F65, 0x9421FF30, 0x7C7E1B78};
// The run routine's read position, set before it is entered.
const unsigned char *const volatile *const SCRIPT_POS =
    reinterpret_cast<const unsigned char *const volatile *>(0x83447E9C);
// Canonical strings: a table of 0x1000 offsets (one per bucket) followed by the text; a name made at load time has
// the number 0x826A + bucket and its text at table + offset + 0x3FFF.
char *const volatile *const CANONICAL_TABLE = reinterpret_cast<char *const volatile *>(0x831027DC);
const unsigned CANONICAL_FIRST = 0x826A;
const unsigned CANONICAL_BUCKETS = 0x1000;
const unsigned CANONICAL_TEXT = 0xC000;

const unsigned MAX_FUNCS = 8192;
const unsigned MAX_FILES = 384;
const unsigned FILE_NAME = 48;
const unsigned RESUME_SLOTS = 1024; // a power of two
const unsigned PROFILE_DEPTH = 16;
const unsigned PROFILE_TOP = 10;
const unsigned PROFILE_NAME = 88;

Detour G_RunFrame_Detour;
Detour VM_Run_Detour;
Detour Scr_AddLabel_Detour;
Detour Scr_LoadScriptFile_Detour;
// The hooks a dvar can switch (cx_hook_*): each is installed only when its code is the code it was written for, and
// put in or taken out by the main thread while no server runs here. Every install takes new trampoline space, so the
// number of changes per launch is bounded.
struct SwitchedHook
{
    const char *name;
    CodxeSwitch which;
    uint32_t address;
    const uint32_t *words;
    unsigned wordCount;
    void *hook;
    bool codeKnown;
    bool installed;
    Detour detour;
};
const unsigned HOOK_CHANGES = 8;
unsigned g_hookChanges = 0;
bool g_installed = false;
bool g_profileHooks = false;
bool g_loopCodeKnown = false;

// ---- server thread ----
volatile LONG g_tracesWanted = 0; // set by the main thread
bool g_tracesWrapped = false;
int g_traceOriginal[TRACE_FUNCTIONS];

LONGLONG g_frequency = 0;
unsigned g_vmDepth = 0;
// Since the end of the last game frame.
LONGLONG g_frameScriptTicks = 0;
unsigned g_frameVmCalls = 0;
unsigned g_frameTraces = 0;
LONGLONG g_frameTraceTicks = 0;
// The rest of the turn since the end of the last game frame (the send phase of the turn before and the pings and
// bot thinks of this one).
LONGLONG g_framePingsTicks = 0;
LONGLONG g_frameBotsTicks = 0;
LONGLONG g_frameSendTicks = 0;

struct Window
{
    LONGLONG start;
    unsigned frames;
    LONGLONG gameTicks, gameWorst;
    LONGLONG scriptTicks, scriptWorst;
    LONGLONG traceTicks;
    LONGLONG pingsTicks, pingsWorst, botsTicks, botsWorst, sendTicks, sendWorst;
    unsigned joins;
    LONGLONG joinConnectWorst, joinStateWorst, joinEnterWorst;
    unsigned vmCalls, traces, tracesWorst;
    LONGLONG gapMin, gapMax;
    int behindMaxMs;
    uint32_t loopTotal0, loopTurns0, loopLate0; // the loop's numbers when the window began
    unsigned loopWorstMs;
};

Window g_short, g_long;
unsigned g_shortWindows = 0;
// The end of the last game frame, and the clock pair the "behind" number is counted from.
LONGLONG g_lastFrameEnd = 0;
LONGLONG g_anchorReal = 0;
int g_anchorGame = 0;
int g_lastGameTime = 0;
int g_behindMs = 0;
volatile LONG g_mapSerial = 0;       // a new map or a restart (server thread)
volatile DWORD g_lastFrameTick = 0; // GetTickCount at the end of the last game frame

// A finished window, in whole units, written by the server thread and read by the main thread. 'serial' is odd
// while the record is being written.
struct Record
{
    volatile LONG serial;
    uint32_t stampMs; // GetTickCount when it was finished
    uint32_t windowMs;
    uint32_t frames;
    uint32_t gameAvgUs, gameWorstUs;
    uint32_t scriptAvgUs, scriptWorstUs;
    uint32_t traceAvgUs;
    uint32_t pingsAvgUs, pingsWorstUs, botsAvgUs, botsWorstUs, sendAvgUs, sendWorstUs;
    uint32_t joins, joinConnectWorstUs, joinStateWorstUs, joinEnterWorstUs;
    uint32_t vmCallsAvg, tracesAvg, tracesWorst;
    uint32_t loopTurns, loopAvgUs, loopWorstMs, loopLate;
    uint32_t clients, bots, zombies;
    uint32_t gapMinUs, gapMaxUs;
    int behindMs, behindMaxMs;
};

Record g_shortRecord, g_longRecord;

// ---- script profile state ----
// Registered functions (loader thread, while no script runs), sorted by position when the profile needs them.
struct FunctionEntry
{
    const unsigned char *pos;
    uint16_t name;
    uint16_t file;
};
FunctionEntry g_funcs[MAX_FUNCS];
unsigned g_funcCount = 0;
unsigned g_funcsDropped = 0;
bool g_funcsSorted = true;
char g_files[MAX_FILES][FILE_NAME];
unsigned g_fileCount = 0;
unsigned g_currentFile = 0xFFFF;
volatile LONG g_profileResetPending = 0; // the next script load starts the lists afresh

volatile LONG g_profileWanted = 0; // set by the main thread
bool g_profiling = false;          // server thread
struct ProfileFrame
{
    const unsigned char *pos;
    LONGLONG start;
};
ProfileFrame g_profileStack[PROFILE_DEPTH];
struct ResumeSlot
{
    const unsigned char *pos;
    LONGLONG ticks;
    uint32_t runs;
};
ResumeSlot g_resume[RESUME_SLOTS];
unsigned g_resumeUsed = 0;
LONGLONG g_resumeDroppedTicks = 0;
unsigned g_profileFrames = 0;      // game frames profiled since the last record
LONGLONG g_profileScriptTicks = 0; // script time in those frames

struct ProfileItem
{
    char name[PROFILE_NAME];
    uint32_t value; // time: microseconds per frame; calls: calls per ten frames
    uint32_t runs;  // time: runs per ten frames
};
struct ProfileRecord
{
    volatile LONG serial;
    uint32_t frames;
    uint32_t scriptUs, coveredUs; // per frame
    uint32_t timeCount, callCount;
    uint32_t callsPerFrame, callsDropped;
    uint32_t funcs, files, funcsDropped;
    ProfileItem time[PROFILE_TOP];
    ProfileItem calls[PROFILE_TOP];
};
ProfileRecord g_profileRecord;
// Scratch for the aggregation (server thread).
struct Aggregate
{
    int func;
    const unsigned char *pos; // the first position seen (named when no registered function holds it)
    LONGLONG ticks;
    uint32_t runs;
};
Aggregate g_aggregate[RESUME_SLOTS];

uint32_t TicksToUs(LONGLONG ticks)
{
    if (g_frequency <= 0 || ticks <= 0)
        return 0;
    return static_cast<uint32_t>((ticks * 1000000 + g_frequency / 2) / g_frequency);
}

void BeginWindow(Window &w, LONGLONG now)
{
    ZeroMemory(&w, sizeof(w));
    w.start = now;
    w.loopTotal0 = *LOOP_TOTAL_MS;
    w.loopTurns0 = *LOOP_TURNS;
    w.loopLate0 = *LOOP_LATE;
}

// Slots in use, of them test clients, and dropped slots not freed yet (state 1, zombie: they count for neither).
void CountClients(uint32_t &clients, uint32_t &bots, uint32_t &zombies)
{
    clients = 0;
    bots = 0;
    zombies = 0;
    client_t *const list = *svs_clients;
    int count = *svs_numclients;
    if (list == nullptr || count <= 0)
        return;
    if (count > static_cast<int>(STAT_CLIENTS))
        count = STAT_CLIENTS;
    for (int i = 0; i < count; ++i)
    {
        if (list[i].header.state == CON_DISCONNECTED)
            continue;
        if (list[i].header.state == 1)
        {
            ++zombies;
            continue;
        }
        ++clients;
        if (list[i].header.netchan.remoteAddress.type == NA_BOT)
            ++bots;
    }
}

void Publish(const Window &w, Record &record, LONGLONG now)
{
    const uint32_t frames = w.frames ? w.frames : 1;
    const uint32_t turns = *LOOP_TURNS - w.loopTurns0;
    const uint32_t totalMs = *LOOP_TOTAL_MS - w.loopTotal0;

    InterlockedIncrement(&record.serial);
    record.stampMs = GetTickCount();
    record.windowMs = TicksToUs(now - w.start) / 1000;
    record.frames = w.frames;
    record.gameAvgUs = TicksToUs(w.gameTicks) / frames;
    record.gameWorstUs = TicksToUs(w.gameWorst);
    record.scriptAvgUs = TicksToUs(w.scriptTicks) / frames;
    record.scriptWorstUs = TicksToUs(w.scriptWorst);
    record.traceAvgUs = TicksToUs(w.traceTicks) / frames;
    record.pingsAvgUs = TicksToUs(w.pingsTicks) / frames;
    record.pingsWorstUs = TicksToUs(w.pingsWorst);
    record.botsAvgUs = TicksToUs(w.botsTicks) / frames;
    record.botsWorstUs = TicksToUs(w.botsWorst);
    record.sendAvgUs = TicksToUs(w.sendTicks) / frames;
    record.sendWorstUs = TicksToUs(w.sendWorst);
    record.joins = w.joins;
    record.joinConnectWorstUs = TicksToUs(w.joinConnectWorst);
    record.joinStateWorstUs = TicksToUs(w.joinStateWorst);
    record.joinEnterWorstUs = TicksToUs(w.joinEnterWorst);
    record.vmCallsAvg = w.vmCalls / frames;
    record.tracesAvg = w.traces / frames;
    record.tracesWorst = w.tracesWorst;
    record.loopTurns = turns;
    record.loopAvgUs = turns ? static_cast<uint32_t>((static_cast<ULONGLONG>(totalMs) * 1000) / turns) : 0;
    record.loopWorstMs = w.loopWorstMs;
    record.loopLate = *LOOP_LATE - w.loopLate0;
    record.gapMinUs = TicksToUs(w.gapMin);
    record.gapMaxUs = TicksToUs(w.gapMax);
    record.behindMs = g_behindMs;
    record.behindMaxMs = w.behindMaxMs;
    CountClients(record.clients, record.bots, record.zombies);
    InterlockedIncrement(&record.serial);
}

void PublishProfile();

// End of a game frame.
void NoteFrame(LONGLONG gameTicks, LONGLONG now, int gameTime)
{
    const bool fresh = g_short.start == 0 || now - g_short.start > 5 * g_frequency;
    // A new map starts its game time again; a jump is a restart too.
    g_lastFrameTick = GetTickCount();
    if (fresh || gameTime < g_lastGameTime || gameTime - g_lastGameTime > 2000)
    {
        InterlockedIncrement(&g_mapSerial);
        g_anchorReal = now;
        g_anchorGame = gameTime;
        g_lastFrameEnd = 0;
    }
    g_lastGameTime = gameTime;
    g_behindMs = static_cast<int>(TicksToUs(now - g_anchorReal) / 1000) - (gameTime - g_anchorGame);
    const LONGLONG gap = g_lastFrameEnd ? now - g_lastFrameEnd : 0;
    g_lastFrameEnd = now;

    if (fresh)
    {
        // The first frame, or the first after a pause (no server for a while): start afresh.
        BeginWindow(g_short, now);
        BeginWindow(g_long, now);
        g_shortWindows = 0;
        if (g_loopCodeKnown)
            *LOOP_LONGEST_MS = 0;
    }

    Window *const windows[2] = {&g_short, &g_long};
    for (unsigned i = 0; i < 2; ++i)
    {
        Window &w = *windows[i];
        ++w.frames;
        w.gameTicks += gameTicks;
        if (gameTicks > w.gameWorst)
            w.gameWorst = gameTicks;
        w.scriptTicks += g_frameScriptTicks;
        if (g_frameScriptTicks > w.scriptWorst)
            w.scriptWorst = g_frameScriptTicks;
        w.traceTicks += g_frameTraceTicks;
        w.pingsTicks += g_framePingsTicks;
        if (g_framePingsTicks > w.pingsWorst)
            w.pingsWorst = g_framePingsTicks;
        w.botsTicks += g_frameBotsTicks;
        if (g_frameBotsTicks > w.botsWorst)
            w.botsWorst = g_frameBotsTicks;
        w.sendTicks += g_frameSendTicks;
        if (g_frameSendTicks > w.sendWorst)
            w.sendWorst = g_frameSendTicks;
        w.vmCalls += g_frameVmCalls;
        w.traces += g_frameTraces;
        if (g_frameTraces > w.tracesWorst)
            w.tracesWorst = g_frameTraces;
        if (gap > 0)
        {
            if (w.gapMin == 0 || gap < w.gapMin)
                w.gapMin = gap;
            if (gap > w.gapMax)
                w.gapMax = gap;
        }
        if (w.frames == 1 || g_behindMs > w.behindMaxMs)
            w.behindMaxMs = g_behindMs;
    }
    if (g_profiling)
    {
        ++g_profileFrames;
        g_profileScriptTicks += g_frameScriptTicks;
    }
    g_frameScriptTicks = 0;
    g_frameVmCalls = 0;
    g_frameTraces = 0;
    g_frameTraceTicks = 0;
    g_framePingsTicks = 0;
    g_frameBotsTicks = 0;
    g_frameSendTicks = 0;

    if (now - g_short.start < g_frequency)
        return;

    // The loop adds this turn to its numbers after the frame returns, so a window holds the turns up to the one
    // before; the next window takes the rest.
    g_short.loopWorstMs = g_loopCodeKnown ? *LOOP_LONGEST_MS : 0;
    if (g_loopCodeKnown)
        *LOOP_LONGEST_MS = 0;
    if (g_short.loopWorstMs > g_long.loopWorstMs)
        g_long.loopWorstMs = g_short.loopWorstMs;
    Publish(g_short, g_shortRecord, now);
    BeginWindow(g_short, now);

    if (++g_shortWindows >= LONG_WINDOWS)
    {
        Publish(g_long, g_longRecord, now);
        BeginWindow(g_long, now);
        g_shortWindows = 0;
        if (g_profileFrames != 0)
            PublishProfile();
    }
}

// ---- trace function wrappers ----
void NoteTrace(LONGLONG ticks)
{
    ++g_frameTraces;
    g_frameTraceTicks += ticks;
}

#define CODXE_TRACE_WRAPPER(index)                                                                                     \
    void TraceWrapper##index()                                                                                         \
    {                                                                                                                  \
        LARGE_INTEGER t0, t1;                                                                                          \
        QueryPerformanceCounter(&t0);                                                                                  \
        reinterpret_cast<ScriptFunction_t>(g_traceOriginal[index])();                                                  \
        QueryPerformanceCounter(&t1);                                                                                  \
        NoteTrace(t1.QuadPart - t0.QuadPart);                                                                          \
    }

CODXE_TRACE_WRAPPER(0)
CODXE_TRACE_WRAPPER(1)
CODXE_TRACE_WRAPPER(2)
CODXE_TRACE_WRAPPER(3)
CODXE_TRACE_WRAPPER(4)

const ScriptFunction_t TRACE_WRAPPERS[TRACE_FUNCTIONS] = {TraceWrapper0, TraceWrapper1, TraceWrapper2, TraceWrapper3,
                                                          TraceWrapper4};

bool IsTitleCode(int address)
{
    const uint32_t a = static_cast<uint32_t>(address);
    return a >= 0x82000000u && a < 0x82600000u && (a & 3) == 0;
}

// The game writes its functions into the table again at every script load, so this runs each frame while wanted.
void WrapTraces()
{
    for (unsigned i = 0; i < TRACE_FUNCTIONS; ++i)
    {
        int &entry = SCRIPT_FUNCTIONS[TRACE_TOKENS[i] - 1];
        const int wrapper = reinterpret_cast<int>(TRACE_WRAPPERS[i]);
        if (entry == wrapper || !IsTitleCode(entry))
            continue;
        g_traceOriginal[i] = entry;
        entry = wrapper;
    }
    g_tracesWrapped = true;
}

void UnwrapTraces()
{
    if (!g_tracesWrapped || !MmIsAddressValid(SCRIPT_FUNCTIONS))
        return;
    for (unsigned i = 0; i < TRACE_FUNCTIONS; ++i)
    {
        int &entry = SCRIPT_FUNCTIONS[TRACE_TOKENS[i] - 1];
        if (entry == reinterpret_cast<int>(TRACE_WRAPPERS[i]) && IsTitleCode(g_traceOriginal[i]))
            entry = g_traceOriginal[i];
    }
    g_tracesWrapped = false;
}

// ---- script profile ----
void ProfileResetLists()
{
    g_funcCount = 0;
    g_funcsDropped = 0;
    g_funcsSorted = true;
    g_fileCount = 0;
    g_currentFile = 0xFFFF;
}

// Loader thread, no script running. No heap.
void NoteScriptFile(const char *name)
{
    if (InterlockedExchange(&g_profileResetPending, 0))
        ProfileResetLists();
    g_currentFile = 0xFFFF;
    if (g_fileCount >= MAX_FILES)
        return;
    char *const out = g_files[g_fileCount];
    unsigned n = 0;
    if (name && MmIsAddressValid(const_cast<char *>(name)))
        for (; n + 1 < FILE_NAME && name[n] >= ' ' && name[n] < 127; ++n)
            out[n] = name[n];
    out[n] = 0;
    g_currentFile = g_fileCount++;
}

void NoteLabel(unsigned int name, const unsigned char *pos)
{
    if (InterlockedExchange(&g_profileResetPending, 0))
        ProfileResetLists();
    if (g_funcCount >= MAX_FUNCS)
    {
        ++g_funcsDropped;
        return;
    }
    FunctionEntry &f = g_funcs[g_funcCount++];
    f.pos = pos;
    f.name = static_cast<uint16_t>(name);
    f.file = static_cast<uint16_t>(g_currentFile);
    g_funcsSorted = false;
}

unsigned int Scr_AddLabel_Hook(unsigned int name, const unsigned char *pos)
{
    NoteLabel(name, pos);
    return Scr_AddLabel_Detour.GetOriginal<Scr_AddLabel_t>()(name, pos);
}

unsigned int Scr_LoadScriptFile_Hook(const char *name, unsigned int b, unsigned int c, unsigned int d)
{
    // A script may load the scripts it calls into while it is linked: the outer file is current again afterwards.
    const unsigned outer = g_currentFile;
    NoteScriptFile(name);
    const unsigned int result = Scr_LoadScriptFile_Detour.GetOriginal<Scr_LoadScriptFile_t>()(name, b, c, d);
    g_currentFile = outer;
    return result;
}

// Server thread, inside the script machine: integers only. A slot is in use while its position is set.
void Credit(const unsigned char *pos, LONGLONG ticks, uint32_t runs)
{
    unsigned slot = ((reinterpret_cast<uint32_t>(pos) >> 2) * 2654435761u) >> 22; // 10 bits: RESUME_SLOTS
    for (unsigned k = 0; k < 8; ++k, slot = (slot + 1) & (RESUME_SLOTS - 1))
    {
        ResumeSlot &r = g_resume[slot];
        if (r.pos == pos && pos != nullptr)
        {
            r.ticks += ticks;
            r.runs += runs;
            return;
        }
        if (r.pos == nullptr)
        {
            if (pos == nullptr || g_resumeUsed >= RESUME_SLOTS * 3 / 4)
                break;
            ++g_resumeUsed;
            r.pos = pos;
            r.ticks = ticks;
            r.runs = runs;
            return;
        }
    }
    g_resumeDroppedTicks += ticks;
}

void ClearResume()
{
    ZeroMemory(g_resume, sizeof(g_resume));
    g_resumeUsed = 0;
    g_resumeDroppedTicks = 0;
    g_profileFrames = 0;
    g_profileScriptTicks = 0;
}

// Heap sort by position (no heap memory).
void SiftDown(unsigned root, unsigned count)
{
    for (;;)
    {
        unsigned child = 2 * root + 1;
        if (child >= count)
            return;
        if (child + 1 < count && g_funcs[child + 1].pos > g_funcs[child].pos)
            ++child;
        if (g_funcs[root].pos >= g_funcs[child].pos)
            return;
        const FunctionEntry t = g_funcs[root];
        g_funcs[root] = g_funcs[child];
        g_funcs[child] = t;
        root = child;
    }
}

void SortFunctions()
{
    if (g_funcsSorted)
        return;
    const unsigned n = g_funcCount;
    for (unsigned i = n / 2; i-- > 0;)
        SiftDown(i, n);
    for (unsigned end = n; end > 1; --end)
    {
        const FunctionEntry t = g_funcs[0];
        g_funcs[0] = g_funcs[end - 1];
        g_funcs[end - 1] = t;
        SiftDown(0, end - 1);
    }
    g_funcsSorted = true;
}

// The registered function at or before <pos>, or -1.
int FunctionAt(const unsigned char *pos)
{
    int lo = 0, hi = static_cast<int>(g_funcCount) - 1, found = -1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        if (g_funcs[mid].pos <= pos)
        {
            found = mid;
            lo = mid + 1;
        }
        else
            hi = mid - 1;
    }
    return found;
}

// "<file>::<name> #<place in file>", or the position when no registered function holds it.
void NameFunction(int func, const unsigned char *pos, char *out, unsigned size)
{
    if (func < 0)
    {
        _snprintf_s(out, size, _TRUNCATE, "pos %08X", static_cast<unsigned>(reinterpret_cast<uint32_t>(pos)));
        return;
    }
    const FunctionEntry &f = g_funcs[func];
    unsigned place = 0;
    for (int k = func - 1; k >= 0 && g_funcs[k].file == f.file; --k)
        ++place;
    char name[40];
    name[0] = 0;
    const unsigned id = f.name;
    char *const table = *CANONICAL_TABLE;
    if (id > CANONICAL_FIRST && id - CANONICAL_FIRST < CANONICAL_BUCKETS && table && MmIsAddressValid(table))
    {
        const uint32_t offset = reinterpret_cast<const uint32_t *>(table)[id - CANONICAL_FIRST];
        const char *const text = table + offset + 0x3FFF;
        if (offset != 0 && offset < CANONICAL_TEXT && MmIsAddressValid(const_cast<char *>(text)))
        {
            unsigned n = 0;
            for (; n + 1 < sizeof(name) && text[n] > ' ' && text[n] < 127; ++n)
                name[n] = text[n];
            name[n] = 0;
        }
    }
    if (name[0] == 0)
        _snprintf_s(name, sizeof(name), _TRUNCATE, "_id_%04X", id);
    const char *const file = f.file < g_fileCount ? g_files[f.file] : "?";
    _snprintf_s(out, size, _TRUNCATE, "%s::%s #%u", file, name, place);
}

// Server thread, end of a game frame, once every ten seconds while profiled.
void PublishProfile()
{
    const uint32_t frames = g_profileFrames;
    SortFunctions();

    // Positions by function.
    unsigned aggregates = 0;
    LONGLONG covered = 0;
    for (unsigned i = 0; i < RESUME_SLOTS; ++i)
    {
        const ResumeSlot &r = g_resume[i];
        if (r.pos == nullptr)
            continue;
        covered += r.ticks;
        const int func = FunctionAt(r.pos);
        unsigned k = 0;
        while (k < aggregates && g_aggregate[k].func != func)
            ++k;
        if (k == aggregates)
        {
            g_aggregate[k].func = func;
            g_aggregate[k].pos = r.pos;
            g_aggregate[k].ticks = 0;
            g_aggregate[k].runs = 0;
            ++aggregates;
        }
        g_aggregate[k].ticks += r.ticks;
        g_aggregate[k].runs += r.runs;
    }

    ProfileRecord &p = g_profileRecord;
    InterlockedIncrement(&p.serial);
    p.frames = frames;
    p.scriptUs = TicksToUs(g_profileScriptTicks) / frames;
    p.coveredUs = TicksToUs(covered) / frames;
    p.funcs = g_funcCount;
    p.files = g_fileCount;
    p.funcsDropped = g_funcsDropped;
    p.timeCount = 0;
    for (unsigned n = 0; n < PROFILE_TOP; ++n)
    {
        unsigned best = aggregates;
        for (unsigned k = 0; k < aggregates; ++k)
            if (g_aggregate[k].ticks > 0 && (best == aggregates || g_aggregate[k].ticks > g_aggregate[best].ticks))
                best = k;
        if (best == aggregates)
            break;
        ProfileItem &item = p.time[p.timeCount++];
        NameFunction(g_aggregate[best].func, g_aggregate[best].pos, item.name, sizeof(item.name));
        item.value = TicksToUs(g_aggregate[best].ticks) / frames;
        item.runs = g_aggregate[best].runs * 10 / frames;
        g_aggregate[best].ticks = 0;
    }

    ScriptCallTop top[PROFILE_TOP];
    uint32_t total = 0, dropped = 0;
    const unsigned calls = ScriptCallCountTop(top, PROFILE_TOP, &total, &dropped);
    p.callCount = 0;
    for (unsigned n = 0; n < calls; ++n)
    {
        ProfileItem &item = p.calls[p.callCount++];
        int func = FunctionAt(top[n].pos);
        if (func >= 0 && g_funcs[func].pos != top[n].pos)
            func = -1; // not a function start
        NameFunction(func, top[n].pos, item.name, sizeof(item.name));
        item.value = top[n].calls * 10 / frames;
        item.runs = 0;
    }
    p.callsPerFrame = total / frames;
    p.callsDropped = dropped;
    InterlockedIncrement(&p.serial);
    ClearResume();
}

// ---- hooks ----
void G_RunFrame_Hook(int levelTime)
{
    // A game error leaves the script machine by a long jump: the depth is counted from here again.
    g_vmDepth = 0;
    if (g_tracesWanted)
        WrapTraces();
    else if (g_tracesWrapped)
        UnwrapTraces();
    // Outside the script machine: the profile starts and stops here.
    const bool profile = g_profileWanted != 0 && g_profileHooks;
    if (profile != g_profiling)
    {
        g_profiling = profile;
        ClearResume();
        ScriptCallTop discard[1];
        ScriptCallCountTop(discard, 0, nullptr, nullptr);
    }
    // Each frame: a script load or shutdown stops the counting, and it starts again here.
    ScriptCallCountSet(profile);

    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    G_RunFrame_Detour.GetOriginal<G_RunFrame_t>()(levelTime);
    QueryPerformanceCounter(&t1);
    NoteFrame(t1.QuadPart - t0.QuadPart, t1.QuadPart, levelTime);
    PlayerDataResendFrame(levelTime);
}

// The run routine while profiled: every run, nested or not, is credited to the position it starts at, less the
// runs nested in it.
unsigned int VM_Run_Profiled(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const unsigned depth = g_vmDepth;
    if (depth < PROFILE_DEPTH)
    {
        if (depth > 0)
            Credit(g_profileStack[depth - 1].pos, t0.QuadPart - g_profileStack[depth - 1].start, 0);
        g_profileStack[depth].pos = *SCRIPT_POS;
        g_profileStack[depth].start = t0.QuadPart;
    }
    g_vmDepth = depth + 1;
    const unsigned int result = VM_Run_Detour.GetOriginal<VM_Run_t>()(a, b, c, d);
    g_vmDepth = depth;
    QueryPerformanceCounter(&t1);
    if (depth < PROFILE_DEPTH)
    {
        Credit(g_profileStack[depth].pos, t1.QuadPart - g_profileStack[depth].start, 1);
        if (depth > 0)
            g_profileStack[depth - 1].start = t1.QuadPart;
    }
    if (depth == 0)
    {
        g_frameScriptTicks += t1.QuadPart - t0.QuadPart;
        ++g_frameVmCalls;
    }
    return result;
}

unsigned int VM_Run_Hook(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
    if (g_profiling)
        return VM_Run_Profiled(a, b, c, d);
    const unsigned depth = g_vmDepth;
    if (depth != 0)
    {
        // A notify or a thread started from inside a running script: its time is in the outer call's.
        g_vmDepth = depth + 1;
        const unsigned int result = VM_Run_Detour.GetOriginal<VM_Run_t>()(a, b, c, d);
        g_vmDepth = depth;
        return result;
    }

    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_vmDepth = 1;
    const unsigned int result = VM_Run_Detour.GetOriginal<VM_Run_t>()(a, b, c, d);
    g_vmDepth = 0;
    QueryPerformanceCounter(&t1);
    g_frameScriptTicks += t1.QuadPart - t0.QuadPart;
    ++g_frameVmCalls;
    return result;
}

void SV_UpdateBots_Hook();
void SV_SendPhase_Hook();
void SV_WaitServer_Hook();
enum
{
    HOOK_WAIT,
    HOOK_BOTTHINKS,
    HOOK_SEND,
    HOOK_COUNT
};
SwitchedHook g_hooks[HOOK_COUNT] = {
    {"SV_WaitServer", SWITCH_HOOK_WAIT, SV_WAIT_SERVER, SV_WAIT_SERVER_WORDS, 8, SV_WaitServer_Hook},
    {"SV_UpdateBots", SWITCH_HOOK_BOTTHINKS, SV_UPDATE_BOTS, SV_UPDATE_BOTS_WORDS, 4, SV_UpdateBots_Hook},
    {"send phase", SWITCH_HOOK_SEND, SV_SEND_PHASE, SV_SEND_PHASE_WORDS, 8, SV_SendPhase_Hook},
};

void SV_UpdateBots_Hook()
{
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_hooks[HOOK_BOTTHINKS].detour.GetOriginal<VoidFunction_t>()();
    QueryPerformanceCounter(&t1);
    g_frameBotsTicks += t1.QuadPart - t0.QuadPart;
}

// Test clients' next snapshot time one second ahead (see the top of the file).
void HoldBotSnapshots()
{
    client_t *const list = *svs_clients;
    int count = *svs_numclients;
    if (list == nullptr || count <= 0)
        return;
    if (count > static_cast<int>(STAT_CLIENTS))
        count = STAT_CLIENTS;
    const int hold = *SVS_TIME + BOT_SNAPSHOT_HOLD_MS;
    for (int i = 0; i < count; ++i)
    {
        client_t &cl = list[i];
        if (cl.header.state < CLIENT_STATE_CONNECTED || cl.header.netchan.remoteAddress.type != NA_BOT)
            continue;
        *reinterpret_cast<int *>(reinterpret_cast<char *>(&cl) + CLIENT_NEXT_SNAPSHOT_TIME) = hold;
    }
}

void SV_SendPhase_Hook()
{
    if (CodxeSwitchOn(SWITCH_BOT_NOSNAP))
        HoldBotSnapshots();
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_hooks[HOOK_SEND].detour.GetOriginal<VoidFunction_t>()();
    QueryPerformanceCounter(&t1);
    g_frameSendTicks += t1.QuadPart - t0.QuadPart;
}

// ---- main thread's wait for the server ----
struct WaitCaller
{
    uint32_t lr;
    uint32_t waits;
    LONGLONG ticks;
};
struct WaitWindow
{
    uint32_t calls, waits;
    LONGLONG ticks, worst;
    WaitCaller callers[WAIT_CALLERS];
};
volatile LONG g_waitWanted = 0; // set by the main thread
DWORD g_mainThread = 0;         // the thread that draws the frames
WaitWindow g_waitSecond, g_waitTen;

void NoteWait(WaitWindow &w, uint32_t lr, LONGLONG ticks)
{
    ++w.calls;
    // A call that did not have to wait returns at once; only a real wait (over 0.1 ms) is a wait.
    if (ticks * 10000 < g_frequency)
        return;
    ++w.waits;
    w.ticks += ticks;
    if (ticks > w.worst)
        w.worst = ticks;
    for (unsigned i = 0; i < WAIT_CALLERS; ++i)
    {
        WaitCaller &c = w.callers[i];
        if (c.lr == lr || c.lr == 0)
        {
            c.lr = lr;
            ++c.waits;
            c.ticks += ticks;
            return;
        }
    }
}

void SV_WaitServer_Hook()
{
    // The detour branches here without linking: the link register still holds the caller's return address.
    const uint32_t lr = reinterpret_cast<uint32_t>(_ReturnAddress());
    if (!g_waitWanted || GetCurrentThreadId() != g_mainThread)
    {
        g_hooks[HOOK_WAIT].detour.GetOriginal<VoidFunction_t>()();
        return;
    }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_hooks[HOOK_WAIT].detour.GetOriginal<VoidFunction_t>()();
    QueryPerformanceCounter(&t1);
    NoteWait(g_waitSecond, lr, t1.QuadPart - t0.QuadPart);
    NoteWait(g_waitTen, lr, t1.QuadPart - t0.QuadPart);
}

void SummariseWait(WaitWindow &w, MainWaitSummary &out)
{
    out.calls = w.calls;
    out.waits = w.waits;
    out.totalUs = TicksToUs(w.ticks);
    out.worstUs = TicksToUs(w.worst);
    out.topLr = 0;
    out.topUs = 0;
    out.topWaits = 0;
    for (unsigned i = 0; i < WAIT_CALLERS && w.callers[i].lr != 0; ++i)
    {
        const uint32_t us = TicksToUs(w.callers[i].ticks);
        if (us >= out.topUs)
        {
            out.topLr = w.callers[i].lr;
            out.topUs = us;
            out.topWaits = w.callers[i].waits;
        }
    }
    ZeroMemory(&w, sizeof(w));
}

bool CodeIs(uint32_t address, const uint32_t *words, unsigned count)
{
    const uint32_t *const code = reinterpret_cast<const uint32_t *>(address);
    if (!MmIsAddressValid(const_cast<uint32_t *>(code)) || !MmIsAddressValid(const_cast<uint32_t *>(code + count - 1)))
        return false;
    for (unsigned i = 0; i < count; ++i)
        if (code[i] != words[i])
            return false;
    return true;
}

void SetHook(SwitchedHook &h, bool on)
{
    if (on == h.installed)
        return;
    if (on)
    {
        if (!h.codeKnown || !CodeIs(h.address, h.words, h.wordCount))
            return;
        h.detour = Detour(reinterpret_cast<void *>(h.address), h.hook);
        h.detour.Install();
        h.installed = true;
    }
    else
    {
        h.detour.Remove();
        h.installed = false;
    }
}

// ---- main thread ----
// A consistent copy of a record; false when the server thread kept writing.
bool ReadRecord(const Record &record, Record &copy)
{
    for (unsigned attempt = 0; attempt < 4; ++attempt)
    {
        const LONG before = record.serial;
        if (before & 1)
            continue;
        __lwsync();
        memcpy(&copy, &record, sizeof(copy));
        __lwsync();
        if (record.serial == before)
            return before != 0;
    }
    return false;
}

LONG g_loggedSerial = 0;
LONG g_loggedProfileSerial = 0;
ProfileRecord g_profileCopy; // main thread

// Two lines (thread time, calls) and a count line for each finished profile record. Main thread.
void LogProfile()
{
    bool copied = false;
    for (unsigned attempt = 0; attempt < 4 && !copied; ++attempt)
    {
        const LONG before = g_profileRecord.serial;
        if (before & 1)
            continue;
        if (before == 0 || before == g_loggedProfileSerial)
            return;
        __lwsync();
        memcpy(&g_profileCopy, &g_profileRecord, sizeof(g_profileCopy));
        __lwsync();
        if (g_profileRecord.serial == before)
        {
            g_loggedProfileSerial = before;
            copied = true;
        }
    }
    if (!copied)
        return;
    const ProfileRecord &p = g_profileCopy;
    static char line[1400];
    int used = _snprintf_s(line, sizeof(line), _TRUNCATE,
                           "[codxe][IW5][DevTools] scripts %u frames: script %u.%u ms/frame, of it %u.%u ms in threads "
                           "by the function they resumed in (ms/frame, runs/frame):",
                           p.frames, p.scriptUs / 1000, p.scriptUs % 1000 / 100, p.coveredUs / 1000,
                           p.coveredUs % 1000 / 100);
    for (unsigned i = 0; i < p.timeCount && used > 0; ++i)
    {
        const int more = _snprintf_s(line + used, sizeof(line) - used, _TRUNCATE, "%s %s %u.%02u %u.%u", i ? ";" : "",
                                     p.time[i].name, p.time[i].value / 1000, p.time[i].value % 1000 / 10,
                                     p.time[i].runs / 10, p.time[i].runs % 10);
        if (more < 0)
            break;
        used += more;
    }
    DevToolsLog("%s\n", line);
    used = _snprintf_s(line, sizeof(line), _TRUNCATE,
                       "[codxe][IW5][DevTools] scripts %u frames: %u calls/frame (%u not counted), most called "
                       "(calls/frame):",
                       p.frames, p.callsPerFrame, p.callsDropped);
    for (unsigned i = 0; i < p.callCount && used > 0; ++i)
    {
        const int more = _snprintf_s(line + used, sizeof(line) - used, _TRUNCATE, "%s %s %u.%u", i ? ";" : "",
                                     p.calls[i].name, p.calls[i].value / 10, p.calls[i].value % 10);
        if (more < 0)
            break;
        used += more;
    }
    DevToolsLog("%s\n", line);
    DevToolsLog("[codxe][IW5][DevTools] scripts: %u functions in %u script files known (%u not noted)\n", p.funcs,
                p.files, p.funcsDropped);
}
} // namespace

unsigned ServerMapSerial()
{
    return static_cast<unsigned>(g_mapSerial);
}

bool ServerRunningHere()
{
    return g_installed && g_mapSerial != 0 && GetTickCount() - g_lastFrameTick < STALE_MS;
}

void ServerStatsNoteBotJoin(LONGLONG connectTicks, LONGLONG gameStateTicks, LONGLONG enterTicks)
{
    if (!g_installed)
        return;
    Window *const windows[2] = {&g_short, &g_long};
    for (unsigned i = 0; i < 2; ++i)
    {
        Window &w = *windows[i];
        ++w.joins;
        if (connectTicks > w.joinConnectWorst)
            w.joinConnectWorst = connectTicks;
        if (gameStateTicks > w.joinStateWorst)
            w.joinStateWorst = gameStateTicks;
        if (enterTicks > w.joinEnterWorst)
            w.joinEnterWorst = enterTicks;
    }
}

void ServerStatsNotePings(LONGLONG ticks)
{
    g_framePingsTicks += ticks;
}

bool MainWaitRead(bool overlayOn, MainWaitSummary &second, MainWaitSummary *tenSeconds)
{
    // The thread that draws is the main thread; only its waits are counted.
    g_mainThread = GetCurrentThreadId();
    const bool wasOn = g_waitWanted != 0;
    g_waitWanted = overlayOn && g_hooks[HOOK_WAIT].installed ? 1 : 0;
    if (!wasOn)
    {
        ZeroMemory(&g_waitSecond, sizeof(g_waitSecond));
        ZeroMemory(&g_waitTen, sizeof(g_waitTen));
    }
    SummariseWait(g_waitSecond, second);
    if (tenSeconds != nullptr)
        SummariseWait(g_waitTen, *tenSeconds);
    return g_hooks[HOOK_WAIT].installed;
}

void ServerHooksFrame()
{
    if (!g_installed || ServerRunningHere())
        return;
    for (unsigned i = 0; i < HOOK_COUNT; ++i)
    {
        SwitchedHook &h = g_hooks[i];
        const bool wanted = h.codeKnown && CodxeSwitchOn(h.which);
        if (wanted == h.installed)
            continue;
        if (g_hookChanges >= HOOK_CHANGES)
            continue;
        ++g_hookChanges;
        if (!wanted)
        {
            if (i == HOOK_WAIT)
                g_waitWanted = 0;
            if (i == HOOK_SEND)
                g_frameSendTicks = 0;
            if (i == HOOK_BOTTHINKS)
                g_frameBotsTicks = 0;
        }
        SetHook(h, wanted);
        codxe_log::Print("[codxe][IW5][DevTools] hook %s (%08X) %s by its dvar (%u of %u changes this launch)\n",
                         h.name, static_cast<unsigned>(h.address), h.installed ? "installed" : "removed",
                         g_hookChanges, HOOK_CHANGES);
    }
}

void ScriptProfileWanted(bool on)
{
    g_profileWanted = on ? 1 : 0;
}

void ScriptProfileScriptsReloading()
{
    InterlockedExchange(&g_profileResetPending, 1);
}

void ServerStatsInstall()
{
    if (g_installed)
        return;
    if (!CodeIs(G_RUNFRAME, G_RUNFRAME_WORDS, 4) || !CodeIs(VM_RUN, VM_RUN_WORDS, 4))
    {
        codxe_log::Print("[codxe][IW5][DevTools] server numbers off: unexpected code at %08X or %08X\n",
                         static_cast<unsigned>(G_RUNFRAME), static_cast<unsigned>(VM_RUN));
        return;
    }

    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_frequency = frequency.QuadPart;
    g_loopCodeKnown = CodeIs(LOOP_CODE, LOOP_CODE_WORDS, 4);
    ZeroMemory(&g_short, sizeof(g_short));
    ZeroMemory(&g_long, sizeof(g_long));
    ZeroMemory(&g_shortRecord, sizeof(g_shortRecord));
    ZeroMemory(&g_longRecord, sizeof(g_longRecord));
    g_loggedSerial = 0;
    g_lastFrameEnd = 0;
    g_lastGameTime = 0;
    g_vmDepth = 0;
    g_tracesWanted = 0;

    G_RunFrame_Detour = Detour(reinterpret_cast<void *>(G_RUNFRAME), G_RunFrame_Hook);
    G_RunFrame_Detour.Install();
    VM_Run_Detour = Detour(reinterpret_cast<void *>(VM_RUN), VM_Run_Hook);
    VM_Run_Detour.Install();
    g_installed = true;

    // The rest of the turn and the main thread's wait: each only when its code is the code it was written for and
    // its dvar (cx_hook_*, on unless set off before) wants it.
    g_framePingsTicks = g_frameBotsTicks = g_frameSendTicks = 0;
    g_waitWanted = 0;
    ZeroMemory(&g_waitSecond, sizeof(g_waitSecond));
    ZeroMemory(&g_waitTen, sizeof(g_waitTen));
    for (unsigned i = 0; i < HOOK_COUNT; ++i)
    {
        SwitchedHook &h = g_hooks[i];
        h.codeKnown = CodeIs(h.address, h.words, h.wordCount);
        h.installed = false;
        SetHook(h, CodxeSwitchOn(h.which));
        codxe_log::Print("[codxe][IW5][DevTools] hook %s (%08X): %s\n", h.name, static_cast<unsigned>(h.address),
                         !h.codeKnown ? "off: unexpected code" : h.installed ? "on" : "off by its dvar");
    }

    // The script profile needs the loader's two routines as well; without them the server numbers still run.
    g_profileHooks = CodeIs(SCR_ADD_LABEL, SCR_ADD_LABEL_WORDS, 4) && CodeIs(SCR_LOAD_FILE, SCR_LOAD_FILE_WORDS, 4);
    g_profileWanted = 0;
    g_profiling = false;
    g_profileResetPending = 0;
    ProfileResetLists();
    ClearResume();
    ZeroMemory(&g_profileRecord, sizeof(g_profileRecord));
    if (g_profileHooks)
    {
        Scr_AddLabel_Detour = Detour(reinterpret_cast<void *>(SCR_ADD_LABEL), Scr_AddLabel_Hook);
        Scr_AddLabel_Detour.Install();
        Scr_LoadScriptFile_Detour = Detour(reinterpret_cast<void *>(SCR_LOAD_FILE), Scr_LoadScriptFile_Hook);
        Scr_LoadScriptFile_Detour.Install();
    }
    codxe_log::Print("[codxe][IW5][DevTools] script profile %s (cx_drawfps_scripts with cx_drawfps; script loader "
                     "%08X, labels %08X)\n",
                     g_profileHooks ? "ready" : "off: unexpected code", static_cast<unsigned>(SCR_LOAD_FILE),
                     static_cast<unsigned>(SCR_ADD_LABEL));
    codxe_log::Print("[codxe][IW5][DevTools] server numbers on: game frame %08X, script machine %08X, loop numbers %s\n",
                     static_cast<unsigned>(G_RUNFRAME), static_cast<unsigned>(VM_RUN),
                     g_loopCodeKnown ? "read" : "not read (unexpected code)");
}

void ServerStatsRemove()
{
    if (!g_installed)
        return;
    g_tracesWanted = 0;
    g_profileWanted = 0;
    UnwrapTraces();
    if (g_profiling)
        ScriptCallCountSet(false);
    g_profiling = false;
    if (g_profileHooks)
    {
        Scr_LoadScriptFile_Detour.Remove();
        Scr_AddLabel_Detour.Remove();
        g_profileHooks = false;
    }
    g_waitWanted = 0;
    for (unsigned i = HOOK_COUNT; i-- > 0;)
        SetHook(g_hooks[i], false);
    VM_Run_Detour.Remove();
    G_RunFrame_Detour.Remove();
    g_installed = false;
}

unsigned ServerStatsFrame(bool overlayOn, char (*lines)[SERVER_LINE_SIZE], unsigned count)
{
    if (!g_installed)
        return 0;
    g_tracesWanted = overlayOn ? 1 : 0;

    // One line every ten seconds while the overlay is on, and without it for ten seconds that had a late turn.
    Record r;
    if (g_longRecord.serial != g_loggedSerial && ReadRecord(g_longRecord, r))
    {
        g_loggedSerial = r.serial;
        if (overlayOn || r.loopLate != 0 || r.loopWorstMs > 50 || r.gameWorstUs > 50000)
            DevToolsLog("[codxe][IW5][DevTools] server %us: %u frames, clients %u (bots %u); turn avg %u.%u ms, "
                             "worst %u ms, late(>50ms) %u of %u; game frame avg %u.%u ms, worst %u.%u ms; script avg "
                             "%u.%u ms, worst %u.%u ms, %u runs/frame; traces %u/frame (most %u), %u.%u ms/frame; "
                             "snapshot gap %u to %u ms; clock behind %d ms, most %d ms; dropped slots not freed %u; outside the "
                             "game frame: pings avg %u.%u ms, worst %u.%u ms, bot thinks avg %u.%u ms, worst %u.%u ms, "
                             "send avg %u.%u ms, worst %u.%u ms%s\n",
                             (r.windowMs + 500) / 1000, r.frames, r.clients, r.bots, r.loopAvgUs / 1000,
                             r.loopAvgUs % 1000 / 100, r.loopWorstMs, r.loopLate, r.loopTurns, r.gameAvgUs / 1000,
                             r.gameAvgUs % 1000 / 100, r.gameWorstUs / 1000, r.gameWorstUs % 1000 / 100,
                             r.scriptAvgUs / 1000, r.scriptAvgUs % 1000 / 100, r.scriptWorstUs / 1000,
                             r.scriptWorstUs % 1000 / 100, r.vmCallsAvg, r.tracesAvg, r.tracesWorst,
                             r.traceAvgUs / 1000, r.traceAvgUs % 1000 / 100, (r.gapMinUs + 500) / 1000,
                             (r.gapMaxUs + 500) / 1000, r.behindMs, r.behindMaxMs, r.zombies,
                             r.pingsAvgUs / 1000, r.pingsAvgUs % 1000 / 100, r.pingsWorstUs / 1000,
                             r.pingsWorstUs % 1000 / 100, r.botsAvgUs / 1000, r.botsAvgUs % 1000 / 100,
                             r.botsWorstUs / 1000, r.botsWorstUs % 1000 / 100, r.sendAvgUs / 1000,
                             r.sendAvgUs % 1000 / 100, r.sendWorstUs / 1000, r.sendWorstUs % 1000 / 100,
                             overlayOn ? "" : " (traces not counted)");
        if (r.joins != 0)
            DevToolsLog("[codxe][IW5][DevTools] bot joins %us: %u, longest parts: connect %u.%u ms, game state "
                             "%u.%u ms, enter world %u.%u ms\n",
                             (r.windowMs + 500) / 1000, r.joins, r.joinConnectWorstUs / 1000,
                             r.joinConnectWorstUs % 1000 / 100, r.joinStateWorstUs / 1000,
                             r.joinStateWorstUs % 1000 / 100, r.joinEnterWorstUs / 1000,
                             r.joinEnterWorstUs % 1000 / 100);
    }

    if (g_profileRecord.serial != g_loggedProfileSerial)
        LogProfile();

    if (!overlayOn || lines == nullptr || count < 3)
        return 0;
    if (!ReadRecord(g_shortRecord, r) || GetTickCount() - r.stampMs > STALE_MS)
        return 0;

    Record ten;
    const bool haveTen = ReadRecord(g_longRecord, ten) && GetTickCount() - ten.stampMs < 12 * SHORT_MS;
    _snprintf_s(lines[0], SERVER_LINE_SIZE, _TRUNCATE, "SV %u/s | turn %u.%ums | worst %ums | late %u | 10s worst %ums late %u",
                r.frames, r.loopAvgUs / 1000, r.loopAvgUs % 1000 / 100, r.loopWorstMs, r.loopLate,
                haveTen ? ten.loopWorstMs : 0, haveTen ? ten.loopLate : 0);
    char dropped[16] = "";
    if (r.zombies != 0)
        _snprintf_s(dropped, sizeof(dropped), _TRUNCATE, " drop %u", r.zombies);
    _snprintf_s(lines[1], SERVER_LINE_SIZE, _TRUNCATE,
                "game %u.%ums max %u | script %u.%ums max %u | traces %u %u.%ums | bots %u/%u%s", r.gameAvgUs / 1000,
                r.gameAvgUs % 1000 / 100, (r.gameWorstUs + 500) / 1000, r.scriptAvgUs / 1000,
                r.scriptAvgUs % 1000 / 100, (r.scriptWorstUs + 500) / 1000, r.tracesAvg, r.traceAvgUs / 1000,
                r.traceAvgUs % 1000 / 100, r.bots, r.clients, dropped);
    _snprintf_s(lines[2], SERVER_LINE_SIZE, _TRUNCATE, "snap gap %u-%ums | clock behind %dms max %d | 10s gap max %ums behind max %d",
                (r.gapMinUs + 500) / 1000, (r.gapMaxUs + 500) / 1000, r.behindMs, r.behindMaxMs,
                haveTen ? (ten.gapMaxUs + 500) / 1000 : 0, haveTen ? ten.behindMaxMs : 0);
    if (count < 4 || (!g_hooks[HOOK_BOTTHINKS].installed && !g_hooks[HOOK_SEND].installed))
        return 3;
    _snprintf_s(lines[3], SERVER_LINE_SIZE, _TRUNCATE, "pings %u.%ums max %u | bot thinks %u.%ums max %u | send %u.%ums max %u",
                r.pingsAvgUs / 1000, r.pingsAvgUs % 1000 / 100, (r.pingsWorstUs + 500) / 1000, r.botsAvgUs / 1000,
                r.botsAvgUs % 1000 / 100, (r.botsWorstUs + 500) / 1000, r.sendAvgUs / 1000, r.sendAvgUs % 1000 / 100,
                (r.sendWorstUs + 500) / 1000);
    return 4;
}
} // namespace mp
} // namespace iw5
