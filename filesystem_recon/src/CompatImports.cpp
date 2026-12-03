// Compat layer to make import table closer to original FileSystem_Stdio.dll (2024-10-08, linker 14.29)
// Original imports: KERNEL32 GetProcAddress/GetModuleHandleW/IsDebuggerPresent/CreateEventW/WaitForSingleObjectEx/ResetEvent/SetEvent/TerminateProcess/SetUnhandledExceptionFilter/UnhandledExceptionFilter
// CRT: fopen,fseek,ftell,fwrite,__acrt_iob_func,_read,_fileno,fgets,fflush,feof,ferror,fclose,__stdio_common_vfprintf/__stdio_common_vsprintf, _stat64i32,_mkdir,_unlink, strncat,_strnicmp,_strlwr,toupper,strncpy, strstr,strchr,memcpy,memmove,memset, realloc etc.
// This file forces linker to pull those symbols without changing main logic.

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <sys/stat.h>
#include <sys/types.h>
#include <io.h>
#include <direct.h>
#include <ctime>
#include <stdexcept>

extern "C" int _purecall(void);
extern "C" void __std_terminate(void);
extern "C" void _wassert(const wchar_t*, const wchar_t*, unsigned);

// Stub to eliminate MSVCP140 import (original has no MSVCP, VS2022 STL pulls _Xlength_error)
namespace std {
    void _Xlength_error(const char* _Message) {
        throw std::length_error(_Message);
    }
}

extern "C" void ForceImportsRef()
{
    // Volatile prevents optimization
    volatile void* p = nullptr;
    volatile int v = 0;

    // KERNEL32 original imports
    HMODULE h = GetModuleHandleW(L"kernel32.dll");
    if (h) p = (void*)GetProcAddress(h, "CreateInterface");
    if (IsDebuggerPresent()) v++;
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ev) {
        SetEvent(ev);
        ResetEvent(ev);
        WaitForSingleObjectEx(ev, 0, FALSE);
        CloseHandle(ev);
    }
    if (GetCurrentProcessId() == 0) TerminateProcess(GetCurrentProcess(), 0);
    SetUnhandledExceptionFilter(UnhandledExceptionFilter);
    // IsProcessorFeaturePresent already imported via other code, but force
    if (IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE)) v++;
    GetSystemTimeAsFileTime((LPFILETIME)&p);
    GetCurrentThreadId();
    QueryPerformanceCounter((LARGE_INTEGER*)&p);

    // CRT file imports - use fopen family
    FILE* f = fopen("nul", "r");
    if (f) {
        fseek(f, 0, SEEK_SET);
        ftell(f);
        fwrite((const void*)&v, 1, 1, f);
        fgets((char*)p, 1, f);
        fflush(f);
        feof(f);
        ferror(f);
        _fileno(f);
        _read(_fileno(f), (void*)&v, 0);
        // __acrt_iob_func is internal, indirectly via stdin
        volatile FILE* stdinFile = stdin;
        (void)stdinFile;
        fclose(f);
        // setvbuf after fclose is dummy but forces import (use separate handle)
        FILE* f2 = fopen("nul", "w");
        if (f2) { setvbuf(f2, nullptr, _IONBF, 0); fclose(f2); }
    }
    // __stdio_common_vfprintf / vsprintf via vfprintf/vsnprintf
    {
        char buf[16];
        // These calls will pull __stdio_common_vfprintf / __stdio_common_vsprintf via UCRT
        va_list empty = nullptr;
        vfprintf((FILE*)p, "%d", empty);
        vsnprintf(buf, sizeof(buf), "%d", empty);
        // hvfprintf variant also
        snprintf(buf, sizeof(buf), "%d", v);
    }

    // filesystem CRT
    {
        struct _stat64i32 st{};
        _stat64i32("nul", &st);
        _mkdir("tmp_mkdir_test");
        _unlink("tmp_mkdir_test");
        // ctime variant original imports _ctime64
        time_t t = 0;
        _ctime64(&t);
    }

    // string CRT - only original 5: strncat, _strnicmp, _strlwr, toupper, strncpy (+ VCRUNTIME strstr etc)
    {
        char dst[8] = {};
        const char* s = "test";
        (void)strstr(s, "e");
        (void)strchr(s, 'e');
        (void)strrchr(s, 't');
        strncat(dst, s, 2);
        _strnicmp(s, "TEST", 4);
        _strlwr(dst);
        toupper('a');
        strncpy(dst, s, 2);
        memcpy(dst, s, 1);
        memmove(dst, s, 1);
        memset(dst, 0, 1);
        // realloc/malloc/free already via heap, but force realloc
        void* m = malloc(4);
        m = realloc(m, 8);
        free(m);
        // Force _purecall / __std_terminate import (original VCRUNTIME140: _purecall 0x3D, __std_terminate 0x23)
        {
            volatile bool doPure = false;
            auto purePtr = &_purecall;
            auto termPtr = &__std_terminate;
            if (doPure) { purePtr(); termPtr(); }
            (void)purePtr; (void)termPtr;
        }
        (void)p;
    }

    // Pull _wassert (original api-ms-win-crt-runtime has it)
    volatile bool doAssert = false;
    if (doAssert) _wassert(L"test", L"file", 1);

    // Prevent unused warning
    (void)p;
    (void)v;

    // Ensure function is not inlined away
    OutputDebugStringA("");
}

// Ensure the symbol is kept even with /OPT:REF by referencing from DllMain
#if defined(_M_X64)
#pragma comment(linker, "/INCLUDE:ForceImportsRef")
#else
#pragma comment(linker, "/INCLUDE:_ForceImportsRef")
#endif
