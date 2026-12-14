"""Prepared eight-row money contention against the pinned world update.

One linked definition-5 object and a full sound queue. Optionally replay
two recorded sets of car poses, varying only which rows are eligible.
The original runs the contact test, event dispatch and lifetime pass.
No race scheduler, AI, human input or sound playback is simulated here.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_FPCW

from .championship_awards import (EXE, EXE_SHA256, OWNER, RACE_STATE, STRIDE,
                                  map_image, read_i32, write_i32, x86_thiscall)
from .fun_capture import require

NODE = OWNER + 0x8000
HEADS = OWNER + 0x57d8
SOUND = OWNER + 0x10000
CARS = tuple(RACE_STATE + STRIDE*i for i in range(8))


def world(cues):
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    map_image(uc)
    uc.reg_write(UC_X86_REG_FPCW, 0x37f)
    write_i32(uc, OWNER+0x57b4, len(CARS))
    uc.mem_write(OWNER+0x57b8, struct.pack("<ff", 5.0, 0.25))
    write_i32(uc, OWNER+0x57c8, RACE_STATE)
    write_i32(uc, OWNER+0x57d0, SOUND)
    # Capture the request, then let the original queue-full return run.
    write_i32(uc, SOUND+0x3c, 100)

    def request(cpu, address, size, context):
        cues.append(read_i32(cpu, cpu.reg_read(UC_X86_REG_ESP)+4))

    uc.hook_add(UC_HOOK_CODE, request, begin=0x443e10, end=0x443e10)
    definition = OWNER+5*32
    write_i32(uc, definition, 20)
    uc.mem_write(definition+0x10, struct.pack("<f", 0.04))
    write_i32(uc, definition+0x18, 418)
    for i, car in enumerate(CARS):
        uc.mem_write(car+0x758, struct.pack("<d", 1.0))
        uc.mem_write(car+0x7a0, struct.pack("<f", 1.0))
        uc.mem_write(car+0x7e0, struct.pack("<ff", 0.1, 1.0))
        write_i32(uc, car+0xaa4, i)
        write_i32(uc, car+0xaec, -1)
        write_i32(uc, car+0x8b8, 120)
    return uc


def reference(uc, cues, active, height, *, xy=(0, 0)):
    cues.clear()
    x, = struct.unpack("<f", struct.pack("<I", xy[0]))
    bucket = int((x + 5.0) * 64 / 10.0)
    require(0 <= bucket < 64, "pickup outside the prepared world")
    head_address = HEADS + bucket * 4
    write_i32(uc, head_address, NODE)
    uc.mem_write(NODE, struct.pack("<8I", *xy, height, 5, 100, 255, 0, 0))
    for i, car in enumerate(CARS):
        uc.mem_write(car+0x795, bytes([(active >> i) & 1]))
        for offset in (0x980, 0x9a4, 0x9c8):
            write_i32(uc, car+offset, -1 if offset == 0x9c8 else 0)
    x86_thiscall(uc, 0x40f900, OWNER, [])
    head, timer = read_i32(uc, head_address), read_i32(uc, NODE+0x10)
    fields = [read_i32(uc, car+offset) for car in CARS for offset in (0x980, 0x9a4, 0x9c8)]
    hits = sum(fields[::3])
    require((head, timer, hits, cues) in ((NODE, 99, 0, []), (0, -2, 1, [418])),
            f"inconsistent original release for mask {active} at height {height:#x}")
    return [int(head != 0), hits, *fields]


def recorded_geometry(native, io):
    """Prepared counterfactuals from the first race's post-update samples."""
    from . import circuit_records as records, fun_capture as fc
    raw = (io / "circuit_ledger.bin").read_bytes()
    keys = [list(records.HEADER.unpack_from(raw, t * records.STRIDE)[8:11]) for t in range(481)]
    with (io / "fun_oracle.bin").open("rb") as stream:
        spec = dict(end=480, world=0, roster=range(8))
        frames = list(fc.race_frames(stream, spec, keys, mode=0))[-2:]
    slots = [row for row in records.PICKUP.iter_unpack((io / "circuit_pickups.bin").read_bytes())
             if row[0] == 1 and row[2] == 0 and row[1] <= 480]
    require(len(slots) == 2 and slots[0][1:4] == (0, 0, 5) and slots[1][1:4] == (480, 0, 0),
            "expected a persistent money object through tick 479")
    x, y, z = slots[0][-3:]
    xy = struct.unpack("<ff", struct.pack("<II", x, y))
    # Position, forward, cached up vector, bounds, radius/aspect, four
    # broad-phase corners. Do not transplant pointers or account fields.
    spans = ((0x6f8, "3d"), (0x750, "2d"), (0x798, "3f"), (0x7d0, "4f"),
             (0x7e0, "2f"), (0x8c4, "12f"))
    winners = {}
    for frame in frames:
        cues = []
        uc = world(cues)
        values = []
        for i, car in enumerate(CARS):
            require(frame.car(i, 0x795, "B") == 1, "expected eight active participants")
            for offset, shape in spans:
                start = offset - fc.CAR_START
                fmt = struct.Struct("<" + shape)
                block = frame.cars[i][start:start + fmt.size]
                uc.mem_write(car + offset, block)
                if offset not in (0x7d0, 0x8c4):
                    values.extend(fmt.unpack(block))
        masks = [0, *(1 << i for i in range(8)), 3, 252, 253, 254, 255]
        script = "".join(" ".join(map(str, (mask, z, *xy, *values))) + "\n" for mask in masks)
        rows = subprocess.check_output([native, "--geometry"], input=script, text=True, timeout=60)
        results = {}
        for mask, row in zip(masks, rows.splitlines(), strict=True):
            expected = reference(uc, cues, mask, z, xy=(x, y))
            require(list(map(int, row.split())) == expected,
                    f"contact differs at tick {frame.tick}, active mask {mask:#04x}")
            results[mask] = next((i for i, count in enumerate(expected[2::3]) if count), -1)
        eligible = [i for i in range(8) if results[1 << i] == i]
        require(eligible == ([] if frame.tick == 479 else [0, 1]), "different contact geometry")
        for mask in masks:
            winner = next((i for i in eligible if mask & (1 << i)), -1)
            require(results[mask] == winner, f"unexpected priority at tick {frame.tick}, mask {mask}")
        winners[frame.tick] = results
    return winners


