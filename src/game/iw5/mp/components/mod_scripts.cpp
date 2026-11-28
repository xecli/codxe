#include "pch.h"
#include "common/log.h"
#include "mod_scripts.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{
namespace
{
// How the TU24 game loads and starts its scripts (read from its code):
//
//   G_InitGame (0x822458B0), on a map start that is not a fast restart, calls GScr_LoadScripts (0x82261778). That
//   opens the script program, loads the code scripts, calls GScr_LoadGameTypeScript (0x82261358: the game mode's
//   script and the callback script, each with Scr_LoadScript 0x822B1EA8 and Scr_GetFunctionHandle 0x822B1920) and
//   the map's script (0x82261700), and closes the program (0x822B1F10), which resolves the calls between scripts.
//   Later in G_InitGame, on every map start and fast restart: Scr_LoadGameType (0x822665A8) runs the game mode's
//   main, 0x822513A8 the map's main and Scr_StartupGameType (0x822665E0) the start callback; each is
//   Scr_ExecThread (0x822C4148) on a handle followed by Scr_FreeThread (0x822BE930).
//
// A handle is the function's offset in the script memory: 2 MB (0x200000) at the address stored at 0x8388CEB8.
// The zone loader puts each script's compressed source and its bytecode there (the zone's script block). Zones
// take it from two ends: zones of the classes that stay (code, patch, common, and the mod's zone, which CodXe
// loads in that class) from the bottom, map and menu zones from the top. 0x8388CEC4 is the bottom mark and
// 0x8388CFD0 the top mark, as offsets; a zone's share is rounded up to 64 KB when its load ends. No TU24 load call
// frees the class the mod's zone is in, so its scripts stay loaded for the whole launch.
//
// A function is found by the number gsc-tool gives its name: main is 690 (the number the game itself asks for)
// and init is 704. The loader asks for a script by its name in lower case with forward slashes (0x822B69F8), so a
// script file under scripts/ must be named that way.
typedef void (*ScriptStage_t)();
typedef int (*Scr_LoadScript_t)(const char *name);
typedef int (*Scr_GetFunctionHandle_t)(const char *name, unsigned int function);
typedef int (*Scr_ExecThread_t)(int handle, unsigned int paramCount);
typedef void (*Scr_FreeThread_t)(int thread);

const ScriptStage_t GScr_LoadGameTypeScript = reinterpret_cast<ScriptStage_t>(0x82261358);
const ScriptStage_t Scr_LoadGameType = reinterpret_cast<ScriptStage_t>(0x822665A8);
const ScriptStage_t Scr_StartupGameType = reinterpret_cast<ScriptStage_t>(0x822665E0);
const Scr_LoadScript_t Scr_LoadScript = reinterpret_cast<Scr_LoadScript_t>(0x822B1EA8);
const Scr_GetFunctionHandle_t Scr_GetFunctionHandle = reinterpret_cast<Scr_GetFunctionHandle_t>(0x822B1920);
const Scr_ExecThread_t Scr_ExecThread = reinterpret_cast<Scr_ExecThread_t>(0x822C4148);
const Scr_FreeThread_t Scr_FreeThread = reinterpret_cast<Scr_FreeThread_t>(0x822BE930);

const unsigned int FUNCTION_MAIN = 690;
const unsigned int FUNCTION_INIT = 704;

const uint32_t *const SCRIPT_MEMORY_BASE = reinterpret_cast<const uint32_t *>(0x8388CEB8);
const uint32_t *const SCRIPT_MEMORY_BOTTOM = reinterpret_cast<const uint32_t *>(0x8388CEC4);
const uint32_t *const SCRIPT_MEMORY_TOP = reinterpret_cast<const uint32_t *>(0x8388CFD0);
const uint32_t SCRIPT_MEMORY_SIZE = 0x200000;

// The code the hooks and calls were written against: each routine's first words.
struct CodeCheck
{
    uint32_t address;
    uint32_t words[8];
    unsigned count;
};
const CodeCheck CODE[] = {
    // GScr_LoadGameTypeScript: mflr r12; bl __savegprlr_28; stwu r1, -0xC0(r1); ...
    {0x82261358, {0x7D8802A6, 0x482F6F7D, 0x9421FF40, 0x3D6082FA, 0x3D408202, 0x38800040, 0x38AA2618, 0x38610050}, 8},
    // Scr_LoadGameType: the handle at 0x82FF2DB8, Scr_ExecThread, Scr_FreeThread
    {0x822665A8, {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D6082FF, 0x38800000, 0x394B2DB0, 0x806A0008, 0x4805DB85}, 8},
    // Scr_StartupGameType: the handle at 0x82FF2DBC
    {0x822665E0, {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D6082FF, 0x38800000, 0x394B2DB0, 0x806A000C, 0x4805DB4D}, 8},
    // Scr_LoadScript
    {0x822B1EA8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FF90, 0x7C7F1B78, 0x38800800, 0x38610050, 0x48069F3D}, 8},
    // Scr_GetFunctionHandle
    {0x822B1920, {0x7D8802A6, 0x482A69B5, 0x9421FF80, 0x7C9D2378, 0x48005181, 0x3D608310, 0x7C641B78, 0x3BCB27D0}, 8},
    // Scr_ExecThread: lis r11; mr r5, r4; addi r10, r11; lwz r4, 0x1C(r10); b
    {0x822C4148, {0x3D608342, 0x7C852378, 0x394B1E08, 0x808A001C, 0x4BFFFF40, 0, 0, 0}, 5},
    // Scr_FreeThread: clrlwi r3, r3, 16; b
    {0x822BE930, {0x5463043E, 0x4BFFD29C, 0, 0, 0, 0, 0, 0}, 2},
};

