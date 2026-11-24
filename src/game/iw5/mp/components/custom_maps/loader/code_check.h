#pragma once
#include <cstddef>
#include <cstdint>
namespace iw5_normal_file
{
// Fixed-artifact byte witness only. This helper never calls game code, polls,
// allocates, locks, retries, or interprets a host structure as a guest structure.
struct MapRecordWitness
{
    const unsigned char *bytes;
    const unsigned char *mask;
    std::uint32_t size;
};
struct MapPointerWitness
{
    std::uint16_t owner, target;
    std::uint32_t offset;
};
struct MapInteriorWitness
{
    std::uint16_t node, owner;
    std::uint32_t offset;
};
struct MapRootWitness
{
    std::uint16_t node;
    std::uint16_t type;
    const char *name;
};
struct MapRuntimeWitness
{
    std::uint16_t owner;
    std::uint32_t offset, size, alignment;
};
struct MapSlotWitness
{
    std::uint16_t owner;
    std::uint32_t offset;
    unsigned kind;
}; // 0=null,1=serialized edge,2=runtime descriptor
struct MapAlignmentWitness
{
    std::uint16_t node;
    std::uint32_t alignment;
};
struct MapWitness
{
    const MapRecordWitness *nodes;
    unsigned count;
    const MapPointerWitness *edges;
    unsigned edgeCount;
    const MapRootWitness *roots;
    unsigned rootCount;
    const MapInteriorWitness *interiors;
    unsigned interiorCount;
    const MapRuntimeWitness *runtime;
    unsigned runtimeCount;
    const MapSlotWitness *slots;
    unsigned slotCount;
    const MapAlignmentWitness *alignments;
    unsigned alignmentCount;
    unsigned schema;
};
struct MapValidationOps
{
    void *context;
    bool (*read)(void *, std::uint32_t, void *, std::size_t);
};
enum MapValidationCode
{
    MapExact = 0,
    MapSchema,
    MapRootNull,
    MapRead,
    MapAddress,
    MapPointerNull,
    MapPointerConflict,
    MapUnresolved,
    MapByteMismatch
};
struct MapValidationResult
{
    MapValidationCode code;
    unsigned node, offset;
    std::uint32_t actual, expected;
};
inline MapValidationResult MapResult(MapValidationCode c, unsigned n = 0, unsigned o = 0, std::uint32_t a = 0,
                                     std::uint32_t e = 0)
{
    MapValidationResult r = {c, n, o, a, e};
    return r;
}
inline std::uint32_t MapBe32(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
inline bool MapRange(std::uint32_t p, std::uint32_t n)
{
    return p && n && p <= 0xffffffffu - (n - 1u);
}
// Authenticated TU24 82414F94..8241505C writes Material+8..15 after
// type5 collection; getter821F0818 is the canonical 82B4F6D0+index*88 pool.
// For this fixed source sortKey48/flags0 profile, bits29..40 are runtime
// sorted index and bits41..42 classify a technique as0,1,or3; class2 is impossible.
// Wire schema2 remains exact. Runtime schema3 changes only this derived scalar.
inline bool MapMaterialSortByteMismatch(const unsigned char *field, unsigned index, std::uint32_t &expected)
{
    const unsigned char fixedMask[8] = {255u, 255u, 248u, 0u, 31u, 255u, 255u, 255u};
    const unsigned char fixedValue[8] = {96u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    expected = fixedValue[index];
    if ((field[index] & fixedMask[index]) != fixedValue[index])
        return true;
    return index == 2u && (field[2] & 6u) == 4u;
}
// Optional diagnostic observation only; never an input to acceptance.
struct MapDiagnosticResolution
{
    bool eligible;
    unsigned count, runtimeCount;
    std::uint32_t addresses[128], runtimeAddresses[16];
};
inline MapValidationResult ValidateMapWitness(const MapWitness &w, const MapValidationOps &ops,
                                              const std::uint32_t *roots, unsigned rootCount,
                                              MapDiagnosticResolution *diagnostic = 0)
{
    if (diagnostic)
    {
        const MapDiagnosticResolution blank = {};
        *diagnostic = blank;
    }
    const unsigned MaxNodes = 128, MaxEdges = 256, MaxBytes = 32768;
    if (w.schema != 0u && w.schema != 2u && w.schema != 3u)
        return MapResult(MapSchema);
    if (!ops.read || !w.nodes || !w.edges || !w.roots || !roots || !w.count || w.count > MaxNodes ||
        w.edgeCount > MaxEdges || w.rootCount != rootCount || w.interiorCount > 16u ||
        (w.interiorCount && !w.interiors) || rootCount < 7u || rootCount > 16u)
        return MapResult(MapSchema);
    std::uint32_t addresses[MaxNodes] = {};
    unsigned total = 0;
    for (unsigned i = 0; i < w.count; ++i)
    {
        const MapRecordWitness &n = w.nodes[i];
        if (n.size > 8192u || n.size > MaxBytes - total || (n.size && (!n.bytes || !n.mask)))
            return MapResult(MapSchema, i);
        total += n.size;
    }
    for (unsigned i = 0; i < rootCount; ++i)
    {
        const unsigned n = w.roots[i].node;
        if (n >= w.count || !w.roots[i].name)
            return MapResult(MapSchema, n);
        if (!roots[i])
            return MapResult(MapRootNull, n);
        if (addresses[n] && addresses[n] != roots[i])
            return MapResult(MapPointerConflict, n, 0, roots[i], addresses[n]);
        addresses[n] = roots[i];
    }
    for (unsigned i = 0; i < w.interiorCount; ++i)
    {
        const MapInteriorWitness &a = w.interiors[i];
        if (a.node >= w.count || a.owner >= w.count || a.node == a.owner || !w.nodes[a.node].size ||
            a.offset > w.nodes[a.owner].size || w.nodes[a.node].size > w.nodes[a.owner].size - a.offset)
            return MapResult(MapSchema, a.node, a.offset);
    }
    for (unsigned i = 0; i < w.edgeCount; ++i)
    {
        const MapPointerWitness &e = w.edges[i];
        if (e.owner >= w.count || e.target >= w.count || w.nodes[e.owner].size < 4u ||
            e.offset > w.nodes[e.owner].size - 4u)
            return MapResult(MapSchema, e.owner, e.offset);
        for (unsigned j = 0; j < 4u; ++j)
            if (w.nodes[e.owner].mask[e.offset + j])
                return MapResult(MapSchema, e.owner, e.offset + j);
    }

    // Schema2 is a fixed-artifact extension; old general schema remains usable only without extensions.
    if (w.runtimeCount > 16u || w.slotCount > 128u || w.alignmentCount > MaxNodes || (w.runtimeCount && !w.runtime) ||
        (w.slotCount && !w.slots) || (w.alignmentCount && !w.alignments) ||
        ((w.runtimeCount || w.slotCount || w.alignmentCount) && w.schema != 2u && w.schema != 3u))
        return MapResult(MapSchema);
    if ((w.schema == 2u || w.schema == 3u) &&
        (w.count != 67u || w.edgeCount != 97u || w.runtimeCount != 8u || w.slotCount != 63u || w.alignmentCount != 9u))
        return MapResult(MapSchema);
    if (w.schema == 3u)
    {
        if (w.rootCount != 10u || w.interiorCount != 1u)
            return MapResult(MapSchema);
        const auto &material = w.nodes[49];
        if (material.size != 88u || material.bytes[4] != 0u || material.bytes[5] != 48u || material.bytes[67] != 0u ||
            material.mask[4] != 255u || material.mask[5] != 255u || material.mask[67] != 255u)
            return MapResult(MapSchema, 49u);
        for (unsigned i = 8u; i < 16u; ++i)
            if (material.bytes[i] || material.mask[i] != 255u)
                return MapResult(MapSchema, 49u, i);
    }
    unsigned runtimeBytes = 0;
    for (unsigned i = 0; i < w.runtimeCount; ++i)
    {
        const MapRuntimeWitness &d = w.runtime[i];
        if (d.owner >= w.count || w.nodes[d.owner].size < 4u || d.offset > w.nodes[d.owner].size - 4u || !d.size ||
            d.size > 8192u - runtimeBytes || !d.alignment || d.alignment > 4096u || (d.alignment & (d.alignment - 1u)))
            return MapResult(MapSchema, d.owner, d.offset);
        runtimeBytes += d.size;
        for (unsigned j = 0; j < 4u; ++j)
            if (w.nodes[d.owner].mask[d.offset + j])
                return MapResult(MapSchema, d.owner, d.offset + j);
    }
    for (unsigned i = 0; i < w.slotCount; ++i)
    {
        const MapSlotWitness &s = w.slots[i];
        if (s.owner >= w.count || w.nodes[s.owner].size < 4u || s.offset > w.nodes[s.owner].size - 4u || s.kind > 2u)
            return MapResult(MapSchema, s.owner, s.offset);
        for (unsigned j = 0; j < i; ++j)
            if (w.slots[j].owner == s.owner && w.slots[j].offset == s.offset)
                return MapResult(MapSchema, s.owner, s.offset);
        unsigned ec = 0, rc = 0;
        for (unsigned j = 0; j < w.edgeCount; ++j)
            if (w.edges[j].owner == s.owner && w.edges[j].offset == s.offset)
                ++ec;
        for (unsigned j = 0; j < w.runtimeCount; ++j)
            if (w.runtime[j].owner == s.owner && w.runtime[j].offset == s.offset)
                ++rc;
        if ((s.kind == 0u && (ec || rc)) || (s.kind == 1u && (ec != 1u || rc)) || (s.kind == 2u && (rc != 1u || ec)))
            return MapResult(MapSchema, s.owner, s.offset);
        if (s.kind == 0u)
        {
            if (MapBe32(w.nodes[s.owner].bytes + s.offset))
                return MapResult(MapSchema, s.owner, s.offset);
            for (unsigned j = 0; j < 4u; ++j)
                if (w.nodes[s.owner].mask[s.offset + j] != 255u)
                    return MapResult(MapSchema, s.owner, s.offset + j);
        }
    }
    for (unsigned i = 0; i < w.runtimeCount; ++i)
    {
        unsigned found = 0;
        for (unsigned j = 0; j < w.slotCount; ++j)
            if (w.slots[j].owner == w.runtime[i].owner && w.slots[j].offset == w.runtime[i].offset &&
                w.slots[j].kind == 2u)
                ++found;
        if (found != 1u)
            return MapResult(MapSchema, w.runtime[i].owner, w.runtime[i].offset);
    }
    for (unsigned i = 0; i < w.alignmentCount; ++i)
    {
        const auto &a = w.alignments[i];
        if (a.node >= w.count || !a.alignment || a.alignment > 4096u || (a.alignment & (a.alignment - 1u)))
            return MapResult(MapSchema, a.node);
        for (unsigned j = 0; j < i; ++j)
            if (w.alignments[j].node == a.node)
                return MapResult(MapSchema, a.node);
    }
    bool checked[MaxEdges] = {}, aliasChecked[16] = {};
    unsigned remaining = w.edgeCount + w.interiorCount;
    for (unsigned pass = 0; pass < w.count && remaining; ++pass)
    {
        bool progress = false;
        for (unsigned i = 0; i < w.interiorCount; ++i)
        {
            if (aliasChecked[i])
                continue;
            const MapInteriorWitness &a = w.interiors[i];
            if (!addresses[a.owner])
                continue;
            if (addresses[a.owner] > 0xffffffffu - a.offset)
                return MapResult(MapAddress, a.owner, a.offset);
            const std::uint32_t p = addresses[a.owner] + a.offset;
            if (addresses[a.node] && addresses[a.node] != p)
                return MapResult(MapPointerConflict, a.node, a.offset, addresses[a.node], p);
            addresses[a.node] = p;
            aliasChecked[i] = true;
            --remaining;
            progress = true;
        }
        for (unsigned i = 0; i < w.edgeCount; ++i)
        {
            if (checked[i])
                continue;
            const MapPointerWitness &e = w.edges[i];
            if (!addresses[e.owner])
                continue;
            if (addresses[e.owner] > 0xffffffffu - e.offset || !MapRange(addresses[e.owner] + e.offset, 4u))
                return MapResult(MapAddress, e.owner, e.offset);
            unsigned char value[4];
            if (!ops.read(ops.context, addresses[e.owner] + e.offset, value, 4u))
                return MapResult(MapRead, e.owner, e.offset);
            const std::uint32_t p = MapBe32(value);
            if (!p)
                return MapResult(MapPointerNull, e.owner, e.offset);
            if (addresses[e.target] && addresses[e.target] != p)
                return MapResult(MapPointerConflict, e.owner, e.offset, p, addresses[e.target]);
            addresses[e.target] = p;
            checked[i] = true;
            --remaining;
            progress = true;
        }
        if (!progress)
            return MapResult(MapUnresolved);
    }
    if (remaining)
        return MapResult(MapUnresolved);

    for (unsigned i = 0; i < w.alignmentCount; ++i)
    {
        const auto &a = w.alignments[i];
        if (addresses[a.node] & (a.alignment - 1u))
            return MapResult(MapAddress, a.node, 0, addresses[a.node], a.alignment);
    }
    std::uint32_t runtimeAddresses[16] = {};
    for (unsigned i = 0; i < w.runtimeCount; ++i)
    {
        const auto &d = w.runtime[i];
        if (!MapRange(addresses[d.owner], w.nodes[d.owner].size) || addresses[d.owner] > 0xffffffffu - d.offset)
            return MapResult(MapAddress, d.owner, d.offset);
        unsigned char value[4];
        if (!ops.read(ops.context, addresses[d.owner] + d.offset, value, 4u))
            return MapResult(MapRead, d.owner, d.offset);
        const std::uint32_t p = MapBe32(value);
        if (!p || p == 0xffffffffu)
            return MapResult(MapPointerNull, d.owner, d.offset, p);
        if ((p & (d.alignment - 1u)) || !MapRange(p, d.size))
            return MapResult(MapAddress, d.owner, d.offset, p, d.alignment);
        runtimeAddresses[i] = p;
        for (unsigned o = 0; o < d.size;)
        {
            const unsigned n = d.size - o < 64u ? d.size - o : 64u;
            unsigned char scratch[64];
            if (!ops.read(ops.context, p + o, scratch, n))
                return MapResult(MapRead, d.owner, d.offset, p + o, d.size);
            o += n;
        }
    }

    // Preserve the original validator control flow and first-failure result.
    // This bounded snapshot is eligible only for a separate refusal observer.
    if (diagnostic && (w.schema == 2u || w.schema == 3u))
    {
        diagnostic->count = w.count;
        diagnostic->runtimeCount = w.runtimeCount;
        for (unsigned i = 0; i < w.count; ++i)
            diagnostic->addresses[i] = addresses[i];
        for (unsigned i = 0; i < w.runtimeCount; ++i)
            diagnostic->runtimeAddresses[i] = runtimeAddresses[i];
        diagnostic->eligible = true;
    }
    for (unsigned i = 0; i < w.count; ++i)
    {
        const MapRecordWitness &n = w.nodes[i];
        if (!addresses[i])
            return MapResult(MapUnresolved, i);
        if (n.size && !MapRange(addresses[i], n.size))
            return MapResult(MapAddress, i);
        for (unsigned o = 0; o < n.size;)
        {
            const unsigned count = (n.size - o < 64u ? n.size - o : 64u);
            unsigned char actual[64];
            if (!ops.read(ops.context, addresses[i] + o, actual, count))
                return MapResult(MapRead, i, o);
            for (unsigned j = 0; j < count; ++j)
            {
                if (w.schema == 3u && i == 49u && o + j >= 8u && o + j < 16u)
                {
                    std::uint32_t expected = 0;
                    if (MapMaterialSortByteMismatch(actual + 8u, o + j - 8u, expected))
                        return MapResult(MapByteMismatch, i, o + j, actual[j], expected);
                }
                else if ((actual[j] & n.mask[o + j]) != (n.bytes[o + j] & n.mask[o + j]))
                    return MapResult(MapByteMismatch, i, o + j, actual[j], n.bytes[o + j]);
            }
            o += count;
        }
    }
    // Re-read every pointer after byte validation; changes are refusal, not retry.
    for (unsigned i = 0; i < w.edgeCount; ++i)
    {
        const MapPointerWitness &e = w.edges[i];
        unsigned char value[4];
        if (!ops.read(ops.context, addresses[e.owner] + e.offset, value, 4u))
            return MapResult(MapRead, e.owner, e.offset);
        const std::uint32_t p = MapBe32(value);
        if (p != addresses[e.target])
            return MapResult(MapPointerConflict, e.owner, e.offset, p, addresses[e.target]);
    }
    for (unsigned i = 0; i < w.runtimeCount; ++i)
    {
        const auto &d = w.runtime[i];
        unsigned char value[4];
        if (!ops.read(ops.context, addresses[d.owner] + d.offset, value, 4u))
            return MapResult(MapRead, d.owner, d.offset);
        const auto p = MapBe32(value);
        if (p != runtimeAddresses[i])
            return MapResult(MapPointerConflict, d.owner, d.offset, p, runtimeAddresses[i]);
    }
    return MapResult(MapExact);
}
} // namespace iw5_normal_file
