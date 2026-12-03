#include "client.h"
#include "cl_server_content.h"
#include "cmd.h"
#include "common.h"
#include "conprint.h"
#include "sys.h"
#include "vgui_intwrap2.h"
#include "utlbuffer.h"
#include "utllinkedlist.h"
#include "utlvector.h"
#include "../external/steamworks/isteamhttp.h"
#include "../external/steamworks/steam_api_common.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>


#if !defined( _WIN32 )
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#endif

#if defined( _WIN32 ) && !defined( SW_RENDERER )
extern "C" _ACRTIMP void __cdecl _wassert( _In_z_ const wchar_t* expression, _In_z_ const wchar_t* filename,
	_In_ unsigned int line );
#endif

enum HTTPStatus
{
	HTTP_CONNECTING = 0,
	HTTP_FETCH = 1,
	HTTP_DONE = 2,
	HTTP_ABORTED = 3,
	HTTP_ERROR = 4,
	HTTP_RETRY = 5
};

enum HTTPError
{
	HTTP_ERROR_NONE = 0,
	HTTP_ERROR_ZERO_LENGTH_FILE = 1,
	HTTP_ERROR_CONNECTION_CLOSED = 2,
	HTTP_ERROR_INVALID_URL = 3,
	HTTP_ERROR_INVALID_PROTOCOL = 4,
	HTTP_ERROR_CANT_BIND_SOCKET = 5,
	HTTP_ERROR_CANT_CONNECT = 6,
	HTTP_ERROR_NO_HEADERS = 7,
	HTTP_ERROR_FILE_NONEXISTENT = 8,
	HTTP_ERROR_API = 9,
	HTTP_ERROR_SIZE_MISMATCH = 10,
	HTTP_ERROR_BAD_RANGE = 11,
	HTTP_ERROR_MAX = 12
};

struct RequestContext
{
	HTTPStatus status;
	HTTPError error;
	char baseURL[1024];
	char gamePath[1024];
	char storedPath[1024];
	char serverURL[1024];
	HTTPRequestHandle hOpenResource;
	SteamAPICall_t callHandle;
	int expectedSize;   // size from the server's resource list, 0 when unknown
	int fileOffset;     // bytes already written to partialPath
	FileHandle_t file;  // partialPath, NULL while no chunk is open
	char partialPath[1024];
	unsigned short activeIndex;
	int attempts;       // consecutive failed attempts for the current chunk
	double retryTime;   // realtime at which an HTTP_RETRY request is resent
	bool ranged;        // the current request asked for a byte range
};

#define MAX_HTTP_DOWNLOAD_SIZE ( 256 * 1024 * 1024 )
#define MAX_HTTP_QUEUED_REQUESTS 256

// Large files are fetched as byte ranges so that memory stays bounded and a
// dropped connection only costs the current chunk.
static constexpr int kHTTPChunkBytes = 4 * 1024 * 1024;
static constexpr int kHTTPMaxActiveRequests = 5;
static constexpr int kHTTPMaxRetries = 3;
static constexpr double kHTTPRetryDelay = 1.0;
static constexpr uint32 kHTTPNetworkTimeoutSeconds = 60;

#if !defined( _WIN64 )
static_assert( sizeof( CUtlLinkedList<RequestContext*, unsigned short> ) == 28 );
#endif

