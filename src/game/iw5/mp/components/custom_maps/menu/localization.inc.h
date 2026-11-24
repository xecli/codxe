// Included after category helpers; qualification only, never paint or Back.
bool PickerLocalizationResolving = false;
struct PickerLocalizationScope
{
    PickerLocalizationScope()
    {
        PickerLocalizationResolving = true;
    }
    ~PickerLocalizationScope()
    {
        PickerLocalizationResolving = false;
    }

  private:
    PickerLocalizationScope(const PickerLocalizationScope &);
    PickerLocalizationScope &operator=(const PickerLocalizationScope &);
};
bool PickerLocalizationCode()
{
    const MapValidationOps read = {0, MapRead};
    std::uint32_t getter = 0;
    static const unsigned char code[] = {0x81, 0x63, 0x00, 0x00, 0x80, 0x6b, 0x00, 0x04, 0x4e, 0x80, 0x00, 0x20};
    return !ValidateMapLookupCode(read).code && Word(0x825a37bcu, getter) && getter == 0x821ab360u &&
           PickerExactRange(getter, code, sizeof(code));
}
// The localize lookup answers, twice the same, for a key of the always-loaded code_post_gfx_mp zone. The key is the stock
// MENU_START_GAME_CAPS (code_post_gfx_mp), and only its name and a stable value are required (the text is language
// dependent, and a key of a usermap folder would exist only on a console that has that folder).
bool PickerLocalizationReady()
{
    if (PickerLocalizationResolving || !PickerCategoryBaseReady() || !PickerLocalizationCode())
        return false;
    PickerLocalizationScope scope;
    static const char *const names[] = {"MENU_START_GAME_CAPS"};
    typedef void *(*Find)(unsigned, const char *, int);
    const Find lookup = reinterpret_cast<Find>(0x821eebf0u);
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
    {
        if (!PickerCategoryBaseReady() || !PickerLocalizationCode())
            return false;
        const std::uint32_t found = reinterpret_cast<std::uint32_t>(lookup(25u, names[i], 0));
        if (!PickerCategoryBaseReady() || !PickerLocalizationCode() || !found || found > 0xfffffff7u)
            return false;
        unsigned char before[8], after[8];
        if (!Read(0, found, before, sizeof(before)))
            return false;
        const std::uint32_t value = Be32(before), name = Be32(before + 4u);
        if (!name || !value || !EqualString(name, names[i], std::strlen(names[i]) + 1u))
            return false;
        if (!PickerCategoryBaseReady() || !PickerLocalizationCode())
            return false;
        const std::uint32_t again = reinterpret_cast<std::uint32_t>(lookup(25u, names[i], 0));
        if (!PickerCategoryBaseReady() || !PickerLocalizationCode() || again != found ||
            !Read(0, found, after, sizeof(after)) || std::memcmp(before, after, sizeof(before)) ||
            !EqualString(name, names[i], std::strlen(names[i]) + 1u))
            return false;
    }
    return PickerCategoryBaseReady() && PickerLocalizationCode();
}
