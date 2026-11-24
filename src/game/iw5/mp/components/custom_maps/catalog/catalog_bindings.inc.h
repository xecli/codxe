bool PickerCatalogOriginalBinding()
{
    // Independent of page/artwork/party readiness. Every noncustom call forwards.
    if (!PickerPaintBindings())
        return false;
    const std::uint32_t sites[3] = {0x822F6E80u, 0x822F7398u, 0x822F3EC8u};
    const std::uint32_t targets[3] = {reinterpret_cast<std::uint32_t>(&LoaderCatalogCount),
                                      reinterpret_cast<std::uint32_t>(&LoaderCatalogText),
                                      reinterpret_cast<std::uint32_t>(&LoaderCatalogSelection)};
    for (unsigned i = 0; i < 3u; ++i)
        if (!Inside(targets[i], 4u) || !OwnedJump(sites[i], targets[i]))
            return false;
    const std::uint32_t count = reinterpret_cast<std::uint32_t>(&CatalogCountOriginal),
                        text = reinterpret_cast<std::uint32_t>(&CatalogTextOriginal),
                        selection = reinterpret_cast<std::uint32_t>(&CatalogSelectionOriginal);
    return Inside(count, sizeof(CatalogCountOriginalWords)) && Inside(text, sizeof(CatalogTextOriginalWords)) &&
           Inside(selection, sizeof(CatalogSelectionOriginalWords)) &&
           PickerExactRange(count, reinterpret_cast<const unsigned char *>(CatalogCountOriginalWords),
                            sizeof(CatalogCountOriginalWords)) &&
           PickerExactRange(text, reinterpret_cast<const unsigned char *>(CatalogTextOriginalWords),
                            sizeof(CatalogTextOriginalWords)) &&
           PickerExactRange(selection, reinterpret_cast<const unsigned char *>(CatalogSelectionOriginalWords),
                            sizeof(CatalogSelectionOriginalWords));
}
