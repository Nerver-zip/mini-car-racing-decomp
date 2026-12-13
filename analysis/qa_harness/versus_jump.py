"""Observe an unassisted Hard CPU using Jumpjets on course 9."""
from __future__ import annotations

import argparse
import hashlib

from . import versus_capture as vc

COURSE = 9
SEED = 18
END = 4000
RUN_NAME = "cpu-jump-hard-c9-seed18-4000"


def build_plan(shim, repeat=False):
    contract, config = vc.plan("cpu-lap", shim)
    route = contract["route"]
    route[5][2] = 161  # Hard
    route[8][1] = vc.CASES["cpu-gear"][1]  # $162000
    ok = route.pop()
    # A single-stage arrow clamps at the end of the current league.
    route.append([144, 580, 239])  # B1
    route.extend([[146 + 2*i, 530, 239] for i in range(4)])  # B5
    route.append([156, *ok[1:]])
    config = "\n".join(line for line in config.splitlines() if not line.startswith("KEY=")) + "\n"
    config = config.replace("FUN_ORACLE_SEED=10000", f"FUN_ORACLE_SEED={SEED}")
    config += f"FUN_TRACE=1\nFUN_REAR_TRACE=1\nFUN_REAR_TRACE_END={END}\n"
    contract.update(schema="mcr.versus-jump.v1", course=COURSE, seed=SEED, difficulty="hard",
                    computer_count=1, expected_money=162000, independent_repeat=repeat,
                    config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest())
    return contract, config


def verify_jumps(decisions, frames):
    """Check both natural eight-tick button holds and the two rising edges."""
    held = [d for d in decisions if d.command.buttons & 8]
    vc.require([(d.tick, d.refresh, d.command.clear_contact) for d in held] ==
               [(t, t % 4 == 0, t % 4 == 0) for first in (1024, 1680) for t in range(first, first+8)],
               "missing or extra Jumpjet hold, refresh or contact consumption")
    spent = [(i-2, frames[i-1].car(1, 0x978), f.car(1, 0x978))
             for i, f in enumerate(frames) if i and f.car(1, 0x978) < frames[i-1].car(1, 0x978)]
    vc.require(spent == [(1024, 5, 4), (1680, 4, 3)] and
               all(frames[t+2].car(1, 0x748, "d") > 0 for t, _, _ in spent),
               "incorrect Jumpjet consumption or vertical impulse")
    return [t for t, _, _ in spent]


def load(directory):
    repeat = directory.name.endswith("-repeat")
    vc.require(directory == vc.DIRECTORY / (RUN_NAME + ("-repeat" if repeat else "")),
               "wrong jump observation directory")
    m, io = vc.validate_observation("jump", directory, lambda _, shim: build_plan(shim, repeat),
                                    (*vc.CHANNELS, "controller.bin", "fun_rear_objects.bin"))
    result = vc.decode_race(m, io, END, (), course=COURSE, seed=SEED, controller=True)
    verify_jumps(result[2], result[1])
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repeat", action="store_true")
    args = parser.parse_args()
    vc.capture_observation(vc.DIRECTORY / (RUN_NAME + ("-repeat" if args.repeat else "")),
                           *build_plan(vc.digest(vc.SHIM_DLL), args.repeat), timeout=570)
