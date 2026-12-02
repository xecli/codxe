#include "pch.h"
#include "common/log.h"
#include "asset_pools.h"
#include "devtools.h"
#include "weapon_packs.h"

#include <cstdarg>

// Asset pools of TU24 (read from the TU24 image, tu24_title1217):
//
// - Pool table 0x825A3D40 (one pointer per type), sizes 0x825A3A80, alloc handlers 0x825A3BE0, free handlers
//   0x825A3C90, init handlers 0x825A3B30. DB_InitPoolHeaders (0x821EE360, from the database start 0x821F3C58) calls
//   each init handler with the pool and its size; it chains the entries (at pool + 4, material at pool + 8) into a free
//   list headed by the pool's first word. Nothing calls it again in a launch.
// - Alloc (0x821EE250) takes the head through the type's alloc handler; null ends the game with "Exceeded limit of %d
//   '%s' assets." (the size table is read only for that message). Free pushes the entry back.
// - The size table is otherwise read only to tell single-asset types (size 1) from pools (0x821EF038, 0x821EF110,
//   0x821EF3F0, 0x821EFCD8). No other code walks a pool by its size; the entry hash walks (0x821F0170, 0x821F0528) go
//   through the asset entries and free through the handlers.
//
// So a pool whose entries no code reaches by index can grow by putting more entries on its free list; the size table
// stays as it is (the init handler would otherwise chain past the static array if it ever ran again). For these
// types the alloc handler is the plain pop and the free handler the plain push, checked word for word below, and no
// instruction refers to the pool's array except the pool table.
//
// Pools that keep their size, because the game reaches their entries by index into the static array:
// - material (0x82B4F6C8): DB_GetMaterialIndex 0x821F07F8 ((material - array) / 0x58, 29 callers in the renderer and
//   the database) and DB_GetMaterialAtIndex 0x821F0818; the sorted-material tables are 16-bit indices in fixed arrays
//   (0x83CFDA00..0x83CFFF84) and several routines use the constant 4704 (0x821F5038, 0x821F67B8, 0x823F3BE0,
//   0x823F4B40, 0x82408460, 0x82413C58, 0x82414E98, 0x8242C5F8: bit sets of 4704 bits, sort bounds). An entry outside
//   the array has an index past those tables.
// - image (0x82ADA2C0: index 0x821F0888, entry by index 0x821F08A8, array start after 0x821F0818), xmodel
//   (0x82986398: index 0x821F08C0, array start) and pixelshader (0x82A23A20: index (entry - array) >> 4, array
//   start), all in the code after 0x821F0818; image and xmodel also have their own free handlers (0x821F1D18,
//   0x821F19B0).
// Raising those needs every index user and every fixed table moved; that is not done here.

