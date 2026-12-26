"""Voice-latency correlation, telemetry windowing, and evidence frame freezing."""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from PIL import Image

# Bilingual (PT/EN) keyword -> anomaly event types mapping for auto-anchoring
# casual voice comments to the exact driving moment that triggered them.
KEYWORD_EVENT_MAP: list[tuple[tuple[str, ...], tuple[str, ...]]] = [
    (
        ("muro", "parede", "bateu", "bati", "batida", "barreira", "rasp", "wall", "barrier", "grind", "hit"),
        ("hard_wall_hit",),
    ),
    (
        ("caiu", "cai", "morreu", "morri", "explodiu", "crash", "died", "fall", "fell", "destroyed"),
        ("crash_destroyed", "respawn"),
    ),
    (
        ("pulo", "salto", "voo", "voou", "degrau", "tranco", "quic", "aterriss", "rampa", "jump", "air", "landing", "jerk", "bump", "ramp", "lip"),
        ("landing_jerk", "big_air"),
    ),
    (
        ("sumiu", "enxerg", "escondid", "cobert", "visibilidade", "camera", "teto", "ponte", "hidden", "occlu", "invisible", "sight", "cover", "roof", "bridge"),
        ("prolonged_occlusion",),
    ),
    (
        ("contramao", "contramão", "atalho", "errado", "checkpoint", "volta", "wrong", "shortcut", "backwards"),
        ("wrong_way_start", "illegal_shortcut_start"),
    ),
    (
        ("travou", "trava", "preso", "parou", "nao sai", "não sai", "stuck", "stall", "trapped"),
        ("stall_or_stuck",),
    ),
    (
        ("gelo", "lama", "grip", "aderencia", "aderência", "escorreg", "terra", "grama", "ice", "mud", "slip", "rough", "offroad", "off-road"),
        ("surface_change",),
    ),
    (
        ("seam", "emenda", "teleport", "teletrans", "costura", "pula pro lado"),
        ("seam_crossed",),
    ),
]


def read_json(path: Path) -> dict[str, Any] | None:
    if not path.is_file():
        return None
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else None
    except (OSError, json.JSONDecodeError):
        return None


def read_jsonl(path: Path) -> list[dict[str, Any]]:
    if not path.is_file():
        return []
    rows: list[dict[str, Any]] = []
    try:
        with path.open("r", encoding="utf-8") as fh:
            for line in fh:
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                    if isinstance(obj, dict):
                        rows.append(obj)
                except json.JSONDecodeError:
                    continue
    except OSError:
        return []
    return rows


def list_attempts(session_dir: Path) -> list[Path]:
    attempts_root = session_dir / "attempts"
    if not attempts_root.is_dir():
        return []
    return sorted(p for p in attempts_root.iterdir() if p.is_dir() and p.name.startswith("attempt_"))


def get_target_attempt(
    session_dir: Path,
    live: dict[str, Any] | None = None,
    attempt_ref: str | None = None,
) -> tuple[Path | None, dict[str, Any] | None]:
    if attempt_ref:
        direct = session_dir / attempt_ref
        if direct.is_dir():
            return direct, read_json(direct / "meta.json")
        for p in list_attempts(session_dir):
            if attempt_ref in p.name:
                return p, read_json(p / "meta.json")
    if live and live.get("attempt_dir"):
        p = session_dir / str(live["attempt_dir"])
        if p.is_dir():
            return p, read_json(p / "meta.json")
    attempts = list_attempts(session_dir)
    if not attempts:
        return None, None
    last = attempts[-1]
    return last, read_json(last / "meta.json")


def _matching_event_types(text: str) -> set[str]:
    low = text.lower()
    matched: set[str] = set()
    for words, ev_types in KEYWORD_EVENT_MAP:
        if any(w in low for w in words):
            matched.update(ev_types)
    return matched


@dataclass
class AnchorResult:
    attempt_dir: str = ""
    attempt_index: int = 0
    track_id: str = ""
    track_name: str = ""
    anchor_mode: str = "none"
    anchor_reason: str = ""
    anchor_tick: int = 0
    anchor_sim_tick: int = 0
    anchor_ts_ms: int = 0
    u: float = 0.0
    v: float = 0.0
    z: float = 0.0
    layer: int = 0
    face_id: int = -1
    surface: str = ""
    speed_2d: float = 0.0
    progress_pct: float = 0.0
    lap: int = 0
    checkpoint_progress: int = 0
    matched_event: dict[str, Any] | None = None
    consumed_bookmark_ts_ms: int | None = None
    window_events: list[dict[str, Any]] = field(default_factory=list)
    window_samples: list[dict[str, Any]] = field(default_factory=list)
    source_frames: list[dict[str, Any]] = field(default_factory=list)
    replay_ref: dict[str, Any] = field(default_factory=dict)


