// Host test of src/game/iw5/mp/components/offline_unlock_format.h (the offline unlock's mode rule, the weaponRank
// read it answers and the weaponRankTable reading). Build and run on a desktop, from the repository root:
//   g++ -std=c++11 -Wall -Wextra -Isrc/game/iw5/mp/components tools/iw5/offline_unlock_format_test.cpp -o test.exe
#include <cstdio>
#include <string>
#include <vector>

#include "offline_unlock_format.h"

namespace fmt = iw5::mp::offline_unlock_format;

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool ok, const char *what)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

struct Table
{
    int columns;
    std::vector<std::vector<std::string>> rows;
    const char *Cell(int row, int column) const
    {
        if (row < 0 || row >= static_cast<int>(rows.size()) || column < 0 ||
            column >= static_cast<int>(rows[row].size()))
            return "";
        return rows[row][column].c_str();
    }
    int Highest() const
    {
        return fmt::HighestTableRank(static_cast<int>(rows.size()), columns,
                                     [this](int r, int c) { return Cell(r, c); });
    }
};

int main()
{
    // Mode rule: split screen and System Link offline only.
    Check(fmt::DecideMode(false, true, false, false, false) == fmt::MODE_OFF, "option off: off in split screen");
    Check(fmt::DecideMode(false, false, true, false, false) == fmt::MODE_OFF, "option off: off in System Link");
    Check(fmt::DecideMode(true, true, false, false, false) == fmt::MODE_SPLITSCREEN, "split screen unlocks");
    Check(fmt::DecideMode(true, false, true, false, false) == fmt::MODE_SYSTEMLINK, "System Link unlocks");
    Check(fmt::DecideMode(true, true, true, false, false) == fmt::MODE_SYSTEMLINK, "two players on System Link");
    Check(fmt::DecideMode(true, false, false, false, false) == fmt::MODE_OTHER, "main menu (no mode) stays locked");
    Check(fmt::DecideMode(true, false, false, true, false) == fmt::MODE_OTHER, "Xbox LIVE stays locked");
    Check(fmt::DecideMode(true, false, false, true, true) == fmt::MODE_OTHER, "Private Match is not touched");
    Check(fmt::DecideMode(true, true, false, true, false) == fmt::MODE_OTHER, "onlinegame wins over splitscreen");
    Check(fmt::DecideMode(true, false, true, false, true) == fmt::MODE_OTHER,
          "xblive_privatematch wins over systemlink");
    Check(fmt::ModeUnlocks(fmt::MODE_SPLITSCREEN) && fmt::ModeUnlocks(fmt::MODE_SYSTEMLINK), "both modes unlock");
    Check(!fmt::ModeUnlocks(fmt::MODE_OFF) && !fmt::ModeUnlocks(fmt::MODE_OTHER), "off and other do not unlock");

    // The weaponRank read: exactly getplayerdata( "weaponRank", <weapon> ).
    Check(fmt::IsWeaponRankRead(2, "weaponRank"), "weaponRank read");
    Check(fmt::IsWeaponRankRead(2, "weaponrank"), "weaponRank read, any case");
    Check(!fmt::IsWeaponRankRead(1, "weaponRank"), "the whole array is not answered");
    Check(!fmt::IsWeaponRankRead(3, "weaponRank"), "three parameters are not answered");
    Check(!fmt::IsWeaponRankRead(2, "weaponXP"), "weaponXP goes to the game");
    Check(!fmt::IsWeaponRankRead(2, "weaponRankX"), "no prefix match");
    Check(!fmt::IsWeaponRankRead(2, nullptr), "a non-string first parameter goes to the game");
    Check(!fmt::IsWeaponRankRead(1, "experience"), "experience goes to the game");

    // weaponRankTable: the stock layout (header, maxrank and class rows, then rank rows 0..30).
    Table stock;
    stock.columns = 42;
    stock.rows.push_back({"a0", "b1", "c2", "d3", "e4", "f5"});
    stock.rows.push_back({"maxrank", "30"});
    stock.rows.push_back({"weapon_assault", "30", "6", "7", "8", "9"});
    stock.rows.push_back({"weapon_riot", "9", "38", "39", "40", "41"});
    for (int r = 0; r <= 30; ++r)
        stock.rows.push_back({std::to_string(r), "0", "0", "0", std::to_string(r), std::to_string(r + 1)});
    Check(stock.Highest() == 30, "stock table: 30");

    Table modded = stock;
    modded.rows.push_back({"31", "0", "0", "0", "40", "41"});
    Check(modded.Highest() == 40, "a mod's higher rank row is followed");

    Table classOnly;
    classOnly.columns = 6;
    classOnly.rows.push_back({"weapon_riot", "9", "38", "39", "40", "41"}); // class rows do not count
    Check(classOnly.Highest() == fmt::FALLBACK_WEAPON_RANK, "no rank row: fallback");

    Table narrow;
    narrow.columns = 4;
    narrow.rows.push_back({"1", "2", "3", "4"});
    Check(narrow.Highest() == fmt::FALLBACK_WEAPON_RANK, "too few columns: fallback");

    Table huge;
    huge.columns = 6;
    huge.rows.push_back({"1", "0", "0", "0", "999", "0"});
    Check(huge.Highest() == 255, "clamped to the player data byte");

    Table empty;
    empty.columns = 6;
    Check(empty.Highest() == fmt::FALLBACK_WEAPON_RANK, "empty table: fallback");

    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
