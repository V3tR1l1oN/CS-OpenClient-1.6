// Steam voice codec for the offline (non-Steam) backend.
//
// Modern CS 1.6 servers send svc_voiceinit with an empty codec name: voice is
// carried as Steam voice data and normally decoded by SteamUser()->DecompressVoice().
// The offline shim has no voice implementation, so without this codec nobody is
// audible and the local microphone is never sent. The format is a thin wrapper
// around Opus packets:
//
//   u64  steam id
//   repeated { u8 type, u16 value/length, [value bytes] }
//        type 11 - sample rate
//        type  0 - silence samples
//        type  6 - opus payload
//   u32  crc32 of everything before it
//
// The opus payload itself contains (u16 length, u16 sequence, length bytes)
// frames; 0xffff length resets the decoder.

#include "ivoicecodec.h"

#include <opus/opus.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
constexpr int kOutputRate = 11025;   // rate the GoldSrc mixer expects
constexpr int kSteamRate = 24000;    // rate used in Steam voice packets
constexpr int kOpusFrameSamples = 480; // 20 ms at 24 kHz
constexpr int kMaxFrameSamples = 960;
constexpr int kMaxPcmSamples = 16384;
constexpr int kMaxPacketBytes = 2048;

uint32_t SteamCrc32( const unsigned char* data, size_t bytes )
{
	uint32_t crc = 0xFFFFFFFFu;
	for ( size_t i = 0; i < bytes; ++i )
	{
		crc ^= data[i];
		for ( int bit = 0; bit < 8; ++bit )
			crc = ( crc >> 1 ) ^ ( 0xEDB88320u & ( 0u - ( crc & 1u ) ) );
	}
	return ~crc;
}

class SteamVoiceCodec final : public IVoiceCodec
{
public:
	~SteamVoiceCodec() override
	{
		if ( m_decoder )
			opus_decoder_destroy( m_decoder );
		if ( m_encoder )
			opus_encoder_destroy( m_encoder );
	}

	bool Init( int quality ) override
	{
		int error = 0;
		m_encoder = opus_encoder_create( kSteamRate, 1, OPUS_APPLICATION_VOIP, &error );
		if ( error != OPUS_OK )
			m_encoder = nullptr;
		if ( m_encoder )
		{
			const int bitrate = 16000 + (std::min)( 5, (std::max)( 0, quality ) ) * 4000;
			opus_encoder_ctl( m_encoder, OPUS_SET_BITRATE( bitrate ) );
			opus_encoder_ctl( m_encoder, OPUS_SET_VBR( 1 ) );
			opus_encoder_ctl( m_encoder, OPUS_SET_COMPLEXITY( 4 ) );
		}
		// The decoder sample rate comes from the first incoming voice packet.
		return true;
	}

	void Release() override { delete this; }

