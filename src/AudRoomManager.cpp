////////////////////////////////////////////////////////////
//
// Creator: Phevos Rinis
// Creation Date: Sep 2026
// Copyright (c) 2026 Fenris Creations
//

#include "stdafx.h"
#include "AudRoomManager.h"

#include "AudManager.h"
#include "AudPortal.h"
#include "AudRoom.h"
#include "AudStaticDataRepository.h"
#include "AudWorldFrame.h"
#include "Utilities.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

static CcpLogChannel_t s_ch = CCP_LOG_DEFINE_CHANNEL( "AudRoomManager" );

namespace
{
	/// Unit cube [-0.5, 0.5]^3, the same in right- and left-handed space.
	const AkVertex CUBE_VERTICES[8] =
	{
		AkVertex( -0.5f, -0.5f, -0.5f ),
		AkVertex(  0.5f, -0.5f, -0.5f ),
		AkVertex(  0.5f,  0.5f, -0.5f ),
		AkVertex( -0.5f,  0.5f, -0.5f ),
		AkVertex( -0.5f, -0.5f,  0.5f ),
		AkVertex(  0.5f, -0.5f,  0.5f ),
		AkVertex(  0.5f,  0.5f,  0.5f ),
		AkVertex( -0.5f,  0.5f,  0.5f ),
	};

	const AkTriangle CUBE_TRIANGLES[12] =
	{
		AkTriangle( 0, 1, 2, 0 ), AkTriangle( 0, 2, 3, 0 ),
		AkTriangle( 4, 6, 5, 0 ), AkTriangle( 4, 7, 6, 0 ),
		AkTriangle( 0, 5, 1, 0 ), AkTriangle( 0, 4, 5, 0 ),
		AkTriangle( 3, 2, 6, 0 ), AkTriangle( 3, 6, 7, 0 ),
		AkTriangle( 0, 3, 7, 0 ), AkTriangle( 0, 7, 4, 0 ),
		AkTriangle( 1, 5, 6, 0 ), AkTriangle( 1, 6, 2, 0 ),
	};
}

namespace
{
	/// Updates in a row a portal can have the same room on both sides before it is reported.
	constexpr int PORTAL_SAME_ROOM_WARNING_TICKS = 30;
	/// Updates in a row new rooms must be found at a portal's faces before they replace the rooms in Wwise.
	constexpr int PORTAL_ROOM_CHANGE_TICKS = 3;
	/// Smallest adjacent room bleed sent to Wwise, which needs it above zero.
	constexpr float MIN_ADJACENT_ROOM_BLEED = 1e-3f;
	/// Unit box Z where a portal looks up its rooms, a quarter of its depth past each face.
	constexpr float PORTAL_ROOM_LOOKUP_Z = 0.75f;
	constexpr double TRINITY_BOX_DEADBAND = 0.01;
	constexpr double BOX_PUSH_SLACK = 4.0 * TRINITY_BOX_DEADBAND;

	double BoxStillDistance( const Matrix& sceneBox )
	{
		return std::max( AudWorldFrame::StillDistance( sceneBox ), BOX_PUSH_SLACK );
	}

	/**
	 * @brief Compares positions with the given tolerance.
	 *
	 * @return True when they are no further apart than still.
	 */
	bool PositionsNearlyEqual( const AkVector64& a, const AkVector64& b, AkReal64 still )
	{
		return ( Ak3DVector64( a ) - Ak3DVector64( b ) ).Length() <= still;
	}

	/**
	 * @brief Compares orientations with a small tolerance for float errors.
	 *
	 * @return True when every axis is within the tolerance.
	 */
	bool OrientationsNearlyEqual( const AkVector& a, const AkVector& b )
	{
		constexpr float epsilon = 1e-4f;
		return std::fabs( a.X - b.X ) <= epsilon && std::fabs( a.Y - b.Y ) <= epsilon && std::fabs( a.Z - b.Z ) <= epsilon;
	}

	/**
	 * @brief Compares every parameter SetRoom uses.
	 *
	 * @return True when SetRoom would not change anything.
	 */
	bool RoomParamsEqual( const AkRoomParams& a, const AkRoomParams& b )
	{
		return OrientationsNearlyEqual( a.Front, b.Front )
			&& OrientationsNearlyEqual( a.Up, b.Up )
			&& a.ReverbAuxBus == b.ReverbAuxBus
			&& a.ReverbLevel == b.ReverbLevel
			&& a.TransmissionLoss == b.TransmissionLoss
			&& a.RoomGameObj_AuxSendLevelToSelf == b.RoomGameObj_AuxSendLevelToSelf
			&& a.GeometryInstanceID == b.GeometryInstanceID
			&& a.RoomPriority == b.RoomPriority
			&& a.DistanceBehavior == b.DistanceBehavior
			&& a.RoomGameObj_KeepRegistered == b.RoomGameObj_KeepRegistered;
	}

