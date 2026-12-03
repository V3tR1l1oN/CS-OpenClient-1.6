#include "hashpak.h"
#include "common.h"
#include "conprint.h"
#include "crc.h"
#include "mem.h"
#include "sys.h"
#include "cmd.h"
#include "cvar.h"

#include <climits>
#include <cstdio>
#include <cstring>

#define HASHPAK_VERSION 1

#define MAX_HASHPAK_FILE_ENTRIES 32768
#define MAX_HASHPAK_LUMP_SIZE ( 128 * 1024 )
#define MAX_HASHPAK_QUEUE_ENTRIES 512
#define MAX_HASHPAK_QUEUE_BYTES ( 64 * 1024 * 1024 )

static FileHandle_t HPAK_OpenRead( const char* name )
{
	if ( FileHandle_t file = FS_OpenPathID( name, "rb", "GAMECONFIG" ) )
		return file;
	return FS_Open( name, "rb" );
}

// HPAK entries retain the original 32-bit on-disk layout.
typedef struct hash_pack_resource_s
{
	char szFileName[MAX_QPATH];
	resourcetype_t type;
	int nIndex;
	int nDownloadSize;
	unsigned char ucFlags;
	unsigned char rgucMD5_hash[MD5_DIGEST_BYTES];
	unsigned char playernum;
	unsigned char rguc_reserved[32];
} hash_pack_resource_t;

typedef struct hash_pack_entry_s
{
	hash_pack_resource_t resource;
	int pNext;
	int pPrev;
	int nOffset;
	int nFileLength;
} hash_pack_entry_t;

static_assert( sizeof( hash_pack_resource_t ) == 128, "Invalid HPAK resource layout" );
static_assert( sizeof( hash_pack_entry_t ) == 144, "Invalid HPAK entry layout" );

typedef struct hash_pack_directory_s
{
	int nEntries;
	int nDirectoryOffset;
	hash_pack_entry_t* p_rgEntries;
} hash_pack_directory_t;

typedef struct hash_pack_header_s
{
	char szFileStamp[4];
	int version;
	int nDirectoryOffset;
} hash_pack_header_t;

typedef struct hash_pack_queue_s
{
	char* pakname;
	resource_t resource;
	int datasize;
	void* data;
	hash_pack_queue_s* next;
} hash_pack_queue_t;

hash_pack_queue_t* gp_hpak_queue;
static int g_hpak_queue_entries;
static int g_hpak_queue_bytes;

extern cvar_t hpk_maxsize;

static const char* HPAK_ResourceTypeName( resourcetype_t type )
{
	switch ( type )
	{
	case t_sound:
		return "sound";
	case t_skin:
		return "skin";
	case t_model:
		return "model";
	case t_decal:
		return "decal";
	case t_generic:
		return "generic";
	case t_eventscript:
		return "event";
	default:
		return "?";
	}
}

static bool HPAK_Read( FileHandle_t fp, void* output, int bytes )
{
	return bytes >= 0 && FS_Read( output, bytes, 1, fp ) == bytes;
}

static bool HPAK_Write( FileHandle_t fp, const void* input, int bytes )
{
	return bytes >= 0 && FS_Write( input, bytes, 1, fp ) == bytes;
}

static bool HPAK_Copy( FileHandle_t destination, FileHandle_t source, int bytes )
{
	byte buffer[64 * 1024];
	while ( bytes > 0 )
	{
		const int chunk = bytes > (int)sizeof( buffer ) ? (int)sizeof( buffer ) : bytes;
		if ( !HPAK_Read( source, buffer, chunk ) || !HPAK_Write( destination, buffer, chunk ) )
			return false;
		bytes -= chunk;
	}
	return bytes == 0;
}

static bool HPAK_HashLump( resource_t* pResource, void* pData, FileHandle_t fpSource, byte* digest )
{
	if ( !pResource || pResource->nDownloadSize < 1 || pResource->nDownloadSize > MAX_HASHPAK_LUMP_SIZE
		 || ( pData && fpSource ) || ( !pData && !fpSource ) )
		return false;

	MD5Context_t context;
	Q_memset( &context, 0, sizeof( context ) );
	MD5Init( &context );

	if ( pData )
	{
		MD5Update( &context, (byte*)pData, pResource->nDownloadSize );
	}
	else
	{
		const unsigned int position = FS_Tell( fpSource );
		byte* buffer = (byte*)Mem_Malloc( pResource->nDownloadSize );
		if ( !buffer )
			return false;

		const bool read = HPAK_Read( fpSource, buffer, pResource->nDownloadSize );
		FS_Seek( fpSource, position, FILESYSTEM_SEEK_HEAD );
		if ( !read )
		{
			Mem_Free( buffer );
			return false;
		}

		MD5Update( &context, buffer, pResource->nDownloadSize );
		Mem_Free( buffer );
	}

	MD5Final( digest, &context );
	return true;
}

static bool HPAK_WriteLump( FileHandle_t destination, resource_t* pResource, void* pData, FileHandle_t fpSource )
{
	if ( pData )
		return HPAK_Write( destination, pData, pResource->nDownloadSize );
	return HPAK_Copy( destination, fpSource, pResource->nDownloadSize );
}

