// Host test of the weapon packs' enum copies against the game's own definitions: the player data weapon enum
// (mp/playerdata.def weaponXP) and every match rules weapon enum (mp/recipes.def commonOption.weaponRestricted), read
// from the text form an asset dump writes. For each recipes def it checks the rule ApplyRecipes uses (the same entries
// as the player data's stock enum), builds the copy with BuildWeaponEnum and looks every name up the way the game's
// enum search does (TU24 0x8231F188, transcribed below): the pack names must be found at their slot indices and every
// stock name at its stock index. Build and run on a desktop, from the repository root:
//   g++ -std=c++11 -Wall -Wextra -Isrc/game/iw5/mp/components tools/iw5/weapon_enum_lookup_test.cpp -o test.exe
//   test.exe <dump>/mp/playerdata.def <dump>/mp/recipes.def
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "weapon_packs_format.h"

namespace fmt = iw5::mp::overrides_format;
namespace wp = iw5::mp::weapon_packs_format;

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool ok, const std::string &what)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        std::printf("FAIL %s\n", what.c_str());
    }
}

// The game's enum search (0x8231F188): count at +0, entries at +8; a binary search with an unsigned byte compare.
// Returns 1 and the position, or 0 (the caller then has no way out: that is the fault this test guards against).
static int GameEnumSearch(const fmt::EnumEntry *entries, int count, const char *key, int *position)
{
    int lo = 0, hi = count;
    while (lo < hi)
    {
        const int mid = (lo + hi) / 2;
        const unsigned char *a = reinterpret_cast<const unsigned char *>(key);
        const unsigned char *b = reinterpret_cast<const unsigned char *>(entries[mid].string);
        int d;
        for (;;)
        {
            d = static_cast<int>(*a) - static_cast<int>(*b);
            if (!*a || d)
                break;
            ++a, ++b;
        }
        if (d < 0)
            hi = mid;
        else if (d > 0)
            lo = mid + 1;
        else
        {
            *position = mid;
            return 1;
        }
    }
    *position = 0;
    return 0;
}

struct Enum
{
    std::string name;
    int reserve;
    std::vector<std::string> names; // in index order (as the dump writes them)
};
struct Def
{
    int version;
    std::map<std::string, Enum> enums;
    std::string text;
};

// The text form: "version N { ... enum(R) NAME { "a", "b", ... } ... struct ... }" per def.
static std::vector<Def> ReadDefs(const char *path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string all = ss.str();
    std::vector<Def> defs;
    size_t at = 0;
    for (;;)
    {
        size_t v = all.find("\nversion ", at);
        if (at == 0 && all.compare(0, 8, "version ") == 0)
            v = 0;
        if (v == std::string::npos)
            break;
        const size_t start = v + (v ? 1 : 0);
        size_t next = all.find("\nversion ", start + 8);
        Def d;
        d.version = std::atoi(all.c_str() + start + 8);
        d.text = all.substr(start, next == std::string::npos ? std::string::npos : next - start);
        size_t e = 0;
        while ((e = d.text.find("enum", e)) != std::string::npos)
        {
            const bool word = (e == 0 || d.text[e - 1] == ' ' || d.text[e - 1] == '\n') &&
                              (d.text[e + 4] == ' ' || d.text[e + 4] == '(');
            if (!word)
            {
                e += 4;
                continue;
            }
            size_t p = e + 4;
            Enum en;
            en.reserve = -1;
            if (d.text[p] == '(')
            {
                en.reserve = std::atoi(d.text.c_str() + p + 1);
                p = d.text.find(')', p) + 1;
            }
            while (d.text[p] == ' ')
                ++p;
            size_t q = p;
            while (q < d.text.size() && (isalnum(static_cast<unsigned char>(d.text[q])) || d.text[q] == '_'))
                ++q;
            en.name = d.text.substr(p, q - p);
            const size_t open = d.text.find('{', q), close = d.text.find('}', q);
            if (en.name.empty() || open == std::string::npos || close < open)
            {
                e = q;
                continue;
            }
            size_t s = open;
            while ((s = d.text.find('"', s + 1)) != std::string::npos && s < close)
            {
                const size_t t = d.text.find('"', s + 1);
                en.names.push_back(d.text.substr(s + 1, t - s - 1));
                s = t;
            }
            if (en.reserve < 0)
                en.reserve = static_cast<int>(en.names.size());
            d.enums[en.name] = en;
            e = close;
        }
        defs.push_back(d);
        if (next == std::string::npos)
            break;
        at = next;
    }
    return defs;
}

