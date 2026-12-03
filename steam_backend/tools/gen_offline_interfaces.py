"""Генерирует оффлайн-реализации интерфейсов Steam из официальных заголовков SDK.

Идея: не переписывать 180 методов руками и не собирать vtable вручную (ошибёшься
в одном слоте — движок прыгнет в данные), а унаследоваться от настоящих
интерфейсов ISteamUser / ISteamFriends / ISteamUtils / ISteamApps из
external/steamworks/*.h. Тогда раскладка vtable гарантированно совпадает с той,
против которой скомпилированы hw.dll / client.dll / GameUI.dll.

Выход:
  src/offline_interfaces.gen.h   — объявления классов
  src/offline_interfaces.gen.cpp — определения (по умолчанию безопасные значения)

Осмысленные методы (SteamID, персона, тикет авторизации, язык, подписка) не
переписываются руками: они лежат в таблице SPECIAL ниже и подставляются в тело
сгенерированного метода. Всё остальное — безопасные заглушки.
"""

import io
import os
import re

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.normpath(os.path.join(HERE, '..', 'external', 'steamworks'))
OUT_H = os.path.join(HERE, 'src', 'offline_interfaces.gen.h')
OUT_C = os.path.join(HERE, 'src', 'offline_interfaces.gen.cpp')

TARGETS = [
    ('isteamuser.h', 'ISteamUser', 'COfflineUser'),
    ('isteamfriends.h', 'ISteamFriends', 'COfflineFriends'),
    ('isteamutils.h', 'ISteamUtils', 'COfflineUtils'),
    ('isteamapps.h', 'ISteamApps', 'COfflineApps'),
    # Клиентская часть движка при старте карты вызывает
    # SteamInternal_GameServer_Init и сразу разыменовывает SteamGameServer().
    # В автономном режиме эти интерфейсы обязаны быть не-NULL, иначе
    # Sys_Error("Unable to initialize Steam") / падение на nullptr.
    ('isteamgameserver.h', 'ISteamGameServer', 'COfflineGameServer'),
    # Активация listen-сервера зовёт GameServerNetworkingSockets()->
    # BeginAsyncRequestFakeIP(), а затем GetFakeIP() (без проверки на NULL
    # в одном месте) — нужна заглушка, иначе падение.
    ('isteamnetworkingsockets.h', 'ISteamNetworkingSockets', 'COfflineNetworkingSockets'),
]


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    text = re.sub(r'//[^\n]*', '', text)
    return text


def strip_default_args(decl):
    """Убирает значения по умолчанию из списка параметров.

    В SDK почти у каждого второго метода есть `= NULL` / `= 0` / `= (Enum)0`.
    Если их не срезать, в сгенерированный заголовок попадает обрезанное
    объявление вида `... const char *pchExtraInfo override;` — и TU не
    собирается. Режем только на верхнем уровне параметров, чтобы не тронуть
    запятые внутри макросов STEAM_OUT_ARRAY_CALL(...) и скобок.
    """
    pi = decl.index('(')
    depth = 0
    end = None
    for j in range(pi, len(decl)):
        if decl[j] == '(':
            depth += 1
        elif decl[j] == ')':
            depth -= 1
            if depth == 0:
                end = j
                break
    if end is None:
        raise SystemExit('unbalanced parentheses: %s' % decl)

    head, params, tail = decl[:pi], decl[pi + 1:end], decl[end + 1:]
    out = []
    depth = 0
    i = 0
    while i < len(params):
        c = params[i]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
        if c == '=' and depth == 0:
            while i < len(params) and params[i] not in ',)':
                i += 1
            continue
        out.append(c)
        i += 1

    params = ''.join(out)
    params = re.sub(r'\s*,\s*', ', ', params)
    params = re.sub(r'\s+', ' ', params).strip()
    return '%s(%s)%s' % (head, params, tail)