	/**
	 * @brief Compares every parameter SetPortal uses.
	 *
	 * @return True when SetPortal would not change anything.
	 */
	bool PortalParamsEqual( const AkPortalParams& a, const AkPortalParams& b, AkReal64 still )
	{
		return PositionsNearlyEqual( a.Transform.Position(), b.Transform.Position(), still )
			&& OrientationsNearlyEqual( a.Transform.OrientationFront(), b.Transform.OrientationFront() )
			&& OrientationsNearlyEqual( a.Transform.OrientationTop(), b.Transform.OrientationTop() )
			&& a.Extent.halfWidth == b.Extent.halfWidth
			&& a.Extent.halfHeight == b.Extent.halfHeight
			&& a.Extent.halfDepth == b.Extent.halfDepth
			&& a.FrontRoom == b.FrontRoom
			&& a.BackRoom == b.BackRoom
			&& a.AdjacentRoomBleed == b.AdjacentRoomBleed
			&& a.bEnabled == b.bEnabled;
	}

	bool InstanceParamsEqual( const AkGeometryInstanceParams& a, const AkGeometryInstanceParams& b, AkReal64 still )
	{
		return PositionsNearlyEqual( a.PositionAndOrientation.Position(), b.PositionAndOrientation.Position(), still )
			&& OrientationsNearlyEqual( a.PositionAndOrientation.OrientationFront(), b.PositionAndOrientation.OrientationFront() )
			&& OrientationsNearlyEqual( a.PositionAndOrientation.OrientationTop(), b.PositionAndOrientation.OrientationTop() )
			&& a.Scale.X == b.Scale.X
			&& a.Scale.Y == b.Scale.Y
			&& a.Scale.Z == b.Scale.Z
			&& a.GeometrySetID == b.GeometrySetID
			&& a.UseForReflectionAndDiffraction == b.UseForReflectionAndDiffraction
			&& a.BypassPortalSubtraction == b.BypassPortalSubtraction
			&& a.IsSolid == b.IsSolid;
	}
}

AudRoomManager::AudRoomManager( AudManager* audioManager ) :
	m_audioManager( audioManager ),
	m_cubeSent( false ),
	m_outdoorConfigured( false ),
	m_outdoorReverbLevel( 1.0f ),
	m_assignmentsDirty( false ),
	m_placedOffsetGeneration( 0 ),
	m_roomsInWwise( 0 ),
	m_pendingRoomTones( 0 ),
	m_mutex( "AudRoomManager", "m_mutex" )
{
}

AudRoomManager::~AudRoomManager()
{
}

AkUInt64 AudRoomManager::GeometryInstanceIDForRoom( const AudRoom& room )
{
	return room.GetRoomID() | ROOM_SPATIAL_ID_TAG;
}

void AudRoomManager::RegisterRoom( AudRoom* room )
{
	CcpAutoMutex lock( m_mutex );
	m_rooms[room->GetRoomID()] = room;
}

void AudRoomManager::UnregisterRoom( AudRoom* room )
{
	CcpAutoMutex lock( m_mutex );
	RemoveLocked( *room );
	m_rooms.erase( room->GetRoomID() );
}

size_t AudRoomManager::GetRoomCount() const
{
	CcpAutoMutex lock( m_mutex );
	return m_rooms.size();
}

size_t AudRoomManager::GetTrackedGameObjectCount() const
{
	CcpAutoMutex lock( m_mutex );
	return m_trackedObjects.size();
}

std::string AudRoomManager::GetOutdoorReverbAuxBus() const
{
	CcpAutoMutex lock( m_mutex );
	return m_outdoorReverbAuxBus;
}

void AudRoomManager::SetOutdoorReverbAuxBus( const std::string& auxBus )
{
	CcpAutoMutex lock( m_mutex );
	if( m_outdoorReverbAuxBus != auxBus )
	{
		m_outdoorReverbAuxBus = auxBus;
		m_outdoorConfigured = false;
	}
}

float AudRoomManager::GetOutdoorReverbLevel() const
{
	CcpAutoMutex lock( m_mutex );
	return m_outdoorReverbLevel;
}

