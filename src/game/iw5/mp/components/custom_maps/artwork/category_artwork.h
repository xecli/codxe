#pragma once
#include "../menu/map_list_read.h"
#include "../menu/expected_category.h"
namespace iw5_custom_map_menu
{
// Filled ONLY from the separate actual FrontendObservation, plus its
// production-authenticated manifest binding. Pair counters are never inputs.
struct ArtworkCompletion
{
    bool authenticated, bound, attempted, active, completed, failed, consumed;
    std::uint64_t generation, observedHeaders, ownedHeaders, initializedAuth, completedHeaders;
};
struct ArtworkProviders
{
    std::uint32_t material, technique, image, textureTable, techniqueSlot4, stateTable;
    unsigned char materialWire[88], textureWire[12], techniqueWire[160], imageDescriptor[20];
};
struct ArtworkOps
{
    UiReadOps ui;
    // Actual separate UI transport observation; no hash/name-only ready shortcut.
    UiReadState (*completion)(void *, ArtworkCompletion &);
    // Current qualified DB_Find type/name,allowDefault=0. Must acquire FULL
    // physical owner/frontend/DB-code+queue+event guards before and after call.
    UiReadState (*lookup)(void *, unsigned, const char *, std::uint32_t &);
};
inline UiReadState ArtworkCompleted(const ArtworkCompletion &c)
{
    if (c.failed)
        return UiRefused;
    if (!c.authenticated || !c.bound || !c.attempted || c.active || !c.completed || !c.consumed)
        return UiPending;
    return c.generation == 1u && c.observedHeaders == 1u && c.ownedHeaders == 1u && c.initializedAuth == 1u &&
                   c.completedHeaders == 1u
               ? UiReady
               : UiRefused;
}
class NativeCategoryArtwork
{
    const ArtworkOps &o_;
    NativeCategoryArtwork(const NativeCategoryArtwork &);
    NativeCategoryArtwork &operator=(const NativeCategoryArtwork &);
    static bool Ptr(std::uint32_t p, unsigned n)
    {
        return p && !(p & 3u) && p != 0xfffffffcu && std::uint64_t(p) + n <= 0x100000000ULL;
    }
    UiReadState Lookup(unsigned type, const char *name, std::uint32_t &p)
    {
        p = 0;
        if (!o_.lookup || !o_.ui.guard)
            return UiRefused;
        UiReadState s = o_.ui.guard(o_.ui.user, 0);
        if (s != UiReady)
            return s;
        s = o_.lookup(o_.ui.user, type, name, p);
        if (s != UiReady)
            return s;
        if (!Ptr(p, type == 5 ? 88u : type == 7 ? 160u : 112u))
            return UiRefused;
        return o_.ui.guard(o_.ui.user, 0);
    }
    UiReadState Name(UiReadBatch &b, std::uint32_t p, const char *name)
    {
        const unsigned n = static_cast<unsigned>(std::strlen(name) + 1u);
        if (n > 64u)
            return UiRefused;
        unsigned char v[64];
        UiReadState s = b.Read(p, v, n);
        return s != UiReady ? s : std::memcmp(v, name, n) ? UiRefused : UiReady;
    }
    UiReadState Observe(ArtworkCompletion &c)
    {
        if (!o_.completion)
            return UiRefused;
        UiReadState s = o_.completion(o_.ui.user, c);
        return s == UiReady ? ArtworkCompleted(c) : s;
    }
    UiReadState Capture(ArtworkProviders &p)
    {
        UiReadBatch b(o_.ui);
        UiReadState s = b.Begin();
        if (s != UiReady)
            return s;
        if ((s = b.Read(p.material, p.materialWire, 88)) != UiReady)
            return s;
        if ((s = Name(b, UiReadBatch::Be(p.materialWire), "iw5_custom_maps_category")) != UiReady)
            return s;
        if (p.materialWire[61] != 1u || p.materialWire[62] || p.materialWire[63] != 1u || p.materialWire[67] ||
            UiReadBatch::Be(p.materialWire + 68) != p.technique || UiReadBatch::Be(p.materialWire + 76) ||
            UiReadBatch::Be(p.materialWire + 84))
            return UiRefused;
        p.textureTable = UiReadBatch::Be(p.materialWire + 72);
        p.stateTable = UiReadBatch::Be(p.materialWire + 80);
        if (!Ptr(p.textureTable, 12) || !Ptr(p.stateTable, 8))
            return UiRefused;
        if ((s = b.Read(p.textureTable, p.textureWire, 12)) != UiReady)
            return s;
        if (std::memcmp(p.textureWire, category_artwork::TextureInfo, 4) || p.textureWire[7] ||
            UiReadBatch::Be(p.textureWire + 8) != p.image)
            return UiRefused;
        unsigned char state[8];
        if ((s = b.Read(p.stateTable, state, 8)) != UiReady)
            return s;
        if ((s = b.Read(p.technique, p.techniqueWire, 160)) != UiReady)
            return s;
        if ((s = Name(b, UiReadBatch::Be(p.techniqueWire), "iw5_custom_maps_2d")) != UiReady)
            return s;

        for (unsigned i = 0; i < 37u; ++i)
        {
            const std::uint32_t slot = UiReadBatch::Be(p.techniqueWire + 12u + i * 4u);
            if (i == 4u)
            {
                if (!Ptr(slot, 116))
                    return UiRefused;
                p.techniqueSlot4 = slot;
            }
        }
        unsigned char pass[116];
        if ((s = b.Read(p.techniqueSlot4, pass, sizeof(pass))) != UiReady)
            return s;
        if ((s = Name(b, UiReadBatch::Be(pass), "trivial_vertcol_simple2d")) != UiReady)
            return s;
        if (pass[4] || pass[5] || pass[6] || pass[7] != 1u)
            return UiRefused;
        // Source-qualified native single pass: declaration,9 variant shaders,main,
        // pixel shader and3argument records. GPU/device payload upload is not inferred.
        if (!Ptr(UiReadBatch::Be(pass + 8), 88) || !Ptr(UiReadBatch::Be(pass + 96), 16) ||
            !Ptr(UiReadBatch::Be(pass + 100), 16) || !Ptr(UiReadBatch::Be(pass + 112), 24))
            return UiRefused;
        for (unsigned i = 0; i < 21u; ++i)
        {
            const std::uint32_t v = UiReadBatch::Be(pass + 12u + i * 4u);
            if (v && !Ptr(v, 16))
                return UiRefused;
        }
        unsigned char image[112];
        if ((s = b.Read(p.image, image, 112)) != UiReady)
            return s;
        if ((s = Name(b, UiReadBatch::Be(image + 108), "iw5_custom_maps_category_image")) != UiReady)
            return s;
        std::memcpy(p.imageDescriptor, image + 52, 20);
        if (std::memcmp(p.imageDescriptor, category_artwork::ImageDescriptor, 20))
            return UiRefused;
        // Resource52 and union+48 may contain relocated GPU/physical addresses.
        // They are readable as part of Image112, never compared to serialized bytes,
        // dereferenced, masked by guesses, or used as a rendering-success claim.
        return b.End();
    }

