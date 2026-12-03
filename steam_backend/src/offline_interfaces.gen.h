// СГЕНЕРИРОВАНО steam_backend/tools/gen_offline_interfaces.py — не править вручную.
#pragma once

// steam_api.h в vendor-снапшоте SDK нет: steam_api_common.h тянет
// steamtypes.h + steamclientpublic.h (CSteamID, uint32, SteamAPICall_t).
#include "../../external/steamworks/steam_api_common.h"
#include "../../external/steamworks/isteamuser.h"
#include "../../external/steamworks/isteamfriends.h"
#include "../../external/steamworks/isteamutils.h"
#include "../../external/steamworks/isteamapps.h"
#include "../../external/steamworks/isteamgameserver.h"
#include "../../external/steamworks/isteamnetworkingsockets.h"

class COfflineUser final : public ISteamUser
{
public:
	HSteamUser GetHSteamUser() override;
	bool BLoggedOn() override;
	CSteamID GetSteamID() override;
	int InitiateGameConnection_DEPRECATED(void *pAuthBlob, int cbMaxAuthBlob, CSteamID steamIDGameServer, uint32 unIPServer, uint16 usPortServer, bool bSecure) override;
	void TerminateGameConnection_DEPRECATED(uint32 unIPServer, uint16 usPortServer) override;
	void TrackAppUsageEvent(CGameID gameID, int eAppUsageEvent, const char *pchExtraInfo) override;
	bool GetUserDataFolder(char *pchBuffer, int cubBuffer) override;
	void StartVoiceRecording() override;
	void StopVoiceRecording() override;
	EVoiceResult GetAvailableVoice(uint32 *pcbCompressed, uint32 *pcbUncompressed_Deprecated, uint32 nUncompressedVoiceDesiredSampleRate_Deprecated) override;
	EVoiceResult GetVoice(bool bWantCompressed, void *pDestBuffer, uint32 cbDestBufferSize, uint32 *nBytesWritten, bool bWantUncompressed_Deprecated, void *pUncompressedDestBuffer_Deprecated, uint32 cbUncompressedDestBufferSize_Deprecated, uint32 *nUncompressBytesWritten_Deprecated, uint32 nUncompressedVoiceDesiredSampleRate_Deprecated) override;
	EVoiceResult DecompressVoice(const void *pCompressed, uint32 cbCompressed, void *pDestBuffer, uint32 cbDestBufferSize, uint32 *nBytesWritten, uint32 nDesiredSampleRate) override;
	uint32 GetVoiceOptimalSampleRate() override;
	HAuthTicket GetAuthSessionTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket, const SteamNetworkingIdentity *pSteamNetworkingIdentity) override;
	HAuthTicket GetAuthTicketForWebApi(const char *pchIdentity) override;
	EBeginAuthSessionResult BeginAuthSession(const void *pAuthTicket, int cbAuthTicket, CSteamID steamID) override;
	void EndAuthSession(CSteamID steamID) override;
	void CancelAuthTicket(HAuthTicket hAuthTicket) override;
	EUserHasLicenseForAppResult UserHasLicenseForApp(CSteamID steamID, AppId_t appID) override;
	bool BIsBehindNAT() override;
	void AdvertiseGame(CSteamID steamIDGameServer, uint32 unIPServer, uint16 usPortServer) override;
	SteamAPICall_t RequestEncryptedAppTicket(void *pDataToInclude, int cbDataToInclude) override;
	bool GetEncryptedAppTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket) override;
	int GetGameBadgeLevel(int nSeries, bool bFoil) override;
	int GetPlayerSteamLevel() override;
	SteamAPICall_t RequestStoreAuthURL(const char *pchRedirectURL) override;
	bool BIsPhoneVerified() override;
	bool BIsTwoFactorEnabled() override;
	bool BIsPhoneIdentifying() override;
	bool BIsPhoneRequiringVerification() override;
	SteamAPICall_t GetMarketEligibility() override;
	SteamAPICall_t GetDurationControl() override;
	bool BSetDurationControlOnlineState(EDurationControlOnlineState eNewState) override;
};

