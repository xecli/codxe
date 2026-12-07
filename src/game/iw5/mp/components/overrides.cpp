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
#include "weapon_packs.h"
#include "camo_set.h"
#include "asset_pools.h"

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
const int TYPE_LOCALIZE = 0x19;
const int TYPE_LIGHT_DEF = 0x14;
const int TYPE_IMPACT_FX = 0x1E;

const unsigned MAX_RAWFILES = 64;
const unsigned MAX_STRING_TABLES = 32;
// Loose image files of the mods (every base mod and the active one), the images folder and the maps, together. Each
// found file takes a small record (ImageFile, its strings in g_imageText); the per-image write state (ImageOverride)
// is taken only for the files found, in title memory with the image cache (OverridesImageCacheFill), or in
// IMAGE_STATES_FALLBACK fixed records when the cache is not taken.
const unsigned MAX_IMAGES = 256;
const unsigned CAMO_IMAGES = 24; // kept for a camo set's patterns and menu swatches (13 camos less gold, 2 each)
const unsigned MAX_IMAGE_FILES = MAX_IMAGES + CAMO_IMAGES;
const unsigned IMAGE_STATES_FALLBACK = 32;
const unsigned IMAGE_TEXT_BYTES = 24u << 10; // the files' names, folders and maps
const unsigned IMAGE_NAME_SLOTS = 512;       // the name lookup (open addressing, a power of two over MAX_IMAGE_FILES)
const unsigned MAX_SCRIPTS = 64;
const unsigned SCRIPT_ZONES = 2; // loaded zones that can carry one replaced script at a time
const unsigned NAME_CAPACITY = 96;
const unsigned IMAGE_NAME_CAPACITY = 64; // image asset names
const unsigned PATH_CAPACITY = 192;
const unsigned MAP_CAPACITY = 64;
const size_t MAX_FILE_BYTES = 4u << 20;   // one loose file
// One loose cube map .dds (six faces: a 1024x1024 DXT1 sky with its full mip chain is just over 4 MB). Images are read
// 16 KB at a time and never held whole, so this takes no memory.
const size_t MAX_CUBE_FILE_BYTES = 8u << 20;
const size_t MAX_LOADED_BYTES = 8u << 20; // all rawfiles and string tables together
// The image cache's budget (OverridesImageCacheWanted): title memory from the top of the game's pool, never the
// system pool. The game's pool had 66 MB free at the frontend and 164 MB in a match with the 26-image reskin mod
// (14 MB of files) in console tests; a file that would go over the budget is read from the hard drive as before.
const unsigned IMAGE_CACHE_MAX_BYTES = 16u << 20;
const unsigned IMAGE_CACHE_ALIGN = 128u; // each file's bytes start on a 128-byte line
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
    unsigned char levelCount, streaming; // 0x46; streaming: not 0 for an image the game loads in parts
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

// Loaded copies of one rawfile or string table that can carry the mod's data at a time (two zones can hold an asset of
// the same name, and a zone that loads again registers its copy before the old one is gone).
const unsigned ASSET_COPIES = 4;

// A repointed rawfile with its own fields (put back by the destructor).
struct RawStock
{
    RawFileAsset *asset;
    int compressed, length;
    const char *buffer;
};
struct RawOverride
{
    char name[NAME_CAPACITY];
    unsigned char *stream; // zlib stream of stored blocks, written when the mod folder is read
    int streamLength, length;
    RawStock held[ASSET_COPIES];
    RawStock zone;          // the zone's asset as it registered, before it took the mod's data
    const void *refused;    // the asset last refused for want of a free place in held (logged once)
    unsigned registrations; // times served at registration (the first few are logged)
};

// A repointed string table with its own fields (put back by the destructor).
struct TableStock
{
    StringTableAsset *asset;
    int rows, columns;
    format::Cell *values;
};
struct TableOverride
{
    char name[NAME_CAPACITY];
    format::Cell *cells; // cut and hashed when the mod folder is read
    char *text;          // the file's text; the cell texts point into it
    int rows, columns;
    TableStock held[ASSET_COPIES];
    TableStock zone;
    const void *refused;
    unsigned registrations;
};

// What identifies the texture an image has loaded now: a streamed image changes its size and both blocks from one
// stream level to the next.
struct ImageKey
{
    const ImageAsset *image;
    const unsigned char *pixels, *top;
    unsigned short width, height;
};

struct ImageOverride
{
    // From the file's record (ImageFile): the asset name, the file as folder + leaf (PathOf), the map (empty for a mod's
    // or a folder's image).
    const char *name, *folder, *leaf;
    format::DdsInfo info;
    unsigned size;
    // The whole file in the image cache (OverridesImageCacheFill; null: read from the file at each write).
    const unsigned char *volatile cache;
    // A streamed image (weapon textures) is loaded at a smaller size first and at its full size later. What the file
    // was last written into, or refused for: the loaded size and texture memory, so a change of either is written
    // again; and some of the written texels (appliedAt: null when nothing is compared), so a texture the game filled
    // again is too. And what the log last said for this image, so each loaded size is logged once.
    const ImageAsset *applied;
    const unsigned char *appliedPixels, *appliedTop, *appliedAt, *appliedMipAt;
    unsigned appliedBytes, appliedMipBytes, appliedSamples, appliedSignature;
    const unsigned char *appliedTailAt; // the packed mip tail's written blocks (null: not compared)
    unsigned appliedTailBytes;
    unsigned short appliedWidth, appliedHeight;
    bool appliedRefused;
    // The streamed image of that name the periodic pass found loaded; the frame thread follows it every frame
    // (WatchStreamedImages). seen: its texture at the last look, a change is a stream level change.
    const void *volatile watch;
    ImageKey seen;
    unsigned waitFrames;           // frames the game's texture header has not been set up for the level seen
    unsigned rewrites;             // writes into the same texture because its texels were no longer the file's
    DWORD rewriteTick;             // when the last of them started
    unsigned changedWhileWritten;  // frame-thread writes dropped because the image changed before they ended
    // What the stream hook (StreamFlush_Hook, on the game's stream threads) last saw of the watched image and did:
    // hookKey the texture, hookOurs 1 when every level of it written (PlanLevels) holds the file's texels, hookDone 1
    // when that is so and the frame thread has nothing to write. hookWrites: writes since the last log line.
    ImageKey hookKey;
    volatile LONG hookOurs, hookDone, hookWrites;
    // Parts of the image the game's stream worker has read from its image file (SetStreamPart_Hook), and that count
    // at the hook's last look: no new part means the texels of a changed texture are the ones that were loaded.
    volatile LONG loads;
    LONG hookLoads;
    unsigned doneFrames; // frames the level seen has been complete and in place
    unsigned short loggedWidth, loggedHeight;
    const ImageAsset *logged;
    const char *loggedRefusal;
    unsigned unlogged; // writes and refusals at a size already logged, since that line
    unsigned short placesLogged; // loaded sizes (bit: log2 of the width) whose places line was logged (LogPlaces)
    // For the summary line (LogImageSummaries): writes on the frame thread, writes and failures of the stream hook
    // (the hook's last error), refusals, checks against the file that failed, and the levels of the last write.
    unsigned short statWrites, statRefusals, statChecksFailed, statSummed;
    volatile LONG statHookWrites, hookFailures;
    unsigned short hookFailuresSeen;
    const char *volatile hookError;
    unsigned char statLevels, statTextureLevels;
    unsigned short statWidth, statHeight;
    // Ownership: the thread of the image's last part read (SetStreamPart_Hook); the stream hook writes a
    // part only on that thread's own flush, when the image's blocks are recorded. Flushes on other threads while a
    // part was read, and writes left because the block was no longer the image's, are counted.
    volatile DWORD partThread;
    volatile LONG hookOtherThread, ownerLost;
    // Queued GPU block copies (0x8240A508) that would land on the blocks the stream hook just wrote, made no-ops
    // there (StopQueuedCopies); counted, the last one kept for the summary.
    volatile LONG copiesStopped;
    unsigned lastCopy[4]; // the last one: destination, source, size, second part
    // Queued copies that reach the image's blocks but write into its pixels block's hole (free pool memory, another
    // block's by then) or partly into a neighbouring block: left to run; counted, the last one's destination and size
    // kept.
    volatile LONG copiesLeft;
    unsigned lastLeft[2];
    // One rewrite after a failed check per stream level (checkRewrite), then the image is left until its next stream
    // change (checkGaveUp).
    bool checkRewrite, checkGaveUp;
    // The stream hook's last write (stream thread), logged by the frame thread once per image and size.
    struct
    {
        const unsigned char *top, *pixels;
        unsigned short width, height, topPages, pixelsPages, holeStart, holeEnd;
        DWORD thread;
        unsigned char levels;
    } hookWrite;
    unsigned char hookWriteSeen; // the low byte of hookWriteSerial at the frame thread's last look
    unsigned char expBits;       // exp_adjust 1 for this image (camos.json "exp_adjust"): EXP_* bits
    unsigned short hookLogged;   // sizes (bit: log2 of the width) whose stream hook write was logged
    unsigned short streamLogged; // sizes whose stream level line was logged (later changes are counted only)
    unsigned short writeLogged;  // sizes whose replaced/refused line was logged (later ones are counted only)
    unsigned short streamEvents; // stream level changes since the last summary
    unsigned char diffLines;     // "differs" lines logged for the image (at most 4; then the summary counts them)
    // Two blocks of each level of the file as written (its first and its last), hashed to 8 bits each, by file level
    // (fileHashKnown: bit per level), taken from the file's bytes as they were written: the frame thread compares the
    // texels with them without opening the file.
    unsigned char fileHashFirst[14], fileHashLast[14];
    unsigned short fileHashKnown;
    volatile LONG hookWriteSerial;
    const char *map;                 // The usermaps folder of a per-map image; empty for the mod's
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
    // The zone scripts the mod's bytecode was copied into (two loaded zones can hold a script of the same name),
    // each with its own fields and the bytecode bytes overwritten (backup: SCRIPT_ZONES blocks of bytecodeLen bytes,
    // allocated with the file at start).
    unsigned char *backup;
    ScriptAsset *zone[SCRIPT_ZONES];
    ScriptAsset stock[SCRIPT_ZONES];
    // A script longer than the zone's: its bytecode copied into the game's script memory for zone k (the zone's own
    // bytecode is left as it is), or null when the mod's bytecode was copied over the zone's.
    unsigned char *placed[SCRIPT_ZONES];
    unsigned char mod; // the mod that supplies the file (its place in g_mods), NO_MOD for the gtnw folder
    // A longer script for a script of a zone that stays loaded (code, common, patch, mod zones): the asset the game
    // kept for it (stockPool: its own fields), given the mod's script at the first map script of the launch.
    ScriptAsset *pool;
    ScriptAsset stockPool;
    unsigned char *poolPlaced;
    // A script no loaded zone carries, added as a script asset of its own: the asset the game keeps (its name,
    // buffer and bytecode are in the game's script memory, so it never points at plugin memory).
    ScriptAsset *added;
    unsigned char *addedBytecode;
    // A placed or added script's bytes in the script arena that nothing writes after the copy (its name; for an
    // added script also its compressed source), with their CRC-32. The loader writes into the bytecode, so that is
    // not checked. A changed value means the game gave the memory to someone else.
    const unsigned char *canaryAt;
    unsigned canaryLen;
    uint32_t canary;
};
const unsigned char NO_MOD = 0xFF;
ScriptOverride g_scripts[MAX_SCRIPTS];
// Longer and new scripts in the game's script memory (defined with OverridesServeScript).
void ResetScriptPlacement();
void CheckScriptMemoryCode();
void CheckKeepModCode();
unsigned g_scriptServed = 0;
unsigned g_scriptCheckLines = 0; // lines OverridesScriptCheck has logged this launch
// Global Thermonuclear War, the one mode this module adds. It ships as the mod folder mods\gtnw, its files at their
// game paths (maps\mp\gametypes\gtnw.gscbin, and the nuke site record mapsites.txt at the folder root); the folder
// is read whether or not it is the active mod or a base mod. The names of its assets and files below are made from
// MODE_NAME. Still specific to this mode until modes are read from their mod folders: its localize keys, the nuke
// site entity (MODE_SITE_TARGET) and the TU24 site check.
#define MODE_NAME "gtnw"
#define MODE_SITE_TARGET MODE_NAME "_zone"
#define MODE_MOD_FOLDER "codxe:\\mods\\" MODE_NAME
#define MODE_SCRIPT "maps/mp/gametypes/" MODE_NAME

// The mode table copy with the gtnw row (OverridesApplyModeRows).
const char *const ModeRowGtnw[6] = {
    MODE_NAME, "PLAYERCARDS_TITLE_GLOBALTHERMO", "OBJECTIVES_GTNW", "weapon_missing_image", "1", "1"};
format::Cell g_modeCells[64 * 6];
StringTableAsset *g_modeTable = nullptr;
format::Cell *g_modeStock = nullptr;
int g_modeStockRows = 0;

// The mode's script as the game names it, and whether the note that it is not served was logged this launch.
const char GtnwScriptName[] = MODE_SCRIPT;
bool g_gtnwMissingLogged = false;
bool g_gtnwUnseenLogged = false; // a gtnw start with no map entities seen was logged

// The mode's description in the frontend (OverridesApplyModeDescription): the game's own text with a note that the
// mode needs a map with a nuke site. A localize entry is its value and its name.
struct LocalizeEntry
{
    const char *value;
    const char *name;
};
const char ModeDescriptionKey[] = "OBJECTIVES_GTNW";
// On a line of its own; the no-script note in red (^1).
const char ModeDescriptionNote[] = "\nNeeds a map with a nuke site (Terminal).";
const char ModeDescriptionNoScript[] = "\n^1Not available: its script is not loaded.";
char g_modeDescription[256];
LocalizeEntry *g_modeDescriptionEntry = nullptr;
const char *g_modeDescriptionStock = nullptr;
bool g_modeDescriptionLogged = false;
unsigned g_mapEntsLines = 0; // lines OverridesNoteMapEnts has logged this launch
// The entities that registered last (database thread, while their map's zone loads): their name and whether they
// hold the nuke site entity (-1 none read yet, 0 no gtnw_zone, 1 found). The server thread reads it when the game
// starts on that map, after the zone has loaded (GtnwRefuseWithoutSite).
char g_mapEntsName[NAME_CAPACITY];
volatile LONG g_mapEntsSite = -1;
// The nuke site record: per map, whether Global Thermonuclear War may start on it. The game's own map lists do not
// say it (every map of mp/basemaps.arena lists the same modes, none of them gtnw), and a map's entities are loaded
// only with its zone, so the lobby asks this record. It is the file mapsites.txt in the mode's mod folder
// (mods\gtnw\mapsites.txt; its old place codxe:\mapsites.txt is read when the folder has none), read at start. CoD Xe
// ships it with every stock map (1 for the map whose nuke site can be played, 0 for the others, also for a map
// whose entities hold a nuke site outside the playable area), and the player may edit it. An entry of the file is never
// changed by this plugin. A map the file does not list (a new map) is added when its entities register (database
// thread), from whether they hold a gtnw_zone, and appended to the file from the frame thread
// (OverridesSaveMapSites). Read by the lobby's start (OverridesMapNukeSite, frame thread) and by the check at the
// game's start (server thread). Names are stored once and never moved; the count is published last.
const unsigned MAX_MAP_SITES = 128;
const unsigned MAP_SITE_NAME = 40;
const char MAP_SITES_PATH[] = MODE_MOD_FOLDER "\\mapsites.txt";
const char LEGACY_MAP_SITES_PATH[] = "codxe:\\mapsites.txt";
const char *g_mapSitesPath = MAP_SITES_PATH; // the file that is read and appended to (ReadMapSites)
struct MapSite
{
    char map[MAP_SITE_NAME]; // lower case
    volatile LONG site;      // 0 gtnw does not start on it, 1 it does
    volatile LONG saved;     // the file has this entry
};
MapSite g_mapSites[MAX_MAP_SITES];
volatile LONG g_mapSiteCount = 0;
volatile LONG g_mapSitesLock = 0;  // writers only
volatile LONG g_mapSitesDirty = 0; // an entry is not in the file yet
bool g_mapSitesWriteLogged = false;
char g_mapSitesText[8192];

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
// A loose image file as the constructor found it (constructor only; read afterwards). Its strings are in g_imageText.
struct ImageFile
{
    const char *name, *folder, *leaf, *map;
    format::DdsInfo info;
    unsigned size;
    bool base, expAdjust, cacheWanted;
};
ImageFile g_imageFiles[MAX_IMAGE_FILES];
unsigned g_imageFileCount = 0;
char g_imageText[IMAGE_TEXT_BYTES];
unsigned g_imageTextUsed = 0;
// Index + 1 of each file record by its name's hash (0: empty slot); names that differ only in case or slash
// direction hash alike (SameNameNoCase).
unsigned short g_imageNameSlots[IMAGE_NAME_SLOTS];
// The write states: g_imageCount of them at g_images (the image cache's title memory, or g_imageFallback), in the
// order of the file records.
ImageOverride g_imageFallback[IMAGE_STATES_FALLBACK];
ImageOverride *g_images = g_imageFallback;
unsigned g_rawfileCount = 0, g_tableCount = 0, g_imageCount = 0, g_fileCount = 0, g_logLines = 0, g_scriptCount = 0;
unsigned g_leftAlone = 0; // notes and script data in the mod folder: not overrides
char g_modFastfile[PATH_CAPACITY] = {};
char g_modName[NAME_CAPACITY] = {};
// The mods that are read, in the order their zones load: the base mods ("base_mods" in codxe.json) in list order,
// then the active mod. The active mod's mod.ff is the zone "mod"; base mod n's is the zone "mod_base<n>".
const unsigned MAX_MODS = Config::MAX_BASE_MODS + 1;
struct ModEntry
{
    char name[64];
    char zone[16];
    char fastfile[PATH_CAPACITY]; // codxe path of its mod.ff, or empty
    bool active;
};
ModEntry g_mods[MAX_MODS];
unsigned g_modCount = 0;
unsigned g_readingMod = 0;  // the mod whose folder ReadModFolder is reading
unsigned g_hiddenFiles = 0; // files of that folder a mod read before it (one that wins over it) also has
char g_dumpList[PATH_CAPACITY] = {};
size_t g_loadedBytes = 0;
// 1 while the lists above are complete and belong to this launch: from the end of the constructor to the start of
// the destructor. The registration path (database thread) serves nothing outside that time, so it never sees a list
// that is being read, or the data of an earlier launch that the next constructor frees.
volatile LONG g_serveReady = 0;
// 1 while images may be read and written: from the end of the constructor to the first step of the destructor.
// Every image path (the frame thread's passes, the texture header hook, the worker) looks at it first, and the
// destructor waits until none of them is inside (g_imageInside) before it goes on.
volatile LONG g_imagesLive = 0;
volatile LONG g_imageInside = 0;
struct ImageGate
{
    bool live;
    ImageGate()
    {
        InterlockedIncrement(&g_imageInside);
        live = g_imagesLive != 0;
    }
    ~ImageGate()
    {
        InterlockedDecrement(&g_imageInside);
    }
};

// ---- What CodXe's image work costs, per thread kind: microseconds in each part and the worst single one,
// logged every 10 s (OverridesCostReport) when anything ran. QueryPerformanceCounter ticks.
struct Cost
{
    volatile LONG us, worst, count;
} g_costs[COST_KINDS];
LONGLONG g_costFrequency = 0;
DWORD g_costTick = 0;
unsigned g_costLines = 0;

LONGLONG CostNow()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

void CostAdd(unsigned kind, LONGLONG since)
{
    if (kind >= COST_KINDS)
        return;
    if (!g_costFrequency)
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_costFrequency = f.QuadPart ? f.QuadPart : 1;
    }
    const LONGLONG ticks = CostNow() - since;
    const LONG us = static_cast<LONG>(ticks * 1000000 / g_costFrequency);
    Cost &c = g_costs[kind];
    InterlockedExchangeAdd(&c.us, us);
    InterlockedIncrement(&c.count);
    for (;;)
    {
        const LONG worst = c.worst;
        if (us <= worst || InterlockedCompareExchange(&c.worst, us, worst) == worst)
            break;
    }
}

struct CostScope
{
    unsigned kind;
    LONGLONG start;
    explicit CostScope(unsigned k) : kind(k), start(CostNow())
    {
    }
    ~CostScope()
    {
        CostAdd(kind, start);
    }
};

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

// Lines about streamed images (a stream level change, its write or refusal) have a count of their own: a weapon
// texture changes its level many times in a match, and those lines must not use up the lines above.
unsigned g_streamLogLines = 0;
void StreamLog(const char *format, ...)
{
    if (g_streamLogLines >= 640)
        return;
    ++g_streamLogLines;
    char text[256];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][Overrides] %s\n", text);
    if (g_streamLogLines == 640)
        codxe_log::Print("[codxe][IW5][Overrides] further lines about streamed images are not logged\n");
}

// The lines about where an image's levels are written, refusals with their numbers, checks against the file and the
// summaries: a budget of their own, so they are there after the other image lines have used theirs.
unsigned g_placesLogLines = 0;
void PlacesLog(const char *format, ...)
{
    if (g_placesLogLines >= 800)
        return;
    ++g_placesLogLines;
    char text[360];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][Overrides] %s\n", text);
    if (g_placesLogLines == 800)
        codxe_log::Print("[codxe][IW5][Overrides] further image place lines are not logged\n");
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

