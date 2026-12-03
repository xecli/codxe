#pragma once

// Platform-neutral parts of the IW5 weapon packs (weapon_packs.cpp): the reader of a pack's weapons.json, the name
// rules a pack weapon must follow, the record of the player data entries packs were given (state file), the weapon
// enum with the pack entries, and the string rule used to fill a free Create-a-Class slot from a used one. Kept free
// of console types so it also compiles for a desktop host.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "overrides_format.h"

namespace iw5
{
namespace mp
{
namespace weapon_packs_format
{
const unsigned FIELD_CAPACITY = 64;
const unsigned STAT_COUNT = 5; // statsTable columns 22..26: accuracy, damage, range, fire rate, mobility
const unsigned ATTACHMENT_COUNT = 11; // statsTable columns 11..21: the Create-a-Class attachments
const unsigned ATTACHMENT_TEXT = 16;  // an attachmentTable name (column 4), at most 15 characters

// One weapon of weapons.json.
struct WeaponEntry
{
    char name[FIELD_CAPACITY];        // the weapon asset, ending in _mp (iw5_t6chicom_mp)
    char base[FIELD_CAPACITY];        // the name without _mp: the statsTable and player data name
    char category[FIELD_CAPACITY];    // statsTable column 2 (weapon_smg, weapon_assault, weapon_lmg, ...)
    char display[FIELD_CAPACITY];     // statsTable column 3: the localized name key
    char description[FIELD_CAPACITY]; // statsTable column 7: the localized description key (may be empty)
    char image[FIELD_CAPACITY];       // statsTable column 6: the menu picture material
    int stats[STAT_COUNT];
    bool hasStats;
    char attachments[ATTACHMENT_COUNT][ATTACHMENT_TEXT]; // attachmentTable names, in statsTable column order
    unsigned attachmentCount;
};

inline bool IsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// A small JSON reader for weapons.json: objects, arrays, strings (\" \\ \/ \n \t escapes; \u is refused), numbers,
// true, false and null. Only what the pack format needs is kept; everything else is read and skipped.
class JsonReader
{
  public:
    JsonReader(const char *text, size_t length) : p_(text), end_(text + length), error_(nullptr)
    {
    }

    const char *Error() const
    {
        return error_;
    }

    void SkipSpace()
    {
        while (p_ < end_ && IsSpace(*p_))
            ++p_;
    }

    bool Peek(char c)
    {
        SkipSpace();
        return p_ < end_ && *p_ == c;
    }

    bool Take(char c)
    {
        if (!Peek(c))
            return false;
        ++p_;
        return true;
    }

    bool Expect(char c, const char *error)
    {
        if (Take(c))
            return true;
        Fail(error);
        return false;
    }

    // A string into out (truncated refused: false with an error).
    bool String(char *out, size_t capacity)
    {
        if (!Expect('"', "a string was expected"))
            return false;
        size_t n = 0;
        while (p_ < end_ && *p_ != '"')
        {
            char c = *p_++;
            if (c == '\\')
            {
                if (p_ >= end_)
                    break;
                const char e = *p_++;
                c = e == 'n' ? '\n' : e == 't' ? '\t' : (e == '"' || e == '\\' || e == '/') ? e : '\0';
                if (!c)
                {
                    Fail("an escape other than \\\" \\\\ \\/ \\n \\t");
                    return false;
                }
            }
            if (static_cast<unsigned char>(c) < 0x20)
            {
                Fail("a control character in a string");
                return false;
            }
            if (out)
            {
                if (n + 1 >= capacity)
                {
                    Fail("a string longer than 63 characters");
                    return false;
                }
                out[n] = c;
            }
            ++n;
        }
        if (p_ >= end_)
        {
            Fail("a string has no end");
            return false;
        }
        ++p_;
        if (out)
            out[n] = '\0';
        return true;
    }

    bool Number(int &out)
    {
        SkipSpace();
        bool negative = false;
        if (p_ < end_ && *p_ == '-')
            negative = true, ++p_;
        if (p_ >= end_ || *p_ < '0' || *p_ > '9')
        {
            Fail("a number was expected");
            return false;
        }
        long value = 0;
        while (p_ < end_ && *p_ >= '0' && *p_ <= '9')
        {
            value = value * 10 + (*p_++ - '0');
            if (value > 1000000)
            {
                Fail("a number too large");
                return false;
            }
        }
        if (p_ < end_ && (*p_ == '.' || *p_ == 'e' || *p_ == 'E'))
        {
            Fail("a whole number was expected");
            return false;
        }
        out = static_cast<int>(negative ? -value : value);
        return true;
    }

