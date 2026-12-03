// offline_http.cpp — рабочий ISteamHTTP (STEAMHTTP_INTERFACE_VERSION003)
// для автономного режима на WinHTTP.
//
// Зачем: engine/download.cpp (FastDL) ходит только через SteamHTTP:
//   CreateHTTPRequest -> SetHTTPRequestHeaderValue/ContextValue ->
//   SendHTTPRequest(&call) -> Track(call) -> HTTPRequestCompleted_t через
//   SteamAPI_RegisterCallResult + RunCallbacks.
// Без интерфейса загрузка ресурсов висела вечно на
// "Verifying and downloading resources...".
//
// Реализация: каждый SendHTTPRequest — воркер-поток с WinHTTP (http+https,
// редиректы GET до 5), результат кладётся в очередь, а Offline_HTTPPump()
// из sb::RunFrame() дёргает CCallbackBase::Run(param, ioFailure, call)
// в главном потоке, как это делает Valve.
#include "offline_http.h"

#include "backend_internal.h" // SB_Log

#include "../../external/steamworks/steamtypes.h"
#include "../../external/steamworks/steam_api_common.h"
#include "../../external/steamworks/isteamhttp.h"
#include "../../external/steamworks/steamhttpenums.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

struct HttpRequest
{
    HttpRequest() { InitializeCriticalSectionAndSpinCount( &dataLock, 4000 ); }
    ~HttpRequest() { DeleteCriticalSection( &dataLock ); }
    CRITICAL_SECTION dataLock;
    volatile LONG cancel = 0;
    HTTPRequestHandle id = 0;
    EHTTPMethod method = k_EHTTPMethodGET;
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<std::pair<std::string, std::string>> params;
    std::string rawBody;
    std::string rawContentType;
    uint64 context = 0;
    uint32 netTimeoutSec = 60;
    bool sent = false;
    // results (пишутся воркером)
    bool completed = false;
    bool success = false; // получен хоть какой-то HTTP-ответ
    int statusCode = 0;
    std::vector<uint8> body;
    std::map<std::string, std::string> respHeaders; // lower-case ключи
    volatile LONG downloaded = 0;
    volatile LONG total = -1; // -1: Content-Length нет
    bool timedOut = false;
};

struct CompletedCall
{
    uint64 call = 0;
    HTTPRequestHandle id = 0;
    uint64 context = 0;
    bool success = false;
    int statusCode = 0;
};

struct RegisteredCallResult
{
    void* callback;
    uint64 call;
};

CRITICAL_SECTION g_httpLock;
std::map<HTTPRequestHandle, std::shared_ptr<HttpRequest>> g_requests;
// Ограничение на число живых запросов и суммарный объём тел ответов.
constexpr size_t MAX_LIVE_HTTP_REQUESTS = 64;
constexpr size_t MAX_TOTAL_HTTP_BODY_BYTES = 512ull * 1024 * 1024;
volatile LONG g_totalBodyBytes = 0;
uint32 g_nextRequestId = 1;
uint64 g_nextCallId = 1;
std::vector<CompletedCall> g_completed;
std::vector<RegisteredCallResult> g_callResults;
std::vector<HANDLE> g_workers;
std::vector<HINTERNET> g_sessions;
volatile LONG g_stopping = 0;
INIT_ONCE g_lockOnce = INIT_ONCE_STATIC_INIT;
#pragma comment( lib, "winhttp.lib" )

BOOL CALLBACK InitializeHttpLock( PINIT_ONCE, PVOID, PVOID* )
{
    InitializeCriticalSectionAndSpinCount( &g_httpLock, 4000 );
    return TRUE;
}

void HttpLockInit()
{
    InitOnceExecuteOnce( &g_lockOnce, InitializeHttpLock, nullptr, nullptr );
}

std::string Lower( std::string s )
{
    for ( char& c : s )
        c = static_cast<char>( tolower( static_cast<unsigned char>( c ) ) );
    return s;
}

