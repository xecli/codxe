#include "provider_batch.h"
// Included inside the selected profile's private namespace after actual helpers.
namespace native_picker = ::iw5_custom_map_menu;
#include "paint_runtime.inc.h"
native_picker::UiReadState PickerResolvePatchedPair(void *, std::uint32_t[2]);
native_picker::UiReadState PickerSupportingData(void *, std::uint32_t, unsigned, unsigned);
native_picker::PatchAuthority PickerProfileAuthority = {};
native_picker::UiReadState PickerQualifyArtwork();
bool PickerCatalogOriginalBinding();
const char *PickerCatalogPresentationInfo(const char *, const char *);
void PickerCatalogAcceptCommand();
void PickerCatalogSelectionBody(unsigned, float, int);
bool PickerLocalizationReady();
bool PickerCatalogStringPointer(std::uint32_t);
bool PickerNativeStringValue(unsigned, std::uint32_t);
bool PickerPageLiteral(const ValueField &, std::uint32_t);
bool PickerCloseChildAndParent();
const char PickerCommandName[] = "iw5_custom_map_select_room01";
// Back to exactly the modes this map can actually satisfy. Widening the list let the engine
// start unsupported modes; each abort rebuilds the menus, which reserves one of only three picker
// slots and eventually poisons the coordinator, which is what made the CUSTOM MAPS row vanish after
// repeated failed starts. The entry now refuses instead of letting the level abort.
// An earlier widening was reverted. Measured: selecting in a non-dm lobby let the engine
// attempt an unsupported start, which black-screened, aborted back to the menu and cleared selected_,
// so every later Start press saw NoSelection. The map is dm (Free-for-All) only; forcing dm is correct.
const char PickerModesValue[] = "dm";
const char *PickerModes[1] = {PickerModesValue};
enum
{
    PickerModeCount = 1u
};
tu24::cmd_function_s PickerCommandNode = {};
volatile LONG PickerSelectionBusy = 0;
bool PickerConstructed = false, PickerInstalled = false;
enum
{
    PickerSlotCount = 1u
};
unsigned PickerRecycles = 0u; // publications into a reused slot this launch
static_assert(PickerSlotCount == BridgeSlots && PickerSlotCount == native_picker::UiLifetimeSlots,
              "page slot counts must agree");
#define PICKER_PAD(T) ((sizeof(T) + 15u) & ~15u)
__declspec(align(16)) unsigned char PickerObjectStorage[PickerSlotCount][PICKER_PAD(native_picker::Picker)];
__declspec(align(
    16)) unsigned char PickerPublisherStorage[PickerSlotCount][PICKER_PAD(patchruntime::CategoryPublisher)];
// The page arena: the published page and the expected copy it is compared with. Title memory, taken from the top of
// the game's physical memory pool (PMem) right after the game sets that pool up, once per title, before anything is
// allocated from that end (CustomMaps hooks PMem_Init and calls TakePickerPageArena). The pool's free middle is lent
// to the game's spare-memory allocator, so the arena's range is taken out of it with the same call PMem_Alloc makes
// for a high allocation; the pool's high end then starts below the arena, and every later high allocation and free
// stays below it. The arena goes with the title (the pool is the title's memory): never freed, and the next title's
// pool gets a new one. The system pool (which the dashboard, the guide and Xbox Live sign-in need) is not touched.
enum
{
    PickerPageStorageBytes = PICKER_PAD(BridgePage),
    // Whole 64 KB large pages: the pool's protection is set per 64 KB, so no game allocation shares a page with it.
    PickerPageArenaBytes = (PickerPageStorageBytes + 0xFFFFu) & ~0xFFFFu
};
unsigned char *PickerPageStorage = 0;
// TU24 PMem (PMem_Init 0x82333150): PhysicalMemory g_mem at 0x8388D1B0 = {buf; prim[2]}, prim = {allocName,
// allocListCount, pos, allocList[32] of {name, pos}}; pos is an offset into buf, the high prim starts at the pool
// size 0x1B7E0000 and grows down. PMem_Alloc (0x823335F0) refuses ("Out of memory 7") when the ends would cross.
// PMem_BeginAlloc (0x823332C0) records pos with the name and PMem_Free (0x823334B8) puts that recorded pos back, so
// no free ever raises the high end above where the first named allocation found it (below the arena). The script
// memory pool (2 MB, g_mem's twin at 0x8388CEB8) starts at buf + 0x1B7E0000; the arena ends where it begins.
struct PickerPoolPrim
{
    std::uint32_t allocName, allocListCount, pos, allocList[64];
};
struct PickerPool
{
    std::uint32_t buf;
    PickerPoolPrim prim[2];
};
static_assert(sizeof(PickerPool) == 0x21Cu, "PMem layout");
const std::uint32_t PickerPoolAddress = 0x8388D1B0u, PickerPoolSize = 0x1B7E0000u;
const std::uint32_t PickerScriptPoolAddress = 0x8388CEB8u;
// The game's take: [start, end) of the pool out of the spare-memory allocator (what PMem_Alloc calls at
// 0x823337CC). Only its words are read, as proof that this is the stock allocator; it is never called from here.
const std::uint32_t PickerPoolTakeAddress = 0x8240B100u;
const std::uint32_t PickerPoolTakeWords[4] = {0x7D8802A6u, 0x4814D1D9u, 0x9421FF90u, 0x7C7F1B78u};
// The spare-memory allocator's records (TU24 0x82408C50, 0x82409648): PMem_Init lends it the whole block, the pool
// and the 2 MB script pool after it (0x1B9E0000 bytes), as one free range. Free ranges are {start, end} pairs at
// 0x83CD9000, sorted; the counters are words of the table at 0x83CE2A00: [134] allocated blocks, [135] free ranges,
// [136], [137] and [140] work in progress, [138] free bytes, [139] lent bytes.
const std::uint32_t PickerPoolLentBytes = 0x1B9E0000u, PickerSpareRanges = 0x83CD9000u,
                    PickerSpareBlockCount = 0x83CE2C18u, PickerSpareRangeCount = 0x83CE2C1Cu,
                    PickerSpareFreeBytes = 0x83CE2C28u, PickerSpareLentBytes = 0x83CE2C2Cu;
const std::uint32_t PickerSparePending[4] = {0x83CE2C20u, 0x83CE2C24u, 0x83CE2C30u, 0x83CB3484u};
struct PickerMemoryCounters
{
    DWORD length, totalPhysicalPages, kernelPages, titleAvailablePages, titleTotalVirtualBytes,
        titleReservedVirtualBytes, titlePhysicalPages, titlePoolPages, titleStackPages, titleImagePages, titleHeapPages,
        titleVirtualPages, titlePageTablePages, titleCachePages;
    DWORD systemAvailablePages, systemTotalVirtualBytes, systemReservedVirtualBytes, systemPhysicalPages,
        systemPoolPages, systemStackPages, systemImagePages, systemHeapPages, systemVirtualPages, systemPageTablePages,
        systemCachePages, highestPhysicalPage;
};
extern "C" NTSYSAPI NTSTATUS NTAPI MmQueryStatistics(PickerMemoryCounters *);
extern "C" NTSYSAPI DWORD NTAPI KeGetCurrentProcessType(VOID);
// One arena step: logged, and on disk before the step runs.
void PickerArenaStep(const char *text)
{
    codxe_log::Print("[codxe][IW5][CustomMaps] arena step %s\n", text);
    codxe_log::FlushNow(1500);
}
bool TakePickerPageArena()
{
    // Once per title, right after the title set up its pool: a pointer still held here is the last title's memory.
    PickerPageStorage = 0;
    unsigned titleBefore = 0, systemBefore = 0, titleAfter = 0, systemAfter = 0;
    ::iw5::mp::WeaponPacksPagesFree(titleBefore, systemBefore);
    std::uint32_t buf = 0, count = 0, low = 0, high = 0, script = 0, blocks = 0, ranges = 0, first = 0, last = 0,
                  busy[4] = {1u, 1u, 1u, 1u};
    const bool read = Word(PickerPoolAddress, buf) && Word(PickerPoolAddress + 0x114u, count) &&
                      Word(PickerPoolAddress + 0x0Cu, low) && Word(PickerPoolAddress + 0x118u, high) &&
                      Word(PickerScriptPoolAddress, script) && Word(PickerSpareBlockCount, blocks) &&
                      Word(PickerSpareRangeCount, ranges) && Word(PickerSpareRanges, first) &&
                      Word(PickerSpareRanges + 4u, last) && Word(PickerSparePending[0], busy[0]) &&
                      Word(PickerSparePending[1], busy[1]) && Word(PickerSparePending[2], busy[2]) &&
                      Word(PickerSparePending[3], busy[3]);
    const char *refused = !read                                                 ? "the pool does not read"
                          : !buf                                                ? "the pool is not set up"
                          : script != buf + PickerPoolSize                      ? "not the stock pool size"
                          : count || high != PickerPoolSize                     ? "the pool's high end is in use"
                          : low > high - PickerPageArenaBytes                   ? "the pool is full"
                          : !Exact(PickerPoolTakeAddress, PickerPoolTakeWords, 16u) ? "not the stock pool code"
                          : blocks || ranges != 1u || first != buf || last != buf + PickerPoolLentBytes
                                ? "the spare-memory list is not as PMem_Init leaves it"
                          : busy[0] || busy[1] || busy[2] || busy[3] ? "the spare-memory allocator is busy"
                                                                     : 0;
    codxe_log::Print("[codxe][IW5][CustomMaps] arena step 3: pool %08X low %08X high %08X allocations %u script %08X; "
                     "spare list: %u block(s), %u range(s), first %08X-%08X, pending %u %u %u %u; %s\n",
                     static_cast<unsigned>(buf), static_cast<unsigned>(low), static_cast<unsigned>(high),
                     static_cast<unsigned>(count), static_cast<unsigned>(script), static_cast<unsigned>(blocks),
                     static_cast<unsigned>(ranges), static_cast<unsigned>(first), static_cast<unsigned>(last),
                     static_cast<unsigned>(busy[0]), static_cast<unsigned>(busy[1]), static_cast<unsigned>(busy[2]),
                     static_cast<unsigned>(busy[3]), refused ? refused : "ok");
    codxe_log::FlushNow(1500);
    if (refused)
    {
        codxe_log::Print("[codxe][IW5][CustomMaps] page arena not taken: %s (high %08X, %u allocation(s)); the Custom "
                         "Maps page stays off for this title\n",
                         refused, static_cast<unsigned>(high), static_cast<unsigned>(count));
        return false;
    }
    PickerPool &pool = *reinterpret_cast<PickerPool *>(PickerPoolAddress);
    const std::uint32_t pos = high - PickerPageArenaBytes, begin = buf + pos, end = buf + high;
    // The range leaves the spare-memory list the way the game's take (0x8240B100) leaves it when nothing is
    // allocated: its one free range [buf, buf + lent) becomes [buf, begin) and [end, buf + lent), and the free and
    // lent byte counts go down by the arena. The take itself is never called here: it enters the game's critical
    // section 27, and PMem_Init runs before the game sets its critical sections up (0x8233B258, the next but one
    // call of the start-up routine); a test build called it and the console stopped at the title's start.
    PickerArenaStep("4: splitting the spare-memory range and lowering the pool's high end (data writes only)");
    volatile std::uint32_t *const range = reinterpret_cast<volatile std::uint32_t *>(PickerSpareRanges);
    range[2] = end;
    range[3] = last;
    range[1] = begin;
    *reinterpret_cast<volatile std::uint32_t *>(PickerSpareRangeCount) = 2u;
    *reinterpret_cast<volatile std::uint32_t *>(PickerSpareFreeBytes) -= PickerPageArenaBytes;
    *reinterpret_cast<volatile std::uint32_t *>(PickerSpareLentBytes) -= PickerPageArenaBytes;
    pool.prim[1].pos = pos;
    __sync();
    // The pool is write-combined until an allocation sets its own protection; the page is read by the CPU.
    PickerArenaStep("5: setting the arena's protection and clearing it");
    XPhysicalProtect(reinterpret_cast<void *>(begin), PickerPageArenaBytes, PAGE_READWRITE);
    std::memset(reinterpret_cast<void *>(begin), 0, PickerPageArenaBytes);
    PickerPageStorage = reinterpret_cast<unsigned char *>(begin);
    ::iw5::mp::WeaponPacksPagesFree(titleAfter, systemAfter);
    codxe_log::Print("[codxe][IW5][CustomMaps] page arena: %u KB of title memory from the top of the game's pool at "
                     "%08X (pool high end %08X -> %08X, %u KB free in it); system pages %u -> %u, title pages %u -> "
                     "%u (process type %u)\n",
                     static_cast<unsigned>(PickerPageArenaBytes / 1024u), static_cast<unsigned>(begin),
                     static_cast<unsigned>(high), static_cast<unsigned>(pos),
                     static_cast<unsigned>((pos - low) / 1024u), systemBefore, systemAfter, titleBefore, titleAfter,
                     static_cast<unsigned>(KeGetCurrentProcessType()));
    return true;
}
// The image cache (Overrides: the loose image files read once, so a stream level change copies them from memory
// instead of reading the hard drive while the game streams): title memory taken right below the page arena, in the
// same PMem_Init hook, the same way (data writes only: the spare-memory range that ends at the pool's high end is cut
// short and the high end lowered; with no page arena, the one range is split as TakePickerPageArena splits it). Whole
// 64 KB pages. Never freed: it goes with the title. Null and why when it is not taken; the images are then read from
// the hard drive as before.
unsigned char *TakePickerImageCache(std::uint32_t bytes, const char *&refused)
{
    bytes = (bytes + 0xFFFFu) & ~0xFFFFu;
    const bool arena = PickerPageStorage != 0;
    std::uint32_t buf = 0, count = 0, low = 0, high = 0, script = 0, blocks = 0, ranges = 0, r0[2] = {0u, 0u},
                  r1[2] = {0u, 0u}, busy[4] = {1u, 1u, 1u, 1u};
    const bool read = Word(PickerPoolAddress, buf) && Word(PickerPoolAddress + 0x114u, count) &&
                      Word(PickerPoolAddress + 0x0Cu, low) && Word(PickerPoolAddress + 0x118u, high) &&
                      Word(PickerScriptPoolAddress, script) && Word(PickerSpareBlockCount, blocks) &&
                      Word(PickerSpareRangeCount, ranges) && Word(PickerSpareRanges, r0[0]) &&
                      Word(PickerSpareRanges + 4u, r0[1]) && Word(PickerSpareRanges + 8u, r1[0]) &&
                      Word(PickerSpareRanges + 12u, r1[1]) && Word(PickerSparePending[0], busy[0]) &&
                      Word(PickerSparePending[1], busy[1]) && Word(PickerSparePending[2], busy[2]) &&
                      Word(PickerSparePending[3], busy[3]);
    const std::uint32_t expectedHigh = arena ? PickerPoolSize - PickerPageArenaBytes : PickerPoolSize;
    // With the page arena: [buf, buf + high) and [buf + pool size, buf + lent). Without it: [buf, buf + lent).
    const bool list = !blocks && r0[0] == buf &&
                      (arena ? ranges == 2u && r0[1] == buf + high && r1[0] == buf + PickerPoolSize &&
                                   r1[1] == buf + PickerPoolLentBytes
                             : ranges == 1u && r0[1] == buf + PickerPoolLentBytes);
    refused = !bytes                                                       ? "no bytes wanted"
              : !read                                                      ? "the pool does not read"
              : !buf                                                       ? "the pool is not set up"
              : script != buf + PickerPoolSize                             ? "not the stock pool size"
              : count || high != expectedHigh                              ? "the pool's high end is in use"
              : low > high || high - low < bytes                           ? "the pool is full"
              : !Exact(PickerPoolTakeAddress, PickerPoolTakeWords, 16u)    ? "not the stock pool code"
              : !list                                                      ? "the spare-memory list is not as expected"
              : busy[0] || busy[1] || busy[2] || busy[3]                   ? "the spare-memory allocator is busy"
                                                                           : 0;
    if (refused)
    {
        codxe_log::Print("[codxe][IW5][CustomMaps] image cache not taken: %s (%u KB wanted, high %08X, %u "
                         "allocation(s), %u range(s))\n",
                         refused, static_cast<unsigned>(bytes / 1024u), static_cast<unsigned>(high),
                         static_cast<unsigned>(count), static_cast<unsigned>(ranges));
        return 0;
    }
    PickerPool &pool = *reinterpret_cast<PickerPool *>(PickerPoolAddress);
    const std::uint32_t pos = high - bytes, begin = buf + pos, end = buf + high;
    volatile std::uint32_t *const range = reinterpret_cast<volatile std::uint32_t *>(PickerSpareRanges);
    if (arena)
        range[1] = begin; // [buf, begin); the page arena's range after it stays as it is
    else
    {
        range[2] = end;
        range[3] = r0[1];
        range[1] = begin;
        *reinterpret_cast<volatile std::uint32_t *>(PickerSpareRangeCount) = 2u;
    }
    *reinterpret_cast<volatile std::uint32_t *>(PickerSpareFreeBytes) -= bytes;
    *reinterpret_cast<volatile std::uint32_t *>(PickerSpareLentBytes) -= bytes;
    pool.prim[1].pos = pos;
    __sync();
    // Read by the CPU only (the files are copied out of it into textures): cached, like the page arena.
    XPhysicalProtect(reinterpret_cast<void *>(begin), bytes, PAGE_READWRITE);
    codxe_log::Print("[codxe][IW5][CustomMaps] image cache: %u KB of title memory from the top of the game's pool at "
                     "%08X (pool high end %08X -> %08X, %u KB free in it)\n",
                     static_cast<unsigned>(bytes / 1024u), static_cast<unsigned>(begin), static_cast<unsigned>(high),
                     static_cast<unsigned>(pos), static_cast<unsigned>((pos - low) / 1024u));
    codxe_log::FlushNow(1500);
    return reinterpret_cast<unsigned char *>(begin);
}
BridgePage *PickerPageBridge = 0;
// Memory this module owns: inside its image or inside the page arena (a kernel block outside the image).
// Published pages live in the arena.
bool PickerOwnedMemory(std::uint32_t base, std::size_t bytes)
{
    if (Inside(base, bytes))
        return true;
    const std::uint32_t begin = reinterpret_cast<std::uint32_t>(PickerPageStorage);
    return begin && bytes && bytes <= PickerPageStorageBytes && base >= begin &&
           base - begin <= PickerPageStorageBytes - bytes;
}
PageView PickerNativeViews[PickerSlotCount] = {};
RuntimeOps PickerNativeOps[PickerSlotCount] = {};
__declspec(align(16)) unsigned char PickerReaderStorage[PICKER_PAD(native_picker::ReadOnlyUiDualAdapter)];
__declspec(align(16)) unsigned char PickerStartStorage[PICKER_PAD(native_picker::StartGuard)];
__declspec(align(16)) unsigned char PickerLifetimeStorage[PICKER_PAD(native_picker::NativeUiLifecycle)];
#undef PICKER_PAD
native_picker::Picker *PickerObjects[PickerSlotCount] = {};
patchruntime::CategoryPublisher *PickerPublishers[PickerSlotCount] = {};
struct PickerPageDvar
{
    unsigned nameOffset;
    std::uint32_t object;
    unsigned char header[12];
};
struct PickerPageSource
{
    unsigned slot;
    std::uint32_t menu, index, table, items[49];
    native_picker::UiReadState failure;
    PickerPageDvar dvars[128];
    unsigned dvarCount;
    std::uint32_t preview;
    bool valuesReady;
};
PickerPageSource PickerPageSources[PickerSlotCount] = {};
native_picker::CategoryPageView PickerViews[PickerSlotCount] = {};
native_picker::UiDualSnapshot PickerBaselines[PickerSlotCount] = {};

