#pragma once
#include "map_list_read.h"
#include "category/patched_closure/qualify.h"
namespace iw5_custom_map_menu
{
class NativeUiDualOpen
{
    const UiReadOps &o_;
    const PatchAuthority &a_;
    NativeUiDualOpen(const NativeUiDualOpen &);
    NativeUiDualOpen &operator=(const NativeUiDualOpen &);
    static std::uint32_t Be(const unsigned char *p)
    {
        return UiReadBatch::Be(p);
    }
    static bool Ptr(std::uint32_t p, unsigned n)
    {
        return p && !(p & 3u) && std::uint64_t(p) + n <= 0x100000000ULL;
    }
    UiReadState Text(UiReadBatch &b, std::uint32_t p, const char *w)
    {
        unsigned char s[128];
        const unsigned n = static_cast<unsigned>(std::strlen(w) + 1u);
        if (n > 128u)
            return UiRefused;
        UiReadState r = b.Read(p, s, n);
        return r != UiReady ? r : std::memcmp(s, w, n) ? UiRefused : UiReady;
    }
    UiReadState Original(UiReadBatch &b, UiOpenSnapshot &out, unsigned route)
    {
        if (route > 1u || out.count != UiOriginalOpenCount(route))
            return UiRefused;
        UiReadState r = patchclosure::CacheCode(b);
        if (r != UiReady)
            return r;
        r = patchclosure::Qualify(b, a_, out.eventSet, patchclosure::For(route, false));
        if (r != UiReady)
            return r;
        unsigned char set[8], table[64];
        r = b.Read(out.eventSet, set, 8);
        if (r != UiReady)
            return r;
        if (Be(set) != out.count)
            return UiRefused;
        out.table = Be(set + 4);
        if (!Ptr(out.table, out.count * 4u))
            return UiRefused;
        if ((r = b.Read(out.table, table, out.count * 4u)) != UiReady)
            return r;
        for (unsigned i = 0; i < out.count; ++i)
        {
            out.handlers[i] = Be(table + 4u * i);
            if ((r = b.Read(out.handlers[i], out.handlerWire[i], 8u)) != UiReady)
                return r;
            const std::uint32_t data = Be(out.handlerWire[i]);
            if (out.handlerWire[i][4] && ((r = b.Read(data, out.dataWire[i], 8u)) != UiReady))
                return r;
        }
        return UiReady;
    }
    UiReadState InactiveOnce(UiReadBatch &b, const UiDualSnapshot &s)
    {
        if (s.context != 0x836e5af8u)
            return UiRefused;
        unsigned char menu[188], stack[64];
        std::uint32_t count = 0;
        UiReadState r = b.Word(s.context + 0xa78u, count);
        if (r != UiReady)
            return r;
        if (count > 16u)
            return UiRefused;
        if (count)
        {
            r = b.Read(s.context + 0xa38u, stack, count * 4u);
            if (r != UiReady)
                return r;
        }
        for (unsigned k = 0; k < 2u; ++k)
        {
            if (!Ptr(s.routes[k].menu, 188))
                return UiRefused;
            for (unsigned i = 0; i < count; ++i)
                if (Be(stack + i * 4u) == s.routes[k].menu)
                    return UiPending;
            r = b.Read(s.routes[k].menu, menu, 188);
            if (r != UiReady)
                return r;
            if (Be(menu + 0x4cu) & 4u)
                return UiPending;
            if (Be(menu) != Be(s.routes[k].menuWire) || Be(menu + 4) != Be(s.routes[k].menuWire + 4))
                return UiPending;
        }
        return UiReady;
    }
    UiReadState Once(UiReadBatch &b, const UiDualSnapshot &s, UiDualOpen &out)
    {
        UiReadState r = InactiveOnce(b, s);
        if (r != UiReady)
            return r;
        for (unsigned k = 0; k < 2u; ++k)
        {
            UiOpenSnapshot &v = out.routes[k];
            v.menuData = Be(s.routes[k].menuWire);
            if (!Ptr(v.menuData, 512))
                return UiRefused;
            v.count = UiOriginalOpenCount(k);
            r = b.Word(v.menuData + 0x18u, v.eventSet);
            if (r != UiReady)
                return r;
            if (!Ptr(v.eventSet, 8))
                return UiRefused;
            r = Original(b, v, k);
            if (r != UiReady)
                return r;
        }
        return InactiveOnce(b, s);
    }

  public:
    explicit NativeUiDualOpen(const UiReadOps &o, const PatchAuthority &a) : o_(o), a_(a)
    {
    }
    UiReadState Capture(const UiDualSnapshot &s, UiDualOpen &out)
    {
        out = UiDualOpen();
        UiReadBatch b(o_);
        UiReadState r = b.Begin();
        if (r != UiReady)
            return r;
        UiDualOpen a = {}, c = {};
        r = Once(b, s, a);
        if (r != UiReady)
            return r;
        r = Once(b, s, c);
        if (r != UiReady)
            return r;
        if (std::memcmp(&a, &c, sizeof(a)))
            return UiPending;
        r = b.End();
        if (r == UiReady)
            out = a;
        return r;
    }
    UiReadState RevalidateOriginal(const UiDualOpen &v)
    {
        UiReadBatch b(o_);
        UiReadState r = b.Begin();
        if (r != UiReady)
            return r;
        UiDualOpen now = v;
        for (unsigned k = 0; k < 2u; ++k)
        {
            r = Original(b, now.routes[k], k);
            if (r != UiReady)
                return r;
        }
        if (std::memcmp(&now, &v, sizeof(v)))
            return UiRefused;
        return b.End();
    }
    UiReadState Inactive(const UiDualSnapshot &s)
    {
        UiReadBatch b(o_);
        UiReadState r = b.Begin();
        if (r != UiReady)
            return r;
        r = InactiveOnce(b, s);
        if (r != UiReady)
            return r;
        r = InactiveOnce(b, s);
        return r == UiReady ? b.End() : r;
    }
};
} // namespace iw5_custom_map_menu
