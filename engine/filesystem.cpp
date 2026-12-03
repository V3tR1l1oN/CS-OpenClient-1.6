#include "filesystem.h"
#include "registry.h"
#include "common.h"
#include "client.h"
#include "cl_server_content.h"
#include "sound.h"
#include "zone.h"
#include "host.h"
#include "cmd.h"
#include "server.h"
#include "steam_api.h"
#include "utlvector.h"
#include "../external/steamworks/isteamapps.h"

#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include "buildslave_assert.h"
#define ASSERT_FILE BUILDSLAVE_PATH( L"engine\\filesystem.cpp" )

#define APPID_HALF_LIFE 70

static char s_pBaseDir[512];
static CSysModule* g_pFileSystemModule;
CreateInterfaceFn g_FileSystemFactory;
bool bLowViolenceBuild;
CUtlVector<char*> g_fallbackLocalizationFiles;

namespace
{
	std::string serverMapDirectory;
	std::string mountedServerAssets;
	std::string unmountedLegacyAssets;
	std::string serverCustomPack;
	bool scopedServerContent;

	bool RemoveContentSearchPath( const std::string& path )
	{
		if ( g_pFileSystem->RemoveSearchPath( path.c_str() ) )
			return true;
#if defined( _WIN32 )
		// The Windows filesystem stores search paths in lower case.
		std::string normalized = path;
		for ( auto& ch : normalized )
			ch = static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) );
		return normalized != path && g_pFileSystem->RemoveSearchPath( normalized.c_str() );
#else
		return false;
#endif
	}

	std::string ContentComponent( std::string_view name )
	{
		std::string result;
		for ( unsigned char ch : name )
		{
			if ( result.size() == 64 )
				break;
			const bool alphanumeric = ( ch >= 'a' && ch <= 'z' ) || ( ch >= 'A' && ch <= 'Z' ) ||
				( ch >= '0' && ch <= '9' );
			result += alphanumeric || ch == '-' || ch == '_' || ch == '.' ? static_cast<char>( ch ) : '_';
		}
		return result;
	}

	bool IsServerPathSafe( const std::string& relative )
	{
		namespace fs = std::filesystem;
		fs::path full = fs::path( s_pBaseDir ) / com_gamedir;
		for ( const auto& component : fs::path( relative ) )
		{
			if ( component.empty() || component == "." || component == ".." || component.has_root_path() )
				return false;
			full /= component;
#if defined( _WIN32 )
			const auto name = component.string();
			const auto stem = name.substr( 0, name.find( '.' ) );
			if ( name.back() == ' ' || name.back() == '.' || !Q_strcasecmp( stem.c_str(), "CON" ) ||
				!Q_strcasecmp( stem.c_str(), "NUL" ) || !Q_strcasecmp( stem.c_str(), "PRN" ) ||
				!Q_strcasecmp( stem.c_str(), "AUX" ) || ( stem.size() == 4 && stem[3] >= '0' &&
					stem[3] <= '9' && ( !Q_strnicmp( stem.c_str(), "COM", 3 ) || !Q_strnicmp( stem.c_str(), "LPT", 3 ) ) ) )
				return false;
			const DWORD attributes = GetFileAttributesW( full.c_str() );
			if ( attributes != INVALID_FILE_ATTRIBUTES && ( attributes & FILE_ATTRIBUTE_REPARSE_POINT ) )
				return false;
#else
			std::error_code error;
			if ( fs::is_symlink( fs::symlink_status( full, error ) ) )
				return false;
#endif
		}
		return true;
	}

	bool CopyServerPath( const std::string& relative, char* path, std::size_t capacity )
	{
		if ( relative.size() >= capacity || !IsServerPathSafe( relative ) )
			return false;
		std::memcpy( path, relative.c_str(), relative.size() + 1 );
		return true;
	}

	void MountServerAssets()
	{
		const std::string relative = serverMapDirectory + "/assets";
		if ( !IsServerPathSafe( relative ) )
			return;

		FS_CreateDirHierarchy( relative.c_str(), "GAMECONFIG" );
		auto directory = std::filesystem::path( s_pBaseDir ) / com_gamedir / relative;
		mountedServerAssets = directory.make_preferred().string();
		g_pFileSystem->AddSearchPathNoWrite( mountedServerAssets.c_str(), "GAMEDOWNLOAD" );
	}

	void UnmountLegacyDownloads()
	{
		const auto directory = std::filesystem::path( s_pBaseDir ) / ( std::string( com_gamedir ) + "_downloads" );
		auto path = directory.string();
		COM_FixSlashes( path.data() );
		if ( RemoveContentSearchPath( path ) )
			unmountedLegacyAssets = std::move( path );
	}
}

