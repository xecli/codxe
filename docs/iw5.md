# CodXe IW5: Call of Duty: Modern Warfare 3

CodXe IW5 supports Modern Warfare 3 multiplayer on **TU24**. It adds:

- custom maps from `usermaps` folders, in a **CUSTOM MAPS** row of the map lists;
- mods: replaced rawfiles, string tables, images and scripts, and new assets in a `mod.ff`;
- Global Thermonuclear War as a game mode (the mode itself is in the Starter Pack);
- GSC functions for bots, files, console commands and `replacefunc`;
- smoother hosting with bots, and a frame-time overlay;
- an optional menu theme, kill feed options and CoD4-style rocket jumps.

Setup is in [install.md](install.md). Coming from Plutonium on the PC?
[Coming from Plutonium](https://xecli.github.io/OpenAssetTools/guide/from-plutonium/) lists what works differently
on the console. How this fork differs from upstream CoD Xe is in [iw5-upstream.md](iw5-upstream.md).

## Installation / folder layout

Everything CodXe IW5 reads is in `_codxe/games/iw5/`:

```text
_codxe/games/iw5/
    codxe.json          your options (start from codxe.example.json)
    codxe_ui.ff         CodXe IW5's menu zone
    mods/               one folder per mod (the Starter Pack adds gtnw/ and cxfonts/)
    usermaps/           one folder per custom map
    images/             replacement images (.dds), with or without a mod
    weapons/            weapon packs (test feature)
    camos/              camo sets (test feature)
    modules_off.txt     optional: features to leave out (see Development)
    state/              files CodXe IW5 keeps for itself; leave it alone
```

## Custom maps

Put each map in `usermaps/<map>/`. A folder named after a stock map replaces that map; any other name adds a new
map, listed in a **CUSTOM MAPS** row of the Private Match, System Link and Split Screen map lists. The package
format (`map.arena`, game modes, preview images) is in [usermaps.md](usermaps.md#iw5-multiplayer).

- At most 16 custom maps are listed. Map folder names are `mp_` names of at most 31 characters.
- Once per launch a notification shows how many maps and mod files were loaded, and the active mod.
- Common mistakes (a broken `codxe.json`, a missing mod folder, a map folder without `<map>.ff`) get a short
  on-screen notice. What each one means is in [install.md](install.md#what-the-notices-mean).

## Menu texts and look

The Xbox Live menu's side panel and footer ticker show CodXe IW5 texts: the release, the number of custom maps and
the active mod. The menu colours stay stock unless you turn on the theme in `codxe.json`:

```json
{ "menu_theme": "codxe" }
```

The theme changes colours only. A menu background is an image in the [images folder](#images-folder); the
Starter Pack turns on the theme and adds one.

## Mod folder

A mod is a folder under `mods/` with its files at their game paths. `active_mod` in `codxe.json` picks it; it is
read when the game starts.

```text
_codxe/games/iw5/mods/my_mod/
    default_systemlink.cfg      a rawfile, at its game path
    mp/gametypestable.csv       a string table
    images/preview_mp_dome.dds  a replacement image
    maps/mp/gametypes/war.gscbin  a replacement script
    mod.ff                      new or replaced assets, built with OpenAssetTools
    scriptdata/                 files the mod's scripts read and write
    README.txt                  notes for people; not read
```

- **Rawfiles and string tables.** A file replaces the asset with the same path; `.csv` files replace string tables.
- **Images.** `images/<name>.dds` replaces the pixels of the loaded image `<name>`. It must be a DDS with the same
  width, height and format (DXT1, DXT3, DXT5, ATI2 or A8R8G8B8) and a full set of mip levels. Skies work too, as cube
  DDS files. The `imagedump <name>` console command writes a loaded image as a ready-made template.
- **Scripts.** `<name>.gscbin` (compiled with gsc-tool for the Xbox 360) replaces the stock script of that name. A
  name no stock zone has is added as a new script that other scripts can call, as on Plutonium.
- **`mod.ff`.** A fastfile built with OpenAssetTools (game `IW5Xenon`), loaded at the menu. It can carry new assets
  and replace stock ones. Scripts under `scripts/` in it run at every map start (see [New scripts](#new-scripts)).
- **Notes and data.** `README*` files, `.md` files, `.txt` files at the top of the folder and everything under
  `scriptdata/` are left alone. `mod.json` is reserved for a later release.
- **File names.** The console's disk allows names of at most 42 characters. Keep to letters, digits and `_ - .`.
  An asset with a longer name can only be replaced through `mod.ff`.
- **Whole files.** A replacement replaces the whole asset. Don't replace files that differ with the DLC a player
  owns, such as `mp/basemaps.arena`: other players' DLC maps would disappear from their lists.

### New scripts

A script that adds something instead of replacing a stock script goes into `mod.ff`:

1. Compile it: `gsc-tool -m comp -g iw5 -s xb2 my_script.gsc`.
2. Put the `.gscbin` at `scripts/my_script.gscbin` and add `scriptfile,scripts/my_script` to the zone file.
3. Link the zone with OpenAssetTools (game `IW5Xenon`) and copy the `mod.ff` into the mod folder.

At every map start these scripts load in name order. Each one's `main()` runs after the game mode's `main()`, and
its `init()` after the game mode has started; both are optional. They run on the host only. All loaded mods
together can have 64 such scripts and 384 KB of script memory. A script that calls a function the game doesn't
have stops the map start with the game's error; the last `loading script` line of the log names it.

### Base mods

Base mods load under the active mod, whatever it is: for example a bot mod under a game mode.

```json
{ "base_mods": ["bot_warfare"], "active_mod": "rx_gun_game" }
```

Up to four base mods, loaded in list order, then the active mod. When two mods have the same file, the later one
wins. Everything a mod can hold works in a base mod. The script limits above count all mods together. `openfile`
looks in the active mod first, then in the base mods, so each mod keeps its own `scriptdata/`.

### What a mod can replace

Through `mod.ff`, an asset with the stock name replaces every asset type except technique sets and rawfiles without
a `/` in their name. As loose files in the mod folder, a mod replaces rawfiles (any name), string tables, image
pixels and scripts.

- Rawfiles such as `default_mp.cfg` (no `/`) go in the folder as loose files, not in `mod.ff`.
- A map's own impact effects and light defs win over a mod's during a match.
- Through `mod.ff` an image can change size and format; a loose `.dds` must match the stock image.
- Localized strings in `mod.ff` must be in `<language>/localizedstrings/mod.str`.
- Stock menus go into `mod.ff` as menu lists. Menus dumped from the game need the Linker's `--menu-permissive`.
- A replaced material or image keeps the stock copy loaded too. Where you can, replace the image and keep the
  material.
- In a replaced killstreak table, give every streak its own kill cost: two streaks with the same cost in one class
  keep only one.

### `codxe.json` keys

`codxe.json` is read when the game starts. A missing file or key keeps the default.

- `active_mod` (default `""`): the mod folder to load.
- `base_mods` (default `[]`): up to four mods loaded under the active mod ([Base mods](#base-mods)).
- `menu_theme` (default `""`): `"codxe"` turns on the menu theme.
- `weapons_on`, `weapons_off`: which weapon packs load ([Weapon packs](#weapon-packs-test-feature)).
- `weapons_keep_free_mb` (default 48): zone memory kept free after a weapon pack (16 to 64).
- `camo_set`, `camos`: camo sets ([Camos](#camos)).
- `offline_unlock` (default `false`): opens Create-a-Class in split screen and System Link ([Offline unlock](#offline-unlock)).
- `killfeed_*`, `team_color_*` (default stock): kill feed look ([Kill feed](#kill-feed)).

If your options seem to be ignored, look near the top of `codxe.log`: it says whether the file was read, where it
stopped if the JSON is broken, and which keys it didn't know.

## Images folder

`images/<name>.dds` replaces a loaded image with or without a mod, under the same rules as a mod's images. The menu
background is `background_image` and `background_image_blur_less` (from `ui_mp`). An image a mod also carries is
taken from the mod.

At most 256 loose images load per launch, counted across the active mod, the base mods, this folder and the map
folders, in that order. The log names any file over the limit. Images inside a `mod.ff` don't count toward it, so put
large sets there.

## Weapon packs (test feature)

A weapon pack adds weapons to the game's own Create-a-Class lists. Each pack is a folder under `weapons/` holding a
`mod.ff` (built with OpenAssetTools) and a `weapons.json`:

```json
{ "weapons": [ { "name": "iw5_t6chicom_mp", "category": "weapon_smg", "display": "WEAPON_T6CHICOM",
                 "image": "weapon_type95", "attachments": ["reflex", "silencer"] } ] }
```

- `name`: the weapon in `mod.ff`, `iw5_<name>_mp`, with no other `_`.
- `category`: the class list it joins: `weapon_assault`, `weapon_smg`, `weapon_lmg`, `weapon_sniper`,
  `weapon_shotgun`, `weapon_pistol`, `weapon_machine_pistol` or `weapon_projectile`.
- `display`, `image`: its localized name and its Create-a-Class picture.
- `description`, `stats` (optional): description string and the five stat bars (0 to 100).
- `attachments` (optional): up to 11 names from `mp/attachmentTable.csv`.

Packs load only when `codxe.json` names them:

```json
{ "weapons_on": ["t6_smg", "t6_ar/iw5_t6m8a1_mp"], "weapons_off": ["t6_smg/iw5_t6pdw57_mp"] }
```

`"<pack>"` turns on a whole pack and `"<pack>/<weapon>"` one weapon; `weapons_off` wins. Without `weapons_on`
nothing is loaded and the game is unchanged.

- Up to 12 pack weapons can be active at once. A saved class keeps its pack weapon while the pack stays installed.
  If you remove a pack, the class shows the category's default weapon. Save such classes with stock weapons
  before you remove a pack.
- Each pack zone must leave 48 MB of zone memory free for the maps, so two large packs may not both load. The log
  says when a pack was left out.
- Weapon XP and weapon level work; per-weapon stats are not saved.
- The class check works with the stock class script only. A mod that replaces `maps/mp/gametypes/_class` makes
  classes with pack weapons spawn with the M4A1 and USP .45.

### Camos

Pack weapons use the camo menu like stock weapons and must carry their own camo variants (`<weapon>_camo01` to
`_camo13`). A camo set changes the camo pictures for every weapon at once. It is a folder under `camos/` with a
`camos.json` and, per camo, the pattern (`weapon_camo_<camo>.dds`, 128x128 DXT1), the menu swatch and the
Create-a-Class band. `"camo_set": "<set>"` uses it for every camo; `"camos": [...]` picks a set per camo row, with
`"mw3"` keeping the stock one. Gold always stays stock. Camo sets are not fully tested on a console.

Stock pattern names and sizes: [Camo patterns on stock guns](https://xecli.github.io/OpenAssetTools/guide/camo-patterns/).

## Offline unlock

Without Xbox Live, Modern Warfare 3 is played in split screen and System Link on a level 1 profile, where
Create-a-Class is locked. `"offline_unlock": true` opens Create-a-Class there. Nothing is written to your profile,
and Xbox Live play is not changed. Known limit: camos and attachments stay locked.

## Kill feed

- `killfeed_opacity` (default `1.0`): how solid the kill feed lines are, `0.0` to `1.0`, or `"stock"` for the game's
  see-through look. `iPrintLn` messages share it.
- `killfeed_friendly_color`, `killfeed_enemy_color`, `killfeed_neutral_color`: name colours in the kill feed only:
  `"stock"`, `black`, `red`, `green`, `yellow`, `blue`, `cyan`, `magenta`, `white`, or `"^0"` to `"^7"`.
- `team_color_friendly`, `team_color_enemy` (`"#RRGGBB"`): the team colours everywhere they are used, overhead
  names too.

```json
{ "killfeed_opacity": 1.0, "killfeed_enemy_color": "red", "team_color_friendly": "#00C0FF" }
```

Everything here is drawn on your own screen only. A value that isn't valid keeps the stock look, and the log says so.

## Global Thermonuclear War

`gtnw` is listed in **Alternate game modes**. The mode's script comes in the Starter Pack, in `mods/gtnw/`; it
loads whether or not that mod is active. Without it the mode's description in the menu says "Not available", and a
start is refused in the lobby with the notice "Global Thermonuclear War: not available".

The mode needs a map with a nuke site. Of the stock maps only Terminal has a playable one, so starting it on another
map is refused in the lobby. `mods/gtnw/mapsites.txt` lists each map with `1` (starts) or `0` (refused), and you can
edit it. A new map is checked the first time it loads and added to the file. Custom maps start in `gtnw` only when
their `map.arena` lists it.

## Dvars

- `cx_drawfps` (default 0): frame-time overlay: frame rate, slow frames, and on the host the server and script times.
- `cx_drawfps_scripts` (default 0): with `cx_drawfps`, names the script functions that take the most time (in
  `codxe.log`).
- `cx_bot_nosnap` (default 1): the host builds no network snapshots for bots, which never read them.
- `cx_bot_free_slots` (default 1): a kicked bot's slot is freed, as for a player who leaves.
- `cx_host_smooth` (default 1): smoother snapshot and clock settings on the console that hosts.
- `cx_server_core` (default 1): gives the host's server thread a CPU core of its own.
- `cx_frame_nodelay` (default 1): removes a small delay before each frame (up to 12 ms).
- `cx_asset_pools`, `cx_asset_pools_scale` (default 1, 1.5): larger script, rawfile, string table, localize, effect
  and technique set pools for mods.
- `cx_preview_unload` (default 1): custom map previews are unloaded during a match, freeing their memory.
- `cx_material_planner` (default 1): refuses a map and mod combination in the lobby when it would pass the 4704
  material limit.
- `bg_rocketJump`, `bg_rocketJumpScale` (default 0, 64): CoD4-style rocket jumps and their push.

The settings changed by `cx_host_smooth` and `cx_server_core` are only changed while they still have their
defaults, so a value you set yourself is kept. With 17 bots, a host runs at 60 fps on average.

## Console commands

`imagedump <name> [name...]` writes loaded images to `_codxe/games/iw5/dump/images/` as DDS files, the template for a
replacement. Without names it dumps the images listed in the active mod's `imagedump.txt`.

## GSC functions

- `addtestclient([name])`: adds a bot and returns its entity (empty in the retail game).
- `openfile(path, mode)`: opens a file in the mod folder; mode `"read"`, `"write"` or `"append"`; returns a handle
  or 0. Keep files under `scriptdata/`. Up to 8 files can be open at once.
- `closefile(handle)` closes it, `fprintln(handle, text)` writes a line, and `freadln(handle)` reads the next line,
  or `undefined` at the end.
- `cmdexec(command)`: runs a console command (on the same or the next frame).
- `replacefunc(old, new)`: every call of `old` runs `new` instead, for the rest of the map.

`replacefunc` notes: call it from `main()` or `init()`, which run again each map. `new` gets the same `self`,
arguments and return value. `new` can't call `old` (that call would be redirected too). At most 64 functions can be
replaced at a time.

### Compiling `cmdexec` and `replacefunc`

gsc-tool has no names for these two yet. Write them by number, or add these two wrappers to your script:

```gsc
cmdexec( command )
{
    return _func_09C( command );
}

replacefunc( old, new )
{
    return _func_09E( old, new );
}
```

## GSC player methods

Player methods are called through `getviewmodel`: the first argument names the method, for example
`self getviewmodel("botaction", "+fire")`.

- `setclientflags(flags)`, `getclientflags()`: client flags.
- `setentityflags(flags)`, `getentityflags()`: entity flags (for example god mode).
- `disablebrushcollisionatorigin()`: removes player clip from the brush just below the player.

### Bot control

For bots added with `addtestclient`:

- `botaction("+fire")` / `botaction("-fire")`: presses or releases a button: `fire`, `ads`, `melee`, `reload`,
  `sprint`, `frag`, `smoke`, `gostand`, `gocrouch`, `goprone`, `use`, and more.
- `botmovement(forward, right)`: movement. `botangles(pitch, yaw, roll)`: view angles. `botstop()`: ends scripted
  control.
- `botnative()`: version of the fast bot methods below (`2` in this release).
- `botcandidates(fov)`: the living players inside the bot's view cone.
- `botcansee(eye, entnum, tag, ...)`: whether any of the tags of a player can be seen from `eye`.
- `botlookat(target, time, eye [, velocity])`: turns the bot's view toward a point over `time` seconds.

The fast methods do in native code what Bot Warfare's scripts did with many calls per bot each frame. Scripts
should check that `botnative()` returns a number before using them.

## Log file

Each launch writes `_codxe/games/iw5/codxe.log` and keeps the launch before as `codxe.prev.log`. They say what was
loaded or refused and why. When the previous launch froze or crashed, the new log says so. Send both files with a
problem report. The logs hold no gamertag, XUID, console ID or network address.

## Memory

Xbox Live sign-in needs free system memory. CodXe IW5 takes none of it, and the log checks it at the main menu. If
memory is low, a notice asks you to restart the console when sign-in fails. Starting MW3 a second time without a
reboot leaves less memory free. Sign-in normally still works; if it doesn't, reboot.

## Known limits

- At most 16 custom maps are listed: each listed map keeps its preview zone loaded, and the game holds only about
  32 zones. Custom maps cannot be used in a map rotation yet.
- A match holds at most 4704 materials; the largest stock maps leave room for about 20 more. The material planner
  refuses a lobby start that would go over. A start that skips the lobby (a map rotation or a map vote) can still
  hit the game's error.
- New scripts in `mod.ff`: 64 scripts and 384 KB across all mods. Loose `.gscbin` files: at most 64 per launch.
  Loose scripts longer than the stock script were not tested on a console.
- At most 256 loose images per launch.
- Technique sets cannot be replaced. Not supported yet: `autoexec.cfg` or `mod.cfg`, loose translation files, and
  per-map config files and scripts.
- Weapon packs and camo sets are test features (see above). With a pack weapon, the kill feed shows the picture the
  pack gives it, often the stock weapon it was made from. Not every attachment of every pack weapon was tried; each
  pack's README lists them.
- If system memory is low at the main menu, CodXe IW5 says so once: restart the console if Xbox Live sign-in fails
  ([Memory](#memory)).
- After you install a new `codxe.xex`, reboot. CodXe IW5 stays loaded when MW3 exits to the dashboard.
- After a freeze or a crash, reboot before you start MW3 again.
- Custom maps and mods were tested on one console. For System Link or a match with other consoles, every console
  needs the same plugin, maps and mods. Nothing is downloaded from the host.
- Gold and other shiny camos look flat in the two Starter Pack test rooms.
- A mod with new sounds needs `xma2encode` from the Xbox 360 SDK to encode them; it is not included.
- Asset types with no console test yet are listed on the [Status](https://xecli.github.io/OpenAssetTools/status/)
  page.
- Single player and Spec Ops are not supported. Xenia Canary was not tested for this release. The other games CoD Xe
  supports were not tested on a console for this release; please report problems in them here, not upstream.

## Development

- **`modules_off.txt`** leaves features out of the next launch, to narrow down a problem: `events`, `branding`,
  `patches`, `pm`, `killfeed`, `gsc`, `bots`, `usermaps`, `overrides`, `newscripts`, `offlineunlock`,
  `custommaps`.
- **`diagnostics.txt`** (any content) adds detailed menu traces to the debug output.
- **Dvars for narrowing down a problem.** `cx_quiet_debuglink` (default 1) keeps the overlay's periodic numbers in
  `codxe.log` only. `cx_hook_clientframe`, `cx_hook_waitserver`, `cx_hook_botthinks` and `cx_hook_send` (default 1)
  turn individual measuring hooks off.
- **Command mailbox.** A PC can run console commands over the debug link without a controller: in the plugin's
  memory, find the 1024-byte block that starts with `CXMB`, write the command at offset 12 and set the word at
  offset 8 to 1. The plugin runs it on the next frame and adds 1 to the word at offset 4.
