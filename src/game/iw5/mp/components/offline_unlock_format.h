#pragma once

// Platform-neutral parts of the IW5 offline unlock (offline_unlock.cpp): when it applies, which script reads it
// answers, and the weapon level it answers with. Kept free of console types so it also compiles for a desktop host.

#include <cstdlib>
#include <cstring>

namespace iw5
{
namespace mp
{
namespace offline_unlock_format
{
// The weapon level answered when weaponRankTable cannot be read (TU24: rank rows 0..30, the gold camo at 30).
const int FALLBACK_WEAPON_RANK = 30;
// weaponRankTable.csv: the rank rows have the rank number in column 0; column 4 is the rank a camo, attachment or
// proficiency of that row needs (the column the class script and the menus compare weaponRank with).
const int RANK_COLUMN = 4;

enum Mode
{
    MODE_OFF = 0,     // the option is off
    MODE_OTHER,       // the option is on, but this is not split screen or System Link
    MODE_SPLITSCREEN, // split screen, offline
    MODE_SYSTEMLINK,  // System Link, offline
};

// The game's own mode dvars, as the main menu sets them: split screen is splitscreen 1, systemlink 0, onlinegame 0,
// xblive_privatematch 0; System Link is systemlink 1, splitscreen 0, onlinegame 0, xblive_privatematch 0; Xbox LIVE
// (public or Private Match) is onlinegame 1. Any online flag keeps the unlock off.
inline Mode DecideMode(bool optionOn, bool splitscreen, bool systemlink, bool onlinegame, bool privatematch)
{
    if (!optionOn)
        return MODE_OFF;
    if (onlinegame || privatematch)
        return MODE_OTHER;
    if (systemlink)
        return MODE_SYSTEMLINK;
    if (splitscreen)
        return MODE_SPLITSCREEN;
    return MODE_OTHER;
}

inline bool ModeUnlocks(Mode mode)
{
    return mode == MODE_SPLITSCREEN || mode == MODE_SYSTEMLINK;
}

inline const char *ModeName(Mode mode)
{
    switch (mode)
    {
    case MODE_OFF:
        return "option off";
    case MODE_SPLITSCREEN:
        return "split screen";
    case MODE_SYSTEMLINK:
        return "System Link";
    default:
        return "not split screen or System Link";
    }
}

inline bool SameNoCase(const char *a, const char *b)
{
    if (!a || !b)
        return false;
    for (;; ++a, ++b)
    {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = static_cast<char>(y - 'A' + 'a');
        if (x != y)
            return false;
        if (!x)
            return true;
    }
}

// getplayerdata( "weaponRank", <weapon> ): exactly two parameters, the first the string weaponRank. Every other read
// goes to the game.
inline bool IsWeaponRankRead(unsigned paramCount, const char *first)
{
    return paramCount == 2 && SameNoCase(first, "weaponRank");
}

inline bool IsDigits(const char *s)
{
    if (!s || !*s)
        return false;
    for (; *s; ++s)
        if (*s < '0' || *s > '9')
            return false;
    return true;
}

// The highest rank weaponRankTable asks for: the largest column 4 of the rank rows (column 0 a number). text(row,
// column) returns a cell or "" / nullptr. FALLBACK_WEAPON_RANK when the table has no rank row.
template <typename CellText> int HighestTableRank(int rowCount, int columnCount, CellText text)
{
    int best = -1;
    if (columnCount <= RANK_COLUMN)
        return FALLBACK_WEAPON_RANK;
    for (int row = 0; row < rowCount; ++row)
    {
        if (!IsDigits(text(row, 0)))
            continue;
        const char *rank = text(row, RANK_COLUMN);
        if (!IsDigits(rank))
            continue;
        const int value = std::atoi(rank);
        if (value > best)
            best = value;
    }
    if (best < 0)
        return FALLBACK_WEAPON_RANK;
    // weaponRank is a byte in the player data.
    return best > 255 ? 255 : best;
}
} // namespace offline_unlock_format
} // namespace mp
} // namespace iw5