def _sample_at_tick(samples: list[dict[str, Any]], tick: int) -> dict[str, Any] | None:
    if not samples:
        return None
    return min(samples, key=lambda s: abs(int(s.get("attempt_tick", 0)) - tick))


def _sample_at_ts(samples: list[dict[str, Any]], ts_ms: int) -> dict[str, Any] | None:
    if not samples:
        return None
    return min(samples, key=lambda s: abs(int(s.get("ts_ms", 0)) - ts_ms))


def _fill_from_sample(res: AnchorResult, sample: dict[str, Any]) -> None:
    res.anchor_tick = int(sample.get("attempt_tick", 0))
    res.anchor_sim_tick = int(sample.get("sim_tick", 0))
    res.anchor_ts_ms = int(sample.get("ts_ms", 0))
    res.u = float(sample.get("u", 0.0))
    res.v = float(sample.get("v", 0.0))
    pos = sample.get("pos", [0.0, 0.0, 0.0])
    res.z = float(pos[2]) if isinstance(pos, list) and len(pos) >= 3 else 0.0
    res.layer = int(sample.get("layer", 0))
    res.face_id = int(sample.get("face_id", -1))
    res.surface = str(sample.get("surface", ""))
    res.speed_2d = float(sample.get("speed_2d", 0.0))
    res.progress_pct = float(sample.get("progress_pct", 0.0))
    res.lap = int(sample.get("lap", 0))
    res.checkpoint_progress = int(sample.get("checkpoint_progress", 0))


