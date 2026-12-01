// Copyright © 2026 Fenris Creations

#include "stdafx.h"
#include "AudPcmSource.h"

#include <AK/SoundEngine/Common/AkWavDefs.h>

#include <cstring>
#include <limits>

namespace
{
	constexpr AkUInt16 PCM_BITS_PER_SAMPLE = 16;
	constexpr int PCM_BYTES_PER_SAMPLE = PCM_BITS_PER_SAMPLE / 8;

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

std::vector<uint8_t> BuildPcmWem( const uint8_t* pcm, size_t pcmSize, int sampleRate, int channels )
{
	if( channels != 1 && channels != 2 )
	{
		CCP_LOGERR( "In-memory PCM must be mono or stereo, not %d channels.", channels );
		return {};
	}
	if( sampleRate <= 0 )
	{
		CCP_LOGERR( "In-memory PCM sample rate %d is not positive.", sampleRate );
		return {};
	}
	const size_t blockAlign = static_cast<size_t>( channels ) * PCM_BYTES_PER_SAMPLE;
	if( pcm == nullptr || pcmSize == 0 || pcmSize % blockAlign != 0 )
	{
		CCP_LOGERR( "In-memory PCM of %zu bytes is not a whole number of 16-bit %d-channel frames.", pcmSize, channels );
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
	header.format.wFormatTag = extensibleWavFormat;
	header.format.nChannels = static_cast<AkUInt16>( channels );
	header.format.nSamplesPerSec = static_cast<AkUInt32>( sampleRate );
	header.format.nAvgBytesPerSec = static_cast<AkUInt32>( sampleRate * blockAlign );
	header.format.nBlockAlign = static_cast<AkUInt16>( blockAlign );
	header.format.wBitsPerSample = PCM_BITS_PER_SAMPLE;
	header.format.cbSize = sizeof( WemFormatExtensible ) - sizeof( WaveFormatEx );
	header.format.wSamplesPerBlock = 0;
	AkChannelConfig channelConfig;
	channelConfig.SetStandard( channels == 1 ? AK_SPEAKER_SETUP_MONO : AK_SPEAKER_SETUP_STEREO );
	header.format.uChannelConfig = channelConfig.Serialize();
	header.data = { dataChunkId, static_cast<AkUInt32>( pcmSize ) };

	// One allocation at the final size: the header, then the samples.
	std::vector<uint8_t> wem( sizeof( header ) + pcmSize );
	std::memcpy( wem.data(), &header, sizeof( header ) );
	std::memcpy( wem.data() + sizeof( header ), pcm, pcmSize );
	return wem;
}

AudPcmSourceBuffers::AudPcmSourceBuffers() : m_mutex( "AudPcmSourceBuffers", "m_mutex" )
{
}

AkPlayingID AudPcmSourceBuffers::PostHolding( std::vector<uint8_t>&& wem, AkUInt32 sourceCookie, AkUniqueID eventID, AkGameObjectID gameObjectID, AkUInt32 flags, AkCallbackFunc callback )
{
	CcpAutoMutex lock( m_mutex );
	// Moving the vector into the map keeps its data where this source points.
	AkExternalSourceInfo source( wem.data(), static_cast<AkUInt32>( wem.size() ), sourceCookie, AKCODECID_PCM );
	const AkPlayingID playingID = AK::SoundEngine::PostEvent( eventID, gameObjectID, flags, callback, this, 1, &source );
	if( playingID != AK_INVALID_PLAYING_ID )
	{
		m_buffers.emplace( playingID, std::move( wem ) );
	}
	return playingID;
}

void AudPcmSourceBuffers::Release( AkPlayingID playingID )
{
	std::vector<uint8_t> released;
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
