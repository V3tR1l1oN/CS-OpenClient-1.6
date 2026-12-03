#include "CFileHandle.h"
#include <cstring>

CFileHandle::CFileHandle(CFileSystem& fileSystem, const char* pszFileName, const char* pszMode, bool bIsPackFile)
{
    (void)fileSystem; // kept for interface parity with the original
    m_pFile = fopen(pszFileName, pszMode);
    if (m_pFile)
    {
        m_szFileName = pszFileName;
        if (bIsPackFile)
            SetFlags(FileHandleFlag::IS_PACK_FILE);
    }
}

CFileHandle::CFileHandle(CFileSystem& fileSystem, const char* pszFileName, FILE* pFile,
                         uint64_t uiStartOffset, uint64_t uiLength)
    : m_pFile(pFile)
    , m_szFileName(pszFileName)
    , m_uiStartOffset(uiStartOffset)
    , m_uiLength(uiLength)
{
    (void)fileSystem; // kept for interface parity with the original
    if (m_pFile)
        SetFlags(FileHandleFlag::IS_PACK_ENTRY);
}

CFileHandle::CFileHandle(CFileHandle&& other) noexcept
{
    swap(other);
}

CFileHandle& CFileHandle::operator=(CFileHandle&& other) noexcept
{
    if (this != &other)
    {
        Close();
        swap(other);
    }
    return *this;
}

void CFileHandle::Close()
{
    if (m_pFile)
    {
        fclose(m_pFile);
        m_pFile = nullptr;
    }
}

void CFileHandle::swap(CFileHandle& other) noexcept
{
    std::swap(m_pFile, other.m_pFile);
    std::swap(m_szFileName, other.m_szFileName);
    std::swap(m_uiStartOffset, other.m_uiStartOffset);
    std::swap(m_uiLength, other.m_uiLength);
    std::swap(m_Flags, other.m_Flags);
}
