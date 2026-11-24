#pragma once
#include "db_ready.h"
namespace iw5_normal_file
{
// Frontend asset-registry observation and ordinary queued Start admission only.
// All recognized phases0/1/2 remain diagnostic states, NOT low-level idle.
// Native DBFind resident hits use the asset registry lock; finalization consults
// the same signaled DB event. The original queued Start has no phase0 test.
// Caller must independently hold the actual main/frontend owner, client0 and
// connection0, v2 physical/hook attestation, and unchanged pair/lifetime guards.
inline DbReadyResult CheckNativeFrontendDbReady(const DbReadyOps &o)
{
    // Preserve every qualified header-entry code/event/queue/lock/wake and
    // before/after phase-stability check, including all15 native reader bodies.
    return CheckNativeHeaderEntryReady(o);
}
} // namespace iw5_normal_file
