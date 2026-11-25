#include "pch.h"
#include "common/log.h"
#include "overrides.h"

#include <algorithm>
#include <cstdarg>

#include "common/config.h"
#include "common/usermaps.h"
#include "image/xenos_texture.h"
#include "devtools.h"
#include "overrides_format.h"
#include "usermaps.h"

namespace iw5
{
namespace mp
{
namespace
{
namespace format = overrides_format;

const int TYPE_IMAGE = 0x08;
const int TYPE_RAWFILE = 0x24;
const int TYPE_STRINGTABLE = 0x26;
const int TYPE_SCRIPTFILE = 0x25;
const int TYPE_STRUCTURED_DATA_DEF = 0x28;
const int TYPE_MAP_ENTS = 0x11;

const unsigned MAX_RAWFILES = 64;
const unsigned MAX_STRING_TABLES = 32;
const unsigned MAX_IMAGES = 32;
const unsigned MAX_SCRIPTS = 64;
const unsigned NAME_CAPACITY = 96;
const unsigned PATH_CAPACITY = 192;
const unsigned MAP_CAPACITY = 64;
const size_t MAX_FILE_BYTES = 4u << 20;   // one loose file
const size_t MAX_LOADED_BYTES = 8u << 20; // all rawfiles and string tables together
const unsigned MAX_CELLS = 16384;

// The engine's asset layouts (Xbox 360 TU24; the same as the development build's type records).
struct RawFileAsset
{
    const char *name;
    int compressedLen;
    int len;
    const char *buffer;
};

// The map entities asset (TU24 MapEnts: name, entity string and its length first, as IW5's).
struct MapEntsAsset
{
    const char *name;
    char *entityString;
    int numEntityChars;
};

struct StringTableAsset
{
    const char *name;
    int columnCount;
    int rowCount;
    format::Cell *values;
};

// The structured data def layouts (TU24: set +8 defs, def stride 52, def +12 enums, +20 structs, +40 root
// type, +48 size; enum 12 bytes; struct 16 bytes; property 20 bytes; as the game's accessors read them, IDA
// 0x82317978, 0x82315C88, 0x82316400).
struct SdEnum
{
    int entryCount;
    int reservedEntryCount;
    format::EnumEntry *entries;
};
struct SdType
{
    int category; // 4 enum, 5 struct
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
struct SdDef
{
    int version;
    unsigned formatChecksum;
    int enumCount;
    SdEnum *enums;
    int structCount;
    SdStruct *structs;
    int indexedArrayCount;
    void *indexedArrays;
    int enumedArrayCount;
    void *enumedArrays;
    SdType rootType;
    unsigned size;
};
struct SdDefSet
{
    const char *name;
    unsigned defCount;
    SdDef *defs;
};

struct ImageAsset
{
    D3DBaseTexture texture; // 0x00, 52 bytes
    int format;             // 0x34
    unsigned char mapType, semantic, category, flags;
    int cardMemory;                      // 0x3C
    unsigned short width, height, depth; // 0x40
    unsigned char levelCount, cached;    // 0x46
    unsigned char *pixels;               // 0x48
    struct
    {
        unsigned short width, height;
        unsigned pixelSize;
    } streams[4];     // 0x4C
    const char *name; // 0x6C
};
static_assert(sizeof(RawFileAsset) == 16 && sizeof(StringTableAsset) == 16 && sizeof(format::Cell) == 8,
              "asset layout");
static_assert(sizeof(D3DBaseTexture) == 52 && sizeof(ImageAsset) == 112, "image layout");

struct RawOverride
{
    char name[NAME_CAPACITY];
    unsigned char *stream; // zlib stream of stored blocks
    int streamLength, length;
    RawFileAsset *asset; // the asset repointed, with its own fields (put back by the destructor)
    int stockCompressed, stockLength;
    const char *stockBuffer;
};

struct TableOverride
{
    char name[NAME_CAPACITY];
    format::Cell *cells;
    int rows, columns;
    StringTableAsset *asset; // the asset repointed, with its own fields (put back by the destructor)
    int stockRows, stockColumns;
    void *stockValues;
};

struct ImageOverride
{
    char name[NAME_CAPACITY];
    char path[PATH_CAPACITY];
    format::DdsInfo info;
    unsigned size;
    const ImageAsset *applied;
    const unsigned char *appliedPixels;
    unsigned appliedWord;
    char map[MAP_CAPACITY];          // The usermaps folder of a per-map image; empty for the mod's
    const void *volatile registered; // the image a zone of that map registered (database thread)
    bool base;                       // From the CoD Xe images folder (always on, no mod needed)
    // The image of that name as it registered, while its texture is not set up yet (the registration runs
    // before the zone loader fills the texture header); the frame thread writes it on the first frame it is ready.
    const void *volatile pending;
    DWORD pendingTick;
    unsigned pendingFrames;
};

// A .gscbin replacement as the game's ScriptFile asset (name, compressedLen, len, bytecodeLen, buffer, bytecode),
// read whole at construction; the asset fields point into data.
struct ScriptAsset
{
    const char *name;
    int compressedLen;
    int len;
    int bytecodeLen;
    const char *buffer;
    unsigned char *bytecode;
};
static_assert(sizeof(ScriptAsset) == 24, "script layout");
struct ScriptOverride
{
    int seen; // Diagnostic: what the loaded entry of that name used last (-1 not checked yet)
    char name[NAME_CAPACITY];
    unsigned char *data;
    ScriptAsset asset;
    // The zone script the mod's bytecode was copied into, its own fields and the bytecode bytes overwritten
    // (backup: bytecodeLen bytes, allocated with the file at start).
    unsigned char *backup;
    ScriptAsset *zone;
    ScriptAsset stock;
};
ScriptOverride g_scripts[MAX_SCRIPTS];
unsigned g_scriptServed = 0;
// The mode table copy with the gtnw row (OverridesApplyModeRows).
const char *const ModeRowGtnw[6] = {
    "gtnw", "PLAYERCARDS_TITLE_GLOBALTHERMO", "OBJECTIVES_GTNW", "weapon_missing_image", "1", "1"};
format::Cell g_modeCells[64 * 6];
StringTableAsset *g_modeTable = nullptr;
format::Cell *g_modeStock = nullptr;
int g_modeStockRows = 0;

// The match rules gametype enum copy with gtnw (OverridesApplyMatchRulesGametypes).
const unsigned MAX_GAMETYPE_ENTRIES = 64;
format::EnumEntry g_gametypeEntries[MAX_GAMETYPE_ENTRIES];
SdEnum *g_gametypeEnum = nullptr;
format::EnumEntry *g_gametypeStock = nullptr;
int g_gametypeStockCount = 0;
bool g_gametypeRefusedLogged = false;

// The server's gametype list with gtnw (OverridesApplyGametypeList). The TU24 list as stored in
// code_post_gfx_mp (rawfile maps/mp/gametypes/_gametypes.txt: 114 bytes, a zlib stream of 89 bytes), the stream
// compared byte for byte before anything is written, and its text.
const unsigned char StockGametypeListStream[89] = {
    0x78, 0xda, 0x1d, 0x8c, 0x4b, 0x0e, 0x80, 0x30, 0x08, 0x05, 0xf7, 0x24, 0x1c, 0x12, 0x5b, 0x5a, 0xeb, 0x07,
    0x9a, 0x4a, 0xf5, 0xfa, 0x3e, 0x5d, 0x30, 0x79, 0xc9, 0x4c, 0xc8, 0x27, 0x53, 0x76, 0xe0, 0xca, 0x38, 0x59,
    0x98, 0x1e, 0x19, 0x4c, 0xbb, 0xc7, 0xca, 0xe4, 0xa6, 0xe5, 0x90, 0xca, 0x24, 0x43, 0x4d, 0x10, 0xa2, 0xb9,
    0x5b, 0x67, 0x4a, 0x51, 0x7e, 0xf4, 0xe1, 0xa8, 0x5a, 0x62, 0xaa, 0xc3, 0x20, 0x23, 0xeb, 0x27, 0xdc, 0xc0,
    0x66, 0x45, 0x53, 0x30, 0x6d, 0xb3, 0xe2, 0x43, 0x9d, 0x06, 0xfd, 0xed, 0x17, 0x4e, 0x23, 0x21, 0x59};
const char StockGametypeListText[] = "dm\r\ndom\r\nsd\r\nsab\r\nwar\r\nkoth\r\noneflag\r\narena\r\ndd\r\nvip\r\nctf\r\n"
                                     "ctfpro\r\noic\r\ngrnd\r\ntdef\r\nconf\r\ninfect\r\njugg\r\ngun\r\ntjugg";
const unsigned GAMETYPE_LIST_CAPACITY = 256;
char g_gametypeListText[GAMETYPE_LIST_CAPACITY];
unsigned char g_gametypeListStream[GAMETYPE_LIST_CAPACITY + 16];
RawFileAsset *g_gametypeList = nullptr;
int g_gametypeListStockCompressed = 0, g_gametypeListStockLength = 0;
const char *g_gametypeListStockBuffer = nullptr;
bool g_gametypeListLogged = false;
// Every way OverridesApplyGametypeList leaves is logged once (a silent exit would be invisible on the console), and its state is
// kept for the map-load report.
unsigned g_gametypeListSeen = 0;
const char *g_gametypeListState = "not run";

RawOverride g_rawfiles[MAX_RAWFILES];
TableOverride g_tables[MAX_STRING_TABLES];
ImageOverride g_images[MAX_IMAGES];
unsigned g_rawfileCount = 0, g_tableCount = 0, g_imageCount = 0, g_fileCount = 0, g_logLines = 0, g_scriptCount = 0;
char g_modFastfile[PATH_CAPACITY] = {};
char g_modName[NAME_CAPACITY] = {};
char g_dumpList[PATH_CAPACITY] = {};
unsigned char *g_staging = nullptr; // the largest replacement image, read at apply time
// The staging block is used by the frame thread (periodic pass) and the database thread (the image as it
// registers); whoever takes this flag uses it, the other skips and tries again later.
volatile LONG g_stagingBusy = 0;
unsigned g_stagingSize = 0;
size_t g_loadedBytes = 0;

void Log(const char *format, ...)
{
    if (g_logLines >= 96)
        return;
    ++g_logLines;
    char text[256];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][Overrides] %s\n", text);
}

void Copy(char *out, size_t capacity, const char *text)
{
    strncpy_s(out, capacity, text ? text : "", _TRUNCATE);
}

bool SameNameNoCase(const char *a, const char *b)
{
    if (!a || !b)
        return false;
    for (;; ++a, ++b)
    {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = static_cast<char>(y - 'A' + 'a');
        if (x == '\\')
            x = '/';
        if (y == '\\')
            y = '/';
        if (x != y)
            return false;
        if (!x)
            return true;
    }
}

// Reads a whole small file (constructor only: heap).
unsigned char *ReadWholeFile(const char *path, size_t &size, size_t extra)
{
    size = 0;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;
    const DWORD length = GetFileSize(file, nullptr);
    unsigned char *data = nullptr;
    if (length != INVALID_FILE_SIZE && length <= MAX_FILE_BYTES && g_loadedBytes + length + extra <= MAX_LOADED_BYTES)
    {
        data = static_cast<unsigned char *>(malloc(length + extra + 1));
        DWORD read = 0;
        if (data && (!ReadFile(file, data, length, &read, nullptr) || read != length))
        {
            free(data);
            data = nullptr;
        }
        if (data)
        {
            data[length] = 0;
            size = length;
            g_loadedBytes += length + extra;
        }
    }
    CloseHandle(file);
    return data;
}

void AddRawfile(const char *asset, const char *path)
{
    if (g_rawfileCount >= MAX_RAWFILES)
        return;
    size_t size = 0;
    unsigned char *data = ReadWholeFile(path, size, 0);
    if (!data)
        return;
    unsigned char *stream = static_cast<unsigned char *>(malloc(format::StoredZlibSize(size)));
    if (!stream)
    {
        free(data);
        return;
    }
    RawOverride &o = g_rawfiles[g_rawfileCount++];
    Copy(o.name, sizeof(o.name), asset);
    o.streamLength = static_cast<int>(format::WriteStoredZlib(data, size, stream));
    o.length = static_cast<int>(size);
    o.stream = stream;
    free(data);
}

void AddStringTable(const char *asset, const char *path)
{
    if (g_tableCount >= MAX_STRING_TABLES)
        return;
    size_t size = 0;
    char *text = reinterpret_cast<char *>(ReadWholeFile(path, size, 0));
    unsigned rows = 0, columns = 0;
    const bool parsed = text && format::ParseCsv(text, size, nullptr, 0, rows, columns);
    if (!parsed || !rows || static_cast<unsigned long long>(rows) * columns > MAX_CELLS)
    {
        // C-m6: say why (ParseCsv refuses more than 256 columns).
        Log("stringtable %s refused: %s", asset,
            !text     ? "unreadable"
            : !parsed ? "more than 256 columns"
            : !rows   ? "no rows"
                      : "more than 16384 cells");
        free(text);
        return;
    }
    format::Cell *cells = static_cast<format::Cell *>(malloc(sizeof(format::Cell) * rows * columns));
    if (!cells || !format::ParseCsv(text, size, cells, rows * columns, rows, columns))
    {
        free(cells);
        free(text);
        return;
    }
    TableOverride &o = g_tables[g_tableCount++];
    Copy(o.name, sizeof(o.name), asset);
    o.cells = cells; // the cell texts point into text, which stays allocated
    o.rows = static_cast<int>(rows);
    o.columns = static_cast<int>(columns);
}

void AddImage(const char *asset, const char *path, const char *map)
{
    if (g_imageCount >= MAX_IMAGES)
        return;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    unsigned char header[128];
    DWORD read = 0;
    const DWORD size = GetFileSize(file, nullptr);
    const bool ok = ReadFile(file, header, sizeof(header), &read, nullptr) && read == sizeof(header);
    CloseHandle(file);
    ImageOverride &o = g_images[g_imageCount];
    if (!ok || size == INVALID_FILE_SIZE || size > MAX_FILE_BYTES || !format::ParseDds(header, sizeof(header), o.info))
    {
        Log("image %s refused: not a supported .dds (legacy header, DXT1/DXT3/DXT5/ATI2 or A8R8G8B8)", asset);
        return;
    }
    Copy(o.name, sizeof(o.name), asset);
    Copy(o.path, sizeof(o.path), path);
    o.size = size;
    o.applied = nullptr;
    Copy(o.map, sizeof(o.map), map);
    o.registered = nullptr;
    o.base = false;
    if (size > g_stagingSize)
        g_stagingSize = size;
    ++g_imageCount;
}

// A .gscbin replacement, read whole (constructor only: heap). Bytecode is kept 4-byte aligned.
bool AddScript(const char *asset, const char *path)
{
    if (g_scriptServed >= MAX_SCRIPTS)
        return false;
    size_t size = 0;
    unsigned char *data = ReadWholeFile(path, size, 4);
    format::GscBinInfo info;
    if (!data || !format::ParseGscBin(data, size, info))
    {
        free(data);
        Log("script %s refused: not a gsc-tool .gscbin", asset);
        return false;
    }
    ScriptOverride &o = g_scripts[g_scriptServed];
    Copy(o.name, sizeof(o.name), asset);
    // Move the bytecode up to a 4-byte boundary inside the block (4 spare bytes were read in).
    unsigned char *bytecode = data + 16 + info.compressedLen;
    const size_t pad = (4u - (reinterpret_cast<size_t>(bytecode) & 3u)) & 3u;
    if (pad)
        std::memmove(bytecode + pad, bytecode, info.bytecodeLen);
    o.data = data;
    o.asset.name = o.name;
    o.asset.compressedLen = static_cast<int>(info.compressedLen);
    o.asset.len = static_cast<int>(info.len);
    o.asset.bytecodeLen = static_cast<int>(info.bytecodeLen);
    o.asset.buffer = reinterpret_cast<const char *>(data + 16);
    o.asset.bytecode = bytecode + pad;
    o.seen = -1;
    o.backup = static_cast<unsigned char *>(malloc(info.bytecodeLen));
    o.zone = nullptr;
    if (!o.backup)
    {
        free(data);
        o.data = nullptr;
        Log("script %s refused: no memory for the bytecode backup", asset);
        return false;
    }
    ++g_scriptServed;
    Log("script %s read: %u bytes of bytecode", asset, info.bytecodeLen);
    return true;
}

void ReadModFolder(const std::string &root, const std::string &relative)
{
    const std::string directory = relative.empty() ? root : filesystem::JoinPath(root.c_str(), relative.c_str());
    WIN32_FIND_DATAA data;
    HANDLE search = FindFirstFileA(filesystem::JoinPath(directory.c_str(), "*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        const std::string name = data.cFileName;
        if (name == "." || name == "..")
            continue;
        const std::string child = relative.empty() ? name : relative + "/" + name;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (std::count(child.begin(), child.end(), '/') < 8)
                ReadModFolder(root, child);
            continue;
        }
        std::string path = child;
        std::replace(path.begin(), path.end(), '/', '\\');
        path = filesystem::JoinPath(root.c_str(), path.c_str());
        char asset[NAME_CAPACITY];
        switch (format::ClassifyModFile(child.c_str(), asset, sizeof(asset)))
        {
        case format::FILE_MOD_ZONE:
            Copy(g_modFastfile, sizeof(g_modFastfile), path.c_str());
            ++g_fileCount;
            break;
        case format::FILE_IMAGE:
            AddImage(asset, path.c_str(), nullptr);
            ++g_fileCount;
            break;
        case format::FILE_SCRIPT:
            ++g_scriptCount;
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
            if (AddScript(asset, path.c_str()))
                ++g_fileCount;
#else
            ++g_fileCount; // served by the script loader (main.cpp)
#endif
            break;
        case format::FILE_STRING_TABLE:
            AddStringTable(asset, path.c_str());
            ++g_fileCount;
            break;
        case format::FILE_RAWFILE:
            AddRawfile(asset, path.c_str());
            ++g_fileCount;
            break;
        default:
            if (format::IsShellFile(child.c_str()))
                Log("file %s ignored", child.c_str());
            break;
        }
    } while (FindNextFileA(search, &data));
    FindClose(search);
}

// usermaps\<map>\images\<name>.dds of every map folder (constructor only: heap). Same file rules as the
// mod's images; each one applies only to the image a zone of its own map registers.
unsigned ReadMapImages()
{
    unsigned count = 0;
    WIN32_FIND_DATAA folder;
    HANDLE folders = FindFirstFileA(filesystem::JoinPath(usermaps::GetDirectory(), "*").c_str(), &folder);
    if (folders == INVALID_HANDLE_VALUE)
        return 0;
    do
    {
        if (!(folder.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !usermaps::IsMultiplayerName(folder.cFileName) ||
            std::strlen(folder.cFileName) >= MAP_CAPACITY)
            continue;
        const std::string images =
            filesystem::JoinPath(filesystem::JoinPath(usermaps::GetDirectory(), folder.cFileName).c_str(), "images");
        WIN32_FIND_DATAA file;
        HANDLE files = FindFirstFileA(filesystem::JoinPath(images.c_str(), "*.dds").c_str(), &file);
        if (files == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            char asset[NAME_CAPACITY];
            const std::string relative = std::string("images/") + file.cFileName;
            if (format::ClassifyModFile(relative.c_str(), asset, sizeof(asset)) != format::FILE_IMAGE)
                continue;
            const unsigned before = g_imageCount;
            AddImage(asset, filesystem::JoinPath(images.c_str(), file.cFileName).c_str(), folder.cFileName);
            if (g_imageCount != before)
            {
                ++count;
                Log("map %s image %s read", folder.cFileName, asset);
            }
        } while (FindNextFileA(files, &file));
        FindClose(files);
    } while (FindNextFileA(folders, &folder));
    FindClose(folders);
    return count;
}

// codxe:\images\<name>.dds (games\iw5\images), read whether or not a mod is active (constructor only: heap).
// Same file rules as the mod's images. An image the active mod also carries is left to the mod's file.
const char BASE_IMAGES[] = "codxe:\\images";
unsigned ReadBaseImages()
{
    unsigned count = 0;
    WIN32_FIND_DATAA file;
    HANDLE files = FindFirstFileA(filesystem::JoinPath(BASE_IMAGES, "*.dds").c_str(), &file);
    if (files == INVALID_HANDLE_VALUE)
        return 0;
    do
    {
        if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        char asset[NAME_CAPACITY];
        const std::string relative = std::string("images/") + file.cFileName;
        if (format::ClassifyModFile(relative.c_str(), asset, sizeof(asset)) != format::FILE_IMAGE)
            continue;
        bool modCarries = false;
        for (unsigned i = 0; i < g_imageCount && !modCarries; ++i)
            modCarries = !g_images[i].map[0] && SameNameNoCase(g_images[i].name, asset);
        if (modCarries)
        {
            Log("image %s: the active mod's file is used, not the images folder's", asset);
            continue;
        }
        const unsigned before = g_imageCount;
        AddImage(asset, filesystem::JoinPath(BASE_IMAGES, file.cFileName).c_str(), "");
        if (g_imageCount != before)
        {
            g_images[before].base = true;
            ++count;
        }
    } while (FindNextFileA(files, &file));
    FindClose(files);
    return count;
}

#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
// CodXe's Global Thermonuclear War script, codxe:\scripts\maps\mp\gametypes\gtnw.gscbin
// (games\iw5\scripts), read whether or not a mod is active and served like a mod's .gscbin (copied over the
// zone script's bytecode at its registration, never longer than it). The TU24 gtnw.gsc fires the nuke when a team's
// capture reaches 100, but TU24's _nuke.gsc no longer ends the match, so the match ran on; the CodXe script ends it
// for the capturing team once the nuke detonates (level notify "nuke_death"), the way endgame (_gamelogic) still
// allows for gtnw (level.gtnw, nuke flag). Only that script name is taken from this folder; the active mod's own
// gtnw.gscbin is used instead when it has one. Constructor only: heap.
const char BASE_GTNW_SCRIPT[] = "codxe:\\scripts\\maps\\mp\\gametypes\\gtnw.gscbin";
void ReadBaseGtnwScript()
{
    static const char name[] = "maps/mp/gametypes/gtnw";
    for (unsigned i = 0; i < g_scriptServed; ++i)
        if (SameNameNoCase(g_scripts[i].name, name))
        {
            Log("gtnw script: the active mod's file is used, not %s", BASE_GTNW_SCRIPT);
            return;
        }
    if (GetFileAttributesA(BASE_GTNW_SCRIPT) == 0xFFFFFFFFu) // no such file
    {
        Log("gtnw script: %s not found (the stock gtnw does not end the match on the nuke)", BASE_GTNW_SCRIPT);
        return;
    }
    if (AddScript(name, BASE_GTNW_SCRIPT))
        Log("gtnw script: %s served at registration (the nuke ends the match)", BASE_GTNW_SCRIPT);
}
#endif

bool GpuFormat(format::DdsFormat dds, GPUTEXTUREFORMAT &gpu)
{
    switch (dds)
    {
    case format::DDS_DXT1:
        gpu = GPUTEXTUREFORMAT_DXT1;
        return true;
    case format::DDS_DXT3:
        gpu = GPUTEXTUREFORMAT_DXT2_3;
        return true;
    case format::DDS_DXT5:
        gpu = GPUTEXTUREFORMAT_DXT4_5;
        return true;
    case format::DDS_DXN:
        gpu = GPUTEXTUREFORMAT_DXN;
        return true;
    case format::DDS_A8R8G8B8:
        gpu = GPUTEXTUREFORMAT_8_8_8_8;
        return true;
    default:
        return false;
    }
}

format::DdsFormat DdsFormatOf(GPUTEXTUREFORMAT gpu)
{
    switch (gpu)
    {
    case GPUTEXTUREFORMAT_DXT1:
        return format::DDS_DXT1;
    case GPUTEXTUREFORMAT_DXT2_3:
        return format::DDS_DXT3;
    case GPUTEXTUREFORMAT_DXT4_5:
        return format::DDS_DXT5;
    case GPUTEXTUREFORMAT_DXN:
        return format::DDS_DXN;
    case GPUTEXTUREFORMAT_8_8_8_8:
        return format::DDS_A8R8G8B8;
    default:
        return format::DDS_UNKNOWN;
    }
}

// Levels that can be written: every level above the packed mip tail (the tail itself is left as loaded).
unsigned WritableLevels(const ImageAsset *image, unsigned wanted)
{
    const unsigned levels = image::xenos_texture::GetTextureLevelCount(&image->texture);
    const unsigned tail = image->texture.Format.PackedMips
                              ? image::xenos_texture::GetMipTailBaseLevel(image->width, image->height)
                              : levels;
    unsigned count = wanted < levels ? wanted : levels;
    if (count > tail)
        count = tail;
    return count ? count : 1;
}

const char *ReplaceImage(const ImageAsset *image, ImageOverride &o)
{
    if (image->texture.Format.Dimension != GPUDIMENSION_2D)
        return "not a 2D image";
    const GPUTEXTUREFORMAT gpu = static_cast<GPUTEXTUREFORMAT>(image->texture.Format.DataFormat);
    GPUTEXTUREFORMAT wanted;
    if (!GpuFormat(o.info.format, wanted) || wanted != gpu)
        return "format differs from the loaded image";
    if (o.info.width != image->width || o.info.height != image->height)
        return "size differs from the loaded image";
    if (!g_staging || o.size > g_stagingSize)
        return "no staging memory";
    HANDLE file =
        CreateFileA(o.path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return "file not readable";
    DWORD read = 0;
    const bool ok = ReadFile(file, g_staging, o.size, &read, nullptr) && read == o.size;
    CloseHandle(file);
    if (!ok)
        return "file not readable";
    const unsigned width = image->width, height = image->height, pitch = image->texture.Format.Pitch;
    const unsigned levels = WritableLevels(image, o.info.mipCount);
    unsigned char *base = image::xenos_texture::GetTextureBase(&image->texture, image->pixels);
    unsigned char *mips = image::xenos_texture::GetTextureMipBase(&image->texture, base, width, height, gpu, 1u);
    if (!base || (levels > 1 && !mips))
        return "no texture memory";
    unsigned offset = 128, textureBytes = image::xenos_texture::CalculateBaseSize(&image->texture, width, height, 1u);
    for (unsigned level = 1; level < levels; ++level)
        textureBytes += image::xenos_texture::CalculateTiledLevelSize(width, height, level, gpu, 0u);
    if (image->cardMemory > 0 && textureBytes > static_cast<unsigned>(image->cardMemory))
        return "larger than the loaded texture memory";
    for (unsigned level = 0; level < levels; ++level)
    {
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(width, level, gpu);
        const unsigned linear = image::xenos_texture::CalculateLinearLevelSize(width, height, level, gpu);
        const unsigned tiled = image::xenos_texture::CalculateTiledLevelSize(width, height, level, gpu, pitch);
        if (!rowPitch || !linear || !tiled || offset + linear > o.size)
            return "mip data missing";
        image::xenos_texture::ApplyGpuEndian(g_staging + offset, linear,
                                             static_cast<GPUENDIAN>(image->texture.Format.Endian));
        unsigned char *destination =
            level ? mips + image::xenos_texture::CalculateMipLevelOffset(width, height, level, gpu, 1u) : base;
        if (!image::xenos_texture::TileTextureLevel(width, height, level, gpu, pitch, destination, tiled,
                                                    g_staging + offset, linear, rowPitch))
            return "tiling failed";
        offset += linear;
    }
    o.applied = image;
    o.appliedPixels = image->pixels;
    o.appliedWord = *reinterpret_cast<const unsigned *>(base);
    Log("image %s replaced: %ux%u format %u levels %u", o.name, width, height, static_cast<unsigned>(gpu), levels);
    return nullptr;
}

// The periodic pass prepares an image on a worker thread: the file read, byte swap and tiling (70-100 ms for a
// 1280x720 image on hardware) go into a private buffer, never into the texture. The frame thread then checks the
// image is still the one loaded (same asset, pixels and first texture word) and copies the tiled bytes in. One job at
// a time; it holds the staging block (g_stagingBusy) while it runs, so the registration path waits for it.
struct ImageJob
{
    volatile LONG state; // 0 idle, 1 working, 2 done (error set when refused)
    ImageOverride *o;
    const ImageAsset *image;
    const unsigned char *pixels;
    unsigned word;
    unsigned width, height, pitch, levels, endian, size;
    GPUTEXTUREFORMAT gpu;
    unsigned char *base, *mips;
    unsigned baseBytes, mipBytes;
    unsigned char *tiled; // baseBytes, then mipBytes
    const char *error;
    DWORD started, workMs;
};
ImageJob g_job = {};

DWORD WINAPI ImageJobThread(LPVOID)
{
    ImageJob &j = g_job;
    const DWORD begin = GetTickCount();
    j.error = nullptr;
    HANDLE file =
        CreateFileA(j.o->path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD read = 0;
    if (file == INVALID_HANDLE_VALUE)
        j.error = "file not readable";
    else
    {
        if (!ReadFile(file, g_staging, j.size, &read, nullptr) || read != j.size)
            j.error = "file not readable";
        CloseHandle(file);
    }
    unsigned offset = 128;
    for (unsigned level = 0; !j.error && level < j.levels; ++level)
    {
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(j.width, level, j.gpu);
        const unsigned linear = image::xenos_texture::CalculateLinearLevelSize(j.width, j.height, level, j.gpu);
        const unsigned tiled = image::xenos_texture::CalculateTiledLevelSize(j.width, j.height, level, j.gpu, j.pitch);
        if (!rowPitch || !linear || !tiled || offset + linear > j.size)
        {
            j.error = "mip data missing";
            break;
        }
        image::xenos_texture::ApplyGpuEndian(g_staging + offset, linear, static_cast<GPUENDIAN>(j.endian));
        unsigned char *destination =
            level ? j.tiled + j.baseBytes +
                        image::xenos_texture::CalculateMipLevelOffset(j.width, j.height, level, j.gpu, 1u)
                  : j.tiled;
        if (!image::xenos_texture::TileTextureLevel(j.width, j.height, level, j.gpu, j.pitch, destination, tiled,
                                                    g_staging + offset, linear, rowPitch))
            j.error = "tiling failed";
        offset += linear;
    }
    j.workMs = GetTickCount() - begin;
    __sync();
    InterlockedExchange(&j.state, 2);
    return 0;
}

// Starts a job for this image: the checks of ReplaceImage, then the worker. False when the image is refused (error
// set) or the job could not start (error null: try again on a later pass).
bool StartImageJob(const ImageAsset *image, ImageOverride &o, const char *&error)
{
    error = nullptr;
    if (image->texture.Format.Dimension != GPUDIMENSION_2D)
        return error = "not a 2D image", false;
    const GPUTEXTUREFORMAT gpu = static_cast<GPUTEXTUREFORMAT>(image->texture.Format.DataFormat);
    GPUTEXTUREFORMAT wanted;
    if (!GpuFormat(o.info.format, wanted) || wanted != gpu)
        return error = "format differs from the loaded image", false;
    if (o.info.width != image->width || o.info.height != image->height)
        return error = "size differs from the loaded image", false;
    if (!g_staging || o.size > g_stagingSize)
        return error = "no staging memory", false;
    ImageJob &j = g_job;
    j.width = image->width;
    j.height = image->height;
    j.pitch = image->texture.Format.Pitch;
    j.gpu = gpu;
    j.endian = image->texture.Format.Endian;
    j.levels = WritableLevels(image, o.info.mipCount);
    j.base = image::xenos_texture::GetTextureBase(&image->texture, image->pixels);
    j.mips = image::xenos_texture::GetTextureMipBase(&image->texture, j.base, j.width, j.height, gpu, 1u);
    if (!j.base || (j.levels > 1 && !j.mips))
        return error = "no texture memory", false;
    j.baseBytes = image::xenos_texture::CalculateBaseSize(&image->texture, j.width, j.height, 1u);
    j.mipBytes = 0;
    unsigned textureBytes = j.baseBytes;
    for (unsigned level = 1; level < j.levels; ++level)
    {
        const unsigned tiled = image::xenos_texture::CalculateTiledLevelSize(j.width, j.height, level, gpu, 0u);
        const unsigned end = image::xenos_texture::CalculateMipLevelOffset(j.width, j.height, level, gpu, 1u) +
                             image::xenos_texture::CalculateTiledLevelSize(j.width, j.height, level, gpu, j.pitch);
        textureBytes += tiled;
        if (end > j.mipBytes)
            j.mipBytes = end;
    }
    if (image->cardMemory > 0 && textureBytes > static_cast<unsigned>(image->cardMemory))
        return error = "larger than the loaded texture memory", false;
    if (InterlockedCompareExchange(&g_stagingBusy, 1, 0) != 0)
        return false; // the database thread is writing an image as it registers
    j.tiled = static_cast<unsigned char *>(
        XPhysicalAlloc(j.baseBytes + j.mipBytes, MAXULONG_PTR, 0, PAGE_READWRITE));
    if (!j.tiled)
    {
        InterlockedExchange(&g_stagingBusy, 0);
        return false;
    }
    j.o = &o;
    j.image = image;
    j.pixels = image->pixels;
    j.word = *reinterpret_cast<const unsigned *>(j.base);
    j.size = o.size;
    j.started = GetTickCount();
    InterlockedExchange(&j.state, 1);
    HANDLE thread = CreateThread(nullptr, 0, ImageJobThread, nullptr, 0, nullptr);
    if (!thread)
    {
        XPhysicalFree(j.tiled);
        j.tiled = nullptr;
        InterlockedExchange(&j.state, 0);
        InterlockedExchange(&g_stagingBusy, 0);
        return false;
    }
    CloseHandle(thread);
    return false; // started; the result comes on a later pass
}

// A finished job: copies the tiled bytes in if the image is still the one the job read, then frees the job.
// current is what the database answers for the name in this pass (null: not loaded now); the job's image is only
// touched when it is that asset, so an image unloaded while the worker ran is never read or written.
void FinishImageJob(const ImageAsset *current)
{
    ImageJob &j = g_job;
    if (j.state != 2)
        return;
    __sync();
    ImageOverride &o = *j.o;
    const ImageAsset *image = j.image;
    const bool same = current == image && image->pixels == j.pixels && image->pixels &&
                      image::xenos_texture::GetTextureBase(&image->texture, image->pixels) == j.base &&
                      *reinterpret_cast<const unsigned *>(j.base) == j.word;
    if (!j.error && same)
    {
        std::memcpy(j.base, j.tiled, j.baseBytes);
        if (j.levels > 1 && j.mipBytes)
            std::memcpy(j.mips, j.tiled + j.baseBytes, j.mipBytes);
        o.applied = image;
        o.appliedPixels = image->pixels;
        o.appliedWord = *reinterpret_cast<const unsigned *>(j.base);
        Log("image %s replaced: %ux%u format %u levels %u (prepared in %u ms on a worker)", o.name, j.width, j.height,
            static_cast<unsigned>(j.gpu), j.levels, static_cast<unsigned>(j.workMs));
    }
    else if (j.error && current == image)
    {
        o.applied = image; // refused once per loaded image
        o.appliedPixels = image->pixels;
        o.appliedWord = j.word;
        Log("image %s refused: %s", o.name, j.error);
    }
    // else: the image changed while it was prepared; a later pass prepares it again
    XPhysicalFree(j.tiled);
    j.tiled = nullptr;
    InterlockedExchange(&j.state, 0);
    InterlockedExchange(&g_stagingBusy, 0);
}

bool WriteAll(HANDLE file, const void *data, DWORD size)
{
    DWORD written = 0;
    return WriteFile(file, data, size, &written, nullptr) && written == size;
}

const char *DumpImage(const ImageAsset *image, const char *name)
{
    if (image->texture.Format.Dimension != GPUDIMENSION_2D)
        return "not a 2D image";
    const GPUTEXTUREFORMAT gpu = static_cast<GPUTEXTUREFORMAT>(image->texture.Format.DataFormat);
    const format::DdsFormat dds = DdsFormatOf(gpu);
    if (dds == format::DDS_UNKNOWN)
        return "unsupported texture format";
    const unsigned width = image->width, height = image->height, pitch = image->texture.Format.Pitch;
    const unsigned levels = WritableLevels(image, 16u);
    unsigned char *base = image::xenos_texture::GetTextureBase(&image->texture, image->pixels);
    unsigned char *mips = image::xenos_texture::GetTextureMipBase(&image->texture, base, width, height, gpu, 1u);
    if (!base || (levels > 1 && !mips))
        return "no texture memory";
    const unsigned linear0 = image::xenos_texture::CalculateLinearLevelSize(width, height, 0, gpu);
    const unsigned tiled0 = image::xenos_texture::CalculateTiledLevelSize(width, height, 0, gpu, pitch);
    if (!linear0 || !tiled0)
        return "unsupported texture format";
    // Temporary memory, returned before the command ends.
    unsigned char *tiled = static_cast<unsigned char *>(XPhysicalAlloc(tiled0, MAXULONG_PTR, 0, PAGE_READWRITE));
    unsigned char *linear = static_cast<unsigned char *>(XPhysicalAlloc(linear0, MAXULONG_PTR, 0, PAGE_READWRITE));
    const char *error = nullptr;
    char path[PATH_CAPACITY];
    sprintf_s(path, sizeof(path), "%s\\images\\%s.dds", DUMP_DIR, name);
    CreateDirectoryA(DUMP_DIR, nullptr);
    char directory[PATH_CAPACITY];
    sprintf_s(directory, sizeof(directory), "%s\\images", DUMP_DIR);
    CreateDirectoryA(directory, nullptr);
    HANDLE file = tiled && linear
                      ? CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
                      : INVALID_HANDLE_VALUE;
    unsigned char header[128];
    if (!tiled || !linear)
        error = "no temporary memory";
    else if (file == INVALID_HANDLE_VALUE)
        error = "dump file not writable";
    else if (!format::BuildDds(header, dds, width, height, levels, linear0) || !WriteAll(file, header, sizeof(header)))
        error = "write failed";
    for (unsigned level = 0; !error && level < levels; ++level)
    {
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(width, level, gpu);
        const unsigned linearSize = image::xenos_texture::CalculateLinearLevelSize(width, height, level, gpu);
        const unsigned tiledSize = image::xenos_texture::CalculateTiledLevelSize(width, height, level, gpu, pitch);
        const unsigned char *source =
            level ? mips + image::xenos_texture::CalculateMipLevelOffset(width, height, level, gpu, 1u) : base;
        if (!rowPitch || !linearSize || !tiledSize || tiledSize > tiled0 || linearSize > linear0)
        {
            error = "level layout";
            break;
        }
        memcpy(tiled, source, tiledSize);
        image::xenos_texture::ApplyGpuEndian(tiled, tiledSize, static_cast<GPUENDIAN>(image->texture.Format.Endian));
        if (!image::xenos_texture::UntileTextureLevel(width, height, level, gpu, pitch, linear, linearSize, rowPitch,
                                                      tiled, tiledSize) ||
            !WriteAll(file, linear, linearSize))
            error = "untile or write failed";
    }
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    if (tiled)
        XPhysicalFree(tiled);
    if (linear)
        XPhysicalFree(linear);
    if (!error)
        Log("imagedump %s: %s (%ux%u format %u levels %u)", name, path, width, height, static_cast<unsigned>(gpu),
            levels);
    return error;
}
// The plugin stays loaded across title launches and this module is built again for each one. The previous
// launch's override data was left allocated for its title's assets (see the destructor); that title has exited, so
// its blocks are freed here and every count, path and name starts empty: a mod.ff path or mod name of an earlier
// launch is never served again.
void ResetForLaunch()
{
    for (unsigned i = 0; i < MAX_RAWFILES; ++i)
        free(g_rawfiles[i].stream);
    for (unsigned i = 0; i < MAX_STRING_TABLES; ++i)
        free(g_tables[i].cells);
    for (unsigned i = 0; i < MAX_SCRIPTS; ++i)
    {
        free(g_scripts[i].data);
        free(g_scripts[i].backup);
    }
    std::memset(g_scripts, 0, sizeof(g_scripts));
    g_scriptServed = 0;
    if (g_staging)
        XPhysicalFree(g_staging);
    std::memset(g_rawfiles, 0, sizeof(g_rawfiles));
    std::memset(g_tables, 0, sizeof(g_tables));
    std::memset(g_images, 0, sizeof(g_images));
    g_rawfileCount = g_tableCount = g_imageCount = g_fileCount = g_logLines = g_scriptCount = 0;
    g_modFastfile[0] = g_modName[0] = g_dumpList[0] = '\0';
    g_staging = nullptr;
    g_stagingSize = 0;
    g_loadedBytes = 0;
}
} // namespace

Overrides::Overrides()
{
    ResetForLaunch();
    const std::string probe = Config::ResolveModPath("mod.ff");
    if (!probe.empty())
    {
        const std::string root = probe.substr(0, probe.size() - 7); // <mods>\<active mod>
        const size_t slash = root.find_last_of("\\/");
        Copy(g_modName, sizeof(g_modName), root.substr(slash == std::string::npos ? 0 : slash + 1).c_str());
        ReadModFolder(root, std::string());
        Copy(g_dumpList, sizeof(g_dumpList), filesystem::JoinPath(root.c_str(), "imagedump.txt").c_str());
        Log("mod folder %s: files=%u rawfiles=%u stringtables=%u images=%u modff=%u", root.c_str(), g_fileCount,
            g_rawfileCount, g_tableCount, g_imageCount, g_modFastfile[0] ? 1u : 0u);
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
        if (g_scriptCount)
            Log("mod scripts: %u of %u .gscbin file(s) served at asset registration", g_scriptServed, g_scriptCount);
#endif
    }
    const unsigned baseImages = ReadBaseImages();
    if (baseImages)
        Log("images folder: %u image(s)", baseImages);
    const unsigned mapImages = ReadMapImages();
    if (mapImages)
        Log("usermaps: per-map images=%u", mapImages);
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
    ReadBaseGtnwScript();
#endif
    if (g_stagingSize)
        g_staging = static_cast<unsigned char *>(XPhysicalAlloc(g_stagingSize, MAXULONG_PTR, 0, PAGE_READWRITE));
}

Overrides::~Overrides()
{
    // A repointed rawfile or string table that still points at this module's data gets its own fields back, so a
    // title that keeps running after the plugin is taken down never reads plugin memory. The data itself is left
    // allocated (a title that exits needs nothing back) and freed when the module is built for the next launch.
    unsigned restored = 0;
    for (unsigned i = 0; i < g_rawfileCount; ++i)
    {
        RawOverride &o = g_rawfiles[i];
        if (o.asset && MmIsAddressValid(o.asset) && o.asset->buffer == reinterpret_cast<const char *>(o.stream))
        {
            o.asset->buffer = o.stockBuffer;
            o.asset->len = o.stockLength;
            o.asset->compressedLen = o.stockCompressed;
            ++restored;
        }
    }
    for (unsigned i = 0; i < g_tableCount; ++i)
    {
        TableOverride &o = g_tables[i];
        if (o.asset && MmIsAddressValid(o.asset) && o.asset->values == o.cells)
        {
            o.asset->values = static_cast<format::Cell *>(o.stockValues);
            o.asset->rowCount = o.stockRows;
            o.asset->columnCount = o.stockColumns;
            ++restored;
        }
    }
    if (g_modeTable && MmIsAddressValid(g_modeTable) && g_modeTable->values == g_modeCells)
    {
        g_modeTable->rowCount = g_modeStockRows;
        g_modeTable->values = g_modeStock;
        ++restored;
    }
    if (g_gametypeEnum && MmIsAddressValid(g_gametypeEnum) && g_gametypeEnum->entries == g_gametypeEntries)
    {
        // the count first: the copy holds every stock entry, so the stock count is valid on either array
        g_gametypeEnum->entryCount = g_gametypeStockCount;
        __sync();
        g_gametypeEnum->entries = g_gametypeStock;
        ++restored;
    }
    if (g_gametypeList && MmIsAddressValid(g_gametypeList) &&
        g_gametypeList->buffer == reinterpret_cast<const char *>(g_gametypeListStream))
    {
        // the length first (the new stream read with it gives the stock text), then the stream, then its length
        g_gametypeList->len = g_gametypeListStockLength;
        __sync();
        g_gametypeList->buffer = g_gametypeListStockBuffer;
        __sync();
        g_gametypeList->compressedLen = g_gametypeListStockCompressed;
        ++restored;
    }
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        ScriptAsset *z = o.zone;
        if (z && MmIsAddressValid(z) && z->buffer == o.asset.buffer && z->bytecode && MmIsAddressValid(z->bytecode))
        {
            std::memcpy(z->bytecode, o.backup, static_cast<size_t>(o.asset.bytecodeLen));
            *z = o.stock;
            ++restored;
        }
    }
    if (restored)
        DiagPrint("[codxe][IW5][Overrides] teardown: %u repointed assets put back\n", restored);
}

namespace
{
bool MapImageCovers(const ImageAsset *asset)
{
    for (unsigned i = 0; i < g_imageCount; ++i)
        if (g_images[i].map[0] && g_images[i].registered == asset)
            return true;
    return false;
}
} // namespace

// hook-path begin (usermaps.cpp's asset registration hook calls this; check-usermaps-hook-alloc.py)
void OverridesNoteMapImage(const char *map, const char *name, const void *image, bool loaded)
{
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        if (o.map[0] && SameNameNoCase(o.map, map) && SameNameNoCase(o.name, name))
        {
            // An image of the same name loaded earlier from another zone stays the loaded one; the file is not
            // written into either.
            o.registered = loaded ? image : nullptr;
            o.applied = nullptr; // a newly loaded image takes the file again
            if (loaded)
                Log("map %s image %s registered", o.map, o.name);
            else
                Log("map %s image %s not applied: an image of that name from another zone is loaded", o.map, o.name);
        }
    }
}
// An image as it registers (database thread, inside the asset registration; the registration returned the
// entry that holds it). Writing it there would be too early: at that point the texture header is not set up yet (all
// three images "not a 2D image"); the zone loader fills it afterwards. The image is therefore noted as pending, and
// the frame thread writes a CoD Xe images-folder or mod image of that name into it on the first frame its texture is
// a 2D texture (OverridesApplyPendingImages), before the periodic pass, which waits for an idle database. A per-map
// image of that name keeps it. No heap, no file access.
void OverridesApplyRegisteredImage(const char *name, const void *registered)
{
    if (!name || !registered)
        return;
    for (unsigned i = 0; i < g_imageCount; ++i)
        if (g_images[i].map[0] && g_images[i].registered == registered)
            return;
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        if (o.map[0] || !SameNameNoCase(o.name, name))
            continue;
        o.pendingTick = GetTickCount();
        o.pendingFrames = 0;
        o.pending = registered;
        return;
    }
}
// The TU24 script loader (0x822C0358) registers each function label at its address in the ScriptFile's bytecode,
// and labels are kept as offsets from the script code region (base 0x8388CEB8, 0x200000 bytes, set at 0x822B2138;
// conversion 0x822BF3B8) where the zone loader places script bytecode. Handing the game the mod's own
// ScriptFile, whose bytecode lies in plugin memory outside that region: every served script loaded but its labels did
// not resolve ("Could not find label in script 'maps/mp/gametypes/war'" for any served war, unchanged or not). The
// mod's bytecode is now copied over the zone script's own bytecode, inside the region, and the zone's ScriptFile takes
// the mod's buffer and lengths; a mod bytecode longer than the zone's would overwrite the next script, so it is
// refused. The bytes overwritten are kept for teardown. No heap.
bool OverridesServeScript(const char *name, void *zoneScript)
{
    ScriptAsset *z = static_cast<ScriptAsset *>(zoneScript);
    if (!name || !z)
        return false;
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        if (!SameNameNoCase(o.name, name))
            continue;
        if (z->buffer == o.asset.buffer)
            return true; // this zone script already carries the mod's script
        const int length = o.asset.bytecodeLen;
        if (!z->bytecode || length <= 0 || length > z->bytecodeLen || !o.backup)
        {
            Log("script %s refused: the mod's bytecode is %d bytes, the zone's is %d (it may not be longer)", name,
                length, z->bytecodeLen);
            return false;
        }
        o.zone = z;
        o.stock = *z;
        std::memcpy(o.backup, z->bytecode, static_cast<size_t>(length));
        std::memcpy(z->bytecode, o.asset.bytecode, static_cast<size_t>(length));
        z->buffer = o.asset.buffer;
        z->compressedLen = o.asset.compressedLen;
        z->len = o.asset.len;
        z->bytecodeLen = length;
        __sync();
        return true;
    }
    return false;
}
// hook-path end

namespace
{
void ApplyImages(OverrideFindAsset find, void *user, bool baseOnly);
}

// Diagnostic (for "script 322 served" but its test message never seen): whether the loaded script entry
// of each served name carries the mod's bytecode. Logged on each change: 0 not loaded, 1 the mod's, 2 another copy.
void OverridesScriptCheck(OverrideFindAsset find, void *user)
{
    static unsigned lines = 0;
    for (unsigned i = 0; find && i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        const ScriptAsset *asset = static_cast<const ScriptAsset *>(find(user, TYPE_SCRIPTFILE, o.name));
        // The entry carries the mod's script when it has the mod's buffer. Its bytecode bytes are not compared:
        // the script loader writes string ids and link values into the bytecode when it loads the script (logging
        // "another copy" at match time although the mod's script ran).
        const int state = !asset ? 0 : (asset->buffer == o.asset.buffer ? 1 : 2);
        if (state == o.seen)
            continue;
        o.seen = state;
        if (lines < 16u)
        {
            ++lines;
            DiagPrint("[codxe][IW5][Overrides] script %s loaded entry: %s\n", o.name,
                     state == 1   ? "the mod's script"
                     : state == 2 ? "the zone's own script (the mod's was not applied)"
                                  : "not found (database busy or not loaded)");
        }
    }
}

// Global Thermonuclear War (gtnw) has its script in common_mp but no row in the mode table
// mp/gametypesTable.csv, from which the lobby takes a mode's name and description. When the loaded table has no gtnw
// row, the table is pointed at a copy with one more row, named with the game's own strings:
// PLAYERCARDS_TITLE_GLOBALTHERMO ("Global Thermonuclear War", code_post_gfx_mp) and OBJECTIVES_GTNW ("Be the first
// team to capture the Nuclear Strike crate to win.", code_post_gfx_mp); the other columns as the table's oneflag row.
// Teardown puts the table's own cells back. Frame thread, database idle; no heap.
void OverridesApplyModeRows(OverrideFindAsset find, void *user)
{
    static const char name[] = "mp/gametypesTable.csv";
    StringTableAsset *t = find ? static_cast<StringTableAsset *>(find(user, TYPE_STRINGTABLE, name)) : nullptr;
    if (!t || !t->values || !SameNameNoCase(t->name, name) || t->values == g_modeCells)
        return;
    if (t->columnCount != 6 || t->rowCount <= 0 || t->rowCount + 1 > 64)
        return;
    for (int r = 0; r < t->rowCount; ++r)
        if (t->values[r * 6].text && SameNameNoCase(t->values[r * 6].text, "gtnw"))
            return; // the game's table has its own row
    std::memcpy(g_modeCells, t->values, sizeof(format::Cell) * static_cast<size_t>(t->rowCount * 6));
    for (int c = 0; c < 6; ++c)
    {
        format::Cell &cell = g_modeCells[t->rowCount * 6 + c];
        cell.text = ModeRowGtnw[c];
        cell.hash = format::CellHash(ModeRowGtnw[c]);
    }
    g_modeTable = t;
    g_modeStock = t->values;
    g_modeStockRows = t->rowCount;
    t->values = g_modeCells;
    __sync();
    t->rowCount = g_modeStockRows + 1;
    Log("mode table %s: gtnw row added (%d rows)", name, t->rowCount);
}

// Global Thermonuclear War in the match rules. setMatchRulesData(gametype, gtnw) (TU24 IDA 0x82303220) sets the
// gametype member of mp/recipes.def, an enum of the 16 stock modes with 32 reserved entries, by its string (0x82315E38;
// a string not in the enum is "String is not an entry of the required enum"). When the game's own defaults for gtnw
// are loaded (the rawfile mp/recipes/gtnw.recipe from CodXe's menu zone: loadMatchRulesDataDefaults, 0x822F83E0, and
// a party member receiving match rules, 0x82481478, both load mp/recipes/<gametype>.recipe and fail without it), the
// enum the game uses (the set's first def, 0x82317978) is pointed at a copy with gtnw at the next index (16):
// - the stored value is 16 bits and the entries stay within the reserved count, so the def's size and layout do not
//   change;
// - saved and received match rules are matched by version (0x82482D78, 0x82317E20) and every stock index keeps its
//   value, so recipes saved before read the same;
// - nothing changes without the recipe (a party member without it reads index 16 as dm, the game's fallback for an
//   unknown index, 0x82315ED0, instead of failing on a missing gtnw defaults file).
// Teardown restores the enum. Frame thread, database idle; no heap.
void OverridesApplyMatchRulesGametypes(OverrideFindAsset find, void *user)
{
    static const char defName[] = "mp/recipes.def", recipeName[] = "mp/recipes/gtnw.recipe", mode[] = "gtnw";
    if (!find)
        return;
    SdDefSet *set = static_cast<SdDefSet *>(find(user, TYPE_STRUCTURED_DATA_DEF, defName));
    if (!set || !set->name || !SameNameNoCase(set->name, defName) || !set->defCount || !set->defs)
        return;
    SdDef *def = &set->defs[0];
    if (def->rootType.category != 5 || def->rootType.index < 0 || def->rootType.index >= def->structCount ||
        !def->structs || !def->enums)
        return;
    const SdStruct &root = def->structs[def->rootType.index];
    SdEnum *e = nullptr;
    for (int i = 0; i < root.propertyCount && root.properties; ++i)
    {
        const SdProperty &p = root.properties[i];
        if (p.name && !std::strcmp(p.name, "gametype") && p.type.category == 4 && p.type.index >= 0 &&
            p.type.index < def->enumCount)
            e = &def->enums[p.type.index];
    }
    if (!e || !e->entries || e->entries == g_gametypeEntries)
        return;
    if (format::FindEnumString(e->entries, e->entryCount, mode) >= 0)
        return; // the game's enum has gtnw
    const RawFileAsset *recipe = static_cast<const RawFileAsset *>(find(user, TYPE_RAWFILE, recipeName));
    if (!recipe || !recipe->name || !SameNameNoCase(recipe->name, recipeName) ||
        recipe->len != static_cast<int>(def->size))
        return;
    const int n = format::AppendEnumEntry(e->entries, e->entryCount, e->reservedEntryCount, mode, g_gametypeEntries,
                                          MAX_GAMETYPE_ENTRIES);
    if (!n)
    {
        if (!g_gametypeRefusedLogged)
            Log("match rules gametype enum: gtnw not added (%d of %d entries, not in the game's form)", e->entryCount,
                e->reservedEntryCount);
        g_gametypeRefusedLogged = true;
        return;
    }
    g_gametypeEnum = e;
    g_gametypeStock = e->entries;
    g_gametypeStockCount = e->entryCount;
    // the entries first: the copy holds every stock entry, so the stock count is valid on either array
    e->entries = g_gametypeEntries;
    __sync();
    e->entryCount = n;
    Log("match rules gametype enum: gtnw added as index %d (%d of %d entries; def version %d, %u bytes)", n - 1, n,
        e->reservedEntryCount, def->version, def->size);
}

static void GametypeListNote(unsigned bit, const char *state)
{
    g_gametypeListState = state;
    if (g_gametypeListSeen & bit)
        return;
    g_gametypeListSeen |= bit;
    Log("gametype list: %s", state);
}

// gtnw in the server's list of valid gametypes (TU24 IDA addresses). With gtnw in the match rules,
// the party start sets g_gametype gtnw (0x82193620, from the match rules: 0x8218C760), but the server spawn
// (0x822C5548) runs 0x822C3A20: g_gametype is checked against the gametype list (0x82261080, 0x82260FF8) and replaced
// by "dm" when it is not there. That list is parsed (0x82260DD0) from rawfile maps/mp/gametypes/_gametypes.txt, which
// has the 20 stock modes and no gtnw, again at each spawn (0x82260FB8 marks it for parsing while a zone of class 2 is
// loaded); each name's maps/mp/gametypes/<name>.txt gives its display strings. When gtnw is in the match rules enum
// (its defaults are loaded) and CodXe's menu zone has maps/mp/gametypes/gtnw.txt, the list asset is pointed at the
// stock list with gtnw added as the last line:
// - only the TU24 list is changed: its stored stream must equal the known 89 bytes (any other list is left alone);
// - every stock name keeps its place, so nothing else in the list changes (21 of the 31 names the parsed lists hold);
// - the fields are written in an order that leaves every intermediate state a valid stream of the stock text or of
//   the new one.
// Teardown puts the asset's own fields back. Frame thread, database idle; no heap.
void OverridesApplyGametypeList(OverrideFindAsset find, void *user)
{
    static const char listName[] = "maps/mp/gametypes/_gametypes.txt", infoName[] = "maps/mp/gametypes/gtnw.txt",
                      mode[] = "gtnw";
    if (!find)
        return GametypeListNote(1u, "no asset lookup");
    if (!g_gametypeEnum || g_gametypeEnum->entries != g_gametypeEntries)
        return GametypeListNote(2u, "waiting for gtnw in the match rules enum");
    RawFileAsset *list = static_cast<RawFileAsset *>(find(user, TYPE_RAWFILE, listName));
    if (!list)
    {
        g_gametypeListState = "maps/mp/gametypes/_gametypes.txt not found";
        if (!(g_gametypeListSeen & 4u))
        {
            // controls: other rawfiles of the same zone (code_post_gfx_mp) and the mode table this changes
            g_gametypeListSeen |= 4u;
            const void *dm = find(user, TYPE_RAWFILE, "maps/mp/gametypes/dm.txt");
            const void *war = find(user, TYPE_RAWFILE, "maps/mp/gametypes/war.txt");
            const void *info = find(user, TYPE_RAWFILE, infoName);
            const void *table = find(user, TYPE_STRINGTABLE, "mp/gametypesTable.csv");
            Log("gametype list: %s by the asset lookup (dm.txt %s, war.txt %s, gtnw.txt %s, mp/gametypesTable.csv %s)",
                listName, dm ? "found" : "not found", war ? "found" : "not found", info ? "found" : "not found",
                table ? "found" : "not found");
        }
        return;
    }
    if (!list->name || !SameNameNoCase(list->name, listName))
    {
        g_gametypeListState = "the lookup returned another asset";
        if (!(g_gametypeListSeen & 8u))
        {
            g_gametypeListSeen |= 8u;
            Log("gametype list: the lookup for %s returned asset %08X named %s", listName,
                reinterpret_cast<unsigned>(list),
                list->name && MmIsAddressValid(const_cast<char *>(list->name)) ? list->name : "(unreadable)");
        }
        return;
    }
    if (list->buffer == reinterpret_cast<const char *>(g_gametypeListStream))
    {
        g_gametypeListState = "gtnw added";
        return; // applied (logged when written)
    }
    const char *refused = nullptr;
    const RawFileAsset *info = static_cast<const RawFileAsset *>(find(user, TYPE_RAWFILE, infoName));
    if (!info || !info->name || !SameNameNoCase(info->name, infoName) || info->len <= 0)
        refused = "maps/mp/gametypes/gtnw.txt is not loaded";
    else if (list->len != static_cast<int>(sizeof(StockGametypeListText) - 1) ||
             list->compressedLen != static_cast<int>(sizeof(StockGametypeListStream)) || !list->buffer ||
             !MmIsAddressValid(const_cast<char *>(list->buffer)) ||
             std::memcmp(list->buffer, StockGametypeListStream, sizeof(StockGametypeListStream)))
        refused = "not the TU24 list";
    size_t length = 0;
    if (!refused)
    {
        length = format::AppendGametypeListEntry(StockGametypeListText, sizeof(StockGametypeListText) - 1, mode,
                                                 g_gametypeListText, sizeof(g_gametypeListText));
        if (!length || format::StoredZlibSize(length) > sizeof(g_gametypeListStream))
            refused = "the list does not take it";
    }
    if (refused)
    {
        g_gametypeListState = refused;
        if (!g_gametypeListLogged)
            Log("gametype list %s: gtnw not added (%s; %d bytes, %d stored)", listName, refused, list->len,
                list->compressedLen);
        g_gametypeListLogged = true;
        return;
    }
    const size_t streamLength = format::WriteStoredZlib(reinterpret_cast<const unsigned char *>(g_gametypeListText),
                                                        length, g_gametypeListStream);
    g_gametypeList = list;
    g_gametypeListStockCompressed = list->compressedLen;
    g_gametypeListStockLength = list->len;
    g_gametypeListStockBuffer = list->buffer;
    // The stream length first (the stock stream ends before it), then the stream (read with the stock length it gives
    // exactly the stock text), then the length.
    list->compressedLen = static_cast<int>(streamLength);
    __sync();
    list->buffer = reinterpret_cast<const char *>(g_gametypeListStream);
    __sync();
    list->len = static_cast<int>(length);
    g_gametypeListState = "gtnw added";
    bool found = false;
    const unsigned count = format::GametypeListScan(g_gametypeListText, length, mode, found);
    Log("gametype list %s: gtnw added (%u names, %u bytes); the server now accepts g_gametype gtnw", listName, count,
        static_cast<unsigned>(length));
}

const char *OverridesGametypeListState()
{
    return g_gametypeListState;
}

// Whether the loaded entities of map (asset maps/mp/<map>.d3dbsp: name, entity string, its length) hold the
// quoted value (a targetname such as gtnw_zone): 1 yes, 0 no, -1 not loaded or unreadable.
int OverridesMapEntityValue(OverrideFindAsset find, void *user, const char *map, const char *value)
{
    if (!find || !map || !map[0] || !value || std::strlen(map) > 48)
        return -1;
    char name[80];
    _snprintf_s(name, sizeof(name), _TRUNCATE, "maps/mp/%s.d3dbsp", map);
    const MapEntsAsset *ents = static_cast<const MapEntsAsset *>(find(user, TYPE_MAP_ENTS, name));
    if (!ents || !ents->name || !SameNameNoCase(ents->name, name) || !ents->entityString || ents->numEntityChars <= 0 ||
        !MmIsAddressValid(ents->entityString) || !MmIsAddressValid(ents->entityString + ents->numEntityChars - 1))
        return -1;
    return format::ContainsQuotedValue(ents->entityString, static_cast<size_t>(ents->numEntityChars), value) ? 1 : 0;
}

void OverridesApplyPendingImages()
{
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        const ImageAsset *image = static_cast<const ImageAsset *>(o.pending);
        if (!image)
            continue;
        // The pool slot must still hold an image of that name (a zone unloaded since, or the slot reused, drops it).
        if (!MmIsAddressValid(const_cast<ImageAsset *>(image)) || !image->name ||
            !MmIsAddressValid(const_cast<char *>(image->name)) || !SameNameNoCase(image->name, o.name))
        {
            o.pending = nullptr;
            continue;
        }
        if (image->texture.Format.Dimension != GPUDIMENSION_2D || !image->pixels || !MmIsAddressValid(image->pixels))
        {
            if (++o.pendingFrames > 1800u)
            {
                o.pending = nullptr;
                Log("image %s: texture not set up 1800 frames after registration (left to the periodic pass)", o.name);
            }
            continue;
        }
        if (InterlockedCompareExchange(&g_stagingBusy, 1, 0) != 0)
            continue;
        const char *refused = ReplaceImage(image, o);
        InterlockedExchange(&g_stagingBusy, 0);
        o.pending = nullptr;
        if (refused)
            Log("image %s after registration: %s (left to the periodic pass)", o.name, refused);
        else
            Log("image %s written %u ms after registration (frame %u after it)", o.name,
                static_cast<unsigned>(GetTickCount() - o.pendingTick), o.pendingFrames);
    }
}

