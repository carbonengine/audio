// Copyright © 2008 CCP ehf.

#pragma once
#ifndef _AUDMANAGER_H_
#define _AUDMANAGER_H_

#include "Audio2.h"
#include "AudSettings.h"
#include "AudListener.h"
#include "SoundPrioritization.h"
#include "SpatialAudioSettings.h"
#include "AudObstructionOcclusion.h"
#include "AudRoomManager.h"
#include "AudJobWorkerPool.h"
#include "LowLevelIO/LowLevelIOHook.h"
#include <atomic>
#include <memory>
#include <unordered_map>

BLUE_DECLARE( AudConfig );
BLUE_DECLARE( AudGameObjResource );
BLUE_DECLARE_INTERFACE( IAudActionLog );
BLUE_DECLARE_INTERFACE( IEveObstructionQuery2 );

typedef std::vector<std::wstring> BankVector;
typedef std::vector<AkGameObjectID> GameObjIDVector;

enum class SoundBankStatus
{
	LOADING,
	LOADED,
	UNLOADING,
	UNLOADED,
	NOT_LOADED
};

enum class AudioState
{
	Uninitialized,
	Disabled,
	Enabled
};

struct SoundBankInfo
{
	SoundBankStatus soundBankStatus;
	AkBankID soundBankID;
	std::wstring soundBankName;
	std::vector<std::pair<AudGameObjResourcePtr, std::wstring>> waitingEventsAfterLoad;
};

struct MonitoredParameterInfo
{
	float parameterValue = 0.0f;
	bool parameterExists = false;
	int watchers = 0;
};

