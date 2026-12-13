"""Admission and strict repeat of private mcr.fun-capture.v2 references."""
from __future__ import annotations

import dataclasses
import hashlib
import json
import math
from pathlib import Path
import struct

from .build_shim import REPO_ROOT, sha256_file
from .drive_oracle import EXE_SHA, DAT_SHA
from .fun_duel_run import SEED, SEED3, WEAPON_CELLS, load_seeded_profile
from .telemetry import (load_telemetry_bin, ORACLE_MAGIC,
                        ORIGINAL_VEHICLE_ATTRIBUTES, ORIGINAL_VEHICLE_ARMOR_UNITS)

SCHEMA = "mcr.fun-capture.v2"
CHANNELS = ("fun_oracle.bin", "fun_oracle_rng.bin", "fun_rear_objects.bin",
            "fun_duel_pose.bin", "fun_duel_emp.bin", "fun_duel_special.bin",
            "fun_duel_recovery.bin", "fun_refill.bin", "fun_proj_state.bin", "telemetry.bin")
HEADER = struct.Struct("<17I")
DRAW = struct.Struct("<9I")
CAR_START = 0x6f8
CAR_SIZE = 0xbb8 - CAR_START
SHOT_SIZE = 48
OBJECT_SIZE = 32
OBJECTS = 600
SHOT_LIMIT = 500
MAX_TICK = 4000
FORMATS = {"i32": "i", "u32": "I", "f32": "f", "f64": "d", "u8": "B"}
CAR = (
    *(("f64", s, offset) for s, offset in (
        ("x", 0x6f8), ("y", 0x700), ("z", 0x708), ("speed", 0x730), ("vx", 0x738),
        ("vy", 0x740), ("vz", 0x748), ("forward_x", 0x750), ("forward_y", 0x758),
        ("forward_z", 0x760), ("yaw", 0x770), ("pitch", 0x780), ("roll", 0x788),
        ("ground_z", 0x7b0), ("power", 0x848), ("drag", 0x850), ("rolling", 0x858),
        ("lateral_threshold", 0x860))),
    *(("f32", s, offset) for s, offset in (
        ("steer", 0x894), ("throttle", 0x898), ("steer_target", 0x8a8),
        ("throttle_target", 0xb78), ("booster_accel", 0x870), ("visual_steer", 0x778),
        ("wheel_spin", 0x790), ("slope", 0x8ac), ("azimuth", 0x8b0), ("slip", 0xa00))),
    *(("u8", s, offset) for s, offset in (
        ("active", 0x795), ("grounded", 0x7a5), ("glue", 0x7a6), ("grip", 0x8b4),
        ("crossed_start", 0xad1), ("finish_lock", 0xad3), ("ram", 0xb08),
        ("armor", 0xb09), ("protection", 0xb8c), ("low_health", 0xa14))),
    *(("i32", s, offset) for s, offset in (
        ("layer", 0x7b8), ("surface", 0x7c8), ("face", 0xb60), ("booster", 0x874),
        ("recovery", 0x878), ("buttons", 0x89c), ("health_limit", 0x904), ("health", 0x908),
        ("respawn", 0x90c), ("cause", 0xa0c), ("laps", 0xac4), ("checkpoint", 0xad4),
        ("race_ticks", 0xae8), ("score", 0xaf4), ("damage_timer", 0xb0c),
        ("rear", 0x958), ("rear_level", 0x95c), ("rear_ammo", 0x964),
        ("extra", 0x970), ("extra_level", 0x974), ("extra_ammo", 0x978))),
    *(("i32", f"front{i}_{name}", 0x910+24*i+delta) for i in range(3)
      for name, delta in (("id", 0), ("level", 4), ("ammo", 12))),
    ("u32", "emp_mask", 0xa1c),
    *(("u32", f"emp{i}", 0xa20+4*i) for i in range(6)),
)


