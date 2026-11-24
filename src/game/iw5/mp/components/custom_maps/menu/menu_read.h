#pragma once
#include "../catalog/map_picker.h"
#include "ui_code_signatures.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace iw5_custom_map_menu
{
enum UiReadState
{
    UiPending,
    UiReady,
    UiRefused
};
struct UiReadOps
{
    void *user;
    // Selected physical title/module/hooks, scoped frame owner, frontend and strict
    // DB readiness must be checked here. Ready is not a retained native lease.
    UiReadState (*guard)(void *, unsigned localClient);
    std::uint32_t (*currentThread)(void *);
    bool (*read)(void *, std::uint32_t, unsigned char *, std::size_t);
};
struct UiSnapshot
{
    std::uint32_t context, registryCount, registry[640], settingsMenu, settingsIndex;
    std::uint32_t itemCount, itemsAddress, items[64], boldFont;
    unsigned char menuWire[188];
};
class ReadOnlyUiAdapter
{
    const UiReadOps &o_;
    ReadOnlyUiAdapter(const ReadOnlyUiAdapter &);
    ReadOnlyUiAdapter &operator=(const ReadOnlyUiAdapter &);
    static std::uint32_t Be(const unsigned char *p)
    {
        return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
    }
    static bool Range(std::uint32_t a, std::size_t n)
    {
        return a && a != 0xffffffffu && a != 0xfffffffeu && n && n <= 512u && std::uint64_t(a) + n <= 0x100000000ULL;
    }
    UiReadState Owner()
    {
        if (!o_.guard || !o_.currentThread || !o_.read)
            return UiRefused;
        UiReadState state = o_.guard(o_.user, 0u);
        if (state != UiReady)
            return state;
        const std::uint32_t thread = o_.currentThread(o_.user);
        if (!thread)
            return UiPending;
        unsigned char owner[4], connection[4], client[4];
        if (!o_.read(o_.user, 0x831020e0u, owner, 4u) || !o_.read(o_.user, 0x8271366cu, connection, 4u) ||
            !o_.read(o_.user, 0x836e5af8u, client, 4u))
            return UiPending;
        if (!Be(owner) || Be(owner) != thread || Be(connection) != 0u || Be(client) != 0u)
            return UiPending;
        state = o_.guard(o_.user, 0u);
        return state == UiReady && o_.currentThread(o_.user) != thread ? UiPending : state;
    }
    UiReadState Read(std::uint32_t a, unsigned char *b, std::size_t n)
    {
        if (!b || !Range(a, n))
            return UiRefused;
        UiReadState state = Owner();
        if (state != UiReady)
            return state;
        if (!o_.read(o_.user, a, b, n))
            return UiPending;
        return Owner();
    }
    UiReadState Word(std::uint32_t a, std::uint32_t &value)
    {
        unsigned char b[4];
        const UiReadState state = Read(a, b, 4u);
        if (state == UiReady)
            value = Be(b);
        return state;
    }
    UiReadState Bytes(std::uint32_t a, unsigned char *b, std::size_t n)
    {
        if (!n || n > 2560u || std::uint64_t(a) + n > 0x100000000ULL)
            return UiRefused;
        for (std::size_t offset = 0; offset < n;)
        {
            const std::size_t count = n - offset < 512u ? n - offset : 512u;
            const UiReadState state = Read(a + static_cast<std::uint32_t>(offset), b + offset, count);
            if (state != UiReady)
                return state;
            offset += count;
        }
        return UiReady;
    }
    UiReadState Code()
    {
        unsigned char b[512];
        for (std::size_t i = 0; i < sizeof(UiCodeWindows) / sizeof(UiCodeWindows[0]); ++i)
        {
            const UiCodeWindow &w = UiCodeWindows[i];
            const UiReadState state = Read(w.address, b, w.count);
            if (state != UiReady)
                return state;
            if (std::memcmp(b, w.bytes, w.count))
                return UiRefused;
        }
        return UiReady;
    }

  public:
    explicit ReadOnlyUiAdapter(const UiReadOps &o) : o_(o)
    {
    }
    // This is read-only inspection of ctx0's INLINE registry, not a DB MenuList
    // query and not UI publication. No guest pixel/upload pointer is read.
    UiReadState Inspect(unsigned localClient, UiSnapshot &out)
    {
        out = UiSnapshot();
        if (localClient != 0u)
            return UiRefused;
        UiReadState state = Code();
        if (state != UiReady)
            return state;
        UiSnapshot candidate = {};
        candidate.context = 0x836e5af8u;
        std::uint32_t client = ~0u;
        state = Word(candidate.context, client);
        if (state != UiReady)
            return state;
        if (client != 0u)
            return UiRefused;
        state = Word(candidate.context + 0xa34u, candidate.registryCount);
        if (state != UiReady)
            return state;
        if (!candidate.registryCount)
            return UiPending;
        if (candidate.registryCount > 640u)
            return UiRefused;
        unsigned char registry[2560];
        const std::size_t registryBytes = candidate.registryCount * 4u;
        state = Bytes(candidate.context + 0x34u, registry, registryBytes);
        if (state != UiReady)
            return state;
        unsigned found = 0;
        std::uint32_t settingsNameAddress = 0;
        static const char target[] = "settings_map";
        for (unsigned i = 0; i < candidate.registryCount; ++i)
        {
            const std::uint32_t menu = Be(registry + i * 4u);
            candidate.registry[i] = menu;
            if (!Range(menu, 8u) || (menu & 3u))
                return UiRefused;
            unsigned char head[8], name[sizeof(target)];
            state = Read(menu, head, 8u);
            if (state != UiReady)
                return state;
            state = Read(Be(head + 4u), name, sizeof(target));
            if (state != UiReady)
                return state;
            if (!std::memcmp(name, target, sizeof(target)))
            {
                if (++found != 1u)
                    return UiRefused;
                candidate.settingsMenu = menu;
                candidate.settingsIndex = i;
                settingsNameAddress = Be(head + 4u);
            }
        }
        if (!found)
            return UiPending;
        state = Read(candidate.settingsMenu, candidate.menuWire, sizeof(candidate.menuWire));
        if (state != UiReady)
            return state;
        if (Be(candidate.menuWire + 4u) != settingsNameAddress)
            return UiPending;
        candidate.itemCount = Be(candidate.menuWire + 0xb4u);
        candidate.itemsAddress = Be(candidate.menuWire + 0xb8u);
        if (!candidate.itemCount || candidate.itemCount > 64u || (candidate.itemsAddress & 3u))
            return UiRefused;
        unsigned char items[256];
        state = Read(candidate.itemsAddress, items, candidate.itemCount * 4u);
        if (state != UiReady)
            return state;
        for (unsigned i = 0; i < candidate.itemCount; ++i)
        {
            candidate.items[i] = Be(items + i * 4u);
            if (!Range(candidate.items[i], 4u) || (candidate.items[i] & 3u))
                return UiRefused;
        }
        state = Word(0x836ee5ecu, candidate.boldFont);
        if (state != UiReady)
            return state;
        if (!candidate.boldFont)
            return UiPending;
        if (candidate.boldFont & 3u)
            return UiRefused;
        std::uint32_t fontName = 0;
        state = Word(candidate.boldFont, fontName);
        if (state != UiReady)
            return state;
        static const char bold[] = "fonts/boldFont";
        unsigned char actualBold[sizeof(bold)];
        state = Read(fontName, actualBold, sizeof(actualBold));
        if (state != UiReady)
            return state;
        if (std::memcmp(actualBold, bold, sizeof(bold)))
            return UiRefused;
        std::uint32_t afterCount = 0, afterFont = 0;
        state = Word(candidate.context + 0xa34u, afterCount);
        if (state != UiReady)
            return state;
        state = Word(0x836ee5ecu, afterFont);
        if (state != UiReady)
            return state;
        if (afterCount != candidate.registryCount || afterFont != candidate.boldFont)
            return UiPending;
        unsigned char again[2560];
        state = Bytes(candidate.context + 0x34u, again, registryBytes);
        if (state != UiReady)
            return state;
        if (std::memcmp(again, registry, registryBytes))
            return UiPending;
        state = Read(candidate.settingsMenu, again, sizeof(candidate.menuWire));
        if (state != UiReady)
            return state;
        if (std::memcmp(again, candidate.menuWire, sizeof(candidate.menuWire)))
            return UiPending;
        state = Read(candidate.itemsAddress, again, candidate.itemCount * 4u);
        if (state != UiReady)
            return state;
        if (std::memcmp(again, items, candidate.itemCount * 4u))
            return UiPending;
        std::uint32_t afterFontName = 0;
        state = Word(candidate.boldFont, afterFontName);
        if (state != UiReady)
            return state;
        if (afterFontName != fontName)
            return UiPending;
        unsigned char finalFontName[sizeof(bold)], finalMenuName[sizeof(target)];
        state = Read(fontName, finalFontName, sizeof(finalFontName));
        if (state != UiReady)
            return state;
        if (std::memcmp(finalFontName, bold, sizeof(bold)))
            return UiPending;
        state = Read(settingsNameAddress, finalMenuName, sizeof(finalMenuName));
        if (state != UiReady)
            return state;
        if (std::memcmp(finalMenuName, target, sizeof(target)))
            return UiPending;
        state = Code();
        if (state != UiReady)
            return state;
        out = candidate;
        return UiReady;
    }
    UiReadState Bold(BoldFont &out)
    {
        out = BoldFont();
        UiSnapshot snapshot = {};
        const UiReadState state = Inspect(0u, snapshot);
        if (state == UiReady)
        {
            out.fontEnum = 4u;
            out.assetName = "fonts/boldFont";
            out.nativeMappingQualified = true;
        }
        return state;
    }
};
} // namespace iw5_custom_map_menu
