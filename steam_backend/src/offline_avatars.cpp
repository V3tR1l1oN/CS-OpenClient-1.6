// offline_avatars.cpp — реальные аватары Steam-игроков в non-Steam клиенте.
//
// Сервер (ReHLDS + ReUnion) передаёт в userinfo поле *sid — 64-битный SteamID.
// У настоящих Steam-игроков это настоящий ID, у non-Steam — поддельный. Мы
// спрашиваем публичный XML-профиль steamcommunity.com (без API-ключа), берём
// оттуда ссылку на аватар, скачиваем PNG, кладём в кэш и отдаём движку как
// обычный image handle через offline_friends::AddRemoteProfile().
//
// Если профиля нет (non-Steam/поддельный ID) — аватара нет, то есть в табло
// автоматически видно, кто реально сидит через Steam.

#include <windows.h>
#include <wincodec.h>
#include <winhttp.h>
#include <objbase.h>

#include "offline_avatars.h"
#include "offline_friends.h"
#include "backend_internal.h"
#include "../../external/steamworks/steamclientpublic.h"

#include <png.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#pragma comment( lib, "winhttp.lib" )
#pragma comment( lib, "windowscodecs.lib" )

namespace offline
{
namespace
{
std::deque<uint64_t> g_queue;
std::unordered_set<uint64_t> g_queued;
std::unordered_set<uint64_t> g_done;
CRITICAL_SECTION g_lock;
HANDLE g_event = nullptr;
HANDLE g_thread = nullptr;
volatile LONG g_stop = 0;
bool g_enabled = true;

struct Badge
{
	std::vector<uint8_t> rgba;
	uint32_t width = 0;
	uint32_t height = 0;
};
Badge g_badge;

void Lock()
{
	EnterCriticalSection( &g_lock );
}

void Unlock()
{
	LeaveCriticalSection( &g_lock );
}

std::string ExeDirectory()
{
	char path[MAX_PATH] = {};
	GetModuleFileNameA( nullptr, path, static_cast<DWORD>( sizeof( path ) ) );
	char* slash = strrchr( path, '\\' );
	if ( slash )
		*slash = '\0';
	return std::string( path );
}

std::string CachePath( uint64_t id )
{
	char name[64] = {};
	_snprintf_s( name, sizeof( name ), _TRUNCATE, "%llu.png", static_cast<unsigned long long>( id ) );
	return ExeDirectory() + "\\avatars_cache\\" + name;
}

bool FileExists( const char* path )
{
	return GetFileAttributesA( path ) != INVALID_FILE_ATTRIBUTES;
}

std::string HtmlDecode( std::string value )
{
	for ( ;; )
	{
		const size_t pos = value.find( '&' );
		if ( pos == std::string::npos )
			break;
		const size_t end = value.find( ';', pos );
		if ( end == std::string::npos || end - pos > 12 )
			break;
		const std::string entity = value.substr( pos + 1, end - pos - 1 );
		const char* replacement = nullptr;
		if ( entity == "amp" ) replacement = "&";
		else if ( entity == "lt" ) replacement = "<";
		else if ( entity == "gt" ) replacement = ">";
		else if ( entity == "quot" ) replacement = "\"";
		else if ( entity == "apos" ) replacement = "'";
		if ( !replacement )
		{
			// Пропустить неизвестную сущность, чтобы не зациклиться.
			value.replace( pos, end - pos + 1, "?" );
			continue;
		}
		value.replace( pos, end - pos + 1, replacement );
	}
	return value;
}

std::string TagValue( const std::string& xml, const char* tag )
{
	std::string open = "<";
	open += tag;
	open += ">";
	const size_t begin = xml.find( open );
	if ( begin == std::string::npos )
		return std::string();
	const size_t start = begin + open.size();
	std::string close = "</";
	close += tag;
	close += ">";
	const size_t end = xml.find( close, start );
	if ( end == std::string::npos )
		return std::string();
	std::string value = xml.substr( start, end - start );
	if ( value.compare( 0, 9, "<![CDATA[" ) == 0 && value.size() >= 12
		&& value.compare( value.size() - 3, 3, "]]>" ) == 0 )
		value = value.substr( 9, value.size() - 12 );
	const size_t first = value.find_first_not_of( " \t\r\n" );
	if ( first == std::string::npos )
		return std::string();
	const size_t last = value.find_last_not_of( " \t\r\n" );
	return value.substr( first, last - first + 1 );
}

bool HttpGetUtf8( const char* host, const char* path, std::string& out )
{
	const int hostLen = MultiByteToWideChar( CP_UTF8, 0, host, -1, nullptr, 0 );
	const int pathLen = MultiByteToWideChar( CP_UTF8, 0, path, -1, nullptr, 0 );
	if ( hostLen <= 0 || pathLen <= 0 )
		return false;
	std::vector<wchar_t> wideHost( static_cast<size_t>( hostLen ) );
	std::vector<wchar_t> widePath( static_cast<size_t>( pathLen ) );
	MultiByteToWideChar( CP_UTF8, 0, host, -1, wideHost.data(), hostLen );
	MultiByteToWideChar( CP_UTF8, 0, path, -1, widePath.data(), pathLen );

	HINTERNET session = WinHttpOpen( L"CS16-OpenClient/1.0 (Steam avatars)", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
		WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	if ( !session )
		return false;
	WinHttpSetTimeouts( session, 5000, 5000, 10000, 15000 );

	HINTERNET connect = WinHttpConnect( session, wideHost.data(), INTERNET_DEFAULT_HTTPS_PORT, 0 );
	if ( !connect )
	{
		WinHttpCloseHandle( session );
		return false;
	}

	HINTERNET request = WinHttpOpenRequest( connect, L"GET", widePath.data(), nullptr,
		WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE );
	if ( !request || !WinHttpSendRequest( request, nullptr, 0, nullptr, 0, 0, 0 )
		|| !WinHttpReceiveResponse( request, nullptr ) )
	{
		if ( request ) WinHttpCloseHandle( request );
		WinHttpCloseHandle( connect );
		WinHttpCloseHandle( session );
		return false;
	}

	DWORD status = 0;
	DWORD size = sizeof( status );
	WinHttpQueryHeaders( request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX );
	if ( status >= 300 && status < 400 )
	{
		// steamcommunity иногда редиректит на канонический URL; повторим один раз.
		wchar_t location[1024] = {};
		DWORD locSize = sizeof( location );
		if ( WinHttpQueryHeaders( request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
				 location, &locSize, WINHTTP_NO_HEADER_INDEX ) )
		{
			char url[1024] = {};
			WideCharToMultiByte( CP_UTF8, 0, location, -1, url, sizeof( url ), nullptr, nullptr );
			const char* scheme = strstr( url, "://" );
			if ( scheme )
			{
				const char* slash = strchr( scheme + 3, '/' );
				if ( slash )
				{
					std::string nextHost( scheme + 3, slash - ( scheme + 3 ) );
					WinHttpCloseHandle( request );
					WinHttpCloseHandle( connect );
					WinHttpCloseHandle( session );
					return HttpGetUtf8( nextHost.c_str(), slash, out );
				}
			}
		}
	}

	out.clear();
	DWORD available = 0;
	do
	{
		available = 0;
		if ( !WinHttpQueryDataAvailable( request, &available ) )
			break;
		if ( available == 0 )
			break;
		std::vector<char> chunk( static_cast<size_t>( available ) + 1 );
		DWORD read = 0;
		if ( !WinHttpReadData( request, chunk.data(), available, &read ) || read == 0 )
			break;
		out.append( chunk.data(), read );
	} while ( true );

	WinHttpCloseHandle( request );
	WinHttpCloseHandle( connect );
	WinHttpCloseHandle( session );
	return status >= 200 && status < 300 && !out.empty();
}

bool DownloadAvatar( const std::string& url, std::string& png )
{
	const size_t scheme = url.find( "://" );
	if ( scheme == std::string::npos )
		return false;
	const size_t slash = url.find( '/', scheme + 3 );
	if ( slash == std::string::npos )
		return false;
	return HttpGetUtf8( url.substr( scheme + 3, slash - scheme - 3 ).c_str(), url.substr( slash ).c_str(), png );
}

// Steam отдаёт аватары в JPEG, локальные файлы пользователя — в PNG. WIC
// понимает оба формата, поэтому декодируем через него.
bool DecodeImage( const std::string& bytes, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height )
{
	CoInitializeEx( nullptr, COINIT_APARTMENTTHREADED );
	IWICImagingFactory* factory = nullptr;
	IWICStream* stream = nullptr;
	IWICBitmapDecoder* decoder = nullptr;
	IWICBitmapFrameDecode* frame = nullptr;
	IWICFormatConverter* converter = nullptr;
	bool ok = false;

	do
	{
		if ( FAILED( CoCreateInstance( CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
				 IID_IWICImagingFactory, reinterpret_cast<void**>( &factory ) ) ) )
			break;
		if ( FAILED( factory->CreateStream( &stream ) ) )
			break;
		if ( FAILED( stream->InitializeFromMemory( reinterpret_cast<BYTE*>( const_cast<char*>( bytes.data() ) ),
				 static_cast<DWORD>( bytes.size() ) ) ) )
			break;
		if ( FAILED( factory->CreateDecoderFromStream( stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder ) ) )
			break;
		if ( FAILED( decoder->GetFrame( 0, &frame ) ) )
			break;
		if ( FAILED( frame->GetSize( &width, &height ) ) || width == 0 || height == 0 )
			break;
		if ( FAILED( factory->CreateFormatConverter( &converter ) ) )
			break;
		if ( FAILED( converter->Initialize( frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
				 nullptr, 0.0, WICBitmapPaletteTypeMedianCut ) ) )
			break;

		std::vector<uint8_t> bgra( static_cast<size_t>( width ) * height * 4 );
		if ( FAILED( converter->CopyPixels( nullptr, width * 4, static_cast<UINT>( bgra.size() ), bgra.data() ) ) )
			break;

		rgba.resize( bgra.size() );
		for ( size_t i = 0; i < bgra.size(); i += 4 )
		{
			rgba[i] = bgra[i + 2];
			rgba[i + 1] = bgra[i + 1];
			rgba[i + 2] = bgra[i];
			rgba[i + 3] = bgra[i + 3];
		}
		ok = true;
	} while ( false );

	if ( !ok )
		rgba.clear();
	if ( converter ) converter->Release();
	if ( frame ) frame->Release();
	if ( decoder ) decoder->Release();
	if ( stream ) stream->Release();
	if ( factory ) factory->Release();
	CoUninitialize();
	return ok;
}

bool LoadCached( uint64_t id, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height )
{
	const std::string path = CachePath( id );
	if ( !FileExists( path.c_str() ) )
		return false;
	std::ifstream file( path.c_str(), std::ios::binary );
	if ( !file.is_open() )
		return false;
	const std::string png( ( std::istreambuf_iterator<char>( file ) ), std::istreambuf_iterator<char>() );
	return DecodeImage( png, rgba, width, height );
}

bool ReadFileBytes( const std::string& path, std::string& bytes )
{
	std::ifstream file( path.c_str(), std::ios::binary );
	if ( !file.is_open() )
		return false;
	bytes.assign( std::istreambuf_iterator<char>( file ), std::istreambuf_iterator<char>() );
	return !bytes.empty();
}

void LoadBundle()
{
	struct Entry { int index; const char* file; };
	const Entry entries[] = {
		{ 1, "avatars\\default_t.png" }, { 2, "avatars\\default_ct.png" },
		{ 3, "avatars\\t01.png" }, { 4, "avatars\\t02.png" }, { 5, "avatars\\t03.png" },
		{ 6, "avatars\\t04.png" }, { 7, "avatars\\t05.png" }, { 8, "avatars\\t06.png" },
		{ 9, "avatars\\ct01.png" }, { 10, "avatars\\ct02.png" }, { 11, "avatars\\ct03.png" },
		{ 12, "avatars\\ct04.png" }, { 13, "avatars\\ct05.png" }, { 14, "avatars\\ct06.png" },
	};

	for ( const Entry& entry : entries )
	{
		std::string bytes;
		if ( !ReadFileBytes( ExeDirectory() + "\\" + entry.file, bytes ) )
			continue;
		std::vector<uint8_t> rgba;
		uint32_t width = 0, height = 0;
		if ( DecodeImage( bytes, rgba, width, height ) )
			AddSystemAvatar( SystemAvatarId( entry.index ), rgba.data(), width, height );
	}

	std::string badgeBytes;
	if ( ReadFileBytes( ExeDirectory() + "\\avatars\\badge.png", badgeBytes ) )
		DecodeImage( badgeBytes, g_badge.rgba, g_badge.width, g_badge.height );

	SB_Log( "avatars: team/portrait bundle loaded (badge %ux%u)", g_badge.width, g_badge.height );
}

// Значок Steam — отдельный маленький UI-элемент справа от аватара. Чтобы не
// менять раскладку VGUI, аккуратно вклеиваем его в правый нижний угол картинки.
void ApplyBadge( std::vector<uint8_t>& rgba, uint32_t width, uint32_t height )
{
	if ( g_badge.rgba.empty() || !g_badge.width || !g_badge.height
		|| width < g_badge.width || height < g_badge.height )
		return;

	const uint32_t x0 = width - g_badge.width;
	const uint32_t y0 = height - g_badge.height;
	for ( uint32_t y = 0; y < g_badge.height; ++y )
	{
		for ( uint32_t x = 0; x < g_badge.width; ++x )
		{
			const size_t src = ( static_cast<size_t>( y ) * g_badge.width + x ) * 4;
			const size_t dst = ( static_cast<size_t>( y0 + y ) * width + x0 + x ) * 4;
			const double alpha = g_badge.rgba[src + 3] / 255.0;
			if ( alpha <= 0.0 )
				continue;
			for ( int c = 0; c < 3; ++c )
				rgba[dst + c] = static_cast<uint8_t>(
					g_badge.rgba[src + c] * alpha + rgba[dst + c] * ( 1.0 - alpha ) );
			rgba[dst + 3] = 255;
		}
	}
}

void Process( uint64_t id )
{
	std::vector<uint8_t> rgba;
	uint32_t width = 0;
	uint32_t height = 0;
	std::string nick;

	if ( !LoadCached( id, rgba, width, height ) )
	{
		char profilePath[128] = {};
		_snprintf_s( profilePath, sizeof( profilePath ), _TRUNCATE,
			"/profiles/%llu/?xml=1", static_cast<unsigned long long>( id ) );

		std::string xml;
		if ( !HttpGetUtf8( "steamcommunity.com", profilePath, xml )
			|| xml.find( "<profile>" ) == std::string::npos )
		{
			SB_Log( "avatars: no Steam profile for %llu (non-Steam?)", static_cast<unsigned long long>( id ) );
			return;
		}

		nick = HtmlDecode( TagValue( xml, "steamID" ) );
		std::string url = HtmlDecode( TagValue( xml, "avatarMedium" ) );
		if ( url.empty() )
			url = HtmlDecode( TagValue( xml, "avatarIcon" ) );
		if ( url.empty() )
			return;

		std::string png;
		if ( !DownloadAvatar( url, png ) || !DecodeImage( png, rgba, width, height ) )
			return;

		const std::string folder = ExeDirectory() + "\\avatars_cache";
		CreateDirectoryA( folder.c_str(), nullptr );
		std::ofstream cache( CachePath( id ).c_str(), std::ios::binary | std::ios::trunc );
		cache.write( png.data(), static_cast<std::streamsize>( png.size() ) );
	}

	ApplyBadge( rgba, width, height );
	AddRemoteProfile( id, nick.c_str(), rgba.data(), width, height );
}

DWORD WINAPI Worker( LPVOID )
{
	while ( !g_stop )
	{
		WaitForSingleObject( g_event, 1000 );
		if ( g_stop )
			break;
		ResetEvent( g_event );

		uint64_t id = 0;
		for ( ;; )
		{
			Lock();
			if ( g_queue.empty() )
			{
				Unlock();
				break;
			}
			id = g_queue.front();
			g_queue.pop_front();
			Unlock();

			Process( id );
			Lock();
			g_done.insert( id );
			Unlock();
		}
	}
	return 0;
}

void LoadSettings()
{
	g_enabled = true;
	const std::string path = ExeDirectory() + "\\cs16_avatars.ini";
	std::ifstream file( path.c_str() );
	if ( !file.is_open() )
		return;
	std::string line;
	while ( std::getline( file, line ) )
	{
		const size_t eq = line.find( '=' );
		if ( eq == std::string::npos )
			continue;
		std::string key = line.substr( 0, eq );
		std::string value = line.substr( eq + 1 );
		key.erase( std::remove_if( key.begin(), key.end(), isspace ), key.end() );
		value.erase( std::remove_if( value.begin(), value.end(), isspace ), value.end() );
		if ( key == "enabled" && value == "0" )
			g_enabled = false;
	}
}
} // namespace

bool AvatarsEnabled()
{
	return g_enabled;
}

uint64_t SystemAvatarId( int index )
{
	const CSteamID id( 0x00A00000u + static_cast<uint32_t>( index ), k_EUniverseInvalid,
		k_EAccountTypeInvalid );
	return id.ConvertToUint64();
}

void AvatarsInit()
{
	InitializeCriticalSectionAndSpinCount( &g_lock, 4000 );
	LoadSettings();
	if ( !g_enabled )
	{
		SB_Log( "avatars: disabled by cs16_avatars.ini" );
		return;
	}
	LoadBundle();
	g_event = CreateEvent( nullptr, TRUE, FALSE, nullptr );
	g_stop = 0;
	g_thread = CreateThread( nullptr, 0, Worker, nullptr, 0, nullptr );
	SB_Log( "avatars: Steam Web avatar loader started" );
}

void AvatarsShutdown()
{
	if ( !g_thread )
	{
		DeleteCriticalSection( &g_lock );
		return;
	}
	g_stop = 1;
	SetEvent( g_event );
	WaitForSingleObject( g_thread, 30000 );
	CloseHandle( g_thread );
	CloseHandle( g_event );
	g_thread = nullptr;
	g_event = nullptr;
	g_queue.clear();
	g_queued.clear();
	g_done.clear();
	DeleteCriticalSection( &g_lock );
}

void AvatarsRequest( uint64_t id )
{
	if ( !g_enabled || !g_thread || id == 0 )
		return;
	Lock();
	if ( g_queued.find( id ) != g_queued.end() || g_done.find( id ) != g_done.end() )
	{
		Unlock();
		return;
	}
	g_queued.insert( id );
	g_queue.push_back( id );
	Unlock();
	SetEvent( g_event );
}
} // namespace offline