def digest(path: Path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def masks(plan):
    drivers, end = len(plan["roster"]), plan["end"]
    require(2 <= drivers <= 3 and len(plan["controls"]) == drivers, "bad driver count")
    inputs = [[0, 0, 0] for _ in range(end + 1)]
    for who, spans in enumerate(plan["controls"]):
        require(len(spans) <= 4096, "input capacity exceeded")
        for start, stop, mask in spans:
            require(all(type(v) is int for v in (start, stop, mask)) and
                    (480 if who else 500) <= start < stop <= end and
                    not mask & ~(0xcf if who else 0x1ff), f"bad P{who} key span")
            for tick in range(start, stop):
                inputs[tick][who] |= mask
    return inputs


DECK = "FUN_COURSE_RESOURCE=10"


def setup_line(line):
    return line.startswith("FUN_PREPARE_") or line == DECK


def check_plan(p, m, config):
    end, seed = p["end"], p["seed"]
    require(type(end) is int and 500 <= end <= MAX_TICK and type(seed) is int and 0 <= seed < 2**32,
            "invalid capture duration or seed")
    require(p["schema"] == m["schema"] == SCHEMA and p["mode"] == "deathmatch" and
            p["phases"] == ["grid", "init", "post"] and p["start"] == 0 and
            type(p["world"]) is int and (p["world"] == 10 if DECK in p["setup"] else 41 <= p["world"] <= 51)
            and p["stride"] == 1000000000 and
            p["channels"] == list(CHANNELS) and p["end"] == m["end_tick"] and
            p["class"] == ("prepared" if p["setup"] else "input-only"), "invalid capture plan")
    require(m["rear_trace"] is True and m["special_trace"] is True, "required trace disabled")
    n = len(p["roster"])
    require(m["drivers"] == n and p["roster"] == [[m["p0_model"], m["purchase"]],
            [m["model1"], m["buy1"]], [m["model2"], m["buy2"]]][:n] and
            p["controls"] == [m[f"p{i}_keys"] for i in range(n)], "roster or controls differ")
    require(p["profile_sha256"] == m["seeded_profile_sha256"] and
            p["shim_sha256"] == m["shim_dll_sha256"] and
            all(len(bytes.fromhex(p[k])) == 32 for k in ("profile_sha256", "shim_sha256")),
            "unidentified shim or profile")
    lines = config.splitlines()
    expected = ["MODE=batch", "ALLOW_FALSE_START=1", "CAPTURE_EVERY=0", f"RENDER_STRIDE={p['stride']}",
                f"MAX_SIM_TICKS={end+10}", "MAX_TOTAL_STEPS=9000", "EXIT_ON_DONE=1", "FUN_TRACE=1",
                "FUN_DUEL_POSE_TRACE=1", "FUN_COLLISION_TRACE=1", "FUN_DUEL_EMP_TRACE=1",
                "FUN_PROJ_STATE_FROM=480", f"FUN_PROJ_STATE_TRACE={end}",
                "FUN_REAR_TRACE=1", f"FUN_REAR_TRACE_END={end}",
                f"FUN_ORACLE_END={end}", f"FUN_ORACLE_SEED={seed}",
                "FUN_RNG_TRACE=1", "FUN_COSMETIC_RNG_FULL=1", "FUN_DUEL_SPECIAL_TRACE=1"]
    expected[13:13] = [line for key, line in (("face_trace", "FUN_FACE_TRACE=1"),
                                              ("d27_probe", "FUN_D27_PROBE=1"),
                                              ("contact_probe", "FUN_CONTACT_PROBE=1")) if m.get(key)]
    if m["audio_trace"]:
        expected.append("AUDIO_TRACE=1")
    extras = m["shim_config_extra"]
    require(extras.count(DECK) <= 1 and all(setup_line(s) or s.startswith("FUN_CAPTURE=") for s in extras),
            "unknown configuration override")
    expected += extras
    for i, spans in enumerate(p["controls"]):
        if i == 1 and spans:
            expected.append("FUN_P1_INPUT_SCRIPT=1")
        prefix = ("KEY", "P1KEY", "P2KEY")[i]
        expected.extend(f"{prefix}={s}:{e}:{mask:#04x}" for s, e, mask in spans)
        if i == 0 and (pose := m["prepared_pose"]):
            expected.extend([f"FUN_PREPARE_POSE_TICK={pose['tick']}",
                             "FUN_PREPARE_POSE=" + ",".join(map(str, pose["p0_pose_um_x_y_z_yaw_fx_fy"]))])
    require(lines == expected and p["setup"] == [s for s in lines if setup_line(s)],
            "config does not match declared inputs, channels or writes")
    verify_events(p["events"], players=n, end=end)
    return masks(p)


def check_isolation(path):
    # Never follow an unchecked path in private metadata.
    parent = REPO_ROOT / "analysis/raw/runtime-traces/mcr03/followup"
    require(path.resolve().parent == parent.resolve(), "unexpected runner location")
    require("Xauthority enforced, Wine DISPLAY confirmed" in (path / "smoke.log").read_text()
            and "virtual keyboard hold, mouse and Return-helper events received by test window"
            in (path / "game-display-check.log").read_text()
            and (path / "result.txt").read_text().strip() == "Wine entrypoint process exit status: 0",
            "unverified display isolation or runner exit")


def verify_channels(io, outputs, *, channels=(*CHANNELS, "fun_launch_car.bin")):
    required = set(channels) | {"config.txt", "shim.log", "step_state.txt"}
    require(required <= outputs.keys(), "missing required channel hash")
    for name, info in outputs.items():
        require(name == Path(name).name and name not in ("", ".."), "bad channel name")
        path = io / name
        require(path.stat().st_size == info["bytes"] and (info["bytes"] or name not in required)
                and digest(path) == info["sha256"], f"empty or changed {name}")


def verify_runner(root, m):
    io = root / "qa-io"
    runner = (root / "runner_stdout.log").read_text().splitlines()
    log = (io / "shim.log").read_text()
    require(f"{EXE_SHA}  mounted executable" in runner and f"{DAT_SHA}  mounted DAT" in runner and
            "Wine entrypoint process exit status: 0" in runner and
            [s for s in runner if s.startswith("Evidence directory: ")] == [f"Evidence directory: {m['evidence_dir']}"] and
            Path(m["evidence_dir"]).name and "verified QA hooks on canonical AsphaltDuell.exe" in log and
            "hook_init_step race entered" in log and "QA session finished cleanly" in log and "ERROR" not in log,
            "unverified runner, hooks or incomplete exit")
    check_isolation(Path(m["evidence_dir"]))


def admission(root):
    m = json.loads((root / "manifest.json").read_text())
    io = root / "qa-io"
    require(m["status"] == "captured" and m["runner_exit"] == 0 and m["hooks_verified"] is True and
            m["profile_restored"] is True and m["race_entered"] is True and
            m["exe_sha256"] == EXE_SHA and m["dat_sha256"] == DAT_SHA, "unclean capture or wrong media")
    plan = root / "plan.json"
    require(sha256_file(plan) == m["plan_sha256"], "changed capture plan")
    p = json.loads(plan.read_text())
    require(sha256_file(root / "config.txt") == p["config_sha256"] == sha256_file(io / "config.txt"),
            "changed config")
    inputs = check_plan(p, m, (io / "config.txt").read_text())
    verify_runner(root, m)
    if DECK in p["setup"]:
        require("FUN_COURSE_RESOURCE loader call: previous=41 set=10" in (io/"shim.log").read_text(),
                "undeclared or missing course-10 loader override")
    seed = SEED3 if m["drivers"] == 3 else SEED
    require(m["seed_profile"] == seed and
            hashlib.sha256(load_seeded_profile(seed)).hexdigest() == p["profile_sha256"],
            "unexpected seeded profile")
    if m["profile_before_sha256"] is not None:
        require(digest(root/"profile-before.ini") == m["profile_before_sha256"], "different profile backup")
    verify_channels(io, m["outputs"])
    state = dict(s.split("=", 1) for s in (io / "step_state.txt").read_text().splitlines() if "=" in s)
    require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == p["world"] and
            int(state["CALL_SEQ"]) == p["end"] + 10, "wrong course or incomplete session")
    return m, p, inputs


