#include "pch.h"
#include "common/log.h"
#include "offline_unlock.h"

#include <cstdarg>

#include "common/config.h"
#include "overrides_format.h"
#include "offline_unlock_format.h"

namespace iw5
{
namespace mp
{
namespace
{
namespace fmt = offline_unlock_format;

const char RANK_TABLE[] = "mp/weaponRankTable.csv";
const char DVAR_NAME[] = "unlockAllItems";

// The routines hooked and called (TU24, the title CodXe's symbols match); each routine's first words are checked
// before anything is installed, so another title is left alone.
struct CodeCheck
{
    uint32_t address;
    uint32_t words[6];
};
const uint32_t GSCR_IS_ITEM_UNLOCKED = 0x8225A9D8; // the script method isItemUnlocked (GScr_IsItemUnlocked)
const uint32_t UI_IS_ITEM_UNLOCKED = 0x822DDFC8;   // the menu expression isitemunlocked (GetIsItemUnlocked)
const uint32_t GSCR_GET_PLAYER_DATA = 0x8225FB28;  // the script method getplayerdata (GScr_GetPlayerData)
const CodeCheck CODE[] = {
    // GScr_IsItemUnlocked: xblive_privatematch answers 1, else LiveStorage_IsItemUnlockedFromTable on the player data
    {GSCR_IS_ITEM_UNLOCKED, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF80, 0x90610094}},
    // GetIsItemUnlocked (localClientNum, name operand, result operand, flag): sets the result to an int 0 or 1
    {UI_IS_ITEM_UNLOCKED, {0x7D8802A6, 0x4827A311, 0x9421FF80, 0x3D60825A, 0x7C7E1B78, 0x7C9D2378}},
    // GScr_GetPlayerData: mp/playerdata.def, the client's persistent data, then the structured data get
    {GSCR_GET_PLAYER_DATA, {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0, 0x9421FF90, 0x90610084}},
    // Scr_AddInt (the answer)
    {0x822BFAB8, {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0, 0x7C7F1B78, 0x4BFFEDF5}},
    // Scr_GetNumParam: scrVmPub 0x83452C00, outparamcount +0x18 (read below, as weapon_packs.cpp does)
    {0x822BFA70, {0x3D608345, 0x394B2C00, 0x806A0018, 0x4E800020, 0x7D8802A6, 0x9181FFF8}},
    // DB_FindXAssetEntry (weaponRankTable)
    {0x821EE920, {0x7D8802A6, 0x483699B5, 0x9421FF80, 0x7C9C2378, 0x7C7E1B78, 0x7C641B78}},
};

struct ScrValue
{
    uint32_t u;
    int type; // 2 string
};
ScrValue *const *const SCR_TOP = reinterpret_cast<ScrValue *const *>(0x83452C10);
const unsigned *const SCR_PARAMS = reinterpret_cast<const unsigned *>(0x83452C18);

struct Operand
{
    int dataType; // 0 int
    int value;
};
struct StringTableAsset
{
    const char *name;
    int columnCount;
    int rowCount;
    overrides_format::Cell *values;
};

typedef void (*GScrMethod_t)(scr_entref_t entref);
typedef void (*UiIsItemUnlocked_t)(int localClientNum, Operand *source, Operand *result, bool flag);

Detour g_scriptDetour, g_menuDetour, g_rankDetour;
bool g_installed = false;
dvar_t *g_unlockAll = nullptr;
const dvar_t *g_splitscreen = nullptr;
const dvar_t *g_systemlink = nullptr;
const dvar_t *g_onlinegame = nullptr;
const dvar_t *g_privatematch = nullptr;
volatile LONG g_active = 0;
fmt::Mode g_mode = fmt::MODE_OFF;
bool g_modeLogged = false;
int g_weaponRank = fmt::FALLBACK_WEAPON_RANK;
bool g_rankRead = false;
volatile LONG g_scriptAnswers = 0, g_menuAnswers = 0, g_rankAnswers = 0;
unsigned g_lines = 0;

void Log(const char *format, ...)
{
    if (g_lines >= 64)
        return;
    ++g_lines;
    char text[320];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
    va_end(args);
    codxe_log::Print("[codxe][IW5][OfflineUnlock] %s\n", text);
}

bool CodeMatches()
{
    for (unsigned i = 0; i < ARRAYSIZE(CODE); ++i)
    {
        const uint32_t *code = reinterpret_cast<const uint32_t *>(CODE[i].address);
        if (!MmIsAddressValid(const_cast<uint32_t *>(code)) || std::memcmp(code, CODE[i].words, sizeof(CODE[i].words)))
        {
            Log("code check failed at %08X: not the TU24 title, nothing installed", CODE[i].address);
            return false;
        }
    }
    return true;
}

// A bool or int dvar's value (TU24 dvar types: 0 bool, 5 int).
bool DvarOn(const dvar_t *dvar)
{
    if (!dvar)
        return false;
    if (dvar->type == 0)
        return dvar->current.enabled;
    if (dvar->type == 5)
        return dvar->current.integer != 0;
    return false;
}

// The frame's decision, checked again against the online flags so a script or menu read never answers for Xbox LIVE.
bool Active()
{
    return g_active && !DvarOn(g_onlinegame) && !DvarOn(g_privatematch);
}

const char *ParamString(unsigned i)
{
    const ScrValue *top = *SCR_TOP;
    if (i >= *SCR_PARAMS || !top || top[-static_cast<int>(i)].type != 2)
        return nullptr;
    return Scr_GetString(i);
}

bool IsPlayer(scr_entref_t entref)
{
    return entref.classnum == 0 && entref.entnum < 18 && g_entities[entref.entnum].client != nullptr;
}

void GScr_IsItemUnlocked_Hook(scr_entref_t entref)
{
    if (Active())
    {
        InterlockedIncrement(&g_scriptAnswers);
        Scr_AddInt(1);
        return;
    }
    g_scriptDetour.GetOriginal<GScrMethod_t>()(entref);
}

void GetIsItemUnlocked_Hook(int localClientNum, Operand *source, Operand *result, bool flag)
{
    if (Active() && result)
    {
        InterlockedIncrement(&g_menuAnswers);
        result->dataType = 0;
        result->value = 1;
        return;
    }
    g_menuDetour.GetOriginal<UiIsItemUnlocked_t>()(localClientNum, source, result, flag);
}

void GScr_GetPlayerData_Hook(scr_entref_t entref)
{
    if (Active() && IsPlayer(entref) && fmt::IsWeaponRankRead(*SCR_PARAMS, ParamString(0)))
    {
        InterlockedIncrement(&g_rankAnswers);
        Scr_AddInt(g_weaponRank);
        return;
    }
    g_rankDetour.GetOriginal<GScrMethod_t>()(entref);
}

void ReadWeaponRank()
{
    if (g_rankRead)
        return;
    g_rankRead = true;
    const XAssetEntry *entry = DB_FindXAssetEntry(ASSET_TYPE_STRINGTABLE, RANK_TABLE);
    const StringTableAsset *t = entry ? static_cast<const StringTableAsset *>(entry->asset.header.data) : nullptr;
    if (!t || !t->values || t->rowCount <= 0 || t->columnCount <= 0)
    {
        Log("%s not found: weaponRank reads answer %d", RANK_TABLE, g_weaponRank);
        return;
    }
    g_weaponRank = fmt::HighestTableRank(t->rowCount, t->columnCount, [t](int row, int column) -> const char * {
        const char *s = t->values[row * t->columnCount + column].text;
        return s ? s : "";
    });
    Log("weaponRank reads answer %d (the highest rank %s asks for)", g_weaponRank, RANK_TABLE);
}

void SetUnlockAllDvar(bool on)
{
    dvar_t *const dvar = g_unlockAll;
    if (!dvar || dvar->type != 0)
        return;
    *reinterpret_cast<volatile bool *>(&dvar->latched.enabled) = on;
    *reinterpret_cast<volatile bool *>(&dvar->current.enabled) = on;
    __lwsync();
    *reinterpret_cast<volatile bool *>(&dvar->modified) = true;
}

const dvar_t *FindDvar(const dvar_t *known, const char *name)
{
    return known ? known : Dvar_FindMalleableVar(name);
}
} // namespace

void OfflineUnlockFrame()
{
    if (!g_installed)
        return;
    g_splitscreen = FindDvar(g_splitscreen, "splitscreen");
    g_systemlink = FindDvar(g_systemlink, "systemlink");
    g_onlinegame = FindDvar(g_onlinegame, "onlinegame");
    g_privatematch = FindDvar(g_privatematch, "xblive_privatematch");
    const fmt::Mode mode = fmt::DecideMode(true, DvarOn(g_splitscreen), DvarOn(g_systemlink), DvarOn(g_onlinegame),
                                           DvarOn(g_privatematch));
    if (g_modeLogged && mode == g_mode)
        return;
    const bool on = fmt::ModeUnlocks(mode);
    if (on)
        ReadWeaponRank();
    InterlockedExchange(&g_active, on ? 1 : 0);
    SetUnlockAllDvar(on);
    if (on)
        Log("on: %s. Create-a-Class, weapons, attachments, camos, perks and killstreaks answer unlocked; nothing is "
            "written",
            fmt::ModeName(mode));
    else if (g_modeLogged && fmt::ModeUnlocks(g_mode))
        Log("off: %s. The profile's own locks are back (answered: %ld script unlock checks, %ld menu unlock checks, "
            "%ld weaponRank reads)",
            fmt::ModeName(mode), g_scriptAnswers, g_menuAnswers, g_rankAnswers);
    else
        Log("waiting: %s, nothing unlocked", fmt::ModeName(mode));
    g_mode = mode;
    g_modeLogged = true;
}

void OfflineUnlock::OnDvarInit()
{
    if (!Config::offline_unlock || !g_installed)
        return;
    // The stock Create-a-Class menus read dvarbool(unlockAllItems); the TU24 title does not register it, so the
    // menus read it as 0. Registered here (flags 0: not saved) and only ever set by OfflineUnlockFrame.
    g_unlockAll = Dvar_RegisterBool(DVAR_NAME, false, 0,
                                    "CodXe IW5 offline unlock: 1 in split screen and System Link while codxe.json "
                                    "sets offline_unlock (read by the Create-a-Class menus)");
    Log("%s dvar %s", DVAR_NAME, g_unlockAll ? "registered (0 until split screen or System Link)" : "not registered");
}

OfflineUnlock::OfflineUnlock()
{
    if (!Config::offline_unlock)
    {
        Log("off (codxe.json offline_unlock is not true): unlocks follow the profile");
        return;
    }
    if (!CodeMatches())
        return;
    g_scriptDetour = Detour(reinterpret_cast<void *>(GSCR_IS_ITEM_UNLOCKED), GScr_IsItemUnlocked_Hook);
    g_scriptDetour.Install();
    g_menuDetour = Detour(reinterpret_cast<void *>(UI_IS_ITEM_UNLOCKED), GetIsItemUnlocked_Hook);
    g_menuDetour.Install();
    g_rankDetour = Detour(reinterpret_cast<void *>(GSCR_GET_PLAYER_DATA), GScr_GetPlayerData_Hook);
    g_rankDetour.Install();
    g_installed = true;
    Log("option on: unlocks open in split screen and System Link only (never with onlinegame or xblive_privatematch); "
        "saved stats are not written");
}

OfflineUnlock::~OfflineUnlock()
{
    if (!g_installed)
        return;
    InterlockedExchange(&g_active, 0);
    SetUnlockAllDvar(false);
    g_scriptDetour.Remove();
    g_menuDetour.Remove();
    g_rankDetour.Remove();
    g_installed = false;
    Log("removed (answered: %ld script unlock checks, %ld menu unlock checks, %ld weaponRank reads)", g_scriptAnswers,
        g_menuAnswers, g_rankAnswers);
}
} // namespace mp
} // namespace iw5
