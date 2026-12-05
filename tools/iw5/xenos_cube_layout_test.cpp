// Host test of the loose cube map writer of overrides.cpp: the face and level places of src/image/xenos_texture.cpp
// (GetLevelPlace with six faces, CalculateFaceStride, CalculateLinearChainSize, TileLevelRows) and the cube .dds
// reading of overrides_format.h (ParseDds, BuildDds), against textures laid out by OpenAssetTools'
// XenonImageConverter (<name>.xbox360.img: the 112-byte image record, then the texture as the console keeps it).
//
// For each <dds> <img> pair the test writes the file into an empty texture the way TileFromFile does (face after
// face in the file's order; each face's levels at its slice of the level, the packed tail too; the bytes swapped to
// the texture's byte order) and requires:
//   - every byte equal to the converter's texture;
//   - no block written twice (faces and levels do not overlap) and nothing written past the texture;
//   - the dump path (DumpImage: levels above the packed tail, face by face) reading every face and level back to the
//     file's bytes.
// The layout reference is the one the console showed: the mod.ff sky of parity test 7 (sky7.dds and its .img, built
// by the converter) replaced Dome's stock sky on the console with all six faces in place (2026-11-28). The other
// pairs come from cube_fixtures.py (noise in every block; one level and mip chains, DXT1, DXT5, A8R8G8B8) and the
// stock sky sky_sp_af_chase_ft as OpenAssetTools dumped it from mp_dome.
// It also checks the texture sizes of the four streamed sky shapes found in the 72 TU24 multiplayer map zones (every
// one a single stream part of one level): 1024x1024 and 512x512 and 128x128 DXT1, 32x32 A8R8G8B8.
//
// Build and run on a desktop, from the repository root:
//   g++ -std=c++11 -Wall -Wextra -Itools/iw5/host -Isrc -Isrc/game/iw5/mp/components
//       tools/iw5/xenos_cube_layout_test.cpp src/image/xenos_texture.cpp -o test.exe
//   test.exe <dds> <img> [<dds> <img> ...]
#include <cstdio>
#include <string>
#include <vector>

#include "pch.h"
#include "image/xenos_texture.h"
#include "overrides_format.h"

namespace fmt = iw5::mp::overrides_format;
namespace xt = image::xenos_texture;

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool ok, const char *what, const std::string &name)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        std::printf("FAIL: %s: %s\n", name.c_str(), what);
    }
}

