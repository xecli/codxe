# Usermap metadata

IW3 multiplayer, T4 multiplayer, and T4 single-player use the same optional
arena metadata and preview format. Each game keeps its own fastfiles under
`_codxe/games/<game>/usermaps/<map>/`.

```text
_codxe/games/iw3/usermaps/mp_example/
    mp_example.ff
    mp_example_load.ff
    mp_example_patch.ff    (optional - T4-only)
    map.arena              (optional)
    preview.dds            (optional)
```

The directory and main fastfile must share the map's internal name. Both MP
browsers show only directories beginning with `mp_` that contain that main
fastfile. Companion `_load`, `_patch` and `_preview` directories are excluded,
and `<map>_load.ff`, `<map>_patch.ff` and `<map>_preview.ff` are looked up in
the map's own directory; this applies to every game (only IW5 loads a
`_preview` fastfile, see below). Adding or
removing maps updates the list the next time the custom-map menu opens.

## Arena

Save `map.arena` as plain text, preferably UTF-8 without a BOM. UTF-8 BOMs are
also accepted. `<map>.arena` is accepted as an alternative filename.

```text
{
    map "mp_example"
    longname "Example"
    description "An abandoned industrial district."
}
```

`map` must match the directory name, ignoring case. It selects metadata and
never changes the fastfile loaded. `longname` supplies the list and preview
title; `description` appears below the preview. Other keys are ignored so
standard arena files can retain fields such as `gametype`.

Quoted strings, unquoted tokens, `//` and `/* */` comments, escaped quotes,
backslashes, and `\n` line breaks are supported. A file can contain multiple
arena blocks; the first matching block is used. Metadata files are limited to
64 KiB. Missing, malformed, or nonmatching metadata does not hide a map.
IW5 MP makes a name from the directory name when the arena has no longname (see the IW5 section).
T4 SP retains its existing `map.json` fallback.

## Preview

`preview.dds` must be a legacy DDS containing one **512 x 512 BC1/DXT1** image,
with no mip chain, cubemap, volume, or DX10 header. The file is 131,200 bytes:
a 128-byte header followed by 131,072 bytes of compressed pixels. Square
artwork is stretched into the menu's wide preview rectangle, as with the
stock map-selector layout. Prepare the artwork with that display in mind.

The MP browsers upload only the selected image into one resident texture.
Missing or unsupported previews are hidden, and the title and description
remain available. They never reuse the previous map's visible preview.

MP uses normal `<map>_load.ff` loading screens; no BIK playback is added.
T4 SP's existing loading-video support remains separate from this metadata.

## IW5 multiplayer

IW5 (TU24) loads map fastfiles from the same layout:

```text
_codxe/games/iw5/usermaps/mp_example/
    mp_example.ff
    mp_example_load.ff
```

When the game opens `<map>.ff` or `<map>_load.ff` and the file exists in the
map's usermaps directory, that file is read instead of the one next to the
game. A directory named after a stock map therefore replaces that map; the
stock fastfiles are not touched.

The retail game refuses unsigned fastfiles that are read from a file. A
fastfile read from the usermaps directory is accepted without a signature.
Its size and SHA-256 are written to the debug output the first time it is
loaded. Every other unsigned fastfile is still refused by the game.

### CUSTOM MAPS menu

Private Match, System Link and Split Screen show a **CUSTOM MAPS** row after BONUS MAPS in
the map list. It lists every usermaps directory that holds its main fastfile
(up to 16, in directory-name order). A directory named after a stock map
replaces that map and starts through the stock start. Any other map starts
through the custom start, in a mode its `map.arena` lists. With an empty
usermaps directory the row is not shown. The same rules apply to every
session: a map in a mode its `map.arena` does not list, or without its
`_load` fastfile, is refused with a message before anything loads.

### Map package

```text
_codxe/games/iw5/usermaps/mp_example/
    mp_example.ff            the map: world assets maps/mp/mp_example.d3dbsp,
                             map script maps/mp/mp_example
    mp_example_load.ff       loading screen loadscreen_mp_example, localize
                             entries (required for a map in the CUSTOM MAPS row)
    mp_example_preview.ff    (optional) preview images, loaded at the menu
    map.arena                (required for a map that is not a stock map)
    mp_example.modes         (optional) the modes the map's entities support
    images/<name>.dds        (optional) replaces the pixels of image <name>
                             from this map's zones
```

