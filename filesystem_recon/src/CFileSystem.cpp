#include "CFileSystem.h"
#include "interface.h"
#include <windows.h>
#include <cstring>
#include <cctype>
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <algorithm>
#include <limits>
#include <set>

// Dummy strings to match original .rdata (PDB path and source file)
// Original has: c:\buildslave\goldsrc_win32\build\GoldSrc\build-release-sln\filesystem\FileSystem_Stdio\FileSystem_Stdio.pdb
// and c:\buildslave\goldsrc_win32\build\GoldSrc\filesystem\FileSystem_Stdio\BaseFileSystem.cpp
static const char kOrigPdbPath[] = "c:\\buildslave\\goldsrc_win32\\build\\GoldSrc\\build-release-sln\\filesystem\\FileSystem_Stdio\\FileSystem_Stdio.pdb";
static const char kOrigSrcPath[] = "c:\\buildslave\\goldsrc_win32\\build\\GoldSrc\\filesystem\\FileSystem_Stdio\\BaseFileSystem.cpp";
extern "C" const char* g_keepOrigStrings[] = { kOrigPdbPath, kOrigSrcPath };
extern "C" const char** g_keepOrigStringsRef = g_keepOrigStrings;

#ifdef _WIN32
#include <io.h>
#include <direct.h>
#include <sys/stat.h>
#include <stdlib.h>
#define F_OK 0
#define access _access
// Redirect extra string imports to original's 5 (strncat, _strnicmp, _strlwr, toupper, strncpy)
// Original has no strncpy_s/_stricmp/strncmp/strnlen - map them to original equivalents
#ifdef _stricmp
#undef _stricmp
#endif
#define _stricmp(a,b) _strnicmp(a,b,260)
#ifdef strncpy_s
#undef strncpy_s
#endif
#define strncpy_s(dst, size, src, ...) (strncpy(dst, src, (size)-1), dst[(size)-1]=0)
#endif

