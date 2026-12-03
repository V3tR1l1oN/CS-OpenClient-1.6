// snd_mem.c: sound caching
#include "sound.h"
#include "client.h"
#include "common.h"
#include "conprint.h"
#include "cvar.h"
#include "sys.h"
#include "zone.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>

#define CHAR_STREAM		'*'		// as one of 1st 2 chars in name, indicates streaming wav data
#define CHAR_USERVOX	'?'		// as one of 1st 2 chars in name, indicates user realtime voice data

extern cvar_t loadas8bit;
extern cvar_t fs_precache_timings;

sfxcache_t* VoiceSE_GetSFXCache( sfx_t* sound );
qboolean GetWavinfo( char* name, byte* wav, int length, wavinfo_t* info );
void ResampleSfx( sfx_t* sound, int inputRate, int inputWidth, byte* data, int dataBytes );

static int S_WavCacheRate( int inputRate )
{
	if ( !shm || shm->speed <= 0 )
		return inputRate;
	// Keep higher-bandwidth effects in the device-rate mix, even when
	// the user changes the quality mode while a sound is playing.
	return inputRate > shm->speed ? shm->speed * 2 : shm->speed;
}

byte* iff_data;
byte* iff_end;
byte* last_chunk;
/*
===============================================================================

WAV loading

===============================================================================
*/


byte* data_p;
int iff_chunk_len;

int GetLittleLong()
{
	int val;

	val = data_p[0];
	val += data_p[1] << 8;
	val += data_p[2] << 16;
	val += data_p[3] << 24;
	data_p += 4;
	return val;
}

short GetLittleShort()
{
	short val;

	val = (short)( data_p[0] + ( data_p[1] << 8 ) );
	data_p += 2;
	return val;
}

void FindNextChunk( char* name )
{
	while ( last_chunk < iff_end )
	{
		data_p = last_chunk + 4;
		iff_chunk_len = GetLittleLong();
		if ( iff_chunk_len < 0 )
			break;

		if ( !_stricmp( name, "LIST" ) && data_p + iff_chunk_len > iff_end )
			break;
		if ( iff_chunk_len > 100 * 1024 * 1024 )
			break;

//		if (iff_chunk_len > 1024*1024)
//			Sys_Error ("FindNextChunk: %i length is past the 1 meg sanity limit", iff_chunk_len);
		data_p -= 8;
		last_chunk = data_p + 8 + ( ( iff_chunk_len + 1 ) & ~1 );
		if ( !Q_strncmp( (char*)data_p, name, 4 ) )
			return;
	}

	// didn't find the chunk
	data_p = NULL;
}

void FindChunk( char* name )
{
	last_chunk = iff_data;
	FindNextChunk( name );
}