def parse_virtuals(path, iface):
    src = strip_comments(io.open(path, encoding='utf-8', errors='replace').read())
    m = re.search(r'class\s+%s\s*(?::[^{]*)?\{(.*?)\n\};' % iface, src, re.S)
    if not m:
        raise SystemExit('interface %s not found in %s' % (iface, path))
    body = m.group(1)

    methods = []
    buf = ''
    for raw in body.split('\n'):
        line = raw.strip()
        if not line:
            continue
        buf = (buf + ' ' + line).strip() if buf else line
        if ';' not in buf:
            continue
        decl, buf = buf, ''
        if 'virtual' not in decl or '(' not in decl:
            continue
        # Часть методов обёрнута макросом STEAM_PRIVATE_API( ... = 0; ).
        # Без снятия обёртки в хвосте остаётся лишняя «)» и объявление
        # превращается в мусор. Сами методы входят в vtable и нужны.
        if 'STEAM_PRIVATE_API' in decl:
            decl = re.sub(r'\bI?STEAM_PRIVATE_API\s*\(', '', decl, count=1).strip()
            if decl.endswith(')'):
                decl = decl[:-1].strip()
        # `= 0` в конце — спецификатор чисто виртуального метода, а не
        # значение по умолчанию (оно стоит внутри скобок).
        decl = re.sub(r'=\s*0\s*;?\s*$', '', decl.strip()).rstrip(';').strip()
        decl = decl.split('virtual', 1)[1].strip()
        decl = strip_default_args(decl)
        pre = decl[:decl.index('(')].strip()
        name = pre.split()[-1].lstrip('*').strip()
        if name.startswith('~'):
            raise SystemExit('%s: destructors are not allowed in COffline*: %s' % (iface, decl))
        methods.append((decl, name))
    return methods



