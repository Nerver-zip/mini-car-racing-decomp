"""Prepared theme-0/5/0 motion, landing and debris arithmetic.

The x86 flight samples use a flat face and a synthetic phase boundary at z <= 0.
The native side also runs its normal motion and mesh contact selection.
An independent off-mesh fixture executes the original bilinear lookup.
There is no original race scheduler in this fixture.
"""
import json
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EIP,
                               UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_FPCW)

from .championship_awards import (EXE, EXE_SHA256, OWNER, RACE_STATE, STACK_TOP, STRIDE,
                                  map_image, read_i32, write_i32, x86_thiscall)
from .fun_capture import digest, require

CAR = RACE_STATE
RING = RACE_STATE + 0x2000
LIMIT = 1e-12


def block(uc, start, stop):
    uc.reg_write(UC_X86_REG_ESP, STACK_TOP)
    uc.emu_start(start, stop, count=1024)
    require(uc.reg_read(UC_X86_REG_EIP) == stop, f"incomplete instruction block at {start:#x}")


def vehicle(uc, theme, trial):
    # An ordinary active row, level heading, no damage or surface slope.
    uc.mem_write(CAR, bytes(STRIDE))
    uc.reg_write(UC_X86_REG_ESI, CAR)
    write_i32(uc, CAR+0x9f0, OWNER)
    write_i32(uc, CAR+0x8b8, 120)
    write_i32(uc, CAR+0x8a4, 0x3f800000)
    uc.mem_write(CAR+0x750, struct.pack("<d", 1.0))
    block(uc, 0x40d454, 0x40d480)
    # Action bit 3. Start after the action latch and stop before effect emission.
    write_i32(uc, CAR+0x978, 2)
    write_i32(uc, STACK_TOP+0x14, 8)
    if trial in (0, 3):
        if trial == 3:
            uc.mem_write(CAR+0x738, struct.pack("<d", 0.75))
            uc.mem_write(CAR+0x780, struct.pack("<d", 0.125))
        uc.mem_write(CAR+0x7a5, b"\x02")
        block(uc, 0x40b229, 0x40b2a6)  # Includes the call to FUN_0040d190.
        uc.mem_write(CAR+0x7a5, b"\0")
    else:
        uc.mem_write(CAR+0x708, struct.pack("<d", 0.375))
        block(uc, 0x40b229, 0x40b3b8)  # A Jumpjet attempt while airborne.
        if trial == 2:
            write_i32(uc, CAR+0x970, 1)
            for _ in range(2):  # A second Nitro request during the timer.
                block(uc, 0x40b229, 0x40b3b8)
    for tick in range(1, 241):
        uc.reg_write(UC_X86_REG_EBX, 0)
        block(uc, 0x408629, 0x40868e)
        block(uc, 0x408dbb, 0x408e23)
        z, = struct.unpack("<d", uc.mem_read(CAR+0x708, 8))
        vz, = struct.unpack("<d", uc.mem_read(CAR+0x748, 8))
        if z <= 0:
            # Supply the flat face's target pitch, roll, cosine and sine.
            # AL is the preceding contact byte. BL is the landing state.
            uc.reg_write(UC_X86_REG_EAX, 0)
            uc.reg_write(UC_X86_REG_EBX, 1)
            uc.mem_write(STACK_TOP+0x10, struct.pack("<ff", 0, 0))
            uc.mem_write(STACK_TOP+0x3c, struct.pack("<ff", 1, 0))
            block(uc, 0x40a385, 0x40a5c1)
        post_z, = struct.unpack("<d", uc.mem_read(CAR+0x708, 8))
        post_vz, = struct.unpack("<d", uc.mem_read(CAR+0x748, 8))
        yield (tick, read_i32(uc, CAR+0x978), read_i32(uc, CAR+0x874),
               uc.mem_read(CAR+0x7a5, 1)[0]), (z, vz, post_z, post_vz)
        if z <= 0:
            return
    raise ValueError(f"no plane crossing for theme {theme}, trial {trial}")


def particles(uc):
    write_i32(uc, RING+0x1a98, OWNER)
    write_i32(uc, RING+0x1a94, 120)
    uc.reg_write(UC_X86_REG_EBP, RING)
    block(uc, 0x4102a9, 0x4102d7)
    uc.mem_write(RING+4, struct.pack("<12f", 0, 0, 0, 0.75, -0.5, 0.88, 0, 0, 0, 0.25, 0.5, -0.125))
    for tick in range(1, 451):
        x86_thiscall(uc, 0x410620, RING, [0])
        raw = uc.mem_read(RING+4, 36)
        z, = struct.unpack_from("<f", raw, 8)
        yield tick, raw, z
        if z <= 0:
            return
    raise ValueError("no debris plane crossing")