static bool HPAK_ReadLump( FileHandle_t fp, const hash_pack_entry_t* entry, byte** output, byte* digestOut = nullptr )
{
	*output = nullptr;
	byte* data = (byte*)Mem_Malloc( entry->nFileLength );
	if ( !data )
		return false;

	FS_Seek( fp, entry->nOffset, FILESYSTEM_SEEK_HEAD );
	if ( !HPAK_Read( fp, data, entry->nFileLength ) )
	{
		Mem_Free( data );
		return false;
	}

	byte digest[MD5_DIGEST_BYTES];
	MD5Context_t context;
	Q_memset( &context, 0, sizeof( context ) );
	MD5Init( &context );
	MD5Update( &context, data, entry->nFileLength );
	MD5Final( digest, &context );
	if ( digestOut )
		Q_memcpy( digestOut, digest, sizeof( digest ) );

	if ( Q_memcmp( digest, entry->resource.rgucMD5_hash, sizeof( digest ) ) )
	{
		Mem_Free( data );
		return false;
	}

	*output = data;
	return true;
}

static void HPAK_FreeDirectory( hash_pack_directory_t* directory )
{
	Mem_Free( directory->p_rgEntries );
	Q_memset( directory, 0, sizeof( *directory ) );
}

static bool HPAK_ReadDirectoryHeader(
	FileHandle_t fp, const char* name, const char* versionError, hash_pack_directory_t* directory )
{
	hash_pack_header_t header = {};
	Q_memset( directory, 0, sizeof( *directory ) );

	if ( !HPAK_Read( fp, &header, sizeof( header ) ) )
	{
		Con_Printf( "%s has a truncated HPAK header\n", name );
		return false;
	}

	if ( Q_strncmp( header.szFileStamp, "HPAK", sizeof( header.szFileStamp ) ) )
	{
		Con_Printf( "%s is not an HPAK file\n", name );
		return false;
	}

	if ( header.version != HASHPAK_VERSION )
	{
		Con_Printf( "%s", versionError );
		return false;
	}

	const unsigned int fileSize = FS_Size( fp );
	if ( fileSize > INT_MAX || header.nDirectoryOffset < (int)sizeof( hash_pack_header_t )
		 || static_cast<unsigned int>( header.nDirectoryOffset ) > fileSize
		 || fileSize - static_cast<unsigned int>( header.nDirectoryOffset ) < sizeof( directory->nEntries ) )
	{
		Con_Printf( "%s has an invalid HPAK directory offset\n", name );
		return false;
	}

	directory->nDirectoryOffset = header.nDirectoryOffset;
	FS_Seek( fp, header.nDirectoryOffset, FILESYSTEM_SEEK_HEAD );
	if ( !HPAK_Read( fp, &directory->nEntries, sizeof( directory->nEntries ) ) )
	{
		Con_Printf( "%s has a truncated HPAK directory\n", name );
		return false;
	}

	if ( directory->nEntries < 1 || directory->nEntries > MAX_HASHPAK_FILE_ENTRIES )
	{
		Con_Printf( "ERROR: HPAK had bogus # of directory entries:  %i\n", directory->nEntries );
		return false;
	}

	const unsigned int directoryBytes = static_cast<unsigned int>( sizeof( hash_pack_entry_t ) * directory->nEntries );
	if ( directoryBytes > fileSize - static_cast<unsigned int>( header.nDirectoryOffset ) - sizeof( directory->nEntries ) )
	{
		Con_Printf( "%s has a truncated HPAK entry table\n", name );
		return false;
	}

	return true;
}

static bool HPAK_ReadDirectory(
	FileHandle_t fp, const char* name, const char* versionError, hash_pack_directory_t* directory )
{
	if ( !HPAK_ReadDirectoryHeader( fp, name, versionError, directory ) )
		return false;

	const int entryBytes = sizeof( hash_pack_entry_t ) * directory->nEntries;
	directory->p_rgEntries = (hash_pack_entry_t*)Mem_Malloc( entryBytes );
	if ( !directory->p_rgEntries )
	{
		Con_Printf( "ERROR: couldn't allocate HPAK directory for %s\n", name );
		directory->nEntries = 0;
		return false;
	}

	if ( !HPAK_Read( fp, directory->p_rgEntries, entryBytes ) )
	{
		Con_Printf( "%s has a truncated HPAK entry table\n", name );
		HPAK_FreeDirectory( directory );
		return false;
	}

	const unsigned int fileSize = FS_Size( fp );
	for ( int i = 0; i < directory->nEntries; ++i )
	{
		hash_pack_entry_t& entry = directory->p_rgEntries[i];
		if ( !memchr( entry.resource.szFileName, '\0', sizeof( entry.resource.szFileName ) )
			 || entry.resource.nDownloadSize < 1 || entry.resource.nDownloadSize > MAX_HASHPAK_LUMP_SIZE
			 || entry.nFileLength != entry.resource.nDownloadSize || entry.nOffset < (int)sizeof( hash_pack_header_t )
			 || static_cast<unsigned int>( entry.nOffset ) > fileSize
			 || static_cast<unsigned int>( entry.nFileLength ) > fileSize - static_cast<unsigned int>( entry.nOffset )
			 || static_cast<unsigned int>( entry.nOffset ) + static_cast<unsigned int>( entry.nFileLength )
					> static_cast<unsigned int>( directory->nDirectoryOffset ) )
		{
			Con_Printf( "%s has an invalid HPAK entry at index %i\n", name, i + 1 );
			HPAK_FreeDirectory( directory );
			return false;
		}
	}

	return true;
}

qboolean HPAK_FindResource( hash_pack_directory_t* pDir, byte* hash, resource_t* pResourceEntry )
{
	int i;

	for ( i = 0; i < pDir->nEntries; i++ )
	{
		if ( !Q_memcmp( hash, pDir->p_rgEntries[i].resource.rgucMD5_hash, MD5_DIGEST_BYTES ) )
		{
			if ( pResourceEntry )
			{
				Q_memset( pResourceEntry, 0, sizeof( *pResourceEntry ) );
				memcpy( pResourceEntry, &pDir->p_rgEntries[i].resource, sizeof( hash_pack_resource_t ) );
			}
			return TRUE;
		}
	}

	return FALSE;
}

