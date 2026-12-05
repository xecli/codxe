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
4. Mods made for upstream CoD Xe as loose `.gscbin` scripts that add new scripts: CodXe IW5 adds a `.gscbin` whose name no zone carries when the first map of a launch loads
   ([Mod folder](iw5.md#mod-folder)). Upstream's `codjumper` mod works this way: its replaced `war.gscbin` calls the
   added `maps/mp/gametypes/cj.gscbin`. Included here with the vector flag bytes of its two scripts fixed (3 bytes in
   all), it was tested on a console with this release on 2026-12-04: save, load and UFO mode work.
5. The Starter Pack replaces `codxe.json`. Back yours up before you copy the pack, and add your lines back afterwards.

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
- **"Unsupported game build. Check the codxe log."** Shown when MW3's single-player part (`default.xex`) starts,
  for example when the game starts from the dashboard: CodXe IW5 runs only in multiplayer, so this is expected and
  no `codxe.log` is written yet. Choose Multiplayer; on title update 24 it then loads as usual. If the toast comes
  when multiplayer starts, the game is not on title update 24: install TU24
  ([Installing title updates](title-updates.md)) and make sure no other title update is active.
- **No CUSTOM MAPS row.** The row is shown only when at least one map is listed; the Private Match description then
  reads "with <n> custom maps!" instead of "You have 0 custom maps". Each map needs its own folder,
  `_codxe\games\iw5\usermaps\<map>\`, holding `<map>.ff`; the folder name is an `mp_` name of at most 31
  characters. `usermaps` must not be listed in `modules_off.txt`. The log says what the usermaps catalog loaded or refused, and why.
- **Options seem to be ignored** (stock menus, `active mod: none` in the log). Near the top, the log says what
  reading `codxe.json` found: `codxe.json: read, <n> key(s)`; `not found (or empty), defaults` (the file must be
  `_codxe\games\iw5\codxe.json`, not `codxe.example.json` or `codxe.json.txt`); `not valid JSON (...)` with where
  it stopped (usually a comma, quote or bracket missing after the key it names: the keys before it were read, the rest
  keep their defaults); or `unknown key <k> ignored` (a misspelt key).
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
- **"Lobby full (1/1)" when adding bots in Split Screen.** The Split Screen menu's own offline game sets the player
  limit to the number of controllers signed in, so a bot mod has no free slot there. This is the stock game, not
  CodXe IW5. Play with bots in System Link or a private match; split-screen players can join those.
- **The game froze or the console turned off.** Turn the console off and on, start your dashboard, and copy
  `codxe.log` and `codxe.prev.log` from `_codxe\games\iw5\` **before** starting MW3 again: every launch renames
  `codxe.log` to `codxe.prev.log`, so after two more launches the log of the freeze is gone. Start MW3 again only
  after a reboot; the first lines of the new log say whether the launch before exited cleanly.

### What the notices mean

CodXe IW5 shows a notice for a common mistake
instead of ignoring it. Each kind is shown at most once per launch,
when the main menu is up, and has a line in `codxe.log` starting `[codxe][Notice]`; the log line before it says more.

- **"CoD Xe: codxe.json has an error, defaults used".** `codxe.json` is not valid JSON, has an unknown key, or a
  value that is not valid. The lines near the top of the log name the key: `not valid JSON (after the key <k>)`,
  `unknown key <k> ignored`, `<key> value <v> not valid, stock kept`, `weapons_keep_free_mb must be a number from
  16 to 64` or `base_mods entry <name> left out`. A missing `codxe.json` gives no notice.
- **"CoD Xe: Mod folder <name> not found".** `active_mod` or `base_mods` names a folder that is not in
  `_codxe\games\iw5\mods\`. Check the spelling. The log says `active mod <name>: no folder` or
  `base mod <name>: no folder`.
- **"CoD Xe: Mod <name>: mod.ff damaged, not loaded".** The mod's `mod.ff` is shorter than a fastfile header or does
  not start like an Xbox MW3 fastfile (`IWffu100`, version 112): it is often a PC fastfile, a file cut short
  while copying, or a file that is not a fastfile at all. It is not loaded, so the game does not stop with its
  "disc unreadable" error. Copy the file again or build it again for Xbox. Damage further inside the file is not
  checked; the game's own error is then the sign.
- **"CoD Xe: Custom map <map>: missing <file>".** A folder in `usermaps\` lacks a file the map needs: `<map>.ff`
  (the folder is not listed) or `<map>_load.ff` (the map is listed, but its start is refused; starting it also
  shows `<map>: missing <map>_load.ff`). A notice also comes for a folder name over 31 characters and for folders
  over the 16-map limit or with letters other than a-z, 0-9 and `_`. Only the first map problem of a launch gets a
  notice; the log has them all.
- **"CoD Xe: A mod script was not loaded. See codxe.log."** A loose `.gscbin` file that needs script memory of its
  own (a script no zone carries, or one longer than the stock script) was refused. The log line `script <name>
  refused: ...` or `script <name> not added: ...` gives the reason: no script arena, the arena is full, or too
  little script memory would stay free. A mode that calls that script shows the game's "Unknown Function" error.
- **"CoD Xe: Mod script memory was lost. Restart the game."** The game took back the memory the mods' loose scripts
  are in (log: `scripts: ARENA LOST ...`). Leave the match and start the game again; please report it with the log.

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
  notice once when the console has so little free system memory at the main menu that an Xbox Live sign-in may fail
  (fewer than 150 pages; the log line is `[Memory] Live check FAILED`). If sign-in fails, restart the console and
  start MW3 again ([Memory](iw5.md#memory)).
- **Starting MW3 again without a reboot** leaves less system memory (the log says `Live check low`, no notice).
  Sign-in normally still works; if it fails, reboot the console.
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
