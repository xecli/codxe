#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace iw5_ui_observer
{
enum State
{
    Pending = 0,
    Ready = 1,
    Refused = 2,
    BindingObserved = 3
};
struct Ops
{
    void *user;
    // Must recheck native profile readiness, actual title/code/owner and DB barrier.
    // Prelude consumed alone MUST NOT return Ready. Existing 5/7/8 lookup guards apply.
    State (*check)(void *);
    bool (*preludeConsumed)(void *);
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    bool (*lookup)(void *, unsigned, const char *, std::uint32_t &);
};
struct Result
{
    State state;
    unsigned stage;
    std::uint32_t list, menu, item0, item4, material, technique, image;
    std::uint32_t pixelUnion;
    bool pixelUnionOpaque, uiPaintObserved, uiOrderObserved;
};
inline std::uint32_t Be(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
inline bool Range(std::uint32_t a, std::size_t n)
{
    return a && a != 0xffffffffu && a != 0xfffffffeu && n && n <= 512u && std::uint64_t(a) + n <= 0x100000000ULL;
}
inline bool Add(std::uint32_t a, unsigned offset, std::uint32_t &out)
{
    const std::uint64_t v = std::uint64_t(a) + offset;
    if (!a || v > 0xffffffffULL)
        return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}
inline bool AllowedType(unsigned type)
{
    return type == 23u || type == 5u || type == 7u || type == 8u;
}
class Observer
{
  private:
    Observer &operator=(const Observer &); // Reference binding is immutable; no assignment.
    const Ops &o_;
    Result r_;
    bool Before()
    {
        if (!o_.check || !o_.preludeConsumed || !o_.read || !o_.lookup)
        {
            r_.state = Refused;
            return false;
        }
        const State s = o_.check(o_.user);
        if (s != Ready)
        {
            r_.state = s == Refused ? Refused : Pending;
            return false;
        }
        if (!o_.preludeConsumed(o_.user))
        {
            r_.state = Pending;
            return false;
        }
        return true;
    }
    bool Read(std::uint32_t a, unsigned char *b, std::size_t n, bool aligned = true)
    {
        if ((aligned && (a & 3u)) || !Range(a, n))
        {
            r_.state = Refused;
            return false;
        }
        if (!Before())
            return false;
        if (!o_.read(o_.user, a, b, n))
        {
            r_.state = Pending;
            return false;
        }
        return Before();
    }
    bool Field(std::uint32_t a, unsigned off, std::uint32_t &value)
    {
        std::uint32_t p = 0;
        unsigned char b[4];
        if (!Add(a, off, p))
        {
            r_.state = Refused;
            return false;
        }
        if (!Read(p, b, 4u))
            return false;
        value = Be(b);
        return true;
    }
    bool EqualName(std::uint32_t payload, unsigned offset, const char *name)
    {
        unsigned n = 0;
        while (n < 63u && name[n])
            ++n;
        if (!n || n == 63u)
        {
            r_.state = Refused;
            return false;
        }
        std::uint32_t p = 0;
        unsigned char b[64];
        if (!Field(payload, offset, p) || !Read(p, b, n + 1u, false))
            return false;
        if (std::memcmp(b, name, n + 1u))
        {
            r_.state = Refused;
            return false;
        }
        return true;
    }
    bool Guard23()
    {
        unsigned char slot[4], code[12];
        static const unsigned char wanted[12] = {0x81, 0x63, 0, 0, 0x80, 0x6b, 0, 0, 0x4e, 0x80, 0, 0x20};
        if (!Read(0x825a37b4u, slot, 4u) || !Read(0x821ab320u, code, 12u))
            return false;
        if (Be(slot) != 0x821ab320u || std::memcmp(code, wanted, 12u))
        {
            r_.state = Refused;
            return false;
        }
        return true;
    }
    bool Lookup(unsigned type, const char *name, std::uint32_t &p)
    {
        p = 0;
        if (!AllowedType(type))
        {
            r_.state = Refused;
            return false;
        }
        if (!Before() || !Guard23())
            return false;
        const bool found = o_.lookup(o_.user, type, name, p);
        if (!Before() || !Guard23())
            return false;
        if (!found || !p)
        {
            r_.state = Pending;
            return false;
        }
        return EqualName(p, type == 8u ? 108u : 0u, name);
    }
    bool Need(bool condition)
    {
        if (!condition)
            r_.state = Refused;
        return condition;
    }

  public:
    explicit Observer(const Ops &o) : o_(o), r_()
    {
        r_.state = Pending;
        r_.pixelUnionOpaque = true;
    }
    Result Run()
    {
        unsigned char list[12], menu[188], slots[68], items[84], item0[468], item4[468], mat[88], tex[12], tech[160],
            image[112], statement[80], entries[36];
        r_.stage = 1;
        if (!Before())
            return r_;
        r_.stage = 2;
        if (!Lookup(23u, "ui_mp/code.txt", r_.list) || !Read(r_.list, list, 12u))
            return r_;
        if (!Need(Be(list + 4u) == 17u) || !Read(Be(list + 8u), slots, 68u))
            return r_;
        r_.menu = Be(slots + 64u);
        if (!EqualName(r_.menu, 4u, "connect") || !Read(r_.menu, menu, 188u))
            return r_;
        if (!Need(Be(menu + 180u) == 21u) || !Read(Be(menu + 184u), items, 84u))
            return r_;
        r_.item0 = Be(items);
        r_.item4 = Be(items + 16u);
        r_.stage = 3;
        if (!Read(r_.item0, item0, 468u) || !Read(r_.item4, item4, 468u))
            return r_;
        if (!Need(Be(item0 + 308u) == r_.menu && Be(item4 + 308u) == r_.menu && Be(item0 + 420u) == 0u))
            return r_;
        if (!Read(Be(item4 + 416u), statement, 80u) || !Need(Be(statement) == 3u) ||
            !Read(Be(statement + 4u), entries, 36u))
            return r_;
        static const unsigned ops[3] = {16u, 164u, 1u};
        for (unsigned i = 0; i < 3u; ++i)
            if (!Need(Be(entries + i * 12u) == 0u && Be(entries + i * 12u + 4u) == ops[i] &&
                      Be(entries + i * 12u + 8u) == 0u))
                return r_;
        r_.stage = 4;
        if (!Lookup(5u, "$levelbriefing", r_.material) || !Need(Be(item0 + 172u) == r_.material) ||
            !Read(r_.material, mat, 88u))
            return r_;
        if (!Need(mat[61u] == 1u) || !Read(Be(mat + 72u), tex, 12u))
            return r_;
        if (!Need(Be(tex) == 2695565377u && tex[7u] == 0u))
            return r_;
        r_.stage = 5;
        if (!Lookup(7u, "2d", r_.technique) || !Need(Be(mat + 68u) == r_.technique) || !Read(r_.technique, tech, 160u))
            return r_;
        const std::uint32_t selectedTechnique = Be(tech + 28u);
        if (!Need(Range(selectedTechnique, 4u) && !(selectedTechnique & 3u)))
            return r_;
        r_.stage = 6;
        // The load screen image is the one the briefing material draws, whatever the map names it.
        r_.image = Be(tex + 8u);
        if (!Need(Range(r_.image, 112u)) || !Read(r_.image, image, 112u))
            return r_;
        if (!Need(Be(image + 52u) == 0x1a200152u && image[56u] == 3u && image[57u] == 0u && image[58u] == 3u &&
                  image[59u] == 0u && Be(image + 60u) == 491520u && image[64u] == 5u && image[65u] == 0u &&
                  image[66u] == 2u && image[67u] == 0xd0u && image[68u] == 0u && image[69u] == 1u && image[70u] == 1u))
            return r_;
        // +48 may be a title/upload-owned union. Capture the word; never dereference it.
        r_.pixelUnion = Be(image + 72u);
        r_.stage = 7;
        unsigned char again[188];
        if (!Read(r_.list, again, 12u) || !Need(!std::memcmp(again, list, 12u)) || !Read(Be(list + 8u), again, 68u) ||
            !Need(!std::memcmp(again, slots, 68u)) || !Read(r_.menu, again, 188u) ||
            !Need(!std::memcmp(again, menu, 188u)) || !Read(Be(menu + 184u), again, 84u) ||
            !Need(!std::memcmp(again, items, 84u)))
            return r_;
        std::uint32_t p = 0;
        if (!Field(r_.item0, 172u, p) || !Need(p == r_.material) || !Field(r_.item4, 416u, p) ||
            !Need(p == Be(item4 + 416u)) || !Field(r_.material, 68u, p) || !Need(p == r_.technique) ||
            !Field(r_.material, 72u, p) || !Need(p == Be(mat + 72u)) || !Field(Be(mat + 72u), 8u, p) ||
            !Need(p == r_.image))
            return r_;
        if (!Before() || !Guard23())
            return r_;
        r_.stage = 8;
        r_.state = BindingObserved;
        return r_;
    }
};
inline Result Observe(const Ops &o)
{
    Observer observer(o);
    return observer.Run();
}
} // namespace iw5_ui_observer
