# CodXe IW5: Call of Duty: Modern Warfare 3

IW5 support targets multiplayer on **TU24**.

Supported features include:

- Custom maps from `usermaps` folders, listed in a **CUSTOM MAPS** row of the map lists.
- Mods: rawfile, string table, image, script and fastfile overrides from a mod folder.
- CodXe IW5 menu texts in the Xbox Live menu, and an optional menu theme (`"menu_theme": "codxe"`).
- Global Thermonuclear War (`gtnw`) as a selectable mode, from the mod `mods/gtnw` (in the Starter Pack).
- Bot control and file access from GSC.
- CoD4-style rocket jumps.
- Development tools: frame-time overlay, command mailbox, diagnostics switch.

## Installation / folder layout

See [install.md](install.md) for setup. CodXe IW5 keeps its data in `_codxe/games/iw5/`:

```text
_codxe/games/iw5/
    codxe.json          options (copy of codxe.example.json)
    codxe_ui.ff         CodXe IW5's menu zone (the Alternate game modes menu's seventh slot)
    mods/               all custom content: one folder per mod, files at their game paths
                        (empty in the CodXe IW5 release; the Starter Pack adds the two below)
        gtnw/           Global Thermonuclear War (optional; remove the folder to remove the mode)
        cxfonts/        menu fonts (optional; used only when codxe.json names it)
                        (the Starter Pack's codxe.json lists it as a base mod and sets "menu_theme")
    usermaps/           custom maps, one folder per map
    images/             DDS image replacements (empty in the CodXe IW5 release; the Starter Pack adds a
                        menu background)
    weapons/            weapon packs (test feature): one folder per pack, mod.ff and weapons.json
    camos/              camo sets (test feature): one folder per set, camos.json and the camo pictures
    modules_off.txt     optional, modules to leave out
    diagnostics.txt     optional, enables diagnostic traces
    state/              reserved for CodXe IW5's own state; not a content folder
```

All custom content is a mod: a folder under `mods/` whose files sit at their
real game paths (a map is a folder under `usermaps/`). No other content folder
is added next to them; `state/` is reserved for files CodXe IW5 itself keeps.

## Custom maps

