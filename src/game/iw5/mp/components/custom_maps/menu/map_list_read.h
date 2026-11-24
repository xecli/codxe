#pragma once
#include "asset_lookup.h"
namespace iw5_custom_map_menu
{
class ReadOnlyUiDualAdapter
{
    const UiReadOps &o_;
    const PatchAuthority &a_;
    bool inspecting_;
    ReadOnlyUiDualAdapter(const ReadOnlyUiDualAdapter &);
    ReadOnlyUiDualAdapter &operator=(const ReadOnlyUiDualAdapter &);
    struct Scope
    {
        bool &b;
        explicit Scope(bool &x) : b(x)
        {
            b = true;
        }
        ~Scope()
        {
            b = false;
        }

      private:
        Scope(const Scope &);
        Scope &operator=(const Scope &);
    };
    static std::uint32_t Be(const unsigned char *p)
    {
        return UiReadBatch::Be(p);
    }
    static bool Pointer(std::uint32_t p, std::size_t n)
    {
        return p && !(p & 3u) && p != 0xfffffffcu && std::uint64_t(p) + n <= 0x100000000ULL;
    }
    UiReadState Code(UiReadBatch &b)
    {
        unsigned char a[512];
        for (unsigned i = 0; i < sizeof(UiCodeWindows) / sizeof(UiCodeWindows[0]); ++i)
        {
            const UiCodeWindow &w = UiCodeWindows[i];
            if (w.count > sizeof(a))
                return UiRefused;
            UiReadState s = b.Read(w.address, a, w.count);
            if (s != UiReady)
                return s;
            if (std::memcmp(a, w.bytes, w.count))
                return UiRefused;
        }
        return UiReady;
    }