def resolve_anchor(
    session_dir: Path,
    note_text: str,
    *,
    anchor: str = "auto",
    lookback_s: float = 12.0,
    now_ts_ms: int | None = None,
    consumed_bookmarks: set[int] | None = None,
    attempt_ref: str | None = None,
    window_half_s: float = 5.0,
) -> AnchorResult:
    """Resolve a voice note to the most accurate driving tick, spot, events, and frames."""
    live = read_json(session_dir / "live_state.json") or {}
    phase = str(live.get("phase", "closed"))
    now_ms = int(now_ts_ms if now_ts_ms is not None else live.get("ts_ms", 0))
    consumed = consumed_bookmarks or set()

    attempt_path, meta = get_target_attempt(session_dir, live, attempt_ref)
    res = AnchorResult()
    if attempt_path is None:
        res.anchor_mode = anchor
        res.anchor_reason = "no_attempt"
        return res

    res.attempt_dir = str(attempt_path.relative_to(session_dir))
    if meta:
        res.attempt_index = int(meta.get("attempt_index", 0))
        track = meta.get("track", {})
        res.track_id = str(track.get("track_id", ""))
        res.track_name = str(track.get("track_name", ""))
        replay = meta.get("replay", {})
        res.replay_ref = {
            "attempt_dir": res.attempt_dir,
            "meta": f"{res.attempt_dir}/meta.json",
            "inputs": f"{res.attempt_dir}/{replay.get('inputs_file', 'inputs.jsonl')}",
            "start_sim_tick": int(replay.get("start_sim_tick", 0)),
            "total_attempt_ticks": int(replay.get("total_attempt_ticks", 0)),
            "final_state_digest": str(replay.get("final_state_digest", "0")),
        }

    samples = read_jsonl(attempt_path / "telemetry.jsonl")
    events = read_jsonl(attempt_path / "events.jsonl")
    frames = read_jsonl(attempt_path / "frames.jsonl")

    if not now_ms and samples:
        now_ms = int(samples[-1].get("ts_ms", 0))
    lookback_ms = int(lookback_s * 1000.0)
    last_sample = samples[-1] if samples else None
    current_tick = int(last_sample.get("attempt_tick", 0)) if last_sample else 0

    def apply_event(ev: dict[str, Any], reason: str) -> None:
        res.anchor_mode = anchor
        res.anchor_reason = reason
        res.matched_event = ev
        ev_tick = int(ev.get("attempt_tick", 0))
        near = _sample_at_tick(samples, ev_tick)
        if near is not None:
            _fill_from_sample(res, near)
        res.anchor_tick = ev_tick
        res.anchor_sim_tick = int(ev.get("sim_tick", res.anchor_sim_tick))
        res.anchor_ts_ms = int(ev.get("ts_ms", res.anchor_ts_ms))
        res.u = float(ev.get("u", res.u))
        res.v = float(ev.get("v", res.v))
        pos = ev.get("pos", [])
        if isinstance(pos, list) and len(pos) >= 3:
            res.z = float(pos[2])
        res.layer = int(ev.get("layer", res.layer))
        res.face_id = int(ev.get("face_id", res.face_id))
        res.surface = str(ev.get("surface", res.surface))

    # Explicit anchor modes.
    if anchor.startswith("tick:"):
        target_tick = int(anchor.split(":", 1)[1])
        near = _sample_at_tick(samples, target_tick)
        res.anchor_mode = anchor
        res.anchor_reason = "explicit_tick"
        if near is not None:
            _fill_from_sample(res, near)
        res.anchor_tick = target_tick
    elif anchor.startswith("seconds-ago:"):
        secs = float(anchor.split(":", 1)[1])
        target_tick = max(0, current_tick - int(round(secs * 120.0)))
        near = _sample_at_tick(samples, target_tick)
        res.anchor_mode = anchor
        res.anchor_reason = f"seconds_ago:{secs}"
        if near is not None:
            _fill_from_sample(res, near)
    elif anchor == "now":
        res.anchor_mode = "now"
        res.anchor_reason = "explicit_now"
        if last_sample is not None:
            _fill_from_sample(res, last_sample)
    elif anchor == "last-bookmark":
        bms = [e for e in events if e.get("type") == "manual_bookmark"]
        if bms:
            apply_event(bms[-1], "explicit_last_bookmark")
            res.consumed_bookmark_ts_ms = int(bms[-1].get("ts_ms", 0))
        elif last_sample is not None:
            res.anchor_mode = anchor
            res.anchor_reason = "no_bookmark_fallback_latest"
            _fill_from_sample(res, last_sample)
    elif anchor == "last-event":
        issues = [
            e for e in events
            if e.get("type") not in ("countdown_green", "pause_enter", "pause_exit")
        ]
        if issues:
            apply_event(issues[-1], "explicit_last_event")
        elif last_sample is not None:
            res.anchor_mode = anchor
            res.anchor_reason = "no_event_fallback_latest"
            _fill_from_sample(res, last_sample)
    else:
        # Smart `auto` voice-latency anchor policy.
        chosen = False
        # 1. Recent unconsumed manual bookmark (F9) within 20s.
        for ev in reversed(events):
            if ev.get("type") != "manual_bookmark":
                continue
            ev_ts = int(ev.get("ts_ms", 0))
            if ev_ts in consumed:
                continue
            if now_ms <= 0 or (now_ms - ev_ts) <= 20_000:
                apply_event(ev, "manual_bookmark")
                res.consumed_bookmark_ts_ms = ev_ts
                chosen = True
                break

        # 2. Keyword match against recent anomaly events in lookback window.
        if not chosen:
            wanted_types = _matching_event_types(note_text)
            if wanted_types:
                for ev in reversed(events):
                    ev_ts = int(ev.get("ts_ms", 0))
                    if ev.get("type") in wanted_types:
                        in_window = (
                            now_ms <= 0
                            or phase in ("menu", "closed")
                            or (now_ms - ev_ts) <= lookback_ms
                        )
                        if in_window:
                            apply_event(ev, f"keyword_event:{ev.get('type')}")
                            chosen = True
                            break

        # 3. Paused: anchor to the paused tick.
        if not chosen and phase == "paused" and last_sample is not None:
            res.anchor_mode = "auto"
            res.anchor_reason = "paused_tick"
            _fill_from_sample(res, last_sample)
            chosen = True

        # 4. Just finished / back in menu: anchor to the most recent issue event or end of attempt.
        if not chosen and phase in ("menu", "closed", "finished"):
            recent_issues = [
                e for e in events if e.get("severity") in ("issue", "warn")
            ]
            if recent_issues and phase == "finished":
                apply_event(recent_issues[-1], "post_race_last_issue")
            elif last_sample is not None:
                res.anchor_mode = "auto"
                res.anchor_reason = "post_race_end" if phase in ("menu", "closed") else "finished"
                _fill_from_sample(res, last_sample)
            chosen = True

        # 5. Live racing default: compensate ~3s voice reaction delay.
        if not chosen and last_sample is not None:
            target_tick = max(0, current_tick - 360)
            near = _sample_at_tick(samples, target_tick)
            res.anchor_mode = "auto"
            res.anchor_reason = "voice_delay_3s"
            _fill_from_sample(res, near or last_sample)

    # Extract ±window_half_s telemetry & events around the anchor tick.
    half_ticks = int(round(window_half_s * 120.0))
    lo = res.anchor_tick - half_ticks
    hi = res.anchor_tick + half_ticks
    res.window_samples = [
        s for s in samples if lo <= int(s.get("attempt_tick", 0)) <= hi
    ]
    res.window_events = [
        e for e in events if lo <= int(e.get("attempt_tick", 0)) <= hi
    ]

    # Pick up to 3 relevant existing frames (before, at, after).
    if frames:
        existing: list[dict[str, Any]] = []
        for f in frames:
            fp = session_dir / str(f.get("path", ""))
            if fp.is_file():
                existing.append(f)
        if existing:
            before = [f for f in existing if int(f.get("attempt_tick", 0)) < res.anchor_tick - 24]
            around = [f for f in existing if abs(int(f.get("attempt_tick", 0)) - res.anchor_tick) <= 60]
            after = [f for f in existing if int(f.get("attempt_tick", 0)) > res.anchor_tick + 24]
            picked: list[dict[str, Any]] = []
            seen_paths: set[str] = set()

            def add_frame(cand: dict[str, Any], slot: str) -> None:
                p = str(cand.get("path", ""))
                if p and p not in seen_paths:
                    seen_paths.add(p)
                    item = dict(cand)
                    item["slot"] = slot
                    picked.append(item)

            if before:
                add_frame(before[-1], "before")
            if around:
                closest = min(around, key=lambda f: abs(int(f.get("attempt_tick", 0)) - res.anchor_tick))
                add_frame(closest, "at")
            elif existing:
                closest = min(existing, key=lambda f: abs(int(f.get("attempt_tick", 0)) - res.anchor_tick))
                add_frame(closest, "at")
            if after:
                add_frame(after[0], "after")
            res.source_frames = picked

    return res