// Reads a whole small file (constructor only: heap). A file over a limit is refused and logged.
unsigned char *ReadWholeFile(const char *path, size_t &size, size_t extra)
{
    size = 0;
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;
    const DWORD length = GetFileSize(file, nullptr);
    unsigned char *data = nullptr;
    if (length == INVALID_FILE_SIZE || length > MAX_FILE_BYTES)
        Log("file %s refused: larger than %u MB", path, static_cast<unsigned>(MAX_FILE_BYTES >> 20));
    else if (g_loadedBytes + length + extra > MAX_LOADED_BYTES)
        Log("file %s refused: the mod's rawfiles, string tables and scripts may take %u MB together", path,
            static_cast<unsigned>(MAX_LOADED_BYTES >> 20));
    else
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

// Frees a block ReadWholeFile returned for a file that is not kept after all (size: the file's size plus its extra),
// so a refused file takes nothing from the limit for all files.
void Unread(void *data, size_t size)
{
    if (!data)
        return;
    free(data);
    g_loadedBytes -= size;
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
        Unread(data, size);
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
    // The counting pass takes any table; every limit is checked here, when the file is read, so each refusal has its
    // log line (a table of more than 256 columns was only refused by the cell pass, without one).
    const bool counted = text && format::ParseCsv(text, size, nullptr, 0, rows, columns);
    const char *refused = nullptr;
    if (!counted)
        refused = "unreadable";
    else if (columns > format::MAX_CSV_COLUMNS)
        refused = "more than 256 columns";
    else if (!rows)
        refused = "no rows";
    else if (static_cast<unsigned long long>(rows) * columns > MAX_CELLS)
        refused = "more than 16384 cells";
    format::Cell *cells = nullptr;
    if (!refused)
    {
        cells = static_cast<format::Cell *>(malloc(sizeof(format::Cell) * rows * columns));
        if (!cells)
            refused = "no memory for the cells";
        else if (!format::ParseCsv(text, size, cells, rows * columns, rows, columns))
            refused = "not a table";
    }
    if (refused)
    {
        Log("stringtable %s refused: %s", asset, refused);
        free(cells);
        Unread(text, size);
        return;
    }
    TableOverride &o = g_tables[g_tableCount++];
    Copy(o.name, sizeof(o.name), asset);
    o.cells = cells;
    o.text = text;
    o.rows = static_cast<int>(rows);
    o.columns = static_cast<int>(columns);
}

unsigned ImageNameHash(const char *name)
{
    unsigned h = 2166136261u;
    for (; *name; ++name)
    {
        char c = *name;
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c == '\\')
            c = '/';
        h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    return h;
}

// The file records named name, one per call: cursor starts at 0; the next index, or -1 when there are no more. Any
// thread (the records do not change after the constructor).
int NextImageNamed(const char *name, unsigned &cursor)
{
    if (!name)
        return -1;
    const unsigned mask = IMAGE_NAME_SLOTS - 1u, start = ImageNameHash(name) & mask;
    for (; cursor < IMAGE_NAME_SLOTS; ++cursor)
    {
        const unsigned short slot = g_imageNameSlots[(start + cursor) & mask];
        if (!slot)
            break;
        if (SameNameNoCase(g_imageFiles[slot - 1u].name, name))
        {
            ++cursor;
            return static_cast<int>(slot - 1u);
        }
    }
    cursor = IMAGE_NAME_SLOTS;
    return -1;
}

// The write state of file record index, or null when it has none (more files than fallback records).
ImageOverride *ImageStateOf(int index)
{
    return index >= 0 && static_cast<unsigned>(index) < g_imageCount ? &g_images[index] : nullptr;
}

// A string kept in g_imageText (null when it is full).
const char *KeepImageText(const char *text, size_t length)
{
    if (length + 1u > IMAGE_TEXT_BYTES - g_imageTextUsed)
        return nullptr;
    char *const kept = g_imageText + g_imageTextUsed;
    std::memcpy(kept, text, length);
    kept[length] = 0;
    g_imageTextUsed += static_cast<unsigned>(length + 1u);
    return kept;
}

// The folder part of a path, with its separator, kept once for all the files in it.
const char *KeepImageFolder(const char *path, size_t length)
{
    for (unsigned i = g_imageFileCount; i-- > 0;)
    {
        const char *const folder = g_imageFiles[i].folder;
        if (folder && std::strlen(folder) == length && !std::strncmp(folder, path, length))
            return folder;
    }
    return KeepImageText(path, length);
}

// The full path of an image's file (folder + leaf) into out (PATH_CAPACITY bytes).
const char *PathOf(const ImageOverride &o, char *out)
{
    _snprintf_s(out, PATH_CAPACITY, _TRUNCATE, "%s%s", o.folder ? o.folder : "", o.leaf ? o.leaf : "");
    return out;
}

void AddImage(const char *asset, const char *path, const char *map, unsigned limit = MAX_IMAGES)
{
    if (g_imageFileCount >= limit)
    {
        // One line per file left out, naming the folder it was read from (the file is not opened).
        const char *slash = std::strrchr(path, '\\');
        const int folder = slash ? static_cast<int>(slash - path) : static_cast<int>(std::strlen(path));
        Log("image %s from %.*s not used: over the %u-image limit", asset, folder, path, limit);
        return;
    }
    HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    unsigned char header[128];
    DWORD read = 0;
    const DWORD size = GetFileSize(file, nullptr);
    const bool ok = ReadFile(file, header, sizeof(header), &read, nullptr) && read == sizeof(header);
    CloseHandle(file);
    ImageFile &o = g_imageFiles[g_imageFileCount];
    if (std::strlen(asset) >= IMAGE_NAME_CAPACITY)
    {
        Log("image %s refused: the name is longer than %u characters", asset, IMAGE_NAME_CAPACITY - 1u);
        return;
    }
    // (a cube map with all six faces may be larger than any other loose file)
    const bool parsed = ok && format::ParseDds(header, sizeof(header), o.info);
    const size_t fileLimit = parsed && o.info.faces == 6u ? MAX_CUBE_FILE_BYTES : MAX_FILE_BYTES;
    if (!ok || size == INVALID_FILE_SIZE || size > fileLimit || !parsed)
    {
        Log("image %s refused: not a supported .dds (legacy header, DXT1/DXT3/DXT5/ATI2 or A8R8G8B8)", asset);
        return;
    }
    const char *const back = std::strrchr(path, '\\'), *const forward = std::strrchr(path, '/');
    const char *const slash = back > forward ? back : forward;
    const size_t folderLength = slash ? static_cast<size_t>(slash - path) + 1u : 0u;
    const char *const name = KeepImageText(asset, std::strlen(asset));
    const char *const folder = KeepImageFolder(path, folderLength);
    const char *const leaf = KeepImageText(path + folderLength, std::strlen(path + folderLength));
    const char *const mapText = map && map[0] ? KeepImageText(map, std::strlen(map)) : "";
    if (!name || !folder || !leaf || !mapText || std::strlen(path) >= PATH_CAPACITY)
    {
        Log("image %s refused: the image file names take more than %u KB together (or the path is too long)", asset,
            IMAGE_TEXT_BYTES >> 10);
        return;
    }
    o.name = name;
    o.folder = folder;
    o.leaf = leaf;
    o.map = mapText;
    o.size = size;
    o.base = o.expAdjust = o.cacheWanted = false;
    const unsigned mask = IMAGE_NAME_SLOTS - 1u;
    unsigned at = ImageNameHash(name) & mask;
    while (g_imageNameSlots[at])
        at = (at + 1u) & mask; // MAX_IMAGE_FILES < IMAGE_NAME_SLOTS: a free slot is always found
    g_imageNameSlots[at] = static_cast<unsigned short>(g_imageFileCount + 1u);
    ++g_imageFileCount;
}

// The write states for the file records, in their order, at states (capacity of them, cleared here); g_images and
// g_imageCount from then on. The constructor's end (the fallback records) and the image cache's fill (title memory).
unsigned MaterializeImages(ImageOverride *states, unsigned capacity)
{
    std::memset(states, 0, capacity * sizeof(ImageOverride));
    const unsigned count = g_imageFileCount < capacity ? g_imageFileCount : capacity;
    for (unsigned i = 0; i < count; ++i)
    {
        const ImageFile &f = g_imageFiles[i];
        ImageOverride &o = states[i];
        o.name = f.name;
        o.folder = f.folder;
        o.leaf = f.leaf;
        o.map = f.map;
        o.info = f.info;
        o.size = f.size;
        o.base = f.base;
        o.expBits = f.expAdjust ? 1u : 0u; // EXP_WANTED
    }
    __sync();
    g_images = states;
    g_imageCount = count;
    __sync();
    return count;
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
        Log("script %s refused: %s", asset, data ? "not a gsc-tool .gscbin" : "unreadable");
        Unread(data, size + 4);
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
    o.mod = static_cast<unsigned char>(g_readingMod);
    o.backup = static_cast<unsigned char *>(malloc(info.bytecodeLen * SCRIPT_ZONES));
    for (unsigned k = 0; k < SCRIPT_ZONES; ++k)
        o.zone[k] = nullptr;
    if (!o.backup)
    {
        Unread(data, size + 4);
        o.data = nullptr;
        Log("script %s refused: no memory for the bytecode backup", asset);
        return false;
    }
    ++g_scriptServed;
    Log("script %s read: %u bytes of bytecode", asset, info.bytecodeLen);
    return true;
}

// Whether a mod read before this one (the active mod, or a base mod later in the list: either wins over it) already
// supplied that file. The folders are read from the highest priority down, so the first file of a name stays.
bool SuppliedBefore(format::FileKind kind, const char *asset)
{
    switch (kind)
    {
    case format::FILE_IMAGE:
    {
        unsigned cursor = 0;
        for (int i = NextImageNamed(asset, cursor); i >= 0; i = NextImageNamed(asset, cursor))
            if (!g_imageFiles[i].map[0] && !g_imageFiles[i].base)
                return true;
        return false;
    }
    case format::FILE_SCRIPT:
        for (unsigned i = 0; i < g_scriptServed; ++i)
            if (SameNameNoCase(g_scripts[i].name, asset))
                return true;
        return false;
    case format::FILE_STRING_TABLE:
        for (unsigned i = 0; i < g_tableCount; ++i)
            if (SameNameNoCase(g_tables[i].name, asset))
                return true;
        return false;
    case format::FILE_RAWFILE:
        for (unsigned i = 0; i < g_rawfileCount; ++i)
            if (SameNameNoCase(g_rawfiles[i].name, asset))
                return true;
        return false;
    default:
        return false;
    }
}

// A mod.ff the game cannot read: under the 37-byte zone header, or a header that is not an Xbox IW5 fastfile's
// ("IWff", "u100" unsigned or "0100" signed, version 112). Only the first 12 bytes are read; damage further in is
// not seen here.
bool ModFastfileDamaged(const char *path, unsigned size)
{
    unsigned char header[12] = {};
    DWORD read = 0;
    const HANDLE file =
        CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false; // not read now: left to the load, as before
    const BOOL ok = ReadFile(file, header, sizeof(header), &read, nullptr);
    CloseHandle(file);
    return size < 37u || !ok || read != sizeof(header) || std::memcmp(header, "IWff", 4) != 0 ||
           std::memcmp(header + 5, "100", 3) != 0 || (header[4] != 'u' && header[4] != '0') || header[8] ||
           header[9] || header[10] || header[11] != 112u;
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
        const format::FileKind kind = format::ClassifyModFile(child.c_str(), asset, sizeof(asset));
        if (SuppliedBefore(kind, asset))
        {
            // Two mods carry the file: the one that wins was read first and keeps it.
            if (g_hiddenFiles < 8)
                Log("file %s of mod %s not used: a mod that comes after it has the same file", child.c_str(),
                    g_mods[g_readingMod].name);
            ++g_hiddenFiles;
            continue;
        }
        switch (kind)
        {
        case format::FILE_MOD_ZONE:
            if (ModFastfileDamaged(path.c_str(), data.nFileSizeHigh ? ~0u : data.nFileSizeLow))
            {
                // Not loaded: the game would stop the launch with its "disc unreadable" error.
                Log("mod %s: %s is not an Xbox IW5 fastfile (header not IWffu100 version 112, or under 37 bytes); "
                    "not loaded",
                    g_mods[g_readingMod].name, path.c_str());
                char text[64];
                _snprintf_s(text, sizeof(text), _TRUNCATE, "Mod %s: mod.ff damaged, not loaded",
                            g_mods[g_readingMod].name);
                xbox::NoticeOnce(xbox::NOTICE_MOD_FILE, text);
                break;
            }
            Copy(g_mods[g_readingMod].fastfile, sizeof(g_mods[g_readingMod].fastfile), path.c_str());
            if (g_mods[g_readingMod].active)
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
            else if (format::IsModInfoFile(child.c_str()) || format::IsNoteFile(child.c_str()) ||
                     format::IsScriptDataFile(child.c_str()))
                ++g_leftAlone;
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
            const unsigned before = g_imageFileCount;
            AddImage(asset, filesystem::JoinPath(images.c_str(), file.cFileName).c_str(), folder.cFileName);
            if (g_imageFileCount != before)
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
        unsigned cursor = 0;
        for (int i = NextImageNamed(asset, cursor); i >= 0 && !modCarries; i = NextImageNamed(asset, cursor))
            modCarries = !g_imageFiles[i].map[0];
        if (modCarries)
        {
            Log("image %s: the active mod's file is used, not the images folder's", asset);
            continue;
        }
        const unsigned before = g_imageFileCount;
        AddImage(asset, filesystem::JoinPath(BASE_IMAGES, file.cFileName).c_str(), "");
        if (g_imageFileCount != before)
        {
            g_imageFiles[before].base = true;
            ++count;
        }
    } while (FindNextFileA(files, &file));
    FindClose(files);
    return count;
}

#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
// CodXe's Global Thermonuclear War script, maps\mp\gametypes\gtnw.gscbin in the mode's mod folder (mods\gtnw), read
// whether or not that mod is active or a base mod and served like a mod's .gscbin (copied over the zone script's
// bytecode at its registration, never longer than it). The TU24 gtnw.gsc fires the nuke when a team's capture reaches
// 100, but TU24's _nuke.gsc no longer ends the match, so the match ran on; the CodXe script ends it for the capturing
// team once the nuke detonates (level notify "nuke_death"), the way endgame (_gamelogic) still allows for gtnw
// (level.gtnw, nuke flag). Only that script name is taken from the folder; a loaded mod's own gtnw.gscbin is used
// instead when it has one. When the folder has no script, its old place codxe:\scripts\maps\mp\gametypes\gtnw.gscbin
// is read. Constructor only: heap.
const char MODE_SCRIPT_FILE[] = MODE_MOD_FOLDER "\\maps\\mp\\gametypes\\" MODE_NAME ".gscbin";
const char LEGACY_MODE_SCRIPT_FILE[] = "codxe:\\scripts\\maps\\mp\\gametypes\\" MODE_NAME ".gscbin";
void ReadBaseGtnwScript()
{
    for (unsigned i = 0; i < g_scriptServed; ++i)
        if (SameNameNoCase(g_scripts[i].name, GtnwScriptName))
        {
            Log("gtnw script: the file of a loaded mod is used, not %s", MODE_SCRIPT_FILE);
            return;
        }
    const char *path = MODE_SCRIPT_FILE;
    if (GetFileAttributesA(path) == 0xFFFFFFFFu) // no such file
    {
        path = LEGACY_MODE_SCRIPT_FILE;
        if (GetFileAttributesA(path) == 0xFFFFFFFFu)
        {
            Log("gtnw script: %s not found (the stock gtnw does not end the match on the nuke)", MODE_SCRIPT_FILE);
            return;
        }
        Log("gtnw script: read from its old place %s; its place is now %s", path, MODE_SCRIPT_FILE);
    }
    if (AddScript(GtnwScriptName, path))
    {
        g_scripts[g_scriptServed - 1].mod = NO_MOD; // the mode's folder is not one of the mods that are read
        Log("gtnw script: %s served at registration (the nuke ends the match)", path);
    }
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

// Levels above the packed mip tail, for the image dump (which stops above it; writes take every level: PlanLevels).
unsigned WritableLevels(const D3DBaseTexture &texture, unsigned width, unsigned height, unsigned wanted)
{
    const unsigned levels = image::xenos_texture::GetTextureLevelCount(&texture);
    const unsigned tail = texture.Format.PackedMips ? image::xenos_texture::GetMipTailBaseLevel(width, height) : levels;
    unsigned count = wanted < levels ? wanted : levels;
    if (count > tail)
        count = tail;
    return count ? count : 1;
}

// The file's level that has the loaded image's size, and where its data starts in the file. A streamed image is
// loaded at one of its smaller levels first; the file's level of that size is then the top level written, and the
// file's smaller levels follow it. False when no level of the file has that size.
bool FileLevelFor(const ImageOverride &o, unsigned width, unsigned height, GPUTEXTUREFORMAT gpu, unsigned &level,
                  unsigned &start)
{
    start = 128;
    for (level = 0; level < o.info.mipCount && level < 16u; ++level)
    {
        const unsigned w = o.info.width >> level, h = o.info.height >> level;
        if ((w ? w : 1u) == width && (h ? h : 1u) == height)
            return true;
        const unsigned linear = image::xenos_texture::CalculateLinearLevelSize(o.info.width, o.info.height, level, gpu);
        if (!linear || start + linear >= o.size)
            return false;
        start += linear;
    }
    return false;
}

// How TU24 streams an image (weapon textures; the image's byte 0x47 is not zero). The image file of a zone holds up
// to four parts per image (the image's table at 0x4C: width, height, and the bytes up to that part with the level
// count in the top six bits). The stream worker (0x821F5858) reads a part into memory of the stream pool and then
// 0x824094A8 copies that part's width, height, level count and byte count into the image, 0x824092A0 stores the
// block of the smaller levels in the image's pixels pointer (0x48) and 0x824093D0 stores the block of the top level
// in the image's stream record. The records are 64 bytes per image at 0x82D2CD80, in the order of the image pool
// (112 bytes per image at 0x82ADA2C4, 0x10C0 images; index function 0x821F0888). An image of 16 texels or less on a
// side, or with one level, has no block of its own for the top level: everything lies at the pixels pointer.
// Both functions only mark the image (bit set at 0x83CE2A00). The texture header is built later, by 0x82409B28 on
// the render side: it clears the header, sets it up for the new size (0x82408700) and gives it the two addresses,
// base address = top level block, mip address = pixels pointer. Between the two the image already says the new
// size while the header still describes the old texture. The pool also moves loaded blocks to close gaps
// (0x8240ADA8), through the same marking. A part is dropped by 0x82409EF0 (one part down) or 0x82409E00 (all: size
// 1x1, pixels null).
// So a stream level is complete when the header has the image's size and the record's addresses; that is what the
// frame thread waits for, every frame, before it writes a replacement.
const unsigned IMAGE_POOL_ADDRESS = 0x82ADA2C4u, IMAGE_POOL_COUNT = 0x10C0u, STREAM_RECORDS_ADDRESS = 0x82D2CD80u;
const unsigned char MAPTYPE_2D = 3;
const unsigned char MAPTYPE_CUBE = 5; // a cube map (skies, reflection probes): six faces, GPUDIMENSION_CUBEMAP
struct StreamRecord
{
    struct
    {
        unsigned start, end; // the part's bytes in its image file
        void *file;
    } part[4];                                                  // 0x00
    unsigned short trimPages;                                   // 0x30
    unsigned short pixelsPages, pixelsHoleStart, pixelsHoleEnd; // 0x32 the block at the pixels pointer, in 4 KB
                                                                // pages; pages of the mip tail the game left out
    unsigned short topPages, topSkippedPages;                   // 0x38 the top level's block
    unsigned char *top;                                         // 0x3C
};
static_assert(sizeof(StreamRecord) == 64, "stream record layout");
int g_streamLayout = 0; // 0 not checked, 1 the game's code is the code read above, 2 it is not

bool StreamLayoutKnown()
{
    if (!g_streamLayout)
    {
        // 0x821F0888: the image's index in the pool. 0x824093EC: where 0x824093D0 stores the top level's block.
        static const unsigned index[7] = {0x3D6082AEu, 0x39400070u, 0x396BA2C0u, 0x392B0004u,
                                          0x7D091850u, 0x7C6853D6u, 0x4E800020u};
        static const unsigned record[7] = {0x3D6082CDu, 0x546A3032u, 0x392B4880u, 0x7FA3EB78u,
                                           0x3D690006u, 0x390B853Cu, 0x7FAA412Eu};
        void *const a = reinterpret_cast<void *>(0x821F0888u), *const b = reinterpret_cast<void *>(0x824093ECu);
        g_streamLayout = MmIsAddressValid(a) && MmIsAddressValid(b) && !std::memcmp(a, index, sizeof(index)) &&
                                 !std::memcmp(b, record, sizeof(record))
                             ? 1
                             : 2;
    }
    return g_streamLayout == 1;
}

const StreamRecord *StreamRecordOf(const ImageAsset *image)
{
    const unsigned offset = reinterpret_cast<unsigned>(image) - IMAGE_POOL_ADDRESS;
    if (!image->streaming || offset % sizeof(ImageAsset) || offset / sizeof(ImageAsset) >= IMAGE_POOL_COUNT ||
        !StreamLayoutKnown())
        return nullptr;
    return reinterpret_cast<const StreamRecord *>(STREAM_RECORDS_ADDRESS) + offset / sizeof(ImageAsset);
}

ImageKey KeyOf(const ImageAsset *image)
{
    ImageKey key;
    key.image = image;
    key.pixels = image->pixels;
    const StreamRecord *const record = StreamRecordOf(image);
    key.top = image->streaming ? (record ? record->top : nullptr)
                               : image::xenos_texture::GetTextureBase(&image->texture, image->pixels);
    key.width = image->width;
    key.height = image->height;
    return key;
}

bool SameKey(const ImageKey &a, const ImageKey &b)
{
    return a.image == b.image && a.pixels == b.pixels && a.top == b.top && a.width == b.width && a.height == b.height;
}

// Everything a write needs, taken from the image at one moment.
struct ImagePlan
{
    GPUTEXTUREFORMAT gpu;
    unsigned width, height, pitch, endian;
    unsigned levels;               // levels written, from the top one (PlanLevels)
    unsigned textureLevels;        // the loaded texture's levels
    unsigned fileLevel, fileStart; // the file's level of the loaded size and where its data starts
    unsigned char *base, *mips;    // the top level's memory and the smaller levels' (null: none, all in base)
    unsigned baseLimit, mipLimit;  // bytes the game holds at each (mipLimit: up to the stream record's hole)
    unsigned baseBytes;            // tiled bytes of the top level; the smaller levels follow it in the staging block
    // The smaller levels' whole block from plan.mips on, and the stream record's hole in it, in bytes from plan.mips
    // (holeStart == holeEnd: none). Levels after the hole are written too (the packed mip tail lies there).
    unsigned mipEnd, holeStart, holeEnd;
    unsigned short recordPages, recordHoleStart, recordHoleEnd, recordTopPages; // the record's fields, for the log
    bool packed; // the texture has a packed mip tail
    bool streamed;
    // 6 for a cube map, 1 otherwise. A cube's levels hold the six faces one after the other (the place of a level is
    // its first face's, the next face CalculateFaceStride bytes on); the file holds face after face, each with its
    // levels, fileFaceBytes apart.
    unsigned faces, fileFaceBytes;
    // What the blocks belonged to when the plan was made (StillOwned compares it before every band written): the image,
    // its pixels pointer and size, the stream record's top block and page counts, and (frame thread, header) the
    // texture header's two addresses.
    const ImageAsset *owner;
    const unsigned char *ownerPixels, *ownerTop;
    unsigned short ownerWidth, ownerHeight, ownerTopPages, ownerPixelsPages, ownerHoleStart, ownerHoleEnd;
    bool ownerHeader;
    unsigned ownerBaseAddress, ownerMipAddress;
    char note[112]; // for the log: "all levels", or the level the write stops at and why, with the numbers
};

bool SamePlan(const ImagePlan &a, const ImagePlan &b)
{
    return a.gpu == b.gpu && a.width == b.width && a.height == b.height && a.pitch == b.pitch && a.endian == b.endian &&
           a.levels == b.levels && a.fileLevel == b.fileLevel && a.base == b.base && a.mips == b.mips &&
           a.baseLimit == b.baseLimit && a.mipLimit == b.mipLimit && a.mipEnd == b.mipEnd && a.faces == b.faces;
}

// True when a texture header's address is this block. The game gives the header the block's virtual address
// (0x824EA528); the block's physical address, as the game derives it at 0x82409888, is accepted as well.
bool HeaderIs(const unsigned char *header, const unsigned char *block)
{
    const unsigned address = reinterpret_cast<unsigned>(block);
    return header == block ||
           reinterpret_cast<unsigned>(header) == (address & 0x1FFFF000u) + (((address >> 20u) + 0x200u) & 0x1000u);
}

// The stream record's block at the pixels pointer, for the smaller levels at plan.mips (mipsFromPixels bytes into
// it): mipLimit as before (up to the hole, or the block's end), mipEnd the block's end and the hole. The game leaves
// out the pages of a level that its blocks do not reach (a 32x32 DXT1 level's blocks take the first 1856 bytes of its
// 8 KB, the second page is the hole); the tail lies after it, where the tail base level starts.
void SetMipBlock(ImagePlan &plan, const StreamRecord *record, unsigned mipsFromPixels)
{
    const unsigned pages = record->pixelsPages;
    const bool hole = record->pixelsHoleStart && record->pixelsHoleStart < pages;
    const unsigned total = pages << 12u;
    const unsigned holeStart = hole ? static_cast<unsigned>(record->pixelsHoleStart) << 12u : total;
    // The hole's end is taken as the first page after it; an end at or before its start is one page.
    const unsigned holeEndPage = record->pixelsHoleEnd > record->pixelsHoleStart
                                     ? (record->pixelsHoleEnd < pages ? record->pixelsHoleEnd : pages)
                                     : record->pixelsHoleStart + 1u;
    const unsigned holeEnd = hole ? holeEndPage << 12u : total;
    plan.recordPages = record->pixelsPages;
    plan.recordHoleStart = record->pixelsHoleStart;
    plan.recordHoleEnd = record->pixelsHoleEnd;
    plan.recordTopPages = record->topPages;
    plan.mipLimit = holeStart > mipsFromPixels ? holeStart - mipsFromPixels : 0u;
    plan.mipEnd = total > mipsFromPixels ? total - mipsFromPixels : 0u;
    plan.holeStart = holeStart > mipsFromPixels ? holeStart - mipsFromPixels : 0u;
    plan.holeEnd = holeEnd > mipsFromPixels ? holeEnd - mipsFromPixels : 0u;
}

void NoMipBlock(ImagePlan &plan, unsigned limit)
{
    plan.mipLimit = plan.mipEnd = plan.holeStart = plan.holeEnd = limit;
    plan.recordPages = plan.recordHoleStart = plan.recordHoleEnd = plan.recordTopPages = 0;
}

// Where a level of the plan lies (image::xenos_texture::GetLevelPlace, after OpenAssetTools' layout): the top level,
// the levels above the packed mip tail, and the tail's levels at their block offsets in it.
bool PlaceOf(const ImagePlan &plan, unsigned level, image::xenos_texture::LevelPlace &place)
{
    if (plan.faces > 1u)
        return image::xenos_texture::GetLevelPlace(plan.width, plan.height, level, plan.gpu, level ? 0u : plan.pitch,
                                                   plan.packed, plan.mips != nullptr, plan.faces, place);
    return image::xenos_texture::GetLevelPlace(plan.width, plan.height, level, plan.gpu, level ? 0u : plan.pitch,
                                               plan.packed, plan.mips != nullptr, place);
}

// A cube map: bytes from one face of the level to the next (0: unknown). Not used for other images.
unsigned FaceStrideOf(const ImagePlan &plan, unsigned level)
{
    return image::xenos_texture::CalculateFaceStride(plan.width, plan.height, level, plan.gpu, level ? 0u : plan.pitch,
                                                     plan.packed);
}

// The end of a level's bytes with all its faces: a cube's last face lies (faces - 1) face strides after the first.
// False when a cube's face stride is not known. Images that are not cubes keep end as it is.
bool AllFacesEnd(const ImagePlan &plan, unsigned level, unsigned &end)
{
    if (plan.faces <= 1u)
        return true;
    const unsigned stride = FaceStrideOf(plan, level);
    if (!stride)
        return false;
    end += stride * (plan.faces - 1u);
    return true;
}

// Notes what the plan's blocks belong to now (see ImagePlan::owner). header: the frame thread, after the game built
// the texture header for these blocks; the stream hook runs before that.
void SnapshotOwner(ImagePlan &plan, const ImageAsset *image, bool header)
{
    plan.owner = image;
    plan.ownerPixels = image->pixels;
    plan.ownerWidth = image->width;
    plan.ownerHeight = image->height;
    const StreamRecord *const record = image->streaming ? StreamRecordOf(image) : nullptr;
    plan.ownerTop = record ? record->top : nullptr;
    plan.ownerTopPages = record ? record->topPages : 0;
    plan.ownerPixelsPages = record ? record->pixelsPages : 0;
    plan.ownerHoleStart = record ? record->pixelsHoleStart : 0;
    plan.ownerHoleEnd = record ? record->pixelsHoleEnd : 0;
    plan.ownerHeader = header;
    plan.ownerBaseAddress = image->texture.Format.BaseAddress;
    plan.ownerMipAddress = image->texture.Format.MipAddress;
}

// True while the plan's blocks are still the image's blocks: the image's pixels pointer and size, its stream record's
// top block and page counts, and (when the plan was made from it) its texture header's addresses are what they were
// when the plan was made. Read again right before every band of texels is written, on whichever thread writes, so a
// block the game moved or gave to another image is not written. A plan without an owner (none) passes.
bool StillOwned(const ImagePlan &plan)
{
    const ImageAsset *const image = plan.owner;
    if (!image)
        return true;
    if (image->pixels != plan.ownerPixels || image->width != plan.ownerWidth || image->height != plan.ownerHeight)
        return false;
    if (image->streaming)
    {
        const StreamRecord *const record = StreamRecordOf(image);
        if (!record || record->top != plan.ownerTop || record->topPages != plan.ownerTopPages ||
            record->pixelsPages != plan.ownerPixelsPages || record->pixelsHoleStart != plan.ownerHoleStart ||
            record->pixelsHoleEnd != plan.ownerHoleEnd)
            return false;
    }
    return !plan.ownerHeader || (image->texture.Format.BaseAddress == plan.ownerBaseAddress &&
                                 image->texture.Format.MipAddress == plan.ownerMipAddress);
}

const char OWNER_LOST[] = "block moved/reassigned";
const char OUTSIDE_GAME_MEMORY[] = "outside the game's image memory";

// The image stream pool's memory: every range the game gives it (0x82408DC8(start, end), the pool's add-range,
// noted by PoolAddRange_Hook before the pool has it). The PMem block is only the first of them (PMem_Init,
// 0x82333150). The game lends the pool more later: 64 KB physical pages one at a time (0x823331F0, 0x82333248: 40
// of them, XPhysicalAlloc(0x10000, -1, 0, 0x20000404) each), the 5 MB block at 0x83780E70 (0x8231B278) and other
// spare blocks of its own (0x8231C110, 0x8231C688). Those pages lie outside the PMem block (seen: 512x512 body
// images streamed to top blocks at BFE34000-BFEBA000, the PMem block ending at BFC50000), and a check against the
// PMem block alone refused them, leaving that stream level stock. Adjacent ranges are merged; the table only grows
// (reset per launch), and a range the game takes back can hold no block of a watched image (StillOwned checks the
// image's record before every band).
const unsigned MAX_POOL_RANGES = 192;
struct PoolRange
{
    volatile unsigned start, end;
};
PoolRange g_poolRanges[MAX_POOL_RANGES];
volatile LONG g_poolRangeCount = 0, g_poolRangeLock = 0, g_poolRangesDropped = 0, g_poolRangeCalls = 0;
LONG g_poolRangesLogged = -1;
typedef void (*PoolAddRange_t)(unsigned, unsigned);
Detour PoolAddRange_Detour;
bool g_poolRangeHooked = false;
const unsigned PoolAddRangeCode[6] = {0x7D8802A6u, 0x9181FFF8u, 0xFBC1FFE8u, 0xFBE1FFF0u, 0x9421FF90u, 0x7C7F1B78u};

void NotePoolRange(unsigned start, unsigned end)
{
    if (end <= start)
        return;
    while (InterlockedCompareExchange(&g_poolRangeLock, 1, 0) != 0)
        ;
    const LONG count = g_poolRangeCount;
    bool merged = false;
    for (LONG i = 0; i < count && !merged; ++i)
    {
        PoolRange &r = g_poolRanges[i];
        if (start >= r.start && end <= r.end)
            merged = true; // already held
        else if (start == r.end)
        {
            r.end = end; // a reader sees the old end or the new one: both hold only pool memory
            merged = true;
        }
        else if (end == r.start)
        {
            r.start = start;
            merged = true;
        }
    }
    if (!merged)
    {
        if (count < static_cast<LONG>(MAX_POOL_RANGES))
        {
            g_poolRanges[count].start = start;
            g_poolRanges[count].end = end;
            __sync();
            InterlockedExchange(&g_poolRangeCount, count + 1);
        }
        else
            InterlockedIncrement(&g_poolRangesDropped);
    }
    __sync();
    InterlockedExchange(&g_poolRangeLock, 0);
}

void PoolAddRange_Hook(unsigned start, unsigned end)
{
    InterlockedIncrement(&g_poolRangeCalls);
    NotePoolRange(start, end);
    PoolAddRange_Detour.GetOriginal<PoolAddRange_t>()(start, end);
}

// Placed with the stream hook (constructor, before the title sets its pool up at PMem_Init).
void InstallPoolRangeHook()
{
    g_poolRangeHooked = false;
    void *const add = reinterpret_cast<void *>(0x82408DC8u);
    if (!MmIsAddressValid(add) || std::memcmp(add, PoolAddRangeCode, sizeof(PoolAddRangeCode)) != 0)
    {
        Log("image stream pool hook off: unexpected code at 82408DC8 (texels are written only into the PMem block)");
        return;
    }
    PoolAddRange_Detour = Detour(add, PoolAddRange_Hook);
    g_poolRangeHooked = PoolAddRange_Detour.Install();
}

// The game's image memory: the PMem block (TU24 0x82333150, at start: one physical block of 0x1B9E0000 bytes, its
// base kept at 0x8388D1B0 (the zone memory pool, size 0x1B7E0000), the script memory pool after it (its base at
// 0x8388CEB8 = base + 0x1B7E0000, 2 MB), the image stream pool given the whole block), and every other range the game
// gave the image stream pool (g_poolRanges). Every texture the game holds, loaded or streamed, lies in them. A texel
// write anywhere else (XAM, the system pool, CodXe) is refused: true only when [at, at + bytes) lies wholly inside
// one of them (the PMem block: and the two bases agree).
bool GameMemoryHolds(const void *at, unsigned bytes)
{
    // (the title's own data: mapped while the title runs; the refusal is logged by the write's caller)
    const unsigned b = *reinterpret_cast<const unsigned *>(0x8388D1B0u), a = reinterpret_cast<unsigned>(at);
    const unsigned BLOCK = 0x1B9E0000u;
    if (b && *reinterpret_cast<const unsigned *>(0x8388CEB8u) == b + 0x1B7E0000u && a >= b && bytes <= BLOCK &&
        a - b <= BLOCK - bytes)
        return true;
    const LONG count = g_poolRangeCount;
    for (LONG i = 0; i < count; ++i)
    {
        const unsigned start = g_poolRanges[i].start, end = g_poolRanges[i].end;
        if (a >= start && end > start && bytes <= end - start && a - start <= end - start - bytes)
            return true;
    }
    return false;
}

// Every level the texture and the file have (fileLevels: the file's levels from the loaded size on), the packed mip
// tail included, as far as each level's blocks lie in memory the game holds for it: the top level's block up to
// baseLimit, the smaller levels' block up to mipEnd and clear of the stream record's hole. The write stops at the
// first level that does not fit; note gives it with the numbers.
void PlanLevels(ImagePlan &plan, unsigned textureLevels, unsigned fileLevels)
{
    plan.textureLevels = textureLevels ? textureLevels : 1u;
    unsigned levels = plan.textureLevels < fileLevels ? plan.textureLevels : fileLevels;
    if (levels > 16u)
        levels = 16u;
    if (!levels)
        levels = 1u;
    strcpy_s(plan.note, sizeof(plan.note), levels < plan.textureLevels ? "the file has no more levels" : "all levels");
    for (unsigned level = 0; level < levels; ++level)
    {
        image::xenos_texture::LevelPlace place;
        unsigned first = 0, end = 0;
        if (!PlaceOf(plan, level, place) ||
            !image::xenos_texture::CalculateLevelSpan(plan.width, plan.height, level, plan.gpu, place, first, end) ||
            !AllFacesEnd(plan, level, end))
        {
            _snprintf_s(plan.note, sizeof(plan.note), _TRUNCATE, "level %u: no layout for format %u", level,
                        static_cast<unsigned>(plan.gpu));
            levels = level;
            break;
        }
        unsigned char *const block = place.inMips ? plan.mips : plan.base;
        const unsigned limit = place.inMips ? plan.mipEnd : plan.baseLimit;
        const bool inHole = place.inMips && first < plan.holeEnd && end > plan.holeStart;
        if (!block || end > limit || inHole || !MmIsAddressValid(block + first) || !MmIsAddressValid(block + end - 1u))
        {
            _snprintf_s(plan.note, sizeof(plan.note), _TRUNCATE,
                        "level %u not written: bytes %u-%u of the %s block at %08X, held %u, hole %u-%u", level, first,
                        end, place.inMips ? "mips" : "top", reinterpret_cast<unsigned>(block), limit,
                        place.inMips ? plan.holeStart : 0u, place.inMips ? plan.holeEnd : 0u);
            levels = level;
            break;
        }
    }
    plan.levels = levels;
}

// Where the loaded texture's levels are (plan.gpu, width and height are set): null, or why not. wait as PlanImage.
const char *ImagePlaces(const ImageAsset *image, const D3DBaseTexture &texture, const StreamRecord *record,
                        ImagePlan &plan, bool &wait)
{
    const unsigned headerWidth = static_cast<unsigned>(texture.Format.Size.TwoD.Width) + 1u;
    const unsigned headerHeight = static_cast<unsigned>(texture.Format.Size.TwoD.Height) + 1u;
    if (image->streaming)
    {
        wait = true;
        unsigned char *const headerBase =
            reinterpret_cast<unsigned char *>(static_cast<unsigned>(texture.Format.BaseAddress) << 12u);
        unsigned char *const headerMips =
            reinterpret_cast<unsigned char *>(static_cast<unsigned>(texture.Format.MipAddress) << 12u);
        if (headerWidth != plan.width || headerHeight != plan.height)
            return "the texture header is not set up for this stream level yet";
        const unsigned pixelsPages = record->pixelsHoleStart && record->pixelsHoleStart < record->pixelsPages
                                         ? record->pixelsHoleStart
                                         : record->pixelsPages;
        const unsigned pixelsBytes = pixelsPages << 12u;
        if (record->top)
        {
            if (!HeaderIs(headerBase, record->top) ||
                (texture.Format.MaxMipLevel && !HeaderIs(headerMips, image->pixels)))
                return "the texture header is not set up for this stream level yet";
            plan.base = record->top;
            plan.baseLimit = static_cast<unsigned>(record->topPages) << 12u;
            plan.mips = image->pixels;
            SetMipBlock(plan, record, 0u);
        }
        else
        {
            if (!HeaderIs(headerBase, image->pixels) ||
                (headerMips &&
                 (headerMips <= headerBase || static_cast<unsigned>(headerMips - headerBase) > pixelsBytes)))
                return "the texture header is not set up for this stream level yet";
            plan.base = image->pixels;
            plan.mips = headerMips ? image->pixels + (headerMips - headerBase) : nullptr;
            plan.baseLimit = headerMips ? static_cast<unsigned>(headerMips - headerBase) : pixelsBytes;
            if (headerMips)
                SetMipBlock(plan, record, static_cast<unsigned>(headerMips - headerBase));
            else
                NoMipBlock(plan, 0u);
        }
        wait = false;
        if (!plan.baseLimit)
            return "the game's stream record gives the texture no memory";
    }
    else
    {
        // The texture the game set up must hold the size the image says is loaded (the write follows that size).
        if (headerWidth < plan.width || headerHeight < plan.height)
            return "the loaded texture is smaller than the image says";
        plan.base = image::xenos_texture::GetTextureBase(&texture, image->pixels);
        // (a cube's smaller levels follow the six faces of its top level)
        plan.mips =
            image::xenos_texture::GetTextureMipBase(&texture, plan.base, plan.width, plan.height, plan.gpu, plan.faces);
        // A texture whose top level is in the packed tail has no mip address: its levels share the top level's tile.
        if (!texture.Format.MipAddress && texture.Format.PackedMips &&
            !image::xenos_texture::GetMipTailBaseLevel(plan.width, plan.height))
            plan.mips = nullptr;
        // The texture memory the game gave it (cardMemory), the top level's block first, the smaller levels after it.
        const unsigned card = image->cardMemory > 0 ? static_cast<unsigned>(image->cardMemory) : ~0u;
        const unsigned baseSize =
            image::xenos_texture::CalculateBaseSize(&texture, plan.width, plan.height, plan.faces);
        plan.baseLimit = card;
        NoMipBlock(plan, card == ~0u ? ~0u : (card > baseSize ? card - baseSize : 0u));
    }
    return nullptr;
}

// A write that stops before the texture's last level, or does not start: the level and the numbers (PlanLevels).
void LogPlanNote(const ImageOverride &o, const ImagePlan &plan)
{
    PlacesLog("image %s %ux%u: levels %u of %u: %s", o.name, plan.width, plan.height, plan.levels, plan.textureLevels,
              plan.note);
}

// ---- Cube maps (skies, reflection probes). A cube image takes a cube .dds: DDSCAPS2_CUBEMAP with all six faces, in
// the order +X -X +Y -Y +Z -Z, each face with its levels, the same size, format and levels as for a 2D image. The
// console keeps a cube as six faces per level (OpenAssetTools' XenosTexture VisitLevels, D_CUBE; the layout of the
// mod.ff sky that replaced Dome's on the console): the top level's six faces one tiled slice apart at the base
// address, then each smaller level's six faces at the mip address, the packed tail's levels in the tail base level's
// six slices. Face n of the file goes to slice n.
//
// Why a cube image cannot take this file (null: it can). A 2D file is never written into a cube.
const char *CubeFileRefusal(const ImageOverride &o)
{
    if (o.info.faces == 6u)
        return nullptr;
    return o.info.cube ? "a cube image, and the .dds cube does not have all six faces"
                       : "a cube image, and the file is not a cube .dds (six faces)";
}

// The file holds six whole faces of its levels; fileFaceBytes is set (one face's levels).
bool CubeFileFits(const ImageOverride &o, ImagePlan &plan)
{
    plan.fileFaceBytes =
        image::xenos_texture::CalculateLinearChainSize(o.info.width, o.info.height, o.info.mipCount, plan.gpu);
    return plan.fileFaceBytes && 128ull + 6ull * plan.fileFaceBytes <= o.size;
}

// The checks of a cube's layout before its levels are planned (plan: gpu, size, places and packed are set).
const char *CubeLayoutRefusal(const ImageOverride &o, const D3DBaseTexture &texture, ImagePlan &plan,
                              unsigned textureLevels)
{
    // A cube of 16 texels or less on a side keeps its smaller levels in one packed tail of its own, a layout not
    // known for cubes here; one level of that size is fine.
    if (textureLevels > 1u && plan.packed && !image::xenos_texture::GetMipTailBaseLevel(plan.width, plan.height))
        return "a cube image of 16 texels or less on a side with more than one level (not supported)";
    if (!CubeFileFits(o, plan))
        return "a cube image, and the .dds is shorter than six faces of its levels";
    if (!plan.streamed)
    {
        // The image's pixels and the cube's smaller levels where the texture header has them (a streamed image's
        // header is compared in ImagePlaces).
        if (texture.Format.BaseAddress &&
            !HeaderIs(reinterpret_cast<unsigned char *>(static_cast<unsigned>(texture.Format.BaseAddress) << 12u),
                      plan.base))
            return "a cube image whose texture header does not start at its pixels";
        if (plan.mips && texture.Format.MipAddress &&
            !HeaderIs(reinterpret_cast<unsigned char *>(static_cast<unsigned>(texture.Format.MipAddress) << 12u),
                      plan.mips))
            return "a cube image whose smaller levels are not after the six faces of its top level";
    }
    return nullptr;
}

// The checks before a file is written into a loaded image: null with the plan, or why not. wait is set when the
// reason is that the game has not finished this stream level (see above): not a refusal, the caller looks again on
// the next frame.
const char *PlanImage(const ImageAsset *image, const ImageOverride &o, ImagePlan &plan, bool &wait)
{
    wait = false;
    // The render side rebuilds a streamed image's header while this thread reads it; one copy is checked and used.
    D3DBaseTexture texture;
    std::memcpy(&texture, &image->texture, sizeof(texture));
    const bool streamed = image->streaming != 0;
    const StreamRecord *const record = StreamRecordOf(image);
    plan.streamed = streamed;
    plan.fileLevel = 0;
    plan.fileStart = 128;
    plan.gpu = static_cast<GPUTEXTUREFORMAT>(streamed ? image->format & 0x3F : texture.Format.DataFormat);
    plan.faces = 1;
    plan.fileFaceBytes = 0;
    // A cube map (a sky): the image says so (streamed: its map type, as its header is built later; else its header).
    const bool cube = streamed ? image->mapType == MAPTYPE_CUBE : texture.Format.Dimension == GPUDIMENSION_CUBEMAP;
    if (cube)
    {
        const char *const file = CubeFileRefusal(o);
        if (file)
            return file;
        plan.faces = 6;
    }
    if (streamed)
    {
        if (!record)
            return "a streamed image, and this game's stream records are not the ones this build knows";
        if (!cube && image->mapType != MAPTYPE_2D)
            return "not a 2D image";
        wait = true;
        if (!image->pixels)
            return "no stream level is loaded";
        if (static_cast<GPUDIMENSION>(texture.Format.Dimension) != (cube ? GPUDIMENSION_CUBEMAP : GPUDIMENSION_2D) ||
            static_cast<GPUTEXTUREFORMAT>(texture.Format.DataFormat) != plan.gpu)
            return "the texture header is not set up for this stream level yet";
        wait = false;
    }
    else if (!cube && texture.Format.Dimension != GPUDIMENSION_2D)
        return "not a 2D image";
    GPUTEXTUREFORMAT wanted;
    if (!GpuFormat(o.info.format, wanted) || wanted != plan.gpu)
        return "format differs from the loaded image";
    plan.width = image->width;
    plan.height = image->height;
    if (!plan.width || !plan.height)
        return "the loaded image has no size";
    const char *const places = ImagePlaces(image, texture, record, plan, wait);
    if (places)
        return places;
    SnapshotOwner(plan, image, true);
    // The copy of the header the plan was made from: the addresses compared later are the ones checked above.
    plan.ownerBaseAddress = texture.Format.BaseAddress;
    plan.ownerMipAddress = texture.Format.MipAddress;
    if (!FileLevelFor(o, plan.width, plan.height, plan.gpu, plan.fileLevel, plan.fileStart))
        return "no level of the file has the loaded image's size";
    plan.pitch = texture.Format.Pitch;
    plan.endian = texture.Format.Endian;
    if (!plan.base || !MmIsAddressValid(plan.base))
        return "no texture memory";
    plan.packed = texture.Format.PackedMips != 0;
    if (cube)
    {
        const char *const layout = CubeLayoutRefusal(o, texture, plan,
                                                     streamed ? static_cast<unsigned>(image->levelCount)
                                                              : image::xenos_texture::GetTextureLevelCount(&texture));
        if (layout)
            return layout;
    }
    PlanLevels(plan,
               streamed ? static_cast<unsigned>(image->levelCount) : image::xenos_texture::GetTextureLevelCount(&texture),
               o.info.mipCount - plan.fileLevel);
    if (!plan.levels)
    {
        LogPlanNote(o, plan);
        return "the top level does not fit the memory the game holds (numbers in the line before)";
    }
    plan.baseBytes = image::xenos_texture::CalculateTiledLevelSize(plan.width, plan.height, 0, plan.gpu, plan.pitch);
    return nullptr;
}

// A few words of the written top level, spread over it: the frame thread compares them every frame for a streamed
// image, so a level the game loads again into the same memory, or a block it moves over the written one, is written
// again. 0 when the memory is not readable.
unsigned ImageSignature(const unsigned char *at, unsigned bytes, unsigned samples)
{
    if (!at || bytes < 4u)
        return 0;
    unsigned signature = 0x9E3779B9u;
    const unsigned step = bytes / samples;
    for (unsigned i = 0; i < samples; ++i)
    {
        const unsigned char *const word = at + ((step * i) & ~3u);
        if (!MmIsAddressValid(const_cast<unsigned char *>(word)))
            return 0;
        signature = ((signature << 5u) | (signature >> 27u)) ^ *reinterpret_cast<const unsigned *>(word);
    }
    return signature ? signature : 1u;
}

// The texels compared: of a streamed image eight places of its top level and four of the next one (the game makes
// the smaller levels of a new stream level from the blocks it had loaded), of any other image its first word.
unsigned MarkSignature(const ImageOverride &o)
{
    unsigned signature = ImageSignature(o.appliedAt, o.appliedBytes, o.appliedSamples);
    if (o.appliedMipAt)
        signature ^= ImageSignature(o.appliedMipAt, o.appliedMipBytes, 4u) << 1u;
    if (o.appliedTailAt)
        signature ^= ImageSignature(o.appliedTailAt, o.appliedTailBytes, 4u) << 2u;
    return signature;
}

// What the file was written into or refused for, so the image is left until that changes.
void MarkImage(ImageOverride &o, const ImageKey &key, const unsigned char *at, unsigned bytes,
               const unsigned char *mipAt, unsigned mipBytes, bool streamed, bool refused)
{
    o.applied = key.image;
    o.appliedPixels = key.pixels;
    o.appliedTop = key.top;
    o.appliedWidth = key.width;
    o.appliedHeight = key.height;
    o.appliedRefused = refused;
    o.appliedAt = at;
    o.appliedBytes = bytes;
    o.appliedMipAt = streamed ? mipAt : nullptr;
    o.appliedMipBytes = mipBytes;
    o.appliedSamples = streamed ? 8u : 1u;
    o.appliedTailAt = nullptr;
    o.appliedTailBytes = 0;
    o.appliedSignature = MarkSignature(o);
    if (refused)
        ++o.statRefusals;
}

void MarkRefused(ImageOverride &o, const ImageAsset *image)
{
    const ImageKey key = KeyOf(image);
    // A refusal of an image that is not streamed is kept until its first word changes, as a write is.
    MarkImage(o, key, image->streaming ? nullptr : key.top, 4u, nullptr, 0u, image->streaming != 0, true);
}

bool ImageMarked(const ImageOverride &o, const ImageKey &key)
{
    if (key.image != o.applied || key.pixels != o.appliedPixels || key.top != o.appliedTop ||
        key.width != o.appliedWidth || key.height != o.appliedHeight)
        return false;
    return !o.appliedAt || MarkSignature(o) == o.appliedSignature;
}

// One log line per image and loaded size: true when this result (refusal null: written) has not been logged for this
// loaded image at this size. The game can load a streamed image's level again; a write or refusal at a size already
// logged is counted, and the next line for the image gives that count (earlier).
bool ImageLogDue(ImageOverride &o, const ImageAsset *image, const char *refusal, unsigned &earlier)
{
    earlier = o.unlogged;
    if (o.logged == image && o.loggedWidth == image->width && o.loggedHeight == image->height &&
        o.loggedRefusal == refusal)
    {
        ++o.unlogged;
        return false;
    }
    // A streamed image: one line per size (the summary counts the rest), unless diagnostics are on.
    unsigned bit = 0;
    while (bit < 15u && (2u << bit) <= image->width)
        ++bit;
    if (image->streaming && (o.writeLogged & (1u << bit)) && !DevToolsDiagnostics())
    {
        ++o.unlogged;
        return false;
    }
    o.writeLogged = static_cast<unsigned short>(o.writeLogged | (1u << bit));
    o.logged = image;
    o.loggedWidth = image->width;
    o.loggedHeight = image->height;
    o.loggedRefusal = refusal;
    o.unlogged = 0;
    return true;
}

void LogImageRefused(ImageOverride &o, const ImageAsset *image, const char *refusal, const char *when)
{
    unsigned earlier = 0;
    if (ImageLogDue(o, image, refusal, earlier))
        (image->streaming ? StreamLog : Log)(
            "image %s refused%s: %s (loaded %ux%u, file %ux%u with %u levels; %u repeats not logged)", o.name, when,
            refusal, static_cast<unsigned>(image->width), static_cast<unsigned>(image->height),
            static_cast<unsigned>(o.info.width), static_cast<unsigned>(o.info.height),
            static_cast<unsigned>(o.info.mipCount), earlier);
}

// A file is written into a texture a few rows of blocks at a time: they are copied into a 16 KB buffer (from the image
// cache, else read from the file) and tiled to their place in the texture's memory. The only memory taken for images
// is the image cache (title memory, OverridesImageCacheFill); there is no worker thread. (A block taken by the
// module's constructor comes out of the system pool, which the
// dashboard and Xbox Live sign-in share; one taken on a game thread comes out of the title pool, where the game
// leaves well under 1 MB.)
unsigned char g_band[16384];       // the frame thread's rows
unsigned char g_streamBand[16384]; // the rows of the thread inside the stream hook (one at a time)
const char LARGER[] = "larger than the memory the game holds for this level";

// Tiles the plan's levels from the open file (at the first level's data) into the texture, from <level>, <row> on;
// both are moved on, level == WriteSteps(p) when all is written. budget: file bytes this call may read before it
// returns (the frame thread writes a streamed image over several frames). Each level goes to its place (PlaceOf):
// the top level, the levels above the packed mip tail, and the tail's levels at their offsets in it; PlanLevels has
// checked that each lies in memory the game holds. A cube map is written face by face, in the file's order: level
// then counts on through the faces (face level / p.levels, that face's level level % p.levels), and each face's
// levels go to that face's slices. Null, or the error; rows written before an error stay.
unsigned WriteSteps(const ImagePlan &p)
{
    return p.levels * (p.faces > 1u ? p.faces : 1u);
}

unsigned char BlockHash(const unsigned char *bytes, unsigned size)
{
    unsigned h = 2166136261u;
    for (unsigned i = 0; i < size; ++i)
        h = (h ^ bytes[i]) * 16777619u;
    return static_cast<unsigned char>(h ^ (h >> 8) ^ (h >> 16) ^ (h >> 24));
}

// Where a write takes the file's bytes from: the image cache (data: the whole file) or the open file. The stream hook
// and the frame thread read the hard drive only for a file the cache does not hold: in a match the game's own
// streaming keeps the drive busy, and single 16 KB reads took up to 160 ms there in console tests, on the stream thread
// inside the hook or on the frame thread.
struct ImageSource
{
    HANDLE file;               // INVALID_HANDLE_VALUE when the bytes come from the cache (or nothing is open)
    const unsigned char *data; // the file's bytes in the image cache, or null
    unsigned size, at;         // the cached file's size and the read position in it
};

void CloseSource(ImageSource &s)
{
    if (!s.data && s.file && s.file != INVALID_HANDLE_VALUE)
        CloseHandle(s.file);
    s.file = INVALID_HANDLE_VALUE;
    s.data = nullptr;
}

bool SeekSource(ImageSource &s, unsigned offset)
{
    if (s.data)
    {
        if (offset > s.size)
            return false;
        s.at = offset;
        return true;
    }
    return SetFilePointer(s.file, static_cast<LONG>(offset), nullptr, FILE_BEGIN) == offset;
}

bool SkipSource(ImageSource &s, unsigned bytes)
{
    if (s.data)
        return bytes <= s.size - s.at && SeekSource(s, s.at + bytes);
    return SetFilePointer(s.file, static_cast<LONG>(bytes), nullptr, FILE_CURRENT) != INVALID_SET_FILE_POINTER;
}

// bytes into out: a copy from the cache (timed as COST_CACHE), or a read of the file (timed as readCost).
bool ReadSource(ImageSource &s, unsigned char *out, unsigned bytes, unsigned readCost)
{
    const LONGLONG start = CostNow();
    if (s.data)
    {
        const bool fits = s.at <= s.size && bytes <= s.size - s.at;
        if (fits)
        {
            std::memcpy(out, s.data + s.at, bytes);
            s.at += bytes;
        }
        CostAdd(COST_CACHE, start);
        return fits;
    }
    DWORD read = 0;
    const bool ok = ReadFile(s.file, out, bytes, &read, nullptr) && read == bytes;
    CostAdd(readCost, start);
    return ok;
}

const char *TileFromFile(ImageSource &src, const ImagePlan &p, unsigned char *band, unsigned bandBytes,
                         unsigned &level, unsigned &row, unsigned budget, ImageOverride *hashes, unsigned readCost)
{
    const image::xenos_texture::TextureFormatInfo *const info = image::xenos_texture::GetTextureFormatInfo(p.gpu);
    const unsigned faces = p.faces > 1u ? p.faces : 1u;
    unsigned used = 0;
    while (level < p.levels * faces && level < 16u * faces)
    {
        const unsigned face = level / p.levels, faceLevel = level % p.levels;
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(p.width, faceLevel, p.gpu);
        const unsigned linear = image::xenos_texture::CalculateLinearLevelSize(p.width, p.height, faceLevel, p.gpu);
        image::xenos_texture::LevelPlace place;
        if (!rowPitch || !linear || linear % rowPitch || rowPitch > bandBytes || !PlaceOf(p, faceLevel, place))
            return "level layout";
        if (face)
        {
            // A cube's next face: its slice of this level, and its levels in the file (the face's first level here).
            place.offset += face * FaceStrideOf(p, faceLevel);
            const unsigned at = p.fileStart + face * p.fileFaceBytes;
            if (!faceLevel && !row && !SeekSource(src, at))
                return "file not readable";
        }
        unsigned char *const destination = place.inMips ? p.mips : p.base;
        const unsigned limit = place.inMips ? p.mipEnd : p.baseLimit;
        if (!destination)
            return LARGER;
        const unsigned rows = linear / rowPitch, rowsPerRead = bandBytes / rowPitch;
        while (row < rows)
        {
            if (used >= budget)
                return nullptr;
            if (!g_imagesLive)
                return "stopped";
            const unsigned count = rows - row < rowsPerRead ? rows - row : rowsPerRead;
            if (!ReadSource(src, band, count * rowPitch, readCost))
                return "mip data missing";
            image::xenos_texture::ApplyGpuEndian(band, count * rowPitch, static_cast<GPUENDIAN>(p.endian));
            const unsigned fileLevel = p.fileLevel + faceLevel;
            // (a cube: the first face's blocks, the ones CheckAgainstFile compares)
            if (hashes && info && !face && fileLevel < sizeof(hashes->fileHashFirst))
            {
                const unsigned bpb = info->bytesPerBlock;
                if (row == 0)
                    hashes->fileHashFirst[fileLevel] = BlockHash(band, bpb);
                if (row + count == rows)
                {
                    hashes->fileHashLast[fileLevel] = BlockHash(band + (count - 1u) * rowPitch + rowPitch - bpb, bpb);
                    hashes->fileHashKnown = static_cast<unsigned short>(hashes->fileHashKnown | (1u << fileLevel));
                }
            }
            // Right before the band is written: the blocks must still be the image's, and the whole block the band
            // goes into must lie in the game's own block of memory (GameMemoryHolds).
            if (!StillOwned(p))
                return OWNER_LOST;
            if (!GameMemoryHolds(destination, limit))
                return OUTSIDE_GAME_MEMORY;
            if (!image::xenos_texture::TileLevelRows(p.width, p.height, faceLevel, p.gpu, place, destination, limit,
                                                     band, count * rowPitch, rowPitch, row, count))
                return LARGER;
            row += count;
            used += count * rowPitch;
        }
        ++level;
        row = 0;
    }
    return nullptr;
}

// The file's bytes at the plan's first level: from the image cache when it holds the file (nothing is opened), else
// the file opened (the open timed as readCost). False when neither works.
bool OpenAtLevel(const ImageOverride &o, const ImagePlan &plan, ImageSource &s, unsigned readCost)
{
    s.file = INVALID_HANDLE_VALUE;
    s.data = o.cache;
    s.size = o.size;
    s.at = 0;
    if (s.data)
        return SeekSource(s, plan.fileStart);
    const LONGLONG openStart = CostNow();
    char path[PATH_CAPACITY];
    s.file = CreateFileA(PathOf(o, path), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                         nullptr);
    const bool ok = s.file != INVALID_HANDLE_VALUE && SeekSource(s, plan.fileStart);
    CostAdd(readCost, openStart);
    if (!ok)
        CloseSource(s);
    return ok;
}

// Once per image and loaded size (frame thread): where the plan puts the levels, the packed mip tail and the memory
// around it (bytes from the smaller levels' start), and how far the write goes. Lines of their own, at most 160.
void LogPlaces(ImageOverride &o, const ImagePlan &p)
{
    unsigned bit = 0;
    while (bit < 31u && (2u << bit) <= p.width)
        ++bit;
    if (o.placesLogged & (1u << bit))
        return;
    o.placesLogged = static_cast<unsigned short>(o.placesLogged | (1u << bit));
    const unsigned tail = p.packed ? image::xenos_texture::GetMipTailBaseLevel(p.width, p.height) : 16u;
    image::xenos_texture::LevelPlace place = {};
    unsigned first = 0, end = 0;
    if (tail < p.textureLevels && PlaceOf(p, tail, place))
        image::xenos_texture::CalculateLevelSpan(p.width, p.height, tail, p.gpu, place, first, end);
    unsigned char *const tailBlock = place.inMips ? p.mips : p.base;
    PlacesLog("image %s %ux%u: levels %u of %u (%s); tail level %u at %08X +%u (%s), top %08X held %u, mips %08X held "
              "%u, hole %u-%u (record pages %u hole %u-%u top %u)",
              o.name, p.width, p.height, p.levels, p.textureLevels, p.note, tail,
              reinterpret_cast<unsigned>(tailBlock) + place.offset, end, place.inMips ? "mips" : "top",
              reinterpret_cast<unsigned>(p.base), p.baseLimit, reinterpret_cast<unsigned>(p.mips), p.mipEnd,
              p.holeStart, p.holeEnd, static_cast<unsigned>(p.recordPages), static_cast<unsigned>(p.recordHoleStart),
              static_cast<unsigned>(p.recordHoleEnd), static_cast<unsigned>(p.recordTopPages));
}

// Writes the plan's levels in one go, from level first on (0: all). Null, or the error.
const char *WriteWhole(ImageOverride &o, const ImagePlan &plan, unsigned char *band, unsigned bandBytes,
                       unsigned readCost, unsigned first = 0)
{
    ImageSource source;
    if (!OpenAtLevel(o, plan, source, readCost))
        return "file not readable";
    unsigned skip = 0;
    for (unsigned level = 0; level < first && level < 16u; ++level)
        skip += image::xenos_texture::CalculateLinearLevelSize(plan.width, plan.height, level, plan.gpu);
    if (skip && !SkipSource(source, skip))
    {
        CloseSource(source);
        return "file not readable";
    }
    unsigned level = first, row = 0;
    const char *const error = TileFromFile(source, plan, band, bandBytes, level, row, ~0u, &o, readCost);
    CloseSource(source);
    return error;
}

// The written levels compared with the file, two blocks of each (its first and its last), the packed mip tail's levels
// too: the level that differs (frame thread), or p.levels when all hold the file. at: where it differs. Compared with
// the hashes taken from the file's bytes when they were written (fileHashFirst, fileHashLast): no file is opened on
// the frame thread. A level whose hashes are not known yet is not compared.
unsigned CheckAgainstFile(const ImageOverride &o, const ImagePlan &p, unsigned &at)
{
    const CostScope cost(COST_CHECK);
    at = 0;
    const image::xenos_texture::TextureFormatInfo *const info = image::xenos_texture::GetTextureFormatInfo(p.gpu);
    if (!info || info->bytesPerBlock > 16u)
        return p.levels;
    for (unsigned level = 0; level < p.levels; ++level)
    {
        const unsigned fileLevel = p.fileLevel + level;
        if (fileLevel >= sizeof(o.fileHashFirst) || !(o.fileHashKnown & (1u << fileLevel)))
            continue;
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(p.width, level, p.gpu);
        const unsigned linear = image::xenos_texture::CalculateLinearLevelSize(p.width, p.height, level, p.gpu);
        image::xenos_texture::LevelPlace place;
        if (!rowPitch || !linear || !PlaceOf(p, level, place))
            break;
        const unsigned columns = rowPitch / info->bytesPerBlock, rows = linear / rowPitch;
        unsigned char *const block = place.inMips ? p.mips : p.base;
        for (unsigned sample = 0; sample < 2u && block; ++sample)
        {
            const unsigned x = sample ? columns - 1u : 0u, y = sample ? rows - 1u : 0u;
            unsigned char *const memory = block + image::xenos_texture::LevelBlockOffset(place, p.gpu, x, y);
            const unsigned char expected = sample ? o.fileHashLast[fileLevel] : o.fileHashFirst[fileLevel];
            if (!MmIsAddressValid(memory) || BlockHash(memory, info->bytesPerBlock) != expected)
            {
                at = reinterpret_cast<unsigned>(memory);
                return level;
            }
        }
    }
    return p.levels;
}

// The image is marked as holding the file: the texels compared later lie in the top level, the next one and the
// packed mip tail.
void MarkWritten(ImageOverride &o, const ImageKey &key, const ImagePlan &p)
{
    const unsigned top = image::xenos_texture::CalculateTiledLevelSize(p.width, p.height, 0, p.gpu, p.pitch);
    const unsigned next =
        p.levels > 1 ? image::xenos_texture::CalculateTiledLevelSize(p.width, p.height, 1, p.gpu, p.pitch) : 0u;
    MarkImage(o, key, p.base, top < p.baseLimit ? top : p.baseLimit, p.levels > 1 && p.mips ? p.mips : nullptr,
              next < p.mipLimit ? next : p.mipLimit, p.streamed, false);
    const unsigned tail = p.packed ? image::xenos_texture::GetMipTailBaseLevel(p.width, p.height) : 16u;
    image::xenos_texture::LevelPlace place;
    unsigned first = 0, end = 0;
    if (p.streamed && tail && tail < p.levels && PlaceOf(p, tail, place) &&
        image::xenos_texture::CalculateLevelSpan(p.width, p.height, tail, p.gpu, place, first, end) && end > first)
    {
        o.appliedTailAt = (place.inMips ? p.mips : p.base) + first;
        o.appliedTailBytes = end - first;
        o.appliedSignature = MarkSignature(o);
    }
    o.statLevels = static_cast<unsigned char>(p.levels);
    o.statTextureLevels = static_cast<unsigned char>(p.textureLevels);
    o.statWidth = static_cast<unsigned short>(p.width);
    o.statHeight = static_cast<unsigned short>(p.height);
}

// The "replaced" lines of a cube map say so ("cube of 6 faces, 1024x1024 ..."); other images' lines are unchanged.
const char *CubeWords(const ImagePlan &plan)
{
    return plan.faces > 1u ? "cube of 6 faces, " : "";
}

// An image that is not streamed, written on the frame thread in one go: as it registers
// (OverridesApplyPendingImages), or in the periodic pass when it was loaded another way. Null, or why not.
const char *ReplaceImage(const ImageAsset *image, ImageOverride &o)
{
    ImagePlan plan;
    bool wait = false;
    const char *refused = PlanImage(image, o, plan, wait);
    if (!refused)
    {
        const CostScope cost(COST_FRAME_WRITE);
        refused = WriteWhole(o, plan, g_band, sizeof(g_band), COST_FRAME_FILE);
    }
    if (refused)
        return refused;
    MarkWritten(o, KeyOf(image), plan);
    ++o.statWrites;
    LogPlaces(o, plan);
    unsigned at = 0;
    const unsigned differs = CheckAgainstFile(o, plan, at);
    if (differs < plan.levels)
    {
        ++o.statChecksFailed;
        PlacesLog("image %s %ux%u: level %u differs from the file right after the write (at %08X)", o.name, plan.width,
                  plan.height, differs, at);
    }
    unsigned earlier = 0;
    if (ImageLogDue(o, image, nullptr, earlier))
        Log("image %s replaced: %s%ux%u format %u levels %u of %u (file level %u of %ux%u; %u repeats not logged)",
            o.name, CubeWords(plan), plan.width, plan.height, static_cast<unsigned>(plan.gpu), plan.levels,
            plan.textureLevels, plan.fileLevel, static_cast<unsigned>(o.info.width),
            static_cast<unsigned>(o.info.height), earlier);
    return nullptr;
}

// The same texture as at the last write, with other texels (the game filled the memory again): written again, at
// most 8 times in 10 s. False when that bound is reached (the image is then left, and it is logged).
bool RewriteAllowed(ImageOverride &o, const ImageAsset *image, const ImageKey &key, bool &again)
{
    again = key.image == o.applied && key.pixels == o.appliedPixels && key.top == o.appliedTop &&
            key.width == o.appliedWidth && key.height == o.appliedHeight;
    if (!again)
        return true;
    if (GetTickCount() - o.rewriteTick > 10000u)
        o.rewrites = 0;
    if (o.rewrites >= 8u)
    {
        MarkRefused(o, image);
        LogImageRefused(o, image, "the game overwrote the written texture 8 times in 10 s; left as the game has it",
                        "");
        return false;
    }
    ++o.rewrites;
    o.rewriteTick = GetTickCount();
    return true;
}

// Periodic pass, an image that is not streamed: written when the file is not in it (not written yet, or loaded
// again). A refusal is logged and kept until the image changes.
void ServiceImage(ImageOverride &o, const ImageAsset *image)
{
    const ImageKey key = KeyOf(image);
    bool again = false;
    if (ImageMarked(o, key) || !RewriteAllowed(o, image, key, again))
        return;
    const char *const refused = ReplaceImage(image, o);
    if (refused == OWNER_LOST)
    {
        InterlockedIncrement(&o.ownerLost); // the image changed while written: looked at again on the next pass
        return;
    }
    if (refused)
    {
        MarkRefused(o, image); // refused once per loaded image and size
        LogImageRefused(o, image, refused, "");
    }
}

// ---- Streamed images.
// The texture the game is about to set up, from the image and its stream record alone (the header is built later):
// top level at the record's block, or at the pixels pointer with the smaller levels after it. As PlanImage's, for
// the stream hook. False when it cannot be written.
// A streamed cube map (a sky) is written here only as TU24 streams every stock one: one part of one level, the six
// faces one after the other at the pixels pointer (no block of its own for the top level). Any other streamed cube is
// written by the frame thread once the game has set its header up.
bool PlanFromRecord(const ImageAsset *image, const ImageOverride &o, ImagePlan &plan)
{
    const StreamRecord *const record = StreamRecordOf(image);
    const bool cube = image->mapType == MAPTYPE_CUBE;
    if (!record || (image->mapType != MAPTYPE_2D && !cube) || !image->pixels || !image->width || !image->height)
        return false;
    plan.faces = 1;
    plan.fileFaceBytes = 0;
    if (cube)
    {
        if (o.info.faces != 6u || image->levelCount != 1 || record->top || image->width <= 16 || image->height <= 16)
            return false;
        plan.faces = 6;
    }
    plan.streamed = true;
    plan.gpu = static_cast<GPUTEXTUREFORMAT>(image->format & 0x3F);
    plan.endian = (static_cast<unsigned>(image->format) >> 6u) & 3u; // the byte order the header will get
    plan.width = image->width;
    plan.height = image->height;
    plan.pitch = 0; // the game sets the header up with the default pitch
    plan.fileLevel = 0;
    plan.fileStart = 128;
    GPUTEXTUREFORMAT wanted;
    if (!GpuFormat(o.info.format, wanted) || wanted != plan.gpu ||
        !FileLevelFor(o, plan.width, plan.height, plan.gpu, plan.fileLevel, plan.fileStart))
        return false;
    if (cube && !CubeFileFits(o, plan))
        return false;
    // The header gets the image's level count and a packed mip tail (0x82409B28).
    plan.packed = image->levelCount > 1;
    plan.baseBytes = image::xenos_texture::CalculateTiledLevelSize(plan.width, plan.height, 0, plan.gpu, 0u);
    const unsigned pixelsPages = record->pixelsHoleStart && record->pixelsHoleStart < record->pixelsPages
                                     ? record->pixelsHoleStart
                                     : record->pixelsPages;
    const unsigned pixelsBytes = pixelsPages << 12u; // up to the hole
    if (record->top)
    {
        plan.base = record->top;
        plan.baseLimit = static_cast<unsigned>(record->topPages) << 12u;
        plan.mips = image->pixels;
        SetMipBlock(plan, record, 0u);
    }
    else if (image->levelCount > 1 && image::xenos_texture::GetMipTailBaseLevel(plan.width, plan.height) &&
             pixelsBytes > plan.baseBytes)
    {
        plan.base = image->pixels;
        plan.mips = image->pixels + plan.baseBytes;
        plan.baseLimit = plan.baseBytes;
        SetMipBlock(plan, record, plan.baseBytes);
    }
    else
    {
        // One level, or a top level in the packed tail (16 texels or less on a side): every level in the one block.
        plan.base = image->pixels;
        plan.mips = nullptr;
        plan.baseLimit = pixelsBytes;
        NoMipBlock(plan, 0u);
    }
    if (!plan.baseLimit || !MmIsAddressValid(plan.base))
        return false;
    SnapshotOwner(plan, image, false);
    PlanLevels(plan, image->levelCount, o.info.mipCount - plan.fileLevel);
    return plan.levels != 0;
}

// The game shows a changed stream level only after a flush of its stream state: 0x8240A430, called by the thread
// that changed it (the stream worker after it read a part, the loader, the pool when it moves blocks), posts the
// request and the render side then builds the texture headers (0x82409B28). It is the only place that posts it.
// The hook runs first, on that same thread, with the new blocks already filled and recorded and no header built
// yet: the file's texels are written there, so the first frame that shows a new stream level shows the file.
// When a part was read (a level loaded from nothing, or a larger level), every level of the new stream level is written
// from the file, the packed mip tail too, in the flush of the thread that read the part: that thread has recorded the
// part's blocks by then (0x824092A0, 0x824093D0). A test build also wrote in flushes of other threads, which could see
// the new size with the old blocks, and wrote blocks the pool had moved: camo texels landed in another image (the
// MG36's carry handle showed Ghostex). Now:
//   - a flush of another thread while a part was read: nothing (the reading thread's own flush follows);
//   - no part read (the pool moved blocks, or a part was dropped): nothing is written; the moved texels are the
//     file's when the level before was, and the frame thread checks them against the file;
//   - before every band of texels written, here and on the frame thread, the image's pixels pointer, size, stream
//     record (top block, page counts) and, on the frame thread, texture header must still be what the plan was made
//     from (StillOwned); else the write stops ("block moved/reassigned") and the image is planned again.
// The frame thread checks the levels against the file a few frames later (CheckAgainstFile). A level that differs is
// written again only when the block is still the image's, once per stream level; then the image is left until its
// next stream change.
// The thread reads the file here (16 KB at a time): it is one of the game's loading threads, and the new level reaches
// the screen that much later (a 128x128 DXT1 camo is 11 KB of the file), with the old level shown until then.
typedef int (*StreamFlush_t)(int);
Detour StreamFlush_Detour;
bool g_streamHooked = false;
volatile LONG g_streamHookBusy = 0;
const unsigned StreamFlushCode[8] = {0x7D8802A6u, 0x4814DEA9u, 0x9421FF90u, 0x3D400002u,
                                     0x3D6083CBu, 0x6149F724u, 0x396B3500u, 0x7D4B482Eu};

// The stream side queues block copies for the GPU (0x8240A508: destination, source, sizes; at most 0x100, kept at
// 0x83CE1600, 0x14 bytes each, the count at 0x83CE2C24) when an image grows (its smaller levels and old top level
// moved into the new blocks) or the pool closes gaps. The render side issues them (0x82409B28, 0x82409888: a GPU
// copy) after this flush, before it builds the headers, and the GPU runs them later still: a queued copy into the
// blocks the hook has just written lands on top of the file's texels. In a test, four times in a match a level differed
// from the file four frames after the hook's write with the block still the image's (CM901 showed MW3's red camo).
// The hook writes every level of the new stream level, so a copy into those blocks adds nothing: it is made a no-op
// here (its destination set to its source), on the thread that owns the queue, before the flush posts it.
const unsigned COPY_QUEUE = 0x83CE1600u, COPY_QUEUE_COUNT = 0x83CE2C24u, COPY_QUEUE_MAX = 0x100u;
const unsigned CopyQueueCode[6] = {0x386AE104u, 0x54CA103Au, 0x6089F724u, 0x3D7F0003u, 0x3CC00002u, 0x388BE100u};
int g_copyQueueKnown = 0; // 0 not checked, 1 the code at 0x8240A56C is the code read above, 2 it is not

struct QueuedCopy
{
    // destination (0x82409888 resolves into it), source (sampled as a texture there), size, the first part's size
    // and the second part's offset of a two-part copy (0 for one part)
    unsigned destination, source, size, extra, second;
};
static_assert(sizeof(QueuedCopy) == 0x14, "queued copy layout");

bool Overlaps(unsigned start, unsigned size, const unsigned char *block, unsigned pages)
{
    const unsigned b = static_cast<unsigned>(reinterpret_cast<uintptr_t>(block));
    return block && pages && size && start < b + pages * 4096u && b < start + size;
}

// The pages the image holds, as the game records them (0x824093D0, 0x824092A0): the top level's block, and the block at
// the pixels pointer without the stream record's hole. 0x824092A0 records the pixels block as two pool entries, the
// pages before the hole and the pages after it: the hole is free pool memory, and the pool places other blocks there
// (another image's level, newly read or moved to close a gap) while the image keeps its blocks.
struct OwnedPages
{
    unsigned start[3], end[3];
    unsigned count;
};

OwnedPages OwnedPagesOf(const ImagePlan &plan)
{
    OwnedPages owned;
    owned.count = 0;
    const unsigned top = static_cast<unsigned>(reinterpret_cast<uintptr_t>(plan.ownerTop));
    if (top && plan.ownerTopPages)
    {
        owned.start[owned.count] = top;
        owned.end[owned.count++] = top + (static_cast<unsigned>(plan.ownerTopPages) << 12u);
    }
    const unsigned pixels = static_cast<unsigned>(reinterpret_cast<uintptr_t>(plan.ownerPixels));
    const unsigned pages = plan.ownerPixelsPages;
    if (pixels && pages)
    {
        // The hole as SetMipBlock takes it: from its start page to its end page (one page when the end is not after
        // the start), within the block.
        const bool hole = plan.ownerHoleStart && plan.ownerHoleStart < pages;
        const unsigned holeStart = hole ? plan.ownerHoleStart : pages;
        unsigned holeEnd = pages;
        if (hole)
            holeEnd = plan.ownerHoleEnd <= plan.ownerHoleStart ? plan.ownerHoleStart + 1u
                      : plan.ownerHoleEnd < pages              ? plan.ownerHoleEnd
                                                               : pages;
        owned.start[owned.count] = pixels;
        owned.end[owned.count++] = pixels + (holeStart << 12u);
        if (holeEnd < pages)
        {
            owned.start[owned.count] = pixels + (holeEnd << 12u);
            owned.end[owned.count++] = pixels + (pages << 12u);
        }
    }
    return owned;
}

// 1: [start, start + size) lies inside one of the image's pages; 0: it touches none of them; -1: some of it is the
// image's and some is not.
int InsideOwned(const OwnedPages &owned, unsigned start, unsigned size)
{
    if (!size)
        return 0;
    const unsigned end = start + size;
    bool touches = false;
    for (unsigned i = 0; i < owned.count; ++i)
    {
        if (start >= owned.start[i] && end <= owned.end[i] && end > start)
            return 1;
        if (start < owned.end[i] && owned.start[i] < end)
            touches = true;
    }
    return touches ? -1 : 0;
}

// A queued copy is made a no-op only when every byte it writes is in the image's pages (StopQueuedCopies). The bytes
// it writes (0x82409B28): size bytes from destination, or for a two-part copy (second not 0) extra bytes from
// destination and size - second bytes from destination + second (the part between is the old block's hole).
// 1 the image's, 0 not, -1 partly: a copy that is partly another block's is left as it is, since stopping it would
// leave that block without its smaller levels (a build that stopped every copy reaching the blocks showed rainbow
// block noise on Dome's sunlit stair tops, with gloves streamed up to 1024x1024 whose blocks have a hole page). The
// frame thread checks the image's levels against the file afterwards and writes a level that differs once again.
int CopyIntoOwned(const QueuedCopy &c, const OwnedPages &owned)
{
    if (!c.second)
        return InsideOwned(owned, c.destination, c.size);
    const int first = InsideOwned(owned, c.destination, c.extra);
    const int second = c.size > c.second ? InsideOwned(owned, c.destination + c.second, c.size - c.second) : first;
    if (first == 1 && second == 1)
        return 1;
    return first == 0 && second == 0 ? 0 : -1;
}

void StopQueuedCopies(ImageOverride &o, const ImagePlan &plan)
{
    if (!g_copyQueueKnown)
    {
        void *const code = reinterpret_cast<void *>(0x8240A56Cu);
        g_copyQueueKnown = MmIsAddressValid(code) && !std::memcmp(code, CopyQueueCode, sizeof(CopyQueueCode)) ? 1 : 2;
    }
    if (g_copyQueueKnown != 1)
        return;
    const unsigned count = *reinterpret_cast<volatile unsigned *>(COPY_QUEUE_COUNT);
    if (!count || count > COPY_QUEUE_MAX)
        return;
    const OwnedPages owned = OwnedPagesOf(plan);
    QueuedCopy *const queue = reinterpret_cast<QueuedCopy *>(COPY_QUEUE);
    for (unsigned i = 0; i < count; ++i)
    {
        QueuedCopy &c = queue[i];
        // the bytes from destination the copy can reach (size; second + extra when larger), against the image's
        // blocks with the hole: a copy that reaches none of them is not looked at
        const unsigned span = c.second && c.second + c.extra > c.size ? c.second + c.extra : c.size;
        if (c.destination == c.source ||
            (!Overlaps(c.destination, span, plan.ownerTop, plan.ownerTopPages) &&
             !Overlaps(c.destination, span, plan.ownerPixels, plan.ownerPixelsPages)))
            continue;
        // kept for the queued GPU copies line (no logging on the stream thread)
        if (CopyIntoOwned(c, owned) != 1)
        {
            // into the hole, or partly into another block: left to run
            o.lastLeft[0] = c.destination;
            o.lastLeft[1] = c.size;
            InterlockedIncrement(&o.copiesLeft);
            continue;
        }
        o.lastCopy[0] = c.destination;
        o.lastCopy[1] = c.source;
        o.lastCopy[2] = c.size;
        o.lastCopy[3] = c.second;
        c.destination = c.source;
        InterlockedIncrement(&o.copiesStopped);
    }
    __sync();
}

void WriteAtStreamFlush(ImageOverride &o, const ImageAsset *image)
{
    const ImageKey key = KeyOf(image);
    const LONG loads = o.loads;
    const bool loaded = loads != o.hookLoads;
    if (!loaded && SameKey(key, o.hookKey))
        return;
    // A part was read: written only in the flush of the thread that read it, which runs after that thread recorded
    // the part's blocks (0x824092A0, 0x824093D0). A flush of another thread in between sees the new size with the old
    // blocks (freed, or soon another image's): nothing is done there, and the reading thread's flush follows.
    if (loaded && GetCurrentThreadId() != o.partThread)
    {
        InterlockedIncrement(&o.hookOtherThread);
        return;
    }
    const bool ours = o.hookOurs != 0;
    const ImageKey before = o.hookKey;
    InterlockedExchange(&o.hookDone, 0);
    InterlockedExchange(&o.hookOurs, 0);
    o.hookKey = key;
    o.hookLoads = loads;
    if (!image->streaming || !key.pixels || !image->name || !MmIsAddressValid(const_cast<char *>(image->name)) ||
        !SameNameNoCase(image->name, o.name))
        return;
    if (!loaded)
    {
        // Nothing read: the pool moved blocks or dropped a part. Not written here (the move's copies may still be
        // running, and the old blocks are no longer the image's): the moved texels are the file's when the level
        // before was, which the frame thread checks against the file a few frames later.
        if (ours && before.image == image && before.pixels)
        {
            __sync();
            InterlockedExchange(&o.hookOurs, 1);
            InterlockedExchange(&o.hookDone, 1);
        }
        return;
    }
    ImagePlan plan;
    const char *error = PlanFromRecord(image, o, plan) ? nullptr : "no level fits the stream record's blocks";
    if (!error)
        error = WriteWhole(o, plan, g_streamBand, sizeof(g_streamBand), COST_HOOK_FILE);
    if (error)
    {
        // Left to the frame thread, which writes the image once the header is set up, and logs why.
        o.hookError = error;
        InterlockedIncrement(error == OWNER_LOST ? &o.ownerLost : &o.hookFailures);
        return;
    }
    StopQueuedCopies(o, plan);
    o.hookWrite.top = plan.ownerTop;
    o.hookWrite.pixels = plan.ownerPixels;
    o.hookWrite.width = plan.ownerWidth;
    o.hookWrite.height = plan.ownerHeight;
    o.hookWrite.topPages = plan.ownerTopPages;
    o.hookWrite.pixelsPages = plan.ownerPixelsPages;
    o.hookWrite.holeStart = plan.ownerHoleStart;
    o.hookWrite.holeEnd = plan.ownerHoleEnd;
    o.hookWrite.levels = static_cast<unsigned char>(plan.levels);
    o.hookWrite.thread = GetCurrentThreadId();
    InterlockedIncrement(&o.hookWriteSerial);
    InterlockedIncrement(&o.hookWrites);
    InterlockedIncrement(&o.statHookWrites);
    __sync();
    InterlockedExchange(&o.hookOurs, 1);
    InterlockedExchange(&o.hookDone, 1);
}

// 0x824094A8: the stream worker (its only caller) gives the image the size of the part it has just read from the
// image file. Counted per watched image; nothing else is done here.
typedef int (*SetStreamPart_t)(ImageAsset *, int);
Detour SetStreamPart_Detour;
const unsigned SetStreamPartCode[6] = {0x548B1838u, 0x7D6B1A14u, 0x394B004Cu, 0x814B0050u, 0x554936BEu, 0x99230046u};

// The watched images (watch set) as indices, rebuilt by the frame thread whenever it may have changed a watch
// (RebuildWatchList): the stream and header hooks look at these few instead of every image. Two lists, the frame thread
// fills the one not in use and then switches; every hook still compares the image's watch, so an index the list holds a
// frame longer than its watch, or one read while the list changed, only costs a comparison.
struct WatchList
{
    volatile LONG count;
    unsigned short index[MAX_IMAGE_FILES];
};
WatchList g_watchLists[2];
WatchList *volatile g_watchList = &g_watchLists[0];

void RebuildWatchList()
{
    WatchList &next = g_watchList == &g_watchLists[0] ? g_watchLists[1] : g_watchLists[0];
    LONG count = 0;
    for (unsigned i = 0; i < g_imageCount && count < static_cast<LONG>(MAX_IMAGE_FILES); ++i)
        if (g_images[i].watch)
            next.index[count++] = static_cast<unsigned short>(i);
    next.count = count;
    __sync();
    g_watchList = &next;
    __sync();
}

int SetStreamPart_Hook(ImageAsset *image, int part)
{
    InterlockedIncrement(&g_imageInside);
    if (g_imagesLive)
    {
        const WatchList &list = *g_watchList;
        const LONG count = list.count;
        for (LONG k = 0; k < count && k < static_cast<LONG>(MAX_IMAGE_FILES); ++k)
        {
            const unsigned i = list.index[k];
            if (i < g_imageCount && g_images[i].watch == image)
            {
                g_images[i].partThread = GetCurrentThreadId();
                InterlockedIncrement(&g_images[i].loads);
            }
        }
    }
    InterlockedDecrement(&g_imageInside);
    return SetStreamPart_Detour.GetOriginal<SetStreamPart_t>()(image, part);
}

int StreamFlush_Hook(int value)
{
    InterlockedIncrement(&g_imageInside);
    if (g_imagesLive && InterlockedCompareExchange(&g_streamHookBusy, 1, 0) == 0)
    {
        const CostScope cost(COST_HOOK);
        const WatchList &list = *g_watchList;
        const LONG count = list.count;
        for (LONG k = 0; k < count && k < static_cast<LONG>(MAX_IMAGE_FILES); ++k)
        {
            const unsigned i = list.index[k];
            const ImageAsset *const image = i < g_imageCount ? static_cast<const ImageAsset *>(g_images[i].watch) : nullptr;
            if (image)
                WriteAtStreamFlush(g_images[i], image);
        }
        InterlockedExchange(&g_streamHookBusy, 0);
    }
    InterlockedDecrement(&g_imageInside);
    return StreamFlush_Detour.GetOriginal<StreamFlush_t>()(value);
}

void InstallStreamHook()
{
    g_streamHooked = false;
    void *const flush = reinterpret_cast<void *>(0x8240A430u), *const part = reinterpret_cast<void *>(0x824094A8u);
    if (!g_imageCount)
        return;
    if (!StreamLayoutKnown() || !MmIsAddressValid(flush) || !MmIsAddressValid(part) ||
        std::memcmp(flush, StreamFlushCode, sizeof(StreamFlushCode)) != 0 ||
        std::memcmp(part, SetStreamPartCode, sizeof(SetStreamPartCode)) != 0)
    {
        Log("image stream hook off: unexpected code at 8240A430 or 824094A8 (a streamed image is written some "
            "frames after the game shows a new level)");
        return;
    }
    SetStreamPart_Detour = Detour(part, SetStreamPart_Hook);
    SetStreamPart_Detour.Install();
    StreamFlush_Detour = Detour(flush, StreamFlush_Hook);
    StreamFlush_Detour.Install();
    g_streamHooked = true;
}

// exp_adjust (camos.json "exp_adjust": 1): the camo patterns' texture fetch constant gets exp_adjust 1 (dword 3, bits
// 13-18, signed: the sampler returns texel * 2^exp_adjust), so MW3's camo blend col + (D - 0.5) * col.a reaches
// col + (2D - 0.5) * col.a. The game builds a texture header in 0x82408700 (the image; the header cleared before it):
// at the zone load and at every stream level change (0x82409B28, from the stream flush). The hook puts exp_adjust in
// right after each build of a watched image, on the building thread, before the header is used; the frame thread puts
// it in when it finds it missing (a header built before the image was watched) and reads it back a frame later.
// expBits: EXP_WANTED, EXP_PUT (put in, not read back yet), EXP_SEEN (read back once), EXP_LOGGED, EXP_FRAME_FIX.
typedef int (*HeaderBuild_t)(ImageAsset *);
Detour HeaderBuild_Detour;
bool g_headerHooked = false;
unsigned g_expImages = 0;
const unsigned HeaderBuildCode[6] = {0x7D8802A6u, 0x4814FBD5u, 0x9421FF60u, 0x7C7F1B78u, 0x480009F9u, 0x3103FFFFu};
enum
{
    EXP_WANTED = 1,
    EXP_PUT = 2,
    EXP_SEEN = 4,
    EXP_LOGGED = 8,
    EXP_FRAME_FIX = 16
};

void PutExpAdjust(ImageOverride &o, ImageAsset *image)
{
    DWORD &d = image->texture.Format.dword[3];
    d = (d & ~(0x3Fu << 13)) | (1u << 13);
    o.expBits |= EXP_PUT;
}

int HeaderBuild_Hook(ImageAsset *image)
{
    InterlockedIncrement(&g_imageInside);
    const int result = HeaderBuild_Detour.GetOriginal<HeaderBuild_t>()(image);
    if (g_imagesLive && image)
    {
        const WatchList &list = *g_watchList;
        const LONG count = list.count;
        for (LONG k = 0; k < count && k < static_cast<LONG>(MAX_IMAGE_FILES); ++k)
        {
            const unsigned i = list.index[k];
            if (i < g_imageCount && (g_images[i].expBits & EXP_WANTED) && g_images[i].watch == image)
            {
                PutExpAdjust(g_images[i], image);
                break;
            }
        }
    }
    InterlockedDecrement(&g_imageInside);
    return result;
}

void InstallHeaderHook()
{
    void *const build = reinterpret_cast<void *>(0x82408700u);
    if (!g_expImages)
        return;
    if (MmIsAddressValid(build) && std::memcmp(build, HeaderBuildCode, sizeof(HeaderBuildCode)) == 0)
    {
        HeaderBuild_Detour = Detour(build, HeaderBuild_Hook);
        g_headerHooked = HeaderBuild_Detour.Install();
    }
    Log("exp_adjust 1: %u image(s), header hook %s", g_expImages, g_headerHooked ? "on" : "off");
}

// Frame thread, each watched image every frame.
void KeepExpAdjust(ImageOverride &o, ImageAsset *image)
{
    if (!(o.expBits & EXP_WANTED) || !image->texture.Format.BaseAddress)
        return;
    const DWORD d = image->texture.Format.dword[3];
    if (((d >> 13) & 0x3Fu) != 1u)
    {
        o.expBits |= EXP_FRAME_FIX; // logged with the read-back
        PutExpAdjust(o, image);
        return;
    }
    if ((o.expBits & (EXP_PUT | EXP_LOGGED)) != EXP_PUT)
        return;
    if (!(o.expBits & EXP_SEEN))
    {
        o.expBits |= EXP_SEEN; // a frame from now
        return;
    }
    o.expBits |= EXP_LOGGED;
    Log("image %s: exp_adjust 1 held (dword 3 %08X)%s", o.name, static_cast<unsigned>(d),
        (o.expBits & EXP_FRAME_FIX) ? "; put in by the frame thread at least once" : "");
}

// The frame thread's own write of a streamed image, for what the hook did not do (the image was loaded before it
// was watched, or the hook is off): the header is complete, and the levels are written over several frames, 64 KB of
// the file per frame. One image at a time.
struct DirectJob
{
    bool active;
    ImageOverride *o;
    const ImageAsset *image;
    ImageKey key;
    ImagePlan plan;
    ImageSource source; // the image cache, or the open file
    unsigned level, row, frames;
    DWORD started;
};
DirectJob g_direct = {};
const unsigned DIRECT_BYTES_PER_FRAME = 65536;

void EndDirect()
{
    if (g_direct.active)
        CloseSource(g_direct.source);
    g_direct.source.file = nullptr;
    g_direct.source.data = nullptr;
    g_direct.active = false;
}

// Null when the write started; else why not (wait as PlanImage).
const char *StartDirect(ImageOverride &o, const ImageAsset *image, bool &wait)
{
    DirectJob &j = g_direct;
    const char *const refused = PlanImage(image, o, j.plan, wait);
    if (refused)
        return refused;
    if (!OpenAtLevel(o, j.plan, j.source, COST_FRAME_FILE))
        return "file not readable";
    j.o = &o;
    j.image = image;
    j.key = KeyOf(image);
    j.level = j.row = j.frames = 0;
    j.started = GetTickCount();
    j.active = true;
    return nullptr;
}

// One frame of the write. current: the image the override watches now (null: none).
void AdvanceDirect(const ImageAsset *current)
{
    DirectJob &j = g_direct;
    ImageOverride &o = *j.o;
    const ImageAsset *const image = j.image;
    ImagePlan now;
    bool wait = false;
    if (current != image || !SameKey(KeyOf(image), j.key) || PlanImage(image, o, now, wait) || !SamePlan(now, j.plan))
    {
        // The game changed the image meanwhile; what is loaded now is looked at afresh.
        if (o.changedWhileWritten < 0xFFFFu)
            ++o.changedWhileWritten;
        EndDirect();
        return;
    }
    ++j.frames;
    const CostScope cost(COST_FRAME_WRITE);
    const char *const error =
        TileFromFile(j.source, j.plan, g_band, sizeof(g_band), j.level, j.row, DIRECT_BYTES_PER_FRAME, &o, COST_FRAME_FILE);
    if (error == OWNER_LOST)
    {
        // The game moved the block or gave it to another image while it was written: what it holds now is planned
        // afresh (the key changes, or the next frame plans again).
        EndDirect();
        InterlockedIncrement(&o.ownerLost);
        return;
    }
    if (error)
    {
        EndDirect();
        MarkRefused(o, image);
        LogImageRefused(o, image, error, "");
        return;
    }
    if (j.level < WriteSteps(j.plan))
        return;
    EndDirect();
    MarkWritten(o, j.key, j.plan);
    if (SameKey(o.hookKey, j.key))
        InterlockedExchange(&o.hookOurs, 1); // the stream hook can build on this level from here on
    ++o.statWrites;
    LogPlaces(o, j.plan);
    unsigned at = 0;
    const unsigned differs = StillOwned(j.plan) ? CheckAgainstFile(o, j.plan, at) : j.plan.levels;
    if (differs < j.plan.levels)
    {
        ++o.statChecksFailed;
        PlacesLog("image %s %ux%u: level %u differs from the file right after the frame thread's write (at %08X); "
                  "left until its next stream change",
                  o.name, j.plan.width, j.plan.height, differs, at);
        o.checkGaveUp = o.checkRewrite;
    }
    unsigned earlier = 0;
    if (ImageLogDue(o, image, nullptr, earlier))
        StreamLog("image %s replaced: %s%ux%u format %u levels %u of %u (file level %u of %ux%u; written on the frame "
                  "thread over %u frames, %u ms; %u repeats not logged)",
                  o.name, CubeWords(j.plan), j.plan.width, j.plan.height, static_cast<unsigned>(j.plan.gpu),
                  j.plan.levels, j.plan.textureLevels, j.plan.fileLevel, static_cast<unsigned>(o.info.width),
                  static_cast<unsigned>(o.info.height), j.frames, static_cast<unsigned>(GetTickCount() - j.started),
                  earlier);
}

// A streamed image with a stream level loaded, every frame: marked when the stream hook left the file in it, else
// written by the frame thread once the game has set the header up.
void ServiceStreamed(ImageOverride &o, const ImageAsset *image, const ImageKey &key)
{
    if (ImageMarked(o, key))
        return;
    const bool same = key.image == o.applied && key.pixels == o.appliedPixels && key.top == o.appliedTop &&
                      key.width == o.appliedWidth && key.height == o.appliedHeight;
    const char *refused = nullptr;
    bool wait = false;
    if (!same && o.hookDone == 1 && SameKey(o.hookKey, key) && o.hookDone == 1)
    {
        // In place before the frame: only the texels to compare from now on are noted, a few frames later (the
        // game moves blocks with the graphics processor, which can still be at it when the header is set up).
        if (++o.doneFrames < 4u)
            return;
        ImagePlan plan;
        refused = PlanImage(image, o, plan, wait);
        unsigned at = 0;
        const unsigned differs = refused ? 0u : CheckAgainstFile(o, plan, at);
        if (!refused && differs < plan.levels)
        {
            ++o.statChecksFailed;
            // First: are these still the image's blocks (the image, its record and its header as the plan has them)?
            // A block the game moved or gave to another image is not written: the image is planned again.
            if (!SameKey(KeyOf(image), key) || !StillOwned(plan))
            {
                if (o.diffLines < 4u && ++o.diffLines)
                    PlacesLog("image %s %ux%u: level %u differs from the file (at %08X): block moved/reassigned; planned "
                          "again from the current record",
                          o.name, plan.width, plan.height, differs, at);
                InterlockedIncrement(&o.ownerLost);
                return;
            }
            if (o.checkRewrite || o.checkGaveUp)
            {
                if (o.diffLines < 4u && ++o.diffLines)
                    PlacesLog("image %s %ux%u: level %u still differs from the file after one rewrite (at %08X); left "
                          "until its next stream change",
                          o.name, plan.width, plan.height, differs, at);
                o.checkGaveUp = true;
                MarkWritten(o, key, plan); // left: compared from now on as it is
                return;
            }
            if (o.diffLines < 4u && ++o.diffLines)
                PlacesLog("image %s %ux%u: level %u differs from the file %u frames after the stream hook's write (at "
                      "%08X), the block still the image's (record and header unchanged); written again once on the "
                      "frame thread",
                      o.name, plan.width, plan.height, differs, o.doneFrames, at);
            InterlockedExchange(&o.hookDone, 0);
            if (g_direct.active)
                return;
            o.checkRewrite = true;
            refused = StartDirect(o, image, wait);
            if (!refused)
                return;
        }
        else if (!refused)
        {
            MarkWritten(o, key, plan);
            LogPlaces(o, plan);
            const unsigned writes = static_cast<unsigned>(InterlockedExchange(&o.hookWrites, 0));
            unsigned earlier = 0;
            if (ImageLogDue(o, image, nullptr, earlier))
                StreamLog("image %s replaced: %s%ux%u format %u levels %u of %u (file level %u of %ux%u; in place "
                          "before the frame, %u stream-path writes since the last line; %u repeats not logged)",
                          o.name, CubeWords(plan), plan.width, plan.height, static_cast<unsigned>(plan.gpu),
                          plan.levels, plan.textureLevels, plan.fileLevel, static_cast<unsigned>(o.info.width),
                          static_cast<unsigned>(o.info.height), writes, earlier);
            return;
        }
    }
    else
    {
        if (g_direct.active || o.checkGaveUp)
            return; // one image at a time: this one on a later frame; or left until its next stream change
        bool again = false;
        if (!RewriteAllowed(o, image, key, again))
            return;
        refused = StartDirect(o, image, wait);
        if (!refused)
            return;
    }
    if (wait)
    {
        // Normally a frame or two. Said once per stream level when it lasts.
        if (++o.waitFrames == 600u)
            StreamLog("image %s: %s, 600 frames after the game loaded it (%ux%u; still waiting)", o.name, refused,
                      static_cast<unsigned>(image->width), static_cast<unsigned>(image->height));
        return;
    }
    MarkRefused(o, image); // refused once per loaded image and size
    LogImageRefused(o, image, refused, "");
}

// Every frame (frame thread; no database lookup, no heap): each streamed image the periodic pass or the
// registration found. The image's fields and its stream record are read where the game keeps them (static memory);
// a change of the stream level is logged. An image that is not streamed is left to the periodic pass, which has the
// database's word that the asset is loaded.
// Every 60 s (frame thread), one line per image whose counts changed: writes, refusals, checks that failed, and the
// levels of the last write against the texture's.
DWORD g_summaryTick = 0;
void LogImageSummaries()
{
    const DWORD now = GetTickCount();
    if (now - g_summaryTick < 60000u)
        return;
    g_summaryTick = now;
    const LONG ranges = g_poolRangeCount;
    if (ranges != g_poolRangesLogged)
    {
        // What GameMemoryHolds accepts besides the PMem block, when it changed.
        g_poolRangesLogged = ranges;
        unsigned bytes = 0, lowest = ~0u, highest = 0;
        for (LONG r = 0; r < ranges; ++r)
        {
            const unsigned start = g_poolRanges[r].start, end = g_poolRanges[r].end;
            bytes += end - start;
            lowest = start < lowest ? start : lowest;
            highest = end > highest ? end : highest;
        }
        PlacesLog("image stream pool: %ld range(s) noted from %ld add(s), %u KB, %08X-%08X (%ld not noted: table full); "
                  "texels are written only inside them",
                  ranges, static_cast<long>(g_poolRangeCalls), bytes / 1024u, ranges ? lowest : 0u, highest,
                  static_cast<long>(g_poolRangesDropped));
    }
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        const unsigned hookWrites = static_cast<unsigned>(o.statHookWrites);
        const unsigned hookFailures = static_cast<unsigned>(o.hookFailures);
        const unsigned short sum = static_cast<unsigned short>(o.statWrites + hookWrites + hookFailures +
                                                                o.statRefusals + o.statChecksFailed +
                                                                static_cast<unsigned>(o.ownerLost));
        if (sum == o.statSummed && !o.streamEvents)
            continue;
        o.statSummed = sum;
        PlacesLog("image %s summary: %u stream changes, %u writes on the frame thread, %u in the stream hook (%u not "
                  "done there, %u flushes of another thread left), %u turned down, %u checks not matching the file, "
                  "%u writes stopped (block moved/reassigned); last write %ux%u levels %u of %u",
                  o.name, static_cast<unsigned>(o.streamEvents), static_cast<unsigned>(o.statWrites), hookWrites,
                  hookFailures, static_cast<unsigned>(o.hookOtherThread), static_cast<unsigned>(o.statRefusals),
                  static_cast<unsigned>(o.statChecksFailed), static_cast<unsigned>(o.ownerLost),
                  static_cast<unsigned>(o.statWidth), static_cast<unsigned>(o.statHeight),
                  static_cast<unsigned>(o.statLevels), static_cast<unsigned>(o.statTextureLevels));
        // A line of its own (a log line holds about 350 characters): the queued GPU copies that reached the blocks
        // the stream hook wrote.
        if (o.copiesStopped || o.copiesLeft)
            PlacesLog("image %s queued GPU copies: %u into written blocks stopped (last to %08X from %08X size "
                      "%08X/%08X), %u into the hole or other blocks left (last to %08X size %08X)",
                      o.name, static_cast<unsigned>(o.copiesStopped), o.lastCopy[0], o.lastCopy[1], o.lastCopy[2],
                      o.lastCopy[3], static_cast<unsigned>(o.copiesLeft), o.lastLeft[0], o.lastLeft[1]);
        o.streamEvents = 0;
    }
}

} // namespace

