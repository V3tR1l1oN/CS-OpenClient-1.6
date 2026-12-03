// real_provider.cpp — режим настоящего Steam: динамическая загрузка
// steam_api_orig.dll (или библиотеки из папки Steam), без статической
// линковки и без падения, если клиент Steam не запущен.
#include "backend_internal.h"

#include "../../external/steamworks/isteamapps.h"
#include "../../external/steamworks/isteamfriends.h"
#include "../../external/steamworks/isteamuser.h"
#include "../../external/steamworks/isteamutils.h"
#include "../../external/steamworks/steamtypes.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace sb {
namespace {

typedef bool ( S_CALLTYPE* FnInit )();
using SteamInitMessage = char[1024];
typedef int ( S_CALLTYPE* FnInitFlat )( SteamInitMessage* );
typedef void ( S_CALLTYPE* FnShutdown )();
typedef void ( S_CALLTYPE* FnRunCallbacks )();
typedef void* ( S_CALLTYPE* FnFindUser )( int, const char* );
typedef void* ( S_CALLTYPE* FnFindGameServer )( int, const char* );
typedef void* ( S_CALLTYPE* FnContextInit )( void* );
typedef void* ( S_CALLTYPE* FnCreateInterface )( const char*, int* );
typedef int ( S_CALLTYPE* FnGetUser )();

class CRealProvider final : public Provider
{
public:
    bool Init( bool allowOfficialSteam ) override
    {
        if ( !allowOfficialSteam )
            return false;
        if ( m_active )
            return true;

        if ( !LoadLibrary() )
            return false;

        // Valve reads AppID from the environment; a stale/temporary value
        // must be corrected to our real AppID before SteamAPI_Init().
        char appId[32] = { 0 };
        GetEnvironmentVariableA( "SteamAppId", appId, sizeof( appId ) );
        if ( !appId[0] || !strcmp( appId, "0" ) || !strcmp( appId, "-1" ) )
            SetEnvironmentVariableA( "SteamAppId", "10" );

        bool initialized = false;
        if ( auto init = reinterpret_cast<FnInit>( GetProcAddress( m_module, "SteamAPI_Init" ) ) )
            initialized = init();
        else if ( auto initFlat = reinterpret_cast<FnInitFlat>( GetProcAddress( m_module, "SteamAPI_InitFlat" ) ) )
        {
            SteamInitMessage error = {};
            initialized = initFlat( &error ) == 0;
            if ( !initialized )
                SB_Log( "real steam: %s", error );
        }
        if ( !initialized )
        {
            SB_Log( "real steam: SteamAPI_Init() returned false (Steam client is not running?)" );
            UnloadLibrary();
            return false;
        }

        m_active = true;
        SB_Log( "real steam: initialized from %ls", m_path );
        return true;
    }

    void Shutdown() override
    {
        if ( !m_active )
            return;
        if ( auto fn = reinterpret_cast<FnShutdown>( GetProcAddress( m_module, "SteamAPI_Shutdown" ) ) )
            fn();
        m_active = false;
        m_user = nullptr;
        m_friends = nullptr;
        m_apps = nullptr;
        // Модуль намеренно остаётся загруженным до конца процесса: раньше
        // вызывающий код мог получить адрес функции или интерфейса до
        // Shutdown, и выгрузка DLL превращала его в висячий указатель.
        SB_Log( "real steam: shutdown" );
    }

    void RunFrame() override
    {
        if ( !m_active )
            return;
        if ( auto fn = reinterpret_cast<FnRunCallbacks>( GetProcAddress( m_module, "SteamAPI_RunCallbacks" ) ) )
            fn();
    }

    bool IsRealSteamActive() const override { return m_active; }

    uint64_t GetSteamID64() const override
    {
        ISteamUser* user = User();
        return user ? user->GetSteamID().ConvertToUint64() : 0;
    }

    const char* GetPersonaName() const override
    {
        ISteamFriends* friends = Friends();
        return friends ? friends->GetPersonaName() : "";
    }

    const char* GetCurrentGameLanguage() const override
    {
        ISteamApps* apps = Apps();
        return apps ? apps->GetCurrentGameLanguage() : "english";
    }

    bool IsFriend( uint64_t steamID64 ) const override
    {
        ISteamFriends* friends = Friends();
        return friends && friends->HasFriend( ToSteamID( steamID64 ), k_EFriendFlagImmediate );
    }

    const char* GetPlayerNickname( uint64_t steamID64 ) const override
    {
        ISteamFriends* friends = Friends();
        return friends ? friends->GetPlayerNickname( ToSteamID( steamID64 ) ) : nullptr;
    }

