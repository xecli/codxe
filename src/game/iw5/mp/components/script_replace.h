#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// replacefunc(function <old>, function <new>): from the call on, every script call of <old> runs <new> instead,
// whoever the caller is (a plain call, a method call, a thread, a call through a function value), until the game
// shuts the map's scripts down. Returns 1, or 0 when the replacement is refused (the reason is logged).
//
// No bytecode is changed. The game's script machine has one place every script call passes with the position of
// the function it is about to enter; while at least one replacement is active that place calls into this module,
// which swaps the position. The place is patched at the first replacement of a map and put back when the
// replacements are undone, so a session that never calls replacefunc runs the game's own code throughout.
void GScr_ReplaceFunc();

// Entry watch: a native look at the parameters of a few script functions, chosen by the position of their first
// bytecode byte, just before such a function runs (weapon_packs.cpp: the class script's weapon checks). It uses the
// same place in the script machine as replacefunc and keeps that place patched while it is on.
struct ScriptStackValue
{
    uint32_t value;
    uint32_t type; // 2 a string (value: its canonical string number), 8 the marker below a call's parameters
};
// At each script load (the script machine stopped): the positions to watch, at most <capacity>; 0 watches nothing
// for that map.
typedef unsigned (*ScriptEntryResolve)(const unsigned char **positions, unsigned capacity);
// Script thread, inside the machine, as a watched function is entered: <index> is the position's index in the
// answer of the resolve routine, top[0] the call's first parameter (or the marker when it has none). It may change
// the parameter values. No heap, no file call, no floating point, no logging.
typedef void (*ScriptEntryFilter)(unsigned index, ScriptStackValue *top);
// Frame thread. Takes effect at the next script load (the place is patched only while the machine is stopped).
void ScriptEntryWatchSet(ScriptEntryResolve resolve, ScriptEntryFilter filter);
// Stops watching; puts the game's code back unless replacefunc or the call counts still need the place.
void ScriptEntryWatchClear();
// Called at the start of each script load, after ReplaceFuncReset: asks the resolve routine for the positions.
void ScriptEntryWatchLoad();

// Undoes every replacement and puts the game's code back. Called when the game shuts its scripts down (map end,
// fast restart), when it starts loading scripts, and when the module is torn down. <when> names the caller in the
// log line; nothing is logged when no replacement was active.
void ReplaceFuncReset(const char *when);

// Call counts for the script profile (cx_drawfps_scripts, devtools_server.cpp). Server thread, outside the script
// machine (the start of a game frame): on patches the same place and counts every script call by the position of the
// function entered; off puts the game's code back unless a replacement still needs the place. The reset above stops
// counting until the next call with on.
void ScriptCallCountSet(bool on);

struct ScriptCallTop
{
    const unsigned char *pos; // the function's first bytecode byte
    uint32_t calls;
};
// The most called functions since the last call, most first, and the total; then starts counting afresh. Server
// thread, outside the script machine.
unsigned ScriptCallCountTop(ScriptCallTop *out, unsigned max, uint32_t *total, uint32_t *dropped);
} // namespace mp
} // namespace iw5
