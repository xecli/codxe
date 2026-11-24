#pragma once
#include <cstddef>
#include <cstdio>
#include <cstring>
namespace iw5_normal_file
{
// CUSTOM MAPS child list from the usermaps folder scan (stage 2b). Entry 0 is always the compiled Test Room;
// the scanned maps follow in folder-name order. Everything an entry shows belongs to that map:
//  - the zone is the folder name;
//  - the hover texts are the localize keys its map.arena declares (longname, description), else empty (the
//    hover pane takes keys only);
//  - the preview is the first loaded material of: preview_<zone>, loadscreen_<zone>, its map.arena mapimage.
//    That is what the game or the map's own package has loaded under that map's name, never another map's
//    image. When none is loaded the row draws the neutral fill material (none) instead.
enum
{
    ScanCatalogCap = 16u
}; // entries in all, Test Room included; further maps are refused (counted)
enum ScanPreview
{
    ScanPreviewNone = 0,
    ScanPreviewConvention,
    ScanPreviewLoadscreen,
    ScanPreviewArena
};
struct ScanInput
{
    const char *zone, *longname, *description, *mapimage, *gametype;
    bool arena;
};
struct ScanSlot
{
    char zone[32], longnameKey[64], descriptionKey[64], thumbnail[64], gametypes[96];
    // The row's display name (map.arena longname as plain text, else made from the zone name) and a plain-text
    // description; at most 47 characters each.
    char title[48], descriptionText[48];
    bool stockZone, dm, arena, arenaDm;
    unsigned preview;
};
struct ScanCatalogOps
{
    void *user;
    bool (*stockZone)(void *, const char *); // the zone is a map of the game's own map table
    bool (*material)(void *, const char *);  // the material is loaded (qualified asset lookup)
};
inline bool ScanZoneShaped(const char *s)
{
    if (!s || !s[0])
        return false;
    std::size_t i = 0;
    for (; s[i]; ++i)
    {
        const char c = s[i];
        if (i >= 31u || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    return i > 3u && s[0] == 'm' && s[1] == 'p' && s[2] == '_';
}
inline bool ScanKeyShaped(const char *s)
{
    if (!s || !s[0])
        return false;
    std::size_t i = 0;
    for (; s[i]; ++i)
    {
        const char c = s[i];
        if (i >= 63u || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    return true;
}
inline bool ScanMaterialShaped(const char *s)
{
    if (!s || !s[0])
        return false;
    std::size_t i = 0;
    for (; s[i]; ++i)
    {
        const char c = s[i];
        if (i >= 63u || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return false;
    }
    return true;
}
// Whitespace-separated gametype list (map.arena "gametype").
inline bool ScanGametypeListed(const char *list, const char *gametype)
{
    if (!list || !gametype)
        return false;
    const std::size_t n = std::strlen(gametype);
    if (!n)
        return false;
    for (const char *p = list; *p;)
    {
        while (*p == ' ' || *p == '\t')
            ++p;
        const char *q = p;
        while (*q && *q != ' ' && *q != '\t')
            ++q;
        if (static_cast<std::size_t>(q - p) == n && !std::strncmp(p, gametype, n))
            return true;
        p = q;
    }
    return false;
}
inline void ScanCopy(char *out, std::size_t cap, const char *in)
{
    std::size_t i = 0;
    if (in)
        for (; in[i] && i + 1u < cap; ++i)
            out[i] = in[i];
    out[i] = 0;
}
// A map.arena value given as plain text (not a localize key), kept as shown: printable ASCII only, without the
// characters the menu text code reads as markup or escapes ('@' starts a localize key, '^' a colour code, '"' and
// '\\' quote, '%' formats), leading and trailing blanks dropped, at most 47 characters. False when nothing is left.
inline bool ScanPlainText(const char *in, char *out, std::size_t cap)
{
    std::size_t n = 0;
    if (cap)
        out[0] = 0;
    if (!in || cap < 2u)
        return false;
    const std::size_t limit = cap - 1u < 47u ? cap - 1u : 47u;
    for (std::size_t i = 0; in[i] && n < limit; ++i)
    {
        const char c = in[i];
        if (c < 0x20 || c > 0x7E || c == '@' || c == '^' || c == '"' || c == '\\' || c == '%')
            continue;
        if (c == ' ' && (!n || out[n - 1u] == ' '))
            continue;
        out[n++] = c;
    }
    while (n && out[n - 1u] == ' ')
        --n;
    out[n] = 0;
    return n != 0;
}
// The display name of a map without a longname: the zone without "mp_", underscores as spaces, each word with
// a capital first letter (mp_cx_testmap01 -> "Cx Testmap01", mp_codex_room01 -> "Codex Room01").
inline void ScanZoneTitle(const char *zone, char *out, std::size_t cap)
{
    std::size_t n = 0;
    if (!cap)
        return;
    const char *p = zone ? zone : "";
    if ((p[0] == 'm' || p[0] == 'M') && (p[1] == 'p' || p[1] == 'P') && p[2] == '_')
        p += 3;
    bool start = true;
    for (; *p && n + 1u < cap && n < 47u; ++p)
    {
        char c = *p;
        if (c == '_')
        {
            if (n && out[n - 1u] != ' ')
                out[n++] = ' ';
            start = true;
            continue;
        }
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (start && c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
        start = false;
        out[n++] = c;
    }
    while (n && out[n - 1u] == ' ')
        --n;
    out[n] = 0;
}
inline void ScanLower(char *out, std::size_t cap, const char *in)
{
    std::size_t i = 0;
    if (in)
        for (; in[i] && i + 1u < cap; ++i)
        {
            const char c = in[i];
            out[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
    out[i] = 0;
}
inline void ScanJoin(char *out, std::size_t cap, const char *prefix, const char *zone)
{
    std::size_t i = 0;
    for (const char *p = prefix; *p && i + 1u < cap; ++p)
        out[i++] = *p;
    for (const char *p = zone; p && *p && i + 1u < cap; ++p)
        out[i++] = *p;
    out[i] = 0;
}
// The map's preview: preview_<zone>, loadscreen_<zone>, then the map.arena mapimage, the first one loaded.
// Writes the material name (empty when none) and returns where it came from.
inline unsigned ScanResolvePreview(const char *zone, const char *mapimage, const ScanCatalogOps &ops, char *out,
                                   std::size_t cap)
{
    out[0] = 0;
    if (!ops.material || !ScanZoneShaped(zone))
        return ScanPreviewNone;
    char name[64];
    ScanJoin(name, sizeof(name), "preview_", zone);
    if (ScanMaterialShaped(name) && ops.material(ops.user, name))
    {
        ScanCopy(out, cap, name);
        return ScanPreviewConvention;
    }
    ScanJoin(name, sizeof(name), "loadscreen_", zone);
    if (ScanMaterialShaped(name) && ops.material(ops.user, name))
    {
        ScanCopy(out, cap, name);
        return ScanPreviewLoadscreen;
    }
    if (ScanMaterialShaped(mapimage) && ops.material(ops.user, mapimage))
    {
        ScanCopy(out, cap, mapimage);
        return ScanPreviewArena;
    }
    return ScanPreviewNone;
}
inline const char *ScanPreviewName(unsigned p)
{
    return p == ScanPreviewConvention   ? "preview"
           : p == ScanPreviewLoadscreen ? "loadscreen"
           : p == ScanPreviewArena      ? "arena"
                                        : "none";
}
// Free-for-All only (the mode 1678 proved). A map.arena that lists gametypes must list dm; without such a list
// only a zone of the game's own map table is offered, which the stock map list offers in dm.
inline void ScanSetStock(ScanSlot &s, bool stockZone)
{
    s.stockZone = stockZone;
    s.dm = s.arena ? s.arenaDm : stockZone;
}
// A custom map is offered only the modes its map.arena lists AND its entities support. supported is the list
// of the map's <zone>.modes manifest (written by the packager from the map's entities, tools: map-modes.py); without
// a manifest only dm is kept. dm follows the result, so a map left without dm is refused by the route.
inline void ScanFilterModes(ScanSlot &s, const char *supported)
{
    char out[sizeof(s.gametypes)];
    out[0] = 0;
    std::size_t n = 0;
    const char *allow = supported ? supported : "dm";
    for (const char *p = s.gametypes; *p;)
    {
        while (*p == ' ' || *p == '\t')
            ++p;
        const char *q = p;
        while (*q && *q != ' ' && *q != '\t')
            ++q;
        const std::size_t len = static_cast<std::size_t>(q - p);
        char mode[16];
        if (len && len < sizeof(mode))
        {
            std::memcpy(mode, p, len);
            mode[len] = 0;
            if (ScanGametypeListed(allow, mode) && !ScanGametypeListed(out, mode) &&
                n + (n ? 1u : 0u) + len < sizeof(out))
            {
                if (n)
                    out[n++] = ' ';
                std::memcpy(out + n, mode, len);
                n += len;
            }
        }
        out[n] = 0;
        p = q;
    }
    out[n] = 0;
    ScanCopy(s.gametypes, sizeof(s.gametypes), out);
    s.arenaDm = s.arena && ScanGametypeListed(s.gametypes, "dm");
    ScanSetStock(s, s.stockZone);
}
// Fills out[0..cap-1] with scanned slots (Test Room is not among them). Returns the slots written; refused
// counts maps left out because the catalog is full, plus folders whose name is not a zone name or repeats.
// noPreview is the neutral fill drawn when a map has no loaded preview (may be empty).
inline unsigned BuildScanCatalog(const ScanInput *in, unsigned n, const char *testZone, const char *noPreview,
                                 const ScanCatalogOps &ops, ScanSlot *out, unsigned cap, unsigned &refused)
{
    refused = 0u;
    unsigned used = 0u;
    for (unsigned i = 0; i < n; ++i)
    {
        char zone[32];
        ScanLower(zone, sizeof(zone), in[i].zone);
        if (testZone && !std::strcmp(zone, testZone))
            continue;
        if (!ScanZoneShaped(zone))
        {
            ++refused;
            continue;
        }
        bool repeat = false;
        for (unsigned j = 0; j < used; ++j)
            if (!std::strcmp(out[j].zone, zone))
                repeat = true;
        if (repeat)
        {
            ++refused;
            continue;
        }
        if (used >= cap)
        {
            ++refused;
            continue;
        }
        ScanSlot &s = out[used++];
        std::memset(&s, 0, sizeof(s));
        ScanCopy(s.zone, sizeof(s.zone), zone);
        if (in[i].arena && ScanKeyShaped(in[i].longname))
            ScanCopy(s.longnameKey, sizeof(s.longnameKey), in[i].longname);
        else if (!in[i].arena || !ScanPlainText(in[i].longname, s.title, sizeof(s.title)))
            s.title[0] = 0;
        if (!s.title[0])
            ScanZoneTitle(zone, s.title, sizeof(s.title));
        if (in[i].arena && ScanKeyShaped(in[i].description))
            ScanCopy(s.descriptionKey, sizeof(s.descriptionKey), in[i].description);
        else if (in[i].arena)
            ScanPlainText(in[i].description, s.descriptionText, sizeof(s.descriptionText));
        s.preview = ScanResolvePreview(zone, in[i].arena ? in[i].mapimage : 0, ops, s.thumbnail, sizeof(s.thumbnail));
        if (s.preview == ScanPreviewNone)
            ScanCopy(s.thumbnail, sizeof(s.thumbnail), noPreview);
        s.arena = in[i].arena && in[i].gametype && in[i].gametype[0];
        s.arenaDm = s.arena && ScanGametypeListed(in[i].gametype, "dm");
        if (s.arena)
            ScanCopy(s.gametypes, sizeof(s.gametypes), in[i].gametype);
        ScanSetStock(s, ops.stockZone && ops.stockZone(ops.user, zone));
    }
    return used;
}
// Where an accepted catalog row goes: catalog index i is scanned map i (Test Room is an ordinary usermap too).
// A scanned map in the game's map table starts through the game's own party start; a scanned map outside the
// table starts through the custom start path (the party start hook calls the start routine, which loads the
// map by name). Either way its files come from its usermaps folder through the redirect and the run-time
// admission. A map must offer dm (see ScanSetStock).
enum ScanAccept
{
    ScanAcceptStockStart = 1,
    ScanRefuseIndex,
    ScanRefuseNotStock,
    ScanRefuseNoDm,
    ScanAcceptCustomStart
};
inline ScanAccept RouteScanAccept(unsigned index, unsigned count, const ScanSlot *slots)
{
    if (index >= count)
        return ScanRefuseIndex;
    const ScanSlot &s = slots[index];
    if (!s.dm)
        return ScanRefuseNoDm;
    return s.stockZone ? ScanAcceptStockStart : ScanAcceptCustomStart;
}
// The gametype a selection sets: the first one the map.arena lists (bounded to 15 chars), else dm.
inline void ScanFirstGametype(const ScanSlot &s, char *out, std::size_t n)
{
    const char *p = s.gametypes;
    while (*p == ' ' || *p == '\t')
        ++p;
    std::size_t k = 0;
    while (p[k] && p[k] != ' ' && p[k] != '\t' && k + 1u < n && k < 15u)
    {
        out[k] = p[k];
        ++k;
    }
    out[k] = 0;
    if (!k)
        ScanCopy(out, n, "dm");
}
// Party start for a catalog map outside the game's map table, whatever the accept did: 0 not such a map
// (the game's own start), 1 start it through the custom start, 2 refuse (its map.arena does not list the mode,
// or it has no map.arena). index receives the catalog index of the map.
inline unsigned ScanPartyStart(const char *map, const char *gametype, unsigned count, const ScanSlot *slots,
                               unsigned &index)
{
    index = 0u;
    if (!map || !map[0])
        return 0u;
    for (unsigned i = 0u; i < count; ++i)
    {
        const ScanSlot &s = slots[i];
        if (std::strcmp(map, s.zone))
            continue;
        if (s.stockZone)
            return 0u;
        index = i;
        return s.arena && gametype && ScanGametypeListed(s.gametypes, gametype) ? 1u : 2u;
    }
    return 0u;
}
inline const char *ScanAcceptName(ScanAccept a)
{
    switch (a)
    {
    case ScanAcceptStockStart:
        return "stock-start";
    case ScanRefuseIndex:
        return "index";
    case ScanRefuseNotStock:
        return "not-in-map-table";
    case ScanRefuseNoDm:
        return "no-dm";
    case ScanAcceptCustomStart:
        return "custom-start";
    default:
        return "invalid";
    }
}
// The lobby background is the material "<map image>_vote", where the menu takes the map image from the map table
// by the selected map's name (0x822ED1E0, record +0x50). A catalog map outside the table has no record, so the
// lookup answers its own preview_<zone> when its preview zone provides it (the map ships preview_<zone>_vote).
inline const char *ScanLobbyImage(const char *map, unsigned count, const ScanSlot *slots)
{
    if (!map || !map[0])
        return 0;
    for (unsigned i = 0u; i < count; ++i)
    {
        const ScanSlot &s = slots[i];
        if (!s.stockZone && !std::strcmp(map, s.zone))
            return s.preview == ScanPreviewConvention ? s.thumbnail : 0;
    }
    return 0;
}
// The lobby's map preview (sub_822ECF08, asked with the lobby map index): only when the selected map
// (ui_mapname) is a catalog map that is not in the game's map table, and only for the lobby's own index.
inline bool LobbyCustomPreview(bool active, bool selectedCustom, int askedIndex, int lobbyIndex)
{
    return active && selectedCustom && askedIndex == lobbyIndex;
}
} // namespace iw5_normal_file
