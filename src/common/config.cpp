#include "pch.h"
#include "config.h"
#include "config_json.h"

const char *const MOD_DIR = "codxe:\\mods";
const char *const DUMP_DIR = "codxe:\\dump";

// Default values
char Config::active_mod[MAX_PATH] = {};
char Config::base_mods[Config::MAX_BASE_MODS][64] = {};
unsigned Config::base_mod_count = 0;
char Config::menu_theme[32] = {};
char Config::weapons_on[Config::MAX_LIST][Config::LIST_TEXT] = {};
unsigned Config::weapons_on_count = 0;
char Config::weapons_off[Config::MAX_LIST][Config::LIST_TEXT] = {};
unsigned Config::weapons_off_count = 0;
unsigned Config::weapons_keep_free_mb = 48;
char Config::camo_set[64] = {};
char Config::camos[16][64] = {};
unsigned Config::camo_count = 0;
bool Config::dump_rawfile = false;
bool Config::dump_map_ents = false;
bool Config::offline_unlock = false;
char Config::report[Config::MAX_REPORT][112] = {};
unsigned Config::report_count = 0;

namespace
{
const char *const CONFIG_PATH = "codxe:\\codxe.json";
char installRoot[MAX_PATH];

bool MountDevice(const char *name, const char *path)
{
    STRING link, device;
    RtlInitAnsiString(&link, name);
    RtlInitAnsiString(&device, path);
    ObDeleteSymbolicLink(&link);
    const NTSTATUS status = ObCreateSymbolicLink(&link, &device);
    if (!NT_SUCCESS(status))
        DbgPrint("[codxe][Config] Could not mount %s at %s: %08X\n", path, name, status);
    return NT_SUCCESS(status);
}

bool ReadFileToString(const char *path, std::string &outString)
{
    outString.clear();

    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        DbgPrint("[codxe][Config] CreateFile failed for: %s error=0x%08X\n", path, GetLastError());
        return false;
    }

    const DWORD size = GetFileSize(file, nullptr);
    if (size == INVALID_FILE_SIZE)
    {
        DbgPrint("[codxe][Config] GetFileSize failed for: %s error=0x%08X\n", path, GetLastError());
        CloseHandle(file);
        return false;
    }

    if (size == 0)
    {
        DbgPrint("[codxe][Config] Config file is empty: %s\n", path);
        CloseHandle(file);
        return false;
    }

    outString.resize(size);

    DWORD bytes_read = 0;
    if (!ReadFile(file, &outString[0], size, &bytes_read, nullptr))
    {
        DbgPrint("[codxe][Config] ReadFile failed for: %s error=0x%08X\n", path, GetLastError());
        CloseHandle(file);
        outString.clear();
        return false;
    }

    CloseHandle(file);

    if (bytes_read != size)
    {
        DbgPrint("[codxe][Config] Short read for: %s expected=%u actual=%u\n", path, size, bytes_read);
        outString.clear();
        return false;
    }

    return true;
}

} // namespace

bool Config::Initialize(HANDLE module)
{
    if (xbox::GetEnvironment() == xbox::ENVIRONMENT_XENIA)
    {
        // Canary mounts the current title's plugin folder and omits FullDllName.
        strcpy_s(installRoot, "\\Device\\Plugins\\_codxe");
    }
    else
    {
        const auto self = static_cast<PLDR_DATA_TABLE_ENTRY>(module);
        const unsigned length = self->FullDllName.Length / sizeof(WCHAR);
        if (length >= ARRAYSIZE(installRoot))
            return false;
        unsigned lastSlash = 0;
        for (unsigned i = 0; i < length; ++i)
        {
            const WCHAR c = self->FullDllName.Buffer[i];
            if (c > 127)
                return false;
            installRoot[i] = static_cast<char>(c);
            if (c == '\\')
                lastSlash = i;
        }
        if (!lastSlash)
            return false;
        installRoot[lastSlash] = 0;
    }
    DbgPrint("[codxe][Config] Install root: %s\n", installRoot);
    return true;
}

