#!/usr/bin/env python3
"""Command-file input driver for run-mcr03-wine.sh --drive.

Runs inside the isolated Xvfb session only. Lines appended to
$MCR03_RUN_DIR/drive.cmd are executed in order:

    click X Y | move X Y | key NAME | gamekey NAME (Win32 SendInput)
    wait SECONDS | shot NAME | quit
    dump NAME | poke ADDRESS VALUE   (state-injected diagnostics only)

Captures are written to $MCR03_RUN_DIR/NAME.png (640x480 game area).
"""
import os
import subprocess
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


def execute(words):
    verb, args = words[0], words[1:]
    if verb == "click":
        tool("mcr03-x11-click.py", *args)
    elif verb == "move":
        tool("mcr03-x11-click.py", *args, "--move-only")
    elif verb == "key":
        tool("mcr03-x11-key.py", args[0], "320", "240", "--hold-ms", "80")
    elif verb == "gamekey":
        tool("mcr03-x11-key.py", args[0], "320", "240", "--hold-ms", "150",
             "--sendinput-helper",
             str(SCRIPTS.parent / "raw/mcr03-win32-sendinput.exe.so"))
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
    elif verb == "quit":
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
