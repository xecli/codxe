# Coming from Plutonium

If you have made or played Modern Warfare 3 mods on the PC with Plutonium, most ideas carry over: mods are folders,
maps go in `usermaps`, scripts are GSC. This page lists what is different on the Xbox 360 with CodXe IW5.

## The short version

- **No loose `.gsc` files.** Compile your script and link it into a `mod.ff`.
- **One active mod plus up to four base mods**, chosen in `codxe.json`. Restart the game after each change.
- **Nothing is downloaded from the host.** Every console needs the same files.
- **PC and Plutonium files do not load**: not their `mod.ff`, not their maps, not their `.iwd` archives.
- **No text chat, no in-game console, no dedicated server.** The host is a player.
- **Private Match, System Link and Split Screen only.** Never public matches ([Xbox Live](../README.md#xbox-live)).

## Where things go

On Plutonium, files live in `%localappdata%\Plutonium\storage\iw5\`. Here they live next to the game:

```text
Plutonium                               CodXe IW5 (Hdd:\Games\Modern Warfare 3\_codxe\games\iw5\)
storage\iw5\scripts\my_script.gsc       mods\my_mod\mod.ff   (holds scripts/my_script, compiled)
storage\iw5\mods\my_mod\               mods\my_mod\
storage\iw5\usermaps\mp_map\           usermaps\mp_map\
fs_game                                 "active_mod" and "base_mods" in codxe.json
console, map_restart                    copy the file, restart the game
```

- **Picking a mod.** There is no mod menu. `codxe.json` names the mods and is read once, at game start
  ([Mod folder](iw5.md#mod-folder), [Base mods](iw5.md#base-mods)).
- **Trying a change.** Copy the file by FTP or USB, then start the game again.
- **File names.** The console's disk allows names of at most 42 characters; a file with a longer name goes into
  `mod.ff`.
- **Errors.** `codxe.log` says what was loaded or refused and why ([Troubleshooting](troubleshooting.md)).

## Scripts

- **New scripts** go into `mod.ff`: compile with gsc-tool (`-m comp -g iw5 -s xb2`), fix the vector constants and
  link ([New scripts](iw5.md#new-scripts)). The Starter Pack's `tools/build_script.py` does the compile and the fix
  in one step.
- **`init()` and `main()`** work as on Plutonium: CodXe IW5 calls `main()` and then `init()` of every script under
  `scripts/` at each map start.
- **Replacing a stock script.** A loose `<script>.gscbin` in the mod folder replaces the stock script of that name.
  Put a replacement that is longer than the stock script into `mod.ff` under the stock name.
- **`replacefunc` and `cmdexec`** exist, but gsc-tool has no names for them yet: call them through a two-line wrapper
  ([Compiling `cmdexec` and `replacefunc`](iw5.md#compiling-cmdexec-and-replacefunc)).
- **Files.** `openfile`, `freadln`, `fprintln` and `closefile`, with data under the mod's `scriptdata\`. There is no
  HTTP, no JSON and no file listing.
- **Errors.** There is no compiler on the console: a script that calls a function the game does not have stops the
  map start with the game's error. The last `loading script` line of the log names the script.
- **Plutonium dvars** (`jump_*`, `g_playerCollision` and others) do nothing here, and setting an unknown dvar gives
  no error. Use stock dvars.
- **Plutonium weapons and maps** (`iw5_cheytac`, `mp_rust` and others) are not in the console game. Take them out of
  your lists.
- **Chat commands and key binds** become button holds and on-screen menus. The
  [script collection](https://github.com/xecli/IW5-Xbox-Script-Collection) shows how.
- **Per-map and per-mode script folders** are not supported yet. Check `getdvar("mapname")` or `g_gametype` in the
  script instead.
- **Limits.** 64 scripts and 384 KB of script memory for all loaded mods together. Scripts run on the hosting
  console only.

## Assets

- **`mod.ff`** must be built with [OpenAssetTools IW5 Xbox 360](https://github.com/xecli/OpenAssetTools), game
  `IW5Xenon`. A PC fastfile does not load.
- **`.iwd` archives** are not read. Loose images are DDS files, and the Starter Pack's `tools/convert_iwd.py` turns a
  Plutonium `.iwd` into a mod folder.
- **Loose images** must have the same size, format and mip levels as the image they replace, 256 per launch at most.
  Anything else goes into `mod.ff` ([Mod folder](iw5.md#mod-folder)).
- **Sounds** are XMA2 inside `mod.ff`, encoded with `xma2encode` from the Xbox 360 SDK, which is not a public
  download.
- **Localized strings** go into `mod.ff`; loose `.str` files are not supported yet.
- **Replacing stock assets.** Almost anything, but not technique sets. Do not replace the map lists
  (`mp/basemaps.arena`): your copy hides other players' DLC maps ([What a mod can replace](iw5.md#what-a-mod-can-replace)).
- **Materials.** A match holds 4704. The largest stock maps leave room for about 20 more, Seatown about 330, and
  CodXe IW5 refuses a lobby start that would go over.

## Maps, modes and servers

- **Custom maps** go in `usermaps\<map>\` with a `map.arena`, and are picked from a **CUSTOM MAPS** row of the map
  list, 16 at most ([Custom map packages](usermaps.md#iw5-multiplayer)).
- **PC maps do not load**, and there is no converter yet. Today's custom map is the Starter Pack's test room.
- **Map rotation.** Custom maps cannot be in a rotation yet.
- **New game modes.** Global Thermonuclear War has its own entry in the mode list; other new modes run as script
  mods on top of a stock mode, as in the script collection.
- **Servers.** There is no `server.cfg`, `.dsr` or rcon: the mode and its settings come from the lobby or from dvars
  your script sets. `autoexec.cfg` and `mod.cfg` are not supported yet.
- **Unlocks offline.** Offline the profile is level 1; `"offline_unlock": true` opens Create-a-Class, but camos and
  attachments stay locked. Private Match opens everything itself.
- **Bots.** [Bot Warfare SE](https://github.com/xecli/iw5-bot-warfare-xenon/tree/xenonse) (2.4.1-XenonSE) loads as a
  base mod. Split Screen has no room for bots; use System Link or a Private Match.

## Porting a Plutonium script mod, in short

1. Take out what the console does not have: chat commands, Plutonium-only functions and dvars, Plutonium weapons and
   maps, keyboard binds.
2. Compile each script for the Xbox 360 and fix its vector constants (`tools/build_script.py` in the Starter Pack).
3. List the scripts in a zone file as `scriptfile,scripts/<name>` and link `mod.ff` with OpenAssetTools.
4. Copy `mod.ff` and any `scriptdata\` files to `_codxe\games\iw5\mods\<mod>\` on the console.
5. Add the mod to `"base_mods"` in `codxe.json` and start the game again.
6. Read `codxe.log`: the line `script scripts/<name> loaded: main yes, init yes` means it ran.

The Starter Pack's [first mod](https://github.com/xecli/iw5-xbox-starter-pack/blob/main/docs/first-mod.md) walks
through steps 2 to 6 with a working example, and the script collection has 34 ports made this way, each with its
source.
