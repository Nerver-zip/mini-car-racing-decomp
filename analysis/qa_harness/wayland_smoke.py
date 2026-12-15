"""Normal keyboard and pointer routes on a fresh two-output headless Sway.

Requires Sway (wlroots headless + pixman), wtype, grim and Pillow. No host
session is reused. The game writes only a disposable driver profile.
"""
import argparse
import contextlib
import datetime
import json
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import time

from .championship_smoke import ROOT, scenario, sha256_bytes
from .window_trace import verify_handoffs


MODES = ("trial", "versus", "deathmatch", "capture", "keep", "single", "local")
FUN = {"deathmatch": 96, "capture": 126, "keep": 156}
CONFIG = """
xwayland disable
output HEADLESS-1 mode 1280x720 position 0 0
output HEADLESS-2 mode 1440x900 position 1280 0 scale {right_scale}
default_border none
default_floating_border none
focus_follows_mouse no
for_window [app_id=".*"] floating enable
"""


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


def wait(probe, why, process, timeout=25):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        check(process.poll() is None, f"process exited while waiting for {why}")
        value = probe()
        if value:
            return value
        time.sleep(0.05)
    raise TimeoutError(why)


@contextlib.contextmanager
def child(args, env, log):
    with log.open("wb") as output:
        p = subprocess.Popen(args, env=env, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT)
        try:
            yield p
        finally:
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()


def message(env, command):
    args = ["-t", command] if command.startswith("get_") else [command]
    reply = subprocess.run(["swaymsg", "-r", *args], env=env, timeout=5, capture_output=True)
    check(reply.returncode == 0, f"{command} failed {reply.stdout} {reply.stderr}")
    result = json.loads(reply.stdout)
    if len(args) == 1:
        check(all(row["success"] for row in result), f"compositor refused {command}")
    return result


class Pointer:
    """Minimal zwlr_virtual_pointer_v1 client on the test compositor only."""

    def __init__(self, sock, extent):
        self.sock = sock
        self.extent = extent
        # wl_display.get_registry, then sync to delimit the initial globals.
        self.send(1, 1, struct.pack("=I", 2))
        self.send(1, 0, struct.pack("=I", 3))
        manager = b"zwlr_virtual_pointer_manager_v1\0"
        found = False
        while True:
            obj, header = struct.unpack("=II", sock.recv(8, socket.MSG_WAITALL))
            data = sock.recv((header >> 16) - 8, socket.MSG_WAITALL)
            if obj == 3:
                break
            if obj == 2 and data[8:8+len(manager)] == manager:
                # Bind version 1 and create a pointer for the default seat.
                self.send(2, 0, data[:-4] + struct.pack("=II", 1, 4))
                self.send(4, 0, struct.pack("=II", 0, 5))
                found = True
        check(found, "private compositor has no virtual pointer manager")

    def send(self, obj, opcode, body=b""):
        self.sock.sendall(struct.pack("=II", obj, (8+len(body)) << 16 | opcode) + body)

    def click(self, x, y):
        def frame(opcode, *args):
            now = int(time.monotonic() * 1000) & 0xffffffff
            self.send(5, opcode, struct.pack("=I" + "I"*len(args), now, *args))
            self.send(5, 4)
            time.sleep(0.10)
        frame(1, x, y, *self.extent)
        for pressed in (1, 0):
            frame(2, 0x110, pressed)


@contextlib.contextmanager
def compositor(out, right_scale=1):
    with tempfile.TemporaryDirectory(prefix="mcr-display-") as temp, contextlib.ExitStack() as stack:
        runtime = Path(temp)
        config = out / "sway.conf"
        config.write_text(CONFIG.format(right_scale=right_scale))
        # Whitelist values. Even a failed start cannot contact a host compositor,
        # use its IPC socket or fall back to an existing X server.
        env = dict(PATH=os.environ["PATH"], HOME=temp, XDG_RUNTIME_DIR=temp,
                   WLR_BACKENDS="headless", WLR_HEADLESS_OUTPUTS="2", WLR_RENDERER="pixman",
                   LIBGL_ALWAYS_SOFTWARE="1", SDL_VIDEO_DRIVER="wayland", SDL_AUDIO_DRIVER="dummy")
        server = stack.enter_context(child(["sway", "-c", config], env, out / "sway.log"))
        ipc = wait(lambda: next(runtime.glob(f"sway-ipc.*.{server.pid}.sock"), None),
                   "private IPC socket", server)
        display = wait(lambda: next((p for p in runtime.glob("wayland-*") if p.is_socket()), None),
                       "private Wayland socket", server)
        check(ipc.is_socket() and ipc.parent == display.parent == runtime, "bad private sockets")
        env.update(SWAYSOCK=str(ipc), WAYLAND_DISPLAY=display.name)
        outputs = message(env, "get_outputs")
        check({o["name"]: o["scale"] for o in outputs} == {"HEADLESS-1": 1, "HEADLESS-2": right_scale},
              "unexpected outputs or scale")
        rectangles = [o["rect"] for o in outputs]
        extent = (max(r["x"] + r["width"] for r in rectangles),
                  max(r["y"] + r["height"] for r in rectangles))
        (out / "outputs.json").write_text(json.dumps(outputs, indent=2))
        sock = stack.enter_context(socket.socket(socket.AF_UNIX))
        sock.settimeout(5)
        sock.connect(str(display))
        pointer = Pointer(sock, extent)
        # Keep the seat keyboard capability while the short key commands run.
        stack.enter_context(child(["wtype", "-s", "3600000"], env, out / "keyboard.log"))
        wait(lambda: message(env, "get_seats")[0]["capabilities"] & 3 == 3, "private input", server)
        yield env, pointer