bool Config::MountGameDirectory(const char *game)
{
    char path[MAX_PATH];
    if (_snprintf_s(path, ARRAYSIZE(path), _TRUNCATE, "%s\\games\\%s", installRoot, game) < 0)
    {
        DbgPrint("[codxe][Config] Data path is too long for %s\n", game);
        return false;
    }
    if (!MountDevice("\\??\\codxe:", path))
        return false;
    // The current loader constructs components in system context; game I/O uses title context.
    if (xbox::GetEnvironment() != xbox::ENVIRONMENT_XENIA && !MountDevice("\\System??\\codxe:", path))
        return false;
    DbgPrint("[codxe][Config] Game data: %s\n", path);
    return true;
}

const char *Config::GetDataRoot()
{
    return "codxe:\\";
}

Config::Config()
{
    DbgPrint("[codxe][Config] Loading configuration from: %s\n", CONFIG_PATH);

    report_count = 0;
    std::string contents;
    if (!ReadFileToString(CONFIG_PATH, contents))
    {
        Report(0, "codxe.json: not found (or empty), defaults");
        DbgPrint("[codxe][Config] Failed to load config file, using defaults\n");
    }
    else if (!LoadFromJson(contents.c_str(), static_cast<DWORD>(contents.size())))
    {
        Report(0, "codxe.json: not valid JSON (not readable as JSON), defaults");
        DbgPrint("[codxe][Config] Failed to load config file, using defaults\n");
    }
}

// Line <index> of the report (0: the summary, later lines in order); kept short, no heap.
void Config::Report(unsigned index, const char *format, ...)
{
    if (index >= MAX_REPORT)
        return;
    va_list args;
    va_start(args, format);
    _vsnprintf_s(report[index], ARRAYSIZE(report[index]), _TRUNCATE, format, args);
    va_end(args);
    if (report_count <= index)
        report_count = index + 1;
}

unsigned Config::GetReportCount()
{
    return report_count;
}

const char *Config::GetReport(unsigned index)
{
    return index < report_count ? report[index] : "";
}

Config::~Config()
{
    // Reset to defaults on cleanup
    report_count = 0;
    active_mod[0] = '\0';
    base_mod_count = 0;
    weapons_on_count = 0;
    weapons_off_count = 0;
    weapons_keep_free_mb = 48;
    camo_set[0] = '\0';
    camo_count = 0;
    menu_theme[0] = '\0';
    dump_rawfile = false;
    dump_map_ents = false;
    offline_unlock = false;
    DbgPrint("[codxe][Config] Configuration unloaded\n");
}

// One entry of "base_mods": a plain folder name (no path separator, no "..") that is not in the list yet.
void Config::AddBaseMod(const WCHAR *name)
{
    char mod[ARRAYSIZE(base_mods[0])] = {};
    size_t converted = 0;
    if (wcslen(name) >= ARRAYSIZE(mod) || wcstombs_s(&converted, mod, ARRAYSIZE(mod), name, _TRUNCATE) != 0 ||
        !mod[0] || strpbrk(mod, "\\/:*?\"<>|") != nullptr || strstr(mod, "..") != nullptr)
    {
        DbgPrint("[codxe][Config] WARNING: base mod \"%ls\" left out: not a folder name of at most 63 characters\n",
                 name);
        return;
    }
    for (unsigned i = 0; i < base_mod_count; ++i)
        if (_stricmp(base_mods[i], mod) == 0)
            return;
    if (base_mod_count >= MAX_BASE_MODS)
    {
        DbgPrint("[codxe][Config] WARNING: base mod %s left out: at most %u base mods\n", mod, MAX_BASE_MODS);
        return;
    }
    strcpy_s(base_mods[base_mod_count++], mod);
}

