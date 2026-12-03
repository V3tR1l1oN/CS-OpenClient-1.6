// СГЕНЕРИРОВАНО steam_backend/tools/gen_offline_interfaces.py — не править вручную.
#include "offline_interfaces.gen.h"
#include "offline_identity.h"
#include "offline_friends.h"
#include "offline_avatars.h"
#include "offline_gameserver.h"
#include "../../external/steamworks/steamnetworkingfakeip.h"
#include <cstdio>
#include <cstring>
#include <ctime>

HSteamUser COfflineUser::GetHSteamUser() { return 1; }

bool COfflineUser::BLoggedOn() { return true; }

CSteamID COfflineUser::GetSteamID() { return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }

int COfflineUser::InitiateGameConnection_DEPRECATED(void *pAuthBlob, int cbMaxAuthBlob, CSteamID steamIDGameServer, uint32 unIPServer, uint16 usPortServer, bool bSecure) { return offline::BuildAuthTicket( pAuthBlob, cbMaxAuthBlob, bSecure ); }

void COfflineUser::TerminateGameConnection_DEPRECATED(uint32 unIPServer, uint16 usPortServer) { (void)unIPServer; (void)usPortServer; }

void COfflineUser::TrackAppUsageEvent(CGameID gameID, int eAppUsageEvent, const char *pchExtraInfo) { }

bool COfflineUser::GetUserDataFolder(char *pchBuffer, int cubBuffer) { if ( !pchBuffer || cubBuffer <= 0 ) return false; _snprintf_s( pchBuffer, cubBuffer, _TRUNCATE, "steam_user_data" ); return true; }

void COfflineUser::StartVoiceRecording() { }

void COfflineUser::StopVoiceRecording() { }

EVoiceResult COfflineUser::GetAvailableVoice(uint32 *pcbCompressed, uint32 *pcbUncompressed_Deprecated, uint32 nUncompressedVoiceDesiredSampleRate_Deprecated) { return static_cast<EVoiceResult>( 0 ); }

EVoiceResult COfflineUser::GetVoice(bool bWantCompressed, void *pDestBuffer, uint32 cbDestBufferSize, uint32 *nBytesWritten, bool bWantUncompressed_Deprecated, void *pUncompressedDestBuffer_Deprecated, uint32 cbUncompressedDestBufferSize_Deprecated, uint32 *nUncompressBytesWritten_Deprecated, uint32 nUncompressedVoiceDesiredSampleRate_Deprecated) { return static_cast<EVoiceResult>( 0 ); }

EVoiceResult COfflineUser::DecompressVoice(const void *pCompressed, uint32 cbCompressed, void *pDestBuffer, uint32 cbDestBufferSize, uint32 *nBytesWritten, uint32 nDesiredSampleRate) { return static_cast<EVoiceResult>( 0 ); }

uint32 COfflineUser::GetVoiceOptimalSampleRate() { return 0; }

HAuthTicket COfflineUser::GetAuthSessionTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket, const SteamNetworkingIdentity *pSteamNetworkingIdentity) { (void)pSteamNetworkingIdentity; const int sz = offline::BuildAuthTicket( pTicket, cbMaxTicket, true ); if ( pcbTicket ) *pcbTicket = sz > 0 ? static_cast<uint32>( sz ) : 0u; return sz > 0 ? static_cast<HAuthTicket>( 1 ) : k_HAuthTicketInvalid; }

HAuthTicket COfflineUser::GetAuthTicketForWebApi(const char *pchIdentity) { return static_cast<HAuthTicket>( 0 ); }

EBeginAuthSessionResult COfflineUser::BeginAuthSession(const void *pAuthTicket, int cbAuthTicket, CSteamID steamID) { return static_cast<EBeginAuthSessionResult>( 0 ); }

void COfflineUser::EndAuthSession(CSteamID steamID) { }

void COfflineUser::CancelAuthTicket(HAuthTicket hAuthTicket) { }

EUserHasLicenseForAppResult COfflineUser::UserHasLicenseForApp(CSteamID steamID, AppId_t appID) { (void)steamID; (void)appID; return k_EUserHasLicenseResultHasLicense; }

bool COfflineUser::BIsBehindNAT() { return false; }

void COfflineUser::AdvertiseGame(CSteamID steamIDGameServer, uint32 unIPServer, uint16 usPortServer) { }

SteamAPICall_t COfflineUser::RequestEncryptedAppTicket(void *pDataToInclude, int cbDataToInclude) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineUser::GetEncryptedAppTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket) { return false; }

int COfflineUser::GetGameBadgeLevel(int nSeries, bool bFoil) { (void)nSeries; (void)bFoil; return 1; }

int COfflineUser::GetPlayerSteamLevel() { return 1; }

SteamAPICall_t COfflineUser::RequestStoreAuthURL(const char *pchRedirectURL) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineUser::BIsPhoneVerified() { return true; }

