"""Observe eight-car Versus grids past the launch, with every collision pair."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib

from . import versus_capture as vc

END_TICK = 4000
# Use existing render boundaries on both sides of the two observed Hard
# destructions at seed UINT32_MAX. Requesting intermediate renders changes time.
EFFECT_TICKS = (540, 560, 600, 660, 1080, 2980, 3000, 3020, 3040, 3060, 3100)


@dataclass(frozen=True)
class Grid:
    seed: int
    defaults: bool = False
    effects: bool = False
    # MCR-17: profile Car Graphics, 0 Normal, 1 Good (the reference), 2 Excellent.
    car_graphics: int = 1

    def __post_init__(self):
        vc.require(type(self.seed) is int and 0 <= self.seed < 2**32, "expected a uint32 seed")
        vc.require(not (self.defaults and self.effects), "effects requires the Hard grid")
        vc.require(self.car_graphics in (0, 1, 2), "car graphics must be 0, 1 or 2")
        vc.require(self.car_graphics == 1 or self.effects, "car graphics requires effects")

    def seed_profile(self):
        """The synthetic profile; Good keeps the original contract unchanged."""
        if self.car_graphics == 1:
            return vc.SEED
        return dict(vc.SEED, car_graphics=self.car_graphics)

    def run_name(self, repeat=False):
        name = "defaults" if self.defaults else "hard"
        suffix = (("-effects" if self.effects else "") +
                  ("" if self.car_graphics == 1 else f"-cg{self.car_graphics}") +
                  ("-repeat" if repeat else ""))
        return f"cpu-grid-{name}-c0-seed{self.seed}-{END_TICK}{suffix}"

    def build_plan(self, shim_sha256, repeat=False):
        contract, config = vc.plan("cpu-lap", shim_sha256)
        route = contract["route"]
        if self.defaults:
            route[5][2] = 130  # Medium
            del route[6:9]  # leave laps, computer count and budget untouched
            contract.update(laps=4)
        else:
            route[5][2] = 161  # Hard
            del route[7]  # leave the seven-computer default
        config = "\n".join(line for line in config.splitlines() if not line.startswith("KEY=")) + "\n"
        config = config.replace("FUN_ORACLE_SEED=10000", f"FUN_ORACLE_SEED={self.seed}")
        config = config.replace("FUN_COLLISION_TRACE=1", "FUN_COLLISION_TRACE=2")
        version = 2 if self.defaults else 1
        if self.effects:
            version = 3
            config += "SCENE_DUMP=1\n" + "".join(f"CAPTURE={t}\n" for t in EFFECT_TICKS)
            contract.update(effect_ticks=list(EFFECT_TICKS))
        if self.car_graphics != 1:
            contract.update(car_graphics=self.car_graphics, seed_profile=self.seed_profile(),
                            profile_sha256=hashlib.sha256(
                                vc.load_seeded_profile(self.seed_profile())).hexdigest())
        contract.update(schema=f"mcr.versus-late-grid.v{version}",
                        seed=self.seed, difficulty="medium" if self.defaults else "hard", computer_count=7,
                        expected_money=10000 if self.defaults else 11000, independent_repeat=repeat,
                        config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest())
        return contract, config


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repeat", action="store_true")
    parser.add_argument("--seed", type=int, default=25743)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--defaults", action="store_true", help="Medium, four laps, $10000")
    mode.add_argument("--effects", action="store_true", help="Hard with scene checkpoints")
    parser.add_argument("--car-graphics", type=int, choices=(0, 1, 2), default=1,
                        help="profile Car Graphics for an effects capture (MCR-17)")
    args = parser.parse_args()
    grid = Grid(args.seed, args.defaults, args.effects, args.car_graphics)
    vc.capture_observation(vc.DIRECTORY / grid.run_name(args.repeat),
                           *grid.build_plan(vc.digest(vc.SHIM_DLL), args.repeat), timeout=720,
                           profile=vc.load_seeded_profile(grid.seed_profile()))
