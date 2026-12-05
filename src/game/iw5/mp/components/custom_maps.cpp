#include "pch.h"
#include "custom_maps.h"
#include "asset_pools.h"
#include "devtools.h"
#include "overrides.h"
#include "common/log.h"

#include <cstdarg>

#include "custom_maps/hooks/catalog_abi.h"
#include "custom_maps/hooks/continuations.h"
#include "custom_maps/hooks/entry_count.h"

// Markers around the menu code's writable data (see custom_maps/resident_state.h).
#pragma section(".cmst$a", read, write)
#pragma section(".cmst$z", read, write)
__declspec(allocate(".cmst$a")) unsigned char g_menu_state_begin[16] = {0};
__declspec(allocate(".cmst$z")) unsigned char g_menu_state_end[16] = {0};
extern "C" volatile LONG LoaderInside = 0;
extern "C" volatile LONG LoaderEntryMoves = 0;

// Bounded writer for every menu line (custom_maps/resident_state.h maps DbgPrint to it in the menu code).
extern "C" volatile LONG CustomMapsLogLines = 0;
const LONG CUSTOM_MAPS_LOG_LIMIT = 1500;
// One menu line to the debug link and the log file (level 'I', or 'D' for diagnostics), within the line limit.
static void CustomMapsEmit(char level, const char *text)
{
    const LONG line = InterlockedIncrement(&CustomMapsLogLines);
    if (line > CUSTOM_MAPS_LOG_LIMIT)
    {
        if (line == CUSTOM_MAPS_LOG_LIMIT + 1)
            codxe_log::Print("[codxe][IW5][CustomMaps] log limit of %d lines reached; further menu lines are not printed "
                             "until the next launch\n",
                             static_cast<int>(CUSTOM_MAPS_LOG_LIMIT));
        return;
    }
    codxe_log::DebugLine(text);
    codxe_log::Line(level, text);
}

extern "C" void CustomMapsLog(const char *format, ...)
{
    char text[384];
    va_list args;
    va_start(args, format);
    const int written = _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    if (written < 0)
        text[sizeof(text) - 2] = '\n';
    CustomMapsEmit('I', text);
}

// Diagnostic lines (raw words, step traces): written only when codxe:\diagnostics.txt was present at plugin start.
extern "C" void DiagPrint(const char *format, ...)
{
    if (!::iw5::mp::DevToolsDiagnostics())
        return;
    char text[384];
    va_list args;
    va_start(args, format);
    const int written = _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    if (written < 0)
        text[sizeof(text) - 2] = '\n';
    CustomMapsEmit('D', text);
}

// Entry points the engine stubs branch to. Their bodies live in custom_maps/ (the same translation
// units that shipped as the standalone loader); only the binding changed: the stubs are
// written here at plugin start instead of being baked into a mutated title image.
namespace iw5_normal_file
{
bool InitializeStandaloneProfile();
unsigned char *HeldPageArena();
void RestoreTitleWrites();
bool TakePageArena();
unsigned char *TakeImageCacheArena(std::uint32_t bytes, const char *&refused);
void StandaloneFrame(int localClient);
void StandaloneStart(int localClient);
unsigned StandalonePartyStartCustom();
const char *StandaloneCategoryMapName(int row);
const char *StandaloneCategoryMapText(unsigned client, uint32_t arg4, int row, int column, uint32_t arg7);
const char *StandaloneCategoryMapInfo(const char *column, const char *map);
int StandaloneCatalogCount(unsigned client, float feeder);
int StandaloneMapCount();
int StandaloneMapRow(int row);
int StandaloneMapRowByName(const char *name);
int StandaloneLobbyMapMaterial(int index);
const char *StandaloneMapImageByName(const char *name);
void StandaloneCatalogSelection(unsigned client, float feeder, int row);
const char *StandaloneCatalogText(unsigned client, CatalogNativeWord item, float feeder, int row, int column,
                                  CatalogNativeWord p8, CatalogNativeWord p9, CatalogNativeWord p10,
                                  CatalogNativeWord p54, CatalogNativeWord p5C, float auxiliary);
const char *StandaloneMapDisplayName(const char *map, const char *stock);
void NativeHeaderHook(void *output, void *record);
void NativeAuthRouteHook(unsigned __int64 argument);
} // namespace iw5_normal_file