// Every 10 s (frame thread): what CodXe's image work cost since the last line, when any of it ran.
void OverridesCostReport()
{
    const DWORD now = GetTickCount();
    if (now - g_costTick < 10000u)
        return;
    g_costTick = now;
    // One "name us/count/worst" group per kind: hook (the stream hook), hookfile (its file reads), write (frame-thread
    // writes), file (their file reads), check, scale (the camo scale), cache (rows copied from the image cache, either
    // thread, each instead of a file read), fill (the image cache's fill at title start, per file). (Image log lines
    // are quiet and no longer timed.)
    static const char *const NAMES[COST_KINDS] = {"hook", "hookfile", "write", "file", "check", "scale", "cache", "fill"};
    char line[400];
    int at = 0;
    LONG any = 0;
    for (unsigned k = 0; k < COST_KINDS; ++k)
    {
        const LONG us = InterlockedExchange(&g_costs[k].us, 0), worst = InterlockedExchange(&g_costs[k].worst, 0),
                   count = InterlockedExchange(&g_costs[k].count, 0);
        any |= count;
        const int n = _snprintf_s(line + at, sizeof(line) - at, _TRUNCATE, " %s %ld/%ld/%ld", NAMES[k], us, count, worst);
        at += n > 0 ? n : 0;
    }
    if (!any || g_costLines >= 2000u)
        return;
    ++g_costLines;
    codxe_log::Print("[codxe][IW5][Cost] 10 s, us/count/worst:%s\n", line);
}