// One entry of a list key (weapons_on, weapons_off, camos): a name of at most LIST_TEXT - 1 characters.
void Config::AddListEntry(const char *key, const WCHAR *name, char (*list)[LIST_TEXT], unsigned &count,
                          unsigned capacity)
{
    char text[LIST_TEXT] = {};
    size_t converted = 0;
    if (wcslen(name) >= LIST_TEXT || wcstombs_s(&converted, text, LIST_TEXT, name, _TRUNCATE) != 0 || !text[0] ||
        count >= capacity)
    {
        DbgPrint("[codxe][Config] WARNING: %s entry \"%ls\" left out\n", key, name);
        return;
    }
    strcpy_s(list[count++], text);
}

unsigned Config::GetWeaponsKeepFreeMb()
{
    return weapons_keep_free_mb;
}

unsigned Config::GetWeaponsOnCount()
{
    return weapons_on_count;
}

const char *Config::GetWeaponsOn(unsigned index)
{
    return index < weapons_on_count ? weapons_on[index] : "";
}

unsigned Config::GetWeaponsOffCount()
{
    return weapons_off_count;
}

const char *Config::GetWeaponsOff(unsigned index)
{
    return index < weapons_off_count ? weapons_off[index] : "";
}

const char *Config::GetCamoSet()
{
    return camo_set;
}

unsigned Config::GetCamoCount()
{
    return camo_count;
}

const char *Config::GetCamo(unsigned index)
{
    return index < camo_count ? camos[index] : "";
}

// codxe.json's tokens as the walk in config_json.h reads them (separators are TOKEN_OTHER).
namespace
{
struct XJsonTokens
{
    HJSONREADER reader;

    bool Next(config_json::Token &token)
    {
        JSONTOKENTYPE type;
        DWORD length;
        DWORD parsed;
        if (XJSONReadToken(reader, &type, &length, &parsed) != S_OK)
            return false;
        switch (type)
        {
        case Json_BeginObject:
            token = config_json::TOKEN_BEGIN_OBJECT;
            break;
        case Json_EndObject:
            token = config_json::TOKEN_END_OBJECT;
            break;
        case Json_BeginArray:
            token = config_json::TOKEN_BEGIN_ARRAY;
            break;
        case Json_EndArray:
            token = config_json::TOKEN_END_ARRAY;
            break;
        case Json_FieldName:
            token = config_json::TOKEN_FIELD_NAME;
            break;
        case Json_String:
            token = config_json::TOKEN_STRING;
            break;
        case Json_Number:
            token = config_json::TOKEN_NUMBER;
            break;
        case Json_True:
            token = config_json::TOKEN_TRUE;
            break;
        case Json_False:
            token = config_json::TOKEN_FALSE;
            break;
        case Json_Null:
            token = config_json::TOKEN_NULL;
            break;
        default:
            token = config_json::TOKEN_OTHER;
            break;
        }
        return true;
    }

    void Value(wchar_t *buffer, size_t capacity)
    {
        if (FAILED(XJSONGetTokenValue(reader, buffer, static_cast<DWORD>(capacity))))
            buffer[0] = L'\0';
    }
};
} // namespace