    // A decimal number: [-]digits[.digits], no exponent (camos.json's periods and densities).
    bool Decimal(float &out)
    {
        SkipSpace();
        bool negative = false;
        if (p_ < end_ && *p_ == '-')
            negative = true, ++p_;
        if (p_ >= end_ || *p_ < '0' || *p_ > '9')
        {
            Fail("a number was expected");
            return false;
        }
        double value = 0.0;
        while (p_ < end_ && *p_ >= '0' && *p_ <= '9')
        {
            value = value * 10.0 + (*p_++ - '0');
            if (value > 1000000.0)
            {
                Fail("a number too large");
                return false;
            }
        }
        if (p_ < end_ && *p_ == '.')
        {
            ++p_;
            double scale = 0.1;
            while (p_ < end_ && *p_ >= '0' && *p_ <= '9')
            {
                value += (*p_++ - '0') * scale;
                scale *= 0.1;
            }
        }
        if (p_ < end_ && (*p_ == 'e' || *p_ == 'E'))
        {
            Fail("a number with an exponent");
            return false;
        }
        out = static_cast<float>(negative ? -value : value);
        return true;
    }

    // Any value, read and dropped.
    bool Skip(unsigned depth = 0)
    {
        if (depth > 16)
        {
            Fail("the file nests too deep");
            return false;
        }
        SkipSpace();
        if (p_ >= end_)
        {
            Fail("the file ends early");
            return false;
        }
        if (*p_ == '"')
            return String(nullptr, 0);
        if (*p_ == '{' || *p_ == '[')
        {
            const char close = *p_ == '{' ? '}' : ']';
            const bool object = *p_ == '{';
            ++p_;
            if (Take(close))
                return true;
            for (;;)
            {
                if (object && (!String(nullptr, 0) || !Expect(':', "':' was expected")))
                    return false;
                if (!Skip(depth + 1))
                    return false;
                if (Take(close))
                    return true;
                if (!Expect(',', "',' was expected"))
                    return false;
            }
        }
        if (*p_ == '-' || (*p_ >= '0' && *p_ <= '9'))
        {
            ++p_;
            while (p_ < end_ && ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' ||
                                 *p_ == '+' || *p_ == '-'))
                ++p_;
            return true;
        }
        static const char *const words[] = {"true", "false", "null"};
        for (unsigned i = 0; i < 3; ++i)
        {
            const size_t n = std::strlen(words[i]);
            if (static_cast<size_t>(end_ - p_) >= n && std::memcmp(p_, words[i], n) == 0)
            {
                p_ += n;
                return true;
            }
        }
        Fail("an unknown value");
        return false;
    }

    bool AtEnd()
    {
        SkipSpace();
        return p_ >= end_;
    }

    void Fail(const char *error)
    {
        if (!error_)
            error_ = error;
    }

  private:
    const char *p_;
    const char *end_;
    const char *error_;
};

inline bool EndsWith(const char *text, const char *suffix)
{
    const size_t a = std::strlen(text), b = std::strlen(suffix);
    return a >= b && std::strcmp(text + a - b, suffix) == 0;
}

// Why a weapon name cannot be a pack weapon, or null. The asset name ends in _mp; the rest (the base name) is what
// the statsTable and the player data use. The game's own weapon list (maps/mp/gametypes/_weapons.gsc) precaches each
// statsTable weapon as <first two parts>_mp when the base name holds "iw5_", else as <base>_mp, so a base name with
// "iw5_" may have only one more part.
inline const char *NameRefusal(const char *name)
{
    if (!name || !name[0])
        return "no name";
    const size_t n = std::strlen(name);
    if (n <= 3 || !EndsWith(name, "_mp"))
        return "the name does not end in _mp";
    for (const char *c = name; *c; ++c)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_'))
            return "the name has a character other than a-z, 0-9 and _";
    char base[FIELD_CAPACITY];
    if (n - 3 >= sizeof(base))
        return "the name is too long";
    std::memcpy(base, name, n - 3);
    base[n - 3] = '\0';
    if (!base[0] || base[0] == '_' || base[n - 4] == '_' || std::strstr(base, "__"))
        return "the name has an empty part";
    const char *iw5 = std::strstr(base, "iw5_");
    if (iw5)
    {
        if (iw5 != base)
            return "iw5_ must start the name";
        if (std::strchr(base + 4, '_'))
            return "after iw5_ the name may have no other _ (the game precaches iw5_<name>_mp)";
    }
    return nullptr;
}

inline void BaseOf(const char *name, char *out, size_t capacity)
{
    const size_t n = std::strlen(name);
    const size_t keep = n > 3 && EndsWith(name, "_mp") ? n - 3 : n;
    const size_t copy = keep < capacity ? keep : capacity - 1;
    std::memcpy(out, name, copy);
    out[copy] = '\0';
}

inline bool PlainKey(const char *s)
{
    if (!s[0])
        return false;
    for (; *s; ++s)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_' ||
              *s == '/' || *s == '-'))
            return false;
    return true;
}

// Reads weapons.json: {"weapons": [{"name", "category", "display", "image", "description"?, "stats"?,
// "attachments"?}, ...]}.
// Other keys are skipped. Returns false with an error for a file that is not in this form; a weapon with a bad
// field is still returned (refusal holds why), so the log can name it.
struct ParsedWeapon
{
    WeaponEntry entry;
    const char *refusal;
};

