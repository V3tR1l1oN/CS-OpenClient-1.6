#include <SDL.h>
#include <mpg123.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>

struct MilesStream
{
	SDL_mutex* mutex;
	mpg123_handle* decoder;
	SDL_AudioDeviceID device;
	SDL_AudioSpec format;
	int playbackRate;
	int userData;
	int loopCount;
	int loopsRemaining;
	float volume;
	float pan;
	bool started;
	bool paused;
};

static int digitalDriver;

static void ApplyVolumePan( MilesStream* stream, Uint8* buffer, int length )
{
	if ( stream->format.channels < 1 || stream->format.channels > 2 )
		return;

	float leftGain = stream->volume;
	float rightGain = stream->volume;
	if ( stream->format.channels == 2 )
	{
		leftGain *= std::min( stream->pan * 2.0f, 1.0f );
		rightGain *= std::min( ( 1.0f - stream->pan ) * 2.0f, 1.0f );
	}

	Sint16* samples = reinterpret_cast<Sint16*>( buffer );
	int sampleCount = length / static_cast<int>( sizeof( Sint16 ) );
	for ( int i = 0; i < sampleCount; i += stream->format.channels )
	{
		samples[i] = static_cast<Sint16>( samples[i] * leftGain );
		if ( stream->format.channels == 2 )
			samples[i + 1] = static_cast<Sint16>( samples[i + 1] * rightGain );
	}
}

static void SDLCALL StreamAudioCallback( void* userdata, Uint8* buffer, int length )
{
	MilesStream* stream = static_cast<MilesStream*>( userdata );
	memset( buffer, 0, length );

	SDL_LockMutex( stream->mutex );
	if ( stream->started && !stream->paused && stream->decoder )
	{
		int offset = 0;
		bool restarted = false;
		while ( offset < length )
		{
			size_t decoded = 0;
			int result = mpg123_read( stream->decoder, buffer + offset,
				static_cast<size_t>( length - offset ), &decoded );
			if ( result == MPG123_NEW_FORMAT )
				continue;
			if ( result != MPG123_OK || decoded == 0 )
			{
				bool restart = !restarted && ( stream->loopCount == 0 || stream->loopsRemaining > 0 );
				if ( restart && mpg123_seek( stream->decoder, 0, SEEK_SET ) >= 0 )
				{
					restarted = true;
					if ( stream->loopsRemaining > 0 )
						stream->loopsRemaining--;
					continue;
				}

				stream->started = false;
				break;
			}
			offset += static_cast<int>( decoded );
		}
		ApplyVolumePan( stream, buffer, offset );
	}
	SDL_UnlockMutex( stream->mutex );
}