native_picker::CategoryStock PickerStocks[PickerSlotCount] = {};
native_picker::UiDualOpen PickerOpens[PickerSlotCount] = {};
native_picker::Picker *PickerObject = 0;
native_picker::ReadOnlyUiDualAdapter *PickerReader = 0;
native_picker::StartGuard *PickerStartGuard = 0;
native_picker::NativeUiLifecycle *PickerLifetime = 0;
patchruntime::CategoryPublisher *PickerPublisher = 0;
native_picker::Entry PickerEntry = {};
native_picker::Ops PickerOps = {};
native_picker::UiReadOps PickerReadOps = {}, PickerCategoryReadOps = {};
native_picker::CategoryPublishOps PickerPublishOps = {};
native_picker::UiPublishOps PickerResolverOps = {};
native_picker::NativeUiProviderBatch *PickerResolver = 0;
__declspec(align(16)) unsigned char PickerResolverStorage[(sizeof(native_picker::NativeUiProviderBatch) + 15u) & ~15u];
native_picker::CategoryOps PickerCategoryOps = {};
native_picker::NativeCategory *PickerCategory = 0;
__declspec(align(16)) unsigned char PickerCategoryStorage[(sizeof(native_picker::NativeCategory) + 15u) & ~15u];
const char PickerRouteCommandName[] = "iw5_custom_maps_route";
tu24::cmd_function_s PickerRouteCommandNode = {};
void PickerRouteCommand();
bool PickerCategoryBindings();
bool PickerCategoryBaseReady();
bool PickerNativeWrites(void *);
native_picker::UiReadState PickerStockReady(void *, unsigned, const native_picker::UiDualSnapshot &,
                                            const native_picker::CategoryStockRoute &, std::uint32_t);

native_picker::CategoryPageView PickerGraph = {};
native_picker::UiReadState PickerProviderLookupState = native_picker::UiReady;
unsigned PickerCurrentSlot = 0u;
bool PickerMaintenanceBegun = false, PickerWorkRequired = true, PickerConnectionObserved = false;
// Set when the work is the page's renewal after a game (the connection went back to 0), cleared with the work.
bool PickerWorkAfterGame = false;
DWORD PickerMaintenanceTick = 0;
// The frontend is at rest: the menu on top of the open-menu stack of local client 0 is a fullscreen menu, so no
// popup or page (the after-match summary and its pages, a dialog) is open over it. UI context 0x836E5AF8: stack from
// +0xA38, depth at +0xA78 (1..16); a menuDef_t starts with its menuData_t pointer, and menuData_t starts with
// fullScreen, the field the game's own Menus_AnyFullScreenVisible (0x82308CC8) reads the same way. Every menu the
// player reaches the map list from (menu_xboxlive_privatelobby, menu_systemlink, menu_gamesetup_splitscreen) and
// the map lists themselves are fullscreen; popup_summary, page_scoreboard and the other summary pages are not.
bool PickerFrontendAtRest()
{
    std::uint32_t depth = 0, top = 0, data = 0, fullScreen = 0;
    return Word(0x836E5AF8u + 0xA78u, depth) && depth && depth <= 16u &&
           Word(0x836E5AF8u + 0xA38u + (depth - 1u) * 4u, top) && top && Word(top, data) && data &&
           Word(data, fullScreen) && fullScreen;
}
std::uint32_t PickerLastConnection = 0;
// Diagnostic snapshots only; never used as readiness authority or a lease.
DbReadyResult PickerLastFrontendDbResult = {};
volatile std::uint32_t PickerFrontendDbSamples = 0;

bool PickerLivePair()
{
    NativeTransportObservation total = {};
    PairObservation pair = {};
    const bool snapshot = NativePairObservationSnapshot(total, pair);
    const bool live = snapshot && total.valid && pair.configured && !pair.sealed && !pair.active &&
                      (total.idleEnabled || total.completedConsumed);
    PickerTrace(3u, "live-pair", live ? 0u : 1u,
                (snapshot ? 1u : 0u) | (total.valid ? 2u : 0u) | (pair.configured ? 4u : 0u) | (pair.sealed ? 8u : 0u) |
                    (pair.active ? 16u : 0u) | (total.idleEnabled ? 32u : 0u) | (total.completedConsumed ? 64u : 0u),
                total.targetHeaders);
    return live;
}
bool PickerSelectablePair()
{
    NativeTransportObservation total = {};
    PairObservation pair = {};
    return NativePairSelectableSnapshot(total, pair) && total.valid && pair.configured && !pair.sealed && !pair.active;
}
bool PickerCoreReady()
{
    if (!PickerCategoryBaseReady() || !PickerLivePair())
        return false;
    return reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u)(PickerCommandName) == &PickerCommandNode &&
           PickerCommandNode.name == PickerCommandName && PickerCommandNode.function == &PickerSelectCommand;
}
bool PickerCoreReadySelectable()
{
    if (!PickerCategoryBaseReady() || !PickerSelectablePair())
        return false;
    return reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u)(PickerCommandName) == &PickerCommandNode &&
           PickerCommandNode.name == PickerCommandName && PickerCommandNode.function == &PickerSelectCommand;
}

char PickerMaterialLookupName[64] = {};
bool PickerLookupFailure(native_picker::UiReadState state)
{
    if (state == native_picker::UiRefused || PickerProviderLookupState == native_picker::UiReady)
        PickerProviderLookupState = state;
    return false;
}
bool PickerLookupProvider(void *, unsigned type, const char *name, unsigned allowDefault, std::uint32_t &out)
{
    out = 0;
    const bool allowed =
        name && ((type == 5u && (!std::strcmp(name, native_picker::category_page::kStockPreviewName) ||
                                 !std::strcmp(name, "white") || !std::strcmp(name, "iw5_custom_maps_category") ||
                                 (PickerMaterialLookupName[0] && !std::strcmp(name, PickerMaterialLookupName)))) ||
                 (type == 7u && (!std::strcmp(name, "2d") || !std::strcmp(name, "iw5_custom_maps_2d"))) ||
                 (type == 8u && (!std::strcmp(name, native_picker::category_page::kStockPreviewName) ||
                                 !std::strcmp(name, "iw5_custom_maps_category_image"))));
    if (allowDefault || !allowed)
        return PickerLookupFailure(native_picker::UiRefused);
    if (!PickerCoreReady())
        return PickerLookupFailure(native_picker::UiPending);
    const MapValidationOps read = {0, MapRead};
    if (ValidateMapLookupCode(read).code)
        return PickerLookupFailure(native_picker::UiRefused);
    // A miss may pump DB; requalify current owner/DB/code before classifying it.
    typedef void *(*Find)(unsigned, const char *, int);
    const std::uint32_t found = reinterpret_cast<std::uint32_t>(reinterpret_cast<Find>(0x821EEBF0u)(type, name, 0));
    if (!PickerCoreReady())
        return PickerLookupFailure(native_picker::UiPending);
    if (ValidateMapLookupCode(read).code)
        return PickerLookupFailure(native_picker::UiRefused);
    if (!found)
        return PickerLookupFailure(
            (!std::strcmp(name, "iw5_custom_maps_category") || !std::strcmp(name, "iw5_custom_maps_category_image"))
                ? native_picker::UiPending
                : native_picker::UiRefused);
    if (ValidateMapLookupName(read, type, found, name).code)
        return PickerLookupFailure(native_picker::UiRefused);
    out = found;
    return true;
}
native_picker::UiReadState PickerResolveProviders(const native_picker::UiDualSnapshot &snapshot,
                                                  native_picker::UiProviders &out)
{
    if (!PickerResolver)
        return native_picker::UiPending;
    PickerProviderLookupState = native_picker::UiReady;
    native_picker::UiSnapshot s = {};
    s.context = snapshot.context;
    s.boldFont = snapshot.boldFont;
    const native_picker::UiReadState result = PickerResolver->Resolve(s, out);
    return result == native_picker::UiPending && PickerProviderLookupState == native_picker::UiRefused
               ? native_picker::UiRefused
               : result;
}

bool PickerWritePublishedWord(void *, std::uint32_t address, const unsigned char *bytes, std::size_t n)
{
    if (!bytes || n != 4u || (address & 3u) || !PickerCoreReady() || PickerCurrentSlot >= PickerSlotCount)
        return false;
    const native_picker::UiDualSnapshot &b = PickerBaselines[PickerCurrentSlot];
    bool allowed = address == b.context + 0x34u + b.registryCount * 4u || address == b.context + 0xA34u;
    for (unsigned r = 0; r < 2u; ++r)
    {
        const native_picker::CategoryStockRoute &s = PickerStocks[PickerCurrentSlot].routes[r];
        allowed = allowed || address == s.listBox + 436u;
        // A layout write of a route that moves its list, only with exactly the captured value.
        for (unsigned j = 0; j < s.writeCount && j < native_picker::CategoryMaxWrites; ++j)
            allowed = allowed ||
                      (s.writes[j].address && address == s.writes[j].address && Be32(bytes) == s.writes[j].patched);
    }
    if (b.context != 0x836E5AF8u || b.registryCount >= 640u || !allowed ||
        !MmIsAddressValid(reinterpret_cast<void *>(address)) ||
        !MmIsAddressValid(reinterpret_cast<void *>(address + 3u)))
        return false;
    *reinterpret_cast<volatile std::uint32_t *>(address) = Be32(bytes);
    __sync();
    unsigned char again[4];
    return Read(0, address, again, 4u) && !std::memcmp(bytes, again, 4u);
}

void PickerPublishFence(void *)
{
    __sync();
}

bool PickerPublishedMatches(const native_picker::UiDualSnapshot &)
{
    return PickerPublisher && !PickerPublisher->Poisoned() && PickerPublisher->Matches() == native_picker::UiReady;
}

native_picker::UiReadState PickerReadGuard(void *, unsigned client)
{
    return client == 0u && PickerCoreReady() ? native_picker::UiReady : native_picker::UiPending;
}
std::uint32_t PickerCurrentThread(void *)
{
    return static_cast<std::uint32_t>(GetCurrentThreadId());
}
EngineCheck PickerDvarMetadata(void *)
{
    return PickerCoreReadySelectable() ? EngineReady : EngineBusy;
}
EngineCheck PickerCategoryDvarMetadata(void *)
{
    return PickerCategoryBaseReady() ? EngineReady : EngineBusy;
}
EngineCheck PickerCategoryDvar(const char *name, unsigned type, SettingsDvarValue &out)
{
    const SettingsDvarOps ops = {0,       PickerCategoryDvarMetadata, ServerSettingsFind,
                                 MapRead, ServerSettingsEqual,        ServerSettingsDvarDiagnostic};
    return ReadSettingsDvar(ops, name, type, 0, out);
}
EngineCheck PickerDvar(const char *name, unsigned type, SettingsDvarValue &out)
{
    const SettingsDvarOps ops = {0,       PickerDvarMetadata,  ServerSettingsFind,
                                 MapRead, ServerSettingsEqual, ServerSettingsDvarDiagnostic};
    return ReadSettingsDvar(ops, name, type, 0, out);
}
bool PickerString(const char *name, std::uint32_t global, std::size_t maximum, native_picker::StartString &out)
{
    out = native_picker::StartString();
    if (maximum > 63u)
        return false;
    SettingsDvarValue value = {};
    if (PickerDvar(name, 7u, value) != EngineReady || !value.value ||
        value.value > 0xFFFFFFFFu - static_cast<std::uint32_t>(maximum))
        return false;
    unsigned char first[12], last[12];
    std::uint32_t actual = 0;
    if (!Read(0, value.object, first, sizeof(first)) || first[6] != 7u || Be32(first + 8u) != value.value ||
        !EqualString(Be32(first), name, std::strlen(name) + 1u))
        return false;
    if (global && (!Word(global, actual) || actual != value.object))
        return false;
    native_picker::StartString candidate = {};
    candidate.object = value.object;
    candidate.name = Be32(first);
    candidate.value = value.value;
    std::size_t n = 0;
    for (; n <= maximum; ++n)
    {
        unsigned char byte = 0;
        if (!Read(0, value.value + static_cast<std::uint32_t>(n), &byte, 1u))
            return false;
        candidate.text[n] = static_cast<char>(byte);
        if (!byte)
            break;
    }
    if (n > maximum)
        return false;
    unsigned char again[64];
    if (!Read(0, value.value, again, n + 1u) || std::memcmp(again, candidate.text, n + 1u) ||
        !Read(0, value.object, last, sizeof(last)) || std::memcmp(first, last, sizeof(first)) ||
        !EqualString(candidate.name, name, std::strlen(name) + 1u))
        return false;
    if (global && (!Word(global, actual) || actual != value.object))
        return false;
    if (!PickerCoreReady())
        return false;
    out = candidate;
    return true;
}
bool PickerCategoryString(const char *name, std::uint32_t global, std::size_t maximum, native_picker::StartString &out)
{
    out = native_picker::StartString();
    if (maximum > 63u)
        return false;
    SettingsDvarValue value = {};
    if (PickerCategoryDvar(name, 7u, value) != EngineReady || !value.value ||
        value.value > 0xFFFFFFFFu - static_cast<std::uint32_t>(maximum))
        return false;
    unsigned char first[12], last[12];
    std::uint32_t actual = 0;
    if (!Read(0, value.object, first, sizeof(first)) || first[6] != 7u || Be32(first + 8u) != value.value ||
        !EqualString(Be32(first), name, std::strlen(name) + 1u))
        return false;
    if (global && (!Word(global, actual) || actual != value.object))
        return false;
    native_picker::StartString candidate = {};
    candidate.object = value.object;
    candidate.name = Be32(first);
    candidate.value = value.value;
    std::size_t n = 0;
    for (; n <= maximum; ++n)
    {
        unsigned char byte = 0;
        if (!Read(0, value.value + static_cast<std::uint32_t>(n), &byte, 1u))
            return false;
        candidate.text[n] = static_cast<char>(byte);
        if (!byte)
            break;
    }
    if (n > maximum)
        return false;
    unsigned char again[64];
    if (!Read(0, value.value, again, n + 1u) || std::memcmp(again, candidate.text, n + 1u) ||
        !Read(0, value.object, last, sizeof(last)) || std::memcmp(first, last, sizeof(first)) ||
        !EqualString(candidate.name, name, std::strlen(name) + 1u))
        return false;
    if (global && (!Word(global, actual) || actual != value.object))
        return false;
    if (!PickerCategoryBaseReady())
        return false;
    out = candidate;
    return true;
}
#include "../catalog/session_type.h"
native_picker::Session PickerSession()
{
    const char *names[5] = {"onlinegame", "splitscreen", "systemlink", "systemlink_host", "xblive_privatematch"};
    SettingsDvarValue first[5] = {};
    for (unsigned i = 0; i < 5u; ++i)
        if (PickerDvar(names[i], 0u, first[i]) != EngineReady || first[i].value > 1u)
            return native_picker::UnsupportedSession;
    for (unsigned i = 0; i < 5u; ++i)
    {
        SettingsDvarValue last = {};
        if (PickerDvar(names[i], 0u, last) != EngineReady || last.object != first[i].object ||
            last.value != first[i].value)
            return native_picker::UnsupportedSession;
    }
    const std::uint32_t values[5] = {
        static_cast<std::uint32_t>(first[0].value), static_cast<std::uint32_t>(first[1].value),
        static_cast<std::uint32_t>(first[2].value), static_cast<std::uint32_t>(first[3].value),
        static_cast<std::uint32_t>(first[4].value)};
    return PickerClassifySession(values);
}
native_picker::UiReadState PickerSnapshotState(native_picker::UiDualSnapshot &out)
{
    return PickerConstructed && PickerReader ? PickerReader->Inspect(0u, out) : native_picker::UiPending;
}
bool PickerSnapshot(native_picker::UiDualSnapshot &out)
{
    return PickerSnapshotState(out) == native_picker::UiReady;
}
native_picker::BindingOutcome PickerBindingState(native_picker::UiReadState state)
{
    return state == native_picker::UiReady     ? native_picker::BindingReady
           : state == native_picker::UiPending ? native_picker::BindingBusy
                                               : native_picker::BindingInvalid;
}
bool PickerQualifiedSelect(void *)
{
    native_picker::UiDualSnapshot now = {};
    if (!PickerSnapshot(now))
    {
        if (!PickerInstalled)
            LoaderSelectGate = 0x11u;
        return PickerInstalled;
    }
    const bool ok = !PickerInstalled || PickerPublishedMatches(now);
    if (!ok)
        LoaderSelectGate = 0x12u;
    return ok;
}
bool PickerQualified(void *)
{
    native_picker::UiDualSnapshot now = {};
    if (!PickerSnapshot(now))
        return false;
    return !PickerInstalled || PickerPublishedMatches(now);
}
bool PickerFixedPair(void *, const ManifestEntry &prelude, const ManifestEntry &main)
{
    const ManifestEntry(&pair)[2] = FixedManifestPair();
    if (!Armed)
    {
        LoaderSelectGate = 0x31u;
        return false;
    }
    if (!PickerSelectablePair())
    {
        LoaderSelectGate = 0x32u;
        return false;
    }
    const bool same = std::memcmp(&prelude, &pair[ManifestPrelude], sizeof(ManifestEntry)) == 0 &&
                      std::memcmp(&main, &pair[ManifestMain], sizeof(ManifestEntry)) == 0;
    if (!same)
        LoaderSelectGate = 0x33u;
    return same;
}
native_picker::BindingOutcome BindPickerArtwork(void *, const native_picker::Entry &entry,
                                                native_picker::ArtworkRole role)
{
    if (role == native_picker::Loadscreen)
    {
        const ManifestEntry(&pair)[2] = FixedManifestPair();
        if (entry.prelude != &pair[ManifestPrelude] || entry.main != &pair[ManifestMain] ||
            entry.prelude->file.bytes != 509181u || !ValidManifest(entry.prelude->file) ||
            std::strcmp(entry.loadscreen.material, "$levelbriefing") ||
            std::strcmp(entry.loadscreen.image, entry.loadscreen.material) || entry.loadscreen.width != 1280u ||
            entry.loadscreen.height != 720u || entry.loadscreen.pixelBytes != 491520u)
        {
            LoaderSelectGate = 0x21u;
            return native_picker::BindingInvalid;
        }
        if (!PickerQualified(0))
        {
            LoaderSelectGate = 0x22u;
            return native_picker::BindingBusy;
        }
        return native_picker::BindingReady;
    }
    if (role != native_picker::Thumbnail)
        return native_picker::BindingInvalid;
    native_picker::UiDualSnapshot now = {};
    native_picker::UiProviders providers = {};
    native_picker::UiReadState state = PickerSnapshotState(now);
    if (state != native_picker::UiReady)
    {
        LoaderSelectGate = 0x230u | static_cast<unsigned>(state);
        return PickerBindingState(state);
    }
    state = PickerResolveProviders(now, providers);
    if (state != native_picker::UiReady)
    {
        LoaderSelectGate = 0x240u | static_cast<unsigned>(state);
        return PickerBindingState(state);
    }
    if (!providers.material)
    {
        LoaderSelectGate = 0x25u;
        return native_picker::BindingInvalid;
    }
    if (!PickerQualified(0))
    {
        LoaderSelectGate = 0x26u;
        return native_picker::BindingBusy;
    }
    return native_picker::BindingReady;
}
native_picker::BindingOutcome PickerBold(void *, native_picker::BoldFont &font)
{
    return PickerConstructed && PickerReader ? PickerBindingState(PickerReader->Bold(font))
                                             : native_picker::BindingBusy;
}

