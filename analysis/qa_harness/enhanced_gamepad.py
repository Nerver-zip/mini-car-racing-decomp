#!/usr/bin/env python3
"""Exercise the native game with an SDL virtual pad on an isolated Xvfb display.

Uses the local read-only DAT and EXE as resources. Never runs the original.
All profiles, logs and optional failure screenshots stay in a new ignored run.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

from gamepad_driver import BUTTONS, GamepadDriver, Sample, pad_samples, text
from launcher_desktop import Desktop
from launcher_e2e import old_profile, seeded_profile

ROOT = Path(__file__).resolve().parents[2]


class Game(GamepadDriver):
    """Send actual SDL events. Synchronize on the frontend or fixed-step output."""

    def __init__(self, folder: Path, args, desktop: Desktop, config: dict, *,
                 classic: bool = False, seed: bytes | None = None, diagnostics=None,
                 extra: tuple = (), home: Path | None = None):
        self.desktop = desktop
        self.folder = folder
        home = home or folder
        folder.mkdir(parents=True, exist_ok=True)
        states = folder / "states.txt"
        log = folder / "game.log"
        output = folder / "devices.txt"
        user = home / "mini-car-racing"
        self.classic = user / "AsphaltDuell.ini"
        self.enhanced = user / "enhanced/AsphaltDuell.ini"
        if not user.exists():
            # A later run with the same home keeps both saves as they are.
            user.mkdir(parents=True)
            self.classic.write_bytes(old_profile())
            if seed:
                self.enhanced.parent.mkdir()
                self.enhanced.write_bytes(seed)
        (user / "enhancements.json").write_text(json.dumps(config))
        fifo = folder / "gamepad"
        os.mkfifo(fifo)
        pipe = os.open(fifo, os.O_RDWR)
        env = desktop.env | {
            "HOME": str(home), "XDG_DATA_HOME": str(home), "XDG_CONFIG_HOME": str(home),
            "LD_PRELOAD": str(args.shim.resolve()), "MCR_VIRTUAL_GAMEPAD_GAME": str(fifo),
            "MCR_VIRTUAL_GAMEPAD_LOG": str(output), "MCR_FRONTEND_STATE_LOG": str(states),
            "MCR_QA_RACE_BOX_LOG": "1", "MCR_QA_GAMEPAD_LOG": "1", "MCR_WINDOW_TRACE": "1",
            "SDL_JOYSTICK_HIDAPI": "0", "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT": "0x1209/0x4d43",
            "LP_NUM_THREADS": "2",
        }
        if diagnostics:
            env.update(diagnostics)
        command = [args.game.resolve(), "--data", args.exe.resolve().parent,
                   "--dat", args.dat.resolve(), "--exe", args.exe.resolve()]
        if not classic:
            command += ["--experience", "enhanced"]
        command += list(extra)
        with log.open("wb") as stream:
            process = subprocess.Popen(command, env=env, cwd=folder, stdout=stream,
                                       stderr=subprocess.STDOUT)
        self.process = process
        super().__init__(pipe, states, log, output, lambda: process.poll() is None)

    def __enter__(self):
        return self

    def __exit__(self, kind, *_):
        try:
            if kind:
                print("Last screens", text(self.states).splitlines()[-5:])
                print("Device log", text(self.output).splitlines()[-5:])
                print("Last messages", text(self.log).splitlines()[-5:])
                self.desktop.screenshot(self.folder / "PRIVATE-failure.png")
        finally:
            os.close(self.pipe)
            if self.process.poll() is None:
                self.process.terminate()
                try:
                    self.process.wait(5)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait(5)

    def press_key(self, name: str, pressed: bool):
        # Same XTEST connection as launcher_desktop, on this private Xvfb only.
        from Xlib import X, XK, display
        from Xlib.ext import xtest
        connection = display.Display(self.desktop.env["DISPLAY"])
        try:
            code = connection.keysym_to_keycode(XK.string_to_keysym(name))
            xtest.fake_input(connection, X.KeyPress if pressed else X.KeyRelease, code)
            connection.sync()
        finally:
            connection.close()

    def focus(self, active: bool):
        """This X server belongs to this case. Never touch a desktop window."""
        from Xlib import X, display
        xid = int(re.search(r"x11_window=(\d+)", text(self.log)).group(1))
        connection = display.Display(self.desktop.env["DISPLAY"])
        try:
            windows = [window for window in connection.screen().root.query_tree().children
                       if window.get_attributes().map_state == X.IsViewable]
            assert len(windows) == 1 and windows[0].id == xid
            connection.set_input_focus(windows[0] if active else X.NONE,
                                       X.RevertToNone, X.CurrentTime)
            connection.sync()
            result = connection.get_input_focus().focus
            assert (result.id == xid) if active else (result == X.NONE)
        finally:
            connection.close()

    def quit(self):
        self.press("B")
        assert self.process.wait(12) == 0
        assert self.classic.read_bytes() == old_profile()
        assert self.enhanced.exists() and self.enhanced.read_bytes() != old_profile()


def solo(folder: Path, args, desktop: Desktop):
    with Game(folder, args, desktop, {"schema": 1, "experience": "enhanced"}) as game:
        game.assume_first_run()
        initial = game.time_trial()
        assert initial.steer == initial.throttle == initial.buttons == 0
        game.send("A 0 0 16384")
        game.send("A 0 5 0")
        partial = game.sample(lambda s: 0.40 < s.steer < 0.46 and 0.45 < s.throttle < 0.51)
        game.focus(False)
        lost = game.sample(lambda s: s.tick > partial.tick and
                           s.steer == s.throttle == s.buttons == 0)
        game.focus(True)
        game.sample(lambda s: s.tick > lost.tick + 36 and
                    s.steer == s.throttle == s.buttons == 0)
        game.send("A 0 0 0")
        centered = game.sample(lambda s: s.tick > lost.tick + 70 and s.steer == 0)
        game.send("A 0 0 -16384")
        # Releasing only the stick must not reactivate the still-held throttle.
        turning = game.sample(lambda s: s.tick > centered.tick and s.steer < -0.40 and
                              s.throttle == 0)
        game.send("A 0 5 -32768")
        game.sample(lambda s: s.tick > turning.tick + 12 and s.throttle == 0)
        game.send("A 0 5 0")
        partial = game.sample(lambda s: s.tick > lost.tick and s.steer < -0.40 and
                              0.45 < s.throttle < 0.51)
        game.send("- 0")
        stopped = game.sample(lambda s: s.tick > partial.tick and s.instance == -1 and
                              s.steer == s.throttle == s.buttons == 0)
        game.send("+ 0")
        game.sample(lambda s: s.tick > stopped.tick and s.instance > initial.instance and
                    s.steer == s.throttle == s.buttons == 0)
        game.send("A 0 5 32767")
        game.sample(lambda s: s.throttle == 1 and s.speed > 1)
        game.wait(lambda: any(line.startswith("game rumble 0 ") and not line.endswith(" 0 0")
                              for line in text(game.output).splitlines()), "gameplay vibration", 24)
        game.pause(2, "B")
        start = len(text(game.log))
        resumed = game.sample(lambda s: s.throttle == 0 and s.speed > 0, start=start)
        game.send("A 0 5 -32768")
        game.pause(0, "UP", "UP", "A")
        # The race clock resets, but the vehicle tick is session-wide.
        game.sample(lambda s: s.tick > resumed.tick and s.throttle == s.speed == 0,
                    start=len(text(game.log)))
        game.cancel_race()
        game.screen("course_selector")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()
        pulses = [line for line in text(game.output).splitlines() if " rumble " in line]
        assert pulses[-1].endswith(" 0 0"), pulses[-3:]


def independent(folder: Path, args, desktop: Desktop, *, steering: bool):
    """Cross the analog switches, change axes and remap menu, pause and race controls."""
    bindings = {
        "steering": {"type": "axis", "index": 2, "mode": "signed"},
        "accelerate": {"type": "axis", "index": 3, "mode": "negative"},
        "brake": {"type": "axis", "index": 3, "mode": "positive"},
        "confirm": {"type": "button", "index": BUTTONS["X"]},
        "cancel": {"type": "button", "index": BUTTONS["Y"]},
        "pause": {"type": "button", "index": BUTTONS["LB"]},
    }
    config = {"experience": "enhanced", "features": {"steering": steering, "pedals": not steering},
              "players": [{"bindings": bindings, "calibration": {"invert_steering": True}}]}
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    with Game(folder, args, desktop, config, seed=seed) as game:
        game.buttons.update(A=BUTTONS["X"], B=BUTTONS["Y"], START=BUTTONS["LB"])
        game.ready()
        game.screen("main_menu", "B")
        neutral = game.time_trial()
        # The default controls have been replaced. They must stay silent.
        game.send("A 0 0 32767")
        game.send("A 0 5 32767")
        game.sample(lambda s: s.tick > neutral.tick + 36 and s.steer == s.throttle == 0)
        game.send("A 0 2 24576")
        game.send("A 0 3 -24576")
        partial = (0.75 - 0.12) / (1 - 0.12)
        x, y = (-partial, 1) if steering else (-1, partial)
        forward = game.sample(lambda s: abs(s.steer - x) < 0.001 and abs(s.throttle - y) < 0.001)
        game.send("A 0 3 24576")
        game.sample(lambda s: s.tick > forward.tick and abs(s.steer - x) < 0.001 and
                    abs(s.throttle + y) < 0.001)
        game.cancel_race()
        game.screen("course_selector")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()


def four(folder: Path, args, desktop: Desktop):
    """Four identical pads select cars, submit distinct commands and pause from P4."""
    seed = seeded_profile({"drivers": [["Lou", 0], ["Chris", 1], ["Ash", 2], ["Pat", 3]],
                           "players": [2]})
    config = {"experience": "enhanced", "players": [{"device_id": "@automatic"}] * 4}
    with Game(folder, args, desktop, config, seed=seed) as game:
        game.ready()
        for seat in range(1, 4):
            game.send(f"+ {seat}")
            game.wait(lambda: f"game connected {seat} " in text(game.output), f"pad {seat + 1}")
        ids = [int(line.split()[-1]) for line in text(game.output).splitlines()
               if line.startswith("game connected ")]
        assert len(set(ids)) == 4
        game.screen("main_menu", "B")
        game.screen("multiplayer_entry", "UP", "UP", "UP", "UP", "A")
        # Only Ash was selected before opening the menu. From OK, move to
        # the last drop-down and have each new player choose their own driver.
        for seat, slot in ((3, 1), (2, 3), (1, 0)):
            game.press(*(["UP"] * (3 if seat == 3 else 1)), "A",
                       *(["UP"] * (4 - slot)), "A", slot=seat)
        game.screen("split_screen", *(["DOWN"] * 5), "A")
        game.screen("championship_options", "A")
        game.screen("vehicle_selector", "A")
        for seat in range(4):
            game.screen("championship_menu", "A", slot=seat)
            if seat < 3:
                game.screen("vehicle_selector", "A", slot=seat)
        game.press("A", slot=3)
        # Set up steering and action buttons during countdown. Keep all four
        # pedals neutral until the starting signal to avoid a false start.
        game.sample(lambda s: s.tick >= 120 and s.row == 3 and s.instance == ids[3], timeout=120)
        for seat, button in enumerate(("A", "X", "Y", "RB")):
            game.send(f"A {seat} 0 {(-24576, -16384, 16384, 24576)[seat]}")
            game.send(f"B {seat} {BUTTONS[button]} 1")
        game.sample(lambda s: s.tick >= 366 and s.row == 3 and s.throttle == 0)
        for seat in range(4):
            game.send(f"A {seat} {4 if seat % 2 else 5} 0")
        # Every seat must have its own action bit and its own two partial axes
        # on the same six-tick poll, with no pad claimed by a CPU row.
        expected = ((-0.716, -0.432, 0.432, 0.716), (0.479, -0.479, 0.479, -0.479))

        def matches(s: Sample, seat: int) -> bool:
            return (s.tick >= 390 and s.health > 0 and s.speed > 0 and
                    s.row == seat and s.instance == ids[seat] and s.buttons == 1 << seat and
                    abs(s.steer - expected[0][seat]) < 0.001 and
                    abs(s.throttle - expected[1][seat]) < 0.001)

        # Each physical input may arrive on a different redraw. Wait for
        # a complete tick instead of making Player 4's first tick the deadline.
        ticks = {}

        def all_moving(s: Sample):
            if s.row < 4 and matches(s, s.row):
                rows = ticks.setdefault(s.tick, {})
                rows[s.row] = s
                return len(rows) == 4
            return False

        last = game.sample(all_moving)
        for row in ticks[last.tick].values():
            if row != last:
                print(f"  {row}", flush=True)
        assert all(s.instance == -1 for s in pad_samples(text(game.log)) if s.row >= 4)
        game.cancel_race(grid=True, slot=3)
        game.screen("race_results")
        game.screen("overall_rating", "A", slot=2)
        game.screen("championship_menu", "A", slot=1)
        game.screen("exit_confirmation", "B")
        # P1 has kept South held since firing. Reasserting the held button
        # and releasing it must leave the exit prompt open until a fresh edge.
        game.screen("exit_confirmation", "UP", "A")
        game.screen("main_menu", "A")
        game.quit()
        assert game.enhanced.read_bytes()[0x0b:0x0f] == bytes((2, 0, 3, 1))


def mixed(folder: Path, args, desktop: Desktop):
    """Two pads, a keyboard and a deliberately shuffled driver-to-seat mapping."""
    seed = seeded_profile({"drivers": [["Lou", 0], ["Chris", 1], ["Ash", 2]],
                           "players": [2, 0, 1],
                           "bindings": [[0, 1, 0xc8], [1, 1, 0x11], [2, 1, 0x17]]})
    config = {"experience": "enhanced", "players": [{"device_id": "@automatic"},
              {"device_id": "@automatic"}, {"device_id": ""}]}
    with Game(folder, args, desktop, config, seed=seed) as game:
        game.ready()
        game.send("+ 1")
        game.wait(lambda: "game connected 1" in text(game.output), "second virtual controller")
        game.screen("main_menu", "B")
        game.screen("multiplayer_entry", "UP", "UP", "UP", "UP", "A")
        game.screen("split_screen", "A")
        game.screen("championship_options", "A")
        game.screen("vehicle_selector", "A")
        for seat in range(3):
            game.screen("championship_menu", "A")
            if not seat:
                game.screen("championship_garage", "RIGHT", "A")
                game.screen("championship_menu", "A")
                game.press("LEFT")
            if seat < 2:
                game.screen("vehicle_selector", "A")
        game.press("A")
        one = game.sample(lambda s: s.row == 0 and s.instance > 0 and s.tick > 480, timeout=120)
        two = game.sample(lambda s: s.row == 1 and s.instance > 0 and s.tick > 480)
        assert one.instance != two.instance
        game.sample(lambda s: s.row == 2 and s.instance == -1 and s.tick > 480)
        game.send("A 0 0 -16384")
        game.send("A 0 5 0")
        game.send("A 1 0 32767")
        game.send("A 1 4 32767")
        game.send("B 0 0 1")
        game.send("B 1 1 1")
        game.press_key("w", True)
        try:
            start = len(text(game.log))
            game.sample(lambda s: s.row == 0 and -0.46 < s.steer < -0.40 and
                        0.45 < s.throttle < 0.51 and s.buttons == 1, start=start)
            game.sample(lambda s: s.row == 1 and s.steer == 1 and s.throttle == -1 and
                        s.buttons == 16, start=start)
            game.sample(lambda s: s.row == 2 and s.steer == 0 and s.throttle == 1 and
                        s.buttons == 0, start=start)
        finally:
            game.press_key("w", False)
            game.send("B 1 1 0")
        game.send("- 0")
        stopped = game.sample(lambda s: s.row == 0 and s.instance == -1 and
                              s.steer == s.throttle == s.buttons == 0)
        game.sample(lambda s: s.row == 1 and s.tick > stopped.tick and
                    s.instance == two.instance and s.throttle == -1)
        game.sample(lambda s: s.row == 2 and s.tick > stopped.tick and s.throttle == 0)
        assert all(s.instance == -1 for s in pad_samples(text(game.log)) if s.row >= 3)
        game.send("+ 0")
        fresh = game.sample(lambda s: s.row == 0 and s.instance > two.instance and
                            s.steer == s.throttle == s.buttons == 0)
        game.send("A 1 0 0")
        game.send("A 1 4 -32768")
        game.cancel_race(grid=True, slot=1)
        game.screen("race_results")
        game.screen("overall_rating", "A")
        game.screen("championship_menu", "A")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()
        # A collision with another car on the grid can start a pulse before
        # we drive away. Compare the per-row mixer to the SDL device callback.
        pulses = []
        for line in text(game.log).splitlines():
            if not line.startswith("pad_feedback "):
                continue
            _, tick, row, instance, low, high = line.split()
            if int(low) or int(high):
                expected = (one.instance if int(tick) < fresh.tick else fresh.instance, two.instance)
                assert int(row) in (0, 1) and int(instance) == expected[int(row)], line
                pulses.append((int(row), int(low), int(high)))
        actual = [tuple(map(int, line.split()[2:])) for line in text(game.output).splitlines()
                  if line.startswith("game rumble ") and not line.endswith(" 0 0")]
        assert {row for row, _, _ in actual} == {0, 1}, actual
        # The virtual pad records each call. Match order and multiplicity so
        # a dropped or repeated pulse cannot pass by reusing an earlier one.
        assert actual == pulses, (actual, pulses)
        print(f"  {len(actual)} nonzero vibration callbacks matched the owning cars")


def campaign(folder: Path, args, desktop: Desktop):
    """Select the second driver, buy a weapon, drive and return to the garage."""
    seed = seeded_profile({"drivers": [["Lou", 0], ["Ash", 2]], "players": [0]})
    sounds = folder / "sounds.txt"
    with Game(folder, args, desktop, {"experience": "enhanced"}, seed=seed,
              diagnostics={"MCR_FRONTEND_SOUND_LOG": str(sounds)}) as game:
        game.ready()
        game.screen("main_menu", "B")
        game.screen("driver_picker", *(["UP"] * 5 + ["A"]))
        game.screen("driver_picker", "UP", "UP", "DOWN", "A")
        game.screen("single_player_setup", "A", driver=1)
        game.screen("championship_options", "A")
        game.screen("vehicle_selector", "A")
        game.screen("championship_menu", "A")
        game.screen("championship_garage", "RIGHT", "A")
        # Up from OK selects the first shop cell, a front weapon.
        start = len(text(sounds))
        game.press("UP", "A")
        game.wait(lambda: "194" in text(sounds)[start:].splitlines(), "confirmed purchase")
        game.screen("championship_menu", "B")
        game.press("LEFT", "A")
        game.sample(lambda s: s.row == 0 and s.instance > 0 and s.tick > 480, timeout=90)
        game.send("B 0 0 1")
        game.send("A 0 0 -16384")
        game.send("A 0 5 0")
        game.sample(lambda s: s.row == 0 and -0.45 < s.steer < -0.4 and
                    0.45 < s.throttle < 0.51 and s.buttons == 1)
        game.send("B 0 0 0")
        game.send("A 0 0 0")
        game.send("A 0 5 -32768")
        game.cancel_race(grid=True)
        game.screen("race_results")
        game.screen("overall_rating", "A")
        game.screen("championship_menu", "A")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()
        saved = game.enhanced.read_bytes()
        # Exiting after race 1 remembers the selected driver. Only a league
        # promotion earns a checkpoint, so both saved rosters must stay empty.
        assert saved[0x0b:0x0f] == bytes((1, 255, 255, 255))
        for slot in (0, 1):
            record = 0x330 + slot * 0x2e4
            assert saved[record + 0x7e:record + 0x2e4] == seed[record + 0x7e:record + 0x2e4]


def arcade(folder: Path, args, desktop: Desktop, *, fun: bool):
    """Visit both one-human local equipment modes using only the assigned pad."""
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    mode = "fun_options" if fun else "versus_options"
    with Game(folder, args, desktop, {"experience": "enhanced"}, seed=seed) as game:
        game.ready()
        game.screen("main_menu", "B")
        game.screen("multiplayer_entry", "UP", "UP", "UP", "UP", "A")
        game.screen("split_screen", "A")
        distance = 4 if fun else 3
        game.press(*(["DOWN"] * distance + ["A"]))
        game.screen(mode, *(["UP"] * distance + ["A"]))
        game.screen("vehicle_selector", "A")
        game.screen("championship_menu", "A")
        game.screen("course_selector", "A")
        game.press("A")
        game.sample(lambda s: s.row == 0 and s.instance > 0 and s.tick > 480, timeout=90)
        game.send("A 0 0 16384")
        game.send("A 0 5 0")
        game.send("B 0 2 1")
        game.sample(lambda s: s.row == 0 and 0.4 < s.steer < 0.45 and
                    0.45 < s.throttle < 0.51 and s.buttons == 2)
        game.send("B 0 2 0")
        game.send("A 0 0 0")
        game.send("A 0 5 -32768")
        game.cancel_race(grid=True)
        game.screen("race_results")
        game.screen("overall_rating", "A")
        game.screen("course_selector" if fun else "championship_menu", "A")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()


def digital(folder: Path, args, desktop: Desktop):
    config = {"experience": "enhanced",
              "features": {"steering": False, "pedals": False, "vibration": False}}
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    with Game(folder, args, desktop, config, seed=seed) as game:
        game.ready()
        game.screen("main_menu", "B")
        game.time_trial()
        game.send("A 0 0 23000")
        game.send("A 0 5 10000")
        full = game.sample(lambda s: s.steer == s.throttle == 1)
        # The same partial deflections stay digital until the release threshold.
        game.send("A 0 0 15000")
        game.send("A 0 5 -4000")
        game.sample(lambda s: s.tick > full.tick + 36 and s.steer == s.throttle == 1)
        game.send("A 0 0 2500")
        game.send("A 0 5 -19000")
        game.sample(lambda s: s.tick > full.tick + 36 and s.steer == s.throttle == 0)
        game.cancel_race()
        game.screen("course_selector")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.quit()
        assert " rumble " not in text(game.output)


def classic(folder: Path, args, desktop: Desktop):
    # A direct bare launch must ignore even an explicitly Enhanced preference.
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    with Game(folder, args, desktop, {"experience": "enhanced"}, classic=True, seed=seed) as game:
        game.wait(lambda: "renderer-created" in text(game.log) or text(game.states),
                  "game window", timeout=25)
        time.sleep(0.6)
        desktop.key("Escape")
        game.screen("main_menu")
        desktop.key("Escape")
        assert game.process.wait(10) == 0
        assert game.enhanced.read_bytes() == seed
        assert b"Ada" in game.classic.read_bytes()
        assert not game.output.exists()
        # Explicit overrides cannot cross the boundary in either direction.
        def rejected(data_home, *options):
            result = subprocess.run([args.game.resolve(), "--check-data", *options],
                                    cwd=folder, env=desktop.env | {"XDG_DATA_HOME": str(data_home)},
                                    capture_output=True, timeout=10)
            assert result.returncode == 2 and b"separate saves" in result.stderr

        rejected(folder, "--profile", game.enhanced.relative_to(folder))
        rejected(folder, "--experience", "enhanced", "--profile", game.classic)
        fresh = folder / "fresh"
        fresh.mkdir()
        (folder / "alias").symlink_to(fresh, target_is_directory=True)
        rejected(fresh, "--profile", Path("alias") / game.enhanced.relative_to(folder))
        assert game.enhanced.read_bytes() == seed


def shared(folder: Path, args, desktop: Desktop):
    """MCRE-01 follow-up: Enhanced opens the Classic save only on request.

    One home folder, three launches: Enhanced sharing Classic progress plays
    and writes, Classic then reads and keeps those bytes, and Enhanced with
    separate progress reopens its own untouched save.
    """
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    home = folder / "home"
    sharing = {"schema": 1, "experience": "enhanced", "progress": "classic"}
    with Game(folder / "1-enhanced-shared", args, desktop, sharing, seed=seed,
              extra=("--progress", "classic"), home=home) as game:
        game.ready()
        game.screen("main_menu", "B")   # the Classic drivers: no first-run prompt
        game.time_trial()
        game.cancel_race()
        game.screen("course_selector")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.press("B")
        assert game.process.wait(12) == 0
        written = game.classic.read_bytes()
        assert written != old_profile(), "the shared session wrote no Classic progress"
        assert game.enhanced.read_bytes() == seed, "the separate Enhanced save changed"
    with Game(folder / "2-classic", args, desktop, sharing, classic=True, home=home) as game:
        game.wait(lambda: "renderer-created" in text(game.log) or text(game.states),
                  "game window", timeout=25)
        time.sleep(0.6)
        desktop.key("Escape")
        game.screen("main_menu")
        desktop.key("Escape")
        assert game.process.wait(10) == 0
        assert game.classic.read_bytes() == written, "Classic did not keep the shared progress"
        assert game.enhanced.read_bytes() == seed
    separate = {"schema": 1, "experience": "enhanced", "progress": "separate"}
    with Game(folder / "3-enhanced-separate", args, desktop, separate, home=home) as game:
        game.ready()
        game.screen("main_menu", "B")   # Ash's own Enhanced save
        game.press("B")
        assert game.process.wait(12) == 0
        assert game.classic.read_bytes() == written, "separate progress touched Classic"
        assert b"Ash" in game.enhanced.read_bytes()
    # The command alone decides: --progress needs Enhanced, and a custom
    # profile stays refused for Enhanced whichever save it uses.
    for options in (["--progress", "classic"],
                    ["--experience", "enhanced", "--progress", "classic", "--profile", "x.ini"],
                    ["--experience", "enhanced", "--progress", "both"]):
        result = subprocess.run([args.game.resolve(), "--check-data", *options], cwd=folder,
                                env=desktop.env | {"XDG_DATA_HOME": str(home)},
                                capture_output=True, timeout=10)
        assert result.returncode == 2, (options, result.stderr)


def results(folder: Path, args, desktop: Desktop):
    """Use the existing post-race diagnostic to isolate the result buttons."""
    path = ROOT / "analysis/qa_harness/scenarios/frontend-postrace-results.json"
    env = json.loads(path.read_text())["env"]
    env["MCR_FRONTEND_POST_RACE"] += ";outcome=not_qualified;qualifying=4"
    seed = seeded_profile({"drivers": [["Ash", 2]], "players": [0]})
    with Game(folder, args, desktop, {"experience": "enhanced"}, seed=seed,
              diagnostics=env) as game:
        game.ready()
        game.screen("race_results", "B")
        game.press("A", hold=0.85)
        game.screen("overall_rating")
        game.screen("not_qualified", "A")
        game.screen("main_menu", "A")
        game.quit()


def main():
    cases = {"solo": solo, "digital": digital, "mixed": mixed, "four": four, "classic": classic,
             "steering": lambda *args: independent(*args, steering=True),
             "pedals": lambda *args: independent(*args, steering=False),
             "results": results, "campaign": campaign, "shared": shared,
             "versus": lambda *args: arcade(*args, fun=False),
             "fun": lambda *args: arcade(*args, fun=True)}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--case", choices=cases, action="append")
    parser.add_argument("--game", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--shim", type=Path, default=ROOT / "analysis/raw/mcre-01/virtual-gamepad.so")
    parser.add_argument("--dat", type=Path, default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--exe", type=Path, default=ROOT / "original/asphalt-duell/AsphaltDuell.exe")
    args = parser.parse_args()
    for path in (args.game, args.shim, args.dat, args.exe):
        if not path.is_file():
            parser.error(f"Missing {path}")
    base = ROOT / "analysis/raw/mcre-01"
    base.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix="gamepad-", dir=base))
    print(folder, flush=True)
    for name in args.case or cases:
        print(name, flush=True)
        with Desktop() as desktop:
            cases[name](folder / name, args, desktop)
    print("PASS")


if __name__ == "__main__":
    main()