# Осмысленные слоты: всё остальное остаётся безопасными заглушками.
SPECIAL = {
    'COfflineUser::GetHSteamUser': '{ return 1; }',
    'COfflineUser::BLoggedOn': '{ return true; }',
    'COfflineUser::GetSteamID':
        '{ return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }',
    'COfflineUser::InitiateGameConnection_DEPRECATED':
        '{ return offline::BuildAuthTicket( pAuthBlob, cbMaxAuthBlob, bSecure ); }',
    'COfflineUser::TerminateGameConnection_DEPRECATED':
        '{ (void)unIPServer; (void)usPortServer; }',
    # HAuthTicket — это ХЭНДЛ билета, а не его длина: длина уходит в *pcbTicket.
    # При ошибке (буфер меньше 768 байт) возвращаем k_HAuthTicketInvalid,
    # иначе движок запомнит «валидный» хэндл для пустого билета.
    'COfflineUser::GetAuthSessionTicket':
        '{ (void)pSteamNetworkingIdentity; const int sz = offline::BuildAuthTicket( pTicket, cbMaxTicket, true );'
        ' if ( pcbTicket ) *pcbTicket = sz > 0 ? static_cast<uint32>( sz ) : 0u;'
        ' return sz > 0 ? static_cast<HAuthTicket>( 1 ) : k_HAuthTicketInvalid; }',
    'COfflineUser::GetUserDataFolder':
        '{ if ( !pchBuffer || cubBuffer <= 0 ) return false; _snprintf_s( pchBuffer, cubBuffer, _TRUNCATE, "steam_user_data" ); return true; }',
    'COfflineUser::UserHasLicenseForApp':
        '{ (void)steamID; (void)appID; return k_EUserHasLicenseResultHasLicense; }',
    'COfflineUser::GetPlayerSteamLevel': '{ return 1; }',
    'COfflineUser::GetGameBadgeLevel': '{ (void)nSeries; (void)bFoil; return 1; }',
    'COfflineUser::BIsPhoneVerified': '{ return true; }',
    'COfflineUser::BIsTwoFactorEnabled': '{ return true; }',

    'COfflineFriends::GetPersonaName': '{ return offline::PersonaName(); }',
    'COfflineFriends::GetPersonaState': '{ return k_EPersonaStateOnline; }',
    # GetFriendPersonaName — настоящее имя игрока; своё отдаём только для
    # собственного SteamID, чужим — пустую строку (других игроков локально нет).
    # ВАЖНО: GetPlayerNickname — это ПРОИЗВОЛЬНЫЙ тег, который пользователь
    # вручную повесил на друга в Steam. CS 1.6 показывает его вместо ника,
    # поэтому не-NULL строка здесь переименовала бы всех игроков в TAB.
    'COfflineFriends::GetPlayerNickname':
        '{ (void)steamIDPlayer; return nullptr; }',
    'COfflineFriends::GetFriendCount': '{ (void)iFriendFlags; return offline::FriendCount(); }',
    'COfflineFriends::GetFriendByIndex':
        '{ if ( iFriend < 0 ) return CSteamID(); const uint64_t id = offline::FriendByIndex( iFriend );'
        ' return CSteamID( static_cast<uint32>( id ), k_EUniversePublic, k_EAccountTypeIndividual ); }',
    'COfflineFriends::HasFriend':
        '{ return offline::IsFriend( steamIDFriend.ConvertToUint64() ); }',
    'COfflineFriends::GetFriendRelationship':
        '{ return offline::IsFriend( steamIDFriend.ConvertToUint64() ) ? k_EFriendRelationshipFriend : k_EFriendRelationshipNone; }',
    'COfflineFriends::GetFriendPersonaState':
        '{ return k_EPersonaStateOnline; }',
    'COfflineFriends::GetFriendPersonaName':
        '{ const uint64_t id = steamIDFriend.ConvertToUint64();'
        ' if ( id == offline::SteamID64() ) return offline::PersonaName();'
        ' const char* nick = offline::FriendNickname( id ); return nick ? nick : ""; }',
    'COfflineFriends::GetSmallFriendAvatar':
        '{ const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id );'
        ' return offline::FriendAvatarHandle( id, 0 ); }',
    'COfflineFriends::GetMediumFriendAvatar':
        '{ const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id );'
        ' return offline::FriendAvatarHandle( id, 1 ); }',
    'COfflineFriends::GetLargeFriendAvatar':
        '{ const uint64_t id = steamIDFriend.ConvertToUint64(); offline::AvatarsRequest( id );'
        ' return offline::FriendAvatarHandle( id, 2 ); }',
    'COfflineFriends::SetRichPresence':
        '{ return offline::SetRichPresence( pchKey, pchValue ); }',
    'COfflineFriends::ClearRichPresence': '{ offline::ClearRichPresence(); }',
    'COfflineFriends::GetFriendRichPresence':
        '{ (void)steamIDFriend; return offline::GetRichPresence( pchKey ); }',
    'COfflineFriends::GetFriendRichPresenceKeyCount':
        '{ (void)steamIDFriend; return offline::RichPresenceKeyCount(); }',
    'COfflineFriends::GetFriendRichPresenceKeyByIndex':
        '{ (void)steamIDFriend; return offline::RichPresenceKeyByIndex( iKey ); }',
    'COfflineUtils::GetImageSize':
        '{ return offline::GetImageSize( iImage, pnWidth, pnHeight ); }',
    'COfflineUtils::GetImageRGBA':
        '{ return offline::GetImageRGBA( iImage, pubDest, nDestBufferSize ); }',

    'COfflineUtils::GetAppID': '{ return offline::AppID(); }',
    'COfflineUtils::GetServerRealTime': '{ return static_cast<uint32>( time( nullptr ) ); }',
    'COfflineUtils::GetIPCountry': '{ return "RU"; }',
    'COfflineUtils::GetSteamUILanguage': '{ return offline::Language(); }',
    'COfflineUtils::GetConnectedUniverse': '{ return k_EUniversePublic; }',
    'COfflineUtils::GetCurrentBatteryPower': '{ return 255; }',

    'COfflineApps::BIsSubscribed': '{ return true; }',
    'COfflineApps::BIsSubscribedApp': '{ (void)appID; return true; }',
    'COfflineApps::BIsDlcInstalled': '{ (void)appID; return true; }',
    'COfflineApps::BIsAppInstalled': '{ (void)appID; return true; }',
    'COfflineApps::BIsVACBanned': '{ return false; }',
    'COfflineApps::GetCurrentGameLanguage': '{ return offline::Language(); }',
    'COfflineApps::GetAvailableGameLanguages': '{ return offline::Language(); }',
    'COfflineApps::GetAppBuildId': '{ return 10210; }',
    'COfflineApps::GetAppOwner':
        '{ return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }',
    'COfflineApps::GetAppInstallDir':
        '{ (void)appID; if ( pchFolder && cchFolderBufferSize > 0 ) { _snprintf_s( pchFolder, cchFolderBufferSize, _TRUNCATE, "." ); return 1; } return 0; }',
    'COfflineApps::GetCurrentBetaName': '{ (void)pchName; (void)cchNameBufferSize; return false; }',

    # ------------------------------------------------------- ISteamGameServer
    # Состояние сервера и ответы на запросы браузера живут в
    # offline_gameserver.cpp (HandleIncomingPacket/GetNextOutgoingPacket):
    # без них сервер не отвечает на 'T' Source Engine Query и список
    # серверов всегда пустой.
    'COfflineGameServer::InitGameServer':
        '{ offline_gs::Init( unIP, usGamePort, usQueryPort, unFlags, nGameAppId, pchVersionString ); return true; }',
    'COfflineGameServer::SetProduct':
        '{ offline_gs::SetProduct( pszProduct ); }',
    'COfflineGameServer::SetGameDescription':
        '{ offline_gs::SetGameDescription( pszGameDescription ); }',
    'COfflineGameServer::SetModDir':
        '{ offline_gs::SetModDir( pszModDir ); }',
    'COfflineGameServer::SetDedicatedServer':
        '{ offline_gs::SetDedicatedServer( bDedicated ); }',
    'COfflineGameServer::LogOff':
        '{ offline_gs::LogOff(); }',
    'COfflineGameServer::SetMaxPlayerCount':
        '{ offline_gs::SetMaxPlayerCount( cPlayersMax ); }',
    'COfflineGameServer::SetBotPlayerCount':
        '{ offline_gs::SetBotPlayerCount( cBotplayers ); }',
    'COfflineGameServer::SetServerName':
        '{ offline_gs::SetServerName( pszServerName ); }',
    'COfflineGameServer::SetMapName':
        '{ offline_gs::SetMapName( pszMapName ); }',
    'COfflineGameServer::SetPasswordProtected':
        '{ offline_gs::SetPasswordProtected( bPasswordProtected ); }',
    'COfflineGameServer::ClearAllKeyValues':
        '{ offline_gs::ClearAllKeyValues(); }',
    'COfflineGameServer::SetKeyValue':
        '{ offline_gs::SetKeyValue( pKey, pValue ); }',
    'COfflineGameServer::SetAdvertiseServerActive':
        '{ offline_gs::SetAdvertiseServerActive( bActive ); }',
    'COfflineGameServer::HandleIncomingPacket':
        '{ return offline_gs::HandleIncomingPacket( pData, cbData, srcIP, srcPort ); }',
    'COfflineGameServer::GetNextOutgoingPacket':
        '{ return offline_gs::GetNextOutgoingPacket( pOut, cbMaxOut, pNetAdr, pPort ); }',
    'COfflineGameServer::BLoggedOn': '{ return true; }',
    'COfflineGameServer::BSecure': '{ return false; }',
    'COfflineGameServer::GetSteamID':
        '{ return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }',
    'COfflineGameServer::GetPublicIP': '{ return SteamIPAddress_t(); }',
    'COfflineGameServer::GetAuthSessionTicket':
        '{ (void)pSnid; const int sz = offline::BuildAuthTicket( pTicket, cbMaxTicket, true );'
        ' if ( pcbTicket ) *pcbTicket = sz > 0 ? static_cast<uint32>( sz ) : 0u;'
        ' return sz > 0 ? static_cast<HAuthTicket>( 1 ) : k_HAuthTicketInvalid; }',
    'COfflineGameServer::BeginAuthSession':
        '{ (void)pAuthTicket; (void)cbAuthTicket; (void)steamID; return k_EBeginAuthSessionResultOK; }',
    'COfflineGameServer::UserHasLicenseForApp':
        '{ (void)steamID; (void)appID; return k_EUserHasLicenseResultHasLicense; }',
    # Локальный listen-сервер сам аутентифицирует клиента: берём SteamID из
    # RevEmu-тикета (Version 0x4A, SteamID на смещении 16), иначе — свой.
    'COfflineGameServer::SendUserConnectAndAuthenticate_DEPRECATED':
        '{ (void)unIPClient;'
        ' if ( pSteamIDUser ) { uint32_t version = 0, hash = 0;'
        ' if ( pvAuthBlob && cubAuthBlobSize >= 8 ) { memcpy( &version, pvAuthBlob, sizeof( version ) );'
        ' memcpy( &hash, static_cast<const unsigned char *>( pvAuthBlob ) + 4, sizeof( hash ) ); }'
        ' if ( version == 0x4Au && hash ) *pSteamIDUser = CSteamID( hash << 1, k_EUniversePublic, k_EAccountTypeIndividual );'
        ' else *pSteamIDUser = CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual );'
        ' offline_gs::UserConnected( pSteamIDUser->ConvertToUint64() ); }'
        ' return true; }',
    'COfflineGameServer::SendUserDisconnect_DEPRECATED':
        '{ offline_gs::UserDisconnected( steamIDUser.ConvertToUint64() ); }',
    'COfflineGameServer::CreateUnauthenticatedUserConnection':
        '{ return CSteamID( offline::AccountID(), k_EUniversePublic, k_EAccountTypeIndividual ); }',
    'COfflineGameServer::BUpdateUserData':
        '{ offline_gs::UpdateUserData( steamIDUser.ConvertToUint64(), pchPlayerName, uScore ); return true; }',

    # ------------------------------------------------ ISteamNetworkingSockets
    # FakeIP автономному режиму не нужен: всегда отвечаем «ещё не готово»,
    # чтобы Net_PollSteamFakeIPResult() не свалился в Sys_Error на мусоре.
    'COfflineNetworkingSockets::GetFakeIP':
        '{ if ( pInfo ) { memset( pInfo, 0, sizeof( *pInfo ) ); pInfo->m_eResult = k_EResultBusy; } }',
    'COfflineNetworkingSockets::BeginAsyncRequestFakeIP':
        '{ (void)nNumPorts; return true; }',
}