namespace SteamHTTPTypes
{

template <class T, class I, class L> class CUtlRBTree
{
public:
	struct Links_t
	{
		I m_Left;
		I m_Right;
		I m_Parent;
		I m_Tag;
	};

	struct Node_t : Links_t
	{
		T m_Data;
	};

	explicit CUtlRBTree( L less )
		: m_LessFunc( less ), m_Root( InvalidIndex() ), m_NumElements( 0 ), m_FirstFree( InvalidIndex() ),
		  m_TotalElements( 0 ), m_pElements( nullptr )
	{
	}

	~CUtlRBTree()
	{
		if ( m_TotalElements > 0 )
		{
			I nextFree = InvalidIndex();
			for ( I index = m_TotalElements - 1;; --index )
			{
				m_Elements[index].m_Right = nextFree;
				m_Elements[index].m_Left = index;
				nextFree = index;
				if ( index == 0 )
					break;
			}
			m_FirstFree = 0;
		}
		else
		{
			m_FirstFree = InvalidIndex();
		}
		m_Root = InvalidIndex();
		m_NumElements = 0;
	}

	static I InvalidIndex()
	{
		return static_cast<I>( -1 );
	}

	T& Element( I index )
	{
		return m_Elements[index].m_Data;
	}

	int TotalElements() const
	{
		return m_TotalElements;
	}

	bool IsValidIndex( I index ) const
	{
		return index >= 0 && index < m_TotalElements && m_Elements[index].m_Left != index;
	}

	I Find( const T& key )
	{
		I index = m_Root;
		while ( index != InvalidIndex() )
		{
			if ( m_LessFunc( key, m_Elements[index].m_Data ) )
				index = LeftChild( index );
			else if ( m_LessFunc( m_Elements[index].m_Data, key ) )
				index = RightChild( index );
			else
				return index;
		}
		return InvalidIndex();
	}

	I Insert( const T& key, bool insertDuplicates )
	{
		I parent = InvalidIndex();
		I index = m_Root;
		bool left = false;
		while ( index != InvalidIndex() )
		{
			parent = index;
			if ( m_LessFunc( key, m_Elements[index].m_Data ) )
			{
				left = true;
				index = LeftChild( index );
			}
			else
			{
				if ( !insertDuplicates && !m_LessFunc( m_Elements[index].m_Data, key ) )
				{
					m_Elements[index].m_Data = key;
					return index;
				}
				left = false;
				index = RightChild( index );
			}
		}

		index = AllocNode();
		Node_t& node = m_Elements[index];
		node.m_Parent = parent;
		node.m_Left = InvalidIndex();
		node.m_Right = InvalidIndex();
		node.m_Tag = RED;
		if ( parent == InvalidIndex() )
			m_Root = index;
		else if ( left )
			m_Elements[parent].m_Left = index;
		else
			m_Elements[parent].m_Right = index;
		InsertRebalance( index );
		++m_NumElements;
		m_Elements[index].m_Data = key;
		return index;
	}

	void Unlink( I elem )
	{
		if ( elem == InvalidIndex() )
			return;

		I y;
		if ( LeftChild( elem ) == InvalidIndex() || RightChild( elem ) == InvalidIndex() )
			y = elem;
		else
		{
			y = RightChild( elem );
			while ( LeftChild( y ) != InvalidIndex() )
				y = LeftChild( y );
		}

		I x = LeftChild( y );
		if ( x == InvalidIndex() )
			x = RightChild( y );

		int yColor = Tag( y );
		if ( x != InvalidIndex() )
			SetParent( x, Parent( y ) );
		if ( y != m_Root )
		{
			if ( y == LeftChild( Parent( y ) ) )
				SetLeftChild( Parent( y ), x );
			else
				SetRightChild( Parent( y ), x );
		}
		else
		{
			m_Root = x;
		}

		if ( y != elem )
		{
			SetParent( y, Parent( elem ) );
			if ( elem != m_Root )
			{
				if ( elem == LeftChild( Parent( elem ) ) )
					SetLeftChild( Parent( elem ), y );
				else
					SetRightChild( Parent( elem ), y );
			}
			else
			{
				m_Root = y;
			}
			SetLeftChild( y, LeftChild( elem ) );
			if ( LeftChild( elem ) != InvalidIndex() )
				SetParent( LeftChild( elem ), y );
			SetRightChild( y, RightChild( elem ) );
			if ( RightChild( elem ) != InvalidIndex() )
				SetParent( RightChild( elem ), y );
			SetColor( y, Tag( elem ) );
		}

		if ( yColor == BLACK && x != InvalidIndex() )
			RemoveRebalance( x );
	}

	void Free( I elem )
	{
		m_Elements[elem].m_Left = elem;
		m_Elements[elem].m_Right = m_FirstFree;
		--m_NumElements;
		m_FirstFree = elem;
	}

private:
	enum
	{
		RED = 0,
		BLACK = 1
	};

	Node_t& Links( I index )
	{
		static Node_t sentinel =
		{
			{ InvalidIndex(), InvalidIndex(), InvalidIndex(), BLACK },
			T()
		};
		if ( index == InvalidIndex() )
			return sentinel;
#if defined( _WIN32 ) && !defined( SW_RENDERER ) && !defined( HL25_HW_ENGINE )
		if ( index < 0 || index >= m_Elements.NumAllocated() )
			_wassert( L"IsIdxValid(i)", L"engine/download.cpp", __LINE__ );
#endif
		return m_Elements[index];
	}

	I LeftChild( I index )
	{
		return Links( index ).m_Left;
	}

	I RightChild( I index )
	{
		return Links( index ).m_Right;
	}

	I Parent( I index )
	{
		return Links( index ).m_Parent;
	}

	int Tag( I index )
	{
		return Links( index ).m_Tag;
	}

	void SetParent( I index, I parent )
	{
		m_Elements[index].m_Parent = parent;
	}

	void SetLeftChild( I index, I child )
	{
		Links( index ).m_Left = child;
	}

	void SetRightChild( I index, I child )
	{
		Links( index ).m_Right = child;
	}

	void SetColor( I index, int color )
	{
		if ( index == InvalidIndex() )
			return;
		m_Elements[index].m_Tag = color;
	}

	I AllocNode()
	{
		I index = m_FirstFree;
		if ( index == InvalidIndex() )
		{
			if ( m_TotalElements == m_Elements.NumAllocated() )
				m_Elements.Grow( 0 );
			index = m_TotalElements;
			++m_TotalElements;
		}
		else
		{
			m_FirstFree = m_Elements[index].m_Right;
		}
		m_pElements = m_Elements.Base();
		return index;
	}

	void RotateLeft( I index )
	{
		I right = RightChild( index );
		Links( index ).m_Right = LeftChild( right );
		if ( LeftChild( right ) != InvalidIndex() )
			SetParent( LeftChild( right ), index );
		if ( right != InvalidIndex() )
			SetParent( right, Parent( index ) );
		if ( index == m_Root )
			m_Root = right;
		else if ( index == LeftChild( Parent( index ) ) )
			SetLeftChild( Parent( index ), right );
		else
			SetRightChild( Parent( index ), right );
		Links( right ).m_Left = index;
		SetParent( index, right );
	}

	void RotateRight( I index )
	{
		I left = LeftChild( index );
		Links( index ).m_Left = RightChild( left );
		if ( RightChild( left ) != InvalidIndex() )
			SetParent( RightChild( left ), index );
		if ( left != InvalidIndex() )
			SetParent( left, Parent( index ) );
		if ( index == m_Root )
			m_Root = left;
		else if ( index == RightChild( Parent( index ) ) )
			SetRightChild( Parent( index ), left );
		else
			SetLeftChild( Parent( index ), left );
		Links( left ).m_Right = index;
		SetParent( index, left );
	}

	void InsertRebalance( I index )
	{
		while ( index != m_Root && Tag( Parent( index ) ) == RED )
		{
			I parent = Parent( index );
			I grandparent = Parent( parent );
			if ( parent == LeftChild( grandparent ) )
			{
				I uncle = RightChild( grandparent );
				if ( Tag( uncle ) == RED )
				{
					Links( parent ).m_Tag = BLACK;
					Links( uncle ).m_Tag = BLACK;
					Links( grandparent ).m_Tag = RED;
					index = grandparent;
				}
				else
				{
					if ( index == RightChild( parent ) )
					{
						index = parent;
						RotateLeft( index );
						parent = Parent( index );
						grandparent = Parent( parent );
					}
					Links( parent ).m_Tag = BLACK;
					Links( grandparent ).m_Tag = RED;
					RotateRight( grandparent );
				}
			}
			else
			{
				I uncle = LeftChild( grandparent );
				if ( Tag( uncle ) == RED )
				{
					Links( parent ).m_Tag = BLACK;
					Links( uncle ).m_Tag = BLACK;
					Links( grandparent ).m_Tag = RED;
					index = grandparent;
				}
				else
				{
					if ( index == LeftChild( parent ) )
					{
						index = parent;
						RotateRight( index );
						parent = Parent( index );
						grandparent = Parent( parent );
					}
					Links( parent ).m_Tag = BLACK;
					Links( grandparent ).m_Tag = RED;
					RotateLeft( grandparent );
				}
			}
		}
		Links( m_Root ).m_Tag = BLACK;
	}

	void RemoveRebalance( I elem )
	{
		while ( elem != m_Root && Tag( elem ) == BLACK )
		{
			I parent = Parent( elem );
			if ( elem == LeftChild( parent ) )
			{
				I sibling = RightChild( parent );
				if ( Tag( sibling ) == RED )
				{
					SetColor( sibling, BLACK );
					SetColor( parent, RED );
					RotateLeft( parent );
					sibling = RightChild( parent );
				}
				if ( Tag( LeftChild( sibling ) ) == BLACK && Tag( RightChild( sibling ) ) == BLACK )
				{
					SetColor( sibling, RED );
					elem = parent;
				}
				else
				{
					if ( Tag( RightChild( sibling ) ) == BLACK )
					{
						SetColor( LeftChild( sibling ), BLACK );
						SetColor( sibling, RED );
						RotateRight( sibling );
						sibling = RightChild( parent );
					}
					SetColor( sibling, Tag( parent ) );
					SetColor( parent, BLACK );
					SetColor( RightChild( sibling ), BLACK );
					RotateLeft( parent );
					elem = m_Root;
				}
			}
			else
			{
				I sibling = LeftChild( parent );
				if ( Tag( sibling ) == RED )
				{
					SetColor( sibling, BLACK );
					SetColor( parent, RED );
					RotateRight( parent );
					sibling = LeftChild( parent );
				}
				if ( Tag( RightChild( sibling ) ) == BLACK && Tag( LeftChild( sibling ) ) == BLACK )
				{
					SetColor( sibling, RED );
					elem = parent;
				}
				else
				{
					if ( Tag( LeftChild( sibling ) ) == BLACK )
					{
						SetColor( RightChild( sibling ), BLACK );
						SetColor( sibling, RED );
						RotateLeft( sibling );
						sibling = LeftChild( parent );
					}
					SetColor( sibling, Tag( parent ) );
					SetColor( parent, BLACK );
					SetColor( LeftChild( sibling ), BLACK );
					RotateRight( parent );
					elem = m_Root;
				}
			}
		}
		SetColor( elem, BLACK );
	}

	L m_LessFunc;
	CUtlMemory<Node_t> m_Elements;
	I m_Root;
	I m_NumElements;
	I m_FirstFree;
	I m_TotalElements;
	Node_t* m_pElements;
};
}

