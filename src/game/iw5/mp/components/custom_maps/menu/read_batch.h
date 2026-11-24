#pragma once
#include "map_list_routes.h"
#include <cstring>
namespace iw5_custom_map_menu
{
// Stack-only synchronous READ-ONLY batch. No provider lookup/poll/store here.
// Full authority is acquired and rechecked at Begin/End; inner reads check only
// actual current thread/UI owner/client/connection. This is not a future lease
// or an atomic registry lock. Trusted callbacks must not throw or mutate UI.
class UiReadBatch
{
    const UiReadOps &o_;
    std::uint32_t thread_;
    bool begun_, ended_;
    UiReadBatch(const UiReadBatch &);
    UiReadBatch &operator=(const UiReadBatch &);

  public:
    explicit UiReadBatch(const UiReadOps &o) : o_(o), thread_(0), begun_(false), ended_(false)
    {
    }
    static std::uint32_t Be(const unsigned char *p)
    {
        return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
    }
    UiReadState Lite()
    {
        if (!o_.read || !o_.currentThread || !thread_ || o_.currentThread(o_.user) != thread_)
            return UiPending;
        unsigned char a[4], b[4], c[4];
        if (!o_.read(o_.user, 0x831020e0u, a, 4) || !o_.read(o_.user, 0x8271366cu, b, 4) ||
            !o_.read(o_.user, 0x836e5af8u, c, 4))
            return UiPending;
        return Be(a) == thread_ && !Be(b) && !Be(c) && o_.currentThread(o_.user) == thread_ ? UiReady : UiPending;
    }
    UiReadState Begin()
    {
        if (begun_ || ended_ || !o_.guard || !o_.read || !o_.currentThread)
            return UiRefused;
        thread_ = o_.currentThread(o_.user);
        if (!thread_)
            return UiPending;
        UiReadState s = o_.guard(o_.user, 0);
        if (s != UiReady)
            return s;
        begun_ = true;
        return Lite();
    }
    UiReadState End()
    {
        if (!begun_ || ended_)
            return UiRefused;
        UiReadState s = Lite();
        ended_ = true;
        if (s != UiReady)
            return s;
        s = o_.guard(o_.user, 0);
        return s == UiReady ? Lite() : s;
    }
    UiReadState Read(std::uint32_t a, unsigned char *b, std::size_t n)
    {
        if (!begun_ || ended_ || !a || !b || !n || n > 512u || std::uint64_t(a) + n > 0x100000000ULL)
            return UiRefused;
        UiReadState s = Lite();
        if (s != UiReady)
            return s;
        if (!o_.read(o_.user, a, b, n))
            return UiPending;
        return Lite();
    }
    UiReadState Bytes(std::uint32_t a, unsigned char *b, std::size_t n)
    {
        if (!n || n > 2560u || std::uint64_t(a) + n > 0x100000000ULL)
            return UiRefused;
        for (std::size_t p = 0; p < n;)
        {
            const std::size_t count = n - p < 512u ? n - p : 512u;
            UiReadState s = Read(a + static_cast<std::uint32_t>(p), b + p, count);
            if (s != UiReady)
                return s;
            p += count;
        }
        return UiReady;
    }
    UiReadState Word(std::uint32_t a, std::uint32_t &v)
    {
        unsigned char b[4];
        UiReadState s = Read(a, b, 4);
        if (s == UiReady)
            v = Be(b);
        return s;
    }
};
} // namespace iw5_custom_map_menu