extern "C" void LoaderFrame(int localClient)
{
    EntryInside inside;
    iw5_normal_file::StandaloneFrame(localClient);
}
extern "C" const char *LoaderCategoryMapName(int row)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneCategoryMapName(row);
}
extern "C" const char *LoaderCategoryMapText(unsigned client, uint32_t arg4, int row, int column, uint32_t arg7)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneCategoryMapText(client, arg4, row, column, arg7);
}
extern "C" const char *LoaderCategoryMapInfo(const char *column, const char *map)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneCategoryMapInfo(column, map);
}
extern "C" int LoaderCatalogCount(unsigned client, float feeder)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneCatalogCount(client, feeder);
}
extern "C" void LoaderCatalogSelection(unsigned client, float feeder, int row)
{
    EntryInside inside;
    iw5_normal_file::StandaloneCatalogSelection(client, feeder, row);
}
extern "C" const char *LoaderCatalogText(unsigned client, CatalogNativeWord item, float feeder, int row, int column,
                                         CatalogNativeWord p8, CatalogNativeWord p9, CatalogNativeWord p10,
                                         CatalogNativeWord p54, CatalogNativeWord p5C, float auxiliary)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneCatalogText(client, item, feeder, row, column, p8, p9, p10, p54, p5C, auxiliary);
}
extern "C" int LoaderMapCount()
{
    EntryInside inside;
    return iw5_normal_file::StandaloneMapCount();
}
extern "C" int LoaderMapRow(int row)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneMapRow(row);
}
extern "C" int LoaderMapRowByName(const char *name)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneMapRowByName(name);
}
extern "C" int LoaderLobbyMapMaterial(int index)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneLobbyMapMaterial(index);
}
extern "C" const char *LoaderMapImageByName(const char *name)
{
    EntryInside inside;
    return iw5_normal_file::StandaloneMapImageByName(name);
}
// getmapname (0x822F2580; the loading screen, the scoreboard and the pause menu): the game's answer first, then a
// catalog map outside the game's map table gets its long name (StandaloneMapDisplayName). Prologue: mflr r12;
// bl __savegprlr_28; stwu r1,-0x80(r1); mr r28,r3.
typedef const char *(*MapDisplayName_t)(const char *map);
const DWORD MAP_DISPLAY_NAME_ADDRESS = 0x822F2580;
const UINT32 MAP_DISPLAY_NAME_PROLOGUE[4] = {0x7D8802A6, 0x48265D55, 0x9421FF80, 0x7C7C1B78};
Detour MapDisplayName_Detour;
bool g_map_display_name_hooked = false;
const char *MapDisplayName_Hook(const char *map)
{
    EntryInside inside;
    const char *stock = MapDisplayName_Detour.GetOriginal<MapDisplayName_t>()(map);
    return iw5_normal_file::StandaloneMapDisplayName(map, stock);
}
// PMem_Init (0x82333150, once per title, the game's start-up thread): the game takes its physical memory pool. Right
// after it the custom maps page arena is taken from the top of that pool (title memory), before the game allocates
// anything from that end. Prologue: mflr r12; bl __savegprlr_28; stwu r1,-0x80(r1); li r29,-1.
// (One build had the address and words of another default_mp image, 0x82328EB0: the check below refused it and the page
// stayed off.)
typedef void (*PMemInit_t)();
const DWORD PMEM_INIT_ADDRESS = 0x82333150;
const UINT32 PMEM_INIT_PROLOGUE[4] = {0x7D8802A6, 0x48225185, 0x9421FF80, 0x3BA0FFFF};
Detour PMemInit_Detour;
bool g_pmem_init_hooked = false;
// Each step is on disk before the next one runs (FlushNow): a launch that stops here ends its log with the step.
volatile LONG g_pmem_init_calls = 0;
void PMemInit_Hook()
{
    const LONG call = InterlockedIncrement(&g_pmem_init_calls);
    codxe_log::Print("[codxe][IW5][CustomMaps] arena step 1: PMem_Init hook entered (call %d, thread %08X, process "
                     "type %u); calling the game's PMem_Init\n",
                     static_cast<int>(call), static_cast<unsigned>(GetCurrentThreadId()),
                     static_cast<unsigned>(KeGetCurrentProcessType()));
    codxe_log::FlushNow(1500);
    PMemInit_Detour.GetOriginal<PMemInit_t>()();
    codxe_log::Print("[codxe][IW5][CustomMaps] arena step 2: the game's PMem_Init returned\n");
    codxe_log::FlushNow(1500);
    if (call != 1)
    {
        codxe_log::Print("[codxe][IW5][CustomMaps] page arena not taken: PMem_Init ran again (call %d)\n",
                         static_cast<int>(call));
        return;
    }
    EntryInside inside;
    iw5_normal_file::TakePageArena();
    // The image cache right below the page arena (Overrides: the loose image files, read here once so stream level
    // changes copy them from memory). Only when the overrides module has image files; else nothing is taken.
    const std::uint32_t wanted = (::iw5::mp::OverridesImageCacheWanted() + 0xFFFFu) & ~0xFFFFu;
    if (wanted)
    {
        const char *refused = 0;
        unsigned char *const cache = iw5_normal_file::TakeImageCacheArena(wanted, refused);
        ::iw5::mp::OverridesImageCacheFill(cache, cache ? wanted : 0u, refused);
        codxe_log::FlushNow(1500);
    }
    codxe_log::Print("[codxe][IW5][CustomMaps] arena step 6: PMem_Init hook leaves; the title goes on\n");
    codxe_log::FlushNow(1500);
}
extern "C" void LoaderStart(int localClient)
{
    EntryInside inside;
    iw5_normal_file::StandaloneStart(localClient);
}
extern "C" void LoaderPartyStart()
{
    EntryInside inside;
    const unsigned decision = iw5_normal_file::StandalonePartyStartCustom();
    if (decision == 1)
        iw5_normal_file::StandaloneStart(0);
    if (decision)
        return; // 2: a catalog map in a mode its map.arena does not list, or Global Thermonuclear War without its
                // served script or on a map without a nuke site; refused before anything loads
    PartyStartOriginal();
}

