// Host test of the class weapon checks of the weapon packs (weapon_packs_format.h: ClassCheck, ClassCheckStandIn,
// SameWeaponName, RefDropKeepsOne; weapon_packs.cpp: ClassCheckFilter).
//
// The stock class script (maps/mp/gametypes/_class, patch_mp) checks a class's primary and secondary weapon with two
// switch functions and gives the class table's default weapon for any name they do not list. The test emulates both
// checks with their case lists as the TU24 patch zone has them, puts the CodXe filter in front of them and checks:
//   - every stand-in is listed, and answers as the stock weapons of its statsTable class;
//   - pack weapons pass where a stock weapon of their class passes (the primary; the secondary with Overkill), and
//     fail where it fails, so the class keeps the pack weapon or gets the default exactly as for a stock weapon;
//   - stock names, inactive pack weapons and unknown names reach the checks unchanged;
//   - the name the script gives is iw5_<name>_mp;
//   - the swap leaves every string's reference count as the game expects;
//   - the bytecode check accepts the script it was read from and refuses any other.
// With a path to the class script as the OAT dump writes it (name, compressedLen, len, bytecodeLen, zlib source,
// bytecode), its bytecode is checked as well.
//
// Build: g++ -std=c++11 -Wall -Wextra -Isrc/game/iw5/mp/components tools/iw5/weapon_class_check_test.cpp

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "weapon_packs_format.h"

namespace wp = iw5::mp::weapon_packs_format;

static unsigned g_checks = 0, g_failures = 0;

static void Check(bool ok, const char *what, const std::string &detail = std::string())
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        std::printf("FAIL: %s %s\n", what, detail.c_str());
    }
}

// The case lists of the two checks (gsc-tool disassembly of the patch_mp class script).
static const char *const PRIMARY[] = {
    "iw5_l96a1", "iw5_mg36",  "iw5_sa80",     "iw5_pecheneg", "iw5_mk46",    "iw5_m60",     "xm25",
    "iw5_spas12", "iw5_usas12", "iw5_aa12",   "iw5_striker",  "iw5_1887",    "iw5_ksg",     "iw5_as50",
    "iw5_msr",   "iw5_dragunov", "iw5_rsass", "iw5_barrett",  "iw5_ump45",   "iw5_pp90m1",  "iw5_p90",
    "iw5_m9",    "iw5_mp7",   "iw5_mp5",      "iw5_cm901",    "iw5_g36c",    "iw5_scar",    "iw5_mk14",
    "iw5_type95", "iw5_acr",  "iw5_fad",      "iw5_m16",      "iw5_ak47",    "riotshield",  "iw5_m4",
    "iw5_riotshieldjugg", "iw5_m60jugg"};
// Secondary check: these return 1 ...
static const char *const SECONDARY_ALWAYS[] = {
    "javelin",  "stinger", "iw5_smaw",       "rpg",          "iw5_fnfiveseven", "iw5_p99",
    "iw5_skorpion", "iw5_mp9", "iw5_fmg9",   "iw5_g18",      "iw5_mp412",       "iw5_deserteagle",
    "iw5_44magnum", "xm25",  "iw5_usp45jugg", "iw5_mp412jugg", "iw5_usp45",     "m320"};
// ... these only with scr_game_perks 1 and specialty_twoprimaries in perk slot 2 or 3.
static const char *const SECONDARY_OVERKILL[] = {
    "iw5_l96a1", "iw5_mg36",  "iw5_sa80",     "iw5_pecheneg", "iw5_mk46",   "iw5_m60",    "iw5_spas12",
    "iw5_usas12", "iw5_aa12", "iw5_striker",  "iw5_1887",     "iw5_ksg",    "iw5_as50",   "iw5_msr",
    "iw5_dragunov", "iw5_rsass", "iw5_barrett", "iw5_ump45",  "iw5_pp90m1", "iw5_p90",    "iw5_m9",
    "iw5_mp7",   "iw5_mp5",   "iw5_cm901",    "iw5_g36c",     "iw5_scar",   "iw5_mk14",   "iw5_type95",
    "iw5_acr",   "iw5_fad",   "iw5_m16",      "iw5_ak47",     "riotshield", "iw5_m4"};

