// Fixed TU24 originals for the three native category callbacks.
// Replay the displaced prologue, preserve r0, and resume the original function.
#include "category_originals.h"
extern "C" __declspec(naked) const char *CategoryMapNameOriginal(int)
{
    __asm {
  mflr r12
  stw r12,-8(r1)
  stwu r1,-96(r1)
  lis r11,0x830d
  std r0,64(r1)
  lis r0,0x8230
  ori r0,r0,0xa0a0
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
extern "C" __declspec(naked) const char *CategoryMapTextOriginal(unsigned, std::uint32_t, int, int, std::uint32_t)
{
    __asm {
  mflr r12
  stw r12,-8(r1)
  stwu r1,-96(r1)
  cmplwi cr6,r6,1
  std r0,64(r1)
  lis r0,0x8230
  ori r0,r0,0xa300
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
extern "C" __declspec(naked) const char *CategoryMapInfoOriginal(const char *, const char *)
{
    __asm {
  mflr r12
  std r24,-72(r1)
  std r25,-64(r1)
  std r26,-56(r1)
  std r27,-48(r1)
  std r28,-40(r1)
  std r29,-32(r1)
  std r30,-24(r1)
  std r31,-16(r1)
  stw r12,-8(r1)
  stwu r1,-160(r1)
  mr r25,r3
  std r0,64(r1)
  lis r0,0x822e
  ori r0,r0,0xd2d0
  mtctr r0
  lis r0,0x822e
  ori r0,r0,0xd2c8
  mtlr r0
  ld r0,64(r1)
  bctr
    }
}
// 0x8230F648 (map rows of the list): replay four instructions, resume at +0x10. r12 is not live there.
extern "C" __declspec(naked) int MapCountOriginal()
{
    __asm {
  lis r11,0x836e
  li r3,0
  lwz r11,0x5ab4(r11)
  lbz r10,8(r11)
  lis r12,0x8230
  ori r12,r12,0xf658
  mtctr r12
  bctr
    }
}
// 0x82309F80 (row to map index) and 0x8230A128 (map name to row) share one prologue: mflr r12; bl 0x825582D0
// (save r26..r31 and r12); stwu r1,-0x90(r1); lis r11,0x830d. The relative call is replayed as an absolute
// call through ctr (r11 is overwritten by the next replayed instruction); r0 is preserved as above.
extern "C" __declspec(naked) int MapRowOriginal(int)
{
    __asm {
  mflr r12
  lis r11,0x8255
  ori r11,r11,0x82d0
  mtctr r11
  bctrl
  stwu r1,-0x90(r1)
  lis r11,0x830d
  std r0,64(r1)
  lis r0,0x8230
  ori r0,r0,0x9f90
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
extern "C" __declspec(naked) int MapRowByNameOriginal(const char *)
{
    __asm {
  mflr r12
  lis r11,0x8255
  ori r11,r11,0x82d0
  mtctr r11
  bctrl
  stwu r1,-0x90(r1)
  lis r11,0x830d
  std r0,64(r1)
  lis r0,0x8230
  ori r0,r0,0xa138
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
// 0x822ED1E0: mflr r12; bl __savegprlr_28; stwu r1,-128(r1); mr r28,r3; resume at +0x10 with the link register the
// save call leaves (0x822ED1E8), as for the map-info site (r0 preserved as above).
extern "C" __declspec(naked) const char *MapImageByNameOriginal(const char *)
{
    __asm {
  mflr r12
  std r28,-40(r1)
  std r29,-32(r1)
  std r30,-24(r1)
  std r31,-16(r1)
  stw r12,-8(r1)
  stwu r1,-128(r1)
  mr r28,r3
  std r0,64(r1)
  lis r0,0x822e
  ori r0,r0,0xd1f0
  mtctr r0
  lis r0,0x822e
  ori r0,r0,0xd1e8
  mtlr r0
  ld r0,64(r1)
  bctr
    }
}
// 0x822ECF08: mflr r12; stw r12,-8(r1); std r31,-16(r1); stwu r1,-96(r1); resume at +0x10 (r0 preserved as above).
extern "C" __declspec(naked) int LobbyMapMaterialOriginal(int)
{
    __asm {
  mflr r12
  stw r12,-8(r1)
  std r31,-16(r1)
  stwu r1,-96(r1)
  std r0,64(r1)
  lis r0,0x822e
  ori r0,r0,0xcf18
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