inline bool ParsePackJson(const char *text, size_t length, ParsedWeapon *out, unsigned capacity, unsigned &count,
                          const char *&error)
{
    count = 0;
    error = nullptr;
    JsonReader r(text, length);
    bool sawWeapons = false;
    if (!r.Expect('{', "the file is not a JSON object"))
    {
        error = r.Error();
        return false;
    }
    if (!r.Take('}'))
    {
        for (;;)
        {
            char key[FIELD_CAPACITY];
            if (!r.String(key, sizeof(key)) || !r.Expect(':', "':' was expected"))
                break;
            if (std::strcmp(key, "weapons") == 0)
            {
                sawWeapons = true;
                if (!r.Expect('[', "\"weapons\" is not a list"))
                    break;
                if (!r.Take(']'))
                {
                    for (;;)
                    {
                        ParsedWeapon w;
                        std::memset(&w, 0, sizeof(w));
                        if (!r.Expect('{', "a weapon is not an object"))
                            break;
                        if (!r.Take('}'))
                        {
                            for (;;)
                            {
                                char field[FIELD_CAPACITY];
                                if (!r.String(field, sizeof(field)) || !r.Expect(':', "':' was expected"))
                                    break;
                                char *target = std::strcmp(field, "name") == 0          ? w.entry.name
                                               : std::strcmp(field, "category") == 0    ? w.entry.category
                                               : std::strcmp(field, "display") == 0     ? w.entry.display
                                               : std::strcmp(field, "image") == 0       ? w.entry.image
                                               : std::strcmp(field, "description") == 0 ? w.entry.description
                                                                                         : nullptr;
                                if (target)
                                {
                                    if (!r.String(target, FIELD_CAPACITY))
                                        break;
                                }
                                else if (std::strcmp(field, "stats") == 0)
                                {
                                    if (!r.Expect('[', "\"stats\" is not a list"))
                                        break;
                                    unsigned k = 0;
                                    bool ok = true;
                                    while (ok && !r.Take(']'))
                                    {
                                        if (k && !r.Expect(',', "',' was expected"))
                                            ok = false;
                                        int v = 0;
                                        if (ok && !r.Number(v))
                                            ok = false;
                                        if (ok && k < STAT_COUNT)
                                            w.entry.stats[k] = v;
                                        ++k;
                                    }
                                    if (!ok)
                                        break;
                                    if (k != STAT_COUNT)
                                        w.refusal = "\"stats\" must have 5 numbers";
                                    w.entry.hasStats = k == STAT_COUNT;
                                }
                                else if (std::strcmp(field, "attachments") == 0)
                                {
                                    if (!r.Expect('[', "\"attachments\" is not a list"))
                                        break;
                                    unsigned k = 0;
                                    bool ok = true;
                                    while (ok && !r.Take(']'))
                                    {
                                        if (k && !r.Expect(',', "',' was expected"))
                                            ok = false;
                                        char name[FIELD_CAPACITY];
                                        if (ok && !r.String(name, sizeof(name)))
                                            ok = false;
                                        if (ok && k < ATTACHMENT_COUNT)
                                        {
                                            if (!w.refusal && (std::strlen(name) >= ATTACHMENT_TEXT || !PlainKey(name)))
                                                w.refusal = "an attachment is not an attachmentTable name (at most 15 "
                                                            "characters)";
                                            const size_t len = std::strlen(name);
                                            const size_t keep = len < ATTACHMENT_TEXT ? len : ATTACHMENT_TEXT - 1;
                                            std::memcpy(w.entry.attachments[k], name, keep);
                                            w.entry.attachments[k][keep] = 0;
                                        }
                                        ++k;
                                    }
                                    if (!ok)
                                        break;
                                    if (k > ATTACHMENT_COUNT && !w.refusal)
                                        w.refusal = "\"attachments\" has more than 11 names";
                                    w.entry.attachmentCount = k < ATTACHMENT_COUNT ? k : ATTACHMENT_COUNT;
                                }
                                else if (!r.Skip())
                                    break;
                                if (r.Take('}'))
                                    break;
                                if (!r.Expect(',', "',' was expected"))
                                    break;
                            }
                        }
                        if (r.Error())
                            break;
                        if (!w.refusal)
                            w.refusal = NameRefusal(w.entry.name);
                        if (!w.refusal && std::strncmp(w.entry.category, "weapon_", 7) != 0)
                            w.refusal = "the category is not a weapon_ class (weapon_smg, weapon_assault, ...)";
                        if (!w.refusal && !PlainKey(w.entry.display))
                            w.refusal = "no display key (a localized string name)";
                        if (!w.refusal && !PlainKey(w.entry.image))
                            w.refusal = "no image (the menu picture material)";
                        if (!w.refusal && w.entry.description[0] && !PlainKey(w.entry.description))
                            w.refusal = "the description is not a localized string name";
                        for (unsigned k = 0; !w.refusal && w.entry.hasStats && k < STAT_COUNT; ++k)
                            if (w.entry.stats[k] < 0 || w.entry.stats[k] > 100)
                                w.refusal = "a stat is not 0 to 100";
                        BaseOf(w.entry.name, w.entry.base, sizeof(w.entry.base));
                        if (count < capacity)
                            out[count] = w;
                        ++count;
                        if (r.Take(']'))
                            break;
                        if (!r.Expect(',', "',' was expected"))
                            break;
                    }
                }
            }
            else if (!r.Skip())
                break;
            if (r.Error())
                break;
            if (r.Take('}'))
                break;
            if (!r.Expect(',', "',' was expected"))
                break;
        }
    }
    if (!r.Error() && !r.AtEnd())
        r.Fail("text after the end of the object");
    if (!r.Error() && !sawWeapons)
        r.Fail("no \"weapons\" list");
    error = r.Error();
    return error == nullptr;
}

