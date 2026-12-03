// offline_gameserver.cpp — серверная сторона браузерa: отвечает на
// connectionless-запросы как настоящий Valve steam_api.dll.
//
// Движок (sv_main.cpp) для КАЖДОГО пакета с 0xFFFFFFFF вызывает
// SteamGameServer()->HandleIncomingPacket(), а затем в кадре забирает ответы
// через GetNextOutgoingPacket(). В Valve-библиотеке именно там парсятся
// запросы 'T' "Source Engine Query" / 'U' / 'V' и строятся ответы 'm' / 'D' / 'E'.
// Наша заглушка возвращала false/0 — поэтому сервер с офлайн-бэкендом вообще
// не отвечал браузеру (список всегда пустой, вечный "Refreshing...").
//
// Данные для ответа движок отдаёт через Set* методы ISteamGameServer
// (hostname, map, max, bots, password, gamedir, description, key-values),
// а число игроков — через connect/disconnect + BUpdateUserData.
#include "offline_gameserver.h"

#include <winsock2.h>
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

struct OutgoingPacket
{
    std::vector<unsigned char> bytes;
    uint32 ip;   // host order
    uint16 port; // host order
};

struct PlayerInfo
{
    std::string name;
    uint32 score;
    DWORD connectedTick;
};

struct State
{
    uint32 ip = 0;
    uint16 gamePort = 0;
    uint16 queryPort = 0;
    uint32 flags = 0;
    AppId_t appId = 10;
    std::string version;
    std::string product;
    std::string gameDescription;
    std::string modDir;
    bool dedicated = true;
    int maxPlayers = 32;
    int botPlayers = 0;
    std::string serverName;
    std::string mapName;
    bool passwordProtected = false;
    bool advertiseActive = false;
    std::map<std::string, std::string> keyValues;
    std::map<uint64_t, PlayerInfo> players; // steamID64 -> info
    std::vector<OutgoingPacket> outgoing;
    std::map<uint32, int32_t> challenges; // srcIP -> challenge
    int nextChallenge = 1000;
};

State g_state;
CRITICAL_SECTION g_lock;

void Lock()
{
    InitializeCriticalSection( &g_lock );
}

bool g_lockInit = false;

void EnsureLock()
{
    if ( !g_lockInit )
    {
        InitializeCriticalSection( &g_lock );
        g_lockInit = true;
    }
}

void CopyStr( std::string* dst, const char* src )
{
    if ( dst )
        *dst = src ? src : "";
}

std::string IpToString( uint32 hostOrderIP, uint16 port )
{
    char buf[64];
    snprintf( buf, sizeof( buf ), "%u.%u.%u.%u:%u",
              ( hostOrderIP >> 24 ) & 0xFF, ( hostOrderIP >> 16 ) & 0xFF,
              ( hostOrderIP >> 8 ) & 0xFF, hostOrderIP & 0xFF, port );
    return buf;
}

void WriteByte( std::vector<unsigned char>* out, unsigned char v )
{
    out->push_back( v );
}

void WriteString( std::vector<unsigned char>* out, const std::string& value )
{
    out->insert( out->end(), value.begin(), value.end() );
    out->push_back( 0 );
}

void WriteShortLE( std::vector<unsigned char>* out, uint16 v )
{
    out->push_back( static_cast<unsigned char>( v & 0xFF ) );
    out->push_back( static_cast<unsigned char>( ( v >> 8 ) & 0xFF ) );
}

void WriteLongLE( std::vector<unsigned char>* out, uint32 v )
{
    out->push_back( static_cast<unsigned char>( v & 0xFF ) );
    out->push_back( static_cast<unsigned char>( ( v >> 8 ) & 0xFF ) );
    out->push_back( static_cast<unsigned char>( ( v >> 16 ) & 0xFF ) );
    out->push_back( static_cast<unsigned char>( ( v >> 24 ) & 0xFF ) );
}

void WriteFloatLE( std::vector<unsigned char>* out, float v )
{
    uint32 bits = 0;
    memcpy( &bits, &v, 4 );
    WriteLongLE( out, bits );
}

