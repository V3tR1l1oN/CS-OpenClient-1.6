// offline_matchmaking.h — автономный браузер серверов (ISteamMatchmakingServers002).
#pragma once

// Возвращает объект с раскладкой vtable ISteamMatchmakingServers002.
void* Offline_GetMatchmakingServers002();

void Offline_MatchmakingInit();
void Offline_MatchmakingShutdown();

// Вызывается из sb::RunFrame(): рассылает накопленные результаты запросов
// (ServerResponded/RefreshComplete) уже в главном потоке, как это делает Valve.
void Offline_MatchmakingPump();
