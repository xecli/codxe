// Private source integration; included inside selected profile namespace.
namespace patchruntime
{
using namespace native_picker;
namespace patched_paint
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
// Diagnostics of the last paint capture: the number of the check that refused (0 = passed), the route it
// was on, and the slot inputs. Read by the row trace only.
struct PatchedPaintDiag
{
    unsigned stage, route, registryCount, stackCount, visible, flags;
};
inline PatchedPaintDiag &PaintDiag()
{
    static PatchedPaintDiag d = {0u, 0u, 0u, 0u, 0u, 0u};
    return d;
}
inline bool Refuse(unsigned stage)
{
    PaintDiag().stage = stage;
    return false;
}
inline bool Once(const PaintOps &o, const PaintExpected &e, Stamp &s)
{
    std::memset(&s, 0, sizeof(s));
    if (e.context != 0x836E5AF8u || !e.registryCount || e.registryCount >= 640u || !In(e, e.ownedMenu, 188u))
        return Refuse(1u);
    // The owned page sits right after the registry it was published on. A zone loaded later (a mod's mod.ff with
    // the preview zones) may append menus after it: the page must still be at its own index, but the registry may
    // be longer. A shorter registry, or anything else at that index, is refused as before.
    if (!Word(o, e.context + 0xA34u, s.registryCount) || s.registryCount < e.registryCount + 1u ||
        s.registryCount >= 640u || !Word(o, e.context + 0x34u + e.registryCount * 4u, s.owned) ||
        s.owned != e.ownedMenu)
    {
        static unsigned lines = 0u;
        if (lines < 16u)
        {
            ++lines;
            DbgPrint("[codxe][IW5][CustomMaps] paint-registry refused count=%u expected=%u owned-at-index=%08X page=%08X\n",
                     s.registryCount, e.registryCount + 1u, s.owned, e.ownedMenu);
        }
        return Refuse(2u);
    }
    if (s.registryCount != e.registryCount + 1u)
    {
        static unsigned lines = 0u;
        if (lines < 8u)
        {
            ++lines;
            DbgPrint("[codxe][IW5][CustomMaps] paint-registry grew count=%u expected=%u (page still at its index)\n",
                     s.registryCount, e.registryCount + 1u);
        }
    }
    PaintDiag().registryCount = s.registryCount;
    if (!Word(o, e.context + 0xA78u, s.stackCount) || !s.stackCount || s.stackCount > 16u)
        return Refuse(3u);
    if (!Read(o, e.context + 0xA38u, reinterpret_cast<unsigned char *>(s.stack), s.stackCount * 4u))
        return Refuse(4u);
    for (unsigned i = 0; i < s.stackCount; ++i)
    {
        const unsigned char *b = reinterpret_cast<const unsigned char *>(s.stack) + 4u * i;
        s.stack[i] = Be(b);
    }
    unsigned route = 2u;
    for (unsigned k = 0; k < 2u; ++k)
    {
        PaintDiag().route = k;
        const PaintRoute &r = e.routes[k];
        if (r.index >= e.registryCount || r.itemCount != PatchRouteProfile(k)->count || !Span(r.menu, 188u) ||
            !Span(r.table, r.itemCount * 4u) || !Span(r.item, 468u) || !Span(r.listBox, 476u))
            return Refuse(5u);
        std::uint32_t actual = 0;
        if (!Word(o, e.context + 0x34u + r.index * 4u, actual) || actual != r.menu || !Word(o, r.menu, s.menus[k][0]) ||
            s.menus[k][0] != r.menuData || !Word(o, r.menu + 4u, s.menus[k][1]) || s.menus[k][1] != r.name ||
            !Equal(o, r.name, k ? "settings_map_rotation" : "settings_map") || !Word(o, r.menu + 180u, s.menus[k][2]) ||
            s.menus[k][2] != r.itemCount || !Word(o, r.menu + 184u, s.menus[k][3]) || s.menus[k][3] != r.table ||
            !Word(o, r.table + PatchRouteProfile(k)->feeder * 4u, s.menus[k][4]) || s.menus[k][4] != r.item)
            return Refuse(6u);
        if (!Word(o, r.item + 256u, s.items[k][4]) || s.items[k][4] != 6u || !Word(o, r.item + 376u, s.items[k][5]) ||
            s.items[k][5] != PatchRouteProfile(k)->special || !Word(o, r.item + 308u, s.items[k][0]) ||
            s.items[k][0] != r.menu || !Word(o, r.item + 396u, s.items[k][1]) || s.items[k][1] != r.listBox ||
            !Word(o, r.listBox + 436u, s.items[k][2]) || s.items[k][2] != r.wrapperSet ||
            !Word(o, r.item + 380u, s.items[k][3]))
            return Refuse(7u);
        if (!In(e, r.wrapperSet, 8u) || !In(e, r.wrapperTable, 4u) || !In(e, r.wrapperHandler, 8u) ||
            !In(e, r.wrapperScript, sizeof("\"execNow\" \"iw5_custom_maps_route\" ;")))
            return Refuse(8u);
        unsigned char set[8], handler[8];
        if (!Read(o, r.wrapperSet, set, 8u) || Be(set) != 1u || Be(set + 4u) != r.wrapperTable ||
            !Word(o, r.wrapperTable, actual) || actual != r.wrapperHandler || !Read(o, r.wrapperHandler, handler, 8u) ||
            Be(handler) != r.wrapperScript || Be(handler + 4u) ||
            !Equal(o, r.wrapperScript, "\"execNow\" \"iw5_custom_maps_route\" ;"))
            return Refuse(9u);
    }
    // Keep an underlying registered stock parent identified while native modal
    // menus or the owned child page are drawn above it. No top-menu assumption.
    for (unsigned i = 0; i < s.stackCount; ++i)
        for (unsigned k = 0; k < 2u; ++k)
            if (s.stack[i] == e.routes[k].menu)
                route = k;
    if (route >= 2u)
        return Refuse(10u);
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
        return Refuse(11u);
    v.subscriberSyntheticAvailable = s.dvars[0].header[8] != 0u;
    v.showDlcMaps = s.dvars[1].header[8] != 0u;
    const std::uint32_t selected = Be(s.dvars[2].header + 8u);
    bool terminated = false;
    for (unsigned i = 0; i < 64u; ++i)
    {
        unsigned char c = 0;
        if (!Read(o, selected + i, &c, 1u))
            return Refuse(12u);
        v.selectedMap[i] = static_cast<char>(c);
        if (!c)
        {
            terminated = true;
            break;
        }
    }
    if (!terminated)
        return Refuse(13u);
    if (!Word(o, e.mapCountAddress, s.mapCount) || !s.mapCount || s.mapCount > 128u)
        return Refuse(14u);
    if (!v.showDlcMaps)
    {
        unsigned visible = v.subscriberSyntheticAvailable ? 1u : 0u;
        // The custom row after BONUS MAPS is counted here exactly as in PickerObserveCategoryFull: the two
        // observations are compared byte for byte before a row's action runs.
        if (PickerCustomRowActive())
            ++visible;
        for (unsigned i = 0; i < s.mapCount; ++i)
        {
            if (!Word(o, e.firstRecord + i * 0xA78u + e.filterOffset, s.filters[i]))
                return Refuse(15u);
            if (!s.filters[i])
                ++visible;
        }
        v.visibleCount = visible;
        // Mapping authority describes the visible mapping, not a cursor lease.
        // A transient native cursor cannot rename synthetic0. Activate independently
        // requires the complete fresh observer/stock closure and valid cursor.
        v.countIndexQualified = visible != 0u;
    }
    {
        PatchedPaintDiag &d = PaintDiag();
        d.stage = 0u;
        d.stackCount = s.stackCount;
        d.visible = v.visibleCount;
        d.flags =
            (v.subscriberSyntheticAvailable ? 1u : 0u) | (v.showDlcMaps ? 2u : 0u) | (v.countIndexQualified ? 4u : 0u);
    }
    return true;
}
} // namespace patched_paint
inline bool CapturePatchedCategoryPaint(const PaintOps &o, const PaintExpected &e, CategoryView &out)
{
    out = CategoryView();
    if (!o.identity || !o.identity(o.user))
        return patched_paint::Refuse(100u);
    patched_paint::Stamp a = {}, b = {};
    if (!patched_paint::Once(o, e, a) || !patched_paint::Once(o, e, b))
        return false;
    if (std::memcmp(&a, &b, sizeof(a)))
        return patched_paint::Refuse(101u);
    if (!o.identity(o.user))
        return patched_paint::Refuse(102u);
    out = a.view;
    return true;
}
class CategoryPublisher
{
    const CategoryPublishOps &o_;
    bool attempted_, installed_, poisoned_;
    UiDualSnapshot before_;
    UiDualOpen open_;
    CategoryStock stock_;
    CategoryPageView page_;
    CategoryPublisher(const CategoryPublisher &);
    CategoryPublisher &operator=(const CategoryPublisher &);
    static std::uint32_t Be(const unsigned char *p)
    {
        return UiReadBatch::Be(p);
    }
    static void Put(unsigned char *p, std::uint32_t v)
    {
        p[0] = static_cast<unsigned char>(v >> 24);
        p[1] = static_cast<unsigned char>(v >> 16);
        p[2] = static_cast<unsigned char>(v >> 8);
        p[3] = static_cast<unsigned char>(v);
    }
    UiReadState Snapshot(UiDualSnapshot &s)
    {
        ReadOnlyUiDualAdapter r(o_.ui, o_.profile);
        return r.Inspect(0, s);
    }
    static bool RouteSame(const UiRoute &a, const UiRoute &b, bool active)
    {
        if (a.menu != b.menu || a.index != b.index || a.itemCount != b.itemCount || a.itemsAddress != b.itemsAddress ||
            std::memcmp(a.items, b.items, a.itemCount * 4u))
            return false;
        if (!active)
            return !std::memcmp(a.menuWire, b.menuWire, 188);
        return !std::memcmp(a.menuWire, b.menuWire, 76) && !std::memcmp(a.menuWire + 92, b.menuWire + 92, 96);
    }
    bool In(const CategoryPageView &p, std::uint32_t address, std::size_t bytes) const
    {
        return address >= p.base && std::uint64_t(address) + bytes <= std::uint64_t(p.base) + p.bytes;
    }
    const unsigned char *At(const CategoryPageView &p, std::uint32_t address) const
    {
        return p.arena + (address - p.base);
    }
    bool Shape(const CategoryPageView &p)
    {
        if (!p.arena || !p.expected || p.arena == p.expected || !p.base || !p.expectedBase || (p.base & 15u) ||
            (p.expectedBase & 15u) || (reinterpret_cast<std::uintptr_t>(p.arena) & 15u) || !p.bytes || !p.pageBytes ||
            p.pageBytes > p.bytes || p.bytes > 1048576u || std::uint64_t(p.base) + p.bytes > 0x100000000ULL ||
            std::uint64_t(p.expectedBase) + p.bytes > 0x100000000ULL || !In(p, p.menu, 188u) || !In(p, p.row, 468u) ||
            !In(p, p.data, 512u) || !In(p, p.table, 196u))
            return false;
        static const char name[] = "iw5_custom_maps";
        const unsigned char *m = At(p, p.menu);
        const std::uint32_t n = Be(m + 4);
        if (Be(m) != p.data || Be(m + 180) != 49u || Be(m + 184) != p.table || Be(At(p, p.data)) != 1u ||
            At(p, p.data)[508] != (p.expected + (p.data - p.base))[508])
            return false;
        if (!In(p, n, sizeof(name)) || std::memcmp(At(p, n), name, sizeof(name)) || Be(At(p, p.row) + 308) != p.menu)
            return false;
        static const char script[] = "\"execNow\" \"iw5_custom_maps_route\" ;";
        for (unsigned k = 0; k < 2u; ++k)
        {
            if (std::uint64_t(p.wrapperSet[k]) < std::uint64_t(p.base) + p.pageBytes ||
                std::uint64_t(p.wrapperTable[k]) < std::uint64_t(p.base) + p.pageBytes ||
                std::uint64_t(p.wrapperHandler[k]) < std::uint64_t(p.base) + p.pageBytes ||
                std::uint64_t(p.wrapperScript[k]) < std::uint64_t(p.base) + p.pageBytes || !In(p, p.wrapperSet[k], 8) ||
                !In(p, p.wrapperTable[k], 4) || !In(p, p.wrapperHandler[k], 8) ||
                !In(p, p.wrapperScript[k], sizeof(script)))
                return false;
            const unsigned char *s = At(p, p.wrapperSet[k]), *h = At(p, p.wrapperHandler[k]);
            if (Be(s) != 1u || Be(s + 4) != p.wrapperTable[k] || Be(At(p, p.wrapperTable[k])) != p.wrapperHandler[k] ||
                Be(h) != p.wrapperScript[k] || Be(h + 4) ||
                std::memcmp(At(p, p.wrapperScript[k]), script, sizeof(script)))
                return false;
        }
        return true;
    }
    UiReadState Collision(const UiDualSnapshot &s)
    {
        UiReadBatch b(o_.ui);
        UiReadState r = b.Begin();
        if (r != UiReady)
            return r;
        for (unsigned i = 0; i < s.registryCount; ++i)
        {
            std::uint32_t n = 0;
            unsigned char text[15];
            if ((r = b.Word(s.registry[i] + 4, n)) != UiReady)
                return r;
            if ((r = b.Read(n, text, 15)) != UiReady)
                return r;
            if (!std::memcmp(text, "iw5_custom_maps", 15))
                return UiRefused;
        }
        return b.End();
    }
    // Publication writes four words, then the layout writes of route 0 and then of route 1. Stage n means the first
    // n writes are done; layout write j of route k is write LayoutWrite(k, j). Publish has checked the counts.
    unsigned LayoutWrite(unsigned k, unsigned j) const
    {
        return 4u + (k ? stock_.routes[0].writeCount : 0u) + j;
    }
    unsigned FinalStage() const
    {
        return 4u + stock_.routes[0].writeCount + stock_.routes[1].writeCount;
    }
    // An expression swap is still the one captured: the item still has the same expression array with a rect-y
    // entry at the same place, the stock Statement still holds its entries with the original constant, and the
    // owned copy still points at its own entries holding the moved constant.
    UiReadState SwapChain(UiReadBatch &b, const CategoryStockRoute &s, const CategoryLayoutWrite &w)
    {
        const CategoryHighlight *h = 0;
        for (unsigned i = 0; i < s.highlightCount && i < CategoryMaxHighlights; ++i)
            if (s.highlights[i].item == w.item)
                h = &s.highlights[i];
        if (!h || h->copy >= s.copyCount || h->copy >= CategoryMaxHighlights)
            return UiRefused;
        const CategoryExpressionCopy &x = s.copies[h->copy];
        const std::uint32_t copyEntries = Be(reinterpret_cast<const unsigned char *>(x.statementCopy) + 4);
        std::uint32_t word = 0;
        UiReadState r = UiReady;
        if ((r = b.Word(w.item + 404u, word)) != UiReady || word != h->expressions ||
            (r = b.Word(h->expressions + 8u * h->expression, word)) != UiReady || word != 1u ||
            (r = b.Word(x.statement + 4u, word)) != UiReady || word != x.entries ||
            (r = b.Word(x.entries + 12u * x.token + 8u, word)) != UiReady || word != x.original ||
            (r = b.Word(w.patched, word)) != UiReady || word != x.numEntries ||
            (r = b.Word(w.patched + 4u, word)) != UiReady || word != copyEntries ||
            (r = b.Word(copyEntries + 12u * x.token + 8u, word)) != UiReady || word != x.patched)
            return r == UiReady ? UiRefused : r;
        return UiReady;
    }
    // An item's float expressions (count at +400, array of {target, Statement *} at +404). position counts the
    // entries that set the rect (targets 0 to 3: x, y, w, h); rectY is the index of the one rect-y entry, when there
    // is exactly one and no other rect entry. plausible is false for a count or array no menu can hold.
    UiReadState Expressions(UiReadBatch &b, const unsigned char *w, unsigned &position, unsigned &rectY,
                            std::uint32_t &array, std::uint32_t &statement, bool &plausible)
    {
        const std::uint32_t count = Be(w + 400);
        array = Be(w + 404);
        position = 0u;
        rectY = 16u;
        statement = 0u;
        plausible = true;
        if (!count)
            return UiReady;
        unsigned char e[8u * 16u];
        if (count > 16u || !CategoryDataPointer(array, 8u * count))
        {
            plausible = false;
            return UiReady;
        }
        UiReadState r = b.Read(array, e, 8u * count);
        if (r != UiReady)
            return r;
        for (unsigned i = 0; i < count; ++i)
            if (Be(e + 8u * i) <= 3u)
            {
                ++position;
                if (Be(e + 8u * i) == 1u)
                {
                    rectY = i;
                    statement = Be(e + 8u * i + 4u);
                }
            }
        if (position != 1u || rectY >= 16u)
            rectY = 16u;
        return UiReady;
    }
    static void Log(const char *line, unsigned k, unsigned i, std::uint32_t a, std::uint32_t b2, std::uint32_t c,
                    std::uint32_t d, std::uint32_t e, std::uint32_t f, std::uint32_t g)
    {
        static unsigned lines = 0u;
        if (lines < 40u)
        {
            ++lines;
            DiagPrint(line, k, i, a, b2, c, d, e, f, g);
        }
    }
    // Finds what moves with route k's list and records it in s (see CategoryStockRoute). Only read failures are
    // returned; anything that does not look like the expected layout leaves the route with no writes, and logs.
    UiReadState CaptureLayout(UiReadBatch &b, unsigned k, const UiRoute &route, const unsigned char *item,
                              const unsigned char *list, CategoryStockRoute &s, const CategoryStockRoute *earlier)
    {
        s.elementHeight = Be(list + 40);
        s.writeCount = s.highlightCount = s.copyCount = 0u;
        const float eh = CategoryFloatBits(s.elementHeight);
        unsigned position = 0u, rectY = 16u, headers = 0u, highlights = 0u, skipped = 0u;
        unsigned headerIndex[CategoryMaxHeaders] = {};
        std::uint32_t headerItem[CategoryMaxHeaders] = {}, headerRect[CategoryMaxHeaders] = {},
                      headerClient[CategoryMaxHeaders] = {}, array = 0u, statement = 0u;
        bool plausible = true;
        UiReadState r = Expressions(b, item, position, rectY, array, statement, plausible);
        if (r != UiReady)
            return r;
        // List +40 is elementHeight, +472 elementHeightExp, item +68 the static window flags (0x200000
        // horizontal). The list must be static (no rect expression) with a plain fixed row height.
        bool ok = plausible && !position && !Be(list + 472) && !(Be(item + 68) & 0x200000u) &&
                  CategoryRowHeight(s.elementHeight);
        for (unsigned i = 0; ok && i < route.itemCount && i < 64u; ++i)
        {
            const std::uint32_t candidate = route.items[i];
            if (!candidate || candidate == s.item)
                continue;
            unsigned char w[408];
            if (!CategoryDataPointer(candidate, sizeof(w)))
            {
                ok = false;
                break;
            }
            if ((r = b.Read(candidate, w, sizeof(w))) != UiReady ||
                (r = Expressions(b, w, position, rectY, array, statement, plausible)) != UiReady)
                return r;
            if (!plausible)
            {
                ok = false;
                break;
            }
            if (!position && CategoryHeaderOfList(item, w, eh))
            {
                if (headers < CategoryMaxHeaders)
                {
                    headerIndex[headers] = i;
                    headerItem[headers] = candidate;
                    headerRect[headers] = Be(w + 8);
                    headerClient[headers] = Be(w + 28);
                }
                ++headers;
                continue;
            }
            if (rectY >= 16u)
                continue;
            // A highlight candidate: an item with one rect-y expression that sits in the list's column or names the
            // list in that expression (the selection icon beside the rows starts just past the column), and whose
            // expression is a sum with a top-level constant.
            const bool column = CategoryColumnOverlap(item, w);
            unsigned char st[CategoryStatementBytes], en[12u * CategoryMaxTokens];
            if (!CategoryDataPointer(statement, CategoryStatementBytes))
            {
                if (!column)
                    continue;
                ok = false;
                break;
            }
            if ((r = b.Read(statement, st, sizeof(st))) != UiReady)
                return r;
            const std::uint32_t numEntries = Be(st), entries = Be(st + 4);
            if (!numEntries || numEntries > CategoryMaxTokens || !CategoryDataPointer(entries, 12u * numEntries))
            {
                if (!column)
                    continue;
                ok = false;
                break;
            }
            if ((r = b.Read(entries, en, 12u * numEntries)) != UiReady)
                return r;
            if (!column && !CategoryNamesList(en, numEntries, Be(item)))
                continue;
            unsigned token = numEntries;
            std::uint32_t original = 0u, patched = 0u;
            const unsigned result = CategoryTopLevelConstant(en, numEntries, s.elementHeight, token, original, patched);
            Log("[codxe][IW5][CustomMaps] list-move route=%u highlight item=%u statement=%08X entries=%u flags=%08X "
                "result=%u token=%u old=%08X new=%08X\n",
                k, i, statement, numEntries, Be(st + 12), result, token, original, patched);
            if (result != CategoryOperandOk)
            {
                ++skipped;
                continue;
            }
            if (highlights < CategoryMaxHighlights)
            {
                // Items sharing a Statement share one copy.
                unsigned c = 0;
                while (c < s.copyCount && s.copies[c].statement != statement)
                    ++c;
                if (c == s.copyCount)
                {
                    CategoryExpressionCopy &x = s.copies[c];
                    x.statement = statement;
                    x.entries = entries;
                    x.numEntries = numEntries;
                    x.supportingData = Be(st + 8);
                    x.token = token;
                    x.original = original;
                    x.patched = patched;
                    unsigned char *copy = reinterpret_cast<unsigned char *>(x.statementCopy);
                    std::memcpy(copy, st, sizeof(st));
                    Put(copy + 4, CategoryAddress(x.entriesCopy));
                    // The copy's cached execute times are cleared so the engine evaluates it afresh rather than
                    // trusting a result cached for the stock expression.
                    std::memset(copy + 32, 0, 16u);
                    std::memcpy(x.entriesCopy, en, 12u * numEntries);
                    Put(reinterpret_cast<unsigned char *>(x.entriesCopy) + 12u * token + 8u, patched);
                    ++s.copyCount;
                }
                CategoryHighlight &h = s.highlights[highlights];
                h.item = candidate;
                h.expressions = array;
                h.expression = rectY;
                h.copy = c;
            }
            ++highlights;
        }
        ok = ok && headers >= 1u && headers <= CategoryMaxHeaders && highlights >= 1u &&
             highlights <= CategoryMaxHighlights;
        // The list, then its headers (rectClient.y, then rect.y), then the expression swaps.
        unsigned n = 0u;
        for (unsigned j = 0; ok && j <= headers; ++j)
        {
            const std::uint32_t target = j ? headerItem[j - 1u] : s.item;
            const std::uint32_t client = j ? headerClient[j - 1u] : Be(item + 28),
                                rect = j ? headerRect[j - 1u] : Be(item + 8);
            CategoryLayoutWrite &a = s.writes[n++], &c = s.writes[n++];
            a.address = target + 28u;
            a.original = client;
            a.kind = CategoryWriteClientY;
            a.item = target;
            c.address = target + 8u;
            c.original = rect;
            c.kind = CategoryWriteRectY;
            c.item = target;
            ok = CategoryRowUp(client, s.elementHeight, a.patched) && CategoryRowUp(rect, s.elementHeight, c.patched);
        }
        for (unsigned j = 0; ok && j < highlights; ++j)
        {
            const CategoryHighlight &h = s.highlights[j];
            CategoryLayoutWrite &a = s.writes[n++];
            a.address = h.expressions + 8u * h.expression + 4u;
            a.original = s.copies[h.copy].statement;
            a.patched = CategoryAddress(s.copies[h.copy].statementCopy);
            a.kind = CategoryWriteExpression;
            a.item = h.item;
        }
        // The two menus are separate, so no word may be written by both routes.
        for (unsigned j = 0; ok && earlier && j < n; ++j)
            for (unsigned l = 0; l < earlier->writeCount && l < CategoryMaxWrites; ++l)
                ok = ok && earlier->writes[l].address != s.writes[j].address;
        if (ok)
        {
            s.writeCount = n;
            s.highlightCount = highlights;
        }
        else
            s.writeCount = s.highlightCount = s.copyCount = 0u;
        ok = ok && CategoryLayoutValid(s);
        if (!ok)
            s.writeCount = s.highlightCount = s.copyCount = 0u;
        Log("[codxe][IW5][CustomMaps] list-move route=%u list=%u y=%08X elementHeight=%08X headers=%u highlights=%u "
            "skipped=%u copies=%u writes=%u\n",
            k, PatchRouteProfile(k)->feeder, Be(item + 28), s.elementHeight, headers, highlights, skipped, s.copyCount,
            s.writeCount);
        // Unused header slots print as 0.
        Log("[codxe][IW5][CustomMaps] list-move route=%u headers=%u items %u %u %u %u %u %u highlights=%u\n", k,
            headers, headerIndex[0], headerIndex[1], headerIndex[2], headerIndex[3], headerIndex[4], headerIndex[5],
            highlights);
        return UiReady;
    }
    UiReadState State(unsigned stage, bool active)
    {
        return State(stage, active, stage);
    }
    // registryStage is the stage of the two registry writes alone (0 none, 1 the page at its index, 2 the count
    // too); the event sets and layout writes are checked at stage. Re-registration (Reregister) checks the routes
    // fully published while the registry is back at its stock state.
    UiReadState State(unsigned stage, bool active, unsigned registryStage)
    {
        UiDualSnapshot now = {};
        UiReadState r = Snapshot(now);
        if (r != UiReady)
            return r;
        if (now.context != before_.context || now.boldFont != before_.boldFont ||
            now.registryCount != before_.registryCount + (registryStage >= 2u ? 1u : 0u))
            return UiRefused;
        for (unsigned i = 0; i < before_.registryCount; ++i)
            if (now.registry[i] != before_.registry[i])
                return UiRefused;
        if (registryStage >= 2u && now.registry[before_.registryCount] != page_.menu)
            return UiRefused;
        for (unsigned k = 0; k < 2u; ++k)
            if (!RouteSame(before_.routes[k], now.routes[k], active))
                return UiRefused;
        NativeUiDualOpen original(o_.ui, o_.profile);
        if ((r = original.RevalidateOriginal(open_)) != UiReady)
            return r;
        if (!active && (r = original.Inactive(now)) != UiReady)
            return r;
        UiReadBatch b(o_.ui);
        if ((r = b.Begin()) != UiReady)
            return r;
        std::uint32_t word = 0;
        if (registryStage == 1u &&
            ((r = b.Word(before_.context + 0x34u + before_.registryCount * 4u, word)) != UiReady || word != page_.menu))
            return r == UiReady ? UiRefused : r;
        for (unsigned k = 0; k < 2u; ++k)
        {
            if ((r = b.Word(open_.routes[k].menuData + 24u, word)) != UiReady)
                return r;
            if (word != open_.routes[k].eventSet)
                return UiRefused;
            if ((r = b.Word(stock_.routes[k].listBox + 436u, word)) != UiReady)
                return r;
            const std::uint32_t expected = stage >= 3u + k ? page_.wrapperSet[k] : stock_.routes[k].originalEventSet;
            if (word != expected)
                return UiRefused;
            const CategoryStockRoute &s = stock_.routes[k];
            for (unsigned j = 0; j < s.writeCount && j < CategoryMaxWrites; ++j)
            {
                const CategoryLayoutWrite &w = s.writes[j];
                // rect.y belongs to the engine once a menu is open (it lays the items out again from rectClient), so
                // it is checked only while publishing, when both menus are closed.
                if (active && w.kind == CategoryWriteRectY)
                    continue;
                if ((r = b.Word(w.address, word)) != UiReady)
                    return r;
                if (word != (stage > LayoutWrite(k, j) ? w.patched : w.original))
                    return UiRefused;
                if (w.kind == CategoryWriteExpression && (r = SwapChain(b, s, w)) != UiReady)
                    return r;
            }
        }
        if ((r = b.End()) != UiReady)
            return r;
        for (unsigned k = 0; k < 2u; ++k)
        {
            r = o_.stockReady(o_.ui.user, k, now, stock_.routes[k],
                              stage >= 3u + k ? page_.wrapperSet[k] : stock_.routes[k].originalEventSet);
            if (r != UiReady)
                return r;
        }
        return o_.pageReady(o_.ui.user, page_, active);
    }
    UiReadState Fail(UiReadState r)
    {
        if (attempted_)
        {
            poisoned_ = true;
            installed_ = false;
            return UiRefused;
        }
        return r;
    }

