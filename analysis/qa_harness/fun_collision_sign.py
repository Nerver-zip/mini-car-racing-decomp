#!/usr/bin/env python3
"""Sign of the car-to-car normal speed c in an Original collision trace (MCR-13 round 14).

Reads qa-io/fun_collision_calls.bin (shim FUN_COLLISION_TRACE): one row per FUN_0040d9b0 call,
a 16-byte header (tick, index_i, index_j, 0) and four 0x418-byte car bodies (before i, before j,
after i, after j; body = car record from +0x6f8). For each victim k (0 = first car, 1 = second)
the routine computes, from the PRE-call state only (native vehicle_collision.cpp, 0x40e0bf..0x40e1e2):

    avg = (vel_i + vel_j) / 2
    rel = vel_victim - avg
    vn  = -(pos_i - pos_j) for k = 0, +(pos_i - pos_j) for k = 1     (victim normal)
    c   = (rel . vn) / |rel|

c > 0 is the separating branch (x = 0, zero impulse, velocity still reflected). Reports, per run,
the number of calls and victim calls with c > 0 and c < 0, and the closest c to zero.

Round 15: a call whose AABB stage passes (FUN_0040da0d..0x40da63, the boxes overlap) is an
overlap call even when no body changes. The AABB is read from the after-call body (+0x830..+0x83c);
the routine refreshes it only at call start (vehicle_collision.cpp), so it is the pre-call box.
Overlap calls are split into changed (contacts, as before) and unchanged. c is read from the
pre-call state for both groups, so a c > 0 overlap that leaves the bodies untouched is counted.

Usage: fun_collision_sign.py RUN_DIR [RUN_DIR ...]   (JSON on stdout; read-only). Contacts are the
calls that changed a body; `aabb_overlap_unchanged` counts the overlapping calls that did not.
"""

from __future__ import annotations

import json
import math
import struct
import sys
from pathlib import Path

HEADER = 16
BODY = 0x418
BASE = 0x6F8
POS_X, POS_Y = 0x6F8, 0x700
VEL_X, VEL_Y = 0x738, 0x740  # planar velocity (VehicleCollisionBody vel_x/vel_y)
ROW = HEADER + 4 * BODY


def moved(before: bytes, after: bytes) -> bool:
    """True when the routine changed the position, velocity or yaw of a body."""
    for off in (POS_X, POS_Y, VEL_X, VEL_Y, 0x770):
        if before[off - BASE:off - BASE + 8] != after[off - BASE:off - BASE + 8]:
            return True
    return False


AABB = 0x830  # float min x, max x, min y, max y (refreshed by FUN_0040d850 at call start)


def aabb_overlap(after_i: bytes, after_j: bytes) -> bool:
    """The AABB stage of FUN_0040d9b0 (vehicle_collision.cpp 0x40da0d..0x40da63), exits on separation."""
    a = [struct.unpack_from("<f", after_i, AABB - BASE + 4 * k)[0] for k in range(4)]
    b = [struct.unpack_from("<f", after_j, AABB - BASE + 4 * k)[0] for k in range(4)]
    if a[0] > b[1]:
        return False
    if not a[1] >= b[0]:
        return False
    if a[2] > b[3]:
        return False
    if not a[3] >= b[2]:
        return False
    return True


def victim_c(before_i: bytes, before_j: bytes) -> tuple[float, float]:
    def pv(block: bytes) -> tuple[float, float, float, float]:
        px = struct.unpack_from("<d", block, POS_X - BASE)[0]
        py = struct.unpack_from("<d", block, POS_Y - BASE)[0]
        vx = struct.unpack_from("<d", block, VEL_X - BASE)[0]
        vy = struct.unpack_from("<d", block, VEL_Y - BASE)[0]
        return px, py, vx, vy

    ix, iy, ivx, ivy = pv(before_i)
    jx, jy, jvx, jvy = pv(before_j)
    avg_x = (ivx + jvx) / 2.0
    avg_y = (ivy + jvy) / 2.0
    out = []
    # native vehicle_collision.cpp: nx = -(first - second); victim normal = -n for the first
    # car (k = 0, i.e. first - second) and +n for the second car (k = 1, second - first).
    dist = math.hypot(ix - jx, iy - jy)
    ux, uy = ((ix - jx) / dist, (iy - jy) / dist) if dist > 0.0 else (0.0, 0.0)
    for vx, vy, sign in ((ivx, ivy, 1.0), (jvx, jvy, -1.0)):
        rel_x, rel_y = vx - avg_x, vy - avg_y
        speed = math.hypot(rel_x, rel_y)
        if speed == 0.0:
            out.append(0.0)
            continue
        out.append((rel_x * sign * ux + rel_y * sign * uy) / speed)
    return out[0], out[1]


def summarise(run: Path) -> dict:
    path = run / "qa-io" / "fun_collision_calls.bin"
    if not path.is_file():
        return {"run": run.name, "status": "no fun_collision_calls.bin"}
    data = path.read_bytes()
    rows = len(data) // ROW
    pos_ticks = []
    victims = {"c_positive": 0, "c_negative": 0, "c_zero": 0}
    contacts = 0
    non_contact = 0
    overlap_unchanged = 0
    overlap_victims = {"c_positive": 0, "c_negative": 0, "c_zero": 0}
    first_positive_overlap = None
    closest = None
    first_positive = None
    for r in range(rows):
        off = r * ROW
        tick, index_i, index_j, _ = struct.unpack_from("<4I", data, off)
        pos_ticks.append(tick)
        b = off + HEADER
        before_i = data[b:b + BODY]
        before_j = data[b + BODY:b + 2 * BODY]
        after_i = data[b + 2 * BODY:b + 3 * BODY]
        after_j = data[b + 3 * BODY:b + 4 * BODY]
        # The routine returns at once when the boxes do not overlap (no body changes).
        # Overlapping calls that change no body are counted separately (round 15); the
        # contact counts below stay as they were: only calls that changed a body.
        if not aabb_overlap(after_i, after_j):
            non_contact += 1
            continue
        c0, c1 = victim_c(before_i, before_j)
        if not moved(before_i, after_i) and not moved(before_j, after_j):
            overlap_unchanged += 1
            for k, c in enumerate((c0, c1)):
                key = "c_positive" if c > 0 else "c_negative" if c < 0 else "c_zero"
                overlap_victims[key] += 1
                if c > 0 and first_positive_overlap is None:
                    first_positive_overlap = {"tick": tick, "victim": k, "c": round(c, 6),
                                              "pair": [index_i, index_j]}
            continue
        contacts += 1
        for k, c in enumerate((c0, c1)):
            if c > 0:
                victims["c_positive"] += 1
                if first_positive is None:
                    first_positive = {"tick": tick, "victim": k, "c": round(c, 6),
                                      "pair": [index_i, index_j]}
            elif c < 0:
                victims["c_negative"] += 1
            else:
                victims["c_zero"] += 1
            if closest is None or abs(c) < abs(closest["c"]):
                closest = {"tick": tick, "victim": k, "c": round(c, 6)}
    return {"run": run.name, "calls": rows, "contact_calls": contacts, "no_contact_calls": non_contact,
            "aabb_overlap_unchanged": overlap_unchanged,
            "aabb_overlap_unchanged_victim_counts": overlap_victims,
            "first_c_positive_unchanged": first_positive_overlap,
            "ticks": [min(pos_ticks), max(pos_ticks)] if rows else None,
            "victim_counts": victims, "first_c_positive": first_positive, "closest_to_zero": closest}


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    results = [summarise(Path(arg)) for arg in sys.argv[1:]]
    print(json.dumps(results, indent=1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