Loose images follow the rules of the mod folder's `images/` files
(see [iw5.md](iw5.md#mod-folder): a legacy DDS with the same width, height and
format as the image it replaces). A file in `usermaps/<map>/images/` is written
only into the image of that name that one of the map's own zones loads, a few
frames after it loads; the same image name in another map or in the stock zones
is not touched. If an image of the same name was already loaded from another
zone (another map's, or a stock zone), the game keeps that one and the file is
not written; give each map's images names of their own (`preview_<map>`).
The folder is read when the game starts. These files count toward the 256-image
limit of the [images folder](iw5.md#images-folder) and are read last, so they
are the first to be left out when the mods and the images folder already hold 256.

`map.arena` uses the arena format above. IW5 reads these keys:

```text
{
    map         "mp_example"
    longname    "MPUI_EXAMPLE"
    description "MPUI_DESC_MAP_EXAMPLE"
    gametype    "dm war"
    mapimage    "preview_mp_example"
}
```

- `gametype` lists the modes the map supports. Selecting the map sets the
  first one; starting it in a mode that is not listed is refused with a
  message, before anything loads.
- `longname` and `description` can be plain text or localize keys.
  - A value of only capital letters, digits and `_` is a localize key. It is
    shown translated when a zone loaded at the menu carries it, for example
    a mod zone.
  - Any other value is shown as written.
  - Characters other than printable ASCII are dropped, and so are `@`, `^`,
    `"`, `\` and `%`. Repeated spaces collapse to one.
  - Without `longname`, the map's name is made from its folder name: `mp_`
    is dropped, underscores become spaces, and each word starts with a capital
    letter. For example, `mp_cx_testmap01` becomes "Cx Testmap01".
  - Without `description` there is none.
- `mapimage` names a material used as the preview when neither
  `preview_<map>` nor `loadscreen_<map>` is loaded.
- CodXe IW5 keeps at most 47 characters of `longname`, `description` and
  `mapimage`, and at most 95 of `gametype`. Longer values are cut, so a cut
  key or material name is not found. Keep keys and image names to 47
  characters or fewer.

To rename a map in the CUSTOM MAPS list, set its `longname` in `map.arena`:

```text
{
    map         "mp_example"
    longname    "My Map"
    description "A small test map"
    gametype    "dm war"
}
```

OpenAssetTools' MapPackager writes `longname` from its `--name` option or
from the map's `map.json`.

### Game modes

A custom map is offered each mode its `map.arena` lists only when the map's
entities also provide that mode's spawns and objectives, so a mode that cannot
start is never offered. The entities are inside the map's fastfile, so the
packager writes them out as `<map>.modes`: one line of mode names, for example
`dm war dom`. OpenAssetTools' MapPackager writes it (the project tool
`map-modes.py` applies the same rules). Without the file only `dm` is offered.

The requirements come from the TU24 mode scripts (`maps/mp/gametypes/<mode>.gsc`):
a mode is supported when the map has the spawn points its script looks up by
classname and cannot start without, and the objective entities it looks up by
targetname. They are not copied from the stock maps' mode lists. For example,
`jugg` and `infect` use the `mp_tdm_spawn` points, and `gun` and `oic` use the
`mp_dm_spawn` points. `hc`, `thc`, `sd2` and `sab2` are not separate modes:
they are settings of a mode the map already supports.

The 16 mode names are `dm war sd dom koth sab ctf dd conf grnd tdef infect gun
oic jugg tjugg`. CodXe IW5 reads at most 95 characters of the `gametype` value and
of the `.modes` line. That is enough for all 16 names, which take 70 characters.

### Preview images

`<map>_preview.ff` is an ordinary fastfile (built with OpenAssetTools) that is
loaded once when the game reaches the menu. It carries:

- `preview_<map>`: the material shown in the map list preview;
- `preview_<map>_lobby`: the lobby background (the Private Match, System Link
  and Split Screen lobbies draw `<map image>_lobby`, as for stock maps, which
  ship it at 512x256 DXT1);
- `preview_<map>_vote`: the map vote panels (`<map vote image>_vote`);
- the images those materials use, and optionally `loadscreen_<map>`.

Reference the `2d` technique set rather than shipping one.

### Assets a map package must not contain

A zone that loads later replaces assets of the same name for the whole game,
not just for the map. A map package must not contain `mp/basemaps.arena` or any
other `.arena` rawfile: they are the game's map lists, which differ with the DLC
a player owns, so a copy hides the other players' DLC maps (they open the store
prompt instead). The map's own metadata belongs in `map.arena` next to the
fastfile. Fonts are global in the same way.

CodXe IW5 refuses these replacements: while a usermap zone loads, an `.arena`
rawfile or a font that the game has already loaded is kept, the map's copy is
not used, and a notice names the map and the asset
(`mp_example: replaces mp/basemaps.arena, kept the game's`). An `.arena` rawfile
or font with a new name is loaded as usual.

For reference, every stock `_load` zone ships exactly the pixel shader
`trivial_vertcol_simple.hlsl`, the `2d` technique set and a rawfile named after
the zone; the same `2d` technique set in a map package is therefore expected.
Check the asset list of each zone before publishing it (`Unlinker --list`). Without a preview
the map list shows a black preview; without `preview_<map>_lobby` the lobby
background is the missing-material checkerboard.
