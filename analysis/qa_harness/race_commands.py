"""The Versus observation boundary for one local player and one computer driver.

Each decision encloses exactly one input latch. Verify both the live call stack
and the permitted side effects before exposing a compact replay command.
Vehicle bytes are private diagnostic input. They are never replay commands.
"""
from __future__ import annotations

from dataclasses import dataclass
import math
import struct

from .fun_capture import CAR_SIZE, CAR_START, require

SCHEMA = "mcr.versus-commands.v1"
ROW = struct.Struct(f"<15I{CAR_SIZE}s")
DECIDE, REFRESH, HOLD, HUMAN = 0x420250, 0x403ddd, 0x403899, 0x4480c8
LATCH_WORDS = (0x894, 0x898, 0x89c, 0x8a8, 0xb78, 0xb84)
CLEAR = 0xa38 - CAR_START


@dataclass(frozen=True)
class Command:
    steering: float
    throttle: float
    buttons: int
    clear_ack: bool = False


@dataclass(frozen=True)
class Decision:
    tick: int  # -1 is the coordinator's initialization update
    refresh: bool
    command: Command
    active: int
    forward_x: float
    checkpoint: int
    draws_before: int
    draws_after: int


def decode(data: bytes, end: int, frames, controls):
    """Check exact P0 polling, P1 evaluation and reapplication order on this grid."""
    require(0 <= end <= 4000 and len(frames) == end+3 and len(controls) == end+1,
            "wrong observation range")
    require(len(data) == (4*(end+2)+2*(end//6+1))*ROW.size, "incomplete command stream")
    rows = ROW.iter_unpack(data)
    sequence = 0

    def read(site, phase, after=0, fresh=0):
        nonlocal sequence
        row = next(rows)
        driver = int(site != HUMAN)
        sample = max(0, tick)
        require(row[:10] == (sequence, phase, sample, sample, 2, 1, driver, 1+driver, site, after)
                and row[13] == fresh, f"wrong command order at tick {tick}, sequence {sequence}")
        sequence += 1
        return row

    def observation(row):
        car = row[-1]
        prev = frames[tick+1].cars[row[6]]
        # The coordinator can refresh +0xb68/+0xb6c between hooks. Only
        # expose reads with a known origin in the preceding publication.
        for off, size in ((0x795, 1), (0x750, 8), (0xad4, 4), (0xaf8, 4)):
            i = off - CAR_START
            require(car[i:i+size] == prev[i:i+size], f"stale observation {off:#x} at tick {tick}")
        return (car[0x795-CAR_START], struct.unpack_from("<d", car, 0x750-CAR_START)[0],
                struct.unpack_from("<i", car, 0xad4-CAR_START)[0])

    def latch(site, phase):
        a, b = read(site, phase), read(site, phase, 1)
        require(a[10:15] == b[10:15], f"latch arguments or RNG changed at tick {tick}")
        expected = bytearray(a[-1])
        for off in LATCH_WORDS:
            i = off - CAR_START
            expected[i:i+4] = b[-1][i:i+4]
        require(b[-1] == expected, f"unexpected latch write at tick {tick}")
        targets = tuple(struct.unpack_from("<I", b[-1], off-CAR_START)[0]
                        for off in (0x8a8, 0xb78, 0x89c, 0xb84))
        require(targets == (*a[10:13], a[12]), f"incorrect latch result at tick {tick}")
        return a, b

    result = []
    previous = None
    for tick in range(-1, end+1):
        if tick >= 0 and tick % 6 == 0:
            human, _ = latch(HUMAN, 3)
            observation(human)
            require(human[10:13] == struct.unpack("<3I", struct.pack("<ffI", *controls[tick])),
                    f"wrong P0 poll at tick {tick}")
        phase = 1 if tick == -1 else 2
        fresh = tick == -1 or tick % 4 == 0
        enter = read(DECIDE, phase, fresh=int(fresh))
        active, forward, progress = observation(enter)
        a, b = latch(REFRESH if fresh else HOLD, phase)
        leave = read(DECIDE, phase, 1, int(fresh))
        require(leave[10:13] == a[10:13] and leave[-1] == b[-1],
                f"post-latch command mismatch at tick {tick}")
        if not fresh:
            require(enter[10:13] == previous == a[10:13], f"held command changed at tick {tick}")
        previous = a[10:13]
        # VA 0x403d71 can clear the action acknowledgement before the call.
        expected = bytearray(enter[-1])
        cleared = fresh and bool(expected[CLEAR])
        if cleared:
            expected[CLEAR] = 0
        require(expected == a[-1], f"unexpected decision write at tick {tick}")
        steering, throttle = struct.unpack("<ff", struct.pack("<II", *previous[:2]))
        require(math.isfinite(forward) and abs(steering) <= 1 and abs(throttle) <= 1,
                f"invalid observation or command at tick {tick}")
        require(frames[tick+1].draws <= enter[14] <= a[14] <= leave[14] <= frames[tick+2].draws,
                f"wrong RNG interval at tick {tick}")
        result.append(Decision(tick, fresh, Command(steering, throttle, previous[2], cleared),
                               active, forward, progress, enter[14], leave[14]))
    return result