// ------------------------------------------------------------------------
// Description:
//   Handles initialization/termination of the audio engine as well as any
//   methods that have to do with managing the state of the audio system as
//   a whole.
// ------------------------------------------------------------------------
BLUE_CLASS( AudManager ) :
	public IRoot,
	public IBlueEvents
{
public:
	AudManager( IRoot* lockobj = 0 );
	~AudManager();


	EXPOSE_TO_BLUE();

	// IBlueEvents
	void OnTick( Be::Time realTime, Be::Time simTime, void* cookie ) override;

	// Unloads all soundbanks currently loaded.
	void ClearBanks();
	// Disable CarbonAudio without terminating Wwise.
	void Disable();
	// Disable spatial audio. Works whether or not the user has a spatial audio endpoint active on their system.
	bool DisableSpatialAudio();
	// Enable CarbonAudio and load the given soundbanks.
	void Enable( BankVector soundBanksToLoad );
	// Enable spatial audio. If the user does not have a spatial audio endpoint active then it will do nothing.
	bool EnableSpatialAudio();
	// Get any game object if it currently exists.
	AudGameObjResource* GetAudioEmitter( AkGameObjectID emitterID );
	// Get the listener game object if it exists.
	AudListenerPtr GetListener();
	// Retreive a vector of all currently loaded soundbanks.
	const std::vector<std::wstring> GetLoadedSoundBanks();
	// Return Carbon Audio's current engine lifecycle state.
	AudioState GetState() const { return m_state.load( std::memory_order_acquire ); }
	// Return the lifecycle state as an integer for scripting layers.
	int GetStateValue() const { return static_cast<int>( GetState() ); }
	// Get the name of a SoundBank given its bank ID
	std::wstring GetSoundBankName( const AkBankID bankID );
	// Get info about currently loaded, loading or unloading SoundBanks.
	SoundBankStatus GetSoundBankStatus( const AkBankID bankID );
	// Get info about currently loaded, loading or unloading SoundBanks. Note: lookup by SoundBank name is slower than lookup by bank ID.
	SoundBankStatus GetSoundBankStatus( const std::wstring& soundBankName );
	// Asynchronosly request to load the given soundbank into memory if it can be found on disk.
	void LoadBank( const std::wstring& name );
	// Get info about a monitored audio parameter
	const MonitoredParameterInfo* GetParameterInfo( const std::wstring& audioParameterName );
	// Register an audio parameter to be monitored.
	void RegisterParameter( const std::wstring& audioParameterName );
	// Register a callback to keep track of if the user's current output device supports spatial audio.
	void RegisterAudioDeviceChangeCallback( const BlueScriptCallback callback );
	// Object registration
	void RegisterGameObject( AkGameObjectID gameObjID, AudGameObjResource * gameObj );
	// Remove a game object from the tracking map. Must be called before the object is destroyed.
	void RemoveCallbackGameObject( AkGameObjectID gameObjID );
	// Look up a game object by ID under lock.
	bool WithCallbackGameObject( AkGameObjectID gameObjID, std::function<void(AudGameObjResource*)> fn );
	// Register an event to be sent to Wwise after it is done loading. Only works with soundbanks in the SoundBankStatus::Loading state.
	void RegisterEventAfterSoundBankLoad( std::wstring & soundBankName, std::wstring & eventName, AudGameObjResource * emitter );
	// Set an RTPC not associated with a specific game object.
	bool SetGlobalRTPC( const std::wstring& rtpcName, float value );
	// Set a global state in Wwise.
	bool SetState( const std::wstring& stateGroup, const std::wstring& stateName );
	// Returns whether spatial audio geometry is enabled.
	bool GetSpatialAudioGeometryEnabled() const;
	// Enables or disables spatial audio geometry.
	void SetSpatialAudioGeometryEnabled( bool enabled );
	// Returns whether Spatial Audio rooms are enabled.
	bool GetSpatialAudioRoomsEnabled() const;
	// Enables or disables Spatial Audio rooms.
	void SetSpatialAudioRoomsEnabled( bool enabled );

	int GetGeometrySetsInWwise() const;
	int GetGeometryInstancesInWwise() const;
	int GetGeometryTrianglesInWwise() const;
	int GetGeometryInstancesRegistered() const;
	uint64_t GetGeometryInstanceSends() const;

	// How far the scene origin gets from Wwise's origin before Wwise's origin moves to it, see AudWorldFrame.
	double GetWorldRebaseDistance() const;
	void SetWorldRebaseDistance( double distance );
	// Times Wwise's origin moved to the scene origin.
	uint64_t GetWorldRebases() const;
	// The geometry instances sent to Wwise most often, one per line, for finding meshes that move on their own.
	std::string GetGeometrySendReport( int count ) const;

	// Returns whether geometry or rooms need Wwise Spatial Audio.
	bool UsesSpatialAudio() const;
	// Returns whether Wwise Spatial Audio is initialized.
	bool IsSpatialAudioInitialized() const { return m_spatialAudioInitialized; }
	// Returns whether rooms can be sent to Wwise.
	bool AreRoomsReady() const;
	// Returns the room manager.
	AudRoomManager& GetRoomManager() { return *m_roomManager; }
	// Set a single line-of-sight blockage ratio for an emitter [0.0, 1.0]. 0 = clear line of sight.
	bool SetEmitterLineOfSightBlockage( AkGameObjectID emitterID, float blockage );
	// Current, mid-fade occlusion value for an emitter. 0.0 if the emitter is clear or not tracked.
	float GetEmitterOcclusion( AkGameObjectID emitterID ) const;
	// Results of the last sightline pass, emitter id to blocked. See AudObstructionOcclusion::GetLastSightlineResults.
	const std::map<AkGameObjectID, bool>& GetLastSightlineResults() const;
	// Fade all obstruction/occlusion values back to clear.
	void ClearObstructionOcclusion();
	// Enable or disable game-driven obstruction/occlusion processing.
	bool GetObstructionOcclusionEnabled() const;
	void SetObstructionOcclusionEnabled( bool value );
	// How fast obstruction/occlusion values fade towards their targets, in units per second.
	float GetObstructionOcclusionFadeRate() const;
	void SetObstructionOcclusionFadeRate( float value );
	// The game's sightline query, or null if the game feeds blockage values itself. See IEveObstructionQuery2.h.
	IEveObstructionQuery2* GetObstructionQuery() const;
	void SetObstructionQuery( IEveObstructionQuery2* query );
	// Can be called to see if the current platform supports spatial audio.
	const bool SpatialAudioIsSupported();
	// Stop all currently playing sounds on all game objects.
	void StopAll();
	// Update audio engine settings, must be called before the audio engine is initialized in SetEnabled.
	void UpdateSettings( AudSettings * settings );
	// Asynchronously request to unload the given SoundBank from memory if it is currently loaded.
	void UnloadBank( const std::wstring& name );
	// Update the status of a particular SoundBank. If the status is SoundBankStatus::Loading then all events waiting for that SoundBank will be posted.
	void UpdateSoundBankStatus( const AkBankID bankID, const SoundBankStatus soundBankStatus );
	// Unregister a game object
	void UnregisterGameObject( AkGameObjectID gameObjID );
	// Remove a particular SoundBank from the map that keeps track of its status.
	void StopTrackingSoundBank( const AkBankID bankID );
	// Unregister an audio parameter from being monitored.
	void UnregisterParameter( const std::wstring& audioParameterName );
	// Disable audio culling and wake up all game objects so they can be managed only by Wwise.
	void DisableAudioCulling();
	// Enable audio culling and let audio2 manage which game objects to expose to Wwise.
	void EnableAudioCulling();
	// Reset audio culling settings to their default values.
	void ResetCullingSettings();
	// Start a Wwise profiler capture session
	AKRESULT StartProfilerCapture();
	// Stop the current Wwise profiler capture session
	AKRESULT StopProfilerCapture();
	// Returns state of the profiler capture
	bool IsProfilerCapturing() const;
	// Threads running Wwise's audio jobs next to its audio thread. 0 when AudSettings left them off.
	int GetJobWorkerThreadCount() const;
	// How many of those threads Wwise may use at once, 1 to the thread count.
	int GetJobWorkersActive() const;
	void SetJobWorkersActive( int value );
	// Worker requests from Wwise that those threads have served since audio initialized.
	long long GetJobWorkerRequestsServed() const;

	bool GetAudioCullingEnabled() const;
	bool GetAudioCullingEnabledProperty() const;

	// Debugging
	void DisableDebugDisplayAllEmitters();
	void EnableDebugDisplayAllEmitters();
	bool GetDebugDisplayAllEmitters();
	void LogPostEvent( AkGameObjectID emitterID, AkPlayingID playID, AkUniqueID eventID, const std::wstring& name );
	void LogExecuteActionOnPlayingID( AkGameObjectID emitterID, AkPlayingID playID, const std::wstring& action );
	void LogSetSwitch( AkGameObjectID emitterID, const std::wstring& group, const std::wstring& state );
	void LogSetState( const std::wstring& group, const std::wstring& state );
	void LogSetRTPC( AkGameObjectID emitterID, const std::wstring& name, float value, AkPlayingID playID = AK_INVALID_PLAYING_ID );

	// Wwise Callbacks
	static void AkPlatformProfilerPopTimer();
	static void AkPlatformProfilerPostmarker( AkPluginID in_uPluginID, const char* in_pszMarkerName );
	static void AkPlatformProfilerPushTimer( AkPluginID in_uPluginID, const char* in_pszZoneName );
	// Callback that is called right after audio is rendered every Wwise tick.
	static void GlobalCallbackEndRender( AK::IAkGlobalPluginContext * in_pContext, AkGlobalCallbackLocation in_eLocation, void* in_pCookie );

	// Debug
	std::vector<AudGameObjResource*> GetPrioritizedAudioEmitters();
	// Get the emitters that are currently awake (not culled) in the sound prioritization system. Built-in system objects (UI, music, listener) are excluded.
	std::vector<AudGameObjResource*> GetAwakeAudioEmitters();
	// The sound paths Wwise Spatial Audio currently has from every awake emitter to the listener, for drawing them.
	// One entry per path: emitter id, emitter x, y, z, the listener x, y, z Wwise found the path from, flags (1: the
	// emitter is playing, 2: the listener is in its range), diffraction [0, 1], transmission loss [0, 1], gain, node
	// count, then x, y, z and through-a-portal (1 or 0) for each node, the node nearest the listener first. Positions are
	// in the game's coordinates. An emitter Wwise has no path for gets one entry with a node count of -1: it has a clear
	// line to the listener, is out of range, or cannot be reached through any portal.
	std::vector<std::vector<double>> GetSoundPaths();
	// The edges sound can bend round in the geometry Wwise has within radius of a point, as Wwise places them, for
	// drawing: x, y, z of both ends of each edge, six values per edge, in the game's coordinates.
	std::vector<double> GetAudioGeometryEdges( float x, float y, float z, float radius );
	// Calls visitor for each awake emitter under the prioritization lock. Same exclusions as GetAwakeAudioEmitters.
	// Keep the visitor cheap, don't take audio locks in it and don't keep the pointer.
	template<typename Visitor>
	void ForEachAwakeAudioEmitter( Visitor&& visitor )
	{
		m_soundPrioritization->ForEachAwakeAudioObject( [&visitor]( IPrioritizedObject* obj )
		{
			if( !IsReservedGameObjectID( obj->GetID() ) )
			{
				visitor( static_cast<AudGameObjResource*>( obj ) );
			}
		} );
	}
#ifndef AK_OPTIMIZED
	// Get the event name for the given playingID and emitter.
	const std::wstring GetEventName( AkGameObjectID emitterID, AkPlayingID playingID );
#endif

private:
	// Compute a Wwise hash given a soundbank name.
	AkBankID ComputeWwiseHashForSoundBank( const std::wstring& soundBankName );
	// Initializes all parts of Wwise in the correct order.
	bool Init();
	// Initializes communcation with Wwise. This is only done if using the Profile flavor of the Wwise SDK.
	bool InitCommunication();
	// Initializes the low level IO for Wwise.
	bool InitLowLevel();
	// Initializes Wwise's music engine.
	bool InitMusic();
	// Initializes Wwise's sound engine.
	bool InitSound();
	// Initializes Wwise Spatial Audio.
	bool InitSpatialAudio();
	// Initializes Spatial Audio if needed and registers the listener with it.
	bool EnsureSpatialAudio();
	// Tick handler
	void Process();
	// Sends what was placed relative to the scene origin again when its offset to Wwise's origin moved.
	void FollowWorldFrame();
	// Registers audio2 for the tick handler.
	void RegisterForTicks();
	// Update Carbon Audio's lifecycle state.
	void SetAudioState( AudioState state ) { m_state.store( state, std::memory_order_release ); }
	// Terminates all Wwise modules.
	void Terminate();
	// Update all watched audio parameters with their current values in Wwise (if they exist).
	void UpdateMonitoredParameters();

	//*** Callbacks ***//
	// Used by the AudioDeviceStatusChangeCallback
	static std::atomic<size_t> s_lastLoggedDeviceHash;
	// A callback that is called whenever the audio device is changed.
	static void AudioDeviceStatusChangeCallback( AK::IAkGlobalPluginContext * in_pContext, AkUniqueID in_idAudioDeviceShareset, AkUInt32 in_idDeviceID, AkAudioDeviceEvent in_idEvent, AKRESULT in_AkResult );
	// The callback called by Wwise once a SoundBank has been attempted to load.
	static void LoadBankCallback( AkUInt32 in_bankID, const void* in_pInMemoryBankPtr, AKRESULT in_eLoadResult, void* in_pCookie );
	// The callback used by Wwise once it is done trying to unload a SoundBank
	static void UnloadBankCallback( AkUInt32 in_bankID, const void* in_pInMemoryBankPtr, AKRESULT in_eLoadResult, void* in_pCookie );

	friend class AudGameObjResource;

	// Determines whether Wwise tries to asynchronously open files. If false, the client will freeze while an audio asset is
	// downloaded on demand. Asynchronous opening does not freeze the client when using download on demand in conjunction
	// with .wem files (aka streaming) but .bnk files will still freeze the client while Wwise waits to open it.
	bool m_asyncOpen;
	// Signals whether Carbon Audio's spatial audio features are enabled. If the user currently doesn't have an active spatial audio endpoint then output will still be in stereo.
	bool m_spatialAudioEnabled;
	// Whether Wwise Spatial Audio is initialized.
	bool m_spatialAudioInitialized;
	mutable bool m_audioCullingEnabled;

	std::map<AkBankID, SoundBankInfo> m_soundBankInfoMap;
	CcpMutex m_soundBankMutex;
	// low level IO hook for Wwise
	LowLevelIOHook m_lowLevelIO;
	AudJobWorkerPool m_jobWorkers;
	int m_jobWorkersActive = 0;
	// Initialization settings for Wwise
	AudSettingsPtr m_settings;

	// A map of all currently monitored audio parameters in Wwise (e.g. RTPCs)
	std::map<std::wstring, MonitoredParameterInfo> m_monitoredParametersMap;
	CcpMutex m_moniteredParametersMapMutex;

	SoundPrioritization* m_soundPrioritization;
	SpatialAudioSettings* m_spatialAudioSettings;
	std::unique_ptr<AudObstructionOcclusion> m_obstructionOcclusion;
	std::unique_ptr<AudRoomManager> m_roomManager;

	//  Map of game objects, used to guard Wwise callbacks
	std::unordered_map<AkGameObjectID, AudGameObjResource*> m_callbackGameObjects;
	CcpMutex m_callbackGameObjectsMutex;

	// The AudWorldFrame offset generation the game objects in Wwise were last placed with.
	uint64_t m_placedOffsetGeneration;
	// Placements FollowWorldFrame() sends once it has released m_callbackGameObjectsMutex, kept to reuse the memory.
	std::vector<std::pair<AkGameObjectID, AkSoundPosition>> m_stalePlacements;

	// A boolean for the state of the profiler capture
	bool m_isProfilerCapturing;

	std::atomic<AudioState> m_state{ AudioState::Uninitialized };

#ifndef AK_OPTIMIZED
	// Wwise communication interface settings.
	AkCommSettings m_commSettings;
	// Tracks resource monitor callback registration across disable/enable.
	bool m_resourceMonitorCallbackRegistered;
	// Defines the Wwise resource monitor callback function
	static void ResourceMonitorCallback( const AkResourceMonitorDataSummary* in_pdataSummary );
#endif
	//Debug
	IAudActionLogPtr m_log;

	// Set from script once per session, exposed as "obstructionQuery". See IEveObstructionQuery2.h.
	// Weak so audio never keeps the ballpark alive after the game lets go of it.
	BlueWeakRef<IEveObstructionQuery2> m_obstructionQuery;



	//-----------------------------------------------------
	// Description:
	//   Delegate macros to forward getter/setter calls to
	//   the SoundPrioritization instance.
	//-----------------------------------------------------

#define DELEGATE_GETTER( ReturnType, MethodName )   \
	ReturnType MethodName() const                   \
	{                                               \
		return m_soundPrioritization->MethodName(); \
	}

#define DELEGATE_SETTER( ParamType, MethodName )    \
	void MethodName( ParamType value )              \
	{                                               \
		m_soundPrioritization->MethodName( value ); \
	}

	// Getters
	DELEGATE_GETTER( long long, GetOneShotWindow )
	DELEGATE_GETTER( float, GetPlaying2DWeight )
	DELEGATE_GETTER( float, GetPlayingEventsWeight )
	DELEGATE_GETTER( float, GetPlayingVitalSoundWeight )
	DELEGATE_GETTER( float, GetRangeWeight )
	DELEGATE_GETTER( float, GetUsedEmitterWeight )
	DELEGATE_GETTER( float, GetVisibleWeight )
	DELEGATE_GETTER( float, GetWaitingOneShotWeight )
	DELEGATE_GETTER( float, GetWeightMultiplier )
	DELEGATE_GETTER( int, GetMaxAwakeGameObjects )

	// Setters
	DELEGATE_SETTER( long long, SetOneShotWindow )
	DELEGATE_SETTER( float, SetPlaying2DWeight )
	DELEGATE_SETTER( float, SetPlayingEventsWeight )
	DELEGATE_SETTER( float, SetPlayingVitalSoundWeight )
	DELEGATE_SETTER( float, SetRangeWeight )
	DELEGATE_SETTER( float, SetUsedEmitterWeight )
	DELEGATE_SETTER( float, SetVisibleWeight )
	DELEGATE_SETTER( float, SetWaitingOneShotWeight )
	DELEGATE_SETTER( float, SetWeightMultiplier )
	DELEGATE_SETTER( int, SetMaxAwakeGameObjects )

// Undefine macros to prevent affecting code outside the AudManager class

#undef DELEGATE_GETTER
#undef DELEGATE_SETTER

public:
	//-----------------------------------------------------
	// Description:
	//   Delegate macros to forward getter/setter calls to
	//   the SpatialAudioSettings instance.
	//-----------------------------------------------------

#define DELEGATE_SA_GETTER( ReturnType, MethodName )         \
	ReturnType MethodName() const                            \
	{                                                        \
		return m_spatialAudioSettings->MethodName();          \
	}

#define DELEGATE_SA_SETTER( ParamType, MethodName )          \
	void MethodName( ParamType value )                       \
	{                                                        \
		m_spatialAudioSettings->MethodName( value );          \
	}

	// Getters
	DELEGATE_SA_GETTER( float, GetMovementThreshold )
	DELEGATE_SA_GETTER( int, GetNumberOfPrimaryRays )
	DELEGATE_SA_GETTER( int, GetMaxReflectionOrder )
	DELEGATE_SA_GETTER( int, GetMaxDiffractionOrder )
	DELEGATE_SA_GETTER( int, GetMaxDiffractionPaths )
	DELEGATE_SA_GETTER( int, GetMaxGlobalReflectionPaths )
	DELEGATE_SA_GETTER( int, GetMaxEmitterRoomAuxSends )
	DELEGATE_SA_GETTER( int, GetDiffractionOnReflectionsOrder )
	DELEGATE_SA_GETTER( float, GetMaxDiffractionAngleDegrees )
	DELEGATE_SA_GETTER( float, GetMaxPathLength )
	DELEGATE_SA_GETTER( float, GetCPULimitPercentage )
	DELEGATE_SA_GETTER( int, GetLoadBalancingSpread )
	DELEGATE_SA_GETTER( float, GetSmoothingConstantMs )
	DELEGATE_SA_GETTER( float, GetAdjacentRoomBleed )
	DELEGATE_SA_GETTER( int, GetMaxSoundPropagationDepth )
	DELEGATE_SA_GETTER( bool, GetEnableDiffractionAndTransmission )
	DELEGATE_SA_GETTER( bool, GetCalcEmitterVirtualPosition )
	DELEGATE_SA_GETTER( int, GetTransmissionOperation )
	DELEGATE_SA_GETTER( int, GetClusteringMinPoints )
	DELEGATE_SA_GETTER( float, GetClusteringMaxDistance )
	DELEGATE_SA_GETTER( float, GetClusteringDeadZoneDistance )
	DELEGATE_SA_GETTER( float, GetTransmissionLoss )
	DELEGATE_SA_GETTER( bool, GetEnableDiffraction )
	DELEGATE_SA_GETTER( bool, GetEnableDiffractionOnBoundaryEdges )
	DELEGATE_SA_GETTER( bool, GetGeometrySolid )
	DELEGATE_SA_GETTER( bool, GetGeometryPortalSubtraction )
	DELEGATE_SA_GETTER( float, GetGeometryMaxDistance )
	DELEGATE_SA_GETTER( int, GetGeometryMaxTriangles )

	// Setters
	DELEGATE_SA_SETTER( float, SetMovementThreshold )
	DELEGATE_SA_SETTER( int, SetNumberOfPrimaryRays )
	DELEGATE_SA_SETTER( int, SetMaxReflectionOrder )
	DELEGATE_SA_SETTER( int, SetMaxDiffractionOrder )
	DELEGATE_SA_SETTER( int, SetMaxDiffractionPaths )
	DELEGATE_SA_SETTER( int, SetMaxGlobalReflectionPaths )
	DELEGATE_SA_SETTER( int, SetMaxEmitterRoomAuxSends )
	DELEGATE_SA_SETTER( int, SetDiffractionOnReflectionsOrder )
	DELEGATE_SA_SETTER( float, SetMaxDiffractionAngleDegrees )
	DELEGATE_SA_SETTER( float, SetMaxPathLength )
	DELEGATE_SA_SETTER( float, SetCPULimitPercentage )
	DELEGATE_SA_SETTER( int, SetLoadBalancingSpread )
	DELEGATE_SA_SETTER( float, SetSmoothingConstantMs )
	DELEGATE_SA_SETTER( float, SetAdjacentRoomBleed )
	DELEGATE_SA_SETTER( int, SetMaxSoundPropagationDepth )
	DELEGATE_SA_SETTER( bool, SetEnableDiffractionAndTransmission )
	DELEGATE_SA_SETTER( bool, SetCalcEmitterVirtualPosition )
	DELEGATE_SA_SETTER( int, SetTransmissionOperation )
	DELEGATE_SA_SETTER( int, SetClusteringMinPoints )
	DELEGATE_SA_SETTER( float, SetClusteringMaxDistance )
	DELEGATE_SA_SETTER( float, SetClusteringDeadZoneDistance )
	DELEGATE_SA_SETTER( float, SetTransmissionLoss )
	DELEGATE_SA_SETTER( bool, SetEnableDiffraction )
	DELEGATE_SA_SETTER( bool, SetEnableDiffractionOnBoundaryEdges )
	DELEGATE_SA_SETTER( bool, SetGeometrySolid )
	DELEGATE_SA_SETTER( bool, SetGeometryPortalSubtraction )
	DELEGATE_SA_SETTER( float, SetGeometryMaxDistance )
	DELEGATE_SA_SETTER( int, SetGeometryMaxTriangles )

#undef DELEGATE_SA_GETTER
#undef DELEGATE_SA_SETTER
};

TYPEDEF_BLUECLASS( AudManager );

extern AudManager* g_audioManager;
extern BluePythonObject* g_audioManagerWrapper;

#endif