bool COfflineUser::BIsTwoFactorEnabled() { return true; }

bool COfflineUser::BIsPhoneIdentifying() { return false; }

bool COfflineUser::BIsPhoneRequiringVerification() { return false; }

SteamAPICall_t COfflineUser::GetMarketEligibility() { return static_cast<SteamAPICall_t>( 0 ); }

SteamAPICall_t COfflineUser::GetDurationControl() { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineUser::BSetDurationControlOnlineState(EDurationControlOnlineState eNewState) { return false; }

const char * COfflineFriends::GetPersonaName() { return offline::PersonaName(); }

SteamAPICall_t COfflineFriends::SetPersonaName(const char *pchPersonaName) { return static_cast<SteamAPICall_t>( 0 ); }

EPersonaState COfflineFriends::GetPersonaState() { return k_EPersonaStateOnline; }

int COfflineFriends::GetFriendCount(int iFriendFlags) { (void)iFriendFlags; return offline::FriendCount(); }

CSteamID COfflineFriends::GetFriendByIndex(int iFriend, int iFriendFlags) { if ( iFriend < 0 ) return CSteamID(); const uint64_t id = offline::FriendByIndex( iFriend ); return CSteamID( static_cast<uint32>( id ), k_EUniversePublic, k_EAccountTypeIndividual ); }

EFriendRelationship COfflineFriends::GetFriendRelationship(CSteamID steamIDFriend) { return offline::IsFriend( steamIDFriend.ConvertToUint64() ) ? k_EFriendRelationshipFriend : k_EFriendRelationshipNone; }

EPersonaState COfflineFriends::GetFriendPersonaState(CSteamID steamIDFriend) { return k_EPersonaStateOnline; }

const char * COfflineFriends::GetFriendPersonaName(CSteamID steamIDFriend) { const uint64_t id = steamIDFriend.ConvertToUint64(); if ( id == offline::SteamID64() ) return offline::PersonaName(); const char* nick = offline::FriendNickname( id ); return nick ? nick : ""; }

bool COfflineFriends::GetFriendGamePlayed(CSteamID steamIDFriend, STEAM_OUT_STRUCT() FriendGameInfo_t *pFriendGameInfo) { return false; }

const char * COfflineFriends::GetFriendPersonaNameHistory(CSteamID steamIDFriend, int iPersonaName) { return nullptr; }

int COfflineFriends::GetFriendSteamLevel(CSteamID steamIDFriend) { return 0; }

const char * COfflineFriends::GetPlayerNickname(CSteamID steamIDPlayer) { (void)steamIDPlayer; return nullptr; }

int COfflineFriends::GetFriendsGroupCount() { return 0; }

FriendsGroupID_t COfflineFriends::GetFriendsGroupIDByIndex(int iFG) { return static_cast<FriendsGroupID_t>( 0 ); }

const char * COfflineFriends::GetFriendsGroupName(FriendsGroupID_t friendsGroupID) { return nullptr; }

int COfflineFriends::GetFriendsGroupMembersCount(FriendsGroupID_t friendsGroupID) { return 0; }

void COfflineFriends::GetFriendsGroupMembersList(FriendsGroupID_t friendsGroupID, STEAM_OUT_ARRAY_CALL(nMembersCount, GetFriendsGroupMembersCount, friendsGroupID ) CSteamID *pOutSteamIDMembers, int nMembersCount) { }

bool COfflineFriends::HasFriend(CSteamID steamIDFriend, int iFriendFlags) { return offline::IsFriend( steamIDFriend.ConvertToUint64() ); }

int COfflineFriends::GetClanCount() { return 0; }

CSteamID COfflineFriends::GetClanByIndex(int iClan) { return CSteamID(); }

const char * COfflineFriends::GetClanName(CSteamID steamIDClan) { return nullptr; }

const char * COfflineFriends::GetClanTag(CSteamID steamIDClan) { return nullptr; }

bool COfflineFriends::GetClanActivityCounts(CSteamID steamIDClan, int *pnOnline, int *pnInGame, int *pnChatting) { return false; }

SteamAPICall_t COfflineFriends::DownloadClanActivityCounts(STEAM_ARRAY_COUNT(cClansToRequest) CSteamID *psteamIDClans, int cClansToRequest) { return static_cast<SteamAPICall_t>( 0 ); }

int COfflineFriends::GetFriendCountFromSource(CSteamID steamIDSource) { return 0; }

CSteamID COfflineFriends::GetFriendFromSourceByIndex(CSteamID steamIDSource, int iFriend) { return CSteamID(); }

bool COfflineFriends::IsUserInSource(CSteamID steamIDUser, CSteamID steamIDSource) { return false; }

void COfflineFriends::SetInGameVoiceSpeaking(CSteamID steamIDUser, bool bSpeaking) { }

void COfflineFriends::ActivateGameOverlay(const char *pchDialog) { }

void COfflineFriends::ActivateGameOverlayToUser(const char *pchDialog, CSteamID steamID) { }

void COfflineFriends::ActivateGameOverlayToWebPage(const char *pchURL, EActivateGameOverlayToWebPageMode eMode) { }

void COfflineFriends::ActivateGameOverlayToStore(AppId_t nAppID, EOverlayToStoreFlag eFlag) { }

void COfflineFriends::SetPlayedWith(CSteamID steamIDUserPlayedWith) { }

void COfflineFriends::ActivateGameOverlayInviteDialog(CSteamID steamIDLobby) { }

int COfflineFriends::GetSmallFriendAvatar(CSteamID steamIDFriend) { const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id ); return offline::FriendAvatarHandle( id, 0 ); }

