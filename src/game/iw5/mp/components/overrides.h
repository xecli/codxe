#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Drop-in overrides from the active mod folder (codxe:\mods\<mod>\, _codxe\games\iw5\mods\<mod>\ on the console):
//   <path>             a rawfile at its game path (default_systemlink.cfg, maps/mp/x.vision, ...); the whole asset is
//   replaced,
//                      so never a file that differs per install (DLC arenas)
//   <path>.csv         a string table at its game path (mp/gametypestable.csv, ...)
//   images/<name>.dds  replaces the pixels of the loaded image <name> (same size, format and mip count)
//   mod.ff             an override zone, loaded once at the frontend through the usermaps admission
// The folder is read once, when the plugin starts. The custom-map menu verifies the engine's asset lookup byte for
// byte, so nothing here hooks it: overrides are written into the loaded assets in place, from the frame.
class Overrides : public Module
{
  public:
    Overrides();
    ~Overrides();
};

// The engine's asset lookup for an exact, loaded asset, or null; supplied by the caller that knows the database
// is idle (the custom-map menu's frame).
typedef void *(*OverrideFindAsset)(void *user, int type, const char *name);

// Writes every override whose asset is loaded and does not carry it yet. Frame thread, database idle; no heap.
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
// Copies the active mod's .gscbin for <name> into the zone script <zoneScript> (its bytecode into the zone's
// script memory, its buffer and lengths into the zone's ScriptFile). False when there is none or it does not fit.
bool OverridesServeScript(const char *name, void *zoneScript);
// Notes the image <name> as it registers (asset registration hook, database thread) when the images folder
// or the active mod has a file for it; OverridesApplyPendingImages writes it on the first frame its texture is set
// up. No heap, no file access.
void OverridesApplyRegisteredImage(const char *name, const void *registered);
// Writes each noted image whose texture is now set up (frame thread, every frame; no database lookup, no heap).
// The periodic pass stays the fallback.
void OverridesApplyPendingImages();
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
// imagedump: writes each named image to codxe:\dump\images\<name>.dds. names are the command's arguments; with
// none, the names come from <mod>\imagedump.txt (one per line).
void OverridesImageDump(OverrideFindAsset find, void *user, const char *const *names, unsigned count);
} // namespace mp
} // namespace iw5