// The enum named in "<type> <property>[ENUM_X];".
static const Enum *EnumOf(const Def &d, const std::string &property)
{
    const size_t p = d.text.find(" " + property + "[");
    if (p == std::string::npos)
        return nullptr;
    const size_t a = p + property.size() + 2, b = d.text.find(']', a);
    std::map<std::string, Enum>::const_iterator it = d.enums.find(d.text.substr(a, b - a));
    return it == d.enums.end() ? nullptr : &it->second;
}

// The game's form: sorted by string (byte order), index = position in the dump.
static std::vector<fmt::EnumEntry> GameForm(const Enum &e)
{
    std::vector<fmt::EnumEntry> v;
    for (size_t i = 0; i < e.names.size(); ++i)
    {
        fmt::EnumEntry x;
        x.string = e.names[i].c_str();
        x.index = static_cast<unsigned short>(i);
        v.push_back(x);
    }
    std::sort(v.begin(), v.end(), [](const fmt::EnumEntry &a, const fmt::EnumEntry &b) {
        return std::strcmp(a.string, b.string) < 0;
    });
    return v;
}

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::printf("usage: %s <mp/playerdata.def> <mp/recipes.def>\n", argv[0]);
        return 2;
    }
    const std::vector<Def> player = ReadDefs(argv[1]), recipes = ReadDefs(argv[2]);
    Check(!player.empty() && !recipes.empty(), "both defs read");
    if (player.empty() || recipes.empty())
        return 1;
    const Enum *pe = EnumOf(player[0], "weaponXP");
    Check(pe && pe->names.size() == 92 && pe->reserve == 104, "player data weapon enum: 92 entries, reserve 104");
    if (!pe)
        return 1;
    const std::vector<fmt::EnumEntry> pstock = GameForm(*pe);
    const int pcount = static_cast<int>(pstock.size());

    // The slots of a console test (codxe:\state\weapon_packs.txt): the 3 loaded pack weapons by their base names,
    // the 9 slots whose pack is not loaded by their category fallbacks (as ApplyEnum logged them).
    const char *slots[12] = {"iw5_mp5",     "iw5_mp5",     "iw5_mp5",     "iw5_mp5",
                             "iw5_t6chicom", "iw5_mp5",     "iw5_barrett", "iw5_barrett",
                             "iw5_barrett", "iw5_barrett", "iw5_t6m8a1",  "iw5_t6hamr"};
    const struct
    {
        const char *name;
        int slot;
    } packs[3] = {{"iw5_t6chicom", 4}, {"iw5_t6m8a1", 10}, {"iw5_t6hamr", 11}};

    // The player data copy (as ApplyEnum builds it), for the record.
    std::vector<fmt::EnumEntry> pout(128);
    const int pn = wp::BuildWeaponEnum(pstock.data(), pcount, pe->reserve, slots, 12, pout.data(), 128);
    Check(pn == pcount + 12, "player data copy built (104 entries)");

    unsigned extended = 0;
    for (size_t d = 0; d < recipes.size(); ++d)
    {
        char label[96];
        std::snprintf(label, sizeof(label), "recipes def %u (version %d)", static_cast<unsigned>(d),
                      recipes[d].version);
        const Enum *re = EnumOf(recipes[d], "weaponRestricted");
        Check(re != nullptr, std::string(label) + ": weaponRestricted enum found");
        if (!re)
            continue;
        const std::vector<fmt::EnumEntry> rstock = GameForm(*re);
        const int rcount = static_cast<int>(rstock.size());
        const bool same = re->reserve == pe->reserve &&
                          wp::SameEnumEntries(rstock.data(), rcount, pstock.data(), pcount);
        std::printf("%s: %d entries, reserve %d, same as player data: %s\n", label, rcount, re->reserve,
                    same ? "yes" : "no");
        if (!same)
        {
            // ApplyRecipes leaves such a def as it is (logged). The game reads def 0 (the current version), so only
            // an older def may differ.
            Check(d != 0, std::string(label) + ": the def the game reads has the player data's entries");
            std::string extra;
            for (size_t i = 0; i < re->names.size(); ++i)
                if (std::find(pe->names.begin(), pe->names.end(), re->names[i]) == pe->names.end())
                    extra += " +" + re->names[i];
            for (size_t i = 0; i < pe->names.size(); ++i)
                if (std::find(re->names.begin(), re->names.end(), pe->names[i]) == re->names.end())
                    extra += " -" + pe->names[i];
            std::printf("  left as it is (older def):%s\n", extra.c_str());
            continue;
        }
        // The stock enum does not have the pack names: the game's search fails (the fault this test guards against).
        for (int k = 0; k < 3; ++k)
        {
            int at = 0;
            Check(!GameEnumSearch(rstock.data(), rcount, packs[k].name, &at),
                  std::string(label) + ": stock enum lacks " + packs[k].name);
        }
        std::vector<fmt::EnumEntry> out(104);
        const int n = wp::BuildWeaponEnum(rstock.data(), rcount, re->reserve, slots, 12, out.data(), 104);
        Check(n == rcount + 12, std::string(label) + ": copy built with 104 entries");
        if (n != rcount + 12)
            continue;
        ++extended;
        for (int i = 1; i < n; ++i)
            Check(std::strcmp(out[i - 1].string, out[i].string) <= 0, std::string(label) + ": copy sorted");
        unsigned found = 0;
        for (int k = 0; k < 3; ++k)
        {
            int at = 0;
            const bool ok = GameEnumSearch(out.data(), n, packs[k].name, &at) != 0;
            Check(ok && out[at].index == rcount + packs[k].slot,
                  std::string(label) + ": " + packs[k].name + " found at its slot index");
            found += ok ? 1u : 0u;
            if (d == 0)
                std::printf("  %s -> index %d (slot %d)\n", packs[k].name, ok ? out[at].index : -1, packs[k].slot);
        }
        for (int i = 0; i < rcount; ++i)
        {
            int at = 0;
            const bool ok = GameEnumSearch(out.data(), n, rstock[i].string, &at) != 0;
            Check(ok && out[at].index == rstock[i].index,
                  std::string(label) + ": stock " + rstock[i].string + " keeps its index");
            found += ok ? 1u : 0u;
        }
        // The same copy as the player data's (a slot index means the same weapon in both).
        bool match = true;
        for (int i = 0; i < n; ++i)
            match = match && out[i].index == pout[i].index && std::strcmp(out[i].string, pout[i].string) == 0;
        Check(match, std::string(label) + ": copy equals the player data copy");
        std::printf("  %u of %d names found by the game's search, indices unchanged\n", found, rcount + 3);
    }
    // The rule refuses a different enum (one name changed, or a different reserve).
    {
        std::vector<fmt::EnumEntry> other = pstock;
        other[5].string = "iw5_not_a_weapon";
        Check(!wp::SameEnumEntries(other.data(), pcount, pstock.data(), pcount), "a changed name is refused");
        Check(!wp::SameEnumEntries(pstock.data(), pcount - 1, pstock.data(), pcount), "a shorter enum is refused");
    }
    std::printf("%u of %u recipes defs extended; %d checks, %d failures\n", extended,
                static_cast<unsigned>(recipes.size()), g_checks, g_failures);
    return g_failures ? 1 : 0;
}
