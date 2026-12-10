// Copyright © 2009 CCP ehf.

#pragma once

#include "Audio2.h"
#include "AudParameter.h"
#include "AudWorldFrame.h"
#include "IPrioritizedObject.h"

#include <atomic>

struct Vector3;

// ------------------------------------------------------------------------
// Description:
//   Deals with all things related to a Wwise game object such as playing 
//	 sounds, stopping sounds, registering/unregistering, and setting 3d positions.
//   It is not meant to be exposed through Blue and rather to be built off of as 
//   a base class.
// SeeAlso:
//   AudEmitter, AudUIPlayer, AudListener 
// ------------------------------------------------------------------------
BLUE_CLASS( AudGameObjResource ) : public IInitialize
	                             , public IListNotify
								 , public INotify
	                             , public IPrioritizedObject
{
public:
	AudGameObjResource( IRoot* lockobj = NULL );
	virtual ~AudGameObjResource();

	EXPOSE_TO_BLUE();

	// IInitialized
	bool Initialize() override;
	// IListNotify
	void OnListModified( long event, ssize_t key, ssize_t key2, IRoot* value, const IList* theList ) override;
	// INotify
	virtual bool OnModified( Be::Var* value ) override;

	// AudGameObjResource
	void Initialize( const std::string& name, const std::wstring& prefix, const Vector3& position );
	// Send an event to be played on this game object.
	unsigned int PostEvent( const std::wstring& name, bool bypassPrefix = false, AkUInt32 additionalFlags = 0x0000 );
	/**
	 * @brief Sends an event whose External Source plays PCM from memory.
	 *
	 * The PCM is copied into a WEM that the audio engine holds until the event ends, so the caller can let go of it.
	 * Unlike PostEvent, it never plays the event later: if this game object is culled, audio is disabled or
	 * a SoundBank the event needs is not loaded, nothing is copied or held and 0 is returned.
	 * Played late, the audio would be out of place and its PCM would be held for an unknown time.
	 * For the same reason, culling stops the event instead of posting it again on wake.
	 *
	 * @param eventName The event to send. It plays the External Source called sourceName.
	 * @param sourceName The External Source's name in the Wwise project. Its Wwise ID is the source's cookie.
	 * @param pcm Interleaved signed 16-bit little-endian samples, with no WAV header.
	 * @param pcmSize Size of pcm in bytes.
	 * @param sampleRate Samples per second per channel.
	 * @param channels 1 for mono, 2 for stereo.
	 * @return A Wwise playing ID if the event was sent to the audio engine. Otherwise 0.
	 */
	unsigned int PostEventWithPcm( const std::wstring& eventName, const std::wstring& sourceName, const uint8_t* pcm, size_t pcmSize, int sampleRate, int channels );
	// Register a game object in Wwise.
	virtual void RegisterWwiseObject();
	/// @brief Fills placement with the last placement in offset's frame and counts it as sent, when it was sent with an older offset.
	/// @return True when placement was filled.
	bool TakeStalePlacement( const AudWorldFrame::Offset& offset, AkSoundPosition& placement );
	// Unregister a game object in Wwise.
	void UnregisterWwiseObject();
	// Seek on an event by using a percentage of its duration.
	bool SeekOnEventPercent( const unsigned int playingID, const float percentToSeek );
	//Seek on an event using milliseconds.
	bool SeekOnEventMs( const unsigned int playingID, const unsigned int msToSeek );
	// Set the attenuation scaling factor for all playing events on this game object.
	virtual bool SetAttenuationScalingFactor( float value );
	// Set a Wwise RTPC on this game object.
	bool SetRTPC( const std::wstring& rtpcName, float rtpcValue );
	// Set a Wwise switch on this game object.
	bool SetSwitch( const std::wstring& switchGroup, const std::wstring& switchState );
	// Stop all instances of the given event playing on this game object.
	bool StopEvent( const std::wstring& eventName, uint32_t fadeOutDuration = 1000 ); 
	// Stop the given playingID if it is playing on this game object.
	virtual void StopSound( AkPlayingID playingID, uint32_t fadeOutDuration = 1000 ); 
	// Break the given playingID if it is playing on this game object. Breaking a sound will stop any loops but allow one shots to finish playing.
	void BreakSound( AkPlayingID playingID, uint32_t fadeOutDuration = 1000 );
	// Stop all sounds playing on this audio game object.
	void StopAll(); 
	// Wake up a game object from being culled and put it back in Wwises purview.
	void Wake() override;
	// Cull a game object removing it from Wwises purview and doing minimal calcuations on our side.
	void Cull() override;
	// Calculate the weight of this game object in the culling system based on a number of factors.
	void CalculateCullingWeight(std::chrono::steady_clock::time_point now) override;
	// Whether this game object is culled or not.
	bool IsCulled() const override; 
	// Get the cumulative weight of this game object in the culling system.
	float GetCullingWeight() const override; 
	// Get the ID of this game object.
	AkGameObjectID GetID() const override;
	std::wstring GetEventName();
	// Get the current position of this game object.
	Vector3 GetPosition() const override;
	// Whether this game object has a valid world position.
	virtual bool HasUsableWorldPosition() const;
	// Get the effective front vector sent to Wwise.
	Vector3 GetFront() const;
	// Get the effective top vector sent to Wwise.
	Vector3 GetTop() const;
	// Set the squared length of the distance that this game object sits from the listener.
	void SetDistanceSqFromListener(float distanceSq) override;
	// Set the Wwise event to be sent to this game object when it is initialized.
	void SetEventName(const std::wstring& eventName);
	// Mute this game object so it doesn't play sounds. 
	void Mute();
	// Unmute this game object so it can play sounds again.
	void Unmute();
	// Whether or not this game object is currently muted.
	bool IsMuted();
	// Whether at least one voice is playing. Lock-free, safe from the audio tick.
	bool HasPlayingVoices() const;
	// Whether the listener is within attenuation range of what plays here. Same test as the culling weight.
	bool IsListenerInRange( const Vector3& listenerPosition ) const;
	// Whether a 2D sound is playing, which has no position to occlude.
	bool IsPlaying2DSound() const;
	// Whether a voice started after silence and its line of sight hasn't been checked yet.
	bool IsOcclusionOnsetPending() const;
	// Clears the onset flag and returns whether it was set.
	bool TakeOcclusionOnsetPending();
	// Sets the onset flag again, for when the check could not run this tick.
	void MarkOcclusionOnsetPending();
	// Set the ball this game object is mounted on. The sightline query skips that ball's geometry for it.
	void SetParentBall( IRoot* ball );
	// The ball this game object is mounted on, or null when it is free or the ball has gone away.
	IRoot* GetParentBall() const;


	// Callbacks
	virtual void EventFinishedCallback( AkEventCallbackInfo* cbInfo );

	// Functions to use for testing/debugging
	std::map<unsigned int, std::wstring> GetPlayingEvents();
	// Get the switches currently set on this game object.
	const std::map<std::wstring, std::wstring>& GetSwitches() const;
	// Force this game object to change it's culling state from awake to culled or vice versa.  You must call ReleaseForcedCullingState to get it to return to normal.
	void ForceCullingStateChange();
	// Return this game object to be controlled by the sound prioritization system. 
	void ReleaseForcedCullingState();

protected:
	struct Orientation
	{
		Orientation( const Vector3& front_, const Vector3& top_ );

		Vector3 front;
		Vector3 top;
	};

	// Force (front, top) into a valid orientation: unit length and mutually perpendicular,
	// keeping front's direction and snapping top square to it (Gram-Schmidt).
	static Orientation Orthonormalize( const Vector3& front, const Vector3& top );
	// Below this squared length, side is too short to normalize without float error swamping its direction.
	static constexpr float PARALLEL_SIN_SQ = 1e-6f;

	enum ActionTypes
	{
		Stop = AkActionOnEventType_Stop,
		Break = AkActionOnEventType_Break,
	};
	AudGameObjResource( AkGameObjectID gameObjID, IRoot* lockobj = NULL );
	// Records a new parent orientation, resolves it against any authored rotation, and applies the result.
	virtual int SetPlacementFromParent( const Vector3& front, const Vector3& top, const Vector3& position );
	// Applies an already-resolved effective orientation to this game object and pushes it to Wwise.
	int ApplyEffectivePlacement( const Vector3& front, const Vector3& top, const Vector3& position );
	/// @brief Sends the last placement to Wwise again, if it has one.
	void ResendPlacement();
	/// @brief Sends a scene-relative placement to Wwise in Wwise's frame.
	void SendPlacementToWwise( const Vector3& front, const Vector3& top, const Vector3& position );
	/// @brief Converts a scene-relative placement to Wwise's frame.
	AkSoundPosition ToWwisePlacement( const Vector3& front, const Vector3& top, const Vector3& position, const AkVector64& sceneToWwise ) const;
	/// @brief Converts a right-handed placement to Wwise's left-handed one.
	virtual void ConvertPlacementToWwise( AkSoundPosition& lh, const AkSoundPosition& rh ) const;
	// Prepend an event prefix if one exists on the given event.
	std::wstring PrepareEvent( const std::wstring& event, bool bypassPrefix );
	// Propagate any wwise callbacks received for this game object.
	static void PropagateWwiseCallback( AkCallbackType in_eType, AkEventCallbackInfo* in_pEventInfo, void* in_pCallbackInfo, void* in_pCookie );
	// Callback for events playing in-memory PCM. Does what PropagateWwiseCallback does, then frees the PCM at the end of the event.
	// Its cookie is the AudPcmSourceBuffers, not the game object, so it still frees the PCM after the game object is gone.
	static void PcmSourceCallback( AkCallbackType in_eType, AkEventCallbackInfo* in_pEventInfo, void* in_pCallbackInfo, void* in_pCookie );
	// Execute the given action on a playing ID if it is playing on this game object.
	bool ExecuteActionOnPlayingID( const AkPlayingID playingID, const ActionTypes action, uint32_t fadeOutDuration = 1000 );
	// Mark an explicit stop/break request so culling does not treat it as a loop that should resume on wake.
	void MarkPlayingIDStoppedByRequest( AkPlayingID playingID );
	// Apply static data relationships for events stopped by the given event.
	void ApplyEventStopRelationships( const std::wstring& stoppingEventName );
	// Calculates and updates sound prioritization attributes that are determined by currently playing events or events that will play on wake.
	void UpdateEventSoundPrioritizationAttributes();
	// Whether any voice is playing that has not been asked to stop. The caller holds m_mutex.
	bool HasLiveVoiceLocked() const;
	// Update the max attenuation radius of this game object if the given event's radius is larger than the current value.
	void UpdateMaxAttenuationRadiusForEvent( const std::wstring& eventName );
	// Get the max attenuation radius, squared. The scaling factor of this game object will also be taken into account.
	float GetMaxAttenuationRadius() const;

	AkGameObjectID m_ID;
	std::string m_name;
	std::wstring m_eventPrefix;
	// The Wwise event name to you want to play on this game object when it is first loaded.
	std::wstring m_eventName;
	PAudParameterVector m_parameters;
	Vector3 m_position;
	// The ball this game object is mounted on, held weakly so audio never keeps a ball alive. Main thread only.
	BlueWeakRef<IRoot> m_parentBall;
	Orientation m_parentOrientation;
	Orientation m_effectiveOrientation;
	uint64_t m_placedOffsetGeneration = 0;
	Quaternion m_authoredRotation;
	// Whether this game object is currently registered with Wwise.
	bool m_gameObjRegistered;
	// Whether this game object is culled or not.
	bool m_culled;
	// Whether this game object is visible to the camera.
	bool m_isVisible;
	// Signals whether the listener is in range of sounds playing on this game object.
	bool m_listenerInRange;
	// Signals whether this game object is active (a.k.a. has had any events be sent to it).
	bool m_isUsed;
	// Signals whether a 2d sound is being played on this game object.
	bool m_playing2DSound;
	// Signals that this game object is playing a sound considered vital 
	bool m_playingVitalSound;
	// Signals whether the current culling state of this game object (e.g. culled or awake) should be forced to stay this way. Used for debug purposes.
	bool m_forceCullingState;
	// Signals whether this audio emitter is currently muted or not.
	bool m_muted;
	// Set once the game has pushed a real position via SetPosition.
	bool m_hasReceivedPosition;
	// The distance of this game object from the listener.
	float m_distanceSqFromListener;
	// Any additional weight you want this game object to have in the culling system. Can be from 0.0 to infinity. The higher the value the less likely it is to be culled.
	float m_additionalCullingWeight;
	// The cumulative culling weight of this game object. The lower it is the more likely it is to not be culled.
	float m_cumulativeWeight;
	// The Wwise scaling factor for this game object.
	float m_scalingFactor;
	// The max attenuation radius this game object has.
	float m_maxAttenuationRadiusSq;
	// Events waiting to play on this game object when it wakes up from being culled.
	std::set<std::wstring> m_eventsOnWake;
	// Playing IDs that have been explicitly stopped but have not received their Wwise end callback yet.
	std::set<AkPlayingID> m_pendingStoppedPlayingIDs;
	// Playing IDs that culling must stop rather than post again on wake, such as events playing PCM from memory.
	std::set<AkPlayingID> m_nonReplayablePlayingIDs;
	// Currently playing events on this game object.
	std::map<unsigned int, std::wstring> m_playingEvents;
	// Keeps track of RTPCs sent to this game object.
	std::map<std::wstring, float> m_rtpcValues;
	// Keeps track of switches sent to this game object.
	std::map<std::wstring, std::wstring> m_switchValues;
	// A one shot event sent to this game object while it was culled. 
	std::pair<std::chrono::steady_clock::time_point, std::wstring> m_waitingOneShotInRange;
	// Lock-free mirror of !m_playingEvents.empty(), so the sightline pass can read it without m_mutex.
	std::atomic<bool> m_hasPlayingVoices{ false };
	// Set when a voice starts after silence so the sightline pass checks it before the first buffer plays.
	// Cleared when the last voice ends.
	std::atomic<bool> m_occlusionOnsetPending{ false };

	// A mutex to be used when working with m_playingEvents, m_pendingStoppedPlayingIDs, m_nonReplayablePlayingIDs and m_eventsOnWake as they are accessed in different threads.
	CcpMutex m_mutex;

private:
	enum class SoundBankReadiness { Loaded, Loading, Unavailable };
	// Whether every SoundBank an event needs is loaded. If one is still loading, loadingSoundBank is set to it.
	// Logs why if the event can't be played at all.
	SoundBankReadiness CheckSoundBanksForEvent( const std::wstring& fullEventName, std::wstring& loadingSoundBank ) const;
	// Bookkeeping after an event has been posted to Wwise. Call with m_mutex held, so its AK_EndOfEvent can't be handled before the event is recorded.
	// replayable is false for events that culling must stop rather than post again on wake.
	void RecordPostedEventLocked( const std::wstring& fullEventName, AkUniqueID eventID, AkPlayingID playingID, bool replayable );
	// Updates what this game object knows about the events sent to it: attenuation radius, 2D and vital sounds.
	void NoteEventUsedLocked( const std::wstring& fullEventName );
	bool HasAuthoredRotation() const;
	Orientation GetEffectiveOrientation() const;
	void RefreshPlacementFromRotation();
};

TYPEDEF_BLUECLASS( AudGameObjResource );
