#ifndef INTERFACE_H
#define INTERFACE_H

#include <cstdint>
#include <cstdio>
#include <cstring>

// Valve's interface system
typedef void* (*CreateInterfaceFn)(const char* pszName, int* pReturnCode);

#define FILESYSTEM_INTERFACE_VERSION "VFileSystem009"

#define FILESYSTEM_INVALID_HANDLE (void*)(~0ULL)
#define FILESYSTEM_INVALID_FIND_HANDLE (-1)

using FileHandle_t = void*;
using FileFindHandle_t = int;

enum FileSystemSeek_t
{
    FILESYSTEM_SEEK_HEAD = 0,
    FILESYSTEM_SEEK_CURRENT,
    FILESYSTEM_SEEK_TAIL
};

enum FileWarningLevel_t
{
    FILESYSTEM_WARNING_QUIET                 = 0,
    FILESYSTEM_WARNING_REPORTUNCLOSED       = 1,
    FILESYSTEM_WARNING_REPORTUSAGE          = 2,
    FILESYSTEM_WARNING_REPORTALLACCESSES    = 3,
};

using FileSystemWarningFunc = void(*)(const char* pszFormat, ...);
using WaitForResourcesHandle_t = void*;

#endif // INTERFACE_H
