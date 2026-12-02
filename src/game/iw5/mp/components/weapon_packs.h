#pragma once

#include "pch.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{
// Weapon packs: _codxe\games\iw5\weapons\<pack>\ holds mod.ff (the weapons) and weapons.json (one entry per weapon:
// name, category, display string, menu picture, description, optional stat bars). A pack is on when its folder is
// there and codxe.json's "weapons_off" does not name it. For the weapons of the packs that are on, CodXe IW5:
// - loads each pack's mod.ff as an extra zone at the frontend (as the mods' zones, class 1);
// - adds a row per weapon to mp/statsTable.csv and an unlock row (rank 0) to mp/unlocktable.csv;
// - adds the weapon to the player data weapon enum within its reserved entries (a slot kept for good in
//   codxe:\state\weapon_packs.txt), so classes can be saved with it;
// - fills free slots of the loaded Create-a-Class weapon lists of the weapon's category, copying a used slot of the
//   same list with its weapon name swapped (in memory; an occupied slot is never changed);
// - skips per-weapon stat writes (player data and match data) for pack weapons, so saved stats are never touched.
// A slot whose pack is missing or off reads as its category's default weapon. Without packs and without the state
// file nothing at all is changed.

// Reads the packs and the slot record (Overrides constructor, plugin start). Logs each pack.
void WeaponPacksRead();
// Puts back everything the packs changed in the title's data (Overrides teardown).
void WeaponPacksTeardown();
// The zones of the packs that are on, in load order, with the material planner's name for each (the pack folder).
unsigned WeaponPacksZoneCount();
const char *WeaponPacksZoneAt(unsigned index);
const char *WeaponPacksLabelAt(unsigned index);
// The mod.ff of a pack zone, for the fastfile redirection; false for any other zone.
bool WeaponPacksZonePath(const char *zone, char *path, size_t capacity);
// The periodic pass (frame thread, database idle): tables, enum, menus. zonesSettled: the frontend zone requests
// (mods, packs) are done, so a weapon that is not loaded now is not in its pack.
void WeaponPacksApply(OverrideFindAsset find, void *user, bool zonesSettled);
// The game's free zone memory (its physical memory pool), false when the pool does not read as expected.
bool WeaponPacksZoneMemoryFree(unsigned &bytes);
// Before a pack zone loads: false (logged; the pack's weapons are refused) when it does not fit. A zone needs what it
// took at an earlier load (codxe:\state\zone_memory.txt), else twice its mod.ff, and 4 MB must stay free.
bool WeaponPacksZoneAllowed(const char *zone, unsigned freeBytes, bool known);
// After a CodXe zone loaded: the zone memory it took, recorded by its planner label (mod, pack or codxe_ui).
void WeaponPacksNoteZoneMemory(const char *label, unsigned used);
// True when the string table asset's values are the packs' copy built on values (Overrides keeps such a table).
bool WeaponPacksTableStandsOn(const void *asset, const void *values);
} // namespace mp
} // namespace iw5