@dataclasses.dataclass(frozen=True)
class Frame:
    phase: int
    tick: int
    game_tick: int
    mode: int
    world: int
    countdown: int
    players: int
    shot_count: int
    draws: int
    gameplay: int
    counter: int
    cosmetic: int
    polls: int
    masks: tuple
    cars: tuple
    shots: bytes

    def car(self, who, offset, kind="i"):
        return struct.unpack_from("<"+kind, self.cars[who], offset-CAR_START)[0]


def race_frames(stream, p, inputs, *, mode=2):
    for i in range(p["end"] + 3):
        phase, tick = min(i, 2), max(i-2, 0)
        b = stream.read(HEADER.size)
        require(len(b) == HEADER.size, f"missing oracle checkpoint {phase}/{tick}")
        magic, *h = HEADER.unpack(b)
        n, shots = h[6:8]
        require(magic == 0x324e5546 and h[:2] == [phase, tick] and n == len(p["roster"]) and
                h[3:5] == [mode, p["world"]] and shots <= SHOT_LIMIT and h[-3:] == inputs[tick] and
                (phase != 2 or h[2] == tick), f"invalid checkpoint or controls at {phase}/{tick}")
        cars = tuple(stream.read(CAR_SIZE) for _ in range(n))
        slots = stream.read(shots * SHOT_SIZE)
        require(len(cars[-1]) == CAR_SIZE and len(slots) == shots * SHOT_SIZE, f"short payload at {tick}")
        yield Frame(*h[:-3], tuple(h[-3:]), cars, slots)


