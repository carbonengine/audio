// Copyright © 2026 Fenris Creations

#pragma once

#include <AK/SoundEngine/Common/AkCallback.h>
#include <AK/SoundEngine/Common/AkTypes.h>
#include <AK/SoundEngine/Common/AkWavDefs.h>
#include <CcpMutex.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>

/// A WEM in memory, ready for an in-memory External Source. data is null if the WEM couldn't be built.
struct AudPcmWem
{
	std::unique_ptr<uint8_t[]> data;
	AkUInt32 size = 0;
};

/**
 * @brief The format of interleaved 16-bit little-endian PCM, and the WEM container that an in-memory External Source reads it from.
 *
 * Call Initialize with the sample rate and channel count first, then BuildWem for each buffer of samples in that format.
 */
class AudPcmFormat
{
public:
	/// Sets the sample rate and channel count. Mono and stereo only.
	/// Logs and returns false if Wwise can't play the format, and BuildWem then builds nothing.
	bool Initialize( int sampleRate, int channels );
	/// Wraps the samples in a WEM of this format.
	/// Logs and returns a WEM with no data if Initialize hasn't succeeded, or pcm isn't a whole number of frames.
	AudPcmWem BuildWem( const uint8_t* pcm, size_t pcmSize ) const;

private:
	static constexpr AkUInt16 BITS_PER_SAMPLE = 16;
	static constexpr AkUInt16 BYTES_PER_SAMPLE = BITS_PER_SAMPLE / 8;

	/// The WEM's fmt chunk, filled in by Initialize. nChannels stays 0 until Initialize succeeds.
	WemFormatExtensible m_format = {};
};

/**
 * @brief Owns the WEMs that in-memory External Sources play from, keyed by playing ID.
 *
 * Wwise reads a WEM for as long as its event plays, so each one is kept until that
 * event's AK_EndOfEvent, or until AudManager is destroyed.
 * AudManager owns the store rather than the game object, so a WEM outlives a game
 * object destroyed while its event is still fading out.
 */
class AudPcmSourceBuffers
{
public:
	AudPcmSourceBuffers();

	/// Posts the event with the WEM as its External Source, keeping the WEM if the post succeeds.
	/// The callback gets this store as its cookie.
	AkPlayingID PostHolding( AudPcmWem&& wem, AkUInt32 sourceCookie, AkUniqueID eventID, AkGameObjectID gameObjectID, AkUInt32 flags, AkCallbackFunc callback );
	/// Frees the WEM held for a playing ID, if there is one.
	void Release( AkPlayingID playingID );
	/// How many WEMs are held.
	size_t GetHeldCount();

private:
	std::map<AkPlayingID, std::unique_ptr<uint8_t[]>> m_buffers;
	/// Held while posting, so an AK_EndOfEvent can't call Release before its WEM is recorded.
	CcpMutex m_mutex;
};