bool PickerExactRange(std::uint32_t address, const unsigned char *expected, std::size_t bytes)
{
    if (!expected || !bytes || bytes > 16384u)
        return false;
    unsigned char block[64];
    for (std::size_t i = 0; i < bytes; i += sizeof(block))
    {
        const std::size_t n = bytes - i < sizeof(block) ? bytes - i : sizeof(block);
        if (!Read(0, address + static_cast<std::uint32_t>(i), block, n) || std::memcmp(block, expected + i, n))
            return false;
    }
    return true;
}
bool PickerNativeWrites(void *)
{
    if (!PickerCategoryBaseReady())
        return false;
    for (unsigned i = 0;
         i < sizeof(native_picker::CategoryWriteWindows) / sizeof(native_picker::CategoryWriteWindows[0]); ++i)
    {
        const native_picker::CategoryWindow &w = native_picker::CategoryWriteWindows[i];
        if (!PickerExactRange(w.address, w.expected, w.bytes))
            return false;
    }
    return PickerCategoryBaseReady();
}
bool PickerCategoryBindings()
{
    if (!PickerFourthBinding() || !Inside(reinterpret_cast<std::uint32_t>(&LoaderCategoryMapName), 4u) ||
        !Inside(reinterpret_cast<std::uint32_t>(&LoaderCategoryMapText), 4u) ||
        !Inside(reinterpret_cast<std::uint32_t>(&LoaderCategoryMapInfo), 4u) ||
        !OwnedJump(0x8230A090u, reinterpret_cast<std::uint32_t>(&LoaderCategoryMapName)) ||
        !OwnedJump(0x8230A2F0u, reinterpret_cast<std::uint32_t>(&LoaderCategoryMapText)) ||
        !OwnedJump(0x822ED2C0u, reinterpret_cast<std::uint32_t>(&LoaderCategoryMapInfo)))
        return false;
    const std::uint32_t name = reinterpret_cast<std::uint32_t>(&CategoryMapNameOriginal),
                        text = reinterpret_cast<std::uint32_t>(&CategoryMapTextOriginal),
                        info = reinterpret_cast<std::uint32_t>(&CategoryMapInfoOriginal);
    return Inside(name, sizeof(CategoryMapNameOriginalWords)) && Inside(text, sizeof(CategoryMapTextOriginalWords)) &&
           Inside(info, sizeof(CategoryMapInfoOriginalWords)) &&
           PickerExactRange(name, reinterpret_cast<const unsigned char *>(CategoryMapNameOriginalWords),
                            sizeof(CategoryMapNameOriginalWords)) &&
           PickerExactRange(text, reinterpret_cast<const unsigned char *>(CategoryMapTextOriginalWords),
                            sizeof(CategoryMapTextOriginalWords)) &&
           PickerExactRange(info, reinterpret_cast<const unsigned char *>(CategoryMapInfoOriginalWords),
                            sizeof(CategoryMapInfoOriginalWords));
}
unsigned PickerDiagEpoch = 0;
bool PickerDiagBaseCached = false, PickerDiagBaseValue = false;
bool PickerCategoryBaseReadyBody();
bool PickerCategoryBaseReady()
{
    if (PickerDiagBaseCached)
        return PickerDiagBaseValue;
    const bool baseReady = PickerCategoryBaseReadyBody();
    PickerDiagBaseCached = true;
    PickerDiagBaseValue = baseReady;
    return baseReady;
}
bool PickerCategoryBaseReadyBody()
{
    if (!ServerOwner(0) || !ServerIdentity() || !PickerCategoryBindings() || !Exact(0x82288A60u, CmdFindWindow, 16u))
    {
        PickerTrace(2u, "category-base", 1u,
                    (ServerOwner(0) ? 1u : 0u) | (ServerIdentity() ? 2u : 0u) | (PickerCategoryBindings() ? 4u : 0u),
                    0u);
        return false;
    }
    if (reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u)(PickerRouteCommandName) !=
            &PickerRouteCommandNode ||
        PickerRouteCommandNode.name != PickerRouteCommandName || PickerRouteCommandNode.function != &PickerRouteCommand)
        return false;
    std::uint32_t thread = 0, connection = ~0u, client = ~0u;
    if (!Word(0x831020E0u, thread) || thread != GetCurrentThreadId() || !Word(0x8271366Cu, connection) || connection ||
        !Word(0x836E5AF8u, client) || client)
    {
        PickerTrace(2u, "category-base", 3u, thread == GetCurrentThreadId() ? connection : thread, client);
        return false;
    }
    const DbReadyOps db = {0, Read, PollDbCompletion};
    const DbReadyResult state = CheckNativeFrontendDbReady(db);
    PickerLastFrontendDbResult = state;
    __sync();
    ++PickerFrontendDbSamples;
    __sync();
    PickerTrace(2u, "category-base", state.code == DbReady ? 0u : (16u + static_cast<unsigned>(state.code)),
                state.address, state.actual);
    return state.code == DbReady && ServerOwner(0) && ServerIdentity() && PickerCategoryBindings();
}
native_picker::UiReadState PickerCategoryGuard(void *, unsigned client)
{
    return client == 0u && PickerCategoryBaseReady() ? native_picker::UiReady : native_picker::UiPending;
}
bool PickerReadName(std::uint32_t address, char (&name)[64])
{
    std::memset(name, 0, 64u);
    if (!address)
        return false;
    unsigned n = 0;
    for (; n < 64u; ++n)
    {
        unsigned char c = 0;
        if (!Read(0, address + n, &c, 1u))
            return false;
        name[n] = static_cast<char>(c);
        if (!c)
            break;
        if (c < 32u || c > 126u)
            return false;
    }
    if (!n || n == 64u)
        return false;
    unsigned char again[64];
    return Read(0, address, again, n + 1u) && !std::memcmp(again, name, n + 1u);
}

// Current registered native instances are the authority, never asset ordinals.
native_picker::UiReadState PickerResolvePatchedPair(void *, std::uint32_t out[2])
{
    out[0] = out[1] = 0u;
    native_picker::UiReadBatch b(PickerCategoryReadOps);
    native_picker::UiReadState r = b.Begin();
    if (r != native_picker::UiReady)
        return r;
    std::uint32_t count = 0;
    if ((r = b.Word(0x836E652Cu, count)) != native_picker::UiReady)
        return r;
    if (!count)
        return native_picker::UiPending;
    if (count > 640u)
        return native_picker::UiRefused;
    unsigned char table[2560], again[2560];
    if ((r = b.Bytes(0x836E5B2Cu, table, count * 4u)) != native_picker::UiReady)
        return r;
    unsigned hits[2] = {};
    std::uint32_t names[2] = {};
    for (unsigned i = 0; i < count; ++i)
    {
        const std::uint32_t menu = Be32(table + i * 4u);
        unsigned char h[8], name[22];
        if (!menu || (menu & 3u))
            return native_picker::UiRefused;
        if ((r = b.Read(menu, h, 8u)) != native_picker::UiReady)
            return r;
        if ((r = b.Read(Be32(h + 4u), name, sizeof(name))) != native_picker::UiReady)
            return r;
        for (unsigned route = 0; route < 2u; ++route)
        {
            const char *target = native_picker::PatchRouteProfile(route)->name;
            const unsigned length = static_cast<unsigned>(std::strlen(target) + 1u);
            bool folded = true;
            for (unsigned n = 0; n < length; ++n)
            {
                unsigned char c = name[n];
                if (c >= 'A' && c <= 'Z')
                    c = static_cast<unsigned char>(c + ('a' - 'A'));
                if (c != static_cast<unsigned char>(target[n]))
                {
                    folded = false;
                    break;
                }
            }
            if (!folded)
                continue;
            if (std::memcmp(name, target, length) || ++hits[route] != 1u)
                return native_picker::UiRefused;
            out[route] = menu;
            names[route] = Be32(h + 4u);
        }
    }
    if (hits[0] != 1u || hits[1] != 1u)
        return native_picker::UiPending;
    if (out[0] == out[1])
        return native_picker::UiRefused;
    std::uint32_t lastCount = 0;
    if ((r = b.Word(0x836E652Cu, lastCount)) != native_picker::UiReady)
        return r;
    if (lastCount != count)
        return native_picker::UiPending;
    if ((r = b.Bytes(0x836E5B2Cu, again, count * 4u)) != native_picker::UiReady)
        return r;
    if (std::memcmp(table, again, count * 4u))
        return native_picker::UiPending;
    for (unsigned k = 0; k < 2u; ++k)
    {
        unsigned char h[8], name[22];
        if ((r = b.Read(out[k], h, 8u)) != native_picker::UiReady)
            return r;
        if (Be32(h + 4u) != names[k])
            return native_picker::UiPending;
        const unsigned n = static_cast<unsigned>(std::strlen(native_picker::PatchRouteProfile(k)->name) + 1u);
        if ((r = b.Read(names[k], name, n)) != native_picker::UiReady)
            return r;
        if (std::memcmp(name, native_picker::PatchRouteProfile(k)->name, n))
            return native_picker::UiPending;
    }
    return b.End();
}
native_picker::UiReadState PickerSupportingData(void *, std::uint32_t support, unsigned source, unsigned statement)
{
    if (source != 15u || (statement != 4758u && statement != 4871u && statement != 4320u) || !support || (support & 3u))
        return native_picker::UiRefused;
    const unsigned index = statement == 4758u ? 64u : 65u;
    const char *name = index == 64u ? "ui_mapname" : "ui_selectedFeederMap";
    const std::uint32_t global = index == 64u ? 0x836E5A18u : 0x836EE58Cu;
    native_picker::UiReadBatch b(PickerCategoryReadOps);
    native_picker::UiReadState r = b.Begin();
    if (r != native_picker::UiReady)
        return r;
    unsigned char first[24] = {}, last[24] = {}, recordBefore[8] = {}, dvarBefore[12] = {};
    std::uint32_t entryBefore = 0, objectBefore = 0;
    for (unsigned pass = 0; pass < 2u; ++pass)
    {
        unsigned char header[24], record[8], dvar[12], text[21], bound[4];
        if ((r = b.Read(support, header, 24u)) != native_picker::UiReady)
            return r;
        if (Be32(header) != 396u || Be32(header + 8u) != 116u || Be32(header + 16u) != 3276u)
            return native_picker::UiRefused;
        const unsigned counts[3] = {396u, 116u, 3276u};
        for (unsigned k = 0; k < 3u; ++k)
        {
            const std::uint32_t p = Be32(header + 4u + 8u * k);
            if (!p || (p & 3u) || std::uint64_t(p) + counts[k] * 4u > 0x100000000ULL)
                return native_picker::UiRefused;
            if ((r = b.Read(p, bound, 4u)) != native_picker::UiReady)
                return r;
            if ((r = b.Read(p + (counts[k] - 1u) * 4u, bound, 4u)) != native_picker::UiReady)
                return r;
        }
        std::uint32_t entry = 0, object = 0;
        if ((r = b.Word(Be32(header + 12u) + index * 4u, entry)) != native_picker::UiReady)
            return r;
        if (!entry || (entry & 3u))
            return native_picker::UiRefused;
        if ((r = b.Read(entry, record, 8u)) != native_picker::UiReady)
            return r;
        const unsigned length = static_cast<unsigned>(std::strlen(name) + 1u);
        if ((r = b.Read(Be32(record + 4u), text, length)) != native_picker::UiReady)
            return r;
        if (std::memcmp(text, name, length))
            return native_picker::UiRefused;
        if ((r = b.Word(global, object)) != native_picker::UiReady)
            return r;
        if (!object || (object & 3u))
            return native_picker::UiRefused;
        if ((r = b.Read(object, dvar, 12u)) != native_picker::UiReady)
            return r;
        if (dvar[6] != 7u || (Be32(record) && Be32(record) != object))
            return native_picker::UiRefused;
        if ((r = b.Read(Be32(dvar), text, length)) != native_picker::UiReady)
            return r;
        if (std::memcmp(text, name, length))
            return native_picker::UiRefused;
        if (!pass)
        {
            std::memcpy(first, header, 24u);
            std::memcpy(recordBefore, record, 8u);
            std::memcpy(dvarBefore, dvar, 12u);
            entryBefore = entry;
            objectBefore = object;
        }
        else
        {
            std::memcpy(last, header, 24u);
            if (std::memcmp(first, last, 24u) || entryBefore != entry || objectBefore != object ||
                std::memcmp(recordBefore, record, 8u) || std::memcmp(dvarBefore, dvar, 12u))
                return native_picker::UiPending;
        }
    }
    return b.End();
}

bool PickerFontsReady(void *, unsigned mask)
{
    if (mask != 0x209u || !PickerCategoryBaseReady() || !PickerLocalizationReady())
        return false;
    for (unsigned i = 0; i < 5u; ++i)
    {
        const native_picker::UiCodeWindow &w = native_picker::UiCodeWindows[i];
        if (!PickerExactRange(w.address, w.bytes, w.count))
            return false;
    }
    const std::uint32_t globals[5] = {0x836EE5E0u, 0x836EE5E4u, 0x836EE5F0u, 0x836EE5F4u, 0x836EE5FCu};
    const char *names[5] = {"fonts/bigfont", "fonts/smallfont", "fonts/normalfont", "fonts/extrabigfont",
                            "fonts/hudbigfont"};
    std::uint32_t first[5] = {};
    for (unsigned pass = 0; pass < 2u; ++pass)
        for (unsigned i = 0; i < 5u; ++i)
        {
            std::uint32_t object = 0, name = 0;
            if (!Word(globals[i], object) || !object || (object & 3u) || !Word(object, name) || !name)
                return false;
            const unsigned n = static_cast<unsigned>(std::strlen(names[i]) + 1u);
            unsigned char actual[32];
            if (n > sizeof(actual) || !Read(0, name, actual, n))
                return false;
            for (unsigned j = 0; j < n; ++j)
            {
                unsigned char c = actual[j];
                if (c >= 'A' && c <= 'Z')
                    c = static_cast<unsigned char>(c + ('a' - 'A'));
                if (c != static_cast<unsigned char>(names[i][j]))
                    return false;
            }
            if (!pass)
                first[i] = object;
            else if (first[i] != object)
                return false;
        }
    return PickerCategoryBaseReady();
}

