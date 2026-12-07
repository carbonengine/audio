# Copyright © 2026 CCP ehf.

import unittest

from audiotests.base_test_class import COMMON_BNK, LOOP_BNK, LOOP_EVENT
from audiotests.base_test_class import BaseAudio2TestClass
from audiotests.utils import PumpOSWithTimeout, WaitForSoundBanksToLoad

DEFAULT_SAMPLES_PER_FRAME = 1024


class SamplesPerFrameTestClass(BaseAudio2TestClass):
    """Starts audio with SAMPLES_PER_FRAME samples per audio frame, or with the default when it is None.

    Wwise reads the frame size when it initializes, which happens once per process, so a class that asks for a
    specific size has to be the first to start audio. ctest runs every test in a process of its own.
    """
    SAMPLES_PER_FRAME = None

    @classmethod
    def setUpClass(cls):
        from audio2.audiomanager import AUDIO_STATE_UNINITIALIZED
        super().setUpClass()
        if cls.SAMPLES_PER_FRAME is not None:
            if cls.audioManager.GetState() != AUDIO_STATE_UNINITIALIZED:
                raise unittest.SkipTest("Wwise is already initialized in this process, the frame size can no longer be applied.")
            cls.audioManager.settings.samplesPerFrame = cls.SAMPLES_PER_FRAME
            cls.audioManager.manager.UpdateSettings(cls.audioManager.settings)
        cls.Initialize(cls, defaultSoundBanks=[COMMON_BNK, LOOP_BNK])
        cls.audioManager.DisableSoundPrioritization()

    def setUp(self):
        self.audioManager.Enable()
        self.manager = self.audioManager.manager

    def tearDown(self):
        self.audioManager.Disable()

    def assertLoopPlays(self):
        import audio2
        audio2.GetListener().SetPosition((0,0,0), (0,0,0), (0,0,0))
        self.assertTrue(WaitForSoundBanksToLoad([LOOP_EVENT]), "Timed out waiting for the test SoundBanks to load.")
        emitter = audio2.AudEmitter("samplesPerFrameEmitter")
        emitter.SetPlacement((0,0,0), (0,0,0), (0,0,0))
        self.assertGreater(emitter.SendEvent(LOOP_EVENT), 0)
        PumpOSWithTimeout(self.alwaysTrueBoolean, maxTries=5)
        self.assertEqual(list(emitter.GetPlayingEvents().values()), [LOOP_EVENT])
        emitter.StopAll()


class TestSamplesPerFrameDefault(SamplesPerFrameTestClass):
    def test_wwise_renders_1024_samples_by_default(self):
        self.assertEqual(self.audioManager.settings.samplesPerFrame, DEFAULT_SAMPLES_PER_FRAME)
        self.assertEqual(self.manager.samplesPerFrame, DEFAULT_SAMPLES_PER_FRAME)

    def test_events_play_at_the_default_frame_size(self):
        self.assertLoopPlays()

    def test_audio_manager_wrapper_keeps_the_default_when_left_at_zero(self):
        settings = self.audioManager._CreateAudioSettings("soundbanks:/", "English(US)", "Audio2 Testing")
        self.assertEqual(settings.samplesPerFrame, DEFAULT_SAMPLES_PER_FRAME)

    def test_audio_manager_wrapper_passes_the_frame_size_on(self):
        settings = self.audioManager._CreateAudioSettings("soundbanks:/", "English(US)", "Audio2 Testing", samplesPerFrame=512)
        self.assertEqual(settings.samplesPerFrame, 512)


class TestSamplesPerFrame512(SamplesPerFrameTestClass):
    SAMPLES_PER_FRAME = 512

    def test_wwise_renders_the_requested_frame_size(self):
        self.assertEqual(self.manager.samplesPerFrame, 512)

    def test_events_play_at_the_requested_frame_size(self):
        self.assertLoopPlays()


class TestSamplesPerFrameUnsupported(SamplesPerFrameTestClass):
    SAMPLES_PER_FRAME = 1000

    def test_unsupported_frame_size_falls_back_to_1024(self):
        self.assertEqual(self.manager.samplesPerFrame, DEFAULT_SAMPLES_PER_FRAME)
