"""Asset-free checks for the frontend audio comparison."""
import importlib.util
import pathlib
import socket
import struct
import tempfile
import unittest

try:
    import numpy as np
except ImportError:
    np = None

ROOT = pathlib.Path(__file__).resolve().parents[1]


@unittest.skipIf(np is None, "requires numpy")
class FrontendAudioCompareTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "audio_compare", ROOT / "analysis/scripts/mcr_frontend_audio_compare.py")
        cls.tool = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.tool)

    def test_original_volume_law(self):
        self.assertEqual(self.tool.law_gain(100, 2), 1.0)
        self.assertAlmostEqual(self.tool.law_gain(50, 1), 0.31441, places=4)
        self.assertAlmostEqual(self.tool.law_gain(50, 2), 0.09806, places=4)

    def test_direct_audio_driver_requires_the_private_socket(self):
        with tempfile.TemporaryDirectory() as scratch:
            runtime = pathlib.Path(scratch)
            with self.assertRaisesRegex(RuntimeError, "private PipeWire socket"):
                self.tool.private_audio_environment(runtime, driver="pipewire")
            (runtime / ".mcr-private-null-sink").touch()
            with socket.socket(socket.AF_UNIX) as endpoint:
                endpoint.bind(str(runtime / "pipewire-0"))
                direct = self.tool.private_audio_environment(runtime, driver="pipewire")
                self.assertEqual(direct["SDL_AUDIO_DRIVER"], "pipewire")
                self.assertEqual(direct["PIPEWIRE_RUNTIME_DIR"], str(runtime))
                self.assertEqual(direct["PIPEWIRE_REMOTE"], "pipewire-0")
            default = self.tool.private_audio_environment(runtime)
            self.assertEqual(default["SDL_AUDIO_DRIVER"], "pulseaudio")
            self.assertNotIn("PIPEWIRE_RUNTIME_DIR", default)
            with self.assertRaisesRegex(ValueError, "unsupported"):
                self.tool.private_audio_environment(runtime, driver="other")

    def test_matching_recovers_identity_gain_and_order(self):
        random = np.random.default_rng(1)
        first, second = (random.uniform(-0.5, 0.5, (2000, 2)) for _ in range(2))
        capture = np.zeros((20000, 2))
        capture[3000:5000] += 0.25 * second
        capture[9000:11000] += first * [0.5, 0.25]
        events, _ = self.tool.find_effects(capture, {"a": first, "b": second})
        self.assertEqual([e["id"] for e in events], ["b", "a"])
        self.assertAlmostEqual(events[0]["gain_left"], 0.25, places=3)
        self.assertAlmostEqual(events[1]["gain_right"], 0.25, places=3)

    def test_msd_audio_payload_precedes_video(self):
        data = b"MSD0" + bytes(36) + struct.pack("<II", 3, 2) + b"abvid" + bytes(8)
        self.assertEqual(self.tool.msd_audio(data), b"ab")

    def test_complete_movie_separates_silence_gaps_and_clipping(self):
        window = self.tool.RATE // 2
        source = np.random.default_rng(9).uniform(-0.2, 0.2, (7 * window, 2))
        source[:window] *= 2  # Unambiguous anchor before the gap.
        source[4 * window:5 * window] = 0
        capture = np.zeros((7 * window, 2))
        capture[window:] = source[:-window] * 0.5
        capture[3 * window:4 * window] = 0
        short = self.tool.find_soundtrack(capture, source)
        self.assertEqual(short["heard_seconds"], 1.0)
        complete = self.tool.find_soundtrack(capture, source, complete=True)
        self.assertEqual(complete["missed"], [1.0])
        self.assertEqual(complete["quiet"], [2.0])
        self.assertEqual(complete["clipped"], [3.0])
        self.assertEqual(complete["pieces"], 4)
        self.assertEqual(complete["matched_seconds"], 2.0)
        self.assertEqual(complete["gain_right"], 0.5)

    def test_stereo_silence_requires_both_channels_for_five_milliseconds(self):
        capture = np.ones((2048, 2))
        self.assertEqual(self.tool.stereo_silence(capture)["runs"], 0)
        capture[:240] = 0
        capture[300:539] = 0
        capture[600:900, 0] = 0
        capture[-256:] = 0
        self.assertEqual(self.tool.stereo_silence(capture), dict(
            frames=2048, runs=2, silent_frames=496, longest_run_frames=256))

    def test_movie_matching_rejects_empty_or_silent_inputs(self):
        quiet = np.zeros((self.tool.RATE, 2))
        with self.assertRaisesRegex(ValueError, "complete window"):
            self.tool.find_soundtrack(quiet[:4], quiet)
        with self.assertRaisesRegex(RuntimeError, "anchor"):
            self.tool.find_soundtrack(quiet, quiet)
        with self.assertRaisesRegex(RuntimeError, "not found"):
            source = np.random.default_rng(19).uniform(-0.4, 0.4, quiet.shape)
            self.tool.find_soundtrack(quiet, source, complete=True)

    def test_movie_reacquires_after_stall_without_filling_the_gap(self):
        window = self.tool.RATE // 2
        rng = np.random.default_rng(14)
        source = rng.uniform(-0.2, 0.2, (6 * window, 2))
        # Lose the loudest half second, then resume one window late.
        source[window:2 * window] *= 3
        capture = np.zeros((7 * window, 2))
        capture[:window] = source[:window]
        capture[3 * window:] = source[2 * window:]
        result = self.tool.find_soundtrack(capture, source, complete=True)
        self.assertEqual(result["start"], 0)
        self.assertEqual(result["missed"], [0.5])
        self.assertEqual(result["matched_seconds"], 2.5)
        self.assertEqual(result["lag_drift_seconds"], 0.5)

    def test_movie_never_counts_one_phrase_twice(self):
        window = self.tool.RATE // 20
        phrase = np.random.default_rng(5).uniform(-0.2, 0.2, (window, 2))
        source = np.vstack((phrase, phrase))
        capture = np.vstack((phrase, np.zeros_like(phrase)))
        result = self.tool.find_soundtrack(capture, source, window, complete=True)
        self.assertEqual(result["pieces"], 1)
        self.assertEqual(result["missed"], [0.05])


if __name__ == "__main__":
    unittest.main()