const unsigned MAX_MODS = 8; // more than the overrides module reads (four base mods and the active mod)
const unsigned MAX_SCRIPTS = 64;
const unsigned NAME_CAPACITY = 64;
// The script memory the scripts/ entries of all mods may take together (compressed source and bytecode). A match on
// a stock map leaves 512 KB of the 2 MB free (patch_mp 640 KB and common_mp 768 KB at the bottom, the map's zone
// and its patch zone 64 KB each at the top, every share rounded up to 64 KB); the limit keeps 128 KB of that for
// maps that bring more.
const int MAX_SCRIPT_BYTES = 384 * 1024;
const int BYTECODE_ALIGNMENT = 32; // the zone loader aligns each script's bytecode
const unsigned DETAIL_MAP_STARTS = 3; // map starts whose per-script lines are logged
const unsigned MAX_NOTE_REFUSALS = 8; // refusal lines of the registration, per launch
const char FOLDER[] = "scripts/";

struct NotedScript
{
    char name[NAME_CAPACITY];
    const ScriptFile *asset; // the asset the game keeps (the registration wrote it back)
    int bytecodeLen;
    int memory;        // its share of the script memory: compressed source and bytecode
    bool loaded;       // the game's entry of that name holds this asset
    unsigned char mod; // the mod whose zone registered it (the overrides module's list: base mods, then the active)
    bool left;         // left out at the last map start: its mod's scripts did not fit
    // Valid from the script load of a map start until the next one.
    int mainHandle;
    int initHandle;
};
NotedScript g_scripts[MAX_SCRIPTS];
volatile unsigned g_count = 0;
unsigned char g_order[MAX_SCRIPTS]; // the scripts loaded at the last map start, in name order
unsigned g_orderCount = 0;
unsigned g_mapStarts = 0;
unsigned g_noteRefusals = 0;
bool g_hooked = false;

Detour GScr_LoadGameTypeScript_Detour;
Detour Scr_LoadGameType_Detour;
Detour Scr_StartupGameType_Detour;

char Lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool InFolder(const char *name)
{
    for (unsigned i = 0; FOLDER[i]; ++i)
        if (Lower(name[i]) != FOLDER[i])
            return false;
    return name[sizeof(FOLDER) - 1] != '\0';
}

int CompareNoCase(const char *a, const char *b)
{
    for (;; ++a, ++b)
    {
        const char x = Lower(*a), y = Lower(*b);
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            return 0;
    }
}

void NoteRefused(const char *name, const char *reason)
{
    if (g_noteRefusals < MAX_NOTE_REFUSALS)
        codxe_log::Print("[codxe][IW5][ModScripts] script %s refused: %s\n", name, reason);
    ++g_noteRefusals;
}

