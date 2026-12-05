#include "pch.h"
#include "common/log.h"
#include "common/config.h"
#include "killfeed.h"

namespace iw5
{
namespace mp
{
namespace
{
// ---------------------------------------------------------------------------------------------------------------
// Opacity (killfeed_opacity)
//
// The kill feed is game message window 0, drawn by the hud's menu item of type 19 through Item_GameMsgWindow_Paint
// (0x823084A0, from Item_Paint). The item's foreColor (TU24 itemDef +0x5C, alpha at +0x68) is the colour every line
// is drawn with, times a per-line fade that is 1.0 while the line is fully shown (Con_GetMessageAlpha 0x821690E0,
// multiplied in at 0x82169B58 and 0x82169DBC). The window index is at +0x124. For window 0 the alpha is replaced for
// the call and put back after it, so the menu data is unchanged; a hidden item (alpha 0) stays hidden. Window 0 also
// shows iPrintLn (channel gamenotify), which cannot be told apart here. Main thread only.
// Prologue: mflr r12; bl __savegprlr (0x825582D8); stfd f31,-0x30(r1); stwu r1,-0xC0(r1).
// ---------------------------------------------------------------------------------------------------------------
typedef void (*GameMsgWindowPaint_t)(void *dc, unsigned char *item);
const DWORD GAME_MSG_PAINT_ADDRESS = 0x823084A0;
const UINT32 GAME_MSG_PAINT_PROLOGUE[4] = {0x7D8802A6, 0x4824FE35, 0xDBE1FFD0, 0x9421FF40};
const unsigned ITEM_FORE_ALPHA = 0x68;
const unsigned ITEM_GAME_MSG_WINDOW_INDEX = 0x124;
Detour GameMsgWindowPaint_Detour;
bool g_paintHooked = false;
float g_opacity = 1.0f;
// The stock alpha seen the first time window 0 was drawn, and whether a later draw had another one (the menu animates
// it); each is logged once.
bool g_stockLogged = false, g_stockChangeLogged = false;
float g_stockAlpha = 0.0f;

void GameMsgWindowPaint_Hook(void *dc, unsigned char *item)
{
    const GameMsgWindowPaint_t original = GameMsgWindowPaint_Detour.GetOriginal<GameMsgWindowPaint_t>();
    if (item == nullptr || *reinterpret_cast<const int *>(item + ITEM_GAME_MSG_WINDOW_INDEX) != 0)
    {
        original(dc, item);
        return;
    }
    float *const alpha = reinterpret_cast<float *>(item + ITEM_FORE_ALPHA);
    const float stock = *alpha;
    if (!g_stockLogged)
    {
        g_stockLogged = true;
        g_stockAlpha = stock;
        codxe_log::Print("[codxe][IW5] kill feed: stock window alpha %.2f, drawn at %.2f (window 0: kill feed and "
                         "iPrintLn)\n",
                         stock, stock > 0.0f ? g_opacity : stock);
    }
    else if (!g_stockChangeLogged && stock != g_stockAlpha)
    {
        g_stockChangeLogged = true;
        codxe_log::Print("[codxe][IW5] kill feed: the menu changed the window alpha from %.2f to %.2f (it animates "
                         "it); drawn at %.2f while above 0\n",
                         g_stockAlpha, stock, g_opacity);
    }
    if (stock > 0.0f)
        *alpha = g_opacity;
    original(dc, item);
    *alpha = stock;
}

// ---------------------------------------------------------------------------------------------------------------
// Name colours (killfeed_friendly_color, killfeed_enemy_color, killfeed_neutral_color)
//
// 0x8213A798 (CG_DrawScoreboard_GetTeamColorIndex in the debug build; its only callers are 0x8211CD3C and 0x8211CDA4
// in CG_Obituary) returns the colour code digit of a name in the kill feed: '8' (my team), '9' (the other team) or
// '7' (no team: free-for-all, spectator). The hook calls it and replaces the answer by the code set. A leaf routine
// that touches no stack. Any thread the game calls it on; it only reads the settings.
// Prologue: lis r10,0x10; lis r11,0x8264; ori r9,r10,0x5A80; cmpwi cr6,r3,2.
// ---------------------------------------------------------------------------------------------------------------
typedef int (*ObituaryTeamColor_t)(int team, int localClientNum);
const DWORD OBITUARY_COLOR_ADDRESS = 0x8213A798;
const UINT32 OBITUARY_COLOR_PROLOGUE[4] = {0x3D400010, 0x3D608264, 0x61495A80, 0x2F030002};
Detour ObituaryTeamColor_Detour;
bool g_colorHooked = false;
// The code digit per answer: [0] for '7', [1] for '8', [2] for '9'; 0 keeps the game's.
char g_colorCode[3] = {};

int ObituaryTeamColor_Hook(int team, int localClientNum)
{
    const int code = ObituaryTeamColor_Detour.GetOriginal<ObituaryTeamColor_t>()(team, localClientNum);
    if (code >= '7' && code <= '9' && g_colorCode[code - '7'])
        return g_colorCode[code - '7'];
    return code;
}

// ---------------------------------------------------------------------------------------------------------------
// Team colours (team_color_friendly, team_color_enemy)
//
// cg_TeamColor_MyTeam and cg_TeamColor_EnemyTeam (colour dvars, type 8, four bytes, flags 0) are read by name each
// time the team colours are updated (0x82166AE8, alpha forced to 1) and are global: every ^8 and ^9 text, overhead
// names (not the scoreboard or the minimap: console, 2026-12-03). Written directly (current and latched), never through the setter,
// as cx_host_smooth does; only while the dvar holds its default, so a value the user set is left alone.
// ---------------------------------------------------------------------------------------------------------------
const unsigned char DVAR_TYPE_COLOR = 8;
struct TeamColorDvar
{
    unsigned key;
    const char *name;
    dvar_t *dvar;
    unsigned char color[4]; // the colour set (alpha 255)
    bool wanted, written, leftLogged;
};
TeamColorDvar g_teamColor[2] = {
    {Config::TEAM_COLOR_FRIENDLY, "cg_TeamColor_MyTeam", nullptr, {0, 0, 0, 0}, false, false, false},
    {Config::TEAM_COLOR_ENEMY, "cg_TeamColor_EnemyTeam", nullptr, {0, 0, 0, 0}, false, false, false},
};
bool g_teamColorWanted = false;

bool ColorIs(const unsigned char *a, const unsigned char *b)
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

void TeamColorWrite(dvar_t *dvar, const unsigned char *color)
{
    for (unsigned i = 0; i < 4; ++i)
    {
        reinterpret_cast<volatile unsigned char *>(dvar->latched.color)[i] = color[i];
        reinterpret_cast<volatile unsigned char *>(dvar->current.color)[i] = color[i];
    }
    __lwsync();
    *reinterpret_cast<volatile bool *>(&dvar->modified) = true;
}

// The names the log gives the colour keys.
const char *const COLOR_NAMES[8] = {"black", "red", "green", "yellow", "blue", "cyan", "magenta", "white"};

bool ProloguesMatch(DWORD address, const UINT32 *words, const char *name)
{
    const UINT32 *const code = reinterpret_cast<const UINT32 *>(address);
    if (MmIsAddressValid(const_cast<UINT32 *>(code)) && memcmp(code, words, 4 * sizeof(UINT32)) == 0)
        return true;
    if (MmIsAddressValid(const_cast<UINT32 *>(code)))
        codxe_log::Print("[codxe][IW5] kill feed: %s at %08X is not the TU24 code (%08X %08X %08X %08X), left stock\n",
                         name, static_cast<unsigned>(address), code[0], code[1], code[2], code[3]);
    else
        codxe_log::Print("[codxe][IW5] kill feed: %s at %08X is not readable, left stock\n", name,
                         static_cast<unsigned>(address));
    return false;
}

void LogBadValue(unsigned key)
{
    codxe_log::Print("[codxe][IW5] codxe.json: %s \"%s\" ignored, stock\n", Config::GetKillfeedKeyName(key),
                     Config::GetKillfeedText(key));
}
} // namespace

void KillfeedFrame()
{
    if (!g_teamColorWanted)
        return;
    for (unsigned i = 0; i < ARRAYSIZE(g_teamColor); ++i)
    {
        TeamColorDvar &t = g_teamColor[i];
        if (!t.wanted)
            continue;
        if (t.dvar == nullptr)
        {
            dvar_t *const dvar = Dvar_FindMalleableVar(t.name);
            if (dvar == nullptr)
                continue; // not registered yet (the game registers the team colours with the client game)
            if (dvar->type != DVAR_TYPE_COLOR)
            {
                codxe_log::Print("[codxe][IW5] team colour: %s is not a colour dvar (type %u), left stock\n", t.name,
                                 static_cast<unsigned>(dvar->type));
                t.wanted = false;
                continue;
            }
            t.dvar = dvar;
        }
        if (ColorIs(t.dvar->current.color, t.color))
            continue;
        if (!ColorIs(t.dvar->current.color, t.dvar->reset.color))
        {
            // Changed by the user (or a mod) away from the default: left alone.
            if (!t.leftLogged)
            {
                t.leftLogged = true;
                codxe_log::Print("[codxe][IW5] team colour: %s was changed by the user, left alone\n", t.name);
            }
            continue;
        }
        TeamColorWrite(t.dvar, t.color);
        if (!t.written)
            codxe_log::Print("[codxe][IW5] team colour: %s set to #%02X%02X%02X\n", t.name, t.color[0], t.color[1],
                             t.color[2]);
        t.written = true;
    }
}

Killfeed::Killfeed()
{
    // Opacity: on by default (1.0); "stock" or a bad value leaves the window alone.
    const Config::Setting opacity = Config::GetKillfeedSetting(Config::KILLFEED_OPACITY);
    if (opacity == Config::SETTING_BAD)
        LogBadValue(Config::KILLFEED_OPACITY);
    else if (opacity == Config::SETTING_STOCK)
        codxe_log::Print("[codxe][IW5] kill feed opacity: stock (codxe.json killfeed_opacity)\n");
    if (opacity == Config::SETTING_SET || opacity == Config::SETTING_UNSET)
    {
        g_opacity = Config::GetKillfeedOpacity();
        g_stockLogged = g_stockChangeLogged = false;
        codxe_log::Print("[codxe][IW5] kill feed opacity: %.2f (%s)\n", g_opacity,
                         opacity == Config::SETTING_SET ? "codxe.json killfeed_opacity" : "default");
        if (ProloguesMatch(GAME_MSG_PAINT_ADDRESS, GAME_MSG_PAINT_PROLOGUE, "Item_GameMsgWindow_Paint"))
        {
            GameMsgWindowPaint_Detour = Detour(reinterpret_cast<void *>(GAME_MSG_PAINT_ADDRESS), GameMsgWindowPaint_Hook);
            g_paintHooked = GameMsgWindowPaint_Detour.Install();
        }
    }

    // Name colours: the hook only when at least one is set.
    static const unsigned COLOR_KEYS[3] = {Config::KILLFEED_NEUTRAL_COLOR, Config::KILLFEED_FRIENDLY_COLOR,
                                           Config::KILLFEED_ENEMY_COLOR}; // answers '7', '8', '9'
    static const char *const COLOR_WHO[3] = {"neutral", "friendly", "enemy"};
    bool anyColor = false;
    for (unsigned i = 0; i < 3; ++i)
    {
        const unsigned key = COLOR_KEYS[i];
        g_colorCode[i] = 0;
        switch (Config::GetKillfeedSetting(key))
        {
        case Config::SETTING_SET:
            g_colorCode[i] = Config::GetKillfeedColorCode(key);
            anyColor = true;
            codxe_log::Print("[codxe][IW5] kill feed %s colour: %s ^%c (codxe.json %s)\n", COLOR_WHO[i],
                             COLOR_NAMES[g_colorCode[i] - '0'], g_colorCode[i], Config::GetKillfeedKeyName(key));
            break;
        case Config::SETTING_STOCK:
            codxe_log::Print("[codxe][IW5] kill feed %s colour: stock (codxe.json %s)\n", COLOR_WHO[i],
                             Config::GetKillfeedKeyName(key));
            break;
        case Config::SETTING_BAD:
            LogBadValue(key);
            break;
        default:
            break;
        }
    }
    if (anyColor && ProloguesMatch(OBITUARY_COLOR_ADDRESS, OBITUARY_COLOR_PROLOGUE, "the obituary name colour routine"))
    {
        ObituaryTeamColor_Detour = Detour(reinterpret_cast<void *>(OBITUARY_COLOR_ADDRESS), ObituaryTeamColor_Hook);
        g_colorHooked = ObituaryTeamColor_Detour.Install();
    }

    // Team colours: written from the frame once the dvars exist.
    g_teamColorWanted = false;
    for (unsigned i = 0; i < ARRAYSIZE(g_teamColor); ++i)
    {
        TeamColorDvar &t = g_teamColor[i];
        t.dvar = nullptr;
        t.wanted = t.written = t.leftLogged = false;
        switch (Config::GetKillfeedSetting(t.key))
        {
        case Config::SETTING_SET: {
            const unsigned char *const rgb = Config::GetTeamColor(t.key);
            t.color[0] = rgb[0];
            t.color[1] = rgb[1];
            t.color[2] = rgb[2];
            t.color[3] = 0xFF;
            t.wanted = g_teamColorWanted = true;
            codxe_log::Print("[codxe][IW5] team colour %s: #%02X%02X%02X (codxe.json %s; %s, global)\n",
                             i == 0 ? "friendly" : "enemy", rgb[0], rgb[1], rgb[2], Config::GetKillfeedKeyName(t.key),
                             t.name);
            break;
        }
        case Config::SETTING_BAD:
            LogBadValue(t.key);
            break;
        default:
            break;
        }
    }
}

Killfeed::~Killfeed()
{
    // A team colour dvar that still holds CodXe's value gets its default back.
    g_teamColorWanted = false;
    for (unsigned i = 0; i < ARRAYSIZE(g_teamColor); ++i)
    {
        TeamColorDvar &t = g_teamColor[i];
        if (t.written && t.dvar != nullptr && MmIsAddressValid(t.dvar))
        {
            if (ColorIs(t.dvar->current.color, t.color))
                TeamColorWrite(t.dvar, t.dvar->reset.color);
        }
        t.dvar = nullptr;
        t.wanted = t.written = false;
    }
    if (g_colorHooked)
        ObituaryTeamColor_Detour.Remove();
    g_colorHooked = false;
    if (g_paintHooked)
        GameMsgWindowPaint_Detour.Remove();
    g_paintHooked = false;
}
} // namespace mp
} // namespace iw5
