#pragma once

// Desktop stand-in for src/pch.h, for host tests that compile src/image/xenos_texture.cpp: only the Xbox 360 SDK
// names that file uses (values from the SDK's d3d9gpu.h), with the fetch constant fields it reads.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

using std::max;
using std::min;

enum GPUENDIAN
{
    GPUENDIAN_NONE = 0,
    GPUENDIAN_8IN16 = 1,
    GPUENDIAN_8IN32 = 2,
    GPUENDIAN_16IN32 = 3,
};

enum GPUTEXTUREFORMAT
{
    GPUTEXTUREFORMAT_8 = 2,
    GPUTEXTUREFORMAT_8_8_8_8 = 6,
    GPUTEXTUREFORMAT_8_8 = 10,
    GPUTEXTUREFORMAT_DXT1 = 18,
    GPUTEXTUREFORMAT_DXT2_3 = 19,
    GPUTEXTUREFORMAT_DXT4_5 = 20,
    GPUTEXTUREFORMAT_DXN = 49,
    GPUTEXTUREFORMAT_DXT3A = 58,
    GPUTEXTUREFORMAT_DXT5A = 59,
};

struct D3DBaseTexture
{
    struct
    {
        uint32_t Pitch, DataFormat, Endian, BaseAddress, MipAddress, MaxMipLevel, PackedMips;
    } Format;
};
