#include "pch.h"
#include "common/log.h"
#include "camo_set.h"
#include "weapon_packs.h"

#include <cmath>
#include <cstdarg>

#include "common/config.h"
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

const int TYPE_MATERIAL = 0x5;
const int TYPE_LOCALIZE = 0x19;
const int TYPE_STRINGTABLE = 0x26;
const unsigned ROWS = 13;     // camoTable rows 1..13 (row 0 is "none")
const unsigned GOLD_ROW = 11; // gold is its own material in MW3 (a specular finish, not a pattern): it stays
const char CAMO_TABLE[] = "mp/camoTable.csv";
const char CAMO_DIR[] = "codxe:\\camos";

struct StringTableAsset
{
    const char *name;
    int columnCount;
    int rowCount;
    format::Cell *values;
};
struct LocalizeEntry
{
    const char *value;
    const char *name;
};

struct Choice
{
    char set[64];   // empty: MW3's own
    char camo[64];  // the camoTable name the set gives for this row
    char name[96];  // display name
    char description[160];
    float period;   // the camo's pattern period on a gun, inches (camos.json "period"; 0: MW3's scales stay)
    int copies;     // copies of the pattern the image holds (camos.json "copies")
    bool exp;       // the set's camos.json "exp_adjust": 1: the pattern image samples at 2x (made for that blend)
    LocalizeEntry *entries[2]; // the name and description entries written
    const char *stock[2];
    bool checked;
};
Choice g_rows[ROWS + 1];
unsigned g_lines = 0;

// The MW3 guns a set scales its camos on (camos.json "guns"): the camo materials' base name (mq/ or mqg/
// <base>_<camo>) and the inches one UV unit spans on the gun's view model.
struct Gun
{
    char base[32];
    float density;
};
const unsigned MAX_GUNS = 48;
Gun g_guns[MAX_GUNS];
unsigned g_gunCount = 0;

// The IW5 Xbox material (OpenAssetTools' IW5Xenon MaterialWire: the stored layout is the loaded one) and its
// constant table: name hash, the name's first 12 characters, the four floats.
struct MaterialConstantDef
{
    unsigned nameHash;
    char name[12];
    float literal[4];
};
struct MaterialAsset
{
    const char *name;
    unsigned char gameFlags, sortKey, textureAtlasRowCount, textureAtlasColumnCount;
    unsigned long long drawSurf;
    unsigned surfaceTypeBits, infoPadding;
    unsigned char stateBitsEntry[37];
    unsigned char textureCount, constantCount, stateBitsCount, stateFlags, cameraRegion, materialType,
        subMaterialCount;
    void *techniqueSet;
    void *textures;
    MaterialConstantDef *constants;
    void *states;
    const char **subMaterialNames;
};
static_assert(sizeof(MaterialConstantDef) == 32, "material constant layout");
static_assert(offsetof(MaterialAsset, constantCount) == 0x3E, "material layout");
static_assert(offsetof(MaterialAsset, constants) == 0x4C, "material layout");
static_assert(sizeof(MaterialAsset) == 0x58, "material layout");

void Log(const char *format, ...)
{
    if (g_lines >= 160)
        return;
    ++g_lines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][CamoSet] %s\n", text);
}

void Copy(char *out, size_t capacity, const char *text)
{
    strncpy_s(out, capacity, text ? text : "", _TRUNCATE);
}

// camos.json, read whole into the caller's buffer (the Overrides constructor's scratch: nothing is taken from the
// plugin's heap, which on this thread is the system pool, and nothing large is put on this thread's stack: a test
// build kept the 8 KB text there and the title hung on a black screen at start). False when the file is missing or does
// not fit.
bool ReadSmallFile(const char *path, char *data, size_t capacity, size_t &size)
{
    size = 0;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const DWORD bytes = GetFileSize(file, nullptr);
    DWORD read = 0;
    const bool ok = bytes != INVALID_FILE_SIZE && bytes < capacity && ReadFile(file, data, bytes, &read, nullptr) &&
                    read == bytes;
    CloseHandle(file);
    if (!ok)
        return false;
    data[bytes] = '\0';
    size = bytes;
    return true;
}