template <class T> class CDefOps
{
public:
	static bool LessFunc( const T& lhs, const T& rhs )
	{
		return lhs < rhs;
	}
};

using CallResultTree =
	SteamHTTPTypes::CUtlRBTree<SteamAPICall_t, int, bool ( * )( const SteamAPICall_t&, const SteamAPICall_t& )>;

#if !defined( _WIN64 )
static_assert( sizeof( CallResultTree ) == 36 );
#endif

class DownloadManager;

template <class T, class P> class CMultipleCallResults : public CCallbackBase
{
public:
	using func_t = void ( T::* )( P*, bool, SteamAPICall_t );

	CMultipleCallResults( T* object, func_t function )
		: m_mapAPICalls( CDefOps<SteamAPICall_t>::LessFunc ), m_pObj( object ), m_Func( function )
	{
		m_nCallbackFlags = 0;
		m_iCallback = P::k_iCallback;
	}

	~CMultipleCallResults()
	{
		for ( int index = 0; index < m_mapAPICalls.TotalElements(); ++index )
		{
			if ( m_mapAPICalls.IsValidIndex( index ) )
				SteamAPI_UnregisterCallResult( this, m_mapAPICalls.Element( index ) );
		}
	}

	void Track( SteamAPICall_t call )
	{
		m_mapAPICalls.Insert( call, true );
		SteamAPI_RegisterCallResult( this, call );
	}

	void Run( void* param ) override;
	void Run( void* param, bool ioFailure, SteamAPICall_t call ) override;
	int GetCallbackSizeBytes() override;

private:
	CallResultTree m_mapAPICalls;
	T* m_pObj;
	func_t m_Func;
};

