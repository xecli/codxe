#pragma once
#include "server_sample.h"
namespace iw5_normal_file
{
// The root assets every map zone owns, by asset type: six world assets named maps/mp/<zone>.d3dbsp and the map
// script maps/mp/<zone>. The names are made from the zone the observation is asked about.
static const unsigned UnloadRootTypes[7] = {12u, 13u, 14u, 15u, 18u, 19u, 37u};
inline bool UnloadRootName(const char *zone, unsigned ordinal, char *out, std::size_t bytes)
{
    static const char prefix[] = "maps/mp/", world[] = ".d3dbsp";
    const std::size_t n = zone ? std::strlen(zone) : 0u, tail = ordinal < 6u ? sizeof(world) - 1u : 0u;
    if (!n || ordinal >= 7u || sizeof(prefix) - 1u + n + tail + 1u > bytes)
        return false;
    std::memcpy(out, prefix, sizeof(prefix) - 1u);
    std::memcpy(out + sizeof(prefix) - 1u, zone, n);
    std::memcpy(out + sizeof(prefix) - 1u + n, world, tail);
    out[sizeof(prefix) - 1u + n + tail] = 0;
    return true;
}
struct UnloadObservationOps
{
    void *user;
    EngineCheck (*metadata)(void *);
    std::uint32_t (*findDvar)(void *, const char *);
    bool (*read)(void *, std::uint32_t, void *, std::size_t);
    std::uint32_t (*frontend)(void *);
    bool (*zoneLoaded)(void *, const char *);
    EngineCheck (*entryAbsent)(void *, unsigned, const char *, bool &);
    const char *zone; // the usermap zone last started; empty when none was
};
struct UnloadObservation
{
    EngineCheck state;
    unsigned stage, absentRoots;
    bool serverOff, frontendReady, zoneAbsent;
};
inline EngineCheck UnloadMetadata(const UnloadObservationOps &o)
{
    const EngineCheck r = o.metadata(o.user);
    return r == EngineReady ? EngineReady : r == EngineBusy ? EngineBusy : EngineInvalid;
}
// Optional diagnostics copy values from existing calls only. Valid bits mean
// running=1, bounded frontend bytes=2, zone result=4, ready entry result=8,
// entry callback result=16 (including Busy/Invalid).
// frontendReadFlags: returned=1, five-byte read attempted=2, succeeded=4.
// frontendAddress is a diagnostic scalar only and is never reused for reads.
// They never populate the acceptance flags or retain native pointers.
struct UnloadObservationDetails
{
    unsigned valid;
    std::uint32_t running, frontendWord;
    unsigned frontendTail, zoneLoaded, rootOrdinal, rootAbsent, rootState;
    std::uint32_t frontendAddress;
    unsigned frontendReadFlags;
};
inline UnloadObservation ReadUnloadObservation(const UnloadObservationOps &o, UnloadObservationDetails *details = 0)
{
    if (details)
    {
        const UnloadObservationDetails fresh = {};
        *details = fresh;
    }
    UnloadObservation r = {};
    r.state = EngineInvalid;
    if (!o.metadata || !o.findDvar || !o.read || !o.frontend || !o.zoneLoaded || !o.entryAbsent)
        return r;
    // Every pointer and partial flag belongs to this one call. Publish only the
    // final complete snapshot; Busy abandons all of it and next frame starts over.
    const TypedServerObservationOps dvars = {o.user, o.metadata, o.findDvar, o.read, 0};
    std::uint32_t running = 0u;
    r.stage = 1u;
    r.state = ObservationDvar(dvars, "sv_running", 0u, 0, running);
    if (r.state != EngineReady)
        return r;
    if (details)
    {
        details->running = running;
        details->valid |= 1u;
    }
    if (running > 1u)
    {
        r.state = EngineInvalid;
        return r;
    }
    if (running)
    {
        r.state = EngineBusy;
        return r;
    }
    r.stage = 2u;
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    const std::uint32_t top = o.frontend(o.user);
    if (details)
    {
        details->frontendAddress = top;
        details->frontendReadFlags = 1u;
    }
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    // An empty frontend stack is unqualified pending, never an absence sample.
    // Keep every non-null range/read failure terminal and retain the deadline.
    if (!top)
    {
        r.state = EngineBusy;
        return r;
    }
    if (top > 0xfffffffbu)
    {
        r.state = EngineInvalid;
        return r;
    }
    unsigned char mainName[5];
    if (details)
        details->frontendReadFlags |= 2u;
    const bool frontendRead = o.read(o.user, top, mainName, sizeof(mainName));
    if (details && frontendRead)
        details->frontendReadFlags |= 4u;
    if (!frontendRead)
    {
        r.state = EngineInvalid;
        return r;
    }
    if (details)
    {
        details->frontendWord = (std::uint32_t(mainName[0]) << 24) | (std::uint32_t(mainName[1]) << 16) |
                                (std::uint32_t(mainName[2]) << 8) | mainName[3];
        details->frontendTail = mainName[4];
        details->valid |= 2u;
    }
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    if (std::memcmp(mainName, "main", 5u))
    {
        // Only the exact supported offline menu may qualify alongside exact main.
        // The five-byte snapshot selects this branch; it never accepts a prefix.
        if (std::memcmp(mainName, "menu_", 5u))
        {
            r.state = EngineBusy;
            return r;
        }
        if (top > 0xfffffff0u)
        {
            r.state = EngineInvalid;
            return r;
        }
        unsigned char offlineName[16];
        if (!o.read(o.user, top, offlineName, sizeof(offlineName)))
        {
            r.state = EngineInvalid;
            return r;
        }
        r.state = UnloadMetadata(o);
        if (r.state != EngineReady)
            return r;
        if (std::memcmp(offlineName, "menu_systemlink", 16u))
        {
            r.state = EngineBusy;
            return r;
        }
    }
    r.stage = 3u;
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    const bool started = o.zone && o.zone[0];
    const bool loaded = started && o.zoneLoaded(o.user, o.zone);
    if (details)
    {
        details->zoneLoaded = loaded ? 1u : 0u;
        details->valid |= 4u;
    }
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    if (loaded)
    {
        r.state = EngineBusy;
        return r;
    }
    for (unsigned i = 0; started && i < 7u; ++i)
    {
        if (details)
        {
            details->rootOrdinal = i + 1u;
            details->valid &= ~24u;
            details->rootAbsent = 0u;
            details->rootState = static_cast<unsigned>(EngineInvalid);
        }
        r.stage = 4u + i;
        r.state = UnloadMetadata(o);
        if (r.state != EngineReady)
            return r;
        bool absent = false;
        char rootName[48];
        const EngineCheck entry = UnloadRootName(o.zone, i, rootName, sizeof(rootName))
                                      ? o.entryAbsent(o.user, UnloadRootTypes[i], rootName, absent)
                                      : EngineInvalid;
        if (details)
        {
            details->valid |= 16u;
            details->rootState = static_cast<unsigned>(entry);
            if (entry == EngineReady)
            {
                details->rootAbsent = absent ? 1u : 0u;
                details->valid |= 8u;
            }
        }
        // Actual guard/read/identity failures cannot be excused by a later Busy.
        if (entry != EngineReady)
        {
            r.state = entry == EngineBusy ? EngineBusy : EngineInvalid;
            return r;
        }
        r.state = UnloadMetadata(o);
        if (r.state != EngineReady)
            return r;
        if (!absent)
        {
            r.state = EngineBusy;
            return r;
        }
    }
    r.stage = 11u;
    r.state = UnloadMetadata(o);
    if (r.state != EngineReady)
        return r;
    r.serverOff = true;
    r.frontendReady = true;
    r.zoneAbsent = true;
    r.absentRoots = 7u;
    return r;
}
enum UnloadPhase
{
    UnloadDormant,
    UnloadRequest,
    UnloadObserve,
    UnloadExact,
    UnloadRefused
};
enum UnloadFailure
{
    UnloadNoFailure,
    UnloadBadOps,
    UnloadWrongOwner,
    UnloadDeadline,
    UnloadBadFrame,
    UnloadRequestFailed,
    UnloadObservationFailed
};
struct UnloadResult
{
    UnloadPhase phase;
    UnloadFailure failure;
    unsigned requests, observations, frames;
    std::uint32_t lastFrame;
};
struct UnloadPolicyOps
{
    void *user;
    bool (*owner)(void *);
    EngineCheck (*requestReady)(void *);
    EngineCheck (*requestOnce)(void *, bool &issued);
    UnloadObservation (*observe)(void *);
};
class NormalUnloadPolicy
{
    UnloadResult r_;
    std::uint32_t begin_;
    bool began_;
    void refuse(UnloadFailure f)
    {
        r_.failure = f;
        r_.phase = UnloadRefused;
    }
    bool owner(const UnloadPolicyOps &o)
    {
        if (o.owner(o.user))
            return true;
        refuse(UnloadWrongOwner);
        return false;
    }

