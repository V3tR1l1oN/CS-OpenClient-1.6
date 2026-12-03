#ifndef PACKFILE_H
#define PACKFILE_H

#include <cstdint>
#include <cstdio>
#include <string>
#include <memory>
#include "CSearchPath.h"

// PAK file header
#pragma pack(push, 1)
struct Pack32Header_t
{
    char id[4];          // "PACK"
    int32_t dirofs;      // Directory offset
    int32_t dirlen;      // Directory length
};

struct Pack32Entry_t
{
    char szFileName[56];  // File name
    int32_t filepos;      // File position
    int32_t filelen;      // File length
};

// Append pack header
struct PackAppend_t
{
    int32_t packheaderpos;  // Position of pack header
};

#pragma pack(pop)

// GoldSrc aligns the PK64 header to four bytes, unlike the PACK header.
#pragma pack(push, 4)
struct Pack64Header_t
{
    char id[4];           // "PK64"
    int64_t dirofs;       // Directory offset
    int64_t dirlen;       // Directory length
};
#pragma pack(pop)

struct Pack64Entry_t
{
    char szFileName[112];
    int64_t filepos;
    int64_t filelen;
};

class CPackFileEntry
{
public:
    CPackFileEntry() = default;
    
    CPackFileEntry(std::string&& szFileName, int64_t uiStartOffset, int64_t uiLength)
        : m_szFileName(std::move(szFileName))
        , m_uiStartOffset(uiStartOffset)
        , m_uiLength(uiLength)
    {
    }

    const std::string& GetFileName() const { return m_szFileName; }
    int64_t GetStartOffset() const { return m_uiStartOffset; }
    int64_t GetLength() const { return m_uiLength; }

private:
    std::string m_szFileName;
    int64_t m_uiStartOffset = 0;
    int64_t m_uiLength = 0;
};

namespace pack
{
enum class PackType
{
    NOT_A_PACK,
    PACK_32BIT,
    PACK_64BIT
};

using Header32_t = Pack32Header_t;
using Entry32_t = Pack32Entry_t;
using Header64_t = Pack64Header_t;
using Entry64_t = Pack64Entry_t;

inline bool IsAppendPack(const PackAppend_t& header)
{
    return header.packheaderpos > 0;
}

bool LoadPackFile(const char* fullpath, CSearchPath::Entries_t& entries,
                  std::shared_ptr<FILE>& pPackFile, uint64_t& uiDataOffset);
bool IsPackFile(const char* fullpath);
}

#endif // PACKFILE_H
