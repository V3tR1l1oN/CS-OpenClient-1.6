#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <cstdarg>

#define MAX_PATH 260

#include "interface.h"

class IBaseInterface
{
public:
    virtual ~IBaseInterface() {}
};

class IFileSystem : public IBaseInterface
{
public:
    virtual void Mount() = 0;
    virtual void Unmount() = 0;
    virtual void RemoveAllSearchPaths() = 0;
    virtual void AddSearchPath(const char *pPath, const char *pathID) = 0;
    virtual bool RemoveSearchPath(const char *pPath) = 0;
    virtual void RemoveFile(const char *pRelativePath, const char *pathID) = 0;
    virtual void CreateDirHierarchy(const char *path, const char *pathID) = 0;
    virtual bool FileExists(const char *pFileName) = 0;
    virtual bool IsDirectory(const char *pFileName) = 0;
    virtual FileHandle_t Open(const char *pFileName, const char *pOptions, const char *pathID = 0) = 0;
    virtual void Close(FileHandle_t file) = 0;
    virtual void Seek(FileHandle_t file, int pos, FileSystemSeek_t seekType) = 0;
    virtual unsigned int Tell(FileHandle_t file) = 0;
    virtual unsigned int Size(FileHandle_t file) = 0;
    virtual unsigned int Size(const char *pFileName) = 0;
    virtual long int GetFileTime(const char *pFileName) = 0;
    virtual void FileTimeToString(char *pStrip, int maxCharsIncludingTerminator, long fileTime) = 0;
    virtual bool IsOk(FileHandle_t file) = 0;
    virtual void Flush(FileHandle_t file) = 0;
    virtual bool EndOfFile(FileHandle_t file) = 0;
    virtual int Read(void *pOutput, int size, FileHandle_t file) = 0;
    virtual int Write(const void *pInput, int size, FileHandle_t file) = 0;
    virtual char *ReadLine(char *pOutput, int maxChars, FileHandle_t file) = 0;
    virtual int FPrintf(FileHandle_t file, char *pFormat, ...) = 0;
    virtual void *GetReadBuffer(FileHandle_t file, int *outBufferSize, bool failIfNotInCache) = 0;
    virtual void ReleaseReadBuffer(FileHandle_t file, void *buffer) = 0;
    virtual const char *FindFirst(const char *pWildCard, FileFindHandle_t *pHandle, const char *pathID = 0) = 0;
    virtual const char *FindNext(FileFindHandle_t handle) = 0;
    virtual bool FindIsDirectory(FileFindHandle_t handle) = 0;
    virtual void FindClose(FileFindHandle_t handle) = 0;
    virtual void GetLocalCopy(const char *pFileName) = 0;
    virtual const char *GetLocalPath(const char *pFileName, char *pLocalPath, int localPathBufferSize) = 0;
    virtual char *ParseFile(char *pFileBytes, char *pToken, bool *pWasQuoted) = 0;
    virtual bool FullPathToRelativePath(const char *pFullpath, char *pRelative) = 0;
    virtual bool GetCurrentDirectory(char *pDirectory, int maxlen) = 0;
    virtual void PrintOpenedFiles() = 0;
    virtual void SetWarningFunc(void (*pfnWarning)(const char *fmt, ...)) = 0;
    virtual void SetWarningLevel(FileWarningLevel_t level) = 0;
    virtual void LogLevelLoadStarted(const char *name) = 0;
    virtual void LogLevelLoadFinished(const char *name) = 0;
    virtual int HintResourceNeed(const char *hintlist, int forgetEverything) = 0;
    virtual int PauseResourcePreloading() = 0;
    virtual int ResumeResourcePreloading() = 0;
    virtual int SetVBuf(FileHandle_t stream, char *buffer, int mode, long size) = 0;
    virtual void GetInterfaceVersion(char *p, int maxlen) = 0;
    virtual bool IsFileImmediatelyAvailable(const char *pFileName) = 0;
    virtual WaitForResourcesHandle_t WaitForResources(const char *resourcelist) = 0;
    virtual bool GetWaitForResourcesProgress(WaitForResourcesHandle_t handle, float *progress, bool *complete) = 0;
    virtual void CancelWaitForResources(WaitForResourcesHandle_t handle) = 0;
    virtual bool IsAppReadyForOfflinePlay(int appID) = 0;
    virtual bool AddPackFile(const char *fullpath, const char *pathID) = 0;
    virtual FileHandle_t OpenFromCacheForRead(const char *pFileName, const char *pOptions, const char *pathID = 0) = 0;
    virtual void AddSearchPathNoWrite(const char *pPath, const char *pathID) = 0;
    virtual long int GetFileModificationTime(const char *pFileName) = 0;
};

#endif // FILESYSTEM_H