void CL_ClearServerContent()
{
	if ( !mountedServerAssets.empty() )
	{
		RemoveContentSearchPath( mountedServerAssets );
		S_StopAllSounds( TRUE );
		Cache_Flush();
	}
	if ( !unmountedLegacyAssets.empty() )
		FS_AddSearchPath( unmountedLegacyAssets.c_str(), "GAMEDOWNLOAD" );
	mountedServerAssets.clear();
	unmountedLegacyAssets.clear();
	serverMapDirectory.clear();
	serverCustomPack.clear();
	scopedServerContent = false;
}

void CL_SetServerContent( const char* hostname, const char* map )
{
	CL_ClearServerContent();
	const bool local = cls.netchan.remote_address.type == NA_LOOPBACK || Host_IsServerActive();
	scopedServerContent = !local;
	const auto endpoint = local ? std::string( "local" ) : ContentComponent( NET_AdrToString( cls.netchan.remote_address ) );
	const auto mapName = ContentComponent( map );
	if ( endpoint.empty() || mapName.empty() || mapName == "." || mapName == ".." )
		return;

	const auto serverDirectory = "servers/" + endpoint;
	serverMapDirectory = serverDirectory + "/maps/" + mapName;
	if ( local )
		return;

	UnmountLegacyDownloads();
	MountServerAssets();
	const auto pack = serverMapDirectory + "/custom.hpk";
	if ( IsServerPathSafe( pack ) )
		serverCustomPack = pack;

	const auto label = serverDirectory + "/server.txt";
	if ( !IsServerPathSafe( label ) )
		return;
	if ( auto file = FS_OpenPathID( label.c_str(), "wb", "GAMECONFIG" ) )
	{
		std::string displayName;
		for ( const unsigned char* ch = reinterpret_cast<const unsigned char*>( hostname ); *ch && displayName.size() < 255; ++ch )
			if ( *ch >= ' ' && *ch != 0x7f )
				displayName += static_cast<char>( *ch );
		FS_FPrintf( file, "%s\n%s\n", displayName.c_str(), NET_AdrToString( cls.netchan.remote_address ) );
		FS_Close( file );
	}
}

bool CL_ValidateServerResource( const char* filename )
{
	if ( !filename || !*filename || !IsSafeFileToDownload( filename ) )
		return false;
	std::string normalized( filename );
	for ( char& ch : normalized )
	{
		if ( ch == '\\' )
			ch = '/';
		if ( ch >= 'A' && ch <= 'Z' )
			ch += 'a' - 'A';
		if ( !( ( ch >= 'a' && ch <= 'z' ) || ( ch >= '0' && ch <= '9' ) || ch == '/' ||
			ch == '_' || ch == '-' || ch == '.' ) )
			return false;
	}
	const std::string_view path( normalized );
	const auto extensionStart = path.rfind( '.' );
	if ( extensionStart == std::string_view::npos || path.find( "//" ) != std::string_view::npos )
		return false;
	const auto extension = path.substr( extensionStart );
	if ( extension == ".txt" )
		return path.substr( 0, 5 ) == "maps/" || path.substr( 0, 10 ) == "overviews/";
	if ( extension == ".bsp" || extension == ".res" )
		return path.substr( 0, 5 ) == "maps/";
	if ( extension == ".sc" )
		return path.substr( 0, 7 ) == "events/";
	constexpr std::string_view extensions[] = { ".wad", ".mdl", ".spr", ".wav", ".mp3", ".tga", ".bmp", ".png",
		".jpg", ".jpeg", ".pcx" };
	for ( const auto allowed : extensions )
		if ( extension == allowed )
			return true;
	return false;
}

bool CL_ServerResourcePath( const char* filename, char* path, std::size_t capacity )
{
	if ( mountedServerAssets.empty() || !CL_ValidateServerResource( filename ) )
		return false;
	std::string relative = serverMapDirectory + "/assets/" + filename;
	for ( char& ch : relative )
		if ( ch == '\\' )
			ch = '/';
	return CopyServerPath( relative, path, capacity );
}

