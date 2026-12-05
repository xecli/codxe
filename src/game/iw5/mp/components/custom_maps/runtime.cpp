#if defined(IW5_PATCHED_SINGLE_START)
#if !defined(_XBOX) || !defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
#error IW5_PATCHED_SINGLE_START requires the Xenon normal-file runtime proper profile
#endif
#endif
#include "loader/profile.h"
#include "server/settings_dvar.h"
#if defined(_XBOX)
#include "pch.h"
#include "../../release_version.h"
#include "../devtools.h"
#include <new>
#include <ppcintrinsics.h>
#include "loader/module_binding.h"
#include "hooks/originals.h"
extern "C" void LoaderFrame(int);
#if defined(IW5_NATIVE_PICKER)
extern "C" void LoaderStart(int);
extern "C" void LoaderPartyStart();
extern "C" const char *LoaderCategoryMapName(int);
extern "C" const char *LoaderCategoryMapText(unsigned, std::uint32_t, int, int, std::uint32_t);
extern "C" const char *LoaderCategoryMapInfo(const char *, const char *);
extern "C" int LoaderMapCount();
extern "C" int LoaderMapRow(int);
extern "C" int LoaderMapRowByName(const char *);
extern "C" int LoaderLobbyMapMaterial(int);
extern "C" const char *LoaderMapImageByName(const char *);
#endif
#include "loader/map_policy.h"
#include "server/reload_policy.h"
#include "loader/db_reader_lock.h"
#include "loader/unload_code.h"
#include "loader/loader_gate_xenon.h"
#include "loader/binding_check.h"
#include "loader/file_adapter.h"
#include "loader/db_ready.h"
#include "../overrides.h"
#include "../asset_pools.h"
#include "../weapon_packs.h"
#include "common/log.h"
#include "../camo_set.h"
#include "../overrides_format.h"
#include "server/command_args.h"
#include "menu/menu_colours.h"
#include "menu/ticker_feed.h"
#include "server/startup.h"
#include "menu/frontend_state.h"
#include "catalog/custom_row.h"
#include "catalog/folder_scan.h"
#include "loader/verifier_mode.h"
#include "server/environment_diagnostic.h"
#include "server/signin_wait.h"
#include "loader/zone_pair_manifest.h"
#include "loader/startup_manifest.h"
#include "menu/ui_adapter.h"
#include "loader/custom_zone.h"
#if defined(IW5_NATIVE_PICKER)
#include "catalog/map_picker.h"
#include "catalog/catalog.h"
#include "hooks/catalog_abi.h"
extern "C" int LoaderCatalogCount(unsigned, float);
extern "C" void LoaderCatalogSelection(unsigned, float, int);
extern "C" const char *LoaderCatalogText(unsigned, CatalogNativeWord, float, int, int, CatalogNativeWord,
                                         CatalogNativeWord, CatalogNativeWord, CatalogNativeWord, CatalogNativeWord,
                                         float);
#include "hooks/generic_originals.h"
#include "menu/page/page_arena.h"
#include "menu/page/page_image.h"
#include "menu/map_list_read.h"
#include "menu/provider_batch.h"
#include "catalog/start_command.h"
// The replaced ten-store publisher is deliberately excluded; patched-profile publication uses four stores.
#include "menu/category_page/arena.h"
#include "menu/category/category.h"
#include "menu/category/category_paint.inc.h"
#include "menu/category/category_publisher.h"
#include "menu/category/category_originals.h"
#include "menu/category/category_windows.h"
#include "menu/category/category_table.h"
#include "menu/category/category_cursor.h"
#include "menu/category/category_runner.h"
#include "menu/category/stock_closure/original_closure.h"
#include "menu/category/patched_closure/original_closure.h"
#include "artwork/frontend_load.h"
#include "artwork/artwork_binding.h"
#include "artwork/frontend_load_code.h"
#include "menu/page_lifecycle.h"
#include "menu/route_return.h"
#include "loader/frontend_db_ready.h"
#endif
#include "../usermaps.h"
#include "hooks/resident_state.h"
namespace iw5_normal_file
{
namespace
{
namespace tu24 = iw5::mp::tu24;
std::uint32_t PickerZoneListKey(); // a number that changes when a zone is loaded or freed
bool StaticActive = false, StaticBound = false;
iw5_native_guard::InstalledHooks Hooks = {};

bool Armed = false;
Startup StartupState;
const VerifierModeSetting VerifierMode;
DbReadyResult StartupDb = {};
unsigned StartupBusyPrinted = 0u;
bool StartupTerminalPrinted = false;
FrontendState StartupFrontend = {};
bool StartupDbValid = false;
// activation-wait lines: one per change of what activation waits for, and one every 5 s while it waits; at most 240.
struct StartupWaitKey
{
    unsigned state, reason, detail, frontend, db, field;
    std::uint32_t top;
};
StartupWaitKey StartupWaitLast = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, 0u};
DWORD StartupWaitTick = 0, StartupWaitFirst = 0;
unsigned StartupWaitLines = 0u;
bool StartupReadyPrinted = false;
bool ProbeReadyBusyPrinted = false;
volatile LONG ProbeClaim = 0, CommandCalls = 0, ActivationClaim = 0;
const char CommandName[] = "iw5_native_file_probe";
tu24::cmd_function_s CommandNode = {};
const std::uint32_t Entries[2] = {0x821AC230u, 0x821AD040u};
const unsigned char HeaderOriginal[16] = {0x7D, 0x88, 0x02, 0xA6, 0x48, 0x3A, 0xC0, 0x89,
                                          0x94, 0x21, 0xFE, 0xF0, 0x7C, 0x96, 0x23, 0x78};
const unsigned char AuthOriginal[16] = {0x7D, 0x88, 0x02, 0xA6, 0x91, 0x81, 0xFF, 0xF8,
                                        0x94, 0x21, 0xFF, 0xA0, 0x3D, 0x60, 0x82, 0x89};
const unsigned char *Originals[2] = {HeaderOriginal, AuthOriginal};
__declspec(noinline) bool Read(void *, std::uint32_t a, unsigned char *out, std::size_t n)
{
    if (!out || !n || n > 0xFFFFFFFFu || a > 0xFFFFFFFFu - static_cast<std::uint32_t>(n - 1u))
        return false;
    const std::uint32_t lastPage = static_cast<std::uint32_t>(a + static_cast<std::uint32_t>(n - 1u)) & 0xFFFFF000u;
    for (std::uint32_t page = a & 0xFFFFF000u;; page += 0x1000u)
    {
        if (!MmIsAddressValid(reinterpret_cast<void *>(page)))
            return false;
        if (page >= lastPage || page >= 0xFFFFF000u)
            break;
    }
    const volatile unsigned char *p = reinterpret_cast<const volatile unsigned char *>(a);
    for (std::size_t i = 0; i < n; ++i)
        out[i] = p[i];
    return true;
}
bool MapRead(void *u, std::uint32_t a, void *out, std::size_t n)
{
    return Read(u, a, static_cast<unsigned char *>(out), n);
}
bool Exact(std::uint32_t a, const void *expected, std::size_t n)
{
    unsigned char b[64];
    return n <= sizeof(b) && Read(0, a, b, n) && std::memcmp(b, expected, n) == 0;
}
bool Word(std::uint32_t a, std::uint32_t &v)
{
    unsigned char b[4];
    if (!Read(0, a, b, 4u))
        return false;
    v = Be32(b);
    return true;
}
bool Inside(std::uint32_t a, std::size_t n)
{
    return Hooks.moduleBegin && Hooks.moduleBytes && a >= Hooks.moduleBegin && n <= Hooks.moduleBytes &&
           a - Hooks.moduleBegin <= Hooks.moduleBytes - n;
}
bool Identity(void *, std::uint32_t &title, std::uint32_t &stamp)
{
    title = XamGetCurrentTitleId();
    stamp = 0;
    const std::uint32_t m = reinterpret_cast<std::uint32_t>(GetModuleHandleA(0));
    return m && m <= 0xFFFFFFAFu && Word(m + 0x50u, stamp);
}
bool Inactive()
{
    return tu24::NormalFileSubstitutionsInactive();
}
bool OwnedJump(std::uint32_t entry, std::uint32_t target)
{
    const std::uint32_t jump[4] = {0x3D600000u | (target >> 16), 0x616B0000u | (target & 0xffffu), 0x7D6903A6u,
                                   0x4E800420u};
    return Exact(entry, jump, sizeof(jump));
}
#if defined(IW5_NATIVE_PICKER)
#include "catalog/picker_code.h"
bool PickerWindowsMatch(const PickerCodeWindow *windows, std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i)
        for (std::size_t offset = 0; offset < windows[i].count;)
        {
            const std::size_t n = windows[i].count - offset < 64u ? windows[i].count - offset : 64u;
            if (!Exact(windows[i].address + static_cast<std::uint32_t>(offset), windows[i].bytes + offset, n))
                return false;
            offset += n;
        }
    return true;
}
bool PickerFourthBinding()
{
    return StaticBound && Inside(reinterpret_cast<std::uint32_t>(&LoaderStart), 4u) &&
           OwnedJump(0x822EE0C8u, reinterpret_cast<std::uint32_t>(&LoaderStart)) &&
           Inside(reinterpret_cast<std::uint32_t>(&LoaderPartyStart), 4u) &&
           OwnedJump(0x82172EC0u, reinterpret_cast<std::uint32_t>(&LoaderPartyStart)) &&
           PickerWindowsMatch(PickerCodeWindows, sizeof(PickerCodeWindows) / sizeof(PickerCodeWindows[0])) &&
           PickerWindowsMatch(PickerSelectionWindows,
                              sizeof(PickerSelectionWindows) / sizeof(PickerSelectionWindows[0]));
}
#endif
// Loader entry of this image; set once by InitializeStandaloneProfile.
std::uint32_t ResidentNode = 0;
AdmissionResult InstalledProfileAdmission()
{
    if (!StaticBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!Inactive())
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, 8u);
#if defined(IW5_NATIVE_PICKER)
    if (!PickerFourthBinding())
        return AdmissionResult(AdmissionRefused, AdmissionBinding, 4u);
#endif
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    const iw5_native_guard::Result result = iw5_native_guard::CheckInstalledCodeAndTable(c, Hooks);
    return result == iw5_native_guard::KernelBindingUnqualified
               ? AdmissionResult()
               : AdmissionResult(AdmissionRefused, AdmissionGuard, static_cast<unsigned>(result));
}
bool VerifyBoth(void *)
{
    return InstalledProfileAdmission().state == AdmissionReady;
}
#if defined(IW5_NATIVE_PICKER)
void PickerSelectCommand();
bool RegisterPickerCommand();
#endif
void ExecuteProbe();
// Native entry fingerprints and primary pins are sealed alongside this source.
const unsigned char FindWindow[16] = {0x7D, 0x88, 0x02, 0xA6, 0x48, 0x36, 0x96, 0xBD,
                                      0x94, 0x21, 0xFF, 0x30, 0x3D, 0x60, 0x82, 0xCB};
const unsigned char LoadWindow[16] = {0x7D, 0x88, 0x02, 0xA6, 0x48, 0x36, 0x52, 0x05,
                                      0x94, 0x21, 0xFF, 0x30, 0x39, 0x65, 0xFF, 0xFD};
const unsigned char ZoneWindow[16] = {0x7D, 0x88, 0x02, 0xA6, 0x48, 0x36, 0x4B, 0x71,
                                      0x94, 0x21, 0xFF, 0x80, 0x7C, 0x7C, 0x1B, 0x78};
const unsigned char TopWindow[16] = {0x3D, 0x60, 0x83, 0x6E, 0x1D, 0x43, 0x22, 0xA4,
                                     0x39, 0x6B, 0x5A, 0xF8, 0x7D, 0x6A, 0x5A, 0x14};
const unsigned char CmdFindWindow[16] = {0x3D, 0x60, 0x83, 0x00, 0x81, 0x0B, 0x1F, 0xD8,
                                         0x2B, 0x08, 0x00, 0x00, 0x41, 0x9A, 0x00, 0x44};
const unsigned char RegistrarWindow[16] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                           0x94, 0x21, 0xff, 0xa0, 0x7c, 0x66, 0x1b, 0x78};
bool RegisterCommand(void *)
{
    if (!Exact(0x82288AC0u, RegistrarWindow, 16u) || !Exact(0x82288A60u, CmdFindWindow, 16u))
        return false;
    tu24::Cmd_FindCommand_TU24_t find = reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u);
    if (find(CommandName))
        return false;
    reinterpret_cast<tu24::Cmd_AddCommandInternal_TU24_t>(0x82288AC0u)(CommandName, &ExecuteProbe, &CommandNode);
    return Exact(0x82288A60u, CmdFindWindow, 16u) && find(CommandName) == &CommandNode &&
           CommandNode.name == CommandName && CommandNode.function == &ExecuteProbe;
}
bool EqualString(std::uint32_t a, const char *expected, std::size_t n)
{
    if (n > 128u)
        return false;
    unsigned char b[128];
    return Read(0, a, b, n) && std::memcmp(b, expected, n) == 0;
}
bool FrontendTopCode(void *)
{
    return Exact(0x822F06D0u, TopWindow, 16u);
}
// Activation, the frontend package and the environment check wait for this instead of "top menu is main".
FrontendState Frontend()
{
    const FrontendReadOps ops = {0, Read, FrontendTopCode};
    return ObserveFrontend(ops);
}
bool PollDbCompletion(void *, std::uint32_t &completed)
{
    typedef int (*CompletedFn)();
    completed = static_cast<std::uint32_t>(reinterpret_cast<CompletedFn>(0x822AEE10u)());
    return true;
}
struct MapCommandContext
{
    DWORD ownerThread;
};
// Fixed-profile client-frame candidate82175EB8, called with localClient0..3
// by native822A24E8. Native active/state exits occur after this entry; runtime
// continuation remains unqualified until the controlled engine-start attempt.
const unsigned char ServerCode0[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x3e, 0x24, 0x19,
                                     0x94, 0x21, 0xff, 0x80, 0x3d, 0x60, 0x82, 0x71};
const unsigned char ServerCode1[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x22, 0xa1, 0xd9,
                                     0x94, 0x21, 0xff, 0x90, 0x3d, 0x60, 0x83, 0x7c};
const unsigned char ServerCode2[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x26, 0x30, 0x99,
                                     0x94, 0x21, 0xf1, 0x70, 0x7c, 0x9d, 0x23, 0x78};
const unsigned char ServerCode3[] = {0x3d, 0x60, 0x83, 0x6e, 0x81, 0x6b, 0x5a, 0x18,
                                     0x80, 0x6b, 0x00, 0x08, 0x4e, 0x80, 0x00, 0x20};
const unsigned char ServerCode4[] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                     0xfb, 0xc1, 0xff, 0xe8, 0xfb, 0xe1, 0xff, 0xf0};
const unsigned char ServerCode5[] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                     0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21, 0xff, 0xa0};
const unsigned char ServerCode6[] = {0x3d, 0x60, 0x82, 0x5a, 0x81, 0x6b, 0x35, 0xf0,
                                     0x2f, 0x0b, 0x00, 0x00, 0x41, 0x9a, 0x00, 0x54};
const unsigned char ServerCode7[] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                     0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21, 0xff, 0xa0};
const unsigned char ServerCode8[] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                     0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21, 0xff, 0xa0};
const unsigned char ServerCode9[] = {0x3d, 0x60, 0x83, 0x97, 0x1d, 0x43, 0x00, 0x68,
                                     0x39, 0x2b, 0x91, 0xa8, 0x7c, 0x6a, 0x48, 0x2e};
const unsigned char ServerCode10[] = {0x3d, 0x60, 0x82, 0x71, 0x1d, 0x43, 0x01, 0xe4,
                                      0x39, 0x2b, 0x36, 0x10, 0x7c, 0x6a, 0x48, 0xae};
const unsigned char ServerCode11[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x3e, 0x3a, 0x59,
                                      0x94, 0x21, 0xff, 0x90, 0x7c, 0x7d, 0x1b, 0x78};
const unsigned char ServerCode12[] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8,
                                      0xfb, 0xc1, 0xff, 0xe8, 0xfb, 0xe1, 0xff, 0xf0};

void ServerFrameHook(int localClient);
const std::uint32_t ServerCodeAddresses[] = {0x82175eb8u, 0x8232e100u, 0x822f5238u, 0x8218ebd0u, 0x82288080u,
                                             0x822ee0c8u, 0x821a6c58u, 0x8228ea90u, 0x82294398u, 0x82359460u,
                                             0x821a6de8u, 0x82174880u, 0x82287f68u};
const unsigned char *ServerCodeBytes[] = {ServerCode0,  ServerCode1,  ServerCode2, ServerCode3, ServerCode4,
                                          ServerCode5,  ServerCode6,  ServerCode7, ServerCode8, ServerCode9,
                                          ServerCode10, ServerCode11, ServerCode12};