void OverridesApply(OverrideFindAsset find, void *user)
{
    if (!find)
        return;
    for (unsigned i = 0; i < g_rawfileCount; ++i)
    {
        RawOverride &o = g_rawfiles[i];
        RawFileAsset *asset = static_cast<RawFileAsset *>(find(user, TYPE_RAWFILE, o.name));
        if (!asset || asset->buffer == reinterpret_cast<const char *>(o.stream) || !SameNameNoCase(asset->name, o.name))
            continue;
        o.asset = asset;
        o.stockCompressed = asset->compressedLen;
        o.stockLength = asset->len;
        o.stockBuffer = asset->buffer;
        asset->compressedLen = o.streamLength;
        asset->len = o.length;
        asset->buffer = reinterpret_cast<const char *>(o.stream);
        Log("rawfile %s replaced: %d bytes", o.name, o.length);
    }
    for (unsigned i = 0; i < g_tableCount; ++i)
    {
        TableOverride &o = g_tables[i];
        StringTableAsset *asset = static_cast<StringTableAsset *>(find(user, TYPE_STRINGTABLE, o.name));
        if (!asset || asset->values == o.cells || !SameNameNoCase(asset->name, o.name))
            continue;
        o.asset = asset;
        o.stockRows = asset->rowCount;
        o.stockColumns = asset->columnCount;
        o.stockValues = asset->values;
        asset->columnCount = o.columns;
        asset->rowCount = o.rows;
        asset->values = o.cells;
        Log("stringtable %s replaced: %d rows x %d columns", o.name, o.rows, o.columns);
    }
    ApplyImages(find, user, false);
}