bool CL_IsServerStoredPathSafe( const char* path )
{
	return std::strncmp( path, "servers/", 8 ) == 0 && IsServerPathSafe( path );
}

bool CL_PublishServerDownload( const char* partial, const char* destination )
{
	if ( !CL_IsServerStoredPathSafe( partial ) || !CL_IsServerStoredPathSafe( destination ) )
		return false;
	const auto game = std::filesystem::path( s_pBaseDir ) / com_gamedir;
	const auto source = game / partial;
	const auto target = game / destination;
#if defined( _WIN32 )
	return MoveFileW( source.c_str(), target.c_str() ) != FALSE;
#else
	std::error_code error;
	std::filesystem::create_hard_link( source, target, error );
	if ( error )
		return false;
	std::filesystem::remove( source, error );
	return true;
#endif
}

bool FS_ReplaceGameConfigFile( const char* originalName, const char* newName )
{
	if ( !IsServerPathSafe( originalName ) || !IsServerPathSafe( newName ) )
		return false;
	const auto game = std::filesystem::path( s_pBaseDir ) / com_gamedir;
#if defined( _WIN32 )
	return MoveFileExW( ( game / originalName ).c_str(), ( game / newName ).c_str(), MOVEFILE_REPLACE_EXISTING ) != FALSE;
#else
	std::error_code error;
	std::filesystem::rename( game / originalName, game / newName, error );
	return !error;
#endif
}

const char* CL_ServerCustomPack()
{
	return scopedServerContent ? serverCustomPack.c_str() : "custom.hpk";
}

bool CL_ServerDemoPath( const char* filename, char* path, std::size_t capacity )
{
	if ( serverMapDirectory.empty() || !filename[0] || std::strpbrk( filename, "/\\:\";\r\n" ) )
		return false;
	const auto directory = serverMapDirectory + "/demos";
	if ( !CopyServerPath( directory + "/" + filename, path, capacity ) )
		return false;
	FS_CreateDirHierarchy( directory.c_str(), "GAMECONFIG" );
	return true;
}

void CL_MountServerDemoAssets( const char* demoPath )
{
	std::string path( demoPath );
	for ( char& ch : path )
		if ( ch == '\\' )
			ch = '/';
	const auto demos = path.find( "/demos/" );
	if ( path.compare( 0, 8, "servers/" ) != 0 || demos == std::string::npos || !IsServerPathSafe( path ) )
		return;
	const auto maps = path.find( "/maps/", 8 );
	if ( maps == std::string::npos || maps + 6 >= demos || path.find( '/', maps + 6 ) != demos )
		return;
	serverMapDirectory = path.substr( 0, demos );
	scopedServerContent = path.compare( 8, maps - 8, "local" ) != 0;
	if ( scopedServerContent )
		UnmountLegacyDownloads();
	const auto pack = serverMapDirectory + "/custom.hpk";
	if ( IsServerPathSafe( pack ) )
		serverCustomPack = pack;
	MountServerAssets();
}

bool BEnabledHDAddon()
{
	// The command line is immutable after startup; don't rescan argv every call.
	static int noHDModels = -1;
	if ( noHDModels < 0 )
		noHDModels = COM_CheckParm( "-nohdmodels" ) ? 1 : 0;
	if ( noHDModels )
		return false;

	return registry->ReadInt( "hdmodels", 0 ) > 0;
}

bool BEnableAddonsFolder()
{
	static int addonsFlag = -1;
	if ( addonsFlag < 0 )
		addonsFlag = COM_CheckParm( "-addons" ) ? 1 : 0;
	if ( addonsFlag )
		return true;

	return registry->ReadInt( "addons_folder", 0 ) > 0;
}