    bool GetAvatarRGBA( uint64_t steamID64, FriendAvatarRGBA& outAvatar ) override
    {
        // Аватарки читаются через ISteamUtils::GetImageRGBA; для полного
        // scoreboard это отдельный шаг — пока честно сообщаем «нет данных».
        (void)steamID64;
        (void)outAvatar;
        return false;
    }

    uint32_t InitiateGameConnection( void* outBuf, uint32_t maxBufSize, uint64_t serverSteamID,
                                     uint32_t serverIP, uint16_t serverPort, bool isSecure ) override
    {
        ISteamUser* user = User();
        if ( !user )
            return 0;
        const int size = user->InitiateGameConnection_DEPRECATED(
            outBuf, static_cast<int>( maxBufSize ), ToSteamID( serverSteamID ), serverIP, serverPort, isSecure );
        return size > 0 ? static_cast<uint32_t>( size ) : 0;
    }

    void TerminateGameConnection( uint32_t serverIP, uint16_t serverPort ) override
    {
        if ( ISteamUser* user = User() )
            user->TerminateGameConnection_DEPRECATED( serverIP, serverPort );
    }

    void* FindInterface( const char* version ) override
    {
        if ( !m_module || !version )
            return nullptr;

        if ( auto find = reinterpret_cast<FnFindUser>( GetProcAddress( m_module, "SteamInternal_FindOrCreateUserInterface" ) ) )
        {
            if ( auto getUser = reinterpret_cast<FnGetUser>( GetProcAddress( m_module, "SteamAPI_GetHSteamUser" ) ) )
            {
                if ( void* result = find( getUser(), version ) )
                    return result;
            }
        }
        if ( auto create = reinterpret_cast<FnCreateInterface>( GetProcAddress( m_module, "CreateInterface" ) ) )
            return create( version, nullptr );
        return nullptr;
    }

    void* FindGameServerInterface( const char* version ) override
    {
        if ( !m_module || !version )
            return nullptr;
        auto find = reinterpret_cast<FnFindGameServer>(
            GetProcAddress( m_module, "SteamInternal_FindOrCreateGameServerInterface" ) );
        auto getUser = reinterpret_cast<FnGetUser>( GetProcAddress( m_module, "SteamGameServer_GetHSteamUser" ) );
        if ( find && getUser )
            return find( getUser(), version );
        return nullptr;
    }

    void* ContextInit( void* contextInitData ) override
    {
        if ( !m_module || !contextInitData )
            return nullptr;
        if ( auto init = reinterpret_cast<FnContextInit>( GetProcAddress( m_module, "SteamInternal_ContextInit" ) ) )
            return init( contextInitData );
        return nullptr;
    }

    void* Proc( const char* name ) override
    {
        if ( !m_module || !name )
            return nullptr;
        return reinterpret_cast<void*>( GetProcAddress( m_module, name ) );
    }

private:
    static CSteamID ToSteamID( uint64_t value )
    {
        CSteamID id;
        id.SetFromUint64( value );
        return id;
    }

    ISteamUser* User() const
    {
        if ( !m_user )
            m_user = static_cast<ISteamUser*>( const_cast<CRealProvider*>( this )->FindInterface( STEAMUSER_INTERFACE_VERSION ) );
        return m_user;
    }

    ISteamFriends* Friends() const
    {
        if ( !m_friends )
            m_friends = static_cast<ISteamFriends*>( const_cast<CRealProvider*>( this )->FindInterface( STEAMFRIENDS_INTERFACE_VERSION ) );
        return m_friends;
    }

    ISteamApps* Apps() const
    {
        if ( !m_apps )
            m_apps = static_cast<ISteamApps*>( const_cast<CRealProvider*>( this )->FindInterface( STEAMAPPS_INTERFACE_VERSION ) );
        return m_apps;
    }