native_picker::UiReadState PickerCapturePageSource(unsigned slot)
{
    if (slot >= PickerSlotCount)
        return native_picker::UiRefused;
    PickerPageSources[slot].valuesReady = false; /* 1439: new capture, no cached preflight */
    native_picker::UiReadBatch b(PickerCategoryReadOps);
    native_picker::UiReadState state = b.Begin();
    if (state != native_picker::UiReady)
        return state;
    std::uint32_t count = 0;
    if ((state = b.Word(0x836E652Cu, count)) != native_picker::UiReady)
        return state;
    if (!count || count > 640u)
        return native_picker::UiPending;
    unsigned char registry[2560], again[2560];
    if ((state = b.Bytes(0x836E5B2Cu, registry, count * 4u)) != native_picker::UiReady)
        return state;
    const char name[] = "settings_bonus_map_rotation";
    PickerPageSource found = {};
    found.slot = slot;
    unsigned hits = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        std::uint32_t text = 0;
        unsigned char actual[sizeof(name)];
        const std::uint32_t menu = Be32(registry + i * 4u);
        if (!menu || (menu & 3u))
            return native_picker::UiRefused;
        if ((state = b.Word(menu + 4u, text)) != native_picker::UiReady)
            return state;
        if ((state = b.Read(text, actual, sizeof(actual))) != native_picker::UiReady)
            return state;
        bool folded = true;
        for (unsigned j = 0; j < sizeof(name); ++j)
        {
            unsigned char c = actual[j];
            if (c >= 'A' && c <= 'Z')
                c = static_cast<unsigned char>(c + ('a' - 'A'));
            if (c != static_cast<unsigned char>(name[j]))
            {
                folded = false;
                break;
            }
        }
        if (folded)
        {
            if (std::memcmp(actual, name, sizeof(name)) || ++hits != 1u)
                return native_picker::UiRefused;
            found.menu = menu;
            found.index = i;
        }
    }
    if (hits != 1u)
        return native_picker::UiPending;
    unsigned char menu[188], items[196], feeder[468];
    if ((state = b.Read(found.menu, menu, sizeof(menu))) != native_picker::UiReady)
        return state;
    if (Be32(menu + 180u) != 49u || (found.table = Be32(menu + 184u)) == 0u || (found.table & 3u))
        return native_picker::UiRefused;
    if ((state = b.Read(found.table, items, sizeof(items))) != native_picker::UiReady)
        return state;
    for (unsigned i = 0; i < 49u; ++i)
    {
        found.items[i] = Be32(items + i * 4u);
        if (!found.items[i] || (found.items[i] & 3u))
            return native_picker::UiRefused;
    }
    if ((state = b.Read(found.items[26], feeder, sizeof(feeder))) != native_picker::UiReady)
        return state;
    if (Be32(feeder + 308u) != found.menu || Be32(feeder + 256u) != 6u || Be32(feeder + 376u) != 0x42400000u)
        return native_picker::UiRefused;
    std::uint32_t lastCount = 0;
    if ((state = b.Word(0x836E652Cu, lastCount)) != native_picker::UiReady)
        return state;
    if (lastCount != count)
        return native_picker::UiPending;
    if ((state = b.Bytes(0x836E5B2Cu, again, count * 4u)) != native_picker::UiReady)
        return state;
    if (std::memcmp(registry, again, count * 4u))
        return native_picker::UiPending;
    if ((state = b.End()) != native_picker::UiReady)
        return state;
    PickerPageSources[slot] = found;
    return native_picker::UiReady;
}
bool PickerPageFailure(PickerPageSource &s, native_picker::UiReadState r)
{
    if (r == native_picker::UiRefused || s.failure == native_picker::UiReady)
        s.failure = r;
    return false;
}
bool PickerPageSourceCurrent(PickerPageSource &s)
{
    if (s.slot >= PickerSlotCount || s.slot != PickerCurrentSlot || !s.menu || !s.table)
        return PickerPageFailure(s, native_picker::UiRefused);
    native_picker::UiReadBatch b(PickerCategoryReadOps);
    native_picker::UiReadState r = b.Begin();
    if (r != native_picker::UiReady)
        return PickerPageFailure(s, r);
    std::uint32_t count = 0, menu = 0, word = 0;
    unsigned char name[sizeof("settings_bonus_map_rotation")], table[196];
    if ((r = b.Word(0x836E652Cu, count)) != native_picker::UiReady || !count || count > 640u || s.index >= count)
        return PickerPageFailure(s, r == native_picker::UiReady ? native_picker::UiRefused : r);
    if ((r = b.Word(0x836E5B2Cu + s.index * 4u, menu)) != native_picker::UiReady || menu != s.menu)
        return PickerPageFailure(s, r == native_picker::UiReady ? native_picker::UiRefused : r);
    if ((r = b.Word(menu + 4u, word)) != native_picker::UiReady ||
        (r = b.Read(word, name, sizeof(name))) != native_picker::UiReady)
        return PickerPageFailure(s, r);
    if (std::memcmp(name, "settings_bonus_map_rotation", sizeof(name)))
        return PickerPageFailure(s, native_picker::UiRefused);
    if ((r = b.Word(menu + 180u, word)) != native_picker::UiReady || word != 49u ||
        (r = b.Word(menu + 184u, word)) != native_picker::UiReady || word != s.table)
        return PickerPageFailure(s, r == native_picker::UiReady ? native_picker::UiRefused : r);
    if ((r = b.Read(s.table, table, sizeof(table))) != native_picker::UiReady)
        return PickerPageFailure(s, r);
    for (unsigned i = 0; i < 49u; ++i)
        if (Be32(table + i * 4u) != s.items[i])
            return PickerPageFailure(s, native_picker::UiRefused);
    r = b.End();
    return r == native_picker::UiReady ? true : PickerPageFailure(s, r);
}
bool PickerPageFonts(void *user, unsigned mask)
{
    if (!user)
        return false;
    PickerPageSource &s = *static_cast<PickerPageSource *>(user);
    if (mask != 0x209u)
        return PickerPageFailure(s, native_picker::UiRefused);
    return PickerFontsReady(0, mask) ? true : PickerPageFailure(s, native_picker::UiPending);
}
bool PickerPageOwner(void *user)
{
    PickerPageSource &s = *static_cast<PickerPageSource *>(user);
    if (!PickerNativeWrites(0))
        return PickerPageFailure(s, native_picker::UiPending);
    return PickerPageSourceCurrent(s);
}
bool PickerPageOwns(void *user, std::uint32_t base, const unsigned char *a, const unsigned char *e, unsigned n)
{
    PickerPageSource &s = *static_cast<PickerPageSource *>(user);
    const std::uint32_t begin = reinterpret_cast<std::uint32_t>(PickerPageStorage);
    const std::uint64_t end = std::uint64_t(begin) + PickerPageStorageBytes;
    const std::uint32_t aa = reinterpret_cast<std::uint32_t>(a), ee = reinterpret_cast<std::uint32_t>(e);
    return s.slot < PickerSlotCount && n == GraphBytes && a && e && a != e && base == aa && !(aa & 15u) &&
                   !(ee & 15u) && aa >= begin && ee >= begin && std::uint64_t(aa) + n <= end &&
                   std::uint64_t(ee) + n <= end && (std::uint64_t(aa) + n <= ee || std::uint64_t(ee) + n <= aa)
               ? true
               : PickerPageFailure(s, native_picker::UiRefused);
}
bool PickerPageProvider(void *user, const RuntimeProvider &external, std::uint32_t *out)
{
    if (!user || !out)
        return false;
    *out = 0;
    PickerPageSource &s = *static_cast<PickerPageSource *>(user);
    if (external.index >= 16u || external.type != 5u || external.reference != 1u || !external.serializedName ||
        external.serializedName[0] != ',')
        return PickerPageFailure(s, native_picker::UiRefused);
    const RuntimeProvider &declared = Providers[external.index];
    if (external.sourceId != declared.sourceId || external.rolesLo != declared.rolesLo ||
        external.rolesHi != declared.rolesHi || std::strcmp(external.serializedName, declared.serializedName))
        return PickerPageFailure(s, native_picker::UiRefused);
    if (!PickerPageSourceCurrent(s))
        return false;
    std::uint32_t material = 0;
    for (unsigned item = 0; item < 49u; ++item)
    {
        const bool role =
            item < 32u ? (external.rolesLo & (1u << item)) != 0u : (external.rolesHi & (1u << (item - 32u))) != 0u;
        if (!role)
            continue;
        std::uint32_t word = 0, parent = 0;
        if (!Word(s.items[item] + 308u, parent) || parent != s.menu || !Word(s.items[item] + 172u, word) || !word)
            return PickerPageFailure(s, native_picker::UiPending);
        if (material && material != word)
            return PickerPageFailure(s, native_picker::UiRefused);
        material = word;
    }
    unsigned char before[88], after[88];
    char canonical[64] = {};
    if (!material || !Read(0, material, before, sizeof(before)) || !PickerReadName(Be32(before), canonical))
        return PickerPageFailure(s, native_picker::UiPending);
    // Source-role identity is the alias contract. Never infer comma-stripped names.
    std::strcpy(PickerMaterialLookupName, canonical);
    PickerProviderLookupState = native_picker::UiReady;
    std::uint32_t current = 0;
    const bool found = PickerLookupProvider(0, 5u, canonical, 0u, current);
    PickerMaterialLookupName[0] = 0;
    if (!found)
        return PickerPageFailure(s, PickerProviderLookupState);
    if (current != material || !Read(0, material, after, sizeof(after)) || std::memcmp(before, after, sizeof(before)))
        return PickerPageFailure(s, native_picker::UiRefused);
    if (!PickerPageSourceCurrent(s))
        return false;
    for (unsigned item = 0; item < 49u; ++item)
    {
        const bool role =
            item < 32u ? (external.rolesLo & (1u << item)) != 0u : (external.rolesHi & (1u << (item - 32u))) != 0u;
        if (role)
        {
            std::uint32_t word = 0;
            if (!Word(s.items[item] + 172u, word) || word != material)
                return PickerPageFailure(s, native_picker::UiPending);
        }
    }
    *out = material;
    return true;
}

const RuntimeNode *PickerPageNode(unsigned offset)
{
    unsigned lo = 0, hi = sizeof(Nodes) / sizeof(Nodes[0]);
    while (lo < hi)
    {
        const unsigned middle = lo + (hi - lo) / 2u;
        if (Nodes[middle].offset <= offset)
            lo = middle + 1u;
        else
            hi = middle;
    }
    if (!lo)
        return 0;
    const RuntimeNode &n = Nodes[lo - 1u];
    return offset - n.offset < n.bytes ? &n : 0;
}
bool PickerPageOwnedString(const PageView &v, std::uint32_t pointer)
{
    if (pointer < v.base || std::uint64_t(pointer) >= std::uint64_t(v.base) + v.bytes)
        return false;
    const unsigned offset = pointer - v.base;
    const RuntimeNode *n = PickerPageNode(offset);
    if (!n || n->kind != NodeString || n->offset != offset || !n->bytes || n->bytes > 4096u ||
        offset + n->bytes > v.bytes)
        return false;
    return v.expected[offset + n->bytes - 1u] == 0u &&
           std::memcmp(v.arena + offset, v.expected + offset, n->bytes) == 0;
}
bool PickerPageName(const PageView &v, unsigned offset, char (&name)[128])
{
    std::memset(name, 0, sizeof(name));
    const RuntimeNode *n = PickerPageNode(offset);
    if (!n || n->offset != offset || n->kind != NodeString || !n->bytes || n->bytes > sizeof(name) ||
        offset + n->bytes > v.bytes || v.expected[offset + n->bytes - 1u])
        return false;
    std::memcpy(name, v.expected + offset, n->bytes);
    return true;
}

bool PickerDvarNameFold(unsigned object, const char *wanted)
{
    if (!object || (object & 3u) || !wanted)
        return false;
    unsigned char header[12];
    if (!Read(0, object, header, sizeof(header)))
        return false;
    const std::uint32_t text = Be32(header);
    if (!text)
        return false;
    for (unsigned i = 0;; ++i)
    {
        unsigned char actual = 0;
        if (!Read(0, text + i, &actual, 1u))
            return false;
        unsigned char expected = static_cast<unsigned char>(wanted[i]);
        if (actual >= 'A' && actual <= 'Z')
            actual = static_cast<unsigned char>(actual + ('a' - 'A'));
        if (expected >= 'A' && expected <= 'Z')
            expected = static_cast<unsigned char>(expected + ('a' - 'A'));
        if (actual != expected)
            return false;
        if (!actual)
            return true;
    }
}
bool PickerPreflightValuesBody(PickerPageSource &s, const PageView &v);
bool PickerPreflightValues(PickerPageSource &s, const PageView &v)
{
    LoaderDiagEnter(3);
    const bool preflightOk = PickerPreflightValuesBody(s, v);
    LoaderDiagLeave(6, 7, 8);
    return preflightOk;
}
bool PickerPreflightValuesBody(PickerPageSource &s, const PageView &v)
{
    s.valuesReady = false;
    s.dvarCount = 0u;
    s.preview = 0u;
    if (!PickerCategoryBaseReady() || !PickerPageSourceCurrent(s))
        return false;
    for (unsigned i = 0; i < sizeof(Nodes) / sizeof(Nodes[0]); ++i)
    {
        const RuntimeNode &node = Nodes[i];
        if (node.kind != NodeDvar)
            continue;
        if (node.bytes != 8u || node.offset + 8u > v.pageBytes || s.dvarCount >= 128u)
            return PickerPageFailure(s, native_picker::UiRefused);
        const std::uint32_t p = Be32(v.expected + node.offset + 4u);
        if (p < v.base || p - v.base >= v.pageBytes)
            return PickerPageFailure(s, native_picker::UiRefused);
        PickerPageDvar &d = s.dvars[s.dvarCount++];
        d.nameOffset = p - v.base;
        char name[128];
        if (!PickerPageName(v, d.nameOffset, name))
            return PickerPageFailure(s, native_picker::UiRefused);
        d.object = ServerSettingsFind(0, name);
        std::memset(d.header, 0, sizeof(d.header));
        if (d.object && (!Read(0, d.object, d.header, sizeof(d.header)) || !PickerDvarNameFold(d.object, name)))
            return PickerPageFailure(s, native_picker::UiPending);
    }
    if (s.dvarCount != 116u)
        return PickerPageFailure(s, native_picker::UiRefused);
    PickerProviderLookupState = native_picker::UiReady;
    if (!PickerLookupProvider(0, 5u, native_picker::category_page::kStockPreviewName, 0u, s.preview))
        return PickerPageFailure(s, PickerProviderLookupState);
    if (!PickerCategoryBaseReady() || !PickerPageSourceCurrent(s))
        return PickerPageFailure(s, native_picker::UiPending);
    s.valuesReady = true;
    return true;
}
// Reuse a successful preflight while the captured page source is still current. Registered dvars keep
// their cached object/header (compared on every use by PickerPageDvarPointer); only dvars that were not
// registered yet (object 0) are looked up again. Any doubt returns false and the caller runs the full preflight.
bool PickerPreflightCached(PickerPageSource &s, const PageView &v)
{
    if (!s.valuesReady || s.dvarCount != 116u || !s.preview || !PickerCategoryBaseReady() ||
        !PickerPageSourceCurrent(s))
        return false;
    for (unsigned i = 0; i < s.dvarCount; ++i)
    {
        PickerPageDvar &d = s.dvars[i];
        if (d.object)
            continue;
        char name[128];
        if (!PickerPageName(v, d.nameOffset, name))
            return false;
        const std::uint32_t object = ServerSettingsFind(0, name);
        if (!object)
            continue;
        unsigned char header[12];
        if (!Read(0, object, header, sizeof(header)) || !PickerDvarNameFold(object, name))
            return false;
        d.object = object;
        std::memcpy(d.header, header, sizeof(header));
    }
    return true;
}
bool PickerPageDvarPointer(const PageView &v, unsigned nameOffset, std::uint32_t object)
{
    if (!object || (object & 3u) || v.slot >= PickerSlotCount)
        return false;
    const PickerPageSource &s = PickerPageSources[v.slot];
    if (!s.valuesReady)
        return false;
    for (unsigned i = 0; i < s.dvarCount; ++i)
    {
        const PickerPageDvar &d = s.dvars[i];
        if (d.nameOffset != nameOffset || d.object != object)
            continue;
        unsigned char current[12];
        return Read(0, object, current, sizeof(current)) && !std::memcmp(current, d.header, sizeof(current));
    }
    return false;
}
bool PickerPageDvarStatementString(const ValueField &f, std::uint32_t pointer)
{
    if (f.slot >= PickerSlotCount || f.statementOffset == 0xffffffffu || f.statementOffset + 80u > f.view.pageBytes)
        return false;
    const PickerPageSource &s = PickerPageSources[f.slot];
    if (!s.valuesReady)
        return false;
    const unsigned char *statement = f.view.expected + f.statementOffset;
    const unsigned count = Be32(statement);
    const std::uint32_t entries = Be32(statement + 4u), support = Be32(statement + 8u);
    if (!count || count > 128u || entries < f.view.base ||
        std::uint64_t(entries) - f.view.base + count * 12u > f.view.bytes || support < f.view.base ||
        std::uint64_t(support) - f.view.base + 24u > f.view.bytes)
        return false;
    const unsigned char *h = f.view.expected + (support - f.view.base);
    if (Be32(h + 8u) != 116u)
        return false;
    const std::uint32_t table = Be32(h + 12u);
    if (table < f.view.base || std::uint64_t(table) - f.view.base + 116u * 4u > f.view.bytes)
        return false;
    const unsigned char *e = f.view.expected + (entries - f.view.base);
    for (unsigned i = 0; i + 1u < count; ++i)
    {
        if (Be32(e + i * 12u) != 0u || Be32(e + i * 12u + 4u) != 26u || Be32(e + (i + 1u) * 12u) != 1u ||
            Be32(e + (i + 1u) * 12u + 4u) != 0u)
            continue;
        const unsigned index = Be32(e + (i + 1u) * 12u + 8u);
        if (index >= 116u)
            return false;
        const std::uint32_t record = Be32(f.view.expected + (table - f.view.base) + index * 4u);
        if (record < f.view.base || std::uint64_t(record) - f.view.base + 8u > f.view.bytes)
            return false;
        const std::uint32_t name = Be32(f.view.expected + (record - f.view.base) + 4u);
        if (name < f.view.base || name - f.view.base >= f.view.pageBytes)
            return false;
        for (unsigned d = 0; d < s.dvarCount; ++d)
        {
            const PickerPageDvar &v = s.dvars[d];
            if (v.nameOffset != name - f.view.base || !v.object || v.header[6] != 7u || Be32(v.header + 8u) != pointer)
                continue;
            unsigned char now[12];
            if (Read(0, v.object, now, sizeof(now)) && !std::memcmp(now, v.header, sizeof(now)))
                return true;
        }
    }
    return false;
}
bool PickerPageString(const ValueField &field, std::uint32_t pointer)
{
    if (!pointer)
        return false;
    if (PickerPageLiteral(field, pointer))
        return true;
    if (field.statementSource == 4366u && PickerCatalogThumbnailPointer(pointer))
        return true;
    if (PickerPageDvarStatementString(field, pointer))
        return true;
    return PickerNativeStringValue(field.statementSource, pointer);
}

