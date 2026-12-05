#include "pch.h"
#include "common/log.h"
#include "weapon_packs.h"

#include <algorithm>
#include <cstdarg>
#include <cstdlib>

#include "common/config.h"
#include "detour.h"
#include "overrides_format.h"
#include "script_replace.h"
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

const unsigned MAX_PACKS = 8;            // packs named in weapons_on that are read (and pack zones loaded)
const unsigned MAX_FOLDERS = 32;         // pack folders looked at
const unsigned MAX_PACK_WEAPONS = 32;    // per pack
const unsigned MAX_WEAPONS = 16;         // weapons named in weapons_on that are read (12 can be active)
const unsigned ASSUMED_ROOM = 12;        // TU24 weapon enum: 104 reserved, 92 used (checked again at the frontend)
const unsigned PATH_CAPACITY = 192;
const int STATS_LAST_ROW = 149;          // the game's weapon list (_weapons.gsc) reads statsTable rows 0..149
const int UNLOCK_MAX_ROWS = 0xA00;       // mp/unlocktable.csv: the game refuses more rows (TU24 0x82149E80)
const unsigned ENUM_CAPACITY = 128;      // the weapon enum copy (TU24 reserves 104 entries)
const unsigned MAX_ZONE_MEMORY = 16;     // zones whose zone memory is remembered

// The memory budget of the packs, checked before each pack zone is requested (WeaponPacksZoneAllowed). The plugin's
// image and whatever its constructors take come out of the SYSTEM pool, which the dashboard, the guide, the profile
// pages and Xbox Live sign-in share with it. Console figures (free 4 KB system pages at the main menu):
//   the release build: 216; a test build: 184, and Xbox Live took 51 of them and worked (133 left);
//   two later test builds: 136 to 151, and Xbox Live failed with d0000017 (no memory), 99 left.
// So packs are refused below SYSTEM_FLOOR_PAGES. They take no system memory themselves (everything below comes
// from title memory, on the frame thread), so the floor only says that this launch is already short.
const unsigned SYSTEM_FLOOR_PAGES = 170;
// Title pages: the frontend has 126 to 161 free (161 in the latest console runs). The packs' records take 10, the table
// copies 47 (statsTable 7, unlock table 40), and the Create-a-Class copies stop while fewer than TITLE_FLOOR_PAGES
// would be left. Every title block of the packs (TitleAlloc) is checked against this floor, not against the general
// guard's CODXE_GUARD_TITLE_PAGES: with that one (126) the unlock table copy (40 pages) could never be had at the
// frontend (146 free, 126 kept), so no list was ever filled.
const unsigned TITLE_FLOOR_PAGES = 64;
const unsigned PACK_TITLE_PAGES = 48;
// Zone memory (the game's physical pool, about 70 MB free at the frontend): Config::GetWeaponsKeepFreeMb() MB must
// stay free after a pack zone, for the map a match loads (codxe.json "weapons_keep_free_mb", 48 by default). Proven
// on console: 52 MB free at the frontend with one 16 MB pack loaded, and matches played.

const char STATS_TABLE[] = "mp/statsTable.csv";
const char ATTACHMENT_TABLE[] = "mp/attachmentTable.csv";
const char UNLOCK_TABLE[] = "mp/unlocktable.csv";
const char PLAYER_DATA[] = "mp/playerdata.def";
const char XP_PROPERTY[] = "weaponXP"; // the player data array indexed by the weapon enum
// The match rules (Private Match): mp/recipes.def has its own copy of the weapon enum (commonOption.weaponRestricted,
// and the default classes' weapon fields). The menus' weaponIsRestricted (TU24 0x82499448) looks the slot's weapon up
// in it, and the game's lookup has no way out for a missing name (it reads past its arguments and faults), so a pack
// weapon is listed only when this enum has the pack slots too.
const char RECIPES[] = "mp/recipes.def";
const char RECIPE_OPTIONS[] = "commonOption";
const char RESTRICTED_PROPERTY[] = "weaponRestricted";
const unsigned MAX_RECIPE_DEFS = 10;       // TU24 mp/recipes.def: 9 defs (versions 18 down to 10)
const unsigned RECIPE_ENUM_CAPACITY = 104; // per def: the enum's reserve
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
    unsigned first, count; // its weapons in g_weapons (those weapons_on names)
    unsigned unlisted;     // its other weapons: in the zone, not read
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

// Nothing of the packs is in the plugin's image: the records below are one block of TITLE memory, taken on the
// frame thread the first time the frontend asks for the pack zones, and only when weapons_on names something
// (Prepare). Until then every pointer is null and every count 0. The block is the title's: the kernel frees it when
// the title exits, and WeaponPacksRead (the next launch's constructor) drops the pointers without touching it.
bool g_wanted = false;     // weapons_on names something (constructor)
volatile LONG g_ready = 0; // the block is there and the packs are read (frame thread)
bool g_prepareFailed = false;
Pack *g_packs = nullptr; // [MAX_PACKS]
unsigned g_packCount = 0;
unsigned g_loadOrder[MAX_PACKS]; // the packs that load, in zone order
unsigned g_loadCount = 0;
Weapon *g_weapons = nullptr; // [MAX_WEAPONS]
unsigned g_weaponCount = 0;
wp::StateEntry *g_state = nullptr; // [wp::MAX_SLOTS]
bool *g_slotInstalled = nullptr;   // [wp::MAX_SLOTS]: the slot's weapon is in some pack folder (named or not)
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
format::EnumEntry *g_enumEntries = nullptr; // [ENUM_CAPACITY]
format::EnumEntry *g_enumStock = nullptr;
int g_enumStockCount = 0;
// The match rules' weapon enums (mp/recipes.def, one per def) with the same pack slots.
struct RecipeEnum
{
    SdEnum *e;
    format::EnumEntry *stock;
    int stockCount;
    format::EnumEntry *entries;
};
RecipeEnum *g_recipeEnums = nullptr;          // [MAX_RECIPE_DEFS]
format::EnumEntry *g_recipeEntries = nullptr; // [MAX_RECIPE_DEFS * RECIPE_ENUM_CAPACITY]
unsigned g_recipeEnumCount = 0;
bool g_recipesDone = false;     // looked at (once per launch)
bool g_recipesExtended = false; // the def the game reads (defs[0]) has the pack slots
bool g_recipesLogged = false;   // the lists were left for it (logged once)
const char *g_recipesWhy = nullptr;
const char **g_slotNames = nullptr;                    // [wp::MAX_SLOTS]
char (*g_fallbackNames)[wp::FIELD_CAPACITY] = nullptr; // [wp::MAX_SLOTS]
char (*g_attachmentRefusal)[96] = nullptr;             // [MAX_WEAPONS]
char (*g_memoryReason)[192] = nullptr;                 // [MAX_PACKS]
unsigned g_statsBytes = 0, g_unlockBytes = 0;          // the table copies' blocks (kept, and used again)
unsigned g_packZoneBytes = 0;                          // zone memory the pack zones let in so far need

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
ZoneMemory *g_zoneMemory = nullptr; // [MAX_ZONE_MEMORY]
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

// ---- memory ----

// The kernel's page counts (4 KB pages), as MmQueryStatistics gives them.
struct PageCounts
{
    DWORD length, totalPhysicalPages, kernelPages, titleAvailablePages, titleTotalVirtualBytes,
        titleReservedVirtualBytes, titlePhysicalPages, titlePoolPages, titleStackPages, titleImagePages, titleHeapPages,
        titleVirtualPages, titlePageTablePages, titleCachePages;
    DWORD systemAvailablePages, systemTotalVirtualBytes, systemReservedVirtualBytes, systemPhysicalPages,
        systemPoolPages, systemStackPages, systemImagePages, systemHeapPages, systemVirtualPages, systemPageTablePages,
        systemCachePages, highestPhysicalPage;
};
extern "C" NTSYSAPI NTSTATUS NTAPI MmQueryStatistics(PageCounts *);
extern "C" NTSYSAPI DWORD NTAPI KeGetCurrentProcessType(VOID);
const DWORD PROCESS_TITLE = 1; // KeGetCurrentProcessType: 1 on a title thread, 2 on a system thread

// The fewest free system pages any PagesFree call saw this launch (0: none read yet).
unsigned g_poolLow = 0, g_poolLowLines = 0;

bool PagesFree(unsigned &title, unsigned &system)
{
    PageCounts m = {};
    m.length = sizeof(m);
    const bool ok = NT_SUCCESS(MmQueryStatistics(&m));
    title = ok ? static_cast<unsigned>(m.titleAvailablePages) : 0u;
    system = ok ? static_cast<unsigned>(m.systemAvailablePages) : 0u;
    if (ok && (!g_poolLow || system < g_poolLow))
        g_poolLow = system;
    return ok;
}

} // namespace