def pads(uc, theme):
    direction = RACE_STATE + STRIDE
    uc.mem_write(direction, struct.pack("<3f", 0.6, -0.8, 0.25))
    write_i32(uc, CAR+0xa10, theme)
    for kind in (3, 4):
        for drag in (0.125, 0.11, 0.035):
            uc.mem_write(CAR+0x850, struct.pack("<d", drag))
            x86_thiscall(uc, 0x40e480, CAR, [-1 if kind == 3 else 1, direction])
            yield kind, drag, read_i32(uc, CAR+0xa54), uc.mem_read(CAR+0xa48, 12)


def objects(uc):
    """Exercise the non-homing update and the object lifetime pass, without targets."""
    manager = OWNER + 0x20000
    shot = manager + 0x2f8
    write_i32(uc, manager+0x60bc, 120)
    uc.mem_write(manager+0x60c0, struct.pack("<f", 20.0))
    write_i32(uc, manager+0x60d4, OWNER)
    # ID 4, no acceleration or steering. Start after allocation.
    uc.mem_write(shot, struct.pack("<7f", 0, 0, 0.375, 0.8, 0, 0.6, 6))
    uc.mem_write(shot+0x28, struct.pack("<B5xh", 4, 32767))
    # A synthetic two-node list in bucket 32. With no target participants
    # FUN_0040f900 enters the lifetime pass directly at 0x40fa48.
    first = OWNER + 0x8000
    second = first + 32
    head = OWNER + 0x57d8 + 32*4
    write_i32(uc, OWNER+0x57b4, 0)
    write_i32(uc, head, second)
    for node, z, kind, life, link in ((first, 0.375, 0, 0x40000000, 0),
                                       (second, 0.385, 4, 108, first)):
        uc.mem_write(node, struct.pack("<3f5I", 0, 0, z, kind, life, 0, 0, link))
    for tick in range(1, 97):
        x86_thiscall(uc, 0x411b40, manager, [0])
        x86_thiscall(uc, 0x40f900, OWNER, [])
        require(read_i32(uc, head) == second and read_i32(uc, second+28) == first and
                struct.unpack("<h", uc.mem_read(shot+0x2e, 2))[0] == 32767, "unexpected expiry")
        yield tick, uc.mem_read(shot, 12), [uc.mem_read(n, 20) for n in (first, second)]


def heightfield(uc, lines):
    """Original off-mesh caller including its two spills and 0x44cf80."""
    write_i32(uc, OWNER + 0x3848, 4)
    write_i32(uc, OWNER + 0x384c, RING)
    uc.mem_write(OWNER + 0x3f4c, struct.pack("<f", 10))
    uc.mem_write(RING, struct.pack("<16f", *range(16)))
    write_i32(uc, CAR + 0x9f0, OWNER)
    uc.reg_write(UC_X86_REG_ESI, CAR)
    points = (-15, -10.25, -10, -5, 0, 1, 5 - 2**-21, 5, 10)
    for y in points:
        for x in points:
            row = next(lines, "").split(",")
            require(len(row) == 4 and row[0] == "H" and tuple(map(float, row[1:3])) == (x, y),
                    f"missing height sample at {x},{y}")
            uc.mem_write(CAR + 0x6f8, struct.pack("<2d", x, y))
            block(uc, 0x40a5c3, 0x40a5f6)
            require(struct.pack("<d", float(row[3])) == uc.mem_read(STACK_TOP + 0x30, 8),
                    f"height differs at {x},{y}")
    return len(points)**2


def volcanic_launches(uc, lines):
    """Execute the original argument calculation, FUN_0040d190 and spin store."""
    for value in range(256):
        speed = 1.0 + value / 65536
        pitch = 0.125 if value & 1 else 0.0
        uc.mem_write(CAR, bytes(STRIDE))
        uc.reg_write(UC_X86_REG_ESI, CAR)
        uc.reg_write(UC_X86_REG_EDI, value)
        uc.mem_write(CAR+0x730, struct.pack("<dd", speed, speed))
        uc.mem_write(CAR+0x750, struct.pack("<d", 1.0))
        uc.mem_write(CAR+0x780, struct.pack("<d", pitch))
        block(uc, 0x408906, 0x40896a)
        label, byte, vz, spin = next(lines).split()
        require(label == "L" and int(byte) == value and
                struct.pack("<d", float(vz)) == uc.mem_read(CAR+0x748, 8) and
                struct.pack("<f", float(spin)) == uc.mem_read(CAR+0x88c, 4),
                f"volcanic impulse differs for byte {value}")
    return 256


