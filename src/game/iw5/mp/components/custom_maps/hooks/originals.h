#pragma once
#include <cstdint>
extern "C" void FrameOriginal(int);
extern "C" void StaticHeaderOriginal(void *, void *);
extern "C" void StaticAuthOriginal(unsigned __int64);
static const std::uint32_t FrameOriginalWords[15] = {0x7D8802A6u, 0xFB61FFD0u, 0xFB81FFD8u, 0xFBA1FFE0u, 0xFBC1FFE8u,
                                                     0xFBE1FFF0u, 0x9181FFF8u, 0x9421FF80u, 0x3D608217u, 0x616B5EC0u,
                                                     0x7D6803A6u, 0x396B0008u, 0x7D6903A6u, 0x3D608271u, 0x4E800420u};
static const std::uint32_t HeaderOriginalWords[24] = {
    0x7D8802A6u, 0xFAA1FFA0u, 0xFAC1FFA8u, 0xFAE1FFB0u, 0xFB01FFB8u, 0xFB21FFC0u, 0xFB41FFC8u, 0xFB61FFD0u,
    0xFB81FFD8u, 0xFBA1FFE0u, 0xFBC1FFE8u, 0xFBE1FFF0u, 0x9181FFF8u, 0x9421FEF0u, 0x7C962378u, 0xF8010040u,
    0x3C00821Au, 0x6000C240u, 0x7C0903A6u, 0x3C00821Au, 0x6000C238u, 0x7C0803A6u, 0xE8010040u, 0x4E800420u};
static const std::uint32_t AuthOriginalWords[10] = {0x7D8802A6u, 0x9181FFF8u, 0x9421FFA0u, 0x3D608289u, 0xF8010040u,
                                                    0x3C00821Au, 0x6000D050u, 0x7C0903A6u, 0xE8010040u, 0x4E800420u};
#if defined(IW5_NATIVE_PICKER)
extern "C" void PartyStartOriginal();
static const std::uint32_t PartyStartOriginalWords[10] = {0x7D8802A6u, 0x9181FFF8u, 0xFBE1FFF0u, 0x9421FFA0u,
                                                          0xF8010040u, 0x3C008217u, 0x60002ED0u, 0x7C0903A6u,
                                                          0xE8010040u, 0x4E800420u};
#endif
