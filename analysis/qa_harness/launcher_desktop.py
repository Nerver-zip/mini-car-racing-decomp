"""Drive the launcher on a private display the way a player does.

The launcher writes its visible controls to the file named by MCR_UI_TRACE. This module finds a
control there, moves the pointer over it and presses the button through
XTEST, so a test exercises the real window, event and focus paths. Every
display is a fresh Xvfb; the user's own desktop and audio are never used.
"""

from __future__ import annotations

import importlib.util
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path


@dataclass
class Control:
    kind: str
    enabled: bool
    box: tuple[float, float, float, float]
    label: str


class Trace:
    """The launcher's last reported frame."""

    def __init__(self, path: Path):
        self.path = path

    def read(self) -> tuple[str, float, list[Control]]:
        try:
            lines = self.path.read_text(encoding="utf-8").splitlines()
        except FileNotFoundError:
            return "", 1.0, []
        if not lines:
            return "", 1.0, []
        _, page, density = lines[0].split("\t")
        controls = []
        for line in lines[1:]:
            kind, state, box, label = line.split("\t", 3)
            controls.append(Control(kind, state == "on", tuple(map(float, box.split())), label))
        return page, float(density), controls

    def wait(self, check, what: str, timeout: float = 30.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            page, density, controls = self.read()
            found = check(page, controls)
            if found:
                return found, density
            time.sleep(0.05)
        page, _, controls = self.read()
        shown = "\n".join(f"  {c.kind} {c.enabled} {c.label}" for c in controls)
        raise AssertionError(f"timed out waiting for {what}; page {page!r} shows:\n{shown}")

    def page(self, name: str, timeout: float = 30.0) -> None:
        self.wait(lambda page, _: page == name, f"page {name}", timeout)

    def says(self, text: str, timeout: float = 30.0) -> None:
        self.wait(lambda _, controls: any(text in c.label for c in controls), repr(text), timeout)

    def texts(self) -> list[str]:
        return [c.label for c in self.read()[2]]


def program_of(pid: int) -> Path:
    """What a process runs; for Wine the Windows program, without .exe."""
    try:
        program = Path(os.readlink(f"/proc/{pid}/exe"))
        if not program.name.startswith("wine"):
            return program
        words = Path(f"/proc/{pid}/cmdline").read_bytes().split(b"\0")
    except OSError:
        return Path()
    for word in words:
        path = word.decode(errors="replace").replace("\\", "/")
        if path.lower().endswith(".exe"):
            return Path(path[:-4])
    return program


# A virtual display does not hide the controller in the owner's hands. A test
# sees only the virtual pad of virtual_gamepad.c.
NO_REAL_CONTROLLER = {"SDL_JOYSTICK_HIDAPI": "0",
                      "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT": "0x1209/0x4d43"}


class Desktop:
    """One Xvfb screen with pointer and keyboard input."""

    scale = 1

    def __init__(self, screen: str = "1280x800", window_manager: bool = False):
        self.env = {k: v for k, v in os.environ.items()
                    if k not in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "SDL_VIDEODRIVER",
                                 "SDL_VIDEO_DRIVER", "DBUS_SESSION_BUS_ADDRESS")}
        self.env.update(NO_REAL_CONTROLLER)
        read, write = os.pipe()
        self.server = subprocess.Popen(
            ["Xvfb", "-displayfd", str(write), "-screen", "0", f"{screen}x24", "-nolisten", "tcp",
             "-noreset", "+extension", "GLX"],
            pass_fds=[write], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(write)
        with os.fdopen(read) as ready:
            number = ready.readline().strip()
        if not number:
            raise RuntimeError("Xvfb did not start")
        self.env.update(DISPLAY=f":{number}", SDL_AUDIO_DRIVER="dummy", MCR_NO_DIALOG="1",
                        PULSE_SERVER="/nonexistent", PIPEWIRE_REMOTE="/nonexistent",
                        LIBGL_ALWAYS_SOFTWARE="1")
        self.manager = None
        if window_manager:
            self.manager = subprocess.Popen(["openbox"], env=self.env, stdout=subprocess.DEVNULL,
                                            stderr=subprocess.DEVNULL)
            time.sleep(0.5)
        # python-xlib when there is one; the test containers have xdotool.
        self._xdotool = not importlib.util.find_spec("Xlib")
        if self._xdotool and shutil.which("xmodmap"):
            # xdotool would map a missing letter only for an instant, which is
            # too short for a program that follows keyboard changes.
            subprocess.run(["xmodmap", "-e", "keycode 94 = eacute Eacute"], env=self.env,
                           check=True)
        if not self._xdotool:
            from Xlib import display
            self._display = display.Display(self.env["DISPLAY"])

    def close(self) -> None:
        for process in (self.manager, self.server):
            if process:
                process.terminate()
                process.wait(timeout=10)

    def __enter__(self) -> "Desktop":
        return self

    def __exit__(self, *_) -> None:
        self.close()

    # ---- input

    def click(self, x: float, y: float) -> None:
        x, y = int(x), int(y)  # the pixel that holds this place
        if self._xdotool:
            self._tool("mousemove", str(x), str(y))
            time.sleep(0.08)
            self._tool("click", "1")
            return
        from Xlib import X
        from Xlib.ext import xtest
        xtest.fake_input(self._display, X.MotionNotify, x=x, y=y)
        self._display.sync()
        time.sleep(0.08)
        for kind in (X.ButtonPress, X.ButtonRelease):
            xtest.fake_input(self._display, kind, 1)
            self._display.sync()
            time.sleep(0.05)

    def wheel(self, x: float, y: float, clicks: int) -> None:
        """Turn the wheel over this place, down for positive numbers."""
        x, y, button = int(x), int(y), 5 if clicks > 0 else 4
        if self._xdotool:
            self._tool("mousemove", str(x), str(y), "click", "--repeat", str(abs(clicks)),
                       "--delay", "40", str(button))
            return
        from Xlib import X
        from Xlib.ext import xtest
        xtest.fake_input(self._display, X.MotionNotify, x=x, y=y)
        for _ in range(abs(clicks)):
            for kind in (X.ButtonPress, X.ButtonRelease):
                xtest.fake_input(self._display, kind, button)
                self._display.sync()
                time.sleep(0.02)

    def key(self, name: str) -> None:
        if self._xdotool:
            keys = name.split("+")
            for key in keys:
                self._tool("keydown", key)
                time.sleep(0.06)
            for key in reversed(keys):
                self._tool("keyup", key)
                time.sleep(0.06)
            return
        from Xlib import X, XK
        from Xlib.ext import xtest
        modifiers, _, plain = name.rpartition("+")
        codes = [self._display.keysym_to_keycode(XK.string_to_keysym(k))
                 for k in ([{"ctrl": "Control_L", "shift": "Shift_L", "alt": "Alt_L"}[modifiers]] if modifiers
                           else []) + [plain]]
        for code in codes:
            xtest.fake_input(self._display, X.KeyPress, code)
        self._display.sync()
        time.sleep(0.05)
        for code in reversed(codes):
            xtest.fake_input(self._display, X.KeyRelease, code)
        self._display.sync()
        time.sleep(0.05)

    def _tool(self, *words: str) -> None:
        subprocess.run(["xdotool", *words], env=self.env, check=True)

    def type(self, text: str) -> None:
        """Replace a focused field. ASCII only; other names come from Browse."""
        time.sleep(0.4)  # a click and a shortcut in one frame would reorder
        self.key("ctrl+a")
        time.sleep(0.3)
        if self._xdotool:
            self._tool("type", "--delay", "40", text)
            return
        from Xlib import X, XK
        from Xlib.ext import xtest
        names = {"/": "slash", "-": "minus", "_": "underscore", ".": "period", " ": "space"}
        shift = self._display.keysym_to_keycode(XK.string_to_keysym("Shift_L"))
        for c in text:
            code = self._display.keysym_to_keycode(XK.string_to_keysym(names.get(c, c)))
            upper = c.isupper() or c == "_"
            if upper:
                xtest.fake_input(self._display, X.KeyPress, shift)
            xtest.fake_input(self._display, X.KeyPress, code)
            xtest.fake_input(self._display, X.KeyRelease, code)
            if upper:
                xtest.fake_input(self._display, X.KeyRelease, shift)
            self._display.sync()
            time.sleep(0.012)

    def screenshot(self, path: Path) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["import", "-window", "root", str(path)], env=self.env, check=True)

    def _window(self, title: str, program: str | None = None) -> str:
        """The visible window with this title, of one program if several match."""
        found = subprocess.run(["xdotool", "search", "--onlyvisible", "--name", re.escape(title)],
                               env=self.env, capture_output=True, text=True).stdout.split()
        for window in reversed(found):
            pid = subprocess.run(["xdotool", "getwindowpid", window], env=self.env,
                                 capture_output=True, text=True).stdout.strip()
            name = program_of(int(pid)).name if pid else ""
            if name and (program is None or name == program):
                return window
        raise AssertionError(f"no visible window {title!r} of {program}")

    def close_window(self, title: str, program: str | None = None) -> None:
        """What the window's close button does."""
        if self._xdotool:
            self._tool("windowactivate", "--sync", self._window(title, program))
            self.key("alt+F4")  # the window manager asks the window to close
            return
        from Xlib import X, protocol
        window = self._find(title)
        atom = self._display.intern_atom
        window.send_event(protocol.event.ClientMessage(
            window=window, client_type=atom("WM_PROTOCOLS"),
            data=(32, [atom("WM_DELETE_WINDOW"), X.CurrentTime, 0, 0, 0])))
        self._display.sync()

    def raise_window(self, title: str) -> None:
        self._tool("windowactivate", "--sync", self._window(title))

    def window_origin(self, title: str) -> tuple[int, int]:
        """Where the window's contents start on the screen."""
        if self._xdotool:
            text = subprocess.run(["xwininfo", "-id", self._window(title)], env=self.env,
                                  capture_output=True, text=True, check=True).stdout
            place = [int(line.split(":")[1]) for line in text.splitlines()
                     if "Absolute upper-left" in line]
            return place[0], place[1]
        place = self._find(title).translate_coords(self._display.screen().root, 0, 0)
        return -place.x, -place.y

    def window_size(self, title: str) -> tuple[int, int]:
        if self._xdotool:
            text = subprocess.run(["xwininfo", "-id", self._window(title)], env=self.env,
                                  capture_output=True, text=True, check=True).stdout
            size = [int(line.split(":")[1]) for line in text.splitlines()
                    if line.strip().startswith(("Width:", "Height:"))]
            return size[0], size[1]
        place = self._find(title).get_geometry()
        return place.width, place.height

    def _find(self, title: str):
        found = []

        def visit(window):
            for child in window.query_tree().children:
                try:
                    if title in str(child.get_wm_name() or "") and \
                            child.get_attributes().map_state == 2:
                        found.append(child)
                    visit(child)
                except Exception:  # a window that closed meanwhile
                    continue

        visit(self._display.screen().root)
        if not found:
            raise AssertionError(f"no visible window {title!r}")
        return found[-1]