namespace iw5
{
namespace mp
{
namespace
{
struct MemoryCounters
{
    DWORD length, totalPhysicalPages, kernelPages, titleAvailablePages, titleTotalVirtualBytes,
        titleReservedVirtualBytes, titlePhysicalPages, titlePoolPages, titleStackPages, titleImagePages, titleHeapPages,
        titleVirtualPages, titlePageTablePages, titleCachePages;
    DWORD systemAvailablePages, systemTotalVirtualBytes, systemReservedVirtualBytes, systemPhysicalPages,
        systemPoolPages, systemStackPages, systemImagePages, systemHeapPages, systemVirtualPages, systemPageTablePages,
        systemCachePages, highestPhysicalPage;
};
extern "C" NTSYSAPI NTSTATUS NTAPI MmQueryStatistics(MemoryCounters *);
extern "C" NTSYSAPI DWORD NTAPI KeGetCurrentProcessType(VOID);

const std::uint32_t POOL_TABLE = 0x825A3D40u, SIZE_TABLE = 0x825A3A80u, ALLOC_TABLE = 0x825A3BE0u,
                    FREE_TABLE = 0x825A3C90u;
// The plain handlers: alloc "mr r11,r3; lwz r3,0(r3); cmplwi r3,0; beq +16; lwz r10,0(r3); stw r10,0(r11); blr",
// free "lwz r11,0(r3); stw r4,0(r3); stw r11,0(r4); blr".
const std::uint32_t PLAIN_ALLOC[7] = {0x7C6B1B78u, 0x80630000u, 0x2B030000u, 0x419A0010u,
                                      0x81430000u, 0x914B0000u, 0x4E800020u};
const std::uint32_t PLAIN_FREE[4] = {0x81630000u, 0x90830000u, 0x91640000u, 0x4E800020u};

struct PoolSpec
{
    unsigned type;
    const char *name;
    std::uint32_t pool;  // the pool: free-list head, then the entries
    unsigned header;     // bytes from the pool to its first entry
    unsigned entry;      // bytes of one entry
    unsigned stock;      // entries in the static array (the size table's value)
    std::uint32_t alloc; // alloc handler
    std::uint32_t free;  // free handler
    bool grows;          // reached only through the free list (see above)
};
// The order of the growing pools is the order they are given memory in when the title's memory is short.
const PoolSpec POOLS[] = {
    {5u, "material", 0x82B4F6C8u, 8u, 0x58u, 4704u, 0x821F2EE0u, 0x821F1A88u, false},
    {8u, "image", 0x82ADA2C0u, 4u, 0x70u, 4288u, 0x821F1170u, 0x821F1D18u, false},
    {4u, "xmodel", 0x82986398u, 4u, 0x124u, 2208u, 0x821F10F8u, 0x821F19B0u, false},
    {37u, "scriptfile", 0x82CCA978u, 4u, 0x18u, 768u, 0x821F1418u, 0x821F1668u, true},
    {36u, "rawfile", 0x82CCF180u, 4u, 0x10u, 1024u, 0x821F13F0u, 0x821F1658u, true},
    {38u, "stringtable", 0x82C22510u, 4u, 0x10u, 400u, 0x821F1440u, 0x821F1678u, true},
    {25u, "localize", 0x82C979F0u, 4u, 0x8u, 8200u, 0x821F12D8u, 0x821F15E8u, true},
    {29u, "fx", 0x82BC68C0u, 4u, 0x34u, 1024u, 0x821F1378u, 0x821F1628u, true},
    {7u, "techset", 0x82CAC570u, 4u, 0xA0u, 768u, 0x821F1148u, 0x821F1558u, true},
};
const unsigned POOL_COUNT = sizeof(POOLS) / sizeof(POOLS[0]);

// The title's memory left after the block: the game takes nearly all of it at start and leaves a few hundred pages
// for the system libraries it calls later (Live, voice, the guide).
const DWORD RESERVE_PAGES = 96u;

struct Extra
{
    std::uint32_t first; // first extra entry (0: none)
    unsigned count;
};
Extra g_extra[POOL_COUNT];
bool g_extendDone = false;

std::uint32_t Word(std::uint32_t address)
{
    return *reinterpret_cast<const volatile std::uint32_t *>(address);
}

const PoolSpec *Find(unsigned type, unsigned &index)
{
    for (unsigned i = 0; i < POOL_COUNT; ++i)
        if (POOLS[i].type == type)
        {
            index = i;
            return &POOLS[i];
        }
    return 0;
}

// The tables and handlers are those this file was written against.
bool Expected(const PoolSpec &p)
{
    if (Word(POOL_TABLE + 4u * p.type) != p.pool || Word(SIZE_TABLE + 4u * p.type) != p.stock ||
        Word(ALLOC_TABLE + 4u * p.type) != p.alloc || Word(FREE_TABLE + 4u * p.type) != p.free)
        return false;
    if (!p.grows)
        return true;
    for (unsigned i = 0; i < 7u; ++i)
        if (Word(p.alloc + 4u * i) != PLAIN_ALLOC[i])
            return false;
    for (unsigned i = 0; i < 4u; ++i)
        if (Word(p.free + 4u * i) != PLAIN_FREE[i])
            return false;
    return true;
}

bool IsEntry(const PoolSpec &p, const Extra &x, std::uint32_t e)
{
    const std::uint32_t base = p.pool + p.header;
    if (e >= base && e < base + p.stock * p.entry && (e - base) % p.entry == 0u)
        return true;
    return x.first && e >= x.first && e < x.first + x.count * p.entry && (e - x.first) % p.entry == 0u;
}

float Scale()
{
    float s = CodxeAssetPoolScale();
    if (!(s >= 1.0f))
        s = 1.0f;
    if (s > 4.0f)
        s = 4.0f;
    return s;
}
} // namespace

bool AssetPoolUsage(unsigned type, unsigned &used, unsigned &limit)
{
    used = limit = 0u;
    unsigned index = 0u;
    const PoolSpec *const p = Find(type, index);
    if (!p || Word(POOL_TABLE + 4u * p->type) != p->pool)
        return false;
    const Extra &x = g_extra[index];
    limit = p->stock + x.count;
    unsigned free = 0u;
    for (std::uint32_t e = Word(p->pool); e; e = Word(e))
    {
        if (!IsEntry(*p, x, e) || ++free > limit)
            return false;
    }
    used = limit - free;
    return true;
}

void AssetPoolsExtend()
{
    if (g_extendDone)
        return;
    g_extendDone = true;
    if (!CodxeSwitchOn(SWITCH_ASSET_POOLS))
    {
        codxe_log::Print("[codxe][IW5][AssetPools] off (cx_asset_pools 0): every pool keeps its stock size\n");
        return;
    }
    const float scale = Scale();
    unsigned want[POOL_COUNT] = {};
    std::uint32_t bytes[POOL_COUNT] = {};
    for (unsigned i = 0; i < POOL_COUNT; ++i)
    {
        const PoolSpec &p = POOLS[i];
        if (!p.grows)
            continue;
        if (!Expected(p))
        {
            codxe_log::Print("[codxe][IW5][AssetPools] %s pool left at its stock size: its tables or handlers are not "
                             "the TU24 ones\n",
                             p.name);
            continue;
        }
        want[i] = static_cast<unsigned>(static_cast<float>(p.stock) * (scale - 1.0f));
        bytes[i] = (want[i] * p.entry + 15u) & ~15u;
    }
    MemoryCounters m = {};
    m.length = sizeof(m);
    const bool counted = MmQueryStatistics(&m) >= 0;
    // The block must come from the title's memory: the calling thread's process pays (2 is the system process).
    if (!counted || KeGetCurrentProcessType() == 2u)
    {
        codxe_log::Print("[codxe][IW5][AssetPools] pools left at their stock sizes: %s\n",
                         counted ? "not on a title thread" : "memory statistics unavailable");
        return;
    }
    // Pools are given memory in the table's order while the title keeps its reserve.
    std::uint32_t total = 0u;
    for (unsigned i = 0; i < POOL_COUNT; ++i)
    {
        if (!want[i])
            continue;
        const std::uint32_t after = total + bytes[i];
        const DWORD pages = (after + 4095u) / 4096u;
        if (m.titleAvailablePages < pages + RESERVE_PAGES)
        {
            codxe_log::Print("[codxe][IW5][AssetPools] %s pool left at %u: the title has %u free pages, %u more would "
                             "leave fewer than %u\n",
                             POOLS[i].name, POOLS[i].stock, static_cast<unsigned>(m.titleAvailablePages),
                             static_cast<unsigned>(pages), static_cast<unsigned>(RESERVE_PAGES));
            want[i] = 0u;
            continue;
        }
        total = after;
    }
    if (!total)
        return;
    unsigned char *const block =
        CodxeMemoryAllows(total, "asset pools")
            ? static_cast<unsigned char *>(XPhysicalAlloc(total, MAXULONG_PTR, 0, PAGE_READWRITE))
            : nullptr;
    MemoryCounters after = {};
    after.length = sizeof(after);
    MmQueryStatistics(&after);
    if (!block)
    {
        codxe_log::Print("[codxe][IW5][AssetPools] pools left at their stock sizes: %u bytes of title memory refused "
                         "(%u free pages)\n",
                         static_cast<unsigned>(total), static_cast<unsigned>(m.titleAvailablePages));
        return;
    }
    std::memset(block, 0, total);
    std::uint32_t offset = 0u;
    for (unsigned i = 0; i < POOL_COUNT; ++i)
    {
        if (!want[i])
            continue;
        const PoolSpec &p = POOLS[i];
        const std::uint32_t first = reinterpret_cast<std::uint32_t>(block + offset);
        offset += bytes[i];
        // Chain the new entries, then hang the stock free list after the last one and make the first the head.
        for (unsigned k = 0; k + 1u < want[i]; ++k)
            *reinterpret_cast<volatile std::uint32_t *>(first + k * p.entry) = first + (k + 1u) * p.entry;
        *reinterpret_cast<volatile std::uint32_t *>(first + (want[i] - 1u) * p.entry) = Word(p.pool);
        __lwsync();
        *reinterpret_cast<volatile std::uint32_t *>(p.pool) = first;
        g_extra[i].first = first;
        g_extra[i].count = want[i];
        codxe_log::Print("[codxe][IW5][AssetPools] %s pool %u -> %u entries (+%u, %u bytes at %08X)\n", p.name, p.stock,
                         p.stock + want[i], want[i], static_cast<unsigned>(bytes[i]), static_cast<unsigned>(first));
    }
    codxe_log::Print("[codxe][IW5][AssetPools] scale %.2f: %u bytes of title memory (free pages %u -> %u); material, "
                     "image, xmodel and pixelshader keep their stock sizes (the game reads them by index)\n",
                     static_cast<double>(scale), static_cast<unsigned>(total),
                     static_cast<unsigned>(m.titleAvailablePages), static_cast<unsigned>(after.titleAvailablePages));
}

void AssetPoolsReport(const char *when)
{
    char text[400];
    int n = _snprintf_s(text, sizeof(text), _TRUNCATE, "[codxe][IW5][AssetPools] %s:", when ? when : "now");
    for (unsigned i = 0; i < POOL_COUNT && n > 0 && static_cast<unsigned>(n) < sizeof(text); ++i)
    {
        const PoolSpec &p = POOLS[i];
        if (p.type != 5u && !g_extra[i].count)
            continue;
        unsigned used = 0u, limit = 0u;
        const int k = AssetPoolUsage(p.type, used, limit)
                          ? _snprintf_s(text + n, sizeof(text) - n, _TRUNCATE, " %s %u/%u (%u free)", p.name, used,
                                        limit, limit - used)
                          : _snprintf_s(text + n, sizeof(text) - n, _TRUNCATE, " %s ?/%u (list changing)", p.name,
                                        p.stock + g_extra[i].count);
        if (k < 0)
            break;
        n += k;
    }
    codxe_log::Print("%s\n", text);
}

// ---------------------------------------------------------------------------------------------------------------
// Material budget planner (asset_pools.h). TU24 addresses, from the renderer's material sort:
// - 0x824150E8 counts every material asset into the list at 0x83CFDA00 (count u32 at 0x83CFFF84, 0x82414DB0), sorts
//   it by sort key (byte 5 of the material first; 0x82414A90, 0x82414968), gives each material with a key other than
//   54 its list position as a 12-bit sorted index (0x82414F20: position 0xFFF or more ends the game with "Exceeded
//   limit of %d sorted materials."), and 0x82414E98 writes the first position of each sort key to the u16 table at
//   0x83CFFF00 (key k at 0x83CFFF00 + 2k). So 0x83CFFF6C (key 54) is the count below 54, 0x83CFFF6E (key 55) the
//   count up to 54, and a material above 54 sits after the key-54 ones.
// - The pool limit is the material pool's 4704 entries less one.
// No map or zone name selects any behaviour: names are only the keys of the record.
// ---------------------------------------------------------------------------------------------------------------
namespace
{
const std::uint32_t SORT_BELOW_54 = 0x83CFFF6Cu, SORT_UP_TO_54 = 0x83CFFF6Eu, SORT_TOTAL = 0x83CFFF84u;
const unsigned MATERIAL_POOL = 4704u, POOL_LIMIT = 4704u - 1u, SORTED_LIMIT = 4095u;
const char PLANNER_DIR[] = "codxe:\\state";
const char PLANNER_PATH[] = "codxe:\\state\\materials.txt";
const unsigned PLANNER_NAME = 32u, PLANNER_MAPS = 96u, PLANNER_ZONES = 16u, PLANNER_LINES = 64u;

struct PlannerMap
{
    char map[PLANNER_NAME];
    unsigned pool, sorted, codxe;
};
struct PlannerZone
{
    char label[PLANNER_NAME];
    unsigned cost;   // the record's: the file's, or this launch's once measured
    unsigned launch; // this launch's
    bool measured;   // measured in this launch
};
PlannerMap g_plannerMaps[PLANNER_MAPS];
unsigned g_plannerMapCount = 0u;
PlannerZone g_plannerZones[PLANNER_ZONES];
unsigned g_plannerZoneCount = 0u;
bool g_plannerRead = false, g_plannerDirty = false, g_plannerWriteLogged = false, g_plannerLoading = false;
unsigned g_plannerPeak = 0u, g_plannerLines = 0u;

bool PlannerOn()
{
    return CodxeSwitchOn(SWITCH_MATERIAL_PLANNER);
}

void PlannerCopy(char *out, unsigned capacity, const char *in)
{
    unsigned n = 0u;
    for (; in && in[n] && n + 1u < capacity; ++n)
    {
        // Lower case; a blank or control character becomes '_' (a record line is "<kind> <name> <numbers>").
        const char c = in[n];
        out[n] = c >= 'A' && c <= 'Z'                   ? static_cast<char>(c - 'A' + 'a')
                 : static_cast<unsigned char>(c) <= ' ' ? '_'
                                                        : c;
    }
    out[n] = '\0';
}

PlannerMap *PlannerFindMap(const char *map, bool create)
{
    char key[PLANNER_NAME];
    if (!map || !map[0])
        return 0;
    PlannerCopy(key, sizeof(key), map);
    for (unsigned i = 0; i < g_plannerMapCount; ++i)
        if (!std::strcmp(g_plannerMaps[i].map, key))
            return &g_plannerMaps[i];
    if (!create || g_plannerMapCount >= PLANNER_MAPS)
        return 0;
    PlannerMap &m = g_plannerMaps[g_plannerMapCount++];
    std::memset(&m, 0, sizeof(m));
    PlannerCopy(m.map, sizeof(m.map), key);
    return &m;
}

PlannerZone *PlannerFindZone(const char *label, bool create)
{
    char key[PLANNER_NAME];
    if (!label || !label[0])
        return 0;
    PlannerCopy(key, sizeof(key), label);
    for (unsigned i = 0; i < g_plannerZoneCount; ++i)
        if (!std::strcmp(g_plannerZones[i].label, key))
            return &g_plannerZones[i];
    if (!create || g_plannerZoneCount >= PLANNER_ZONES)
        return 0;
    PlannerZone &z = g_plannerZones[g_plannerZoneCount++];
    std::memset(&z, 0, sizeof(z));
    PlannerCopy(z.label, sizeof(z.label), key);
    return &z;
}

// CodXe's resident cost in this launch: the zones measured so far.
unsigned PlannerCodxeCost()
{
    unsigned total = 0u;
    for (unsigned i = 0; i < g_plannerZoneCount; ++i)
        if (g_plannerZones[i].measured)
            total += g_plannerZones[i].launch;
    return total;
}

// The sort counters as the last sort left them. False when they do not read as counts.
bool PlannerSortCounters(unsigned &below, unsigned &key54, unsigned &total, unsigned &sorted)
{
    below = *reinterpret_cast<const volatile std::uint16_t *>(SORT_BELOW_54);
    const unsigned upTo = *reinterpret_cast<const volatile std::uint16_t *>(SORT_UP_TO_54);
    total = Word(SORT_TOTAL);
    key54 = upTo >= below ? upTo - below : 0u;
    sorted = 0u;
    if (upTo < below || total < upTo || total > 2u * MATERIAL_POOL)
        return false;
    // The highest sorted index + 1: with a material above key 54 that is the total, else the count below 54.
    sorted = total > upTo ? total : below;
    return true;
}

// The game's mapname dvar (type 7, a string), copied in lower case; false when it is not readable.
bool PlannerMapName(char *out, unsigned capacity)
{
    out[0] = '\0';
    const dvar_t *const dvar = Dvar_FindMalleableVar("mapname");
    if (!dvar || dvar->type != 7u || !dvar->current.string ||
        !MmIsAddressValid(const_cast<char *>(dvar->current.string)))
        return false;
    PlannerCopy(out, capacity, dvar->current.string);
    return out[0] != 0;
}

bool PlannerParseUnsigned(const char *&p, const char *end, unsigned &value)
{
    while (p < end && (*p == ' ' || *p == '\t'))
        ++p;
    if (p >= end || *p < '0' || *p > '9')
        return false;
    value = 0u;
    for (; p < end && *p >= '0' && *p <= '9'; ++p)
    {
        if (value > 100000u)
            return false;
        value = value * 10u + static_cast<unsigned>(*p - '0');
    }
    return true;
}

bool PlannerParseName(const char *&p, const char *end, char *out, unsigned capacity)
{
    while (p < end && (*p == ' ' || *p == '\t'))
        ++p;
    unsigned n = 0u;
    for (; p < end && static_cast<unsigned char>(*p) > ' '; ++p)
    {
        if (n + 1u >= capacity)
            return false;
        out[n++] = *p;
    }
    out[n] = '\0';
    return n > 0u;
}

// Lines "map <map> <pool> <sorted> <codxe>" and "zone <label> <cost>"; '#' starts a comment line; anything else is
// skipped. A record this launch already holds keeps its values.
void PlannerRead()
{
    g_plannerRead = true;
    static char text[8192];
    HANDLE file = CreateFileA(PLANNER_PATH, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        codxe_log::Print("[codxe][IW5][MaterialPlanner] no record yet (%s): a map is predicted from its first load "
                         "on\n",
                         PLANNER_PATH);
        return;
    }
    DWORD length = 0;
    if (!ReadFile(file, text, sizeof(text) - 1u, &length, nullptr))
        length = 0;
    CloseHandle(file);
    text[length] = '\0';
    unsigned maps = 0u, zones = 0u;
    for (DWORD at = 0; at < length;)
    {
        DWORD stop = at;
        while (stop < length && text[stop] != '\n')
            ++stop;
        const char *p = text + at, *const end = text + stop;
        char kind[8], name[PLANNER_NAME];
        unsigned a = 0u, b = 0u, c = 0u;
        if (p < end && *p != '#' && PlannerParseName(p, end, kind, sizeof(kind)) &&
            PlannerParseName(p, end, name, sizeof(name)))
        {
            if (!std::strcmp(kind, "map") && PlannerParseUnsigned(p, end, a) && PlannerParseUnsigned(p, end, b) &&
                PlannerParseUnsigned(p, end, c) && !PlannerFindMap(name, false))
            {
                PlannerMap *const m = PlannerFindMap(name, true);
                if (m)
                    m->pool = a, m->sorted = b, m->codxe = c, ++maps;
            }
            else if (!std::strcmp(kind, "zone") && PlannerParseUnsigned(p, end, a) && !PlannerFindZone(name, false))
            {
                PlannerZone *const z = PlannerFindZone(name, true);
                if (z)
                    z->cost = a, ++zones;
            }
        }
        at = stop + 1u;
    }
    codxe_log::Print("[codxe][IW5][MaterialPlanner] record %s: %u map(s), %u zone(s)\n", PLANNER_PATH, maps, zones);
}

void PlannerLog(const char *format, ...)
{
    if (g_plannerLines >= PLANNER_LINES)
        return;
    ++g_plannerLines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][MaterialPlanner] %s\n", text);
}

void PlannerPredict(const PlannerMap &m, MaterialPrediction &out)
{
    const unsigned now = PlannerCodxeCost();
    out.codxe = now;
    out.poolLimit = POOL_LIMIT;
    out.sortedLimit = SORTED_LIMIT;
    // The map's own use is the recorded use less CodXe's cost then; this launch's CodXe cost is added. Every
    // material CodXe adds counts as a sorted one (the record cannot tell its 2D materials apart).
    out.pool = (m.pool >= m.codxe ? m.pool - m.codxe : 0u) + now;
    out.sorted = m.sorted + (now > m.codxe ? now - m.codxe : 0u);
    out.over = out.pool > out.poolLimit || out.sorted > out.sortedLimit;
}
} // namespace

void MaterialPlannerNoteZone(const char *label, unsigned before, unsigned after, bool add)
{
    if (!PlannerOn())
        return;
    PlannerZone *const z = PlannerFindZone(label, true);
    if (!z)
        return;
    const unsigned cost = after > before ? after - before : 0u;
    z->launch = add && z->measured ? z->launch + cost : cost;
    z->measured = true;
    if (z->cost != z->launch)
        z->cost = z->launch, g_plannerDirty = true;
    PlannerLog("zone %s: %u material(s) (pool %u -> %u)%s", z->label, cost, before, after,
               add ? ", added to the zones before it" : "");
}

void MaterialPlannerLoadStart()
{
    g_plannerPeak = 0u;
    g_plannerLoading = true;
    char map[PLANNER_NAME];
    MaterialPrediction p = {};
    if (!PlannerOn() || !PlannerMapName(map, sizeof(map)) || !MaterialPlannerPredict(map, p) || !p.over)
        return;
    PlannerLog("map load start %s: over the budget (pool %u of %u, sorted %u of %u); a start that did not pass the "
               "lobby check (a map rotation, a vote) is not refused, the game may stop with its own error",
               map, p.pool, p.poolLimit + 1u, p.sorted, p.sortedLimit);
}

void MaterialPlannerLoadSample()
{
    if (!g_plannerLoading)
        return;
    unsigned used = 0u, limit = 0u;
    if (AssetPoolUsage(5u, used, limit) && used > g_plannerPeak)
        g_plannerPeak = used;
}

void MaterialPlannerMapLoaded()
{
    g_plannerLoading = false;
    unsigned used = 0u, limit = 0u, below = 0u, key54 = 0u, total = 0u, sorted = 0u;
    const bool pool = AssetPoolUsage(5u, used, limit);
    const bool sort = PlannerSortCounters(below, key54, total, sorted);
    const unsigned peak = g_plannerPeak > used ? g_plannerPeak : used;
    char map[PLANNER_NAME];
    const bool named = PlannerMapName(map, sizeof(map));
    const unsigned codxe = PlannerCodxeCost();
    char text[96] = "pool unreadable";
    if (pool)
        _snprintf_s(text, sizeof(text), _TRUNCATE, "pool %u/%u (%u free, highest while loading %u)", used, limit,
                    limit - used, peak);
    if (sort)
        PlannerLog("map loaded %s: %s; sort counters: below key 54 %u, key 54 %u, total %u; sorted use %u/%u; "
                   "CodXe zones %u",
                   named ? map : "?", text, below, key54, total, sorted, SORTED_LIMIT, codxe);
    else
        PlannerLog("map loaded %s: %s; sort counters unreadable; CodXe zones %u", named ? map : "?", text, codxe);
    if (!PlannerOn() || !pool || !sort || !named)
        return;
    PlannerMap *const m = PlannerFindMap(map, true);
    if (m && (m->pool != peak || m->sorted != sorted || m->codxe != codxe))
    {
        m->pool = peak, m->sorted = sorted, m->codxe = codxe;
        g_plannerDirty = true;
    }
}

bool MaterialPlannerPredict(const char *map, MaterialPrediction &out)
{
    std::memset(&out, 0, sizeof(out));
    if (!PlannerOn() || !map)
        return false;
    const PlannerMap *const m = PlannerFindMap(map, false);
    if (!m)
    {
        PlannerLog("%s: not seen yet, no prediction (recorded once it has loaded); CodXe zones %u", map,
                   PlannerCodxeCost());
        return false;
    }
    PlannerPredict(*m, out);
    PlannerLog("%s: predicted pool %u of %u, sorted %u of %u (recorded %u and %u with CodXe zones %u, now %u): %s",
               m->map, out.pool, out.poolLimit + 1u, out.sorted, out.sortedLimit, m->pool, m->sorted, m->codxe,
               out.codxe, out.over ? "over the budget" : "fits");
    return true;
}

void MaterialPlannerRefusalText(const char *name, const MaterialPrediction &p, char *out, unsigned capacity)
{
    if (!out || !capacity)
        return;
    const char *const what = p.codxe ? " + mods" : "";
    if (p.pool > p.poolLimit)
        _snprintf_s(out, capacity, _TRUNCATE, "%s%s need %u of %u materials", name, what, p.pool, p.poolLimit + 1u);
    else
        _snprintf_s(out, capacity, _TRUNCATE, "%s%s need %u of %u sorted materials", name, what, p.sorted,
                    p.sortedLimit);
}

void MaterialPlannerSave()
{
    if (!g_plannerRead)
    {
        if (!PlannerOn())
            return;
        PlannerRead();
    }
    if (!g_plannerDirty)
        return;
    g_plannerDirty = false;
    static char text[8192];
    int at = _snprintf_s(text, sizeof(text), _TRUNCATE,
                         "# CodXe IW5 material budget record, written by CodXe IW5. Delete the file to forget it.\r\n"
                         "# map <map> <pool use> <sorted use> <CodXe IW5 zones' materials then>\r\n"
                         "# zone <mod folder, codxe_ui or preview zones> <materials>\r\n");
    for (unsigned i = 0; i < g_plannerMapCount && at > 0; ++i)
    {
        const PlannerMap &m = g_plannerMaps[i];
        const int n = _snprintf_s(text + at, sizeof(text) - at, _TRUNCATE, "map %s %u %u %u\r\n", m.map, m.pool,
                                  m.sorted, m.codxe);
        if (n < 0)
            break;
        at += n;
    }
    for (unsigned i = 0; i < g_plannerZoneCount && at > 0; ++i)
    {
        const PlannerZone &z = g_plannerZones[i];
        const int n = _snprintf_s(text + at, sizeof(text) - at, _TRUNCATE, "zone %s %u\r\n", z.label, z.cost);
        if (n < 0)
            break;
        at += n;
    }
    CreateDirectoryA(PLANNER_DIR, nullptr);
    HANDLE file =
        at > 0 ? CreateFileA(PLANNER_PATH, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
               : INVALID_HANDLE_VALUE;
    DWORD written = 0;
    const bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, text, static_cast<DWORD>(at), &written, nullptr) &&
                    written == static_cast<DWORD>(at);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    if (ok)
        PlannerLog("record written: %u map(s), %u zone(s)", g_plannerMapCount, g_plannerZoneCount);
    else if (!g_plannerWriteLogged)
    {
        g_plannerWriteLogged = true;
        codxe_log::Print("[codxe][IW5][MaterialPlanner] %s could not be written (what was learned is kept until the "
                         "title exits)\n",
                         PLANNER_PATH);
    }
}

void AssetPoolsReset()
{
    for (unsigned i = 0; i < POOL_COUNT; ++i)
        g_extra[i].first = 0u, g_extra[i].count = 0u;
    g_extendDone = false;
    // The planner's records stay; what was measured in this launch goes with it.
    for (unsigned i = 0; i < g_plannerZoneCount; ++i)
        g_plannerZones[i].measured = false, g_plannerZones[i].launch = 0u;
    g_plannerLoading = false;
    g_plannerPeak = 0u;
    g_plannerLines = 0u;
}
} // namespace mp
} // namespace iw5