int COfflineFriends::GetMediumFriendAvatar(CSteamID steamIDFriend) { const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id ); return offline::FriendAvatarHandle( id, 1 ); }

int COfflineFriends::GetLargeFriendAvatar(CSteamID steamIDFriend) { const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id ); return offline::FriendAvatarHandle( id, 2 ); }

bool COfflineFriends::RequestUserInformation(CSteamID steamIDUser, bool bRequireNameOnly) { return false; }

SteamAPICall_t COfflineFriends::RequestClanOfficerList(CSteamID steamIDClan) { return static_cast<SteamAPICall_t>( 0 ); }

CSteamID COfflineFriends::GetClanOwner(CSteamID steamIDClan) { return CSteamID(); }

int COfflineFriends::GetClanOfficerCount(CSteamID steamIDClan) { return 0; }

CSteamID COfflineFriends::GetClanOfficerByIndex(CSteamID steamIDClan, int iOfficer) { return CSteamID(); }

uint32 COfflineFriends::GetUserRestrictions() { return 0; }

bool COfflineFriends::SetRichPresence(const char *pchKey, const char *pchValue) { return offline::SetRichPresence( pchKey, pchValue ); }

void COfflineFriends::ClearRichPresence() { offline::ClearRichPresence(); }

const char * COfflineFriends::GetFriendRichPresence(CSteamID steamIDFriend, const char *pchKey) { (void)steamIDFriend; return offline::GetRichPresence( pchKey ); }

int COfflineFriends::GetFriendRichPresenceKeyCount(CSteamID steamIDFriend) { (void)steamIDFriend; return offline::RichPresenceKeyCount(); }

const char * COfflineFriends::GetFriendRichPresenceKeyByIndex(CSteamID steamIDFriend, int iKey) { (void)steamIDFriend; return offline::RichPresenceKeyByIndex( iKey ); }

void COfflineFriends::RequestFriendRichPresence(CSteamID steamIDFriend) { }

bool COfflineFriends::InviteUserToGame(CSteamID steamIDFriend, const char *pchConnectString) { return false; }

int COfflineFriends::GetCoplayFriendCount() { return 0; }

CSteamID COfflineFriends::GetCoplayFriend(int iCoplayFriend) { return CSteamID(); }

int COfflineFriends::GetFriendCoplayTime(CSteamID steamIDFriend) { return 0; }

AppId_t COfflineFriends::GetFriendCoplayGame(CSteamID steamIDFriend) { return static_cast<AppId_t>( 0 ); }

SteamAPICall_t COfflineFriends::JoinClanChatRoom(CSteamID steamIDClan) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineFriends::LeaveClanChatRoom(CSteamID steamIDClan) { return false; }

int COfflineFriends::GetClanChatMemberCount(CSteamID steamIDClan) { return 0; }

CSteamID COfflineFriends::GetChatMemberByIndex(CSteamID steamIDClan, int iUser) { return CSteamID(); }

bool COfflineFriends::SendClanChatMessage(CSteamID steamIDClanChat, const char *pchText) { return false; }

int COfflineFriends::GetClanChatMessage(CSteamID steamIDClanChat, int iMessage, void *prgchText, int cchTextMax, EChatEntryType *peChatEntryType, STEAM_OUT_STRUCT() CSteamID *psteamidChatter) { return 0; }

bool COfflineFriends::IsClanChatAdmin(CSteamID steamIDClanChat, CSteamID steamIDUser) { return false; }

bool COfflineFriends::IsClanChatWindowOpenInSteam(CSteamID steamIDClanChat) { return false; }

bool COfflineFriends::OpenClanChatWindowInSteam(CSteamID steamIDClanChat) { return false; }

bool COfflineFriends::CloseClanChatWindowInSteam(CSteamID steamIDClanChat) { return false; }

bool COfflineFriends::SetListenForFriendsMessages(bool bInterceptEnabled) { return false; }

bool COfflineFriends::ReplyToFriendMessage(CSteamID steamIDFriend, const char *pchMsgToSend) { return false; }

