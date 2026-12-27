"""Separate Xvfb workers for native peers. Each worker can touch only its own window."""
from contextlib import suppress
import ctypes
import json
import os
from pathlib import Path
import re
import selectors
import signal
import subprocess
import sys
import time

from . import championship_smoke as ui
from . import lan_journal
from .gamepad_driver import pad_samples

ROOT = ui.ROOT
MODULE = "analysis.qa_harness.lan_windows"
OUTPUT = ROOT / "analysis/raw/mcr16/native"


def write_line(path, **fields):
    with path.open("a") as stream:
        print(json.dumps(dict(ms=time.monotonic_ns() // 1000000, **fields)), file=stream)


def close_window(windows, xid):
    """Send a WM_DELETE_WINDOW request just as a window manager would."""
    from ctypes import c_char_p, c_int, c_long, c_ulong, c_void_p

    class ClientMessage(ctypes.Structure):
        _fields_ = [("type", c_int), ("serial", c_ulong), ("send_event", c_int),
                    ("display", c_void_p), ("window", c_ulong), ("message_type", c_ulong),
                    ("format", c_int), ("data", c_long * 5)]

    class Event(ctypes.Union):
        _fields_ = [("message", ClientMessage), ("pad", c_long * 24)]

    ui.private_display()
    if windows.mapped_root_children() != [xid]:
        raise RuntimeError("unexpected private display at close request")
    x, display = windows.x11, windows.display
    with ui.display_lock:
        x.XInternAtom.argtypes = [c_void_p, c_char_p, c_int]
        x.XInternAtom.restype = c_ulong
        x.XSendEvent.argtypes = [c_void_p, c_ulong, c_int, c_long, ctypes.POINTER(Event)]
        x.XFlush.argtypes = [c_void_p]
        event = Event()
        event.message.type = 33  # ClientMessage
        event.message.window = xid
        event.message.message_type = x.XInternAtom(display, b"WM_PROTOCOLS", 1)
        event.message.format = 32
        event.message.data[0] = x.XInternAtom(display, b"WM_DELETE_WINDOW", 1)
        if not (event.message.message_type and event.message.data[0] and
                x.XSendEvent(display, xid, 0, 0, ctypes.byref(event))):
            raise RuntimeError("private window rejected close request")
        x.XFlush(display)


def focus(windows, xid, active):
    """Toggle focus only between this worker's sole mapped game and None."""
    from ctypes import c_int, c_ulong, c_void_p
    if windows.mapped_root_children() != [xid]:
        raise RuntimeError("unexpected private display at focus change")
    x, display = windows.x11, windows.display
    target = xid if active else 0
    with ui.display_lock:
        x.XSetInputFocus.argtypes = [c_void_p, c_ulong, c_int, c_ulong]
        x.XGetInputFocus.argtypes = [c_void_p, ctypes.POINTER(c_ulong), ctypes.POINTER(c_int)]
        x.XSetInputFocus(display, target, 0, 0)
        current, revert = c_ulong(), c_int()
        x.XGetInputFocus(display, ctypes.byref(current), ctypes.byref(revert))
        if current.value != target:
            raise RuntimeError("private focus transition failed")


def virtual_driver(pipe, mask):
    """Use partial trigger pressure and steering. LAN protocol 3 transmits it
    proportionally with analog features on, and thresholded with them off."""
    steer = 22000 * (bool(mask & 8) - bool(mask & 4))
    throttle = 14500 if mask & 1 else -32768
    brake = 14500 if mask & 2 else -32768
    commands = [f"A 0 0 {steer}", f"A 0 5 {throttle}", f"A 0 4 {brake}"]
    # Three front weapons, extra, rear on the standard gamepad layout.
    for bit, button in enumerate((0, 2, 3, 10, 1), 4):
        commands.append(f"B 0 {button} {int(bool(mask & (1 << bit)))}")
    with os.fdopen(os.open(pipe, os.O_WRONLY | os.O_NONBLOCK), "w") as dest:
        dest.write("\n".join(commands) + "\n")


def worker(out):
    if not out.is_relative_to(OUTPUT.resolve()):
        raise ValueError("expected a private native LAN run")
    spec = json.loads((out / "launch.json").read_text())
    if spec.get("wine"):
        # The input helpers and the window monitor read this; see
        # championship_smoke.wine_peer.
        os.environ["MCR_X11_FOCUS_TOPLEVEL"] = "1"
    if spec.get("screen"):
        os.environ["MCR_QA_SCREEN"] = spec["screen"]
    ui.run_probe(out)
    env = ui.private_display()
    # Reject any inherited path to the host desktop or input override.
    if any(key in env for key in ("WAYLAND_DISPLAY", "WAYLAND_SOCKET")):
        raise RuntimeError("unexpected graphical session")
    options = {"MCR_LAN_TRACE": str(out / "session.log"),
               "MCR_QA_RACE_BOX_LOG": "1",
               "MCR_QA_VERSUS_SEED": str(spec["seed"]),
               "MCR_LAN_JOURNAL": str(out / "race")}
    if spec.get("statistics"):
        options.update(MCR_QA_DRIVER_STATS="1", MCR_QA_FRAME_TIMES="1")
        if not spec.get("gamepad"):
            # Software graphics draw the enhanced picture too slowly for the
            # time limits, and the statistics do not depend on it.
            settings = out / "mini-car-racing/enhancements.json"
            settings.parent.mkdir(parents=True, exist_ok=True)
            settings.write_text(json.dumps({"schema": 1, "experience": "enhanced", "features": {
                name: False for name in ("hd-rendering", "widescreen", "enhanced-textures",
                                         "texture-filtering", "championship-tour")}}))
    if spec.get("ending"):
        options["MCR_FRONTEND_INTRO_LOG"] = str(out / "ending.log")
    if spec.get("fast"):
        options["MCR_LAN_FAST"] = "1"
    if spec.get("delay"):
        options["MCR_LAN_QA_DELAY"] = spec["delay"]
    if spec.get("pause_at"):
        options["MCR_LAN_PAUSE_AT"] = ",".join(map(str, spec["pause_at"]))
    if spec.get("inputs"):
        options["MCR_LAN_INPUTS"] = str(out / "commands.txt")
    if spec.get("timing"):
        options["MCR_LAN_TIMING"] = str(out / "timing")
    if spec.get("faults"):
        options["MCR_LAN_FAULTS"] = spec["faults"]
    if spec.get("fps"):
        options["MCR_LAN_FPS"] = str(spec["fps"])
    if spec.get("gamepad"):
        if spec.get("analog") == "off":
            # Digital controller settings for this player; the game reads
            # the same preference file the launcher writes. The offline race
            # afterwards starts from the original's Single Player screen.
            settings = out / "mini-car-racing/enhancements.json"
            settings.parent.mkdir(parents=True, exist_ok=True)
            settings.write_text(json.dumps({"schema": 1, "experience": "enhanced", "features": {
                "gamepad": True, "steering": False, "pedals": False, "vibration": True,
                "championship-tour": False}}))
        os.mkfifo(out / "gamepad")
        options.update(LD_PRELOAD=spec["gamepad"], MCR_VIRTUAL_GAMEPAD_GAME=str(out / "gamepad"),
                       MCR_VIRTUAL_GAMEPAD_LOG=str(out / "devices.txt"), MCR_QA_GAMEPAD_LOG="1",
                       SDL_JOYSTICK_HIDAPI="0", SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0x1209/0x4d43")
    if spec.get("wine"):
        # One wineserver binds one X display, so concurrent Wine peers on
        # separate private displays need separate prefixes. The wrapper
        # uses this name to pick its own copy of the test prefix.
        options["MCR_WINE_PEER"] = out.name
    process, windows, monitor, xid = ui.startup(
        Path(spec["exe"]), Path(spec["dat"]), Path(spec["font8"]), out / "profile.ini",
        out, env, enhanced=bool(spec.get("gamepad") or spec.get("statistics")), replay=options)
    pilot = keys = None
    try:
        ui.wait_for_startup(process, env, out / "states.txt", monitor)
        print(json.dumps(dict(pid=process.pid, display=env["DISPLAY"], xid=xid)), flush=True)
        for line in sys.stdin:
            args = json.loads(line)
            command = args[0]
            write_line(out / "actions.jsonl", action=args)
            if command == "end":
                if process.wait(timeout=12) != 0:
                    raise RuntimeError("application exit failed")
                print("OK", flush=True)
                break
            if command == "kill":
                if process.poll() is not None:
                    raise RuntimeError("application exited before kill")
                process.kill()
                if process.wait(timeout=8) != -signal.SIGKILL:
                    raise RuntimeError("expected terminated peer")
                print("OK", flush=True)
                break
            if process.poll() is not None:
                raise RuntimeError(f"game exited unexpectedly ({process.returncode})")
            monitor.check()
            if command == "drive" and not pilot:
                from .lan_keyboard import Pilot
                pilot = Pilot(out, xid, args[1])
            elif command == "release" and pilot:
                pilot.close()
                pilot = None
            elif command == "keys" and not pilot:
                from .lan_keyboard import Keyboard, KEYS
                if not keys:
                    keys = Keyboard(xid)
                if spec.get("gamepad"):
                    virtual_driver(out / "gamepad", args[1][0] if args[1] else 0)
                    if args[1]:
                        args[1][0] = 0  # never duplicate P1's pad input on the keyboard
                keys.hold({key for seat, mask in enumerate(args[1])
                           for bit, key in enumerate(KEYS[seat]) if mask & (1 << bit)})
            elif command == "click":
                ui.send_click(*args[1:], env, xid, monitor)
            elif command == "key":
                ui.send_key(args[1], env, xid, monitor, *args[2:])
            elif command == "pad-button" and spec.get("gamepad"):
                button = {"confirm": 0, "pause": 6}[args[1]]
                with os.fdopen(os.open(out / "gamepad", os.O_WRONLY | os.O_NONBLOCK), "w") as pad:
                    pad.write(f"B 0 {button} 1\n")
                    pad.flush()
                    time.sleep(0.15)
                    pad.write(f"B 0 {button} 0\n")
            elif command == "focus":
                focus(windows, xid, args[1])
            elif command == "wm_close":
                close_window(windows, xid)
            elif command == "freeze":
                process.send_signal(signal.SIGSTOP)
            elif command == "thaw":
                process.send_signal(signal.SIGCONT)
            elif command == "quit":
                # A successful Quit closes the target before a second
                # sample is possible. Verify the target before the click.
                if windows.mapped_root_children() != [xid]:
                    raise RuntimeError("lost application window at Quit")
                ui.smoke.send_input(ui.CLICK_HELPER, *map(str, ui.on_screen(80, 411)),
                                    environment=env)
            elif command == "shot" and re.fullmatch("[a-z0-9_-]+", args[1]):
                ui.capture_screen(env, out / (args[1] + ".png"))
            else:
                raise ValueError(command)
            print("OK", flush=True)
    finally:
        if process.poll() is None:
            with suppress(ProcessLookupError):
                process.send_signal(signal.SIGCONT)
        try:
            if keys:
                keys.close()
            if pilot:
                pilot.close()
        finally:
            ui.finish_process(process, monitor, windows)


class Window:
    """The supervisor checks private logs. It never edits live game state."""

    def __init__(self, out, prefix, spec, profile):
        self.out = out
        self.states = out / "states.txt"
        self.trace = out / "session.log"
        self.gamepad = bool(spec.get("gamepad"))
        self.enhanced = self.gamepad or bool(spec.get("statistics"))
        self.analog = spec.get("analog", "on")
        self.process = None
        self.finished = False
        self.number = 0
        out.mkdir()
        (out / "initial.ini").write_bytes(profile)
        (out / "profile.ini").write_bytes(profile)
        if spec.get("inputs"):
            (out / "commands.txt").write_text(spec["inputs"])
        (out / "launch.json").write_text(json.dumps(dict(spec, inputs=bool(spec.get("inputs"))), indent=2))
        env = {k: v for k, v in ui.clean_environment().items() if not k.startswith("MCR")}
        env.update(LP_NUM_THREADS="2", OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1")
        # Separate net namespaces can allocate the same abstract display
        # number. Reserve disjoint starting ranges for the filesystem socket.
        auto = ["-n", str(300+os.getpid()%3000+16*spec.get("index",0)), "-a"]
        command = [*prefix, "xvfb-run", *auto, "-e", str(out / "xvfb.log"), "-s",
                   f"-screen 0 {spec.get('screen') or '640x480'}x24 -nolisten tcp", sys.executable, "-m", MODULE, str(out)]
        with (out / "worker.log").open("wb") as stderr:
            self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                            env=env, cwd=ROOT, stderr=stderr, start_new_session=True)
        try:
            info = json.loads(self.read(45))
            self.pid = info["pid"]
            self.display = info["display"]
            self.wait("main_menu")
        except BaseException:
            self.close()
            raise

    def read(self, timeout=20):
        with selectors.DefaultSelector() as poll:
            poll.register(self.process.stdout, selectors.EVENT_READ)
            if not poll.select(timeout):
                raise TimeoutError(f"worker timeout in {self.out}")
            line = self.process.stdout.readline()
            if not line:
                raise RuntimeError(f"worker exited in {self.out}")
            return line

    def send(self, *args):
        self.process.stdin.write((json.dumps(args)+"\n").encode())
        self.process.stdin.flush()
        if self.read(30) != b"OK\n":
            raise RuntimeError(f"worker failed {args}")

    def close(self):
        if self.process is None:
            return
        with suppress(OSError):
            self.process.stdin.close()
        try:
            status = self.process.wait(timeout=12)
        except subprocess.TimeoutExpired:
            with suppress(ProcessLookupError):
                os.killpg(self.process.pid, signal.SIGTERM)
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(self.process.pid, signal.SIGKILL)
                self.process.wait(timeout=5)
            status = -1
        self.process.stdout.close()
        self.process = None
        if self.finished and status:
            raise RuntimeError(f"unclean worker exit {status}")

    def shot(self, name):
        self.number += 1
        label = f"{self.number:03d}-{name}"
        self.send("shot", label)
        return self.out / (label + ".png")

    def rows(self):
        return ui.latest_state_lines(self.states)

    def until(self, read, reason, timeout):
        until = time.monotonic()+timeout
        while time.monotonic() < until:
            if self.process.poll() is not None:
                raise RuntimeError(f"lost worker {self.out}")
            result = read()
            if result:
                return result
            time.sleep(.04)
        with suppress(Exception):
            self.shot("timeout")
        raise TimeoutError(f"{self.out.name} {reason}, last screens {self.rows()[-3:]}")

    def wait(self, expected, after=0, timeout=35):
        def match():
            for row in reversed(self.rows()[after:]):
                fields = row.split()
                if len(fields) >= 6 and fields[0] == expected:
                    return fields
        return self.until(match, expected, timeout)

    def screen(self, expected):
        rows = self.rows()
        if not rows or rows[-1].split()[0] != expected:
            raise RuntimeError(f"{self.out.name} expected {expected}, found {rows[-1:]}")

    def click(self, x, y, screen=None):
        before = len(self.rows())
        self.send("click", x, y)
        if screen:
            return self.wait(screen, before)

    def key(self, key, screen=None, ms=50):
        before = len(self.rows())
        self.send("key", key, ms)
        if screen:
            return self.wait(screen, before)

    def controller_button(self, action, screen=None):
        before = len(self.rows())
        self.send("pad-button", action)
        if screen:
            return self.wait(screen, before)

    def quit(self):
        self.screen("main_menu")
        self.send("quit")
        self.send("end")
        self.finished = True
        self.close()

    def kill(self):
        self.send("kill")
        self.finished = True
        self.close()

    def window_close(self):
        self.send("wm_close")
        self.send("end")
        self.finished = True
        self.close()

    def check_lan_gamepad(self):
        # Check before opening a subsequent offline race in the same process.
        samples = [s for s in pad_samples((self.out / "process.log").read_text())
                   if s.instance != -1]
        if not any(s.steer and s.throttle for s in samples):
            raise RuntimeError("missing gamepad steering or throttle in the host trace")
        if any(s.row != 0 for s in samples):
            raise RuntimeError("host controller reached another driver")
        values = [value for s in samples for value in (s.steer, s.throttle)]
        partial = [v for v in values if v not in (-1, 0, 1)]
        if self.analog == "off":
            if partial:
                raise RuntimeError("an analog target reached LAN gameplay with analog off")
            return
        # Protocol 3: partial values reach every peer as multiples of 1/1024.
        # The trace prints six significant digits.
        if not partial:
            raise RuntimeError("no proportional input reached LAN gameplay")
        if any(abs(v * 1024 - round(v * 1024)) > 0.01 for v in values):
            raise RuntimeError("a LAN target is not a transmitted 1/1024 step")
        windows = [w for journal in lan_journal.rounds(self.out / "race")
                   for w in journal.windows.values()]
        if not any(isinstance(w[3], tuple) and w[3][1] not in (-1024, 0, 1024) for w in windows):
            raise RuntimeError("the journal holds no partial command for the host controller")

    def check_saves(self):
        before = (self.out / "initial.ini").read_bytes()
        profile = self.out / "profile.ini"
        if self.enhanced:
            profile = self.out / "mini-car-racing/enhanced/AsphaltDuell.ini"
            if (self.out / "mini-car-racing/AsphaltDuell.ini").exists():
                raise RuntimeError("Enhanced wrote Classic progress")
        after = profile.read_bytes()
        if len(before) != len(after):
            raise RuntimeError("profile truncated")
        for i in range(8):
            start = 0x330 + i * 0x2e4
            if before[start+0x7e:start+0x2e4] != after[start+0x7e:start+0x2e4]:
                raise RuntimeError(f"modified solo save in slot {i}")

    def statistics(self):
        """The races of every driver of this computer, by name and mode."""
        path = self.out / "mini-car-racing/enhanced/DriverStats.json"
        if not path.exists():
            return {}
        return {row["name"]: row["history"].get("modes", {})
                for row in json.loads(path.read_text())["drivers"]}


if __name__ == "__main__":
    worker(Path(sys.argv[1]).resolve())
