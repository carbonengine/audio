////////////////////////////////////////////////////////////
//
// Creator: Phevos Rinis
// Creation Date: Dec 2026
// Copyright (c) 2026 Fenris Creations
//

#include "stdafx.h"
#include "AudSpatialAudioDebug.h"

#include "AudGameObjResource.h"
#include "AudManager.h"
#include "AudWorldFrame.h"
#include "Utilities.h"

#include <AK/SpatialAudio/Common/AkSpatialAudio.h>

#include <algorithm>

namespace
{
	constexpr AkUInt32 MAX_PATHS_PER_EMITTER = 8;
	constexpr AkUInt32 MAX_NODES_PER_PATH = AkDiffractionPathInfo::kMaxNodes;
	/// Emitters with several positions are queried at their first.
	constexpr AkUInt32 FIRST_POSITION = 0;
	constexpr AkUInt32 PLAYING_FLAG = 1;
	constexpr AkUInt32 LISTENER_IN_RANGE_FLAG = 2;
	/// The path values of an emitter Wwise has no path for.
	constexpr double NO_PATH_DIFFRACTION = 0.0;
	constexpr double NO_PATH_TRANSMISSION_LOSS = 0.0;
	constexpr double NO_PATH_GAIN = 1.0;
	constexpr double NO_PATH_NODE_COUNT = -1.0;
	/// An edge key holds the lower vertex index above the higher one.
	constexpr uint32_t EDGE_KEY_SHIFT = 16;
	/// Triangles whose normals are at least this close share a plane, and their edge doesn't
	/// diffract.
	constexpr float COPLANAR_MIN_DOT = 0.9999f;
}

std::vector<std::vector<double>> AudSpatialAudioDebug::GetSoundPaths( AudManager& manager )
{
	std::vector<std::vector<double>> result;
	if( !manager.IsSpatialAudioInitialized() )
	{
		return result;
	}

	const AkVector64 sceneToWwise = AudWorldFrame::Get().GetOffset().sceneToWwise;
	for( const AwakeEmitter& emitter : GetAwakeEmitters( manager ) )
	{
		AppendSoundPaths( emitter, sceneToWwise, result );
	}
	return result;
}

AudSpatialAudioDebug::AwakeEmitters AudSpatialAudioDebug::GetAwakeEmitters( AudManager& manager )
{
	Vector3 listenerPosition( 0.0f, 0.0f, 0.0f );
	const AudListenerPtr listener = manager.GetListener();
	if( listener )
	{
		listenerPosition = listener->GetPosition();
	}

	AwakeEmitters emitters;
	const auto addEmitter = [&emitters, &listenerPosition]( AudGameObjResource* emitter )
	{
		AwakeEmitter awake;
		awake.id = emitter->GetID();
		awake.flags = 0;
		if( emitter->HasPlayingVoices() )
		{
			awake.flags |= PLAYING_FLAG;
		}
		if( emitter->IsListenerInRange( listenerPosition ) )
		{
			awake.flags |= LISTENER_IN_RANGE_FLAG;
		}
		emitters.push_back( awake );
	};
	manager.ForEachAwakeAudioEmitter( addEmitter );
	return emitters;
}

void AudSpatialAudioDebug::AppendSoundPaths( const AwakeEmitter& emitter,
											 const AkVector64& sceneToWwise,
											 std::vector<std::vector<double>>& result )
{
	AkVector64 listenerPosition;
	AkVector64 emitterPosition;
	AkDiffractionPathInfo paths[MAX_PATHS_PER_EMITTER];
	AkUInt32 pathCount = MAX_PATHS_PER_EMITTER;
	const AKRESULT queried = AK::SpatialAudio::QueryDiffractionPaths( emitter.id,
																	  FIRST_POSITION,
																	  listenerPosition,
																	  emitterPosition,
																	  paths,
																	  pathCount );
	if( queried != AK_Success )
	{
		return;
	}

	std::vector<double> emitterValues;
	emitterValues.push_back( static_cast<double>( emitter.id ) );
	AppendScenePosition( emitterPosition, sceneToWwise, emitterValues );
	AppendScenePosition( listenerPosition, sceneToWwise, emitterValues );
	emitterValues.push_back( static_cast<double>( emitter.flags ) );

	if( pathCount == 0 )
	{
		result.push_back( StartPathRow( emitterValues,
										NO_PATH_DIFFRACTION,
										NO_PATH_TRANSMISSION_LOSS,
										NO_PATH_GAIN,
										NO_PATH_NODE_COUNT ) );
		return;
	}

	for( AkUInt32 pathIndex = 0; pathIndex < pathCount; ++pathIndex )
	{
		const AkDiffractionPathInfo& path = paths[pathIndex];
		const AkUInt32 nodeCount = std::min<AkUInt32>( path.nodeCount,
													   MAX_NODES_PER_PATH );
		std::vector<double> row = StartPathRow( emitterValues,
												path.diffraction,
												path.transmissionLoss,
												path.gain,
												nodeCount );
		for( AkUInt32 node = 0; node < nodeCount; ++node )
		{
			AppendScenePosition( path.nodes[node], sceneToWwise, row );
			row.push_back( static_cast<double>( path.portals[node].IsValid() ) );
		}
		result.push_back( row );
	}
}