// The record of the player data entries given to pack weapons (codxe:\state\weapon_packs.txt): one line per entry,
// "<slot> <base name> <category>", slot 0 being the first entry after the game's own. A name keeps its slot for
// good, so a class saved with it reads the same weapon in a later launch, and the category tells which weapon a class
// falls back to while the pack is missing.
struct StateEntry
{
    char base[FIELD_CAPACITY];
    char category[FIELD_CAPACITY];
    bool used;
    // "clear": the weapon is no longer installed and a check of the local profile's classes found none using the
    // slot, so the slot may be given to another weapon.
    bool clear;
};

const unsigned MAX_SLOTS = 32;

// The next word of a line (skipping spaces) into out (FIELD_CAPACITY); false when there is none or it is too long.
inline bool Word(const char *&c, char *out)
{
    while (*c == ' ' || *c == '\t')
        ++c;
    size_t n = 0;
    while (*c && *c != ' ' && *c != '\t' && *c != '\r' && *c != '\n')
    {
        if (n + 1 >= FIELD_CAPACITY)
            return false;
        out[n++] = *c++;
    }
    out[n] = '\0';
    return n != 0;
}

// Reads the record into slots[0..MAX_SLOTS) (used marks the lines read). Lines that do not parse are left out.
// Returns the slot count (highest slot + 1).
inline unsigned ParseState(const char *text, size_t length, StateEntry *slots)
{
    for (unsigned i = 0; i < MAX_SLOTS; ++i)
        std::memset(&slots[i], 0, sizeof(slots[i]));
    unsigned count = 0;
    size_t at = 0;
    while (at < length)
    {
        size_t end = at;
        while (end < length && text[end] != '\n')
            ++end;
        char line[3 * FIELD_CAPACITY];
        const size_t n = end - at < sizeof(line) - 1 ? end - at : sizeof(line) - 1;
        std::memcpy(line, text + at, n);
        line[n] = '\0';
        at = end + 1;
        if (line[0] == '#')
            continue;
        unsigned slot = 0;
        char base[FIELD_CAPACITY], category[FIELD_CAPACITY];
        const char *c = line;
        bool digits = false;
        while (*c >= '0' && *c <= '9' && slot < 1000)
            slot = slot * 10 + static_cast<unsigned>(*c++ - '0'), digits = true;
        if (!digits || slot >= MAX_SLOTS || !Word(c, base) || !Word(c, category))
            continue;
        char asset[FIELD_CAPACITY + 4];
        const size_t bn = std::strlen(base);
        std::memcpy(asset, base, bn);
        std::memcpy(asset + bn, "_mp", 4);
        if (NameRefusal(asset) || std::strncmp(category, "weapon_", 7) != 0)
            continue;
        bool taken = false;
        for (unsigned i = 0; i < MAX_SLOTS; ++i)
            taken = taken || (slots[i].used && std::strcmp(slots[i].base, base) == 0);
        if (taken || slots[slot].used)
            continue;
        std::strcpy(slots[slot].base, base);
        std::strcpy(slots[slot].category, category);
        slots[slot].used = true;
        char flag[FIELD_CAPACITY];
        slots[slot].clear = Word(c, flag) && std::strcmp(flag, "clear") == 0;
        if (slot + 1 > count)
            count = slot + 1;
    }
    return count;
}

