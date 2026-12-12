"""Asset-free controls for a continuous two-match Keep capture."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import keep_capture as capture, keep_oracle as keep
from analysis.qa_harness.state_oracle import Sample


class KeepTest(unittest.TestCase):
    def test_match_split_requires_both_full_grids(self):
        first = [(i,) for i in range(capture.FIRST_END+1)]
        second = [(i,) for i in range(capture.SECOND_END+1)]
        self.assertEqual(keep.boundaries(first+second), len(first))
        for rows in (first, first[1:]+second, first[:-1]+second, first+second[:-1], first+first+second):
            with self.assertRaisesRegex(ValueError, "incomplete|missing"):
                keep.boundaries(rows)

    def test_acquisition_precedes_scoring_and_finish(self):
        events = []
        rows = [Sample(t, {}) for t in (-2, -1, 0, 739, 979, 2908)]
        state = [(-1, 1, 0, 0), (0, 239, 1, 0), (0, 240, 2, 0), (0, 240, 2, 1)]
        list(keep.attach(rows, state, events))
        self.assertEqual([(e["tick"], e["sequence"], e["kind"]) for e in events],
                         [(739, 0, 1), (739, 1, 2), (979, 0, 2), (2908, 0, 3)])
        with self.assertRaisesRegex(ValueError, "awards"):
            keep.schedule(events)
        for wrong in (state[:-1], state + [state[-1]]):
            with self.assertRaisesRegex(ValueError, "missing|trailing"):
                list(keep.attach(rows, wrong, []))

    def test_award_cadence_and_runout(self):
        events = [dict(tick=739, kind=1, payload=0), dict(tick=739, kind=2, payload=1)]
        events += [dict(tick=979+241*i, kind=2, payload=i+2) for i in range(9)]
        events.append(dict(tick=2908, kind=3, payload=1))
        self.assertEqual(keep.schedule(events)[-1], (2907, 10))
        for i in range(len(events)):
            changed = [dict(e) for e in events]
            changed[i]["tick"] += 1
            with self.assertRaises(ValueError):
                keep.schedule(changed)


if __name__ == "__main__":
    unittest.main()