bool PickerPageLiteral(const ValueField &f, std::uint32_t pointer)
{
    if (f.statementOffset == 0xffffffffu || f.statementOffset + 80u > f.view.bytes)
        return false;
    if (f.constantStringOffset != 0xffffffffu)
        return pointer == f.view.base + f.constantStringOffset && PickerPageOwnedString(f.view, pointer);
    const unsigned char *statement = f.view.expected + f.statementOffset;
    const unsigned count = Be32(statement);
    const std::uint32_t entries = Be32(statement + 4u);
    if (!count || count > 128u || entries < f.view.base ||
        std::uint64_t(entries) - f.view.base + count * 12u > f.view.bytes)
        return false;
    std::uint32_t literal = 0;
    const unsigned char *p = f.view.expected + (entries - f.view.base);
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned kind = Be32(p + i * 12u), type = Be32(p + i * 12u + 4u), word = Be32(p + i * 12u + 8u);
        if (kind == 0u && (type == 16u || type == 1u))
            continue;
        if (kind != 1u || type != 2u || literal)
            return false;
        literal = word;
    }
    return literal == pointer && PickerPageOwnedString(f.view, pointer);
}

bool PickerPageValue(void *user, const ValueField &field, const unsigned char *actual, const unsigned char *expected)
{
    if (!user || !actual || !expected)
        return false;
    PickerPageSource &s = *static_cast<PickerPageSource *>(user);
    if (field.slot != s.slot || field.view.sourceProfile != &s || field.view.sourceMenu != s.menu ||
        field.view.sourceRoute != 1u)
        return PickerPageFailure(s, native_picker::UiRefused);
    const unsigned kind = field.range.kind, n = field.range.bytes;
    if (!std::memcmp(actual, expected, n))
        return true;
    if (kind == ::iw5_native_page::DvarCache)
    {
        if (field.nodeKind != NodeDvar || field.relativeOffset || n != 4u || field.dvarNameOffset == 0xffffffffu)
            return PickerPageFailure(s, native_picker::UiRefused);
        const std::uint32_t object = Be32(actual);
        return !object || PickerPageDvarPointer(field.view, field.dvarNameOffset, object)
                   ? true
                   : PickerPageFailure(s, native_picker::UiRefused);
    }
    if (kind == ::iw5_native_page::ExpressionCache && field.nodeKind == NodeStatement)
    {
        if (field.relativeOffset == 12u)
            return n == 8u && !std::memcmp(actual, expected, 4u);
        if (field.relativeOffset == 32u)
            return n == 4u;
        if (field.relativeOffset != 48u || n != 8u)
            return PickerPageFailure(s, native_picker::UiRefused);
        const unsigned type = Be32(actual);
        if (type == 0u)
            return true;
        if (type == 1u)
            return (Be32(actual + 4u) & 0x7f800000u) != 0x7f800000u;
        if (type == 2u)
            return PickerPageString(field, Be32(actual + 4u));
        return PickerPageFailure(s, native_picker::UiRefused);
    }
    if (kind == ::iw5_native_page::TextResult && n == 4u && field.nodeKind == NodeItem && field.relativeOffset == 300u)
    {
        const std::uint32_t pointer = Be32(actual);
        if (field.statementOffset == 0xffffffffu || field.statementOffset + 80u > field.view.pageBytes)
            return PickerPageFailure(s, native_picker::UiRefused);
        const unsigned char *result = field.view.arena + field.statementOffset + 48u;
        return PickerPageLiteral(field, pointer) ||
                       (Be32(result) == 2u && Be32(result + 4u) == pointer && PickerPageString(field, pointer)) ||
                       PickerNativeStringValue(field.statementSource, pointer)
                   ? true
                   : PickerPageFailure(s, native_picker::UiRefused);
    }
    if (kind == ::iw5_native_page::MaterialResult && n == 4u && field.nodeKind == NodeItem &&
        field.relativeOffset == 172u && field.statementSource == 4366u)
    {
        const std::uint32_t material = Be32(actual);
        return s.valuesReady && s.preview && (material == s.preview || PickerCatalogThumbnailMaterial(material))
                   ? true
                   : PickerPageFailure(s, native_picker::UiRefused);
    }
    return PickerPageFailure(s, native_picker::UiRefused);
}
void PickerCopyPageView(const PageView &in, native_picker::CategoryPageView &out)
{
    std::memset(&out, 0, sizeof(out));
    out.arena = in.arena;
    out.expected = in.expected;
    out.base = in.base;
    out.expectedBase = in.expectedBase;
    out.bytes = in.bytes;
    out.pageBytes = in.pageBytes;
    out.menu = in.menu;
    out.row = in.row;
    out.data = in.data;
    out.table = in.table;
    std::memcpy(out.wrapperSet, in.wrapperSet, sizeof(out.wrapperSet));
    std::memcpy(out.wrapperTable, in.wrapperTable, sizeof(out.wrapperTable));
    std::memcpy(out.wrapperHandler, in.wrapperHandler, sizeof(out.wrapperHandler));
    std::memcpy(out.wrapperScript, in.wrapperScript, sizeof(out.wrapperScript));
}
native_picker::UiReadState PickerBridgeResult(PickerPageSource &s, bool ready)
{
    return ready                                   ? native_picker::UiReady
           : s.failure == native_picker::UiPending ? native_picker::UiPending
                                                   : native_picker::UiRefused;
}
native_picker::UiReadState PickerPageReady(void *, const native_picker::CategoryPageView &page, bool published)
{
    if (!PickerPageBridge)
        return native_picker::UiRefused;
    // Resolve the slot by page content. A post-match republish can advance PickerCurrentSlot
    // while the installed stock page still refers to the previous slot view; comparing only against the
    // current slot made the child page refuse to open. The page must still equal one of our own native
    // views, so this resolves identity rather than relaxing it.
    unsigned slot = PickerCurrentSlot;
    native_picker::CategoryPageView actual = {};
    bool slotFound = false;
    {
        const unsigned start = (slot < PickerSlotCount) ? slot : 0u;
        for (unsigned n = 0; n < PickerSlotCount; ++n)
        {
            const unsigned i = (start + n) < PickerSlotCount ? (start + n) : ((start + n) - PickerSlotCount);
            PickerCopyPageView(PickerNativeViews[i], actual);
            if (!std::memcmp(&actual, &page, sizeof(actual)))
            {
                slot = i;
                slotFound = true;
                break;
            }
        }
    }
    if (!slotFound)
        return native_picker::UiRefused;
    PickerPageSource &s = PickerPageSources[slot];
    s.failure = native_picker::UiReady;
    // One full preflight per publication; later published calls reuse it (see PickerPreflightCached).
    bool cached = false;
    if (published)
    {
        cached = PickerPreflightCached(s, PickerNativeViews[slot]);
        if (!cached)
        {
            s.failure = native_picker::UiReady;
            if (!PickerPreflightValues(s, PickerNativeViews[slot]))
                return s.failure == native_picker::UiPending ? native_picker::UiPending : native_picker::UiRefused;
        }
    }
    bool ready = PickerPageBridge->Ready(slot, PickerNativeOps[slot], PickerNativeViews[slot], published);
    if (!ready && cached)
    {
        s.failure = native_picker::UiReady;
        if (!PickerPreflightValues(s, PickerNativeViews[slot]))
            return s.failure == native_picker::UiPending ? native_picker::UiPending : native_picker::UiRefused;
        ready = PickerPageBridge->Ready(slot, PickerNativeOps[slot], PickerNativeViews[slot], published);
    }
    if (!ready || !published)
        s.valuesReady = false; // unpublished validation never trusts cached values (as before)
    return PickerBridgeResult(s, ready);
}

native_picker::UiReadState PickerStockReady(void *, unsigned route, const native_picker::UiDualSnapshot &snapshot,
                                            const native_picker::CategoryStockRoute &stock,
                                            std::uint32_t currentCallback)
{
    const native_picker::UiReadState code = native_picker::QualifyCategoryRunner(PickerCategoryReadOps);
    if (code != native_picker::UiReady)
        return code;
    return native_picker::QualifyPatchedClosure(PickerCategoryReadOps, PickerProfileAuthority, route, snapshot, stock,
                                                currentCallback);
}

// Native49 manager owns all three private graph/shadow slots.

native_picker::PublishOutcome PickerPublish(void *, const native_picker::TopButton &, const native_picker::Entry &)
{
    if (PickerInstalled || PickerCurrentSlot >= PickerSlotCount || !PickerPublisher || !PickerPageBridge)
        return native_picker::PublishAttemptFailed;
    const unsigned slot = PickerCurrentSlot;
    native_picker::CategoryPageView &view = PickerViews[slot];
    native_picker::UiDualSnapshot &before = PickerBaselines[slot];
    native_picker::UiDualOpen &open = PickerOpens[slot];
    native_picker::CategoryStock &stock = PickerStocks[slot];
    PickerPageSource &source = PickerPageSources[slot];
    native_picker::UiReadState state = native_picker::UiReady;
    if (PickerPageBridge->Phase(slot) == BridgePage::SlotFresh)
    {
        state = PickerPublisher->Capture(before, open, stock);
        if (state != native_picker::UiReady)
            return state == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                     : native_picker::PublishAttemptFailed;
        state = PickerCapturePageSource(slot);
        if (state != native_picker::UiReady)
            return state == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                     : native_picker::PublishAttemptFailed;
        source.failure = native_picker::UiReady;
        if (!PickerFontsReady(0, 0x209u))
            return native_picker::PublishBusyBeforeMutation;
        for (unsigned i = 0; i < 16u; ++i)
        {
            std::uint32_t material = 0;
            if (!PickerPageProvider(&source, Providers[i], &material))
                return source.failure == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                                  : native_picker::PublishAttemptFailed;
        }
        state = PickerQualifyArtwork();
        if (state != native_picker::UiReady)
            return state == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                     : native_picker::PublishAttemptFailed;
        RuntimeOps &ops = PickerNativeOps[slot];
        std::memset(&ops, 0, sizeof(ops));
        ops.user = &source;
        ops.currentOwnerAndNativeWrites = PickerPageOwner;
        ops.ownsFreshDestination = PickerPageOwns;
        ops.provider = PickerPageProvider;
        ops.value = PickerPageValue;
        ops.fontsReady = PickerPageFonts;
        ops.catalogCount = PickerCatalogEntryCount();
        ops.sourceRoute = 1u;
        ops.sourceMenu = source.menu;
        ops.sourceProfile = &source;
    }
    unsigned phase = PickerPageBridge->Phase(slot);
    if (phase == BridgePage::SlotFresh || phase == BridgePage::SlotReserved)
    {
        source.failure = native_picker::UiReady;
        state = PickerBridgeResult(source, PickerPageBridge->Prepare(slot, PickerNativeOps[slot]));
        if (state != native_picker::UiReady)
            return state == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                     : native_picker::PublishAttemptFailed;
    }
    if (PickerPageBridge->Phase(slot) == BridgePage::SlotPrepared)
    {
        source.failure = native_picker::UiReady;
        state = PickerBridgeResult(source, PickerPageBridge->Acquire(slot, PickerNativeViews[slot]));
        if (state != native_picker::UiReady)
            return state == native_picker::UiPending ? native_picker::PublishBusyBeforeMutation
                                                     : native_picker::PublishAttemptFailed;
        PickerCopyPageView(PickerNativeViews[slot], view);
    }
    if (PickerPageBridge->Phase(slot) != BridgePage::SlotIssued || !view.arena || !view.expected)
        return native_picker::PublishAttemptFailed;
    state = PickerPublisher->Publish(before, open, stock, view);
    if (state == native_picker::UiPending && !PickerPublisher->Attempted())
        return native_picker::PublishBusyBeforeMutation;
    const bool accepted = state == native_picker::UiReady;
    if (!PickerPageBridge->Complete(slot, accepted) || !accepted)
        return native_picker::PublishAttemptFailed;
    PickerGraph = view;
    PickerInstalled = true;
    return PickerQualified(0) ? native_picker::PublishComplete : native_picker::PublishAttemptFailed;
}

bool PickerRunFixedScript(const char *script)
{
    if (!PickerInstalled || !PickerGraph.row)
        return false;
    typedef void (*RunScript)(std::uint32_t, std::uint32_t, const char *);
    reinterpret_cast<RunScript>(0x823048E8u)(0x836E5AF8u, PickerGraph.row, script);
    return true;
}
bool PickerTop(const char *name)
{
    if (!PickerCoreReady())
        return false;
    const char *top = reinterpret_cast<tu24::TopStateName_TU24_t>(0x822F06D0u)(0);
    return EqualString(reinterpret_cast<std::uint32_t>(top), name, std::strlen(name) + 1u) && PickerCoreReady();
}
// One byte of state that names which precondition of the open path refused. 1 name mismatch,
// 2 parent menu not settings_map*, 3 script failed, 4 custom menu not on top after the script, 5 opened.
// The row renders in System Link but clicking does nothing, and these causes are indistinguishable
// from outside, so the cheapest possible marker is recorded at each exit.
extern "C" volatile unsigned LoaderOpenDiag[2];
extern "C" volatile unsigned LoaderClickDiag[3];
extern "C" volatile unsigned LoaderAcceptDiag[4];
extern "C" volatile unsigned LoaderPairDiag[2];
extern "C" volatile unsigned LoaderScopeDiag[8];
extern "C" volatile unsigned LoaderCustomReadyDiag[6];
// Measured: three of four accept presses returned NativeBusy from Select. Each native
// callback records which gate refused; the accept command retries a bounded number of times.
extern "C" volatile unsigned LoaderSelectGate;
extern "C" volatile unsigned LoaderSelectTrace[16];
extern "C" volatile unsigned LoaderSelectTraceCount;
extern "C" volatile unsigned LoaderStartHookDiag[6];
// Where the custom page sits in the menu stack of client 0: its position from the bottom, or -1; depth in *depth.
int PickerCustomStackPosition(unsigned *depth)
{
    std::uint32_t count = 0;
    if (depth)
        *depth = 0u;
    if (!Word(0x836E5AF8u + 0xA78u, count) || !count || count > 16u)
        return -1;
    if (depth)
        *depth = count;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        std::uint32_t menu = 0, name = 0;
        if (Word(0x836E5AF8u + 0xA38u + i * 4u, menu) && menu && Word(menu + 4u, name) &&
            EqualString(name, "iw5_custom_maps", 16u))
            return static_cast<int>(i);
    }
    return -1;
}
// One bounded line per refused or recovered open: the step (2 map list not on top, 3 script or published
// page not qualified, 4 custom page not on top after the open script, 6 recovered by closing a stale copy
// first, 7 already on top), the custom page's stack position and the stack depth (without it, after the first open
// in a session every later open was refused at an unknown step).
unsigned PickerOpenLines = 0u;
void PickerOpenTrace(unsigned step)
{
    if (PickerOpenLines >= 32u)
        return;
    ++PickerOpenLines;
    unsigned depth = 0u;
    const int position = PickerCustomStackPosition(&depth);
    const FrontendState f = Frontend();
    DiagPrint("[codxe][IW5][CustomMaps] open step=%u custom-position=%d depth=%u top=%s qualified=%u\n", step, position,
             depth, f.name[0] ? f.name : "-", PickerQualified(0) ? 1u : 0u);
}
bool PickerOpen(void *, const char *name)
{
    if (!name || std::strcmp(name, "iw5_custom_maps"))
    {
        LoaderOpenDiag[1] = 1u;
        return false;
    }
    if (PickerTop("iw5_custom_maps"))
    {
        LoaderOpenDiag[1] = 5u;
        PickerOpenTrace(7u);
        PickerCatalogSelectionBody(0u, 4096.0f, 0);
        return true;
    }
    if (!PickerTop("settings_map") && !PickerTop("settings_map_rotation"))
    {
        LoaderOpenDiag[1] = 2u;
        PickerOpenTrace(2u);
        return false;
    }
    if (!PickerRunFixedScript("\"open\" \"iw5_custom_maps\" ;"))
    {
        LoaderOpenDiag[1] = 3u;
        PickerOpenTrace(3u);
        return false;
    }
    if (!PickerTop("iw5_custom_maps"))
    {
        // A copy of the page the game still counts as open (left by a back-out) keeps "open" from pushing it
        // again: close that copy and open it once more.
        PickerOpenTrace(4u);
        if (!PickerRunFixedScript("\"close\" \"iw5_custom_maps\" ; \"open\" \"iw5_custom_maps\" ;") ||
            !PickerTop("iw5_custom_maps"))
        {
            LoaderOpenDiag[1] = 4u;
            PickerOpenTrace(4u);
            return false;
        }
        PickerOpenTrace(6u);
    }
    LoaderOpenDiag[1] = 5u;
    PickerOpenTrace(5u);
    PickerCatalogSelectionBody(0u, 4096.0f, 0);
    return true;
}
bool PickerClose(void *, const char *name)
{
    return name && !std::strcmp(name, "iw5_custom_maps") && PickerCloseChildAndParent();
}
bool PickerPartyRoute()
{
    std::uint32_t name = 0, callback = 0;
    if (!PickerCoreReady())
        return false;
    if (!Word(0x82713ED0u, name) || !EqualString(name, "xupdatepartystate", 18u) || !Word(0x82713ED4u, callback) ||
        callback != 0x82172F58u)
        return false;
    const std::uint32_t node = reinterpret_cast<std::uint32_t>(
        reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u)("xupdatepartystate"));
    return node == 0x82713ECCu && PickerCoreReady();
}

