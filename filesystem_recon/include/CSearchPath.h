#ifndef CSEARCHPATH_H
#define CSEARCHPATH_H

#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <cstdint>

enum SearchPathFlag : uint32_t
{
    NONE = 0,
    READ_ONLY = 1 << 0,
    IS_PACK_FILE = 1 << 1,
};

class CSearchPath
{
public:
    using Entries_t = std::map<std::string, std::unique_ptr<class CPackFileEntry>>;

    std::string szPath;
    char szPathID[64]{};
    uint32_t flags = NONE;
    Entries_t packEntries;
    std::shared_ptr<FILE> pPackFile;
    HANDLE hPackFile = INVALID_HANDLE_VALUE;
    uint64_t uiPackDataOffset = 0;

    bool HasPathID() const { return szPathID[0] != '\0'; }
    bool IsPackFile() const { return (flags & IS_PACK_FILE) != 0; }
    const char* GetPathID() const { return szPathID; }
};

#endif // CSEARCHPATH_H
