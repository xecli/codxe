# CodJumper for Modern Warfare 3 (Xbox 360)

A jumping mode for private games: save and load positions, fly around, rocket jump and bounce, with no damage and
no time pressure. It runs in Team Deathmatch on any map.

CodJumper was written for CoD Xe by Michael Oliver, who made the Modern Warfare 3 version this one starts from (save,
load, UFO mode, god mode, clones, Old School Mode, pistol cycling, the RPG switch and the speed display). CodXe IW5
adds bounces, the g-flip bind, the menu, the save history, the position bot and the settings listed below.

## Turning it on

1. Copy the `codjumper` folder to `_codxe\games\iw5\mods\` on the console.
2. In `_codxe\games\iw5\codxe.json`, set `"active_mod": "codjumper"`. CodJumper then replaces any other active mod,
   Bot Warfare included, until you set the line back.
3. Start Modern Warfare 3, open System Link (or Private Match, without bounces), choose Team Deathmatch and any
   map, and start.

## Controls (default button layout)

Playing:

- Save position: press RS (melee) twice quickly. Only on the ground.
- Load the newest save: LB.
- Load an older save: hold LB and press X; every X press goes one save back. 50 saves are kept.
- UFO mode on and off: RB.
- In UFO mode, X turns off the invisible walls (player clip) at your position until the map is loaded again.
- G-flip: d-pad left while in the air. You drop prone in mid-air and land prone, as in trickshot clips. Turn the
  bind off or on in the menu.
- Clone of yourself where you stand: d-pad up (the clone before it is removed).
- Old School Mode (higher jumps) on and off: d-pad down.
- Next pistol: d-pad right.
- Open the menu: press X twice quickly.

In the menu (you stand still while it is open):

- LT and RT move up and down.
- X chooses.
- RS goes back one page, and closes the menu on the first page.

## Menu

- Bounces, and All-angle bounces: on and off for everyone (host only).
- Old School Mode, Speedometer (the speed and height numbers at the bottom left), G-flip bind, Cycle pistol.
- Clones: spawn one, or remove them all.
- Position bot: a bot that stands where you were three seconds after you choose it, for practising jumps over a
  player. Remove the bot from the same page.
- Menu colour.

## What the mode sets

- Bounces and all-angle bounces start on. A slope you land on while falling sends you along it instead of stopping
  you, as in the original release of Modern Warfare 2.
- No fall damage, unlimited sprint, no slowdown after a jump, no death or radiation zones, endless ammo.
- An RPG and a Five-seveN. After an RPG shot the pistol comes back up, and loading a position gives you the RPG
  again.
- Effects and depth of field are off, the field of view is wider, aim assist, melee lunge and overhead names are off.

## Known limits

- Bounces only work in System Link and split screen. In Private Match and anywhere else on Xbox Live they stay off,
  whatever the settings say; the rest of the mode works there.
- Bounces need CodXe IW5 on every console in a System Link game; a console without it predicts the old movement and
  its player sees small corrections after a bounce.
- Double bounces (a value of 2 on some PC servers) are not there: 2 works like 1.
- The g-flip does nothing on the ground or in UFO mode.
- The menu cannot change the map: end the match and pick the next map in the lobby.
- Walls turned off in UFO mode come back only when the map is loaded again.