void AudRoomManager::SetOutdoorReverbLevel( float level )
{
	CcpAutoMutex lock( m_mutex );
	const float clamped = std::clamp( level, 0.0f, 1.0f );
	if( m_outdoorReverbLevel != clamped )
	{
		m_outdoorReverbLevel = clamped;
		m_outdoorConfigured = false;
	}
}

void AudRoomManager::UpdateGameObjectPosition( AkGameObjectID gameObjectID, const Vector3& position )
{
	if( m_roomsInWwise.load( std::memory_order_acquire ) == 0 )
	{
		return;
	}

	CcpAutoMutex lock( m_mutex );
	if( m_roomsInWwise.load( std::memory_order_relaxed ) == 0 )
	{
		return;
	}

	TrackedGameObject& tracked = m_trackedObjects[gameObjectID];
	tracked.position = position;
	AssignLocked( gameObjectID, tracked );
}

void AudRoomManager::ForgetGameObject( AkGameObjectID gameObjectID )
{
	CcpAutoMutex lock( m_mutex );
	m_trackedObjects.erase( gameObjectID );
}

void AudRoomManager::Update()
{
	CcpAutoMutex lock( m_mutex );
	if( m_audioManager == nullptr || !m_audioManager->AreRoomsReady() )
	{
		return;
	}

	EnsureOutdoorRoomConfigured();

	if( m_pendingRoomTones > 0 )
	{
		for( auto& entry : m_rooms )
		{
			AudRoom& room = *entry.second;
			if( room.m_roomTonePending )
			{
				const std::wstring eventName = room.m_postedRoomTone;
				PostRoomToneLocked( room, eventName );
			}
		}
	}

	const AudWorldFrame::Offset offset = AudWorldFrame::Get().GetOffset();
	if( offset.generation != m_placedOffsetGeneration )
	{
		m_placedOffsetGeneration = offset.generation;
		for( auto& entry : m_rooms )
		{
			AudRoom& room = *entry.second;
			if( room.m_sentToWwise && !PlaceRoomLocked( room, offset.sceneToWwise ) )
			{
				RemoveLocked( room );
			}
		}
	}

	SyncPortalsLocked( offset );

	if( !m_assignmentsDirty )
	{
		return;
	}

	m_assignmentsDirty = false;
	for( auto& entry : m_trackedObjects )
	{
		AssignLocked( entry.first, entry.second );
	}
}

AkUInt64 AudRoomManager::ResolveRoomLocked( const Vector3& position ) const
{
	const AudRoom* best = nullptr;
	for( const auto& entry : m_rooms )
	{
		const AudRoom* room = entry.second;
		if( !room->m_sentToWwise || !room->GetBox().ContainsPoint( position ) )
		{
			continue;
		}

		const float priority = room->m_sentRoomParams.RoomPriority;
		const float bestPriority = best != nullptr ? best->m_sentRoomParams.RoomPriority : 0.0f;
		if( best == nullptr
			|| priority > bestPriority
			|| ( priority == bestPriority && room->GetBox().GetVolume() < best->GetBox().GetVolume() ) )
		{
			best = room;
		}
	}

	return best != nullptr ? best->GetRoomID() : OUTDOOR_ROOM_ID;
}

void AudRoomManager::AssignLocked( AkGameObjectID gameObjectID, TrackedGameObject& tracked )
{
	if( m_audioManager == nullptr || !m_audioManager->AreRoomsReady() )
	{
		return;
	}

	const AkUInt64 roomID = ResolveRoomLocked( tracked.position );

	if( tracked.assigned && tracked.roomID == roomID )
	{
		return;
	}

	if( !tracked.assigned && roomID == OUTDOOR_ROOM_ID )
	{
		return;
	}

	const AKRESULT result = AK::SpatialAudio::SetGameObjectInRoom( gameObjectID, AkRoomID( roomID ) );
	if( result != AK_Success )
	{
		CCP_LOGWARN_CH( s_ch, "Failed to set room %llu on game object %llu, AKRESULT: %d", roomID, gameObjectID, result );
		return;
	}

	tracked.assigned = true;
	tracked.roomID = roomID;
}