  public:
    explicit CategoryPublisher(const CategoryPublishOps &o)
        : o_(o), attempted_(false), installed_(false), poisoned_(false), before_(), open_(), stock_(), page_()
    {
    }
    bool Attempted() const
    {
        return attempted_;
    }
    bool Installed() const
    {
        return installed_;
    }
    bool Poisoned() const
    {
        return poisoned_;
    }
    UiReadState Capture(UiDualSnapshot &before, UiDualOpen &open, CategoryStock &stock)
    {
        if (attempted_ || poisoned_ || !o_.stockReady)
            return UiRefused;
        UiReadState r = Snapshot(before);
        if (r != UiReady)
            return r;
        if (!before.registryCount || before.registryCount >= 640u)
            return UiRefused;
        NativeUiDualOpen op(o_.ui, o_.profile);
        if ((r = op.Capture(before, open)) != UiReady)
            return r;
        UiReadBatch b(o_.ui);
        if ((r = b.Begin()) != UiReady)
            return r;
        for (unsigned k = 0; k < 2u; ++k)
        {
            const UiRoute &route = before.routes[k];
            if (route.itemCount != UiStockCount(k) || route.items[PatchRouteProfile(k)->feeder] == 0u)
                return UiRefused;
            unsigned char item[468], list[476];
            stock.routes[k].item = route.items[PatchRouteProfile(k)->feeder];
            if ((r = b.Read(stock.routes[k].item, item, 468)) != UiReady)
                return r;
            if (Be(item + 256) != 6u || Be(item + 376) != PatchRouteProfile(k)->special || Be(item + 308) != route.menu)
                return UiRefused;
            stock.routes[k].listBox = Be(item + 396);
            if (!stock.routes[k].listBox || (stock.routes[k].listBox & 3u) ||
                (r = b.Read(stock.routes[k].listBox, list, 476)) != UiReady)
                return r == UiReady ? UiRefused : r;
            stock.routes[k].originalEventSet = Be(list + 436);
            if (!stock.routes[k].originalEventSet || (stock.routes[k].originalEventSet & 3u))
                return UiRefused;
            if ((r = CaptureLayout(b, k, route, item, list, stock.routes[k], k ? &stock.routes[0] : 0)) != UiReady)
                return r;
        }
        if ((r = b.End()) != UiReady)
            return r;
        for (unsigned k = 0; k < 2u; ++k)
            if ((r = o_.stockReady(o_.ui.user, k, before, stock.routes[k], stock.routes[k].originalEventSet)) !=
                UiReady)
                return r;
        return UiReady;
    }
    UiReadState Publish(const UiDualSnapshot &before, const UiDualOpen &open, const CategoryStock &stock,
                        const CategoryPageView &page)
    {
        if (attempted_ || poisoned_ || !o_.write || !o_.fence || !o_.pageReady || !o_.stockReady ||
            !before.registryCount || before.registryCount >= 640u)
            return UiRefused;
        for (unsigned k = 0; k < 2u; ++k)
        {
            const UiRoute &route = before.routes[k];
            if (route.itemCount != UiStockCount(k) || route.index >= before.registryCount ||
                before.registry[route.index] != route.menu ||
                stock.routes[k].item != route.items[PatchRouteProfile(k)->feeder] || !stock.routes[k].listBox ||
                (stock.routes[k].listBox & 3u) || !stock.routes[k].originalEventSet ||
                (stock.routes[k].originalEventSet & 3u))
                return UiRefused;
            // The layout writes must still describe the captured move, through items of this route's menu (the
            // list, a header at +8/+28, or a highlight's expression entry), into copies held by this stock record.
            const CategoryStockRoute &s = stock.routes[k];
            if (!CategoryLayoutValid(s))
                return UiRefused;
            for (unsigned j = 0; j < s.writeCount; ++j)
            {
                const CategoryLayoutWrite &w = s.writes[j];
                bool listed = false;
                for (unsigned i = 0; i < route.itemCount && i < 64u; ++i)
                    listed = listed || route.items[i] == w.item;
                bool placed = w.kind == CategoryWriteClientY ? w.address == w.item + 28u
                              : w.kind == CategoryWriteRectY ? w.address == w.item + 8u
                                                             : false;
                for (unsigned i = 0; w.kind == CategoryWriteExpression && i < s.highlightCount; ++i)
                    placed =
                        placed || (s.highlights[i].item == w.item &&
                                   w.address == s.highlights[i].expressions + 8u * s.highlights[i].expression + 4u);
                if (!listed || !placed)
                    return UiRefused;
            }
        }
        if (stock.routes[0].writeCount + stock.routes[1].writeCount > 2u * CategoryMaxWrites)
            return UiRefused;
        UiReadState r = o_.ui.guard ? o_.ui.guard(o_.ui.user, 0) : UiRefused;
        if (r != UiReady)
            return r;
        if ((r = o_.pageReady(o_.ui.user, page, false)) != UiReady)
            return r;
        if (!Shape(page) || std::memcmp(page.arena, page.expected, page.bytes))
            return UiRefused;
        before_ = before;
        open_ = open;
        stock_ = stock;
        page_ = page;
        if ((r = State(0, false)) != UiReady)
            return r;
        if ((r = Collision(before)) != UiReady)
            return r;
        std::uint32_t addresses[4u + 2u * CategoryMaxWrites] = {before.context + 0x34u + before.registryCount * 4u,
                                                                before.context + 0xa34u, stock.routes[0].listBox + 436u,
                                                                stock.routes[1].listBox + 436u};
        std::uint32_t values[4u + 2u * CategoryMaxWrites] = {page.menu, before.registryCount + 1u, page.wrapperSet[0],
                                                             page.wrapperSet[1]};
        // The layout writes go last, route 0 then route 1, so every earlier stage is exactly the one checked before.
        // rect.y is written with rectClient.y although both menus are closed here (State checks it): the engine lays
        // a menu out again from rectClient when it opens, and the matching rect keeps any earlier draw consistent.
        unsigned writes = 4u;
        for (unsigned k = 0; k < 2u; ++k)
            for (unsigned j = 0; j < stock.routes[k].writeCount; ++j)
            {
                addresses[writes] = stock.routes[k].writes[j].address;
                values[writes++] = stock.routes[k].writes[j].patched;
            }
        if (writes != FinalStage())
            return UiRefused;
        for (unsigned i = 0; i < writes; ++i)
        {
            if ((r = State(i, false)) != UiReady)
                return Fail(r);
            if ((r = o_.ui.guard(o_.ui.user, 0)) != UiReady)
                return Fail(r);
            unsigned char bytes[4];
            Put(bytes, values[i]);
            attempted_ = true;
            if (!o_.write(o_.ui.user, addresses[i], bytes, 4))
            {
                poisoned_ = true;
                return UiRefused;
            }
            o_.fence(o_.ui.user);
            if ((r = o_.ui.guard(o_.ui.user, 0)) != UiReady)
                return Fail(r);
        }
        if ((r = State(writes, false)) != UiReady)
            return Fail(r);
        installed_ = true;
        return UiReady;
    }
    UiReadState Matches()
    {
        if (!installed_ || poisoned_ || !attempted_)
            return UiRefused;
        return State(FinalStage(), true);
    }
    // A frontend menu reload (entering split screen or System Link, a profile change) empties the UI context's menu
    // registry and adds the stock menus again from the same menu list: the same menuDef_t objects, so both map lists
    // still carry the page's event-set wrapper and moved layout, but the page is no longer registered (seen on the
    // console: count 441 where the page made it 442, nothing at index 441). Pressing A on a map then ran the wrapper
    // and the paint check refused every row, stock maps included (CX-141). Only that exact state is repaired: the
    // registry equal to the one the page was published on, and every route write, the page bytes and the stock
    // closures exactly as published. The page goes back at its index, then the count, as Publish wrote them, each
    // write checked before and after; any mismatch on the way poisons the publisher as in Publish.
    UiReadState Reregister()
    {
        if (!installed_ || poisoned_ || !attempted_ || !o_.write || !o_.fence || !o_.ui.guard ||
            before_.registryCount >= 639u)
            return UiRefused;
        const unsigned last = FinalStage();
        UiReadState r = State(last, true, 0u);
        if (r != UiReady)
            return r;
        if ((r = Collision(before_)) != UiReady)
            return r;
        const std::uint32_t addresses[2] = {before_.context + 0x34u + before_.registryCount * 4u,
                                            before_.context + 0xa34u};
        const std::uint32_t values[2] = {page_.menu, before_.registryCount + 1u};
        for (unsigned i = 0; i < 2u; ++i)
        {
            if ((r = State(last, true, i)) != UiReady || (r = o_.ui.guard(o_.ui.user, 0)) != UiReady)
                return i ? Fail(r) : r;
            unsigned char bytes[4];
            Put(bytes, values[i]);
            if (!o_.write(o_.ui.user, addresses[i], bytes, 4))
            {
                poisoned_ = true;
                installed_ = false;
                return UiRefused;
            }
            o_.fence(o_.ui.user);
        }
        if ((r = State(last, true, 2u)) != UiReady)
            return Fail(r);
        return UiReady;
    }
};
} // namespace patchruntime