bool FrameReady = false;
volatile LONG FrameBusy = 0;
DWORD ServerOwnerThread = 0;
unsigned ServerFrameOrdinal = 0;
NormalEngineStartPolicy ServerRun(true), ServerRunSecond;
NormalReloadPolicy ServerReload;
unsigned ServerCurrentLoad = 1u;
struct ServerLoadContext
{
    unsigned generation;
};
ServerLoadContext ServerSecondContext = {2u};
EngineCheck ServerReloadIdleEnvironment();
MapCommandContext ServerContext = {0};
const char ServerStartToken[] = "StartServer";
const char *ServerStartCursor = ServerStartToken;
// Fixed supported pristine profile: controller0/native getter result1 only. No pointer
// arithmetic on arbitrary controller/slot results and no claim for other slots.
bool ServerStatsRequested = false, ServerClientRequested = false, ServerStartIssued = false;
// Diagnostic-only, at most one line per fixed stage for this one-use profile.
// Tick is the existing policy sample, never an extra native clock call.
volatile LONG ServerDiagnosticSeen[40] = {};
DWORD ServerDiagnosticTick = 0;
void ServerProgressDiagnostic(unsigned stage, std::uint32_t a = 0u, std::uint32_t b = 0u, std::uint32_t c = 0u)
{
    if (!ServerStartIssued || stage >= 40u || InterlockedCompareExchange(&ServerDiagnosticSeen[stage], 1, 0) != 0)
        return;
    DiagPrint("[codxe][normal-server] progress-diagnostic stage=%u frame=%u tick=%u a=%08X b=%08X c=%08X\n", stage,
             ServerFrameOrdinal, static_cast<unsigned>(ServerDiagnosticTick), a, b, c);
}
bool ServerOwner(void *)
{
    return ServerOwnerThread && GetCurrentThreadId() == ServerOwnerThread;
}
bool ServerFrameOwned()
{
    return FrameReady && StaticBound && Inside(reinterpret_cast<std::uint32_t>(&LoaderFrame), 4u) &&
           Inside(reinterpret_cast<std::uint32_t>(&FrameOriginal), sizeof(FrameOriginalWords)) &&
           OwnedJump(0x82175EB8u, reinterpret_cast<std::uint32_t>(&LoaderFrame)) &&
           Exact(reinterpret_cast<std::uint32_t>(&FrameOriginal), FrameOriginalWords, sizeof(FrameOriginalWords));
}
bool ServerIdentity()
{
    if (!StaticActive || !ServerFrameOwned() || !VerifyBoth(0) || !AttestNativeSnapshot(NativeInspect) ||
        !Exact(0x822F06D0u, TopWindow, 16u) || !Exact(0x821F3760u, ZoneWindow, 16u))
        return false;
    const MapValidationOps reader = {0, MapRead};
    if (ValidateMapLookupCode(reader).code)
        return false;
    for (unsigned i = 1; i < sizeof(ServerCodeAddresses) / sizeof(ServerCodeAddresses[0]); ++i)
    {
#if defined(IW5_NATIVE_PICKER)
        if (i == 5u)
        {
            if (!PickerFourthBinding())
                return false;
            continue;
        }
#endif
        if (!Exact(ServerCodeAddresses[i], ServerCodeBytes[i], 16u))
            return false;
    }
    if (!Exact(0x82288A60u, CmdFindWindow, 16u) ||
        reinterpret_cast<tu24::Cmd_FindCommand_TU24_t>(0x82288A60u)(CommandName) != &CommandNode)
        return false;
    return CommandNode.name == CommandName && CommandNode.function == &ExecuteProbe && ServerOwner(0);
}
// Diagnostic snapshots only: no readiness lease or acceptance authority.
struct ServerIdleObservation
{
    unsigned reason, code;
    std::uint32_t address, actual, aux;
};
ServerIdleObservation ServerLastIdle = {};
std::uint32_t ServerQueueUsed = 0, ServerQueueCallbacks = 0;
volatile LONG ServerGraphGuardSeen[4] = {};
unsigned ServerGraphAttemptCounts[2] = {};
struct ServerQueueSnapshot
{
    unsigned valid;
    std::uint32_t base, capacity, used, callbacks;
};
EngineCheck ServerQueues(ServerQueueSnapshot *diagnostic = 0)
{
    if (diagnostic)
    {
        const ServerQueueSnapshot empty = {};
        *diagnostic = empty;
    }
    unsigned char d[12];
    std::uint32_t q = 0;
    ServerQueueUsed = 0;
    ServerQueueCallbacks = 0;
    // Same short-circuit read order and admission checks; retain only values
    // from those existing reads, never re-read a failed queue for acceptance.
    if (!Read(0, 0x83045298u, d, 12u))
        return EngineInvalid;
    if (diagnostic)
    {
        diagnostic->valid = 1u;
        diagnostic->base = Be32(d);
        diagnostic->capacity = Be32(d + 4u);
        diagnostic->used = Be32(d + 8u);
    }
    if (!Word(0x83047AF0u, q))
        return EngineInvalid;
    if (diagnostic)
    {
        diagnostic->valid |= 2u;
        diagnostic->callbacks = q;
    }
    if (!Be32(d) || Be32(d + 4) != 0x10000u)
        return EngineInvalid;
    ServerQueueUsed = Be32(d + 8u);
    ServerQueueCallbacks = q;
    if (Be32(d + 8u) || q)
    {
        ServerProgressDiagnostic(20u, Be32(d + 8u), q);
        return EngineBusy;
    }
    return EngineReady;
}
EngineCheck ServerDbState(bool strict, DbReadyResult *diagnostic = 0, bool *identityAccepted = 0)
{
    const DbReadyOps ops = {0, Read, PollDbCompletion};
    const DbReadyResult db = strict ? CheckNativeDbReady(ops) : CheckNativeHeaderEntryReady(ops);
    if (diagnostic)
        *diagnostic = db;
    const bool identity = ServerIdentity();
    if (identityAccepted)
        *identityAccepted = identity;
    if (!identity)
        return EngineInvalid;
    if (db.code == DbStateBusy || db.code == DbNotSignaled)
        return EngineBusy;
    return db.code == DbReady ? EngineReady : EngineInvalid;
}
void ServerStringFailureDiagnostic(const char *stage, const char *name, std::uint32_t address);
FirstEnvironmentRefusal EnvironmentFirstRefusal;
struct EnvironmentDiagnosticContext
{
    bool started;
    unsigned detail, aux;
    std::uint32_t address;
    const ServerQueueSnapshot *queue;
    const DbReadyResult *db;
};
const char *EnvironmentReasonName(EnvironmentRefusalReason reason)
{
    switch (reason)
    {
    case EnvironmentIdentity:
        return "identity";
    case EnvironmentContext:
        return "context";
    case EnvironmentNativeReadiness:
        return "native-readiness";
    case EnvironmentOwner:
        return "owner";
    case EnvironmentFrontend:
        return "frontend";
    case EnvironmentQueue:
        return "queue";
    case EnvironmentDb:
        return "db";
    default:
        return "invalid-reason";
    }
}
void WriteEnvironmentFirstRefusal(void *user, EnvironmentRefusalReason reason)
{
    const EnvironmentDiagnosticContext &d = *static_cast<const EnvironmentDiagnosticContext *>(user);
    DbgPrint("[codxe][Loader] environment-first-refusal reason=%s started=%u frame=%u detail=%u aux=%u\n",
             EnvironmentReasonName(reason), d.started ? 1u : 0u, ServerFrameOrdinal, d.detail, d.aux);
    // This bounded16-byte string read is diagnostic only and occurs AFTER the
    // original exact-main decision; no guest pointer is ever formatted as %s.
    if (reason == EnvironmentFrontend)
        ServerStringFailureDiagnostic("environment-frontend", "top", d.address);
    if (d.queue)
        DiagPrint("[codxe][Loader] environment-queue valid=%u base=%08X capacity=%08X used=%u callbacks=%u\n",
                 d.queue->valid, d.queue->base, d.queue->capacity, d.queue->used, d.queue->callbacks);
    if (d.db)
        DiagPrint("[codxe][Loader] environment-db code=%u phase=%u field=%u address=%08X actual=%08X expected=%08X\n",
                 static_cast<unsigned>(d.db->code), d.db->phase, d.db->field, d.db->address, d.db->actual,
                 d.db->expected);
}
EngineCheck RefuseEnvironment(EnvironmentRefusalReason reason, bool started, unsigned detail = 0u, unsigned aux = 0u,
                              std::uint32_t address = 0u, const ServerQueueSnapshot *queue = 0,
                              const DbReadyResult *db = 0)
{
    EnvironmentDiagnosticContext diagnostic = {started, detail, aux, address, queue, db};
    // The synchronous writer consumes stack snapshots immediately; nothing is
    // retained as a native pointer, authority, readiness lease or acceptance.
    EnvironmentFirstRefusal.emit(reason, &diagnostic, WriteEnvironmentFirstRefusal);
    return EngineInvalid;
}
bool SigninIdentity(void *)
{
    return ServerIdentity();
}
int SigninController(void *)
{
    return reinterpret_cast<int (*)(int)>(0x821A6C58u)(0);
}
int SigninState(void *, int controller)
{
    return reinterpret_cast<int (*)(int)>(0x82359460u)(controller);
}
bool SigninBusyPrinted = false;
EngineCheck ServerEnvironment(void *context, bool started)
{
    ServerProgressDiagnostic(10u, started ? 1u : 0u);
    const bool identity = ServerIdentity();
    ServerProgressDiagnostic(11u, identity ? 1u : 0u);
    if (!identity)
        return RefuseEnvironment(EnvironmentIdentity, started);
    if (!started && context)
    {
        if (context != &ServerSecondContext || ServerCurrentLoad != 2u)
            return RefuseEnvironment(EnvironmentContext, started, ServerCurrentLoad,
                                     context == &ServerSecondContext ? 1u : 0u);
        const EngineCheck reloaded = ServerReloadIdleEnvironment();
        if (reloaded == EngineInvalid)
            return RefuseEnvironment(EnvironmentContext, started, ServerCurrentLoad, 2u);
        return reloaded;
    }
    if (!started)
    {
        const AdmissionResult ready = NativeProfileReadiness();
        if (ready.state != AdmissionReady)
        {
            if (ready.state == AdmissionBusy)
            {
                if (!ProbeReadyBusyPrinted)
                {
                    ProbeReadyBusyPrinted = true;
                    DiagPrint("[codxe][Loader] prestart-readiness state=%u reason=%s detail=%u\n",
                             static_cast<unsigned>(ready.state), AdmissionReasonName(ready.reason), ready.detail);
                }
                return EngineBusy;
            }
            return RefuseEnvironment(EnvironmentNativeReadiness, started, ready.reason, ready.detail);
        }
        const SigninWaitOps signinOps = {0, ServerOwner, SigninIdentity, SigninController, SigninState};
        const SigninWaitResult signin =
            CheckPostSetupSignin(ServerRun.result(), ServerCurrentLoad, context == 0, started, signinOps);
        if (signin.code == SigninBusy)
        {
            ServerRun.RecordSignedOutWait();
            if (!SigninBusyPrinted)
            {
                SigninBusyPrinted = true;
                DiagPrint("[codxe][Loader] postsetup-signin-wait phase=2 setup=1 start=0 controller=0 value=%d\n",
                         signin.value);
            }
            return EngineBusy;
        }
        if (signin.code == SigninControllerIdentity || signin.code == SigninStateIdentity)
            return RefuseEnvironment(EnvironmentIdentity, started, static_cast<unsigned>(signin.code));
        if (signin.code == SigninWrongOwner)
            return RefuseEnvironment(EnvironmentOwner, started);
        if (signin.code != SigninNotApplicable && signin.code != SigninReady)
        {
            DbgPrint("[codxe][Loader] postsetup-controller-refused reason=%u actual=%d expected=0\n",
                     static_cast<unsigned>(signin.code), signin.value);
            return RefuseEnvironment(EnvironmentContext, started, static_cast<unsigned>(signin.code),
                                     static_cast<unsigned>(signin.value));
        }
        if (!ServerOwner(0))
            return RefuseEnvironment(EnvironmentOwner, started);
        const FrontendState frontend = Frontend();
        if (frontend.code == FrontendCodeChanged)
            return RefuseEnvironment(EnvironmentFrontend, started, frontend.code, 0u, frontend.topName);
        if (frontend.code != FrontendQuiet)
            return EngineBusy;
        ServerQueueSnapshot queueSnapshot = {};
        const EngineCheck queue = ServerQueues(&queueSnapshot);
        if (queue == EngineInvalid)
            return RefuseEnvironment(EnvironmentQueue, started, 0u, 0u, 0u, &queueSnapshot);
        if (queue != EngineReady)
            return queue;
        DbReadyResult db = {};
        bool dbIdentity = false;
        const EngineCheck database = ServerDbState(false, &db, &dbIdentity);
        if (database == EngineInvalid)
            return RefuseEnvironment(EnvironmentDb, started, dbIdentity ? 1u : 0u, 0u, 0u, 0, &db);
        return database;
    }
    return EngineReady;
}
// Bounded refusal-only diagnostics: stage/name are fixed resident literals.
// Native-derived pointers are never formatted as strings; refusal snapshots
// use only the same bounded Read callback, with explicit unreadable status.
void ServerSettingsDiagnostic(const char *stage, const char *name, std::uint32_t address = 0u, unsigned actual = 0u,
                              unsigned expected = 0u)
{
    DiagPrint("[codxe][normal-server] settings-diagnostic stage=%s name=%s address=%08X actual=%u expected=%u\n", stage,
             name, address, actual, expected);
}
void ServerStringFailureDiagnostic(const char *stage, const char *name, std::uint32_t address)
{
    unsigned char bytes[16] = {};
    const bool read = Read(0, address, bytes, sizeof(bytes));
    DiagPrint("[codxe][normal-server] settings-string stage=%s name=%s address=%08X read=%u\n", stage, name, address,
             read ? 1u : 0u);
    if (read)
        DiagPrint("[codxe][normal-server] settings-string-bytes w0=%08X w1=%08X w2=%08X w3=%08X\n", Be32(bytes),
                 Be32(bytes + 4), Be32(bytes + 8), Be32(bytes + 12));
}
std::uint32_t ServerSettingsFind(void *, const char *name)
{
    typedef void *(*FindDvar)(const char *);
    return reinterpret_cast<std::uint32_t>(reinterpret_cast<FindDvar>(0x8232E100u)(name));
}
bool ServerSettingsEqual(void *, std::uint32_t address, const char *expected, std::size_t count)
{
    return EqualString(address, expected, count);
}
void ServerSettingsDvarDiagnostic(void *, SettingsDvarFailure failure, const char *name, std::uint32_t address,
                                  unsigned actual, unsigned expected)
{
    switch (failure)
    {
    case SettingsPreMetadata:
        ServerSettingsDiagnostic("dvar-pre-metadata", name);
        break;
    case SettingsPostMetadata:
        ServerSettingsDiagnostic("dvar-post-metadata", name, address);
        break;
    case SettingsAbsent:
        ServerSettingsDiagnostic("dvar-absent", name);
        break;
    case SettingsRecordRead:
        ServerSettingsDiagnostic("dvar-record-read", name, address);
        break;
    case SettingsType:
        ServerSettingsDiagnostic("dvar-type", name, address, actual, expected);
        break;
    case SettingsName:
        ServerStringFailureDiagnostic("dvar-name", name, address);
        break;
    case SettingsStringValue:
        ServerStringFailureDiagnostic("dvar-string-value", name, address);
        break;
    }
}
// Supplemental canonical lookups are owned by this graph attempt only.
struct ReflectionNativeContext
{
    unsigned pass, attempt, lookups, providers, sequence;
    EngineCheck cause;
};
std::uint32_t ServerObservationFind(void *, const char *name)
{
    typedef void *(*FindDvar)(const char *);
    return reinterpret_cast<std::uint32_t>(reinterpret_cast<FindDvar>(0x8232E100u)(name));
}
// First unload retains its immutable result and resident hooks/storage.
// Only the separate generation741 controller may consume that result later.
// The usermap zone of the last custom start (empty until one starts): the unload observation is about this zone.
char ServerStartedZone[32] = {};
NormalUnloadPolicy ServerUnload;
struct ServerUnloadContext
{
    bool idle;
};
ServerUnloadContext ServerIdleUnloadContext = {true};
const char ServerLeaveToken[] = "Leave";
const char *ServerLeaveCursor = ServerLeaveToken;
const char ServerDisconnectText[] = "disconnect\n";
bool ServerUnloadCodeReady()
{
    const MapValidationOps o = {0, MapRead};
    return ValidateUnloadNativeCode(o);
}
// Diagnostic values never authorize a read or alter lifecycle decisions.
// Only the authenticated frame owner writes these; logging occurs after the
// complete observation has returned and any DB reader lease has been released.
// reason: 0 metadata ready, 1 identity/code, 2 transport snapshot Busy,
// 3 invalid transport, 4 transport incomplete, 5 queues, 6 strict DB.
struct UnloadDiagnostic
{
    unsigned reason;
    std::uint32_t queueUsed, queueCallbacks;
    NativeTransportObservation transport;
    PairObservation pair;
    DbReadyResult db;
};
UnloadDiagnostic ServerUnloadDiagnostic = {};
UnloadObservation ServerUnloadLastObservation = {};
UnloadObservationDetails ServerUnloadDetails = {}, ServerUnloadPrintedDetails = {};
unsigned ServerUnloadObservationCalls = 0, ServerUnloadDiagnosticLines = 0, ServerUnloadDiagnosticSuppressed = 0;
UnloadDiagnostic ServerUnloadPrintedDiagnostic = {};
UnloadObservation ServerUnloadPrintedObservation = {};
bool ServerUnloadPrinted = false;
EngineCheck ServerUnloadMetadata(void *context)
{
    UnloadDiagnostic fresh = {};
    ServerUnloadDiagnostic = fresh;
    if (!ServerIdentity() || !ServerUnloadCodeReady())
    {
        ServerUnloadDiagnostic.reason = 1u;
        return EngineInvalid;
    }
    if (!NativePairObservationSnapshot(ServerUnloadDiagnostic.transport, ServerUnloadDiagnostic.pair))
    {
        ServerUnloadDiagnostic.reason = 2u;
        return EngineBusy;
    }
    const NativeTransportObservation &transport = ServerUnloadDiagnostic.transport;
    if (context && context != &ServerIdleUnloadContext)
    {
        ServerUnloadDiagnostic.reason = 4u;
        return EngineInvalid;
    }
    const EngineCheck main = ClassifyMainTransport(transport, ServerUnloadDiagnostic.pair, 1u, context != 0);
    if (main != EngineReady)
    {
        ServerUnloadDiagnostic.reason = main == EngineBusy ? 4u : 3u;
        return main;
    }
    const EngineCheck queues = ServerQueues();
    ServerUnloadDiagnostic.queueUsed = ServerQueueUsed;
    ServerUnloadDiagnostic.queueCallbacks = ServerQueueCallbacks;
    if (queues != EngineReady)
    {
        ServerUnloadDiagnostic.reason = 5u;
        return queues;
    }
    const EngineCheck db = ServerDbState(true, &ServerUnloadDiagnostic.db);
    if (db != EngineReady)
        ServerUnloadDiagnostic.reason = 6u;
    return db;
}
std::uint32_t ServerUnloadFrontend(void *)
{
    return reinterpret_cast<std::uint32_t>(reinterpret_cast<tu24::TopStateName_TU24_t>(0x822F06D0u)(0));
}
bool ServerUnloadZoneLoaded(void *, const char *zone)
{
    return reinterpret_cast<tu24::DB_IsZoneLoaded_TU24_t>(0x821F3760u)(zone) != 0;
}
std::int32_t ServerUnloadReadersCAS(void *, std::int32_t desired, std::int32_t expected)
{
    return static_cast<std::int32_t>(InterlockedCompareExchange(
        reinterpret_cast<volatile LONG *>(0x82CAA35Cu), static_cast<LONG>(desired), static_cast<LONG>(expected)));
}
std::int32_t ServerUnloadWritersAtomic(void *)
{
    return static_cast<std::int32_t>(InterlockedCompareExchange(reinterpret_cast<volatile LONG *>(0x82CAA360u), 0, 0));
}
void ServerUnloadFullFence(void *)
{
    __sync();
}
// The database reader count did not take this module's increment or decrement as expected. The thread is not parked
// (that hangs the title on a console): the observation is refused, the unload observer stays off for the rest of the
// launch, and it is logged once.
bool ServerUnloadQuarantined = false;
void ServerUnloadReaderQuarantine()
{
    if (!ServerUnloadQuarantined)
        DbgPrint("[codxe][IW5][CustomMaps] unload observer: database reader count refused this module's lease; "
                 "observer off for this launch\n");
    ServerUnloadQuarantined = true;
}
EngineCheck ServerUnloadEntryAbsent(void *, unsigned type, const char *name, bool &absent)
{
    absent = false;
    bool selected = false;
    for (unsigned i = 0; i < 7u; ++i)
    {
        char root[48];
        if (type == UnloadRootTypes[i] && name && UnloadRootName(ServerStartedZone, i, root, sizeof(root)) &&
            !std::strcmp(name, root))
            selected = true;
    }
    if (ServerUnloadQuarantined || !selected || !ServerIdentity() || !ServerUnloadCodeReady())
        return EngineInvalid;
    // Validate the fixed, aligned reader/writer object before atomic access. The
    // exact header and matching writer body bind its address/protocol, not a
    // guessed zero-readiness snapshot. Admission below owns only its own +1.
    unsigned char counters[8];
    if (!Read(0, 0x82CAA35Cu, counters, sizeof(counters)))
        return EngineInvalid;
    const DbTryReadOps ops = {0, ServerUnloadReadersCAS, ServerUnloadWritersAtomic, ServerUnloadFullFence};
    DbTryReadLease lease;
    const DbTryReadResult admitted = lease.acquire(ops);
    if (admitted == DbReadQuarantined)
    {
        ServerUnloadReaderQuarantine();
        return EngineInvalid;
    }
    if (admitted != DbReadHeld)
        return admitted == DbReadBusy ? EngineBusy : EngineInvalid;
    // Only the exact entry/hash/name/compare closure runs while the reader is
    // held. No identity/metadata/logging/host callback or wait is allowed here.
    // Never call the header lookup 821EEBF0: its miss path can pump DB work.
    typedef void *(*FindEntry)(unsigned, const char *);
    const bool entryAbsent = reinterpret_cast<FindEntry>(0x821EE920u)(type, name) == 0;
    if (lease.release() != DbReadReleased)
    {
        ServerUnloadReaderQuarantine();
        return EngineInvalid;
    }
    // Entry pointer does not escape its admission. Publish only absent/nonabsent.
    if (!ServerIdentity() || !ServerUnloadCodeReady())
        return EngineInvalid;
    absent = entryAbsent;
    return EngineReady;
}
UnloadObservation ServerReloadUnloaded(void *, bool idle)
{
    const UnloadObservationOps ops = {idle ? static_cast<void *>(&ServerIdleUnloadContext) : 0,
                                      ServerUnloadMetadata,
                                      ServerObservationFind,
                                      MapRead,
                                      ServerUnloadFrontend,
                                      ServerUnloadZoneLoaded,
                                      ServerUnloadEntryAbsent,
                                      ServerStartedZone};
    return ReadUnloadObservation(ops); // fresh local snapshot; no first-unload evidence mutation
}
EngineCheck ServerReloadIdleEnvironment()
{
    const UnloadObservation r = ServerReloadUnloaded(0, true);
    return r.state == EngineBusy ? EngineBusy : CompleteUnload(r) ? EngineReady : EngineInvalid;
}
#if defined(IW5_NATIVE_PICKER)
// Diagnostic trace of the menu publication path: one line whenever the outcome at a site changes.
void PickerTrace(unsigned site, const char *name, unsigned code, std::uint32_t a, std::uint32_t b)
{
    // Printed on a change of code only, and at most 48 changes per site per launch (a site that keeps
    // alternating, such as picker-frame, says so once and then stays quiet).
    static unsigned last[32], changes[32];
    static bool ready = false;
    if (!ready)
    {
        for (unsigned i = 0; i < 32u; ++i)
        {
            last[i] = ~0u;
            changes[i] = 0u;
        }
        ready = true;
    }
    if (site >= 32u || last[site] == code)
        return;
    last[site] = code;
    if (changes[site] >= 48u)
    {
        if (changes[site] == 48u)
        {
            ++changes[site];
            DiagPrint("[codxe][IW5][CustomMaps] trace=%s further changes not printed (48 reached)\n", name);
        }
        return;
    }
    ++changes[site];
    DiagPrint("[codxe][IW5][CustomMaps] trace=%s code=%u a=%08X b=%08X\n", name, code, a, b);
}
#include "menu/page/page_runtime.inc.h"
extern "C" volatile unsigned LoaderStartDiag[8] = {0, 0, 0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderArenaProbe[4] = {0, 0, 0, 0};
extern "C" volatile unsigned LoaderOpenDiag[2] = {0, 0};
extern "C" volatile unsigned LoaderClickDiag[3] = {0, 0, 0};
extern "C" volatile unsigned LoaderAcceptDiag[4] = {0, 0, 0, 0};
extern "C" volatile unsigned LoaderPairDiag[2] = {0, 0};
extern "C" volatile unsigned LoaderScopeDiag[8] = {0, 0, 0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderCustomReadyDiag[6] = {0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderSelectGate = 0;
extern "C" volatile unsigned LoaderSelectTrace[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderSelectTraceCount = 0;
extern "C" volatile unsigned LoaderMapInfoDiag[8] = {0, 0, 0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderStartHookDiag[6] = {0, 0, 0, 0, 0, 0};
extern "C" volatile unsigned LoaderDiag[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
inline unsigned LoaderDiagTick()
{
    return static_cast<unsigned>(GetTickCount());
}
inline void LoaderDiagEnter(unsigned p)
{
    LoaderDiag[12] = p;
    LoaderDiag[13] = LoaderDiagTick();
}
inline void LoaderDiagLeave(unsigned c, unsigned t, unsigned m)
{
    const unsigned now = LoaderDiagTick();
    const unsigned t0 = LoaderDiag[13];
    const unsigned dt = now >= t0 ? now - t0 : 0;
    ++LoaderDiag[c];
    LoaderDiag[t] += dt;
    if (dt > LoaderDiag[m])
        LoaderDiag[m] = dt;
    LoaderDiag[12] = 0;
}
bool PickerCustomRowActive();
bool PickerCategoryIndexCode();
unsigned PickerFrameSerial = 0u; // frames of local client 0, counted by the frame hook
bool PickerCatalogReadyForInstall();
unsigned PickerCatalogEntryCount();
bool PickerCatalogThumbnailPointer(std::uint32_t);
bool PickerCatalogThumbnailMaterial(std::uint32_t);
void PickerLoadSummary();
void PickerServiceNotices();
void PickerQueueNotice(const char *);
void PickerNotify(const char *);
// The custom start in progress (map and mode), so a start that falls back to the menu says so.
char PickerStartMap[32] = {}, PickerStartMode[16] = {};
std::uint32_t PickerStartDeepest = 0u;
void PickerGlobalSnapshot();
void PickerGlobalCheck();
std::uint32_t PickerGlobalArena = 0u;
bool PickerGlobalChecked = false;
unsigned PickerGameFrames = 0u;
// Launch warnings (a map folder that cannot be listed, an asset a usermap may not replace, ...) are counted and
// logged; the load summary shows the count, the footer ticker too. No popup of their own.
unsigned PickerWarningCount = 0u;
DWORD PickerNoticeLast = 0;
void PickerRefreshStockFlags();
void PickerPreviewMaintain();
bool PickerMaterialsCurrent();
#include "menu/picker_menu.inc.h"
#include "menu/localization.inc.h"
#include "catalog/catalog_runtime.inc.h"
#include "catalog/catalog_strings.inc.h"
#include "menu/menu_strings.inc.h"
#include "artwork/picker_artwork.inc.h"
#endif
// Drop-in overrides (overrides.cpp): the asset lookup they write through, used only with the database idle and
// the lookup code unchanged, and the imagedump command.
// The periodic pass in the frame hook runs every lookup on the main thread inside one frame, so it checks the
// database and the lookup code once for the whole pass (PickerPassCheck) instead of twice per lookup: the full check
// costs a full identity attestation, and 15-40 lookups per pass made a 70-110 ms frame twice a second.
enum PickerPassState
{
    PickerPassNone = 0,
    PickerPassReady,
    PickerPassRefused
};
PickerPassState PickerPass = PickerPassNone;
bool PickerPassPending = false; // the last pass was refused; try again soon
// The periodic pass (strict) also waits for the database to report every queued zone loaded: its lookups made
// while a map's zones were still loading took 25-120 ms per pass on hardware around spawn. Lookups outside the
// pass keep the header-entry check.
bool PickerLookupReady(bool strict)
{
    if (ServerQueues() != EngineReady || ServerDbState(strict) != EngineReady)
        return false;
    const MapValidationOps ops = {0, MapRead};
    return !ValidateMapLookupCode(ops).code;
}
void *PickerOverrideFind(void *, int type, const char *name)
{
    if (!name)
        return 0;
    typedef void *(*Find)(unsigned, const char *, int);
    if (PickerPass != PickerPassNone)
        return PickerPass == PickerPassReady ? reinterpret_cast<Find>(0x821EEBF0u)(static_cast<unsigned>(type), name, 0)
                   : 0;
    if (!PickerLookupReady(false))
        return 0;
    void *found = reinterpret_cast<Find>(0x821EEBF0u)(static_cast<unsigned>(type), name, 0);
    return ServerDbState(false) == EngineReady ? found : 0;
}
// The command's arguments, from the engine's CmdArgs (command_args.h) once its reader code compares equal.
// Each argument is copied (at most 63 characters) before use; a longer or unreadable one ends the list.
unsigned PickerCommandArgs(char (*out)[64], unsigned capacity)
{
    using namespace iw5_custom_map_menu;
    if (!Exact(CommandArgsReader.address, CommandArgsReader.bytes, CommandArgsReader.count))
        return 0;
    std::uint32_t nesting = 0, argc = 0, argv = 0;
    if (!Word(CommandArgsAddress, nesting) || nesting > CommandArgsMaxNesting)
        return 0;
    if (!Word(CommandArgsAddress + CommandArgsArgcOffset + nesting * 4u, argc) ||
        !Word(CommandArgsAddress + CommandArgsArgvOffset + nesting * 4u, argv))
        return 0;
    if (argc < 1u || argc > 64u || !argv)
        return 0;
    unsigned n = 0;
    for (unsigned i = 1u; i < argc && n < capacity; ++i)
    {
        std::uint32_t p = 0;
        if (!Word(argv + i * 4u, p) || !p)
            break;
        unsigned k = 0;
        for (; k < 63u; ++k)
        {
            unsigned char c = 0;
            if (!Read(0, p + k, &c, 1u))
            {
                k = 64u;
                break;
            }
            out[n][k] = static_cast<char>(c);
            if (!c)
                break;
        }
        if (k >= 63u)
            break;
        ++n;
    }
    return n;
}
// The Private Match row's description (localize entry MPUI_DESC_PRIVATE_MATCH, asset type 0x19: value, name) names the
// custom maps listed on this console. Written into the loaded entry the same way as the overrides, once the catalog is
// built; with no custom maps it says so and names the usermaps/ folder.
char PickerPrivateMatchDescription[128] = {};
const char *PickerPrivateMatchStock = 0;
void *PickerPrivateMatchEntry = 0; // the localize entry repointed at the description (teardown puts it back)
unsigned PickerPrivateMatchLines = 0u;
void PickerDescribePrivateMatch()
{
    if (!PickerCatalogBuilt)
        return;
    struct LocalizeEntry
    {
        const char *value;
        const char *name;
    };
    static const char key[] = "MPUI_DESC_PRIVATE_MATCH";
    LocalizeEntry *e = static_cast<LocalizeEntry *>(PickerOverrideFind(0, 0x19, key));
    if (!e || !e->value || !EqualString(reinterpret_cast<std::uint32_t>(e->name), key, sizeof(key)))
        return;
    if (e->value != PickerPrivateMatchDescription)
        PickerPrivateMatchStock = e->value;
    if (e->value == PickerPrivateMatchDescription)
        return;
    // With no custom maps the row says so and where maps go (the CUSTOM MAPS row itself stays hidden).
    if (!PickerCatalogCount)
        _snprintf_s(PickerPrivateMatchDescription, sizeof(PickerPrivateMatchDescription), _TRUNCATE,
                    "^3You have 0 custom maps\n^1Add maps to the usermaps/ folder");
    else
        _snprintf_s(PickerPrivateMatchDescription, sizeof(PickerPrivateMatchDescription), _TRUNCATE,
                    "^6Host a private match\nwith %u custom map%s!", PickerCatalogCount,
                    PickerCatalogCount == 1u ? "" : "s");
    e->value = PickerPrivateMatchDescription;
    PickerPrivateMatchEntry = e;
    if (PickerPrivateMatchLines < 8u)
    {
        ++PickerPrivateMatchLines;
        DiagPrint("[codxe][IW5][CustomMaps] private-match-description maps=%u\n", PickerCatalogCount);
    }
}
// CoD Xe texts in the Xbox Live menu, written into what the menu displays (not into network data).
// The side panel draws dvar motd (registered at 0x8217447C, handle 0x82676BB4). The value is dvar_t current.string at
// +8 (structs.h; the lobby map read below uses the same field); type +6 is 7 for a string dvar.
// The online routines write both dvars when their downloads complete: the MOTD routine 0x8228E0F0 calls
// Dvar_SetStringByName 0x823303E8 at 0x8228E210 (once per controller) and the image-of-the-day text routine
// 0x8228E2C8 at 0x8228E3E0. This module once set its text again after each of those writes; the console powered off
// twice shortly after such a second set. So the dvar is no longer written after the fact: the two calls are replaced
// by a no-op while this module is bound (one instruction each, the routines otherwise run as before, including the
// per-controller copy of the text), this module sets its text once, and nothing writes the dvar again. Teardown puts
// the two instructions back and leaves the dvars alone: Dvar_SetVariant (0x8232DD88) reads the calling thread's TLS
// block at 0x8232DE60, and the teardown thread is not a game thread (a read through a null block there).
// This fork's release version (release_version.h), shown in the MOTD and the ticker.
const char CodxeIw5Version[] = CODXE_IW5_VERSION;
const char PickerMotdText[] = "Welcome to CodXe IW5\n^2github.com/xecli/codxe";
const unsigned char PickerDvarSetByNameWindow[32] = {0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8, 0xfb, 0xc1, 0xff,
                                                     0xe8, 0xfb, 0xe1, 0xff, 0xf0, 0x94, 0x21, 0xff, 0x80, 0x7c, 0x7f,
                                                     0x1b, 0x78, 0x7c, 0x9e, 0x23, 0x78, 0x4b, 0xff, 0xdc, 0xfd};
// The two call sites: mr r4,r29; mr r3,r30; bl 0x823303E8. The third word is the one replaced.
struct PickerOnlineWriteSite
{
    std::uint32_t address; // of the first of the three words
    unsigned char stock[12];
};
const PickerOnlineWriteSite PickerOnlineWriteSites[2] = {
    {0x8228E208u, {0x7f, 0xa4, 0xeb, 0x78, 0x7f, 0xc3, 0xf3, 0x78, 0x48, 0x0a, 0x21, 0xd9}},
    {0x8228E3D8u, {0x7f, 0xa4, 0xeb, 0x78, 0x7f, 0xc3, 0xf3, 0x78, 0x48, 0x0a, 0x20, 0x09}}};
// The per-controller copy of the text. The profile table (0x82017860, field 0x12, 0x100 bytes at +0x75C of each
// 0xCE8-byte controller record from 0x82718788) holds the text the profile code applies to dvar motd when a profile is
// activated (0x821859C0, Dvar_SetString on handle 0x82676BB4 from the record) and refreshes from the dvar at profile
// load (0x82185A78, 0x82185B28). The MOTD routine fills the four records with the downloaded text through 0x82182B38
// (bl at 0x8228E204 for each controller, bl at 0x8228E244 for the current one) after our set, so the next sign-in or
// profile activation put Live's text back into the dvar the panel draws. Those two calls are held as well (one
// instruction each); this module fills the four records with its text itself, a plain memory copy, no dvar write.
// The saved profile holds the text too (the same table row, a string of 0x100 bytes). The profile loader 0x82182420
// (called from 0x82186258 at sign-in) copies the saved string into the record with strncpy (the only row of type 6),
// and 0x82186258 then applies the record through 0x821859C0: the text of an earlier session (Live's, saved by the
// game) went into dvar motd after our set. The strncpy call at 0x821824F4 is held too: the record keeps what the
// sign-in code copied from the dvar (0x82185CB0) or this module wrote. The save path (0x821822E8) is not touched.
const unsigned char PickerProfileCopyWindow[16] = {0x3d, 0x60, 0x82, 0x72, 0x1d, 0x43, 0x0c, 0xe8,
                                                   0x39, 0x6b, 0x87, 0x88, 0x38, 0xa0, 0x01, 0x00};
struct PickerProfileCopySite
{
    std::uint32_t address; // of the bl
    unsigned char stock[4];
};
const PickerProfileCopySite PickerProfileCopySites[3] = {{0x8228E204u, {0x4b, 0xef, 0x49, 0x35}},
                                                         {0x8228E244u, {0x4b, 0xef, 0x48, 0xf5}},
                                                         {0x821824F4u, {0x48, 0x1b, 0x39, 0xb5}}};
bool PickerProfileCopyHeld[3] = {};
const std::uint32_t PickerNoOperation = 0x60000000u;
bool PickerOnlineWriteHeld[2] = {};
bool PickerOnlineWritesChecked = false;
unsigned PickerOnlineWriteLines = 0u;
// Called from the frame hook (the game's own frame thread), once per binding.
void PickerHoldOnlineWrites()
{
    if (PickerOnlineWritesChecked)
        return;
    PickerOnlineWritesChecked = true;
    for (unsigned i = 0; i < 2u; ++i)
    {
        const PickerOnlineWriteSite &site = PickerOnlineWriteSites[i];
        if (!Exact(site.address, site.stock, sizeof(site.stock)) ||
            !Exact(0x823303E8u, PickerDvarSetByNameWindow, sizeof(PickerDvarSetByNameWindow)))
            continue;
        *reinterpret_cast<volatile std::uint32_t *>(site.address + 8u) = PickerNoOperation;
        KeFlushCacheRange(reinterpret_cast<void *>(site.address + 8u), 4u);
        PickerOnlineWriteHeld[i] = true;
    }
    for (unsigned i = 0; i < 3u; ++i)
    {
        const PickerProfileCopySite &site = PickerProfileCopySites[i];
        if (!Exact(site.address, site.stock, sizeof(site.stock)) ||
            (i < 2u && !Exact(0x82182B38u, PickerProfileCopyWindow, sizeof(PickerProfileCopyWindow))))
            continue;
        *reinterpret_cast<volatile std::uint32_t *>(site.address) = PickerNoOperation;
        KeFlushCacheRange(reinterpret_cast<void *>(site.address), 4u);
        PickerProfileCopyHeld[i] = true;
    }
    if (PickerOnlineWriteLines < 4u)
    {
        ++PickerOnlineWriteLines;
        DiagPrint("[codxe][IW5][CustomMaps] online text writes held motd=%u iotd=%u copy=%u%u%u\n",
                  PickerOnlineWriteHeld[0] ? 1u : 0u, PickerOnlineWriteHeld[1] ? 1u : 0u,
                  PickerProfileCopyHeld[0] ? 1u : 0u, PickerProfileCopyHeld[1] ? 1u : 0u,
                  PickerProfileCopyHeld[2] ? 1u : 0u);
    }
}
// Teardown: plain memory writes, safe on any thread. A word is put back only while it holds the no-op.
unsigned PickerReleaseOnlineWrites()
{
    unsigned released = 0u;
    for (unsigned i = 0; i < 2u; ++i)
    {
        const PickerOnlineWriteSite &site = PickerOnlineWriteSites[i];
        std::uint32_t word = 0;
        if (!PickerOnlineWriteHeld[i] || !Exact(site.address, site.stock, 8u) || !Word(site.address + 8u, word) ||
            word != PickerNoOperation)
            continue;
        *reinterpret_cast<volatile std::uint32_t *>(site.address + 8u) = Be32(site.stock + 8u);
        KeFlushCacheRange(reinterpret_cast<void *>(site.address + 8u), 4u);
        PickerOnlineWriteHeld[i] = false;
        ++released;
    }
    for (unsigned i = 0; i < 3u; ++i)
    {
        const PickerProfileCopySite &site = PickerProfileCopySites[i];
        std::uint32_t word = 0;
        if (!PickerProfileCopyHeld[i] || !Word(site.address, word) || word != PickerNoOperation)
            continue;
        *reinterpret_cast<volatile std::uint32_t *>(site.address) = Be32(site.stock);
        KeFlushCacheRange(reinterpret_cast<void *>(site.address), 4u);
        PickerProfileCopyHeld[i] = false;
        ++released;
    }
    return released;
}
// One set per binding, at the frontend, and only while the game's own write of that dvar is held: without the hold
// the online routine could write at any time, and this module does not write a dvar the game is writing.
bool PickerMotdDone = false;
unsigned PickerMotdLines = 0u;
void PickerSetMotd(bool frontend)
{
    if (PickerMotdDone || !frontend || !PickerOnlineWriteHeld[0])
        return;
    std::uint32_t dvar = 0, name = 0, current = 0;
    unsigned char type = 0;
    if (!Word(0x82676BB4u, dvar) || !dvar || !Word(dvar, name) || !EqualString(name, "motd", sizeof("motd")) ||
        !Read(0, dvar + 6u, &type, 1u) || type != 7u || !Word(dvar + 8u, current))
        return;
    if (!Exact(0x823303E8u, PickerDvarSetByNameWindow, sizeof(PickerDvarSetByNameWindow)))
        return;
    PickerMotdDone = true;
    if (PickerProfileCopyHeld[0] && PickerProfileCopyHeld[1])
    {
        // The four profile records (see above): plain memory, the same bounded copy the game's routine makes.
        for (unsigned c = 0; c < 4u; ++c)
        {
            char *const dst = reinterpret_cast<char *>(0x82718788u + c * 0xCE8u + 0x75Cu);
            if (!MmIsAddressValid(dst) || !MmIsAddressValid(dst + 0xFFu))
                continue;
            std::memset(dst, 0, 0x100u);
            std::memcpy(dst, PickerMotdText, sizeof(PickerMotdText));
        }
    }
    if (current && EqualString(current, PickerMotdText, sizeof(PickerMotdText)))
        return;
    reinterpret_cast<void (*)(const char *, const char *)>(0x823303E8u)("motd", PickerMotdText);
    if (PickerMotdLines < 8u)
    {
        ++PickerMotdLines;
        DiagPrint("[codxe][IW5][CustomMaps] motd set\n");
    }
}
// The MP main menu's promo panel draws the online "image of the day" (iotd): a JPEG and a text the game
// downloads from the content server (iotd-<language>.jpg and iotd-<language>.txt, 0x8228C638 and 0x8228DFE8 in the
// TU24 image); the text goes into dvar iotdText, registered next to motd (0x82174498) with an empty default. The
// panel shows no text, only the image: the download's write is held as motd's above, so the value stays empty, and
// this code sets it once only when a download wrote it before the hold. The dvar is found by name
// (Dvar_FindMalleableVar 0x8232E100, window checked).
const char PickerIotdText[] = "";
const unsigned char PickerDvarFindWindow[16] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x22, 0xa1, 0xd9,
                                                0x94, 0x21, 0xff, 0x90, 0x3d, 0x60, 0x83, 0x7c};
bool PickerIotdDone = false;
unsigned PickerIotdLines = 0u;
std::uint32_t PickerIotdDvar()
{
    if (!Exact(0x8232E100u, PickerDvarFindWindow, sizeof(PickerDvarFindWindow)))
        return 0u;
    typedef void *(*FindDvar)(const char *);
    const std::uint32_t dvar = reinterpret_cast<std::uint32_t>(reinterpret_cast<FindDvar>(0x8232E100u)("iotdText"));
    std::uint32_t name = 0;
    unsigned char type = 0;
    if (!dvar || !Word(dvar, name) || !EqualString(name, "iotdText", sizeof("iotdText")) ||
        !Read(0, dvar + 6u, &type, 1u) || type != 7u)
        return 0u;
    return dvar;
}
// Diagnostic for the GSC test mods: the 322 test sets dvar codxe_gsc_test; the war tests set
// scr_war_roundswitch to 3 where the stock script sets 0. Each new value is logged (a string dvar as text, another
// type as its first value word). Once per map load (the connection reaching 10, in game) the names are logged
// whatever they hold, "not found" included, with the dvar's address, so the log says which step fails.
// g_gametype and mapname are logged through the same logger.
const char *const PickerGscTestNames[4] = {"codxe_gsc_test", "scr_war_roundswitch", "g_gametype", "mapname"};
char PickerGscTestSeen[4][32] = {};
unsigned PickerGscTestLines = 0u;
bool PickerGscTestForce = false;
void PickerGscTestDvar()
{
    const bool force = PickerGscTestForce;
    PickerGscTestForce = false;
    if (PickerGscTestLines >= 64u)
        return;
    if (!Exact(0x8232E100u, PickerDvarFindWindow, sizeof(PickerDvarFindWindow)))
    {
        if (force)
        {
            ++PickerGscTestLines;
            DiagPrint("[codxe][IW5][CustomMaps] gsc-test dvar lookup refused: Dvar_FindMalleableVar window differs\n");
        }
        return;
    }
    for (unsigned d = 0; d < 4u; ++d)
    {
        typedef void *(*FindDvar)(const char *);
        const char *dname = PickerGscTestNames[d];
        const std::uint32_t dvar = reinterpret_cast<std::uint32_t>(reinterpret_cast<FindDvar>(0x8232E100u)(dname));
        std::uint32_t name = 0, value = 0;
        unsigned char type = 0;
        char text[32];
        text[0] = 0;
        if (!dvar)
            _snprintf_s(text, sizeof(text), _TRUNCATE, "not found");
        else if (!Word(dvar, name) || !Read(0, dvar + 6u, &type, 1u) || !Word(dvar + 8u, value))
            _snprintf_s(text, sizeof(text), _TRUNCATE, "unreadable");
        else if (type == 7u)
        {
            unsigned i = 0;
            for (; value && i + 1u < sizeof(text); ++i)
            {
                unsigned char c = 0;
                if (!Read(0, value + i, &c, 1u) || !c)
                    break;
                text[i] = static_cast<char>(c);
            }
            text[i] = 0;
        }
        else
            _snprintf_s(text, sizeof(text), _TRUNCATE, "type%u:%08X", static_cast<unsigned>(type), value);
        if (!force && (!dvar || !std::strcmp(text, PickerGscTestSeen[d])))
            continue;
        std::memcpy(PickerGscTestSeen[d], text, sizeof(text));
        ++PickerGscTestLines;
        DiagPrint("[codxe][IW5][CustomMaps] gsc-test dvar %s=%s dvar=%08X%s frame=%u\n", dname, text, dvar,
                 force ? " (map load)" : "", ServerFrameOrdinal);
    }
}
// Once per map load (the connection reaching 10, in game), the gametype the server really runs: dvars
// g_gametype and mapname, found by name as above (Dvar_FindMalleableVar, window checked). For gtnw also whether the
// map's entities have its capture zone (targetname gtnw_zone): gtnw.gsc places the nuke crate there.
bool PickerMapLoadForce = false;
unsigned PickerMapLoadLines = 0u;
bool PickerDvarString(const char *dname, char *text, unsigned capacity)
{
    typedef void *(*FindDvar)(const char *);
    const std::uint32_t dvar = reinterpret_cast<std::uint32_t>(reinterpret_cast<FindDvar>(0x8232E100u)(dname));
    std::uint32_t name = 0, value = 0;
    unsigned char type = 0;
    text[0] = 0;
    if (!dvar || !Word(dvar, name) || !EqualString(name, dname, std::strlen(dname) + 1u) ||
        !Read(0, dvar + 6u, &type, 1u) || type != 7u || !Word(dvar + 8u, value) || !value)
        return false;
    unsigned i = 0;
    for (; i + 1u < capacity; ++i)
    {
        unsigned char c = 0;
        if (!Read(0, value + i, &c, 1u) || !c)
            break;
        text[i] = static_cast<char>(c);
    }
    text[i] = 0;
    return true;
}
void PickerMapLoadGametype()
{
    if (!PickerMapLoadForce)
        return; // not a map load
    PickerMapLoadForce = false;
    if (PickerMapLoadLines >= 32u)
        return;
    if (++PickerMapLoadLines == 32u)
        DiagPrint("[codxe][IW5][CustomMaps] map load: last report of this launch (32)\n");
    if (!Exact(0x8232E100u, PickerDvarFindWindow, sizeof(PickerDvarFindWindow)))
    {
        DiagPrint("[codxe][IW5][CustomMaps] map load: g_gametype unknown (Dvar_FindMalleableVar window differs)\n");
        return;
    }
    char gametype[32], map[64];
    const bool haveGametype = PickerDvarString("g_gametype", gametype, sizeof(gametype));
    const bool haveMap = PickerDvarString("mapname", map, sizeof(map));
    const char *zone = "";
    if (haveGametype && haveMap && !std::strcmp(gametype, "gtnw"))
    {
        const int z = ::iw5::mp::OverridesMapEntityValue(PickerOverrideFind, 0, map, "gtnw_zone");
        zone = z > 0 ? " gtnw_zone=yes" : z == 0 ? " gtnw_zone=no (this map has no nuke crate)" : " gtnw_zone=unknown";
    }
    DiagPrint("[codxe][IW5][CustomMaps] map load: g_gametype=%s mapname=%s%s gametype-list=%s frame=%u\n",
             haveGametype ? gametype : "?", haveMap ? map : "?", zone, ::iw5::mp::OverridesGametypeListState(),
             ServerFrameOrdinal);
}
void PickerSetIotd(bool frontend)
{
    if (PickerIotdDone || !frontend || !PickerOnlineWriteHeld[1])
        return;
    const std::uint32_t dvar = PickerIotdDvar();
    std::uint32_t current = 0;
    if (!dvar || !Word(dvar + 8u, current))
        return;
    if (!Exact(0x823303E8u, PickerDvarSetByNameWindow, sizeof(PickerDvarSetByNameWindow)))
        return;
    PickerIotdDone = true;
    if (current && EqualString(current, PickerIotdText, sizeof(PickerIotdText)))
        return;
    reinterpret_cast<void (*)(const char *, const char *)>(0x823303E8u)("iotdText", PickerIotdText);
    if (PickerIotdLines < 8u)
    {
        ++PickerIotdLines;
        DiagPrint("[codxe][IW5][CustomMaps] iotd text set\n");
    }
}
// The footer ticker: the newsfeed object (0x82725250; self pointer at +0x878) holds the text of rawfile
// news/mp_newsfeed1.news at +0x414 (512 bytes, read cursor at +0x614), copied once when the feed is set up (loader
// 0x82187630). The stock file is six lines (CR LF): [MOTD], then the presence, kills and score lines of a friend and
// of the player, each opened by a [FRIEND] or [ME] line that only selects whose data follows. A round (0x82187810)
// expands the text into the back one of two buffers; the ticker (0x82308660) draws the front buffer one line at a
// time, from its cursor up to the next line break, and when that line has scrolled off 0x82187940 moves the cursor
// past the line break to the first letter or digit (0x82335DA8 accepts only A-Z, a-z, 0-9). A later line that
// starts with a colour code therefore loses its caret and shows the digit; the stock lines start with a
// gamertag. CoD Xe keeps the stock layout with its own text in the six entry slots, one line each, without the
// tokens (a [FRIEND] line with no friend online drops the line after it, as the stock feed does). Every line starts
// with a letter, drawn in the ticker's own colour (white, as the stock entries), with values and names in green
// (^2, back to white with ^7). A word starting with '@' is a localize key in this format, so each handle starts with
// its colour code. The loaded text is rewritten whenever it differs, and the rawfile too.
const char PickerFeedName[] = "news/mp_newsfeed1.news";
const char *const PickerFeedLinesOut[5] = {
    "Join our ^5Discord^7 for updates!", "Custom maps, mods and OAT Xbox 360 support by ^2@XeCLI",
    "Based on CoD Xe by ^2@michaeloliverx", "OpenAssetTools by ^2@Laupetin",
    "Drop maps in ^2usermaps/^7 to see them in ^2Custom Maps!"};
const std::uint32_t PickerNewsfeed = 0x82725250u;
// The ticker's advance (0x82187940), as the line rule above was read from it.
const unsigned char PickerFeedAdvanceWindow[32] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x3d, 0x09, 0x99, 0x94, 0x21, 0xff,
                                                   0x90, 0x3d, 0x60, 0x82, 0x72, 0x3b, 0xa0, 0x00, 0x00, 0x83, 0xeb,
                                                   0x5a, 0xc8, 0x81, 0x5f, 0x08, 0x60, 0x7f, 0x0a, 0x18, 0x00};
char PickerFeedText[512];
unsigned char PickerFeedStream[560];
// The feed rawfile as loaded, before it was repointed at PickerFeedStream (teardown puts it back).
void *PickerFeedAsset = 0;
int PickerFeedStockCompressed = 0, PickerFeedStockLength = 0;
const char *PickerFeedStockBuffer = 0;
unsigned PickerFeedLines = 0u;
unsigned PickerComposeFeed()
{
    const char *build = CodxeIw5Version;
    char status[96];
    // The active mod gets a line of its own with its full folder name (FATX allows 42 characters), so the ticker
    // never cuts it to "...".
    char mod[43];
    ::iw5::mp::overrides_format::ShortModName(::iw5::mp::OverridesModName(), mod, 42u);
    char modLine[64];
    modLine[0] = 0;
    if (mod[0])
        _snprintf_s(modLine, sizeof(modLine), _TRUNCATE, "Mod Loaded: ^2%s", mod);
    const unsigned maps = PickerCatalogBuilt ? PickerCatalogCount : 0u;
    char warnings[24];
    warnings[0] = 0;
    if (PickerWarningCount)
        _snprintf_s(warnings, sizeof(warnings), sizeof(warnings) - 1u, "^7 | Warnings: ^2%u", PickerWarningCount);
    // Before the catalog is built (the feed is written from the first frontend frame) the count is left out.
    if (!PickerCatalogBuilt)
        _snprintf_s(status, sizeof(status), _TRUNCATE, "CodXe IW5 ^2v%s", build);
    else
        _snprintf_s(status, sizeof(status), _TRUNCATE, "CodXe IW5 ^2v%s^7 | Custom Maps: ^2%u%s", build, maps,
                    warnings);
    // Six entry slots: the status line, the mod line when a mod is active, then the credits in order (the last
    // credit is left out while the mod line takes its slot).
    const char *entries[6];
    unsigned e = 0;
    entries[e++] = status;
    if (modLine[0])
        entries[e++] = modLine;
    for (unsigned c = 0; e < 6u && c < 5u; ++c)
        entries[e++] = PickerFeedLinesOut[c];
    // One line per entry, CR LF as in the stock file, each followed by the blanks its colour codes need
    // (ticker_feed.h); the newsfeed keeps at most 511 characters.
    unsigned n = 0;
    PickerFeedText[0] = 0;
    for (unsigned k = 0; k < 6u; ++k)
    {
        const unsigned before = n;
        n = iw5_custom_map_menu::TickerAppendLine(PickerFeedText, n, 512u, entries[k]);
        if (n == before)
            break;
    }
    return n;
}
void PickerRewriteFeed()
{
    const unsigned n = PickerComposeFeed();
    if (!n)
        return;
    std::uint32_t self = 0;
    if (Word(PickerNewsfeed + 0x878u, self) && self == PickerNewsfeed &&
        Exact(0x82187940u, PickerFeedAdvanceWindow, sizeof(PickerFeedAdvanceWindow)))
    {
        char loaded[512];
        if (Read(0, PickerNewsfeed + 0x414u, reinterpret_cast<unsigned char *>(loaded), sizeof(loaded)) &&
            std::memcmp(loaded, PickerFeedText, n + 1u))
        {
            volatile char *text = reinterpret_cast<volatile char *>(PickerNewsfeed + 0x414u);
            for (unsigned i = 0; i <= n; ++i)
                text[i] = PickerFeedText[i];
            *reinterpret_cast<volatile std::uint32_t *>(PickerNewsfeed + 0x614u) = 0u;
            // A text with [tokens] is the stock feed (or another writer's): rounds already built from it would still
            // be shown, the [MOTD] line as the PLATFORM_NOMOTD text ("connect to Xbox LIVE ..."). Both
            // display buffers are emptied as the swap (0x821876E0) empties one (text, length +0x400, cursor +0x408),
            // the round is marked not complete (+0x868) and built at once (+0x858), so only CoD Xe lines are shown.
            bool stock = false;
            for (unsigned i = 0; i < sizeof(loaded) && loaded[i] && !stock; ++i)
                stock = loaded[i] == '[';
            if (stock)
            {
                for (unsigned b = 0; b < 2u; ++b)
                {
                    *reinterpret_cast<volatile char *>(PickerNewsfeed + b * 0x200u) = 0;
                    *reinterpret_cast<volatile std::uint32_t *>(PickerNewsfeed + 0x400u + b * 4u) = 0u;
                    *reinterpret_cast<volatile std::uint32_t *>(PickerNewsfeed + 0x408u + b * 4u) =
                        PickerNewsfeed + b * 0x200u;
                }
                *reinterpret_cast<volatile std::uint32_t *>(PickerNewsfeed + 0x868u) = 0u;
            }
            // The next round reads the new text at once, not newsFeed_updateInterval (600 s) after the last one.
            *reinterpret_cast<volatile std::uint32_t *>(PickerNewsfeed + 0x858u) = 0u;
            __sync();
            if (PickerFeedLines < 8u)
            {
                ++PickerFeedLines;
                DiagPrint("[codxe][IW5][CustomMaps] newsfeed rewritten bytes=%u stock=%u active=%u catalog=%u\n", n,
                         stock ? 1u : 0u, StaticActive ? 1u : 0u, PickerCatalogBuilt ? 1u : 0u);
            }
        }
    }
    struct RawFileAsset
    {
        const char *name;
        int compressedLen;
        int len;
        const char *buffer;
    };
    RawFileAsset *r = static_cast<RawFileAsset *>(PickerOverrideFind(0, 0x24, PickerFeedName));
    if (!r || !EqualString(reinterpret_cast<std::uint32_t>(r->name), PickerFeedName, sizeof(PickerFeedName)))
        return;
    if (r->buffer == reinterpret_cast<const char *>(PickerFeedStream) && r->len == static_cast<int>(n))
        return;
    if (::iw5::mp::overrides_format::StoredZlibSize(n) > sizeof(PickerFeedStream))
        return;
    const int stream = static_cast<int>(::iw5::mp::overrides_format::WriteStoredZlib(
        reinterpret_cast<const unsigned char *>(PickerFeedText), n, PickerFeedStream));
    if (r->buffer != reinterpret_cast<const char *>(PickerFeedStream))
    {
        PickerFeedAsset = r;
        PickerFeedStockCompressed = r->compressedLen;
        PickerFeedStockLength = r->len;
        PickerFeedStockBuffer = r->buffer;
    }
    r->compressedLen = stream;
    r->len = static_cast<int>(n);
    r->buffer = reinterpret_cast<const char *>(PickerFeedStream);
}
// The frontend menus' drifting cloud layer (items drawing mw2_main_cloud_overlay, or its _dest_alpha_masked
// variant drawn over it in the menus that mask it by destination alpha, both in the stock grey 0.35 0.35 0.35 1 in
// every stock menu) is tinted, as are the footer ticker strip (motd_ticker_bg), the selection bar behind the
// focused row (navbar_selection_bar) and the button-list dividers (navbar_tick), all stock white 1 1 1 1. The rules
// and colours are in menu_colours.h. Only items with exactly a rule's material and stock colour are written, so a
// write is never repeated. The _write_dest_alpha twins only write the mask; the selection bar's shadow and the
// navbar_edge items (whose colour is an expression) are not written.
// The PRIVATE MATCH row stays stock; no item of menu_xboxlive is changed besides these colours.
// All of this runs only with "menu_theme": "codxe" in codxe.json; without it the menus keep the stock colours.
const char *const PickerMenuLists[2] = {"ui_mp/menus.txt", "ui_mp/patch_mp_menus.txt"};
std::uint32_t PickerTintSentinel[2] = {0u, 0u};
std::uint32_t PickerTintList[2] = {0u, 0u};
unsigned PickerTintLines = 0u;
const ::iw5_custom_map_menu::MenuColours &PickerMenuColoursFor(std::uint32_t menuName)
{
    using ::iw5_custom_map_menu::MenuColourTable;
    const std::size_t n = sizeof(MenuColourTable) / sizeof(MenuColourTable[0]);
    for (std::size_t i = 0; i < n; ++i)
    {
        const ::iw5_custom_map_menu::MenuColours &c = MenuColourTable[i];
        if (!c.menu)
            return c;
        if (menuName && EqualString(menuName, c.menu, std::strlen(c.menu) + 1u))
            return c;
    }
    return MenuColourTable[n - 1u];
}
// The rule an item falls under (its background material), or 0.
// Material pointer -> rule, remembered for one PickerTintClouds call (cleared at its start, so a material freed and
// reloaded at the same address by a later zone load is read again). Menus share a few hundred materials across
// thousands of items; comparing each item's material name with every rule took 110-130 ms per rescan on hardware.
struct PickerColourCacheEntry
{
    std::uint32_t material;
    unsigned char rule; // rule index + 1; 0 = no rule
};
PickerColourCacheEntry PickerColourCache[512] = {};
void PickerColourCacheClear()
{
    std::memset(PickerColourCache, 0, sizeof(PickerColourCache));
}
const ::iw5_custom_map_menu::MenuColourRule *PickerColourRule(std::uint32_t item)
{
    std::uint32_t mat = 0, name = 0;
    if (!item || !Word(item + 0xACu, mat) || !mat)
        return 0;
    const unsigned size = sizeof(PickerColourCache) / sizeof(PickerColourCache[0]);
    unsigned slot = ((mat >> 4) ^ (mat >> 13)) & (size - 1u);
    for (unsigned probe = 0; probe < 8u; ++probe, slot = (slot + 1u) & (size - 1u))
    {
        if (PickerColourCache[slot].material == mat)
            return PickerColourCache[slot].rule
                       ? &::iw5_custom_map_menu::MenuColourRules[PickerColourCache[slot].rule - 1u]
                                                : 0;
        if (!PickerColourCache[slot].material)
            break;
    }
    unsigned char found = 0u;
    if (Word(mat, name) && name)
        for (unsigned r = 0; r < ::iw5_custom_map_menu::MenuColourRuleCount; ++r)
        {
            const char *m = ::iw5_custom_map_menu::MenuColourRules[r].material;
            if (EqualString(name, m, std::strlen(m) + 1u))
            {
                found = static_cast<unsigned char>(r + 1u);
                break;
            }
        }
    if (!PickerColourCache[slot].material)
    {
        PickerColourCache[slot].material = mat;
        PickerColourCache[slot].rule = found;
    }
    return found ? &::iw5_custom_map_menu::MenuColourRules[found - 1u] : 0;
}
// True when the item still has its rule's stock colour (not written yet, or loaded again).
bool PickerItemStockColour(std::uint32_t item)
{
    const ::iw5_custom_map_menu::MenuColourRule *rule = PickerColourRule(item);
    unsigned char c[16];
    return rule && Read(0, item + 0x5Cu, c, sizeof(c)) && std::memcmp(c, rule->stock, sizeof(c)) == 0;
}
// The items written (teardown gives each one that still holds the colour written its stock colour back).
std::uint32_t PickerTintedItems[512] = {};
const float *PickerTintedColours[512] = {};
const float *PickerTintedStock[512] = {};
unsigned PickerTintedCount = 0u;
// One menu: every item of a rule still in its stock colour gets the menu's colour. Returns the number written.
unsigned PickerTintMenu(std::uint32_t menu, std::uint32_t &first)
{
    std::uint32_t itemCount = 0, items = 0, menuName = 0;
    if (!menu || !Word(menu + 0xB4u, itemCount) || !Word(menu + 0xB8u, items) || !items || itemCount > 4096u)
        return 0u;
    if (!Word(menu + 4u, menuName))
        menuName = 0u;
    const ::iw5_custom_map_menu::MenuColours &colours = PickerMenuColoursFor(menuName);
    unsigned tinted = 0u;
    for (std::uint32_t j = 0; j < itemCount; ++j)
    {
        std::uint32_t item = 0;
        if (!Word(items + j * 4u, item) || !item)
            continue;
        const ::iw5_custom_map_menu::MenuColourRule *rule = PickerColourRule(item);
        unsigned char c[16];
        if (!rule || !Read(0, item + 0x5Cu, c, sizeof(c)) || std::memcmp(c, rule->stock, sizeof(c)) != 0)
            continue;
        const float *rgba = ::iw5_custom_map_menu::MenuColourOf(colours, rule->field);
        volatile float *fore = reinterpret_cast<volatile float *>(item + 0x5Cu);
        fore[0] = rgba[0];
        fore[1] = rgba[1];
        fore[2] = rgba[2];
        fore[3] = rgba[3];
        {
            unsigned k = 0;
            while (k < PickerTintedCount && PickerTintedItems[k] != item)
                ++k;
            if (k < sizeof(PickerTintedItems) / sizeof(PickerTintedItems[0]))
            {
                PickerTintedItems[k] = item;
                PickerTintedColours[k] = rgba;
                PickerTintedStock[k] = rule->stock;
                if (k == PickerTintedCount)
                    ++PickerTintedCount;
            }
        }
        ++tinted;
        if (!first)
            first = item;
        if (rule->field == ::iw5_custom_map_menu::MenuColourCloud && ::iw5::mp::DevToolsDiagnostics())
        {
            // Which menus carry the cloud layer (one line per menu, at most 48 per launch).
            static std::uint32_t seen[48] = {};
            static unsigned seenCount = 0u;
            unsigned s = 0u;
            while (s < seenCount && seen[s] != menu)
                ++s;
            if (s == seenCount && seenCount < 48u)
            {
                seen[seenCount++] = menu;
                char menuText[48];
                menuText[0] = 0;
                unsigned n = 0u;
                for (; menuName && n + 1u < sizeof(menuText); ++n)
                {
                    unsigned char ch = 0;
                    if (!Read(0, menuName + n, &ch, 1u) || !ch)
                        break;
                    menuText[n] = static_cast<char>(ch);
                }
                menuText[n] = 0;
                DbgPrint("[codxe][IW5][CustomMaps] menu-colours cloud menu=%s item=%08X\n", menuText, item);
            }
        }
    }
    return tinted;
}
// Every frontend menu: the menus registered in the UI context of local client 0 (0x836E5AF8: menu pointers from
// +0x34, count at +0xA34, at most 640; the registry the frontend state check bounds the stack with) and the menus of
// the two stock lists (scanning only the lists would leave the Xbox Live menu grey). The registry is scanned again
// when its count or first entry changes, a list when it is found at another address, and both when the first item
// written has the stock grey again (menus loaded again after a game). It runs from the first frontend frame, before
// custom-map activation, since it needs only readable menus (and, for the lists, the checked asset lookup).
std::uint32_t PickerTintRegistryCount = 0u, PickerTintRegistryFirst = 0u, PickerTintRegistrySentinel = 0u;
// Leaving the frontend (the connection word leaving 0, on that same frame while the frontend menus are still loaded):
// every item written gets its stock colour back, so the load screen and the game draw stock colours over the map's
// art. The list is then forgotten; back in the frontend the registry is scanned and tinted again.
void PickerUntintForGame()
{
    unsigned undone = 0u;
    for (unsigned i = 0; i < PickerTintedCount; ++i)
    {
        unsigned char c[16];
        const std::uint32_t item = PickerTintedItems[i];
        if (!item || !PickerTintedColours[i] || !PickerTintedStock[i] || !Read(0, item + 0x5Cu, c, sizeof(c)) ||
            std::memcmp(c, PickerTintedColours[i], sizeof(c)) != 0)
            continue;
        std::memcpy(reinterpret_cast<void *>(item + 0x5Cu), PickerTintedStock[i], 16u);
        ++undone;
    }
    __sync();
    static unsigned lines = 0u;
    if (lines < 16u)
    {
        ++lines;
        DiagPrint("[codxe][IW5][CustomMaps] menu-colours stock for the game: %u of %u items\n", undone,
                 PickerTintedCount);
    }
    PickerTintedCount = 0u;
    PickerTintRegistryCount = 0u;
    PickerTintRegistryFirst = 0u;
    PickerTintRegistrySentinel = 0u;
    PickerTintList[0] = PickerTintList[1] = 0u;
    PickerTintSentinel[0] = PickerTintSentinel[1] = 0u;
}
void PickerTintClouds()
{
    if (!::iw5_custom_map_menu::MenuThemeOn())
        return; // no menu theme in codxe.json: the stock colours stay, nothing is written
    std::uint32_t tintConnection = ~0u;
    if (!Word(0x8271366Cu, tintConnection) || tintConnection != 0u)
        return; // frontend only: no tint over a load screen or in game
    PickerColourCacheClear();
    const std::uint32_t context = 0x836E5AF8u;
    std::uint32_t count = 0, firstMenu = 0;
    if (Word(context + 0xA34u, count) && count && count <= 640u && Word(context + 0x34u, firstMenu) && firstMenu &&
        (count != PickerTintRegistryCount || firstMenu != PickerTintRegistryFirst ||
         PickerItemStockColour(PickerTintRegistrySentinel)))
    {
        unsigned tinted = 0u;
        std::uint32_t first = 0u;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t menu = 0;
            if (Word(context + 0x34u + i * 4u, menu))
                tinted += PickerTintMenu(menu, first);
        }
        PickerTintRegistryCount = count;
        PickerTintRegistryFirst = firstMenu;
        if (first)
            PickerTintRegistrySentinel = first;
        if (tinted && PickerTintLines < 24u)
        {
            ++PickerTintLines;
            DiagPrint("[codxe][IW5][CustomMaps] menu-colours registry menus=%u items=%u active=%u\n", count, tinted,
                     StaticActive ? 1u : 0u);
        }
    }
    for (unsigned l = 0; l < 2u; ++l)
    {
        const std::uint32_t list = reinterpret_cast<std::uint32_t>(PickerOverrideFind(0, 0x17, PickerMenuLists[l]));
        if (!list || (list == PickerTintList[l] && !PickerItemStockColour(PickerTintSentinel[l])))
            continue;
        std::uint32_t menus = 0;
        if (!Word(list + 4u, count) || !Word(list + 8u, menus) || !menus || count > 2048u)
            continue;
        unsigned tinted = 0u;
        std::uint32_t first = 0u;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t menu = 0;
            if (Word(menus + i * 4u, menu))
                tinted += PickerTintMenu(menu, first);
        }
        PickerTintList[l] = list;
        if (first)
            PickerTintSentinel[l] = first;
        if (tinted && PickerTintLines < 24u)
        {
            ++PickerTintLines;
            DiagPrint("[codxe][IW5][CustomMaps] menu-colours list=%s menus=%u items=%u active=%u\n", PickerMenuLists[l],
                     count, tinted, StaticActive ? 1u : 0u);
        }
    }
    PickerColourCacheClear(); // other callers (teardown) read material names afresh
}
// The alternate game modes menu with a 7th slot, from CodXe's menu zone codxe_ui.ff. The zone loads and the UI menu
// registry grows from 441 to 442 menus; this code publishes nothing and only reports, as evidence of the menu state:
//   - which registry entries carry the name, with their menu pointer and item count (the stock menu has 63 items,
//     CodXe's 68), and what the database answers for the name;
//   - which entry the game actually opens (the menu stack, context +0xA38, count +0xA78);
//   - for CodXe's menu, every item whose background material (+0xAC) is empty while the stock item at the same
//     index has one, and the menu header words that differ from the stock menu's.
// Nothing here runs without the menu zone (UsermapsCodxeUiPresent, decided at plugin start) or before the catalog is
// built (after the frontend package has loaded): no menu lookup during a zone load.
const char PickerAltMenuName[] = "settings_recipe_choosetype_alternate";
std::uint32_t PickerAltSeenDb = 0u, PickerAltSeenRegistry = 0u, PickerAltSeenOpen = 0u;
unsigned PickerAltLines = 0u;
void PickerAltLine(const char *format, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d)
{
    if (PickerAltLines >= 64u)
        return;
    ++PickerAltLines;
    char text[160];
    _snprintf_s(text, sizeof(text), _TRUNCATE, format, a, b, c, d);
    DbgPrint("[codxe][IW5][CustomMaps] menu-zone %s\n", text);
}
bool PickerAltIsName(std::uint32_t menu)
{
    std::uint32_t name = 0;
    return menu && Word(menu + 4u, name) && name && EqualString(name, PickerAltMenuName, sizeof(PickerAltMenuName));
}
void PickerReportAltMenu()
{
    if (!::iw5::mp::UsermapsCodxeUiPresent() || !PickerCatalogBuilt)
        return;
    const std::uint32_t context = 0x836E5AF8u;
    // the registry entries of that name
    std::uint32_t count = 0, stock = 0, ours = 0, entries = 0, sum = 0;
    if (!Word(context + 0xA34u, count) || !count || count > 640u)
        return;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        std::uint32_t menu = 0, items = 0;
        if (!Word(context + 0x34u + i * 4u, menu) || !PickerAltIsName(menu) || !Word(menu + 0xB4u, items))
            continue;
        ++entries;
        sum += menu ^ (i << 20);
        if (items == 63u)
            stock = menu;
        else if (items > 63u)
            ours = menu;
    }
    if (sum != PickerAltSeenRegistry)
    {
        PickerAltSeenRegistry = sum;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t menu = 0, items = 0;
            if (Word(context + 0x34u + i * 4u, menu) && PickerAltIsName(menu) && Word(menu + 0xB4u, items))
                PickerAltLine("registry entry %u of %u: menu %08X items %u", i, count, menu, items);
        }
        if (!entries)
            PickerAltLine("registry: no entry named the alternate modes menu (%u menus)", count, 0u, 0u, 0u);
    }
    // what the database answers for the name
    const std::uint32_t db = reinterpret_cast<std::uint32_t>(PickerOverrideFind(0, 0x18, PickerAltMenuName));
    std::uint32_t dbItems = 0;
    if (db && db != PickerAltSeenDb && PickerAltIsName(db) && Word(db + 0xB4u, dbItems))
    {
        PickerAltSeenDb = db;
        PickerAltLine("database answers menu %08X items %u (stock in registry %08X, CodXe's in registry %08X)", db,
                      dbItems, stock, ours);
        if (dbItems > 63u && !ours)
            ours = db;
        // compare CodXe's menu with the stock one: header words and item background materials
        if (ours && stock)
        {
            unsigned diffs = 0;
            for (std::uint32_t o = 0; o < 0xC0u; o += 4u)
            {
                std::uint32_t x = 0, y = 0;
                if (Word(stock + o, x) && Word(ours + o, y) && x != y && diffs < 16u)
                {
                    ++diffs;
                    PickerAltLine("header +%03X stock %08X codxe %08X", o, x, y, 0u);
                }
            }
            std::uint32_t si = 0, oi = 0, sItems = 0, oItems = 0;
            unsigned missing = 0;
            if (Word(stock + 0xB8u, si) && Word(ours + 0xB8u, oi) && Word(stock + 0xB4u, sItems) &&
                Word(ours + 0xB4u, oItems) && si && oi)
                for (std::uint32_t k = 0; k < sItems && k < oItems; ++k)
                {
                    std::uint32_t sItem = 0, oItem = 0, sMat = 0, oMat = 0;
                    if (!Word(si + k * 4u, sItem) || !Word(oi + k * 4u, oItem) || !sItem || !oItem)
                    {
                        PickerAltLine("item %u: pointer stock %08X codxe %08X", k, sItem, oItem, 0u);
                        continue;
                    }
                    Word(sItem + 0xACu, sMat);
                    Word(oItem + 0xACu, oMat);
                    if (sMat && !oMat && missing < 16u)
                    {
                        ++missing;
                        PickerAltLine("item %u: background material missing (stock %08X)", k, sMat, 0u, 0u);
                    }
                }
            PickerAltLine("compared: %u header words differ, %u item materials missing", diffs, missing, 0u, 0u);
        }
    }
    // which menu of that name is open
    std::uint32_t depth = 0, open = 0;
    if (Word(context + 0xA78u, depth) && depth <= 16u)
        for (std::uint32_t i = 0; i < depth; ++i)
        {
            std::uint32_t menu = 0;
            if (Word(context + 0xA38u + i * 4u, menu) && PickerAltIsName(menu))
                open = menu;
        }
    if (open != PickerAltSeenOpen)
    {
        PickerAltSeenOpen = open;
        std::uint32_t items = 0;
        if (open)
            Word(open + 0xB4u, items);
        PickerAltLine("open: menu %08X items %u (%u)", open, items, open == ours && ours ? 1u : 0u, 0u);
        // What decides whether an open menu draws. Menus_Open orders the open stack by menuData_t::priority
        // (+0x1FC); the menu draws when it is at or above the topmost fullscreen menu and its window dynamicFlags
        // (+0x4C, client 0) has WINDOW_VISIBLE (4); menuData_t::cursorItem[0] (+0x68) is -1 until Menus_Open focuses.
        if (open)
        {
            std::uint32_t data = 0, flags = 0, cursor = 0, priorityWord = 0, position = 0;
            Word(open, data);
            Word(open + 0x4Cu, flags);
            if (data)
            {
                Word(data + 0x68u, cursor);
                Word(data + 0x1FCu, priorityWord);
            }
            for (std::uint32_t i = 0; i < depth; ++i)
            {
                std::uint32_t menu = 0;
                if (Word(context + 0xA38u + i * 4u, menu) && menu == open)
                    position = i;
            }
            PickerAltLine("open state: priority %u flags %08X cursor %d stack position/depth %04X", priorityWord >> 24,
                          flags, cursor, (position << 8) | depth);
        }
    }
}
void PickerImageDumpCommand()
{
    char args[16][64];
    const char *names[16];
    const unsigned n = PickerCommandArgs(args, 16u);
    for (unsigned i = 0; i < n; ++i)
        names[i] = args[i];
    ::iw5::mp::OverridesImageDump(PickerOverrideFind, 0, names, n);
}
const char PickerImageDumpName[] = "imagedump";
tu24::cmd_function_s PickerImageDumpNode = {};
bool PickerImageDumpRegistered = false;
// Takes a command node of this module out of the game's command list (head 0x83001FD8, next pointer at +0), so the
// list never walks plugin memory after teardown.
bool PickerUnlinkCommand(tu24::cmd_function_s *node)
{
    if (!Exact(0x82288A60u, CmdFindWindow, 16u))
        return false;
    std::uint32_t slot = 0x83001FD8u, at = 0;
    for (unsigned guard = 0; guard < 4096u && Word(slot, at) && at; ++guard)
    {
        if (at == reinterpret_cast<std::uint32_t>(node))
        {
            *reinterpret_cast<volatile std::uint32_t *>(slot) = reinterpret_cast<std::uint32_t>(node->next);
            __sync();
            return true;
        }
        slot = at; // next is the first word of a node
    }
    return false;
}
void PickerRegisterImageDump()
{
    if (PickerImageDumpRegistered || !Exact(0x82288AC0u, RegistrarWindow, 16u))
        return;
    PickerImageDumpRegistered = true;
    reinterpret_cast<tu24::Cmd_AddCommandInternal_TU24_t>(0x82288AC0u)(PickerImageDumpName, &PickerImageDumpCommand,
                                                                       &PickerImageDumpNode);
}
// The frontend zone requests are done (defined with the preview zone state below).
extern bool PickerPreviewIssued;
void ServerFrameHook(int localClient)
{
    ServerProgressDiagnostic(0u, static_cast<std::uint32_t>(localClient));
    FrameOriginal(localClient);
    const bool frameOwned = ServerFrameOwned();
    if (!frameOwned)
        return;
    // The title does not change while it runs: one query per frame for the checks below.
    const bool titleIsMw3 = XamGetCurrentTitleId() == 0x415608CBu;
#if defined(IW5_NATIVE_PICKER)
    if (localClient == 0)
    {
        // Entering and leaving a game, with the memory counters: at most 64 lines per launch.
        ++PickerFrameSerial;
        static std::uint32_t lastConnection = ~0u;
        static unsigned connectionLines = 0u;
        std::uint32_t connection = 0;
        if (Word(0x8271366Cu, connection) && connection != lastConnection && connectionLines < 64u)
        {
            ++connectionLines;
            PickerMemoryCounters m = {};
            m.length = sizeof(m);
            MmQueryStatistics(&m);
            DiagPrint("[codxe][IW5][CustomMaps] step=connection from=%u to=%u frame=%u title-available-pages=%u "
                     "system-available-pages=%u\n",
                     lastConnection, connection, ServerFrameOrdinal, static_cast<unsigned>(m.titleAvailablePages),
                     static_cast<unsigned>(m.systemAvailablePages));
        }
        if (connection > PickerStartDeepest && connection != ~0u)
            PickerStartDeepest = connection;
        if (connection == 10u && lastConnection != 10u)
            PickerGscTestForce = true; // Log the GSC test dvars once per map load
        if (connection == 10u && lastConnection != 10u)
            PickerMapLoadForce = true; // Log g_gametype once per map load
        if (!connection && lastConnection && lastConnection != ~0u)
        {
            // A custom start that falls back to the menu before the game runs (connection states 9 and 10
            // follow a successful load) tells the player, instead of returning silently (for example a TDM start on a
            // dm map).
            if (PickerCustomGameStarted && PickerStartMap[0] && PickerStartDeepest < 9u)
            {
                char text[64];
                _snprintf_s(text, sizeof(text), _TRUNCATE, "%s: the %s start failed", PickerStartMap,
                            PickerStartMode[0] ? PickerStartMode : "?");
                PickerNotify(text);
                DbgPrint("[codxe][IW5][CustomMaps] custom start failed map=%s gametype=%s deepest=%u\n", PickerStartMap,
                         PickerStartMode, PickerStartDeepest);
            }
            PickerStartMap[0] = 0;
            PickerCustomGameStarted = false;
            PickerGlobalChecked = false;
            PickerGameFrames = 0u;
        } // that game ended
        if (connection && connection != ~0u && !lastConnection)
        {
            PickerUntintForGame(); // leaving the frontend: stock colours over the load screen and the game
            ::iw5::mp::AssetPoolsReport("map load start");
            ::iw5::mp::MaterialPlannerLoadStart();
        }
        if (connection && connection < 10u)
            ::iw5::mp::MaterialPlannerLoadSample(); // the highest material pool use while the map loads
        if (connection == 10u && lastConnection != 10u)
        {
            ::iw5::mp::AssetPoolsReport("map loaded");
            ::iw5::mp::MaterialPlannerMapLoaded();
        }
        lastConnection = connection;
        if (connection && StaticActive && PickerCustomGameStarted)
            PickerClearDlcSearchTimer("game");
        if (!connection)
        {
            PickerLoadSummary();
            PickerRefreshStockFlags();
            PickerPreviewMaintain();
            if (StaticActive && !(PickerFrameSerial & 31u))
                PickerGlobalSnapshot();
        }
        else if (StaticActive)
            PickerGlobalCheck();
        PickerServiceNotices();
    }
#endif
#if defined(IW5_NATIVE_PICKER)
    // The look (side panel text, ticker, cloud tint, asterisk) from the first frontend frame of the title, not only
    // after custom-map activation (otherwise grey clouds and the stock ticker show for about 10 s): each step checks
    // the code and data it writes, and the asset lookups refuse while the DB is busy. Overrides and the map texts wait.
    // An images-folder or mod image noted at its registration is written on the first frame its texture is set
    // up (no database lookup), before the periodic pass below.
    if (localClient == 0 && titleIsMw3)
    {
        ::iw5::mp::OverridesApplyPendingImages();
        // (the connection state word, as the pass reads it; the title's own data)
        ::iw5::mp::WeaponPacksWatchSystemPool(*reinterpret_cast<const volatile std::uint32_t *>(0x8271366Cu) != 0u);
        ::iw5::mp::OverridesScriptArenaWatch(*reinterpret_cast<const volatile std::uint32_t *>(0x8271366Cu));
    }
    if (localClient == 0 && titleIsMw3)
        PickerHoldOnlineWrites(); // before the first online download can complete
    if (localClient == 0 && (!(PickerFrameSerial & 31u) || (PickerPassPending && !(PickerFrameSerial & 3u))) &&
        titleIsMw3)
    {
        // Step times (QueryPerformanceCounter ticks); a pass over 20 ms prints them, at most 32 times per launch.
        LARGE_INTEGER mark[16];
        unsigned marks = 0u;
        QueryPerformanceCounter(&mark[marks++]);
        PickerPass = PickerLookupReady(true) ? PickerPassReady : PickerPassRefused;
        QueryPerformanceCounter(&mark[marks++]); // 1 ready
        {
            static PickerPassState lastPass = PickerPassNone;
            static unsigned passLines = 0u;
            if (PickerPass != lastPass && passLines < 64u)
            {
                ++passLines;
                std::uint32_t passConnection = 0;
                Word(0x8271366Cu, passConnection);
                DiagPrint("[codxe][IW5][CustomMaps] pass-lookups %s connection=%u frame=%u\n",
                         PickerPass == PickerPassReady ? "ready" : "waiting", passConnection, PickerFrameSerial);
            }
            lastPass = PickerPass;
        }
        // A refused pass does nothing (its lookups would all answer "absent" and spend the one-shot diagnostics)
        // and is tried again 4 frames later instead of 32.
        PickerPassPending = PickerPass != PickerPassReady;
        std::uint32_t passConnection = ~0u;
        Word(0x8271366Cu, passConnection);
        if (!PickerPassPending)
        {
        if (StaticActive)
        {
            PickerRegisterImageDump();
            ::iw5::mp::OverridesApply(PickerOverrideFind, 0);
            PickerDescribePrivateMatch();
        }
        QueryPerformanceCounter(&mark[marks++]); // 2 overrides
        // The CoD Xe images folder (the branded menu background) needs no activation and no mod.
        ::iw5::mp::OverridesApplyBaseImages(PickerOverrideFind, 0);
        QueryPerformanceCounter(&mark[marks++]); // 3 base images
        ::iw5::mp::OverridesScriptCheck(PickerOverrideFind, 0);
        QueryPerformanceCounter(&mark[marks++]); // 4 script check
        ::iw5::mp::OverridesApplyModeRows(PickerOverrideFind, 0);
        ::iw5::mp::OverridesApplyMatchRulesGametypes(PickerOverrideFind, 0);
        ::iw5::mp::WeaponPacksApply(PickerOverrideFind, 0, PickerPreviewIssued);
        ::iw5::mp::CamoSetApply(PickerOverrideFind, 0, PickerZoneListKey());
        ::iw5::mp::OverridesApplyGametypeList(PickerOverrideFind, 0);
        ::iw5::mp::OverridesApplyModeDescription(PickerOverrideFind, 0, passConnection == 0u);
        ::iw5::mp::OverridesSaveMapSites();
        if (passConnection == 0u)
            ::iw5::mp::MaterialPlannerSave(); // the material budget record: read once, written when it changed
        QueryPerformanceCounter(&mark[marks++]); // 5 mode rows, match rules, gametype list, mode description
        // Investigation reports, off unless codxe:\diagnostics.txt exists. The alternate-modes menu is a frontend
        // menu: reported only in the frontend.
        if (::iw5::mp::DevToolsDiagnostics())
        {
            if (passConnection == 0u)
                PickerReportAltMenu();
            PickerGscTestDvar();
            PickerMapLoadGametype();
        }
        QueryPerformanceCounter(&mark[marks++]); // 6 alt menu, gsc test, map gametype
        PickerSetMotd(passConnection == 0u);
        PickerSetIotd(passConnection == 0u);
        PickerRewriteFeed();
        PickerTintClouds();
        QueryPerformanceCounter(&mark[marks++]); // 7 motd, iotd, feed, clouds
        }
        PickerPass = PickerPassNone;
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        const LONGLONG perMs = frequency.QuadPart / 1000 ? frequency.QuadPart / 1000 : 1;
        const unsigned total = static_cast<unsigned>((mark[marks - 1u].QuadPart - mark[0].QuadPart) / perMs);
        ::iw5::mp::DevToolsNotePass(total);
        static unsigned slowLines = 0u;
        if (total > 20u && slowLines < 32u)
        {
            ++slowLines;
            unsigned step[8] = {0};
            for (unsigned i = 1u; i < marks && i < 8u; ++i)
                step[i] = static_cast<unsigned>((mark[i].QuadPart - mark[i - 1u].QuadPart) / perMs);
            std::uint32_t connection = 0;
            Word(0x8271366Cu, connection);
            DiagPrint("[codxe][IW5][CustomMaps] slow-pass total=%ums ready=%u overrides=%u base=%u script=%u rows=%u "
                     "menu=%u look=%u connection=%u active=%u\n",
                     total, step[1], step[2], step[3], step[4], step[5], step[6], step[7], connection,
                     StaticActive ? 1u : 0u);
        }
    }
#endif
    if (localClient == 0 && !StaticActive)
    {
        // Begin the bounded attempt at the first authenticated quiet frontend frame (any menu).
        // Once begun, later real frames continue it (including frontend/DB busy).
        if (!StartupState.begun())
        {
            if (!titleIsMw3 || Frontend().code != FrontendQuiet)
                return;
        }
        if (!ActivateNativeFileProfile())
            return;
    }
    if (localClient != 0)
    {
        ServerProgressDiagnostic(4u, static_cast<std::uint32_t>(localClient));
        return;
    }
    if (!ServerOwnerThread)
    {
        ServerProgressDiagnostic(5u);
        return;
    }
#if defined(IW5_NATIVE_PICKER)
    PickerArtworkFrame(); // Actual owner frame, before acquiring FrameBusy.
    if (PickerArtworkRunning)
        return; // Nested native pump cannot advance picker/server policy.
#endif
    if (InterlockedCompareExchange(&FrameBusy, 1, 0) != 0)
    {
        ServerProgressDiagnostic(6u);
        return;
    }
#if defined(IW5_NATIVE_PICKER)
    PickerFrame();
#endif
    // Frame ordinal and diagnostic tick of the owner frame.
    ++ServerFrameOrdinal;
    ServerDiagnosticTick = GetTickCount();
    InterlockedExchange(&FrameBusy, 0);
}
void ExecuteProbe()
{
}

