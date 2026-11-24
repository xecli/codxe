#pragma once
#include <cstddef>
#include <cstring>

// Fixed-buffer forms of the usermaps path rules (common/usermaps.cpp: ZoneNameFromFastfilePath and
// FastfilePath) for the code that runs on the game's threads: those threads must not allocate from the
// plugin's heap. A heap block taken on a title thread can grow the heap into title memory, which the kernel
// frees when the title exits while the plugin (and its heap) stay loaded; the next launch then walked into
// that freed memory inside RtlAllocateHeap (MP -> SP -> MP).
namespace iw5
{
namespace mp
{
namespace usermaps_paths
{
const char *const DIRECTORY = "codxe:\\usermaps";

inline bool EndsWithI(const char *text, size_t length, const char *suffix)
{
    const size_t n = std::strlen(suffix);
    if (length < n)
        return false;
    for (size_t i = 0; i < n; ++i)
    {
        char a = text[length - n + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = static_cast<char>(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

// usermaps::IsMultiplayerName on the first length characters.
inline bool IsMultiplayerName(const char *name, size_t length)
{
    if (!length || length >= 64)
        return false;
    if ((length == 1 && name[0] == '.') || (length == 2 && name[0] == '.' && name[1] == '.'))
        return false;
    for (size_t i = 0; i < length; ++i)
    {
        const char c = name[i];
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!letter && !(c >= '0' && c <= '9') && c != '_' && c != '-' && c != '.')
            return false;
    }
    return length > 3 && (name[0] == 'm' || name[0] == 'M') && (name[1] == 'p' || name[1] == 'P') && name[2] == '_';
}

// The zone a fastfile path names: its basename without ".ff". False when the path is no fastfile or the
// zone does not fit.
inline bool ZoneFromPath(const char *path, char *out, size_t capacity)
{
    if (!out || !capacity)
        return false;
    out[0] = '\0';
    if (!path || !*path)
        return false;
    const char *basename = path;
    for (const char *c = path; *c; ++c)
        if (*c == '\\' || *c == '/' || *c == ':')
            basename = c + 1;
    const size_t length = std::strlen(basename);
    if (length <= 3 || !EndsWithI(basename, length, ".ff") || length - 3 >= capacity)
        return false;
    std::memcpy(out, basename, length - 3);
    out[length - 3] = '\0';
    return true;
}

// codxe:\usermaps\<folder>\<file>.ff for a zone (companion zones _load, _patch and _preview live in their map's
// folder). False when the zone is not a usermap zone or the path does not fit.
inline bool FastfilePath(const char *zone, char *out, size_t capacity)
{
    if (!out || !capacity)
        return false;
    out[0] = '\0';
    if (!zone)
        return false;
    size_t file = std::strlen(zone);
    if (file >= 80)
        return false;
    if (EndsWithI(zone, file, ".ff"))
        file -= 3;
    size_t folder = file;
    if (EndsWithI(zone, folder, "_load"))
        folder -= 5;
    else if (EndsWithI(zone, folder, "_patch"))
        folder -= 6;
    else if (EndsWithI(zone, folder, "_preview"))
        folder -= 8;
    if (!IsMultiplayerName(zone, folder))
        return false;
    const size_t directory = std::strlen(DIRECTORY);
    const size_t total = directory + 1 + folder + 1 + file + 3;
    if (total >= capacity)
        return false;
    size_t at = 0;
    std::memcpy(out + at, DIRECTORY, directory);
    at += directory;
    out[at++] = '\\';
    std::memcpy(out + at, zone, folder);
    at += folder;
    out[at++] = '\\';
    std::memcpy(out + at, zone, file);
    at += file;
    std::memcpy(out + at, ".ff", 3);
    at += 3;
    out[at] = '\0';
    return true;
}

// Lowercase hex of a digest into out (at least 2 * size + 1 bytes).
// The usermaps folder of a usermap zone: the zone name without _load, _patch or _preview (mp_x_load -> mp_x).
inline bool MapFolderOfZone(const char *zone, char *out, size_t capacity)
{
    if (!out || !capacity)
        return false;
    out[0] = '\0';
    if (!zone)
        return false;
    size_t folder = std::strlen(zone);
    if (folder >= 80)
        return false;
    if (EndsWithI(zone, folder, "_load"))
        folder -= 5;
    else if (EndsWithI(zone, folder, "_patch"))
        folder -= 6;
    else if (EndsWithI(zone, folder, "_preview"))
        folder -= 8;
    if (!IsMultiplayerName(zone, folder) || folder >= capacity)
        return false;
    std::memcpy(out, zone, folder);
    out[folder] = '\0';
    return true;
}

// TU24 asset types the usermap zone rule below looks at.
const int ASSET_TYPE_IMAGE_ID = 0x08;
const int ASSET_TYPE_FONT_ID = 0x16;
const int ASSET_TYPE_RAWFILE_ID = 0x24;

// Assets a usermap zone must not replace because they are global to the game: the arena map lists (every
// .arena rawfile; they differ with the DLC a player owns) and fonts. A name starting with ',' is the engine's
// reference to an asset loaded elsewhere, not a replacement. The 2d technique set, which every stock _load zone
// ships, is not covered.
inline bool IsGlobalAsset(int type, const char *name)
{
    if (!name || !name[0] || name[0] == ',')
        return false;
    if (type == ASSET_TYPE_FONT_ID)
        return true;
    return type == ASSET_TYPE_RAWFILE_ID && EndsWithI(name, std::strlen(name), ".arena");
}

inline void Hex(const unsigned char *digest, size_t size, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < size; ++i)
    {
        out[2 * i] = digits[digest[i] >> 4];
        out[2 * i + 1] = digits[digest[i] & 15];
    }
    out[2 * size] = '\0';
}
} // namespace usermaps_paths
} // namespace mp
} // namespace iw5