void WriteHeader( std::vector<unsigned char>* out )
{
    out->push_back( 0xFF );
    out->push_back( 0xFF );
    out->push_back( 0xFF );
    out->push_back( 0xFF );
}

int ClampByte( int v )
{
    if ( v < 0 )
        return 0;
    if ( v > 255 )
        return 255;
    return v;
}

// Ответ 'm' (detailed) / 'C' (deprecated): см. SVC_Info в engine/sv_main.cpp
// и parse_goldsrc в python-a2s.
std::vector<unsigned char> BuildInfoResponse( bool detailed )
{
    std::vector<unsigned char> out;
    WriteHeader( &out );
    WriteByte( &out, detailed ? 'm' : 'C' );
    uint16 port = g_state.gamePort ? g_state.gamePort : g_state.queryPort;
    uint32 ip = g_state.ip ? g_state.ip : 0x7F000001;
    WriteString( &out, IpToString( ip, port ) );
    WriteString( &out, g_state.serverName.empty() ? "Counter-Strike 1.6 Server" : g_state.serverName );
    WriteString( &out, g_state.mapName );
    WriteString( &out, g_state.modDir );
    WriteString( &out, g_state.gameDescription.empty() ? "Counter-Strike" : g_state.gameDescription );
    int players = static_cast<int>( g_state.players.size() ) + g_state.botPlayers;
    WriteByte( &out, static_cast<unsigned char>( ClampByte( players ) ) );
    WriteByte( &out, static_cast<unsigned char>( ClampByte( g_state.maxPlayers ) ) );
    WriteByte( &out, 48 ); // PROTOCOL_VERSION
    if ( detailed )
    {
        WriteByte( &out, g_state.dedicated ? 'd' : 'l' );
#if defined( _WIN32 )
        WriteByte( &out, 'w' );
#else
        WriteByte( &out, 'l' );
#endif
        WriteByte( &out, g_state.passwordProtected ? 1 : 0 );
        WriteByte( &out, 0 ); // is_mod
        WriteByte( &out, 0 ); // vac / secure (offline: без VAC)
        WriteByte( &out, static_cast<unsigned char>( ClampByte( g_state.botPlayers ) ) );
    }
    return out;
}

std::vector<unsigned char> BuildPlayersResponse()
{
    std::vector<unsigned char> out;
    WriteHeader( &out );
    WriteByte( &out, 'D' );
    WriteByte( &out, static_cast<unsigned char>( ClampByte( static_cast<int>( g_state.players.size() ) ) ) );
    int index = 0;
    for ( const auto& entry : g_state.players )
    {
        WriteByte( &out, static_cast<unsigned char>( index++ ) );
        WriteString( &out, entry.second.name );
        WriteLongLE( &out, entry.second.score );
        float seconds = entry.second.connectedTick ? static_cast<float>( GetTickCount() - entry.second.connectedTick ) / 1000.f : 0.f;
        WriteFloatLE( &out, seconds );
    }
    return out;
}

std::vector<unsigned char> BuildRulesResponse()
{
    std::vector<unsigned char> out;
    WriteHeader( &out );
    WriteByte( &out, 'E' );
    WriteShortLE( &out, static_cast<uint16>( g_state.keyValues.size() ) );
    for ( const auto& kv : g_state.keyValues )
    {
        WriteString( &out, kv.first );
        WriteString( &out, kv.second );
    }
    return out;
}

std::vector<unsigned char> BuildInfoStringResponse()
{
    // "\protocol\48\address\...\" — формат SVC_InfoString.
    std::string info;
    auto add = [&]( const char* key, const std::string& value ) {
        info += "\\";
        info += key;
        info += "\\";
        info += value;
    };
    uint16 port = g_state.gamePort ? g_state.gamePort : g_state.queryPort;
    uint32 ip = g_state.ip ? g_state.ip : 0x7F000001;
    int players = static_cast<int>( g_state.players.size() ) + g_state.botPlayers;
    add( "protocol", "48" );
    add( "address", IpToString( ip, port ) );
    add( "players", std::to_string( players ) );
    add( "proxytarget", "0" );
    add( "lan", "0" );
    add( "max", std::to_string( g_state.maxPlayers ) );
    add( "bots", std::to_string( g_state.botPlayers ) );
    add( "gamedir", g_state.modDir );
    add( "description", g_state.gameDescription );
    add( "hostname", g_state.serverName );
    add( "map", g_state.mapName );
    add( "type", g_state.dedicated ? "d" : "l" );
    add( "password", g_state.passwordProtected ? "1" : "0" );
    add( "os", "w" );
    add( "secure", "0" );

    std::vector<unsigned char> out;
    WriteHeader( &out );
    WriteString( &out, "infostringresponse" );
    WriteString( &out, info );
    return out;
}

