# Copyright © 2026 CCP ehf.

from audiotests.base_test_class import BaseAudio2TestClass


BOX_TRIANGLES = 12
ORIGIN = (0.0, 0.0, 0.0)
ELSEWHERE = (500.0, 0.0, 0.0)
BOX_SIZE = (10.0, 20.0, 30.0)
MIRRORED_SIZE = (-10.0, 20.0, 30.0)
# Where trinity parks an object that left the scene.
PARKED = (0.0, -3.4028234663852886e38, 0.0)
SOLAR_SYSTEM_DISTANCE = (-9.4e11, 6.3e10, 8.6e11)
FLAT_SIZE = (10.0, 0.0, 30.0)

SOLAR_SYSTEM_SPOT = (1.0e11, 2.0e9, -3.0e11)

HULL = 1
OTHER_HULL = 2

SETTINGS = (
    "transmissionLoss",
    "enableDiffractionOnBoundaryEdges",
    "geometrySolid",
    "geometryPortalSubtraction",
    "geometryMaxDistance",
    "geometryMaxTriangles",
    "worldRebaseDistance",
)


def SaveSettings(manager):
    return {name: getattr(manager, name) for name in SETTINGS}


def RestoreSettings(manager, settings):
    for name, value in settings.items():
        setattr(manager, name, value)


def Add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def Subtract(a, b):
    return tuple(x - y for x, y in zip(a, b))


