// steam_backend.h — единый интерфейс Steam-подсистемы (архитектура GoldClient).
//
// Движок (hw.dll), клиентская DLL и GameUI больше не зависят от конкретной
// реализации Steam: они видят один и тот же C-API `steam_api.dll`, за которым
// стоит либо настоящий клиент Valve (RealSteamProvider), либо автономный
// провайдер (OfflineSteamProvider) с детерминированным SteamID и Non-Steam
// тикетом для серверов ReHLDS + ReUnion.
#pragma once

#include <cstdint>
#include <cstddef>

#if defined( STEAM_BACKEND_EXPORTS )
#define SB_API extern "C" __declspec( dllexport )
#else
#define SB_API extern "C" __declspec( dllimport )
#endif

// Аватарка друга в виде RGBA-буфера (для отрисовки в TAB / scoreboard).
struct FriendAvatarRGBA
{
    int width;
    int height;
    const uint8_t* rgba_data;
};

// Абстракция бэкенда. Реализации: RealSteamProvider, OfflineSteamProvider.
class ISteamBackend
{
public:
    virtual ~ISteamBackend() = default;

    // Жизненный цикл
    virtual bool Init( bool allowOfficialSteam ) = 0;
    virtual void Shutdown() = 0;
    virtual void RunFrame() = 0;
    virtual bool IsRealSteamActive() const = 0;

    // Идентификация и профиль
    virtual uint64_t GetSteamID64() const = 0;
    virtual const char* GetPersonaName() const = 0;
    virtual const char* GetCurrentGameLanguage() const = 0;

    // Социальные функции для HUD / scoreboard (client.dll)
    virtual bool IsFriend( uint64_t steamID64 ) const = 0;
    virtual const char* GetPlayerNickname( uint64_t steamID64 ) const = 0;
    virtual bool GetAvatarRGBA( uint64_t steamID64, FriendAvatarRGBA& outAvatar ) = 0;

    // Авторизация при подключении к игровому серверу (connect-пакет).
    // Возвращает размер записанного в buf тикета (Steam AuthSessionTicket либо
    // эмулированный Non-Steam тикет).
    virtual uint32_t InitiateGameConnection( void* outBuf, uint32_t maxBufSize, uint64_t serverSteamID,
                                             uint32_t serverIP, uint16_t serverPort, bool isSecure ) = 0;
    virtual void TerminateGameConnection( uint32_t serverIP, uint16_t serverPort ) = 0;
};

// ------------------------------------------------------------------ управление
// Включает/выключает интеграцию со Steam (квар cl_steam_integration).
// Должно вызываться движком ДО SteamAPI_Init(); при изменении на ходу
// подсистема переинициализируется.
SB_API void SteamBackend_SetEnabled( int enabled );

// Режим, который реально работает: 1 — настоящий Steam, 0 — автономный.
SB_API int SteamBackend_IsRealSteam( void );

// SteamID и ник активного бэкенда (для вывода в консоль и в userinfo).
SB_API unsigned long long SteamBackend_GetSteamID64( void );
SB_API const char* SteamBackend_GetPersonaName( void );

// "auto" | "steam" | "offline" — как в CS16_STEAM_MODE / cs16_steam_mode.txt.
SB_API void SteamBackend_SetMode( const char* mode );

// Перечитывает profile.ini (ник/язык) и сбрасывает кэш отпечатка машины.
SB_API void SteamBackend_ReloadProfile( void );
