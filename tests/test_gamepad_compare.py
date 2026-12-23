"""Unit tests for tools/gamepad_compare.py (hardware-free)."""

from __future__ import annotations

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import gamepad_compare as gc  # noqa: E402


MS = 1_000_000


class TestEvdevNormalizer(unittest.TestCase):
    def test_ds4_axes_hat_and_buttons(self) -> None:
        norm = gc.EvdevNormalizer()
        norm.apply_event(gc.EV_ABS, gc.ABS_X, 0)
        norm.apply_event(gc.EV_ABS, gc.ABS_Y, 128)
        norm.apply_event(gc.EV_ABS, gc.ABS_RX, 255)
        norm.apply_event(gc.EV_ABS, gc.ABS_Z, 127)
        norm.apply_event(gc.EV_ABS, gc.ABS_RZ, 255)
        norm.apply_event(gc.EV_ABS, gc.ABS_HAT0X, -1)
        norm.apply_event(gc.EV_ABS, gc.ABS_HAT0Y, 1)
        norm.apply_event(gc.EV_KEY, 304, 1)  # BTN_SOUTH
        norm.apply_event(gc.EV_KEY, 307, 1)  # BTN_NORTH (Triangle)
        norm.apply_event(gc.EV_KEY, 308, 1)  # BTN_WEST (Square)
        axes, btn = norm.snapshot()
        self.assertAlmostEqual(axes[0], -1.0, places=3)
        self.assertAlmostEqual(axes[1], 0.0, places=3)
        self.assertAlmostEqual(axes[2], 1.0, places=3)
        self.assertAlmostEqual(axes[4], 127 / 255.0, places=3)
        self.assertAlmostEqual(axes[5], 1.0, places=3)
        expected = (1 << 0) | (1 << 2) | (1 << 3) | gc.BIT_DPAD_LEFT | gc.BIT_DPAD_DOWN
        self.assertEqual(btn, expected)

        # Release hat and square.
        norm.apply_event(gc.EV_ABS, gc.ABS_HAT0X, 0)
        norm.apply_event(gc.EV_ABS, gc.ABS_HAT0Y, 0)
        norm.apply_event(gc.EV_KEY, 308, 0)
        _, btn2 = norm.snapshot()
        self.assertEqual(btn2, (1 << 0) | (1 << 3))


