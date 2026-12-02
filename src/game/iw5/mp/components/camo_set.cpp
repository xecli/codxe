#include "pch.h"
#include "common/log.h"
#include "camo_set.h"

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
    LocalizeEntry *entries[2]; // the name and description entries written
    const char *stock[2];
    bool checked;
};
Choice g_rows[ROWS + 1];
unsigned g_lines = 0;

void Log(const char *format, ...)
{
    if (g_lines >= 64)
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

char *ReadSmallFile(const char *path, size_t &size)
{
    size = 0;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;
    const DWORD bytes = GetFileSize(file, nullptr);
    char *data = bytes != INVALID_FILE_SIZE && bytes <= 65536 ? static_cast<char *>(malloc(bytes + 1)) : nullptr;
    DWORD read = 0;
    if (data && (!ReadFile(file, data, bytes, &read, nullptr) || read != bytes))
    {
        free(data);
        data = nullptr;
    }
    CloseHandle(file);
    if (data)
        data[bytes] = '\0', size = bytes;
    return data;
}

// One set's camos.json: {"camos": [{"row": 1, "camo": "classic", "name": "...", "description": "..."}, ...]}.
struct SetEntry
{
    int row;
    char camo[64];
    char name[96];
    char description[160];
};

bool ReadSet(const char *set, SetEntry *out, unsigned &count)
{
    count = 0;
    char path[192];
    _snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\%s\\camos.json", CAMO_DIR, set);
    size_t size = 0;
    char *text = ReadSmallFile(path, size);
    if (!text)
    {
        Log("camo set %s refused: no %s", set, path);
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
        if (std::strcmp(key, "camos") != 0)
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
    free(text);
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
        SetEntry entries[ROWS];
        unsigned count = 0;
        if (!ReadSet(set, entries, count))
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
            char pattern[192], menu[192], pAsset[96], mAsset[96];
            _snprintf_s(pAsset, sizeof(pAsset), _TRUNCATE, "weapon_camo_%s", e.camo);
            _snprintf_s(mAsset, sizeof(mAsset), _TRUNCATE, "weapon_camo_menu_%s", e.camo);
            _snprintf_s(pattern, sizeof(pattern), _TRUNCATE, "%s\\%s\\%s.dds", CAMO_DIR, set, pAsset);
            _snprintf_s(menu, sizeof(menu), _TRUNCATE, "%s\\%s\\%s.dds", CAMO_DIR, set, mAsset);
            const bool a = OverridesAddCamoImage(pAsset, pattern);
            const bool b = OverridesAddCamoImage(mAsset, menu);
            Choice &c = g_rows[row];
            Copy(c.set, sizeof(c.set), set);
            Copy(c.camo, sizeof(c.camo), e.camo);
            Copy(c.name, sizeof(c.name), e.name);
            Copy(c.description, sizeof(c.description), e.description);
            Log("camo row %u (%s): set %s, %s%s%s", row, e.camo, set, e.name[0] ? e.name : "(no name)",
                a ? "" : ", pattern image not used", b ? "" : ", menu picture not used");
        }
    }
    for (unsigned row = 1; row <= ROWS; ++row)
        if (!g_rows[row].set[0])
            Log("camo row %u: MW3's own%s", row, row == GOLD_ROW ? " (gold always)" : "");
}

void CamoSetApply(OverrideFindAsset find, void *user)
{
    if (!find)
        return;
    bool any = false;
    for (unsigned row = 1; row <= ROWS && !any; ++row)
        any = g_rows[row].set[0] != 0;
    if (!any)
        return;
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
