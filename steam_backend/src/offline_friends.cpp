// offline_friends.cpp — локальные друзья/аватары/Rich Presence + удалённые
// аватары Steam-игроков, подгруженные через Steam Web (offline_avatars.cpp).
#include "offline_friends.h"

#include "backend_internal.h" // SB_Log
#include "../../external/steamworks/steamclientpublic.h"

#include <png.h>

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace offline
{
namespace
{
struct Friend
{
	uint64_t id = 0;
	std::string nick;
	std::vector<uint8_t> rgba;
	uint32_t width = 0;
	uint32_t height = 0;
};

std::vector<std::shared_ptr<Friend>> g_friends;
std::unordered_map<uint64_t, std::shared_ptr<Friend>> g_remote; // Steam-игроки с сервера
std::map<int, std::shared_ptr<Friend>> g_handles;               // image handle -> запись
std::unordered_map<uint64_t, std::shared_ptr<Friend>> g_system;  // командные/выбираемые аватары
std::map<std::string, std::string> g_rich;
CRITICAL_SECTION g_lock;
bool g_lockReady = false;

void Lock()
{
	if ( !g_lockReady )
	{
		InitializeCriticalSectionAndSpinCount( &g_lock, 4000 );
		g_lockReady = true;
	}
	EnterCriticalSection( &g_lock );
}

void Unlock()
{
	LeaveCriticalSection( &g_lock );
}

std::string Trim( const std::string& value )
{
	const size_t begin = value.find_first_not_of( " \t\r\n" );
	if ( begin == std::string::npos )
		return std::string();
	const size_t end = value.find_last_not_of( " \t\r\n" );
	return value.substr( begin, end - begin + 1 );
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

std::string ResolvePath( const std::string& path )
{
	if ( path.empty() )
		return std::string();
	if ( path[0] == '\\' || path[0] == '/' || ( path.size() > 1 && path[1] == ':' ) )
		return path;
	return ExeDirectory() + "\\" + path;
}

bool LoadAvatar( Friend& entry, const std::string& file )
{
	const std::string path = ResolvePath( file );
	if ( path.empty() )
		return false;

	png_image image = {};
	image.version = PNG_IMAGE_VERSION;
	if ( png_image_begin_read_from_file( &image, path.c_str() ) == 0 )
		return false;

	image.format = PNG_FORMAT_RGBA;
	const size_t bytes = PNG_IMAGE_SIZE( image );
	entry.rgba.resize( bytes );
	const bool ok = png_image_finish_read( &image, nullptr, entry.rgba.data(), 0, nullptr ) != 0;
	if ( ok )
	{
		entry.width = image.width;
		entry.height = image.height;
	}
	else
	{
		entry.rgba.clear();
	}
	png_image_free( &image );
	return ok;
}

void LoadConfig()
{
	Lock();
	g_friends.clear();
	g_remote.clear();
	g_system.clear();
	g_handles.clear();
	Unlock();

	const std::string path = ExeDirectory() + "\\cs16_friends.ini";
	std::ifstream file( path.c_str() );
	if ( !file.is_open() )
	{
		SB_Log( "friends: no %s (avatars/friends disabled)", path.c_str() );
		return;
	}

	std::string line;
	while ( std::getline( file, line ) )
	{
		const std::string text = Trim( line );
		if ( text.empty() || text[0] == '#' || text[0] == ';' )
			continue;

		const size_t p1 = text.find( '|' );
		if ( p1 == std::string::npos )
			continue;
		const size_t p2 = text.find( '|', p1 + 1 );
		const uint64_t id = _strtoui64( Trim( text.substr( 0, p1 ) ).c_str(), nullptr, 10 );
		if ( id == 0 )
			continue;

		auto entry = std::make_shared<Friend>();
		entry->id = id;
		entry->nick = Trim( text.substr( p1 + 1, p2 == std::string::npos ? std::string::npos : p2 - p1 - 1 ) );
		if ( p2 != std::string::npos )
			LoadAvatar( *entry, Trim( text.substr( p2 + 1 ) ) );

		Lock();
		const int slot = static_cast<int>( g_friends.size() );
		g_friends.push_back( entry );
		g_handles[1 + slot] = entry;
		g_handles[1001 + slot] = entry;
		g_handles[2001 + slot] = entry;
		Unlock();
	}

	Lock();
	const size_t count = g_friends.size();
	Unlock();
	SB_Log( "friends: loaded %zu friend(s) from %s", count, path.c_str() );
}
} // namespace

void FriendsInit()
{
	LoadConfig();
}

void FriendsShutdown()
{
	Lock();
	g_friends.clear();
	g_remote.clear();
	g_system.clear();
	g_handles.clear();
	g_rich.clear();
	Unlock();
}

void AddRemoteProfile( uint64_t steamID64, const char* nick, const void* rgba, uint32_t width, uint32_t height )
{
	if ( steamID64 == 0 || !rgba )
		return;

	auto entry = std::make_shared<Friend>();
	entry->id = steamID64;
	entry->nick = nick ? nick : "";
	entry->width = width;
	entry->height = height;
	entry->rgba.resize( static_cast<size_t>( width ) * height * 4 );
	std::memcpy( entry->rgba.data(), rgba, entry->rgba.size() );

	Lock();
	g_remote[steamID64] = entry;
	// 3001+ — диапазон для аватаров, пришедших с Steam Web.
	int handle = 3001;
	while ( g_handles.find( handle ) != g_handles.end() )
		++handle;
	g_handles[handle] = entry;
	Unlock();

	SB_Log( "friends: Steam avatar for %llu (%dx%d, handle %d)",
		static_cast<unsigned long long>( steamID64 ), width, height, handle );
}

void AddSystemAvatar( uint64_t steamID64, const void* rgba, uint32_t width, uint32_t height )
{
	if ( steamID64 == 0 || !rgba )
		return;

	auto entry = std::make_shared<Friend>();
	entry->id = steamID64;
	entry->width = width;
	entry->height = height;
	entry->rgba.resize( static_cast<size_t>( width ) * height * 4 );
	std::memcpy( entry->rgba.data(), rgba, entry->rgba.size() );

	Lock();
	g_system[steamID64] = entry;
	int handle = 4001;
	while ( g_handles.find( handle ) != g_handles.end() )
		++handle;
	g_handles[handle] = entry;
	Unlock();
}

bool IsFriend( uint64_t steamID64 )
{
	Lock();
	const bool local = std::any_of( g_friends.begin(), g_friends.end(),
		[steamID64]( const std::shared_ptr<Friend>& f ) { return f->id == steamID64; } );
	const bool remote = g_remote.find( steamID64 ) != g_remote.end();
	Unlock();
	return local || remote;
}

const char* FriendNickname( uint64_t steamID64 )
{
	Lock();
	const char* nick = nullptr;
	for ( const auto& f : g_friends )
	{
		if ( f->id == steamID64 )
		{
			nick = f->nick.c_str();
			break;
		}
	}
	if ( !nick )
	{
		const auto it = g_remote.find( steamID64 );
		if ( it != g_remote.end() )
			nick = it->second->nick.c_str();
	}
	Unlock();
	return nick;
}

int FriendAvatarHandle( uint64_t steamID64, int sizeClass )
{
	const int base = sizeClass == 0 ? 1 : ( sizeClass == 1 ? 1001 : 2001 );
	Lock();
	int handle = 0;
	for ( size_t i = 0; i < g_friends.size(); ++i )
	{
		if ( g_friends[i]->id == steamID64 && !g_friends[i]->rgba.empty() )
		{
			handle = base + static_cast<int>( i );
			break;
		}
	}
	if ( handle == 0 )
	{
		const auto system = g_system.find( steamID64 );
		if ( system != g_system.end() && !system->second->rgba.empty() )
		{
			for ( const auto& item : g_handles )
			{
				if ( item.second == system->second )
				{
					handle = item.first;
					break;
				}
			}
		}
	}
	if ( handle == 0 )
	{
		for ( const auto& item : g_handles )
		{
			const auto& entry = item.second;
			if ( entry->id == steamID64 && !entry->rgba.empty() && item.first >= 3001 )
			{
				handle = item.first;
				break;
			}
		}
	}
	Unlock();
	return handle;
}

int FriendCount()
{
	Lock();
	const int count = static_cast<int>( g_friends.size() );
	Unlock();
	return count;
}

uint64_t FriendByIndex( int index )
{
	Lock();
	uint64_t id = 0;
	if ( index >= 0 && static_cast<size_t>( index ) < g_friends.size() )
		id = g_friends[static_cast<size_t>( index )]->id;
	Unlock();
	return id;
}

bool GetImageSize( int handle, uint32_t* width, uint32_t* height )
{
	if ( !width || !height )
		return false;
	Lock();
	const auto it = g_handles.find( handle );
	if ( it == g_handles.end() || it->second->rgba.empty() )
	{
		Unlock();
		return false;
	}
	*width = it->second->width;
	*height = it->second->height;
	Unlock();
	return true;
}

bool GetImageRGBA( int handle, uint8_t* dest, int destBytes )
{
	if ( !dest )
		return false;
	Lock();
	const auto it = g_handles.find( handle );
	if ( it == g_handles.end() || it->second->rgba.empty()
		|| destBytes < static_cast<int>( it->second->rgba.size() ) )
	{
		Unlock();
		return false;
	}
	std::memcpy( dest, it->second->rgba.data(), it->second->rgba.size() );
	Unlock();
	return true;
}

bool SetRichPresence( const char* key, const char* value )
{
	if ( !key || !*key )
		return false;
	Lock();
	g_rich[key] = value ? value : "";
	Unlock();
	return true;
}

void ClearRichPresence()
{
	Lock();
	g_rich.clear();
	Unlock();
}

const char* GetRichPresence( const char* key )
{
	if ( !key )
		return nullptr;
	Lock();
	const auto it = g_rich.find( key );
	const char* value = it == g_rich.end() ? nullptr : it->second.c_str();
	Unlock();
	return value;
}

int RichPresenceKeyCount()
{
	Lock();
	const int count = static_cast<int>( g_rich.size() );
	Unlock();
	return count;
}

const char* RichPresenceKeyByIndex( int index )
{
	if ( index < 0 )
		return nullptr;
	Lock();
	if ( static_cast<size_t>( index ) >= g_rich.size() )
	{
		Unlock();
		return nullptr;
	}
	auto it = g_rich.begin();
	std::advance( it, index );
	const char* key = it->first.c_str();
	Unlock();
	return key;
}
} // namespace offline
