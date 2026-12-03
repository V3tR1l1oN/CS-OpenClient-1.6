#ifndef CFILEHANDLE_H
#define CFILEHANDLE_H

#include <cstdint>
#include <cstdio>
#include <string>

class CFileSystem;

typedef uint32_t FileHandleFlags_t;

namespace FileHandleFlag
{
enum : FileHandleFlags_t
{
    NONE = 0,
    IS_PACK_FILE = 1 << 0,
    IS_PACK_ENTRY = 1 << 1,
};
}

class CFileHandle
{
public:
    CFileHandle() = default;
    
    CFileHandle(CFileSystem& fileSystem, const char* pszFileName, const char* pszMode, bool bIsPackFile = false);
    
    CFileHandle(CFileSystem& fileSystem, const char* pszFileName, FILE* pFile,
                uint64_t uiStartOffset, uint64_t uiLength);
    
    CFileHandle(CFileHandle&& other) noexcept;
    CFileHandle& operator=(CFileHandle&& other) noexcept;
    
    ~CFileHandle()
    {
        Close();
    }

    FILE* GetFile() const { return m_pFile; }
    const std::string& GetFileName() const { return m_szFileName; }
    uint64_t GetStartOffset() const { return m_uiStartOffset; }
    uint64_t GetLength() const { return m_uiLength; }
    FileHandleFlags_t GetFlags() const { return m_Flags; }
    
    void SetFlags(FileHandleFlags_t flags) { m_Flags |= flags; }
    void ClearFlags(FileHandleFlags_t flags) { m_Flags &= ~flags; }
    
    bool IsPackFile() const { return (m_Flags & FileHandleFlag::IS_PACK_FILE) != 0; }
    bool IsPackEntry() const { return (m_Flags & FileHandleFlag::IS_PACK_ENTRY) != 0; }
    bool IsOpen() const { return m_pFile != nullptr; }
    
    void Close();
    bool operator==(const CFileHandle& other) const { return m_pFile == other.m_pFile; }
    bool operator!=(const CFileHandle& other) const { return !(*this == other); }
    void swap(CFileHandle& other) noexcept;

private:
    FILE* m_pFile = nullptr;
    std::string m_szFileName;
    uint64_t m_uiStartOffset = 0;
    uint64_t m_uiLength = 0;
    FileHandleFlags_t m_Flags = FileHandleFlag::NONE;

    CFileHandle(const CFileHandle&) = delete;
    CFileHandle& operator=(const CFileHandle&) = delete;
};

#endif // CFILEHANDLE_H