AdmissionResult StartupPreflight(void *)
{
    static bool entered = false;
    if (!entered)
    {
        entered = true;
        DiagPrint("[codxe][IW5][CustomMaps] step=preflight-first-call\n");
    }
    if (XamGetCurrentTitleId() != 0x415608CBu)
        return AdmissionResult(AdmissionRefused, AdmissionIdentity);
    if (!ServerFrameOwned())
        return AdmissionResult(AdmissionRefused, AdmissionFrame);
    StartupFrontend = Frontend();
    StartupDbValid = false;
    if (StartupFrontend.code == FrontendCodeChanged)
        return AdmissionResult(AdmissionRefused, AdmissionFrontend, 1u);
    // Any menu will do; a game, a connection or an open map list is a wait that does not count towards the deadline.
    if (StartupFrontend.code != FrontendQuiet)
        return AdmissionResult(AdmissionBusy, AdmissionFrontend, StartupFrontend.code);
    const AdmissionResult installed = InstalledProfileAdmission();
    if (installed.state != AdmissionReady)
        return installed;
    // Do not call ServerDbState here: its ServerIdentity requires activation.
    // Validate actual fixed DB code before PollDbCompletion can call the engine.
    const DbReadyOps ops = {0, Read, PollDbCompletion};
    StartupDb = CheckNativeDbReady(ops);
    StartupDbValid = true;
    if (StartupDb.code == DbStateBusy || StartupDb.code == DbNotSignaled)
        return AdmissionResult(AdmissionBusy, AdmissionDb, static_cast<unsigned>(StartupDb.code));
    if (StartupDb.code != DbReady)
        return AdmissionResult(AdmissionRefused, AdmissionDb, static_cast<unsigned>(StartupDb.code));
    return AdmissionResult();
}
AdmissionResult StartupPrepare(void *)
{
    DiagPrint("[codxe][IW5][CustomMaps] step=prepare-enter\n");
    const PhysicalAttestationConfig config = {Hooks, ResidentNode};
    // The pair only arms the admission hooks; its names are inert (startup_manifest.h).
    {
        const AdmissionResult manifest = FixedPairActivationManifest(FixedManifestPair());
        if (manifest.state != AdmissionReady)
            return manifest;
    }

    if (!StaticBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!ServerFrameOwned())
        return AdmissionResult(AdmissionRefused, AdmissionFrame);
    const AdmissionResult installed = InstalledProfileAdmission();
    if (installed.state != AdmissionReady)
        return installed;
    DiagPrint("[codxe][IW5][CustomMaps] gate=installed-profile passed module=%08X bytes=%08X\n", Hooks.moduleBegin,
             Hooks.moduleBytes);
    if (!InitializePhysicalAttestation(config))
    {
        DbgPrint("[codxe][IW5][CustomMaps] gate=physical-init refused\n");
        return AdmissionResult(AdmissionRefused, AdmissionPhysicalInit);
    }
    DiagPrint("[codxe][IW5][CustomMaps] gate=physical-init passed\n");
    if (!AttestNativeSnapshot(NativeInspect))
    {
        DbgPrint("[codxe][IW5][CustomMaps] gate=physical-inspect refused\n");
        return AdmissionResult(AdmissionRefused, AdmissionPhysicalInspect);
    }
    DiagPrint("[codxe][IW5][CustomMaps] gate=physical-inspect passed\n");
    if (!RegisterCommand(0))
    {
        DbgPrint("[codxe][IW5][CustomMaps] gate=command-register refused\n");
        return AdmissionResult(AdmissionRefused, AdmissionCommand);
    }
    DiagPrint("[codxe][IW5][CustomMaps] gate=command-register passed\n");
#if defined(IW5_NATIVE_PICKER)
    if (!RegisterPickerCommand())
    {
        DbgPrint("[codxe][IW5][CustomMaps] gate=picker-command-register refused\n");
        return AdmissionResult(AdmissionRefused, AdmissionCommand, 2u);
    }
    DiagPrint("[codxe][IW5][CustomMaps] gate=picker-command-register passed\n");
#endif
    return AdmissionResult();
}
AdmissionResult StartupArm(void *)
{
    const AdmissionResult result = TryArmNativePairProfile(FixedManifestPair(), Hooks, true);
    Armed = result.state == AdmissionReady;
    if (result.state != AdmissionBusy)
        DbgPrint("[codxe][IW5][CustomMaps] gate=arm-pair %s reason=%s detail=%u\n", Armed ? "passed" : "refused",
                 AdmissionReasonName(result.reason), result.detail);
    return result;
}
void StartupStart(void *)
{
    // Startup reached this callback only on the authenticated real owner frame,
    // after unchanged physical preparation and file-admission arming. Publish its
    // owner independently of the optional verifier; ordinary picker use stays idle.
    ServerOwnerThread = GetCurrentThreadId();
    ServerContext.ownerThread = ServerOwnerThread;
    StaticActive = true;
    DbgPrint("[codxe][Startup] admission-active custom-maps=1 verifier-optin=%u static-hooks=1\n",
             VerifierMode.mayExecute(StaticActive, ServerOwner(0)) ? 1u : 0u);
}
void StartupWaitTrace(const AdmissionResult &result)
{
    const DWORD now = GetTickCount();
    if (!StartupWaitFirst)
        StartupWaitFirst = now ? now : 1u;
    if (result.state == AdmissionReady)
    {
        if (!StartupReadyPrinted)
        {
            StartupReadyPrinted = true;
            DbgPrint("[codxe][Loader] activation-ready frames=%u waited-ms=%u top=%s depth=%u\n", StartupState.frames(),
                     static_cast<unsigned>(now - StartupWaitFirst),
                     StartupFrontend.name[0] ? StartupFrontend.name : "-", StartupFrontend.depth);
        }
        return;
    }
    const StartupWaitKey key = {static_cast<unsigned>(result.state),
                                result.reason,
                                result.detail,
                                StartupFrontend.code,
                                StartupDbValid ? static_cast<unsigned>(StartupDb.code) : ~0u,
                                StartupDbValid ? StartupDb.field : ~0u,
                                StartupFrontend.top};
    const bool changed = std::memcmp(&key, &StartupWaitLast, sizeof(key)) != 0;
    if (StartupWaitLines >= 240u || (!changed && now - StartupWaitTick < 5000u))
        return;
    StartupWaitLast = key;
    StartupWaitTick = now;
    ++StartupWaitLines;
    DiagPrint(
        "[codxe][Loader] activation-wait state=%u phase=%u reason=%s detail=%u frames=%u ms=%u frontend=%s top=%s "
             "depth=%u connection=%u db=%s field=%s address=%08X actual=%08X\n",
             static_cast<unsigned>(result.state), static_cast<unsigned>(StartupState.phase()),
             AdmissionReasonName(result.reason), result.detail, StartupState.frames(),
             static_cast<unsigned>(now - StartupWaitFirst), FrontendCodeName(StartupFrontend.code),
             StartupFrontend.name[0] ? StartupFrontend.name : "-", StartupFrontend.depth, StartupFrontend.connection,
             StartupDbValid ? DbReadyReason(StartupDb.code) : "-", StartupDbValid ? DbReadyField(StartupDb.field) : "-",
             StartupDbValid ? StartupDb.address : 0u, StartupDbValid ? StartupDb.actual : 0u);
}
void StartupDiagnostic(const AdmissionResult &result)
{
    StartupWaitTrace(result);
    if (result.state == AdmissionReady)
        return;
    if (result.state == AdmissionBusy)
    {
        const unsigned bit = result.reason == AdmissionFrontend    ? 1u
                             : result.reason == AdmissionDb        ? 2u
                             : result.reason == AdmissionLockBusy  ? 4u
                             : result.reason == AdmissionCallsBusy ? 8u
                                                                   : 16u;
        if (StartupBusyPrinted & bit)
            return;
        StartupBusyPrinted |= bit;
    }
    else
    {
        if (StartupTerminalPrinted)
            return;
        StartupTerminalPrinted = true;
    }
    DbgPrint("[codxe][Loader] activation state=%u phase=%u reason=%s detail=%u frames=%u\n",
             static_cast<unsigned>(result.state), static_cast<unsigned>(StartupState.phase()),
             AdmissionReasonName(result.reason), result.detail, StartupState.frames());
    if (result.reason == AdmissionDb)
        DiagPrint("[codxe][Loader] activation-db code=%u phase=%u field=%u address=%08X actual=%08X expected=%08X\n",
                 static_cast<unsigned>(StartupDb.code), StartupDb.phase, StartupDb.field, StartupDb.address,
                 StartupDb.actual, StartupDb.expected);
}
} // namespace
// The page arena outlives a teardown: it is title memory (the top of the game's pool), which the title keeps until it
// exits; the next title's pool gives the next binding a new one.
// Teardown, before the state section is reset: every write into title data that points at or depends on this module
// is undone while the title is still mapped, so nothing the title keeps points into plugin memory. Each restore
// checks that the title still holds what this module wrote. The newsfeed object's text is title memory written in
// place (the next feed round reads the restored rawfile); image pixels and overrides are handled by their module.
void RestoreTitleWrites()
{
    unsigned undone = 0;
    // Every command node this module registered leaves the game's list, the newest first.
    if (PickerUnlinkCommand(&PickerImageDumpNode))
        ++undone;
#if defined(IW5_NATIVE_PICKER)
    for (unsigned i = 5u; i-- > 0u;)
        if (PickerUnlinkCommand(&PickerExtraCommandNodes[i]))
            ++undone;
    if (PickerUnlinkCommand(&PickerRouteCommandNode))
        ++undone;
    if (PickerUnlinkCommand(&PickerCommandNode))
        ++undone;
#endif
    if (PickerUnlinkCommand(&CommandNode))
        ++undone;
    // The gtnw mode table, enum and gametype list this menu applied (also when the overrides module is off).
    undone += ::iw5::mp::OverridesRestoreGametypeAssets();
    struct LocalizeEntry
    {
        const char *value;
        const char *name;
    };
    LocalizeEntry *e = static_cast<LocalizeEntry *>(PickerPrivateMatchEntry);
    std::uint32_t value = 0;
    if (e && PickerPrivateMatchStock && Word(reinterpret_cast<std::uint32_t>(e), value) &&
        value == reinterpret_cast<std::uint32_t>(PickerPrivateMatchDescription))
    {
        e->value = PickerPrivateMatchStock;
        ++undone;
    }
    struct RawFileAsset
    {
        const char *name;
        int compressedLen;
        int len;
        const char *buffer;
    };
    RawFileAsset *r = static_cast<RawFileAsset *>(PickerFeedAsset);
    std::uint32_t buffer = 0;
    if (r && PickerFeedStockBuffer && Word(reinterpret_cast<std::uint32_t>(r) + 12u, buffer) &&
        buffer == reinterpret_cast<std::uint32_t>(PickerFeedStream))
    {
        r->buffer = PickerFeedStockBuffer;
        r->len = PickerFeedStockLength;
        r->compressedLen = PickerFeedStockCompressed;
        ++undone;
    }
    for (unsigned i = 0; i < PickerTintedCount; ++i)
    {
        unsigned char c[16];
        const std::uint32_t item = PickerTintedItems[i];
        if (!item || !PickerTintedColours[i] || !PickerTintedStock[i] || !Read(0, item + 0x5Cu, c, sizeof(c)) ||
            std::memcmp(c, PickerTintedColours[i], sizeof(c)) != 0)
            continue;
        std::memcpy(reinterpret_cast<void *>(item + 0x5Cu), PickerTintedStock[i], 16u);
        ++undone;
    }
    // The online routines write motd and iotdText themselves again. The dvars keep the values they hold (the game's
    // own copies of the text): a dvar is not set from this thread.
    undone += PickerReleaseOnlineWrites();
#if defined(IW5_NATIVE_PICKER)
    // The map lists moved up by one row (rect.y, rectClient.y and expression pointers swapped to copies held in this
    // module's state), put back in the reverse of the order they were written. Each word is restored only while it
    // still holds what this module wrote, so a swapped pointer is put back before the state (and the copy it points
    // to) is reset, and freed or reused menu memory is never written. The list callback (listBox +436) is not put
    // back: the wrapper it points to lives in the page arena, which the title keeps until it exits.
    for (unsigned slot = PickerSlotCount; slot-- > 0u;)
        for (unsigned k = 2u; k-- > 0u;)
        {
            const native_picker::CategoryStockRoute &s = PickerStocks[slot].routes[k];
            for (unsigned j = s.writeCount < native_picker::CategoryMaxWrites ? s.writeCount
                                                                              : native_picker::CategoryMaxWrites;
                 j-- > 0u;)
            {
                const native_picker::CategoryLayoutWrite &w = s.writes[j];
                std::uint32_t word = 0;
                if (!w.address || (w.address & 3u) || !Word(w.address, word) || word != w.patched ||
                    !MmIsAddressValid(reinterpret_cast<void *>(w.address)))
                    continue;
                *reinterpret_cast<volatile std::uint32_t *>(w.address) = w.original;
                ++undone;
            }
        }
#endif
    __sync();
    DiagPrint("[codxe][IW5][CustomMaps] teardown step=title-writes-restored count=%u colours=%u\n", undone,
             PickerTintedCount);
}
unsigned char *HeldPageArena()
{
#if defined(IW5_NATIVE_PICKER)
    return PickerPageStorage;
#else
    return 0;
#endif
}
// Called by the PMem_Init hook (title thread, once per title, right after the game set up its pool).
bool TakePageArena()
{
#if defined(IW5_NATIVE_PICKER)
    return TakePickerPageArena();
#else
    return false;
#endif
}
// The same hook, after TakePageArena: the image cache, bytes (whole 64 KB pages) right below the page arena.
unsigned char *TakeImageCacheArena(std::uint32_t bytes, const char *&refused)
{
#if defined(IW5_NATIVE_PICKER)
    return TakePickerImageCache(bytes, refused);
#else
    refused = "built without the page arena code";
    return 0;
#endif
}
bool InitializeStandaloneProfile()
{
    if (StaticBound)
        return false;
    // The loader entry of the image this code runs in, whatever the file is called. Looked up once,
    // here; the activation path reuses the value.
    const std::uint32_t module = ResidentModuleNode(reinterpret_cast<const void *>(&InitializeStandaloneProfile));
    ResidentNode = module;
    if (!module || module > 0xffffffafu || !Word(module + 0x1cu, Hooks.moduleBegin) ||
        !Word(module + 0x20u, Hooks.moduleBytes))
        return false;
    Hooks.headerHook = reinterpret_cast<std::uint32_t>(&NativeHeaderHook);
    Hooks.authHook = reinterpret_cast<std::uint32_t>(&NativeAuthRouteHook);
    Hooks.headerTrampoline = reinterpret_cast<std::uint32_t>(&StaticHeaderOriginal);
    Hooks.authTrampoline = reinterpret_cast<std::uint32_t>(&StaticAuthOriginal);
    if (!Inside(reinterpret_cast<std::uint32_t>(&FrameOriginal), sizeof(FrameOriginalWords)) ||
        !Exact(reinterpret_cast<std::uint32_t>(&FrameOriginal), FrameOriginalWords, sizeof(FrameOriginalWords)) ||
        !Inside(Hooks.headerHook, 4u) || !Inside(Hooks.authHook, 4u) ||
        !Inside(Hooks.headerTrampoline, sizeof(HeaderOriginalWords)) ||
        !Inside(Hooks.authTrampoline, sizeof(AuthOriginalWords)) ||
        !Inside(reinterpret_cast<std::uint32_t>(&LoaderFrame), 4u))
        return false;
#if defined(IW5_NATIVE_PICKER)
    if (!Inside(reinterpret_cast<std::uint32_t>(&PartyStartOriginal), sizeof(PartyStartOriginalWords)) ||
        !Exact(reinterpret_cast<std::uint32_t>(&PartyStartOriginal), PartyStartOriginalWords,
               sizeof(PartyStartOriginalWords)))
        return false;
#endif
    StaticBound = InitializeStaticNativeForwarding(Hooks);
    FrameReady = StaticBound;
    return StaticBound;
}
bool ActivateNativeFileProfile()
{
    // This is a serialization guard, not a one-use activation claim. The state
    // machine retains consumed preparation and permits only classified Busy retries.
    if (InterlockedCompareExchange(&ActivationClaim, 1, 0) != 0)
        return false;
    const StartupOps ops = {0, StartupPreflight, StartupPrepare, StartupArm, StartupStart};
    const AdmissionResult result = StartupState.frame(ops, GetTickCount());
    StartupDiagnostic(result);
    __sync();
    InterlockedExchange(&ActivationClaim, 0);
    return result.state == AdmissionReady && StaticActive;
}
void StandaloneFrame(int localClient)
{
    static bool entered = false;
    if (!entered)
    {
        entered = true;
        DiagPrint("[codxe][IW5][CustomMaps] step=frame-first-call thread=%08X\n", GetCurrentThreadId());
    }
    ServerFrameHook(localClient);
}
#if defined(IW5_NATIVE_PICKER)
void StandaloneStart(int localClient)
{
    ++LoaderStartHookDiag[0];
    PickerStartBody(localClient);
}
namespace
{
unsigned PickerStartDecision(const char *map);
}
// 0 the game's own party start, 1 the custom start (StandaloneStart), 2 refused: nothing starts.
unsigned StandalonePartyStartCustom()
{
    native_picker::StartString map = {};
    if (!PickerCaptureMapOnly(map) || !map.text[0])
        return 0u;
    // A catalog map outside the game's map table: the custom start (the start guard loads it by name and clears
    // the DLC search deadline), or a refusal before anything loads. Any other map: the game's own start, or a
    // refusal of Global Thermonuclear War on a map without a nuke site.
    return PickerStartDecision(map.text);
}
// CUSTOM MAPS is its own row, row 1, after the stock BONUS MAPS row (row 0). The map list counts its rows
// with 0x8230F648 (the callers add 1 for BONUS MAPS when accessToSubscriberContent is set), turns a row into
// a map index with 0x82309F80 and a map name into a row with 0x8230A128. All three answer for the extra row
// here, so every caller (feeder count, item text, selection, the cursor sync at 0x822F37A0) sees one list.
// The row exists where the 1678 code showed its row (BONUS MAPS shown: accessToSubscriberContent 1,
// ui_showDLCMaps 0) and only after the page is installed; otherwise all three return the stock answer.
namespace
{
bool PickerMapRowBindingsChecked = false, PickerMapRowBindingsOk = false;
bool PickerMapRowBindings()
{
    if (PickerMapRowBindingsChecked)
        return PickerMapRowBindingsOk;
    PickerMapRowBindingsChecked = true;
    const std::uint32_t count = reinterpret_cast<std::uint32_t>(&MapCountOriginal),
                        row = reinterpret_cast<std::uint32_t>(&MapRowOriginal),
                        name = reinterpret_cast<std::uint32_t>(&MapRowByNameOriginal);
    PickerMapRowBindingsOk =
        StaticBound && Inside(count, sizeof(MapCountOriginalWords)) && Inside(row, sizeof(MapRowOriginalWords)) &&
        Inside(name, sizeof(MapRowByNameOriginalWords)) &&
        PickerExactRange(count, reinterpret_cast<const unsigned char *>(MapCountOriginalWords),
                         sizeof(MapCountOriginalWords)) &&
        PickerExactRange(row, reinterpret_cast<const unsigned char *>(MapRowOriginalWords),
                         sizeof(MapRowOriginalWords)) &&
        PickerExactRange(name, reinterpret_cast<const unsigned char *>(MapRowByNameOriginalWords),
                         sizeof(MapRowByNameOriginalWords)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LoaderMapCount), 4u) &&
        OwnedJump(0x8230F648u, reinterpret_cast<std::uint32_t>(&LoaderMapCount)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LoaderMapRow), 4u) &&
        OwnedJump(0x82309F80u, reinterpret_cast<std::uint32_t>(&LoaderMapRow)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LoaderMapRowByName), 4u) &&
        OwnedJump(0x8230A128u, reinterpret_cast<std::uint32_t>(&LoaderMapRowByName)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LobbyMapMaterialOriginal), sizeof(LobbyMapMaterialOriginalWords)) &&
        PickerExactRange(reinterpret_cast<std::uint32_t>(&LobbyMapMaterialOriginal),
                         reinterpret_cast<const unsigned char *>(LobbyMapMaterialOriginalWords),
                         sizeof(LobbyMapMaterialOriginalWords)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LoaderLobbyMapMaterial), 4u) &&
        OwnedJump(0x822ECF08u, reinterpret_cast<std::uint32_t>(&LoaderLobbyMapMaterial)) &&
        Inside(reinterpret_cast<std::uint32_t>(&MapImageByNameOriginal), sizeof(MapImageByNameOriginalWords)) &&
        PickerExactRange(reinterpret_cast<std::uint32_t>(&MapImageByNameOriginal),
                         reinterpret_cast<const unsigned char *>(MapImageByNameOriginalWords),
                         sizeof(MapImageByNameOriginalWords)) &&
        Inside(reinterpret_cast<std::uint32_t>(&LoaderMapImageByName), 4u) &&
        OwnedJump(0x822ED1E0u, reinterpret_cast<std::uint32_t>(&LoaderMapImageByName));
    PickerTrace(7u, "custom-row-bindings", PickerMapRowBindingsOk ? 0u : 1u, count, row);
    return PickerMapRowBindingsOk;
}
// The index-mapping window at 0x82309E40 holds the entry stub of 0x82309F80 since the custom row exists; the
// rest of the window is compared as before.
bool PickerCategoryIndexCode()
{
    const std::size_t site = 0x82309F80u - 0x82309E40u, tail = site + 16u;
    return PickerExactRange(0x82309E40u, native_picker::CategoryIndexBytes, site) &&
           OwnedJump(0x82309F80u, reinterpret_cast<std::uint32_t>(&LoaderMapRow)) &&
           PickerExactRange(0x82309F90u, native_picker::CategoryIndexBytes + tail,
                            sizeof(native_picker::CategoryIndexBytes) - tail);
}
bool PickerDvarByte(std::uint32_t global, unsigned &value)
{
    std::uint32_t object = 0;
    unsigned char b[1] = {0};
    if (!Word(global, object) || !object || !Read(0, object + 8u, b, 1u))
        return false;
    value = b[0];
    return true;
}
// The row exists only while a map-list menu (settings_map, settings_map_rotation) or the custom page is on the
// menu stack and the player is in the frontend: everywhere else (lobby, loading screen, game) the three row
// routines give the stock answers. Evaluated once per frame (PickerFrameSerial, counted by the frame hook).
unsigned PickerMapListSerial = ~0u;
bool PickerMapListOpen = false;
bool PickerMapListOpenNow()
{
    if (PickerMapListSerial != PickerFrameSerial)
    {
        PickerMapListSerial = PickerFrameSerial;
        PickerMapListOpen = Frontend().code == FrontendMapList;
    }
    return PickerMapListOpen;
}
unsigned PickerPreviewsSerial = ~0u;
bool PickerPreviewsNow = false;
bool PickerCustomRowActive()
{
    unsigned subscriber = 2u, show = 2u;
    // The published page must be the live one: lifecycle not refused and its active slot the current slot.
    const bool installed = StaticActive && PickerInstalled && PickerCategory && PickerLifetime &&
                           !PickerLifetime->poisoned() && PickerLifetime->activeSlot() == PickerCurrentSlot,
               open = installed && PickerMapListOpenNow();
    // The catalog's previews must be resolved against the loaded zones (once per frame; see PickerPreviewMaintain).
    if (PickerPreviewsSerial != PickerFrameSerial)
    {
        PickerPreviewsSerial = PickerFrameSerial;
        PickerPreviewsNow = PickerMaterialsCurrent();
    }
    const bool rowReady = open && PickerDvarByte(0x830CDB9Cu, subscriber) && PickerDvarByte(0x836E5AB4u, show) &&
                          subscriber == 1u && show == 0u && PickerMapRowBindings();
    const bool active = rowReady && PickerPreviewsNow;
    // code 0 = the row is in the list; 1 not installed; 4 no map list open; 2 BONUS MAPS not shown (dvars in a/b); 3
    // bindings; 5 previews being loaded again.
    PickerTrace(8u, "custom-row",
                active                             ? 0u
                : !installed                       ? 1u
                : !open                            ? 4u
                : (subscriber != 1u || show != 0u) ? 2u
                : rowReady                         ? 5u
                                                   : 3u,
                subscriber, show);
    return active;
}
// The game's pending "switch DLC search type" popup (0x8272C284, a deadline set by sub_8218D258, e.g. through
// resetdlcsearchtimer). The party frame (sub_82199040) opens it after the deadline over menu_xboxlive_lobby
// and reads the focused menu without a null check (sub_822F1D40 at 0x822F1D70). The stock party start leaves
// the lobby state first; the custom start loads the map from the lobby, and on the loading screen there is no
// focused menu: with DLC packs installed the deadline is armed, and the deadline faulted there without end.
// The deadline belongs to the lobby, so it is cleared when the custom start loads a map and while in a game,
// exactly as sub_82199040 clears it when the party is no longer active (store 0 at 0x82199110).
const std::uint32_t PickerDlcTimerReader[4] = {0x3D608273u, 0x3BEBA240u, 0x817F2044u, 0x2F0B0000u};
unsigned PickerDlcTimerLines = 0u;
// ---- stage 2b: the CUSTOM MAPS catalog from the usermaps folder scan
// A zone of the game's own map table (records at 0x836F1B68, 0xA78 bytes each, name at +0x20, count 0x836F1B64).
bool PickerStockMapZone(void *, const char *zone)
{
    std::uint32_t count = 0;
    if (!zone || !Word(0x836F1B64u, count) || !count || count > 128u)
        return false;
    const std::size_t n = std::strlen(zone) + 1u;
    for (std::uint32_t i = 0; i < count; ++i)
        if (EqualString(0x836F1B88u + i * 0xA78u, zone, n))
            return true;
    return false;
}
// A loaded material of that exact name (type 5), through the same qualified lookup as the package artwork.
std::uint32_t PickerLastMaterial = 0u;
bool PickerMaterialLoaded(void *, const char *name)
{
    PickerLastMaterial = 0u;
    if (!name || PickerArtworkProviderGuard(0, 0u) != native_picker::UiReady)
        return false;
    const MapValidationOps ops = {0, MapRead};
    if (ValidateMapLookupCode(ops).code)
        return false;
    typedef void *(*Find)(unsigned, const char *, int);
    const std::uint32_t found = reinterpret_cast<std::uint32_t>(reinterpret_cast<Find>(0x821EEBF0u)(5u, name, 0));
    if (PickerArtworkProviderGuard(0, 0u) != native_picker::UiReady || ValidateMapLookupCode(ops).code || !found ||
        ValidateMapLookupName(ops, 5u, found, name).code)
        return false;
    PickerLastMaterial = found;
    return true;
}
// A map without a loaded preview draws the neutral fill "black" (a game material, no map's image), or the empty
// name (the renderer's default material, 0x83CFFFA4) if that is not loaded either.
const char PickerNoPreview[] = "black";
std::uint32_t PickerLobbyMaterials[ScanCatalogCap];
unsigned PickerLobbySources[ScanCatalogCap];
unsigned PickerStockTableCount = 0u;

