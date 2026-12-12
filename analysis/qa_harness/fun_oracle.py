"""Offline adapter for MCR-13 prepared captures and fun_pair_replay CSV.

Reads data only, never runs a command from the capture or a PR checkout.
"""
from __future__ import annotations

import csv
import hashlib
import json
import math
from pathlib import Path
import struct

from .build_shim import sha256_file
from .drive_oracle import EXE_SHA, DAT_SHA
from . import fun_capture, fun_repeat
from .state_oracle import Field, Sample, compare

# Native p columns, in the same order as fun_duel_emp.bin after tick/id.
PLAYER = (
    ("health", 4, 0x908, "i32"), ("score", 28, 0xaf4, "i32"), ("cause", 26, 0xa0c, "i32"),
    ("emp_mask", 6, 0xa1c, "u32"),
    *((f"emp{i}", 7+i, 0xa20+4*i, "u32") for i in range(6)),
    ("glue", 18, 0x7a6, "u8"), ("active", 3, 0x795, "u8"),
    ("vx", 15, 0x738, "f64"), ("vy", 16, 0x740, "f64"),
    ("x", 13, 0x6f8, "f64"), ("y", 14, 0x700, "f64"),
)
SPECIAL = (("protection", 5, 0xb8c, "u8"), ("damage_timer", 27, 0xb0c, "i32"))
AMMO = ("ammo", 17, 0x91c, "u32")
SHOT = (
    *(Field(key, key, f"shot+{4*i:#x}", "f32", 2e-5)
      for i, key in enumerate(("x", "y", "z", "dx", "dy", "dz", "speed", "ground"))),
    Field("weapon", "weapon", "shot+0x28", "i32"),
    Field("layer", "layer", "shot+0x2b", "i32"),
    Field("lifetime", "lifetime", "shot+0x2e", "i32"),
    Field("hit_mask", "hit_mask", "shot+0x2d", "u8"),
)
REAR = (
    Field("kind", "kind", "object+0xc", "i32"),
    Field("owner", "owner", "object+0x14", "u8"),
    *(Field(key, key, f"object+{4*i:#x}", "f32", 2e-5) for i, key in enumerate("xyz")),
    Field("lifetime", "lifetime", "object+0x10", "i32"),
)


def keyed(rows, width, name):
    result = {}
    for row in rows:
        key = row[:width]
        if key in result:
            raise ValueError(f"duplicate {name} {key}")
        result[key] = row[width:]
    return result


def decode_slots(count, written, slots, drivers):
    if written != count or count > 8:
        raise ValueError(f"incomplete projectile pool {written}/{count}")
    owners = {f"shots[{who}]": [] for who in range(drivers)}
    for i in range(count):
        *motion, weapon, who, layer, mask, lifetime = struct.unpack_from("<8f8xbBxbxBh", slots, i*48)
        if who >= drivers or not all(map(math.isfinite, motion)):
            raise ValueError("bad original slot")
        owners[f"shots[{who}]"].append(dict(zip(
            (f.name for f in SHOT), (*motion, weapon, layer, lifetime, mask), strict=True)))
    return owners