void OverridesApplyBaseImages(OverrideFindAsset find, void *user)
{
    if (find)
        ApplyImages(find, user, true);
}

namespace
{
void ApplyImages(OverrideFindAsset find, void *user, bool baseOnly)
{
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        if (baseOnly && !o.base)
            continue;
        const ImageAsset *asset = static_cast<const ImageAsset *>(find(user, TYPE_IMAGE, o.name));
        if (asset && !SameNameNoCase(asset->name, o.name))
            asset = nullptr;
        // A per-map image only goes into the image its map's zone registered, while that image is the loaded one;
        // an image a per-map file covers is left to it by the mod's file of the same name.
        if (asset && (o.map[0] ? asset != o.registered : MapImageCovers(asset)))
            asset = nullptr;
        if (g_job.state != 0 && g_job.o == &o)
        {
            FinishImageJob(asset); // no-op while the worker still runs
            continue;
        }
        if (!asset)
            continue;
        if (asset == o.applied && asset->pixels == o.appliedPixels && asset->pixels &&
            *reinterpret_cast<const unsigned *>(image::xenos_texture::GetTextureBase(&asset->texture, asset->pixels)) ==
                o.appliedWord)
            continue;
        if (g_job.state != 0)
            continue; // one image at a time: this one on a later pass
        const char *refused = nullptr;
        StartImageJob(asset, o, refused);
        if (refused)
        {
            o.applied = asset; // refused once per loaded image
            o.appliedPixels = asset->pixels;
            o.appliedWord = asset->pixels ? *reinterpret_cast<const unsigned *>(
                                                image::xenos_texture::GetTextureBase(&asset->texture, asset->pixels))
                                          : 0;
            Log("image %s refused: %s", o.name, refused);
        }
    }
}
} // namespace

