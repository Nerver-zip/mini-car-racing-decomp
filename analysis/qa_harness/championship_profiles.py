"""Prepared x86 comparison of all controller profiles at each difficulty."""
import json
from pathlib import Path
import struct
import subprocess
import sys

from .circuit_launch import PARAMETERS, profile_words
from .fun_capture import digest, require


def initialized_profiles():
    from unicorn.x86_const import UC_X86_REG_FPCW
    from .championship_awards import RACE_STATE, STRIDE, read_i32, write_i32, x86_thiscall
    from .championship_shopping import profile_machine

    uc = profile_machine()
    uc.reg_write(UC_X86_REG_FPCW, 0x37f)
    slot = 3
    cars = RACE_STATE + 0x234b8
    car = cars + STRIDE * slot
    controller = RACE_STATE + 0x2b0cc + 0x23c * slot
    # Hold the car constant. No front equipment and an empty route table.
    for offset in (0x910, 0x928, 0x940):
        write_i32(uc, car + offset, -1)
    for offset in (0x86c, 0x7d8):
        uc.mem_write(car + offset, struct.pack("<f", 1.0))
    for level in range(3):
        for profile in range(64):
            uc.mem_write(controller, bytes(0x23c))
            # Arguments at 0x421fe6..0x421ff7 and 0x42006f..0x420088.
            x86_thiscall(uc, 0x403490, controller, [cars, slot, 8, 30, profile, level])
            bindings = tuple(read_i32(uc, controller + offset) for offset in
                             (0x150, 0x21c, 0x224, 0x228))
            require(bindings == (car, level, slot, profile), "incorrect CPU initialization fixture")
            x86_thiscall(uc, 0x403530, controller, [RACE_STATE + 0x44c0, RACE_STATE + 0x2dd4c, 0])
            yield level, profile, tuple(read_i32(uc, controller + off) & 0xffffffff
                                        for off in PARAMETERS)


def compare(rows, lines):
    count = 0
    for (level, profile, expected), line in zip(rows, lines, strict=True):
        require((level, profile) == divmod(count, 64), "unexpected CPU profile order")
        actual = profile_words(line, profile)
        for offset, a, b in zip(PARAMETERS, expected, actual, strict=True):
            if a != b:
                return dict(status="DIVERGED", first_divergence=dict(
                    level=level, profile=profile, offset=hex(offset), original=a, native=b))
        count += 1
    require(count == 3 * 64, "incomplete CPU profile matrix")
    return dict(status="PASS", levels=3, profiles=64, words=count * len(PARAMETERS))


def run(native: Path):
    from .championship_awards import EXE_SHA256

    output = subprocess.check_output([native, "--profile-parameters"], text=True, timeout=30)
    return dict(schema="mcr.championship-profiles.v1", evidence_class="prepared-x86",
                exe_sha256=EXE_SHA256, native_sha256=digest(native),
                **compare(initialized_profiles(), output.splitlines()))


if __name__ == "__main__":
    report = run(Path(sys.argv[1]))
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report["status"] == "PASS" else 1)