def split_return_type(decl):
    """Возвращает тип без имени метода, сохраняя звёздочки указателя.

    В SDK звёздочка часто приклеена к имени (`ISteamFoo *CreateFoo()`).
    Если её не перенести в тип, заглушка получит `{ return static_cast<
    ISteamFoo>(0); }` и TU не соберётся.
    """
    pre = decl[:decl.index('(')].strip()
    token = pre.split()[-1]
    stars = ''
    name = token
    while name.startswith('*'):
        stars += '*'
        name = name[1:]
    ret = pre[:-len(token)].strip()
    if stars:
        ret = (ret + ' ' + stars).strip()
    return ret


def emit_body(decl):
    ret = split_return_type(decl)
    if ret in ('void', ''):
        return '{ }'
    if '*' in ret or '&' in ret:
        return '{ return nullptr; }'
    if ret == 'CSteamID':
        return '{ return CSteamID(); }'
    if ret == 'bool':
        return '{ return false; }'
    if ret in ('float', 'double'):
        return '{ return 0.f; }'
    if ret in ('int', 'uint8', 'uint16', 'uint32', 'uint64', 'int8', 'int16', 'int32', 'int64'):
        return '{ return 0; }'
    if ret == 'SteamIPAddress_t':
        return '{ return SteamIPAddress_t(); }'
    # Остальное — enum/typedef: MSVC не разрешает неявный int -> enum.
    return '{ return static_cast<%s>( 0 ); }' % ret