class DownloadManager
{
public:
	typedef CUtlVector<char*> StrVector;

	DownloadManager();
	~DownloadManager();

	void OnHTTPRequestCompleted( HTTPRequestCompleted_t* callback, bool ioFailure, SteamAPICall_t call );
	void ReleaseRequestHandle( RequestContext* element );
	RequestContext* FindRequestByCall( SteamAPICall_t call );
	bool HasMapBeenDownloadedFromServer( const char* serverMapName );
	void ClearDownloads();
	void MarkMapAsDownloadedFromServer( const char* serverMapName );
	void Reset();
	bool Queue( const char* baseURL, const char* gamePath, int expectedSize );
	void CheckActiveDownload();
	void StartNewDownload();
	void Update();

	CMultipleCallResults<DownloadManager, HTTPRequestCompleted_t> m_HTTPRequestCompleted;
	CUtlVector<RequestContext*> m_queuedRequests;
	CUtlLinkedList<RequestContext*, unsigned short> m_activeRequest;
	int m_lastPercent;
	int m_totalRequests;
	StrVector m_downloadedMaps;

private:
	bool IsQueued( const char* gamePath ) const;
	void BeginFile( RequestContext* request );
	void SendChunkRequest( RequestContext* request );
	void HandleChunkCompleted( RequestContext* request, HTTPRequestCompleted_t* callback );
	void ScheduleRetry( RequestContext* request, HTTPError error );
	void FailRequest( RequestContext* request, HTTPError error );
	void FinalizeFile( RequestContext* request );
	void ClosePartialFile( RequestContext* request );
};

static DownloadManager TheDownloadManager;

static char* DL_SharedVarArgs( const char* format, ... )
{
	static char string[4][1024];
	static int curstring = 0;

	curstring = ( curstring + 1 ) % 4;
	va_list arguments;
	va_start( arguments, format );
	_vsnprintf( string[curstring], sizeof( string[curstring] ), format, arguments );
	va_end( arguments );
	return string[curstring];
}

template <class T, class P> void CMultipleCallResults<T, P>::Run( void* param )
{
	( m_pObj->*m_Func )( static_cast<P*>( param ), false, 0 );
}

template <class T, class P> void CMultipleCallResults<T, P>::Run( void* param, bool ioFailure, SteamAPICall_t call )
{
	int elem = m_mapAPICalls.Find( call );
	if ( elem == m_mapAPICalls.InvalidIndex() )
		return;
	m_mapAPICalls.Unlink( elem );
	m_mapAPICalls.Free( elem );
	( m_pObj->*m_Func )( static_cast<P*>( param ), ioFailure, call );
}

template <class T, class P> int CMultipleCallResults<T, P>::GetCallbackSizeBytes()
{
	return sizeof( P );
}

DownloadManager::DownloadManager()
	: m_HTTPRequestCompleted( this, &DownloadManager::OnHTTPRequestCompleted ), m_lastPercent( 0 ), m_totalRequests( 0 )
{
}

DownloadManager::~DownloadManager()
{
	Reset();
	ClearDownloads();
}

void DownloadManager::ReleaseRequestHandle( RequestContext* element )
{
	if ( element == nullptr || element->hOpenResource == 0 )
		return;

	SteamHTTP()->ReleaseHTTPRequest( element->hOpenResource );
	element->hOpenResource = 0;
}

RequestContext* DownloadManager::FindRequestByCall( SteamAPICall_t call )
{
	if ( call == 0 )
		return nullptr;

	unsigned short index = m_activeRequest.Head();
	while ( index != m_activeRequest.InvalidIndex() )
	{
		RequestContext* element = m_activeRequest.Element( index );
		if ( element != nullptr && element->callHandle == call )
			return element;
		index = m_activeRequest.Next( index );
	}
	return nullptr;
}

static const char* DescribeHTTPError( HTTPError error )
{
	switch ( error )
	{
	case HTTP_ERROR_NONE:
		return "no error";
	case HTTP_ERROR_ZERO_LENGTH_FILE:
		return "empty response";
	case HTTP_ERROR_CONNECTION_CLOSED:
		return "connection closed";
	case HTTP_ERROR_INVALID_URL:
		return "invalid URL";
	case HTTP_ERROR_INVALID_PROTOCOL:
		return "invalid protocol";
	case HTTP_ERROR_CANT_BIND_SOCKET:
		return "cannot bind socket";
	case HTTP_ERROR_CANT_CONNECT:
		return "cannot connect";
	case HTTP_ERROR_NO_HEADERS:
		return "no response headers";
	case HTTP_ERROR_FILE_NONEXISTENT:
		return "not found on the download server";
	case HTTP_ERROR_API:
		return "HTTP interface failure";
	case HTTP_ERROR_SIZE_MISMATCH:
		return "size differs from the server's resource list";
	case HTTP_ERROR_BAD_RANGE:
		return "invalid Content-Range in response";
	default:
		return "unknown error";
	}
}

static bool IsRetryableStatus( EHTTPStatusCode status )
{
	return status == k_EHTTPStatusCode408RequestTimeout || status == k_EHTTPStatusCode429TooManyRequests
		|| static_cast<int>( status ) >= 500;
}