  public:
    explicit ReadOnlyUiDualAdapter(const UiReadOps &o, const PatchAuthority &a) : o_(o), a_(a), inspecting_(false)
    {
    }
    UiReadState Inspect(unsigned client, UiDualSnapshot &out)
    {
        out = UiDualSnapshot();
        if (client || !a_.resolvePair)
            return UiRefused;
        std::uint32_t resolved[2] = {};
        UiReadState resolvedState = a_.resolvePair(a_.user, resolved);
        if (resolvedState != UiReady)
            return resolvedState;
        if (!resolved[0] || !resolved[1] || resolved[0] == resolved[1])
            return UiRefused;
        if (inspecting_)
            return UiPending;
        Scope active(inspecting_);
        UiReadBatch b(o_);
        UiReadState s = b.Begin();
        if (s != UiReady)
            return s;
        s = Code(b);
        if (s != UiReady)
            return s;
        UiDualSnapshot x = {};
        x.context = 0x836e5af8u;
        s = b.Word(x.context + 0xa34u, x.registryCount);
        if (s != UiReady)
            return s;
        if (!x.registryCount)
            return UiPending;
        if (x.registryCount > 640u)
            return UiRefused;
        unsigned char registry[2560];
        const unsigned rn = x.registryCount * 4u;
        s = b.Bytes(x.context + 0x34u, registry, rn);
        if (s != UiReady)
            return s;
        unsigned found[2] = {};
        std::uint32_t names[2] = {};
        for (unsigned i = 0; i < x.registryCount; ++i)
        {
            const std::uint32_t menu = Be(registry + i * 4u);
            x.registry[i] = menu;
            if (!Pointer(menu, 188u))
                return UiRefused;
            unsigned char h[8], name[22];
            s = b.Read(menu, h, 8);
            if (s != UiReady)
                return s;
            s = b.Read(Be(h + 4), name, sizeof(name));
            if (s != UiReady)
                return s;
            for (unsigned route = 0; route < 2u; ++route)
            {
                const char *target = UiRouteName(route);
                if (!std::memcmp(name, target, std::strlen(target) + 1u))
                {
                    if (++found[route] != 1u)
                        return UiRefused;
                    x.routes[route].menu = menu;
                    x.routes[route].index = i;
                    names[route] = Be(h + 4);
                }
            }
        }
        if (found[0] != 1u || found[1] != 1u)
            return UiPending;
        if (x.routes[0].menu == x.routes[1].menu || x.routes[0].menu != resolved[0] || x.routes[1].menu != resolved[1])
            return UiRefused;
        unsigned char itemBytes[2][256];
        for (unsigned k = 0; k < 2u; ++k)
        {
            UiRoute &r = x.routes[k];
            s = b.Read(r.menu, r.menuWire, 188);
            if (s != UiReady)
                return s;
            if (Be(r.menuWire + 4) != names[k])
                return UiPending;
            r.itemCount = Be(r.menuWire + 0xb4);
            r.itemsAddress = Be(r.menuWire + 0xb8);
            if (r.itemCount != UiStockCount(k) || !Pointer(r.itemsAddress, r.itemCount * 4u))
                return UiRefused;
            s = b.Read(r.itemsAddress, itemBytes[k], r.itemCount * 4u);
            if (s != UiReady)
                return s;
            for (unsigned i = 0; i < r.itemCount; ++i)
            {
                r.items[i] = Be(itemBytes[k] + 4u * i);
                if (!Pointer(r.items[i], 468u))
                    return UiRefused;
            }
        }
        for (unsigned k = 0; k < 2u; ++k)
        {
            const PatchRoute &p = *PatchRouteProfile(k);
            unsigned char feeder[468];
            s = b.Read(x.routes[k].items[p.feeder], feeder, sizeof(feeder));
            if (s != UiReady)
                return s;
            if (!PatchRouteFields(k, x.routes[k].itemCount, p.feeder, Be(feeder + 256u), Be(feeder + 376u)) ||
                Be(feeder + 308u) != x.routes[k].menu || !Pointer(Be(feeder + 396u), 476u))
                return UiRefused;
        }
        s = b.Word(0x836ee5ecu, x.boldFont);
        if (s != UiReady)
            return s;
        if (!Pointer(x.boldFont, 4))
            return UiRefused;
        std::uint32_t fontName = 0;
        s = b.Word(x.boldFont, fontName);
        if (s != UiReady)
            return s;
        static const char bold[] = "fonts/boldFont";
        unsigned char font[sizeof(bold)];
        s = b.Read(fontName, font, sizeof(font));
        if (s != UiReady)
            return s;
        if (std::memcmp(font, bold, sizeof(bold)))
            return UiRefused;
        std::uint32_t count = 0, f = 0, fn = 0;
        s = b.Word(x.context + 0xa34u, count);
        if (s != UiReady)
            return s;
        s = b.Word(0x836ee5ecu, f);
        if (s != UiReady)
            return s;
        s = b.Word(x.boldFont, fn);
        if (s != UiReady)
            return s;
        if (count != x.registryCount || f != x.boldFont || fn != fontName)
            return UiPending;
        unsigned char again[2560];
        s = b.Bytes(x.context + 0x34u, again, rn);
        if (s != UiReady)
            return s;
        if (std::memcmp(registry, again, rn))
            return UiPending;
        for (unsigned k = 0; k < 2u; ++k)
        {
            const UiRoute &r = x.routes[k];
            s = b.Read(r.menu, again, 188);
            if (s != UiReady)
                return s;
            if (std::memcmp(again, r.menuWire, 188))
                return UiPending;
            s = b.Read(r.itemsAddress, again, r.itemCount * 4u);
            if (s != UiReady)
                return s;
            if (std::memcmp(again, itemBytes[k], r.itemCount * 4u))
                return UiPending;
            const unsigned n = static_cast<unsigned>(std::strlen(UiRouteName(k)) + 1u);
            s = b.Read(names[k], again, n);
            if (s != UiReady)
                return s;
            if (std::memcmp(again, UiRouteName(k), n))
                return UiPending;
        }
        s = b.Read(fontName, again, sizeof(bold));
        if (s != UiReady)
            return s;
        if (std::memcmp(again, bold, sizeof(bold)))
            return UiPending;
        std::uint32_t resolvedAgain[2] = {};
        s = a_.resolvePair(a_.user, resolvedAgain);
        if (s != UiReady)
            return s;
        if (resolvedAgain[0] != resolved[0] || resolvedAgain[1] != resolved[1])
            return UiPending;
        s = Code(b);
        if (s != UiReady)
            return s;
        s = b.End();
        if (s == UiReady)
            out = x;
        return s;
    }
    UiReadState Bold(BoldFont &out)
    {
        out = BoldFont();
        UiDualSnapshot s = {};
        UiReadState r = Inspect(0, s);
        if (r == UiReady)
        {
            out.fontEnum = 4;
            out.assetName = "fonts/boldFont";
            out.nativeMappingQualified = true;
        }
        return r;
    }
};
} // namespace iw5_custom_map_menu