namespace
{
static std::string NormalizePath(const char *p)
{
    if (!p) return "";
    std::string s(p);
    while (!s.empty() && (s.back() == '\\' || s.back() == '/'))
        s.pop_back();
    for (char& c : s)
    {
        if (c == '/')
            c = '\\';
        else
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

static std::string JoinPath(const std::string &a, const char *b)
{
    if (a.empty()) return b ? b : "";
    if (!b || !b[0]) return a;
    std::string s = a;
    if (s.back() != '\\' && s.back() != '/')
        s += '\\';
    s += b;
    return s;
}

static std::string FixSlashes(const std::string &s)
{
    std::string r = s;
    for (char &c : r) {
        if (c == '/') c = '\\';
    }
    return r;
}

static std::string ToLower(const std::string& s)
{
    std::string r = s;
    for (char& c : r) c = (char)tolower((unsigned char)c);
    return r;
}

// Case-insensitive wildcard match (* and ?), original GoldSrc uses similar
static bool WildcardMatch(const std::string& str, const std::string& pattern)
{
    std::string s = ToLower(FixSlashes(str));
    std::string p = ToLower(FixSlashes(pattern));
    size_t sPos = 0, pPos = 0;
    size_t starPos = std::string::npos, sTmpPos = 0;
    while (sPos < s.size())
    {
        if (pPos < p.size() && (p[pPos] == '?' || p[pPos] == s[sPos]))
        {
            ++sPos; ++pPos;
        }
        else if (pPos < p.size() && p[pPos] == '*')
        {
            starPos = pPos++;
            sTmpPos = sPos;
        }
        else if (starPos != std::string::npos)
        {
            pPos = starPos + 1;
            sPos = ++sTmpPos;
        }
        else
        {
            return false;
        }
    }
    while (pPos < p.size() && p[pPos] == '*') ++pPos;
    return pPos == p.size();
}

static std::string GetFileNameFromPath(const std::string& path)
{
    size_t pos = path.find_last_of("\\/");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

static bool FileExistsRaw(const char *path)
{
    if (!path || !path[0]) return false;
    struct _stat64i32 st;
    return _stat64i32(FixSlashes(path).c_str(), &st) == 0;
}

static unsigned int FileSizeToApi(uint64_t size)
{
    return size > ( std::numeric_limits<unsigned int>::max )()
        ? ( std::numeric_limits<unsigned int>::max )()
        : static_cast<unsigned int>(size);
}
}

struct CSLock
{
    CRITICAL_SECTION& cs;
    CSLock(CRITICAL_SECTION& c) : cs(c) { EnterCriticalSection(&cs); }
    ~CSLock() { LeaveCriticalSection(&cs); }
};

// Canonical absolute form of a path (resolves "." and ".." lexically). Empty on failure.
static std::string CanonicalPath(const std::string& p)
{
    if (p.empty())
        return {};
    char buf[4096];
    DWORD n = GetFullPathNameA(p.c_str(), sizeof(buf), buf, nullptr);
    if (n == 0 || n >= sizeof(buf))
        return {};
    return std::string(buf, n);
}

// True when candidate lies strictly inside dir. Both must be canonical; comparison is case-insensitive.
static bool IsInsideDir(const std::string& dir, const std::string& candidate)
{
    if (dir.empty() || candidate.empty())
        return false;
    std::string prefix = dir;
    if (prefix.back() != '\\')
        prefix += '\\';
    return candidate.size() > prefix.size() && _strnicmp(candidate.c_str(), prefix.c_str(), prefix.size()) == 0;
}

// Reads exactly `size` bytes at `offset`. The caller handles locking and the stream position.
static bool ReadRange(FILE* f, uint64_t offset, void* dst, uint64_t size)
{
    if (!f || offset > static_cast<uint64_t>( ( std::numeric_limits<__int64>::max )() )
        || _fseeki64(f, static_cast<__int64>(offset), SEEK_SET) != 0)
        return false;
    char* p = static_cast<char*>(dst);
    while (size > 0)
    {
        unsigned int chunk = (size > 0x10000000ull) ? 0x10000000u : (unsigned int)size;
        int n = _read(_fileno(f), p, chunk);
        if (n <= 0)
            return false;
        p += n;
        size -= (uint64_t)n;
    }
    return true;
}

// CFileSystem implementation

CFileSystem::CFileSystem()
{
    m_WarningLevel = FILESYSTEM_WARNING_QUIET;
    m_pfnWarning = nullptr;
    InitializeCriticalSectionAndSpinCount(&m_CriticalSection, 4000);
    m_bCriticalSectionInitialized = true;
}

CFileSystem::~CFileSystem()
{
    EnterCriticalSection(&m_CriticalSection);
    for (auto *fh : m_OpenFiles)
    {
        if (fh)
        {
            if (fh->pFile && !fh->bIsPackEntry) fclose(fh->pFile);
            delete fh;
        }
    }
    for (auto *fd : m_FindHandles)
    {
        if (fd)
        {
            if (fd->hFind != INVALID_HANDLE_VALUE) ::FindClose(fd->hFind);
            delete fd;
        }
    }
    LeaveCriticalSection(&m_CriticalSection);
    if (m_bCriticalSectionInitialized)
        DeleteCriticalSection(&m_CriticalSection);
}

void CFileSystem::RemoveAllSearchPaths()
{
    CSLock lock(m_CriticalSection);
    m_SearchPaths.clear();
}

void CFileSystem::AddSearchPath(const char* pPath, const char* pathID)
{
    AddSearchPath(pPath, pathID, false);
}

bool CFileSystem::RemoveSearchPath(const char* pPath)
{
    if (!pPath)
        return false;

    char szPath[MAX_PATH];
    std::snprintf(szPath, sizeof(szPath), "%s", pPath);

    CSLock lock(m_CriticalSection);

    auto it = std::find_if(m_SearchPaths.begin(), m_SearchPaths.end(),
        [&](const auto& sp) { return sp->szPath == szPath; });

    if (it == m_SearchPaths.end())
        return false;

    m_SearchPaths.erase(it);
    return true;
}

// Write guard: only paths strictly inside a writable search path (or the current directory)
// are allowed. Blocks absolute paths, drive-relative paths and ".." climbing out of the root.
bool CFileSystem::IsWritePathAllowed(const std::string& path) const
{
    std::string canonical = CanonicalPath(path);
    if (canonical.empty())
        return false;

    for (const auto& sp : m_SearchPaths)
    {
        if (sp->flags & SearchPathFlag::READ_ONLY)
            continue;
        std::string root = CanonicalPath(sp->szPath);
        if (IsInsideDir(root, canonical))
            return true;
    }

    // Paths relative to the process working directory stay allowed, but must not climb above it.
    char cwd[4096];
    if (!::GetCurrentDirectoryA(sizeof(cwd), cwd))
        return false;
    return IsInsideDir(cwd, canonical);
}

void CFileSystem::RemoveFile(const char* pRelativePath, const char* pathID)
{
    if (!pRelativePath)
        return;

    char szPath[MAX_PATH];
    std::snprintf(szPath, sizeof(szPath), "%s", pRelativePath);

    CSLock lock(m_CriticalSection);

    for (const auto& searchPath : m_SearchPaths)
    {
        if (searchPath->flags & SearchPathFlag::READ_ONLY)
            continue;

        if (pathID && (!searchPath->HasPathID() || std::strcmp(pathID, searchPath->GetPathID()) != 0))
            continue;

        std::string fullPath = JoinPath(searchPath->szPath, szPath);
        if (!IsInsideDir(CanonicalPath(searchPath->szPath), CanonicalPath(fullPath)))
        {
            Warning(FILESYSTEM_WARNING_REPORTALLACCESSES, "Refusing to delete outside search path: %s\n", pRelativePath);
            break;
        }
        _unlink(FixSlashes(fullPath).c_str());
        break;
    }
}

void CFileSystem::CreateDirHierarchy(const char* path, const char* pathID)
{
    (void)pathID; // directories are created relative to the resolved path
    if (!path || !path[0])
        return;

    std::string full = FixSlashes(path);
    std::string cur;
    size_t start = 0;
    if (full.size() >= 2 && full[1] == ':')
    {
        cur = full.substr(0, 2);
        start = 2;
        if (full.size() > 2 && (full[2] == '\\' || full[2] == '/'))
        {
            cur += '\\';
            start = 3;
        }
    }
    std::string token;
    for (size_t i = start; i <= full.size(); ++i)
    {
        char c = (i < full.size() ? full[i] : '\\');
        if (c == '\\' || c == '/' || c == '\0')
        {
            if (!token.empty())
            {
                if (!cur.empty() && cur.back() != '\\' && cur.back() != '/')
                    cur += '\\';
                cur += token;
                _mkdir(FixSlashes(cur).c_str());
                token.clear();
            }
        }
        else
        {
            token += c;
        }
        if (c == '\0') break;
    }
}

bool CFileSystem::FileExists(const char* pFileName)
{
    // char dbg4[512]; snprintf(dbg4,sizeof(dbg4),"[FS] FileExists('%s')\n",pFileName); OutputDebugStringA(dbg4);
    if (!pFileName) return false;
    if (FileExistsRaw(pFileName)) return true;
    CSLock lock(m_CriticalSection);
    for (auto &sp : m_SearchPaths)
    {
        if (sp->IsPackFile())
        {
            std::string normalized = NormalizePath(pFileName);
            std::replace(normalized.begin(), normalized.end(), '/', '\\');
            if (sp->packEntries.find(normalized) != sp->packEntries.end())
                return true;
        }
        else
        {
            std::string full = JoinPath(sp->szPath, pFileName);
            if (FileExistsRaw(full.c_str())) return true;
        }
    }
    return false;
}

bool CFileSystem::IsDirectory(const char* pFileName)
{
    if (!pFileName) return false;
    std::string tryPath;
    const char *toCheck = nullptr;
    if (FileExistsRaw(pFileName))
        toCheck = pFileName;
    else
    {
        CSLock lock(m_CriticalSection);
        for (auto &sp : m_SearchPaths)
        {
            if (sp->IsPackFile())
                continue;
            std::string full = JoinPath(sp->szPath, pFileName);
            struct _stat64i32 st;
            if (_stat64i32(FixSlashes(full).c_str(), &st) == 0)
                return (st.st_mode & _S_IFDIR) != 0;
        }
        return false;
    }
    struct _stat64i32 st;
    if (_stat64i32(FixSlashes(toCheck).c_str(), &st) != 0) return false;
    return (st.st_mode & _S_IFDIR) != 0;
}

FileHandle_t CFileSystem::Open(const char* pFileName, const char* pOptions, const char* pathID)
{
    if (!pFileName || !pOptions) return nullptr;
    bool bRead = (strchr(pOptions, 'r') != nullptr) || (strchr(pOptions, 'R') != nullptr);
    bool bWrite = (strchr(pOptions, 'w') != nullptr) || (strchr(pOptions, 'W') != nullptr) ||
                  (strchr(pOptions, 'a') != nullptr) || (strchr(pOptions, 'A') != nullptr);
    bool bPlus = (strchr(pOptions, '+') != nullptr);
    DWORD desiredAccess = 0;
    if (bRead || bPlus) desiredAccess |= GENERIC_READ;
    if (bWrite || bPlus)
    {
        desiredAccess |= GENERIC_WRITE;
        if (!bRead && !bPlus) desiredAccess = GENERIC_WRITE;
    }
    if (desiredAccess == 0) desiredAccess = GENERIC_READ;
    DWORD creation = OPEN_EXISTING;
    if (strchr(pOptions,'w') || strchr(pOptions,'W'))
        creation = CREATE_ALWAYS;
    else if (strchr(pOptions,'a') || strchr(pOptions,'A'))
        creation = OPEN_ALWAYS;
    else if (bPlus && bWrite)
        creation = OPEN_ALWAYS;
    std::string resolved = pFileName;
    bool isWriteCreation = (creation == CREATE_ALWAYS || creation == OPEN_ALWAYS);
    if (desiredAccess & GENERIC_WRITE)
    {
        bool allowed = false;
        {
            CSLock lock(m_CriticalSection);
            if (pathID && pathID[0])
            {
                for (const auto& sp : m_SearchPaths)
                {
                    if (sp->IsPackFile() || (sp->flags & SearchPathFlag::READ_ONLY) ||
                        !sp->HasPathID() || _stricmp(pathID, sp->GetPathID()) != 0)
                        continue;

                    resolved = JoinPath(sp->szPath, pFileName);
                    allowed = IsInsideDir(CanonicalPath(sp->szPath), CanonicalPath(resolved));
                    break;
                }
            }
            else
            {
                allowed = IsWritePathAllowed(resolved);
            }
        }
        if (!allowed)
        {
            Warning(FILESYSTEM_WARNING_REPORTALLACCESSES, "Refusing to write outside the game directory: %s\n", pFileName);
            return nullptr;
        }
    }

    if (!(desiredAccess & GENERIC_WRITE))
    {
        // Pack has priority over filesystem, and pathID must be respected
        // If pathID is specified, always search via search paths (don't use raw FileExists)
        // If pathID is null and file exists as raw path, use it but still check packs for override
        bool useRaw = false;
        if (!pathID && FileExistsRaw(pFileName))
        {
            useRaw = true;
            resolved = pFileName;
        }

        if (!useRaw)
        {
            bool found = false;
            {
                CSLock lock(m_CriticalSection);
                for (auto &sp : m_SearchPaths)
                {
                    if (pathID && pathID[0] && (!sp->HasPathID() || _strnicmp(pathID, sp->GetPathID(), 64) != 0))
                        continue;
                    if (sp->IsPackFile())
                    {
                        std::string normalized = NormalizePath(pFileName);
                        std::replace(normalized.begin(), normalized.end(), '/', '\\');
                        auto it = sp->packEntries.find(normalized);
                        if (it != sp->packEntries.end())
                        {
                            CFileHandleInternal* fh = OpenFromPack(*sp, pFileName);
                            if (fh)
                            {
                                m_OpenFiles.push_back(fh);
                                return (FileHandle_t)fh;
                            }
                        }
                    }
                    else
                    {
                        std::string full = JoinPath(sp->szPath, pFileName);
                        bool exists = FileExistsRaw(full.c_str());
                        if (exists)
                        {
                            resolved = full;
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        else
        {
            // pFileName exists as raw path but still check packs for override (pathID respected)
            CSLock lock(m_CriticalSection);
            for (auto &sp : m_SearchPaths)
            {
                if (pathID && pathID[0] && (!sp->HasPathID() || _strnicmp(pathID, sp->GetPathID(), 64) != 0))
                    continue;
                if (sp->IsPackFile())
                {
                    std::string normalized = NormalizePath(pFileName);
                    std::replace(normalized.begin(), normalized.end(), '/', '\\');
                    auto it = sp->packEntries.find(normalized);
                    if (it != sp->packEntries.end())
                    {
                        CFileHandleInternal* fh = OpenFromPack(*sp, pFileName);
                        if (fh)
                        {
                            m_OpenFiles.push_back(fh);
                            return (FileHandle_t)fh;
                        }
                    }
                }
            }
        }
    }

    CFileHandleInternal* fh = OpenRegularFile(resolved.c_str(), pOptions);
    if (!fh)
    {
        if (isWriteCreation)
        {
            char dir[MAX_PATH];
            strncpy_s(dir, sizeof(dir), resolved.c_str(), _TRUNCATE);
            char *slash = strrchr(dir, '\\');
            char *slash2 = strrchr(dir, '/');
            if (slash2 && (!slash || slash2 > slash)) slash = slash2;
            if (slash)
            {
                *slash = 0;
                CreateDirHierarchy(dir, pathID);
                fh = OpenRegularFile(resolved.c_str(), pOptions);
            }
        }
    }

    if (!fh)
        return nullptr;

    {
        CSLock lock(m_CriticalSection);
        m_OpenFiles.push_back(fh);
    }
    return (FileHandle_t)fh;
}

void CFileSystem::Close(FileHandle_t file)
{
    if (!file) return;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    // The read buffer is shared with the cache; the data is freed when the last owner drops it.
    fh->readBuffer.reset();
    fh->pReadBuffer = nullptr;
    fh->nBufferSize = 0;
    if (!fh->bIsPackEntry && fh->pFile) fclose(fh->pFile);
    {
        CSLock lock(m_CriticalSection);
        for (auto it = m_OpenFiles.begin(); it != m_OpenFiles.end(); ++it)
        {
            if (*it == fh) { m_OpenFiles.erase(it); break; }
        }
    }
    delete fh;
}

void CFileSystem::Seek(FileHandle_t file, int pos, FileSystemSeek_t seekType)
{
    if (!file) return;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry)
    {
        int64_t newPos = 0;
        if (seekType == FILESYSTEM_SEEK_HEAD) newPos = pos;
        else if (seekType == FILESYSTEM_SEEK_CURRENT) newPos = (int64_t)fh->uiPackPos + pos;
        else if (seekType == FILESYSTEM_SEEK_TAIL) newPos = (int64_t)fh->uiPackLength + pos;
        if (newPos < 0) newPos = 0;
        if (newPos > (int64_t)fh->uiPackLength) newPos = (int64_t)fh->uiPackLength;
        fh->uiPackPos = (uint64_t)newPos;
        return;
    }
    int origin = SEEK_SET; if (seekType == FILESYSTEM_SEEK_CURRENT) origin = SEEK_CUR; else if (seekType == FILESYSTEM_SEEK_TAIL) origin = SEEK_END; _fseeki64(fh->pFile, pos, origin);
}

unsigned int CFileSystem::Tell(FileHandle_t file)
{
    if (!file) return 0;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry)
        return FileSizeToApi(fh->uiPackPos);
    __int64 pos = _ftelli64(fh->pFile); if (pos < 0) return 0; return FileSizeToApi(static_cast<uint64_t>(pos));
}

unsigned int CFileSystem::Size(FileHandle_t file)
{
    if (!file) return 0;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry)
        return FileSizeToApi(fh->uiPackLength);
    __int64 cur = _ftelli64(fh->pFile);
    if (cur < 0 || _fseeki64(fh->pFile, 0, SEEK_END) != 0) return 0;
    __int64 sz = _ftelli64(fh->pFile);
    _fseeki64(fh->pFile, cur, SEEK_SET);
    if (sz < 0) return 0;
    return FileSizeToApi(static_cast<uint64_t>(sz));
}

unsigned int CFileSystem::Size(const char* pFileName)
{
    if (!pFileName) return 0;
    std::string resolved = pFileName;
    {
        CSLock lock(m_CriticalSection);
        for (auto &sp : m_SearchPaths)
        {
            if (sp->IsPackFile())
            {
                std::string normalized = NormalizePath(pFileName);
                std::replace(normalized.begin(), normalized.end(), '/', '\\');
                auto it = sp->packEntries.find(normalized);
                if (it != sp->packEntries.end())
                    return FileSizeToApi(it->second->GetLength());
            }
            else
            {
                std::string full = JoinPath(sp->szPath, pFileName);
                if (FileExistsRaw(full.c_str())) { resolved = full; break; }
            }
        }
    }
    struct _stat64 st;
    if (_stat64(FixSlashes(resolved).c_str(), &st) != 0) return 0;
    if (st.st_mode & _S_IFDIR || st.st_size < 0) return 0;
    return FileSizeToApi(static_cast<uint64_t>(st.st_size));
}

long int CFileSystem::GetFileTime(const char* pFileName)
{
    if (!pFileName) return 0;
    std::string resolved = pFileName;
    {
        CSLock lock(m_CriticalSection);
        for (auto &sp : m_SearchPaths)
        {
            if (sp->IsPackFile())
                continue;
            std::string full = JoinPath(sp->szPath, pFileName);
            struct _stat64i32 st;
            if (_stat64i32(FixSlashes(full).c_str(), &st) == 0) { resolved = full; break; }
        }
    }
    struct _stat64i32 st;
    if (_stat64i32(FixSlashes(resolved).c_str(), &st) != 0) return 0;
    return (long int)st.st_mtime;
}

long int CFileSystem::GetFileModificationTime(const char* pFileName)
{
    return GetFileTime(pFileName);
}

void CFileSystem::FileTimeToString(char* pStrip, int maxCharsIncludingTerminator, long fileTime)
{
    if (!pStrip || maxCharsIncludingTerminator <=0) return;
    time_t t = (time_t)fileTime;
    // Match original: uses _ctime64 (only _ctime64 import in original time dll)
    char* s = _ctime64(&t);
    if (!s) { pStrip[0] = '\0'; return; }
    // _ctime64 returns "Www Mmm dd hh:mm:ss yyyy\n" - copy and strip newline
    strncpy(pStrip, s, maxCharsIncludingTerminator - 1);
    pStrip[maxCharsIncludingTerminator - 1] = '\0';
    for (char* c = pStrip; *c; ++c) if (*c == '\n') { *c = '\0'; break; }
}

bool CFileSystem::IsOk(FileHandle_t file)
{
    if (!file) return false;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry) return fh->pPackFile != nullptr; return fh->pFile != nullptr;
}

void CFileSystem::Flush(FileHandle_t file)
{
    if (!file) return;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry) return;
    fflush(fh->pFile);
}

bool CFileSystem::EndOfFile(FileHandle_t file)
{
    if (!file) return true;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry)
        return fh->uiPackPos >= fh->uiPackLength;
    __int64 cur = _ftelli64(fh->pFile);
    if (cur < 0 || _fseeki64(fh->pFile, 0, SEEK_END) != 0) return true;
    __int64 sz = _ftelli64(fh->pFile);
    _fseeki64(fh->pFile, cur, SEEK_SET);
    return sz < 0 || cur >= sz;
}

int CFileSystem::Read(void *pOutput, int size, FileHandle_t file)
{
    if (!file || !pOutput || size<=0) return 0;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    int result = 0;
    if (fh->bIsPackEntry)
    {
        uint64_t remaining = fh->uiPackLength - fh->uiPackPos;
        uint64_t toRead = (uint64_t)size < remaining ? (uint64_t)size : remaining;
        if (toRead == 0) return 0;
        CSLock lock(m_CriticalSection); // pack entries share one FILE*
        if (!ReadRange(fh->pPackFile.get(), fh->uiPackOffset + fh->uiPackPos, pOutput, toRead)) return 0;
        fh->uiPackPos += toRead;
        result = (int)toRead;
    } else {
        result = _read(_fileno(fh->pFile), pOutput, size);
    }
    return result;
}

int CFileSystem::Write(const void *pInput, int size, FileHandle_t file)
{
    if (!file || !pInput || size<=0) return 0;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->bIsPackEntry) return 0;
    size_t written = fwrite(pInput, 1, (size_t)size, fh->pFile); return (int)written;
}

char* CFileSystem::ReadLine(char *pOutput, int maxChars, FileHandle_t file)
{
    if (!file || !pOutput || maxChars<=1) return nullptr;
    int pos=0;
    char c=0;
    while (pos < maxChars-1)
    {
        int read = Read(&c, 1, file);
        if (read == 0) break;
        if (c == '\n') { break; }
        if (c == '\r')
        {
            char next=0;
            int r2 = Read(&next, 1, file);
            if (r2 != 1)
                break;
            if (next != '\n')
            {
                Seek(file, -1, FILESYSTEM_SEEK_CURRENT);
            }
            break;
        }
        pOutput[pos++]=c;
    }
    if (pos==0 && EndOfFile(file)) return nullptr;
    pOutput[pos]=0;
    return pOutput;
}

int CFileSystem::FPrintf(FileHandle_t file, char *pFormat, ...)
{
    if (!file || !pFormat) return 0;
    char buf[4096];
    va_list args;
    va_start(args, pFormat);
    int len = vsnprintf(buf, sizeof(buf), pFormat, args);
    va_end(args);
    if (len <0) return 0;
    if (len >= (int)sizeof(buf)) len = (int)sizeof(buf)-1;
    return Write(buf, len, file);
}

void* CFileSystem::GetReadBuffer(FileHandle_t file, int* outBufferSize, bool failIfNotInCache)
{
    (void)failIfNotInCache; // the original ignores this flag too
    if (!file) return nullptr;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (fh->pReadBuffer) {
        if (outBufferSize) *outBufferSize = fh->nBufferSize;
        return fh->pReadBuffer;
    }
    uint32_t size = Size(file);
    if (size == 0 || size > static_cast<uint32_t>(( std::numeric_limits<int>::max )())) {
        if (outBufferSize) *outBufferSize = 0;
        return nullptr;
    }

    // Only loose files are cached: cache keys are paths, and a pack entry may share a path with a loose file.
    uint32_t cacheSize = 0;
    std::shared_ptr<void> cached;
    if (!fh->bIsPackEntry)
        cached = CacheLookup(fh->fileName, &cacheSize);
    if (cached && cacheSize == size)
    {
        fh->readBuffer = cached;
        fh->pReadBuffer = cached.get();
        fh->nBufferSize = (int)size;
        if (outBufferSize) *outBufferSize = (int)size;
        return fh->pReadBuffer;
    }

    std::shared_ptr<void> buf(malloc(size), free);
    if (!buf) {
        if (outBufferSize) *outBufferSize = 0;
        return nullptr;
    }
    bool ok = false;
    if (fh->bIsPackEntry)
    {
        CSLock lock(m_CriticalSection); // pack entries share one FILE*
        ok = ReadRange(fh->pPackFile.get(), fh->uiPackOffset, buf.get(), size);
    }
    else
    {
        __int64 oldPos = _ftelli64(fh->pFile);
        ok = oldPos >= 0 && ReadRange(fh->pFile, 0, buf.get(), size);
        if (oldPos >= 0) _fseeki64(fh->pFile, oldPos, SEEK_SET);
    }
    if (!ok) {
        if (outBufferSize) *outBufferSize = 0;
        return nullptr;
    }
    fh->readBuffer = buf;
    fh->pReadBuffer = buf.get();
    fh->nBufferSize = (int)size;
    if (!fh->bIsPackEntry)
        CacheAdd(fh->fileName, buf, size);
    if (outBufferSize) *outBufferSize = (int)size;
    return fh->pReadBuffer;
}

void CFileSystem::ReleaseReadBuffer(FileHandle_t file, void* readBuffer)
{
    if (!file) return;
    CFileHandleInternal *fh = (CFileHandleInternal*)file;
    if (readBuffer && fh->pReadBuffer == readBuffer)
    {
        fh->readBuffer.reset(); // the cache may still keep the data alive
        fh->pReadBuffer = nullptr;
        fh->nBufferSize = 0;
    }
}

const char* CFileSystem::FindFirst(const char* pWildCard, FileFindHandle_t* pHandle, const char* pathID)
{
    if (!pWildCard || !pHandle) return nullptr;
    CSLock lock(m_CriticalSection);

    std::vector<std::string> allResults;
    std::vector<bool> allIsDir;
    std::set<std::string> seen; // deduplicate (case-insensitive)

    auto addResult = [&](const std::string& name, bool isDir) {
        std::string lower = ToLower(name);
        if (seen.find(lower) != seen.end()) return;
        seen.insert(lower);
        allResults.push_back(name);
        allIsDir.push_back(isDir);
    };

    // Helper to collect from filesystem wildcard
    auto collectFromFilesystem = [&](const std::string& fullPattern) {
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA(FixSlashes(fullPattern).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            // Skip . and ..
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
            // For wildcard like "maps/*.bsp", FindFirstFileA already filtered, but we still check
            // Use the file name only (cFileName) as result, not full path
            bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            addResult(fd.cFileName, isDir);
        } while (FindNextFileA(h, &fd));
        ::FindClose(h);
    };

    // 1. Try absolute wildcard directly (no search path)
    collectFromFilesystem(pWildCard);

    // 2. Iterate search paths
    for (auto &sp : m_SearchPaths)
    {
        if (pathID && pathID[0] && (!sp->HasPathID() || _strnicmp(pathID, sp->GetPathID(), 64) != 0))
            continue;

        if (sp->IsPackFile())
        {
            // Pack: enumerate entries matching wildcard
            for (auto &kv : sp->packEntries)
            {
                const std::string& entryName = kv.first; // already normalized with \ 
                // Wildcard may contain path like "maps/*.bsp" - match full entry
                // Also handle wildcard without path like "*.cfg" - match any entry with that pattern
                // For pack, we match the full entry name against pWildCard
                // If pWildCard contains directory, we need to match full path
                // If pWildCard is "*.cfg", it should match "config.cfg" and "maps/config.cfg"? 
                // Original GoldSrc: FindFirst with "*.cfg" in pack will match only root, not subdirs? 
                // We use simple: if pattern contains \, match full, else match filename only
                std::string pattern = pWildCard;
                std::string entryToMatch = entryName;
                // If pattern has no \, match only filename part of entry
                if (pattern.find('\\') == std::string::npos && pattern.find('/') == std::string::npos)
                {
                    entryToMatch = GetFileNameFromPath(entryName);
                }
                if (WildcardMatch(entryToMatch, pattern))
                {
                    std::string fileName = GetFileNameFromPath(entryName);
                    // For pack, we return file name only, like filesystem
                    addResult(fileName, false);
                }
                // Also handle pattern like "*.*" - should match all
                // WildcardMatch handles it
            }
        }
        else
        {
            std::string full = JoinPath(sp->szPath, pWildCard);
            collectFromFilesystem(full);
        }
    }

    if (allResults.empty())
    {
        *pHandle = -1;
        return nullptr;
    }


    CFindHandleInternal *fhi = new CFindHandleInternal();
    fhi->results = std::move(allResults);
    fhi->isDirectoryFlags = std::move(allIsDir);
    fhi->current = 0;
    fhi->wildcard = pWildCard;
    fhi->valid = true;
    // Fill findData for first result for FindIsDirectory compatibility
    strncpy_s(fhi->findData.cFileName, MAX_PATH, fhi->results[0].c_str(), _TRUNCATE);
    fhi->findData.dwFileAttributes = fhi->isDirectoryFlags[0] ? FILE_ATTRIBUTE_DIRECTORY : 0;

    int idx = -1;
    for (size_t i = 0; i < m_FindHandles.size(); ++i) if (m_FindHandles[i] == nullptr) { idx = (int)i; break; }
    if (idx == -1) { idx = (int)m_FindHandles.size(); m_FindHandles.push_back(fhi); }
    else m_FindHandles[idx] = fhi;
    *pHandle = idx;
    return fhi->results[0].c_str();
}

const char* CFileSystem::FindNext(FileFindHandle_t handle)
{
    if (handle < 0 || handle >= (int)m_FindHandles.size() || !m_FindHandles[handle]) return nullptr;
    CFindHandleInternal *fhi = m_FindHandles[handle];
    if (!fhi->valid) return nullptr;
    if (fhi->current + 1 >= fhi->results.size()) return nullptr;
    fhi->current++;
    // Update findData for FindIsDirectory
    strncpy_s(fhi->findData.cFileName, MAX_PATH, fhi->results[fhi->current].c_str(), _TRUNCATE);
    fhi->findData.dwFileAttributes = fhi->isDirectoryFlags[fhi->current] ? FILE_ATTRIBUTE_DIRECTORY : 0;
    return fhi->results[fhi->current].c_str();
}

bool CFileSystem::FindIsDirectory(FileFindHandle_t handle)
{
    if (handle < 0 || handle >= (int)m_FindHandles.size() || !m_FindHandles[handle]) return false;
    CFindHandleInternal *fhi = m_FindHandles[handle];
    if (!fhi->valid || fhi->current >= fhi->isDirectoryFlags.size()) return false;
    return fhi->isDirectoryFlags[fhi->current];
}

void CFileSystem::FindClose(FileFindHandle_t handle)
{
    if (handle < 0 || handle >= (int)m_FindHandles.size() || !m_FindHandles[handle]) return;
    CFindHandleInternal *fhi = m_FindHandles[handle];
    delete fhi;
    m_FindHandles[handle] = nullptr;
}

void CFileSystem::GetLocalCopy(const char* pFileName)
{
    (void)pFileName;
}

const char* CFileSystem::GetLocalPath(const char* pFileName, char* pLocalPath, int localPathBufferSize)
{
    if (!pFileName || !pLocalPath || localPathBufferSize<=0) return nullptr;
    std::string resolved = pFileName;
    {
        CSLock lock(m_CriticalSection);
        for (auto &sp : m_SearchPaths)
        {
            if (sp->IsPackFile())
                continue;
            std::string full = JoinPath(sp->szPath, pFileName);
            if (FileExistsRaw(full.c_str())) { resolved = full; break; }
        }
    }
    // Use ::GetCurrentDirectoryA (already imported) instead of _fullpath to match original (no _fullpath import)
    char fullPath[MAX_PATH];
    std::string fixed = FixSlashes(resolved);
    if (fixed.size() >= 2 && fixed[1] == ':')
    {
        strncpy_s(pLocalPath, localPathBufferSize, fixed.c_str(), _TRUNCATE);
    }
    else
    {
        char curDir[MAX_PATH];
        if (::GetCurrentDirectoryA(MAX_PATH, curDir))
        {
            std::string combined = std::string(curDir) + "\\" + fixed;
            strncpy_s(pLocalPath, localPathBufferSize, combined.c_str(), _TRUNCATE);
        }
        else
        {
            strncpy_s(pLocalPath, localPathBufferSize, fixed.c_str(), _TRUNCATE);
        }
    }
    (void)fullPath;
    return pLocalPath;
}

char* CFileSystem::ParseFile(char* pFileBytes, char* pToken, bool* pWasQuoted)
{
    // The caller only tells us the token buffer, not its size, so the token is
    // truncated to the smallest buffer any in-tree caller uses.
    constexpr size_t kMaxTokenChars = 255;
    if (!pFileBytes || !pToken) return nullptr;
    if (pWasQuoted) *pWasQuoted = false;
    char *p = pFileBytes;
    while (*p && (*p==' '||*p=='\t'||*p=='\n'||*p=='\r')) p++;
    if (!*p) { pToken[0]=0; return nullptr; }
    bool quoted = false;
    if (*p == '\"')
    {
        quoted = true;
        if (pWasQuoted) *pWasQuoted=true;
        p++;
        char *out = pToken;
        size_t written = 0;
        while (*p && *p!='\"')
        {
            if (written < kMaxTokenChars) out[written++] = *p;
            p++;
        }
        out[written]=0;
        if (*p=='\"') p++;
    }
    else if (*p=='{' || *p=='}')
    {
        pToken[0]=*p;
        pToken[1]=0;
        p++;
    }
    else
    {
        char *out = pToken;
        size_t written = 0;
        while (*p && *p!=' ' && *p!='\t' && *p!='\n' && *p!='\r' && *p!='\"' && *p!='{' && *p!='}')
        {
            if (written < kMaxTokenChars) out[written++] = *p;
            p++;
        }
        out[written]=0;
    }
    return p;
}

bool CFileSystem::FullPathToRelativePath(const char* pFullpath, char* pRelative)
{
    return FullPathToRelativePathEx(pFullpath, pRelative, MAX_PATH);
}

bool CFileSystem::GetCurrentDirectory(char* pDirectory, int maxlen)
{
    if (!pDirectory || maxlen<=0) return false;
    DWORD len = ::GetCurrentDirectoryA(maxlen, pDirectory);
    return len>0 && len < (DWORD)maxlen;
}

void CFileSystem::PrintOpenedFiles()
{
    char buf[256];
    snprintf(buf, sizeof(buf), "[CFileSystem] Open files: %zu, SearchPaths: %zu\n", m_OpenFiles.size(), m_SearchPaths.size());
    OutputDebugStringA(buf);
}

void CFileSystem::SetWarningFunc(void (*pfnWarning)(const char *fmt, ...))
{
    m_pfnWarning = pfnWarning;
}

void CFileSystem::SetWarningLevel(FileWarningLevel_t level)
{
    m_WarningLevel = level;
}

void CFileSystem::LogLevelLoadStarted(const char* name) { (void)name; }
void CFileSystem::LogLevelLoadFinished(const char* name) { (void)name; }
int CFileSystem::HintResourceNeed(const char* hintlist, int forgetEverything) { (void)hintlist;(void)forgetEverything; return 0; }
int CFileSystem::PauseResourcePreloading() { return 0; }
int CFileSystem::ResumeResourcePreloading() { return 0; }
int CFileSystem::SetVBuf(FileHandle_t stream, char* buffer, int mode, long size)
{
    (void)stream;
    (void)buffer;
    (void)mode;
    (void)size;
    return 0;
}
void CFileSystem::GetInterfaceVersion(char* p, int maxlen)
{
    if (!p || maxlen<=0) return;
    // Original build 10210 returns "Stdio" here (used by the engine for the
    // "Exe version 1.1.2.7/Stdio (cstrike)" string), not the interface name.
    strncpy_s(p, maxlen, "Stdio", _TRUNCATE);
}
bool CFileSystem::IsFileImmediatelyAvailable(const char* pFileName)
{
    return FileExists(pFileName);
}
WaitForResourcesHandle_t CFileSystem::WaitForResources(const char* resourcelist)
{
    (void)resourcelist;
    return (WaitForResourcesHandle_t)1;
}

bool CFileSystem::GetWaitForResourcesProgress(WaitForResourcesHandle_t handle, float* progress, bool* complete)
{
    (void)handle;
    if (progress) *progress = 1.0f;
    if (complete) *complete = true;
    return true;
}

void CFileSystem::CancelWaitForResources(WaitForResourcesHandle_t handle) { (void)handle; }
bool CFileSystem::IsAppReadyForOfflinePlay(int appID) { (void)appID; return true; }
bool CFileSystem::AddPackFile(const char* fullpath, const char* pathID)
{
    if (!fullpath) return false;

    auto searchPath = std::make_unique<CSearchPath>();
    searchPath->szPath = fullpath;
    strncpy_s(searchPath->szPathID, sizeof(searchPath->szPathID), pathID ? pathID : "", _TRUNCATE);
    searchPath->flags = SearchPathFlag::IS_PACK_FILE | SearchPathFlag::READ_ONLY;
    if (!pack::LoadPackFile(fullpath, searchPath->packEntries, searchPath->pPackFile, searchPath->uiPackDataOffset))
    {
        Warning(FILESYSTEM_WARNING_REPORTALLACCESSES, "Failed to load pack file: %s\n", fullpath);
        return false;
    }

    CSLock lock(m_CriticalSection);
    m_SearchPaths.push_back(std::move(searchPath));
    return true;
}

FileHandle_t CFileSystem::OpenFromCacheForRead(const char* pFileName, const char* pOptions, const char* pathID)
{
    return Open(pFileName, pOptions, pathID);
}

void CFileSystem::AddSearchPathNoWrite(const char* pPath, const char* pathID)
{
    AddSearchPath(pPath, pathID, true);
}

void CFileSystem::Warning(FileWarningLevel_t level, const char* pszFormat, ...)
{
    if (level > m_WarningLevel) return;
    char szBuffer[4096];
    va_list list;
    va_start(list, pszFormat);
    vsnprintf(szBuffer, sizeof(szBuffer), pszFormat, list);
    va_end(list);
    if (m_pfnWarning)
        m_pfnWarning("%s", szBuffer);
    else
        OutputDebugStringA(szBuffer);
}

bool CFileSystem::AddSearchPath(const char* pPath, const char* pathID, bool bReadOnly)
{
    if (!pPath) return false;
    std::string n = NormalizePath(pPath);
    const char* checkID = pathID ? pathID : "";
    for (auto &s : m_SearchPaths) if (_stricmp(s->szPath.c_str(), n.c_str()) == 0 && _stricmp(s->szPathID, checkID) == 0) return true;
    auto path = std::make_unique<CSearchPath>();
    path->szPath = n;
    strncpy_s(path->szPathID, sizeof(path->szPathID), pathID ? pathID : "", _TRUNCATE);
    path->flags = bReadOnly ? SearchPathFlag::READ_ONLY : SearchPathFlag::NONE;
    m_SearchPaths.push_back(std::move(path));
    return true;
}

bool CFileSystem::FullPathToRelativePathEx(const char* pFullpath, char* pRelative, size_t uiSizeInChars)
{
    if (!pRelative || uiSizeInChars == 0) return false;
    if (!pFullpath || !*pFullpath)
    {
        *pRelative = '\0';
        return false;
    }
    std::string path = NormalizePath(pFullpath);
    CSLock lock(m_CriticalSection);
    for (auto &sp : m_SearchPaths)
    {
        size_t len = sp->szPath.size();
        if (_strnicmp(path.c_str(), sp->szPath.c_str(), len)==0)
        {
            const char *rel = path.c_str() + len;
            while (*rel=='\\' || *rel=='/') rel++;
            strncpy_s(pRelative, uiSizeInChars, rel, _TRUNCATE);
            return true;
        }
    }
    return false;
}

int CFileSystem::VFPrintf(FileHandle_t file, const char* pFormat, va_list list)
{
    if (!file || !pFormat) return 0;
    char buf[4096];
    int len = vsnprintf(buf, sizeof(buf), pFormat, list);
    if (len < 0) return 0;
    if (len >= (int)sizeof(buf)) len = (int)sizeof(buf) - 1;
    return Write(buf, len, file);
}

bool CFileSystem::LoadPackFile(CSearchPath& searchPath, const char* fullpath)
{
    return pack::LoadPackFile(fullpath, searchPath.packEntries, searchPath.pPackFile, searchPath.uiPackDataOffset);
}

CFileHandleInternal* CFileSystem::OpenFromPack(const CSearchPath& sp, const char* pFileName)
{
    std::string normalized = NormalizePath(pFileName);
    std::replace(normalized.begin(), normalized.end(), '/', '\\');
    auto it = sp.packEntries.find(normalized);
    if (it == sp.packEntries.end())
        return nullptr;

    const CPackFileEntry* entry = it->second.get();
    CFileHandleInternal* fh = new CFileHandleInternal();
    fh->bIsPackEntry = true;
    fh->pPackFile = sp.pPackFile; fh->hPackFile = sp.hPackFile;
    fh->uiPackOffset = static_cast<uint64_t>(entry->GetStartOffset());
    fh->uiPackLength = (uint64_t)entry->GetLength();
    fh->uiPackPos = 0;
    fh->pFile = nullptr;
    fh->pReadBuffer = nullptr;
    fh->nBufferSize = 0;
    fh->bIsWrite = false;
    fh->bIsMapped = false;
    fh->hMapping = NULL;

    std::string packPath = sp.szPath;
    if (!packPath.empty() && packPath.back() != '\\' && packPath.back() != '/')
        packPath += '\\';
    packPath += entry->GetFileName();
    strncpy_s(fh->fileName, sizeof(fh->fileName), packPath.c_str(), _TRUNCATE);
    strncpy_s(fh->szPackPath, sizeof(fh->szPackPath), sp.szPath.c_str(), _TRUNCATE);

    return fh;
}

CFileHandleInternal* CFileSystem::OpenRegularFile(const char* resolved, const char* pOptions)
{
    bool bWrite = (strchr(pOptions, 'w') != nullptr) || (strchr(pOptions, 'W') != nullptr) ||
                  (strchr(pOptions, 'a') != nullptr) || (strchr(pOptions, 'A') != nullptr);

    // Use CRT fopen to match original (fopen/fseek/ftell) instead of WinAPI CreateFileA
    // Fix slashes and ensure binary mode if not specified (original uses binary)
    std::string mode = pOptions;
    // Original FileSystem_Stdio uses binary mode implicitly; ensure 'b' present
    if (mode.find('b') == std::string::npos && mode.find('t') == std::string::npos)
        mode += 'b';

    FILE* f = fopen(FixSlashes(resolved).c_str(), mode.c_str());
    if (!f)
        return nullptr;

    CFileHandleInternal* fh = new CFileHandleInternal();
    fh->pFile = f;
    fh->bIsWrite = bWrite;
    fh->bIsPackEntry = false;
    fh->pPackFile = nullptr; fh->hPackFile = INVALID_HANDLE_VALUE;
    fh->uiPackOffset = 0;
    fh->uiPackLength = 0;
    fh->uiPackPos = 0;
    fh->pReadBuffer = nullptr;
    fh->nBufferSize = 0;
    fh->bIsMapped = false;
    fh->hMapping = NULL;
    strncpy_s(fh->fileName, sizeof(fh->fileName), resolved, _TRUNCATE);
    return fh;
}

std::shared_ptr<void> CFileSystem::CacheLookup(const char* pFileName, uint32_t* outSize)
{
    CSLock lock(m_CriticalSection);
    for (auto& entry : m_Cache)
    {
        if (entry.path == pFileName)
        {
            if (outSize) *outSize = entry.size;
            return entry.pData;
        }
    }
    if (outSize) *outSize = 0;
    return nullptr;
}

void CFileSystem::CacheAdd(const char* pFileName, const std::shared_ptr<void>& pData, uint32_t size)
{
    CSLock lock(m_CriticalSection);
    for (auto& entry : m_Cache)
    {
        if (entry.path == pFileName)
        {
            entry.pData = pData;
            entry.size = size;
            entry.timestamp = ([]{ LARGE_INTEGER _c; QueryPerformanceCounter(&_c); return (uint64_t)_c.QuadPart; }());
            return;
        }
    }

    while (m_Cache.size() >= MAX_CACHE_ENTRIES)
    {
        size_t oldestIdx = 0;
        uint64_t oldestTime = m_Cache[0].timestamp;
        for (size_t i = 1; i < m_Cache.size(); ++i)
        {
            if (m_Cache[i].timestamp < oldestTime)
            {
                oldestTime = m_Cache[i].timestamp;
                oldestIdx = i;
            }
        }
        m_Cache.erase(m_Cache.begin() + oldestIdx);
    }

    uint64_t totalSize = 0;
    for (const auto& entry : m_Cache)
        totalSize += entry.size;

    while (totalSize + size > MAX_CACHE_SIZE && !m_Cache.empty())
    {
        size_t oldestIdx = 0;
        uint64_t oldestTime = m_Cache[0].timestamp;
        for (size_t i = 1; i < m_Cache.size(); ++i)
        {
            if (m_Cache[i].timestamp < oldestTime)
            {
                oldestTime = m_Cache[i].timestamp;
                oldestIdx = i;
            }
        }
        totalSize -= m_Cache[oldestIdx].size;
        m_Cache.erase(m_Cache.begin() + oldestIdx);
    }

    FileCacheEntry newEntry;
    newEntry.path = pFileName;
    newEntry.pData = pData;
    newEntry.size = size;
    newEntry.timestamp = ([]{ LARGE_INTEGER _c; QueryPerformanceCounter(&_c); return (uint64_t)_c.QuadPart; }());
    m_Cache.push_back(newEntry);
}

void CFileSystem::CacheRemove(const char* pFileName)
{
    CSLock lock(m_CriticalSection);
    for (auto it = m_Cache.begin(); it != m_Cache.end(); ++it)
    {
        if (it->path == pFileName)
        {
            m_Cache.erase(it);
            return;
        }
    }
}