bool AudRoomManager::EnsureSharedCubeGeometry()
{
	if( m_cubeSent )
	{
		return true;
	}

	AkAcousticSurface surface;
	surface.strName = "AudRoomCube";
	surface.textureID = AK_INVALID_UNIQUE_ID;
	surface.transmissionLoss = 1.0f;

	AkGeometryParams params;
	params.Vertices = const_cast<AkVertex*>( CUBE_VERTICES );
	params.NumVertices = static_cast<AkVertIdx>( std::size( CUBE_VERTICES ) );
	params.Triangles = const_cast<AkTriangle*>( CUBE_TRIANGLES );
	params.NumTriangles = static_cast<AkTriIdx>( std::size( CUBE_TRIANGLES ) );
	params.Surfaces = &surface;
	params.NumSurfaces = 1;
	params.EnableDiffraction = false;
	params.EnableDiffractionOnBoundaryEdges = false;

	AKRESULT result = AK::SpatialAudio::SetGeometry( SHARED_CUBE_GEOMETRY_SET_ID, params );
	if( result != AK_Success )
	{
		CCP_LOGERR_CH( s_ch, "Failed to set the shared room geometry, AKRESULT: %d", result );
		return false;
	}

	m_cubeSent = true;
	return true;
}

void AudRoomManager::ReleaseSharedCubeGeometry()
{
	if( !m_cubeSent )
	{
		return;
	}

	AK::SpatialAudio::RemoveGeometry( SHARED_CUBE_GEOMETRY_SET_ID );
	m_cubeSent = false;
}

bool AudRoomManager::EnsureOutdoorRoomConfigured()
{
	if( m_outdoorConfigured )
	{
		return true;
	}

	AkAuxBusID reverbAuxBus = AK_INVALID_AUX_ID;
	if( !m_outdoorReverbAuxBus.empty() )
	{
		reverbAuxBus = AK::SoundEngine::GetIDFromString( m_outdoorReverbAuxBus.c_str() );
	}

	m_outdoorConfigured = SendOutdoorRoomLocked( reverbAuxBus, m_outdoorReverbLevel );
	return m_outdoorConfigured;
}

bool AudRoomManager::SendOutdoorRoomLocked( AkAuxBusID reverbAuxBus, float reverbLevel )
{
	AkRoomParams params;
	params.TransmissionLoss = 0.0f;
	params.ReverbAuxBus = reverbAuxBus;
	params.ReverbLevel = reverbLevel;
	params.RoomGameObj_KeepRegistered = false;
	params.GeometryInstanceID = AkGeometryInstanceID();

	AKRESULT result = AK::SpatialAudio::SetRoom( AkRoomID( OUTDOOR_ROOM_ID ), params, "Outdoors" );
	if( result != AK_Success )
	{
		CCP_LOGERR_CH( s_ch, "Failed to configure the outdoor room, AKRESULT: %d", result );
		return false;
	}
	return true;
}

void AudRoomManager::PushLocked( AudRoom& room )
{
	if( !room.IsEnabled() || !room.GetBox().IsUsable() )
	{
		RemoveLocked( room );
		return;
	}

	if( m_audioManager == nullptr || !m_audioManager->AreRoomsReady() )
	{
		return;
	}

	if( !EnsureSharedCubeGeometry() || !EnsureOutdoorRoomConfigured() )
	{
		return;
	}

	const AkUInt64 instanceID = GeometryInstanceIDForRoom( room );

	if( !PlaceRoomLocked( room, AudWorldFrame::Get().GetOffset().sceneToWwise ) )
	{
		RemoveLocked( room );
		return;
	}

	const std::wstring roomTone = StringUtils::trim( room.GetRoomToneEvent() );
	if( room.m_postedRoomTone != roomTone )
	{
		StopRoomToneLocked( room );
	}

	AkRoomParams roomParams;
	roomParams.Front = room.m_sentInstanceParams.PositionAndOrientation.OrientationFront();
	roomParams.Up = room.m_sentInstanceParams.PositionAndOrientation.OrientationTop();
	roomParams.ReverbAuxBus = room.GetReverbAuxBus().empty()
		? AK_INVALID_AUX_ID
		: AK::SoundEngine::GetIDFromString( room.GetReverbAuxBus().c_str() );
	roomParams.ReverbLevel = std::clamp( room.GetReverbLevel(), 0.0f, 1.0f );
	roomParams.TransmissionLoss = std::clamp( room.GetTransmissionLoss(), 0.0f, 1.0f );
	roomParams.RoomGameObj_AuxSendLevelToSelf = std::clamp( room.GetAuxSendLevelToSelf(), 0.0f, 1.0f );
	roomParams.RoomGameObj_KeepRegistered = room.GetKeepRegistered() || !roomTone.empty();
	roomParams.GeometryInstanceID = instanceID;
	roomParams.RoomPriority = room.GetPriority();

	const bool firstSend = !room.m_sentToWwise;
	const bool roomChanged = firstSend
		|| !RoomParamsEqual( roomParams, room.m_sentRoomParams )
		|| room.GetName() != room.m_sentName;

	if( roomChanged )
	{
		const AKRESULT result = AK::SpatialAudio::SetRoom( room.GetRoomID(), roomParams, room.GetName().c_str() );
		if( result != AK_Success )
		{
			CCP_LOGERR_CH( s_ch, "Failed to set room '%s' (%llu), AKRESULT: %d",
				room.GetName().c_str(), room.GetRoomID(), result );
			if( firstSend )
			{
				AK::SpatialAudio::RemoveGeometryInstance( instanceID );
			}
			return;
		}

		room.m_sentRoomParams = roomParams;
		room.m_sentName = room.GetName();
	}

	if( firstSend )
	{
		m_roomsInWwise.fetch_add( 1, std::memory_order_release );

		if( room.GetReverbAuxBus().empty() )
		{
			CCP_LOG_CH( s_ch, "Room '%s' (%llu) sent to Wwise without a reverb aux bus.", room.GetName().c_str(), room.GetRoomID() );
		}
		else
		{
			CCP_LOG_CH( s_ch, "Room '%s' (%llu) sent to Wwise, reverb aux bus '%s' -> %u.",
				room.GetName().c_str(), room.GetRoomID(), room.GetReverbAuxBus().c_str(), roomParams.ReverbAuxBus );
		}
	}

	if( !roomTone.empty() && room.m_postedRoomTone != roomTone )
	{
		PostRoomToneLocked( room, roomTone );
	}

	room.m_sentToWwise = true;
	m_assignmentsDirty = true;
}

