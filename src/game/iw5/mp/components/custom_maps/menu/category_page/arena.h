#pragma once
#include "../menu_read.h"
#include "page_view.h"
#include "layout.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#if defined(_MSC_VER)
#define IW5_PAGE_ALIGN __declspec(align(16))
#else
#define IW5_PAGE_ALIGN alignas(16)
#endif
namespace iw5_custom_map_menu
{
struct NativePageIdentity
{
    std::uint32_t titleId, moduleBase, moduleBytes, ownerThread, uiContext, registryCount, lifetimeSerial;
};
struct NativePageMaterial
{
    std::uint32_t word, rolesLo, rolesHi, referenceAliasQualified;
    char serializedName[64], runtimeName[64];
};
struct NativePageProviders
{
    NativePageMaterial materials[15];
    std::uint32_t boldFont;
};
struct NativePageOps
{
    void *user;
    // Trusted nonthrowing caller reacquires actual title/module/hooks/owner/local0,
    // DB, registry/lifetime identity and ALL material/font identities and roles.
    UiReadState (*validate)(void *, const NativePageIdentity &, const NativePageProviders &);
    bool (*ownedModule)(void *, std::uint32_t, const unsigned char *, std::size_t);
    // Actual native-write primary/code qualification is mandatory after exposure.
    // False is Pending, never permission to broaden the mutable ranges below.
    bool (*nativeWritesQualified)(void *);
};
enum NativePagePhase
{
    PageFresh,
    PageReserved,
    PagePrepared,
    PageIssued,
    PagePublished,
    PageSealed
};
enum NativePageFailure
{
    PageNone,
    PageConsumed,
    PageOps,
    PageShape,
    PageRange,
    PageOwnership,
    PageReadiness,
    PageDrift,
    PageTemplate,
    PageRelocation,
    CategoryPageBytes
};
// One never-reused reservation per arena. Root lifecycle chooses another bounded
// resident instance after invalidation; this component never frees/recycles one.
class NativePageArena
{
    enum
    {
        StorageBytes = (category_page::kGraphBytes + 15u) & ~15u
    };
    IW5_PAGE_ALIGN unsigned char arena_[StorageBytes];
    IW5_PAGE_ALIGN unsigned char expected_[StorageBytes];
    NativePagePhase phase_;
    NativePageFailure failure_;
    std::uint32_t base_, expectedBase_, expectedHash_;
    NativePageIdentity identity_;
    NativePageProviders providers_;
    enum
    {
        TailBytes = 16u - ((sizeof(NativePagePhase) + sizeof(NativePageFailure) + 3u * sizeof(std::uint32_t) +
                            sizeof(NativePageIdentity) + sizeof(NativePageProviders)) %
                           16u)
    };
    unsigned char tail_[TailBytes]; // explicit old-XDK alignment storage, no C4324 waiver
    NativePageArena(const NativePageArena &);
    NativePageArena &operator=(const NativePageArena &);
    static std::uint32_t Be(const unsigned char *p)
    {
        return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
    }
    static void Put(unsigned char *p, std::uint32_t x)
    {
        p[0] = static_cast<unsigned char>(x >> 24);
        p[1] = static_cast<unsigned char>(x >> 16);
        p[2] = static_cast<unsigned char>(x >> 8);
        p[3] = static_cast<unsigned char>(x);
    }
    static bool Range(std::uint32_t a, std::size_t n)
    {
        return a && !(a & 3u) && n && std::uint64_t(a) + n <= 0x100000000ULL;
    }
    static bool Overlap(std::uint32_t a, std::size_t n, std::uint32_t b, std::size_t m)
    {
        return std::uint64_t(a) < std::uint64_t(b) + m && std::uint64_t(b) < std::uint64_t(a) + n;
    }
    static bool Text(const char *s)
    {
        bool ended = false;
        for (unsigned i = 0; i < 64u; ++i)
        {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            if (!c)
                ended = true;
            else if (ended || c < 32u || c > 126u)
                return false;
        }
        return ended && s[0];
    }
    static bool Same(const NativePageIdentity &a, const NativePageIdentity &b)
    {
        return !std::memcmp(&a, &b, sizeof(a));
    }
    static bool Same(const NativePageProviders &a, const NativePageProviders &b)
    {
        return !std::memcmp(&a, &b, sizeof(a));
    }
    UiReadState Refuse(NativePageFailure f)
    {
        failure_ = f;
        phase_ = PageSealed;
        return UiRefused;
    }
    bool Foreign(std::uint32_t a, std::size_t n) const
    {
        return Range(a, n) && !Overlap(a, n, base_, category_page::kGraphBytes) &&
               !Overlap(a, n, expectedBase_, category_page::kGraphBytes);
    }
    bool Shape(const NativePageIdentity &s, const NativePageProviders &p) const
    {
        if (s.titleId != 0x415608cbu || s.uiContext != 0x836e5af8u || !s.ownerThread || !s.lifetimeSerial ||
            !s.registryCount || s.registryCount >= 640u || !Range(s.moduleBase, s.moduleBytes) ||
            !Range(p.boldFont, 4u))
            return false;
        if (Overlap(p.boldFont, 4u, s.moduleBase, s.moduleBytes))
            return false;
        for (unsigned i = 0; i < 15u; ++i)
        {
            const NativePageMaterial &a = p.materials[i];
            const category_page::External &e = category_page::kExternals[i];
            if (!Range(a.word, 88u) || Overlap(a.word, 88u, s.moduleBase, s.moduleBytes) || a.rolesLo != e.rolesLo ||
                a.rolesHi != e.rolesHi || !Text(a.serializedName) || !Text(a.runtimeName) ||
                std::strcmp(a.serializedName, e.serializedName))
                return false;
            if (e.reference)
            {
                if (a.referenceAliasQualified != 1u)
                    return false;
            }
            else if (a.referenceAliasQualified || std::strcmp(a.runtimeName, e.serializedName))
                return false;
            for (unsigned j = 0; j < i; ++j)
                if (a.word == p.materials[j].word || !std::strcmp(a.runtimeName, p.materials[j].runtimeName))
                    return false;
        }
        return true;
    }
    bool Own(const NativePageOps &o, NativePagePhase phase)
    {
        if (!o.ownedModule || !o.ownedModule(o.user, base_, arena_, category_page::kGraphBytes) ||
            !o.ownedModule(o.user, expectedBase_, expected_, category_page::kGraphBytes))
        {
            Refuse(PageOwnership);
            return false;
        }
        if (phase_ != phase || failure_ != PageNone)
        {
            Refuse(PageConsumed);
            return false;
        }
        return true;
    }
    UiReadState Qualified(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p,
                          NativePagePhase phase)
    {
        if (!o.validate || phase_ != phase || failure_ != PageNone)
            return Refuse(PageOps);
        if (!Same(s, identity_) || !Same(p, providers_))
            return Refuse(PageDrift);
        const UiReadState r = o.validate(o.user, s, p);
        if (phase_ != phase || failure_ != PageNone)
            return Refuse(PageConsumed);
        if (r == UiPending)
            return UiPending;
        return r == UiReady ? UiReady : Refuse(PageReadiness);
    }
    static std::uint32_t FnvByte(std::uint32_t h, unsigned char c)
    {
        return (h ^ c) * 0x01000193u;
    }
    static std::uint32_t FnvWord(std::uint32_t h, unsigned v)
    {
        for (unsigned i = 0; i < 4u; ++i)
            h = FnvByte(h, static_cast<unsigned char>(v >> (24u - i * 8u)));
        return h;
    }
    UiReadState PrepareImpl(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p,
                            std::uint32_t base, std::uint32_t mirror, bool continuing)
    {
        if ((!continuing && phase_ != PageFresh) || (continuing && phase_ != PageReserved) || failure_ != PageNone)
            return Refuse(PageConsumed);
        if (!o.validate || !o.ownedModule)
            return Refuse(PageOps);
        if (!continuing)
        {
            phase_ = PageReserved;
            if (!Shape(s, p))
                return Refuse(PageShape);
            if ((base & 15u) || (mirror & 15u) || !Range(base, category_page::kGraphBytes) ||
                !Range(mirror, category_page::kGraphBytes) ||
                Overlap(base, category_page::kGraphBytes, mirror, category_page::kGraphBytes))
                return Refuse(PageRange);
            if (base < s.moduleBase ||
                std::uint64_t(base) + category_page::kGraphBytes > std::uint64_t(s.moduleBase) + s.moduleBytes ||
                mirror < s.moduleBase ||
                std::uint64_t(mirror) + category_page::kGraphBytes > std::uint64_t(s.moduleBase) + s.moduleBytes)
                return Refuse(PageOwnership);
            base_ = base;
            expectedBase_ = mirror;
            identity_ = s;
            providers_ = p;
        }
        else if (base != base_ || mirror != expectedBase_ || !Same(s, identity_) || !Same(p, providers_))
            return Refuse(PageDrift);
        if (!Own(o, PageReserved))
            return UiRefused;
        UiReadState r = Qualified(o, s, p, PageReserved);
        if (r != UiReady)
            return r;
        if (!ValidateTemplate())
            return Refuse(PageTemplate);
        if (!Foreign(s.uiContext, 0xa7cu) || !Foreign(p.boldFont, 4u))
            return Refuse(PageRange);
        for (unsigned i = 0; i < 15u; ++i)
            if (!Foreign(p.materials[i].word, 88u))
                return Refuse(PageRange);
        // Exact same baseline only; Reserved storage has never been issued/exposed.
        std::memcpy(arena_, category_page::kTemplate, category_page::kGraphBytes);
        r = Qualified(o, s, p, PageReserved);
        if (r != UiReady)
            return r;
        for (unsigned i = 0; i < category_page::kRelocationCount; ++i)
        {
            const category_page::Relocation &x = category_page::kRelocations[i];
            if ((x.patch & 3u) || x.patch > category_page::kGraphBytes - 4u || Be(arena_ + x.patch))
                return Refuse(PageRelocation);
            for (unsigned j = 0; j < i; ++j)
                if (category_page::kRelocations[j].patch == x.patch)
                    return Refuse(PageRelocation);
            std::uint32_t target = 0;
            if (x.external)
            {
                if (x.external != 1u || x.target >= 15u)
                    return Refuse(PageRelocation);
                target = p.materials[x.target].word;
                if (!Foreign(target, 88u))
                    return Refuse(PageRange);
            }
            else
            {
                if (x.target >= category_page::kNodeCount)
                    return Refuse(PageRelocation);
                const category_page::Node &n = category_page::kNodes[x.target];
                if (std::uint64_t(base_) + n.offset > 0xffffffffu)
                    return Refuse(PageRange);
                target = base_ + n.offset;
                if (!Range(target, n.bytes))
                    return Refuse(PageRange);
            }
            Put(arena_ + x.patch, target);
        }
        std::memcpy(expected_, arena_, category_page::kGraphBytes);
        expectedHash_ = Checksum(expected_, category_page::kGraphBytes);
        if (!Own(o, PageReserved))
            return UiRefused;
        r = Qualified(o, s, p, PageReserved);
        if (r != UiReady)
            return r;
        phase_ = PagePrepared;
        return UiReady;
    }
    static float Float(const unsigned char *p)
    {
        const std::uint32_t v = Be(p);
        float f = 0;
        std::memcpy(&f, &v, 4u);
        return f;
    }
    static bool BoundedFloat(float f)
    {
        return f == f && f >= -8192.0f && f <= 8192.0f;
    }
    static bool Dynamic(const unsigned char *p)
    {
        const std::uint32_t v = Be(p);
        return !(v & ~6u) && (!(v & 2u) || (v & 4u));
    }
    bool NativeItem(unsigned off) const
    {
        const unsigned char *a = arena_ + off, *e = expected_ + off;
        if (!Dynamic(a + 72u) || (Be(a + 72u) & 4u) != (Be(e + 72u) & 4u) ||
            ((Be(e + 68u) & 0x100000u) && (Be(a + 72u) & 2u)))
            return false;
        // Qualified Item_UpdatePosition recopies rectClient then adds border0 parent origin.
        if (std::memcmp(a + 12u, e + 32u, 12u))
            return false;
        const float px = Float(arena_ + category_page::kMenuOffset + 8u),
                    py = Float(arena_ + category_page::kMenuOffset + 12u);
        const float x = Float(e + 24u) + px, y = Float(e + 28u) + py;
        if (!BoundedFloat(x) || !BoundedFloat(y) || Float(a + 4u) != x || Float(a + 8u) != y)
            return false;
        for (unsigned i = 0; i < 16u; i += 4u)
            if (!BoundedFloat(Float(a + 176u + i)))
                return false;
        if (a[192u] > 4u || a[193u] > 4u || a[194u] || a[195u])
            return false;
        return true;
    }
    static bool In(unsigned i, unsigned begin, unsigned bytes)
    {
        return i >= begin && i - begin < bytes;
    }
    bool MutableByte(unsigned offset, unsigned item) const
    {
        if (In(offset, category_page::kMenuOffset + 76u, 4u) || In(offset, category_page::kDataOffset + 104u, 4u))
            return true;
        if (item >= 43u)
            return false;
        const unsigned off = category_page::kItemOffsets[item];
        return In(offset, off + 4u, 20u) || In(offset, off + 72u, 4u) || In(offset, off + 176u, 20u);
    }
    bool PublishedBytes() const
    {
        if (!Dynamic(arena_ + category_page::kMenuOffset + 76u))
            return false;
        const std::uint32_t cursor = Be(arena_ + category_page::kDataOffset + 104u);
        if (cursor != 0xffffffffu && cursor != 30u)
            return false;
        for (unsigned i = 0; i < 43u; ++i)
            if (!NativeItem(category_page::kItemOffsets[i]))
                return false;
        unsigned item = 0;
        for (unsigned i = 0; i < category_page::kGraphBytes; ++i)
        {
            while (item < 43u && i >= category_page::kItemOffsets[item] + 468u)
                ++item;
            if (!MutableByte(i, item) && arena_[i] != expected_[i])
                return false;
        }
        return true;
    }
    void Fill(CategoryPageView &v)
    {
        v = CategoryPageView();
        v.arena = arena_;
        v.expected = expected_;
        v.base = base_;
        v.expectedBase = expectedBase_;
        v.bytes = category_page::kGraphBytes;
        v.pageBytes = category_page::kPageBytes;
        v.menu = base_ + category_page::kMenuOffset;
        v.row = base_ + category_page::kRowOffset;
        v.data = base_ + category_page::kDataOffset;
        v.table = base_ + category_page::kItemsOffset;
        for (unsigned i = 0; i < 2u; ++i)
        {
            v.wrapperSet[i] = base_ + category_page::kWrapperSet[i];
            v.wrapperTable[i] = base_ + category_page::kWrapperTable[i];
            v.wrapperHandler[i] = base_ + category_page::kWrapperHandler[i];
            v.wrapperScript[i] = base_ + category_page::kWrapperScript[i];
        }
    }
    bool View(const CategoryPageView &v)
    {
        CategoryPageView e = {};
        Fill(e);
        if (v.arena != e.arena || v.expected != e.expected || v.base != e.base || v.expectedBase != e.expectedBase ||
            v.bytes != e.bytes || v.pageBytes != e.pageBytes || v.menu != e.menu || v.row != e.row ||
            v.data != e.data || v.table != e.table)
            return false;
        for (unsigned i = 0; i < 2u; ++i)
            if (v.wrapperSet[i] != e.wrapperSet[i] || v.wrapperTable[i] != e.wrapperTable[i] ||
                v.wrapperHandler[i] != e.wrapperHandler[i] || v.wrapperScript[i] != e.wrapperScript[i])
                return false;
        return true;
    }