// Why a noted script cannot be given to the game's loader now, or null: the asset must still be the one the zone
// registered, with its bytecode inside the script memory.
const char *Unloadable(const NotedScript &s)
{
    if (!s.loaded)
        return "another loaded zone already carries a script of that name";
    const ScriptFile *const asset = s.asset;
    if (!asset || !MmIsAddressValid(const_cast<ScriptFile *>(asset)) || !asset->name ||
        !MmIsAddressValid(const_cast<char *>(asset->name)) || std::strcmp(asset->name, s.name) != 0)
        return "its asset is no longer loaded";
    const uint32_t base = *SCRIPT_MEMORY_BASE;
    const uint32_t bytecode = reinterpret_cast<uint32_t>(asset->bytecode);
    if (asset->bytecodeLen <= 0 || asset->bytecodeLen != s.bytecodeLen || !base || bytecode < base ||
        bytecode - base >= SCRIPT_MEMORY_SIZE ||
        static_cast<uint32_t>(asset->bytecodeLen) > SCRIPT_MEMORY_SIZE - (bytecode - base))
        return "its bytecode is not in the game's script memory";
    return nullptr;
}

// Inside the game's script load of a map start, after the game mode's scripts: every noted script goes through the
// game's loader and is asked for main and init. All of them or none: over a limit the mod's scripts are left out.
void LoadNotedScripts()
{
    const unsigned count = g_count;
    if (!count)
        return;
    const bool detail = g_mapStarts < DETAIL_MAP_STARTS;
    ++g_mapStarts;

    int memory = 0;
    int modMemory[MAX_MODS] = {};
    unsigned modScripts[MAX_MODS] = {};
    unsigned mods = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        NotedScript &s = g_scripts[i];
        s.left = false;
        memory += s.memory;
        modMemory[s.mod] += s.memory;
        if (!modScripts[s.mod]++)
            ++mods;
    }
    const uint32_t bottom = *SCRIPT_MEMORY_BOTTOM, top = *SCRIPT_MEMORY_TOP;
    const uint32_t room = top > bottom && top <= SCRIPT_MEMORY_SIZE ? top - bottom : 0;
    codxe_log::Print("[codxe][IW5][ModScripts] map start %u: %u script(s) under %s, %d bytes of script memory; "
                     "%u of %u bytes free\n",
                     g_mapStarts, count, FOLDER, memory, static_cast<unsigned>(room),
                     static_cast<unsigned>(SCRIPT_MEMORY_SIZE));
    if (mods <= 1)
    {
        if (memory > MAX_SCRIPT_BYTES)
        {
            codxe_log::Print("[codxe][IW5][ModScripts] mod scripts refused: %d bytes of script memory, the limit is "
                             "%d; none is run\n",
                             memory, MAX_SCRIPT_BYTES);
            return;
        }
    }
    else
    {
        // Several mods share the limit. They are counted in the order their zones load (the base mods, then the
        // active mod); a mod whose scripts do not fit in what the mods before it left is left out whole, and the
        // others run. Each zone's share of the game's script memory was rounded up to 64 KB when it loaded.
        int used = 0;
        for (unsigned m = 0; m < MAX_MODS; ++m)
        {
            if (!modScripts[m])
                continue;
            const bool fits = modMemory[m] <= MAX_SCRIPT_BYTES - used;
            if (detail || !fits)
                codxe_log::Print("[codxe][IW5][ModScripts] %s %s: %u script(s), %d bytes of script memory%s\n",
                                 OverridesModIsActive(m) ? "active mod" : "base mod", OverridesModNameAt(m),
                                 modScripts[m], modMemory[m], fits ? "" : "; refused, none of this mod's is run");
            if (fits)
            {
                used += modMemory[m];
                continue;
            }
            codxe_log::Print("[codxe][IW5][ModScripts] the mods before it use %d of the %d bytes all mods may take "
                             "together\n",
                             used, MAX_SCRIPT_BYTES);
            for (unsigned i = 0; i < count; ++i)
                if (g_scripts[i].mod == m)
                    g_scripts[i].left = true;
        }
    }

    // The mods in the order their zones load and, inside a mod, name order with letter case ignored (insertion
    // sort over indexes; the table itself is not moved). With one mod this is name order.
    unsigned char order[MAX_SCRIPTS];
    for (unsigned i = 0; i < count; ++i)
    {
        unsigned at = i;
        for (; at > 0; --at)
        {
            const NotedScript &before = g_scripts[order[at - 1]];
            if (before.mod < g_scripts[i].mod ||
                (before.mod == g_scripts[i].mod && CompareNoCase(before.name, g_scripts[i].name) <= 0))
                break;
            order[at] = order[at - 1];
        }
        order[at] = static_cast<unsigned char>(i);
    }

    // A script the game's loader stops on (a missing include, an unknown function) ends the map start with the
    // game's own error; the line before it then names the script.
    codxe_log::Flush();
    unsigned loaded = 0;
    for (unsigned k = 0; k < count; ++k)
    {
        NotedScript &s = g_scripts[order[k]];
        if (s.left)
            continue;
        const char *const reason = Unloadable(s);
        if (reason)
        {
            codxe_log::Print("[codxe][IW5][ModScripts] script %s refused: %s\n", s.name, reason);
            continue;
        }
        if (detail)
            codxe_log::Print("[codxe][IW5][ModScripts] loading script %s\n", s.name);
        if (!Scr_LoadScript(s.name))
        {
            codxe_log::Print("[codxe][IW5][ModScripts] script %s refused: the game's loader did not take it\n",
                             s.name);
            continue;
        }
        s.mainHandle = Scr_GetFunctionHandle(s.name, FUNCTION_MAIN);
        s.initHandle = Scr_GetFunctionHandle(s.name, FUNCTION_INIT);
        g_order[loaded++] = order[k];
        if (detail)
            codxe_log::Print("[codxe][IW5][ModScripts] script %s loaded: main %s, init %s\n", s.name,
                             s.mainHandle ? "yes" : "no", s.initHandle ? "yes" : "no");
    }
    g_orderCount = loaded;
    codxe_log::Print("[codxe][IW5][ModScripts] %u of %u script(s) loaded\n", loaded, count);
}