int FileSystem_Init( char* basedir, void* voidfilesystemFactory )
{
	Q_strncpy( s_pBaseDir, basedir, sizeof( s_pBaseDir ) - 1 );
	s_pBaseDir[sizeof( s_pBaseDir ) - 1] = '\0';
	host_parms.basedir = s_pBaseDir;

	CreateInterfaceFn factory = (CreateInterfaceFn)voidfilesystemFactory;
	if ( factory )
	{
		g_FileSystemFactory = factory;
	}
	else
	{
#if !defined( _WIN32 )
		g_pFileSystemModule = Sys_LoadModule( "filesystem_stdio.so" );
#else
		g_pFileSystemModule = Sys_LoadModule( "filesystem_stdio.dll" );
#endif
#if defined( _WIN32 )
		ASSERT_AT( g_pFileSystemModule, 95 );
#else
		if ( !g_pFileSystemModule )
			return 0;
#endif

		factory = Sys_GetFactory( g_pFileSystemModule );
		g_FileSystemFactory = factory;
		if ( !factory )
			return 0;
	}

	g_pFileSystem = (IFileSystem*)factory( FILESYSTEM_INTERFACE_VERSION, NULL );
#if defined( _WIN32 )
	ASSERT_AT( g_pFileSystem, 109 );
#else
	if ( !g_pFileSystem )
		return 0;
#endif

	return COM_SetupDirectories() != 0;
}

void FileSystem_Shutdown()
{
	g_pFileSystem->RemoveAllSearchPaths();
	if ( g_pFileSystemModule )
	{
		Sys_UnloadModule( g_pFileSystemModule );
		g_pFileSystemModule = NULL;
	}
}

int FileSystem_SetGameDirectory( const char* defaultDirectory, const char* gameDirectory )
{
	char language[128];
	char path[512];
#if defined( _WIN32 ) && !defined( SWDS_DLL )
	char baseDirectory[MAX_PATH];
#else
	char baseDirectory[4096];
#endif

	g_pFileSystem->RemoveAllSearchPaths();
	language[0] = '\0';

#if defined( _WIN32 )
	char lowViolenceToken[128];
	lowViolenceToken[0] = '\0';
	const char* settingsKey = "Software\\Valve\\Half-Life\\Settings";
	Sys_GetRegKeyValue( settingsKey, "User Token 2", lowViolenceToken, sizeof( lowViolenceToken ) - 1, "" );
	bLowViolenceBuild = Q_strlen( lowViolenceToken ) > 0;
	if ( !bLowViolenceBuild )
	{
		Sys_GetRegKeyValue( settingsKey, "User Token 3", lowViolenceToken, sizeof( lowViolenceToken ) - 1, "" );
		bLowViolenceBuild = Q_strlen( lowViolenceToken ) > 0;
	}
#endif

	if ( !bLowViolenceBuild && SteamApps() && GetGameAppID() == APPID_HALF_LIFE )
		bLowViolenceBuild = SteamApps()->BIsLowViolence();

	const char* steamLanguage = NULL;
	if ( SteamApps() )
		steamLanguage = SteamApps()->GetCurrentGameLanguage();
	if ( steamLanguage )
		strncpy( language, steamLanguage, sizeof( language ) );
	else
		strncpy( language, "english", sizeof( language ) );

	if ( !g_bIsDedicatedServer && !IsGameSubscribed( gameDirectory ) )
		return 0;

	SteamAPI_SetBreakpadAppID( GetGameAppID() );

	bool highDefinition = BEnabledHDAddon();
	bool localized = language[0] && _stricmp( language, "english" );
	const char* directory = gameDirectory ? gameDirectory : defaultDirectory;

	if ( directory )
	{
		if ( bLowViolenceBuild )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_lv", s_pBaseDir, directory );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME" );
		}

		if ( BEnableAddonsFolder() )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_addon", s_pBaseDir, directory );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME" );
		}

		if ( localized )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_%s", s_pBaseDir, directory, language );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME" );

			if ( !COM_CheckParm( "-steam" ) )
			{
				Q_strncpy( baseDirectory, s_pBaseDir, sizeof( baseDirectory ) - 1 );
				baseDirectory[sizeof( baseDirectory ) - 1] = '\0';
				char* gamePath = Q_strstr( baseDirectory, "\\game" );
				if ( gamePath )
				{
					*gamePath = '\0';
					snprintf( path, sizeof( path ) - 1, "%s\\localization\\%s_%s", baseDirectory, directory, language );
					path[sizeof( path ) - 1] = '\0';
					COM_FixSlashes( path );
					g_pFileSystem->AddSearchPathNoWrite( path, "GAME" );
				}
			}
		}

		if ( highDefinition )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_hd", s_pBaseDir, directory );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME" );
		}

		snprintf( path, sizeof( path ) - 1, "%s/%s", s_pBaseDir, directory );
		path[sizeof( path ) - 1] = '\0';
		COM_FixSlashes( path );
		g_pFileSystem->AddSearchPath( path, "GAME" );
		g_pFileSystem->AddSearchPath( path, "GAMECONFIG" );

		snprintf( path, sizeof( path ) - 1, "%s/%s_downloads", s_pBaseDir, directory );
		path[sizeof( path ) - 1] = '\0';
		COM_FixSlashes( path );
		g_pFileSystem->AddSearchPath( path, "GAMEDOWNLOAD" );

		CheckLiblistForFallbackDir( directory, localized, language, bLowViolenceBuild );
	}

	if ( localized )
	{
		if ( bLowViolenceBuild )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_lv", s_pBaseDir, defaultDirectory );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );
		}

		if ( BEnableAddonsFolder() )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_addon", s_pBaseDir, defaultDirectory );
			path[sizeof( path ) - 1] = '\0';
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );
		}

		snprintf( path, sizeof( path ) - 1, "%s/%s_%s", s_pBaseDir, defaultDirectory, language );
		path[sizeof( path ) - 1] = '\0';
		COM_FixSlashes( path );
		g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );

		if ( !COM_CheckParm( "-steam" ) )
		{
			Q_strncpy( baseDirectory, s_pBaseDir, sizeof( baseDirectory ) - 1 );
			baseDirectory[sizeof( baseDirectory ) - 1] = '\0';
			char* gamePath = Q_strstr( baseDirectory, "\\game" );
			if ( gamePath )
			{
				*gamePath = '\0';
				snprintf( path, sizeof( path ) - 1, "%s\\localization\\%s_%s", baseDirectory, defaultDirectory, language );
				path[sizeof( path ) - 1] = '\0';
				COM_FixSlashes( path );
				g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );
			}
		}
	}

	if ( highDefinition )
	{
		snprintf( path, sizeof( path ) - 1, "%s/%s_hd", s_pBaseDir, defaultDirectory );
		path[sizeof( path ) - 1] = '\0';
		COM_FixSlashes( path );
		g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );
	}

	snprintf( path, sizeof( path ) - 1, "%s", s_pBaseDir );
	path[sizeof( path ) - 1] = '\0';
	COM_FixSlashes( path );
	g_pFileSystem->AddSearchPath( path, "BASE" );

	snprintf( path, sizeof( path ) - 1, "%s/%s", s_pBaseDir, defaultDirectory );
	path[sizeof( path ) - 1] = '\0';
	COM_FixSlashes( path );
	g_pFileSystem->AddSearchPathNoWrite( path, "DEFAULTGAME" );

	snprintf( path, sizeof( path ) - 1, "%s/platform", s_pBaseDir );
	path[sizeof( path ) - 1] = '\0';
	COM_FixSlashes( path );
	g_pFileSystem->AddSearchPath( path, "PLATFORM" );

	return 1;
}