std::string Trim( const std::string& s )
{
    size_t a = 0;
    while ( a < s.size() && ( s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n' ) )
        ++a;
    size_t b = s.size();
    while ( b > a && ( s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n' ) )
        --b;
    return s.substr( a, b - a );
}

std::wstring ToWide( const std::string& s )
{
    std::wstring out;
    out.reserve( s.size() );
    for ( char c : s )
        out += static_cast<wchar_t>( static_cast<unsigned char>( c ) );
    return out;
}

std::string FromWide( const std::wstring& s )
{
    std::string out;
    out.reserve( s.size() );
    for ( wchar_t c : s )
        out += static_cast<char>( c < 256 ? c : '?' );
    return out;
}

// Разбор URL через WinHttpCrackUrl.
bool CrackUrl( const std::string& url, std::wstring* scheme, std::wstring* host, uint16* port,
               std::wstring* path, bool* secure )
{
    URL_COMPONENTSW parts = {};
    parts.dwStructSize = sizeof( parts );
    wchar_t schemeBuf[16] = {};
    wchar_t hostBuf[512] = {};
    wchar_t pathBuf[4096] = {};
    parts.lpszScheme = schemeBuf;
    parts.dwSchemeLength = sizeof( schemeBuf ) / sizeof( wchar_t );
    parts.lpszHostName = hostBuf;
    parts.dwHostNameLength = sizeof( hostBuf ) / sizeof( wchar_t );
    parts.lpszUrlPath = pathBuf;
    parts.dwUrlPathLength = sizeof( pathBuf ) / sizeof( wchar_t );
    if ( !WinHttpCrackUrl( ToWide( url ).c_str(), 0, 0, &parts ) )
        return false;
    *scheme = schemeBuf;
    *host = hostBuf;
    *port = static_cast<uint16>( parts.nPort );
    *path = pathBuf;
    if ( path->empty() )
        *path = L"/";
    *secure = ( parts.nScheme == INTERNET_SCHEME_HTTPS );
    return true;
}

std::string ResolveRedirect( const std::string& currentUrl, const std::string& location )
{
    if ( location.rfind( "http://", 0 ) == 0 || location.rfind( "https://", 0 ) == 0 )
        return location;
    std::wstring scheme, host, path;
    uint16 port = 0;
    bool secure = false;
    if ( !CrackUrl( currentUrl, &scheme, &host, &port, &path, &secure ) )
        return location;
    std::string base = FromWide( scheme ) + "://" + FromWide( host );
    bool defaultPort = ( secure && port == 443 ) || ( !secure && port == 80 );
    if ( !defaultPort )
    {
        base += ":";
        base += std::to_string( port );
    }
    if ( !location.empty() && location[0] == '/' )
        return base + location;
    // относительный путь: от каталога текущего path
    std::wstring curPath = path;
    size_t slash = curPath.find_last_of( L'/' );
    std::string dir = FromWide( slash == std::wstring::npos ? std::wstring( L"/" ) : curPath.substr( 0, slash + 1 ) );
    return base + dir + location;
}

std::string EncodeUrlComponent( const std::string& value )
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for ( unsigned char c : value )
    {
        if ( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' )
             || c == '-' || c == '_' || c == '.' || c == '~' )
            out += static_cast<char>( c );
        else
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

void DownloadOnce( const std::shared_ptr<HttpRequest>& req, const std::string& url, HINTERNET session )
{
    if ( InterlockedCompareExchange( &req->cancel, 0, 0 ) )
        return;
    std::wstring scheme, host, path;
    uint16 port = 0;
    bool secure = false;
    if ( !CrackUrl( url, &scheme, &host, &port, &path, &secure ) )
        return;

    EHTTPMethod method;
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<std::pair<std::string, std::string>> params;
    std::string rawBody;
    std::string rawContentType;
    EnterCriticalSection( &req->dataLock );
    method = req->method;
    headers = req->headers;
    params = req->params;
    rawBody = req->rawBody;
    rawContentType = req->rawContentType;
    LeaveCriticalSection( &req->dataLock );

    std::string query;
    for ( const auto& p : params )
        query += ( query.empty() ? "?" : "&" ) + EncodeUrlComponent( p.first ) + "=" + EncodeUrlComponent( p.second );
    if ( method == k_EHTTPMethodGET || method == k_EHTTPMethodHEAD )
        path += ToWide( query );

    std::string postBody;
    if ( method == k_EHTTPMethodPOST && rawBody.empty() && !params.empty() )
    {
        for ( const auto& p : params )
            postBody += ( postBody.empty() ? "" : "&" ) + EncodeUrlComponent( p.first ) + "=" + EncodeUrlComponent( p.second );
        if ( rawContentType.empty() )
            rawContentType = "application/x-www-form-urlencoded";
    }
    const std::string& body = rawBody.empty() ? postBody : rawBody;
    if ( !rawContentType.empty() )
    {
        bool present = false;
        for ( const auto& h : headers )
            present |= _stricmp( h.first.c_str(), "Content-Type" ) == 0;
        if ( !present )
            headers.emplace_back( "Content-Type", rawContentType );
    }
    std::string headerText;
    for ( const auto& h : headers )
        headerText += h.first + ": " + h.second + "\r\n";
    std::wstring headerTextW = ToWide( headerText );

    const wchar_t* verb = L"GET";
    switch ( method )
    {
    case k_EHTTPMethodHEAD: verb = L"HEAD"; break;
    case k_EHTTPMethodPOST: verb = L"POST"; break;
    case k_EHTTPMethodPUT: verb = L"PUT"; break;
    case k_EHTTPMethodDELETE: verb = L"DELETE"; break;
    default: break;
    }

    HINTERNET connect = WinHttpConnect( session, host.c_str(), port, 0 );
    if ( !connect )
        return;
    DWORD flags = secure ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest( connect, verb, path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags );
    if ( request )
    {
        if ( WinHttpSendRequest( request, headerTextW.empty() ? nullptr : headerTextW.c_str(),
                                 headerTextW.empty() ? 0 : static_cast<DWORD>( -1 ),
                                 body.empty() ? nullptr : const_cast<char*>( body.data() ),
                                 static_cast<DWORD>( body.size() ), 0, 0 )
             && WinHttpReceiveResponse( request, nullptr ) )
        {
            DWORD status = 0;
            DWORD statusLen = sizeof( status );
            if ( WinHttpQueryHeaders( request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                     &status, &statusLen, nullptr ) )
            {
                EnterCriticalSection( &req->dataLock );
                req->statusCode = static_cast<int>( status );
                LeaveCriticalSection( &req->dataLock );
            }
            EnterCriticalSection( &req->dataLock );
            req->success = true;
            LeaveCriticalSection( &req->dataLock );

            DWORD rawLen = 0;
            SetLastError( 0 );
            const BOOL sizeOk = WinHttpQueryHeaders( request, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, nullptr, &rawLen, nullptr );
            if ( !sizeOk && GetLastError() != ERROR_INSUFFICIENT_BUFFER )
                rawLen = 0;
            if ( rawLen > 0 )
            {
                std::vector<wchar_t> raw( rawLen / sizeof( wchar_t ) + 1, 0 );
                DWORD got = rawLen;
                if ( WinHttpQueryHeaders( request, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, raw.data(), &got, nullptr ) )
                {
                    std::map<std::string, std::string> parsed;
                    std::string text = FromWide( std::wstring( raw.data() ) );
                    size_t pos = 0;
                    while ( pos < text.size() )
                    {
                        size_t eol = text.find( '\n', pos );
                        if ( eol == std::string::npos )
                            break;
                        std::string line = Trim( text.substr( pos, eol - pos ) );
                        size_t colon = line.find( ':' );
                        if ( colon != std::string::npos && colon > 0 )
                            parsed[Lower( Trim( line.substr( 0, colon ) ) )] = Trim( line.substr( colon + 1 ) );
                        pos = eol + 1;
                    }
                    EnterCriticalSection( &req->dataLock );
                    req->respHeaders.swap( parsed );
                    LeaveCriticalSection( &req->dataLock );
                }
            }
            DWORD contentLen = 0;
            DWORD contentLenLen = sizeof( contentLen );
            if ( WinHttpQueryHeaders( request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                     &contentLen, &contentLenLen, nullptr ) )
                InterlockedExchange( &req->total, static_cast<LONG>( contentLen ) );

            constexpr size_t MAX_HTTP_BODY_BYTES = 256ull * 1024 * 1024;
            char buf[16384];
            DWORD read = 0;
            for ( ;; )
            {
                if ( InterlockedCompareExchange( &req->cancel, 0, 0 ) )
                    break;
                read = 0;
                if ( !WinHttpReadData( request, buf, sizeof( buf ), &read ) )
                {
                    EnterCriticalSection( &req->dataLock );
                    req->success = false;
                    LeaveCriticalSection( &req->dataLock );
                    break;
                }
                if ( read == 0 )
                    break;
                EnterCriticalSection( &req->dataLock );
                bool tooLarge = req->body.size() + read > MAX_HTTP_BODY_BYTES;
                if ( !tooLarge )
                {
                    const LONG retained = InterlockedCompareExchange( &g_totalBodyBytes, 0, 0 );
                    if ( static_cast<size_t>( retained ) + read > MAX_TOTAL_HTTP_BODY_BYTES )
                        tooLarge = true;
                }
                if ( !tooLarge )
                {
                    req->body.insert( req->body.end(), buf, buf + read );
                    InterlockedExchangeAdd( &g_totalBodyBytes, static_cast<LONG>( read ) );
                }
                else
                    req->success = false;
                InterlockedExchange( &req->downloaded, static_cast<LONG>( req->body.size() ) );
                LeaveCriticalSection( &req->dataLock );
                if ( tooLarge )
                    break;
            }
        }
        else
        {
            DWORD err = GetLastError();
            if ( err == ERROR_WINHTTP_TIMEOUT )
            {
                EnterCriticalSection( &req->dataLock );
                req->timedOut = true;
                LeaveCriticalSection( &req->dataLock );
            }
        }
        WinHttpCloseHandle( request );
    }
    WinHttpCloseHandle( connect );
}

// Воркер загрузки: качает и кладёт завершение в очередь с call id.
struct WorkerArg
{
    std::shared_ptr<HttpRequest> req;
    uint64 call;
    HANDLE worker = nullptr;
};
DWORD WINAPI HttpWorkerEntry( LPVOID parameter )
{
    std::unique_ptr<WorkerArg> arg( static_cast<WorkerArg*>( parameter ) );
    std::shared_ptr<HttpRequest> req = arg->req;
    uint64 call = arg->call;
    HINTERNET session = WinHttpOpen( L"Half-Life", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0 );
    bool sessionRegistered = false;
    if ( session )
    {
        HttpLockInit();
        EnterCriticalSection( &g_httpLock );
        if ( !g_stopping )
        {
            g_sessions.push_back( session );
            sessionRegistered = true;
        }
        LeaveCriticalSection( &g_httpLock );
    }
    if ( sessionRegistered )
    {
        DWORD timeoutMs = req->netTimeoutSec > 0 ? req->netTimeoutSec * 1000 : 60000;
        if ( timeoutMs < 5000 )
            timeoutMs = 5000;
        if ( timeoutMs > 120000 )
            timeoutMs = 120000;
        WinHttpSetTimeouts( session, 10000, 15000, timeoutMs, timeoutMs );
        std::string url = req->url;
        for ( int hop = 0; hop <= 5; ++hop )
        {
            size_t previousBody = 0;
            EnterCriticalSection( &req->dataLock );
            previousBody = req->body.size();
            req->body.clear();
            req->respHeaders.clear();
            req->success = false;
            req->statusCode = 0;
            req->timedOut = false;
            LeaveCriticalSection( &req->dataLock );
            if ( previousBody > 0 )
                InterlockedExchangeAdd( &g_totalBodyBytes, -static_cast<LONG>( previousBody ) );
            InterlockedExchange( &req->downloaded, 0 );
            InterlockedExchange( &req->total, -1 );
            DownloadOnce( req, url, session );
            if ( InterlockedCompareExchange( &req->cancel, 0, 0 ) )
                break;
            int status;
            std::string location;
            EnterCriticalSection( &req->dataLock );
            status = req->statusCode;
            auto it = req->respHeaders.find( "location" );
            if ( it != req->respHeaders.end() )
                location = it->second;
            LeaveCriticalSection( &req->dataLock );
            if ( ( status != 301 && status != 302 && status != 303 && status != 307 && status != 308 )
                 || location.empty() )
                break;
            url = ResolveRedirect( url, location );
        }
        HttpLockInit();
        EnterCriticalSection( &g_httpLock );
        auto sessionIt = std::find( g_sessions.begin(), g_sessions.end(), session );
        if ( sessionIt != g_sessions.end() )
        {
            g_sessions.erase( sessionIt );
            WinHttpCloseHandle( session );
        }
        LeaveCriticalSection( &g_httpLock );
    }
    else if ( session )
    {
        WinHttpCloseHandle( session );
    }

    bool success;
    int status;
    size_t bodySize;
    EnterCriticalSection( &req->dataLock );
    req->completed = true;
    success = req->success;
    status = req->statusCode;
    bodySize = req->body.size();
    LeaveCriticalSection( &req->dataLock );
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    CompletedCall done;
    done.call = call;
    done.id = req->id;
    done.context = req->context;
    done.success = success;
    done.statusCode = status;
    g_completed.push_back( done );
    // The thread handle stays owned by the main thread: the worker may still be
    // running for a moment, so it must not close it here.
    LeaveCriticalSection( &g_httpLock );
    SB_Log( "http: done id=%u status=%d bytes=%zu url=%s", req->id, status, bodySize, req->url.c_str() );
    return 0;
}

std::shared_ptr<HttpRequest> FindRequest( HTTPRequestHandle id )
{
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    auto it = g_requests.find( id );
    std::shared_ptr<HttpRequest> req = it == g_requests.end() ? nullptr : it->second;
    LeaveCriticalSection( &g_httpLock );
    return req;
}

// ---------------------------------------------------------------------------
// ISteamHTTP — 25 методов, порядок 1:1 с Valve (isteamhttp.h), без деструктора.
// ---------------------------------------------------------------------------
class COfflineHTTP
{
public:
    virtual HTTPRequestHandle CreateHTTPRequest( EHTTPMethod method, const char* url )
    {
        if ( !url || !url[0] || ( method != k_EHTTPMethodGET && method != k_EHTTPMethodHEAD && method != k_EHTTPMethodPOST
                                  && method != k_EHTTPMethodPUT && method != k_EHTTPMethodDELETE ) )
            return INVALID_HTTPREQUEST_HANDLE;
        std::wstring scheme, host, path;
        uint16 port = 0;
        bool secure = false;
        if ( !CrackUrl( url, &scheme, &host, &port, &path, &secure )
             || ( _wcsicmp( scheme.c_str(), L"http" ) != 0 && _wcsicmp( scheme.c_str(), L"https" ) != 0 ) )
            return INVALID_HTTPREQUEST_HANDLE;
        auto req = std::make_shared<HttpRequest>();
        req->method = method;
        req->url = url;
        HttpLockInit();
        EnterCriticalSection( &g_httpLock );
        if ( g_stopping || g_nextRequestId == 0 || g_nextRequestId == INVALID_HTTPREQUEST_HANDLE )
        {
            LeaveCriticalSection( &g_httpLock );
            return INVALID_HTTPREQUEST_HANDLE;
        }
        req->id = g_nextRequestId++;
        if ( g_requests.size() >= MAX_LIVE_HTTP_REQUESTS )
        {
            LeaveCriticalSection( &g_httpLock );
            return INVALID_HTTPREQUEST_HANDLE;
        }
        g_requests[req->id] = req;
        LeaveCriticalSection( &g_httpLock );
        return req->id;
    }
    virtual bool SetHTTPRequestContextValue( HTTPRequestHandle h, uint64 ctx )
    {
        auto req = FindRequest( h );
        if ( !req )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent;
        if ( ok )
            req->context = ctx;
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool SetHTTPRequestNetworkActivityTimeout( HTTPRequestHandle h, uint32 seconds )
    {
        auto req = FindRequest( h );
        if ( !req )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent;
        if ( ok )
            req->netTimeoutSec = seconds;
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool SetHTTPRequestHeaderValue( HTTPRequestHandle h, const char* name, const char* value )
    {
        auto req = FindRequest( h );
        if ( !req || !name || !value || !name[0] || strpbrk( name, "\r\n" ) || strpbrk( value, "\r\n" ) )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent;
        if ( ok )
            req->headers.emplace_back( name, value );
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool SetHTTPRequestGetOrPostParameter( HTTPRequestHandle h, const char* name, const char* value )
    {
        auto req = FindRequest( h );
        if ( !req || !name || !value )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent;
        if ( ok )
            req->params.emplace_back( name, value );
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool SendHTTPRequest( HTTPRequestHandle h, SteamAPICall_t* pCall )
    {
        auto req = FindRequest( h );
        if ( !req )
            return false;
        EnterCriticalSection( &req->dataLock );
        if ( req->sent )
        {
            LeaveCriticalSection( &req->dataLock );
            return false;
        }
        req->sent = true;
        LeaveCriticalSection( &req->dataLock );

        HttpLockInit();
        EnterCriticalSection( &g_httpLock );
        if ( g_stopping || g_nextCallId == 0 )
        {
            LeaveCriticalSection( &g_httpLock );
            EnterCriticalSection( &req->dataLock );
            req->sent = false;
            LeaveCriticalSection( &req->dataLock );
            return false;
        }
        uint64 call = g_nextCallId++;
        std::unique_ptr<WorkerArg> arg( new WorkerArg() );
        arg->req = req;
        arg->call = call;
        arg->worker = CreateThread( nullptr, 0, HttpWorkerEntry, arg.get(), CREATE_SUSPENDED, nullptr );
        if ( !arg->worker )
        {
            LeaveCriticalSection( &g_httpLock );
            EnterCriticalSection( &req->dataLock );
            req->sent = false;
            LeaveCriticalSection( &req->dataLock );
            return false;
        }
        g_workers.push_back( arg->worker );
        HANDLE worker = arg->worker;
        WorkerArg* workerArg = arg.release();
        if ( ResumeThread( worker ) == static_cast<DWORD>( -1 ) )
        {
            TerminateThread( worker, 0 );
            WaitForSingleObject( worker, INFINITE );
            delete workerArg;
            g_workers.pop_back();
            CloseHandle( worker );
            LeaveCriticalSection( &g_httpLock );
            EnterCriticalSection( &req->dataLock );
            req->sent = false;
            LeaveCriticalSection( &req->dataLock );
            return false;
        }
        if ( pCall )
            *pCall = static_cast<SteamAPICall_t>( call );
        LeaveCriticalSection( &g_httpLock );
        return true;
    }
    virtual bool SendHTTPRequestAndStreamResponse( HTTPRequestHandle h, SteamAPICall_t* pCall )
    {
        return SendHTTPRequest( h, pCall );
    }
    virtual bool DeferHTTPRequest( HTTPRequestHandle h )
    {
        return FindRequest( h ) != nullptr;
    }
    virtual bool PrioritizeHTTPRequest( HTTPRequestHandle h )
    {
        return FindRequest( h ) != nullptr;
    }
    virtual bool GetHTTPResponseHeaderSize( HTTPRequestHandle h, const char* name, uint32* outSize )
    {
        auto req = FindRequest( h );
        if ( !req || !name || !outSize )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = req->completed;
        auto it = req->respHeaders.find( Lower( name ) );
        if ( ok && it != req->respHeaders.end() )
            *outSize = static_cast<uint32>( it->second.size() + 1 );
        else
            ok = false;
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool GetHTTPResponseHeaderValue( HTTPRequestHandle h, const char* name, uint8* buf, uint32 bufSize )
    {
        auto req = FindRequest( h );
        if ( !req || !name || !buf )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = req->completed;
        auto it = req->respHeaders.find( Lower( name ) );
        if ( ok && it != req->respHeaders.end() && bufSize > it->second.size() )
        {
            memcpy( buf, it->second.data(), it->second.size() );
            buf[it->second.size()] = 0;
        }
        else
            ok = false;
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool GetHTTPResponseBodySize( HTTPRequestHandle h, uint32* outSize )
    {
        auto req = FindRequest( h );
        if ( !req || !outSize )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = req->completed;
        if ( ok )
            *outSize = static_cast<uint32>( req->body.size() );
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool GetHTTPResponseBodyData( HTTPRequestHandle h, uint8* buf, uint32 bufSize )
    {
        auto req = FindRequest( h );
        if ( !req || !buf )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = req->completed && bufSize >= req->body.size();
        if ( ok && !req->body.empty() )
            memcpy( buf, req->body.data(), req->body.size() );
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool GetHTTPStreamingResponseBodyData( HTTPRequestHandle h, uint32 offset, uint8* buf, uint32 bufSize )
    {
        auto req = FindRequest( h );
        if ( !req || !buf )
            return false;
        EnterCriticalSection( &req->dataLock );
        if ( offset > req->body.size() )
        {
            LeaveCriticalSection( &req->dataLock );
            return false;
        }
        uint32 avail = static_cast<uint32>( req->body.size() - offset );
        uint32 n = bufSize < avail ? bufSize : avail;
        if ( n > 0 )
            memcpy( buf, req->body.data() + offset, n );
        LeaveCriticalSection( &req->dataLock );
        return true;
    }
    virtual bool ReleaseHTTPRequest( HTTPRequestHandle h )
    {
        HttpLockInit();
        EnterCriticalSection( &g_httpLock );
        auto it = g_requests.find( h );
        bool ok = it != g_requests.end();
        if ( ok )
        {
            InterlockedExchange( &it->second->cancel, 1 );
            EnterCriticalSection( &it->second->dataLock );
            const LONG bodyBytes = static_cast<LONG>( it->second->body.size() );
            it->second->body.clear();
            LeaveCriticalSection( &it->second->dataLock );
            if ( bodyBytes > 0 )
                InterlockedExchangeAdd( &g_totalBodyBytes, -bodyBytes );
            g_requests.erase( it );
        }
        LeaveCriticalSection( &g_httpLock );
        return ok;
    }
    virtual bool GetHTTPDownloadProgressPct( HTTPRequestHandle h, float* outPct )
    {
        auto req = FindRequest( h );
        if ( !req || !outPct )
            return false;
        LONG total = InterlockedCompareExchange( &req->total, 0, 0 );
        if ( total <= 0 )
        {
            *outPct = 0.f;
            return true;
        }
        LONG downloaded = InterlockedCompareExchange( &req->downloaded, 0, 0 );
        float pct = static_cast<float>( downloaded ) * 100.f / static_cast<float>( total );
        if ( pct > 100.f )
            pct = 100.f;
        *outPct = pct;
        return true;
    }
    virtual bool SetHTTPRequestRawPostBody( HTTPRequestHandle h, const char* contentType, uint8* body, uint32 bodyLen )
    {
        auto req = FindRequest( h );
        if ( !req || ( bodyLen > 0 && !body ) || ( contentType && strpbrk( contentType, "\r\n" ) ) )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent && req->method == k_EHTTPMethodPOST;
        if ( ok )
        {
            if ( bodyLen > 0 )
                req->rawBody.assign( reinterpret_cast<const char*>( body ), bodyLen );
            else
                req->rawBody.clear();
            req->rawContentType = contentType ? contentType : "";
        }
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual HTTPCookieContainerHandle CreateCookieContainer( bool /*allowModify*/ ) { return 1; }
    virtual bool ReleaseCookieContainer( HTTPCookieContainerHandle ) { return true; }
    virtual bool SetCookie( HTTPCookieContainerHandle, const char*, const char*, const char* ) { return true; }
    virtual bool SetHTTPRequestCookieContainer( HTTPRequestHandle, HTTPCookieContainerHandle ) { return true; }
    virtual bool SetHTTPRequestUserAgentInfo( HTTPRequestHandle, const char* ) { return true; }
    virtual bool SetHTTPRequestRequiresVerifiedCertificate( HTTPRequestHandle, bool ) { return true; }
    virtual bool SetHTTPRequestAbsoluteTimeoutMS( HTTPRequestHandle h, uint32 ms )
    {
        auto req = FindRequest( h );
        if ( !req )
            return false;
        EnterCriticalSection( &req->dataLock );
        bool ok = !req->sent;
        if ( ok && ms > 0 )
            req->netTimeoutSec = ms / 1000 + ( ms % 1000 != 0 ? 1 : 0 );
        LeaveCriticalSection( &req->dataLock );
        return ok;
    }
    virtual bool GetHTTPRequestWasTimedOut( HTTPRequestHandle h, bool* out )
    {
        auto req = FindRequest( h );
        if ( !req || !out )
            return false;
        EnterCriticalSection( &req->dataLock );
        *out = req->timedOut;
        LeaveCriticalSection( &req->dataLock );
        return true;
    }
};

COfflineHTTP g_offlineHTTP;

} // namespace

void* Offline_GetSteamHTTP()
{
    return &g_offlineHTTP;
}

void Offline_HTTPRegisterCallResult( void* callback, unsigned long long call )
{
    if ( !callback || !call )
        return;
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    if ( g_stopping )
    {
        LeaveCriticalSection( &g_httpLock );
        return;
    }
    for ( const auto& r : g_callResults )
        if ( r.callback == callback && r.call == call )
        {
            LeaveCriticalSection( &g_httpLock );
            return;
        }
    g_callResults.push_back( { callback, call } );
    LeaveCriticalSection( &g_httpLock );
}

void Offline_HTTPUnregisterCallResult( void* callback, unsigned long long call )
{
    if ( !callback )
        return;
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    for ( size_t i = 0; i < g_callResults.size(); ++i )
    {
        if ( g_callResults[i].callback == callback && g_callResults[i].call == call )
        {
            g_callResults.erase( g_callResults.begin() + static_cast<long>( i ) );
            break;
        }
    }
    LeaveCriticalSection( &g_httpLock );
}

void Offline_HTTPPump()
{
    HttpLockInit();

    std::vector<CompletedCall> pending;
    {
        EnterCriticalSection( &g_httpLock );
        pending.swap( g_completed );
        LeaveCriticalSection( &g_httpLock );
    }

    for ( const CompletedCall& done : pending )
    {
        void* callback = nullptr;
        uint32 bodySize = 0;
        {
            EnterCriticalSection( &g_httpLock );
            for ( const auto& r : g_callResults )
            {
                if ( r.call == done.call )
                {
                    callback = r.callback;
                    break;
                }
            }

            auto it = g_requests.find( done.id );
            if ( it != g_requests.end() )
            {
                auto& req = it->second;
                EnterCriticalSection( &req->dataLock );
                bodySize = static_cast<uint32>( req->body.size() );
                LeaveCriticalSection( &req->dataLock );
            }

            for ( size_t i = 0; i < g_callResults.size(); ++i )
            {
                if ( g_callResults[i].call == done.call )
                {
                    g_callResults.erase( g_callResults.begin() + static_cast<long>( i ) );
                    break;
                }
            }
            LeaveCriticalSection( &g_httpLock );
        }

        if ( !callback )
            continue;

        HTTPRequestCompleted_t data = {};
        data.m_hRequest = done.id;
        data.m_ulContextValue = done.context;
        data.m_bRequestSuccessful = done.success;
        data.m_eStatusCode = static_cast<EHTTPStatusCode>( done.statusCode );
        data.m_unBodySize = bodySize;
        reinterpret_cast<CCallbackBase*>( callback )->Run( &data, false, static_cast<SteamAPICall_t>( done.call ) );
    }

    // Reap the workers that already finished, but only once they really exited.
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    for ( size_t i = 0; i < g_workers.size(); )
    {
        if ( WaitForSingleObject( g_workers[i], 0 ) == WAIT_OBJECT_0 )
        {
            CloseHandle( g_workers[i] );
            g_workers.erase( g_workers.begin() + static_cast<long>( i ) );
        }
        else
        {
            ++i;
        }
    }
    LeaveCriticalSection( &g_httpLock );
}

void Offline_HTTPShutdown()
{
    HttpLockInit();
    EnterCriticalSection( &g_httpLock );
    if ( g_stopping )
    {
        LeaveCriticalSection( &g_httpLock );
        return;
    }
    g_stopping = 1;
    for ( const auto& entry : g_requests )
        InterlockedExchange( &entry.second->cancel, 1 );
    std::vector<HANDLE> workers;
    std::vector<HINTERNET> sessions;
    workers.swap( g_workers );
    sessions.swap( g_sessions );
    g_requests.clear();
    g_completed.clear();
    g_callResults.clear();
    InterlockedExchange( &g_totalBodyBytes, 0 );
    LeaveCriticalSection( &g_httpLock );

    for ( HINTERNET session : sessions )
        WinHttpCloseHandle( session );
    for ( HANDLE worker : workers )
    {
        WaitForSingleObject( worker, INFINITE );
        CloseHandle( worker );
    }

    EnterCriticalSection( &g_httpLock );
    g_completed.clear();
    g_stopping = 0;
    LeaveCriticalSection( &g_httpLock );
}
