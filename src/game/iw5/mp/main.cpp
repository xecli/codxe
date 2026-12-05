#include "pch.h"
#include "common/endian.h"
#include "common/log.h"
#include "plugin_manager.h"
#include "components/branding.h"
#include "components/devtools.h"
#include "main.h"
#include "components/patches.h"
#include "components/pm.h"
#include "components/gsc.h"
#include "components/bots.h"
#include "components/events.h"
#include "components/usermaps.h"
#include "components/overrides.h"
#include "components/mod_scripts.h"
#include "components/offline_unlock.h"
#include "components/killfeed.h"
#include "components/weapon_packs.h"
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
#include "components/custom_maps.h"
namespace iw5_normal_file
{
void WaitForNativeActivationRelease();
void WaitForNativeProfileRelease();
} // namespace iw5_normal_file
#endif

namespace iw5
{
namespace mp
{
namespace
{
const unsigned int GSC_ARENA_SIZE = 256 * 1024;
const unsigned int MAX_LOADED_SCRIPTS = 128;

struct GSCBinHeader
{
    char magic[4];
    uint32_t compressedLen;
    uint32_t len;
    uint32_t bytecodeLen;
};

static_assert(sizeof(GSCBinHeader) == 16, "GSCBinHeader size mismatch");

ScriptFile *g_loaded_scripts[MAX_LOADED_SCRIPTS];
unsigned int g_loaded_script_count = 0;
unsigned __int8 *g_gsc_arena = nullptr;
unsigned int g_gsc_arena_used = 0;

std::string BuildScriptPath(const char *name)
{
    if (name == nullptr || name[0] == '\0')
        return std::string();

    std::string fileName = name;
    fileName += ".gscbin";

    // With base mods: the active mod's file, else the first base mod's that has one.
    return Config::GetBaseModCount() ? Config::ResolveModFile(fileName.c_str())
                                     : Config::ResolveModPath(fileName.c_str());
}

void *AllocateGSCData(unsigned int size, unsigned int alignment)
{
    if (alignment == 0 || (alignment & (alignment - 1)) != 0)
        return nullptr;

    if (g_gsc_arena == nullptr)
    {
        const bool isXenia = xbox::GetEnvironment() == xbox::ENVIRONMENT_XENIA;
        g_gsc_arena = PMem_AllocFromSource_NoDebug(GSC_ARENA_SIZE, 4,
                                                   // 0 crashes on hardware, 2 crashes on Xenia.
                                                   isXenia ? 0 : 2, PMEM_SOURCE_SCRIPT);
        if (g_gsc_arena == nullptr)
            return nullptr;
    }

    const unsigned int offset = (g_gsc_arena_used + alignment - 1) & ~(alignment - 1);
    if (offset < g_gsc_arena_used || offset > GSC_ARENA_SIZE || size > GSC_ARENA_SIZE - offset)
    {
        codxe_log::Print("[codxe][IW5][GSCLoader] arena exhausted: requested=%u used=%u capacity=%u\n", size, g_gsc_arena_used,
                 GSC_ARENA_SIZE);
        return nullptr;
    }

    void *data = g_gsc_arena + offset;
    g_gsc_arena_used = offset + size;
    return data;
}

ScriptFile *FindLoadedScript(const char *name)
{
    if (name == nullptr)
        return nullptr;

    for (unsigned int i = 0; i < g_loaded_script_count; ++i)
    {
        ScriptFile *scriptFile = g_loaded_scripts[i];
        if (scriptFile != nullptr && scriptFile->name != nullptr && strcmp(scriptFile->name, name) == 0)
            return scriptFile;
    }

    return nullptr;
}

void ResetLoadedScripts(bool freeScripts)
{
    if (!freeScripts)
        return;

    ZeroMemory(g_loaded_scripts, sizeof(g_loaded_scripts));
    g_loaded_script_count = 0;
    g_gsc_arena = nullptr;
    g_gsc_arena_used = 0;
}

bool ReadExact(HANDLE file, void *buffer, DWORD size)
{
    if (size == 0)
        return true;

    DWORD bytesRead = 0;
    return ReadFile(file, buffer, size, &bytesRead, nullptr) && bytesRead == size;
}

/**
 * GSC Tool binary file format.
 * https://github.com/xensik/gsc-tool?tab=readme-ov-file#file-format
 */
ScriptFile *LoadGSCBin(const char *path, const char *name)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;

