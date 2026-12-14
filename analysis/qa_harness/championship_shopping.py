"""Prepared CPU purchase queues, installed values and restore calls.

The original instructions execute in a mapped copy of the pinned EXE.
Test balances and repeated restores deliberately exercise boundary cases.
"""
from collections import Counter
import json
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_ESP

from .championship_awards import (EXE, EXE_SHA256, OWNER, PARTICIPANT_STRIDE, map_image,
                                  read_i32, read_i32_array, write_i32, x86_thiscall)
from .circuit_records import ACCOUNT, table_equal
from .fun_capture import digest, require


RNG = 0x46f1ec
CAR_FIELDS = (*ACCOUNT[12:], "credits", "installed value", "pending")


def note_draw(uc, _address, _size, draws):
    # FUN_0041c120 tail-jumps to the LCG. Its caller used a near CALL.
    pc = read_i32(uc, uc.reg_read(UC_X86_REG_ESP)) - 5
    draws.append((pc, read_i32(uc, RNG) & 0xffffffff))


def setup(uc, mode, slot, money):
    uc.mem_write(OWNER, bytes(0x4000))
    for offset, value in ((0x3034, mode), (0x3040, money), (0x304c, slot), (0x3050, 1)):
        write_i32(uc, OWNER + offset, value)
    # One shopping CPU, preceded by inactive human rows.
    for i in range(slot):
        write_i32(uc, OWNER + 0x33a0 + PARTICIPANT_STRIDE*i, 1)
    row = OWNER + 0x33a0 + PARTICIPANT_STRIDE*slot
    write_i32(uc, row + 0x10, slot + 1)
    return row


def profile_machine():
    require(digest(EXE) == EXE_SHA256, "unexpected executable")
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    map_image(uc)
    # The on-disk rows lack the randomized words used for affordability.
    # Run the original zero seed and profile initialization before shopping.
    x86_thiscall(uc, 0x452a24, 0, [0])
    x86_thiscall(uc, 0x44eec0, 0, [])
    return uc


def compare(lines):
    uc = profile_machine()
    draws, sites, levels = [], Counter(), Counter()
    uc.hook_add(UC_HOOK_CODE, note_draw, draws, begin=0x44ec20, end=0x44ec20)
    counts = Counter()

    def take(tag):
        parts = next(lines, "").split()
        require(parts and parts[0] == tag, f"expected {tag} in native shopping trace")
        return tuple(map(int, parts[1:]))

    def queue(seed, *, fresh=False):
        draws.clear()
        write_i32(uc, RNG, seed)
        write_i32(uc, RNG+4, 0)
        if fresh:
            x86_thiscall(uc, 0x41bfa0, OWNER, [slot, band, profile, balance, 0])
            require(read_i32(uc, row+8) == profile, f"{label} profile changed")
            if mode == 6:  # Versus constructs and spends before returning a roster.
                x86_thiscall(uc, 0x41bcc0, OWNER, [])
        else:
            x86_thiscall(uc, 0x41b4a0, OWNER, [slot, 0])
            counts["rebuilds"] += 1
        end = read_i32(uc, RNG) & 0xffffffff
        original = []
        for (site, before), (_, after) in zip(draws, draws[1:] + [(0, end)]):
            original.append((site, before, (after >> 16) & 0x7fff, after))
            sites[hex(site)] += 1
        trace = take("D")
        require(len(draws) == read_i32(uc, RNG+4) and trace[:2] == (end, len(draws))
                and len(trace) == 2+4*len(draws), f"{label} purchase RNG count or state")
        table_equal(f"{label} draws", original, [trace[i:i+4] for i in range(2, len(trace), 4)],
                    ("site", "before", "value", "after"))
        return end

    def check(phase):
        car = row + 12
        gross = x86_thiscall(uc, 0x44fce0, 0, [car])
        count = read_i32(uc, OWNER+0x3000+4*slot)
        require(0 <= count <= 128, f"{label} queue size")
        original = (*read_i32_array(uc, car, 17), gross, count)
        trace = take("C")
        table_equal(f"{label} {phase} car", [original], [trace[:19]], CAR_FIELDS)
        raw = uc.mem_read(OWNER + slot*0x600, count*12) if count else b""
        table_equal(f"{label} {phase} queue", struct.iter_unpack("<3i", raw),
                    (trace[i:i+3] for i in range(19, len(trace), 3)), ("kind", "id", "counter"))
        if original[13] > 5:
            levels[f"{original[12]}/{original[13]}"] += 1
        counts.update(snapshots=1, pending_rows=count)

    def shop(award):
        write_i32(uc, row+0x4c, read_i32(uc, row+0x4c) + award)
        x86_thiscall(uc, 0x41bcc0, OWNER, [])
        counts["shops"] += 1
        check(f"award {award}")

    # Each mode has a fixed role. Mode 2 builds the provisional load roster.
    scenarios = [(6, 0), (5, 0)] + [(mode, b) for b in range(8) for mode in (2, 1)]
    for expected_profile in range(64):
        for expected_mode, expected_band in scenarios:
            mode, slot, profile, band, balance, seed = take("N")
            require((mode, profile, band) == (expected_mode, expected_profile, expected_band)
                    and 1 <= slot <= 7, "missing or reordered CPU scenario")
            label = f"mode {mode} profile {profile} band {band}"
            row = setup(uc, mode, slot, balance)
            queue(seed, fresh=True)
            counts["fresh"] += 1
            check("constructed")
            if mode == 2:
                continue
            for expected in (0, 1200, 6000, 250000):
                require(take("S") == (expected,), f"{label} award input")
                shop(expected)
                if mode == 1:
                    seed = queue(seed)
                    check("restored")

    # Explicit installed-level controls start before the queue builder.
    slot = 1
    for rear in range(5):
        for level in range(1, 6):
            require(take("L") == (rear, level), "wrong installed rear control")
            label = f"rear {rear} level {level}"
            row = setup(uc, 1, slot, 250000)
            uc.mem_write(row+12, struct.pack("<17i", 6, 2, 5, 1, 5, 5, 0, 5, 1, 5, -1, 0,
                                             rear, level, 0, 5, 250000))
            seed = queue(10000)
            check("restored")
            shop(0)
            queue(seed)
            check("second restore")
    require(next(lines, None) is None, "extra CPU trace")
    return dict(counts, draws=sum(sites.values()), sites=sites, above_five=levels)


def run(native: Path):
    output = subprocess.check_output([native, "--trace"], text=True, timeout=60)
    return dict(schema="mcr.championship-shopping.v1", status="PASS", evidence_class="prepared-x86",
                exe_sha256=EXE_SHA256, native_sha256=digest(native), **compare(iter(output.splitlines())))


if __name__ == "__main__":
    print(json.dumps(run(Path(sys.argv[1])), indent=2))