// Preview images: a map may ship <zone>_preview.ff in its folder (the materials preview_<zone> and/or
// loadscreen_<zone> with their images). All of them are loaded once, at the frontend, before the catalog
// resolves its previews, with the same load call and flags as the custom-maps frontend package (0x821F30A8,
// alloc 1, free 0, mode 1); the files come through the usermaps redirect and admission.
bool PickerPreviewIssued = false;
// The zones requested with the previews: the mods' zones (up to four base mods and the active mod), the menu zone
// and one preview zone for each listed map.
const unsigned PickerPreviewZoneCap = ScanCatalogCap + 16u;
// The load call copies its zones into the game's request queue without a count check (sub_821EF8A0: eight records
// of 0x48 bytes at 0x82892D80, a 64-byte name first). The word after the eighth record, 0x82892FC0, is the free-list
// head of the menu asset pool and the pool's slots follow it, so a ninth zone in one call writes its name over the
// head and the next menu the database links is taken from an address made of that name's first four letters.
// The zones therefore go in calls of at most eight, one call a frame (each call returns with its zones loaded).
// The game holds 32 loaded zones in all; the last four are left for a map start.
const unsigned PickerZoneRequestCap = 8u;
const unsigned PickerLoadedZoneCap = 32u;
const unsigned PickerLoadedZoneReserve = 4u;
const std::uint32_t PickerLoadedZoneCountAddress = 0x82986394u;
const std::uint32_t PickerMenuPoolHeadAddress = 0x82892FC0u;
unsigned PickerPreviewNext = 0u;
char PickerPreviewNames[PickerPreviewZoneCap][48];
const unsigned char PickerZoneLoadEntry[16] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x36, 0x52, 0x05,
                                               0x94, 0x21, 0xff, 0x30, 0x39, 0x65, 0xff, 0xfd};
