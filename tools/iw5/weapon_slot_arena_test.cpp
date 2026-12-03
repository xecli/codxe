// Host test of the Create-a-Class list copies' memory (weapon_packs_format.h SlotArena and ReconcileFills): a boot
// fill under the title floor, the frontend menus loaded again (new menu instances) with fewer free title pages, a
// refill that must reuse the blocks already taken, a second reload, and a reload that keeps some menus. Build and run
// on a desktop, from the repository root:
//   g++ -std=c++11 -Wall -Wextra -Isrc/game/iw5/mp/components tools/iw5/weapon_slot_arena_test.cpp -o test.exe
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "weapon_packs_format.h"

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

// The title pool as weapon_packs.cpp sees it: free 4 KB pages, the 64-page floor, 16 KB blocks.
const unsigned FLOOR = 64, BLOCK = 16 * 1024, BLOCKS = 16;
static unsigned g_pages = 0;
static unsigned g_newBlocks = 0;
static std::vector<char *> g_owned;

static char *NewBlock(void *, const char **why)
{
    if (g_pages < FLOOR + BLOCK / 4096u)
    {
        *why = "title memory is low";
        return nullptr;
    }
    g_pages -= BLOCK / 4096u;
    ++g_newBlocks;
    char *b = new char[BLOCK];
    g_owned.push_back(b);
    return b;
}

typedef wp::SlotArena<BLOCKS, BLOCK> Arena;
static Arena g_arena;
static wp::SlotFill g_fills[48];
static unsigned g_fillCount = 0;
static wp::SlotWrite g_writes[384];
static unsigned g_writeCount = 0;

// A menu instance: the 13 fields one slot copy writes (each to one of its copied pieces).
struct Menu
{
    uint32_t field[13];
    int list; // which list it is (0..5 the Create-a-Class lists, 6..11 the _gamesettings ones)
};
static std::vector<Menu *> g_menus;
static std::vector<Menu *> g_freed;

static Menu *NewMenu(int list)
{
    Menu *m = new Menu;
    for (unsigned i = 0; i < 13; ++i)
        m->field[i] = 0x1000u + static_cast<uint32_t>(list) * 16u + i; // the stock values
    m->list = list;
    return m;
}

static uint32_t Value(const void *p)
{
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
}

// One list's fill, as FillMenu does it: the floor check before the copy (only when it needs a new block), every piece
// allocated first (each marked with the list's number), written only when nothing failed, else rewound.
static bool FillList(Menu *m, std::string &why)
{
    if (g_pages < FLOOR && !g_arena.OwnedFree())
    {
        why = "title memory is low (checked before the copy)";
        return false;
    }
    const Arena::Mark mark = g_arena.Here();
    void *pieces[13];
    const char *w = nullptr;
    for (unsigned i = 0; i < 13; ++i)
    {
        const unsigned bytes = i == 12 ? 1920u : 1912u; // 24864 bytes, as one console copy
        pieces[i] = g_arena.Alloc(bytes, NewBlock, nullptr, &w);
        if (!pieces[i])
        {
            g_arena.Rewind(mark);
            why = w ? w : "?";
            return false;
        }
        std::memset(pieces[i], 0x40 + m->list, bytes);
    }
    wp::SlotFill &f = g_fills[g_fillCount++];
    f.menu = Value(m);
    f.writeFirst = g_writeCount;
    f.writeCount = 13;
    for (unsigned i = 0; i < 13; ++i)
    {
        wp::SlotWrite &x = g_writes[g_writeCount++];
        x.field = &m->field[i];
        x.stock = m->field[i];
        x.value = Value(pieces[i]);
        m->field[i] = x.value;
    }
    f.field = g_writes[f.writeFirst].field;
    f.value = g_writes[f.writeFirst].value;
    f.weapon = static_cast<unsigned>(m->list % 3);
    return true;
}