def frames(stream, p, inputs, *, mode=2):
    yield from race_frames(stream, p, inputs, mode=mode)
    require(not stream.read(1), "unexpected trailing checkpoint")


def rng_rows(data):
    require(data and not len(data) % DRAW.size, "truncated RNG stream")
    states = [None, None]
    counter = None
    for index, row in enumerate(DRAW.iter_unpack(data)):
        ordinal, phase, tick, kind, site, before, count, after, value = row
        stream = int(kind == 2)
        require(ordinal == index and phase <= 3 and kind <= 2 and
                states[stream] in (None, before) and
                (count == 0 if stream else counter in (None, count)), f"RNG order at draw {index}")
        expected = ((before if kind else value) * 214013 + 2531011) & 0xffffffff
        require(expected == after and (not kind or value == (after >> 16) & 0x7fff),
                f"invalid RNG value at draw {index}")
        states[stream] = after
        if not stream:
            counter = (count + 1) & 0xffffffff if kind else 0
        yield row, (*states, counter)


def fixed_rows(io, name, size, start, stop, drivers=0):
    raw = (io / name).read_bytes()
    width = drivers or 1
    require(len(raw) == size * (stop-start) * width, f"incomplete {name} span")
    for i, offset in enumerate(range(0, len(raw), size)):
        t, who = struct.unpack_from("<II", raw, offset)
        require(t == start + i//width and (not drivers or who == i % width),
                f"unexpected {name} row {i}")
    return memoryview(raw)


def verify_events(events, frames=None, *, players=0, end=0):
    if frames:
        players, end = frames[0].players, len(frames)-1
    require(isinstance(events, list) and events and len(set(events)) == len(events),
            "require a nonempty list of unique event checks")
    for event in events:
        parts = event.split(":")
        if parts[0] == "health" and len(parts) == 4:
            who, tick, value = map(int, parts[1:])
            require(0 <= who < players and 0 < tick <= end, "invalid health event")
            if frames is None:
                continue
            matched = frames[tick].car(who, 0x908) == value and frames[tick-1].car(who, 0x908) != value
        elif parts[0] in ("moving", "undamaged") and len(parts) == 2:
            who = int(parts[1])
            require(0 <= who < players, "invalid driver")
            if frames is None:
                continue
            if parts[0] == "moving":
                matched = any(abs(f.car(who, 0x730, "d")) > 0.01 for f in frames)
            else:
                matched = all(f.car(who, 0x908) == frames[0].car(who, 0x908) for f in frames)
        elif parts[0] == "shots" and len(parts) == 2:
            minimum = int(parts[1])
            require(1 <= minimum <= SHOT_LIMIT, "invalid shot count")
            if frames is None:
                continue
            matched = any(f.shot_count >= minimum for f in frames)
        else:
            raise ValueError(f"unknown required event {event}")
        require(matched, f"missing required event {event}")


