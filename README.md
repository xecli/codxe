<p align="center"><img src="docs/images/header.png" width="888" alt="CodXe IW5 v1.0.0: Call of Duty modding environment for Xbox 360 and Xenia, with MW3 support"></p>

<p align="center">
  <a href="https://github.com/xecli/codxe/releases"><img src="docs/images/badge-release.svg" alt="Release v1.0.0"></a>
  <a href="#what-you-need"><img src="docs/images/badge-platform.svg" alt="Platform: Xbox 360, MW3 TU24"></a>
  <a href="LICENSE"><img src="docs/images/badge-licence.svg" alt="Licence: GPL-3.0"></a>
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
  <a href="#where-to-go-next"><b>Documentation</b></a> ·
  <a href="#get-help"><b>Get help</b></a> ·
  <a href="#support"><b>Support</b></a> ·
  <a href="#credits"><b>Credits</b></a>
  <br>
  <sub>Release: CodXe IW5 v1.0.0 (tag iw5-v1.0.0)</sub>
</p>

CodXe IW5 is a plugin for **Call of Duty: Modern Warfare 3 multiplayer on the Xbox 360 (title update 24)**. With it
the game loads custom maps and mods from a folder next to the game, without changing the game's own files. It is our
fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by Michael Oliver, the open-source plugin for modding the
Xbox 360 versions of older Call of Duty games.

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
    <td align="center" width="33%"><a href="docs/images/bots-scoreboard.jpg"><img src="docs/images/bots-scoreboard.jpg" width="280" alt="Free-for-all scoreboard with 18 players, most of them bots"></a><br><sub>A full lobby with bots (Bot Warfare SE)</sub></td>
    <td align="center" width="33%"><a href="docs/images/promo-panel.jpg"><img src="docs/images/promo-panel.jpg" width="280" alt="Multiplayer menu with the COD XENON promo panel picture"></a><br><sub>Multiplayer menu with the promo picture (Starter Pack)</sub></td>
  </tr>
</table>
</details>

## What you can do with it

- **Play custom maps.** Maps in the `usermaps` folder show up in a **CUSTOM MAPS** row of the Private Match, System
  Link and Split Screen map lists, with a name, a description and a preview picture.
- **Load mods.** Scripts, menus, weapons, sounds, images and more, each mod in its own folder. Up to four mods stay
  loaded together, plus one active mod on top.
