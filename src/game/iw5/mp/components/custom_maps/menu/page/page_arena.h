#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace iw5_native_page
{
enum ValueKind
{
    DynamicFlags = 1,
    FocusIndex,
    EvaluatedRect,
    TimeValue,
    TextRect,
    CatalogIndex,
    EvaluatedFloat,
    TextResult,
    MaterialResult,
    ListState,
    ExpressionCache,
    DvarCache
};
struct ArenaPageRange
{
    unsigned offset, bytes, kind;
};
struct PageArenaRelocation
{
    unsigned patch, target, external;
};
struct ArenaPageOps
{
    void *user;
    bool (*currentOwnerAndNativeWrites)(void *);
    bool (*ownsFreshDestination)(void *, std::uint32_t, const unsigned char *, const unsigned char *, unsigned);
    bool (*provider)(void *, unsigned, std::uint32_t *);
    // Exact string/material/dvar/cache value identity. Mandatory for pointer-bearing
    // semantic values; structural graph pointers are never delegated to this hook.
    bool (*value)(void *, const ArenaPageRange &, const unsigned char *, const unsigned char *);
    unsigned catalogCount;
};
inline std::uint32_t PageReadBe32(const unsigned char *p)
{
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
inline void PageWriteBe32(unsigned char *p, std::uint32_t n)
{
    p[0] = static_cast<unsigned char>(n >> 24);
    p[1] = static_cast<unsigned char>(n >> 16);
    p[2] = static_cast<unsigned char>(n >> 8);
    p[3] = static_cast<unsigned char>(n);
}
inline bool PageExtentFits(unsigned offset, unsigned bytes, unsigned total)
{
    return bytes && offset <= total && bytes <= total - offset;
}
inline bool PageFloatFinite(const unsigned char *p)
{
    return (PageReadBe32(p) & 0x7f800000u) != 0x7f800000u;
}
inline bool PageValueInRange(const ArenaPageRange &r, const unsigned char *a, const unsigned char *e,
                             const ArenaPageOps &o)
{
    if (r.kind == DynamicFlags)
        return r.bytes == 4u && ((PageReadBe32(a) ^ PageReadBe32(e)) & ~6u) == 0u;
    if (r.kind == FocusIndex)
        return r.bytes == 4u && (PageReadBe32(a) == 0xffffffffu || PageReadBe32(a) < 49u);
    if (r.kind == CatalogIndex)
        return r.bytes == 4u && o.catalogCount && PageReadBe32(a) < o.catalogCount;
    if (r.kind == ListState)
        return r.bytes == 4u && (PageReadBe32(a) == 0xffffffffu || PageReadBe32(a) <= o.catalogCount + 49u);
    if (r.kind == TimeValue)
        return r.bytes == 4u;
    if (r.kind == EvaluatedFloat)
    {
        if (r.bytes % 4u)
            return false;
        for (unsigned i = 0; i < r.bytes; i += 4u)
            if (!PageFloatFinite(a + i))
                return false;
        return true;
    }
    if (r.kind == EvaluatedRect || r.kind == TextRect)
    {
        if (r.bytes != 20u)
            return false;
        for (unsigned i = 0; i < 16u; i += 4u)
            if (!PageFloatFinite(a + i))
                return false;
        return a[16] <= 4u && a[17] <= 4u && a[18] == e[18] && a[19] == e[19];
    }
    if (r.kind == TextResult || r.kind == MaterialResult || r.kind == ExpressionCache || r.kind == DvarCache)
        return o.value && o.value(o.user, r, a, e);
    return false;
}
// The page check behind VerifyPage, reporting where it refuses: code 1 arguments or owner, 2 a mutable range holds
// an invalid value (where = range offset), 3 unsorted ranges, 4 a byte outside every mutable range differs
// (where = byte offset), 5 owner lost at the end; 0 passes. VerifyPage is exactly code 0.
__declspec(noinline) inline unsigned DiagnosePage(const unsigned char *a, const unsigned char *e, unsigned bytes,
                                                  const ArenaPageRange *r, unsigned count, const ArenaPageOps &o,
                                                  unsigned &where)
{
    where = 0u;
    if (!a || !e || a == e || !bytes || bytes > 1048576u || !r || !count || !o.currentOwnerAndNativeWrites ||
        !o.currentOwnerAndNativeWrites(o.user) || !o.catalogCount || o.catalogCount > 1024u)
        return 1u;
    for (unsigned j = 0; j < count; ++j)
        if (!PageExtentFits(r[j].offset, r[j].bytes, bytes) ||
            !PageValueInRange(r[j], a + r[j].offset, e + r[j].offset, o))
        {
            where = r[j].offset;
            return 2u;
        }
    for (unsigned j = 1; j < count; ++j)
        if (r[j].offset < r[j - 1].offset)
        {
            where = r[j].offset;
            return 3u;
        }
    unsigned j = 0, end = 0;
    for (unsigned i = 0; i < bytes; ++i)
    {
        while (j < count && r[j].offset <= i)
        {
            const unsigned stop = r[j].offset + r[j].bytes;
            if (stop > end)
                end = stop;
            ++j;
        }
        if (i >= end && a[i] != e[i])
        {
            where = i;
            return 4u;
        }
    }
    return o.currentOwnerAndNativeWrites(o.user) ? 0u : 5u;
}
// Returns a closed page to its published bytes: every byte of a that differs from e is copied back.
// The caller proves the page is not on the menu stack. changed/first/last describe what the game left.
inline void RestorePageBytes(unsigned char *a, const unsigned char *e, unsigned bytes, unsigned &changed,
                             unsigned &first, unsigned &last)
{
    changed = 0u;
    first = last = 0u;
    for (unsigned i = 0; i < bytes; ++i)
        if (a[i] != e[i])
        {
            if (!changed)
                first = i;
            last = i;
            ++changed;
            a[i] = e[i];
        }
}
inline bool VerifyPage(const unsigned char *a, const unsigned char *e, unsigned bytes, const ArenaPageRange *r,
                       unsigned count, const ArenaPageOps &o)
{
    unsigned where = 0u;
    return DiagnosePage(a, e, bytes, r, count, o, where) == 0u;
}
// BindPage returns private prepared bytes only; it is never ReadyNativePointer.
// Root must freshly qualify owner/providers AFTER binding and before publication.
// Source-only binder. Root must reserve never-reused destinations and qualify
// ownership, providers and native write behavior before publishing any pointer.
inline bool BindPage(unsigned char *a, unsigned char *e, const unsigned char *blob, unsigned bytes, std::uint32_t base,
                     const PageArenaRelocation *r, unsigned count, const ArenaPageOps &o)
{
    if (!a || !e || !blob || a == e || a == blob || e == blob || !bytes || bytes > 1048576u || !base || (base & 3u) ||
        std::uint64_t(base) + bytes > 0x100000000ULL || !r || !count || !o.ownsFreshDestination ||
        !o.ownsFreshDestination(o.user, base, a, e, bytes))
        return false;
    std::memcpy(e, blob, bytes);
    for (unsigned i = 0; i < count; ++i)
    {
        if ((r[i].patch & 3u) || !PageExtentFits(r[i].patch, 4u, bytes) || PageReadBe32(blob + r[i].patch))
            return false;
        if (i && r[i].patch <= r[i - 1].patch)
            return false;
        std::uint32_t word = 0;
        if (r[i].external)
        {
            if (!o.provider || !o.provider(o.user, r[i].target, &word) || !word || (word & 3u))
                return false;
        }
        else
        {
            if ((r[i].target & 3u) || r[i].target >= bytes)
                return false;
            word = base + r[i].target;
        }
        PageWriteBe32(e + r[i].patch, word);
    }
    std::memcpy(a, e, bytes);
    return true;
}
} // namespace iw5_native_page