void HPAK_AddToQueue( const char* pakname, resource_t* pResource, void* pData, FileHandle_t fpSource )
{
	if ( !pakname || !pResource )
		return;

	if ( pResource->nDownloadSize < 1 || pResource->nDownloadSize > MAX_HASHPAK_LUMP_SIZE )
	{
		Con_Printf( "HPAK_AddToQueue called with bogus lump size:  %i\n", pResource->nDownloadSize );
		return;
	}

	if ( g_hpak_queue_entries >= MAX_HASHPAK_QUEUE_ENTRIES
		 || g_hpak_queue_bytes + pResource->nDownloadSize > MAX_HASHPAK_QUEUE_BYTES )
	{
		Con_Printf( "HPAK queue is full, dropping lump %s\n", pResource->szFileName );
		return;
	}

	hash_pack_queue_t* n = (hash_pack_queue_t*)Mem_Malloc( sizeof( hash_pack_queue_t ) );
	if ( !n )
	{
		Con_Printf( "Unable to allocate %i bytes for hpak queue!\n", (int)sizeof( hash_pack_queue_t ) );
		return;
	}

	Q_memset( n, 0, sizeof( hash_pack_queue_t ) );
	n->pakname = Mem_Strdup( pakname );
	if ( !n->pakname )
	{
		Mem_Free( n );
		Con_Printf( "Unable to allocate hpak queue name!\n" );
		return;
	}

	memcpy( &n->resource, pResource, sizeof( resource_t ) );
	n->datasize = pResource->nDownloadSize;
	n->data = Mem_Malloc( n->datasize );
	if ( !n->data )
	{
		Mem_Free( n->pakname );
		Mem_Free( n );
		Con_Printf( "Unable to allocate %i bytes for hpak queue!\n", n->datasize );
		return;
	}

	if ( pData )
	{
		Q_memcpy( n->data, pData, n->datasize );
	}
	else
	{
		if ( !fpSource || !HPAK_Read( fpSource, n->data, n->datasize ) )
		{
			Mem_Free( n->data );
			Mem_Free( n->pakname );
			Mem_Free( n );
			Con_Printf( "Couldn't read lump data for hpak queue!\n" );
			return;
		}
	}

	n->next = gp_hpak_queue;
	gp_hpak_queue = n;
	g_hpak_queue_entries++;
	g_hpak_queue_bytes += n->datasize;
}

void HPAK_CreatePak( const char* pakname, resource_t* pResource, void* pData, FileHandle_t fpSource )
{
	char name[MAX_PATH];
	byte md5[MD5_DIGEST_BYTES];
	FileHandle_t fp;
	hash_pack_entry_t entry;
	hash_pack_header_t header;

	if ( !pakname || !pResource )
		return;

	if ( ( pData && fpSource ) || ( !pData && !fpSource ) )
	{
		Con_Printf( "HPAK_CreatePak, must specify one of pData or fpSource\n" );
		return;
	}

	if ( pResource->nDownloadSize < 1 || pResource->nDownloadSize > MAX_HASHPAK_LUMP_SIZE )
	{
		Con_Printf( "HPAK_CreatePak called with bogus lump, size:  %i\n", pResource->nDownloadSize );
		return;
	}

	if ( !HPAK_HashLump( pResource, pData, fpSource, md5 ) )
	{
		Con_Printf( "HPAK_CreatePak couldn't read the lump data\n" );
		return;
	}

	if ( Q_memcmp( pResource->rgucMD5_hash, md5, sizeof( md5 ) ) )
	{
		Con_Printf( "HPAK_CreatePak called with bogus lump, md5 mismatch\n" );
		Con_Printf( "Purported:  %s\n", MD5_Print( pResource->rgucMD5_hash ) );
		Con_Printf( "Actual   :  %s\n", MD5_Print( md5 ) );
		Con_Printf( "Ignoring lump addition\n" );
		return;
	}

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );

	Con_Printf( "Creating HPAK %s.\n", name );
	fp = FS_OpenPathID( name, "wb", "GAMECONFIG" );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open new .hpk, check access rights to %s.\n", name );
		return;
	}

	Q_memset( &header, 0, sizeof( header ) );
	Q_strncpy( header.szFileStamp, "HPAK", sizeof( header.szFileStamp ) );
	header.version = HASHPAK_VERSION;
	header.nDirectoryOffset = 0; // Temporary.  We rewrite the structure at the end.

	Q_memset( &entry, 0, sizeof( entry ) );
	memcpy( &entry.resource, pResource, sizeof( hash_pack_resource_t ) );
	entry.nFileLength = pResource->nDownloadSize;

	bool failed = !HPAK_Write( fp, &header, sizeof( header ) );

	entry.nOffset = (int)FS_Tell( fp );
	if ( !failed && !HPAK_WriteLump( fp, pResource, pData, fpSource ) )
		failed = true;

	const int directoryOffset = (int)FS_Tell( fp );
	header.nDirectoryOffset = directoryOffset;

	if ( !failed )
	{
		const int entryCount = 1;
		failed = !HPAK_Write( fp, &entryCount, sizeof( entryCount ) ) || !HPAK_Write( fp, &entry, sizeof( entry ) );
	}

	if ( !failed )
	{
		FS_Seek( fp, 0, FILESYSTEM_SEEK_HEAD );
		failed = !HPAK_Write( fp, &header, sizeof( header ) );
	}

	FS_Close( fp );

	if ( failed )
	{
		Con_Printf( "ERROR: couldn't write HPAK %s, removing the incomplete file.\n", name );
		FS_RemoveFile( name, "GAMECONFIG" );
	}
}

