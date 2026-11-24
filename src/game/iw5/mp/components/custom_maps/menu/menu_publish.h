#pragma once
#include "category_page/stock_assets.h"
#include "menu_read.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace iw5_custom_map_menu
{
// The platform guard includes the selected physical title/module/import/hook
// binding, UI owner frame and strict DB barrier + ValidateMapLookupCode.
// lookup is the qualified DB_FindXAssetHeader(type,name,allowDefault=0) adapter.
// write/fence are bounded owned-module stores, never arbitrary UI commands.
struct UiPublishOps
{
    UiReadOps ui;
    bool (*lookup)(void *, unsigned, const char *, unsigned, std::uint32_t &);
    bool (*write)(void *, std::uint32_t, const unsigned char *, std::size_t);
    void (*fence)(void *);
    bool (*ownedArena)(void *, std::uint32_t, const unsigned char *, std::size_t);
};
struct UiProviders
{
    std::uint32_t material, technique, image, white, bold;
    unsigned char materialWire[88], textureWire[12], techniqueWire[160], imageDescriptor[20];
};
struct UiGraphAddresses
{
    std::uint32_t menu, launcher, row;
};
class NativeUiPublisher
{
    const UiPublishOps &o_;
    bool attempted_, installed_, poisoned_;
    std::uint32_t arenaBase_;
    const unsigned char *arena_;
    UiSnapshot baseline_;
    UiProviders providers_;
    NativeUiPublisher(const NativeUiPublisher &);
    NativeUiPublisher &operator=(const NativeUiPublisher &);
    static std::uint32_t Be(const unsigned char *p)
    {
        return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
    }
    static void Put(unsigned char *p, std::uint32_t v)
    {
        p[0] = static_cast<unsigned char>(v >> 24);
        p[1] = static_cast<unsigned char>(v >> 16);
        p[2] = static_cast<unsigned char>(v >> 8);
        p[3] = static_cast<unsigned char>(v);
    }
    static bool Range(std::uint32_t p, std::size_t n)
    {
        return p && !(p & 3u) && p != 0xfffffffcu && n && n <= 3556u && std::uint64_t(p) + n <= 0x100000000ULL;
    }
    UiReadState Guard()
    {
        if (!o_.ui.guard || !o_.ui.read || !o_.ui.currentThread)
            return UiRefused;
        UiReadState s = o_.ui.guard(o_.ui.user, 0);
        if (s != UiReady)
            return s;
        const std::uint32_t thread = o_.ui.currentThread(o_.ui.user);
        unsigned char a[4], b[4], c[4];
        if (!thread || !o_.ui.read(o_.ui.user, 0x831020e0u, a, 4) || !o_.ui.read(o_.ui.user, 0x8271366cu, b, 4) ||
            !o_.ui.read(o_.ui.user, 0x836e5af8u, c, 4))
            return UiPending;
        if (Be(a) != thread || Be(b) || Be(c))
            return UiPending;
        s = o_.ui.guard(o_.ui.user, 0);
        return s == UiReady && o_.ui.currentThread(o_.ui.user) != thread ? UiPending : s;
    }
    UiReadState Read(std::uint32_t p, unsigned char *b, std::size_t n, bool aligned = true)
    {
        if (!b || !p || (aligned && (p & 3u)) || !n || n > 512u || std::uint64_t(p) + n > 0x100000000ULL)
            return UiRefused;
        UiReadState s = Guard();
        if (s != UiReady)
            return s;
        if (!o_.ui.read(o_.ui.user, p, b, n))
            return UiPending;
        return Guard();
    }
    UiReadState Word(std::uint32_t p, std::uint32_t &v)
    {
        unsigned char b[4];
        UiReadState s = Read(p, b, 4);
        if (s == UiReady)
            v = Be(b);
        return s;
    }
    UiReadState Name(std::uint32_t object, unsigned offset, const char *name)
    {
        if (std::uint64_t(object) + offset + 4u > 0x100000000ULL)
            return UiRefused;
        std::uint32_t p = 0;
        UiReadState s = Word(object + offset, p);
        if (s != UiReady)
            return s;
        const std::size_t n = std::strlen(name) + 1;
        unsigned char b[64];
        if (n > 64)
            return UiRefused;
        s = Read(p, b, n, false);
        if (s != UiReady)
            return s;
        if (std::memcmp(b, name, n))
            return UiRefused;
        std::uint32_t again = 0;
        s = Word(object + offset, again);
        if (s != UiReady)
            return s;
        if (again != p)
            return UiPending;
        unsigned char finalName[64];
        s = Read(p, finalName, n, false);
        return s != UiReady ? s : std::memcmp(finalName, name, n) ? UiPending : UiReady;
    }
    UiReadState DbCode()
    {
        static const unsigned char entry[] = {0x7d, 0x88, 0x02, 0xa6, 0x48, 0x36, 0x96, 0xbd,
                                              0x94, 0x21, 0xff, 0x30, 0x3d, 0x60, 0x82, 0xcb};
        static const unsigned char getter[] = {0x81, 0x63, 0, 0, 0x80, 0x6b, 0, 0, 0x4e, 0x80, 0, 0x20};
        static const unsigned char imageGetter[] = {0x81, 0x63, 0, 0, 0x80, 0x6b, 0, 0x6c, 0x4e, 0x80, 0, 0x20};
        unsigned char b[16];
        UiReadState s = Read(0x821eebf0u, b, 16);
        if (s != UiReady)
            return s;
        if (std::memcmp(b, entry, 16))
            return UiRefused;
        const std::uint32_t slots[] = {0x825a376cu, 0x825a3774u, 0x825a3778u},
                            targets[] = {0x821ab100u, 0x821ab140u, 0x821ab160u};
        for (unsigned i = 0; i < 3; ++i)
        {
            std::uint32_t v = 0;
            s = Word(slots[i], v);
            if (s != UiReady)
                return s;
            if (v != targets[i])
                return UiRefused;
            s = Read(targets[i], b, 12);
            if (s != UiReady)
                return s;
            if (std::memcmp(b, i == 2 ? imageGetter : getter, 12))
                return UiRefused;
        }
        return UiReady;
    }
    UiReadState Lookup(unsigned type, const char *name, std::uint32_t &p)
    {
        p = 0;
        if (!o_.lookup || (type != 5u && type != 7u && type != 8u))
            return UiRefused;
        UiReadState s = DbCode();
        if (s != UiReady)
            return s;
        if (!o_.lookup(o_.ui.user, type, name, 0u, p))
        {
            p = 0;
            return UiPending;
        }
        s = DbCode();
        if (s != UiReady)
        {
            p = 0;
            return s;
        }
        if (!Range(p, type == 8u ? 112u : type == 7u ? 160u : 88u))
            return UiRefused;
        return Name(p, type == 8u ? 108u : 0u, name);
    }
    static bool SameBefore(const UiSnapshot &a, const UiSnapshot &b)
    {
        return a.context == b.context && a.registryCount == b.registryCount && a.settingsMenu == b.settingsMenu &&
               a.settingsIndex == b.settingsIndex && a.itemCount == b.itemCount && a.itemsAddress == b.itemsAddress &&
               a.boldFont == b.boldFont && !std::memcmp(a.registry, b.registry, a.registryCount * 4u) &&
               !std::memcmp(a.items, b.items, a.itemCount * 4u) && !std::memcmp(a.menuWire, b.menuWire, 188);
    }
    UiReadState Snapshot(UiSnapshot &s)
    {
        ReadOnlyUiAdapter adapter(o_.ui);
        return adapter.Inspect(0, s);
    }
    UiReadState Collision(const UiSnapshot &s)
    {
        static const char own[] = "iw5_custom_maps";
        unsigned char b[sizeof(own)];
        for (unsigned i = 0; i < s.registryCount; ++i)
        {
            std::uint32_t p = 0;
            UiReadState r = Word(s.registry[i] + 4u, p);
            if (r != UiReady)
                return r;
            r = Read(p, b, sizeof(b), false);
            if (r != UiReady)
                return r;
            if (!std::memcmp(b, own, sizeof(own)))
                return UiRefused;
        }
        return UiReady;
    }
    bool Store(std::uint32_t p, std::uint32_t v)
    {
        unsigned char b[4];
        Put(b, v);
        return o_.write(o_.ui.user, p, b, 4);
    }
    bool Graph(const UiSnapshot &s, const UiProviders &p, const unsigned char *a, std::uint32_t base, std::size_t n,
               const unsigned char *expected)
    {
        if (!a || !expected || a == expected || n != 3556u || !Range(base, n) || (base & 15u) ||
            (reinterpret_cast<std::uintptr_t>(a) & 15u) || !o_.ownedArena || !o_.ownedArena(o_.ui.user, base, a, n) ||
            std::memcmp(a, expected, n))
            return false;
        if (Be(a) != base + 188u || Be(a + 0xb4u) != 4u || Be(a + 0xb8u) != base + 700u)
            return false;
        for (unsigned i = 0; i < 4; ++i)
            if (Be(a + 0x4cu + i * 4u))
                return false; // New menu remains hidden until ordinary open.
        const unsigned offsets[] = {2764u, 1360u, 1828u, 2296u};
        for (unsigned i = 0; i < 4; ++i)
            if (Be(a + 700u + i * 4u) != base + offsets[i])
                return false;
        for (unsigned i = 0; i < 43; ++i)
            if (Be(a + 716u + i * 4u) != s.items[i])
                return false;
        if (Be(a + 716u + 43u * 4u) != base + 892u || Be(a + 892u + 0x134u) != s.settingsMenu)
            return false;
        for (unsigned i = 0; i < 4; ++i)
            if (Be(a + offsets[i] + 0x134u) != base)
                return false;
        if (Be(a + 2296u + 0xacu) != p.material)
            return false;
        std::uint32_t name = Be(a + 4u);
        if (name < base || std::uint64_t(name) + 15u > std::uint64_t(base) + n ||
            std::memcmp(a + (name - base), "iw5_custom_maps", 15))
            return false;
        // Qualified1046 launcher binding is stock parent origin0/0, border0 only.
        if (Be(s.menuWire + 8u) || Be(s.menuWire + 12u) || Be(s.menuWire + 0x38u) || Be(s.menuWire + 0x44u))
            return false;
        return true;
    }

  public:
    explicit NativeUiPublisher(const UiPublishOps &o)
        : o_(o), attempted_(false), installed_(false), poisoned_(false), arenaBase_(0), arena_(0), baseline_(),
          providers_()
    {
    }
    bool Attempted() const
    {
        return attempted_;
    }
    bool Poisoned() const
    {
        return poisoned_;
    }
    UiReadState Resolve(const UiSnapshot &s, UiProviders &out)
    {
        out = UiProviders();
        if (s.context != 0x836e5af8u || !s.boldFont)
            return UiRefused;
        UiProviders p = {};
        p.bold = s.boldFont;
        UiReadState r = Lookup(5, category_page::kStockPreviewName, p.material);
        if (r != UiReady)
            return r;
        r = Read(p.material, p.materialWire, 88);
        if (r != UiReady)
            return r;
        if (p.materialWire[61] != 1)
            return UiRefused;
        const std::uint32_t textures = Be(p.materialWire + 72);
        if (!Range(textures, 12))
            return UiRefused;
        r = Read(textures, p.textureWire, 12);
        if (r != UiReady)
            return r;
        if (Be(p.textureWire) != 2695565377u || p.textureWire[7] != 0)
            return UiRefused;
        r = Lookup(7, "2d", p.technique);
        if (r != UiReady)
            return r;
        if (Be(p.materialWire + 68) != p.technique)
            return UiRefused;
        r = Read(p.technique, p.techniqueWire, 160);
        if (r != UiReady)
            return r;
        if (!Range(Be(p.techniqueWire + 28), 4))
            return UiRefused;
        r = Lookup(8, category_page::kStockPreviewName, p.image);
        if (r != UiReady)
            return r;
        if (Be(p.textureWire + 8) != p.image)
            return UiRefused;
        r = Read(p.image + 52u, p.imageDescriptor, 20);
        if (r != UiReady)
            return r;
        static const unsigned char wanted[] = {0x1a, 0x20, 0x01, 0x52, 3, 0,    3, 0, 0, 0,
                                               0xc0, 0,    1,    0x44, 0, 0xb8, 0, 1, 1, 0};
        if (std::memcmp(p.imageDescriptor, wanted, 20))
            return UiRefused;
        r = Lookup(5, "white", p.white);
        if (r != UiReady)
            return r;
        std::uint32_t white = 0, bold = 0;
        r = Word(0x836ee5d0u, white);
        if (r != UiReady)
            return r;
        r = Word(0x836ee5ecu, bold);
        if (r != UiReady)
            return r;
        if (white != p.white || bold != p.bold)
            return UiPending;
        r = Name(bold, 0, "fonts/boldFont");
        if (r != UiReady)
            return r;
        unsigned char again[160];
        r = Read(p.material, again, 88);
        if (r != UiReady)
            return r;
        if (std::memcmp(again, p.materialWire, 88))
            return UiPending;
        r = Read(textures, again, 12);
        if (r != UiReady)
            return r;
        if (std::memcmp(again, p.textureWire, 12))
            return UiPending;
        r = Read(p.technique, again, 160);
        if (r != UiReady)
            return r;
        if (std::memcmp(again, p.techniqueWire, 160))
            return UiPending;
        r = Read(p.image + 52u, again, 20);
        if (r != UiReady)
            return r;
        if (std::memcmp(again, p.imageDescriptor, 20))
            return UiPending;
        r = Name(p.material, 0, category_page::kStockPreviewName);
        if (r != UiReady)
            return r;
        r = Name(p.image, 108, category_page::kStockPreviewName);
        if (r != UiReady)
            return r;
        r = Name(p.white, 0, "white");
        if (r != UiReady)
            return r;
        std::uint32_t wm = 0, fm = 0;
        r = Word(0x836ee5d0u, wm);
        if (r != UiReady)
            return r;
        r = Word(0x836ee5ecu, fm);
        if (r != UiReady)
            return r;
        if (wm != p.white || fm != p.bold)
            return UiPending;
        r = DbCode();
        if (r == UiReady)
            out = p;
        return r;
    }
    UiReadState Publish(const UiSnapshot &before, const UiProviders &providers, const unsigned char *arena,
                        std::uint32_t base, std::size_t n, const unsigned char *expected, UiGraphAddresses &out)
    {
        out = UiGraphAddresses();
        if (attempted_ || poisoned_)
            return UiRefused;
        if (!o_.write || !o_.fence || before.registryCount >= 640u || before.registryCount == 0 ||
            before.itemCount != 43u || before.settingsIndex >= before.registryCount ||
            before.registry[before.settingsIndex] != before.settingsMenu)
            return UiRefused;
        UiSnapshot fresh = {};
        UiReadState r = Snapshot(fresh);
        if (r != UiReady)
            return r;
        if (!SameBefore(before, fresh))
            return UiPending;
        r = Collision(fresh);
        if (r != UiReady)
            return r;
        UiProviders current = {};
        r = Resolve(fresh, current);
        if (r != UiReady)
            return r;
        if (std::memcmp(&current, &providers, sizeof(current)))
            return UiPending;
        if (!Graph(fresh, current, arena, base, n, expected))
            return UiRefused;
        // Final complete preflight before the FIRST shared mutation.
        UiSnapshot last = {};
        r = Snapshot(last);
        if (r != UiReady)
            return r;
        if (!SameBefore(fresh, last))
            return UiPending;
        UiProviders finalProviders = {};
        r = Resolve(last, finalProviders);
        if (r != UiReady)
            return r;
        if (std::memcmp(&finalProviders, &current, sizeof(current)))
            return UiPending;
        if (!Graph(last, finalProviders, arena, base, n, expected))
            return UiRefused;
        r = Guard();
        if (r != UiReady)
            return r;
        attempted_ = true;
        baseline_ = fresh;
        providers_ = current;
        arena_ = arena;
        arenaBase_ = base;
        // No retry after any shared store: false may mean the store partially occurred.
        if (!Store(fresh.context + 0x34u + fresh.registryCount * 4u, base))
        {
            poisoned_ = true;
            return UiRefused;
        }
        o_.fence(o_.ui.user);
        if (Guard() != UiReady || !Store(fresh.context + 0xa34u, fresh.registryCount + 1u))
        {
            poisoned_ = true;
            return UiRefused;
        }
        o_.fence(o_.ui.user); // hidden complete menu, then publish launcher table.
        if (Guard() != UiReady || !Store(fresh.settingsMenu + 0xb8u, base + 716u))
        {
            poisoned_ = true;
            return UiRefused;
        }
        o_.fence(o_.ui.user);
        if (Guard() != UiReady || !Store(fresh.settingsMenu + 0xb4u, 44u))
        {
            poisoned_ = true;
            return UiRefused;
        }
        o_.fence(o_.ui.user);
        installed_ = true;
        UiSnapshot after = {};
        r = Snapshot(after);
        if (r != UiReady || !Matches(after))
        {
            poisoned_ = true;
            installed_ = false;
            return UiRefused;
        }
        out.menu = base;
        out.launcher = base + 892u;
        out.row = base + 1360u;
        return UiReady;
    }
    bool Matches(const UiSnapshot &now)
    {
        if (!installed_ || poisoned_ || !arena_ || Guard() != UiReady)
            return false;
        if (now.context != baseline_.context || now.settingsMenu != baseline_.settingsMenu ||
            now.settingsIndex != baseline_.settingsIndex || now.registryCount != baseline_.registryCount + 1u ||
            now.itemCount != 44u || now.itemsAddress != arenaBase_ + 716u || now.boldFont != providers_.bold)
            return false;
        for (unsigned i = 0; i < baseline_.registryCount; ++i)
            if (now.registry[i] != baseline_.registry[i])
                return false;
        if (now.registry[baseline_.registryCount] != arenaBase_ || now.items[43] != arenaBase_ + 892u)
            return false;
        if (!o_.ownedArena || !o_.ownedArena(o_.ui.user, arenaBase_, arena_, 3556u) ||
            Name(arenaBase_, 4u, "iw5_custom_maps") != UiReady)
            return false;
        unsigned char menu[188], table[16], item[468];
        if (Read(arenaBase_, menu, 188) != UiReady || Be(menu) != arenaBase_ + 188u || Be(menu + 0xb4u) != 4u ||
            Be(menu + 0xb8u) != arenaBase_ + 700u || Read(arenaBase_ + 700u, table, 16) != UiReady)
            return false;
        const unsigned children[] = {2764u, 1360u, 1828u, 2296u};
        for (unsigned i = 0; i < 4; ++i)
        {
            if (Be(table + i * 4u) != arenaBase_ + children[i] ||
                Read(arenaBase_ + children[i], item, 468) != UiReady || Be(item + 0x134u) != arenaBase_)
                return false;
            if (children[i] == 2296u && Be(item + 0xacu) != providers_.material)
                return false;
        }
        if (Read(arenaBase_ + 892u, item, 468) != UiReady || Be(item + 0x134u) != baseline_.settingsMenu)
            return false;
        for (unsigned i = 0; i < 43; ++i)
            if (now.items[i] != baseline_.items[i])
                return false;
        if (Be(now.menuWire) != Be(baseline_.menuWire) || Be(now.menuWire + 4) != Be(baseline_.menuWire + 4) ||
            std::memcmp(now.menuWire + 8, baseline_.menuWire + 8, 20) ||
            Be(now.menuWire + 0x38) != Be(baseline_.menuWire + 0x38) ||
            Be(now.menuWire + 0x44) != Be(baseline_.menuWire + 0x44))
            return false;
        UiProviders p = {};
        return Resolve(now, p) == UiReady && !std::memcmp(&p, &providers_, sizeof(p));
    }
    // No Reset method. A registry/provider/menu epoch change after publication is
    // terminal for this instance. Keep its arena resident unchanged; never reclaim
    // or overwrite orphaned graph bytes. Reattach/new epochs are unsupported here.
    void ObserveEpoch(const UiSnapshot &now)
    {
        if (installed_ && !Matches(now))
        {
            poisoned_ = true;
            installed_ = false;
        }
    }
};
} // namespace iw5_custom_map_menu