namespace iw5
{
namespace mp
{
namespace tu24
{
// This plugin build contains none of the asset-substitution providers; the guard rechecks the
// engine on every operation regardless.
bool NormalFileSubstitutionsInactive()
{
    return true;
}
} // namespace tu24

namespace
{
bool g_installed = false;
// Run-length copy of the menu code's data as it was when the plugin was first constructed: pairs of
// (zero bytes to skip, literal bytes that follow). Taken once per boot; put back by Teardown.
unsigned char *g_state_copy = nullptr;
size_t g_state_copy_bytes = 0;
bool g_state_stuck = false;
// How the last teardown left the menu state, for the start line of the next launch.
enum LastTeardown
{
    TEARDOWN_NONE = 0, // no teardown since the module was loaded
    TEARDOWN_QUIET,    // reset, no thread was inside
    TEARDOWN_STOPPED,  // reset, the threads inside had been stopped by the title's exit
    TEARDOWN_KEPT      // kept (a thread inside still ran, or no copy): reset at the next start
};
LastTeardown g_last_teardown = TEARDOWN_NONE;
LONG g_last_teardown_inside = 0;
// A thread inside an entry that has not entered or left anything for this long has been stopped by the title's exit:
// the longest single frame measured on the console is about 390 ms (image writes in the first 30 s).
const DWORD TEARDOWN_STILL_MS = 1000;
const DWORD TEARDOWN_WAIT_MS = 3000;

unsigned char *StateBegin()
{
    return g_menu_state_begin + sizeof(g_menu_state_begin);
}
size_t StateBytes()
{
    return static_cast<size_t>(g_menu_state_end - StateBegin());
}

size_t EncodeState(unsigned char *out)
{
    const unsigned char *p = StateBegin();
    const size_t n = StateBytes();
    size_t i = 0, used = 0;
    while (i < n)
    {
        size_t zeros = 0;
        while (i + zeros < n && p[i + zeros] == 0)
            ++zeros;
        i += zeros;
        // A literal run ends at the first stretch of 16 zero bytes.
        size_t literal = 0, run = 0;
        while (i + literal < n && run < 16)
        {
            run = p[i + literal] == 0 ? run + 1 : 0;
            ++literal;
        }
        if (run >= 16)
            literal -= run;
        if (out)
        {
            const UINT32 header[2] = {static_cast<UINT32>(zeros), static_cast<UINT32>(literal)};
            memcpy(out + used, header, sizeof(header));
            memcpy(out + used + sizeof(header), p + i, literal);
        }
        used += 2 * sizeof(UINT32) + literal;
        i += literal;
    }
    return used;
}

void CaptureState()
{
    if (g_state_copy)
        return;
    g_state_copy_bytes = EncodeState(nullptr);
    g_state_copy = static_cast<unsigned char *>(malloc(g_state_copy_bytes ? g_state_copy_bytes : 1));
    if (g_state_copy)
        EncodeState(g_state_copy);
    DiagPrint("[codxe][IW5][CustomMaps] step=state-captured section=%08X bytes=%08X copy-bytes=%08X ok=%d\n",
             reinterpret_cast<DWORD>(StateBegin()), static_cast<DWORD>(StateBytes()),
             static_cast<DWORD>(g_state_copy_bytes), g_state_copy ? 1 : 0);
}

void RestoreState()
{
    unsigned char *p = StateBegin();
    const size_t n = StateBytes();
    size_t i = 0, used = 0;
    while (used + 2 * sizeof(UINT32) <= g_state_copy_bytes && i < n)
    {
        UINT32 header[2];
        memcpy(header, g_state_copy + used, sizeof(header));
        used += sizeof(header);
        if (header[0] > n - i || header[1] > n - i - header[0] || header[1] > g_state_copy_bytes - used)
            break;
        memset(p + i, 0, header[0]);
        memcpy(p + i + header[0], g_state_copy + used, header[1]);
        i += header[0] + header[1];
        used += header[1];
    }
    if (i < n)
        memset(p + i, 0, n - i);
}

// The sixteen TU24 entry sites. 'before' is the stock 16-byte prologue each site must still hold;
// the displaced prologues are replayed by the static continuations in custom_maps/.
struct EntrySite
{
    const char *role;
    UINT32 address;
    UINT32 before[4];
    void *target;
};

const EntrySite ENTRY_SITES[] = {
    {"frame", 0x82175EB8, {0x7D8802A6, 0x483E2419, 0x9421FF80, 0x3D608271}, (void *)&LoaderFrame},
    {"header",
     0x821AC230,
     {0x7D8802A6, 0x483AC089, 0x9421FEF0, 0x7C962378},
     (void *)&iw5_normal_file::NativeHeaderHook},
    {"auth",
     0x821AD040,
     {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D608289},
     (void *)&iw5_normal_file::NativeAuthRouteHook},
    {"start", 0x822EE0C8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0}, (void *)&LoaderStart},
    {"categoryMapName", 0x8230A090, {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D60830D}, (void *)&LoaderCategoryMapName},
    {"categoryMapText", 0x8230A2F0, {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x2B060001}, (void *)&LoaderCategoryMapText},
    {"categoryMapInfo", 0x822ED2C0, {0x7D8802A6, 0x4826B005, 0x9421FF60, 0x7C791B78}, (void *)&LoaderCategoryMapInfo},
    {"catalogCount", 0x822F6E80, {0x7D8802A6, 0x48261459, 0xDBE1FFD8, 0x9421FF80}, (void *)&LoaderCatalogCount},
    {"catalogText", 0x822F7398, {0x7D8802A6, 0x48260F35, 0xDBE1FFC0, 0x9421FF60}, (void *)&LoaderCatalogText},
    {"catalogSelection", 0x822F3EC8, {0x7D8802A6, 0x48264411, 0xDBE1FFD8, 0x9421FF80}, (void *)&LoaderCatalogSelection},
    {"partyStart", 0x82172EC0, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0}, (void *)&LoaderPartyStart},
    // The map list's row routines: the CUSTOM MAPS row is an extra row after BONUS MAPS.
    {"mapCount", 0x8230F648, {0x3D60836E, 0x38600000, 0x816B5AB4, 0x894B0008}, (void *)&LoaderMapCount},
    {"mapRow", 0x82309F80, {0x7D8802A6, 0x4824E34D, 0x9421FF70, 0x3D60830D}, (void *)&LoaderMapRow},
    {"mapRowByName", 0x8230A128, {0x7D8802A6, 0x4824E1A5, 0x9421FF70, 0x3D60830D}, (void *)&LoaderMapRowByName},
    // The lobby's map preview material by map index: answered only for a selected custom map.
    {"lobbyMapMaterial", 0x822ECF08, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0}, (void *)&LoaderLobbyMapMaterial},
    // The map image name by map name, which the lobby background turns into "<image>_vote".
    {"mapImageByName", 0x822ED1E0, {0x7D8802A6, 0x4826B0F5, 0x9421FF80, 0x7C7C1B78}, (void *)&LoaderMapImageByName},
};