def loadout(purchase):
    if purchase in ("none", None):
        return -1, -1, 0
    kind, number = purchase.split(":")
    cell = int(number)
    if kind == "weapon" and cell in WEAPON_CELLS:
        return WEAPON_CELLS[cell][1], -1, 0
    if kind == "defense" and 1 <= cell <= 5:
        return -1, cell-1, 0
    if kind == "special" and 1 <= cell <= 4:
        return -1, -1, cell
    raise ValueError("unknown purchase")


# Original garage eligibility from RVA 0x4f380, by runtime ID within
# each category. Reject impossible purchases before starting Wine. The
# grid snapshot still has to prove that each actual purchase happened.
AVAILABLE = (
    ("101110000", "01000", "0010"), ("101110000", "01100", "1010"),
    ("101100001", "10000", "1110"), ("101111001", "11101", "1011"),
    ("111111100", "11110", "1101"), ("110101110", "10011", "1111"),
    ("111111110", "11111", "0110"), ("111010011", "10011", "0101"),
)


def verify_purchases(roster):
    for who, (model, purchase) in enumerate(roster):
        require(type(model) is int and 0 <= model < len(AVAILABLE), f"unknown model P{who}")
        front, rear, special = loadout(purchase)
        for flags, index in zip(AVAILABLE[model], (front, rear, special-1), strict=True):
            require(index < 0 or flags[index] == "1", f"P{who} cannot buy {purchase} on model {model}")


def verify_grid(grid, roster):
    """Check what the garage actually installed before any prepared update."""
    for who, (model, purchase) in enumerate(roster):
        require(type(model) is int and 0 <= model <= 7, f"unknown model P{who}")
        # The setup routine widens single-precision table entries into doubles.
        power, accel, drag, rolling, steer = struct.unpack(
            "<5f", struct.pack("<5f", *ORIGINAL_VEHICLE_ATTRIBUTES[model]))
        require(tuple(grid.car(who, off, "d") for off in (0x848, 0x850, 0x858, 0x860)) ==
                (power, drag, rolling, accel) and grid.car(who, 0x868, "f") == accel and
                grid.car(who, 0x86c, "f") == steer and
                grid.car(who, 0x904) == 20 * ORIGINAL_VEHICLE_ARMOR_UNITS[model],
                f"unexpected driver parameters P{who}")
        front, rear, special = loadout(purchase)
        expected = [front, -1, -1, rear, special-3 if special >= 3 else -1,
                    int(special == 1), int(special == 2)]
        actual = [grid.car(who, off) for off in (0x910, 0x928, 0x940, 0x958, 0x970)]
        actual.extend(grid.car(who, off, "B") for off in (0xb08, 0xb09))
        require(actual == expected, f"loadout mismatch P{who}: {actual} != {expected}")


@dataclasses.dataclass
class Capture:
    root: Path
    manifest: dict
    plan: dict
    checkpoints: list[Frame]
    draws: list
    objects: memoryview

    @property
    def identity(self):
        return Path(self.manifest["evidence_dir"]).name

    def pool(self, tick):
        start = tick * 19216 + 16
        return self.objects[start:start + OBJECTS * OBJECT_SIZE]