// Only the keys of the top-level object are read; the value of any other key is skipped whole, so a nested key with
// a known name (for example under "content") is not taken. "schema" and "content" are reserved for newer files and
// skipped without a warning.
bool Config::LoadFromJson(const char *jsonBuffer, DWORD bufferSize)
{
    base_mod_count = 0;
    weapons_on_count = 0;
    weapons_off_count = 0;
    weapons_keep_free_mb = 48;
    camo_set[0] = '\0';
    camo_count = 0;
    offline_unlock = false;
    HJSONREADER hJsonReader = XJSONCreateReader();
    if (!hJsonReader)
        return false;

    if (FAILED(XJSONSetBuffer(hJsonReader, jsonBuffer, bufferSize, TRUE)))
    {
        XJSONCloseReader(hJsonReader);
        return false;
    }

    struct Fields
    {
        unsigned count;    // top-level keys read
        unsigned unknown;  // of them, keys no game reads
        wchar_t last[40];  // the last key read (where a broken file stopped)

        void Field(const wchar_t *key, config_json::Token token, const wchar_t *text)
        {
            ++count;
            wcsncpy_s(last, ARRAYSIZE(last), key, _TRUNCATE);
            if (wcscmp(key, L"active_mod") == 0 && token == config_json::TOKEN_STRING)
                wcstombs_s(nullptr, active_mod, ARRAYSIZE(active_mod), text, _TRUNCATE);
            else if (wcscmp(key, L"base_mods") == 0)
            {
                // A list of folder names (Item); one name as a plain string is taken too.
                if (token == config_json::TOKEN_STRING)
                    AddBaseMod(text);
            }
            else if (wcscmp(key, L"weapons_on") == 0)
            {
                // A list (Item); one name as a plain string is taken too.
                if (token == config_json::TOKEN_STRING)
                    AddListEntry("weapons_on", text, weapons_on, weapons_on_count, MAX_LIST);
            }
            else if (wcscmp(key, L"weapons_off") == 0)
            {
                if (token == config_json::TOKEN_STRING)
                    AddListEntry("weapons_off", text, weapons_off, weapons_off_count, MAX_LIST);
            }
            else if (wcscmp(key, L"weapons_keep_free_mb") == 0)
            {
                const int mb = token == config_json::TOKEN_NUMBER ? _wtoi(text) : -1;
                if (mb >= 16 && mb <= 64)
                    weapons_keep_free_mb = static_cast<unsigned>(mb);
                else
                    DbgPrint("[codxe][Config] WARNING: weapons_keep_free_mb must be a number from 16 to 64; 48 kept\n");
            }
            else if (wcscmp(key, L"camo_set") == 0 && token == config_json::TOKEN_STRING)
                wcstombs_s(nullptr, camo_set, ARRAYSIZE(camo_set), text, _TRUNCATE);
            else if (wcscmp(key, L"camos") == 0)
            {
                // a list (Item)
            }
            else if (wcscmp(key, L"menu_theme") == 0 && token == config_json::TOKEN_STRING)
                wcstombs_s(nullptr, menu_theme, ARRAYSIZE(menu_theme), text, _TRUNCATE);
            else if (wcscmp(key, L"dump_rawfile") == 0)
                dump_rawfile = (token == config_json::TOKEN_TRUE);
            else if (wcscmp(key, L"dump_map_ents") == 0)
                dump_map_ents = (token == config_json::TOKEN_TRUE);
            else if (wcscmp(key, L"offline_unlock") == 0)
                offline_unlock = (token == config_json::TOKEN_TRUE);
            else if (!config_json::IsReservedKey(key))
            {
                DbgPrint("[codxe][Config] WARNING: Ignoring unknown property: %ls\n", key);
                // Report lines 1 to MAX_REPORT - 1; the summary line counts them all.
                ++unknown;
                if (unknown < MAX_REPORT)
                    Report(unknown, "codxe.json: unknown key %ls ignored", key);
            }
        }

        void Item(const wchar_t *key, config_json::Token token, const wchar_t *text)
        {
            if (wcscmp(key, L"base_mods") == 0 && token == config_json::TOKEN_STRING)
                AddBaseMod(text);
            else if (wcscmp(key, L"weapons_on") == 0 && token == config_json::TOKEN_STRING)
                AddListEntry("weapons_on", text, weapons_on, weapons_on_count, MAX_LIST);
            else if (wcscmp(key, L"weapons_off") == 0 && token == config_json::TOKEN_STRING)
                AddListEntry("weapons_off", text, weapons_off, weapons_off_count, MAX_LIST);
            else if (wcscmp(key, L"camos") == 0 && token == config_json::TOKEN_STRING && camo_count < 16)
                wcstombs_s(nullptr, camos[camo_count++], ARRAYSIZE(camos[0]), text, _TRUNCATE);
        }
    };
    XJsonTokens tokens = {hJsonReader};
    Fields fields = {};
    if (!config_json::ReadTopLevel(tokens, fields))
    {
        DbgPrint("[codxe][Config] WARNING: the file did not end as a JSON object; the keys before that were read\n");
        if (fields.count)
            Report(0, "codxe.json: not valid JSON (after the key %ls): %u key(s) before it read, defaults for the rest",
                   fields.last, fields.count);
        else
            Report(0, "codxe.json: not valid JSON (at the start), defaults");
    }
    else
        Report(0, "codxe.json: read, %u key(s)%s", fields.count,
               fields.unknown >= MAX_REPORT ? "; more unknown keys ignored than listed" : "");

    XJSONCloseReader(hJsonReader);

    // The active mod is read last and wins; its name in the base list as well would read the folder twice.
    for (unsigned i = 0; i < base_mod_count;)
    {
        if (_stricmp(base_mods[i], active_mod) != 0)
        {
            ++i;
            continue;
        }
        for (unsigned k = i + 1; k < base_mod_count; ++k)
            strcpy_s(base_mods[k - 1], base_mods[k]);
        --base_mod_count;
    }

    DbgPrint("[codxe][Config] Configuration loaded:\n");
    DbgPrint("  Active Mod: %s\n", active_mod);
    for (unsigned i = 0; i < base_mod_count; ++i)
        DbgPrint("  Base Mod %u: %s\n", i + 1, base_mods[i]);
    DbgPrint("  Menu Theme: %s\n", menu_theme[0] ? menu_theme : "(stock)");
    DbgPrint("  Dump Raw Scripts: %s\n", dump_rawfile ? "true" : "false");
    DbgPrint("  Dump Map Entities: %s\n", dump_map_ents ? "true" : "false");

    return true;
}

