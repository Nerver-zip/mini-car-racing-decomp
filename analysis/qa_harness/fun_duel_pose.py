"""Read the optional, read-only two-participant Fun QA pose stream."""

from __future__ import annotations

from dataclasses import dataclass
import struct

_ROW = struct.Struct("<II5diiiI")


@dataclass(frozen=True)
class FunDuelPose:
    tick: int
    participant: int
    x: float
    y: float
    z: float
    forward_x: float
    forward_y: float
    health: int
    score: int
    source: int
    active: int


def parse_fun_duel_poses(data: bytes) -> list[FunDuelPose]:
    """Parse complete records; reject truncation and invalid participant IDs."""
    if len(data) % _ROW.size:
        raise ValueError("incomplete Fun duel pose record")
    rows = [FunDuelPose(*values) for values in _ROW.iter_unpack(data)]
    if any(row.participant > 1 for row in rows):
        raise ValueError("invalid Fun duel participant")
    return rows