- **Play with bots.** [Bot Warfare SE](https://github.com/xecli/iw5-bot-warfare-xenon/tree/xenonse) runs as a
  mod, and a console hosting 17 bots runs at 60 fps on average.
- **Play new modes.** Global Thermonuclear War from the
  [Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack), and Gun Game, One in the Chamber and others from the
  [script collection](https://github.com/xecli/IW5-Xbox-Script-Collection/tree/xbox-ports).
- **Make your own.** New scripts, `replacefunc`, file access and bot control for script writers; fastfiles built with
  [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools/tree/iw5-xenon) for everything else.

## What you need

- An Xbox 360 that runs unsigned code (RGH, JTAG or a development kit), with a dashboard that loads plugins from
  `launch.ini`.
- Call of Duty: Modern Warfare 3 with **title update 24** (TU24). The update is in the release zip.
- A way to copy files to the console: FTP or a USB drive.

CodXe IW5 works in multiplayer only: Private Match, System Link and Split Screen. Single player and Spec Ops are not
supported. On Xenia Canary 02d2cb5 the game reaches the multiplayer menu with CodXe IW5 loaded; matches were
played on a console only.

## Xbox Live

> [!WARNING]
> A modified console can be banned from Xbox Live at any time. That risk is yours, and CodXe IW5 does not change it.
> **Never play public matches with it.** Signed in, use Private Match only.

If you use weapon packs, save your classes with stock weapons before you remove a pack or the plugin. More on keeping
the console healthy online: [Xbox Live and recovery](docs/install.md#xbox-live-and-recovery).

## Install

1. Download `codxe-iw5-v1.0.0.zip` from the [Releases page](https://github.com/xecli/codxe/releases).
2. Install TU24 from the zip's `title-updates` folder ([Installing title updates](docs/title-updates.md)).
3. Copy the zip's `_codxe` folder into the game folder, for example `Hdd:\Games\Modern Warfare 3\_codxe`.
4. Add the plugin to the `[Plugins]` section of your dashboard's `launch.ini`, keeping the lines already there:

   ```ini
   [Plugins]
   plugin1 = Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex
   ```

5. Restart the console, start the game and open multiplayer.

When it works, a notification names the game and its title update as the game starts, and the side panel of the Xbox
Live menu names the CodXe IW5 release. Upgrading, Xenia Canary and removal are in [docs/install.md](docs/install.md).

## Add maps and mods

The plugin brings one mode, CodJumper (`mods\codjumper`, see [its README](resources/iw5/_codxe/mods/codjumper/README.md)); the menus keep their stock look and there
are no custom maps yet. Everything you add goes into `_codxe\games\iw5\` in the game folder:

```text
_codxe\games\iw5\
    codxe.json            which mods to load
    mods\
        cxfonts\          menu fonts (Starter Pack)
        bot_warfare\      Bot Warfare SE
        rx_gun_game\      Gun Game (script collection)
    usermaps\
        mp_testroom\      a custom map (Starter Pack)
```

Maps need no setup: a folder in `usermaps` is listed in the **CUSTOM MAPS** row. Mods are named in `codxe.json`:

```json
{
  "base_mods": ["cxfonts", "bot_warfare", "rx_gun_game"],
  "active_mod": "",
  "menu_theme": "codxe"
}
```

- `base_mods` holds up to four mod folders, loaded in the order you list them.
- `active_mod` is one more mod, read last. Where two mods carry the same file, the later one wins, and the active mod
  wins over every base mod. Files a script opens itself, such as Bot Warfare waypoints, come from the active mod
  first, then from the first base mod that has them.
- `menu_theme` turns on the CodXe IW5 menu colours.

The file is read when the game starts, so restart the game after a change. There is no `codxe.json` at first: copy
`codxe.example.json` to `codxe.json` and edit it, or take the one from the Starter Pack.

> [!TIP]
> New here? Install the [Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack) next: `starter-pack-v1.0.0.zip`
> is on the CodXe IW5 release page and on the Starter Pack's own. It turns on the menu theme and fonts, adds Global
> Thermonuclear War and a small test map, and has 28 example mods to try and to learn from.

## Where to go next

**To play**

- [Install and upgrade](docs/install.md): Xbox 360, Xenia Canary, upgrading, Xbox Live and recovery, removal.
- [Troubleshooting](docs/troubleshooting.md): what to check first, what each on-screen notice means, how to report a
  problem.
- [CodJumper](resources/iw5/_codxe/mods/codjumper/README.md): turning the mode on, the buttons, the menu and its
  limits.
- [Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack),
  [Bot Warfare SE](https://github.com/xecli/iw5-bot-warfare-xenon/tree/xenonse) and the
  [script collection](https://github.com/xecli/IW5-Xbox-Script-Collection/tree/xbox-ports): the content to add.

**To make mods and maps**

- [Your first mod](https://github.com/xecli/iw5-xbox-starter-pack/blob/main/docs/first-mod.md), in the Starter Pack:
  change an example, build it and see it in the game.
- [Coming from Plutonium](docs/from-plutonium.md): what works differently on the console.
- [The IW5 reference](docs/iw5.md): the mod folder, `codxe.json` keys, dvars, GSC functions, weapon packs, camo sets
  and every limit.
- [Custom map packages](docs/usermaps.md#iw5-multiplayer): files, `map.arena`, game modes and preview pictures.
- [OpenAssetTools IW5 Xbox 360](https://xecli.github.io/OpenAssetTools/): the tools that build `mod.ff` files and map
  packages.

**To work on the plugin**

- [What CodXe IW5 changes](docs/iw5-upstream.md): what the fork adds, the hosting performance work, building from
  source and notes for Michael Oliver, who maintains CoD Xe.
- [CoD Xe's README](README.upstream.md): Michael Oliver's README, with the other games CoD Xe supports. They are in
  the same plugin; this release was made for Modern Warfare 3.

## Good to know

- After you install a new `codxe.xex`, reboot the console. The plugin stays loaded when MW3 exits to the dashboard.
- In System Link or a Private Match with other consoles, every console needs CodXe IW5 and the same maps and mods.
  Nothing is downloaded from the host.
- At most 16 custom maps are listed.
- A match holds at most 4704 materials. The largest stock maps leave room for about 20 more, a smaller map such as
  Seatown about 330. CodXe IW5 refuses a lobby start that would go over and tells you why.
- Weapon packs and camo sets are test features.

Every limit is listed in [the reference](docs/iw5.md#known-limits).

## Get help

- **Discord:** ask in `#help` on the XeCLI Discord: https://discord.gg/7fyndzCjkk
- **GitHub Issues:** report a bug on [xecli/codxe](https://github.com/xecli/codxe/issues), not on CoD Xe.
- **First checks:** [Troubleshooting](docs/troubleshooting.md).

Attach to a report: `codxe.log` and `codxe.prev.log` from `_codxe\games\iw5\`, your `codxe.json`, the map and mode,
and what you did.

## Support

If you'd like to support development, you can do so on Patreon: https://www.patreon.com/c/XeCLI.

## Credits

CodXe IW5 is a fork of [CoD Xe](https://github.com/michaeloliverx/codxe) by Michael Oliver
([michaeloliverx](https://github.com/michaeloliverx)). CoD Xe is the plugin itself, with its support for the other
games, and it already runs Modern Warfare 3 TU24 multiplayer: the script loader, bot and file functions, client and
entity flags, rocket jumps and the first `codjumper` mod are Michael Oliver's. CodXe IW5 builds on that base (CodJumper
gets bounces, a working Old School Mode and a menu); everything it adds and changes is listed in
[What CodXe IW5 changes](docs/iw5-upstream.md).

- CoD Xe by Michael Oliver, with callofduty4x, IW4x, kej, ClementDreptin, cOz and the xkelib contributors. CoD Xe's
  own README is kept as [README.upstream.md](README.upstream.md).
- The Modern Warfare 3 additions in this fork by XeCLI.
- Maps and mods are built with [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools/tree/iw5-xenon), our fork of [OpenAssetTools](https://github.com/Laupetin/OpenAssetTools) by Laupetin and
  its contributors.
- Scripts are compiled with [gsc-tool](https://github.com/xensik/gsc-tool) by xensik.

## Related projects

- [CodXe IW5](https://github.com/xecli/codxe/tree/iw5) (this repository): the plugin. Install it first.
- [Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack): menu theme, fonts, Global Thermonuclear War, a test
  room and 28 example mods with source. Start here to make your first mod.
- [Bot Warfare SE](https://github.com/xecli/iw5-bot-warfare-xenon/tree/xenonse) (2.4.1-XenonSE): bots, with a host menu made for a TV and
  a controller.
- [IW5 Xbox Script Collection](https://github.com/xecli/IW5-Xbox-Script-Collection/tree/xbox-ports): game modes and gameplay scripts,
  ported from Resxt's Plutonium scripts.
- [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools/tree/iw5-xenon): the PC tools that build fastfiles and
  assets. Its guide is at [xecli.github.io/OpenAssetTools](https://xecli.github.io/OpenAssetTools/).

## Licence

GNU General Public License v3.0, as CoD Xe: see [LICENSE](LICENSE). Call of Duty: Modern Warfare 3 is a game
by Infinity Ward and Activision; this project is not affiliated with them.