const char *Config::GetActiveMod()
{
    return active_mod;
}

const char *Config::GetMenuTheme()
{
    return menu_theme;
}

bool Config::MenuThemeIs(const char *name)
{
    return name && *name && _stricmp(menu_theme, name) == 0;
}

std::string Config::ResolveModPath(const char *relativePath)
{
    if (!relativePath || !*relativePath || !active_mod[0])
        return std::string();

    const std::string directory = filesystem::JoinPath(MOD_DIR, active_mod);
    return filesystem::JoinPath(directory.c_str(), relativePath);
}

unsigned Config::GetBaseModCount()
{
    return base_mod_count;
}

const char *Config::GetBaseMod(unsigned index)
{
    return index < base_mod_count ? base_mods[index] : "";
}

unsigned Config::GetModCount()
{
    return base_mod_count + (active_mod[0] ? 1u : 0u);
}

const char *Config::GetMod(unsigned index)
{
    if (index < base_mod_count)
        return base_mods[index];
    return index == base_mod_count ? active_mod : "";
}

std::string Config::ResolveModPathIn(const char *mod, const char *relativePath)
{
    if (!mod || !*mod || !relativePath || !*relativePath)
        return std::string();

    const std::string directory = filesystem::JoinPath(MOD_DIR, mod);
    return filesystem::JoinPath(directory.c_str(), relativePath);
}

std::string Config::ResolveModFile(const char *relativePath, const char **supplier)
{
    if (supplier)
        *supplier = "";
    const unsigned count = GetModCount();
    if (!relativePath || !*relativePath || !count)
        return std::string();

    // Highest priority first: the active mod (the last of the mods that are read), then the base mods in list
    // order. With one mod there is nothing to choose, and no file is looked for.
    const char *const first = active_mod[0] ? active_mod : base_mods[0];
    const char *chosen = first;
    if (count > 1 && !filesystem::FileExists(ResolveModPathIn(first, relativePath).c_str()))
    {
        for (unsigned i = active_mod[0] ? 0u : 1u; i < base_mod_count; ++i)
            if (filesystem::FileExists(ResolveModPathIn(base_mods[i], relativePath).c_str()))
            {
                chosen = base_mods[i];
                break;
            }
    }
    if (supplier)
        *supplier = chosen;
    return ResolveModPathIn(chosen, relativePath);
}

std::string Config::ResolveDataPath(const char *relativePath)
{
    if (!relativePath || !*relativePath)
        return std::string();

    const std::string path = filesystem::JoinPath(GetDataRoot(), relativePath);
    return filesystem::FileExists(path.c_str()) ? path : std::string();
}
