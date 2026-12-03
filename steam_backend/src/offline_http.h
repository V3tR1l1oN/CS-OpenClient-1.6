#pragma once

// Рабочий ISteamHTTP для автономного режима: движок качает ресурсы серверов
// (FastDL, диалог "Verifying and downloading resources...") только через
// SteamHTTP (engine/download.cpp). Без него очередь загрузок никогда не
// стартует (StartNewDownload early-return при SteamHTTP()==nullptr) и
// подключение к серверу виснет на этом диалоге.
void* Offline_GetSteamHTTP();

void Offline_HTTPRegisterCallResult( void* callback, unsigned long long call );
void Offline_HTTPUnregisterCallResult( void* callback, unsigned long long call );

// Вызывать из sb::RunFrame() (главный поток): рассылает HTTPRequestCompleted_t
// зарегистрированным CallResult-колбэкам, как Valve RunCallbacks.
void Offline_HTTPPump();
void Offline_HTTPShutdown();
