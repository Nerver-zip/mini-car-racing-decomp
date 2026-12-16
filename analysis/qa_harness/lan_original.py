"""Bounded two-instance observations on the canonical private DirectPlay runner.

Run as python3 -m analysis.qa_harness.lan_original lobby. The caller never
connects to an X server. The existing isolated driver owns all X11 interaction.
"""
import argparse
from contextlib import nullcontext
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
RUNS = ROOT / "analysis/raw/runtime-traces/mcr03/followup"
HOST, GUEST = "mcr03", "guest"
# SHA-256 prefixes of bright caption masks in the uninstrumented 640x480
# English run. Exclude cursors, changing names and animated backgrounds.
CAPTIONS = {
    "game_over": ((195, 336, 448, 357), "49de5fc662c986a6a1c3"),
    "out_echo": ((241, 368, 387, 386), "22884d10690e1077ade2"),
    "out_alpha": ((241, 368, 387, 386), "b643cb5b4ea016f635de"),
    "championship": ((228, 105, 405, 130), "9a8a81cb9e978da3775f"),
    "champ_host": ((192, 287, 288, 306), "b1fc7407e1b274ed04ab"),
    "champ_guest": ((192, 287, 288, 306), "d68334e72457a9eefb36"),
    "champ_ready": ((192, 287, 288, 306), "0c96936422f22cf620d5"),
    "alpha1700": ((169, 106, 260, 125), "0d899e4d3d3d63f14837"),
    "echo1500": ((169, 106, 260, 125), "e5eafdf6037f87a23064"),
    "league_a": ((169, 134, 260, 196), "ea4e9f234f24011ff969"),
    "money11500": ((520, 143, 593, 163), "8d07b0d57a5b95f4971e"),
    "fun": ((261, 12, 354, 33), "4a653929a2aa82d118ec"),
    "fun_host": ((197, 289, 291, 306), "1a9cb44bb1f0f5c30e33"),
    "fun_active": ((197, 289, 291, 306), "905aec11723163b13665"),
    "fun_guest": ((197, 289, 291, 306), "e2524d150f570a5a68bc"),
    "minute": ((297, 201, 413, 217), "b99b3c775eb694d74cfb"),
    "arena": ((445, 61, 514, 81), "d98f14b49ba791978765"),
    "paid200": ((168, 105, 251, 129), "e597ef037ca6e23b0d37"),
    "paid0": ((168, 105, 251, 129), "0a3df4ff7b0d17070811"),
    "main": ((36, 99, 138, 120), "e57349d8028061ad64a9"),
    "local": ((20, 85, 155, 106), "562f7f1432c8ada90bf4"),
    "dropdown": ((28, 338, 119, 353), "66920ee5f300bf0d4dae"),
    "tcp": ((29, 303, 110, 319), "417460f741ac0b1054ee"),
    "list": ((79, 114, 164, 140), "f3ac3bf7ec13d1bb05f8"),
    "available": ((192, 389, 252, 406), "80fcbed90702dcd01af8"),
    "lobby": ((440, 12, 520, 32), "80a4924337fcee95437e"),
    "kick": ((13, 102, 57, 123), "8e5df0d506a0d725051b"),
    "blocked": ((408, 439, 466, 447), "7c4c2b940c41426e36a4"),
    "ok": ((408, 439, 466, 447), "9855860d1d0dc1cce8dd"),
    "ready": ((408, 439, 466, 447), "96d18baec767d3eb9546"),
    "modes": ((254, 402, 376, 420), "bf72f10d69c54090dcbb"),
    "confirm": ((248, 188, 389, 219), "8573f00df0b41a1d4b7f"),
    "host_quit": ((200, 192, 437, 219), "7fc24469cae89364f888"),
    "kick_echo": ((216, 183, 423, 220), "527f217a2710fa02c3c1"),
    "chat_empty": ((267, 345, 373, 358), "54f00a03b818cb0dae25"),
    "chat_q": ((85, 368, 94, 383), "0fbdd390c6c4897ba609"),
    "chat_qw": ((85, 368, 102, 383), "05d7f23db609e3f1fea6"),
    "chat_sent": ((267, 345, 373, 358), "20888d055a95dccec6e0"),
    "kicked": ((179, 190, 456, 216), "c7d20f7a3ffbae4ead86"),
    "versus": ((240, 18, 398, 44), "cca4d4a76274d5a90b4b"),
    "editable": ((226, 291, 268, 309), "ca873dd5f3ee2dcc2bce"),
    "readonly": ((226, 291, 268, 309), "dfae75e86c3e349de212"),
    "laps1": ((252, 192, 325, 208), "21c47637817f3956a740"),
    "cpu0": ((255, 223, 325, 241), "86442b19b76149b4c6b4"),
    "cpu6": ((255, 223, 325, 241), "527396308467c8cbc7ea"),
    "money55": ((255, 258, 325, 275), "eb8bdd46506852d63e87"),
    "choose": ((397, 28, 540, 47), "9ed6b6207ffc872efa89"),
    "micro": ((452, 334, 530, 351), "936a4feafa10a81f6de0"),
    "small": ((452, 334, 530, 351), "b84d5af803c7100289a8"),
    "garage": ((403, 21, 533, 43), "af8c9d24de0841fdc509"),
    "budget55": ((264, 243, 345, 270), "d80874aee9a0a005982d"),
    "one_point": ((264, 195, 336, 219), "f9d1d76ea7598c0617a0"),
    "item0": ((31, 40, 119, 61), "029803a7b6aa9c7e6491"),
    "item1": ((31, 40, 119, 61), "48344009bcfb80bd65be"),
    "item2": ((31, 40, 119, 61), "e35c5ab2c232a5ed38c4"),
    "item3": ((31, 40, 119, 61), "0f4592beb779ac591555"),
    "item4": ((31, 40, 119, 61), "1c18e04b98b029410311"),
    "item5": ((31, 40, 119, 61), "6a11601e5b4eefd2a5e0"),
    "equipment": ((297, 347, 504, 367), "81e870de7799716488d1"),
    "paid_micro": ((169, 106, 260, 125), "e1509fb8e97ea2b42641"),
    "paid_small": ((169, 106, 260, 125), "ad914873d34558e250e2"),
    "quit_game": ((410, 396, 505, 414), "8202bcc9c5e74d9c01e3"),
    "leave_wait": ((410, 396, 505, 414), "6f20e42935b4126bcdfb"),
    "quit_race": ((410, 396, 505, 414), "343e0fdec673a5f9c432"),
    "leave_game": ((410, 396, 505, 414), "2fdc54ea860dec4a4a6d"),
    "course": ((424, 22, 571, 44), "b8313146d3c1d5a88c45"),
    "disabled": ((421, 439, 464, 455), "334e61fade598d87a358"),
    "select": ((421, 439, 464, 455), "e6c31e3c493296efa1e0"),
    "paused": ((154, 396, 205, 414), "18ab23ec73d7d9205e40"),
    "resume": ((154, 396, 205, 405), "c05c490451b9534ff667"),
    "resume_idle": ((154, 396, 205, 405), "833e6f9d2f98553cbbd8"),
    "resume_ready": ((135, 396, 209, 414), "85b9daeb1a1c6635694d"),
    "echo_surrender": ((228, 345, 416, 359), "0e5e66dfca748e8a026c"),
    "bravo_surrender": ((228, 345, 416, 359), "a4fa088f633237d98c73"),
    "bravo_msg": ((192, 355, 352, 371), "598b772a18368d0bfede"),
    "alpha_surrender": ((228, 345, 416, 359), "e77814d467c28a441921"),
    "results": ((254, 63, 383, 84), "b98f1566f9a02a85725b"),
    "rating": ((254, 46, 384, 71), "ccd0f288bf9146904d56"),
    "echo_left": ((228, 345, 416, 359), "b665acc768a400284f3b"),
    "surrender": ((92, 68, 168, 84), "5d5d833f32504256c272"),
}


