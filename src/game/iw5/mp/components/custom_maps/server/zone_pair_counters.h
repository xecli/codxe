#pragma once
#include "../loader/zone_pair.h"
#include "server_record.h"
#include "server_policy.h"
namespace iw5_normal_file
{
inline bool PairSum(std::uint64_t a, std::uint64_t b, std::uint64_t expected)
{
    return a <= ~std::uint64_t(0) - b && a + b == expected;
}
inline bool PairTotalsConsistent(const NativeTransportObservation &t, const PairObservation &p)
{
    if (!t.valid || !p.configured || p.sealed || !PairSum(p.observed[0], p.observed[1], p.totalObserved) ||
        !PairSum(p.owned[0], p.owned[1], p.totalOwned) || !PairSum(p.consumed[0], p.consumed[1], p.totalConsumed) ||
        p.totalObserved != t.targetHeaders || p.totalOwned != t.ownedGenerations ||
        p.physicalGeneration != t.generation || p.physicalGeneration != p.totalOwned ||
        p.mainLogicalGeneration != p.consumed[ManifestMain])
        return false;
    for (unsigned i = 0; i < 2u; ++i)
        if (p.consumed[i] > p.owned[i] || p.owned[i] > p.observed[i])
            return false;
    if (p.active ? (p.activeRole >= 2u) : (p.activeRole != NoManifest))
        return false;
    if (p.totalConsumed ? (p.lastConsumedRole >= 2u) : (p.lastConsumedRole != NoManifest))
        return false;
    if (p.mainCompleted && (p.active || p.lastConsumedRole != ManifestMain || !p.mainLogicalGeneration))
        return false;
    return true;
}
// Existing total snapshot stays physical. Only these explicitly named MAIN
// counters determine the selected profile's map-load/unload/rearm readiness.
inline EngineCheck ClassifyMainTransport(const NativeTransportObservation &t, const PairObservation &p,
                                         std::uint64_t expectedMain, bool idle)
{
    if (!PairTotalsConsistent(t, p) || expectedMain < 1u || expectedMain > 2u ||
        p.observed[ManifestMain] > expectedMain || p.owned[ManifestMain] > expectedMain ||
        p.consumed[ManifestMain] > expectedMain ||
        (expectedMain == 2u &&
         (p.observed[ManifestMain] < 1u || p.owned[ManifestMain] < 1u || p.consumed[ManifestMain] < 1u)))
        return EngineInvalid;
    if (p.active)
        return EngineBusy;
    if (idle)
        return t.idleEnabled && !t.completedConsumed && !p.mainCompleted && p.lastConsumedRole == ManifestMain &&
                       p.observed[ManifestMain] == expectedMain && p.owned[ManifestMain] == expectedMain &&
                       p.consumed[ManifestMain] == expectedMain
                   ? EngineReady
                   : EngineInvalid;
    if (!t.completedConsumed || !p.mainCompleted)
        return EngineBusy;
    return p.lastConsumedRole == ManifestMain && p.observed[ManifestMain] == expectedMain &&
                   p.owned[ManifestMain] == expectedMain && p.consumed[ManifestMain] == expectedMain &&
                   p.totalConsumed == p.totalOwned
               ? EngineReady
               : EngineInvalid;
}
inline bool SamePhysicalTransport(const NativeTransportObservation &a, const NativeTransportObservation &b)
{
    return a.valid == b.valid && a.targetHeaders == b.targetHeaders && a.ownedGenerations == b.ownedGenerations &&
           a.generation == b.generation && a.idleEnabled == b.idleEnabled && a.completedConsumed == b.completedConsumed;
}
inline bool SamePairObservation(const PairObservation &a, const PairObservation &b)
{
    if (a.configured != b.configured || a.sealed != b.sealed || a.active != b.active ||
        a.mainCompleted != b.mainCompleted || a.activeRole != b.activeRole ||
        a.lastConsumedRole != b.lastConsumedRole || a.totalObserved != b.totalObserved ||
        a.totalOwned != b.totalOwned || a.totalConsumed != b.totalConsumed ||
        a.physicalGeneration != b.physicalGeneration || a.mainLogicalGeneration != b.mainLogicalGeneration)
        return false;
    for (unsigned i = 0; i < 2u; ++i)
        if (a.observed[i] != b.observed[i] || a.owned[i] != b.owned[i] || a.consumed[i] != b.consumed[i])
            return false;
    return true;
}
} // namespace iw5_normal_file
