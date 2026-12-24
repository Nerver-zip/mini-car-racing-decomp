"""The booster jump of the first Moon race (course 35) in the original and natively.

Both games load the same prepared League H save, a driver in car model 5 with
five engine, tire, armor and Nitro levels, and get the same keys. The original
records every car after each movement update, so pose, flight, lines, progress
and place can be compared for the whole race.

  moon_jump.py keys CASE      write the case's key spans with the native tool
  moon_jump.py capture CASE   drive the original (isolated Wine runner)
  moon_jump.py check CASE     compare the recording with the native race
  moon_jump.py story CASE     print the driver's progress and place
  moon_jump.py matrix         vary the jump natively and count the outcomes
  moon_jump.py attitude       long flights against the original's instructions

The save is prepared, not earned: only the driver's own car differs from the
native promotion fixture. See analysis/evidence/MOON-JUMP-PROGRESS.md.
"""
from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import csv
from hashlib import sha256
import itertools
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from . import championship_capture as campaign, championship_league as league
from . import circuit_records as records, race_commands, versus_capture as capture
from .drive_oracle import DEFAULT_DAT
from .fun_capture import digest, require

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "build/dev/mcr_moon_race"
MODEL, LEVEL = 5, 5
# lap, lateral position, aim, Nitro position (see moon_race.cpp), more options
CASES = {
    # Lands beyond checkpoint 4 without crossing its line, then drives on.
    "missed": ("--jump", "0", "1.6", "-1.6", "7.5", "--onward"),
    # The same landing, but the driver turns back over the line.
    "turn-back": ("--jump", "0", "1.6", "-1.6", "7.5"),
    # Nitro at the start of the straight: the flight crosses the line and counts.
    "counted": ("--jump", "0", "1.3", "0.8", "10", "--onward"),
}
SAMPLE = struct.Struct("<17I")
CONTINUOUS = ("x", "y", "z", "vx", "vy", "vz", "yaw", "pitch", "roll", "ground_z")
DISCRETE = ("contact", "push", "health", "active", "segment", "checkpoint", "remaining", "laps",
            "wrong_way", "crossing", "rank")
LIMIT = 1e-6


def save(native_routes: Path, model: int = MODEL, engine: int = LEVEL) -> bytes:
    raw = bytearray(subprocess.check_output([native_routes, "--snapshot", "7"], timeout=60))
    require(sha256(raw).hexdigest() == campaign.PREPARED[7], "unexpected League H fixture")
    car = 0x330 + 0xc4  # driver record 0, saved car 0 (formats/ASPHALT-DUELL-PROFILE.md)
    paint, = struct.unpack_from("<i", raw, car + 4)
    struct.pack_into("<16i", raw, car, model, paint, LEVEL, -1, LEVEL, engine,
                     -1, 0, -1, 0, -1, 0, -1, 0, 1, LEVEL)
    return bytes(raw)


def spans(path: Path) -> list[tuple[int, int, int]]:
    return [tuple(map(int, line.split())) for line in path.read_text().splitlines()]


def native(case: str, out: Path, tool: Path, dat: Path, ticks: int, *, replay: bool) -> None:
    source = ("--keys", out / "keys.txt") if replay else (*CASES[case], "--emit", out / "keys.txt")
    log = subprocess.run([tool, dat, out / "save.ini", *source, "--trace", out / "native.csv",
                          "--ticks", str(ticks)], text=True, capture_output=True, check=True).stdout
    (out / "native.txt").write_text(log)


def plan(profile: bytes, shim: str, end: int, frames: list[int]):
    contract, base = campaign.plan("easy", shim, league=7, profile=profile,
                                   earned_final=sha256(profile).hexdigest())
    # Two races are allowed, but the observation ends inside the first one.
    config = league.journal_config(base, 2).replace("MAX_SIM_TICKS=60000", f"MAX_SIM_TICKS={end + 1}")
    config += "".join(f"CAPTURE={tick}\n" for tick in frames)
    contract.update(schema="mcr.moon-jump.v1", seed_profile="prepared-moon-car",
                    config_sha256=sha256(config.encode("ascii")).hexdigest())
    return contract, config


