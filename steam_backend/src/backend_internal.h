// backend_internal.h — внутренний контракт между менеджером и провайдерами.
#pragma once

#include "steam_backend.h"

namespace sb {

// Бэкенд, который умеет отдавать интерфейсы по версии строки.
class Provider : public ISteamBackend
{
public:
    // Интерфейс по версии из SteamInternal_FindOrCreateUserInterface.
    virtual void* FindInterface( const char* version ) = 0;
    // То же для GameServer-контекста.
    virtual void* FindGameServerInterface( const char* version ) = 0;
    // SteamInternal_ContextInit с точной семантикой Valve.
    virtual void* ContextInit( void* contextInitData ) = 0;
    // Адрес функции из настоящей библиотеки (nullptr в автономном режиме).
    virtual void* Proc( const char* name ) = 0;
};

Provider& Real();
Provider& Offline();

// Текущее состояние менеджера.
bool IsEnabled();
void SetEnabled( bool enabled );
void SetMode( const char* mode );       // "auto" | "steam" | "offline"
const char* Mode();

// Колбэки, зарегистрированные до Init(): в автономном режиме — no-op,
// в режиме настоящего Steam — переигрываются после SteamAPI_Init.
void RegisterCallback( void* callback, int id );
void UnregisterCallback( void* callback, int id );

// Инициализация/останов/кадр. Возвращает false, только если не удалось
// поднять ни один бэкенд (на практике не бывает: автономный всегда работает).
bool Init();
void Shutdown();
void RunFrame();

// Активный провайдер (nullptr, пока Init() не вызван).
Provider* Active();
// То же, но с ленивой инициализацией под одной блокировкой: без неё
// проверка и повторное чтение указателя успевали разъехаться с Shutdown.
Provider* ActiveOrInit();
bool IsRealActive();

} // namespace sb

// Диагностика: пишет строку в steam_backend.log рядом с игрой и в
// OutputDebugString. Нужна, чтобы понимать, какой режим выбрался.
void SB_Log( const char* fmt, ... );
