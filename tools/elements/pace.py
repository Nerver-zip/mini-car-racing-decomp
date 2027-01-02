#!/usr/bin/env python3
"""How a race feels, measured: the same seven computer drivers on any circuits.

    python3 tools/elements/pace.py 0-34 out/trials/*.course

A number is a league course of the local DAT, a path is a built circuit, named after its id. The
viewer runs without a window, sound or gamepads. For every circuit the table shows how often a
driver slows down by a fifth, how often the road changes its direction, both in a minute, how long
the longest stretch without either lasts, and the mean speed. Where courses of the original are in
the list, a share behind each number says how many of them lie below it.

This describes computer drivers in one race. It finds circuits that are plainer than the original;
it does not say that a circuit is fun.
"""

import argparse
import concurrent.futures
import math
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TICKS = 120  # a second
STEP = TICKS // 10  # one sample is a tenth of a second
WARM_UP = 5 * TICKS  # the launch does not count
COLUMNS = ("slows/min", "turns/min", "longest dull s", "speed")


def quiet_environment():
    """No window, sound or gamepad of this computer."""
    env = {k: v for k, v in os.environ.items()
           if k not in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "SDL_VIDEODRIVER")}
    env.update(SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy", SDL_AUDIODRIVER="dummy",
               SDL_JOYSTICK_HIDAPI="0", SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0x1209/0x4d43",
               PULSE_SERVER="/nonexistent", PIPEWIRE_REMOTE="/nonexistent",
               MCR_QA_VERSUS_LOG="1", MCR_QA_VERSUS_COMMANDS="1",
               MCR_QA_RENDER_ONLY_CAPTURE_TICKS="1")
    return env


def positions(lines):
    """Every tenth of a second of each driver: place, and whether the car is on the track."""
    cars = {}
    for line in lines:
        word = line.split()
        if len(word) < 11 or word[0] != "versus_command":
            continue
        tick = int(word[1])
        if tick <= WARM_UP or tick % STEP:
            continue
        x, y = (struct.unpack("<d", int(bits).to_bytes(8, "little"))[0] for bits in word[9:11])
        cars.setdefault(int(word[2]), []).append((x, y, int(word[8]) > 0))
    return cars


def rhythm(track):
    """The columns of the table for one driver, or None for one who did not drive."""
    speed, heading, last = [], [], None
    for (x0, y0, on0), (x1, y1, on1) in zip(track, track[1:]):
        v = math.hypot(x1 - x0, y1 - y0) * 10
        if not (on0 and on1) or v > 20:  # wrecked, or set back to the road
            v = None
        angle = math.atan2(y1 - y0, x1 - x0)
        turn = 0.0
        if v and v > .3 and last is not None:
            turn = math.remainder(angle - last, math.tau) * 10
        last = angle if v and v > .3 else None
        speed.append(v)
        heading.append(turn)
    driven = [v for v in speed if v is not None]
    if len(driven) < 200:
        return None
    seconds = len(heading) / 10
    smooth = [sum(heading[max(0, i - 2):i + 2]) / 4 for i in range(len(heading))]
    sides = [1 if w > 0 else -1 for w in smooth if abs(w) > .35]
    turns = sum(a != b for a, b in zip(sides, sides[1:]))
    slows, high, low, braking = 0, 0.0, 0.0, False
    for v in driven:
        if braking:
            low = min(low, v)
            if v > 1.15 * low:
                braking, high = False, v
        else:
            high = max(high, v)
            if v < .8 * high:
                braking, low = True, v
                slows += 1
    dull = longest = 0
    for i, w in enumerate(smooth[1:], 1):
        change = abs((speed[i] or 0) - (speed[i - 1] or 0)) * 10
        dull = dull + 1 if abs(w) < .25 and change < 1.2 else 0
        longest = max(longest, dull)
    return (slows / seconds * 60, turns / seconds * 60, longest / 10, sum(driven) / len(driven))


def measure(circuit, options):
    end = int(options.seconds * TICKS)
    if circuit.isdigit():
        where = ["--course", circuit]
    else:
        path = Path(circuit)
        where = ["--track-id", path.stem, "--course-file", str(path)]
    with tempfile.TemporaryDirectory() as folder:
        # The viewer needs one picture to take, or it would draw them all.
        command = [options.viewer, "--dat", options.dat, "--exe", options.exe, "--size", "640",
                   "480", "--drive", "--no-audio", *where, "--model", "7", "--laps", "4",
                   "--versus-cpu", "7", "--versus-seed", str(options.seed), "--drive-capture-at",
                   str(end - 4), f"{folder}/end.ppm", "--review-stop-ticks", str(end)]
        run = subprocess.run(command, env=quiet_environment(), text=True, capture_output=True,
                             timeout=900, check=False)
    if run.returncode:
        sys.exit(f"{circuit}: the viewer stopped with {run.returncode}\n{run.stderr[-600:]}")
    drivers = [r for r in map(rhythm, positions(run.stdout.splitlines()).values()) if r]
    if not drivers:
        sys.exit(f"{circuit}: no computer driver moved")
    return tuple(sum(column) / len(drivers) for column in zip(*drivers))


def expand(names):
    for name in names:
        first, dash, last = name.partition("-")
        if dash and first.isdigit() and last.isdigit():
            yield from map(str, range(int(first), int(last) + 1))
        else:
            yield name


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("circuits", nargs="+")
    parser.add_argument("--viewer", default="build/release/mcr_race_viewer")
    parser.add_argument("--dat", default="extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--exe", default="original/asphalt-duell/AsphaltDuell.exe")
    parser.add_argument("--seconds", type=float, default=75)
    parser.add_argument("--seed", type=int, default=28)
    parser.add_argument("--jobs", type=int, default=4)
    options = parser.parse_args()
    names = list(expand(options.circuits))
    with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
        found = dict(zip(names, pool.map(lambda name: measure(name, options), names)))
    league = [row for name, row in found.items() if name.isdigit()]
    print(f"{'':14}" + "".join(f"{c:>20}" for c in COLUMNS))
    for name, row in found.items():
        cells = []
        for k, value in enumerate(row):
            below = sum(r[k] < value for r in league) / len(league) if league else 0
            cells.append(f"{value:.2f}" + (f" ({below:4.0%})" if league else ""))
        print(f"{name if name.isdigit() else Path(name).stem:14}"
              + "".join(f"{cell:>20}" for cell in cells))


if __name__ == "__main__":
    main()
