"""Synthetic checks for the local audio correlation helper."""
import importlib.util
import pathlib
import unittest

try:
    import numpy as np
except ImportError:
    np = None


@unittest.skipIf(np is None, "requires numpy")
class FrontendAudioCorrelationTest(unittest.TestCase):
    def test_scaled_offset_signal_and_invalid_templates(self):
        path = pathlib.Path(__file__).resolve().parents[1] / "analysis/scripts/analyze_frontend_audio.py"
        spec = importlib.util.spec_from_file_location("frontend_audio_analysis", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        template = np.array([0., 1., -0.25, 0.6, -1., 0.1])
        window = np.zeros(40)
        window[17:23] = template * 0.3 + 0.04
        offset, score = module.best_correlation(window, template)
        self.assertEqual(offset, 17)
        self.assertAlmostEqual(score, 1.0)
        with self.assertRaises(ValueError):
            module.best_correlation(window, np.ones(3))
        with self.assertRaises(ValueError):
            module.best_correlation(window[:2], template)


if __name__ == "__main__":
    unittest.main()
