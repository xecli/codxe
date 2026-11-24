#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "server_policy.h"
namespace iw5_normal_file
{
// Each observation owns only local copies. Busy abandons the whole sample;
// no native pointer, partial value, or clock is retained for another frame.
struct TypedServerObservationOps
{
    void *user;
    EngineCheck (*metadata)(void *);
    std::uint32_t (*findDvar)(void *, const char *);
    bool (*read)(void *, std::uint32_t, void *, std::size_t);
    ServerClockResult (*clock)(void *);
};
struct TypedServerObservationResult
{
    EngineCheck state;
    EngineSample sample;
    ServerClockResult clock;
    bool clockRead;
    unsigned stage;
};
inline std::uint32_t ObservationBe32(const unsigned char *b)
{
    return (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | b[3];
}
inline EngineCheck ObservationMetadata(const TypedServerObservationOps &o)
{
    const EngineCheck state = o.metadata(o.user);
    return state == EngineReady ? EngineReady : state == EngineBusy ? EngineBusy : EngineInvalid;
}
inline EngineCheck ObservationString(const TypedServerObservationOps &o, std::uint32_t address, const char *expected)
{
    const std::size_t n = std::strlen(expected) + 1u;
    if (!address || n > 64u || address > 0xffffffffu - static_cast<std::uint32_t>(n - 1u))
        return EngineInvalid;
    const EngineCheck before = ObservationMetadata(o);
    if (before != EngineReady)
        return before;
    unsigned char bytes[64];
    if (!o.read(o.user, address, bytes, n))
        return EngineInvalid;
    // An actual failed read or mismatch is terminal. A later Busy cannot erase it.
    if (std::memcmp(bytes, expected, n))
        return EngineInvalid;
    return ObservationMetadata(o);
}
inline EngineCheck ObservationDvar(const TypedServerObservationOps &o, const char *name, unsigned type,
                                   const char *expected, std::uint32_t &out)
{
    out = 0u;
    EngineCheck state = ObservationMetadata(o);
    if (state != EngineReady)
        return state;
    const std::uint32_t address = o.findDvar(o.user, name);
    state = ObservationMetadata(o);
    if (state != EngineReady)
        return state;
    if (!address || address > 0xfffffff4u)
        return EngineInvalid;
    unsigned char record[12];
    if (!o.read(o.user, address, record, sizeof(record)))
        return EngineInvalid;
    if (record[6] != type)
        return EngineInvalid;
    state = ObservationString(o, ObservationBe32(record), name);
    if (state != EngineReady)
        return state;
    const std::uint32_t value = type == 0u ? record[8] : ObservationBe32(record + 8u);
    if (expected)
    {
        state = ObservationString(o, value, expected);
        if (state != EngineReady)
            return state;
    }
    // Publish the scalar only after every required read and typed guard succeeds.
    out = value;
    return EngineReady;
}
inline TypedServerObservationResult ReadTypedServerObservation(const TypedServerObservationOps &o, const char *zone)
{
    TypedServerObservationResult r = {};
    r.state = EngineInvalid;
    if (!o.metadata || !o.findDvar || !o.read || !o.clock || !zone || !zone[0])
        return r;
    std::uint32_t running = 0u, ignored = 0u;
    r.stage = 1u;
    r.state = ObservationDvar(o, "sv_running", 0u, 0, running);
    if (r.state != EngineReady)
        return r;
    if (running != 1u)
    {
        r.state = EngineInvalid;
        return r;
    }
    r.stage = 2u;
    r.state = ObservationDvar(o, "mapname", 7u, zone, ignored);
    if (r.state != EngineReady)
        return r;
    r.stage = 3u;
    r.state = ObservationDvar(o, "g_gametype", 7u, "dm", ignored);
    if (r.state != EngineReady)
        return r;
    r.stage = 4u;
    r.state = ObservationMetadata(o);
    if (r.state != EngineReady)
        return r;
    r.clock = o.clock(o.user);
    r.clockRead = true;
    // Code/read errors remain unqualified and terminal in the existing policy.
    // Do not reinterpret them with a later database-state read.
    if (r.clock.code == ServerClockReady)
    {
        r.stage = 5u;
        r.state = ObservationMetadata(o);
        if (r.state != EngineReady)
            return r;
    }
    r.sample.running = true;
    r.sample.exactMap = true;
    r.sample.exactGametype = true;
    r.sample.progressQualified = r.clock.code == ServerClockReady;
    r.sample.serverProgress = r.clock.value;
    r.stage = 6u;
    r.state = EngineReady;
    return r;
}
} // namespace iw5_normal_file