  public:
    NormalUnloadPolicy() : begin_(0), began_(false)
    {
        UnloadResult z = {};
        r_ = z;
        r_.phase = UnloadDormant;
    }
    const UnloadResult &result() const
    {
        return r_;
    }
    bool arm()
    {
        if (r_.phase != UnloadDormant)
            return false;
        r_.phase = UnloadRequest;
        return true;
    }
    const UnloadResult &frame(const UnloadPolicyOps &o, std::uint32_t frame, std::uint32_t now)
    {
        if (r_.phase == UnloadDormant || r_.phase == UnloadExact || r_.phase == UnloadRefused)
            return r_;
        if (!o.owner || !o.requestReady || !o.requestOnce || !o.observe)
        {
            refuse(UnloadBadOps);
            return r_;
        }
        if (!owner(o))
            return r_;
        if (!frame || (began_ && frame <= r_.lastFrame))
        {
            refuse(UnloadBadFrame);
            return r_;
        }
        if (!began_)
        {
            begin_ = now;
            began_ = true;
        }
        r_.lastFrame = frame;
        if (++r_.frames > 7200u || static_cast<std::uint32_t>(now - begin_) >= 120000u)
        {
            refuse(UnloadDeadline);
            return r_;
        }
        if (r_.phase == UnloadRequest)
        {
            const EngineCheck ready = o.requestReady(o.user);
            if (!owner(o))
                return r_;
            if (ready == EngineBusy)
                return r_;
            if (ready != EngineReady)
            {
                refuse(UnloadRequestFailed);
                return r_;
            }
            bool issued = false;
            const EngineCheck request = o.requestOnce(o.user, issued);
            if (issued)
                ++r_.requests;
            if (!owner(o))
                return r_;
            if (request == EngineBusy && !issued)
                return r_;
            if (request != EngineReady || !issued)
            {
                refuse(UnloadRequestFailed);
                return r_;
            }
            r_.phase = UnloadObserve;
            return r_;
        }
        const UnloadObservation observed = o.observe(o.user);
        if (!owner(o))
            return r_;
        if (observed.state == EngineBusy)
            return r_;
        if (observed.state != EngineReady || !observed.serverOff || !observed.frontendReady || !observed.zoneAbsent ||
            observed.absentRoots != 7u)
        {
            refuse(UnloadObservationFailed);
            return r_;
        }
        if (++r_.observations == 2u)
            r_.phase = UnloadExact;
        return r_;
    }
};
} // namespace iw5_normal_file