bool SiteHoldsStockPrologue(const EntrySite &site)
{
    const UINT32 *words = reinterpret_cast<const UINT32 *>(site.address);
    for (int i = 0; i < 4; ++i)
        if (words[i] != site.before[i])
            return false;
    return true;
}

// Writes the four words of an entry site while threads of the title may be running them. A thread must never run
// some words of the old sequence and some of the new one, so the site is changed in three steps:
//   1. word 0 becomes a branch to itself. A thread that enters now waits on that word; a thread that is already
//      past word 0 runs on through the old words 1-3, which are still in place, and leaves the site.
//   2. after a pause that lets such a thread leave those three instructions, words 1-3 are written.
//   3. word 0 is written last. A waiting thread then runs the new sequence from its first word.
// Every step ends with a cache flush of what it wrote, so no thread keeps running a stale copy. One site at a
// time: only the callers of that one routine wait, for a few milliseconds, and they cannot hold back a thread that
// still has to leave another site. The caller runs at the highest thread priority meanwhile, so a waiting thread on
// the same hardware thread cannot keep it from finishing.
const UINT32 BRANCH_TO_SELF = 0x48000000;
const DWORD SITE_PAUSE_MS = 4;

void RewriteEntrySite(const EntrySite &site, const UINT32 *words)
{
    volatile UINT32 *code = reinterpret_cast<volatile UINT32 *>(site.address);
    code[0] = BRANCH_TO_SELF;
    KeFlushCacheRange(reinterpret_cast<void *>(site.address), 4);
    Sleep(SITE_PAUSE_MS);
    for (int k = 1; k < 4; ++k)
        code[k] = words[k];
    KeFlushCacheRange(reinterpret_cast<void *>(site.address + 4), 12);
    code[0] = words[0];
    KeFlushCacheRange(reinterpret_cast<void *>(site.address), 4);
}

