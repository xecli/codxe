#include "pch.h"
#include "host_stats.h"
#include "common/log.h"

// The server keeps a copy of each player's player data and sends a client only the bytes that changed since the last
// send (0x822C8638, at the end of each client frame): a bit per byte at client + 0x34CE5 and a "something changed"
// byte at client + 0x352E5. The script writes the d-pad pictures (killstreaksState.icons) at each spawn; where the
// value is the one the server already holds, nothing is marked and nothing is sent, so a console whose own copy
// differs keeps its old pictures. Seen on the host of a Private Match. Marking the killstreaksState bytes of every
// human client once a second sends that small struct again; the game's own two helpers do the marking.
namespace iw5
{
namespace mp
{
namespace
{
typedef unsigned char *(*StatsChangedBits_t)(int clientNum);
typedef void (*StatsSetChanged_t)(int clientNum);

const uint32_t StatsChangedBitsAddress = 0x822C5E30u; // returns client + 0x34CE5
const uint32_t StatsChangedBitsWords[12] = {0x3D60834Cu, 0x3D400020u, 0x392B0480u, 0x61485E90u, 0x3CE00006u, 0x60E68B80u,
                                            0x7D69402Eu, 0x7D4331D6u, 0x7CAA5A14u, 0x3C650003u, 0x38634CE5u, 0x4E800020u};
const uint32_t StatsSetChangedAddress = 0x822C5E60u; // stores 1 at client + 0x352E5
const uint32_t StatsSetChangedWords[14] = {0x3D60834Cu, 0x3D400020u, 0x392B0480u, 0x61485E90u, 0x3CE00006u,
                                           0x3CC00003u, 0x60E58B80u, 0x60C452E5u, 0x7D69402Eu, 0x7D4329D6u,
                                           0x7C6A5A14u, 0x39600001u, 0x7D6321AEu, 0x4E800020u};

const int RESEND_MS = 1000;
const int CLIENT_CONNECTED = 3; // 0 free, 1 zombie, 2 reconnecting (the send skips it), 3 to 5 connected to active
// Type categories as the game's size function (0x8232A1C8) switches on them.
enum
{
    DATA_INT = 0,
    DATA_BYTE = 1,
    DATA_BOOL = 2,
    DATA_STRING = 3,
    DATA_ENUM = 4,
    DATA_STRUCT = 5,
    DATA_INDEXED_ARRAY = 6,
    DATA_ENUM_ARRAY = 7,
    DATA_FLOAT = 8,
    DATA_SHORT = 9
};
// The player data is 0x2FFC bytes: 0x82320CC8 stops the game when defs[0].size is larger, and the send walks that many.
const unsigned STATS_BYTES = 0x2FFCu;
// One send (0x822C8638) holds 0x3FC bytes for everything that changed in the frame and drops the client with "Too many
// stats changed at once" when it overflows, so only the bytes the struct's fields use are marked: 41 of the 255 bytes
// of the stock killstreaksState (the rest is padding).
const unsigned MAX_RESEND_BYTES = 128u;

// mp/playerdata.def as the game reads it (property: name, type, index, offset at +0xC, 20 bytes; size of defs[0] at
// +0x30). A property's offset counts bytes from its struct's start, a bool's counts bits (0x8231EFD8).
struct DataProperty
{
    const char *name;
    int type;
    int typeIndex;
    unsigned offset;
    int validation;
};
struct DataStruct
{
    int propertyCount;
    const DataProperty *properties;
    int size;
    unsigned bitOffset;
};
struct DataEnum
{
    int entryCount;
    int reservedEntryCount;
    const void *entries;
};
struct DataArray
{
    int count; // indexed array: element count; enumed array: enum index
    int elementType;
    int elementTypeIndex;
    unsigned elementSize; // a bool element counts bits
};
struct DataDef
{
    int version;
    unsigned checksum;
    int enumCount;
    const DataEnum *enums;
    int structCount;
    const DataStruct *structs;
    int indexedArrayCount;
    const DataArray *indexedArrays;
    int enumedArrayCount;
    const DataArray *enumedArrays;
    int rootType;
    int rootIndex;
    unsigned size;
};
struct DataDefSet
{
    const char *name;
    unsigned defCount;
    const DataDef *defs;
};

bool CodeIs(uint32_t address, const uint32_t *words, unsigned count)
{
    const uint32_t *const code = reinterpret_cast<const uint32_t *>(address);
    for (unsigned i = 0; i < count; ++i)
        if (code[i] != words[i])
            return false;
    return true;
}

const DataDefSet *PlayerDataDefSet()
{
    // The game's own lookup (0x8232A1B8): type 0x28, allow a default.
    return reinterpret_cast<const DataDefSet *>(
        DB_FindXAssetHeader(ASSET_TYPE_STRUCTURED_DATA_DEF, "mp/playerdata.def", 1));
}

unsigned ArrayBytes(const DataArray &a, unsigned count)
{
    const unsigned n = count * a.elementSize;
    return a.elementType == DATA_BOOL ? (n + 7u) / 8u : n;
}

// Bytes one value of a type takes, as the game's size function (0x8232A1C8) reckons; 0 when unknown.
unsigned TypeBytes(const DataDef &def, int type, int index)
{
    switch (type)
    {
    case DATA_INT:
    case DATA_FLOAT:
        return 4u;
    case DATA_BYTE:
    case DATA_BOOL:
        return 1u;
    case DATA_STRING:
        return static_cast<unsigned>(index);
    case DATA_ENUM:
    case DATA_SHORT:
        return 2u;
    case DATA_STRUCT:
        return def.structs && index >= 0 && index < def.structCount ? static_cast<unsigned>(def.structs[index].size)
                                                                    : 0u;
    case DATA_INDEXED_ARRAY:
        if (!def.indexedArrays || index < 0 || index >= def.indexedArrayCount)
            return 0u;
        return ArrayBytes(def.indexedArrays[index], static_cast<unsigned>(def.indexedArrays[index].count));
    case DATA_ENUM_ARRAY:
    {
        if (!def.enumedArrays || index < 0 || index >= def.enumedArrayCount)
            return 0u;
        const DataArray &a = def.enumedArrays[index];
        if (!def.enums || a.count < 0 || a.count >= def.enumCount)
            return 0u;
        return ArrayBytes(a, static_cast<unsigned>(def.enums[a.count].reservedEntryCount));
    }
    default:
        return 0u;
    }
}

// The bytes of a struct up to the end of its last field (a bool's offset counts bits); the struct size when a field's
// size is unknown.
unsigned UsedBytes(const DataDef &def, const DataStruct &s)
{
    const unsigned size = s.size > 0 ? static_cast<unsigned>(s.size) : 0u;
    if (!s.properties || s.propertyCount <= 0)
        return size;
    unsigned end = 0u;
    for (int i = 0; i < s.propertyCount; ++i)
    {
        const DataProperty &p = s.properties[i];
        unsigned e;
        if (p.type == DATA_BOOL)
            e = p.offset / 8u + 1u;
        else
        {
            const unsigned t = TypeBytes(def, p.type, p.typeIndex);
            if (!t)
                return size;
            e = p.offset + t;
        }
        if (e > end)
            end = e;
    }
    return end < size ? end : size;
}

const DataProperty *FindRootProperty(const DataDef &def, const char *name)
{
    if (def.rootType != DATA_STRUCT || !def.structs || def.rootIndex < 0 || def.rootIndex >= def.structCount)
        return nullptr;
    const DataStruct &root = def.structs[def.rootIndex];
    if (!root.properties)
        return nullptr;
    for (int i = 0; i < root.propertyCount; ++i)
        if (root.properties[i].name && strcmp(root.properties[i].name, name) == 0)
            return &root.properties[i];
    return nullptr;
}

// Where the fields of killstreaksState lie in the player data, read from the loaded mp/playerdata.def (a mod may
// carry its own). defs[0] is the one the game uses (0x82320CC8). On failure, why names the check that failed.
bool FindKillstreakBytes(unsigned &offset, unsigned &size, const char *&why)
{
    const DataDefSet *const set = PlayerDataDefSet();
    why = "no asset";
    if (!set || !set->defCount || !set->defs)
        return false;
    const DataDef &def = set->defs[0];
    why = "def size";
    if (def.size > STATS_BYTES)
        return false;
    why = "root";
    if (def.rootType != DATA_STRUCT || !def.structs || def.rootIndex < 0 || def.rootIndex >= def.structCount)
        return false;
    const DataProperty *const p = FindRootProperty(def, "killstreaksState");
    why = "no property";
    if (!p)
        return false;
    why = "not a struct";
    if (p->type != DATA_STRUCT || p->typeIndex < 0 || p->typeIndex >= def.structCount)
        return false;
    offset = p->offset;
    size = UsedBytes(def, def.structs[p->typeIndex]);
    why = "size";
    return size != 0 && size <= MAX_RESEND_BYTES && offset < def.size && size <= def.size - offset;
}

// A log line built in pieces; what does not fit is cut.
struct LineText
{
    char text[384];
    unsigned n;
    void Add(const char *format, ...)
    {
        if (n >= sizeof(text) - 1u)
            return;
        va_list args;
        va_start(args, format);
        const int k = _vsnprintf_s(text + n, sizeof(text) - n, _TRUNCATE, format, args);
        va_end(args);
        n = k < 0 ? static_cast<unsigned>(sizeof(text) - 1u) : n + static_cast<unsigned>(k);
    }
};

// One line saying what was found instead: each def's version, size, root type/index (of the struct count), root
// property count and first property names, and killstreaksState's type/index, offset, struct size and used bytes.
void LogNotFound(const char *why)
{
    LineText line;
    line.text[0] = '\0';
    line.n = 0u;
    line.Add("[codxe][IW5][Stats] killstreak pictures resend: killstreaksState not found in mp/playerdata.def (%s);",
             why);
    const DataDefSet *const set = PlayerDataDefSet();
    if (!set)
        line.Add(" no asset");
    else
    {
        line.Add(" defs %u:", set->defCount);
        for (unsigned d = 0; set->defs && d < set->defCount && d < 3u; ++d)
        {
            const DataDef &def = set->defs[d];
            line.Add(" [v%d size %u root %d/%d of %d", def.version, def.size, def.rootType, def.rootIndex,
                     def.structCount);
            if (def.rootType == DATA_STRUCT && def.structs && def.rootIndex >= 0 && def.rootIndex < def.structCount)
            {
                const DataStruct &root = def.structs[def.rootIndex];
                line.Add(" props %d", root.propertyCount);
                for (int i = 0; root.properties && i < root.propertyCount && i < 3; ++i)
                {
                    const char *const name = root.properties[i].name;
                    line.Add("%s%.20s", i ? "," : " ", name ? name : "?");
                }
                const DataProperty *const p = FindRootProperty(def, "killstreaksState");
                if (p)
                {
                    const bool isStruct = p->type == DATA_STRUCT && p->typeIndex >= 0 && p->typeIndex < def.structCount;
                    line.Add(" ks type %d/%d at %u size %d used %u", p->type, p->typeIndex, p->offset,
                             isStruct ? def.structs[p->typeIndex].size : -1,
                             isStruct ? UsedBytes(def, def.structs[p->typeIndex]) : 0u);
                }
            }
            line.Add("]");
        }
    }
    codxe_log::Print("%s\n", line.text);
}

int g_state = 0; // 0 not checked, 1 on, -1 off
int g_lastTime = 0, g_nextTime = 0;
bool g_logged = false;
} // namespace

void PlayerDataResendFrame(int levelTime)
{
    if (g_state < 0)
        return;
    if (levelTime < g_lastTime)
    {
        // a new map
        g_nextTime = 0;
        g_logged = false;
    }
    g_lastTime = levelTime;
    if (levelTime < g_nextTime)
        return;
    g_nextTime = levelTime + RESEND_MS;
    if (!g_state)
    {
        g_state = CodeIs(StatsChangedBitsAddress, StatsChangedBitsWords, ARRAYSIZE(StatsChangedBitsWords)) &&
                          CodeIs(StatsSetChangedAddress, StatsSetChangedWords, ARRAYSIZE(StatsSetChangedWords))
                      ? 1
                      : -1;
        if (g_state < 0)
        {
            codxe_log::Print("[codxe][IW5][Stats] killstreak pictures resend off: unexpected code\n");
            return;
        }
    }
    client_t *const clients = *svs_clients;
    const int count = *svs_numclients;
    if (!clients || count <= 0)
        return;
    unsigned offset = 0, size = 0;
    bool found = false;
    for (int i = 0; i < count; ++i)
    {
        if (clients[i].header.state < CLIENT_CONNECTED || clients[i].header.netchan.remoteAddress.type == NA_BOT)
            continue;
        if (!found)
        {
            const char *why = "";
            if (!FindKillstreakBytes(offset, size, why))
            {
                if (!g_logged)
                    LogNotFound(why);
                g_logged = true;
                return;
            }
            found = true;
        }
        unsigned char *const bits = reinterpret_cast<StatsChangedBits_t>(StatsChangedBitsAddress)(i);
        for (unsigned b = offset; b < offset + size; ++b)
            bits[b >> 3] = static_cast<unsigned char>(bits[b >> 3] | (1u << (b & 7u)));
        reinterpret_cast<StatsSetChanged_t>(StatsSetChangedAddress)(i);
        if (!g_logged)
        {
            codxe_log::Print("[codxe][IW5][Stats] killstreak pictures: client %d (address type %d) player data bytes "
                             "%u to %u sent again, then every second\n",
                             i, static_cast<int>(clients[i].header.netchan.remoteAddress.type), offset,
                             offset + size - 1u);
            g_logged = true;
        }
    }
}
} // namespace mp
} // namespace iw5
