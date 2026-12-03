CodXe IW5 menu fonts (optional mod)

Replaces the five menu and HUD fonts (smallFont, normalFont, hudSmallFont,
hudBigFont, objectiveFont) with redrawn ones and Xbox button icons that read
light on a dark background. The game's own fonts stay in use unless the mod
is turned on.

The HUD and objective fonts (hudSmallFont, hudBigFont, objectiveFont) draw
their text at the stock size; the menu fonts are drawn a little smaller so
they fit the stock line height.

To use it, name it in _codxe/games/iw5/codxe.json, as a base mod (the
Starter Pack's codxe.json does this):
    { "base_mods": ["cxfonts"] }
or as the active mod:
    { "active_mod": "cxfonts" }

It adds 10 font materials to every match. See "Materials" under the mod
folder section of docs/iw5.md.

Credits
-------
- Questrial by Joe Prince, Admix Designs, SIL Open Font License 1.1.

Fixes
-----
- v0.1.0-beta.1: HUD, script and objective text was about a fifth smaller than
  stock on a TV. Cause: the three HUD fonts were drawn at 0.8 of their size,
  as the menu fonts are. Fix: hudSmallFont, hudBigFont and objectiveFont are
  drawn at full size.