  public:
    explicit NativeCategoryArtwork(const ArtworkOps &o) : o_(o)
    {
    }
    UiReadState Resolve(ArtworkProviders &out)
    {
        out = ArtworkProviders();
        ArtworkCompletion before = {};
        UiReadState s = Observe(before);
        if (s != UiReady)
            return s;
        ArtworkProviders p = {};
        if ((s = Lookup(5, "iw5_custom_maps_category", p.material)) != UiReady)
            return s;
        if ((s = Lookup(7, "iw5_custom_maps_2d", p.technique)) != UiReady)
            return s;
        if ((s = Lookup(8, "iw5_custom_maps_category_image", p.image)) != UiReady)
            return s;
        if ((s = Capture(p)) != UiReady)
            return s;
        ArtworkProviders again = {};
        if ((s = Lookup(5, "iw5_custom_maps_category", again.material)) != UiReady)
            return s;
        if ((s = Lookup(7, "iw5_custom_maps_2d", again.technique)) != UiReady)
            return s;
        if ((s = Lookup(8, "iw5_custom_maps_category_image", again.image)) != UiReady)
            return s;
        if ((s = Capture(again)) != UiReady)
            return s;
        if (std::memcmp(&p, &again, sizeof(p)))
            return UiPending;
        ArtworkCompletion after = {};
        if ((s = Observe(after)) != UiReady)
            return s;
        if (before.authenticated != after.authenticated || before.bound != after.bound ||
            before.attempted != after.attempted || before.active != after.active ||
            before.completed != after.completed || before.failed != after.failed || before.consumed != after.consumed ||
            before.generation != after.generation || before.observedHeaders != after.observedHeaders ||
            before.ownedHeaders != after.ownedHeaders || before.initializedAuth != after.initializedAuth ||
            before.completedHeaders != after.completedHeaders)
            return UiPending;
        out = p;
        return UiReady;
    }
};
} // namespace iw5_custom_map_menu