def original(io: Path, end: int):
    """Yield (tick, car, continuous, discrete) from the ledger and the Moon contacts."""
    route = records.route_tables(io)[0]  # the ledger holds line pointers
    with (io / "circuit_ledger.bin").open("rb") as ledger, (io / "circuit_moon.bin").open("rb") as moon:
        for tick in range(end + 1):
            block = ledger.read(records.STRIDE)
            contacts = moon.read(records.MOON_DRIVER.size * 8)
            if len(block) < records.STRIDE or len(contacts) < records.MOON_DRIVER.size * 8:
                require(tick == end, f"the recording stops at {tick}")
                return
            require(SAMPLE.unpack_from(block)[2] == tick, f"misordered record at {tick}")
            for i in range(8):
                row = dict(zip((k for k, _ in records.ROW),
                               records.DRIVER.unpack_from(block, records.HEADER.size + i * records.DRIVER.size)))
                row.update(zip((k for k, _ in records.MOON_ROW),
                               records.MOON_DRIVER.unpack_from(contacts, i * records.MOON_DRIVER.size)))
                row["health"] = row["hp"]
                row["segment"] = race_commands.route_index(row["segment"] & 0xffffffff, *route)
                yield tick, i, [row[k] for k in CONTINUOUS], [row[k] for k in DISCRETE]


def check(out: Path) -> dict:
    end = json.loads((out / "case.json").read_text())["end"]
    worst = dict.fromkeys(CONTINUOUS, 0.0)
    compared = undefined = 0
    with (out / "native.csv").open() as stream:
        for (tick, car, values, flags), row in zip(original(out / "qa-io", end), csv.DictReader(stream)):
            require((tick, car) == (int(row["tick"]), int(row["car"])), "misaligned native trace")
            mine = [int(row[k]) for k in DISCRETE]
            if mine != flags:
                k = next(i for i, (a, b) in enumerate(zip(mine, flags)) if a != b)
                return dict(status="DIVERGED", tick=tick, car=car, field=DISCRETE[k],
                            original=flags[k], native=mine[k], rows=compared)
            for k, value in zip(CONTINUOUS, values):
                if math.isnan(value) and math.isnan(float(row[k])):
                    undefined += 1
                    continue
                error = abs(value - float(row[k]))
                worst[k] = max(worst[k], error)
                if not error <= LIMIT:
                    return dict(status="DIVERGED", tick=tick, car=car, field=k, original=value,
                                native=float(row[k]), rows=compared)
            compared += 1
    return dict(status="PASS", ticks=compared // 8, cars=8, fields=len(CONTINUOUS) + len(DISCRETE),
                maximum_error=max(worst.values()), undefined_in_both=undefined)


def story(rows):
    """The driver's own row whenever place, progress, laps or flight change."""
    previous = None
    for tick, car, c, d in rows:
        if car:
            continue
        s = dict(zip(CONTINUOUS + DISCRETE, (*c, *d)))
        key = s["rank"], s["checkpoint"], s["laps"], s["active"], s["contact"] == 0
        if key != previous:
            print(f"{tick:6} place {s['rank'] + 1} checkpoint {s['checkpoint']} laps {s['laps']} "
                  f"way left {s['remaining']:6} line {s['segment']:4} "
                  f"{'air   ' if s['contact'] == 0 else 'ground'} nose {s['pitch'] * 57.29578:6.1f} "
                  f"at {s['x']:7.2f} {s['y']:7.2f} {s['z']:6.2f}{'' if s['active'] else ' destroyed'}")
        previous = key


