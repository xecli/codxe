#pragma once

#include "pch.h"

extern const char *const MOD_DIR;
extern const char *const DUMP_DIR;

class Config : public Module
{
  public:
    Config();
    ~Config();

    static bool dump_rawfile;
    static bool dump_map_ents;
    // "offline_unlock" in codxe.json (IW5): Create-a-Class and every unlock usable in split screen and System Link.
    static bool offline_unlock;

    static bool Initialize(HANDLE module);
    static bool MountGameDirectory(const char *game);
    static const char *GetDataRoot();
    static const char *GetActiveMod();
    static std::string ResolveModPath(const char *relativePath);
    // Base mods ("base_mods" in codxe.json, a list of mod folder names): read before the active mod, which wins
    // where both carry the same thing. At most MAX_BASE_MODS; a name that is no plain folder name or is listed
    // twice is left out, and so is the active mod's own name.
    static const unsigned MAX_BASE_MODS = 4;
    static unsigned GetBaseModCount();
    static const char *GetBaseMod(unsigned index);
    // The mods that are read, lowest priority first: the base mods in their order, then the active mod (when set).
    static unsigned GetModCount();
    static const char *GetMod(unsigned index);
    // <mods>\<mod>\<relativePath>, or empty.
    static std::string ResolveModPathIn(const char *mod, const char *relativePath);
    // A file of the mods: the active mod's when it has one, else that of the first base mod (in list order) that
    // has it. When no mod has the file, the path in the active mod (in the first base mod when no mod is active).
    // supplier receives the name of the mod the path is in.
    static std::string ResolveModFile(const char *relativePath, const char **supplier = nullptr);
    static std::string ResolveDataPath(const char *relativePath);
    // "menu_theme" in codxe.json: the name of a menu look, or empty for the stock look. IW5 knows "codxe".
    static const char *GetMenuTheme();
    static bool MenuThemeIs(const char *name);
    // Weapon packs (weapons/<pack>/): "weapons_on" lists what loads ("<pack>" or "<pack>/<weapon>"; without it no
    // pack loads), "weapons_off" what does not (same forms; it wins over weapons_on). "weapons_keep_free_mb": the
    // zone memory (MB) that must stay free after a pack zone (48 by default, 16 to 64).
    // The lists are in the plugin's image, which is system memory: 16 entries each.
    // Camos: "camo_set" names a camo set folder (camos/<set>/) for every camo slot, "camos" picks per slot ("mw3" or
    // a set name, in camoTable order from row 1; "camos" wins over "camo_set").
    static const unsigned MAX_LIST = 16;
    static const unsigned LIST_TEXT = 96;
    static unsigned GetWeaponsOnCount();
    static const char *GetWeaponsOn(unsigned index);
    static unsigned GetWeaponsKeepFreeMb();
    static unsigned GetWeaponsOffCount();
    static const char *GetWeaponsOff(unsigned index);
    static const char *GetCamoSet();
    static unsigned GetCamoCount();
    static const char *GetCamo(unsigned index);

    // What reading codxe.json found, for the game's log (which opens after the file is read): the first line is
    // "codxe.json: read, <n> keys", "... not found ...", or "... not valid JSON ..."; then one line per unknown key.
    static unsigned GetReportCount();
    static const char *GetReport(unsigned index);

  private:
    static const unsigned MAX_REPORT = 6;
    static char report[MAX_REPORT][112];
    static unsigned report_count;
    static void Report(unsigned index, const char *format, ...);

    static char active_mod[MAX_PATH];
    static char base_mods[MAX_BASE_MODS][64];
    static unsigned base_mod_count;
    static char menu_theme[32];
    static char weapons_on[MAX_LIST][LIST_TEXT];
    static unsigned weapons_on_count;
    static char weapons_off[MAX_LIST][LIST_TEXT];
    static unsigned weapons_off_count;
    static unsigned weapons_keep_free_mb;
    static char camo_set[64];
    static char camos[16][64];
    static unsigned camo_count;

    static void AddBaseMod(const WCHAR *name);
    static void AddListEntry(const char *key, const WCHAR *name, char (*list)[LIST_TEXT], unsigned &count,
                             unsigned capacity);

    bool LoadFromJson(const char *jsonBuffer, DWORD bufferSize);
};
