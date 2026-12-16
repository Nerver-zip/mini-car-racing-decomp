"""Drive A1 with keyboard input only. Read each peer's own observations.

The path comes from a successful native solo run. It is local data. The
controller can only hold keys. Neither car state nor game time can be set.
"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import threading

from .lan_ticks import ROW, rows

ROOT = Path(__file__).resolve().parents[2]


def a1_reference(laps=1):
    route = (["--sample-direction", "3200"] if laps == 1 else
             ["--laps", str(laps), "--sample-direction", "36000", "--max-ticks", "42000"])
    result = subprocess.run(
        [str(ROOT / "build/core/mcr_versus_tracks"),
         str(ROOT / "extracted/asphalt-duell/datfile.dat"),
         "--computers", "0", "--course", "0", *route],
        text=True, capture_output=True, check=True, timeout=90)
    path = []
    for line in result.stderr.splitlines():
        if not line.startswith("course="):
            continue
        fields = dict(part.split("=") for part in line.split())
        x, y, _ = map(float, fields["xyz"].split(","))
        if not path or math.dist((x, y), path[-1]) >= .045:
            path.append((x, y))
        if int(fields["lap"]) == laps:
            return path + [(x, y + i * .05) for i in range(1, 30)]
    raise ValueError("native solo pilot failed to complete A1")


def floating(bits):
    return struct.unpack("<d", struct.pack("<Q", bits))[0]


class Pilot:
    def __init__(self, path, guest):
        self.path = path
        self.guest = guest
        self.index = 0
        self.row = None

    def steer(self, frame):
        # Staggered starts distinguish input ownership even if admission
        # order changed between runs. Guest waits for host motion.
        if frame["tick"] < 408:
            return 0
        if self.row is None:
            active = [i for i, c in enumerate(frame["cars"]) if c["throttle"]]
            if not active:
                return int(not self.guest)
            if len(active) != 1 or len(frame["cars"]) != 2:
                raise ValueError("cannot resolve seat from first throttle")
            self.row = active[0] ^ int(self.guest)
        if self.guest and frame["tick"] < 576:
            return 0
        car = frame["cars"][self.row]
        pos = tuple(floating(car[key]) for key in ("x", "y"))
        yaw = floating(car["yaw"])
        self.index = min(range(self.index, min(self.index + 16, len(self.path))),
                         key=lambda i: math.dist(pos, self.path[i]))
        goal = self.path[min(self.index + 13, len(self.path)-1)]
        relative = math.atan2(goal[1] - pos[1], goal[0] - pos[0]) - yaw
        turn = math.remainder(relative, math.tau)
        return 1 | (4 if turn > .115 else 8 if turn < -.115 else 0)


def drive_peer(out, path, stop):
    pilot = Pilot(path, out.name == "guest")
    last, held = None, 0
    with (out / "pad.bin").open("r+b", buffering=0) as pad, \
            (out / "lan.bin").open("rb", buffering=0) as trace, \
            (out / "pilot.jsonl").open("w", buffering=1) as log:
        while not stop.wait(.005):
            size = os.fstat(trace.fileno()).st_size
            if size == last or size < 4 + ROW.size or (size - 4) % ROW.size:
                continue
            last = size
            data = os.pread(trace.fileno(), ROW.size, size - ROW.size)
            frame = next(rows(b"LNP3" + data))
            if frame["round"] != 1 or frame["course"] != 0:
                raise ValueError("pilot requires the first race on A1")
            mask = pilot.steer(frame)
            if mask != held:
                if os.pwrite(pad.fileno(), bytes([mask]), 0) != 1:
                    raise IOError("short keyboard write")
                held = mask
                print(json.dumps(dict(tick=frame["tick"], row=pilot.row, waypoint=pilot.index,
                                      mask=mask)), file=log)
        if pilot.row is None or pilot.index < len(path)-60:
            raise RuntimeError(f"{out.name} stopped at {pilot.index}/{len(path)} waypoints")


@contextmanager
def drive(run):
    path, stop = a1_reference(), threading.Event()
    files = [run / name / "pad.bin" for name in ("mcr03", "guest")]
    for pad in files:
        pad.write_bytes(bytes([0]))
    with ThreadPoolExecutor(max_workers=2) as pool:
        pilots = [pool.submit(drive_peer, pad.parent, path, stop) for pad in files]
        try:
            yield
        finally:
            stop.set()
            for pad in files:
                pad.unlink(missing_ok=True)
        for pilot in pilots:
            pilot.result()