void HPAK_AddLump( qboolean bUseQueue, const char* pakname, resource_t* pResource, void* pData, FileHandle_t fpSource )
{
	FileHandle_t iRead, iWrite;
	char name[MAX_PATH];
	char szTempName[MAX_PATH];
	char szOriginalName[MAX_PATH];
	byte md5[MD5_DIGEST_BYTES];
	hash_pack_directory_t olddirectory = {};
	hash_pack_entry_t* pNewEntry;
	int i, j;

	if ( !pakname )
	{
		Con_Printf( "HPAK_AddLump called with invalid arguments:  no .pak filename\n" );
		return;
	}

	if ( !pResource )
	{
		Con_Printf( "HPAK_AddLump called with invalid arguments:  no lump to add\n" );
		return;
	}

	if ( !pData && !fpSource )
	{
		Con_Printf( "HPAK_AddLump called with invalid arguments:  no file handle\n" );
		return;
	}

	if ( pResource->nDownloadSize < 1024 || pResource->nDownloadSize > MAX_HASHPAK_LUMP_SIZE )
	{
		Con_Printf( "HPAK_AddLump called with bogus lump, size:  %i\n", pResource->nDownloadSize );
		return;
	}

	if ( !HPAK_HashLump( pResource, pData, fpSource, md5 ) )
	{
		Con_Printf( "HPAK_AddLump couldn't read the lump data\n" );
		return;
	}

	byte* hash = pResource->rgucMD5_hash;
	if ( Q_memcmp( hash, md5, sizeof( md5 ) ) )
	{
		Con_Printf( "HPAK_AddLump called with bogus lump, md5 mismatch\n" );
		Con_Printf( "Purported:  %s\n", MD5_Print( hash ) );
		Con_Printf( "Actual   :  %s\n", MD5_Print( md5 ) );
		Con_Printf( "Ignoring lump addition\n" );
		return;
	}

	if ( bUseQueue )
	{
		HPAK_AddToQueue( pakname, pResource, pData, fpSource );
		return;
	}

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );
	COM_FixSlashes( name );

	Q_strncpy( szOriginalName, name, sizeof( szOriginalName ) - 1 );
	szOriginalName[sizeof( szOriginalName ) - 1] = 0;

	iRead = HPAK_OpenRead( name );
	if ( !iRead )
	{
		HPAK_CreatePak( pakname, pResource, pData, fpSource );
		return;
	}

	if ( !HPAK_ReadDirectory( iRead, name, "HPAK_AddLump:  version mismatch\n", &olddirectory ) )
	{
		FS_Close( iRead );
		return;
	}

	COM_StripExtension( name, szTempName );
	COM_DefaultExtension( szTempName, ".hp2" );

	iWrite = FS_OpenPathID( szTempName, "w+b", "GAMECONFIG" );
	if ( !iWrite )
	{
		FS_Close( iRead );
		HPAK_FreeDirectory( &olddirectory );
		Con_Printf( "ERROR: couldn't open %s.\n", szTempName );
		return;
	}

	const unsigned int originalSize = static_cast<unsigned int>( olddirectory.nDirectoryOffset );
	bool failed = false;

	FS_Seek( iRead, 0, FILESYSTEM_SEEK_HEAD );
	FS_Seek( iWrite, 0, FILESYSTEM_SEEK_HEAD );
	if ( originalSize > INT_MAX || !HPAK_Copy( iWrite, iRead, (int)originalSize ) )
		failed = true;

	hash_pack_entry_t* pNewEntries = NULL;
	if ( !failed )
	{
		pNewEntries = (hash_pack_entry_t*)Mem_Malloc( sizeof( hash_pack_entry_t ) * ( olddirectory.nEntries + 1 ) );
		if ( !pNewEntries )
			failed = true;
	}

	if ( !failed )
	{
		Q_memset( pNewEntries, 0, sizeof( hash_pack_entry_t ) * ( olddirectory.nEntries + 1 ) );
		Q_memcpy( pNewEntries, olddirectory.p_rgEntries, sizeof( hash_pack_entry_t ) * olddirectory.nEntries );

		for ( i = 0; i < olddirectory.nEntries; i++ )
		{
			if ( Q_memcmp( hash, olddirectory.p_rgEntries[i].resource.rgucMD5_hash, MD5_DIGEST_BYTES ) < 0 )
				break;
		}

		for ( j = i; j < olddirectory.nEntries; j++ )
			memcpy( &pNewEntries[j + 1], &olddirectory.p_rgEntries[j], sizeof( hash_pack_entry_t ) );

		pNewEntry = &pNewEntries[i];
		Q_memset( pNewEntry, 0, sizeof( hash_pack_entry_t ) );

		memcpy( &pNewEntry->resource, pResource, sizeof( hash_pack_resource_t ) );
		pNewEntry->nOffset = (int)FS_Tell( iWrite );
		pNewEntry->nFileLength = pResource->nDownloadSize;

		if ( !HPAK_WriteLump( iWrite, pResource, pData, fpSource ) )
			failed = true;
	}

	int newDirectoryOffset = (int)FS_Tell( iWrite );
	if ( !failed )
	{
		const int entryCount = olddirectory.nEntries + 1;
		failed = !HPAK_Write( iWrite, &entryCount, sizeof( entryCount ) );
		for ( i = 0; !failed && i < entryCount; i++ )
			failed = !HPAK_Write( iWrite, &pNewEntries[i], sizeof( hash_pack_entry_t ) );
	}

	if ( !failed )
	{
		hash_pack_header_t header = {};
		Q_memset( &header, 0, sizeof( header ) );
		Q_strncpy( header.szFileStamp, "HPAK", sizeof( header.szFileStamp ) );
		header.version = HASHPAK_VERSION;
		header.nDirectoryOffset = newDirectoryOffset;

		FS_Seek( iWrite, 0, FILESYSTEM_SEEK_HEAD );
		failed = !HPAK_Write( iWrite, &header, sizeof( header ) );
	}

	FS_Close( iRead );
	FS_Close( iWrite );

	if ( pNewEntries )
		Mem_Free( pNewEntries );
	HPAK_FreeDirectory( &olddirectory );

	if ( failed || !FS_ReplaceGameConfigFile( szTempName, szOriginalName ) )
	{
		Con_Printf( "ERROR: couldn't add lump to %s.\n", szOriginalName );
		FS_RemoveFile( szTempName, "GAMECONFIG" );
		return;
	}
}