unsigned OverridesFileCount()
{
    return g_fileCount;
}

const char *OverridesModName()
{
    return g_modName;
}

const char *OverridesModFastfilePath()
{
    return g_modFastfile;
}

namespace
{
void DumpNamedImage(OverrideFindAsset find, void *user, const char *name)
{
    if (!format::IsDumpImageName(name))
    {
        Log("imagedump: not an image name");
        return;
    }
    const ImageAsset *image = static_cast<const ImageAsset *>(find(user, TYPE_IMAGE, name));
    const char *error = !image || !SameNameNoCase(image->name, name) ? "not loaded" : DumpImage(image, name);
    if (error)
        Log("imagedump %s: %s", name, error);
}
} // namespace

void OverridesImageDump(OverrideFindAsset find, void *user, const char *const *names, unsigned count)
{
    if (!find)
        return;
    if (names && count)
    {
        for (unsigned i = 0; i < count; ++i)
            DumpNamedImage(find, user, names[i]);
        return;
    }
    if (!g_dumpList[0])
    {
        Log("imagedump: no image names given and no active mod folder");
        return;
    }
    char list[2048];
    HANDLE file =
        CreateFileA(g_dumpList, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD read = 0;
    if (file == INVALID_HANDLE_VALUE || !ReadFile(file, list, sizeof(list) - 1, &read, nullptr))
        read = 0;
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    list[read] = '\0';
    if (!read)
    {
        Log("imagedump: %s lists no image names", g_dumpList);
        return;
    }
    char *line = list;
    while (*line)
    {
        char *end = line;
        while (*end && *end != '\n' && *end != '\r')
            ++end;
        const char next = *end;
        *end = '\0';
        if (*line)
            DumpNamedImage(find, user, line);
        line = next ? end + 1 : end;
    }
}
} // namespace mp
} // namespace iw5
