#include "stdafx.h"
#include "AudWorld.h"

BLUE_DEFINE( AudWorld );
BLUE_DEFINE_INTERFACE( ITr2AudWorld );

const Be::ClassInfo* AudWorld::ExposeToBlue()
{
	EXPOSURE_BEGIN( AudWorld, "Passes the scene origin to AudWorldFrame." )
		MAP_INTERFACE( ITr2AudWorld )
	EXPOSURE_END()
}
