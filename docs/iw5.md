# CodXe IW5 reference: Modern Warfare 3

Everything CodXe IW5 does in Modern Warfare 3 multiplayer (title update 24), for people who make mods and maps or want
every option. To install it, see [install.md](install.md); for problems, [troubleshooting.md](troubleshooting.md).
Coming from Plutonium on the PC? [Coming from Plutonium](from-plutonium.md) lists what works differently. To build
your first mod, start with the [Starter Pack](https://github.com/xecli/iw5-xbox-starter-pack).

On this page:

- Files: [Folder layout](#folder-layout), [Custom maps](#custom-maps), [Mod folder](#mod-folder),
  [New scripts](#new-scripts), [Base mods](#base-mods), [What a mod can replace](#what-a-mod-can-replace),
  [Images folder](#images-folder), [Material limit](#material-limit)
- Options: [`codxe.json` keys](#codxejson-keys), [Menu texts and look](#menu-texts-and-look), [Kill feed](#kill-feed),
  [Offline unlock](#offline-unlock), [Global Thermonuclear War](#global-thermonuclear-war)
- Test features: [Weapon packs](#weapon-packs-test-feature), [Camo sets](#camo-sets-test-feature)
- Scripting: [GSC functions](#gsc-functions), [GSC player methods](#gsc-player-methods), [Bot control](#bot-control)
- Console: [Dvars](#dvars), [Console commands](#console-commands), [Log file](#log-file), [Memory](#memory)
- [Known limits](#known-limits) and [Narrowing down a problem](#narrowing-down-a-problem)

## Folder layout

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
    codxe.log           what the last launch loaded or refused
    modules_off.txt     optional: features to leave out (see Narrowing down a problem)
    state/              what CodXe IW5 remembers between launches (see Material limit)
```

## Custom maps

Put each map in `usermaps/<map>/`. A folder named after a stock map replaces that map; any other name adds a new
map, listed in a **CUSTOM MAPS** row of the Private Match, System Link and Split Screen map lists. The package
format (`map.arena`, game modes, preview images) is in [usermaps.md](usermaps.md#iw5-multiplayer).

- At most 16 custom maps are listed. Map folder names are `mp_` names of at most 31 characters.
- Once per launch a notification shows how many maps and mod files were loaded, and the active mod.
- Common mistakes (a broken `codxe.json`, a missing mod folder, a map folder without `<map>.ff`) get a short
  on-screen notice. What each one means is in [troubleshooting.md](troubleshooting.md#what-the-notices-mean).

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
  A loose file can be up to 4 MB, and a string table up to 256 columns and 16384 cells.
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
- A mod's impact effects table and light defs stay in use during a match: the game would let the map's own copy
  replace them, and CodXe keeps the mod's.
- Through `mod.ff` an image can change size and format; a loose `.dds` must match the stock image.
- Localized strings in `mod.ff` must be in `<language>/localizedstrings/mod.str`.
- Stock menus go into `mod.ff` as menu lists. Menus dumped from the game need the Linker's `--menu-permissive`.
- A replaced material or image keeps the stock copy loaded too. Where you can, replace the image and keep the
  material.
- In a replaced killstreak table, give every streak its own kill cost: two streaks with the same cost in one class
  keep only one.

## Images folder

`images/<name>.dds` replaces a loaded image with or without a mod, under the same rules as a mod's images. An image
a mod also carries is taken from the mod.

At most 256 loose images load per launch, counted across the active mod, the base mods, this folder and the map
folders, in that order. The log names any file over the limit. Images inside a `mod.ff` don't count toward it, so put
large sets there.

### Making a replacement image

1. Get a template. On the console, `imagedump background_image` writes the loaded image to
   `_codxe/games/iw5/dump/images/background_image.dds`, in exactly the layout a replacement needs.
2. Make your picture in that layout: the same width, height and format, with every mip level. The Starter Pack's
   `make_dds.py` takes all of that from the template:

   ```bat
   python tools\images\make_dds.py convert my_background.png background_image.dds --match dump\images\background_image.dds
   ```

3. Copy the `.dds` into an `images` folder under the image's name and restart the game.

A file that does not match is refused, and the log says why (`image <name> refused: ...`). Weapon textures are
streamed in several sizes, so a replacement with only the top level shows only while the full size is loaded: always
save every level. Loose images change the pixels of images that are already loaded, so they add no materials and use
no extra memory.

### Stock image names

A replacement is named after the stock image. Some that mods often change:

- Menu background: `background_image` and `background_image_blur_less`.
- Default emblem and title: `cardicon_dogtags_1` and `iw5_cardtitle_camo_classic`.
- Rank icons: named in `mp/rankicontable.csv`, from `rank_pvt1` to `rank_comm1`.
- Prestige icons: `iw5_prestige_1` to `iw5_prestige_10`, then `master_prestige_01` to `master_prestige_10`.
- Sniper scope overlays: `scope_overlay_iw5_720`, `scope_overlay_iw5_svd_720` and `scope_overlay_m40a3_720`.
- Hit marker: `damage_feedback`.
- A map's minimap: `compass_map_<map>`, for example `compass_map_mp_dome`.
- A map's loading screen: `loadscreen_<map>`. For a stock map this works only as a loose file: the game draws the
  loading screen before it reaches a picture of that name in a `mod.ff`.

For any other picture, find the image name in the material that draws it (unpack the zone with the OpenAssetTools
Unlinker). The Starter Pack's `cx_icons` and `cx_loadscreen` examples replace most of the pictures above.

## `codxe.json` keys

`codxe.json` is in `_codxe/games/iw5/` and is read when the game starts. A missing file or key keeps the default.

```json
{
  "base_mods": ["cxfonts", "bot_warfare"],
  "active_mod": "rx_gun_game",
  "menu_theme": "codxe",
  "offline_unlock": true,
  "killfeed_enemy_color": "red"
}
```

- `active_mod` (default `""`): the mod folder to load.
- `base_mods` (default `[]`): up to four mods loaded under the active mod ([Base mods](#base-mods)).
- `menu_theme` (default `""`): `"codxe"` turns on the menu theme.
- `weapons_on`, `weapons_off`: which weapon packs load ([Weapon packs](#weapon-packs-test-feature)).
- `weapons_keep_free_mb` (default 48): zone memory kept free after a weapon pack (16 to 64).
- `camo_set`, `camos`: camo sets ([Camo sets](#camo-sets-test-feature)).
- `offline_unlock` (default `false`): opens Create-a-Class in split screen and System Link ([Offline unlock](#offline-unlock)).
- `killfeed_*`, `team_color_*` (default stock): kill feed look ([Kill feed](#kill-feed)).

If your options seem to be ignored, look near the top of `codxe.log`: it says whether the file was read, where it
stopped if the JSON is broken, and which keys it didn't know.

## Material limit

A match holds at most 4704 materials, and the largest stock maps use almost all of them: Resistance leaves room for
about 20 more, a smaller map such as Seatown about 330. This is the limit a mod is most likely to hit.

What counts: every material a `mod.ff` carries, in every match, including a copy of a stock material (the stock one
and the copy both stay loaded). Each replaced font adds two. Loose images add none.

What helps:

- In the zone file, name a material the game already loads as a reference, with a comma before the name
  (`material,,white`). The zone then points at the loaded material and carries no copy.
- Replace a stock image with a loose `.dds` instead of shipping a new material.
- Load fonts and other large mods only when you want them.

CodXe IW5 keeps count for you (`cx_material_planner`). A map and mod combination that does not fit is refused in the
lobby with a message such as `Resistance + mods need 4731 of 4704 materials`, instead of failing during the load. It
learns what a map uses the first time the map loads, so a map it has not seen yet is not refused, and neither is a
map that starts without the lobby, from a rotation or a map vote. The `[MaterialPlanner]` lines of `codxe.log` show
what each `mod.ff` adds and how much room each map had left.

What it has learned is kept in `_codxe/games/iw5/state/materials.txt`. If it refuses a map that should fit, for
example after you rebuilt a mod with fewer materials, delete that file: CodXe IW5 starts counting again.

## Menu texts and look

The Xbox Live menu's side panel and footer ticker show CodXe IW5 texts: the release, the number of custom maps and
the active mod. The menu colours stay stock unless you turn on the theme in `codxe.json`:

```json
{ "menu_theme": "codxe" }
```

The theme changes colours only. A menu background is an image in the [images folder](#images-folder); the
Starter Pack turns on the theme and adds one.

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

## Offline unlock

Without Xbox Live, Modern Warfare 3 is played in split screen and System Link on a level 1 profile, where
Create-a-Class is locked. `"offline_unlock": true` opens Create-a-Class there. Nothing is written to your profile,
and Xbox Live play is not changed. Known limit: camos and attachments stay locked.

## Global Thermonuclear War

`gtnw` is listed in **Alternate game modes**. The mode's script comes in the Starter Pack, in `mods/gtnw/`; it
loads whether or not that mod is active. Without it the mode's description in the menu says "Not available", and a
start is refused in the lobby with the notice "Global Thermonuclear War: not available".

The mode needs a map with a nuke site. Of the stock maps only Terminal has a playable one, so starting it on another
map is refused in the lobby. `mods/gtnw/mapsites.txt` lists each map with `1` (starts) or `0` (refused), and you can
edit it. A new map is checked the first time it loads and added to the file. Custom maps start in `gtnw` only when
their `map.arena` lists it.

## Weapon packs (test feature)

A weapon pack adds weapons to the game's own Create-a-Class lists. Each pack is a folder under `weapons/` holding a
`mod.ff` (built with OpenAssetTools) and a `weapons.json`:

```json
{ "weapons": [ { "name": "iw5_t6chicom_mp", "category": "weapon_smg", "display": "WEAPON_T6CHICOM",
                 "image": "weapon_type95", "attachments": ["reflex", "silencer"] } ] }
```

- `name`: the weapon in `mod.ff`, `iw5_<name>_mp`, with no other `_`. A name the game already has is refused.
- `category`: the class list it joins: `weapon_assault`, `weapon_smg`, `weapon_lmg`, `weapon_sniper`,
  `weapon_shotgun`, `weapon_pistol`, `weapon_machine_pistol` or `weapon_projectile`.
- `display`, `image`: its localized name and its Create-a-Class picture.
- `description`, `stats` (optional): description string and the five stat bars (accuracy, damage, range, fire rate,
  mobility, 0 to 100). Without them the weapon shows those of the first weapon in its list.
- `attachments` (optional): up to 11 names from `mp/attachmentTable.csv`.

Packs load only when `codxe.json` names them:

```json
{ "weapons_on": ["t6_smg", "t6_ar/iw5_t6m8a1_mp"], "weapons_off": ["t6_smg/iw5_t6pdw57_mp"] }
```

`"<pack>"` turns on a whole pack and `"<pack>/<weapon>"` one weapon; `weapons_off` wins. Without `weapons_on`
nothing is loaded and the game is unchanged.

- Up to 12 pack weapons can be active at once, and each class list has only a few free places: 1 for assault rifles,
  5 to 7 for the others. The log lists the active weapons and says why any other was left out.
- A saved class keeps its pack weapon while the pack stays installed. If you remove a pack, the class shows the
  category's default weapon. Save such classes with stock weapons before you remove a pack.
- Each pack zone must leave 48 MB of zone memory free for the maps, so two large packs may not both load. The log
  says when a pack was left out.
- Weapon XP and weapon level work; per-weapon stats are not saved.
- The class check works with the stock class script only. A mod that replaces `maps/mp/gametypes/_class` makes
  classes with pack weapons spawn with the M4A1 and USP .45.

## Camo sets (test feature)

A camo set gives the stock guns new camo patterns: your pictures in place of Classic, Snow, Multi and the others, with
their names and descriptions, for every weapon at once. It is a folder under `camos/`:

```text
_codxe/games/iw5/camos/my_set/
    camos.json
    weapon_camo_classic.dds            the pattern on the gun: 128 x 128, DXT1, all mip levels
    weapon_camo_menu_classic_sm.dds    the square swatch in the camo menu: 128 x 128, DXT5
    weapon_camo_menu_classic.dds       the band behind the weapon in Create-a-Class: 408 x 152, DXT5
```

`camos.json` has one entry per camo the set replaces: the row of the camo menu, the stock name of that row, and the
new name and description.

```json
{ "camos": [ { "row": 1, "camo": "classic", "name": "BASALT", "description": "A grey and charcoal digital pattern." } ] }
```

The rows and their stock names, in order: 1 `classic`, 2 `snow`, 3 `multi`, 4 `d_urban`, 5 `hex`, 6 `choco`,
7 `snake`, 8 `blue`, 9 `red`, 10 `autumn`, 11 `gold`, 12 `marine`, 13 `winter`.

Turn a set on in `codxe.json`. `"camo_set"` uses one set for every row it has; `"camos": [...]` picks a set per row,
in row order, with `"mw3"` keeping the stock camo:

```json
{ "camo_set": "cx_camos" }
```

- Rows the set does not have keep the game's camos, and gold always stays stock: it has no pattern picture.
- One pattern picture serves every gun, and the game scales it per gun.
- Classes keep saving the same 13 camos, so nothing in your saved data changes.
- Offline, camos stay locked, also with `offline_unlock`. A Private Match opens every camo.
- A weapon pack's weapons use the camo menu like stock weapons, but must carry their own camo variants
  (`<weapon>_camo01` to `_camo13`).

The Starter Pack's `cx_camos` is a working set of three camos, with the script that draws them.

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

### Giving a new weapon

When a script gives a player a weapon right after the spawn, make it the spawn weapon and switch to it at once:

```gsc
self giveweapon( "iw5_myweapon_mp" );
self givemaxammo( "iw5_myweapon_mp" );
self setspawnweapon( "iw5_myweapon_mp" );
self switchtoweaponimmediate( "iw5_myweapon_mp" );
```

With `switchtoweapon` alone the gun can stay invisible until the first weapon change.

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
- `botmeleeparams(entnum, distance)`: the player a melee lunge goes for and its reach. `botremoteangles(pitch, yaw)`:
  the stick input while the bot steers a remote killstreak.
- `botnative()`: version of the fast bot methods below (`2` in this release).
- `botcandidates(fov)`: the living players inside the bot's view cone.
- `botcansee(eye, entnum, tag, ...)`: whether any of the tags of a player can be seen from `eye`.
- `botlookat(target, time, eye [, velocity])`: turns the bot's view toward a point over `time` seconds.

The fast methods do in native code what Bot Warfare's scripts did with many calls per bot each frame. Scripts
should check that `botnative()` returns a number before using them.

## Dvars

- `cx_drawfps` (default 0): frame-time overlay: frame rate, slow frames, and on the host the server and script times.
- `cx_drawfps_scripts` (default 0): with `cx_drawfps`, names the script functions that take the most time (in
  `codxe.log`).
- `cx_bot_nosnap` (default 1): the host builds no network snapshots for bots, which never read them.
- `cx_bot_free_slots` (default 1): a kicked bot's slot is freed, as for a player who leaves.
- `cx_host_smooth` (default 1): smoother snapshot and clock settings on the console that hosts.
- `cx_server_core` (default 1): gives the host's server thread a CPU core of its own.
- `cx_frame_nodelay` (default 1): removes a small delay before each frame.
- `cx_asset_pools`, `cx_asset_pools_scale` (default 1, 1.5): larger script, rawfile, string table, localize, effect
  and technique set pools for mods.
- `cx_preview_unload` (default 1): custom map previews are unloaded during a match, freeing their memory.
- `cx_material_planner` (default 1): refuses a map and mod combination in the lobby when it would go over the 4704
  material limit.
- `bg_rocketJump`, `bg_rocketJumpScale` (default 0, 64): CoD4-style rocket jumps and their push.
- `sv_enableBounces`, `sv_allAnglesBounces` (default 0, 0): bounces off slopes, and bounces at every angle while
  bounces are on. The host's values reach every player in the game. They work in Private Match, System Link and
  split screen, and do nothing in public Xbox Live matches. A value of 2 for `sv_enableBounces` (double bounces on
  some PC servers) works like 1. The `codjumper` mod turns both on.

The settings changed by `cx_host_smooth` and `cx_server_core` are only changed while they still have their
defaults, so a value you set yourself is kept. With 17 bots, a host runs at 60 fps on average.

## Console commands

`imagedump <name> [name...]` writes loaded images to `_codxe/games/iw5/dump/images/` as DDS files, the template for a
replacement. Without names it dumps the images listed in the active mod's `imagedump.txt`.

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
- A match holds at most 4704 materials; the largest stock maps leave room for about 20 more, a smaller map such as
  Seatown about 330. The material planner refuses a lobby start that would go over. A start that skips the lobby (a
  map rotation or a map vote) can still hit the game's error.
- New scripts in `mod.ff`: 64 scripts and 384 KB across all mods. Loose `.gscbin` files: at most 64 per launch.
  Not tried on a console yet: a loose script longer than the stock script it replaces.
- At most 256 loose images per launch.
- A loose file can be up to 4 MB (a cube sky up to 8 MB), and all loose rawfiles and string tables together up to
  8 MB. A string table has at most 256 columns and 16384 cells. Larger assets go into `mod.ff`.
- At most four base mods, plus the active mod.
- Technique sets cannot be replaced. Not supported yet: `autoexec.cfg` or `mod.cfg`, loose translation files, and
  per-map config files and scripts.
- Weapon packs and camo sets are test features (see above). With a pack weapon, the kill feed shows the picture the
  pack gives it, often the stock weapon it was made from. Not every attachment of every pack weapon was tried; each
  pack's README lists them.
- If system memory is low at the main menu, CodXe IW5 says so once: restart the console if Xbox Live sign-in fails
  ([Memory](#memory)).
- After you install a new `codxe.xex`, reboot. CodXe IW5 stays loaded when MW3 exits to the dashboard.
- After a freeze or a crash, reboot before you start MW3 again.
- For System Link or a match with other consoles, every console needs the same plugin, maps and mods. Nothing is
  downloaded from the host.
- Gold and other shiny camos look flat in the Starter Pack test room, mp_testroom. On stock maps they shine as
  usual.
- A mod with new sounds needs `xma2encode` from the Xbox 360 SDK to encode them; it is not included.
- Asset types not tried on a console yet are listed in the
  [OpenAssetTools documentation](https://xecli.github.io/OpenAssetTools/).
- Single player and Spec Ops are not supported. On Xenia Canary only the start up to the multiplayer menu was
  tried. The other games CoD Xe supports are in the same plugin, but this release was made for Modern Warfare 3;
  please report problems in them here, not to CoD Xe.

## Narrowing down a problem

- **`modules_off.txt`** (one name per line, in `_codxe/games/iw5/`) leaves features out of the next launch:
  `events`, `branding`, `patches`, `pm`, `killfeed`, `gsc`, `bots`, `usermaps`, `overrides`, `newscripts`,
  `offlineunlock`, `custommaps`. A `mod.ff` needs `usermaps`, `overrides`, `newscripts` and `gsc`.
- **`diagnostics.txt`** (any content) adds detailed menu traces to the debug output.
- **Dvars for narrowing down a problem.** `cx_quiet_debuglink` (default 1) keeps the overlay's periodic numbers in
  `codxe.log` only. `cx_hook_clientframe`, `cx_hook_waitserver`, `cx_hook_botthinks` and `cx_hook_send` (default 1)
  turn individual measuring hooks off.