// The menus as ApplyMenus sees them: reconcile the earlier fills, then fill every list not filled.
static int Look(unsigned &filled, unsigned &refused)
{
    bool alive[48];
    for (unsigned i = 0; i < g_fillCount; ++i)
    {
        bool freed = false;
        for (size_t k = 0; k < g_freed.size(); ++k)
            freed = freed ||
                    (reinterpret_cast<uintptr_t>(g_fills[i].field) >= reinterpret_cast<uintptr_t>(g_freed[k]) &&
                     reinterpret_cast<uintptr_t>(g_fills[i].field) < reinterpret_cast<uintptr_t>(g_freed[k]) + sizeof(Menu));
        alive[i] = !freed && *g_fills[i].field == g_fills[i].value; // (a freed menu reads as not in place)
    }
    const int change = wp::ReconcileFills(g_fills, g_fillCount, alive, g_writes, g_writeCount, g_arena);
    filled = refused = 0;
    for (size_t k = 0; k < g_menus.size(); ++k)
    {
        bool has = false;
        for (unsigned i = 0; i < g_fillCount; ++i)
            has = has || g_fills[i].menu == Value(g_menus[k]);
        if (has)
            continue;
        std::string why;
        if (FillList(g_menus[k], why))
            ++filled;
        else
            ++refused;
    }
    return change;
}

// Every live copy still holds its list's mark, every write record points into a live menu.
static void CheckLive(const std::string &when)
{
    for (unsigned i = 0; i < g_fillCount; ++i)
    {
        const wp::SlotFill &f = g_fills[i];
        Check(*f.field == f.value, when + ": fill still in place");
        const Menu *m = reinterpret_cast<const Menu *>(reinterpret_cast<const char *>(f.field) -
                                                       offsetof(Menu, field));
        for (unsigned j = 0; j < f.writeCount; ++j)
        {
            const wp::SlotWrite &x = g_writes[f.writeFirst + j];
            Check(x.field == &m->field[j], when + ": write record belongs to its fill's menu");
        }
    }
    unsigned sum = 0;
    for (unsigned i = 0; i < g_fillCount; ++i)
        sum += g_fills[i].writeCount;
    Check(sum == g_writeCount, when + ": no write record without a fill");
    for (unsigned w = 0; w < g_writeCount; ++w)
        for (size_t k = 0; k < g_freed.size(); ++k)
            Check(!(reinterpret_cast<uintptr_t>(g_writes[w].field) >= reinterpret_cast<uintptr_t>(g_freed[k]) &&
                    reinterpret_cast<uintptr_t>(g_writes[w].field) <
                        reinterpret_cast<uintptr_t>(g_freed[k]) + sizeof(Menu)),
                  when + ": no write record into a menu that is gone");
}

// The frontend menus loaded again: the listed menus are freed (their memory kept, rewritten to stock, as a zone
// reload at the same place would) and new instances take their place.
static void Reload(const std::vector<int> &replace)
{
    for (size_t k = 0; k < replace.size(); ++k)
    {
        Menu *old = g_menus[replace[k]];
        for (unsigned i = 0; i < 13; ++i)
            old->field[i] = 0x1000u + static_cast<uint32_t>(old->list) * 16u + i;
        g_freed.push_back(old);
        g_menus[replace[k]] = NewMenu(old->list);
    }
}