  public:
    NativePageArena()
        : phase_(PageFresh), failure_(PageNone), base_(0), expectedBase_(0), expectedHash_(0), identity_(), providers_()
    {
    }
    NativePagePhase phase() const
    {
        return phase_;
    }
    NativePageFailure failure() const
    {
        return failure_;
    }
    static std::uint32_t Checksum(const unsigned char *p, std::size_t n)
    {
        if (!p || !n || n > category_page::kGraphBytes)
            return 0u;
        std::uint32_t h = 0x811c9dc5u;
        for (std::size_t i = 0; i < n; ++i)
            h = FnvByte(h, p[i]);
        return h;
    }
    static bool ValidateTemplate()
    {
        if (Checksum(category_page::kTemplate, category_page::kGraphBytes) != category_page::kTemplateFnv)
            return false;
        std::uint32_t h = 0x811c9dc5u;
        unsigned end = 0;
        for (unsigned i = 0; i < category_page::kNodeCount; ++i)
        {
            const category_page::Node &n = category_page::kNodes[i];
            if ((n.offset & 3u) || n.offset < end || !n.bytes || n.kind >= 8u ||
                std::uint64_t(n.offset) + n.bytes > category_page::kGraphBytes)
                return false;
            end = n.offset + n.bytes;
            h = FnvWord(FnvWord(FnvWord(h, n.offset), n.bytes), n.kind);
        }
        for (unsigned i = 0; i < 15u; ++i)
        {
            const category_page::External &e = category_page::kExternals[i];
            if (e.reference > 1u || (!e.rolesLo && !e.rolesHi) || !e.serializedName)
                return false;
            h = FnvWord(FnvWord(FnvWord(h, e.reference), e.rolesLo), e.rolesHi);
        }
        for (unsigned i = 0; i < category_page::kRelocationCount; ++i)
        {
            const category_page::Relocation &r = category_page::kRelocations[i];
            h = FnvWord(FnvWord(FnvWord(h, r.patch), r.target), r.external);
        }
        for (unsigned i = 0; i < 15u; ++i)
        {
            const char *s = category_page::kExternals[i].serializedName;
            unsigned n = 0;
            do
            {
                if (n >= 64u)
                    return false;
                h = FnvByte(h, static_cast<unsigned char>(s[n]));
            } while (s[n++]);
        }
        return h == category_page::kMetadataFnv && Be(category_page::kTemplate + 180u) == 43u &&
               Be(category_page::kTemplate + 188u) == 1u && category_page::kTemplate[696u] == 180u;
    }
#if defined(_XBOX)
    UiReadState Prepare(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p)
    {
        const std::uint64_t a = reinterpret_cast<std::uintptr_t>(arena_),
                            e = reinterpret_cast<std::uintptr_t>(expected_);
        if (a > 0xffffffffu || e > 0xffffffffu)
            return Refuse(PageRange);
        return PrepareImpl(o, s, p, static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(e), false);
    }
    UiReadState ContinuePrivatePreparation(const NativePageOps &o, const NativePageIdentity &s,
                                           const NativePageProviders &p)
    {
        return PrepareImpl(o, s, p, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(arena_)),
                           static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(expected_)), true);
    }
