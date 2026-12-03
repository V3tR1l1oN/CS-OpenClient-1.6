// exports.cpp — ровно те экспорты steam_api.dll, которые импортируют
// собранные из этого репозитория hw.dll, GameUI.dll и client.dll.
//
// Список получен из таблиц импорта (dumpbin /imports) этих бинарников:
//   SteamAPI_Init / Shutdown / RunCallbacks
//   SteamAPI_GetHSteamUser
//   SteamInternal_ContextInit
//   SteamInternal_FindOrCreateUserInterface
//   SteamAPI_RegisterCallback / UnregisterCallback
//   SteamAPI_RegisterCallResult / UnregisterCallResult
//   SteamAPI_SetBreakpadAppID / UseBreakpadCrashHandler
//   SteamAPI_WriteMiniDump / SetMiniDumpComment
//   SteamInternal_GameServer_Init / FindOrCreateGameServerInterface
//   SteamGameServer_GetHSteamUser / RunCallbacks / Shutdown
//
// Всё, что относится к Steam, уходит в активный бэкенд (настоящий Steam или
// автономный RevEmu-провайдер). Недостающие имена из большого steam_api.def
// этому клиенту не нужны — он их не импортирует.
#include "backend_internal.h"
#include "offline_gameserver.h"
#include "offline_http.h"
#include "offline_matchmaking.h"

#include "../../external/steamworks/steamtypes.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>
#include <windows.h>
#include <dbghelp.h>

