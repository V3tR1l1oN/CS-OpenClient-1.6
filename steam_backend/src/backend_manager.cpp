// Этот TU определяет экспортируемый C-интерфейс SteamBackend_*, поэтому
// SB_API из steam_backend.h должен разворачиваться в dllexport.
#ifndef STEAM_BACKEND_EXPORTS
#define STEAM_BACKEND_EXPORTS 1
#endif

// backend_manager.cpp — выбор активного бэкенда, режимы и диагностический лог.
//
// Режим задаётся так (по приоритету):
//   1) переменная окружения CS16_STEAM_MODE = auto | steam | offline
//   2) файл cs16_steam_mode.txt рядом с игрой (первая строка)
//   3) auto: пробуем настоящий Steam, при неудаче — автономный бэкенд.
#include "backend_internal.h"
#include "offline_http.h"
#include "offline_identity.h"
#include "offline_friends.h"
#include "offline_avatars.h"
#include "offline_matchmaking.h"
#include "../../external/steamworks/steamtypes.h"
#include "../../external/steamworks/steam_api_common.h"
#include "../../external/steamworks/isteamuser.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {

struct ManagerLock
{
    CRITICAL_SECTION section;
    ManagerLock() { InitializeCriticalSectionAndSpinCount( &section, 4000 ); }
    ~ManagerLock() { DeleteCriticalSection( &section ); }
    void Enter() { EnterCriticalSection( &section ); }
    void Leave() { LeaveCriticalSection( &section ); }
};

struct LockGuard
{
    explicit LockGuard( ManagerLock& lock ) : m_Lock( lock ) { m_Lock.Enter(); }
    ~LockGuard() { m_Lock.Leave(); }
    ManagerLock& m_Lock;
};

ManagerLock& StateLock()
{
    static ManagerLock lock;
    return lock;
}

sb::Provider* g_active = nullptr;
int g_initCount = 0;
bool g_enabled = true;
char g_mode[16] = "auto";

// Колбэки, зарегистрированные до SteamAPI_Init (движок делает это в
// конструкторе CSteam3). В автономном режиме они не нужны, но в режиме
// настоящего Steam их надо отдать библиотеке Valve после её инициализации.
struct DeferredCallback
{
    void* callback;
    int id;
    bool fired;
};
DeferredCallback g_deferred[64];
int g_deferredCount = 0;

void CopyMode( const char* value )
{
    char buf[16] = {0};
    size_t i = 0;
    if ( value )
    {
        while ( value[i] && i + 1 < sizeof( buf ) && value[i] != '\r' && value[i] != '\n'
                && value[i] != ' ' && value[i] != '\t' )
        {
            buf[i] = value[i];
            ++i;
        }
    }
    if ( _stricmp( buf, "steam" ) == 0 || _stricmp( buf, "offline" ) == 0 )
        _snprintf_s( g_mode, sizeof( g_mode ), _TRUNCATE, "%s", buf );
    else
        _snprintf_s( g_mode, sizeof( g_mode ), _TRUNCATE, "auto" );
}

void LoadModeFromSources()
{
    char env[32] = {0};
    if ( GetEnvironmentVariableA( "CS16_STEAM_MODE", env, sizeof( env ) ) > 0 && env[0] )
    {
        CopyMode( env );
        return;
    }

    FILE* file = fopen( "cs16_steam_mode.txt", "rt" );
    if ( file )
    {
        char line[32] = {0};
        if ( fgets( line, sizeof( line ), file ) )
            CopyMode( line );
        fclose( file );
        return;
    }

    CopyMode( "auto" );
}

void ReplayDeferredCallbacks()
{
    if ( !sb::Active() || !sb::IsRealActive() )
        return;
    void* forward = sb::Active()->Proc( "SteamAPI_RegisterCallback" );
    if ( !forward )
        return;
    typedef void ( S_CALLTYPE * FnRegister )( void*, int );
    for ( int i = 0; i < g_deferredCount; ++i )
        reinterpret_cast<FnRegister>( forward )( g_deferred[i].callback, g_deferred[i].id );
    g_deferredCount = 0;
}

