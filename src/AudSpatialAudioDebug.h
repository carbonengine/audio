////////////////////////////////////////////////////////////
//
// Creator: Phevos Rinis
// Creation Date: Dec 2026
// Copyright (c) 2026 Fenris Creations
//

#pragma once
#ifndef AudSpatialAudioDebug_H
#define AudSpatialAudioDebug_H

#include <unordered_map>
#include <vector>

#include <AK/SpatialAudio/Common/AkSpatialAudioTypes.h>
#include <AK/Tools/Common/AkVectors.h>

#include "AudGeometryManager.h"

class AudManager;
struct Vector3;

/**
 * @brief Queries for debug drawing of what Wwise Spatial Audio has: the geometry edges it
 * diffracts sound on and the sound paths its ray casting found.
 *
 * Nothing in the audio engine calls these. They read state under the sound engine's or the
 * geometry manager's lock and return scene positions as flat lists for Python.
 */
class AudSpatialAudioDebug
{
public:
	AudSpatialAudioDebug() = delete;

	/// One list per sound path Wwise has from each awake emitter to the listener, in the format
	/// the DebugGetSoundPaths docstring gives. Takes the sound engine's lock once per emitter.
	static std::vector<std::vector<double>> GetSoundPaths( AudManager& manager );

	/// Both ends of each edge Wwise diffracts sound on within radius of center, six values per
	/// edge. The list is empty when diffraction is off. Takes the geometry manager's lock.
	static std::vector<double> GetGeometryEdges( const AudManager& manager,
												 const Vector3& center,
												 float radius );

private:
	enum BoundaryEdges
	{
		BOUNDARY_EDGES_EXCLUDED,
		BOUNDARY_EDGES_INCLUDED
	};

	/// An awake emitter, read under the prioritization lock.
	struct AwakeEmitter
	{
		AkGameObjectID id;
		/// PLAYING_FLAG and LISTENER_IN_RANGE_FLAG.
		AkUInt32 flags;
	};

	/// One edge of a mesh and the triangles found on it so far.
	struct MeshEdge
	{
		AkVertIdx first;
		AkVertIdx second;
		/// Normal of the first triangle on the edge.
		Ak3DVector32 normal;
		uint32_t triangleCount;
		/// True once a triangle on the edge leaves the first triangle's plane.
		bool sharp;
	};

	typedef std::vector<AwakeEmitter> AwakeEmitters;
	typedef std::unordered_map<uint32_t, MeshEdge> EdgeMap;
	typedef AudGeometryManager::Mesh Mesh;

	/// The id and flags of each awake emitter.
	static AwakeEmitters GetAwakeEmitters( AudManager& manager );
	/// Appends one list per sound path Wwise has for emitter.
	static void AppendSoundPaths( const AwakeEmitter& emitter,
								  const AkVector64& sceneToWwise,
								  std::vector<std::vector<double>>& result );
	/// The emitter values followed by a path's diffraction, transmission loss, gain and node count.
	static std::vector<double> StartPathRow( const std::vector<double>& emitterValues,
											 double diffraction,
											 double transmissionLoss,
											 double gain,
											 double nodeCount );

	/// Two vertex indices per edge Wwise diffracts sound on.
	static std::vector<AkVertIdx> FindDiffractionEdges( const Mesh& mesh,
														BoundaryEdges boundaryEdges );
	/// The unit normal of a triangle, or zero for a triangle with no area.
	static Ak3DVector32 TriangleNormal( const Mesh& mesh, const AkTriangle& triangle );
	/// Counts a triangle on the edge from a to b. Marks the edge sharp when the triangle leaves
	/// the plane of the edge's first triangle.
	static void AddEdge( AkVertIdx a, AkVertIdx b, const Ak3DVector32& normal, EdgeMap& edges );
	/// A mesh vertex placed in Wwise's space the way Wwise places the instance.
	static AkVector64 PlaceVertex( const AkVertex& vertex,
								   const AkGeometryInstanceParams& placement );

	/// Appends a Wwise position to values as x, y, z in scene coordinates.
	static void AppendScenePosition( const AkVector64& wwisePosition,
									 const AkVector64& sceneToWwise,
									 std::vector<double>& values );
};

#endif