// The guard's figures: the free pages at the main menu of the builds Live works with (title 126,
// system 181 with everything off; the release build does not log them). A feature that would take pages
// below them refuses. The weapon packs pass their own title floor (TITLE_FLOOR_PAGES): their budget is checked
// before each pack zone, and their copies are what makes the pack weapons selectable at all. Xbox Live takes
// system pages only, so a title floor does not touch it.
unsigned g_guardLines = 0;
bool CodxeMemoryAllows(unsigned bytes, const char *who, unsigned titleFloor)
{
    unsigned title = 0, system = 0;
    const bool known = PagesFree(title, system);
    const unsigned pages = (bytes + 4095u) / 4096u;
    const bool titleThread = KeGetCurrentProcessType() == PROCESS_TITLE;
    const unsigned free = titleThread ? title : system;
    const unsigned floor = titleThread ? titleFloor : CODXE_GUARD_SYSTEM_PAGES;
    // Title threads only: a block taken on a system thread (the constructors) comes out of the system pool, which
    // Xbox Live sign-in needs whole (see the Live check in weapon_packs.h). Nothing of CodXe takes one.
    if (known && titleThread && free >= pages + floor)
        return true;
    if (g_guardLines < 48u)
    {
        ++g_guardLines;
        codxe_log::Print("[codxe][IW5][Memory] guard: %s refused%s: %u %s pages free, %u wanted, %u kept free (title "
                         "%u, system %u)\n",
                         who ? who : "?", titleThread ? "" : " (the system pool is never used)", free,
                         titleThread ? "title" : "system", pages, floor, title, system);
    }
    return false;
}

namespace
{
unsigned TitlePagesFree()
{
    unsigned title = 0, system = 0;
    PagesFree(title, system);
    return title;
}

// Title memory, in whole pages and zeroed, as the asset pools take theirs, while TITLE_FLOOR_PAGES stay free after it.
// Only on a title thread: the same call on a system thread (the constructors) would take system pages. Never the
// plugin's heap: a heap block taken on a title thread can grow that heap into title memory, which the kernel frees
// when the title exits (see usermaps.cpp).
void *TitleAlloc(size_t bytes)
{
    if (!bytes || KeGetCurrentProcessType() != PROCESS_TITLE || !CodxeMemoryAllows(static_cast<unsigned>(bytes),
                                                                                    "weapon packs title memory",
                                                                                    TITLE_FLOOR_PAGES))
        return nullptr;
    void *p = XPhysicalAlloc(bytes, MAXULONG_PTR, 0, PAGE_READWRITE);
    if (p)
        std::memset(p, 0, bytes);
    return p;
}

void TitleFree(void *p)
{
    if (p)
        XPhysicalFree(p);
}

unsigned PagesOf(size_t bytes)
{
    return static_cast<unsigned>((bytes + 4095u) / 4096u);
}

// ---- reading (frame thread, at the frontend: Prepare) ----

// A file read whole into title memory (TitleFree gives it back).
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
        data = static_cast<char *>(TitleAlloc(bytes + 1));
    if (data && (!ReadFile(file, data, bytes, &read, nullptr) || read != bytes))
    {
        TitleFree(data);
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
    TitleFree(text);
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
    while (*c && g_zoneMemoryCount < MAX_ZONE_MEMORY)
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
    TitleFree(text);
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

// A weapons_on or weapons_off entry: "<pack>" or "<pack>/<weapon>" (the weapon by its name or its name without _mp).
// With no weapon given, whether the entry names the pack at all.
bool EntryNames(const char *entry, const char *folder, const wp::WeaponEntry *w)
{
    const char *slash = std::strchr(entry, '/');
    if (!slash)
        return _stricmp(entry, folder) == 0;
    const size_t n = static_cast<size_t>(slash - entry);
    if (n != std::strlen(folder) || _strnicmp(entry, folder, n) != 0)
        return false;
    return !w || _stricmp(slash + 1, w->name) == 0 || _stricmp(slash + 1, w->base) == 0;
}

bool ListedOn(const char *folder, const wp::WeaponEntry *w)
{
    for (unsigned i = 0; i < Config::GetWeaponsOnCount(); ++i)
        if (EntryNames(Config::GetWeaponsOn(i), folder, w))
            return true;
    return false;
}

bool ListedOff(const Weapon &w)
{
    for (unsigned i = 0; i < Config::GetWeaponsOffCount(); ++i)
    {
        const char *entry = Config::GetWeaponsOff(i);
        // "<pack>" turns the whole pack off, "<pack>/<weapon>" that weapon
        if (EntryNames(entry, g_packs[w.pack].folder, &w.e))
            return true;
    }
    return false;
}

// A recorded slot whose weapon no pack folder read so far has.
bool SlotsUnresolved()
{
    for (unsigned k = 0; k < g_stateCount; ++k)
        if (g_state[k].used && !g_slotInstalled[k])
            return true;
    return false;
}

// Installed: in some pack folder under weapons/, named in weapons_on or not.
bool Installed(const char *base)
{
    for (unsigned i = 0; i < g_weaponCount; ++i)
        if (_stricmp(g_weapons[i].e.base, base) == 0)
            return true;
    for (unsigned k = 0; k < g_stateCount; ++k)
        if (g_state[k].used && g_slotInstalled[k] && _stricmp(g_state[k].base, base) == 0)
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

// One pack folder. named: weapons_on names the pack; its named weapons are read into g_weapons. A pack that is not
// named is only looked at for the weapons of recorded slots (the slot policy keeps a slot with an installed weapon).
// parsed: MAX_PACK_WEAPONS entries of scratch.
void ReadPack(const char *folder, bool named, wp::ParsedWeapon *parsed)
{
    char root[PATH_CAPACITY], json[PATH_CAPACITY], fastfile[PATH_CAPACITY];
    _snprintf_s(root, sizeof(root), _TRUNCATE, "%s\\%s", PACK_DIR, folder);
    _snprintf_s(json, sizeof(json), _TRUNCATE, "%s\\weapons.json", root);
    _snprintf_s(fastfile, sizeof(fastfile), _TRUNCATE, "%s\\mod.ff", root);
    if (!FileExists(fastfile) || !FileExists(json))
    {
        if (named)
            Log("pack %s refused: it needs mod.ff and weapons.json", folder);
        return;
    }
    size_t size = 0;
    char *text = ReadSmallFile(json, size, 262144);
    if (!text)
    {
        if (named)
            Log("pack %s refused: weapons.json could not be read (or is over 256 KB, or title memory is short)", folder);
        return;
    }
    unsigned count = 0;
    const char *error = nullptr;
    const bool ok = wp::ParsePackJson(text, size, parsed, MAX_PACK_WEAPONS, count, error);
    TitleFree(text);
    if (!ok)
    {
        if (named)
            Log("pack %s refused: weapons.json: %s", folder, error ? error : "not readable");
        return;
    }
    if (count > MAX_PACK_WEAPONS)
        count = MAX_PACK_WEAPONS;
    for (unsigned i = 0; i < count; ++i)
        for (unsigned k = 0; !parsed[i].refusal && k < g_stateCount; ++k)
            if (g_state[k].used && _stricmp(g_state[k].base, parsed[i].entry.base) == 0)
                g_slotInstalled[k] = true;
    if (!named)
        return;
    if (g_packCount >= MAX_PACKS)
    {
        Log("pack %s left out: at most %u packs named in weapons_on are read", folder, MAX_PACKS);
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
        const wp::ParsedWeapon &w = parsed[i];
        const char *refusal = w.refusal;
        if (!refusal && !ListedOn(folder, &w.entry))
        {
            ++p.unlisted;
            continue;
        }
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
            Log("pack %s: weapon %s left out: at most %u weapons named in weapons_on are read (%u can be active)",
                folder, w.entry.name, MAX_WEAPONS, ASSUMED_ROOM);
            ++p.unlisted;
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
    if (!p.count)
    {
        Log("pack %s: none of its %u weapon(s) is named in weapons_on; its mod.ff is not loaded", folder, count);
        return;
    }
    Log("pack %s: %u of %u weapon(s) named in weapons_on, mod.ff %u KB", folder, p.count, count,
        static_cast<unsigned>(p.fileBytes / 1024));
    ++g_packCount;
}

// The active set: weapons_on's order (a pack entry gives its weapons in weapons.json order), minus weapons_off; each
// gets a player data slot by the slot policy or is left out.
void ChooseActive()
{
    unsigned order[MAX_WEAPONS];
    unsigned n = 0;
    const unsigned onCount = Config::GetWeaponsOnCount();
    for (unsigned e = 0; e < onCount; ++e)
    {
        const char *entry = Config::GetWeaponsOn(e);
        unsigned matched = 0;
        for (unsigned i = 0; i < g_weaponCount; ++i)
        {
            const Weapon &w = g_weapons[i];
            if (!EntryNames(entry, g_packs[w.pack].folder, &w.e))
                continue;
            ++matched;
            bool seen = false;
            for (unsigned k = 0; k < n && !seen; ++k)
                seen = order[k] == i;
            if (!seen && n < MAX_WEAPONS)
                order[n++] = i;
        }
        if (!matched)
            Log("weapons_on entry %s: no installed pack or pack weapon of that name (or it was left out above)", entry);
    }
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
    Log("active set: %u of %u weapon(s) named in weapons_on, in %u pack zone(s)", active, g_weaponCount, g_loadCount);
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
            unsigned idle = g_packs[i].unlisted;
            for (unsigned k = g_packs[i].first; k < g_packs[i].first + g_packs[i].count; ++k)
                idle += g_weapons[k].state == WEAPON_INACTIVE ? 1u : 0u;
            if (idle)
                Log("pack %s: zone %s loads whole: %u weapon(s) not active still take memory and materials",
                    g_packs[i].folder, g_packs[i].zone, idle);
        }
}

// Counts the pack folders under weapons/ (constructor: the stack only, no file is opened).
unsigned CountPackFolders()
{
    WIN32_FIND_DATAA data;
    char pattern[PATH_CAPACITY];
    _snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*", PACK_DIR);
    HANDLE search = FindFirstFileA(pattern, &data);
    if (search == INVALID_HANDLE_VALUE)
        return 0;
    unsigned n = 0;
    do
    {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && data.cFileName[0] != '.')
            ++n;
    } while (FindNextFileA(search, &data));
    FindClose(search);
    return n;
}

void ReadPacks()
{
    // Folder names in name order (the folder listing has no order of its own).
    char names[MAX_FOLDERS][64];
    unsigned n = 0;
    WIN32_FIND_DATAA data;
    char pattern[PATH_CAPACITY];
    _snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\*", PACK_DIR);
    HANDLE search = FindFirstFileA(pattern, &data);
    if (search != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || data.cFileName[0] == '.')
                continue;
            if (std::strlen(data.cFileName) >= sizeof(names[0]) || std::strchr(data.cFileName, '/'))
                continue;
            if (n < MAX_FOLDERS)
                Copy(names[n++], sizeof(names[0]), data.cFileName);
            else
                Log("pack %s left out: at most %u pack folders are looked at", data.cFileName, MAX_FOLDERS);
        } while (FindNextFileA(search, &data));
        FindClose(search);
    }
    for (unsigned i = 1; i < n; ++i)
        for (unsigned k = i; k > 0 && _stricmp(names[k - 1], names[k]) > 0; --k)
        {
            char t[64];
            Copy(t, sizeof(t), names[k]);
            Copy(names[k], sizeof(names[k]), names[k - 1]);
            Copy(names[k - 1], sizeof(names[k - 1]), t);
        }
    // The parser's scratch (19 KB): title memory, given back below.
    wp::ParsedWeapon *parsed =
        static_cast<wp::ParsedWeapon *>(TitleAlloc(sizeof(wp::ParsedWeapon) * MAX_PACK_WEAPONS));
    if (!parsed)
    {
        Log("no title memory to read the packs; none is loaded");
        return;
    }
    // The packs weapons_on names first; the others only while a recorded slot's weapon has not been found.
    unsigned others = 0;
    for (unsigned i = 0; i < n; ++i)
        if (ListedOn(names[i], nullptr))
            ReadPack(names[i], true, parsed);
    for (unsigned i = 0; i < n; ++i)
        if (!ListedOn(names[i], nullptr))
        {
            ++others;
            if (SlotsUnresolved())
                ReadPack(names[i], false, parsed);
        }
    TitleFree(parsed);
    if (others)
        Log("%u pack folder(s) not named in weapons_on: not loaded", others);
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
    // the match rules' weapon check (the menus' weaponIsRestricted, the class check): weapon name -> 1 allowed, 0 not
    {0x82499448, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF90, 0x3D608202}},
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
                _snprintf_s(g_attachmentRefusal[i % MAX_WEAPONS], sizeof(g_attachmentRefusal[0]), _TRUNCATE,
                            "attachment %s is not in mp/attachmentTable.csv (column 4)", w.e.attachments[k]);
                refusal = g_attachmentRefusal[i % MAX_WEAPONS];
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