// "bytes <start>-<end>/<total>"; total is 0 for "/*".
static bool ParseContentRange( HTTPRequestHandle request, int* rangeStart, int* rangeEnd, int* rangeTotal )
{
	uint32 headerSize = 0;
	if ( !SteamHTTP()->GetHTTPResponseHeaderSize( request, "Content-Range", &headerSize )
		 || headerSize == 0 || headerSize > 128 )
		return false;

	char value[128];
	if ( !SteamHTTP()->GetHTTPResponseHeaderValue( request, "Content-Range", reinterpret_cast<uint8*>( value ), headerSize ) )
		return false;

	int start = 0;
	int end = 0;
	int consumed = 0;
	if ( std::sscanf( value, "bytes %d-%d%n", &start, &end, &consumed ) != 2 || start < 0 || end < start )
		return false;

	*rangeStart = start;
	*rangeEnd = end;
	*rangeTotal = value[consumed] == '/' && value[consumed + 1] != '*' ? std::atoi( value + consumed + 1 ) : 0;
	return true;
}

static void CreateDownloadDirectory( const char* gamePath )
{
	char filedir[MAX_PATH];
	_snprintf( filedir, sizeof( filedir ), "%s", gamePath );
	COM_FixSlashes( filedir );
#if defined( _WIN32 )
	char* slash = std::strrchr( filedir, '\\' );
#else
	char* slash = std::strrchr( filedir, '/' );
#endif
	if ( slash != nullptr )
	{
		*slash = 0;
		FS_CreateDirHierarchy( filedir, "GAMECONFIG" );
	}
	else
	{
		FS_CreateDirHierarchy( com_empty_string, "GAMECONFIG" );
	}
}

void DownloadManager::ClosePartialFile( RequestContext* request )
{
	if ( request->file )
	{
		FS_Close( request->file );
		request->file = nullptr;
	}
}

void DownloadManager::FailRequest( RequestContext* request, HTTPError error )
{
	ReleaseRequestHandle( request );
	ClosePartialFile( request );
	if ( request->partialPath[0] )
		FS_RemoveFile( request->partialPath, "GAMECONFIG" );
	request->error = error;
	request->status = HTTP_ERROR;
	Con_Printf( "HTTP download of %s%s failed: %s\n", request->baseURL, request->gamePath, DescribeHTTPError( error ) );
}

void DownloadManager::ScheduleRetry( RequestContext* request, HTTPError error )
{
	ReleaseRequestHandle( request );
	++request->attempts;
	if ( request->attempts > kHTTPMaxRetries )
	{
		FailRequest( request, error );
		return;
	}

	request->status = HTTP_RETRY;
	request->retryTime = realtime + kHTTPRetryDelay * ( 1 << ( request->attempts - 1 ) );
}

void DownloadManager::FinalizeFile( RequestContext* request )
{
	ClosePartialFile( request );
	if ( request->expectedSize > 0 && request->fileOffset != request->expectedSize )
	{
		FailRequest( request, HTTP_ERROR_SIZE_MISMATCH );
		return;
	}

	if ( !CL_IsServerStoredPathSafe( request->storedPath ) || !CL_IsServerStoredPathSafe( request->partialPath ) )
	{
		FailRequest( request, HTTP_ERROR_API );
		return;
	}
	if ( !FS_FileExists( request->storedPath ) && !CL_PublishServerDownload( request->partialPath, request->storedPath ) )
	{
		FailRequest( request, HTTP_ERROR_API );
		return;
	}
	if ( FS_FileExists( request->partialPath ) )
		FS_RemoveFile( request->partialPath, "GAMECONFIG" );

	Con_DPrintf( "Saved %s%s to disk\n", request->baseURL, request->gamePath );
	request->error = HTTP_ERROR_NONE;
	request->status = HTTP_DONE;
}

void DownloadManager::SendChunkRequest( RequestContext* request )
{
	ReleaseRequestHandle( request );

	char fullURL[2048];
	const int urlLength = _snprintf( fullURL, sizeof( fullURL ), "%s%s", request->baseURL, request->gamePath );
	if ( urlLength < 0 || urlLength >= static_cast<int>( sizeof( fullURL ) ) )
	{
		Con_DPrintf( "The download URL is too long, ignoring it.\n" );
		FailRequest( request, HTTP_ERROR_INVALID_URL );
		return;
	}
	for ( char* cursor = fullURL; *cursor != 0; ++cursor )
	{
		if ( *cursor == '\\' )
			*cursor = '/';
	}
	Con_DPrintf( "Requesting HTTP download of %s%s.\n", request->baseURL, request->gamePath );

	request->hOpenResource = SteamHTTP()->CreateHTTPRequest( k_EHTTPMethodGET, fullURL );
	if ( request->hOpenResource == 0 )
	{
		ScheduleRetry( request, HTTP_ERROR_API );
		return;
	}

	SteamHTTP()->SetHTTPRequestHeaderValue( request->hOpenResource, "Cache-Control", "no-cache" );
	SteamHTTP()->SetHTTPRequestHeaderValue( request->hOpenResource, "User-Agent", "Half-Life" );
	SteamHTTP()->SetHTTPRequestNetworkActivityTimeout( request->hOpenResource, kHTTPNetworkTimeoutSeconds );
	SteamHTTP()->SetHTTPRequestContextValue( request->hOpenResource, request->activeIndex );

	request->ranged = request->expectedSize > kHTTPChunkBytes;
	if ( request->ranged )
	{
		char range[64];
		_snprintf( range, sizeof( range ), "bytes=%d-%d", request->fileOffset,
			std::min( request->expectedSize, request->fileOffset + kHTTPChunkBytes ) - 1 );
		SteamHTTP()->SetHTTPRequestHeaderValue( request->hOpenResource, "Range", range );
	}

	SteamAPICall_t call = 0;
	if ( SteamHTTP()->SendHTTPRequest( request->hOpenResource, &call ) )
	{
		request->callHandle = call;
		m_HTTPRequestCompleted.Track( call );
		request->status = HTTP_FETCH;
	}
	else
	{
		ScheduleRetry( request, HTTP_ERROR_API );
	}
}

