// offline_provider.cpp — автономный бэкенд: играет без Steam как обычный
// non-Steam клиент, но с постоянным SteamID и тикетом, который принимают
// серверы ReHLDS + ReUnion (формат SteamEmu).
#include "backend_internal.h"

#include "offline_interfaces.gen.h"
#include "offline_extra_interfaces.h"
#include "offline_http.h"
#include "offline_identity.h"

#include <windows.h>
#include <cstring>

// Valve объявляет этот деструктор protected и не виртуальным, а определение
// живёт в их steam_api.dll. Наш COfflineNetworkingSockets лежит в провайдере
// по значению, поэтому без своего определения линковка падает на
// неразрешённом символе. На раскладку vtable это не влияет (деструктор
// не виртуальный).
ISteamNetworkingSockets::~ISteamNetworkingSockets() {}

namespace sb {
namespace {

class COfflineProvider final : public Provider
{
public:
    COfflineProvider() = default;

    // ---------------------------------------------------------------- lifecycle
    bool Init( bool allowOfficialSteam ) override
    {
        (void)allowOfficialSteam;
        offline::ReloadProfile();
        // Valve увеличивает счётчик контекста в SteamAPI_Init; из-за этого
        // движок один раз перестроит свой CSteamAPIContext уже с нашими
        // интерфейсами.
        ++m_contextCounter;

        char id[64] = {0};
        offline::SteamIDString( id, sizeof( id ) );
        SB_Log( "offline backend: steamid=%s (%llu), name='%s', language='%s'", id,
                static_cast<unsigned long long>( offline::SteamID64() ), offline::PersonaName(),
                offline::Language() );
        return true;
    }

    void Shutdown() override
    {
        Offline_HTTPShutdown();
        SB_Log( "offline backend: shutdown" );
    }

    void RunFrame() override
    {
        // Колбэков нет: всё локально.
    }

    bool IsRealSteamActive() const override { return false; }

    // ---------------------------------------------------------------- profile
    uint64_t GetSteamID64() const override { return offline::SteamID64(); }
    const char* GetPersonaName() const override { return offline::PersonaName(); }
    const char* GetCurrentGameLanguage() const override { return offline::Language(); }

    bool IsFriend( uint64_t steamID64 ) const override
    {
        (void)steamID64;
        return false;
    }

    const char* GetPlayerNickname( uint64_t steamID64 ) const override
    {
        // Только своё имя: для чужих SteamID ника не существует (в автономном
        // режиме других игроков локально нет, а имена на сервере приходят из
        // userinfo). Возврат своего ника для любого ID переименовал бы всех.
        return steamID64 == offline::SteamID64() ? offline::PersonaName() : nullptr;
    }

    bool GetAvatarRGBA( uint64_t steamID64, FriendAvatarRGBA& outAvatar ) override
    {
        (void)steamID64;
        (void)outAvatar;
        return false;      // аватарки нет — HUD нарисует заглушку
    }

    // ---------------------------------------------------------------- auth
    uint32_t InitiateGameConnection( void* outBuf, uint32_t maxBufSize, uint64_t serverSteamID,
                                     uint32_t serverIP, uint16_t serverPort, bool isSecure ) override
    {
        (void)serverSteamID;
        (void)serverIP;
        (void)serverPort;
        const int size = offline::BuildAuthTicket( outBuf, static_cast<int>( maxBufSize ), isSecure );
        return static_cast<uint32_t>( size > 0 ? size : 0 );
    }

    void TerminateGameConnection( uint32_t serverIP, uint16_t serverPort ) override
    {
        (void)serverIP;
        (void)serverPort;
    }

    // ---------------------------------------------------------------- interfaces
    void* FindInterface( const char* version ) override
    {
        // Логируем КАЖДУЮ запрошенную строку версии — по этому логу видно,
        // какие интерфейсы реально просит hw.dll / client.dll / GameUI.dll
        // (у Valve строки версий зашиты в бинарник, а не в конфиг).
        SB_Log( "FindOrCreateUserInterface: '%s'", version ? version : "(null)" );

        if ( !version )
            return nullptr;

        if ( strcmp( version, STEAMUSER_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamUser" );
            return static_cast<ISteamUser*>( &m_user );
        }
        if ( strcmp( version, STEAMFRIENDS_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamFriends" );
            return static_cast<ISteamFriends*>( &m_friends );
        }
        if ( strcmp( version, STEAMUTILS_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamUtils" );
            return static_cast<ISteamUtils*>( &m_utils );
        }
        if ( strcmp( version, STEAMAPPS_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamApps" );
            return static_cast<ISteamApps*>( &m_apps );
        }

        // Заглушки для того, что автономному режиму не нужно, но что движок
        // или GameUI могут запросить: список серверов, лобби, P2P.
        if ( strcmp( version, STEAMNETWORKINGSOCKETS_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamNetworkingSockets (user)" );
            return static_cast<ISteamNetworkingSockets*>( &m_networkingSockets );
        }
        // FastDL движка идёт только через ISteamHTTP (engine/download.cpp).
        // Без него подключение висит на "Verifying and downloading..."
        if ( strcmp( version, "STEAMHTTP_INTERFACE_VERSION003" ) == 0 )
        {
            SB_Log( "  -> offline ISteamHTTP" );
            return Offline_GetSteamHTTP();
        }
        if ( void* extra = Offline_FindExtraInterface( version ) )
        {
            SB_Log( "  -> offline stub (extra interface)" );
            return extra;
        }

        SB_Log( "  -> offline backend: interface is not implemented -> NULL" );
        return nullptr;
    }

    void* FindGameServerInterface( const char* version ) override
    {
        SB_Log( "FindOrCreateGameServerInterface: '%s'", version ? version : "(null)" );
        if ( !version )
            return nullptr;

        // Клиентская часть движка при старте карты сразу разыменовывает
        // SteamGameServer(), а при активации listen-сервера — ещё и
        // GameServerNetworkingSockets(). NULL здесь = Sys_Error/краш.
        if ( strcmp( version, STEAMGAMESERVER_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamGameServer" );
            return static_cast<ISteamGameServer*>( &m_gameserver );
        }
        if ( strcmp( version, STEAMNETWORKINGSOCKETS_INTERFACE_VERSION ) == 0 )
        {
            SB_Log( "  -> offline ISteamNetworkingSockets (game server)" );
            return static_cast<ISteamNetworkingSockets*>( &m_networkingSockets );
        }

        SB_Log( "  -> offline gameserver interface is not implemented -> NULL" );
        return nullptr;
    }

    void* ContextInit( void* contextInitData ) override
    {
        if ( !contextInitData )
            return nullptr;

        struct ContextInitData
        {
            void ( S_CALLTYPE * pfn )( void* );
            uintptr_t counter;
            void* context;
        };
        static_assert( sizeof( ContextInitData ) == 3 * sizeof( void* ), "invalid Steam context layout" );
        auto* data = static_cast<ContextInitData*>( contextInitData );
        if ( data->counter != m_contextCounter )
        {
            if ( data->pfn )
                data->pfn( &data->context );
            data->counter = m_contextCounter;
        }
        return &data->context;
    }

    void* Proc( const char* name ) override
    {
        (void)name;
        return nullptr;
    }

private:
    COfflineUser m_user;
    COfflineFriends m_friends;
    COfflineUtils m_utils;
    COfflineApps m_apps;
    COfflineGameServer m_gameserver;
    COfflineNetworkingSockets m_networkingSockets;
    uintptr_t m_contextCounter = 0;
};

} // namespace

Provider& Offline()
{
    static COfflineProvider provider;
    return provider;
}

} // namespace sb