class COfflineFriends final : public ISteamFriends
{
public:
	const char *GetPersonaName() override;
	SteamAPICall_t SetPersonaName(const char *pchPersonaName) override;
	EPersonaState GetPersonaState() override;
	int GetFriendCount(int iFriendFlags) override;
	CSteamID GetFriendByIndex(int iFriend, int iFriendFlags) override;
	EFriendRelationship GetFriendRelationship(CSteamID steamIDFriend) override;
	EPersonaState GetFriendPersonaState(CSteamID steamIDFriend) override;
	const char *GetFriendPersonaName(CSteamID steamIDFriend) override;
	bool GetFriendGamePlayed(CSteamID steamIDFriend, STEAM_OUT_STRUCT() FriendGameInfo_t *pFriendGameInfo) override;
	const char *GetFriendPersonaNameHistory(CSteamID steamIDFriend, int iPersonaName) override;
	int GetFriendSteamLevel(CSteamID steamIDFriend) override;
	const char *GetPlayerNickname(CSteamID steamIDPlayer) override;
	int GetFriendsGroupCount() override;
	FriendsGroupID_t GetFriendsGroupIDByIndex(int iFG) override;
	const char *GetFriendsGroupName(FriendsGroupID_t friendsGroupID) override;
	int GetFriendsGroupMembersCount(FriendsGroupID_t friendsGroupID) override;
	void GetFriendsGroupMembersList(FriendsGroupID_t friendsGroupID, STEAM_OUT_ARRAY_CALL(nMembersCount, GetFriendsGroupMembersCount, friendsGroupID ) CSteamID *pOutSteamIDMembers, int nMembersCount) override;
	bool HasFriend(CSteamID steamIDFriend, int iFriendFlags) override;
	int GetClanCount() override;
	CSteamID GetClanByIndex(int iClan) override;
	const char *GetClanName(CSteamID steamIDClan) override;
	const char *GetClanTag(CSteamID steamIDClan) override;
	bool GetClanActivityCounts(CSteamID steamIDClan, int *pnOnline, int *pnInGame, int *pnChatting) override;
	SteamAPICall_t DownloadClanActivityCounts(STEAM_ARRAY_COUNT(cClansToRequest) CSteamID *psteamIDClans, int cClansToRequest) override;
	int GetFriendCountFromSource(CSteamID steamIDSource) override;
	CSteamID GetFriendFromSourceByIndex(CSteamID steamIDSource, int iFriend) override;
	bool IsUserInSource(CSteamID steamIDUser, CSteamID steamIDSource) override;
	void SetInGameVoiceSpeaking(CSteamID steamIDUser, bool bSpeaking) override;
	void ActivateGameOverlay(const char *pchDialog) override;
	void ActivateGameOverlayToUser(const char *pchDialog, CSteamID steamID) override;
	void ActivateGameOverlayToWebPage(const char *pchURL, EActivateGameOverlayToWebPageMode eMode) override;
	void ActivateGameOverlayToStore(AppId_t nAppID, EOverlayToStoreFlag eFlag) override;
	void SetPlayedWith(CSteamID steamIDUserPlayedWith) override;
	void ActivateGameOverlayInviteDialog(CSteamID steamIDLobby) override;
	int GetSmallFriendAvatar(CSteamID steamIDFriend) override;
	int GetMediumFriendAvatar(CSteamID steamIDFriend) override;
	int GetLargeFriendAvatar(CSteamID steamIDFriend) override;
	bool RequestUserInformation(CSteamID steamIDUser, bool bRequireNameOnly) override;
	SteamAPICall_t RequestClanOfficerList(CSteamID steamIDClan) override;
	CSteamID GetClanOwner(CSteamID steamIDClan) override;
	int GetClanOfficerCount(CSteamID steamIDClan) override;
	CSteamID GetClanOfficerByIndex(CSteamID steamIDClan, int iOfficer) override;
	uint32 GetUserRestrictions() override;
	bool SetRichPresence(const char *pchKey, const char *pchValue) override;
	void ClearRichPresence() override;
	const char *GetFriendRichPresence(CSteamID steamIDFriend, const char *pchKey) override;
	int GetFriendRichPresenceKeyCount(CSteamID steamIDFriend) override;
	const char *GetFriendRichPresenceKeyByIndex(CSteamID steamIDFriend, int iKey) override;
	void RequestFriendRichPresence(CSteamID steamIDFriend) override;
	bool InviteUserToGame(CSteamID steamIDFriend, const char *pchConnectString) override;
	int GetCoplayFriendCount() override;
	CSteamID GetCoplayFriend(int iCoplayFriend) override;
	int GetFriendCoplayTime(CSteamID steamIDFriend) override;
	AppId_t GetFriendCoplayGame(CSteamID steamIDFriend) override;
	SteamAPICall_t JoinClanChatRoom(CSteamID steamIDClan) override;
	bool LeaveClanChatRoom(CSteamID steamIDClan) override;
	int GetClanChatMemberCount(CSteamID steamIDClan) override;
	CSteamID GetChatMemberByIndex(CSteamID steamIDClan, int iUser) override;
	bool SendClanChatMessage(CSteamID steamIDClanChat, const char *pchText) override;
	int GetClanChatMessage(CSteamID steamIDClanChat, int iMessage, void *prgchText, int cchTextMax, EChatEntryType *peChatEntryType, STEAM_OUT_STRUCT() CSteamID *psteamidChatter) override;
	bool IsClanChatAdmin(CSteamID steamIDClanChat, CSteamID steamIDUser) override;
	bool IsClanChatWindowOpenInSteam(CSteamID steamIDClanChat) override;
	bool OpenClanChatWindowInSteam(CSteamID steamIDClanChat) override;
	bool CloseClanChatWindowInSteam(CSteamID steamIDClanChat) override;
	bool SetListenForFriendsMessages(bool bInterceptEnabled) override;
	bool ReplyToFriendMessage(CSteamID steamIDFriend, const char *pchMsgToSend) override;
	int GetFriendMessage(CSteamID steamIDFriend, int iMessageID, void *pvData, int cubData, EChatEntryType *peChatEntryType) override;
	SteamAPICall_t GetFollowerCount(CSteamID steamID) override;
	SteamAPICall_t IsFollowing(CSteamID steamID) override;
	SteamAPICall_t EnumerateFollowingList(uint32 unStartIndex) override;
	bool IsClanPublic(CSteamID steamIDClan) override;
	bool IsClanOfficialGameGroup(CSteamID steamIDClan) override;
	int GetNumChatsWithUnreadPriorityMessages() override;
	void ActivateGameOverlayRemotePlayTogetherInviteDialog(CSteamID steamIDLobby) override;
	bool RegisterProtocolInOverlayBrowser(const char *pchProtocol) override;
	void ActivateGameOverlayInviteDialogConnectString(const char *pchConnectString) override;
	SteamAPICall_t RequestEquippedProfileItems(CSteamID steamID) override;
	bool BHasEquippedProfileItem(CSteamID steamID, ECommunityProfileItemType itemType) override;
	const char *GetProfileItemPropertyString(CSteamID steamID, ECommunityProfileItemType itemType, ECommunityProfileItemProperty prop) override;
	uint32 GetProfileItemPropertyUint(CSteamID steamID, ECommunityProfileItemType itemType, ECommunityProfileItemProperty prop) override;
};