// Автономный режим: движок ждёт SteamServersConnected_t, чтобы выставить
// m_SteamIDGS (иначе сервер с sv_lan 0 не отвечает на getchallenge steam)
// и завершить инициализацию клиента. Отдаём событие каждому колбэку один раз.
void DispatchOfflineCallbacks()
{
    if ( sb::IsRealActive() || !g_active )
        return;
    SteamServersConnected_t logon = {};
    for ( int i = 0; i < g_deferredCount; ++i )
    {
        if ( !g_deferred[i].fired && g_deferred[i].id == SteamServersConnected_t::k_iCallback )
        {
            g_deferred[i].fired = true;
            reinterpret_cast<CCallbackBase*>( g_deferred[i].callback )->Run( &logon );
        }
    }
}

} // namespace

// --------------------------------------------------------------------- SB_Log
void SB_Log( const char* fmt, ... )
{
    struct LogLock
    {
        CRITICAL_SECTION section;
        LogLock() { InitializeCriticalSectionAndSpinCount( &section, 4000 ); }
        ~LogLock() { DeleteCriticalSection( &section ); }
    };
    static LogLock lock;
    EnterCriticalSection( &lock.section );
    char message[2048] = {0};
    va_list args;
    va_start( args, fmt );
    _vsnprintf_s( message, sizeof( message ), _TRUNCATE, fmt, args );
    va_end( args );

    OutputDebugStringA( "[cs16-steam] " );
    OutputDebugStringA( message );
    OutputDebugStringA( "\n" );

    FILE* file = fopen( "steam_backend.log", "a" );
    if ( !file )
    {
        LeaveCriticalSection( &lock.section );
        return;
    }
    const time_t now = time( nullptr );
    tm local = {};
    localtime_s( &local, &now );
    fprintf( file, "[%02d:%02d:%02d] %s\n", local.tm_hour, local.tm_min, local.tm_sec, message );
    fclose( file );
    LeaveCriticalSection( &lock.section );
}

