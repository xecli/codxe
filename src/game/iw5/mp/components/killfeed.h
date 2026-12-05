#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Kill feed settings from codxe.json (docs/iw5.md "Kill feed"), all local drawing:
// - killfeed_opacity (1.0 by default): the resting alpha of game message window 0, the kill feed and iPrintLn lines.
//   Item_GameMsgWindow_Paint is hooked; for window 0 the item's foreColor alpha is replaced for the call and put back
//   after it. The per-line fade in and out stays.
// - killfeed_friendly_color / _enemy_color / _neutral_color: the colour code the kill feed gives a name. The routine
//   that picks it (called only from CG_Obituary) is hooked; its answer '8', '9' or '7' is replaced by the code set.
// - team_color_friendly / _enemy: cg_TeamColor_MyTeam / cg_TeamColor_EnemyTeam, written while they hold their default
//   (global: overhead names and other team-coloured text too).
class Killfeed : public Module
{
  public:
    Killfeed();
    ~Killfeed();
};

// Once per drawn frame (first view, main thread): writes the team colour dvars set in codxe.json once the game has
// registered them, and again whenever they are back at their default (a map load). Nothing without the module.
void KillfeedFrame();
} // namespace mp
} // namespace iw5