template <size_t N> static bool Listed(const char *const (&list)[N], const std::string &name)
{
    for (size_t i = 0; i < N; ++i)
        if (name == list[i]) // a switch on canonical strings: exact
            return true;
    return false;
}

static bool ValidPrimary(const std::string &w)
{
    return Listed(PRIMARY, w);
}

static bool ValidSecondary(const std::string &w, const std::string &perk2, const std::string &perk3, int gamePerks)
{
    if (Listed(SECONDARY_ALWAYS, w))
        return true;
    if (Listed(SECONDARY_OVERKILL, w))
        return gamePerks == 1 && (perk2 == "specialty_twoprimaries" || perk3 == "specialty_twoprimaries");
    return false;
}

// The stock weapons of each statsTable class (mp/statsTable.csv column 2).
struct StockClass
{
    const char *category;
    std::vector<std::string> weapons;
};
static const std::vector<StockClass> &StockClasses()
{
    static const std::vector<StockClass> c = {
        {"weapon_assault",
         {"iw5_m4", "iw5_m16", "iw5_scar", "iw5_cm901", "iw5_type95", "iw5_g36c", "iw5_acr", "iw5_mk14", "iw5_ak47",
          "iw5_fad"}},
        {"weapon_smg", {"iw5_mp5", "iw5_ump45", "iw5_pp90m1", "iw5_p90", "iw5_m9", "iw5_mp7"}},
        {"weapon_lmg", {"iw5_sa80", "iw5_mg36", "iw5_pecheneg", "iw5_mk46", "iw5_m60"}},
        {"weapon_sniper", {"iw5_barrett", "iw5_l96a1", "iw5_dragunov", "iw5_as50", "iw5_rsass", "iw5_msr"}},
        {"weapon_shotgun", {"iw5_ksg", "iw5_1887", "iw5_striker", "iw5_aa12", "iw5_usas12", "iw5_spas12"}},
        {"weapon_pistol", {"iw5_usp45", "iw5_p99", "iw5_mp412", "iw5_44magnum", "iw5_fnfiveseven", "iw5_deserteagle"}},
        {"weapon_machine_pistol", {"iw5_g18", "iw5_fmg9", "iw5_mp9", "iw5_skorpion"}},
        // xm25 is a projectile weapon that the checks list as a primary; the launchers of the secondary list are the
        // class a pack launcher belongs to, so it is left out here (a pack launcher is checked as rpg).
        {"weapon_projectile", {"rpg", "iw5_smaw", "javelin", "stinger", "m320"}},
    };
    return c;
}

struct PackWeapon
{
    const char *base;
    const char *category;
    bool added;
};
static const PackWeapon PACK[] = {
    {"iw5_t6chicom", "weapon_smg", true},     {"iw5_t6m8a1", "weapon_assault", true},
    {"iw5_t6hamr", "weapon_lmg", true},       {"iw5_t6ballista", "weapon_sniper", true},
    {"iw5_t6ksg", "weapon_shotgun", true},    {"iw5_t6fiveseven", "weapon_pistol", true},
    {"iw5_t6kard", "weapon_machine_pistol", true}, {"iw5_t6smaw", "weapon_projectile", true},
    {"iw5_t6pdw57", "weapon_smg", false}, // installed, not active: never added
    {"iw5_t6shield", "weapon_riot", true}, // a class the checks have no rule for
};

// weapon_packs.cpp ClassCheckFilter, without the string table: the name the check sees.
static std::string Filter(const std::string &name)
{
    for (const PackWeapon &p : PACK)
    {
        if (!p.added || !wp::SameWeaponName(p.base, name.c_str()))
            continue;
        const char *standIn = wp::ClassCheckStandIn(p.category);
        return standIn ? standIn : name;
    }
    return name;
}

