#pragma once
#include "../server/server_record.h"
#include "load_permission.h"
#if defined(_XBOX)
#include "loader_gate.h"
#include "zone_pair.h"
#include "file_guard.h"
#include "../artwork/artwork_transport.h"
namespace iw5_normal_file
{
// No self-SHA compiled here: post-link host config owns raw XEX SHA/query RVA.
// Caller installs no hooks through this API. Arm only after quiescent owned
// installation and accepted post-link address/host profile, with a real manifest.
// One-shot pre-title original forwarding publication. Does not arm Policy or grant I/O.
bool InitializeStaticNativeForwarding(const iw5_native_guard::InstalledHooks &);
AdmissionResult TryArmNativeProfile(const ManifestEntry &, const iw5_native_guard::InstalledHooks &,
                                    bool controlledImmutableLifetime);
AdmissionResult NativeProfileReadiness();
bool ArmNativeProfile(const ManifestEntry &, const iw5_native_guard::InstalledHooks &,
                      bool controlledImmutableLifetime);
AdmissionResult TryArmNativePairProfile(const ManifestEntry (&)[2], const iw5_native_guard::InstalledHooks &,
                                        bool controlledImmutableLifetime);
bool ArmNativePairProfile(const ManifestEntry (&)[2], const iw5_native_guard::InstalledHooks &,
                          bool controlledImmutableLifetime);
// Independent one-shot UI artwork transport. No built-in manifest or DB load.
AdmissionResult TryArmFrontendArtwork(const ManifestEntry &, const ManifestEntry (&)[2],
                                      const iw5_native_guard::InstalledHooks &, bool controlledImmutableLifetime,
                                      bool authenticatedBinding);
bool NativeFrontendArtworkObservation(FrontendObservation &);
// Read-only private admission snapshot; returned after the short lock releases.
AdmissionResult NativeFrontendArtworkAdmission();
// Atomic paired+TOTAL snapshot under the same existing short admission lock.
bool NativePairObservationSnapshot(NativeTransportObservation &, PairObservation &);
bool NativePairSelectableSnapshot(NativeTransportObservation &, PairObservation &);
// Separate consumed-pair inspection readiness; never relax startup/idle963.
AdmissionResult NativePairInspectionReadiness(NativeTransportObservation &, PairObservation &);
// Short synchronized snapshots, never a readiness or unload lease. Callers must
// still remove hooks through the existing owned path before releasing storage.
// Caller must independently authenticate current owner and full engine unload.
// This private transition proves no engine unload; Ready retires exactly once.
enum NativeRearmResult
{
    NativeRearmBusy,
    NativeRearmReady,
    NativeRearmRefused
};
NativeRearmResult RearmCompletedNativePairMain(const NativeTransportObservation &, const PairObservation &);
NativeRearmResult RearmCompletedNativeGeneration(std::uint64_t expectedGeneration, std::uint32_t expectedHeaders,
                                                 std::uint64_t expectedOwned);
bool NativeProfileMayRelease();
bool NativeProfileReadyForProbe();
bool NativeTransportCompleted();
bool NativeTransportObservationSnapshot(NativeTransportObservation &out);
bool DisableNativeProfile();
// Does not remove code: caller must first perform accepted owned removals.
bool ConfirmNativeHooksRemoved();
void WaitForNativeProfileRelease();
void NativeHeaderHook(void *output, void *originalRecord);
void NativeAuthRouteHook(unsigned __int64 signedArgument);
} // namespace iw5_normal_file
#endif
