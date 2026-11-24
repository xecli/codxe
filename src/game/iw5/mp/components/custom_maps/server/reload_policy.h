#pragma once
#include "unload_state.h"
#include "server_record.h"
namespace iw5_normal_file
{
enum ReloadPhase
{
    ReloadDormant,
    ReloadConsumedCheck,
    ReloadIdleCheck,
    ReloadSecondLoad,
    ReloadExact,
    ReloadRefused
};
enum ReloadFailure
{
    ReloadNoFailure,
    ReloadBadOps,
    ReloadOwner,
    ReloadFrame,
    ReloadDeadline,
    ReloadFirstProof,
    ReloadObservation,
    ReloadRetirement,
    ReloadStart,
    ReloadSecondProof
};
enum ReloadRetire
{
    ReloadRetireBusy,
    ReloadRetireReady,
    ReloadRetireRefused
};
inline EngineCheck ClassifyReloadTransport(const NativeTransportObservation &s, std::uint64_t generation,
                                           std::uint32_t headers, std::uint64_t owned, bool idle)
{
    if (!s.valid || !generation || !headers || !owned || s.generation != generation || s.targetHeaders != headers ||
        s.ownedGenerations != owned)
        return EngineInvalid;
    return (idle ? s.idleEnabled : s.completedConsumed) ? EngineReady : EngineInvalid;
}
inline bool CompleteUnload(const UnloadObservation &s)
{
    return s.state == EngineReady && s.serverOff && s.frontendReady && s.zoneAbsent && s.absentRoots == 7u;
}
struct ReloadOps
{
    void *user;
    bool (*owner)(void *);
    UnloadObservation (*unloaded)(void *, bool idle);
    ReloadRetire (*retire)(void *);
    bool (*startSecond)(void *);
    EngineCheck (*secondTransport)(void *);
};
struct ReloadResult
{
    ReloadPhase phase;
    ReloadFailure failure;
    unsigned frames, rearms;
    std::uint32_t lastFrame, firstUnloadFrame;
};
// One resident controller, no retained native pointers or partial observations.
// First load/unload results are read-only inputs; each second-load policy is new.
class NormalReloadPolicy
{
    ReloadResult r_;
    std::uint32_t begin_;
    bool began_;
    void refuse(ReloadFailure f)
    {
        r_.phase = ReloadRefused;
        r_.failure = f;
    }
    bool owner(const ReloadOps &o)
    {
        if (o.owner(o.user))
            return true;
        refuse(ReloadOwner);
        return false;
    }

  public:
    NormalReloadPolicy() : begin_(0), began_(false)
    {
        ReloadResult z = {};
        r_ = z;
        r_.phase = ReloadDormant;
    }
    const ReloadResult &result() const
    {
        return r_;
    }
    bool arm(const EngineStartResult &first, const UnloadResult &unload)
    {
        if (r_.phase != ReloadDormant || first.phase != EngineExact || first.failure != EngineNoFailure ||
            first.setupCalls != 1u || first.startCalls != 1u || first.graphPasses != 2u || first.serverSamples != 2u ||
            unload.phase != UnloadExact || unload.failure != UnloadNoFailure || unload.requests != 1u ||
            unload.observations != 2u || !unload.lastFrame)
            return false;
        r_.firstUnloadFrame = unload.lastFrame;
        r_.phase = ReloadConsumedCheck;
        return true;
    }
    const ReloadResult &frame(const ReloadOps &o, std::uint32_t frame, std::uint32_t now,
                              const EngineStartResult &first, const UnloadResult &unload,
                              const EngineStartResult &second)
    {
        if (r_.phase == ReloadDormant || r_.phase == ReloadExact || r_.phase == ReloadRefused)
            return r_;
        if (!o.owner || !o.unloaded || !o.retire || !o.startSecond || !o.secondTransport)
        {
            refuse(ReloadBadOps);
            return r_;
        }
        if (!owner(o))
            return r_;
        if (!frame || frame <= r_.firstUnloadFrame || (began_ && frame <= r_.lastFrame))
        {
            refuse(ReloadFrame);
            return r_;
        }
        if (first.phase != EngineExact || first.failure != EngineNoFailure || first.setupCalls != 1u ||
            first.startCalls != 1u || first.graphPasses != 2u || first.serverSamples != 2u ||
            unload.phase != UnloadExact || unload.failure != UnloadNoFailure || unload.requests != 1u ||
            unload.observations != 2u || unload.lastFrame != r_.firstUnloadFrame)
        {
            refuse(ReloadFirstProof);
            return r_;
        }
        if (!began_)
        {
            began_ = true;
            begin_ = now;
        }
        r_.lastFrame = frame;
        if (++r_.frames > 7200u || static_cast<std::uint32_t>(now - begin_) >= 120000u)
        {
            refuse(ReloadDeadline);
            return r_;
        }
        if (r_.phase == ReloadConsumedCheck || r_.phase == ReloadIdleCheck)
        {
            const bool idle = r_.phase == ReloadIdleCheck;
            const UnloadObservation observed = o.unloaded(o.user, idle);
            if (!owner(o))
                return r_;
            if (observed.state == EngineBusy)
                return r_;
            if (!CompleteUnload(observed))
            {
                refuse(ReloadObservation);
                return r_;
            }
            if (!idle)
            {
                const ReloadRetire retired = o.retire(o.user);
                if (!owner(o))
                    return r_;
                // Busy repeats the ENTIRE consumed unload snapshot on a later frame.
                if (retired == ReloadRetireBusy)
                    return r_;
                if (retired != ReloadRetireReady)
                {
                    refuse(ReloadRetirement);
                    return r_;
                }
                ++r_.rearms;
                r_.phase = ReloadIdleCheck;
                return r_;
            }
            // Post-retire Idle-qualified full snapshot is a separate real frame.
            if (!o.startSecond(o.user))
            {
                refuse(ReloadStart);
                return r_;
            }
            if (owner(o))
                r_.phase = ReloadSecondLoad;
            return r_;
        }
        if (second.phase == EngineRefused)
        {
            refuse(ReloadSecondProof);
            return r_;
        }
        if (second.phase == EngineExact)
        {
            if (second.failure != EngineNoFailure || second.setupCalls != 1u || second.startCalls != 1u ||
                second.graphPasses != 2u || second.serverSamples != 2u)
            {
                refuse(ReloadSecondProof);
                return r_;
            }
            const EngineCheck transport = o.secondTransport(o.user);
            if (!owner(o))
                return r_;
            if (transport == EngineBusy)
                return r_;
            if (transport != EngineReady)
            {
                refuse(ReloadSecondProof);
                return r_;
            }
            r_.phase = ReloadExact;
        }
        return r_;
    }
};
} // namespace iw5_normal_file
