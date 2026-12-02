#!/usr/bin/env python3
"""Command-file input driver for run-mcr03-wine.sh --drive.

Runs inside the isolated Xvfb session only. Lines appended to
$MCR03_RUN_DIR/drive.cmd are executed in order:

    click X Y | move X Y | press X Y | release X Y | key NAME [X Y] | gamekey NAME [HOLD_MS] (Win32 SendInput)
    wait SECONDS | shot NAME | quit
    clickshots X Y NAME COUNT          (COUNT back-to-back captures during a click)
    keyshot NAME HOLD_MS SHOT         (gamekey held; SHOT is captured mid-hold)
    spawn DESKTOP | raise DESKTOP     (second loopback-only game instance;
                                       needs run-mcr03-wine.sh --native-directplay;
                                       its prefix copy is removed by quit)
    dump NAME | poke ADDRESS VALUE   (state-injected diagnostics only)

Captures are written to $MCR03_RUN_DIR/NAME.png (640x480 game area).
"""
import ctypes
import ctypes.util
import os
import shutil
import subprocess
import threading
import time
from pathlib import Path

from PIL import Image

SCRIPTS = Path(__file__).resolve().parent
RUN = Path(os.environ["MCR03_RUN_DIR"])


def tool(name, *args):
    subprocess.run(["python3", str(SCRIPTS / name), *args], check=False, timeout=60)


def shot(name):
    raw = RUN / "drive-shot.ppm"
    subprocess.run(["import", "-window", "root", "-depth", "8", f"ppm:{raw}"],
                   check=False, timeout=10)
    with Image.open(raw) as image:
        image.crop((0, 0, 640, 480)).save(RUN / f"{name}.png")


def raise_desktop(name):
    """Raise the Wine virtual-desktop window of one game instance."""
    x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
    x11.XOpenDisplay.restype = ctypes.c_void_p
    display = ctypes.c_void_p(x11.XOpenDisplay(None))
    root = ctypes.c_ulong(x11.XDefaultRootWindow(display))
    parent, children = ctypes.c_ulong(), ctypes.POINTER(ctypes.c_ulong)()
    count = ctypes.c_uint()
    x11.XQueryTree(display, root, ctypes.byref(ctypes.c_ulong()),
                   ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count))
    for index in range(count.value):
        window = ctypes.c_ulong(children[index])
        title = ctypes.c_char_p()
        if x11.XFetchName(display, window, ctypes.byref(title)) and title.value \
                and title.value.startswith(name.encode() + b" "):
            x11.XRaiseWindow(display, window)
            x11.XSetInputFocus(display, window, 1, 0)
            x11.XSync(display, 0)
            print(f"raised {name}", flush=True)
            break
    else:
        print(f"no window for desktop {name}", flush=True)
    x11.XCloseDisplay(display)


SPAWNED: dict[str, Path] = {}


def spawn(name):
    """Second game instance. The game allows one per Wine server, so it gets a
    throwaway copy of the prefix; it shares only the sandbox loopback."""
    prefix = RUN / f"prefix-{name}"
    subprocess.run(["cp", "-a", os.environ["WINEPREFIX"], str(prefix)],
                   check=True, timeout=120)
    SPAWNED[name] = prefix
    subprocess.Popen(["wine", "explorer", f"/desktop={name},640x480",
                      "Y:\\AsphaltDuell.exe", "/s:0"],
                     env={**os.environ, "WINEPREFIX": str(prefix), "WINEDEBUG": "-all"},
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def discard_spawned():
    for prefix in SPAWNED.values():
        subprocess.run(["wineserver", "-k"], check=False, timeout=20,
                       env={**os.environ, "WINEPREFIX": str(prefix)})
        shutil.rmtree(prefix, ignore_errors=True)


def execute(words):
    verb, args = words[0], words[1:]
    if verb == "click":
        tool("mcr03-x11-click.py", *args)
    elif verb in ("press", "release"):
        tool("mcr03-x11-click.py", *args, f"--{verb}-only")
    elif verb == "move":
        tool("mcr03-x11-click.py", *args, "--move-only")
    elif verb == "key":
        # The helper moves the pointer before the key; X Y keeps a field focused.
        tool("mcr03-x11-key.py", args[0], *(args[1:3] or ["320", "240"]),
             "--hold-ms", "80")
    elif verb == "gamekey":
        tool("mcr03-x11-key.py", args[0], "320", "240", "--hold-ms",
             args[1] if len(args) > 1 else "150",
             "--sendinput-helper",
             str(SCRIPTS.parent / "raw/mcr03-win32-sendinput.exe.so"))
    elif verb == "keyshot":
        held = threading.Thread(target=execute, args=(["gamekey", args[0], args[1]],))
        held.start()
        time.sleep(int(args[1]) / 2000)
        shot(args[2])
        held.join()
    elif verb == "clickshots":
        clicker = threading.Thread(target=execute, args=(["click", args[0], args[1]],))
        clicker.start()
        raw = RUN / "drive-burst"
        for index in range(int(args[3])):
            subprocess.run(["import", "-window", "root", "-depth", "8",
                            f"ppm:{raw}-{args[2]}-{index:02d}.ppm"],
                           check=False, timeout=10)
        clicker.join()
    elif verb == "wait":
        time.sleep(float(args[0]))
    elif verb == "shot":
        shot(args[0])
    elif verb in ("dump", "poke"):
        # State-injected diagnostics; see mcr03-win32-memory.c.
        helper = str(SCRIPTS.parent / "raw/mcr03-win32-memory.exe.so")
        mode = ["dump", str(RUN / args[0])] if verb == "dump" else ["write", *args]
        result = subprocess.run(["wine", helper, *mode], check=False, timeout=90)
        print(f"{verb} status {result.returncode}", flush=True)
    elif verb == "spawn":
        spawn(args[0])
    elif verb == "raise":
        raise_desktop(args[0])
    elif verb == "quit":
        discard_spawned()
        subprocess.run(["wineserver", "-k"], check=False, timeout=10)
        raise SystemExit(0)
    else:
        print("unknown command", words)


def main():
    commands = RUN / "drive.cmd"
    done = 0
    started = time.monotonic()
    while True:
        text = commands.read_text() if commands.exists() else ""
        lines = text.split("\n")[:-1]
        if done >= len(lines):
            time.sleep(0.2)
            continue
        words = lines[done].split()
        done += 1
        if words:
            print(f"t={time.monotonic() - started:.1f} {' '.join(words)}", flush=True)
            execute(words)


if __name__ == "__main__":
    main()
