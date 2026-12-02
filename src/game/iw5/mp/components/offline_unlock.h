#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Offline unlock ("offline_unlock": true in codxe.json, off by default). Without Xbox LIVE the offline profile is
// level 1, so Create-a-Class and most weapons, attachments, camos, perks and killstreaks are locked in split screen
// and System Link. With the option on, and only while the game's mode dvars say split screen or System Link (never
// with onlinegame or xblive_privatematch set), the game is told at run time that everything is unlocked:
// - the script isItemUnlocked() and the menus' isitemunlocked() answer 1 (weapons, perks, pro perks, equipment,
//   killstreaks, deathstreaks, proficiencies and the "cac" feature itself);
// - the menus' unlockAllItems dvar (read by every Create-a-Class menu, absent from the TU24 title) is registered by
//   CodXe and set to 1, which opens the attachment, camo, reticle and proficiency lists;
// - the script getplayerdata("weaponRank", <weapon>) answers the highest weapon level weaponRankTable asks for, so the
//   class script keeps the attachments and camos the menus allowed.
// Nothing is written: no rank, XP or unlock is stored, and turning the option off brings the profile's own locks
// back. The game's unlock bookkeeping (new-item markers, gamer profile unlock bits) still reads the real stats.
class OfflineUnlock : public Module
{
  public:
    OfflineUnlock();
    ~OfflineUnlock();

    // Registers the unlockAllItems dvar when the option is on (Com_InitDvars, before the menus load).
    static void OnDvarInit();
};

// Once per drawn frame (first view, main thread): reads the mode dvars, turns the unlock on or off and logs the change.
void OfflineUnlockFrame();
} // namespace mp
} // namespace iw5