void HPAK_FlushHostQueue()
{
	hash_pack_queue_t* p;

	while ( gp_hpak_queue )
	{
		p = gp_hpak_queue;
		gp_hpak_queue = p->next;

		g_hpak_queue_entries--;
		g_hpak_queue_bytes -= p->datasize;

		HPAK_AddLump( FALSE, p->pakname, &p->resource, p->data, NULL );

		Mem_Free( p->pakname );
		Mem_Free( p->data );
		Mem_Free( p );
	}

	if ( g_hpak_queue_entries < 0 )
		g_hpak_queue_entries = 0;
	if ( g_hpak_queue_bytes < 0 )
		g_hpak_queue_bytes = 0;
}

qboolean HPAK_GetDataPointer( const char* pakname, resource_t* pResource, byte** pbuffer, int* bufsize )
{
	qboolean retval = FALSE;
	FileHandle_t fp;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	hash_pack_queue_t* p;
	char name[MAX_PATH];
	int i;

	if ( pbuffer )
		*pbuffer = NULL;
	if ( bufsize )
		*bufsize = 0;
	if ( !pakname || !*pakname )
		return FALSE;

	for ( p = gp_hpak_queue; p; p = p->next )
	{
		if ( Q_strcasecmp( p->pakname, pakname )
			 || Q_memcmp( p->resource.rgucMD5_hash, pResource->rgucMD5_hash, MD5_DIGEST_BYTES ) )
			continue;
		if ( p->datasize <= 0 || !p->data )
			continue;

		if ( pbuffer )
		{
			byte* pbuf = (byte*)Mem_Malloc( p->datasize );
			if ( !pbuf )
			{
				Con_Printf( "Error allocating %i bytes for hpak!\n", p->datasize );
				return FALSE;
			}
			Q_memcpy( pbuf, p->data, p->datasize );
			*pbuffer = pbuf;
		}

		if ( bufsize )
			*bufsize = p->datasize;

		return TRUE;
	}

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );

	fp = HPAK_OpenRead( name );
	if ( !fp )
		return FALSE;

	if ( !HPAK_ReadDirectory( fp, name, "HPAK_List:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return FALSE;
	}

	for ( i = 0; i < directory.nEntries; i++ )
	{
		entry = &directory.p_rgEntries[i];

		if ( Q_memcmp( entry->resource.rgucMD5_hash, pResource->rgucMD5_hash, MD5_DIGEST_BYTES ) )
			continue;

		if ( !pbuffer )
		{
			retval = TRUE;
			break;
		}

		byte* data = nullptr;
		if ( !HPAK_ReadLump( fp, entry, &data ) )
		{
			Con_Printf( "Couldn't read HPAK entry %s\n", entry->resource.szFileName );
			break;
		}

		*pbuffer = data;
		if ( bufsize )
			*bufsize = entry->nFileLength;
		retval = TRUE;
		break;
	}

	HPAK_FreeDirectory( &directory );
	FS_Close( fp );
	return retval;
}

qboolean HPAK_ResourceForHash( const char* pakname, byte* hash, resource_t* pResourceEntry )
{
	qboolean bFound;
	FileHandle_t fp;
	hash_pack_directory_t directory;
	hash_pack_queue_t* p;
	char name[MAX_PATH];

	for ( p = gp_hpak_queue; p; p = p->next )
	{
		if ( !Q_strcasecmp( p->pakname, pakname ) && !Q_memcmp( p->resource.rgucMD5_hash, hash, MD5_DIGEST_BYTES ) )
		{
			if ( pResourceEntry )
				memcpy( pResourceEntry, &p->resource, sizeof( resource_t ) );
			return TRUE;
		}
	}

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );

	fp = HPAK_OpenRead( name );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open %s.\n", name );
		return FALSE;
	}

	if ( !HPAK_ReadDirectory( fp, name, "HPAK_List:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return FALSE;
	}

	bFound = HPAK_FindResource( &directory, hash, pResourceEntry );

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
	return bFound;
}