class WaylandPointer:
    """A mouse for a compositor without one (wlr-virtual-pointer, wire format)."""

    def __init__(self, socket_path: Path):
        self.link = socket.socket(socket.AF_UNIX)
        self.link.settimeout(10)
        self.link.connect(str(socket_path))
        self._send(1, 1, struct.pack("=I", 2))  # wl_display.get_registry -> 2
        self._send(1, 0, struct.pack("=I", 3))  # wl_display.sync -> 3
        wanted = b"zwlr_virtual_pointer_manager_v1"
        name, data = None, b""
        while True:
            data += self.link.recv(65536)
            done = False
            while len(data) >= 8:
                target, word = struct.unpack("=II", data[:8])
                size = word >> 16
                if len(data) < size:
                    break
                body, data = data[8:size], data[size:]
                if target == 2 and wanted in body:
                    name = struct.unpack("=I", body[:4])[0]
                done |= target == 3
            if done:
                break
        if name is None:
            raise RuntimeError("the compositor offers no virtual pointer")
        text = wanted + b"\0"
        text += b"\0" * (-len(text) % 4)
        self._send(2, 0, struct.pack("=II", name, len(wanted) + 1) + text + struct.pack("=II", 1, 4))
        self._send(4, 0, struct.pack("=II", 0, 5))  # create_virtual_pointer -> 5

    def _send(self, target: int, opcode: int, body: bytes) -> None:
        self.link.sendall(struct.pack("=II", target, (len(body) + 8) << 16 | opcode) + body)

    def _now(self) -> int:
        return time.monotonic_ns() // 1_000_000 & 0xFFFFFFFF

    def move(self, x: int, y: int, width: int, height: int) -> None:
        self._send(5, 1, struct.pack("=IIIII", self._now(), x, y, width, height))
        self._send(5, 4, b"")

    def end_frame(self) -> None:
        self._send(5, 4, b"")

    def wheel(self, clicks: int) -> None:
        for _ in range(abs(clicks)):
            step = 1 if clicks > 0 else -1
            self._send(5, 5, struct.pack("=I", 0))  # axis_source: a wheel
            # axis_discrete: vertical, 15 units in 24.8 fixed point, one click
            self._send(5, 7, struct.pack("=IIii", self._now(), 0, step * 15 * 256, step))
            self._send(5, 4, b"")
            time.sleep(0.02)

    def button(self, down: bool) -> None:
        self._send(5, 2, struct.pack("=III", self._now(), 0x110, down))  # BTN_LEFT
        self._send(5, 4, b"")