// The record's text; returns the length written (0 if it does not fit).
inline size_t FormatState(const StateEntry *slots, unsigned count, char *out, size_t capacity)
{
    size_t at = 0;
    const char header[] = "# CodXe IW5 weapon packs: <slot> <weapon> <category> [clear]. A saved class keeps the "
                          "slot of its weapon; delete this file only together with classes that use pack weapons.\r\n";
    if (sizeof(header) - 1 >= capacity)
        return 0;
    std::memcpy(out, header, sizeof(header) - 1);
    at = sizeof(header) - 1;
    for (unsigned i = 0; i < count && i < MAX_SLOTS; ++i)
    {
        if (!slots[i].used)
            continue;
        char line[3 * FIELD_CAPACITY + 8];
        size_t n = 0;
        if (i >= 10)
            line[n++] = static_cast<char>('0' + i / 10);
        line[n++] = static_cast<char>('0' + i % 10);
        line[n++] = ' ';
        const size_t bn = std::strlen(slots[i].base), cn = std::strlen(slots[i].category);
        std::memcpy(line + n, slots[i].base, bn);
        n += bn;
        line[n++] = ' ';
        std::memcpy(line + n, slots[i].category, cn);
        n += cn;
        if (slots[i].clear)
        {
            std::memcpy(line + n, " clear", 6);
            n += 6;
        }
        line[n++] = '\r';
        line[n++] = '\n';
        if (at + n >= capacity)
            return 0;
        std::memcpy(out + at, line, n);
        at += n;
    }
    out[at] = '\0';
    return at;
}

// The slot policy (codxe:\state\weapon_packs.txt keeps it between launches). active[0..n) are the weapons chosen to
// load, in order of preference; installed(base) says whether a weapon is in some pack folder (on or off). A slot
// stays with its weapon while that weapon is installed, active or not (a class saved with it reads the category's
// fallback while it is not active, and the weapon again when it comes back). An active weapon without a slot takes:
// 1. the lowest slot never used;
// 2. else the lowest slot marked clear: its weapon is not installed any more, and a check of the local profile's
//    classes found none that uses the slot (MarkClear), so no saved class can turn into the new weapon.
// Otherwise it gets none (slot -1). Slots past room are never given. Returns true when the record changed.
struct SlotRequest
{
    const char *base;
    const char *category;
    int slot; // out
};

template <class Installed>
bool AssignSlots(StateEntry *slots, unsigned &count, unsigned room, SlotRequest *active, unsigned n,
                 const Installed &installed)
{
    bool changed = false;
    if (room > MAX_SLOTS)
        room = MAX_SLOTS;
    for (unsigned k = 0; k < count && k < MAX_SLOTS; ++k)
        if (slots[k].used && slots[k].clear && installed(slots[k].base))
        {
            slots[k].clear = false; // installed again: the slot is its own again
            changed = true;
        }
    for (unsigned i = 0; i < n; ++i)
    {
        active[i].slot = -1;
        for (unsigned k = 0; k < count && k < MAX_SLOTS; ++k)
            if (slots[k].used && std::strcmp(slots[k].base, active[i].base) == 0)
                active[i].slot = k < room ? static_cast<int>(k) : -1;
    }
    for (unsigned i = 0; i < n; ++i)
    {
        if (active[i].slot >= 0)
            continue;
        bool held = false;
        for (unsigned k = 0; k < count && k < MAX_SLOTS; ++k)
            held = held || (slots[k].used && std::strcmp(slots[k].base, active[i].base) == 0);
        if (held)
            continue; // its slot is past room
        int pick = -1;
        for (unsigned k = 0; k < room && pick < 0; ++k)
            if (!slots[k].used)
                pick = static_cast<int>(k);
        for (unsigned k = 0; k < room && pick < 0; ++k)
            if (slots[k].used && slots[k].clear && !installed(slots[k].base))
                pick = static_cast<int>(k);
        if (pick < 0)
            continue;
        StateEntry &e = slots[pick];
        const size_t bn = std::strlen(active[i].base), cn = std::strlen(active[i].category);
        if (bn >= FIELD_CAPACITY || cn >= FIELD_CAPACITY)
            continue;
        std::memcpy(e.base, active[i].base, bn + 1);
        std::memcpy(e.category, active[i].category, cn + 1);
        e.used = true;
        e.clear = false;
        if (static_cast<unsigned>(pick) + 1 > count)
            count = static_cast<unsigned>(pick) + 1;
        active[i].slot = pick;
        changed = true;
    }
    return changed;
}

// After a check of the local profile's classes: referenced[k] tells whether some class uses slot k. A slot whose
// weapon is not installed becomes clear when no class uses it, and stops being clear when one does. Returns true
// when the record changed.
template <class Installed>
bool MarkClear(StateEntry *slots, unsigned count, const bool *referenced, const Installed &installed)
{
    bool changed = false;
    for (unsigned k = 0; k < count && k < MAX_SLOTS; ++k)
    {
        if (!slots[k].used || installed(slots[k].base))
            continue;
        const bool clear = !referenced[k];
        if (slots[k].clear != clear)
        {
            slots[k].clear = clear;
            changed = true;
        }
    }
    return changed;
}