int main()
{
    g_arena.Clear();
    for (int l = 0; l < 12; ++l)
        g_menus.push_back(NewMenu(l));
    unsigned filled = 0, refused = 0;

    // Boot: 104 title pages free after the table copies (console run with the pack records at 10 pages).
    g_pages = 104;
    int change = Look(filled, refused);
    std::printf("boot: %u list(s) filled, %u left; %u blocks taken, %u bytes, %u title pages left\n", filled, refused,
                g_arena.taken, g_arena.bytes, g_pages);
    Check(change == 0, "boot: nothing to reconcile");
    Check(filled == 6 && refused == 6, "boot: the 6 Create-a-Class lists filled, the 6 _gamesettings ones left");
    Check(g_arena.taken == 10 && g_pages == 64, "boot: 10 blocks taken, 64 pages left (as on the console)");
    CheckLive("boot");
    const unsigned bootTaken = g_arena.taken, bootBytes = g_arena.bytes;
    std::vector<char *> bootBlocks(g_arena.blocks, g_arena.blocks + BLOCKS);

    // Nothing changed: a second look fills nothing and takes nothing.
    change = Look(filled, refused);
    Check(change == 0 && filled == 0 && g_arena.taken == bootTaken, "second look: nothing new");

    // Live and Private Match take 2 pages; then the frontend menus are loaded again (every list a new instance).
    g_pages = 62;
    std::vector<int> all;
    for (int l = 0; l < 12; ++l)
        all.push_back(l);
    for (int round = 1; round <= 2; ++round)
    {
        Reload(all);
        const unsigned before = g_newBlocks;
        change = Look(filled, refused);
        std::printf("reload %d: change %d, %u list(s) filled, %u left; %u blocks taken (%u new), %u bytes, %u title "
                    "pages\n",
                    round, change, filled, refused, g_arena.taken, g_newBlocks - before, g_arena.bytes, g_pages);
        Check(change == 1, "reload: every earlier fill is gone");
        Check(filled == 6, "reload: the same 6 lists filled again at 62 free title pages");
        Check(g_newBlocks == before && g_arena.taken == bootTaken && g_pages == 62,
              "reload: no new block (the blocks already taken are used again)");
        Check(g_arena.bytes == bootBytes, "reload: the same bytes as the boot fill");
        bool same = true;
        for (unsigned i = 0; i < BLOCKS; ++i)
            same = same && g_arena.blocks[i] == bootBlocks[i];
        Check(same, "reload: the same blocks");
        CheckLive("reload");
    }

    // A reload that keeps lists 0..2 and replaces 3..5 (and the _gamesettings menus).
    {
        std::vector<int> some;
        for (int l = 3; l < 12; ++l)
            some.push_back(l);
        Reload(some);
        change = Look(filled, refused);
        std::printf("partial reload at 62 pages: change %d, %u fill(s) kept, %u filled, %u left; %u blocks taken\n",
                    change, g_fillCount - filled, filled, refused, g_arena.taken);
        Check(change == 2, "partial reload: some fills kept");
        Check(g_fillCount - filled == 3, "partial reload: the 3 lists still in place are kept");
        Check(filled == 0, "partial reload at 62 pages: the new lists need new blocks and are left (the gone copies "
                           "stay until no fill is left)");
        CheckLive("partial reload");
        // More free title memory later: the new lists take new blocks under the floor.
        g_pages = 80;
        change = Look(filled, refused);
        std::printf("partial reload at 80 pages: %u filled, %u left; %u blocks taken, %u title pages\n", filled,
                    refused, g_arena.taken, g_pages);
        Check(filled >= 1 && g_pages >= FLOOR, "partial reload: lists filled with new blocks, floor kept");
        CheckLive("partial reload, more memory");
        // Then everything is loaded again: the slot memory starts from its first block, no new block.
        const unsigned taken = g_arena.taken, before = g_newBlocks;
        g_pages = 62;
        Reload(all);
        change = Look(filled, refused);
        std::printf("full reload after it: change %d, %u filled; %u blocks taken (%u new)\n", change, filled,
                    g_arena.taken, g_newBlocks - before);
        // (14 blocks are owned now, so the 6 lists and some _gamesettings lists fit)
        Check(change == 1 && filled >= 6 && g_newBlocks == before && g_arena.taken == taken,
              "full reload: the 6 lists again (and more in the extra blocks), no new block");
        CheckLive("full reload");
    }

    // The marks: every live copy's pieces hold their list's byte (no piece shared with another live copy).
    for (unsigned i = 0; i < g_fillCount; ++i)
    {
        const wp::SlotFill &f = g_fills[i];
        const Menu *m = reinterpret_cast<const Menu *>(reinterpret_cast<const char *>(f.field) -
                                                       offsetof(Menu, field));
        for (unsigned j = 0; j < f.writeCount; ++j)
        {
            const uint32_t v = g_writes[f.writeFirst + j].value;
            const char *piece = nullptr;
            for (size_t b = 0; b < g_owned.size() && !piece; ++b)
                for (unsigned off = 0; off < BLOCK && !piece; off += 8)
                    if (Value(g_owned[b] + off) == v)
                        piece = g_owned[b] + off;
            Check(piece && piece[0] == 0x40 + m->list && piece[1900] == 0x40 + m->list,
                  "live copy intact (" + std::to_string(m->list) + ")");
        }
    }

    // Teardown: every write still in place is put back.
    unsigned restored = 0;
    for (unsigned i = g_writeCount; i-- > 0;)
        if (*g_writes[i].field == g_writes[i].value)
        {
            *g_writes[i].field = g_writes[i].stock;
            ++restored;
        }
    Check(restored == g_writeCount, "teardown: every write record put back");

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
