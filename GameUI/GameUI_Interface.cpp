//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Implements all the functions exported by the GameUI dll
//
// $NoKeywords: $
//=============================================================================

#include "GameUI_Interface.h"
#include "BasePanel.h"
#include "CareerGame.h"
#include "LoadingDialog.h"
#include "ModInfo.h"
#include "Sys_Utils.h"
#include "Taskbar.h"
#include "VGuiSystemModuleLoader.h"
#include "common/ienginevgui.h"

#include "IBaseUI.h"
#include "igameuifuncs.h"
#include "cl_dll/IGameClientExports.h"
#include "vgui/ILocalize.h"
#include "vgui/ISurface.h"
#include "vgui/ISystem.h"
#include "vgui/IVGui.h"
#include "vgui/KeyValues.h"
#include "vgui_controls/Controls.h"
#include "../engine/controls.h"
#include "wrect.h"
#include "cl_dll.h"
#include "FileSystem.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include "TestScriptController.h"
#endif

#ifdef GetCurrentTime
#undef GetCurrentTime
#endif

#ifndef _WIN32
#include <strings.h>
#define stricmp strcasecmp
#define strnicmp strncasecmp
#endif

cl_enginefunc_t gEngfuncs;
cl_enginefuncs_s* engine;
CTaskbar* g_pTaskbar;
CGameUI* g_pGameUI;
IEngineVGui* g_pEngineVGUI;
IGameClientExports* g_pGameClientExports;
IFriendsUser* g_pFriendsUser;
IBaseSystem* g_pSystemWrapper;
IBaseUI* baseuifuncs;
IGameUIFuncs* gameuifuncs;
vgui2::ISurface* enginesurfacefuncs;
static CBasePanel* staticPanel;
vgui2::DHANDLE<CLoadingDialog> g_hLoadingDialog;

CGameUI g_GameUI;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameUI, IGameUI, "GameUI007", g_GameUI );

IEngineVGui* EngineVGUI()
{
	return g_pEngineVGUI;
}

#ifndef _WIN32
void RunVguiTestScript()
{
}

void CGameUI::RunVguiTestScript( const char* filename )
{
	if ( !m_hTestScriptController.Get() )
		m_hTestScriptController = new vgui2::TestScriptController;
	m_hTestScriptController.Get()->ExecuteScript( filename );
}
#endif

#ifdef _WIN32
static WHANDLE g_hMutex;
static WHANDLE g_hWaitMutex;

static int __stdcall EnumFunc( WHANDLE window, int )
{
	unsigned int message = Sys_RegisterWindowMessage( "ShutdownValvePlatform" );
	Sys_PostMessage( window, message, 0, 1 );
	return 1;
}
#endif

//-----------------------------------------------------------------------------
// Purpose: singleton accessor
//-----------------------------------------------------------------------------
CGameUI* GameUI()
{
	return &g_GameUI;
}

IGameClientExports* GameClientExports()
{
	return g_pGameClientExports;
}

#ifdef _MSC_VER
#pragma warning( suppress: 26495 )
#endif
//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CGameUI::CGameUI()
{
	m_iGameIP = 0;
	m_bTryingToLoadTracker = false;
	g_pGameUI = this;
	m_iGamePort = 0;
	m_flProgressStartTime = 0;
	m_pszCurrentProgressType = "";
	m_bActivatedUI = false;
	m_bIsRunningOnDeck = false;
}

//-----------------------------------------------------------------------------
// Purpose: Destructor
//-----------------------------------------------------------------------------
CGameUI::~CGameUI()
{
	g_pGameUI = NULL;
}

void CGameUI::Initialize( CreateInterfaceFn* factories, int count )
{
//	TRACE_FUNCTION("CGameUI::Initialize");
	CreateInterfaceFn engineFactory = factories[0];
	CreateInterfaceFn clientFactory = count > 5 ? factories[5] : NULL;
	m_iNumFactories = count;
	m_FactoryList[0] = Sys_GetFactoryThis();
	m_FactoryList[1] = engineFactory;
	m_FactoryList[2] = factories[1];
	m_FactoryList[3] = factories[2];
	m_FactoryList[4] = clientFactory;
	vgui2::VGuiControls_Init( "GameUI", m_FactoryList, count );
	vgui2::localize()->AddFile( vgui2::filesystem(), "resource/gameui_%language%.txt" );
	staticPanel = new CBasePanel;
	staticPanel->SetBounds( 0, 0, 400, 300 );
	staticPanel->SetPaintBorderEnabled( false );
	staticPanel->SetPaintBackgroundEnabled( true );
	staticPanel->SetPaintEnabled( false );
	staticPanel->SetVisible( true );
	staticPanel->SetMouseInputEnabled( false );
	staticPanel->SetKeyBoardInputEnabled( false );
	g_pEngineVGUI = (IEngineVGui*)engineFactory( "VEngineVGui001", NULL );
	if ( g_pEngineVGUI )
		staticPanel->SetParent( g_pEngineVGUI->GetPanel( PANEL_GAMEUIDLL ) );
	gameuifuncs = (IGameUIFuncs*)engineFactory( "VENGINE_GAMEUIFUNCS_VERSION001", NULL );
	enginesurfacefuncs = (vgui2::ISurface*)engineFactory( "VGUI_Surface026", NULL );
	baseuifuncs = (IBaseUI*)engineFactory( "BaseUI001", NULL );
	if ( clientFactory )
		g_pGameClientExports = (IGameClientExports*)clientFactory( "GameClientExports001", NULL );
	m_flRetryPlatformReleaseMessageTime = 0;
}