// One set's camos.json: {"camos": [{"row": 1, "camo": "classic", "name": "...", "description": "..."}, ...]}.
struct SetEntry
{
    int row;
    char camo[64];
    char name[96];
    char description[160];
    float period;
    int copies;
};

// camos.json "guns": {"<material base>": density, ...}, into g_guns (a base already there keeps its first value).
bool ReadGuns(wp::JsonReader &r)
{
    bool ok = r.Expect('{', "\"guns\" is not an object");
    while (ok && !r.Take('}'))
    {
        char base[64];
        float density = 0.0f;
        ok = r.String(base, sizeof(base)) && r.Expect(':', "':' expected") && r.Decimal(density);
        if (!ok)
            break;
        bool known = false;
        for (unsigned g = 0; g < g_gunCount && !known; ++g)
            known = _stricmp(g_guns[g].base, base) == 0;
        if (!known && g_gunCount < MAX_GUNS && density > 0.0f && std::strlen(base) < sizeof(g_guns[0].base))
        {
            Copy(g_guns[g_gunCount].base, sizeof(g_guns[0].base), base);
            g_guns[g_gunCount++].density = density;
        }
        if (ok && !r.Peek('}'))
            ok = r.Expect(',', "',' expected");
    }
    return ok;
}

bool ReadSet(const char *set, SetEntry *out, unsigned &count, char *text, size_t capacity, int &expAdjust)
{
    count = 0;
    expAdjust = 0;
    char path[192];
    _snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\%s\\camos.json", CAMO_DIR, set);
    size_t size = 0;
    if (!ReadSmallFile(path, text, capacity, size))
    {
        Log("camo set %s refused: no %s (or it is over 8 KB)", set, path);
        return false;
    }
    wp::JsonReader r(text, size);
    bool ok = r.Expect('{', "not an object");
    while (ok && !r.Take('}'))
    {
        char key[64];
        ok = r.String(key, sizeof(key)) && r.Expect(':', "':' expected");
        if (!ok)
            break;
        if (std::strcmp(key, "guns") == 0)
            ok = ReadGuns(r);
        else if (std::strcmp(key, "exp_adjust") == 0)
            ok = r.Number(expAdjust);
        else if (std::strcmp(key, "camos") != 0)
            ok = r.Skip();
        else
        {
            ok = r.Expect('[', "\"camos\" is not a list");
            while (ok && !r.Take(']'))
            {
                SetEntry e;
                std::memset(&e, 0, sizeof(e));
                ok = r.Expect('{', "a camo is not an object");
                while (ok && !r.Take('}'))
                {
                    char field[64];
                    ok = r.String(field, sizeof(field)) && r.Expect(':', "':' expected");
                    if (!ok)
                        break;
                    if (std::strcmp(field, "row") == 0)
                        ok = r.Number(e.row);
                    else if (std::strcmp(field, "camo") == 0)
                        ok = r.String(e.camo, sizeof(e.camo));
                    else if (std::strcmp(field, "name") == 0)
                        ok = r.String(e.name, sizeof(e.name));
                    else if (std::strcmp(field, "description") == 0)
                        ok = r.String(e.description, sizeof(e.description));
                    else if (std::strcmp(field, "period") == 0)
                        ok = r.Decimal(e.period);
                    else if (std::strcmp(field, "copies") == 0)
                        ok = r.Number(e.copies);
                    else
                        ok = r.Skip();
                    if (ok && !r.Peek('}'))
                        ok = r.Expect(',', "',' expected");
                }
                if (ok && count < ROWS)
                    out[count++] = e;
                if (ok && !r.Peek(']'))
                    ok = r.Expect(',', "',' expected");
            }
        }
        if (ok && !r.Peek('}'))
            ok = r.Expect(',', "',' expected");
    }
    if (!ok)
    {
        Log("camo set %s refused: camos.json: %s", set, r.Error() ? r.Error() : "not readable");
        return false;
    }
    return true;
}

bool PlainName(const char *s)
{
    if (!s || !s[0])
        return false;
    for (; *s; ++s)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_'))
            return false;
    return true;
}

