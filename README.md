<p align="center"><img src="docs/images/header.jpg" width="888" alt="CodXe IW5: custom maps and mods for Modern Warfare 3 on Xbox 360"></p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><img src="https://img.shields.io/badge/release-v0.1.0--beta.1-orange" alt="Release v0.1.0-beta.1"></a>
  <a href="#requirements"><img src="https://img.shields.io/badge/platform-Xbox%20360%20%7C%20MW3%20TU24-107C10" alt="Platform: Xbox 360, MW3 TU24"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0-blue" alt="Licence: GPL-3.0"></a>
  <a href="https://www.patreon.com/c/XeCLI"><img src="https://img.shields.io/badge/Patreon-Support-F96854?logo=patreon&logoColor=white" alt="Support on Patreon"></a>
  <!-- DISCORD_INVITE: put the invite code in place of DISCORD_INVITE and move the next line out of this comment.
  <a href="https://discord.gg/DISCORD_INVITE"><img src="https://img.shields.io/badge/Discord-Join-5865F2?logo=discord&logoColor=white" alt="Discord"></a>
  -->
</p>

<h1 align="center">CodXe IW5: Modern Warfare 3 (Xbox 360, TU24) for CoD Xe</h1>

<p align="center">
  Custom maps, mods, Global Thermonuclear War and bots for Modern Warfare 3 multiplayer on the Xbox 360.
</p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><b>Download</b></a> ·
  <a href="#documentation"><b>Documentation</b></a> ·
  <a href="#reporting-problems"><b>Report a problem</b></a> ·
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

**Xbox LIVE.** CodXe IW5 is made for Private Match, System Link and split screen. If you sign in to Xbox LIVE with it:

- A modified console can be banned from Xbox LIVE at any time. That risk is yours; CodXe IW5 does not change it.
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

