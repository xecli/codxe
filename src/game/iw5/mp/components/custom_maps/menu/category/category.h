#pragma once
#include <cstdint>
namespace iw5_custom_map_menu
{
// These are qualified observations, never cached native authority. The native
// integration must reacquire actual physical stack/item/typed dvars per call.
enum CategoryRoute
{
    CategoryNormal = 0,
    CategoryRotation = 1,
    CategoryOther = 2
};
struct CategoryView
{
    unsigned route, localClient, cursor, visibleCount;
    std::uint32_t context, menu, item, listBox, originalEventSet;
    bool ownerCurrent, titleCurrent, publicationCurrent, callbacksBound;
    bool subscriberSyntheticAvailable, showDlcMaps, countIndexQualified;
    char selectedMap[64];
};
struct CategoryOps
{
    void *user;
    bool (*observe)(void *, CategoryView &);
    const char *(*originalMapName)(void *, int);
    const char *(*originalMapText)(void *, unsigned, std::uint32_t, int, int, std::uint32_t);
    const char *(*originalMapInfo)(void *, const char *, const char *);
    // Stock validation is independent of custom asset/session/readiness gates.
    // It revalidates the actual stock item,parent,listbox,cursor and separately
    // captured whole original43/48 event closure immediately before dispatch.
    bool (*stockReady)(void *, const CategoryView &);
    void (*runOriginal)(void *, const CategoryView &);
    bool (*customReady)(void *, const CategoryView &);
    bool (*openCustom)(void *, const CategoryView &);
};
enum CategoryActivation
{
    CategoryRefused,
    CategoryBusy,
    CategoryOpened,
    CategoryStockDispatched
};
class NativeCategory
{
    const CategoryOps &o_;
    char material_[97];
    bool materialValid_, busy_;
    unsigned lastStep_, lastCursor_;
    NativeCategory(const NativeCategory &);
    NativeCategory &operator=(const NativeCategory &);
    static bool Equal(const char *a, const char *b, unsigned max)
    {
        if (!a || !b)
            return false;
        for (unsigned i = 0; i < max; ++i)
        {
            if (a[i] != b[i])
                return false;
            if (!a[i])
                return true;
        }
        return false;
    }
    bool View(CategoryView &v) const
    {
        return o_.originalMapName && o_.originalMapText && o_.originalMapInfo && o_.observe && o_.observe(o_.user, v) &&
               v.route < 2u && v.localClient == 0u && v.ownerCurrent && v.titleCurrent && v.callbacksBound &&
               v.context && v.menu && v.item && v.listBox && v.originalEventSet;
    }
    bool Slot(const CategoryView &v) const
    {
        return v.countIndexQualified && v.subscriberSyntheticAvailable && !v.showDlcMaps && v.visibleCount > 0u &&
               v.visibleCount <= 1024u;
    }
    bool Synthetic(const CategoryView &v) const
    {
        return v.publicationCurrent && materialValid_ && Slot(v);
    }
    struct Busy
    {
        bool &b;
        explicit Busy(bool &value) : b(value)
        {
            b = true;
        }
        ~Busy()
        {
            b = false;
        }

      private:
        Busy(const Busy &);
        Busy &operator=(const Busy &);
    };

