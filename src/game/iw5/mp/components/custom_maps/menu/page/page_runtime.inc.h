// Included INSIDE the selected profile private namespace after global page/arena headers.
// Source-only integration; no publication occurs without every mandatory callback.
struct RuntimeProvider
{
    unsigned index, sourceId, type, reference, rolesLo, rolesHi;
    const char *serializedName;
};
enum NodeKind
{
    NodeStatement = 1,
    NodeItem = 2,
    NodeDvar = 3,
    NodeMenuData = 4,
    NodeMenu = 5,
    NodeList = 6,
    NodeOther = 7,
    NodeString = 8
};
struct RuntimeNode
{
    unsigned offset, bytes, sourceId, kind;
};
struct RuntimeConstant
{
    unsigned statement, string;
};
struct PageView
{
    unsigned char *arena;
    const unsigned char *expected;
    std::uint32_t base, expectedBase;
    std::size_t bytes, pageBytes;
    std::uint32_t menu, row, data, table, list;
    unsigned slot, sourceRoute;
    std::uint32_t sourceMenu;
    const void *sourceProfile;
    std::uint32_t wrapperSet[2], wrapperTable[2], wrapperHandler[2], wrapperScript[2];
};
struct ValueField
{
    ::iw5_native_page::ArenaPageRange range;
    unsigned sourceNode, nodeKind, nodeOffset, relativeOffset, statementSource, statementOffset, constantStringOffset,
        dvarNameOffset, slot;
    PageView view;
};
struct RuntimeOps
{
    void *user;
    bool (*currentOwnerAndNativeWrites)(void *);
    bool (*ownsFreshDestination)(void *, std::uint32_t, const unsigned char *, const unsigned char *, unsigned);
    bool (*provider)(void *, const RuntimeProvider &, std::uint32_t *);
    bool (*value)(void *, const ValueField &, const unsigned char *, const unsigned char *);
    bool (*fontsReady)(void *, unsigned);
    unsigned catalogCount, sourceRoute;
    std::uint32_t sourceMenu;
    const void *sourceProfile;
};
#include "page_runtime_tables.inc.h"
enum
{
    PageRuntimeBytes = 317824,
    GraphBytes = 318240,
    OpenSet = 318120,
    FontMask = 0x209u
};

// Page slots in the arena (actual + shadow copy each, GraphBytes every one): see UiLifetimeSlots.
enum
{
    BridgeSlots = 1u
};
class BridgePage
{
    BridgePage(const BridgePage &);
    BridgePage &operator=(const BridgePage &);

  public:
    enum SlotPhase
    {
        SlotFresh = 0,
        SlotReserved,
        SlotPrepared,
        SlotIssued,
        SlotPublished,
        SlotSealed
    };