std::vector<double> AudSpatialAudioDebug::StartPathRow( const std::vector<double>& emitterValues,
														double diffraction,
														double transmissionLoss,
														double gain,
														double nodeCount )
{
	std::vector<double> row( emitterValues );
	row.push_back( diffraction );
	row.push_back( transmissionLoss );
	row.push_back( gain );
	row.push_back( nodeCount );
	return row;
}

std::vector<double> AudSpatialAudioDebug::GetGeometryEdges( const AudManager& manager,
															const Vector3& center,
															float radius )
{
	std::vector<double> result;
	if( !manager.GetEnableDiffraction() )
	{
		return result;
	}

	BoundaryEdges boundaryEdges = BOUNDARY_EDGES_EXCLUDED;
	if( manager.GetEnableDiffractionOnBoundaryEdges() )
	{
		boundaryEdges = BOUNDARY_EDGES_INCLUDED;
	}

	const AkVector64 sceneToWwise = AudWorldFrame::Get().GetOffset().sceneToWwise;
	std::unordered_map<uint64_t, std::vector<AkVertIdx>> edgesBySet;
	const auto appendInstanceEdges = [&]( uint64_t geometrySetId,
										  const Mesh& mesh,
										  const AkGeometryInstanceParams& placement )
	{
		auto cached = edgesBySet.find( geometrySetId );
		if( cached == edgesBySet.end() )
		{
			cached = edgesBySet.emplace( geometrySetId,
										 FindDiffractionEdges( mesh, boundaryEdges ) ).first;
		}

		const std::vector<AkVertIdx>& edgeVertices = cached->second;
		for( const AkVertIdx vertex : edgeVertices )
		{
			const AkVector64 placed = PlaceVertex( mesh.vertices[vertex], placement );
			AppendScenePosition( placed, sceneToWwise, result );
		}
	};
	AudGeometryManager::Get().ForEachInstanceInWwise( center, radius, appendInstanceEdges );
	return result;
}

std::vector<AkVertIdx> AudSpatialAudioDebug::FindDiffractionEdges( const Mesh& mesh,
																   BoundaryEdges boundaryEdges )
{
	EdgeMap edges;
	for( const AkTriangle& triangle : mesh.triangles )
	{
		const Ak3DVector32 normal = TriangleNormal( mesh, triangle );
		AddEdge( triangle.point0, triangle.point1, normal, edges );
		AddEdge( triangle.point1, triangle.point2, normal, edges );
		AddEdge( triangle.point2, triangle.point0, normal, edges );
	}

	std::vector<AkVertIdx> result;
	for( const auto& entry : edges )
	{
		const MeshEdge& edge = entry.second;
		const bool boundary = edge.triangleCount == 1;
		if( edge.sharp || ( boundary && boundaryEdges == BOUNDARY_EDGES_INCLUDED ) )
		{
			result.push_back( edge.first );
			result.push_back( edge.second );
		}
	}
	return result;
}

Ak3DVector32 AudSpatialAudioDebug::TriangleNormal( const Mesh& mesh, const AkTriangle& triangle )
{
	const Ak3DVector32 a( mesh.vertices[triangle.point0] );
	const Ak3DVector32 toB = Ak3DVector32( mesh.vertices[triangle.point1] ) - a;
	const Ak3DVector32 toC = Ak3DVector32( mesh.vertices[triangle.point2] ) - a;
	Ak3DVector32 normal = toB.Cross( toC );
	if( normal.LengthSquared() > 0.0f )
	{
		normal.Normalize();
	}
	return normal;
}

void AudSpatialAudioDebug::AddEdge( AkVertIdx a,
									AkVertIdx b,
									const Ak3DVector32& normal,
									EdgeMap& edges )
{
	MeshEdge added;
	added.first = std::min( a, b );
	added.second = std::max( a, b );
	added.normal = normal;
	added.triangleCount = 1;
	added.sharp = false;

	const uint32_t key = ( static_cast<uint32_t>( added.first ) << EDGE_KEY_SHIFT ) | added.second;
	const std::pair<EdgeMap::iterator, bool> inserted = edges.emplace( key, added );
	if( inserted.second )
	{
		return;
	}

	MeshEdge& edge = inserted.first->second;
	++edge.triangleCount;
	if( edge.normal.Dot( normal ) < COPLANAR_MIN_DOT )
	{
		edge.sharp = true;
	}
}

AkVector64 AudSpatialAudioDebug::PlaceVertex( const AkVertex& vertex,
											  const AkGeometryInstanceParams& placement )
{
	const AkWorldTransform& transform = placement.PositionAndOrientation;
	const Ak3DVector32 front( transform.OrientationFront() );
	const Ak3DVector32 top( transform.OrientationTop() );
	const Ak3DVector32 side = top.Cross( front );
	const double x = vertex.X * placement.Scale.X;
	const double y = vertex.Y * placement.Scale.Y;
	const double z = vertex.Z * placement.Scale.Z;

	AkVector64 placed;
	placed.X = transform.Position().X + side.X * x + top.X * y + front.X * z;
	placed.Y = transform.Position().Y + side.Y * x + top.Y * y + front.Y * z;
	placed.Z = transform.Position().Z + side.Z * x + top.Z * y + front.Z * z;
	return placed;
}

void AudSpatialAudioDebug::AppendScenePosition( const AkVector64& wwisePosition,
												const AkVector64& sceneToWwise,
												std::vector<double>& values )
{
	const AkVector64 position = RH2LH::convertPositionToScene( wwisePosition, sceneToWwise );
	values.push_back( position.X );
	values.push_back( position.Y );
	values.push_back( position.Z );
}