def kick_buttons(image):
    # Original lobby rows can change order even with the same two profiles.
    grey = image.convert("L")
    _, expected = CAPTIONS["kick"]
    for x in (0, 324):
        for y in (0, 34, 68, 102):
            data = grey.crop((x + 13, y + 102, x + 57, y + 123)).point(
                lambda v: 255 if v >= 207 else 0).tobytes()
            if hashlib.sha256(data).hexdigest()[:20] == expected:
                yield (x + 32, y + 112)


def surrender_rows(image):
    grey = image.convert("L")
    for offset in range(0, 200, 25):
        data = grey.crop((92, 68+offset, 168, 84+offset)).point(
            lambda v: 255 if v >= 207 else 0).tobytes()
        if hashlib.sha256(data).hexdigest()[:20] == CAPTIONS["surrender"][1]:
            yield 75 + offset


def surrender_y(image):
    return next(surrender_rows(image), None)


def matches(image, labels):
    grey = image.convert("L")
    for label in labels.split():
        if label == "kick":
            if not any(kick_buttons(image)):
                return False
            continue
        if label == "surrender":
            if not surrender_y(image):
                return False
            continue
        if label == "quad_hud":
            # See MCR-15-VIEWS. Avoid the shared minimap over the crossing.
            if (sum(v == 0 for v in grey.crop((320, 45, 321, 165)).get_flattened_data()) < 100 or
                    sum(v == 0 for v in grey.crop((64, 240, 224, 241)).get_flattened_data()) < 140 or
                    any(grey.crop((x, y, x+280, y+190)).getextrema()[1] < 195
                        for x in (15, 345) for y in (24, 246)) or
                    matches(image, "quit_race") or matches(image, "leave_game")):
                return False
            continue
        if label == "split_hud":
            white = sum(v > 248 for v in grey.crop((7, 20, 40, 39)).get_flattened_data())
            edge = image.crop((0, 0, 3, 18)).tobytes()
            if (white < 80 or hashlib.sha256(edge).hexdigest()[:20] != "fe7009805dd20e6a5cbe"
                    or not matches(image, "arena_hud")):
                return False
            continue
        if label == "armed_hud":
            # A purchased item occupies the left edge of the health frame.
            for box, expected in (((0, 462, 3, 478), "310784a929cb5f383098"),
                                  ((635, 462, 640, 478), "5f9a916a2a19869cd6fa")):
                if hashlib.sha256(image.crop(box).tobytes()).hexdigest()[:20] != expected:
                    return False
            if any(matches(image, name) for name in ("quit_race", "leave_game", "confirm")):
                return False
            continue
        if label in ("lap", "arena_hud"):
            # A1 HUD. White LAP over moving scenery and the health frame.
            # Damage changes the fill even in an unattended session.
            white = sum(v > 248 for v in grey.crop((7, 0, 40, 19)).get_flattened_data())
            edge = image.crop((0, 462, 3, 478)).tobytes()
            if ((label == "lap" and white < 80) or hashlib.sha256(edge).hexdigest()[:20] != "3c4d59234e209151838e"
                    or matches(image, "quit_race") or matches(image, "leave_game") or matches(image, "confirm")):
                return False
            continue
        box, expected = CAPTIONS[label]
        data = grey.crop(box).point(lambda v: 255 if v >= 207 else 0).tobytes()
        if label == "ok" and 20 <= data.count(255) <= 45:
            continue
        if hashlib.sha256(data).hexdigest()[:20] != expected:
            return False
    return True