  private:
    struct RuntimeSlot
    {
        __declspec(align(16)) unsigned char actual[GraphBytes];
        __declspec(align(16)) unsigned char shadow[GraphBytes];
        RuntimeOps ops;
        unsigned phase;
        std::uint32_t base, expectedBase, shadowHash, providers[16];
        unsigned char pad[16u - ((sizeof(RuntimeOps) + 20u * sizeof(std::uint32_t)) % 16u)];
        RuntimeSlot() : phase(SlotFresh), base(0), expectedBase(0), shadowHash(0)
        {
            std::memset(&ops, 0, sizeof(ops));
            std::memset(providers, 0, sizeof(providers));
            std::memset(pad, 0, sizeof(pad));
        }
    } slots_[BridgeSlots];
    struct RuntimeCall
    {
        BridgePage *self;
        unsigned slot;
    };
    static std::uint32_t Address(const void *p)
    {
        const std::uint64_t n = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(p));
        return n && n <= 0xffffffffULL ? static_cast<std::uint32_t>(n) : 0u;
    }
    static std::uint32_t Hash(const unsigned char *p, unsigned n)
    {
        std::uint32_t h = 2166136261u;
        for (unsigned i = 0; i < n; ++i)
        {
            h ^= p[i];
            h *= 16777619u;
        }
        return h;
    }
    static bool SameOps(const RuntimeOps &a, const RuntimeOps &b)
    {
        return a.user == b.user && a.currentOwnerAndNativeWrites == b.currentOwnerAndNativeWrites &&
               a.ownsFreshDestination == b.ownsFreshDestination && a.provider == b.provider && a.value == b.value &&
               a.fontsReady == b.fontsReady && a.catalogCount == b.catalogCount && a.sourceRoute == b.sourceRoute &&
               a.sourceMenu == b.sourceMenu && a.sourceProfile == b.sourceProfile;
    }
    static bool Shape(const RuntimeOps &o)
    {
        return o.currentOwnerAndNativeWrites && o.ownsFreshDestination && o.provider && o.value && o.fontsReady &&
               o.catalogCount && o.catalogCount <= 1024u && o.sourceRoute < 2u && o.sourceMenu && o.sourceProfile;
    }
    bool Current(unsigned i) const
    {
        return i < BridgeSlots && slots_[i].ops.currentOwnerAndNativeWrites &&
               slots_[i].ops.currentOwnerAndNativeWrites(slots_[i].ops.user);
    }
    static bool CurrentCall(void *p)
    {
        RuntimeCall &c = *static_cast<RuntimeCall *>(p);
        return c.self->Current(c.slot);
    }
    static bool OwnCall(void *p, std::uint32_t base, const unsigned char *a, const unsigned char *e, unsigned n)
    {
        RuntimeCall &c = *static_cast<RuntimeCall *>(p);
        RuntimeSlot &s = c.self->slots_[c.slot];
        return n == PageRuntimeBytes && s.phase == SlotReserved && base == s.base && a == s.actual && e == s.shadow &&
               s.ops.ownsFreshDestination(s.ops.user, s.base, s.actual, s.shadow, GraphBytes);
    }
    static bool ProviderCall(void *p, unsigned index, std::uint32_t *word)
    {
        RuntimeCall &c = *static_cast<RuntimeCall *>(p);
        if (index >= 16u || !word)
            return false;
        RuntimeSlot &s = c.self->slots_[c.slot];
        if (!s.ops.provider(s.ops.user, Providers[index], word) || !*word || (*word & 3u))
            return false;
        s.providers[index] = *word;
        return true;
    }
    const RuntimeNode *Node(unsigned offset) const
    {
        unsigned lo = 0, hi = sizeof(Nodes) / sizeof(Nodes[0]);
        while (lo < hi)
        {
            const unsigned m = lo + (hi - lo) / 2u;
            if (Nodes[m].offset <= offset)
                lo = m + 1u;
            else
                hi = m;
        }
        if (!lo)
            return 0;
        const RuntimeNode &n = Nodes[lo - 1u];
        return offset - n.offset < n.bytes ? &n : 0;
    }
    unsigned Constant(unsigned statement) const
    {
        unsigned lo = 0, hi = sizeof(RuntimeConstants) / sizeof(RuntimeConstants[0]);
        while (lo < hi)
        {
            const unsigned m = lo + (hi - lo) / 2u;
            if (RuntimeConstants[m].statement < statement)
                lo = m + 1u;
            else
                hi = m;
        }
        return lo < sizeof(RuntimeConstants) / sizeof(RuntimeConstants[0]) &&
                       RuntimeConstants[lo].statement == statement
                   ? RuntimeConstants[lo].string
                   : 0xffffffffu;
    }
    bool Field(unsigned i, const ::iw5_native_page::ArenaPageRange &r, ValueField &f) const
    {
        const RuntimeNode *n = Node(r.offset);
        if (!n || r.bytes > n->bytes - (r.offset - n->offset))
            return false;
        const RuntimeSlot &s = slots_[i];
        std::memset(&f, 0, sizeof(f));
        f.range = r;
        f.sourceNode = n->sourceId;
        f.nodeKind = n->kind;
        f.nodeOffset = n->offset;
        f.relativeOffset = r.offset - n->offset;
        f.statementOffset = f.statementSource = f.constantStringOffset = f.dvarNameOffset = 0xffffffffu;
        f.slot = i;
        Fill(i, f.view);
        unsigned statement = 0xffffffffu;
        if (n->kind == NodeStatement)
            statement = n->offset;
        else if (n->kind == NodeItem &&
                 (r.kind == ::iw5_native_page::TextResult || r.kind == ::iw5_native_page::MaterialResult))
        {
            const unsigned field = r.kind == ::iw5_native_page::TextResult ? 416u : 420u;
            const std::uint32_t ptr = ::iw5_native_page::PageReadBe32(s.shadow + n->offset + field);
            if (ptr < s.base || ptr - s.base >= PageRuntimeBytes)
                return false;
            statement = ptr - s.base;
        }
        if (statement != 0xffffffffu)
        {
            const RuntimeNode *st = Node(statement);
            if (!st || st->kind != NodeStatement || st->offset != statement)
                return false;
            f.statementOffset = statement;
            f.statementSource = st->sourceId;
            f.constantStringOffset = Constant(statement);
        }
        if (n->kind == NodeDvar)
        {
            const std::uint32_t name = ::iw5_native_page::PageReadBe32(s.shadow + n->offset + 4u);
            if (name < s.base || name - s.base >= PageRuntimeBytes)
                return false;
            f.dvarNameOffset = name - s.base;
        }
        return true;
    }
    static bool ValueCall(void *p, const ::iw5_native_page::ArenaPageRange &r, const unsigned char *a,
                          const unsigned char *e)
    {
        RuntimeCall &c = *static_cast<RuntimeCall *>(p);
        ValueField f;
        if (!c.self->Field(c.slot, r, f))
            return false;
        // The qualified native evaluator reads flags; it does not own a flags write.
        if (f.nodeKind == NodeStatement && f.relativeOffset == 12u && (r.bytes != 8u || std::memcmp(a, e, 4u)))
            return false;
        return c.self->slots_[c.slot].ops.value(c.self->slots_[c.slot].ops.user, f, a, e);
    }
    ::iw5_native_page::ArenaPageOps Pure(unsigned i, RuntimeCall &c)
    {
        c.self = this;
        c.slot = i;
        ::iw5_native_page::ArenaPageOps o = {};
        o.user = &c;
        o.currentOwnerAndNativeWrites = CurrentCall;
        o.ownsFreshDestination = OwnCall;
        o.provider = ProviderCall;
        o.value = ValueCall;
        o.catalogCount = slots_[i].ops.catalogCount;
        return o;
    }
    bool ProvidersCurrent(unsigned i) const
    {
        const RuntimeSlot &s = slots_[i];
        for (unsigned j = 0; j < 16u; ++j)
        {
            std::uint32_t now = 0;
            if (!s.ops.provider(s.ops.user, Providers[j], &now) || now != s.providers[j])
                return false;
        }
        return true;
    }
    void Fill(unsigned i, PageView &v) const
    {
        const RuntimeSlot &s = slots_[i];
        std::memset(&v, 0, sizeof(v));
        v.arena = const_cast<unsigned char *>(s.actual);
        v.expected = s.shadow;
        v.base = s.base;
        v.expectedBase = s.expectedBase;
        v.bytes = GraphBytes;
        v.pageBytes = PageRuntimeBytes;
        v.menu = s.base + ::iw5_native_page::MenuOffset;
        v.data = s.base + ::iw5_native_page::PageDataOffset;
        v.row = s.base + ::iw5_native_page::RowOffset;
        v.list = s.base + ::iw5_native_page::PageListOffset;
        v.table = s.base + 277104;
        v.slot = i;
        v.sourceRoute = s.ops.sourceRoute;
        v.sourceMenu = s.ops.sourceMenu;
        v.sourceProfile = s.ops.sourceProfile;
        v.wrapperSet[0] = s.base + 318176u;
        v.wrapperTable[0] = s.base + 318172u;
        v.wrapperHandler[0] = s.base + 318164u;
        v.wrapperScript[0] = s.base + 318128u;
        v.wrapperSet[1] = s.base + 318232u;
        v.wrapperTable[1] = s.base + 318228u;
        v.wrapperHandler[1] = s.base + 318220u;
        v.wrapperScript[1] = s.base + 318184u;
    }
    bool SameView(unsigned i, const PageView &v) const
    {
        PageView expected;
        Fill(i, expected);
        return expected.arena == v.arena && expected.expected == v.expected && expected.base == v.base &&
               expected.expectedBase == v.expectedBase && expected.bytes == v.bytes &&
               expected.pageBytes == v.pageBytes && expected.menu == v.menu && expected.data == v.data &&
               expected.row == v.row && expected.table == v.table && expected.list == v.list &&
               expected.slot == v.slot && expected.sourceRoute == v.sourceRoute &&
               expected.sourceMenu == v.sourceMenu && expected.sourceProfile == v.sourceProfile &&
               !std::memcmp(expected.wrapperSet, v.wrapperSet, sizeof(v.wrapperSet)) &&
               !std::memcmp(expected.wrapperTable, v.wrapperTable, sizeof(v.wrapperTable)) &&
               !std::memcmp(expected.wrapperHandler, v.wrapperHandler, sizeof(v.wrapperHandler)) &&
               !std::memcmp(expected.wrapperScript, v.wrapperScript, sizeof(v.wrapperScript));
    }

  public:
    BridgePage()
    {
    }
    unsigned Phase(unsigned i) const
    {
        return i < BridgeSlots ? slots_[i].phase : SlotSealed;
    }
    // A published (or sealed) slot back to Fresh, for a new publication after the engine rebuilt the menus and
    // no old reference is left. Prepare rebinds both copies from the blob.
    bool Recycle(unsigned i)
    {
        if (i >= BridgeSlots)
            return false;
        RuntimeSlot &s = slots_[i];
        if (s.phase != SlotPublished && s.phase != SlotSealed)
            return false;
        s.phase = SlotFresh;
        s.base = s.expectedBase = s.shadowHash = 0;
        std::memset(&s.ops, 0, sizeof(s.ops));
        std::memset(s.providers, 0, sizeof(s.providers));
        return true;
    }
    void Seal(unsigned i)
    {
        if (i < BridgeSlots)
            slots_[i].phase = SlotSealed;
    }
    bool Prepare(unsigned i, const RuntimeOps &o)
    {
        if (i >= BridgeSlots || !Shape(o))
            return false;
        RuntimeSlot &s = slots_[i];
        if (s.phase >= SlotIssued)
            return false;
        if (s.phase == SlotFresh)
        {
            s.ops = o;
            s.phase = SlotReserved;
            s.base = Address(s.actual);
            s.expectedBase = Address(s.shadow);
        }
        else if (!SameOps(s.ops, o))
        {
            s.phase = SlotSealed;
            return false;
        }
        else
            s.phase = SlotReserved;
        if (!s.base || !s.expectedBase || std::uint64_t(s.base) + GraphBytes > 0x100000000ULL ||
            std::uint64_t(s.expectedBase) + GraphBytes > 0x100000000ULL || !Current(i) ||
            !o.fontsReady(o.user, FontMask))
            return false;
        RuntimeCall c;
        ::iw5_native_page::ArenaPageOps p = Pure(i, c);
        if (!::iw5_native_page::BindPage(s.actual, s.shadow, ::iw5_native_page::Blob, PageRuntimeBytes, s.base,
                                         ::iw5_native_page::PageArenaRelocations,
                                         sizeof(::iw5_native_page::PageArenaRelocations) /
                                             sizeof(::iw5_native_page::PageArenaRelocations[0]),
                                         p))
            return false;
        std::memcpy(s.shadow + PageRuntimeBytes, Tail, sizeof(Tail));
        for (unsigned j = 0; j < sizeof(TailRelocations) / sizeof(TailRelocations[0]); ++j)
        {
            const ::iw5_native_page::PageArenaRelocation &r = TailRelocations[j];
            if (r.external || r.patch < PageRuntimeBytes || r.patch + 4u > GraphBytes || r.target >= GraphBytes ||
                ::iw5_native_page::PageReadBe32(s.shadow + r.patch))
                return false;
            ::iw5_native_page::PageWriteBe32(s.shadow + r.patch, s.base + r.target);
        }
        // The page's items of the menu colour rules (menu_colours.h: clouds, ticker strip, selection bar,
        // dividers; background from the rule's provider, still the stock forecolor) get the same colours as the stock
        // menus (PickerTintClouds, default entry), in the expected copy before the published copy and its hash are
        // taken, so the page check expects the coloured page and the run-time pass finds nothing to write in it.
        // Without the menu theme (codxe.json "menu_theme") the page keeps its stock colours, as the stock menus do.
        if (::iw5_custom_map_menu::MenuThemeOn())
        {
            using ::iw5_custom_map_menu::MenuColourRules;
            using ::iw5_custom_map_menu::MenuColourTable;
            const ::iw5_custom_map_menu::MenuColours &colours =
                MenuColourTable[sizeof(MenuColourTable) / sizeof(MenuColourTable[0]) - 1u];
            const unsigned relocations =
                sizeof(::iw5_native_page::PageArenaRelocations) / sizeof(::iw5_native_page::PageArenaRelocations[0]);
            for (unsigned j = 0; j < relocations; ++j)
            {
                const ::iw5_native_page::PageArenaRelocation &r = ::iw5_native_page::PageArenaRelocations[j];
                if (!r.external || r.target >= sizeof(Providers) / sizeof(Providers[0]) || r.patch < 0xACu)
                    continue;
                const char *provider = Providers[r.target].serializedName;
                const ::iw5_custom_map_menu::MenuColourRule *rule = 0;
                for (unsigned k = 0; k < ::iw5_custom_map_menu::MenuColourRuleCount && !rule; ++k)
                    if (provider[0] == ',' && !std::strcmp(provider + 1, MenuColourRules[k].material))
                        rule = &MenuColourRules[k];
                const unsigned item = r.patch - 0xACu;
                if (!rule || item + 0x6Cu > PageRuntimeBytes)
                    continue;
                if (!std::memcmp(s.shadow + item + 0x5Cu, rule->stock, 16u))
                    std::memcpy(s.shadow + item + 0x5Cu, ::iw5_custom_map_menu::MenuColourOf(colours, rule->field),
                                16u);
            }
        }
        ::iw5_native_page::PageWriteBe32(s.shadow + ::iw5_native_page::PageDataOffset + 24u, s.base + OpenSet);
        std::memcpy(s.actual, s.shadow, GraphBytes);
        s.shadowHash = Hash(s.shadow, GraphBytes);
        if (!ProvidersCurrent(i) || !o.fontsReady(o.user, FontMask) || !Current(i))
            return false;
        s.phase = SlotPrepared;
        return true;
    }
    bool Acquire(unsigned i, PageView &v)
    {
        if (i >= BridgeSlots || slots_[i].phase != SlotPrepared)
            return false;
        Fill(i, v);
        if (!Ready(i, slots_[i].ops, v, false))
            return false;
        slots_[i].phase = SlotIssued;
        return true;
    }
    bool Complete(unsigned i, bool accepted)
    {
        if (i >= BridgeSlots || slots_[i].phase != SlotIssued)
            return false;
        slots_[i].phase = accepted ? SlotPublished : SlotSealed;
        return accepted;
    }
    bool Ready(unsigned i, const RuntimeOps &o, const PageView &v, bool published)
    {
        if (i >= BridgeSlots || !Shape(o) || !SameOps(slots_[i].ops, o) || !SameView(i, v))
            return false;
        RuntimeSlot &s = slots_[i];
        if (published ? s.phase != SlotPublished : (s.phase != SlotPrepared && s.phase != SlotIssued))
            return false;
        if (!Current(i) || !o.fontsReady(o.user, FontMask) || !ProvidersCurrent(i) ||
            Hash(s.shadow, GraphBytes) != s.shadowHash)
            return false;
        RuntimeCall c;
        ::iw5_native_page::ArenaPageOps p = Pure(i, c);
        if (!::iw5_native_page::VerifyPage(s.actual, s.shadow, GraphBytes, PageRanges,
                                           sizeof(PageRanges) / sizeof(PageRanges[0]), p))
            return false;
        return Hash(s.shadow, GraphBytes) == s.shadowHash && Current(i);
    }
    // Diagnostic twin of Ready's page check (code as DiagnosePage; 6 not published).
    __declspec(noinline) unsigned Diagnose(unsigned i, unsigned &where, std::uint32_t &actualWord,
                                           std::uint32_t &shadowWord)
    {
        where = 0u;
        actualWord = shadowWord = 0u;
        if (i >= BridgeSlots)
            return 6u;
        RuntimeSlot &s = slots_[i];
        if (s.phase != SlotPublished)
            return 6u;
        RuntimeCall c;
        ::iw5_native_page::ArenaPageOps p = Pure(i, c);
        const unsigned code = ::iw5_native_page::DiagnosePage(s.actual, s.shadow, GraphBytes, PageRanges,
                                                              sizeof(PageRanges) / sizeof(PageRanges[0]), p, where);
        if (code && where < GraphBytes)
        {
            const unsigned w = where & ~3u;
            if (w + 4u <= GraphBytes)
            {
                actualWord = ::iw5_native_page::PageReadBe32(s.actual + w);
                shadowWord = ::iw5_native_page::PageReadBe32(s.shadow + w);
            }
        }
        return code;
    }
    // A published page the game closed (B back-out) keeps the runtime fields the game wrote while it was open;
    // the next open is then refused by Ready. Put the page back to its published bytes (Ready still checks the
    // shadow hash afterwards). Only for a published slot; the caller proves the page is off the menu stack.
    bool RestoreClosed(unsigned i, unsigned &changed, unsigned &first, unsigned &last)
    {
        changed = first = last = 0u;
        if (i >= BridgeSlots)
            return false;
        RuntimeSlot &s = slots_[i];
        if (s.phase != SlotPublished || !Current(i))
            return false;
        ::iw5_native_page::RestorePageBytes(s.actual, s.shadow, GraphBytes, changed, first, last);
        return true;
    }
    // Bounded private CPU memcpy only. This is not owner/readiness authority and
    // deliberately permits forensic reads after Seal; callers must qualify use.
    bool OwnedCopy(unsigned i, std::uint32_t address, unsigned bytes, unsigned char *out) const
    {
        if (i >= BridgeSlots || !out || !address || !bytes || bytes > GraphBytes || slots_[i].phase == SlotFresh ||
            !slots_[i].base || !slots_[i].expectedBase)
            return false;
        const RuntimeSlot &s = slots_[i];
        if (address >= s.base && std::uint64_t(address) - s.base + bytes <= GraphBytes)
        {
            std::memcpy(out, s.actual + (address - s.base), bytes);
            return true;
        }
        if (address >= s.expectedBase && std::uint64_t(address) - s.expectedBase + bytes <= GraphBytes)
        {
            std::memcpy(out, s.shadow + (address - s.expectedBase), bytes);
            return true;
        }
        return false;
    }
};
