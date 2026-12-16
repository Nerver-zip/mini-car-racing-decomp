"""Two original Fun keyboards. No state injection, clock edits or memory access."""

from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
import os
from pathlib import Path
import struct
import threading

from .lan_objectives import course_graph, Driver
from .lan_pilot import floating
from .lan_ticks import ROW, rows, FUN

ROOT = Path(__file__).resolve().parents[2]


def word(value):
    return struct.unpack("<f", struct.pack("<I", value))[0]


def pilot(out, route, stop):
    resource = 266 if out.name == "mcr03" else 280
    config = dict(arena=route, graph=str(out.parent / "course.txt"))
    controller = None
    last, held = 0, 0
    with (out / "pad.bin").open("r+b", buffering=0) as pad, \
            (out / "lan.bin").open("rb", buffering=0) as trace, \
            (out / "goals.bin").open("rb", buffering=0) as goals, \
            (out / "pilot.jsonl").open("w", buffering=1) as log:
        while not stop.wait(.004):
            size = os.fstat(trace.fileno()).st_size
            if size == last or size < 4+ROW.size or (size-4) % ROW.size:
                continue
            index = (size-4)//ROW.size-1
            car_data = os.pread(trace.fileno(), ROW.size, size-ROW.size)
            frame = next(rows(b"LNP3" + car_data))
            # The LNF2 record is written before this tick's LNP3 row.
            goal = FUN.unpack(os.pread(goals.fileno(), FUN.size, 4+FUN.size*index))
            last = size
            if (frame["round"], frame["tick"]) != goal[:2] or frame["round"] != 1:
                raise RuntimeError("wrong round or unsynchronized objective trace")
            if controller is None:
                resources = [car["resource"] for car in frame["cars"]]
                if sorted(resources) != [266, 280] or frame["mode"] != 2 or frame["course"] != 41:
                    raise RuntimeError("unexpected Fun participants or world")
                config["leader"] = resources.index(266)
                controller = Driver(config, resources.index(resource), 408)
            car = frame["cars"][controller.row]
            pos = tuple(floating(car[name]) for name in ("x", "y"))
            owner = 255 if goal[6] == 0xffffffff else goal[6]
            flag = (word(goal[7]), word(goal[8])) if owner == 255 and route != "death" else None
            mask = controller.next(frame["tick"], pos, floating(car["yaw"]), owner, flag)
            # The original observer accepts the pre-existing QA_KEY_FRONT1
            # keyboard bit (64), independent of native game command bit 16.
            key = (mask & 15) | (64 if mask & 16 else 0)
            if key != held:
                if os.pwrite(pad.fileno(), bytes([key]), 0) != 1:
                    raise IOError("short keyboard write")
                held = key
                print(json.dumps(dict(tick=frame["tick"], row=controller.row, waypoint=controller.index,
                                      mask=key)), file=log)
        if controller is None:
            raise RuntimeError("no arena updates")


@contextmanager
def drive(run, route):
    if route != "death":
        tool = ROOT / "build/core/mcr_course_graph"
        course_graph(ROOT / "extracted/asphalt-duell/datfile.dat", tool, run / "course.txt")
    stop = threading.Event()
    files = [run / peer / "pad.bin" for peer in ("mcr03", "guest")]
    for pad in files:
        pad.write_bytes(bytes([0]))
    with ThreadPoolExecutor(max_workers=2) as pool:
        tasks = [pool.submit(pilot, pad.parent, route, stop) for pad in files]
        try:
            yield
        finally:
            stop.set()
            for pad in files:
                pad.unlink(missing_ok=True)
        for task in tasks:
            task.result()