// The set named for row (1..13): "camos" first, else "camo_set"; "" or "mw3" is MW3's own.
const char *SetForRow(unsigned row)
{
    if (Config::GetCamoCount())
        return row <= Config::GetCamoCount() ? Config::GetCamo(row - 1) : "";
    return Config::GetCamoSet();
}
} // namespace

void CamoSetRead()
{
    g_lines = 0;
    g_gunCount = 0;
    for (unsigned r = 0; r <= ROWS; ++r)
        std::memset(&g_rows[r], 0, sizeof(g_rows[r]));
    bool any = false;
    for (unsigned row = 1; row <= ROWS; ++row)
    {
        const char *set = SetForRow(row);
        any = any || (set[0] && _stricmp(set, "mw3") != 0);
    }
    if (!any)
    {
        if (Config::GetCamoCount() || Config::GetCamoSet()[0])
            Log("camo set: MW3's own camos");
        return;
    }
    // What the set costs the system pool (this is the constructor's thread) is logged below.
    unsigned titleBefore = 0, systemBefore = 0, images = 0;
    WeaponPacksPagesFree(titleBefore, systemBefore);
    // The constructor's scratch: camos.json in its first 8 KB, the parsed entries behind it (nothing large on the
    // stack of this thread).
    const size_t TEXT_BYTES = 8192;
    size_t scratchBytes = 0;
    char *const scratch = OverridesConstructorScratch(scratchBytes);
    const size_t entriesAt = (reinterpret_cast<size_t>(scratch) + TEXT_BYTES + 7u) & ~static_cast<size_t>(7u);
    SetEntry *const entries = reinterpret_cast<SetEntry *>(entriesAt);
    if (!scratch || entriesAt + sizeof(SetEntry) * ROWS > reinterpret_cast<size_t>(scratch) + scratchBytes)
    {
        Log("camo set not read: no scratch for camos.json");
        return;
    }
    Log("camo set read starts (camos.json into the constructor's scratch, nothing large on the stack; system pages "
        "%u free)",
        systemBefore);
    codxe_log::Flush();
    // each set once
    char done[ROWS][64];
    unsigned doneCount = 0;
    for (unsigned row = 1; row <= ROWS; ++row)
    {
        const char *set = SetForRow(row);
        if (!set[0] || _stricmp(set, "mw3") == 0)
            continue;
        bool seen = false;
        for (unsigned k = 0; k < doneCount && !seen; ++k)
            seen = _stricmp(done[k], set) == 0;
        if (seen)
            continue;
        Copy(done[doneCount++], sizeof(done[0]), set);
        if (!PlainName(set))
        {
            Log("camo set %s refused: not a folder name (a-z, 0-9, _)", set);
            continue;
        }
        unsigned count = 0;
        int expAdjust = 0;
        if (!ReadSet(set, entries, count, scratch, TEXT_BYTES, expAdjust))
            continue;
        for (unsigned k = 0; k < count; ++k)
        {
            const SetEntry &e = entries[k];
            if (e.row < 1 || e.row > static_cast<int>(ROWS) || !PlainName(e.camo))
            {
                Log("camo set %s: entry %u left out: a row from 1 to 13 and a camo name are needed", set, k + 1);
                continue;
            }
            const unsigned row = static_cast<unsigned>(e.row);
            const char *chosen = SetForRow(row);
            if (_stricmp(chosen, set) != 0)
                continue; // that row takes another set (or MW3's)
            if (row == GOLD_ROW)
            {
                Log("camo set %s: row %u (%s) left out: gold stays MW3's", set, row, e.camo);
                continue;
            }
            Choice &c = g_rows[row];
            Copy(c.set, sizeof(c.set), set);
            Copy(c.camo, sizeof(c.camo), e.camo);
            Copy(c.name, sizeof(c.name), e.name);
            Copy(c.description, sizeof(c.description), e.description);
            c.exp = expAdjust == 1;
            c.period = e.period > 0.0f ? e.period : 0.0f;
            c.copies = e.copies > 0 ? e.copies : 1;
        }
    }
    // The pictures, in two passes. First every row's pattern (weapon_camo_<camo>, what the guns tile) and swatch
    // (weapon_camo_menu_<camo>_sm, the square the camo menu draws for the selected camo through ui_camoskin_<camo>_sm):
    // 24 records are kept for these. Then the Create-a-Class band (weapon_camo_menu_<camo>, 408x152, drawn through
    // ui_camoskin_<camo> behind the class's weapon) in the loose-image records the mods and folders left free.
    for (unsigned pass = 0; pass < 2; ++pass)
        for (unsigned row = 1; row <= ROWS; ++row)
        {
            const Choice &c = g_rows[row];
            if (!c.set[0])
                continue;
            static const char *const kinds[3] = {"weapon_camo_%s", "weapon_camo_menu_%s_sm", "weapon_camo_menu_%s"};
            bool used[3] = {false, false, false};
            for (unsigned k = pass ? 2u : 0u; k < (pass ? 3u : 2u); ++k)
            {
                char asset[96], path[192];
                _snprintf_s(asset, sizeof(asset), _TRUNCATE, kinds[k], c.camo);
                _snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\%s\\%s.dds", CAMO_DIR, c.set, asset);
                used[k] = OverridesAddCamoImage(asset, path, k == 0 && c.exp);
                images += used[k] ? 1u : 0u;
            }
            if (!pass)
                Log("camo row %u (%s): set %s, %s%s%s", row, c.camo, c.set, c.name[0] ? c.name : "(no name)",
                    used[0] ? "" : ", pattern image not used", used[1] ? "" : ", menu swatch not used");
            else if (!used[2])
                Log("camo row %u (%s): Create-a-Class picture not used", row, c.camo);
        }
    for (unsigned row = 1; row <= ROWS; ++row)
        if (!g_rows[row].set[0])
            Log("camo row %u: MW3's own%s", row, row == GOLD_ROW ? " (gold always)" : "");
    unsigned scaled = 0;
    for (unsigned row = 1; row <= ROWS; ++row)
        scaled += g_rows[row].set[0] && g_rows[row].period > 0.0f ? 1u : 0u;
    Log("camo scale: %u gun(s) in the set's table, %u row(s) with a period: each gun's camo materials get detailScale "
        "= density / (copies * period), written in their own tables (no memory taken)",
        g_gunCount, scaled);
    unsigned titleAfter = 0, systemAfter = 0;
    WeaponPacksPagesFree(titleAfter, systemAfter);
    Log("camo set read ends: %u image(s) registered, no heap block taken; system pages %u -> %u", images,
        systemBefore, systemAfter);
    codxe_log::Flush();
}

