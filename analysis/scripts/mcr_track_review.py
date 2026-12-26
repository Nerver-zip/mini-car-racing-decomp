#!/usr/bin/env python3
"""Live track review CLI harness for driving PR #57 Experimental League tracks
while chatting in Antigravity Voice Mode.

The game collects read-only telemetry, anomalies, lossless input transitions,
and rolling screenshots asynchronously. This CLI correlates spoken feedback
to the exact track spot/tick/anomaly, freezes PNG evidence, tracks ratings,
exports prioritized engineering backlogs, and replays attempts headlessly to
verify track fixes.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
if str(REPO_ROOT / "analysis") not in sys.path:
    sys.path.insert(0, str(REPO_ROOT / "analysis"))

from review_harness.catalogue import (  # noqa: E402
    TrackInfo,
    find_default_league_json,
    load_catalogue,
    resolve_track,
)
from review_harness.correlator import (  # noqa: E402
    freeze_evidence,
    list_attempts,
    read_json,
    read_jsonl,
    resolve_anchor,
)
from review_harness.ipc import send_command  # noqa: E402
from review_harness.replay import run_replay, verify_fix  # noqa: E402
from review_harness.report import export_backlog, generate_review_report  # noqa: E402
from review_harness.store import (  # noqa: E402
    DEFAULT_REVIEWS_ROOT,
    aggregate_attempts,
    append_feedback_record,
    delete_feedback_record,
    get_active_session_dir,
    init_session,
    load_consumed_bookmarks,
    load_feedback_items,
    load_track_reviews,
    next_feedback_id,
    save_track_rating,
    update_feedback_record,
)


def _out(data: Any, as_json: bool) -> None:
    if as_json:
        print(json.dumps(data, indent=2, ensure_ascii=False))
    elif isinstance(data, str):
        print(data)
    else:
        print(json.dumps(data, indent=2, ensure_ascii=False))


def _session_dir(args: argparse.Namespace, *, create: bool = False) -> Path:
    if getattr(args, "session_dir", None):
        p = Path(args.session_dir)
        if not p.is_absolute():
            p = REPO_ROOT / p
        if create:
            p.mkdir(parents=True, exist_ok=True)
        return p
    root = Path(getattr(args, "reviews_root", None) or (REPO_ROOT / DEFAULT_REVIEWS_ROOT))
    if not root.is_absolute():
        root = REPO_ROOT / root
    found = get_active_session_dir(root)
    if found is not None:
        return found
    if create:
        return init_session(None, root)
    raise SystemExit("No active review session. Run: python3 analysis/scripts/mcr_track_review.py init")


def _find_game_binary() -> Path | None:
    for preset in ("release", "dev"):
        p = REPO_ROOT / "build" / preset / "mini-car-racing"
        if p.is_file():
            return p
    return None


def _find_viewer_binary() -> Path | None:
    for preset in ("release", "dev"):
        p = REPO_ROOT / "build" / preset / "mcr_race_viewer"
        if p.is_file():
            return p
    return None


def _find_data_dir() -> Path:
    return REPO_ROOT / "extracted" / "asphalt-duell"


def _resolve_track_or_exit(query: str, catalogue: list[TrackInfo]) -> TrackInfo:
    t = resolve_track(query, catalogue)
    if t is None:
        raise SystemExit(f"Unknown track: {query!r}")
    return t


def cmd_init(args: argparse.Namespace) -> int:
    root = Path(args.reviews_root) if args.reviews_root else (REPO_ROOT / DEFAULT_REVIEWS_ROOT)
    if not root.is_absolute():
        root = REPO_ROOT / root
    sdir = init_session(args.name, root)
    catalogue = load_catalogue(REPO_ROOT)
    report_path = generate_review_report(sdir, catalogue)
    payload = {
        "session_dir": str(sdir),
        "report": str(report_path),
        "tracks_in_catalogue": len(catalogue),
    }
    if args.json:
        _out(payload, True)
    else:
        print(f"Initialized review session: {sdir}")
        print(f"Catalogue loaded: {len(catalogue)} tracks | Report: {report_path}")
    return 0


def cmd_launch(args: argparse.Namespace) -> int:
    sdir = _session_dir(args, create=True)
    game = Path(args.game) if args.game else _find_game_binary()
    if game is None or not game.is_file():
        raise SystemExit("mini-car-racing binary not found. Build release or dev first.")
    data_dir = Path(args.data) if args.data else _find_data_dir()
    cmd = [
        str(game),
        "--experience",
        "enhanced",
        "--data",
        str(data_dir),
        "--review-dir",
        str(sdir),
    ]
    if args.resolution:
        cmd.extend(["--resolution", args.resolution])
    if args.display_mode:
        cmd.extend(["--display-mode", args.display_mode])
    if args.no_profile:
        cmd.append("--no-profile")

    log_path = sdir / "game.log"
    if args.foreground:
        return subprocess.call(cmd)
    with log_path.open("ab") as log_fh:
        proc = subprocess.Popen(cmd, stdout=log_fh, stderr=log_fh, start_new_session=True)
    payload = {"pid": proc.pid, "command": cmd, "session_dir": str(sdir), "log": str(log_path)}
    if args.json:
        _out(payload, True)
    else:
        print(f"Launched game (pid={proc.pid}) with --review-dir {sdir}")
        print(f"Log: {log_path}")
    return 0


def cmd_launch_track(args: argparse.Namespace) -> int:
    sdir = _session_dir(args, create=True)
    catalogue = load_catalogue(REPO_ROOT)
    track = _resolve_track_or_exit(args.track, catalogue)
    viewer = Path(args.viewer) if args.viewer else _find_viewer_binary()
    if viewer is None or not viewer.is_file():
        raise SystemExit("mcr_race_viewer binary not found. Build release or dev first.")
    league_json = find_default_league_json(REPO_ROOT)
    if league_json is None:
        raise SystemExit("Experimental League asset package not found. Build target experimental-league first.")
    course_file = league_json.parent / f"{track.id}.course"
    if not course_file.is_file():
        raise SystemExit(f"Course file missing: {course_file}")

    dat_path = Path(args.dat) if args.dat else (_find_data_dir() / "datfile.dat")
    cmd = [
        str(viewer),
        "--dat",
        str(dat_path),
        "--course-file",
        str(course_file),
        "--drive",
        "--time-trial",
        "--laps",
        str(track.laps),
        "--track-id",
        track.id,
        "--model",
        str(args.model),
        "--variant",
        str(args.variant),
        "--review-dir",
        str(sdir),
    ]
    for seam in track.seams:
        if len(seam) == 8:
            cmd.extend(["--seam", ",".join(str(float(x)) for x in seam)])
    if args.graphics:
        cmd.extend(["--graphics", args.graphics])
    if args.size:
        w, h = args.size.lower().split("x", 1)
        cmd.extend(["--size", w, h])
    if args.no_audio:
        cmd.append("--no-audio")

    if args.foreground:
        return subprocess.call(cmd)
    log_path = sdir / f"viewer_{track.id}.log"
    with log_path.open("ab") as log_fh:
        proc = subprocess.Popen(cmd, stdout=log_fh, stderr=log_fh, start_new_session=True)
    payload = {
        "pid": proc.pid,
        "track": track.to_dict(),
        "command": cmd,
        "session_dir": str(sdir),
        "log": str(log_path),
    }
    if args.json:
        _out(payload, True)
    else:
        print(f"Launched track #{track.number} {track.name} ({track.id}) pid={proc.pid}")
        print(f"Log: {log_path}")
    return 0


def cmd_live(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    live = read_json(sdir / "live_state.json") or {}
    payload: dict[str, Any] = {"session_dir": str(sdir), "live": live}
    if args.json:
        _out(payload, True)
        return 0
    if not live:
        print(f"Session: {sdir} (no live_state.json yet — game not started)")
        return 0
    phase = live.get("phase", "?")
    track = live.get("track", {})
    menu = live.get("menu", {})
    sample = live.get("sample") or {}
    summary = live.get("summary") or {}
    recent = live.get("recent_events") or []
    print(f"Phase: {phase} | Attempt #{live.get('attempt_index', 0)} ({live.get('attempt_dir', '-')})")
    if phase == "menu":
        print(
            f"Menu: {menu.get('screen', '?')} | exp_open={menu.get('experimental_open')} "
            f"| track={menu.get('track_name') or menu.get('track_id') or '-'}"
        )
    else:
        print(
            f"Track: {track.get('track_name') or track.get('track_id') or track.get('course_resource')} "
            f"| Car: {track.get('car_name') or track.get('car_model')}"
        )
        if sample:
            print(
                f"Tick {sample.get('attempt_tick', 0)} | lap {sample.get('lap', 0)}/{sample.get('total_laps', 1)} "
                f"| {sample.get('progress_pct', 0.0):.1f}% | spd={sample.get('speed_2d', 0.0):.2f} "
                f"| u={sample.get('u', 0.0):.2f} v={sample.get('v', 0.0):.2f} "
                f"| surface={sample.get('surface', '?')} | layer={sample.get('layer', 0)}"
            )
    if summary:
        print(
            f"Summary: crashes={summary.get('crashes', 0)} walls={summary.get('hard_wall_hits', 0)} "
            f"jerks={summary.get('landing_jerks', 0)} air={summary.get('big_air_count', 0)} "
            f"occ={summary.get('prolonged_occlusion_count', 0)} wrong={summary.get('wrong_way_count', 0)} "
            f"seams={summary.get('seam_crossings', 0)}"
        )
    if recent:
        print("Recent events:")
        for ev in recent[-5:]:
            print(
                f"  - t={ev.get('attempt_tick')} [{ev.get('severity')}] {ev.get('type')} "
                f"u={ev.get('u', 0.0):.2f} v={ev.get('v', 0.0):.2f}"
            )
    return 0


def cmd_snapshot(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    ack = send_command(sdir, "snapshot", label=args.label or "", timeout_s=args.timeout)
    if args.json:
        _out(ack, True)
    else:
        if ack.get("ok"):
            print(f"Snapshot captured: {ack.get('detail', {}).get('path')}")
        else:
            print(f"Snapshot failed: {ack.get('error') or ack.get('detail')}")
    return 0 if ack.get("ok") else 1


def cmd_note(args: argparse.Namespace) -> int:
    sdir = _session_dir(args, create=True)
    catalogue = load_catalogue(REPO_ROOT)
    extra_snap: Path | None = None
    if args.snapshot:
        live_now = read_json(sdir / "live_state.json") or {}
        phase_now = str(live_now.get("phase", ""))
        if phase_now not in ("paused", "closed"):
            ack = send_command(sdir, "snapshot", label=args.text[:48], timeout_s=args.timeout)
            if ack.get("ok"):
                rel = ack.get("detail", {}).get("path", "")
                if rel:
                    extra_snap = sdir / rel

    consumed = load_consumed_bookmarks(sdir)
    anchor = resolve_anchor(
        sdir,
        args.text,
        anchor=args.anchor,
        lookback_s=args.lookback,
        consumed_bookmarks=consumed,
        attempt_ref=args.attempt,
    )

    track_id = anchor.track_id
    track_name = anchor.track_name
    if args.track:
        tinfo = _resolve_track_or_exit(args.track, catalogue)
        track_id = tinfo.id
        track_name = tinfo.name

    fid = next_feedback_id(sdir)
    evidence = freeze_evidence(sdir, fid, anchor, extra_snapshot_path=extra_snap)
    tags = [t.strip() for t in args.tags.split(",") if t.strip()] if args.tags else []

    record = {
        "id": fid,
        "text": args.text,
        "category": args.category,
        "severity": args.severity,
        "tags": tags,
        "track_id": track_id,
        "track_name": track_name,
        "attempt_dir": anchor.attempt_dir,
        "attempt_index": anchor.attempt_index,
        "anchor_mode": anchor.anchor_mode,
        "anchor_reason": anchor.anchor_reason,
        "anchor_tick": anchor.anchor_tick,
        "anchor_sim_tick": anchor.anchor_sim_tick,
        "anchor_ts_ms": anchor.anchor_ts_ms,
        "u": anchor.u,
        "v": anchor.v,
        "z": anchor.z,
        "layer": anchor.layer,
        "face_id": anchor.face_id,
        "surface": anchor.surface,
        "speed_2d": anchor.speed_2d,
        "progress_pct": anchor.progress_pct,
        "lap": anchor.lap,
        "checkpoint_progress": anchor.checkpoint_progress,
        "matched_event": anchor.matched_event,
        "consumed_bookmark_ts_ms": anchor.consumed_bookmark_ts_ms,
        "replay_ref": anchor.replay_ref,
        "evidence": evidence,
    }
    saved = append_feedback_record(sdir, record)
    generate_review_report(sdir, catalogue)

    if args.json:
        _out(saved, True)
    else:
        ev_tag = f" event={anchor.matched_event['type']}" if anchor.matched_event else ""
        print(
            f"Saved {fid} [{args.severity}/{args.category}] {track_name or track_id or 'general'} "
            f"@ t={anchor.anchor_tick} u={anchor.u:.2f} v={anchor.v:.2f} ({anchor.anchor_reason}{ev_tag})"
        )
        if evidence["images"]:
            print(f"  Frozen frames: {len(evidence['images'])} -> {evidence['evidence_dir']}")
    return 0


def cmd_update(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    patch: dict[str, Any] = {}
    if args.text is not None:
        patch["text"] = args.text
    if args.category is not None:
        patch["category"] = args.category
    if args.severity is not None:
        patch["severity"] = args.severity
    if args.tags is not None:
        patch["tags"] = [t.strip() for t in args.tags.split(",") if t.strip()]
    if not patch:
        raise SystemExit("Nothing to update. Pass --text, --category, --severity, or --tags.")
    updated = update_feedback_record(sdir, args.id, patch)
    if updated is None:
        raise SystemExit(f"Feedback ID not found: {args.id}")
    generate_review_report(sdir, load_catalogue(REPO_ROOT))
    if args.json:
        _out(updated, True)
    else:
        print(f"Updated {args.id}")
    return 0


def cmd_delete(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    ok = delete_feedback_record(sdir, args.id)
    if not ok:
        raise SystemExit(f"Feedback ID not found or already deleted: {args.id}")
    generate_review_report(sdir, load_catalogue(REPO_ROOT))
    if args.json:
        _out({"id": args.id, "deleted": True}, True)
    else:
        print(f"Deleted {args.id}")
    return 0


def cmd_rate(args: argparse.Namespace) -> int:
    sdir = _session_dir(args, create=True)
    catalogue = load_catalogue(REPO_ROOT)
    track = _resolve_track_or_exit(args.track, catalogue)
    entry = save_track_rating(
        sdir,
        track.id,
        status=args.status,
        fun=args.fun,
        visuals=args.visuals,
        difficulty=args.difficulty,
        verdict=args.verdict,
        summary=args.summary,
    )
    generate_review_report(sdir, catalogue)
    if args.json:
        _out(entry, True)
    else:
        print(f"Rated #{track.number} {track.name} ({track.id}): {entry}")
    return 0


def cmd_progress(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    catalogue = load_catalogue(REPO_ROOT)
    reviews = load_track_reviews(sdir)
    agg = aggregate_attempts(sdir)
    items = load_feedback_items(sdir)
    rows: list[dict[str, Any]] = []
    for t in catalogue:
        r = reviews.get(t.id, {})
        a = agg.get(t.id, {})
        n_notes = sum(1 for i in items if i.get("track_id") == t.id)
        rows.append(
            {
                "number": t.number,
                "id": t.id,
                "name": t.name,
                "series": t.series,
                "status": r.get("status", "driven" if a else "pending"),
                "fun": r.get("fun"),
                "visuals": r.get("visuals"),
                "difficulty": r.get("difficulty"),
                "attempts": a.get("attempts", 0),
                "best_finish_ticks": a.get("best_finish_ticks"),
                "notes": n_notes,
            }
        )
    done = sum(1 for row in rows if row["status"] != "pending")
    pending = [row for row in rows if row["status"] == "pending"]
    if args.json:
        _out({"reviewed": done, "total": len(rows), "tracks": rows, "next_pending": pending[0] if pending else None}, True)
        return 0
    print(f"Reviewed: {done}/{len(rows)} tracks | Active notes: {len(items)}")
    if pending:
        p = pending[0]
        print(f"Next unreviewed: #{p['number']} {p['name']} ({p['id']}, {p['series']})")
    for row in rows:
        mark = "x" if row["status"] != "pending" else " "
        print(f"  [{mark}] {row['number']:2d}. {row['name']:<20s} ({row['series']:<14s}) notes={row['notes']} attempts={row['attempts']}")
    return 0


def cmd_list(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    items = load_feedback_items(sdir)
    if args.track:
        catalogue = load_catalogue(REPO_ROOT)
        t = resolve_track(args.track, catalogue)
        tid = t.id if t else args.track
        items = [i for i in items if i.get("track_id") == tid]
    if args.severity:
        items = [i for i in items if i.get("severity") == args.severity]
    if args.category:
        items = [i for i in items if i.get("category") == args.category]
    if args.json:
        _out(items, True)
        return 0
    if not items:
        print("No matching feedback items.")
        return 0
    for i in items:
        print(
            f"{i['id']} [{i.get('severity')}/{i.get('category')}] "
            f"{i.get('track_name') or i.get('track_id') or 'general'} "
            f"@ t={i.get('anchor_tick')} u={i.get('u', 0.0):.2f} v={i.get('v', 0.0):.2f}: {i.get('text')}"
        )
    return 0


def cmd_inspect(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    items = [i for i in load_feedback_items(sdir) if i.get("id") == args.id]
    if not items:
        raise SystemExit(f"Feedback ID not found: {args.id}")
    item = items[0]
    ev_rel = item.get("evidence", {}).get("window_json", "")
    window = read_json(sdir / ev_rel) if ev_rel else None
    payload = {"item": item, "window": window}
    _out(payload, True if args.json else False)
    return 0


def cmd_replay(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    attempt_path: Path | None = None
    if args.target.startswith("FB-"):
        items = [i for i in load_feedback_items(sdir) if i.get("id") == args.target]
        if not items:
            raise SystemExit(f"Feedback ID not found: {args.target}")
        attempt_path = sdir / str(items[0].get("attempt_dir", ""))
    else:
        direct = sdir / args.target
        if direct.is_dir():
            attempt_path = direct
        else:
            for p in list_attempts(sdir):
                if args.target in p.name:
                    attempt_path = p
                    break
    if attempt_path is None or not attempt_path.is_dir():
        raise SystemExit(f"Attempt not found: {args.target}")

    result = run_replay(
        attempt_path,
        course_file=Path(args.course_file) if args.course_file else None,
        league_json=Path(args.league_json) if args.league_json else find_default_league_json(REPO_ROOT),
        dat_path=Path(args.dat) if args.dat else None,
    )
    _out(result, True if args.json else False)
    return 0


def cmd_verify_fix(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    items = [i for i in load_feedback_items(sdir) if i.get("id") == args.id]
    if not items:
        raise SystemExit(f"Feedback ID not found: {args.id}")
    res = verify_fix(
        sdir,
        items[0],
        course_file=Path(args.course_file) if args.course_file else None,
        league_json=Path(args.league_json) if args.league_json else find_default_league_json(REPO_ROOT),
        dat_path=Path(args.dat) if args.dat else None,
        window_half_ticks=int(round(args.window * 120.0)),
    )
    if args.json:
        _out(res, True)
    else:
        print(
            f"verify-fix {res['feedback_id']} ({res['track_id']}) "
            f"window={res['window_ticks']} improved={res['window_improved']}"
        )
        print(f"  Before issues: {res['window_issues_before']}")
        print(f"  After issues:  {res['window_issues_after']}")
        print(f"  Same course digest match: {res['same_course_digest']}")
    return 0


def cmd_watch(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    seen: set[tuple[str, int]] = set()
    print(f"Watching {sdir} (Ctrl+C to stop)...")
    try:
        while True:
            for att in list_attempts(sdir):
                for ev in read_jsonl(att / "events.jsonl"):
                    key = (att.name, int(ev.get("seq", 0)) * 1000000 + int(ev.get("attempt_tick", 0)))
                    if key in seen:
                        continue
                    seen.add(key)
                    print(
                        f"[{att.name}] t={ev.get('attempt_tick')} [{ev.get('severity')}] "
                        f"{ev.get('type')} u={ev.get('u', 0.0):.2f} v={ev.get('v', 0.0):.2f}",
                        flush=True,
                    )
            time.sleep(args.interval)
    except KeyboardInterrupt:
        return 0


def cmd_export_backlog(args: argparse.Namespace) -> int:
    sdir = _session_dir(args)
    catalogue = load_catalogue(REPO_ROOT)
    generate_review_report(sdir, catalogue)
    md_path, json_path = export_backlog(sdir, catalogue)
    payload = {"backlog_md": str(md_path), "backlog_json": str(json_path)}
    if args.json:
        _out(payload, True)
    else:
        print(f"Exported backlog:\n  {md_path}\n  {json_path}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--session-dir", help="Explicit review session directory")
    p.add_argument("--reviews-root", help="Root folder for sessions (default: out/track-reviews)")
    sub = p.add_subparsers(dest="command", required=True)

    sp = sub.add_parser("init", help="Create and activate a new review session")
    sp.add_argument("--name", help="Session folder name")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_init)

    sp = sub.add_parser("launch", help="Launch mini-car-racing Enhanced with live review enabled")
    sp.add_argument("--game", help="Path to mini-car-racing")
    sp.add_argument("--data", help="Path to game data dir")
    sp.add_argument("--resolution", help="e.g. 1280x720")
    sp.add_argument("--display-mode", choices=["windowed", "borderless"])
    sp.add_argument("--no-profile", action="store_true")
    sp.add_argument("--foreground", action="store_true")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_launch)

    sp = sub.add_parser("launch-track", help="Jump directly into one Experimental League track")
    sp.add_argument("track", help="Track number, id, or name")
    sp.add_argument("--viewer", help="Path to mcr_race_viewer")
    sp.add_argument("--dat", help="Path to datfile.dat")
    sp.add_argument("--model", type=int, default=4)
    sp.add_argument("--variant", type=int, default=0)
    sp.add_argument("--graphics", default="native,wide")
    sp.add_argument("--size", default="1280x720")
    sp.add_argument("--no-audio", action="store_true")
    sp.add_argument("--foreground", action="store_true")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_launch_track)

    for alias in ("live", "status"):
        sp = sub.add_parser(alias, help="Show current live driving state and recent anomalies")
        sp.add_argument("--json", action="store_true")
        sp.set_defaults(func=cmd_live)

    sp = sub.add_parser("snapshot", help="Capture a live snapshot from the running game via IPC")
    sp.add_argument("--label", default="")
    sp.add_argument("--timeout", type=float, default=3.0)
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_snapshot)

    sp = sub.add_parser("note", help="Log a feedback note correlated to the exact driving moment")
    sp.add_argument("text", help="Spoken or typed feedback text")
    sp.add_argument("--track", help="Override track (number, id, or name)")
    sp.add_argument("--attempt", help="Target specific attempt folder name")
    sp.add_argument("--category", default="general",
                    choices=["physics", "collision", "jump", "visibility", "surface", "visual",
                             "layout", "difficulty", "checkpoint", "seam", "audio", "ui",
                             "fun", "idea", "praise", "general"])
    sp.add_argument("--severity", default="medium",
                    choices=["blocker", "high", "medium", "low", "praise", "idea"])
    sp.add_argument("--tags", default="", help="Comma-separated tags")
    sp.add_argument("--anchor", default="auto",
                    help="auto | now | last-event | last-bookmark | seconds-ago:N | tick:T")
    sp.add_argument("--lookback", type=float, default=12.0, help="Event lookback window in seconds")
    sp.add_argument("--snapshot", action="store_true", help="Also capture a live IPC snapshot right now")
    sp.add_argument("--timeout", type=float, default=2.0)
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_note)

    sp = sub.add_parser("update", help="Update an existing feedback note")
    sp.add_argument("id")
    sp.add_argument("--text")
    sp.add_argument("--category")
    sp.add_argument("--severity")
    sp.add_argument("--tags")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_update)

    sp = sub.add_parser("delete", help="Delete (tombstone) a feedback note")
    sp.add_argument("id")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_delete)

    sp = sub.add_parser("rate", help="Save structured ratings for a track")
    sp.add_argument("track", help="Track number, id, or name")
    sp.add_argument("--status", choices=["pending", "driven", "reviewed", "needs-fix", "approved"])
    sp.add_argument("--fun", type=int, choices=[1, 2, 3, 4, 5])
    sp.add_argument("--visuals", type=int, choices=[1, 2, 3, 4, 5])
    sp.add_argument("--difficulty", type=int, choices=[1, 2, 3, 4, 5])
    sp.add_argument("--verdict")
    sp.add_argument("--summary")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_rate)

    sp = sub.add_parser("progress", help="Show progress across all 30 Experimental League tracks")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_progress)

    sp = sub.add_parser("list", help="List feedback notes")
    sp.add_argument("--track")
    sp.add_argument("--severity")
    sp.add_argument("--category")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_list)

    sp = sub.add_parser("inspect", help="Show full feedback note + frozen telemetry window")
    sp.add_argument("id")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_inspect)

    sp = sub.add_parser("replay", help="Headlessly replay a recorded attempt or feedback item")
    sp.add_argument("target", help="FB-NNNN or attempt folder name")
    sp.add_argument("--course-file")
    sp.add_argument("--league-json")
    sp.add_argument("--dat")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_replay)

    sp = sub.add_parser("verify-fix", help="Compare before/after anomalies for a feedback item")
    sp.add_argument("id", help="FB-NNNN")
    sp.add_argument("--course-file")
    sp.add_argument("--league-json")
    sp.add_argument("--dat")
    sp.add_argument("--window", type=float, default=3.0, help="Half-window in seconds")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_verify_fix)

    sp = sub.add_parser("watch", help="Tail anomaly events across attempts in real time")
    sp.add_argument("--interval", type=float, default=0.5)
    sp.set_defaults(func=cmd_watch)

    sp = sub.add_parser("export-backlog", help="Generate REVIEW_REPORT.md, BACKLOG.md and backlog.json")
    sp.add_argument("--json", action="store_true")
    sp.set_defaults(func=cmd_export_backlog)

    return p


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    return int(args.func(args))


if __name__ == "__main__":
    sys.exit(main())
