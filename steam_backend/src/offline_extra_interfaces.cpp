// offline_extra_interfaces.cpp — vtable-безопасные заглушки для интерфейсов,
// которые движок или GameUI.dll могут запросить по строке версии через
// SteamInternal_FindOrCreateUserInterface, но которые автономному режиму не
// нужны: список серверов, лобби и P2P.
//
// Почему не «универсальный объект из пустых функций»: методы Steam-интерфейсов
// объявлены как __thiscall, и вызываемый обязан снять со стека ровно столько
// байт, сколько аргументов передал вызывающий. Заглушка с другим числом
// параметров не роняет вызов сразу, а разъезжает стеком — падение случается
// позже и не там. Поэтому прототипы ниже скопированы 1:1 из официальных
// заголовков Valve (Source SDK 2013 / Steamworks SDK):
//   ISteamMatchmakingServers002 — 17 методов
//   ISteamMatchmakingServers003 — 18 методов (добавлен ServerFriends)
//   ISteamMatchmaking009        — 39 методов
//   ISteamNetworking005/006     — 22 метода
// Значения по умолчанию убраны: на раскладку vtable они не влияют.
//
// ВАЖНО: виртуальных деструкторов в этих классах быть не должно. Деструктор
// добавил бы свои слоты и сдвинул индексы методов. Указанные интерфейсы
// занимают первые 17/18/39/22 слота vtable — ровно как у Valve.
#include "offline_extra_interfaces.h"
#include "offline_matchmaking.h"

#include <cstring>

#include "../../external/steamworks/steamtypes.h"
#include "../../external/steamworks/steamclientpublic.h"

// В vendor-снапшоте SDK эти typedef'ы лежат в isteamnetworking.h, которого
// нет: размеры — uint32, как в официальном заголовке.
typedef uint32 SNetSocket_t;
typedef uint32 SNetListenSocket_t;

