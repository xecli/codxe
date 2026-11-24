#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace iw5_custom_map_menu
{
// stockZone: the zone is also a map of the game's own map table (a usermaps override); its stock map-list
// row keeps the stock metadata, the catalog answers only inside the CUSTOM MAPS page.
struct CatalogEntry
{
    const char *zone;
    const char *label;
    const char *description;
    const char *thumbnail;
    const char *loadscreen;
    const char *longnameKey;
    const char *descriptionKey;
    bool stockZone;
};
// Physical current binding from the glue, not a manufactured frame/session epoch.
struct CatalogScope
{
    bool qualified, ownedChild, ownerCurrent, titleCurrent, published;
    unsigned client;
    std::uint32_t menu, listItem, ownerThread, lifetimeSerial;
};
struct CatalogCountRequest
{
    unsigned client;
    float feeder;
};
struct CatalogSelectionRequest
{
    unsigned client;
    float feeder;
    int row;
};
// Preserve every native argument. Output pointer meanings beyond final flags
// are deliberately opaque. f1=feeder, f2=auxiliary; item is native r4.
struct CatalogTextRequest
{
    unsigned client;
    std::uint32_t item;
    float feeder;
    int row, column;
    std::uint32_t outR8, outR9, outR10, outStack54;
    float auxiliary;
    std::uint32_t outStack5C;
};
struct CatalogOps
{
    void *user;
    bool (*observe)(void *, unsigned, std::uint32_t, CatalogScope &);
    int (*originalCount)(void *, const CatalogCountRequest &);
    const char *(*originalText)(void *, const CatalogTextRequest &);
    void (*originalSelection)(void *, const CatalogSelectionRequest &);
    const char *(*originalInfo)(void *, const char *, const char *);
    // originalText is mandatory for a handled Text call. Glue independently
    // qualifies its continuation/binding even if custom child state is unavailable.
    // The native4096 default zeros final flags and preserves caller output floats.
    bool (*acceptReady)(void *, const CatalogScope &, const CatalogEntry &, unsigned);
    bool (*accept)(void *, const CatalogScope &, const CatalogEntry &, unsigned);
};
enum CatalogAction
{
    CatalogRefused,
    CatalogBusy,
    CatalogHighlighted,
    CatalogAccepted,
    CatalogOriginal
};
class NativeCatalog
{
    const CatalogEntry *entries_;
    unsigned count_;
    const CatalogOps &o_;
    bool valid_, busy_, highlighted_;
    unsigned selected_;
    CatalogScope selectedScope_;
    NativeCatalog(const NativeCatalog &);
    NativeCatalog &operator=(const NativeCatalog &);
    static bool Bounded(const char *s, unsigned n)
    {
        if (!s || !s[0])
            return false;
        for (unsigned i = 0; i < n; ++i)
            if (!s[i])
                return true;
        return false;
    }
    static bool BoundedOrEmpty(const char *s, unsigned n)
    {
        if (!s)
            return false;
        for (unsigned i = 0; i < n; ++i)
            if (!s[i])
                return true;
        return false;
    }
    static bool Equal(const char *a, const char *b, unsigned n)
    {
        if (!a || !b)
            return false;
        for (unsigned i = 0; i < n; ++i)
        {
            if (a[i] != b[i])
                return false;
            if (!a[i])
                return true;
        }
        return false;
    }
    static bool Zone(const char *s)
    {
        if (!Bounded(s, 32u))
            return false;
        for (unsigned i = 0; s[i]; ++i)
            if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_'))
                return false;
        return true;
    }
    static bool Key(const char *s)
    {
        if (!s || !s[0])
            return true;
        if (!Bounded(s, 128u))
            return false;
        for (unsigned i = 0; s[i]; ++i)
            if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_'))
                return false;
        return true;
    }
    // The hover pane's text reaches the translator's single fallback buffer when it is not a loaded key; build 1435
    // answered text the buffer check did not know and broke selection. The buffer check accepts the catalog's own
    // exact texts (PickerHoverCatalogText), so an entry without a key answers its plain description, else empty.
    static const char *Localized(const char *key, const char *text)
    {
        return key && key[0] ? key : text ? text : "";
    }
    static bool Same(const CatalogScope &a, const CatalogScope &b)
    {
        return a.menu == b.menu && a.listItem == b.listItem && a.ownerThread == b.ownerThread &&
               a.lifetimeSerial == b.lifetimeSerial && a.client == b.client;
    }
    bool Scope(unsigned client, std::uint32_t item, CatalogScope &s) const
    {
        std::memset(&s, 0, sizeof(s));
        return valid_ && client == 0u && o_.observe && o_.observe(o_.user, client, item, s) && s.qualified &&
               s.ownedChild && s.ownerCurrent && s.titleCurrent && s.published && !s.client && s.menu && s.listItem &&
               s.ownerThread && s.lifetimeSerial && (!item || item == s.listItem);
    }
    // A row's title is its longname key, else its display name (label: plain map.arena text or the name
    // made from the zone; the fallback-buffer check accepts the catalog's exact texts), else its zone name; its
    // description is its key, else its plain description, else empty. The category's own texts never answer for a row.
    static const char *Field(const CatalogEntry &e, const char *column)
    {
        return Equal(column, "longname", 32u)      ? (e.longnameKey && e.longnameKey[0] ? e.longnameKey
                                                      : e.label && e.label[0]           ? e.label
                                                                                        : e.zone)
               : Equal(column, "description", 32u) ? Localized(e.descriptionKey, e.description)
               : Equal(column, "mapimage", 32u)    ? e.thumbnail
                                                   : 0;
    }
    struct BusyScope
    {
        bool &b;
        explicit BusyScope(bool &v) : b(v)
        {
            b = true;
        }
        ~BusyScope()
        {
            b = false;
        }

      private:
        BusyScope(const BusyScope &);
        BusyScope &operator=(const BusyScope &);
    };

  public:
    static std::uint32_t FeederBits()
    {
        return 0x45800000u;
    } // reserved4096.0, exactfloat
    static bool Custom(float value)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, 4u);
        return bits == FeederBits();
    }
    static const char *PreviewSentinel()
    {
        return "iw5_custom_catalog";
    }
    static const char *AcceptCommand()
    {
        return "iw5_custom_map_accept";
    }
    NativeCatalog(const CatalogEntry *entries, unsigned count, const CatalogOps &ops)
        : entries_(entries), count_(count), o_(ops), valid_(false), busy_(false), highlighted_(false), selected_(0),
          selectedScope_()
    {
        if (!entries || !count || count > 64u)
            return;
        for (unsigned i = 0; i < count; ++i)
        {
            const CatalogEntry &e = entries[i];
            if (!Zone(e.zone) || !Bounded(e.label, 65u) || !BoundedOrEmpty(e.description, 257u) ||
                !BoundedOrEmpty(e.thumbnail, 128u) || !BoundedOrEmpty(e.loadscreen, 128u) || !Key(e.longnameKey) ||
                !Key(e.descriptionKey))
                return;
            for (unsigned j = 0; j < i; ++j)
                if (Equal(e.zone, entries[j].zone, 32u))
                    return;
        }
        valid_ = true;
    }
    int Count(const CatalogCountRequest &r)
    {
        if (r.client || !Custom(r.feeder))
            return o_.originalCount ? o_.originalCount(o_.user, r) : 0;
        CatalogScope s = {};
        return Scope(r.client, 0, s) ? static_cast<int>(count_) : 0;
    }
    // Always perform native default initialization before any custom refusal.
    // No synthesized output defaults: all eleven original args remain unchanged.
    const char *Text(const CatalogTextRequest &r)
    {
        if (!o_.originalText)
            return 0;
        const char *fallback = o_.originalText(o_.user, r);
        if (!fallback)
            return 0;
        if (r.client || !Custom(r.feeder))
            return fallback;
        CatalogScope s = {};
        if (!Scope(r.client, r.item, s) || r.row < 0 || static_cast<unsigned>(r.row) >= count_ || r.column != 0)
            return fallback;
        CatalogScope after = {};
        if (!Scope(r.client, r.item, after) || !Same(s, after))
            return fallback;
        return entries_[r.row].label;
    }
    CatalogAction Highlight(const CatalogSelectionRequest &r)
    {
        if (r.client || !Custom(r.feeder))
        {
            if (o_.originalSelection)
                o_.originalSelection(o_.user, r);
            return CatalogOriginal;
        }
        if (busy_)
            return CatalogBusy;
        BusyScope active(busy_);
        CatalogScope s = {};
        if (!Scope(r.client, 0, s) || r.row < 0 || static_cast<unsigned>(r.row) >= count_)
            return CatalogRefused;
        selected_ = static_cast<unsigned>(r.row);
        selectedScope_ = s;
        highlighted_ = true;
        return CatalogHighlighted;
    }
    // Native highlight is private only. Only this separate explicit command may
    // call a fresh action guard and the repo's actual selection/session adapter.
    CatalogAction Accept()
    {
        if (busy_)
            return CatalogBusy;
        BusyScope active(busy_);
        CatalogScope s = {};
        if (!Scope(0, 0, s) || !highlighted_ || selected_ >= count_ || !o_.acceptReady || !o_.accept)
            return CatalogRefused;
        const unsigned index = selected_;
        if (!o_.acceptReady(o_.user, s, entries_[index], index))
            return CatalogRefused;
        CatalogScope after = {};
        if (!Scope(0, 0, after) || !Same(s, after) || selected_ != index)
            return CatalogRefused;
        return o_.accept(o_.user, after, entries_[index], index) ? CatalogAccepted : CatalogRefused;
    }
    // Declared scope: known custom-zone metadata may be read globally for a
    // parent's selected map. Private highlight preview requires the explicit
    // sentinel AND a fresh owned-child binding. No top-menu caller guess.
    const char *Info(const char *column, const char *map)
    {
        if (valid_ && Equal(map, PreviewSentinel(), 32u))
        {
            CatalogScope s = {};
            if (!Scope(0, 0, s))
                return "";
            const unsigned i = highlighted_ && Same(s, selectedScope_) ? selected_ : 0u;
            const char *v = i < count_ ? Field(entries_[i], column) : 0;
            return v ? v : "";
        }
        if (valid_)
            for (unsigned i = 0; i < count_; ++i)
                if (!entries_[i].stockZone && Equal(map, entries_[i].zone, 32u))
                {
                    const char *v = Field(entries_[i], column);
                    if (v)
                        return v;
                }
        return o_.originalInfo ? o_.originalInfo(o_.user, column, map) : 0;
    }
    unsigned selectedIndex() const
    {
        return selected_;
    }
    bool valid() const
    {
        return valid_;
    }
};
} // namespace iw5_custom_map_menu
