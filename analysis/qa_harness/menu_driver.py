"""Drives the native game on a private Xvfb display with real key and mouse events.

Used for evidence of the experimental league. It starts its own Xvfb, never
opens the desktop's display, and keeps sound and controllers away from the test.
"""
import contextlib
import ctypes
import ctypes.util
import os
import random
from pathlib import Path
import secrets
import subprocess
import tempfile
import time

from PIL import Image, ImageChops, ImageStat

ROOT = Path(__file__).resolve().parents[2]


def quiet_environment(home: Path) -> dict:
    """Nothing of the desktop, its sound or its controllers."""
    env = {k: v for k, v in os.environ.items()
           if k not in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "XAUTHORITY", "SDL_VIDEODRIVER",
                        "SDL_VIDEO_DRIVER") and not k.startswith("MCR_")}
    env.update(SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               PULSE_SERVER="unix:/nonexistent/mcr-no-audio", PIPEWIRE_REMOTE="/nonexistent/mcr-no-audio",
               SDL_JOYSTICK_HIDAPI="0", SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0x1209/0x4d43",
               XDG_DATA_HOME=str(home), XDG_CONFIG_HOME=str(home / "config"))
    return env


@contextlib.contextmanager
def private_display(width: int, height: int):
    """Yields (display name, authority file) of an Xvfb that only we can use."""
    with tempfile.TemporaryDirectory(prefix="mcr-display-") as folder:
        authority = Path(folder) / "authority"
        cookie = secrets.token_hex(16)
        authority.touch(mode=0o600)
        # At random: a server that stops still removes the socket of its number,
        # even when the next one has already taken it.
        for number in random.sample(range(90, 590), 40):
            if Path(f"/tmp/.X11-unix/X{number}").exists() or Path(f"/tmp/.X{number}-lock").exists():
                continue
            subprocess.run(["xauth", "-f", str(authority), "add", f":{number}", ".", cookie], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            read, write = os.pipe()
            server = subprocess.Popen(["Xvfb", f":{number}", "-screen", "0", f"{width}x{height}x24", "-nolisten",
                                       "tcp", "-auth", str(authority), "-displayfd", str(write)], pass_fds=[write],
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            os.close(write)
            # To the end of the line: the server writes that by itself, and it
            # dies if nobody listens any more.
            with os.fdopen(read) as answer:
                ready = answer.readline()
            if ready:
                break
            # Another run took this number in the meantime.
            server.wait(timeout=10)
        else:
            raise RuntimeError("Xvfb did not start")
        try:
            yield f":{number}", str(authority)
        finally:
            server.terminate()
            server.wait(timeout=10)


# A window can vanish or still be hidden when it is asked for focus. That is an
# answer here and must not end this process, as Xlib's own handler would.
_ignore = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)(lambda *_: 0)


class Desk:
    """Keyboard, mouse and screenshots of one private display."""

    def __init__(self, display: str, authority: str, size=(640, 480)):
        # Pages are laid out in 640 by 480 and stand in the middle of a wider window.
        self.scale = min(size[0] / 640, size[1] / 480)
        self.left, self.top = (size[0] - 640 * self.scale) / 2, (size[1] - 480 * self.scale) / 2
        os.environ["XAUTHORITY"] = authority  # read by XOpenDisplay
        self.x = ctypes.CDLL(ctypes.util.find_library("X11"))
        self.t = ctypes.CDLL(ctypes.util.find_library("Xtst"))
        self.x.XSetErrorHandler(_ignore)
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XStringToKeysym.restype = ctypes.c_ulong
        self.x.XDefaultRootWindow.restype = ctypes.c_ulong
        self.d = ctypes.c_void_p(self.x.XOpenDisplay(display.encode()))
        del os.environ["XAUTHORITY"]
        if not self.d:
            raise RuntimeError("cannot open the private display")
        self.display, self.authority = display, authority

    def focus(self) -> bool:
        root = ctypes.c_ulong(self.x.XDefaultRootWindow(self.d))
        a, b, children, count = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XQueryTree(self.d, root, ctypes.byref(a), ctypes.byref(b), ctypes.byref(children), ctypes.byref(count))
        if not count.value:
            return False
        for i in reversed(range(count.value)):
            self.x.XSetInputFocus(self.d, ctypes.c_ulong(children[i]), 0, ctypes.c_ulong(0))
            self.x.XSync(self.d, 0)
            now, revert = ctypes.c_ulong(), ctypes.c_int()
            self.x.XGetInputFocus(self.d, ctypes.byref(now), ctypes.byref(revert))
            if now.value == children[i]:
                # Without a window manager nothing else decides its place.
                self.x.XMoveWindow(self.d, now, 0, 0)
                self.x.XSync(self.d, 0)
                return True
        return False

    def key(self, name: str, down: bool):
        code = self.x.XKeysymToKeycode(self.d, ctypes.c_ulong(self.x.XStringToKeysym(name.encode())))
        self.t.XTestFakeKeyEvent(self.d, code, int(down), ctypes.c_ulong(0))
        self.x.XSync(self.d, 0)

    def tap(self, name: str, hold: float = .06):
        self.key(name, True), time.sleep(hold), self.key(name, False), time.sleep(.05)

    def click(self, x: int, y: int):
        """Clicks on a place of the page, in its own 640 by 480."""
        self.t.XTestFakeMotionEvent(self.d, 0, round(self.left + x * self.scale), round(self.top + y * self.scale),
                                    ctypes.c_ulong(0))
        self.x.XSync(self.d, 0)
        time.sleep(.08)
        for down in (1, 0):
            self.t.XTestFakeButtonEvent(self.d, 1, down, ctypes.c_ulong(0))
            self.x.XSync(self.d, 0)
            time.sleep(.07)

    def turn_page(self, act, tries: int = 4):
        """Does something that opens another page, and waits until it is there."""
        for _ in range(tries):
            before = self.picture().resize((64, 48))
            act()
            end = time.monotonic() + 2.5
            while time.monotonic() < end:
                change = ImageStat.Stat(ImageChops.difference(before, self.picture().resize((64, 48)))).mean
                if sum(change) > 12:
                    self.settle()
                    return
                time.sleep(.1)
        raise RuntimeError("the page did not change")

    def settle(self, patience: float = 3):
        """Waits until the picture stands still."""
        end, before = time.monotonic() + patience, None
        while time.monotonic() < end:
            now = self.picture().resize((64, 48))
            if before and sum(ImageStat.Stat(ImageChops.difference(before, now)).mean) < 1:
                break
            before = now
            time.sleep(.25)
        time.sleep(.2)

    def picture(self) -> Image.Image:
        env = {**os.environ, "DISPLAY": self.display, "XAUTHORITY": self.authority}
        raw = subprocess.run(["import", "-window", "root", "png:-"], env=env, check=True, capture_output=True).stdout
        import io
        return Image.open(io.BytesIO(raw)).convert("RGB")


@contextlib.contextmanager
def game(command: list, home: Path, size=(640, 480), extra: dict | None = None, log: Path | None = None):
    """Runs the game on its own display and yields (desk, process)."""
    home = home.resolve()  # the game runs in another folder
    home.mkdir(parents=True, exist_ok=True)
    with private_display(*size) as (display, authority):
        env = {**quiet_environment(home), "DISPLAY": display, "XAUTHORITY": authority, **(extra or {})}
        with open(log or os.devnull, "wb") as out:
            process = subprocess.Popen([str(c) for c in command], cwd=ROOT, env=env, stdout=out, stderr=out,
                                       stdin=subprocess.DEVNULL)
            try:
                desk = Desk(display, authority, size)
                end = time.monotonic() + 20
                while not desk.focus():
                    if process.poll() is not None or time.monotonic() > end:
                        raise RuntimeError("the game did not open its window")
                    time.sleep(.1)
                yield desk, process
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