class SwayDesktop:
    """One headless Wayland screen. `size` is in points; it has `scale` times as many pixels."""

    def __init__(self, size: str = "1280x800", scale: int = 1):
        self.scale = scale
        mode = "x".join(str(int(n) * scale) for n in size.split("x"))
        runtime = Path(tempfile.mkdtemp(prefix="sway-"))
        runtime.chmod(0o700)
        config = runtime / "config"
        config.write_text(f"output HEADLESS-1 mode {mode} scale {scale}\n"
                          "default_border none\nfor_window [title=\".*\"] floating enable\n"
                          "focus_follows_mouse no\nseat seat0 fallback true\n")
        self.env = {k: v for k, v in os.environ.items()
                    if k not in ("DISPLAY", "WAYLAND_DISPLAY", "SDL_VIDEODRIVER",
                                 "SDL_VIDEO_DRIVER")}
        self.env.update(NO_REAL_CONTROLLER)
        self.env.update(XDG_RUNTIME_DIR=str(runtime), WLR_BACKENDS="headless",
                        WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER="pixman",
                        LIBGL_ALWAYS_SOFTWARE="1", SDL_AUDIO_DRIVER="dummy", MCR_NO_DIALOG="1")
        self.server = subprocess.Popen(["sway", "-c", str(config)], env=self.env,
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.monotonic() + 20
        while time.monotonic() < end:
            sockets = [p for p in runtime.glob("wayland-*") if not p.name.endswith(".lock")]
            control = list(runtime.glob("sway-ipc.*"))
            if sockets and control:
                break
            time.sleep(0.1)
        else:
            raise RuntimeError("sway did not start")
        self.env.update(WAYLAND_DISPLAY=sockets[0].name, SWAYSOCK=str(control[0]))
        self.size = tuple(map(int, size.split("x")))
        self.pointer = WaylandPointer(sockets[0])
        # A keyboard that stays, so that the seat always has one.
        self.keyboard = subprocess.Popen(["wtype", "-s", "86400000"], env=self.env)

    def close(self) -> None:
        self.keyboard.kill()
        self.keyboard.wait()
        self.server.terminate()
        self.server.wait(timeout=10)

    def _sway(self, *words: str) -> str:
        return subprocess.run(["swaymsg", *words], env=self.env, check=True, capture_output=True,
                              text=True).stdout

    def _view(self, title: str, program: str | None = None) -> dict:
        found = []

        def visit(node):
            if node.get("pid") and title in (node.get("name") or ""):
                if program in (None, os.path.basename(os.readlink(f"/proc/{node['pid']}/exe"))):
                    found.append(node)
            for child in node.get("nodes", []) + node.get("floating_nodes", []):
                visit(child)

        visit(json.loads(self._sway("-t", "get_tree", "-r")))
        if not found:
            raise AssertionError(f"no window {title!r} of {program}")
        return found[-1]

    def window_origin(self, title: str) -> tuple[int, int]:
        view = self._view(title)
        return (view["rect"]["x"] + view["window_rect"]["x"],
                view["rect"]["y"] + view["window_rect"]["y"])

    def window_size(self, title: str) -> tuple[int, int]:
        inner = self._view(title)["window_rect"]
        return inner["width"], inner["height"]

    def wheel(self, x: float, y: float, clicks: int) -> None:
        self.pointer.move(int(x), int(y), *self.size)
        time.sleep(0.05)
        self.pointer.wheel(clicks)

    def click(self, x: float, y: float) -> None:
        # Sway 1.9 sometimes drops the frame event of a virtual movement. SDL then
        # applies the movement after the click, so end it once more.
        self.pointer.move(int(x), int(y), *self.size)
        time.sleep(0.08)
        self.pointer.end_frame()
        time.sleep(0.05)
        self.pointer.button(True)
        time.sleep(0.05)
        self.pointer.button(False)

    def key(self, name: str) -> None:
        modifier, _, plain = name.rpartition("+")
        around = (["-M", modifier], ["-m", modifier]) if modifier else ([], [])
        subprocess.run(["wtype", *around[0], "-k", plain, *around[1]], env=self.env, check=True)

    def type(self, text: str) -> None:
        # Software rendering of a scaled window needs a few frames to focus.
        time.sleep(0.4 if self.scale == 1 else 1.5)
        self.key("ctrl+a")
        time.sleep(0.3)
        # The window takes a moment to follow the new keyboard.
        subprocess.run(["wtype", "-s", "300", "-d", "15", text], env=self.env, check=True)

    def close_window(self, title: str, program: str | None = None) -> None:
        self._sway(f"[con_id={self._view(title, program)['id']}] kill")

    def raise_window(self, title: str) -> None:
        self._sway(f"[con_id={self._view(title)['id']}] focus")

    def screenshot(self, path: Path) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["grim", str(path)], env=self.env, check=True)


