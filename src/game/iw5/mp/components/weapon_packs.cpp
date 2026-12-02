#include "pch.h"
#include "common/log.h"
#include "weapon_packs.h"

#include <algorithm>
#include <cstdarg>
#include <cstdlib>

#include "common/config.h"
#include "detour.h"
#include "overrides_format.h"
#include "weapon_packs_format.h"

namespace iw5
{
namespace mp
{
namespace
{
namespace format = overrides_format;
namespace wp = weapon_packs_format;

const int TYPE_WEAPON = 0x1B;
const int TYPE_STRINGTABLE = 0x26;
const int TYPE_STRUCTURED_DATA_DEF = 0x28;

const unsigned MAX_PACKS = 8;            // pack zones loaded at the frontend
const unsigned MAX_FOLDERS = 32;         // pack folders read
const unsigned MAX_PACK_WEAPONS = 32;    // per pack
const unsigned MAX_WEAPONS = 96;         // all packs (installed)
const unsigned ASSUMED_ROOM = 12;        // TU24 weapon enum: 104 reserved, 92 used (checked again at the frontend)
const unsigned MIN_FREE_AFTER = 4u << 20; // zone memory kept free after a pack zone
const unsigned PATH_CAPACITY = 192;
const int STATS_LAST_ROW = 149;          // the game's weapon list (_weapons.gsc) reads statsTable rows 0..149
const int UNLOCK_MAX_ROWS = 0xA00;       // mp/unlocktable.csv: the game refuses more rows (TU24 0x82149E80)
const unsigned ENUM_CAPACITY = 256;

const char STATS_TABLE[] = "mp/statsTable.csv";
const char ATTACHMENT_TABLE[] = "mp/attachmentTable.csv";
unsigned TitlePagesFree(); // 4 KB title pages free (MmQueryStatistics)
const char UNLOCK_TABLE[] = "mp/unlocktable.csv";
const char PLAYER_DATA[] = "mp/playerdata.def";
const char XP_PROPERTY[] = "weaponXP"; // the player data array indexed by the weapon enum
const char PACK_DIR[] = "codxe:\\weapons";
const char STATE_PATH[] = "codxe:\\state\\weapon_packs.txt";

// The engine's layouts (Xbox 360 TU24), as overrides.cpp reads them.
struct StringTableAsset
{
    const char *name;
    int columnCount;
    int rowCount;
    format::Cell *values;
};
struct SdEnum
{
    int entryCount;
    int reservedEntryCount;
    format::EnumEntry *entries;
};
struct SdType
{
    int category; // 0 int, 1 byte, 2 bool, 3 string, 4 enum, 5 struct, 6 indexed array, 7 enum array, 8 float, 9 short
    int index;
};
struct SdProperty
{
    const char *name;
    SdType type;
    unsigned offset;
    int validation;
};
struct SdStruct
{
    int propertyCount;
    SdProperty *properties;
    int size;
    unsigned bitOffset;
};
struct SdIndexedArray
{
    int arraySize;
    SdType elementType;
    unsigned elementSize;
};
struct SdEnumedArray
{
    int enumIndex;
    SdType elementType;
    unsigned elementSize;
};
struct SdDef
{
    int version;
    unsigned formatChecksum;
    int enumCount;
    SdEnum *enums;
    int structCount;
    SdStruct *structs;
    int indexedArrayCount;
    SdIndexedArray *indexedArrays;
    int enumedArrayCount;
    SdEnumedArray *enumedArrays;
    SdType rootType;
    unsigned size;
};
struct SdDefSet
{
    const char *name;
    unsigned defCount;
    SdDef *defs;
};
static_assert(sizeof(SdEnumedArray) == 16, "TU24 StructuredDataEnumedArray size");
static_assert(sizeof(SdDef) == 52, "TU24 StructuredDataDef size");

struct Pack
{
    char folder[64];
    char zone[16]; // set when the pack loads
    char fastfile[PATH_CAPACITY];
    unsigned first, count; // its weapons in g_weapons
    DWORD fileBytes;
    bool load;              // at least one of its weapons is active
    const char *memoryRefusal; // its zone was not loaded: not enough zone memory
};

enum WeaponState
{
    WEAPON_PENDING = 0, // active: loads with its pack, decided at the frontend
    WEAPON_ADDED,
    WEAPON_REFUSED,
    WEAPON_INACTIVE, // installed but not active (refusal says why)
};

struct Weapon
{
    wp::WeaponEntry e;
    unsigned pack;
    WeaponState state;
    const char *refusal;
    int slot; // player data slot (index = game's entry count + slot)
    // the statsTable row's own texts
    char rowIndex[8], rowId[8], stat[wp::STAT_COUNT][8];
};

Pack g_packs[MAX_FOLDERS];
unsigned g_packCount = 0;
unsigned g_loadOrder[MAX_PACKS]; // the packs that load, in zone order
unsigned g_loadCount = 0;
Weapon g_weapons[MAX_WEAPONS];
unsigned g_weaponCount = 0;
wp::StateEntry g_state[wp::MAX_SLOTS];
unsigned g_stateCount = 0;
bool g_stateChanged = false;
bool g_decided = false;
unsigned g_added = 0;
unsigned g_logLines = 0;

// The statsTable and unlock table copies with the pack rows, and what they were built on.
StringTableAsset *g_statsTable = nullptr;
format::Cell *g_statsCells = nullptr, *g_statsStock = nullptr;
int g_statsStockRows = 0;
StringTableAsset *g_unlockTable = nullptr;
format::Cell *g_unlockCells = nullptr, *g_unlockStock = nullptr;
int g_unlockStockRows = 0;
// The weapon enum copy with the pack slots.
SdEnum *g_enum = nullptr;
format::EnumEntry g_enumEntries[ENUM_CAPACITY];
format::EnumEntry *g_enumStock = nullptr;
int g_enumStockCount = 0;
const char *g_slotNames[wp::MAX_SLOTS];
char g_fallbackNames[wp::MAX_SLOTS][wp::FIELD_CAPACITY];

// The player data fields a Create-a-Class list writes its weapon to (found in the def: the struct property of the
// weapon enum's type, and the array of such structs in the class struct): "weapon" and "weaponSetups" in TU24.
char g_weaponField[64];
char g_setupField[64];

// Where the saved classes keep their weapons (from the def): each class array of the root struct, its setup array and
// the weapon field. Used by the class check, which reads the local profile's classes in a match.
struct ClassArray
{
    unsigned offset, count, stride;
    unsigned setupOffset, setupCount, setupStride;
    unsigned weaponOffset;
};
ClassArray g_classArrays[4];
unsigned g_classArrayCount = 0;
const SdDef *g_playerDef = nullptr;
bool g_scanWanted = false;    // a slot's weapon is not installed: check whether a class still uses it
volatile LONG g_scanDone = 0; // once per launch
volatile LONG g_scanChanged = 0;

// Zone memory learned per CodXe zone (codxe:\state\zone_memory.txt: "<zone label> <bytes>").
const char ZONE_MEMORY_PATH[] = "codxe:\\state\\zone_memory.txt";
struct ZoneMemory
{
    char label[64];
    unsigned bytes;
};
ZoneMemory g_zoneMemory[32];
unsigned g_zoneMemoryCount = 0;
bool g_zoneMemoryChanged = false;

const char EMPTY[] = "";
const char WEAPON_KIND[] = "weapon";
const char RANK_ZERO[] = "0";

void Log(const char *format, ...)
{
    if (g_logLines >= 400)
        return;
    ++g_logLines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][WeaponPacks] %s\n", text);
}

void Copy(char *out, size_t capacity, const char *text)
{
    strncpy_s(out, capacity, text ? text : "", _TRUNCATE);
}

bool SameNoCase(const char *a, const char *b)
{
    return a && b && _stricmp(a, b) == 0;
}

bool Valid(const void *p, size_t bytes)
{
    if (!p || (reinterpret_cast<size_t>(p) & 3u))
        return false;
    const char *c = static_cast<const char *>(p);
    return MmIsAddressValid(const_cast<char *>(c)) && MmIsAddressValid(const_cast<char *>(c + bytes - 1));
}

bool ValidString(const char *s)
{
    return s && MmIsAddressValid(const_cast<char *>(s));
}

// ---- reading (plugin start) ----

char *ReadSmallFile(const char *path, size_t &size, size_t limit)
{
    size = 0;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;
    const DWORD bytes = GetFileSize(file, nullptr);
    char *data = nullptr;
    DWORD read = 0;
    if (bytes != INVALID_FILE_SIZE && bytes <= limit)
        data = static_cast<char *>(malloc(bytes + 1));
    if (data && (!ReadFile(file, data, bytes, &read, nullptr) || read != bytes))
    {
        free(data);
        data = nullptr;
    }
    CloseHandle(file);
    if (data)
    {
        data[bytes] = '\0';
        size = bytes;
    }
    return data;
}

bool FileExists(const char *path)
{
    const DWORD a = GetFileAttributesA(path);
    return a != static_cast<DWORD>(-1) && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

void ReadState()
{
    size_t size = 0;
    char *text = ReadSmallFile(STATE_PATH, size, 16384);
    g_stateCount = text ? wp::ParseState(text, size, g_state) : 0;
    if (!text)
        for (unsigned i = 0; i < wp::MAX_SLOTS; ++i)
            std::memset(&g_state[i], 0, sizeof(g_state[i]));
    free(text);
    unsigned used = 0;
    for (unsigned i = 0; i < g_stateCount; ++i)
        used += g_state[i].used ? 1u : 0u;
    if (g_stateCount)
        Log("slot record %s: %u weapon slot(s)", STATE_PATH, used);
}

void WriteState()
{
    char text[4096];
    const size_t n = wp::FormatState(g_state, g_stateCount, text, sizeof(text));
    if (!n)
        return;
    CreateDirectoryA("codxe:\\state", nullptr);
    HANDLE file = CreateFileA(STATE_PATH, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    const bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, text, static_cast<DWORD>(n), &written, nullptr) &&
                    written == n;
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    Log("slot record %s %s", STATE_PATH, ok ? "written" : "could not be written");
}

void ReadZoneMemory()
{
    g_zoneMemoryCount = 0;
    size_t size = 0;
    char *text = ReadSmallFile(ZONE_MEMORY_PATH, size, 16384);
    if (!text)
        return;
    const char *c = text;
    while (*c && g_zoneMemoryCount < ARRAYSIZE(g_zoneMemory))
    {
        char label[64];
        size_t n = 0;
        while (*c == ' ' || *c == '\r' || *c == '\n')
            ++c;
        while (*c && *c != ' ' && *c != '\r' && *c != '\n' && n + 1 < sizeof(label))
            label[n++] = *c++;
        label[n] = '\0';
        while (*c == ' ')
            ++c;
        unsigned bytes = 0;
        bool digits = false;
        while (*c >= '0' && *c <= '9')
            bytes = bytes * 10 + static_cast<unsigned>(*c++ - '0'), digits = true;
        while (*c && *c != '\n')
            ++c;
        if (n && label[0] != '#' && digits)
        {
            Copy(g_zoneMemory[g_zoneMemoryCount].label, sizeof(g_zoneMemory[0].label), label);
            g_zoneMemory[g_zoneMemoryCount++].bytes = bytes;
        }
    }
    free(text);
}

void WriteZoneMemory()
{
    char text[4096];
    int at = _snprintf_s(text, sizeof(text), _TRUNCATE, "# CodXe IW5: zone memory each CodXe zone took when it loaded "
                                                         "(<zone> <bytes>); delete to learn again\r\n");
    for (unsigned i = 0; i < g_zoneMemoryCount && at > 0; ++i)
    {
        const int n = _snprintf_s(text + at, sizeof(text) - at, _TRUNCATE, "%s %u\r\n", g_zoneMemory[i].label,
                                  g_zoneMemory[i].bytes);
        if (n < 0)
            break;
        at += n;
    }
    if (at <= 0)
        return;
    CreateDirectoryA("codxe:\\state", nullptr);
    HANDLE file =
        CreateFileA(ZONE_MEMORY_PATH, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    if (file != INVALID_HANDLE_VALUE)
    {
        WriteFile(file, text, static_cast<DWORD>(at), &written, nullptr);
        CloseHandle(file);
    }
}

const ZoneMemory *FindZoneMemory(const char *label)
{
    for (unsigned i = 0; label && i < g_zoneMemoryCount; ++i)
        if (_stricmp(g_zoneMemory[i].label, label) == 0)
            return &g_zoneMemory[i];
    return nullptr;
}

void ReadPack(const char *folder)
{
    char root[PATH_CAPACITY], json[PATH_CAPACITY], fastfile[PATH_CAPACITY];
    _snprintf_s(root, sizeof(root), _TRUNCATE, "%s\\%s", PACK_DIR, folder);
    _snprintf_s(json, sizeof(json), _TRUNCATE, "%s\\weapons.json", root);
    _snprintf_s(fastfile, sizeof(fastfile), _TRUNCATE, "%s\\mod.ff", root);
    if (!FileExists(fastfile) || !FileExists(json))
    {
        Log("pack %s refused: it needs mod.ff and weapons.json", folder);
        return;
    }
    size_t size = 0;
    char *text = ReadSmallFile(json, size, 262144);
    if (!text)
    {
        Log("pack %s refused: weapons.json could not be read (or is over 256 KB)", folder);
        return;
    }
    static wp::ParsedWeapon parsed[MAX_PACK_WEAPONS]; // constructor only
    unsigned count = 0;
    const char *error = nullptr;
    const bool ok = wp::ParsePackJson(text, size, parsed, MAX_PACK_WEAPONS, count, error);
    free(text);
    if (!ok)
    {
        Log("pack %s refused: weapons.json: %s", folder, error ? error : "not readable");
        return;
    }
    Pack &p = g_packs[g_packCount];
    std::memset(&p, 0, sizeof(p));
    Copy(p.folder, sizeof(p.folder), folder);
    Copy(p.fastfile, sizeof(p.fastfile), fastfile);
    WIN32_FILE_ATTRIBUTE_DATA a;
    p.fileBytes = GetFileAttributesExA(fastfile, GetFileExInfoStandard, &a) ? a.nFileSizeLow : 0;
    p.first = g_weaponCount;
    for (unsigned i = 0; i < count; ++i)
    {
        if (i >= MAX_PACK_WEAPONS)
        {
            Log("pack %s: weapon %u and later left out: at most %u weapons per pack", folder, i + 1, MAX_PACK_WEAPONS);
            break;
        }
        const wp::ParsedWeapon &w = parsed[i];
        const char *refusal = w.refusal;
        for (unsigned k = 0; !refusal && k < g_weaponCount; ++k)
            if (_stricmp(g_weapons[k].e.base, w.entry.base) == 0)
                refusal = "another pack (or this one) already has a weapon of that name";
        if (refusal)
        {
            Log("pack %s: weapon %s refused: %s", folder, w.entry.name[0] ? w.entry.name : "(no name)", refusal);
            continue;
        }
        if (g_weaponCount >= MAX_WEAPONS)
        {
            Log("pack %s: weapon %s left out: at most %u installed pack weapons are read", folder, w.entry.name,
                MAX_WEAPONS);
            continue;
        }
        Weapon &t = g_weapons[g_weaponCount++];
        std::memset(&t, 0, sizeof(t));
        t.e = w.entry;
        t.pack = g_packCount;
        t.state = WEAPON_INACTIVE;
        t.refusal = "not chosen";
        t.slot = -1;
        ++p.count;
    }
    Log("pack %s: %u weapon(s), mod.ff %u KB", folder, p.count, static_cast<unsigned>(p.fileBytes / 1024));
    ++g_packCount;
}

// "<pack>" or "<pack>/<weapon>" (the weapon by its name or its name without _mp).
bool EntryNames(const char *entry, const Pack &p, const Weapon *w)
{
    const char *slash = std::strchr(entry, '/');
    if (!slash)
        return _stricmp(entry, p.folder) == 0;
    const size_t n = static_cast<size_t>(slash - entry);
    if (n != std::strlen(p.folder) || _strnicmp(entry, p.folder, n) != 0)
        return false;
    return w && (_stricmp(slash + 1, w->e.name) == 0 || _stricmp(slash + 1, w->e.base) == 0);
}

bool ListedOff(const Weapon &w)
{
    for (unsigned i = 0; i < Config::GetWeaponsOffCount(); ++i)
        if (EntryNames(Config::GetWeaponsOff(i), g_packs[w.pack], &w))
            return true;
    return false;
}

bool Installed(const char *base)
{
    for (unsigned i = 0; i < g_weaponCount; ++i)
        if (_stricmp(g_weapons[i].e.base, base) == 0)
            return true;
    return false;
}

struct InstalledTest
{
    bool operator()(const char *base) const
    {
        return Installed(base);
    }
};

// The active set: weapons_on's order (a pack entry gives its weapons in weapons.json order), or every installed
// weapon in pack name order; minus weapons_off; each gets a player data slot by the slot policy or is left out.
void ChooseActive()
{
    unsigned order[MAX_WEAPONS];
    unsigned n = 0;
    const unsigned onCount = Config::GetWeaponsOnCount();
    if (onCount)
    {
        for (unsigned e = 0; e < onCount; ++e)
        {
            const char *entry = Config::GetWeaponsOn(e);
            unsigned matched = 0;
            for (unsigned i = 0; i < g_weaponCount; ++i)
            {
                const Weapon &w = g_weapons[i];
                if (!EntryNames(entry, g_packs[w.pack], &w))
                    continue;
                ++matched;
                bool seen = false;
                for (unsigned k = 0; k < n && !seen; ++k)
                    seen = order[k] == i;
                if (!seen && n < MAX_WEAPONS)
                    order[n++] = i;
            }
            if (!matched)
                Log("weapons_on entry %s: no installed pack or pack weapon of that name", entry);
        }
        for (unsigned i = 0; i < g_weaponCount; ++i)
            g_weapons[i].refusal = "not listed in weapons_on";
    }
    else
        for (unsigned i = 0; i < g_weaponCount; ++i)
            order[n++] = i;
    // weapons_off wins
    unsigned m = 0;
    for (unsigned k = 0; k < n; ++k)
    {
        Weapon &w = g_weapons[order[k]];
        if (ListedOff(w))
            w.refusal = "turned off by weapons_off";
        else
            order[m++] = order[k];
    }
    for (unsigned i = 0; i < g_weaponCount; ++i)
        if (ListedOff(g_weapons[i]))
            g_weapons[i].refusal = "turned off by weapons_off";
    // slots
    wp::SlotRequest requests[MAX_WEAPONS];
    for (unsigned k = 0; k < m; ++k)
    {
        requests[k].base = g_weapons[order[k]].e.base;
        requests[k].category = g_weapons[order[k]].e.category;
        requests[k].slot = -1;
    }
    if (wp::AssignSlots(g_state, g_stateCount, ASSUMED_ROOM, requests, m, InstalledTest()))
        g_stateChanged = true;
    for (unsigned k = 0; k < m; ++k)
    {
        Weapon &w = g_weapons[order[k]];
        if (requests[k].slot < 0)
        {
            w.refusal = "no player data slot: all 12 are held by installed weapons or by removed weapons a saved "
                        "class may still use (see weapon_packs.txt)";
            continue;
        }
        w.slot = requests[k].slot;
        Pack &p = g_packs[w.pack];
        if (!p.load)
        {
            if (g_loadCount >= MAX_PACKS)
            {
                w.refusal = "its pack would be the 9th pack zone (at most 8 packs load)";
                continue;
            }
            p.load = true;
            _snprintf_s(p.zone, sizeof(p.zone), _TRUNCATE, "cxwpack%u", g_loadCount + 1);
            g_loadOrder[g_loadCount++] = w.pack;
        }
        w.state = WEAPON_PENDING;
        w.refusal = nullptr;
    }
    // the active set and what is left out
    unsigned active = 0;
    for (unsigned i = 0; i < g_weaponCount; ++i)
        active += g_weapons[i].state == WEAPON_PENDING ? 1u : 0u;
    Log("active set: %u of %u installed weapon(s) in %u pack zone(s)%s", active, g_weaponCount, g_loadCount,
        onCount ? " (weapons_on)" : " (all installed)");
    for (unsigned i = 0; i < g_weaponCount; ++i)
    {
        const Weapon &w = g_weapons[i];
        if (w.state == WEAPON_PENDING)
            Log("  on: %s/%s (%s), player data slot %d", g_packs[w.pack].folder, w.e.name, w.e.category, w.slot);
        else
            Log("  left out: %s/%s: %s", g_packs[w.pack].folder, w.e.name, w.refusal ? w.refusal : "not chosen");
    }
    for (unsigned i = 0; i < g_packCount; ++i)
        if (!g_packs[i].load)
            Log("pack %s: no active weapon; its mod.ff is not loaded", g_packs[i].folder);
        else
        {
            unsigned idle = 0;
            for (unsigned k = g_packs[i].first; k < g_packs[i].first + g_packs[i].count; ++k)
                idle += g_weapons[k].state == WEAPON_INACTIVE ? 1u : 0u;
            if (idle)
                Log("pack %s: zone %s loads whole: %u weapon(s) not active still take memory and materials",
                    g_packs[i].folder, g_packs[i].zone, idle);
        }
}

void ReadPacks()
{
    // Folder names in name order (the folder listing has no order of its own).
    static char names[MAX_FOLDERS][64]; // constructor only
    unsigned n = 0;
    WIN32_FIND_DATAA data;
    char pattern[PATH_CAPACITY];
    _snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*", PACK_DIR);
    HANDLE search = FindFirstFileA(pattern, &data);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || data.cFileName[0] == '.')
            continue;
        if (std::strlen(data.cFileName) >= sizeof(names[0]) || std::strchr(data.cFileName, '/'))
            continue;
        if (n < MAX_FOLDERS)
            Copy(names[n++], sizeof(names[0]), data.cFileName);
        else
            Log("pack %s left out: at most %u pack folders are read", data.cFileName, MAX_FOLDERS);
    } while (FindNextFileA(search, &data));
    FindClose(search);
    for (unsigned i = 1; i < n; ++i)
        for (unsigned k = i; k > 0 && _stricmp(names[k - 1], names[k]) > 0; --k)
        {
            char t[64];
            Copy(t, sizeof(t), names[k]);
            Copy(names[k], sizeof(names[k]), names[k - 1]);
            Copy(names[k - 1], sizeof(names[k - 1]), t);
        }
    for (unsigned i = 0; i < n; ++i)
        ReadPack(names[i]);
    ChooseActive();
}

// ---- tables and enum (frame thread) ----

const char *CellText(const StringTableAsset *t, int row, int column)
{
    if (!t || !t->values || row < 0 || row >= t->rowCount || column < 0 || column >= t->columnCount)
        return EMPTY;
    const char *s = t->values[row * t->columnCount + column].text;
    return s ? s : EMPTY;
}

int FindRow(const StringTableAsset *t, int column, const char *value)
{
    for (int r = 0; t && r < t->rowCount; ++r)
        if (SameNoCase(CellText(t, r, column), value))
            return r;
    return -1;
}

bool IsWeaponRow(const StringTableAsset *t, int row)
{
    return std::strncmp(CellText(t, row, 2), "weapon_", 7) == 0;
}

// The weapon enum of the player data def (the enum the array weaponXP is indexed by), or null.
SdEnum *WeaponEnum(SdDefSet *set)
{
    if (!set || !set->defCount || !Valid(set->defs, sizeof(SdDef)))
        return nullptr;
    SdDef *def = &set->defs[0];
    if (def->rootType.category != 5 || def->rootType.index < 0 || def->rootType.index >= def->structCount ||
        !def->structs || !def->enums || !def->enumedArrays)
        return nullptr;
    const SdStruct &root = def->structs[def->rootType.index];
    for (int i = 0; i < root.propertyCount && root.properties; ++i)
    {
        const SdProperty &p = root.properties[i];
        if (!p.name || std::strcmp(p.name, XP_PROPERTY) != 0 || p.type.category != 7 || p.type.index < 0 ||
            p.type.index >= def->enumedArrayCount)
            continue;
        const int e = def->enumedArrays[p.type.index].enumIndex;
        return e >= 0 && e < def->enumCount ? &def->enums[e] : nullptr;
    }
    return nullptr;
}

// The root arrays of class structs c whose setup array (property setups, indexed array setupArray) holds structs s
// with the weapon field: the byte offsets the class check reads. The weapon value is 16 bits (checked: the next
// field of s starts 2 bytes later, or s ends there).
void FindClassArrays(const SdDef *def, int s, int c, const SdProperty &setups, int setupArray)
{
    const SdStruct &ss = def->structs[s];
    int weaponOffset = -1;
    for (int k = 0; k < ss.propertyCount; ++k)
        if (ss.properties[k].type.category == 4 && ValidString(ss.properties[k].name) &&
            std::strcmp(ss.properties[k].name, g_weaponField) == 0)
            weaponOffset = static_cast<int>(ss.properties[k].offset);
    if (weaponOffset < 0)
        return;
    unsigned next = static_cast<unsigned>(ss.size);
    for (int k = 0; k < ss.propertyCount; ++k)
        if (ss.properties[k].type.category != 2 && ss.properties[k].offset > static_cast<unsigned>(weaponOffset) &&
            ss.properties[k].offset < next)
            next = ss.properties[k].offset;
    if (next < static_cast<unsigned>(weaponOffset) + 2u)
        return;
    const SdIndexedArray &sa = def->indexedArrays[setupArray];
    const SdStruct &root = def->structs[def->rootType.index];
    for (int k = 0; k < root.propertyCount && g_classArrayCount < ARRAYSIZE(g_classArrays); ++k)
    {
        const SdType &t = root.properties[k].type;
        if (t.category != 6 || t.index < 0 || t.index >= def->indexedArrayCount)
            continue;
        const SdIndexedArray &ca = def->indexedArrays[t.index];
        if (ca.elementType.category != 5 || ca.elementType.index != c)
            continue;
        ClassArray &a = g_classArrays[g_classArrayCount++];
        a.offset = root.properties[k].offset;
        a.count = static_cast<unsigned>(ca.arraySize);
        a.stride = ca.elementSize;
        a.setupOffset = setups.offset;
        a.setupCount = static_cast<unsigned>(sa.arraySize);
        a.setupStride = sa.elementSize;
        a.weaponOffset = static_cast<unsigned>(weaponOffset);
    }
    g_playerDef = def;
}

// The class fields (g_weaponField, g_setupField) from the def: a struct property typed by the weapon enum, and the
// indexed array property whose elements are that struct.
void FindClassFields(SdDefSet *set, const SdEnum *e)
{
    if (g_setupField[0] || !set || !Valid(set->defs, sizeof(SdDef)))
        return;
    const SdDef *def = &set->defs[0];
    const int enumIndex = static_cast<int>(e - def->enums);
    for (int s = 0; s < def->structCount && !g_setupField[0]; ++s)
    {
        const SdStruct &st = def->structs[s];
        const char *field = nullptr;
        for (int k = 0; k < st.propertyCount && !field; ++k)
            if (st.properties[k].type.category == 4 && st.properties[k].type.index == enumIndex &&
                ValidString(st.properties[k].name))
                field = st.properties[k].name;
        if (!field)
            continue;
        for (int c = 0; c < def->structCount && !g_setupField[0]; ++c)
        {
            const SdStruct &cs = def->structs[c];
            for (int k = 0; k < cs.propertyCount; ++k)
            {
                const SdType &t = cs.properties[k].type;
                if (t.category != 6 || t.index < 0 || t.index >= def->indexedArrayCount)
                    continue;
                const SdType &el = def->indexedArrays[t.index].elementType;
                if (el.category == 5 && el.index == s && ValidString(cs.properties[k].name))
                {
                    Copy(g_weaponField, sizeof(g_weaponField), field);
                    Copy(g_setupField, sizeof(g_setupField), cs.properties[k].name);
                    FindClassArrays(def, s, c, cs.properties[k], t.index);
                    break;
                }
            }
        }
    }
    if (g_setupField[0])
        Log("class weapon field: %s ... %s (the lists that write it are the Create-a-Class weapon lists)", g_setupField,
            g_weaponField);
}

// The stock entries of the enum (those the copy was built on, when the copy is in place).
void EnumStock(const SdEnum *e, const format::EnumEntry *&entries, int &count)
{
    if (e->entries == g_enumEntries)
    {
        entries = g_enumStock;
        count = g_enumStockCount;
    }
    else
    {
        entries = e->entries;
        count = e->entryCount;
    }
}

// The statsTable as the game had it (the copy's base when the copy is in place).
StringTableAsset StatsStock(const StringTableAsset *t)
{
    StringTableAsset s = *t;
    if (t->values == g_statsCells && g_statsCells)
    {
        s.values = g_statsStock;
        s.rowCount = g_statsStockRows;
    }
    return s;
}

StringTableAsset UnlockStock(const StringTableAsset *t)
{
    StringTableAsset s = *t;
    if (t->values == g_unlockCells && g_unlockCells)
    {
        s.values = g_unlockStock;
        s.rowCount = g_unlockStockRows;
    }
    return s;
}

// The weapon a class falls back to for a category: the first statsTable weapon of that category that is a stock enum
// entry and unlocked from the start, else the first that is an enum entry.
const char *CategoryFallback(const StringTableAsset &stats, const StringTableAsset &unlocks, const char *category,
                             const format::EnumEntry *entries, int count)
{
    const char *any = nullptr;
    for (int r = 0; r < stats.rowCount; ++r)
    {
        if (!SameNoCase(CellText(&stats, r, 2), category))
            continue;
        const char *name = CellText(&stats, r, 4);
        const int at = format::FindEnumString(entries, count, name);
        if (at < 0)
            continue;
        if (!any)
            any = entries[at].string;
        const int u = FindRow(&unlocks, 0, name);
        if (u >= 0 && std::strcmp(CellText(&unlocks, u, 2), "0") == 0)
            return entries[at].string;
    }
    return any;
}

// The code the stats guard hooks: each routine's first words (TU24).
struct CodeCheck
{
    uint32_t address;
    uint32_t words[6];
};
const CodeCheck GUARD_CODE[] = {
    // the script get of a structured data value (getplayerdata, getmatchdata): def, buffer, function name
    {0x82251858, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF70, 0x7CBE2B78}},
    // the script set (setplayerdata, setmatchdata): def, buffer, flags, function name
    {0x82251950, {0x7D8802A6, 0x48306981, 0x9421FF60, 0x7CDB3378, 0x7C9F2378, 0x7CBE2B78}},
    // Scr_GetNumParam: scrVmPub 0x83452C00, outparamcount +0x18
    {0x822BFA70, {0x3D608345, 0x394B2C00, 0x806A0018, 0x4E800020, 0x7D8802A6, 0x9181FFF8}},
};

bool GuardCodeMatches()
{
    for (unsigned i = 0; i < ARRAYSIZE(GUARD_CODE); ++i)
    {
        const uint32_t *code = reinterpret_cast<const uint32_t *>(GUARD_CODE[i].address);
        if (!MmIsAddressValid(const_cast<uint32_t *>(code)) ||
            std::memcmp(code, GUARD_CODE[i].words, sizeof(GUARD_CODE[i].words)) != 0)
            return false;
    }
    return true;
}

// Decides each weapon once the pack zones are loaded: added (gets a slot) or refused, and why.
bool Decide(OverrideFindAsset find, void *user, bool zonesSettled, const StringTableAsset *stats,
            const StringTableAsset *unlocks, SdEnum *e)
{
    // Every weapon asset must be loaded (or the zones settled without it).
    for (unsigned i = 0; i < g_weaponCount; ++i)
    {
        Weapon &w = g_weapons[i];
        if (w.state != WEAPON_PENDING)
            continue;
        const char *const *asset = static_cast<const char *const *>(find(user, TYPE_WEAPON, w.e.name));
        const bool loaded = asset && ValidString(*asset) && SameNoCase(*asset, w.e.name);
        if (!loaded && !zonesSettled)
            return false;
        if (!loaded)
        {
            w.state = WEAPON_REFUSED;
            w.refusal = g_packs[w.pack].memoryRefusal
                            ? g_packs[w.pack].memoryRefusal
                            : "the weapon is not in the pack's mod.ff (or the zone did not load)";
        }
    }
    const StringTableAsset s = StatsStock(stats), u = UnlockStock(unlocks);
    const format::EnumEntry *entries = nullptr;
    int count = 0;
    EnumStock(e, entries, count);
    const bool guard = GuardCodeMatches();
    const int room = e->reservedEntryCount - count;
    // attachmentTable column 4: the names statsTable columns 11..21 hold
    const StringTableAsset *attachments =
        static_cast<const StringTableAsset *>(find(user, TYPE_STRINGTABLE, ATTACHMENT_TABLE));
    if (attachments && (!SameNoCase(attachments->name, ATTACHMENT_TABLE) || !attachments->values ||
                        attachments->columnCount < 5))
        attachments = nullptr;
    static char attachmentRefusal[MAX_WEAPONS][96];
    int rows = 0;
    for (unsigned i = 0; i < g_weaponCount; ++i)
    {
        Weapon &w = g_weapons[i];
        if (w.state != WEAPON_PENDING)
            continue;
        const char *refusal = nullptr;
        if (!guard)
            refusal = "the stats guard's code check failed (not the TU24 title); no pack weapon is added";
        else if (FindRow(&s, 4, w.e.base) >= 0 || format::FindEnumString(entries, count, w.e.base) >= 0 ||
                 FindRow(&u, 0, w.e.base) >= 0)
            refusal = "the game already has a weapon of that name";
        else
        {
            bool known = false;
            for (int r = 0; r < s.rowCount && !known; ++r)
                known = SameNoCase(CellText(&s, r, 2), w.e.category);
            if (!known)
                refusal = "the category is not a statsTable class";
        }
        for (unsigned k = 0; !refusal && k < w.e.attachmentCount; ++k)
            if (!attachments || FindRow(attachments, 4, w.e.attachments[k]) < 0)
            {
                _snprintf_s(attachmentRefusal[i % MAX_WEAPONS], sizeof(attachmentRefusal[0]), _TRUNCATE,
                            "attachment %s is not in mp/attachmentTable.csv (column 4)", w.e.attachments[k]);
                refusal = attachmentRefusal[i % MAX_WEAPONS];
            }
        if (!refusal && s.rowCount + rows > STATS_LAST_ROW)
            refusal = "the statsTable is full (the game's weapon list reads rows 0 to 149)";
        if (!refusal && u.rowCount + rows + 1 > UNLOCK_MAX_ROWS)
            refusal = "the unlock table is full (2560 rows)";
        const int slot = w.slot;
        if (!refusal && g_packs[w.pack].memoryRefusal)
            refusal = g_packs[w.pack].memoryRefusal;
        if (!refusal && (slot < 0 || slot >= room))
            refusal = "its slot is past the player data reserve";
        if (refusal)
        {
            w.state = WEAPON_REFUSED;
            w.refusal = refusal;
            continue;
        }
        w.state = WEAPON_ADDED;
        w.slot = slot;
        ++rows;
        ++g_added;
    }
    // Per pack: what was added and refused.
    for (unsigned p = 0; p < g_packCount; ++p)
    {
        unsigned added = 0;
        for (unsigned i = g_packs[p].first; i < g_packs[p].first + g_packs[p].count; ++i)
        {
            const Weapon &w = g_weapons[i];
            if (w.state == WEAPON_INACTIVE)
                continue;
            if (w.state == WEAPON_ADDED)
            {
                ++added;
                Log("pack %s: %s added: %s, %s, picture %s, player data slot %d (index %d), %u attachment(s)",
                    g_packs[p].folder, w.e.name, w.e.category, w.e.display, w.e.image, w.slot, count + w.slot,
                    w.e.attachmentCount);
            }
            else
                Log("pack %s: %s refused: %s", g_packs[p].folder, w.e.name, w.refusal ? w.refusal : "unknown");
        }
        if (added)
            Log("pack %s: per-weapon stats are off for its %u weapon(s): player data and match data weaponStats "
                "writes for them are skipped (saved stats are not touched)",
                g_packs[p].folder, added);
    }
    if (g_stateChanged)
        WriteState();
    g_stateChanged = false;
    return true;
}

format::Cell MakeCell(const char *text)
{
    format::Cell c;
    c.text = text ? text : EMPTY;
    c.hash = format::CellHash(c.text);
    return c;
}

// The pack rows on top of the statsTable the game has (a mod's table included).
void ApplyStats(StringTableAsset *t)
{
    if (!t || !t->values || t->values == g_statsCells || t->columnCount < 27 || t->rowCount <= 0)
        return;
    const int columns = t->columnCount;
    const int stock = t->rowCount;
    int id = 3000;
    for (int r = 0; r < stock; ++r)
        id = (std::max)(id, std::atoi(CellText(t, r, 1)));
    format::Cell *cells = static_cast<format::Cell *>(malloc(sizeof(format::Cell) * (stock + g_added) * columns));
    if (!cells)
    {
        Log("statsTable: no memory for the pack rows");
        return;
    }
    std::memcpy(cells, t->values, sizeof(format::Cell) * stock * columns);
    int row = stock;
    for (unsigned i = 0; i < g_weaponCount; ++i)
    {
        Weapon &w = g_weapons[i];
        if (w.state != WEAPON_ADDED)
            continue;
        // columns 8 and 9 (and the stat bars when weapons.json has none) from the category's first stock row
        int like = -1;
        for (int r = 0; r < stock && like < 0; ++r)
            if (SameNoCase(CellText(t, r, 2), w.e.category))
                like = r;
        _snprintf_s(w.rowIndex, sizeof(w.rowIndex), _TRUNCATE, "%d", row);
        _snprintf_s(w.rowId, sizeof(w.rowId), _TRUNCATE, "%d", ++id);
        format::Cell *c = cells + row * columns;
        for (int k = 0; k < columns; ++k)
            c[k] = MakeCell(EMPTY);
        c[0] = MakeCell(w.rowIndex);
        c[1] = MakeCell(w.rowId);
        c[2] = MakeCell(w.e.category);
        c[3] = MakeCell(w.e.display);
        c[4] = MakeCell(w.e.base);
        c[6] = MakeCell(w.e.image);
        c[7] = MakeCell(w.e.description[0] ? w.e.description : CellText(t, like, 7));
        c[8] = MakeCell(CellText(t, like, 8));
        c[9] = MakeCell(CellText(t, like, 9));
        // columns 11..21: the Create-a-Class attachments (column 10 stays empty, as in every stock row)
        for (unsigned k = 0; k < w.e.attachmentCount && 11 + k <= 21; ++k)
            c[11 + k] = MakeCell(w.e.attachments[k]);
        for (unsigned k = 0; k < wp::STAT_COUNT; ++k)
        {
            if (w.e.hasStats)
            {
                _snprintf_s(w.stat[k], sizeof(w.stat[k]), _TRUNCATE, "%d", w.e.stats[k]);
                c[22 + k] = MakeCell(w.stat[k]);
            }
            else
                c[22 + k] = MakeCell(CellText(t, like, 22 + static_cast<int>(k)));
        }
        ++row;
    }
    g_statsTable = t;
    g_statsStock = t->values;
    g_statsStockRows = stock;
    g_statsCells = cells; // left allocated: a table the game may still read never points at freed memory
    t->values = cells;
    __sync();
    t->rowCount = row;
    Log("statsTable: %d pack row(s) added (%d rows; the table copy takes %u KB of the title heap, %u title pages "
        "free)",
        row - stock, row, static_cast<unsigned>(sizeof(format::Cell) * (stock + g_added) * columns / 1024),
        TitlePagesFree());
}

void ApplyUnlocks(StringTableAsset *t)
{
    if (!t || !t->values || t->values == g_unlockCells || t->columnCount < 3 || t->rowCount <= 0)
        return;
    const int columns = t->columnCount;
    const int stock = t->rowCount;
    format::Cell *cells = static_cast<format::Cell *>(malloc(sizeof(format::Cell) * (stock + g_added) * columns));
    if (!cells)
    {
        Log("unlock table: no memory for the pack rows");
        return;
    }
    std::memcpy(cells, t->values, sizeof(format::Cell) * stock * columns);
    int row = stock;
    for (unsigned i = 0; i < g_weaponCount; ++i)
    {
        const Weapon &w = g_weapons[i];
        if (w.state != WEAPON_ADDED || row >= UNLOCK_MAX_ROWS)
            continue;
        format::Cell *c = cells + row * columns;
        for (int k = 0; k < columns; ++k)
            c[k] = MakeCell(EMPTY);
        c[0] = MakeCell(w.e.base);
        c[1] = MakeCell(WEAPON_KIND);
        c[2] = MakeCell(RANK_ZERO);
        ++row;
    }
    g_unlockTable = t;
    g_unlockStock = t->values;
    g_unlockStockRows = stock;
    g_unlockCells = cells;
    t->values = cells;
    __sync();
    t->rowCount = row;
    Log("unlock table: %d pack row(s) added at rank 0 (%d rows; the table copy takes %u KB of the title heap, %u "
        "title pages free)",
        row - stock, row, static_cast<unsigned>(sizeof(format::Cell) * (stock + g_added) * columns / 1024),
        TitlePagesFree());
}

// The weapon enum with every recorded slot: an added weapon by its name, a slot whose pack is missing, off or refused
// by its category's fallback weapon (so a class saved with it stays loadable).
void ApplyEnum(SdEnum *e, const StringTableAsset *stats, const StringTableAsset *unlocks)
{
    if (!e || !e->entries || e->entries == g_enumEntries || !g_stateCount)
        return;
    const format::EnumEntry *entries = e->entries;
    const int count = e->entryCount;
    const StringTableAsset s = StatsStock(stats), u = UnlockStock(unlocks);
    unsigned fallbacks = 0;
    for (unsigned k = 0; k < g_stateCount; ++k)
    {
        g_slotNames[k] = nullptr;
        for (unsigned i = 0; i < g_weaponCount; ++i)
            if (g_weapons[i].state == WEAPON_ADDED && g_weapons[i].slot == static_cast<int>(k))
                g_slotNames[k] = g_weapons[i].e.base;
        if (g_slotNames[k])
            continue;
        const char *fallback =
            g_state[k].used ? CategoryFallback(s, u, g_state[k].category, entries, count) : nullptr;
        for (int i = 0; !fallback && i < count; ++i)
            if (entries[i].index == 0)
                fallback = entries[i].string; // a gap in the record, or no weapon of that category: entry 0 ("none")
        Copy(g_fallbackNames[k], sizeof(g_fallbackNames[k]), fallback);
        g_slotNames[k] = g_fallbackNames[k];
        ++fallbacks;
        Log("player data slot %u (%s): its pack is not loaded; a class with it falls back to %s", k,
            g_state[k].used ? g_state[k].base : "unused", fallback);
    }
    const int n = wp::BuildWeaponEnum(entries, count, e->reservedEntryCount, g_slotNames, g_stateCount, g_enumEntries,
                                      ENUM_CAPACITY);
    if (!n)
    {
        Log("player data weapon enum: not changed (%d of %d entries, %u slot(s): not in the game's form or over the "
            "reserve)",
            count, e->reservedEntryCount, g_stateCount);
        return;
    }
    g_enum = e;
    g_enumStock = e->entries;
    g_enumStockCount = count;
    e->entries = g_enumEntries;
    __sync();
    e->entryCount = n;
    Log("player data weapon enum: %u slot(s) added as indices %d to %d (%u fallback), %d of %d entries", g_stateCount,
        count, count + static_cast<int>(g_stateCount) - 1, fallbacks, n, e->reservedEntryCount);
}

// ---- stats guard ----

struct ScrValue
{
    uint32_t u;
    int type; // 2 string, 5 float, 6 integer
};
ScrValue *const *const SCR_TOP = reinterpret_cast<ScrValue *const *>(0x83452C10);
const unsigned *const SCR_PARAMS = reinterpret_cast<const unsigned *>(0x83452C18);

typedef void (*SdGet_t)(const SdDef *def, void *buffer, const char *function);
typedef void (*SdSet_t)(const SdDef *def, void *buffer, int flags, const char *function);
Detour g_getDetour, g_setDetour;
bool g_guardInstalled = false;
unsigned g_blockedLines = 0;

bool IsPackWeapon(const char *s)
{
    for (unsigned i = 0; s && i < g_weaponCount; ++i)
        if (g_weapons[i].state == WEAPON_ADDED &&
            (_stricmp(g_weapons[i].e.base, s) == 0 || _stricmp(g_weapons[i].e.name, s) == 0))
            return true;
    return false;
}

const char *ParamString(unsigned i)
{
    const ScrValue *top = *SCR_TOP;
    if (i >= *SCR_PARAMS || !top || top[-static_cast<int>(i)].type != 2)
        return nullptr;
    return Scr_GetString(i);
}

bool ParamIsInt(unsigned i)
{
    const ScrValue *top = *SCR_TOP;
    return i < *SCR_PARAMS && top && top[-static_cast<int>(i)].type == 6;
}

// Walks a script's structured data path (the parameters) over def. True when a pack weapon name is looked up in an
// enum that does not have it (an array indexed by such an enum, or an enum value set); leaf gets the leaf's type.
bool PackNameMissing(const SdDef *def, bool set, int &leaf, const char *&name)
{
    leaf = 0;
    name = nullptr;
    if (!def || !g_added)
        return false;
    const unsigned params = *SCR_PARAMS;
    const unsigned path = set ? (params ? params - 1 : 0) : params;
    SdType type = def->rootType;
    bool missing = false;
    for (unsigned i = 0; i < path; ++i)
    {
        if (type.category == 5)
        {
            const char *field = ParamString(i);
            if (!field || type.index < 0 || type.index >= def->structCount)
                return false;
            const SdStruct &st = def->structs[type.index];
            bool found = false;
            for (int k = 0; k < st.propertyCount && !found; ++k)
                if (st.properties[k].name && std::strcmp(st.properties[k].name, field) == 0)
                {
                    type = st.properties[k].type;
                    found = true;
                }
            if (!found)
                return false;
        }
        else if (type.category == 6)
        {
            if (!ParamIsInt(i) || type.index < 0 || type.index >= def->indexedArrayCount)
                return false;
            type = def->indexedArrays[type.index].elementType;
        }
        else if (type.category == 7)
        {
            if (type.index < 0 || type.index >= def->enumedArrayCount)
                return false;
            const SdEnumedArray &a = def->enumedArrays[type.index];
            const char *key = ParamString(i);
            if (key && a.enumIndex >= 0 && a.enumIndex < def->enumCount)
            {
                const SdEnum &en = def->enums[a.enumIndex];
                if (format::FindEnumString(en.entries, en.entryCount, key) < 0)
                {
                    if (!IsPackWeapon(key))
                        return false;
                    missing = true;
                    name = key;
                }
            }
            else if (!ParamIsInt(i))
                return false;
            type = a.elementType;
        }
        else
            return false;
    }
    leaf = type.category;
    if (set && !missing && type.category == 4 && type.index >= 0 && type.index < def->enumCount)
    {
        const char *value = ParamString(path);
        const SdEnum &en = def->enums[type.index];
        if (value && format::FindEnumString(en.entries, en.entryCount, value) < 0 && IsPackWeapon(value))
        {
            missing = true;
            name = value;
        }
    }
    return missing;
}

void NoteBlocked(const char *function, const char *name)
{
    if (g_blockedLines >= 8)
        return;
    ++g_blockedLines;
    Log("%s for pack weapon %s skipped: not in that data's weapon list (per-weapon stats are off for pack weapons)",
        function ? function : "structured data", name ? name : "?");
}

// The class check: the first time a match's script reads the player data of the local, non-bot player (the host's
// own profile), every saved class's weapons are read, and each slot whose weapon is no longer installed is marked
// clear when no class uses it (and not clear when one does). Only a clear slot may go to another weapon at a later
// launch, so a saved class never turns into another gun. Server thread, inside the game's getplayerdata; reads only.
struct DataBuffer
{
    const unsigned char *data;
    int size;
};

bool LocalPlayerData(const unsigned char *data)
{
    const uint32_t base = *reinterpret_cast<const uint32_t *>(0x836C6310); // svs.clients
    const int clients = *reinterpret_cast<const int *>(0x836C630C);
    const uint32_t at = reinterpret_cast<uint32_t>(data);
    if (!base || at < base + 0x31CE9u || clients <= 0 || clients > 18)
        return false;
    const uint32_t offset = at - base - 0x31CE9u;
    if (offset % sizeof(client_t) || offset / sizeof(client_t) >= static_cast<uint32_t>(clients))
        return false;
    const client_t *c = reinterpret_cast<const client_t *>(base + offset);
    return !c->bIsTestClient && c->header.netchan.remoteAddress.type == NA_LOOPBACK;
}

void CheckClasses(const SdDef *def, const void *buffer)
{
    if (!g_scanWanted || g_scanDone || def != g_playerDef || !g_classArrayCount || !g_enumStockCount)
        return;
    const DataBuffer *b = static_cast<const DataBuffer *>(buffer);
    if (!Valid(b, sizeof(DataBuffer)) || !b->data || b->size <= 0 || !LocalPlayerData(b->data) ||
        !MmIsAddressValid(const_cast<unsigned char *>(b->data)) ||
        !MmIsAddressValid(const_cast<unsigned char *>(b->data + b->size - 1)))
        return;
    if (InterlockedExchange(&g_scanDone, 1))
        return;
    bool referenced[wp::MAX_SLOTS] = {};
    unsigned classes = 0;
    for (unsigned a = 0; a < g_classArrayCount; ++a)
    {
        const ClassArray &ca = g_classArrays[a];
        for (unsigned i = 0; i < ca.count; ++i)
            for (unsigned j = 0; j < ca.setupCount; ++j)
            {
                const unsigned at = ca.offset + i * ca.stride + ca.setupOffset + j * ca.setupStride + ca.weaponOffset;
                if (at + 2u > static_cast<unsigned>(b->size))
                    continue;
                const unsigned value = (static_cast<unsigned>(b->data[at]) << 8) | b->data[at + 1];
                const int slot = static_cast<int>(value) - g_enumStockCount;
                if (slot >= 0 && slot < static_cast<int>(wp::MAX_SLOTS))
                    referenced[slot] = true;
            }
        classes += ca.count;
    }
    const bool changed = wp::MarkClear(g_state, g_stateCount, referenced, InstalledTest());
    for (unsigned k = 0; k < g_stateCount; ++k)
        if (g_state[k].used && !Installed(g_state[k].base))
            Log("class check (%u classes of the local profile): slot %u (%s, not installed) is %s", classes, k,
                g_state[k].base, referenced[k] ? "used by a saved class: kept, the class falls back"
                                               : "used by no saved class: clear, another weapon may take it");
    if (changed)
        InterlockedExchange(&g_scanChanged, 1);
}

void SdGet_Hook(const SdDef *def, void *buffer, const char *function)
{
    CheckClasses(def, buffer);
    int leaf = 0;
    const char *name = nullptr;
    if (PackNameMissing(def, false, leaf, name))
    {
        NoteBlocked(function, name);
        if (leaf == 8)
            reinterpret_cast<void (*)(float)>(0x822BFAF0)(0.0f);
        else if (leaf == 3 || leaf == 4)
            Scr_AddString(const_cast<char *>(EMPTY));
        else
            Scr_AddInt(0);
        return;
    }
    g_getDetour.GetOriginal<SdGet_t>()(def, buffer, function);
}

void SdSet_Hook(const SdDef *def, void *buffer, int flags, const char *function)
{
    CheckClasses(def, buffer);
    int leaf = 0;
    const char *name = nullptr;
    if (PackNameMissing(def, true, leaf, name))
    {
        NoteBlocked(function, name);
        return;
    }
    g_setDetour.GetOriginal<SdSet_t>()(def, buffer, flags, function);
}

void InstallGuard()
{
    if (g_guardInstalled || (!g_added && !g_scanWanted) || !GuardCodeMatches())
        return;
    g_getDetour = Detour(reinterpret_cast<void *>(GUARD_CODE[0].address), SdGet_Hook);
    g_getDetour.Install();
    g_setDetour = Detour(reinterpret_cast<void *>(GUARD_CODE[1].address), SdSet_Hook);
    g_setDetour.Install();
    g_guardInstalled = true;
    Log("stats guard on: getplayerdata, setplayerdata, getmatchdata and setmatchdata skip pack weapon names their data "
        "has no entry for");
}

// ---- Create-a-Class lists (frame thread) ----

// Menu layouts (TU24, as OAT's IW5 Xenon menu reader: menuDef 188 bytes, itemDef 468, Statement 80, entry 12).
const uint32_t UI_CONTEXT = 0x836E5AF8;
const uint32_t UI_MENUS = UI_CONTEXT + 0x34;
const uint32_t UI_MENU_COUNT = UI_CONTEXT + 0xA34;
const unsigned UI_MENU_CAP = 640;
const unsigned MENU_ITEM_COUNT = 180, MENU_ITEMS = 184, MENU_NAME = 4;
const unsigned ITEM_BYTES = 468;
const unsigned ITEM_TYPE = 256, ITEM_TEXT = 300, ITEM_EVENT_FIRST = 312, ITEM_EVENT_LAST = 344, ITEM_DVAR = 348,
               ITEM_DVAR_TEST = 352, ITEM_ON_KEY = 356, ITEM_ENABLE_DVAR = 360, ITEM_LOCAL_VAR = 364,
               ITEM_FLOAT_COUNT = 400, ITEM_FLOATS = 404, ITEM_VISIBLE = 408, ITEM_DISABLED = 412, ITEM_TEXT_EXP = 416,
               ITEM_MATERIAL_EXP = 420, ITEM_ALIGN_Y_EXP = 464;

struct ExprEntry
{
    int type;  // 0 operator, 1 operand
    int sub;   // operand: data type (0 int, 1 float, 2 string, 3 function); operator: its number
    uint32_t value;
};
struct Statement
{
    int numEntries;
    ExprEntry *entries;
    void *supportingData;
    int flags;
    int playerDataKey[4];
    int lastExecuteTime[4];
    int lastResult[8];
};
static_assert(sizeof(Statement) == 80, "TU24 Statement_s size");
struct EventHandler
{
    void *data;
    unsigned char type; // 0 script, 1 if, 2 else, 3..6 set local var
    unsigned char pad[3];
};
struct EventSet
{
    int count;
    EventHandler **handlers;
};
struct Conditional
{
    EventSet *set;
    Statement *expression;
};
struct LocalVar
{
    const char *name;
    Statement *expression;
};
struct KeyHandler
{
    int key;
    EventSet *action;
    KeyHandler *next;
};
struct FloatExpression
{
    int target;
    Statement *expression;
};

// Title memory, as MmQueryStatistics gives it (4 KB pages).
struct TitleMemory
{
    DWORD length, totalPhysicalPages, kernelPages, titleAvailablePages, titleTotalVirtualBytes,
        titleReservedVirtualBytes, titlePhysicalPages, titlePoolPages, titleStackPages, titleImagePages, titleHeapPages,
        titleVirtualPages, titlePageTablePages, titleCachePages;
    DWORD systemAvailablePages, systemTotalVirtualBytes, systemReservedVirtualBytes, systemPhysicalPages,
        systemPoolPages, systemStackPages, systemImagePages, systemHeapPages, systemVirtualPages, systemPageTablePages,
        systemCachePages, highestPhysicalPage;
};
extern "C" NTSYSAPI NTSTATUS NTAPI MmQueryStatistics(TitleMemory *);

unsigned TitlePagesFree()
{
    TitleMemory m = {};
    m.length = sizeof(m);
    return NT_SUCCESS(MmQueryStatistics(&m)) ? static_cast<unsigned>(m.titleAvailablePages) : 0u;
}

// The memory for filled slots: blocks taken from the title heap only when a pack weapon is listed, kept until the
// menus they were written into are gone (the frontend menus are loaded again after a match). Build01 took 64 KB
// blocks up to 1 MB with no look at the title memory. The frontend has about 126 free 4 KB title pages (launch 4 a3,
// no packs: 125 and 108 at the match transitions). Build01 left 30 and then 12 (its table copies, about 190 KB, and
// four 64 KB slot blocks; the fifth block was refused by the heap, logged as the 1 MB cap), and the Private Match
// class editor then froze. So a block is taken only while TITLE_FLOOR_PAGES (256 KB, five times the 12 pages build01
// ran matches on) stay free after it, and the copies are capped at ARENA_BLOCKS blocks.
const unsigned ARENA_BLOCK = 16 * 1024;
const unsigned ARENA_BLOCKS = 16; // 256 KB at most
const unsigned TITLE_FLOOR_PAGES = 64;
char *g_blocks[ARENA_BLOCKS];
unsigned g_blockCount = 0, g_blockUsed = 0, g_blocksTaken = 0;
unsigned g_arenaBytes = 0; // bytes handed out (rounded to 8), for the per-copy figure
const char *g_allocWhy = nullptr;
unsigned g_allocPages = 0;

struct ArenaMark
{
    unsigned block, used, bytes;
};
ArenaMark Mark()
{
    ArenaMark m = {g_blockCount, g_blockUsed, g_arenaBytes};
    return m;
}
void Rewind(const ArenaMark &m)
{
    g_blockCount = m.block;
    g_blockUsed = m.used;
    g_arenaBytes = m.bytes;
}
void *Alloc(size_t bytes)
{
    bytes = (bytes + 7u) & ~static_cast<size_t>(7u);
    if (bytes > ARENA_BLOCK)
    {
        g_allocWhy = "a piece of the slot is larger than a 16 KB block";
        return nullptr;
    }
    if (!g_blockCount || g_blockUsed + bytes > ARENA_BLOCK)
    {
        if (g_blockCount >= ARENA_BLOCKS)
        {
            g_allocWhy = "the slot memory (256 KB) is used up";
            return nullptr;
        }
        if (!g_blocks[g_blockCount])
        {
            // a new block from the title heap only while the game keeps its floor of free title pages
            const unsigned pages = TitlePagesFree();
            g_allocPages = pages;
            if (pages < TITLE_FLOOR_PAGES + ARENA_BLOCK / 4096u)
            {
                g_allocWhy = "title memory is low";
                return nullptr;
            }
            g_blocks[g_blockCount] = static_cast<char *>(malloc(ARENA_BLOCK));
            if (!g_blocks[g_blockCount])
            {
                g_allocWhy = "the title heap refused a block";
                return nullptr;
            }
            ++g_blocksTaken;
        }
        ++g_blockCount;
        g_blockUsed = 0;
    }
    void *p = g_blocks[g_blockCount - 1] + g_blockUsed;
    g_blockUsed += static_cast<unsigned>(bytes);
    g_arenaBytes += static_cast<unsigned>(bytes);
    return p;
}

// One filled slot: the button item's field written and the value, to tell whether it is still in place.
struct Fill
{
    uint32_t menu;
    uint32_t *field;
    uint32_t value;
    unsigned weapon;
};
const unsigned MAX_FILLS = 96;
Fill g_fills[MAX_FILLS];
unsigned g_fillCount = 0;
// Every field written, to put back at teardown when still in place.
struct Write
{
    uint32_t *field;
    uint32_t stock, value;
};
const unsigned MAX_WRITES = 1536;
Write g_writes[MAX_WRITES];
unsigned g_writeCount = 0;
uint32_t g_menuSignature = 0;
unsigned g_menuLines = 0;

void MenuLog(const char *format, ...)
{
    if (g_menuLines >= 64)
        return;
    ++g_menuLines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    Log("%s", text);
}

// The lock-step copy of one slot onto another: a (the used slot) and b (the free slot) are walked together; where a
// has the used slot's weapon name t and b has it taken out, the copy gets the pack weapon's name w. Objects that change
// are copied (the menus share statements between items and menus), the rest are b's own.
struct Merge
{
    const char *t;
    const char *w;
    bool fail;
    const char *why;
    bool memory; // the failure was a refused allocation