// Preview zones that go with the frontend (cx_preview_unload, on by default). A zone's class (its alloc flags) says
// which load calls free it: a call frees every loaded zone whose class is in its free mask (0x821F30A8). The mods'
// zones and codxe_ui keep class 1, which no call frees (code_post_gfx_mp, patch_mp, common_mp have it). The preview
// zones only serve the frontend (the CUSTOM MAPS page and the lobby image), so they take class 2, the class of ui_mp
// and patch_ui_mp (0x822A03D8): the map load (0x821F3FE0, free mask 6) and the party starts (free mask 2) free them
// together with ui_mp, and their materials, images and memory are the map's again. Class 2 zones sit at the top end
// of the zone memory with ui_mp, so they are freed as one group with it (CX53 notes, 0x821F3430).
// Back in the frontend the zone list differs from the one the catalog's materials were resolved with: the materials
// are dropped, the preview zones that had loaded are requested again, and the materials are resolved again by name.
// Until then the lobby image of a catalog map is none and the CUSTOM MAPS row is not offered.
// The loaded-zone list (0x821F30A8 reads it the same way): the count at 0x82986394, one record index per loaded
// zone at 0x82CA7A34, records of 0x8C bytes whose name (64 bytes) is at 0x82C23E24 + index * 0x8C.
const std::uint32_t PickerZoneIndexAddress = 0x82CA7A34u;
const std::uint32_t PickerZoneNameAddress = 0x82C23E24u;
const unsigned PickerZoneRecordBytes = 0x8Cu;
const unsigned PickerFrontendZoneClass = 2u;
unsigned PickerPreviewClass = 0u; // the class the preview zones were requested with (0: not decided yet)
unsigned PickerPreviewFirst = 0u; // index of the first preview zone among the requested zones
unsigned PickerPreviewResident[PickerPreviewZoneCap]; // the preview zones found loaded after their request
unsigned PickerPreviewResidentCount = 0u;
std::uint32_t PickerMaterialsKey = 0u; // the zone list the catalog's materials were resolved with
bool PickerMaterialsValid = false;
// A number that changes when a zone is loaded or freed: the count, each loaded record index and the first word of
// its name. 0 when the list cannot be read.
std::uint32_t PickerZoneListKey()
{
    std::uint32_t count = 0u;
    unsigned char index[PickerLoadedZoneCap];
    if (!Word(PickerLoadedZoneCountAddress, count) || count > PickerLoadedZoneCap ||
        (count && !Read(0, PickerZoneIndexAddress, index, count)))
        return 0u;
    std::uint32_t key = 2166136261u ^ count;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        std::uint32_t name = 0u;
        Word(PickerZoneNameAddress + index[i] * PickerZoneRecordBytes, name);
        key = (key ^ index[i]) * 16777619u;
        key = (key ^ name) * 16777619u;
    }
    return key ? key : 1u;
}
bool PickerZoneLoaded(const char *zone)
{
    std::uint32_t count = 0u;
    unsigned char index[PickerLoadedZoneCap];
    if (!zone || !Word(PickerLoadedZoneCountAddress, count) || count > PickerLoadedZoneCap ||
        (count && !Read(0, PickerZoneIndexAddress, index, count)))
        return false;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        char name[64];
        if (!Read(0, PickerZoneNameAddress + index[i] * PickerZoneRecordBytes, reinterpret_cast<unsigned char *>(name),
                  sizeof(name)))
            continue;
        name[sizeof(name) - 1u] = 0;
        if (!_stricmp(name, zone))
            return true;
    }
    return false;
}
// The catalog's material pointers are good while the zone list is the one they were resolved with.
bool PickerMaterialsCurrent()
{
    return PickerMaterialsValid && PickerZoneListKey() == PickerMaterialsKey;
}
// After the last request: the preview zones that did load are the ones whose freeing is watched.
void PickerPreviewZonesSettled(unsigned k)
{
    PickerPreviewResidentCount = 0u;
    for (unsigned i = PickerPreviewFirst; i < k && i < PickerPreviewZoneCap; ++i)
        if (PickerZoneLoaded(PickerPreviewNames[i]))
            PickerPreviewResident[PickerPreviewResidentCount++] = i;
    DiagPrint("[codxe][IW5][CustomMaps] preview-zones loaded=%u of %u class=%u\n", PickerPreviewResidentCount,
              k > PickerPreviewFirst ? k - PickerPreviewFirst : 0u, PickerPreviewClass);
    // The frontend zones (mods, packs, codxe_ui, previews) are in: what is free at the main menu.
    ::iw5::mp::WeaponPacksLogMemory("main menu");
    ::iw5::mp::WeaponPacksLiveCheckMenu();
}
// A request whose material cost the planner has still to learn: its name (fixed for the launch), the pool use before
// it, and whether it adds to that name's cost (preview zone batches).
const char *PickerPlannerLabel = 0;
unsigned PickerPlannerBefore = 0u;
// The zone memory free before that request (0: not read), for the zone memory record.
unsigned PickerZoneMemoryBefore = 0u;
bool PickerPlannerAdd = false;
// True while the catalog must wait: the preview zones were requested this frame, or the frontend is not idle.
bool PickerPreviewZonesPending(const ::iw5::mp::UsermapScanItem *items, unsigned n)
{
    if (PickerPreviewIssued)
        return false;
    // The class is chosen once per launch, at the first request: class 2 only when the switch is on and the loaded
    // zone list reads as expected (the game's first zone is in it).
    if (!PickerPreviewClass)
    {
        const bool unload = ::iw5::mp::CodxeSwitchOn(::iw5::mp::SWITCH_PREVIEW_UNLOAD);
        const bool list = PickerZoneLoaded("code_post_gfx_mp");
        PickerPreviewClass = unload && list ? PickerFrontendZoneClass : 1u;
        DbgPrint("[codxe][IW5][CustomMaps] preview zones: class %u (%s)\n", PickerPreviewClass,
                 PickerPreviewClass == PickerFrontendZoneClass
                     ? "freed with the frontend zones at each map load, loaded again in the frontend"
                 : !unload ? "kept for the launch: cx_preview_unload 0"
                           : "kept for the launch: the loaded-zone list does not read as expected");
    }
    struct Zone12
    {
        const char *name;
        std::uint32_t alloc, freeFlags;
    };
    Zone12 zones[PickerPreviewZoneCap];
    // The material planner's name of each zone before the preview zones (the mod's folder, or the zone's name).
    const char *labels[16] = {};
    unsigned k = 0u;
    // Each mod's mod.ff, the base mods first and the active mod's ("mod") last: an asset of a later zone replaces
    // the loaded one of that name, so the active mod wins. The names are fixed for the launch.
    for (unsigned i = 0; i < ::iw5::mp::OverridesModCount() && k < 5u; ++i)
        if (::iw5::mp::OverridesModFastfilePathAt(i)[0])
        {
            const Zone12 z = {::iw5::mp::OverridesModZoneAt(i), 1u, 0u};
            labels[k] = ::iw5::mp::OverridesModNameAt(i)[0] ? ::iw5::mp::OverridesModNameAt(i) : z.name;
            zones[k++] = z;
        }
    // The weapon packs that are on (weapons/<pack>/mod.ff), after the mods: their own weapons only.
    for (unsigned i = 0; i < ::iw5::mp::WeaponPacksZoneCount() && k < 15u; ++i)
    {
        const Zone12 z = {::iw5::mp::WeaponPacksZoneAt(i), 1u, 0u};
        labels[k] = ::iw5::mp::WeaponPacksLabelAt(i);
        zones[k++] = z;
    }
    // CodXe's menu zone (the 7-slot alternate game modes menu), when it ships with the plugin.
    static const char codxeUiZone[] = "codxe_ui";
    if (::iw5::mp::UsermapsCodxeUiPresent())
    {
        const Zone12 z = {codxeUiZone, 1u, 0u};
        labels[k] = codxeUiZone;
        zones[k++] = z;
    }
    PickerPreviewFirst = k;
    for (unsigned i = 0; i < n && k < PickerPreviewZoneCap; ++i)
    {
        char zone[32];
        ScanLower(zone, sizeof(zone), items[i].zone); // as the catalog names the map
        if (items[i].preview && ScanZoneShaped(zone))
        {
            _snprintf_s(PickerPreviewNames[k], sizeof(PickerPreviewNames[k]), _TRUNCATE, "%s_preview", zone);
            const Zone12 z = {PickerPreviewNames[k], PickerPreviewClass, 0u};
            zones[k++] = z;
        }
    }
    if (!k)
    {
        PickerPreviewIssued = true;
        return false;
    }
    if (Frontend().code != FrontendQuiet || ServerEnvironment(0, false) != EngineReady ||
        !PickerExactRange(0x821F30A8u, PickerZoneLoadEntry, sizeof(PickerZoneLoadEntry)))
        return true;
    // The material cost of the last request, now that the frontend is quiet again (PickerPlannerPending).
    if (PickerPlannerLabel)
    {
        unsigned now = 0u, limit = 0u;
        if (::iw5::mp::AssetPoolUsage(5u, now, limit))
            ::iw5::mp::MaterialPlannerNoteZone(PickerPlannerLabel, PickerPlannerBefore, now, PickerPlannerAdd);
        unsigned memoryAfter = 0u;
        if (PickerZoneMemoryBefore && !PickerPlannerAdd && ::iw5::mp::WeaponPacksZoneMemoryFree(memoryAfter))
        {
            const unsigned used = PickerZoneMemoryBefore > memoryAfter ? PickerZoneMemoryBefore - memoryAfter : 0u;
            DbgPrint("[codxe][IW5][CustomMaps] zone %s: took %u KB of zone memory (%u KB free now)\n", PickerPlannerLabel,
                     used / 1024u, memoryAfter / 1024u);
            ::iw5::mp::WeaponPacksNoteZoneMemory(PickerPlannerLabel, used);
        }
        PickerZoneMemoryBefore = 0u;
        PickerPlannerLabel = 0;
    }
    if (PickerPreviewNext >= k)
    {
        PickerPreviewIssued = true;
        PickerPreviewZonesSettled(k);
        ::iw5::mp::AssetPoolsReport("frontend, CodXe zones loaded");
        return false;
    }
    std::uint32_t loaded = 0u, headBefore = 0u, headAfter = 0u, loadedAfter = 0u;
    if (!Word(PickerLoadedZoneCountAddress, loaded) || loaded > PickerLoadedZoneCap)
        loaded = PickerLoadedZoneCap;
    const unsigned room =
        loaded + PickerLoadedZoneReserve < PickerLoadedZoneCap ? PickerLoadedZoneCap - PickerLoadedZoneReserve - loaded
                                                               : 0u;
    unsigned count = k - PickerPreviewNext;
    if (count > PickerZoneRequestCap)
        count = PickerZoneRequestCap;
    // The zones that stay loaded (the mods' and codxe_ui) one per request, so the material planner learns each one's
    // cost from the pool use around it (at most six frames, once per launch).
    if (PickerPreviewNext < PickerPreviewFirst)
        count = 1u;
    if (count > room)
        count = room;
    if (!count)
    {
        // No room for more zones: the maps left over are listed with the neutral preview.
        DbgPrint("[codxe][IW5][CustomMaps] preview-zones left out=%u of %u first=%s loaded-zones=%u (limit %u, %u "
                 "kept for a map start)\n",
                 k - PickerPreviewNext, k, zones[PickerPreviewNext].name, static_cast<unsigned>(loaded),
                 PickerLoadedZoneCap, PickerLoadedZoneReserve);
        PickerPreviewNext = k;
        PickerPreviewIssued = true;
        PickerPreviewZonesSettled(k);
        return false;
    }
    // The memory before each zone CodXe loads for the launch (a mod, a weapon pack, codxe_ui): logged, and a pack
    // zone that does not fit is left out (its weapons are refused) instead of being loaded.
    unsigned zoneMemory = 0u;
    const bool zoneMemoryKnown = ::iw5::mp::WeaponPacksZoneMemoryFree(zoneMemory);
    if (PickerPreviewNext < PickerPreviewFirst)
    {
        PickerMemoryCounters pages = {};
        pages.length = sizeof(pages);
        MmQueryStatistics(&pages);
        DbgPrint("[codxe][IW5][CustomMaps] before zone %s: zone memory %s%u KB free, title pages %u, system pages %u\n",
                 zones[PickerPreviewNext].name, zoneMemoryKnown ? "" : "(unknown) ", zoneMemory / 1024u,
                 static_cast<unsigned>(pages.titleAvailablePages), static_cast<unsigned>(pages.systemAvailablePages));
        if (!::iw5::mp::WeaponPacksZoneAllowed(zones[PickerPreviewNext].name, zoneMemory, zoneMemoryKnown))
        {
            ++PickerPreviewNext;
            return true;
        }
    }
    // Larger asset pools before CodXe loads any zone of its own (once per launch; the database is idle here).
    ::iw5::mp::AssetPoolsExtend();
    const unsigned first = PickerPreviewNext;
    PickerPreviewNext += count;
    unsigned materialsBefore = 0u, materialsAfter = 0u, materialLimit = 0u;
    const bool countedBefore = ::iw5::mp::AssetPoolUsage(5u, materialsBefore, materialLimit);
    PickerMemoryCounters m = {};
    m.length = sizeof(m);
    MmQueryStatistics(&m);
    const DWORD before = m.titleAvailablePages;
    Word(PickerMenuPoolHeadAddress, headBefore);
    typedef void (*Load)(Zone12 *, unsigned, int);
    reinterpret_cast<Load>(0x821F30A8u)(zones + first, count, 1);
    MmQueryStatistics(&m);
    Word(PickerMenuPoolHeadAddress, headAfter);
    Word(PickerLoadedZoneCountAddress, loadedAfter);
    ::iw5::mp::AssetPoolUsage(5u, materialsAfter, materialLimit);
    // CodXe's resident material cost for the planner, measured at the next quiet frame (above): a zone before the
    // preview zones, or a batch of preview zones when they stay loaded for the launch (class 1), whose batches add up.
    if (countedBefore && first < PickerPreviewFirst && first < 16u && labels[first])
    {
        PickerPlannerLabel = labels[first], PickerPlannerBefore = materialsBefore, PickerPlannerAdd = false;
        PickerZoneMemoryBefore = zoneMemoryKnown ? zoneMemory : 0u;
    }
    else if (countedBefore && first >= PickerPreviewFirst && PickerPreviewClass != PickerFrontendZoneClass)
        PickerPlannerLabel = "preview zones", PickerPlannerBefore = materialsBefore, PickerPlannerAdd = true;
    DiagPrint("[codxe][IW5][CustomMaps] preview-zones requested=%u (%u..%u of %u) first=%s loaded-zones=%u/%u "
              "menu-pool-head=%08X/%08X title-pages=%u/%u materials=%u/%u of %u\n",
              count, first + 1u, first + count, k, zones[first].name, static_cast<unsigned>(loaded),
              static_cast<unsigned>(loadedAfter), static_cast<unsigned>(headBefore),
              static_cast<unsigned>(headAfter), static_cast<unsigned>(before),
              static_cast<unsigned>(m.titleAvailablePages), materialsBefore, materialsAfter, materialLimit);
    return true;
}
bool PickerSlotLoad[ScanCatalogCap];
bool PickerBuildCatalog()
{
    if (PickerCatalogBuilt)
        return true;
    // Materials are looked up only with the package loaded and the database idle.
    if (!PickerArtworkCompleted || PickerArtworkProviderGuard(0, 0u) != native_picker::UiReady)
        return false;
    // The folder was read by the usermaps module in its constructor; no file or heap use here.
    unsigned total = 0u, scanned = 0u;
    const ::iw5::mp::UsermapScanItem *const items = ::iw5::mp::UsermapsScanResult(scanned, total);
    if (scanned > ScanCatalogCap)
        scanned = ScanCatalogCap;
    if (PickerPreviewZonesPending(items, scanned))
        return false;
    ScanInput in[ScanCatalogCap];
    for (unsigned i = 0; i < scanned; ++i)
    {
        const ::iw5::mp::UsermapScanItem &t = items[i];
        ScanInput x = {t.zone, t.longname, t.description, t.mapimage, t.gametype, t.arena};
        in[i] = x;
    }
    const ScanCatalogOps ops = {0, PickerStockMapZone, PickerMaterialLoaded};
    unsigned refused = 0u;
    const char *const noPreview = PickerMaterialLoaded(0, PickerNoPreview) ? PickerNoPreview : PickerCatalogEmpty;
    const unsigned used = BuildScanCatalog(in, scanned, 0, noPreview, ops, PickerScanSlots, ScanCatalogCap, refused);
    // The modes offered are those the map.arena lists and the map's <zone>.modes manifest confirms (dm only
    // without a manifest).
    for (unsigned i = 0; i < used; ++i)
        for (unsigned k = 0; k < scanned; ++k)
            if (!_stricmp(items[k].zone, PickerScanSlots[i].zone)) // the slot holds the name in lower case
            {
                ScanFilterModes(PickerScanSlots[i], items[k].modesKnown ? items[k].modes : 0);
                break;
            }
    refused += total > scanned ? total - scanned : 0u;
    for (unsigned i = 0; i < used; ++i)
    {
        ScanSlot &slot = PickerScanSlots[i];
        native_picker::CatalogEntry &e = PickerCatalogEntries[i];
        // A longname key that a loaded zone translates gives the row its translated text; the name made from the
        // folder stays only for a key that is not loaded.
        if (slot.longnameKey[0])
        {
            struct LocalizeEntry
            {
                const char *value;
                const char *name;
            };
            const LocalizeEntry *le = static_cast<const LocalizeEntry *>(PickerOverrideFind(0, 0x19, slot.longnameKey));
            char text[48];
            if (le && le->value && le->name &&
                EqualString(reinterpret_cast<std::uint32_t>(le->name), slot.longnameKey,
                            std::strlen(slot.longnameKey) + 1u) &&
                ScanPlainText(le->value, text, sizeof(text)))
                ScanCopy(slot.title, sizeof(slot.title), text);
        }
        e.zone = slot.zone;
        e.label = slot.title[0] ? slot.title : slot.zone;
        e.description = slot.descriptionText[0] ? slot.descriptionText : PickerCatalogEmpty;
        e.thumbnail = slot.thumbnail;
        e.loadscreen = PickerCatalogEmpty;
        e.longnameKey = slot.longnameKey[0] ? slot.longnameKey : 0;
        e.descriptionKey = slot.descriptionKey[0] ? slot.descriptionKey : 0;
        e.stockZone = slot.stockZone;
        std::uint32_t fallback = 0u;
        if (!slot.thumbnail[0])
            Word(0x83CFFFA4u, fallback);
        PickerScanMaterials[i] =
            slot.thumbnail[0] ? (PickerMaterialLoaded(0, slot.thumbnail) ? PickerLastMaterial : 0u) : fallback;
        PickerLobbySources[i] = slot.preview;
        PickerLobbyMaterials[i] = slot.preview != ScanPreviewNone ? PickerScanMaterials[i] : 0u;
        DiagPrint("[codxe][IW5][CustomMaps] catalog-entry index=%u zone=%s title=\"%s\" longname=%s description=%s "
                 "preview=%s source=%s material=%08X arena=%u stock=%u dm=%u\n",
                 i, slot.zone, e.label, slot.longnameKey[0] ? slot.longnameKey : "-",
                 slot.descriptionKey[0] ? slot.descriptionKey : "-", slot.thumbnail[0] ? slot.thumbnail : "(default)",
                 ScanPreviewName(slot.preview), PickerScanMaterials[i], slot.arena ? 1u : 0u, slot.stockZone ? 1u : 0u,
                 slot.dm ? 1u : 0u);
    }
    PickerCatalogCount = used;
    PickerCatalogBuilt = true;
    PickerMaterialsKey = PickerZoneListKey();
    PickerMaterialsValid = true;
    for (unsigned i = 0; i < used; ++i)
    {
        PickerSlotLoad[i] = false;
        for (unsigned k = 0; k < scanned; ++k)
            if (!_stricmp(items[k].zone, PickerScanSlots[i].zone)) // the slot holds the name in lower case
            {
                PickerSlotLoad[i] = items[k].load;
                break;
            }
        if (!PickerSlotLoad[i] && !PickerScanSlots[i].stockZone)
        {
            // Listed, but its start is refused (PickerScannedPartyStart): the player is told once, at the menu.
            char text[64];
            _snprintf_s(text, sizeof(text), _TRUNCATE, "Custom map %s: missing %s_load.ff", PickerScanSlots[i].zone,
                        PickerScanSlots[i].zone);
            xbox::NoticeOnce(xbox::NOTICE_MAP, text);
        }
    }
    if (refused)
    {
        char text[96];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%u usermaps folders not listed (limit %u, names a-z 0-9 _)",
                    refused, ScanCatalogCap);
        PickerQueueNotice(text);
        xbox::NoticeOnce(xbox::NOTICE_MAP, text);
    }
    DbgPrint("[codxe][IW5][CustomMaps] catalog-scan folders=%u listed=%u refused=%u entries=%u cap=%u\n", total, used,
             refused, PickerCatalogCount, static_cast<unsigned>(ScanCatalogCap));
    return true;
}
// Frontend frames after the catalog is built (main thread). When the zone list is no longer the one the catalog's
// materials were resolved with (the preview zones were freed with ui_mp at a map load, or ui_mp was loaded again),
// the materials are dropped; freed preview zones are requested again (one call a frame, when the frontend is idle);
// then the materials are resolved again by name, as when the catalog was built.
unsigned PickerPreviewReloads = 0u;
void PickerPreviewMaintain()
{
    if (!StaticActive || !PickerCatalogBuilt)
        return;
    const std::uint32_t key = PickerZoneListKey();
    if (PickerMaterialsValid && key == PickerMaterialsKey)
        return;
    if (PickerMaterialsValid)
    {
        PickerMaterialsValid = false;
        for (unsigned i = 0; i < ScanCatalogCap; ++i)
            PickerScanMaterials[i] = PickerLobbyMaterials[i] = 0u;
        unsigned freed = 0u;
        if (PickerPreviewIssued && PickerPreviewClass == PickerFrontendZoneClass)
            for (unsigned i = 0; i < PickerPreviewResidentCount; ++i)
                if (!PickerZoneLoaded(PickerPreviewNames[PickerPreviewResident[i]]))
                    ++freed;
        if (freed)
        {
            // Every preview zone is requested again (one freed with ui_mp means all of them were).
            PickerPreviewIssued = false;
            PickerPreviewNext = PickerPreviewFirst;
            ++PickerPreviewReloads;
        }
        if (PickerPreviewReloads <= 64u)
            DbgPrint("[codxe][IW5][CustomMaps] zone list changed: catalog previews dropped%s\n",
                     freed ? ", preview zones freed with the frontend zones are loaded again" : "");
    }
    if (!PickerPreviewIssued)
    {
        unsigned total = 0u, scanned = 0u;
        const ::iw5::mp::UsermapScanItem *const items = ::iw5::mp::UsermapsScanResult(scanned, total);
        if (scanned > ScanCatalogCap)
            scanned = ScanCatalogCap;
        if (PickerPreviewZonesPending(items, scanned) || !PickerPreviewIssued)
            return;
    }
    if (PickerArtworkProviderGuard(0, 0u) != native_picker::UiReady)
        return;
    unsigned resolved = 0u;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
    {
        const ScanSlot &slot = PickerScanSlots[i];
        std::uint32_t fallback = 0u;
        if (!slot.thumbnail[0])
            Word(0x83CFFFA4u, fallback);
        PickerScanMaterials[i] =
            slot.thumbnail[0] ? (PickerMaterialLoaded(0, slot.thumbnail) ? PickerLastMaterial : 0u) : fallback;
        PickerLobbyMaterials[i] = slot.preview != ScanPreviewNone ? PickerScanMaterials[i] : 0u;
        resolved += slot.thumbnail[0] && PickerScanMaterials[i] ? 1u : 0u;
    }
    PickerMaterialsKey = PickerZoneListKey();
    PickerMaterialsValid = true;
    if (PickerPreviewReloads <= 64u)
        DbgPrint("[codxe][IW5][CustomMaps] catalog previews resolved again: %u of %u maps\n", resolved,
                 PickerCatalogCount);
}
// The page needs at least one map: with an empty usermaps folder the CUSTOM MAPS row is never installed.
bool PickerCatalogReadyForInstall()
{
    return (PickerCatalogBuilt || PickerBuildCatalog()) && PickerCatalogCount;
}
// The game loads its map table on first use (sub_822EA680, from the map feeders), which can be after the
// catalog is built, which would find the stock maps in no table. The stock flags are read again
// whenever the table's map count changes (checked every frontend frame, and before a scanned accept).
void PickerRefreshStockFlags()
{
    std::uint32_t count = 0;
    if (!PickerCatalogBuilt || !Word(0x836F1B64u, count) || !count || count > 128u || count == PickerStockTableCount)
        return;
    PickerStockTableCount = count;
    for (unsigned i = 0; i < PickerCatalogCount; ++i)
    {
        ScanSlot &slot = PickerScanSlots[i];
        ScanSetStock(slot, PickerStockMapZone(0, slot.zone));
        PickerCatalogEntries[i].stockZone = slot.stockZone;
        DiagPrint("[codxe][IW5][CustomMaps] catalog-stock index=%u zone=%s table-maps=%u stock=%u dm=%u\n", i,
                  slot.zone, count, slot.stockZone ? 1u : 0u, slot.dm ? 1u : 0u);
    }
}
unsigned PickerCatalogEntryCount()
{
    return PickerCatalogCount;
}
// A scanned map: the selection writes ui_gametype dm and ui_mapname <zone> and updates the party; the
// game's party start then starts it with its files from the usermaps folder.
unsigned PickerScanAcceptLines = 0u;
bool PickerScannedAcceptReady(const native_picker::CatalogScope &scope, unsigned index)
{
    PickerRefreshStockFlags();
    const ScanAccept route = RouteScanAccept(index, PickerCatalogCount, PickerScanSlots);
    unsigned step = 0u;
    if (route != ScanAcceptStockStart && route != ScanAcceptCustomStart)
        step = 1u;
    else if (!PickerCustomReady(0, native_picker::CategoryView()))
        step = 2u;
    else
    {
        native_picker::CatalogScope now = {};
        if (!PickerCatalogScope(0u, scope.listItem, now) || !PickerSameCatalogScope(scope, now))
            step = 3u;
        else if (!native_picker::SupportedSession(PickerSession()))
            step = 4u;
        else if (!PickerPartyRoute())
            step = 5u;
        else if (!PickerTop("iw5_custom_maps"))
            step = 6u;
    }
    if (step && PickerScanAcceptLines < 64u)
    {
        ++PickerScanAcceptLines;
        DbgPrint("[codxe][IW5][CustomMaps] scan-accept index=%u route=%s refused-step=%u\n", index,
                 ScanAcceptName(route), step);
    }
    return !step;
}
int PickerScannedAccepted = -1; // catalog index of the last scanned map accepted (-1: none)
unsigned PickerScanStartLines = 0u;
WCHAR PickerNotifyText[96];
void PickerNotify(const char *text)
{
    unsigned i = 0;
    for (; text[i] && i + 1u < sizeof(PickerNotifyText) / sizeof(PickerNotifyText[0]); ++i)
        PickerNotifyText[i] = static_cast<unsigned char>(text[i]);
    PickerNotifyText[i] = 0;
    XNotifyQueueUI(XNOTIFYUI_TYPE_EXCLAIM, XUSER_INDEX_ANY, XNOTIFY_SYSTEM, PickerNotifyText, 0);
}
// The party start of a catalog map outside the game's map table never goes to the game's own start, which
// hung on the loading screen (accepted or not): it is started through the custom start when its map.arena
// lists the lobby's mode, else refused before anything loads, with a message. 0 = not such a map.
// The gametype the party start really uses. The party start (0x821966D8, 0x82198110) sets g_gametype from
// 0x8218EBE0: the match rules' gametype when the lobby uses match rules (the TU24 private match: the GAME TYPE menu
// runs setMatchRulesData(gametype, ...)), else ui_gametype. ui_gametype is not used: the catalog accept may have set it
// to dm, so a lobby switched to TEAM DEATHMATCH would start a dm-only map in war and fall back to the menu.
const unsigned char PickerPartyGametypeWindow[64] = {
    0x7d, 0x88, 0x02, 0xa6, 0x91, 0x81, 0xff, 0xf8, 0x94, 0x21, 0xff, 0xa0, 0x48, 0x30, 0x78, 0x2d,
    0x81, 0x63, 0x00, 0x04, 0x2f, 0x0b, 0x00, 0x00, 0x41, 0x9a, 0x00, 0x1c, 0x80, 0x63, 0x00, 0x08,
    0x48, 0x30, 0x86, 0xa1, 0x38, 0x21, 0x00, 0x60, 0x81, 0x81, 0xff, 0xf8, 0x7d, 0x88, 0x03, 0xa6,
    0x4e, 0x80, 0x00, 0x20, 0x3d, 0x60, 0x83, 0x6e, 0x81, 0x6b, 0x5a, 0xcc, 0x80, 0x6b, 0x00, 0x08};