void OverridesCostAdd(unsigned kind, __int64 since)
{
    CostAdd(kind, since);
}

__int64 OverridesCostNow()
{
    return CostNow();
}

namespace
{
unsigned CachedBytesOf(unsigned size)
{
    return (size + IMAGE_CACHE_ALIGN - 1u) & ~(IMAGE_CACHE_ALIGN - 1u);
}

// The write states of every file found, at the arena's start.
unsigned StateBytes()
{
    return CachedBytesOf(g_imageFileCount * static_cast<unsigned>(sizeof(ImageOverride)));
}
} // namespace

// The title's start-up thread (custom maps PMem_Init hook), once per title, after the constructor read the folders:
// the bytes the image cache wants: the write states of every file found (sizeof(ImageOverride) each), then the files,
// within IMAGE_CACHE_MAX_BYTES. The mods' and the images folder's files are taken first (they are used on every map),
// then the per-map ones; a file that does not fit is left out (read from the file as before), and a smaller one after
// it may still fit. 0 when the module is off or has no images.
unsigned OverridesImageCacheWanted()
{
    const ImageGate gate;
    if (!gate.live || !g_imageFileCount)
        return 0;
    unsigned total = 0;
    for (unsigned pass = 0; pass < 2u; ++pass)
        for (unsigned i = 0; i < g_imageFileCount; ++i)
        {
            ImageFile &f = g_imageFiles[i];
            if ((f.map[0] != 0) != (pass == 1u) || !f.size)
                continue;
            const unsigned bytes = CachedBytesOf(f.size);
            f.cacheWanted = bytes <= IMAGE_CACHE_MAX_BYTES - total;
            if (f.cacheWanted)
                total += bytes;
        }
    return StateBytes() + total;
}

