"""Reject missing, reordered or non-finite audio event comparisons."""
import sys
import subprocess
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "analysis" / "qa_harness"))
from fun_audio_compare import (compare, compare_mixed, mixed_native_events, mixed_original_events,
                               native_events, original_events)


class AudioComparisonTest(unittest.TestCase):
    def test_tick_limit_filters_both_traces(self):
        with tempfile.TemporaryDirectory() as directory:
            run = Path(directory)
            (run / 'qa-io').mkdir()
            (run / 'qa-io' / 'audio_events.txt').write_text(
                'tick=510 call=0x004126d4 id=384 result=1 x=0x3f800000 y=0x40000000\n'
                'tick=654 call=0x004126d4 id=384 result=1 x=0x3f800000 y=0x40000000\n')
            (run / 'native_pair_replay.csv').write_text('q,510,0,384,1,2\n')
            script = Path(__file__).resolve().parents[1] / 'analysis/qa_harness/fun_audio_compare.py'
            result = subprocess.run([sys.executable, str(script), str(run), '--event', '0x4126d4:384',
                                     '--through-tick', '630'], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('"events": 1', result.stdout)
    def test_mixed_keys_preserve_interleaving(self):
        raw = ("tick=510 call=0x00412960 id=397 result=1 x=0x3f800000 y=0x40000000\n"
               "tick=510 call=0x004126d4 id=396 result=2 x=0x40400000 y=0x40800000\n"
               "tick=510 call=0x00412960 id=397 result=3 x=0x40400000 y=0x40800000\n")
        original = mixed_original_events(raw, {(0x412960, 397), (0x4126d4, 396)})
        native = mixed_native_events("q,510,0,397,1,2\nq,510,0,396,3,4\nq,510,0,397,3,4\n",
                                     {396, 397}, 0)
        self.assertEqual(compare_mixed(original, native, 1e-5)["events"], 3)
        with self.assertRaisesRegex(ValueError, "key differs"):
            compare_mixed(original, [native[1], native[0], native[2]], 1e-5)

    def test_order_and_float_words(self):
        original = original_events(
            "tick=538 call=0x004126d4 id=381 result=1 x=0x3f800000 y=0x40000000\n"
            "tick=538 call=0x004126d4 id=381 result=2 x=0x40400000 y=0x40800000\n", 381, 0x4126d4)
        native = native_events("q,538,0,381,1,2\nq,538,0,381,3,4\n", 381, 0)
        self.assertEqual(compare(original, native, 1e-5)["events"], 2)
        with self.assertRaisesRegex(ValueError, "event 0 differs"):
            compare(original, list(reversed(native)), 1e-5)
        with self.assertRaisesRegex(ValueError, "count differs"):
            compare(original, native[:1], 1e-5)
        with self.assertRaisesRegex(ValueError, "at least one"):
            compare([], [], 1e-5)
        with self.assertRaises(ValueError):
            compare(original, [(538, float("nan"), 2), native[1]], 1e-5)


if __name__ == "__main__":
    unittest.main()
