# CodXe IW5 and upstream CoD Xe

CodXe IW5 is a fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by Michael Oliver. Nearly all of the work
is in the Modern Warfare 3 module (`src/game/iw5/`). This page is for people who work on the plugin: what the fork
adds, the performance work for hosting with bots, what changed outside the MW3 module, how to build it, and notes
that may help when this work is merged with upstream.

The fork is based on upstream commit
[`8b96893`](https://github.com/michaeloliverx/codxe/commit/8b96893e25e818f2872992dc298ba104977d339b) (2026-11-08).

## What CodXe IW5 adds to Modern Warfare 3

Upstream already runs on MW3 TU24 multiplayer. Its MW3 module has the loose `.gscbin` script loader, the file
functions (`openfile` and the others), `addtestclient` with the basic bot methods (`botaction`, `botmovement`,
`botangles`, `botstop`), the client and entity flag methods, and rocket jumps.

On top of that, this fork adds:

- custom maps with their own row in the map list, and the map package format;
- mod folders with base mods, and loose rawfile, string table and image replacements;
- `mod.ff` zones: new assets, replaced stock assets, and new scripts that run at every map start;
- `cmdexec` and `replacefunc` for scripts, and the fast bot methods (`botcandidates`, `botcansee`, `botlookat`);
- Global Thermonuclear War as a mode, kill feed options, an offline unlock and a menu theme;
- bounces (`sv_enableBounces`, `sv_allAnglesBounces`), a working Old School Mode, and a larger `codjumper` mod
  (see [CodJumper](#codjumper) below);
- weapon packs and camo sets (test features);
- a log file per launch that users can send, and on-screen notices for common mistakes;
- the hosting and bot performance work below.

The user side is in [iw5.md](iw5.md).

## CodJumper

Upstream's MW3 CodJumper (`resources/iw5/_codxe/mods/codjumper`) has save and load, UFO mode, god mode, clones, an
Old School Mode toggle, pistol cycling, the RPG switch and a speed display. Upstream's `patches.cpp` also holds a
bounce patch (`EnableBouncing`) and a jump slowdown patch, both commented out. This fork changes:

- `src/game/iw5/mp/components/pm.cpp`: bounces. `sv_enableBounces` removes the two instructions in
  `PM_StepSlideMove` that stopped bounces (the same bytes as upstream's comment); `sv_allAnglesBounces` makes the
  bounce call to `PM_ProjectVelocity` always project the velocity. Both dvars are replicated to clients and stay off
  in public Xbox LIVE matchmaking. Each instruction word is checked before it is changed and written back when the
  dvar goes off.
- The same file: `jump_height`. TU24 loads the constant 39.0 in four places (the jump start, the step height, the
  above-the-peak test and the clamp at the top of a jump) and never reads the dvar, so Old School Mode had no effect.
  Those loads now read a value CodXe keeps: 39.0, or `jump_height` when it differs.
- `cj.gsc` and the new `cj_menu.gsc`: a menu, a save history of 50 positions, the g-flip bind (prone in mid-air), a
  position bot, a menu colour, and the mode's settings (no fall damage, unlimited sprint, no jump slowdown).
- The compiled `.gscbin` files: the flag byte before each vector constant is set as the game's own compiler sets
  it. gsc-tool writes 0 there, and the game then treats the constant as heap memory when the value is released.

Not done yet: double bounces (a value of 2 works like 1), and a list of known bounce spots on the stock maps.

## Performance: hosting with bots

Each change has its own dvar and is on by default, so any one can be turned off to compare.

- **No snapshots for bots** (`cx_bot_nosnap`). The server built, compressed and sent a snapshot to every bot each
  frame, and bots never read them. With 17 bots that was most of the send phase of every server frame.
- **Server thread on its own core** (`cx_server_core`). TU24 runs the server thread on the same core as the
  renderer's third worker. That worker is parked while hosting, which shortens the server frame.
- **Native bot methods** (GSC). `botcandidates`, `botcansee` and `botlookat` do the target search, visibility test
  and aim steps that Bot Warfare did with many script calls per bot each frame.
- **Host network settings** (`cx_host_smooth`). The host's own client gets a snapshot every server frame instead of
  every second one, with a larger time buffer, only while the settings still have their defaults.
- **No late-start delay** (`cx_frame_nodelay`). The frame wait could hold the main thread to line up with the swap,
  so a slightly longer frame missed the next vertical blank.
- **Kicked bot slots freed** (`cx_bot_free_slots`). Kicked bots kept their slots for good, so new bots found no room.
- **Quiet debug output** (`cx_quiet_debuglink`). With a debugger attached, each periodic print to the debug output
  cost a long frame.

Result: 60 fps on average while hosting 17 bots. `cx_drawfps` shows the server and client numbers, so you can check
the effect of each switch yourself.

## Changes outside the MW3 module

- `src/detour.h`: the trampoline's saved-register slot moves below any stores the copied instructions make. A copied
  prologue that calls a register-save helper (`__savegprlr_*`) wrote r27 to the slot the trampoline used, which froze
  the MW3 host at "Awaiting challenge". Upstream hit the same problem later in T4 (`8dd6f52`) and worked around it
  for those two hooks; this fix covers every hook.
- `src/detour.cpp`: upstream's `e53d657` (a larger trampoline pool and a refusal when a hook won't fit) is included,
  because re-installing hooks in MW3 could run out of the old pool.
- `src/common/log.cpp`, `debug_link.h`: a log file per launch (`codxe.log`, with the launch before kept), and debug
  output printed from a CodXe thread, so another plugin that hooks debug output cannot stall the game.
- `src/common/config.cpp`, `config_json.h`: a small JSON reader and the MW3 keys of `codxe.json`; the log names a
  misspelt key or where the JSON broke.
- `src/common/usermaps.cpp`: MW3 usermap loading. The `_preview` zone rule applies to MW3 only, so IW3 and T4 maps
  with such names still show.
- `src/image/xenos_texture.cpp`: tiling a texture level a few rows at a time, so image replacement needs only a small
  buffer.
- `src/plugin_manager.cpp`, `dllmain.cpp`: teardown order, and a log line when CodXe leaves the title loader.
- `codxe.vcxproj`, `build.py`: the MW3 sources, release packaging, and no build paths in the shipped plugin.
- `tools/iw5/generate-custom-maps-data.py`: writes the generated custom maps menu headers from
  `resources/iw5/custom_maps`.

## Notes for the upstream maintainer

**System memory and Xbox Live.** The plugin's image stays loaded from boot, and anything it allocates at start
comes from the system pool. Xbox Live sign-in, the guide and the profile pages need that pool too. At the MW3 main
menu, sign-in failed when that pool ran low, and opening the profile in the guide could shut the console down. That
is why CodXe IW5 takes nothing from the system pool. Its large buffers come from the title's own memory, so keep the
plugin image small and new allocations out of the system pool. This applies to every game the plugin supports.

**The plugin stays loaded across titles.** When MW3 exits to the dashboard, CodXe stays loaded, so a new
`codxe.xex` is only used after a reboot. Game threads are stopped wherever they are at title exit, sometimes inside
a hooked function, so teardown can't wait for them to leave. CodXe IW5 resets its state once the threads stop
moving. A relaunch without a reboot also starts with less free system memory.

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

## Building from source

You need Visual Studio 2010 and the Xbox 360 SDK.

```powershell
git submodule update --init --recursive
make build          # or open codxe.sln and build Release|Xbox 360
python build.py     # builds Release and writes the release zip under build/
```

`build.py` packages the plugin with the game data under `resources/`. For Modern Warfare 3 the release zip carries one
mod, `codjumper`. The other mods under `resources/iw5/_codxe/mods` (`cxfonts`, `gtnw`) are in the Starter Pack. Upstream's build notes are in
[README.upstream.md](../README.upstream.md#building).

## Running commands from a PC

A PC can run console commands over the debug link without a controller. In the plugin's memory, find the block that
starts with `CXMB`, write the command at offset 12 and set the word at offset 8 to 1. The plugin runs the command on
the next frame and adds 1 to the word at offset 4. Use it for dvars and other commands; a `map` command sent this way
starts the load but does not finish it.

## Upstream changes not in this release

Upstream has moved on since `8b96893`. Its later work, including game code in separate XEX modules, build files
under `projects/`, mod and usermap metadata, sound packs and an MW3 split-screen change (#286), is not in this
release. Merging upstream's newer work is planned after the release.
