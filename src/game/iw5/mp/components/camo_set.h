#pragma once

#include "pch.h"
#include "overrides.h"

namespace iw5
{
namespace mp
{
// Camo sets: _codxe\games\iw5\camos\<set>\ holds camos.json (one entry per camo it has: the camoTable row, the camo's
// name there, its display name and description) and, per camo, weapon_camo_<camo>.dds (the pattern every weapon's camo
// material tiles) and weapon_camo_menu_<camo>.dds (the Create-a-Class picture). codxe.json's "camo_set" picks a set for
// every camo, "camos" picks per camo ("mw3" or a set name, in camoTable order from row 1). Gold (camoTable's gold row)
// always stays MW3's. The pictures go through the overrides module's image replacement; the names and descriptions
// replace the camo's localized strings at the frontend. Weapons, classes and saved data are not touched: the camo
// slots stay the same 13, only what they look like and are called changes.

// Reads the choice and the sets' files (Overrides constructor, plugin start). Logs the active set.
void CamoSetRead();
// The names and descriptions (frame thread, database idle).
void CamoSetApply(OverrideFindAsset find, void *user);
// Puts the localized strings back (Overrides teardown).
void CamoSetTeardown();
} // namespace mp
} // namespace iw5