namespace {

// ISteamMatchmakingServers: 18 methods
    class CExtraMatchmakingServers003
    {
    public:
        virtual void * RequestInternetServerList(AppId_t iApp, void * *ppchFilters, uint32 nFilters, void *pRequestServersResponse) { return nullptr; }
        virtual void * RequestLANServerList(AppId_t iApp, void *pRequestServersResponse) { return nullptr; }
        virtual void * RequestFriendsServerList(AppId_t iApp, void * *ppchFilters, uint32 nFilters, void *pRequestServersResponse) { return nullptr; }
        virtual void * RequestFavoritesServerList(AppId_t iApp, void * *ppchFilters, uint32 nFilters, void *pRequestServersResponse) { return nullptr; }
        virtual void * RequestHistoryServerList(AppId_t iApp, void * *ppchFilters, uint32 nFilters, void *pRequestServersResponse) { return nullptr; }
        virtual void * RequestSpectatorServerList(AppId_t iApp, void * *ppchFilters, uint32 nFilters, void *pRequestServersResponse) { return nullptr; }
        virtual void ReleaseRequest(void *hServerListRequest) { }
        virtual void * GetServerDetails(void *hRequest, int iServer) { return nullptr; }
        virtual void CancelQuery(void *hRequest) { }
        virtual void RefreshQuery(void *hRequest) { }
        virtual bool IsRefreshing(void *hRequest) { return false; }
        virtual int GetServerCount(void *hRequest) { return 0; }
        virtual void RefreshServer(void *hRequest, int iServer) { }
        virtual int PingServer(uint32 unIP, uint16 usPort, void *pRequestServersResponse) { return 0; }
        virtual int PlayerDetails(uint32 unIP, uint16 usPort, void *pRequestServersResponse) { return 0; }
        virtual int ServerRules(uint32 unIP, uint16 usPort, void *pRequestServersResponse) { return 0; }
        virtual int ServerFriends(uint32 unIP, uint16 usPort, void *pRequestServersResponse) { return 0; }
        virtual void CancelServerQuery(int hServerQuery) { }
    };
    
// ISteamMatchmaking: 39 methods
    class CExtraMatchmaking009
    {
    public:
        virtual int GetFavoriteGameCount() { return 0; }
        virtual bool GetFavoriteGame(int iGame, AppId_t *pnAppID, uint32 *pnIP, uint16 *pnConnPort, uint16 *pnQueryPort, uint32 *punFlags, uint32 *pRTime32LastPlayedOnServer) { return false; }
        virtual int AddFavoriteGame(AppId_t nAppID, uint32 nIP, uint16 nConnPort, uint16 nQueryPort, uint32 unFlags, uint32 rTime32LastPlayedOnServer) { return 0; }
        virtual bool RemoveFavoriteGame(AppId_t nAppID, uint32 nIP, uint16 nConnPort, uint16 nQueryPort, uint32 unFlags) { return false; }
        virtual SteamAPICall_t RequestLobbyList() { return 0; }
        virtual void AddRequestLobbyListStringFilter(const char *pchKeyToMatch, const char *pchValueToMatch, int eComparisonType) { }
        virtual void AddRequestLobbyListNumericalFilter(const char *pchKeyToMatch, int nValueToMatch, int eComparisonType) { }
        virtual void AddRequestLobbyListNearValueFilter(const char *pchKeyToMatch, int nValueToBeCloseTo) { }
        virtual void AddRequestLobbyListFilterSlotsAvailable(int nSlotsAvailable) { }
        virtual void AddRequestLobbyListDistanceFilter(int eLobbyDistanceFilter) { }
        virtual void AddRequestLobbyListResultCountFilter(int cMaxResults) { }
        virtual void AddRequestLobbyListCompatibleMembersFilter(CSteamID steamIDLobby) { }
        virtual CSteamID GetLobbyByIndex(int iLobby) { return CSteamID(); }
        virtual SteamAPICall_t CreateLobby(int eLobbyType, int cMaxMembers) { return 0; }
        virtual SteamAPICall_t JoinLobby(CSteamID steamIDLobby) { return 0; }
        virtual void LeaveLobby(CSteamID steamIDLobby) { }
        virtual bool InviteUserToLobby(CSteamID steamIDLobby, CSteamID steamIDInvitee) { return false; }
        virtual int GetNumLobbyMembers(CSteamID steamIDLobby) { return 0; }
        virtual CSteamID GetLobbyMemberByIndex(CSteamID steamIDLobby, int iMember) { return CSteamID(); }
        virtual const char * GetLobbyData(CSteamID steamIDLobby, const char *pchKey) { return nullptr; }
        virtual bool SetLobbyData(CSteamID steamIDLobby, const char *pchKey, const char *pchValue) { return false; }
        virtual int GetLobbyDataCount(CSteamID steamIDLobby) { return 0; }
        virtual bool GetLobbyDataByIndex(CSteamID steamIDLobby, int iLobbyData, char *pchKey, int cchKeyBufferSize, char *pchValue, int cchValueBufferSize) { return false; }
        virtual bool DeleteLobbyData(CSteamID steamIDLobby, const char *pchKey) { return false; }
        virtual const char * GetLobbyMemberData(CSteamID steamIDLobby, CSteamID steamIDUser, const char *pchKey) { return nullptr; }
        virtual void SetLobbyMemberData(CSteamID steamIDLobby, const char *pchKey, const char *pchValue) { }
        virtual bool SendLobbyChatMsg(CSteamID steamIDLobby, const void *pvMsgBody, int cubMsgBody) { return false; }
        virtual int GetLobbyChatEntry(CSteamID steamIDLobby, int iChatID, CSteamID *pSteamIDUser, void *pvData, int cubData, EChatEntryType *peChatEntryType) { return 0; }
        virtual bool RequestLobbyData(CSteamID steamIDLobby) { return false; }
        virtual void SetLobbyGameServer(CSteamID steamIDLobby, uint32 unGameServerIP, uint16 unGameServerPort, CSteamID steamIDGameServer) { }
        virtual bool GetLobbyGameServer(CSteamID steamIDLobby, uint32 *punGameServerIP, uint16 *punGameServerPort, CSteamID *psteamIDGameServer) { return false; }
        virtual bool SetLobbyMemberLimit(CSteamID steamIDLobby, int cMaxMembers) { return false; }
        virtual int GetLobbyMemberLimit(CSteamID steamIDLobby) { return 0; }
        virtual bool SetLobbyType(CSteamID steamIDLobby, int eLobbyType) { return false; }
        virtual bool SetLobbyJoinable(CSteamID steamIDLobby, bool bLobbyJoinable) { return false; }
        virtual CSteamID GetLobbyOwner(CSteamID steamIDLobby) { return CSteamID(); }
        virtual bool SetLobbyOwner(CSteamID steamIDLobby, CSteamID steamIDNewOwner) { return false; }
        virtual bool SetLinkedLobby(CSteamID steamIDLobby, CSteamID steamIDLobbyDependent) { return false; }
        virtual void CheckForPSNGameBootInvite(unsigned int iGameBootAttributes) { }
    };
    
// ISteamNetworking: 22 methods
    class CExtraNetworking
    {
    public:
        virtual bool SendP2PPacket(CSteamID steamIDRemote, const void *pubData, uint32 cubData, int eP2PSendType, int nChannel) { return false; }
        virtual bool IsP2PPacketAvailable(uint32 *pcubMsgSize, int nChannel) { return false; }
        virtual bool ReadP2PPacket(void *pubDest, uint32 cubDest, uint32 *pcubMsgSize, CSteamID *psteamIDRemote, int nChannel) { return false; }
        virtual bool AcceptP2PSessionWithUser(CSteamID steamIDRemote) { return false; }
        virtual bool CloseP2PSessionWithUser(CSteamID steamIDRemote) { return false; }
        virtual bool CloseP2PChannelWithUser(CSteamID steamIDRemote, int nChannel) { return false; }
        virtual bool GetP2PSessionState(CSteamID steamIDRemote, void *pConnectionState) { return false; }
        virtual bool AllowP2PPacketRelay(bool bAllow) { return false; }
        virtual SNetListenSocket_t CreateListenSocket(int nVirtualP2PPort, SteamIPAddress_t nIP, uint16 nPort, bool bAllowUseOfPacketRelay) { return 0; }
        virtual SNetSocket_t CreateP2PConnectionSocket(CSteamID steamIDTarget, int nVirtualPort, int nTimeoutSec, bool bAllowUseOfPacketRelay) { return 0; }
        virtual SNetSocket_t CreateConnectionSocket(SteamIPAddress_t nIP, uint16 nPort, int nTimeoutSec) { return 0; }
        virtual bool DestroySocket(SNetSocket_t hSocket, bool bNotifyRemoteEnd) { return false; }
        virtual bool DestroyListenSocket(SNetListenSocket_t hSocket, bool bNotifyRemoteEnd) { return false; }
        virtual bool SendDataOnSocket(SNetSocket_t hSocket, void *pubData, uint32 cubData, bool bReliable) { return false; }
        virtual bool IsDataAvailableOnSocket(SNetSocket_t hSocket, uint32 *pcubMsgSize) { return false; }
        virtual bool RetrieveDataFromSocket(SNetSocket_t hSocket, void *pubDest, uint32 cubDest, uint32 *pcubMsgSize) { return false; }
        virtual bool IsDataAvailable(SNetListenSocket_t hListenSocket, uint32 *pcubMsgSize, SNetSocket_t *phSocket) { return false; }
        virtual bool RetrieveData(SNetListenSocket_t hListenSocket, void *pubDest, uint32 cubDest, uint32 *pcubMsgSize, SNetSocket_t *phSocket) { return false; }
        virtual bool GetSocketInfo(SNetSocket_t hSocket, CSteamID *pSteamIDRemote, int *peSocketStatus, SteamIPAddress_t *punIPRemote, uint16 *punPortRemote) { return false; }
        virtual bool GetListenSocketInfo(SNetListenSocket_t hListenSocket, SteamIPAddress_t *pnIP, uint16 *pnPort) { return false; }
        virtual int GetSocketConnectionType(SNetSocket_t hSocket) { return 0; }
        virtual int GetMaxPacketSize(SNetSocket_t hSocket) { return 0; }
    };
    

// Экземпляры создаются один раз: vtable у них константная, состояние не нужно.
CExtraMatchmakingServers003 g_matchmakingServers003;
CExtraMatchmaking009 g_matchmaking009;
CExtraNetworking g_networking;

} // namespace

void* Offline_FindExtraInterface( const char* version )
{
    if ( !version || !version[0] )
        return nullptr;

    // SteamMatchMakingServers002 — её просит GameUI CS 1.6 (build 8684/10210).
    if ( !strcmp( version, "SteamMatchMakingServers002" ) )
        return Offline_GetMatchmakingServers002();
    if ( !strcmp( version, "SteamMatchMakingServers003" ) )
        return &g_matchmakingServers003;
    if ( !strcmp( version, "SteamMatchMaking009" ) )
        return &g_matchmaking009;
    // 005 и 006 отличаются только поведением; раскладка методов одна и та же.
    if ( !strcmp( version, "SteamNetworking005" ) || !strcmp( version, "SteamNetworking006" ) )
        return &g_networking;
    return nullptr;
}
