#pragma once
// Proven by actual XDKrev3 caller/callee COFF, not a PC ABI assumption.
typedef unsigned int CatalogNativeWord;
typedef char CatalogNativeWordMustBe32[(sizeof(CatalogNativeWord) == 4u) ? 1 : -1];
typedef int (*CatalogNativeCount)(unsigned client, float feeder);
typedef void (*CatalogNativeSelection)(unsigned client, float feeder, int row);
// r3client,r4item,f1feeder,r6row,r7column,r8/r9/r10 outputs,
// oldSP+54output,oldSP+5Cflagsoutput,f2auxiliary(last formal parameter).
typedef const char *(*CatalogNativeText)(unsigned client, CatalogNativeWord item, float feeder, int row, int column,
                                         CatalogNativeWord outR8, CatalogNativeWord outR9, CatalogNativeWord outR10,
                                         CatalogNativeWord outStack54, CatalogNativeWord outStack5C, float auxiliary);
extern "C" int CatalogCountOriginal(unsigned, float);
extern "C" void CatalogSelectionOriginal(unsigned, float, int);
extern "C" const char *CatalogTextOriginal(unsigned, CatalogNativeWord, float, int, int, CatalogNativeWord,
                                           CatalogNativeWord, CatalogNativeWord, CatalogNativeWord, CatalogNativeWord,
                                           float);
