#include "loader_gate_xenon.h"
#if defined(_XBOX)
#include <xtl.h>
#include <rtcapi.h>
#include <ppcintrinsics.h>
#pragma warning(push)
#pragma warning(disable : 4201)
#include "xkelib.h"
#pragma warning(pop)
extern "C" NTSYSAPI BOOL NTAPI MmIsAddressValid(IN PVOID Address);
#include "file_adapter.h"
#include "../hooks/entry_count.h"
#include "binding_check.h"
#include "../server/server_record.h"
#include "load_dispatch.h"
#include "../server/zone_pair_counters.h"
#include "../menu/ui_adapter.h"
#include "../artwork/artwork_request.h"
namespace iw5
{
namespace mp
{
namespace tu24
{
bool NormalFileSubstitutionsInactive();
}
} // namespace mp
} // namespace iw5
// Usermaps module: sets up the decoder for an unsigned fastfile it redirected; false for any other file.
namespace iw5
{
namespace mp
{
bool UsermapsBeginFastfileRead(int isSigned);
}
} // namespace iw5
#include "../hooks/resident_state.h"
namespace iw5_normal_file
{
namespace
{
NativeDispatch Policy;
FrontendArtworkTransport FrontendTransport("iw5_custom_maps_ui");
ManifestEntry FrontendPairBinding[2] = {};
bool FrontendPairBound = false;
bool FrontendQuiescent();
iw5_native_guard::InstalledHooks Hooks = {};
volatile LONG ScopeOwner = 0, HeaderEntry = 0, EntryThread = 0, HeaderCalls = 0, AuthCalls = 0;
volatile LONG AdmissionLock = 0;
// Only short private-state snapshots/publications hold this lock. Native calls,
// host attestation, original hooks and hash/event operations run after release.
class AdmissionScope
{
  public:
    explicit AdmissionScope(bool wait) : locked_(false)
    {
        for (;;)
        {
            locked_ = InterlockedCompareExchange(&AdmissionLock, 1, 0) == 0;
            if (locked_)
            {
                __sync();
                return;
            }
            if (!wait)
                return;
            Sleep(1u);
        }
    }
    ~AdmissionScope()
    {
        if (locked_)
        {
            __sync();
            InterlockedExchange(&AdmissionLock, 0);
        }
    }
    bool locked() const
    {
        return locked_;
    }