static const unsigned char PickerScriptWindow[] = {
    125, 136, 2,   166, 72,  37,  57,  225, 148, 33,  251, 96,  124, 124, 27,  120, 124, 155, 35,  120, 124, 186, 43,
    120, 43,  5,   0,   0,   65,  154, 1,   0,   137, 101, 0,   0,   43,  11,  0,   0,   65,  154, 0,   244, 61,  64,
    130, 3,   144, 161, 0,   80,  61,  96,  130, 3,   59,  170, 29,  144, 59,  43,  52,  40,  56,  97,  0,   80,  72,
    3,   4,   45,  129, 97,  0,   80,  124, 127, 27,  120, 43,  11,  0,   0,   65,  154, 0,   200, 137, 99,  0,   0,
    43,  11,  0,   64,  64,  154, 0,   24,  56,  99,  0,   1,   75,  253, 66,  209, 124, 100, 27,  120, 43,  3,   0,
    0,   64,  154, 0,   8,   127, 228, 251, 120, 56,  160, 4,   0,   56,  97,  0,   96,  72,  3,   21,  61,  137, 97,
    0,   96,  43,  11,  0,   59,  64,  154, 0,   20,  137, 97,  0,   97,  125, 106, 7,   116, 47,  10,  0,   0,   65,
    154, 255, 160, 127, 190, 235, 120, 59,  224, 0,   0,   56,  97,  0,   96,  128, 158, 0,   0,   72,  3,   22,  205,
    47,  3,   0,   0,   65,  154, 0,   24,  59,  255, 0,   1,   59,  222, 0,   8,   43,  31,  0,   99,  65,  152, 255,
    224, 72,  0,   0,   36,  87,  235, 24,  56,  57,  93,  0,   4,   56,  161, 0,   80,  127, 100, 219, 120, 127, 131,
    227, 120, 125, 43,  80,  46,  125, 41,  3,   166, 78,  128, 4,   33,  127, 36,  203, 120, 56,  97,  0,   96,  72,
    3,   22,  133, 47,  3,   0,   0,   64,  154, 255, 60,  127, 69,  211, 120, 128, 124, 0,   0,   56,  129, 0,   80,
    75,  255, 8,   61,  75,  255, 255, 40,  56,  33,  4,   160, 72,  37,  57,  20,  0,   0,   0,   0};