namespace sb {

bool IsEnabled()
{
    LockGuard guard( StateLock() );
    return g_enabled;
}

void SetEnabled( bool enabled )
{
    LockGuard guard( StateLock() );
    g_enabled = enabled;
    SB_Log( "manager: integration %s", enabled ? "enabled" : "disabled" );
}

void SetMode( const char* mode )
{
    LockGuard guard( StateLock() );
    CopyMode( mode );
    SB_Log( "manager: mode = %s", g_mode );
}

const char* Mode()
{
    LockGuard guard( StateLock() );
    return g_mode;
}

bool Init()
{
    LockGuard guard( StateLock() );
    if ( g_initCount > 0 )
    {
        ++g_initCount;
        return g_active != nullptr;
    }

    g_initCount = 1;
    g_active = nullptr;
    LoadModeFromSources();
    SB_Log( "manager: init, mode=%s, enabled=%d", g_mode, g_enabled ? 1 : 0 );

    const bool strictSteam = _stricmp( g_mode, "steam" ) == 0;
    if ( g_enabled && _stricmp( g_mode, "offline" ) != 0 )
    {
        if ( Real().Init( true ) )
            g_active = &Real();
        else if ( strictSteam )
        {
            SB_Log( "manager: ERROR: mode=steam but real Steam is unavailable" );
            g_initCount = 0;
            return false;
        }
        else
            SB_Log( "manager: real Steam is not available, switching to autonomous mode" );
    }

    if ( !g_active && Offline().Init( false ) )
        g_active = &Offline();

    if ( !g_active )
    {
        SB_Log( "manager: ERROR: no backend could be initialized" );
        g_initCount = 0;
        return false;
    }

    if ( !IsRealActive() )
    {
        offline::FriendsInit();
        offline::AvatarsInit();
    }
    Offline_MatchmakingInit();
    ReplayDeferredCallbacks();
    SB_Log( "manager: active backend = %s", IsRealActive() ? "real Steam" : "offline (non-Steam)" );
    return true;
}

void Shutdown()
{
    LockGuard guard( StateLock() );
    if ( g_initCount == 0 )
        return;
    if ( --g_initCount > 0 )
        return;

    if ( g_active )
    {
        Offline_MatchmakingShutdown();
        offline::AvatarsShutdown();
        offline::FriendsShutdown();
        g_active->Shutdown();
        g_active = nullptr;
    }
    SB_Log( "manager: shutdown" );
}

void RunFrame()
{
    LockGuard guard( StateLock() );
    if ( g_active )
        g_active->RunFrame();
    DispatchOfflineCallbacks();
    if ( g_active )
        Offline_MatchmakingPump();
    Offline_HTTPPump();
}

Provider* Active()
{
    LockGuard guard( StateLock() );
    return g_active;
}

Provider* ActiveOrInit()
{
    LockGuard guard( StateLock() );
    if ( !g_active )
        Init();
    return g_active;
}

bool IsRealActive()
{
    LockGuard guard( StateLock() );
    return g_active != nullptr && g_active == &Real() && Real().IsRealSteamActive();
}

void RegisterCallback( void* callback, int id )
{
    LockGuard guard( StateLock() );
    if ( !callback )
        return;

    if ( IsRealActive() )
    {
        typedef void ( S_CALLTYPE * FnRegister )( void*, int );
        if ( void* forward = Active()->Proc( "SteamAPI_RegisterCallback" ) )
        {
            reinterpret_cast<FnRegister>( forward )( callback, id );
            return;
        }
    }

    for ( int i = 0; i < g_deferredCount; ++i )
        if ( g_deferred[i].callback == callback && g_deferred[i].id == id )
            return;

    if ( g_deferredCount < static_cast<int>( sizeof( g_deferred ) / sizeof( g_deferred[0] ) ) )
    {
        g_deferred[g_deferredCount].callback = callback;
        g_deferred[g_deferredCount].id = id;
        g_deferred[g_deferredCount].fired = false;
        ++g_deferredCount;
    }
}

void UnregisterCallback( void* callback, int id )
{
    LockGuard guard( StateLock() );
    if ( !callback )
        return;

    if ( IsRealActive() )
    {
        typedef void ( S_CALLTYPE * FnUnregister )( void*, int );
        if ( void* forward = Active()->Proc( "SteamAPI_UnregisterCallback" ) )
        {
            reinterpret_cast<FnUnregister>( forward )( callback, id );
            return;
        }
    }

    for ( int i = 0; i < g_deferredCount; ++i )
    {
        if ( g_deferred[i].callback == callback && g_deferred[i].id == id )
        {
            g_deferred[i] = g_deferred[g_deferredCount - 1];
            --g_deferredCount;
            return;
        }
    }
}

} // namespace sb

// ------------------------------------------------- экспортируемый C-интерфейс
SB_API void SteamBackend_SetEnabled( int enabled )
{
    sb::SetEnabled( enabled != 0 );
}

SB_API int SteamBackend_IsRealSteam( void )
{
    return sb::IsRealActive() ? 1 : 0;
}

SB_API unsigned long long SteamBackend_GetSteamID64( void )
{
    sb::Provider* provider = sb::Active();
    return provider ? provider->GetSteamID64() : 0;
}

SB_API const char* SteamBackend_GetPersonaName( void )
{
    sb::Provider* provider = sb::Active();
    return provider ? provider->GetPersonaName() : "";
}

SB_API void SteamBackend_SetMode( const char* mode )
{
    sb::SetMode( mode );
}

SB_API void SteamBackend_ReloadProfile( void )
{
    offline::ReloadProfile();
    SB_Log( "manager: profile reloaded, persona='%s', steamid=%llu", offline::PersonaName(),
            static_cast<unsigned long long>( offline::SteamID64() ) );
}