void CGameUI::Start( cl_enginefuncs_s* engineFunctions, int, IBaseSystem* system )
{
//	TRACE_FUNCTION("CGameUI::Start");
//	m_pMaster = NULL;
	m_pMaster = NULL;
	memcpy( &gEngfuncs, engineFunctions, sizeof( gEngfuncs ) );
	g_pSystemWrapper = system;
	engine = &gEngfuncs;
	ModInfo()->LoadCurrentGameInfo();
	strncpy( m_szPlatformDir, "platform", sizeof( m_szPlatformDir ) );
	// setup config file directory
	char configDir[512];
	strcpy( configDir, m_szPlatformDir );
#ifdef _WIN32
	strcat( configDir, "\\" );
#else
	strcat( configDir, "/" );
#endif
	strcat( configDir, "config" );
	vgui2::filesystem()->AddSearchPath( configDir, "CONFIG" );
#ifdef _WIN32
#ifdef _MSC_VER
#pragma warning( suppress: 6031 )
#endif
	_mkdir( configDir );
#else
	mkdir( configDir, 0777 );
#endif
	vgui2::ivgui()->DPrintf( "Platform config directory: %s\n", configDir );
	vgui2::system()->SetUserConfigFile( "InGameDialogConfig.vdf", "CONFIG" );
	vgui2::localize()->AddFile( vgui2::filesystem(), "resource/platform_%language%.txt" );
	vgui2::localize()->AddFile( vgui2::filesystem(), "resource/vgui_%language%.txt" );
	if ( !stricmp( vgui2::surface()->GetLanguage(), "russian" ) )
	{
		// These controls are absent from older Russian resource packs.
		const struct { const char* name; const wchar_t* english; const wchar_t* russian; } strings[] = {
			{ "GameUI_Content", L"Content", L"\u041a\u043e\u043d\u0442\u0435\u043d\u0442" },
			{ "GameUI_ContentRestart", L"Note: changing some content options will cause the game to exit and restart.", L"\u041d\u0435\u043a\u043e\u0442\u043e\u0440\u044b\u0435 \u0438\u0437\u043c\u0435\u043d\u0435\u043d\u0438\u044f \u0432\u0441\u0442\u0443\u043f\u044f\u0442 \u0432 \u0441\u0438\u043b\u0443 \u043f\u043e\u0441\u043b\u0435 \u043f\u0435\u0440\u0435\u0437\u0430\u043f\u0443\u0441\u043a\u0430 \u0438\u0433\u0440\u044b." },
			{ "GameUI_ColorPrimary", L"Primary", L"\u041e\u0441\u043d\u043e\u0432\u043d\u043e\u0439" },
			{ "GameUI_ColorSecondary", L"Secondary", L"\u0414\u043e\u043f\u043e\u043b\u043d\u0438\u0442\u0435\u043b\u044c\u043d\u044b\u0439" },
			{ "GameUI_WidescreenFOV", L"Allow widescreen Field of View", L"\u0428\u0438\u0440\u043e\u043a\u043e\u044d\u043a\u0440\u0430\u043d\u043d\u044b\u0439 \u0443\u0433\u043e\u043b \u043e\u0431\u0437\u043e\u0440\u0430" },
		};
		for ( const auto& entry : strings )
		{
			const wchar_t* value = vgui2::localize()->Find( entry.name );
			if ( !value || !wcscmp( value, entry.english ) )
				vgui2::localize()->AddString( entry.name, const_cast<wchar_t*>( entry.russian ), "GameUI" );
		}
	}
	// Standalone builds may lack the platform localization files used by the loading dialogs.
	const bool russian = !stricmp( vgui2::surface()->GetLanguage(), "russian" );
	const struct { const char* token; const wchar_t* english; const wchar_t* russian; } loadingText[] = {
		{ "CS16_Customization", L"Customization", L"\u041a\u0430\u0441\u0442\u043e\u043c\u0438\u0437\u0430\u0446\u0438\u044f" },
		{ "CS16_Password", L"VIP/Admin access password", L"\u041f\u0430\u0440\u043e\u043b\u044c \u0434\u043b\u044f VIP/Admin \u0434\u043e\u0441\u0442\u0443\u043f\u0430" },
		{ "CS16_Radar", L"Radar", L"\u0420\u0430\u0434\u0430\u0440" },
		{ "CS16_ConsoleColors", L"Colors and background", L"\u0426\u0432\u0435\u0442\u0430 \u0438 \u0444\u043e\u043d" },
		{ "CS16_ConsoleTypography", L"Font", L"\u0428\u0440\u0438\u0444\u0442" },
		{ "CS16_ConsoleBehavior", L"Behavior", L"\u041f\u043e\u0432\u0435\u0434\u0435\u043d\u0438\u0435" },
		{ "CS16_ConsoleFrame", L"Window frame", L"\u0420\u0430\u043c\u043a\u0430 \u043e\u043a\u043d\u0430" },
		{ "CS16_ConsoleBackground", L"Output background", L"\u0424\u043e\u043d \u0432\u044b\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleText", L"Output text", L"\u0422\u0435\u043a\u0441\u0442 \u0432\u044b\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleDebug", L"Debug text", L"\u041e\u0442\u043b\u0430\u0434\u043e\u0447\u043d\u044b\u0439 \u0442\u0435\u043a\u0441\u0442" },
		{ "CS16_ConsoleInputBackground", L"Input background", L"\u0424\u043e\u043d \u0441\u0442\u0440\u043e\u043a\u0438 \u0432\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleInputText", L"Input text", L"\u0422\u0435\u043a\u0441\u0442 \u0432\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleOpacity", L"Background opacity", L"\u041d\u0435\u043f\u0440\u043e\u0437\u0440\u0430\u0447\u043d\u043e\u0441\u0442\u044c \u0444\u043e\u043d\u0430" },
		{ "CS16_ConsoleFontSize", L"Font size offset", L"\u0420\u0430\u0437\u043c\u0435\u0440 \u0448\u0440\u0438\u0444\u0442\u0430" },
		{ "CS16_ConsoleMonospace", L"Monospace font", L"\u041c\u043e\u043d\u043e\u0448\u0438\u0440\u0438\u043d\u043d\u044b\u0439 \u0448\u0440\u0438\u0444\u0442" },
		{ "CS16_ConsoleScrollback", L"Output scrolling", L"\u041f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0430 \u0432\u044b\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleSuggestions", L"Command suggestions", L"\u041f\u043e\u0434\u0441\u043a\u0430\u0437\u043a\u0438 \u043a\u043e\u043c\u0430\u043d\u0434" },
		{ "CS16_ConsoleEcho", L"Show entered commands", L"\u041f\u043e\u043a\u0430\u0437\u044b\u0432\u0430\u0442\u044c \u0432\u0432\u0435\u0434\u0451\u043d\u043d\u044b\u0435 \u043a\u043e\u043c\u0430\u043d\u0434\u044b" },
		{ "CS16_ConsoleSampleOutput", L"Console ready.", L"\u041a\u043e\u043d\u0441\u043e\u043b\u044c \u0433\u043e\u0442\u043e\u0432\u0430." },
		{ "CS16_ConsoleSampleDebug", L"[debug] Sample output", L"[debug] \u041f\u0440\u0438\u043c\u0435\u0440 \u0432\u044b\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleChrome", L"Window controls", L"\u042d\u043b\u0435\u043c\u0435\u043d\u0442\u044b \u043a\u043e\u043d\u0441\u043e\u043b\u0438" },
		{ "CS16_ConsoleTypographyBehavior", L"Font and behavior", L"\u0428\u0440\u0438\u0444\u0442 \u0438 \u043f\u043e\u0432\u0435\u0434\u0435\u043d\u0438\u0435" },
		{ "CS16_ConsoleTitleColor", L"Window title", L"\u0417\u0430\u0433\u043e\u043b\u043e\u0432\u043e\u043a \u043e\u043a\u043d\u0430" },
		{ "CS16_ConsoleCloseGlyph", L"Close icon", L"\u0426\u0432\u0435\u0442 \u043a\u0440\u0435\u0441\u0442\u0438\u043a\u0430" },
		{ "CS16_ConsoleCloseFill", L"Close button background", L"\u0424\u043e\u043d \u043a\u0440\u0435\u0441\u0442\u0438\u043a\u0430" },
		{ "CS16_ConsoleResizeGrip", L"Resize grip", L"\u0423\u0433\u043e\u043b \u0438\u0437\u043c\u0435\u043d\u0435\u043d\u0438\u044f \u0440\u0430\u0437\u043c\u0435\u0440\u0430" },
		{ "CS16_ConsoleScrollTrack", L"Scrollbar track", L"\u0414\u043e\u0440\u043e\u0436\u043a\u0430 \u043f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0438" },
		{ "CS16_ConsoleScrollThumb", L"Scrollbar thumb", L"\u041f\u043e\u043b\u0437\u0443\u043d\u043e\u043a \u043f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0438" },
		{ "CS16_ConsoleScrollWidth", L"Scrollbar width", L"\u0428\u0438\u0440\u0438\u043d\u0430 \u043f\u043e\u043b\u043e\u0441\u044b" },
		{ "CS16_ConsoleSubmitFill", L"Submit background", L"\u0424\u043e\u043d \xab\u041f\u043e\u0434\u0442\u0432\u0435\u0440\u0434\u0438\u0442\u044c\xbb" },
		{ "CS16_ConsoleSubmitText", L"Submit text", L"\u0422\u0435\u043a\u0441\u0442 \xab\u041f\u043e\u0434\u0442\u0432\u0435\u0440\u0434\u0438\u0442\u044c\xbb" },
		{ "CS16_ConsoleCaret", L"Input caret", L"\u041a\u0430\u0440\u0435\u0442\u043a\u0430 \u0432\u0432\u043e\u0434\u0430" },
		{ "CS16_ConsoleSelectionFill", L"Selection background", L"\u0424\u043e\u043d \u0432\u044b\u0434\u0435\u043b\u0435\u043d\u0438\u044f" },
		{ "CS16_ConsoleSelectionText", L"Selected text", L"\u0422\u0435\u043a\u0441\u0442 \u0432\u044b\u0434\u0435\u043b\u0435\u043d\u0438\u044f" },
		{ "CS16_ConsoleSuggestionFill", L"Suggestion background", L"\u0424\u043e\u043d \u043f\u043e\u0434\u0441\u043a\u0430\u0437\u043e\u043a" },
		{ "CS16_ConsoleSuggestionText", L"Suggestion text", L"\u0422\u0435\u043a\u0441\u0442 \u043f\u043e\u0434\u0441\u043a\u0430\u0437\u043e\u043a" },
		{ "CS16_ConsoleSelectionSuggestions", L"Selection and suggestions", L"\u0412\u044b\u0434\u0435\u043b\u0435\u043d\u0438\u0435 \u0438 \u043f\u043e\u0434\u0441\u043a\u0430\u0437\u043a\u0438" },
		{ "CS16_ConsoleSampleVersion", L"Counter-Strike 1.6", L"Counter-Strike 1.6" },
		{ "CS16_ConsoleSampleRenderer", L"[debug] Renderer: OpenGL", L"[debug] \u0420\u0435\u043d\u0434\u0435\u0440: OpenGL" },
		{ "CS16_ConsoleSampleEcho", L"CS 1.6", L"CS 1.6" },
		{ "CS16_ConsoleSampleDone", L"[debug] Command completed", L"[debug] \u041a\u043e\u043c\u0430\u043d\u0434\u0430 \u0432\u044b\u043f\u043e\u043b\u043d\u0435\u043d\u0430" },
		{ "CS16_Chat", L"Chat", L"\u0427\u0430\u0442" },
		{ "CS16_ChatPreset", L"Choose a preset", L"\u0412\u044b\u0431\u0440\u0430\u0442\u044c \u0441\u0442\u0438\u043b\u044c" },
		{ "CS16_ChatPresetCompact", L"Compact", L"\u041a\u043e\u043c\u043f\u0430\u043a\u0442\u043d\u044b\u0439" },
		{ "CS16_ChatPresetReadable", L"Readable", L"\u041a\u0440\u0443\u043f\u043d\u044b\u0439 \u0442\u0435\u043a\u0441\u0442" },
		{ "CS16_ChatPresetCompetitive", L"Match", L"\u041c\u0430\u0442\u0447" },
		{ "CS16_ChatPresetTerminal", L"Terminal", L"\u0422\u0435\u0440\u043c\u0438\u043d\u0430\u043b" },
		{ "CS16_ChatRestore", L"Undo unapplied changes", L"\u041e\u0442\u043c\u0435\u043d\u0438\u0442\u044c \u0438\u0437\u043c\u0435\u043d\u0435\u043d\u0438\u044f" },
		{ "CS16_ChatEnabled", L"Show chat", L"\u041f\u043e\u043a\u0430\u0437\u044b\u0432\u0430\u0442\u044c \u0447\u0430\u0442" },
		{ "CS16_ChatSize", L"Text size", L"\u0420\u0430\u0437\u043c\u0435\u0440 \u0442\u0435\u043a\u0441\u0442\u0430" },
		{ "CS16_ChatWidth", L"Width (%)", L"\u0428\u0438\u0440\u0438\u043d\u0430 (%)" },
		{ "CS16_ChatLines", L"Visible lines", L"\u041a\u043e\u043b\u0438\u0447\u0435\u0441\u0442\u0432\u043e \u0441\u0442\u0440\u043e\u043a" },
		{ "CS16_ChatLifetime", L"Display time (s)", L"\u0412\u0440\u0435\u043c\u044f \u043f\u043e\u043a\u0430\u0437\u0430 (\u0441\u0435\u043a)" },
		{ "CS16_ChatX", L"Horizontal offset (%)", L"\u0421\u0434\u0432\u0438\u0433 \u0432\u043f\u0440\u0430\u0432\u043e (%)" },
		{ "CS16_ChatY", L"Vertical offset (%)", L"\u0421\u0434\u0432\u0438\u0433 \u0432\u0432\u0435\u0440\u0445 (%)" },
		{ "CS16_ChatSpacing", L"Line spacing", L"\u0418\u043d\u0442\u0435\u0440\u0432\u0430\u043b \u0441\u0442\u0440\u043e\u043a" },
		{ "CS16_ChatBackgroundOpacity", L"Background opacity", L"\u041d\u0435\u043f\u0440\u043e\u0437\u0440\u0430\u0447\u043d\u043e\u0441\u0442\u044c \u0444\u043e\u043d\u0430" },
		{ "CS16_ChatShadow", L"Text shadow", L"\u0422\u0435\u043d\u044c \u0442\u0435\u043a\u0441\u0442\u0430" },
		{ "CS16_ChatBold", L"Bold font", L"\u0416\u0438\u0440\u043d\u044b\u0439 \u0448\u0440\u0438\u0444\u0442" },
		{ "CS16_ChatTeamColors", L"Team name colors", L"\u041a\u043e\u043c\u0430\u043d\u0434\u043d\u044b\u0435 \u0446\u0432\u0435\u0442\u0430" },
		{ "CS16_ChatText", L"Message text", L"\u0422\u0435\u043a\u0441\u0442 \u0441\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u0439" },
		{ "CS16_ChatT", L"Terrorists", L"\u0422\u0435\u0440\u0440\u043e\u0440\u0438\u0441\u0442\u044b" },
		{ "CS16_ChatCT", L"Counter-terrorists", L"\u041a\u043e\u043d\u0442\u0440-\u0442\u0435\u0440\u0440\u043e\u0440\u0438\u0441\u0442\u044b" },
		{ "CS16_ChatSpec", L"Spectators", L"\u041d\u0430\u0431\u043b\u044e\u0434\u0430\u0442\u0435\u043b\u0438" },
		{ "CS16_ChatLocation", L"Location color", L"\u0426\u0432\u0435\u0442 \u043b\u043e\u043a\u0430\u0446\u0438\u0438" },
		{ "CS16_ChatBackground", L"Background", L"\u0424\u043e\u043d \u0447\u0430\u0442\u0430" },
		{ "CS16_ChatSample1", L"[CT] Alex: Nice shot!", L"[CT] \u0410\u043b\u0435\u043a\u0441: \u0425\u043e\u0440\u043e\u0448\u0438\u0439 \u0432\u044b\u0441\u0442\u0440\u0435\u043b!" },
		{ "CS16_ChatSample2", L"[T] Max: Watch the bomb!", L"[T] \u041c\u0430\u043a\u0441: \u0411\u0435\u0440\u0435\u0433\u0438\u0442\u0435 \u0431\u043e\u043c\u0431\u0443!" },
		{ "CS16_ChatSample3", L"[SPEC] Fox: GG :)", L"[SPEC] \u041b\u0438\u0441: GG :)" },
		{ "CS16_ChatSample4", L"Server: Have fun!", L"\u0421\u0435\u0440\u0432\u0435\u0440: \u0423\u0434\u0430\u0447\u043d\u043e\u0439 \u0438\u0433\u0440\u044b!" },
		{ "CS16_ChatLayout", L"Chat layout", L"\u0420\u0430\u0441\u043f\u043e\u043b\u043e\u0436\u0435\u043d\u0438\u0435 \u0438 \u0440\u0430\u0437\u043c\u0435\u0440" },
		{ "CS16_ChatAppearance", L"Appearance", L"\u0412\u043d\u0435\u0448\u043d\u0438\u0439 \u0432\u0438\u0434" },
		{ "CS16_ChatFontFamily", L"Font family", L"\u0428\u0440\u0438\u0444\u0442" },
		{ "CS16_ChatPadding", L"Background padding", L"\u041e\u0442\u0441\u0442\u0443\u043f\u044b \u043f\u043e\u0434\u043b\u043e\u0436\u043a\u0438" },
		{ "CS16_ChatBorderWidth", L"Background border", L"\u0422\u043e\u043b\u0449\u0438\u043d\u0430 \u0440\u0430\u043c\u043a\u0438" },
		{ "CS16_ChatShadowOffset", L"Shadow distance", L"\u0421\u043c\u0435\u0449\u0435\u043d\u0438\u0435 \u0442\u0435\u043d\u0438" },
		{ "CS16_ChatOutlineWidth", L"Text outline", L"\u041e\u0431\u0432\u043e\u0434\u043a\u0430 \u0442\u0435\u043a\u0441\u0442\u0430" },
		{ "CS16_ChatTimestamps", L"Message time (map)", L"\u0412\u0440\u0435\u043c\u044f \u0441\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u0439 (\u043a\u0430\u0440\u0442\u0430)" },
		{ "CS16_ChatServerMessages", L"Show server messages", L"\u0421\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u044f \u0441\u0435\u0440\u0432\u0435\u0440\u0430" },
		{ "CS16_ChatExpireIndividually", L"Individual message timers", L"\u0422\u0430\u0439\u043c\u0435\u0440 \u0434\u043b\u044f \u043a\u0430\u0436\u0434\u043e\u0439 \u0441\u0442\u0440\u043e\u043a\u0438" },
		{ "CS16_ChatHideOnScoreboard", L"Hide chat while TAB is open", L"\u0421\u043a\u0440\u044b\u0432\u0430\u0442\u044c \u0447\u0430\u0442 \u043f\u0440\u0438 TAB" },
		{ "CS16_ChatNewestFirst", L"Newest messages on top", L"\u041d\u043e\u0432\u044b\u0435 \u0441\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u044f \u0441\u0432\u0435\u0440\u0445\u0443" },
		{ "CS16_ChatBorderOpacity", L"Border opacity", L"\u041d\u0435\u043f\u0440\u043e\u0437\u0440\u0430\u0447\u043d\u043e\u0441\u0442\u044c \u0440\u0430\u043c\u043a\u0438" },
		{ "CS16_ChatAlliesOnly", L"Only my team", L"\u0422\u043e\u043b\u044c\u043a\u043e \u0441\u0432\u043e\u044f \u043a\u043e\u043c\u0430\u043d\u0434\u0430" },
		{ "CS16_ChatHideSpectators", L"Hide spectator chat", L"\u0421\u043a\u0440\u044b\u0432\u0430\u0442\u044c \u0440\u0435\u043f\u043b\u0438\u043a\u0438 \u0437\u0440\u0438\u0442\u0435\u043b\u0435\u0439" },
		{ "CS16_ChatMessageSound", L"New message sound", L"\u0417\u0432\u0443\u043a \u043d\u043e\u0432\u043e\u0433\u043e \u0441\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u044f" },
		{ "CS16_ChatCompactBackground", L"Compact background", L"\u041a\u043e\u043c\u043f\u0430\u043a\u0442\u043d\u0430\u044f \u043f\u043e\u0434\u043b\u043e\u0436\u043a\u0430" },
		{ "CS16_ChatBorderColor", L"Border color", L"\u0426\u0432\u0435\u0442 \u0440\u0430\u043c\u043a\u0438" },
		{ "CS16_ChatShadowColor", L"Shadow color", L"\u0426\u0432\u0435\u0442 \u0442\u0435\u043d\u0438" },
		{ "CS16_ChatOutlineColor", L"Outline color", L"\u0426\u0432\u0435\u0442 \u043e\u0431\u0432\u043e\u0434\u043a\u0438" },
		{ "CS16_ChatTimestampColor", L"Timestamp color", L"\u0426\u0432\u0435\u0442 \u0432\u0440\u0435\u043c\u0435\u043d\u0438" },
		{ "CS16_ServerFilters", L"Server display filters", L"\u0424\u0438\u043b\u044c\u0442\u0440\u044b \u0441\u0435\u0440\u0432\u0435\u0440\u043d\u044b\u0445 \u043d\u0430\u0434\u043f\u0438\u0441\u0435\u0439" },
		{ "CS16_HideServerHud", L"Hide plugin ranks and HUD", L"\u0421\u043a\u0440\u044b\u0432\u0430\u0442\u044c \u0440\u0430\u043d\u0433\u0438 \u0438 HUD \u043f\u043b\u0430\u0433\u0438\u043d\u043e\u0432" },
		{ "CS16_HideServerCenter", L"Hide custom center text", L"\u0421\u043a\u0440\u044b\u0432\u0430\u0442\u044c \u0441\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u044f \u043f\u043e \u0446\u0435\u043d\u0442\u0440\u0443" },
		{ "CS16_HideServerMotd", L"Skip server MOTD", L"\u041d\u0435 \u043f\u043e\u043a\u0430\u0437\u044b\u0432\u0430\u0442\u044c MOTD" },
		{ "CS16_AvatarLabel", L"Scoreboard avatar", L"\u0410\u0432\u0430\u0442\u0430\u0440 \u0432 TAB" },
		{ "CS16_AvatarAuto", L"Automatic", L"\u0410\u0432\u0442\u043e\u043c\u0430\u0442\u0438\u0447\u0435\u0441\u043a\u0438" },
		{ "CS16_AvatarDefaultT", L"Team T", L"\u0422 \u2014 \u043a\u043e\u043c\u0430\u043d\u0434\u043d\u044b\u0439" },
		{ "CS16_AvatarDefaultCT", L"Team CT", L"\u041a\u0422 \u2014 \u043a\u043e\u043c\u0430\u043d\u0434\u043d\u044b\u0439" },
		{ "CS16_NetworkIdentity", L"Player and access", L"\u0418\u0433\u0440\u043e\u043a \u0438 \u0434\u043e\u0441\u0442\u0443\u043f" },
		{ "CS16_NetworkSpray", L"Spraypaint", L"\u0413\u0440\u0430\u0444\u0444\u0438\u0442\u0438" },
		{ "CS16_ServerChatText", L"Show server text in chat", L"\u041f\u043e\u043a\u0430\u0437\u044b\u0432\u0430\u0442\u044c \u0442\u0435\u043a\u0441\u0442 \u0441\u0435\u0440\u0432\u0435\u0440\u0430 \u0432 \u0447\u0430\u0442\u0435" },
		{ "CS16_ServerFilterHint", L"Also hides ads and other plugin HUD overlays.", L"\u0422\u0430\u043a\u0436\u0435 \u0441\u043a\u0440\u044b\u0432\u0430\u0435\u0442 \u0440\u0435\u043a\u043b\u0430\u043c\u0443 \u0438 \u0434\u0440\u0443\u0433\u0438\u0435 HUD-\u043d\u0430\u0434\u043f\u0438\u0441\u0438 \u0441\u0435\u0440\u0432\u0435\u0440\u0430." },
		{ "CS16_RandomizeAppearance", L"Randomize", L"\u0421\u043b\u0443\u0447\u0430\u0439\u043d\u044b\u0439 \u0432\u0430\u0440\u0438\u0430\u043d\u0442" },
		{ "CS16_RadarPreview", L"Live preview", L"\u041f\u0440\u0435\u0434\u043f\u0440\u043e\u0441\u043c\u043e\u0442\u0440" },
		{ "CS16_RadarDefaults", L"Restore defaults", L"\u041f\u043e \u0443\u043c\u043e\u043b\u0447\u0430\u043d\u0438\u044e" },
		{ "CS16_RadarChooseColor", L"Choose", L"\u0412\u044b\u0431\u0440\u0430\u0442\u044c" },
		{ "CS16_RadarCone", L"Show view cone", L"\u041f\u043e\u043a\u0430\u0437\u044b\u0432\u0430\u0442\u044c \u0443\u0433\u043e\u043b \u043e\u0431\u0437\u043e\u0440\u0430" },
		{ "CS16_RadarBackgroundRGB", L"Background RGB", L"\u0424\u043e\u043d RGB" },
		{ "CS16_RadarOutlineRGB", L"Outline RGB", L"\u041a\u043e\u043d\u0442\u0443\u0440 RGB" },
		{ "CS16_RadarConeRGB", L"View cone RGB", L"\u0423\u0433\u043e\u043b RGB" },
		{ "CS16_RadarConeOpacity", L"Cone opacity", L"\u042f\u0440\u043a\u043e\u0441\u0442\u044c \u0443\u0433\u043b\u0430" },
		{ "CS16_Crosshair", L"Crosshair", L"\u041f\u0440\u0438\u0446\u0435\u043b" },
		{ "CS16_CrosshairColor", L"Color", L"\u0426\u0432\u0435\u0442" },
		{ "CS16_CrosshairDynamic", L"Dynamic crosshair", L"\u0414\u0438\u043d\u0430\u043c\u0438\u0447\u0435\u0441\u043a\u0438\u0439 \u043f\u0440\u0438\u0446\u0435\u043b" },
		{ "CS16_CrosshairObserver", L"Crosshair while spectating", L"\u041f\u0440\u0438\u0446\u0435\u043b \u0432 \u0440\u0435\u0436\u0438\u043c\u0435 \u043d\u0430\u0431\u043b\u044e\u0434\u0430\u0442\u0435\u043b\u044f" },
		{ "CS16_CrosshairGeometry", L"Geometry", L"\u0413\u0435\u043e\u043c\u0435\u0442\u0440\u0438\u044f" },
		{ "CS16_CrosshairBehavior", L"Behavior", L"\u041f\u043e\u0432\u0435\u0434\u0435\u043d\u0438\u0435" },
		{ "CS16_CrosshairPrecisionHint", L"Arrow keys: step 0.1", L"\u0421\u0442\u0440\u0435\u043b\u043a\u0438: \u0448\u0430\u0433 0,1" },
		{ "CS16_CrosshairTestSpread", L"Test spread", L"\u041f\u0440\u043e\u0432\u0435\u0440\u043a\u0430 \u0440\u0430\u0437\u0431\u0440\u043e\u0441\u0430" },
		{ "CS16_CrosshairBaseSize", L"Base size", L"\u0411\u0430\u0437\u043e\u0432\u044b\u0439 \u0440\u0430\u0437\u043c\u0435\u0440" },
		{ "CS16_CrosshairShape", L"Shape", L"\u0424\u043e\u0440\u043c\u0430" },
		{ "CS16_CrosshairClassic", L"Classic cross", L"\u041a\u043b\u0430\u0441\u0441\u0438\u0447\u0435\u0441\u043a\u0438\u0439 \u043a\u0440\u0435\u0441\u0442" },
		{ "CS16_CrosshairT", L"T-shape", L"\u0422-\u043e\u0431\u0440\u0430\u0437\u043d\u044b\u0439" },
		{ "CS16_CrosshairX", L"X-shape", L"\u0425-\u043e\u0431\u0440\u0430\u0437\u043d\u044b\u0439" },
		{ "CS16_CrosshairDotOnly", L"Dot", L"\u0422\u043e\u0447\u043a\u0430" },
		{ "CS16_CrosshairCircle", L"Ring", L"\u041a\u043e\u043b\u044c\u0446\u043e" },
		{ "CS16_CrosshairBrackets", L"Brackets", L"\u0421\u043a\u043e\u0431\u043a\u0438" },
		{ "CS16_CrosshairLength", L"Arm length (%)", L"\u0414\u043b\u0438\u043d\u0430 \u043b\u0438\u043d\u0438\u0439 (%)" },
		{ "CS16_CrosshairGap", L"Gap offset", L"\u0421\u043c\u0435\u0449\u0435\u043d\u0438\u0435 \u0437\u0430\u0437\u043e\u0440\u0430" },
		{ "CS16_CrosshairThickness", L"Line thickness", L"\u0422\u043e\u043b\u0449\u0438\u043d\u0430 \u043b\u0438\u043d\u0438\u0439" },
		{ "CS16_CrosshairHorizontal", L"Horizontal length (%)", L"\u0413\u043e\u0440\u0438\u0437\u043e\u043d\u0442\u0430\u043b\u044c (%)" },
		{ "CS16_CrosshairVertical", L"Vertical length (%)", L"\u0412\u0435\u0440\u0442\u0438\u043a\u0430\u043b\u044c (%)" },
		{ "CS16_CrosshairDot", L"Center dot size", L"\u0420\u0430\u0437\u043c\u0435\u0440 \u0442\u043e\u0447\u043a\u0438" },
		{ "CS16_CrosshairRing", L"Ring radius", L"\u0420\u0430\u0434\u0438\u0443\u0441 \u043a\u043e\u043b\u044c\u0446\u0430" },
		{ "CS16_CrosshairOpacity", L"Opacity (%)", L"\u041d\u0435\u043f\u0440\u043e\u0437\u0440\u0430\u0447\u043d\u043e\u0441\u0442\u044c (%)" },
		{ "CS16_CrosshairOutline", L"Outline thickness", L"\u0422\u043e\u043b\u0449\u0438\u043d\u0430 \u043e\u0431\u0432\u043e\u0434\u043a\u0438" },
		{ "CS16_CrosshairOutlineOpacity", L"Outline opacity (%)", L"\u042f\u0440\u043a\u043e\u0441\u0442\u044c \u043e\u0431\u0432\u043e\u0434\u043a\u0438 (%)" },
		{ "CS16_CrosshairOutlineColor", L"Outline color RGB", L"\u0426\u0432\u0435\u0442 \u043e\u0431\u0432\u043e\u0434\u043a\u0438 RGB" },
		{ "CS16_CrosshairSpread", L"Spread response (%)", L"\u0420\u0435\u0430\u043a\u0446\u0438\u044f \u043d\u0430 \u0440\u0430\u0437\u0431\u0440\u043e\u0441 (%)" },
		{ "CS16_RadarGeneral", L"General", L"\u041e\u0441\u043d\u043e\u0432\u043d\u043e\u0435" },
		{ "CS16_RadarAppearance", L"Appearance", L"\u0412\u043d\u0435\u0448\u043d\u0438\u0439 \u0432\u0438\u0434" },
		{ "CS16_RadarMarkers", L"Markers", L"\u041c\u0435\u0442\u043a\u0438" },
		{ "CS16_RadarMarkerSize", L"Player markers", L"\u041c\u0435\u0442\u043a\u0438 \u0438\u0433\u0440\u043e\u043a\u043e\u0432" },
		{ "CS16_RadarSelfSize", L"My arrow", L"\u041c\u043e\u044f \u0441\u0442\u0440\u0435\u043b\u043a\u0430" },
		{ "CS16_RadarEdgeSize", L"Edge arrows", L"\u0421\u0442\u0440\u0435\u043b\u043a\u0438 \u043a\u0440\u0430\u044f" },
		{ "CS16_RadarTColor", L"Terrorists", L"\u0422\u0435\u0440\u0440\u043e\u0440\u0438\u0441\u0442\u044b" },
		{ "CS16_RadarCTColor", L"Counter-terrorists", L"\u0421\u043f\u0435\u0446\u043d\u0430\u0437" },
		{ "CS16_RadarEnemyColor", L"Enemies", L"\u041f\u0440\u043e\u0442\u0438\u0432\u043d\u0438\u043a\u0438" },
		{ "CS16_RadarSelfColor", L"My arrow color", L"\u0426\u0432\u0435\u0442 \u043c\u043e\u0435\u0439 \u0441\u0442\u0440\u0435\u043b\u043a\u0438" },
		{ "CS16_RadarSize", L"Size", L"\u0420\u0430\u0437\u043c\u0435\u0440" },
		{ "CS16_RadarOpacity", L"Opacity", L"\u041d\u0435\u043f\u0440\u043e\u0437\u0440\u0430\u0447\u043d\u043e\u0441\u0442\u044c" },
		{ "CS16_RadarRange", L"Range", L"\u0414\u0430\u043b\u044c\u043d\u043e\u0441\u0442\u044c" },
		{ "VAC_ConnectingToSecureServer", L"Connecting to a VAC-secured server.", L"\u041f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0435 \u043a \u0441\u0435\u0440\u0432\u0435\u0440\u0443 \u0441 \u0437\u0430\u0449\u0438\u0442\u043e\u0439 VAC." },
		{ "VAC_ConnectionRefusedTitle", L"Connection refused", L"\u0412 \u043f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0438 \u043e\u0442\u043a\u0430\u0437\u0430\u043d\u043e" },
		{ "VAC_ConnectionRefusedDetail", L"VAC has rejected the connection.", L"\u0421\u0438\u0441\u0442\u0435\u043c\u0430 VAC \u043e\u0442\u043a\u043b\u043e\u043d\u0438\u043b\u0430 \u043f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0435." },
		{ "VAC_ConnectionLostReason", L"Connection to Steam was lost.", L"\u0421\u043e\u0435\u0434\u0438\u043d\u0435\u043d\u0438\u0435 \u0441\u043e Steam \u043f\u043e\u0442\u0435\u0440\u044f\u043d\u043e." },
		{ "VAC_LoggedInElsewhereReason", L"Your Steam account was signed in elsewhere.", L"\u0412 \u0432\u0430\u0448 \u0430\u043a\u043a\u0430\u0443\u043d\u0442 Steam \u0432\u043e\u0448\u043b\u0438 \u043d\u0430 \u0434\u0440\u0443\u0433\u043e\u043c \u0443\u0441\u0442\u0440\u043e\u0439\u0441\u0442\u0432\u0435." },
		{ "Steam_ValidLoginRequired", L"Sign in to Steam to connect to this server.", L"\u0414\u043b\u044f \u043f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u044f \u043a \u0441\u0435\u0440\u0432\u0435\u0440\u0443 \u0432\u043e\u0439\u0434\u0438\u0442\u0435 \u0432 Steam." },
		{ "VAC_ConnectionIssuesSupportSite", L"Steam Support", L"\u041f\u043e\u0434\u0434\u0435\u0440\u0436\u043a\u0430 Steam" },
		{ "CS16_DownloadComplete", L"Download complete", L"\u0417\u0430\u0433\u0440\u0443\u0437\u043a\u0430 \u0437\u0430\u0432\u0435\u0440\u0448\u0435\u043d\u0430" },
	};
	for ( const auto& entry : loadingText )
	{
		if ( !vgui2::localize()->Find( entry.token ) || russian )
			vgui2::localize()->AddString( entry.token, const_cast<wchar_t*>( russian ? entry.russian : entry.english ), "GameUI" );
	}
	// task bar - needs to be first thing created
	g_pTaskbar = new CTaskbar( staticPanel, "TaskBar" );
	g_pTaskbar->SetVisible( false );
// FOR SRC
//	vgui::surface()->SetWorkspaceInsets( 0, 0, 0, g_pTaskbar->GetTall() );

	// Start loading tracker
	if ( m_szPlatformDir[0] )
	{
		vgui2::ivgui()->DPrintf2( "Initializing platform...\n" );
		// open a mutex
		Sys_SetLastError( 0 );
#ifdef _WIN32
		// primary mutex is the platform.exe name
		char platformPath[sizeof( m_szPlatformDir ) + 32];
		sprintf( platformPath, "%splatform.exe", m_szPlatformDir );
		for ( char* cursor = platformPath; *cursor; ++cursor )
		{
			*cursor = (char)tolower( *cursor );
			if ( *cursor == '\\' )
				*cursor = '/';
		}
		g_hMutex = Sys_CreateMutex( "ValvePlatformUIMutex" );
		g_hWaitMutex = Sys_CreateMutex( "ValvePlatformWaitMutex" );
		if ( g_hMutex && g_hWaitMutex && Sys_GetLastError() != ERROR_INVALID_HANDLE )
		{
			unsigned int result = Sys_WaitForSingleObject( g_hMutex, 0 );
			if ( result != WAIT_OBJECT_0 && result != WAIT_ABANDONED )
			{
				result = Sys_WaitForSingleObject( g_hWaitMutex, 0 );
				if ( result == WAIT_OBJECT_0 || result == WAIT_ABANDONED )
					Sys_EnumWindows( (void*)EnumFunc, 1 );
				m_flRetryPlatformReleaseMessageTime = (float)( vgui2::system()->GetCurrentTime() + 2.0 );
			}
			m_bTryingToLoadTracker = true;
		}
		else
		{
			if ( g_hMutex )
				Sys_ReleaseMutex( g_hMutex );
			if ( g_hWaitMutex )
				Sys_ReleaseMutex( g_hWaitMutex );
			g_hMutex = NULL;
			g_hWaitMutex = NULL;
			vgui2::ivgui()->DPrintf2( "Tracker Error: Could not access Tracker, bad mutex\n" );
			return;
		}
#else
		m_bTryingToLoadTracker = true;
#endif
	// now we are set up to check every frame to see if we can Start tracker
	}
	staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_DESKTOPIMAGE );
	engine->pfnClientCmd( "mp3 loop media/gamestartup.mp3\n" );
}

