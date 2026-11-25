# CoD Xe IW5: Call of Duty: Modern Warfare 3

IW5 support targets multiplayer on **TU24**.

Supported features include:

- Custom maps from `usermaps` folders, listed in a **CUSTOM MAPS** row of the map lists.
- Mods: rawfile, string table, image, script and fastfile overrides from a mod folder.
- CoD Xe menu texts and look in the Xbox Live menu.
- Global Thermonuclear War (`gtnw`) as a selectable mode.
- Bot control and file access from GSC.
- CoD4-style rocket jumps.
- Development tools: frame-time overlay, command mailbox, diagnostics switch.

## Installation / folder layout

See [install.md](install.md) for setup. CoD Xe keeps its IW5 data in `_codxe/games/iw5/`:

```text
_codxe/games/iw5/
    codxe.json          options (copy of codxe.example.json)
    mods/               mod folders
    usermaps/           custom maps, one folder per map
    images/             DDS image replacements
    modules_off.txt     optional, modules to leave out
    diagnostics.txt     optional, enables diagnostic traces
```

## Custom maps

Map fastfiles in `_codxe/games/iw5/usermaps/<map>/` replace stock maps or add
new ones, and new maps appear in a **CUSTOM MAPS** row of the Private Match,
System Link and Split Screen map lists. The package layout, `map.arena` keys,
game modes and preview images are described in
[usermaps.md](usermaps.md#iw5-multiplayer).

When at least one custom map is listed, the Private Match row's description
reads "Host a private match" and, on the next line, "with <n> custom maps!"
(n is the number of maps listed on that console); otherwise it keeps the game's
text.

A load summary notification, `Custom Maps: <n> | Mod: <active mod> | Custom Files: <n>`
(the `Mod:` part only when a mod is active, followed by the number of launch
warnings when there are any), is posted once per launch when any count is above
zero. It waits until the menu is quiet: at least 10 seconds after the first
menu frame, the same menu for 3 seconds, no system dialog open and no system or
Live notification in the last 5 seconds. Maps are the usermaps directories that
hold their main fastfile; files are the usermap fastfiles plus the files in the
active mod folder.

Map folder names are at most 31 characters; a longer one is not listed and a
notice names it.

## Menu texts and look

With CoD Xe running, the Xbox Live menu shows CoD Xe texts in place of the online promotion:

- the side panel under the NAT type reads "Welcome to CoD Xe" and "codxenon.dev" (the `motd`
  value is set back whenever the online code writes it);
- the footer ticker shows CoD Xe entries only, in the six entry slots of the
  stock feed and one at a time as the stock entries are: the build, the active
  mod (names longer than 20 characters end in "...") and the number of custom
  maps, and a few CoD Xe credits.

Every frontend menu is recoloured from the first menu frame: the drifting
cloud layer is dark green, the selection bar teal, the button-list dividers
black and the ticker strip transparent. The CoD Xe menu background comes from
the [images folder](#images-folder).

## Mod folder

The active mod (`active_mod` in `_codxe/games/iw5/codxe.json`) is read once when the game
starts:

```text
_codxe/games/iw5/mods/my_mod/
    default_systemlink.cfg      a rawfile at its game path
    mp/gametypestable.csv       a string table at its game path
    images/preview_mp_dome.dds  replaces a loaded image
    mod.ff                      an override zone
    imagedump.txt               image names for the imagedump command
```

- **Rawfiles and string tables.** Any file is written over the loaded rawfile
  of the same path once that asset is loaded; `.csv` files replace string
  tables (comma-separated, no quoting). They take effect for code that reads
  the asset after the replacement, so a file that is read when its zone loads
  may need the zone to load again.
- **Timing.** Overrides are written a few frames after the menu comes up.
  A rawfile the game reads before that (for example the `viewsensitivity_*.cfg`
  files, executed when the signed-in profile is applied) keeps its stock
  contents for that read; one read later (such as `default_systemlink.cfg`,
  executed when System Link is opened) sees the override.
- **An override replaces the whole asset.** The loaded asset of that name is
  replaced by the file as it is, on every install that runs the mod. Assets
  whose contents differ between installs must not be overridden whole: the
  map lists (`mp/basemaps.arena` and the arena files of DLC packs) differ with
  the DLC a player owns, and a copy of one install's file hides the others'
  DLC maps (they open the store prompt instead). The same applies to string
  tables that DLC packs extend.
- **Images.** `images/<name>.dds` replaces the pixels of the loaded image
  `<name>`. The file must be a legacy DDS (no DX10 header) with the same width,
  height and format as the loaded image: DXT1, DXT3, DXT5, ATI2 (DXN) or
  A8R8G8B8, levels in order. Levels inside the image's packed mip tail are
  kept. A mismatch is refused and written to the debug output.
- **`imagedump <name> [name...]`.** The console command writes each named
  loaded image to `_codxe/games/iw5/dump/images/<name>.dds` in exactly the
  layout above, so a dumped file is the template for a replacement. Without
  arguments it dumps the images listed in the active mod's `imagedump.txt`
  (one name per line). Names are 1 to 63 characters of letters, digits and
  `_ ~ $ - . ,`.
- **`mod.ff`.** An ordinary fastfile built with OpenAssetTools, loaded once at
  the menu, admitted without a signature like usermap fastfiles.
- `<script name>.gscbin` (a gsc-tool binary for the Xbox 360) replaces the
  script of that name. The custom maps build hands it to the game when a zone
  registers that script, so it replaces scripts the game's zones carry; a
  script name no zone carries is not added. Files that are not a gsc-tool
  binary are refused and written to the debug output.
  - The game keeps script code in a fixed memory region, so the mod's bytecode
    is copied over the zone script's own bytecode.
  - It may not be longer than the script it replaces. A longer one is refused
    (`script <name> refused: the mod's bytecode is ... bytes`). Strings and
    other buffer data may grow.

The menu's asset lookup is not hooked; overrides are written into the loaded
assets in place, a little after they load.

## Images folder

`_codxe/games/iw5/images/<name>.dds` replaces the loaded image `<name>` with or
without an active mod; this is how CoD Xe ships its own menu background (for
example `background_image`, `background_image_blur_less`, `menu_cloud_overlay`
and `bg_blur_fogscroll` of `ui_mp`). The files follow the rules of the mod
folder's `images/` files (same width, height and format as the loaded image)
and are read when the game starts. They are written from the first frontend
frame, before custom maps are ready. An image the active mod's `images/` folder
also carries is taken from the mod. The images folder, the mod folder and the
maps together hold at most 32 replacement images.

## Global Thermonuclear War

`gtnw` is added to the game's mode lists at runtime: a row with the game's own
name and description in the mode table (`mp/gametypesTable.csv`), an entry in
the match rules mode enum and one in the server's gametype list. The mode is
offered in the **Alternate game modes** menu, which CoD Xe extends with a
seventh slot from its own menu zone (`_codxe/games/iw5/codxe_ui.ff`). The mode
script is `_codxe/games/iw5/scripts/maps/mp/gametypes/gtnw.gscbin`; it is read
whether or not a mod is active and served like a mod's `.gscbin`. A map needs
an entity with the targetname `gtnw_zone` for the nuclear strike crate.

Each list is changed only when the loaded copy is the TU24 one and has no
`gtnw` entry yet, and is put back when the plugin unloads.

## Dvars

##### `cx_drawfps` _(bool)_

Draws the frame rate, minimum frame rate, worst frame time and the number of
hitches (frames over 33 ms). Off by default.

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

Opens a file in the active mod folder (`_codxe/mods/<active mod>/<path>`).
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

## Log file

Each launch writes `_codxe/games/iw5/codxe.log`: the CodXe version, the active
mod, what the mod folder, images folder and usermaps catalog loaded or refused
and why, the custom maps menu and map loads. The previous launch is kept as
`codxe.prev.log`; when that launch did not exit cleanly (a freeze or a crash),
the new log's first lines say so and quote its last line. When reporting a
problem, send both files.

The log holds no gamertag, XUID, console ID or network address. It is written
by a low-priority thread, never from the game's own threads, and is limited to
256 KB per launch. With the diagnostics switch on it also carries the menu's
step traces (level `D`).

Each line is `seconds level [module] text`, with level `E` error, `W` warning,
`I` info or `D` detail.

## Development

##### Diagnostics switch

Raw word and step traces of the custom maps menu are printed to the debug
output only when `_codxe/games/iw5/diagnostics.txt` exists (any content). The
file is checked once when the plugin starts. Refusals, errors, the load summary
and one-line status messages are always printed.

##### `modules_off.txt`

`_codxe/games/iw5/modules_off.txt` lists modules to leave out of the next
launch, one per line or separated by spaces: `events`, `branding`, `patches`,
`pm`, `gsc`, `bots`, `usermaps`, `overrides`, `custommaps`. It is for bisecting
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