int COfflineFriends::GetFriendMessage(CSteamID steamIDFriend, int iMessageID, void *pvData, int cubData, EChatEntryType *peChatEntryType) { return 0; }

SteamAPICall_t COfflineFriends::GetFollowerCount(CSteamID steamID) { return static_cast<SteamAPICall_t>( 0 ); }

SteamAPICall_t COfflineFriends::IsFollowing(CSteamID steamID) { return static_cast<SteamAPICall_t>( 0 ); }

SteamAPICall_t COfflineFriends::EnumerateFollowingList(uint32 unStartIndex) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineFriends::IsClanPublic(CSteamID steamIDClan) { return false; }

bool COfflineFriends::IsClanOfficialGameGroup(CSteamID steamIDClan) { return false; }

int COfflineFriends::GetNumChatsWithUnreadPriorityMessages() { return 0; }

void COfflineFriends::ActivateGameOverlayRemotePlayTogetherInviteDialog(CSteamID steamIDLobby) { }

bool COfflineFriends::RegisterProtocolInOverlayBrowser(const char *pchProtocol) { return false; }

void COfflineFriends::ActivateGameOverlayInviteDialogConnectString(const char *pchConnectString) { }

SteamAPICall_t COfflineFriends::RequestEquippedProfileItems(CSteamID steamID) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineFriends::BHasEquippedProfileItem(CSteamID steamID, ECommunityProfileItemType itemType) { return false; }

const char * COfflineFriends::GetProfileItemPropertyString(CSteamID steamID, ECommunityProfileItemType itemType, ECommunityProfileItemProperty prop) { return nullptr; }

uint32 COfflineFriends::GetProfileItemPropertyUint(CSteamID steamID, ECommunityProfileItemType itemType, ECommunityProfileItemProperty prop) { return 0; }

uint32 COfflineUtils::GetSecondsSinceAppActive() { return 0; }

uint32 COfflineUtils::GetSecondsSinceComputerActive() { return 0; }

EUniverse COfflineUtils::GetConnectedUniverse() { return k_EUniversePublic; }

uint32 COfflineUtils::GetServerRealTime() { return static_cast<uint32>( time( nullptr ) ); }

const char * COfflineUtils::GetIPCountry() { return "RU"; }

bool COfflineUtils::GetImageSize(int iImage, uint32 *pnWidth, uint32 *pnHeight) { return offline::GetImageSize( iImage, pnWidth, pnHeight ); }

bool COfflineUtils::GetImageRGBA(int iImage, uint8 *pubDest, int nDestBufferSize) { return offline::GetImageRGBA( iImage, pubDest, nDestBufferSize ); }

bool COfflineUtils::GetCSERIPPort(uint32 *unIP, uint16 *usPort) { return false; }

uint8 COfflineUtils::GetCurrentBatteryPower() { return 255; }

uint32 COfflineUtils::GetAppID() { return offline::AppID(); }

void COfflineUtils::SetOverlayNotificationPosition(ENotificationPosition eNotificationPosition) { }

bool COfflineUtils::IsAPICallCompleted(SteamAPICall_t hSteamAPICall, bool *pbFailed) { return false; }

ESteamAPICallFailure COfflineUtils::GetAPICallFailureReason(SteamAPICall_t hSteamAPICall) { return static_cast<ESteamAPICallFailure>( 0 ); }

bool COfflineUtils::GetAPICallResult(SteamAPICall_t hSteamAPICall, void *pCallback, int cubCallback, int iCallbackExpected, bool *pbFailed) { return false; }

void COfflineUtils::RunFrame() { }

uint32 COfflineUtils::GetIPCCallCount() { return 0; }

void COfflineUtils::SetWarningMessageHook(SteamAPIWarningMessageHook_t pFunction) { }

bool COfflineUtils::IsOverlayEnabled() { return false; }

bool COfflineUtils::BOverlayNeedsPresent() { return false; }

SteamAPICall_t COfflineUtils::CheckFileSignature(const char *szFileName) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineUtils::ShowGamepadTextInput(EGamepadTextInputMode eInputMode, EGamepadTextInputLineMode eLineInputMode, const char *pchDescription, uint32 unCharMax, const char *pchExistingText) { return false; }

uint32 COfflineUtils::GetEnteredGamepadTextLength() { return 0; }

bool COfflineUtils::GetEnteredGamepadTextInput(char *pchText, uint32 cchText) { return false; }

const char * COfflineUtils::GetSteamUILanguage() { return offline::Language(); }

bool COfflineUtils::IsSteamRunningInVR() { return false; }

void COfflineUtils::SetOverlayNotificationInset(int nHorizontalInset, int nVerticalInset) { }

bool COfflineUtils::IsSteamInBigPictureMode() { return false; }

void COfflineUtils::StartVRDashboard() { }

bool COfflineUtils::IsVRHeadsetStreamingEnabled() { return false; }

void COfflineUtils::SetVRHeadsetStreamingEnabled(bool bEnabled) { }