// Paint uses current bounded publication identity. Action paths below retain
// the original complete DB/provider/closure/start qualification separately.
bool PickerPaintBindings()
{
    std::uint32_t title = 0, stamp = 0;
    if (!StaticBound || !ReadPhysicalTitleIdentity(title, stamp) || title != iw5_native_guard::Title ||
        stamp != iw5_native_guard::Timestamp)
        return false;
    const std::uint32_t sites[8] = {0x82175EB8u, 0x821AC230u, 0x821AD040u, 0x822EE0C8u,
                                    0x8230A090u, 0x8230A2F0u, 0x822ED2C0u, 0x82172EC0u};
    const std::uint32_t targets[8] = {reinterpret_cast<std::uint32_t>(&LoaderFrame),
                                      Hooks.headerHook,
                                      Hooks.authHook,
                                      reinterpret_cast<std::uint32_t>(&LoaderStart),
                                      reinterpret_cast<std::uint32_t>(&LoaderCategoryMapName),
                                      reinterpret_cast<std::uint32_t>(&LoaderCategoryMapText),
                                      reinterpret_cast<std::uint32_t>(&LoaderCategoryMapInfo),
                                      reinterpret_cast<std::uint32_t>(&LoaderPartyStart)};
    for (unsigned i = 0; i < 8u; ++i)
        if (!Inside(targets[i], 4u) || !OwnedJump(sites[i], targets[i]))
            return false;
    return Inside(reinterpret_cast<std::uint32_t>(&CategoryMapNameOriginal), sizeof(CategoryMapNameOriginalWords)) &&
           Inside(reinterpret_cast<std::uint32_t>(&CategoryMapTextOriginal), sizeof(CategoryMapTextOriginalWords)) &&
           Inside(reinterpret_cast<std::uint32_t>(&CategoryMapInfoOriginal), sizeof(CategoryMapInfoOriginalWords)) &&
           PickerExactRange(reinterpret_cast<std::uint32_t>(&CategoryMapNameOriginal),
                            reinterpret_cast<const unsigned char *>(CategoryMapNameOriginalWords),
                            sizeof(CategoryMapNameOriginalWords)) &&
           PickerExactRange(reinterpret_cast<std::uint32_t>(&CategoryMapTextOriginal),
                            reinterpret_cast<const unsigned char *>(CategoryMapTextOriginalWords),
                            sizeof(CategoryMapTextOriginalWords)) &&
           PickerExactRange(reinterpret_cast<std::uint32_t>(&CategoryMapInfoOriginal),
                            reinterpret_cast<const unsigned char *>(CategoryMapInfoOriginalWords),
                            sizeof(CategoryMapInfoOriginalWords));
}
bool PickerPaintIdentity(void *)
{
    if (!StaticActive || !FrameReady || !ServerOwner(0) || !PickerConstructed || !PickerInstalled ||
        PickerCurrentSlot >= PickerSlotCount || !PickerLifetime || PickerLifetime->poisoned() ||
        PickerLifetime->activeSlot() != PickerCurrentSlot || !PickerPublisher ||
        PickerPublisher != PickerPublishers[PickerCurrentSlot] || PickerPublisher->Poisoned() ||
        !PickerPublisher->Installed() || !PickerPaintBindings())
        return false;
    const native_picker::CategoryPageView &p = PickerViews[PickerCurrentSlot];
    if (!p.arena || p.base != reinterpret_cast<std::uint32_t>(p.arena) || !p.bytes || p.bytes > 1048576u ||
        !PickerOwnedMemory(p.base, p.bytes))
    {
        PickerTrace(5u, "paint-identity", 1u, p.base, static_cast<std::uint32_t>(p.bytes));
        return false;
    }
    PickerTrace(5u, "paint-identity", 0u, p.base, static_cast<std::uint32_t>(p.bytes));
    std::uint32_t owner = 0, client = ~0u, connection = ~0u;
    return Word(0x831020E0u, owner) && owner == GetCurrentThreadId() && owner == ServerOwnerThread &&
           Word(0x836E5AF8u, client) && !client && Word(0x8271366Cu, connection) && !connection;
}
bool PickerPaintRead(void *, std::uint32_t address, unsigned char *out, std::size_t bytes)
{
    return Read(0, address, out, bytes);
}
bool PickerObserveCategory(void *, native_picker::CategoryView &out)
{
    out = native_picker::CategoryView();
    if (!PickerConstructed || !PickerInstalled || PickerCurrentSlot >= PickerSlotCount)
        return patchruntime::patched_paint::Refuse(150u);
    const unsigned slot = PickerCurrentSlot;
    const native_picker::UiDualSnapshot &b = PickerBaselines[slot];
    const native_picker::CategoryPageView &p = PickerViews[slot];
    native_picker::PaintExpected e = {};
    e.context = b.context;
    e.registryCount = b.registryCount;
    e.ownedMenu = p.menu;
    e.arenaBase = p.base;
    e.arenaBytes = static_cast<std::uint32_t>(p.bytes);
    e.mapCountAddress = native_picker::CategoryMapCount;
    e.firstRecord = native_picker::CategoryFirstRecord;
    e.filterOffset = native_picker::CategoryMapFilter;
    for (unsigned k = 0; k < 2u; ++k)
    {
        const native_picker::UiRoute &r = b.routes[k];
        const native_picker::CategoryStockRoute &s = PickerStocks[slot].routes[k];
        native_picker::PaintRoute &x = e.routes[k];
        x.menu = r.menu;
        x.menuData = Be32(r.menuWire);
        x.name = Be32(r.menuWire + 4u);
        x.index = r.index;
        x.itemCount = r.itemCount;
        x.table = r.itemsAddress;
        x.item = s.item;
        x.listBox = s.listBox;
        x.originalEventSet = s.originalEventSet;
        x.wrapperSet = p.wrapperSet[k];
        x.wrapperTable = p.wrapperTable[k];
        x.wrapperHandler = p.wrapperHandler[k];
        x.wrapperScript = p.wrapperScript[k];
    }
    const native_picker::PaintOps ops = {0, PickerPaintIdentity, PickerPaintRead};
    return patchruntime::CapturePatchedCategoryPaint(ops, e, out);
}

// Private resident bytes use bounded memcpy; never the per-byte game MapRead.
bool PickerPrivateCopy(const native_picker::CategoryPageView &p, std::uint32_t address, unsigned bytes,
                       unsigned char *out)
{
    if (!p.arena || !out || !bytes || bytes > 512u || p.base != reinterpret_cast<std::uint32_t>(p.arena) ||
        address < p.base || std::uint64_t(address) + bytes > std::uint64_t(p.base) + p.bytes)
        return false;
    std::memcpy(out, p.arena + (address - p.base), bytes);
    return true;
}
struct PickerChildStamp
{
    std::uint32_t registry, owned, depth, stack[16], menu[4], table[49], route;
};
bool PickerChildOnce(PickerChildStamp &out, bool topRequired)
{
    std::memset(&out, 0, sizeof(out));
    if (PickerCurrentSlot >= PickerSlotCount)
        return false;
    const native_picker::CategoryPageView &p = PickerViews[PickerCurrentSlot];
    const native_picker::UiDualSnapshot &before = PickerBaselines[PickerCurrentSlot];
    if (!Word(before.context + 0xA34u, out.registry) || out.registry != before.registryCount + 1u ||
        !Word(before.context + 0x34u + before.registryCount * 4u, out.owned) || out.owned != p.menu ||
        !Word(before.context + 0xA78u, out.depth) || !out.depth || out.depth > 16u)
        return false;
    unsigned char stack[64];
    if (!Read(0, before.context + 0xA38u, stack, out.depth * 4u))
        return false;
    for (unsigned i = 0; i < out.depth; ++i)
        out.stack[i] = Be32(stack + i * 4u);
    if (topRequired && out.stack[out.depth - 1u] != p.menu)
        return false;
    out.route = 2u;
    for (unsigned i = 0; i < out.depth; ++i)
        for (unsigned r = 0; r < 2u; ++r)
            if (out.stack[i] == before.routes[r].menu)
                out.route = r;
    if (out.route >= 2u)
        return false;
    for (unsigned r = 0; r < 2u; ++r)
    {
        const native_picker::UiRoute &q = before.routes[r];
        const native_picker::PatchRoute &profile = *native_picker::PatchRouteProfile(r);
        const native_picker::CategoryStockRoute &stock = PickerStocks[PickerCurrentSlot].routes[r];
        std::uint32_t current = 0;
        if (q.itemCount != profile.count || stock.item != q.items[profile.feeder] ||
            !Word(before.context + 0x34u + q.index * 4u, current) || current != q.menu ||
            !Word(q.menu + 180u, current) || current != profile.count || !Word(q.menu + 184u, current) ||
            current != q.itemsAddress || !Word(q.itemsAddress + profile.feeder * 4u, current) ||
            current != stock.item || !Word(stock.item + 308u, current) || current != q.menu ||
            !Word(stock.item + 256u, current) || current != 6u || !Word(stock.item + 376u, current) ||
            current != profile.special || !Word(stock.item + 396u, current) || current != stock.listBox ||
            !Word(stock.listBox + 436u, current) || current != p.wrapperSet[r])
            return false;
    }
    unsigned char menu[188], table[196], itemParent[4], itemType[4], itemSpecial[4];
    if (!PickerPrivateCopy(p, p.menu, sizeof(menu), menu))
        return false;
    out.menu[0] = Be32(menu);
    out.menu[1] = Be32(menu + 4u);
    out.menu[2] = Be32(menu + 180u);
    out.menu[3] = Be32(menu + 184u);
    if (out.menu[0] != p.data || out.menu[2] != 49u || out.menu[3] != p.table ||
        !PickerPrivateCopy(p, p.table, sizeof(table), table))
        return false;
    unsigned reserved = 0;
    for (unsigned i = 0; i < 49u; ++i)
    {
        out.table[i] = Be32(table + i * 4u);
        if (out.table[i] < p.base || std::uint64_t(out.table[i]) + 468u > std::uint64_t(p.base) + p.bytes ||
            !PickerPrivateCopy(p, out.table[i] + 308u, 4u, itemParent) || Be32(itemParent) != p.menu ||
            !PickerPrivateCopy(p, out.table[i] + 256u, 4u, itemType) ||
            !PickerPrivateCopy(p, out.table[i] + 376u, 4u, itemSpecial))
            return false;
        if (Be32(itemType) == 6u && Be32(itemSpecial) == native_picker::NativeCatalog::FeederBits())
        {
            if (out.table[i] != p.row || ++reserved != 1u)
                return false;
        }
    }
    return reserved == 1u;
}
bool PickerCatalogScope(unsigned client, std::uint32_t item, native_picker::CatalogScope &out)
{
    out = native_picker::CatalogScope();
    if (client || !PickerPaintIdentity(0) || !PickerCatalogOriginalBinding())
        return false;
    const native_picker::CategoryPageView &p = PickerViews[PickerCurrentSlot];
    if (item && item != p.row)
        return false;
    PickerChildStamp a = {}, b = {};
    if (!PickerChildOnce(a, true) || !PickerChildOnce(b, true) || std::memcmp(&a, &b, sizeof(a)) ||
        !PickerPaintIdentity(0) || !PickerCatalogOriginalBinding())
        return false;
    out.qualified = true;
    out.ownedChild = true;
    out.ownerCurrent = true;
    out.titleCurrent = true;
    out.published = true;
    out.client = 0u;
    out.menu = p.menu;
    out.listItem = p.row;
    out.ownerThread = GetCurrentThreadId();
    out.lifetimeSerial = (PickerRecycles << 8) + PickerCurrentSlot + 1u;
    return true;
}
bool PickerCheapScriptReady()
{
    return PickerPaintIdentity(0) && PickerCatalogOriginalBinding() &&
           PickerExactRange(0x823048E8u, PickerScriptWindow, sizeof(PickerScriptWindow));
}
bool PickerRunCheapScript(std::uint32_t item, const char *script)
{
    if (!script || !item || !PickerCheapScriptReady())
        return false;
    typedef void (*RunScript)(std::uint32_t, std::uint32_t, const char *);
    reinterpret_cast<RunScript>(0x823048E8u)(0x836E5AF8u, item, script);
    return PickerCheapScriptReady();
}
bool PickerFocusChangeMap()
{
    if (!PickerCheapScriptReady())
        return false;
    std::uint32_t depth = 0, top = 0;
    if (!Word(0x836E6570u, depth) || !depth || depth > 16u || !Word(0x836E6530u + (depth - 1u) * 4u, top))
        return false;
    unsigned char menu[188];
    if (!Read(0, top, menu, sizeof(menu)))
        return false;
    const std::uint32_t count = Be32(menu + 180u), table = Be32(menu + 184u);
    if (!count || count > 64u || !table)
        return false;
    std::uint32_t chosen = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        std::uint32_t item = 0, name = 0, parent = 0;
        if (!Word(table + i * 4u, item) || !item || !Word(item + 308u, parent) || parent != top || !Word(item, name))
            return false;
        if (!name)
            continue;
        unsigned char text[11];
        if (!Read(0, name, text, sizeof(text)))
            return false;
        if (!std::memcmp(text, "change_map", 11u))
        {
            if (chosen)
                return false;
            chosen = item;
        }
    }
    if (!chosen || !PickerRunCheapScript(chosen, "\"setfocus\" \"change_map\" ;"))
        return false;
    std::uint32_t flags = 0;
    return Word(chosen + 72u, flags) && (flags & 2u) != 0u;
}
bool PickerCloseChildAndParent()
{
    native_picker::CatalogScope scope = {};
    PickerChildStamp state = {};
    if (!PickerCatalogScope(0u, 0u, scope) || !PickerChildOnce(state, true))
        return false;
    const char *script = state.route ? "\"close\" \"self\" ; \"close\" \"settings_map_rotation\" ;"
                                     : "\"close\" \"self\" ; \"close\" \"settings_map\" ;";
    if (!PickerRunCheapScript(scope.listItem, script))
        return false;
    return PickerFocusChangeMap();
}

