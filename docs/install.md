# Installing CodXe IW5

CodXe IW5 runs in Modern Warfare 3 multiplayer on **title update 24** (TU24). This page covers the Xbox 360, Xenia
Canary, upgrading, your first options, Xbox Live and removal. If something does not work, see
[Troubleshooting](troubleshooting.md).

## What is in the zip

Download `codxe-iw5-v1.0.0.zip` from the [Releases page](https://github.com/xecli/codxe/releases) and extract it on
your PC:

```text
_codxe/            goes into the game folder on the console: the plugin and its data
xenia/             the same for Xenia Canary
title-updates/     title updates, TU24 for Modern Warfare 3 among them
LICENSE, LICENSES/
```

The zip is the plugin with one mode, CodJumper (`mods\codjumper`), and no maps and no menu theme. Optional content
comes in the
[Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack).

## Xbox 360

You need a console that runs unsigned code (RGH, JTAG or a development kit) and a dashboard that loads plugins from
`launch.ini`.

1. Install TU24: the file is in `title-updates/iw5/TU24` ([Installing title updates](title-updates.md)).
2. Copy the `_codxe` folder into the game folder, for example `Hdd:\Games\Modern Warfare 3\_codxe`. The plugin is
   then `Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex`.
3. Add the plugin to the `[Plugins]` section of your dashboard's `launch.ini` and keep any plugin lines already
   there:

   ```ini
   [Plugins]
   plugin1 = Hdd:\Games\Modern Warfare 3\_codxe\codxe.xex
   ```

   The exact file name and section depend on the dashboard; see its own documentation.
4. Restart the console, then start the game and open multiplayer.

> [!NOTE]
> Starting the game from the dashboard may start its single-player part first, which shows "Unsupported game build.
> Check the codxe log." That is expected: choose Multiplayer.

## Xenia Canary

Tried on Xenia Canary 02d2cb5 (March 2026): the TU24 file installs, CodXe IW5 loads and its name shows on the
multiplayer menu. Matches were played on a console only. Steps:

1. Enable plugins in `xenia-canary.config.toml` (made on the first start, in the Xenia Canary folder or in
   `Documents\Xenia`):

   ```toml
   allow_plugins = true
   allow_game_relative_writes = true
   ```

2. Copy the contents of the zip's `xenia` folder into the Xenia Canary folder, so that
   `plugins\415608CB\plugins.toml` and `plugins\415608CB\_codxe\codxe.xex` exist.
3. Install the TU24 file with `File` > `Install Content`: pick `title-updates\iw5\TU24\tu00000002_00000000` from the
   zip ([Installing title updates](title-updates.md)).
4. Start the game with `File` > `Open` and the game's `default_mp.xex`. The window title shows `v0.0.24.2` and
   `[Plugins Loaded]`, and the menu shows `CodXe IW5 v1.0.0` at the top left.

## Your first options

CodXe IW5 runs without a configuration file. To set options, copy `_codxe\games\iw5\codxe.example.json` to
`codxe.json` in the same folder and edit it. For example, to load Bot Warfare and turn on the CodXe IW5 menu colours:

```json
{
  "base_mods": ["bot_warfare"],
  "active_mod": "",
  "menu_theme": "codxe"
}
```

The file is read when the game starts, so restart the game after a change. Every key is described in
[`codxe.json` keys](iw5.md#codxejson-keys). The Starter Pack brings a `codxe.json` of its own that turns on its theme
and fonts.

## Upgrading

From an earlier CodXe IW5 or from upstream CoD Xe:

1. Keep one `codxe.xex` line in `launch.ini`: replace upstream's line with this one, do not add a second.
2. Copy the new `_codxe` folder over the old one. Your `codxe.json` and the `mods\`, `usermaps\` and `images\`
   folders stay.
3. Restart the console. The plugin stays loaded across games, so a new `codxe.xex` is used only after a restart.

Mods made for upstream CoD Xe that add loose `.gscbin` scripts still load. The zip carries CodJumper in
`mods\codjumper`: set `"active_mod": "codjumper"` in `codxe.json` and start a Team Deathmatch Private Match. Its
[README](../resources/iw5/_codxe/mods/codjumper/README.md) lists the buttons and the menu.

> [!IMPORTANT]
> The Starter Pack replaces `codxe.json`. Back yours up before you copy the pack, and add your lines back afterwards.

## Xbox Live and recovery

CodXe IW5 is made for Private Match, System Link and Split Screen. If you sign in to Xbox Live with it:

- A modified console can be banned from Xbox Live at any time. That risk is yours; CodXe IW5 does not change it.
  Never play public matches with it. Signed in, use Private Match only.
- Weapon packs save classes with weapons the stock game does not know. Before you remove a pack or the plugin, save
  those classes with stock weapons.

These habits keep the console healthy if you also use it online:

- **Leave MW3 cleanly.** Quit to your dashboard before you turn the console off or reboot it. Turning it off while
  MW3 is running can damage the console's avatar update data, and the next Xbox Live sign-in then asks for an update
  or says that features are missing.
- **If MW3 asks for an update at sign-in,** do not accept it inside the game. Back out, quit to the dashboard and
  install the avatar update for your dashboard version from there. Let it finish and let the console restart, then
  start MW3 again.
- **If a notice says system memory is low,** and Xbox Live sign-in then fails, restart the console and start MW3
  again. Starting MW3 a second time without a reboot leaves less memory free ([Memory](iw5.md#memory)).
- **After a freeze,** reboot before you start MW3 again, and do not sign in to Xbox Live until the game has run
  normally once.

## Uninstall

1. If you used weapon packs, first save every class that has a pack weapon with stock weapons.
2. Delete the `_codxe` folder.
3. Remove the `codxe.xex` line from `launch.ini` (in Xenia Canary, delete the `plugins\415608CB` folder instead).
4. Restart the console.

TU24 and the game are not changed.
