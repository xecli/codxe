#pragma once
#include <cstddef>
#include <cstdint>
namespace iw5_custom_map_menu
{
struct CategoryPageView
{
    unsigned char *arena;
    const unsigned char *expected;
    std::uint32_t base, expectedBase;
    std::size_t bytes, pageBytes;
    std::uint32_t menu, row, data, table;
    std::uint32_t wrapperSet[2], wrapperTable[2], wrapperHandler[2], wrapperScript[2];
};
} // namespace iw5_custom_map_menu