class RewritePriority
{
  public:
    RewritePriority() : m_priority(GetThreadPriority(GetCurrentThread()))
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    }
    ~RewritePriority()
    {
        if (m_priority != THREAD_PRIORITY_ERROR_RETURN)
            SetThreadPriority(GetCurrentThread(), m_priority);
    }

  private:
    int m_priority;
    RewritePriority(const RewritePriority &);
    RewritePriority &operator=(const RewritePriority &);
};

// The menu code's state back to its start-up contents, so the next launch binds from scratch. The page arena is
// dropped with it: it is the title's memory (the top of its pool), which the title keeps until it exits (its menu
// registry may still point into the published page) and the next title's pool replaces. Only when no thread is inside
// the menu code.
void ResetState()
{
    unsigned char *arena = iw5_normal_file::HeldPageArena();
    RestoreState();
    DiagPrint("[codxe][IW5][CustomMaps] state-reset bytes=%08X arena=%08X\n", static_cast<DWORD>(StateBytes()),
              reinterpret_cast<DWORD>(arena));
}
} // namespace

// The module is being unloaded (no title runs): what CustomMaps keeps between titles goes back, the state copy. The
// page arena is title memory and went with the title.
void CustomMapsReleaseResident()
{
    free(g_state_copy);
    g_state_copy = nullptr;
    g_state_copy_bytes = 0;
}

