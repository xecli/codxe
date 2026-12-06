# CodXe IW5 and upstream CoD Xe

CodXe IW5 is a fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by Michael Oliver. Nearly all of the work
is in the Modern Warfare 3 module (`src/game/iw5/`). This page lists what else changed, the performance work for
hosting with bots, and notes that may help when this work is merged with upstream.

The fork is based on upstream commit
[`8b96893`](https://github.com/michaeloliverx/codxe/commit/8b96893e25e818f2872992dc298ba104977d339b) (2026-11-08).

## What CodXe IW5 adds to Modern Warfare 3

Upstream already runs on MW3 TU24 multiplayer. On top of that, this fork adds custom maps with a menu, mod folders
and base mods, image, script and asset overrides, new scripts from `mod.ff`, Global Thermonuclear War, weapon packs
and camo sets (test features), kill feed options, an offline unlock, a menu theme and fonts, GSC functions
(`cmdexec`, `replacefunc`, file access, bot control), a log file users can send, and the hosting and bot performance
work below. The user side is in [iw5.md](iw5.md).

## Performance: hosting with bots

Measured on a console hosting a Private Match on Seatown with 17 bots. Each change has its own dvar and is on by
default, so any one can be turned off to compare.

| Change | Dvar | Effect |
|---|---|---|
| No snapshots for bots | `cx_bot_nosnap` | The server built, compressed and sent a snapshot to every bot each frame, and bots never read them. With 17 bots that was most of the send phase of every server frame. |
| Server thread on its own core | `cx_server_core` | TU24 runs the server thread on the same core as the renderer's third worker. Parking that worker while hosting took the server frame from 41-57 ms to 36-42 ms, and late server frames per 10 s from 22-93 to 4-14. The client frame rate didn't change. |
| Native bot methods | (GSC) | `botcandidates`, `botcansee` and `botlookat` do the target search, visibility test and aim steps that Bot Warfare did with many script calls per bot each frame. Bot Warfare 2.4.1-XenonSE uses them when `botnative()` answers. |
| Host network settings | `cx_host_smooth` | The host's own client gets a snapshot every server frame instead of every second one, with a larger time buffer. Only applied while the settings still have their defaults. |
| No late-start delay | `cx_frame_nodelay` | The frame wait could hold the main thread up to 12 ms to line up with the swap, so a slightly longer frame missed the next vertical blank. Without the delay, frames are handed over up to a frame early. |
| Kicked bot slots freed | `cx_bot_free_slots` | Kicked bots kept their slots for good, so new bots found no room. |
| Quiet debug output | `cx_quiet_debuglink` | Printing periodic numbers to the debug output cost a 60-90 ms frame each time a debugger was attached. |

Result: 60 fps on average while hosting 17 bots, with single frames of 20 to 30 ms. `cx_drawfps` shows the server
and client numbers, so you can check the effect of each switch yourself.

## Changes outside the MW3 module

| Area | Change | Why |
|---|---|---|
| `src/detour.h` | The trampoline's saved-register slot moves below any stores the copied instructions make. | A copied prologue that calls a register-save helper (`__savegprlr_*`) wrote r27 to the same `-0x30(r1)` slot the trampoline used, and the hooked function returned a wrong r27. In MW3 this froze the host at "Awaiting challenge". Upstream hit the same problem later in T4 (`8dd6f52`) and skipped the spill for those two hooks; this fix covers every hook. |
| `src/detour.cpp` | Upstream's `e53d657` (8 KB trampoline pool and a refusal when a hook won't fit) is included. | MW3 uses about 1.7 KB of the old 4,000-byte pool at the menu. Re-installing a hook takes new space, so the old size could run out. |
| `src/common/log.cpp`, `debug_link.h` | A log file per launch (`codxe.log`, with the launch before kept), and debug output printed from a CodXe thread. | Users can send a log with a problem report. Printing on the game's own threads let another plugin that hooks debug output stall the game or the title loader. |
| `src/common/config.cpp`, `config_json.h` | A small JSON reader and the MW3 keys of `codxe.json`. The log says what reading the file found. | A typo in `codxe.json` used to fail silently; now the log names the key or the place the JSON broke. |
| `src/common/usermaps.cpp` | MW3 usermap loading. The `_preview` zone rule applies to MW3 only. | A shared `_preview` rule hid such map names in IW3 and T4. |
| `src/image/xenos_texture.cpp` | Tiling a texture level a few rows at a time. | Image replacement writes large textures from a 16 KB buffer, so it takes no memory. |
| `src/plugin_manager.cpp`, `dllmain.cpp` | Teardown order and a log line when CodXe leaves the title loader. | A hang after that line is in the title load, not in CodXe. |
| `codxe.vcxproj`, `build.py` | The MW3 sources, release packaging, and only the PDB file name in the image. | No build paths end up in the shipped plugin. |
| `tools/iw5/` | Host-side tests and `check-live-safety.py`. | See the memory notes below. |

## Notes for the upstream maintainer

**System memory and Xbox Live.** The plugin's image stays loaded from boot, and anything it allocates at start
comes from the system pool. Xbox Live sign-in, the guide and the profile pages need that pool too. At the MW3 main
menu, sign-in failed with `d0000017` when fewer than about 150 pages were free, and opening the profile in the guide
could shut the console down. That is why CodXe IW5 takes nothing from the system pool. Its large buffers come from
the title's own memory, and `tools/iw5/check-live-safety.py` keeps the image size and allocation calls in check.
This applies to every game the plugin supports.

**The plugin stays loaded across titles.** When MW3 exits to the dashboard, CodXe stays loaded, so a new
`codxe.xex` is only used after a reboot. Game threads are stopped wherever they are at title exit, sometimes inside
a hooked function, so teardown can't wait for them to leave. CodXe IW5 resets its state once the threads stop
moving. A relaunch without a reboot also starts with about 80 fewer free system pages.

**Asset pools.** The script, rawfile, string table, localize, effect and technique set pools can grow at runtime.
The game only reaches their entries through the free list. The material, image, xmodel and pixel shader pools
can't grow: the game turns their entries into indices into fixed tables. That is why a match is capped at 4704
materials. The material planner records each map's use and refuses a lobby start that won't fit.

**Script functions.** `cmdexec` and `replacefunc` take function numbers `0x9C` and `0x9E`, two file functions the
retail game leaves empty, and give them back at teardown. `replacefunc` patches the script machine's call path only
while a replacement is active.

**Addresses.** TU24 addresses are in the source next to each hook. Each hooked function's first instructions are
checked before it is hooked, and a mismatch is logged and the feature turned off, so a different title update is
safe.

## Upstream changes not in this release

Upstream has moved on since `8b96893`. Its later work, including game code in separate XEX modules, build files
under `projects/`, mod and usermap metadata, sound packs and an MW3 split-screen change (#286), is not in this
release. The release was tested on its own base, and merging upstream's newer work is planned after the release.
