#pragma once

// Platform-neutral parts of the IW5 drop-in overrides (overrides.cpp): which asset a file in the active mod
// folder replaces, the string-table CSV reader, the zlib wrapper a rawfile needs, and the DDS header the image
// replacement and imagedump use. Kept free of console types so it also compiles for a desktop host.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace iw5
{
namespace mp
{
namespace overrides_format
{
enum FileKind
{
    FILE_IGNORED = 0,
    FILE_MOD_ZONE,     // mod.ff at the folder root
    FILE_IMAGE,        // images/<image name>.dds
    FILE_SCRIPT,       // <path>.gscbin (counted; served by the script loader)
    FILE_STRING_TABLE, // <path>.csv
    FILE_RAWFILE,      // any other file: a rawfile at its game path
};

inline bool EndsWithNoCase(const char *text, const char *suffix)
{
    const size_t n = std::strlen(text), m = std::strlen(suffix);
    if (m > n)
        return false;
    for (size_t i = 0; i < m; ++i)
    {
        char a = text[n - m + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = static_cast<char>(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

// True when text starts with prefix, letter case ignored.
inline bool StartsWithNoCase(const char *text, const char *prefix)
{
    for (; *prefix; ++text, ++prefix)
    {
        char a = *text, b = *prefix;
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = static_cast<char>(b - 'A' + 'a');
        if (a != b)
            return false; // also at the end of text
    }
    return true;
}

// Files a desktop shell leaves in folders (desktop.ini, Thumbs.db, ._ and other dot files): never a game asset.
inline bool IsShellFile(const char *relative)
{
    const char *slash = std::strrchr(relative, '/');
    const char *base = slash ? slash + 1 : relative;
    return base[0] == '.' || (std::strlen(base) == 11 && EndsWithNoCase(base, "desktop.ini")) ||
           (std::strlen(base) == 9 && EndsWithNoCase(base, "thumbs.db"));
}

// A text note a mod ships for people, not for the game: a file named README* or ending in .md in any folder, and
// any .txt file at the folder root (the game has no rawfile ending in .txt outside a folder).
inline bool IsNoteFile(const char *relative)
{
    const char *slash = std::strrchr(relative, '/');
    const char *base = slash ? slash + 1 : relative;
    return StartsWithNoCase(base, "readme") || EndsWithNoCase(base, ".md") ||
           (!slash && EndsWithNoCase(base, ".txt"));
}

// The optional info file of a mod or map folder, mod.json at the folder root: what the game files cannot say about
// the package (display name, description, the maps it supports). Reserved: never an asset, whether or not this build
// reads it.
const char MOD_INFO_FILE[] = "mod.json";
inline bool IsModInfoFile(const char *relative)
{
    return std::strlen(relative) == sizeof(MOD_INFO_FILE) - 1 && EndsWithNoCase(relative, MOD_INFO_FILE);
}

// A file under scriptdata/: data the mod's scripts read and write with openfile, never an asset.
inline bool IsScriptDataFile(const char *relative)
{
    return StartsWithNoCase(relative, "scriptdata/");
}

// relative: the file's path inside the mod folder with '/' separators. asset receives the asset name the file
// replaces (the image name for an image, the game path otherwise). imagedump.txt (the imagedump list), the info file
// (mod.json), notes, script data and desktop shell files are ignored; the images/ and scriptdata/ folder names may be
// in any letter case.
inline FileKind ClassifyModFile(const char *relative, char *asset, size_t capacity)
{
    if (!relative || !relative[0] || !asset || capacity < 2)
        return FILE_IGNORED;
    asset[0] = '\0';
    const size_t n = std::strlen(relative);
    if (n >= capacity || relative[0] == '/' || std::strstr(relative, "..") != nullptr)
        return FILE_IGNORED;
    if (EndsWithNoCase(relative, "mod.ff") && n == 6)
        return FILE_MOD_ZONE;
    if (EndsWithNoCase(relative, ".ff") || (n == 13 && EndsWithNoCase(relative, "imagedump.txt")) ||
        IsShellFile(relative) || IsModInfoFile(relative) || IsNoteFile(relative) || IsScriptDataFile(relative))
        return FILE_IGNORED;
    if (n > 11 && StartsWithNoCase(relative, "images/") && EndsWithNoCase(relative, ".dds") &&
        std::strchr(relative + 7, '/') == nullptr)
    {
        std::memcpy(asset, relative + 7, n - 11);
        asset[n - 11] = '\0';
        return FILE_IMAGE;
    }
    std::memcpy(asset, relative, n + 1);
    if (EndsWithNoCase(relative, ".gscbin"))
    {
        asset[n - 7] = '\0';
        return FILE_SCRIPT;
    }
    return EndsWithNoCase(relative, ".csv") ? FILE_STRING_TABLE : FILE_RAWFILE;
}

// A gsc-tool binary (.gscbin): "GSC\0", then little-endian compressedLen, len and bytecodeLen (as gsc-tool writes
// them), then the compressed source of compressedLen bytes and the bytecode, which runs to the end of the file. Returns
// false for anything else.
inline unsigned ReadGscLe32(const unsigned char *p)
{
    return (static_cast<unsigned>(p[3]) << 24) | (static_cast<unsigned>(p[2]) << 16) |
           (static_cast<unsigned>(p[1]) << 8) | p[0];
}
struct GscBinInfo
{
    unsigned compressedLen, len, bytecodeLen;
};
inline bool ParseGscBin(const unsigned char *data, size_t size, GscBinInfo &out)
{
    if (!data || size < 16 || std::memcmp(data, "GSC\0", 4) != 0)
        return false;
    const unsigned compressed = ReadGscLe32(data + 4), length = ReadGscLe32(data + 8),
                   bytecode = ReadGscLe32(data + 12);
    const size_t payload = size - 16;
    if (compressed > payload || bytecode != payload - compressed || !bytecode)
        return false;
    out.compressedLen = compressed;
    out.len = length;
    out.bytecodeLen = bytecode;
    return true;
}

// An image name imagedump accepts (it becomes a file name): 1 to 63 characters of letters, digits and _ ~ $ - . ,
// not starting with a dot.
inline bool IsDumpImageName(const char *name)
{
    if (!name || !name[0] || name[0] == '.')
        return false;
    size_t n = 0;
    for (; name[n]; ++n)
    {
        const char c = name[n];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                        c == '~' || c == '$' || c == '-' || c == '.' || c == ',';
        if (!ok || n >= 63)
            return false;
    }
    return true;
}

// The engine's string-table cell hash: 31 times the hash plus each lowercased character.
inline int CellHash(const char *text)
{
    std::uint32_t h = 0;
    for (; text && *text; ++text)
    {
        unsigned char c = static_cast<unsigned char>(*text);
        if (c >= 'A' && c <= 'Z')
            c = static_cast<unsigned char>(c - 'A' + 'a');
        h = h * 31u + c;
    }
    return static_cast<int>(h);
}

struct Cell
{
    const char *text;
    int hash;
};

// The most columns a string table file may have (ParseCsv keeps one line's cell starts on the stack).
const unsigned MAX_CSV_COLUMNS = 256;

// Splits a CSV text in place (commas, CR/LF line ends, no quoting) into rows x columns cells, row-major. Short
// rows are padded with empty cells. Without cells, only counts (the caller checks the counts: a count over
// MAX_CSV_COLUMNS is refused only when cells are given). False if the table does not fit the capacity.
inline bool ParseCsv(char *text, size_t length, Cell *cells, unsigned capacity, unsigned &rows, unsigned &columns)
{
    static const char empty[] = "";
    rows = columns = 0;
    if (!text)
        return false;
    // First pass: dimensions.
    unsigned lineCells = 1;
    bool lineHasText = false;
    for (size_t i = 0; i <= length; ++i)
    {
        const char c = i < length ? text[i] : '\n';
        if (c == ',')
        {
            ++lineCells;
            lineHasText = true;
        }
        else if (c == '\n')
        {
            if (lineHasText)
            {
                ++rows;
                if (lineCells > columns)
                    columns = lineCells;
            }
            lineCells = 1;
            lineHasText = false;
        }
        else if (c != '\r')
            lineHasText = true;
    }
    if (!cells)
        return true;
    if (!rows || static_cast<unsigned long long>(rows) * columns > capacity)
        return false;
    // Second pass: cut the cells (a line's cell starts are kept until the line is known to hold text).
    if (columns > MAX_CSV_COLUMNS)
        return false;
    const char *starts[MAX_CSV_COLUMNS];
    unsigned row = 0, count = 0;
    char *start = text;
    lineHasText = false;
    for (size_t i = 0; i <= length && row < rows; ++i)
    {
        const char c = i < length ? text[i] : '\n';
        if (c == ',' || c == '\n')
        {
            if (i < length)
                text[i] = '\0';
            if (i > 0 && text[i - 1] == '\r')
                text[i - 1] = '\0';
            if (count < MAX_CSV_COLUMNS)
                starts[count++] = start;
            if (c == ',')
                lineHasText = true;
            else
            {
                if (lineHasText)
                {
                    for (unsigned k = 0; k < columns; ++k)
                    {
                        Cell &cell = cells[row * columns + k];
                        cell.text = k < count ? starts[k] : empty;
                        cell.hash = CellHash(cell.text);
                    }
                    ++row;
                }
                count = 0;
                lineHasText = false;
            }
            start = text + i + 1;
        }
        else if (c != '\r')
            lineHasText = true;
    }
    return row == rows;
}

// The engine always inflates a rawfile (zlib stream of compressedLen bytes into len bytes), so a loose file is
// wrapped in a zlib stream of stored blocks: no compression, exact bytes.
inline size_t StoredZlibSize(size_t length)
{
    const size_t blocks = length ? (length + 65534) / 65535 : 1;
    return 2 + blocks * 5 + length + 4;
}

inline size_t WriteStoredZlib(const unsigned char *source, size_t length, unsigned char *out)
{
    size_t at = 0;
    out[at++] = 0x78;
    out[at++] = 0x01;
    std::uint32_t a = 1, b = 0;
    size_t done = 0;
    do
    {
        const size_t n = length - done > 65535 ? 65535 : length - done;
        out[at++] = done + n == length ? 1 : 0;
        out[at++] = static_cast<unsigned char>(n);
        out[at++] = static_cast<unsigned char>(n >> 8);
        out[at++] = static_cast<unsigned char>(~n);
        out[at++] = static_cast<unsigned char>(~n >> 8);
        for (size_t i = 0; i < n; ++i)
        {
            const unsigned char c = source[done + i];
            out[at++] = c;
            a = (a + c) % 65521u;
            b = (b + a) % 65521u;
        }
        done += n;
    } while (done < length);
    const std::uint32_t adler = (b << 16) | a;
    out[at++] = static_cast<unsigned char>(adler >> 24);
    out[at++] = static_cast<unsigned char>(adler >> 16);
    out[at++] = static_cast<unsigned char>(adler >> 8);
    out[at++] = static_cast<unsigned char>(adler);
    return at;
}

// The .dds files the image replacement accepts and imagedump writes: legacy 128-byte header, one 2D image or a cube
// map (DDSCAPS2_CUBEMAP with all six faces, +X -X +Y -Y +Z -Z, each face with its mip levels), the mip levels in
// order, little-endian, linear (not tiled) block data.
enum DdsFormat
{
    DDS_UNKNOWN = 0,
    DDS_DXT1,
    DDS_DXT3,
    DDS_DXT5,
    DDS_DXN,
    DDS_A8R8G8B8,
};

struct DdsInfo
{
    std::uint32_t width, height, mipCount;
    DdsFormat format;
    std::uint32_t faces; // 6: a cube map with all six faces; 1 otherwise (also a cube with fewer faces: see cube)
    bool cube;           // DDSCAPS2_CUBEMAP is set (with any faces)
};

inline std::uint32_t ReadLe32(const unsigned char *p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

inline void WriteLe32(unsigned char *p, std::uint32_t v)
{
    p[0] = static_cast<unsigned char>(v);
    p[1] = static_cast<unsigned char>(v >> 8);
    p[2] = static_cast<unsigned char>(v >> 16);
    p[3] = static_cast<unsigned char>(v >> 24);
}

const std::uint32_t DDS_MAGIC_LE = 0x20534444; // "DDS "
const std::uint32_t DDPF_FOURCC_FLAG = 0x4, DDPF_RGB_FLAG = 0x40, DDPF_ALPHA_FLAG = 0x1;
const std::uint32_t DDSCAPS_COMPLEX = 0x8, DDSCAPS2_CUBEMAP = 0x200, DDSCAPS2_CUBEMAP_ALLFACES = 0xFC00;

inline std::uint32_t FourCC(char a, char b, char c, char d)
{
    return static_cast<std::uint32_t>(static_cast<unsigned char>(a)) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(b)) << 8) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(c)) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(d)) << 24);
}

inline bool ParseDds(const unsigned char *data, size_t size, DdsInfo &info)
{
    std::memset(&info, 0, sizeof(info));
    if (!data || size < 128 || ReadLe32(data) != DDS_MAGIC_LE || ReadLe32(data + 4) != 124)
        return false;
    info.height = ReadLe32(data + 12);
    info.width = ReadLe32(data + 16);
    info.mipCount = ReadLe32(data + 28);
    if (!info.mipCount)
        info.mipCount = 1;
    const std::uint32_t caps2 = ReadLe32(data + 112);
    info.cube = (caps2 & DDSCAPS2_CUBEMAP) != 0;
    info.faces = info.cube && (caps2 & DDSCAPS2_CUBEMAP_ALLFACES) == DDSCAPS2_CUBEMAP_ALLFACES ? 6u : 1u;
    const std::uint32_t flags = ReadLe32(data + 80), fourCC = ReadLe32(data + 84);
    if (flags & DDPF_FOURCC_FLAG)
    {
        if (fourCC == FourCC('D', 'X', '1', '0'))
            return false; // the DX10 header extension is not accepted
        info.format = fourCC == FourCC('D', 'X', 'T', '1')   ? DDS_DXT1
                      : fourCC == FourCC('D', 'X', 'T', '3') ? DDS_DXT3
                      : fourCC == FourCC('D', 'X', 'T', '5') ? DDS_DXT5
                      : fourCC == FourCC('A', 'T', 'I', '2') ? DDS_DXN
                                                             : DDS_UNKNOWN;
    }
    else if ((flags & DDPF_RGB_FLAG) && ReadLe32(data + 88) == 32 && ReadLe32(data + 92) == 0x00FF0000u &&
             ReadLe32(data + 96) == 0x0000FF00u && ReadLe32(data + 100) == 0x000000FFu &&
             ReadLe32(data + 104) == 0xFF000000u)
        info.format = DDS_A8R8G8B8;
    return info.format != DDS_UNKNOWN && info.width && info.height && info.width <= 8192 && info.height <= 8192 &&
           info.mipCount <= 16;
}

// cube: a cube map header (the six faces follow, each with its levels).
inline bool BuildDds(unsigned char out[128], DdsFormat format, std::uint32_t width, std::uint32_t height,
                     std::uint32_t mipCount, std::uint32_t linearSize, bool cube = false)
{
    std::memset(out, 0, 128);
    std::uint32_t flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, caps = 0x1000;
    if (mipCount > 1)
    {
        flags |= 0x20000;
        caps |= 0x8 | 0x400000;
    }
    WriteLe32(out, DDS_MAGIC_LE);
    WriteLe32(out + 4, 124);
    WriteLe32(out + 8, flags);
    WriteLe32(out + 12, height);
    WriteLe32(out + 16, width);
    WriteLe32(out + 20, linearSize);
    WriteLe32(out + 24, 1);
    WriteLe32(out + 28, mipCount);
    WriteLe32(out + 76, 32);
    switch (format)
    {
    case DDS_DXT1:
        WriteLe32(out + 80, DDPF_FOURCC_FLAG);
        WriteLe32(out + 84, FourCC('D', 'X', 'T', '1'));
        break;
    case DDS_DXT3:
        WriteLe32(out + 80, DDPF_FOURCC_FLAG);
        WriteLe32(out + 84, FourCC('D', 'X', 'T', '3'));
        break;
    case DDS_DXT5:
        WriteLe32(out + 80, DDPF_FOURCC_FLAG);
        WriteLe32(out + 84, FourCC('D', 'X', 'T', '5'));
        break;
    case DDS_DXN:
        WriteLe32(out + 80, DDPF_FOURCC_FLAG);
        WriteLe32(out + 84, FourCC('A', 'T', 'I', '2'));
        break;
    case DDS_A8R8G8B8:
        WriteLe32(out + 80, DDPF_RGB_FLAG | DDPF_ALPHA_FLAG);
        WriteLe32(out + 88, 32);
        WriteLe32(out + 92, 0x00FF0000u);
        WriteLe32(out + 96, 0x0000FF00u);
        WriteLe32(out + 100, 0x000000FFu);
        WriteLe32(out + 104, 0xFF000000u);
        break;
    default:
        return false;
    }
    if (cube)
    {
        caps |= DDSCAPS_COMPLEX;
        WriteLe32(out + 112, DDSCAPS2_CUBEMAP | DDSCAPS2_CUBEMAP_ALLFACES);
    }
    WriteLe32(out + 108, caps);
    return true;
}

// A structured data enum's entries as the game keeps them (StructuredDataEnumEntry, 8 bytes on the console):
// sorted by their string, byte by byte, for the game's string lookup (TU24 IDA 0x82315E38, a binary search); the
// index is the value stored in the data, found by a linear search (0x82316400).
struct EnumEntry
{
    const char *string;
    unsigned short index;
};

// The game's string lookup (0x82315E38): unsigned byte compare, binary search over count entries. Position or -1.
inline int FindEnumString(const EnumEntry *entries, int count, const char *s)
{
    int lo = 0, hi = count;
    while (lo < hi)
    {
        const int mid = (lo + hi) / 2;
        const unsigned char *a = reinterpret_cast<const unsigned char *>(s);
        const unsigned char *b = reinterpret_cast<const unsigned char *>(entries[mid].string);
        while (*a && *a == *b)
            ++a, ++b;
        const int d = static_cast<int>(*a) - static_cast<int>(*b);
        if (!d)
            return mid;
        if (d < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return -1;
}

// Copies the count entries of an enum into out with one more entry, name, at the next index (count): existing
// indices keep their values, so data saved or sent with the enum (match rules, recipes) reads the same. Refused
// unless the entries are strictly sorted (the game's lookup needs it), their indices are exactly 0..count-1, name is
// not an entry yet, and count + 1 fits both the enum's reserved entries (which size the stored value, so the data
// layout does not change), out and 1024 entries. The new entry goes at its sorted position. Returns the new count,
// or 0.
inline int AppendEnumEntry(const EnumEntry *entries, int count, int reserved, const char *name, EnumEntry *out,
                           unsigned capacity)
{
    if (!entries || !name || !name[0] || !out || count <= 0 || count + 1 > reserved ||
        static_cast<unsigned>(count) + 1u > capacity || count > 1023)
        return 0;
    unsigned seen[1024 / 32] = {};
    for (int i = 0; i < count; ++i)
    {
        const unsigned v = entries[i].index;
        if (!entries[i].string || v >= static_cast<unsigned>(count) || (seen[v / 32] >> (v % 32) & 1u))
            return 0;
        seen[v / 32] |= 1u << (v % 32);
        if (i && std::strcmp(entries[i - 1].string, entries[i].string) >= 0)
            return 0;
    }
    if (FindEnumString(entries, count, name) >= 0)
        return 0;
    int k = 0;
    bool placed = false;
    for (int i = 0; i < count; ++i)
    {
        if (!placed && std::strcmp(name, entries[i].string) < 0)
        {
            out[k].string = name;
            out[k++].index = static_cast<unsigned short>(count);
            placed = true;
        }
        out[k++] = entries[i];
    }
    if (!placed)
    {
        out[k].string = name;
        out[k++].index = static_cast<unsigned short>(count);
    }
    return k;
}

// The server's list of valid gametypes, rawfile maps/mp/gametypes/_gametypes.txt (code_post_gfx_mp): one
// gametype name per token (the game's parser, TU24 IDA 0x82260DD0, reads it with its token reader: tokens separated
// by white space). The server spawn (0x822C5548) checks g_gametype against this list (0x822C3A20, 0x82261080) and
// sets "dm" when it is not there. The parsed lists hold 32 entries: the server's (0x82FC0EEC, 132 bytes each) and the
// UI's (0x822E77B8, two lists of 32, the second with one blank entry first), so a list may have at most 31 names.
const unsigned GAMETYPE_LIST_MAX = 31;
const unsigned GAMETYPE_NAME_MAX = 63; // the game copies a name into 64 bytes

inline bool GametypeListSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Number of names in the list text and whether name is one of them (exact, as the game's string compare).
inline unsigned GametypeListScan(const char *text, size_t length, const char *name, bool &found)
{
    found = false;
    unsigned count = 0;
    const size_t m = name ? std::strlen(name) : 0u;
    size_t i = 0;
    while (i < length)
    {
        while (i < length && GametypeListSpace(text[i]))
            ++i;
        if (i >= length)
            break;
        const size_t start = i;
        while (i < length && !GametypeListSpace(text[i]))
            ++i;
        ++count;
        if (m && i - start == m && !std::memcmp(text + start, name, m))
            found = true;
    }
    return count;
}

// Writes the list text with name appended as a last line (CR LF before it, as the stock file's lines) into out.
// Refused (0) unless every character of the text is printable or white space, name is a plain token (letters,
// digits, '_') of at most GAMETYPE_NAME_MAX characters, the list does not have it yet, the list keeps every one of its
// names, the new count fits GAMETYPE_LIST_MAX and the result fits capacity. Returns the new length.
inline size_t AppendGametypeListEntry(const char *text, size_t length, const char *name, char *out, size_t capacity)
{
    if (!text || !length || !name || !out)
        return 0;
    const size_t m = std::strlen(name);
    if (!m || m > GAMETYPE_NAME_MAX)
        return 0;
    for (size_t i = 0; i < m; ++i)
    {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    for (size_t i = 0; i < length; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (!(c >= 0x20 && c < 0x7f) && !GametypeListSpace(static_cast<char>(c)))
            return 0;
    }
    bool found = false;
    const unsigned count = GametypeListScan(text, length, name, found);
    if (found || !count || count + 1u > GAMETYPE_LIST_MAX)
        return 0;
    const bool endsWithLine = text[length - 1] == '\n';
    const size_t total = length + (endsWithLine ? 0u : 2u) + m;
    if (total > capacity)
        return 0;
    std::memcpy(out, text, length);
    size_t at = length;
    if (!endsWithLine)
    {
        out[at++] = '\r';
        out[at++] = '\n';
    }
    std::memcpy(out + at, name, m);
    return total;
}

// Whether text (a map's entity string) holds value as a quoted token, "value" (a key's value such as a
// targetname): exact bytes, bounded by length.
inline bool ContainsQuotedValue(const char *text, size_t length, const char *value)
{
    const size_t m = value ? std::strlen(value) : 0u;
    if (!text || !m || length < m + 2u)
        return false;
    for (size_t i = 0; i + m + 2u <= length; ++i)
        if (text[i] == '"' && text[i + m + 1u] == '"' && !std::memcmp(text + i + 1u, value, m))
            return true;
    return false;
}

// The map a map's entities belong to: their asset name is maps/mp/<map>.d3dbsp, the map is its basename without
// the extension, in lower case. False when the name has no basename or it does not fit.
inline bool MapFromEntsName(const char *name, char *out, size_t capacity)
{
    if (!out || !capacity)
        return false;
    out[0] = '\0';
    if (!name)
        return false;
    const char *base = name;
    for (const char *p = name; *p; ++p)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    size_t n = std::strlen(base);
    for (size_t i = 0; i < n; ++i)
        if (base[i] == '.')
            n = i;
    if (!n || n >= capacity)
        return false;
    for (size_t i = 0; i < n; ++i)
        out[i] = base[i] >= 'A' && base[i] <= 'Z' ? static_cast<char>(base[i] - 'A' + 'a') : base[i];
    out[n] = '\0';
    return true;
}

// One line of the nuke site record (mapsites.txt): "<map> <0|1>", 1 when the map's entities hold a nuke site.
// Blank lines and lines that start with # are no entries. The map is returned in lower case.
inline bool ParseMapSiteLine(const char *line, size_t length, char *map, size_t capacity, int &site)
{
    size_t i = 0, n = 0;
    while (i < length && (line[i] == ' ' || line[i] == '\t'))
        ++i;
    for (; i < length && line[i] != ' ' && line[i] != '\t' && line[i] != '\r'; ++i, ++n)
    {
        const char c = line[i];
        const bool ok =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok || n + 1u >= capacity)
            return false;
        map[n] = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    if (!n)
        return false;
    map[n] = '\0';
    while (i < length && (line[i] == ' ' || line[i] == '\t'))
        ++i;
    if (i >= length || (line[i] != '0' && line[i] != '1'))
        return false;
    site = line[i] - '0';
    for (++i; i < length; ++i)
        if (line[i] != ' ' && line[i] != '\t' && line[i] != '\r')
            return false;
    return true;
}

// The active mod's name as shown on screen (load summary, ticker): at most maxChars characters; a longer name keeps
// its first maxChars - 3 characters followed by "...". A folder name can be up to 42 characters (FATX), too wide
// for the notification. out must hold maxChars + 1 characters; maxChars below 4 shows the name cut to maxChars.
inline void ShortModName(const char *name, char *out, size_t maxChars)
{
    if (!out)
        return;
    const size_t n = name ? std::strlen(name) : 0u;
    if (n <= maxChars || maxChars < 4u)
    {
        const size_t m = n < maxChars ? n : maxChars;
        if (m)
            std::memcpy(out, name, m);
        out[m] = 0;
        return;
    }
    std::memcpy(out, name, maxChars - 3u);
    std::memcpy(out + maxChars - 3u, "...", 4u);
}
} // namespace overrides_format
} // namespace mp
} // namespace iw5