bool CustomMaps::Installed()
{
    return g_installed;
}

bool CustomMaps::InstallEntryStubs()
{
    // Refuse unless every site still carries its stock prologue; a partially patched title is
    // never patched further. All-or-nothing keeps the subsystem's own byte verification meaningful.
    for (size_t i = 0; i < ARRAYSIZE(ENTRY_SITES); ++i)
    {
        if (!SiteHoldsStockPrologue(ENTRY_SITES[i]))
        {
            codxe_log::Print("[codxe][IW5][CustomMaps] entry site %s at %08X does not hold the stock prologue\n",
                             ENTRY_SITES[i].role, ENTRY_SITES[i].address);
            return false;
        }
    }
    // The frame entry drives the menu and checks the other sites, so it is written last: it never runs while
    // another site still holds stock code.
    RewritePriority priority;
    for (size_t i = ARRAYSIZE(ENTRY_SITES); i-- > 0;)
    {
        // lis r11 / ori r11 / mtctr r11 / bctr: byte-identical to the fixed stubs the subsystem verifies.
        UINT32 stub[4];
        Detour::WriteFarBranchEx(stub, ENTRY_SITES[i].target, false, false, POWERPC_BRANCH_OPTIONS_ALWAYS, 0, 11);
        RewriteEntrySite(ENTRY_SITES[i], stub);
    }
    return true;
}

