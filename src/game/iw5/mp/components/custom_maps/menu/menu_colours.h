#pragma once

// CoD Xe's frontend menu colours (clouds, footer ticker background, selection bar and dividers). The
// stock menus draw these items as style-3 shaders tinted by the item's forecolor (itemDef window foreColor, item
// +0x5C, four floats); the CoD Xe code writes the colour of each matching item, keyed by the item's background
// material and its stock forecolor, so an item another writer changed (or one already written) is left alone.
// The same rules are applied to the CUSTOM MAPS page in its expected copy before it is published.
// The colours are opt-in: they are written only when codxe.json sets "menu_theme": "codxe" (MenuThemeOn). Without
// it no item is written, in the stock menus or on the CUSTOM MAPS page, and the menus keep the stock look.
#include "common/config.h"
namespace iw5_custom_map_menu
{
// The value of codxe.json's "menu_theme" that turns these colours on (compared without case).
const char MenuThemeName[] = "codxe";
inline bool MenuThemeOn()
{
    return ::Config::MenuThemeIs(MenuThemeName);
}
// What a menu's items are written with. Each colour is RGBA; the stock forecolor of every item of the kind is noted.
struct MenuColours
{
    const char *menu;      // 0: the default (every menu without its own entry)
    float cloud[4];        // stock 0.35 0.35 0.35 1 (mw2_main_cloud_overlay and its _dest_alpha_masked variant)
    float selectionBar[4]; // stock 1 1 1 1 (navbar_selection_bar, the grey bar behind the focused row)
    float divider[4];      // stock 1 1 1 1 (navbar_tick, the horizontal lines of the button lists)
    float tickerBg[4];     // stock 1 1 1 1 (motd_ticker_bg, the strip behind the footer ticker)
    float barShadow[4];    // stock 1 1 1 1 (navbar_selection_bar_shadow, the band drawn under the bar)
};
// The first entry whose menu name matches wins, else the default (the last entry). A menu gets its own colours with
// an entry such as {"menu_xboxlive", ...} before the default.
// - Clouds: dark green. The cloud layer is drawn additively, so a darker colour also reads less white.
// - Selection bar: a medium teal at the stock alpha (a darker or bluer teal reads too dark, a lighter one too pale).
//   The bar texture is a flat grey of about 0.49, so the drawn bar is about half this colour; the focused row's dark
//   text stays readable.
// - Bar shadow: fully transparent. Its texture (code_post_gfx_mp) is a one-channel gradient drawn under the bar, which
//   reads as a black underline under a teal bar.
// - Dividers: black at the stock alpha, so they read on the teal smoke.
// - Ticker background: black at 90% transparency.
const MenuColours MenuColourTable[] = {
    {0,
     {0.05f, 0.28f, 0.10f, 1.0f},
     {0.40f, 0.72f, 0.70f, 1.0f},
     {0.0f, 0.0f, 0.0f, 1.0f},
     {0.0f, 0.0f, 0.0f, 0.10f},
     {0.06f, 0.20f, 0.20f, 0.0f}},
};
// The kinds written: the material name, the stock forecolor the item must still hold, and the table field.
enum MenuColourField
{
    MenuColourCloud,
    MenuColourSelectionBar,
    MenuColourDivider,
    MenuColourTickerBg,
    MenuColourBarShadow,
};
struct MenuColourRule
{
    const char *material;
    float stock[4];
    MenuColourField field;
};
const MenuColourRule MenuColourRules[] = {
    {"mw2_main_cloud_overlay", {0.35f, 0.35f, 0.35f, 1.0f}, MenuColourCloud},
    {"mw2_main_cloud_overlay_dest_alpha_masked", {0.35f, 0.35f, 0.35f, 1.0f}, MenuColourCloud},
    {"navbar_selection_bar", {1.0f, 1.0f, 1.0f, 1.0f}, MenuColourSelectionBar},
    {"navbar_tick", {1.0f, 1.0f, 1.0f, 1.0f}, MenuColourDivider},
    {"motd_ticker_bg", {1.0f, 1.0f, 1.0f, 1.0f}, MenuColourTickerBg},
    {"navbar_selection_bar_shadow", {1.0f, 1.0f, 1.0f, 1.0f}, MenuColourBarShadow},
};
const unsigned MenuColourRuleCount = sizeof(MenuColourRules) / sizeof(MenuColourRules[0]);
inline const float *MenuColourOf(const MenuColours &c, MenuColourField field)
{
    switch (field)
    {
    case MenuColourCloud:
        return c.cloud;
    case MenuColourSelectionBar:
        return c.selectionBar;
    case MenuColourDivider:
        return c.divider;
    case MenuColourBarShadow:
        return c.barShadow;
    default:
        return c.tickerBg;
    }
}
} // namespace iw5_custom_map_menu