static bool ReadFile(const char *path, std::vector<unsigned char> &out)
{
    FILE *f = std::fopen(path, "rb");
    if (!f)
        return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(size > 0 ? static_cast<size_t>(size) : 0u);
    const bool ok = size > 0 && std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

static uint32_t Be32(const unsigned char *p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

static uint32_t Swap32(uint32_t v)
{
    return (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24);
}

static uint32_t GpuOf(fmt::DdsFormat f)
{
    switch (f)
    {
    case fmt::DDS_DXT1:
        return GPUTEXTUREFORMAT_DXT1;
    case fmt::DDS_DXT3:
        return GPUTEXTUREFORMAT_DXT2_3;
    case fmt::DDS_DXT5:
        return GPUTEXTUREFORMAT_DXT4_5;
    case fmt::DDS_DXN:
        return GPUTEXTUREFORMAT_DXN;
    case fmt::DDS_A8R8G8B8:
        return GPUTEXTUREFORMAT_8_8_8_8;
    default:
        return 0;
    }
}

// The texture's fetch constant as the converter wrote it into the record (+0x1C, six words; the words are read in
// whichever byte order gives a cube).
struct Fetch
{
    uint32_t pitch, endian, mipAddress, maxMip;
    bool packed, cube;
};

static Fetch FetchOf(const unsigned char *record)
{
    uint32_t d[6];
    for (int i = 0; i < 6; ++i)
        d[i] = Be32(record + 0x1C + 4 * i);
    if (((d[5] >> 9) & 3u) != 3u)
        for (int i = 0; i < 6; ++i)
            d[i] = Swap32(d[i]);
    Fetch f;
    f.pitch = (d[0] >> 22) & 0x1FFu; // in 32-texel units, as texture.Format.Pitch
    f.endian = (d[1] >> 6) & 3u;
    f.maxMip = (d[4] >> 6) & 0xFu;
    f.cube = ((d[5] >> 9) & 3u) == 3u;
    f.packed = ((d[5] >> 11) & 1u) != 0;
    f.mipAddress = d[5] & 0xFFFFF000u;
    return f;
}

static void TestPair(const char *ddsPath, const char *imgPath)
{
    const std::string name = imgPath;
    std::vector<unsigned char> dds, img;
    Check(ReadFile(ddsPath, dds) && ReadFile(imgPath, img) && img.size() > 112, "files readable", name);
    if (dds.size() < 128 || img.size() <= 112)
        return;
    fmt::DdsInfo info;
    Check(fmt::ParseDds(dds.data(), dds.size(), info), "ParseDds accepts the cube .dds", name);
    Check(info.cube && info.faces == 6, "ParseDds: a cube with six faces", name);
    const unsigned char *record = img.data();
    const unsigned width = (record[0x40] << 8) | record[0x41], height = (record[0x42] << 8) | record[0x43];
    const Fetch fetch = FetchOf(record);
    Check(record[0x38] == 5 && fetch.cube, "the record is a cube (map type 5, cube dimension)", name);
    Check(width == info.width && height == info.height, "same size", name);
    const uint32_t gpu = GpuOf(info.format);
    Check(gpu == (Be32(record + 0x34) & 0x3Fu), "same format", name);
    if (width != info.width || height != info.height || !gpu)
        return;

    // The plan as PlanImage makes it for a loaded cube that is not streamed: the top level's six faces at the
    // pixels, the smaller levels after them (GetTextureMipBase with six faces), every level of the texture written.
    const unsigned levels = fetch.maxMip + 1u < info.mipCount ? fetch.maxMip + 1u : info.mipCount;
    const unsigned pitch = fetch.pitch;
    const bool packed = fetch.packed;
    std::vector<unsigned char> texture(img.size() - 112, 0), written((img.size() - 112) / 4 + 1, 0);
    D3DBaseTexture header = {};
    header.Format.Pitch = pitch;
    header.Format.DataFormat = gpu;
    const unsigned baseSize = xt::CalculateBaseSize(&header, width, height, 6u);
    unsigned char *const base = texture.data();
    unsigned char *const mips = levels > 1u ? base + baseSize : nullptr;
    if (levels > 1u)
        Check(fetch.mipAddress == baseSize, "the record's mip address is after the six faces of the top level", name);
    const unsigned chain = xt::CalculateLinearChainSize(info.width, info.height, info.mipCount, gpu);
    Check(chain && 128u + 6u * chain <= dds.size(), "the .dds holds six faces of its levels", name);
    const xt::TextureFormatInfo *formatInfo = xt::GetTextureFormatInfo(gpu);
    bool overlap = false, outside = false, layout = true;
    for (unsigned face = 0; face < 6u; ++face)
    {
        unsigned at = 128u + face * chain; // the face's first level in the file
        for (unsigned level = 0; level < levels; ++level)
        {
            const unsigned rowPitch = xt::CalculateLinearRowPitch(width, level, gpu);
            const unsigned linear = xt::CalculateLinearLevelSize(width, height, level, gpu);
            xt::LevelPlace place;
            if (!xt::GetLevelPlace(width, height, level, gpu, level ? 0u : pitch, packed, mips != nullptr, 6u, place))
            {
                layout = false;
                break;
            }
            const unsigned stride = xt::CalculateFaceStride(width, height, level, gpu, level ? 0u : pitch, packed);
            layout = layout && stride != 0;
            place.offset += face * stride;
            unsigned char *const block = place.inMips ? mips : base;
            const size_t held = texture.size() - static_cast<size_t>(block - base);
            std::vector<unsigned char> rows(dds.begin() + at, dds.begin() + at + linear);
            xt::ApplyGpuEndian(rows.data(), rows.size(), static_cast<GPUENDIAN>(fetch.endian));
            // Coverage: every block written once.
            const unsigned blocksX = rowPitch / formatInfo->bytesPerBlock, blocksY = linear / rowPitch;
            for (unsigned y = 0; y < blocksY; ++y)
                for (unsigned x = 0; x < blocksX; ++x)
                {
                    const size_t offset = static_cast<size_t>(block - base) + xt::LevelBlockOffset(place, gpu, x, y);
                    if (offset + formatInfo->bytesPerBlock > texture.size())
                    {
                        outside = true;
                        continue;
                    }
                    for (unsigned b = 0; b < formatInfo->bytesPerBlock; b += 4)
                    {
                        if (written[(offset + b) / 4])
                            overlap = true;
                        written[(offset + b) / 4] = 1;
                    }
                }
            if (!xt::TileLevelRows(width, height, level, gpu, place, block, held, rows.data(), rows.size(), rowPitch, 0,
                                   blocksY))
                layout = false;
            at += linear;
        }
    }
    Check(layout, "every face and level has a place", name);
    Check(!overlap, "no block written twice", name);
    Check(!outside, "nothing written past the texture", name);
    size_t differ = 0, first = 0;
    for (size_t i = 0; i < texture.size(); ++i)
        if (texture[i] != img[112 + i] && !differ++)
            first = i;
    if (differ)
        std::printf("  %s: %u of %u bytes differ, first at +0x%X\n", name.c_str(), unsigned(differ),
                    unsigned(texture.size()), unsigned(first));
    Check(!differ, "the written texture equals the converter's", name);

    // The dump path: levels above the packed tail, face by face, back to the file's bytes.
    const unsigned tail = packed ? xt::GetMipTailBaseLevel(width, height) : levels;
    unsigned dumpLevels = levels < tail ? levels : tail;
    if (!dumpLevels)
        dumpLevels = 1;
    bool dumpOk = true;
    for (unsigned face = 0; face < 6u && dumpOk; ++face)
    {
        unsigned at = 128u + face * chain;
        for (unsigned level = 0; level < dumpLevels && dumpOk; ++level)
        {
            const unsigned rowPitch = xt::CalculateLinearRowPitch(width, level, gpu);
            const unsigned linear = xt::CalculateLinearLevelSize(width, height, level, gpu);
            const unsigned tiledSize = xt::CalculateTiledLevelSize(width, height, level, gpu, pitch);
            const unsigned stride = xt::CalculateFaceStride(width, height, level, gpu, level ? 0u : pitch, packed);
            const unsigned char *source =
                (level ? mips + xt::CalculateMipLevelOffset(width, height, level, gpu, 6u) : base) + face * stride;
            if (source + tiledSize > base + texture.size())
            {
                dumpOk = false;
                break;
            }
            std::vector<unsigned char> tiled(source, source + tiledSize), back(linear);
            xt::ApplyGpuEndian(tiled.data(), tiled.size(), static_cast<GPUENDIAN>(fetch.endian));
            dumpOk = xt::UntileTextureLevel(width, height, level, gpu, pitch, back.data(), back.size(), rowPitch,
                                            tiled.data(), tiled.size()) &&
                     std::memcmp(back.data(), dds.data() + at, linear) == 0;
            at += linear;
        }
    }
    Check(dumpOk, "the dump path reads every face and level back to the file", name);
    unsigned char built[128];
    Check(fmt::BuildDds(built, info.format, width, height, dumpLevels,
                        xt::CalculateLinearLevelSize(width, height, 0, gpu), true) &&
              fmt::ParseDds(built, sizeof(built), info) && info.faces == 6 && info.mipCount == dumpLevels,
          "BuildDds writes a cube header ParseDds reads back", name);
    std::printf("%s: %ux%u format %u, %u levels, %u bytes: %s\n", name.c_str(), width, height, gpu, levels,
                unsigned(texture.size()), g_failures ? "see failures" : "ok");
}

int main(int argc, char **argv)
{
    // The stock streamed skies (TU24 multiplayer zones): the six faces of their one level take the stream part's bytes.
    const std::string stock = "stock sky shapes";
    Check(6u * xt::CalculateFaceStride(1024, 1024, 0, GPUTEXTUREFORMAT_DXT1, 0, false) == 3145728u, "1024 DXT1", stock);
    Check(6u * xt::CalculateFaceStride(512, 512, 0, GPUTEXTUREFORMAT_DXT1, 0, false) == 786432u, "512 DXT1", stock);
    Check(6u * xt::CalculateFaceStride(128, 128, 0, GPUTEXTUREFORMAT_DXT1, 0, false) == 49152u, "128 DXT1", stock);
    Check(6u * xt::CalculateFaceStride(32, 32, 0, GPUTEXTUREFORMAT_8_8_8_8, 0, false) == 24576u, "32 A8R8G8B8", stock);
    // A cube of 16 texels or less on a side with more levels has no known layout (refused by the writer).
    xt::LevelPlace place;
    Check(!xt::GetLevelPlace(16, 16, 1, GPUTEXTUREFORMAT_DXT1, 0, true, true, 6u, place) &&
              !xt::CalculateFaceStride(16, 16, 1, GPUTEXTUREFORMAT_DXT1, 0, true),
          "small cube levels refused", stock);
    // A 2D place is unchanged by the face count overload (one face).
    xt::LevelPlace a, b;
    bool same = true;
    for (unsigned level = 0; level < 9; ++level)
    {
        xt::GetLevelPlace(256, 256, level, GPUTEXTUREFORMAT_DXT1, 0, true, true, a);
        xt::GetLevelPlace(256, 256, level, GPUTEXTUREFORMAT_DXT1, 0, true, true, 1u, b);
        same = same && a.inMips == b.inMips && a.offset == b.offset && a.pitchBlocks == b.pitchBlocks &&
               a.xBlocks == b.xBlocks && a.yBlocks == b.yBlocks;
    }
    Check(same, "2D places unchanged", stock);
    // A partial cube is told apart from a whole one.
    unsigned char partial[128];
    fmt::DdsInfo info;
    fmt::BuildDds(partial, fmt::DDS_DXT1, 64, 64, 1, 2048, true);
    fmt::WriteLe32(partial + 112, fmt::DDSCAPS2_CUBEMAP | 0x0400u);
    Check(fmt::ParseDds(partial, sizeof(partial), info) && info.cube && info.faces == 1, "partial cube", stock);
    fmt::BuildDds(partial, fmt::DDS_DXT1, 64, 64, 1, 2048);
    Check(fmt::ParseDds(partial, sizeof(partial), info) && !info.cube && info.faces == 1, "2D header", stock);

    for (int i = 1; i + 1 < argc; i += 2)
        TestPair(argv[i], argv[i + 1]);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
