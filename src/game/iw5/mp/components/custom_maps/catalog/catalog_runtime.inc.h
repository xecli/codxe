// Included in selected profile's private namespace AFTER native category glue.
// Policy/ABI/immutable-word headers must be included outside all namespaces.
bool PickerCatalogScope(unsigned, std::uint32_t, native_picker::CatalogScope &);
bool PickerCatalogAcceptReady(const native_picker::CatalogScope &, const native_picker::CatalogEntry &, unsigned);
bool PickerCatalogAccept(const native_picker::CatalogScope &, const native_picker::CatalogEntry &, unsigned);
#if defined(_XBOX)
#include "catalog_bindings.inc.h"
#else
// HOST composition supplies an actual binding-result test double only.
bool PickerCatalogOriginalBinding();
#endif
// Entry 0: the compiled Test Room (custom start, pinned pair). Entries 1..: the usermaps folder scan, built once
// per launch on the frame thread before the page is published (PickerBuildCatalog); the page's catalog
// count is the number of entries. folder_scan.h has the rules.
const char PickerCatalogEmpty[] = "";
native_picker::CatalogEntry PickerCatalogEntries[ScanCatalogCap] = {};
ScanSlot PickerScanSlots[ScanCatalogCap];
std::uint32_t PickerScanMaterials[ScanCatalogCap];
unsigned PickerCatalogCount = 0u;
bool PickerCatalogBuilt = false;
native_picker::CatalogOps PickerCatalogOps = {};
__declspec(align(16)) unsigned char PickerCatalogStorage[(sizeof(native_picker::NativeCatalog) + 15u) & ~15u];
native_picker::NativeCatalog *PickerCatalog = 0;
bool PickerCatalogObserve(void *, unsigned client, std::uint32_t item, native_picker::CatalogScope &out)
{
    return PickerCatalogOriginalBinding() && PickerCatalogScope(client, item, out);
}
int PickerCatalogCountOriginal(void *, const native_picker::CatalogCountRequest &r)
{
    return PickerCatalogOriginalBinding() ? CatalogCountOriginal(r.client, r.feeder) : 0;
}
const char *PickerCatalogTextOriginal(void *, const native_picker::CatalogTextRequest &r)
{
    // Actual calibrated eleven-formal ABI: p54,p5C THEN auxiliary f2.
    // Native4096 default initializes final flags even when owned scope refuses.
    return PickerCatalogOriginalBinding()
               ? CatalogTextOriginal(r.client, r.item, r.feeder, r.row, r.column, r.outR8, r.outR9, r.outR10,
                                     r.outStack54, r.outStack5C, r.auxiliary)
               : 0;
}
void PickerCatalogSelectionOriginal(void *, const native_picker::CatalogSelectionRequest &r)
{
    if (PickerCatalogOriginalBinding())
        CatalogSelectionOriginal(r.client, r.feeder, r.row);
}
const char *PickerCatalogInfoOriginal(void *, const char *column, const char *map)
{
    return PickerCatalogOriginalBinding() ? PickerOriginalInfo(0, column, map) : 0;
}
bool PickerScannedAcceptReady(const native_picker::CatalogScope &, unsigned);
bool PickerScannedAccept(const native_picker::CatalogScope &, unsigned);
// Every catalog index is a scanned map (Test Room included): readiness and accept both go through the scanned accept.
bool PickerCatalogReady(void *, const native_picker::CatalogScope &s, const native_picker::CatalogEntry &e,
                        unsigned index)
{
    return PickerCatalogOriginalBinding() && PickerScannedAcceptReady(s, index);
    (void)e;
}
bool PickerCatalogAcceptEntry(void *, const native_picker::CatalogScope &s, const native_picker::CatalogEntry &e,
                              unsigned index)
{
    return PickerCatalogOriginalBinding() && PickerScannedAccept(s, index);
    (void)e;
}
bool InitializeCatalog()
{
    if (PickerCatalog)
        return true;
    // Lazy construction is owner-only and makes no engine calls. Stock callbacks
    // never depend on construction or this owner gate. The entries exist once the scan is built.
    if (!PickerCatalogBuilt || !PickerCatalogCount || !ServerOwner(0) || !PickerCatalogOriginalBinding())
        return false;
    PickerCatalogOps.user = 0;
    PickerCatalogOps.observe = PickerCatalogObserve;
    PickerCatalogOps.originalCount = PickerCatalogCountOriginal;
    PickerCatalogOps.originalText = PickerCatalogTextOriginal;
    PickerCatalogOps.originalSelection = PickerCatalogSelectionOriginal;
    PickerCatalogOps.originalInfo = PickerCatalogInfoOriginal;
    PickerCatalogOps.acceptReady = PickerCatalogReady;
    PickerCatalogOps.accept = PickerCatalogAcceptEntry;
    PickerCatalog = new (PickerCatalogStorage)
        native_picker::NativeCatalog(PickerCatalogEntries, PickerCatalogCount, PickerCatalogOps);
    return PickerCatalog->valid();
}
int PickerCatalogCountBody(unsigned client, float feeder)
{
    if (!PickerCatalogOriginalBinding())
        return 0;
    if (client || !native_picker::NativeCatalog::Custom(feeder))
        return CatalogCountOriginal(client, feeder);
    const native_picker::CatalogCountRequest request = {client, feeder};
    return InitializeCatalog() ? PickerCatalog->Count(request) : 0;
}
unsigned PickerSelectLines = 0u;
void PickerCatalogSelectionBody(unsigned client, float feeder, int row)
{
    if (!PickerCatalogOriginalBinding())
        return;
    if (client || !native_picker::NativeCatalog::Custom(feeder))
    {
        CatalogSelectionOriginal(client, feeder, row);
        // Map list (feeders 1 and 48): the row highlighted and the map name the game took for it
        // (ui_selectedFeederMap).
        std::uint32_t bits = 0;
        std::memcpy(&bits, &feeder, 4u);
        if (!client && (bits == 0x3F800000u || bits == 0x42400000u) && PickerSelectLines < 64u)
        {
            ++PickerSelectLines;
            native_picker::StartString selected = {};
            const bool ok = PickerCategoryString("ui_selectedFeederMap", 0x836EE58Cu, 63u, selected);
            char name[32] = {0};
            if (ok)
            {
                for (unsigned i = 0; i < 31u && selected.text[i]; ++i)
                    name[i] = (selected.text[i] >= 0x20 && selected.text[i] < 0x7F) ? selected.text[i] : '?';
            }
            DiagPrint("[codxe][IW5][CustomMaps] map-select feeder=%u row=%d selected=%s custom-row=%u\n",
                     bits == 0x3F800000u ? 1u : 48u, row, ok ? name : "-", PickerCustomRowActive() ? 1u : 0u);
        }
        return;
    }
    if (InitializeCatalog())
    {
        const native_picker::CatalogSelectionRequest request = {client, feeder, row};
        PickerCatalog->Highlight(request);
    }
}
const char *PickerCatalogTextBody(unsigned client, CatalogNativeWord item, float feeder, int row, int column,
                                  CatalogNativeWord p8, CatalogNativeWord p9, CatalogNativeWord p10,
                                  CatalogNativeWord p54, CatalogNativeWord p5C, float auxiliary)
{
    if (!PickerCatalogOriginalBinding())
        return 0;
    if (client || !native_picker::NativeCatalog::Custom(feeder) || !InitializeCatalog())
        return CatalogTextOriginal(client, item, feeder, row, column, p8, p9, p10, p54, p5C, auxiliary);
    const native_picker::CatalogTextRequest request = {client, item, feeder, row,       column, p8,
                                                       p9,     p10,  p54,    auxiliary, p5C};
    return PickerCatalog->Text(request);
}
extern "C" volatile unsigned LoaderAcceptDiag[4];
unsigned PickerAcceptLines = 0u;
void PickerCatalogAcceptCommand()
{
    ++LoaderAcceptDiag[0];
    if (!ServerOwner(0) || !InitializeCatalog())
    {
        if (PickerAcceptLines < 64u)
        {
            ++PickerAcceptLines;
            DiagPrint("[codxe][IW5][CustomMaps] accept n=%u refused owner-or-catalog\n", LoaderAcceptDiag[0]);
        }
        return;
    }
    for (unsigned i = 0; i < 8u; ++i)
        LoaderScopeDiag[i] = 0u;
    const native_picker::CatalogAction action = PickerCatalog->Accept();
    // action: 0 refused, 1 busy, 3 accepted. scope: the first refusing check of PickerCatalogAcceptReady (bits).
    if (PickerAcceptLines < 64u)
    {
        ++PickerAcceptLines;
        unsigned scope = 0u;
        for (unsigned i = 0; i < 8u; ++i)
            if (LoaderScopeDiag[i])
                scope |= 1u << i;
        DiagPrint("[codxe][IW5][CustomMaps] accept n=%u action=%u index=%u scope=%02X select=%u gate=%02X\n",
                 LoaderAcceptDiag[0], static_cast<unsigned>(action), PickerCatalog->selectedIndex(), scope,
                 LoaderAcceptDiag[2], LoaderSelectGate & 0xFFu);
    }
}
// 1678: service a deferred select. PickerCatalogAccept arms PickerPendingSelect when a press
// raced the menu repaint (NativeBusy). Here, on later frames, we re-attempt with the servicing flag set
// so a fresh NativeBusy does not extend the budget. The child catalog page stays open until Select
// succeeds and closes it, or the 3s budget expires.
unsigned PickerPendingServiceTick = 0u;
void PickerServicePendingSelect()
{
    if (!PickerPendingSelect)
        return;
    const unsigned now = static_cast<unsigned>(GetTickCount());
    if (static_cast<int>(now - PickerPendingDeadline) >= 0)
    {
        PickerPendingSelect = 0u;
        return;
    }
    if (PickerPendingServiceTick && static_cast<unsigned>(now - PickerPendingServiceTick) < 40u)
        return; // ~25 attempts/sec, not every 60fps frame
    PickerPendingServiceTick = now;
    if (!PickerObject || !InitializeCatalog())
        return;
    native_picker::CatalogScope scope = {};
    if (!PickerCatalogScope(0u, 0u, scope))
        return; // child catalog page not currently open; keep waiting within the budget
    PickerServicing = true;
    PickerCatalogAccept(scope, PickerCatalogEntries[0], 0u);
    PickerServicing = false;
}
// Set when the open CUSTOM MAPS page answered the hover column (an empty answer then stays empty).
bool PickerCatalogAnswered = false;
const char *PickerCatalogPresentationInfo(const char *column, const char *map)
{
    PickerCatalogAnswered = false;
    if (!PickerCatalogOriginalBinding())
        return 0;
    std::uint32_t connection = ~0u, client = ~0u;
    const bool frontend =
        ServerOwner(0) && Word(0x8271366Cu, connection) && !connection && Word(0x836E5AF8u, client) && !client;
    const bool presentation = column && (!std::strcmp(column, "longname") || !std::strcmp(column, "description") ||
                                         !std::strcmp(column, "mapimage"));
    if (frontend && presentation && InitializeCatalog())
    {
        // Explicit presentation scope, not an inferred caller identity. Underlay
        // Count/Text/Selection still use stock1/48; no selected-feeder Dvar writes.
        native_picker::CatalogScope scope = {};
        if (PickerCatalogScope(0u, 0u, scope))
        {
            ++LoaderMapInfoDiag[6];
            PickerCatalogAnswered = true;
            return PickerCatalog->Info(column, native_picker::NativeCatalog::PreviewSentinel());
        }
        // 1677: ONLY the CUSTOM MAPS category row (map == the "iw5_custom_maps" sentinel) gets the resident
        // category banner material (mw3.png). This hook sees every map's mapimage; 1676 returned the custom
        // material for all of them because it was not gated on the sentinel name. Every stock map and the
        // child Test Room preview (scope-open branch above) are left untouched.
        if (column && map && !std::strcmp(column, "mapimage") && !std::strcmp(map, "iw5_custom_maps"))
        {
            ++LoaderMapInfoDiag[1];
            ++LoaderMapInfoDiag[4];
            LoaderMapInfoDiag[5] = 0x6977355Fu;
            return "iw5_custom_maps_category";
        }
        return PickerCatalog->Info(column, map); // known custom zone metadata only; others original
    }
    ++LoaderMapInfoDiag[7];
    return PickerOriginalInfo(0, column, map);
}
