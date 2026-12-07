#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Drop-in overrides from the mod folders (codxe:\mods\<mod>\, _codxe\games\iw5\mods\<mod>\ on the console): the base
// mods' and the active mod's, each file taken from the mod that wins (the active mod, else the base mod listed last):
//   <path>             a rawfile at its game path (default_systemlink.cfg, maps/mp/x.vision, ...); the whole asset is
//   replaced,
//                      so never a file that differs per install (DLC arenas)
//   <path>.csv         a string table at its game path (mp/gametypestable.csv, ...)
//   images/<name>.dds  replaces the pixels of the loaded image <name> (same size, format and mip count)
//   mod.ff             an override zone, loaded once at the frontend through the usermaps admission
// The folder is read once, when the plugin starts. The custom-map menu verifies the engine's asset lookup byte for
// byte, so nothing here hooks it: rawfiles, string tables and scripts are put into the zone's asset as it registers
// (the usermaps module's registration hook), and a pass from the frame writes what is loaded and does not carry its
// file yet.
class Overrides : public Module
{
  public:
    Overrides();
    ~Overrides();
};

// Frees and empties everything read or noted for an earlier launch. The module's constructor does this itself; the
// plugin calls it for a launch that leaves the module out, so nothing of an earlier launch is served.
void OverridesResetForLaunch();

// The engine's asset lookup for an exact, loaded asset, or null; supplied by the caller that knows the database
// is idle (the custom-map menu's frame).
typedef void *(*OverrideFindAsset)(void *user, int type, const char *name);