void GScr_LoadGameTypeScript_Hook()
{
    // The handles of the last map start belong to a script program that is gone.
    g_orderCount = 0;
    for (unsigned i = 0; i < MAX_SCRIPTS; ++i)
        g_scripts[i].mainHandle = g_scripts[i].initHandle = 0;
    GScr_LoadGameTypeScript_Detour.GetOriginal<ScriptStage_t>()();
    LoadNotedScripts();
}

// Runs main (or init) of every script loaded at the last script load, in name order, each as a thread of its own
// that is released at once, as the game does for its own entry points.
void RunEntryPoints(bool init)
{
    unsigned ran = 0;
    for (unsigned k = 0; k < g_orderCount; ++k)
    {
        const NotedScript &s = g_scripts[g_order[k]];
        const int handle = init ? s.initHandle : s.mainHandle;
        if (!handle)
            continue;
        Scr_FreeThread(Scr_ExecThread(handle, 0));
        ++ran;
    }
    if (g_orderCount)
        codxe_log::Print("[codxe][IW5][ModScripts] %s called in %u of %u script(s)\n", init ? "init" : "main", ran,
                         g_orderCount);
}

void Scr_LoadGameType_Hook()
{
    Scr_LoadGameType_Detour.GetOriginal<ScriptStage_t>()();
    RunEntryPoints(false);
}

void Scr_StartupGameType_Hook()
{
    Scr_StartupGameType_Detour.GetOriginal<ScriptStage_t>()();
    RunEntryPoints(true);
}

// The address of the first routine whose code is not the code this module was written against, or 0.
uint32_t UnexpectedCode()
{
    for (unsigned i = 0; i < ARRAYSIZE(CODE); ++i)
    {
        const uint32_t *const code = reinterpret_cast<const uint32_t *>(CODE[i].address);
        for (unsigned k = 0; k < CODE[i].count; ++k)
            if (code[k] != CODE[i].words[k])
                return CODE[i].address;
    }
    return 0;
}
} // namespace

void ModScriptsResetForLaunch()
{
    g_count = 0;
    g_orderCount = 0;
    g_mapStarts = 0;
    g_noteRefusals = 0;
    std::memset(g_scripts, 0, sizeof(g_scripts));
}