  public:
    explicit NativeCategory(const CategoryOps &o, const char *categoryMaterial)
        : o_(o), materialValid_(false), busy_(false), lastStep_(0u), lastCursor_(~0u)
    {
        for (unsigned i = 0; i < 97u; ++i)
            material_[i] = 0;
        if (!categoryMaterial)
            return;
        unsigned n = 0;
        for (; n < 97u && categoryMaterial[n]; ++n)
        {
            const char c = categoryMaterial[n];
            if (n >= 96u || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                              c == ',' || c == '/' || c == '.' || c == '-'))
                return;
            material_[n] = c;
        }
        materialValid_ = n > 0u && n < 97u;
    }
    static const char *Sentinel()
    {
        return "iw5_custom_maps";
    }
    // Where the last Activate stopped: 1 view, 2 busy, 3 stock check, 4 custom row with a stale selection,
    // 5 custom row not ready or misplaced, 6 stock check before opening, 7 open failed, 8 opened,
    // 9 stock check before dispatch, 10 dispatched to the retail action. lastCursor: the row pressed.
    unsigned lastStep() const
    {
        return lastStep_;
    }
    unsigned lastCursor() const
    {
        return lastCursor_;
    }
    // CUSTOM MAPS is its own row after the stock BONUS MAPS row (row 0), which keeps its retail action.
    static unsigned CustomRow()
    {
        return 1u;
    }
    static const char *WrapperScript()
    {
        return "\"execNow\" \"iw5_custom_maps_route\" ;";
    }
    const char *MapName(int row)
    {
        CategoryView v = {};
        if (row == static_cast<int>(CustomRow()) && View(v) && Synthetic(v))
            return Sentinel();
        return o_.originalMapName ? o_.originalMapName(o_.user, row) : 0;
    }
    const char *MapText(unsigned client, std::uint32_t arg4, int row, int column, std::uint32_t arg7)
    {
        CategoryView v = {};
        if (client == 0u && row == static_cast<int>(CustomRow()) && column == 0 && View(v) && Synthetic(v))
            return "^5Custom Maps";
        return o_.originalMapText ? o_.originalMapText(o_.user, client, arg4, row, column, arg7) : 0;
    }
    const char *MapInfo(const char *column, const char *mapname)
    {
        CategoryView v = {};
        if (Equal(mapname, Sentinel(), 32u) && View(v) && Synthetic(v) && v.cursor == CustomRow())
        {
            if (Equal(column, "longname", 32u))
                return "Custom Maps";
            if (Equal(column, "description", 32u))
                return "Installed custom maps";
            if (Equal(column, "mapimage", 32u))
                return material_;
        }
        return o_.originalMapInfo ? o_.originalMapInfo(o_.user, column, mapname) : 0;
    }
    CategoryActivation Activate()
    {
        CategoryView v = {};
        lastCursor_ = ~0u;
        if (!View(v))
        {
            lastStep_ = 1u;
            return CategoryRefused;
        }
        lastCursor_ = v.cursor;
        if (busy_)
        {
            lastStep_ = 2u;
            return CategoryBusy;
        }
        Busy active(busy_);
        if (!o_.stockReady || !o_.stockReady(o_.user, v))
        {
            lastStep_ = 3u;
            return CategoryRefused;
        }
        const bool sentinel = Equal(v.selectedMap, Sentinel(), 64u);
        // Row 0 (BONUS MAPS) and the map rows run the retail action. The custom row never falls through to a
        // retail select with a stale selection, and unknown index authority cannot make it a retail row.
        if (v.cursor == CustomRow() && (!v.countIndexQualified || (Slot(v) && !sentinel)))
        {
            lastStep_ = 4u;
            return CategoryRefused;
        }
        if (sentinel)
        {
            // An unready or misplaced custom sentinel must never enter retail select.
            if (v.cursor != CustomRow() || !Synthetic(v) || !o_.customReady || !o_.customReady(o_.user, v) ||
                !o_.openCustom)
            {
                lastStep_ = 5u;
                return CategoryRefused;
            }
            if (!o_.stockReady(o_.user, v))
            {
                lastStep_ = 6u;
                return CategoryRefused;
            }
            const bool opened = o_.openCustom(o_.user, v);
            lastStep_ = opened ? 8u : 7u;
            return opened ? CategoryOpened : CategoryRefused;
        }
        if (!o_.runOriginal || !o_.stockReady(o_.user, v))
        {
            lastStep_ = 9u;
            return CategoryRefused;
        }
        lastStep_ = 10u;
        o_.runOriginal(o_.user, v);
        // Original may close the stock page. No saved engine state is read afterward.
        return CategoryStockDispatched;
    }
};
} // namespace iw5_custom_map_menu