// The class script's part of giveLoadout: the checks, then the weapon given (buildWeaponName's base rule).
static std::string GivenPrimary(const std::string &classWeapon)
{
    const std::string kept = ValidPrimary(Filter(classWeapon)) ? classWeapon : "iw5_m4"; // class table row 10
    return kept.find("iw5_") != std::string::npos ? kept + "_mp" : kept;
}
static std::string GivenSecondary(const std::string &classWeapon, const std::string &perk2, const std::string &perk3,
                                  int gamePerks)
{
    const std::string kept =
        ValidSecondary(Filter(classWeapon), perk2, perk3, gamePerks) ? classWeapon : "iw5_usp45"; // row 10
    return kept.find("iw5_") != std::string::npos ? kept + "_mp" : kept;
}

static void TestStandIns()
{
    for (const StockClass &c : StockClasses())
    {
        const char *standIn = wp::ClassCheckStandIn(c.category);
        Check(standIn != nullptr, "stand-in for class", c.category);
        if (!standIn)
            continue;
        bool member = false;
        for (const std::string &w : c.weapons)
            member = member || w == standIn;
        Check(member, "stand-in is a stock weapon of its class", std::string(c.category) + " " + standIn);
        const std::string perks[][2] = {{"specialty_null", "specialty_null"},
                                        {"specialty_twoprimaries", "specialty_null"},
                                        {"specialty_null", "specialty_twoprimaries"},
                                        {"specialty_coldblooded", "specialty_quieter"}};
        for (const std::string &w : c.weapons)
        {
            Check(ValidPrimary(w) == ValidPrimary(standIn), "primary answer as the class's stock weapons",
                  std::string(c.category) + " " + w);
            for (const auto &p : perks)
                for (int gamePerks = 0; gamePerks <= 1; ++gamePerks)
                    Check(ValidSecondary(w, p[0], p[1], gamePerks) == ValidSecondary(standIn, p[0], p[1], gamePerks),
                          "secondary answer as the class's stock weapons", std::string(c.category) + " " + w);
        }
    }
    Check(wp::ClassCheckStandIn("weapon_riot") == nullptr, "no stand-in for the riot shield class");
    Check(wp::ClassCheckStandIn(nullptr) == nullptr, "no stand-in for no class");
    Check(wp::ClassCheckStandIn("WEAPON_LMG") == nullptr, "class names are exact (statsTable column 2)");
}