    void Fail(const char *reason)
    {
        if (!fail)
            why = reason;
        fail = true;
    }
    void NoMemory()
    {
        Fail(g_allocWhy ? g_allocWhy : "no memory for the slot");
        memory = true;
    }

    const char *String(const char *a, const char *b, bool &changed)
    {
        if (fail)
            return b;
        if ((a && !ValidString(a)) || (b && !ValidString(b)))
        {
            Fail("a string is not readable");
            return b;
        }
        const int rule = wp::SlotStringRule(a, b, t);
        if (rule < 0)
        {
            Fail("the slots differ in more than the weapon name");
            return b;
        }
        if (rule == 0)
            return b;
        char *s = static_cast<char *>(Alloc(wp::ReplacedLength(a, t, w) + 1));
        if (!s)
        {
            NoMemory();
            return b;
        }
        wp::Replace(a, t, w, s);
        changed = true;
        return s;
    }

    Statement *Stmt(const Statement *a, Statement *b, bool &changed)
    {
        if (fail || a == b)
            return b; // the same statement (shared): the same in both slots, so nothing of the weapon in it
        if (!a || !b)
        {
            Fail("a statement is in one slot only");
            return b;
        }
        if (!Valid(a, sizeof(Statement)) || !Valid(b, sizeof(Statement)) || a->numEntries != b->numEntries ||
            a->numEntries < 0 || a->numEntries > 4096 ||
            (a->numEntries && (!Valid(a->entries, sizeof(ExprEntry) * a->numEntries) ||
                               !Valid(b->entries, sizeof(ExprEntry) * b->numEntries))))
        {
            Fail("a statement differs in size");
            return b;
        }
        bool mine = false;
        const char *strings[4096 / 8];
        int at[4096 / 8];
        int n = 0;
        for (int i = 0; i < a->numEntries && !fail; ++i)
        {
            const ExprEntry &x = a->entries[i], &y = b->entries[i];
            if (x.type != y.type || x.sub != y.sub)
            {
                Fail("a statement differs in form");
                break;
            }
            if (x.type != 1 || x.sub != 2)
                continue;
            bool c = false;
            const char *s = String(reinterpret_cast<const char *>(x.value), reinterpret_cast<const char *>(y.value), c);
            if (c)
            {
                if (n >= static_cast<int>(ARRAYSIZE(strings)))
                {
                    Fail("a statement has too many weapon names");
                    break;
                }
                strings[n] = s;
                at[n++] = i;
                mine = true;
            }
        }
        if (fail || !mine)
            return b;
        Statement *copy = static_cast<Statement *>(Alloc(sizeof(Statement)));
        ExprEntry *entries = static_cast<ExprEntry *>(Alloc(sizeof(ExprEntry) * b->numEntries));
        if (!copy || !entries)
        {
            NoMemory();
            return b;
        }
        std::memcpy(copy, b, sizeof(Statement));
        std::memcpy(entries, b->entries, sizeof(ExprEntry) * b->numEntries);
        for (int k = 0; k < n; ++k)
            entries[at[k]].value = reinterpret_cast<uint32_t>(strings[k]);
        copy->entries = entries;
        // a fresh result state (as the menu linker writes it): keys and times -1, results zero
        for (int k = 0; k < 4; ++k)
            copy->playerDataKey[k] = -1, copy->lastExecuteTime[k] = -1;
        for (int k = 0; k < 8; ++k)
            copy->lastResult[k] = 0;
        changed = true;
        return copy;
    }