bool COfflineUtils::IsSteamChinaLauncher() { return false; }

bool COfflineUtils::InitFilterText(uint32 unFilterOptions) { return false; }

int COfflineUtils::FilterText(ETextFilteringContext eContext, CSteamID sourceSteamID, const char *pchInputMessage, char *pchOutFilteredText, uint32 nByteSizeOutFilteredText) { return 0; }

ESteamIPv6ConnectivityState COfflineUtils::GetIPv6ConnectivityState(ESteamIPv6ConnectivityProtocol eProtocol) { return static_cast<ESteamIPv6ConnectivityState>( 0 ); }

bool COfflineUtils::IsSteamRunningOnSteamDeck() { return false; }

bool COfflineUtils::ShowFloatingGamepadTextInput(EFloatingGamepadTextInputMode eKeyboardMode, int nTextFieldXPosition, int nTextFieldYPosition, int nTextFieldWidth, int nTextFieldHeight) { return false; }

void COfflineUtils::SetGameLauncherMode(bool bLauncherMode) { }

bool COfflineUtils::DismissFloatingGamepadTextInput() { return false; }

bool COfflineApps::BIsSubscribed() { return true; }

bool COfflineApps::BIsLowViolence() { return false; }

bool COfflineApps::BIsCybercafe() { return false; }

bool COfflineApps::BIsVACBanned() { return false; }

const char * COfflineApps::GetCurrentGameLanguage() { return offline::Language(); }

const char * COfflineApps::GetAvailableGameLanguages() { return offline::Language(); }

bool COfflineApps::BIsSubscribedApp(AppId_t appID) { (void)appID; return true; }

bool COfflineApps::BIsDlcInstalled(AppId_t appID) { (void)appID; return true; }

uint32 COfflineApps::GetEarliestPurchaseUnixTime(AppId_t nAppID) { return 0; }

bool COfflineApps::BIsSubscribedFromFreeWeekend() { return false; }

int COfflineApps::GetDLCCount() { return 0; }

bool COfflineApps::BGetDLCDataByIndex(int iDLC, AppId_t *pAppID, bool *pbAvailable, char *pchName, int cchNameBufferSize) { return false; }

void COfflineApps::InstallDLC(AppId_t nAppID) { }

void COfflineApps::UninstallDLC(AppId_t nAppID) { }

void COfflineApps::RequestAppProofOfPurchaseKey(AppId_t nAppID) { }

bool COfflineApps::GetCurrentBetaName(char *pchName, int cchNameBufferSize) { (void)pchName; (void)cchNameBufferSize; return false; }

bool COfflineApps::MarkContentCorrupt(bool bMissingFilesOnly) { return false; }

uint32 COfflineApps::GetInstalledDepots(AppId_t appID, DepotId_t *pvecDepots, uint32 cMaxDepots) { return 0; }

uint32 COfflineApps::GetAppInstallDir(AppId_t appID, char *pchFolder, uint32 cchFolderBufferSize) { (void)appID; if ( pchFolder && cchFolderBufferSize > 0 ) { _snprintf_s( pchFolder, cchFolderBufferSize, _TRUNCATE, "." ); return 1; } return 0; }

bool COfflineApps::BIsAppInstalled(AppId_t appID) { (void)appID; return true; }

CSteamID COfflineApps::GetAppOwner() { return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }

const char * COfflineApps::GetLaunchQueryParam(const char *pchKey) { return nullptr; }

bool COfflineApps::GetDlcDownloadProgress(AppId_t nAppID, uint64 *punBytesDownloaded, uint64 *punBytesTotal) { return false; }

int COfflineApps::GetAppBuildId() { return 10210; }

void COfflineApps::RequestAllProofOfPurchaseKeys() { }

SteamAPICall_t COfflineApps::GetFileDetails(const char* pszFileName) { return static_cast<SteamAPICall_t>( 0 ); }

int COfflineApps::GetLaunchCommandLine(char *pszCommandLine, int cubCommandLine) { return 0; }

bool COfflineApps::BIsSubscribedFromFamilySharing() { return false; }

bool COfflineApps::BIsTimedTrial(uint32* punSecondsAllowed, uint32* punSecondsPlayed) { return false; }

bool COfflineApps::SetDlcContext(AppId_t nAppID) { return false; }

bool COfflineGameServer::InitGameServer(uint32 unIP, uint16 usGamePort, uint16 usQueryPort, uint32 unFlags, AppId_t nGameAppId, const char *pchVersionString) { offline_gs::Init( unIP, usGamePort, usQueryPort, unFlags, nGameAppId, pchVersionString ); return true; }

void COfflineGameServer::SetProduct(const char *pszProduct) { offline_gs::SetProduct( pszProduct ); }

void COfflineGameServer::SetGameDescription(const char *pszGameDescription) { offline_gs::SetGameDescription( pszGameDescription ); }

