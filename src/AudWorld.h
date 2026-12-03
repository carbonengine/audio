////////////////////////////////////////////////////////////
//
// Creator: Phevos Rinis
// Creation Date: Nov 2026
// Copyright (c) 2026 Fenris Creations
//

#pragma once

#include <ITr2AudWorld.h>

#include <cstdint>

BLUE_CLASS( AudWorld ) :
	public ITr2AudWorld
{
public:
	AudWorld( IRoot* lockobj = NULL );
	virtual ~AudWorld();

	EXPOSE_TO_BLUE();

	/// @brief Passes the scene origin of this scene to AudWorldFrame.
	void SetSceneOrigin( double x, double y, double z ) override;

private:
	const uint64_t m_source;
};

TYPEDEF_BLUECLASS( AudWorld );