class TestGeometryExposure(BaseAudio2TestClass):
    """Tests that meshes registered through AudGeometry reach Wwise, and stay registered while Wwise is not available."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.Initialize(cls)

    def setUp(self):
        import blue
        self.audioManager.Enable()
        self.manager = self.audioManager.manager
        self.settings = SaveSettings(self.manager)
        self.manager.spatialAudioGeometryEnabled = True
        if not self.manager.spatialAudioGeometryEnabled:
            self.skipTest("Spatial audio geometry is not available on this platform.")

        self.source = blue.LoadExtension("_audiotests").FakeGeometrySource()
        self.assertTrue(self.source.IsConnected(), "AudGeometry or AudWorld could not be created the way trinity creates them.")
        self.registered = []
        self.ResetWorldFrame()

    def tearDown(self):
        for geometrySetId, instanceId in self.registered:
            self.source.Remove(geometrySetId, instanceId)
        self.Update()
        self.ResetWorldFrame()
        self.source = None
        RestoreSettings(self.manager, self.settings)
        self.manager.spatialAudioGeometryEnabled = False
        self.audioManager.Disable()

    def Update(self, times=1):
        """Let the engine run one frame per time, which runs AudManager::Process() once."""
        import blue
        for _ in range(times):
            blue.pyos.synchro.Yield()

    def AddBox(self, geometrySetId, instanceId, center=ORIGIN, size=BOX_SIZE):
        self.source.AddBox(geometrySetId, instanceId, center, size)
        self.registered.append((geometrySetId, instanceId))

    def AddTriangle(self, geometrySetId, instanceId, center=ORIGIN, size=BOX_SIZE):
        self.source.AddTriangle(geometrySetId, instanceId, center, size)
        self.registered.append((geometrySetId, instanceId))

    def Remove(self, geometrySetId, instanceId):
        self.source.Remove(geometrySetId, instanceId)
        self.registered.remove((geometrySetId, instanceId))

    def AssertInWwise(self, sets, instances):
        self.assertEqual(self.manager.geometrySetsInWwise, sets)
        self.assertEqual(self.manager.geometryInstancesInWwise, instances)

    def ResetWorldFrame(self):
        """Sets the scene origin and Wwise's origin to zero."""
        rebaseDistance = self.manager.worldRebaseDistance
        self.manager.worldRebaseDistance = 0.0
        self.SetSceneOriginOutsideTransit(ORIGIN)
        self.manager.worldRebaseDistance = rebaseDistance

    def SetSceneOriginOutsideTransit(self, origin):
        """Sets the scene origin twice, so the second call is not a transit."""
        self.source.SetSceneOrigin(*origin)
        self.source.SetSceneOrigin(*origin)

    def MoveSceneOrigin(self, origin, meshes):
        """Sets the scene origin, then places every mesh relative to it.

        :param meshes: World position of each (geometrySetId, instanceId).
        """
        self.source.SetSceneOrigin(*origin)
        for (geometrySetId, instanceId), position in meshes.items():
            self.source.Move(geometrySetId, instanceId, Subtract(position, origin), BOX_SIZE)

    def AddBoxInWorld(self, geometrySetId, instanceId, origin, position):
        """Registers a box at a world position while the scene origin is at origin."""
        self.SetSceneOriginOutsideTransit(origin)
        self.AddBox(geometrySetId, instanceId, Subtract(position, origin))

    def Fly(self, frames, stride, meshes):
        """Moves the scene origin from SOLAR_SYSTEM_SPOT by stride every frame."""
        for frame in range(1, frames + 1):
            self.MoveSceneOrigin(Add(SOLAR_SYSTEM_SPOT, tuple(s * frame for s in stride)), meshes)
            self.Update()

    def AssertSent(self, sends, rebases=None):
        self.assertEqual(self.manager.geometryInstanceSends, sends)
        if rebases is not None:
            self.assertEqual(self.manager.worldRebases, rebases)

    def test_a_registered_mesh_reaches_wwise_on_the_next_tick(self):
        self.AddBox(HULL, 1)
        self.AssertInWwise(sets=0, instances=0)

        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, BOX_TRIANGLES)

    def test_instances_share_their_geometry_set(self):
        self.AddBox(HULL, 1)
        self.AddBox(HULL, 2, center=ELSEWHERE)
        self.AddBox(OTHER_HULL, 3)
        self.Update()

        self.AssertInWwise(sets=2, instances=3)
        self.assertEqual(self.manager.geometryTrianglesInWwise, 3 * BOX_TRIANGLES)

    def test_instances_with_their_own_transmission_loss_get_their_own_set(self):
        self.AddBox(HULL, 1)
        self.source.SetTransmissionLoss(0.5)
        self.AddBox(HULL, 2, center=ELSEWHERE)
        self.AddBox(HULL, 3)
        self.Update()

        self.AssertInWwise(sets=2, instances=3)

    def test_changing_an_instances_transmission_loss_moves_it_to_another_set(self):
        self.AddBox(HULL, 1)
        self.Update()
        sends = self.manager.geometryInstanceSends

        self.source.SetTransmissionLoss(0.25)
        self.source.AddBox(HULL, 1, ORIGIN, BOX_SIZE)
        self.Update()

        self.AssertSent(sends + 1)
        self.AssertInWwise(sets=1, instances=1)

    def test_a_set_leaves_wwise_with_its_last_instance(self):
        self.AddBox(HULL, 1)
        self.AddBox(HULL, 2, center=ELSEWHERE)
        self.Update()

        self.Remove(HULL, 1)
        self.Update()
        self.AssertInWwise(sets=1, instances=1)

        self.Remove(HULL, 2)
        self.Update()
        self.AssertInWwise(sets=0, instances=0)

    def test_an_instance_can_be_removed_and_registered_again_in_one_tick(self):
        self.AddBox(HULL, 1)
        self.Update()

        self.Remove(HULL, 1)
        self.AddBox(HULL, 1, center=ELSEWHERE)
        self.Update()

        self.AssertInWwise(sets=1, instances=1)

    def test_an_instance_can_move_to_another_geometry_set(self):
        """A resource reload gives the mesh a new geometry set while the instance keeps its ID."""
        self.AddBox(HULL, 1)
        self.Update()

        self.source.AddTriangle(OTHER_HULL, 1, ORIGIN, BOX_SIZE)
        self.registered = [(OTHER_HULL, 1)]
        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, 1)

    def test_moving_and_mirroring_an_instance_keeps_it_in_wwise(self):
        self.AddBox(HULL, 1)
        self.Update()

        self.source.Move(HULL, 1, ELSEWHERE, MIRRORED_SIZE)
        self.Update()

        self.AssertInWwise(sets=1, instances=1)

    def test_an_instance_parked_outside_the_world_leaves_wwise_until_it_returns(self):
        self.AddBox(HULL, 1)
        self.AddBox(HULL, 2, center=ELSEWHERE)
        self.Update()

        for unusable in (PARKED, SOLAR_SYSTEM_DISTANCE):
            self.source.Move(HULL, 1, unusable, BOX_SIZE)
            self.Update()
            self.AssertInWwise(sets=1, instances=1)

            self.source.Move(HULL, 1, ORIGIN, BOX_SIZE)
            self.Update()
            self.AssertInWwise(sets=1, instances=2)

    def test_an_instance_registered_outside_the_world_is_not_sent(self):
        self.AddBox(HULL, 1, center=PARKED)
        self.AddBox(OTHER_HULL, 2, size=FLAT_SIZE)
        self.Update()

        self.AssertInWwise(sets=0, instances=0)

    def PlaceListenerAtOrigin(self):
        import audio2
        audio2.GetListener().SetPosition((0.0, 0.0, 1.0), (0.0, 1.0, 0.0), ORIGIN)

    def test_a_mesh_beyond_the_distance_limit_waits_outside_wwise(self):
        self.PlaceListenerAtOrigin()
        self.manager.geometryMaxDistance = 100.0
        self.AddBox(HULL, 1)
        self.AddBox(HULL, 2, center=ELSEWHERE)
        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryInstancesRegistered, 2)

        self.manager.geometryMaxDistance = 0.0
        self.Update()
        self.AssertInWwise(sets=1, instances=2)

        self.manager.geometryMaxDistance = 100.0
        self.Update()
        self.AssertInWwise(sets=1, instances=1)

    def test_the_triangle_budget_keeps_the_nearest_meshes(self):
        self.PlaceListenerAtOrigin()
        self.manager.geometryMaxTriangles = BOX_TRIANGLES
        self.AddTriangle(HULL, 1, center=ELSEWHERE)
        self.AddBox(OTHER_HULL, 2)
        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, BOX_TRIANGLES)

        self.Remove(OTHER_HULL, 2)
        self.Update()
        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, 1)

    def test_a_mesh_larger_than_the_budget_stays_out_of_wwise(self):
        self.manager.geometryMaxTriangles = BOX_TRIANGLES - 1
        self.AddBox(HULL, 1)
        self.AddTriangle(OTHER_HULL, 2)
        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, 1)
        self.assertEqual(self.manager.geometryInstancesRegistered, 2)

    def test_a_set_leaves_wwise_when_the_budget_drops_its_instances(self):
        self.PlaceListenerAtOrigin()
        self.AddBox(HULL, 1)
        self.AddTriangle(OTHER_HULL, 2, center=ELSEWHERE)
        self.Update()
        self.AssertInWwise(sets=2, instances=2)

        self.manager.geometryMaxTriangles = BOX_TRIANGLES
        self.Update()
        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, BOX_TRIANGLES)

        self.manager.geometryMaxTriangles = 0
        self.Update()
        self.AssertInWwise(sets=2, instances=2)

    def test_moving_an_unknown_instance_does_nothing(self):
        self.source.Move(HULL, 99, ELSEWHERE, BOX_SIZE)
        self.source.Remove(HULL, 99)
        self.Update()

        self.AssertInWwise(sets=0, instances=0)

    def test_geometry_registered_while_the_switch_is_off_is_sent_when_it_turns_on(self):
        self.manager.spatialAudioGeometryEnabled = False
        self.AddBox(HULL, 1)
        self.Update()
        self.AssertInWwise(sets=0, instances=0)

        self.manager.spatialAudioGeometryEnabled = True
        self.Update()

        self.AssertInWwise(sets=1, instances=1)

    def test_turning_the_switch_off_removes_everything_from_wwise(self):
        self.AddBox(HULL, 1)
        self.Update()

        self.manager.spatialAudioGeometryEnabled = False

        self.AssertInWwise(sets=0, instances=0)

    def test_geometry_survives_audio_being_disabled_and_enabled(self):
        self.AddBox(HULL, 1)
        self.Update()

        self.audioManager.Disable()
        self.AssertInWwise(sets=0, instances=0)

        self.audioManager.Enable()
        self.Update()

        self.AssertInWwise(sets=1, instances=1)

    def test_split_vertices_are_welded(self):
        """Two corners of the triangle sit on the same position, so welding leaves nothing to send."""
        self.source.AddCollapsedTriangle(HULL, 1)
        self.registered.append((HULL, 1))
        self.Update()

        self.AssertInWwise(sets=0, instances=0)

    def test_a_triangle_with_a_bad_index_is_dropped(self):
        self.source.AddTriangleWithBadIndex(HULL, 1)
        self.registered.append((HULL, 1))
        self.Update()

        self.AssertInWwise(sets=1, instances=1)
        self.assertEqual(self.manager.geometryTrianglesInWwise, 1)

    def test_mesh_settings_can_change_while_geometry_is_in_wwise(self):
        self.AddBox(HULL, 1)
        self.Update()

        self.manager.transmissionLoss = 0.25
        self.manager.enableDiffractionOnBoundaryEdges = False
        self.manager.geometrySolid = False
        self.manager.geometryPortalSubtraction = not self.manager.geometryPortalSubtraction
        self.Update()

        self.AssertInWwise(sets=1, instances=1)

    def test_portals_do_not_cut_meshes_by_default(self):
        """Wwise re-cuts every mesh a portal overlaps on each portal visibility rebuild, which stalls the audio thread with big meshes."""
        self.assertFalse(self.manager.geometryPortalSubtraction)

    def test_still_meshes_are_not_sent_again_while_the_scene_origin_moves(self):
        """Still meshes are not sent again while the scene origin moves 300 km."""
        meshes = {
            (HULL, 1): Add(SOLAR_SYSTEM_SPOT, (1000.0, 0.0, 0.0)),
            (HULL, 2): Add(SOLAR_SYSTEM_SPOT, (200000.0, 0.0, 0.0)),
        }
        for (geometrySetId, instanceId), position in meshes.items():
            self.AddBoxInWorld(geometrySetId, instanceId, SOLAR_SYSTEM_SPOT, position)
        self.Update()
        sends, rebases = self.manager.geometryInstanceSends, self.manager.worldRebases

        self.Fly(200, (1500.37, 0.0, 0.0), meshes)

        self.AssertSent(sends, rebases)
        self.AssertInWwise(sets=1, instances=2)

    def test_a_mesh_that_moves_in_the_world_is_sent_again(self):
        mesh = Add(SOLAR_SYSTEM_SPOT, (1000.0, 0.0, 0.0))
        self.AddBoxInWorld(HULL, 1, SOLAR_SYSTEM_SPOT, mesh)
        self.Update()
        sends = self.manager.geometryInstanceSends

        for frame in range(1, 4):
            self.MoveSceneOrigin(Add(SOLAR_SYSTEM_SPOT, (15.0 * frame, 0.0, 0.0)), {(HULL, 1): Add(mesh, (0.0, 10.0 * frame, 0.0))})
            self.Update()

        self.AssertSent(sends + 3)

    def test_still_meshes_are_sent_once_per_rebase(self):
        self.manager.worldRebaseDistance = 500.0
        meshes = {
            (HULL, 1): Add(SOLAR_SYSTEM_SPOT, (100.0, 0.0, 0.0)),
            (HULL, 2): Add(SOLAR_SYSTEM_SPOT, (-100.0, 0.0, 0.0)),
        }
        for (geometrySetId, instanceId), position in meshes.items():
            self.AddBoxInWorld(geometrySetId, instanceId, SOLAR_SYSTEM_SPOT, position)
        self.Update()
        sends, rebases = self.manager.geometryInstanceSends, self.manager.worldRebases

        for distance, expectedSends, expectedRebases in ((400.0, sends, rebases), (600.0, sends + 2, rebases + 1), (700.0, sends + 2, rebases + 1)):
            self.MoveSceneOrigin(Add(SOLAR_SYSTEM_SPOT, (distance, 0.0, 0.0)), meshes)
            self.Update()
            self.AssertSent(expectedSends, expectedRebases)

    def test_transit_does_not_rebase(self):
        """Moves longer than TRANSIT_STEP don't move Wwise's origin."""
        self.SetSceneOriginOutsideTransit(SOLAR_SYSTEM_SPOT)
        rebases = self.manager.worldRebases
        destination = Add(SOLAR_SYSTEM_SPOT, (5.0e9, 0.0, 0.0))

        for remaining in (4.0e9, 3.0e9, 2.0e9, 1.0e9, 1.0e6, 1.0e5, 3.0e4, 1.0e4, 3.0e3, 0.0):
            self.source.SetSceneOrigin(*Subtract(destination, (remaining, 0.0, 0.0)))
            self.Update()
        self.assertEqual(self.manager.worldRebases, rebases)

        self.source.SetSceneOrigin(*destination)
        self.Update()
        self.assertEqual(self.manager.worldRebases, rebases + 1)

    def test_one_source_at_a_time_sets_the_scene_origin(self):
        """Another source takes the origin after TAKEOVER_CALLS consecutive calls."""
        import blue
        mesh = Add(SOLAR_SYSTEM_SPOT, (1000.0, 0.0, 0.0))
        self.AddBoxInWorld(HULL, 1, SOLAR_SYSTEM_SPOT, mesh)
        self.Update()
        sends, rebases = self.manager.geometryInstanceSends, self.manager.worldRebases
        otherScene = blue.LoadExtension("_audiotests").FakeGeometrySource()
        elsewhere = Add(SOLAR_SYSTEM_SPOT, (4.0e9, 0.0, 0.0))

        for frame in range(1, 6):
            self.MoveSceneOrigin(Add(SOLAR_SYSTEM_SPOT, (15.0 * frame, 0.0, 0.0)), {(HULL, 1): mesh})
            otherScene.SetSceneOrigin(*elsewhere)
            self.Update()
        self.AssertSent(sends, rebases)

        for _ in range(4):
            otherScene.SetSceneOrigin(*elsewhere)
            self.Update()
        self.assertEqual(self.manager.worldRebases, rebases + 1)

    def test_a_rebase_distance_of_zero_rebases_on_every_move(self):
        """A rebase distance of 0 sends every mesh again when the scene origin moves."""
        self.manager.worldRebaseDistance = 0.0
        mesh = Add(SOLAR_SYSTEM_SPOT, (1000.0, 0.0, 0.0))
        self.AddBoxInWorld(HULL, 1, SOLAR_SYSTEM_SPOT, mesh)
        self.Update()
        sends = self.manager.geometryInstanceSends

        self.Fly(3, (15.0, 0.0, 0.0), {(HULL, 1): mesh})

        self.AssertSent(sends + 3)
