"""Asset-free checks for the frontend parity manifest and comparator."""

import copy
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    Image = None


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "analysis/scripts"))
import mcr_frontend_parity as parity  # noqa: E402


def entry(identifier, original, digest, native=True):
    return {"id": identifier, "screen": "main_menu",
            "original": {"path": original, "sha256": digest, "crop": [0, 0, 640, 480]},
            "native": {"scenario": "menus", "capture": identifier} if native else None,
            "regions": {"corner": [0, 0, 2, 1]}}


class ManifestTest(unittest.TestCase):
    def load(self, entries):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "manifest.json"
            path.write_text(json.dumps({"entries": entries}))
            return parity.load_manifest(path)

    def test_rejects_bad_entries(self):
        good = entry("a", "analysis/raw/a.png", "0" * 64)
        self.load([good])
        for key, value in (("regions", {"wide": [1, 0, 640, 1]}), ("native", None),
                           ("id", "../a")):
            bad = copy.deepcopy(good)
            bad[key] = value
            with self.assertRaises(ValueError):
                self.load([bad])
        with self.assertRaises(ValueError):
            self.load([good, good])
        outside = entry("a", "docs/a.png", "0" * 64)
        with self.assertRaises(ValueError):
            self.load([outside])

    def test_tracked_manifest_names_existing_scenario_checkpoints(self):
        manifest = parity.load_manifest(parity.MANIFEST)
        for item in manifest["entries"]:
            if item["native"] is None:
                continue
            scenario = json.loads((ROOT / "analysis/qa_harness/scenarios" /
                                   (item["native"]["scenario"] + ".json")).read_text())
            self.assertIn(item["native"]["capture"],
                          [step["capture"] for step in scenario["steps"]], item["id"])


@unittest.skipIf(Image is None, "Pillow is required for frontend image comparison")
class EvaluateTest(unittest.TestCase):
    def test_metrics_ordering_newest_run_and_skips(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "analysis/raw").mkdir(parents=True)
            original = root / "analysis/raw/original.png"
            Image.new("RGB", (1024, 768)).save(original)
            digest = hashlib.sha256(original.read_bytes()).hexdigest()

            def native(run, name, red_pixels, level=255):
                directory = root / "runs/menus" / run
                directory.mkdir(parents=True, exist_ok=True)
                image = Image.new("RGB", (640, 480))
                for x in range(red_pixels):
                    image.putpixel((x, 0), (level, 0, 0))
                image.save(directory / f"{name}.bmp")

            native("1", "close", 640)
            native("2", "close", 1)
            native("2", "far", 3)
            native("2", "low", 4, level=7)  # invisible after RGB565 reduction
            path = "analysis/raw/original.png"
            manifest = {"entries": [
                entry(name, path, digest) for name in ("close", "far", "low", "absent")
            ] + [entry("gone", "analysis/raw/gone.png", digest)]}
            report = parity.evaluate(manifest, root, root / "runs", root / "out")
            self.assertEqual([item["id"] for item in report["results"]],
                             ["far", "close", "low"])
            full = report["results"][1]["regions"]["full"]
            self.assertEqual(full["pixels"] - full["exact_rgb565"], 1)
            low = report["results"][2]["regions"]["full"]
            self.assertEqual(low["pixels"] - low["exact_rgb"], 4)
            self.assertEqual(low["exact_rgb565"], low["pixels"])
            self.assertEqual(low["mean_absolute_rgb_error"], 28 / (640 * 480 * 3))
            self.assertEqual({item["id"] for item in report["skipped"]},
                             {"absent", "gone"})
            self.assertTrue((root / "out/far/triptych.png").is_file())
            self.assertIn("| 1 | far |", parity.markdown(report))
            manifest["entries"][0]["original"]["sha256"] = "1" * 64
            with self.assertRaises(ValueError):
                parity.evaluate(manifest, root, root / "runs", root / "out")


if __name__ == "__main__":
    unittest.main()