// The block of a table copy: the one taken before when the game's table no longer points at it and it is large
// enough (a table loaded again gets its rows in the same block, so the copies never add up), else new title pages.
bool g_statsRefused = false, g_unlockRefused = false, g_tablesRefused = false;
format::Cell *TableBlock(format::Cell *held, unsigned &heldBytes, unsigned bytes)
{
    if (held && heldBytes >= bytes)
        return held;
    format::Cell *cells = static_cast<format::Cell *>(TitleAlloc(bytes));
    if (cells)
        heldBytes = bytes;
    return cells;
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
    const unsigned bytes = static_cast<unsigned>(sizeof(format::Cell) * (stock + g_added) * columns);
    const unsigned pagesBefore = TitlePagesFree();
    format::Cell *cells = TableBlock(g_statsCells, g_statsBytes, bytes);
    if (!cells)
    {
        if (!g_statsRefused)
            Log("statsTable: no title memory for the pack rows (%u KB, %u title pages free)", bytes / 1024,
                pagesBefore);
        g_statsRefused = true;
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
    g_statsCells = cells; // never given back: a table the game may still read never points at freed memory
    t->values = cells;
    __sync();
    t->rowCount = row;
    Log("statsTable: %d pack row(s) added (%d rows; the table copy takes %u KB of title memory, title pages %u -> "
        "%u)",
        row - stock, row, bytes / 1024, pagesBefore, TitlePagesFree());
}

void ApplyUnlocks(StringTableAsset *t)
{
    if (!t || !t->values || t->values == g_unlockCells || t->columnCount < 3 || t->rowCount <= 0)
        return;
    const int columns = t->columnCount;
    const int stock = t->rowCount;
    const unsigned bytes = static_cast<unsigned>(sizeof(format::Cell) * (stock + g_added) * columns);
    const unsigned pagesBefore = TitlePagesFree();
    format::Cell *cells = TableBlock(g_unlockCells, g_unlockBytes, bytes);
    if (!cells)
    {
        if (!g_unlockRefused)
            Log("unlock table: no title memory for the pack rows (%u KB, %u title pages free)", bytes / 1024,
                pagesBefore);
        g_unlockRefused = true;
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
    Log("unlock table: %d pack row(s) added at rank 0 (%d rows; the table copy takes %u KB of title memory, title "
        "pages %u -> %u)",
        row - stock, row, bytes / 1024, pagesBefore, TitlePagesFree());
}

// Whether the table copies that are not in place can both be had: the pages of each new block, with
// TITLE_FLOOR_PAGES left free after them. Logged once when not.
bool TablesFit(const StringTableAsset *stats, const StringTableAsset *unlocks)
{
    unsigned pages = 0;
    if (stats->values != g_statsCells && stats->rowCount > 0 && stats->columnCount > 0)
    {
        const unsigned bytes =
            static_cast<unsigned>(sizeof(format::Cell) * (stats->rowCount + g_added) * stats->columnCount);
        pages += g_statsCells && g_statsBytes >= bytes ? 0u : PagesOf(bytes);
    }
    if (unlocks->values != g_unlockCells && unlocks->rowCount > 0 && unlocks->columnCount > 0)
    {
        const unsigned bytes =
            static_cast<unsigned>(sizeof(format::Cell) * (unlocks->rowCount + g_added) * unlocks->columnCount);
        pages += g_unlockCells && g_unlockBytes >= bytes ? 0u : PagesOf(bytes);
    }
    const unsigned free = TitlePagesFree();
    if (!pages || free >= pages + TITLE_FLOOR_PAGES)
        return true;
    if (!g_tablesRefused)
        Log("pack rows not added: the table copies need %u title pages, %u are free and %u are kept; the pack weapons "
            "are not in the menus",
            pages, free, TITLE_FLOOR_PAGES);
    g_tablesRefused = true;
    return false;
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

// The weapon enum of one match rules def (the enum commonOption.weaponRestricted is indexed by), or null.
SdEnum *RecipeWeaponEnum(SdDef *def)
{
    if (!Valid(def, sizeof(SdDef)) || def->rootType.category != 5 || def->rootType.index < 0 ||
        def->rootType.index >= def->structCount || !Valid(def->structs, sizeof(SdStruct) * def->structCount) ||
        !def->enums || !def->enumedArrays)
        return nullptr;
    const SdStruct *st = &def->structs[def->rootType.index];
    const char *const path[2] = {RECIPE_OPTIONS, RESTRICTED_PROPERTY};
    for (int level = 0; level < 2; ++level)
    {
        if (!Valid(st->properties, sizeof(SdProperty) * (st->propertyCount > 0 ? st->propertyCount : 1)))
            return nullptr;
        const SdProperty *found = nullptr;
        for (int i = 0; i < st->propertyCount && !found; ++i)
            if (ValidString(st->properties[i].name) && std::strcmp(st->properties[i].name, path[level]) == 0)
                found = &st->properties[i];
        if (!found)
            return nullptr;
        if (level == 0)
        {
            if (found->type.category != 5 || found->type.index < 0 || found->type.index >= def->structCount)
                return nullptr;
            st = &def->structs[found->type.index];
            continue;
        }
        if (found->type.category != 7 || found->type.index < 0 || found->type.index >= def->enumedArrayCount ||
            !Valid(&def->enumedArrays[found->type.index], sizeof(SdEnumedArray)))
            return nullptr;
        const int e = def->enumedArrays[found->type.index].enumIndex;
        return e >= 0 && e < def->enumCount && Valid(&def->enums[e], sizeof(SdEnum)) ? &def->enums[e] : nullptr;
    }
    return nullptr;
}

// The match rules' weapon enums get the same slots as the player data enum (after ApplyEnum, once): each def whose
// enum is the player data's stock enum entry for entry (same names, indices and reserve). Any other def is left as
// it is and logged. The Create-a-Class lists are filled only when the def the game reads (defs[0]) has the slots.
void ApplyRecipes(OverrideFindAsset find, void *user)
{
    if (g_recipesDone || !g_enum || !g_enumEntries || g_enum->entries != g_enumEntries || !g_enumStockCount ||
        !g_recipeEnums || !g_recipeEntries)
        return;
    g_recipesDone = true;
    SdDefSet *set = static_cast<SdDefSet *>(find(user, TYPE_STRUCTURED_DATA_DEF, RECIPES));
    if (!Valid(set, sizeof(SdDefSet)) || !SameNoCase(set->name, RECIPES) || !set->defCount ||
        !Valid(set->defs, sizeof(SdDef)))
    {
        g_recipesWhy = "mp/recipes.def is not loaded";
        Log("match rules weapon enum: not changed: %s", g_recipesWhy);
        return;
    }
    const unsigned defs = set->defCount < MAX_RECIPE_DEFS ? set->defCount : MAX_RECIPE_DEFS;
    for (unsigned d = 0; d < defs; ++d)
    {
        SdDef *def = &set->defs[d];
        SdEnum *e = RecipeWeaponEnum(def);
        const int version = Valid(def, sizeof(SdDef)) ? def->version : -1;
        if (!e)
        {
            Log("match rules def %u (version %d): no %s.%s weapon enum: not changed", d, version, RECIPE_OPTIONS,
                RESTRICTED_PROPERTY);
            continue;
        }
        bool shared = false;
        for (unsigned i = 0; i < g_recipeEnumCount && !shared; ++i)
            shared = g_recipeEnums[i].e == e;
        if (shared)
        {
            if (d == 0)
                g_recipesExtended = true;
            continue;
        }
        if (e->entryCount <= 0 || !Valid(e->entries, sizeof(format::EnumEntry) * e->entryCount) ||
            e->reservedEntryCount != g_enum->reservedEntryCount ||
            !wp::SameEnumEntries(e->entries, e->entryCount, g_enumStock, g_enumStockCount))
        {
            Log("match rules def %u (version %d) weapon enum: not changed: its %d entries (reserve %d) are not the "
                "player data's %d (reserve %d)",
                d, version, e->entryCount, e->reservedEntryCount, g_enumStockCount, g_enum->reservedEntryCount);
            continue;
        }
        format::EnumEntry *out = g_recipeEntries + g_recipeEnumCount * RECIPE_ENUM_CAPACITY;
        const int count = e->entryCount;
        const int n = wp::BuildWeaponEnum(e->entries, count, e->reservedEntryCount, g_slotNames, g_stateCount, out,
                                          RECIPE_ENUM_CAPACITY);
        if (!n)
        {
            Log("match rules def %u (version %d) weapon enum: not changed (%d of %d entries, %u slot(s): not in the "
                "game's form or over the reserve)",
                d, version, count, e->reservedEntryCount, g_stateCount);
            continue;
        }
        RecipeEnum &r = g_recipeEnums[g_recipeEnumCount++];
        r.e = e;
        r.stock = e->entries;
        r.stockCount = count;
        r.entries = out;
        e->entries = out;
        __sync();
        e->entryCount = n;
        if (d == 0)
            g_recipesExtended = true;
        Log("match rules def %u (version %d) weapon enum (%s.%s): %u slot(s) added as indices %d to %d, %d of %d "
            "entries",
            d, version, RECIPE_OPTIONS, RESTRICTED_PROPERTY, g_stateCount, count,
            count + static_cast<int>(g_stateCount) - 1, n, e->reservedEntryCount);
    }
    if (set->defCount > defs)
        Log("match rules: defs %u to %u (older versions) left as they are: only %u are recorded", defs,
            set->defCount - 1, MAX_RECIPE_DEFS);
    if (!g_recipesExtended)
    {
        g_recipesWhy = "the match rules weapon enum (mp/recipes.def def 0) has no pack slots";
        Log("match rules weapon enum: %s; the Create-a-Class lists are left as they are", g_recipesWhy);
    }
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
typedef int (*WeaponAllowed_t)(const char *weapon);
Detour g_getDetour, g_setDetour, g_allowedDetour;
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

// The match rules' weapon check: a pack weapon is allowed without the lookup (the match rules cannot restrict it:
// the game's restriction lists are stock), so a missing enum entry is never looked up (a fault in the game's lookup).
int WeaponAllowed_Hook(const char *weapon)
{
    if (IsPackWeapon(weapon))
        return 1;
    return g_allowedDetour.GetOriginal<WeaponAllowed_t>()(weapon);
}

void InstallGuard()
{
    // Only with a pack weapon added: a slot record without a loaded pack hooks nothing.
    if (g_guardInstalled || !g_added || !GuardCodeMatches())
        return;
    g_getDetour = Detour(reinterpret_cast<void *>(GUARD_CODE[0].address), SdGet_Hook);
    g_getDetour.Install();
    g_setDetour = Detour(reinterpret_cast<void *>(GUARD_CODE[1].address), SdSet_Hook);
    g_setDetour.Install();
    g_allowedDetour = Detour(reinterpret_cast<void *>(GUARD_CODE[3].address), WeaponAllowed_Hook);
    g_allowedDetour.Install();
    g_guardInstalled = true;
    Log("stats guard on: getplayerdata, setplayerdata, getmatchdata, setmatchdata and getmatchrulesdata skip pack "
        "weapon names their data has no entry for");
    Log("match rules weapon check hooked (0x%08X): pack weapons are never restricted and never looked up there",
        GUARD_CODE[3].address);
}

// ---- the class script's weapon checks (weapon_packs_format.h: ClassCheck) ----
//
// The class script checks a class's primary and secondary weapon by name against stock lists, and gives the class
// table's default weapon for any other name: a class with pack weapons spawned with M4A1 and USP .45. The script
// machine's entry watch (script_replace.h) shows each call of the two checks to ClassCheckFilter first: when the
// weapon parameter is an added pack weapon, it becomes the stock weapon of the same statsTable class, so the check
// answers as for that class (Overkill included). The caller's variable keeps the pack weapon's name, which the script
// gives as iw5_<name>_mp. Any other parameter, and every other function, is left as it is. The watch is set once a
// pack weapon is added and is asked for the checks' positions at each script load (the script machine stopped).

typedef void *(*DB_FindXAssetHeader_t)(int type, const char *name, int allowCreateDefault);
const DB_FindXAssetHeader_t DB_FindXAssetHeader = reinterpret_cast<DB_FindXAssetHeader_t>(0x821EEBF0);
const int TYPE_SCRIPTFILE = 0x25;
const uint32_t SCRIPT_STRING = 2;
// SL_ConvertToString's table: entry n at *0x831C5C80 + 12 n (header word, then the text)
const char *const *const SL_TABLE = reinterpret_cast<const char *const *>(0x831C5C80);
const unsigned SL_ENTRY = 12;

struct LongCodeCheck
{
    uint32_t address;
    uint32_t words[8];
};
const LongCodeCheck CLASS_CHECK_CODE[] = {
    // SL_ConvertToString: entry = *0x831C5C80 + 12 n, the text at +4
    {0x822B5120, {0x2B030000, 0x419A0024, 0x546B083C, 0x3D20831C, 0x7D035A14, 0x550A103A, 0x81695C80, 0x7D6A5A14}},
    // the reference a string user takes: +1 on the header word (lwarx; addi 1; stwcx.)
    {0x822B5838, {0x2B040000, 0x419A0034, 0x548A801E, 0x7CE000A6, 0x7DA10164, 0x7D201828, 0x7D484B78, 0x7D00192D}},
    // SL_GetString(text, user): with user 0 the caller holds one reference
    {0x822B5CC8, {0x7C6B1B78, 0x894B0000, 0x396B0001, 0x2B0A0000, 0x409AFFF4, 0x7D635850, 0x38C00007, 0x396BFFFF}},
    // DB_FindXAssetHeader(type, name, allowCreateDefault)
    {0x821EEBF0, {0x7D8802A6, 0x483696BD, 0x9421FF30, 0x3D6082CB, 0x3AC00000, 0x7C751B78, 0x7C942378, 0x7CB22B78}},
};

bool g_classWatchSet = false;
const ScriptFile *g_classScript = nullptr; // the asset the positions were last taken from (logged on a change)
const char *g_classRefusal = nullptr;     // the last reason nothing is watched (logged on a change)
uint32_t g_standIn[MAX_WEAPONS];          // per pack weapon: its stand-in's string number (one reference held)
volatile uint32_t g_classPassed[MAX_WEAPONS][wp::CLASS_CHECK_COUNT]; // script thread
uint32_t g_classLogged[MAX_WEAPONS][wp::CLASS_CHECK_COUNT];
volatile uint32_t g_classRefsLeft = 0; // a pack name's reference left (it had no other)
uint32_t g_classRefsLeftLogged = 0;
unsigned g_classLines = 0;

bool ClassCodeMatches()
{
    for (unsigned i = 0; i < ARRAYSIZE(CLASS_CHECK_CODE); ++i)
    {
        const uint32_t *code = reinterpret_cast<const uint32_t *>(CLASS_CHECK_CODE[i].address);
        if (!MmIsAddressValid(const_cast<uint32_t *>(code)) ||
            std::memcmp(code, CLASS_CHECK_CODE[i].words, sizeof(CLASS_CHECK_CODE[i].words)) != 0)
            return false;
    }
    return true;
}

void ClassWatchRefused(const ScriptFile *script, const char *why)
{
    g_classScript = script;
    if (why != g_classRefusal)
        Log("class weapon checks not watched at this map: %s; a class with a pack weapon gets the class table's "
            "default weapon",
            why);
    g_classRefusal = why;
}

// At each script load (script_replace.cpp, the script machine stopped): the two checks of the loaded class script.
unsigned ResolveClassChecks(const unsigned char **positions, unsigned capacity)
{
    if (!g_added || !g_weapons || capacity < wp::CLASS_CHECK_COUNT)
        return 0;
    if (!ClassCodeMatches())
    {
        ClassWatchRefused(nullptr, "unexpected code in the game's string or asset routines");
        return 0;
    }
    const ScriptFile *script =
        static_cast<const ScriptFile *>(DB_FindXAssetHeader(TYPE_SCRIPTFILE, wp::CLASS_SCRIPT, 0));
    if (!script || !Valid(script, sizeof(ScriptFile)) || !script->bytecode ||
        script->bytecodeLen != wp::CLASS_SCRIPT_BYTECODE || !Valid(script->bytecode, script->bytecodeLen) ||
        !wp::ClassChecksMatch(script->bytecode, script->bytecodeLen))
    {
        ClassWatchRefused(script, "the class script (maps/mp/gametypes/_class) is not the one of the TU24 patch zone");
        return 0;
    }
    unsigned standIns = 0;
    for (unsigned i = 0; i < g_weaponCount && i < MAX_WEAPONS; ++i)
    {
        const Weapon &w = g_weapons[i];
        if (w.state != WEAPON_ADDED)
            continue;
        const char *const name = wp::ClassCheckStandIn(w.e.category);
        // Taken once per launch and held: the number stays that string's while a reference is held.
        if (name && !g_standIn[i])
            g_standIn[i] = static_cast<uint32_t>(SL_GetString(name, 0));
        if (g_standIn[i])
            ++standIns;
    }
    for (unsigned k = 0; k < wp::CLASS_CHECK_COUNT; ++k)
        positions[k] = script->bytecode + wp::CLASS_CHECKS[k].offset;
    if (script != g_classScript || g_classRefusal)
    {
        Log("class weapon checks watched: primary at %08X, secondary at %08X (class script %d bytes of bytecode); %u "
            "pack weapon(s) pass them as a stock weapon of their class",
            static_cast<unsigned>(reinterpret_cast<uint32_t>(positions[0])),
            static_cast<unsigned>(reinterpret_cast<uint32_t>(positions[1])), script->bytecodeLen, standIns);
        for (unsigned i = 0; i < g_weaponCount && i < MAX_WEAPONS; ++i)
            if (g_weapons[i].state == WEAPON_ADDED)
            {
                const char *const name = wp::ClassCheckStandIn(g_weapons[i].e.category);
                Log("  %s (%s) is checked as %s", g_weapons[i].e.base, g_weapons[i].e.category,
                    name && g_standIn[i] ? name : "nothing: no stand-in for its class, the checks refuse it");
            }
    }
    g_classScript = script;
    g_classRefusal = nullptr;
    return wp::CLASS_CHECK_COUNT;
}

// Script thread, inside the script machine, as one of the two checks is entered (script_replace.h). Integers only.
void ClassCheckFilter(unsigned index, ScriptStackValue *top)
{
    if (index >= wp::CLASS_CHECK_COUNT || top->type != SCRIPT_STRING || !g_weapons)
        return;
    const char *const table = *SL_TABLE;
    if (!table)
        return;
    const uint32_t id = top->value;
    const char *const entry = table + id * SL_ENTRY;
    for (unsigned i = 0; i < g_weaponCount && i < MAX_WEAPONS; ++i)
    {
        const Weapon &w = g_weapons[i];
        if (w.state != WEAPON_ADDED || !wp::SameWeaponName(w.e.base, entry + 4))
            continue;
        const uint32_t standIn = g_standIn[i];
        if (!standIn)
            return; // no stand-in for its class: the check refuses it, as before
        // The parameter's reference moves to the stand-in (the game drops it when the check returns).
        InterlockedIncrement(reinterpret_cast<volatile LONG *>(const_cast<char *>(table + standIn * SL_ENTRY)));
        top->value = standIn;
        volatile LONG *const header = reinterpret_cast<volatile LONG *>(const_cast<char *>(entry));
        for (;;)
        {
            const LONG old = *header;
            uint32_t next = 0;
            if (!wp::RefDropKeepsOne(static_cast<uint32_t>(old), next))
            {
                ++g_classRefsLeft;
                break;
            }
            if (InterlockedCompareExchange(header, static_cast<LONG>(next), old) == old)
                break;
        }
        ++g_classPassed[i][index];
        return;
    }
}

// Frame thread: the watch once a pack weapon is added, and a line when a pack weapon passed a check.
void WatchClassChecks()
{
    if (!g_added || !g_weapons)
        return;
    if (!g_classWatchSet)
    {
        ScriptEntryWatchSet(ResolveClassChecks, ClassCheckFilter);
        g_classWatchSet = true;
        Log("class weapon checks: from the next map load, the class script checks a pack weapon as a stock weapon of "
            "its class (the class keeps the pack weapon)");
    }
    for (unsigned i = 0; i < g_weaponCount && i < MAX_WEAPONS; ++i)
        for (unsigned k = 0; k < wp::CLASS_CHECK_COUNT; ++k)
        {
            const uint32_t passed = g_classPassed[i][k];
            if (passed == g_classLogged[i][k] || g_classLines >= 24)
                continue;
            ++g_classLines;
            g_classLogged[i][k] = passed;
            Log("class weapon check: %s passed the %s check as %s (%u time(s) this launch)", g_weapons[i].e.base,
                wp::CLASS_CHECKS[k].what, wp::ClassCheckStandIn(g_weapons[i].e.category), passed);
        }
    const uint32_t left = g_classRefsLeft;
    if (left != g_classRefsLeftLogged && g_classLines < 24)
    {
        ++g_classLines;
        g_classRefsLeftLogged = left;
        Log("class weapon check: %u pack name reference(s) left in place (the name had no other reference)", left);
    }
}

void ResetClassChecks()
{
    if (g_classWatchSet)
        ScriptEntryWatchClear();
    g_classWatchSet = false;
    g_classScript = nullptr;
    g_classRefusal = nullptr;
    std::memset(g_standIn, 0, sizeof(g_standIn));
    std::memset(const_cast<uint32_t *>(&g_classPassed[0][0]), 0, sizeof(g_classPassed));
    std::memset(g_classLogged, 0, sizeof(g_classLogged));
    g_classRefsLeft = 0;
    g_classRefsLeftLogged = 0;
    g_classLines = 0;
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

// The memory for filled slots: blocks of title memory (whole pages, TitleAlloc) taken only when a pack weapon is
// listed, kept until the menus they were written into are gone (the frontend menus are loaded again after a match).
// A test build took 64 KB heap blocks up to 1 MB with no look at the title memory. The frontend had about 126 free
// 4 KB title pages then (no packs: 125 and 108 at the match transitions; 161 in the latest runs). That build left 30
// and then 12 (its table copies, about 190 KB, and four 64 KB slot blocks; the fifth block was refused by the heap,
// logged as the 1 MB cap), and the Private Match class editor then froze. So a block is taken only while
// TITLE_FLOOR_PAGES (256 KB, five times the 12 pages that build ran matches on) stay free after it, and the copies are
// capped at ARENA_BLOCKS blocks.
// Earlier builds took the table copies and these blocks from the plugin's heap, which grows 64 KB at a time (the
// 160 KB unlock table copy cost 64 pages, 125 -> 61, and no list could be filled under the floor); in
// whole pages the copies cost 47.
const unsigned ARENA_BLOCK = 16 * 1024;
const unsigned ARENA_BLOCKS = 16; // 256 KB at most
// Taken once, used again: a refill after the menus are loaded again takes no new title memory while the same lists
// fit in the blocks already taken (the title pages drift below the floor during a session: Live, Private Match).
wp::SlotArena<ARENA_BLOCKS, ARENA_BLOCK> g_arena;
const char *g_allocWhy = nullptr;
unsigned g_allocPages = 0;

// A new block of title memory, only while the game keeps its floor of free title pages after it.
char *NewArenaBlock(void *, const char **why)
{
    const unsigned pages = TitlePagesFree();
    g_allocPages = pages;
    if (pages < TITLE_FLOOR_PAGES + ARENA_BLOCK / 4096u)
    {
        *why = "title memory is low";
        return nullptr;
    }
    char *block = static_cast<char *>(TitleAlloc(ARENA_BLOCK));
    if (!block)
        *why = "the title pool refused a block";
    return block;
}

void *Alloc(size_t bytes)
{
    return g_arena.Alloc(bytes, NewArenaBlock, nullptr, &g_allocWhy);
}

typedef wp::SlotFill Fill;
const unsigned MAX_FILLS = 48;
Fill *g_fills = nullptr; // [MAX_FILLS], in the packs' block
unsigned g_fillCount = 0;
typedef wp::SlotWrite Write;
// A filled slot writes 12 or 13 fields (test build logs), and the slot memory holds about nine slots.
const unsigned MAX_WRITES = 384;
const unsigned LIST_WRITES = 128; // one list's writes, gathered behind the written ones before any is written
Write *g_writes = nullptr; // [MAX_WRITES], in the packs' block
unsigned g_writeCount = 0;
uint32_t g_menuSignature = 0;
unsigned g_menuLines = 0;

void MenuLog(const char *format, ...)
{
    if (g_menuLines >= 160) // the boot fill and a few refills (each menu reload logs about 14 lines)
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
        Write *const writes = g_writes + g_writeCount;
        const unsigned writeCapacity = (std::min)(LIST_WRITES, MAX_WRITES - g_writeCount);
        unsigned count = 0;
        const wp::SlotArena<ARENA_BLOCKS, ARENA_BLOCK>::Mark listMark = g_arena.Here();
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
            // the title memory is checked before each copy that needs a new block (and again when a block is
            // taken); a copy into the blocks already taken costs no title memory
            const unsigned pages = TitlePagesFree();
            if (pages < TITLE_FLOOR_PAGES && !g_arena.OwnedFree())
            {
                failWeapon = w.e.name, failMemory = true;
                g_allocPages = pages;
                failWhy = "title memory is low";
                break;
            }
            const unsigned bytesBefore = g_arena.bytes;
            const unsigned first = count;
            g_allocWhy = nullptr;
            Merge m = {weaponOf[used], w.e.base, false, nullptr, false};
            for (int k = 0; k < stride && !m.fail; ++k)
                if (!MergeItem(m, items[head + used * stride + k], items[head + target * stride + k], writes, count,
                               writeCapacity) &&
                    !m.fail)
                    m.Fail("the write record is full"); // never a slot with some items left out
            if (!m.fail && count == first)
                m.Fail("nothing to change");
            if (m.fail)
            {
                failWeapon = w.e.name, failWhy = m.why ? m.why : "the copy failed", failMemory = m.memory;
                break;
            }
            Planned &pl = planned[plannedCount++];
            pl.weapon = wi, pl.target = target, pl.first = first, pl.count = count - first;
            pl.bytes = g_arena.bytes - bytesBefore;
            weaponOf[target] = w.e.base;
        }
        if (failWhy)
        {
            g_arena.Rewind(listMark);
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
        // everything is allocated and gathered (the writes already stand behind the record): write the list
        for (unsigned q = 0; q < plannedCount; ++q)
        {
            const Planned &pl = planned[q];
            Fill &f = g_fills[g_fillCount++];
            f.menu = menu;
            f.field = writes[pl.first].field; // the button item's first written field marks the fill
            f.value = writes[pl.first].value;
            f.weapon = pl.weapon;
            f.writeFirst = g_writeCount + pl.first;
            f.writeCount = pl.count;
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
    if (!g_added || !stats || !g_writes || !g_fills)
        return;
    if (!g_recipesExtended)
    {
        // a listed pack weapon would be looked up in the match rules' weapon enum (Private Match), which lacks it
        if (!g_recipesLogged)
            MenuLog("Create-a-Class lists left as they are: %s",
                    g_recipesWhy ? g_recipesWhy : "the match rules weapon enum has no pack slots");
        g_recipesLogged = true;
        return;
    }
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
    bool alive[MAX_FILLS];
    unsigned stillFilled = 0;
    for (unsigned i = 0; i < g_fillCount; ++i)
    {
        alive[i] = StillFilled(g_fills[i]);
        stillFilled += alive[i] ? 1u : 0u;
    }
    if (signature == g_menuSignature && stillFilled == g_fillCount)
        return;
    const unsigned fillsSeen = g_fillCount;
    const int change = wp::ReconcileFills(g_fills, g_fillCount, alive, g_writes, g_writeCount, g_arena);
    if (change == 1)
        // the menus were loaded again: the earlier fills are gone with them, and so is every use of their copies
        MenuLog("frontend menus loaded again: filling the free slots again in the %u block(s) already taken (%u of "
                "%u, no new title memory while the same lists fit)",
                g_arena.taken, g_arena.taken, ARENA_BLOCKS);
    else if (change == 2)
        MenuLog("menu copies: %u of %u filled slot(s) still in place; the records of the others (menus that are gone) "
                "are dropped, their copies stay until no filled slot is left",
                g_fillCount, fillsSeen);
    g_menuSignature = signature;
    const unsigned fillsBefore = g_fillCount, bytesBefore = g_arena.bytes, takenBefore = g_arena.taken,
                   pagesBefore = TitlePagesFree();
    for (unsigned i = 0; i < n; ++i)
        if (Valid(reinterpret_cast<const void *>(menus[i]), 188))
            FillMenu(menus[i], stats);
    if (g_fillCount != fillsBefore)
        MenuLog("menu copies: %u slot(s) filled now, %u bytes (%u in all; %u of %u blocks of 16 KB taken, %u new%s); "
                "title pages %u before, %u after (%u kept)",
                g_fillCount - fillsBefore, g_arena.bytes - bytesBefore, g_arena.bytes, g_arena.taken, ARENA_BLOCKS,
                g_arena.taken - takenBefore,
                takenBefore && g_arena.taken == takenBefore ? ": the blocks already taken were used again" : "",
                pagesBefore, TitlePagesFree(), TITLE_FLOOR_PAGES);
}
// The packs' block: every record in one piece of title memory (about 38 KB, 10 pages).
struct Carve
{
    size_t at;
    template <class T> size_t Take(unsigned count)
    {
        at = (at + 7u) & ~static_cast<size_t>(7u);
        const size_t here = at;
        at += sizeof(T) * count;
        return here;
    }
};

// Drops every pointer into title memory (the memory itself is the title's and is left alone).
void DropBlock()
{
    InterlockedExchange(&g_ready, 0);
    g_packs = nullptr;
    g_weapons = nullptr;
    g_state = nullptr;
    g_slotInstalled = nullptr;
    g_enumEntries = nullptr;
    g_recipeEnums = nullptr;
    g_recipeEntries = nullptr;
    g_recipeEnumCount = 0;
    g_slotNames = nullptr;
    g_fallbackNames = nullptr;
    g_attachmentRefusal = nullptr;
    g_memoryReason = nullptr;
    g_zoneMemory = nullptr;
    g_fills = nullptr;
    g_writes = nullptr;
    g_packCount = g_loadCount = g_weaponCount = g_stateCount = g_zoneMemoryCount = 0;
    g_fillCount = g_writeCount = 0;
    g_arena.Clear();
}

// The first time the frontend asks for the pack zones, on the frame thread: takes the packs' block from title memory
// and reads the slot record, the zone memory record and the packs weapons_on names. False while there is nothing to
// do (weapons_on names nothing) or it could not be done; the plugin's constructor, a system thread, never comes here.
bool Prepare()
{
    if (!g_wanted || g_prepareFailed)
        return false;
    if (g_ready)
        return true;
    if (KeGetCurrentProcessType() != PROCESS_TITLE)
        return false;
    unsigned titleBefore = 0, systemBefore = 0;
    PagesFree(titleBefore, systemBefore);
    Carve c = {0};
    const size_t packs = c.Take<Pack>(MAX_PACKS), weapons = c.Take<Weapon>(MAX_WEAPONS),
                 state = c.Take<wp::StateEntry>(wp::MAX_SLOTS), installed = c.Take<bool>(wp::MAX_SLOTS),
                 entries = c.Take<format::EnumEntry>(ENUM_CAPACITY),
                 recipeEnums = c.Take<RecipeEnum>(MAX_RECIPE_DEFS),
                 recipeEntries = c.Take<format::EnumEntry>(MAX_RECIPE_DEFS * RECIPE_ENUM_CAPACITY),
                 names = c.Take<const char *>(wp::MAX_SLOTS),
                 fallbacks = c.Take<char[wp::FIELD_CAPACITY]>(wp::MAX_SLOTS),
                 attachment = c.Take<char[96]>(MAX_WEAPONS), reason = c.Take<char[192]>(MAX_PACKS),
                 zones = c.Take<ZoneMemory>(MAX_ZONE_MEMORY), fills = c.Take<Fill>(MAX_FILLS),
                 writes = c.Take<Write>(MAX_WRITES);
    const unsigned pages = PagesOf(c.at);
    char *block = titleBefore >= pages + PACK_TITLE_PAGES + TITLE_FLOOR_PAGES ? static_cast<char *>(TitleAlloc(c.at))
                                                                               : nullptr;
    if (!block)
    {
        g_prepareFailed = true;
        Log("no pack is loaded: %u title pages free, and the packs need %u for their records, %u for the table copies "
            "and %u kept free",
            titleBefore, pages, PACK_TITLE_PAGES, TITLE_FLOOR_PAGES);
        return false;
    }
    g_packs = reinterpret_cast<Pack *>(block + packs);
    g_weapons = reinterpret_cast<Weapon *>(block + weapons);
    g_state = reinterpret_cast<wp::StateEntry *>(block + state);
    g_slotInstalled = reinterpret_cast<bool *>(block + installed);
    g_enumEntries = reinterpret_cast<format::EnumEntry *>(block + entries);
    g_recipeEnums = reinterpret_cast<RecipeEnum *>(block + recipeEnums);
    g_recipeEntries = reinterpret_cast<format::EnumEntry *>(block + recipeEntries);
    g_slotNames = reinterpret_cast<const char **>(block + names);
    g_fallbackNames = reinterpret_cast<char (*)[wp::FIELD_CAPACITY]>(block + fallbacks);
    g_attachmentRefusal = reinterpret_cast<char (*)[96]>(block + attachment);
    g_memoryReason = reinterpret_cast<char (*)[192]>(block + reason);
    g_zoneMemory = reinterpret_cast<ZoneMemory *>(block + zones);
    g_fills = reinterpret_cast<Fill *>(block + fills);
    g_writes = reinterpret_cast<Write *>(block + writes);
    ReadState();
    ReadZoneMemory();
    ReadPacks();
    g_scanWanted = false;
    for (unsigned k = 0; k < g_stateCount; ++k)
        g_scanWanted = g_scanWanted || (g_state[k].used && !Installed(g_state[k].base));
    unsigned titleAfter = 0, systemAfter = 0;
    PagesFree(titleAfter, systemAfter);
    Log("%u pack(s) read, %u weapon(s) named, %u recorded slot(s); records: %u bytes of title memory (title pages %u "
        "-> %u, system pages %u -> %u)",
        g_packCount, g_weaponCount, g_stateCount, static_cast<unsigned>(c.at), titleBefore, titleAfter, systemBefore,
        systemAfter);
    __sync();
    InterlockedExchange(&g_ready, 1);
    return true;
}
} // namespace

// Plugin start (the Overrides constructor, a system thread): nothing is read and nothing is taken here. A block
// taken on this thread, and every static record of this file, would come out of the system pool.
void WeaponPacksRead()
{
    ResetClassChecks();
    DropBlock();
    g_prepareFailed = false;
    g_stateChanged = false;
    g_decided = false;
    g_added = 0;
    g_logLines = 0;
    g_scanDone = 0;
    g_scanChanged = 0;
    g_scanWanted = false;
    g_zoneMemoryChanged = false;
    g_statsTable = g_unlockTable = nullptr;
    g_statsCells = g_statsStock = g_unlockCells = g_unlockStock = nullptr;
    g_statsBytes = g_unlockBytes = g_packZoneBytes = 0;
    g_statsRefused = g_unlockRefused = g_tablesRefused = false;
    g_enum = nullptr;
    g_enumStock = nullptr;
    g_enumStockCount = 0;
    g_recipesDone = g_recipesExtended = g_recipesLogged = false;
    g_recipesWhy = nullptr;
    g_weaponField[0] = g_setupField[0] = '\0';
    g_classArrayCount = 0;
    g_playerDef = nullptr;
    g_menuSignature = 0;
    g_menuLines = 0;
    g_blockedLines = 0;
    g_wanted = Config::GetWeaponsOnCount() != 0;
    if (g_wanted)
    {
        Log("weapons_on names %u entr%s: the packs are read at the frontend, into title memory", Config::GetWeaponsOnCount(),
            Config::GetWeaponsOnCount() == 1 ? "y" : "ies");
        return;
    }
    const unsigned folders = CountPackFolders();
    if (folders)
        Log("%u pack folder(s) installed, none loaded: a pack loads only when codxe.json \"weapons_on\" names it (or "
            "one of its weapons); nothing of the packs is read, hooked or changed",
            folders);
}

unsigned WeaponPacksZoneCount()
{
    return Prepare() ? g_loadCount : 0u;
}

const char *WeaponPacksZoneAt(unsigned index)
{
    return g_ready && index < g_loadCount ? g_packs[g_loadOrder[index]].zone : "";
}

const char *WeaponPacksLabelAt(unsigned index)
{
    return g_ready && index < g_loadCount ? g_packs[g_loadOrder[index]].folder : "";
}

bool WeaponPacksZonePath(const char *zone, char *path, size_t capacity)
{
    if (!g_ready)
        return false;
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
    // Without a pack zone to load nothing is looked up or changed: no table, no enum, no hook. A slot record alone
    // (its packs not named in weapons_on, or refused) changes nothing either.
    if (!find || !Prepare())
        return;
    if (g_zoneMemoryChanged)
        WriteZoneMemory();
    g_zoneMemoryChanged = false;
    if (!g_loadCount || (g_decided && !g_added))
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
    if (!g_decided)
    {
        if (!Decide(find, user, zonesSettled, stats, unlocks, e))
            return;
        g_decided = true;
        if (!g_added)
        {
            Log("no pack weapon was added: no table, no player data entry and no hook is changed");
            return;
        }
    }
    // Both table copies or nothing: a weapon with a statsTable row and no unlock row, or a player data entry and no
    // row, is never left behind.
    if (!TablesFit(stats, unlocks))
        return;
    FindClassFields(set, e);
    ApplyStats(stats);
    ApplyUnlocks(unlocks);
    if (stats->values != g_statsCells || unlocks->values != g_unlockCells)
        return;
    InstallGuard();
    WatchClassChecks();
    if (InterlockedExchange(&g_scanChanged, 0))
        WriteState();
    ApplyEnum(e, stats, unlocks);
    ApplyRecipes(find, user);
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

bool WeaponPacksPagesFree(unsigned &title, unsigned &system)
{
    return PagesFree(title, system);
}

unsigned WeaponPacksSystemPagesLow()
{
    return g_poolLow;
}

int g_liveStartTook = 0;
bool g_liveMenuChecked = false;
DWORD g_liveFirstFrame = 0;

void WeaponPacksResetSystemPagesLow()
{
    g_poolLow = 0;
    g_poolLowLines = 0;
    g_liveStartTook = 0;
    g_liveMenuChecked = false;
    g_liveFirstFrame = 0;
}

void WeaponPacksLiveCheckStart(unsigned before, unsigned after)
{
    g_liveStartTook = static_cast<int>(before) - static_cast<int>(after);
    if (g_liveStartTook > static_cast<int>(CODXE_LIVE_INIT_MAX_PAGES))
        codxe_log::Print("[codxe][IW5][Memory] Live check FAILED at start: CodXe took %d system pages (limit %u). This "
                         "build is not safe for Xbox Live sign-in\n",
                         g_liveStartTook, CODXE_LIVE_INIT_MAX_PAGES);
}

void WeaponPacksLiveCheckMenu()
{
    // Later main menus (after a match, after a sign-in) have what Xbox Live and the guide left: only the first counts.
    if (g_liveMenuChecked)
        return;
    unsigned title = 0, system = 0;
    if (!PagesFree(title, system))
        return;
    g_liveMenuChecked = true;
    // The frontend is up: the notices of user mistakes found at start (codxe.json, mods, usermaps) are shown now.
    xbox::NoticesShow();
    // ok: the comfortable level; low: logged only (a relaunch without a reboot); FAILED: a real risk, the player is told.
    const bool failed =
        system < CODXE_LIVE_RISK_PAGES || g_liveStartTook > static_cast<int>(CODXE_LIVE_INIT_MAX_PAGES);
    const char *verdict = failed ? "FAILED" : system >= CODXE_LIVE_FLOOR_PAGES ? "ok" : "low";
    codxe_log::Print("[codxe][IW5][Memory] Live check %s: %u system pages free at the main menu (floor %u, risk below "
                     "%u), CodXe took %d at start (limit %u), lowest %u\n",
                     verdict, system, CODXE_LIVE_FLOOR_PAGES, CODXE_LIVE_RISK_PAGES, g_liveStartTook,
                     CODXE_LIVE_INIT_MAX_PAGES, g_poolLow);
    if (failed)
    {
        char text[112];
        _snprintf_s(text, sizeof(text), _TRUNCATE,
                    "system memory is low (%u pages free). If Xbox LIVE sign-in fails, restart the console.", system);
        xbox::Notify(text);
    }
}

// System pool watch (frame thread, every 5 s): a change of the free system pages is logged, with where the title
// is. CodXe takes no system-pool block (the custom maps page arena is title memory, from the game's pool), so a drop
// is taken by someone else (XAM, the guide, Xbox Live sign-in) or by CodXe's heap, and is logged as found. The
// low-water mark (the fewest free system pages seen this launch, by any page count CodXe reads) is sampled every
// 250 ms here, logged at each new low below POOL_LOW_LOG_PAGES, and carried in every [Memory] line.
const unsigned POOL_LOW_LOG_PAGES = 300;
unsigned g_poolLast = 0, g_poolLines = 0;
DWORD g_poolTick = 0, g_poolLowTick = 0;
// The Live check does not wait for the custom maps page (its "main menu" line): LIVE_CHECK_LATEST_MS after the first
// frame of a launch it is made anyway, at the frontend.
const DWORD LIVE_CHECK_LATEST_MS = 30000;

void WeaponPacksWatchSystemPool(bool match)
{
    const DWORD now = GetTickCount();
    if (!g_liveMenuChecked)
    {
        if (!g_liveFirstFrame)
            g_liveFirstFrame = now ? now : 1u;
        else if (!match && now - g_liveFirstFrame >= LIVE_CHECK_LATEST_MS)
            WeaponPacksLiveCheckMenu();
    }
    if (now - g_poolLowTick >= 250u)
    {
        g_poolLowTick = now;
        unsigned title = 0, system = 0;
        const unsigned before = g_poolLow;
        if (PagesFree(title, system) && g_poolLow < before && g_poolLow < POOL_LOW_LOG_PAGES && g_poolLowLines < 64u)
        {
            ++g_poolLowLines;
            codxe_log::Print("[codxe][IW5][Memory] system pages low-water mark: %u free (was %u), %s; title pages %u "
                             "free\n",
                             g_poolLow, before, match ? "in a match" : "at the frontend", title);
        }
    }
    if (now - g_poolTick < 5000u)
        return;
    g_poolTick = now;
    unsigned title = 0, system = 0;
    if (!PagesFree(title, system))
        return;
    if (g_poolLast && system != g_poolLast && g_poolLines < 200u)
    {
        ++g_poolLines;
        WeaponPacksLogMemory(match ? "system pages changed, in a match" : "system pages changed, at the frontend");
    }
    g_poolLast = system;
}

void WeaponPacksLogMemory(const char *when)
{
    unsigned title = 0, system = 0, zone = 0;
    PagesFree(title, system);
    const bool known = WeaponPacksZoneMemoryFree(zone);
    codxe_log::Print("[codxe][IW5][Memory] %s: system pages %u free (lowest %u), title pages %u free, zone memory %s%u "
                     "KB free (process type %u)\n",
                     when ? when : "?", system, g_poolLow, title, known ? "" : "(not read) ", zone / 1024u,
                     static_cast<unsigned>(KeGetCurrentProcessType()));
}

// The budget check before a pack zone is requested (frame thread). All three must hold, else the pack is refused
// with a log line and its weapons are left out:
// - system pages: SYSTEM_FLOOR_PAGES free (the dashboard, the guide, the profile pages and Xbox Live sign-in);
// - title pages: the table copies and the floor of the Create-a-Class copies;
// - zone memory: what the zone needs (learned at an earlier load, else twice its mod.ff), and weapons_keep_free_mb
//   left free after it for the map of a match. Every pack let in before counts, loaded or still loading.
bool WeaponPacksZoneAllowed(const char *zone, unsigned freeBytes, bool known)
{
    if (!g_ready)
        return true;
    for (unsigned i = 0; zone && i < g_packCount; ++i)
    {
        Pack &p = g_packs[i];
        if (!p.load || _stricmp(p.zone, zone) != 0)
            continue;
        const ZoneMemory *learned = FindZoneMemory(p.folder);
        const unsigned need = learned ? learned->bytes : p.fileBytes * 2u;
        const unsigned keep = Config::GetWeaponsKeepFreeMb() << 20;
        unsigned title = 0, system = 0;
        PagesFree(title, system);
        char *reason = g_memoryReason[i % MAX_PACKS];
        const size_t capacity = sizeof(g_memoryReason[0]);
        reason[0] = '\0';
        if (system < SYSTEM_FLOOR_PAGES)
            _snprintf_s(reason, capacity, _TRUNCATE,
                        "its pack zone was not loaded: %u system pages are free and %u are kept for the dashboard, the "
                        "guide and Xbox Live",
                        system, SYSTEM_FLOOR_PAGES);
        else if (title < PACK_TITLE_PAGES + TITLE_FLOOR_PAGES && !g_statsCells)
            _snprintf_s(reason, capacity, _TRUNCATE,
                        "its pack zone was not loaded: %u title pages are free; the table copies need %u and %u are "
                        "kept",
                        title, PACK_TITLE_PAGES, TITLE_FLOOR_PAGES);
        else if (!known)
            _snprintf_s(reason, capacity, _TRUNCATE,
                        "its pack zone was not loaded: the zone memory does not read as expected (not the TU24 title)");
        else if (freeBytes < need || freeBytes - need < keep)
            _snprintf_s(reason, capacity, _TRUNCATE,
                        "its pack zone was not loaded: it needs %u KB of zone memory (%s), %u KB are free and %u MB "
                        "are kept for the map (weapons_keep_free_mb)",
                        need / 1024, learned ? "learned" : "estimate", freeBytes / 1024, keep >> 20);
        if (!reason[0])
        {
            g_packZoneBytes += need;
            Log("pack %s: zone needs %u KB (%s); %u KB free, %u MB kept; system pages %u (%u kept), title pages %u "
                "(%u kept): loads (pack zones so far: %u KB)",
                p.folder, need / 1024, learned ? "learned at an earlier load" : "estimate: twice mod.ff",
                freeBytes / 1024, keep >> 20, system, SYSTEM_FLOOR_PAGES, title, PACK_TITLE_PAGES + TITLE_FLOOR_PAGES,
                g_packZoneBytes / 1024);
            return true;
        }
        p.memoryRefusal = reason;
        Log("pack %s refused: %s", p.folder, reason);
        return false;
    }
    return true;
}

void WeaponPacksNoteZoneMemory(const char *label, unsigned used)
{
    // The record is kept only while packs are wanted: without them nothing is written to the state folder.
    if (!g_ready || !label || !label[0] || !used)
        return;
    ZoneMemory *z = const_cast<ZoneMemory *>(FindZoneMemory(label));
    if (!z && g_zoneMemoryCount < MAX_ZONE_MEMORY)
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
    ResetClassChecks();
    if (g_guardInstalled)
    {
        g_allowedDetour.Remove();
        g_setDetour.Remove();
        g_getDetour.Remove();
    }
    g_guardInstalled = false;
    unsigned restored = 0;
    // menu fields still holding a copy (the copies themselves are left allocated: a menu may still be drawing)
    // (the record is title memory: read only while it is still there)
    for (unsigned i = g_writeCount; g_writes && Valid(g_writes, sizeof(Write) * MAX_WRITES) && i-- > 0;)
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
    if (g_enum && g_enumEntries && Valid(g_enum, sizeof(SdEnum)) && g_enum->entries == g_enumEntries)
    {
        g_enum->entryCount = g_enumStockCount;
        __sync();
        g_enum->entries = g_enumStock;
        ++restored;
    }
    for (unsigned i = 0; g_recipeEnums && i < g_recipeEnumCount && i < MAX_RECIPE_DEFS &&
                         Valid(&g_recipeEnums[i], sizeof(RecipeEnum));
         ++i)
    {
        const RecipeEnum &r = g_recipeEnums[i];
        if (r.e && Valid(r.e, sizeof(SdEnum)) && r.e->entries == r.entries)
        {
            r.e->entryCount = r.stockCount;
            __sync();
            r.e->entries = r.stock;
            ++restored;
        }
    }
    if (g_statsTable && g_statsCells && Valid(g_statsTable, sizeof(StringTableAsset)) &&
        g_statsTable->values == g_statsCells)
    {
        g_statsTable->rowCount = g_statsStockRows;
        __sync();
        g_statsTable->values = g_statsStock;
        ++restored;
    }
    if (g_unlockTable && g_unlockCells && Valid(g_unlockTable, sizeof(StringTableAsset)) &&
        g_unlockTable->values == g_unlockCells)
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
