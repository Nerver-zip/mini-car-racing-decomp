"""Checks that race checkpoints wait for a complete frame or fail closed."""
import importlib.util
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "analysis/scripts/mcr-frontend-scenario.py"
spec = importlib.util.spec_from_file_location("frontend_scenario_sync", SCRIPT)
scenario = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scenario)


class RaceFrameCheckpointTest(unittest.TestCase):
    def test_incomplete_frame_does_not_satisfy_checkpoint(self):
        with tempfile.TemporaryDirectory() as directory:
            frame = Path(directory) / "race1_480.ppm"
            frame.write_bytes(b"P6\n")
            live = SimpleNamespace(poll=lambda: None)
            with self.assertRaisesRegex(RuntimeError, "race frame did not arrive"):
                scenario.wait_race_frame(frame, live, timeout=0.03)
            with frame.open("wb") as stream:
                stream.truncate(640 * 480 * 3 + 15)
            with self.assertRaisesRegex(RuntimeError, "race frame did not arrive"):
                scenario.wait_race_frame(frame, live, timeout=0.03)
            with frame.open("wb") as stream:
                stream.write(b"P6\n640 480\n255\n")
                stream.truncate(640 * 480 * 3 + 15)
            scenario.wait_race_frame(frame, live, timeout=1)

    def test_region_comparison_checks_pixels_and_bounds(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as directory:
            a, b = Path(directory) / "a.bmp", Path(directory) / "b.bmp"
            image = Image.new("RGB", (8, 8), "black")
            image.save(a)
            image.putpixel((7, 7), (255, 255, 255))
            image.save(b)
            scenario.require_identical_region(a, b, (0, 0, 4, 4))
            with self.assertRaisesRegex(RuntimeError, "capture region differs"):
                scenario.require_identical_region(a, b, (0, 0, 8, 8))
            with self.assertRaisesRegex(ValueError, "invalid comparison region"):
                scenario.require_identical_region(a, b, (0, 0, 9, 8))

    def test_process_exit_is_not_a_checkpoint(self):
        with tempfile.TemporaryDirectory() as directory:
            frame = Path(directory) / "race1_480.ppm"
            exited = SimpleNamespace(poll=lambda: 1)
            with self.assertRaisesRegex(RuntimeError, "exited before the race frame"):
                scenario.wait_race_frame(frame, exited, timeout=1)


if __name__ == "__main__":
    unittest.main()
