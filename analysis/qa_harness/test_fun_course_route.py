"""Offline checks for fun_course_route on decoded course dumps (MCR-12).

Needs analysis/raw/qa-harness/course-graph/course<N>.txt, produced by
course_graph_dump.cpp from the canonical DAT. Skips when they are absent.
Run: python3 -m unittest analysis/qa_harness/test_fun_course_route.py
"""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))
from analysis.qa_harness.fun_course_route import (  # noqa: E402
    barrier_clearance,
    load_course_graph,
    locate_face,
    route_waypoints,
    segment_midpoint,
    shortest_face_path,
    validate_route,
)

GRAPH_DIR = ROOT / "analysis/raw/qa-harness/course-graph"
# Start car position (first telemetry row of the MCR-12 world-44 run) and observed flags.
CASES = {
    44: ((0.332449883, 0.4), [(4.21875, -6.5625), (3.75, 7.96875)]),
    51: ((8.61886787, 0.025), [(-3.75, -2.34375)]),
}


@unittest.skipUnless(all((GRAPH_DIR / f"course{w}.txt").is_file() for w in CASES),
                     "course graph dumps absent (ignored local data)")
class FunCourseRouteTest(unittest.TestCase):
    def test_capture_line_spans_corridor(self) -> None:
        for world in CASES:
            g = load_course_graph(GRAPH_DIR / f"course{world}.txt")
            self.assertEqual(len(g.capture_segments), 1)
            for p in g.capture_segments[0]:
                # Both capture endpoints sit on barrier edges: the line crosses the whole corridor.
                self.assertLess(barrier_clearance(g, *p), 1e-3)  # float32 dump precision
            self.assertIsNotNone(locate_face(g, *segment_midpoint(g.capture_segments[0])))

    def test_routes_connected_and_inside_drivable_faces(self) -> None:
        for world, (start, flags) in CASES.items():
            g = load_course_graph(GRAPH_DIR / f"course{world}.txt")
            cap = segment_midpoint(g.capture_segments[0])
            cap_face = locate_face(g, *cap)
            for flag in flags:
                flag_face = locate_face(g, *flag)
                self.assertIsNotNone(flag_face, f"flag {flag} not on a face")
                legs = [(start, flag, locate_face(g, *start), flag_face),
                        (flag, cap, flag_face, cap_face)]
                for src_pt, dst_pt, src_face, dst_face in legs:
                    path = shortest_face_path(g, src_face, dst_face)
                    wp = route_waypoints(g, path, src_pt, dst_pt)
                    m = validate_route(g, path, wp)
                    self.assertTrue(m["connected"])
                    self.assertTrue(m["inside_faces"])
                    self.assertGreater(m["min_barrier_clearance"], 0.1)


if __name__ == "__main__":
    unittest.main()
