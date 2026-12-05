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
    // supplier receives the name of the mod the path is in. newFileMod: for a file no mod has, the mod it is made in
    // instead (when it names one of the mods that are read; IW5's openfile gives the mod of the calling script).
    // found receives whether a mod has the file.
    static std::string ResolveModFile(const char *relativePath, const char **supplier = nullptr,
                                      const char *newFileMod = nullptr, bool *found = nullptr);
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

    // Kill feed and team colours (IW5, docs/iw5.md "Kill feed"): "killfeed_opacity" (0.0 to 1.0 or "stock"; 1.0 when
    // absent), "killfeed_friendly_color", "killfeed_enemy_color", "killfeed_neutral_color" ("stock", a colour name or
    // "^0" to "^7"), "team_color_friendly", "team_color_enemy" ("#RRGGBB"). A bad value keeps the stock behaviour.
    enum KillfeedKey
    {
        KILLFEED_OPACITY,
        KILLFEED_FRIENDLY_COLOR,
        KILLFEED_ENEMY_COLOR,
        KILLFEED_NEUTRAL_COLOR,
        TEAM_COLOR_FRIENDLY,
        TEAM_COLOR_ENEMY,
        KILLFEED_KEY_COUNT
    };
    enum Setting
    {
        SETTING_UNSET, // not in codxe.json
        SETTING_SET,   // a valid value
        SETTING_STOCK, // "stock"
        SETTING_BAD    // a value that is not valid: stock kept
    };
    static const char *GetKillfeedKeyName(unsigned key);
    static Setting GetKillfeedSetting(unsigned key);
    // The value as written in codxe.json (set or bad), at most 23 characters.
    static const char *GetKillfeedText(unsigned key);
    // killfeed_opacity: the value when set, 1.0 when absent (the default); not used when "stock" or bad.
    static float GetKillfeedOpacity();
    // The kill feed colours: the colour code digit ('0' to '7') when set.
    static char GetKillfeedColorCode(unsigned key);
    // The team colours: red, green, blue (0 to 255) when set.
    static const unsigned char *GetTeamColor(unsigned key);

    // What reading codxe.json found, for the game's log (which opens after the file is read): the first line is
    // "codxe.json: read, <n> keys", "... not found ...", or "... not valid JSON ..."; then one line per unknown key.
    static unsigned GetReportCount();
    static const char *GetReport(unsigned index);
    // Mistakes found in codxe.json (not valid JSON, an unknown key, a value that is not valid); 0 for a good file or
    // none. Each but the first kind (not valid JSON, on the first line) has a report line while there is room.
    static unsigned GetMistakeCount();

  private:
    static const unsigned MAX_REPORT = 6;
    static char report[MAX_REPORT][112];
    static unsigned report_count;
    static unsigned mistakes;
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
    static Setting killfeed_setting[KILLFEED_KEY_COUNT];
    static char killfeed_text[KILLFEED_KEY_COUNT][24];
    static float killfeed_opacity;
    static char killfeed_code[KILLFEED_KEY_COUNT];
    static unsigned char team_color[KILLFEED_KEY_COUNT][3];

    static void ResetKillfeed();
    static bool ReadKillfeedKey(const wchar_t *key, int token, const wchar_t *text);

    static void AddBaseMod(const WCHAR *name);
    static void AddListEntry(const char *key, const WCHAR *name, char (*list)[LIST_TEXT], unsigned &count,
                             unsigned capacity);

    bool LoadFromJson(const char *jsonBuffer, DWORD bufferSize);
};
