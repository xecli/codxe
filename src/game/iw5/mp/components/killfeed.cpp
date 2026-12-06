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
// cg_TeamColor_MyTeam and cg_TeamColor_EnemyTeam (colour dvars, type 8, four bytes, flags 0; registered once at start
// by 0x82125748, the pointers kept at 0x82643EA0 and 0x8263EDE0 are never read) are only ever read BY NAME, through
// 0x8232E6D8 (name -> Dvar_FindMalleableVar 0x8232E100 -> current colour as four floats). Every team colour read goes
// through it: the per-frame text colour update 0x82166AE8 (from the client frame 0x82175EB8; it fills 0x82666080 and
// hands it to the ^8 ^9 ^: table 0x83D008B4 through 0x8240D178), overhead names (0x82118638 builds
// "cg_TeamColor_MyTeam" / "_EnemyTeam" / "_MyParty" / "_Spectator", or "cg_ColorBlind_..." with the colour-blind
// option) and crosshair names (0x82116310). Nothing in the game or the stock scripts writes the two dvars.
//
// The dvars are written directly (current and latched, never through the setter, as cx_host_smooth does) while they
// hold their default, and 0x8232E6D8 is hooked so that a read of either name returns the colour set, whatever the
// dvar holds at that moment; that holds the colour for the whole match even if the dvar is put back between CodXe's
// write (after the frame is drawn) and the game's read (on the console the colours otherwise went back to stock after a
// death with no "changed by the user" line). A value the user (or a mod) set is left alone: then the hook passes the
// game's answer through. The dvar is looked up again each frame (two hash lookups, nothing allocated), so a dvar the
// game registers again is followed; both events are logged once.
// Hook prologue: mflr r12; stw r12,-8(r1); std r31,-0x10(r1); stwu r1,-0x60(r1). Any thread; reads settings only.
// ---------------------------------------------------------------------------------------------------------------
const unsigned char DVAR_TYPE_COLOR = 8;
typedef void (*DvarGetColorByName_t)(const char *name, float *color);
const DWORD DVAR_COLOR_BY_NAME_ADDRESS = 0x8232E6D8;
const UINT32 DVAR_COLOR_BY_NAME_PROLOGUE[4] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0};
Detour DvarGetColorByName_Detour;
bool g_colorReadHooked = false;
struct TeamColorDvar
{
    unsigned key;
    const char *name;
    const char *suffix; // after "cg_TeamColor_"
    dvar_t *dvar;
    unsigned char color[4]; // the colour set (alpha 255)
    float rgb[3];           // the same as the game's floats
    bool wanted, written, leftLogged, backLogged, movedLogged;
    volatile bool hold; // the read hook answers with the colour set
    DWORD writtenAt;     // GetTickCount() of the first write
};
TeamColorDvar g_teamColor[2] = {
    {Config::TEAM_COLOR_FRIENDLY, "cg_TeamColor_MyTeam", "MyTeam", nullptr, {0, 0, 0, 0}, {0, 0, 0}, false, false, false,
     false, false, false, 0},
    {Config::TEAM_COLOR_ENEMY, "cg_TeamColor_EnemyTeam", "EnemyTeam", nullptr, {0, 0, 0, 0}, {0, 0, 0}, false, false,
     false, false, false, false, 0},
};
bool g_teamColorWanted = false;
bool g_readLogged = false;

// Case-insensitive equality of two NUL-terminated ASCII strings (the game's dvar names compare case-insensitively).
bool NameIs(const char *a, const char *b)
{
    for (;; ++a, ++b)
    {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = static_cast<char>(y - 'A' + 'a');
        if (x != y)
            return false;
        if (x == '\0')
            return true;
    }
}