void HPAK_CheckSize( const char* pakname )
{
	char name[MAX_PATH];
	float maxsize, actualsize;
	FileHandle_t fp;

	if ( !hpk_maxsize.value || !pakname )
		return;

	if ( hpk_maxsize.value < 0.0f )
	{
		Con_Printf( "hpk_maxsize < 0, setting to 0\n" );
#if defined( _WIN32 ) && !defined( SWDS_DLL )
		Cvar_DirectSet( &hpk_maxsize, "0" );
#else
		Cvar_Set( hpk_maxsize.name, "0" );
#endif
		return;
	}

	snprintf( name, 256, "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );
	COM_FixSlashes( name );

	maxsize = hpk_maxsize.value * 1000000.0f;
	actualsize = 0.0f;

	fp = FS_OpenPathID( name, "rb", "GAMECONFIG" );
	if ( fp )
	{
		actualsize = (float)FS_Size( fp );
		FS_Close( fp );
	}

	if ( actualsize >= maxsize )
	{
		Con_Printf( "Server: Size of %s > %f MB, deleting.\n", name, hpk_maxsize.value );
		Log_Printf( "Server: Size of %s > %f MB, deleting.\n", name, hpk_maxsize.value );
		FS_RemoveFile( name, "GAMECONFIG" );
	}
}

void HPAK_Init()
{
	Cmd_AddCommand( "hpklist", HPAK_List_f );
	Cmd_AddCommand( "hpkremove", HPAK_Remove_f );
	Cmd_AddCommand( "hpkval", HPAK_Validate_f );
	Cmd_AddCommand( "hpkextract", HPAK_Extract_f );

	gp_hpak_queue = NULL;
	g_hpak_queue_entries = 0;
	g_hpak_queue_bytes = 0;
}

qboolean HPAK_ResourceForIndex( const char* pakname, int nIndex, resource_t* pResource )
{
	hash_pack_directory_t directory;
	char name[MAX_PATH];
	FileHandle_t fp;

	if ( cmd_source != src_command )
		return FALSE;

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );

	fp = HPAK_OpenRead( name );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open %s.\n", name );
		return FALSE;
	}

	if ( !HPAK_ReadDirectory( fp, name, "HPAK_List:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return FALSE;
	}

	if ( nIndex < 1 || nIndex > directory.nEntries )
	{
		Con_Printf( "ERROR: HPAK bogus directory entry request:  %i\n", nIndex );
		HPAK_FreeDirectory( &directory );
		FS_Close( fp );
		return FALSE;
	}

	Q_memset( pResource, 0, sizeof( *pResource ) );
	Q_memcpy( pResource, &directory.p_rgEntries[nIndex - 1].resource, sizeof( hash_pack_resource_t ) );

	HPAK_FreeDirectory( &directory );
	FS_Close( fp );
	return TRUE;
}