    EventSet *Set(const EventSet *a, EventSet *b, bool &changed, unsigned depth = 0)
    {
        if (fail || a == b)
            return b;
        if (!a || !b)
        {
            Fail("an event list is in one slot only");
            return b;
        }
        if (depth > 12 || !Valid(a, sizeof(EventSet)) || !Valid(b, sizeof(EventSet)) || a->count != b->count ||
            a->count < 0 || a->count > 256 ||
            (a->count && (!Valid(a->handlers, 4u * a->count) || !Valid(b->handlers, 4u * b->count))))
        {
            Fail("an event list differs in size");
            return b;
        }
        EventHandler *handlers[256];
        bool mine = false;
        for (int i = 0; i < a->count && !fail; ++i)
        {
            bool c = false;
            handlers[i] = Handler(a->handlers[i], b->handlers[i], c, depth);
            mine = mine || c;
        }
        if (fail || !mine)
            return b;
        EventSet *copy = static_cast<EventSet *>(Alloc(sizeof(EventSet)));
        EventHandler **list = static_cast<EventHandler **>(Alloc(4u * b->count));
        if (!copy || !list)
        {
            NoMemory();
            return b;
        }
        copy->count = b->count;
        for (int i = 0; i < b->count; ++i)
            list[i] = handlers[i];
        copy->handlers = list;
        changed = true;
        return copy;
    }

