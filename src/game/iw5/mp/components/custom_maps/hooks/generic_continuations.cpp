#include "catalog_abi.h"
extern "C" __declspec(naked) int CatalogCountOriginal(unsigned, float)
{
    __asm {
 mflr r12
 std r29,-32(r1)
 std r30,-24(r1)
 std r31,-16(r1)
 stw r12,-8(r1)
 stfd fp31,-40(r1)
 stwu r1,-128(r1)
 std r0,64(r1)
 lis r0,0x822f
 ori r0,r0,0x6e90
 mtctr r0
 ld r0,64(r1)
 bctr
    }
}
extern "C" __declspec(naked) void CatalogSelectionOriginal(unsigned, float, int)
{
    __asm {
 mflr r12
 std r29,-32(r1)
 std r30,-24(r1)
 std r31,-16(r1)
 stw r12,-8(r1)
 stfd fp31,-40(r1)
 stwu r1,-128(r1)
 std r0,64(r1)
 lis r0,0x822f
 ori r0,r0,0x3ed8
 mtctr r0
 ld r0,64(r1)
 bctr
    }
}
extern "C" __declspec(naked) const char *CatalogTextOriginal(unsigned, CatalogNativeWord, float, int, int,
                                                             CatalogNativeWord, CatalogNativeWord, CatalogNativeWord,
                                                             CatalogNativeWord, CatalogNativeWord, float)
{
    __asm {
 mflr r12
 std r26,-56(r1)
 std r27,-48(r1)
 std r28,-40(r1)
 std r29,-32(r1)
 std r30,-24(r1)
 std r31,-16(r1)
 stw r12,-8(r1)
 stfd fp31,-64(r1)
 stwu r1,-160(r1)
 std r0,64(r1)
 lis r0,0x822f
 ori r0,r0,0x73a8
 mtctr r0
 ld r0,64(r1)
 bctr
    }
}
