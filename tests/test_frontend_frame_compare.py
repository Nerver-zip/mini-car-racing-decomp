"""Synthetic checks for the frontend frame comparison metrics."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    Image = None


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipIf(Image is None, "Pillow is required for frontend image comparison")
class FrontendFrameCompareTest(unittest.TestCase):
    def test_rgb_and_rgb565_counts_are_distinct(self):
        with tempfile.TemporaryDirectory() as temporary:
            left = Path(temporary) / "left.png"
            right = Path(temporary) / "right.png"
            Image.new("RGB", (2, 1), (0, 0, 0)).save(left)
            image = Image.new("RGB", (2, 1), (0, 0, 0))
            image.putpixel((1, 0), (1, 0, 0))
            image.save(right)
            output = subprocess.check_output(
                [sys.executable, str(ROOT / "analysis/scripts/compare_frontend_frames.py"),
                 str(left), str(right), "--region", "0", "0", "2", "1"],
                text=True,
            )
            self.assertIn("exact RGB pixels: 1/2", output)
            self.assertIn("within one level per channel: 2/2", output)
            self.assertIn("exact RGB565 pixels: 2/2", output)


if __name__ == "__main__":
    unittest.main()