sfxcache_t* S_LoadStreamSound( sfx_t* s, channel_t* ch )
{
	char namebuffer[256];
	char wavname[SOUND_NAME_BYTES];
	byte* data;
	wavinfo_t info;
	sfxcache_t* sc;
	wavstream_t* stream;
	qboolean ffirstload;
	int cbread;

	if ( cl.fPrecaching )
		return NULL;

	Q_strncpy( wavname, s->name + 1, sizeof( wavname ) - 1 );
	wavname[sizeof( wavname ) - 1] = 0;

	// see if still in memory
	sc = (sfxcache_t*)Cache_Check( &s->cache );
	stream = &wavstreams[ch - channels];
	if ( sc && stream->hFile )
		return sc;

	// load it in
	Q_strcpy( namebuffer, "sound" );
	if ( wavname[0] != '/' )
		strncat( namebuffer, "/", sizeof( namebuffer ) - strlen( namebuffer ) - 1 );
	strncat( namebuffer, wavname, sizeof( namebuffer ) - strlen( namebuffer ) - 1 );

	ffirstload = stream->hFile == NULL;

	data = COM_LoadFileLimit( namebuffer, stream->lastposloaded, 0x8000, &cbread, &stream->hFile );
	if ( !data )
	{
		Con_DPrintf( "S_LoadStreamSound: Couldn't load %s\n", namebuffer );
		return NULL;
	}

	if ( ffirstload )
	{
		if ( !GetWavinfo( s->name, data, cbread, &info ) )
		{
			Con_DPrintf( "Failed loading %s\n", wavname );
			return NULL;
		}

		if ( info.channels != 1 )
		{
			Con_DPrintf( "%s is a stereo sample\n", wavname );
			return NULL;
		}

		if ( info.width != 1 )
		{
			Con_DPrintf( "%s is a 16 bit sample\n", wavname );
			return NULL;
		}

		if ( shm && info.rate != shm->speed )
		{
			Con_DPrintf( "%s ignored, not stored at playback sample rate!\n", wavname );
			return NULL;
		}

		stream->csamplesinmem = cbread - info.dataofs;
	}
	else
	{
		info = stream->info;
		stream->csamplesinmem = cbread;
	}

	if ( stream->csamplesinmem > info.samples - stream->csamplesplayed )
		stream->csamplesinmem = info.samples - stream->csamplesplayed;
	stream->info = info;

	if ( !sc )
	{
		sc = (sfxcache_t*)Cache_Alloc( &s->cache, ( cbread < 0x8000 ? cbread : 0x8000 ) + sizeof( sfxcache_t ), wavname );
		if ( !sc )
			return NULL;
	}

	sc->length = stream->csamplesinmem;
	sc->loopstart = info.loopstart;
	sc->speed = info.rate;
	sc->width = info.width;
	sc->stereo = info.channels;

	if ( ffirstload )
		ResampleSfx( s, info.rate, info.width, data + info.dataofs, cbread - info.dataofs );
	else
		ResampleSfx( s, info.rate, info.width, data, cbread );

	return sc;
}

#if defined( _MSC_VER )
#pragma warning( push )
#pragma warning( disable : 4701 )
#endif
/*
==============
S_LoadSound
==============
*/
sfxcache_t* S_LoadSound( sfx_t* s, channel_t* ch )
{
	char namebuffer[256];
	byte stackbuf[1 * 1024]; // avoid dirtying the cache heap
	byte* data;
	wavinfo_t info;
	int len;
	sfxcache_t* sc;
	FileHandle_t hFile;
	double start;

	if ( s->name[0] == CHAR_STREAM )
		return S_LoadStreamSound( s, ch );

	if ( s->name[0] == CHAR_USERVOX )
		return VoiceSE_GetSFXCache( s );

	// see if still in memory
	sc = (sfxcache_t*)Cache_Check( &s->cache );
	if ( sc )
		return sc;

	if ( fs_precache_timings.value )
		start = Sys_FloatTime();

	// load it in
	Q_strcpy( namebuffer, "sound" );
	if ( s->name[0] != '/' )
		strncat( namebuffer, "/", sizeof( namebuffer ) - 1 - strlen( namebuffer ) );
	strncat( namebuffer, s->name, sizeof( namebuffer ) - 1 - strlen( namebuffer ) );

	data = NULL;
	hFile = FS_Open( namebuffer, "rb" );
	if ( hFile )
	{
		data = (byte*)FS_GetReadBuffer( hFile, &len );
		if ( !data )
		{
			len = FS_Size( hFile );
			data = (byte*)Hunk_TempAlloc( len + 1 );
			FS_Read( data, len, 1, hFile );
			FS_Close( hFile );
			hFile = NULL;
		}
	}

	if ( !data )
	{
		namebuffer[0] = 0;
		if ( s->name[0] != '/' )
			strncat( namebuffer, "/", sizeof( namebuffer ) - 1 - strlen( namebuffer ) );
		strncat( namebuffer, s->name, sizeof( namebuffer ) - 1 - strlen( namebuffer ) );
		namebuffer[sizeof( namebuffer ) - 1] = 0;

//	Con_Printf ("loading %s\n",namebuffer);

		data = COM_LoadStackFile( namebuffer, stackbuf, sizeof( stackbuf ), &len );
		if ( !data )
		{
			Con_DPrintf( "S_LoadSound: Couldn't load %s\n", namebuffer );
			return NULL;
		}
	}

	const auto releaseReadBuffer = [&]()
	{
		if ( hFile )
		{
			FS_ReleaseReadBuffer( hFile, data );
			FS_Close( hFile );
		}
	};
	if ( !GetWavinfo( s->name, data, len, &info ) )
	{
		Con_DPrintf( "Failed loading %s\n", s->name );
		releaseReadBuffer();
		return NULL;
	}

	if ( info.channels != 1 )
	{
		Con_DPrintf( "%s is a stereo sample\n", s->name );
		releaseReadBuffer();
		return NULL;
	}

	if ( info.rate <= 0 || info.dataofs < 0 || info.dataofs >= len || info.samples <= 0 ||
		( info.width != 1 && info.width != 2 ) || info.samples > ( len - info.dataofs ) / info.width )
	{
		Con_DPrintf( "Invalid WAV sample data: %s\n", s->name );
		releaseReadBuffer();
		return NULL;
	}

	const auto samples = static_cast<std::int64_t>( info.samples ) * S_WavCacheRate( info.rate ) / info.rate;
	if ( samples <= 0 || samples > ( INT_MAX - static_cast<int>( sizeof( sfxcache_t ) ) ) / info.width )
	{
		Con_DPrintf( "Invalid WAV output length: %s\n", s->name );
		releaseReadBuffer();
		return NULL;
	}

	sc = (sfxcache_t*)Cache_Alloc( &s->cache, static_cast<int>( samples * info.width ) + sizeof( sfxcache_t ), s->name );
	if ( !sc )
	{
		releaseReadBuffer();
		return NULL;
	}

	sc->length = info.samples;
	sc->loopstart = info.loopstart;
	sc->speed = info.rate;
	sc->width = info.width;
	sc->stereo = info.channels;

	ResampleSfx( s, sc->speed, sc->width, data + info.dataofs, len - info.dataofs );

	releaseReadBuffer();

	if ( fs_precache_timings.value )
	{
		float elapsed = (float)( Sys_FloatTime() - start );
		Con_DPrintf( "fs_precache_timings: loaded sound %s in time %.3f sec\n", namebuffer, elapsed );
	}

	return sc;
}
#if defined( _MSC_VER )
#pragma warning( pop )
#endif