const char *PickerOriginalName(void *, int row)
{
    return PickerPaintBindings() ? CategoryMapNameOriginal(row) : 0;
}
const char *PickerOriginalText(void *, unsigned client, std::uint32_t arg4, int row, int col, std::uint32_t arg7)
{
    return PickerPaintBindings() ? CategoryMapTextOriginal(client, arg4, row, col, arg7) : 0;
}
const char *PickerOriginalInfo(void *, const char *column, const char *map)
{
    return PickerPaintBindings() ? CategoryMapInfoOriginal(column, map) : 0;
}
bool PickerObserveCategoryFull(void *, native_picker::CategoryView &out)
{
    out = native_picker::CategoryView();
    if (!PickerConstructed || !PickerCategoryBaseReady())
        return false;
    native_picker::UiDualSnapshot snapshot = {};
    native_picker::ReadOnlyUiDualAdapter reader(PickerCategoryReadOps, PickerProfileAuthority);
    if (reader.Inspect(0u, snapshot) != native_picker::UiReady)
        return false;
    std::uint32_t stackCount = 0, top = 0;
    if (!Word(snapshot.context + 0xA78u, stackCount) || !stackCount || stackCount > 16u ||
        !Word(snapshot.context + 0xA38u + (stackCount - 1u) * 4u, top))
        return false;
    unsigned route = top == snapshot.routes[0].menu ? 0u : top == snapshot.routes[1].menu ? 1u : 2u;
    if (route >= 2u)
        return false;
    const native_picker::UiRoute &r = snapshot.routes[route];
    const native_picker::CategoryStockRoute &stock = PickerStocks[PickerCurrentSlot].routes[route];
    std::uint32_t list = 0, cursor = 0, callback = 0;
    if (!Word(r.items[native_picker::PatchRouteProfile(route)->feeder] + 396u, list) || !list ||
        native_picker::QualifyCategoryCursor(PickerCategoryReadOps,
                                             r.items[native_picker::PatchRouteProfile(route)->feeder], list,
                                             route) != native_picker::UiReady ||
        !Word(r.items[native_picker::PatchRouteProfile(route)->feeder] + 380u, cursor) ||
        !Word(list + 436u, callback) || cursor >= 1024u)
        return false;
    out.route = route;
    out.localClient = 0u;
    out.cursor = cursor;
    out.context = snapshot.context;
    out.menu = r.menu;
    out.item = r.items[native_picker::PatchRouteProfile(route)->feeder];
    out.listBox = list;
    out.originalEventSet = stock.originalEventSet;
    out.ownerCurrent = true;
    out.titleCurrent = true;
    out.callbacksBound = PickerInstalled && stock.item == out.item && stock.listBox == list &&
                         callback == PickerViews[PickerCurrentSlot].wrapperSet[route];
    out.publicationCurrent = out.callbacksBound; // Row identity never depends on transient asset availability.
    SettingsDvarValue subscriber = {}, show = {};
    if (PickerCategoryDvar("accessToSubscriberContent", 0u, subscriber) != EngineReady ||
        PickerCategoryDvar("ui_showDLCMaps", 0u, show) != EngineReady || subscriber.value > 1u || show.value > 1u)
        return false;
    std::uint32_t subscriberObject = 0, showObject = 0, count = 0;
    if (!Word(0x830CDB9Cu, subscriberObject) || subscriberObject != subscriber.object ||
        !Word(0x836E5AB4u, showObject) || showObject != show.object || !Word(native_picker::CategoryMapCount, count) ||
        !count || count > 1023u)
        return false;
    out.subscriberSyntheticAvailable = subscriber.value != 0u;
    out.showDlcMaps = show.value != 0u;
    // Only the exact primary non-DLC index mapping is qualified here. Native DLC
    // entitlement filtering is left to the untouched retail path, never guessed.
    if (!out.showDlcMaps && PickerCategoryIndexCode())
    {
        unsigned visible = out.subscriberSyntheticAvailable ? 1u : 0u;
        bool found = out.subscriberSyntheticAvailable && cursor == 0u;
        // The custom row follows BONUS MAPS (NativeCategory::CustomRow) whenever the map list counts it.
        if (PickerCustomRowActive())
        {
            if (visible == cursor)
                found = true;
            ++visible;
        }
        for (unsigned i = 0; i < count; ++i)
        {
            const std::uint32_t record = native_picker::CategoryFirstRecord + i * 0xA78u;
            std::uint32_t dlc = 0, again = 0;
            if (!Word(record + native_picker::CategoryMapFilter, dlc) ||
                !Word(record + native_picker::CategoryMapFilter, again) || again != dlc)
                return false;
            if (dlc == 0u)
            {
                if (visible == cursor)
                {
                    found = true;
                }
                ++visible;
            }
        }
        std::uint32_t lastCount = 0;
        if (!Word(native_picker::CategoryMapCount, lastCount) || lastCount != count)
            return false;
        SettingsDvarValue s2 = {}, d2 = {};
        if (PickerCategoryDvar("accessToSubscriberContent", 0u, s2) != EngineReady ||
            PickerCategoryDvar("ui_showDLCMaps", 0u, d2) != EngineReady || s2.object != subscriber.object ||
            s2.value != subscriber.value || d2.object != show.object || d2.value != show.value)
            return false;
        out.visibleCount = visible;
        out.countIndexQualified = found && cursor < visible;
    }
    native_picker::StartString selectedMap = {};
    if (!PickerCategoryString("ui_selectedFeederMap", 0x836EE58Cu, 63u, selectedMap))
        return false;
    std::memcpy(out.selectedMap, selectedMap.text, sizeof(out.selectedMap));

    std::uint32_t afterCursor = 0, afterTop = 0, afterCount = 0;
    return Word(out.item + 380u, afterCursor) && afterCursor == cursor && Word(snapshot.context + 0xA78u, afterCount) &&
           afterCount == stackCount && Word(snapshot.context + 0xA38u + (stackCount - 1u) * 4u, afterTop) &&
           afterTop == top && PickerCategoryBaseReady();
}
bool PickerStockDispatchReady(void *, const native_picker::CategoryView &view)
{
    native_picker::CategoryView now = {};
    const bool full = PickerObserveCategoryFull(0, now);
    if (!full || std::memcmp(&now, &view, sizeof(now)))
    {
        // The full observation must equal the paint observation the press was decided on. Bounded: 16 lines.
        static unsigned lines = 0u;
        if (lines < 16u)
        {
            ++lines;
            DiagPrint("[codxe][IW5][CustomMaps] stock-check differs full=%u cursor=%u/%u visible=%u/%u qualified=%u/%u "
                     "route=%u/%u bound=%u/%u\n",
                     full ? 1u : 0u, now.cursor, view.cursor, now.visibleCount, view.visibleCount,
                     now.countIndexQualified ? 1u : 0u, view.countIndexQualified ? 1u : 0u, now.route, view.route,
                     now.callbacksBound ? 1u : 0u, view.callbacksBound ? 1u : 0u);
        }
        return false;
    }
    native_picker::UiDualSnapshot snapshot = {};
    native_picker::ReadOnlyUiDualAdapter reader(PickerCategoryReadOps, PickerProfileAuthority);
    if (reader.Inspect(0u, snapshot) != native_picker::UiReady)
        return false;
    const native_picker::CategoryStockRoute &stock = PickerStocks[PickerCurrentSlot].routes[view.route];
    return PickerStockReady(0, view.route, snapshot, stock, PickerViews[PickerCurrentSlot].wrapperSet[view.route]) ==
           native_picker::UiReady;
}
void PickerRunOriginal(void *, const native_picker::CategoryView &view)
{
    if (!PickerStockDispatchReady(0, view))
        return;
    // Separate runner and whole-closure qualifiers pin native code/evaluator;
    // the source-owned original event set is borrowed only for retail rows.
    typedef void (*RunEvents)(std::uint32_t, std::uint32_t, std::uint32_t);
    reinterpret_cast<RunEvents>(0x82304A10u)(view.context, view.item, view.originalEventSet);
}
bool PickerCustomReady(void *, const native_picker::CategoryView &)
{
    if (!PickerInstalled)
    {
        LoaderCustomReadyDiag[0] = 1u;
        return false;
    }
    if (!PickerCoreReadySelectable())
    {
        LoaderCustomReadyDiag[1] = 1u;
        return false;
    }
    LoaderCustomReadyDiag[2] = PickerQualified(0) ? 0u : 1u;
    if (PickerQualifyArtwork() != native_picker::UiReady)
    {
        LoaderCustomReadyDiag[3] = 1u;
        return false;
    }
    if (!native_picker::SupportedSession(PickerSession()))
    {
        LoaderCustomReadyDiag[4] = 1u;
        return false;
    }
    LoaderCustomReadyDiag[5] = 1u;
    return true;
}
// After a B back-out every later press stopped in Picker::Open before the open script
// (no "open step" line). A B back-out closes the page through the game, which leaves the runtime fields it
// wrote while the page was open; the published-page check then refuses. While the page is off the menu
// stack, put it back to its published bytes, and print where the check refused (bounded: 24 lines).
unsigned PickerReopenLines = 0u;
void PickerReopenRepair()
{
    if (!PickerInstalled || !PickerPageBridge || PickerCurrentSlot >= PickerSlotCount || !PickerPublisher ||
        !PickerPublisher->Installed())
        return;
    unsigned depth = 0u;
    if (PickerCustomStackPosition(&depth) >= 0 || !depth)
        return;
    unsigned where = 0u;
    std::uint32_t actual = 0u, shadow = 0u;
    const unsigned code = PickerPageBridge->Diagnose(PickerCurrentSlot, where, actual, shadow);
    if (code != 4u && code != 2u)
    {
        if (code && PickerReopenLines < 24u)
        {
            ++PickerReopenLines;
            DiagPrint("[codxe][IW5][CustomMaps] page-check code=%u where=%u restore=0\n", code, where);
        }
        return;
    }
    unsigned changed = 0u, first = 0u, last = 0u;
    const bool restored = PickerPageBridge->RestoreClosed(PickerCurrentSlot, changed, first, last);
    unsigned after = 0u;
    std::uint32_t a2 = 0u, s2 = 0u;
    const unsigned again = PickerPageBridge->Diagnose(PickerCurrentSlot, after, a2, s2);
    if (PickerReopenLines < 24u)
    {
        ++PickerReopenLines;
        DiagPrint(
            "[codxe][IW5][CustomMaps] page-restore code=%u at=%u word=%08X/%08X ok=%u changed=%u first=%u last=%u "
                 "after=%u\n",
                 code, where, actual, shadow, restored ? 1u : 0u, changed, first, last, again);
    }
}
bool PickerOpenCategory(void *, const native_picker::CategoryView &)
{
    ++LoaderClickDiag[2];
    if (!PickerObject)
        return false;
    PickerReopenRepair();
    const native_picker::Result result = PickerObject->Open(PickerSession(), native_picker::GamepadAccept);
    return result == native_picker::Ready;
}
// A refused press must never take the stock maps with it. The map lists' event set is the page's wrapper;
// when the check behind Activate refuses a press for a reason outside the custom row (the page dropped from the menu
// registry by a frontend menu reload, a stock closure check not passing), the press still runs the list's own retail
// action, exactly as step 10 does. It is taken only from a list that is on the menu stack and whose event set is
// this slot's wrapper, so the press came through that list and the original event set was captured from the same
// menu. The custom row and the custom sentinel never fall through to it. Bounded log: 16 lines.
unsigned PickerStockFallbackLines = 0u;
bool PickerStockFallback()
{
    if (!PickerConstructed || PickerCurrentSlot >= PickerSlotCount || !ServerOwner(0))
        return false;
    const unsigned slot = PickerCurrentSlot;
    const native_picker::UiDualSnapshot &b = PickerBaselines[slot];
    const native_picker::CategoryPageView &p = PickerViews[slot];
    const std::uint32_t context = 0x836E5AF8u;
    std::uint32_t depth = 0u, stack[16] = {};
    if (b.context != context || !Word(context + 0xA78u, depth) || !depth || depth > 16u)
        return false;
    for (unsigned i = 0; i < depth; ++i)
        if (!Word(context + 0xA38u + i * 4u, stack[i]))
            return false;
    unsigned route = 2u;
    for (unsigned i = 0; i < depth; ++i)
        for (unsigned k = 0; k < 2u; ++k)
            if (stack[i] && stack[i] == b.routes[k].menu)
                route = k;
    if (route >= 2u)
        return false;
    const native_picker::CategoryStockRoute &s = PickerStocks[slot].routes[route];
    std::uint32_t owner = 0u, list = 0u, events = 0u, cursor = ~0u;
    if (!s.item || !s.listBox || !s.originalEventSet || !p.wrapperSet[route] || !Word(s.item + 308u, owner) ||
        owner != b.routes[route].menu || !Word(s.item + 396u, list) || list != s.listBox ||
        !Word(s.listBox + 436u, events) || events != p.wrapperSet[route] || !Word(s.item + 380u, cursor))
        return false;
    native_picker::StartString selected = {};
    const bool customRow = static_cast<int>(cursor) == CustomRowIndex && PickerCustomRowActive();
    const bool sentinel = !PickerCategoryString("ui_selectedFeederMap", 0x836EE58Cu, 63u, selected) ||
                          !std::strcmp(selected.text, native_picker::NativeCategory::Sentinel());
    if (PickerStockFallbackLines < 16u)
    {
        ++PickerStockFallbackLines;
        DbgPrint("[codxe][IW5][CustomMaps] press stock-fallback route=%u row=%d custom-row=%u run=%u\n", route,
                 static_cast<int>(cursor), customRow ? 1u : 0u, customRow || sentinel ? 0u : 1u);
    }
    if (customRow || sentinel)
        return false;
    typedef void (*RunEvents)(std::uint32_t, std::uint32_t, std::uint32_t);
    reinterpret_cast<RunEvents>(0x82304A10u)(context, s.item, s.originalEventSet);
    return true;
}
unsigned PickerPressLines = 0u;
void PickerRouteCommand()
{
    ++LoaderClickDiag[0];
    if (!PickerCategory || !ServerOwner(0))
    {
        if (PickerPressLines < 64u)
        {
            ++PickerPressLines;
            DiagPrint("[codxe][IW5][CustomMaps] press n=%u refused category=%u owner=%u\n", LoaderClickDiag[0],
                     PickerCategory ? 1u : 0u, ServerOwner(0) ? 1u : 0u);
        }
        return;
    }
    LoaderClickDiag[1] = static_cast<unsigned>(PickerCategory->Activate());
    // Steps 1, 3 and 9 are the view and stock checks; 4 to 7 belong to the custom row and stay refused.
    const unsigned step = PickerCategory->lastStep();
    if (LoaderClickDiag[1] == static_cast<unsigned>(native_picker::CategoryRefused) &&
        (step == 1u || step == 3u || step == 9u) && PickerStockFallback())
        LoaderClickDiag[1] = static_cast<unsigned>(native_picker::CategoryStockDispatched);
    // result: 0 refused, 1 busy, 2 custom page opened, 3 retail action run. step: NativeCategory::lastStep.
    if (PickerPressLines < 64u)
    {
        ++PickerPressLines;
        DiagPrint("[codxe][IW5][CustomMaps] press n=%u result=%u step=%u row=%d custom-row=%u ready=%08X\n",
                 LoaderClickDiag[0], LoaderClickDiag[1], PickerCategory->lastStep(),
                 static_cast<int>(PickerCategory->lastCursor()), PickerCustomRowActive() ? 1u : 0u,
                 (LoaderCustomReadyDiag[0] << 20) | (LoaderCustomReadyDiag[1] << 16) |
                     (LoaderCustomReadyDiag[3] << 12) | (LoaderCustomReadyDiag[4] << 8) |
                     (LoaderCustomReadyDiag[5] << 4));
        // Where the paint capture behind View() stopped (stage 0 = passed; paint_runtime.inc.h).
        const patchruntime::patched_paint::PatchedPaintDiag &d = patchruntime::patched_paint::PaintDiag();
        DiagPrint("[codxe][IW5][CustomMaps] press-view stage=%u route=%u registry=%u stack=%u visible=%u flags=%08X\n",
                 d.stage, d.route, d.registryCount, d.stackCount, d.visible, d.flags);
    }
}

bool PickerSameCatalogScope(const native_picker::CatalogScope &a, const native_picker::CatalogScope &b)
{
    return a.menu == b.menu && a.listItem == b.listItem && a.ownerThread == b.ownerThread &&
           a.lifetimeSerial == b.lifetimeSerial && a.client == b.client;
}
bool PickerChildOpenedObserved = false;
void PickerOpenedCommand()
{
    native_picker::CatalogScope scope = {};
    if (PickerCatalogScope(0u, 0u, scope))
    {
        PickerChildOpenedObserved = true;
        PickerCatalogSelectionBody(0u, 4096.0f, 0);
    }
}
void PickerBackCommand()
{
    if (ServerOwner(0))
        PickerCloseChildAndParent();
}
volatile std::uint32_t PickerCloseRequests = 0u;
void PickerCloseRequestedCommand()
{
    if (ServerOwner(0))
        ++PickerCloseRequests;
}
void PickerClosedCommand()
{
    if (ServerOwner(0))
        PickerChildOpenedObserved = false;
}
const char *const PickerExtraCommandNames[5] = {"iw5_custom_map_opened", "iw5_custom_map_close_request",
                                                "iw5_custom_map_closed", "iw5_custom_map_back",
                                                "iw5_custom_map_accept"};
void (*const PickerExtraCommandFunctions[5])() = {PickerOpenedCommand, PickerCloseRequestedCommand, PickerClosedCommand,
                                                  PickerBackCommand, PickerCatalogAcceptCommand};
tu24::cmd_function_s PickerExtraCommandNodes[5] = {};

bool InitializePicker()
{
    // Storage construction performs no native calls and is safe before frontend readiness.
    if (PickerConstructed)
        return true;
    const ManifestEntry(&pair)[2] = FixedManifestPair();
    PickerEntry.displayName = "Custom Maps";
    PickerEntry.prelude = &pair[ManifestPrelude];
    PickerEntry.main = &pair[ManifestMain];
    PickerEntry.gametypes = PickerModes;
    PickerEntry.gametypeCount = PickerModeCount;
    const native_picker::Artwork thumbnail = {native_picker::category_page::kStockPreviewName,
                                              native_picker::category_page::kStockPreviewName,
                                              324u,
                                              184u,
                                              49152u,
                                              native_picker::StockImagePlaceholder};
    const native_picker::Artwork loadscreen = {
        "$levelbriefing", "$levelbriefing", 1280u, 720u, 491520u, native_picker::StockImagePlaceholder};
    PickerEntry.thumbnail = thumbnail;
    PickerEntry.loadscreen = loadscreen;
    PickerOps.user = 0;
    PickerOps.qualified = PickerQualifiedSelect;
    PickerOps.artworkAvailable = BindPickerArtwork;
    PickerOps.boldFont = PickerBold;
    PickerOps.publish = PickerPublish;
    PickerOps.open = PickerOpen;
    PickerOps.closeToStock = PickerClose;
    PickerOps.fixedPairMatches = PickerFixedPair;
    PickerReadOps.user = 0;
    PickerReadOps.guard = PickerReadGuard;
    PickerReadOps.currentThread = PickerCurrentThread;
    PickerReadOps.read = Read;
    PickerProfileAuthority.user = 0;
    PickerProfileAuthority.resolvePair = PickerResolvePatchedPair;
    PickerProfileAuthority.support = PickerSupportingData;
    PickerReader =
        new (PickerReaderStorage) native_picker::ReadOnlyUiDualAdapter(PickerReadOps, PickerProfileAuthority);
    PickerCategoryReadOps = PickerReadOps;
    PickerCategoryReadOps.guard = PickerCategoryGuard;
    PickerResolverOps.ui = PickerReadOps;
    PickerResolverOps.lookup = PickerLookupProvider;
    PickerResolver = new (PickerResolverStorage) native_picker::NativeUiProviderBatch(PickerResolverOps);
    PickerPublishOps.profile = PickerProfileAuthority;
    PickerPublishOps.ui = PickerReadOps;
    PickerPublishOps.write = PickerWritePublishedWord;
    PickerPublishOps.fence = PickerPublishFence;
    PickerPublishOps.pageReady = PickerPageReady;
    PickerPublishOps.stockReady = PickerStockReady;
    PickerCategoryOps.user = 0;
    PickerCategoryOps.observe = PickerObserveCategory;
    PickerCategoryOps.originalMapName = PickerOriginalName;
    PickerCategoryOps.originalMapText = PickerOriginalText;
    PickerCategoryOps.originalMapInfo = PickerOriginalInfo;
    PickerCategoryOps.stockReady = PickerStockDispatchReady;
    PickerCategoryOps.runOriginal = PickerRunOriginal;
    PickerCategoryOps.customReady = PickerCustomReady;
    PickerCategoryOps.openCustom = PickerOpenCategory;
    PickerCategory =
        new (PickerCategoryStorage) native_picker::NativeCategory(PickerCategoryOps, "iw5_custom_maps_category");
    if (!PickerPageStorage)
        return false;
    PickerPageBridge = new (PickerPageStorage) BridgePage;
    for (unsigned i = 0; i < PickerSlotCount; ++i)
    {
        PickerPublishers[i] = new (PickerPublisherStorage[i]) patchruntime::CategoryPublisher(PickerPublishOps);
        PickerObjects[i] = new (PickerObjectStorage[i]) native_picker::Picker(PickerEntry, PickerOps);
    }
    PickerPublisher = PickerPublishers[0];
    PickerObject = PickerObjects[0];
    PickerLifetime = new (PickerLifetimeStorage) native_picker::NativeUiLifecycle;
    PickerStartGuard = new (PickerStartStorage) native_picker::StartGuard;
    __sync();
    PickerConstructed = true;
    return true;
}
bool RegisterPickerCommand()
{
    if (!Exact(0x82288AC0u, RegistrarWindow, 16u) || !Exact(0x82288A60u, CmdFindWindow, 16u) ||
        !PickerCategoryBindings())
        return false;
    tu24::Cmd_FindCommand_TU24_t find = reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u);
    if (find(PickerCommandName) || find(PickerRouteCommandName))
        return false;
    for (unsigned i = 0; i < 5u; ++i)
        if (find(PickerExtraCommandNames[i]))
            return false;
    reinterpret_cast<tu24::Cmd_AddCommandInternal_TU24_t>(0x82288AC0u)(PickerCommandName, &PickerSelectCommand,
                                                                       &PickerCommandNode);
    reinterpret_cast<tu24::Cmd_AddCommandInternal_TU24_t>(0x82288AC0u)(PickerRouteCommandName, &PickerRouteCommand,
                                                                       &PickerRouteCommandNode);
    for (unsigned i = 0; i < 5u; ++i)
        reinterpret_cast<tu24::Cmd_AddCommandInternal_TU24_t>(0x82288AC0u)(
            PickerExtraCommandNames[i], PickerExtraCommandFunctions[i], &PickerExtraCommandNodes[i]);
    if (!Exact(0x82288A60u, CmdFindWindow, 16u) || find(PickerCommandName) != &PickerCommandNode ||
        PickerCommandNode.name != PickerCommandName || PickerCommandNode.function != &PickerSelectCommand ||
        find(PickerRouteCommandName) != &PickerRouteCommandNode ||
        PickerRouteCommandNode.name != PickerRouteCommandName || PickerRouteCommandNode.function != &PickerRouteCommand)
        return false;
    for (unsigned i = 0; i < 5u; ++i)
        if (find(PickerExtraCommandNames[i]) != &PickerExtraCommandNodes[i] ||
            PickerExtraCommandNodes[i].name != PickerExtraCommandNames[i] ||
            PickerExtraCommandNodes[i].function != PickerExtraCommandFunctions[i])
            return false;
    return true;
}