  private:
    bool locked_;
    AdmissionScope(const AdmissionScope &);
    AdmissionScope &operator=(const AdmissionScope &);
};
bool NativeCallsQuiescent()
{
    const bool idle = !InterlockedCompareExchange(&HeaderCalls, 0, 0) &&
                      !InterlockedCompareExchange(&AuthCalls, 0, 0) &&
                      !InterlockedCompareExchange(&HeaderEntry, 0, 0) && !InterlockedCompareExchange(&ScopeOwner, 0, 0);
    if (idle)
        __sync();
    return idle;
}
bool CallsQuiescent()
{
    return NativeCallsQuiescent() && FrontendQuiescent();
}
void RegisterCall(volatile LONG *calls)
{
    // Count before waiting: release/disable cannot overlook a queued wrapper.
    InterlockedIncrement(calls);
    {
        AdmissionScope admission(true);
    }
}
bool ArmedOnce = false, HooksRetired = false, NativeRearmClaimed = false;
bool StaticForwardingBound = false;
bool SameHooks(const iw5_native_guard::InstalledHooks &a, const iw5_native_guard::InstalledHooks &b)
{
    return a.moduleBegin == b.moduleBegin && a.moduleBytes == b.moduleBytes && a.headerHook == b.headerHook &&
           a.authHook == b.authHook && a.headerTrampoline == b.headerTrampoline && a.authTrampoline == b.authTrampoline;
}
volatile LONG ObservedTargetHeaders = 0, ObservedReadFailure = 0;
// Actual64 cumulative owned count: wrapper admission excludes snapshots while mutating.
std::uint64_t ObservedOwnedGenerations = 0;
char ObservedTargetName[64] = {};
volatile LONG ShutdownRequested = 0;
bool PolicyGate(void *, NativeOperation op, std::uint32_t h)
{
    return Policy.Gate(static_cast<unsigned>(op), h);
}
NativeGate RequestGate = {0, PolicyGate};
NativeHashRequest Request(RequestGate); // resident for full controlled title life
bool Read(void *, std::uint32_t address, unsigned char *out, std::size_t n)
{
    if (!out || !n || n > 0xFFFFFFFFu || address > 0xFFFFFFFFu - static_cast<std::uint32_t>(n - 1u))
        return false;
    for (std::size_t i = 0; i < n; ++i)
        if (!MmIsAddressValid(reinterpret_cast<void *>(address + static_cast<std::uint32_t>(i))))
            return false;
    const volatile unsigned char *p = reinterpret_cast<const volatile unsigned char *>(address);
    for (std::size_t i = 0; i < n; ++i)
        out[i] = p[i];
    return true;
}
bool Identity(void *, std::uint32_t &title, std::uint32_t &stamp)
{
    title = XamGetCurrentTitleId();
    stamp = 0;
    const HMODULE module = GetModuleHandle(0);
    if (!module)
        return false;
    const std::uint32_t base = reinterpret_cast<std::uint32_t>(module);
    unsigned char b[4];
    if (base > 0xFFFFFFFFu - 0x50u || !Read(0, base + 0x50u, b, 4u))
        return false;
    stamp = Be32(b);
    return true;
}
std::uint32_t Thread(void *)
{
    return GetCurrentThreadId();
}
bool TryOwner(void *)
{
    return InterlockedCompareExchange(&ScopeOwner, 1, 0) == 0;
}
void ReleaseOwner(void *)
{
    InterlockedExchange(&ScopeOwner, 0);
}
bool Inactive(void *)
{
    return iw5::mp::tu24::NormalFileSubstitutionsInactive();
}
struct ImportSnapshot
{
    bool accepted;
};
bool Binding(void *p, std::uint32_t thunk, std::uint32_t ordinal)
{
    if (!static_cast<ImportSnapshot *>(p)->accepted)
        return false;
    std::size_t n = 0;
    const iw5_native_guard::KernelImport *imports = iw5_native_guard::RequiredKernelImports(n);
    for (std::size_t i = 0; i < n; ++i)
        if (imports[i].thunk == thunk && imports[i].ordinal == ordinal)
            return true;
    return false;
}
bool Qualified(void *, unsigned op)
{
    // Fresh snapshot local to this operation, never a cached readiness lease.
    ImportSnapshot snapshot = {false};
    iw5_native_guard::Callbacks c = {&snapshot, Identity, Read, Binding};
    if (iw5_native_guard::CheckInstalledCodeAndTable(c, Hooks) != iw5_native_guard::KernelBindingUnqualified)
        return false;
    snapshot.accepted = AttestNativeSnapshot(static_cast<NativeOperation>(op));
    if (!snapshot.accepted)
        return false;
    return iw5_native_guard::ValidateInstalledForIo(c, Hooks) == iw5_native_guard::Ready;
}
Phase Run(void *, const Manifest &manifest, std::uint32_t handle)
{
    return Request.Run(manifest, handle);
}
Phase Drain(void *)
{
    return Request.DrainRefusal();
}
bool Quiescent(void *)
{
    return Request.phase() == Idle || Request.MayReturnToEngine();
}
bool Consume(void *)
{
    return Request.ConsumeVerification();
}
bool Retire(void *)
{
    return Request.RetireConsumed();
}
int Initialize(void *, std::uint32_t context, std::uint32_t arg, std::uint32_t name)
{
    // Existing engine codec only; no invented decoder storage or async ownership.
    unsigned char p[4], codec[4];
    if (context != 0x8288F7B0u || arg != 0u || !Read(0, 0x827DD234u, p, 4u))
        return -3;
    const std::uint32_t decoder = Be32(p);
    if (!decoder || decoder > 0xFFFFFFF8u || !Read(0, decoder + 4u, codec, 4u) || Be32(codec) != 1u)
        return -3;
    *reinterpret_cast<volatile std::uint32_t *>(0x825A3968u) = 1u;
    typedef int (*InitFn)(void *, unsigned int, const char *);
    return reinterpret_cast<InitFn>(0x821ABEC0u)(reinterpret_cast<void *>(context), arg,
                                                 reinterpret_cast<const char *>(name));
}
// Only nonhash callbacks are shared; both physical requests use ScopeOwner CAS.
const GateRuntime FrontendSharedRuntime = {0, Read, Thread, TryOwner, ReleaseOwner, Inactive, Qualified,
                                           0, 0,    0,      0,        Initialize,   0};
FrontendNativeRequest FrontendRequest(FrontendTransport, FrontendSharedRuntime);
bool FrontendQuiescent()
{
    return !FrontendTransport.Active() && FrontendTransport.MayRelease() &&
           (FrontendRequest.phase() == Idle || FrontendRequest.MayReturnToEngine());
}
// A failed check, a re-entry, a conflict or a shutdown in progress does not park the loader thread (a parked thread
// hangs the title on a console): the gate turns itself off once (the dispatch policy is disabled, so no custom
// fastfile is served from then on), says so in the debug output, and the call goes on to the game's own routine.
// Every later call goes straight to the game's routines; usermap fastfiles keep their own admission (usermaps.cpp).
volatile LONG GateFailure = 0;
void FailClosed(unsigned reason)
{
    if (InterlockedCompareExchange(&GateFailure, static_cast<LONG>(reason), 0) == 0)
    {
        Policy.Disable();
        DbgPrint("[codxe][IW5][CustomMaps] gate failed closed reason=%u thread=%08X; the game's own fastfile routines "
                 "run from now on\n",
                 reason, GetCurrentThreadId());
    }
}
void HeaderStock(void *output, void *record)
{
    reinterpret_cast<void (*)(void *, void *)>(Hooks.headerTrampoline)(output, record);
}
void AuthStock(unsigned __int64 arg)
{
    if (!iw5::mp::UsermapsBeginFastfileRead(static_cast<int>(arg)))
        reinterpret_cast<void (*)(unsigned __int64)>(Hooks.authTrampoline)(arg);
}
void HeaderOriginal(void *output, void *record)
{
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    if (iw5_native_guard::CheckInstalledCodeAndTable(c, Hooks) != iw5_native_guard::KernelBindingUnqualified)
        FailClosed(1u);
    HeaderStock(output, record);
}
void AuthOriginal(unsigned __int64 arg)
{
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    if (iw5_native_guard::CheckInstalledCodeAndTable(c, Hooks) != iw5_native_guard::KernelBindingUnqualified)
        FailClosed(2u);
    reinterpret_cast<void (*)(unsigned __int64)>(Hooks.authTrampoline)(arg);
}
} // namespace
bool InitializeStaticNativeForwarding(const iw5_native_guard::InstalledHooks &hooks)
{
    // Called once at resident module attach, before the title is loaded. This
    // publishes original continuations only; Policy remains disabled. Full title
    // validation still runs inside every original-forwarding call and at arm.
    if (hooks.headerHook != reinterpret_cast<std::uint32_t>(&NativeHeaderHook) ||
        hooks.authHook != reinterpret_cast<std::uint32_t>(&NativeAuthRouteHook))
        return false;
    iw5_native_guard::Callbacks c = {0, 0, Read, 0};
    if (iw5_native_guard::CheckStaticOriginalStorage(c, hooks) != iw5_native_guard::KernelBindingUnqualified)
        return false;
    AdmissionScope admission(false);
    if (!admission.locked() || StaticForwardingBound || ArmedOnce || ShutdownRequested || !CallsQuiescent() ||
        Policy.enabled() || Policy.active())
        return false;
    Hooks = hooks;
    __sync();
    StaticForwardingBound = true;
    return true;
}
AdmissionResult TryArmNativeProfile(const ManifestEntry &manifest, const iw5_native_guard::InstalledHooks &hooks,
                                    bool lifetime)
{
    // Engine/code validation stays outside the short private publication lock.
    if (!lifetime)
        return AdmissionResult(AdmissionRefused, AdmissionLifetime);
    if (!StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!SameHooks(Hooks, hooks) || hooks.headerHook != reinterpret_cast<std::uint32_t>(&NativeHeaderHook) ||
        hooks.authHook != reinterpret_cast<std::uint32_t>(&NativeAuthRouteHook))
        return AdmissionResult(AdmissionRefused, AdmissionHooks);
    if (!ValidManifest(manifest.file))
        return AdmissionResult(AdmissionRefused, AdmissionManifest);
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    const iw5_native_guard::Result guard = iw5_native_guard::CheckInstalledCodeAndTable(c, hooks);
    if (guard != iw5_native_guard::KernelBindingUnqualified)
        return AdmissionResult(AdmissionRefused, AdmissionGuard, static_cast<unsigned>(guard));
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    if (!StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!SameHooks(Hooks, hooks))
        return AdmissionResult(AdmissionRefused, AdmissionHooks);
    const unsigned state = (ArmedOnce ? 1u : 0u) | (ShutdownRequested ? 2u : 0u) | (HooksRetired ? 4u : 0u);
    if (state)
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, state);
    if (!CallsQuiescent())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    if (!Inactive(0))
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, 8u);
    // Prepare calls only the audited private Inactive/Quiescent predicates here.
    // No qualified/read/runHash/initialize/engine callback is invoked by Prepare.
    GateRuntime r = {0,   Read,  Thread,    TryOwner, ReleaseOwner, Inactive, Qualified,
                     Run, Drain, Quiescent, Consume,  Initialize,   Retire};
    if (!Policy.Prepare(manifest, r, lifetime))
        return AdmissionResult(AdmissionRefused, AdmissionPrepare);
    std::memcpy(ObservedTargetName, manifest.name, sizeof(ObservedTargetName));
    Hooks = hooks;
    ArmedOnce = true;
    return AdmissionResult();
}
AdmissionResult TryArmNativePairProfile(const ManifestEntry (&manifests)[2],
                                        const iw5_native_guard::InstalledHooks &hooks, bool lifetime)
{
    const ManifestEntry &manifest = manifests[ManifestMain];
    // Engine/code validation stays outside the short private publication lock.
    if (!lifetime)
        return AdmissionResult(AdmissionRefused, AdmissionLifetime);
    if (!StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!SameHooks(Hooks, hooks) || hooks.headerHook != reinterpret_cast<std::uint32_t>(&NativeHeaderHook) ||
        hooks.authHook != reinterpret_cast<std::uint32_t>(&NativeAuthRouteHook))
        return AdmissionResult(AdmissionRefused, AdmissionHooks);
    if (!ValidManifest(manifests[ManifestPrelude].file) || !ValidManifest(manifest.file))
        return AdmissionResult(AdmissionRefused, AdmissionManifest);
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    const iw5_native_guard::Result guard = iw5_native_guard::CheckInstalledCodeAndTable(c, hooks);
    if (guard != iw5_native_guard::KernelBindingUnqualified)
        return AdmissionResult(AdmissionRefused, AdmissionGuard, static_cast<unsigned>(guard));
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    if (!StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!SameHooks(Hooks, hooks))
        return AdmissionResult(AdmissionRefused, AdmissionHooks);
    const unsigned state = (ArmedOnce ? 1u : 0u) | (ShutdownRequested ? 2u : 0u) | (HooksRetired ? 4u : 0u);
    if (state)
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, state);
    if (!CallsQuiescent())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    if (!Inactive(0))
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, 8u);
    // Prepare calls only the audited private Inactive/Quiescent predicates here.
    // No qualified/read/runHash/initialize/engine callback is invoked by Prepare.
    GateRuntime r = {0,   Read,  Thread,    TryOwner, ReleaseOwner, Inactive, Qualified,
                     Run, Drain, Quiescent, Consume,  Initialize,   Retire};
    if (!Policy.PreparePair(manifests, r, lifetime))
        return AdmissionResult(AdmissionRefused, AdmissionPrepare);
    std::memcpy(FrontendPairBinding, manifests, sizeof(FrontendPairBinding));
    FrontendPairBound = true;
    std::memcpy(ObservedTargetName, manifest.name, sizeof(ObservedTargetName));
    Hooks = hooks;
    ArmedOnce = true;
    return AdmissionResult();
}
AdmissionResult TryArmFrontendArtwork(const ManifestEntry &manifest, const ManifestEntry (&pair)[2],
                                      const iw5_native_guard::InstalledHooks &hooks, bool lifetime, bool authenticated)
{
    if (!lifetime)
        return AdmissionResult(AdmissionRefused, AdmissionLifetime);
    if (!authenticated || !ValidManifest(manifest.file))
        return AdmissionResult(AdmissionRefused, AdmissionManifest);
    if (!StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionBinding);
    if (!SameHooks(Hooks, hooks) || hooks.headerHook != reinterpret_cast<std::uint32_t>(&NativeHeaderHook) ||
        hooks.authHook != reinterpret_cast<std::uint32_t>(&NativeAuthRouteHook))
        return AdmissionResult(AdmissionRefused, AdmissionHooks);
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    const iw5_native_guard::Result guard = iw5_native_guard::CheckInstalledCodeAndTable(c, hooks);
    if (guard != iw5_native_guard::KernelBindingUnqualified)
        return AdmissionResult(AdmissionRefused, AdmissionGuard, static_cast<unsigned>(guard));
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    if (!StaticForwardingBound || !SameHooks(Hooks, hooks) || !ArmedOnce || ShutdownRequested || HooksRetired ||
        !Policy.pairMode() || !FrontendPairBound || std::memcmp(FrontendPairBinding, pair, sizeof(FrontendPairBinding)))
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid);
    if (!CallsQuiescent() || Policy.active())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    if (!Inactive(0))
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, 8u);
    const GateRuntime uiRuntime = FrontendRequest.Runtime();
    // Bind/Prepare invoke only audited private inactive/hash-quiescent predicates.
    if (!FrontendTransport.Bind(&manifest, uiRuntime, pair, lifetime, authenticated))
        return AdmissionResult(AdmissionRefused, AdmissionPrepare);
    return AdmissionResult();
}
AdmissionResult NativeFrontendArtworkAdmission()
{
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    if (!StaticForwardingBound || !ArmedOnce || ShutdownRequested || HooksRetired || !Policy.pairMode() ||
        !FrontendPairBound)
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid);
    if (!CallsQuiescent() || Policy.active())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    const bool pairedIdle = Policy.enabled() && Request.phase() == Idle;
    const bool pairedConsumed = Policy.transportCompleted() && Request.phase() == Consumed;
    return pairedIdle || pairedConsumed ? AdmissionResult() : AdmissionResult(AdmissionRefused, AdmissionProbeState);
}
bool NativeFrontendArtworkObservation(FrontendObservation &out)
{
    out = FrontendObservation();
    AdmissionScope admission(false);
    if (!admission.locked() || !StaticForwardingBound || ShutdownRequested || HooksRetired || !CallsQuiescent())
        return false;
    out = FrontendTransport.Observe(FrontendRequest.phase());
    return true;
}
bool ArmNativePairProfile(const ManifestEntry (&manifests)[2], const iw5_native_guard::InstalledHooks &hooks,
                          bool lifetime)
{
    return TryArmNativePairProfile(manifests, hooks, lifetime).state == AdmissionReady;
}
bool ArmNativeProfile(const ManifestEntry &manifest, const iw5_native_guard::InstalledHooks &hooks, bool lifetime)
{
    return TryArmNativeProfile(manifest, hooks, lifetime).state == AdmissionReady;
}
AdmissionResult NativeProfileReadiness()
{
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    const unsigned state = (!ArmedOnce ? 1u : 0u) | (HooksRetired ? 2u : 0u) | (ShutdownRequested ? 4u : 0u) |
                           (!StaticForwardingBound ? 8u : 0u);
    if (state)
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid, state);
    if (!CallsQuiescent())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    const unsigned policy =
        (!Policy.enabled() ? 1u : 0u) | (Policy.active() ? 2u : 0u) | (static_cast<unsigned>(Request.phase()) << 8);
    if (policy)
        return AdmissionResult(AdmissionRefused, AdmissionProbeState, policy);
    return AdmissionResult();
}
bool NativeProfileReadyForProbe()
{
    return NativeProfileReadiness().state == AdmissionReady;
}
bool NativeTransportCompleted()
{
    AdmissionScope admission(false);
    return admission.locked() && ArmedOnce && !ShutdownRequested && CallsQuiescent() &&
           Policy.mainTransportCompleted() && Request.phase() == Consumed;
}
bool NativeTransportObservationSnapshot(NativeTransportObservation &out)
{
    out = NativeTransportObservation();
    AdmissionScope admission(false);
    if (!admission.locked() || !ArmedOnce || ShutdownRequested || !CallsQuiescent())
        return false;
    out.valid = InterlockedCompareExchange(&ObservedReadFailure, 0, 0) == 0;
    out.targetHeaders = static_cast<std::uint32_t>(InterlockedCompareExchange(&ObservedTargetHeaders, 0, 0));
    out.ownedGenerations = ObservedOwnedGenerations;
    out.generation = Policy.generation();
    out.idleEnabled = !HooksRetired && Policy.enabled() && !Policy.active() && Request.phase() == Idle;
    out.completedConsumed = !HooksRetired && Policy.transportCompleted() && Request.phase() == Consumed;
    return true;
}
// Caller holds AdmissionScope; no native/engine callbacks or I/O here.
bool PairSnapshotLocked(NativeTransportObservation &out, PairObservation &pair)
{
    out = NativeTransportObservation();
    pair = PairObservation();
    if (!Policy.pairMode())
        return false;
    out.valid = ObservedTargetHeaders >= 0 && InterlockedCompareExchange(&ObservedReadFailure, 0, 0) == 0;
    out.targetHeaders = static_cast<std::uint32_t>(InterlockedCompareExchange(&ObservedTargetHeaders, 0, 0));
    out.ownedGenerations = ObservedOwnedGenerations;
    out.generation = Policy.generation();
    out.idleEnabled = !HooksRetired && Policy.enabled() && !Policy.active() && Request.phase() == Idle;
    out.completedConsumed = !HooksRetired && Policy.transportCompleted() && Request.phase() == Consumed;
    pair = Policy.PairSnapshot();
    return true;
}
bool NativePairObservationSnapshot(NativeTransportObservation &out, PairObservation &pair)
{
    out = NativeTransportObservation();
    pair = PairObservation();
    AdmissionScope admission(false);
    return admission.locked() && ArmedOnce && !ShutdownRequested && !HooksRetired && CallsQuiescent() &&
           PairSnapshotLocked(out, pair);
}
bool NativePairSelectableSnapshot(NativeTransportObservation &out, PairObservation &pair)
{
    out = NativeTransportObservation();
    pair = PairObservation();
    AdmissionScope admission(false);
    return admission.locked() && ArmedOnce && !ShutdownRequested && !HooksRetired && NativeCallsQuiescent() &&
           PairSnapshotLocked(out, pair);
}
AdmissionResult NativePairInspectionReadiness(NativeTransportObservation &total, PairObservation &pair)
{
    total = NativeTransportObservation();
    pair = PairObservation();
    AdmissionScope admission(false);
    if (!admission.locked())
        return AdmissionResult(AdmissionBusy, AdmissionLockBusy);
    if (!ArmedOnce || ShutdownRequested || HooksRetired || !StaticForwardingBound)
        return AdmissionResult(AdmissionRefused, AdmissionStateInvalid);
    if (!CallsQuiescent())
        return AdmissionResult(AdmissionBusy, AdmissionCallsBusy);
    if (!PairSnapshotLocked(total, pair))
        return AdmissionResult(AdmissionRefused, AdmissionProbeState);
    return ClassifyPairInspection(total, pair);
}
NativeRearmResult RearmCompletedNativePairMain(const NativeTransportObservation &expectedTotal,
                                               const PairObservation &expectedPair)
{
    AdmissionScope admission(false);
    if (!admission.locked())
        return NativeRearmBusy;
    if (!ArmedOnce || ShutdownRequested || HooksRetired || NativeRearmClaimed || !Policy.pairMode())
        return NativeRearmRefused;
    if (!CallsQuiescent())
        return NativeRearmBusy;
    NativeTransportObservation total = {};
    PairObservation pair = {};
    if (!PairSnapshotLocked(total, pair) || !SamePhysicalTransport(total, expectedTotal) ||
        !SamePairObservation(pair, expectedPair) || ClassifyMainTransport(total, pair, 1u, false) != EngineReady ||
        Request.phase() != Consumed)
        return NativeRearmRefused;
    NativeRearmClaimed = true; // exact first-MAIN unload proof consumed before private retirement
    return Policy.RearmMainCompleted(pair.physicalGeneration) ? NativeRearmReady : NativeRearmRefused;
}
NativeRearmResult RearmCompletedNativeGeneration(std::uint64_t generation, std::uint32_t headers, std::uint64_t owned)
{
    AdmissionScope admission(false);
    if (!admission.locked())
        return NativeRearmBusy;
    if (!ArmedOnce || HooksRetired || ShutdownRequested || NativeRearmClaimed || generation != 1u || headers != 1u ||
        owned != 1u)
        return NativeRearmRefused;
    if (!CallsQuiescent())
        return NativeRearmBusy;
    if (!headers || !owned || Policy.generation() != generation || ObservedTargetHeaders < 0 ||
        static_cast<std::uint32_t>(ObservedTargetHeaders) != headers || ObservedOwnedGenerations != owned ||
        InterlockedCompareExchange(&ObservedReadFailure, 0, 0) || Request.phase() != Consumed ||
        !Policy.transportCompleted())
        return NativeRearmRefused;
    // Only private state predicates and consumed-state retirement execute here.
    // No engine/DB/host attestation, handle close, hash/event IO or log callback.
    NativeRearmClaimed = true; // consume before the only private retirement attempt
    return Policy.RearmCompleted(generation) ? NativeRearmReady : NativeRearmRefused;
}
bool NativeProfileMayRelease()
{
    AdmissionScope admission(false);
    return admission.locked() && CallsQuiescent() && Policy.MayRelease() && (!ArmedOnce || HooksRetired);
}
bool DisableNativeProfile()
{
    AdmissionScope admission(false);
    return admission.locked() && CallsQuiescent() && Policy.MayRelease() && FrontendTransport.MayRelease() &&
           Policy.Disable() && FrontendTransport.Disable();
}
bool ConfirmNativeHooksRemoved()
{
    {
        AdmissionScope admission(false);
        if (!admission.locked() || !ArmedOnce || !CallsQuiescent() || !Policy.MayRelease())
            return false;
    }
    // Do not hold admission across native code inspection. Recheck private state
    // under the lock before publication; a still active or queued wrapper refuses it.
    iw5_native_guard::Callbacks c = {0, Identity, Read, 0};
    if (iw5_native_guard::CheckCodeAndTable(c) != iw5_native_guard::KernelBindingUnqualified)
        return false;
    static const unsigned char header[16] = {0x7D, 0x88, 0x02, 0xA6, 0x48, 0x3A, 0xC0, 0x89,
                                             0x94, 0x21, 0xFE, 0xF0, 0x7C, 0x96, 0x23, 0x78};
    unsigned char actual[16];
    if (!Read(0, 0x821AC230u, actual, 16u) || std::memcmp(actual, header, 16u))
        return false;
    AdmissionScope admission(false);
    if (!admission.locked() || !ArmedOnce || !CallsQuiescent() || !Policy.MayRelease() ||
        !FrontendTransport.MayRelease() || !Policy.Disable() || !FrontendTransport.Disable())
        return false;
    HooksRetired = true;
    return true;
}
void WaitForNativeProfileRelease()
{
    {
        AdmissionScope admission(true);
        InterlockedExchange(&ShutdownRequested, 1);
    }
    while (!NativeProfileMayRelease())
        Sleep(10u);
}
// The header hook's exits after FailClosed: before the game's routine ran (it runs now) or after it (nothing more),
// releasing the entry when this call holds it.
void HeaderLeave(bool held)
{
    if (held)
    {
        InterlockedExchange(&EntryThread, 0);
        InterlockedExchange(&HeaderEntry, 0);
        __sync();
    }
    InterlockedDecrement(&HeaderCalls);
}
void HeaderFallback(unsigned reason, bool held, void *output, void *record)
{
    FailClosed(reason);
    if (held)
    {
        InterlockedExchange(&EntryThread, 0);
        InterlockedExchange(&HeaderEntry, 0);
        __sync();
    }
    HeaderStock(output, record);
    InterlockedDecrement(&HeaderCalls);
}
__declspec(noinline) void NativeHeaderHook(void *output, void *record)
{
    EntryInside inside;
    {
        static volatile LONG entered = 0;
        if (InterlockedCompareExchange(&entered, 1, 0) == 0)
            DiagPrint("[codxe][IW5][CustomMaps] step=header-first-call record=%p thread=%08X\n", record,
                     GetCurrentThreadId());
    }
    const std::uint32_t caller = reinterpret_cast<std::uint32_t>(_ReturnAddress());
    RegisterCall(&HeaderCalls);
    if (GateFailure)
    {
        HeaderStock(output, record);
        InterlockedDecrement(&HeaderCalls);
        return;
    }
    if (ShutdownRequested || InterlockedCompareExchange(&HeaderEntry, 1, 0) != 0)
        return HeaderFallback(10u, false, output, record);
    InterlockedExchange(&EntryThread, static_cast<LONG>(GetCurrentThreadId()));
    const std::uint32_t observedRecord = reinterpret_cast<std::uint32_t>(record),
                        observedOutput = reinterpret_cast<std::uint32_t>(output);
    // Failed/short capture has no authority to classify a safe non-UI miss.
    unsigned char bytes[0x8C];
    if (!Read(0, observedRecord, bytes, sizeof(bytes)))
        return HeaderFallback(11u, true, output, record);
    const bool pairTarget = Policy.IsTargetHeader(observedOutput, observedRecord, caller, bytes, sizeof(bytes));
    const FrontendHeaderTarget target = FrontendTransport.Classify(bytes, sizeof(bytes), pairTarget);
    if (target != FrontendOther || FrontendTransport.Active())
    {
        const HeaderDecision ui = FrontendTransport.Begin(observedOutput, observedRecord, caller, bytes, sizeof(bytes),
                                                          pairTarget, Policy.active());
        if (ui == BlockHeader)
            return HeaderFallback(12u, true, output, record);
        if (ui != OwnedHeader)
            return HeaderFallback(13u, true, output, record);
        HeaderOriginal(output, record); // no admission lock across native decoder work
        if (!FrontendTransport.End(FrontendRequest.phase()))
        {
            FailClosed(14u);
            return HeaderLeave(true);
        }
        InterlockedExchange(&EntryThread, 0);
        InterlockedExchange(&HeaderEntry, 0);
        __sync();
        InterlockedDecrement(&HeaderCalls);
        return;
    }
    // Existing paired/stock counters and dispatch remain isolated from UI headers.
    if (caller == 0x821F3B94u && observedRecord >= 0x82C23EA4u && observedRecord < 0x82C23E18u + 33u * 0x8Cu &&
        (observedRecord - 0x82C23E18u) % 0x8Cu == 0u && observedOutput == observedRecord + 0x54u)
    {
        if (pairTarget)
        {
            if (ObservedTargetHeaders == 0x7fffffffl)
            {
                InterlockedExchange(&ObservedReadFailure, 1);
                if (Policy.pairMode())
                    return HeaderFallback(15u, true, output, record);
            }
            else
                InterlockedIncrement(&ObservedTargetHeaders);
        }
    }
    const HeaderDecision d = Policy.BeginReusableHeader(observedOutput, observedRecord, caller);
    if (d == OwnedHeader)
    {
        if (ObservedOwnedGenerations == ~std::uint64_t(0))
            return HeaderFallback(16u, true, output, record);
        ++ObservedOwnedGenerations;
        unsigned char prefix[12];
        if (!Read(0, reinterpret_cast<std::uint32_t>(record), prefix, 12u))
            return HeaderFallback(17u, true, output, record);
        DiagPrint("[codxe][normal-file] owned-header record=%p output=%p caller=%08X handle=%08X prefix1=%08X "
                 "prefix2=%08X generation=%I64u\n",
                 record, output, caller, Be32(prefix), Be32(prefix + 4), Be32(prefix + 8), Policy.generation());
    }
    if (d == BlockHeader)
        return HeaderFallback(18u, true, output, record);
    if (d == ForwardHeader)
    {
        HeaderOriginal(output, record);
        InterlockedExchange(&EntryThread, 0);
        InterlockedExchange(&HeaderEntry, 0);
        __sync();
        InterlockedDecrement(&HeaderCalls);
        return;
    }
    HeaderOriginal(output, record);
    if (!Policy.EndHeader())
    {
        FailClosed(19u);
        return HeaderLeave(true);
    }
    if (Policy.pairMode())
    {
        const PairObservation p = Policy.PairSnapshot();
        DiagPrint("[codxe][Loader] pair-header-return role=%u physical=%I64u main-logical=%I64u main-complete=%u\n",
                 p.lastConsumedRole, p.physicalGeneration, p.mainLogicalGeneration, p.mainCompleted ? 1u : 0u);
        for (unsigned i = 0; i < 2u; ++i)
        {
            DiagPrint("[codxe][Loader] pair-role part=1/2 role=%u observed=%I64u owned=%I64u\n", i, p.observed[i],
                     p.owned[i]);
            DiagPrint("[codxe][Loader] pair-role part=2/2 role=%u consumed=%I64u\n", i, p.consumed[i]);
        }
    }
    DiagPrint("[codxe][normal-file] header-return generation=%I64u hashPhase=%u hashFailure=%u transportCompleted=%u\n",
             Policy.generation(), static_cast<unsigned>(Request.phase()), static_cast<unsigned>(Request.failure()),
             Policy.transportCompleted() ? 1u : 0u);
    InterlockedExchange(&EntryThread, 0);
    InterlockedExchange(&HeaderEntry, 0);
    __sync();
    InterlockedDecrement(&HeaderCalls);
}

