"""Exact setup RNG check for natural Versus observations."""
from itertools import zip_longest

from . import fun_capture as fc


def compare_setup(root, lines, seed=10000):
    draws = [r for r, _ in fc.rng_rows((root / "qa-io/fun_oracle_rng.bin").read_bytes())
             if r[3] != 2]
    fc.require(all(r[1] == 0 for r in draws), "unexpected post-setup gameplay RNG draw")
    fc.require(draws and draws[0][3:5] == (0, 0x4191a7) and draws[0][-1] == seed
               and all(r[3] == 1 for r in draws[1:]), "invalid Versus setup seed")
    expected = [(r[4], r[5], r[8], r[7]) for r in draws[1:]]
    fc.require(expected and all(line.startswith("I,") for line in lines), "missing setup draws")
    native = [tuple(map(int, line.split(",")[1:])) for line in lines]
    first = next((dict(draw=i, original=a, native=b)
                  for i, (a, b) in enumerate(zip_longest(expected, native), 1) if a != b), None)
    return dict(status="PASS" if first is None else "DIVERGED", first_divergence=first,
                draws=len(expected), native_draws=len(native), final_state=draws[-1][7])