//-----------------------------------------------------------------------------
// Purpose: Called to Shutdown the game UI system
//-----------------------------------------------------------------------------
void CGameUI::Shutdown()
{
	// notify all the modules of Shutdown
	g_VModuleLoader.ShutdownPlatformModules();
	// unload the modules them from memory
	g_VModuleLoader.UnloadPlatformModules();
	// free mod info
	ModInfo()->FreeModInfo();
#ifdef _WIN32
	if ( g_hMutex )
		Sys_ReleaseMutex( g_hMutex );
	if ( g_hWaitMutex )
		Sys_ReleaseMutex( g_hWaitMutex );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: paints all the vgui elements
//-----------------------------------------------------------------------------
void CGameUI::RunFrame()
{
	// resize the background panel to the screen size
	int wide, tall;
	vgui2::surface()->GetScreenSize( wide, tall );
	staticPanel->SetSize( wide, tall );
	// Run frames
	g_VModuleLoader.RunFrame();
	if ( g_pTaskbar )
		g_pTaskbar->RunFrame();
	bool loadPlatform = m_bTryingToLoadTracker;
#ifdef _WIN32
	loadPlatform = loadPlatform && g_hMutex && g_hWaitMutex;
	if ( loadPlatform )
	{
		// try and load tracker
		unsigned int result = Sys_WaitForSingleObject( g_hMutex, 0 );
		loadPlatform = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
		if ( !loadPlatform && vgui2::system()->GetFrameTime() > m_flRetryPlatformReleaseMessageTime )
		{
			Sys_EnumWindows( (void*)EnumFunc, 1 );
			m_flRetryPlatformReleaseMessageTime = (float)( vgui2::system()->GetFrameTime() + 5.0 );
		}
	}
#endif
	if ( loadPlatform )
	{
		m_bTryingToLoadTracker = false;
		m_flRetryPlatformReleaseMessageTime = 0;
		g_VModuleLoader.LoadPlatformModules( m_FactoryList, m_iNumFactories, false );
		// get our own interfaces
		for ( int i = 0; i < g_VModuleLoader.GetModuleCount(); ++i )
		{
			if ( !g_pFriendsUser && g_VModuleLoader.GetModuleFactory( i ) )
			{
				CreateInterfaceFn factory = g_VModuleLoader.GetModuleFactory( i );
				g_pFriendsUser = (IFriendsUser*)factory( "FriendsUser001", NULL );
			}
		}
#ifdef _WIN32
		Sys_ReleaseMutex( g_hWaitMutex );
#else
		Sys_ReleaseMutex( 0 );
#endif
		KeyValues* message = new KeyValues( "ActiveGameName" );
		message->SetString( "name", engine->pfnGetGameDirectory() );
		message->SetInt( "type", 1 );
		message->SetInt( "appid", engine->pfnGetAppID() );
		message->SetString( "game", ModInfo()->GetGameDescription() );
		g_VModuleLoader.PostMessageToAllModules( message );
		if ( m_iGameIP )
		{
			message = new KeyValues( "ConnectedToGame" );
			message->SetInt( "ip", m_iGameIP );
			message->SetInt( "connectionport", m_iGamePort );
			message->SetInt( "queryport", m_iGamePort );
			g_VModuleLoader.PostMessageToAllModules( message );
		}
	}
	if ( vgui2::surface()->GetModalPanel() )
		vgui2::surface()->PaintTraverse( staticPanel->GetVPanel() );
}

//-----------------------------------------------------------------------------
// Purpose: Activate the game UI
//-----------------------------------------------------------------------------
int CGameUI::ActivateGameUI()
{
	if ( IsGameUIActive() )
		return 1;
	m_bActivatedUI = true;
//	TRACE_FUNCTION("CGameUI::ActivateGameUI");

	// hide/show the main panel to Activate all game ui
	staticPanel->SetVisible( true );
	g_pTaskbar->SetVisible( true );
	engine->pfnClientCmd( "inputset_menu" );
	engine->pfnClientCmd( "setpause" );
	if ( g_pTaskbar )
		g_pTaskbar->OnGameUIActivated();
	engine->pfnClientCmd( "richpresence_update\n" );
	// return that things have been handled
	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: Activate the demo player UI
//-----------------------------------------------------------------------------
int CGameUI::ActivateDemoUI()
{
	if ( !g_pTaskbar )
		return 0;
	g_pTaskbar->OnOpenDemoDialog();
	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: returns 1 on the game UI having exclusive input, false otherwise
//-----------------------------------------------------------------------------
int CGameUI::HasExclusiveInput()
{
	return IsGameUIActive();
}

bool CGameUI::IsGameUIActive()
{
	return m_bActivatedUI && staticPanel->IsVisible();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CGameUI::StartProgressBar( const char* progressType, int steps )
{
//	TRACE_FUNCTION("CGameUI::StartProgressBar");
	if ( !g_hLoadingDialog.Get() )
		g_hLoadingDialog = new CLoadingDialog( staticPanel );
	// close the start menu
	staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_LOADING );
	m_pszCurrentProgressType = progressType;
	if ( m_flProgressStartTime < 0.001f )
		m_flProgressStartTime = (float)vgui2::system()->GetCurrentTime();
	// open a loading dialog
	g_hLoadingDialog->SetProgressRange( 0, steps );
	g_hLoadingDialog->SetProgressPoint( 0 );
	g_hLoadingDialog->DisplayProgressBar( progressType, "invalid" );
	if ( progressType && ( !strnicmp( progressType, "http://", 7 ) || !strnicmp( progressType, "https://", 8 ) ) )
		g_hLoadingDialog->SwitchToHttpDownloadDialog( progressType );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CGameUI::ContinueProgressBar( int point, float )
{
	if ( !g_hLoadingDialog.Get() )
		return 0;
	g_hLoadingDialog->SetProgressPoint( point );
	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: stops progress bar, displays error if necessary
//-----------------------------------------------------------------------------
void CGameUI::StopProgressBar( bool error, const char* failureReason, const char* extendedReason )
{
	if ( !g_hLoadingDialog.Get() && error )
		g_hLoadingDialog = new CLoadingDialog( staticPanel );
	if ( g_hLoadingDialog.Get() )
	{
		if ( error )
		{
			// turn the dialog to error display mode
			g_hLoadingDialog->DisplayGenericError( failureReason, extendedReason );
		}
		else
		{
			// close loading dialog
			g_hLoadingDialog->Close();
			g_hLoadingDialog = NULL;
		}
		// stop drawing loading screen
		staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_DESKTOPIMAGE );
	}
}

//-----------------------------------------------------------------------------
// Purpose: sets loading info text
//-----------------------------------------------------------------------------
int CGameUI::SetProgressBarStatusText( const char* statusText )
{
	if ( !g_hLoadingDialog.Get() )
		return 0;
	g_hLoadingDialog->SetStatusText( statusText );
	return 1;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CGameUI::SetSecondaryProgressBar( float progress )
{
	if ( g_hLoadingDialog.Get() )
		g_hLoadingDialog->SetSecondaryProgress( progress );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CGameUI::SetSecondaryProgressBarText( const char* statusText )
{
	if ( g_hLoadingDialog.Get() )
		g_hLoadingDialog->SetSecondaryProgressText( statusText );
}

void CGameUI::OnDisconnectFromServer( int failureCode, const char* username )
{
	DisconnectFromServer();
	switch ( failureCode )
	{
	case STEAMLOGINFAILURE_NOSTEAMLOGIN:
		if ( g_hLoadingDialog.Get() )
			g_hLoadingDialog->DisplayNoSteamConnectionError();
		break;
	case STEAMLOGINFAILURE_VACBANNED:
		if ( g_hLoadingDialog.Get() )
			g_hLoadingDialog->DisplayVACBannedError();
		break;
	case STEAMLOGINFAILURE_BADTICKET:
	case STEAMLOGINFAILURE_LOGGED_IN_ELSEWHERE:
	case STEAMLOGINFAILURE_CONNECTIONLOST:
	case STEAMLOGINFAILURE_NOCONNECTION:
		if ( g_hLoadingDialog.Get() )
			g_hLoadingDialog->DisplaySteamConnectionError( username, (ESteamLoginFailure)failureCode );
		break;
	default:
		break;
	}
}

void CGameUI::ConnectToServer( const char* game, int address, int port )
{
	if ( TheCareerGame && TheCareerGame->IsPlayingMatch() )
	{
		baseuifuncs->ActivateGameUI();
		StartProgressBar( "CareerPause", 1 );
		staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_CAREERLOAD );
		ContinueProgressBar( 1, 100.0f );
		SetProgressBarStatusText( "#Career_Start" );
		g_hLoadingDialog->SwitchToPausedCareerDialog();
		TheCareerGame->FinishMatchStart();
	}
	else
	{
		if ( stricmp( game, "valve" ) )
			engine->pfnClientCmd( "mp3 stop\n" );
		char command[128];
		char cvarName[] = "ui_cmd_on_connect";
		strncpy( command, engine->pfnGetCvarString( cvarName ), sizeof( command ) );
		command[sizeof( command ) - 1] = 0;
		if ( strlen( command ) > 2 )
		{
			engine->pfnClientCmd( command );
			engine->pfnClientCmd( "ui_cmd_on_connect 0\n" );
		}
		//engine->pfnClientCmd("mp3 stop\n");
		// SRC version
//	engine->ClientCmd("stop\n");
		baseuifuncs->HideGameUI();
	}
	m_iGameIP = address;
	m_iGamePort = port;
	KeyValues* message = new KeyValues( "ConnectedToGame" );
	message->SetInt( "ip", m_iGameIP );
	message->SetInt( "connectionport", m_iGamePort );
	message->SetInt( "queryport", m_iGamePort );
	g_VModuleLoader.PostMessageToAllModules( message );
}

void CGameUI::HideGameUI()
{
//	TRACE_FUNCTION("CGameUI::HideGameUI");
	// we can't hide the UI if we're not in a level
	const char* level = engine->pfnGetLevelName();
	if ( level && level[0] )
	{
		//show both the background panel and the taskbar 
		staticPanel->SetVisible( false );
		g_pTaskbar->OnHide();
		engine->pfnClientCmd( "inputset_game" );
		if ( !TheCareerGame || !TheCareerGame->IsPlayingMatch() || TheCareerGame->CanUnpause() )
			engine->pfnClientCmd( "unpause" );
		engine->pfnClientCmd( "hideconsole" );
	}
	engine->pfnClientCmd( "richpresence_update\n" );
}

//-----------------------------------------------------------------------------
// Purpose: activates the loading dialog on level load start
//-----------------------------------------------------------------------------
void CGameUI::LoadingStarted( const char* resourceType, const char* resourceName )
{
	KeyValues* message = new KeyValues( "LoadingStarted", "type", resourceType, "name", resourceName );
	g_VModuleLoader.PostMessageToAllModules( message );
	staticPanel->SetBackgroundRenderState( !stricmp( resourceType, "transition" ) ?
			CBasePanel::BACKGROUND_LOADINGTRANSITION : CBasePanel::BACKGROUND_LOADING );
}

//-----------------------------------------------------------------------------
// Purpose: closes any level load dialog
//-----------------------------------------------------------------------------
void CGameUI::LoadingFinished( const char* resourceType, const char* resourceName )
{
	KeyValues* message = new KeyValues( "LoadingFinished", "type", resourceType, "name", resourceName );
	g_VModuleLoader.PostMessageToAllModules( message );
	// stop drawing loading screen
	staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_DESKTOPIMAGE );
	baseuifuncs->HideGameUI();
}

//-----------------------------------------------------------------------------
// Purpose: Called when the game disconnects from a server
//-----------------------------------------------------------------------------
void CGameUI::DisconnectFromServer()
{
	ActivateGameUI();
	m_iGameIP = 0;
	m_iGamePort = 0;
	g_VModuleLoader.PostMessageToAllModules( new KeyValues( "DisconnectedFromGame" ) );
}

void CGameUI::ValidateCDKey( bool, bool )
{
}

bool CGameUI::FindPlatformDirectory( char* platformDir, int bufferSize )
{
	strncpy( platformDir, "platform", bufferSize );
	return true;
}

void CGameUI::FinishCareerLoad()
{
	engine->pfnClientCmd( "mp3 stop\n" );
	engine->pfnClientCmd( "_careeraudio\n" );
	baseuifuncs->HideGameUI();
	staticPanel->SetBackgroundRenderState( CBasePanel::BACKGROUND_DESKTOPIMAGE );
}

void CGameUI::SetIsRunningOnSteamDeck( bool running )
{
	m_bIsRunningOnDeck = running;
}

bool CGameUI::IsRunningOnSteamDeck() const
{
	return m_bIsRunningOnDeck;
}
