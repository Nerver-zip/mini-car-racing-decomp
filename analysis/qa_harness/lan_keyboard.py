"""Steer through XTEST on a checked private display. Observe this worker's journal only."""

import ctypes
from ctypes import c_char_p, c_int, c_uint, c_ulong, c_void_p
import ctypes.util
import json
import math
import threading

from . import championship_smoke as ui
from .lan_pilot import floating

KEYS = (("Up", "Down", "Left", "Right", "1", "2", "3", "4", "5"),
        ("w", "s", "a", "d", "q", "e", "r", "z", "c"),
        ("i", "k", "j", "l", "u", "o", "p", "semicolon", "m"),
        ("t", "g", "f", "h", "y", "n", "b", "v", "x"))


class Keyboard:
    def __init__(self, xid):
        ui.private_display()
        self.connection = ui.X11Windows()
        self.xid = xid
        self.held = set()
        x11 = self.connection.x11
        x11.XGetInputFocus.argtypes = [c_void_p, ctypes.POINTER(c_ulong), ctypes.POINTER(c_int)]
        x11.XStringToKeysym.argtypes = [c_char_p]
        x11.XStringToKeysym.restype = c_ulong
        x11.XKeysymToKeycode.argtypes = [c_void_p, c_ulong]
        self.xtest = ctypes.CDLL(ctypes.util.find_library("Xtst"))
        self.xtest.XTestFakeKeyEvent.argtypes = [c_void_p, c_uint, c_int, c_ulong]

    def hold(self, names):
        display, x11 = self.connection.display, self.connection.x11
        focused, revert = c_ulong(), c_int()
        x11.XGetInputFocus(display, ctypes.byref(focused), ctypes.byref(revert))
        if focused.value != self.xid or self.connection.mapped_root_children() != [self.xid]:
            raise RuntimeError("private game lost keyboard focus")
        for name in sorted(self.held ^ names):
            code = x11.XKeysymToKeycode(display, x11.XStringToKeysym(name.encode("ascii")))
            if not code or not self.xtest.XTestFakeKeyEvent(display, code, int(name in names), 0):
                raise RuntimeError(f"XTEST rejected {name}")
        x11.XFlush(display)
        self.held = names

    def close(self):
        try:
            if self.held:
                self.hold(set())
        finally:
            self.connection.close()


class Control:
    def __init__(self, path, participant, delay):
        self.path = path
        self.row = participant
        self.delay = delay
        self.index = 0

    def command(self, tick, fields):
        if tick < self.delay:
            return 0
        pos = tuple(floating(int(v)) for v in fields[3:5])
        yaw = floating(int(fields[7]))
        distance = lambda i: math.dist(pos, self.path[i])
        self.index = min(range(self.index, min(self.index + 16, len(self.path))), key=distance)
        goal = self.path[min(self.index + 13, len(self.path)-1)]
        angle = math.remainder(math.atan2(goal[1]-pos[1], goal[0]-pos[0])-yaw, math.tau)
        return 1 | (4 if angle > .115 else 8 if angle < -.115 else 0)


class Pilot:
    """A controller per seat. The only output to the game is a local key event."""
    def __init__(self, out, xid, number):
        self.out = out
        self.xid = xid
        self.number = number
        self.failed = None
        self.stop = threading.Event()
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def drive(self, keyboard):
        path = json.loads((self.out / "path.json").read_text())
        source = self.out / "race"
        while not source.is_file():
            if self.stop.wait(.01):
                return
        arena = isinstance(path, dict) and "arena" in path
        if arena:
            from .lan_objectives import Driver, objective
        carrier, flag = 255, None
        controls = {}
        pending = b""
        with source.open("rb") as journal, (self.out / "pilot.log").open("a", buffering=1) as log:
            while not self.stop.wait(.004):
                raw = journal.read()
                if not raw:
                    continue
                lines = (pending + raw).split(b"\n")
                pending = lines.pop()
                for line in lines:
                    f = line.split()
                    if f[0] in (b"MCRJ1", b"MCRJ2", b"MCRJ3") and int(f[1]) == self.number:
                        for seat, row in enumerate(map(int, f[7:])):
                            if row != 255:
                                if arena:
                                    controls[row] = (seat, Driver(path, row, 408+24*seat))
                                    continue
                                # Launch the nonzero row first. Each driver follows
                                # the road using its own yaw and offset from the line.
                                # The first model can catch the second in
                                # under 180 ticks. Separate them enough for
                                # the nonzero row to take pole on the rematch.
                                delay = 408 if row == 1 else 828 + 120*row
                                controls[row] = (seat, Control(path, row, delay))
                    if not controls:
                        continue
                    if f[0] == b"U" and arena:
                        carrier, flag = objective(f)
                    if f[0] == b"F":
                        return
                    if f[0] == b"C" and int(f[2]) in controls:
                        tick, row = int(f[1]), int(f[2])
                        seat, driver = controls[row]
                        if arena:
                            if tick % 4 != 3:
                                continue
                            pos = tuple(floating(int(v)) for v in f[3:5])
                            mask = driver.next(tick, pos, floating(int(f[7])), carrier, flag)
                        else:
                            mask = driver.command(tick, f)
                        names = (keyboard.held - set(KEYS[seat])) | {
                            key for bit, key in enumerate(KEYS[seat]) if mask & (1 << bit)}
                        if names != keyboard.held:
                            keyboard.hold(names)
                            print(self.number, tick, row, driver.index, mask, file=log)

    def run(self):
        try:
            keyboard = Keyboard(self.xid)
            try:
                self.drive(keyboard)
            finally:
                keyboard.close()
        except BaseException as error:
            self.failed = error

    def close(self):
        self.stop.set()
        self.thread.join(4)
        if self.thread.is_alive():
            raise TimeoutError("local pilot still active")
        if self.failed:
            raise self.failed