    const DWORD fileSize = GetFileSize(file, nullptr);
    GSCBinHeader header;
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(header) || !ReadExact(file, &header, sizeof(header)))
    {
        CloseHandle(file);
        return nullptr;
    }

    header.compressedLen = endian::ByteSwap(header.compressedLen);
    header.len = endian::ByteSwap(header.len);
    header.bytecodeLen = endian::ByteSwap(header.bytecodeLen);

    const DWORD payloadSize = fileSize - sizeof(header);
    if (strncmp(header.magic, "GSC\0", sizeof(header.magic)) != 0 || header.compressedLen > payloadSize ||
        header.bytecodeLen != payloadSize - header.compressedLen)
    {
        codxe_log::Print("[codxe][IW5][GSCLoader] invalid GSC file: %s\n", path);
        CloseHandle(file);
        return nullptr;
    }

    if (g_loaded_script_count >= MAX_LOADED_SCRIPTS)
    {
        codxe_log::Print("[codxe][IW5][GSCLoader] registry exhausted: capacity=%u\n", MAX_LOADED_SCRIPTS);
        CloseHandle(file);
        return nullptr;
    }

    const unsigned int arenaMark = g_gsc_arena_used;
    ScriptFile *scriptFile = static_cast<ScriptFile *>(AllocateGSCData(sizeof(ScriptFile), 4));
    const unsigned int nameSize = static_cast<unsigned int>(strlen(name) + 1);
    char *storedName = static_cast<char *>(AllocateGSCData(nameSize, 1));
    char *buffer = static_cast<char *>(AllocateGSCData(header.compressedLen, 1));
    unsigned __int8 *bytecode = static_cast<unsigned __int8 *>(AllocateGSCData(header.bytecodeLen, 4));

    if (scriptFile == nullptr || storedName == nullptr || buffer == nullptr || bytecode == nullptr ||
        !ReadExact(file, buffer, header.compressedLen) || !ReadExact(file, bytecode, header.bytecodeLen))
    {
        g_gsc_arena_used = arenaMark;
        CloseHandle(file);
        return nullptr;
    }

    CloseHandle(file);

    memcpy(storedName, name, nameSize);
    scriptFile->name = storedName;
    scriptFile->compressedLen = header.compressedLen;
    scriptFile->len = header.len;
    scriptFile->bytecodeLen = header.bytecodeLen;
    scriptFile->buffer = buffer;
    scriptFile->bytecode = bytecode;

    g_loaded_scripts[g_loaded_script_count++] = scriptFile;
    codxe_log::Print("[codxe][IW5][GSCLoader] loaded override: %s\n", path);
    return scriptFile;
}
} // namespace

void IW5_MP_Plugin::OnVMShutdown(bool freeScripts)
{
    ResetLoadedScripts(freeScripts);
}

Detour DB_FindXAssetHeader_Detour;

XAssetHeader *DB_FindXAssetHeader_Hook(XAssetType type, const char *name, int allowCreateDefault)
{
    if (type == ASSET_TYPE_SCRIPTFILE)
    {
        ScriptFile *loadedScript = FindLoadedScript(name);
        if (loadedScript != nullptr)
            return reinterpret_cast<XAssetHeader *>(loadedScript);

        const std::string overridePath = BuildScriptPath(name);
        if (!overridePath.empty())
        {
            ScriptFile *scriptFile = LoadGSCBin(overridePath.c_str(), name);
            if (scriptFile != nullptr)
                return reinterpret_cast<XAssetHeader *>(scriptFile);
        }
    }

    XAssetHeader *header =
        DB_FindXAssetHeader_Detour.GetOriginal<DB_FindXAssetHeader_t>()(type, name, allowCreateDefault);

    return header;
}

Detour DB_IsXAssetDefault_Detour;

bool DB_IsXAssetDefault_Hook(XAssetType type, const char *name)
{
    // Custom ScriptFile must return 0 to be loaded properly
    if (type == ASSET_TYPE_SCRIPTFILE && FindLoadedScript(name) != nullptr)
        return false;

    return DB_IsXAssetDefault_Detour.GetOriginal<DB_IsXAssetDefault_t>()(type, name);
}

