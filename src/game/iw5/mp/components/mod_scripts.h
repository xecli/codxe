#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// New scripts from the active mod: every ScriptFile the mod's zone (mod.ff) registers under the folder scripts/
// is loaded with the game's own script loader when a map starts, next to the stock scripts. Its main() runs after
// the game mode's main() and its init() after the game mode has started. Nothing is keyed on a script, map or mode
// name: the folder scripts/ inside the mod's own zone is the rule.
//
// With base mods ("base_mods" in codxe.json) the scripts of every mod's zone are taken, the base mods' first and
// the active mod's last; the limits count them together. Two mods with a script of the same name: the game keeps
// one asset of that name, and that one is run.
//
// The zone loader places the bytecode in the game's script memory; this module adds no bytecode of its own. Without
// a mod.ff the module places no hook, and with a mod.ff that carries no scripts/ entry the hooks only call the
// game's routines.
class ModScripts : public Module
{
  public:
    ModScripts();
    ~ModScripts();
};

// Empties what an earlier launch noted. The module's constructor does this itself; the plugin calls it for a launch
// that leaves the module out.
void ModScriptsResetForLaunch();

// A ScriptFile a mod's zone registered (the usermaps registration hook, database thread, while the reader's file
// is an admitted mod.ff): <registered> is the asset the game keeps, <loaded> whether the game's entry of that
// name holds it and <mod> the mod the zone belongs to (its place in the overrides module's list of mods). Names
// outside scripts/ are ignored. No heap, no file access, no lock.
void ModScriptsNoteZoneScript(const char *name, const void *registered, bool loaded, unsigned mod);
} // namespace mp
} // namespace iw5