The release zip is the plugin on its own: no mods, no maps and the stock menu look. The Starter Pack adds the optional
content (Global Thermonuclear War, the menu fonts, the CodXe IW5 menu theme, a menu background and two test rooms); copy
its `_codxe` folder over yours. Xenia Canary, options, [upgrading](docs/install.md#upgrading) and
[removal](docs/install.md#uninstall) are covered in [docs/install.md](docs/install.md).

## Features

### Custom maps

Map folders loaded without a signature, a **CUSTOM MAPS** row with previews, per-map game modes and a load summary.

<details>
<summary>Custom map features</summary>

| Feature | Details |
|---|---|
| Usermaps folder | Map fastfiles in `_codxe/games/iw5/usermaps/<map>/` are loaded without a signature; a folder named after a stock map replaces that map, any other name adds a new map. [Custom maps](docs/iw5.md#custom-maps), [IW5 multiplayer](docs/usermaps.md#iw5-multiplayer) |
| CUSTOM MAPS menu | A **CUSTOM MAPS** row after BONUS MAPS in the Private Match, System Link and Split Screen map lists, with each map's name, description and preview picture. [CUSTOM MAPS menu](docs/usermaps.md#custom-maps-menu) |
| Previews | Map list picture, lobby background and map vote picture from the map's preview zone. [Preview images](docs/usermaps.md#preview-images) |
| Game modes per map | A map offers only the modes its `map.arena` lists; a start in any other mode is refused with a message before anything loads. [Game modes](docs/usermaps.md#game-modes) |
| Load summary | A notification with the number of custom maps and files, and the active mod, once per launch. [Custom maps](docs/iw5.md#custom-maps) |
| Map packages | Built with the `MapPackager` of [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools). [Map package](docs/usermaps.md#map-package) |

</details>

### Mods

Mod folders with base mods, rawfile, string table, image and script replacements, `mod.ff` with new scripts, and a
material planner.

<details>
<summary>Mod features</summary>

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

</details>

### Script functions (GSC)

`replacefunc`, `cmdexec`, file functions, bot control and player methods for mod scripts.

<details>
<summary>Script functions</summary>

| Function | Details |
|---|---|
| `replacefunc(old, new)` | Every call of a stock function runs a mod's function instead, for the rest of the map. [`replacefunc`](docs/iw5.md#replacefuncfunction-old-function-new) |
| `cmdexec(command)` | Runs a console command from a script. [`cmdexec`](docs/iw5.md#cmdexecstring-command), [Compiling `cmdexec` and `replacefunc`](docs/iw5.md#compiling-cmdexec-and-replacefunc) |
| `openfile`, `closefile`, `fprintln`, `freadln` | Read and write text files in the mod folder, looked up through the base mods. [GSC functions](docs/iw5.md#gsc-functions) |
| `addtestclient` and bot control | Add bots and drive their buttons, movement and aim. [Bot control](docs/iw5.md#bot-control) |
| Player methods | Client and entity flags, brush collision. [GSC player methods](docs/iw5.md#gsc-player-methods) |

</details>

### Game modes and menus

Global Thermonuclear War as a seventh alternate mode, live menu texts, an optional menu theme and background, and
rocket jumps.

<details>
<summary>Game mode and menu features</summary>

| Feature | Details |
|---|---|
| Global Thermonuclear War | `gtnw` is offered in **Alternate game modes** (a seventh slot from CodXe IW5's menu zone). The lobby refuses maps without a nuke site; `mapsites.txt` lists them and can be edited. The mode itself is in the Starter Pack. [Global Thermonuclear War](docs/iw5.md#global-thermonuclear-war) |
| Menu texts | The Xbox Live menu side panel and ticker show the CodXe IW5 release, the number of custom maps and the active mod. [Menu texts and look](docs/iw5.md#menu-texts-and-look) |
| Menu theme | `"menu_theme": "codxe"` recolours every frontend menu; without it the menus keep the stock colours. [Menu texts and look](docs/iw5.md#menu-texts-and-look) |
| Menu background | DDS files in `_codxe/games/iw5/images/` replace menu images. [Images folder](docs/iw5.md#images-folder) |
| Rocket jumps | CoD4-style rocket jumps (`bg_rocketJump`). [Dvars](docs/iw5.md#bg_rocketjump-bool) |

</details>

### Bots and hosting

Freed bot slots, no snapshots for bots, smoother hosting and larger asset pools, each with its own dvar.

<details>
<summary>Bot and hosting features</summary>

| Feature | Details |
|---|---|
| Bot support | Bot slots are freed after a kick, and no snapshots are built for bots. Bot Warfare 2.4.1-XenonSE runs as a mod. [`cx_bot_free_slots`](docs/iw5.md#cx_bot_free_slots-bool), [`cx_bot_nosnap`](docs/iw5.md#cx_bot_nosnap-bool) |
| Smoother hosting | Snapshot and clock settings for the console that hosts, the server thread on its own core, and no late-start delay in the frame wait. Each change is on by default and has its own dvar. [`cx_host_smooth`](docs/iw5.md#cx_host_smooth-bool), [`cx_server_core`](docs/iw5.md#cx_server_core-bool), [`cx_frame_nodelay`](docs/iw5.md#cx_frame_nodelay-bool) |
| Larger asset pools | Extra script, rawfile, string table, localize, effect and technique set entries for mods. [`cx_asset_pools`](docs/iw5.md#cx_asset_pools-bool-cx_asset_pools_scale-float) |

</details>

### Problem reports and developer tools

A privacy-safe log file, a frame-time overlay, a command mailbox, diagnostics switches and an image dump.

<details>
<summary>Developer tool features</summary>

| Feature | Details |
|---|---|
| Log file | Every launch writes `codxe.log` (and keeps the launch before as `codxe.prev.log`): what was loaded or refused and why. It holds no gamertag, XUID, console ID or network address. [Log file](docs/iw5.md#log-file) |
| Frame-time overlay | `cx_drawfps` shows frame, server and script times; `cx_drawfps_scripts` names the slowest script functions. [`cx_drawfps`](docs/iw5.md#cx_drawfps-bool) |
| Command mailbox | A PC can run console commands over the debug link without a controller. [Command mailbox](docs/iw5.md#command-mailbox) |
| Diagnostics and modules | `diagnostics.txt` turns on detailed traces; `modules_off.txt` leaves modules out to narrow down a problem. [Development](docs/iw5.md#development) |
| Image dump | `imagedump <name>` writes loaded images as DDS files. [Console commands](docs/iw5.md#console-commands) |

</details>

### Starter Pack

A separate zip on the same release with optional content: the Global Thermonuclear War mode (`mods/gtnw`), the CodXe IW5
menu fonts (`mods/cxfonts`, redrawn menu and HUD fonts with Xbox button icons), the CodXe IW5 menu theme, a menu
background and promo panel picture, two small test rooms for mods and bots (`usermaps/mp_testroom` and
`usermaps/mp_testroom2`: Free-for-all, Team Deathmatch and Kill Confirmed), and a `codxe.json` that turns them on. Each part can be removed on its own. See
[Installation / folder layout](docs/iw5.md#installation--folder-layout).

### Mods made for CodXe IW5

- [Bot Warfare 2.4.1-XenonSE](https://github.com/xecli/iw5-bot-warfare-xenon): bots with an in-game host menu.
- [IW5 Xbox Script Collection](https://github.com/xecli/IW5-Xbox-Script-Collection): 34 of Resxt's scripts (game
  modes, an on-screen menu, map vote and more), each as its own mod.

## Documentation

| Document | Contents |
|---|---|
| [docs/install.md](docs/install.md) | Installation on the Xbox 360 and in Xenia Canary, first run, options, upgrading, troubleshooting, Xbox LIVE and recovery, uninstall |
| [Coming from Plutonium](https://xecli.github.io/OpenAssetTools/guide/from-plutonium/) | What is different from Plutonium on the PC: folders, scripts, mods, maps, files, limits |
| [docs/iw5.md](docs/iw5.md) | Everything CodXe IW5 does: folder layout, custom maps, menus, mods and what they can replace, images, weapon packs (test feature), memory and the Xbox LIVE check, Global Thermonuclear War, dvars, console commands, GSC functions, log file, title exit and relaunch, developer tools |
| [docs/usermaps.md](docs/usermaps.md#iw5-multiplayer) | The custom map package: files, `map.arena`, game modes, preview images, assets a package must not contain |
| [docs/title-updates.md](docs/title-updates.md) | Installing title updates |
| [docs/features.md](docs/features.md) | Feature overview of all games |
| [README.upstream.md](README.upstream.md) | The upstream CoD Xe README: the other supported games, their mods and Xenia setup |

## Known limits

- **At most 16 custom maps are listed.** Each listed map keeps its preview zone loaded, and the game holds only about
  32 zones. Further map folders are not listed. Map folder names are `mp_` names of at most 31 characters.
- **A match holds at most 4704 materials** (the game's own limit), and the largest stock maps use nearly all of them.
  On those maps mods can add only a few dozen materials. The material planner refuses a lobby start that would go over
  the limit; a start that skips the lobby (a map rotation or a map vote) can still hit the game's error.
- New scripts in `mod.ff` share 64 scripts and 384 KB of script memory across all loaded mods; a mod's script
  replacement may not be longer than the stock script it replaces.
- The other games CoD Xe supports are built from the same source but **were not tested on a console for this
  release**. Please report a problem in another game here, not upstream.
- Xenia Canary was not tested for this release.
- Single player and Spec Ops are not supported for Modern Warfare 3.
- **Weapon packs** (`weapons/`) load only when `weapons_on` in `codxe.json` names them. See
  [Weapon packs](docs/iw5.md#weapon-packs-test-feature).
  - Each pack zone must leave 48 MB of zone memory free for the maps. Two large packs together can need more, and
    then a pack is not loaded (the log says `its pack zone was not loaded`). Load fewer packs.
  - The kill feed shows the picture the pack gives the weapon, often the stock weapon it was made from.
  - Per-weapon stats are not saved for pack weapons. Weapon XP and weapon level work.
  - Not every attachment of every pack weapon has been tested. Each pack's README lists the tested status of its
    attachments; some sniper attachments show the weapon invisible or the scope view offset.
  - The game's class check knows only the stock weapons; CodXe IW5 lets it check a pack weapon as a stock weapon of
    the same class, so a class keeps its pack weapons (a primary weapon as the secondary still needs Overkill).
  - That check works with the stock class script only. A mod that replaces `maps/mp/gametypes/_class` turns it off,
    and classes with pack weapons then spawn with the M4A1 and USP .45.
- Camo sets (`camos/`) are a test feature: documented in [Camos](docs/iw5.md#camos), not fully tested on a console for
  this release.
- **Killstreak icons on the host.** After you change your killstreaks, the d-pad pictures of the console that hosts
  can still show the old streaks, because the game sends only the values that changed. The streaks you earn are the
  ones you picked.
- **Killstreak tables.** The class script lists a class's streaks by kill cost, so two streaks with the same cost in
  one class keep only one of them. In a replaced killstreak table, give every streak its own kill cost.
- **Install a new `codxe.xex`, then reboot.** CodXe IW5 stays loaded when MW3 exits to Aurora, so a new plugin file is
  used only after a reboot.
- **Starting MW3 again without a reboot** leaves about 80 fewer system pages (about 240 at the main menu instead of
  about 330). Xbox LIVE sign-in normally still works; if it fails, reboot the console.
- **Performance:** hosting a Private Match with 17 bots runs at 60 fps on average, with single frames of 20 to 30 ms
  (during loads, menus and bot joins up to several hundred ms). Replaced player animations in a mod (12 bots playing
  them) add no measurable frame time. Split screen was not measured.
- Gold and other shiny camos look flat in the two Starter Pack test rooms (stock maps are fine).
- **Other consoles.** Custom maps and mods with new assets were tested on one console only. For System Link or a
  private match with other consoles, every console needs CodXe IW5 and the same maps and mods; this was not tested
  for this release. Nothing is downloaded from the host.
- After a freeze or a crash, reboot the console before starting MW3 again. See
  [Xbox LIVE and recovery](docs/install.md#xbox-live-and-recovery).

## Reporting problems

Open an issue on [xecli/codxe](https://github.com/xecli/codxe/issues) (not on upstream CoD Xe) with:

1. the release tag, `iw5-v0.1.0-beta.1`;
2. the CodXe IW5 build string from the first line of `_codxe/games/iw5/codxe.log`;
3. `codxe.log` and `codxe.prev.log` from `_codxe/games/iw5/`;
4. what you did, the map and mode, and the mods in your `codxe.json`.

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

## Support

CodXe IW5 is free. If you would like to support its further development and testing on real consoles, you can do so on [Patreon](https://www.patreon.com/c/XeCLI). Bug reports help too: see [Reporting problems](#reporting-problems).

## Credits and upstream

This repository is a fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by
[michaeloliverx](https://github.com/michaeloliverx). Upstream provides the plugin itself and support for the other
games, and its IW5 TU24 base: the GSC loader, bot and file functions, client and entity flags, rocket jumps and the
`codjumper` mod. This fork adds the Modern Warfare 3 work described above. It builds on upstream commit
[`8b96893`](https://github.com/michaeloliverx/codxe/commit/8b96893e25e818f2872992dc298ba104977d339b) (2026-11-08). Upstream's README, with its credits
(callofduty4x, IW4x, kej, ClementDreptin, cOz and the xkelib contributors), is kept as
[README.upstream.md](README.upstream.md).

- CoD Xe by michaeloliverx and the people its README credits.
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