/*
============
GetWavinfo
============
*/
qboolean GetWavinfo( char* name, byte* wav, int wavlength, wavinfo_t* info )
{
	int samples;

	if ( !wav || !info )
		return FALSE;

	Q_memset( info, 0, sizeof( *info ) );

	iff_data = wav;
	iff_end = wav + wavlength;

	// find "RIFF" chunk
	FindChunk( "RIFF" );
	if ( !data_p || Q_strncmp( (char*)( data_p + 8 ), "WAVE", 4 ) )
	{
		Con_Printf( "Missing RIFF/WAVE chunks\n" );
		return FALSE;
	}

	// get "fmt " chunk
	iff_data = data_p + 12;
// DumpChunks ();

	FindChunk( "fmt " );
	if ( !data_p )
	{
		Con_Printf( "Missing fmt chunk\n" );
		return FALSE;
	}

	data_p += 8;
	if ( GetLittleShort() != 1 )
	{
		Con_Printf( "Microsoft PCM format only\n" );
		return FALSE;
	}

	info->channels = GetLittleShort();
	info->rate = GetLittleLong();
	data_p += 4 + 2;
	info->width = GetLittleShort() / 8;
	if ( !info->width )
	{
		Con_Printf( "Invalid sample width\n" );
		return FALSE;
	}

	// get cue chunk
	FindChunk( "cue " );
	if ( data_p )
	{
		data_p += 32;
		info->loopstart = GetLittleLong();
//		Con_Printf("loopstart=%d\n", sfx->loopstart);

		// if the next chunk is a LIST chunk, look for a cue length marker
		FindNextChunk( "LIST" );
		if ( data_p && !Q_strncmp( (char*)( data_p + 28 ), "mark", 4 ) )
		{
			// this is not a proper parse, but it works with cooledit...
			data_p += 24;
			info->samples = info->loopstart + GetLittleLong(); // samples in loop
		}
	}
	else
		info->loopstart = -1;

	// find data chunk
	FindChunk( "data" );
	if ( !data_p )
	{
		Con_Printf( "Missing data chunk\n" );
		return FALSE;
	}

	data_p += 4;
	samples = GetLittleLong() / info->width;

	if ( info->samples )
	{
		if ( samples < info->samples )
			Sys_Error( "Sound %s has a bad loop length", name );
	}
	else
		info->samples = samples;

	info->dataofs = (int)( data_p - wav );

	if ( info->channels < 0 || info->rate < 0 || info->width < 0 || info->samples < 0 )
	{
		Con_Printf( "Invalid wav info: %s\n", name );
		return FALSE;
	}

	return TRUE;
}

