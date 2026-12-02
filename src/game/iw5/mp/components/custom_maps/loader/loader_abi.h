#pragma once
#include <xtl.h>
// Minimal ABI subset of the actually selected CoD Xe xkelib.h; no plugin/game includes.
struct LoaderModule
{
    BYTE beforeImageBase[0x1c];
    PVOID imageBase;
    DWORD sizeOfNtImage;
    BYTE beforeChecksum[0x24];
    DWORD checksum;
    DWORD moduleLoadFlags;
    DWORD timestamp;
    BYTE tail[0x10];
};
C_ASSERT(sizeof(LoaderModule) == 0x64);
C_ASSERT(FIELD_OFFSET(LoaderModule, imageBase) == 0x1c);
C_ASSERT(FIELD_OFFSET(LoaderModule, checksum) == 0x48);
C_ASSERT(FIELD_OFFSET(LoaderModule, timestamp) == 0x50);
typedef void (*FinishExecutableLoad)(LoaderModule *, const char *);
extern "C"
{
    NTSYSAPI BOOL NTAPI MmIsAddressValid(PVOID);
    NTSYSAPI DWORD NTAPI XamGetCurrentTitleId(VOID);
    NTSYSAPI VOID NTAPI KeFlushCacheRange(PVOID, DWORD);
}
// DbgPrint is the queued CodxeDbgPrint, never the kernel export.
#include "common/debug_link.h"

#if defined(IW5_NATIVE_PICKER)
#include "../hooks/catalog_abi.h"
extern "C" int LoaderCatalogCount(unsigned, float);
extern "C" void LoaderCatalogSelection(unsigned, float, int);
extern "C" const char *LoaderCatalogText(unsigned, CatalogNativeWord, float, int, int, CatalogNativeWord,
                                         CatalogNativeWord, CatalogNativeWord, CatalogNativeWord, CatalogNativeWord,
                                         float);
#endif
