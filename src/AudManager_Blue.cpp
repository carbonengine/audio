// Copyright © 2014 CCP ehf.

#include "stdafx.h"
#include "AudManager.h"

#include "AudGameObjResource.h"
#include "IEveObstructionQuery2.h"

const Be::VarChooser AudioStateChooser[] = {
	{ "Uninitialized", static_cast<int>(AudioState::Uninitialized) },
	{ "Disabled", static_cast<int>(AudioState::Disabled) },
	{ "Enabled", static_cast<int>(AudioState::Enabled) },
	{ nullptr, 0 }
};

BLUE_DEFINE( AudManager );
BLUE_REGISTER_ENUM( "AUDIO_STATE", AudioState, AudioStateChooser );

const Be::ClassInfo* AudManager::ExposeToBlue()
{
	EXPOSURE_BEGIN( AudManager, "Manage startup, shutdown and soundbank management for Wwise along with logic that needs a global viewpoint of audio2." )
		MAP_INTERFACE( AudManager )

		MAP_ATTRIBUTE( "log", m_log, "A log system for logging events.", Be::READWRITE )
		MAP_ATTRIBUTE("audioCullingEnabled", m_audioCullingEnabled, "Whether audio culling is enabled or disabled.", Be::READ)
		MAP_PROPERTY("maxAwakeGameObjects", GetMaxAwakeGameObjects, SetMaxAwakeGameObjects, "The maximum number of game objects that can be awake at one time.")
		MAP_PROPERTY("weightMultiplier", GetWeightMultiplier, SetWeightMultiplier, "A multiplier applied to each individual weight")
		MAP_ATTRIBUTE( "spatialAudioEnabled", m_spatialAudioEnabled, "Whether spatial audio (sometime's referred to as 3D audio) is enabled", Be::READ )
		MAP_PROPERTY( "oneShotWindow", GetOneShotWindow, SetOneShotWindow, "The window, in milliseconds, that a one shot has to get the chance to play.")
		MAP_PROPERTY( "activeSoundsWeight", GetPlayingEventsWeight, SetPlayingEventsWeight, "The weight applied to a game object if it has sounds currently playing.")
		MAP_PROPERTY( "rangeWeight", GetRangeWeight, SetRangeWeight, "The weight applied to a game object if it is within range of the listener.")
		MAP_PROPERTY( "usedEmitterWeight", GetUsedEmitterWeight, SetUsedEmitterWeight, "The weight applied to a game object if it has been used in any way.")
		MAP_PROPERTY( "waitingOneShotWeight", GetWaitingOneShotWeight, SetWaitingOneShotWeight, "The weight applied to a game object if there is a one shot sound waiting to play.")
		MAP_PROPERTY( "visibleWeight", GetVisibleWeight, SetVisibleWeight, "The weight applied to a game object if it is visible to the listener.")
		MAP_PROPERTY( "playing2DWeight", GetPlaying2DWeight, SetPlaying2DWeight, "The weight applied to a game object if it is currently playing a 2D sound.")

		// Spatial audio geometry settings
		MAP_PROPERTY( "spatialAudioGeometryEnabled", GetSpatialAudioGeometryEnabled, SetSpatialAudioGeometryEnabled, "Enable or disable spatial audio geometry.")
		MAP_PROPERTY( "spatialAudioRoomsEnabled", GetSpatialAudioRoomsEnabled, SetSpatialAudioRoomsEnabled, "Enable or disable Spatial Audio rooms.")
		MAP_PROPERTY( "movementThreshold", GetMovementThreshold, SetMovementThreshold, "Distance an emitter or listener must move before its paths are validated again. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "numberOfPrimaryRays", GetNumberOfPrimaryRays, SetNumberOfPrimaryRays, "Rays cast from the listener to find reflection and diffraction paths. More rays find more paths and cost more CPU.")
		MAP_PROPERTY( "maxReflectionOrder", GetMaxReflectionOrder, SetMaxReflectionOrder, "Bounces in a reflection path [0-4]. 0 turns reflections off.")
		MAP_PROPERTY( "maxDiffractionOrder", GetMaxDiffractionOrder, SetMaxDiffractionOrder, "Edges a diffraction path can bend around [0-8]. 0 turns geometric diffraction off.")
		MAP_PROPERTY( "maxDiffractionPaths", GetMaxDiffractionPaths, SetMaxDiffractionPaths, "Diffraction paths computed per emitter [0-32], not counting the direct path. Wwise recommends 2 to 8.")
		MAP_PROPERTY( "maxGlobalReflectionPaths", GetMaxGlobalReflectionPaths, SetMaxGlobalReflectionPaths, "Reflection paths computed across all emitters, the most prominent first. 0 is no limit.")
		MAP_PROPERTY( "maxEmitterRoomAuxSends", GetMaxEmitterRoomAuxSends, SetMaxEmitterRoomAuxSends, "Room aux sends per emitter. 0 is no limit.")
		MAP_PROPERTY( "diffractionOnReflectionsOrder", GetDiffractionOnReflectionsOrder, SetDiffractionOnReflectionsOrder, "Diffraction points at each end of a reflection path. 0 turns diffraction on reflections off. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "maxDiffractionAngleDegrees", GetMaxDiffractionAngleDegrees, SetMaxDiffractionAngleDegrees, "Largest diffraction angle a path can have, in degrees. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "maxPathLength", GetMaxPathLength, SetMaxPathLength, "Longest reflection or diffraction path, in game units. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "cpuLimitPercentage", GetCPULimitPercentage, SetCPULimitPercentage, "Share of the audio frame Spatial Audio may use [0-100]. Wwise stays under it by spreading path validation over up to loadBalancingSpread frames. 0 is no limit. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "loadBalancingSpread", GetLoadBalancingSpread, SetLoadBalancingSpread, "Frames path validation is spread over [1..]. With a CPU limit this is the largest spread Wwise picks.")
		MAP_PROPERTY( "smoothingConstantMs", GetSmoothingConstantMs, SetSmoothingConstantMs, "Smoothing of diffraction path parameters, in milliseconds. 0 turns it off.")
		MAP_PROPERTY( "adjacentRoomBleed", GetAdjacentRoomBleed, SetAdjacentRoomBleed, "Scales the aperture of every portal when reverb sends are computed. 1 is the real size.")
		MAP_PROPERTY( "maxSoundPropagationDepth", GetMaxSoundPropagationDepth, SetMaxSoundPropagationDepth, "Rooms sound can propagate through [0-8]. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "enableDiffractionAndTransmission", GetEnableDiffractionAndTransmission, SetEnableDiffractionAndTransmission, "Enable geometric diffraction and transmission path computation. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "calcEmitterVirtualPosition", GetCalcEmitterVirtualPosition, SetCalcEmitterVirtualPosition, "Calculate virtual position for emitters diffracted through portals or around geometry. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "transmissionOperation", GetTransmissionOperation, SetTransmissionOperation, "How the transmission loss of the surfaces on a direct path combines: 0 add, 1 multiply, 2 max.")
		MAP_PROPERTY( "clusteringMinPoints", GetClusteringMinPoints, SetClusteringMinPoints, "Emitters needed to form a cluster. Below 2 turns clustering off. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "clusteringMaxDistance", GetClusteringMaxDistance, SetClusteringMaxDistance, "Largest distance between emitters of a cluster, at the dead zone distance. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "clusteringDeadZoneDistance", GetClusteringDeadZoneDistance, SetClusteringDeadZoneDistance, "Distance around the listener where emitters are not clustered. Read when Spatial Audio initializes.")
		MAP_PROPERTY( "transmissionLoss", GetTransmissionLoss, SetTransmissionLoss, "Transmission loss [0.0-1.0] of mesh surfaces. 0 makes Wwise ignore the mesh.")
		MAP_PROPERTY( "enableDiffraction", GetEnableDiffraction, SetEnableDiffraction, "Whether sound diffracts around mesh edges.")
		MAP_PROPERTY( "enableDiffractionOnBoundaryEdges", GetEnableDiffractionOnBoundaryEdges, SetEnableDiffractionOnBoundaryEdges, "Whether sound diffracts around mesh edges that belong to one triangle only.")
		MAP_PROPERTY( "geometrySolid", GetGeometrySolid, SetGeometrySolid, "Whether a mesh is a closed volume that applies transmission loss once per pass through it. Has no effect while the Wwise transmission operation is max, its default.")
		MAP_PROPERTY( "geometryPortalSubtraction", GetGeometryPortalSubtraction, SetGeometryPortalSubtraction, "Whether portals cut openings in the meshes they overlap. Off by default because Wwise re-cuts every overlapping mesh whenever portal visibility changes, which is slow with big meshes. Turn on when a portal sits in a mesh wall.")

		MAP_PROPERTY( "geometryMaxDistance", GetGeometryMaxDistance, SetGeometryMaxDistance, "Furthest a mesh can be from the listener and still be in Wwise, in game units. 0 for no limit.")
		MAP_PROPERTY( "geometryMaxTriangles", GetGeometryMaxTriangles, SetGeometryMaxTriangles, "Most mesh triangles in Wwise at once; the meshes nearest the listener go first. 0 for no limit.")

		MAP_PROPERTY_READONLY( "geometryInstancesRegistered", GetGeometryInstancesRegistered, "Geometry instances trinity registered, in Wwise or not, as of the last tick." )
		MAP_PROPERTY_READONLY( "geometrySetsInWwise", GetGeometrySetsInWwise, "Geometry sets in Wwise as of the last tick." )
		MAP_PROPERTY_READONLY( "geometryInstancesInWwise", GetGeometryInstancesInWwise, "Geometry instances in Wwise as of the last tick." )
		MAP_PROPERTY_READONLY( "geometryTrianglesInWwise", GetGeometryTrianglesInWwise, "Triangles of every geometry instance in Wwise as of the last tick." )
		MAP_PROPERTY_READONLY( "geometryInstanceSends", GetGeometryInstanceSends, "Geometry instance placements Wwise accepted since startup." )
		MAP_PROPERTY( "worldRebaseDistance", GetWorldRebaseDistance, SetWorldRebaseDistance, "Distance in game units between the scene origin and Wwise's origin before Wwise's origin moves to the scene origin. 0 moves it every frame outside transit. Infinity never moves it.")
		MAP_PROPERTY_READONLY( "worldRebases", GetWorldRebases, "Times Wwise's origin moved to the scene origin." )

		MAP_PROPERTY_READONLY( "jobWorkerThreadCount", GetJobWorkerThreadCount, "Threads running Wwise's audio jobs next to its audio thread. 0 when AudSettings.jobWorkerThreads left them off." )
		MAP_PROPERTY_READONLY( "jobWorkerRequestsServed", GetJobWorkerRequestsServed, "Worker requests from Wwise that the job worker threads have served since audio initialized. Stays 0 while jobWorkerThreadCount is 0." )
		MAP_PROPERTY( "jobWorkersActive", GetJobWorkersActive, SetJobWorkersActive, "How many of the job worker threads Wwise may use at once [1-jobWorkerThreadCount]. Has no effect while jobWorkerThreadCount is 0." )
		MAP_PROPERTY_READONLY( "samplesPerFrame", GetSamplesPerFrame, "Samples Wwise renders in each audio frame, from AudSettings.samplesPerFrame. 0 before Wwise initializes." )

		// Obstruction / occlusion
		MAP_PROPERTY( "obstructionOcclusionEnabled", GetObstructionOcclusionEnabled, SetObstructionOcclusionEnabled, "Enable or disable game-driven obstruction/occlusion processing. Disabling fades all values back to clear.")
		MAP_PROPERTY( "obstructionOcclusionFadeRate", GetObstructionOcclusionFadeRate, SetObstructionOcclusionFadeRate, "How fast obstruction/occlusion values fade towards their targets, in units per second. 0 = instantaneous.")
		MAP_PROPERTY( "obstructionQuery", GetObstructionQuery, SetObstructionQuery, "Object implementing IEveObstructionQuery2, normally destiny's ballpark. Held weakly, so it clears itself when the object goes away. While set, the engine checks line of sight itself when a voice starts and periodically while it plays. Set to None to turn it off. SetEmitterLineOfSightBlockage works either way.")

		MAP_METHOD_AND_WRAP
		( 
			"UpdateSettings",
			UpdateSettings,
			"Update settings to be used when starting Wwise. Needs to be called before SetEnabled in order to apply.\n"
			":settings: An AudSettings instance defining Wwise specific settings."
		)
		MAP_METHOD_AND_WRAP
		( 
			"Disable",
			Disable,
			"Disable CarbonAudio which unloads all SoundBanks without terminating Wwise."
		)
		MAP_METHOD_AND_WRAP
		( 
			"DisableSpatialAudio",
			DisableSpatialAudio,
			"Signal that you want spatial audio to be disabled. This method is asynchronous and will return True if the request "
			"was properly queued."
		)
		MAP_METHOD_AND_WRAP
		( 
			"Enable",
			Enable,
			"Enable CarbonAudio and load the given soundbanks.\n"
			":param soundBanksToLoad: A list of SoundBanks to load when enabling CarbonAudio. Note: the Init SoundBank\n"
			"                         is implicitly loaded and does not need to be passed in.\n"
			":type soundBanksToLoad: list"
		)
		MAP_METHOD_AND_WRAP
		( 
			"EnableSpatialAudio",
			EnableSpatialAudio,
			"Enable spatial audio. This method is asynchronous and a successful return means that the request "
			"to change the current Wwise audio device shareset was properly queued."
		)
		MAP_METHOD_AND_WRAP
		( 
			"LoadBank",
			LoadBank,
			"Loads the given soundbank from disk if it exists.\n"
			":param name: Name of the soundbank to load\n"
			":return: True or False depending on if the call to LoadBank failed or not."
		)
		MAP_METHOD_AND_WRAP
		( 
			"UnloadBank",
			UnloadBank,
			"Unload the given soundbank from memory.\n"
			":param name: Name of the soundbank to unload.\n"
		)
		MAP_METHOD_AND_WRAP
		( 
			"ClearBanks",
			ClearBanks,
			"Unload all currently loaded soundbanks from memory."
		)
		MAP_METHOD_AND_WRAP
		( 
			"GetLoadedSoundBanks",
			GetLoadedSoundBanks,
			"Return a list of loaded soundbanks."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetState",
			GetStateValue,
			"Return Carbon Audio's current engine lifecycle state."
		)
		MAP_METHOD_AND_WRAP
		( 
			"GetAudioEmitter",
			GetAudioEmitter,
			"Return the audio emitter object for the given emitter ID if it exists.\n"
			":param emitterID: The ID of the emitter to get.\n"
			":return: An audio emitter object if it exists, None otherwise."
		)
		MAP_METHOD_AND_WRAP
		( 
			"RegisterAudioDeviceChangeCallback",
			RegisterAudioDeviceChangeCallback,
			"Registers a callback that will be called every time the audio device changes such as by initializing carbon audio, "
			"enabling/disabling spatial audio manually or if the system's audio output changes. This callback allows the consumer of Carbon "
			"Audio to know if the user's system supports spatial audio or not. It is possible to enable Carbon Audio's spatial audio features "
			"without the user's machine having the ability to utilize it, hence the existence of this callback. The registered callback must "
			"accept a boolean argument that signifies whether or not the user's current audio output supports spatial audio.\n"
			"An example of a valid callback for this would be:\n\n"
			"def audioDeviceChangeCallback(outputSupportsSpatialAudio):\n"
			"    if outputSupportsSpatialAudio:\n"
			"        print('The user's current output device supports spatial audio.')\n"
			"    else:\n"
			"        print('The user's current output device does not support spatial audio.)\n"
		)
		MAP_METHOD_AND_WRAP
		(
			"SetGlobalRTPC",
			SetGlobalRTPC,
			"Set an RTPC value not associated with any audio emitters.\n"
			":param rtpcName: The name of the RTPC to set.\n"
			":param value: The value to set the RTPC to."
		)
		MAP_METHOD_AND_WRAP
		(
			"SetState",
			SetState,
			"Set a global state in Wwise.\n"
			":param stateGroup: The name of the state group the state belongs to in Wwise.\n"
			":param stateName: The state you want to set in Wwise."
		)
		MAP_METHOD_AND_WRAP
		(
			"SetEmitterLineOfSightBlockage",
			SetEmitterLineOfSightBlockage,
			"Set a line-of-sight blockage ratio [0.0-1.0] for an emitter (0 = clear). Returns True if the emitter exists."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetEmitterOcclusion",
			GetEmitterOcclusion,
			"Get the occlusion value currently applied to an emitter. This is the live, mid-fade value "
			"rather than the target that was set, so it can be used to observe a fade in progress. "
			"Returns 0.0 if the emitter is clear or is not being tracked."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetLastSightlineResults",
			GetLastSightlineResults,
			"Results of the engine's last sightline pass, as a dict of emitter id to blocked. "
			"Only emitters that were checked are included: awake, positioned, in listener range and playing. "
			"Empty while nothing is audible, and cleared by ClearObstructionOcclusion."
		)
		MAP_METHOD_AND_WRAP
		(
			"ClearObstructionOcclusion",
			ClearObstructionOcclusion,
			"Fade the obstruction/occlusion values of all tracked emitters back to clear and clear the last sightline results."
		)
		MAP_METHOD_AND_WRAP
		( 
			"SpatialAudioIsSupported",
			SpatialAudioIsSupported,
			"Signals whether Carbon Audio suports spatial audio on the current operating system."
		)
		MAP_METHOD_AND_WRAP
		( 
			"StopAll",
			StopAll,
			"Stop all sounds currently playing on all audio emitters."
		)
		MAP_METHOD_AND_WRAP
		(
			"EnableDebugDisplayAllEmitters",
			EnableDebugDisplayAllEmitters,
			"Forces all AudEmitters to render their debug info on screen."
		)
		MAP_METHOD_AND_WRAP
		(
			"DisableDebugDisplayAllEmitters",
			DisableDebugDisplayAllEmitters,
			"Stops the displaying of all AudEmitter debug info on screen."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetDebugDisplayAllEmitters",
			GetDebugDisplayAllEmitters,
			"Return the value of debugDisplayAllEmitters."
		)
		MAP_METHOD_AND_WRAP
		(
			"DisableAudioCulling",
			DisableAudioCulling,
			"Disable audio culling and wake up all game objects so they can be managed only by Wwise."
		)
		MAP_METHOD_AND_WRAP
		(
			"EnableAudioCulling",
			EnableAudioCulling,
			"Enable audio culling and let audio2 manage which game objects to expose to Wwise."
		)
		MAP_METHOD_AND_WRAP
		(
			"ResetCullingSettings",
			ResetCullingSettings,
			"Resets the audio culling settings back to default values."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetPrioritizedEmitters",
			GetPrioritizedAudioEmitters	,
			"Exposes the prioritized list of audio emitters as determined by the audio prioritization system. ONLY USE FOR DEBUG PURPOSES!"
		)
		MAP_METHOD_AND_WRAP
		(
			"GetAwakeEmitters",
			GetAwakeAudioEmitters,
			"Exposes the audio emitters that are currently awake (not culled) in the sound prioritization system. Built-in system objects (UI, music, listener) are not included."
		)
		MAP_METHOD_AND_WRAP
		(
			"GetHeldPcmSourceCount",
			GetHeldPcmSourceCount,
			"How many in-memory PCM buffers sent with SendEventWithPcm are held because their events have not ended yet. For tests and debugging.\n"
			":return: The number of held buffers."
		)
		MAP_METHOD_AND_WRAP
		(
			"DebugGetSoundPaths",
			DebugGetSoundPaths,
			"For debug drawing only. The sound paths Wwise Spatial Audio has from each awake emitter to the listener. "
			"Takes the sound engine's lock once per emitter.\n"
			":return: One list per path: emitter id, emitter x, y, z, the listener x, y, z the path was found from, "
			"flags (1: playing, 2: listener in range), diffraction (0 to 1), transmission loss (0 to 1), gain and node count, "
			"then x, y, z and through a portal (1 or 0) for each node, nearest the listener first. "
			"Positions are in scene coordinates. "
			"An emitter Wwise has no path for gets one list with a node count of -1. It has a clear line to the listener, "
			"the listener is out of its range, or no portal reaches it. "
			"Wwise returns one path with 0 nodes when the emitter is in the listener's room without a line of sight, "
			"and is out of range or diffracted past 1. "
			"Each emitter has at most 8 paths. Emitters Wwise doesn't know are left out."
		)
		MAP_METHOD_AND_WRAP
		(
			"DebugGetGeometryEdges",
			DebugGetGeometryEdges,
			"For debug drawing only. The edges Wwise diffracts sound on in its geometry near a point, placed as Wwise "
			"places them. The list is empty when diffraction is off. It has edges of a single triangle only when "
			"diffraction on boundary edges is on. Takes the geometry manager's lock.\n"
			":param x: X of the point, in scene coordinates.\n"
			":param y: Y of the point, in scene coordinates.\n"
			":param z: Z of the point, in scene coordinates.\n"
			":param radius: How far from the point to look, in game units.\n"
			":return: x, y, z of both ends of each edge in scene coordinates, six values per edge."
		)
		MAP_METHOD_AND_WRAP
		(
			"StartProfilerCapture",
			StartProfilerCapture,
			"Starts recording the sound engine profiling information into a file."
			":return: An AKRESULT value indicating success or failure."
		)
		MAP_METHOD_AND_WRAP
		(
			"StopProfilerCapture",
			StopProfilerCapture,
			"Stops recording the sound engine profiling information."
			":return: An AKRESULT value indicating success or failure." 
		)
		MAP_METHOD_AND_WRAP
		(
			"IsProfilerCapturing",
			IsProfilerCapturing,
			"Checks if the profiler is currently capturing."
			":return: True if the profiler is capturing, False otherwise."
		)
	EXPOSURE_END()
}
