// Copyright © 2008 CCP ehf.

#ifndef _AUDLISTENER_H_
#define _AUDLISTENER_H_

#include <IBluePlacementObserver.h>

#include "Audio2.h"
#include "AudGameObjResource.h"

struct Vector3;

// ------------------------------------------------------------------------
// Description:
//   The game object that represents the listener for audio in game. All calculations
//   about what the player can hear are relative to this game object's position.
// ------------------------------------------------------------------------
BLUE_CLASS( AudListener ) : public AudGameObjResource 
{
public:
	AudListener( IRoot* lockobj = NULL );
	~AudListener();
	
	EXPOSE_TO_BLUE();

	void RegisterWwiseObject() override;
	/// @brief Places the listener without authored rotation, and sends it to Wwise whenever it is registered.
	int SetPlacementFromParent( const Vector3& front, const Vector3& top, const Vector3& position ) override;

	/// Registers the listener with Wwise Spatial Audio if both are initialized.
	void RegisterWithSpatialAudio();

protected:
	void ConvertPlacementToWwise( AkSoundPosition& lh, const AkSoundPosition& rh ) const override;
};

TYPEDEF_BLUECLASS( AudListener );

#endif