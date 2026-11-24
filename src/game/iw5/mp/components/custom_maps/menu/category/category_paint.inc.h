#pragma once
#include "category.h"
#include <cstring>
#include <cstddef>
namespace iw5_custom_map_menu
{
// Display identity only. This performs no asset lookup, native script or shared
// store. Expected fields are comparisons, never cached permission to dereference.
struct PaintRoute
{
    std::uint32_t menu, menuData, name, index, itemCount, table, item, listBox, wrapperSet, wrapperTable,
        wrapperHandler, wrapperScript, originalEventSet;
};
struct PaintExpected
{
    std::uint32_t context, registryCount, ownedMenu, arenaBase, arenaBytes, mapCountAddress, firstRecord, filterOffset;
    PaintRoute routes[2];
};
struct PaintOps
{
    void *user;
    bool (*identity)(void *);
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
};
namespace native_paint
{
inline std::uint32_t Be(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
inline bool Span(std::uint32_t p, std::size_t n)
{
    return p && n && std::uint64_t(p) + n <= 0x100000000ULL;
}
inline bool Read(const PaintOps &o, std::uint32_t p, unsigned char *b, std::size_t n)
{
    return o.read && b && n <= 512u && Span(p, n) && o.read(o.user, p, b, n);
}
inline bool Word(const PaintOps &o, std::uint32_t p, std::uint32_t &v)
{
    unsigned char b[4];
    if (!Read(o, p, b, 4))
        return false;
    v = Be(b);
    return true;
}
inline bool Equal(const PaintOps &o, std::uint32_t p, const char *s)
{
    unsigned char b[64];
    const std::size_t n = std::strlen(s) + 1u;
    return n <= sizeof(b) && Read(o, p, b, n) && !std::memcmp(b, s, n);
}
inline bool In(const PaintExpected &e, std::uint32_t p, std::size_t n)
{
    return e.arenaBase && e.arenaBytes && p >= e.arenaBase && Span(p, n) &&
           std::uint64_t(p) + n <= std::uint64_t(e.arenaBase) + e.arenaBytes;
}
struct PaintDvar
{
    std::uint32_t object;
    unsigned char header[12];
};
struct Stamp
{
    CategoryView view;
    std::uint32_t registryCount, owned, stackCount, stack[16], menus[2][5], items[2][6], mapCount, filters[128];
    PaintDvar dvars[3];
};
inline bool Dvar(const PaintOps &o, std::uint32_t global, const char *name, unsigned type, PaintDvar &d)
{
    return Word(o, global, d.object) && Read(o, d.object, d.header, 12u) && d.header[6] == type &&
           Equal(o, Be(d.header), name);
}
inline bool Once(const PaintOps &o, const PaintExpected &e, Stamp &s)
{
    std::memset(&s, 0, sizeof(s));
    if (e.context != 0x836E5AF8u || !e.registryCount || e.registryCount >= 640u || !In(e, e.ownedMenu, 188u))
        return false;
    if (!Word(o, e.context + 0xA34u, s.registryCount) || s.registryCount != e.registryCount + 1u ||
        !Word(o, e.context + 0x34u + e.registryCount * 4u, s.owned) || s.owned != e.ownedMenu)
        return false;
    if (!Word(o, e.context + 0xA78u, s.stackCount) || !s.stackCount || s.stackCount > 16u)
        return false;
    if (!Read(o, e.context + 0xA38u, reinterpret_cast<unsigned char *>(s.stack), s.stackCount * 4u))
        return false;
    for (unsigned i = 0; i < s.stackCount; ++i)
    {
        const unsigned char *b = reinterpret_cast<const unsigned char *>(s.stack) + 4u * i;
        s.stack[i] = Be(b);
    }
    unsigned route = 2u;
    for (unsigned k = 0; k < 2u; ++k)
    {
        const PaintRoute &r = e.routes[k];
        if (r.index >= e.registryCount || r.itemCount != (k ? 48u : 43u) || !Span(r.menu, 188u) ||
            !Span(r.table, r.itemCount * 4u) || !Span(r.item, 468u) || !Span(r.listBox, 476u))
            return false;
        std::uint32_t actual = 0;
        if (!Word(o, e.context + 0x34u + r.index * 4u, actual) || actual != r.menu || !Word(o, r.menu, s.menus[k][0]) ||
            s.menus[k][0] != r.menuData || !Word(o, r.menu + 4u, s.menus[k][1]) || s.menus[k][1] != r.name ||
            !Equal(o, r.name, k ? "settings_map_rotation" : "settings_map") || !Word(o, r.menu + 180u, s.menus[k][2]) ||
            s.menus[k][2] != r.itemCount || !Word(o, r.menu + 184u, s.menus[k][3]) || s.menus[k][3] != r.table ||
            !Word(o, r.table + 120u, s.menus[k][4]) || s.menus[k][4] != r.item)
            return false;
        if (!Word(o, r.item + 256u, s.items[k][4]) || s.items[k][4] != 6u || !Word(o, r.item + 376u, s.items[k][5]) ||
            s.items[k][5] != 0x3F800000u || !Word(o, r.item + 308u, s.items[k][0]) || s.items[k][0] != r.menu ||
            !Word(o, r.item + 396u, s.items[k][1]) || s.items[k][1] != r.listBox ||
            !Word(o, r.listBox + 436u, s.items[k][2]) || s.items[k][2] != r.wrapperSet ||
            !Word(o, r.item + 380u, s.items[k][3]))
            return false;
        if (!In(e, r.wrapperSet, 8u) || !In(e, r.wrapperTable, 4u) || !In(e, r.wrapperHandler, 8u) ||
            !In(e, r.wrapperScript, sizeof("\"execNow\" \"iw5_custom_maps_route\" ;")))
            return false;
        unsigned char set[8], handler[8];
        if (!Read(o, r.wrapperSet, set, 8u) || Be(set) != 1u || Be(set + 4u) != r.wrapperTable ||
            !Word(o, r.wrapperTable, actual) || actual != r.wrapperHandler || !Read(o, r.wrapperHandler, handler, 8u) ||
            Be(handler) != r.wrapperScript || Be(handler + 4u) ||
            !Equal(o, r.wrapperScript, "\"execNow\" \"iw5_custom_maps_route\" ;"))
            return false;
    }
    // Keep an underlying registered stock parent identified while native modal
    // menus or the owned child page are drawn above it. No top-menu assumption.
    for (unsigned i = 0; i < s.stackCount; ++i)
        for (unsigned k = 0; k < 2u; ++k)
            if (s.stack[i] == e.routes[k].menu)
                route = k;
    if (route >= 2u)
        return false;
    const PaintRoute &r = e.routes[route];
    CategoryView &v = s.view;
    v.route = route;
    v.localClient = 0u;
    v.cursor = s.items[route][3];
    v.context = e.context;
    v.menu = r.menu;
    v.item = r.item;
    v.listBox = r.listBox;
    v.originalEventSet = r.originalEventSet;
    v.ownerCurrent = true;
    v.titleCurrent = true;
    v.callbacksBound = true;
    v.publicationCurrent = true;
    if (!Dvar(o, 0x830CDB9Cu, "accessToSubscriberContent", 0u, s.dvars[0]) ||
        !Dvar(o, 0x836E5AB4u, "ui_showDLCMaps", 0u, s.dvars[1]) ||
        !Dvar(o, 0x836EE58Cu, "ui_selectedFeederMap", 7u, s.dvars[2]) || s.dvars[0].header[8] > 1u ||
        s.dvars[1].header[8] > 1u)
        return false;
    v.subscriberSyntheticAvailable = s.dvars[0].header[8] != 0u;
    v.showDlcMaps = s.dvars[1].header[8] != 0u;
    const std::uint32_t selected = Be(s.dvars[2].header + 8u);
    bool terminated = false;
    for (unsigned i = 0; i < 64u; ++i)
    {
        unsigned char c = 0;
        if (!Read(o, selected + i, &c, 1u))
            return false;
        v.selectedMap[i] = static_cast<char>(c);
        if (!c)
        {
            terminated = true;
            break;
        }
    }
    if (!terminated)
        return false;
    if (!Word(o, e.mapCountAddress, s.mapCount) || !s.mapCount || s.mapCount > 128u)
        return false;
    if (!v.showDlcMaps)
    {
        unsigned visible = v.subscriberSyntheticAvailable ? 1u : 0u;
        for (unsigned i = 0; i < s.mapCount; ++i)
        {
            if (!Word(o, e.firstRecord + i * 0xA78u + e.filterOffset, s.filters[i]))
                return false;
            if (!s.filters[i])
                ++visible;
        }
        v.visibleCount = visible;
        // Mapping authority describes the visible mapping, not a cursor lease.
        // A transient native cursor cannot rename synthetic0. Activate independently
        // requires the complete fresh observer/stock closure and valid cursor.
        v.countIndexQualified = visible != 0u;
    }
    return true;
}
} // namespace native_paint
inline bool CaptureNativeCategoryPaint(const PaintOps &o, const PaintExpected &e, CategoryView &out)
{
    out = CategoryView();
    if (!o.identity || !o.identity(o.user))
        return false;
    native_paint::Stamp a = {}, b = {};
    if (!native_paint::Once(o, e, a) || !native_paint::Once(o, e, b) || std::memcmp(&a, &b, sizeof(a)) ||
        !o.identity(o.user))
        return false;
    out = a.view;
    return true;
}
} // namespace iw5_custom_map_menu
