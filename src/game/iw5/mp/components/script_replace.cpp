#include "pch.h"
#include "common/log.h"
#include "script_replace.h"

// The position swap, called from the stub below with the position of the function a script call is about to enter.
// Script thread, on the game's stack: no heap, no file call, no floating point.
// <top> is the machine's value stack top at that place (its frame word at r31 + 0x2034): the call's first parameter.
extern "C" const unsigned char *Iw5ScriptReplacedPos(const unsigned char *pos, iw5::mp::ScriptStackValue *top);

namespace iw5
{
namespace mp
{
namespace
{
// How the TU24 script machine calls a script function (read from its code, 0x822C0950):
//
//   A function value is a variable of type 9 whose value is the address of the function's first bytecode byte.
//   The call instructions carry that position as a relative offset or take it from a function value on the stack.
//   Plain calls, method calls, thread and child thread calls, and the same through a function value, all set r29
//   (the read position) to the function's first byte and then join at 0x822C24A8, where the machine stores the
//   caller's frame and goes back to its instruction loop:
//
//     822C24A8  dcbt  0, r29            a cache hint for the bytecode about to be read
//     822C24AC  lwz   r11, 0x2030(r31)  the caller's local variable count ...
//     822C24B0  lwz   r10, 0x000C(r27)
//     822C24B4  stw   r11, 0x0008(r10)  ... into its frame
//     822C24B8  ...
//
//   From 0x822C24A8 to the loop head no volatile register is read before it is written, and the loop head is
//   also reached from instructions that call routines, so r0, r3-r12, the link and count registers and the
//   volatile condition fields hold nothing the machine still needs there.
//
//   Every path to 0x822C24A8 has stored the value stack top in the machine's frame (r31 + 0x2034, 0x83447EA8; the
//   loop head reads it back from there): the call's parameters are on it, the first one at the top (a call pushes
//   them last to first), the object of a method call already taken off.
//
// The hook replaces those four instructions with a jump to CallSiteStub, which gives r29 and that top to
// Iw5ScriptReplacedPos, takes the answer back into r29, runs the three displaced instructions that do work and continues at 0x822C24B8.
// Functions the game itself starts by handle (the game mode's main, the callbacks of the callback script, a mod
// script's main and init) do not pass this place; what they call does.
const uint32_t CALL_SITE = 0x822C24A8;
const uint32_t CALL_SITE_WORDS[4] = {0x7C00EA2C, 0x817F2030, 0x815B000C, 0x916A0008};

// Builtin parameters (the machine's public state at 0x83452C00): the top of the value stack, parameter 0 first,
// each value 8 bytes (value, type).
struct ScriptValue
{
    uint32_t value;
    uint32_t type;
};
ScriptValue *const *const SCRIPT_TOP = reinterpret_cast<ScriptValue *const *>(0x83452C10);
const uint32_t SCRIPT_TYPE_FUNCTION = 9;

const unsigned MAX_REPLACEMENTS = 64;
const unsigned MAX_LOG_LINES = 24; // per map: replacements and refusals

struct Replacement
{
    const unsigned char *from;
    const unsigned char *to;
};
Replacement g_table[MAX_REPLACEMENTS];
unsigned g_count = 0;
// Every <from> lies in [g_low, g_high]; most calls are answered by this range alone. Empty while low > high.
const unsigned char *g_low = reinterpret_cast<const unsigned char *>(1);
const unsigned char *g_high = nullptr;
unsigned g_redirected = 0;
unsigned g_logLines = 0;
bool g_patched = false;
bool g_codeRefused = false;

// Call counts for the script profile (devtools_server.cpp, cx_drawfps_scripts): how often each script function is
// entered, by the position of its first byte. Server thread only (the script machine and the start of a game frame).
// Open addressing; a call that finds no slot within PROBES steps is counted as dropped.
struct CallCount
{
    const unsigned char *pos;
    uint32_t calls;
};
const unsigned CALL_SLOTS = 2048; // a power of two
const unsigned CALL_SLOTS_USABLE = CALL_SLOTS * 3 / 4;
const unsigned PROBES = 8;
CallCount g_calls[CALL_SLOTS];
unsigned g_callsUsed = 0;
uint32_t g_callsDropped = 0;
bool g_counting = false;

// The entry watch (ScriptEntryWatchSet). The positions change only while the machine is stopped (script load).
const unsigned MAX_WATCHED = 4;
ScriptEntryResolve g_watchResolve = nullptr;
ScriptEntryFilter g_watchFilter = nullptr;
const unsigned char *g_watchPos[MAX_WATCHED];
unsigned g_watchCount = 0;

// Runs inside the script machine, in place of the four instructions at CALL_SITE.
__declspec(naked) void CallSiteStub()
{
    __asm {
        mr r3, r29
        lwz r4, 0x2034(r31)
        bl Iw5ScriptReplacedPos
        mr r29, r3
        lwz r11, 0x2030(r31)
        lwz r10, 0x000C(r27)
        stw r11, 0x0008(r10)
        lis r12, 0x822C
        ori r12, r12, 0x24B8
        mtctr r12
        bctr
    }
}

void WriteCode(const uint32_t *words)
{
    volatile uint32_t *const code = reinterpret_cast<volatile uint32_t *>(CALL_SITE);
    // Only the script machine runs this code, and the callers of this routine are on its thread (a builtin) or
    // run while it is stopped (script shutdown and load, teardown). The first word goes last all the same.
    for (int k = 3; k >= 0; --k)
        code[k] = words[k];
    KeFlushCacheRange(reinterpret_cast<void *>(CALL_SITE), 16);
}

bool Patch()
{
    if (g_patched)
        return true;
    if (g_codeRefused)
        return false;
    const uint32_t *const code = reinterpret_cast<const uint32_t *>(CALL_SITE);
    for (unsigned k = 0; k < 4; ++k)
        if (code[k] != CALL_SITE_WORDS[k])
        {
            g_codeRefused = true;
            codxe_log::Print("[codxe][IW5][GSC] replacefunc refused: unexpected code at %08X (%08X); the game's "
                             "script machine is left as it is\n",
                             static_cast<unsigned>(CALL_SITE + 4 * k), static_cast<unsigned>(code[k]));
            return false;
        }
    uint32_t jump[4]; // lis r0; ori r0; mtctr r0; bctr
    if (Detour::WriteFarBranch(nullptr, CallSiteStub, false, false) != sizeof(jump))
        return false;
    Detour::WriteFarBranch(jump, CallSiteStub, false, false);
    WriteCode(jump);
    g_patched = true;
    return true;
}

void Unpatch()
{
    if (!g_patched)
        return;
    if (MmIsAddressValid(reinterpret_cast<void *>(CALL_SITE)))
        WriteCode(CALL_SITE_WORDS);
    g_patched = false;
}

bool LogLine()
{
    if (g_logLines >= MAX_LOG_LINES)
        return false;
    ++g_logLines;
    return true;
}

void Refuse(const char *reason)
{
    if (LogLine())
        codxe_log::Print("[codxe][IW5][GSC] replacefunc refused: %s\n", reason);
    Scr_AddInt(0);
}
} // namespace

void GScr_ReplaceFunc()
{
    if (Scr_GetNumParam() != 2)
    {
        Refuse("it takes two functions, the one to replace and the one to run instead");
        return;
    }
    const ScriptValue *const top = *SCRIPT_TOP;
    if (top[0].type != SCRIPT_TYPE_FUNCTION || top[-1].type != SCRIPT_TYPE_FUNCTION)
    {
        Refuse("a parameter is not a function (write ::name or path\\to\\script::name)");
        return;
    }
    const unsigned char *const from = reinterpret_cast<const unsigned char *>(top[0].value);
    const unsigned char *const to = reinterpret_cast<const unsigned char *>(top[-1].value);
    if (!from || !to || !MmIsAddressValid(const_cast<unsigned char *>(from)) ||
        !MmIsAddressValid(const_cast<unsigned char *>(to)))
    {
        Refuse("a function is not in loaded memory");
        return;
    }
    if (from == to)
    {
        Refuse("both parameters are the same function");
        return;
    }

    unsigned slot = g_count;
    for (unsigned i = 0; i < g_count; ++i)
        if (g_table[i].from == from)
            slot = i;
    if (slot >= MAX_REPLACEMENTS)
    {
        Refuse("64 functions are already replaced");
        return;
    }
    if (!Patch())
    {
        Scr_AddInt(0); // Patch logged the reason, once
        return;
    }
    // The stub may already be in place (an earlier replacement): the entry is complete before it is counted and
    // before the range lets a call reach it.
    g_table[slot].to = to;
    if (slot == g_count)
    {
        g_table[slot].from = from;
        g_count = slot + 1;
        if (from < g_low)
            g_low = from;
        if (from > g_high)
            g_high = from;
    }
    if (LogLine())
        codxe_log::Print("[codxe][IW5][GSC] replacefunc: calls of the function at %08X now run the one at %08X "
                         "(%u replaced)\n",
                         static_cast<unsigned>(reinterpret_cast<uint32_t>(from)),
                         static_cast<unsigned>(reinterpret_cast<uint32_t>(to)), g_count);
    Scr_AddInt(1);
}

void ReplaceFuncReset(const char *when)
{
    const unsigned count = g_count, redirected = g_redirected;
    const bool patched = g_patched;
    // While calls are counted the place stays patched without replacements; the next game frame patches it again.
    const bool counting = g_counting;
    g_counting = false;
    // The entry watch keeps the place until it is cleared (it is asked for its positions at each script load).
    const bool watching = g_watchCount != 0;
    if (!watching)
        Unpatch();
    g_low = reinterpret_cast<const unsigned char *>(1);
    g_high = nullptr;
    g_count = 0;
    g_redirected = 0;
    g_logLines = 0;
    if (count || (patched && !counting && !watching))
        codxe_log::Print("[codxe][IW5][GSC] replacefunc: %u replacement(s) undone at %s, %u call(s) were redirected; "
                         "%s\n",
                         count, when, redirected,
                         watching ? "the place stays patched for the entry watch"
                                  : "the game's script machine is as it was");
}

void ScriptEntryWatchSet(ScriptEntryResolve resolve, ScriptEntryFilter filter)
{
    if (!resolve || !filter)
        return;
    // Nothing is watched before the next script load asks for the positions.
    g_watchFilter = filter;
    g_watchResolve = resolve;
}

void ScriptEntryWatchClear()
{
    g_watchResolve = nullptr;
    g_watchCount = 0;
    g_watchFilter = nullptr;
    if (g_count == 0 && !g_counting)
        Unpatch();
}

void ScriptEntryWatchLoad()
{
    g_watchCount = 0;
    const ScriptEntryResolve resolve = g_watchResolve;
    const unsigned char *positions[MAX_WATCHED] = {};
    unsigned count = resolve ? resolve(positions, MAX_WATCHED) : 0;
    if (count > MAX_WATCHED)
        count = MAX_WATCHED;
    for (unsigned i = 0; i < count; ++i)
        if (!positions[i] || !MmIsAddressValid(const_cast<unsigned char *>(positions[i])))
            count = 0; // a position outside loaded memory: nothing is watched
    if (!count)
    {
        // Left patched by the last map's watch: put back unless replacefunc or the call counts use the place.
        if (g_count == 0 && !g_counting)
            Unpatch();
        return;
    }
    if (!Patch())
        return; // refused: logged once by Patch
    for (unsigned i = 0; i < count; ++i)
        g_watchPos[i] = positions[i];
    g_watchCount = count; // the positions are complete before they are counted
}
void ScriptCallCountSet(bool on)
{
    if (on == g_counting)
        return;
    if (on)
    {
        if (!Patch())
            return; // refused: logged once by Patch
        g_counting = true;
        return;
    }
    g_counting = false;
    if (g_count == 0 && !g_watchCount)
        Unpatch();
}

unsigned ScriptCallCountTop(ScriptCallTop *out, unsigned max, uint32_t *total, uint32_t *dropped)
{
    uint32_t sum = 0;
    for (unsigned i = 0; i < CALL_SLOTS; ++i)
        sum += g_calls[i].calls;
    unsigned n = 0;
    for (; n < max; ++n)
    {
        unsigned best = CALL_SLOTS;
        for (unsigned i = 0; i < CALL_SLOTS; ++i)
            if (g_calls[i].calls != 0 && (best == CALL_SLOTS || g_calls[i].calls > g_calls[best].calls))
                best = i;
        if (best == CALL_SLOTS)
            break;
        out[n].pos = g_calls[best].pos;
        out[n].calls = g_calls[best].calls;
        g_calls[best].calls = 0; // taken; the table is cleared below
    }
    if (total)
        *total = sum;
    if (dropped)
        *dropped = g_callsDropped;
    ZeroMemory(g_calls, sizeof(g_calls));
    g_callsUsed = 0;
    g_callsDropped = 0;
    return n;
}
} // namespace mp
} // namespace iw5