void CheckLiblistForFallbackDir( const char* pGameDir, bool bLanguage, const char* pLanguage, bool lowViolence ){
	char path[512];
	char line[512];
	char fallback[128];
#if defined( _WIN32 ) && !defined( SWDS_DLL )
	char baseDir[MAX_PATH];
#else
	char baseDir[4096];
#endif

	snprintf( path, sizeof( path ) - 1, "%s/liblist.gam", pGameDir );
	COM_FixSlashes( path );
	g_pFileSystem->GetLocalCopy( path );

	FileHandle_t file;
	if ( !_stricmp( com_gamedir, pGameDir ) )
	{
		file = FS_Open( "liblist.gam", "rt" );
	}
	else
	{
		snprintf( path, sizeof( path ) - 1, "../%s/liblist.gam", pGameDir );
		COM_FixSlashes( path );
		file = FS_Open( path, "rt" );
	}

	if ( !file )
		return;

	while ( !FS_EndOfFile( file ) )
	{
		line[0] = 0;
		FS_ReadLine( line, sizeof( line ) - 1, file );
		line[sizeof( line ) - 1] = 0;
		if ( _strnicmp( line, "fallback_dir", strlen( "fallback_dir" ) ) )
			continue;

		char* start = strchr( line, '"' );
		if ( !start )
			break;

		char* end = strchr( start + 1, '"' );
		if ( !end )
			break;

		unsigned int len = (unsigned int)( end - start - 1 );
		if ( len >= sizeof( fallback ) - 1 )
			break;
		if ( !len )
			continue;

		strncpy( fallback, start + 1, len );
		fallback[len] = 0;
		if ( !_stricmp( pGameDir, fallback ) )
			break;

		if ( lowViolence )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_lv", s_pBaseDir, fallback );
			path[sizeof( path ) - 1] = 0;
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME_FALLBACK" );
		}

		if ( BEnableAddonsFolder() )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_addon", s_pBaseDir, fallback );
			path[sizeof( path ) - 1] = 0;
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME_FALLBACK" );
		}

		if ( bLanguage && pLanguage )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_%s", s_pBaseDir, fallback, pLanguage );
			path[sizeof( path ) - 1] = 0;
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPath( path, "GAME_FALLBACK" );

			if ( !COM_CheckParm( "-steam" ) )
			{
				Q_strncpy( baseDir, s_pBaseDir, sizeof( baseDir ) - 1 );
				baseDir[sizeof( baseDir ) - 1] = 0;
				char* gamePath = Q_strstr( baseDir, "\\game" );
				if ( gamePath )
				{
					*gamePath = 0;
					snprintf( path, sizeof( path ) - 1, "%s\\localization\\%s_%s", baseDir, fallback, pLanguage );
					path[sizeof( path ) - 1] = 0;
					COM_FixSlashes( path );
					g_pFileSystem->AddSearchPath( path, "GAME_FALLBACK" );
				}
			}
		}

		if ( BEnabledHDAddon() )
		{
			snprintf( path, sizeof( path ) - 1, "%s/%s_hd", s_pBaseDir, fallback );
			path[sizeof( path ) - 1] = 0;
			COM_FixSlashes( path );
			g_pFileSystem->AddSearchPathNoWrite( path, "GAME_FALLBACK" );
		}

		snprintf( path, sizeof( path ) - 1, "%s/%s", s_pBaseDir, fallback );
		path[sizeof( path ) - 1] = 0;
		COM_FixSlashes( path );
		g_pFileSystem->AddSearchPath( path, "GAME_FALLBACK" );

		if ( strcmp( fallback, "valve" ) )
		{
			char* fileName = new char[128];
			snprintf( fileName, 127, "Resource/%s_%%language%%.txt", fallback );
			fileName[127] = 0;
			g_fallbackLocalizationFiles.InsertBefore( g_fallbackLocalizationFiles.Count(), fileName );
			CheckLiblistForFallbackDir( fallback, bLanguage, pLanguage, lowViolence );
		}
		break;
	}

	FS_Close( file );
}

