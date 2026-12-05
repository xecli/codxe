#pragma once

#include <stddef.h>
#include <stdint.h>

namespace image
{
namespace xenos_texture
{
struct TextureFormatInfo
{
    uint32_t gpuFormat;
    uint32_t blockWidth;
    uint32_t blockHeight;
    uint32_t bytesPerBlock;
    uint32_t bitsPerPixel;
};

const TextureFormatInfo *GetTextureFormatInfo(uint32_t gpuFormat);
void ApplyGpuEndian(void *data, size_t size, GPUENDIAN endianType);
uint32_t GetTextureLevelCount(const D3DBaseTexture *texture);
uint32_t GetMipTailBaseLevel(uint32_t width, uint32_t height);
uint32_t CalculateLinearRowPitch(uint32_t width, uint32_t mipLevel, uint32_t gpuFormat);
uint32_t CalculateLinearLevelSize(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat);
uint32_t CalculateTiledLevelSize(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat,
                                 uint32_t basePitch);
uint32_t CalculateBaseSize(const D3DBaseTexture *texture, uint32_t width, uint32_t height, uint32_t faceCount);
uint32_t CalculateMipLevelOffset(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat,
                                 uint32_t faceCount);
unsigned char *GetTextureBase(const D3DBaseTexture *texture, unsigned char *fallbackBaseData);
unsigned char *GetTextureMipBase(const D3DBaseTexture *texture, unsigned char *baseData, uint32_t width,
                                 uint32_t height, uint32_t gpuFormat, uint32_t faceCount);
bool TileTextureLevel(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                      void *destination, const void *source, uint32_t sourceRowPitch);
bool TileTextureLevel(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                      void *destination, size_t destinationSize, const void *source, size_t sourceSize,
                      uint32_t sourceRowPitch);
// Tiles rowCount rows of blocks of a level, from row firstRow on; source holds only those rows, so a level can be
// tiled from a small buffer. extent (may be null) is raised to the end of the last block written.
bool TileTextureRows(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                     void *destination, size_t destinationSize, const void *source, size_t sourceSize,
                     uint32_t sourceRowPitch, uint32_t firstRow, uint32_t rowCount, size_t *extent);
// The packed mip tail of a 2D texture (rules of OpenAssetTools' XenosTexture.cpp, GetPackedMipOffset): the levels from
// GetMipTailBaseLevel on share one tile, stored where the tail base level starts in the mip area
// (CalculateMipLevelOffset of the tail base level), at the tail base level's pitch; each level sits at a block offset
// in it (a texture whose top level is in the tail: from level 0 on). The level's offset in blocks inside the tail.
void GetPackedMipOffset(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t &xBlocks,
                        uint32_t &yBlocks);
// Where one level of a 2D texture lies (OpenAssetTools' VisitLevels and BlockAddress, 2D): in the top level's block
// or the mip block (inMips), from offset bytes on, at a pitch of pitchBlocks, at a block offset in the packed tail.
// Level 0 at the texture's pitch (basePitch, 0: the default); the levels above the tail each at
// CalculateMipLevelOffset; the levels from the tail on at the tail base level's place. A texture whose top level is in
// the tail (16 texels or less on a side) has its levels after it in one tail laid out as a level 0, at the mip
// address, or in the top level's block when it has none (hasMipAddress false).
struct LevelPlace
{
    bool inMips;
    uint32_t offset, pitchBlocks, xBlocks, yBlocks;
};
bool GetLevelPlace(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                   bool packedMips, bool hasMipAddress, LevelPlace &place);
// The same for a texture of faceCount faces (6: a cube map, OpenAssetTools' VisitLevels with D_CUBE): each level
// holds its faces one after the other, CalculateFaceStride bytes apart, so the levels after the top level start at
// CalculateMipLevelOffset with faceCount faces. The place is the first face's. False for a cube whose top level is
// in the packed tail (16 texels or less on a side), whose layout is not known here.
bool GetLevelPlace(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                   bool packedMips, bool hasMipAddress, uint32_t faceCount, LevelPlace &place);
// Bytes from one face of a level of a cube map to the next: the slice of the level's storage (the top level at
// basePitch; a level in the packed tail shares the tail base level's). 0 when unknown (as GetLevelPlace).
uint32_t CalculateFaceStride(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                             bool packedMips);
// Bytes of levels [0, levelCount) of one face in a linear (DDS) file.
uint32_t CalculateLinearChainSize(uint32_t width, uint32_t height, uint32_t levelCount, uint32_t gpuFormat);
// The bytes the level's blocks take in their block: from first up to end.
bool CalculateLevelSpan(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat,
                        const LevelPlace &place, uint32_t &first, uint32_t &end);
// Byte offset of block (x, y) of the level in its block.
uint32_t LevelBlockOffset(const LevelPlace &place, uint32_t gpuFormat, uint32_t x, uint32_t y);
// Tiles rowCount rows of blocks of a level, from row firstRow on, to its place; destination is its block's start.
bool TileLevelRows(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, const LevelPlace &place,
                   void *destination, size_t destinationSize, const void *source, size_t sourceSize,
                   uint32_t sourceRowPitch, uint32_t firstRow, uint32_t rowCount);
bool UntileTextureLevel(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                        void *destination, uint32_t destinationRowPitch, const void *source);
bool UntileTextureLevel(uint32_t width, uint32_t height, uint32_t mipLevel, uint32_t gpuFormat, uint32_t basePitch,
                        void *destination, size_t destinationSize, uint32_t destinationRowPitch, const void *source,
                        size_t sourceSize);
} // namespace xenos_texture
} // namespace image
