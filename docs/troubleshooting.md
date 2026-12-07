# Troubleshooting CodXe IW5

Start with the log. Each launch writes `_codxe\games\iw5\codxe.log` and keeps the launch before as
`codxe.prev.log`. They say what was loaded or refused, and why: search the log for the name of your map or mod and
for the word `refused`.

> [!TIP]
> After a freeze or a crash, reboot and copy both log files to your PC **before** you start MW3 again. Every start
> renames the log, so after two more starts the log of the freeze is gone.

## Common problems

- **The plugin does not load** (no notification naming the game and title update at start, and no `codxe.log`).
  Check that the `launch.ini` line points at the real path of `codxe.xex`, that it is in the `[Plugins]` section, and
  that your dashboard loads plugins. In Xenia Canary, check `allow_plugins = true` and the `plugins\415608CB` files.
- **"Unsupported game build. Check the codxe log."** This is expected when MW3's single-player part starts: choose
  Multiplayer. If it comes when multiplayer starts, the game is not on title update 24
  ([Installing title updates](title-updates.md)).
- **No CUSTOM MAPS row, or a map is missing.** Each map needs its own folder, `_codxe\games\iw5\usermaps\<map>\`,
  holding `<map>.ff`, and `<map>_load.ff` to start it. The folder name is an `mp_` name of at most 31 characters. At
  most 16 maps are listed.
- **Options seem to be ignored.** Near the top, `codxe.log` says whether `codxe.json` was read, where the JSON broke,
  or which key it did not know. The file must be `_codxe\games\iw5\codxe.json`, not `codxe.json.txt`. A missing
  comma or quote stops every mod from loading.
- **A mod is not loaded.** `active_mod` and `base_mods` take folder names under `_codxe\games\iw5\mods\`, spelled
  exactly. Restart the game after a change ([Mod folder](iw5.md#mod-folder), [Base mods](iw5.md#base-mods)).
- **"<map> + mods need <n> of 4704 materials".** The map and the mods together are over the game's material limit.
  Pick a smaller map or load fewer mods: the largest stock maps leave room for about 20 more materials, Seatown for
  about 330.
- **The Starter Pack's theme or fonts do not show.** Your `codxe.json` needs `"menu_theme": "codxe"` and
  `"base_mods": ["cxfonts"]`; restart the game after a change.
- **"Lobby full (1/1)" when adding bots in Split Screen.** The Split Screen game has no free slot for bots. Play with
  bots in System Link or a Private Match; split-screen players can join those.
- **"Global Thermonuclear War: not available" in the lobby.** The mode's script comes with the Starter Pack, and
  of the stock maps only Terminal can host it ([Global Thermonuclear War](iw5.md#global-thermonuclear-war)).
- **A replacement file is ignored.** Search `codxe.log` for the file's name. A `refused` line gives the reason, for
  example an image of another size or format, or a file over 4 MB ([Known limits](iw5.md#known-limits)).
- **A new `codxe.xex` changes nothing.** Reboot the console: the plugin stays loaded when MW3 exits to the dashboard.
- **The game froze or the console turned off.** Reboot, copy the two log files, and report it.

## What the notices mean

Each notice is shown at most once per launch, at the main menu. The log says more.

- **"CoD Xe: codxe.json has an error, defaults used".** The file is not valid JSON or has an unknown key or value.
  The log names it; fix it and restart.
- **"CoD Xe: Mod folder <name> not found".** `active_mod` or `base_mods` names a folder that is not in
  `_codxe\games\iw5\mods\`. Check the spelling.
- **"CoD Xe: Mod <name>: mod.ff damaged, not loaded".** The file is cut short, built for the PC or not a fastfile.
  Copy it again, or build it again for the Xbox 360.
- **"CoD Xe: Custom map <map>: missing <file>".** The map folder lacks `<map>.ff` or `<map>_load.ff`, or its name is
  too long or has characters other than a-z, 0-9 and `_`. Add the file or rename the folder.
- **"CoD Xe: A mod script was not loaded. See codxe.log."** A loose `.gscbin` script did not fit in script memory.
  Use fewer or smaller loose scripts, or move new scripts into `mod.ff`.
- **"CoD Xe: Mod script memory was lost. Restart the game."** The game took back the memory the loose scripts use.
  Leave the match, start the game again, and please report it with the log.
- **A notice that system memory is low.** If Xbox Live sign-in then fails, restart the console
  ([Xbox Live and recovery](install.md#xbox-live-and-recovery)).

## Report a problem

Ask in `#help` on the [XeCLI Discord](https://discord.gg/7fyndzCjkk), or open an issue on the project that has the
problem. Please report here and not to upstream CoD Xe, Bot Warfare or Resxt: they do not support these ports.

- The plugin, maps, `codxe.json`, freezes: [xecli/codxe](https://github.com/xecli/codxe/issues)
- Bot Warfare: [xecli/iw5-bot-warfare-xenon](https://github.com/xecli/iw5-bot-warfare-xenon/issues)
- A script from the collection: [xecli/IW5-Xbox-Script-Collection](https://github.com/xecli/IW5-Xbox-Script-Collection/issues)
- The Starter Pack (theme, fonts, Global Thermonuclear War, test room, example mods): [xecli/iw5-xbox-starter-pack](https://github.com/xecli/iw5-xbox-starter-pack/issues)
- The Retro Pack port: [xecli/retro-pack](https://github.com/xecli/retro-pack/issues)
- The PC tools (Linker, Unlinker, MapPackager): [xecli/OpenAssetTools](https://github.com/xecli/OpenAssetTools/issues)

Attach:

1. `codxe.log` and `codxe.prev.log` from `_codxe\games\iw5\`. The first line of the log is the build string, which
   tells us exactly which plugin you run;
2. your `codxe.json` from the same folder;
3. the map, the mode and what you did.

The logs hold no gamertag, XUID, console ID or network address. Never attach game files to a public issue.
