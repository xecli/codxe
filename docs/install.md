# Installing CoD Xe for Modern Warfare 3 (IW5)

CoD Xe supports IW5 multiplayer on **TU24**. Download the latest release zip (for this release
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
Thermonuclear War, the menu fonts, the CoD Xe menu theme and background, and a test room) comes in the separate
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

CoD Xe runs without configuration. To set options, copy `_codxe\games\iw5\codxe.example.json` to
`codxe.json` in the same folder (the file is not created automatically) and edit it. A missing file
leaves the defaults. For example, `"active_mod": "cxfonts"` selects the mod folder to load (here the
Starter Pack's menu fonts), and `"menu_theme": "codxe"` turns on the CoD Xe menu colours
([Menu texts and look](iw5.md#menu-texts-and-look)). The Starter Pack ships a `codxe.json` that sets the theme and
loads the fonts as a base mod (`"base_mods": ["cxfonts"]`).

## Problems

Each launch writes `_codxe\games\iw5\codxe.log`, and keeps the launch before as `codxe.prev.log`
([Log file](iw5.md#log-file)). Send both files with a problem report; they hold no gamertag or
console ID.

## Folder layout

See [Installation / folder layout](iw5.md#installation--folder-layout). Maps go in
`_codxe\games\iw5\usermaps\` ([usermaps.md](usermaps.md)).

## Uninstall

Remove the `plugin` line from `launch.ini` (or the `plugins\415608CB` folder for Xenia) and delete
the `_codxe` folder. TU24 and the game are unaffected.
