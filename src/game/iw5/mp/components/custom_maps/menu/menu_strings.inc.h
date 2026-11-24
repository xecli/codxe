// Include after category/localization/catalog helpers inside private namespace.
// No private-expression evaluation. Exact source-specific native storage only.
#include "string_code.inc.h"
bool PickerNativeStringBusy = false;
struct PickerNativeStringScope
{
    PickerNativeStringScope()
    {
        PickerNativeStringBusy = true;
    }
    ~PickerNativeStringScope()
    {
        PickerNativeStringBusy = false;
    }

  private:
    PickerNativeStringScope(const PickerNativeStringScope &);
    PickerNativeStringScope &operator=(const PickerNativeStringScope &);
};
bool PickerNativeStringOwner()
{
    return PickerPaintIdentity(0) && PickerCatalogOriginalBinding();
}
bool PickerNativeStringCodeReady(unsigned group)
{
    if (!group)
        return false;
    for (unsigned i = 0; i < sizeof(PickerStringCodeWindows) / sizeof(PickerStringCodeWindows[0]); ++i)
    {
        const PickerStringCodeWindow &w = PickerStringCodeWindows[i];
        if ((w.groups & group) && !PickerExactRange(w.address, w.code, w.bytes))
            return false;
    }
    if (group == 32u)
    {
        std::uint32_t function = 0;
        if (!Word(0x836DA82Cu, function) || function != 0x822E9AE0u)
            return false;
    }
    return true;
}
bool PickerNativeStringNul(std::uint32_t pointer, unsigned cap)
{
    if (!pointer || !cap || cap > 1024u || std::uint64_t(pointer) + cap > 0x100000000ULL)
        return false;
    unsigned char first[1024], again[1024];
    unsigned end = 0;
    for (; end < cap; ++end)
    {
        if (!Read(0, pointer + end, first + end, 1u))
            return false;
        if (!first[end])
            break;
    }
    if (end == cap)
        return false;
    return Read(0, pointer, again, end + 1u) && !std::memcmp(first, again, end + 1u);
}
bool PickerNativeRingString(std::uint32_t pointer, std::uint32_t base, unsigned stride, unsigned slots,
                            std::uint32_t index)
{
    if (pointer < base || !stride || !slots || std::uint64_t(base) + std::uint64_t(stride) * slots > 0x100000000ULL)
        return false;
    const std::uint32_t offset = pointer - base;
    if (offset % stride || offset / stride >= slots)
        return false;
    std::uint32_t before = ~0u, after = ~0u;
    return Word(index, before) && before < slots && PickerNativeStringNul(pointer, stride) && Word(index, after) &&
           before == after;
}
bool PickerNativeEmptyString(std::uint32_t pointer)
{
    unsigned char byte = 1;
    return pointer == 0x820711A0u && Read(0, pointer, &byte, 1u) && !byte;
}
bool PickerNativeVaBase(std::uint32_t &out)
{
    out = 0;
    static const unsigned char code[] = {0x81, 0x6d, 0,    0,    0x39, 0x40, 0,    0x10, 0x54, 0x69, 0x10, 0x3a,
                                         0x7d, 0x0a, 0x58, 0x2e, 0x7c, 0x69, 0x40, 0x2e, 0x4e, 0x80, 0,    0x20};
    if (!PickerNativeStringOwner() || !PickerExactRange(0x822AF038u, code, sizeof(code)))
        return false;
    // Proven readonly leaf: current r13 thread TLS root -> native TLS value[1].
    typedef std::uint32_t (*GetValue)(unsigned);
    const std::uint32_t base = reinterpret_cast<GetValue>(0x822AF038u)(1u);
    if (!base || (base & 3u) || std::uint64_t(base) + 0x804u > 0x100000000ULL || !PickerNativeStringOwner() ||
        !PickerExactRange(0x822AF038u, code, sizeof(code)))
        return false;
    out = base;
    return true;
}
bool PickerNativeVaString(std::uint32_t pointer)
{
    std::uint32_t base = 0, after = 0;
    if (!PickerNativeVaBase(base) || !PickerNativeRingString(pointer, base, 1024u, 2u, base + 0x800u) ||
        !PickerNativeVaBase(after))
        return false;
    return base == after;
}
bool PickerNativeLocalString(const char *name, std::uint32_t pointer)
{
    if (!name)
        return false;
    std::uint32_t hash = 0;
    for (unsigned i = 0; name[i]; ++i)
        hash += static_cast<unsigned char>(name[i]) * (119u + i);
    unsigned slot = ((hash >> 8u) + hash) & 511u;
    for (unsigned visited = 0; visited < 512u; ++visited, slot = (slot + 1u) & 511u)
    {
        const std::uint32_t address = 0x836E6574u + slot * 12u;
        unsigned char before[12], after[12];
        if (!Read(0, address, before, sizeof(before)))
            return false;
        const std::uint32_t stored = Be32(before + 4u);
        if (!stored)
            return false;
        if (EqualString(stored, name, std::strlen(name) + 1u))
            return Be32(before) == 2u && Be32(before + 8u) == pointer && PickerNativeStringNul(pointer, 1024u) &&
                   Read(0, address, after, sizeof(after)) && !std::memcmp(before, after, sizeof(before)) &&
                   EqualString(stored, name, std::strlen(name) + 1u);
    }
    return false;
}
bool PickerNativeLocalizedKey(const char *name, std::uint32_t literal, std::uint32_t pointer)
{
    if (!name || !pointer)
        return false;
    const unsigned bytes = static_cast<unsigned>(std::strlen(name) + 1u);
    if (pointer == literal)
        return EqualString(pointer, name, bytes);
    // Native missing-translation fallback copies this exact finite source key.
    // 1438: the same buffer also receives the last missing hover answer drawn by the stock pane.
    if (pointer == 0x8375B0C0u)
        return EqualString(pointer, name, bytes) || PickerHoverFallbackText(pointer);
    typedef void *(*Find)(unsigned, const char *, int);
    const Find find = reinterpret_cast<Find>(0x821EEBF0u);
    if (!PickerCategoryBaseReady() || !PickerLocalizationCode())
        return false;
    const std::uint32_t found = reinterpret_cast<std::uint32_t>(find(25u, name, 0));
    if (!PickerCategoryBaseReady() || !PickerLocalizationCode() || !found || (found & 3u) || found > 0xFFFFFFF7u)
        return false;
    unsigned char before[8], after[8];
    if (!Read(0, found, before, sizeof(before)) || Be32(before) != pointer ||
        !EqualString(Be32(before + 4u), name, bytes) || !PickerNativeStringNul(pointer, 1024u))
        return false;
    if (!PickerCategoryBaseReady() || !PickerLocalizationCode())
        return false;
    const std::uint32_t current = reinterpret_cast<std::uint32_t>(find(25u, name, 0));
    return PickerCategoryBaseReady() && PickerLocalizationCode() && current == found &&
           Read(0, found, after, sizeof(after)) && !std::memcmp(before, after, sizeof(before)) &&
           EqualString(Be32(before + 4u), name, bytes) && PickerNativeStringNul(pointer, 1024u);
}
bool PickerNativeStringValue(unsigned source, std::uint32_t pointer)
{
    if (PickerNativeStringBusy || !pointer || !PickerNativeStringOwner())
        return false;
    unsigned group = 0;
    switch (source)
    {
    case 4339u:
        group = 1u;
        break;
    case 4346u:
        group = 2u;
        break;
    case 4353u:
        group = 4u;
        break;
    case 4360u:
        group = 8u;
        break;
    case 4682u:
    case 4690u:
        group = 16u;
        break;
    case 4383u:
    case 4397u:
        group = 32u;
        break;
    default:
        return false;
    }
    PickerNativeStringScope resolving;
    if (!PickerNativeStringCodeReady(group))
        return false;
    bool ready = false;
    if (group == 1u)
        ready = PickerNativeRingString(pointer, 0x836D6FC0u, 256u, 16u, 0x836D6BB0u);
    else if (group == 32u)
        ready = PickerNativeRingString(pointer, 0x836D7FC0u, 256u, 16u, 0x836D6BB8u);
    else if (group == 16u)
        ready = PickerNativeEmptyString(pointer) ||
                PickerNativeRingString(pointer, 0x836D43A8u, 1024u, 10u, 0x836D6BA8u) ||
                PickerNativeLocalString(source == 4682u ? "ui_a_button_action" : "ui_x_button_action", pointer);
    else
    {
        ready = PickerNativeEmptyString(pointer) || PickerNativeVaString(pointer);
        if (!ready && group == 4u)
            ready = PickerNativeLocalizedKey("MENU_WAITING_FOR_HOST_TO_START", 0x8202D3ACu, pointer);
        if (!ready && group == 8u)
            ready = PickerNativeLocalizedKey("MENU_SEARCHING_FOR_LOBBY", 0x82018218u, pointer) ||
                    PickerNativeLocalizedKey("MENU_NOSEARCHRESULTS", 0x82018250u, pointer);
    }
    // Recycled native ring ownership does not assert same expression contents.
    // Every source/opcode remains protected by the page's independent shadow.
    return ready && PickerNativeStringCodeReady(group) && PickerNativeStringOwner();
}
