#!/usr/bin/env python3
"""Wall-aware natural CTF driver for the isolated Wine runner (MCR-12 QA aid).

The controller reads only the QA trace (telemetry.bin and fun_state.bin) and sends
6-tick steering/throttle steps through the interactive STEP channel. It never
writes pose, objective, carrier, score, timer or any other game state. The route is
planned over the decoded course's drivable face graph (fun_course_route.py), so the
car follows corridor waypoints instead of heading straight at the objective.

Prerequisites (ignored local data):
  - Course graph dumps: analysis/raw/qa-harness/course-graph/course<N>.txt, produced by
    analysis/qa_harness/course_graph_dump.cpp (see docs/QA-HARNESS.md).
  - Read-only canonical ISO at --iso, and the isolated smoke test must pass
    (run-mcr03-wine.sh runs it before the game starts).

Usage:
  fun_ctf_route_driver.py --world 44 --captures 3 --name RUN_DIR [--max-tick 6900]
  fun_ctf_route_driver.py --mode keep --world 44 --awards 3 --name RUN_DIR [--max-tick 4000]

Keep mode (MCR-12): drives the same wall-aware route to the flag, selects Keep with
the default Score limit (slider value 1 = stored limit 10), and holds the car neutral
after the pickup so the original periodic scoring runs. It stops after --awards
periodic awards and records each award tick, counter and score.

Frames: each interactive STEP makes the shim write one frame pair at its stop tick
(not controllable by config). The driver deletes frames/ and frames_full/ after each
step, so no PPM persists; the run's frame bytes are reported in events.jsonl.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))
from analysis.qa_harness.fun_course_route import (  # noqa: E402
    barrier_clearance,
    load_course_graph,
    locate_face,
    nearest_face,
    route_waypoints,
    segment_midpoint,
    shortest_face_path,
)
from analysis.qa_harness.interactive import parse_step_state, write_step_cmd_atomic  # noqa: E402
from analysis.qa_harness.telemetry import QaTelemetryRecord  # noqa: E402

PROFILE = ROOT / "analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini"
FIXTURE = ROOT / "analysis/raw/qa-harness/fun-minute-natural-expiry-20261203T215143Z/profile-fixture.ini"
PROFILE_SHA = "4cf7647cbc820d0e0c9301e03ab2d4a4dffdc6d3a80745c02a2d981f31294c01"
GRAPH_DIR = ROOT / "analysis/raw/qa-harness/course-graph"
RUN_ROOT = ROOT / "analysis/raw/qa-harness"
NO_CARRIER = 0xFFFFFFFF
UP, DOWN, LEFT, RIGHT = 0x01, 0x02, 0x04, 0x08
STEP_TICKS = 6
LOOKAHEAD = 0.5          # course units along the planned polyline
STEER_DEADBAND = 0.10    # radians
TURN_ANGLE = 1.2         # radians; a larger heading error starts a brake-and-reverse turn
TURN_EXIT = 0.5          # radians; the turn ends once the error falls below this
OFF_ROUTE = 0.6          # course units from the planned polyline before replanning
STUCK_WINDOW = 10        # steps (60 ticks)
STUCK_DISPLACEMENT = 0.08  # course units over the window (normal driving ~0.45)
RECOVERY_LIMIT = 200
# Stuck recovery is suppressed only inside the pickup/capture contact range. The
# world-51 stall (MCR-12) sat 0.31 units from a flag with recovery disabled at 0.6.
RECOVERY_MIN_GOAL = 0.25
PRE_GREEN_TICKS = 360
# Lane hold (opt-in, --lane-hold; MCR-12 world-50 revision). Inside a tight corridor
# (a barrier edge closer than LANE_CLEARANCE) the car is corrected laterally with a
# one-step steer pulse followed by an opposite pulse, which turns the heading by about
# 0.1 rad and back. Off-centre pulses cost about 0.01 units of lateral travel per pair,
# so the lane is held to LANE_TOLERANCE instead of the 0.10 rad deadband used elsewhere.
LANE_CLEARANCE = 1.2     # course units
LANE_TOLERANCE = 0.004   # course units from the polyline centre line
LANE_AHEAD = 0.25        # course units ahead on the segment for the steering sign
# Revision 2: lane hold only on the capture leg (carrier held) and only when the heading
# error is small; the flag leg and turnarounds keep the verified drive_mask behaviour.
LANE_ERROR_MAX = 0.5     # radians


def f32(word: int) -> float:
    return struct.unpack("<f", struct.pack("<I", word))[0]


def s32(word: int) -> int:
    return struct.unpack("<i", struct.pack("<I", word))[0]


def read_latest_telemetry(path: Path) -> QaTelemetryRecord:
    with path.open("rb") as f:
        f.seek(0, os.SEEK_END)
        f.seek(f.tell() - 512)
        return QaTelemetryRecord.unpack(f.read(512))


def read_latest_fun(path: Path) -> tuple[int, ...]:
    return struct.unpack("<23I", path.read_bytes()[-92:])


def wait_paused(qa_io: Path, expected_seq: int, timeout_s: float, proc: subprocess.Popen) -> dict[str, str]:
    deadline = time.monotonic() + timeout_s
    state_path = qa_io / "step_state.txt"
    while time.monotonic() < deadline:
        state = parse_step_state(state_path)
        seq = int(state["CMD_SEQ"]) if state.get("CMD_SEQ", "").isdigit() else 0
        if state.get("STATE") == "PAUSED" and seq >= expected_seq:
            return state
        if state.get("STATE") in ("DONE", "STOPPED", "RACE_ENDED", "MAX_STEPS"):
            return state
        if proc.poll() is not None:
            raise RuntimeError(f"runner exited {proc.returncode}: {state}")
        time.sleep(0.03)
    raise TimeoutError(f"no PAUSED state for command {expected_seq}: {parse_step_state(state_path)}")


def route_clicks(world: int, mode: str) -> list[str]:
    """Menu route (fixed click script).

    CTF keeps the original route, which clicks Minutes (199,225) and never Score, so
    its limit is the one-minute time limit (stored configured time 7200). Keep clicks
    the Score radio (199,193) explicitly; the Keep limit slider is still at value 1.
    """
    if mode == "keep":
        clicks = [
            (35, 320, 240), (48, 80, 154), (61, 80, 398), (66, 531, 411), (68, 444, 449),
            (74, 430, 212), (77, 320, 156), (78, 199, 193), (80, 245, 299), (83, 439, 432),
            (88, 55, 440),
        ]
    else:
        clicks = [
            (35, 320, 240), (48, 80, 154), (61, 80, 398), (66, 531, 411), (68, 444, 449),
            (72, 199, 225), (74, 430, 212), (77, 320, 126), (78, 245, 299), (83, 439, 432),
            (88, 55, 440),
        ]
    arrows = world - 41
    if arrows < 0 or arrows > 10:
        raise ValueError("world must be 41..51")
    t = 92
    for _ in range(arrows):
        clicks.append((t, 510, 239))
        t += 2
    clicks.append((t + 1, 443, 449))
    args: list[str] = []
    for when, x, y in clicks:
        args += ["--click-after", str(when), str(x), str(y)]
    return args


class RouteFollower:
    """Follows a face-corridor polyline; replans when the car leaves the planned faces."""

    def __init__(self, graph) -> None:
        self.graph = graph
        self.goal_key: tuple | None = None
        self.path_faces: set[int] = set()
        self.waypoints: list[tuple[float, float]] = []
        self.seg_idx = 0
        self.replans = 0

    def plan(self, key: tuple, start_pt, start_face: int, goal_pt, goal_face: int) -> None:
        path = shortest_face_path(self.graph, start_face, goal_face)
        self.path_faces = set(path)
        self.waypoints = route_waypoints(self.graph, path, start_pt, goal_pt)
        self.goal_key = key
        self.seg_idx = 0
        self.replans += 1

    def distance(self, pos: tuple[float, float]) -> float:
        """Distance from pos to the whole planned polyline."""
        best = math.inf
        for a, b in zip(self.waypoints, self.waypoints[1:]):
            dx, dy = b[0] - a[0], b[1] - a[1]
            L2 = dx * dx + dy * dy
            t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((pos[0] - a[0]) * dx + (pos[1] - a[1]) * dy) / L2))
            best = min(best, math.hypot(a[0] + t * dx - pos[0], a[1] + t * dy - pos[1]))
        return best

    def target(self, pos: tuple[float, float]) -> tuple[float, float]:
        wp = self.waypoints
        best, best_d, best_t = self.seg_idx, math.inf, 0.0
        for i in range(self.seg_idx, min(self.seg_idx + 8, len(wp) - 1)):
            a, b = wp[i], wp[i + 1]
            dx, dy = b[0] - a[0], b[1] - a[1]
            L2 = dx * dx + dy * dy
            t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((pos[0] - a[0]) * dx + (pos[1] - a[1]) * dy) / L2))
            d = math.hypot(a[0] + t * dx - pos[0], a[1] + t * dy - pos[1])
            if d < best_d:
                best, best_d, best_t = i, d, t
        self.seg_idx = best
        # Walk LOOKAHEAD along the polyline from the projection point.
        a, b = wp[best], wp[best + 1]
        cur = (a[0] + best_t * (b[0] - a[0]), a[1] + best_t * (b[1] - a[1]))
        remaining = LOOKAHEAD
        for j in range(best, len(wp) - 1):
            p, q = (cur if j == best else wp[j]), wp[j + 1]
            seg_len = math.hypot(q[0] - p[0], q[1] - p[1])
            if seg_len >= remaining and seg_len > 0:
                f = remaining / seg_len
                return (p[0] + f * (q[0] - p[0]), p[1] + f * (q[1] - p[1]))
            remaining -= seg_len
        return wp[-1]


def heading_error(rec: QaTelemetryRecord, target: tuple[float, float]) -> float:
    dx, dy = target[0] - rec.pos_x, target[1] - rec.pos_y
    dot = rec.fwd_x * dx + rec.fwd_y * dy
    cross = rec.fwd_x * dy - rec.fwd_y * dx
    return math.atan2(cross, dot)  # > 0 means the target is to the left


def forward_mask(error: float) -> int:
    """Drive forward with the wheel toward the target; the deadband avoids dithering."""
    steer = 0
    if abs(error) > STEER_DEADBAND:
        steer = LEFT if error > 0 else RIGHT
    return UP | steer


def turnaround_mask(error: float) -> int:
    """Reverse with the wheel turned opposite, which swings the nose toward the target."""
    return DOWN | (RIGHT if error > 0 else LEFT)


def drive_mask(error: float, turning: bool) -> tuple[int, bool]:
    """Hysteresis between forward tracking and brake-and-reverse turns."""
    if abs(error) > TURN_ANGLE:
        turning = True
    elif abs(error) < TURN_EXIT:
        turning = False
    return (turnaround_mask(error) if turning else forward_mask(error)), turning


def lane_mask(follower: RouteFollower, rec: QaTelemetryRecord, pos: tuple[float, float],
              pending: int | None) -> tuple[int, int | None, float]:
    """Forward-only lateral correction on the planned segment (opt-in lane hold).

    Returns (mask, pending opposite steer, lateral offset). A non-None pending value
    means the previous step was a correction pulse, so this step cancels its heading.
    """
    if pending is not None:
        return UP | pending, None, 0.0
    a = follower.waypoints[follower.seg_idx]
    b = follower.waypoints[follower.seg_idx + 1]
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = math.hypot(dx, dy)
    if length == 0.0:
        return UP, None, 0.0
    ux, uy = dx / length, dy / length
    t = (pos[0] - a[0]) * ux + (pos[1] - a[1]) * uy
    foot = (a[0] + t * ux, a[1] + t * uy)
    lateral = math.hypot(pos[0] - foot[0], pos[1] - foot[1])
    if lateral <= LANE_TOLERANCE:
        return UP, None, lateral
    ahead = (foot[0] + LANE_AHEAD * ux, foot[1] + LANE_AHEAD * uy)
    side = LEFT if heading_error(rec, ahead) > 0 else RIGHT
    opposite = RIGHT if side == LEFT else LEFT
    return UP | side, opposite, lateral


def purge_frames(qa_io: Path) -> int:
    """Delete per-step PPM frames written by the shim; returns bytes removed."""
    removed = 0
    for sub in ("frames", "frames_full"):
        for p in (qa_io / sub).glob("*.ppm"):
            removed += p.stat().st_size
            p.unlink()
    return removed


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--world", type=int, required=True, choices=[44, 51, 41, 42, 43, 45, 46, 47, 48, 49, 50])
    ap.add_argument("--mode", choices=["ctf", "keep"], default="ctf")
    ap.add_argument("--captures", type=int, default=1)
    ap.add_argument("--awards", type=int, default=3)
    ap.add_argument("--max-tick", type=int, default=6900)
    ap.add_argument("--name", required=True)
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--timeout", default="900")
    ap.add_argument("--lane-hold", action="store_true",
                    help="lateral pulse-pair lane hold inside tight corridors (MCR-12 world 50)")
    ap.add_argument("--audio-trace", action="store_true",
                    help="shim AUDIO_TRACE=1: log every race sound enqueue to qa-io/audio_events.txt")
    args = ap.parse_args()

    graph_path = GRAPH_DIR / f"course{args.world}.txt"
    if not graph_path.is_file():
        raise SystemExit(f"missing course graph {graph_path}; see docs/QA-HARNESS.md")
    graph = load_course_graph(graph_path)
    capture_mid = segment_midpoint(graph.capture_segments[0])
    capture_face = locate_face(graph, *capture_mid)
    if capture_face is None:
        raise SystemExit("capture midpoint is not on a drivable face")

    session = RUN_ROOT / args.name
    qa_io = session / "qa-io"
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io.mkdir(parents=True)
    config = session / "interactive-config.txt"
    # CAPTURE_EVERY=0 and a large RENDER_STRIDE are set, but the shim still writes one
    # frame pair per 6-tick step (observed); delete frames/ and frames_full/ after use.
    config.write_text(
        "MODE=interactive\nFUN_TRACE=1\nFUN_FINISH_TRACE=1\nALLOW_FALSE_START=1\n"
        + ("AUDIO_TRACE=1\n" if args.audio_trace else "") +
        "CAPTURE_EVERY=0\nRENDER_STRIDE=1000000000\n"
        f"MAX_SIM_TICKS={args.max_tick + 1000}\nMAX_TOTAL_STEPS=9000\nEXIT_ON_DONE=1\nPAUSE_AT_START=1\n",
        encoding="ascii",
    )
    backup = session / "profile-before.ini"
    assert hashlib.sha256(PROFILE.read_bytes()).hexdigest() == PROFILE_SHA, "profile not canonical before run"
    shutil.copy2(PROFILE, backup)
    # The fixture is absent from some checkouts; then the canonical prefix profile
    # (hash-checked above) is used unchanged and restored by hash afterwards.
    if FIXTURE.is_file():
        shutil.copy2(FIXTURE, PROFILE)

    clicks = route_clicks(args.world, args.mode)
    last_click = max(int(clicks[i + 1]) for i in range(0, len(clicks), 4))
    env = dict(os.environ, MCR03_TIMEOUT_SECONDS=args.timeout,
               MCR03_CAPTURE_SCREEN="1", MCR03_CAPTURE_DELAY_SECONDS=str(last_click + 10))
    cmd = ["bash", str(ROOT / "analysis/scripts/run-mcr03-wine.sh"),
           "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io), *clicks, args.iso]

    events_log = (session / "events.jsonl").open("w", encoding="utf-8")
    summary = (session / "route_summary.csv").open("w", encoding="utf-8")
    summary.write("tick,x,y,fwd_x,fwd_y,speed,health,face,goal,carrier,score,flag_x,flag_y,path_faces,error,mask\n")
    out = (session / "runner_stdout.log").open("w", encoding="utf-8")
    err = (session / "runner_stderr.log").open("w", encoding="utf-8")

    def emit(kind: str, **kw) -> None:
        row = {"event": kind, **kw}
        events_log.write(json.dumps(row) + "\n")
        events_log.flush()
        print(kind, json.dumps(kw), flush=True)

    proc = None
    seq = 0
    try:
        proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=out, stderr=err, start_new_session=True)
        state = wait_paused(qa_io, 0, 300, proc)
        if state.get("STATE") != "PAUSED":
            raise RuntimeError(f"no pause at start: {state}")
        words = read_latest_fun(qa_io / "fun_state.bin")
        expected_variant = 2 if args.mode == "keep" else 1
        if words[3] != args.world or words[5] != expected_variant:
            raise RuntimeError(f"wrong route: course={words[3]} variant={words[5]}")
        flag = (f32(words[10]), f32(words[11]), f32(words[12]))
        frame_bytes = purge_frames(qa_io)
        emit("start", mode=args.mode, tick=words[0], course=words[3], variant=words[5],
             score_limit=s32(words[6]), configured_time=words[7], flag=list(flag), rng=words[21],
             rng_calls=words[22], capture_mid=list(capture_mid), capture_face=capture_face,
             frame_bytes_removed=frame_bytes)
        awards: list[dict] = []

        follower = RouteFollower(graph)
        carrier_prev = NO_CARRIER
        score_prev = s32(words[15])
        captures = 0
        last_face: int | None = None
        pos_hist: list[tuple[float, float]] = []
        recoveries = 0
        recovery_steps: list[int] = []   # queued (mask,) commands for recovery
        recovery_turn = False
        turnarounds = 0
        turning = False
        lane_pending: int | None = None
        flags_seen: list[dict] = []
        steps = 0
        while True:
            rec = read_latest_telemetry(qa_io / "telemetry.bin")
            words = read_latest_fun(qa_io / "fun_state.bin")
            tick = words[0]
            carrier = words[9]
            score = s32(words[15])
            flag = (f32(words[10]), f32(words[11]), f32(words[12]))
            pos = (rec.pos_x, rec.pos_y)

            if carrier != NO_CARRIER and carrier_prev == NO_CARRIER:
                emit("pickup", tick=tick, car=list(pos), flag=list(flag), score=score,
                     rng=words[21], rng_calls=words[22], health=s32(words[17]))
            if score > score_prev:
                emit("score", tick=tick, score=score, carrier=carrier, counter=s32(words[13]),
                     car=list(pos), flag=list(flag), rng=words[21], rng_calls=words[22])
                if carrier == NO_CARRIER:
                    captures += 1
                    flags_seen.append({"capture_tick": tick, "replacement": list(flag)})
                else:
                    awards.append({"tick": tick, "score": score, "counter_after": s32(words[13])})
                    emit("award", **awards[-1])
            if carrier == NO_CARRIER and carrier_prev != NO_CARRIER and score == score_prev:
                emit("carrier_lost", tick=tick, car=list(pos), flag=list(flag))
            carrier_prev = carrier
            score_prev = score

            if args.mode == "ctf" and captures >= args.captures:
                emit("done", reason="captures", tick=tick, captures=captures)
                break
            if args.mode == "keep" and len(awards) >= args.awards:
                emit("done", reason="awards", tick=tick, awards=[a["tick"] for a in awards])
                break
            # Remaining time is zero in score-limited modes (configured time 0), so the
            # timeout applies only when a time limit is configured.
            timed_out = words[7] != 0 and s32(words[8]) <= 0
            if tick >= args.max_tick or timed_out or words[14] != 0:
                emit("done", reason="time_or_finish", tick=tick, remaining=words[8], finished=words[14])
                break
            if recoveries > RECOVERY_LIMIT:
                emit("done", reason="recovery_limit", tick=tick)
                break

            face = locate_face(graph, pos[0], pos[1], prefer=last_face)
            if face is None:
                face, dist = nearest_face(graph, pos[0], pos[1])
                if dist > 0.3:
                    face = None
            if face is not None:
                last_face = face

            if carrier == NO_CARRIER:
                goal_pt, goal_face, goal_key = flag, locate_face(graph, *flag), ("flag", flag)
                if goal_face is None:
                    goal_face = nearest_face(graph, *flag)[0]
            else:
                goal_pt, goal_face, goal_key = capture_mid, capture_face, ("capture", capture_mid)

            # Keep mode: once carrying, hold the car neutral so only original scoring runs.
            if tick < PRE_GREEN_TICKS or (args.mode == "keep" and carrier != NO_CARRIER):
                mask, error = 0, 0.0
            else:
                start_face = face if face is not None else goal_face
                # Replan only on a new goal or when the car leaves the polyline (not on every face change).
                if follower.goal_key != goal_key or follower.distance(pos) > OFF_ROUTE:
                    follower.plan(goal_key, pos, start_face, goal_pt, goal_face)
                    emit("route", tick=tick, goal=goal_key[0], start_face=start_face,
                         goal_face=goal_face, path_faces=len(follower.path_faces),
                         waypoints=len(follower.waypoints), replans=follower.replans)
                pos_hist.append(pos)
                pos_hist = pos_hist[-STUCK_WINDOW:]
                goal_dist = math.hypot(goal_pt[0] - pos[0], goal_pt[1] - pos[1])
                if recovery_steps:
                    mask = recovery_steps.pop(0)
                    error = 0.0
                    lane_pending = None
                else:
                    error = heading_error(rec, follower.target(pos))
                    moved = math.hypot(pos_hist[-1][0] - pos_hist[0][0], pos_hist[-1][1] - pos_hist[0][1])
                    if len(pos_hist) == STUCK_WINDOW and moved < STUCK_DISPLACEMENT and goal_dist > RECOVERY_MIN_GOAL:
                        recovery_turn = not recovery_turn
                        recoveries += 1
                        emit("recovery", tick=tick, car=list(pos), n=recoveries)
                        # Reverse 4 steps with the wheel turned, then drive forward 6 steps.
                        side = LEFT if recovery_turn else RIGHT
                        mask = DOWN | side
                        recovery_steps = [DOWN | side] * 3 + [UP | (RIGHT if side == LEFT else LEFT)] * 6
                        pos_hist = []
                    elif (args.lane_hold and carrier != NO_CARRIER and abs(error) <= LANE_ERROR_MAX
                          and barrier_clearance(graph, pos[0], pos[1]) < LANE_CLEARANCE):
                        mask, lane_pending, _ = lane_mask(follower, rec, pos, lane_pending)
                        turning = False
                    else:
                        lane_pending = None
                        mask, turning = drive_mask(error, turning)
                        turnarounds += int(turning)
            if steps % 10 == 0:
                summary.write(
                    f"{tick},{pos[0]:.5f},{pos[1]:.5f},{rec.fwd_x:.5f},{rec.fwd_y:.5f},{rec.speed:.4f},"
                    f"{s32(words[17])},{face},{goal_key[0]},{int(carrier != NO_CARRIER)},{score},"
                    f"{flag[0]:.5f},{flag[1]:.5f},{len(follower.path_faces)},{error:.4f},{mask}\n")
                summary.flush()
            steps += 1
            seq += 1
            write_step_cmd_atomic(qa_io, seq, "STEP", ticks=STEP_TICKS, mask=mask)
            state = wait_paused(qa_io, seq, 20, proc)
            if state.get("STATE") != "PAUSED":
                raise RuntimeError(f"run ended while driving: {state}")
            frame_bytes += purge_frames(qa_io)

        seq += 1
        write_step_cmd_atomic(qa_io, seq, "STOP")
        proc.wait(timeout=60)
        frame_bytes += purge_frames(qa_io)
        emit("runner_exit", code=proc.returncode, mode=args.mode, captures=captures,
             awards=[a["tick"] for a in awards], award_intervals=[
                 b["tick"] - a["tick"] for a, b in zip(awards, awards[1:])],
             recoveries=recoveries, replans=follower.replans, turnarounds=turnarounds,
             frame_bytes_removed=frame_bytes)
        return 0
    finally:
        if proc is not None and proc.poll() is None:
            try:
                os.killpg(proc.pid, signal.SIGTERM)
                proc.wait(timeout=10)
            except Exception:
                pass
        shutil.copy2(backup, PROFILE)
        restored = hashlib.sha256(PROFILE.read_bytes()).hexdigest()
        print("PROFILE_RESTORED", restored == PROFILE_SHA, flush=True)
        events_log.close()
        summary.close()
        out.close()
        err.close()


if __name__ == "__main__":
    raise SystemExit(main())
