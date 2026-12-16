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
    peer DESKTOP click X Y | peer DESKTOP held-click X Y | peer DESKTOP move X Y |
    peer DESKTOP shot NAME | peer DESKTOP refocus   (paired capture only;
                                       refocus needs --paired-split-displays)
    finish  (stop input driver after both games exit)
    dump NAME | poke ADDRESS VALUE   (state-injected diagnostics only)

Captures are written to $MCR03_RUN_DIR/NAME.png (640x480 game area).
"""
import ctypes
import ctypes.util
import os
import shutil
import re
import subprocess
import threading
import time
from pathlib import Path

from PIL import Image

SCRIPTS = Path(__file__).resolve().parent
RUN = Path(os.environ["MCR03_RUN_DIR"])


def display_env(peer=None):
    """With --paired-split-displays the guest has its own private Xvfb."""
    env = dict(os.environ)
    if peer == "guest" and env.get("MCR03_GUEST_DISPLAY"):
        env["DISPLAY"] = env["MCR03_GUEST_DISPLAY"]
        env["XAUTHORITY"] = env["MCR03_GUEST_XAUTHORITY"]
    return env


def tool(name, *args, peer=None):
    subprocess.run(["python3", str(SCRIPTS / name), *args], check=bool(os.environ.get("MCR03_PAIRED")),
                   timeout=60, env=display_env(peer))


def shot(name, peer=None):
    raw = RUN / "drive-shot.ppm"
    subprocess.run(["import", "-window", "root", "-depth", "8", f"ppm:{raw}"],
                   check=True, timeout=10, env=display_env(peer))
    with Image.open(raw) as image:
        scratch = RUN / "drive-shot.png"
        image.crop((0, 0, 640, 480)).save(scratch)
        scratch.replace(RUN / f"{name}.png")


def raise_desktop(name, refocus=False):
    """Raise the Wine virtual-desktop window of one game instance. With
    refocus, first move X focus to the root for 0.5 s, so the game sees a
    deactivation and a new activation (split displays only)."""
    x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    env = display_env(name)
    os.environ["XAUTHORITY"], saved = env["XAUTHORITY"], os.environ["XAUTHORITY"]
    try:
        display = ctypes.c_void_p(x11.XOpenDisplay(env["DISPLAY"].encode()))
    finally:
        os.environ["XAUTHORITY"] = saved
    if not display.value:
        raise RuntimeError("private display unavailable")
    root = ctypes.c_ulong(x11.XDefaultRootWindow(display))
    if refocus:
        x11.XSetInputFocus(display, root, 1, 0)
        x11.XSync(display, 0)
        time.sleep(.5)
    selected = None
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
            focus, revert = ctypes.c_ulong(), ctypes.c_int()
            x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert))
            if focus.value != window.value:
                x11.XCloseDisplay(display)
                raise RuntimeError(f"desktop {name} did not receive focus")
            selected = window.value
            print(f"raised {name}", flush=True)
            break
    else:
        print(f"no window for desktop {name}", flush=True)
    if children:
        x11.XFree(children)
    x11.XCloseDisplay(display)
    return selected


SPAWNED: dict[str, Path] = {}


def spawn(name):
    """Second game instance. The game allows one per Wine server, so it gets a
    throwaway copy of the prefix; it shares only the sandbox loopback."""
    if not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]{0,20}", name) or name in SPAWNED:
        raise ValueError("invalid or duplicate desktop")
    prefix = RUN / f"prefix-{name}"
    if os.environ.get("MCR03_PAIRED"):
        if name != "guest" or not (prefix / "system.reg").is_file():
            raise RuntimeError("expected pre-staged guest")
    else:
        if prefix.exists():
            raise ValueError("prefix already exists")
        subprocess.run(["cp", "-a", os.environ["WINEPREFIX"], str(prefix)],
                       check=True, timeout=120)
    SPAWNED[name] = prefix
    subprocess.Popen(["wine", "explorer", f"/desktop={name},640x480",
                      "Y:\\AsphaltDuell.exe", "/s:0"],
                     env={**display_env(name), "WINEPREFIX": str(prefix), "WINEDEBUG": "-all"},
                     stdout=subprocess.DEVNULL, stderr=(RUN / f"wine-{name}.log").open("ab"))


def discard_spawned():
    for prefix in SPAWNED.values():
        subprocess.run(["wineserver", "-k"], check=False, timeout=20,
                       env={**os.environ, "WINEPREFIX": str(prefix)})
        shutil.rmtree(prefix, ignore_errors=True)


def game_pids():
    # Only PID-namespace members are visible. Wine explorer may stay alive
    # after Main / Quit while dplaysvr.exe holds its own desktop open.
    games = []
    for comm in Path("/proc").glob("[0-9]*/comm"):
        try:
            if comm.read_text().strip().lower() == "asphaltduell.ex":
                games.append(int(comm.parent.name))
        except ProcessLookupError:
            continue
        except FileNotFoundError:
            continue
    return sorted(games)


def execute(words):
    verb, args = words[0], words[1:]
    if os.environ.get("MCR03_PAIRED"):
        if verb == "peer":
            name, action, *values = args
            if name not in ("mcr03", "guest"):
                raise ValueError("unknown peer")
            refocus = action == "refocus" and not values and bool(os.environ.get("MCR03_GUEST_DISPLAY"))
            window = raise_desktop(name, refocus)
            if window is None:
                raise RuntimeError(f"missing {name} desktop")
            if refocus:
                return
            os.environ["MCR03_EXPECT_WINDOW"] = hex(window)
            if action == "shot" and len(values) == 1 and re.fullmatch(r"[a-zA-Z0-9_-]+", values[0]):
                # Wait for the newly raised Wine desktop to repaint. A focus
                # change alone may still leave the previous surface visible.
                time.sleep(.3)
                shot(f"{name}/{values[0]}", name)
            elif action == "click" and len(values) == 2:
                tool("mcr03-x11-click.py", *values, peer=name)
            elif action == "move" and len(values) == 2:
                tool("mcr03-x11-click.py", *values, "--move-only", peer=name)
            elif action == "held-click" and len(values) == 2:
                tool("mcr03-x11-click.py", *values, "--held-click", peer=name)
            elif action == "escape" and not values:
                tool("mcr03-x11-key.py", "Escape", "320", "240", "--hold-ms", "180", peer=name)
            elif action == "key" and len(values) == 1 and re.fullmatch(r"[A-Z]|Enter", values[0]):
                tool("mcr03-x11-key.py", values[0], "320", "240", "--hold-ms", "80", peer=name)
            else:
                raise ValueError("invalid paired input")
            return
        if words == ["games"]:
            print("games", *game_pids(), flush=True)
            return
        if words == ["finish"]:
            if game_pids():
                raise RuntimeError("game process still running")
            (RUN / "games-exited").touch()
            discard_spawned()
            subprocess.run(["wineserver", "-k"], check=False, timeout=10)
            raise SystemExit(0)
        if (words not in (["quit"], ["spawn", "guest"]) and
                words not in (["raise", "guest"], ["raise", "mcr03"])):
            raise ValueError("unsupported paired command")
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
            if os.environ.get("MCR03_PAIRED"):
                print(f"completed {done}", flush=True)


if __name__ == "__main__":
    try:
        main()
    except Exception:
        if os.environ.get("MCR03_PAIRED"):
            discard_spawned()
            subprocess.run(["wineserver", "-k"], check=False, timeout=10)
        raise
