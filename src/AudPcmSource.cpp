// Copyright © 2026 Fenris Creations

#include "stdafx.h"
#include "AudPcmSource.h"

#include <cstring>
#include <limits>

namespace
{
	// The bytes at the start of a PCM WEM, before the samples: the RIFF and WAVE ids, the fmt chunk
	// describing the format, and the header of the data chunk that holds the samples.
	// Packed with no padding, so it can be copied into the WEM byte for byte.
#pragma pack( push, 1 )
	struct PcmWemHeader
	{
		AkChunkHeader riff;
		AkFourcc wave;
		AkChunkHeader fmt;
		WemFormatExtensible format;
		AkChunkHeader data;
	};
#pragma pack( pop )
	static_assert( sizeof( PcmWemHeader ) == 3 * sizeof( AkChunkHeader ) + sizeof( AkFourcc ) + sizeof( WemFormatExtensible ), "PcmWemHeader must have no padding" );
}

bool AudPcmFormat::Initialize( int sampleRate, int channels )
{
	m_format = {};
	if( channels != 1 && channels != 2 )
	{
		CCP_LOGERR( "In-memory PCM must be mono or stereo, not %d channels.", channels );
		return false;
	}
	if( sampleRate <= 0 )
	{
		CCP_LOGERR( "In-memory PCM sample rate %d is not positive.", sampleRate );
		return false;
	}

	const AkUInt16 blockAlign = static_cast<AkUInt16>( channels * BYTES_PER_SAMPLE );
	m_format.wFormatTag = extensibleWavFormat;
	m_format.nChannels = static_cast<AkUInt16>( channels );
	m_format.nSamplesPerSec = static_cast<AkUInt32>( sampleRate );
	m_format.nAvgBytesPerSec = static_cast<AkUInt32>( sampleRate ) * blockAlign;
	m_format.nBlockAlign = blockAlign;
	m_format.wBitsPerSample = BITS_PER_SAMPLE;
	m_format.cbSize = sizeof( WemFormatExtensible ) - sizeof( WaveFormatEx );
	m_format.wSamplesPerBlock = 0;
	AkChannelConfig channelConfig;
	channelConfig.SetStandard( channels == 1 ? AK_SPEAKER_SETUP_MONO : AK_SPEAKER_SETUP_STEREO );
	m_format.uChannelConfig = channelConfig.Serialize();
	return true;
}

AudPcmWem AudPcmFormat::BuildWem( const uint8_t* pcm, size_t pcmSize ) const
{
	if( m_format.nChannels == 0 )
	{
		CCP_LOGERR( "In-memory PCM was not wrapped because its format was not initialized." );
		return {};
	}
	if( pcm == nullptr || pcmSize == 0 || pcmSize % m_format.nBlockAlign != 0 )
	{
		CCP_LOGERR( "In-memory PCM of %zu bytes is not a whole number of 16-bit %d-channel frames.", pcmSize, m_format.nChannels );
		return {};
	}

	// RIFF size counts everything after its own header: the WAVE id, then the fmt and data chunks.
	const size_t riffSize = sizeof( PcmWemHeader ) - sizeof( AkChunkHeader ) + pcmSize;
	if( riffSize > std::numeric_limits<AkUInt32>::max() - sizeof( AkChunkHeader ) )
	{
		CCP_LOGERR( "In-memory PCM of %zu bytes is too big for a WEM.", pcmSize );
		return {};
	}

	PcmWemHeader header = {};
	header.riff = { RIFFChunkId, static_cast<AkUInt32>( riffSize ) };
	header.wave = WAVEChunkId;
	header.fmt = { fmtChunkId, sizeof( WemFormatExtensible ) };
	header.format = m_format;
	header.data = { dataChunkId, static_cast<AkUInt32>( pcmSize ) };

	// One allocation at the final size: the header, then the samples.
	AudPcmWem wem;
	wem.size = static_cast<AkUInt32>( sizeof( header ) + pcmSize );
	wem.data = std::make_unique<uint8_t[]>( wem.size );
	std::memcpy( wem.data.get(), &header, sizeof( header ) );
	std::memcpy( wem.data.get() + sizeof( header ), pcm, pcmSize );
	return wem;
}

AudPcmSourceBuffers::AudPcmSourceBuffers() : m_mutex( "AudPcmSourceBuffers", "m_mutex" )
{
}

AkPlayingID AudPcmSourceBuffers::PostHolding( AudPcmWem&& wem, AkUInt32 sourceCookie, AkUniqueID eventID, AkGameObjectID gameObjectID, AkUInt32 flags, AkCallbackFunc callback )
{
	CcpAutoMutex lock( m_mutex );
	AkExternalSourceInfo source( wem.data.get(), wem.size, sourceCookie, AKCODECID_PCM );
	const AkPlayingID playingID = AK::SoundEngine::PostEvent( eventID, gameObjectID, flags, callback, this, 1, &source );
	if( playingID != AK_INVALID_PLAYING_ID )
	{
		m_buffers.emplace( playingID, std::move( wem.data ) );
	}
	return playingID;
}

void AudPcmSourceBuffers::Release( AkPlayingID playingID )
{
	std::unique_ptr<uint8_t[]> released;
	{
		CcpAutoMutex lock( m_mutex );
		auto it = m_buffers.find( playingID );
		if( it == m_buffers.end() )
		{
			return;
		}
		released = std::move( it->second );
		m_buffers.erase( it );
	}
	// released is freed here, outside the lock, since a buffer can be megabytes and this runs on Wwise's thread.
}

size_t AudPcmSourceBuffers::GetHeldCount()
{
	CcpAutoMutex lock( m_mutex );
	return m_buffers.size();
}