void DownloadManager::BeginFile( RequestContext* request )
{
	if ( FS_FileExists( request->storedPath ) )
	{
		request->error = HTTP_ERROR_NONE;
		request->status = HTTP_DONE;
		return;
	}

	_snprintf( request->partialPath, sizeof( request->partialPath ), "%s.part", request->storedPath );
	if ( !CL_IsServerStoredPathSafe( request->partialPath ) )
	{
		request->partialPath[0] = '\0';
		FailRequest( request, HTTP_ERROR_API );
		return;
	}
	CreateDownloadDirectory( request->storedPath );
	request->file = FS_OpenPathID( request->partialPath, "wb", "GAMECONFIG" );
	if ( !request->file )
	{
		Con_Printf( "Couldn't create %s for downloading\n", request->partialPath );
		FailRequest( request, HTTP_ERROR_API );
		return;
	}

	request->fileOffset = 0;
	request->attempts = 0;
	SendChunkRequest( request );
}

void DownloadManager::HandleChunkCompleted( RequestContext* request, HTTPRequestCompleted_t* callback )
{
	HTTPError error = HTTP_ERROR_NONE;
	bool complete = false;
	const EHTTPStatusCode status = callback->m_eStatusCode;

	if ( !callback->m_bRequestSuccessful )
	{
		ScheduleRetry( request, HTTP_ERROR_CONNECTION_CLOSED );
		return;
	}

	if ( status != k_EHTTPStatusCode200OK && status != k_EHTTPStatusCode206PartialContent )
	{
		if ( IsRetryableStatus( status ) )
			ScheduleRetry( request, HTTP_ERROR_API );
		else
			FailRequest( request, status == k_EHTTPStatusCode404NotFound || status == k_EHTTPStatusCode410Gone
					? HTTP_ERROR_FILE_NONEXISTENT : HTTP_ERROR_API );
		return;
	}

	uint32 bodySize = 0;
	if ( !SteamHTTP()->GetHTTPResponseBodySize( callback->m_hRequest, &bodySize ) )
	{
		ScheduleRetry( request, HTTP_ERROR_API );
		return;
	}
	if ( bodySize == 0 )
	{
		ScheduleRetry( request, HTTP_ERROR_ZERO_LENGTH_FILE );
		return;
	}
	if ( bodySize > MAX_HTTP_DOWNLOAD_SIZE )
	{
		FailRequest( request, HTTP_ERROR_SIZE_MISMATCH );
		return;
	}

	CUtlBuffer buffer( 0, static_cast<int>( bodySize ), false );
	if ( !SteamHTTP()->GetHTTPResponseBodyData( callback->m_hRequest, static_cast<uint8*>( buffer.Base() ), bodySize ) )
	{
		FailRequest( request, HTTP_ERROR_API );
		return;
	}

	int rangeStart = 0;
	int rangeEnd = 0;
	int rangeTotal = 0;
	const bool rangeParsed = status != k_EHTTPStatusCode206PartialContent
		|| ParseContentRange( callback->m_hRequest, &rangeStart, &rangeEnd, &rangeTotal );
	// The body is in memory and the headers have been read: the request handle
	// is no longer needed, and the next chunk gets a fresh one.
	ReleaseRequestHandle( request );

	if ( status == k_EHTTPStatusCode200OK )
	{
		// A full body after partial chunks means the server stopped honouring
		// Range: start over from that body.
		if ( request->fileOffset != 0 )
		{
			ClosePartialFile( request );
			request->file = CL_IsServerStoredPathSafe( request->partialPath )
				? FS_OpenPathID( request->partialPath, "wb", "GAMECONFIG" ) : nullptr;
			if ( !request->file )
			{
				error = HTTP_ERROR_API;
			}
			else
			{
				request->fileOffset = 0;
			}
		}

		if ( error == HTTP_ERROR_NONE )
		{
			if ( request->expectedSize > 0 && static_cast<int>( bodySize ) != request->expectedSize )
			{
				error = HTTP_ERROR_SIZE_MISMATCH;
			}
			else if ( FS_Write( buffer.Base(), static_cast<int>( bodySize ), 1, request->file )
					  != static_cast<int>( bodySize ) )
			{
				error = HTTP_ERROR_API;
			}
			else
			{
				request->fileOffset = static_cast<int>( bodySize );
				complete = true;
			}
		}
	}
	else
	{
		if ( !request->ranged || !rangeParsed || rangeStart != request->fileOffset
			 || rangeEnd - rangeStart + 1 != static_cast<int>( bodySize )
			 || ( rangeTotal != 0 && rangeTotal != request->expectedSize ) )
		{
			error = HTTP_ERROR_BAD_RANGE;
		}
		else if ( FS_Write( buffer.Base(), static_cast<int>( bodySize ), 1, request->file )
				  != static_cast<int>( bodySize ) )
		{
			error = HTTP_ERROR_API;
		}
		else
		{
			request->fileOffset += static_cast<int>( bodySize );
			if ( request->fileOffset >= request->expectedSize )
			{
				complete = true;
			}
		}
	}

	if ( error != HTTP_ERROR_NONE )
	{
		FailRequest( request, error );
		return;
	}

	if ( complete )
	{
		FinalizeFile( request );
		return;
	}

	request->attempts = 0;
	SendChunkRequest( request );
}

