"""Catalogue loader and fuzzy track resolver for the tracks of the Experimental League.

Players know the league as "Off the Road". A number is a place in the game's
list, from 1; source files keep numbers of their own.
"""

from __future__ import annotations

import json
import re
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
EVIDENCE_DIR = REPO_ROOT / "analysis" / "evidence" / "experimental-league"
TRACKS_SRC_DIR = REPO_ROOT / "tools" / "track_studio" / "tracks"


@dataclass
class TrackInfo:
    number: int
    id: str
    name: str
    series: str
    theme: str = ""
    concept: str = ""
    difficulty: int = 0
    features: str = ""
    laps: int = 1
    length: float = 0.0
    climb: float = 0.0
    ways: int = 1
    checkpoints: int = 0
    source_file: str = ""
    known_limits: str = ""
    baseline_min_s: float = 0.0
    baseline_max_s: float = 0.0
    baseline_crashes: int = 0
    baseline_wild_ok: int = 0
    baseline_wild_total: int = 0
    baseline_max_hidden_s: float = 0.0
    baseline_max_air_s: float = 0.0
    seams: list[list[float]] = field(default_factory=list)

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


def _find_source_file(track_id: str, tracks_dir: Path) -> str:
    if not tracks_dir.is_dir():
        return ""
    for path in sorted(tracks_dir.glob("*.cpp")):
        if re.fullmatch(rf"\d+_{re.escape(track_id)}", path.stem):
            try:
                return str(path.relative_to(REPO_ROOT))
            except ValueError:
                return str(path)
    return ""


def _parse_league_json(league_path: Path | None) -> dict[str, dict[str, Any]]:
    result: dict[str, dict[str, Any]] = {}
    if league_path is None or not league_path.is_file():
        return result
    data = json.loads(league_path.read_text(encoding="utf-8"))
    for series in data.get("series", []):
        sname = series.get("name", "")
        for track in series.get("tracks", []):
            tid = track.get("id", "")
            if tid:
                result[tid] = {
                    "series": sname,
                    "name": track.get("name", tid),
                    "laps": int(track.get("laps", 1)),
                    "seams": track.get("seams", []),
                }
    return result


def find_default_league_json(repo_root: Path = REPO_ROOT) -> Path | None:
    candidates = [
        repo_root / "build" / "release" / "assets" / "experimental-league",
        repo_root / "build" / "dev" / "assets" / "experimental-league",
    ]
    for base in candidates:
        if base.is_dir():
            versions = sorted(p for p in base.iterdir() if p.is_dir() and (p / "league.json").is_file())
            if versions:
                return versions[-1] / "league.json"
    return None


def load_catalogue(
    repo_root: Path = REPO_ROOT,
    league_json: Path | None = None,
) -> list[TrackInfo]:
    """Load the catalogue from evidence JSONs, source paths, and league.json."""
    ev_dir = repo_root / "analysis" / "evidence" / "experimental-league"
    results_path = ev_dir / "results.json"
    notes_path = ev_dir / "notes.json"
    tracks_dir = repo_root / "tools" / "track_studio" / "tracks"

    results: list[dict[str, Any]] = []
    if results_path.is_file():
        results = json.loads(results_path.read_text(encoding="utf-8"))
    notes: dict[str, dict[str, Any]] = {}
    if notes_path.is_file():
        notes = json.loads(notes_path.read_text(encoding="utf-8"))
    league_map = _parse_league_json(league_json or find_default_league_json(repo_root))

    items: list[TrackInfo] = []
    for row in results:
        tid = str(row.get("id", ""))
        number = int(row.get("number", 0))
        note = notes.get(tid, {})
        lrow = league_map.get(tid, {})
        drives = row.get("drives", [])
        secs = [float(d["seconds"]) for d in drives if d.get("finished")]
        info = TrackInfo(
            number=number,
            id=tid,
            name=str(row.get("name", lrow.get("name", tid))),
            series=str(row.get("series", lrow.get("series", ""))),
            theme=str(row.get("theme", "")),
            concept=str(row.get("concept", "")),
            difficulty=int(row.get("difficulty", 0)),
            features=str(row.get("features", "")),
            laps=int(row.get("laps", lrow.get("laps", 1))),
            length=float(row.get("length", 0.0)),
            climb=float(row.get("climb", 0.0)),
            ways=int(row.get("ways", 1)),
            checkpoints=int(row.get("checkpoints", 0)),
            source_file=_find_source_file(tid, tracks_dir),
            known_limits=str(note.get("limits", "")),
            baseline_min_s=min(secs) if secs else 0.0,
            baseline_max_s=max(secs) if secs else 0.0,
            baseline_crashes=sum(int(d.get("crashes", 0)) for d in drives),
            baseline_wild_ok=sum(int(d.get("wild_recovered", 0)) for d in drives),
            baseline_wild_total=sum(int(d.get("wild", 0)) for d in drives),
            baseline_max_hidden_s=max((float(d.get("longest_hidden", 0.0)) for d in drives), default=0.0),
            baseline_max_air_s=max((float(d.get("longest_air", 0.0)) for d in drives), default=0.0),
            seams=list(lrow.get("seams", [])),
        )
        items.append(info)

    if not items and league_map:
        for idx, (tid, lrow) in enumerate(league_map.items(), start=1):
            items.append(
                TrackInfo(
                    number=idx,
                    id=tid,
                    name=str(lrow.get("name", tid)),
                    series=str(lrow.get("series", "")),
                    laps=int(lrow.get("laps", 1)),
                    source_file=_find_source_file(tid, tracks_dir),
                    seams=list(lrow.get("seams", [])),
                )
            )
    items.sort(key=lambda t: t.number)
    return items


def _norm(text: str) -> str:
    return re.sub(r"[^a-z0-9]+", "", text.lower())


def resolve_track(query: str | int, catalogue: list[TrackInfo]) -> TrackInfo | None:
    """Resolve a track by its number in the game, exact id, exact name, or fuzzy substring."""
    if isinstance(query, int):
        for t in catalogue:
            if t.number == query:
                return t
        return None
    raw = str(query).strip()
    if not raw:
        return None
    if raw.isdigit():
        num = int(raw)
        for t in catalogue:
            if t.number == num:
                return t
    low = raw.lower()
    nq = _norm(raw)
    # Exact id or name match first.
    for t in catalogue:
        if t.id.lower() == low or t.name.lower() == low or _norm(t.name) == nq:
            return t
    # Prefix / substring match.
    for t in catalogue:
        if low in t.id.lower() or low in t.name.lower() or (nq and (nq in _norm(t.name) or nq in _norm(t.id))):
            return t
    # Token overlap fallback.
    qtokens = set(re.findall(r"[a-z0-9]+", low))
    if qtokens:
        best: tuple[int, TrackInfo] | None = None
        for t in catalogue:
            ttokens = set(re.findall(r"[a-z0-9]+", f"{t.name} {t.id} {t.theme}".lower()))
            score = len(qtokens & ttokens)
            if score > 0 and (best is None or score > best[0]):
                best = (score, t)
        if best is not None:
            return best[1]
    return None