void COfflineGameServer::SetModDir(const char *pszModDir) { offline_gs::SetModDir( pszModDir ); }

void COfflineGameServer::SetDedicatedServer(bool bDedicated) { offline_gs::SetDedicatedServer( bDedicated ); }

void COfflineGameServer::LogOn(const char *pszToken) { }

void COfflineGameServer::LogOnAnonymous() { }

void COfflineGameServer::LogOff() { offline_gs::LogOff(); }

bool COfflineGameServer::BLoggedOn() { return true; }

bool COfflineGameServer::BSecure() { return false; }

CSteamID COfflineGameServer::GetSteamID() { return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }

bool COfflineGameServer::WasRestartRequested() { return false; }

void COfflineGameServer::SetMaxPlayerCount(int cPlayersMax) { offline_gs::SetMaxPlayerCount( cPlayersMax ); }

void COfflineGameServer::SetBotPlayerCount(int cBotplayers) { offline_gs::SetBotPlayerCount( cBotplayers ); }

void COfflineGameServer::SetServerName(const char *pszServerName) { offline_gs::SetServerName( pszServerName ); }

void COfflineGameServer::SetMapName(const char *pszMapName) { offline_gs::SetMapName( pszMapName ); }

void COfflineGameServer::SetPasswordProtected(bool bPasswordProtected) { offline_gs::SetPasswordProtected( bPasswordProtected ); }

void COfflineGameServer::SetSpectatorPort(uint16 unSpectatorPort) { }

void COfflineGameServer::SetSpectatorServerName(const char *pszSpectatorServerName) { }

void COfflineGameServer::ClearAllKeyValues() { offline_gs::ClearAllKeyValues(); }

void COfflineGameServer::SetKeyValue(const char *pKey, const char *pValue) { offline_gs::SetKeyValue( pKey, pValue ); }

void COfflineGameServer::SetGameTags(const char *pchGameTags) { }

void COfflineGameServer::SetGameData(const char *pchGameData) { }

void COfflineGameServer::SetRegion(const char *pszRegion) { }

void COfflineGameServer::SetAdvertiseServerActive(bool bActive) { offline_gs::SetAdvertiseServerActive( bActive ); }

HAuthTicket COfflineGameServer::GetAuthSessionTicket(void *pTicket, int cbMaxTicket, uint32 *pcbTicket, const SteamNetworkingIdentity *pSnid) { (void)pSnid; const int sz = offline::BuildAuthTicket( pTicket, cbMaxTicket, true ); if ( pcbTicket ) *pcbTicket = sz > 0 ? static_cast<uint32>( sz ) : 0u; return sz > 0 ? static_cast<HAuthTicket>( 1 ) : k_HAuthTicketInvalid; }

EBeginAuthSessionResult COfflineGameServer::BeginAuthSession(const void *pAuthTicket, int cbAuthTicket, CSteamID steamID) { (void)pAuthTicket; (void)cbAuthTicket; (void)steamID; return k_EBeginAuthSessionResultOK; }

void COfflineGameServer::EndAuthSession(CSteamID steamID) { }

void COfflineGameServer::CancelAuthTicket(HAuthTicket hAuthTicket) { }

EUserHasLicenseForAppResult COfflineGameServer::UserHasLicenseForApp(CSteamID steamID, AppId_t appID) { (void)steamID; (void)appID; return k_EUserHasLicenseResultHasLicense; }

bool COfflineGameServer::RequestUserGroupStatus(CSteamID steamIDUser, CSteamID steamIDGroup) { return false; }

void COfflineGameServer::GetGameplayStats() { }

SteamAPICall_t COfflineGameServer::GetServerReputation() { return static_cast<SteamAPICall_t>( 0 ); }

SteamIPAddress_t COfflineGameServer::GetPublicIP() { return SteamIPAddress_t(); }

bool COfflineGameServer::HandleIncomingPacket(const void *pData, int cbData, uint32 srcIP, uint16 srcPort) { return offline_gs::HandleIncomingPacket( pData, cbData, srcIP, srcPort ); }

int COfflineGameServer::GetNextOutgoingPacket(void *pOut, int cbMaxOut, uint32 *pNetAdr, uint16 *pPort) { return offline_gs::GetNextOutgoingPacket( pOut, cbMaxOut, pNetAdr, pPort ); }

SteamAPICall_t COfflineGameServer::AssociateWithClan(CSteamID steamIDClan) { return static_cast<SteamAPICall_t>( 0 ); }

SteamAPICall_t COfflineGameServer::ComputeNewPlayerCompatibility(CSteamID steamIDNewPlayer) { return static_cast<SteamAPICall_t>( 0 ); }