extern "C"
{
	__declspec( dllexport ) int __stdcall AIL_startup()
	{
		return SDL_InitSubSystem( SDL_INIT_AUDIO ) == 0 ? 1 : 0;
	}

	__declspec( dllexport ) void __stdcall AIL_shutdown()
	{
		SDL_QuitSubSystem( SDL_INIT_AUDIO );
	}

	__declspec( dllexport ) char* __stdcall AIL_set_redist_directory( const char* directory )
	{
		return const_cast<char*>( directory );
	}

	__declspec( dllexport ) void __stdcall AIL_close_digital_driver( void* )
	{
	}

	__declspec( dllexport ) void* __stdcall AIL_open_digital_driver(
		unsigned int, int, int, unsigned int )
	{
		if ( SDL_WasInit( SDL_INIT_AUDIO ) == 0 && SDL_InitSubSystem( SDL_INIT_AUDIO ) != 0 )
			return nullptr;
		return &digitalDriver;
	}

	__declspec( dllexport ) void* __stdcall AIL_open_stream(
		void*, const char* filename, int )
	{
		if ( !filename )
			return nullptr;

		mpg123_handle* decoder = mpg123_new( nullptr, nullptr );
		if ( !decoder )
			return nullptr;
		if ( mpg123_open( decoder, filename ) != MPG123_OK )
		{
			mpg123_delete( decoder );
			return nullptr;
		}

		long rate = 0;
		int channels = 0;
		int encoding = 0;
		if ( mpg123_getformat( decoder, &rate, &channels, &encoding ) != MPG123_OK ||
			rate <= 0 || channels <= 0 || channels > 2 )
		{
			mpg123_close( decoder );
			mpg123_delete( decoder );
			return nullptr;
		}

		mpg123_format_none( decoder );
		if ( mpg123_format( decoder, rate, channels, MPG123_ENC_SIGNED_16 ) != MPG123_OK )
		{
			mpg123_close( decoder );
			mpg123_delete( decoder );
			return nullptr;
		}

		MilesStream* stream = new ( std::nothrow ) MilesStream();
		if ( !stream )
		{
			mpg123_close( decoder );
			mpg123_delete( decoder );
			return nullptr;
		}
		stream->mutex = SDL_CreateMutex();
		stream->decoder = decoder;
		stream->playbackRate = static_cast<int>( rate );
		stream->userData = 0;
		stream->loopCount = 1;
		stream->loopsRemaining = 0;
		stream->volume = 1.0f;
		stream->pan = 0.5f;
		stream->started = false;
		stream->paused = false;
		if ( !stream->mutex )
		{
			delete stream;
			mpg123_close( decoder );
			mpg123_delete( decoder );
			return nullptr;
		}

		SDL_AudioSpec desired = {};
		desired.freq = static_cast<int>( rate );
		desired.format = AUDIO_S16LSB;
		desired.channels = static_cast<Uint8>( channels );
		desired.samples = 4096;
		desired.callback = StreamAudioCallback;
		desired.userdata = stream;
		stream->device = SDL_OpenAudioDevice(
			nullptr, 0, &desired, &stream->format, SDL_AUDIO_ALLOW_SAMPLES_CHANGE );
		if ( stream->device == 0 )
		{
			SDL_DestroyMutex( stream->mutex );
			delete stream;
			mpg123_close( decoder );
			mpg123_delete( decoder );
			return nullptr;
		}
		return stream;
	}

	__declspec( dllexport ) void __stdcall AIL_close_stream( void* handle )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return;

		SDL_PauseAudioDevice( stream->device, 1 );
		SDL_LockAudioDevice( stream->device );
		SDL_LockMutex( stream->mutex );
		mpg123_close( stream->decoder );
		mpg123_delete( stream->decoder );
		stream->decoder = nullptr;
		SDL_UnlockMutex( stream->mutex );
		SDL_UnlockAudioDevice( stream->device );
		SDL_CloseAudioDevice( stream->device );
		SDL_DestroyMutex( stream->mutex );
		delete stream;
	}

	__declspec( dllexport ) void __stdcall AIL_start_stream( void* handle )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return;
		SDL_LockMutex( stream->mutex );
		stream->started = true;
		stream->paused = false;
		SDL_UnlockMutex( stream->mutex );
		SDL_PauseAudioDevice( stream->device, 0 );
	}

	__declspec( dllexport ) void __stdcall AIL_pause_stream( void* handle, int onOff )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return;
		SDL_LockMutex( stream->mutex );
		stream->paused = onOff != 0;
		SDL_UnlockMutex( stream->mutex );
		SDL_PauseAudioDevice( stream->device, stream->paused ? 1 : 0 );
	}

	__declspec( dllexport ) int __stdcall AIL_stream_status( void* handle )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return 0;
		SDL_LockMutex( stream->mutex );
		bool playing = stream->started && !stream->paused;
		SDL_UnlockMutex( stream->mutex );
		return playing ? 4 : 0;
	}

	__declspec( dllexport ) void __stdcall AIL_set_stream_loop_count( void* handle, int count )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return;
		SDL_LockMutex( stream->mutex );
		stream->loopCount = count;
		stream->loopsRemaining = count > 0 ? count - 1 : 0;
		SDL_UnlockMutex( stream->mutex );
	}

	__declspec( dllexport ) void __stdcall AIL_set_stream_user_data(
		void* handle, unsigned int index, int value )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( stream && index == 0 )
			stream->userData = value;
	}

	__declspec( dllexport ) void* __stdcall AIL_stream_sample_handle( void* handle )
	{
		return handle;
	}

	__declspec( dllexport ) int __stdcall AIL_sample_playback_rate( void* handle )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		return stream ? stream->playbackRate : 0;
	}

	__declspec( dllexport ) void __stdcall AIL_set_sample_volume_pan(
		void* handle, float volume, float pan )
	{
		MilesStream* stream = static_cast<MilesStream*>( handle );
		if ( !stream )
			return;
		SDL_LockMutex( stream->mutex );
		stream->volume = std::max( 0.0f, std::min( volume, 1.0f ) );
		stream->pan = std::max( 0.0f, std::min( pan, 1.0f ) );
		SDL_UnlockMutex( stream->mutex );
	}

	__declspec( dllexport ) int __stdcall AIL_set_preference( unsigned int, int )
	{
		return 1;
	}
}
