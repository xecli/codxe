#pragma once
#include "read_batch.h"
namespace iw5_custom_map_menu
{
struct PatchRoute
{
    const char *name;
    unsigned count, feeder, special, openCount;
};
inline const PatchRoute *PatchRouteProfile(unsigned route)
{
    static const PatchRoute p[2] = {{"settings_map", 43u, 26u, 0x3f800000u, 14u},
                                    {"settings_map_rotation", 47u, 26u, 0x42400000u, 16u}};
    return route < 2u ? &p[route] : 0;
}
// Must resolve CURRENT native registered asset identity, not historical registry
// ordinals. Must not resolve custom materials or publish. Missing authority refuses.
struct PatchAuthority
{
    void *user;
    UiReadState (*resolvePair)(void *, std::uint32_t[2]);
    UiReadState (*support)(void *, std::uint32_t, unsigned supportSource, unsigned statementSource);
};
inline const char *UiRouteName(unsigned i)
{
    const PatchRoute *p = PatchRouteProfile(i);
    return p ? p->name : "";
}
inline unsigned UiStockCount(unsigned i)
{
    const PatchRoute *p = PatchRouteProfile(i);
    return p ? p->count : 0u;
}
inline unsigned UiOriginalOpenCount(unsigned i)
{
    const PatchRoute *p = PatchRouteProfile(i);
    return p ? p->openCount : 0u;
}
inline bool PatchRouteFields(unsigned route, unsigned count, unsigned slot, unsigned type, unsigned special)
{
    const PatchRoute *p = PatchRouteProfile(route);
    return p && count == p->count && slot == p->feeder && type == 6u && special == p->special;
}
} // namespace iw5_custom_map_menu