void DownloadManager::OnHTTPRequestCompleted( HTTPRequestCompleted_t* callback, bool ioFailure, SteamAPICall_t call )
{
	if ( callback == nullptr )
		return;

	// No response to read: match the request by its unique call handle.
	if ( ioFailure )
	{
		RequestContext* failed = FindRequestByCall( call );
		if ( failed && failed->status == HTTP_FETCH )
			ScheduleRetry( failed, HTTP_ERROR_CONNECTION_CLOSED );
		return;
	}

	unsigned short index = static_cast<unsigned short>( callback->m_ulContextValue );
	if ( !m_activeRequest.IsValidIndex( index ) )
	{
		if ( callback->m_hRequest != 0 )
			SteamHTTP()->ReleaseHTTPRequest( callback->m_hRequest );
		return;
	}

	RequestContext* element = m_activeRequest.Element( index );
	// A late callback for a request that was already released must not be
	// attributed to a context that since reused its slot.
	if ( element == nullptr || element->hOpenResource != callback->m_hRequest )
	{
		if ( callback->m_hRequest != 0 )
			SteamHTTP()->ReleaseHTTPRequest( callback->m_hRequest );
		return;
	}

	HandleChunkCompleted( element, callback );
}

bool DownloadManager::HasMapBeenDownloadedFromServer( const char* serverMapName )
{
	if ( serverMapName == nullptr )
		return false;
	for ( int index = 0; index < m_downloadedMaps.Count(); ++index )
	{
		if ( m_downloadedMaps[index] != nullptr && _stricmp( serverMapName, m_downloadedMaps[index] ) == 0 )
			return true;
	}
	return false;
}

void DownloadManager::ClearDownloads()
{
	for ( int index = 0; index < m_downloadedMaps.Count(); ++index )
		delete[] m_downloadedMaps[index];
	m_downloadedMaps.RemoveAll();
}

void DownloadManager::MarkMapAsDownloadedFromServer( const char* serverMapName )
{
	if ( serverMapName == nullptr )
		return;
	if ( HasMapBeenDownloadedFromServer( serverMapName ) )
		return;

	std::size_t length = std::strlen( serverMapName );
	char* copy = new char[length + 1];
	std::strcpy( copy, serverMapName );
	m_downloadedMaps.AddToTail( copy );
}

void DownloadManager::Reset()
{
	if ( m_activeRequest.Count() != 0 )
	{
		unsigned short index = m_activeRequest.Head();
		while ( index != m_activeRequest.InvalidIndex() )
		{
			unsigned short next = m_activeRequest.Next( index );
			RequestContext* element = m_activeRequest.Element( index );
			Con_DPrintf( "Aborting download of %s\n", element->gamePath );
			ReleaseRequestHandle( element );
			ClosePartialFile( element );
			if ( element->partialPath[0] )
				FS_RemoveFile( element->partialPath, "GAMECONFIG" );
			delete element;
			index = next;
		}
		m_activeRequest.RemoveAll();
		StopLoadingProgressBar();
	}

	for ( int index = 0; index < m_queuedRequests.Count(); ++index )
		delete m_queuedRequests[index];
	m_queuedRequests.RemoveAll();
	m_lastPercent = 0;
	m_totalRequests = 0;
}

static bool FillRequest( RequestContext* request, const char* baseURL, const char* gamePath, int expectedSize )
{
	if ( request == nullptr || baseURL == nullptr || gamePath == nullptr )
		return false;

	std::memset( request, 0, sizeof( *request ) );
	request->status = HTTP_CONNECTING;
	if ( std::strlen( baseURL ) >= sizeof( request->baseURL ) || std::strlen( gamePath ) >= sizeof( request->gamePath ) )
		return false;

	_snprintf( request->baseURL, sizeof( request->baseURL ), "%s", baseURL );
	_snprintf( request->gamePath, sizeof( request->gamePath ), "%s", gamePath );
	if ( !CL_ServerResourcePath( gamePath, request->storedPath, sizeof( request->storedPath ) - sizeof( ".part" ) ) )
		return false;
	_snprintf( 
		request->serverURL, sizeof( request->serverURL ), "%s", NET_AdrToString( cls.netchan.remote_address ) );
	request->expectedSize = expectedSize > 0 ? expectedSize : 0;
	return true;
}

bool DownloadManager::IsQueued( const char* gamePath ) const
{
	for ( int index = 0; index < m_queuedRequests.Count(); ++index )
	{
		if ( _stricmp( gamePath, m_queuedRequests[index]->gamePath ) == 0 )
			return true;
	}

	unsigned short index = m_activeRequest.Head();
	while ( index != m_activeRequest.InvalidIndex() )
	{
		if ( _stricmp( gamePath, m_activeRequest.Element( index )->gamePath ) == 0 )
			return true;
		index = m_activeRequest.Next( index );
	}
	return false;
}

