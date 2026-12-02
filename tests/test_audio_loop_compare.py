import importlib.util
import pathlib
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[1] / "analysis/scripts/compare_mcr_audio_loops.py"
spec = importlib.util.spec_from_file_location("audio_loop_compare", SCRIPT)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class AudioLoopCompareTest(unittest.TestCase):
    def test_last_original_snapshot_and_missing_reference(self):
        with tempfile.TemporaryDirectory() as directory:
            original = pathlib.Path(directory) / "original.txt"
            native = pathlib.Path(directory) / "native.csv"
            original.write_text(
                "tick=0 slot=0 id=370 flags=0x1 gain=1 pan=0 hz=1 loop=1\n"
                "tick=0 slot=0 id=370 flags=0x2 gain=104 pan=0 hz=13913 loop=1\n"
                "tick=0 slot=1 id=365 flags=0x1 gain=255 pan=0 hz=22050 loop=1\n",
                encoding="utf-8")
            native.write_text(
                "tick,engine_active,engine_hz,engine_volume,skid_active,skid_volume\n"
                "0,1,13913,104,0,0\n1,1,13913,104,0,0\n",
                encoding="utf-8")
            result = module.compare(original, native)
            self.assertEqual(result["engine"]["compared"], 1)
            self.assertEqual(result["engine"]["missing_reference"], 1)
            self.assertEqual(result["engine"]["active_mismatches"], 0)
            self.assertEqual(result["engine"]["max_frequency_error"], 0)
            self.assertIsNone(result["skid"]["max_volume_error"])


if __name__ == "__main__":
    unittest.main()