bool COfflineGameServer::SendUserConnectAndAuthenticate_DEPRECATED(uint32 unIPClient, const void *pvAuthBlob, uint32 cubAuthBlobSize, CSteamID *pSteamIDUser) { (void)unIPClient; if ( pSteamIDUser ) { uint32_t version = 0, hash = 0; if ( pvAuthBlob && cubAuthBlobSize >= 8 ) { memcpy( &version, pvAuthBlob, sizeof( version ) ); memcpy( &hash, static_cast<const unsigned char *>( pvAuthBlob ) + 4, sizeof( hash ) ); } if ( version == 0x4Au && hash ) *pSteamIDUser = CSteamID( hash << 1, k_EUniversePublic, k_EAccountTypeIndividual ); else *pSteamIDUser = CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); offline_gs::UserConnected( pSteamIDUser->ConvertToUint64() ); } return true; }

CSteamID COfflineGameServer::CreateUnauthenticatedUserConnection() { return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }

void COfflineGameServer::SendUserDisconnect_DEPRECATED(CSteamID steamIDUser) { offline_gs::UserDisconnected( steamIDUser.ConvertToUint64() ); }

bool COfflineGameServer::BUpdateUserData(CSteamID steamIDUser, const char *pchPlayerName, uint32 uScore) { offline_gs::UpdateUserData( steamIDUser.ConvertToUint64(), pchPlayerName, uScore ); return true; }

void COfflineGameServer::SetMasterServerHeartbeatInterval_DEPRECATED(int iHeartbeatInterval) { }

void COfflineGameServer::ForceMasterServerHeartbeat_DEPRECATED() { }

HSteamListenSocket COfflineNetworkingSockets::CreateListenSocketIP(const SteamNetworkingIPAddr &localAddress, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamListenSocket>( 0 ); }

HSteamNetConnection COfflineNetworkingSockets::ConnectByIPAddress(const SteamNetworkingIPAddr &address, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamNetConnection>( 0 ); }

HSteamListenSocket COfflineNetworkingSockets::CreateListenSocketP2P(int nLocalVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamListenSocket>( 0 ); }

HSteamNetConnection COfflineNetworkingSockets::ConnectP2P(const SteamNetworkingIdentity &identityRemote, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamNetConnection>( 0 ); }

EResult COfflineNetworkingSockets::AcceptConnection(HSteamNetConnection hConn) { return static_cast<EResult>( 0 ); }

bool COfflineNetworkingSockets::CloseConnection(HSteamNetConnection hPeer, int nReason, const char *pszDebug, bool bEnableLinger) { return false; }

bool COfflineNetworkingSockets::CloseListenSocket(HSteamListenSocket hSocket) { return false; }

bool COfflineNetworkingSockets::SetConnectionUserData(HSteamNetConnection hPeer, int64 nUserData) { return false; }

int64 COfflineNetworkingSockets::GetConnectionUserData(HSteamNetConnection hPeer) { return 0; }

void COfflineNetworkingSockets::SetConnectionName(HSteamNetConnection hPeer, const char *pszName) { }

bool COfflineNetworkingSockets::GetConnectionName(HSteamNetConnection hPeer, char *pszName, int nMaxLen) { return false; }

EResult COfflineNetworkingSockets::SendMessageToConnection(HSteamNetConnection hConn, const void *pData, uint32 cbData, int nSendFlags, int64 *pOutMessageNumber) { return static_cast<EResult>( 0 ); }

void COfflineNetworkingSockets::SendMessages(int nMessages, SteamNetworkingMessage_t **pMessages, int64 *pOutMessageNumberOrResult, bool bDeleteFailedMessages) { }

EResult COfflineNetworkingSockets::FlushMessagesOnConnection(HSteamNetConnection hConn) { return static_cast<EResult>( 0 ); }

int COfflineNetworkingSockets::ReceiveMessagesOnConnection(HSteamNetConnection hConn, SteamNetworkingMessage_t **ppOutMessages, int nMaxMessages) { return 0; }

bool COfflineNetworkingSockets::GetConnectionInfo(HSteamNetConnection hConn, SteamNetConnectionInfo_t *pInfo) { return false; }

EResult COfflineNetworkingSockets::GetConnectionRealTimeStatus(HSteamNetConnection hConn, SteamNetConnectionRealTimeStatus_t *pStatus, int nLanes, SteamNetConnectionRealTimeLaneStatus_t *pLanes) { return static_cast<EResult>( 0 ); }

int COfflineNetworkingSockets::GetDetailedConnectionStatus(HSteamNetConnection hConn, char *pszBuf, int cbBuf) { return 0; }

bool COfflineNetworkingSockets::GetListenSocketAddress(HSteamListenSocket hSocket, SteamNetworkingIPAddr *address) { return false; }

bool COfflineNetworkingSockets::CreateSocketPair(HSteamNetConnection *pOutConnection1, HSteamNetConnection *pOutConnection2, bool bUseNetworkLoopback, const SteamNetworkingIdentity *pPeerIdentity1, const SteamNetworkingIdentity *pPeerIdentity2) { return false; }

