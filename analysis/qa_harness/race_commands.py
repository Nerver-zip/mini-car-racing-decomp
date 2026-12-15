"""Circuit command observations for a grid with one or more human rows.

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
CONTROLLER = struct.Struct("<4s4I572s")  # CPU1, command sequence, after, tick, phase, controller
DECIDE, REFRESH, HOLD, HUMAN = 0x420250, 0x403ddd, 0x403899, 0x4480c8
LATCH_WORDS = (0x894, 0x898, 0x89c, 0x8a8, 0xb78, 0xb84)
CLEAR = 0xa38 - CAR_START


@dataclass(frozen=True)
class Command:
    steering: float
    throttle: float
    buttons: int
    clear_ack: bool = False
    clear_contact: bool = False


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
    controller: bytes | None = None  # after the latch, private
    segment: int | None = None       # input, relative to this process's route table
    controller_before: bytes | None = None


def decode(data: bytes, end: int, frames, controls, *, controller: bytes | None = None):
    """Check exact P0 polling, P1 evaluation and reapplication order on this grid."""
    return decode_grid(data, end, frames, controls, players=2, controller=controller)[1]


def route_index(pointer, base, count):
    """Resolve +0xaf8 against the launch's CPU route table, never a native position."""
    require(base and 0 < count <= 32768 and
            (not pointer or (0 <= pointer-base < count*60 and (pointer-base) % 60 == 0)),
            "invalid CPU route address")
    return (pointer-base)//60 if pointer else -1


