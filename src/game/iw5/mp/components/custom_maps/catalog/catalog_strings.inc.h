// Include immediately after catalog_runtime.inc.h in private namespace.
// Exact immutable source-owned pointers only. No range/string-content trust.
bool PickerCatalogStringPointer(std::uint32_t pointer)
{
    if (!pointer)
        return false;
    if (pointer ==
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(native_picker::NativeCatalog::PreviewSentinel())))
        return true;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
    {
        const native_picker::CatalogEntry &e = PickerCatalogEntries[i];
        const char *const strings[7] = {e.zone,       e.label,       e.description,   e.thumbnail,
                                        e.loadscreen, e.longnameKey, e.descriptionKey};
        for (unsigned j = 0; j < 7u; ++j)
            if (strings[j] && pointer == static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(strings[j])))
                return true;
    }
    return false;
}
// 1438: the category row's hover answers. Stock panes draw "@"+mapinfo(...), so these reach
// UI_SafeTranslateString (0x822F1588) and, being no localize keys, are copied into its single
// static fallback buffer 0x8375B0C0. Shared with menu_strings.inc.h (exact text only).
const char PickerHoverLongname[] = "Custom Maps";
const char PickerHoverDescription[] = "Imported Maps";
// Stage 2b: a scanned entry's hover keys (from its map.arena) reach the same buffer when the key is not loaded
// yet, and an entry without keys answers an empty text; both are the catalog's own strings.
bool PickerHoverCatalogText(std::uint32_t pointer)
{
    unsigned char first = 1;
    if (!Read(0, pointer, &first, 1u))
        return false;
    if (!first)
        return true;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
    {
        const native_picker::CatalogEntry &e = PickerCatalogEntries[i];
        // The display name and the plain description are catalog texts too.
        const char *const keys[4] = {e.longnameKey, e.descriptionKey, e.label, e.description};
        for (unsigned j = 0; j < 4u; ++j)
            if (keys[j] && keys[j][0] && EqualString(pointer, keys[j], std::strlen(keys[j]) + 1u))
                return true;
        if (e.zone && EqualString(pointer, e.zone, std::strlen(e.zone) + 1u))
            return true;
    }
    return false;
}
bool PickerHoverFallbackText(std::uint32_t pointer)
{
    return pointer == 0x8375B0C0u && (EqualString(pointer, PickerHoverLongname, sizeof(PickerHoverLongname)) ||
                                      EqualString(pointer, PickerHoverDescription, sizeof(PickerHoverDescription)) ||
                                      PickerHoverCatalogText(pointer));
}
// The preview string of the CUSTOM MAPS page (expression 4366) is the highlighted entry's thumbnail: exactly
// one of the catalog's own thumbnail pointers.
bool PickerCatalogThumbnailPointer(std::uint32_t pointer)
{
    if (!pointer)
        return false;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
        if (PickerCatalogEntries[i].thumbnail &&
            pointer == static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(PickerCatalogEntries[i].thumbnail)))
            return true;
    return false;
}
// The preview material drawn for a scanned entry: one of the materials resolved when the catalog was built.
bool PickerCatalogThumbnailMaterial(std::uint32_t material)
{
    if (!material)
        return false;
    for (unsigned i = 0; i < PickerCatalogCount && i < ScanCatalogCap; ++i)
        if (PickerScanMaterials[i] == material)
            return true;
    return false;
}
