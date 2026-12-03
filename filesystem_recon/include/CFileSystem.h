#ifndef CFILESYSTEM_H
#define CFILESYSTEM_H

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>

#include <windows.h>
#include "FileSystem.h"
#include "CSearchPath.h"
#include "PackFile.h"

class CFileSystem;

struct CFileHandleInternal
{
    FILE* pFile = nullptr; // CRT FILE* to match original (fopen)
    void *pReadBuffer = nullptr;
    std::shared_ptr<void> readBuffer; // owns pReadBuffer; also referenced by the cache
    int nBufferSize = 0;
    bool bIsWrite = false;
    bool bIsMapped = false;
    HANDLE hMapping = NULL;
    char fileName[MAX_PATH]{};
    bool bIsPackEntry = false;
    std::shared_ptr<FILE> pPackFile;
    HANDLE hPackFile = INVALID_HANDLE_VALUE; // legacy HANDLE kept for compat
    uint64_t uiPackOffset = 0;
    uint64_t uiPackLength = 0;
    uint64_t uiPackPos = 0;
    char szPackPath[MAX_PATH]{};
};

struct CFindHandleInternal
{
    std::vector<std::string> results;
    std::vector<bool> isDirectoryFlags;
    size_t current = 0;
    bool valid = false;
    std::string wildcard;
    std::string baseDir;
    // Keep for compat: original used HANDLE + findData for filesystem, we now store results
    HANDLE hFind = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAA findData{};
};

struct FindFileData
{
    bool EndOfPath() const;
    
    std::vector<std::unique_ptr<FindFileData>>::iterator currentPath;
    std::string szFileName;
    std::string szFilter;
    char szPathID[MAX_PATH]{};
    uint32_t flags = 0;
    
    void* hDirectory = nullptr;
    bool bFirst = true;
    bool bIsPackFile = false;
    CSearchPath::Entries_t::const_iterator packIterator;
    std::string packCurrentFile;
};

class CBaseFileSystem : public IFileSystem
{
public:
    CBaseFileSystem() = default;
    ~CBaseFileSystem() override = default;

    void Mount() override {}
    void Unmount() override {}
    void RemoveAllSearchPaths() override {}
    void AddSearchPath(const char*, const char*) override {}
    bool RemoveSearchPath(const char*) override { return false; }
    void RemoveFile(const char*, const char*) override {}
    void CreateDirHierarchy(const char*, const char*) override {}
    bool FileExists(const char*) override { return false; }
    bool IsDirectory(const char*) override { return false; }
    FileHandle_t Open(const char*, const char*, const char* = nullptr) override { return FILESYSTEM_INVALID_HANDLE; }
    void Close(FileHandle_t) override {}
    void Seek(FileHandle_t, int, FileSystemSeek_t) override {}
    unsigned int Tell(FileHandle_t) override { return 0; }
    unsigned int Size(FileHandle_t) override { return 0; }
    unsigned int Size(const char*) override { return 0; }
    long int GetFileTime(const char*) override { return 0; }
    void FileTimeToString(char*, int, long) override {}
    bool IsOk(FileHandle_t) override { return false; }
    void Flush(FileHandle_t) override {}
    bool EndOfFile(FileHandle_t) override { return false; }
    int Read(void*, int, FileHandle_t) override { return 0; }
    int Write(const void*, int, FileHandle_t) override { return 0; }
    char* ReadLine(char*, int, FileHandle_t) override { return nullptr; }
    int FPrintf(FileHandle_t, char*, ...) override { return 0; }
    
    void* GetReadBuffer(FileHandle_t, int*, bool) override { return nullptr; }
    void ReleaseReadBuffer(FileHandle_t, void*) override {}
    
    const char* FindFirst(const char*, FileFindHandle_t*, const char* = nullptr) override { return nullptr; }
    const char* FindNext(FileFindHandle_t) override { return nullptr; }
    bool FindIsDirectory(FileFindHandle_t) override { return false; }
    void FindClose(FileFindHandle_t) override {}
    
    void GetLocalCopy(const char*) override {}
    const char* GetLocalPath(const char*, char*, int) override { return nullptr; }
    char* ParseFile(char*, char*, bool*) override { return nullptr; }
    bool FullPathToRelativePath(const char*, char*) override { return false; }
    bool GetCurrentDirectory(char*, int) override { return false; }
    void PrintOpenedFiles() override {}
    void SetWarningFunc(FileSystemWarningFunc) override {}
    void SetWarningLevel(FileWarningLevel_t) override {}
    void LogLevelLoadStarted(const char*) override {}
    void LogLevelLoadFinished(const char*) override {}
    int HintResourceNeed(const char*, int) override { return 0; }
    int PauseResourcePreloading() override { return 0; }
    int ResumeResourcePreloading() override { return 0; }
    int SetVBuf(FileHandle_t, char*, int, long) override { return 0; }
    void GetInterfaceVersion(char*, int) override {}
    bool IsFileImmediatelyAvailable(const char*) override { return true; }
    WaitForResourcesHandle_t WaitForResources(const char*) override { return nullptr; }
    bool GetWaitForResourcesProgress(WaitForResourcesHandle_t, float*, bool*) override { return false; }
    void CancelWaitForResources(WaitForResourcesHandle_t) override {}
    bool IsAppReadyForOfflinePlay(int) override { return true; }
    bool AddPackFile(const char*, const char*) override { return false; }
    FileHandle_t OpenFromCacheForRead(const char*, const char*, const char* = nullptr) override { return FILESYSTEM_INVALID_HANDLE; }
    void AddSearchPathNoWrite(const char*, const char*) override {}
    long int GetFileModificationTime(const char*) override { return 0; }
};

class CFileSystem : public CBaseFileSystem
{
public:
    CFileSystem();
    ~CFileSystem() override;