def attitude(native: Path) -> dict:
    """Run 0x40a2fd..0x40a656 for every tick of the flights in flight_attitude_test.cpp.

    The face under the car is supplied as level ground at height 0. Vertical
    motion uses the original's instructions too. Everything else in the race
    is absent, so this shows the rule and not a race.
    """
    # Unicorn is needed only here.
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
    from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_FPCW
    from . import championship_flight as flight
    require(digest(flight.EXE) == flight.EXE_SHA256, "unexpected executable")
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    flight.map_image(uc)
    uc.reg_write(UC_X86_REG_FPCW, 0x27f)
    car, theme, ticks, error, report = flight.CAR, None, 0, 0.0, []
    double = lambda offset: struct.unpack("<d", uc.mem_read(car + offset, 8))[0]
    for line in subprocess.check_output([native, "--trace"], text=True, timeout=60).splitlines():
        row = line.split()
        require(len(row) == 9 and row[0] == "A", "unexpected native flight row")
        theme, backwards, tick, contact = map(int, row[1:5])
        if tick == 1:
            flight.write_i32(uc, flight.OWNER + 0x3f6c, theme)
            uc.mem_write(car, bytes(flight.STRIDE))
            uc.reg_write(UC_X86_REG_ESI, car)
            flight.write_i32(uc, car + 0x9f0, flight.OWNER)
            flight.write_i32(uc, car + 0x8b8, 120)
            flight.write_i32(uc, car + 0x8a4, 0x3f800000)
            for offset, value in ((0x738, -0.75 if backwards else 0.75), (0x748, 4.1 if len(report) == 1 else 3.6),
                                  (0x750, 1.0), (0x780, 0.3)):
                uc.mem_write(car + offset, struct.pack("<d", value))
            flight.block(uc, 0x40d454, 0x40d480)  # the theme's share of gravity
            uc.mem_write(car + 0x7a5, b"\x02")
        uc.reg_write(UC_X86_REG_EBX, 0)
        flight.block(uc, 0x408629, 0x40868e)
        flight.block(uc, 0x408dbb, 0x408e23)
        before = double(0x708), double(0x748)
        uc.reg_write(UC_X86_REG_EBX, 1)
        # Level ground's target pitch and roll, and the slope direction's cosine and sine.
        uc.mem_write(flight.STACK_TOP + 0x10, struct.pack("<ff", 0, 0))
        uc.mem_write(flight.STACK_TOP + 0x3c, struct.pack("<ff", 1, 0))
        flight.block(uc, 0x40a2fd, 0x40a656)
        require(uc.mem_read(car + 0x7a5, 1)[0] == contact, f"contact differs at flight {len(report)}, tick {tick}")
        for a, b in zip((*before, double(0x780), double(0x748)), map(float, row[5:]), strict=True):
            error = max(error, abs(a - b))
            require(abs(a - b) <= flight.LIMIT, f"flight {len(report)}, tick {tick}: x86 {a} native {b}")
        ticks += 1
        if contact:
            report.append(dict(theme=theme, backwards=bool(backwards), ticks=tick,
                               nose_before_landing=round(nose * 57.29577951308232, 3), nose_after=double(0x780)))
        nose = double(0x780)
    return dict(status="PASS", ticks=ticks, maximum_error=error, flights=report)


JUMP = re.compile(r"flight (?P<start>\d+) (?P<end>\d+) (?P<x0>\S+) (?P<y0>\S+) (?P<x>\S+) (?P<y>\S+) nose (?P<nose>\S+) "
                  r"line (?P<line>-?\d+) cp (?P<checkpoint>\d+) lap (?P<lap>-?\d+) rank (?P<rank>\d+) speed (?P<speed>\S+) "
                  r"rise (?P<rise>\S+) nitro [01](?P<destroyed> destroyed)?")


def outcome(jump: dict) -> str:
    """Checkpoint 4's line lies on x + y = -8.02, and the course leads to smaller values."""
    if jump["destroyed"]:
        return "destroyed"
    if int(jump["checkpoint"]) == 4:
        return "counted"
    return "missed" if float(jump["x"]) + float(jump["y"]) < -8.03 else "landed before"