	int Compress( const char* uncompressed, int samples, char* compressed, int maxCompressedBytes,
		bool final ) override
	{
		if ( !m_encoder || samples <= 0 || maxCompressedBytes < 16 )
			return 0;

		const short* src = reinterpret_cast<const short*>( uncompressed );
		UpsampleInput( src, samples );
		if ( final && !m_pending.empty() )
		{
			m_pending.resize( ( ( m_pending.size() + kOpusFrameSamples - 1 ) / kOpusFrameSamples ) * kOpusFrameSamples, 0 );
		}

		unsigned char payload[kMaxPacketBytes];
		int payloadBytes = 0;
		while ( m_pending.size() >= static_cast<size_t>( kOpusFrameSamples )
			&& payloadBytes + 4 + 512 < static_cast<int>( sizeof( payload ) ) )
		{
			unsigned char frame[512];
			const int frameBytes = opus_encode( m_encoder, m_pending.data(), kOpusFrameSamples, frame, sizeof( frame ) );
			if ( frameBytes <= 0 )
				break;

			payload[payloadBytes++] = static_cast<unsigned char>( frameBytes & 0xFF );
			payload[payloadBytes++] = static_cast<unsigned char>( ( frameBytes >> 8 ) & 0xFF );
			payload[payloadBytes++] = static_cast<unsigned char>( m_outSeq & 0xFF );
			payload[payloadBytes++] = static_cast<unsigned char>( ( m_outSeq >> 8 ) & 0xFF );
			++m_outSeq;
			std::memcpy( payload + payloadBytes, frame, static_cast<size_t>( frameBytes ) );
			payloadBytes += frameBytes;

			m_pending.erase( m_pending.begin(), m_pending.begin() + kOpusFrameSamples );
		}
		if ( payloadBytes == 0 )
			return 0;

		unsigned char packet[kMaxPacketBytes];
		int bytes = 0;
		// Offline identity has no SteamID to put here; Steam clients treat it as
		// informational. Eight zero bytes keep the packet layout valid.
		std::memset( packet, 0, 8 );
		bytes = 8;
		packet[bytes++] = 11; // sample rate
		packet[bytes++] = static_cast<unsigned char>( kSteamRate & 0xFF );
		packet[bytes++] = static_cast<unsigned char>( ( kSteamRate >> 8 ) & 0xFF );
		packet[bytes++] = 6; // opus payload
		packet[bytes++] = static_cast<unsigned char>( payloadBytes & 0xFF );
		packet[bytes++] = static_cast<unsigned char>( ( payloadBytes >> 8 ) & 0xFF );
		std::memcpy( packet + bytes, payload, static_cast<size_t>( payloadBytes ) );
		bytes += payloadBytes;

		const uint32_t crc = SteamCrc32( packet, static_cast<size_t>( bytes ) );
		packet[bytes++] = static_cast<unsigned char>( crc & 0xFF );
		packet[bytes++] = static_cast<unsigned char>( ( crc >> 8 ) & 0xFF );
		packet[bytes++] = static_cast<unsigned char>( ( crc >> 16 ) & 0xFF );
		packet[bytes++] = static_cast<unsigned char>( ( crc >> 24 ) & 0xFF );

		if ( bytes > maxCompressedBytes )
			return 0;
		std::memcpy( compressed, packet, static_cast<size_t>( bytes ) );
		return bytes;
	}

	int Decompress( const char* compressed, int compressedBytes, char* uncompressed, int maxUncompressedBytes ) override
	{
		if ( compressedBytes < 4 || maxUncompressedBytes < 2 )
			return 0;

		const unsigned char* data = reinterpret_cast<const unsigned char*>( compressed );
		size_t offset = 0;
		size_t end = static_cast<size_t>( compressedBytes );

		// Steam voice data carries an 8-byte steam id and a 4-byte CRC. Be
		// tolerant with servers/clients that omit them.
		if ( compressedBytes >= 12 )
		{
			const uint32_t expected = static_cast<uint32_t>( data[compressedBytes - 4] )
				| ( static_cast<uint32_t>( data[compressedBytes - 3] ) << 8 )
				| ( static_cast<uint32_t>( data[compressedBytes - 2] ) << 16 )
				| ( static_cast<uint32_t>( data[compressedBytes - 1] ) << 24 );
			const uint32_t actual = SteamCrc32( data, static_cast<size_t>( compressedBytes ) - 4 );
			if ( actual == expected )
			{
				offset = 8;
				end -= 4;
			}
		}

		std::vector<short> pcm;
		pcm.reserve( kMaxPcmSamples );

		while ( offset + 3 <= end )
		{
			const unsigned char type = data[offset++];
			const uint16_t value = static_cast<uint16_t>( data[offset] | ( data[offset + 1] << 8 ) );
			offset += 2;

			if ( type == 11 )
			{
				if ( value >= 8000 && value <= 48000 && value != m_rate )
					SetRate( value );
			}
			else if ( type == 0 )
			{
				const int samples = (std::min)( static_cast<int>( value ), kMaxPcmSamples - static_cast<int>( pcm.size() ) );
				pcm.insert( pcm.end(), samples > 0 ? samples : 0, 0 );
			}
			else if ( type == 6 && value > 0 && offset + value <= end )
			{
				DecodeOpus( data + offset, value, pcm );
				offset += value;
			}
		}

		if ( pcm.empty() || offset > end )
			return 0;

		return Resample( pcm, uncompressed, maxUncompressedBytes / 2 );
	}

	bool ResetState() override
	{
		if ( m_decoder )
			opus_decoder_ctl( m_decoder, OPUS_RESET_STATE );
		if ( m_encoder )
			opus_encoder_ctl( m_encoder, OPUS_RESET_STATE );
		m_seq = 0;
		m_outSeq = 0;
		m_pending.clear();
		m_resamplePos = 0.0;
		return true;
	}

private:
	void SetRate( int rate )
	{
		if ( m_decoder )
		{
			opus_decoder_destroy( m_decoder );
			m_decoder = nullptr;
		}
		int error = 0;
		m_decoder = opus_decoder_create( rate, 1, &error );
		if ( error != OPUS_OK )
			m_decoder = nullptr;
		m_rate = m_decoder ? rate : kOutputRate;
		m_seq = 0;
	}