// Same thread, right after: each wanted file read whole into arena (title memory the hook took, bytes long; null when
// it was not taken, refused says why). A file is used from the cache only once all of it is read and its header still
// gives the size, format and levels the constructor read; its pointer is published last, so a write that runs before
// that reads the file. Nothing is freed: the arena is the title's memory and goes with it.
void OverridesImageCacheFill(unsigned char *arena, unsigned bytes, const char *refused)
{
    const ImageGate gate;
    if (!gate.live || !g_imageFileCount)
        return;
    const unsigned states = StateBytes();
    if (!arena || bytes < states)
    {
        Log("image cache not taken (%s): the %u image file(s) are read from the hard drive at each write; %u of %u "
            "have write states",
            refused ? refused : "too small", g_imageFileCount, g_imageCount, g_imageFileCount);
        return;
    }
    // Every file gets its write state here (nothing has used the fallback records yet: the title has not started its
    // frames or its streaming); the files follow the states.
    MaterializeImages(reinterpret_cast<ImageOverride *>(arena), g_imageFileCount);
    arena += states;
    bytes -= states;
    const DWORD started = GetTickCount();
    unsigned at = 0, cached = 0, failed = 0, left = 0;
    for (unsigned pass = 0; pass < 2u; ++pass)
        for (unsigned i = 0; i < g_imageCount; ++i)
        {
            ImageOverride &o = g_images[i];
            if ((o.map[0] != 0) != (pass == 1u))
                continue;
            const unsigned need = CachedBytesOf(o.size);
            if (!g_imageFiles[i].cacheWanted || need > bytes - at)
            {
                ++left;
                PlacesLog("image %s not cached (%u KB, over the %u MB budget): read from the hard drive at each write",
                          o.name, o.size / 1024u, IMAGE_CACHE_MAX_BYTES >> 20);
                continue;
            }
            const LONGLONG fileStart = CostNow();
            unsigned char *const data = arena + at;
            char path[PATH_CAPACITY];
            HANDLE file = CreateFileA(PathOf(o, path), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
            DWORD read = 0;
            bool ok = file != INVALID_HANDLE_VALUE && GetFileSize(file, nullptr) == o.size &&
                      ReadFile(file, data, o.size, &read, nullptr) && read == o.size;
            if (file != INVALID_HANDLE_VALUE)
                CloseHandle(file);
            format::DdsInfo info;
            ok = ok && o.size >= 128u && format::ParseDds(data, 128u, info) && info.width == o.info.width &&
                 info.height == o.info.height && info.mipCount == o.info.mipCount && info.format == o.info.format &&
                 info.faces == o.info.faces;
            CostAdd(COST_FILL, fileStart);
            if (!ok)
            {
                ++failed;
                PlacesLog("image %s not cached: the file did not read back as the constructor read it; read from the "
                          "hard drive at each write",
                          o.name);
                continue;
            }
            __sync();
            o.cache = data;
            at += need;
            ++cached;
        }
    const unsigned ms = static_cast<unsigned>(GetTickCount() - started);
    Log("image cache: %u of %u file(s) in memory, %u KB of %u KB title memory at %08X, read in %u ms (%u left to the "
        "hard drive, %u unreadable); stream changes copy from it; %u write states, %u bytes each",
        cached, g_imageCount, at / 1024u, bytes / 1024u, reinterpret_cast<unsigned>(arena), ms, left, failed,
        g_imageCount, static_cast<unsigned>(sizeof(ImageOverride)));
}

namespace
{

void WatchStreamedImages()
{
    LogImageSummaries();
    OverridesCostReport();
    RebuildWatchList(); // the watches set or ended since the last frame
    for (unsigned i = 0; i < g_imageCount; ++i)
    {
        ImageOverride &o = g_images[i];
        const LONG failures = o.hookFailures;
        if (static_cast<unsigned short>(failures) != o.hookFailuresSeen)
        {
            // Said here, on the frame thread; the frame thread writes the image instead.
            o.hookFailuresSeen = static_cast<unsigned short>(failures);
            const char *const error = o.hookError;
            PlacesLog("image %s: the stream hook did not write it: %s (%u times so far)", o.name,
                      error ? error : "?", static_cast<unsigned>(failures));
        }
        const unsigned char serial = static_cast<unsigned char>(o.hookWriteSerial);
        if (serial != o.hookWriteSeen)
        {
            // The stream hook's last write, once per image and size: the blocks written and the record values that
            // made them the image's.
            o.hookWriteSeen = serial;
            unsigned bit = 0;
            while (bit < 15u && (2u << bit) <= o.hookWrite.width)
                ++bit;
            if (!(o.hookLogged & (1u << bit)))
            {
                o.hookLogged = static_cast<unsigned short>(o.hookLogged | (1u << bit));
                PlacesLog("image %s %ux%u: stream hook wrote %u levels to top %08X (%u pages) and smaller levels "
                          "%08X (%u pages, hole %u-%u) on thread %08X, the record's blocks at that flush",
                          o.name, static_cast<unsigned>(o.hookWrite.width), static_cast<unsigned>(o.hookWrite.height),
                          static_cast<unsigned>(o.hookWrite.levels), reinterpret_cast<unsigned>(o.hookWrite.top),
                          static_cast<unsigned>(o.hookWrite.topPages), reinterpret_cast<unsigned>(o.hookWrite.pixels),
                          static_cast<unsigned>(o.hookWrite.pixelsPages), static_cast<unsigned>(o.hookWrite.holeStart),
                          static_cast<unsigned>(o.hookWrite.holeEnd), static_cast<unsigned>(o.hookWrite.thread));
            }
        }
        // (writes stopped because the block moved: counted in the summary)
        const ImageAsset *image = static_cast<const ImageAsset *>(o.watch);
        if (image)
            KeepExpAdjust(o, const_cast<ImageAsset *>(image));
        if (g_direct.active && g_direct.o == &o)
        {
            AdvanceDirect(image);
            continue;
        }
        if (!image)
            continue;
        const ImageKey key = KeyOf(image);
        if (!SameKey(key, o.seen))
        {
            // The pool slot must still hold an image of that name (a zone unloaded since, or the slot reused, ends
            // the watch; the periodic pass starts it again when the name is loaded).
            if (!image->streaming || !image->name || !MmIsAddressValid(const_cast<char *>(image->name)) ||
                !SameNameNoCase(image->name, o.name))
            {
                o.watch = nullptr;
                continue;
            }
            o.seen = key;
            o.rewrites = 0;
            o.waitFrames = 0;
            o.doneFrames = 0;
            o.checkRewrite = false;
            o.checkGaveUp = false;
            unsigned part = 0, parts = 0;
            for (unsigned p = 0; p < 4u; ++p)
            {
                if (image->streams[p].pixelSize & 0x3FFFFFFu)
                    ++parts;
                if (image->streams[p].width == key.width && image->streams[p].height == key.height)
                    part = p + 1u;
            }
            // Once per image and size; the other changes are counted for the summary.
            o.streamEvents = static_cast<unsigned short>(o.streamEvents + 1u);
            unsigned sizeBit = 0;
            while (sizeBit < 15u && (2u << sizeBit) <= key.width)
                ++sizeBit;
            const bool firstOfSize = !(o.streamLogged & (1u << sizeBit));
            if (key.pixels)
                o.streamLogged = static_cast<unsigned short>(o.streamLogged | (1u << sizeBit));
            if (!key.pixels)
                StreamLog("image %s stream level: none loaded (of %u)", o.name, parts);
            else if (firstOfSize || DevToolsDiagnostics())
                StreamLog("image %s stream level %u of %u: %ux%u, %u levels, %u bytes (top level at %08X, smaller "
                          "levels at %08X; %u changed while written)",
                          o.name, part, parts, static_cast<unsigned>(key.width), static_cast<unsigned>(key.height),
                          static_cast<unsigned>(image->levelCount), static_cast<unsigned>(image->cardMemory),
                          reinterpret_cast<unsigned>(key.top ? key.top : key.pixels),
                          reinterpret_cast<unsigned>(key.top ? key.pixels : nullptr),
                          static_cast<unsigned>(o.changedWhileWritten));
        }
        if (!key.pixels)
            continue;
        ServiceStreamed(o, image, key);
    }
}

// The kernel's page counts, for the log line of the constructor.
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

bool WriteAll(HANDLE file, const void *data, DWORD size)
{
    DWORD written = 0;
    return WriteFile(file, data, size, &written, nullptr) && written == size;
}

// A cube map is dumped as a cube .dds (six faces, each with its levels), the template for a cube replacement.
const char *DumpImage(const ImageAsset *image, const char *name)
{
    const bool cube = image->texture.Format.Dimension == GPUDIMENSION_CUBEMAP;
    if (!cube && image->texture.Format.Dimension != GPUDIMENSION_2D)
        return "not a 2D image";
    const GPUTEXTUREFORMAT gpu = static_cast<GPUTEXTUREFORMAT>(image->texture.Format.DataFormat);
    const format::DdsFormat dds = DdsFormatOf(gpu);
    if (dds == format::DDS_UNKNOWN)
        return "unsupported texture format";
    const unsigned width = image->width, height = image->height, pitch = image->texture.Format.Pitch;
    const unsigned levels = WritableLevels(image->texture, width, height, 16u);
    // A streamed image has its top level and its smaller levels in two blocks (ImagePlaces).
    ImagePlan plan;
    plan.gpu = gpu;
    plan.width = width;
    plan.height = height;
    plan.pitch = pitch;
    plan.packed = image->texture.Format.PackedMips != 0;
    plan.faces = cube ? 6u : 1u;
    bool wait = false;
    const StreamRecord *const record = StreamRecordOf(image);
    if (image->streaming && (!record || !image->pixels))
        return record ? "no stream level is loaded" : "a streamed image, and this game's stream records are not known";
    const char *const places = ImagePlaces(image, image->texture, record, plan, wait);
    if (places)
        return places;
    unsigned char *base = plan.base, *mips = plan.mips;
    if (!base || (levels > 1 && !mips))
        return "no texture memory";
    const unsigned linear0 = image::xenos_texture::CalculateLinearLevelSize(width, height, 0, gpu);
    const unsigned tiled0 = image::xenos_texture::CalculateTiledLevelSize(width, height, 0, gpu, pitch);
    if (!linear0 || !tiled0)
        return "unsupported texture format";
    // Temporary memory, returned before the command ends.
    const bool allowed = CodxeMemoryAllows(tiled0 + linear0 + 4096u, "image dump");
    unsigned char *tiled =
        allowed ? static_cast<unsigned char *>(XPhysicalAlloc(tiled0, MAXULONG_PTR, 0, PAGE_READWRITE)) : nullptr;
    unsigned char *linear =
        allowed ? static_cast<unsigned char *>(XPhysicalAlloc(linear0, MAXULONG_PTR, 0, PAGE_READWRITE)) : nullptr;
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
    else if (!format::BuildDds(header, dds, width, height, levels, linear0, cube) ||
             !WriteAll(file, header, sizeof(header)))
        error = "write failed";
    // Face by face (one face for a 2D image), each face's levels in order.
    for (unsigned step = 0; !error && step < levels * plan.faces; ++step)
    {
        const unsigned face = step / levels, level = step % levels;
        const unsigned rowPitch = image::xenos_texture::CalculateLinearRowPitch(width, level, gpu);
        const unsigned linearSize = image::xenos_texture::CalculateLinearLevelSize(width, height, level, gpu);
        const unsigned tiledSize = image::xenos_texture::CalculateTiledLevelSize(width, height, level, gpu, pitch);
        const unsigned char *source =
            level ? mips + image::xenos_texture::CalculateMipLevelOffset(width, height, level, gpu, plan.faces) : base;
        bool faceOk = true;
        if (cube)
        {
            // The face's slice of the level, inside the memory the game holds for the level's block.
            const unsigned stride = FaceStrideOf(plan, level);
            const unsigned offset = static_cast<unsigned>(source - (level ? mips : base)) + face * stride;
            const unsigned held = level ? plan.mipEnd : plan.baseLimit;
            source += face * stride;
            faceOk = stride && offset + tiledSize <= held && MmIsAddressValid(const_cast<unsigned char *>(source)) &&
                     MmIsAddressValid(const_cast<unsigned char *>(source + tiledSize - 1u));
        }
        if (!rowPitch || !linearSize || !tiledSize || tiledSize > tiled0 || linearSize > linear0 || !faceOk)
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
        Log("imagedump %s: %s (%s%ux%u format %u levels %u)", name, path, CubeWords(plan), width, height,
            static_cast<unsigned>(gpu), levels);
    return error;
}
// The plugin stays loaded across title launches and this module is built again for each one. The previous
// launch's override data was left allocated for its title's assets (see the destructor); that title has exited, so
// its blocks are freed here and every count, path and name starts empty: a mod.ff path or mod name of an earlier
// launch is never served again.
void ResetForLaunch()
{
    InterlockedExchange(&g_serveReady, 0);
    for (unsigned i = 0; i < MAX_RAWFILES; ++i)
        free(g_rawfiles[i].stream);
    for (unsigned i = 0; i < MAX_STRING_TABLES; ++i)
    {
        free(g_tables[i].cells);
        free(g_tables[i].text);
    }
    for (unsigned i = 0; i < MAX_SCRIPTS; ++i)
    {
        free(g_scripts[i].data);
        free(g_scripts[i].backup);
    }
    std::memset(g_scripts, 0, sizeof(g_scripts));
    g_scriptServed = 0;
    ResetScriptPlacement();
    std::memset(g_rawfiles, 0, sizeof(g_rawfiles));
    std::memset(g_tables, 0, sizeof(g_tables));
    // The image records and states (a state array in title memory was the earlier title's).
    std::memset(g_imageFiles, 0, sizeof(g_imageFiles));
    std::memset(g_imageNameSlots, 0, sizeof(g_imageNameSlots));
    std::memset(g_imageFallback, 0, sizeof(g_imageFallback));
    std::memset(g_watchLists, 0, sizeof(g_watchLists));
    g_watchList = &g_watchLists[0];
    g_images = g_imageFallback;
    g_imageFileCount = g_imageTextUsed = 0;
    g_rawfileCount = g_tableCount = g_imageCount = g_fileCount = g_logLines = g_scriptCount = 0;
    g_leftAlone = 0;
    g_modFastfile[0] = g_modName[0] = g_dumpList[0] = '\0';
    g_modCount = 0;
    std::memset(g_mods, 0, sizeof(g_mods));
    g_readingMod = g_hiddenFiles = 0;
    g_streamLogLines = 0;
    g_streamLayout = 0;
    g_streamHooked = false;
    g_headerHooked = false;
    g_expImages = 0;
    // The image stream pool's ranges were the earlier title's.
    InterlockedExchange(&g_poolRangeCount, 0);
    InterlockedExchange(&g_poolRangeLock, 0);
    InterlockedExchange(&g_poolRangesDropped, 0);
    InterlockedExchange(&g_poolRangeCalls, 0);
    g_poolRangesLogged = -1;
    InterlockedExchange(&g_streamHookBusy, 0);
    InterlockedExchange(&g_imagesLive, 0);
    InterlockedExchange(&g_imageInside, 0);
    // The nuke site record's writer lock: a database thread the last title's exit stopped inside SetMapSite would
    // otherwise leave it taken, and this launch's ReadMapSites (the constructor) would wait on it forever.
    InterlockedExchange(&g_mapSitesLock, 0);
    g_loadedBytes = 0;
    // A frame-thread write of the earlier launch is only forgotten (its file handle went with that title).
    std::memset(&g_direct, 0, sizeof(g_direct));
    // The assets the gtnw changes were written into belonged to the earlier title, and each note is logged once per
    // launch.
    g_modeTable = nullptr;
    g_modeStock = nullptr;
    g_modeStockRows = 0;
    g_gametypeEnum = nullptr;
    g_gametypeStock = nullptr;
    g_gametypeStockCount = 0;
    g_gametypeRefusedLogged = false;
    g_gametypeList = nullptr;
    g_gametypeListStockCompressed = g_gametypeListStockLength = 0;
    g_gametypeListStockBuffer = nullptr;
    g_gametypeListLogged = false;
    g_gametypeListSeen = 0;
    g_gametypeListState = "not run";
    g_scriptCheckLines = 0;
    g_gtnwMissingLogged = false;
    g_modeDescriptionEntry = nullptr;
    g_modeDescriptionStock = nullptr;
    g_modeDescriptionLogged = false;
    g_mapEntsLines = 0;
    g_mapEntsName[0] = '\0';
    InterlockedExchange(&g_mapEntsSite, -1);
    g_gtnwUnseenLogged = false;
    g_mapSitesWriteLogged = false; // the record itself is kept: it holds what earlier launches read
}
} // namespace

// A camo set's picture (constructor only: heap). The loose files of the mods and the images folder win: an image they
// already carry is left to them. Applied like the images folder's files, with or without a mod. It takes any record
// left free: the CAMO_IMAGES over the loose files' 32, and the loose records the mods and folders did not use.
bool OverridesAddCamoImage(const char *asset, const char *path, bool expAdjust)
{
    unsigned cursor = 0;
    if (NextImageNamed(asset, cursor) >= 0)
    {
        Log("image %s: the mod's or the images folder's file is used, not the camo set's", asset);
        return false;
    }
    const unsigned before = g_imageFileCount;
    AddImage(asset, path, "", MAX_IMAGE_FILES);
    if (g_imageFileCount == before)
        return false;
    g_imageFiles[before].base = true;
    g_imageFiles[before].expAdjust = expAdjust;
    g_expImages += expAdjust ? 1u : 0u;
    return true;
}

// Scratch for the constructor's readers (the camo set's camos.json): the frame thread's 16 KB row buffer, which
// nothing uses before the constructor ends. The constructor runs on a system thread with a small stack, so a
// reader keeps no large buffer there, and a heap block would be the system pool's.
char *OverridesConstructorScratch(size_t &capacity)
{
    capacity = sizeof(g_band);
    return reinterpret_cast<char *>(g_band);
}

void OverridesResetForLaunch()
{
    ResetForLaunch();
}

namespace
{
// The nuke site record (g_mapSites). map is in lower case. An entry of the file sets the value (the last line for
// a map counts); an entry learned from a map's entities is added only for a map the record does not hold, and never
// changes one. Writers take the lock (the database thread, and the constructor's read of the file); readers take
// none.
void SetMapSite(const char *map, LONG site, bool fromFile)
{
    while (InterlockedCompareExchange(&g_mapSitesLock, 1, 0) != 0)
        Sleep(0);
    const LONG count = g_mapSiteCount;
    LONG i = 0;
    for (; i < count; ++i)
        if (!std::strcmp(g_mapSites[i].map, map))
            break;
    if (i < count)
    {
        if (fromFile)
        {
            InterlockedExchange(&g_mapSites[i].site, site);
            InterlockedExchange(&g_mapSites[i].saved, 1);
        }
    }
    else if (count < static_cast<LONG>(MAX_MAP_SITES))
    {
        Copy(g_mapSites[count].map, sizeof(g_mapSites[count].map), map);
        g_mapSites[count].site = site;
        g_mapSites[count].saved = fromFile ? 1 : 0;
        __sync();
        InterlockedExchange(&g_mapSiteCount, count + 1);
        if (!fromFile)
            InterlockedExchange(&g_mapSitesDirty, 1);
    }
    InterlockedExchange(&g_mapSitesLock, 0);
}

// Reads the mode's mapsites.txt as the record: the mod folder's file, else the one at its old place,
// codxe:\mapsites.txt. Without either the record keeps what this plugin learned since it was loaded, and writes it
// to a new file in the mod folder (at the old place when there is no mod folder). Constructor only; no heap.
void ReadMapSites()
{
    g_mapSitesPath = MAP_SITES_PATH;
    if (GetFileAttributesA(MAP_SITES_PATH) == 0xFFFFFFFFu)
    {
        const DWORD legacy = GetFileAttributesA(LEGACY_MAP_SITES_PATH);
        const DWORD folder = GetFileAttributesA(MODE_MOD_FOLDER);
        if (legacy != 0xFFFFFFFFu && !(legacy & FILE_ATTRIBUTE_DIRECTORY))
        {
            g_mapSitesPath = LEGACY_MAP_SITES_PATH;
            Log("nuke site record: read from its old place %s; its place is now %s", LEGACY_MAP_SITES_PATH,
                MAP_SITES_PATH);
        }
        else if (folder == 0xFFFFFFFFu || !(folder & FILE_ATTRIBUTE_DIRECTORY))
            g_mapSitesPath = LEGACY_MAP_SITES_PATH;
    }
    HANDLE file = CreateFileA(g_mapSitesPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        const LONG count = g_mapSiteCount;
        for (LONG i = 0; i < count; ++i)
            InterlockedExchange(&g_mapSites[i].saved, 0);
        if (count)
            InterlockedExchange(&g_mapSitesDirty, 1);
        Log("nuke site record: %s not found (no map is refused in the lobby until its entities have been read); %u "
            "map(s) known from this session",
            g_mapSitesPath, static_cast<unsigned>(count));
        return;
    }
    const DWORD size = GetFileSize(file, nullptr);
    DWORD length = 0;
    const bool read = ReadFile(file, g_mapSitesText, sizeof(g_mapSitesText) - 1, &length, nullptr) != FALSE;
    CloseHandle(file);
    if (!read)
    {
        Log("nuke site record: %s could not be read", g_mapSitesPath);
        return;
    }
    if (size != INVALID_FILE_SIZE && size > length)
        Log("nuke site record: %s is larger than %u bytes; the rest is not read", g_mapSitesPath,
            static_cast<unsigned>(sizeof(g_mapSitesText) - 1));
    unsigned entries = 0, sites = 0;
    for (DWORD at = 0; at < length;)
    {
        DWORD end = at;
        while (end < length && g_mapSitesText[end] != '\n')
            ++end;
        char map[MAP_SITE_NAME];
        int site = 0;
        if (format::ParseMapSiteLine(g_mapSitesText + at, end - at, map, sizeof(map), site))
        {
            SetMapSite(map, site, true);
            ++entries;
            sites += site ? 1u : 0u;
        }
        at = end + 1;
    }
    Log("nuke site record: %u entr%s read from %s, %u with a nuke site; %u map(s) known", entries,
        entries == 1 ? "y" : "ies", g_mapSitesPath, sites, static_cast<unsigned>(g_mapSiteCount));
}

// Global Thermonuclear War on a map without a nuke site (TU24 addresses, read from its code). gtnw.gsc places the
// nuke crate on the entity with the targetname gtnw_zone; on a map without one its start fails and the load never
// ends ("Awaiting challenge"). Such a start is refused in the lobby, before anything loads, from the nuke site
// record (OverridesMapNukeSite; the custom-map start hooks ask it). This is the check behind that refusal, for a
// start the lobby could not decide (a map whose entities were never read) or that did not come from the lobby.
// The server spawn (0x822CBDE8) loads the map's zone, whose entities register on the database thread
// (OverridesNoteMapEnts), and then starts the game (0x822CA148 calls G_InitGame 0x822458B0). G_InitGame reads
// g_gametype (the game's pointer, 0x82F99550) for the first time in 0x82243FE8, which registers
// scr_<mode>_scorelimit and scr_<mode>_roundlimit, and next loads the mode's script (0x82261778 calls 0x82261358),
// where a script that is not found ends the start with Com_Error(1, "\x15" "Could not find script '%s'")
// (0x822A17F8). The hook on 0x82243FE8 runs on the server thread before both: when g_gametype is gtnw and the
// record says gtnw does not start on the map whose entities registered (for a map the record did not hold, that is
// what its entities just said), it ends the start the same way, with the same routine and error class, and the text
// the lobby's refusal shows. g_gametype is not changed: a start whose mode was switched
// to dm here was dropped by the client ("Our level fastfile is different from the server"). No map name is in this
// code: the answer is the record's. No heap.
typedef void (*GameStage_t)();
typedef void (*Com_Error_t)(int code, const char *format, ...);
const GameStage_t G_RegisterModeDvars = reinterpret_cast<GameStage_t>(0x82243FE8);
const Com_Error_t Com_Error = reinterpret_cast<Com_Error_t>(0x822A17F8);
void *const *const GAME_GAMETYPE_DVAR = reinterpret_cast<void *const *>(0x82F99550);
// The code the hook and the call were written against.
const unsigned ModeDvarsCode[8] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FF20,
                                   0x3FE082FA, 0x3D608202, 0x38800080, 0x38AB0AD0};
const unsigned ComErrorCode[10] = {0x7D8802A6, 0x482B6AE1, 0xF8A10020, 0xF8C10028, 0xF8E10030,
                                   0xF9010038, 0xF9210040, 0xF9410048, 0x9421FF80, 0x9081009C};
// The mode script's own call of it (0x82261398): bne +0x14; mr r4, r28; addi r5, r1, 0x50; li r3, 1; bl 0x822A17F8.
const unsigned ScriptErrorCode[5] = {0x409A0014, 0x7F84E378, 0x38A10050, 0x38600001, 0x48040451};
Detour G_RegisterModeDvars_Detour;
bool g_gtnwHooked = false;

// The string value of the game's g_gametype dvar (name +0, type +6: 7 string, current value +8), or null.
const char *GameGametype()
{
    void *const dvar = *GAME_GAMETYPE_DVAR;
    if (!dvar || !MmIsAddressValid(dvar))
        return nullptr;
    const unsigned char *const d = static_cast<const unsigned char *>(dvar);
    const char *const value = *reinterpret_cast<const char *const *>(d + 8);
    if (d[6] != 7u || !value || !MmIsAddressValid(const_cast<char *>(value)))
        return nullptr;
    return value;
}

void GtnwRefuseWithoutSite()
{
    const char *const mode = GameGametype();
    if (!mode || std::strcmp(mode, MODE_NAME) != 0)
        return;
    __sync();
    const LONG entities = g_mapEntsSite;
    if (entities < 0)
    {
        if (!g_gtnwUnseenLogged)
            Log("gtnw start not checked: no map entities have registered (a map without a nuke site is not refused)");
        g_gtnwUnseenLogged = true;
        return;
    }
    char map[MAP_SITE_NAME];
    const int record = format::MapFromEntsName(g_mapEntsName, map, sizeof(map)) ? OverridesMapNukeSite(map) : -1;
    if (record > 0 || (record < 0 && entities > 0))
        return;
    Log("gtnw refused on %s: %s; the start ends with the game's error, g_gametype is left as it is", g_mapEntsName,
        record == 0 ? "the nuke site record says 0 for this map" : "no gtnw_zone (no nuke site)");
    Com_Error(1, "\x15%s", OverridesNoNukeSiteText()); // does not return: the game leaves the start from here
}

void G_RegisterModeDvars_Hook()
{
    GtnwRefuseWithoutSite();
    G_RegisterModeDvars_Detour.GetOriginal<GameStage_t>()();
}

void InstallGtnwSiteCheck()
{
    g_gtnwHooked = false;
    const unsigned *const stage = reinterpret_cast<const unsigned *>(0x82243FE8);
    const unsigned *const error = reinterpret_cast<const unsigned *>(0x822A17F8);
    const unsigned *const call = reinterpret_cast<const unsigned *>(0x82261398);
    unsigned differs = 0u;
    if (std::memcmp(stage, ModeDvarsCode, sizeof(ModeDvarsCode)) != 0)
        differs = 0x82243FE8u;
    else if (std::memcmp(error, ComErrorCode, sizeof(ComErrorCode)) != 0)
        differs = 0x822A17F8u;
    else if (std::memcmp(call, ScriptErrorCode, sizeof(ScriptErrorCode)) != 0)
        differs = 0x82261398u;
    if (differs)
    {
        Log("gtnw nuke site check off: unexpected code at %08X (a gtnw start on a map without a nuke site is refused "
            "only in the lobby, for a map in the nuke site record)",
            differs);
        return;
    }
    G_RegisterModeDvars_Detour = Detour(G_RegisterModeDvars, G_RegisterModeDvars_Hook);
    G_RegisterModeDvars_Detour.Install();
    g_gtnwHooked = true;
    Log("gtnw nuke site check on: a gtnw start on a map without gtnw_zone is refused in the lobby when the map is in "
        "the nuke site record, else it ends with the game's error when the map's entities have loaded");
}
} // namespace

const char *OverridesNoNukeSiteText()
{
    return "Global Thermonuclear War is not supported on this map (no nuke site)";
}

// The nuke site record for map: 1 gtnw starts on it, 0 it does not, -1 the record does not hold the map.
int OverridesMapNukeSite(const char *map)
{
    char name[MAP_SITE_NAME];
    if (!map || !map[0] || std::strlen(map) >= sizeof(name))
        return -1;
    unsigned n = 0;
    for (; map[n]; ++n)
        name[n] = map[n] >= 'A' && map[n] <= 'Z' ? static_cast<char>(map[n] - 'A' + 'a') : map[n];
    name[n] = '\0';
    __sync();
    const LONG count = g_mapSiteCount;
    for (LONG i = 0; i < count; ++i)
        if (!std::strcmp(g_mapSites[i].map, name))
            return g_mapSites[i].site ? 1 : 0;
    return -1;
}

// Appends the maps the file does not hold yet to the record's file (ReadMapSites; a new file gets a heading first).
// What the file holds is left as it is. Frame thread; no heap.
void OverridesSaveMapSites()
{
    if (!g_mapSitesDirty || InterlockedExchange(&g_mapSitesDirty, 0) == 0)
        return;
    static char text[MAX_MAP_SITES * (MAP_SITE_NAME + 4) + 320];
    HANDLE file = CreateFileA(g_mapSitesPath, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    const DWORD size = file != INVALID_HANDLE_VALUE ? GetFileSize(file, nullptr) : INVALID_FILE_SIZE;
    int at = 0;
    bool ready = size != INVALID_FILE_SIZE;
    if (ready && !size)
        at = _snprintf_s(text, sizeof(text), _TRUNCATE,
                         "# Global Thermonuclear War: the maps it starts on. One line per map:\r\n"
                         "# <map> 1  the mode starts on the map;  <map> 0  it is refused in the lobby.\r\n"
                         "# CodXe IW5 adds a map that is not listed when the map loads (1 when its entities hold\r\n"
                         "# a nuke site) and never changes a line. Edit a line to change the answer.\r\n");
    else if (ready)
    {
        char last = '\n';
        DWORD got = 0;
        ready = SetFilePointer(file, static_cast<LONG>(size - 1), nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
                ReadFile(file, &last, 1, &got, nullptr) && got == 1;
        if (ready && last != '\n')
            at = _snprintf_s(text, sizeof(text), _TRUNCATE, "\r\n");
    }
    const LONG count = g_mapSiteCount;
    unsigned added = 0;
    for (LONG i = 0; ready && i < count && static_cast<size_t>(at) + MAP_SITE_NAME + 4 < sizeof(text); ++i)
    {
        if (g_mapSites[i].saved)
            continue;
        const int n = _snprintf_s(text + at, sizeof(text) - at, _TRUNCATE, "%s %d\r\n", g_mapSites[i].map,
                                  g_mapSites[i].site ? 1 : 0);
        if (n < 0)
            break;
        at += n;
        ++added;
    }
    const bool written = ready && at > 0 && WriteAll(file, text, static_cast<DWORD>(at));
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    for (LONG i = 0; written && i < count; ++i)
        InterlockedExchange(&g_mapSites[i].saved, 1);
    if (written)
        Log("nuke site record: %u map(s) added to %s", added, g_mapSitesPath);
    else if (!g_mapSitesWriteLogged)
        Log("nuke site record: %s could not be written (a map learned now is known until the plugin unloads)",
            g_mapSitesPath);
    g_mapSitesWriteLogged = g_mapSitesWriteLogged || !written;
}

Overrides::Overrides()
{
    ResetForLaunch();
    // The mods in the order their zones load: the base mods, then the active mod.
    const bool haveActive = Config::GetActiveMod()[0] != '\0';
    g_modCount = Config::GetModCount() < MAX_MODS ? Config::GetModCount() : MAX_MODS;
    for (unsigned i = 0; i < g_modCount; ++i)
    {
        ModEntry &mod = g_mods[i];
        Copy(mod.name, sizeof(mod.name), Config::GetMod(i));
        mod.active = haveActive && i + 1 == g_modCount;
        if (mod.active)
            Copy(mod.zone, sizeof(mod.zone), "mod");
        else
            _snprintf_s(mod.zone, sizeof(mod.zone), _TRUNCATE, "mod_base%u", i + 1);
    }
    // The folders are read the other way round, the active mod first and then the base mods from the last to the
    // first: a file two mods carry is taken from the mod that wins, and the other mod's copy is not read.
    for (unsigned k = g_modCount; k-- > 0;)
    {
        ModEntry &mod = g_mods[k];
        g_readingMod = k;
        g_hiddenFiles = 0;
        const std::string root = filesystem::JoinPath(MOD_DIR, mod.name); // <mods>\<mod>
        const unsigned files = g_fileCount, rawfiles = g_rawfileCount, tables = g_tableCount, images = g_imageFileCount;
        const unsigned leftAlone = g_leftAlone;
        if (mod.active)
        {
            Copy(g_modName, sizeof(g_modName), mod.name);
            Copy(g_dumpList, sizeof(g_dumpList), filesystem::JoinPath(root.c_str(), "imagedump.txt").c_str());
        }
        const DWORD attributes = GetFileAttributesA(root.c_str());
        if (attributes == static_cast<DWORD>(-1) || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            // A name in codxe.json (active_mod or base_mods) with no folder under mods\: the player is told once.
            Log("%s %s: no folder %s; nothing is taken from it", mod.active ? "active mod" : "base mod", mod.name,
                root.c_str());
            char text[64];
            _snprintf_s(text, sizeof(text), _TRUNCATE, "Mod folder %s not found", mod.name);
            xbox::NoticeOnce(xbox::NOTICE_MOD_FOLDER, text);
            continue;
        }
        ReadModFolder(root, std::string());
        Log("%s %s: files=%u rawfiles=%u stringtables=%u images=%u modff=%u",
            mod.active ? "mod folder" : "base mod folder", root.c_str(), g_fileCount - files, g_rawfileCount - rawfiles,
            g_tableCount - tables, g_imageFileCount - images, mod.fastfile[0] ? 1u : 0u);
        if (g_hiddenFiles)
            Log("base mod %s: %u file(s) not used, a mod that comes after it has them too", mod.name, g_hiddenFiles);
        if (g_leftAlone - leftAlone)
            Log("mod folder: %u note or script data file(s) left alone (README*, *.md, top-level *.txt, scriptdata/)",
                g_leftAlone - leftAlone);
    }
#if defined(IW5_NORMAL_FILE_RUNTIME_PROFILE)
    if (g_scriptCount)
        Log("mod scripts: %u of %u .gscbin file(s) served at asset registration", g_scriptServed, g_scriptCount);
#endif
    if (g_modCount > 1)
    {
        // What the game will load, in order: each zone's assets replace those of the zones before it.
        for (unsigned i = 0; i < g_modCount; ++i)
            if (g_mods[i].fastfile[0])
                Log("zone %s is mod.ff of %s %s", g_mods[i].zone, g_mods[i].active ? "the active mod" : "base mod",
                    g_mods[i].name);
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
    if (g_scriptServed)
        CheckScriptMemoryCode();
    CheckKeepModCode();
    ReadMapSites();
    InstallGtnwSiteCheck();
    CamoSetRead();
    WeaponPacksRead();
    // Images take no memory: a file is tiled from a 16 KB row buffer straight into the texture. (This constructor
    // runs on a system thread, so a block taken here comes out of the system pool, which the dashboard, the guide and
    // Xbox Live sign-in share; the title pool is not this thread's to take from.)
    // Write states for the files found: the fallback records for now; the image cache's fill (PMem_Init, title start)
    // gives every file one in title memory when it takes the cache.
    if (MaterializeImages(g_imageFallback, IMAGE_STATES_FALLBACK) < g_imageFileCount)
        Log("images: %u file(s) found; %u have write states until the image cache is taken at title start (without "
            "it the rest are not used)",
            g_imageFileCount, g_imageCount);
    InstallStreamHook();
    if (g_streamHooked)
        InstallPoolRangeHook();
    InstallHeaderHook();
    {
        MemoryCounters counters = {};
        counters.length = sizeof(counters);
        if (g_imageCount && MmQueryStatistics(&counters) >= 0)
            Log("images: %u file(s), no memory taken for them (process type %u; free now: system pool %u pages, title "
                "pool %u pages); stream hook %s",
                g_imageCount, static_cast<unsigned>(KeGetCurrentProcessType()),
                static_cast<unsigned>(counters.systemAvailablePages),
                static_cast<unsigned>(counters.titleAvailablePages), g_streamHooked ? "on" : "off");
    }
    __sync();
    InterlockedExchange(&g_serveReady, 1);
    InterlockedExchange(&g_imagesLive, 1);
}

// The mode table, match rules enum and gametype list get their own fields back when they still point at this
// module's copies. The custom-map menu applies them whether or not the overrides module is on, so its teardown calls
// this too; a second call finds nothing to put back.
unsigned OverridesRestoreGametypeAssets()
{
    unsigned restored = 0;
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
    if (g_modeDescriptionEntry && MmIsAddressValid(g_modeDescriptionEntry) &&
        g_modeDescriptionEntry->value == g_modeDescription)
    {
        g_modeDescriptionEntry->value = g_modeDescriptionStock;
        ++restored;
    }
    return restored;
}

namespace
{
// Why the game will not run CodXe's (or the active mod's) gtnw script, or null when it will: the overrides module is
// on and gtnw.gscbin was read and accepted when the plugin started. Decided from what was read at start and the same
// for the whole launch. It is not decided from the zone script the registration was given: the game keeps its own
// copy of that asset, and the zone's record no longer shows the mod's script afterwards (a launch that served the
// script was told it had not).
const char *GtnwScriptMissing()
{
    if (!g_serveReady)
        return "the overrides module is left out";
    for (unsigned i = 0; i < g_scriptServed; ++i)
        if (SameNameNoCase(g_scripts[i].name, GtnwScriptName))
            return nullptr;
    return "gtnw.gscbin is missing or was refused";
}

// True when the server may run gtnw. The game's own gtnw script does not get a match started (the load hangs), so
// without the served script gtnw stays out of the server's gametype list: the server would run dm for it, as it does
// for any gametype not in the list. A lobby start of gtnw is refused before that, with a notification
// (PickerGtnwUnavailable in the custom-map start hook). The menu zone, mode row and match rules entry do not depend
// on this.
bool GtnwOffered()
{
    const char *const missing = GtnwScriptMissing();
    if (!missing)
        return true;
    if (!g_gtnwMissingLogged)
        Log("gtnw left out of the server's gametype list: its script is not served (%s); a gtnw start is refused in "
            "the lobby",
            missing);
    g_gtnwMissingLogged = true;
    return false;
}
} // namespace

bool OverridesGtnwScriptServed()
{
    return GtnwScriptMissing() == nullptr;
}

Overrides::~Overrides()
{
    // Images first, before anything else is taken down: no image path starts after this line (the frame thread's
    // passes, the registration note, the stream hook), a write that is under way stops at its next read, the hook is
    // taken out, and the paths that are inside get time to leave. Nothing is written into a texture or read from a
    // stream record after that. The wait is bounded, because at a title exit a thread can have gone with the title.
    // There is no worker thread and no block of memory to give back.
    InterlockedExchange(&g_imagesLive, 0);
    if (g_streamHooked)
    {
        StreamFlush_Detour.Remove();
        SetStreamPart_Detour.Remove();
    }
    if (g_poolRangeHooked)
        PoolAddRange_Detour.Remove();
    g_poolRangeHooked = false;
    if (g_headerHooked)
        HeaderBuild_Detour.Remove();
    g_headerHooked = false;
    g_streamHooked = false;
    unsigned imageWait = 0;
    for (; g_imageInside != 0 && imageWait < 200u; ++imageWait)
        Sleep(10);
    if (!g_imageInside)
        EndDirect();
    // (states in title memory are not touched here: at a title exit that memory can be gone; the next launch's
    // constructor starts from the fallback records)
    for (unsigned i = 0; g_images == g_imageFallback && i < g_imageCount; ++i)
    {
        g_images[i].watch = nullptr;
        g_images[i].pending = nullptr;
    }
    std::memset(g_watchLists, 0, sizeof(g_watchLists));
    codxe_log::Print("[codxe][IW5][Overrides] teardown: images stopped (waited %u ms, inside %d)\n", imageWait * 10u,
                     static_cast<int>(g_imageInside));
    InterlockedExchange(&g_serveReady, 0);
    if (g_gtnwHooked)
        G_RegisterModeDvars_Detour.Remove();
    g_gtnwHooked = false;
    // A repointed rawfile or string table that still points at this module's data gets its own fields back, so a
    // title that keeps running after the plugin is taken down never reads plugin memory. The data itself is left
    // allocated (a title that exits needs nothing back) and freed when the module is built for the next launch.
    // The mode table first: its copy with the gtnw row may stand on a mod's table, which the loop below puts back.
    // The weapon packs' copies first: they may stand on a mod's statsTable, which the loop below puts back.
    WeaponPacksTeardown();
    CamoSetTeardown();
    unsigned restored = OverridesRestoreGametypeAssets();
    for (unsigned i = 0; i < g_rawfileCount; ++i)
    {
        RawOverride &o = g_rawfiles[i];
        for (unsigned k = 0; k < ASSET_COPIES; ++k)
        {
            const RawStock &h = o.held[k];
            if (h.asset && MmIsAddressValid(h.asset) && h.asset->buffer == reinterpret_cast<const char *>(o.stream) &&
                (!h.buffer || MmIsAddressValid(const_cast<char *>(h.buffer))))
            {
                h.asset->buffer = h.buffer;
                h.asset->len = h.length;
                h.asset->compressedLen = h.compressed;
                ++restored;
            }
        }
    }
    for (unsigned i = 0; i < g_tableCount; ++i)
    {
        TableOverride &o = g_tables[i];
        for (unsigned k = 0; k < ASSET_COPIES; ++k)
        {
            const TableStock &h = o.held[k];
            if (h.asset && MmIsAddressValid(h.asset) && h.asset->values == o.cells &&
                (!h.values || MmIsAddressValid(h.values)))
            {
                h.asset->values = h.values;
                h.asset->rowCount = h.rows;
                h.asset->columnCount = h.columns;
                ++restored;
            }
        }
    }
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        for (unsigned k = 0; k < SCRIPT_ZONES; ++k)
        {
            ScriptAsset *z = o.zone[k];
            if (!z || !MmIsAddressValid(z) || z->buffer != o.asset.buffer || !z->bytecode ||
                !MmIsAddressValid(z->bytecode))
                continue;
            if (o.placed[k])
            {
                // The zone's own bytecode was not written; its fields are enough.
                if (z->bytecode != o.placed[k])
                    continue;
            }
            else
                std::memcpy(z->bytecode, o.backup + k * static_cast<size_t>(o.asset.bytecodeLen),
                            static_cast<size_t>(o.asset.bytecodeLen));
            *z = o.stock[k];
            ++restored;
        }
        // A kept asset that took the mod's script at the first map script gets its own fields back. An added script
        // asset stays: its name, buffer and bytecode are in the game's script memory.
        ScriptAsset *const pool = o.pool;
        if (pool && o.poolPlaced && MmIsAddressValid(pool) && pool->bytecode == o.poolPlaced &&
            pool->buffer == o.asset.buffer)
        {
            *pool = o.stockPool;
            ++restored;
        }
    }
    if (restored)
        DiagPrint("[codxe][IW5][Overrides] teardown: %u repointed assets put back\n", restored);
    // The mod's rawfiles, tables and scripts (heap blocks of the constructor's system thread) are given back now, not
    // when the next launch builds the module: the module can be unloaded between titles, and whatever it holds then
    // stays taken until a reboot. Nothing of the title points at them any more (put back above).
    if (!g_imageInside)
        ResetForLaunch();
}

namespace
{
bool MapImageCovers(const ImageAsset *asset)
{
    const char *const name = asset && asset->name ? asset->name : nullptr;
    unsigned cursor = 0;
    for (int i = NextImageNamed(name, cursor); i >= 0; i = NextImageNamed(name, cursor))
    {
        const ImageOverride *const o = ImageStateOf(i);
        if (o && o->map[0] && o->registered == asset)
            return true;
    }
    return false;
}
} // namespace

// hook-path begin (usermaps.cpp's asset registration hook calls this; no heap use until hook-path end)
void OverridesNoteMapImage(const char *map, const char *name, const void *image, bool loaded)
{
    unsigned cursor = 0;
    for (int i = NextImageNamed(name, cursor); i >= 0; i = NextImageNamed(name, cursor))
    {
        ImageOverride *const state = ImageStateOf(i);
        if (!state)
            continue;
        ImageOverride &o = *state;
        if (o.map[0] && SameNameNoCase(o.map, map))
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
// a 2D or cube texture (OverridesApplyPendingImages), before the periodic pass, which waits for an idle database. A
// streamed image (a sky cube too) is followed from then on instead. A per-map image of that name keeps it. No heap,
// no file access.
void OverridesApplyRegisteredImage(const char *name, const void *registered)
{
    if (!name || !registered || !g_imagesLive)
        return;
    unsigned cursor = 0;
    for (int i = NextImageNamed(name, cursor); i >= 0; i = NextImageNamed(name, cursor))
    {
        const ImageOverride *const o = ImageStateOf(i);
        if (o && o->map[0] && o->registered == registered)
            return;
    }
    cursor = 0;
    for (int i = NextImageNamed(name, cursor); i >= 0; i = NextImageNamed(name, cursor))
    {
        ImageOverride *const state = ImageStateOf(i);
        if (!state || state->map[0])
            continue;
        ImageOverride &o = *state;
        o.pendingTick = GetTickCount();
        o.pendingFrames = 0;
        o.pending = registered;
        return;
    }
}
namespace
{
// How TU24 keeps script code (read from its code):
//
//   The script memory is a 2 MB block managed like the zone memory: at 0x8388CEB8 the address of the block, then two
//   stacks of 0x10C bytes (name, allocation count, position, 32 allocations). 0x82333808 answers that address and
//   the size 0x200000. The bottom stack's position is at 0x8388CEC4 and grows up, the top stack's at 0x8388CFD0 and
//   grows down, both as offsets into the block. A zone takes its script block from one stack when its load starts
//   (0x821EDA60, block type 2: alignment 0x1000, protection 4, memory 3): zones loaded with class (alloc flags) 1, 8
//   or 0x10 from the bottom, all others (maps, menus) from the top. 0x821F364C writes that choice to 0x8292CD8C
//   before the zone's allocations. The zone's record (0x82C23E18 + index * 0x8C) keeps the name at +0xC and the
//   class at +0x4C.
//
//   Only class 1 stays for the launch (code, common, patch, and the mods' and weapon packs' zones): no load call has
//   1 in its free mask. Class 8 is the map's loading screen zone, <map>_load (0x82171ED8 loads it before the map's
//   zone). It sits on the bottom stack above the zones that stay. The game frees it with mask 0x18 when the client
//   has its first snapshot (0x82165B08), at a disconnect and at the next map. Freeing a zone (0x823334B8) sets the
//   stack's mark back to where that zone began and gives the memory above it to the image streamer. So bottom
//   memory taken while a map loads lies above <map>_load and is lost seconds into the match. A build that placed
//   scripts there ran them from freed memory until an image was streamed over them (the console stopped in the
//   script machine about 9 s after the spawn). Memory that must stay is taken while a class 1 zone is loading: it
//   is then part of that zone's own allocation, below everything that comes and goes.
//
//   PMem_Alloc (0x823335F0: size, alignment, protection, memory) takes memory 3 from the stack 0x8292CD8C names
//   (0x821EFC90 reads it on the database thread), commits the pages and moves the position. When the two positions
//   would cross, it ends the game with an error, so the room is checked here first.
//
//   The script machine keeps every code position as an offset from the block and refuses an offset of 2 MB or more
//   (0x822B1880): script bytecode must lie inside this memory.
//
//   The asset registration (0x821EF3F0) gives a new entry the zone index at 0x82A3BA24 (the zone that is loading) and
//   takes it from the free list at 0x82891F74 (0x821EE410); an empty list ends the game with an error.
struct ScriptCodeCheck
{
    uint32_t address;
    uint32_t words[8];
    unsigned count;
};
const ScriptCodeCheck SCRIPT_MEMORY_CODE[] = {
    // PMem_Alloc: mflr r12; bl __savegprlr; stwu r1, -0xA0(r1); mr r25, r3; mr r29, r4; mr r23, r5; mr r31, r6;
    // cmpwi cr6, r6, 3
    {0x823335F0, {0x7D8802A6, 0x48224CD1, 0x9421FF60, 0x7C791B78, 0x7C9D2378, 0x7CB72B78, 0x7CDF3378, 0x2F060003}, 8},
    // its stack on the database thread: bl 0x821EFC90
    {0x82333670, {0x4BEBC621}, 1},
    // stack = memory + 4 + 0x10C * choice, its position at + 8; the top stack's position at memory + 0x118
    {0x82333684, {0x1D63010C, 0x7D6BF214, 0x3D400000, 0x3B6B0004, 0x6158FFFF, 0x395DFFFF, 0x816B000C, 0x2B030000}, 8},
    {0x823336B0, {0x813E0118}, 1},
    // 0x821EFC90: lis r11, 0x8293; lwz r3, -0x3274(r11) (0x8292CD8C); blr
    {0x821EFC90, {0x3D608293, 0x806BCD8C, 0x4E800020}, 3},
    // 0x82333808: the size 0x200000 and the block at 0x8388CEB8
    {0x82333808, {0x3D608389, 0x3D400020, 0x91430000, 0x806BCEB8, 0x4E800020}, 5},
    // the zone load writes the stack choice: lis r29, 0x8293; mr r3, r30; stw r11, -0x3274(r29)
    {0x821F364C, {0x3FA08293, 0x7FC3F378, 0x917DCD8C}, 3},
    // the registration's zone index: lis r11, 0x82A4; lis r9, 0x825A; addi r29, r11, -0x45DC (0x82A3BA24)
    {0x821EF4D4, {0x3D6082A4, 0x3D20825A, 0x3BABBA24}, 3},
    // the entry allocation's free list: lis r29, 0x8289; ...; lwz r31, 0x1F74(r29)
    {0x821EE410, {0x7D8802A6, 0x48369EC5, 0x9421FF80, 0x3FA08289, 0x7C7E1B78, 0x7C9C2378, 0x83FD1F74, 0x2B1F0000}, 8},
    // the zone load keeps the class in the record and picks the stack by it: stw r24, 0x4C(r31); ...; cmpwi r24, 1;
    // ...; beq; cmpwi r24, 8; beq
    {0x821F361C, {0x931F004C, 0x396B0001, 0x2F180001, 0x91766394, 0x9B3A82BC, 0x419A0018, 0x2F180008, 0x419A0010}, 8},
    // cmpwi r24, 0x10; mr r11, r25; bne
    {0x821F363C, {0x2F180010, 0x7F2BCB78, 0x409A0008}, 3},
    // the registration reads a zone's class at record + 0x4C, records of 0x8C bytes: addi r9, r28, 0x4C;
    // mulli r8, r11, 0x8C
    {0x821EF654, {0x393C004C, 0x1D0B008C}, 2},
};
typedef void *(*ScriptMemoryAlloc_t)(unsigned size, unsigned alignment, unsigned protection, unsigned memory);
const ScriptMemoryAlloc_t ScriptMemoryAlloc = reinterpret_cast<ScriptMemoryAlloc_t>(0x823335F0);
const uint32_t *const SCRIPT_MEMORY_BLOCK = reinterpret_cast<const uint32_t *>(0x8388CEB8);
const volatile uint32_t *const SCRIPT_MEMORY_BOTTOM = reinterpret_cast<const volatile uint32_t *>(0x8388CEC4);
const volatile uint32_t *const SCRIPT_MEMORY_TOP = reinterpret_cast<const volatile uint32_t *>(0x8388CFD0);
volatile int *const ZONE_ALLOC_STACK = reinterpret_cast<volatile int *>(0x8292CD8C);
volatile int *const LOADING_ZONE_INDEX = reinterpret_cast<volatile int *>(0x82A3BA24);
const volatile uint32_t *const ASSET_ENTRY_FREE = reinterpret_cast<const volatile uint32_t *>(0x82891F74);
const uint32_t ZONE_RECORDS = 0x82C23E18; // one record per zone index
const uint32_t ZONE_RECORD_BYTES = 0x8C;
const uint32_t ZONE_RECORD_NAME = 0xC;   // 64 bytes
const uint32_t ZONE_RECORD_CLASS = 0x4C; // the alloc flags the zone was loaded with
const int ZONE_RECORD_LIMIT = 64;        // an index at or above this is not read
const int ZONE_CLASS_STAYS = 1;          // the one class no load call frees
const uint32_t SCRIPT_MEMORY_SIZE = 0x200000;
const unsigned SCRIPT_ALIGNMENT = 32;  // the zone loader aligns each script's bytecode
const unsigned SCRIPT_PROTECTION = 4;  // the zones' script blocks
const unsigned SCRIPT_MEMORY_TYPE = 3; // PMem_Alloc's script memory
const uint32_t PAGE_SLACK = 0x10000;   // PMem_Alloc may move to the next 64 KB page when the protection differs
// What must stay free after a placement: for the arena (bottom, kept for the launch), the zones of a map and larger
// maps later (a match on a stock map leaves about 512 KB free); for a script placed with a map zone, that map's
// later zones only.
const uint32_t RESERVE_FOR_LAUNCH = 256 * 1024;
const uint32_t RESERVE_FOR_ZONE = 128 * 1024;
// What the stock zones that stay take from the bottom (patch_mp 640 KB and common_mp 768 KB). When the arena is
// taken before all of them are in, the rest of this is kept free as well.
const uint32_t STOCK_BOTTOM_BYTES = 1408 * 1024;
// The most the arena takes, whatever the mod folders hold. Scripts that do not fit are refused one by one.
const uint32_t ARENA_MAX_BYTES = 256 * 1024;
const DWORD MAP_CHECK_GAP_MS = 10000;   // no map script for this long: the next one belongs to a new map load
const DWORD SNAPSHOT_SETTLE_MS = 2000;  // the game frees <map>_load right after the first snapshot
const uint32_t CONNECTION_ACTIVE = 10;  // the client's connection state once it has its first snapshot (0x82165B58)
const char MAP_SCRIPT_PREFIX[] = "maps/mp/mp_";

bool g_scriptMemoryChecked = false; // SCRIPT_MEMORY_CODE matched (constructor)
// The zone load's replace flag (sub_821F30A8 sets it from the load's mode, 1 only for mode 1; sub_821F2F38 clears
// it): with 0 the registration (sub_821EF3F0) lets a zone replace a loaded asset only for the types its allow list
// (sub_821EF038) passes, light defs and impact fx, queued in g_copyInfo (sub_821EE8B8) and copied when the load ends.
const volatile int *const LOAD_REPLACE_FLAG = reinterpret_cast<const volatile int *>(0x82A3BA2C);
const ScriptCodeCheck KEEP_MOD_CODE[] = {
    // the allow list: lis r11, 0x82A4; mr r10, r4; lwz r11, -0x45D4(r11); cmplwi r11, 0; bne; cmpwi r3, 0x14; beq;
    // cmpwi r3, 0x1E
    {0x821EF038, {0x3D6082A4, 0x7C8A2378, 0x816BBA2C, 0x2B0B0000, 0x409A0020, 0x2F030014, 0x419A0010, 0x2F03001E}, 8},
    // the registration reads the loading zone's index at 0x82A3BA24 and zone records of 0x8C bytes:
    // lwz r11, 0(r29); mulli r10, r9, 0x8C; addi r9, r28, 0x4C; mulli r8, r11, 0x8C
    {0x821EF64C, {0x817D0000, 0x1D49008C, 0x393C004C, 0x1D0B008C}, 4},
};
bool g_keepModChecked = false; // KEEP_MOD_CODE matched (constructor)
unsigned g_keepModLines = 0;   // lines OverridesKeepModAsset has logged this launch
// The first map script of the launch has registered: the zones that stay are all loaded by then.
volatile LONG g_mapScriptSeen = 0;
// The script arena: script memory CodXe takes once per launch while a class 1 zone is loading, for the .gscbin files
// that need memory of their own (a script no zone carries, a replacement longer than the zone's script). Scripts
// are placed in it later with no call into the game. base is written last and read by the frame thread's watch.
struct ScriptArena
{
    unsigned char *volatile base;
    uint32_t size;
    uint32_t used;
    uint32_t end; // the arena's end as an offset into the script memory: the bottom mark never goes below it
    int zone;     // the class 1 zone it was taken with; an added script asset is registered under it
};
ScriptArena g_arena = {};
const char *g_arenaRefusal = nullptr; // why the arena was refused (it is not tried again this launch)
int g_arenaNeed = -1;                 // what the mod folders' scripts need together, or -1 when not counted yet
bool g_arenaLost = false;             // the loss was logged and the player told
unsigned g_arenaIntactLines = 0;
DWORD g_mapScriptTick = 0;   // the last map script's registration (database thread)
DWORD g_activeTick = 0;      // the frame thread's watch: when the connection became active, or 0
bool g_activeChecked = false;
DWORD g_watchTick = 0;
// Scripts a mod's zone registered (any name), for openfile's question which mod a script belongs to.
struct ModZoneScript
{
    const ScriptAsset *asset;
    const unsigned char *bytecode;
    int length;
    unsigned char mod;
};
const unsigned MAX_MOD_ZONE_SCRIPTS = 128;
ModZoneScript g_modZoneScripts[MAX_MOD_ZONE_SCRIPTS];
volatile LONG g_modZoneScriptCount = 0;

bool IsMapScript(const char *name)
{
    for (unsigned i = 0; MAP_SCRIPT_PREFIX[i]; ++i)
    {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c == '\\')
            c = '/';
        if (c != MAP_SCRIPT_PREFIX[i])
            return false;
    }
    return true;
}

// The class of the zone that is loading, or 0 when none is or the game's code is not the TU24 code.
int LoadingZoneClass()
{
    const int index = *LOADING_ZONE_INDEX;
    if (!g_scriptMemoryChecked || index <= 0 || index >= ZONE_RECORD_LIMIT)
        return 0;
    return *reinterpret_cast<const volatile int *>(ZONE_RECORDS + static_cast<uint32_t>(index) * ZONE_RECORD_BYTES +
                                                   ZONE_RECORD_CLASS);
}

// Takes size bytes of the game's script memory from the stack of the zone that is loading, so the memory is part of
// that zone's allocation and goes or stays with it. From the bottom stack only a class 1 zone is accepted: the
// other bottom zones are freed in the middle of a match. Null, with the reason, when the memory does not hold it
// with reserve bytes left over. freeAfter receives what stays free. Database thread, inside the asset registration
// (the zone loader takes no script memory there); no heap.
unsigned char *TakeScriptMemory(unsigned size, uint32_t reserve, uint32_t &freeAfter, const char *&reason)
{
    freeAfter = 0;
    reason = nullptr;
    if (!g_scriptMemoryChecked)
    {
        reason = "the script memory code is not the TU24 code";
        return nullptr;
    }
    const uint32_t bottom = *SCRIPT_MEMORY_BOTTOM, top = *SCRIPT_MEMORY_TOP;
    const bool fromBottom = *ZONE_ALLOC_STACK == 0;
    if (fromBottom && LoadingZoneClass() != ZONE_CLASS_STAYS)
    {
        reason = "the zone that is loading takes bottom script memory and does not stay loaded";
        return nullptr;
    }
    if (!*SCRIPT_MEMORY_BLOCK || top > SCRIPT_MEMORY_SIZE || bottom > top || size == 0 || size > top - bottom)
    {
        reason = "the script memory does not read as expected";
        return nullptr;
    }
    const uint32_t start =
        fromBottom ? (bottom + SCRIPT_ALIGNMENT - 1) & ~(SCRIPT_ALIGNMENT - 1) : (top - size) & ~(SCRIPT_ALIGNMENT - 1);
    const uint32_t used = fromBottom ? start + size - bottom : top - start;
    if (start < bottom || start + size > top || top - bottom < used + PAGE_SLACK + reserve)
    {
        freeAfter = top - bottom > used ? top - bottom - used : 0;
        reason = "the script memory would keep less free than a map needs";
        return nullptr;
    }
    unsigned char *const memory =
        static_cast<unsigned char *>(ScriptMemoryAlloc(size, SCRIPT_ALIGNMENT, SCRIPT_PROTECTION, SCRIPT_MEMORY_TYPE));
    const uint32_t block = *SCRIPT_MEMORY_BLOCK;
    const uint32_t at = reinterpret_cast<uint32_t>(memory);
    if (!memory || at < block || at - block >= SCRIPT_MEMORY_SIZE || size > SCRIPT_MEMORY_SIZE - (at - block))
    {
        reason = "the game's allocation did not answer inside the script memory";
        return nullptr;
    }
    freeAfter = *SCRIPT_MEMORY_TOP - *SCRIPT_MEMORY_BOTTOM;
    return memory;
}

uint32_t Crc32(const unsigned char *data, size_t length)
{
    uint32_t crc = ~0u;
    for (size_t i = 0; i < length; ++i)
    {
        crc ^= data[i];
        for (unsigned k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

// What a script takes in the arena: its bytecode, its compressed source and its name (a script that replaces a zone's
// script leaves the source out, so this is the larger case), each allocation on a 32-byte boundary.
uint32_t ArenaBytes(const ScriptOverride &o)
{
    const uint32_t bytecode = (static_cast<uint32_t>(o.asset.bytecodeLen) + 3u) & ~3u;
    const uint32_t source = o.asset.compressedLen > 0 ? static_cast<uint32_t>(o.asset.compressedLen) : 0u;
    const uint32_t name = static_cast<uint32_t>(std::strlen(o.name)) + 1u;
    return (bytecode + source + name + SCRIPT_ALIGNMENT - 1) & ~(SCRIPT_ALIGNMENT - 1);
}

// Takes the arena, once per launch, at the first script a class 1 zone registers after the mod folders were read
// (common_mp's scripts register a few seconds into the launch). The size is what all the mods' .gscbin files would
// need if each needed memory of its own: whether a replacement is longer than the zone's script is not known before
// that zone's script registers, and a script no zone carries not before the first map. Map scripts are left out
// (a longer one is placed with its map's zone). No .gscbin files: no arena, no memory taken. Database thread,
// inside the asset registration; no heap.
void ReserveScriptArena()
{
    if (g_arena.base || g_arenaRefusal || g_arenaNeed == 0 || *ZONE_ALLOC_STACK != 0 ||
        LoadingZoneClass() != ZONE_CLASS_STAYS)
        return;
    if (g_arenaNeed < 0)
    {
        uint32_t need = 0;
        for (unsigned i = 0; i < g_scriptServed; ++i)
            if (g_scripts[i].asset.bytecodeLen > 0 && !IsMapScript(g_scripts[i].name))
                need += ArenaBytes(g_scripts[i]);
        need = (need + 0xFFFu) & ~0xFFFu;
        g_arenaNeed = static_cast<int>(need < ARENA_MAX_BYTES ? need : ARENA_MAX_BYTES);
        if (g_arenaNeed == 0)
            return;
    }
    const uint32_t size = static_cast<uint32_t>(g_arenaNeed);
    const uint32_t before = *SCRIPT_MEMORY_BOTTOM;
    const uint32_t stock = before < STOCK_BOTTOM_BYTES ? STOCK_BOTTOM_BYTES - before : 0;
    const int zone = *LOADING_ZONE_INDEX;
    const char *const zoneName =
        reinterpret_cast<const char *>(ZONE_RECORDS + static_cast<uint32_t>(zone) * ZONE_RECORD_BYTES + ZONE_RECORD_NAME);
    uint32_t freeAfter = 0;
    const char *reason = nullptr;
    unsigned char *const memory = TakeScriptMemory(size, RESERVE_FOR_LAUNCH + stock, freeAfter, reason);
    if (!memory)
    {
        g_arenaRefusal = reason;
        Log("scripts: no arena of %u bytes in zone %.63s: %s (%u bytes free); new and longer .gscbin scripts are "
            "refused this launch",
            static_cast<unsigned>(size), zoneName, reason, static_cast<unsigned>(freeAfter));
        return;
    }
    g_arena.size = size;
    g_arena.used = 0;
    g_arena.end = reinterpret_cast<uint32_t>(memory) - *SCRIPT_MEMORY_BLOCK + size;
    g_arena.zone = zone;
    __sync();
    g_arena.base = memory;
    Log("scripts: arena of %u bytes at offset %u in zone %.63s (class %d, index %d); bottom %u -> %u, top %u, %u bytes "
        "free",
        static_cast<unsigned>(size), static_cast<unsigned>(g_arena.end - size), zoneName, LoadingZoneClass(), zone,
        static_cast<unsigned>(before), static_cast<unsigned>(*SCRIPT_MEMORY_BOTTOM),
        static_cast<unsigned>(*SCRIPT_MEMORY_TOP), static_cast<unsigned>(freeAfter));
}

// The arena is the game's to keep as long as the bottom mark is not below its end.
bool ArenaMarkIntact()
{
    return *SCRIPT_MEMORY_BLOCK && *SCRIPT_MEMORY_BOTTOM >= g_arena.end && *SCRIPT_MEMORY_BOTTOM <= SCRIPT_MEMORY_SIZE;
}

// size bytes of the arena on a 32-byte boundary, or null with the reason. No call into the game.
unsigned char *ArenaTake(uint32_t size, const char *&reason)
{
    reason = nullptr;
    if (!g_arena.base)
    {
        reason = g_arenaRefusal ? g_arenaRefusal
                                : "no script arena: no zone that stays loaded registered a script after CodXe started";
        return nullptr;
    }
    if (!ArenaMarkIntact())
    {
        reason = "the game gave the script arena's memory back";
        return nullptr;
    }
    const uint32_t start = (g_arena.used + SCRIPT_ALIGNMENT - 1) & ~(SCRIPT_ALIGNMENT - 1);
    if (size == 0 || start > g_arena.size || size > g_arena.size - start)
    {
        reason = "the script arena is full";
        return nullptr;
    }
    g_arena.used = start + size;
    return g_arena.base + start;
}

// A script that needs the arena was refused: the player is told once per launch (the log line names the script).
void NoticeScriptRefused()
{
    xbox::NoticeOnce(xbox::NOTICE_MOD_SCRIPT, "A mod script was not loaded. See codxe.log.");
}

// Looks at the arena: the bottom mark, and every placed script's canary. One "arena intact" line per look (16 per
// launch); a loss is logged once and the player told, because scripts in lost memory stop the game when they run.
// Database thread (a map script's registration) or frame thread (the watch); no heap.
bool CheckScriptArena(const char *when)
{
    if (!g_arena.base)
        return true;
    const uint32_t bottom = *SCRIPT_MEMORY_BOTTOM;
    const bool mark = ArenaMarkIntact();
    unsigned placed = 0;
    const char *changed = nullptr;
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        const ScriptOverride &o = g_scripts[i];
        if (!o.canaryAt || !o.canaryLen)
            continue;
        ++placed;
        if (!changed && Crc32(o.canaryAt, o.canaryLen) != o.canary)
            changed = o.name;
    }
    if (mark && !changed)
    {
        if (g_arenaIntactLines < 16u)
        {
            ++g_arenaIntactLines;
            codxe_log::Print("[codxe][IW5][Overrides] scripts: arena intact %s (bottom mark %u, arena end %u, %u placed "
                             "script(s) unchanged)\n",
                             when, static_cast<unsigned>(bottom), static_cast<unsigned>(g_arena.end), placed);
        }
        return true;
    }
    if (!g_arenaLost)
    {
        g_arenaLost = true;
        codxe_log::Print("[codxe][IW5][Overrides] scripts: ARENA LOST %s: bottom mark %u, arena end %u, changed script "
                         "%s; the mods' placed scripts are not safe to run, restart the game\n",
                         when, static_cast<unsigned>(bottom), static_cast<unsigned>(g_arena.end),
                         changed ? changed : "none");
        xbox::NoticeOnce(xbox::NOTICE_MOD_SCRIPT, "Mod script memory was lost. Restart the game.");
    }
    return false;
}

bool ScriptCodeExpected()
{
    for (unsigned i = 0; i < ARRAYSIZE(SCRIPT_MEMORY_CODE); ++i)
    {
        const uint32_t *const code = reinterpret_cast<const uint32_t *>(SCRIPT_MEMORY_CODE[i].address);
        for (unsigned k = 0; k < SCRIPT_MEMORY_CODE[i].count; ++k)
            if (code[k] != SCRIPT_MEMORY_CODE[i].words[k])
            {
                Log("scripts: unexpected code at %08X; longer .gscbin scripts and added ones are refused",
                    static_cast<unsigned>(SCRIPT_MEMORY_CODE[i].address));
                return false;
            }
    }
    return true;
}
void CheckScriptMemoryCode()
{
    g_scriptMemoryChecked = ScriptCodeExpected();
}
// Constructor, when a mod has a mod.ff: OverridesKeepModAsset reads the replace flag and zone records only when the
// game's code is the TU24 code.
void CheckKeepModCode()
{
    g_keepModLines = 0;
    g_keepModChecked = false;
    for (unsigned i = 0; i < ARRAYSIZE(KEEP_MOD_CODE); ++i)
    {
        const uint32_t *const code = reinterpret_cast<const uint32_t *>(KEEP_MOD_CODE[i].address);
        for (unsigned k = 0; k < KEEP_MOD_CODE[i].count; ++k)
            if (code[k] != KEEP_MOD_CODE[i].words[k])
            {
                Log("mod.ff: unexpected code at %08X; a map zone's light defs and impact fx table replace a mod's",
                    static_cast<unsigned>(KEEP_MOD_CODE[i].address));
                return;
            }
    }
    g_keepModChecked = true;
}

void ResetScriptPlacement()
{
    InterlockedExchange(&g_mapScriptSeen, 0);
    g_arena.base = nullptr;
    g_arena.size = g_arena.used = g_arena.end = 0;
    g_arena.zone = 0;
    g_arenaRefusal = nullptr;
    g_arenaNeed = -1;
    g_arenaLost = false;
    g_arenaIntactLines = 0;
    g_mapScriptTick = g_activeTick = g_watchTick = 0;
    g_activeChecked = false;
    InterlockedExchange(&g_modZoneScriptCount, 0);
    std::memset(g_modZoneScripts, 0, sizeof(g_modZoneScripts));
}
} // namespace

// The TU24 script loader (0x822C0358) registers each function label at its address in the ScriptFile's bytecode,
// and labels are kept as offsets from the script code region (base 0x8388CEB8, 0x200000 bytes, set at 0x822B2138;
// conversion 0x822BF3B8) where the zone loader places script bytecode. Handing the game the mod's own
// ScriptFile, whose bytecode lies in plugin memory outside that region: every served script loaded but its labels did
// not resolve ("Could not find label in script 'maps/mp/gametypes/war'" for any served war, unchanged or not). The
// mod's bytecode is now copied over the zone script's own bytecode, inside the region, and the zone's ScriptFile takes
// the mod's buffer and lengths. The bytes overwritten are kept for teardown. No heap.
// A mod bytecode longer than the zone's would overwrite the next script. It is copied into script memory of its own
// instead and the zone's ScriptFile points at that copy: for a map or menu zone the memory comes from that zone's
// stack (TakeScriptMemory) and goes with the zone; for a zone that stays loaded it comes from the script arena
// (ReserveScriptArena) at the first map script of the launch (OverridesScriptsBeforeLink), and the asset the game
// keeps is noted for that (OverridesScriptLinked).
bool OverridesServeScript(const char *name, void *zoneScript)
{
    ScriptAsset *z = static_cast<ScriptAsset *>(zoneScript);
    if (!name || !z || !g_serveReady)
        return false;
    // Every script registration passes here: the first one of a zone that stays takes the arena.
    ReserveScriptArena();
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        if (!SameNameNoCase(o.name, name))
            continue;
        if (z->buffer == o.asset.buffer)
            return true; // this zone script already carries the mod's script
        const int length = o.asset.bytecodeLen;
        if (!z->bytecode || length <= 0 || !o.backup)
        {
            Log("script %s refused: the zone's script has no bytecode", name);
            return false;
        }
        const bool longer = length > z->bytecodeLen;
        if (longer && *ZONE_ALLOC_STACK == 0 && !g_mapScriptSeen)
        {
            // A zone that stays: the copy is made at the first map script (the asset the game keeps is noted after
            // this registration).
            o.pool = nullptr;
            o.poolPlaced = nullptr;
            Log("script %s: the mod's bytecode is %d bytes, the zone's %d; it is placed in script memory at the first "
                "map",
                name, length, z->bytecodeLen);
            return false;
        }
        // Each zone script that carries the mod's script keeps its own backup, so teardown puts every one back. A
        // slot is free when it is unused, held this zone script before, or its zone script no longer carries the
        // mod's script (that zone was unloaded).
        unsigned slot = SCRIPT_ZONES;
        for (unsigned k = 0; k < SCRIPT_ZONES; ++k)
        {
            ScriptAsset *const held = o.zone[k];
            if (held == z)
                o.zone[k] = nullptr;
            const bool usable = !held || held == z || !MmIsAddressValid(held) || held->buffer != o.asset.buffer;
            if (usable && slot == SCRIPT_ZONES)
                slot = k;
        }
        if (slot == SCRIPT_ZONES)
        {
            Log("script %s refused: %u loaded zones already carry the mod's script", name, SCRIPT_ZONES);
            return false;
        }
        unsigned char *placed = nullptr;
        if (longer)
        {
            uint32_t freeAfter = 0;
            const char *reason = nullptr;
            placed = TakeScriptMemory(static_cast<unsigned>(length), RESERVE_FOR_ZONE, freeAfter, reason);
            if (!placed)
            {
                Log("script %s refused: the mod's bytecode is %d bytes, the zone's %d, and %s (%u bytes free)", name,
                    length, z->bytecodeLen, reason, static_cast<unsigned>(freeAfter));
                NoticeScriptRefused();
                return false;
            }
            std::memcpy(placed, o.asset.bytecode, static_cast<size_t>(length));
            Log("script %s replaced: %d bytes of bytecode, longer than the zone's %d; placed in script memory with "
                "its zone (%u bytes free)",
                name, length, z->bytecodeLen, static_cast<unsigned>(freeAfter));
        }
        o.zone[slot] = z;
        o.stock[slot] = *z;
        o.placed[slot] = placed;
        if (!placed)
        {
            std::memcpy(o.backup + slot * static_cast<size_t>(length), z->bytecode, static_cast<size_t>(length));
            std::memcpy(z->bytecode, o.asset.bytecode, static_cast<size_t>(length));
        }
        else
            z->bytecode = placed;
        z->buffer = o.asset.buffer;
        z->compressedLen = o.asset.compressedLen;
        z->len = o.asset.len;
        z->bytecodeLen = length;
        __sync();
        return true;
    }
    return false;
}

// After a script's registration (database thread): notes the asset kept for a longer script that waits for the
// first map, and a mod zone's script for openfile. No heap.
void OverridesScriptLinked(const char *name, void *kept, bool loaded, int mod)
{
    ScriptAsset *const asset = static_cast<ScriptAsset *>(kept);
    if (!name || !asset || !g_serveReady)
        return;
    if (mod >= 0 && asset->bytecode && asset->bytecodeLen > 0)
    {
        const LONG count = g_modZoneScriptCount;
        if (count < static_cast<LONG>(MAX_MOD_ZONE_SCRIPTS))
        {
            ModZoneScript &s = g_modZoneScripts[count];
            s.asset = asset;
            s.bytecode = asset->bytecode;
            s.length = asset->bytecodeLen;
            s.mod = static_cast<unsigned char>(mod);
            __sync();
            InterlockedExchange(&g_modZoneScriptCount, count + 1); // the entry is complete before it is counted
        }
    }
    // Only a script of a class 1 zone waits for the arena: a class 8 or 0x10 zone is on the bottom stack too, but the
    // game frees it, and its asset with it.
    if (!loaded || *ZONE_ALLOC_STACK != 0 || g_mapScriptSeen || LoadingZoneClass() != ZONE_CLASS_STAYS)
        return;
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        ScriptOverride &o = g_scripts[i];
        if (SameNameNoCase(o.name, name) && o.asset.bytecodeLen > asset->bytecodeLen && asset->buffer != o.asset.buffer)
        {
            o.pool = asset;
            o.stockPool = *asset;
            o.poolPlaced = nullptr;
        }
    }
}

namespace
{
// A longer script for a zone that stays: its copy in the script arena, given to the asset the game kept. The
// script's name is copied behind the bytecode as its canary.
void PlaceKeptScript(ScriptOverride &o)
{
    ScriptAsset *const pool = o.pool;
    if (!pool || o.poolPlaced)
        return;
    if (!MmIsAddressValid(pool) || pool->buffer != o.stockPool.buffer || pool->bytecode != o.stockPool.bytecode)
    {
        Log("script %s not placed: its zone's asset changed after it registered", o.name);
        return;
    }
    const int length = o.asset.bytecodeLen;
    const unsigned bytecode = (static_cast<unsigned>(length) + 3u) & ~3u;
    const unsigned name = static_cast<unsigned>(std::strlen(o.name)) + 1u;
    const char *reason = nullptr;
    unsigned char *const placed = ArenaTake(bytecode + name, reason);
    if (!placed)
    {
        Log("script %s refused: the mod's bytecode is %d bytes, the zone's %d, and %s (arena: %u of %u bytes used)",
            o.name, length, pool->bytecodeLen, reason, static_cast<unsigned>(g_arena.used),
            static_cast<unsigned>(g_arena.size));
        NoticeScriptRefused();
        return;
    }
    std::memcpy(placed, o.asset.bytecode, static_cast<size_t>(length));
    std::memcpy(placed + bytecode, o.name, name);
    o.canaryAt = placed + bytecode;
    o.canaryLen = name;
    o.canary = Crc32(o.canaryAt, o.canaryLen);
    o.poolPlaced = placed;
    pool->bytecode = placed;
    pool->buffer = o.asset.buffer;
    pool->compressedLen = o.asset.compressedLen;
    pool->len = o.asset.len;
    pool->bytecodeLen = length;
    __sync();
    Log("script %s replaced: %d bytes of bytecode, longer than the zone's %d; placed in the script arena at offset %u "
        "(%u of %u bytes used)",
        o.name, length, o.stockPool.bytecodeLen, static_cast<unsigned>(placed - g_arena.base),
        static_cast<unsigned>(g_arena.used), static_cast<unsigned>(g_arena.size));
}

// A script no loaded zone carries: its bytecode, compressed source and name copied into the script arena,
// registered with the game's own registration as a script asset of the class 1 zone the arena was taken with.
// The source and the name are its canary.
void AddNewScript(ScriptOverride &o, OverrideLinkScript link, OverrideScriptLoaded find)
{
    if (find(o.name))
    {
        // A loaded zone carries it, and it was not served into that zone (refused above, or the zone came before
        // the registration hook).
        Log("script %s not added: a loaded zone carries a script of that name", o.name);
        return;
    }
    unsigned used = 0, limit = 0;
    if (!*ASSET_ENTRY_FREE || (AssetPoolUsage(TYPE_SCRIPTFILE, used, limit) && used + 1 >= limit))
    {
        Log("script %s not added: the game's script asset pool is full (%u of %u)", o.name, used, limit);
        NoticeScriptRefused();
        return;
    }
    const unsigned bytecode = (static_cast<unsigned>(o.asset.bytecodeLen) + 3u) & ~3u;
    const unsigned source = o.asset.compressedLen > 0 ? static_cast<unsigned>(o.asset.compressedLen) : 0u;
    const unsigned name = static_cast<unsigned>(std::strlen(o.name)) + 1u;
    const char *reason = nullptr;
    unsigned char *const memory = ArenaTake(bytecode + source + name, reason);
    if (!memory)
    {
        Log("script %s not added: %s (it needs %u bytes; arena: %u of %u bytes used)", o.name, reason,
            bytecode + source + name, static_cast<unsigned>(g_arena.used), static_cast<unsigned>(g_arena.size));
        NoticeScriptRefused();
        return;
    }
    std::memcpy(memory, o.asset.bytecode, static_cast<size_t>(o.asset.bytecodeLen));
    std::memcpy(memory + bytecode, o.asset.buffer, source);
    std::memcpy(memory + bytecode + source, o.name, name);
    ScriptAsset asset;
    asset.name = reinterpret_cast<const char *>(memory + bytecode + source);
    asset.compressedLen = o.asset.compressedLen;
    asset.len = o.asset.len;
    asset.bytecodeLen = o.asset.bytecodeLen;
    asset.buffer = reinterpret_cast<const char *>(memory + bytecode);
    asset.bytecode = memory;
    __sync();
    // The entry belongs to the zone the arena belongs to: the map zone that is loading goes at the next map.
    const int zone = *LOADING_ZONE_INDEX;
    *LOADING_ZONE_INDEX = g_arena.zone;
    ScriptAsset *const kept = static_cast<ScriptAsset *>(link(&asset));
    *LOADING_ZONE_INDEX = zone;
    if (!kept)
    {
        Log("script %s not added: the game's registration did not keep it", o.name);
        NoticeScriptRefused();
        return;
    }
    o.added = kept;
    o.addedBytecode = memory;
    o.canaryAt = memory + bytecode;
    o.canaryLen = source + name;
    o.canary = Crc32(o.canaryAt, o.canaryLen);
    Log("script %s added as a script asset of its own: %d bytes of bytecode, %u bytes of the script arena at offset "
        "%u (%u of %u bytes used)",
        o.name, o.asset.bytecodeLen, bytecode + source + name, static_cast<unsigned>(memory - g_arena.base),
        static_cast<unsigned>(g_arena.used), static_cast<unsigned>(g_arena.size));
}
} // namespace

void OverridesScriptsBeforeLink(const char *name, OverrideLinkScript link, OverrideScriptLoaded find)
{
    if (!name || !link || !find || !g_serveReady || !IsMapScript(name))
        return;
    // The first map script of a map load: the launch's first one places and adds the scripts, and each one looks at
    // the arena (the scripts of one map's zones register within a second or two of each other).
    const DWORD now = GetTickCount();
    const bool firstOfLaunch = !g_mapScriptSeen;
    const bool firstOfMap = firstOfLaunch || now - g_mapScriptTick >= MAP_CHECK_GAP_MS;
    g_mapScriptTick = now;
    if (firstOfLaunch)
    {
        InterlockedExchange(&g_mapScriptSeen, 1);
        for (unsigned i = 0; i < g_scriptServed; ++i)
        {
            ScriptOverride &o = g_scripts[i];
            if (o.pool)
            {
                PlaceKeptScript(o);
                continue;
            }
            bool served = false;
            for (unsigned k = 0; k < SCRIPT_ZONES; ++k)
                served = served || o.zone[k] != nullptr;
            if (!served && !IsMapScript(o.name))
                AddNewScript(o, link, find);
        }
    }
    if (firstOfMap)
        CheckScriptArena("at the first map script");
}

void OverridesScriptArenaWatch(unsigned connection)
{
    if (!g_serveReady || !g_arena.base)
        return;
    const DWORD now = GetTickCount();
    if (connection != CONNECTION_ACTIVE)
    {
        g_activeTick = 0;
        g_activeChecked = false;
    }
    else if (!g_activeTick)
        g_activeTick = now ? now : 1u;
    else if (!g_activeChecked && now - g_activeTick >= SNAPSHOT_SETTLE_MS)
    {
        // The game has freed <map>_load by now: the moment the scripts would otherwise be lost.
        g_activeChecked = true;
        CheckScriptArena("after the first snapshot");
    }
    if (now - g_watchTick >= 1000u)
    {
        g_watchTick = now;
        if (!g_arenaLost && !ArenaMarkIntact())
            CheckScriptArena("in the watch");
    }
}

bool OverridesScriptOwner(const void *pos, unsigned &mod, const char *&script)
{
    const unsigned char *const at = static_cast<const unsigned char *>(pos);
    if (!at || !g_serveReady)
        return false;
    for (unsigned i = 0; i < g_scriptServed; ++i)
    {
        const ScriptOverride &o = g_scripts[i];
        if (o.mod == NO_MOD)
            continue;
        const unsigned char *starts[SCRIPT_ZONES + 2];
        unsigned count = 0;
        for (unsigned k = 0; k < SCRIPT_ZONES; ++k)
        {
            const ScriptAsset *const z = o.zone[k];
            if (z && MmIsAddressValid(const_cast<ScriptAsset *>(z)) && z->buffer == o.asset.buffer)
                starts[count++] = z->bytecode;
        }
        if (o.poolPlaced)
            starts[count++] = o.poolPlaced;
        if (o.addedBytecode)
            starts[count++] = o.addedBytecode;
        for (unsigned k = 0; k < count; ++k)
            if (starts[k] && at >= starts[k] && at < starts[k] + o.asset.bytecodeLen)
            {
                mod = o.mod;
                script = o.name;
                return true;
            }
    }
    const LONG count = g_modZoneScriptCount;
    for (LONG i = 0; i < count; ++i)
    {
        const ModZoneScript &s = g_modZoneScripts[i];
        if (at < s.bytecode || at >= s.bytecode + s.length)
            continue;
        const ScriptAsset *const asset = s.asset;
        if (!MmIsAddressValid(const_cast<ScriptAsset *>(asset)) || asset->bytecode != s.bytecode || !asset->name ||
            !MmIsAddressValid(const_cast<char *>(asset->name)))
            continue;
        mod = s.mod;
        script = asset->name;
        return true;
    }
    return false;
}

// A map's entities as they register (database thread): whether they hold the entity gtnw.gsc places the nuke crate
// on (targetname gtnw_zone). A map the nuke site record does not hold is added to it with that answer (a map the
// record holds keeps its entry); the lobby refuses a gtnw start from the record (OverridesMapNukeSite), and the
// start of the game on this map ends such a start (GtnwRefuseWithoutSite, server thread, after this zone has
// loaded). Logged while gtnw is in the mode lists. Entities that cannot be read leave "not known". No heap.
void OverridesNoteMapEnts(const void *mapEnts)
{
    const MapEntsAsset *const ents = static_cast<const MapEntsAsset *>(mapEnts);
    if (!ents || !g_serveReady)
        return;
    InterlockedExchange(&g_mapEntsSite, -1);
    if (!ents->name || !MmIsAddressValid(const_cast<char *>(ents->name)) || !ents->entityString ||
        ents->numEntityChars <= 0 || !MmIsAddressValid(ents->entityString) ||
        !MmIsAddressValid(ents->entityString + ents->numEntityChars - 1))
        return;
    const bool site =
        format::ContainsQuotedValue(ents->entityString, static_cast<size_t>(ents->numEntityChars), MODE_SITE_TARGET);
    Copy(g_mapEntsName, sizeof(g_mapEntsName), ents->name);
    __sync();
    InterlockedExchange(&g_mapEntsSite, site ? 1 : 0);
    char map[MAP_SITE_NAME];
    int record = -1;
    if (format::MapFromEntsName(ents->name, map, sizeof(map)))
    {
        SetMapSite(map, site ? 1 : 0, false);
        record = OverridesMapNukeSite(map);
    }
    const StringTableAsset *const table = g_modeTable;
    if (!table || !MmIsAddressValid(const_cast<StringTableAsset *>(table)) || table->values != g_modeCells ||
        g_mapEntsLines >= 32u)
        return;
    ++g_mapEntsLines;
    Log("map entities %s: %s; nuke site record: %s", ents->name, site ? "gtnw_zone found" : "no gtnw_zone",
        record > 0    ? "1 (Global Thermonuclear War starts on this map)"
        : record == 0 ? "0 (a Global Thermonuclear War start on this map is refused)"
                      : "map not held");
}

namespace
{
// The place in held for one more asset that carries the mod's data: one that is unused, or whose asset is gone or no
// longer carries it (its zone was unloaded). ASSET_COPIES when every place holds a loaded copy.
unsigned FreeRawPlace(const RawOverride &o)
{
    for (unsigned k = 0; k < ASSET_COPIES; ++k)
    {
        RawFileAsset *const a = o.held[k].asset;
        if (!a || !MmIsAddressValid(a) || a->buffer != reinterpret_cast<const char *>(o.stream))
            return k;
    }
    return ASSET_COPIES;
}
unsigned FreeTablePlace(const TableOverride &o)
{
    for (unsigned k = 0; k < ASSET_COPIES; ++k)
    {
        StringTableAsset *const a = o.held[k].asset;
        // The mode table copy with the gtnw row, made from this mod's table, still stands on it: its place is kept.
        const bool modeCopy = a && a == g_modeTable && g_modeStock == o.cells;
        if (!a || !MmIsAddressValid(a) || (a->values != o.cells && !(modeCopy && a->values == g_modeCells)))
            return k;
    }
    return ASSET_COPIES;
}
unsigned RawPlaceOf(const RawOverride &o, const RawFileAsset *asset)
{
    for (unsigned k = 0; k < ASSET_COPIES; ++k)
        if (o.held[k].asset == asset)
            return k;
    return ASSET_COPIES;
}
unsigned TablePlaceOf(const TableOverride &o, const StringTableAsset *asset)
{
    for (unsigned k = 0; k < ASSET_COPIES; ++k)
        if (o.held[k].asset == asset)
            return k;
    return ASSET_COPIES;
}
// The registered asset (the copy the game keeps of the zone's asset) that carries the mod's data is noted with the
// zone's own fields, for teardown. An asset noted before is the game's slot used again by a zone that loaded again:
// when it is the one just registered (renew) its place takes the new zone's fields. With no free place the asset gets
// the zone's fields back and stays stock.
void NoteRaw(RawOverride &o, RawFileAsset *asset, bool renew)
{
    if (!o.zone.asset || !asset || !MmIsAddressValid(asset) ||
        asset->buffer != reinterpret_cast<const char *>(o.stream))
        return;
    unsigned place = RawPlaceOf(o, asset);
    if (place != ASSET_COPIES && !renew)
        return;
    if (place == ASSET_COPIES)
        place = FreeRawPlace(o);
    if (place == ASSET_COPIES)
    {
        asset->buffer = o.zone.buffer;
        asset->len = o.zone.length;
        asset->compressedLen = o.zone.compressed;
        if (o.refused != asset)
            Log("rawfile %s refused at registration: %u loaded copies already carry the mod's file", o.name,
                ASSET_COPIES);
        o.refused = asset;
        return;
    }
    o.held[place] = o.zone;
    o.held[place].asset = asset;
    if (o.registrations++ < 4u)
        Log("rawfile %s replaced at registration: %d bytes", o.name, o.length);
}
void NoteTable(TableOverride &o, StringTableAsset *asset, bool renew)
{
    if (!o.zone.asset || !asset || !MmIsAddressValid(asset) || asset->values != o.cells)
        return;
    unsigned place = TablePlaceOf(o, asset);
    if (place != ASSET_COPIES && !renew)
        return;
    if (place == ASSET_COPIES)
        place = FreeTablePlace(o);
    if (place == ASSET_COPIES)
    {
        asset->values = o.zone.values;
        asset->rowCount = o.zone.rows;
        asset->columnCount = o.zone.columns;
        if (o.refused != asset)
            Log("stringtable %s refused at registration: %u loaded copies already carry the mod's file", o.name,
                ASSET_COPIES);
        o.refused = asset;
        return;
    }
    o.held[place] = o.zone;
    o.held[place].asset = asset;
    if (o.registrations++ < 4u)
        Log("stringtable %s replaced at registration: %d rows x %d columns", o.name, o.rows, o.columns);
}
} // namespace

// A rawfile or string table as it registers (database thread, before the game's registration routine runs). The
// game reads some files while their zone still loads (a map's vision file, for one), so a file written in by the
// periodic pass came too late for that read. Here the zone's asset takes the mod's data before it is registered:
// the stream of a rawfile and the cells of a string table were built when the mod folder was read, so nothing is
// allocated, read or parsed here. The zone's own fields are kept in the override until OverridesNoteServedAsset.
bool OverridesServeAsset(int type, const char *name, void *zoneAsset)
{
    if (!name || !zoneAsset || !g_serveReady)
        return false;
    if (type == TYPE_RAWFILE)
    {
        RawFileAsset *const z = static_cast<RawFileAsset *>(zoneAsset);
        for (unsigned i = 0; i < g_rawfileCount; ++i)
        {
            RawOverride &o = g_rawfiles[i];
            if (!SameNameNoCase(o.name, name))
                continue;
            o.zone.asset = nullptr;
            if (z->buffer == reinterpret_cast<const char *>(o.stream))
                return true;
            o.zone.asset = z;
            o.zone.compressed = z->compressedLen;
            o.zone.length = z->len;
            o.zone.buffer = z->buffer;
            z->compressedLen = o.streamLength;
            z->len = o.length;
            z->buffer = reinterpret_cast<const char *>(o.stream);
            return true;
        }
    }
    else if (type == TYPE_STRINGTABLE)
    {
        StringTableAsset *const z = static_cast<StringTableAsset *>(zoneAsset);
        for (unsigned i = 0; i < g_tableCount; ++i)
        {
            TableOverride &o = g_tables[i];
            if (!SameNameNoCase(o.name, name))
                continue;
            o.zone.asset = nullptr;
            if (z->values == o.cells)
                return true;
            o.zone.asset = z;
            o.zone.rows = z->rowCount;
            o.zone.columns = z->columnCount;
            o.zone.values = z->values;
            z->columnCount = o.columns;
            z->rowCount = o.rows;
            z->values = o.cells;
            return true;
        }
    }
    return false;
}

// After the registration of an asset OverridesServeAsset served: registered is the asset the zone's slot now uses
// and loaded the one the returned entry holds (the same, unless an asset of that name was loaded before). Each one
// that carries the mod's data is noted for teardown. Whether the game copies or exchanges the two when a name is
// registered a second time is not relied on: both are looked at, and teardown puts a field back only where the asset
// still carries the mod's data and the zone memory to put back is still mapped. No heap.
void OverridesNoteServedAsset(int type, const char *name, void *registered, void *loaded)
{
    if (!name || !g_serveReady)
        return;
    if (type == TYPE_RAWFILE)
    {
        for (unsigned i = 0; i < g_rawfileCount; ++i)
            if (SameNameNoCase(g_rawfiles[i].name, name))
            {
                NoteRaw(g_rawfiles[i], static_cast<RawFileAsset *>(registered), true);
                if (loaded != registered)
                    NoteRaw(g_rawfiles[i], static_cast<RawFileAsset *>(loaded), false);
                g_rawfiles[i].zone.asset = nullptr;
                return;
            }
    }
    else if (type == TYPE_STRINGTABLE)
    {
        for (unsigned i = 0; i < g_tableCount; ++i)
            if (SameNameNoCase(g_tables[i].name, name))
            {
                NoteTable(g_tables[i], static_cast<StringTableAsset *>(registered), true);
                if (loaded != registered)
                    NoteTable(g_tables[i], static_cast<StringTableAsset *>(loaded), false);
                g_tables[i].zone.asset = nullptr;
                return;
            }
    }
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
    unsigned &lines = g_scriptCheckLines;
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
        if (t->values[r * 6].text && SameNameNoCase(t->values[r * 6].text, MODE_NAME))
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
    static const char defName[] = "mp/recipes.def", recipeName[] = "mp/recipes/" MODE_NAME ".recipe",
                      mode[] = MODE_NAME;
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
    static const char listName[] = "maps/mp/gametypes/_gametypes.txt", infoName[] = MODE_SCRIPT ".txt",
                      mode[] = MODE_NAME;
    if (!find)
        return GametypeListNote(1u, "no asset lookup");
    if (!GtnwOffered())
        return GametypeListNote(16u, "the gtnw script is not served");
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

// The mode's description in the Alternate game modes menu. The menu shows "@" followed by the description cell of
// the mode's row in mp/gametypesTable.csv (settings_recipe_choosetype_alternate: ui_info_desc, drawn as a localized
// text), so the text is the localize entry OBJECTIVES_GTNW ("Be the first team to capture the Nuclear Strike crate to
// win."). While the gtnw row of this module is in the table and the frontend is up, that entry is pointed at the
// game's own text followed by a note that the mode needs a map with a nuke site. In a match the entry has the game's
// text (it is also the objective text there), and teardown puts it back. Frame thread, database idle; no heap.
void OverridesApplyModeDescription(OverrideFindAsset find, void *user, bool frontend)
{
    LocalizeEntry *e = find ? static_cast<LocalizeEntry *>(find(user, TYPE_LOCALIZE, ModeDescriptionKey)) : nullptr;
    if (!e || !e->value || !e->name || !MmIsAddressValid(const_cast<char *>(e->name)) ||
        std::strcmp(e->name, ModeDescriptionKey))
        return;
    const bool wanted = frontend && g_modeTable && MmIsAddressValid(g_modeTable) && g_modeTable->values == g_modeCells;
    if (e->value == g_modeDescription)
    {
        if (!wanted && g_modeDescriptionEntry == e)
            e->value = g_modeDescriptionStock;
        return;
    }
    if (!wanted || !MmIsAddressValid(const_cast<char *>(e->value)))
        return;
    _snprintf_s(g_modeDescription, sizeof(g_modeDescription), _TRUNCATE, "%s%s", e->value,
                GtnwScriptMissing() ? ModeDescriptionNoScript : ModeDescriptionNote);
    g_modeDescriptionStock = e->value;
    g_modeDescriptionEntry = e;
    __sync();
    e->value = g_modeDescription;
    if (!g_modeDescriptionLogged)
        Log("mode description %s: %s note added (%u characters)", ModeDescriptionKey,
            GtnwScriptMissing() ? "no script" : "nuke site", static_cast<unsigned>(std::strlen(g_modeDescription)));
    g_modeDescriptionLogged = true;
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
    const ImageGate gate;
    if (!gate.live)
        return;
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
        // A streamed image registers with no stream level loaded; it is followed from here on (the stream hook and,
        // every frame, WatchStreamedImages).
        if (image->streaming)
        {
            o.watch = image;
            o.pending = nullptr;
            continue;
        }
        // (a cube map's header says GPUDIMENSION_CUBEMAP once it is set up)
        if ((image->texture.Format.Dimension != GPUDIMENSION_2D &&
             image->texture.Format.Dimension != GPUDIMENSION_CUBEMAP) ||
            !image->pixels || !MmIsAddressValid(image->pixels))
        {
            if (++o.pendingFrames > 1800u)
            {
                o.pending = nullptr;
                Log("image %s: texture not set up 1800 frames after registration (left to the periodic pass)", o.name);
            }
            continue;
        }
        const char *refused = ReplaceImage(image, o);
        o.pending = nullptr;
        if (refused)
            LogImageRefused(o, image, refused, " after registration");
        else
            Log("image %s written %u ms after registration (frame %u after it)", o.name,
                static_cast<unsigned>(GetTickCount() - o.pendingTick), o.pendingFrames);
    }
    WatchStreamedImages();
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
        const unsigned place = FreeRawPlace(o);
        if (place == ASSET_COPIES)
        {
            if (o.refused != asset)
                Log("rawfile %s refused: %u loaded copies already carry the mod's file", o.name, ASSET_COPIES);
            o.refused = asset;
            continue;
        }
        RawStock &h = o.held[place];
        h.asset = asset;
        h.compressed = asset->compressedLen;
        h.length = asset->len;
        h.buffer = asset->buffer;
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
        // The mode table copy with the gtnw row, made from this mod's table, stays (OverridesApplyModeRows).
        if (asset->values == g_modeCells && g_modeStock == o.cells)
            continue;
        // The weapon packs' copy with their rows, made from this mod's table, stays too (WeaponPacksApply).
        if (WeaponPacksTableStandsOn(asset, o.cells))
            continue;
        const unsigned place = FreeTablePlace(o);
        if (place == ASSET_COPIES)
        {
            if (o.refused != asset)
                Log("stringtable %s refused: %u loaded copies already carry the mod's file", o.name, ASSET_COPIES);
            o.refused = asset;
            continue;
        }
        TableStock &h = o.held[place];
        h.asset = asset;
        h.rows = asset->rowCount;
        h.columns = asset->columnCount;
        h.values = asset->values;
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
    const ImageGate gate;
    if (!gate.live)
        return;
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
        // A streamed image is followed every frame from here on (WatchStreamedImages): its stream level changes
        // between two passes, and a pass waits for an idle database, which in a match can take 20 s.
        o.watch = asset && asset->streaming ? asset : nullptr;
        if (!asset || asset->streaming)
            continue;
        // Nothing to do while it is written or refused already and still the same loaded image and texture memory.
        ServiceImage(o, asset);
    }
    RebuildWatchList(); // the stream hook follows the images watched from here on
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

unsigned OverridesModCount()
{
    return g_modCount;
}

const char *OverridesModNameAt(unsigned index)
{
    return index < g_modCount ? g_mods[index].name : "";
}

bool OverridesModIsActive(unsigned index)
{
    return index < g_modCount && g_mods[index].active;
}

const char *OverridesModFastfilePathAt(unsigned index)
{
    return index < g_modCount ? g_mods[index].fastfile : "";
}

const char *OverridesModZoneAt(unsigned index)
{
    return index < g_modCount ? g_mods[index].zone : "";
}

int OverridesModOfZone(const char *zone)
{
    if (!zone)
        return -1;
    for (unsigned i = 0; i < g_modCount; ++i)
        if (g_mods[i].fastfile[0] && _stricmp(g_mods[i].zone, zone) == 0)
            return static_cast<int>(i);
    return -1;
}

namespace
{
const char *ZoneRecordName(unsigned index)
{
    return reinterpret_cast<const char *>(ZONE_RECORDS + index * ZONE_RECORD_BYTES + ZONE_RECORD_NAME);
}
} // namespace

bool OverridesKeepModAsset(int type, const char *name, unsigned loadedZone)
{
    if (!g_keepModChecked || !name || (type != TYPE_LIGHT_DEF && type != TYPE_IMPACT_FX) || *LOAD_REPLACE_FLAG != 0)
        return false;
    const int loading = *LOADING_ZONE_INDEX;
    if (loadedZone == 0 || loadedZone >= static_cast<unsigned>(ZONE_RECORD_LIMIT) || loading <= 0 ||
        loading >= ZONE_RECORD_LIMIT || static_cast<unsigned>(loading) == loadedZone)
        return false;
    char zone[65];
    Copy(zone, sizeof(zone), ZoneRecordName(loadedZone));
    const int mod = OverridesModOfZone(zone);
    if (mod < 0)
        return false;
    if (g_keepModLines < 64u)
    {
        ++g_keepModLines;
        char loadingName[65];
        Copy(loadingName, sizeof(loadingName), ZoneRecordName(static_cast<unsigned>(loading)));
        if (type == TYPE_IMPACT_FX)
            codxe_log::Print("[codxe][IW5][Overrides] impact fx table \"%s\" from %s kept over the copy of zone %s\n",
                             name, OverridesModNameAt(static_cast<unsigned>(mod)), loadingName);
        else
            codxe_log::Print("[codxe][IW5][Overrides] light def %s from %s kept over the copy of zone %s\n", name,
                             OverridesModNameAt(static_cast<unsigned>(mod)), loadingName);
    }
    return true;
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
    const ImageGate gate;
    const ImageAsset *image = gate.live ? static_cast<const ImageAsset *>(find(user, TYPE_IMAGE, name)) : nullptr;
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
