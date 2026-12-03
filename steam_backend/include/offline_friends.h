// offline_friends.h — локальный список друзей и аватаров для офлайн-бэкенда.
// Файл cs16_friends.ini рядом с hl.exe:
//   # SteamID64|ник|пук_к_аватару.png (необязательно)
//   76561198000000001|Брат|avatars/brat.png
#pragma once

#include <cstddef>
#include <cstdint>

struct FriendAvatarRGBA;

namespace offline
{
void FriendsInit();
void FriendsShutdown();

bool IsFriend( uint64_t steamID64 );
const char* FriendNickname( uint64_t steamID64 );
int FriendAvatarHandle( uint64_t steamID64, int sizeClass ); // 0=small, 1=medium, 2=large

int FriendCount();
uint64_t FriendByIndex( int index );

bool GetImageSize( int handle, uint32_t* width, uint32_t* height );
bool GetImageRGBA( int handle, uint8_t* dest, int destBytes );

void AddRemoteProfile( uint64_t steamID64, const char* nick, const void* rgba, uint32_t width, uint32_t height );
void AddSystemAvatar( uint64_t steamID64, const void* rgba, uint32_t width, uint32_t height );

bool SetRichPresence( const char* key, const char* value );
void ClearRichPresence();
const char* GetRichPresence( const char* key );
int RichPresenceKeyCount();
const char* RichPresenceKeyByIndex( int index );
} // namespace offline