def main():
    hdr = ['// СГЕНЕРИРОВАНО steam_backend/tools/gen_offline_interfaces.py — не править вручную.',
           '#pragma once', '',
           '// steam_api.h в vendor-снапшоте SDK нет: steam_api_common.h тянет',
           '// steamtypes.h + steamclientpublic.h (CSteamID, uint32, SteamAPICall_t).',
           '#include "../../external/steamworks/steam_api_common.h"',
           '#include "../../external/steamworks/isteamuser.h"',
           '#include "../../external/steamworks/isteamfriends.h"',
           '#include "../../external/steamworks/isteamutils.h"',
           '#include "../../external/steamworks/isteamapps.h"',
           '#include "../../external/steamworks/isteamgameserver.h"',
           '#include "../../external/steamworks/isteamnetworkingsockets.h"', '']
    src = ['// СГЕНЕРИРОВАНО steam_backend/tools/gen_offline_interfaces.py — не править вручную.',
           '#include "offline_interfaces.gen.h"', '#include "offline_identity.h"', '#include "offline_friends.h"', '#include "offline_avatars.h"', '#include "offline_gameserver.h"',
           '#include "../../external/steamworks/steamnetworkingfakeip.h"',
           '#include <cstdio>', '#include <cstring>', '#include <ctime>', '']

    total = 0
    for fname, iface, cls in TARGETS:
        methods = parse_virtuals(os.path.join(SDK, fname), iface)
        total += len(methods)
        hdr.append('class %s final : public %s' % (cls, iface))
        hdr.append('{')
        hdr.append('public:')
        for decl, _ in methods:
            hdr.append('\t%s override;' % decl)
        hdr.append('};')
        hdr.append('')
        for decl, name in methods:
            pre = decl[:decl.index('(')].strip()
            ret = pre[:pre.rindex(name)].strip()
            params = decl[decl.index('('):]
            body = SPECIAL.get('%s::%s' % (cls, name), emit_body(decl))
            src.append('%s %s::%s%s %s' % (ret, cls, name, params, body))
            src.append('')

    io.open(OUT_H, 'w', encoding='utf-8', newline='\n').write('\n'.join(hdr) + '\n')
    io.open(OUT_C, 'w', encoding='utf-8', newline='\n').write('\n'.join(src) + '\n')
    print('generated %d methods -> %s, %s' % (total, os.path.basename(OUT_H), os.path.basename(OUT_C)))


if __name__ == '__main__':
    main()