void PickerSelectCommand()
{
    PickerCatalogAcceptCommand();
}
bool PickerOldOwnedAbsent(const native_picker::UiDualSnapshot &now)
{
    if (now.routes[0].itemCount != native_picker::UiStockCount(0u) ||
        now.routes[1].itemCount != native_picker::UiStockCount(1u) || now.registryCount > 640u)
        return false;
    for (unsigned route = 0; route < 2u; ++route)
    {
        const native_picker::UiRoute &r = now.routes[route];
        std::uint32_t list = 0, callback = 0;
        if (!Word(r.items[native_picker::PatchRouteProfile(route)->feeder] + 396u, list) || !list ||
            !Word(list + 436u, callback))
            return false;
        for (unsigned old = 0; old < PickerSlotCount; ++old)
        {
            const native_picker::CategoryPageView &v = PickerViews[old];
            if (!v.base || !v.bytes)
                continue;
            const std::uint32_t end = v.base + static_cast<std::uint32_t>(v.bytes);
            if (end < v.base)
                return false;
            if ((r.menu >= v.base && r.menu < end) || (r.itemsAddress >= v.base && r.itemsAddress < end) ||
                (list >= v.base && list < end) || (callback >= v.base && callback < end))
                return false;
            for (unsigned i = 0; i < now.registryCount; ++i)
                if (now.registry[i] >= v.base && now.registry[i] < end)
                    return false;
            for (unsigned i = 0; i < r.itemCount; ++i)
                if (r.items[i] >= v.base && r.items[i] < end)
                    return false;
        }
    }
    for (unsigned i = 0; i < now.registryCount; ++i)
    {
        std::uint32_t name = 0;
        unsigned char bytes[15];
        if (!Word(now.registry[i] + 4u, name) || !name || !Read(0, name, bytes, sizeof(bytes)))
            return false;
        if (!std::memcmp(bytes, "iw5_custom_maps", 15u))
            return false;
    }
    return PickerCoreReady();
}

// A reused slot: its page prepared afresh, a new picker and publisher, and every per-slot view cleared.
bool PickerRecycleSlot(unsigned slot)
{
    if (slot >= PickerSlotCount || !PickerPageBridge || !PickerPageBridge->Recycle(slot))
        return false;
    PickerPublishers[slot] = new (PickerPublisherStorage[slot]) patchruntime::CategoryPublisher(PickerPublishOps);
    PickerObjects[slot] = new (PickerObjectStorage[slot]) native_picker::Picker(PickerEntry, PickerOps);
    std::memset(&PickerViews[slot], 0, sizeof(PickerViews[slot]));
    std::memset(&PickerBaselines[slot], 0, sizeof(PickerBaselines[slot]));
    std::memset(&PickerStocks[slot], 0, sizeof(PickerStocks[slot]));
    std::memset(&PickerOpens[slot], 0, sizeof(PickerOpens[slot]));
    std::memset(&PickerPageSources[slot], 0, sizeof(PickerPageSources[slot]));
    std::memset(&PickerNativeViews[slot], 0, sizeof(PickerNativeViews[slot]));
    std::memset(&PickerNativeOps[slot], 0, sizeof(PickerNativeOps[slot]));
    ++PickerRecycles;
    return true;
}
void PickerChooseSlot(unsigned slot)
{
    if (slot < PickerSlotCount)
    {
        PickerPageSources[slot].valuesReady = false;
        PickerPageSources[slot].dvarCount = 0u;
        PickerPageSources[slot].preview = 0u;
    } // 1439
    PickerCurrentSlot = slot;
    PickerObject = PickerObjects[slot];
    PickerPublisher = PickerPublishers[slot];
    PickerInstalled = false;
    PickerGraph = native_picker::CategoryPageView();
}
// The published page is no longer in the UI context's menu registry: a frontend menu reload rebuilt the registry
// without it. Two words a maintenance turn.
bool PickerPageUnregistered()
{
    if (!PickerInstalled || PickerCurrentSlot >= PickerSlotCount || !PickerLifetime || PickerLifetime->poisoned() ||
        PickerLifetime->activeSlot() != PickerCurrentSlot || !PickerPublisher || !PickerPublisher->Installed() ||
        PickerPublisher->Poisoned())
        return false;
    const native_picker::UiDualSnapshot &b = PickerBaselines[PickerCurrentSlot];
    const std::uint32_t page = PickerViews[PickerCurrentSlot].menu;
    std::uint32_t count = 0u, at = 0u;
    if (b.context != 0x836E5AF8u || !b.registryCount || b.registryCount >= 639u || !page ||
        !Word(b.context + 0xA34u, count))
        return false;
    return count < b.registryCount + 1u || !Word(b.context + 0x34u + b.registryCount * 4u, at) || at != page;
}
// The registry lost the page but the map lists still carry it: put the page back at its index (the publisher checks
// that everything else is exactly as published). Bounded log: 16 lines.
unsigned PickerReregisterLines = 0u;
bool PickerReregister(unsigned slot)
{
    if (slot >= PickerSlotCount || slot != PickerCurrentSlot || !PickerPageUnregistered())
        return false;
    std::uint32_t count = 0u;
    Word(PickerBaselines[slot].context + 0xA34u, count);
    PickerReopenRepair();
    const native_picker::UiReadState r = PickerPublishers[slot]->Reregister();
    const bool ok = r == native_picker::UiReady && PickerPublishers[slot]->Matches() == native_picker::UiReady;
    if (PickerReregisterLines < 16u)
    {
        ++PickerReregisterLines;
        DbgPrint("[codxe][IW5][CustomMaps] paint-registry renewed=%u state=%u count=%u index=%u page=%08X\n",
                 ok ? 1u : 0u, static_cast<unsigned>(r), count, PickerBaselines[slot].registryCount,
                 PickerViews[slot].menu);
    }
    return ok;
}
void PickerFrameBody();
void PickerFrame()
{
    ++PickerDiagEpoch;
    PickerDiagBaseCached = false;
    LoaderDiagEnter(1);
    PickerFrameBody();
    LoaderDiagLeave(0, 1, 2);
}
void PickerFrameBody()
{
    // Bounded maintenance is not a readiness lease. Actual actions/start and
    // every shared store retain complete fresh qualified native checks.
    if (!ServerOwner(0))
    {
        PickerTrace(0u, "picker-frame", 1u, 0u, 0u);
        return;
    }
    const DWORD tick = GetTickCount();
    if (PickerMaintenanceBegun && static_cast<DWORD>(tick - PickerMaintenanceTick) < 250u)
        return;
    PickerMaintenanceBegun = true;
    PickerMaintenanceTick = tick;
    if (!InitializePicker())
    {
        PickerTrace(0u, "picker-frame", 2u, reinterpret_cast<std::uint32_t>(PickerPageStorage), PickerPageStorageBytes);
        return;
    }
    std::uint32_t owner = 0, connection = ~0u;
    const bool physical = ServerIdentity() && PickerFourthBinding() && Word(0x831020E0u, owner) &&
                          owner == GetCurrentThreadId() && Word(0x8271366Cu, connection);
    const native_picker::UiLifetimeIdentity id = {0x415608CBu, Hooks.moduleBegin, owner};
    if (!PickerLifetime->ObserveConnection(physical, id, connection))
    {
        PickerConnectionObserved = false;
        PickerTrace(0u, "picker-frame", 3u, physical ? 1u : 0u, connection);
        return;
    }
    if (PickerConnectionObserved && PickerLastConnection && !connection)
        PickerWorkRequired = PickerWorkAfterGame = true;
    PickerConnectionObserved = true;
    PickerLastConnection = connection;
    if (connection)
    {
        PickerTrace(0u, "picker-frame", 4u, connection, 0u);
        return;
    }
    if (!PickerWorkRequired && PickerPageUnregistered())
        PickerWorkRequired = true;
    if (!PickerWorkRequired)
    {
        PickerWorkAfterGame = false;
        PickerTrace(0u, "picker-frame", 5u, PickerInstalled ? 1u : 0u, 0u);
        return;
    }
    // Back from a game the frontend opens with the after-match summary (menu_xboxlive_privatelobby's onOpen opens
    // popup_summary, which opens page_scoreboard). Renewing the page writes the UI context's menu registry, menu count
    // and the map lists' event sets; done under that popup, its Continue (A) needed two presses and a second dim
    // layer showed (seen on the console). The renewal waits until the frontend is at rest (PickerFrontendAtRest): the
    // player closes the summary on the lobby, a fullscreen menu, and the page is renewed on the next maintenance
    // turn, before the lobby's settings can lead to a map list. The first frontend of a launch is not held by this.
    if (PickerWorkAfterGame && !PickerFrontendAtRest())
    {
        PickerTrace(0u, "picker-frame", 15u, 0u, 0u);
        return;
    }
    if (!PickerCoreReady())
    {
        PickerTrace(0u, "picker-frame", 6u, PickerCategoryBaseReady() ? 1u : 0u, PickerLivePair() ? 1u : 0u);
        return;
    }
    unsigned slot = PickerLifetime->reservedSlot();
    if (slot >= PickerSlotCount)
    {
        native_picker::UiDualSnapshot now = {};
        if (!PickerSnapshot(now))
        {
            PickerTrace(0u, "picker-frame", 7u, 0u, 0u);
            return;
        }
        const bool stock = now.routes[0].itemCount == native_picker::UiStockCount(0u) &&
                           now.routes[1].itemCount == native_picker::UiStockCount(1u);
        bool managed = stock && PickerInstalled && PickerPublisher && PickerPublisher->Installed();
        const unsigned active = PickerLifetime->activeSlot();
        bool matches = false;
        if (managed && active < PickerSlotCount)
        {
            if (active != PickerCurrentSlot || !PickerInstalled)
            {
                PickerTrace(0u, "picker-frame", 8u, active, PickerCurrentSlot);
                return;
            }
            LoaderDiagEnter(4);
            const native_picker::UiReadState m = PickerPublishers[active]->Matches();
            LoaderDiagLeave(9, 10, 11);
            if (m == native_picker::UiReady)
                matches = true;
            else if (m == native_picker::UiRefused && PickerReregister(active))
                matches = true; // frontend menu reload: same menus, page put back in the registry
            else if (m == native_picker::UiRefused && PickerOldOwnedAbsent(now))
                managed = false; // engine rebuilt the menus
            else
            {
                PickerTrace(0u, "picker-frame", 9u, static_cast<unsigned>(m), 0u);
                return;
            }
        }
        const bool absent = stock && PickerOldOwnedAbsent(now);
        if (stock && !managed)
        {
            native_picker::UiDualOpen open = {};
            native_picker::NativeUiDualOpen reader(PickerReadOps, PickerProfileAuthority);
            if (reader.Capture(now, open) != native_picker::UiReady)
            {
                PickerTrace(0u, "picker-frame", 10u, now.routes[0].itemCount, now.routes[1].itemCount);
                return;
            }
        }
        const native_picker::UiBothRouteLayout layout = managed ? native_picker::UiBothManaged
                                                        : stock ? native_picker::UiBothStock
                                                                : native_picker::UiMixedRoutes;
        const native_picker::UiLifetimeView view = {true, matches, absent, layout};
        {
            static unsigned lines = 0u;
            if (lines < 32u)
            {
                ++lines;
                DiagPrint("[codxe][IW5][CustomMaps] page-lifetime layout=%u matches=%u absent=%u used=%u active=%u "
                         "reuses=%u\n",
                         static_cast<unsigned>(layout), matches ? 1u : 0u, absent ? 1u : 0u,
                         PickerLifetime->usedSlots(), PickerLifetime->activeSlot(), PickerLifetime->reuses());
            }
        }
        const native_picker::UiLifetimeAction action = PickerLifetime->Decide(view);
        if (action == native_picker::LifetimeKeep)
        {
            PickerWorkRequired = false;
            PickerTrace(0u, "picker-frame", 11u, 0u, 0u);
            return;
        }
        if (action != native_picker::LifetimeReserve)
        {
            PickerTrace(0u, "picker-frame", 12u, static_cast<unsigned>(action), static_cast<unsigned>(layout));
            return;
        }
        slot = PickerLifetime->reservedSlot();
        if (slot >= PickerSlotCount)
        {
            PickerTrace(0u, "picker-frame", 13u, slot, 0u);
            return;
        }
        if (PickerLifetime->reservedRecycled())
        {
            const bool recycled = PickerRecycleSlot(slot);
            DiagPrint("[codxe][IW5][CustomMaps] page-republish slot=%u reuse=%u recycled=%u\n", slot,
                     PickerLifetime->reuses(), recycled ? 1u : 0u);
            if (!recycled)
            {
                PickerLifetime->Commit(slot, false);
                PickerWorkRequired = false;
                return;
            }
        }
        PickerChooseSlot(slot);
    }
    // Frontend publication never fabricates a party/session. Explicit selection
    // and Start still read and validate the actual supported session afresh.
    // The catalog (the usermaps scan) must exist before the page is published with its count.
    if (!PickerCatalogReadyForInstall())
    {
        PickerTrace(0u, "picker-frame", 14u, 0u, 0u);
        return;
    }
    LoaderDiagEnter(2);
    const native_picker::Result result = PickerObject->InstallFrontend(1u);
    LoaderDiagLeave(3, 4, 5);
    // Result: 0 ready, 2 invalid catalog, 3 thumbnail, 4 loadscreen, 5 bold font, 6 menu binding, 9 busy, 10
    // publication failed, 11 attempt consumed.
    PickerTrace(1u, "install-frontend", static_cast<unsigned>(result), LoaderSelectGate, slot);
    if (result == native_picker::Ready)
    {
        PickerLifetime->Commit(slot, true);
        PickerWorkRequired = false;
    }
    else if (result != native_picker::NativeBusy)
    {
        PickerLifetime->Commit(slot, false);
        PickerWorkRequired = false;
    }
}
bool PickerStartIdentity(void *)
{
    return ServerIdentity() && PickerFourthBinding();
}
bool PickerCaptureMapOnly(native_picker::StartString &out)
{
    out = native_picker::StartString();
    if (!ServerIdentity() || !PickerFourthBinding())
        return false;
    std::uint32_t object = 0, afterObject = 0;
    if (!Word(0x836E5A18u, object) || !object)
        return false;
    unsigned char before[12], after[12];
    if (!Read(0, object, before, sizeof(before)) || before[6] != 7u || !EqualString(Be32(before), "ui_mapname", 11u))
        return false;
    native_picker::StartString value = {};
    value.object = object;
    value.name = Be32(before);
    value.value = Be32(before + 8u);
    if (!value.value || value.value > 0xFFFFFFC0u)
        return false;
    std::size_t n = 0;
    for (; n < sizeof(value.text); ++n)
    {
        unsigned char c = 0;
        if (!Read(0, value.value + static_cast<std::uint32_t>(n), &c, 1u))
            return false;
        value.text[n] = static_cast<char>(c);
        if (!c)
            break;
    }
    if (n == sizeof(value.text))
        return false;
    unsigned char bytes[64];
    if (!Read(0, value.value, bytes, n + 1u) || std::memcmp(bytes, value.text, n + 1u) ||
        !Read(0, object, after, sizeof(after)) || std::memcmp(before, after, sizeof(before)) ||
        !Word(0x836E5A18u, afterObject) || afterObject != object || !EqualString(value.name, "ui_mapname", 11u) ||
        !ServerIdentity() || !PickerFourthBinding())
        return false;
    out = value;
    return true;
}
bool PickerReadStart(void *, bool full, native_picker::StartSnapshot &out)
{
    out = native_picker::StartSnapshot();
    native_picker::StartSnapshot candidate = {};
    if (!PickerCaptureMapOnly(candidate.map))
        return false;
    if (full)
    {
        if (!PickerString("ui_gametype", 0x836E5ACCu, 15u, candidate.uiGametype) ||
            !PickerString("g_gametype", 0u, 15u, candidate.serverGametype))
            return false;
        candidate.session = PickerSession();
        if (candidate.session == native_picker::UnsupportedSession)
            return false;
    }
    out = candidate;
    return full ? PickerCoreReady() : ServerIdentity() && PickerFourthBinding();
}
bool PickerStartOwner(void *, int client)
{
    return client == 0 && PickerQualified(0);
}
void PickerClearDlcSearchTimer(const char *);
unsigned PickerScannedPartyStart(const char *map);
unsigned PickerStartDecision(const char *map);
// Set when the custom start loads a map; cleared when that game ends. Stock and DLC maps never set it, so the
// game's own DLC search deadline is left alone for them.
bool PickerCustomGameStarted = false;
// Every start reaches this load: Private Match through the party start (which has already decided a catalog map,
// LoaderPartyStart), System Link and Split Screen through the menu's StartServer (the start hook, LoaderStart),
// which had no decision of its own. The catalog decision is therefore made here for every session: a
// catalog map outside the map table starts only in a mode its map.arena lists and with its _load zone (otherwise
// refused with the same message as in Private Match, nothing loads), and only such a map marks the game as a
// custom game. Stock and DLC maps, also catalog maps that replace one, load as before, except in Global
// Thermonuclear War on a map known to have no nuke site, which is refused the same way (PickerStartDecision).
void PickerLoad(void *, int client, const char *map, int a, int b)
{
    if (PickerStartDecision(map) == 2u)
        return; // refused before anything loads; the reason is on screen
    typedef void (*Load)(int, const char *, int, int);
    reinterpret_cast<Load>(0x822C4EF0u)(client, map, a, b);
}
void PickerStartBody(int client)
{
    ++LoaderStartHookDiag[1];
    if (!ServerIdentity())
    {
        LoaderStartHookDiag[2] = 1u;
        return;
    }
    if (!PickerFourthBinding())
    {
        LoaderStartHookDiag[3] = 1u;
        return;
    }
    if (!InitializePicker())
    {
        LoaderStartHookDiag[4] = 1u;
        return;
    }
    ++LoaderStartHookDiag[5];
    const native_picker::StartOps ops = {0, PickerStartIdentity, PickerReadStart, PickerStartOwner, PickerLoad};
    PickerStartGuard->Run(client, *PickerObject, PickerEntry, ops);
}

// 1307 bisect marker: comment-only change, no code difference.