bool AudRoomManager::PlaceRoomLocked( AudRoom& room, const AkVector64& sceneToWwise )
{
	const Matrix sceneBox = room.GetBox().GetUnitBoxToWorld();

	AkGeometryInstanceParams instanceParams;
	instanceParams.PositionAndOrientation = RH2LH::convertTransform( sceneBox, sceneToWwise );
	instanceParams.Scale = RH2LH::extractScale( sceneBox );
	instanceParams.GeometrySetID = SHARED_CUBE_GEOMETRY_SET_ID;
	instanceParams.UseForReflectionAndDiffraction = false;
	instanceParams.BypassPortalSubtraction = false;
	instanceParams.IsSolid = false;

	const AkReal64 still = BoxStillDistance( sceneBox );
	if( room.m_sentToWwise && InstanceParamsEqual( instanceParams, room.m_sentInstanceParams, still ) )
	{
		return true;
	}
	if( room.m_instanceRefused && InstanceParamsEqual( instanceParams, room.m_refusedInstanceParams, still ) )
	{
		return false;
	}

	const AKRESULT result = AK::SpatialAudio::SetGeometryInstance( GeometryInstanceIDForRoom( room ), instanceParams );
	if( result != AK_Success )
	{
		CCP_LOGERR_CH( s_ch, "Failed to set geometry instance for room '%s' (%llu), AKRESULT: %d",
			room.GetName().c_str(), room.GetRoomID(), result );
		room.m_instanceRefused = true;
		room.m_refusedInstanceParams = instanceParams;
		return false;
	}
	room.m_instanceRefused = false;
	room.m_sentInstanceParams = instanceParams;
	return true;
}

void AudRoomManager::RemoveLocked( AudRoom& room )
{
	if( !room.m_sentToWwise )
	{
		return;
	}

	StopRoomToneLocked( room );

	room.m_sentToWwise = false;
	m_assignmentsDirty = true;
	RemovePortalsConnectedToLocked( room.GetRoomID() );
	const bool lastRoom = m_roomsInWwise.fetch_sub( 1, std::memory_order_acq_rel ) == 1;
	const bool soundEngineUp = AK::SoundEngine::IsInitialized();

	if( soundEngineUp )
	{
		for( auto& entry : m_trackedObjects )
		{
			TrackedGameObject& tracked = entry.second;
			if( tracked.assigned && tracked.roomID == room.GetRoomID() )
			{
				AK::SpatialAudio::UnsetGameObjectInRoom( entry.first );
				tracked.assigned = false;
			}
		}

		AK::SpatialAudio::RemoveRoom( room.GetRoomID() );
		AK::SpatialAudio::RemoveGeometryInstance( GeometryInstanceIDForRoom( room ) );
	}

	if( lastRoom )
	{
		if( soundEngineUp )
		{
			for( const auto& entry : m_trackedObjects )
			{
				if( entry.second.assigned )
				{
					AK::SpatialAudio::UnsetGameObjectInRoom( entry.first );
				}
			}
		}
		m_trackedObjects.clear();
	}
}

