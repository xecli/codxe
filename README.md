<p align="center"><img src="docs/images/header.jpg" width="888" alt="CodXe IW5: custom maps and mods for Modern Warfare 3 on Xbox 360"></p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><img src="https://img.shields.io/badge/release-v1.0.0-blue" alt="Release v1.0.0"></a>
  <a href="#requirements"><img src="https://img.shields.io/badge/platform-Xbox%20360%20%7C%20MW3%20TU24-107C10" alt="Platform: Xbox 360, MW3 TU24"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0-blue" alt="Licence: GPL-3.0"></a>
</p>

<p align="center">
  <a href="https://discord.gg/7fyndzCjkk"><img src="docs/images/button-discord.svg" width="250" height="40" alt="Join us on Discord"></a>
  <a href="https://www.patreon.com/c/XeCLI"><img src="docs/images/button-patreon.svg" width="250" height="40" alt="Support us on Patreon"></a>
  <a href="https://x.com/saveeditors"><img src="docs/images/button-x.svg" width="250" height="40" alt="Follow us on X: @saveeditors"></a>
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
  <sub>Release: CodXe IW5 v1.0.0 (tag iw5-v1.0.0)</sub>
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

- **Console:** an Xbox 360 that runs unsigned code (RGH, JTAG or a development kit) with a dashboard that loads
  plugins from `launch.ini`. [Xenia Canary](https://github.com/xenia-canary/xenia-canary) with plugins enabled may work
  but was not tested for this release.
- **Game:** Call of Duty: Modern Warfare 3 with **title update 24** (TU24). The update is in the release zip
  ([Installing title updates](docs/title-updates.md)).
- **Mode:** multiplayer (Private Match, System Link, Split Screen). Single player and Spec Ops are not supported.

### Xbox Live

CodXe IW5 is made for Private Match, System Link and Split Screen. If you sign in to Xbox Live with it:

- A modified console can be banned from Xbox Live at any time. That risk is yours; CodXe IW5 does not change it.
  Never play public matches with it.
- Signed in, use Private Match only.
- Weapon packs save classes with weapons the stock game does not know. Before you remove a pack or the plugin, save
  those classes with stock weapons.

## Download and install

1. Download `codxe-iw5-v1.0.0.zip` from the [Releases page](https://github.com/xecli/codxe/releases).
   Optionally also download the **Starter Pack** (`starter-pack-v1.0.0.zip`) from the same release.
2. Install TU24 ([Installing title updates](docs/title-updates.md)).
3. Copy the zip's `_codxe` folder to the game folder, for example `Hdd:\Games\Modern Warfare 3\_codxe`.
4. Add the plugin to the `[Plugins]` section of your dashboard's `launch.ini`, keeping the lines already there:

   ```ini
   [Plugins]
   plugin1 = Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex
   ```

5. Restart the console, then start the game and open multiplayer.

New to modding? [Your first mod](https://xecli.github.io/OpenAssetTools/guide/first-mod/) takes about 15 minutes with the
Starter Pack. Porting a mod from Plutonium on the PC? [Coming from Plutonium](https://xecli.github.io/OpenAssetTools/guide/from-plutonium/) lists what is
different.

The release zip is the plugin on its own: no mods, no maps and the stock menu look. The Starter Pack adds the optional
content (Global Thermonuclear War, the menu fonts, the CodXe IW5 menu theme, a menu background, two test rooms and 20
example mods with source); copy its `_codxe` folder over yours. Xenia Canary, options, [upgrading](docs/install.md#upgrading) and
[removal](docs/install.md#uninstall) are covered in [docs/install.md](docs/install.md).

## Upstream CoD Xe and CodXe IW5

Upstream CoD Xe already supports Modern Warfare 3 TU24 multiplayer: a loader for loose compiled scripts, bot control,
file functions, client and entity flags, rocket jumps, one active mod and the `codjumper` mod. CodXe IW5 builds on that
base and adds custom maps with a **CUSTOM MAPS** row, up to four base mods under the active mod, new scripts from a
mod's `mod.ff`, image, string table and asset overrides, `replacefunc` and `cmdexec`, Global Thermonuclear War, a menu
theme, smoother hosting with bots, larger asset pools, the material planner, and a log file for problem reports
(upstream has debug output only). The plugin zip holds no mods; the Starter Pack holds the optional mods and maps.
The changes outside the MW3 module and notes for merging are in [docs/iw5-upstream.md](docs/iw5-upstream.md).

The other games in upstream's [README.upstream.md](README.upstream.md) (Call of Duty 2, 3 and 4, Quantum of Solace,
World at War, Modern Warfare 2 and Black Ops) are built from the same source and are in the same plugin, but only
Modern Warfare 3 multiplayer was tested on a console for this release.

## Features

Everything is described in [docs/iw5.md](docs/iw5.md).

- **Custom maps.** Map fastfiles in `_codxe/games/iw5/usermaps/<map>/` load without a signature and are listed in a
  **CUSTOM MAPS** row of the Private Match, System Link and Split Screen map lists, with name, description and preview.
  A map offers only the modes its `map.arena` lists. Packages are built with OpenAssetTools' `MapPackager`
  ([Custom maps](docs/iw5.md#custom-maps), [map package](docs/usermaps.md#iw5-multiplayer)).
- **Mods.** A folder under `_codxe/games/iw5/mods/` with loose rawfiles, string tables, images and `.gscbin`
  scripts, and a `mod.ff` that can add or replace almost any asset. One active mod plus up to four base mods
  ([Mod folder](docs/iw5.md#mod-folder), [Base mods](docs/iw5.md#base-mods),
  [What a mod can replace](docs/iw5.md#what-a-mod-can-replace)).
- **Script functions.** `replacefunc`, `cmdexec`, file functions, bot control and player methods
  ([GSC functions](docs/iw5.md#gsc-functions), [GSC player methods](docs/iw5.md#gsc-player-methods)).
- **Global Thermonuclear War** in Alternate game modes; the mode itself is in the Starter Pack
  ([Global Thermonuclear War](docs/iw5.md#global-thermonuclear-war)).
- **Menus and look.** CodXe IW5 texts in the Xbox Live menu, an optional menu theme and background, kill feed and
  team colours, CoD4-style rocket jumps ([Menu texts and look](docs/iw5.md#menu-texts-and-look),
  [Kill feed](docs/iw5.md#kill-feed)).
- **Bots and hosting.** Freed bot slots, no snapshots for bots, smoother hosting and larger asset pools, each with
  its own dvar. The material planner refuses a map and mod combination that would pass the game's 4704 material
  limit in the lobby, before the load ([Dvars](docs/iw5.md#dvars)).
- **Problem reports.** Notices at the main menu for common mistakes, a `codxe.log` per launch, a frame-time overlay
  and the `imagedump` command ([What the notices mean](docs/install.md#what-the-notices-mean),
  [Log file](docs/iw5.md#log-file)).

### Starter Pack

A separate zip on the same release with optional content: the Global Thermonuclear War mode (`mods/gtnw`), the CodXe IW5
menu fonts (`mods/cxfonts`, redrawn menu and HUD fonts with Xbox button icons), the CodXe IW5 menu theme, a menu
background and promo panel picture, two small test rooms for mods and bots (`usermaps/mp_testroom` and
`usermaps/mp_testroom2`: Free-for-all, Team Deathmatch and Kill Confirmed), 20 example mods
with their source and the modding tools (one for each type of mod tested on a console: icons, sounds, animations,
menus, effects, a new weapon, player models and more; each is off until you add it to `base_mods`), and a `codxe.json`
that turns on the theme and fonts. Each part can be removed on its own. See
[Installation / folder layout](docs/iw5.md#installation--folder-layout).

## Documentation

- [docs/install.md](docs/install.md): installing on the Xbox 360 and in Xenia Canary, options, upgrading,
  troubleshooting, Xbox Live and recovery, uninstalling.
- [docs/iw5.md](docs/iw5.md): what CodXe IW5 does: folders, custom maps, mods, images, weapon packs, Global
  Thermonuclear War, options, dvars, GSC functions, log file.
- [docs/usermaps.md](docs/usermaps.md#iw5-multiplayer): the custom map package: files, `map.arena`, game modes,
  preview images.
- [Coming from Plutonium](https://xecli.github.io/OpenAssetTools/guide/from-plutonium/): what is different from
  Plutonium on the PC.
- [docs/iw5-upstream.md](docs/iw5-upstream.md): how CodXe IW5 differs from upstream CoD Xe.
- [docs/title-updates.md](docs/title-updates.md), [docs/features.md](docs/features.md) (all games) and
  [README.upstream.md](README.upstream.md) (the upstream README: other games, their mods, Xenia setup).

## Known limits

- MW3 multiplayer with title update 24 only. Xenia Canary was not tested for this release.
- After you install a new `codxe.xex`, reboot the console: the plugin stays loaded when MW3 exits to the dashboard.
- In System Link or a Private Match, every console needs CodXe IW5 and the same maps and mods. Nothing is downloaded
  from the host.
- If system memory is low at the main menu, CodXe IW5 says so once: restart the console if Xbox Live sign-in fails.
- At most 16 custom maps are listed, and custom maps cannot be used in a map rotation yet.
- A match holds at most 4704 materials; the largest stock maps leave room for about 20 more. The material planner
  refuses a lobby start that would go over, but a map rotation or map vote can still hit the game's error.
- At most four base mods; each weapon pack must leave 48 MB of zone memory free for the map.
- New scripts in `mod.ff`: 64 scripts and 384 KB across all mods. Loose `.gscbin` scripts: 64 per launch.
- At most 256 loose images per launch, each the same size and format as the image it replaces.
- Technique sets cannot be replaced. `autoexec.cfg`, `mod.cfg` and loose translation files are not supported yet.
- Weapon packs and camo sets are test features. New sounds need `xma2encode` from the Xbox 360 SDK (not included).

More detail: [docs/iw5.md#known-limits](docs/iw5.md#known-limits).

## Get help

- **Discord:** ask in `#help` on the XeCLI Discord: https://discord.gg/7fyndzCjkk
- **GitHub Issues:** report a bug on [xecli/codxe](https://github.com/xecli/codxe/issues), not on upstream CoD Xe.
- **Docs:** the [Get help](https://xecli.github.io/OpenAssetTools/guide/get-help/) page says what to check first.

Attach to a report:

1. the release tag, `iw5-v1.0.0`, and the CodXe IW5 build string from the first line of `codxe.log`;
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

- [CodXe IW5](https://github.com/xecli/codxe): the plugin that loads custom maps and mods in MW3 multiplayer.
- [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools): tools that dump and build MW3 Xbox 360
  fastfiles for mods and maps.
- [Starter Pack](https://github.com/xecli/codxe/releases): menu theme, fonts, Global Thermonuclear War, two test rooms
  and 20 example mods with source, a zip on the CodXe IW5 release.
- [Bot Warfare 2.4.1-XenonSE](https://github.com/xecli/iw5-bot-warfare-xenon): bots with a host menu made for a TV
  and a controller.
- [IW5 Xbox Script Collection](https://github.com/xecli/IW5-Xbox-Script-Collection): 34 Plutonium IW5 scripts by
  Resxt, ported to the Xbox 360.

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