class COfflineUtils final : public ISteamUtils
{
public:
	uint32 GetSecondsSinceAppActive() override;
	uint32 GetSecondsSinceComputerActive() override;
	EUniverse GetConnectedUniverse() override;
	uint32 GetServerRealTime() override;
	const char *GetIPCountry() override;
	bool GetImageSize(int iImage, uint32 *pnWidth, uint32 *pnHeight) override;
	bool GetImageRGBA(int iImage, uint8 *pubDest, int nDestBufferSize) override;
	bool GetCSERIPPort(uint32 *unIP, uint16 *usPort) override;
	uint8 GetCurrentBatteryPower() override;
	uint32 GetAppID() override;
	void SetOverlayNotificationPosition(ENotificationPosition eNotificationPosition) override;
	bool IsAPICallCompleted(SteamAPICall_t hSteamAPICall, bool *pbFailed) override;
	ESteamAPICallFailure GetAPICallFailureReason(SteamAPICall_t hSteamAPICall) override;
	bool GetAPICallResult(SteamAPICall_t hSteamAPICall, void *pCallback, int cubCallback, int iCallbackExpected, bool *pbFailed) override;
	void RunFrame() override;
	uint32 GetIPCCallCount() override;
	void SetWarningMessageHook(SteamAPIWarningMessageHook_t pFunction) override;
	bool IsOverlayEnabled() override;
	bool BOverlayNeedsPresent() override;
	SteamAPICall_t CheckFileSignature(const char *szFileName) override;
	bool ShowGamepadTextInput(EGamepadTextInputMode eInputMode, EGamepadTextInputLineMode eLineInputMode, const char *pchDescription, uint32 unCharMax, const char *pchExistingText) override;
	uint32 GetEnteredGamepadTextLength() override;
	bool GetEnteredGamepadTextInput(char *pchText, uint32 cchText) override;
	const char *GetSteamUILanguage() override;
	bool IsSteamRunningInVR() override;
	void SetOverlayNotificationInset(int nHorizontalInset, int nVerticalInset) override;
	bool IsSteamInBigPictureMode() override;
	void StartVRDashboard() override;
	bool IsVRHeadsetStreamingEnabled() override;
	void SetVRHeadsetStreamingEnabled(bool bEnabled) override;
	bool IsSteamChinaLauncher() override;
	bool InitFilterText(uint32 unFilterOptions) override;
	int FilterText(ETextFilteringContext eContext, CSteamID sourceSteamID, const char *pchInputMessage, char *pchOutFilteredText, uint32 nByteSizeOutFilteredText) override;
	ESteamIPv6ConnectivityState GetIPv6ConnectivityState(ESteamIPv6ConnectivityProtocol eProtocol) override;
	bool IsSteamRunningOnSteamDeck() override;
	bool ShowFloatingGamepadTextInput(EFloatingGamepadTextInputMode eKeyboardMode, int nTextFieldXPosition, int nTextFieldYPosition, int nTextFieldWidth, int nTextFieldHeight) override;
	void SetGameLauncherMode(bool bLauncherMode) override;
	bool DismissFloatingGamepadTextInput() override;
};