bool PickerPartyGametype(native_picker::StartString &mode)
{
    std::memset(&mode, 0, sizeof(mode));
    if (!Exact(0x8218EBE0u, PickerPartyGametypeWindow, sizeof(PickerPartyGametypeWindow)))
        return false;
    typedef const char *(*PartyGametype)(int);
    const std::uint32_t text = reinterpret_cast<std::uint32_t>(reinterpret_cast<PartyGametype>(0x8218EBE0u)(0));
    unsigned i = 0;
    for (; text && i + 1u < sizeof(mode.text) && i < 15u; ++i)
    {
        unsigned char c = 0;
        if (!Read(0, text + i, &c, 1u) || !c)
            break;
        mode.text[i] = static_cast<char>(c);
    }
    mode.text[i] = 0;
    return i != 0;
}
unsigned PickerScannedPartyStart(const char *map)
{
    if (!StaticActive || !PickerCatalogBuilt)
        return 0u;
    PickerRefreshStockFlags();
    native_picker::StartString mode = {};
    const bool known = PickerPartyGametype(mode) || PickerString("ui_gametype", 0x836E5ACCu, 15u, mode);
    unsigned index = 0u;
    unsigned decision = ScanPartyStart(map, known ? mode.text : 0, PickerCatalogCount, PickerScanSlots, index);
    if (!decision)
        return 0u;
    const bool missingLoad = decision == 1u && index < ScanCatalogCap && !PickerSlotLoad[index];
    if (missingLoad)
        decision = 2u;
    if (decision == 1u)
    {
        PickerCustomGameStarted = true;
        PickerClearDlcSearchTimer("party-start");
        strncpy_s(PickerStartMap, sizeof(PickerStartMap), map, _TRUNCATE);
        strncpy_s(ServerStartedZone, sizeof(ServerStartedZone), map, _TRUNCATE);
        strncpy_s(PickerStartMode, sizeof(PickerStartMode), known ? mode.text : "?", _TRUNCATE);
        PickerStartDeepest = 0u;
    } // a refusal loads nothing
    if (PickerScanStartLines < 32u)
    {
        ++PickerScanStartLines;
        DbgPrint("[codxe][IW5][CustomMaps] scan-start map=%s gametype=%s index=%u accepted=%d start=%u\n", map,
                 known ? mode.text : "?", index, PickerScannedAccepted, decision);
    }
    if (missingLoad)
    {
        char text[96];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%s: missing %s_load.ff", map, map);
        PickerQueueNotice(text);
        PickerNotify(text); // the start the player asked for is refused: told at once (run N3 showed nothing)
    }
    else if (decision == 2u)
    {
        char text[64];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%s: mode not supported (%s)", map,
                    PickerScanSlots[index].gametypes[0] ? PickerScanSlots[index].gametypes : "no map.arena");
        PickerNotify(text);
    }
    return decision;
}
// Global Thermonuclear War needs a nuke site (an entity with the targetname gtnw_zone) in the map's entities: its
// script cannot start a match without one. A map that starts through the game's own start (a stock or DLC map, also a
// catalog map that replaces one) has no map.arena to say which modes it supports, and the game's own map lists do
// not say it either, so the answer comes from the nuke site record (OverridesMapNukeSite): the file mapsites.txt,
// shipped with an entry for every stock map and editable, to which the overrides module adds a map that is not
// listed when its entities are read. A map the record holds with 0 is refused here, before anything loads, with a
// message, like a catalog map in a mode its map.arena does not list. A map the record does not hold yet starts;
// the overrides module ends that start when the entities turn out to have no nuke site, and the map is in the
// record from then on. Without the served gtnw script (the mode folder mods\gtnw is missing, its gtnw.gscbin was
// refused, or the overrides module is off) the mode is still listed, but the server would run Free-for-all for it
// (gtnw is not in its gametype list): such a start is refused here too, before anything loads, for every map,
// catalog maps included (PickerStartDecision asks this first). The lobby stays; another mode starts as usual.
unsigned PickerGtnwStartLines = 0u;
bool PickerGtnwMode()
{
    native_picker::StartString mode = {};
    return (PickerPartyGametype(mode) || PickerString("ui_gametype", 0x836E5ACCu, 15u, mode)) &&
           !std::strcmp(mode.text, "gtnw");
}
bool PickerGtnwUnavailable(const char *map)
{
    if (!StaticActive || !map || !map[0] || ::iw5::mp::OverridesGtnwScriptServed() || !PickerGtnwMode())
        return false;
    if (PickerGtnwStartLines < 32u)
    {
        ++PickerGtnwStartLines;
        DbgPrint("[codxe][IW5][CustomMaps] gtnw-start map=%s script=not served start=refused (the lobby stays; "
                 "nothing loads)\n",
                 map);
    }
    PickerNotify("Global Thermonuclear War: not available");
    return true;
}
bool PickerGtnwRefused(const char *map)
{
    if (!StaticActive || !map || !map[0] || !::iw5::mp::OverridesGtnwScriptServed() || !PickerGtnwMode())
        return false;
    const int site = ::iw5::mp::OverridesMapNukeSite(map);
    if (PickerGtnwStartLines < 32u)
    {
        ++PickerGtnwStartLines;
        DbgPrint("[codxe][IW5][CustomMaps] gtnw-start map=%s nuke-site=%s start=%s\n", map,
                 site > 0 ? "yes" : site == 0 ? "no" : "not known", site == 0 ? "refused" : "allowed");
    }
    if (site != 0)
        return false;
    PickerNotify(::iw5::mp::OverridesNoNukeSiteText());
    return true;
}
// The decision of every start: Global Thermonuclear War without its served script (any map), the material budget,
// the catalog's (PickerScannedPartyStart), then, for a map that goes to the game's own start, the nuke site check.
// 0 the game's own start, 1 the custom start, 2 refused: nothing loads.
// The name a player knows a map by: the catalog row's title for a catalog map, else the translated longname of the
// game's map table entry (0x836EE5B0: count at +0x35B4, entries of 0xA78 bytes from 0x836F1B68: longname key +0,
// 32 bytes; map name +0x20, 16 bytes; filled from the .arena files by 0x822EA680), else the map's own name.
void PickerMapDisplayName(const char *map, char *out, std::size_t capacity)
{
    strncpy_s(out, capacity, map, _TRUNCATE);
    for (unsigned i = 0; PickerCatalogBuilt && i < PickerCatalogCount && i < ScanCatalogCap; ++i)
        if (!_stricmp(PickerScanSlots[i].zone, map))
        {
            if (PickerCatalogEntries[i].label && PickerCatalogEntries[i].label[0])
                strncpy_s(out, capacity, PickerCatalogEntries[i].label, _TRUNCATE);
            return;
        }
    std::uint32_t count = 0u;
    if (!Word(0x836F1B64u, count) || count > 256u)
        return;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const std::uint32_t entry = 0x836F1B68u + i * 0xA78u;
        char name[17] = {}, key[33] = {};
        if (!Read(0, entry + 0x20u, reinterpret_cast<unsigned char *>(name), 16u) || _stricmp(name, map))
            continue;
        if (!Read(0, entry, reinterpret_cast<unsigned char *>(key), 32u) || !key[0])
            return;
        struct LocalizeEntry
        {
            const char *value;
            const char *name;
        };
        const LocalizeEntry *le = static_cast<const LocalizeEntry *>(PickerOverrideFind(0, 0x19, key));
        char text[48];
        if (le && le->value && le->name &&
            EqualString(reinterpret_cast<std::uint32_t>(le->name), key, std::strlen(key) + 1u) &&
            ScanPlainText(le->value, text, sizeof(text)) && text[0])
            strncpy_s(out, capacity, text, _TRUNCATE);
        return;
    }
}
// The material budget (cx_material_planner): a start whose map, with this launch's CodXe zones, would need more
// materials than the pool or the renderer's sort holds is refused before anything loads, with a message naming the
// map and the numbers, instead of the game's error during the load. A map the planner has not seen loading starts.
bool PickerMaterialRefused(const char *map)
{
    if (!map || !map[0])
        return false;
    ::iw5::mp::MaterialPrediction p = {};
    if (!::iw5::mp::MaterialPlannerPredict(map, p) || !p.over)
        return false;
    char name[48], text[96];
    PickerMapDisplayName(map, name, sizeof(name));
    ::iw5::mp::MaterialPlannerRefusalText(name, p, text, sizeof(text));
    DbgPrint("[codxe][IW5][CustomMaps] material-start map=%s refused: %s\n", map, text);
    PickerNotify(text);
    return true;
}
unsigned PickerStartDecision(const char *map)
{
    if (PickerGtnwUnavailable(map))
        return 2u;
    if (PickerMaterialRefused(map))
        return 2u;
    const unsigned decision = PickerScannedPartyStart(map);
    if (decision)
        return decision;
    return PickerGtnwRefused(map) ? 2u : 0u;
}
// A scanned accept sets ui_gametype to the first gametype the map.arena lists and ui_mapname to the zone,
// updates the party and closes the page. Every refusal names its step. If the script ran but the map name did
// not stick, the previous map and mode are put back, so a refused accept never leaves the custom map selected.
// steps: 7 zone, 8 previous values unreadable, 9 script, 10 party route, 11 map name not set.
// The mode and the page close are reported, not required: the party start refuses an unsupported mode.
bool PickerScannedAccept(const native_picker::CatalogScope &scope, unsigned index)
{
    if (!PickerScannedAcceptReady(scope, index) || InterlockedCompareExchange(&PickerSelectionBusy, 1, 0) != 0)
        return false;
    const ScanSlot &slot = PickerScanSlots[index];
    unsigned step = 0u;
    bool closed = false;
    char gametype[16];
    ScanFirstGametype(slot, gametype, sizeof(gametype));
    native_picker::StartString oldMap = {}, oldMode = {}, map = {}, mode = {};
    if (!ScanZoneShaped(slot.zone))
        step = 7u;
    else if (!PickerString("ui_mapname", 0x836E5A18u, 63u, oldMap) ||
             !PickerString("ui_gametype", 0x836E5ACCu, 15u, oldMode))
        step = 8u;
    else
    {
        char script[160];
        _snprintf_s(script, sizeof(script), _TRUNCATE,
                    "\"setdvar\" \"ui_gametype\" \"%s\" ; \"setdvar\" \"ui_mapname\" \"%s\" ; \"execnow\" "
                    "\"xupdatepartystate\" ;",
                    gametype, slot.zone);
        if (!PickerRunFixedScript(script))
            step = 9u;
        else if (!PickerPartyRoute())
            step = 10u;
        else if (!PickerString("ui_mapname", 0x836E5A18u, 63u, map) || std::strcmp(map.text, slot.zone))
            step = 11u;
        if (step >= 10u)
        {
            _snprintf_s(script, sizeof(script), _TRUNCATE,
                        "\"setdvar\" \"ui_gametype\" \"%s\" ; \"setdvar\" \"ui_mapname\" \"%s\" ; \"execnow\" "
                        "\"xupdatepartystate\" ;",
                        oldMode.text, oldMap.text);
            PickerRunFixedScript(script);
        }
        if (!step)
        {
            PickerString("ui_gametype", 0x836E5ACCu, 15u, mode);
            closed = PickerCloseChildAndParent();
            PickerScannedAccepted = static_cast<int>(index);
        }
    }
    InterlockedExchange(&PickerSelectionBusy, 0);
    if (PickerScanAcceptLines < 64u)
    {
        ++PickerScanAcceptLines;
        DiagPrint(
            "[codxe][IW5][CustomMaps] scan-accept index=%u zone=%s route=%s accepted=%u step=%u mode=%s/%s closed=%u\n",
            index, slot.zone, ScanAcceptName(RouteScanAccept(index, PickerCatalogCount, PickerScanSlots)),
            step ? 0u : 1u, step, gametype, mode.text[0] ? mode.text : "-", closed ? 1u : 0u);
    }
    return !step;
}
// Load summary, "Custom Maps: N | Mod: <active mod, only when one is active> | Custom Files: M | K warnings"
// (the warnings part only when there are some), the one CoD Xe popup of a launch, from the game's own frame thread (a
// title thread with its full runtime state), after activation with the page installed. CoD Xe's own popup
// waits for the title to run; the sign-in popups come up around frame
// 608; XNotifyQueueUI returns nothing to check. One post, at least 10 s after the first frontend
// frame, once the frontend has stayed on the same menu (top and depth) for 3 s, the system UI is not active
// (XamIsUIActive) and no system or Live notification came in the last 5 s. The log line gives the delay for measuring.
const unsigned PickerLoadSummaryPosts = 1u;
bool PickerLoadSummaryDone = false;
DWORD PickerLoadSummaryFirst = 0, PickerLoadSummaryLastPost = 0, PickerLoadSummaryIdleSince = 0;
unsigned PickerLoadSummaryPosted = 0u;
std::uint32_t PickerLoadSummaryIdleTop = 0u, PickerLoadSummaryIdleDepth = 0u;
WCHAR PickerLoadSummaryText[96];
WCHAR PickerLoadSummaryModText[64]; // the second notification; its own buffer, as the system may read it later
HANDLE PickerSystemListener = 0;
DWORD PickerSystemNoticeLast = 0, PickerSystemNoticeId = 0;
unsigned PickerSystemNoticeCount = 0u, PickerSystemNoticeLines = 0u, PickerLoadSummaryWaitLines = 0u;
void PickerWatchSystemNotices(DWORD now)
{
    if (!PickerSystemListener)
    {
        PickerSystemListener = XNotifyCreateListener(XNOTIFY_SYSTEM | XNOTIFY_LIVE);
        if (!PickerSystemListener)
            PickerSystemListener = INVALID_HANDLE_VALUE;
        DiagPrint("[codxe][IW5][CustomMaps] system notice listener=%u\n",
                 PickerSystemListener != INVALID_HANDLE_VALUE ? 1u : 0u);
    }
    if (PickerSystemListener == INVALID_HANDLE_VALUE)
        return;
    DWORD id = 0;
    ULONG_PTR param = 0;
    while (XNotifyGetNext(PickerSystemListener, 0, &id, &param))
    {
        PickerSystemNoticeLast = now ? now : 1u;
        PickerSystemNoticeId = id;
        ++PickerSystemNoticeCount;
        if (PickerSystemNoticeLines < 24u)
        {
            ++PickerSystemNoticeLines;
            DiagPrint("[codxe][IW5][CustomMaps] system notice id=%08X param=%08X frame=%u\n", id,
                     static_cast<unsigned>(param), ServerFrameOrdinal);
        }
    }
}
void PickerLoadSummary()
{
    if (PickerLoadSummaryDone)
        return;
    const DWORD now = GetTickCount();
    if (!PickerLoadSummaryFirst)
    {
        PickerLoadSummaryFirst = now ? now : 1u;
        return;
    }
    PickerWatchSystemNotices(now);
    const FrontendState front = Frontend();
    if (front.code != FrontendQuiet)
    {
        PickerLoadSummaryIdleSince = 0u;
        return;
    }
    if (!PickerLoadSummaryIdleSince || front.top != PickerLoadSummaryIdleTop ||
        front.depth != PickerLoadSummaryIdleDepth)
    {
        PickerLoadSummaryIdleSince = now ? now : 1u; // a menu opened or closed: idle again from now
        PickerLoadSummaryIdleTop = front.top;
        PickerLoadSummaryIdleDepth = front.depth;
    }
    if (now - PickerLoadSummaryFirst < 10000u || now - PickerLoadSummaryIdleSince < 3000u || !StaticActive ||
        !PickerInstalled || (PickerLoadSummaryPosted && now - PickerLoadSummaryLastPost < 20000u))
        return;
    const bool uiActive = XamIsUIActive() != FALSE;
    const bool recentNotice = PickerSystemNoticeLast && now - PickerSystemNoticeLast < 5000u;
    if (uiActive || recentNotice)
    {
        if (PickerLoadSummaryWaitLines < 8u)
        {
            ++PickerLoadSummaryWaitLines;
            DiagPrint("[codxe][IW5][CustomMaps] load-summary waits ui-active=%u last-notice=%08X age=%u frame=%u\n",
                     uiActive ? 1u : 0u, PickerSystemNoticeId,
                     PickerSystemNoticeLast ? now - PickerSystemNoticeLast : 0u, ServerFrameOrdinal);
        }
        return;
    }
    ++PickerLoadSummaryPosted;
    PickerLoadSummaryLastPost = now ? now : 1u;
    PickerLoadSummaryIdleSince = 0u;
    if (PickerLoadSummaryPosted >= PickerLoadSummaryPosts)
    {
        PickerLoadSummaryDone = true;
        if (PickerSystemListener && PickerSystemListener != INVALID_HANDLE_VALUE)
            CloseHandle(PickerSystemListener);
        PickerSystemListener = INVALID_HANDLE_VALUE;
    }
    unsigned maps = 0, files = 0;
    ::iw5::mp::CountUsermapsFolder(maps, files);
    files += ::iw5::mp::OverridesFileCount();
    const bool show = maps || files;
    if (show)
    {
        // A notification shows about 35 characters on its line, so the counts and the mod name go out as two
        // notifications: "Custom Maps: 16 | Custom Files: 9" and "Mod: <name>" (with the warning count).
        char mod[32]; // the name as shown: 31 characters at most (the folder name limit)
        ::iw5::mp::overrides_format::ShortModName(::iw5::mp::OverridesModName(), mod, 31u);
        char text[96], modText[64], warnings[24];
        warnings[0] = 0;
        if (PickerWarningCount)
            _snprintf_s(warnings, sizeof(warnings), _TRUNCATE, " | %u warning%s", PickerWarningCount,
                        PickerWarningCount == 1u ? "" : "s");
        if (mod[0])
        {
            _snprintf_s(text, sizeof(text), _TRUNCATE, "Custom Maps: %u | Custom Files: %u", maps, files);
            _snprintf_s(modText, sizeof(modText), _TRUNCATE, "Mod: %s%s", mod, warnings);
        }
        else
        {
            _snprintf_s(text, sizeof(text), _TRUNCATE, "Custom Maps: %u | Custom Files: %u%s", maps, files, warnings);
            modText[0] = 0;
        }
        unsigned i = 0;
        for (; text[i] && i + 1u < sizeof(PickerLoadSummaryText) / sizeof(PickerLoadSummaryText[0]); ++i)
            PickerLoadSummaryText[i] = static_cast<unsigned char>(text[i]);
        PickerLoadSummaryText[i] = 0;
        XNotifyQueueUI(XNOTIFYUI_TYPE_EXCLAIM, XUSER_INDEX_ANY, XNOTIFY_SYSTEM, PickerLoadSummaryText, 0);
        if (modText[0])
        {
            unsigned j = 0;
            for (; modText[j] && j + 1u < sizeof(PickerLoadSummaryModText) / sizeof(PickerLoadSummaryModText[0]); ++j)
                PickerLoadSummaryModText[j] = static_cast<unsigned char>(modText[j]);
            PickerLoadSummaryModText[j] = 0;
            XNotifyQueueUI(XNOTIFYUI_TYPE_EXCLAIM, XUSER_INDEX_ANY, XNOTIFY_SYSTEM, PickerLoadSummaryModText, 0);
        }
        PickerNoticeLast = now ? now : 1u;
    }
    DbgPrint("[codxe][IW5][CustomMaps] load-summary post=%u maps=%u files=%u warnings=%u notify=%u ms-after-first=%u "
             "thread=%08X frame=%u top=%s depth=%u ui-active=0 system-notices=%u last-notice=%08X age=%u\n",
             PickerLoadSummaryPosted, maps, files, PickerWarningCount, show ? 1u : 0u, now - PickerLoadSummaryFirst,
             GetCurrentThreadId(), ServerFrameOrdinal, front.name[0] ? front.name : "-", front.depth,
             PickerSystemNoticeCount, PickerSystemNoticeId, PickerSystemNoticeLast ? now - PickerSystemNoticeLast : 0u);
}
// Short reasons a custom map cannot be listed or loaded. They are counted for the load summary and the
// footer ticker and written to the log; none gets a popup of its own (one popup per launch). A refusal of a
// start the player asked for (mode not supported) still tells the player at once (PickerNotify).
void PickerQueueNotice(const char *text)
{
    if (!text)
        return;
    ++PickerWarningCount;
    DbgPrint("[codxe][IW5][CustomMaps] warning %u: %s\n", PickerWarningCount, text);
}
void PickerServiceNotices()
{
    char text[96];
    while (::iw5::mp::UsermapsTakeNotice(text, sizeof(text)))
        PickerQueueNotice(text);
}
// A map package must not replace the game's arena map lists (mp/basemaps.arena): they differ with the DLC a
// player owns. Every stock map _load zone ships the 2d technique set, so that is not a fault and is not checked.
// The usermaps module keeps the game's .arena rawfiles and fonts when a usermap zone registers its own (usermaps.cpp,
// the asset registration hook). This is the backstop for a launch where that hook is not placed: the arena list is
// looked up at the frontend and again in a game the custom start launched; a change means that map's zones replaced
// it, and the player is told which map does it (the rule is in docs/usermaps.md).
void PickerGlobalSnapshot()
{
    if (!PickerGlobalArena)
        PickerGlobalArena = reinterpret_cast<std::uint32_t>(PickerOverrideFind(0, 0x24, "mp/basemaps.arena"));
}
void PickerGlobalCheck()
{
    if (PickerGlobalChecked || !PickerCustomGameStarted || ++PickerGameFrames < 300u)
        return;
    const std::uint32_t arena = reinterpret_cast<std::uint32_t>(PickerOverrideFind(0, 0x24, "mp/basemaps.arena"));
    if (!arena)
        return; // database busy: try again on a later frame
    PickerGlobalChecked = true;
    if (!PickerGlobalArena || arena == PickerGlobalArena)
        return;
    native_picker::StartString map = {};
    if (!PickerString("ui_mapname", 0x836E5A18u, 63u, map))
        strncpy_s(map.text, sizeof(map.text), "this map", _TRUNCATE);
    char text[96];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%s replaces mp/basemaps.arena", map.text);
    PickerQueueNotice(text);
}
void PickerClearDlcSearchTimer(const char *where)
{
    std::uint32_t value = 0;
    if (!Exact(0x82199068u, PickerDlcTimerReader, sizeof(PickerDlcTimerReader)) || !Word(0x8272C284u, value) || !value)
        return;
    *reinterpret_cast<volatile std::uint32_t *>(0x8272C284u) = 0u;
    __sync();
    if (PickerDlcTimerLines < 32u)
    {
        ++PickerDlcTimerLines;
        DiagPrint("[codxe][IW5][CustomMaps] dlc-search-timer cleared where=%s deadline=%08X frame=%u\n", where, value,
                 ServerFrameOrdinal);
    }
}
} // namespace
// The lobby's map preview (sub_822ECF08 with the lobby map index, dvar 0x836E5AF4, from the lobby owner-draw
// sub_822F23C0): the game takes it from its map table record (+0x50, mapimage). A catalog map outside that
// table has no record, so for it the preview resolved by the map's own name is answered (none: no material).
// Everything else goes to the game.
unsigned PickerLobbyLines = 0u;
int StandaloneLobbyMapMaterial(int index)
{
    if (StaticActive && PickerCatalogBuilt)
    {
        std::uint32_t dvar = 0, value = 0, lobby = 0;
        char name[32] = {0};
        if (Word(0x836E5A18u, dvar) && dvar && Word(dvar + 8u, value) && value)
        {
            for (unsigned i = 0; i < 31u; ++i)
            {
                unsigned char c = 0;
                if (!Read(0, value + i, &c, 1u) || !c)
                    break;
                name[i] = static_cast<char>(c);
            }
        }
        unsigned entry = ~0u;
        for (unsigned i = 0; name[0] && i < PickerCatalogCount && i < ScanCatalogCap; ++i)
            if (!PickerCatalogEntries[i].stockZone && !std::strcmp(name, PickerCatalogEntries[i].zone))
                entry = i;
        std::uint32_t lobbyDvar = 0;
        const bool lobbyRead = Word(0x836E5AF4u, lobbyDvar) && lobbyDvar && Word(lobbyDvar + 8u, lobby);
        if (LobbyCustomPreview(entry != ~0u && lobbyRead, entry != ~0u, index, static_cast<int>(lobby)))
        {
            if (PickerLobbyLines < 16u)
            {
                ++PickerLobbyLines;
                DiagPrint("[codxe][IW5][CustomMaps] lobby-preview map=%s index=%d source=%s material=%08X\n", name,
                         index, ScanPreviewName(PickerLobbySources[entry]), PickerLobbyMaterials[entry]);
            }
            // A material of a preview zone freed since it was resolved is none until it is resolved again.
            return PickerMaterialsCurrent() ? static_cast<int>(PickerLobbyMaterials[entry]) : 0;
        }
    }
    return LobbyMapMaterialOriginal(index);
}
// The lobby background ("<map image>_vote"): a catalog map outside the map table answers its own preview_<zone>.
const char *StandaloneMapImageByName(const char *name)
{
    if (StaticActive && PickerCatalogBuilt && PickerMapRowBindings())
    {
        const char *image = ScanLobbyImage(name, PickerCatalogCount, PickerScanSlots);
        if (image)
        {
            if (PickerLobbyLines < 16u)
            {
                ++PickerLobbyLines;
                DiagPrint("[codxe][IW5][CustomMaps] lobby-image map=%s as=%s\n", name, image);
            }
            return image;
        }
    }
    return MapImageByNameOriginal(name);
}
// The map's display name (getmapname, 0x822F2580: the loading screen, the scoreboard and the pause menu). The game
// looks the name up only in its map table (0x836F1B68, map name at +0x20) and, when it is not there, gives back the
// name it was called with. For a catalog map outside the table the name is then the map's longname, translated when
// its key is loaded (a localize entry, type 0x19, through the checked lookup, only on the frame owner's thread), else
// the catalog row's title. Any other name keeps the game's answer. <stock> is the game's answer for <map>.
char PickerMapDisplayText[64];
const char *StandaloneMapDisplayName(const char *map, const char *stock)
{
    if (!map || stock != map || !StaticActive || !PickerCatalogBuilt)
        return stock;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
    {
        const ScanSlot &slot = PickerScanSlots[i];
        if (slot.stockZone || _stricmp(slot.zone, map))
            continue;
        if (slot.longnameKey[0] && ServerOwner(0))
        {
            struct LocalizeEntry
            {
                const char *value;
                const char *name;
            };
            const LocalizeEntry *le = static_cast<const LocalizeEntry *>(PickerOverrideFind(0, 0x19, slot.longnameKey));
            char text[48];
            if (le && le->value && le->name &&
                EqualString(reinterpret_cast<std::uint32_t>(le->name), slot.longnameKey,
                            std::strlen(slot.longnameKey) + 1u) &&
                ScanPlainText(le->value, text, sizeof(text)) && text[0])
            {
                strncpy_s(PickerMapDisplayText, sizeof(PickerMapDisplayText), text, _TRUNCATE);
                return PickerMapDisplayText;
            }
        }
        const char *label = PickerCatalogEntries[i].label;
        if (!label || !label[0])
            return stock;
        strncpy_s(PickerMapDisplayText, sizeof(PickerMapDisplayText), label, _TRUNCATE);
        return PickerMapDisplayText;
    }
    return stock;
}
// Row arithmetic: custom_row.h (free of console types, so it also compiles for a desktop host).
int StandaloneMapCount()
{
    return CustomRowCount(MapCountOriginal(), PickerCustomRowActive());
}
// The custom row is handed on as CustomRowNoMap (-1). The stock routine only compares its argument with a counter
// that starts at 0 or 1 while it walks the map table by its own index, so -1 matches no map, nothing is read by it
// and the answer is 0, the routine's own answer for a row without a map.
int StandaloneMapRow(int row)
{
    return MapRowOriginal(CustomRowStockRow(row, row >= CustomRowIndex && PickerCustomRowActive()));
}
// A catalog map that is not in the game's map table (a usermap that does not replace a stock zone).
bool PickerCustomCatalogMap(std::uint32_t p)
{
    if (!p || !PickerCatalogBuilt)
        return false;
    char name[64];
    unsigned n = 0;
    for (; n < 63u; ++n)
    {
        unsigned char c = 0;
        if (!Read(0, p + n, &c, 1u))
            return false;
        name[n] = static_cast<char>(c);
        if (!c)
            break;
    }
    if (n >= 63u)
        return false;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
        if (!PickerScanSlots[i].stockZone && !std::strcmp(PickerScanSlots[i].zone, name))
            return true;
    return false;
}
int StandaloneMapRowByName(const char *name)
{
    const int row = MapRowByNameOriginal(name);
    if (!PickerCustomRowActive())
        return row;
    const std::uint32_t p = reinterpret_cast<std::uint32_t>(name);
    const bool custom =
        p && (EqualString(p, "iw5_custom_maps", sizeof("iw5_custom_maps")) || PickerCustomCatalogMap(p));
    return CustomRowFromStock(row, custom, true);
}
const char *StandaloneCategoryMapName(int row)
{
    // The custom row has no stock map (row to map gives CustomRowNoMap), so it is always answered here.
    const bool customRow = row == CustomRowIndex && PickerCustomRowActive();
    const char *v = customRow        ? "iw5_custom_maps"
                    : PickerCategory ? PickerCategory->MapName(row)
                                     : PickerOriginalName(0, row);
    static bool first = true;
    if (first)
    {
        first = false;
        DiagPrint("[codxe][IW5][CustomMaps] trace=category-map-name first row=%d category=%u result=%s\n", row,
                 PickerCategory ? 1u : 0u, v ? v : "(null)");
    }
    if (v && !std::strcmp(v, "iw5_custom_maps"))
        PickerTrace(20u, "category-sentinel-row", 1u, static_cast<std::uint32_t>(row), 0u);
    if (row == 1)
    {
        // Why row 1 is or is not the CUSTOM MAPS row: code 0 = it is; 1..15 = the paint capture check that refused
        // (a top byte = route); 100..102 identity or unstable capture; 150 picker not installed; 200 = capture passed
        // but the slot is not synthetic (a: bit 16 subscriber content, bit 17 DLC list shown, bit 18 count
        // qualified; low word = visible rows). b = registry count << 16 | menu stack depth.
        const patchruntime::patched_paint::PatchedPaintDiag &d = patchruntime::patched_paint::PaintDiag();
        const bool sentinel = v && !std::strcmp(v, "iw5_custom_maps");
        PickerTrace(21u, "category-row", sentinel ? 0u : (d.stage ? d.stage : 200u),
                    (d.route << 24) | (d.flags << 16) | (d.visible & 0xffffu),
                    (d.registryCount << 16) | (d.stackCount & 0xffffu));
        static bool counted = false;
        if (!counted)
        {
            counted = true;
            PickerMemoryCounters m = {};
            m.length = sizeof(m);
            MmQueryStatistics(&m);
            DiagPrint(
                "[codxe][IW5][CustomMaps] step=memory-at-map-list title-available-pages=%u system-available-pages=%u\n",
                static_cast<unsigned>(m.titleAvailablePages), static_cast<unsigned>(m.systemAvailablePages));
        }
    }
    return v;
}
const char *StandaloneCategoryMapText(unsigned client, std::uint32_t arg4, int row, int column, std::uint32_t arg7)
{
    const bool customRow = !client && row == CustomRowIndex && PickerCustomRowActive();
    const char *v = customRow        ? (column == 0 ? "^5Custom Maps" : "")
                    : PickerCategory ? PickerCategory->MapText(client, arg4, row, column, arg7)
                                     : PickerOriginalText(0, client, arg4, row, column, arg7);
    static bool first = true;
    if (first)
    {
        first = false;
        DiagPrint("[codxe][IW5][CustomMaps] trace=category-map-text first client=%u row=%d column=%d result=%s\n",
                 client, row, column, v ? v : "(null)");
    }
    return v;
}
const char *StandaloneCategoryMapInfo(const char *column, const char *map)
{
    const char *v = PickerCatalogPresentationInfo(column, map);
    {
        static bool first = true;
        if (first)
        {
            first = false;
            DiagPrint(
                "[codxe][IW5][CustomMaps] trace=category-map-info first column=%s map=%s result=%s installed=%u\n",
                     column ? column : "(null)", map ? map : "(null)", v ? v : "(null)", PickerInstalled ? 1u : 0u);
        }
    }
    // [0] calls, [1] sentinel mapimage calls, [2] null, [3] empty, [4] nonempty, [5] packed first bytes of the
    // last nonempty sentinel mapimage answer.
    ++LoaderMapInfoDiag[0];
    if (column && map && !std::strcmp(column, "mapimage") && !std::strcmp(map, "iw5_custom_maps"))
    {
        ++LoaderMapInfoDiag[1];
        if (!v)
            ++LoaderMapInfoDiag[2];
        else if (!*v)
            ++LoaderMapInfoDiag[3];
        else
        {
            ++LoaderMapInfoDiag[4];
            unsigned packed = 0;
            for (unsigned i = 0; i < 4u && v[i]; ++i)
                packed = (packed << 8) | static_cast<unsigned char>(v[i]);
            LoaderMapInfoDiag[5] = packed;
        }
    }
    if (!v || *v || PickerCatalogAnswered || !column || !map || !PickerInstalled || std::strcmp(map, "iw5_custom_maps"))
        return v; // real answers pass through
    // Hover text for the row. See PickerHoverFallbackText for why the validator must know these.
    if (!std::strcmp(column, "longname"))
        return PickerHoverLongname;
    if (!std::strcmp(column, "description"))
        return PickerHoverDescription;
    return v; // mapimage: deployed 1387 standalone fill
}
#include "catalog/catalog_exports.inc.h"
#endif
} // namespace iw5_normal_file
#endif
