#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace iw5_normal_file
{
// Frontend state that activation and the frontend package wait for. It replaces the earlier rule
// "the menu on top of the stack is exactly main": after leaving multiplayer to the single-player menu
// and coming back, the frontend can stay on another menu (the Private Match lobby, the Xbox LIVE
// menu) for as long as the player likes, and activation then never ran.
//
// What is required instead, all read from the TU24 UI context of local client 0 (0x836E5AF8):
//  - no server connection (client UI connection word 0x8271366C is 0): the player is in the frontend;
//  - a readable menu stack: depth (+0xA78) 1..16 and not above the registered menu count (+0xA34),
//    the same bounds the game's own top-state routine (0x822F06D0) applies;
//  - none of the menus that show the map list (settings_map, settings_map_rotation) and not the custom
//    child page (iw5_custom_maps) on the stack, so the page is never installed under an open map list.
enum FrontendCode
{
    FrontendQuiet = 0,
    FrontendCodeChanged = 1, // the top-state routine is not the TU24 code (a refusal, not a wait)
    FrontendConnected = 2,   // in a game or connecting
    FrontendStack = 3,       // stack unreadable, empty or out of bounds
    FrontendMapList = 4      // a map-list menu or the custom page is open
};
struct FrontendState
{
    unsigned code;
    std::uint32_t connection, depth, registry, top, topName;
    char name[32];
};
struct FrontendReadOps
{
    void *user;
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
    bool (*topCode)(void *); // true when the top-state routine holds the TU24 bytes
};
const std::uint32_t FrontendContext = 0x836E5AF8u, FrontendConnection = 0x8271366Cu;
inline bool FrontendWord(const FrontendReadOps &o, std::uint32_t a, std::uint32_t &v)
{
    unsigned char b[4];
    if (!o.read || !o.read(o.user, a, b, 4u))
        return false;
    v = (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | b[3];
    return true;
}
// Bounded copy of a guest string for printing: at most 31 bytes, non-printable bytes as '?'.
inline void FrontendName(const FrontendReadOps &o, std::uint32_t p, char (&out)[32])
{
    out[0] = 0;
    if (!p)
        return;
    unsigned i = 0;
    for (; i < 31u; ++i)
    {
        unsigned char c = 0;
        if (!o.read || !o.read(o.user, p + i, &c, 1u) || !c)
            break;
        out[i] = (c >= 0x20u && c < 0x7Fu) ? static_cast<char>(c) : '?';
    }
    out[i] = 0;
}
inline bool FrontendIs(const FrontendReadOps &o, std::uint32_t p, const char *name)
{
    const std::size_t n = std::strlen(name) + 1u;
    unsigned char b[32];
    if (!p || n > sizeof(b) || !o.read || !o.read(o.user, p, b, n))
        return false;
    return std::memcmp(b, name, n) == 0;
}
inline FrontendState ObserveFrontend(const FrontendReadOps &o)
{
    FrontendState s;
    std::memset(&s, 0, sizeof(s));
    if (!o.topCode || !o.topCode(o.user))
    {
        s.code = FrontendCodeChanged;
        return s;
    }
    if (!FrontendWord(o, FrontendConnection, s.connection))
    {
        s.code = FrontendStack;
        return s;
    }
    if (!FrontendWord(o, FrontendContext + 0xA78u, s.depth) || !FrontendWord(o, FrontendContext + 0xA34u, s.registry))
    {
        s.code = FrontendStack;
        return s;
    }
    if (s.depth >= 1u && s.depth <= 16u && s.depth <= s.registry)
    {
        for (std::uint32_t i = 0; i < s.depth; ++i)
        {
            std::uint32_t menu = 0, name = 0;
            if (!FrontendWord(o, FrontendContext + 0xA38u + i * 4u, menu) || !menu || !FrontendWord(o, menu + 4u, name))
            {
                s.code = FrontendStack;
                return s;
            }
            if (i + 1u == s.depth)
            {
                s.top = menu;
                s.topName = name;
                FrontendName(o, name, s.name);
            }
            if (FrontendIs(o, name, "settings_map") || FrontendIs(o, name, "settings_map_rotation") ||
                FrontendIs(o, name, "iw5_custom_maps"))
                s.code = FrontendMapList;
        }
    }
    else
    {
        s.code = FrontendStack;
        return s;
    }
    if (s.connection)
    {
        s.code = FrontendConnected;
        return s;
    }
    return s;
}
inline const char *FrontendCodeName(unsigned code)
{
    switch (code)
    {
    case FrontendQuiet:
        return "quiet";
    case FrontendCodeChanged:
        return "code-changed";
    case FrontendConnected:
        return "connected";
    case FrontendStack:
        return "stack";
    case FrontendMapList:
        return "map-list";
    default:
        return "invalid";
    }
}
} // namespace iw5_normal_file