// With useRelativeTeamColors off (the game's dvar at 0x8263EE48), the per-frame text colour update 0x82166AE8 does
// not read MyTeam/EnemyTeam: it reads "cg_TeamColor_Allies" / "_Axis" (0x821185A8: team 1 Axis, 2 Allies) for the
// local player's team, then for the other team, and those fill the ^8 ^9 colours of the kill feed (without this,
// overhead names held the colour set and the kill feed names did not). The local player's team, as
// 0x82166AE8 finds it: cg = *(0x8263EE60) (local client 0), clientNum = *(cg + 0x3334), team =
// *(cg + clientNum * 0x594 + 0xFDFB4). 0 when it cannot be read.
int LocalTeam()
{
    const DWORD cg = *reinterpret_cast<const volatile DWORD *>(0x8263EE60);
    if (cg == 0 || !MmIsAddressValid(reinterpret_cast<void *>(cg + 0x3334)))
        return 0;
    const unsigned clientNum = *reinterpret_cast<const volatile unsigned *>(cg + 0x3334);
    if (clientNum >= 18)
        return 0;
    const DWORD at = cg + clientNum * 0x594 + 0xFDFB4;
    if (!MmIsAddressValid(reinterpret_cast<void *>(at)))
        return 0;
    const int team = *reinterpret_cast<const volatile int *>(at);
    return team == 1 || team == 2 ? team : 0;
}

bool g_absoluteLogged = false;

