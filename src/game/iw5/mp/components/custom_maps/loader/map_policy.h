#pragma once
#include "code_check.h"
namespace iw5_normal_file
{
// All callbacks are trusted, synchronous, no-throw. The enclosing native
// command retains its existing atomic one-use claim and verified main owner.
struct MapExecutionOps
{
    void *user;
    bool (*owner)(void *);
    bool (*environment)(void *);
    bool (*zone)(void *, bool &);
    bool (*submit)(void *);
    bool (*postEnvironment)(void *);
    bool (*lookup)(void *, unsigned, const MapRootWitness &, std::uint32_t &);
    bool (*name)(void *, unsigned, const MapRootWitness &, std::uint32_t);
    bool (*graph)(void *, const std::uint32_t *, unsigned);
};
enum MapRunCode
{
    MapRunExact = 0,
    MapRunRepeat,
    MapRunCallbacks,
    MapRunGuard,
    MapRunPreexistingZone,
    MapRunSubmit,
    MapRunZoneMissing,
    MapRunLookup,
    MapRunGraph,
    MapRunIdentityChanged,
    MapRunName
};
struct MapRunResult
{
    MapRunCode code;
    unsigned phase, index, submitted, lookupCalls, graphPasses;
};
class FixedMapRunPolicy
{
    bool claimed_;

  public:
    FixedMapRunPolicy() : claimed_(false)
    {
    }
    MapRunResult Run(const MapExecutionOps &o, const MapRootWitness *expected, unsigned count)
    {
        MapRunResult r = {MapRunExact, 0, 0, 0, 0, 0};
        if (claimed_)
        {
            r.code = MapRunRepeat;
            return r;
        }
        claimed_ = true;
        if (!expected || count != 10u || !o.owner || !o.environment || !o.zone || !o.submit || !o.postEnvironment ||
            !o.lookup || !o.name || !o.graph)
        {
            r.code = MapRunCallbacks;
            return r;
        }
        // No absent-asset native lookup before submission: even flag0 may wait/pump.
        if (!o.owner(o.user) || !o.environment(o.user))
        {
            r.code = MapRunGuard;
            r.phase = 1;
            return r;
        }
        bool loaded = false;
        if (!o.zone(o.user, loaded))
        {
            r.code = MapRunGuard;
            r.phase = 2;
            return r;
        }
        if (loaded)
        {
            r.code = MapRunPreexistingZone;
            r.phase = 2;
            return r;
        }
        if (!o.environment(o.user) || !o.owner(o.user))
        {
            r.code = MapRunGuard;
            r.phase = 3;
            return r;
        }
        r.phase = 4;
        r.submitted = 1;
        if (!o.submit(o.user))
        {
            r.code = MapRunSubmit;
            return r;
        }
        if (!o.owner(o.user) || !o.postEnvironment(o.user))
        {
            r.code = MapRunGuard;
            r.phase = 5;
            return r;
        }
        if (!o.zone(o.user, loaded))
        {
            r.code = MapRunGuard;
            r.phase = 6;
            return r;
        }
        if (!loaded)
        {
            r.code = MapRunZoneMissing;
            r.phase = 6;
            return r;
        }
        std::uint32_t roots[10] = {};
        for (unsigned pass = 0; pass < 2u; ++pass)
        {
            for (unsigned i = 0; i < count; ++i)
            {
                r.phase = 7u + pass * 3u;
                r.index = i;
                std::uint32_t p = 0;
                ++r.lookupCalls;
                const bool found = o.lookup(o.user, i, expected[i], p);
                // A native lookup can run engine work. Reacquire readiness after it; never
                // hold metadata ownership, manually pump, retry lookup or replay submit.
                if (!o.owner(o.user) || !o.postEnvironment(o.user))
                {
                    r.code = MapRunGuard;
                    r.phase = 8u + pass * 3u;
                    return r;
                }
                if (!found || !p)
                {
                    r.code = MapRunLookup;
                    return r;
                }
                if (pass && p != roots[i])
                {
                    r.code = MapRunIdentityChanged;
                    return r;
                }
                if (!o.name(o.user, i, expected[i], p))
                {
                    r.code = MapRunName;
                    return r;
                }
                roots[i] = p;
            }
            r.phase = 9u + pass * 3u;
            if (!o.graph(o.user, roots, count))
            {
                r.code = MapRunGraph;
                return r;
            }
            ++r.graphPasses;
            if (!o.owner(o.user) || !o.postEnvironment(o.user))
            {
                r.code = MapRunGuard;
                return r;
            }
        }
        r.code = MapRunExact;
        r.phase = 13;
        r.index = 0;
        return r;
    }
};
enum MapNameCode
{
    MapNameExact = 0,
    MapNameType,
    MapNameAddress,
    MapNameRead,
    MapNameLength,
    MapNameMismatch
};
struct MapNameResult
{
    MapNameCode code;
    std::uint32_t address;
    unsigned offset, actual, expected;
};
inline MapNameResult ValidateMapLookupName(const MapValidationOps &o, unsigned type, std::uint32_t payload,
                                           const char *expected)
{
    MapNameResult r = {MapNameExact, payload, 0, 0, 0};
    unsigned offset = 0;
    switch (type)
    {
    case 12:
    case 13:
    case 14:
    case 15:
    case 18:
    case 19:
    case 37:
    case 5:
    case 7:
        break;
    case 8:
        offset = 0x6Cu;
        break;
    default:
        r.code = MapNameType;
        return r;
    }
    if (!expected)
    {
        r.code = MapNameLength;
        return r;
    }
    unsigned n = 0;
    while (n < 128u && expected[n])
        ++n;
    if (!n || n == 128u)
    {
        r.code = MapNameLength;
        return r;
    }
    ++n;
    if (!o.read || !payload || payload > 0xffffffffu - offset || !MapRange(payload + offset, 4u))
    {
        r.code = MapNameAddress;
        return r;
    }
    unsigned char word[4];
    r.address = payload + offset;
    if (!o.read(o.context, r.address, word, 4u))
    {
        r.code = MapNameRead;
        return r;
    }
    const std::uint32_t name = MapBe32(word);
    r.address = name;
    if (!MapRange(name, n))
    {
        r.code = MapNameAddress;
        return r;
    }
    for (unsigned off = 0; off < n;)
    {
        const unsigned count = n - off < 64u ? n - off : 64u;
        unsigned char actual[64];
        r.address = name + off;
        if (!o.read(o.context, r.address, actual, count))
        {
            r.code = MapNameRead;
            return r;
        }
        for (unsigned j = 0; j < count; ++j)
            if (actual[j] != static_cast<unsigned char>(expected[off + j]))
            {
                r.code = MapNameMismatch;
                r.address += j;
                r.offset = off + j;
                r.actual = actual[j];
                r.expected = static_cast<unsigned char>(expected[off + j]);
                return r;
            }
        off += count;
    }
    return r;
}
} // namespace iw5_normal_file
