// offline_gameserver.h — состояние и обработчик connectionless-запросов
// автономного ISteamGameServer (ответы на браузер серверов).
#pragma once

#include <cstdint>

#include "../../external/steamworks/steamtypes.h"

namespace offline_gs {

// Вызывается из SteamInternal_GameServer_Init (exports.cpp) и из
// COfflineGameServer::InitGameServer. IP — host order (127.0.0.1 == 0x7F000001).
void Init( uint32 unIP, uint16 usGamePort, uint16 usQueryPort, uint32 unFlags, AppId_t nGameAppId,
           const char* pchVersionString );

void SetProduct( const char* pszProduct );
void SetGameDescription( const char* pszGameDescription );
void SetModDir( const char* pszModDir );
void SetDedicatedServer( bool bDedicated );
void SetMaxPlayerCount( int cPlayersMax );
void SetBotPlayerCount( int cBotplayers );
void SetServerName( const char* pszServerName );
void SetMapName( const char* pszMapName );
void SetPasswordProtected( bool bPasswordProtected );
void ClearAllKeyValues();
void SetKeyValue( const char* pKey, const char* pValue );
void SetAdvertiseServerActive( bool bActive );
void LogOff();

// Подсчёт игроков для ответа 'm': аутентифицированные клиенты приходят через
// SendUserConnectAndAuthenticate, уходят через SendUserDisconnect. Боты
// считаются отдельно через SetBotPlayerCount.
void UserConnected( uint64_t steamID64 );
void UserDisconnected( uint64_t steamID64 );
void UpdateUserData( uint64_t steamID64, const char* playerName, uint32 score );

// ISteamGameServer::HandleIncomingPacket / GetNextOutgoingPacket.
// srcIP/srcPort — host order. Возвращает true, если пакет обработан.
bool HandleIncomingPacket( const void* pData, int cbData, uint32 srcIP, uint16 srcPort );
int GetNextOutgoingPacket( void* pOut, int cbMaxOut, uint32* pNetAdr, uint16* pPort );

} // namespace offline_gs