void Queue( std::vector<unsigned char> bytes, uint32 ip, uint16 port )
{
    OutgoingPacket packet;
    packet.bytes = std::move( bytes );
    packet.ip = ip;
    packet.port = port;
    g_state.outgoing.push_back( std::move( packet ) );
}

bool StartsWith( const unsigned char* data, int size, const char* text )
{
    size_t len = strlen( text );
    if ( size < static_cast<int>( len ) )
        return false;
    return memcmp( data, text, len ) == 0;
}

} // namespace

namespace offline_gs {

void Init( uint32 unIP, uint16 usGamePort, uint16 usQueryPort, uint32 unFlags, AppId_t nGameAppId,
           const char* pchVersionString )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.ip = unIP;
    g_state.gamePort = usGamePort;
    g_state.queryPort = usQueryPort;
    g_state.flags = unFlags;
    g_state.appId = nGameAppId ? nGameAppId : 10;
    CopyStr( &g_state.version, pchVersionString );
    LeaveCriticalSection( &g_lock );
}

void SetProduct( const char* pszProduct )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    CopyStr( &g_state.product, pszProduct );
    LeaveCriticalSection( &g_lock );
}

void SetGameDescription( const char* pszGameDescription )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    CopyStr( &g_state.gameDescription, pszGameDescription );
    LeaveCriticalSection( &g_lock );
}

void SetModDir( const char* pszModDir )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    CopyStr( &g_state.modDir, pszModDir );
    LeaveCriticalSection( &g_lock );
}

void SetDedicatedServer( bool bDedicated )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.dedicated = bDedicated;
    LeaveCriticalSection( &g_lock );
}

void SetMaxPlayerCount( int cPlayersMax )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.maxPlayers = cPlayersMax;
    LeaveCriticalSection( &g_lock );
}

void SetBotPlayerCount( int cBotplayers )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.botPlayers = cBotplayers;
    LeaveCriticalSection( &g_lock );
}

void SetServerName( const char* pszServerName )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    CopyStr( &g_state.serverName, pszServerName );
    LeaveCriticalSection( &g_lock );
}

void SetMapName( const char* pszMapName )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    CopyStr( &g_state.mapName, pszMapName );
    LeaveCriticalSection( &g_lock );
}

void SetPasswordProtected( bool bPasswordProtected )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.passwordProtected = bPasswordProtected;
    LeaveCriticalSection( &g_lock );
}

void ClearAllKeyValues()
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.keyValues.clear();
    LeaveCriticalSection( &g_lock );
}

void SetKeyValue( const char* pKey, const char* pValue )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    if ( pKey && pValue )
        g_state.keyValues[pKey] = pValue;
    LeaveCriticalSection( &g_lock );
}

void SetAdvertiseServerActive( bool bActive )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.advertiseActive = bActive;
    LeaveCriticalSection( &g_lock );
}

void LogOff()
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.advertiseActive = false;
    g_state.players.clear();
    LeaveCriticalSection( &g_lock );
}

void UserConnected( uint64_t steamID64 )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    PlayerInfo info;
    info.score = 0;
    info.connectedTick = GetTickCount();
    g_state.players[steamID64] = info;
    LeaveCriticalSection( &g_lock );
}

void UserDisconnected( uint64_t steamID64 )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    g_state.players.erase( steamID64 );
    LeaveCriticalSection( &g_lock );
}

