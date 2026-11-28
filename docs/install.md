# Installing CodXe IW5 for Modern Warfare 3 (IW5)

CodXe IW5 supports Modern Warfare 3 multiplayer on **TU24**. Download the latest release zip (for this release
`codxe-iw5-v0.1.0-beta.1.zip`) from the [releases page](https://github.com/xecli/codxe/releases) and extract it.
The archive contains:

```text
_codxe/                 console install (plugin and shared data)
xenia/                  Xenia Canary install (plugins, patches)
title-updates/          bundled title updates
LICENSE, LICENSES/
```

The archive holds no mods, no maps and no menu theme: `_codxe\games\iw5\mods\` and `images\` are empty apart from
a README in `images\`, `usermaps\` holds only a README, and the menus keep the stock look. Optional content (Global
Thermonuclear War, the menu fonts, the CodXe IW5 menu theme and background, and a test room) comes in the separate
Starter Pack zip: copy its `_codxe` folder into the game folder (for example `Hdd:\Games\Modern Warfare 3\`) and
merge it with the `_codxe` folder there. Its `codxe.json` replaces yours.

## Requirements

- Title update 24 (TU24) installed. See [Installing title updates](title-updates.md); the file is in
  `title-updates/iw5/TU24`.
- An Xbox 360 capable of running unsigned code, or Xenia Canary.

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
4. Launch the game and start multiplayer.

## Xenia Canary

1. Enable plugins in `xenia.config.toml`:

   ```toml
   allow_plugins = true
   allow_game_relative_writes = true
   ```

2. Copy the contents of the archive's `xenia` folder into the Xenia Canary folder, so that
   `plugins\415608CB\plugins.toml` and `plugins\415608CB\_codxe\codxe.xex` exist.
3. Install the TU24 file with `File` > `Install Content` (see [title-updates.md](title-updates.md)).
4. Start the game.

## First run

CodXe IW5 runs without configuration. To set options, copy `_codxe\games\iw5\codxe.example.json` to
`codxe.json` in the same folder (the file is not created automatically) and edit it. A missing file
leaves the defaults. For example, `"active_mod": "cxfonts"` selects the mod folder to load (here the
Starter Pack's menu fonts), and `"menu_theme": "codxe"` turns on the CodXe IW5 menu colours
([Menu texts and look](iw5.md#menu-texts-and-look)). The Starter Pack ships a `codxe.json` that sets the theme and
loads the fonts as a base mod (`"base_mods": ["cxfonts"]`).

## Problems

Each launch writes `_codxe\games\iw5\codxe.log`, and keeps the launch before as `codxe.prev.log`
([Log file](iw5.md#log-file)). Send both files with a problem report; they hold no gamertag or
console ID.

## Troubleshooting

Most answers are in `_codxe\games\iw5\codxe.log`: search it for the map or mod name and for `refused`.

- **The plugin does not load** (no "Call of Duty: Modern Warfare 3 MP Title Update #24" notification at start and
  no `codxe.log`). Check that the `launch.ini` line points at the real path of `codxe.xex`, that the line is in the
  `[Plugins]` section and that your dashboard loads plugins. In Xenia Canary, check `allow_plugins = true` and that
  `plugins\415608CB\_codxe\codxe.xex` and `plugins\415608CB\plugins.toml` exist.
- **"Unsupported game build. Check the codxe log."** The game is not on title update 24. Install TU24
  ([Installing title updates](title-updates.md)) and make sure no other title update is active.
- **No CUSTOM MAPS row.** The row is shown only when at least one map is listed; the Private Match description then
  reads "with <n> custom maps!" instead of "You have 0 custom maps". Each map needs its own folder,
  `_codxe\games\iw5\usermaps\<map>\`, holding `<map>.ff`; the folder name is an `mp_` name of at most 31
  characters. `usermaps` must not be listed in `modules_off.txt`. The log says what the usermaps catalog loaded or refused, and why.
- **A mod is refused or not loaded.** `active_mod` and `base_mods` take folder names under `_codxe\games\iw5\mods\`,
  spelled exactly, and `codxe.json` must be valid JSON. The mod folder is read once per launch, so restart the game
  after a change. In the log, `mod folder <path>: files=...` shows what was read, `base mod <name>: no folder` a
  wrong name, and `script <name> refused: ...` or `base mod <name>: ... refused, none of this mod's is run` a script
  that does not fit ([Mod folder](iw5.md#mod-folder), [Base mods](iw5.md#base-mods)).
- **"<map> + mods need <n> of 4704 materials".** The map and the loaded mods together are over the game's material
  limit. Pick a smaller map or load fewer mods; the largest stock maps leave room for only about 20 materials from
  mods ([`cx_material_planner`](iw5.md#cx_material_planner-bool)).
- **A custom map is missing from the list.** At most 16 custom maps are listed; further map folders are not. Keep at
  most 16 folders in `usermaps\` and move the others out.
- **The Starter Pack's theme or background does not show.** The pack's `codxe.json` must be in
  `_codxe\games\iw5\` and contain `"menu_theme": "codxe"`; if you put back your own `codxe.json`, add that line
  and `"base_mods": ["cxfonts"]` to it. The log says `menu theme: codxe`, `stock` or `unknown, stock kept`. The
  background is `_codxe\games\iw5\images\background_image.dds`. Both are read when the game starts, so restart it.

When none of this helps, open an issue on [xecli/codxe](https://github.com/xecli/codxe/issues) with both log files.

## Folder layout

See [Installation / folder layout](iw5.md#installation--folder-layout). Maps go in
`_codxe\games\iw5\usermaps\` ([usermaps.md](usermaps.md)).

## Uninstall

Remove the `plugin` line from `launch.ini` (or the `plugins\415608CB` folder for Xenia) and delete
the `_codxe` folder. TU24 and the game are unaffected.