void HPAK_RemoveLump( const char* pakname, resource_t* pResource )
{
	char name[MAX_PATH];
	char szTempName[MAX_PATH];
	char szOriginalName[MAX_PATH];
	FileHandle_t fp, tmp;
	hash_pack_directory_t olddirectory = {};
	hash_pack_entry_t* newentries;
	int n = 0;
	int i;

	if ( !pakname || !pakname[0] || !pResource )
	{
		Con_Printf( "HPAK_RemoveLump:  Invalid arguments\n" );
		return;
	}

	HPAK_FlushHostQueue();

	snprintf( name, sizeof( name ), "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );

	Q_strncpy( szOriginalName, name, sizeof( szOriginalName ) - 1 );
	szOriginalName[sizeof( szOriginalName ) - 1] = '\0';

	fp = FS_OpenPathID( szOriginalName, "rb", "GAMECONFIG" );
	if ( !fp )
	{
		Con_Printf( "Error:  couldn't open HPAK file %s for removal.\n", name );
		return;
	}

	if ( !HPAK_ReadDirectory( fp, name, "HPAK version mismatch\n", &olddirectory ) )
	{
		FS_Close( fp );
		return;
	}

	if ( !HPAK_FindResource( &olddirectory, pResource->rgucMD5_hash, NULL ) )
	{
		Con_Printf( "ERROR: HPAK doesn't contain specified lump:  %s\n", pResource->szFileName );
		HPAK_FreeDirectory( &olddirectory );
		FS_Close( fp );
		return;
	}

	if ( olddirectory.nEntries == 1 )
	{
		Con_Printf( "Removing final lump from HPAK, deleting HPAK:\n  %s\n", szOriginalName );
		HPAK_FreeDirectory( &olddirectory );
		FS_Close( fp );
		FS_RemoveFile( szOriginalName, "GAMECONFIG" );
		return;
	}

	newentries = (hash_pack_entry_t*)Mem_Malloc( sizeof( hash_pack_entry_t ) * ( olddirectory.nEntries - 1 ) );
	if ( !newentries )
	{
		Con_Printf( "ERROR: couldn't allocate the new HPAK directory\n" );
		HPAK_FreeDirectory( &olddirectory );
		FS_Close( fp );
		return;
	}

	Q_memset( newentries, 0, sizeof( hash_pack_entry_t ) * ( olddirectory.nEntries - 1 ) );

	COM_StripExtension( name, szTempName );
	COM_DefaultExtension( szTempName, ".hp2" );

	tmp = FS_OpenPathID( szTempName, "w+b", "GAMECONFIG" );
	if ( !tmp )
	{
		Con_Printf( "ERROR: couldn't create %s.\n", szTempName );
		Mem_Free( newentries );
		HPAK_FreeDirectory( &olddirectory );
		FS_Close( fp );
		return;
	}

	hash_pack_header_t header = {};
	Q_memset( &header, 0, sizeof( header ) );
	Q_strncpy( header.szFileStamp, "HPAK", sizeof( header.szFileStamp ) );
	header.version = HASHPAK_VERSION;

	bool failed = !HPAK_Write( tmp, &header, sizeof( header ) );

	for ( i = 0; !failed && i < olddirectory.nEntries; i++ )
	{
		hash_pack_entry_t* oldentry = &olddirectory.p_rgEntries[i];

		if ( !Q_memcmp( oldentry->resource.rgucMD5_hash, pResource->rgucMD5_hash, MD5_DIGEST_BYTES ) )
			continue;

		hash_pack_entry_t* newentry = &newentries[n++];
		Q_memcpy( newentry, oldentry, sizeof( hash_pack_entry_t ) );
		newentry->nOffset = (int)FS_Tell( tmp );

		FS_Seek( fp, oldentry->nOffset, FILESYSTEM_SEEK_HEAD );
		if ( !HPAK_Copy( tmp, fp, oldentry->nFileLength ) )
			failed = true;
	}

	header.nDirectoryOffset = (int)FS_Tell( tmp );

	if ( !failed )
	{
		const int entryCount = n;
		failed = !HPAK_Write( tmp, &entryCount, sizeof( entryCount ) );
		for ( i = 0; !failed && i < entryCount; i++ )
			failed = !HPAK_Write( tmp, &newentries[i], sizeof( hash_pack_entry_t ) );
	}

	if ( !failed )
	{
		FS_Seek( tmp, 0, FILESYSTEM_SEEK_HEAD );
		failed = !HPAK_Write( tmp, &header, sizeof( header ) );
	}

	FS_Close( tmp );
	FS_Close( fp );
	Mem_Free( newentries );
	HPAK_FreeDirectory( &olddirectory );

	if ( failed )
	{
		Con_Printf( "ERROR: couldn't remove lump from %s.\n", szOriginalName );
		FS_RemoveFile( szTempName, "GAMECONFIG" );
		return;
	}

	Con_Printf( "Removing %s from HPAK %s.\n", pResource->szFileName, szOriginalName );

	if ( !FS_ReplaceGameConfigFile( szTempName, szOriginalName ) )
	{
		Con_Printf( "ERROR: couldn't replace %s.\n", szOriginalName );
		FS_RemoveFile( szTempName, "GAMECONFIG" );
	}
}

void HPAK_Remove_f()
{
	int nIndex;
	resource_t resource;

	if ( cmd_source != src_command )
		return;

	HPAK_FlushHostQueue();

	if ( Cmd_Argc() != 3 )
	{
		Con_Printf( "Usage:  hpkremove <hpk> <index>\n" );
		return;
	}

	nIndex = Q_atoi( Cmd_Argv( 2 ) );
	if ( !HPAK_ResourceForIndex( Cmd_Argv( 1 ), nIndex, &resource ) )
	{
		Con_Printf( "Could not locate resource %i in %s\n", nIndex, Cmd_Argv( 1 ) );
		return;
	}

	HPAK_RemoveLump( Cmd_Argv( 1 ), &resource );
}

void HPAK_List_f()
{
	int nCurrent;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	char name[MAX_PATH];
	char szFileName[MAX_PATH];
	FileHandle_t fp;

	if ( cmd_source != src_command )
		return;

	HPAK_FlushHostQueue();

	snprintf( name, sizeof( name ), "%s", Cmd_Argv( 1 ) );
	COM_DefaultExtension( name, ".hpk" );

	Con_Printf( "Contents for %s.\n", name );

	fp = HPAK_OpenRead( name );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open %s.\n", name );
		return;
	}

	if ( !HPAK_ReadDirectory( fp, name, "HPAK_List:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return;
	}

	Con_Printf( "# of Entries:  %i\n", directory.nEntries );
	Con_Printf( "# Type Size FileName : MD5 Hash\n" );

	for ( nCurrent = 0; nCurrent < directory.nEntries; nCurrent++ )
	{
		entry = &directory.p_rgEntries[nCurrent];
		COM_FileBase( entry->resource.szFileName, szFileName );

		Con_Printf( "%i: %10s %.2fK %s\n  :  %s\n", nCurrent + 1, HPAK_ResourceTypeName( entry->resource.type ),
			entry->resource.nDownloadSize / 1024.0f, szFileName, MD5_Print( entry->resource.rgucMD5_hash ) );
	}

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
}

void HPAK_Validate_f()
{
	int nCurrent;
	int nDataSize;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	char name[MAX_PATH];
	char szFileName[MAX_PATH];
	FileHandle_t fp;

	if ( cmd_source != src_command )
		return;

	HPAK_FlushHostQueue();

	if ( Cmd_Argc() != 2 )
	{
		Con_Printf( "Usage:  hpkval hpkname\n" );
		return;
	}

	snprintf( name, sizeof( name ), "%s", Cmd_Argv( 1 ) );
	COM_DefaultExtension( name, ".hpk" );

	Con_Printf( "Validating %s.\n", name );

	fp = HPAK_OpenRead( name );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open %s.\n", name );
		return;
	}

	if ( !HPAK_ReadDirectory( fp, name, "hpkval:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return;
	}

	Con_Printf( "# of Entries:  %i\n", directory.nEntries );
	Con_Printf( "# Type Size FileName : MD5 Hash\n" );

	for ( nCurrent = 0; nCurrent < directory.nEntries; nCurrent++ )
	{
		entry = &directory.p_rgEntries[nCurrent];
		COM_FileBase( entry->resource.szFileName, szFileName );

		Con_Printf( "%i: %10s %.2fK %s:  ", nCurrent + 1, HPAK_ResourceTypeName( entry->resource.type ),
			entry->resource.nDownloadSize / 1024.0f, szFileName );

		nDataSize = entry->nFileLength;
		if ( nDataSize < 1 || nDataSize >= MAX_HASHPAK_LUMP_SIZE )
		{
			Con_Printf( "Unable to MD5 hash data, size invalid:  %i\n", nDataSize );
			continue;
		}

		byte* pData = nullptr;
		byte md5[MD5_DIGEST_BYTES];
		if ( !HPAK_ReadLump( fp, entry, &pData, md5 ) )
		{
			Con_Printf( " MISMATCHED\n" );
			Con_Printf( "--------------------\n" );
			Con_Printf( " File  :  %s\n", MD5_Print( entry->resource.rgucMD5_hash ) );
			Con_Printf( " Actual:  %s\n", MD5_Print( md5 ) );
			Con_Printf( "--------------------\n" );
			continue;
		}

		Con_Printf( " OK\n" );
		Mem_Free( pData );
	}

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
}

void HPAK_Extract_f()
{
	int nCurrent;
	int nIndex = -1;
	int nDataSize;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	char name[MAX_PATH];
	char szFileName[MAX_PATH];
	char szFileOut[MAX_PATH];
	FileHandle_t fp, fpOut;

	if ( cmd_source != src_command )
		return;

	HPAK_FlushHostQueue();

	if ( Cmd_Argc() != 3 )
	{
		Con_Printf( "Usage:  hpkextract hpkname [all | single index]\n" );
		return;
	}

	if ( Q_strcasecmp( Cmd_Argv( 2 ), "all" ) )
		nIndex = Q_atoi( Cmd_Argv( 2 ) );

	snprintf( name, sizeof( name ), "%s", Cmd_Argv( 1 ) );
	COM_DefaultExtension( name, ".hpk" );

	if ( nIndex == -1 )
		Con_Printf( "Extracting all lumps from %s.\n", name );
	else
		Con_Printf( "Extracting lump %i from %s\n", nIndex, name );

	fp = HPAK_OpenRead( name );
	if ( !fp )
	{
		Con_Printf( "ERROR: couldn't open %s.\n", name );
		return;
	}

	if ( !HPAK_ReadDirectory( fp, name, "hpkextract:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return;
	}

	Con_Printf( "# of Entries:  %i\n", directory.nEntries );
	Con_Printf( "# Type Size FileName : MD5 Hash\n" );

	for ( nCurrent = 0; nCurrent < directory.nEntries; nCurrent++ )
	{
		if ( nIndex != -1 && nIndex != nCurrent )
			continue;

		entry = &directory.p_rgEntries[nCurrent];
		COM_FileBase( entry->resource.szFileName, szFileName );

		Con_Printf( "Extracting %i: %10s %.2fK %s\n", nCurrent + 1, HPAK_ResourceTypeName( entry->resource.type ),
			entry->resource.nDownloadSize / 1024.0f, szFileName );

		nDataSize = entry->nFileLength;
		if ( nDataSize < 1 || nDataSize >= MAX_HASHPAK_LUMP_SIZE )
		{
			Con_Printf( "Unable to extract data, size invalid:  %i\n", nDataSize );
			continue;
		}

		byte* pData = nullptr;
		if ( !HPAK_ReadLump( fp, entry, &pData ) )
		{
			Con_Printf( "Unable to extract data, MD5 mismatch:  %s\n", szFileName );
			continue;
		}

		snprintf( szFileOut, sizeof( szFileOut ), "hpklmps\\lmp%04i.wad", nCurrent );
		COM_FixSlashes( szFileOut );
		COM_CreatePath( szFileOut );

		fpOut = FS_Open( szFileOut, "wb" );
		if ( fpOut )
		{
			if ( !HPAK_Write( fpOut, pData, nDataSize ) )
				Con_Printf( "Error writing lump file %s\n", szFileOut );
			FS_Close( fpOut );
		}
		else
		{
			Con_Printf( "Error creating lump file %s\n", szFileOut );
		}

		Mem_Free( pData );
	}

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
}

void HPAK_CheckIntegrity( const char* pakname )
{
	char name[MAX_PATH];

	snprintf( name, 256, "%s", pakname );
	COM_DefaultExtension( name, ".hpk" );
	COM_FixSlashes( name );

	HPAK_ValidatePak( name );
}

char* HPAK_GetItem( int item )
{
	static char name[MAX_PATH];
	int i;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	FileHandle_t fp;

	HPAK_FlushHostQueue();

	Q_strcpy( name, "custom" );
	COM_DefaultExtension( name, ".hpk" );

	fp = HPAK_OpenRead( name );
	if ( !fp )
		return (char*)com_empty_string;

	if ( !HPAK_ReadDirectory( fp, name, "HPAK_List:  version mismatch\n", &directory ) )
	{
		FS_Close( fp );
		return (char*)com_empty_string;
	}

	i = directory.nEntries - 1;
	if ( i > item )
		i = item;
	if ( i < 0 )
		i = 0;

	entry = &directory.p_rgEntries[i];
	snprintf( name, sizeof( name ), "!MD5%s", MD5_Print( entry->resource.rgucMD5_hash ) );

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
	return name;
}

void HPAK_ValidatePak( const char* fullpakname )
{
	int i;
	hash_pack_directory_t directory;
	hash_pack_entry_t* entry;
	FileHandle_t fp;

	HPAK_FlushHostQueue();

	fp = FS_Open( fullpakname, "rb" );
	if ( !fp )
		return;

	if ( !HPAK_ReadDirectory( fp, fullpakname, "version mismatch\n", &directory ) )
	{
		Con_Printf( "%s is not a PAK file, deleting\n", fullpakname );
		FS_Close( fp );
		FS_RemoveFile( fullpakname, NULL );
		return;
	}

	for ( i = 0; i < directory.nEntries; i++ )
	{
		entry = &directory.p_rgEntries[i];

		byte* pData = nullptr;
		if ( !HPAK_ReadLump( fp, entry, &pData ) )
		{
			Con_Printf( "Mismatched data in HPAK file %s, deleting\n", fullpakname );
			Con_Printf( "Unable to MD5 hash data lump %i\n", i + 1 );
			HPAK_FreeDirectory( &directory );
			FS_Close( fp );
			FS_RemoveFile( fullpakname, NULL );
			return;
		}

		Mem_Free( pData );
	}

	FS_Close( fp );
	HPAK_FreeDirectory( &directory );
}
