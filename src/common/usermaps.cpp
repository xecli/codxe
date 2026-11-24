#include "pch.h"
#include "usermaps.h"
#include "arena.h"

namespace usermaps
{
namespace
{
std::string ReadSmallFile(const std::string &path)
{
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return std::string();

    DWORD high = 0;
    const DWORD size = GetFileSize(file, &high);
    std::string text;
    if (!high && size > 0 && size <= 65536)
    {
        text.resize(size);
        DWORD read = 0;
        if (!ReadFile(file, &text[0], size, &read, nullptr) || read != size)
            text.clear();
    }
    CloseHandle(file);
    return text;
}

bool EndsWith(const std::string &text, const char *suffix)
{
    const size_t length = std::strlen(suffix);
    return text.size() >= length && _stricmp(text.c_str() + text.size() - length, suffix) == 0;
}
} // namespace

const char *GetDirectory()
{
    return "codxe:\\usermaps";
}

bool IsSafeName(const char *name)
{
    if (!name || !*name || std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0)
        return false;
    for (const char *c = name; *c; ++c)
    {
        const bool letter = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z');
        if (!letter && !(*c >= '0' && *c <= '9') && *c != '_' && *c != '-' && *c != '.')
            return false;
    }
    return std::strlen(name) < 64;
}

bool IsMultiplayerName(const char *name)
{
    return IsSafeName(name) && _strnicmp(name, "mp_", 3) == 0 && name[3] != '\0';
}

std::string FastfilePath(const char *zoneName)
{
    if (!zoneName || std::strlen(zoneName) >= 80)
        return std::string();
    std::string filename = zoneName;
    if (EndsWith(filename, ".ff"))
        filename.erase(filename.size() - 3);
    std::string folder = filename;
    if (EndsWith(folder, "_load"))
        folder.erase(folder.size() - 5);
    else if (EndsWith(folder, "_patch"))
        folder.erase(folder.size() - 6);
    else if (EndsWith(folder, "_preview"))
        folder.erase(folder.size() - 8);
    if (!IsMultiplayerName(folder.c_str()))
        return std::string();
    const std::string directory = filesystem::JoinPath(GetDirectory(), folder.c_str());
    return filesystem::JoinPath(directory.c_str(), (filename + ".ff").c_str());
}

std::string ZoneNameFromFastfilePath(const char *path)
{
    if (!path || !*path)
        return std::string();

    const char *basename = path;
    for (const char *cursor = path; *cursor; ++cursor)
    {
        if (*cursor == '\\' || *cursor == '/' || *cursor == ':')
            basename = cursor + 1;
    }

    const size_t length = std::strlen(basename);
    if (length <= 3 || _stricmp(basename + length - 3, ".ff") != 0)
        return std::string();
    return std::string(basename, length - 3);
}

bool ReadMetadata(const std::string &directory, const std::string &map, std::string &name, std::string &description)
{
    const char *filenames[] = {"map.arena", nullptr};
    const std::string named = map + ".arena";
    filenames[1] = named.c_str();
    for (size_t i = 0; i < ARRAYSIZE(filenames); ++i)
    {
        const std::string text = ReadSmallFile(filesystem::JoinPath(directory.c_str(), filenames[i]));
        if (arena::Parse(text, map, name, description))
            return true;
    }
    return false;
}

// map.arena, else <map>.arena, in the map's folder: the first file with a block for this map.
bool ReadArenaEntry(const std::string &directory, const std::string &map, arena::Entry &entry)
{
    const char *filenames[] = {"map.arena", nullptr};
    const std::string named = map + ".arena";
    filenames[1] = named.c_str();
    for (size_t i = 0; i < ARRAYSIZE(filenames); ++i)
    {
        const std::string text = ReadSmallFile(filesystem::JoinPath(directory.c_str(), filenames[i]));
        if (arena::ParseEntry(text, map, entry))
            return true;
    }
    return false;
}

std::vector<Entry> ScanMultiplayer()
{
    std::vector<Entry> result;
    WIN32_FIND_DATAA data;
    const std::string pattern = filesystem::JoinPath(GetDirectory(), "*");
    HANDLE search = FindFirstFileA(pattern.c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return result;
    do
    {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !IsMultiplayerName(data.cFileName))
            continue;
        const std::string map = data.cFileName;
        // Companion-zone folders are never standalone map entries.
        if (EndsWith(map, "_load") || EndsWith(map, "_patch") || EndsWith(map, "_preview"))
            continue;
        const std::string directory = filesystem::JoinPath(GetDirectory(), map.c_str());
        const std::string main = filesystem::JoinPath(directory.c_str(), (map + ".ff").c_str());
        if (!filesystem::FileExists(main.c_str()))
            continue;
        Entry entry;
        entry.name = map;
        ReadMetadata(directory, map, entry.displayName, entry.description);
        if (entry.displayName.empty())
            entry.displayName = map;
        const std::string preview = filesystem::JoinPath(directory.c_str(), "preview.dds");
        if (filesystem::FileExists(preview.c_str()))
            entry.previewPath = preview;
        result.push_back(entry);
    } while (FindNextFileA(search, &data));
    FindClose(search);
    std::sort(result.begin(), result.end(), [](const Entry &a, const Entry &b)
              { return _stricmp(a.displayName.c_str(), b.displayName.c_str()) < 0; });
    return result;
}
} // namespace usermaps
