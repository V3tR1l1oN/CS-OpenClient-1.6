#pragma once

#include "TaskFrame.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class CServerListResponse;
class CServerCountryFlags;

namespace vgui2
{
class Button;
class CheckButton;
class ComboBox;
class Label;
class ListPanel;
class Menu;
class TextEntry;
}

class CServerBrowserDialog : public CTaskFrame
{
	DECLARE_CLASS_SIMPLE( CServerBrowserDialog, CTaskFrame );

public:
	CServerBrowserDialog( vgui2::Panel* parent );
	~CServerBrowserDialog() override;

	void Activate() override;
	void OnClose() override;
	void OnPlayersComplete( bool responded );
	void OnRulesComplete( bool responded );
	void OnPingFailed();
	void ApplyServerInfo( const char* name, const char* map, int players, int maxPlayers, int ping );
	void ConnectAddress( const char* address );
	void PickRandomServer();
	void ShowFriends();

protected:
	void OnCommand( const char* command ) override;
	void PerformLayout() override;
	void ApplySchemeSettings( vgui2::IScheme* scheme ) override;
	void OnThink() override;
	MESSAGE_FUNC( OnItemSelected, "ItemSelected" );
	MESSAGE_FUNC( OnItemDoubleClicked, "ItemDoubleClicked" );
	MESSAGE_FUNC_INT( OnOpenContextMenu, "OpenContextMenu", itemID );
	MESSAGE_FUNC( OnTextChanged, "TextChanged" );
	MESSAGE_FUNC( ApplyFilters, "CheckButtonChecked" );

private:
	friend class CServerListResponse;

	enum class Tab { Internet, Favorites, History, LAN, Friends };
	void SelectTab( Tab tab );
	void Refresh();
	void StopRefresh();
	bool SelectRandomServer();
	void ReleaseRequest();
	void CancelInfoQueries();
	void AddServer( const char* address, const char* name = "", const char* map = "",
		int players = -1, int maxPlayers = -1, int ping = -1, const char* tags = "",
		bool password = false, int bots = 0, unsigned short queryPort = 0, unsigned resolvedIP = 0 );
	void ConnectSelected();
	void RememberAddress( std::vector<std::string>& list, const char* address, int cap );
	void SaveServerLists();
	void LoadServerLists();
	void ShowSavedList( const std::vector<std::string>& list, const char* title );
	void ShowFriendsList();
	void ViewPlayers();
	void ToggleFilters();
	void UpdateFilterVisibility();
	bool PassesFilters( KeyValues* server ) const;
	bool IsDiscoveryTab() const;
	void ServerResponded( void* request, int server );
	void RefreshComplete( void* request, int response );

	void* m_pMatchmaking;
	void* m_request;
	CServerListResponse* m_pResponse;
	Tab m_currentTab = Tab::Internet;
	bool m_hasOpened = false;
	bool m_pickRandomPending = false;

	vgui2::Button* m_pInternet;
	vgui2::Button* m_pFavoritesTab;
	vgui2::Button* m_pHistoryTab;
	vgui2::Button* m_pLAN;
	vgui2::Button* m_pFriendsTab;
	vgui2::Button* m_pRefresh;
	vgui2::Button* m_pStop;
	vgui2::Button* m_pConnect;
	vgui2::Button* m_pAddServer;
	vgui2::Panel* m_pFilterSurface = nullptr;
	vgui2::Button* m_pFilters;
	vgui2::Button* m_pSettings;
	vgui2::CheckButton* m_pFilterNotFull;
	vgui2::CheckButton* m_pFilterHasPlayers;
	vgui2::CheckButton* m_pFilterNoPassword;
	vgui2::ComboBox* m_pPingFilter;
	vgui2::ComboBox* m_pRegionFilter;
	vgui2::TextEntry* m_pMapFilter;
	vgui2::Label* m_pMapLabel;
	vgui2::Label* m_pPingLabel;
	vgui2::Label* m_pRegionLabel;
	vgui2::Label* m_pFilterSummary;
	vgui2::Label* m_pAddressLabel;
	vgui2::Label* m_pStatus;
	vgui2::TextEntry* m_pAddress;
	vgui2::Panel* m_pListPage;
	vgui2::ListPanel* m_pServerList;
	int m_passwordIcon = 0;
	int m_displayedCount = -1;
	std::unique_ptr<CServerCountryFlags> m_countryFlags;
	vgui2::Menu* m_pContextMenu;
	vgui2::Menu* m_pSettingsMenu;
	bool m_bFiltersVisible = false;
	std::vector<std::string> m_favorites;
	std::vector<std::string> m_history;
	std::unordered_map<std::string, unsigned short> m_queryPorts;
	std::unordered_map<std::string, std::wstring> m_friendNames;
	int m_playerQuery = -1;
	int m_pingQuery = -1;
	int m_rulesQuery = -1;
	int m_infoItem = -1;
	int m_ping50Item = -1;
	int m_ping100Item = -1;
	int m_ping250Item = -1;
	int m_regionalItem = -1;
};
