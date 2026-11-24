#pragma once
#include <cstdint>
extern "C" const char *CategoryMapNameOriginal(int);
extern "C" const char *CategoryMapTextOriginal(unsigned, std::uint32_t, int, int, std::uint32_t);
extern "C" const char *CategoryMapInfoOriginal(const char *, const char *);
static const std::uint32_t CategoryMapNameOriginalWords[] = {0x7d8802a6u, 0x9181fff8u, 0x9421ffa0u, 0x3d60830du,
                                                             0xf8010040u, 0x3c008230u, 0x6000a0a0u, 0x7c0903a6u,
                                                             0xe8010040u, 0x4e800420u};
static const std::uint32_t CategoryMapTextOriginalWords[] = {0x7d8802a6u, 0x9181fff8u, 0x9421ffa0u, 0x2b060001u,
                                                             0xf8010040u, 0x3c008230u, 0x6000a300u, 0x7c0903a6u,
                                                             0xe8010040u, 0x4e800420u};
static const std::uint32_t CategoryMapInfoOriginalWords[] = {
    0x7d8802a6u, 0xfb01ffb8u, 0xfb21ffc0u, 0xfb41ffc8u, 0xfb61ffd0u, 0xfb81ffd8u, 0xfba1ffe0u,
    0xfbc1ffe8u, 0xfbe1fff0u, 0x9181fff8u, 0x9421ff60u, 0x7c791b78u, 0xf8010040u, 0x3c00822eu,
    0x6000d2d0u, 0x7c0903a6u, 0x3c00822eu, 0x6000d2c8u, 0x7c0803a6u, 0xe8010040u, 0x4e800420u};
// The map list's row routines (custom row after BONUS MAPS): count of map rows, row to map index, map name to row.
extern "C" int MapCountOriginal();
extern "C" int MapRowOriginal(int);
extern "C" int MapRowByNameOriginal(const char *);
static const std::uint32_t MapCountOriginalWords[] = {0x3d60836eu, 0x38600000u, 0x816b5ab4u, 0x894b0008u,
                                                      0x3d808230u, 0x618cf658u, 0x7d8903a6u, 0x4e800420u};
static const std::uint32_t MapRowOriginalWords[] = {0x7d8802a6u, 0x3d608255u, 0x616b82d0u, 0x7d6903a6u, 0x4e800421u,
                                                    0x9421ff70u, 0x3d60830du, 0xf8010040u, 0x3c008230u, 0x60009f90u,
                                                    0x7c0903a6u, 0xe8010040u, 0x4e800420u};
static const std::uint32_t MapRowByNameOriginalWords[] = {
    0x7d8802a6u, 0x3d608255u, 0x616b82d0u, 0x7d6903a6u, 0x4e800421u, 0x9421ff70u, 0x3d60830du,
    0xf8010040u, 0x3c008230u, 0x6000a138u, 0x7c0903a6u, 0xe8010040u, 0x4e800420u};
// 0x822ED1E0, the map image name by map name (the lobby background is "<image>_vote").
extern "C" const char *MapImageByNameOriginal(const char *);
static const std::uint32_t MapImageByNameOriginalWords[] = {
    0x7d8802a6u, 0xfb81ffd8u, 0xfba1ffe0u, 0xfbc1ffe8u, 0xfbe1fff0u, 0x9181fff8u, 0x9421ff80u, 0x7c7c1b78u, 0xf8010040u,
    0x3c00822eu, 0x6000d1f0u, 0x7c0903a6u, 0x3c00822eu, 0x6000d1e8u, 0x7c0803a6u, 0xe8010040u, 0x4e800420u};
// 0x822ECF08, the lobby map preview material by map index (custom maps outside the map table).
extern "C" int LobbyMapMaterialOriginal(int);
static const std::uint32_t LobbyMapMaterialOriginalWords[] = {0x7d8802a6u, 0x9181fff8u, 0xfbe1fff0u, 0x9421ffa0u,
                                                              0xf8010040u, 0x3c00822eu, 0x6000cf18u, 0x7c0903a6u,
                                                              0xe8010040u, 0x4e800420u};