// The weapon enum with the pack entries: the game's count entries (sorted by string, indices exactly 0..count-1, as
// the game keeps them) and one entry per slot, slot k at index count + k, named names[k]. A name that is already an
// entry is a fallback (the weapon a class with that slot falls back to while its pack is missing): the game reads an
// index by a linear search for it (TU24 0x82316400), so the slot reads as that weapon, and it finds a string by a
// binary search (0x82315E38), which must keep landing on the game's own entry so a class saved with that weapon
// keeps the game's index. Equal strings sit next to each other, and after sorting the index values of a run of equal
// strings are swapped so the position the binary search lands on holds the game's index.
// Refused (0) unless every slot fits in reserved, out and the stock entries are in the game's form.
inline int BuildWeaponEnum(const overrides_format::EnumEntry *entries, int count, int reserved, const char *const *names,
                           unsigned slots, overrides_format::EnumEntry *out, unsigned capacity)
{
    if (!entries || count <= 0 || count > 1023 || !out || static_cast<unsigned>(count) + slots > capacity ||
        count + static_cast<int>(slots) > reserved)
        return 0;
    unsigned seen[1024 / 32] = {};
    for (int i = 0; i < count; ++i)
    {
        const unsigned v = entries[i].index;
        if (!entries[i].string || v >= static_cast<unsigned>(count) || (seen[v / 32] >> (v % 32) & 1u))
            return 0;
        seen[v / 32] |= 1u << (v % 32);
        if (i && std::strcmp(entries[i - 1].string, entries[i].string) >= 0)
            return 0;
    }
    int n = count;
    for (int i = 0; i < count; ++i)
        out[i] = entries[i];
    for (unsigned k = 0; k < slots; ++k)
    {
        const char *name = names[k];
        if (!name || !name[0])
            return 0;
        // insertion after every entry not greater (a fallback goes after the game's entry of that name)
        int at = n;
        while (at > 0 && std::strcmp(out[at - 1].string, name) > 0)
            --at;
        for (int j = n; j > at; --j)
            out[j] = out[j - 1];
        out[at].string = name;
        out[at].index = static_cast<unsigned short>(count + static_cast<int>(k));
        ++n;
    }
    // Each run of equal strings: the binary search's landing position gets the lowest index (the game's own).
    for (int i = 0; i < n;)
    {
        int j = i + 1;
        while (j < n && std::strcmp(out[j].string, out[i].string) == 0)
            ++j;
        if (j - i > 1)
        {
            const int hit = overrides_format::FindEnumString(out, n, out[i].string);
            int low = i;
            for (int k = i; k < j; ++k)
                if (out[k].index < out[low].index)
                    low = k;
            if (hit >= i && hit < j && hit != low)
            {
                const unsigned short t = out[hit].index;
                out[hit].index = out[low].index;
                out[low].index = t;
            }
        }
        i = j;
    }
    return n;
}

// True when two enums hold the same entries: the same count, and entry by entry the same string and index (both in
// the game's sorted form). Another def's weapon enum (mp/recipes.def commonOption.weaponRestricted) gets the pack
// slots only when it is the player data's enum entry for entry, so a slot index means the same weapon in both.
inline bool SameEnumEntries(const overrides_format::EnumEntry *a, int countA, const overrides_format::EnumEntry *b,
                            int countB)
{
    if (!a || !b || countA <= 0 || countA != countB)
        return false;
    for (int i = 0; i < countA; ++i)
        if (!a[i].string || !b[i].string || a[i].index != b[i].index || std::strcmp(a[i].string, b[i].string) != 0)
            return false;
    return true;
}

// The string rule for filling a free menu slot from a used one. a is the used slot's string, b the free slot's string
// at the same place, t the used slot's weapon name. When b is a with every t taken out, the slot's string is a with
// every t replaced by the pack weapon's name (Fill). A string that differs otherwise belongs to its slot (its number,
// its position) and is kept. Returns: 0 keep b, 1 replace, -1 the slots do not match.
inline int SlotStringRule(const char *a, const char *b, const char *t)
{
    if (a == b)
        return 0;
    if (!a || !b)
        return -1;
    if (std::strcmp(a, b) == 0)
        return 0;
    const size_t tn = std::strlen(t);
    if (!tn || !std::strstr(a, t))
        return 0;
    // b must equal a without every t
    const char *p = a;
    const char *q = b;
    while (*p)
    {
        if (std::strncmp(p, t, tn) == 0)
        {
            p += tn;
            continue;
        }
        if (*p != *q)
            return -1;
        ++p, ++q;
    }
    return *q ? -1 : 1;
}

inline size_t ReplacedLength(const char *a, const char *t, const char *w)
{
    const size_t tn = std::strlen(t), wn = std::strlen(w);
    size_t n = 0;
    for (const char *p = a; *p;)
    {
        if (std::strncmp(p, t, tn) == 0)
            p += tn, n += wn;
        else
            ++p, ++n;
    }
    return n;
}

inline void Replace(const char *a, const char *t, const char *w, char *out)
{
    const size_t tn = std::strlen(t), wn = std::strlen(w);
    char *o = out;
    for (const char *p = a; *p;)
    {
        if (std::strncmp(p, t, tn) == 0)
        {
            std::memcpy(o, w, wn);
            o += wn;
            p += tn;
        }
        else
            *o++ = *p++;
    }
    *o = '\0';
}