    EventHandler *Handler(const EventHandler *a, EventHandler *b, bool &changed, unsigned depth)
    {
        if (fail || a == b)
            return b;
        if (!Valid(a, sizeof(EventHandler)) || !Valid(b, sizeof(EventHandler)) || a->type != b->type)
        {
            Fail("an event differs in kind");
            return b;
        }
        bool c = false;
        void *data = b->data;
        if (a->type == 0)
            data = const_cast<char *>(String(static_cast<const char *>(a->data), static_cast<const char *>(b->data), c));
        else if (a->type == 1)
        {
            const Conditional *x = static_cast<const Conditional *>(a->data);
            Conditional *y = static_cast<Conditional *>(b->data);
            if (x != y)
            {
                if (!Valid(x, sizeof(Conditional)) || !Valid(y, sizeof(Conditional)))
                {
                    Fail("a condition is not readable");
                    return b;
                }
                bool cc = false;
                Statement *e = Stmt(x->expression, y->expression, cc);
                EventSet *s = Set(x->set, y->set, cc, depth + 1);
                if (cc && !fail)
                {
                    Conditional *copy = static_cast<Conditional *>(Alloc(sizeof(Conditional)));
                    if (!copy)
                    {
                        NoMemory();
                        return b;
                    }
                    copy->expression = e;
                    copy->set = s;
                    data = copy;
                    c = true;
                }
            }
        }
        else if (a->type == 2)
        {
            EventSet *s = Set(static_cast<const EventSet *>(a->data), static_cast<EventSet *>(b->data), c, depth + 1);
            data = s;
        }
        else if (a->type >= 3 && a->type <= 6)
        {
            const LocalVar *x = static_cast<const LocalVar *>(a->data);
            LocalVar *y = static_cast<LocalVar *>(b->data);
            if (x != y)
            {
                if (!Valid(x, sizeof(LocalVar)) || !Valid(y, sizeof(LocalVar)))
                {
                    Fail("a local variable event is not readable");
                    return b;
                }
                bool cc = false;
                const char *name = String(x->name, y->name, cc);
                Statement *e = Stmt(x->expression, y->expression, cc);
                if (cc && !fail)
                {
                    LocalVar *copy = static_cast<LocalVar *>(Alloc(sizeof(LocalVar)));
                    if (!copy)
                    {
                        NoMemory();
                        return b;
                    }
                    copy->name = name;
                    copy->expression = e;
                    data = copy;
                    c = true;
                }
            }
        }
        else
        {
            Fail("an unknown event kind");
            return b;
        }
        if (fail || !c)
            return b;
        EventHandler *copy = static_cast<EventHandler *>(Alloc(sizeof(EventHandler)));
        if (!copy)
        {
            NoMemory();
            return b;
        }
        *copy = *b;
        copy->data = data;
        changed = true;
        return copy;
    }