	// The microphone is captured at kOutputRate; Opus works at kSteamRate.
	void UpsampleInput( const short* src, int samples )
	{
		const double step = static_cast<double>( kOutputRate ) / kSteamRate;
		while ( m_resamplePos < samples )
		{
			const int index = static_cast<int>( m_resamplePos );
			const double fraction = m_resamplePos - index;
			const int first = src[index];
			const int second = index + 1 < samples ? src[index + 1] : m_lastSample;
			m_pending.push_back( static_cast<short>( first + ( second - first ) * fraction ) );
			m_resamplePos += step;
		}
		m_resamplePos -= samples;
		m_lastSample = src[samples - 1];

		if ( m_pending.size() > static_cast<size_t>( kMaxPcmSamples ) )
			m_pending.erase( m_pending.begin(), m_pending.end() - kMaxPcmSamples );
	}

	void DecodeOpus( const unsigned char* data, size_t bytes, std::vector<short>& pcm )
	{
		if ( !m_decoder )
			SetRate( 24000 );
		if ( !m_decoder )
			return;

		size_t offset = 0;
		while ( offset + 4 <= bytes && pcm.size() < static_cast<size_t>( kMaxPcmSamples ) )
		{
			const uint16_t length = static_cast<uint16_t>( data[offset] | ( data[offset + 1] << 8 ) );
			const uint16_t seq = static_cast<uint16_t>( data[offset + 2] | ( data[offset + 3] << 8 ) );
			offset += 4;

			if ( length == 0xFFFF )
			{
				opus_decoder_ctl( m_decoder, OPUS_RESET_STATE );
				m_seq = 0;
				continue;
			}
			if ( offset + length > bytes )
				break;

			if ( seq < m_seq )
				opus_decoder_ctl( m_decoder, OPUS_RESET_STATE );
			else
			{
				for ( uint16_t lost = static_cast<uint16_t>( seq - m_seq ); lost != 0; --lost )
					AppendFrame( nullptr, 0, pcm );
			}
			m_seq = static_cast<uint16_t>( seq + 1 );
			AppendFrame( data + offset, length, pcm );
			offset += length;
		}
	}

	void AppendFrame( const unsigned char* data, int bytes, std::vector<short>& pcm )
	{
		short frame[kMaxFrameSamples];
		const int count = opus_decode( m_decoder, data, bytes, frame, kMaxFrameSamples, 0 );
		if ( count <= 0 )
			return;
		const int freeSamples = kMaxPcmSamples - static_cast<int>( pcm.size() );
		pcm.insert( pcm.end(), frame, frame + (std::min)( count, freeSamples ) );
	}

	int Resample( const std::vector<short>& pcm, char* output, int maxSamples )
	{
		short* out = reinterpret_cast<short*>( output );
		if ( m_rate == kOutputRate )
		{
			const int count = (std::min)( static_cast<int>( pcm.size() ), maxSamples );
			std::memcpy( out, pcm.data(), static_cast<size_t>( count ) * sizeof( short ) );
			return count;
		}

		const double step = static_cast<double>( m_rate ) / kOutputRate;
		int written = 0;
		for ( double pos = 0.0; pos < static_cast<double>( pcm.size() ) && written < maxSamples; pos += step, ++written )
		{
			const int index = static_cast<int>( pos );
			const double fraction = pos - index;
			const int first = pcm[index];
			const int second = index + 1 < static_cast<int>( pcm.size() ) ? pcm[index + 1] : first;
			out[written] = static_cast<short>( first + ( second - first ) * fraction );
		}
		return written;
	}

	OpusDecoder* m_decoder = nullptr;
	OpusEncoder* m_encoder = nullptr;
	int m_rate = kOutputRate;
	uint16_t m_seq = 0;
	uint16_t m_outSeq = 0;
	std::vector<short> m_pending;
	double m_resamplePos = 0.0;
	short m_lastSample = 0;
};
} // namespace

void* CreateBuiltinSteamCodec( const char*, int* )
{
	return new SteamVoiceCodec;
}