// Script thread, inside the machine: integers only.
static void NoteScriptCall(const unsigned char *pos)
{
    using namespace iw5::mp;
    unsigned slot = ((reinterpret_cast<uint32_t>(pos) >> 2) * 2654435761u) >> 21; // 11 bits: CALL_SLOTS
    for (unsigned k = 0; k < PROBES; ++k, slot = (slot + 1) & (CALL_SLOTS - 1))
    {
        CallCount &c = g_calls[slot];
        if (c.pos == pos)
        {
            ++c.calls;
            return;
        }
        if (c.pos == nullptr)
        {
            if (g_callsUsed >= CALL_SLOTS_USABLE)
                break;
            ++g_callsUsed;
            c.pos = pos;
            c.calls = 1;
            return;
        }
    }
    ++g_callsDropped;
}

// One level only: the function that runs instead is entered even when it has itself been replaced, so no chain of
// replacements can loop. A replacement that calls the function it replaces calls itself.
extern "C" const unsigned char *Iw5ScriptReplacedPos(const unsigned char *pos, iw5::mp::ScriptStackValue *top)
{
    using namespace iw5::mp;
    // The watch looks at the parameters of the function the call names, before any replacement.
    const unsigned watched = g_watchCount;
    for (unsigned i = 0; i < watched; ++i)
        if (g_watchPos[i] == pos)
        {
            const ScriptEntryFilter filter = g_watchFilter;
            if (filter && top)
                filter(i, top);
            break;
        }
    const unsigned char *result = pos;
    if (pos >= g_low && pos <= g_high)
    {
        const unsigned count = g_count;
        for (unsigned i = 0; i < count; ++i)
            if (g_table[i].from == pos)
            {
                ++g_redirected;
                result = g_table[i].to;
                break;
            }
    }
    // The function that runs is counted (the replacement, when there is one).
    if (g_counting)
        NoteScriptCall(result);
    return result;
}
