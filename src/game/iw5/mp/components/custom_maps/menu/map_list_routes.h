#pragma once
#include "menu_publish.h"
namespace iw5_custom_map_menu
{
// Fixed TU24 routes:0=settings_map(43stock),1=settings_map_rotation(48stock).
struct UiRoute
{
    std::uint32_t menu, index, itemCount, itemsAddress, items[64];
    unsigned char menuWire[188];
};
struct UiDualSnapshot
{
    std::uint32_t context, registryCount, registry[640], boldFont;
    UiRoute routes[2];
};
struct UiOpenSnapshot
{
    std::uint32_t menuData, eventSet, table, count, handlers[16];
    unsigned char handlerWire[16][8], dataWire[16][8];
};
struct UiDualOpen
{
    UiOpenSnapshot routes[2];
};
struct UiDualGraphAddresses
{
    std::uint32_t menu, row, launcher[2], stockTable[2], stockOnOpen[2];
};
} // namespace iw5_custom_map_menu
