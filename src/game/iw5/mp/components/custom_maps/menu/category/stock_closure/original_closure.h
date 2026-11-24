#pragma once
#include "../category_publisher.h"
#include "stock_blueprint.h"
#include "rotation_blueprint.h"
namespace iw5_custom_map_menu
{
namespace normal_closure
{
inline UiReadState CodeReady(UiReadBatch &b)
{
    unsigned char buf[1032];
    for (unsigned i = 0; i < sizeof(code) / sizeof(code[0]); ++i)
    {
        if (code[i].size > sizeof(buf))
            return UiRefused;
        UiReadState s = b.Bytes(code[i].address, buf, code[i].size);
        if (s != UiReady)
            return s;
        if (std::memcmp(buf, code[i].bytes, code[i].size))
            return UiRefused;
    }
    return UiReady;
}
inline UiReadState Graph(UiReadBatch &b, std::uint32_t root, std::uint32_t *addresses, bool repeat,
                         const Node *graphNodes, const Edge *graphEdges, const unsigned char *graphAligned,
                         unsigned count, unsigned edgeCount, unsigned cacheIndex)
{
    if (!root || !count || count > 104u)
        return UiRefused;
    if (repeat && addresses[0] != root)
        return UiRefused;
    addresses[0] = root;
    unsigned char buf[512];
    for (unsigned i = 0; i < count; ++i)
    {
        const Node &n = graphNodes[i];
        const std::uint32_t a = addresses[i];
        if (!a || (graphAligned[i] && (a & 3u)) || std::uint64_t(a) + n.size > 0x100000000ULL || n.size > sizeof(buf))
            return UiRefused;
        UiReadState s = b.Read(a, buf, n.size);
        if (s != UiReady)
            return s;
        for (unsigned j = 0; j < n.size; ++j)
            if ((buf[j] & n.mask[j]) != (n.bytes[j] & n.mask[j]))
                return UiRefused;
        for (unsigned e = 0; e < edgeCount; ++e)
            if (graphEdges[e].node == i)
            {
                const Edge &x = graphEdges[e];
                const std::uint32_t p = UiReadBatch::Be(buf + x.offset);
                if (x.target == 999u)
                {
                    if (p)
                        return UiRefused;
                    continue;
                }
                if (x.target >= count || !p)
                    return UiRefused;
                if (addresses[x.target] && addresses[x.target] != p)
                    return UiRefused;
                for (unsigned k = 0; k < count; ++k)
                    if (k != x.target && addresses[k] && addresses[k] == p)
                        return UiRefused;
                addresses[x.target] = p;
            }
        if (i == cacheIndex)
        {
            const std::uint32_t cached = UiReadBatch::Be(buf);
            std::uint32_t actual = 0;
            s = b.Word(0x836ee58cu, actual);
            if (s != UiReady)
                return s;
            if (!actual || (actual & 3u))
                return UiRefused;
            unsigned char d[12], name[21];
            if ((s = b.Read(actual, d, sizeof(d))) != UiReady)
                return s;
            if (d[6] != 7u || (cached && cached != actual))
                return UiRefused;
            if ((s = b.Read(UiReadBatch::Be(d), name, sizeof(name))) != UiReady)
                return s;
            if (std::memcmp(name, "ui_selectedFeederMap", 21))
                return UiRefused;
        }
    }
    return UiReady;
}
} // namespace normal_closure
// Borrowed original graph only. No engine calls, writes, clone or evaluator.
// Both routes use actual raw Statement80 flags; constant-string flags stay80000000.
inline UiReadState QualifyNormalClosure(const UiReadOps &o, unsigned route, const UiDualSnapshot &s,
                                        const CategoryStockRoute &stock, std::uint32_t currentCallback)
{
    if (route > 1u)
        return UiRefused;
    if (s.routes[route].itemCount != (route ? 48u : 43u) || s.routes[route].items[30] != stock.item || !stock.item ||
        !stock.listBox || !stock.originalEventSet || !currentCallback)
        return UiRefused;
    UiReadBatch b(o);
    UiReadState r = b.Begin();
    if (r != UiReady)
        return r;
    if ((r = normal_closure::CodeReady(b)) != UiReady)
        return r;
    unsigned char item[468];
    if ((r = b.Read(stock.item, item, sizeof(item))) != UiReady)
        return r;
    if (UiReadBatch::Be(item + 256) != 6u || UiReadBatch::Be(item + 308) != s.routes[route].menu ||
        UiReadBatch::Be(item + 376) != 0x3f800000u || UiReadBatch::Be(item + 396) != stock.listBox)
        return UiRefused;
    std::uint32_t callback = 0;
    if ((r = b.Word(stock.listBox + 436u, callback)) != UiReady)
        return r;
    if (callback != currentCallback)
        return UiRefused;
    std::uint32_t addresses[104] = {};
    const normal_closure::Node *nodes = route ? rotation_closure::nodes : normal_closure::nodes;
    const normal_closure::Edge *edges = route ? rotation_closure::edges : normal_closure::edges;
    const unsigned char *aligned = route ? rotation_closure::aligned : normal_closure::aligned;
    const unsigned count = route ? 101u : 40u, edgeCount = route ? 114u : 41u, cacheIndex = route ? 63u : 15u;
    if ((r = normal_closure::Graph(b, stock.originalEventSet, addresses, false, nodes, edges, aligned, count, edgeCount,
                                   cacheIndex)) != UiReady)
        return r;
    if ((r = normal_closure::Graph(b, stock.originalEventSet, addresses, true, nodes, edges, aligned, count, edgeCount,
                                   cacheIndex)) != UiReady)
        return r;
    if ((r = b.Word(stock.listBox + 436u, callback)) != UiReady)
        return r;
    if (callback != currentCallback)
        return UiRefused;
    return b.End();
}
} // namespace iw5_custom_map_menu
