#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
class Usermaps : public Module
{
  public:
    Usermaps();
    ~Usermaps();
};

bool UsermapsBeginFastfileRead(int isSigned);
void CountUsermapsFolder(unsigned &maps, unsigned &files);
// games\iw5\codxe_ui.ff (CodXe's menu zone) is present; it is then loaded with the preview zones.
bool UsermapsCodxeUiPresent();

// One usermaps map folder as the custom-map menu lists it: folder name and its map.arena fields.
struct UsermapScanItem
{
    char zone[32]; // folder names of 32 or more characters are not listed (UsermapsScanResult)
    // map.arena values are cut at the field size less one: 47 characters for the keys and the image name, 95 for
    // the mode list (all 16 TU24 modes, "dm war sd dom koth sab ctf dd conf grnd tdef infect gun oic jugg tjugg",
    // are 70 characters).
    char longname[48];
    char description[48];
    char mapimage[48];
    char gametype[96];
    bool arena;
    bool preview;    // <zone>_preview.ff ships in the folder (loaded at the frontend for the preview images)
    bool load;       // <zone>_load.ff ships in the folder
    bool modesKnown; // <zone>.modes ships in the folder (the modes the map's entities support, from the packager)
    char modes[96];  // the .modes line, cut at 95 characters
};
// Map folders (mp_<name> holding <name>.ff, companion folders left out) in folder-name order, as read once per
// launch in the constructor: written items at the returned address; total is every map folder found.
const UsermapScanItem *UsermapsScanResult(unsigned &written, unsigned &total);
// A short notice for the player ("<name>: <reason>": a fastfile that was not accepted, an asset a usermap may not
// replace, a map folder that cannot be listed), taken once by the frame that shows it. Four fixed slots, no heap.
bool UsermapsTakeNotice(char *out, size_t capacity);
void UsermapsPostNotice(const char *name, const char *reason);
} // namespace mp
} // namespace iw5
