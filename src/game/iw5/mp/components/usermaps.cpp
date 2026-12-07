#include "pch.h"
#include "common/log.h"
#include "usermaps.h"
#include "overrides.h"
#include "weapon_packs.h"
#include "mod_scripts.h"

#include "common/sha256.h"
#include "common/usermaps.h"
#include "usermaps_paths.h"

namespace iw5
{
namespace mp
{
namespace
{
const char *const FASTFILE_EXTENSION = ".ff";
const size_t MAX_OPEN_FASTFILES = 8;
// Files of the usermaps folder whose size, date and hash are remembered (232 bytes each, 7.4 KB in all, no heap).
// When all are taken the entry used longest ago is given to the new file, so an open is never refused for space.
const size_t MAX_MANIFEST_FILES = 32;
const size_t ZONE_CAPACITY = 48;
const size_t PATH_CAPACITY = 128;
const DWORD HASH_BUFFER_SIZE = 4 * 1024; // on the reading thread's stack

// Everything below runs on the game's threads (file opens and the fastfile reader) and therefore takes no
// memory from the plugin's heap: fixed records, fixed path buffers and a hash buffer on the stack. A heap block
// taken on a title thread can grow that heap into title memory, which the kernel frees when the title
// exits while the plugin stays loaded; the plugin then faulted inside RtlAllocateHeap on the next launch
// (MP -> SP -> MP), on the first file open. The code between the hook-path begin and end markers (here and
// in overrides.cpp) must stay free of heap use.
// hook-path begin

// One fastfile of a usermap as it was found on disk. The entry is refreshed whenever the game
// opens the file, so a fastfile changed on disk is read afresh (the menu's list of maps is read once per launch).
struct ManifestFile
{
    char zone[ZONE_CAPACITY];
    char path[PATH_CAPACITY];
    ULONGLONG size;
    FILETIME written;
    bool hashed;
    uint8_t sha256[sha256::DIGEST_SIZE];
    DWORD used; // g_manifest_clock when the file was last opened
};

// A usermap fastfile the game reads through a handle this module redirected.
struct OpenFastfile
{
    HANDLE handle;
    char zone[ZONE_CAPACITY];
    bool admitted; // C-m3: its DB_BeginFastfileRead came; the slot may be taken by a newer open first
};

CRITICAL_SECTION g_lock;
// Set while the module is built: g_lock exists and the state below belongs to this launch. The functions other
// modules call (the custom-map runtime calls them whether or not this module is on) do nothing without it.
volatile bool g_ready = false;
ManifestFile g_manifest[MAX_MANIFEST_FILES];
size_t g_manifest_count = 0;
DWORD g_manifest_clock = 0;
OpenFastfile g_open_fastfiles[MAX_OPEN_FASTFILES];
size_t g_next_open_fastfile = 0;

Detour CreateFileA_Detour;
Detour DB_BeginFastfileRead_Detour;

class Lock
{
  public:
    explicit Lock(CRITICAL_SECTION &section) : m_section(section)
    {
        EnterCriticalSection(&m_section);
    }
    ~Lock()
    {
        LeaveCriticalSection(&m_section);
    }