namespace
{
// ---- Per-gun scale. MW3 tiles a camo's image at uv * detailScale, one value per camo material (mq/ and mqg/
// mtl_weapon_<gun>_<camo>): one image repeat spans 1 / detailScale UV units, density / detailScale inches on the gun,
// and an image holding k copies of the pattern shows one copy every density / (detailScale * k) inches. For the
// pattern to repeat every period inches (camos.json "period": one copy of the pattern; with "copies" 1 that is the
// whole image): detailScale = density / (copies * period). Nothing clamps it (Carbon Fiber's 128 weave tile gives
// 6 to 20). Gold (row 11), MW3's rows, and materials of guns not in the table (the BO2 weapon packs' own) are not
// changed.
// No memory is taken: the value is written into the material's own constant table. A table can be shared by several
// materials (the zone stores it as a reusable block), and sharing needs identical content: in common_mp (the only MP
// zone with these materials) the content groups that hold a camo material hold only camo materials of the table's
// guns, never gold or anything else (the camo set's builder checks this on the OAT dump; two groups span two guns:
// as50 with sa80, m60 with spas12). So a gun's camo materials are read together with those of every gun whose table
// has the same content, the tables they really share are found by pointer, and a table is written:
//   - with the one value all its materials want;
//   - with a compromise (geometric mean) when materials of different rows or guns share it, counted per row with the
//     largest size error;
//   - not at all when it is shared with a row the set does not replace (MW3's own scale stays there).
// Every pass two guns are looked at, every round again, so a material loaded again is scaled again.
struct ScaleCandidate
{
    MaterialAsset *material;
    MaterialConstantDef *table;
    unsigned count, index;
    float want; // < 0: a row the set does not replace, which keeps MW3's value
    unsigned char row, gun;
};
const unsigned MAX_GROUP_GUNS = 4, MAX_CANDIDATES = MAX_GROUP_GUNS * (ROWS - 1u) * 2u;
unsigned g_scaleCursor = 0;
// One round over the guns per zone list (the loaded zones' key, which changes only when a zone loads or is freed: the
// map load, the frontend's zones); then nothing until the list changes. A test build ran rounds without end: 100 to 200
// database lookups on the frame thread every pass, in the match too.
bool g_scaleSettled = false;
unsigned g_scaleZones = 0;
struct RowScale
{
    unsigned short exact, shared, keptStock, notLoaded, noConstant;
    float low, high, worst; // the scales written, the largest compromise error (ratio, >= 1)
    unsigned short loggedExact, loggedShared, loggedKept, loggedNoConstant;
} g_rowScale[ROWS + 1];
bool g_scaleRoundLogged = false;

unsigned HashNoCase(const char *s)
{
    unsigned hash = 0;
    for (; *s; ++s)
        hash = ((hash << 5u) + hash) ^ static_cast<unsigned>(static_cast<unsigned char>(*s) | 0x20u);
    return hash;
}

// The material of that name and its detailScale entry: 0 not loaded, 1 found, 2 no detailScale constant.
int FindScale(OverrideFindAsset find, void *user, const char *name, ScaleCandidate &c)
{
    MaterialAsset *m = static_cast<MaterialAsset *>(find(user, TYPE_MATERIAL, name));
    if (!m || !MmIsAddressValid(m) || !m->name || !MmIsAddressValid(const_cast<char *>(m->name)) ||
        _stricmp(m->name, name) != 0)
        return 0;
    const unsigned count = m->constantCount;
    MaterialConstantDef *const table = m->constants;
    if (!count || count > 32u || !table || !MmIsAddressValid(table) || !MmIsAddressValid(table + count - 1))
        return 2;
    static const unsigned DETAIL_SCALE = HashNoCase("detailScale");
    for (unsigned i = 0; i < count; ++i)
        if (table[i].nameHash == DETAIL_SCALE)
        {
            c.material = m;
            c.table = table;
            c.count = count;
            c.index = i;
            return 1;
        }
    return 2;
}

// The gun's camo materials (rows 1-13 less gold, both folders) into out; their wanted scale. Returns the number added.
// count: the misses go into the rows' numbers (the gun whose turn it is).
unsigned GunCandidates(OverrideFindAsset find, void *user, unsigned gunIndex, ScaleCandidate *out, unsigned room,
                       bool count)
{
    const Gun &gun = g_guns[gunIndex];
    unsigned n = 0;
    for (unsigned row = 1; row <= ROWS; ++row)
    {
        if (row == GOLD_ROW)
            continue;
        const Choice &c = g_rows[row];
        const bool replaced = c.set[0] && c.period > 0.0f && c.camo[0];
        // A row the set does not replace has the stock camo name in camoTable order (the set's names are MW3's).
        static const char *const stock[ROWS + 1] = {"",     "classic", "snow", "multi", "d_urban", "hex",   "choco",
                                                    "snake", "blue",   "red",  "autumn", "gold",   "marine", "winter"};
        const char *camo = replaced ? c.camo : stock[row];
        static const char *const folders[2] = {"mq", "mqg"};
        for (unsigned f = 0; f < 2u && n < room; ++f)
        {
            char name[128];
            _snprintf_s(name, sizeof(name), _TRUNCATE, "%s/%s_%s", folders[f], gun.base, camo);
            ScaleCandidate &s = out[n];
            const int found = FindScale(find, user, name, s);
            if (found == 0)
            {
                if (count && f == 0u && replaced)
                    ++g_rowScale[row].notLoaded;
                continue;
            }
            if (found == 2)
            {
                if (count && replaced)
                    ++g_rowScale[row].noConstant;
                static unsigned said = 0;
                if (count && said < 16u)
                {
                    ++said;
                    Log("camo scale: %s has no detailScale constant (or an unreadable table); left as it is", name);
                }
                continue;
            }
            s.row = static_cast<unsigned char>(row);
            s.gun = static_cast<unsigned char>(gunIndex);
            s.want = replaced ? gun.density / (static_cast<float>(c.copies > 0 ? c.copies : 1) * c.period) : -1.0f;
            ++n;
        }
    }
    return n;
}

bool SameContent(const ScaleCandidate &a, const ScaleCandidate &b)
{
    return a.table == b.table ||
           (a.count == b.count && !std::memcmp(a.table, b.table, a.count * sizeof(MaterialConstantDef)));
}

// One gun and the guns whose camo tables have its content: every table among them written once.
void ScaleGun(OverrideFindAsset find, void *user, unsigned gunIndex)
{
    ScaleCandidate cand[MAX_CANDIDATES];
    unsigned n = GunCandidates(find, user, gunIndex, cand, MAX_CANDIDATES, true);
    if (!n)
        return;
    // the guns whose first camo material has this gun's content (only those can share its tables)
    unsigned groupGuns = 1;
    for (unsigned g = 0; g < g_gunCount && groupGuns < MAX_GROUP_GUNS; ++g)
    {
        if (g == gunIndex)
            continue;
        ScaleCandidate probe[2];
        const unsigned found = GunCandidates(find, user, g, probe, 1u, false);
        if (!found || !SameContent(probe[0], cand[0]))
            continue;
        n += GunCandidates(find, user, g, cand + n, MAX_CANDIDATES - n, false);
        ++groupGuns;
    }
    bool done[MAX_CANDIDATES] = {};
    for (unsigned i = 0; i < n; ++i)
    {
        if (done[i])
            continue;
        // the materials sharing this table
        bool keepStock = false;
        float low = 0.0f, high = 0.0f;
        double logSum = 0.0;
        unsigned members = 0;
        for (unsigned j = i; j < n; ++j)
            if (!done[j] && cand[j].table == cand[i].table)
            {
                if (cand[j].want < 0.0f)
                    keepStock = true;
                else
                {
                    low = members && low < cand[j].want ? low : cand[j].want;
                    high = members && high > cand[j].want ? high : cand[j].want;
                    logSum += std::log(static_cast<double>(cand[j].want));
                    ++members;
                }
            }
        const float value = members ? static_cast<float>(std::exp(logSum / members)) : 0.0f;
        const bool exact = members && high <= low * 1.0001f;
        if (!keepStock && members)
        {
            float *const literal = cand[i].table[cand[i].index].literal;
            if (literal[0] != value || literal[1] != value)
            {
                literal[0] = value;
                literal[1] = value;
            }
        }
        for (unsigned j = i; j < n; ++j)
            if (!done[j] && cand[j].table == cand[i].table)
            {
                done[j] = true;
                // counted for the gun whose turn it is (a group gun is counted on its own turn)
                if (cand[j].want < 0.0f || cand[j].gun != gunIndex)
                    continue;
                RowScale &s = g_rowScale[cand[j].row];
                if (keepStock)
                {
                    ++s.keptStock;
                    continue;
                }
                const unsigned scaled = s.exact + s.shared;
                s.low = scaled && s.low < value ? s.low : value;
                s.high = scaled && s.high > value ? s.high : value;
                if (exact)
                    ++s.exact;
                else
                {
                    ++s.shared;
                    const float error = value > cand[j].want ? value / cand[j].want : cand[j].want / value;
                    s.worst = s.worst > error ? s.worst : error;
                }
            }
    }
}

// Each pass (frame thread, database idle) while a round runs: two guns; after the round, one line per row whose
// numbers changed, and the free pages after the first round. A round starts when the zone list changes.
void ApplyScales(OverrideFindAsset find, void *user, unsigned zones)
{
    if (!g_gunCount)
        return;
    if (zones != g_scaleZones)
    {
        g_scaleZones = zones;
        g_scaleSettled = false;
        g_scaleCursor = 0;
    }
    if (g_scaleSettled)
        return;
    const __int64 start = OverridesCostNow();
    for (unsigned k = 0; k < 2u; ++k)
    {
        if (g_scaleCursor >= g_gunCount)
        {
            bool changed = false;
            for (unsigned row = 1; row <= ROWS; ++row)
            {
                RowScale &s = g_rowScale[row];
                const Choice &c = g_rows[row];
                if (c.set[0] && c.period > 0.0f &&
                    (s.exact != s.loggedExact || s.shared != s.loggedShared || s.keptStock != s.loggedKept ||
                     s.noConstant != s.loggedNoConstant))
                {
                    changed = true;
                    s.loggedExact = s.exact;
                    s.loggedShared = s.shared;
                    s.loggedKept = s.keptStock;
                    s.loggedNoConstant = s.noConstant;
                    Log("camo row %u (%s, period %.4f in, %d copies): %u material(s) scaled exactly, %u sharing a "
                        "table with other rows or guns (compromise, size error up to %.2fx), detailScale %.2f to %.2f; "
                        "%u kept MW3's scale (table shared with an MW3 row), %u not loaded, %u without detailScale",
                        row, c.camo, c.period, c.copies, s.exact, s.shared, s.shared ? s.worst : 1.0f,
                        s.exact + s.shared ? s.low : 0.0f, s.exact + s.shared ? s.high : 0.0f, s.keptStock,
                        s.notLoaded, s.noConstant);
                }
                s.exact = s.shared = s.keptStock = s.notLoaded = s.noConstant = 0;
                s.low = s.high = 0.0f;
                s.worst = 1.0f;
            }
            if (changed || !g_scaleRoundLogged)
            {
                g_scaleRoundLogged = true;
                WeaponPacksLogMemory("after the camo scale pass (no memory taken)");
            }
            g_scaleCursor = 0;
            g_scaleSettled = true; // until the zone list changes
            OverridesCostAdd(COST_SCALE, start);
            return;
        }
        ScaleGun(find, user, g_scaleCursor++);
    }
    OverridesCostAdd(COST_SCALE, start);
}
} // namespace

