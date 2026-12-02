#pragma once

#include "pch.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{
// Camo sets: _codxe\games\iw5\camos\<set>\ holds camos.json (one entry per camo it has: the camoTable row, the camo's
// name there, its display name and description) and, per camo, weapon_camo_<camo>.dds (the pattern every weapon's camo
// material tiles), weapon_camo_menu_<camo>_sm.dds (the camo menu's square swatch) and weapon_camo_menu_<camo>.dds
// (the Create-a-Class band behind the class's weapon). codxe.json's "camo_set" picks a set for
// every camo, "camos" picks per camo ("mw3" or a set name, in camoTable order from row 1). Gold (camoTable's gold row)
// always stays MW3's. The pictures go through the overrides module's image replacement; the names and descriptions
// replace the camo's localized strings at the frontend. Weapons, classes and saved data are not touched: the camo
// slots stay the same 13, only what they look like and are called changes. With "period" per camo and a "guns" table,
// every gun's camo materials of a replaced row get detailScale = density(gun) * copies / period(camo) (CamoSetApply).

// Reads the choice and the sets' files (Overrides constructor, plugin start). Logs the active set.
void CamoSetRead();
// The names and descriptions, and the per-gun scales (frame thread, database idle). zones: the loaded zones' key; the
// scales are written in one round of passes after it changes (map and zone loads), not during a match.
void CamoSetApply(OverrideFindAsset find, void *user, unsigned zones);
// Puts the localized strings and the materials' constant tables back (Overrides teardown).
void CamoSetTeardown();
} // namespace mp
} // namespace iw5
