#!/usr/bin/env python3
"""Unit tests for the live track review Python harness (asset-free)."""

from __future__ import annotations

import json
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

from PIL import Image

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "analysis"))

from review_harness.catalogue import load_catalogue, resolve_track
from review_harness.correlator import freeze_evidence, resolve_anchor
from review_harness.ipc import send_command
from review_harness.replay import rebuilt_course
from review_harness.report import export_backlog, generate_review_report
from review_harness.store import (
    append_feedback_record,
    delete_feedback_record,
    init_session,
    load_feedback_items,
    next_feedback_id,
    save_track_rating,
    update_feedback_record,
)


def _write_ppm(path: Path, color: tuple[int, int, int] = (40, 120, 200)) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    w, h = 16, 12
    data = bytes(color) * (w * h)
    path.write_bytes(f"P6\n{w} {h}\n255\n".encode("ascii") + data)


class TestTrackReviewHarness(unittest.TestCase):
    def test_catalogue_and_resolver(self) -> None:
        cat = load_catalogue(REPO_ROOT)
        self.assertEqual(len(cat), 21)
        self.assertEqual([t.number for t in cat], list(range(1, 22)))
        for track in cat:
            self.assertTrue((REPO_ROOT / track.source_file).is_file(), track.id)
        self.assertEqual(resolve_track("1", cat).id, "saltwind")
        self.assertEqual(resolve_track("penrose", cat).number, 20)
        self.assertTrue(resolve_track("penrose", cat).source_file.endswith("28_penrose.cpp"))
        self.assertEqual(resolve_track("Nineteenth Hole", cat).id, "nineteenth")
        self.assertEqual(resolve_track("Saltwind", cat).number, 1)
        self.assertIsNone(resolve_track("nonexistent-track-xyz", cat))

    def test_a_fix_is_checked_on_the_rebuilt_course(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            league = Path(tmp) / "league.json"
            (Path(tmp) / "saltwind.course").touch()
            self.assertEqual(rebuilt_course(league, "saltwind"), Path(tmp) / "saltwind.course")
            self.assertIsNone(rebuilt_course(None, "saltwind"))
            with self.assertRaisesRegex(RuntimeError, "left the league"):
                rebuilt_course(league, "avalanche")

    def test_voice_latency_correlation_and_evidence_freeze(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            sdir = init_session("unit-test", root)
            att = sdir / "attempts" / "attempt_0001_saltwind"
            att.mkdir(parents=True)

            _write_ppm(sdir / "ring" / "ring_000001.ppm", (10, 20, 30))
            _write_ppm(sdir / "snapshots" / "snap_jerk.ppm", (200, 50, 50))
            _write_ppm(sdir / "ring" / "ring_000002.ppm", (30, 180, 30))

            meta = {
                "schema": 1,
                "attempt_index": 1,
                "track": {"track_id": "saltwind", "track_name": "Saltwind Causeway"},
                "replay": {
                    "start_sim_tick": 0,
                    "total_attempt_ticks": 1200,
                    "inputs_file": "inputs.jsonl",
                    "final_state_digest": "42",
                },
                "summary": {"landing_jerks": 1, "crashes": 0},
            }
            (att / "meta.json").write_text(json.dumps(meta), encoding="utf-8")

            samples = [
                {
                    "attempt_tick": t,
                    "sim_tick": t,
                    "ts_ms": 10000 + t * 8,
                    "u": t / 100.0,
                    "v": 2.0,
                    "pos": [0.0, 0.0, 0.1],
                    "layer": 0,
                    "face_id": 5,
                    "surface": "road",
                    "speed_2d": 2.5,
                    "progress_pct": t / 12.0,
                    "lap": 1,
                    "checkpoint_progress": 1,
                }
                for t in range(0, 1200, 6)
            ]
            (att / "telemetry.jsonl").write_text(
                "\n".join(json.dumps(s) for s in samples) + "\n", encoding="utf-8"
            )
            events = [
                {
                    "seq": 1,
                    "ts_ms": 14000,
                    "attempt_tick": 500,
                    "sim_tick": 500,
                    "type": "landing_jerk",
                    "severity": "issue",
                    "u": 5.0,
                    "v": 2.0,
                    "pos": [0.0, 0.0, 0.3],
                    "layer": 0,
                    "face_id": 5,
                    "surface": "road",
                },
                {
                    "seq": 2,
                    "ts_ms": 18000,
                    "attempt_tick": 1000,
                    "sim_tick": 1000,
                    "type": "manual_bookmark",
                    "severity": "info",
                    "u": 10.0,
                    "v": 2.0,
                    "pos": [0.0, 0.0, 0.1],
                    "layer": 0,
                    "face_id": 9,
                    "surface": "ice",
                },
            ]
            (att / "events.jsonl").write_text(
                "\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8"
            )
            frames = [
                {"attempt_tick": 420, "path": "ring/ring_000001.ppm", "reason": "periodic"},
                {"attempt_tick": 500, "path": "snapshots/snap_jerk.ppm", "reason": "event:landing_jerk"},
                {"attempt_tick": 600, "path": "ring/ring_000002.ppm", "reason": "periodic"},
            ]
            (att / "frames.jsonl").write_text(
                "\n".join(json.dumps(f) for f in frames) + "\n", encoding="utf-8"
            )
            (sdir / "live_state.json").write_text(
                json.dumps(
                    {
                        "phase": "racing",
                        "ts_ms": 19000,
                        "attempt_dir": "attempts/attempt_0001_saltwind",
                    }
                ),
                encoding="utf-8",
            )

            # 1. Unconsumed bookmark takes priority in auto mode.
            bm_anchor = resolve_anchor(sdir, "olha esse ponto aqui", anchor="auto", now_ts_ms=19000)
            self.assertEqual(bm_anchor.anchor_reason, "manual_bookmark")
            self.assertEqual(bm_anchor.anchor_tick, 1000)

            # 2. Once consumed, PT keyword matches landing_jerk!
            kw_anchor = resolve_anchor(
                sdir,
                "nossa que tranco na aterrissagem",
                anchor="auto",
                now_ts_ms=19000,
                consumed_bookmarks={bm_anchor.consumed_bookmark_ts_ms},
            )
            self.assertEqual(kw_anchor.anchor_reason, "keyword_event:landing_jerk")
            self.assertEqual(kw_anchor.anchor_tick, 500)
            self.assertEqual(len(kw_anchor.source_frames), 3)

            # 3. Freeze PNG evidence and verify valid PNG output.
            ev = freeze_evidence(sdir, "FB-0001", kw_anchor)
            self.assertEqual(len(ev["images"]), 3)
            png_path = sdir / ev["images"][0]["png"]
            self.assertTrue(png_path.is_file())
            with Image.open(png_path) as img:
                self.assertEqual(img.format, "PNG")
                self.assertEqual(img.size, (16, 12))

            # 4. Ledger CRUD + rating + backlog export.
            fid = next_feedback_id(sdir)
            self.assertEqual(fid, "FB-0001")
            append_feedback_record(
                sdir,
                {
                    "id": fid,
                    "text": "Tranco na aterrissagem",
                    "category": "jump",
                    "severity": "high",
                    "track_id": "saltwind",
                    "track_name": "Saltwind Causeway",
                    "attempt_dir": kw_anchor.attempt_dir,
                    "anchor_tick": kw_anchor.anchor_tick,
                    "u": kw_anchor.u,
                    "v": kw_anchor.v,
                    "evidence": ev,
                },
            )
            updated = update_feedback_record(sdir, fid, {"severity": "blocker"})
            self.assertEqual(updated["severity"], "blocker")
            save_track_rating(sdir, "saltwind", status="needs-fix", fun=4, visuals=5, difficulty=2)
            cat = load_catalogue(REPO_ROOT)
            rep = generate_review_report(sdir, cat)
            b_md, b_json = export_backlog(sdir, cat)
            self.assertTrue(rep.is_file() and b_md.is_file() and b_json.is_file())
            self.assertIn("FB-0001", b_md.read_text(encoding="utf-8"))
            self.assertTrue(delete_feedback_record(sdir, fid))
            self.assertEqual(len(load_feedback_items(sdir)), 0)

    def test_ipc_ping_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            sdir = Path(tmp)
            cmd_dir = sdir / "commands"
            cmd_dir.mkdir(parents=True)

            def responder() -> None:
                deadline = time.monotonic() + 2.0
                while time.monotonic() < deadline:
                    reqs = list(cmd_dir.glob("req_*.json"))
                    if reqs:
                        req = json.loads(reqs[0].read_text(encoding="utf-8"))
                        reqs[0].unlink()
                        ack = cmd_dir / f"ack_{req['id']}.json"
                        ack.write_text(
                            json.dumps({"id": req["id"], "ok": True, "cmd": req["cmd"]}),
                            encoding="utf-8",
                        )
                        return
                    time.sleep(0.02)

            t = threading.Thread(target=responder, daemon=True)
            t.start()
            ack = send_command(sdir, "ping", timeout_s=2.0)
            t.join(timeout=2.0)
            self.assertTrue(ack.get("ok"))


if __name__ == "__main__":
    unittest.main()