CustomMaps::CustomMaps()
{
    // The plugin is built before the title's first instruction, so no thread of this title is inside an entry yet,
    // and the threads of the previous title ended with it: the counters start from zero whatever the last teardown
    // saw. A state the last teardown kept is reset here, so every launch binds from scratch.
    const LONG inherited = LoaderInside;
    InterlockedExchange(&LoaderInside, 0);
    InterlockedExchange(&LoaderEntryMoves, 0);
    if (g_state_stuck)
    {
        g_state_stuck = false;
        if (g_state_copy)
            ResetState();
        codxe_log::Print("[codxe][IW5][CustomMaps] launch state: reset now (the last teardown kept it with %d thread(s) "
                         "inside; %d at this start)\n",
                         static_cast<int>(g_last_teardown_inside), static_cast<int>(inherited));
    }
    else if (g_last_teardown == TEARDOWN_NONE)
        codxe_log::Print("[codxe][IW5][CustomMaps] launch state: fresh (first launch of this module)\n");
    else
        codxe_log::Print("[codxe][IW5][CustomMaps] launch state: reset by the last teardown (%s, %d thread(s) "
                         "inside)\n",
                         g_last_teardown == TEARDOWN_STOPPED ? "threads stopped by the title's exit" : "no thread inside",
                         static_cast<int>(g_last_teardown_inside));
    InterlockedExchange(&CustomMapsLogLines, 0);
    AssetPoolsReset(); // extra pool entries of an earlier title went with it
    CaptureState();
    // Bind the resident continuations and hook table to this module, then expose the entry stubs.
    // Activation itself is driven by the frame entry through the subsystem's startup state machine,
    // exactly as in the standalone deployment.
    // The sites are checked before anything is bound: a title whose entry code is not the stock code is left alone
    // with nothing to undo.
    bool sites = true;
    for (size_t i = 0; i < ARRAYSIZE(ENTRY_SITES); ++i)
    {
        if (SiteHoldsStockPrologue(ENTRY_SITES[i]))
            continue;
        sites = false;
        codxe_log::Print("[codxe][IW5][CustomMaps] entry site %s at %08X does not hold the stock prologue\n",
                         ENTRY_SITES[i].role, ENTRY_SITES[i].address);
    }
    const bool bound = sites && iw5_normal_file::InitializeStandaloneProfile();
    const bool stubs = sites && bound && InstallEntryStubs();
    g_installed = bound && stubs;
    // A binding without its entry stubs is taken back (no stub was written, so no thread is inside): the next
    // launch starts from scratch instead of finding the module bound and refusing until a reboot.
    if (sites && !g_installed && g_state_copy)
        ResetState();
    // The page arena comes from the game's pool once the game has set it up (the plugin is built before that).
    InterlockedExchange(&g_pmem_init_calls, 0);
#if defined(IW5_NO_PAGE_ARENA)
    // The fallback build: no hook on PMem_Init, no page arena, no CUSTOM MAPS page. Everything else is the same.
    codxe_log::Print("[codxe][IW5][CustomMaps] page arena compiled out (IW5_NO_PAGE_ARENA): PMem_Init is not hooked, "
                     "the Custom Maps page stays off\n");
#else
    if (g_installed && std::memcmp(reinterpret_cast<const void *>(PMEM_INIT_ADDRESS), PMEM_INIT_PROLOGUE,
                                   sizeof(PMEM_INIT_PROLOGUE)) == 0)
    {
        PMemInit_Detour = Detour(reinterpret_cast<void *>(PMEM_INIT_ADDRESS), PMemInit_Hook);
        g_pmem_init_hooked = PMemInit_Detour.Install();
    }
    if (g_installed && !g_pmem_init_hooked)
    {
        // The words found are logged: a wrong address or a wrong expected word shows in one console log.
        UINT32 found[4] = {0, 0, 0, 0};
        if (MmIsAddressValid(reinterpret_cast<void *>(PMEM_INIT_ADDRESS)))
            std::memcpy(found, reinterpret_cast<const void *>(PMEM_INIT_ADDRESS), sizeof(found));
        codxe_log::Print("[codxe][IW5][CustomMaps] PMem_Init at %08X not hooked (%s; found %08X %08X %08X %08X): no "
                         "page arena, the Custom Maps page stays off\n",
                         PMEM_INIT_ADDRESS,
                         std::memcmp(found, PMEM_INIT_PROLOGUE, sizeof(found)) == 0 ? "the hook was not installed"
                                                                                    : "not the stock code",
                         found[0], found[1], found[2], found[3]);
    }
    else if (g_installed)
        codxe_log::Print("[codxe][IW5][CustomMaps] PMem_Init at %08X hooked: the page arena is taken when the game "
                         "sets up its pool\n",
                         PMEM_INIT_ADDRESS);
#endif
    if (g_installed && std::memcmp(reinterpret_cast<const void *>(MAP_DISPLAY_NAME_ADDRESS), MAP_DISPLAY_NAME_PROLOGUE,
                                   sizeof(MAP_DISPLAY_NAME_PROLOGUE)) == 0)
    {
        MapDisplayName_Detour = Detour(reinterpret_cast<void *>(MAP_DISPLAY_NAME_ADDRESS), MapDisplayName_Hook);
        g_map_display_name_hooked = MapDisplayName_Detour.Install();
    }
    if (g_installed && !g_map_display_name_hooked)
        codxe_log::Print("[codxe][IW5][CustomMaps] map display name at %08X not hooked (not the stock code)\n",
                         MAP_DISPLAY_NAME_ADDRESS);
    codxe_log::Print("[codxe][IW5][CustomMaps] sites=%d bound=%d stubs=%d frame=%08X\n", sites ? 1 : 0, bound ? 1 : 0,
                     stubs ? 1 : 0, reinterpret_cast<DWORD>(&LoaderFrame));
}

CustomMaps::~CustomMaps()
{
    // Teardown runs first, from the plugin destructor, before the other modules remove their patches.
}