/*
================
ResampleSfx
================
*/
void ResampleSfx( sfx_t* sfx, int inrate, int inwidth, byte* data, int datasize )
{
	auto* sc = static_cast<sfxcache_t*>( Cache_Check( &sfx->cache ) );
	if ( !sc || inrate <= 0 || ( inwidth != 1 && inwidth != 2 ) || datasize < inwidth )
		return;

	const int sourceCount = (std::min)( sc->length, datasize / inwidth );
	const int outRate = S_WavCacheRate( inrate );
	const int outCount = static_cast<int>( static_cast<std::int64_t>( sourceCount ) * outRate / inrate );
	sc->length = outCount;
	if ( sc->loopstart >= 0 )
		sc->loopstart = static_cast<int>( static_cast<std::int64_t>( sc->loopstart ) * outRate / inrate );
	if ( sc->loopstart >= sc->length )
		sc->loopstart = -1;
	sc->speed = outRate;
	sc->width = loadas8bit.value ? 1 : inwidth;
	sc->stereo = 0;

	const auto readSample = [&]( int index ) -> int
	{
		return inwidth == 2 ? LittleShort( reinterpret_cast<const short*>( data )[index] )
			: ( static_cast<int>( data[index] ) - 128 ) * 256;
	};
	if ( inrate == outRate )
	{
		if ( sc->width == 2 )
		{
			auto* output = reinterpret_cast<short*>( sc->data );
			for ( int i = 0; i < outCount; ++i )
				output[i] = static_cast<short>( readSample( i ) );
		}
		else
		{
			for ( int i = 0; i < outCount; ++i )
				sc->data[i] = static_cast<byte>( readSample( i ) >> 8 );
		}
		return;
	}

	std::int64_t position = 0;
	for ( int i = 0; i < outCount; ++i, position += inrate )
	{
		const int index = static_cast<int>( position / outRate );
		int sample = readSample( index );
		if ( inrate > outRate )
		{
			// Average the covered source samples before downsampling to limit aliasing.
			const auto end = position + inrate;
			std::int64_t cursor = position;
			std::int64_t sum = 0;
			for ( int source = index; cursor < end; ++source )
			{
				const auto next = (std::min)( end, static_cast<std::int64_t>( source + 1 ) * outRate );
				sum += ( next - cursor ) * readSample( source );
				cursor = next;
			}
			sample = static_cast<int>( sum / inrate );
		}
		else if ( inrate < outRate && index + 1 < sourceCount )
		{
			const auto fraction = position % outRate;
			sample += static_cast<int>( ( readSample( index + 1 ) - sample ) * fraction / outRate );
		}

		if ( sc->width == 2 )
			( (short*)sc->data )[i] = (short)sample;
		else
			sc->data[i] = (byte)( sample >> 8 );
	}
}

void DumpChunks()
{
	char str[5];

	str[4] = 0;
	data_p = iff_data;
	do
	{
		Q_memcpy( str, data_p, 4 );
		data_p += 4;
		iff_chunk_len = GetLittleLong();
		Con_Printf( "0x%x : %s (%d)\n", (uintptr_t)( data_p - 4 ), str, iff_chunk_len );
		data_p += (int)( ( (unsigned int)iff_chunk_len + 1 ) & ~1u );
	} while ( data_p < iff_end );
}