class COfflineApps final : public ISteamApps
{
public:
	bool BIsSubscribed() override;
	bool BIsLowViolence() override;
	bool BIsCybercafe() override;
	bool BIsVACBanned() override;
	const char *GetCurrentGameLanguage() override;
	const char *GetAvailableGameLanguages() override;
	bool BIsSubscribedApp(AppId_t appID) override;
	bool BIsDlcInstalled(AppId_t appID) override;
	uint32 GetEarliestPurchaseUnixTime(AppId_t nAppID) override;
	bool BIsSubscribedFromFreeWeekend() override;
	int GetDLCCount() override;
	bool BGetDLCDataByIndex(int iDLC, AppId_t *pAppID, bool *pbAvailable, char *pchName, int cchNameBufferSize) override;
	void InstallDLC(AppId_t nAppID) override;
	void UninstallDLC(AppId_t nAppID) override;
	void RequestAppProofOfPurchaseKey(AppId_t nAppID) override;
	bool GetCurrentBetaName(char *pchName, int cchNameBufferSize) override;
	bool MarkContentCorrupt(bool bMissingFilesOnly) override;
	uint32 GetInstalledDepots(AppId_t appID, DepotId_t *pvecDepots, uint32 cMaxDepots) override;
	uint32 GetAppInstallDir(AppId_t appID, char *pchFolder, uint32 cchFolderBufferSize) override;
	bool BIsAppInstalled(AppId_t appID) override;
	CSteamID GetAppOwner() override;
	const char *GetLaunchQueryParam(const char *pchKey) override;
	bool GetDlcDownloadProgress(AppId_t nAppID, uint64 *punBytesDownloaded, uint64 *punBytesTotal) override;
	int GetAppBuildId() override;
	void RequestAllProofOfPurchaseKeys() override;
	SteamAPICall_t GetFileDetails(const char* pszFileName) override;
	int GetLaunchCommandLine(char *pszCommandLine, int cubCommandLine) override;
	bool BIsSubscribedFromFamilySharing() override;
	bool BIsTimedTrial(uint32* punSecondsAllowed, uint32* punSecondsPlayed) override;
	bool SetDlcContext(AppId_t nAppID) override;
};