#else
    UiReadState PrepareForHost(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p,
                               std::uint32_t base, std::uint32_t mirror)
    {
        return PrepareImpl(o, s, p, base, mirror, false);
    }
    UiReadState ContinuePrivatePreparationForHost(const NativePageOps &o, const NativePageIdentity &s,
                                                  const NativePageProviders &p, std::uint32_t base,
                                                  std::uint32_t mirror)
    {
        return PrepareImpl(o, s, p, base, mirror, true);
    }
#endif
    UiReadState AcquireForPublication(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p,
                                      CategoryPageView &out)
    {
        out = CategoryPageView();
        if (phase_ != PagePrepared || failure_ != PageNone)
            return Refuse(PageConsumed);
        if (!Shape(s, p) || !Same(s, identity_) || !Same(p, providers_))
            return Refuse(PageDrift);
        if (!Own(o, PagePrepared))
            return UiRefused;
        const UiReadState r = Qualified(o, s, p, PagePrepared);
        if (r != UiReady)
            return r;
        if (Checksum(expected_, category_page::kGraphBytes) != expectedHash_ ||
            std::memcmp(arena_, expected_, category_page::kGraphBytes))
            return Refuse(CategoryPageBytes);
        phase_ = PageIssued;
        Fill(out);
        return UiReady;
    }
    UiReadState Ready(const NativePageOps &o, const NativePageIdentity &s, const NativePageProviders &p,
                      const CategoryPageView &v, bool published)
    {
        if ((phase_ != PageIssued && phase_ != PagePublished) || failure_ != PageNone)
            return UiRefused;
        const NativePagePhase phase = phase_;
        if (!View(v) || !Shape(s, p) || !Same(s, identity_) || !Same(p, providers_))
            return Refuse(PageDrift);
        if (!Own(o, phase))
            return UiRefused;
        UiReadState r = Qualified(o, s, p, phase);
        if (r != UiReady)
            return r;
        if (Checksum(expected_, category_page::kGraphBytes) != expectedHash_)
            return Refuse(CategoryPageBytes);
        if (published)
        {
            if (!o.nativeWritesQualified || !o.nativeWritesQualified(o.user))
                return UiPending;
            if (!PublishedBytes())
                return Refuse(CategoryPageBytes);
        }
        else if (phase != PageIssued || std::memcmp(arena_, expected_, category_page::kGraphBytes))
            return Refuse(CategoryPageBytes);
        return Qualified(o, s, p, phase);
    }
    bool CompletePublication(bool accepted)
    {
        if (phase_ != PageIssued || failure_ != PageNone)
            return false;
        phase_ = accepted ? PagePublished : PageSealed;
        return accepted;
    }
    void Poison()
    {
        phase_ = PageSealed;
    }
};
} // namespace iw5_custom_map_menu
#undef IW5_PAGE_ALIGN
