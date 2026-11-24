#pragma once
#include <cstdint>
namespace iw5_custom_map_menu
{
// 3d60836f / 396be5b0: addi sign extends E5B0, it is not unsigned E5B0.
static const std::uint32_t CategoryMapTableBase = 0x836F0000u - 0x1A50u;
static const std::uint32_t CategoryMapCount = CategoryMapTableBase + 0x35B4u;
static const std::uint32_t CategoryFirstRecord = CategoryMapTableBase + 0x35B8u;
static const std::uint32_t CategoryMapFilter = 0x402Cu - 0x35B8u;
static_assert(CategoryMapTableBase == 0x836EE5B0u, "signed native table base");
static_assert(CategoryMapCount == 0x836F1B64u, "actual qualified map count");
static_assert(CategoryFirstRecord == 0x836F1B68u, "actual qualified first record");
static_assert(CategoryMapFilter == 0xA74u, "native filter relative to record");
} // namespace iw5_custom_map_menu