def append(path, line):
    with path.open("a") as stream:
        print(line, file=stream)


class Pair:
    def __init__(self, run, process, deadline):
        self.run, self.process, self.deadline = run, process, deadline
        self.log = run / "drive.log"
        self.index = 0
        self.states = {}
        self.split = False

    def check(self, until, reason):
        if self.process.poll() is not None or time.monotonic() >= min(until, self.deadline):
            raise RuntimeError(f"runner stopped or timed out waiting for {reason} in {self.run}")

    def command(self, line, timeout=15):
        self.index += 1
        append(self.run / "drive.cmd", line)
        until = time.monotonic() + timeout
        while True:
            self.check(until, line)
            if self.log.exists():
                log = self.log.read_text(errors="replace")
                if "Traceback" in log or "Error:" in log:
                    raise RuntimeError(log[-1000:])
                if log.endswith(f"completed {self.index}\n"):
                    return log.splitlines()[-2]
            time.sleep(.04)

    def desktop(self, peer, visible=True):
        until = time.monotonic() + 120
        expected = f"raised {peer}" if visible else f"no window for desktop {peer}"
        while self.command(f"raise {peer}") != expected:
            self.check(until, expected)
            time.sleep(.35)

    def shot(self, peer):
        from PIL import Image
        stem = f"frame-{self.index + 1:04d}"
        self.command(f"peer {peer} shot {stem}")
        path = self.run / peer / (stem + ".png")
        with Image.open(path) as image:
            return path, image.convert("RGB")

    def expect(self, peer, labels, timeout=30):
        until = time.monotonic() + timeout
        while True:
            self.check(until, f"{peer} {labels}")
            path, image = self.shot(peer)
            if matches(image, labels):
                record = {"expected": labels, "step": self.index, "frame": path.name,
                          "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
                append(self.run / peer / "screens.jsonl", json.dumps(record))
                self.states[peer] = labels
                print(peer, labels, path.name, flush=True)
                return image
            time.sleep(.2)

    def action(self, peer, command):
        append(self.run / peer / "inputs.jsonl", json.dumps(
            {"step": self.index + 1, "command": command, "before": self.states.copy()}))
        self.command(f"peer {peer} {command}")

    def click(self, peer, xy, after, delay=.38):
        before = self.states.get(peer)
        self.action(peer, "click %s %s" % xy)
        time.sleep(delay)
        # Wine can miss a press on the exit confirmation under load.
        # Retry Yes once with a longer dwell, after rechecking the modal.
        if before == "confirm" and after == "main" and xy == (231, 299):
            _, image = self.shot(peer)
            if matches(image, "confirm"):
                self.expect(peer, "confirm", 4)
                self.action(peer, "held-click 231 299")
        return self.expect(peer, after)

    def browse(self, peer):
        self.desktop(peer)
        # Background click skips the trailer. Black startup frames are not a gate.
        until = time.monotonic() + 35
        while True:
            self.check(until, "visible trailer or main menu")
            _, image = self.shot(peer)
            if matches(image, "main"):
                self.expect(peer, "main")
                break
            if image.convert("L").getextrema()[1] > 120:
                self.click(peer, (320, 240), "main", .95)
                break
            time.sleep(.4)
        self.click(peer, (80, 154), "local")
        self.click(peer, (80, 312), "dropdown")
        self.click(peer, (80, 347), "tcp")
        self.click(peer, (80, 401), "list" if peer == HOST else "list available", 1.8)

    def join(self):
        self.browse(HOST)
        self.click(HOST, (370, 396), "lobby modes ok", 2)
        self.command("spawn guest", timeout=120)
        self.browse(GUEST)
        self.expect(HOST, "lobby modes ok")
        self.click(GUEST, (220, 396), "lobby ready", 1.2)
        self.expect(HOST, "lobby modes kick blocked")

    def ready(self):
        self.click(GUEST, (441, 448), "lobby blocked")
        self.expect(HOST, "lobby modes kick ok")

    def quit_lobby(self):
        self.click(HOST, (565, 448), "confirm")
        self.expect(GUEST, "lobby blocked")
        self.click(HOST, (231, 299), "main", 1.5)
        self.expect(GUEST, "host_quit")
        self.click(GUEST, (320, 292), "main")

    def close(self):
        games = self.command("games").split()[1:]
        if len(games) != 2:
            raise RuntimeError("expected two game processes before Quit")
        for peer in (GUEST, HOST):
            self.expect(peer, "main")
            self.action(peer, "click 80 410")
            until = time.monotonic() + 20
            while True:
                current = self.command("games").split()[1:]
                if set(current) < set(games) and len(current) == len(games) - 1:
                    games = current
                    break
                self.check(until, "application exit " + peer)
                time.sleep(.4)
        append(self.run / "drive.cmd", "finish")


def start_round(pair, again=False):
    first, second = (GUEST, HOST) if again else (HOST, GUEST)
    pair.click(first, (55, 440), "leave_wait" if again else "quit_game")
    pair.expect(second, "garage")
    pair.click(second, (55, 440), "course " + ("select" if again else "disabled"))
    pair.expect(first, "course " + ("disabled" if again else "select"))
    pair.action(HOST, "click 442 449")
    time.sleep(4)
    for peer, seats in zip((HOST, GUEST), pair.seats, strict=True):
        pair.expect(peer, {"1": "lap", "2": "split_hud", "4": "quad_hud"}[seats])


def pause(pair, peer):
    pair.action(peer, "escape")
    host = pair.expect(HOST, "quit_race paused surrender")
    guest = pair.expect(GUEST, "leave_game surrender")
    # The guest can be several committed ticks ahead when the panel opens.
    for name in (HOST, GUEST):
        path = pair.run / name / "lan.bin"
        if path.exists():
            before = path.stat().st_size
            time.sleep(.5)
            if path.stat().st_size != before:
                raise RuntimeError(f"network loop still advancing under panel on {name}")
    return host, guest


def resume(pair):
    pair.click(GUEST, (171, 405), "leave_game")
    if pair.split:
        # The resume mask includes the hovered Ok. One shared display left
        # the host pointer there after the guest's click.
        pair.action(HOST, "move 171 405")
    pair.expect(HOST, "quit_race resume")
    pair.action(HOST, "click 171 405")


def full_grid(pair):
    for peer in (HOST, GUEST):
        for turn in range(1, 4):
            pair.click(peer, (55, 440), "choose micro", 1.6)
            pair.click(peer, (439, 432), "garage paid_micro", 1.5)
    start_round(pair)
    images = pause(pair, GUEST)
    seen = []
    for peer, image, panel in zip((HOST, GUEST), images, ("quit_race", "leave_game"), strict=True):
        local = list(surrender_rows(image))
        if len(local) != 4:
            raise RuntimeError("expected four independent surrender buttons")
        seen.extend(local)
        for y in local:
            pair.click(peer, (130, y), panel)
    if sorted(seen) != list(range(75, 251, 25)):
        raise RuntimeError("missing or crossed driver row")
    resume(pair)
    for peer in (GUEST, HOST):
        pair.expect(peer, "results")
        pair.click(peer, (315, 387), "rating")
        pair.click(peer, (315, 387), "garage", 1.5)
        for turn in range(1, 4):
            pair.click(peer, (55, 440), "garage", 1.5)
    start_round(pair, again=True)
    pause(pair, HOST)
    pair.click(HOST, (450, 405), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)
    pair.expect(GUEST, "host_quit")
    pair.click(GUEST, (320, 292), "main")


def second_seat(pair):
    pair.click(HOST, (55, 440), "choose micro", 1.7)
    pair.click(HOST, (439, 432), "garage paid_micro", 1.5)
    start_round(pair)
    host, guest = pause(pair, GUEST)
    first, second = surrender_rows(host)
    echo, = surrender_rows(guest)
    pair.click(HOST, (130, second), "quit_race bravo_surrender")
    pair.expect(GUEST, "leave_game bravo_surrender")
    resume(pair)
    time.sleep(2)
    pair.expect(HOST, "split_hud")
    pair.expect(GUEST, "lap")
    host, guest = pause(pair, HOST)
    if list(surrender_rows(host)) != [first] or list(surrender_rows(guest)) != [echo]:
        raise RuntimeError("retired driver still offered")
    pair.click(GUEST, (130, echo), "leave_game echo_surrender")
    pair.expect(HOST, "quit_race echo_surrender")
    pair.click(HOST, (130, first), "quit_race alpha_surrender")
    pair.expect(GUEST, "leave_game alpha_surrender")
    resume(pair)
    for peer in (GUEST, HOST):
        pair.expect(peer, "results")
        pair.click(peer, (315, 387), "rating")
        pair.click(peer, (315, 387), "garage", 1.5)
    pair.click(HOST, (55, 440), "garage", 1.5)
    pair.click(HOST, (200, 388), "garage bravo_msg")
    pair.expect(GUEST, "garage bravo_msg")
    start_round(pair)
    pair.action(GUEST, "escape")
    pair.expect(GUEST, "leave_game surrender")
    host = pair.expect(HOST, "quit_race paused surrender")
    if list(surrender_rows(host)) != [first, second]:
        raise RuntimeError("missing second driver on rematch")
    pair.click(HOST, (450, 405), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)
    pair.expect(GUEST, "host_quit")
    pair.click(GUEST, (320, 292), "main")


def versus(pair, name):
    pair.click(HOST, (319, 411), "lobby kick ok")
    pair.expect(GUEST, "lobby blocked")
    pair.click(HOST, (441, 448), "versus editable")
    pair.expect(GUEST, "versus readonly")
    pair.click(HOST, (385, 201), "versus laps1")
    if name not in ("mixed", "seats"):
        pair.click(HOST, (385, 234), "versus laps1 cpu0")
    limits = "laps1 money55 " + {"mixed": "cpu6", "seats": ""}.get(name, "cpu0")
    pair.click(HOST, (430, 267), "versus " + limits)
    pair.expect(GUEST, "versus readonly " + limits)
    pair.click(HOST, (240, 300), "choose micro", 1.6)
    pair.expect(GUEST, "choose micro")
    pair.click(GUEST, (530, 373), "choose small")
    pair.click(HOST, (439, 432), "garage paid_micro", 1.4)
    pair.click(GUEST, (439, 432), "garage paid_small", 1.4)
    if name == "seats":
        return full_grid(pair) if pair.seats == "44" else second_seat(pair)
    if name == "finish":
        from .lan_pilot import drive
        with drive(pair.run):
            start_round(pair)
            pair.expect(HOST, "results", 80)
            pair.expect(GUEST, "results")
    else:
        start_round(pair)
        time.sleep(2)
        pause(pair, HOST)
        resume(pair)
        time.sleep(1)
        pair.expect(HOST, "lap")
        pair.expect(GUEST, "lap")
        host, guest = pause(pair, GUEST)
        pair.click(GUEST, (130, surrender_y(guest)), "leave_game echo_surrender")
        pair.expect(HOST, "quit_race echo_surrender")
        pair.click(HOST, (130, surrender_y(host)), "quit_race alpha_surrender")
        pair.expect(GUEST, "leave_game alpha_surrender")
        resume(pair)
        pair.expect(HOST, "results")
        pair.expect(GUEST, "results")
    # Guest enters the garage while the host is still on the results page.
    for peer in (GUEST, HOST):
        pair.expect(peer, "results")
        pair.click(peer, (315, 387), "rating")
        pair.click(peer, (315, 387), "garage", 1.5)
        if name == "withdraw":
            pair.click(peer, (604, 441), "confirm")
            pair.click(peer, (231, 299), "main", 1.5)
    if name == "withdraw":
        return
    start_round(pair, again=True)
    pause(pair, GUEST)
    pair.click(GUEST, (450, 405), "confirm")
    pair.click(GUEST, (231, 299), "main", 1.5)
    pair.expect(HOST, "quit_race echo_left")
    pair.click(HOST, (450, 405), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)


def chat_and_kick(pair):
    pair.click(GUEST, (228, 375), "lobby ready chat_empty")
    for key, label in (("Q", "chat_q"), ("W", "chat_qw"), ("Enter", "chat_sent")):
        pair.action(GUEST, "key " + key)
        pair.expect(GUEST, "lobby " + label)
    host = pair.expect(HOST, "lobby kick blocked chat_sent")
    pair.click(HOST, next(kick_buttons(host)), "kick_echo")
    pair.expect(GUEST, "lobby chat_sent")
    pair.click(HOST, (231, 299), "lobby modes ok", 1.5)
    pair.expect(GUEST, "kicked")
    pair.click(GUEST, (320, 292), "main")
    pair.click(HOST, (565, 448), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)


def fun_round(pair, first, equipment):
    if first:
        pair.click(HOST, (55, 440), "quit_game")
        pair.expect(GUEST, "garage")
        pair.click(GUEST, (55, 440), "course arena disabled")
        pair.expect(HOST, "course arena select")
    else:
        pair.expect(GUEST, "course arena disabled")
    pair.action(HOST, "click 442 449")
    time.sleep(5 if first else 4)
    pair.expect(HOST, "armed_hud" if equipment else "arena_hud")
    pair.expect(GUEST, "arena_hud")


def fun_choice(frame, mode):
    y = {"death": 97, "capture": 127, "keep": 157, "time": 224, "score": 194}[mode]
    r, g, b = frame.getpixel((212 if y < 170 else 154, y))
    return g > r+20 and g > b+20


def equip(pair):
    # The Weapons tab opens on the first cell. Save each intermediate
    # screen locally. The finished route also requires a credited kill.
    pair.action(HOST, "click 170 441")
    for level in range(6):
        time.sleep(1.4 if not level else .55)
        pair.expect(HOST, f"equipment item{level}", 6)
        if level < 5:
            pair.action(HOST, "click 54 402")
    pair.click(HOST, (599, 452), "garage", 1.4)


def arena(pair, name):
    score = pair.objectives
    equipment = score and name == "death"
    pair.click(HOST, (532, 412), "lobby kick ok")
    pair.expect(GUEST, "lobby blocked")
    pair.click(HOST, (441, 448), "fun fun_host")
    pair.expect(GUEST, "fun fun_guest")
    if name != "death":
        pair.click(HOST, (292, 157 if name == "keep" else 127), "fun fun_active")
    pair.click(HOST, (180, 194 if score else 224), "fun" if score else "fun fun_active")
    if equipment:
        pair.click(HOST, (497, 257), "fun fun_active")
    host = pair.click(HOST, (431, 215), "fun fun_active" if score else "fun fun_active minute")
    guest = pair.expect(GUEST, "fun fun_guest" if score else "fun fun_guest minute")
    for frame in (host, guest):
        if equipment and not matches(frame, "budget55 one_point"):
            raise ValueError("expected 55,000 credits and a one-point match")
        if not fun_choice(frame, name) or not fun_choice(frame, "score" if score else "time"):
            raise ValueError("option or limit not selected")
    pair.click(HOST, (241, 299), "choose micro", 1.8)
    pair.expect(GUEST, "choose micro")
    pair.click(GUEST, (530, 373), "choose small")
    pair.click(HOST, (439, 432), "garage paid_micro" if equipment else "garage paid200", 1.6)
    pair.click(GUEST, (439, 432), "garage paid_small" if equipment else "garage paid0", 1.6)
    if equipment:
        equip(pair)
    if score:
        from .lan_fun_pilot import drive
    with drive(pair.run, name) if score else nullcontext():
        fun_round(pair, True, equipment)
        pair.expect(HOST, "results", 210)
        pair.expect(GUEST, "results")
    for role in (GUEST, HOST):
        pair.click(role, (315, 387), "rating")
    pair.click(GUEST, (315, 387), "leave_wait")
    pair.expect(HOST, "rating")
    pair.click(HOST, (315, 387), "course arena select")
    fun_round(pair, False, equipment)
    if pair.delivery:
        # The guest opens the panel. Leave confirmation sometimes
        # stalls when the same player opens both dialogs.
        pause(pair, GUEST)
        pair.click(HOST, (450, 405), "confirm")
        pair.click(HOST, (231, 299), "main", 1.5)
        pair.expect(GUEST, "host_quit")
        pair.click(GUEST, (320, 292), "main")
        return
    pause(pair, GUEST)
    pair.click(GUEST, (450, 405), "confirm")
    pair.click(GUEST, (231, 299), "main", 1.5)
    pair.expect(HOST, "quit_race echo_left")
    pair.click(HOST, (450, 405), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)


def championship_setup(pair):
    pair.click(HOST, (441, 448), "championship champ_host")
    pair.expect(GUEST, "championship champ_guest")
    host = pair.click(HOST, (311, 192), "championship champ_ready")
    guest = pair.expect(GUEST, "championship champ_guest")
    for image in (host, guest):
        r, g, b = image.getpixel((269, 192))
        if g <= r + 12 or g <= b + 12:
            raise ValueError("expected Easy on both machines")
    pair.click(HOST, (241, 297), "choose micro money11500", 2)
    pair.expect(GUEST, "choose micro money11500")
    pair.click(GUEST, (530, 373), "choose small money11500")
    pair.click(HOST, (439, 432), "garage alpha1700 league_a", 1.5)
    pair.click(GUEST, (439, 432), "garage echo1500 league_a", 1.5)


def retire_both(pair):
    pair.click(GUEST, (55, 440), "lap", 5)
    pair.expect(HOST, "lap")
    host, guest = pause(pair, GUEST)
    pair.click(GUEST, (130, surrender_y(guest)), "leave_game echo_surrender")
    pair.expect(HOST, "quit_race echo_surrender")
    pair.click(HOST, (130, surrender_y(host)), "quit_race alpha_surrender")
    pair.expect(GUEST, "leave_game alpha_surrender")
    resume(pair)
    for peer in (GUEST, HOST):
        pair.expect(peer, "results", 60)
        pair.click(peer, (315, 387), "rating")


def first_league(pair):
    """Ten consensual retirements through the normal network UI."""
    championship_setup(pair)
    for number in range(1, 11):
        print(f"Championship race {number} of 10", flush=True)
        pair.click(HOST, (55, 440), "quit_game")
        pair.expect(GUEST, "garage league_a")
        retire_both(pair)
        if number < 10:
            for peer in (GUEST, HOST):
                pair.click(peer, (315, 387), "garage league_a", 1.6)
    pair.click(GUEST, (315, 387), "game_over out_echo")
    pair.expect(HOST, "rating")
    pair.click(HOST, (315, 387), "game_over out_alpha")
    pair.expect(GUEST, "game_over out_echo")
    for peer in (GUEST, HOST):
        pair.click(peer, (320, 453), "main", 1.3)


def championship(pair):
    championship_setup(pair)
    pair.click(HOST, (55, 440), "quit_game")
    pair.expect(GUEST, "garage echo1500 league_a")
    # Deliberate idle guest. No simulation records before its Start.
    time.sleep(8)
    pair.expect(HOST, "quit_game")
    pair.expect(GUEST, "garage echo1500 league_a")
    for peer in (HOST, GUEST):
        trace = pair.run / peer / "lan.bin"
        if trace.exists() and trace.stat().st_size > 4:
            raise RuntimeError("race started before both players")
    retire_both(pair)
    pair.click(GUEST, (315, 387), "garage league_a", 1.6)
    pair.click(GUEST, (55, 440), "leave_wait")
    pair.expect(HOST, "rating")
    pair.click(HOST, (315, 387), "garage league_a", 1.6)
    pair.expect(GUEST, "leave_wait")
    pair.click(HOST, (55, 440), "lap", 5)
    pair.expect(GUEST, "lap")
    host, guest = pause(pair, HOST)
    pair.click(HOST, (148, surrender_y(guest)), "kick_echo")
    pair.click(HOST, (231, 299), "quit_race echo_left", 1.5)
    pair.expect(GUEST, "kicked")
    pair.click(HOST, (130, surrender_y(host)), "quit_race alpha_surrender resume_idle")
    pair.click(HOST, (171, 405), "results", 6)
    pair.click(HOST, (315, 387), "rating")
    pair.click(HOST, (315, 387), "garage league_a", 1.6)
    pair.click(HOST, (604, 441), "confirm")
    pair.click(HOST, (231, 299), "main", 1.5)
    # A long stay at Main triggers the original attract movie. Keep the
    # notice up until both applications can Quit in close succession.
    pair.click(GUEST, (320, 292), "main")


def scenario(pair, name):
    pair.join()
    if name == "kick":
        chat_and_kick(pair)
    else:
        pair.ready()
        if name == "lobby":
            pair.quit_lobby()
        elif name == "championship":
            championship(pair)
        elif name == "league":
            first_league(pair)
        elif name in ("death", "capture", "keep"):
            arena(pair, name)
        else:
            versus(pair, name)
    pair.close()


def launch(name, iso, capture, seats, split=False):
    env = {key: value for key, value in os.environ.items()
           if key not in ("DISPLAY", "XAUTHORITY", "WAYLAND_DISPLAY") and
           not key.startswith("MCR")}
    env.update(MCR03_TIMEOUT_SECONDS="900", MCR03_GAME_LANGUAGE="english")
    base = ["bash", str(RUNNER), "--native-directplay"]
    subprocess.run([*base, "--smoke-only", iso], check=True, timeout=200,
                   env={**env, "MCR03_TIMEOUT_SECONDS": "120"})
    with tempfile.TemporaryFile(mode="w+t") as stream:
        process = subprocess.Popen([*base, "--drive", "--paired-capture", capture,
                                    "--paired-seats", seats,
                                    *(["--paired-split-displays"] if split else []), iso],
                                   env=env, stdout=stream, stderr=subprocess.STDOUT,
                                   start_new_session=True)
        run = None
        try:
            start = time.monotonic()
            while run is None:
                text = os.pread(stream.fileno(), 65536, 0).decode(errors="replace")
                paths = [line.split(": ", 1)[1] for line in text.splitlines()
                         if line.startswith("Paired capture directory: ")]
                if paths and Path(paths[-1]).resolve().parent == RUNS:
                    run = Path(paths[-1])
                    break
                if process.poll() is not None or time.monotonic() - start > 320:
                    raise RuntimeError("paired setup failed: " + text[-1400:])
                time.sleep(.2)
            print(run, flush=True)
            if (run / "network-interfaces.txt").read_text().strip() != "lo":
                raise RuntimeError("expected isolated loopback")
            pair = Pair(run, process, time.monotonic() + 875)
            pair.seats = seats
            pair.split = split
            pair.delivery = capture == "delivery"
            pair.objectives = capture in ("objectives", "delivery")
            scenario(pair, name)
            status = process.wait(timeout=45)
            if (status not in (0, 1) or not (run / "games-exited").exists() or
                    (run / "timeout-triggered").exists() or any(run.glob("prefix-*/*")) or
                    (run / "result.txt").read_text().strip() != f"Wine entrypoint process exit status: {status}"):
                raise RuntimeError(f"paired cleanup or application exit failed ({status})")
            def digest(path):
                return hashlib.sha256(path.read_bytes()).hexdigest()

            media = {row[66:]: row[:64] for row in
                     (run / "hash-checks.txt").read_text().splitlines()}
            files = {peer: {path.name: digest(path) for path in (run / peer).iterdir()
                            if path.suffix in (".bin", ".ini", ".jsonl")}
                     for peer in (HOST, GUEST)}
            (run / "pair.json").write_text(json.dumps({
                "scenario": name, "capture": capture, "seats": seats, "exit": status,
                "media": media, "files": files,
                "observer": digest(run / "observer/bin/dinput.dll") if capture in ("inputs", "objectives", "delivery") else None,
                "termination": "both game processes gone before forced Wine server cleanup",
                "revision": subprocess.check_output(["git", "rev-parse", "HEAD"],
                                                    cwd=ROOT, text=True).strip()}, indent=2))
        finally:
            if process.poll() is None:
                if run:
                    append(run / "drive.cmd", "quit")
                    (run / "aborted").write_text("forced cleanup requested\n")
                try:
                    process.wait(timeout=15 if run else 0)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGTERM)
                    process.wait(timeout=45)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", choices=["lobby", "kick", "versus", "finish", "withdraw",
                                             "mixed", "death", "capture", "keep", "championship", "league", "seats"])
    parser.add_argument("--iso", default="/mnt/asphalt")
    parser.add_argument("--capture", choices=["screens", "inputs", "objectives", "delivery"], default="screens")
    parser.add_argument("--seats", default="11")
    parser.add_argument("--split-displays", action="store_true",
                        help="give each peer its own private Xvfb so both stay active")
    args = parser.parse_args()
    if args.capture in ("objectives", "delivery") and args.scenario not in ("death", "capture", "keep"):
        parser.error("objective capture takes a Fun mode")
    if args.scenario in ("finish", "league") and args.capture != "inputs":
        parser.error(f"{args.scenario} requires --capture inputs")
    if args.scenario == "seats" and args.seats not in ("21", "44"):
        parser.error("seats requires --seats 21 or --seats 44")
    if args.scenario not in ("lobby", "seats") and args.seats != "11":
        parser.error("this route uses one seat per peer")
    signal.signal(signal.SIGTERM, lambda *_: exit_on_signal())
    launch(args.scenario, args.iso, args.capture, args.seats, args.split_displays)


def exit_on_signal():
    raise KeyboardInterrupt


if __name__ == "__main__":
    main()
