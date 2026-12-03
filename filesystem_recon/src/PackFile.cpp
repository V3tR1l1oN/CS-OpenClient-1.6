#include "PackFile.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <io.h>
#include <limits>

namespace pack
{
namespace
{
constexpr uint64_t MAX_PACK_ENTRIES = 32768;
static_assert(sizeof(Pack32Header_t) == 12 && sizeof(Pack32Entry_t) == 64, "invalid PACK layout");
static_assert(sizeof(Pack64Header_t) == 20 && sizeof(Pack64Entry_t) == 128, "invalid PK64 layout");
static_assert(sizeof(Pack64Entry_t) == 128, "invalid PK64 entry layout");

bool ReadAt(FILE* file, uint64_t offset, void* data, size_t size)
{
    if (!file || offset > static_cast<uint64_t>( ( std::numeric_limits<__int64>::max )() )
        || _fseeki64(file, static_cast<__int64>(offset), SEEK_SET) != 0)
        return false;
    return _read(_fileno(file), data, static_cast<unsigned int>(size)) == static_cast<int>(size);
}

bool ValidateDirectory(FILE* file, uint64_t directoryOffset, uint64_t directoryLength, uint64_t entrySize)
{
    if (!file || directoryOffset < 12 || directoryLength == 0 || entrySize == 0
        || directoryLength % entrySize != 0 || directoryLength / entrySize > MAX_PACK_ENTRIES)
        return false;
    if (_fseeki64(file, 0, SEEK_END) != 0)
        return false;
    __int64 fileSize = _ftelli64(file);
    if (fileSize < 0 || directoryOffset > static_cast<uint64_t>(fileSize)
        || directoryLength > static_cast<uint64_t>(fileSize) - directoryOffset)
        return false;
    return true;
}

template<size_t NameSize>
bool AddEntry(CSearchPath::Entries_t& entries, const char (&name)[NameSize], int64_t position, int64_t length,
              uint64_t fileSize)
{
    if (position < 0 || length < 0 || static_cast<uint64_t>(position) > fileSize
        || static_cast<uint64_t>(length) > fileSize - static_cast<uint64_t>(position))
        return false;
    const char* end = static_cast<const char*>(std::memchr(name, 0, NameSize));
    if (!end || end == name)
        return false;
    std::string normalized(name, static_cast<size_t>(end - name));
    for (char& c : normalized)
    {
        if (c == '/')
            c = '\\';
        else
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::string key = normalized;
    auto entry = std::make_unique<CPackFileEntry>(std::move(normalized), position, length);
    entries.insert(std::make_pair(std::move(key), std::move(entry)));
    return true;
}
}

bool LoadPackFile(const char* fullpath, CSearchPath::Entries_t& entries,
                  std::shared_ptr<FILE>& pPackFile, uint64_t& uiDataOffset)
{
    pPackFile.reset();
    uiDataOffset = 0;
    if (!fullpath)
        return false;

    FILE* raw = fopen(fullpath, "rb");
    if (!raw)
        return false;
    pPackFile.reset(raw, fclose);

    char magic[4] = {};
    if (!ReadAt(raw, 0, magic, sizeof(magic)))
        return false;

    uint64_t directoryOffset = 0;
    uint64_t directoryLength = 0;
    if (std::memcmp(magic, "PACK", 4) == 0)
    {
        Pack32Header_t header = {};
        if (!ReadAt(raw, 0, &header, sizeof(header)) || header.dirofs < static_cast<int32_t>(sizeof(header))
            || header.dirlen <= 0
            || !ValidateDirectory(raw, static_cast<uint64_t>(header.dirofs), static_cast<uint64_t>(header.dirlen),
                                  sizeof(Pack32Entry_t)))
            return false;
        directoryOffset = static_cast<uint64_t>(header.dirofs);
        directoryLength = static_cast<uint64_t>(header.dirlen);
        if (_fseeki64(raw, 0, SEEK_END) != 0)
            return false;
        __int64 fileSize = _ftelli64(raw);
        if (_fseeki64(raw, static_cast<__int64>(directoryOffset), SEEK_SET) != 0)
            return false;
        const uint64_t count = directoryLength / sizeof(Pack32Entry_t);
        for (uint64_t i = 0; i < count; ++i)
        {
            Pack32Entry_t entry = {};
            if (_read(_fileno(raw), &entry, sizeof(entry)) != sizeof(entry)
                || !AddEntry(entries, entry.szFileName, entry.filepos, entry.filelen, static_cast<uint64_t>(fileSize)))
                return false;
        }
    }
    else if (std::memcmp(magic, "PK64", 4) == 0)
    {
        Pack64Header_t header = {};
        if (!ReadAt(raw, 0, &header, sizeof(header)) || header.dirofs < static_cast<int64_t>(sizeof(header))
            || header.dirlen <= 0
            || !ValidateDirectory(raw, static_cast<uint64_t>(header.dirofs), static_cast<uint64_t>(header.dirlen),
                                  sizeof(Pack64Entry_t)))
            return false;
        directoryOffset = static_cast<uint64_t>(header.dirofs);
        directoryLength = static_cast<uint64_t>(header.dirlen);
        if (_fseeki64(raw, 0, SEEK_END) != 0)
            return false;
        __int64 fileSize = _ftelli64(raw);
        if (_fseeki64(raw, static_cast<__int64>(directoryOffset), SEEK_SET) != 0)
            return false;
        const uint64_t count = directoryLength / sizeof(Pack64Entry_t);
        for (uint64_t i = 0; i < count; ++i)
        {
            Pack64Entry_t entry = {};
            if (_read(_fileno(raw), &entry, sizeof(entry)) != sizeof(entry)
                || !AddEntry(entries, entry.szFileName, entry.filepos, entry.filelen, static_cast<uint64_t>(fileSize)))
                return false;
        }
    }
    else
    {
        return false;
    }
    return true;
}

bool IsPackFile(const char* fullpath)
{
    if (!fullpath)
        return false;
    FILE* file = fopen(fullpath, "rb");
    if (!file)
        return false;
    char magic[4] = {};
    bool result = ReadAt(file, 0, magic, sizeof(magic))
        && (std::memcmp(magic, "PACK", 4) == 0 || std::memcmp(magic, "PK64", 4) == 0);
    fclose(file);
    return result;
}
}