Map fastfiles in `_codxe/games/iw5/usermaps/<map>/` replace stock maps or add
new ones, and new maps appear in a **CUSTOM MAPS** row of the Private Match,
System Link and Split Screen map lists. The package layout, `map.arena` keys,
game modes and preview images are described in
[usermaps.md](usermaps.md#iw5-multiplayer).

When at least one custom map is listed, the Private Match row's description
reads "Host a private match" and, on the next line, "with <n> custom maps!"
(n is the number of maps listed on that console). With no custom maps it reads
"You have 0 custom maps" (yellow) and "Add maps to the usermaps/ folder" (red),
and the CUSTOM MAPS row is not shown.

A load summary, `Custom Maps: <n> | Custom Files: <n>`, is posted once per launch
when any count is above zero. When a mod is active, a second notification,
`Mod: <active mod>`, follows it (a notification line shows about 35 characters,
so the mod name gets its own); the number of launch warnings, when there are
any, ends the last of the two. It waits until the menu is quiet: at least 10 seconds after the first
menu frame, the same menu for 3 seconds, no system dialog open and no system or
Live notification in the last 5 seconds. Maps are the usermaps directories that
hold their main fastfile; files are the usermap fastfiles plus the files in the
active mod folder.

Map folder names are at most 31 characters; a longer one is not listed and a
notice names it.

*Not yet tested on a console.* Common mistakes get a notice of their own, at most one per kind per launch,
when the main menu is up (with the Live memory check): a broken `codxe.json`,
an `active_mod` or `base_mods` folder that does not exist, a `mod.ff` that is
not an Xbox MW3 fastfile (not loaded), and a usermaps folder missing
`<map>.ff` or `<map>_load.ff`. Each also writes a `[codxe][Notice]` line to
the log. The texts and what to do are in
[install.md](install.md#what-the-notices-mean).

The map lists keep working after a frontend menu reload (entering Split Screen
or System Link, a profile change), which rebuilds the game's menu registry
without the CUSTOM MAPS page:

- When the reload kept the same map-list menus, the page is put back in the
  registry at its index; the log says
  `paint-registry renewed=1 state=0 count=<n> index=<n> page=<address>`.
  `renewed=0` means something else had changed and nothing was written.
- When the reload brought fresh stock menus, the page is published on them
  again, as after a match.
- A map press that the CUSTOM MAPS check refuses still runs the stock map's
  own action, logged as `press stock-fallback route=<0|1> row=<n> custom-row=<0|1> run=1`.
  The CUSTOM MAPS row itself is never run this way (`run=0`).

## Menu texts and look

With CodXe IW5 running, the Xbox Live menu shows CodXe IW5 texts in place of the online promotion:

- the side panel under the NAT type reads "Welcome to CodXe IW5" and "github.com/xecli/codxe" (the `motd`
  value is set once; the game's own online write of it is switched off while CodXe IW5 is loaded);
- the footer ticker shows CodXe IW5 entries only, in the six entry slots of the
  stock feed and one at a time as the stock entries are: the release version (for example
  "CodXe IW5 v0.1.0-beta.1"; the build string is in codxe.log) with the number of
  custom maps, the active mod on a line of its own with its full name, and a few
  CodXe IW5 credits.

These texts show with either menu look. The menu colours themselves stay
stock unless `codxe.json` turns on the CodXe IW5 menu theme:

```json
{ "menu_theme": "codxe" }
```

With `"menu_theme": "codxe"` every frontend menu, and the CUSTOM MAPS page, is
recoloured from the first menu frame: the drifting cloud layer is dark green,
the selection bar teal, the button-list dividers black and the ticker strip
transparent. The stock colours are put back when a match loads and the theme is
applied again back in the menus. The value is compared without case; a missing
key, an empty value or any other name leaves every menu item in its stock
colour (no item is written). The log says `menu theme: stock`, `codxe`, or
`unknown, stock kept`. The key is read once when the game starts.

The theme changes colours only. A menu background is a separate choice: image
files in the [images folder](#images-folder). CodXe IW5 itself ships that folder
empty, so the stock background shows; the Starter Pack turns on the theme and
adds a background.

## Mod folder

The active mod (`active_mod` in `_codxe/games/iw5/codxe.json`) is read once when the game
starts. More mod folders can be loaded with it as [base mods](#base-mods).

```text
_codxe/games/iw5/mods/my_mod/
    default_systemlink.cfg      a rawfile at its game path
    mp/gametypestable.csv       a string table at its game path
    images/preview_mp_dome.dds  replaces a loaded image
    mod.ff                      an override zone; its scripts/ entries are new scripts
    imagedump.txt               image names for the imagedump command
    scriptdata/names.txt        data for the mod's scripts (openfile), not an override
    mod.json                    the mod's info file (reserved), not an override
    README.txt                  a note for people, not read
```

**File names.** The Xbox 360 hard disk (FATX) allows file and folder names of
at most 42 characters, and not the characters `< > : " / \ | ? *`. Keep names
to letters, digits and `_ - .`, and avoid commas and other punctuation (they
were not checked on the console; `imagedump` writes names with commas, but such
a file may not copy back to the console). A longer name is not copied, and FTP
clients drop or rename it without a clear error. So a stock asset with a longer
file name (an image name of more than 38 characters, as `<name>.dds`) cannot be
replaced as a loose file: put it in `mod.ff`, where names have no such limit.
Mod folder names are at most 42 characters, map folder names at most 31.

- **Rawfiles and string tables.** Any file replaces the rawfile of the same
  path; `.csv` files replace string
  tables (comma-separated, no quoting). A `.csv` with more than 256 columns,
  more than 16384 cells or no rows is refused when the mod is read, and the
  log says why; so is any file larger than 4 MB.
- **Notes and script data are left alone.** A file named `README*` or ending
  in `.md` (in any folder), a `.txt` file directly in the mod folder, and
  everything under `scriptdata/` is not an override: nothing is read from it
  when the game starts. `scriptdata/` is for files the mod's scripts open with
  [`openfile`](#openfilestring-path-string-mode). When there are such files the
  log says `mod folder: <n> note or script data file(s) left alone`.
- **The info file is reserved.** `mod.json` directly in a mod folder is the
  mod's optional info file: a display name, a description and the maps it
  supports, for what the game files cannot say. It is never an override, and
  it is counted with the notes above. This build reads nothing from it yet.
  Plutonium and IW4x mods carry no such file (a mod is its folder name); the
  name and its `name`/`description` fields follow the `map.json` that CodXe IW5's
  World at War custom maps use. IW5 map folders keep their details in
  `map.arena` and read no rawfile overrides, so a `mod.json` there is not read
  either.
- **Timing.** The files are read and prepared once, when the game starts.
  A rawfile or string table takes the mod's file when a zone registers it,
  before the game can read it. So a file the game reads while its zone loads
  (for example a map's `vision/<map>.vision`) is the mod's. The log says
  `rawfile <path> replaced at registration` (the first four times per file).
  This needs the `usermaps` module, as scripts do.
- **Late pass.** A pass every half second or so, once the menu is up, writes
  the files into assets that are loaded and do not carry them yet: zones
  loaded before CodXe IW5 started, or everything when `usermaps` is left out.
  The log then says `rawfile <path> replaced`. A file the game read before
  that pass kept its stock contents for that read.
- **An override replaces the whole asset.** The loaded asset of that name is
  replaced by the file as it is, on every install that runs the mod. Assets
  whose contents differ between installs must not be overridden whole: the
  map lists (`mp/basemaps.arena` and the arena files of DLC packs) differ with
  the DLC a player owns, and a copy of one install's file hides the others'
  DLC maps (they open the store prompt instead). The same applies to string
  tables that DLC packs extend.
- **Images.** `images/<name>.dds` replaces the pixels of the loaded image
  `<name>`. The file must be a legacy DDS (no DX10 header) with the same width,
  height and format as the image: DXT1, DXT3, DXT5, ATI2 (DXN) or
  A8R8G8B8, levels in order. Every level the image and the file have is
  written, the packed mip tail (16x16 and smaller) included, also for
  images of 16 texels or less on a side. A level whose memory the game does
  not hold is left, and the log gives the level and the numbers. A mismatch
  is refused and written to the debug output. Every 60 s the log has a
  summary line per image: writes, refusals, failed checks, and
  "levels N of M" for the last write.
  - **Skies (cube images).** *Not yet tested on a console.* A sky is a cube image:
    six square faces. `images/<sky image name>.dds` replaces it when the file
    is a cube DDS (legacy header, `DDSCAPS2_CUBEMAP` with all six faces, in
    the standard order +X, -X, +Y, -Y, +Z, -Z, each face with its levels) with
    the stock sky's width, height and format: on the stock maps DXT1 at
    1024x1024 or 512x512 (one small 32x32 A8R8G8B8 sky surface on Oasis and
    Erosion). The stock skies have one level; extra levels in the file are
    not used. A cube file may be up to 8 MB (a 1024x1024 DXT1 cube with its
    full mip chain is just over 4 MB). Dome's sky is `sky_sp_af_chase_ft`;
    `imagedump <sky image name>` on a map writes its loaded sky as a cube DDS,
    the template for its replacement. Every stock sky is streamed in one part; the file is
    written while the game loads it, before the sky is first shown. A 2D file
    is never written into a cube image (`refused: a cube image, and the file
    is not a cube .dds (six faces)`), and a cube image of 16 texels or less
    on a side with more than one level is refused. A cube file counts toward
    the 256 loose images like any other (see [Images folder](#images-folder)).
    The log line for a written sky:
    `image sky_sp_af_chase_ft replaced: cube of 6 faces, 1024x1024 format 18 levels 1 of 1 (file level 0 of 1024x1024; in place before the frame, 1 stream-path writes since the last line; 0 repeats not logged)`.
  - **Streamed images.** The game loads some images (weapon textures) in
    parts: a small size first, larger sizes when the image is needed close
    up, and smaller ones again later, for instance at every weapon swap. Give
    such a file its full mip chain: the level of the file that has the
    loaded size is written, with the smaller levels after it, each time the
    game loads a part. A file with only the full-size level is applied only
    while the full size is loaded.
  - **When it is written.** The file's texels are written while the game
    loads a part, on the game's own loading thread, before the game sets the
    texture up for the new size: the first frame that shows a new size shows
    the file, also right after a weapon swap. Every level is written when
    the game reads a part, in that loading thread's own step; when the game
    only moves the blocks or drops a size, the moved texels are kept. A write
    goes only to blocks that are still the image's at that moment (its stream
    record and texture header are read again before every 16 KB written). A
    few frames later the levels are compared with the file; a level that
    differs is written again once, if the block is still the image's. The
    new size reaches the screen later by the time the file takes to read (a
    1024x1024 DXT5 top level is 1 MB).
    When the game grows an image it also queues GPU copies of the old levels
    into the new blocks; a copy that lands wholly in the image's blocks is
    stopped there, since the file's texels are already written. A copy that
    reaches the page the game leaves out of the smaller levels' block (free
    pool memory, often another image's by then) or partly another block is
    left to run. Each summary is followed, when there were any, by
    `image <name> queued GPU copies: <n> into written blocks stopped (...), <n> into the hole or other blocks left (...)`.
    If the game had the image loaded before the mod's file was known, the
    frame thread writes it over several frames instead.
  - **Memory.** Replacing images takes no memory: a file is read 16 KB at a
    time and converted straight into the texture, whatever the number and
    size of the files. The log says so at start:
    `images: <n> file(s), no memory taken for them (...; free now: system pool <n> pages, title pool <n> pages); stream hook on`.
  - The log has one line per change of a streamed image's size and one per
    write:
    `image <name> stream level 4 of 4: 1024x1024, 11 levels, ... bytes (top level at ..., smaller levels at ...; ...)`,
    then
    `image <name> replaced: 1024x1024 format 20 levels 6 (file level 0 of 1024x1024; in place before the frame, 1 stream-path writes since the last line; ...)`.
    `in place before the frame` is the seamless case; `written on the frame
    thread over <n> frames` means the file went in after the game's texels
    were shown. `stream level: none loaded` means the game has dropped the
    image's pixels. When no level of the file has the loaded size the second
    line is
    `image <name> refused: no level of the file has the loaded image's size (loaded 256x256, file 512x512 with 1 levels; ...)`.
    At most 192 lines about streamed images are written per launch.
- **`imagedump <name> [name...]`.** The console command writes each named
  loaded image to `_codxe/games/iw5/dump/images/<name>.dds` in exactly the
  layout above, so a dumped file is the template for a replacement. Without
  arguments it dumps the images listed in the active mod's `imagedump.txt`
  (one name per line). Names are 1 to 63 characters of letters, digits and
  `_ ~ $ - . ,`. A streamed image is dumped at the size that is loaded at
  that moment. A cube image (a sky) is dumped as a cube DDS, six faces.
  *Not yet tested on a console.*
- **`mod.ff`.** An ordinary fastfile built with OpenAssetTools, loaded once at
  the menu, admitted without a signature like usermap fastfiles.
  - **Materials.** A match holds at most 4704 materials, and the renderer
    sorts at most 4095 of them; the largest stock maps leave only a few dozen
    free. Every material a `mod.ff` carries takes one of those for the whole
    launch, including a copy of a stock material (both copies stay loaded).
    Refer to stock materials instead of embedding them: in the zone source,
    write a material the game already loads (from `common_mp` or the map) as
    `material,,<name>` (a comma before the name), which makes it a reference,
    not a copy. Fonts and menu images are the usual cost. See
    [`cx_material_planner`](#cx_material_planner-bool) for how CodXe IW5 checks
    the budget and which log lines give the numbers.
- `<script name>.gscbin` (a gsc-tool binary for the Xbox 360) replaces the
  script of that name, or adds it when no zone carries that name, as on
  Plutonium (adding: *not yet tested on a console*). Files that are not a gsc-tool binary are refused and written to
  the debug output.
  - The game keeps script code in a fixed 2 MB memory region (script memory),
    and a script must lie in it. A replacement that is not longer than the
    zone's script is copied over the zone script's own bytecode when the zone
    registers it. The log says `[Usermaps] script <name> served from the mod`.
  - *Not yet tested on a console.* A longer replacement is copied into script memory of its own. For a map or
    menu zone this happens when the zone registers the script, and the memory
    goes with the zone. For a zone that stays loaded (`common_mp`, `patch_mp`,
    a `mod.ff`) it happens when the first map of the launch loads, once.
    The log says `[Overrides] script <name> replaced: <n> bytes of bytecode,
    longer than the zone's <n>; placed in the script arena ...`.
  - *Not yet tested on a console.* A script name no loaded zone carries (for example
    `maps/mp/gametypes/cj.gscbin`, which a replaced `war.gscbin` calls) is
    added as a script asset of its own when the first map of the launch loads.
    It stays for the launch. The log says `[Overrides] script <name> added as
    a script asset of its own: <n> bytes of bytecode, <n> bytes of the script
    arena ...`. The game's script loader then finds it like a
    stock script: another script can call it or include it.
  - The memory for both is the script arena: script memory CodXe takes once per
    launch, a few seconds after the start, while a stock zone that stays loaded
    (`common_mp` or `patch_mp`) is loading. Its size is what all loose
    `.gscbin` files of the mod folders need together (map scripts left out),
    at most 256 KB; the game rounds it up to 64 KB. No loose `.gscbin` files:
    no arena. The log says `[Overrides] scripts: arena of <n> bytes at offset
    <n> in zone <zone> (class 1, index <n>); ...`. Memory taken while a map
    loads cannot be used for this: the game frees it a moment into the match.
  - The arena is checked when each map starts to load and two seconds after
    the match starts: `[Overrides] scripts: arena intact ...`. If the game
    ever took the memory back, the log says `scripts: ARENA LOST ...` and a
    notice asks for a restart of the game.
  - Names under `maps/mp/mp_` are map scripts. They are never added; such a
    file replaces the map's script when that map loads.
  - Longer and added scripts must leave 256 KB of script memory free (128 KB
    for a script placed with a map zone), so that maps still load. Otherwise
    the script is refused, and the log says why and how much is free. Only the
    bytecode counts for a replacement; an added script also takes its
    compressed source and name.

### New scripts

A script that replaces no stock script goes into `mod.ff` as a script file
named `scripts/<name>`. CodXe IW5 runs such scripts at each map start.

A loose `.gscbin` whose name no zone carries is also added (*not yet tested
on a console*; see
[Mod folder](#mod-folder)), but nothing runs it on its own: a stock script
or one of the mod's scripts must call it, as `war.gscbin` calls
`maps\mp\gametypes\cj::main()` in the codjumper example.

- **Build.** Compile the `.gsc` with gsc-tool for the Xbox 360
  (`gsc-tool -m comp -g iw5 -s xb2`), put the `.gscbin` at
  `scripts/<name>.gscbin` in the asset folder and list it in the zone file as
  `scriptfile,scripts/<name>`. Link the zone with OpenAssetTools (game
  `IW5Xenon`).
- **When it runs.** Every script file under `scripts/` in `mod.ff` is loaded
  with the game's script loader at each map start, in name order. Its `main()`
  runs after the game mode's `main()` and its `init()` after the game mode has
  started; both are optional. Scripts run on the host only.
- **Limits.** At most 64 scripts and 384 KB of script memory together (each
  script's compressed source plus its bytecode). Over that limit none of the
  mod's scripts is run. Script names are lower case with forward slashes, at
  most 63 characters.
- **Script memory.** The game keeps the compressed source and bytecode of all
  loaded scripts in 2 MB. The stock zones of a match use about 1.5 MB of it;
  each zone's share is rounded up to 64 KB. A `mod.ff` whose scripts do not fit
  next to a map's scripts stops the map load with the game's memory error.
- **Errors.** A script that includes a script no zone carries, or calls a
  function the game does not have, ends the map start with the game's own
  error. The last `loading script` line of the log names it.
- **Log.** `[ModScripts] script scripts/<name> noted from mod.ff: <n> bytes of
  bytecode, <n> of script memory` when the zone loads, and at each map start
  `map start <n>: ... <free> of 2097152 bytes free`, `script scripts/<name>
  loaded: main yes, init yes`, `main called in ...` and `init called in ...`.
  A refusal says why (`script <name> refused: ...`).
- This needs the `usermaps`, `overrides` and `newscripts` modules. Without a
  `mod.ff` nothing is hooked.

The menu's asset lookup is not hooked. Rawfiles, string tables and scripts are
put into the asset when its zone registers it. Images, and anything loaded
before that hook was placed, are written into the loaded assets in place.

### Base mods

A base mod is a mod folder that is loaded in addition to the active mod,
whatever the active mod is. Use it for a mod other mods build on, such as a
bot mod.

```json
{
  "base_mods": ["bot_warfare"],
  "active_mod": "rx_gun_game"
}
```

- `base_mods` is a list of folder names under `mods/`, at most four. They are
  taken in list order, then the active mod. Where two mods carry the same
  thing, the later one wins: the active mod over every base mod, a base mod
  over the ones listed before it. `active_mod` may be empty; the base mods are
  loaded all the same.
- **Everything a mod folder can hold works in a base mod**: rawfiles, string
  tables, images, `.gscbin` replacements, `mod.ff` with new scripts, and
  `scriptdata/`.
- **Files.** A loose file two mods have is taken from the mod that wins; the
  other mod's copy is not read. The log names the first eight per mod
  (`file <path> of mod <name> not used: a mod that comes after it has the
  same file`) and gives the count.
- **`mod.ff`.** Each mod's `mod.ff` is loaded as a zone of its own at the
  menu: base mod 1 as `mod_base1`, base mod 2 as `mod_base2` and so on, then
  the active mod's as `mod`. An asset of a later zone replaces the loaded one
  of the same name. Each zone counts toward the game's 32 loaded zones and
  each one's scripts are rounded up to 64 KB of script memory; none of it is
  freed during that launch.
- **Scripts.** The `scripts/` entries of all these zones are loaded at each
  map start: the base mods' first, in list order, then the active mod's, each
  mod's in name order. `main()` and `init()` run in that order. The limits of
  [new scripts](#new-scripts) count all mods together: 64 scripts and 384 KB.
  A mod whose scripts do not fit in what the mods before it left is left out
  whole (`base mod <name>: <n> script(s), <n> bytes of script memory;
  refused, none of this mod's is run`); the other mods run. A script name two
  mods use: the game keeps one asset of that name, and the log says whose is
  used (`script <name> is in mod <a> and in mod <b>: the one of <b> is used`).
- **`replacefunc`.** Two mods that replace the same function: the one that
  runs later wins, as within one mod.
- **`openfile`.** A path is looked up in the active mod's folder first, then
  in the base mods in list order; the first folder that has the file is used,
  for reading and for writing. *Not yet tested on a console:* a file no mod has is made (for writing or
  appending) in the folder of the mod whose script called `openfile`: a script
  from that mod's `mod.ff` or one of its `.gscbin` files. Missing folders such
  as `scriptdata/` are created. So a base mod finds and keeps its data in its
  own `scriptdata/`, and the active mod can put a file of the same path in
  front of it. When the calling script belongs to no mod (a stock script), the
  file goes to the active mod's folder, or to the first base mod's when no mod
  is active. The log says `[GSC] openfile <path> (<mode>): the file of base mod
  <name>` for a file a base mod has, `[GSC] openfile <path> (<mode>): a new
  file in mod <name>, the mod of script <script>` for a file made in the
  calling script's mod, and `... a new file in mod <name>; the mod of the
  calling script is not known` for the fallback; together at most 64 lines per
  launch.
- **Log.** `base mod 1 of 1: <name>` at the start; `base mod folder <path>:
  files=... modff=1` for each base mod next to the active mod's `mod folder`
  line; `zone mod_base1 is mod.ff of base mod <name>`; `script scripts/<name>
  noted from mod.ff of base mod <name>: ...`; at the first map starts one line
  per mod with its script count and script memory. A folder that is not
  there: `base mod <name>: no folder ...; nothing is taken from it`.
- Without `base_mods` nothing changes: one mod, the zone `mod`, the same log
  lines.
- A name with a path separator or `..`, a name listed twice and names after
  the fourth are left out; so is the active mod's own name.

### What a mod can replace

A base mod replaces stock assets exactly as the active mod does; only the
order differs (later wins). Two routes, which can be mixed in one mod:

| Route | Replaces | Rule |
|---|---|---|
| `mod.ff` asset of the stock name | every asset type except technique sets and rawfiles whose name has no `/` | the game's own asset link, as on PC: a `mod.ff` is loaded at the menu with mode 1, which lets its asset take the place of a loaded asset of that name; zones the game loads later (the map zones, `ui_mp`) do not take it back, except for light defs and impact effects (below) |
| Loose file in the mod folder | rawfiles (any name), string tables (`.csv`), image pixels (`images/<name>.dds`), scripts (`<name>.gscbin`, stock or new) | CodXe IW5 puts the file into the asset when its zone registers it; a script no zone carries is added at the first map (*not yet tested on a console*) |

- **Order.** Base mods in list order, then the active mod; the later one wins
  in both routes. For `mod.ff` assets this is the game's link: an asset of a
  zone loaded later in the same way replaces the earlier one. For loose files
  CodXe IW5 reads the mod that wins first and leaves the other copies unread.
- **Not replaceable.** Technique sets (the game's link refuses type 7 in
  every mode) and, through `mod.ff`, rawfiles without a `/` in their name
  (`default_mp.cfg` and the like): put those rawfiles in the folder as loose
  files instead.
- **Held only until the next zone with its own copy.** Light defs and impact
  effects are the two types the game's link replaces even in the zones it
  loads itself (the map zones, `ui_mp`). A map zone carries its own impact
  effects table, so in a match the map's table is used, not the mod's. The
  same goes for any asset of `ffotd_mp`, which the game loads at a map start
  in the replacing mode when the console has one.
- **Where this is in TU24.** Zone load `0x821F30A8` (the mode it is given is
  kept while the zone links; modes 2 and 3 count as 0); asset link
  `0x821EF3F0`; the check of type and name `0x821EF038`.
- **Stock scripts.** A loose `.gscbin` replaces the zone script; a longer one
  is placed in script memory of its own (see [Mod folder](#mod-folder)). A
  script can also go into `mod.ff` under the stock name
  (`scriptfile,maps/mp/gametypes/war`, or the number of a numbered script, for
  example `scriptfile,317` for `maps/mp/killstreaks/_remotemortar`): there it
  is a script asset of its own. A change to one function can also be made with
  `replacefunc` from a new script.
- **Localized strings in `mod.ff`.** OpenAssetTools reads a zone's strings
  from `<language>/localizedstrings/<zone>.str`, so the file must be named
  `mod.str`; with any other name the Linker takes the entry from the stock
  zone it has loaded and the zone keeps the stock text.
- **Images.** Through `mod.ff` the whole image is replaced (size and format
  may differ); a loose `images/<name>.dds` replaces only the pixels (same size,
  format and levels, at most 256 loose images per launch, skies included).
- **Menus.** A stock menu goes into `mod.ff` as the menu list of its file
  (`menulist,ui_mp/scriptmenus/<menu>.menu`). Menus dumped from the stock
  zones hold expressions such as `0 - x + "SWF_POPUP_GLOBAL_Y_OFFSET"`, which
  the Linker accepts only with `--menu-permissive`.
- **Cost.** A replaced asset keeps both copies loaded (the stock one is held
  behind the mod's), so each replaced material or image takes a pool slot for
  the launch; replace images rather than materials where the material can
  stay.
- **Killstreak table.** With a replaced killstreak table the scripts award
  the streaks by the new costs. The class script lists a class's streaks by
  kill cost, so two streaks of one class with the same cost keep only one:
  give every streak its own kill cost. On the console that hosts, the d-pad
  pictures can still show earlier streaks after a change (the game sends only
  the values that changed); the streaks earned are right.

### `codxe.json` keys

`_codxe/games/iw5/codxe.json` is read once when the game starts. A missing
file or key keeps the default.

| Key | Default | Meaning |
|---|---|---|
| `active_mod` | `""` | the mod folder under `mods/` to load ([Mod folder](#mod-folder)) |
| `base_mods` | `[]` | up to four mod folders loaded under the active mod ([Base mods](#base-mods)) |
| `weapons_on` | none | weapon packs or pack weapons that load (`"<pack>"`, `"<pack>/<weapon>"`), at most 16 entries; without it no pack loads ([Weapon packs](#weapon-packs-test-feature)) |
| `weapons_off` | `[]` | weapon packs or pack weapons that do not load; wins over `weapons_on` |
| `weapons_keep_free_mb` | `48` | zone memory (MB, 16 to 64) that must stay free after a pack zone ([Memory](#memory)) |
| `camo_set` | `""` | a camo set folder under `camos/` for every camo ([Camos](#camos)) |
| `camos` | none | the camo set per camo row (`"mw3"` or a set name), in camoTable order; wins over `camo_set` |
| `menu_theme` | `""` | `"codxe"` turns on the menu theme ([Menu texts and look](#menu-texts-and-look)) |
| `offline_unlock` | `false` | incomplete: `true` makes Create-a-Class usable in split screen and System Link, without writing stats; camos and attachments stay locked ([Offline unlock](#offline-unlock)) |
| `killfeed_opacity` | `1.0` | how solid the kill feed (and iPrintLn) lines are, `0.0` to `1.0`, or `"stock"` ([Kill feed](#kill-feed)) |
| `killfeed_friendly_color`, `killfeed_enemy_color`, `killfeed_neutral_color` | `"stock"` | the colour of names in the kill feed only: a colour name or `"^0"` to `"^7"` ([Kill feed](#kill-feed)) |
| `team_color_friendly`, `team_color_enemy` | not set | `"#RRGGBB"`: the team colours, global (overhead names too) ([Kill feed](#kill-feed)) |

`codxe.log` says what reading the file found, before the `active mod:` line:
`codxe.json: read, <n> key(s)`, `not found (or empty), defaults`, `not valid
JSON (...)` with where it stopped, and `unknown key <k> ignored` for each key
no game reads (at most five are listed). A kill feed key with a value that is
not valid gets `codxe.json: <key> "<value>" ignored, stock`.

`dump_rawfile` and `dump_map_ents`, read by some of the other games, have no
effect in Modern Warfare 3. To get a Modern Warfare 3 map's entities or scripts,
dump its fastfile with OpenAssetTools.

## Images folder

`_codxe/games/iw5/images/<name>.dds` replaces the loaded image `<name>` with or
without an active mod. CodXe IW5 ships the folder empty, so the menus show the
stock images; the Starter Pack is what adds a menu background this way
(`background_image` and `background_image_blur_less` of `ui_mp`; the cloud and
fog layers, `menu_cloud_overlay` and `bg_blur_fogscroll`, can be replaced the
same way). The files follow the rules of the mod
folder's `images/` files (same width, height and format as the loaded image)
and are read when the game starts. They are written from the first frontend
frame, before custom maps are ready. An image the active mod or a base mod
also carries is taken from the mod.

Loose `.dds` files are limited to 32 per launch, counted across all folders in
the order they are read:

1. the active mod's folder;
2. the base mods' folders, from the last one listed in `base_mods` to the first;
3. the images folder (`_codxe/games/iw5/images/`);
4. the per-map folders (`usermaps/<map>/images/`).

Files after the 256th are not used, and each one gets a log line naming the file,
its folder and "over the 256-image limit". Each file found takes a 48-byte record in
the plugin and, at title start, a write state of about 370 bytes in title memory
(taken with the image cache, never from the system pool). When the image cache
cannot be taken, 32 fixed write states are used and files after the 32nd are
left out (`images: <n> file(s) found; 32 have write states ...`). Images built into a mod's `mod.ff`
have no count limit (40 of 40 loaded on the console); put large image sets
there instead.

Sky files (cube images) count toward the 32 as well: copy only the skies of
the maps you want.

## Weapon packs (test feature)

A weapon pack adds new weapons to the game's own Create-a-Class lists. It is a
folder under `_codxe/games/iw5/weapons/`:

```text
_codxe/games/iw5/weapons/<pack>/
    mod.ff          the weapons (weapon files, models, materials, images, localized names), built with OAT
    weapons.json    one entry per weapon
```

```json
{
  "weapons": [
    {
      "name": "iw5_t6chicom_mp",
      "category": "weapon_smg",
      "display": "WEAPON_T6CHICOM",
      "image": "weapon_type95",
      "description": "PERKS_AR_THREEROUND",
      "stats": [65, 60, 45, 85, 90]
    }
  ]
}
```

- `name`: the weapon in `mod.ff`, ending in `_mp`. With `iw5_` it may have no
  other `_` (`iw5_<name>_mp`), because the game's weapon list precaches each
  statsTable weapon under that form. A name the game already has is refused.
- `category`: the statsTable class (`weapon_assault`, `weapon_smg`,
  `weapon_lmg`, `weapon_sniper`, `weapon_shotgun`, `weapon_pistol`,
  `weapon_machine_pistol`, `weapon_projectile`): the list it appears in.
- `display`: the localized string of its name (in `mod.ff` or the game's).
- `image`: the material of its Create-a-Class picture.
- `description` (optional): a localized string; without it, that of the
  category's first weapon.
- `stats` (optional): the five stat bars (accuracy, damage, range, fire rate,
  mobility), 0 to 100; without them, those of the category's first weapon.
- `attachments` (optional): at most 11 attachment names of
  `mp/attachmentTable.csv` (column 4: `reflex`, `silencer`, `acog`, ...), in the
  order the Create-a-Class attachment menu lists them (statsTable columns 11 to
  21). A name the table does not have refuses the weapon. Without the key the
  weapon has no attachments in the menu. The weapon file must take the matching
  attachment assets; a pack zone may carry copies of the stock attachment
  assets (the OAT linker needs them), which load like any asset of a later
  zone.
- The kill feed and HUD icons are those of the weapon file.

### Installing and choosing weapons

Copy each pack folder into `_codxe/games/iw5/weapons/`. Two `codxe.json` keys
choose what loads:

```json
{
  "weapons_on": ["t6_smg", "t6_ar/iw5_t6m8a1_mp", "t6_lmg/iw5_t6hamr_mp"],
  "weapons_off": ["t6_smg/iw5_t6pdw57_mp"]
}
```

- A pack loads only when `weapons_on` names it or one of its weapons.
  Without `weapons_on` no pack is read, nothing is hooked and nothing in the
  game changes, whatever is in `weapons/` and in the slot record; the log
  says `<n> pack folder(s) installed, none loaded`. (Earlier test builds loaded
  every installed pack by its presence; three packs, 36 MB of zones, came up
  with a `codxe.json` that only lacked `weapons_off`.)
- `weapons_on` lists what is active, in its order: `"<pack>"` gives all of
  that pack's weapons, `"<pack>/<weapon>"` one weapon (by its name, with or
  without `_mp`). At most 16 entries, 8 packs and 16 named weapons are read
  (12 can be active).
- `weapons_off` takes the same forms and wins over `weapons_on`.
- A pack whose weapons are all inactive is not loaded at all. A pack with at
  least one active weapon loads its whole `mod.ff`: the weapons of that pack
  that are not active take its memory and materials too, but do not show in
  the menus, get no statsTable row and no player data entry. So choosing single
  weapons works at the menu and class level; for memory, choose whole packs
  (or build smaller packs).

The packs are read at the frontend, not at plugin start (see
[Memory](#memory)). The log then lists the active set (`active set: ...`, one
`on:` line per weapon with its player data slot) and every named weapon left
out and why: `turned off by weapons_off`, `no player data slot`, the 8-pack
limit, the memory budget (`its pack zone was not loaded: ...`), `no free slot
in the ... list`, a name the game has, a full table.

### What CodXe IW5 does with the active weapons

- Each pack's `mod.ff` is loaded at the frontend after the mods' zones.
- Each weapon gets a statsTable row (rows up to 149, the rows the game's weapon
  list reads) and an unlock row at rank 0.
- Each weapon gets an entry in the player data weapon list (a slot), so a class
  can be saved with it (see the slot policy below).
- The match rules (`mp/recipes.def`, read in Private Match) keep their own
  copy of that weapon list (`commonOption.weaponRestricted` and the default
  classes' weapons). Each of its defs whose list is the player data list entry
  for entry gets the same slots; any other def is left as it is (logged). The
  Create-a-Class lists are filled only when the def the game reads (def 0) has
  the slots: the menus check every listed weapon against the match rules, and
  the game's lookup of a name the list does not have faults (an early test
  build crashed there on opening a list in Private Match). The match rules'
  weapon check is also hooked so a pack weapon is never looked up there: the
  match rules cannot restrict a pack weapon.
- Free slots of the Create-a-Class lists of its category are filled in memory:
  a used slot of the same list is copied with its weapon name swapped. A used
  slot is never changed. Only lists whose slots write the class weapon are
  filled (not the challenge or proficiency lists). A list is built in full
  first (every copy allocated) and written only when nothing failed, so a list
  is either filled or left exactly as the game loaded it. A copy of one slot
  takes about 27 KB (the log gives the bytes of each); a primary weapon is in 4
  lists (primary, second primary and their Private Match `_gamesettings`
  forms). The copies come from title memory in 16 KB blocks and stop while
  fewer than 64 title pages (256 KB) would be left (`list ... left as it is:
  ... title memory is low`). The frontend has about 145 to 161 free title
  pages on the console; the packs' records take 10 and the two table copies 47,
  which is expected to leave about 40 pages (10 blocks, 160 KB) over the
  floor: about five lists is the expected figure, and the real number depends
  on the free title memory. On the console the lists filled and a class with
  pack weapons spawned with them; two large packs together were refused, as
  each pack zone keeps 48 MB free for the map. Lists
  are filled in the order the game loaded its menus (the primary
  lists of each category first, then the second primary lists, then the
  Private Match `_gamesettings` lists). A list that does not fit is left as it
  is, and a pack weapon is then reachable there only through a class that
  already has it. Whenever the frontend menus are loaded again (after a
  match, or going between the Xbox Live and Private Match menus) the same
  blocks are used again, so the lists fill again without taking more memory,
  even when the free title pages have since dropped below the floor; only a
  copy that needs a block beyond those already taken is held to the floor.
  (An earlier test build checked the floor before every copy and left every
  list empty after the first menu reload. An earlier test build took these
  copies from the plugin's heap with no look at the title pages, left 12, and
  the Private Match class editor froze; the 64-page floor is five times that.
  Another took the table copies against the general 126-page guard, which
  refused the unlock table copy at the frontend, and filled no list at
  all.)
- Per-weapon stats are off for pack weapons: `getplayerdata`,
  `setplayerdata`, `getmatchdata`, `setmatchdata` and `getmatchrulesdata`
  skip a pack weapon name that their data has no entry for (`weaponStats`), so saved stats are never
  touched. Weapon XP and weapon level (which unlock camos) do work: they are
  kept in the weapon's slot.
- The class script (`maps/mp/gametypes/_class`) checks a class's primary and
  secondary weapon against lists of stock names before it gives them, and
  gives the class table's default weapon (M4A1, USP .45) for any other name.
  (A test build without this spawned a class with pack weapons with M4A1 and
  USP .45.) CodXe IW5 looks at the weapon those two checks are asked about:
  an active pack weapon is checked as a stock weapon of its statsTable class
  (`weapon_assault` as `iw5_m4`, `weapon_smg` as `iw5_mp5`, `weapon_lmg` as
  `iw5_m60`, `weapon_sniper` as `iw5_msr`, `weapon_shotgun` as `iw5_spas12`,
  `weapon_pistol` as `iw5_usp45`, `weapon_machine_pistol` as `iw5_fmg9`,
  `weapon_projectile` as `rpg`). The checks then answer as for that class: a
  primary weapon in the secondary slot still needs Overkill. The class keeps
  the pack weapon's name, and the script gives it as `iw5_<name>_mp`. Stock
  weapons and every other script function are not touched. The two checks are
  found in the TU24 patch zone's class script at each map's script load (its
  bytecode length and the first bytes of both checks are compared; any other
  class script, such as a mod's own, leaves them unwatched and logs `class
  weapon checks not watched`). The log says `class weapon checks watched` at
  the first map and `class weapon check: <weapon> passed the primary|secondary
  check as <stock weapon>` after a spawn. So weapon packs need the stock class
  script: with a mod that replaces `maps/mp/gametypes/_class`, classes with
  pack weapons spawn with the M4A1 and USP .45.

Without a loaded pack weapon nothing in the game changes: no table, no list,
no player data entry and no hook, whether or not a slot record is there. A
class saved with a pack weapon then reads as the game reads an entry it does
not have, as it would without CodXe. The fallback to the category's default
weapon (below) works while at least one pack weapon is loaded.

### Slot policy (more than 12 weapons installed)

The player data has room for 12 pack weapons (the game reserves 104 weapon
entries and uses 92). `_codxe/games/iw5/state/weapon_packs.txt` keeps which
weapon has which slot:

1. A slot stays with its weapon while that weapon is installed (in any pack
   folder under `weapons/`, named in `weapons_on` or not; the folders that are
   not named are looked at only for this). While the weapon is not active, a class
   saved with it shows its category's default weapon (the first weapon of that
   class that is unlocked from the start: MP5, M16, L86 LSW, ...); when the
   weapon is active again, the class has it again.
2. An active weapon without a slot takes the lowest slot never used.
3. If there is none, it takes a slot whose weapon is not installed any more and
   is marked `clear`. A slot becomes `clear` only after a check of the local
   profile's saved classes found none using it: CodXe IW5 reads the host's classes
   the first time a match's scripts read the player data, and logs `class
   check ...`. A class that still uses such a slot keeps it blocked (the class
   shows the default weapon) until the class is saved with another weapon.
4. Otherwise the weapon is left out (`no player data slot`).

So swapping the active weapons among installed packs is safe (slots are kept),
and a removed weapon's slot is given to another weapon only when no saved
class of the checked profile could turn into the new gun. Other profiles on the
same console are not checked; to be safe with several profiles, keep removed
packs installed (left out of `weapons_on`) instead of deleting them.

### Camos

Pack weapons use the class camo menu like stock weapons: the class saves the
camo by name and the game gives `<weapon>_camoNN` (for example
`iw5_t6chicom_mp_camo05`), so a pack weapon must carry its camo variants
(camo slots 01 to 13 of its weapon file). A camo is selectable when the
weapon's level reaches the camo's level in `mp/weaponRankTable.csv` for its
class, as for stock weapons (in Private Match every camo is open). The camo
names and pictures in the menu are those of the camo rows, the same for every
weapon; a camo set changes them for all weapons.

Stock pattern names and sizes:
[Camo patterns on stock guns](https://xecli.github.io/OpenAssetTools/guide/camo-patterns/).

**Camo sets.** `_codxe/games/iw5/camos/<set>/` holds `camos.json` and, per
camo, the pattern image `weapon_camo_<camo>.dds` (128x128 DXT1, 8 mips, the
stock form), the camo menu's square swatch `weapon_camo_menu_<camo>_sm.dds`
(128x128 DXT5, one level; the menu draws it through `ui_camoskin_<camo>_sm`
for the selected camo) and the Create-a-Class band
`weapon_camo_menu_<camo>.dds` (408x152 DXT5, drawn through `ui_camoskin_<camo>`
behind the class's weapon):

```json
{ "camos": [ { "row": 1, "camo": "classic", "name": "DEVGRU", "description": "DEVGRU, a Black Ops II camo.",
               "copies": 1, "period": 12.51 } ],
  "guns": { "mtl_weapon_pecheneg": 29.93, "mtl_weapon_ump45_iw5": 17.61 } }
```

- `"camo_set": "bo2"` in `codxe.json` uses the set for every camo it has.
- `"camos": ["bo2", "mw3", ...]` picks per camo row, in camoTable order from
  row 1 (classic, snow, multi, d_urban, hex, choco, snake, blue, red, autumn,
  gold, marine, winter); `"mw3"` keeps MW3's. `camos` wins over `camo_set`.
- Gold (row 11) always stays MW3's.
- The pattern images are shared by every weapon's camo materials, so a set
  changes the camo on every weapon, stock and pack, at once. The names and
  descriptions replace the camo rows' localized strings at the frontend.
  Weapons, classes and saved data are not touched: the class still saves one
  of the same 13 camos.
- The set's pictures go through the image replacement. The patterns and
  swatches (24 for 12 camos) have records of their own (they do not count
  toward the 256 loose images); the Create-a-Class bands take loose-image
  records the mods, the images folder and the maps left free, and a band
  without one keeps MW3's picture (`camo row <n> (<camo>): Create-a-Class
  picture not used`). A mod or the images folder carrying the same image wins.
- The camo menu lists the rows in camoTable order (its entries are written
  in the menu by name: classic, snow, ... gold, marine, winter), so a set's
  order in the menu is its row order, with gold in row 11.
- **Per-gun scale.** MW3 tiles a camo image at `uv * detailScale`, one value
  per camo material, so one image shows at a different size on every gun
  (2.9 to 9.4 inches per image on the 33 view models). One image repeat
  spans `density / detailScale` inches, and an image holding `copies` copies
  of the pattern repeats it every `density / (detailScale * copies)` inches.
  With `"period"` (inches of one copy of the pattern; with `"copies"` 1 the
  whole image) and `"guns"` (camo material base name: inches per UV unit on
  the gun's view model), every camo material `mq/` and `mqg/`
  `<base>_<camo>` of a row the set replaces gets `detailScale` (x and y) =
  `density / (copies * period)`; nothing clamps it. Gold, MW3's rows and
  materials of guns not in `"guns"` (the BO2 weapon packs' own) keep their
  scale.
  - No memory is taken: the value goes into the material's own constant
    table. A table can be shared by several materials, and only by materials
    with identical content; in common_mp those are the camo materials of the
    same gun (and two pairs of guns: as50 with sa80, m60 with spas12), never
    gold or other materials. So each gun is read with the guns whose tables
    have its content, shared tables are found by pointer, and a shared table
    gets the geometric mean of what its materials want (logged as a
    compromise with its size error), or is left when it is shared with a row
    the set does not replace.
  - Two guns per pass, every round again (a material loaded again is scaled
    again). Log: one `camo row <n> ...` line per row when its numbers change,
    and the free pages after the scale pass (`[Memory] after the camo scale
    pass`). An earlier test build copied the tables into about 11 pages of title memory at
    the main menu, and Xbox Live sign-in then failed (d0000017).
- `camos.json` may be 8 KB at most. It is read at plugin start into a buffer
  the plugin already has (the image writer's row buffer, idle until the start
  is over): no heap block from the system pool, and nothing large on the
  stack of the thread the plugin starts on, which is small (an earlier test build kept the
  8 KB there and the game hung on a black screen with a camo set).
- Log lines (`[CamoSet]`): `camo set read starts ...`, each camo row with its
  set and name, or MW3's own, and `camo set read ends: <n> image(s)
  registered, no heap block taken; system pages <before> -> <after>`: what
  reading the set cost the system pool. A log that has the first line and
  not the last stopped inside the camo set's read.

### Memory

**Guard.** A CodXe IW5 feature that takes physical memory while the title runs
(asset pool growth, the image dump) first checks that at least 126 title pages
or 181 system pages (its thread's pool) stay free after it, the main-menu
figures of the builds Xbox Live works with; else it refuses and logs `[Memory]
guard: <who> refused`. The weapon packs keep 64 title pages instead: their
whole budget is checked before each pack zone (below), and with 126 kept the
unlock table copy (40 pages) could not be taken at the frontend, so no pack
weapon reached a list. Title pages are the game's own pool; Xbox Live sign-in
takes system pages, which nothing of CodXe takes. The camo set's per-gun scale takes
no memory at all.

**No system pool.** CodXe IW5 takes no block from the system pool. The custom
maps page arena (the published CUSTOM MAPS page and the copy it is checked
against, 640 KB) used to be 156 system pages taken at plugin start; with it,
the main menu had about 184 free and Xbox Live sign-in drove the pool to 1
and froze the console (`XBL timeout triggered`, 8015190E). It is now title
memory: right after the game sets up its physical memory pool (PMem_Init,
once per title), the arena is taken from the top of that pool, the way the
game's own high allocations are (the range leaves the game's spare-memory
allocator first), and the pool's high end starts below it. It goes with the
title and the next title's pool gives a new one. Log:
`[CustomMaps] page arena: 640 KB of title memory from the top of the game's
pool at <address> (... KB free in it); system pages a -> a, ...`; or `page
arena not taken: <why>` (the CUSTOM MAPS page then stays off for that
title). The system pages at the main menu are then what a launch without
CodXe's runtime has (about 340 with the plugin image resident; see below).

The console has two pools of 4 KB pages that matter here, and both are small
at the main menu:

- **System pages** (about 216 free with the release build): the plugin's
  image and everything its constructors take come out of this pool, and the
  dashboard, the guide, the profile pages and Xbox Live sign-in need it too.
  Xbox Live took 51 pages on the console and worked with 184 free at the main
  menu in one test build; with 136 to 151 free in later ones it failed with
  `d0000017` (no memory), and opening the profile in the guide shut the
  console down. One of those images was 64 pages (256 KB) larger than the
  release's; 174 KB of that were fixed records (141 KB of them the weapon
  packs') that were there whether or not a pack was installed. This build's
  image is about 25 pages larger than the release's, nearly all of it code.
  Earlier builds also took the custom maps page arena (156 pages) from
  this pool at start: 384 free at plugin start, 228 after init, 184 at the
  main menu. Without that block the main menu has about 340, the
  figure of a launch without CodXe's runtime (the plugin image itself is
  resident from boot, like any other plugin).
- **Title pages** (about 126 free at the frontend in earlier builds, 145 to
  161 in the latest console runs): the game's own pool.

So the weapon packs keep no records in the image and read nothing at plugin
start. When `weapons_on` names something, the records (10 pages), the table
copies (47 pages) and the Create-a-Class copies are taken from the title pool,
on the game's frame thread at the frontend, in whole pages (`[WeaponPacks] ...
records: <n> bytes of title memory (title pages a -> b, system pages c -> d)`).
The camo set and offline unlock take nothing when they are not asked for; a
camo set keeps 24 image records and its names in the image (18 KB).

Four `[Memory]` lines give the free pages at each launch: `plugin start`,
`after init`, `init: system pages <before> before, <after> after (CodXe took
<n>), lowest <n>` (what the plugin's start cost the system pool: 0) and `main
menu` (each time the frontend zones are in). Every `[Memory]` line carries
`(lowest <n>)`, the low-water mark: the fewest free system pages seen this
launch, sampled every 250 ms on the frame thread. Each new low below 300 is
logged as `system pages low-water mark: <n> free (was <m>), at the frontend`
(or `in a match`), so a run shows how far Xbox Live sign-in, the guide or the
dashboard took the pool.

**Xbox Live check.** Xbox Live sign-in, the guide and the profile pages take
their memory from the system pool; a sign-in used 51 pages when it worked and
more than 180 when it went through the update prompt. The plugin's start may
take at most 8 system pages (it takes 0). The first main menu of a launch gets
one of three verdicts:

- `ok`: 280 or more free, the comfortable level (324 to 340 on the console
  after a reboot).
- `low`: 200 to 279 free. Logged only, no notice. This is the usual figure when
  MW3 is started again without a reboot (about 240): the console keeps about
  80 system pages after the first title exit, a fixed drop that does not grow
  with more relaunches. Xbox Live sign-in and a match worked at 236.
- `FAILED`: fewer than 150 free, or the start took more than 8. Sign-in failed
  on the console at 184 when the start took too much, and builds that hung had
  121 to 166; sign-ins at 157 and 172 worked. A notice is shown
  once: `system memory is low (<n> pages free). If Xbox LIVE sign-in fails,
  restart the console.`

The verdict is one line, `[Memory] Live check ok: <n> system pages free at the
main menu (floor 280, risk below 150), CodXe took <n> at start (limit 8),
lowest <n>`, written when the frontend zones are in or 30 s after the first
frame, whichever comes first. The memory guard gives blocks to title threads
only, so nothing can be taken from the system pool by mistake.

`tools/iw5/check-live-safety.py` holds the same limits for the build:
`source <root>` lists every call that can take pages or start a thread and
fails on one that is not reviewed; `image <codxe.exe>` fails when the image
(resident system memory) outgrows its budget; `stock <root> <title image>`
reads every stock-code expectation of the sources from the TU24 image and
fails on a pair taken from another image; `log <codxe.log>` gives the verdict
for a console run (`low` passes with a note, `FAILED` fails).

**Budget.** Before each pack zone is requested, three things are checked, and
the pack is refused with a log line (`pack ... refused: its pack zone was not
loaded: ...`; its weapons are then left out) unless all hold:

1. 170 system pages are free (`... system pages are free and 170 are kept for
   the dashboard, the guide and Xbox Live`). The packs take no system memory
   themselves; the floor says that this launch is already short.
2. 112 title pages are free (48 for the table copies, 64 kept).
3. The zone memory (the game's pool for loaded zones, about 70 MB free at the
   frontend) holds what the zone needs, which is what it took at an earlier
   load (`_codxe/games/iw5/state/zone_memory.txt`) or twice its `mod.ff` at
   the first load, and `weapons_keep_free_mb` (48) MB stay free after it for
   the map a match loads. With 52 MB free at the frontend (one 16 MB pack)
   matches were played on the console; less is not proven, so the three test
   packs together (36 MB) do not all load: the third is refused. Lower
   `weapons_keep_free_mb` only to test a larger total.

Before each zone CodXe IW5 loads at the frontend (mods, packs, `codxe_ui`), the log
gives the free zone memory and the title and system pages (`before zone ...`),
and after it what the zone took (`zone ... took ... KB`); with packs on, that
is recorded in `zone_memory.txt`.

### Limits

| Limit | Value |
|---|---|
| Active pack weapons | 12 (player data slots), all packs together |
| Pack zones loaded | 8, within the memory budget |
| `weapons_on`, `weapons_off` | 16 entries each |
| Pack folders looked at | 32; weapons per pack 32; named weapons read 16 |
| statsTable rows | up to row 149 (25 pack rows over the 124 stock ones) |
| Unlock table | 2560 rows (12 free over the stock 2548) |
| Free list slots | assault rifles 1, SMGs 5, LMGs 6, sniper rifles 5, shotguns 5, handguns 5, machine pistols 7, launchers 5 |
| Menu copies | 16 blocks of 16 KB (about 27 KB per filled slot, 4 lists per primary weapon), while 64 title pages stay free |
| Camo rows | 13 (gold stays); a camo set's own images: 24 |
| Materials | each pack's materials count in the material planner's budget (4704 per match) like a mod's |
| Zone memory | `weapons_keep_free_mb` (48) MB kept free after a pack zone |
| System pages | 170 free before a pack zone |
| Title pages | 112 free before a pack zone |

## Offline unlock

Private Match needs Xbox Live, so without it Modern Warfare 3 is played in split
screen and System Link, where the offline profile is level 1: Create-a-Class is
locked and so are most weapons, attachments, camos, perks and killstreaks (and
with them the weapon packs and camo sets). `"offline_unlock": true` in
`codxe.json` opens Create a Class; camos and attachments stay locked (see
**Known limit** below). It is off by default.

**When.** Only while the game's own mode dvars say split screen or System Link,
as the main menu sets them: `splitscreen 1` or `systemlink 1`, with
`onlinegame 0` and `xblive_privatematch 0`. With `onlinegame` or
`xblive_privatematch` set (Xbox Live, public or Private Match) nothing changes:
Private Match already opens everything itself and public matches keep the
profile's locks. The mode is read every frame; the script and menu answers check
the two online flags again on every call.

**What is unlocked.** At run time the game is told the items are unlocked:

- the script method `isItemUnlocked()` and the menus' `isitemunlocked()` answer
  1 for every item: the `cac` feature (the Create a Class button), weapons,
  perks and pro perks, equipment and special grenades, killstreaks, deathstreaks
  and weapon proficiencies. The class script uses the same check when a match
  starts, so a class with these items is played as saved;
- the stock Create-a-Class menus also read a dvar `unlockAllItems`, which the
  TU24 title does not have (the menus read it as 0). CodXe IW5 registers it (not
  saved) and sets it to 1 in these modes, 0 otherwise; it opens the attachment,
  camo, reticle and proficiency lists;
- the class script checks attachments, camos and proficiencies against
  `getplayerdata("weaponRank", <weapon>)`. That read answers the highest rank
  `mp/weaponRankTable.csv` asks for (30 in TU24), so the class keeps them.

The pack weapons are unlocked from the start anyway (their unlock rows are rank
0).

**Known limit.** On the console the option opens Create a Class in split
screen and System Link, but camos and attachments stay locked there: the
attachment and camo lists still follow the offline profile's level. The other
items listed above have not been checked one by one on the console.

**What is written.** Nothing by CodXe: no rank, XP, unlock or profile setting
is stored, and no backup is needed. Only the answers above change. What the game
writes itself is as in the stock game: a class you save is saved (that is the
point), looking at an item clears its "new" marker, and when a match starts the
class script writes each weapon's real level (from its XP) to `weaponRank`
because the faked read differs from it; the value written is the one already
stored. The
game's unlock bookkeeping (new-item markers after a match, the gamer profile's
unlock bits) is not hooked and keeps reading the real stats.

**Turning it off.** Without the option the level-1 locks are back. A class saved
with locked items keeps them in the profile; the stock class script replaces
each locked item with the default class's when the match starts (as it does for
any locked item).

**Log.** `codxe.log` lines start with `[codxe][IW5][OfflineUnlock]`: the option
on or off, the `unlockAllItems` dvar registration, the weapon level weaponRank
reads answer, and each change of mode (`on: split screen`, `on: System Link`,
`off: ...` with how many script checks, menu checks and weaponRank reads were
answered). Another title (code check failed) is logged and left alone.

**Code.** `offline_unlock.cpp` hooks three TU24 routines, each checked word by
word first: the script method isItemUnlocked (`0x8225A9D8`), the menu expression
isitemunlocked (`0x822DDFC8`) and the script method getplayerdata
(`0x8225FB28`, only the two-parameter `weaponRank` read). The addresses were
found by matching the debug build 452 (with its linker map) to TU24.
`offline_unlock_format.h` holds the mode rule and the weaponRankTable reading,
free of console types.

## Kill feed

*Not yet tested on a console.* The kill feed is the list of kills at the bottom left
(`<attacker> [weapon icon] <victim>`). Its look is set in `codxe.json`, in one
place. Everything here is drawn on your own screen only: nothing is sent to
other players, and nothing is allocated while you play.

| Key | Values | Default | What it changes |
|---|---|---|---|
| `killfeed_opacity` | a number from `0.0` (invisible) to `1.0` (solid), or `"stock"` | `1.0` | how see-through the kill feed lines are once faded in |
| `killfeed_friendly_color` | `"stock"`, a colour name or `"^0"` to `"^7"` | `"stock"` | the names of your team in the kill feed (stock: the friendly team colour) |
| `killfeed_enemy_color` | the same | `"stock"` | the names of the other team in the kill feed (stock: the enemy team colour) |
| `killfeed_neutral_color` | the same | `"stock"` | names with no team: Free-for-all (and spectators); stock is white |
| `team_color_friendly` | `"#RRGGBB"` | not set (stock) | the friendly team colour, `cg_TeamColor_MyTeam`: **global**, see below |
| `team_color_enemy` | `"#RRGGBB"` | not set (stock) | the enemy team colour, `cg_TeamColor_EnemyTeam`: **global**, see below |

Colour names and the game's colour codes:

| Name | Code | Name | Code |
|---|---|---|---|
| `black` | `^0` | `blue` | `^4` |
| `red` | `^1` | `cyan` | `^5` |
| `green` | `^2` | `magenta` | `^6` |
| `yellow` | `^3` | `white` | `^7` |

Example: solid kill feed, enemies red and your team cyan in the feed only:

```json
{
  "killfeed_opacity": 1.0,
  "killfeed_enemy_color": "red",
  "killfeed_friendly_color": "^5"
}
```

Example: the game's own kill feed, as without CodXe IW5:

```json
{ "killfeed_opacity": "stock" }
```

Example: any shade, for every team-coloured thing (see below):

```json
{ "team_color_friendly": "#00C0FF", "team_color_enemy": "#FF2020" }
```

- **Opacity.** The lines still fade in when they appear and fade out when they
  go; the setting is how solid they are in between. `1.0` is on by default.
  The kill feed shares its place on the screen (game message window 0) with
  `iPrintLn` messages, for example the messages Bot Warfare prints, so **those
  lines get the same opacity**. `iPrintLnBold` (the centre text), subtitles and
  chat are not changed.
- **Kill feed colours** change only the names in the kill feed. Overhead names,
  the scoreboard and the minimap keep their colours. Only the eight colours of
  the game's colour codes can be used here. A clan tag stays yellow. The kill
  feed has no other text: the weapon icon keeps its own colours.
- **Team colours** (`team_color_friendly`, `team_color_enemy`) take any
  `#RRGGBB` shade, but they are **global**: they change the team colour
  for the overhead names and team-coloured text as well as the kill feed.
  The scoreboard and the minimap keep their own colours (seen on a console).
  A kill feed
  colour key, when set, wins in the kill feed. CodXe IW5 writes the dvar only
  while it holds the game's default, so a value you set yourself (console or
  mod) is left alone. The colours hold for the whole match, after deaths too,
  and in the next match, also when the game colours teams by name (Allies,
  Axis) instead of "your team" and "enemy". The colour-blind option has its own colours for
  overhead names; the kill feed does not use them. Players in your party get
  the party colour on their overhead names, not the friendly team colour.
- **A value that is not valid** (for example `"killfeed_opacity": 2` or
  `"killfeed_enemy_color": "orange"`) keeps the stock look for that key; the log
  says so.

**Log.** At start `codxe.log` has one line for each kill feed key that is set
(the opacity line also without the key):

```text
[codxe][IW5] kill feed opacity: 1.00 (default)
[codxe][IW5] kill feed opacity: 0.50 (codxe.json killfeed_opacity)
[codxe][IW5] kill feed opacity: stock (codxe.json killfeed_opacity)
[codxe][IW5] kill feed enemy colour: red ^1 (codxe.json killfeed_enemy_color)
[codxe][IW5] kill feed friendly colour: cyan ^5 (codxe.json killfeed_friendly_color)
[codxe][IW5] team colour enemy: #FF2020 (codxe.json team_color_enemy; cg_TeamColor_EnemyTeam, global)
[codxe][IW5] codxe.json: killfeed_enemy_color "orange" ignored, stock
```

The first time the kill feed is drawn:
`kill feed: stock window alpha <a>, drawn at <b> (window 0: kill feed and iPrintLn)`
(the game's own value, then the one used). When a team colour is written:
`team colour: cg_TeamColor_EnemyTeam set to #FF2020`, or
`team colour: <dvar> was changed by the user, left alone`. The first time the
game reads a team colour in a match:
`team colour: the game read cg_TeamColor_MyTeam, answered with the colour set (held for every read)`.
If the dvar is found back at the game's default later, once:
`team colour: <dvar> was back at the default #<RRGGBB> <n> s after it was set; set again (reads held)`.
If the game's code is
not the TU24 code the change was written for, the log says
`kill feed: <routine> at <address> is not the TU24 code (...), left stock` and
that part stays stock.

**Code.** `killfeed.cpp`. Opacity: `Item_GameMsgWindow_Paint` (`0x823084A0`)
is hooked; for window 0 the menu item's colour alpha is replaced for the call
and put back after it (a hidden item stays hidden). Kill feed colours: the
routine that picks a name's colour code for the kill feed (`0x8213A798`, called
only from `CG_Obituary`) is hooked and its answer (`^8` my team, `^9` enemy, `^7`
no team) is replaced by the code set; the hook is installed only when a colour
key is set. Team colours: the two colour dvars are written directly from the
frame, like `cx_host_smooth`, and the routine through which the game reads every
colour dvar by name (`0x8232E6D8`) is hooked: a read of `cg_TeamColor_MyTeam` or
`cg_TeamColor_EnemyTeam` gets the colour set, unless you changed the dvar. All
team colour reads go through it: the per-frame text colour update (`0x82166AE8`,
which fills the `^8` `^9` table through `0x8240D178`), overhead names
(`0x82118638`) and crosshair names (`0x82116310`). Each routine's first words are
checked before it is hooked. `modules_off.txt` can leave the whole module out (`killfeed`).

## Global Thermonuclear War

`gtnw` is added to the game's mode lists at runtime: a row with the game's own
name and description in the mode table (`mp/gametypesTable.csv`), an entry in
the match rules mode enum and one in the server's gametype list. The mode is
offered in the **Alternate game modes** menu, which CodXe IW5 extends with a
seventh slot from its own menu zone (`_codxe/games/iw5/codxe_ui.ff`).

The mode is a mod folder, with its files at their game paths. The CodXe IW5 release
zip does not carry it; it comes in the Starter Pack:

```text
_codxe/games/iw5/mods/gtnw/
    maps/mp/gametypes/gtnw.gscbin   the mode script
    maps/mp/gametypes/gtnw.gsc      its source (not read)
    mapsites.txt                    the maps the mode starts on
```

The folder is read whether or not it is the active mod or a base mod; it does
not need to be listed in `codxe.json`. Only the mode script and `mapsites.txt`
are taken from it, so the mode does not change anything else. The script is
served like a mod's `.gscbin`; a loaded mod that carries its own
`maps/mp/gametypes/gtnw.gscbin` wins. Removing the folder removes the mode's
script: the mode is then still listed, but a start in it is refused in the
lobby (see below).

For this release the old places are still read when the mod folder does not
have the file: `_codxe/games/iw5/scripts/maps/mp/gametypes/gtnw.gscbin` and
`_codxe/games/iw5/mapsites.txt`. The log then says
`read from its old place <path>; its place is now <path>`. Move the files into
`mods/gtnw/`; the old places will not be read in a later release.

Each list is changed only when the loaded copy is the TU24 one and has no
`gtnw` entry yet, and is put back when the plugin unloads.

- **The script must be served.** The game's own `gtnw` script does not start a
  match; the load hangs. So the server's gametype list gets `gtnw` only when
  `overrides` is on and `gtnw.gscbin` was read at start. Without it the mode
  is still shown, and the description in the menu gets a red line "Not
  available: its script is not loaded." Starting a match in it is refused
  before anything loads, on every map (custom maps too): a notification says
  "Global Thermonuclear War: not available" and the lobby stays as it is; pick
  another mode and start again. Private Match, System Link and Split Screen
  follow the same rule. The log says
  `gtnw left out of the server's gametype list: its script is not served (<reason>); a gtnw start is refused in the lobby`,
  and each refused start adds
  `gtnw-start map=<map> script=not served start=refused (the lobby stays; nothing loads)`.
  (*Not yet tested on a console.* Before this change such a start ran as
  Free-for-all. The refusal comes from the custom-map start hook; if the
  `custommaps` module is left out, the server still runs Free-for-all for it.)
- **The map needs a nuke site.** A map needs an entity with the targetname
  `gtnw_zone` for the nuclear strike crate. Of the stock maps, Terminal has one
  that can be played. Liberation has one too, but outside the playable area.
  The mode's description in the menu says so: the game's text is followed by a
  line "Needs a map with a nuke site (Terminal)." (in the menus only; a match
  shows the game's own objective text).
- **Any other map is refused in the lobby.** The mode's script cannot start on
  a map without a nuke site (the load would not end). Starting the mode on a
  map that `mods/gtnw/mapsites.txt` lists with `0` is refused before anything loads: a
  notification says
  "Global Thermonuclear War is not supported on this map (no nuke site)" and
  the lobby stays as it is. Private Match, System Link and Split Screen follow
  the same rule, as they do for a custom map in a mode its `map.arena` does not
  list. Other modes are not affected.
  - **`_codxe/games/iw5/mods/gtnw/mapsites.txt`** says on which maps the mode starts, one
    line per map: `<map> 1` it starts, `<map> 0` it is refused. Lines that
    start with `#` are comments. The Starter Pack's file lists every stock map:
    `mp_terminal_cls 1` and `0` for the 16 maps on the disc and the other 19
    downloadable maps. The game's own map lists cannot say this: every map in
    `mp/basemaps.arena` lists the same modes, and none lists `gtnw`.
  - **You can edit it.** Change a line to allow or refuse the mode on a map.
    CodXe IW5 never changes a line that is in the file. The file is read when the
    game starts.
  - **A map that is not listed** (a new map) starts. When the map loads, in any
    mode, CodXe IW5 reads its entities and adds a line for it at the end of the
    file: `1` when they hold a `gtnw_zone`, else `0`. If the mode was started
    on such a map and its entities have no `gtnw_zone`, the start ends with
    the game's error screen and the same text; the next start is refused in
    the lobby.
  - **Without the file** no stock map is refused in the lobby until it has
    loaded once; CodXe IW5 then writes a new file from what it reads (in
    `mods/gtnw/`, or at the old place when there is no `mods/gtnw/` folder).
    Copy the Starter Pack's file back to get the stock answers.
  - **Custom maps** in the CUSTOM MAPS row are not asked from this file: they
    start in `gtnw` only when their `map.arena` and `.modes` file list it (see
    [usermaps.md](usermaps.md)).
  - The log says
    `map entities <name>: gtnw_zone found; nuke site record: 1 (...)` (or
    `no gtnw_zone`, `0`) when a map loads while the mode is offered,
    `gtnw-start map=<map> nuke-site=<yes|no|not known> start=<refused|allowed>`
    when the mode is started from a lobby, and `gtnw refused on <name>: ...`
    when a start is ended after the map loaded.
  - At start the log says
    `nuke site record: <n> entries read from codxe:\mods\gtnw\mapsites.txt, <n> with a nuke site`
    and `gtnw nuke site check on`. If the game's code is not the code the
    check was written for, it says `gtnw nuke site check off`; the lobby still
    refuses the maps the file lists with `0`.

## Dvars

##### `cx_drawfps` _(bool)_

Draws the frame rate, minimum frame rate, worst frame time and the number of
hitches (frames over 33 ms). Off by default.

The second line shows, for the last full second and the last ten seconds, how
many frames took longer than 17.5, 20 and 25 ms (a 60 Hz frame takes 16.7 ms),
and how long the main thread waited for the server thread in `SV_WaitServer`
(`0x822D0260`; the game sleeps 1 ms at a time there until the server reaches
its target time): total per second, number of waits over 0.1 ms, the longest,
and the return address of the caller that waited longest. Its callers are a
dvar setter (`0x8232DEA0`), the command buffer, the deferred command executor
and the client's server message parser (`0x8217BEA8`, two places).

```
over 17.5/20/25ms 3/1/0 | 10s 20/8/2 | wait 12.3ms/s n4 max 9 top 8217BF3C
```

The third line splits the client frame (it shows on every console, host or
not). The first two lines time the main thread from one screen draw to the
next; that point moves inside the frame, so a frame over 17.5 ms there is not
always a late frame on the screen. This line shows what the screen gets and
where the main thread's time goes:

```
swap 60/s worst 16.9ms miss 0 10s 0 | work 9.4 max 13.1 | wait 7.2 max 11.8 | paced>17.5 2
```

| Field | Meaning |
|---|---|
| `swap n/s`, `worst`, `miss`, `10s` | swaps in the second, the longest time between two swaps, and swaps more than 20 ms after the one before (with `r_vsync` 1 a missed vertical blank) in the second and the last ten seconds. Read from the game's swap callback (`0x8240C5B8`), which keeps the time of the last eight swaps (`0x83D00170`) and counts them (`0x83CFC804`); no hook |
| `work`, `max` | average and longest main thread time per frame between leaving the frame wait and entering it again |
| `wait`, `max` | average and longest time in the frame wait (`0x8240CF78`): the main thread waits there, running worker commands meanwhile, until the render thread has at most one frame not swapped, then for what `com_maxfps` leaves (1000 / 60 = 16 ms, so with `r_vsync` the swaps, not `com_maxfps`, hold it back) and for the game's late-start delay (`cx_frame_nodelay`) |
| `paced>17.5` | main thread frames, timed from one exit of the frame wait to the next, over 17.5 ms |

A frame longer than 40 ms between two draws is logged with its parts, at most
four times in ten seconds: `long frame <ms> ms between two draws: Com_EventLoop
<ms>, frame wait <ms>, screen draw (cgame and UI) <ms>, CodXe <ms>, rest of the
main thread <ms>; <n> swap(s), longest <ms> ms` (`Com_EventLoop` is
`0x822A1A98`; the screen draw is `SCR_DrawScreenField`, which draws the cgame
frame and the UI). Every ten seconds: `client split 10s: <n> swaps, longest
<ms> ms, over 20 ms <n>, status word step <n>-<n>; main thread <n> paced frames,
over 17.5/20/25 ms <n>/<n>/<n>, longest <ms> ms; work avg <ms> ms, longest <ms>;
wait avg <ms> ms, longest <ms>; longest Com_EventLoop <ms> ms, screen draw <ms>
ms, CodXe <ms> ms; frames over 40 ms between draws <n>`. The status word step is
the change, from one swap to the next, of the swap status word the callback
keeps (`+0x10`, ring at `0x83D001B0`); what that word counts is not known yet.

On the console that hosts the match four more lines show the server's side,
from the last full second. The game runs the server in its own thread, 20
frames a second: a turn of that thread that takes longer than 50 ms puts the
server behind, and players see it as rubber-banding while the frame rate stays
high.

```
SV 20/s | turn 31.4ms | worst 74ms | late 3 | 10s worst 81ms late 22
game 27.9ms max 69 | script 21.3ms max 58 | traces 240 6.1ms | bots 17/18
snap gap 12-131ms | clock behind 95ms max 140 | 10s gap max 160ms behind max 180
pings 0.3ms max 1 | bot thinks 4.1ms max 9 | send 8.2ms max 15
```

| Field | Meaning |
|---|---|
| `SV n/s` | game frames run in the second (20 when the server keeps up) |
| `turn`, `worst`, `late` | average and longest turn of the server thread (packets, game frame, snapshots) and the number of turns over 50 ms, from the game's own counters, in whole milliseconds |
| `10s worst`, `10s late` | the same over the last full ten seconds |
| `game`, `max` | average and longest time inside the game frame (entities, players, due script threads) |
| `script`, `max` | average and longest time inside the script machine per server frame |
| `traces` | script trace calls per frame (`bullettrace`, `bullettracepassed`, `sighttracepassed`, `physicstrace`, `playerphysicstrace`) and their time per frame; counted only while `cx_drawfps` is on |
| `bots n/m`, `drop n` | bots and all clients on the server; `drop n` (only when not 0): slots of dropped or kicked clients not freed yet. The game frees one `sv_zombietime` (2 s) after the drop |
| `snap gap` | shortest and longest real time between two game frames, which is when snapshots go out; a client expects one every 50 ms |
| `clock behind` | how far the server's game time is behind real time, counted from the first frame of the map (now, and the most in the second). A healthy server stays within one frame; when it grows and shrinks, clients are set back in time (the match timer steps backwards). The client's own clock is not read |
| `10s gap max`, `behind max` | the same over the last full ten seconds |
| `pings`, `bot thinks`, `send` | the rest of the server turn, outside the game frame, average per frame and longest: `SV_CalcPings` (`0x822CE380`), `SV_UpdateBots` (`0x822CF150`, a think for every test client) and the send phase (`0x822CEBF0`: `SV_CheckTimeouts` and `SV_SendClientMessages`, which builds and sends every client's snapshot) |

While the overlay is on, `codxe.log` gets one line every ten seconds:
`server 10s: <n> frames, clients <n> (bots <n>); turn avg <ms>, worst <ms>,
late(>50ms) <n> of <n>; game frame avg <ms>, worst <ms>; script avg <ms>,
worst <ms>, <n> runs/frame; traces <n>/frame (most <n>), <ms>/frame; snapshot gap <ms>
to <ms>; clock behind <ms>, most <ms>; dropped slots not freed <n>; outside the
game frame: pings avg <ms>, worst <ms>, bot thinks avg <ms>, worst <ms>, send avg
<ms>, worst <ms>`, and one client line: `client 10s: <n> frames, over 17.5 ms <n>,
over 20 ms <n>, over 25 ms <n>, worst <ms>; main thread waited for the server <ms>
in <n> waits (<n> calls), longest <ms>, most from <address> (<ms> in <n> waits)`.
After ten seconds in which bots joined (`addtestclient`), one more line gives
the longest of each part of a join: `bot joins 10s: <n>, longest parts: connect
<ms>, game state <ms>, enter world <ms>` (the connect includes the game's
connect scripts; the game state is built and sent as for a player). With the
overlay off the line is written only for ten seconds that had a turn or a game
frame over 50 ms, and ends with `(traces not counted)`. At start the log says
`server numbers on: ...`, or `server numbers off: unexpected code ...` when the
game's code is not the code the two hooks were written for.

##### `cx_bot_free_slots` _(bool)_

On by default. A kicked test client's slot is freed `sv_zombietime` (2 s) after
the kick, as for a player who leaves. CodXe IW5 keeps a bot's last packet time
current every server frame (a bot sends no packets); before this switch it did
so for kicked bots too, so their slots were never freed: kicked bots stayed in
the overlay's count and new bots found no free slot. `0` brings that back, for
diagnosis only.

##### `cx_bot_nosnap` _(bool)_

On by default. The server builds, writes and sends no snapshots for test
clients (bots). A bot sends nothing back and its packets go nowhere, so the
work was spent for nothing; with 17 bots it is most of the send phase of every
server turn (`send` on the overlay). Before the send phase each connected bot's
next snapshot time is set one second ahead. Killcams are not affected: the
archive they replay from is written once per frame for all clients, and the
player watching is not a bot. A bot's server commands are acknowledged by
CodXe IW5's think hook, not by snapshots. `0` sends them again as stock, for
diagnosis. It works only while `cx_hook_send` is on.

##### `cx_host_smooth` _(bool)_

On by default. On the console that hosts a match, at each map start or
restart, these dvars get CodXe IW5's value when they still have their default:

| Dvar | Default | CodXe IW5 |
|---|---|---|
| `sv_local_client_snapshot_msec` | 100 | 50: the host's own client gets a snapshot every server frame, not every second one |
| `cl_timeBufferSize` | 4 | 8 |
| `cl_minErrorTime` | 300 | 1000 |
| `cl_penaltyTimeBookend` | 100 | 0 |

A dvar the user changed is left alone. The values are written into the dvars
directly, not with the `set` command: the game's setter stops the server thread
before it changes a server dvar, and at a map start, while the server thread
was still spawning the map, that froze the client at "Awaiting challenge". When this console stops hosting (it
joins another host) or the switch goes off, a dvar that still holds CodXe IW5's
value gets its default back. The log says `host smoothness (cx_host_smooth):
<n> dvar(s) set, <n> changed by the user left alone`.

**Known limit (performance).** Measured on the console hosting a Private
Match with 17 bots: 60 fps on average, with single frames of 20 to 30 ms.
Split screen was not measured.

##### `cx_hook_clientframe` _(bool)_

On by default. Puts in the two hooks behind the third overlay line's `work`,
`wait` and `paced` numbers and the long frame parts: the frame wait
(`0x8240CF78`) and `Com_EventLoop` (`0x822A1A98`). Both run on the main thread
only and are put in or taken out by it at once, at most eight changes per
launch. The swap numbers need no hook and still show with it off.

##### `cx_frame_nodelay` _(bool)_

On by default. In the frame wait (`0x8240CF78`), after the render thread has
room for a frame, the game can hold the main thread longer: while a frame is
still waiting for its swap it takes how long the render thread last waited for
the swap before it (`0x8243FA18`, the device's swap status), at most 12 ms, less
what the main thread already waited, and delays the main thread by that. That
times the main thread to hand its frame over just as the swap happens, in whole
milliseconds, so any frame whose work runs longer than the one before leaves the
render thread less than a full frame before the next vertical blank. CodXe IW5 makes
the branch that skips the delay (`0x8240D034`, `beq` to `b`) unconditional: the
main thread is then held only by the render thread (at most one frame not
swapped) and by `com_maxfps`, and hands its frame over up to a frame early.
Input latency grows by up to the delay (12 ms at most). `0` puts the game's
branch back at once. The log says `frame pacing (cx_frame_nodelay): the frame
wait's late-start delay off` or `back (stock)`, or `off: unexpected code`.

##### `cx_quiet_debuglink` _(bool)_

On by default. The periodic numbers (the ten-second `server`, `scripts`,
`bot joins`, `client` and `client split` lines and the `long frame` lines) go to
`codxe.log` only. Printed on the debug link they cost the game a 60-90 ms frame
each time while a debugger listened: on the console (Seatown, 0 to 17
bots) every swap of 50-90 ms came 70-90 ms after a burst of these lines, every
ten seconds, at the pace of the client and server windows. The other CodXe IW5
lines still go to both. `0` prints the periodic numbers on the debug link too.

##### `cx_asset_pools` _(bool)_, `cx_asset_pools_scale` _(float)_

On by default, scale 1.5 (1 to 4). At the first menu frame of a launch, before
CodXe IW5 loads any zone of its own, the scriptfile, rawfile, stringtable,
localize, fx and techset pools get `stock x (scale - 1)` extra entries from one
block of the title's memory, put on each pool's free list. The game reaches
these entries only through the free list (plain pop and push handlers, checked
word for word; no instruction refers to their arrays but the pool table), so
the entries outside the image work as stock ones. Pools are served in that
order while the title keeps 96 free pages; a pool that does not fit keeps its
size and the log says so. The material (4704), image (4288), xmodel (2208) and
pixelshader (6144) pools keep their sizes: the game turns their entries into
indices into the static array (material: `0x821F07F8`, 29 callers, and fixed
4704-entry tables in the renderer), so an entry outside it would index past
those tables. The log says `<pool> pool <stock> -> <new> entries` for each pool
and, at the frontend after CodXe IW5's zones, at each map load start and when the
map has loaded, the use of the material pool and of the grown pools
(`AssetPools ... material <used>/<limit> (<n> free)`). Both are read once per
launch. `0` keeps every pool at its stock size.

##### `cx_preview_unload` _(bool)_

On by default. The custom-map preview zones (`<map>_preview.ff`, three
materials and images each) are loaded with class 2, the class of `ui_mp`,
instead of class 1. Every load call whose free mask holds class 2 frees them
with `ui_mp`: the map load (`0x821F3FE0`, mask 6) and the party starts (mask 2).
A match then carries none of their materials, images or zone memory; with 16
maps that is 48 materials and about 4.8 MB. The mods' zones and `codxe_ui` keep
class 1 and stay loaded. Back in the frontend, when the loaded-zone list
(`0x82986394`, `0x82CA7A34`, names at `0x82C23E24`) no longer holds the preview
zones, CodXe IW5 drops the catalog's preview materials, loads the preview zones
again (eight a frame, as at the first frontend) and resolves the materials by
name again; until then the lobby shows no image for a catalog map and the
CUSTOM MAPS row is not offered. The log says `preview zones: class 2 (...)`,
`zone list changed: catalog previews dropped, preview zones freed with the
frontend zones are loaded again` and `catalog previews resolved again`. The
choice is made once per launch, at the first preview load. `0` keeps them for
the whole launch, as before.

##### `cx_material_planner` _(bool)_

On by default. CodXe IW5 keeps a material budget per map, so a map and mod
combination that does not fit is refused in the lobby with a message, such as
`Resistance + mods need 4731 of 4704 materials`, instead of the game's
`Exceeded limit of 4704 'material' assets` during the load. Two limits count:
the material pool (4704 entries, of which the game can fill 4703) and the
renderer's material sort, which gives each material that is not a 2D one a
12-bit index (4095 at most, `Exceeded limit of 4095 sorted materials`).

- When a map has loaded, its pool use (the highest seen while it loaded), its
  sorted use and the materials of CodXe IW5's own zones at that time are written
  to `_codxe/games/iw5/state/materials.txt`, with each zone's cost. Delete the
  file to forget what was learned.
- At a start (Private Match, System Link, Split Screen), the map's recorded
  use is taken, CodXe IW5's zone cost then is replaced by this launch's, and the
  start is refused when the pool would pass 4703 or the sort 4095. Materials
  a mod adds are counted as sorted ones. A map that has not loaded with the
  planner yet starts; the log says that no prediction was made.
- A map that starts without the lobby (the next map of a rotation) is not
  refused; when it is over the budget, the `map load start` line says so.

Log lines (`[MaterialPlanner]`):

- `zone <name>: <n> material(s) (pool <before> -> <after>)` for each mod's
  `mod.ff` (named after its folder), `codxe_ui`, and, with
  `cx_preview_unload 0`, the preview zones. These are what CodXe IW5 adds to
  every match.
- `map loaded <map>: pool <used>/4704 (<free> free, highest while loading
  <n>); sort counters: below key 54 <a>, key 54 <b>, total <c>; sorted use
  <s>/4095; CodXe zones <z>`. `<free>` is the headroom left in that match.
  `<a>` counts the 3D materials, `<b>` the 2D (menu and HUD) materials, and
  `<c>` all of them. The sorted use is `<c>` when some material sorts after
  the 2D ones, else `<a>`.
- `<map>: predicted pool <p> of 4704, sorted <s> of 4095 (...): fits` (or
  `over the budget`) at each start of a recorded map, and
  `<map>: not seen yet, no prediction` for a map not in the record.

`0` turns the planner off: nothing is recorded and no start is refused.

##### `cx_server_core` _(bool)_

On by default. TU24 runs the server thread on hardware thread 5, which shares
core 2 with the renderer's third worker thread (hardware thread 4). On the
console that hosts a match, at each map start or restart, `r_smp_worker_thread2`
is set to 0 when it still has its default (1); a value the user changed is left
alone. The renderer applies it on its next frame (`0x82437E00` checks the
modified flag of the three `r_smp_worker_thread` dvars once a frame, lets the
worker commands finish and suspends or resumes that worker), so CodXe IW5 writes the
value and the modified flag directly, without the setter. When this console stops
hosting or the switch goes off, the dvar gets 1 back if it still holds 0. The log
says `server core (cx_server_core): r_smp_worker_thread2 0 while this console
hosts` and `... back to 1`. On the console (17 bots, Seatown) this took the
server turn from 41-57 ms to 36-42 ms and the ten-second late count from 22-93
to 4-14, with the client frame rate unchanged.

##### `cx_hook_waitserver`, `cx_hook_botthinks`, `cx_hook_send` _(bool)_

On by default. Each puts in one of the hooks behind the overlay's numbers:
`SV_WaitServer` (`0x822D0260`, the main thread wait), `SV_UpdateBots`
(`0x822CF150`, `bot thinks`) and the send phase (`0x822CEBF0`, `send`; it also
carries `cx_bot_nosnap`, which does nothing while it is off). A change is
applied while no match runs on this console (in the lobby or the menus); one
made during a match applies after it. The log says `hook <name> (<address>):
on`, `off by its dvar` or `off: unexpected code` at start and `hook <name> ...
installed|removed by its dvar` at a change, at most eight changes per launch.
For finding a fault by switching one hook at a time.

##### `cx_drawfps_scripts` _(bool)_

With `cx_drawfps` on, on the console that hosts the match: names the script
functions that take the script time. Off by default; nothing is measured while
it or `cx_drawfps` is off.

Every ten seconds `codxe.log` gets three lines (numbers invented):

```
scripts 200 frames: script 30.1 ms/frame, of it 29.8 ms in threads by the function they resumed in (ms/frame, runs/frame): maps/mp/bots/_bot_internal::_id_62D9 #41 6.20 17.0; ...
scripts 200 frames: 21450 calls/frame (0 not counted), most called (calls/frame): maps/mp/bots/_bot_internal::bot_lookat #96 17.0; ...
scripts: 5321 functions in 233 script files known (0 not noted)
```

- The first line takes each run of a script thread (a start, or a resume after
  `wait`, `waittill` or `waittillframeend`) and credits its time to the
  function it resumed in, which for a looping thread is the function with the
  loop; time spent in the functions it calls counts with it. A thread woken
  by a `notify` inside another thread's run is credited on its own. The ten
  largest, with milliseconds and runs per server frame.
- The second line counts script calls (plain, method, `thread`, through a
  function value) by the function entered, the ten most called per frame.
- Names are `<script file>::<function> #<n>`. A function whose name the script
  keeps as a number is shown as `_id_XXXX` (as the gsc-tool listings show it);
  `#<n>` is its place in the file counted from 0, the order of the functions in
  a listing of that file.

Cost while on: two counter reads per script run and a table entry per script
call, included in the `script` numbers of the overlay. At start the log says
`script profile ready` or `script profile off: unexpected code`.

##### `bg_rocketJump` _(bool)_

Enables CoD4-style rocket jumps. Off by default.

##### `bg_rocketJumpScale` _(float)_

Controls the pushback scale applied by rocket jumps. Default 64.

## Console commands

##### `imagedump <name> [name...]`

Writes loaded images as DDS files; see the [mod folder](#mod-folder).

## GSC functions

##### `addtestclient([string <name>])`

Adds a bot client and returns its entity. The retail function is empty.

##### `openfile(string <path>, string <mode>)`

Opens a file in the active mod folder
(`_codxe/games/iw5/mods/<active mod>/<path>`); keep such files under
`scriptdata/`, which the [mod folder](#mod-folder) scan leaves alone.
With [base mods](#base-mods) the file is looked up in the active mod's folder
first and then in each base mod's. A file no mod has is made in the folder of
the mod whose script called `openfile` (see [base mods](#base-mods)).
`<mode>` is `"read"`, `"write"` or `"append"`; writing creates missing
directories. Returns a handle, or 0 when the file cannot be opened, the mode is
invalid or all 8 handles are in use. Files still open are closed when the script
VM restarts.

##### `closefile(int <handle>)`

Closes the file. Returns 1 on success, 0 for an invalid handle.

##### `fprintln(int <handle>, string <text>)`

Writes the text and a newline. Returns 1 on success, 0 otherwise.

##### `freadln(int <handle>)`

Returns the next line without its line break (at most 4095 characters), or
`undefined` at the end of the file or for an invalid handle.

##### `cmdexec(string <command>)`

Queues the text on the console command buffer, as if it had been typed at the
console; it runs when the game next executes the buffer (the same or the next
frame), not before the function returns. Any script thread may call it. Returns
1, or 0 for an empty text or one longer than 1022 characters (logged).

##### `replacefunc(function <old>, function <new>)`

From the call on, every script call of `<old>` runs `<new>` instead: plain
calls, method calls, threads and calls through a function value, from every
script, including scripts loaded before. `<new>` gets the same `self` and the
same parameters, and its return value goes to the caller. Returns 1, or 0 when
the replacement is refused (the log says why).

- It lasts for the rest of the map. The replacements are undone when the game
  shuts the map's scripts down (map end, `fast_restart`, round switch), so call
  `replacefunc` from `main()` or `init()`, which run again each time.
- Threads already running inside `<old>` finish there; only new calls change.
- Replacing `<old>` a second time changes what runs instead. At most 64
  functions can be replaced at a time.
- `<new>` cannot call `<old>`: that call is redirected as well, so `<new>`
  would call itself. Copy what is needed from `<old>` into `<new>`.
- Only one step is followed: if `<new>` has itself been replaced, calls of
  `<old>` still run `<new>`.
- Functions the game starts itself are not redirected at that start: the game
  mode's `main`, the `CodeCallback_` functions of the callback script and the
  `main()` and `init()` of a [new script](#new-scripts). Replace what they call.
- No bytecode is changed. While at least one replacement is active, the place
  in the game's script machine that every script call passes is patched; it is
  put back when the replacements are undone, and a session that never calls
  `replacefunc` runs the game's own code throughout. Loaded pack weapons use
  the same place for the class weapon checks ([Weapon
  packs](#weapon-packs-test-feature)); it then stays patched until teardown.

##### Compiling `cmdexec` and `replacefunc`

The game finds its script functions by number, and gsc-tool has no names for
these two. They take the numbers of two file functions the retail game leaves
empty, so write them in a script by number or by gsc-tool's name for that
number:

| Function | Number | In a script |
|---|---|---|
| `cmdexec` | `0x9C` | `_func_09C( command )` or `fprintfields( command )` |
| `replacefunc` | `0x9E` | `_func_09E( old, new )` or `fgetarg( old, new )` |

A script ported from another client keeps its own calls with two wrappers of
those names in the same file (or in a script it includes):

```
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

Player methods are reached through `getviewmodel`: the first argument names the
method and the remaining arguments are the method's own, for example
`self getviewmodel("botaction", "+fire")`.

##### `setclientflags(int <flags>)` / `getclientflags()`

Sets or returns the client flags.

##### `setentityflags(int <flags>)` / `getentityflags()`

Sets or returns the entity flags, for flag-based behavior such as god mode.

##### `disablebrushcollisionatorigin()`

Removes player clip from the brushes that contain a point just below the
entity's origin.

##### Bot control

Methods for a bot client (see `addtestclient`); an entity that is not a client
raises a script error.

- `botaction(string <action>)`: `"+<action>"` presses and `"-<action>"` releases
  a button. Actions: `gostand`, `gocrouch`, `goprone`, `fire`, `attack`,
  `melee`, `frag`, `smoke`, `reload`, `sprint`, `leanleft`, `leanright`, `ads`,
  `speed_throw`, `holdbreath`, `usereload`, `activate`, `use`.
- `botstop()`: stops scripted control of the bot.
- `botmovement(int <forward>, int <right>)`: movement axes.
- `botangles(float <pitch>, float <yaw>, float <roll>)`: view angles.
- `botmeleeparams(int <entity>, float <distance>)`: the melee charge target.
- `botremoteangles(float <pitch>, float <yaw>)`: view angles while the bot
  controls a remote device.

The methods below do work for Bot Warfare in native code that its scripts
otherwise do with several script calls per bot and frame. A wrong number of
arguments raises a script error.

- `botnative()`: returns the version of these methods, `2` in this release
  (`1`: `botcandidates` and `botlookat`; `2`: also `botcansee`). A plugin
  without them passes the call on to the stock `getviewmodel`, which returns a
  string, so a script checks for a number before it uses the others.
- `botcandidates(float <fov>)`: returns an array of the other players that are
  in use, playing and alive and whose origin is inside the bot's view cone, in
  client number order. A player is inside when the dot product of the bot's
  view direction and the normalised direction from the bot's origin to the
  player's origin is at least `fov` (Bot Warfare's `getconedot` test). Team,
  smoke, distance and visibility tests stay in the script.
- `botcansee(vector <eye>, int <entnum>, string <tag> [, string <tag> ...])`:
  returns `1` when any of the tags of entity `entnum` can be seen from `eye`,
  else `0`. The tags are tried in order, and the first one seen ends the
  search. For each tag: its world position (a missing tag counts as not
  seen), a sight trace from `eye`, then a bullet trace; the tag is seen when
  the bullet trace reaches it or hits glass. An entity number that is out of
  range or not in use returns `0`.
- `botlookat(vector <target>, float <time>, vector <eye> [, vector
  <target_velocity>])`: turns the bot's view toward `target` in
  `int(time * 20)` equal steps (at least one), one per server frame: the
  first at once, the others after the bot's next thinks. `eye` is the point
  the bot looks from. With `target_velocity`, `eye` is moved ahead by the
  bot's own velocity and `target` by `target_velocity` over the time of the
  remaining steps. A later `botangles` or `botlookat` ends the remaining
  steps. The third person camera offset is not applied.

## Log file

Each launch writes `_codxe/games/iw5/codxe.log`: the CodXe IW5 version, the active
mod, what the mod folder, images folder and usermaps catalog loaded or refused
and why, the custom maps menu and map loads. The previous launch is kept as
`codxe.prev.log`; when that launch did not exit cleanly (a freeze or a crash),
the new log's first lines say so and quote its last line. When reporting a
problem, send both files.

The log holds no gamertag, XUID, console ID or network address. It is written
by a low-priority thread, never from the game's own threads, and is limited to
2 MB per launch; past 512 KB the periodic developer-tool lines (`[DevTools]`) are
left out, so the map, planner and warning lines of a long session still reach the
file. With the diagnostics switch on it also carries the menu's
step traces (level `D`).

Debug-link output (the lines a debugger or a debug-output viewer shows) is
printed by a CodXe IW5 thread of its own, slightly after the game produced it, so
another plugin that hooks debug output cannot stall the game.

Each line is `seconds level [module] text`, with level `E` error, `W` warning,
`I` info or `D` detail.

### Title exit and relaunch without a reboot

The state reset described here is new in this release. It was tested on the
console with the release build: three relaunches without a reboot and one exit
from the middle of a match; the state was reset every time and never kept.
After a freeze, still reboot the console before starting MW3 again.

CodXe IW5 stays loaded when MW3 exits to Aurora, so a relaunch builds every module
again inside the same plugin. At the title's exit the custom maps menu takes
its entries out of the game and puts its state back to the start-up contents.
The game's threads are stopped wherever they are at that moment, often inside
a routine the menu wraps (the whole per-frame routine, a fastfile open); such a
thread never leaves, so the teardown stops waiting once the threads inside have
not moved for 1 s and resets the state then. Lines: `teardown step=state-reset
reason=quiet|threads-stopped inside=<n> waited-ms=<ms>`, and at the next start
`launch state: fresh` (CodXe loaded for this title), `reset by the last
teardown (...)` or `reset now (...)`. `teardown step=state-kept
reason=thread-running` means a thread inside still ran after 3 s (the state is
then reset at the next start). Earlier builds kept the state after every
exit from the middle of a frame (`state-kept reason=thread-inside`).
`[Memory] module launch <n>; last teardown ended at system <x>, title <y> (now
<z>)` gives the free pages per launch, so a relaunch that starts with fewer
system pages than the last teardown left shows in one line.

**Known limit.** Starting MW3 again without a reboot leaves less system memory:
about 80 fewer system pages (about 240 at the main menu instead of about 330,
the `low` verdict of the [Xbox Live check](#memory)). Xbox Live sign-in normally still works; if it
fails, reboot the console and start MW3 again.

## Known limits

The README lists the main limits; this is the full list.

- **At most 16 custom maps are listed.** Each listed map keeps its preview zone loaded, and the game holds only about
  32 zones. Further map folders are not listed. Map folder names are `mp_` names of at most 31 characters.
- **A match holds at most 4704 materials** (the game's own limit), and the largest stock maps use nearly all of them.
  On those maps mods can add only a few dozen materials. The material planner refuses a lobby start that would go over
  the limit; a start that skips the lobby (a map rotation or a map vote) can still hit the game's error.
- New scripts in `mod.ff` share 64 scripts and 384 KB of script memory across all loaded mods. Loose `.gscbin`
  scripts that are longer than the stock script, or that no zone carries, are placed in script memory and must leave
  256 KB of it free; at most 64 loose scripts per launch. Longer and added loose scripts are *not yet tested on a
  console*.
- The other games CoD Xe supports are built from the same source but **were not tested on a console for this
  release**. Please report a problem in another game here, not upstream.
- Xenia Canary was not tested for this release.
- Single player and Spec Ops are not supported for Modern Warfare 3.
- **Weapon packs** (`weapons/`) load only when `weapons_on` in `codxe.json` names them. See
  [Weapon packs](#weapon-packs-test-feature).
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
- Camo sets (`camos/`) are a test feature: documented in [Camos](#camos), not fully tested on a console for
  this release.
- **Killstreak icons on the host.** After you change your killstreaks, or play a default class (for example the LMG
  class with Counter-UAV, Recon Drone and Remote Turret), the d-pad pictures of the console that hosts can still show
  other streaks (for example Care Package and Reaper). The server sends a player's d-pad data only where its own copy
  changed, so a copy on the host that differs from the server's is not corrected. The streaks you earn are the ones
  your class has. A fix is in and not yet tested on a console (CX-148): once a second the server sends the killstreak
  part of each player's data again, and `codxe.log` has one `[IW5][Stats] killstreak pictures:` line per map.
- **Killstreak tables.** The class script lists a class's streaks by kill cost, so two streaks with the same cost in
  one class keep only one of them. In a replaced killstreak table, give every streak its own kill cost.
- **Install a new `codxe.xex`, then reboot.** CodXe IW5 stays loaded when MW3 exits to Aurora, so a new plugin file is
  used only after a reboot.
- **Starting MW3 again without a reboot** leaves about 80 fewer system pages (about 240 at the main menu instead of
  about 330). Xbox Live sign-in normally still works; if it fails, reboot the console.
- **Performance:** hosting a Private Match with 17 bots runs at 60 fps on average, with single frames of 20 to 30 ms
  (during loads, menus and bot joins up to several hundred ms). Replaced player animations in a mod (12 bots playing
  them) add no measurable frame time. Split screen was not measured.
- Gold and other shiny camos look flat in the two Starter Pack test rooms (stock maps are fine).
- **Other consoles.** Custom maps and mods with new assets were tested on one console only. For System Link or a
  private match with other consoles, every console needs CodXe IW5 and the same maps and mods; this was not tested
  for this release. Nothing is downloaded from the host.
- After a freeze or a crash, reboot the console before starting MW3 again. See
  [Xbox Live and recovery](install.md#xbox-live-and-recovery).

## Development

##### Diagnostics switch

Raw word and step traces of the custom maps menu are printed to the debug
output only when `_codxe/games/iw5/diagnostics.txt` exists (any content). The
file is checked once when the plugin starts. Refusals, errors, the load summary
and one-line status messages are always printed.

##### `modules_off.txt`

`_codxe/games/iw5/modules_off.txt` lists modules to leave out of the next
launch, one per line or separated by spaces: `events`, `branding`, `patches`,
`pm`, `killfeed`, `gsc`, `bots`, `usermaps`, `overrides`, `newscripts`, `offlineunlock`, `custommaps`. It is for bisecting
a problem; a missing file leaves everything on.

##### Command mailbox

A 1024-byte block in the plugin image lets a PC run console commands over the
debug link without controller input:

```text
offset  size  field
0       4     magic "CXMB" (43 58 4D 42)
4       4     seq: increased by the plugin after each command
8       4     ready: set to 1 by the PC after writing text, cleared by the plugin
12      1012  text: the command, NUL-terminated
```

Find the block by its magic word in the image or by the address printed to
the debug output at start, write the text, then set `ready` to 1 last. On the
next frame the text is queued on the console command buffer (a newline is added
when missing) and `seq` is increased.