def freeze_evidence(
    session_dir: Path,
    feedback_id: str,
    anchor: AnchorResult,
    *,
    extra_snapshot_path: Path | None = None,
) -> dict[str, Any]:
    """Convert selected PPM/BMP frames to persistent PNGs and save window.json."""
    ev_dir = session_dir / "evidence" / feedback_id
    ev_dir.mkdir(parents=True, exist_ok=True)
    frozen_images: list[dict[str, Any]] = []

    def save_png(src: Path, name: str, meta: dict[str, Any]) -> None:
        if not src.is_file():
            return
        dst = ev_dir / f"{name}.png"
        try:
            with Image.open(src) as img:
                img.convert("RGB").save(dst, format="PNG")
            item = dict(meta)
            item["png"] = str(dst.relative_to(session_dir))
            item["src"] = str(src)
            frozen_images.append(item)
        except OSError:
            return

    for idx, frame in enumerate(anchor.source_frames):
        slot = str(frame.get("slot", f"frame{idx}"))
        src = session_dir / str(frame.get("path", ""))
        save_png(src, f"{idx:02d}_{slot}_t{frame.get('attempt_tick', 0)}", frame)

    if extra_snapshot_path is not None and extra_snapshot_path.is_file():
        save_png(
            extra_snapshot_path,
            "live_snapshot",
            {"slot": "live_snapshot", "attempt_tick": anchor.anchor_tick, "reason": "ipc_snapshot"},
        )

    window_payload = {
        "feedback_id": feedback_id,
        "attempt_dir": anchor.attempt_dir,
        "track_id": anchor.track_id,
        "track_name": anchor.track_name,
        "anchor_mode": anchor.anchor_mode,
        "anchor_reason": anchor.anchor_reason,
        "anchor_tick": anchor.anchor_tick,
        "anchor_sim_tick": anchor.anchor_sim_tick,
        "u": anchor.u,
        "v": anchor.v,
        "z": anchor.z,
        "layer": anchor.layer,
        "face_id": anchor.face_id,
        "surface": anchor.surface,
        "matched_event": anchor.matched_event,
        "replay_ref": anchor.replay_ref,
        "images": frozen_images,
        "events": anchor.window_events,
        "samples": anchor.window_samples,
    }
    window_path = ev_dir / "window.json"
    window_path.write_text(json.dumps(window_payload, indent=2) + "\n", encoding="utf-8")

    return {
        "evidence_dir": str(ev_dir.relative_to(session_dir)),
        "window_json": str(window_path.relative_to(session_dir)),
        "images": frozen_images,
    }