void DvarGetColorByName_Hook(const char *name, float *color)
{
    DvarGetColorByName_Detour.GetOriginal<DvarGetColorByName_t>()(name, color);
    if (!g_teamColorWanted || name == nullptr || color == nullptr)
        return;
    // Cheap filter first: "cg_TeamColor_" (13 characters), any case.
    static const char PREFIX[] = "cg_teamcolor_";
    for (unsigned i = 0; i < 13; ++i)
    {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c != PREFIX[i])
            return;
    }
    for (unsigned i = 0; i < ARRAYSIZE(g_teamColor); ++i)
    {
        const TeamColorDvar &t = g_teamColor[i];
        if (t.hold && NameIs(name + 13, t.suffix))
        {
            color[0] = t.rgb[0];
            color[1] = t.rgb[1];
            color[2] = t.rgb[2]; // alpha: the game's
            if (!g_readLogged)
            {
                g_readLogged = true;
                codxe_log::Print("[codxe][IW5] team colour: the game read %s, answered with the colour set (held "
                                 "for every read)\n",
                                 t.name);
            }
            return;
        }
    }
    // The team names (useRelativeTeamColors off): friendly for the local player's team, enemy for the other one.
    const bool axis = NameIs(name + 13, "Axis"), allies = !axis && NameIs(name + 13, "Allies");
    if (!axis && !allies)
        return;
    const int mine = LocalTeam();
    if (mine == 0)
        return;
    const TeamColorDvar &t = g_teamColor[(axis ? 1 : 2) == mine ? 0 : 1];
    if (!t.hold)
        return;
    color[0] = t.rgb[0];
    color[1] = t.rgb[1];
    color[2] = t.rgb[2];
    if (!g_absoluteLogged)
    {
        g_absoluteLogged = true;
        codxe_log::Print("[codxe][IW5] team colour: the game read %s (team colours by team name, your team %s), "
                         "answered with the %s colour\n",
                         name, mine == 2 ? "Allies" : "Axis", &t == &g_teamColor[0] ? "friendly" : "enemy");
    }
}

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
        // Looked up each frame: a hash lookup, nothing allocated; follows a dvar the game registers again.
        dvar_t *const dvar = Dvar_FindMalleableVar(t.name);
        if (dvar == nullptr)
            continue; // not registered yet (the client game registers the team colours at start)
        if (dvar->type != DVAR_TYPE_COLOR)
        {
            codxe_log::Print("[codxe][IW5] team colour: %s is not a colour dvar (type %u), left stock\n", t.name,
                             static_cast<unsigned>(dvar->type));
            t.wanted = false;
            t.hold = false;
            continue;
        }
        if (t.dvar != nullptr && dvar != t.dvar && !t.movedLogged)
        {
            t.movedLogged = true;
            codxe_log::Print("[codxe][IW5] team colour: %s is a new dvar (%08X, was %08X); followed\n", t.name,
                             reinterpret_cast<unsigned>(dvar), reinterpret_cast<unsigned>(t.dvar));
        }
        t.dvar = dvar;
        if (ColorIs(dvar->current.color, t.color))
        {
            t.hold = true;
            continue;
        }
        if (!ColorIs(dvar->current.color, dvar->reset.color))
        {
            // Changed by the user (or a mod) away from the default: left alone, and the reads give the game's value.
            t.hold = false;
            if (!t.leftLogged)
            {
                t.leftLogged = true;
                codxe_log::Print("[codxe][IW5] team colour: %s was changed by the user, left alone\n", t.name);
            }
            continue;
        }
        if (t.written && !t.backLogged)
        {
            // Back at the default after CodXe wrote it: logged once (the reads stay held by the hook either way).
            t.backLogged = true;
            codxe_log::Print("[codxe][IW5] team colour: %s was back at the default #%02X%02X%02X %u s after it was "
                             "set; set again (reads held)\n",
                             t.name, dvar->current.color[0], dvar->current.color[1], dvar->current.color[2],
                             static_cast<unsigned>((GetTickCount() - t.writtenAt) / 1000));
        }
        TeamColorWrite(dvar, t.color);
        t.hold = true;
        if (!t.written)
        {
            t.writtenAt = GetTickCount();
            codxe_log::Print("[codxe][IW5] team colour: %s set to #%02X%02X%02X\n", t.name, t.color[0], t.color[1],
                             t.color[2]);
        }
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

    // Team colours: written from the frame once the dvars exist; every read held by the hook.
    g_teamColorWanted = false;
    g_readLogged = false;
    bool anyTeamColor = false;
    for (unsigned i = 0; i < ARRAYSIZE(g_teamColor); ++i)
    {
        TeamColorDvar &t = g_teamColor[i];
        t.dvar = nullptr;
        t.wanted = t.written = t.leftLogged = t.backLogged = t.movedLogged = false;
        t.hold = false;
        t.writtenAt = 0;
        switch (Config::GetKillfeedSetting(t.key))
        {
        case Config::SETTING_SET: {
            const unsigned char *const rgb = Config::GetTeamColor(t.key);
            t.color[0] = rgb[0];
            t.color[1] = rgb[1];
            t.color[2] = rgb[2];
            t.color[3] = 0xFF;
            for (unsigned c = 0; c < 3; ++c)
                t.rgb[c] = static_cast<float>(rgb[c]) * (1.0f / 255.0f); // as 0x8232E610 converts a byte
            t.wanted = anyTeamColor = true;
            t.hold = true; // the dvar holds its default until the frame sees otherwise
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
    if (anyTeamColor &&
        ProloguesMatch(DVAR_COLOR_BY_NAME_ADDRESS, DVAR_COLOR_BY_NAME_PROLOGUE, "the dvar colour-by-name read"))
    {
        DvarGetColorByName_Detour =
            Detour(reinterpret_cast<void *>(DVAR_COLOR_BY_NAME_ADDRESS), DvarGetColorByName_Hook);
        g_colorReadHooked = DvarGetColorByName_Detour.Install();
    }
    if (anyTeamColor && !g_colorReadHooked)
        codxe_log::Print("[codxe][IW5] team colour: the read hook is not in, the dvars are only written (they can go "
                         "back to stock in a match)\n");
    g_teamColorWanted = anyTeamColor;
}

Killfeed::~Killfeed()
{
    // A team colour dvar that still holds CodXe's value gets its default back.
    g_teamColorWanted = false;
    if (g_colorReadHooked)
        DvarGetColorByName_Detour.Remove();
    g_colorReadHooked = false;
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
        t.hold = false;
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