bool DownloadManager::Queue( const char* baseURL, const char* gamePath, int expectedSize )
{
	if ( std::strcmp( cls.servername, "local" ) == 0 )
		return false;

	if ( !CL_ValidateServerResource( gamePath ) )
	{
		Con_DPrintf( "Refusing to download an unsafe path.\n" );
		return false;
	}

	if ( IsQueued( gamePath ) )
		return true;

	if ( m_queuedRequests.Count() >= MAX_HTTP_QUEUED_REQUESTS )
	{
		Con_Printf( "The download queue is full, %s will be requested from the game server.\n", gamePath );
		return false;
	}

	RequestContext* request = new RequestContext;
	if ( !FillRequest( request, baseURL, gamePath, expectedSize ) )
	{
		delete request;
		Con_DPrintf( "Refusing to download an invalid request.\n" );
		return false;
	}

	++m_totalRequests;
	m_queuedRequests.AddToTail( request );
	return true;
}

qboolean CL_QueueHTTPDownload( const char* filename, int expectedSize )
{
	return TheDownloadManager.Queue( cl.downloadUrl, filename, expectedSize ) ? 1 : 0;
}

void DownloadManager::CheckActiveDownload()
{
	CUtlVector<int> finished;
	unsigned short index = m_activeRequest.Head();
	bool completedRequest = false;
	float percentDone = 0.0f;
	float totalPercent = 0.0f;

	while ( index != m_activeRequest.InvalidIndex() )
	{
		RequestContext* element = m_activeRequest.Element( index );
		unsigned short next = m_activeRequest.Next( index );
		if ( element->status == HTTP_DONE || element->status == HTTP_ERROR )
		{
			SetSecondaryProgressBarText( element->gamePath );
			finished.AddToTail( index );
			completedRequest = true;
		}
		else if ( element->status == HTTP_RETRY )
		{
			if ( realtime >= element->retryTime )
				SendChunkRequest( element );
		}
		else if ( element->status == HTTP_FETCH )
		{
			SetSecondaryProgressBarText( element->gamePath );
			float newPercent = 0.0f;
			if ( element->hOpenResource != 0 )
				SteamHTTP()->GetHTTPDownloadProgressPct( element->hOpenResource, &newPercent );
			totalPercent += 100.0f;
			if ( element->expectedSize > 0 )
			{
				const int chunkLength = std::min( element->expectedSize, element->fileOffset + kHTTPChunkBytes )
					- element->fileOffset;
				percentDone += 100.0f * ( static_cast<float>( element->fileOffset )
					+ 0.01f * newPercent * static_cast<float>( chunkLength ) ) / static_cast<float>( element->expectedSize );
			}
			else
			{
				percentDone += newPercent;
			}
		}
		index = next;
	}

	if ( totalPercent > 0.0f )
		percentDone = percentDone / totalPercent * 100.0f;

	if ( percentDone != static_cast<float>( m_lastPercent ) )
	{
		m_lastPercent = static_cast<int>( percentDone );
		SetSecondaryProgressBar( static_cast<float>( m_lastPercent ) * 0.01f );
	}

	for ( int finishedIndex = 0; finishedIndex < finished.Count(); ++finishedIndex )
	{
		unsigned short activeIndex = static_cast<unsigned short>( finished[finishedIndex] );
		RequestContext* element = m_activeRequest.Element( activeIndex );
		ReleaseRequestHandle( element );
		ClosePartialFile( element );
		delete element;
		m_activeRequest.Remove( activeIndex );
	}

	if ( completedRequest && m_activeRequest.Count() == 0 && m_queuedRequests.Count() == 0 )
	{
		StopLoadingProgressBar();
		Cbuf_AddText( "retry\n" );
	}
}

void DownloadManager::StartNewDownload()
{
	if ( m_queuedRequests.Count() == 0 || SteamHTTP() == nullptr )
		return;

	while ( m_queuedRequests.Count() != 0 && m_activeRequest.Count() < kHTTPMaxActiveRequests )
	{
		RequestContext* request = m_queuedRequests[0];
		m_queuedRequests.Remove( 0 );
		request->activeIndex = m_activeRequest.AddToTail( request );

		ContinueLoadingProgressBar( "Http", m_totalRequests - m_queuedRequests.Count(), 0.0f );
		SetLoadingProgressBarStatusText( "#GameUI_VerifyingAndDownloading" );
		SetSecondaryProgressBarText( request->gamePath );
		SetSecondaryProgressBar( 0.0f );
		m_lastPercent = 0;

		BeginFile( request );
	}
}

void CL_HTTPUpdate()
{
	TheDownloadManager.CheckActiveDownload();
	TheDownloadManager.StartNewDownload();
}

void DownloadManager::Update()
{
	CheckActiveDownload();
	StartNewDownload();
}

void CL_HTTPStop_f()
{
	TheDownloadManager.Reset();
}

void CL_HTTPCancel_f()
{
	TheDownloadManager.Reset();
	TheDownloadManager.ClearDownloads();
}

int CL_GetDownloadQueueSize()
{
	return TheDownloadManager.m_queuedRequests.Count();
}

int CL_CanUseHTTPDownload()
{
	if ( cl.downloadUrl[0] == 0 )
		return 0;
	if ( TheDownloadManager.HasMapBeenDownloadedFromServer(
			 DL_SharedVarArgs( "%s:%s", cls.servername, cl.levelname ) ) )
		return 0;
	return 1;
}

void CL_MarkMapAsUsingHTTPDownload()
{
	TheDownloadManager.MarkMapAsDownloadedFromServer( DL_SharedVarArgs( "%s:%s", cls.servername, cl.levelname ) );
}