    KeyHandler *Key(const KeyHandler *a, KeyHandler *b, bool &changed, unsigned depth = 0)
    {
        if (fail || a == b)
            return b;
        if (!a || !b || depth > 32 || !Valid(a, sizeof(KeyHandler)) || !Valid(b, sizeof(KeyHandler)) ||
            a->key != b->key)
        {
            Fail("the key handlers differ");
            return b;
        }
        bool c = false;
        EventSet *action = Set(a->action, b->action, c);
        KeyHandler *next = Key(a->next, b->next, c, depth + 1);
        if (fail || !c)
            return b;
        KeyHandler *copy = static_cast<KeyHandler *>(Alloc(sizeof(KeyHandler)));
        if (!copy)
        {
            NoMemory();
            return b;
        }
        copy->key = b->key;
        copy->action = action;
        copy->next = next;
        changed = true;
        return copy;
    }
};

bool ValidItem(uint32_t item);

uint32_t Field(uint32_t item, unsigned offset)
{
    return *reinterpret_cast<const uint32_t *>(item + offset);
}

// The fields of free item b, copied from used item a; appended to writes. False (nothing appended) when they do not
// match.
bool MergeItem(Merge &m, uint32_t a, uint32_t b, Write *writes, unsigned &count, unsigned capacity)
{
    if (!ValidItem(a) || !ValidItem(b))
    {
        m.Fail("an item is not readable");
        return false;
    }
    if (Field(a, ITEM_TYPE) != Field(b, ITEM_TYPE) || Field(a, ITEM_FLOAT_COUNT) != Field(b, ITEM_FLOAT_COUNT))
    {
        m.Fail("the items differ in type");
        return false;
    }
    struct Pending
    {
        unsigned offset;
        uint32_t value;
    } pending[32];
    unsigned n = 0;
    const unsigned strings[] = {ITEM_TEXT, ITEM_DVAR, ITEM_DVAR_TEST, ITEM_ENABLE_DVAR, ITEM_LOCAL_VAR};
    for (unsigned i = 0; i < ARRAYSIZE(strings); ++i)
    {
        bool c = false;
        const char *s = m.String(reinterpret_cast<const char *>(Field(a, strings[i])),
                                 reinterpret_cast<const char *>(Field(b, strings[i])), c);
        if (c)
            pending[n].offset = strings[i], pending[n++].value = reinterpret_cast<uint32_t>(s);
    }
    for (unsigned o = ITEM_EVENT_FIRST; o <= ITEM_EVENT_LAST; o += 4)
    {
        bool c = false;
        EventSet *s = m.Set(reinterpret_cast<const EventSet *>(Field(a, o)), reinterpret_cast<EventSet *>(Field(b, o)), c);
        if (c)
            pending[n].offset = o, pending[n++].value = reinterpret_cast<uint32_t>(s);
    }
    {
        bool c = false;
        KeyHandler *k = m.Key(reinterpret_cast<const KeyHandler *>(Field(a, ITEM_ON_KEY)),
                              reinterpret_cast<KeyHandler *>(Field(b, ITEM_ON_KEY)), c);
        if (c)
            pending[n].offset = ITEM_ON_KEY, pending[n++].value = reinterpret_cast<uint32_t>(k);
    }
    const unsigned statements[] = {ITEM_VISIBLE, ITEM_DISABLED, ITEM_TEXT_EXP, ITEM_MATERIAL_EXP, ITEM_ALIGN_Y_EXP};
    for (unsigned i = 0; i < ARRAYSIZE(statements); ++i)
    {
        bool c = false;
        Statement *s = m.Stmt(reinterpret_cast<const Statement *>(Field(a, statements[i])),
                              reinterpret_cast<Statement *>(Field(b, statements[i])), c);
        if (c)
            pending[n].offset = statements[i], pending[n++].value = reinterpret_cast<uint32_t>(s);
    }
    const int floats = static_cast<int>(Field(a, ITEM_FLOAT_COUNT));
    const FloatExpression *fa = reinterpret_cast<const FloatExpression *>(Field(a, ITEM_FLOATS));
    FloatExpression *fb = reinterpret_cast<FloatExpression *>(Field(b, ITEM_FLOATS));
    if (floats > 0 && fa != fb)
    {
        if (floats > 64 || !Valid(fa, 8u * floats) || !Valid(fb, 8u * floats))
            m.Fail("the float expressions are not readable");
        else
        {
            Statement *exps[64];
            bool any = false;
            for (int i = 0; i < floats && !m.fail; ++i)
            {
                bool c = false;
                if (fa[i].target != fb[i].target)
                    m.Fail("the float expressions differ");
                exps[i] = m.Stmt(fa[i].expression, fb[i].expression, c);
                any = any || c;
            }
            if (any && !m.fail)
            {
                FloatExpression *copy = static_cast<FloatExpression *>(Alloc(8u * floats));
                if (!copy)
                    m.NoMemory();
                else
                {
                    for (int i = 0; i < floats; ++i)
                        copy[i].target = fb[i].target, copy[i].expression = exps[i];
                    pending[n].offset = ITEM_FLOATS, pending[n++].value = reinterpret_cast<uint32_t>(copy);
                }
            }
        }
    }
    if (m.fail || count + n > capacity)
        return false;
    for (unsigned i = 0; i < n; ++i)
    {
        writes[count].field = reinterpret_cast<uint32_t *>(b + pending[i].offset);
        writes[count].stock = Field(b, pending[i].offset);
        writes[count++].value = pending[i].value;
    }
    return true;
}

// The statsTable weapon names an item's statements hold as string operands (the slot's weapon), counted.
struct LiteralScan
{
    const StringTableAsset *stats;
    const char *found;
    unsigned distinct;

