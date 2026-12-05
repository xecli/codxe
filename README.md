<p align="center"><img src="docs/images/header.jpg" width="888" alt="CodXe IW5: custom maps and mods for Modern Warfare 3 on Xbox 360"></p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><img src="https://img.shields.io/badge/release-v0.1.0--beta.1-orange" alt="Release v0.1.0-beta.1"></a>
  <a href="#requirements"><img src="https://img.shields.io/badge/platform-Xbox%20360%20%7C%20MW3%20TU24-107C10" alt="Platform: Xbox 360, MW3 TU24"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0-blue" alt="Licence: GPL-3.0"></a>
  <a href="https://www.patreon.com/c/XeCLI"><img src="https://img.shields.io/badge/Patreon-Support-F96854?logo=patreon&logoColor=white" alt="Support on Patreon"></a>
  <a href="https://discord.gg/DISCORD_INVITE"><img src="https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white" alt="Discord"></a>
</p>

<h1 align="center">CodXe IW5: Modern Warfare 3 (Xbox 360, TU24) for CoD Xe</h1>

<p align="center">
  Custom maps, mods, Global Thermonuclear War and bots for Modern Warfare 3 multiplayer on the Xbox 360.
</p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><b>Download</b></a> ·
  <a href="#documentation"><b>Documentation</b></a> ·
  <a href="#get-help"><b>Get help</b></a> ·
  <a href="#support"><b>Support</b></a> ·
  <a href="#credits-and-upstream"><b>Credits</b></a>
  <br>
  <sub>Release: CodXe IW5 v0.1.0-beta.1 (pre-release, tag iw5-v0.1.0-beta.1)</sub>
</p>