def views(node, output=None, workspace=None):
    if node["type"] == "output":
        output = node["name"]
    if node["type"] == "workspace":
        workspace = node["name"]
    if node.get("pid"):
        yield dict(id=node["id"], pid=node["pid"], output=output, workspace=workspace,
                   rect=node["rect"], focus=node["focused"], fullscreen=node["fullscreen_mode"])
    for part in node["nodes"] + node["floating_nodes"]:
        yield from views(part, output, workspace)


class Route:
    def __init__(self, mode, env, pointer, out, process):
        self.mode, self.env, self.pointer = mode, env, pointer
        self.out, self.process = out, process
        self.baseline = None
        self.states = out / "states.txt"
        self.log = out / "process.log"

    def window(self):
        windows = list(views(message(self.env, "get_tree")))
        check(len(windows) == 1, f"expected one top level, saw {windows}")
        current = windows[0]
        check(current["pid"] == self.process.pid and current["focus"], f"lost focus {current}")
        if self.baseline:
            check(current == self.baseline, f"unexpected window change {self.baseline} -> {current}")
        return current

    def key(self, key, ms=70):
        self.window()
        subprocess.run(["wtype", "-P", key, "-s", str(ms), "-p", key],
                       env=self.env, check=True, timeout=8)

    def click(self, x, y, state=None):
        rect = self.window()["rect"]
        scale = min(rect["width"]/640, rect["height"]/480)
        pos = (round(rect["x"] + rect["width"]/2 + (x-320)*scale),
               round(rect["y"] + rect["height"]/2 + (y-240)*scale))
        n = len(self.states.read_text().splitlines())
        self.pointer.click(*pos)
        if state:
            self.state(state, n)

    def state(self, expected, n=0):
        def reached():
            if not self.states.exists():
                return False
            return any(line.startswith(expected + " ") for line in self.states.read_text().splitlines()[n:])
        wait(reached, expected, self.process)
        self.window()

    def event(self, text, n):
        wait(lambda: self.log.read_text().count(text) > n, text, self.process, timeout=60)
        self.window()

    def capture(self, tag):
        from PIL import Image
        rect = self.window()["rect"]
        area = "{x},{y} {width}x{height}".format(**rect)
        path = self.out / (tag + ".png")
        time.sleep(.35)
        subprocess.run(["grim", "-s", "1", "-g", area, path], check=True, timeout=8, env=self.env)
        with Image.open(path) as image:
            check(image.size == (rect["width"], rect["height"]) and image.entropy() > 3,
                  f"blank or mis-sized {tag}")
        return path

    def setup(self):
        self.key("Escape")
        self.state("main_menu")
        if self.mode in ("trial", "single"):
            self.click(82, 111, "driver_picker")
            self.click(90, 398, "single_player_setup")
            if self.mode == "trial":
                self.click(530, 410, "single_player_setup")
        else:
            self.click(82, 155, "multiplayer_entry")
            self.click(78, 399, "split_screen")
            self.click(90 if self.mode == "local" else 319 if self.mode == "versus" else 531,
                       411, "split_screen")
        if self.mode == "trial":
            self.click(444, 449, "vehicle_selector")
            self.click(440, 430, "course_selector")
            return
        if self.mode in FUN:
            self.click(444, 449, "fun_options")
            self.click(319, FUN[self.mode], "fun_options")
        elif self.mode == "versus":
            self.click(444, 449, "versus_options")
            self.click(486, 234, "versus_options")
        else:
            self.click(444, 449, "championship_options")
            self.click(320, 190, "championship_options")
        self.click(245, 301, "vehicle_selector")
        for seat in range(4 if self.mode == "local" else 1):
            if seat:
                self.click(55, 440, "vehicle_selector")
            self.click(440, 432, "championship_menu")

    def launch(self, *, missing_script=None):
        if self.mode == "local":
            # Buying the last car leaves its owner on screen. After a
            # settlement the first driver gets the next turn.
            turn = int(self.states.read_text().splitlines()[-1].split()[1])
            for _ in range(turn, 3):
                self.click(55, 440, "championship_menu")
        if self.mode == "versus" or self.mode in FUN:
            if self.states.read_text().splitlines()[-1].startswith("championship_menu "):
                self.click(55, 440, "course_selector")
        event = "could not open QA input script" if missing_script else "original_drive_controls="
        n = self.log.read_text().count(event)
        state_start = len(self.states.read_text().splitlines())
        start = (55, 440) if self.mode in ("single", "local") else (444, 449)
        self.click(*start)
        self.event(event, n)
        if missing_script:
            self.state("championship_menu" if self.mode in ("single", "local") else "course_selector",
                       state_start)
            self.capture("recovered")
            missing_script.write_text("0 1 0\n")

    def pause(self, cancel):
        n = self.log.read_text().count("race_box_open")
        self.key("Escape")
        self.event("race_box_open", n)
        if cancel:
            self.key("Up")
        self.key("Return")
        self.event("race_box activated=", n)

    def leave(self):
        n = len(self.states.read_text().splitlines())
        self.pause(True)
        if self.mode == "trial":
            self.state("course_selector", n)
            return
        self.state("race_results", n)
        self.click(319, 386, "overall_rating")
        self.click(319, 386, "course_selector" if self.mode in FUN else "championship_menu")

    def run(self, rounds, missing_script):
        wait(lambda: list(views(message(self.env, "get_tree"))), "map", self.process)
        time.sleep(1)
        self.setup()
        first = self.window()
        target = "HEADLESS-2" if first["output"] == "HEADLESS-1" else "HEADLESS-1"
        message(self.env, f"[con_id={first['id']}] move container to output {target}, focus, resize set 800 540")
        time.sleep(.6)
        placed = self.window()
        check(placed["output"] == target and placed["rect"]["width"] == 800, "move or resize refused")
        if missing_script:
            self.baseline = placed
            self.launch(missing_script=missing_script)
        for i in range(rounds):
            self.baseline = None
            message(self.env, "fullscreen " + ("enable" if i % 2 else "disable"))
            time.sleep(.6)
            self.baseline = self.window()
            check(self.baseline["id"] == first["id"] and self.baseline["output"] == target and
                  self.baseline["fullscreen"] == i % 2, "lost native window on fullscreen change")
            if i % 2 == 0:
                check(self.baseline == placed, "lost windowed placement")
            print(self.mode, i+1, self.baseline, flush=True)
            self.launch()
            self.capture(f"race{i+1}")
            self.pause(False)
            self.leave()
            self.capture(f"return{i+1}")
        self.launch()
        self.capture("last-race")
        message(self.env, "kill")
        check(self.process.wait(timeout=12) == 0, "unclean shutdown")
        launches = rounds + 1 + int(bool(missing_script))
        identity = verify_handoffs(self.log.read_text(), launches)
        return dict(mode=self.mode, launches=launches, recovered=bool(missing_script),
                    window=placed, ids=identity)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=(*MODES, "all"), default="all")
    parser.add_argument("--exe", type=Path, default=ROOT/"build/release/mini-car-racing")
    parser.add_argument("--rounds", type=int, default=3, choices=range(1, 10))
    parser.add_argument("--mixed-scale", action="store_true",
                        help="run with the second virtual output at 150 percent scale")
    parser.add_argument("--failed-launch", action="store_true",
                        help="fail the first launch with a missing private QA file, then retry")
    args = parser.parse_args()
    for tool in ("sway", "swaymsg", "wtype", "grim", "stdbuf"):
        check(shutil.which(tool), f"missing {tool}")
    out = ROOT/"analysis/raw/mcr15/wayland"/datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    out.mkdir(parents=True)
    print(out, flush=True)
    exe = args.exe.resolve(strict=True)
    with compositor(out, right_scale=1.5 if args.mixed_scale else 1) as (env, pointer):
        for mode in MODES if args.mode == "all" else [args.mode]:
            stage = out / mode
            stage.mkdir()
            profile = stage/"driver.ini"
            seats = 4 if mode == "local" else 1
            profile.write_bytes(scenario.seeded_profile(dict(
                drivers=[[name, i] for i, name in enumerate(["Alpha", "Bravo", "Charlie", "Delta"][:seats])],
                players=list(range(seats)), bindings=[[0, 1, 0x13]])))
            options = dict(env, MCR_FRONTEND_STATE_LOG=str(stage/"states.txt"), MCR_WINDOW_TRACE="1",
                           MCR_QA_RACE_BOX_LOG="1", MCR_QA_VERSUS_LOG="1", MCR_QA_VERSUS_MOTION="1")
            script = None
            if args.failed_launch:
                script = stage / "missing.txt"
                options.update(MCR_QA_INPUT_SCRIPT=str(script), MCR_QA_INPUT_PACED="1")
            with child(["stdbuf", "-oL", exe, "--profile", profile], options, stage/"process.log") as game:
                summary = Route(mode, env, pointer, stage, game).run(args.rounds, script)
            summary["sha256"] = sha256_bytes(exe.read_bytes())
            (stage/"report.json").write_text(json.dumps(summary, indent=2))
            print("PASS", mode, flush=True)


if __name__ == "__main__":
    main()