    void Note(const char *s)
    {
        if (!ValidString(s) || !s[0])
            return;
        const int r = FindRow(stats, 4, s);
        if (r < 0 || !IsWeaponRow(stats, r))
            return;
        if (!found || _stricmp(found, s) != 0)
            ++distinct;
        found = s;
    }
    void Stmt(const Statement *s)
    {
        if (!Valid(s, sizeof(Statement)) || s->numEntries <= 0 || s->numEntries > 4096 ||
            !Valid(s->entries, sizeof(ExprEntry) * s->numEntries))
            return;
        for (int i = 0; i < s->numEntries; ++i)
            if (s->entries[i].type == 1 && s->entries[i].sub == 2)
                Note(reinterpret_cast<const char *>(s->entries[i].value));
    }
    // The slot's visibility is what names its weapon in a list ("<weapon>" != "").
    void Item(uint32_t item)
    {
        Stmt(reinterpret_cast<const Statement *>(Field(item, ITEM_VISIBLE)));
    }
};

// Whether an item's event scripts write a class weapon: a script naming the setup field, the weapon field and the
// slot's weapon (quoted), as the Create-a-Class lists' action does.
struct ScriptScan
{
    char quoted[wp::FIELD_CAPACITY + 2];
    char setup[72];
    char field[72];
    bool found;

