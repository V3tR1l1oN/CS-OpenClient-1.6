#include "ivoicecodec.h"

#include <speex/speex.h>

#include <algorithm>
#include <cstring>

namespace
{
constexpr int kFrameSamples = 160;
constexpr int kFrameBytes[] = { 6, 15, 20, 28, 38 };

class SpeexVoiceCodec final : public IVoiceCodec
{
public:
	SpeexVoiceCodec() { speex_bits_init( &m_bits ); }

	~SpeexVoiceCodec() override
	{
		if ( m_encoder )
			speex_encoder_destroy( m_encoder );
		if ( m_decoder )
			speex_decoder_destroy( m_decoder );
		speex_bits_destroy( &m_bits );
	}

	bool Init( int quality ) override
	{
		const int index = quality >= 1 && quality <= 5 ? quality - 1 : 0;
		m_frameBytes = kFrameBytes[index];
		m_encoder = speex_encoder_init( &speex_nb_mode );
		m_decoder = speex_decoder_init( &speex_nb_mode );
		if ( !m_encoder || !m_decoder )
			return false;

		int speexQuality = index * 2;
		return speex_encoder_ctl( m_encoder, SPEEX_SET_QUALITY, &speexQuality ) == 0;
	}

	void Release() override { delete this; }

	int Compress( const char* pcm, int samples, char* compressed, int capacity, bool final ) override
	{
		int written = 0;
		while ( capacity - written >= m_frameBytes && ( samples > 0 || ( final && m_pendingSamples > 0 ) ) )
		{
			const int copy = std::min( samples, kFrameSamples - m_pendingSamples );
			if ( copy > 0 )
			{
				const size_t bytes = static_cast<size_t>( copy ) * sizeof( short );
				std::memcpy( m_pending + m_pendingSamples, pcm, bytes );
				pcm += bytes;
				samples -= copy;
				m_pendingSamples += copy;
			}
			if ( m_pendingSamples < kFrameSamples )
			{
				if ( !final )
					break;
				std::fill( m_pending + m_pendingSamples, m_pending + kFrameSamples, short{} );
			}

			m_pendingSamples = 0;
			speex_bits_reset( &m_bits );
			if ( speex_encode_int( m_encoder, m_pending, &m_bits ) < 0 ||
				speex_bits_write( &m_bits, compressed + written, m_frameBytes ) != m_frameBytes )
				break;
			written += m_frameBytes;
		}
		return written;
	}

	int Decompress( const char* compressed, int bytes, char* pcm, int capacity ) override
	{
		if ( bytes <= 0 || bytes % m_frameBytes != 0 )
			return 0;

		constexpr int pcmFrameBytes = kFrameSamples * sizeof( short );
		int written = 0;
		for ( int offset = 0; offset < bytes && capacity - written >= pcmFrameBytes; offset += m_frameBytes )
		{
			short frame[kFrameSamples];
			speex_bits_read_from( &m_bits, compressed + offset, m_frameBytes );
			if ( speex_decode_int( m_decoder, &m_bits, frame ) != 0 )
				break;
			std::memcpy( pcm + written, frame, pcmFrameBytes );
			written += pcmFrameBytes;
		}
		return written / static_cast<int>( sizeof( short ) );
	}

	bool ResetState() override
	{
		m_pendingSamples = 0;
		const int encoder = speex_encoder_ctl( m_encoder, SPEEX_RESET_STATE, nullptr );
		const int decoder = speex_decoder_ctl( m_decoder, SPEEX_RESET_STATE, nullptr );
		return encoder == 0 && decoder == 0;
	}

private:
	SpeexBits m_bits{};
	void* m_encoder = nullptr;
	void* m_decoder = nullptr;
	int m_frameBytes = 0;
	int m_pendingSamples = 0;
	short m_pending[kFrameSamples];
};
}

void* CreateBuiltinSpeexCodec( const char*, int* )
{
	return new SpeexVoiceCodec;
}