class COfflineGameServer final : public ISteamGameServer
{
public:
	bool InitGameServer(uint32 unIP, uint16 usGamePort, uint16 usQueryPort, uint32 unFlags, AppId_t nGameAppId, const char *pchVersionString) override;
	void SetProduct(const char *pszProduct) override;
	void SetGameDescription(const char *pszGameDescription) override;
	void SetModDir(const char *pszModDir) override;
	void SetDedicatedServer(bool bDedicated) override;
	void LogOn(const char *pszToken) override;
	void LogOnAnonymous() override;
	void LogOff() override;
	bool BLoggedOn() override;
	bool BSecure() override;
	CSteamID GetSteamID() override;
	bool WasRestartRequested() override;
	void SetMaxPlayerCount(int cPlayersMax) override;
	void SetBotPlayerCount(int cBotplayers) override;
	void SetServerName(const char *pszServerName) override;
	void SetMapName(const char *pszMapName) override;
	void SetPasswordProtected(bool bPasswordProtected) override;
	void SetSpectatorPort(uint16 unSpectatorPort) override;
	void SetSpectatorServerName(const char *pszSpectatorServerName) override;
	void ClearAllKeyValues() override;
	void SetKeyValue(const char *pKey, const char *pValue) override;
	void SetGameTags(const char *pchGameTags) override;
	void SetGameData(const char *pchGameData) override;
	void SetRegion(const char *pszRegion) override;
	void SetAdvertiseServerActive(bool bActive) override;
	HAuthTicket GetAuthSessionTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket, const SteamNetworkingIdentity *pSnid) override;
	EBeginAuthSessionResult BeginAuthSession(const void *pAuthTicket, int cbAuthTicket, CSteamID steamID) override;
	void EndAuthSession(CSteamID steamID) override;
	void CancelAuthTicket(HAuthTicket hAuthTicket) override;
	EUserHasLicenseForAppResult UserHasLicenseForApp(CSteamID steamID, AppId_t appID) override;
	bool RequestUserGroupStatus(CSteamID steamIDUser, CSteamID steamIDGroup) override;
	void GetGameplayStats() override;
	SteamAPICall_t GetServerReputation() override;
	SteamIPAddress_t GetPublicIP() override;
	bool HandleIncomingPacket(const void *pData, int cbData, uint32 srcIP, uint16 srcPort) override;
	int GetNextOutgoingPacket(void *pOut, int cbMaxOut, uint32 *pNetAdr, uint16 *pPort) override;
	SteamAPICall_t AssociateWithClan(CSteamID steamIDClan) override;
	SteamAPICall_t ComputeNewPlayerCompatibility(CSteamID steamIDNewPlayer) override;
	bool SendUserConnectAndAuthenticate_DEPRECATED(uint32 unIPClient, const void *pvAuthBlob, uint32 cubAuthBlobSize, CSteamID *pSteamIDUser) override;
	CSteamID CreateUnauthenticatedUserConnection() override;
	void SendUserDisconnect_DEPRECATED(CSteamID steamIDUser) override;
	bool BUpdateUserData(CSteamID steamIDUser, const char *pchPlayerName, uint32 uScore) override;
	void SetMasterServerHeartbeatInterval_DEPRECATED(int iHeartbeatInterval) override;
	void ForceMasterServerHeartbeat_DEPRECATED() override;
};