namespace {

// The engine's SEH translator calls SteamAPI_WriteMiniDump(). The real Steam
// client would write a Breakpad dump there; our shim must do it itself.
static char s_miniDumpComment[512] = "";

struct DumpFileEntry { char path[MAX_PATH]; FILETIME time; };

// Keep the folder tidy: only the newest dumps stay, with their .txt reports.
static void PruneOldDumps( const char* dir, const char* justWritten, int keep )
{
    char pattern[MAX_PATH];
    _snprintf( pattern, sizeof( pattern ) - 1, "%s\\CS16OpenClient_*.mdmp", dir );
    pattern[sizeof( pattern ) - 1] = '\0';

    WIN32_FIND_DATAA findData;
    HANDLE search = FindFirstFileA( pattern, &findData );
    if ( search == INVALID_HANDLE_VALUE ) return;

    std::vector<DumpFileEntry> files;
    do {
        if ( findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) continue;
        char full[MAX_PATH];
        _snprintf( full, sizeof( full ) - 1, "%s\\%s", dir, findData.cFileName );
        full[sizeof( full ) - 1] = '\0';
        if ( lstrcmpiA( full, justWritten ) == 0 ) continue;
        DumpFileEntry entry;
        strcpy( entry.path, full );
        entry.time = findData.ftLastWriteTime;
        files.push_back( entry );
    } while ( FindNextFileA( search, &findData ) );
    FindClose( search );

    // oldest first
    for ( size_t i = 0; i < files.size(); ++i )
        for ( size_t j = i + 1; j < files.size(); ++j )
            if ( CompareFileTime( &files[j].time, &files[i].time ) < 0 )
            {
                DumpFileEntry tmp = files[i];
                files[i] = files[j];
                files[j] = tmp;
            }

    const int excess = (int)files.size() - ( keep - 1 );
    for ( int i = 0; i < excess; ++i )
    {
        DeleteFileA( files[i].path );
        char report[MAX_PATH];
        _snprintf( report, sizeof( report ) - 1, "%s.txt", files[i].path );
        report[sizeof( report ) - 1] = '\0';
        DeleteFileA( report );
    }
}

static void WriteCrashMiniDump( unsigned int exceptionCode, void* exceptionInfo )
{
    HMODULE dbghelp = LoadLibraryA( "DbgHelp.dll" );
    if ( !dbghelp )
        return;

    typedef BOOL ( WINAPI* MiniDumpWriteDumpFn )( HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
        PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION );
    MiniDumpWriteDumpFn writeDump =
        reinterpret_cast<MiniDumpWriteDumpFn>( GetProcAddress( dbghelp, "MiniDumpWriteDump" ) );
    if ( !writeDump )
    {
        FreeLibrary( dbghelp );
        return;
    }

    time_t now = time( NULL );
    tm local;
    if ( localtime_s( &local, &now ) != 0 )
        memset( &local, 0, sizeof( local ) );

    char dumpName[MAX_PATH];
    _snprintf( dumpName, sizeof( dumpName ) - 1,
        "CS16OpenClient_%04d%02d%02d_%02d%02d%02d_%lu_%08x.mdmp",
        local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
        local.tm_hour, local.tm_min, local.tm_sec,
        (unsigned long)GetCurrentProcessId(), exceptionCode );
    dumpName[sizeof( dumpName ) - 1] = '\0';

    // Prefer <game folder>\CrashDumps: everything is next to the game.
    // Fall back to the user profile / Temp if the game folder is read-only.
    char directories[3][MAX_PATH];
    int directoryCount = 0;

    char executable[MAX_PATH];
    if ( GetModuleFileNameA( NULL, executable, MAX_PATH ) > 0 )
    {
        char* separator = strrchr( executable, '\\' );
        if ( separator )
            *separator = '\0';
        _snprintf( directories[directoryCount], MAX_PATH - 1, "%s\\CrashDumps", executable );
        directories[directoryCount][MAX_PATH - 1] = '\0';
        ++directoryCount;
    }

    DWORD length = GetEnvironmentVariableA( "LOCALAPPDATA", directories[directoryCount], MAX_PATH );
    if ( length > 0 && length < MAX_PATH )
    {
        strncat( directories[directoryCount], "\\CrashDumps",
                 sizeof( directories[directoryCount] ) - strlen( directories[directoryCount] ) - 1 );
        ++directoryCount;
    }

    length = GetTempPathA( MAX_PATH, directories[directoryCount] );
    if ( length > 0 && length < MAX_PATH )
    {
        strncat( directories[directoryCount], "CS16OpenClient_CrashDumps",
                 sizeof( directories[directoryCount] ) - strlen( directories[directoryCount] ) - 1 );
        ++directoryCount;
    }

    char path[MAX_PATH] = "";
    char usedDir[MAX_PATH] = "";
    HANDLE file = INVALID_HANDLE_VALUE;
    for ( int i = 0; i < directoryCount; ++i )
    {
        CreateDirectoryA( directories[i], NULL );
        _snprintf( path, sizeof( path ) - 1, "%s\\%s", directories[i], dumpName );
        path[sizeof( path ) - 1] = '\0';
        file = CreateFileA( path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
        if ( file != INVALID_HANDLE_VALUE )
        {
            strncpy( usedDir, directories[i], sizeof( usedDir ) - 1 );
            usedDir[sizeof( usedDir ) - 1] = '\0';
            break;
        }
    }
    if ( file == INVALID_HANDLE_VALUE )
    {
        FreeLibrary( dbghelp );
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION info;
    info.ThreadId = GetCurrentThreadId();
    info.ExceptionPointers = reinterpret_cast<EXCEPTION_POINTERS*>( exceptionInfo );
    info.ClientPointers = FALSE;
    writeDump( GetCurrentProcess(), GetCurrentProcessId(), file,
               MiniDumpWithDataSegs, &info, NULL, NULL );
    CloseHandle( file );

    char reportPath[MAX_PATH];
    _snprintf( reportPath, sizeof( reportPath ) - 1, "%s.txt", path );
    reportPath[sizeof( reportPath ) - 1] = '\0';
    FILE* report = fopen( reportPath, "wb" );
    if ( report )
    {
        const EXCEPTION_POINTERS* pointers = info.ExceptionPointers;
        const void* fault = pointers && pointers->ExceptionRecord
            ? (const void*)pointers->ExceptionRecord->ExceptionAddress : NULL;
        fprintf( report,
            "CS 1.6 OpenClient crash report\n"
            "Build 10210, exe 1.1.2.7\n"
            "Time: %04d-%02d-%02d %02d:%02d:%02d\n"
            "PID: %lu, thread: %lu\n"
            "Exception: 0x%08x at %p\n"
            "Dump: %s\n"
            "Engine note: %s\n"
            "Open the .mdmp in WinDbg with the matching PDB from bin\\obj\\<project>\\x64\\Release.\n",
            local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
            local.tm_hour, local.tm_min, local.tm_sec,
            (unsigned long)GetCurrentProcessId(), (unsigned long)info.ThreadId,
            exceptionCode, fault, path, s_miniDumpComment );
        fclose( report );
    }

    char readme[MAX_PATH];
    _snprintf( readme, sizeof( readme ) - 1, "%s\\README.txt", usedDir );
    readme[sizeof( readme ) - 1] = '\0';
    FILE* existing = fopen( readme, "rb" );
    if ( existing )
        fclose( existing );
    else
    {
        FILE* guide = fopen( readme, "wb" );
        if ( guide )
        {
            fprintf( guide,
                "Crash dumps for CS 1.6 OpenClient\n"
                "=================================\n"
                "Each crash creates a .mdmp file and a .txt report with the same name.\n"
                "Send the newest pair to the developer. Keep this folder with the game.\n"
                "Only the 6 newest dumps are kept; older ones are removed automatically.\n"
                "If the game folder is read-only, dumps go to %%LOCALAPPDATA%%\\CrashDumps.\n" );
            fclose( guide );
        }
    }

    PruneOldDumps( usedDir, path, 6 );
    FreeLibrary( dbghelp );
}

sb::Provider* EnsureActive()
{
    return sb::ActiveOrInit();
}

template <typename Fn>
Fn RealProc( const char* name )
{
    if ( !sb::IsRealActive() )
        return nullptr;
    sb::Provider* provider = sb::Active();
    if ( !provider )
        return nullptr;
    return reinterpret_cast<Fn>( provider->Proc( name ) );
}

} // namespace

extern "C" {

__declspec( dllexport ) bool S_CALLTYPE SteamAPI_Init()
{
    return sb::Init();
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_Shutdown()
{
    sb::Shutdown();
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_RunCallbacks()
{
    sb::RunFrame();
}

__declspec( dllexport ) int S_CALLTYPE SteamAPI_GetHSteamUser()
{
    typedef int ( S_CALLTYPE* Fn )();
    if ( Fn fn = RealProc<Fn>( "SteamAPI_GetHSteamUser" ) )
        return fn();
    return 1;
}

__declspec( dllexport ) int S_CALLTYPE SteamAPI_GetHSteamPipe()
{
    typedef int ( S_CALLTYPE* Fn )();
    if ( Fn fn = RealProc<Fn>( "SteamAPI_GetHSteamPipe" ) )
        return fn();
    return 1;
}

__declspec( dllexport ) void* S_CALLTYPE SteamInternal_ContextInit( void* contextInitData )
{
    sb::Provider* provider = EnsureActive();
    return provider ? provider->ContextInit( contextInitData ) : nullptr;
}

__declspec( dllexport ) void* S_CALLTYPE SteamInternal_FindOrCreateUserInterface( int hSteamUser,
                                                                               const char* version )
{
    (void)hSteamUser;
    sb::Provider* provider = EnsureActive();
    if ( provider && version && std::strcmp( version, "CS16CommunityMatchmakingServers001" ) == 0 )
        return Offline_GetMatchmakingServers002();
    return provider ? provider->FindInterface( version ) : nullptr;
}

__declspec( dllexport ) void* S_CALLTYPE SteamInternal_FindOrCreateGameServerInterface( int hSteamUser,
                                                                                       const char* version )
{
    (void)hSteamUser;
    sb::Provider* provider = EnsureActive();
    return provider ? provider->FindGameServerInterface( version ) : nullptr;
}

__declspec( dllexport ) bool S_CALLTYPE SteamInternal_GameServer_Init( uint32 unIP, uint16 usLegacySteamPort,
                                                                      uint16 usGamePort, uint16 usQueryPort,
                                                                      int eServerMode, const char* pchVersionString )
{
    if ( sb::IsRealActive() )
    {
        typedef bool ( S_CALLTYPE* Fn )( uint32, uint16, uint16, uint16, int, const char* );
        if ( Fn fn = RealProc<Fn>( "SteamInternal_GameServer_Init" ) )
            return fn( unIP, usLegacySteamPort, usGamePort, usQueryPort, eServerMode, pchVersionString );
        using SteamInitMessage = char[1024];
        using FnInitV2 = int ( S_CALLTYPE* )( uint32, uint16, uint16, int, const char*, const char*, SteamInitMessage* );
        if ( auto init = RealProc<FnInitV2>( "SteamInternal_GameServer_Init_V2" ) )
        {
            constexpr char interfaces[] = "SteamUtils010\0" "SteamGameServer015\0"
                "SteamNetworkingSockets012\0";
            SteamInitMessage error = {};
            if ( init( unIP, usGamePort, usQueryPort, eServerMode, pchVersionString, interfaces, &error ) == 0 )
                return true;
            SB_Log( "real Steam game server init: %s", error );
        }
        return false;
    }
    // Автономный режим: интерфейсы уже готовы, GameServer-Init всегда успешен.
    // Но IP/порты/версию надо сохранить — на них строятся ответы на запросы
    // браузера (HandleIncomingPacket/GetNextOutgoingPacket).
    // Движок передаёт STEAMGAMESERVER_QUERY_PORT_SHARED (0xFFFF) — запросы
    // приходят на игровой порт. ISteamGameServer::InitGameServer у Valve
    // protected, поэтому зовём offline_gs::Init напрямую.
    (void)usLegacySteamPort;
    (void)eServerMode;
    {
        const uint16 kSharedQueryPort = 0xFFFF;
        uint16 effectiveQueryPort = usQueryPort == kSharedQueryPort ? usGamePort : usQueryPort;
        offline_gs::Init( unIP, usGamePort, effectiveQueryPort, 0, 10, pchVersionString );
    }
    return true;
}

__declspec( dllexport ) int S_CALLTYPE SteamGameServer_GetHSteamUser()
{
    typedef int ( S_CALLTYPE* Fn )();
    if ( Fn fn = RealProc<Fn>( "SteamGameServer_GetHSteamUser" ) )
        return fn();
    return 1;
}

__declspec( dllexport ) void S_CALLTYPE SteamGameServer_RunCallbacks()
{
    typedef void ( S_CALLTYPE* Fn )();
    if ( Fn fn = RealProc<Fn>( "SteamGameServer_RunCallbacks" ) )
    {
        fn();
        return;
    }
    // Автономный режим: здесь крутятся колбэки game server (в т.ч.
    // SteamServersConnected_t, без которого сервер не авторизует клиентов).
    sb::RunFrame();
}

__declspec( dllexport ) void S_CALLTYPE SteamGameServer_Shutdown()
{
    typedef void ( S_CALLTYPE* Fn )();
    if ( Fn fn = RealProc<Fn>( "SteamGameServer_Shutdown" ) )
        fn();
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_RegisterCallback( void* pCallback, int iCallback )
{
    sb::RegisterCallback( pCallback, iCallback );
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_UnregisterCallback( void* pCallback, int iCallback )
{
    sb::UnregisterCallback( pCallback, iCallback );
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_RegisterCallResult( void* pCallback, uint64 hAPICall )
{
    typedef void ( S_CALLTYPE* Fn )( void*, uint64 );
    if ( Fn fn = RealProc<Fn>( "SteamAPI_RegisterCallResult" ) )
        fn( pCallback, hAPICall );
    else
        Offline_HTTPRegisterCallResult( pCallback, hAPICall );
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_UnregisterCallResult( void* pCallback, uint64 hAPICall )
{
    typedef void ( S_CALLTYPE* Fn )( void*, uint64 );
    if ( Fn fn = RealProc<Fn>( "SteamAPI_UnregisterCallResult" ) )
        fn( pCallback, hAPICall );
    else
        Offline_HTTPUnregisterCallResult( pCallback, hAPICall );
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_SetBreakpadAppID( uint32 appID )
{
    (void)appID;
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_UseBreakpadCrashHandler( const char* version, const char* date,
                                                                          const char* time, int fullMemoryDumps,
                                                                          void* context, void* preMinidumpCallback )
{
    (void)version;
    (void)date;
    (void)time;
    (void)fullMemoryDumps;
    (void)context;
    (void)preMinidumpCallback;
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_SetMiniDumpComment( const char* comment )
{
    if ( !comment )
        comment = "";
    strncpy( s_miniDumpComment, comment, sizeof( s_miniDumpComment ) - 1 );
    s_miniDumpComment[sizeof( s_miniDumpComment ) - 1] = '\0';
}

__declspec( dllexport ) void S_CALLTYPE SteamAPI_WriteMiniDump( unsigned int exceptionCode, void* exceptionInfo,
                                                               unsigned int build )
{
    (void)build;
    WriteCrashMiniDump( exceptionCode, exceptionInfo );
}

} // extern "C"
