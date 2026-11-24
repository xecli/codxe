// Fixed original continuations for the retained TU24 resident image.
// No dynamic patching, executable allocation, original helper calls or r0 loss.
// Compile as Xenon C++; verify linked bytes against static_hook_contract954.h.
extern "C" __declspec(naked) void FrameOriginal(int)
{
    __asm {
  mflr r12
  std r27,-48(r1)
  std r28,-40(r1)
  std r29,-32(r1)
  std r30,-24(r1)
  std r31,-16(r1)
  stw r12,-8(r1)
  stwu r1,-128(r1)
  lis r11,0x8217
  ori r11,r11,0x5ec0
  mtlr r11
  addi r11,r11,8
  mtctr r11
  lis r11,0x8271
  bctr
    }
}
extern "C" __declspec(naked) void StaticHeaderOriginal(void *, void *)
{
    __asm {
  mflr r12
  std r21,-96(r1)
  std r22,-88(r1)
  std r23,-80(r1)
  std r24,-72(r1)
  std r25,-64(r1)
  std r26,-56(r1)
  std r27,-48(r1)
  std r28,-40(r1)
  std r29,-32(r1)
  std r30,-24(r1)
  std r31,-16(r1)
  stw r12,-8(r1)
  stwu r1,-272(r1)
  mr r22,r4
            // +64 is private uninitialized storage in the newly allocated 272-byte frame.
            // It is not a saved-register slot below the caller's original stack pointer.
  std r0,64(r1)
  lis r0,0x821a
  ori r0,r0,0xc240
  mtctr r0
  lis r0,0x821a
  ori r0,r0,0xc238
  mtlr r0
  ld r0,64(r1)
  bctr
    }
}
extern "C" __declspec(naked) void StaticAuthOriginal(unsigned __int64)
{
    __asm {
  mflr r12
  stw r12,-8(r1)
  stwu r1,-96(r1)
  lis r11,0x8289
  std r0,64(r1)
  lis r0,0x821a
  ori r0,r0,0xd050
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
#if defined(IW5_NATIVE_PICKER)
#pragma code_seg(".text$z_party1048")
extern "C" __declspec(naked) void PartyStartOriginal()
{
    __asm {
  mflr r12
  stw r12,-8(r1)
  std r31,-16(r1)
  stwu r1,-96(r1)
  std r0,64(r1)
  lis r0,0x8217
  ori r0,r0,0x2ED0
  mtctr r0
  ld r0,64(r1)
  bctr
    }
}
#pragma code_seg()
#endif