void AudRoomManager::StopRoomToneLocked( AudRoom& room )
{
	if( room.m_roomTonePlayingID != AK_INVALID_PLAYING_ID && AK::SoundEngine::IsInitialized() )
	{
		AK::SoundEngine::StopPlayingID( room.m_roomTonePlayingID );
	}
	room.m_roomTonePlayingID = AK_INVALID_PLAYING_ID;

	if( room.m_roomTonePending )
	{
		room.m_roomTonePending = false;
		--m_pendingRoomTones;
	}
	room.m_postedRoomTone.clear();
}

void AudRoomManager::PostRoomToneLocked( AudRoom& room, const std::wstring& eventName )
{
	room.m_postedRoomTone = eventName;

	if( g_staticDataRepository == nullptr )
	{
		CCP_LOGERR_CH( s_ch, "Room '%s' (%llu): room tone %S cannot play without the static data repository.",
			room.GetName().c_str(), room.GetRoomID(), eventName.c_str() );
		return;
	}

	const std::vector<std::wstring>& soundBanks = g_staticDataRepository->SoundBanksRequiredForEvent( eventName );
	if( soundBanks.empty() )
	{
		CCP_LOGERR_CH( s_ch, "Room '%s' (%llu): room tone %S is not in any SoundBank.",
			room.GetName().c_str(), room.GetRoomID(), eventName.c_str() );
		return;
	}

	for( const std::wstring& soundBank : soundBanks )
	{
		const SoundBankStatus status = m_audioManager->GetSoundBankStatus( soundBank );
		if( status != SoundBankStatus::LOADED )
		{
			if( !room.m_roomTonePending )
			{
				room.m_roomTonePending = true;
				++m_pendingRoomTones;
				if( status != SoundBankStatus::LOADING )
				{
					CCP_LOGWARN_CH( s_ch, "Room '%s' (%llu): room tone %S waits for SoundBank %S, which is not loaded.",
						room.GetName().c_str(), room.GetRoomID(), eventName.c_str(), soundBank.c_str() );
				}
			}
			return;
		}
	}

	if( room.m_roomTonePending )
	{
		room.m_roomTonePending = false;
		--m_pendingRoomTones;
	}

	const AkGameObjectID roomGameObjectID = AkRoomID( room.GetRoomID() ).AsGameObjectID();
	const AkUniqueID eventID = g_staticDataRepository->GetEventID( eventName );
	room.m_roomTonePlayingID = AK::SoundEngine::PostEvent( eventID, roomGameObjectID );
	m_audioManager->LogPostEvent( roomGameObjectID, room.m_roomTonePlayingID, eventID, eventName );

	if( room.m_roomTonePlayingID == AK_INVALID_PLAYING_ID )
	{
		CCP_LOGERR_CH( s_ch, "Room '%s' (%llu): room tone %S failed to play even though its SoundBanks are loaded.",
			room.GetName().c_str(), room.GetRoomID(), eventName.c_str() );
	}
}

void AudRoomManager::Push( AudRoom& room )
{
	CcpAutoMutex lock( m_mutex );
	PushLocked( room );
}

void AudRoomManager::Remove( AudRoom& room )
{
	CcpAutoMutex lock( m_mutex );
	RemoveLocked( room );
}

void AudRoomManager::SetTransform( AudRoom& room, const Matrix& unitBoxToWorld )
{
	CcpAutoMutex lock( m_mutex );
	room.ApplyTransform( unitBoxToWorld );
	PushLocked( room );
}

void AudRoomManager::RemoveShape( AudRoom& room )
{
	CcpAutoMutex lock( m_mutex );
	room.m_box.ClearTransform();
	RemoveLocked( room );
}

void AudRoomManager::RemoveAllFromWwise()
{
	CcpAutoMutex lock( m_mutex );
	RemoveAllPortalsLocked();

	for( auto& entry : m_rooms )
	{
		RemoveLocked( *entry.second );
	}

	if( AK::SoundEngine::IsInitialized() )
	{
		ReleaseSharedCubeGeometry();
		if( m_outdoorConfigured )
		{
			SendOutdoorRoomLocked( AK_INVALID_AUX_ID, 0.0f );
		}
	}
	m_cubeSent = false;
	m_outdoorConfigured = false;
}

void AudRoomManager::ResendAll()
{
	CcpAutoMutex lock( m_mutex );
	for( auto& entry : m_rooms )
	{
		PushLocked( *entry.second );
	}
}

