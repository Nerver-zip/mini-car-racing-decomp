"""Markdown report and prioritized engineering backlog generators."""

from __future__ import annotations

import json
import time
from pathlib import Path
from typing import Any

from .catalogue import TrackInfo
from .store import aggregate_attempts, load_feedback_items, load_track_reviews

SEVERITY_ORDER = {"blocker": 0, "high": 1, "medium": 2, "low": 3, "praise": 4, "idea": 5}


def _fmt_time(ticks: int | None) -> str:
    if not ticks or ticks <= 0:
        return "-"
    return f"{ticks / 120.0:.2f} s"


def generate_review_report(session_dir: Path, catalogue: list[TrackInfo]) -> Path:
    items = load_feedback_items(session_dir)
    reviews = load_track_reviews(session_dir)
    agg = aggregate_attempts(session_dir)
    cat_by_id = {t.id: t for t in catalogue}

    reviewed = sum(1 for t in catalogue if t.id in reviews or t.id in agg)
    lines: list[str] = [
        "# Live Track Review Report",
        "",
        f"Updated: {time.strftime('%Y-%m-%d %H:%M:%S %z')}",
        f"Tracks driven/rated: **{reviewed} / {len(catalogue)}** | Feedback notes: **{len(items)}**",
        "",
        "## Progress Summary",
        "",
        "| # | Track | Series | Status | Fun | Vis | Diff | Best | Crashes | Wall | Jerks | Notes |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for t in catalogue:
        r = reviews.get(t.id, {})
        a = agg.get(t.id, {})
        n_notes = sum(1 for i in items if i.get("track_id") == t.id)
        if not r and not a and n_notes == 0:
            status = "pending"
        else:
            status = str(r.get("status", "driven"))
        lines.append(
            f"| {t.number} | {t.name} (`{t.id}`) | {t.series} | {status} | "
            f"{r.get('fun', '-')} | {r.get('visuals', '-')} | {r.get('difficulty', '-')} | "
            f"{_fmt_time(a.get('best_finish_ticks'))} | {a.get('total_crashes', 0)} | "
            f"{a.get('total_wall_hits', 0)} | {a.get('total_landing_jerks', 0)} | {n_notes} |"
        )

    if items:
        lines.extend(["", "## Notes by Track", ""])
        by_track: dict[str, list[dict[str, Any]]] = {}
        for item in items:
            tid = str(item.get("track_id") or "_general")
            by_track.setdefault(tid, []).append(item)
        for tid in sorted(by_track.keys()):
            tinfo = cat_by_id.get(tid)
            heading = f"{tinfo.number}. {tinfo.name} (`{tid}`)" if tinfo else tid
            lines.extend([f"### {heading}", ""])
            for item in by_track[tid]:
                sev = item.get("severity", "medium")
                cat = item.get("category", "general")
                u = item.get("u", 0.0)
                v = item.get("v", 0.0)
                tick = item.get("anchor_tick", 0)
                lines.append(
                    f"- **{item['id']}** `[{sev}]` `({cat})` @ `t={tick}` `u={u:.2f}, v={v:.2f}`: {item.get('text', '')}"
                )
            lines.append("")

    out_path = session_dir / "REVIEW_REPORT.md"
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return out_path


def export_backlog(session_dir: Path, catalogue: list[TrackInfo]) -> tuple[Path, Path]:
    """Generate prioritized BACKLOG.md and backlog.json grouped by track source and category."""
    items = load_feedback_items(session_dir)
    reviews = load_track_reviews(session_dir)
    agg = aggregate_attempts(session_dir)
    cat_by_id = {t.id: t for t in catalogue}

    sorted_items = sorted(
        items,
        key=lambda i: (
            SEVERITY_ORDER.get(str(i.get("severity", "medium")), 9),
            str(i.get("track_id", "")),
            str(i.get("id", "")),
        ),
    )

    by_track: dict[str, list[dict[str, Any]]] = {}
    by_category: dict[str, list[dict[str, Any]]] = {}
    for item in sorted_items:
        tid = str(item.get("track_id") or "_general")
        by_track.setdefault(tid, []).append(item)
        cat = str(item.get("category", "general"))
        by_category.setdefault(cat, []).append(item)

    tracks_payload: list[dict[str, Any]] = []
    for tid, t_items in by_track.items():
        tinfo = cat_by_id.get(tid)
        a = agg.get(tid, {})
        r = reviews.get(tid, {})
        entry: dict[str, Any] = {
            "track_id": tid,
            "track_name": tinfo.name if tinfo else tid,
            "track_number": tinfo.number if tinfo else 0,
            "source_file": tinfo.source_file if tinfo else "",
            "rating": r,
            "human_metrics": a,
            "baseline_metrics": {
                "min_s": tinfo.baseline_min_s if tinfo else 0.0,
                "max_s": tinfo.baseline_max_s if tinfo else 0.0,
                "crashes": tinfo.baseline_crashes if tinfo else 0,
                "max_hidden_s": tinfo.baseline_max_hidden_s if tinfo else 0.0,
                "max_air_s": tinfo.baseline_max_air_s if tinfo else 0.0,
                "known_limits": tinfo.known_limits if tinfo else "",
            },
            "items": t_items,
        }
        tracks_payload.append(entry)

    backlog_data = {
        "generated_at": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "session_dir": str(session_dir),
        "total_items": len(items),
        "tracks": tracks_payload,
        "by_category": {k: [i["id"] for i in v] for k, v in sorted(by_category.items())},
    }
    json_path = session_dir / "backlog.json"
    json_path.write_text(json.dumps(backlog_data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    md: list[str] = [
        "# Experimental League Improvement Backlog",
        "",
        f"Generated: {backlog_data['generated_at']}",
        f"Total active feedback items: **{len(items)}**",
        "",
        "## Cross-Track Themes",
        "",
    ]
    for cat, c_items in sorted(by_category.items(), key=lambda kv: -len(kv[1])):
        ids = ", ".join(str(i["id"]) for i in c_items)
        md.append(f"- **{cat}** ({len(c_items)}): {ids}")

    md.extend(["", "## Track-by-Track Backlog", ""])
    for entry in tracks_payload:
        tid = entry["track_id"]
        num = entry["track_number"]
        name = entry["track_name"]
        src = entry["source_file"]
        r = entry["rating"]
        a = entry["human_metrics"]
        b = entry["baseline_metrics"]
        md.append(f"### {f'{num}. ' if num else ''}{name} (`{tid}`)")
        if src:
            md.append(f"- **Source:** `{src}`")
        if r:
            md.append(
                f"- **Rating:** status=`{r.get('status', 'driven')}` fun=`{r.get('fun', '-')}` "
                f"visuals=`{r.get('visuals', '-')}` difficulty=`{r.get('difficulty', '-')}` "
                f"verdict=`{r.get('verdict', '-')}`"
            )
        if a:
            md.append(
                f"- **Human vs Automated Baseline:** attempts={a.get('attempts', 0)}, "
                f"best={_fmt_time(a.get('best_finish_ticks'))} (bot {b['min_s']:.1f}–{b['max_s']:.1f} s), "
                f"crashes={a.get('total_crashes', 0)} (bot {b['crashes']}), "
                f"wall_hits={a.get('total_wall_hits', 0)}, "
                f"landing_jerks={a.get('total_landing_jerks', 0)}"
            )
        if b.get("known_limits"):
            md.append(f"- **Known baseline limit:** {b['known_limits']}")
        md.append("")

        for item in entry["items"]:
            fid = item["id"]
            sev = item.get("severity", "medium")
            cat = item.get("category", "general")
            u = float(item.get("u", 0.0))
            v = float(item.get("v", 0.0))
            tick = int(item.get("anchor_tick", 0))
            md.append(f"#### {fid} `[{sev}]` `({cat})` — {item.get('text', '')}")
            md.append(
                f"- **Spot:** `u={u:.2f}, v={v:.2f}, z={float(item.get('z', 0.0)):.2f}`, "
                f"layer={item.get('layer', 0)}, face={item.get('face_id', -1)}, "
                f"surface=`{item.get('surface', '')}`, tick={tick}"
            )
            ev = item.get("evidence", {})
            for img in ev.get("images", []):
                md.append(f"- **Frame ({img.get('slot', 'img')}):** `{img.get('png')}`")
            if num:
                md.append(
                    f"- **Inspect:** `build/release/mcr_track_studio crop {num} /tmp/{fid}.ppm {u:.2f} {v:.2f} 8`"
                )
            md.append(
                f"- **Verify fix:** `python3 analysis/scripts/mcr_track_review.py verify-fix {fid}`"
            )
            md.append("")

    md_path = session_dir / "BACKLOG.md"
    md_path.write_text("\n".join(md) + "\n", encoding="utf-8")
    return md_path, json_path
