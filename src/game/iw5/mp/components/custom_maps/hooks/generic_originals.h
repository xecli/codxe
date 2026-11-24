#pragma once
#include "catalog_abi.h"
static const unsigned int CatalogCountOriginalWords[] = {
    0x7d8802a6u, 0xfba1ffe0u, 0xfbc1ffe8u, 0xfbe1fff0u, 0x9181fff8u, 0xdbe1ffd8u, 0x9421ff80u,
    0xf8010040u, 0x3c00822fu, 0x60006e90u, 0x7c0903a6u, 0xe8010040u, 0x4e800420u};
static const unsigned int CatalogSelectionOriginalWords[] = {
    0x7d8802a6u, 0xfba1ffe0u, 0xfbc1ffe8u, 0xfbe1fff0u, 0x9181fff8u, 0xdbe1ffd8u, 0x9421ff80u,
    0xf8010040u, 0x3c00822fu, 0x60003ed8u, 0x7c0903a6u, 0xe8010040u, 0x4e800420u};
static const unsigned int CatalogTextOriginalWords[] = {
    0x7d8802a6u, 0xfb41ffc8u, 0xfb61ffd0u, 0xfb81ffd8u, 0xfba1ffe0u, 0xfbc1ffe8u, 0xfbe1fff0u, 0x9181fff8u,
    0xdbe1ffc0u, 0x9421ff60u, 0xf8010040u, 0x3c00822fu, 0x600073a8u, 0x7c0903a6u, 0xe8010040u, 0x4e800420u};
extern "C" int LoaderCatalogCount(unsigned, float);
extern "C" void LoaderCatalogSelection(unsigned, float, int);
extern "C" const char *LoaderCatalogText(unsigned, CatalogNativeWord, float, int, int, CatalogNativeWord,
                                         CatalogNativeWord, CatalogNativeWord, CatalogNativeWord, CatalogNativeWord,
                                         float);
static const unsigned int CatalogCountEntryWords[] = {0x7d8802a6u, 0x48261459u, 0xdbe1ffd8u, 0x9421ff80u};
static const unsigned int CatalogSelectionEntryWords[] = {0x7d8802a6u, 0x48264411u, 0xdbe1ffd8u, 0x9421ff80u};
static const unsigned int CatalogTextEntryWords[] = {0x7d8802a6u, 0x48260f35u, 0xdbe1ffc0u, 0x9421ff60u};
