"""Drive an SDL virtual pad and check the game's own screen and tick logs."""

from __future__ import annotations

import os
import time
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from pathlib import Path


BUTTONS = {"A": 0, "B": 1, "X": 2, "Y": 3, "START": 6, "LB": 9, "RB": 10,
           "UP": 11, "DOWN": 12, "LEFT": 13, "RIGHT": 14}


def text(path: Path) -> str:
    return path.read_text(errors="replace") if path.exists() else ""


@dataclass
class Sample:
    tick: int
    row: int
    instance: int
    steer: float
    throttle: float
    buttons: int
    speed: float
    health: float


def pad_samples(log: str) -> Iterator[Sample]:
    """Read complete fixed-poll observations, excluding a line still being written."""
    for line in log.splitlines(keepends=True):
        if line.startswith("pad_sample ") and line.endswith("\n"):
            _, tick, row, device, steer, throttle, buttons, speed, hp = line.split()
            yield Sample(int(tick), int(row), int(device), float(steer), float(throttle),
                         int(buttons), float(speed), float(hp))


class GamepadDriver:
    """The caller owns the command pipe and monitors the running game."""

    def __init__(self, pipe: int, states: Path, log: Path, output: Path,
                 running: Callable[[], bool]):
        self.pipe = pipe
        self.states = states
        self.log = log
        self.output = output
        self.running = running
        self.buttons = BUTTONS.copy()

    def wait(self, condition, what: str, timeout: float = 12):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            result = condition()
            if result:
                return result
            if not self.running():
                raise AssertionError(f"Game exited before {what}")
            time.sleep(0.04)
        recent = text(self.states).splitlines()[-3:]
        raise AssertionError(f"Timed out waiting for {what}. Last screens {recent}")

    def send(self, command: str):
        os.write(self.pipe, (command + "\n").encode("ascii"))

    def press(self, *names: str, slot: int = 0, hold: float = 0.14):
        for name in names:
            self.send(f"B {slot} {self.buttons[name]} 1")
            time.sleep(hold)
            self.send(f"B {slot} {self.buttons[name]} 0")
            time.sleep(0.14)

    def screen(self, name: str, *actions: str, slot: int = 0, choice: int | None = None,
               driver: int | None = None):
        self.press(*actions, slot=slot)
        # A selection can change without leaving the current screen. Do not
        # accept the preceding redraw while the new command is still queued.
        def arrived():
            lines = text(self.states).splitlines()
            row = lines[-1].split() if lines else []
            return (len(row) == 6 and row[0] == name and
                    (choice is None or row[4] == str(choice)) and
                    (driver is None or row[1] == str(driver)))
        self.wait(arrived, f"{name} choice={choice} driver={driver}")
        print(f"  {name}", flush=True)

    def sample(self, condition, *, start: int = 0, timeout: float = 12) -> Sample:
        def match():
            return next((s for s in pad_samples(text(self.log)[start:]) if condition(s)), None)

        sample = self.wait(match, "pad sample", timeout)
        print(f"  {sample}", flush=True)
        return sample

    def ready(self):
        self.wait(lambda: "game connected 0" in text(self.output), "virtual gamepad", 30)
        time.sleep(0.5)

    def assume_first_run(self):
        self.ready()
        self.screen("first_run_driver_prompt", "B")
        self.press("A", hold=0.7)
        self.screen("first_run_name_editor")
        self.screen("first_run_driver_configuration", "A")
        self.screen("main_menu", "B")

    def time_trial(self):
        self.screen("driver_picker", *(["UP"] * 6 + ["A"]))
        self.screen("single_player_setup", "A")
        # The last mode. Its button has the focus all the time.
        self.screen("single_player_setup", "DOWN", "DOWN", choice=2)
        self.screen("vehicle_selector", "A")
        self.screen("course_selector", "A")
        self.press("A")
        return self.sample(lambda s: s.instance > 0 and s.tick > 480, timeout=40)

    def pause(self, choice: int, *actions: str, slot: int = 0):
        start = len(text(self.log))
        self.press("START", slot=slot)
        self.wait(lambda: "race_box_open" in text(self.log)[start:], "pause dialog")
        self.press(*actions, slot=slot)
        self.wait(lambda: f"race_box activated={choice}" in text(self.log)[start:],
                  f"pause action {choice}")

    def cancel_race(self, *, grid=False, slot=0):
        self.pause(0 if grid else 1, "UP", "A", slot=slot)
