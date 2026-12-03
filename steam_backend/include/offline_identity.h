// offline_identity.h — локальный профиль игрока для режима без Steam.
//
// Идентичность детерминированная: она собирается из отпечатка машины и потому
// не меняется между запусками, а на серверах ReUnion (формат тикета SteamEmu)
// превращается в постоянный STEAM_0:X:Y.
#pragma once

#include <cstdint>
#include <cstddef>

namespace offline {

// 30-битный хеш железа (серийник системного тома + имя ПК + MachineGuid + соль).
// Маска 0x3FFFFFFF гарантирует, что после << 1 accountId останется
// положительным в знаковом int32 (требование ReUnion / AMXX).
uint32_t VolumeHash();

// AccountID в формате Steam: (volumeHash << 1), всегда <= 0x7FFFFFFE.
uint32_t AccountID();

// SteamID64 (Universe = Public, AccountType = Individual).
uint64_t SteamID64();

// "STEAM_0:0:<volumeHash>" — то, что увидит игрок и сервер.
void SteamIDString( char* out, size_t size );

// Ник: profile.ini рядом с игрой -> реестр Half-Life -> "Player".
const char* PersonaName();

// Язык игры: profile.ini -> реестр -> "english".
const char* Language();

// AppID игры (Counter-Strike).
uint32_t AppID();

// Заполняет буфер тикета авторизации для connect-пакета.
// Формат — RevEmu (CRevEmuAuthorizer в reunion_authorizers.cpp):
//   Version == 0x4A, Hash == revHash(key), RevSignature == "rev",
//   SteamID == (Hash << 1), key — 16-значная десятичная строка.
// RevEmu проверяется ReUnion раньше SteamEmu и разрешён по умолчанию
// (cid_RevEmu = 1), поэтому тикет принимают дефолтные ReHLDS-серверы.
// Возвращает количество записанных байт (0, если буфер мал).
int BuildAuthTicket( void* out, int maxSize, bool secure );

// Перечитывает profile.ini (вызывается при старте и по команде из консоли).
void ReloadProfile();

} // namespace offline