  private:
    CRITICAL_SECTION &m_section;
    Lock(const Lock &);
    Lock &operator=(const Lock &);
};

void CopyText(char *out, size_t capacity, const char *in)
{
    size_t i = 0;
    for (; in && in[i] && i + 1 < capacity; ++i)
        out[i] = in[i];
    out[i] = '\0';
}

ManifestFile *FindManifestFile(const char *zone)
{
    for (size_t i = 0; i < g_manifest_count; ++i)
    {
        if (_stricmp(g_manifest[i].zone, zone) == 0)
            return &g_manifest[i];
    }
    return nullptr;
}

// Whether an open of the zone has not had its read admitted yet. Called with g_lock held.
bool OpenWaitsForRead(const char *zone)
{
    for (size_t i = 0; i < MAX_OPEN_FASTFILES; ++i)
    {
        if (g_open_fastfiles[i].handle != INVALID_HANDLE_VALUE && !g_open_fastfiles[i].admitted &&
            _stricmp(g_open_fastfiles[i].zone, zone) == 0)
            return true;
    }
    return false;
}
static_assert(MAX_MANIFEST_FILES > MAX_OPEN_FASTFILES, "an entry without a waiting open must always exist");

// Looks the zone up in the usermaps folder and records what is on disk. Returns false when the
// zone is not a usermap fastfile.
// CodXe's own menu zone (the 7-slot alternate game modes menu), shipped as games\\iw5\\codxe_ui.ff.
const char CODXE_UI_ZONE[] = "codxe_ui";
const char CODXE_UI_PATH[] = "codxe:\\codxe_ui.ff";

bool RefreshManifestFile(const char *zone, char (&path)[PATH_CAPACITY])
{
    // The override zone "mod" is the active mod's mod.ff and "mod_base<n>" that of base mod n (fixed paths taken
    // when the plugin started). The zone "codxe_ui" is CodXe's own menu zone, codxe:\codxe_ui.ff
    // (games\iw5\codxe_ui.ff).
    const int mod = OverridesModOfZone(zone);
    if (mod >= 0)
    {
        const char *modFastfile = OverridesModFastfilePathAt(static_cast<unsigned>(mod));
        if (!modFastfile || !modFastfile[0] || std::strlen(modFastfile) >= PATH_CAPACITY)
            return false;
        CopyText(path, PATH_CAPACITY, modFastfile);
    }
    else if (_stricmp(zone, CODXE_UI_ZONE) == 0)
        CopyText(path, PATH_CAPACITY, CODXE_UI_PATH);
    else if (WeaponPacksZonePath(zone, path, sizeof(path)))
    {
        // a weapon pack's mod.ff (weapons\<pack>\mod.ff)
    }
    else if (!usermaps_paths::FastfilePath(zone, path, sizeof(path)))
        return false;

    WIN32_FILE_ATTRIBUTE_DATA attributes;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &attributes) ||
        (attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return false;

    const ULONGLONG size = (static_cast<ULONGLONG>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;

    Lock lock(g_lock);
    ManifestFile *file = FindManifestFile(zone);
    if (!file)
    {
        if (g_manifest_count < MAX_MANIFEST_FILES)
            file = &g_manifest[g_manifest_count++];
        else
        {
            // Full: the entry used longest ago is taken, except one whose open still waits for its read (the
            // admission reads it). There are more entries than open slots, so one is always free. The file it
            // described is looked up and hashed again when the game opens it again.
            for (size_t i = 0; i < MAX_MANIFEST_FILES; ++i)
            {
                if (OpenWaitsForRead(g_manifest[i].zone))
                    continue;
                if (!file || static_cast<LONG>(g_manifest[i].used - file->used) < 0)
                    file = &g_manifest[i];
            }
            if (!file)
            {
                codxe_log::Print("[codxe][IW5][Usermaps] manifest full (%u files); %s not redirected\n",
                         static_cast<unsigned>(MAX_MANIFEST_FILES), zone);
                return false;
            }
        }
        std::memset(file, 0, sizeof(*file));
        CopyText(file->zone, sizeof(file->zone), zone);
    }
    file->used = ++g_manifest_clock;

    // A file that changed on disk gets a new hash the next time it is admitted.
    if (std::strcmp(file->path, path) != 0 || file->size != size ||
        CompareFileTime(&file->written, &attributes.ftLastWriteTime) != 0)
        file->hashed = false;
    CopyText(file->path, sizeof(file->path), path);
    file->size = size;
    file->written = attributes.ftLastWriteTime;
    return true;
}

void RememberOpenFastfile(HANDLE handle, const char *zone)
{
    Lock lock(g_lock);
    for (size_t i = 0; i < MAX_OPEN_FASTFILES; ++i)
    {
        // The kernel reuses handle values; a reused value always describes the newest open.
        if (g_open_fastfiles[i].handle == handle)
        {
            CopyText(g_open_fastfiles[i].zone, sizeof(g_open_fastfiles[i].zone), zone);
            g_open_fastfiles[i].admitted = false;
            return;
        }
    }
    // C-m3: a free or already admitted slot first, so an open still waiting for its read is not pushed out by
    // later opens; only when every slot waits is the oldest one taken.
    size_t slot = MAX_OPEN_FASTFILES;
    for (size_t k = 0; k < MAX_OPEN_FASTFILES && slot == MAX_OPEN_FASTFILES; ++k)
    {
        const size_t i = (g_next_open_fastfile + k) % MAX_OPEN_FASTFILES;
        if (g_open_fastfiles[i].handle == INVALID_HANDLE_VALUE || g_open_fastfiles[i].admitted)
            slot = i;
    }
    if (slot == MAX_OPEN_FASTFILES)
    {
        slot = g_next_open_fastfile;
        codxe_log::Print("[codxe][IW5][Usermaps] %u fastfile opens wait for their read; %s pushed out\n",
                 static_cast<unsigned>(MAX_OPEN_FASTFILES), g_open_fastfiles[slot].zone);
    }
    g_open_fastfiles[slot].handle = handle;
    g_open_fastfiles[slot].admitted = false;
    CopyText(g_open_fastfiles[slot].zone, sizeof(g_open_fastfiles[slot].zone), zone);
    g_next_open_fastfile = (slot + 1) % MAX_OPEN_FASTFILES;
}

bool HashFile(const char *path, ULONGLONG expectedSize, uint8_t digest[sha256::DIGEST_SIZE])
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    uint8_t buffer[HASH_BUFFER_SIZE];
    sha256::Hasher hasher;
    ULONGLONG total = 0;
    bool ok = true;
    for (;;)
    {
        DWORD read = 0;
        if (!ReadFile(file, buffer, HASH_BUFFER_SIZE, &read, nullptr))
        {
            ok = false;
            break;
        }
        if (read == 0)
            break;
        hasher.Update(buffer, read);
        total += read;
    }
    CloseHandle(file);

    if (!ok || total != expectedSize)
        return false;
    hasher.Final(digest);
    return true;
}

// Notices for the player (a fastfile that was not admitted, an asset a usermap may not replace), four fixed slots;
// the frame thread takes and shows them. Not called with g_lock held.
const size_t NOTICE_SLOTS = 4;
char g_notices[NOTICE_SLOTS][96] = {};
size_t g_notice_head = 0, g_notice_count = 0;

void PostNotice(const char *zone, const char *reason)
{
    char text[96];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%s: %s", zone, reason);
    Lock lock(g_lock);
    for (size_t i = 0; i < g_notice_count; ++i)
        if (std::strcmp(g_notices[(g_notice_head + i) % NOTICE_SLOTS], text) == 0)
            return;
    if (g_notice_count >= NOTICE_SLOTS)
        return;
    CopyText(g_notices[(g_notice_head + g_notice_count) % NOTICE_SLOTS], sizeof(g_notices[0]), text);
    ++g_notice_count;
}

// The usermap zone the fastfile reader is loading: recorded when a usermap fastfile is admitted and
// valid while the reader's current file is still that file (same object, handle and name). The mod's mod.ff is
// not a usermap zone; its admitted file is recorded on its own (g_loadingMod).
struct LoadingZone
{
    const DBFile *file;
    HANDLE handle;
    char zone[ZONE_CAPACITY];
    char map[ZONE_CAPACITY];
};
LoadingZone g_loading = {};
struct LoadingMod
{
    const DBFile *file;
    HANDLE handle;
    int mod; // OverridesModOfZone of its zone
};
LoadingMod g_loadingMod = {};

void RecordLoadingZone(const DBFile *file, const char *zone)
{
    Lock lock(g_lock);
    g_loading.file = nullptr;
    g_loading.handle = INVALID_HANDLE_VALUE;
    g_loading.zone[0] = '\0';
    g_loading.map[0] = '\0';
    g_loadingMod.file = nullptr;
    g_loadingMod.handle = INVALID_HANDLE_VALUE;
    g_loadingMod.mod = -1;
    const int mod = file && zone ? OverridesModOfZone(zone) : -1;
    if (mod >= 0)
    {
        g_loadingMod.file = file;
        g_loadingMod.handle = file->handle.handle;
        g_loadingMod.mod = mod;
        return;
    }
    if (!file || !zone || _stricmp(zone, CODXE_UI_ZONE) == 0 ||
        !usermaps_paths::MapFolderOfZone(zone, g_loading.map, sizeof(g_loading.map)))
        return;
    g_loading.file = file;
    g_loading.handle = file->handle.handle;
    CopyText(g_loading.zone, sizeof(g_loading.zone), zone);
}

bool LoadingUsermapZone(char (&zone)[ZONE_CAPACITY], char (&map)[ZONE_CAPACITY])
{
    const DBFile *file = *g_load_file;
    if (!file)
        return false;
    Lock lock(g_lock);
    if (!g_loading.zone[0] || file != g_loading.file || file->handle.handle != g_loading.handle ||
        _strnicmp(file->name, g_loading.zone, sizeof(file->name)) != 0)
        return false;
    CopyText(zone, sizeof(zone), g_loading.zone);
    CopyText(map, sizeof(map), g_loading.map);
    return true;
}

// The mod (OverridesModOfZone) whose admitted mod.ff is the reader's current file (same object, handle and name),
// or -1.
int LoadingModZone()
{
    const DBFile *file = *g_load_file;
    if (!file)
        return -1;
    Lock lock(g_lock);
    if (g_loadingMod.mod < 0 || !g_loadingMod.file || file != g_loadingMod.file ||
        file->handle.handle != g_loadingMod.handle ||
        _strnicmp(file->name, OverridesModZoneAt(static_cast<unsigned>(g_loadingMod.mod)), sizeof(file->name)) != 0)
        return -1;
    return g_loadingMod.mod;
}

// Decides whether the unsigned fastfile the game is about to read is a usermap fastfile this
// module handed to it (same handle and name as the redirected open, unchanged size). The SHA-256 is integrity
// logging only: it is read from a second handle on the same path, written to the debug output and compared with
// nothing; a package does not declare a digest, so the hash is not an authentication of what the game reads.
bool AdmitUsermapFastfile(const DBFile *file)
{
    char zone[ZONE_CAPACITY] = {0};
    char path[PATH_CAPACITY] = {0};
    ULONGLONG size = 0;
    bool hashed = false;
    uint8_t digest[sha256::DIGEST_SIZE];
    {
        Lock lock(g_lock);
        for (size_t i = 0; i < MAX_OPEN_FASTFILES; ++i)
        {
            if (g_open_fastfiles[i].handle == file->handle.handle &&
                _strnicmp(g_open_fastfiles[i].zone, file->name, sizeof(file->name)) == 0)
            {
                CopyText(zone, sizeof(zone), g_open_fastfiles[i].zone);
                g_open_fastfiles[i].admitted = true;
            }
        }
        if (!zone[0])
            return false;

        const ManifestFile *manifest = FindManifestFile(zone);
        if (!manifest)
            return false;
        CopyText(path, sizeof(path), manifest->path);
        size = manifest->size;
        hashed = manifest->hashed;
        std::memcpy(digest, manifest->sha256, sizeof(digest));
    }

    DWORD high = 0;
    const DWORD low = GetFileSize(file->handle.handle, &high);
    if ((low == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) ||
        ((static_cast<ULONGLONG>(high) << 32) | low) != size)
    {
        codxe_log::Print("[codxe][IW5][Usermaps] %s changed after it was opened; not admitted\n", path);
        PostNotice(zone, "file changed while loading");
        return false;
    }

    if (!hashed)
    {
        if (!HashFile(path, size, digest))
        {
            codxe_log::Print("[codxe][IW5][Usermaps] could not hash %s; not admitted\n", path);
            PostNotice(zone, "file could not be read");
            return false;
        }

        Lock lock(g_lock);
        ManifestFile *manifest = FindManifestFile(zone);
        if (!manifest || std::strcmp(manifest->path, path) != 0 || manifest->size != size)
            return false;
        std::memcpy(manifest->sha256, digest, sizeof(digest));
        manifest->hashed = true;
    }

    char hex[2 * sha256::DIGEST_SIZE + 1];
    usermaps_paths::Hex(digest, sha256::DIGEST_SIZE, hex);
    codxe_log::Print("[codxe][IW5][Usermaps] admitted %s size=%I64u sha256=%s\n", path, size, hex);
    RecordLoadingZone(file, zone);
    return true;
}

HANDLE CreateFileA_Hook(const char *filename, DWORD desiredAccess, DWORD shareMode,
                        LPSECURITY_ATTRIBUTES securityAttributes, DWORD creationDisposition, DWORD flagsAndAttributes,
                        HANDLE templateFile)
{
    const auto original = CreateFileA_Detour.GetOriginal<GameCreateFileA_t>();

    if (creationDisposition == OPEN_EXISTING && (desiredAccess & GENERIC_READ) && !(desiredAccess & GENERIC_WRITE))
    {
        char zone[ZONE_CAPACITY];
        char path[PATH_CAPACITY];
        if (usermaps_paths::ZoneFromPath(filename, zone, sizeof(zone)) && RefreshManifestFile(zone, path))
        {
            const HANDLE handle = original(path, desiredAccess, shareMode, securityAttributes, creationDisposition,
                                           flagsAndAttributes, templateFile);
            if (handle != INVALID_HANDLE_VALUE)
            {
                RememberOpenFastfile(handle, zone);
                codxe_log::Print("[codxe][IW5][Usermaps] redirecting %s to %s\n", filename, path);
                return handle;
            }
            codxe_log::Print("[codxe][IW5][Usermaps] could not open %s\n", path);
        }
    }

    return original(filename, desiredAccess, shareMode, securityAttributes, creationDisposition, flagsAndAttributes,
                    templateFile);
}

// The game reads an unsigned fastfile only from a memory buffer: when the file has a handle it
// stops with a disc read error before the decoder is set up. Usermap fastfiles are unsigned, so
// for a file this module redirected the decoder is set up here with the game's own routine, and
// the game's check is left in place for every other file.
bool BeginUsermapFastfileRead(int isSigned)
{
    RecordLoadingZone(nullptr, nullptr); // a new file: no usermap zone until this one is admitted
    if (isSigned)
        return false;

    const DBFile *file = *g_load_file;
    if (!file || !file->handle.handle || !AdmitUsermapFastfile(file))
        return false;

    *g_fastfile_decoder_mode = 1;
    if (DB_InitFastfileDecoder(g_load_stream, 0, file->name) == 0)
        return true;
    codxe_log::Print("[codxe][IW5][Usermaps] decoder setup failed for %s\n", file->name);
    return false;
}

void DB_BeginFastfileRead_Hook(int isSigned)
{
    if (!BeginUsermapFastfileRead(isSigned))
        DB_BeginFastfileRead_Detour.GetOriginal<DB_BeginFastfileRead_t>()(isSigned);
}

// The game's asset registration (sub_821EF3F0, called by every per-type add routine of the zone loader with the
// database lock held): it returns the entry the zone's asset slot takes its header from and writes that header
// to *header. An asset of a later zone replaces a loaded one of the same name for the whole game.
//
// While a usermap zone is loading, an .arena rawfile or a font that is already loaded is not replaced: the
// loaded entry is answered, as the game itself does for an asset it keeps, so the zone's slot points at the
// game's asset; the zone's copy stays unused in its memory and leaves with the zone. The player is told which map
// tried it. An image of a usermap zone is reported to the per-map image overrides once it is registered.
//
// A script, rawfile or string table the active mod has a file for takes the mod's data here, before it is registered
// (the data was prepared when the mod folder was read; nothing is allocated on this path).
//
// A light def or impact fx table a mod's mod.ff loaded stays in front of a map zone's copy of the same name
// (OverridesKeepModAsset).
Detour DB_LinkXAssetEntry_Detour;

const char *AssetTypeLabel(XAssetType type)
{
    return type == ASSET_TYPE_FONT ? "font" : "rawfile";
}

XAssetEntry *LinkKeepingGlobalAssets(XAssetType type, XAssetHeader *header);

// One more script asset through the game's registration (overrides.cpp adds a mod's new script with it, inside this
// hook, with the database lock held): the asset the game keeps, or null.
void *LinkModScript(void *asset)
{
    XAssetHeader header;
    header.data = asset;
    XAssetEntry *const entry =
        DB_LinkXAssetEntry_Detour.GetOriginal<DB_LinkXAssetEntry_t>()(ASSET_TYPE_SCRIPTFILE, &header);
    return entry && entry->asset.header.data == header.data ? header.data : nullptr;
}

bool ScriptAssetLoaded(const char *name)
{
    return DB_FindXAssetEntry(ASSET_TYPE_SCRIPTFILE, name) != nullptr;
}

XAssetEntry *DB_LinkXAssetEntry_Hook(XAssetType type, XAssetHeader *header)
{
    const auto original = DB_LinkXAssetEntry_Detour.GetOriginal<DB_LinkXAssetEntry_t>();
    if (type == ASSET_TYPE_SCRIPTFILE && header && header->data)
    {
        // A script of any zone with a .gscbin replacement in the active mod takes the mod's script into the
        // zone's own ScriptFile: the bytecode must stay in the game's script code region (overrides.cpp).
        XAsset script;
        script.type = type;
        script.header = *header;
        const char *scriptName = DB_GetXAssetName(&script);
        const bool named = scriptName && scriptName[0] != ',';
        // At the first map script of the launch the mods' .gscbin files whose names no loaded zone carries are added
        // as script assets of their own, before this script registers (overrides.cpp).
        if (named)
            OverridesScriptsBeforeLink(scriptName, LinkModScript, ScriptAssetLoaded);
        if (named && OverridesServeScript(scriptName, header->data))
            codxe_log::Print("[codxe][IW5][Usermaps] script %s served from the mod\n", scriptName);
        XAssetEntry *const scriptEntry = original(type, header);
        // A script a mod's own zone registers under scripts/ is noted with the asset the game keeps and the mod it
        // came from; the mod scripts module loads it at each map start (mod_scripts.cpp). Every script is also
        // reported to the overrides module (a mod zone's for openfile, a zone that stays for longer .gscbin files).
        const int scriptMod = named && header->data ? LoadingModZone() : -1;
        if (named && header->data)
            OverridesScriptLinked(scriptName, header->data,
                                  scriptEntry && scriptEntry->asset.header.data == header->data, scriptMod);
        if (scriptMod >= 0)
            ModScriptsNoteZoneScript(scriptName, header->data,
                                     scriptEntry && scriptEntry->asset.header.data == header->data,
                                     static_cast<unsigned>(scriptMod));
        return scriptEntry;
    }
    if (type == ASSET_TYPE_IMAGE && header && header->data)
    {
        // The routine copies the zone's image into a pool slot of its own and writes that slot to *header; the
        // zone's pointer is not the asset the game uses. The image the zone registered is the one written back,
        // and it is the loaded one only when the returned entry holds it: an image of the same name already loaded
        // from another zone stays the loaded one, with the new image linked behind it as an override.
        // An images-folder or mod image of that name is written into it here, before its first draw (any zone).
        XAsset image;
        image.type = type;
        image.header = *header;
        const char *imageName = DB_GetXAssetName(&image);
        char imageZone[ZONE_CAPACITY], imageMap[ZONE_CAPACITY];
        const bool usermap = imageName && LoadingUsermapZone(imageZone, imageMap);
        XAssetEntry *const entry = original(type, header);
        const void *const registered = header->data;
        const bool loaded = registered && entry && entry->asset.header.data == registered;
        if (usermap && registered)
            OverridesNoteMapImage(imageMap, imageName, registered, loaded);
        if (imageName && loaded)
            OverridesApplyRegisteredImage(imageName, registered);
        return entry;
    }
    if (type == ASSET_TYPE_MAP_ENTS && header && header->data)
        OverridesNoteMapEnts(header->data); // logs whether the map has a nuke site while gtnw is offered
    if ((type == ASSET_TYPE_LIGHT_DEF || type == ASSET_TYPE_IMPACT_FX) && header && header->data)
    {
        // A map zone (or ui_mp) would replace a mod's light def or impact fx table of the same name when its load
        // ends (the game's allow list passes these two types for a flag-0 load): the mod's is kept in front instead,
        // as the game keeps an asset it does not let a zone replace. The zone's copy stays unused in its memory.
        XAsset kept;
        kept.type = type;
        kept.header = *header;
        const char *keptName = DB_GetXAssetName(&kept);
        XAssetEntry *const existing =
            keptName && keptName[0] != ',' ? DB_FindXAssetEntry(type, keptName) : nullptr;
        if (existing && existing->asset.header.data && existing->asset.header.data != header->data &&
            OverridesKeepModAsset(type, keptName, existing->zoneIndex))
        {
            *header = existing->asset.header;
            return existing;
        }
    }
    if ((type == ASSET_TYPE_RAWFILE || type == ASSET_TYPE_STRINGTABLE) && header && header->data)
    {
        // A rawfile or string table of any zone with a file in the active mod takes the mod's data before it is
        // registered, so code that reads it while its zone still loads sees the mod's file (overrides.cpp).
        XAsset served;
        served.type = type;
        served.header = *header;
        const char *servedName = DB_GetXAssetName(&served);
        if (servedName && servedName[0] != ',' && OverridesServeAsset(type, servedName, header->data))
        {
            XAssetEntry *const entry = LinkKeepingGlobalAssets(type, header);
            OverridesNoteServedAsset(type, servedName, header->data, entry ? entry->asset.header.data : nullptr);
            return entry;
        }
    }
    return LinkKeepingGlobalAssets(type, header);
}

// The registration of a rawfile or font, with the global assets of the game kept while a usermap zone loads; every
// other asset goes to the game's routine as it is.
XAssetEntry *LinkKeepingGlobalAssets(XAssetType type, XAssetHeader *header)
{
    const auto original = DB_LinkXAssetEntry_Detour.GetOriginal<DB_LinkXAssetEntry_t>();
    if ((type != ASSET_TYPE_RAWFILE && type != ASSET_TYPE_FONT) || !header || !header->data)
        return original(type, header);
    char zone[ZONE_CAPACITY], map[ZONE_CAPACITY];
    if (!LoadingUsermapZone(zone, map))
        return original(type, header);
    XAsset asset;
    asset.type = type;
    asset.header = *header;
    const char *name = DB_GetXAssetName(&asset);
    if (!name)
        return original(type, header);

    if (usermaps_paths::IsGlobalAsset(type, name))
    {
        XAssetEntry *const existing = DB_FindXAssetEntry(type, name);
        if (existing && existing->asset.header.data && existing->asset.header.data != header->data)
        {
            codxe_log::Print("[codxe][IW5][Usermaps] kept the game's %s %s: zone %s may not replace it\n", AssetTypeLabel(type),
                     name, zone);
            char reason[80];
            _snprintf_s(reason, sizeof(reason), _TRUNCATE, "replaces %s, kept the game's", name);
            PostNotice(map, reason);
            *header = existing->asset.header;
            return existing;
        }
    }
    return original(type, header);
}

// The first eight words of the registration routine (mflr r12; bl __savegprlr_18; stwu r1, -0xD0(r1);
// lwz r11, 0(r4); mr r27, r3; addi r3, r1, 0x50; stw r27, 0x50(r1); mr r19, r4) and of the two routines the hook
// calls: the entry lookup (sub_821EE920) and the asset name (sub_821AB560).
const uint32_t DB_LINK_XASSET_ENTRY_CODE[] = {0x7D8802A6, 0x48368EBD, 0x9421FF30, 0x81640000,
                                              0x7C7B1B78, 0x38610050, 0x93610050, 0x7C932378};
const uint32_t DB_FIND_XASSET_ENTRY_CODE[] = {0x7D8802A6, 0x483699B5, 0x9421FF80, 0x7C9C2378,
                                              0x7C7E1B78, 0x7C641B78, 0x7F83E378, 0x4BFFFBED};
const uint32_t DB_GET_XASSET_NAME_CODE[] = {0x81630000, 0x3D40825A, 0x38630004, 0x392A3758,
                                            0x5568103A, 0x7CE8482E, 0x7CE903A6, 0x4E800420};
// hook-path end

bool HoldsCode(const void *address, const uint32_t *expected, size_t count)
{
    const uint32_t *code = reinterpret_cast<const uint32_t *>(address);
    for (size_t i = 0; i < count; ++i)
    {
        if (code[i] != expected[i])
            return false;
    }
    return true;
}

// mflr r12; stw r12, -8(r1); stwu r1, -0x60(r1); lis r11, 0x8289
const uint32_t DB_BEGIN_FASTFILE_READ_PROLOGUE[] = {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x3D608289};

bool HoldsExpectedPrologue()
{
    const uint32_t *code = reinterpret_cast<const uint32_t *>(DB_BeginFastfileRead);
    for (size_t i = 0; i < ARRAYSIZE(DB_BEGIN_FASTFILE_READ_PROLOGUE); ++i)
    {
        if (code[i] != DB_BEGIN_FASTFILE_READ_PROLOGUE[i])
            return false;
    }
    return true;
}

} // namespace

namespace
{
// The maps and fastfiles in the usermaps folder (the load summary): a map is a folder mp_<name> holding
// <folder>.ff; its files are every .ff in that folder. These two read the folder with the heap and run only
// in the constructor, on the plugin construction thread.
// A folder named as a companion zone (_load, _patch, _preview) is not a map of its own.
bool IsCompanionFolder(const std::string &name)
{
    return (name.size() > 5 && _stricmp(name.c_str() + name.size() - 5, "_load") == 0) ||
           (name.size() > 6 && _stricmp(name.c_str() + name.size() - 6, "_patch") == 0) ||
           (name.size() > 8 && _stricmp(name.c_str() + name.size() - 8, "_preview") == 0);
}

void CountFolderNow(unsigned &maps, unsigned &files)
{
    maps = 0;
    files = 0;
    WIN32_FIND_DATAA folder;
    const std::string pattern = filesystem::JoinPath(usermaps::GetDirectory(), "*");
    HANDLE folders = FindFirstFileA(pattern.c_str(), &folder);
    if (folders == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (!(folder.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !usermaps::IsMultiplayerName(folder.cFileName))
            continue;
        const std::string name = folder.cFileName;
        const std::string directory = filesystem::JoinPath(usermaps::GetDirectory(), name.c_str());
        // Counted as the menu lists them (ScanFolderNow): no companion folder, no name too long for a map record.
        if (!IsCompanionFolder(name) && name.size() < sizeof(UsermapScanItem().zone) &&
            filesystem::FileExists(
                filesystem::JoinPath(directory.c_str(), (name + FASTFILE_EXTENSION).c_str()).c_str()))
            ++maps;
        WIN32_FIND_DATAA file;
        const std::string filePattern = filesystem::JoinPath(directory.c_str(), "*.ff");
        HANDLE found = FindFirstFileA(filePattern.c_str(), &file);
        if (found == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            if (!(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                ++files;
        } while (FindNextFileA(found, &file));
        FindClose(found);
    } while (FindNextFileA(folders, &folder));
    FindClose(folders);
}

void CopyField(char *out, size_t capacity, const std::string &in)
{
    size_t i = 0;
    for (; i < in.size() && i + 1 < capacity; ++i)
        out[i] = in[i];
    out[i] = '\0';
}

unsigned ScanFolderNow(UsermapScanItem *out, unsigned capacity, unsigned &total)
{
    total = 0;
    std::vector<std::string> names;
    WIN32_FIND_DATAA folder;
    const std::string pattern = filesystem::JoinPath(usermaps::GetDirectory(), "*");
    HANDLE folders = FindFirstFileA(pattern.c_str(), &folder);
    if (folders == INVALID_HANDLE_VALUE)
        return 0;
    do
    {
        if (!(folder.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !usermaps::IsMultiplayerName(folder.cFileName))
            continue;
        const std::string name = folder.cFileName;
        if (IsCompanionFolder(name))
            continue;
        const std::string directory = filesystem::JoinPath(usermaps::GetDirectory(), name.c_str());
        if (!filesystem::FileExists(
                filesystem::JoinPath(directory.c_str(), (name + FASTFILE_EXTENSION).c_str()).c_str()))
        {
            // No map without its zone: not listed, and the player is told once (at the menu).
            char text[64];
            _snprintf_s(text, sizeof(text), _TRUNCATE, "Custom map %s: missing %s.ff", name.c_str(), name.c_str());
            codxe_log::Print("[codxe][IW5][Usermaps] map folder %s not listed: no %s.ff in it\n", name.c_str(),
                             name.c_str());
            xbox::NoticeOnce(xbox::NOTICE_MAP, text);
            continue;
        }
        // The menu's map records hold 31 characters; a longer folder name would be listed cut short and could not
        // start, so it is not listed and the player is told.
        if (name.size() >= sizeof(UsermapScanItem().zone))
        {
            codxe_log::Print("[codxe][IW5][Usermaps] map folder %s not listed: name longer than %u characters\n", name.c_str(),
                     static_cast<unsigned>(sizeof(UsermapScanItem().zone) - 1));
            char shortName[24];
            CopyText(shortName, sizeof(shortName), name.c_str());
            PostNotice(shortName, "folder name over 31 characters, not listed");
            xbox::NoticeOnce(xbox::NOTICE_MAP, "Custom map folder name over 31 characters");
            continue;
        }
        names.push_back(name);
    } while (FindNextFileA(folders, &folder));
    FindClose(folders);
    std::sort(names.begin(), names.end(),
              [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    total = static_cast<unsigned>(names.size());
    unsigned written = 0;
    for (size_t i = 0; i < names.size() && written < capacity; ++i)
    {
        UsermapScanItem &item = out[written++];
        std::memset(&item, 0, sizeof(item));
        CopyField(item.zone, sizeof(item.zone), names[i]);
        arena::Entry entry;
        const std::string directory = filesystem::JoinPath(usermaps::GetDirectory(), names[i].c_str());
        item.preview = filesystem::FileExists(
            filesystem::JoinPath(directory.c_str(), (names[i] + "_preview" + FASTFILE_EXTENSION).c_str()).c_str());
        item.load = filesystem::FileExists(
            filesystem::JoinPath(directory.c_str(), (names[i] + "_load" + FASTFILE_EXTENSION).c_str()).c_str());
        {
            // <zone>.modes: one line of mode names (lowercase letters and digits), written by the packager.
            const std::string modesPath = filesystem::JoinPath(directory.c_str(), (names[i] + ".modes").c_str());
            HANDLE file = CreateFileA(modesPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE)
            {
                char text[128] = {};
                DWORD read = 0;
                if (ReadFile(file, text, sizeof(text) - 1, &read, nullptr))
                {
                    size_t n = 0;
                    for (DWORD k = 0; k < read && text[k] != '\r' && text[k] != '\n' && n + 1 < sizeof(item.modes); ++k)
                    {
                        const char c = text[k];
                        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ')
                            item.modes[n++] = c;
                    }
                    item.modes[n] = '\0';
                    item.modesKnown = true;
                }
                CloseHandle(file);
            }
        }
        item.arena = usermaps::ReadArenaEntry(directory, names[i], entry);
        if (item.arena)
        {
            CopyField(item.longname, sizeof(item.longname), entry.longname);
            CopyField(item.description, sizeof(item.description), entry.description);
            CopyField(item.mapimage, sizeof(item.mapimage), entry.mapimage);
            CopyField(item.gametype, sizeof(item.gametype), entry.gametype);
        }
    }
    return written;
}

const unsigned SCAN_CAPACITY = 16;
UsermapScanItem g_scan_items[SCAN_CAPACITY];
unsigned g_scan_written = 0, g_scan_total = 0, g_count_maps = 0, g_count_files = 0;
} // namespace

// Results of the constructor's folder read, copied for the custom-map menu (no file or heap use here).
// Decided once, when the plugin starts (with the usermaps scan), and never again: no file access in a frame, and
// a missing file means the zone is never requested and nothing of the menu zone runs.
bool g_codxeUiPresent = false;
bool UsermapsCodxeUiPresent()
{
    return g_codxeUiPresent;
}

void CountUsermapsFolder(unsigned &maps, unsigned &files)
{
    maps = g_count_maps;
    files = g_count_files;
}

const UsermapScanItem *UsermapsScanResult(unsigned &written, unsigned &total)
{
    written = g_scan_written;
    total = g_scan_total;
    return g_scan_items;
}

// The custom-map menu subsystem owns the reader's begin routine when it is built in; it offers every
// fastfile it does not own to this function before the game's check runs.
bool UsermapsBeginFastfileRead(int isSigned)
{
    return g_ready && BeginUsermapFastfileRead(isSigned);
}

void UsermapsPostNotice(const char *name, const char *reason)
{
    if (g_ready && name && reason)
        PostNotice(name, reason);
}

bool UsermapsTakeNotice(char *out, size_t capacity)
{
    if (!g_ready || !out || !capacity)
        return false;
    Lock lock(g_lock);
    if (!g_notice_count)
        return false;
    CopyText(out, capacity, g_notices[g_notice_head]);
    g_notice_head = (g_notice_head + 1) % NOTICE_SLOTS;
    --g_notice_count;
    return true;
}

Usermaps::Usermaps()
{
    InitializeCriticalSection(&g_lock);
    for (size_t i = 0; i < MAX_OPEN_FASTFILES; ++i)
    {
        g_open_fastfiles[i].handle = INVALID_HANDLE_VALUE;
        g_open_fastfiles[i].zone[0] = '\0';
        g_open_fastfiles[i].admitted = false;
    }
    g_next_open_fastfile = 0;
    g_manifest_count = 0; // every launch hashes its files afresh
    g_manifest_clock = 0;
    g_notice_head = g_notice_count = 0;
    g_loading.file = nullptr;
    g_loading.handle = INVALID_HANDLE_VALUE;
    g_loading.zone[0] = g_loading.map[0] = '\0';
    g_loadingMod.file = nullptr;
    g_loadingMod.handle = INVALID_HANDLE_VALUE;
    g_ready = true;

    // The folder is read here, on the construction thread, once per launch.
    CountFolderNow(g_count_maps, g_count_files);
    g_scan_written = ScanFolderNow(g_scan_items, SCAN_CAPACITY, g_scan_total);
    {
        WIN32_FILE_ATTRIBUTE_DATA attributes;
        g_codxeUiPresent = GetFileAttributesExA(CODXE_UI_PATH, GetFileExInfoStandard, &attributes) &&
                           !(attributes.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
        codxe_log::Print("[codxe][IW5][Usermaps] menu zone %s: %s\n", CODXE_UI_PATH,
                 g_codxeUiPresent ? "present (loaded with the preview zones)" : "absent (not requested)");
    }

    // The hook replaces a check inside the fastfile reader, so it is only placed on the code it
    // was written against.
    if (!HoldsExpectedPrologue())
    {
        codxe_log::Print("[codxe][IW5][Usermaps] unexpected code at %p; usermaps are disabled\n", DB_BeginFastfileRead);
        return;
    }

    CreateFileA_Detour = Detour(GameCreateFileA, CreateFileA_Hook);
    CreateFileA_Detour.Install();

    // The asset registration, only on the code the hook was written against.
    if (HoldsCode(DB_LinkXAssetEntry, DB_LINK_XASSET_ENTRY_CODE, ARRAYSIZE(DB_LINK_XASSET_ENTRY_CODE)) &&
        HoldsCode(DB_FindXAssetEntry, DB_FIND_XASSET_ENTRY_CODE, ARRAYSIZE(DB_FIND_XASSET_ENTRY_CODE)) &&
        HoldsCode(DB_GetXAssetName, DB_GET_XASSET_NAME_CODE, ARRAYSIZE(DB_GET_XASSET_NAME_CODE)))
    {
        DB_LinkXAssetEntry_Detour = Detour(DB_LinkXAssetEntry, DB_LinkXAssetEntry_Hook);
        DB_LinkXAssetEntry_Detour.Install();
        codxe_log::Print("[codxe][IW5][Usermaps] asset registration hooked (global assets kept, per-map images, mod "
                         "files served)\n");
    }
    else
        codxe_log::Print("[codxe][IW5][Usermaps] unexpected asset registration code; global assets are not kept\n");

#if !defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
    DB_BeginFastfileRead_Detour = Detour(DB_BeginFastfileRead, DB_BeginFastfileRead_Hook);
    DB_BeginFastfileRead_Detour.Install();
#endif
}

Usermaps::~Usermaps()
{
    DB_LinkXAssetEntry_Detour.Remove();
    DB_BeginFastfileRead_Detour.Remove();
    CreateFileA_Detour.Remove();
    // A later launch may leave this module out: it must then find no lock and no folder results of this launch.
    g_ready = false;
    g_scan_written = g_scan_total = g_count_maps = g_count_files = 0;
    g_codxeUiPresent = false;
    DeleteCriticalSection(&g_lock);
}
} // namespace mp
} // namespace iw5
