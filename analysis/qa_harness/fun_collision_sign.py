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

Usage: fun_collision_sign.py RUN_DIR [RUN_DIR ...]   (JSON on stdout; read-only). Only calls that changed a body count as contacts.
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
        # The routine returns at once when the boxes do not overlap (no body changes), so
        # only calls that changed a body are contacts; c is read from those.
        if not moved(before_i, after_i) and not moved(before_j, after_j):
            non_contact += 1
            continue
        contacts += 1
        c0, c1 = victim_c(before_i, before_j)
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