    void Script(const char *s)
    {
        if (!found && ValidString(s) && std::strstr(s, quoted) && std::strstr(s, setup) && std::strstr(s, field))
            found = true;
    }
    void Set(const EventSet *set, unsigned depth)
    {
        if (found || depth > 12 || !Valid(set, sizeof(EventSet)) || set->count <= 0 || set->count > 256 ||
            !Valid(set->handlers, 4u * set->count))
            return;
        for (int i = 0; i < set->count && !found; ++i)
        {
            const EventHandler *h = set->handlers[i];
            if (!Valid(h, sizeof(EventHandler)))
                continue;
            if (h->type == 0)
                Script(static_cast<const char *>(h->data));
            else if (h->type == 1 && Valid(h->data, sizeof(Conditional)))
                Set(static_cast<const Conditional *>(h->data)->set, depth + 1);
            else if (h->type == 2)
                Set(static_cast<const EventSet *>(h->data), depth + 1);
        }
    }
};

bool WritesClassWeapon(uint32_t item, const char *weapon)
{
    if (!g_setupField[0] || !weapon)
        return false;
    ScriptScan scan;
    _snprintf_s(scan.quoted, sizeof(scan.quoted), _TRUNCATE, "\"%s\"", weapon);
    _snprintf_s(scan.setup, sizeof(scan.setup), _TRUNCATE, "\"%s\"", g_setupField);
    _snprintf_s(scan.field, sizeof(scan.field), _TRUNCATE, "\"%s\"", g_weaponField);
    scan.found = false;
    for (unsigned o = ITEM_EVENT_FIRST; o <= ITEM_EVENT_LAST && !scan.found; o += 4)
        scan.Set(reinterpret_cast<const EventSet *>(Field(item, o)), 0);
    return scan.found;
}

bool ValidItem(uint32_t item)
{
    return Valid(reinterpret_cast<const void *>(item), ITEM_BYTES);
}

const char *ItemName(uint32_t item)
{
    const char *name = reinterpret_cast<const char *>(Field(item, 0));
    return ValidString(name) ? name : nullptr;
}

bool StillFilled(const Fill &f)
{
    return Valid(f.field, 4) && *f.field == f.value;
}

// The numbered families of a menu's items (<prefix>0, <prefix>1, ... at a fixed stride, each heading a group of stride
// items) whose used slots hold statsTable weapons: free slots get the pack weapons of the list's category.
void FillMenu(uint32_t menu, const StringTableAsset *stats)
{
    const int itemCount = static_cast<int>(Field(menu, MENU_ITEM_COUNT));
    const uint32_t *items = reinterpret_cast<const uint32_t *>(Field(menu, MENU_ITEMS));
    if (itemCount <= 0 || itemCount > 1024 || !Valid(items, 4u * itemCount))
        return;
    const char *menuName = reinterpret_cast<const char *>(Field(menu, MENU_NAME));
    if (!ValidString(menuName))
        menuName = "?";
    for (int head = 0; head < itemCount; ++head)
    {
        if (!ValidItem(items[head]))
            continue;
        size_t prefix = 0;
        unsigned number = 0;
        const char *name0 = ItemName(items[head]);
        if (!wp::NumberedName(name0, prefix, number) || number != 0)
            continue;
        // the stride: the next item named <prefix>1
        int stride = 0;
        for (int j = head + 1; j < itemCount && !stride; ++j)
        {
            size_t p = 0;
            unsigned k = 0;
            const char *nj = ValidItem(items[j]) ? ItemName(items[j]) : nullptr;
            if (wp::NumberedName(nj, p, k) && p == prefix && k == 1 && std::strncmp(nj, name0, prefix) == 0)
                stride = j - head;
        }
        if (!stride || stride > 32)
            continue;
        int slots = 1;
        while (head + slots * stride < itemCount && slots < 32)
        {
            const uint32_t it = items[head + slots * stride];
            size_t p = 0;
            unsigned k = 0;
            const char *nk = ValidItem(it) ? ItemName(it) : nullptr;
            if (!wp::NumberedName(nk, p, k) || p != prefix || k != static_cast<unsigned>(slots) ||
                std::strncmp(nk, name0, prefix) != 0)
                break;
            ++slots;
        }
        if (slots < 3 || head + slots * stride > itemCount)
            continue;
        // each slot's weapon
        const char *weaponOf[32];
        int used = -1;
        bool mixed = false;
        for (int s = 0; s < slots; ++s)
        {
            LiteralScan scan = {stats, nullptr, 0};
            scan.Item(items[head + s * stride]);
            weaponOf[s] = scan.distinct == 1 ? scan.found : nullptr;
            mixed = mixed || scan.distinct > 1;
            if (weaponOf[s])
                used = s; // the last used slot is the template
        }
        if (used < 0 || mixed)
            continue;
        // only a list whose slots write the class weapon (not a challenge or proficiency list naming weapons)
        if (!WritesClassWeapon(items[head + used * stride], weaponOf[used]))
            continue;
        const int templateRow = FindRow(stats, 4, weaponOf[used]);
        const char *category = CellText(stats, templateRow, 2);
        const char *listName = ItemName(items[head]);
        // The whole list is built first (every slot's copies allocated and its writes gathered) and written only when
        // nothing failed: a list is either filled for all its pack weapons that have a free slot, or byte-identical to
        // the stock one.
        struct Planned
        {
            unsigned weapon;
            int target;
            unsigned first, count, bytes;
        } planned[32];
        unsigned plannedCount = 0;
        static Write writes[512];
        unsigned count = 0;
        const ArenaMark listMark = Mark();
        const char *failWeapon = nullptr;
        const char *failWhy = nullptr;
        bool failMemory = false;
        for (unsigned wi = 0; wi < g_weaponCount && !failWhy; ++wi)
        {
            Weapon &w = g_weapons[wi];
            if (w.state != WEAPON_ADDED || !SameNoCase(w.e.category, category))
                continue;
            bool present = false;
            for (int s = 0; s < slots && !present; ++s)
                present = weaponOf[s] && _stricmp(weaponOf[s], w.e.base) == 0;
            if (present)
                continue;
            int target = -1;
            for (int s = 0; s < slots && target < 0; ++s)
                if (!weaponOf[s])
                    target = s;
            if (target < 0)
            {
                MenuLog("menu %s: %s not listed: no free slot in the %s list (%d slots)", menuName, w.e.name, category,
                        slots);
                continue;
            }
            if (g_fillCount + plannedCount >= MAX_FILLS || plannedCount >= ARRAYSIZE(planned))
            {
                MenuLog("menu %s: %s not listed: the fill record is full", menuName, w.e.name);
                continue;
            }
            // the title memory is checked before each copy, not only when a block is taken
            const unsigned pages = TitlePagesFree();
            if (pages < TITLE_FLOOR_PAGES)
            {
                failWeapon = w.e.name, failMemory = true;
                g_allocPages = pages;
                failWhy = "title memory is low";
                break;
            }
            const unsigned bytesBefore = g_arenaBytes;
            const unsigned first = count;
            g_allocWhy = nullptr;
            Merge m = {weaponOf[used], w.e.base, false, nullptr, false};
            for (int k = 0; k < stride && !m.fail; ++k)
                if (!MergeItem(m, items[head + used * stride + k], items[head + target * stride + k], writes, count,
                               ARRAYSIZE(writes)) &&
                    !m.fail)
                    m.Fail("the list's write record (512 fields) is full"); // never a slot with some items left out
            if (!m.fail && count == first)
                m.Fail("nothing to change");
            if (!m.fail && g_writeCount + count > MAX_WRITES)
                m.Fail("the write record is full");
            if (m.fail)
            {
                failWeapon = w.e.name, failWhy = m.why ? m.why : "the copy failed", failMemory = m.memory;
                break;
            }
            Planned &pl = planned[plannedCount++];
            pl.weapon = wi, pl.target = target, pl.first = first, pl.count = count - first;
            pl.bytes = g_arenaBytes - bytesBefore;
            weaponOf[target] = w.e.base;
        }
        if (failWhy)
        {
            Rewind(listMark);
            if (failMemory)
                MenuLog("menu %s: list %s (%s) left as it is: %s not listed: %s (%u title pages free, %u kept)",
                        menuName, listName ? listName : "?", category, failWeapon, failWhy, g_allocPages,
                        TITLE_FLOOR_PAGES);
            else
                MenuLog("menu %s: list %s (%s) left as it is: %s not listed: %s", menuName, listName ? listName : "?",
                        category, failWeapon, failWhy);
            continue;
        }
        if (!plannedCount)
            continue;
        // everything is allocated and gathered: write the list
        for (unsigned k = 0; k < count; ++k)
            g_writes[g_writeCount + k] = writes[k];
        for (unsigned q = 0; q < plannedCount; ++q)
        {
            const Planned &pl = planned[q];
            Fill &f = g_fills[g_fillCount++];
            f.menu = menu;
            f.field = writes[pl.first].field; // the button item's first written field marks the fill
            f.value = writes[pl.first].value;
            f.weapon = pl.weapon;
        }
        for (unsigned k = 0; k < count; ++k)
            *writes[k].field = writes[k].value;
        g_writeCount += count;
        __sync();
        for (unsigned q = 0; q < plannedCount; ++q)
        {
            const Planned &pl = planned[q];
            MenuLog("menu %s: %s listed in slot %d of the %s list (copied from slot %d, %s; %u fields, %u bytes)",
                    menuName, g_weapons[pl.weapon].e.name, pl.target, category, used, weaponOf[used], pl.count,
                    pl.bytes);
        }
    }
}

void ApplyMenus(const StringTableAsset *stats)
{
    if (!g_added || !stats)
        return;
    const uint32_t *count = reinterpret_cast<const uint32_t *>(UI_MENU_COUNT);
    const uint32_t *menus = reinterpret_cast<const uint32_t *>(UI_MENUS);
    if (!Valid(count, 4) || !Valid(menus, 4u * UI_MENU_CAP))
        return;
    const unsigned n = *count;
    if (!n || n > UI_MENU_CAP)
        return;
    uint32_t signature = n * 2654435761u;
    for (unsigned i = 0; i < n; ++i)
        signature = (signature ^ menus[i]) * 16777619u;
    unsigned alive = 0;
    for (unsigned i = 0; i < g_fillCount; ++i)
        alive += StillFilled(g_fills[i]) ? 1u : 0u;
    if (signature == g_menuSignature && alive == g_fillCount)
        return;
    if (!alive && g_fillCount)
    {
        // the menus were loaded again: the earlier fills are gone with them
        g_fillCount = 0;
        g_writeCount = 0;
        g_blockCount = 0;
        g_blockUsed = 0;
        g_arenaBytes = 0;
        MenuLog("frontend menus loaded again: filling the free slots again");
    }
    else if (alive != g_fillCount)
    {
        unsigned k = 0;
        for (unsigned i = 0; i < g_fillCount; ++i)
            if (StillFilled(g_fills[i]))
                g_fills[k++] = g_fills[i];
        g_fillCount = k;
    }
    g_menuSignature = signature;
    const unsigned fillsBefore = g_fillCount, bytesBefore = g_arenaBytes, pagesBefore = TitlePagesFree();
    for (unsigned i = 0; i < n; ++i)
        if (Valid(reinterpret_cast<const void *>(menus[i]), 188))
            FillMenu(menus[i], stats);
    if (g_fillCount != fillsBefore)
        MenuLog("menu copies: %u slot(s) filled now, %u bytes (%u in all, %u of %u blocks of 16 KB taken); title pages "
                "%u before, %u after (%u kept)",
                g_fillCount - fillsBefore, g_arenaBytes - bytesBefore, g_arenaBytes, g_blocksTaken, ARENA_BLOCKS,
                pagesBefore, TitlePagesFree(), TITLE_FLOOR_PAGES);
}
} // namespace