void CustomMaps::Teardown()
{
    AssetPoolsReset(); // the extra pool entries are the title's memory and go with it
    DiagPrint("[codxe][IW5][CustomMaps] teardown step=begin installed=%d inside=%d thread=%08X\n", g_installed ? 1 : 0,
             static_cast<int>(LoaderInside), GetCurrentThreadId());
    if (!g_installed)
    {
        DiagPrint("[codxe][IW5][CustomMaps] teardown step=done nothing-installed\n");
        return;
    }
    // 1. No new entries: every site gets its stock prologue back, the frame entry first.
    if (g_map_display_name_hooked)
    {
        MapDisplayName_Detour.Remove();
        g_map_display_name_hooked = false;
    }
    if (g_pmem_init_hooked)
    {
        PMemInit_Detour.Remove();
        g_pmem_init_hooked = false;
    }
    unsigned restored = 0;
    {
        RewritePriority priority;
        for (size_t i = 0; i < ARRAYSIZE(ENTRY_SITES); ++i)
        {
            RewriteEntrySite(ENTRY_SITES[i], ENTRY_SITES[i].before);
            if (SiteHoldsStockPrologue(ENTRY_SITES[i]))
                ++restored;
        }
    }
    g_installed = false;
    DiagPrint("[codxe][IW5][CustomMaps] teardown step=prologues-restored sites=%u of %u\n", restored,
             static_cast<unsigned>(ARRAYSIZE(ENTRY_SITES)));
    // 2. Threads that were already inside leave on their own. The count includes the game routines the entries
    // wrap (the whole per-frame routine, the fastfile open and read start), and the teardown runs from the title's
    // exit, after the kernel has stopped the title's threads wherever they were: a thread stopped inside never
    // leaves (11-28: inside=2 for the whole 3 s in a title that was only loading). So the wait ends either when
    // nothing is inside, or when the threads inside have not entered or left anything for TEARDOWN_STILL_MS (no
    // stock frame takes that long): they no longer run. Bounded either way.
    const DWORD start = GetTickCount();
    unsigned quiet = 0;
    LONG moves = LoaderEntryMoves;
    DWORD still_since = start;
    bool stopped = false;
    while (GetTickCount() - start < TEARDOWN_WAIT_MS)
    {
        quiet = LoaderInside == 0 ? quiet + 1 : 0;
        if (quiet >= 5)
            break;
        const LONG now = LoaderEntryMoves;
        if (now != moves)
        {
            moves = now;
            still_since = GetTickCount();
        }
        else if (LoaderInside != 0 && GetTickCount() - still_since >= TEARDOWN_STILL_MS)
        {
            stopped = true;
            break;
        }
        Sleep(10);
    }
    const LONG inside = LoaderInside;
    if (inside == 0)
        stopped = false;
    DiagPrint("[codxe][IW5][CustomMaps] teardown step=entries-quiet inside=%d waited-ms=%u stopped=%d\n",
             static_cast<int>(inside), static_cast<unsigned>(GetTickCount() - start), stopped ? 1 : 0);
    // 3. Title data written by the menu (commands, localize and rawfile pointers, colours, motd) is put back.
    iw5_normal_file::RestoreTitleWrites();
    // 4. State back to start-up contents, so the next launch binds from scratch. The page arena (title memory) is
    // dropped. Threads stopped by the title's exit never run the menu code again, so the reset is safe with them
    // inside; only a thread inside that still runs (an unload while a title runs) keeps the state until the next
    // start.
    g_last_teardown_inside = inside;
    if (g_state_copy && (inside == 0 || stopped))
    {
        ResetState();
        g_last_teardown = inside == 0 ? TEARDOWN_QUIET : TEARDOWN_STOPPED;
        codxe_log::Print("[codxe][IW5][CustomMaps] teardown step=state-reset reason=%s inside=%d waited-ms=%u\n",
                         inside == 0 ? "quiet" : "threads-stopped", static_cast<int>(inside),
                         static_cast<unsigned>(GetTickCount() - start));
    }
    else
    {
        g_state_stuck = true;
        g_last_teardown = TEARDOWN_KEPT;
        codxe_log::Print("[codxe][IW5][CustomMaps] teardown step=state-kept reason=%s inside=%d (reset when the next "
                         "title starts)\n",
                         !g_state_copy ? "no-copy" : "thread-running", static_cast<int>(inside));
    }
    DiagPrint("[codxe][IW5][CustomMaps] teardown step=done\n");
}
} // namespace mp
} // namespace iw5