def decode_grid(data: bytes, end: int, frames, controls, *, players: int, controller: bytes | None = None,
                sequence_start: int = 0, additional_controls=(), human_rows=None):
    """Reject missing, extra, reordered or unsupported writes before admitting a grid."""
    require(2 <= players <= 8 and all(len(frame.cars) == players for frame in frames),
            "wrong participant count")
    streams = (controls, *additional_controls)
    humans = len(streams)
    if human_rows is None:
        human_rows = tuple(range(humans))
    require(len(human_rows) == humans and len(set(human_rows)) == humans
            and all(0 <= i < players for i in human_rows), "invalid human rows")
    require(humans < players, "expected at least one computer")
    computers = players - humans
    require(0 <= end <= 4000 and len(frames) == end+3 and all(len(stream) == end+1 for stream in streams),
            "wrong observation range")
    require(len(data) == (4*computers*(end+2)+2*humans*(end//6+1))*ROW.size, "incomplete command stream")
    rows = ROW.iter_unpack(data)
    if controller is not None:
        require(len(controller) == 2*computers*(end+2)*CONTROLLER.size, "incomplete CPU1 stream")
        snapshots = CONTROLLER.iter_unpack(controller)

    def snapshot(row):
        tag, seq, after, sample, phase, state = next(snapshots)
        require((tag, seq, after, sample, phase) == (b"CPU1", row[0], row[9], row[2], row[1]),
                f"wrong controller order at tick {tick}")
        require(struct.unpack_from("<3I", state, 0x164) == row[10:13],
                f"stale controller command at tick {tick}")
        return state

    # Consecutive races reset the game tick, but the process-wide
    # command sequence and both random streams continue.
    sequence = sequence_start

    def read(site, phase, after=0, fresh=0):
        nonlocal sequence
        row = next(rows)
        role = 1 if site == HUMAN else 2
        sample = max(0, tick)
        require(row[:10] == (sequence, phase, sample, sample, players, humans, who, role, site, after)
                and row[13] == fresh, f"wrong command order at tick {tick}, sequence {sequence}")
        sequence += 1
        return row

    def observation(row):
        car = row[-1]
        prev = frames[tick+1].cars[row[6]]
        # The coordinator can refresh +0xb68/+0xb6c between hooks. Only
        # expose reads with a known origin in the preceding publication.
        fields = ((0x795, 1), (0x750, 8), (0xad4, 4), (0xaf8, 4))
        if controller is not None:
            fields += ((0x6f8, 24), (0x730, 24), (0x758, 8), (0x798, 14),
                       (0x7b8, 4), (0x7cc, 4), (0x7e0, 4), (0x860, 8), (0x8f8, 8),
                       (0x910, 108), (0xa0c, 4), (0xa38, 16), (0xacc, 8), (0xb88, 4))
        for off, size in fields:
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

    decisions = {i: [] for i in range(players) if i not in human_rows}
    previous_command = {}
    for tick in range(-1, end+1):
        draws = frames[tick+1].draws
        if tick >= 0 and tick % 6 == 0:
            for who, stream in zip(human_rows, streams, strict=True):
                human, _ = latch(HUMAN, 3)
                observation(human)
                require(human[10:13] == struct.unpack("<3I", struct.pack("<ffI", *stream[tick])),
                        f"wrong P{who} poll at tick {tick}")
                require(draws <= human[14], f"wrong P{who} RNG interval at tick {tick}")
                draws = human[14]
        phase = 1 if tick == -1 else 2
        fresh = tick == -1 or tick % 4 == 0
        for who, result in decisions.items():
            enter = read(DECIDE, phase, fresh=int(fresh))
            active, forward, progress = observation(enter)
            a, b = latch(REFRESH if fresh else HOLD, phase)
            leave = read(DECIDE, phase, 1, int(fresh))
            require(leave[10:13] == a[10:13] and leave[-1] == b[-1],
                    f"post-latch command mismatch at tick {tick}")
            if not fresh:
                require(enter[10:13] == a[10:13] == previous_command[who], f"held command changed at tick {tick}")
            previous = previous_command[who] = a[10:13]
            # VA 0x403d71 can clear the action acknowledgement before the call.
            expected = bytearray(enter[-1])
            cleared = fresh and bool(expected[CLEAR])
            if cleared:
                expected[CLEAR] = 0
            clear_contact = False
            steering, throttle = struct.unpack("<ff", struct.pack("<II", *previous[:2]))
            require(math.isfinite(forward) and abs(steering) <= 1 and abs(throttle) <= 1,
                    f"invalid observation or command at tick {tick}")
            require(draws <= enter[14] <= a[14] <= leave[14] <= frames[tick+2].draws,
                    f"wrong RNG interval at tick {tick}")
            draws = leave[14]
            before = after = segment = None
            if controller is not None:
                before, after = snapshot(enter), snapshot(leave)
                # 0x403be4..c11 gates the 0x404aa3 contact-latch clear.
                contact = 0xa39 - CAR_START
                clear_contact = bool(fresh and active and before[0x178] and not after[0x214]
                                     and not expected[0xad3 - CAR_START] and before[0x141]
                                     and expected[contact])
                if clear_contact:
                    expected[contact] = 0
                require(fresh or before == after, f"controller changed on hold at tick {tick}")
                require(before[0x110:0x160] == after[0x110:0x160] and
                        (not result or result[-1].controller[0x110:0x160] == before[0x110:0x160]),
                        f"changed CPU setup at tick {tick}")
                if result:
                    prev = result[-1].controller
                    require(before[:0x178] == prev[:0x178] and before[0x179:] == prev[0x179:],
                            f"unexpected between-call write at tick {tick}")
                # CPU1 driving projection. Candidate scratch, command, route,
                # counters and tactic state are the only writable areas.
                for lo, hi in ((0, 0x30), (0x110, 0x160), (0x170, 0x17c), (0x1ac, 0x1b0),
                               (0x1b8, 0x1bc), (0x1fc, 0x200), (0x20c, 0x214),
                               (0x21c, 0x22c), (0x238, 0x23c)):
                    require(before[lo:hi] == after[lo:hi],
                            f"unexpected controller write {lo:#x} at tick {tick}")
                base, _, count = struct.unpack_from("<3I", before, 0x154)
                ptr, = struct.unpack_from("<I", enter[-1], 0xaf8-CAR_START)
                segment = route_index(ptr, base, count)
                if fresh and active:
                    require(struct.unpack_from("<i", after, 0x160)[0] == segment,
                            f"wrong CPU segment at tick {tick}")
            require(expected == a[-1], f"unexpected decision write at tick {tick}")
            result.append(Decision(tick, fresh, Command(steering, throttle, previous[2], cleared, clear_contact),
                                   active, forward, progress, enter[14], leave[14], after, segment, before))
    return decisions
