#!/usr/bin/env python3
"""Natural pickup route on the isolated original runner (MCR-13 pickups).

Drives one player through the original CTF menu route on a world (default 41) and
steers over live pickups without writing any game state. Targets come from the
race-entry object pool (`fun_object_pool.bin`, read once) and are chosen as a chain:

  G1 nearest Ammo Up (definition 10) to the start   -> full front ammo, no state change
  G2 nearest Armor Up (definition 9) to G1          -> full health, no state change
  FIRE one Laser round (mask 0x40, one step)         -> front ammo 1 -> 0
  G3 nearest Ammo Up (definition 10) to G2          -> refill 0 -> 1

Collection is detected from the shim's `audio_events.txt` (key 419 for Ammo Up, 420 for
Armor Up, logged at the collected object's position). Route, stuck recovery and the
pre-green wait are the ones in `fun_ctf_route_driver.py`. The run writes `events.jsonl`,
`route_summary.csv` and the usual qa-io files under analysis/raw/qa-harness/<name>/.
The profile is restored by hash on exit; the isolated smoke test runs first.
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
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from fun_ctf_route_driver import (  # noqa: E402
    DOWN, FIXTURE, GRAPH_DIR, LEFT, OFF_ROUTE, PRE_GREEN_TICKS, PROFILE, PROFILE_SHA,
    RECOVERY_LIMIT, RECOVERY_MIN_GOAL, RIGHT, ROOT, RUN_ROOT, STEP_TICKS, STUCK_DISPLACEMENT,
    STUCK_WINDOW, UP, RouteFollower, drive_mask, heading_error, purge_frames,
    read_latest_fun, read_latest_telemetry, s32, wait_paused,
)
from analysis.qa_harness.fun_course_route import load_course_graph, locate_face, nearest_face  # noqa: E402
from analysis.qa_harness.interactive import write_step_cmd_atomic  # noqa: E402

FIRE = 0x40
POOL_ROW = 32
AMMO_KIND, ARMOR_KIND = 10, 9
AMMO_SOUND, ARMOR_SOUND = 419, 420
TAIL_TICKS = 60


def pickup_clicks(world: int) -> list[str]:
    """CTF menu route with one garage purchase of a level-1 Laser (front slot 0).

    The Fun options money setting (73,555,259) is needed: the default garage has 200
    credits and purchases fail with "Not enough money!" (fun_upgrade_runtime.py). The
    garage steps follow fun_upgrade_runtime.build_named_clicks: championship menu,
    garage, Weapons cell 1 at (54,402) (Laser, WEAPON_CELLS in fun_duel_run.py), back,
    course selector, start. Clicks are fixed-time; the run is not gated on screens.
    """
    if world != 41:
        raise ValueError("the purchase route is recorded for world 41")
    steps = [
        (35, 320, 240), (48, 80, 154), (61, 80, 398), (66, 531, 411), (68, 444, 449),
        (72, 199, 225), (73, 555, 259), (74, 430, 212), (77, 320, 126), (78, 245, 299),
        (82, 439, 432), (86, 170, 441), (90, 54, 402), (94, 596, 456), (98, 55, 440),
        (102, 443, 449),
    ]
    args: list[str] = []
    for when, x, y in steps:
        args += ["--click-after", str(when), str(x), str(y)]
    return args


def read_pool(path: Path) -> list[dict]:
    """Live records of fun_object_pool.bin: +0 x, +4 y, +8 z (float32), +0xc kind (word),
    +0x10 lifetime (negative means free). Slot index is the record position."""
    data = path.read_bytes()
    live = []
    for slot in range(len(data) // POOL_ROW):
        base = slot * POOL_ROW
        x, y, z = struct.unpack_from("<fff", data, base)
        kind = struct.unpack_from("<h", data, base + 0xC)[0]
        life = struct.unpack_from("<i", data, base + 0x10)[0]
        if life >= 0:
            live.append({"slot": slot, "kind": kind, "x": x, "y": y, "z": z})
    return live


def nearest(objs: list[dict], kind: int, ref: tuple[float, float], exclude: set[int],
            graph) -> dict | None:
    cands = [o for o in objs if o["kind"] == kind and o["slot"] not in exclude
             and locate_face(graph, o["x"], o["y"]) is not None]
    if not cands:
        return None
    return min(cands, key=lambda o: math.hypot(o["x"] - ref[0], o["y"] - ref[1]))


def read_audio(path: Path, seen: int) -> tuple[list[dict], int]:
    """New audio enqueue rows after `seen` lines; rows for pickup keys only."""
    if not path.exists():
        return [], seen
    lines = path.read_text(encoding="ascii", errors="replace").splitlines()
    rows = []
    for line in lines[seen:]:
        fields = dict(part.split("=", 1) for part in line.split() if "=" in part)
        if fields.get("id") in ("419", "420", "421", "423"):
            rows.append({"tick": int(fields["tick"]), "id": int(fields["id"]),
                         "call": fields.get("call"), "x": fields.get("x"), "y": fields.get("y")})
    return rows, len(lines)


def pick_target(pool: list[dict], kind: int, car: tuple[float, float], excluded: set[int],
                graph) -> dict | None:
    """Nearest live race-entry object of `kind` to the car, not yet tried or collected."""
    return nearest(pool, kind, car, excluded, graph)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--world", type=int, default=41, choices=[41])
    ap.add_argument("--name", required=True)
    ap.add_argument("--iso", default="/mnt/asphalt")
    ap.add_argument("--timeout", default="900")
    ap.add_argument("--max-tick", type=int, default=6000)
    ap.add_argument("--retarget-ticks", type=int, default=900,
                    help="ticks on one target before the next nearest object is chosen")
    args = ap.parse_args()

    graph_path = GRAPH_DIR / f"course{args.world}.txt"
    if not graph_path.is_file():
        raise SystemExit(f"missing course graph {graph_path}; see docs/QA-HARNESS.md")
    graph = load_course_graph(graph_path)

    session = RUN_ROOT / args.name
    if session.exists():
        raise SystemExit(f"refusing to reuse existing run dir {session}")
    qa_io = session / "qa-io"
    qa_io.mkdir(parents=True)
    config = session / "interactive-config.txt"
    config.write_text(
        "MODE=interactive\nFUN_TRACE=1\nFUN_FINISH_TRACE=1\nAUDIO_TRACE=1\nALLOW_FALSE_START=1\n"
        "CAPTURE_EVERY=0\nRENDER_STRIDE=1000000000\n"
        f"MAX_SIM_TICKS={args.max_tick + 1000}\nMAX_TOTAL_STEPS=9000\nEXIT_ON_DONE=1\nPAUSE_AT_START=1\n",
        encoding="ascii",
    )
    assert hashlib.sha256(PROFILE.read_bytes()).hexdigest() == PROFILE_SHA, "profile not canonical before run"
    backup = session / "profile-before.ini"
    shutil.copy2(PROFILE, backup)
    # The synthetic route fixture named in fun_ctf_route_driver.py is absent from this
    # checkout; the canonical prefix profile (hash-checked above) is then used unchanged.
    profile_source = "fixture" if FIXTURE.is_file() else "canonical"
    if FIXTURE.is_file():
        shutil.copy2(FIXTURE, PROFILE)

    clicks = pickup_clicks(args.world)
    last_click = max(int(clicks[i + 1]) for i in range(0, len(clicks), 4))
    env = dict(os.environ, MCR03_TIMEOUT_SECONDS=args.timeout,
               MCR03_CAPTURE_SCREEN="1", MCR03_CAPTURE_DELAY_SECONDS=str(last_click + 10))
    cmd = ["bash", str(ROOT / "analysis/scripts/run-mcr03-wine.sh"),
           "--qa-shim-config", str(config), "--qa-io-dir", str(qa_io), *clicks, args.iso]

    events_log = (session / "events.jsonl").open("w", encoding="utf-8")
    summary = (session / "route_summary.csv").open("w", encoding="utf-8")
    summary.write("tick,x,y,fwd_x,fwd_y,speed,health,action,ammo,error,mask\n")
    out = (session / "runner_stdout.log").open("w", encoding="utf-8")
    err = (session / "runner_stderr.log").open("w", encoding="utf-8")

    def emit(kind: str, **kw) -> None:
        events_log.write(json.dumps({"event": kind, **kw}) + "\n")
        events_log.flush()
        print(kind, json.dumps(kw), flush=True)

    # Plan: ammo (full), armor (full), fire one round, ammo (depleted).
    plan = [("fire", None, None), ("ammo_depleted", AMMO_KIND, AMMO_SOUND),
            ("armor", ARMOR_KIND, ARMOR_SOUND), ("ammo_full", AMMO_KIND, AMMO_SOUND)]
    proc = None
    seq = 0
    frame_bytes = 0
    try:
        proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=out, stderr=err, start_new_session=True)
        state = wait_paused(qa_io, 0, 300, proc)
        if state.get("STATE") != "PAUSED":
            raise RuntimeError(f"no pause at start: {state}")
        words = read_latest_fun(qa_io / "fun_state.bin")
        if words[3] != args.world or words[5] != 1:
            raise RuntimeError(f"wrong route: course={words[3]} variant={words[5]}")
        pool = read_pool(qa_io / "fun_object_pool.bin")
        start_rec = read_latest_telemetry(qa_io / "telemetry.bin")
        frame_bytes = purge_frames(qa_io)
        emit("start", tick=words[0], course=words[3], variant=words[5], pool_live=len(pool),
             profile_source=profile_source, start=[start_rec.pos_x, start_rec.pos_y],
             frame_bytes_removed=frame_bytes)

        follower = RouteFollower(graph)
        ai = 0
        target: dict | None = None
        tried: set[int] = set()
        consumed: set[int] = set()
        goal_start = PRE_GREEN_TICKS
        goal_recoveries = 0
        turning = False
        recoveries = 0
        recovery_steps: list[int] = []
        recovery_turn = False
        pos_hist: list[tuple[float, float]] = []
        audio_seen = 0
        steps = 0
        done_tick: int | None = None
        while True:
            rec = read_latest_telemetry(qa_io / "telemetry.bin")
            words = read_latest_fun(qa_io / "fun_state.bin")
            tick = words[0]
            pos = (rec.pos_x, rec.pos_y)
            rows, audio_seen = read_audio(qa_io / "audio_events.txt", audio_seen)
            for row in rows:
                emit("sound", **row)
            ammo = read_latest_refill_remaining(qa_io / "fun_refill.bin")

            if ai < len(plan) and plan[ai][0] != "fire":
                name, kind, sound = plan[ai]
                hit = [r for r in rows if r["id"] == sound and r["tick"] >= goal_start]
                if hit:
                    emit("collected", name=name, tick=hit[0]["tick"], ammo=ammo,
                         health=s32(words[17]), car=list(pos), target_slot=target["slot"])
                    consumed.add(target["slot"])
                    ai += 1
                    target = None
                    tried = set()
                    follower.goal_key = None
                    pos_hist = []
                    recovery_steps = []
                    goal_recoveries = 0
                    goal_start = tick
                    continue
            if ai < len(plan) and plan[ai][0] == "fire" and tick < PRE_GREEN_TICKS:
                mask, error = 0, 0.0   # hold until the pre-green wait is over
            elif ai < len(plan) and plan[ai][0] == "fire":
                seq += 1
                write_step_cmd_atomic(qa_io, seq, "STEP", ticks=STEP_TICKS, mask=FIRE)
                emit("fire", tick=tick, mask=FIRE)
                state = wait_paused(qa_io, seq, 20, proc)
                if state.get("STATE") != "PAUSED":
                    raise RuntimeError(f"run ended while firing: {state}")
                frame_bytes += purge_frames(qa_io)
                ai += 1
                goal_start = tick + STEP_TICKS
                continue
            if ai >= len(plan):
                if done_tick is None:
                    done_tick = tick
                if tick >= done_tick + TAIL_TICKS:
                    emit("done", reason="sequence_complete", tick=tick)
                    break
            if tick >= args.max_tick:
                emit("done", reason="max_tick", tick=tick, pending=ai)
                break
            if recoveries > RECOVERY_LIMIT:
                emit("done", reason="recovery_limit", tick=tick, pending=ai)
                break

            if ai >= len(plan) or plan[ai][0] == "fire":
                pass
            else:
                mask, error = 0, 0.0
                kind = plan[ai][1]
                if target is None or (tick - goal_start > args.retarget_ticks):
                    if target is not None:
                        tried.add(target["slot"])
                        emit("retarget", tick=tick, abandoned=target["slot"])
                    target = pick_target(pool, kind, pos, tried | consumed, graph)
                    if target is None:
                        emit("done", reason="no_target", tick=tick, pending=ai)
                        break
                    tried.add(target["slot"])
                    goal_start = tick
                    goal_recoveries = 0
                    follower.goal_key = None
                    emit("target", tick=tick, name=plan[ai][0], slot=target["slot"],
                         x=target["x"], y=target["y"])
                goal_pt = (target["x"], target["y"])
                goal_face = locate_face(graph, *goal_pt)
                if goal_face is None:
                    goal_face = nearest_face(graph, *goal_pt)[0]
                face = locate_face(graph, pos[0], pos[1])
                if face is None:
                    face = nearest_face(graph, pos[0], pos[1])[0]
                goal_key = ("pickup", target["slot"])
                if tick >= PRE_GREEN_TICKS:
                    if follower.goal_key != goal_key or follower.distance(pos) > OFF_ROUTE:
                        follower.plan(goal_key, pos, face, goal_pt, goal_face)
                        emit("route", tick=tick, slot=target["slot"], replans=follower.replans,
                             waypoints=len(follower.waypoints))
                    pos_hist.append(pos)
                    pos_hist = pos_hist[-STUCK_WINDOW:]
                    goal_dist = math.hypot(goal_pt[0] - pos[0], goal_pt[1] - pos[1])
                    if recovery_steps:
                        mask = recovery_steps.pop(0)
                    else:
                        error = heading_error(rec, follower.target(pos))
                        moved = math.hypot(pos_hist[-1][0] - pos_hist[0][0], pos_hist[-1][1] - pos_hist[0][1])
                        if len(pos_hist) == STUCK_WINDOW and moved < STUCK_DISPLACEMENT and goal_dist > RECOVERY_MIN_GOAL:
                            recovery_turn = not recovery_turn
                            recoveries += 1
                            goal_recoveries += 1
                            emit("recovery", tick=tick, car=list(pos), n=recoveries)
                            side = LEFT if recovery_turn else RIGHT
                            mask = DOWN | side
                            recovery_steps = [DOWN | side] * 3 + [UP | (RIGHT if side == LEFT else LEFT)] * 6
                            pos_hist = []
                        else:
                            mask, turning = drive_mask(error, turning)
            if steps % 10 == 0:
                summary.write(f"{tick},{pos[0]:.5f},{pos[1]:.5f},{rec.fwd_x:.5f},{rec.fwd_y:.5f},"
                              f"{rec.speed:.4f},{s32(words[17])},{ai},{ammo},{error:.4f},{mask}\n")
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
        rows, audio_seen = read_audio(qa_io / "audio_events.txt", audio_seen)
        for row in rows:
            emit("sound", **row)
        emit("runner_exit", code=proc.returncode, recoveries=recoveries, replans=follower.replans,
             frame_bytes_removed=frame_bytes, completed=ai, planned=len(plan))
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


def read_latest_refill_remaining(path: Path) -> int | None:
    """Remaining charges of front slot 0 from the last fun_refill.bin row (word 3)."""
    if not path.exists() or path.stat().st_size < 60:
        return None
    with path.open("rb") as f:
        f.seek(-60, os.SEEK_END)
        row = struct.unpack("<15I", f.read(60))
    return row[3]


if __name__ == "__main__":
    raise SystemExit(main())
