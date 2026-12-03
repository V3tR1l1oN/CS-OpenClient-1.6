// offline_avatars.h — загрузка реальных аватаров Steam-игроков без Steam-клиента.
// Для каждого SteamID64 из userinfo (*sid) делается запрос к публичному XML-профилю
// steamcommunity.com, оттуда берётся URL аватара, картинка кэшируется на диске
// и отдаётся движку через ISteamFriends::GetSmall/Medium/LargeFriendAvatar.
#pragma once

#include <cstdint>

namespace offline
{
void AvatarsInit();
void AvatarsShutdown();
void AvatarsRequest( uint64_t steamID64 );
bool AvatarsEnabled();

// 1 — T по умолчанию, 2 — CT по умолчанию, 3..8 — портреты T, 9..14 — портреты CT.
uint64_t SystemAvatarId( int index );
} // namespace offline