void AudRoomManager::ForgetWwiseState()
{
	CcpAutoMutex lock( m_mutex );
	for( auto& entry : m_rooms )
	{
		AudRoom& room = *entry.second;
		room.m_sentToWwise = false;
		room.m_instanceRefused = false;
		room.m_roomTonePlayingID = AK_INVALID_PLAYING_ID;
		room.m_roomTonePending = false;
		room.m_postedRoomTone.clear();
	}
	RemoveAllPortalsLocked();
	m_pendingRoomTones = 0;
	m_roomsInWwise.store( 0, std::memory_order_release );
	m_cubeSent = false;
	m_outdoorConfigured = false;
	m_trackedObjects.clear();
	m_assignmentsDirty = false;
}

void AudRoomManager::RegisterPortal( AudPortal* portal )
{
	CcpAutoMutex lock( m_mutex );
	m_portals[portal->GetPortalID()] = portal;
}

void AudRoomManager::UnregisterPortal( AudPortal* portal )
{
	CcpAutoMutex lock( m_mutex );
	RemovePortalLocked( *portal );
	m_portals.erase( portal->GetPortalID() );
}

void AudRoomManager::SetPortalTransform( AudPortal& portal, const Matrix& unitBoxToWorld )
{
	CcpAutoMutex lock( m_mutex );
	portal.ApplyTransform( unitBoxToWorld );
}

void AudRoomManager::RemovePortalShape( AudPortal& portal )
{
	CcpAutoMutex lock( m_mutex );
	portal.m_box.ClearTransform();
	RemovePortalLocked( portal );
}

void AudRoomManager::SyncPortalsLocked( const AudWorldFrame::Offset& offset )
{
	for( auto& entry : m_portals )
	{
		SyncPortalLocked( *entry.second, offset );
	}
}

void AudRoomManager::SyncPortalLocked( AudPortal& portal, const AudWorldFrame::Offset& offset )
{
	if( !portal.IsEnabled() || !portal.GetBox().IsUsable() )
	{
		portal.m_foundTicks = 0;
		RemovePortalLocked( portal );
		return;
	}

	AkUInt64 frontRoomID;
	AkUInt64 backRoomID;
	ChoosePortalRoomsLocked( portal, frontRoomID, backRoomID );

	if( frontRoomID == backRoomID )
	{
		RemovePortalLocked( portal );
		if( portal.m_foundTicks == PORTAL_SAME_ROOM_WARNING_TICKS )
		{
			CCP_LOGWARN_CH( s_ch, "Portal '%s' (%llu) has room %llu on both sides; it is not sent to Wwise until it crosses a room wall.",
				portal.GetName().c_str(), portal.GetPortalID(), frontRoomID );
		}
		return;
	}

	SendPortalLocked( portal, frontRoomID, backRoomID, offset );
}

void AudRoomManager::ChoosePortalRoomsLocked( AudPortal& portal, AkUInt64& frontRoomID, AkUInt64& backRoomID )
{
	const AudUnitBox& box = portal.GetBox();
	const AkUInt64 foundFrontRoomID = ResolveRoomLocked( box.ToWorld( Vector3( 0.0f, 0.0f, -PORTAL_ROOM_LOOKUP_Z ) ) );
	const AkUInt64 foundBackRoomID = ResolveRoomLocked( box.ToWorld( Vector3( 0.0f, 0.0f, PORTAL_ROOM_LOOKUP_Z ) ) );
	if( foundFrontRoomID == portal.m_foundFrontRoomID && foundBackRoomID == portal.m_foundBackRoomID )
	{
		portal.m_foundTicks = std::min( portal.m_foundTicks + 1, PORTAL_SAME_ROOM_WARNING_TICKS + 1 );
	}
	else
	{
		portal.m_foundFrontRoomID = foundFrontRoomID;
		portal.m_foundBackRoomID = foundBackRoomID;
		portal.m_foundTicks = 1;
	}

	// New rooms must hold for a few updates, so a lookup point close to a room wall cannot make the portal flicker between rooms.
	const bool keepSentRooms = portal.m_sentToWwise && portal.m_foundTicks < PORTAL_ROOM_CHANGE_TICKS;
	frontRoomID = keepSentRooms ? portal.m_frontRoomID : foundFrontRoomID;
	backRoomID = keepSentRooms ? portal.m_backRoomID : foundBackRoomID;
}