class TestComparator(unittest.TestCase):
    def _base_records(self) -> list[dict]:
        return [
            {"t_ns": 0, "kind": "event", "event": "drive_start"},
            {"t_ns": 10 * MS, "kind": "phys_evdev", "axes": [0, 0, 0, 0, 0, 0], "buttons": 0},
            {"t_ns": 12 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 0], "buttons": 0},
            {"t_ns": 12 * MS, "kind": "drive_poll", "focused": True, "held_axes": 0, "held_buttons": 0, "steer": 0, "throttle": 0, "brake": 0},
        ]

    def test_clean_session_has_zero_anomalies(self) -> None:
        comp = gc.Comparator()
        recs = self._base_records() + [
            {"t_ns": 50 * MS, "kind": "phys_evdev", "axes": [0, 0, 0, 0, 0, 1.0], "buttons": 0},
            {"t_ns": 58 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 1.0], "buttons": 0},
            {"t_ns": 60 * MS, "kind": "drive_poll", "focused": True, "held_axes": 0, "held_buttons": 0, "steer": 0, "throttle": 1.0, "brake": 0},
            {"t_ns": 100 * MS, "kind": "rumble", "action": "start", "instance": 1, "low": 20000, "high": 5000, "duration_ms": 70, "ok": True, "error": ""},
            {"t_ns": 150 * MS, "kind": "rumble", "action": "stop", "instance": 1, "low": 0, "high": 0, "duration_ms": 0, "ok": True, "error": ""},
        ]
        for r in recs:
            comp.ingest(r)
        self.assertEqual(comp.anomalies, [])
        self.assertEqual(comp.stats.phys_transitions, 1)
        self.assertAlmostEqual(comp.stats.max_phys_to_sdl_ms, 8.0, places=2)
        self.assertAlmostEqual(comp.stats.max_phys_to_game_ms, 10.0, places=2)
        self.assertEqual(comp.stats.rumble_starts, 1)
        self.assertEqual(comp.stats.rumble_stops, 1)

    def test_sdl_mismatch_detected(self) -> None:
        comp = gc.Comparator()
        recs = self._base_records() + [
            {"t_ns": 50 * MS, "kind": "phys_evdev", "axes": [0, 0, 0, 0, 0, 1.0], "buttons": 0},
            {"t_ns": 90 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 0.0], "buttons": 0},
            {"t_ns": 130 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 0.0], "buttons": 0},
        ]
        for r in recs:
            comp.ingest(r)
        codes = [a.code for a in comp.anomalies]
        self.assertIn("INPUT_MISMATCH_SDL", codes)

    def test_drive_lockout_detected(self) -> None:
        comp = gc.Comparator()
        recs = self._base_records() + [
            {"t_ns": 50 * MS, "kind": "phys_evdev", "axes": [0, 0, 0, 0, 0, 1.0], "buttons": 0},
            {"t_ns": 55 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 1.0], "buttons": 0},
            {"t_ns": 55 * MS, "kind": "drive_poll", "focused": True, "held_axes": 1 << 5, "held_buttons": 0, "steer": 0, "throttle": 0, "brake": 0},
        ]
        for r in recs:
            comp.ingest(r)
        self.assertIn("INPUT_LOCKED_OUT", [a.code for a in comp.anomalies])

    def test_poll_gap_detected(self) -> None:
        comp = gc.Comparator()
        recs = self._base_records() + [
            {"t_ns": 260 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 0], "buttons": 0},
        ]
        for r in recs:
            comp.ingest(r)
        self.assertNotIn("POLL_GAP", [a.code for a in comp.anomalies])
        comp.ingest(
            {"t_ns": 760 * MS, "kind": "sdl_poll", "instance": 1, "connected": True, "axes": [0, 0, 0, 0, 0, 0], "buttons": 0}
        )
        self.assertIn("POLL_GAP", [a.code for a in comp.anomalies])

    def test_hidraw_stall_and_contention_detected(self) -> None:
        comp = gc.Comparator()
        comp.ingest({"t_ns": 0, "kind": "hidraw_stat", "max_gap_ms": 4.2, "dup_counter_ms": 200.0})
        self.assertEqual(comp.anomalies, [])
        comp.ingest({"t_ns": 25 * MS, "kind": "hidraw_stat", "max_gap_ms": 4.2, "dup_counter_ms": 600.0})
        comp.ingest({"t_ns": 50 * MS, "kind": "hidraw_stat", "max_gap_ms": 45.0, "dup_counter_ms": 0.0})
        comp.ingest({"t_ns": 100 * MS, "kind": "hidraw_holders", "path": "/dev/hidraw5", "holders": [{"pid": 10, "comm": "launcher"}, {"pid": 20, "comm": "game"}]})
        codes = [a.code for a in comp.anomalies]
        self.assertEqual(codes.count("HIDRAW_COUNTER_FREEZE"), 1)
        self.assertEqual(codes.count("HIDRAW_STALL"), 1)
        self.assertIn("HIDRAW_CONTENTION", codes)
        self.assertAlmostEqual(comp.stats.max_hidraw_dup_counter_ms, 600.0, places=2)

    def test_rumble_fail_and_unstopped_detected(self) -> None:
        comp = gc.Comparator()
        comp.ingest({"t_ns": 0, "kind": "rumble", "action": "start", "instance": 1, "low": 10000, "high": 0, "duration_ms": 70, "ok": False, "error": "EPIPE"})
        comp.ingest({"t_ns": 10 * MS, "kind": "rumble", "action": "start", "instance": 1, "low": 25000, "high": 0, "duration_ms": 70, "ok": True, "error": ""})
        comp.ingest({"t_ns": 250 * MS, "kind": "event", "event": "focus_lost"})
        comp.ingest({"t_ns": 260 * MS, "kind": "rumble", "action": "start", "instance": 2, "low": 30000, "high": 0, "duration_ms": 70, "ok": True, "error": ""})
        comp.check_timers(500 * MS)
        codes = [a.code for a in comp.anomalies]
        self.assertEqual(codes.count("RUMBLE_FAIL"), 1)
        self.assertEqual(codes.count("RUMBLE_UNSTOPPED"), 2)

    def test_cli_analyze_subcommand(self) -> None:
        records = self._base_records() + [
            {"t_ns": 100 * MS, "kind": "rumble", "action": "start", "instance": 1, "low": 12345, "high": 0, "duration_ms": 70, "ok": False, "error": "broken"},
            {"t_ns": 110 * MS, "kind": "hidraw_holders", "path": "/dev/hidraw5", "holders": [{"pid": 1, "comm": "a"}, {"pid": 2, "comm": "b"}]},
        ]
        with tempfile.TemporaryDirectory() as tmp:
            session = Path(tmp) / "session.jsonl"
            session.write_text("\n".join(json.dumps(r) for r in records) + "\n", encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(REPO_ROOT / "tools" / "gamepad_compare.py"), "analyze", str(session)],
                check=True,
                capture_output=True,
                text=True,
            )
            self.assertIn("RUMBLE_FAIL", proc.stdout)
            self.assertIn("HIDRAW_CONTENTION", proc.stdout)


if __name__ == "__main__":
    unittest.main()