def settled_origin(desktop, title: str) -> tuple[int, int]:
    """The trace may be ahead of the window system, which also moves new windows."""
    end = time.monotonic() + 15
    last = None
    while True:
        try:
            place = desktop.window_origin(title)
            if place == last:
                return place
            last = place
        except (AssertionError, subprocess.CalledProcessError):
            if time.monotonic() > end:
                raise
        time.sleep(0.12)


class Launcher:
    """One launcher process tree on a desktop."""

    title = "Mini Car Racing"

    def __init__(self, desktop: Desktop, program: Path, home: Path, trace: Path, *arguments: str,
                 prefix: tuple[str, ...] = ()):
        trace.unlink(missing_ok=True)
        self.desktop = desktop
        self.trace = Trace(trace)
        home.mkdir(parents=True, exist_ok=True)
        self.env = desktop.env | {"HOME": str(home), "XDG_DATA_HOME": str(home / ".local/share")}
        if prefix:  # Wine: its own drives, and Debian's 10.0 aborts when TMPDIR is set
            self.env["MCR_UI_TRACE"] = f"Z:{trace}"
        else:
            self.env |= {"TMPDIR": str(home), "MCR_UI_TRACE": str(trace)}
        self.process = subprocess.Popen(
            [*prefix, str(program), *arguments], cwd="/", env=self.env,
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    def reveal(self, label: str, timeout: float = 30.0, kind: str = "") -> Control:
        """Scroll until this control can be clicked, as a player does, and let it settle."""
        def find(_, controls):
            return next((c for c in controls
                         if c.enabled and c.kind not in ("text", "fact", "title", "opened") and
                         kind in ("", c.kind) and
                         (c.label == label or (label.endswith("*") and
                                               c.label.startswith(label[:-1])))), None)
        control, _ = self.trace.wait(find, f"control {label!r}", timeout)
        for _ in range(80):
            time.sleep(0.15)
            again, _ = self.trace.wait(find, f"control {label!r}", timeout)
            if again.box != control.box:  # let the page settle
                control = again
                continue
            width, height = self.desktop.window_size(self.title)
            middle = (control.box[1] + control.box[3]) / 2
            if 24 < middle < height - 24 or control.kind == "tab":
                return control
            left, top = self.origin()
            self.desktop.wheel(left + width * 0.65, top + height * 0.5,
                               2 if middle > height / 2 else -2)
            # A busy computer draws late. Another turn before that would move the
            # page once more after it seems to have settled.
            before = control.box
            moved = lambda _, controls: (c := find(_, controls)) is not None and c.box != before
            self.trace.wait(moved, f"the page to scroll to {label!r}", timeout)
        raise AssertionError(f"could not scroll to {label!r}")

    def press(self, label: str, timeout: float = 30.0, kind: str = "") -> None:
        control = self.reveal(label, timeout, kind)
        left, top = self.origin()
        x = left + (control.box[0] + control.box[2]) / 2
        y = top + (control.box[1] + control.box[3]) / 2
        self.desktop.click(x, y)
        time.sleep(0.15)

    def origin(self) -> tuple[int, int]:
        return settled_origin(self.desktop, self.title)

    def shot(self, path: Path) -> None:
        time.sleep(0.3)
        self.desktop.screenshot(path)