// A menu item name of a numbered family, <prefix><number>: the length of the prefix and the number, or false.
inline bool NumberedName(const char *name, size_t &prefix, unsigned &number)
{
    if (!name)
        return false;
    const size_t n = std::strlen(name);
    size_t d = n;
    while (d > 0 && name[d - 1] >= '0' && name[d - 1] <= '9')
        --d;
    if (d == n || d == 0 || n - d > 3)
        return false;
    number = 0;
    for (size_t i = d; i < n; ++i)
        number = number * 10 + static_cast<unsigned>(name[i] - '0');
    prefix = d;
    return true;
}

// ---- Create-a-Class list copies: the slot memory and the fill records ----

// The slot memory: up to BLOCKS blocks of BLOCK bytes, handed out in order. A block is taken (newBlock) only the
// first time the copies reach it, and is kept. When no filled slot is left (the menus were loaded again), Reset hands
// the same blocks out again from the first one, so filling the same lists again takes no new memory.
template <unsigned BLOCKS, unsigned BLOCK> struct SlotArena
{
    typedef char *(*NewBlock)(void *user, const char **why);
    struct Mark
    {
        unsigned count, used, bytes;
    };
    char *blocks[BLOCKS];
    unsigned count; // blocks in use (the last one is being filled)
    unsigned used;  // bytes used in the last block in use
    unsigned taken; // blocks taken (blocks[0..taken-1]); never fewer than count
    unsigned bytes; // bytes handed out since the last Reset (rounded to 8)

    void Clear()
    {
        for (unsigned i = 0; i < BLOCKS; ++i)
            blocks[i] = nullptr;
        count = used = taken = bytes = 0;
    }
    void Reset()
    {
        count = used = bytes = 0;
    }
    Mark Here() const
    {
        Mark m = {count, used, bytes};
        return m;
    }
    void Rewind(const Mark &m)
    {
        count = m.count;
        used = m.used;
        bytes = m.bytes;
    }
    // Bytes the blocks already taken can still hand out, with no new block.
    unsigned OwnedFree() const
    {
        return (taken - count) * BLOCK + (count ? BLOCK - used : 0u);
    }
    void *Alloc(size_t n, NewBlock newBlock, void *user, const char **why)
    {
        n = (n + 7u) & ~static_cast<size_t>(7u);
        if (n > BLOCK)
        {
            *why = "a piece of the slot is larger than a block of the slot memory";
            return nullptr;
        }
        if (!count || used + n > BLOCK)
        {
            if (count >= BLOCKS)
            {
                *why = "the slot memory is used up";
                return nullptr;
            }
            if (!blocks[count])
            {
                blocks[count] = newBlock(user, why);
                if (!blocks[count])
                    return nullptr;
                ++taken;
            }
            ++count;
            used = 0;
        }
        void *p = blocks[count - 1] + used;
        used += static_cast<unsigned>(n);
        bytes += static_cast<unsigned>(n);
        return p;
    }
};

// Every field a filled slot wrote (put back at teardown when still in place).
struct SlotWrite
{
    uint32_t *field;
    uint32_t stock, value;
};
// One filled slot: its menu, the button item's first written field and value (to tell whether it is still in place),
// and its write records.
struct SlotFill
{
    uint32_t menu;
    uint32_t *field;
    uint32_t value;
    unsigned weapon;
    unsigned writeFirst, writeCount;
};

// What a new look at the menus does with the earlier fills (alive[i]: fill i is still in place).
//   0: every fill is still in place (or there was none and nothing is handed out): nothing changes.
//   1: no fill is left (the menus were loaded again): no record is kept and the slot memory is handed out again
//      from its first block (the copies were only reachable from the menus that are gone).
//   2: some fills are gone: their fill and write records are dropped (no record of a menu that is gone is kept); the
//      copies of the gone fills stay in the slot memory until no fill is left, since live copies sit between them.
template <class Arena>
inline int ReconcileFills(SlotFill *fills, unsigned &fillCount, const bool *alive, SlotWrite *writes,
                          unsigned &writeCount, Arena &arena)
{
    unsigned kept = 0;
    for (unsigned i = 0; i < fillCount; ++i)
        kept += alive[i] ? 1u : 0u;
    if (!kept)
    {
        const bool had = fillCount != 0 || arena.bytes != 0;
        fillCount = 0;
        writeCount = 0;
        arena.Reset();
        return had ? 1 : 0;
    }
    if (kept == fillCount)
        return 0;
    unsigned k = 0, w = 0;
    for (unsigned i = 0; i < fillCount; ++i)
    {
        if (!alive[i])
            continue;
        SlotFill f = fills[i];
        for (unsigned j = 0; j < f.writeCount; ++j)
            writes[w + j] = writes[f.writeFirst + j]; // w <= f.writeFirst: the records only move down
        f.writeFirst = w;
        w += f.writeCount;
        fills[k++] = f;
    }
    fillCount = k;
    writeCount = w;
    return 2;
}