EResult COfflineNetworkingSockets::ConfigureConnectionLanes(HSteamNetConnection hConn, int nNumLanes, const int *pLanePriorities, const uint16 *pLaneWeights) { return static_cast<EResult>( 0 ); }

bool COfflineNetworkingSockets::GetIdentity(SteamNetworkingIdentity *pIdentity) { return false; }

ESteamNetworkingAvailability COfflineNetworkingSockets::InitAuthentication() { return static_cast<ESteamNetworkingAvailability>( 0 ); }

ESteamNetworkingAvailability COfflineNetworkingSockets::GetAuthenticationStatus(SteamNetAuthenticationStatus_t *pDetails) { return static_cast<ESteamNetworkingAvailability>( 0 ); }

HSteamNetPollGroup COfflineNetworkingSockets::CreatePollGroup() { return static_cast<HSteamNetPollGroup>( 0 ); }

bool COfflineNetworkingSockets::DestroyPollGroup(HSteamNetPollGroup hPollGroup) { return false; }

bool COfflineNetworkingSockets::SetConnectionPollGroup(HSteamNetConnection hConn, HSteamNetPollGroup hPollGroup) { return false; }

int COfflineNetworkingSockets::ReceiveMessagesOnPollGroup(HSteamNetPollGroup hPollGroup, SteamNetworkingMessage_t **ppOutMessages, int nMaxMessages) { return 0; }

bool COfflineNetworkingSockets::ReceivedRelayAuthTicket(const void *pvTicket, int cbTicket, SteamDatagramRelayAuthTicket *pOutParsedTicket) { return false; }

int COfflineNetworkingSockets::FindRelayAuthTicketForServer(const SteamNetworkingIdentity &identityGameServer, int nRemoteVirtualPort, SteamDatagramRelayAuthTicket *pOutParsedTicket) { return 0; }

HSteamNetConnection COfflineNetworkingSockets::ConnectToHostedDedicatedServer(const SteamNetworkingIdentity &identityTarget, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamNetConnection>( 0 ); }

uint16 COfflineNetworkingSockets::GetHostedDedicatedServerPort() { return 0; }

SteamNetworkingPOPID COfflineNetworkingSockets::GetHostedDedicatedServerPOPID() { return static_cast<SteamNetworkingPOPID>( 0 ); }

EResult COfflineNetworkingSockets::GetHostedDedicatedServerAddress(SteamDatagramHostedAddress *pRouting) { return static_cast<EResult>( 0 ); }

HSteamListenSocket COfflineNetworkingSockets::CreateHostedDedicatedServerListenSocket(int nLocalVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamListenSocket>( 0 ); }

EResult COfflineNetworkingSockets::GetGameCoordinatorServerLogin(SteamDatagramGameCoordinatorServerLogin *pLoginInfo, int *pcbSignedBlob, void *pBlob) { return static_cast<EResult>( 0 ); }

HSteamNetConnection COfflineNetworkingSockets::ConnectP2PCustomSignaling(ISteamNetworkingConnectionSignaling *pSignaling, const SteamNetworkingIdentity *pPeerIdentity, int nRemoteVirtualPort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamNetConnection>( 0 ); }

bool COfflineNetworkingSockets::ReceivedP2PCustomSignal(const void *pMsg, int cbMsg, ISteamNetworkingSignalingRecvContext *pContext) { return false; }

bool COfflineNetworkingSockets::GetCertificateRequest(int *pcbBlob, void *pBlob, SteamNetworkingErrMsg &errMsg) { return false; }

bool COfflineNetworkingSockets::SetCertificate(const void *pCertificate, int cbCertificate, SteamNetworkingErrMsg &errMsg) { return false; }

void COfflineNetworkingSockets::ResetIdentity(const SteamNetworkingIdentity *pIdentity) { }

void COfflineNetworkingSockets::RunCallbacks() { }

bool COfflineNetworkingSockets::BeginAsyncRequestFakeIP(int nNumPorts) { (void)nNumPorts; return true; }

void COfflineNetworkingSockets::GetFakeIP(int idxFirstPort, SteamNetworkingFakeIPResult_t *pInfo) { if ( pInfo ) { memset( pInfo, 0, sizeof( *pInfo ) ); pInfo->m_eResult = k_EResultBusy; } }

HSteamListenSocket COfflineNetworkingSockets::CreateListenSocketP2PFakeIP(int idxFakePort, int nOptions, const SteamNetworkingConfigValue_t *pOptions) { return static_cast<HSteamListenSocket>( 0 ); }

EResult COfflineNetworkingSockets::GetRemoteFakeIPForConnection(HSteamNetConnection hConn, SteamNetworkingIPAddr *pOutAddr) { return static_cast<EResult>( 0 ); }

ISteamNetworkingFakeUDPPort * COfflineNetworkingSockets::CreateFakeUDPPort(int idxFakeServerPort) { return nullptr; }

