// offline_identity.cpp — детерминированный профиль и тикет авторизации для
// режима без Steam (SteamEmu-формат, совместимый с ReHLDS + ReUnion).
#include "offline_identity.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

namespace offline {
namespace {

// ------------------------------------------------------------------ SHA-256
struct Sha256
{
    uint32_t h[8];
    uint64_t length;
    unsigned char buffer[64];
    size_t used;

    Sha256()
    {
        static const uint32_t kInit[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                           0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
        memcpy( h, kInit, sizeof( h ) );
        length = 0;
        used = 0;
    }

    static uint32_t Rotr( uint32_t x, int n ) { return ( x >> n ) | ( x << ( 32 - n ) ); }

    void Block( const unsigned char* p )
    {
        static const uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u };

        uint32_t w[64];
        for ( int i = 0; i < 16; ++i )
            w[i] = ( uint32_t( p[i * 4] ) << 24 ) | ( uint32_t( p[i * 4 + 1] ) << 16 )
                 | ( uint32_t( p[i * 4 + 2] ) << 8 ) | uint32_t( p[i * 4 + 3] );
        for ( int i = 16; i < 64; ++i )
        {
            const uint32_t s0 = Rotr( w[i - 15], 7 ) ^ Rotr( w[i - 15], 18 ) ^ ( w[i - 15] >> 3 );
            const uint32_t s1 = Rotr( w[i - 2], 17 ) ^ Rotr( w[i - 2], 19 ) ^ ( w[i - 2] >> 10 );
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for ( int i = 0; i < 64; ++i )
        {
            const uint32_t s1 = Rotr( e, 6 ) ^ Rotr( e, 11 ) ^ Rotr( e, 25 );
            const uint32_t ch = ( e & f ) ^ ( ~e & g );
            const uint32_t t1 = hh + s1 + ch + k[i] + w[i];
            const uint32_t s0 = Rotr( a, 2 ) ^ Rotr( a, 13 ) ^ Rotr( a, 22 );
            const uint32_t maj = ( a & b ) ^ ( a & c ) ^ ( b & c );
            const uint32_t t2 = s0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    void Update( const void* data, size_t size )
    {
        const unsigned char* p = static_cast<const unsigned char*>( data );
        length += size;
        while ( size > 0 )
        {
            const size_t chunk = ( 64 - used ) < size ? ( 64 - used ) : size;
            memcpy( buffer + used, p, chunk );
            used += chunk; p += chunk; size -= chunk;
            if ( used == 64 )
            {
                Block( buffer );
                used = 0;
            }
        }
    }

    void Finish( unsigned char out[32] )
    {
        const uint64_t bits = length * 8;
        unsigned char pad = 0x80;
        Update( &pad, 1 );
        unsigned char zero = 0;
        while ( used != 56 )
            Update( &zero, 1 );
        unsigned char lenBytes[8];
        for ( int i = 0; i < 8; ++i )
            lenBytes[i] = static_cast<unsigned char>( bits >> ( 56 - i * 8 ) );
        Update( lenBytes, 8 );
        for ( int i = 0; i < 8; ++i )
        {
            out[i * 4] = static_cast<unsigned char>( h[i] >> 24 );
            out[i * 4 + 1] = static_cast<unsigned char>( h[i] >> 16 );
            out[i * 4 + 2] = static_cast<unsigned char>( h[i] >> 8 );
            out[i * 4 + 3] = static_cast<unsigned char>( h[i] );
        }
    }
};

// ------------------------------------------------------------------ константы
// Тикет RevEmu (формат CRevEmuAuthorizer из reunion_authorizers.cpp, версия
// 0x4A). Он выбран вместо SteamEmu сознательно: RevEmu проверяется раньше
// SteamEmu и разрешён по умолчанию и в старых (DProto), и в новых сборках
// ReUnion, а SteamEmu в части серверных конфигов помечен как deprecated (5).
//
// Структура RevTicket_t (reunion_authorizers.cpp):
//   uint32 Version;          // 0x4A
//   uint32 Hash;             // revHash(TicketBuf)
//   uint32 RevSignature;     // "rev" = ('r'<<16)+('e'<<8)+'v'
//   uint32 Signature2;       // 0
//   CSteamID SteamID;        // AccountID = Hash << 1
//   char TicketBuf[128];     // строка-ключ, NUL-терминированная
// Сервер принимает ticketLen >= sizeof = 152, поэтому шлём ровно 152 байта.
constexpr uint32_t kRevEmuVersion = 0x4Au;
constexpr uint32_t kRevEmuSignature = ( 'r' << 16 ) + ( 'e' << 8 ) + 'v';
constexpr uint32_t kRevEmuSignature2 = 0;
constexpr int kRevEmuTicketSize = 152;              // 4*4 + 8 (CSteamID) + 128
// Двойной тикет: первые 152 байта — RevEmu, и если буфер позволяет —
// добиваем до 768 байт под CSteamEmuAuthorizer (ticket[20]==0xFFFFFFFF,
// ticket[21] = hash ^ 0xC9710266, откуда steamId = hash<<1 — тот же).
// Серверы с включённым только SteamEmu принимают и такой тикет.
constexpr int kSteamEmuTicketSize = 0x300;
constexpr uint32_t kSteamEmuHashKey = 0xC9710266u;
constexpr int kRevEmuKeyOffset = 24;
constexpr int kRevEmuKeyMax = 128;
constexpr uint32_t kAccountIdMask = 0x3FFFFFFFu;    // AccountID <= 0x7FFFFFFE (положительный int32)

char g_persona[64] = "Player";
char g_language[32] = "english";
bool g_profileLoaded = false;

void CopyText( char* dst, size_t size, const char* src )
{
    if ( !dst || size == 0 )
        return;
    if ( !src )
        src = "";
    strncpy( dst, src, size - 1 );
    dst[size - 1] = '\0';
}

// Убирает переводы строк и кавычки из значения из ini
void TrimValue( char* value )
{
    while ( *value == ' ' || *value == '\t' || *value == '"' )
        memmove( value, value + 1, strlen( value ) );
    size_t len = strlen( value );
    while ( len > 0 && ( value[len - 1] == '\r' || value[len - 1] == '\n' || value[len - 1] == ' '
                         || value[len - 1] == '\t' || value[len - 1] == '"' ) )
        value[--len] = '\0';
}

void LoadProfileFile()
{
    FILE* file = fopen( "steam_user_data\\profile.ini", "rt" );
    if ( !file )
        file = fopen( "cs16_profile.ini", "rt" );
    if ( !file )
        return;

    char line[256];
    while ( fgets( line, sizeof( line ), file ) )
    {
        char* eq = strchr( line, '=' );
        if ( !eq )
            continue;
        *eq = '\0';
        char* key = line;
        char* value = eq + 1;
        TrimValue( key );
        TrimValue( value );
        if ( _stricmp( key, "name" ) == 0 && value[0] )
            CopyText( g_persona, sizeof( g_persona ), value );
        else if ( _stricmp( key, "language" ) == 0 && value[0] )
            CopyText( g_language, sizeof( g_language ), value );
    }
    fclose( file );
}

void LoadProfileRegistry()
{
    HKEY key = nullptr;
    if ( RegOpenKeyExA( HKEY_CURRENT_USER, "Software\\Valve\\Half-Life\\Settings", 0, KEY_READ, &key ) != ERROR_SUCCESS )
        return;
    char value[128] = {0};
    DWORD size = sizeof( value ), type = 0;
    if ( RegQueryValueExA( key, "name", nullptr, &type, reinterpret_cast<LPBYTE>( value ), &size ) == ERROR_SUCCESS
         && value[0] && _stricmp( g_persona, "Player" ) == 0 )
    {
        CopyText( g_persona, sizeof( g_persona ), value );
    }
    RegCloseKey( key );
}

// Отпечаток: серийник системного тома + имя ПК + MachineGuid + соль из файла.
void BuildFingerprint( char* out, size_t size )
{
    char volumeRoot[8] = "C:\\";
    char windowsDir[MAX_PATH] = {0};
    if ( GetWindowsDirectoryA( windowsDir, sizeof( windowsDir ) ) >= 2 )
    {
        volumeRoot[0] = windowsDir[0];
        volumeRoot[1] = ':';
        volumeRoot[2] = '\\';
        volumeRoot[3] = '\0';
    }

    DWORD serial = 0;
    GetVolumeInformationA( volumeRoot, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0 );

    char computer[128] = {0};
    DWORD computerSize = sizeof( computer );
    GetComputerNameA( computer, &computerSize );

    char machineGuid[128] = {0};
    HKEY key = nullptr;
    if ( RegOpenKeyExA( HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &key )
         == ERROR_SUCCESS )
    {
        DWORD size = sizeof( machineGuid ), type = 0;
        RegQueryValueExA( key, "MachineGuid", nullptr, &type, reinterpret_cast<LPBYTE>( machineGuid ), &size );
        RegCloseKey( key );
    }

    char salt[64] = {0};
    FILE* file = fopen( "steam_user_data\\uid.bin", "rb" );
    if ( file )
    {
        size_t got = fread( salt, 1, sizeof( salt ) - 1, file );
        salt[got] = '\0';
        fclose( file );
    }

    _snprintf_s( out, size, _TRUNCATE, "%08X|%s|%s|%s", serial, computer, machineGuid, salt );
}

// revHash из reunion_authorizers.cpp — обязан совпадать побайтово, иначе
// сервер отклонит тикет (hash != ticket->Hash).
uint32_t RevHash( const char* str )
{
    uint32_t hash = 0x4E67C6A7u;
    for ( int cc = static_cast<unsigned char>( *str ); cc; cc = static_cast<unsigned char>( *++str ) )
        hash ^= ( hash >> 2 ) + static_cast<uint32_t>( cc ) + 32u * hash;
    return hash;
}

char g_authKey[24] = {0};
uint32_t g_authHash = 0;
bool g_identityBuilt = false;

// Ключ-«серийник»: 16 десятичных цифр. Такой ключ заведомо >= UINT32_MAX,
// поэтому ReUnion::IsHddsnNumber() возвращает true и обрабатывает его как
// HDDSN-строку и при AuthVersion 2, и при AuthVersion 3/4 — хешируются одни
// и те же байты. Перебираем хвост, пока revHash не станет <= 0x3FFFFFFF,
// чтобы accountId остался положительным.
void EnsureIdentity()
{
    if ( g_identityBuilt )
        return;
    g_identityBuilt = true;

    const uint64_t base = 1000000000000ULL + ( uint64_t( VolumeHash() ) * 1000003ULL ) % 1000000000ULL;
    for ( uint32_t i = 0; i < 200000u; ++i )
    {
        char key[24] = {0};
        _snprintf_s( key, sizeof( key ), _TRUNCATE, "%llu", base * 1000ULL + i );
        const uint32_t hash = RevHash( key );
        if ( hash != 0 && hash <= kAccountIdMask )
        {
            CopyText( g_authKey, sizeof( g_authKey ), key );
            g_authHash = hash;
            return;
        }
    }

    // Практически недостижимо; но лучше стабильный ключ, чем нулевой SteamID.
    CopyText( g_authKey, sizeof( g_authKey ), "4294967295" );
    g_authHash = RevHash( g_authKey ) & kAccountIdMask;
    if ( !g_authHash )
        g_authHash = 1;
}

} // namespace

uint32_t VolumeHash()
{
    // Кэшируется на процесс: отпечаток машины между кадрами не меняется.
    static uint32_t cached = 0;
    if ( cached )
        return cached;

    char fingerprint[512] = {0};
    BuildFingerprint( fingerprint, sizeof( fingerprint ) );

    Sha256 sha;
    sha.Update( fingerprint, strlen( fingerprint ) );
    unsigned char digest[32];
    sha.Finish( digest );

    uint32_t hash = ( uint32_t( digest[0] ) << 24 ) | ( uint32_t( digest[1] ) << 16 )
                  | ( uint32_t( digest[2] ) << 8 ) | uint32_t( digest[3] );
    cached = hash & 0x3FFFFFFFu;
    if ( cached == 0 )
        cached = 1;
    return cached;
}

uint32_t AccountID()
{
    EnsureIdentity();
    return g_authHash << 1;      // <= 0x7FFFFFFE, так же считает ReUnion
}

uint64_t SteamID64()
{
    // k_EUniversePublic << 56 | k_EAccountTypeIndividual << 52 | accountId
    return 0x0110000100000000ULL | uint64_t( AccountID() );
}

void SteamIDString( char* out, size_t size )
{
    if ( !out || size == 0 )
        return;
    const uint32_t account = AccountID();
    _snprintf_s( out, size, _TRUNCATE, "STEAM_0:%u:%u", account & 1, account >> 1 );
}

const char* PersonaName()
{
    if ( !g_profileLoaded )
        ReloadProfile();
    return g_persona;
}

const char* Language()
{
    if ( !g_profileLoaded )
        ReloadProfile();
    return g_language;
}

uint32_t AppID()
{
    return 10;      // Counter-Strike
}

void ReloadProfile()
{
    g_profileLoaded = true;
    LoadProfileFile();
    LoadProfileRegistry();
}

int BuildAuthTicket( void* out, int maxSize, bool secure )
{
    (void)secure;

    // Слишком маленький буфер — не пишем ни байта (частичный тикет сервер
    // всё равно отвергнет по длине).
    if ( !out || maxSize < kRevEmuTicketSize )
        return 0;

    EnsureIdentity();

    // Двойной тикет, если буфер >= 768: RevEmu + SteamEmu в одном blob.
    const int ticketSize = maxSize >= kSteamEmuTicketSize ? kSteamEmuTicketSize : kRevEmuTicketSize;

    unsigned char* ticket = static_cast<unsigned char*>( out );
    memset( ticket, 0, ticketSize );

    const uint32_t version = kRevEmuVersion;
    const uint32_t hash = g_authHash;
    const uint32_t signature = kRevEmuSignature;
    const uint32_t signature2 = kRevEmuSignature2;
    const uint64_t steamID = 0x0110000100000000ULL | uint64_t( g_authHash << 1 );

    memcpy( ticket + 0, &version, sizeof( version ) );
    memcpy( ticket + 4, &hash, sizeof( hash ) );
    memcpy( ticket + 8, &signature, sizeof( signature ) );
    memcpy( ticket + 12, &signature2, sizeof( signature2 ) );
    memcpy( ticket + 16, &steamID, sizeof( steamID ) );

    const size_t keyLen = strlen( g_authKey );
    if ( keyLen >= static_cast<size_t>( kRevEmuKeyMax ) )
        return 0;
    memcpy( ticket + kRevEmuKeyOffset, g_authKey, keyLen );

    if ( ticketSize >= kSteamEmuTicketSize )
    {
        // SteamEmu-поля лежат в хвосте RevEmu-строки (после её NUL, байты
        // 80-87 > 40), поэтому RevHash их не видит.
        const uint32_t mark = 0xFFFFFFFFu;
        const uint32_t emuField = g_authHash ^ kSteamEmuHashKey;
        memcpy( ticket + 20 * 4, &mark, sizeof( mark ) );
        memcpy( ticket + 21 * 4, &emuField, sizeof( emuField ) );
    }
    return ticketSize;
}

} // namespace offline