    void RemoveAllSearchPaths() override;
    void AddSearchPath(const char*, const char*) override;
    bool RemoveSearchPath(const char*) override;
    void RemoveFile(const char*, const char*) override;
    void CreateDirHierarchy(const char*, const char*) override;
    
    bool FileExists(const char*) override;
    bool IsDirectory(const char*) override;
    FileHandle_t Open(const char*, const char*, const char* = nullptr) override;
    void Close(FileHandle_t) override;
    void Seek(FileHandle_t, int, FileSystemSeek_t) override;
    unsigned int Tell(FileHandle_t) override;
    unsigned int Size(FileHandle_t) override;
    unsigned int Size(const char*) override;
    long int GetFileTime(const char*) override;
    void FileTimeToString(char*, int, long) override;
    bool IsOk(FileHandle_t) override;
    void Flush(FileHandle_t) override;
    bool EndOfFile(FileHandle_t) override;
    int Read(void*, int, FileHandle_t) override;
    int Write(const void*, int, FileHandle_t) override;
    char* ReadLine(char*, int, FileHandle_t) override;
    int FPrintf(FileHandle_t, char*, ...) override;
    
    void* GetReadBuffer(FileHandle_t, int*, bool) override;
    void ReleaseReadBuffer(FileHandle_t, void*) override;
    
    const char* FindFirst(const char*, FileFindHandle_t*, const char* = nullptr) override;
    const char* FindNext(FileFindHandle_t) override;
    bool FindIsDirectory(FileFindHandle_t) override;
    void FindClose(FileFindHandle_t) override;
    
    void GetLocalCopy(const char*) override;
    const char* GetLocalPath(const char*, char*, int) override;
    char* ParseFile(char*, char*, bool*) override;
    bool FullPathToRelativePath(const char*, char*) override;
    bool GetCurrentDirectory(char*, int) override;
    void PrintOpenedFiles() override;
    void SetWarningFunc(void (*pfnWarning)(const char *fmt, ...)) override;
    void SetWarningLevel(FileWarningLevel_t) override;
    void LogLevelLoadStarted(const char*) override;
    void LogLevelLoadFinished(const char*) override;
    int HintResourceNeed(const char*, int) override;
    int PauseResourcePreloading() override;
    int ResumeResourcePreloading() override;
    int SetVBuf(FileHandle_t, char*, int, long) override;
    void GetInterfaceVersion(char*, int) override;
    bool IsFileImmediatelyAvailable(const char*) override;
    WaitForResourcesHandle_t WaitForResources(const char*) override;
    bool GetWaitForResourcesProgress(WaitForResourcesHandle_t, float*, bool*) override;
    void CancelWaitForResources(WaitForResourcesHandle_t) override;
    bool IsAppReadyForOfflinePlay(int) override;
    bool AddPackFile(const char*, const char*) override;
    FileHandle_t OpenFromCacheForRead(const char*, const char*, const char* = nullptr) override;
    void AddSearchPathNoWrite(const char*, const char*) override;
    long int GetFileModificationTime(const char*) override;

private:
    using SearchPaths_t = std::vector<std::unique_ptr<CSearchPath>>;
    using OpenedFiles_t = std::vector<CFileHandleInternal*>;
    using FindHandles_t = std::vector<CFindHandleInternal*>;

    SearchPaths_t m_SearchPaths;
    OpenedFiles_t m_OpenFiles;
    FindHandles_t m_FindHandles;
    FileSystemWarningFunc m_pfnWarning = nullptr;
    FileWarningLevel_t m_WarningLevel = FILESYSTEM_WARNING_QUIET;
    // Original uses CRITICAL_SECTION, not std::mutex (hence KERNEL32 imports, no MSVCP140)
    mutable CRITICAL_SECTION m_CriticalSection;
    mutable bool m_bCriticalSectionInitialized = false;
    bool m_bResourcesReady = true;

    struct FileCacheEntry
    {
        std::string path;
        std::shared_ptr<void> pData;
        uint32_t size = 0;
        uint64_t timestamp = 0;
    };
    std::vector<FileCacheEntry> m_Cache;
    static constexpr size_t MAX_CACHE_ENTRIES = 32;
    static constexpr size_t MAX_CACHE_SIZE = 4 * 1024 * 1024;

    bool AddSearchPath(const char* pPath, const char* pathID, bool bReadOnly);
    bool FullPathToRelativePathEx(const char* pFullpath, char* pRelative, size_t uiSizeInChars);
    int VFPrintf(FileHandle_t file, const char* pFormat, va_list list);
    void Warning(FileWarningLevel_t level, const char* pszFormat, ...);
    bool LoadPackFile(CSearchPath& searchPath, const char* fullpath);
    CFileHandleInternal* OpenFromPack(const CSearchPath& sp, const char* pFileName);
    CFileHandleInternal* OpenRegularFile(const char* resolved, const char* pOptions);
    std::shared_ptr<void> CacheLookup(const char* pFileName, uint32_t* outSize);
    void CacheAdd(const char* pFileName, const std::shared_ptr<void>& pData, uint32_t size);
    bool IsWritePathAllowed(const std::string& path) const;
    void CacheRemove(const char* pFileName);

    CFileSystem(const CFileSystem&) = delete;
    CFileSystem& operator=(const CFileSystem&) = delete;
};

// Original GoldSrc class name is CFileSystem_Stdio (see RTTI .?AVCFileSystem_Stdio@@)
// Keep CFileSystem as base to preserve existing code, but expose Stdio variant for binary parity
class CFileSystem_Stdio : public CFileSystem
{
public:
    CFileSystem_Stdio() = default;
    ~CFileSystem_Stdio() override = default;
};

#endif // CFILESYSTEM_H