void ModScriptsNoteZoneScript(const char *name, const void *registered, bool loaded, unsigned mod)
{
    if (!g_hooked || !name || !registered || !InFolder(name) || mod >= MAX_MODS)
        return;
    if (std::strlen(name) >= NAME_CAPACITY)
    {
        NoteRefused(name, "its name is longer than 63 characters");
        return;
    }
    for (const char *c = name; *c; ++c)
        if ((*c >= 'A' && *c <= 'Z') || *c == '\\')
        {
            NoteRefused(name, "its name must be lower case with forward slashes");
            return;
        }
    const ScriptFile *const asset = static_cast<const ScriptFile *>(registered);
    if (asset->bytecodeLen <= 0 || !asset->bytecode || asset->compressedLen < 0)
    {
        NoteRefused(name, "it has no bytecode");
        return;
    }
    // A name noted before (the zone registered again) takes its slot again.
    unsigned slot = g_count;
    for (unsigned i = 0; i < g_count; ++i)
        if (CompareNoCase(g_scripts[i].name, name) == 0)
            slot = i;
    if (slot >= MAX_SCRIPTS)
    {
        NoteRefused(name, "the mod already has 64 scripts under scripts/");
        return;
    }
    if (slot < g_count && g_scripts[slot].mod != mod)
    {
        // Two mods carry a script of that name. The game has one entry for the name; the script that entry holds
        // is the one that can be loaded.
        const NotedScript &other = g_scripts[slot];
        const bool keep = other.loaded && !loaded;
        codxe_log::Print("[codxe][IW5][ModScripts] script %s is in mod %s and in mod %s: the one of %s is used\n", name,
                         OverridesModNameAt(other.mod), OverridesModNameAt(mod),
                         OverridesModNameAt(keep ? other.mod : mod));
        if (keep)
            return;
    }
    NotedScript &s = g_scripts[slot];
    std::memset(&s, 0, sizeof(s));
    std::memcpy(s.name, name, std::strlen(name) + 1);
    s.asset = asset;
    s.bytecodeLen = asset->bytecodeLen;
    s.memory = asset->compressedLen + ((asset->bytecodeLen + BYTECODE_ALIGNMENT - 1) & ~(BYTECODE_ALIGNMENT - 1));
    s.loaded = loaded;
    s.mod = static_cast<unsigned char>(mod);
    if (slot == g_count)
        g_count = slot + 1; // the slot is complete before it is counted
    char from[96] = "";
    if (!OverridesModIsActive(mod))
        _snprintf_s(from, sizeof(from), _TRUNCATE, " of base mod %s", OverridesModNameAt(mod));
    codxe_log::Print("[codxe][IW5][ModScripts] script %s noted from mod.ff%s: %d bytes of bytecode, %d of script "
                     "memory%s\n",
                     name, from, s.bytecodeLen, s.memory,
                     loaded ? "" : " (another zone's script of that name stays loaded)");
}

ModScripts::ModScripts()
{
    ModScriptsResetForLaunch();
    g_hooked = false;
    // A mod.ff of the active mod or of any base mod.
    bool anyFastfile = false;
    for (unsigned i = 0; i < OverridesModCount(); ++i)
        anyFastfile = anyFastfile || OverridesModFastfilePathAt(i)[0] != '\0';
    if (!anyFastfile)
    {
        codxe_log::Print(OverridesModCount() > 1 ? "[codxe][IW5][ModScripts] off: no mod has a mod.ff\n"
                                                 : "[codxe][IW5][ModScripts] off: the active mod has no mod.ff\n");
        return;
    }
    const uint32_t unexpected = UnexpectedCode();
    if (unexpected)
    {
        codxe_log::Print("[codxe][IW5][ModScripts] off: unexpected code at %08X; the mod's scripts are not run\n",
                         static_cast<unsigned>(unexpected));
        return;
    }
    GScr_LoadGameTypeScript_Detour = Detour(GScr_LoadGameTypeScript, GScr_LoadGameTypeScript_Hook);
    GScr_LoadGameTypeScript_Detour.Install();
    Scr_LoadGameType_Detour = Detour(Scr_LoadGameType, Scr_LoadGameType_Hook);
    Scr_LoadGameType_Detour.Install();
    Scr_StartupGameType_Detour = Detour(Scr_StartupGameType, Scr_StartupGameType_Hook);
    Scr_StartupGameType_Detour.Install();
    g_hooked = true;
    codxe_log::Print("[codxe][IW5][ModScripts] on: scripts under %s in mod.ff are loaded at each map start (at most "
                     "%u, %d bytes of script memory)\n",
                     FOLDER, MAX_SCRIPTS, MAX_SCRIPT_BYTES);
}

ModScripts::~ModScripts()
{
    g_hooked = false;
    Scr_StartupGameType_Detour.Remove();
    Scr_LoadGameType_Detour.Remove();
    GScr_LoadGameTypeScript_Detour.Remove();
    ModScriptsResetForLaunch();
}
} // namespace mp
} // namespace iw5
