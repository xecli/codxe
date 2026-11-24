// Included inside iw5_normal_file AFTER the anonymous namespace closes.
int StandaloneCatalogCount(unsigned client, float feeder)
{
    return PickerCatalogCountBody(client, feeder);
}
void StandaloneCatalogSelection(unsigned client, float feeder, int row)
{
    PickerCatalogSelectionBody(client, feeder, row);
}
const char *StandaloneCatalogText(unsigned client, CatalogNativeWord item, float feeder, int row, int column,
                                  CatalogNativeWord p8, CatalogNativeWord p9, CatalogNativeWord p10,
                                  CatalogNativeWord p54, CatalogNativeWord p5C, float auxiliary)
{
    return PickerCatalogTextBody(client, item, feeder, row, column, p8, p9, p10, p54, p5C, auxiliary);
}