void CamoSetApply(OverrideFindAsset find, void *user, unsigned zones)
{
    if (!find)
        return;
    bool any = false;
    for (unsigned row = 1; row <= ROWS && !any; ++row)
        any = g_rows[row].set[0] != 0;
    if (!any)
        return;
    ApplyScales(find, user, zones);
    StringTableAsset *t = static_cast<StringTableAsset *>(find(user, TYPE_STRINGTABLE, CAMO_TABLE));
    if (!t || !t->values || !t->name || _stricmp(t->name, CAMO_TABLE) != 0 || t->columnCount < 4)
        return;
    for (unsigned row = 1; row <= ROWS; ++row)
    {
        Choice &c = g_rows[row];
        if (!c.set[0] || static_cast<int>(row) >= t->rowCount)
            continue;
        const format::Cell *cells = t->values + row * t->columnCount;
        if (!cells[1].text || _stricmp(cells[1].text, c.camo) != 0)
        {
            if (c.checked)
                continue;
            c.checked = true;
            Log("camo row %u: camoTable has %s there, not %s; its name is left as it is", row,
                cells[1].text ? cells[1].text : "nothing", c.camo);
            continue;
        }
        const char *texts[2] = {c.name, c.description};
        for (unsigned k = 0; k < 2; ++k)
        {
            const char *key = cells[2 + k].text;
            if (!key || !key[0] || !texts[k][0])
                continue;
            LocalizeEntry *e = static_cast<LocalizeEntry *>(find(user, TYPE_LOCALIZE, key));
            if (!e || !e->name || _stricmp(e->name, key) != 0)
                continue;
            if (e->value != texts[k])
            {
                c.entries[k] = e;
                c.stock[k] = e->value;
                e->value = texts[k];
            }
        }
    }
}

void CamoSetTeardown()
{
    // The scaled materials keep their scale: the set is read only at start, and the materials are the title's (gone
    // when it exits).
    for (unsigned row = 1; row <= ROWS; ++row)
        for (unsigned k = 0; k < 2; ++k)
        {
            Choice &c = g_rows[row];
            if (c.entries[k] && MmIsAddressValid(c.entries[k]) && c.entries[k]->value == (k ? c.description : c.name))
                c.entries[k]->value = c.stock[k];
            c.entries[k] = nullptr;
        }
}
} // namespace mp
} // namespace iw5