__declspec(noinline) void NativeAuthRouteHook(unsigned __int64 argument)
{
    EntryInside inside;
    {
        static volatile LONG entered = 0;
        if (InterlockedCompareExchange(&entered, 1, 0) == 0)
            DiagPrint("[codxe][IW5][CustomMaps] step=auth-first-call signed=%u thread=%08X\n",
                     static_cast<unsigned>(argument), GetCurrentThreadId());
    }
    const std::uint32_t caller = reinterpret_cast<std::uint32_t>(_ReturnAddress());
    RegisterCall(&AuthCalls);
    if (!GateFailure &&
        (ShutdownRequested || (HeaderEntry && static_cast<std::uint32_t>(EntryThread) != GetCurrentThreadId())))
        FailClosed(20u);
    // Select the active transport once; a quarantine drains that same request.
    const FrontendAuthOwner owner = GateFailure ? FrontendAuthOwner() : FrontendTransport.AuthOwner(Policy.active());
    if (!GateFailure && owner == FrontendAuthConflict)
        FailClosed(21u);
    if (GateFailure)
    {
        AuthStock(argument);
        __sync();
        InterlockedDecrement(&AuthCalls);
        return;
    }
    AuthDecision d = owner == FrontendAuthUi     ? FrontendTransport.Auth(argument, caller, Policy.active())
                     : owner == FrontendAuthPair ? Policy.Auth(argument, caller)
                                                 : ForwardAuth;
    // A quarantine drains for at most 5 s.
    for (unsigned waited = 0; d == QuarantineAuth && waited < 500u; ++waited)
    {
        Sleep(10u);
        d = owner == FrontendAuthUi ? FrontendTransport.Drain() : Policy.DrainAuthRefusal();
    }
    if (d == QuarantineAuth || d == BlockAuth)
    {
        FailClosed(d == BlockAuth ? 22u : 23u);
        AuthStock(argument);
    }
    else if (d == ForwardAuth && !iw5::mp::UsermapsBeginFastfileRead(static_cast<int>(argument)))
        AuthOriginal(argument);
    __sync();
    InterlockedDecrement(&AuthCalls);
}

} // namespace iw5_normal_file
#endif
