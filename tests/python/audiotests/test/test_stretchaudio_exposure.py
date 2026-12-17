# Copyright © 2026 Fenris Creations

from audiotests.base_test_class import BaseAudio2TestClass, COMMON_BNK, LOOP_BNK, LOOP_EVENT
from audiotests.utils import PumpOSWithTimeout, WaitForEmitterToWake, WaitForSoundBanksToLoad


class TestStretchAudioExposure(BaseAudio2TestClass):
    """Releasing a StretchAudio runs its Stop(), as a stretch effect that stops firing does."""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.Initialize(cls, defaultSoundBanks=[COMMON_BNK, LOOP_BNK])

    def setUp(self):
        import audio2
        self.audioManager.Enable()
        audio2.GetListener().SetPosition((0, 0, 0), (0, 0, 0), (0, 0, 0))
        self.source = audio2.AudEmitter("stretch_source")
        self.destination = audio2.AudEmitter("stretch_destination")
        for emitter in (self.source, self.destination):
            emitter.SetPlacement((0, 0, 0), (0, 0, 0), (0, 0, 0))
        self.assertTrue(WaitForSoundBanksToLoad([LOOP_EVENT]), "Timed out waiting for the test SoundBanks to load.")
        for emitter in (self.source, self.destination):
            self.assertTrue(WaitForEmitterToWake(emitter), "Timed out waiting for the emitter to be woken up.")

    def tearDown(self):
        self.source.StopAll()
        self.destination.StopAll()
        self.audioManager.Disable()

    def _release_while_playing(self, stopOutburstOnStop, stopImpactOnStop):
        import audio2
        stretch = audio2.StretchAudio()
        stretch.sourceEmitter = self.source
        stretch.destinationEmitter = self.destination
        stretch.stopOutburstOnStop = stopOutburstOnStop
        stretch.stopImpactOnStop = stopImpactOnStop
        self.source.SendEvent(LOOP_EVENT)
        self.destination.SendEvent(LOOP_EVENT)
        self.assertTrue(PumpOSWithTimeout(
            lambda: not (self.source.GetPlayingEvents() and self.destination.GetPlayingEvents()), maxTries=100
        ))
        del stretch

    def test_stop_flags_default_to_on(self):
        import audio2
        stretch = audio2.StretchAudio()
        self.assertTrue(stretch.stopOutburstOnStop)
        self.assertTrue(stretch.stopImpactOnStop)

    def test_stop_stops_the_outburst_and_impact_by_default(self):
        self._release_while_playing(True, True)
        self.assertTrue(PumpOSWithTimeout(
            lambda: self.source.GetPlayingEvents() or self.destination.GetPlayingEvents(), maxTries=100
        ))

    def test_stop_leaves_the_outburst_and_impact_playing_when_their_flags_are_off(self):
        self._release_while_playing(False, False)
        PumpOSWithTimeout(lambda: True, maxTries=10)
        self.assertTrue(self.source.GetPlayingEvents())
        self.assertTrue(self.destination.GetPlayingEvents())