static void TestLoadouts()
{
    // The console case: HAMR primary, M8A1 secondary with Overkill (perk 2), scr_game_perks 1.
    Check(GivenPrimary("iw5_t6hamr") == "iw5_t6hamr_mp", "HAMR primary is given", GivenPrimary("iw5_t6hamr"));
    Check(GivenSecondary("iw5_t6m8a1", "specialty_twoprimaries", "specialty_null", 1) == "iw5_t6m8a1_mp",
          "M8A1 Overkill secondary is given");
    Check(GivenSecondary("iw5_t6m8a1", "specialty_null", "specialty_twoprimaries", 1) == "iw5_t6m8a1_mp",
          "M8A1 secondary with Overkill in perk slot 3 is given");
    // Where a stock primary fails, a pack primary fails the same way.
    Check(GivenSecondary("iw5_t6m8a1", "specialty_null", "specialty_null", 1) == "iw5_usp45_mp",
          "M8A1 secondary without Overkill gets the default, as iw5_m4 does");
    Check(GivenSecondary("iw5_m4", "specialty_null", "specialty_null", 1) == "iw5_usp45_mp",
          "stock M4A1 secondary without Overkill gets the default");
    Check(GivenSecondary("iw5_t6m8a1", "specialty_twoprimaries", "specialty_null", 0) == "iw5_usp45_mp",
          "M8A1 secondary with scr_game_perks 0 gets the default");
    Check(GivenSecondary("iw5_t6chicom", "specialty_twoprimaries", "specialty_null", 1) == "iw5_t6chicom_mp",
          "Chicom Overkill secondary is given");
    Check(GivenPrimary("iw5_t6chicom") == "iw5_t6chicom_mp", "Chicom primary is given");
    Check(GivenPrimary("iw5_t6m8a1") == "iw5_t6m8a1_mp", "M8A1 primary is given");
    // Secondary classes.
    Check(GivenPrimary("iw5_t6fiveseven") == "iw5_m4_mp", "a pack pistol is no primary (as iw5_usp45)");
    Check(GivenSecondary("iw5_t6fiveseven", "specialty_null", "specialty_null", 1) == "iw5_t6fiveseven_mp",
          "a pack pistol secondary is given");
    Check(GivenSecondary("iw5_t6kard", "specialty_null", "specialty_null", 1) == "iw5_t6kard_mp",
          "a pack machine pistol secondary is given");
    Check(GivenSecondary("iw5_t6smaw", "specialty_null", "specialty_null", 0) == "iw5_t6smaw_mp",
          "a pack launcher secondary is given");
    Check(GivenPrimary("iw5_t6smaw") == "iw5_m4_mp", "a pack launcher is no primary (as rpg)");
    // Inactive pack weapons, unknown names, classes without a rule: refused as before.
    Check(GivenPrimary("iw5_t6pdw57") == "iw5_m4_mp", "an inactive pack weapon gets the default");
    Check(GivenPrimary("iw5_t6shield") == "iw5_m4_mp", "a pack weapon of a class without a rule gets the default");
    Check(GivenPrimary("iw5_nosuchgun") == "iw5_m4_mp", "an unknown name gets the default");
    Check(GivenPrimary("none") == "iw5_m4_mp", "none as a primary gets the default");
    // Letter case: the filter matches a pack name in any case.
    Check(Filter("IW5_T6HAMR") == "iw5_m60", "pack names match in any letter case");
    // Stock names are never changed, and keep their own answers.
    for (const char *w : PRIMARY)
    {
        Check(Filter(w) == w, "stock primary name unchanged", w);
        Check(GivenPrimary(w) == (std::string(w).find("iw5_") != std::string::npos ? std::string(w) + "_mp" : w),
              "stock primary is given as before", w);
    }
    for (const char *w : SECONDARY_ALWAYS)
        Check(Filter(w) == w, "stock secondary name unchanged", w);
    // The weapon name the script gives for every active pack weapon: iw5_<name>_mp, one '_' after iw5 (the
    // script's weapon class lookup takes the first two parts of the name).
    for (const PackWeapon &p : PACK)
    {
        const std::string base = p.base;
        Check(base.compare(0, 4, "iw5_") == 0 && base.find('_', 4) == std::string::npos,
              "pack base name has no '_' after iw5_", base);
    }
}

// The swap against a small string table: header word (low 16 bits the reference count), as the filter does it.
static void TestReferences()
{
    struct Entry
    {
        uint32_t header;
    };
    for (uint32_t packRefs = 1; packRefs <= 4; ++packRefs)
    {
        Entry pack = {0x0A010000u | packRefs};  // the class variable's references
        Entry standIn = {0x06020000u | 5u};     // held by the class script's case table and CodXe
        const uint32_t packBefore = pack.header, standInBefore = standIn.header;
        // The call pushes the class variable: the parameter takes a reference.
        ++pack.header;
        uint32_t param = 1; // 1: the pack name, 2: the stand-in
        // The filter: the stand-in gains the parameter's reference, the pack name gives it up while another stays.
        ++standIn.header;
        param = 2;
        uint32_t next = 0;
        bool dropped = wp::RefDropKeepsOne(pack.header, next);
        if (dropped)
            pack.header = next;
        // The check returns: the game drops the parameter's reference (now the stand-in's).
        if (param == 2)
            --standIn.header;
        Check(dropped, "the pack name's reference is given up (the class variable keeps one)");
        Check(pack.header == packBefore, "pack name reference count as before the call");
        Check(standIn.header == standInBefore, "stand-in reference count as before the call");
        Check((pack.header >> 16) == 0x0A01u, "pack name header's length and users untouched");
    }
    // A name with a single reference is never dropped to 0 (never freed by the filter).
    uint32_t next = 0;
    Check(!wp::RefDropKeepsOne(0x0A010001u, next), "a last reference is never given up");
    Check(!wp::RefDropKeepsOne(0x0A010000u, next), "no reference: nothing given up");
    Check(wp::RefDropKeepsOne(0x0A01FFFFu, next) && next == 0x0A01FFFEu, "a high count drops by one");
}

