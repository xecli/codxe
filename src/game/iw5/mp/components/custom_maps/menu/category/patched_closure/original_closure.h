#pragma once
#include "../category_publisher.h"
#include "qualify.h"
namespace iw5_custom_map_menu
{
inline UiReadState QualifyPatchedClosure(const UiReadOps &o, const PatchAuthority &a, unsigned route,
                                         const UiDualSnapshot &s, const CategoryStockRoute &stock,
                                         std::uint32_t currentCallback)
{
    const PatchRoute *p = PatchRouteProfile(route);
    if (!p || !a.support || s.routes[route].itemCount != p->count || s.routes[route].items[p->feeder] != stock.item ||
        !stock.item || !stock.listBox || !stock.originalEventSet || !currentCallback)
        return UiRefused;
    UiReadBatch b(o);
    UiReadState r = b.Begin();
    if (r != UiReady)
        return r;
    if ((r = patchclosure::CacheCode(b)) != UiReady)
        return r;
    unsigned char item[468];
    if ((r = b.Read(stock.item, item, sizeof(item))) != UiReady)
        return r;
    if (UiReadBatch::Be(item + 256u) != 6u || UiReadBatch::Be(item + 308u) != s.routes[route].menu ||
        UiReadBatch::Be(item + 376u) != p->special || UiReadBatch::Be(item + 396u) != stock.listBox)
        return UiRefused;
    std::uint32_t callback = 0;
    if ((r = b.Word(stock.listBox + 436u, callback)) != UiReady)
        return r;
    if (callback != currentCallback)
        return UiRefused;
    if ((r = patchclosure::Qualify(b, a, stock.originalEventSet, patchclosure::For(route, true))) != UiReady)
        return r;
    if ((r = b.Word(stock.listBox + 436u, callback)) != UiReady)
        return r;
    if (callback != currentCallback)
        return UiRefused;
    return b.End();
}
} // namespace iw5_custom_map_menu