def reference_rows(root, manifest, ticks, players, hashes):
    def records(name, fmt):
        data = (root / "qa-io" / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        # The legacy purchase runner did not hash the refill channel.
        if name != "fun_refill.bin" or name in manifest["outputs"]:
            if hashes[name] != manifest["outputs"][name]["sha256"]:
                raise ValueError(f"changed {name}")
        record = struct.Struct(fmt)
        if not data or len(data) % record.size:
            raise ValueError(f"empty or incomplete {name}")
        return keyed(record.iter_unpack(data), 2 if name.startswith("fun_duel") else 1, name)

    cars = records("fun_duel_emp.bin", "<IIiii9I4d")
    ammo = records("fun_refill.bin", "<I8xI44x")
    shots = records("fun_proj_state.bin", "<III76x384s")
    armor = records("fun_duel_special.bin", "<IIiiiIIIi") if manifest["special_trace"] else None
    rear = records("fun_rear_objects.bin", "<I12x19200s") if manifest["rear_trace"] else None
    for t in ticks:
        for name, channel in (("projectiles", shots), ("ammo", ammo), ("rear", rear)):
            if channel is not None and (t,) not in channel:
                raise ValueError(f"missing {name} at tick {t}")
        values = {}
        for who, fields in enumerate(players):
            if (t, who) not in cars or (armor is not None and (t, who) not in armor):
                raise ValueError(f"missing player {who} at tick {t}")
            row = cars[t, who]
            if armor is not None:
                extra = armor[t, who]
                if row[:3] != extra[:3]:
                    raise ValueError(f"inconsistent player snapshots at {t}/{who}")
                row += extra[-2:]
            if who == 0:
                row += ammo[t,]
            values.update(zip((f.name for f in fields), row, strict=True))
        pools = decode_slots(*shots[t,], len(players))
        if rear is not None:
            # Compare the live rear subsequence in slot order. Static scenery
            # and unrelated pickups can occupy other original pool slots.
            pools["rear"] = []
            for x, y, z, kind, life, who in struct.iter_unpack("<fffh2xiB11x", rear[t,][0]):
                if life >= 0 and kind in range(5):
                    pools["rear"].append(dict(kind=kind, owner=who, x=x, y=y, z=z, lifetime=life))
        yield Sample(t, values, pools)


def native_rows(path, ticks, players, pool_schema):
    rows = {t: Sample(t, {}, {key: [] for key in pool_schema}) for t in ticks}
    with path.open(newline="") as stream:
        reader = csv.reader(stream)
        if next(reader, [])[:3] != ["kind", "tick", "id"]:
            raise ValueError("invalid fun_pair_replay header")
        for line in reader:
            if not line or line[0] not in ("p", "s", "r") or len(line) != {"p": 30, "s": 16, "r": 9}[line[0]]:
                raise ValueError(f"unexpected native record on line {reader.line_num}")
            kind, t, who = line[0], int(line[1]), int(line[2])
            if t not in rows:
                continue
            sample = rows[t]
            if kind == "p":
                if not 0 <= who < len(players):
                    raise ValueError(f"unknown driver {who}")
                for f in players[who]:
                    if f.name in sample.values:
                        raise ValueError(f"duplicate player {who} at {t}")
                    value = line[int(f.source)]
                    sample.values[f.name] = float(value) if f.kind == "f64" else int(value)
                continue
            key = "rear" if kind == "r" else f"shots[{who}]"
            target = sample.pools[key]
            if kind == "s" and int(line[3]) != len(target):
                raise ValueError(f"unordered projectile slots at {t}")
            slot = {}
            for field, value in zip(pool_schema[key], line[3 if kind == "r" else 4:], strict=True):
                if field.kind == "f32":
                    slot[field.name] = struct.unpack("<f", struct.pack("<f", float(value)))[0]
                    if not math.isfinite(slot[field.name]):
                        raise ValueError(f"non-finite {key} at {t}")
                else:
                    slot[field.name] = int(value)
            target.append(slot)
    return rows.values()


def check_pair(root: Path, end: int | None, strict: bool, producer: Path | None = None):
    m = json.loads((root / "manifest.json").read_text())
    pair = json.loads((root / "pair_compare.json").read_text())
    if (type(m["drivers"]) is not int or type(m["special_trace"]) is not bool or
            type(m["rear_trace"]) is not bool or
            m["exe_sha256"] != EXE_SHA or m["dat_sha256"] != DAT_SHA or m["runner_exit"] != 0
            or m["status"] != "captured" or not m["hooks_verified"] or not m["profile_restored"]
            or m["run"] != pair["run"] or not 2 <= m["drivers"] <= 8):
        raise ValueError("invalid prepared MCR-13 run or mismatched replay")
    if not isinstance(m.get("prepared_pose"), dict):
        raise ValueError("prepared replay requires an explicit pose checkpoint")
    first = m["prepared_pose"]["tick"]
    last = m["end_tick"] if end is None else end
    if "schema" in m and m["schema"] != fun_capture.SCHEMA:
        raise ValueError("unsupported Fun capture version")
    if "plan_sha256" in m or (root / "plan.json").exists() or "binding" in pair or "schema" in m:
        source = fun_capture.load_capture(root)
        binding = pair["binding"]
        if (source.plan["class"] != "prepared" or last != m["end_tick"] or
                binding["schema"] != "mcr.fun-pair.v1" or binding["policy"] != "bounded" or
                binding["class"] != "prepared" or binding["source"] != source.identity or
                binding["manifest_sha256"] != fun_capture.digest(root / "manifest.json") or
                binding["export_sha256"] != fun_capture.digest(root / "native_pair_replay.csv") or
                binding["diagnostics_sha256"] != fun_capture.digest(root / "native_pair_replay.stderr") or
                not producer or binding["producer_sha256"] != fun_capture.digest(producer)):
            raise ValueError("mismatched prepared export, window or --native producer")
    if not 480 <= first <= last <= m["end_tick"] <= 4000:
        raise ValueError("invalid prepared range")
    ticks = range(first, last+1)
    players = []
    pools = {}
    for who in range(m["drivers"]):
        fields = PLAYER + (SPECIAL if m["special_trace"] else ()) + ((AMMO,) if who == 0 else ())
        players.append([Field(f"p{who}.{name}", str(col), f"car+{offset:#x}", kind,
                              1e-6 if kind == "f64" else 0, f"vehicle[{who}]")
                        for name, col, offset, kind in fields])
        pools[f"shots[{who}]"] = SHOT
    if m["rear_trace"]:
        pools["rear"] = REAR
    hashes = {}
    native = root / "native_pair_replay.csv"
    result = compare(tuple(f for group in players for f in group),
                     reference_rows(root, m, ticks, players, hashes), native_rows(native, ticks, players, pools),
                     expected=len(ticks), strict=strict, start=first, pools=pools)
    result.update(schema="mcr.fun-pair.v1", mode="prepared-csv", evidence_class="prepared", scenario=m["run"],
                  first_tick=first, last_tick=last, capture_end=m["end_tick"],
                  drivers=len(players), exe_sha256=EXE_SHA, dat_sha256=DAT_SHA,
                  partial=last != m["end_tick"], reference_hashes=hashes,
                  native_csv_sha256=sha256_file(native),
                  capture_unpinned=sorted(set(hashes) - m["outputs"].keys()))
    if "binding" in pair:
        result.update(capture_schema=m["schema"], binding=pair["binding"], plan_sha256=m["plan_sha256"])
    return result


def run(args):
    if args.repeat_run:
        if len(args.pair_dir) != 1 or args.end_tick is not None or args.native:
            raise ValueError("a repeat requires exactly two full original runs")
        reports = [fun_repeat.check(args.pair_dir[0], args.repeat_run)]
    else:
        reports = [check_pair(path, args.end_tick, args.strict, args.native) for path in args.pair_dir]
    if args.json:
        print(json.dumps(reports, indent=2, allow_nan=False))
    else:
        for r in reports:
            if r["mode"] == "original-repeat":
                print(r["status"], r["mode"], r["policy"], r["run"], r["repeat_run"],
                      r["ticks"], "checkpoints", r["first_divergence"] or "")
                continue
            print(r["status"], "partial" if r["partial"] else "prepared", r["scenario"], r["first_tick"], "..", r["last_tick"],
                  r["drivers"], "drivers", r["first_divergence"] or "")
            if r["capture_unpinned"]:
                print("Missing capture-time hash for", ", ".join(r["capture_unpinned"]))
    return int(any(r["status"] != "PASS" for r in reports))


def register(sub):
    parser = sub.add_parser("oracle-fun", help="Check independent Fun repeats or prepared CSV exports")
    parser.add_argument("--pair-dir", type=Path, nargs="+", required=True)
    parser.add_argument("--repeat-run", type=Path, help="Independent original Fun v2 capture")
    parser.add_argument("--native", type=Path, help="Verify producer hash for a v2 prepared export")
    parser.add_argument("--end-tick", type=int, help="Explicit last checkpoint for a partial capture")
    parser.add_argument("--strict", action="store_true")
    parser.add_argument("--json", action="store_true")
    parser.set_defaults(func=run)