static std::vector<unsigned char> SyntheticScript()
{
    std::vector<unsigned char> b(wp::CLASS_SCRIPT_BYTECODE, 0x00);
    for (unsigned i = 0; i < wp::CLASS_CHECK_COUNT; ++i)
        std::memcpy(&b[wp::CLASS_CHECKS[i].offset], wp::CLASS_CHECKS[i].head, wp::CLASS_CHECKS[i].headLength);
    return b;
}

static void TestBytecodeCheck(const char *path)
{
    std::vector<unsigned char> b = SyntheticScript();
    Check(wp::ClassChecksMatch(b.data(), static_cast<int>(b.size())), "the script the checks were read from");
    Check(!wp::ClassChecksMatch(b.data(), static_cast<int>(b.size()) - 1), "another bytecode length is refused");
    Check(!wp::ClassChecksMatch(nullptr, static_cast<int>(b.size())), "no bytecode is refused");
    for (unsigned i = 0; i < wp::CLASS_CHECK_COUNT; ++i)
        for (unsigned k = 0; k < wp::CLASS_CHECKS[i].headLength; ++k)
        {
            std::vector<unsigned char> c = b;
            c[wp::CLASS_CHECKS[i].offset + k] ^= 0x01;
            Check(!wp::ClassChecksMatch(c.data(), static_cast<int>(c.size())), "a changed head byte is refused",
                  wp::CLASS_CHECKS[i].what);
        }
    // The two heads: the primary check takes two parameters, the secondary four, and both switch on the weapon.
    Check(wp::CLASS_CHECKS[0].head[wp::CLASS_CHECKS[0].headLength - 1] == 0x96 &&
              wp::CLASS_CHECKS[1].head[wp::CLASS_CHECKS[1].headLength - 1] == 0x96,
          "both heads end on the switch");
    if (!path)
        return;
    FILE *f = std::fopen(path, "rb");
    Check(f != nullptr, "class script dump opens", path);
    if (!f)
        return;
    std::vector<unsigned char> d;
    unsigned char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        d.insert(d.end(), buf, buf + n);
    std::fclose(f);
    const size_t nameEnd = std::find(d.begin(), d.end(), 0) - d.begin();
    Check(nameEnd + 13 <= d.size() && std::string(reinterpret_cast<const char *>(d.data())) == wp::CLASS_SCRIPT,
          "dump is the class script (asset 255)");
    if (nameEnd + 13 > d.size())
        return;
    auto le = [&](size_t at) {
        return static_cast<uint32_t>(d[at]) | static_cast<uint32_t>(d[at + 1]) << 8 |
               static_cast<uint32_t>(d[at + 2]) << 16 | static_cast<uint32_t>(d[at + 3]) << 24;
    };
    const uint32_t compressed = le(nameEnd + 1), bytecode = le(nameEnd + 9);
    const size_t at = nameEnd + 13 + compressed;
    Check(at + bytecode == d.size(), "dump layout: name, three lengths, source, bytecode");
    if (at + bytecode != d.size())
        return;
    Check(wp::ClassChecksMatch(&d[at], static_cast<int>(bytecode)), "the patch zone's class script matches");
    std::printf("class script dump: %u bytes of bytecode, primary check at 0x%X, secondary at 0x%X\n",
                static_cast<unsigned>(bytecode), wp::CLASS_CHECKS[0].offset, wp::CLASS_CHECKS[1].offset);
}

int main(int argc, char **argv)
{
    TestStandIns();
    TestLoadouts();
    TestReferences();
    TestBytecodeCheck(argc > 1 ? argv[1] : nullptr);
    std::printf("%u checks, %u failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