    bool LoadLibrary()
    {
        wchar_t path[MAX_PATH] = {0};

        // 0) Steam could already have loaded the 64-bit API into this process.
        if ( TryLoad( L"steam_api64.dll" ) )
            return true;

        // 1) рядом с игрой: steam_api_orig.dll (переименованная библиотека Valve)
        if ( TryLoad( L"steam_api_orig.dll" ) )
            return true;

        // 2) установленный Steam: HKCU\Software\Valve\Steam\SteamPath
        HKEY key = nullptr;
        if ( RegOpenKeyExW( HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ, &key ) == ERROR_SUCCESS )
        {
            wchar_t steamPath[MAX_PATH] = {0};
            DWORD size = sizeof( steamPath );
            DWORD type = 0;
            if ( RegQueryValueExW( key, L"SteamPath", nullptr, &type, reinterpret_cast<LPBYTE>( steamPath ), &size )
                 == ERROR_SUCCESS )
            {
                _snwprintf_s( path, MAX_PATH, _TRUNCATE, L"%s\\steam_api64.dll", steamPath );
                if ( TryLoad( path ) )
                {
                    RegCloseKey( key );
                    return true;
                }
                _snwprintf_s( path, MAX_PATH, _TRUNCATE, L"%s\\steam_api.dll", steamPath );
                if ( TryLoad( path ) )
                {
                    RegCloseKey( key );
                    return true;
                }

                RegCloseKey( key );
                key = nullptr;
                if ( TrySteamLibraries( steamPath ) )
                    return true;
            }
            if ( key )
                RegCloseKey( key );
        }

        // 3) типовая папка установки (сначала 64-битная библиотека)
        if ( TryLoad( L"C:\\Program Files (x86)\\Steam\\steam_api64.dll" ) )
            return true;
        if ( TryLoad( L"C:\\Program Files (x86)\\Steam\\steam_api.dll" ) )
            return true;

        SB_Log( "real steam: no steam_api.dll found (looked for steam_api_orig.dll and SteamPath)" );
        return false;
    }

    bool TrySteamLibraries( const std::wstring& steamRoot )
    {
        if ( TryGamesInLibrary( steamRoot ) )
            return true;

        const auto manifest = steamRoot + L"\\steamapps\\libraryfolders.vdf";
        FILE* file = _wfopen( manifest.c_str(), L"rt, ccs=UTF-8" );
        if ( !file )
            return false;

        bool found = false;
        wchar_t line[2048];
        while ( !found && fgetws( line, static_cast<int>( _countof( line ) ), file ) )
        {
            const auto* key = line + wcsspn( line, L" \t" );
            if ( wcsncmp( key, L"\"path\"", 6 ) != 0 )
                continue;
            const auto* start = wcschr( key + 6, L'"' );
            if ( !start )
                continue;

            std::wstring library;
            for ( const auto* p = start + 1; *p && *p != L'"'; ++p )
            {
                if ( *p == L'\\' && p[1] == L'\\' )
                    ++p;
                library += *p;
            }
            if ( !library.empty() && _wcsicmp( library.c_str(), steamRoot.c_str() ) != 0 )
                found = TryGamesInLibrary( library );
        }
        fclose( file );
        return found;
    }

    bool TryGamesInLibrary( const std::wstring& root )
    {
        const std::wstring common = root + L"\\steamapps\\common\\";
        WIN32_FIND_DATAW entry;
        const HANDLE search = FindFirstFileW( ( common + L"*" ).c_str(), &entry );
        if ( search == INVALID_HANDLE_VALUE )
            return false;

        bool found = false;
        do
        {
            if ( entry.cFileName[0] == L'.' || !( entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
                continue;
            const auto game = common + entry.cFileName;
            for ( const auto* relative : { L"\\steam_api64.dll", L"\\bin\\win64\\steam_api64.dll",
                     L"\\bin\\x64\\steam_api64.dll", L"\\game\\bin\\win64\\steam_api64.dll" } )
            {
                if ( TryLoad( ( game + relative ).c_str() ) )
                {
                    found = true;
                    break;
                }
            }
        } while ( !found && FindNextFileW( search, &entry ) );
        FindClose( search );
        return found;
    }

    bool TryLoad( const wchar_t* candidate )
    {
        // LOAD_WITH_ALTERED_SEARCH_PATH needs an absolute path; convert first.
        wchar_t absolute[MAX_PATH];
        const DWORD length = GetFullPathNameW( candidate, MAX_PATH, absolute, nullptr );
        const wchar_t* path = ( length > 0 && length < MAX_PATH ) ? absolute : candidate;
        const HMODULE module = path == candidate
            ? LoadLibraryW( path )
            : LoadLibraryExW( path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH );
        if ( !module )
            return false;
        if ( ( !GetProcAddress( module, "SteamAPI_Init" ) && !GetProcAddress( module, "SteamAPI_InitFlat" ) ) ||
             !GetProcAddress( module, "SteamInternal_FindOrCreateUserInterface" ) )
        {
            FreeLibrary( module );
            return false;
        }
        m_module = module;
        wcsncpy_s( m_path, candidate, _TRUNCATE );
        return true;
    }

    void UnloadLibrary()
    {
        if ( m_module )
            FreeLibrary( m_module );
        m_module = nullptr;
        m_path[0] = L'\0';
    }

    HMODULE m_module = nullptr;
    wchar_t m_path[MAX_PATH] = {0};
    bool m_active = false;
    mutable ISteamUser* m_user = nullptr;
    mutable ISteamFriends* m_friends = nullptr;
    mutable ISteamApps* m_apps = nullptr;
};

} // namespace

Provider& Real()
{
    static CRealProvider provider;
    return provider;
}

} // namespace sb