def compare(uc, lines):
    samples = vehicles = debris = impulses = object_steps = 0
    error = 0.0
    results = []
    for theme in (0, 5, 0):
        write_i32(uc, OWNER+0x3f6c, theme)
        report = dict(theme=theme)
        for trial, name in enumerate(("jump", "fall", "nitro", "pitched_jump")):
            peak = (0.0 if trial in (0, 3) else 0.375, 0)
            for indices, expected in vehicle(uc, theme, trial):
                row = next(lines, "").split()
                tick = indices[0]
                require(len(row) == 11 and row[0] == "V" and
                        tuple(map(int, row[1:7])) == (theme, trial, *indices),
                        f"unexpected {name} state at {theme}/{tick}")
                for field, a, b in zip(("z", "vz", "post_z", "post_vz"), expected,
                                       map(float, row[7:]), strict=True):
                    require(abs(a-b) <= LIMIT, f"{theme}/{name}/{tick} {field}: x86 {a} native {b}")
                    error = max(error, abs(a-b))
                peak = max(peak, (expected[0], tick))
                vehicles += 1
                samples += 8
            report[name] = dict(peak=peak, landing=tick, rebound=expected[3])
        peak = (0.0, 0)
        for tick, raw, z in particles(uc):
            row = next(lines, "").split()
            require(len(row) == 12 and row[:3] == ["D", str(theme), str(tick)] and
                    struct.pack("<9f", *map(float, row[3:])) == raw,
                    f"debris differs at {theme}/{tick}")
            peak = max(peak, (z, tick))
            debris += 1
            samples += 9
        report["debris"] = dict(peak=peak, crossing=tick)
        for kind, drag, timer, vector in pads(uc, theme):
            row = next(lines, "").split()
            require(len(row) == 8 and row[:3] == ["P", str(theme), str(kind)] and
                    float(row[3]) == drag and int(row[4]) == timer and
                    struct.pack("<3f", *map(float, row[5:])) == vector,
                    f"pad differs at theme {theme}, kind {kind}, drag {drag}")
            impulses += 1
            samples += 4
        for tick, position, records in objects(uc):
            row = next(lines, "").split()
            require(len(row) == 16 and row[:3] == ["O", str(theme), str(tick)] and
                    struct.pack("<3f", *map(float, row[3:6])) == position,
                    f"shot differs at {theme}/{tick}")
            for offset, record in zip((6, 11), records, strict=True):
                kind, life, *xyz = row[offset:offset+5]
                require(struct.pack("<3f2i", *map(float, xyz), int(kind), int(life)) == record,
                        f"placed object differs at {theme}/{tick}/{kind}")
            object_steps += 1
            samples += 13
        results.append(report)
    heights = heightfield(uc, lines)
    launches = volcanic_launches(uc, lines)
    require(next(lines, None) is None, "trailing native flight data")
    require(results[0] == results[-1], "changed ordinary trajectory after theme 5")
    return dict(schema="mcr.championship-flight.v1", status="PASS", evidence_class="prepared-x86",
                vehicle_updates=vehicles, debris_updates=debris, pad_cases=impulses, object_updates=object_steps,
                height_samples=heights, volcanic_launches=launches,
                fields_checked=samples+heights+2*launches, max_abs=error,
                tolerance=LIMIT, trajectories=results)


def run(native: Path):
    require(digest(EXE) == EXE_SHA256, "unexpected executable")
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    map_image(uc)
    # Pinned CRT initializer at 0x4533ad selects 53-bit precision.
    uc.reg_write(UC_X86_REG_FPCW, 0x27f)
    output = subprocess.check_output([native, "--trace"], text=True, timeout=60)
    return dict(compare(uc, iter(output.splitlines())), native_sha256=digest(native), exe_sha256=EXE_SHA256)


if __name__ == "__main__":
    print(json.dumps(run(Path(sys.argv[1])), indent=2))