def matrix(tool: Path, dat: Path, out: Path, workers: int) -> None:
    """Every row is one complete eight-car race up to and beyond the jump."""
    nitro = ("none", 10, 9.5, 7.5, 6.2)
    rows = [("first lap", 5, 5, (0, y, aim, n), ()) for y, aim, n in
            itertools.product((1.0, 1.15, 1.3, 1.45, 1.6), (-1.9, -1.6, -1.3, -1.0, -0.4, 0.2, 0.8), nitro)]
    rows += [("later laps", 5, 5, (lap, y, aim, n), ()) for lap, y, aim, n in
             itertools.product((1, 2, 3), (1.0, 1.3, 1.6), (-1.6, -0.4, 0.8), nitro)]
    rows += [("keys in the air", 5, 5, jump, ("--air", str(keys))) for jump, keys in
             itertools.product(((0, 1.6, -1.6, 7.5), (0, 1.3, 0.8, 10)), (0, 1, 2, 5, 9, 4, 8))]
    rows += [("stick", 5, 5, (0, y, aim, n), ("--analog",)) for y, aim, n in
             itertools.product((1.0, 1.3, 1.6), (-1.6, -1.3, -0.4, 0.8), ("none", 10, 7.5, 6.2))]
    rows += [("cars and engines", model, engine, (0, 1.6, -1.6, n), ()) for model, engine, n in
             itertools.product((4, 5, 6, 7), (0, 1, 2, 3, 4, 5), ("none", 10, 7.5, 6.2))]
    routes = tool.with_name("mcr_championship_route_tests")
    with tempfile.TemporaryDirectory() as folder:
        saves = {}
        for _, model, engine, _, _ in rows:
            if (model, engine) not in saves:
                saves[model, engine] = Path(folder) / f"{model}-{engine}.ini"
                saves[model, engine].write_bytes(save(routes, model, engine))

        def run(row):
            group, model, engine, jump, options = row
            command = [tool, dat, saves[model, engine], "--jump", *map(str, jump), "--onward", "--after", "1", *options]
            log = subprocess.run(command, text=True, capture_output=True, check=True).stdout
            jumps = [m.groupdict() for m in JUMP.finditer(log) if int(m["lap"]) == jump[0] and 4 < float(m["x0"]) < 7]
            result = dict(group=group, model=model, engine=engine, lap=jump[0], lateral=jump[1], aim=jump[2],
                          nitro_at=jump[3], options=options, result="no long flight")
            if jumps:
                j = jumps[-1]
                result.update(result=outcome(j), ticks=int(j["end"]) - int(j["start"]),
                              **{k: float(j[k]) for k in ("nose", "speed", "rise", "x", "y")})
            return result

        with ThreadPoolExecutor(workers) as pool:
            results = list(pool.map(run, rows))
    out.write_text(json.dumps(results, indent=1))
    for group in dict.fromkeys(row[0] for row in rows):
        for used in (False, True):
            chosen = [r for r in results if r["group"] == group and (r["nitro_at"] != "none") == used]
            if chosen:
                noses = [r["nose"] for r in chosen if "nose" in r and r["result"] != "destroyed"]
                print(f"{group:17} {'Nitro   ' if used else 'no Nitro'} {len(chosen):4} ",
                      dict(Counter(r["result"] for r in chosen)),
                      f"steepest landing {min(noses):.1f}" if noses else "")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=("keys", "capture", "check", "story", "matrix", "attitude"))
    parser.add_argument("case", choices=CASES, nargs="?", default="missed")
    parser.add_argument("--second", action="store_true", help="an independent repeat")
    parser.add_argument("--end", type=int, default=6000, help="last race tick to record")
    parser.add_argument("--frames", default="", help="race ticks to photograph, comma separated")
    parser.add_argument("--native-story", action="store_true", help="tell the native race instead")
    parser.add_argument("--workers", type=int, default=os.cpu_count())
    parser.add_argument("--tool", type=Path, default=TOOL)
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    out = capture.DIRECTORY / (f"moon-jump-{args.case}" + ("-repeat" if args.second else ""))
    prepared = out.with_name(out.name + "-keys")
    if args.action == "attitude":
        print(json.dumps(attitude(args.tool.with_name("mcr_flight_attitude_tests")), indent=2))
        return 0
    if args.action == "matrix":
        matrix(args.tool, args.dat, capture.DIRECTORY / "moon-jump-matrix.json", args.workers)
        return 0
    if args.action == "keys":
        prepared.mkdir(parents=True, exist_ok=True)
        (prepared / "save.ini").write_bytes(save(args.tool.with_name("mcr_championship_route_tests")))
        native(args.case, prepared, args.tool, args.dat, args.end + 1, replay=False)
        print((prepared / "native.txt").read_text(), end="")
        return 0
    if args.action == "capture":
        profile = (prepared / "save.ini").read_bytes()
        keys = [0] * (args.end + 1)
        for first, last, mask in spans(prepared / "keys.txt"):
            keys[first:min(last, args.end + 1)] = [mask] * (min(last, args.end + 1) - first)
        raw = bytes(itertools.chain.from_iterable((mask, 0, 0) for mask in keys))
        frames = [int(t) for t in args.frames.split(",") if t]
        capture.capture_observation(out, *plan(profile, digest(capture.SHIM_DLL), args.end, frames),
                                    multiplayer=False, profile=profile, timeout=900, circuit_keys=(raw,))
        for name in ("save.ini", "keys.txt"):
            (out / name).write_bytes((prepared / name).read_bytes())
        (out / "case.json").write_text(json.dumps(dict(case=args.case, end=args.end, frames=frames)))
    end = json.loads((out / "case.json").read_text())["end"]
    if args.action != "story" or args.native_story:
        native(args.case, out, args.tool, args.dat, end + 1, replay=True)
    if args.action == "story" and not args.native_story:
        story(original(out / "qa-io", end))
        return 0
    if args.action == "story":
        with (out / "native.csv").open() as stream:
            story((int(r["tick"]), int(r["car"]), [float(r[k]) for k in CONTINUOUS],
                   [int(r[k]) for k in DISCRETE]) for r in csv.DictReader(stream))
        return 0
    result = check(out)
    print(json.dumps(result, indent=2))
    return 0 if result["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
