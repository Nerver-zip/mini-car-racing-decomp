"""Isolated Keep run, natural score finish, results and a second grid in the same process."""
from __future__ import annotations

import argparse
import hashlib

from . import fun_capture as fc
from .versus_capture import DIRECTORY, SEED, SHIM_DLL, capture_observation, load_seeded_profile

SCHEMA = "mcr.keep.v1"
CLOCK = 10079
INPUTS = ((500, 520, 5), (520, 600, 1))
FIRST_END = 3506
SECOND_END = 1100
CHANNELS = ("fun_oracle.bin", "fun_oracle_rng.bin", "fun_rng_calls.bin",
            "fun_state.bin", "fun_rear_objects.bin", "telemetry.bin")


def plan(name, shim):
    fc.require(name == "keep", "unknown Keep scenario")
    # One local driver. The point slider at 1 corresponds to 10 stored
    # points in Keep. Leave the car parked after the approach. Use the
    # original Race results and Overall rating buttons to re-enter world 41.
    route = [[35, 320, 240], [80, 80, 154], [93, 80, 398], [101, 531, 411], [107, 444, 449],
             [113, 430, 212], [119, 320, 156], [125, 199, 193], [131, 245, 299],
             [139, 439, 432], [147, 55, 440], [155, 443, 449],
             [305, 320, 389], [314, 320, 389], [323, 443, 449]]
    config = f"""MODE=batch
ALLOW_FALSE_START=1
CAPTURE_EVERY=0
RENDER_STRIDE=1000000000
MAX_SIM_TICKS=4001
MAX_TOTAL_STEPS=4001
EXIT_ON_DONE=1
FUN_TRACE=1
FUN_ORACLE_END=4000
FUN_SECOND_END={SECOND_END}
FUN_ORACLE_SEED={CLOCK}
FUN_RNG_TRACE=1
FUN_COSMETIC_RNG_FULL=1
FUN_REAR_TRACE=1
FUN_REAR_TRACE_END=4000
"""
    config += "".join(f"KEY={start}:{stop}:0x{mask:02x}\n" for start, stop, mask in INPUTS)
    contract = dict(schema=SCHEMA, route=route, seed_profile=SEED, seed=CLOCK,
                    exe_sha256=fc.EXE_SHA, dat_sha256=fc.DAT_SHA, shim_sha256=shim,
                    config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest(),
                    profile_sha256=hashlib.sha256(load_seeded_profile(SEED)).hexdigest())
    return contract, config


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--second", action="store_true", help="record an independent process for repeat checks")
    args = parser.parse_args()
    out = DIRECTORY / ("keep-b" if args.second else "keep-a")
    capture_observation(out, *plan("keep", fc.digest(SHIM_DLL)))


if __name__ == "__main__":
    main()