void AudRoomManager::SendPortalLocked( AudPortal& portal, AkUInt64 frontRoomID, AkUInt64 backRoomID, const AudWorldFrame::Offset& offset )
{
	const Matrix sceneBox = portal.GetBox().GetUnitBoxToWorld();
	const AkVector scale = RH2LH::extractScale( sceneBox );

	AkPortalParams params;
	params.Transform = RH2LH::convertTransform( sceneBox, offset.sceneToWwise );
	params.Extent = AkExtent( 0.5f * scale.X, 0.5f * scale.Y, 0.5f * scale.Z );
	params.FrontRoom = AkRoomID( frontRoomID );
	params.BackRoom = AkRoomID( backRoomID );
	params.AdjacentRoomBleed = std::max( portal.GetAdjacentRoomBleed(), MIN_ADJACENT_ROOM_BLEED );
	params.bEnabled = portal.IsOpen();

	const std::string name = portal.GetName().empty() ? "Portal " + std::to_string( portal.GetPortalID() ) : portal.GetName();
	const bool portalChanged = !portal.m_sentToWwise
		|| !PortalParamsEqual( params, portal.m_sentPortalParams, BoxStillDistance( sceneBox ) )
		|| name != portal.m_sentName;

	if( portalChanged )
	{
		const AKRESULT result = AK::SpatialAudio::SetPortal( portal.GetPortalID(), params, name.c_str() );
		if( result != AK_Success )
		{
			if( !portal.m_setPortalFailureLogged )
			{
				CCP_LOGERR_CH( s_ch, "Failed to set portal '%s' (%llu), AKRESULT: %d", name.c_str(), portal.GetPortalID(), result );
				portal.m_setPortalFailureLogged = true;
			}
			return;
		}

		portal.m_setPortalFailureLogged = false;
		portal.m_sentPortalParams = params;
		portal.m_sentName = name;
	}

	if( !portal.m_sentToWwise || portal.m_frontRoomID != frontRoomID || portal.m_backRoomID != backRoomID )
	{
		CCP_LOG_CH( s_ch, "Portal '%s' (%llu) sent to Wwise with front room %llu and back room %llu.",
			name.c_str(), portal.GetPortalID(), frontRoomID, backRoomID );
	}

	portal.m_sentToWwise = true;
	portal.m_frontRoomID = frontRoomID;
	portal.m_backRoomID = backRoomID;

	SendPortalObstructionOcclusionLocked( portal );
}

void AudRoomManager::SendPortalObstructionOcclusionLocked( AudPortal& portal )
{
	const float obstruction = std::clamp( portal.GetObstruction(), 0.0f, 1.0f );
	const float occlusion = std::clamp( portal.GetOcclusion(), 0.0f, 1.0f );
	const bool transition = portal.GetObstructionOcclusionTransition();

	if( portal.m_obstructionOcclusionSent
		&& obstruction == portal.m_sentObstruction
		&& occlusion == portal.m_sentOcclusion
		&& transition == portal.m_sentTransition )
	{
		return;
	}

	const AKRESULT result = AK::SpatialAudio::SetPortalObstructionAndOcclusion( portal.GetPortalID(), obstruction, occlusion, transition );
	if( result != AK_Success )
	{
		if( !portal.m_obstructionOcclusionFailureLogged )
		{
			CCP_LOGWARN_CH( s_ch, "Failed to set obstruction and occlusion on portal '%s' (%llu), AKRESULT: %d",
				portal.GetName().c_str(), portal.GetPortalID(), result );
			portal.m_obstructionOcclusionFailureLogged = true;
		}
		return;
	}

	portal.m_obstructionOcclusionFailureLogged = false;
	portal.m_obstructionOcclusionSent = true;
	portal.m_sentObstruction = obstruction;
	portal.m_sentOcclusion = occlusion;
	portal.m_sentTransition = transition;
}

void AudRoomManager::RemovePortalLocked( AudPortal& portal )
{
	if( !portal.m_sentToWwise )
	{
		return;
	}

	portal.m_sentToWwise = false;
	portal.m_frontRoomID = OUTDOOR_ROOM_ID;
	portal.m_backRoomID = OUTDOOR_ROOM_ID;
	portal.m_obstructionOcclusionSent = false;

	if( AK::SoundEngine::IsInitialized() )
	{
		AK::SpatialAudio::RemovePortal( portal.GetPortalID() );
	}
}

void AudRoomManager::RemoveAllPortalsLocked()
{
	for( auto& entry : m_portals )
	{
		RemovePortalLocked( *entry.second );
	}
}

void AudRoomManager::RemovePortalsConnectedToLocked( AkUInt64 roomID )
{
	for( auto& entry : m_portals )
	{
		AudPortal& portal = *entry.second;
		if( portal.m_frontRoomID == roomID || portal.m_backRoomID == roomID )
		{
			RemovePortalLocked( portal );
		}
	}
}
