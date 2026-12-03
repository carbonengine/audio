////////////////////////////////////////////////////////////
//
// Creator: Phevos Rinis
// Creation Date: Nov 2026
// Copyright (c) 2026 Fenris Creations
//

#pragma once

#include <AK/SoundEngine/Common/Ak3DObjects.h>

#include <CcpMutex.h>

#include <cstdint>

class AudWorldFrame
{
public:
	static constexpr double DEFAULT_REBASE_DISTANCE = 1.0e8;
	static constexpr double TRANSIT_STEP = 2000.0;
	static constexpr double MIN_STILL_DISTANCE = 1.0e-3;
	static constexpr int TAKEOVER_CALLS = 3;

	struct Offset
	{
		AkVector64 sceneToWwise;
		uint64_t generation;
		uint64_t rebaseCount;
	};

	/// @brief Returns the one AudWorldFrame.
	static AudWorldFrame& Get();

	/**
	 * @brief Sets the scene origin in absolute world coordinates, and moves Wwise's origin to it once the player
	 * is further than the rebase distance from it and not in transit.
	 *
	 * @param origin The scene origin.
	 * @param source The scene setting it. One scene at a time owns the origin.
	 */
	void SetSceneOrigin( const AkVector64& origin, uint64_t source );

	/// @brief Gives the origin up when source owns it, so the next scene to call owns it.
	void ReleaseSource( uint64_t source );

	/// @brief Returns what to add to a scene-relative position to get its Wwise position.
	Offset GetOffset() const;

	/// @brief Returns the shortest move that counts for something at sceneRelative, which grows with its distance from the scene origin.
	static double StillDistance( const Matrix& sceneRelative );

	/// @brief Returns how far the scene origin gets from Wwise's origin before Wwise's origin moves to it.
	double GetRebaseDistance() const;
	/// @brief Sets how far the scene origin gets from Wwise's origin before Wwise's origin moves to it. 0 keeps positions relative to the player.
	void SetRebaseDistance( double distance );

private:
	AudWorldFrame();

	mutable CcpMutex m_mutex;
	AkVector64 m_sceneOrigin;
	AkVector64 m_wwiseOrigin;
	bool m_hasSceneOrigin;
	uint64_t m_owner;
	bool m_hasOwner;
	int m_otherCalls;
	double m_rebaseDistance;
	uint64_t m_offsetGeneration;
	uint64_t m_rebaseCount;
};
