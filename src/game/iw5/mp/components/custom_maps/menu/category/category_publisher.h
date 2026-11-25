#pragma once
#include "../map_list_open.h"
#include "../category_page/page_view.h"
#include <cstddef>
#include <cstring>
namespace iw5_custom_map_menu
{
// The inserted CUSTOM MAPS row makes each stock map list one row longer than its box was laid out for, so the last
// map is drawn over the button prompts under the list. Publication moves the list up by one list row
// (elementHeight) together with what is drawn with it, so the list ends where it ends today plus nothing:
//   - the list item and the static header items just above it: rect.y (+8) and rectClient.y (+28) one row up;
//   - the highlight items (selection bar, button icon, divider), whose y comes from a float expression: the item's
//     expression pointer is swapped to a copy owned here whose top-level constant is one row smaller. The stock
//     expressions are shared with other menus (the bonus maps list), so they are never written.
// Everything is found by layout (see CategoryHeaderOfList and CategoryTopLevelConstant). A route with writeCount 0
// keeps its stock layout.
enum
{
    CategoryMaxHeaders = 6u,
    CategoryMaxHighlights = 4u,
    CategoryMaxTokens = 32u,
    CategoryStatementBytes = 80u, // Statement_s: numEntries, entries, supportingData, persistent state (68 bytes)
    CategoryMaxWrites = 2u + 2u * CategoryMaxHeaders + CategoryMaxHighlights
};
enum CategoryWriteKind
{
    CategoryWriteClientY = 0u, // rectClient.y, the stored layout
    CategoryWriteRectY,        // rect.y, the engine's copy of it (laid out again when a menu opens)
    CategoryWriteExpression    // floatExpressions[j].expression, swapped to an owned copy
};
struct CategoryLayoutWrite
{
    std::uint32_t address, original, patched, kind, item;
};
// An owned copy of one stock Statement: the source and its entries, the token holding the top-level constant and
// that constant before and after, and the copy itself (statement words, then the entries array).
struct CategoryExpressionCopy
{
    std::uint32_t statement, entries, numEntries, supportingData, token, original, patched;
    std::uint32_t statementCopy[CategoryStatementBytes / 4u], entriesCopy[3u * CategoryMaxTokens];
};
// A highlight item: its float expression array (item +404) and the index of its rect-y entry in it.
struct CategoryHighlight
{
    std::uint32_t item, expressions, expression, copy;
};
struct CategoryStockRoute
{
    std::uint32_t item, listBox, originalEventSet, elementHeight;
    std::uint32_t writeCount, highlightCount, copyCount;
    CategoryLayoutWrite writes[CategoryMaxWrites];
    CategoryHighlight highlights[CategoryMaxHighlights];
    CategoryExpressionCopy copies[CategoryMaxHighlights];
};
inline float CategoryFloatBits(std::uint32_t bits)
{
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}
inline std::uint32_t CategoryBitsFloat(float f)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    return bits;
}
// A coordinate a menu can hold. NaN fails every comparison, so this also refuses it; the bounds refuse infinity.
inline bool CategoryPlainFloat(float f)
{
    return f >= -8192.0f && f <= 8192.0f;
}
// A list row height worth moving by: a plain value of at least one unit.
inline bool CategoryRowHeight(std::uint32_t elementBits)
{
    const float eh = CategoryFloatBits(elementBits);
    return eh >= 1.0f && eh <= 8192.0f;
}
// A data pointer to n bytes: 4-aligned and inside the range title heap, zone and module memory live in.
inline bool CategoryDataPointer(std::uint32_t p, std::uint32_t n)
{
    return p && !(p & 3u) && p >= 0x40000000u && std::uint64_t(p) + n <= 0xE0000000ULL;
}
// A coordinate one row up, or false when either value is not a plain coordinate.
inline bool CategoryRowUp(std::uint32_t yBits, std::uint32_t elementBits, std::uint32_t &moved)
{
    const float y = CategoryFloatBits(yBits), up = y - CategoryFloatBits(elementBits);
    if (!CategoryPlainFloat(y) || !CategoryRowHeight(elementBits) || !CategoryPlainFloat(up) || !(up < y))
        return false;
    moved = CategoryBitsFloat(up);
    return true;
}
// Window layout, at the start of an item (window_t): rect at +4 (x +4, y +8) and rectClient at +24 (x +24, y +28,
// w +32, h +36, horzAlign and vertAlign bytes +40/+41). The two items' horizontal spans overlap (in rectClient).
inline bool CategoryColumnOverlap(const unsigned char *list, const unsigned char *w)
{
    const float lx = CategoryFloatBits(UiReadBatch::Be(list + 24)), lw = CategoryFloatBits(UiReadBatch::Be(list + 32));
    const float x = CategoryFloatBits(UiReadBatch::Be(w + 24)), ww = CategoryFloatBits(UiReadBatch::Be(w + 32));
    return CategoryPlainFloat(lx) && CategoryPlainFloat(lw) && CategoryPlainFloat(x) && CategoryPlainFloat(ww) &&
           ww > 0.0f && x < lx + lw && x + ww > lx;
}
// A header item of the list: laid out in the same alignment space, in the list's column, ending at the list's top
// (half a row of slack: the header bar overlaps the box border) and starting no more than two rows above it.
inline bool CategoryHeaderOfList(const unsigned char *list, const unsigned char *w, float eh)
{
    const float ly = CategoryFloatBits(UiReadBatch::Be(list + 28)), y = CategoryFloatBits(UiReadBatch::Be(w + 28)),
                h = CategoryFloatBits(UiReadBatch::Be(w + 36));
    return CategoryPlainFloat(ly) && CategoryPlainFloat(y) && CategoryPlainFloat(h) && h > 0.0f && list[40] == w[40] &&
           list[41] == w[41] && CategoryColumnOverlap(list, w) && y + h <= ly + eh * 0.5f && y >= ly - 2.0f * eh;
}
// An expression that takes the list's name (window name, item +0) as a string operand, as the selection highlight
// and icon do to read the list's cursor and scroll position. Strings are compared by pointer: the menu's operands and
// window names come from the same zone string data.
inline bool CategoryNamesList(const unsigned char *entries, unsigned count, std::uint32_t listName)
{
    if (!entries || !listName || count > CategoryMaxTokens)
        return false;
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char *e = entries + 12u * i;
        if (UiReadBatch::Be(e) == 1u && UiReadBatch::Be(e + 4) == 2u && UiReadBatch::Be(e + 8) == listName)
            return true;
    }
    return false;
}
// Why an expression was refused (0 = accepted), for the log.
enum CategoryOperandResult
{
    CategoryOperandOk = 0u,
    CategoryOperandShape,     // a token type or nesting that is not a well-formed expression
    CategoryOperandOperator,  // a top-level operator other than add or subtract
    CategoryOperandCount,     // no top-level number
    CategoryOperandNeighbour, // the number is not between add/subtract operators (or an end)
    CategoryOperandValue      // the number cannot be moved by one row (not plain, or an int and a fractional row)
};
// Expression entries are 12 bytes: type +0 (0 operator, 1 operand), then the operator, or the operand's data type
// (0 int, 1 float, 2 string, 3 function), at +4, and the operand's value at +8. Operators: 0x10 '(', 1 ')', 5 add,
// 6 subtract, and 0x17 and above a function call that is closed by ')'. Only an expression whose top level is a sum
// is accepted: its top-level operators are all add or subtract, with at least one top-level number. The last such
// number moves the result by exactly what is added to it, so it is made one row smaller (one row larger when a
// subtract comes right before it) to move the item one row up.
inline unsigned CategoryTopLevelConstant(const unsigned char *entries, unsigned count, std::uint32_t elementBits,
                                         unsigned &token, std::uint32_t &original, std::uint32_t &patched)
{
    token = count;
    if (!entries || !count || count > CategoryMaxTokens || !CategoryRowHeight(elementBits))
        return CategoryOperandShape;
    // First pass: nesting only. The game closes brackets still open at the end of an expression (stock map-list
    // highlights have one), so plain '(' tokens that open the expression and are never closed wrap all of it; the
    // expression proper starts after them. Any other unclosed opener is refused.
    unsigned depth = 0u, stack[CategoryMaxTokens] = {};
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char *e = entries + 12u * i;
        const std::uint32_t type = UiReadBatch::Be(e), what = UiReadBatch::Be(e + 4);
        if (type == 0u && (what == 0x10u || what >= 0x17u))
            stack[depth++] = i;
        else if (type == 0u && what == 1u)
        {
            if (!depth)
                return CategoryOperandShape;
            --depth;
        }
        else if (type == 1u ? what > 3u : type != 0u)
            return CategoryOperandShape;
    }
    const unsigned base = depth;
    for (unsigned k = 0; k < base; ++k)
        if (stack[k] != k || UiReadBatch::Be(entries + 12u * k + 4u) != 0x10u)
            return CategoryOperandShape;
    // Second pass: the top level (depth == base) must be a sum; its last number is the one moved. In a sum every
    // top-level number moves the result by exactly what is added to it, so any one of them can carry the row.
    unsigned numbers = 0u;
    depth = base;
    for (unsigned i = base; i < count; ++i)
    {
        const unsigned char *e = entries + 12u * i;
        const std::uint32_t type = UiReadBatch::Be(e), what = UiReadBatch::Be(e + 4);
        if (type == 0u)
        {
            if (what == 0x10u || what >= 0x17u)
                ++depth;
            else if (what == 1u)
                --depth;
            else if (depth == base && what != 5u && what != 6u)
                return CategoryOperandOperator;
        }
        else if (depth == base && what <= 1u)
        {
            ++numbers;
            token = i;
        }
    }
    if (!numbers)
        return CategoryOperandCount;
    // Right before and right after the number: an add or subtract operator, or the end of the expression.
    const unsigned char *e = entries + 12u * token;
    const bool first = token == base, last = token + 1u == count;
    const std::uint32_t before = first ? 0u : UiReadBatch::Be(e - 8), after = last ? 0u : UiReadBatch::Be(e + 16);
    if ((!first && (UiReadBatch::Be(e - 12) != 0u || (before != 5u && before != 6u))) ||
        (!last && (UiReadBatch::Be(e + 12) != 0u || (after != 5u && after != 6u))))
        return CategoryOperandNeighbour;
    const bool subtract = !first && before == 6u;
    const float eh = CategoryFloatBits(elementBits);
    original = UiReadBatch::Be(e + 8);
    if (UiReadBatch::Be(e + 4) == 1u)
    {
        const float v = CategoryFloatBits(original), moved = subtract ? v + eh : v - eh;
        if (!CategoryPlainFloat(v) || !CategoryPlainFloat(moved) || moved == v)
            return CategoryOperandValue;
        patched = CategoryBitsFloat(moved);
        return CategoryOperandOk;
    }
    const int v = static_cast<int>(original), row = static_cast<int>(eh);
    if (static_cast<float>(row) != eh || v < -8192 || v > 8192)
        return CategoryOperandValue;
    patched = static_cast<std::uint32_t>(subtract ? v + row : v - row);
    return CategoryOperandOk;
}
// The address of an owned copy (module memory) as the title sees it.
inline std::uint32_t CategoryAddress(const void *p)
{
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p));
}
// The captured writes of a route still describe its layout move: a plausible count, distinct addresses, row moves
// for the coordinates and swaps to this route's own copies (which still carry the moved constant and point at
// their own entries) for the expressions. s must be the route record the copies live in.
inline bool CategoryLayoutValid(const CategoryStockRoute &s)
{
    if (s.writeCount > CategoryMaxWrites || s.highlightCount > CategoryMaxHighlights ||
        s.copyCount > s.highlightCount || (s.writeCount && !CategoryRowHeight(s.elementHeight)))
        return false;
    for (unsigned c = 0; c < s.copyCount; ++c)
    {
        const CategoryExpressionCopy &x = s.copies[c];
        const unsigned char *st = reinterpret_cast<const unsigned char *>(x.statementCopy);
        const unsigned char *en = reinterpret_cast<const unsigned char *>(x.entriesCopy);
        if (!x.numEntries || x.numEntries > CategoryMaxTokens || x.token >= x.numEntries || x.original == x.patched ||
            UiReadBatch::Be(st) != x.numEntries || UiReadBatch::Be(st + 4) != CategoryAddress(x.entriesCopy) ||
            UiReadBatch::Be(st + 8) != x.supportingData || UiReadBatch::Be(en + 12u * x.token + 8u) != x.patched)
            return false;
    }
    for (unsigned j = 0; j < s.writeCount; ++j)
    {
        const CategoryLayoutWrite &w = s.writes[j];
        std::uint32_t moved = 0;
        if (!CategoryDataPointer(w.address, 4u) || w.original == w.patched)
            return false;
        if (w.kind == CategoryWriteExpression)
        {
            bool own = false;
            for (unsigned c = 0; c < s.copyCount; ++c)
                own = own ||
                      (w.patched == CategoryAddress(s.copies[c].statementCopy) && w.original == s.copies[c].statement);
            if (!own)
                return false;
        }
        else if (w.kind > CategoryWriteExpression || !CategoryRowUp(w.original, s.elementHeight, moved) ||
                 moved != w.patched)
            return false;
        for (unsigned l = 0; l < j; ++l)
            if (s.writes[l].address == w.address)
                return false;
    }
    return true;
}
struct CategoryStock
{
    CategoryStockRoute routes[2];
};
struct CategoryPublishOps
{
    UiReadOps ui;
    PatchAuthority profile;
    bool (*write)(void *, std::uint32_t, const unsigned char *, std::size_t);
    void (*fence)(void *);
    // Full source-qualified page/provider + actual owned writable/expected arena
    // authority. Published=true permits ONLY independently qualified UI mutations.
    UiReadState (*pageReady)(void *, const CategoryPageView &, bool published);
    // Actual source-cloned Item468/type6/special1/ListBox476, current native
    // mutable fields, callback pointer and original complete closure authority.
    // This callback must not pump DB, mutate UI or invoke original scripts.
    UiReadState (*stockReady)(void *, unsigned, const UiDualSnapshot &, const CategoryStockRoute &,
                              std::uint32_t currentCallback);
};
class NativeCategoryPublisher
{
    const CategoryPublishOps &o_;
    bool attempted_, installed_, poisoned_;
    UiDualSnapshot before_;
    UiDualOpen open_;
    CategoryStock stock_;
    CategoryPageView page_;
    NativeCategoryPublisher(const NativeCategoryPublisher &);
    NativeCategoryPublisher &operator=(const NativeCategoryPublisher &);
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
            p.pageBytes > p.bytes || p.bytes > 65536u || std::uint64_t(p.base) + p.bytes > 0x100000000ULL ||
            std::uint64_t(p.expectedBase) + p.bytes > 0x100000000ULL || !In(p, p.menu, 188u) || !In(p, p.row, 468u) ||
            !In(p, p.data, 512u) || !In(p, p.table, 196u))
            return false;
        static const char name[] = "iw5_custom_maps";
        const unsigned char *m = At(p, p.menu);
        const std::uint32_t n = Be(m + 4);
        if (Be(m) != p.data || Be(m + 180) != 49u || Be(m + 184) != p.table || Be(At(p, p.data)) != 1u ||
            At(p, p.data)[508] != 180u)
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
    UiReadState State(unsigned stage, bool active)
    {
        UiDualSnapshot now = {};
        UiReadState r = Snapshot(now);
        if (r != UiReady)
            return r;
        if (now.context != before_.context || now.boldFont != before_.boldFont ||
            now.registryCount != before_.registryCount + (stage >= 2u ? 1u : 0u))
            return UiRefused;
        for (unsigned i = 0; i < before_.registryCount; ++i)
            if (now.registry[i] != before_.registry[i])
                return UiRefused;
        if (stage >= 2u && now.registry[before_.registryCount] != page_.menu)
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
        if (stage == 1u &&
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
    explicit NativeCategoryPublisher(const CategoryPublishOps &o)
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
        }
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
        const std::uint32_t addresses[] = {before.context + 0x34u + before.registryCount * 4u, before.context + 0xa34u,
                                           stock.routes[0].listBox + 436u, stock.routes[1].listBox + 436u};
        const std::uint32_t values[] = {page.menu, before.registryCount + 1u, page.wrapperSet[0], page.wrapperSet[1]};
        for (unsigned i = 0; i < 4u; ++i)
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
        if ((r = State(4, false)) != UiReady)
            return Fail(r);
        installed_ = true;
        return UiReady;
    }
    UiReadState Matches()
    {
        if (!installed_ || poisoned_ || !attempted_)
            return UiRefused;
        return State(4, true);
    }
};
} // namespace iw5_custom_map_menu