// Writes every override whose asset is loaded and does not carry it yet (an asset registered before the registration
// hook was placed, or with the usermaps module left out). Frame thread, database idle; no heap.
void OverridesApply(OverrideFindAsset find, void *user);
// The CoD Xe images folder, games\iw5\images\<name>.dds, read when the plugin starts whether or not a mod is
// active (an image the active mod also carries is taken from the mod). Writes those images only, from the first
// frontend frame, as OverridesApply does. Frame thread, database idle; no heap.
void OverridesApplyBaseImages(OverrideFindAsset find, void *user);
// Per-map loose images, usermaps\<map>\images\<name>.dds (read when the plugin starts). The usermaps module
// reports each image a zone of <map> registers (the asset the registration wrote back) and whether it is the loaded
// image of that name; OverridesApply then writes the file into that image and only into that one. Database thread,
// inside the asset registration: no heap, no file access, no lock.
void OverridesNoteMapImage(const char *map, const char *name, const void *image, bool loaded);
// The mod's .gscbin replacement for the script asset <name>, or null. The usermaps asset
// registration hook gives it to the game in place of the zone's script of that name. Database thread: no heap.
// Copies the winning mod's .gscbin for <name> into the zone script <zoneScript> (its bytecode into the zone's
// script memory, its buffer and lengths into the zone's ScriptFile). A bytecode longer than the zone's is copied into
// script memory of its own: with a map or menu zone at once, for a zone that stays loaded at the first map script
// (OverridesScriptsBeforeLink). False when there is none, it waits for the first map, or it does not fit.
bool OverridesServeScript(const char *name, void *zoneScript);
// The game's registration of one more script asset (the usermaps hook calls the game's routine): the asset the
// game keeps, or null.
typedef void *(*OverrideLinkScript)(void *asset);
// Whether a loaded zone carries a script asset of that name (the game's entry lookup).
typedef bool (*OverrideScriptLoaded)(const char *name);
// Before the registration of the script <name> (database thread, inside the asset registration). At the first map
// script of the launch (maps/mp/mp_...), when every zone that stays loaded is in: a longer .gscbin waiting for a
// zone that stays is placed in script memory kept for the launch, and every .gscbin whose name no loaded zone
// carries (map scripts left out) is copied there and added as a script asset of its own with <link>, so the game's
// script loader finds it. One log line per script. No heap.
void OverridesScriptsBeforeLink(const char *name, OverrideLinkScript link, OverrideScriptLoaded find);
// Watches the script arena those scripts are in (frame thread, every frame; <connection> is the client's connection
// state word): logs "arena intact" once the client has had its first snapshot for two seconds, the point where the
// game frees the map's loading screen zone, and logs and tells the player once if the game ever takes the arena's
// memory back. No heap.
void OverridesScriptArenaWatch(unsigned connection);
// After the registration of the script <name>: <kept> is the asset the game keeps, <loaded> whether the returned
// entry holds it, <mod> the mod whose mod.ff is loading (OverridesModOfZone) or -1. Database thread; no heap.
void OverridesScriptLinked(const char *name, void *kept, bool loaded, int mod);
// The mod whose script holds the code position <pos> (a .gscbin served, placed or added from that mod, or a
// script of that mod's mod.ff): its place in the list of mods (OverridesModNameAt) and the script's name. False
// when no mod's script holds it. Any thread; no heap.
bool OverridesScriptOwner(const void *pos, unsigned &mod, const char *&script);
// A rawfile (type 0x24) or string table (0x26) as it registers: when a mod (base or active) has a file for
// <name>, the zone's asset <zoneAsset> takes the mod's data (prepared when the mod folder was read) before the game's
// registration routine runs, so a file the game reads while its zone still loads is the mod's. True when it carries
// the mod's data. Database thread: no heap, no file access.
bool OverridesServeAsset(int type, const char *name, void *zoneAsset);
// After the registration of an asset OverridesServeAsset served: <registered> is the asset the zone's slot uses and
// <loaded> the one the returned entry holds. Notes them for teardown. Database thread: no heap.
void OverridesNoteServedAsset(int type, const char *name, void *registered, void *loaded);
// Notes the image <name> as it registers (asset registration hook, database thread) when the images folder
// or a mod (base or active) has a file for it; OverridesApplyPendingImages writes it on the first frame its texture
// is set up. No heap, no file access.
void OverridesApplyRegisteredImage(const char *name, const void *registered);
// Writes each noted image whose texture is now set up (frame thread, every frame; no database lookup, no heap).
// The periodic pass stays the fallback.
void OverridesApplyPendingImages();
// What CodXe's image work costs: the parts timed, OverridesCostNow() at the start of one and
// OverridesCostAdd(kind, start) at its end, on any thread; a [Cost] line every 10 s when anything ran.
enum
{
    COST_HOOK,        // the stream hook (stream threads), its writes included
    COST_HOOK_FILE,   // the hook's file opens and reads
    COST_FRAME_WRITE, // the frame thread's image writes
    COST_FRAME_FILE,  // their file opens and reads
    COST_CHECK,       // the frame thread's checks against the file's hashes
    COST_SCALE,       // the camo set's scale pass
    COST_CACHE,       // rows copied from the image cache (either thread), instead of read from the file
    COST_FILL,        // the image cache's fill at title start, one per file
    COST_KINDS
};
__int64 OverridesCostNow();
void OverridesCostAdd(unsigned kind, __int64 since);
void OverridesCostReport();
// The image cache: each loose image file read once into title memory, so a stream level change (stream hook) and a
// frame-thread write copy the file's levels from memory instead of reading the hard drive, which the game's own
// streaming keeps busy in a match (single reads took up to 160 ms there and stalled the game). The custom maps
// PMem_Init hook (the title's start-up thread, once per title, after the Overrides constructor) asks how many bytes
// the files want (0: none, or the module is off), takes that much from the top of the game's pool, below the page
// arena, and hands it over (null and why when it was not taken); the fill reads the files into it there. A file
// over the budget, or every file when there is no cache, is read from the hard drive as before.
unsigned OverridesImageCacheWanted();
void OverridesImageCacheFill(unsigned char *arena, unsigned bytes, const char *refused);
// Diagnostic: logs, on each change, whether the loaded script entry of each served .gscbin name carries the mod's
// bytecode. Frame thread, database idle (the caller's lookup); no heap.
void OverridesScriptCheck(OverrideFindAsset find, void *user);
// Adds a gtnw row (the game's own name and description strings) to mp/gametypesTable.csv when the loaded table
// has none; teardown restores the table. Frame thread, database idle; no heap.
void OverridesApplyModeRows(OverrideFindAsset find, void *user);
// Adds gtnw at the next index (within the reserved entries) to the gametype enum of the match rules def
// mp/recipes.def when the game's gtnw defaults, mp/recipes/gtnw.recipe, are loaded (CodXe's menu zone); teardown
// restores the enum. Frame thread, database idle; no heap.
void OverridesApplyMatchRulesGametypes(OverrideFindAsset find, void *user);
// Adds gtnw as the last name of the server's gametype list, rawfile maps/mp/gametypes/_gametypes.txt
// (without it the server spawn sets g_gametype dm), when gtnw is in the match rules enum and the menu zone's
// maps/mp/gametypes/gtnw.txt is loaded; only the TU24 list (its stored bytes compared) is changed. Teardown restores
// the asset. Frame thread, database idle; no heap.
void OverridesApplyGametypeList(OverrideFindAsset find, void *user);
// Whether the game will run the gtnw script CodXe serves (mods\gtnw, or a loaded mod's): the overrides
// module is on and gtnw.gscbin was read and accepted at start. The same for the whole launch. Without it
// OverridesApplyGametypeList leaves gtnw out of the server's list, so the server would run dm for it instead of the
// game's own gtnw script (which hangs the load), and the custom-map start hook refuses a lobby start of gtnw with a
// notification; the mode row, match rules entry and menu zone are as always.
bool OverridesGtnwScriptServed();
// A camo set picture (camo_set.cpp; constructor only). False when a mod or the images folder carries that image, or
// when the camo set's 26 images are used up.
bool OverridesAddCamoImage(const char *asset, const char *path, bool expAdjust);
// 16 KB of scratch for a reader that runs in the Overrides constructor (never later: it is the frame thread's row
// buffer). Use it instead of the stack (a system thread's, small) or the heap (the system pool's).
char *OverridesConstructorScratch(size_t &capacity);
// The mode's description in the Alternate game modes menu (localize entry OBJECTIVES_GTNW, which the menu shows for
// the gtnw row): in the frontend, while this module's gtnw row is in the mode table, the game's text followed by a
// note that the mode needs a map with a nuke site (or that its script is not loaded); the game's own text in a match. Teardown puts it back. Frame
// thread, database idle; no heap.
void OverridesApplyModeDescription(OverrideFindAsset find, void *user, bool frontend);
// A map's entities as they register (asset registration hook, database thread): notes whether they hold the nuke
// site entity (targetname gtnw_zone), adds a map the nuke site record does not hold to it with that answer, and logs
// it while gtnw is in the mode lists. No heap.
void OverridesNoteMapEnts(const void *mapEnts);
// The nuke site record: 1 when Global Thermonuclear War starts on map, 0 when it does not, -1 when the record does
// not hold the map. The record is mods\gtnw\mapsites.txt (codxe:\mapsites.txt when the mod folder has none;
// shipped with every stock map, editable); the plugin never changes an entry of the file and adds a map that is
// not listed when its entities register. The start hooks of
// the custom-map menu refuse a gtnw start on a map with 0 before anything loads; behind them the overrides module
// ends a gtnw start on such a map when the game starts on it (server thread, the game's own error). Any thread.
int OverridesMapNukeSite(const char *map);
// The text of that refusal, in the lobby and in the game's error.
const char *OverridesNoNukeSiteText();
// Appends the maps the nuke site record's file does not hold yet to it. Frame thread; no heap.
void OverridesSaveMapSites();
// Puts back what the gtnw functions above changed and still holds this module's copy; returns how many assets
// were put back. Called at teardown by the overrides module and by the custom-map menu (which applies them also
// when the overrides module is left out), while the title is still mapped.
unsigned OverridesRestoreGametypeAssets();
// The last state of OverridesApplyGametypeList ("gtnw added", "... not found", the refusal), for the map-load
// report.
const char *OverridesGametypeListState();
// 1 when the loaded entities of map (maps/mp/<map>.d3dbsp) hold the quoted value (a targetname such as
// gtnw_zone), 0 when not, -1 when not loaded. Frame thread, database idle.
int OverridesMapEntityValue(OverrideFindAsset find, void *user, const char *map, const char *value);
// Files in the active mod folder that are served (mod.ff counts as one), for the load summary.
unsigned OverridesFileCount();
// The active mod's folder name, or empty when no mod folder was read.
const char *OverridesModName();
// codxe path of the active mod's mod.ff, or empty.
const char *OverridesModFastfilePath();
// The mods that are read, in the order their zones load: the base mods ("base_mods" in codxe.json) in list order,
// then the active mod. A later mod wins over an earlier one. The names and paths are fixed from the module's
// constructor on; the functions take no heap and no lock.
unsigned OverridesModCount();
// The folder name of that mod, or empty.
const char *OverridesModNameAt(unsigned index);
bool OverridesModIsActive(unsigned index);
// codxe path of that mod's mod.ff, or empty when it has none.
const char *OverridesModFastfilePathAt(unsigned index);
// The zone that mod's mod.ff is loaded as: "mod" for the active mod, "mod_base<n>" for base mod n.
const char *OverridesModZoneAt(unsigned index);
// The mod whose mod.ff is the zone of that name, or -1 (also for a mod without a mod.ff).
int OverridesModOfZone(const char *zone);
// A light def (type 0x14) or impact fx table (0x1E) as it registers (asset registration hook, database thread, lock
// held), when one of that name is loaded and <loadedZone> is the zone index of its loaded entry. The game lets a
// zone loaded with flag 0 (a map zone, ui_mp) replace these two types (sub_821EF038), so a mod's would hold only
// until the next map: every map zone has its own impact fx table "". True when the loaded one came from a mod's
// mod.ff and the zone now loading has flag 0: the caller then answers the loaded entry and the zone's copy is not
// registered, as the game does for an asset it keeps. Logs the mod and zone. No heap.
bool OverridesKeepModAsset(int type, const char *name, unsigned loadedZone);
// imagedump: writes each named image to codxe:\dump\images\<name>.dds. names are the command's arguments; with
// none, the names come from <mod>\imagedump.txt (one per line).
void OverridesImageDump(OverrideFindAsset find, void *user, const char *const *names, unsigned count);
} // namespace mp
} // namespace iw5
