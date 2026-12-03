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
	static constexpr double STILL_ANGLE = 1.0e-4;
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
	 * @brief Sets the scene origin in absolute world coordinates. Wwise's origin moves to it when they are more than
	 * the rebase distance apart, unless the scene origin moved more than TRANSIT_STEP since the last call.
	 *
	 * @param origin The scene origin.
	 * @param source The scene setting it. It owns the origin until it releases it or other scenes call TAKEOVER_CALLS
	 *               times without a call from it.
	 */
	void SetSceneOrigin( const AkVector64& origin, uint64_t source );

	/// @brief Gives the origin up when source owns it, so the next scene to call owns it.
	void ReleaseSource( uint64_t source );

	/// @brief Returns what to add to a right-handed scene-relative position, before it is made left-handed, to get its Wwise position.
	Offset GetOffset() const;

	/// @brief Returns the shortest move at sceneRelative sent to Wwise: STILL_ANGLE radians seen from the scene origin, and at least MIN_STILL_DISTANCE.
	static double StillDistance( const Matrix& sceneRelative );

	/// @brief Returns how far the scene origin gets from Wwise's origin before Wwise's origin moves to it.
	double GetRebaseDistance() const;
	/// @brief Sets how far the scene origin gets from Wwise's origin before Wwise's origin moves to it. 0 moves it on every call that is not a move of more than TRANSIT_STEP.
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
