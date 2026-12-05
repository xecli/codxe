#pragma once

#include "pch.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{
// Weapon packs: _codxe\games\iw5\weapons\<pack>\ holds mod.ff (the weapons) and weapons.json (one entry per weapon:
// name, category, display string, menu picture, description, optional stat bars). A pack loads only when codxe.json's
// "weapons_on" names it or one of its weapons ("weapons_off" takes weapons out again). For the named weapons CodXe IW5:
// - loads each pack's mod.ff as an extra zone at the frontend (as the mods' zones, class 1), when the memory budget
//   allows it (WeaponPacksZoneAllowed);
// - adds a row per weapon to mp/statsTable.csv and an unlock row (rank 0) to mp/unlocktable.csv;
// - adds the weapon to the player data weapon enum within its reserved entries (a slot kept for good in
//   codxe:\state\weapon_packs.txt), so classes can be saved with it;
// - fills free slots of the loaded Create-a-Class weapon lists of the weapon's category, copying a used slot of the
//   same list with its weapon name swapped (in memory; an occupied slot is never changed);
// - skips per-weapon stat writes (player data and match data) for pack weapons, so saved stats are never touched.
// While a pack weapon is added, a slot whose pack is missing or off reads as its category's default weapon.
// Without a loaded pack weapon nothing at all is changed, hooked or allocated, slot record or not: the plugin's
// image and its constructors' memory are the system pool's, which the dashboard, the guide and Xbox Live need, so
// this module keeps no records in the image and takes its memory from the title pool, on the frame thread, when
// weapons_on names something.

// Plugin start (Overrides constructor): notes whether weapons_on names anything. Reads and takes nothing.
void WeaponPacksRead();
// Puts back everything the packs changed in the title's data (Overrides teardown).
void WeaponPacksTeardown();
// The zones of the packs that are on, in load order, with the material planner's name for each (the pack folder).
// The first call on the frame thread reads the slot record and the named packs into title memory.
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
// Before a pack zone loads, the budget check: false (logged; the pack's weapons are refused) unless 170 system pages
// are free (dashboard, guide, Xbox Live), the title pages for the table copies are free, and the zone memory holds
// what the zone needs (what it took at an earlier load, codxe:\state\zone_memory.txt, else twice its mod.ff) with
// "weapons_keep_free_mb" (48) MB left free after it.
bool WeaponPacksZoneAllowed(const char *zone, unsigned freeBytes, bool known);
// After a CodXe zone loaded: the zone memory it took, recorded by its planner label (mod, pack or codxe_ui).
void WeaponPacksNoteZoneMemory(const char *label, unsigned used);
// One log line with the free system pages, title pages and zone memory ("[Memory] <when>: ...").
void WeaponPacksLogMemory(const char *when);
// Frame thread: logs each change of the free system pages (every 5 s at most; match: the title is in a game).
void WeaponPacksWatchSystemPool(bool match);
// The free 4 KB title and system pages (MmQueryStatistics); false when the kernel does not answer.
bool WeaponPacksPagesFree(unsigned &title, unsigned &system);
// The low-water mark: the fewest free system pages any page count of this launch saw (0 before the first).
unsigned WeaponPacksSystemPagesLow();
// At plugin start: the mark counts from this launch (the module stays loaded between titles).
void WeaponPacksResetSystemPagesLow();
// The Xbox Live check. Xbox Live sign-in, the guide and the profile pages take their memory from the system pool
// (4 KB pages); when it runs dry the sign-in fails (d0000017, 8015190E with "XBL timeout triggered") or the console
// freezes. Console figures: 324 to 340 pages free at the main menu after a reboot when CodXe takes none; about 240
// (236 to 242) at every later MW3 start without a reboot, because the system keeps about 80 pages after the first
// title exit (a fixed drop: relaunches start flat, CodXe takes 0); a sign-in at 236 worked and a match went down to
// 125. A sign-in used 51 pages when it worked and more than 180 when it went through the update prompt. Failures
// seen: a main menu at 184 when CodXe took 156 at start (sign-in failed), and 121 to 166 on earlier builds that hung.
// Sign-ins at 172 and 157 pages worked on r447/r454 (2026-12-03, owner), so the warning starts below 150.
// So: CodXe's start may take at most CODXE_LIVE_INIT_MAX_PAGES. At the first main menu of a launch the verdict is
// "ok" with CODXE_LIVE_FLOOR_PAGES free (the comfortable level), "low" from CODXE_LIVE_RISK_PAGES up (logged only:
// the usual figure after a relaunch without a reboot), and "FAILED" below it or when the start took too much: then
// the player is also told once to restart the console if sign-in fails. tools/iw5/check-live-safety.py reads the
// same lines from a console log.
const unsigned CODXE_LIVE_INIT_MAX_PAGES = 8, CODXE_LIVE_FLOOR_PAGES = 280, CODXE_LIVE_RISK_PAGES = 150;
// At the end of the plugin's start (its constructor's thread): what the start took from the system pool.
void WeaponPacksLiveCheckStart(unsigned before, unsigned after);
// At the main menu, once the frontend zones are in (frame thread). The first call of a launch gives the verdict.
void WeaponPacksLiveCheckMenu();
// CodXe's memory guard: true when bytes of physical memory may be taken on this thread (its pool: title or system)
// and leave at least titleFloor title or CODXE_GUARD_SYSTEM_PAGES system pages free; else false, and who is logged
// with the numbers. Xbox Live sign-in (d0000017 when it cannot get them) and the other modules need these pages at the
// main menu. titleFloor is CODXE_GUARD_TITLE_PAGES for every feature but the weapon packs, which keep 64 (their
// TITLE_FLOOR_PAGES, weapon_packs.cpp) and check their whole budget before each pack zone.
const unsigned CODXE_GUARD_TITLE_PAGES = 126, CODXE_GUARD_SYSTEM_PAGES = 181;
bool CodxeMemoryAllows(unsigned bytes, const char *who, unsigned titleFloor = CODXE_GUARD_TITLE_PAGES);
// True when the string table asset's values are the packs' copy built on values (Overrides keeps such a table).
bool WeaponPacksTableStandsOn(const void *asset, const void *values);
} // namespace mp
} // namespace iw5
