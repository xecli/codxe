# Installing CodXe IW5 for Modern Warfare 3 (IW5)

CodXe IW5 supports Modern Warfare 3 multiplayer on **TU24**. Download the latest release zip (for this release
`codxe-iw5-v1.0.0.zip`) from the [releases page](https://github.com/xecli/codxe/releases) and extract it.
The archive contains:

```text
_codxe/                 console install (plugin and shared data)
xenia/                  Xenia Canary install (plugins, patches)
title-updates/          bundled title updates
LICENSE, LICENSES/
```

The archive holds no mods, no maps and no menu theme: `_codxe\games\iw5\mods\` and `images\` are empty apart from
a README in `images\`, `usermaps\` holds only a README, and the menus keep the stock look. Optional content (Global
Thermonuclear War, the menu fonts, the CodXe IW5 menu theme and background, two test rooms and 20 example mods with source) comes in the separate
Starter Pack zip: copy its `_codxe` folder into the game folder (for example `Hdd:\Games\Modern Warfare 3\`) and
merge it with the `_codxe` folder there. Its `codxe.json` replaces yours.

## Requirements

- Title update 24 (TU24) installed. See [Installing title updates](title-updates.md); the file is in
  `title-updates/iw5/TU24`.
- An Xbox 360 capable of running unsigned code, or Xenia Canary (not tested for this release).
- Before you sign in to Xbox Live with it, read [Xbox Live and recovery](#xbox-live-and-recovery).

## Xbox 360

1. Install TU24 as described in [Installing title updates](title-updates.md).
2. Copy the `_codxe` folder from the archive to the game folder, for example
   `Hdd:\Games\Modern Warfare 3\_codxe`. The plugin is then
   `Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex`.
3. Add the plugin to the `[Plugins]` section of your dashboard's `launch.ini` and keep any plugin
   lines already there:

   ```ini
   [Plugins]
   plugin1 = Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex
   ```

   The exact file name and section depend on the dashboard; see its own documentation.
4. Restart the console, then start the game and open multiplayer.

## Xenia Canary

Xenia Canary was not tested for this release.

1. Enable plugins in `xenia.config.toml`:

   ```toml
   allow_plugins = true
   allow_game_relative_writes = true
   ```

2. Copy the contents of the archive's `xenia` folder into the Xenia Canary folder, so that
   `plugins\415608CB\plugins.toml` and `plugins\415608CB\_codxe\codxe.xex` exist.
3. Install the TU24 file with `File` > `Install Content` (see [title-updates.md](title-updates.md)).
4. Start the game.

## Upgrading

From an earlier CodXe IW5 or from upstream CoD Xe:

1. Keep one `codxe.xex` line in `launch.ini`: replace upstream's line with this one, do not add a second.
2. Copy the new `_codxe` folder over the old one. Your `codxe.json` and the `mods\`, `usermaps\` and `images\`
   folders stay.
3. Restart the console. The plugin stays loaded across games, so a new `codxe.xex` is used only after a restart.
4. Mods made for upstream CoD Xe that add loose `.gscbin` scripts still load ([Mod folder](iw5.md#mod-folder)).
   Upstream's `codjumper` mod is not included, but it was tested on a console with this release: save, load and UFO
   mode work.
5. The Starter Pack replaces `codxe.json`. Back yours up before you copy the pack, and add your lines back afterwards.

## First run

CodXe IW5 runs without configuration. To set options, copy `_codxe\games\iw5\codxe.example.json` to
`codxe.json` in the same folder (the file is not created automatically) and edit it. A missing file
leaves the defaults. For example, `"active_mod": "cxfonts"` selects the mod folder to load (here the
Starter Pack's menu fonts), and `"menu_theme": "codxe"` turns on the CodXe IW5 menu colours
([Menu texts and look](iw5.md#menu-texts-and-look)). The Starter Pack ships a `codxe.json` that sets the theme and
loads the fonts as a base mod (`"base_mods": ["cxfonts"]`).

## Troubleshooting

Each launch writes `_codxe\games\iw5\codxe.log` and keeps the launch before as `codxe.prev.log`
([Log file](iw5.md#log-file)). Most answers are in it: search it for the map or mod name and for `refused`. Send both
files with a problem report; they hold no gamertag or console ID.

- **The plugin does not load** (no "Call of Duty: Modern Warfare 3 MP Title Update #24" notification at start and
  no `codxe.log`). Check that the `launch.ini` line points at the real path of `codxe.xex`, in the `[Plugins]`
  section, and that your dashboard loads plugins. In Xenia Canary, check `allow_plugins = true` and the
  `plugins\415608CB` files.
- **"Unsupported game build. Check the codxe log."** This is expected when MW3's single-player part starts: choose
  Multiplayer. If it comes when multiplayer starts, the game is not on title update 24
  ([Installing title updates](title-updates.md)).
- **No CUSTOM MAPS row, or a map is missing.** Each map needs its own folder, `_codxe\games\iw5\usermaps\<map>\`,
  holding `<map>.ff`; the folder name is an `mp_` name of at most 31 characters. At most 16 maps are listed.
- **Options seem to be ignored.** Near the top, `codxe.log` says whether `codxe.json` was read, where the JSON broke,
  or which key it did not know. The file must be `_codxe\games\iw5\codxe.json`, not `codxe.json.txt`.
- **A mod is not loaded.** `active_mod` and `base_mods` take folder names under `_codxe\games\iw5\mods\`, spelled
  exactly. Restart the game after a change ([Mod folder](iw5.md#mod-folder), [Base mods](iw5.md#base-mods)).
- **"<map> + mods need <n> of 4704 materials".** The map and mods together are over the game's material limit. Pick
  a smaller map or load fewer mods; the largest stock maps leave room for about 20 more materials.
- **The Starter Pack's theme or background does not show.** Your `codxe.json` needs `"menu_theme": "codxe"` and
  `"base_mods": ["cxfonts"]`; restart the game after a change.
- **"Lobby full (1/1)" when adding bots in Split Screen.** The stock Split Screen game has no free slot for bots.
  Play with bots in System Link or a Private Match; split-screen players can join those.
- **The game froze or the console turned off.** Reboot, and copy `codxe.log` and `codxe.prev.log` **before** you
  start MW3 again: after two more launches the log of the freeze is gone.

### What the notices mean

Each notice is shown at most once per launch, at the main menu; `codxe.log` says more.

- **"CoD Xe: codxe.json has an error, defaults used".** The file is not valid JSON or has an unknown key or value.
  The log names the key; fix it and restart.
- **"CoD Xe: Mod folder <name> not found".** `active_mod` or `base_mods` names a folder that is not in
  `_codxe\games\iw5\mods\`. Check the spelling.
- **"CoD Xe: Mod <name>: mod.ff damaged, not loaded".** The file is cut short, built for the PC or not a fastfile.
  Copy it again, or build it again for the Xbox 360.
- **"CoD Xe: Custom map <map>: missing <file>".** The map folder lacks `<map>.ff` or `<map>_load.ff`, or its name is
  too long or has letters other than a-z, 0-9 and `_`. Add the file or rename the folder.
- **"CoD Xe: A mod script was not loaded. See codxe.log."** A loose `.gscbin` script did not fit in script memory.
  Use fewer or smaller loose scripts, or move new scripts into `mod.ff`.
- **"CoD Xe: Mod script memory was lost. Restart the game."** The game took back the memory the loose scripts use.
  Leave the match, start the game again, and please report it with the log.

When none of this helps, open an issue on [xecli/codxe](https://github.com/xecli/codxe/issues) with both log files.

## Xbox Live and recovery

**Xbox Live.** CodXe IW5 is made for Private Match, System Link and split screen. If you sign in to Xbox Live with it:

- A modified console can be banned from Xbox Live at any time. That risk is yours; CodXe IW5 does not change it.
  Never play public matches with it.
- Signed in, use Private Match only.
- Weapon packs save classes with weapons the stock game does not know. Before you remove a pack or the plugin, save
  those classes with stock weapons.

What follows keeps the console healthy if you also use it online.

- **Leave MW3 cleanly.** Quit to your dashboard before you turn the console off or reboot it. Turning the console off,
  or rebooting it from a PC, while MW3 is running can damage the console's avatar update data. The next Xbox Live
  sign-in then asks for an update or says that features are missing or corrupt.
- **If MW3 asks for an update at sign-in,** do not accept it inside the game. Back out, quit to the dashboard, and
  install the avatar update for your dashboard version from the dashboard itself. Let it finish without turning the
  console off and let the console restart; then start MW3 again. The update needs more system memory than the
  console has free while MW3 is running, so starting it from the in-game prompt can fail half-way and leave the data
  corrupt.
- **"system memory is low (n pages free). If Xbox LIVE sign-in fails, restart the console."** CodXe IW5 shows this
  notice once when free system memory at the main menu is so low that Xbox Live sign-in may fail. If sign-in fails,
  restart the console and start MW3 again ([Memory](iw5.md#memory)).
- **Starting MW3 again without a reboot** leaves less system memory. Sign-in normally still works; if it fails,
  reboot the console.
- **After a freeze,** reboot before you start MW3 again, and do not sign in to Xbox Live until the game has run
  normally once.

## Folder layout

See [Installation / folder layout](iw5.md#installation--folder-layout). Maps go in
`_codxe\games\iw5\usermaps\` ([usermaps.md](usermaps.md)).

## Uninstall

1. If you used weapon packs, first save every class that has a pack weapon with stock weapons.
2. Delete the `_codxe` folder.
3. Remove the `codxe.xex` line from `launch.ini` (in Xenia Canary, delete the `plugins\415608CB` folder instead).
4. Restart the console.

TU24 and the game are not changed.