def check_contention(root, native, dat):
    """Keep the paired race and the prepared pose probes distinct in reports."""
    from . import championship_ledger as ledger
    require(sha256(EXE.read_bytes()).hexdigest() == EXE_SHA256, "unexpected executable")
    pair = ledger.compare_pair(root, native.with_name("mcr_versus_tracks"), dat, ledger.CONTENTION)
    require(pair["status"] == "PASS", "unverified race pair")
    results = recorded_geometry(native, root / "qa-io")
    pair["counterfactuals"] = dict(schema="mcr.championship-pickup.v1",
                                   evidence_class="prepared", checkpoint="0x40f900",
                                   vectors=sum(map(len, results.values())), winners=results,
                                   exe_sha256=EXE_SHA256,
                                   native_sha256=sha256(native.read_bytes()).hexdigest())
    return pair


def run(native: Path):
    require(sha256(EXE.read_bytes()).hexdigest() == EXE_SHA256, "unexpected executable")
    cues = []
    uc = world(cues)
    limit, = struct.unpack("<I", struct.pack("<f", 0.02))
    cases = [(mask, 0) for mask in range(256)]
    cases.extend((255, sign | (limit + delta)) for sign in (0, 1 << 31) for delta in (-1, 0, 1))
    script = "".join(f"{mask} {height}\n" for mask, height in cases)
    rows = subprocess.check_output([native, "--stream"], input=script, text=True, timeout=60)
    winners = []
    for (mask, height), row in zip(cases, rows.splitlines(), strict=True):
        expected = reference(uc, cues, mask, height)
        actual = list(map(int, row.split()))
        require(expected == actual, f"mask {mask} height {height:#x} original {expected} native {actual}")
        winners.append(next((i for i, v in enumerate(expected[2::3]) if v), -1))
    return dict(status="PASS", schema="mcr.championship-pickup.v1", evidence_class="prepared",
                vectors=len(cases), winners=winners, checkpoint="0x40f900",
                exe_sha256=EXE_SHA256, native_sha256=sha256(native.read_bytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", type=Path)
    parser.add_argument("--contention", action="store_true",
                        help="verify the seed 10041 pair and replay its recorded geometry")
    args = parser.parse_args()
    native = args.native.resolve()
    if args.contention:
        from . import championship_ledger as ledger
        root = ledger.capture.DIRECTORY / ledger.CONTENTION
        report = check_contention(root, native, ledger.DEFAULT_DAT)
    else:
        report = run(native)
    print(json.dumps(report))
