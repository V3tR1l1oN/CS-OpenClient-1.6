#include "CFileSystem.h"
#include "interface.h"
#include <cstring>

static CFileSystem_Stdio g_FileSystem;

// Forward from Compat layer to force original-like imports
extern "C" void ForceImportsRef();
extern "C" const char* g_keepOrigStrings[];
extern "C" const char** g_keepOrigStringsRef;

static __declspec(thread) int tls_dummy = 0;

extern "C" __declspec(dllexport) void* __cdecl CreateInterface(const char* pszName, int* pReturnCode)
{
    if (!pszName)
    {
        if (pReturnCode) *pReturnCode = 1;
        return nullptr;
    }

    if (std::strcmp(pszName, FILESYSTEM_INTERFACE_VERSION) == 0)
    {
        if (pReturnCode) *pReturnCode = 0;
        return static_cast<IFileSystem*>(&g_FileSystem);
    }

    if (pReturnCode) *pReturnCode = 1;
    return nullptr;
}

#ifdef _WIN32
#include <windows.h>

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    (void)hModule;
    (void)lpReserved;
    // Force import table and dummy PDB strings to stay (for .rdata parity)
    if ((void*)&ForceImportsRef == nullptr) return FALSE;
    if (g_keepOrigStringsRef && g_keepOrigStrings[0][0] == 0) return FALSE;
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        tls_dummy = 1;
        // Keep CompatImports alive (call with side effects, but guard to not execute at load)
        // The volatile check above ensures the import is linked; no runtime call needed here
        break;
    case DLL_THREAD_ATTACH:
        break;
    case DLL_THREAD_DETACH:
        break;
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}
#endif