namespace
{

// Bisect switch: codxe:\modules_off.txt (games\iw5\modules_off.txt on the console) names modules to leave out, one
// per line or separated by spaces: events, branding, patches, pm, gsc, bots, usermaps, overrides, newscripts,
// custommaps. Config and DevTools always load. Read once when the plugin starts; a missing file leaves everything on.
char g_modulesOff[512] = {0};

void ReadModulesOff()
{
    HANDLE file = CreateFileA("codxe:\\modules_off.txt", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    g_modulesOff[0] = '\0'; // the list of an earlier launch does not carry over
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD read = 0;
    g_modulesOff[0] = ' ';
    if (!ReadFile(file, g_modulesOff + 1, sizeof(g_modulesOff) - 3, &read, nullptr))
        read = 0;
    CloseHandle(file);
    g_modulesOff[read + 1] = ' ';
    g_modulesOff[read + 2] = '\0';
    for (char *c = g_modulesOff; *c; ++c)
    {
        if (*c == '\r' || *c == '\n' || *c == '\t' || *c == ',')
            *c = ' ';
        else if (*c >= 'A' && *c <= 'Z')
            *c = static_cast<char>(*c - 'A' + 'a');
    }
    codxe_log::Print("[codxe][IW5] modules_off:%s\n", g_modulesOff);
}

bool ModuleOn(const char *name)
{
    char token[32];
    _snprintf_s(token, sizeof(token), _TRUNCATE, " %s ", name);
    if (std::strstr(g_modulesOff, token) == nullptr)
        return true;
    codxe_log::Print("[codxe][IW5] module %s left out (modules_off.txt)\n", name);
    return false;
}

// Launches of this module instance (1: the module was loaded for this title: a reboot, or CodXe loaded again), and
// the free pages the last title's teardown ended with (after its modules were taken down).
unsigned g_moduleLaunches = 0, g_teardownSystem = 0, g_teardownTitle = 0;
// The free system pages at plugin start, against which the init line states what CodXe's start took.
unsigned g_startSystem = 0;

void RecordTeardownMemory()
{
    WeaponPacksPagesFree(g_teardownTitle, g_teardownSystem);
}

} // namespace

IW5_MP_Plugin::IW5_MP_Plugin()
{
    xbox::NoticesReset();
    RegisterModule(new Config());
    // The log file a user can send (codxe:\codxe.log); everything after this point is in it.
    codxe_log::Start("IW5 MP (Modern Warfare 3 TU24)");
    // The free system pages are what the dashboard, the guide and Xbox Live have left beside the plugin.
    WeaponPacksResetSystemPagesLow();
    WeaponPacksLogMemory("plugin start");
    {
        // A leak between titles shows here: the pages the last title's teardown left against this start.
        unsigned title = 0, system = 0;
        WeaponPacksPagesFree(title, system);
        g_startSystem = system;
        // launch 1: the module was loaded for this title (a reboot, or CodXe loaded again).
        codxe_log::Print("[codxe][IW5][Memory] module launch %u; last teardown ended at system %u, title %u (now %u)\n",
                         ++g_moduleLaunches, g_teardownSystem, g_teardownTitle, system);
        g_after_plugin_unload = RecordTeardownMemory;
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
        g_on_module_unload = CustomMapsReleaseResident;
#endif
    }
    {
        // What reading codxe.json found (read before the log opened): a missing or broken file otherwise shows only
        // as the defaults below.
        for (unsigned i = 0; i < ::Config::GetReportCount(); ++i)
            codxe_log::Print("[codxe][IW5] %s\n", ::Config::GetReport(i));
        if (::Config::GetMistakeCount())
            xbox::NoticeOnce(xbox::NOTICE_CONFIG, "codxe.json has an error, defaults used");
        const char *mod = ::Config::GetActiveMod();
        codxe_log::Print("[codxe][IW5] active mod: %s; diagnostics %s\n", mod && mod[0] ? mod : "none",
                         DevToolsDiagnostics() ? "on" : "off");
        // Base mods are read before the active mod, in this order; the active mod wins where both carry a thing.
        for (unsigned i = 0; i < ::Config::GetBaseModCount(); ++i)
            codxe_log::Print("[codxe][IW5] base mod %u of %u: %s\n", i + 1, ::Config::GetBaseModCount(),
                             ::Config::GetBaseMod(i));
        // The menu look: stock unless codxe.json names a theme ("codxe" is the one IW5 knows).
        const char *theme = ::Config::GetMenuTheme();
        codxe_log::Print("[codxe][IW5] menu theme: %s\n",
                         !theme[0] ? "stock" : (::Config::MenuThemeIs("codxe") ? "codxe" : "unknown, stock kept"));
    }
    ReadModulesOff();
    if (ModuleOn("events"))
        RegisterModule(new Events());
    if (ModuleOn("branding"))
        RegisterModule(new Branding());
    // Command mailbox and cx_drawfps, from the per-frame screen draw.
    RegisterModule(new DevTools());
    if (ModuleOn("patches"))
        RegisterModule(new patches());
    // codxe.json kill feed opacity (on by default: 1.0), kill feed name colours and team colours; local drawing only.
    if (ModuleOn("killfeed"))
        RegisterModule(new Killfeed());
    if (ModuleOn("pm"))
        RegisterModule(new PlayerMovement());
    if (ModuleOn("gsc"))
        RegisterModule(new GSC());
    if (ModuleOn("bots"))
        RegisterModule(new Bots());
    // Registered before the custom-map menu: the menu's check of the reader's begin routine expects
    // the usermaps module not to have hooked it (see usermaps.cpp).
    if (ModuleOn("usermaps"))
        RegisterModule(new Usermaps());
    // Drop-in overrides from the active mod folder (rawfiles, string tables, images, mod.ff).
    if (ModuleOn("overrides"))
        RegisterModule(new Overrides());
    else
        OverridesResetForLaunch(); // other modules still ask it: nothing of an earlier launch is served
    // New scripts of the active mod (scripts/ in its mod.ff). After overrides: it asks for the mod's mod.ff.
    if (ModuleOn("newscripts"))
        RegisterModule(new ModScripts());
    else
        ModScriptsResetForLaunch();
    // codxe.json "offline_unlock": unlocks open in split screen and System Link. Without the option the module is
    // not made at all: nothing is hooked, registered or taken.
    if (::Config::offline_unlock && ModuleOn("offlineunlock"))
        RegisterModule(new OfflineUnlock());

#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
    // The custom-map menu verifies the asset lookup code byte for byte (DB_FindXAssetHeader and its
    // neighbours), so the asset-alias detours below are not installed in this build.
    // The custom-map menu reads the usermaps catalog; without it a menu thread is parked inside the menu code, the
    // teardown cannot finish and the menu stays off until a reboot.
    if (ModuleOn("custommaps") && !ModuleOn("usermaps"))
        codxe_log::Print("[codxe][IW5] module custommaps left out: it needs usermaps\n");
    else if (ModuleOn("custommaps"))
        RegisterModule(new CustomMaps());
#else
    DB_FindXAssetHeader_Detour = Detour(DB_FindXAssetHeader, DB_FindXAssetHeader_Hook);
    DB_FindXAssetHeader_Detour.Install();

    DB_IsXAssetDefault_Detour = Detour(DB_IsXAssetDefault, DB_IsXAssetDefault_Hook);
    DB_IsXAssetDefault_Detour.Install();
#endif
    // What the plugin's start cost the system pool is the difference to the "plugin start" line.
    WeaponPacksLogMemory("after init");
    {
        // CodXe takes no system-pool block at start (the custom maps page arena comes from the game's pool once the
        // game sets it up): 0 here, the frontend then has what a launch without CodXe has. "lowest" is the low-water
        // mark of the free system pages; every later [Memory] line carries it.
        unsigned title = 0, system = 0;
        WeaponPacksPagesFree(title, system);
        codxe_log::Print("[codxe][IW5][Memory] init: system pages %u before, %u after (CodXe took %d), lowest %u; "
                         "title pages %u\n",
                         g_startSystem, system, static_cast<int>(g_startSystem) - static_cast<int>(system),
                         WeaponPacksSystemPagesLow(), title);
        WeaponPacksLiveCheckStart(g_startSystem, system);
    }
}

IW5_MP_Plugin::~IW5_MP_Plugin()
{
    ResetLoadedScripts(true);
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
    // The custom-map menu goes first: its entries are taken out of the title and its state is reset
    // before the other modules remove their own patches (the menu code checks the engine code they patch).
    CustomMaps::Teardown();
#else
    DB_FindXAssetHeader_Detour.Remove();
    DB_IsXAssetDefault_Detour.Remove();
#endif
    // The modules are taken down after this line; the pages they leave are logged at the next start.
    WeaponPacksLogMemory("teardown, before the modules are taken down");
    codxe_log::Stop();
}

} // namespace mp
} // namespace iw5
