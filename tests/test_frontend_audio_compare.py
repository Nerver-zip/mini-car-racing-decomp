"""Asset-free checks for the frontend audio comparison."""
import importlib.util
import pathlib
import struct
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


if __name__ == "__main__":
    unittest.main()
