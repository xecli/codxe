#pragma once

#include "pch.h"

// Prints through the bounded menu log, only when DevToolsDiagnostics() is on (raw words, step traces).
extern "C" void DiagPrint(const char *format, ...);

namespace iw5
{
namespace mp
{
// Developer tools: a command mailbox the PC writes over the debug link, and a frame-time overlay (cx_drawfps).
// Both run from the per-frame screen draw on the main thread.
class DevTools : public Module
{
  public:
    DevTools();
    ~DevTools();

    static void OnDvarInit();
};

// CodXe's own switches, each a bool dvar that is on by default and exists only to turn a change off for diagnosis.
// Safe on any thread; before the dvars are registered each reads as its default.
enum CodxeSwitch
{
    SWITCH_BOT_FREE_SLOTS,   // cx_bot_free_slots: a kicked test client's slot is freed after sv_zombietime
    SWITCH_BOT_NOSNAP,       // cx_bot_nosnap: no snapshot is built or sent for a test client
    SWITCH_HOST_SMOOTH,      // cx_host_smooth: smoother snapshot and clock dvars on the console that hosts
    SWITCH_HOOK_WAIT,        // cx_hook_waitserver: the SV_WaitServer hook (main thread wait numbers)
    SWITCH_HOOK_BOTTHINKS,   // cx_hook_botthinks: the SV_UpdateBots hook (bot think numbers)
    SWITCH_HOOK_SEND,        // cx_hook_send: the send phase hook (send numbers; cx_bot_nosnap needs it)
    SWITCH_HOOK_CLIENT,      // cx_hook_clientframe: the frame wait and Com_EventLoop hooks (client frame split)
    SWITCH_SERVER_CORE,      // cx_server_core: render worker thread 2 off while this console hosts (server's core)
    SWITCH_FRAME_NODELAY,    // cx_frame_nodelay: no late-start delay of the main thread in the frame wait
    SWITCH_QUIET_LINK,       // cx_quiet_debuglink: periodic numbers go to codxe.log only, not the debug link
    SWITCH_ASSET_POOLS,      // cx_asset_pools: larger asset pools where the game allows it (asset_pools.h)
    SWITCH_PREVIEW_UNLOAD,   // cx_preview_unload: custom-map preview zones are freed at each map load
    SWITCH_MATERIAL_PLANNER, // cx_material_planner: a start the material budget cannot hold is refused
    SWITCH_COUNT
};
bool CodxeSwitchOn(CodxeSwitch which);
// cx_asset_pools_scale: the size of a pool that can grow, as a multiple of its stock size (1.5 before the dvar exists).
float CodxeAssetPoolScale();

// The periodic numbers (ten-second lines, long frames, script profile): to codxe.log, and to the debug link only
// when cx_quiet_debuglink is off. Any thread.
void DevToolsLog(const char *format, ...);

// The custom-map frame hook reports how long its periodic pass took; the overlay shows the longest per second.
void DevToolsNotePass(unsigned int milliseconds);

// Investigation reports (menu registry, GSC test dvars, map-load gametype) run only when codxe:\diagnostics.txt
// exists: each prints several debug lines, which cost tens of milliseconds while a debugger listens.
bool DevToolsDiagnostics();

// Server-side numbers (devtools_server.cpp): time of the server's game frame and of the script machine, the server
// loop's own turn times, script trace calls, clients and bots. Install and Remove hook and unhook the two routines.
void ServerStatsInstall();
void ServerStatsRemove();
// Main thread, once per drawn frame. Logs the ten-second line, and with the overlay on writes up to <count> overlay
// lines from the last finished second; returns how many lines to draw (0 when no server runs on this console).
const unsigned SERVER_LINE_SIZE = 112;
unsigned ServerStatsFrame(bool overlayOn, char (*lines)[SERVER_LINE_SIZE], unsigned count);
// Main thread: a number that changes at every map start or restart of a server on this console (0 before the
// first), and whether a server ran a game frame here in the last three seconds.
unsigned ServerMapSerial();
bool ServerRunningHere();
// Main thread, once per drawn frame: installs or removes the switchable hooks (cx_hook_*) to match their dvars, only
// while no server runs here (a change made during a match applies after it).
void ServerHooksFrame();
// Server thread: the time of one SV_CalcPings (bots.cpp hooks that routine).
void ServerStatsNotePings(LONGLONG ticks);
// Server thread: the parts of one bot join (bots.cpp AddTestClient): connect, game state, enter world.
void ServerStatsNoteBotJoin(LONGLONG connectTicks, LONGLONG gameStateTicks, LONGLONG enterTicks);
// The main thread's waits in SV_WaitServer (only waits over 0.1 ms count; calls counts every call), with the caller
// (return address) that waited longest.
struct MainWaitSummary
{
    uint32_t calls, waits;
    uint32_t totalUs, worstUs;
    uint32_t topLr, topUs, topWaits;
};
// Main thread, once a second: the waits since the last call, and with <tenSeconds> those since the last call that
// asked for them. Counting runs only while <overlayOn>. False when the wait is not hooked (unexpected code).
bool MainWaitRead(bool overlayOn, MainWaitSummary &second, MainWaitSummary *tenSeconds);
// Script profile (cx_drawfps_scripts, only with cx_drawfps on): thread time by the function a thread resumed in and
// call counts by function, two lines in codxe.log every ten seconds. Main thread, once per drawn frame.
void ScriptProfileWanted(bool on);
// The game is about to load its scripts again or has shut them down: the next script load starts the function list
// afresh.
void ScriptProfileScriptsReloading();
// Client frame split (devtools_client.cpp), main thread only. ClientSplitFrame once per drawn frame (puts the hooks in
// or takes them out to match cx_hook_clientframe; counting runs while <overlayOn>). ClientSplitNoteCodxe adds CodXe's
// own time in the draw hook; ClientSplitNoteDraw after each sampled draw, with the time since the last draw and the
// time of the draw itself (logs a frame over 40 ms with its parts). ClientSplitSecond once a second writes the overlay
// line (false: nothing to draw) and with <tenDone> logs the ten-second line.
void ClientSplitFrame(bool overlayOn);
void ClientSplitNoteCodxe(LONGLONG ticks);
void ClientSplitNoteDraw(LONGLONG frameTicks, LONGLONG drawTicks);
bool ClientSplitSecond(char *line, unsigned size, bool tenDone);
// Main thread, once per drawn frame: puts the frame wait's late-start delay out or back to match cx_frame_nodelay.
void FramePacingFrame();
} // namespace mp
} // namespace iw5
