#pragma once
#include "../../asset_lookup.h"
#include "patch_blueprints.h"
#include "../stock_closure/stock_blueprint.h"
namespace iw5_custom_map_menu
{
namespace patchclosure
{
inline UiReadState CacheCode(UiReadBatch &b)
{
    unsigned char bytes[1032];
    for (unsigned i = 0; i < sizeof(normal_closure::code) / sizeof(normal_closure::code[0]); ++i)
    {
        const normal_closure::Code &w = normal_closure::code[i];
        if (w.size > sizeof(bytes))
            return UiRefused;
        UiReadState s = b.Bytes(w.address, bytes, w.size);
        if (s != UiReady)
            return s;
        if (std::memcmp(bytes, w.bytes, w.size))
            return UiRefused;
    }
    return UiReady;
}
inline UiReadState Qualify(UiReadBatch &b, const PatchAuthority &a, std::uint32_t root, const Graph &g)
{
    if (!a.support || !root || (root & 3u) || !g.count || g.count > 128u || g.edgeCount > 256u)
        return UiRefused;
    std::uint32_t addresses[128] = {}, supports[256] = {};
    addresses[0] = root;
    unsigned char bytes[512];
    for (unsigned pass = 0; pass < 2u; ++pass)
    {
        for (unsigned i = 0; i < g.count; ++i)
        {
            const Node &n = g.nodes[i];
            const std::uint32_t p = addresses[i];
            if (!p || (n.aligned && (p & 3u)) || !n.size || n.size > sizeof(bytes) ||
                std::uint64_t(p) + n.size > 0x100000000ULL)
                return UiRefused;
            UiReadState s = b.Read(p, bytes, n.size);
            if (s != UiReady)
                return s;
            for (unsigned j = 0; j < n.size; ++j)
                if ((bytes[j] & n.mask[j]) != (n.bytes[j] & n.mask[j]))
                    return UiRefused;
            for (unsigned e = 0; e < g.edgeCount; ++e)
            {
                const Edge &edge = g.edges[e];
                if (edge.node != i)
                    continue;
                if (edge.offset + 4u > n.size)
                    return UiRefused;
                const std::uint32_t value = UiReadBatch::Be(bytes + edge.offset);
                if (edge.target == -1)
                {
                    if (value)
                        return UiRefused;
                }
                else if (edge.target == -2)
                {
                    if (!value || (value & 3u))
                        return UiRefused;
                    if (pass && supports[e] != value)
                        return UiRefused;
                    supports[e] = value;
                    s = a.support(a.user, value, edge.source, n.source);
                    if (s != UiReady)
                        return s;
                }
                else
                {
                    if (edge.target < 0 || static_cast<unsigned>(edge.target) >= g.count || !value)
                        return UiRefused;
                    const unsigned t = static_cast<unsigned>(edge.target);
                    if (addresses[t] && addresses[t] != value)
                        return UiRefused;
                    for (unsigned k = 0; k < g.count; ++k)
                        if (k != t && addresses[k] && addresses[k] == value)
                            return UiRefused;
                    addresses[t] = value;
                }
            }
        }
    }
    return UiReady;
}
inline const Graph &For(unsigned route, bool click)
{
    return route ? (click ? click1 : open1) : (click ? click0 : open0);
}
} // namespace patchclosure
} // namespace iw5_custom_map_menu
