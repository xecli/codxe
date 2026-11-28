#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// The game's asset pools (TU24). Each asset type has a fixed array of entries in the image's data and a free list
// through them (pool table 0x825A3D40, sizes 0x825A3A80, alloc handlers 0x825A3BE0, free handlers 0x825A3C90). A
// zone that needs one entry more than the free list holds ends the game with "Exceeded limit of <n> '<type>'
// assets." (0x821EE250).
//
// Usage: the free list of a pool is walked (bounded) and used = entries in the pool - entries on the free list.
// Any thread; the answer is exact while the database is idle. False when the pool is not one listed in
// asset_pools.cpp or the walk met a word that is no entry (the list changed while it was read).
bool AssetPoolUsage(unsigned type, unsigned &used, unsigned &limit);

// Larger pools (cx_asset_pools, on by default; cx_asset_pools_scale, the new size as a multiple of the stock size,
// 1.5 by default, 1 to 4): extra entries for the pools whose entries the game reaches only through their free list
// are taken in one block of the title's memory and put on the free list. Pools the game also reads by entry index
// (material, image, xmodel, pixelshader) keep their size; asset_pools.cpp says why. Main thread, frontend, database
// idle (the custom-maps frame hook calls it before it loads any zone of its own). Once per launch; later calls return.
void AssetPoolsExtend();

// One log line with the use of the material pool and of the pools that were made larger. <when> names the moment.
void AssetPoolsReport(const char *when);

// Material budget planner (cx_material_planner, on by default). The material pool holds 4704 entries, of which the
// game can use 4703, and the renderer's material sort (0x82414F20) gives a sorted index of 12 bits to every material
// whose sort key is not 54 (2D): sorted by key, so with any material of a key above 54 the highest index is the total
// count, else the count below 54; 4095 at most ("Exceeded limit of %d sorted materials."). The planner remembers,
// per map, the pool use (the highest seen while it loaded), the sorted use and CodXe's own resident cost (its class 1
// zones: the mods' zones, codxe_ui, and the preview zones when they stay loaded) from the map's last load, and each
// such zone's cost, in codxe:\state\materials.txt. Before a start it predicts the map's use with this launch's CodXe
// zones; a map it has not seen yet starts (the log says so). Main thread, all of them; no heap; file I/O only in
// MaterialPlannerSave.
struct MaterialPrediction
{
    unsigned pool;        // predicted pool use
    unsigned poolLimit;   // 4703
    unsigned sorted;      // predicted highest sorted index + 1
    unsigned sortedLimit; // 4095
    unsigned codxe;       // CodXe's resident cost in this launch
    bool over;            // pool > poolLimit or sorted > sortedLimit
};
// A CodXe zone that stays loaded for the launch has loaded: <label> names it (the mod's folder, codxe_ui, "preview
// zones" for the preview zones that stay loaded, whose batches add up), <before> and <after> are the material pool
// use around its load.
void MaterialPlannerNoteZone(const char *label, unsigned before, unsigned after, bool add);
// The connection left the frontend: forgets the last load's peak and logs the prediction for the map that loads.
void MaterialPlannerLoadStart();
// Each frame while a map loads: the highest pool use seen.
void MaterialPlannerLoadSample();
// The map has loaded: logs the counters and records the map.
void MaterialPlannerMapLoaded();
// The prediction for a start of <map>. False when the planner is off or has not seen the map (the log says so).
bool MaterialPlannerPredict(const char *map, MaterialPrediction &out);
// The refusal for a prediction that is over, named after <name> ("<name> + mods need 4731 of 4704 materials").
void MaterialPlannerRefusalText(const char *name, const MaterialPrediction &p, char *out, unsigned capacity);
// Frontend, periodic pass: reads the state file once per launch, and writes it when a record changed.
void MaterialPlannerSave();

// Forgets the extra entries (the block is the title's and goes with it) and the planner's measurements of the launch
// (its records stay). Called when the plugin's modules are torn down at title exit.
void AssetPoolsReset();
} // namespace mp
} // namespace iw5