// ---- the class script's weapon checks ----
//
// The stock class script (maps/mp/gametypes/_class, the scriptfile asset "255" of patch_mp) checks the weapons of a
// class before it gives them: the primary with one function, the secondary with another (gsc-tool names them
// _id_32A0 and _id_32A1). Each is a switch over the stock weapon names; any other name returns 0 and the class gets
// the class table's default weapon (row 10: M4A1, USP .45). The secondary check takes a primary weapon only with the
// Overkill perk (specialty_twoprimaries in perk slot 2 or 3, and scr_game_perks 1).
//
// CodXe IW5 lets these checks see a pack weapon as a stock weapon of its statsTable class (the stand-in below): the
// check then answers as it does for that class, Overkill included, and the class keeps the pack weapon's name, which
// the script turns into the weapon it gives (iw5_<name> -> iw5_<name>_mp, as for every stock iw5_ weapon).
//
// The script's bytecode as the TU24 patch_mp zone carries it: its length and the first bytes of each check (the
// parameters, the default of the last one, the switch on the weapon name). The loader writes string numbers into a
// switch's case table, not into these bytes.
struct ClassCheck
{
    unsigned offset; // in the script's bytecode
    unsigned char head[24];
    unsigned headLength;
    const char *what;
};
const char CLASS_SCRIPT[] = "255";
const int CLASS_SCRIPT_BYTECODE = 15146;
const unsigned CLASS_CHECK_COUNT = 2;
const ClassCheck CLASS_CHECKS[CLASS_CHECK_COUNT] = {
    // (weapon, showError): SafeCreateVariableFieldCached 0, 1; checkclearparams; if (!isdefined(showError))
    // showError = 1; switch (weapon)
    {0x2F18,
     {0x37, 0x00, 0x37, 0x01, 0x3C, 0x1D, 0x4B, 0x00, 0x0E, 0x78, 0x00, 0x03, 0x04, 0x01, 0x45, 0x1E, 0x96},
     17,
     "primary"},
    // (weapon, perk2, perk3, showError): the same with four parameters
    {0x3044,
     {0x37, 0x00, 0x37, 0x01, 0x37, 0x02, 0x37, 0x03, 0x3C, 0x1D, 0x4B, 0x00, 0x0E, 0x78, 0x00, 0x03, 0x04, 0x01, 0x45,
      0x20, 0x96},
     21,
     "secondary"},
};

// True when the bytecode is the script both checks were read from.
inline bool ClassChecksMatch(const unsigned char *bytecode, int length)
{
    if (!bytecode || length != CLASS_SCRIPT_BYTECODE)
        return false;
    for (unsigned i = 0; i < CLASS_CHECK_COUNT; ++i)
    {
        const ClassCheck &c = CLASS_CHECKS[i];
        if (c.offset + c.headLength > static_cast<unsigned>(length) ||
            std::memcmp(bytecode + c.offset, c.head, c.headLength) != 0)
            return false;
    }
    return true;
}

// The stock weapon a pack weapon of that statsTable class is checked as: one both checks list under the same
// answer as every stock weapon of the class (primaries: valid primary, secondary only with Overkill; pistols,
// machine pistols and launchers: secondary only). Null for a class the checks have no rule for.
inline const char *ClassCheckStandIn(const char *category)
{
    static const char *const map[][2] = {
        {"weapon_assault", "iw5_m4"},       {"weapon_smg", "iw5_mp5"},
        {"weapon_lmg", "iw5_m60"},          {"weapon_sniper", "iw5_msr"},
        {"weapon_shotgun", "iw5_spas12"},   {"weapon_pistol", "iw5_usp45"},
        {"weapon_machine_pistol", "iw5_fmg9"}, {"weapon_projectile", "rpg"},
    };
    for (unsigned i = 0; category && i < sizeof(map) / sizeof(map[0]); ++i)
        if (std::strcmp(map[i][0], category) == 0)
            return map[i][1];
    return nullptr;
}

// A pack weapon's base name (iw5_t6hamr) against a script string, letter case ignored.
inline bool SameWeaponName(const char *a, const char *b)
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

// The game's canonical strings (TU24 SL_ConvertToString 0x822B5120): entry n at table + 12 n, a header word and
// then the text; the header's low 16 bits are the reference count (0x822B5838 adds 1 to the whole word). When the
// check's parameter is swapped, the stand-in gains the reference the parameter holds (the game drops it when the
// check returns) and the pack weapon's string gives it up, only while another reference stays (the class keeps the
// name in a variable): it is never the last, so it is never freed here. Otherwise the reference is left (a leak of
// one, never a free).
inline bool RefDropKeepsOne(uint32_t header, uint32_t &next)
{
    if ((header & 0xFFFFu) <= 1u)
        return false;
    next = header - 1u;
    return true;
}

} // namespace weapon_packs_format
} // namespace mp
} // namespace iw5
