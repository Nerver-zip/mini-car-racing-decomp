"""Session storage, append-only feedback ledger, track ratings, and aggregation."""

from __future__ import annotations

import json
import os
import time
from pathlib import Path
from typing import Any

from .correlator import list_attempts, read_json, read_jsonl

DEFAULT_REVIEWS_ROOT = Path("out/track-reviews")


def _atomic_write_text(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    os.replace(tmp, path)


def _atomic_write_json(path: Path, payload: dict[str, Any] | list[Any]) -> None:
    _atomic_write_text(path, json.dumps(payload, indent=2) + "\n")


def get_active_session_dir(reviews_root: Path = DEFAULT_REVIEWS_ROOT) -> Path | None:
    pointer = reviews_root / "ACTIVE_SESSION"
    if pointer.is_file():
        name = pointer.read_text(encoding="utf-8").strip()
        if name:
            p = Path(name)
            if not p.is_absolute():
                p = reviews_root / name
            if p.is_dir():
                return p
    if reviews_root.is_dir():
        dirs = sorted(
            (p for p in reviews_root.iterdir() if p.is_dir() and (p / "session_meta.json").is_file()),
            key=lambda p: p.stat().st_mtime,
            reverse=True,
        )
        if dirs:
            return dirs[0]
    return None


def init_session(
    name: str | None = None,
    reviews_root: Path = DEFAULT_REVIEWS_ROOT,
) -> Path:
    reviews_root.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    session_name = name or f"review-{stamp}"
    session_dir = reviews_root / session_name
    for sub in ("attempts", "ring", "snapshots", "commands", "evidence"):
        (session_dir / sub).mkdir(parents=True, exist_ok=True)
    meta_path = session_dir / "session_meta.json"
    if not meta_path.is_file():
        _atomic_write_json(
            meta_path,
            {
                "name": session_name,
                "created_at": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
                "schema": 1,
            },
        )
    if not (session_dir / "feedback.jsonl").is_file():
        (session_dir / "feedback.jsonl").write_text("", encoding="utf-8")
    if not (session_dir / "track_reviews.json").is_file():
        _atomic_write_json(session_dir / "track_reviews.json", {})
    _atomic_write_text(reviews_root / "ACTIVE_SESSION", f"{session_name}\n")
    return session_dir


def load_feedback_items(session_dir: Path, include_deleted: bool = False) -> list[dict[str, Any]]:
    """Replay the append-only feedback ledger into current records."""
    rows = read_jsonl(session_dir / "feedback.jsonl")
    records: dict[str, dict[str, Any]] = {}
    order: list[str] = []
    for row in rows:
        op = str(row.get("op", "create"))
        fid = str(row.get("id", ""))
        if not fid:
            continue
        if op == "create":
            records[fid] = dict(row)
            records[fid].pop("op", None)
            if fid not in order:
                order.append(fid)
        elif op == "update" and fid in records:
            patch = row.get("patch", {})
            if isinstance(patch, dict):
                records[fid].update(patch)
            records[fid]["updated_at"] = row.get("ts", "")
        elif op == "delete" and fid in records:
            records[fid]["deleted"] = True
            records[fid]["deleted_at"] = row.get("ts", "")
    items = [records[fid] for fid in order if fid in records]
    if not include_deleted:
        items = [i for i in items if not i.get("deleted")]
    return items


def next_feedback_id(session_dir: Path) -> str:
    items = load_feedback_items(session_dir, include_deleted=True)
    max_num = 0
    for item in items:
        fid = str(item.get("id", ""))
        if fid.startswith("FB-") and fid[3:].isdigit():
            max_num = max(max_num, int(fid[3:]))
    return f"FB-{max_num + 1:04d}"


def append_feedback_record(session_dir: Path, record: dict[str, Any]) -> dict[str, Any]:
    path = session_dir / "feedback.jsonl"
    path.parent.mkdir(parents=True, exist_ok=True)
    entry = dict(record)
    entry["op"] = "create"
    entry.setdefault("ts", time.strftime("%Y-%m-%dT%H:%M:%S%z"))
    with path.open("a", encoding="utf-8") as fh:
        fh.write(json.dumps(entry, ensure_ascii=False) + "\n")
    entry.pop("op", None)
    return entry


def update_feedback_record(session_dir: Path, fid: str, patch: dict[str, Any]) -> dict[str, Any] | None:
    items = load_feedback_items(session_dir, include_deleted=True)
    if not any(i.get("id") == fid for i in items):
        return None
    path = session_dir / "feedback.jsonl"
    entry = {
        "op": "update",
        "id": fid,
        "patch": patch,
        "ts": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
    }
    with path.open("a", encoding="utf-8") as fh:
        fh.write(json.dumps(entry, ensure_ascii=False) + "\n")
    for item in load_feedback_items(session_dir, include_deleted=True):
        if item.get("id") == fid:
            return item
    return None


def delete_feedback_record(session_dir: Path, fid: str) -> bool:
    items = load_feedback_items(session_dir, include_deleted=False)
    if not any(i.get("id") == fid for i in items):
        return False
    path = session_dir / "feedback.jsonl"
    entry = {
        "op": "delete",
        "id": fid,
        "ts": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
    }
    with path.open("a", encoding="utf-8") as fh:
        fh.write(json.dumps(entry, ensure_ascii=False) + "\n")
    return True


def load_consumed_bookmarks(session_dir: Path) -> set[int]:
    consumed: set[int] = set()
    for item in load_feedback_items(session_dir, include_deleted=True):
        bm = item.get("consumed_bookmark_ts_ms")
        if isinstance(bm, int) and bm > 0:
            consumed.add(bm)
    return consumed


def load_track_reviews(session_dir: Path) -> dict[str, dict[str, Any]]:
    data = read_json(session_dir / "track_reviews.json")
    return data if data is not None else {}


def save_track_rating(
    session_dir: Path,
    track_id: str,
    *,
    status: str | None = None,
    fun: int | None = None,
    visuals: int | None = None,
    difficulty: int | None = None,
    verdict: str | None = None,
    summary: str | None = None,
) -> dict[str, Any]:
    reviews = load_track_reviews(session_dir)
    entry = dict(reviews.get(track_id, {"track_id": track_id}))
    if status is not None:
        entry["status"] = status
    if fun is not None:
        entry["fun"] = fun
    if visuals is not None:
        entry["visuals"] = visuals
    if difficulty is not None:
        entry["difficulty"] = difficulty
    if verdict is not None:
        entry["verdict"] = verdict
    if summary is not None:
        entry["summary"] = summary
    entry["updated_at"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
    reviews[track_id] = entry
    _atomic_write_json(session_dir / "track_reviews.json", reviews)
    return entry


def aggregate_attempts(session_dir: Path) -> dict[str, dict[str, Any]]:
    """Aggregate attempt telemetry metrics per track_id."""
    agg: dict[str, dict[str, Any]] = {}
    for p in list_attempts(session_dir):
        meta = read_json(p / "meta.json")
        if not meta:
            continue
        tid = str(meta.get("track", {}).get("track_id") or f"course_{meta.get('track', {}).get('course_resource', 0)}")
        summary = meta.get("summary", {})
        rec = agg.setdefault(
            tid,
            {
                "track_id": tid,
                "attempts": 0,
                "finished_attempts": 0,
                "best_finish_ticks": None,
                "total_crashes": 0,
                "total_wall_hits": 0,
                "total_landing_jerks": 0,
                "max_landing_lift_z": 0.0,
                "total_occlusion_events": 0,
                "longest_occluded_ticks": 0,
                "total_wrong_way": 0,
                "total_shortcuts": 0,
                "total_stalls": 0,
                "total_seam_crossings": 0,
                "attempt_dirs": [],
            },
        )
        rec["attempts"] += 1
        rec["attempt_dirs"].append(str(p.relative_to(session_dir)))
        if summary.get("finished"):
            rec["finished_attempts"] += 1
            ft = int(summary.get("finish_ticks", 0))
            if ft > 0 and (rec["best_finish_ticks"] is None or ft < rec["best_finish_ticks"]):
                rec["best_finish_ticks"] = ft
        rec["total_crashes"] += int(summary.get("crashes", 0))
        rec["total_wall_hits"] += int(summary.get("hard_wall_hits", 0))
        rec["total_landing_jerks"] += int(summary.get("landing_jerks", 0))
        rec["max_landing_lift_z"] = max(rec["max_landing_lift_z"], float(summary.get("max_landing_lift_z", 0.0)))
        rec["total_occlusion_events"] += int(summary.get("prolonged_occlusion_count", 0))
        rec["longest_occluded_ticks"] = max(rec["longest_occluded_ticks"], int(summary.get("longest_occluded_ticks", 0)))
        rec["total_wrong_way"] += int(summary.get("wrong_way_count", 0))
        rec["total_shortcuts"] += int(summary.get("shortcut_warning_count", 0))
        rec["total_stalls"] += int(summary.get("stall_count", 0))
        rec["total_seam_crossings"] += int(summary.get("seam_crossings", 0))
    return agg
