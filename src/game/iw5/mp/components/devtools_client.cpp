#include "pch.h"
#include "common/log.h"
#include "devtools.h"

// ---------------------------------------------------------------------------------------------------------------
// Client frame split (cx_drawfps, cx_hook_clientframe)
//
// The overlay's first two lines time the main thread from one screen draw to the next. That point moves inside the
// frame (the work before the draw changes from frame to frame), so a frame counted over 17.5 ms there is not always a
// late frame on the screen. This file adds what the screen sees and where the main thread's time goes:
//
// - The frame wait (0x8240CF78). Once a frame the main thread waits in it, either from CL_Frame (0x82175DC8+0x60) or
//   from the renderer's frame start (0x8240D300+0x30), whichever comes first (flag 0x82676D24). It waits, running
//   worker commands meanwhile (0x824372C0), until the render thread has at most one frame not yet swapped
//   (0x8240CF28: issued 0x83CFC80C minus swapped 0x83CFC804), and then until the deadline com_maxfps leaves
//   (Com_Frame 0x822A2110 stores the milliseconds left in 0x83CFC818; 1000 / 60 = 16 ms, so with r_vsync the swap
//   count, not the deadline, holds the main thread back). Time inside it is "wait"; the time between leaving it and
//   entering it again is "work"; the time between two exits is the main thread's paced frame.
// - The swaps. The game's swap callback (0x8240C5B8, set with the device at 0x8240C6B0) stores the time base (mftb)
//   of each swap in a ring of eight (0x83D00170, index = swap count & 7), a word of the swap status (+0x10) in a
//   second ring (0x83D001B0), then adds one to the swap count (0x83CFC804). Reading the rings needs no hook: the time
//   between two swaps is what the screen shows; with r_vsync one over 20 ms is a missed vertical blank.
// - Com_EventLoop (0x822A1A98), and the screen draw (devtools.cpp times SCR_DrawScreenField, which draws the cgame
//   frame and the UI). A frame longer than 40 ms between two draws is logged with its parts.
// ---------------------------------------------------------------------------------------------------------------
namespace iw5
{
namespace mp
{
namespace
{
typedef int (*IntFunction_t)();

const uint32_t FRAME_WAIT = 0x8240CF78;
const uint32_t FRAME_WAIT_WORDS[4] = {0x7D8802A6, 0x4814B359, 0x9421FF80, 0x4BF5700D};
const uint32_t EVENT_LOOP = 0x822A1A98;
const uint32_t EVENT_LOOP_WORDS[4] = {0x7D8802A6, 0x482B6841, 0x9421FF30, 0x3D408208};

const volatile uint32_t *const SWAP_COUNT = reinterpret_cast<const volatile uint32_t *>(0x83CFC804);
const volatile unsigned __int64 *const SWAP_TIMES = reinterpret_cast<const volatile unsigned __int64 *>(0x83D00170);
const volatile uint32_t *const SWAP_STATUS = reinterpret_cast<const volatile uint32_t *>(0x83D001B0);
const uint32_t SWAP_RING = 8;
// Entries this far behind the count are safe to read: the callback writes entry (count & 7) before it adds one.
const uint32_t SWAP_SAFE = 6;

const float SWAP_MISS_MS = 20.0f;
const float LONG_FRAME_MS = 40.0f;
const unsigned LONG_LOGS_PER_TEN = 4;
const unsigned BUCKETS = 3;
const float BUCKET_MS[BUCKETS] = {17.5f, 20.0f, 25.0f};
const unsigned HOOK_CHANGES = 8;

struct Hook
{
    const char *name;
    uint32_t address;
    const uint32_t *words;
    void *hook;
    bool installed;
    Detour detour;
};

int FrameWait_Hook();
int EventLoop_Hook();
enum
{
    HOOK_FRAME_WAIT,
    HOOK_EVENT_LOOP,
    HOOK_COUNT
};
Hook g_hooks[HOOK_COUNT] = {
    {"frame wait", FRAME_WAIT, FRAME_WAIT_WORDS, FrameWait_Hook},
    {"Com_EventLoop", EVENT_LOOP, EVENT_LOOP_WORDS, EventLoop_Hook},
};
unsigned g_hookChanges = 0;
bool g_started = false;

LONGLONG g_frequency = 0;
LONGLONG g_bucketTicks[BUCKETS] = {};
LONGLONG g_missTicks = 0;
LONGLONG g_longTicks = 0;
DWORD g_mainThread = 0;
bool g_wanted = false; // overlay on (main thread)

// Since the last draw (consumed by ClientSplitNoteDraw).
LONGLONG g_sinceWait = 0;
LONGLONG g_sinceEvents = 0;
LONGLONG g_sinceCodxe = 0;
unsigned g_sinceSwaps = 0;
LONGLONG g_sinceSwapWorst = 0;

LONGLONG g_lastExit = 0;
uint32_t g_lastSwap = 0;
bool g_swapSeen = false;

struct Window
{
    unsigned frames;
    LONGLONG workTicks, workWorst, waitTicks, waitWorst, pacedWorst;
    unsigned pacedOver[BUCKETS];
    unsigned swaps, swapMisses;
    LONGLONG swapWorst;
    uint32_t statusStepMin, statusStepMax;
    LONGLONG eventsWorst, drawWorst, codxeWorst;
    unsigned longFrames;
};
Window g_second, g_ten;
unsigned g_longLogs = 0;

bool CodeIs(uint32_t address, const uint32_t *words)
{
    const uint32_t *const code = reinterpret_cast<const uint32_t *>(address);
    if (!MmIsAddressValid(const_cast<uint32_t *>(code)) || !MmIsAddressValid(const_cast<uint32_t *>(code + 3)))
        return false;
    for (unsigned i = 0; i < 4; ++i)
        if (code[i] != words[i])
            return false;
    return true;
}

void ResetWindow(Window &w)
{
    ZeroMemory(&w, sizeof(w));
    w.statusStepMin = 0xFFFFFFFFu;
}

uint32_t TenthsMs(LONGLONG ticks)
{
    if (g_frequency <= 0 || ticks <= 0)
        return 0;
    return static_cast<uint32_t>((ticks * 10000 + g_frequency / 2) / g_frequency);
}

bool Counting()
{
    return g_wanted && GetCurrentThreadId() == g_mainThread;
}

int FrameWait_Hook()
{
    IntFunction_t original = g_hooks[HOOK_FRAME_WAIT].detour.GetOriginal<IntFunction_t>();
    if (!Counting())
        return original();
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const int result = original();
    QueryPerformanceCounter(&t1);
    const LONGLONG wait = t1.QuadPart - t0.QuadPart;
    g_sinceWait += wait;
    if (g_lastExit != 0)
    {
        const LONGLONG work = t0.QuadPart - g_lastExit;
        const LONGLONG paced = t1.QuadPart - g_lastExit;
        Window *const windows[2] = {&g_second, &g_ten};
        for (unsigned i = 0; i < 2; ++i)
        {
            Window &w = *windows[i];
            ++w.frames;
            w.workTicks += work;
            w.waitTicks += wait;
            if (work > w.workWorst)
                w.workWorst = work;
            if (wait > w.waitWorst)
                w.waitWorst = wait;
            if (paced > w.pacedWorst)
                w.pacedWorst = paced;
            for (unsigned b = 0; b < BUCKETS; ++b)
                if (paced > g_bucketTicks[b])
                    ++w.pacedOver[b];
        }
    }
    g_lastExit = t1.QuadPart;
    return result;
}

int EventLoop_Hook()
{
    IntFunction_t original = g_hooks[HOOK_EVENT_LOOP].detour.GetOriginal<IntFunction_t>();
    if (!Counting())
        return original();
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const int result = original();
    QueryPerformanceCounter(&t1);
    g_sinceEvents += t1.QuadPart - t0.QuadPart;
    return result;
}

// The swaps since the last look, from the game's own rings.
void ReadSwaps()
{
    const uint32_t count = *SWAP_COUNT;
    __lwsync(); // the callback writes the rings before the count
    if (!g_swapSeen)
    {
        g_swapSeen = true;
        g_lastSwap = count;
        return;
    }
    const uint32_t fresh = count - g_lastSwap;
    if (fresh == 0)
        return;
    // Swap k's interval needs entries k and k - 1; only entries within SWAP_SAFE of the count are read.
    uint32_t first = g_lastSwap;
    if (fresh > SWAP_SAFE - 1)
        first = count - (SWAP_SAFE - 1);
    for (uint32_t k = first; k != count; ++k)
    {
        const LONGLONG interval =
            static_cast<LONGLONG>(SWAP_TIMES[k & (SWAP_RING - 1)] - SWAP_TIMES[(k - 1) & (SWAP_RING - 1)]);
        const uint32_t step = SWAP_STATUS[k & (SWAP_RING - 1)] - SWAP_STATUS[(k - 1) & (SWAP_RING - 1)];
        if (interval <= 0 || interval > g_frequency)
            continue; // a pause or a reset of the device
        Window *const windows[2] = {&g_second, &g_ten};
        for (unsigned i = 0; i < 2; ++i)
        {
            Window &w = *windows[i];
            ++w.swaps;
            if (interval > w.swapWorst)
                w.swapWorst = interval;
            if (interval > g_missTicks)
                ++w.swapMisses;
            if (step < w.statusStepMin)
                w.statusStepMin = step;
            if (step > w.statusStepMax)
                w.statusStepMax = step;
        }
        ++g_sinceSwaps;
        if (interval > g_sinceSwapWorst)
            g_sinceSwapWorst = interval;
    }
    g_lastSwap = count;
}

void Start()
{
    g_started = true;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    g_frequency = frequency.QuadPart;
    for (unsigned b = 0; b < BUCKETS; ++b)
        g_bucketTicks[b] = static_cast<LONGLONG>(g_frequency * (BUCKET_MS[b] / 1000.0f));
    g_missTicks = static_cast<LONGLONG>(g_frequency * (SWAP_MISS_MS / 1000.0f));
    g_longTicks = static_cast<LONGLONG>(g_frequency * (LONG_FRAME_MS / 1000.0f));
    ResetWindow(g_second);
    ResetWindow(g_ten);
}

void SetHook(Hook &h, bool on)
{
    if (on == h.installed || g_hookChanges >= HOOK_CHANGES)
        return;
    if (on && !CodeIs(h.address, h.words))
    {
        if (g_hookChanges == 0)
            codxe_log::Print("[codxe][IW5][DevTools] hook %s (%08X) off: unexpected code\n", h.name,
                             static_cast<unsigned>(h.address));
        return;
    }
    ++g_hookChanges;
    if (on)
    {
        h.detour = Detour(reinterpret_cast<void *>(h.address), h.hook);
        h.detour.Install();
        g_lastExit = 0;
    }
    else
        h.detour.Remove();
    h.installed = on;
    codxe_log::Print("[codxe][IW5][DevTools] hook %s (%08X) %s (cx_hook_clientframe; %u of %u changes this launch)\n",
                     h.name, static_cast<unsigned>(h.address), on ? "installed" : "removed", g_hookChanges,
                     HOOK_CHANGES);
}
} // namespace

void ClientSplitFrame(bool overlayOn)
{
    if (!g_started)
        Start();
    g_mainThread = GetCurrentThreadId();
    // Both routines run on the main thread only and neither is on the stack while the screen draws, so the main
    // thread puts the hooks in and takes them out here.
    const bool hooksWanted = CodxeSwitchOn(SWITCH_HOOK_CLIENT);
    for (unsigned i = 0; i < HOOK_COUNT; ++i)
        SetHook(g_hooks[i], hooksWanted);
    const bool wanted = overlayOn;
    if (wanted && !g_wanted)
    {
        ResetWindow(g_second);
        ResetWindow(g_ten);
        g_lastExit = 0;
        g_swapSeen = false;
        g_sinceWait = g_sinceEvents = g_sinceCodxe = 0;
        g_sinceSwaps = 0;
        g_sinceSwapWorst = 0;
        g_longLogs = 0;
    }
    g_wanted = wanted;
}

void ClientSplitNoteCodxe(LONGLONG ticks)
{
    if (g_wanted)
        g_sinceCodxe += ticks;
}

void ClientSplitNoteDraw(LONGLONG frameTicks, LONGLONG drawTicks)
{
    if (!g_wanted)
        return;
    ReadSwaps();
    Window *const windows[2] = {&g_second, &g_ten};
    for (unsigned i = 0; i < 2; ++i)
    {
        Window &w = *windows[i];
        if (g_sinceEvents > w.eventsWorst)
            w.eventsWorst = g_sinceEvents;
        if (drawTicks > w.drawWorst)
            w.drawWorst = drawTicks;
        if (g_sinceCodxe > w.codxeWorst)
            w.codxeWorst = g_sinceCodxe;
    }
    if (frameTicks > g_longTicks && frameTicks < g_frequency * 10)
    {
        ++g_second.longFrames;
        ++g_ten.longFrames;
        if (g_longLogs < LONG_LOGS_PER_TEN)
        {
            ++g_longLogs;
            const LONGLONG rest = frameTicks - g_sinceEvents - g_sinceWait - drawTicks - g_sinceCodxe;
            const uint32_t f = TenthsMs(frameTicks), e = TenthsMs(g_sinceEvents), w = TenthsMs(g_sinceWait),
                           d = TenthsMs(drawTicks), c = TenthsMs(g_sinceCodxe), r = TenthsMs(rest),
                           s = TenthsMs(g_sinceSwapWorst);
            DevToolsLog("[codxe][IW5][DevTools] long frame %u.%u ms between two draws: Com_EventLoop %u.%u, frame "
                             "wait %u.%u, screen draw (cgame and UI) %u.%u, CodXe %u.%u, rest of the main thread "
                             "%u.%u; %u swap(s), longest %u.%u ms\n",
                             f / 10, f % 10, e / 10, e % 10, w / 10, w % 10, d / 10, d % 10, c / 10, c % 10, r / 10,
                             r % 10, g_sinceSwaps, s / 10, s % 10);
        }
    }
    g_sinceWait = g_sinceEvents = g_sinceCodxe = 0;
    g_sinceSwaps = 0;
    g_sinceSwapWorst = 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Frame pacing (cx_frame_nodelay)
//
// After the render-thread wait, the frame wait (0x8240CF78) can hold the main thread longer. With a frame still not
// swapped (issued 0x83CFC80C != swapped 0x83CFC804, the beq at +0xBC), it takes how long the render thread last
// waited for the swap before it (0x8243FA18: the device's swap status, between its stamps 0x83CFC81C and 0x83CFC808),
// at most 12 ms, less what the main thread already waited, and delays the main thread by that much. That times the
// main thread to hand its frame over just as the swap happens, in whole milliseconds: any frame whose work runs
// longer than the one before leaves the render thread less than a full frame before the next vertical blank. With
// the branch made unconditional the main thread is held only by the render thread (at most one frame not swapped)
// and by com_maxfps, so it hands over up to a frame early; input latency grows by up to that delay (12 ms at most).
// One word in place, main thread only (neither caller is on the stack while the screen draws).
// ---------------------------------------------------------------------------------------------------------------
namespace
{
volatile uint32_t *const DELAY_BRANCH = reinterpret_cast<volatile uint32_t *>(0x8240D034);
const uint32_t DELAY_BRANCH_STOCK = 0x419A0050; // beq cr6, +0x50: no frame waiting for its swap, no delay
const uint32_t DELAY_BRANCH_NEVER = 0x48000050; // b +0x50: never the delay
const uint32_t DELAY_BRANCH_BEFORE = 0x7CDF5838; // and r31, r6, r11 (the deadline from com_maxfps alone)
bool g_pacingChecked = false;
bool g_pacingKnown = false;
} // namespace

void FramePacingFrame()
{
    if (!g_pacingChecked)
    {
        g_pacingChecked = true;
        volatile uint32_t *const before = DELAY_BRANCH - 1;
        g_pacingKnown = MmIsAddressValid(const_cast<uint32_t *>(before)) && *before == DELAY_BRANCH_BEFORE &&
                        (*DELAY_BRANCH == DELAY_BRANCH_STOCK || *DELAY_BRANCH == DELAY_BRANCH_NEVER);
        if (!g_pacingKnown)
            codxe_log::Print("[codxe][IW5][DevTools] frame pacing (cx_frame_nodelay) off: unexpected code at %08X\n",
                             reinterpret_cast<unsigned>(DELAY_BRANCH));
    }
    if (!g_pacingKnown)
        return;
    const uint32_t want = CodxeSwitchOn(SWITCH_FRAME_NODELAY) ? DELAY_BRANCH_NEVER : DELAY_BRANCH_STOCK;
    if (*DELAY_BRANCH == want)
        return;
    *DELAY_BRANCH = want;
    KeFlushCacheRange(const_cast<uint32_t *>(DELAY_BRANCH), 4u);
    codxe_log::Print("[codxe][IW5][DevTools] frame pacing (cx_frame_nodelay): the frame wait's late-start delay %s\n",
                     want == DELAY_BRANCH_NEVER ? "off" : "back (stock)");
}

bool ClientSplitSecond(char *line, unsigned size, bool tenDone)
{
    const bool hooked = g_hooks[HOOK_FRAME_WAIT].installed;
    if (!g_wanted)
    {
        line[0] = 0;
        return false;
    }
    const Window &s = g_second;
    const uint32_t swapWorst = TenthsMs(s.swapWorst);
    if (hooked && s.frames != 0)
    {
        const uint32_t workAvg = TenthsMs(s.workTicks / s.frames), workMax = TenthsMs(s.workWorst),
                       waitAvg = TenthsMs(s.waitTicks / s.frames), waitMax = TenthsMs(s.waitWorst);
        _snprintf_s(line, size, _TRUNCATE,
                    "swap %u/s worst %u.%ums miss %u 10s %u | work %u.%u max %u.%u | wait %u.%u max %u.%u | paced>17.5 "
                    "%u",
                    s.swaps, swapWorst / 10, swapWorst % 10, s.swapMisses, g_ten.swapMisses, workAvg / 10, workAvg % 10,
                    workMax / 10, workMax % 10, waitAvg / 10, waitAvg % 10, waitMax / 10, waitMax % 10,
                    s.pacedOver[0]);
    }
    else
        _snprintf_s(line, size, _TRUNCATE, "swap %u/s worst %u.%ums miss %u 10s %u | frame wait not hooked", s.swaps,
                    swapWorst / 10, swapWorst % 10, s.swapMisses, g_ten.swapMisses);
    ResetWindow(g_second);

    if (tenDone)
    {
        const Window &t = g_ten;
        const uint32_t tw = TenthsMs(t.swapWorst), pw = TenthsMs(t.pacedWorst), wk = TenthsMs(t.workWorst),
                       wt = TenthsMs(t.waitWorst), ev = TenthsMs(t.eventsWorst), dr = TenthsMs(t.drawWorst),
                       cx = TenthsMs(t.codxeWorst);
        const uint32_t wa = t.frames ? TenthsMs(t.workTicks / t.frames) : 0,
                       ta = t.frames ? TenthsMs(t.waitTicks / t.frames) : 0;
        DevToolsLog("[codxe][IW5][DevTools] client split 10s: %u swaps, longest %u.%u ms, over 20 ms %u, status "
                         "word step %u-%u; main thread %u paced frames, over 17.5/20/25 ms %u/%u/%u, longest %u.%u ms; "
                         "work avg %u.%u ms, longest %u.%u; wait avg %u.%u ms, longest %u.%u; longest Com_EventLoop "
                         "%u.%u ms, screen draw %u.%u ms, CodXe %u.%u ms; frames over 40 ms between draws %u%s\n",
                         t.swaps, tw / 10, tw % 10, t.swapMisses, t.swaps ? t.statusStepMin : 0, t.statusStepMax,
                         t.frames, t.pacedOver[0], t.pacedOver[1], t.pacedOver[2], pw / 10, pw % 10, wa / 10, wa % 10,
                         wk / 10, wk % 10, ta / 10, ta % 10, wt / 10, wt % 10, ev / 10, ev % 10, dr / 10, dr % 10,
                         cx / 10, cx % 10, t.longFrames, hooked ? "" : " (frame wait not hooked)");
        ResetWindow(g_ten);
        g_longLogs = 0;
    }
    return true;
}
} // namespace mp
} // namespace iw5