class COfflineNetworkingSockets final : public ISteamNetworkingSockets
{
public:
	HSteamListenSocket CreateListenSocketIP(const SteamNetworkingIPAddr &localAddress, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	HSteamNetConnection ConnectByIPAddress(const SteamNetworkingIPAddr &address, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	HSteamListenSocket CreateListenSocketP2P(int nLocalVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	HSteamNetConnection ConnectP2P(const SteamNetworkingIdentity &identityRemote, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	EResult AcceptConnection(HSteamNetConnection hConn) override;
	bool CloseConnection(HSteamNetConnection hPeer, int nReason, const char *pszDebug, bool bEnableLinger) override;
	bool CloseListenSocket(HSteamListenSocket hSocket) override;
	bool SetConnectionUserData(HSteamNetConnection hPeer, int64 nUserData) override;
	int64 GetConnectionUserData(HSteamNetConnection hPeer) override;
	void SetConnectionName(HSteamNetConnection hPeer, const char *pszName) override;
	bool GetConnectionName(HSteamNetConnection hPeer, char *pszName, int nMaxLen) override;
	EResult SendMessageToConnection(HSteamNetConnection hConn, const void *pData, uint32 cbData, int nSendFlags, int64 *pOutMessageNumber) override;
	void SendMessages(int nMessages, SteamNetworkingMessage_t **pMessages, int64 *pOutMessageNumberOrResult, bool bDeleteFailedMessages) override;
	EResult FlushMessagesOnConnection(HSteamNetConnection hConn) override;
	int ReceiveMessagesOnConnection(HSteamNetConnection hConn, SteamNetworkingMessage_t **ppOutMessages, int nMaxMessages) override;
	bool GetConnectionInfo(HSteamNetConnection hConn, SteamNetConnectionInfo_t *pInfo) override;
	EResult GetConnectionRealTimeStatus(HSteamNetConnection hConn, SteamNetConnectionRealTimeStatus_t *pStatus, int nLanes, SteamNetConnectionRealTimeLaneStatus_t *pLanes) override;
	int GetDetailedConnectionStatus(HSteamNetConnection hConn, char *pszBuf, int cbBuf) override;
	bool GetListenSocketAddress(HSteamListenSocket hSocket, SteamNetworkingIPAddr *address) override;
	bool CreateSocketPair(HSteamNetConnection *pOutConnection1, HSteamNetConnection *pOutConnection2, bool bUseNetworkLoopback, const SteamNetworkingIdentity *pPeerIdentity1, const SteamNetworkingIdentity *pPeerIdentity2) override;
	EResult ConfigureConnectionLanes(HSteamNetConnection hConn, int nNumLanes, const int *pLanePriorities, const uint16 *pLaneWeights) override;
	bool GetIdentity(SteamNetworkingIdentity *pIdentity) override;
	ESteamNetworkingAvailability InitAuthentication() override;
	ESteamNetworkingAvailability GetAuthenticationStatus(SteamNetAuthenticationStatus_t *pDetails) override;
	HSteamNetPollGroup CreatePollGroup() override;
	bool DestroyPollGroup(HSteamNetPollGroup hPollGroup) override;
	bool SetConnectionPollGroup(HSteamNetConnection hConn, HSteamNetPollGroup hPollGroup) override;
	int ReceiveMessagesOnPollGroup(HSteamNetPollGroup hPollGroup, SteamNetworkingMessage_t **ppOutMessages, int nMaxMessages) override;
	bool ReceivedRelayAuthTicket(const void *pvTicket, int cbTicket, SteamDatagramRelayAuthTicket *pOutParsedTicket) override;
	int FindRelayAuthTicketForServer(const SteamNetworkingIdentity &identityGameServer, int nRemoteVirtualPort, SteamDatagramRelayAuthTicket *pOutParsedTicket) override;
	HSteamNetConnection ConnectToHostedDedicatedServer(const SteamNetworkingIdentity &identityTarget, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	uint16 GetHostedDedicatedServerPort() override;
	SteamNetworkingPOPID GetHostedDedicatedServerPOPID() override;
	EResult GetHostedDedicatedServerAddress(SteamDatagramHostedAddress *pRouting) override;
	HSteamListenSocket CreateHostedDedicatedServerListenSocket(int nLocalVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	EResult GetGameCoordinatorServerLogin(SteamDatagramGameCoordinatorServerLogin *pLoginInfo, int *pcbSignedBlob, void *pBlob) override;
	HSteamNetConnection ConnectP2PCustomSignaling(ISteamNetworkingConnectionSignaling *pSignaling, const SteamNetworkingIdentity *pPeerIdentity, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	bool ReceivedP2PCustomSignal(const void *pMsg, int cbMsg, ISteamNetworkingSignalingRecvContext *pContext) override;
	bool GetCertificateRequest(int *pcbBlob, void *pBlob, SteamNetworkingErrMsg &errMsg) override;
	bool SetCertificate(const void *pCertificate, int cbCertificate, SteamNetworkingErrMsg &errMsg) override;
	void ResetIdentity(const SteamNetworkingIdentity *pIdentity) override;
	void RunCallbacks() override;
	bool BeginAsyncRequestFakeIP(int nNumPorts) override;
	void GetFakeIP(int idxFirstPort, SteamNetworkingFakeIPResult_t *pInfo) override;
	HSteamListenSocket CreateListenSocketP2PFakeIP(int idxFakePort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) override;
	EResult GetRemoteFakeIPForConnection(HSteamNetConnection hConn, SteamNetworkingIPAddr *pOutAddr) override;
	ISteamNetworkingFakeUDPPort *CreateFakeUDPPort(int idxFakeServerPort) override;
};