void WeaponPacksRead()
{
    g_packCount = 0;
    g_loadCount = 0;
    g_weaponCount = 0;
    g_stateCount = 0;
    g_stateChanged = false;
    g_decided = false;
    g_added = 0;
    g_logLines = 0;
    ReadState();
    ReadZoneMemory();
    ReadPacks();
    g_scanDone = 0;
    g_scanChanged = 0;
    g_scanWanted = false;
    for (unsigned k = 0; k < g_stateCount; ++k)
        g_scanWanted = g_scanWanted || (g_state[k].used && !Installed(g_state[k].base));
    if (!g_packCount && !g_stateCount)
        return;
    Log("%u pack(s) on, %u weapon(s) to add, %u recorded slot(s)", g_packCount, g_weaponCount, g_stateCount);
}

unsigned WeaponPacksZoneCount()
{
    return g_loadCount;
}

const char *WeaponPacksZoneAt(unsigned index)
{
    return index < g_loadCount ? g_packs[g_loadOrder[index]].zone : "";
}

const char *WeaponPacksLabelAt(unsigned index)
{
    return index < g_loadCount ? g_packs[g_loadOrder[index]].folder : "";
}

bool WeaponPacksZonePath(const char *zone, char *path, size_t capacity)
{
    for (unsigned i = 0; zone && i < g_packCount; ++i)
        if (g_packs[i].load && _stricmp(g_packs[i].zone, zone) == 0)
        {
            if (std::strlen(g_packs[i].fastfile) >= capacity)
                return false;
            Copy(path, capacity, g_packs[i].fastfile);
            return true;
        }
    return false;
}

bool WeaponPacksTableStandsOn(const void *asset, const void *values)
{
    if (!asset || !values)
        return false;
    const StringTableAsset *t = static_cast<const StringTableAsset *>(asset);
    return (g_statsCells && t->values == g_statsCells && g_statsStock == values) ||
           (g_unlockCells && t->values == g_unlockCells && g_unlockStock == values);
}

void WeaponPacksApply(OverrideFindAsset find, void *user, bool zonesSettled)
{
    if (!find || (!g_packCount && !g_stateCount))
        return;
    StringTableAsset *stats = static_cast<StringTableAsset *>(find(user, TYPE_STRINGTABLE, STATS_TABLE));
    StringTableAsset *unlocks = static_cast<StringTableAsset *>(find(user, TYPE_STRINGTABLE, UNLOCK_TABLE));
    SdDefSet *set = static_cast<SdDefSet *>(find(user, TYPE_STRUCTURED_DATA_DEF, PLAYER_DATA));
    if (!stats || !unlocks || !set || !SameNoCase(stats->name, STATS_TABLE) || !SameNoCase(unlocks->name, UNLOCK_TABLE) ||
        !SameNoCase(set->name, PLAYER_DATA))
        return;
    SdEnum *e = WeaponEnum(set);
    if (!e)
        return;
    FindClassFields(set, e);
    if (!g_decided)
    {
        if (!Decide(find, user, zonesSettled, stats, unlocks, e))
            return;
        g_decided = true;
    }
    if (g_added)
    {
        ApplyStats(stats);
        ApplyUnlocks(unlocks);
    }
    InstallGuard();
    if (InterlockedExchange(&g_scanChanged, 0))
        WriteState();
    if (g_zoneMemoryChanged)
        WriteZoneMemory();
    g_zoneMemoryChanged = false;
    ApplyEnum(e, stats, unlocks);
    ApplyMenus(stats);
}

// The free zone memory: the game's physical memory pool (TU24 0x8388D1B0: base +0, the low allocation mark +0xC and
// the high one +0x118, the same layout as the script memory pool at 0x8388CEB8), high minus low.
bool WeaponPacksZoneMemoryFree(unsigned &bytes)
{
    bytes = 0;
    const uint32_t *low = reinterpret_cast<const uint32_t *>(0x8388D1BC);
    const uint32_t *high = reinterpret_cast<const uint32_t *>(0x8388D2C8);
    if (!MmIsAddressValid(const_cast<uint32_t *>(low)) || !MmIsAddressValid(const_cast<uint32_t *>(high)) ||
        *high < *low || *high - *low > 0x20000000u)
        return false;
    bytes = *high - *low;
    return true;
}

bool WeaponPacksZoneAllowed(const char *zone, unsigned freeBytes, bool known)
{
    for (unsigned i = 0; zone && i < g_packCount; ++i)
    {
        Pack &p = g_packs[i];
        if (!p.load || _stricmp(p.zone, zone) != 0)
            continue;
        const ZoneMemory *learned = FindZoneMemory(p.folder);
        const unsigned need = learned ? learned->bytes : p.fileBytes * 2u;
        if (!known)
        {
            Log("pack %s: zone memory unknown (the pool does not read as expected); the zone loads", p.folder);
            return true;
        }
        if (freeBytes >= need && freeBytes - need >= MIN_FREE_AFTER)
        {
            Log("pack %s: zone needs %u KB (%s), %u KB free: loads", p.folder, need / 1024,
                learned ? "learned at an earlier load" : "estimate: twice mod.ff", freeBytes / 1024);
            return true;
        }
        static char reason[MAX_PACKS][128];
        const unsigned r = static_cast<unsigned>(&p - g_packs) % MAX_PACKS;
        _snprintf_s(reason[r], sizeof(reason[r]), _TRUNCATE,
                    "its pack zone was not loaded: it needs %u KB of zone memory (%s) and %u KB are free (4 MB are "
                    "kept)",
                    need / 1024, learned ? "learned" : "estimate", freeBytes / 1024);
        p.memoryRefusal = reason[r];
        Log("pack %s refused: %s", p.folder, reason[r]);
        return false;
    }
    return true;
}

void WeaponPacksNoteZoneMemory(const char *label, unsigned used)
{
    if (!label || !label[0] || !used)
        return;
    ZoneMemory *z = const_cast<ZoneMemory *>(FindZoneMemory(label));
    if (!z && g_zoneMemoryCount < ARRAYSIZE(g_zoneMemory))
    {
        z = &g_zoneMemory[g_zoneMemoryCount++];
        Copy(z->label, sizeof(z->label), label);
        z->bytes = 0;
    }
    if (z && z->bytes != used)
    {
        z->bytes = used;
        g_zoneMemoryChanged = true;
    }
}

void WeaponPacksTeardown()
{
    if (g_guardInstalled)
    {
        g_setDetour.Remove();
        g_getDetour.Remove();
    }
    g_guardInstalled = false;
    unsigned restored = 0;
    // menu fields still holding a copy (the copies themselves are left allocated: a menu may still be drawing)
    for (unsigned i = g_writeCount; i-- > 0;)
    {
        const Write &w = g_writes[i];
        if (Valid(w.field, 4) && *w.field == w.value)
        {
            *w.field = w.stock;
            ++restored;
        }
    }
    g_writeCount = 0;
    g_fillCount = 0;
    if (g_enum && Valid(g_enum, sizeof(SdEnum)) && g_enum->entries == g_enumEntries)
    {
        g_enum->entryCount = g_enumStockCount;
        __sync();
        g_enum->entries = g_enumStock;
        ++restored;
    }
    if (g_statsTable && Valid(g_statsTable, sizeof(StringTableAsset)) && g_statsTable->values == g_statsCells)
    {
        g_statsTable->rowCount = g_statsStockRows;
        __sync();
        g_statsTable->values = g_statsStock;
        ++restored;
    }
    if (g_unlockTable && Valid(g_unlockTable, sizeof(StringTableAsset)) && g_unlockTable->values == g_unlockCells)
    {
        g_unlockTable->rowCount = g_unlockStockRows;
        __sync();
        g_unlockTable->values = g_unlockStock;
        ++restored;
    }
    if (restored)
        codxe_log::Print("[codxe][IW5][WeaponPacks] teardown: %u field(s) put back\n", restored);
}
} // namespace mp
} // namespace iw5