char* GetBaseDirectory()
{
	return s_pBaseDir;
}

CreateInterfaceFn GetFileSystemFactory()
{
	return g_FileSystemFactory;
}

int FileSystem_AddFallbackGameDir( const char* pGameDir )
{
	char language[128];
#if defined( _WIN32 ) && !defined( SWDS_DLL )
	char path[MAX_PATH];
#else
	char path[4096];
#endif
	const char* steamLanguage = NULL;

	language[0] = '\0';
	if ( SteamApps() )
		steamLanguage = SteamApps()->GetCurrentGameLanguage();
	if ( steamLanguage )
		strncpy( language, steamLanguage, sizeof( language ) );
	else
		strncpy( language, "english", sizeof( language ) );

	if ( language[0] && _stricmp( language, "english" ) )
	{
		snprintf( path, sizeof( path ), "%s/%s_%s", s_pBaseDir, pGameDir, language );
		path[sizeof( path ) - 1] = '\0';
		g_pFileSystem->AddSearchPath( path, "GAME" );
	}

	g_pFileSystem->AddSearchPath( pGameDir, "GAME" );

	return 1;
}

static void SetGameContentOption( const char* option, bool ( *isEnabled )() )
{
	if ( cls.state == ca_dedicated || Cmd_Argc() != 2 )
		return;

	bool previous = registry->ReadInt( option, 0 ) > 0;
	registry->WriteInt( option, !_stricmp( Cmd_Argv( 1 ), "1" ) );

	if ( previous != isEnabled() )
		COM_SetupDirectories();
}

void Host_SetHDModels_f()
{
	SetGameContentOption( "hdmodels", BEnabledHDAddon );
}

void Host_SetAddonsFolder_f()
{
	SetGameContentOption( "addons_folder", BEnableAddonsFolder );
}
