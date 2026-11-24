#pragma once
#include <cstdint>
namespace iw5_custom_map_menu
{
inline std::uint32_t UiStackBe(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
// Pure classification of an already copied, bounded native active-menu stack.
// The caller retains full current owner/pointer identity and repeats the stack.
inline unsigned ParentRouteForStack(std::uint32_t picker, std::uint32_t normal, std::uint32_t rotation,
                                    const unsigned char *stack, unsigned count)
{
    if (!picker || !normal || !rotation || normal == rotation || picker == normal || picker == rotation || !stack ||
        count < 2u || count > 16u)
        return 2u;
    if (UiStackBe(stack + (count - 1u) * 4u) != picker)
        return 2u;
    const std::uint32_t parent = UiStackBe(stack + (count - 2u) * 4u);
    return parent == normal ? 0u : parent == rotation ? 1u : 2u;
}
} // namespace iw5_custom_map_menu