void UpdateUserData( uint64_t steamID64, const char* playerName, uint32 score )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    auto it = g_state.players.find( steamID64 );
    if ( it == g_state.players.end() )
    {
        PlayerInfo info;
        info.score = score;
        info.connectedTick = GetTickCount();
        CopyStr( &info.name, playerName );
        g_state.players[steamID64] = info;
    }
    else
    {
        CopyStr( &it->second.name, playerName );
        it->second.score = score;
    }
    LeaveCriticalSection( &g_lock );
}

bool HandleIncomingPacket( const void* pData, int cbData, uint32 srcIP, uint16 srcPort )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    bool handled = false;
    if ( pData && cbData >= 5 && g_state.outgoing.size() < 64 )
    {
        const unsigned char* data = static_cast<const unsigned char*>( pData );
        if ( memcmp( data, "\xFF\xFF\xFF\xFF", 4 ) == 0 )
        {
            const unsigned char* payload = data + 4;
            int payloadSize = cbData - 4;
            unsigned char type = payload[0];

            if ( type == 'T' && StartsWith( payload, payloadSize, "TSource Engine Query" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildInfoResponse( true ), srcIP, srcPort );
                    handled = true;
                }
            }
            else if ( type == 'U' || type == 'V' )
            {
                if ( g_state.advertiseActive && payloadSize >= 5 )
                {
                    int32_t challenge = 0;
                    memcpy( &challenge, payload + 1, 4 );
                    auto it = g_state.challenges.find( srcIP );
                    int32_t expected = it != g_state.challenges.end() ? it->second : 0;
                    if ( challenge == -1 || challenge != expected )
                    {
                        int32_t fresh = g_state.nextChallenge++;
                        g_state.challenges[srcIP] = fresh;
                        std::vector<unsigned char> out;
                        WriteHeader( &out );
                        WriteByte( &out, 'A' );
                        WriteLongLE( &out, static_cast<uint32>( fresh ) );
                        Queue( std::move( out ), srcIP, srcPort );
                    }
                    else
                    {
                        Queue( type == 'U' ? BuildPlayersResponse() : BuildRulesResponse(), srcIP, srcPort );
                    }
                    handled = true;
                }
            }
            else if ( StartsWith( payload, payloadSize, "details" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildInfoResponse( true ), srcIP, srcPort );
                    handled = true;
                }
            }
            else if ( StartsWith( payload, payloadSize, "info" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildInfoResponse( false ), srcIP, srcPort );
                    handled = true;
                }
            }
            else if ( StartsWith( payload, payloadSize, "players" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildPlayersResponse(), srcIP, srcPort );
                    handled = true;
                }
            }
            else if ( StartsWith( payload, payloadSize, "rules" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildRulesResponse(), srcIP, srcPort );
                    handled = true;
                }
            }
            else if ( StartsWith( payload, payloadSize, "infostring" ) )
            {
                if ( g_state.advertiseActive )
                {
                    Queue( BuildInfoStringResponse(), srcIP, srcPort );
                    handled = true;
                }
            }
            // 'i' ping / 'j' ack / challenge и прочие — отдаём движку:
            // SV_ConnectionlessPacket ответит сам (SVC_Ping и т.д.).
        }
    }
    LeaveCriticalSection( &g_lock );
    return handled;
}

int GetNextOutgoingPacket( void* pOut, int cbMaxOut, uint32* pNetAdr, uint16* pPort )
{
    EnsureLock();
    EnterCriticalSection( &g_lock );
    int result = 0;
    if ( !pOut || cbMaxOut <= 0 || g_state.outgoing.empty() )
    {
        LeaveCriticalSection( &g_lock );
        return 0;
    }
    OutgoingPacket packet = std::move( g_state.outgoing.front() );
    g_state.outgoing.erase( g_state.outgoing.begin() );
    int size = static_cast<int>( packet.bytes.size() );
    if ( size > cbMaxOut )
        size = cbMaxOut;
    if ( size > 0 )
    {
        memcpy( pOut, packet.bytes.data(), static_cast<size_t>( size ) );
        if ( pNetAdr )
            *pNetAdr = packet.ip;
        if ( pPort )
            *pPort = packet.port;
        result = size;
    }
    LeaveCriticalSection( &g_lock );
    return result;
}

} // namespace offline_gs