CodXe IW5 extends the **Call of Duty: Modern Warfare 3 multiplayer (Xbox 360, title update 24)** support of
[CoD Xe](https://github.com/michaeloliverx/codxe), the open-source plugin for modding the Xbox 360 versions of older
Call of Duty games. It lets you play custom maps from a **CUSTOM MAPS** row in the map lists, load mods (scripts,
rawfiles, string tables, images and fastfiles) without touching the game's files, add Global Thermonuclear War as a
mode, and run bot mods such as Bot Warfare. It is for players with a modded console who want custom content in MW3,
and for modders who build maps and mods for it with [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools).

<table>
  <tr>
    <td align="center" width="33%"><a href="docs/images/custom-maps-list.jpg"><img src="docs/images/custom-maps-list.jpg" width="280" alt="Private Match map list with the CUSTOM MAPS row and its preview card"></a><br><sub>The <b>CUSTOM MAPS</b> row in the map list</sub></td>
    <td align="center" width="33%"><a href="docs/images/xbox-live-menu.jpg"><img src="docs/images/xbox-live-menu.jpg" width="280" alt="Xbox Live menu with the CodXe IW5 side panel, custom map count and ticker"></a><br><sub>Xbox Live menu: release, custom maps and ticker</sub></td>
    <td align="center" width="33%"><a href="docs/images/private-match-lobby.jpg"><img src="docs/images/private-match-lobby.jpg" width="280" alt="Private Match lobby set to Terminal in Global Thermonuclear War"></a><br><sub>Private Match: Terminal in Global Thermonuclear War</sub></td>
  </tr>
</table>

<details>
<summary><b>More screenshots</b></summary>
<br>
<table>
  <tr>
    <td align="center" width="33%"><a href="docs/images/gtnw-mode.jpg"><img src="docs/images/gtnw-mode.jpg" width="280" alt="Alternate game modes list with Global Thermonuclear War"></a><br><sub>Global Thermonuclear War in Alternate game modes (Starter Pack)</sub></td>
    <td align="center" width="33%"><a href="docs/images/test-room-loading.jpg"><img src="docs/images/test-room-loading.jpg" width="280" alt="Loading screen of the Test Room 2 custom map"></a><br><sub>Loading Test Room 2, a custom map (Starter Pack)</sub></td>
    <td align="center" width="33%"><a href="docs/images/promo-panel.jpg"><img src="docs/images/promo-panel.jpg" width="280" alt="Multiplayer menu with the COD XENON promo panel picture"></a><br><sub>Multiplayer menu with the promo picture (Starter Pack)</sub></td>
  </tr>
</table>
</details>

## Requirements

| | |
|---|---|
| Console | An Xbox 360 that runs unsigned code (RGH, JTAG or a development kit) with a dashboard that loads plugins from `launch.ini`, or [Xenia Canary](https://github.com/xenia-canary/xenia-canary) with plugins enabled (Xenia was not tested for this release) |
| Game | Call of Duty: Modern Warfare 3 with **title update 24** (TU24); the update is in the release zip ([Installing title updates](docs/title-updates.md)) |
| Mode | Multiplayer (Private Match, System Link, Split Screen). Single player and Spec Ops are not supported |

### Xbox Live

CodXe IW5 is made for Private Match, System Link and Split Screen. If you sign in to Xbox Live with it:

- A modified console can be banned from Xbox Live at any time. That risk is yours; CodXe IW5 does not change it.
  Never play public matches with it.
- Signed in, use Private Match only.
- Weapon packs save classes with weapons the stock game does not know. Before you remove a pack or the plugin, save
  those classes with stock weapons.

## Download and install

1. Download `codxe-iw5-v0.1.0-beta.1.zip` from the [Releases page](https://github.com/xecli/codxe/releases).
   Optionally also download the **Starter Pack** (`starter-pack-v0.1.0-beta.1.zip`) from the same release.
2. Install TU24 ([Installing title updates](docs/title-updates.md)).
3. Copy the zip's `_codxe` folder to the game folder, for example `Hdd:\Games\Modern Warfare 3\_codxe`.
4. Add the plugin to the `[Plugins]` section of your dashboard's `launch.ini`, keeping the lines already there:

   ```ini
   [Plugins]
   plugin1 = Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex
   ```

5. Restart the console, then start the game and open multiplayer.

New to modding? [Your first mod](https://xecli.github.io/OpenAssetTools/guide/first-mod/) takes about 15 minutes with the
Starter Pack.

The release zip is the plugin on its own: no mods, no maps and the stock menu look. The Starter Pack adds the optional
content (Global Thermonuclear War, the menu fonts, the CodXe IW5 menu theme, a menu background, two test rooms and two
example mods with source (`cx_hello`, `cx_examples`)); copy its `_codxe` folder over yours. Xenia Canary, options, [upgrading](docs/install.md#upgrading) and
[removal](docs/install.md#uninstall) are covered in [docs/install.md](docs/install.md).

## Upstream CoD Xe and CodXe IW5

Upstream CoD Xe already supports Modern Warfare 3 TU24 multiplayer. CodXe IW5 builds on that base.

| Area | Upstream CoD Xe (MW3 TU24) | CodXe IW5 |
|---|---|---|
| Scripts | GSC loader for loose compiled scripts | New scripts from a mod's `mod.ff`; loose `.gscbin` files replace stock scripts of the same or a shorter length; `replacefunc` and `cmdexec`. In the source after v0.1.0-beta.1, *not yet tested on a console*: loose `.gscbin` files that add new scripts or replace with longer ones |
| GSC functions | Bot control, file functions, client and entity flags | The same; file functions also look in the base mods. In the source after v0.1.0-beta.1, *not yet tested on a console*: a new file goes to the calling script's mod |
| Mods | One active mod in `_codxe\mods\` | One active mod and up to four base mods in `_codxe\games\iw5\mods\`; rawfiles, string tables, images and `mod.ff` |
| Custom maps | No | `usermaps` folders, a **CUSTOM MAPS** row with previews, game modes per map |
| Modes and menus | Rocket jumps | Rocket jumps, Global Thermonuclear War, menu texts, optional menu theme and background |
| Hosting | No | Freed bot slots, no snapshots for bots, smoother hosting, larger asset pools, material planner |
| Problem reports | No | `codxe.log` and `codxe.prev.log`, frame-time overlay, command mailbox |
| Included mods | `codjumper` | None in the plugin zip; the Starter Pack holds the optional mods and maps |

### Supported games

Upstream's Supported Games table, from [README.upstream.md](README.upstream.md), with a column for this release. All
games are built from the same source; only Modern Warfare 3 was tested for this release.

| Game | Title Update | Singleplayer | Multiplayer | Supported Region | Tested for this release |
| --- | --- | --- | --- | --- | --- |
| Call of Duty 2 (IW2) | TU3 | Yes | Yes | `Call of Duty 2 (USA, Europe)` | No |
| Call of Duty 3 (NGL) | TU3 | No | Yes | `Call of Duty 3 (USA, Europe)` | No |
| Call of Duty 4: Modern Warfare (IW3) | TU4 | Yes | Yes | `Call of Duty 4 - Modern Warfare (USA, Europe)` | No |
| 007: Quantum of Solace | TU2 | Yes | Yes | `007 - Quantum of Solace (USA, Europe) (En,Fr)` | No |
| Call of Duty: World at War (T4) | TU7 | Yes | Yes | `Call of Duty - World at War (USA, Europe)` | No |
| Call of Duty: Modern Warfare 2 (IW4) | TU9 | Yes | Yes | `Call of Duty - Modern Warfare 2 (USA, Europe)` | No |
| Call of Duty: Modern Warfare 2 (IW4) | TU6 | No | Yes | `Call of Duty - Modern Warfare 2 (USA, Europe)` | No |
| Call of Duty: Black Ops (T5) | TU11 | Yes | Yes | `Call of Duty - Black Ops (USA, Europe)` | No |
| Call of Duty: Modern Warfare 3 (IW5) | TU24 | No | Yes | `Call of Duty - Modern Warfare 3 (USA Europe)` | Yes (multiplayer) |

## Features

### Custom maps

| Feature | Details |
|---|---|
| Usermaps folder | Map fastfiles in `_codxe/games/iw5/usermaps/<map>/` are loaded without a signature; a folder named after a stock map replaces that map, any other name adds a new map. [Custom maps](docs/iw5.md#custom-maps), [IW5 multiplayer](docs/usermaps.md#iw5-multiplayer) |
| CUSTOM MAPS menu | A **CUSTOM MAPS** row after BONUS MAPS in the Private Match, System Link and Split Screen map lists, with each map's name, description and preview picture. [CUSTOM MAPS menu](docs/usermaps.md#custom-maps-menu) |
| Previews | Map list picture, lobby background and map vote picture from the map's preview zone. [Preview images](docs/usermaps.md#preview-images) |
| Game modes per map | A map offers only the modes its `map.arena` lists; a start in any other mode is refused with a message before anything loads. [Game modes](docs/usermaps.md#game-modes) |
| Load summary | A notification with the number of custom maps and files, and the active mod, once per launch. [Custom maps](docs/iw5.md#custom-maps) |
| Map packages | Built with the `MapPackager` of [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools). [Map package](docs/usermaps.md#map-package) |

### Mods

| Feature | Details |
|---|---|
| Mod folders | Each mod is a folder under `_codxe/games/iw5/mods/` with its files at their game paths; `active_mod` in `codxe.json` selects it. [Mod folder](docs/iw5.md#mod-folder) |
| Base mods | Up to four mods stay loaded under the active mod (`base_mods`), for example a bot mod under a game mode. [Base mods](docs/iw5.md#base-mods) |
| Rawfiles and string tables | Any file replaces the rawfile of the same path; `.csv` files replace string tables. Files are applied when the game registers the asset, before it reads it. [Mod folder](docs/iw5.md#mod-folder) |
| Images | `images/<name>.dds` replaces a loaded image, streamed weapon textures included, without taking memory; the `imagedump` command writes the template. [Mod folder](docs/iw5.md#mod-folder), [Images folder](docs/iw5.md#images-folder) |
| Script replacements | `<script>.gscbin` replaces a stock script of the same name. [Mod folder](docs/iw5.md#mod-folder) |
| `mod.ff` | An override fastfile built with OpenAssetTools, loaded at the menu; the scripts under `scripts/` in it run at every map start (`main()` and `init()`). [New scripts](docs/iw5.md#new-scripts) |
| Script data | Files under a mod's `scriptdata/` are left for the mod's scripts to read and write. [Mod folder](docs/iw5.md#mod-folder) |
| What a mod can replace | Every asset type through `mod.ff` except technique sets, and loose rawfiles, string tables, image pixels and stock scripts; base mods in list order, then the active mod, the later one wins. [What a mod can replace](docs/iw5.md#what-a-mod-can-replace) |
| Material planner | A map and mod combination that would pass the game's 4704 material limit is refused in the lobby with a message, instead of failing during the load. [`cx_material_planner`](docs/iw5.md#cx_material_planner-bool) |

### Script functions (GSC)

| Function | Details |
|---|---|
| `replacefunc(old, new)` | Every call of a stock function runs a mod's function instead, for the rest of the map. [`replacefunc`](docs/iw5.md#replacefuncfunction-old-function-new) |
| `cmdexec(command)` | Runs a console command from a script. [`cmdexec`](docs/iw5.md#cmdexecstring-command), [Compiling `cmdexec` and `replacefunc`](docs/iw5.md#compiling-cmdexec-and-replacefunc) |
| `openfile`, `closefile`, `fprintln`, `freadln` | Read and write text files in the mod folder, looked up through the base mods. [GSC functions](docs/iw5.md#gsc-functions) |
| `addtestclient` and bot control | Add bots and drive their buttons, movement and aim. [Bot control](docs/iw5.md#bot-control) |
| Player methods | Client and entity flags, brush collision. [GSC player methods](docs/iw5.md#gsc-player-methods) |

### Game modes and menus

| Feature | Details |
|---|---|
| Global Thermonuclear War | `gtnw` is offered in **Alternate game modes** (a seventh slot from CodXe IW5's menu zone). The lobby refuses maps without a nuke site; `mapsites.txt` lists them and can be edited. The mode itself is in the Starter Pack; without it the lobby refuses a start in the mode. [Global Thermonuclear War](docs/iw5.md#global-thermonuclear-war) |
| Menu texts | The Xbox Live menu side panel and ticker show the CodXe IW5 release, the number of custom maps and the active mod. [Menu texts and look](docs/iw5.md#menu-texts-and-look) |
| Menu theme | `"menu_theme": "codxe"` recolours every frontend menu; without it the menus keep the stock colours. [Menu texts and look](docs/iw5.md#menu-texts-and-look) |
| Menu background | DDS files in `_codxe/games/iw5/images/` replace menu images. [Images folder](docs/iw5.md#images-folder) |
| Rocket jumps | CoD4-style rocket jumps (`bg_rocketJump`). [Dvars](docs/iw5.md#bg_rocketjump-bool) |

### Bots and hosting

| Feature | Details |
|---|---|
| Bot support | Bot slots are freed after a kick, and no snapshots are built for bots. Bot Warfare 2.4.1-XenonSE runs as a mod. [`cx_bot_free_slots`](docs/iw5.md#cx_bot_free_slots-bool), [`cx_bot_nosnap`](docs/iw5.md#cx_bot_nosnap-bool) |
| Smoother hosting | Snapshot and clock settings for the console that hosts, the server thread on its own core, and no late-start delay in the frame wait. Each change is on by default and has its own dvar. [`cx_host_smooth`](docs/iw5.md#cx_host_smooth-bool), [`cx_server_core`](docs/iw5.md#cx_server_core-bool), [`cx_frame_nodelay`](docs/iw5.md#cx_frame_nodelay-bool) |
| Larger asset pools | Extra script, rawfile, string table, localize, effect and technique set entries for mods. [`cx_asset_pools`](docs/iw5.md#cx_asset_pools-bool-cx_asset_pools_scale-float) |

### Problem reports and developer tools

| Feature | Details |
|---|---|
| Log file | Every launch writes `codxe.log` (and keeps the launch before as `codxe.prev.log`): what was loaded or refused and why. It holds no gamertag, XUID, console ID or network address. [Log file](docs/iw5.md#log-file) |
| Frame-time overlay | `cx_drawfps` shows frame, server and script times; `cx_drawfps_scripts` names the slowest script functions. [`cx_drawfps`](docs/iw5.md#cx_drawfps-bool) |
| Command mailbox | A PC can run console commands over the debug link without a controller. [Command mailbox](docs/iw5.md#command-mailbox) |
| Diagnostics and modules | `diagnostics.txt` turns on detailed traces; `modules_off.txt` leaves modules out to narrow down a problem. [Development](docs/iw5.md#development) |
| Image dump | `imagedump <name>` writes loaded images as DDS files. [Console commands](docs/iw5.md#console-commands) |

### Starter Pack

A separate zip on the same release with optional content: the Global Thermonuclear War mode (`mods/gtnw`), the CodXe IW5
menu fonts (`mods/cxfonts`, redrawn menu and HUD fonts with Xbox button icons), the CodXe IW5 menu theme, a menu
background and promo panel picture, two small test rooms for mods and bots (`usermaps/mp_testroom` and
`usermaps/mp_testroom2`: Free-for-all, Team Deathmatch and Kill Confirmed), two example mods with their source
(`mods/cx_hello`, `mods/cx_examples`; off until you add them to `base_mods`), and a `codxe.json` that turns them on. Each part can be removed on its own. See
[Installation / folder layout](docs/iw5.md#installation--folder-layout).

## Documentation

| Document | Contents |
|---|---|
| [docs/install.md](docs/install.md) | Installation on the Xbox 360 and in Xenia Canary, first run, options, upgrading, troubleshooting, Xbox Live and recovery, uninstall |
| [Coming from Plutonium](https://xecli.github.io/OpenAssetTools/guide/from-plutonium/) | What is different from Plutonium on the PC: folders, scripts, mods, maps, files, limits |
| [docs/iw5.md](docs/iw5.md) | Everything CodXe IW5 does: folder layout, custom maps, menus, mods and what they can replace, images, weapon packs (test feature), memory and the Xbox Live check, Global Thermonuclear War, dvars, console commands, GSC functions, log file, title exit and relaunch, developer tools |
| [docs/usermaps.md](docs/usermaps.md#iw5-multiplayer) | The custom map package: files, `map.arena`, game modes, preview images, assets a package must not contain |
| [docs/title-updates.md](docs/title-updates.md) | Installing title updates |
| [docs/features.md](docs/features.md) | Feature overview of all games |
| [README.upstream.md](README.upstream.md) | The upstream CoD Xe README: the other supported games, their mods and Xenia setup |

## Not in v0.1.0-beta.1: in the source after the tag

These changes are in the source but not in the release zip, and are not tested on a console yet.

- **Kill feed settings** (*not yet tested on a console*). `codxe.json` sets how solid the kill feed is (`killfeed_opacity`,
  `0.0` to `1.0`; **1.0 by default**, so the kill feed is now solid instead of see-through; `"stock"` keeps the game's
  look) and the colour of the names in it (`killfeed_friendly_color`, `killfeed_enemy_color`,
  `killfeed_neutral_color`: a colour name or `"^0"` to `"^7"`, kill feed only). `team_color_friendly` and
  `team_color_enemy` (`"#RRGGBB"`) set the game's team colours, which are global (overhead names too). iPrintLn
  lines share the kill feed's place and get the same opacity. All local drawing. See
  [Kill feed](docs/iw5.md#kill-feed).
- **Loose sky replacement** (*not yet tested on a console*). `images/<sky image name>.dds` in a mod folder or the images
  folder now replaces a sky: a cube image, which loose images refused before (`not a 2D image`). The file must be a cube
  DDS with all six faces and the stock sky's size and format; it counts toward the 256 loose images. `imagedump` writes
  a sky as a cube DDS. See [Images](docs/iw5.md#mod-folder) and [Images folder](docs/iw5.md#images-folder).
- **Global Thermonuclear War without the Starter Pack** (*not yet tested on a console*). Symptom: with `mods/gtnw` missing
  (or its `gtnw.gscbin` refused), picking the mode started a Free-for-all match. Cause: the server's gametype list
  leaves `gtnw` out when its script is not served, and the server runs Free-for-all for a mode not in that list. Fix:
  the lobby now refuses the start before anything loads, with the notification "Global Thermonuclear War: not
  available"; the lobby stays and another mode starts as usual. See
  [Global Thermonuclear War](docs/iw5.md#global-thermonuclear-war).
- **Loose scripts and new files** (*not yet tested on a console*). A loose `.gscbin` whose name no zone carries is added at the first
  map, and a loose replacement longer than the stock script is placed in script memory. `openfile` makes a new file
  in the folder of the calling script's mod. See [Mod folder](docs/iw5.md#mod-folder).
- **Notices for common mistakes** (*not yet tested on a console*). A broken `codxe.json`, a mod folder that does not exist, a `mod.ff`
  that is not an Xbox MW3 fastfile or a usermaps folder with a missing file gets a notice at the main menu. See
  [What the notices mean](docs/install.md#what-the-notices-mean).

## Known limits

**Game and console**

- MW3 multiplayer with title update 24 only. Other title updates, single player and Spec Ops are not supported.
- Xenia Canary was not tested for this release.
- After you install a new `codxe.xex`, reboot the console. The plugin stays loaded when MW3 exits to Aurora.
- Custom maps and mods were tested on one console. In System Link or a Private Match, every console needs CodXe IW5 and
  the same maps and mods. Nothing is downloaded from the host.

**Xbox Live and memory**

- If fewer than 150 system pages are free at the main menu, CodXe IW5 shows "system memory is low" once: Xbox Live
  sign-in may fail. Restart the console if it does.
- Starting MW3 again without a reboot leaves about 80 fewer system pages. Sign-in normally still works.

**Maps and materials**

- At most 16 custom maps are listed. Custom maps cannot be used in a map rotation yet.
- A match holds at most 4704 materials, and the largest stock maps use nearly all of them. The material planner refuses
  a lobby start that would go over the limit; a map rotation or a map vote can still hit the game's error.

**Mods**

- At most four base mods, plus the active mod. Each `mod.ff` counts toward the game's 32 loaded zones and takes at
  least 64 KB of script memory for the whole launch.
- Mods, weapon packs and CodXe IW5's own menu zone are loaded into the game's zone memory, which has about 70 MB free
  at the menu. A weapon pack is refused unless 48 MB stay free for the map.
- **At most 256 loose images per launch**, counted across all mods, the images folder and the per-map folders
  together. Files after the 256th are not used (the log says so). Each image's write state is taken from title
  memory with the image cache at title start (about 370 bytes per file found); in the rare launch where the
  cache cannot be taken, only the first 32 are used (the log says so). A loose image must have the same size and format as the image
  it replaces. Images inside a `mod.ff` have no count limit.
- New scripts in `mod.ff` (under `scripts/`) share 64 scripts and 384 KB of script memory across all loaded mods. Over
  that limit, the mod whose scripts do not fit is not run.
- Loose `.gscbin` scripts: at most 64 per launch. A longer replacement or a script no zone carries must leave 256 KB of
  the game's 2 MB script memory free. Adding new loose scripts and loading longer replacements is new after
  v0.1.0-beta.1 and *not yet tested on a console*.
- Technique sets cannot be replaced. Rawfiles without a `/` in their name (such as `default_mp.cfg`) work only as loose
  files, not in `mod.ff`.
- Not supported yet: `autoexec.cfg` or `mod.cfg`, loose translation files, per-map config files and scripts.
- Weapon packs and camo sets are test features ([Weapon packs](docs/iw5.md#weapon-packs-test-feature),
  [Camos](docs/iw5.md#camos)). The items under
  [Not in v0.1.0-beta.1](#not-in-v010-beta1-in-the-source-after-the-tag) are not tested on a console yet either.
- Asset types that have no console test yet are listed on the
  [Status](https://xecli.github.io/OpenAssetTools/status/) page.

**Tools you need**

- Building CodXe IW5 from source needs Visual Studio 2010 and the Xbox 360 SDK. The SDK is not included. The release
  zip needs neither.
- A mod with new sounds needs `xma2encode` from the Xbox 360 SDK to encode them. It is not included and is not a
  public download.

The full list, with the killstreak, performance and recovery notes, is in
[docs/iw5.md](docs/iw5.md#known-limits).

## Get help

- **Discord:** ask in `#help` on the XeCLI Discord: https://discord.gg/DISCORD_INVITE
- **GitHub Issues:** report a bug on [xecli/codxe](https://github.com/xecli/codxe/issues), not on upstream CoD Xe.
- **Docs:** the [Get help](https://xecli.github.io/OpenAssetTools/guide/get-help/) page says what to check first.

Attach to a report:

1. the release tag, `iw5-v0.1.0-beta.1`, and the CodXe IW5 build string from the first line of `codxe.log`;
2. `codxe.log` from `_codxe\games\iw5\`, and `codxe.prev.log` after a crash or freeze;
3. your `codxe.json`;
4. what you did, the map and the mode.

## Building from source

Requirements: Visual Studio 2010 and the Xbox 360 SDK.

```powershell
git submodule update --init --recursive
make build          # or open codxe.sln and build Release|Xbox 360
python build.py     # builds Release and writes the release zip under build/
```

`build.py` packages the plugin with the game data under `resources/`; for IW5 the release zip carries no mods (the
mods in `resources/iw5/_codxe/mods` are distributed in the Starter Pack). See
[README.upstream.md](README.upstream.md#building) for the upstream build notes.

## MW3 Xbox 360 projects

| Project | What it is |
|---|---|
| [CodXe IW5](https://github.com/xecli/codxe) | The plugin that loads custom maps and mods in MW3 multiplayer on the Xbox 360 |
| [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools) | Tools that dump and build MW3 Xbox 360 fastfiles for mods and maps |
| [Starter Pack](https://github.com/xecli/codxe/releases) | Menu theme, fonts, Global Thermonuclear War, two test rooms and two example mods with source; a zip on the CodXe IW5 release |
| [Bot Warfare 2.4.1-XenonSE](https://github.com/xecli/iw5-bot-warfare-xenon) | Bots with a host menu made for a TV and a controller |
| [IW5 Xbox Script Collection](https://github.com/xecli/IW5-Xbox-Script-Collection) | 34 Plutonium IW5 scripts by Resxt, ported to the Xbox 360 |

Modding guide for all of them: [xecli.github.io/OpenAssetTools](https://xecli.github.io/OpenAssetTools/).

## Support

If you'd like to support development, you can do so on Patreon: https://www.patreon.com/c/XeCLI.

## Credits and upstream

This repository is a fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by Michael Oliver
([michaeloliverx](https://github.com/michaeloliverx)). Upstream provides the plugin itself and support for the other
games, and its IW5 TU24 base: the GSC loader, bot and file functions, client and entity flags, rocket jumps and the
`codjumper` mod. This fork adds the Modern Warfare 3 work described above. It builds on upstream commit
[`8b96893`](https://github.com/michaeloliverx/codxe/commit/8b96893e25e818f2872992dc298ba104977d339b) (2026-11-08). Upstream's README, with its credits
(callofduty4x, IW4x, kej, ClementDreptin, cOz and the xkelib contributors), is kept as
[README.upstream.md](README.upstream.md).

- CoD Xe by Michael Oliver (michaeloliverx) and the people its README credits.
- The Modern Warfare 3 additions in this fork (custom maps menu and usermaps, mod loader with base mods, overrides,
  GSC additions, material planner, menu fonts and theme, Starter Pack) by XeCLI.
- Maps and mods are built with [OpenAssetTools](https://github.com/Laupetin/OpenAssetTools) by Laupetin and
  contributors; IW5 Xbox 360 support is in [xecli/OpenAssetTools](https://github.com/xecli/OpenAssetTools).
- Scripts are compiled with [gsc-tool](https://github.com/xensik/gsc-tool) by xensik.
- Starter Pack: Questrial by Joe Prince (Admix Designs), SIL Open Font License 1.1; textures from
  [Poly Haven](https://polyhaven.com) (CC0).

## Licence

GNU General Public License v3.0, as upstream CoD Xe: see [LICENSE](LICENSE). Call of Duty: Modern Warfare 3 is a game
by Infinity Ward and Activision; this project is not affiliated with them.