def verify_checkpoints(checkpoints, draws, *, presentation_sites=()):
    floats = tuple((FORMATS[kind], offset) for kind, _, offset in CAR if kind.startswith("f"))
    last = polls = 0
    for f in checkpoints:
        require(last <= f.draws <= len(draws) and polls <= f.polls, f"lost RNG or poll at {f.tick}")
        require(f.polls == (1 + f.tick//6 if f.phase == 2 else 0), f"incorrect input poll at {f.tick}")
        # A render callback runs after publication and before the next step.
        # Only explicitly verified cosmetic sites can consume that interval.
        update_started = False
        for event, _ in draws[last:f.draws]:
            if event[1:3] == (f.phase, f.tick):
                update_started = True
            else:
                require(not update_started and f.phase == 2 and f.tick > 0 and
                        event[1:4] == (3, f.tick-1, 2) and event[4] in presentation_sites,
                        f"misplaced RNG event at {f.phase}/{f.tick}")
        last, polls = f.draws, f.polls
        if last:
            game, cosmetic, counter = draws[last-1][1]
            require(game in (None, f.gameplay) and counter in (None, f.counter) and
                    cosmetic in (None, f.cosmetic), f"RNG checkpoint mismatch at {f.phase}/{f.tick}")
        for car in f.cars:
            values = (struct.unpack_from("<"+fmt, car, offset-CAR_START)[0] for fmt, offset in floats)
            require(all(map(math.isfinite, values)), f"non-finite car state at {f.tick}")
        for row in struct.iter_unpack("<8f8xbBxbxBh", f.shots):
            require(row[9] < f.players and all(map(math.isfinite, row[:8])), f"invalid shot at {f.tick}")
    require(last == len(draws), "extra RNG rows")


def load_capture(root):
    m, p, inputs = admission(root)
    io = root / "qa-io"
    n = len(p["roster"])
    stop = p["end"] + 1
    with (io / "fun_oracle.bin").open("rb") as stream:
        checkpoints = list(frames(stream, p, inputs))
    verify_grid(checkpoints[0], p["roster"])
    draws = list(rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][8] == p["seed"] and
            all(r[3] and r[4] != 0x4191a7 for r, _ in draws[1:]), "missing, repeated or wrong launch seed")
    verify_checkpoints(checkpoints, draws)
    objects = fixed_rows(io, "fun_rear_objects.bin", 19216, 0, stop)
    for t in range(stop):
        for x, y, z, life in struct.iter_unpack("<fff4xi12x", objects[t*19216+16:(t+1)*19216]):
            if life >= 0:
                require(all(map(math.isfinite, (x, y, z))), "non-finite occupied object")
    shots = fixed_rows(io, "fun_proj_state.bin", 472, 480, stop)
    # The old channels continue through the runner's ten-update tail.
    end = p["end"] + 10
    poses = fixed_rows(io, "fun_duel_pose.bin", 64, 0, min(end, MAX_TICK+1), n)
    ammo = fixed_rows(io, "fun_refill.bin", 60, 0, end)
    emp = fixed_rows(io, "fun_duel_emp.bin", 88, 480, min(end, MAX_TICK+1), n)
    special = fixed_rows(io, "fun_duel_special.bin", 36, 480, min(end, MAX_TICK+1), n)
    fixed_rows(io, "fun_duel_recovery.bin", 16, 480, min(end, MAX_TICK+1), n)
    telemetry = load_telemetry_bin(io / "telemetry.bin")
    require(len(telemetry) == end, "wrong telemetry span")
    for f in checkpoints[2:]:
        t = f.tick
        rec = telemetry[t]
        require(rec.oracle_magic == ORACLE_MAGIC and rec.call_seq == rec.game_tick == rec.sim_tick_index == t
                and rec.participant_count == n and rec.race_type == 2 and rec.course_id == p["world"]
                and rec.input_mask == inputs[t][0] & 255 and rec.inv_hz == 120, f"telemetry mismatch at {t}")
        require(struct.unpack_from("<I", ammo, t*60+12)[0] == f.car(0, 0x91c, "I"),
                f"ammo mismatch at {t}")
        if t >= 480:
            offset = (t-480)*472
            count, written = struct.unpack_from("<II", shots, offset+4)
            require(count == f.shot_count and written == min(8, count) and
                    shots[offset+88:offset+88+written*48] == f.shots[:written*48],
                    f"legacy projectile prefix mismatch at {t}")
        for who in range(n):
            where = (t*n+who)*64
            require(poses[where+8:where+32] == f.cars[who][:24] and
                    struct.unpack_from("<i", poses, where+48)[0] == f.car(who, 0x908),
                    f"inconsistent pose at {t}/{who}")
            if t >= 480:
                idx = (t-480)*n+who
                require(emp[idx*88+8:idx*88+20] == special[idx*36+8:idx*36+20] ==
                        struct.pack("<iii", *(f.car(who, off) for off in (0x908, 0xaf4, 0xa0c))),
                        f"inconsistent player channels at {t}/{who}")
    verify_events(p["events"], checkpoints[2:])
    return Capture(root, m, p, checkpoints, draws, objects)
