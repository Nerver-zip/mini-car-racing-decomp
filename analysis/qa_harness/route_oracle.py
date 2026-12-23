"""Run the original's route code over the native code's inputs, on every real course.

One step is the coordinator's route pass, 0x420630..0x420b8b of FUN_004201b0:
for each car the bumper probes (0x40c8a0), the line query (0x44ce00) and the
crossing rules (0x40c9f0), then the places, the whole-lap overtakes and the
catch-up factor (0x421250). A recovery first runs 0x40ab00. The original's
instructions run in Unicorn on the course bytes of the local DAT: no Wine,
window or sound. Its calls to sounds, HUD events and effects return at once.

    python -m analysis.qa_harness.route_oracle [--courses 0 4 10] [--cars 1-8] [--steps N]
    python -m analysis.qa_harness.route_oracle --cases     # named situations, one by one
    python -m analysis.qa_harness.route_oracle --places    # recoveries before any line
"""
from __future__ import annotations

import argparse
from contextlib import redirect_stdout
import hashlib
import importlib.util
import io
import math
from pathlib import Path
import random
import struct
import subprocess

from .build_shim import REPO_ROOT
from .rng_oracle import EXE, EXE_SHA

NATIVE = REPO_ROOT / "build/dev/mcr_route_replay"
DAT = REPO_ROOT / "extracted/asphalt-duell/datfile.dat"
COURSES = range(45)  # 0-39 are the race courses, 40-44 the Fun arenas
EXTENT = struct.unpack("<f", struct.pack("<f", 0.15))[0]
LAPS = 8

RECORD = struct.Struct("<12f8f5d7if4Ii2If")
MATRIX, PROBES, POSE = slice(0, 12), slice(12, 20), slice(20, 25)
FIELDS = ("last_segment", "laps", "progress", "remaining", "lap_ticks", "total_ticks", "wrong_way",
          "fraction", "forward", "start_line", "active", "candidates", "place", "passes", "over", "scale")

RACE, STACK, STOP = 0x1000000, 0x1200000, 0x1300000
COURSE, CARS, CAR_SIZE = RACE + 0x44c0, RACE + 0x234b8, 0xbb8
FACES, POINTS = 0x1540000, 0x1580000
LINES, CELLS, COUNTS, REFS = 0x1400000, 0x1480000, 0x14c0000, 0x1500000


class Route:
    """The route block of one course, as the native decoder locates it."""

    def __init__(self, native: Path, dat: Path, course: int):
        text = subprocess.run([native, dat, str(course), "--route"], check=True, capture_output=True,
                              text=True).stdout
        self.course, self.lines, self.cells, self.starts = course, [], {}, []
        for row in text.splitlines():
            name, *values = row.split()
            if name == "ROUTE":
                self.required, _, _, self.dimension = map(int, values[:4])
                self.half, self.cell = map(float, values[4:])
            elif name == "LINE":
                self.lines.append(Line(bytes.fromhex(values[0])))
            elif name == "CELL":
                self.cells[int(values[0])] = (int(values[1]), int(values[2]))
            elif name == "REFS":
                self.refs = list(map(int, values))
            else:
                self.starts.append(tuple(map(float, values)))


class Line:
    def __init__(self, raw: bytes):
        self.raw = raw
        self.a, self.b = struct.unpack_from("<3f", raw), struct.unpack_from("<3f", raw, 12)
        self.remaining, self.index, self.kind = struct.unpack_from("<ihB", raw, 32)
        self.next, second, self.previous = struct.unpack_from("<3h", raw, 44)
        self.branches = (self.next, second)[:raw[0x29]]

    def point(self, fraction: float, ahead: float) -> tuple[float, float]:
        """A place beside the line; `ahead` is measured along the racing direction."""
        x, y = self.b[0] - self.a[0], self.b[1] - self.a[1]
        length = math.hypot(x, y) or 1.0
        return (self.a[0] + fraction * x - ahead * y / length, self.a[1] + fraction * y + ahead * x / length)

    @property
    def heading(self) -> float:
        return math.atan2(self.b[0] - self.a[0], self.a[1] - self.b[1])


class Original:
    """The race coordinator, its cars and the course, with the executable's own code on them."""

    def __init__(self, route: Route, laps: int = LAPS, cars: int = 1, image: bytes | None = None):
        from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, Uc
        from unicorn.x86_const import UC_X86_REG_FPCW

        image = image or EXE.read_bytes()
        if hashlib.sha256(image).hexdigest() != EXE_SHA:
            raise ValueError("unexpected executable")
        self.cars = cars
        self.cpu = cpu = Uc(UC_ARCH_X86, UC_MODE_32)
        cpu.mem_map(0x400000, 0x80000)
        header = struct.unpack_from("<I", image, 0x3c)[0]
        for section in range(struct.unpack_from("<H", image, header + 6)[0]):
            row = header + 24 + struct.unpack_from("<H", image, header + 20)[0] + 40 * section
            address, size, offset = struct.unpack_from("<3I", image, row + 12)
            if address + size <= 0x80000:  # code, constants and data, without the resources
                cpu.mem_write(0x400000 + address, image[offset:offset + size])
        for base, size in ((RACE, 0x50000), (STACK, 0x10000), (STOP, 0x1000), (LINES, 0x200000)):
            cpu.mem_map(base, size)
        cpu.reg_write(UC_X86_REG_FPCW, 0x27f)  # the game's 53-bit x87 precision
        self.passes = [0] * cars
        self.candidates: list[int] = []
        for entry, pops in ((0x443e10, 12), (0x443fc0, 8),  # sounds: play at a place, set the pitch
                            (0x40b460, 0), (0x40c280, 0), (0x407950, 0),  # effects around the pass
                            (0x40eb50, 4)):  # HUD and bonus event of a car
            cpu.hook_add(UC_HOOK_CODE, self._skip, pops, entry, entry)
        cpu.hook_add(UC_HOOK_CODE, self._count, None, 0x42067b, 0x42067b)

        cpu.mem_write(LINES, b"".join(line.raw for line in route.lines))
        cpu.mem_write(REFS, struct.pack(f"<{len(route.refs)}H", *route.refs))
        for cell, (first, count) in route.cells.items():
            cpu.mem_write(CELLS + 4 * cell, struct.pack("<I", REFS + 2 * first))
            cpu.mem_write(COUNTS + 2 * cell, struct.pack("<h", count))
        self._write(COURSE + 0x3e98, "I", LINES)
        self._write(COURSE + 0x3f40, "I", route.dimension)
        self._write(COURSE + 0x3f48, "2f", route.cell, route.half)
        self._write(COURSE + 0x3f54, "2I", CELLS, COUNTS)
        self._write(COURSE + 0x3f68, "i", next(line.remaining for line in route.lines if line.kind == 2))
        self._write(RACE + 0x16d8, "i", 0)  # any mode but 2, Fun, which has no route pass
        self._write(RACE + 0x40ffc, "i", cars)
        self._write(RACE + 0x41018, f"{cars}i", *range(cars))
        self._write(RACE + 0x41078, "i", -1)
        for i in range(cars):  # 0x42293e..0x42297a and 0x40ab00's inputs
            car = CARS + CAR_SIZE * i
            self._write(car + 0x9f0, "I", COURSE)
            self._write(car + 0x808, "2f", -EXTENT, EXTENT)
            self._write(car + 0x8a4, "f", 1.0)
            self._write(car + 0x8b8, "i", 120)
            self._write(car + 0x904, "i", 80)
            self._write(car + 0xac0, "i", cars)
            self._write(car + 0xac4, "2i", -1, laps)
            self._write(car + 0xad0, "B", 1)
            self._write(car + 0xad4, "2i", route.required, route.required)
            self._write(car + 0xaec, "i", 1)
        self.fresh = True

    def _write(self, address: int, kind: str, *values) -> None:
        self.cpu.mem_write(address, struct.pack("<" + kind, *values))

    def read(self, address: int, kind: str):
        values = struct.unpack("<" + kind, self.cpu.mem_read(address, struct.calcsize("<" + kind)))
        return values if len(values) > 1 else values[0]

    def _count(self, cpu, address, size, _) -> None:
        from unicorn.x86_const import UC_X86_REG_EAX
        self.candidates.append(cpu.reg_read(UC_X86_REG_EAX))

    def _skip(self, cpu, address, size, pops) -> None:
        from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP
        stack = cpu.reg_read(UC_X86_REG_ESP)
        back, first = struct.unpack("<2I", cpu.mem_read(stack, 8))
        if address == 0x40eb50 and first == 2:  # 0x420af8, a new whole lap ahead of another car
            self.passes[(cpu.reg_read(UC_X86_REG_ECX) - CARS) // CAR_SIZE] += 1
        cpu.reg_write(UC_X86_REG_EAX, 0)
        cpu.reg_write(UC_X86_REG_ESP, stack + 4 + pops)
        cpu.reg_write(UC_X86_REG_EIP, back)

    def _run(self, entry: int, stop: int) -> None:
        from unicorn.x86_const import UC_X86_REG_EIP
        self.cpu.emu_start(entry, stop, count=4_000_000)
        if self.cpu.reg_read(UC_X86_REG_EIP) != stop:
            raise ValueError(f"{entry:#x} did not reach {stop:#x}")

    def _call(self, entry: int, this: int, *arguments: int) -> None:
        from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESP
        stack = STACK + 0x8000
        self._write(stack, f"{1 + len(arguments)}I", STOP, *arguments)
        self.cpu.reg_write(UC_X86_REG_ECX, this)
        self.cpu.reg_write(UC_X86_REG_ESP, stack)
        self._run(entry, STOP)

    def recover(self, index: int) -> tuple[float, ...]:
        car = CARS + CAR_SIZE * index
        self._write(car + 0xb64, "i", 0)  # supported by a face
        self._call(0x40ab00, car)
        return (*self.read(car + 0x6f8, "3d"), *self.read(car + 0x750, "2d"))

    def step(self, poses: "list[Pose]", expected: list[tuple]) -> list[dict]:
        """Take the poses and the native rotation matrices, then run the route pass."""
        from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESI, UC_X86_REG_ESP
        for i, (pose, state) in enumerate(zip(poses, expected)):
            car, position = CARS + CAR_SIZE * i, state[POSE]
            self._write(car + 0x56c, "12f", *state[MATRIX])
            self._write(car + 0x6f8, "3d", *position[:3])
            self._write(car + 0x738, "3d", *pose.velocity)
            self._write(car + 0x750, "3d", *position[3:], 0.0)
            if pose.active != 2:
                self._write(car + 0x770, "d", pose.yaw)  # a recovery before any line keeps it
            # The pass at 0x420512 has already cleared a car destroyed this tick.
            self._write(car + 0x795, "B", 0 if pose.destroy else min(pose.active, 1))
            if self.fresh:  # the setup leaves equal probe pairs behind
                self._call(0x40c8a0, car, STACK + 0x100)
        self.fresh, self.candidates = False, []
        self.cpu.reg_write(UC_X86_REG_ESI, RACE)
        self.cpu.reg_write(UC_X86_REG_EAX, self.cars)
        self.cpu.reg_write(UC_X86_REG_ESP, STACK + 0x4000)
        self._run(0x420630, 0x420b8b)
        result = []
        for i in range(self.cars):
            car = CARS + CAR_SIZE * i
            line = self.read(car + 0xaf8, "I")
            result.append(dict(zip(FIELDS, (
                (line - LINES) // 60 if line else -1, self.read(car + 0xac4, "i"), self.read(car + 0xad4, "i"),
                self.read(car + 0xacc, "i"), self.read(car + 0xadc, "i"), self.read(car + 0xae8, "i"),
                self.read(car + 0xa18, "i"), self.read(car + 0xafc, "f"), self.read(car + 0xad0, "B"),
                self.read(car + 0xad1, "B"), self.read(car + 0x795, "B"), self.candidates[i],
                self.read(RACE + 0x41018 + 4 * i, "i"), self.passes[i], 0, self.read(car + 0x8a4, "f"))))
                          | {"probes": self.read(car + 0x710, "8f")})
        return result


class Pose:
    def __init__(self, xy, yaw=0.0, velocity=(0.0, 0.0, 0.0), z=0.0, tilt=(0.0, 0.0), active=1, destroy=False):
        self.x, self.y, self.z, self.yaw = *xy, z, yaw
        self.tilt, self.velocity, self.active, self.destroy = tilt, velocity, active, destroy

    def text(self) -> str:
        return " ".join(map(repr, (self.x, self.y, self.z, self.yaw, *self.tilt, *self.velocity))) + \
            f" {self.active} {int(self.destroy)}\n"


RECOVER = Pose((0.0, 0.0), active=2)


def along(line: Line, ahead: float, fraction=0.5, reverse=False, forward=True, **options) -> Pose:
    """A car beside a line, facing the racing direction unless told otherwise."""
    yaw = line.heading + (0.0 if forward else math.pi)
    speed = -2.0 if reverse else 2.0
    return Pose(line.point(fraction, ahead), yaw, (speed * math.cos(yaw), speed * math.sin(yaw), 0.0), **options)


def carry(poses: list[Pose]) -> list[Pose]:
    """Split long moves of a car that takes no part (active 0) into short hops.

    A real car moves less than 0.1 units per tick. One step across the map
    makes the line query give up at its 33rd line, and those 33 lines then stay
    marked as visited for the rest of the race (0x44cf06..0x44cf7b).
    """
    result, last = [], None
    for pose in poses:
        if pose.active == 2:
            result.append(pose)
            continue
        if last and pose.active == 0:
            hops = math.ceil(math.hypot(pose.x - last.x, pose.y - last.y) / 0.9)
            for hop in range(1, hops):
                part = hop / hops
                result.append(Pose((last.x + part * (pose.x - last.x), last.y + part * (pose.y - last.y)),
                                   pose.yaw, active=0))
        result.append(pose)
        last = pose
    return result


def over(line: Line, backwards=False, **options) -> list[Pose]:
    """Drive across one line. The car faces the way it moves."""
    sides = (0.155, -0.155) if backwards else (-0.155, 0.155)  # the bumpers just clear the line
    return [along(line, side, forward=not backwards, **options) for side in sides]


def drive(route: Route, seed: int, steps: int) -> list[Pose]:
    """Laps, jumps to any other part, turns, U-turns, line-end hits, destruction and recovery."""
    draw = random.Random(seed)
    lines, poses, at = route.lines, [along(route.lines[0], -0.4)], 0
    while len(poses) < steps:
        kind = draw.random()
        if kind < 0.45:  # keep to the course, mostly along it
            for _ in range(draw.choice((5, 20, 60, len(lines)))):
                poses += over(lines[at], fraction=draw.uniform(0.02, 0.98))
                at = lines[at].next
        elif kind < 0.60:  # jump: land beside any line, on either side, in any attitude
            at = draw.randrange(len(lines))
            if draw.random() < 0.95:
                poses.append(along(lines[at], -0.155, active=0))
            poses.append(along(lines[at], draw.uniform(-0.6, 0.6), draw.uniform(-0.2, 1.2),
                               draw.random() < 0.3, draw.random() < 0.7,
                               z=draw.uniform(0, 3), tilt=(draw.uniform(-1, 1), draw.uniform(-1, 1))))
        elif kind < 0.72:  # drive the course backwards
            for _ in range(draw.randint(1, 30)):
                poses += over(lines[at], backwards=True)
                at = lines[at].previous
        elif kind < 0.80:  # shuttle over one line, often the finish or a required one
            special = [i for i, line in enumerate(lines) if line.kind]
            at = draw.choice(special) if draw.random() < 0.8 else at
            poses.append(along(lines[at], -0.155, active=0))
            for _ in range(draw.randint(1, 6)):
                poses += over(lines[at], backwards=draw.random() < 0.5)
        elif kind < 0.86:  # the exact ends and places on the line
            line = lines[at]
            poses += [Pose(line.a[:2], line.heading), Pose(line.b[:2], line.heading),
                      along(line, 0.0, draw.choice((0.0, 0.5, 1.0)))]
        elif kind < 0.92:  # stand still or roll backwards for longer than the warning needs
            last = poses[-1]
            if draw.random() < 0.5:  # after the last line went by backwards
                poses += over(lines[at], backwards=True)
                last = poses[-1]
            forward = draw.random() < 0.7
            speed = 1.0 if forward else -1.0
            poses += [Pose((last.x, last.y), last.yaw,
                           (speed * math.cos(last.yaw), speed * math.sin(last.yaw), 0.0))
                      ] * draw.choice((3, 239, 240, 241, 300))
        elif kind < 0.97:  # destroyed, carried on by nothing, then recovered
            last = poses[-1]
            poses.append(Pose((last.x, last.y), last.yaw, last.velocity, destroy=True))
            poses += [Pose((last.x, last.y), last.yaw, last.velocity, active=0)] * draw.randint(1, 5)
            poses.append(RECOVER)
        elif draw.random() < 0.3:  # off the map
            poses.append(Pose((draw.uniform(-3, 3) * route.half, draw.uniform(-3, 3) * route.half)))
    return carry(poses)[:steps]


# Named situations. Each returns poses and a check of the states that both
# programs agreed on, or None when the course lacks what it needs.
def lap(route: Route, start=0) -> list[int]:
    """Line numbers of one lap, taking the first branch at a fork."""
    order, at = [], start
    while not order or at != start:
        order.append(at)
        at = route.lines[at].next
    return order


def path(route: Route, order) -> list[Pose]:
    return [pose for i in order for pose in cross(route.lines[i])]


def cross(line: Line, backwards=False, **options) -> list[Pose]:
    """Bring the car to a line without testing what lies between, then drive across."""
    before, after = over(line, backwards, **options)
    return [Pose((before.x, before.y), before.yaw, active=0), before, after]


def required(route: Route, order) -> list[int]:
    return [k for k, i in enumerate(order) if route.lines[i].kind == 1]


def case_whole_lap(route):
    order = lap(route)
    def check(states):
        laps = [state["laps"] for state in states]
        return laps[2] == 0 and laps[-2] == 0 and laps[-1] == 1 and states[-1]["progress"] == 0 and \
            states[-2]["progress"] == route.required and not any(state["wrong_way"] for state in states)
    return path(route, order + [order[0]]), check


def case_longest_legal_shortcut(route):
    """Drive only the lines the rules need: the required checkpoints and the finish."""
    order = lap(route)
    needed = [order[0]] + [order[k] for k in required(route, order)] + [order[0]]
    return path(route, needed), lambda states: states[-1]["laps"] == 1 and \
        not any(state["wrong_way"] for state in states)


def case_skipped_checkpoint(route):
    """Pass one required checkpoint by. The finish refuses the lap and places stay frozen."""
    order = lap(route)
    skipped = required(route, order)[0]
    rest = order[:skipped] + order[skipped + 1:] + [order[0]]
    frozen = route.lines[order[skipped - 1]].remaining if skipped > 1 else route.lines[order[0]].remaining
    def check(states):
        end = states[-1]
        return end["laps"] == 0 and end["progress"] == 0 and end["start_line"] == 1 and \
            end["remaining"] == frozen and not any(state["wrong_way"] for state in states)
    return path(route, rest), check


def case_missed_checkpoint_later(route):
    """Go round again after a refused lap: the missed checkpoint still counts, then the lap."""
    order = lap(route)
    skipped = required(route, order)[0]
    first = order[:skipped] + order[skipped + 1:]
    return path(route, first + order + [order[0]]), \
        lambda states: states[3 * len(first) + 2]["laps"] == 0 and states[-1]["laps"] == 1


def case_checkpoints_backwards(route):
    """The direction of a crossing does not matter to checkpoints or to the lap."""
    order = lap(route)
    poses = cross(route.lines[order[0]], backwards=True)
    for k in required(route, order):
        poses += cross(route.lines[order[k]], backwards=True)
    poses += cross(route.lines[order[0]], backwards=True)
    return poses, lambda states: states[2]["laps"] == 0 and states[-1]["laps"] == 1 and not states[-1]["forward"]


def case_checkpoints_out_of_order(route):
    order = lap(route)
    marks = required(route, order)
    if len(marks) < 2:
        return None
    poses = path(route, [order[0], order[marks[1]], order[marks[0]], order[0]])
    return poses, lambda states: states[-1]["laps"] == 0 and states[-1]["progress"] == 1


def case_finish_shuttle(route):
    """Back and forth over the finish counts one lap at most."""
    order = lap(route)
    line = route.lines[order[0]]
    poses = path(route, order) + cross(line)
    for _ in range(5):
        poses += cross(line, backwards=True) + cross(line)
    return poses, lambda states: max(state["laps"] for state in states) == 1


def case_land_behind(route):
    """A jump back repeats lines. Progress and the distance left never get worse."""
    order = lap(route)
    mark = required(route, order)[0]
    back = order[max(1, mark - 12):mark + 1]
    def check(states):
        after = states[3 * (mark + 1) - 1:]
        return all(state["progress"] == 1 for state in after) and \
            all(b["remaining"] <= a["remaining"] for a, b in zip(after, after[1:])) and \
            not any(state["wrong_way"] for state in states)
    return path(route, order[:mark + 1] + back), check


def case_high_flight(route):
    """Three units up, pitched and rolled: the crossings are the same as on the road."""
    order = lap(route)
    poses = [pose for i in order + [order[0]] for pose in cross(route.lines[i], z=3.0, tilt=(0.5, -0.4))]
    return poses, lambda states: states[-1]["laps"] == 1


def _reversed(route, held):
    order = lap(route)
    k = min(6, len(order) - 2)
    line = route.lines[order[k]]
    return order, k, path(route, order[:k + 1]) + cross(line, backwards=True) + \
        [along(line, -0.155, forward=False)] * held


def case_warning_starts(route):
    """The count starts on the crossing tick. The display needs more than 240."""
    _, k, poses = _reversed(route, 240)
    base = 3 * (k + 1)
    return poses, lambda states: states[base - 1]["wrong_way"] == 0 and \
        [state["wrong_way"] for state in states[base + 2:]] == list(range(1, 242))


def case_warning_needs_a_line(route):
    """Turning round between two lines never warns: only a crossing sets the direction."""
    order = lap(route)
    line = route.lines[order[3]]
    poses = path(route, order[:4]) + [along(line, 0.155, forward=False)] * 400
    return poses, lambda states: not any(state["wrong_way"] for state in states)


def case_warning_survives_the_turn(route):
    """Facing the right way again is not enough until the next forward crossing."""
    order, k, poses = _reversed(route, 300)
    line = route.lines[order[k]]
    held = len(poses)
    poses += [along(line, -0.155)] * 20 + [along(line, 0.155)]
    return poses, lambda states: states[held - 1]["wrong_way"] == 301 and \
        states[held + 19]["wrong_way"] == 321 and states[-1]["wrong_way"] == 0


def case_warning_stops_in_reverse_gear(route):
    """Rolling backwards clears the count at once, but the direction stays wrong."""
    order, k, poses = _reversed(route, 300)
    line = route.lines[order[k]]
    held = len(poses)
    poses += [along(line, -0.155, forward=False, reverse=True), along(line, -0.155, forward=False)]
    return poses, lambda states: states[held]["wrong_way"] == 0 and not states[held]["forward"] and \
        states[held + 1]["wrong_way"] == 1


def case_land_against_the_course(route):
    """A jump that lands facing the wrong way warns only after a line goes by backwards."""
    order = lap(route)
    far = route.lines[order[len(order) // 2]]
    earlier = route.lines[order[len(order) // 2 - 1]]
    landing = along(far, 0.155, forward=False)
    poses = path(route, order[:3])
    start = len(poses)
    poses += [Pose((landing.x, landing.y), landing.yaw, active=0)] + [landing] * 300
    poses += cross(earlier, backwards=True) + [along(earlier, -0.155, forward=False)] * 240
    def check(states):
        return not any(state["wrong_way"] for state in states[:start + 301]) and states[-1]["wrong_way"] == 241
    return poses, check


def case_beside_the_line(route):
    """Passing just beyond the end of the finish line does not cross it."""
    line = route.lines[0]
    x = line.a[0] - 0.01 * (line.b[0] - line.a[0])
    y = line.a[1] - 0.01 * (line.b[1] - line.a[1])
    dx, dy = math.cos(line.heading), math.sin(line.heading)
    poses = [Pose((x + side * dx, y + side * dy), line.heading) for side in (-0.25, 0.25)]
    return poses, lambda states: states[-1]["laps"] == -1 and states[-1]["last_segment"] != 0


def case_recovery_after_a_shortcut(route):
    """The car returns to the last line it crossed, wherever that was, and keeps its progress."""
    order = lap(route)
    mark = required(route, order)[0]
    far = order[mark - 1]
    poses = path(route, [order[0], far])
    last = poses[-1]
    dead = Pose((last.x, last.y), last.yaw, destroy=True)
    waiting = Pose((last.x, last.y), last.yaw, active=0)
    poses += [dead] + [waiting] * 5 + [RECOVER]
    def check(states):
        return states[-1]["last_segment"] == far and states[-1]["laps"] == 0 and \
            states[-1]["remaining"] == route.lines[far].remaining and states[-1]["active"] == 1
    return poses, check


def case_destroyed_on_the_line(route):
    """A car destroyed in the tick that carries it over the line does not cross it."""
    order = lap(route)
    carried, before, after = cross(route.lines[order[0]])
    after.destroy = True
    return path(route, order) + [carried, before, after], lambda states: states[-1]["laps"] == 0


def case_after_the_finish(route):
    """After the last lap nothing counts any more, but the direction still follows the lines."""
    order = lap(route)
    line = route.lines[order[4]]
    poses = path(route, (order * LAPS) + order[:5]) + cross(line, backwards=True) + \
        [along(line, -0.155, forward=False)] * 240
    return poses, lambda states: states[-1]["laps"] == LAPS and states[-1]["progress"] == 0 and \
        states[-1]["remaining"] == route.lines[order[0]].remaining and states[-1]["wrong_way"] == 241


def case_either_branch(route):
    """Both branches of every fork lead to a valid lap."""
    forks = {i: line.branches for i, line in enumerate(route.lines) if len(set(line.branches)) > 1}
    if not forks:
        return None
    poses, counts = [], []
    for fork, branches in forks.items():
        for branch in branches:
            order, at = [], 0
            while not order or at != 0:
                order.append(at)
                at = branch if at == fork else route.lines[at].next
            poses += path(route, order)
            counts.append(len(poses))
    poses += cross(route.lines[0])
    return poses, lambda states: states[-1]["laps"] == len(counts)


CASES = {name[5:]: value for name, value in list(globals().items()) if name.startswith("case_")}


def replay(native: Path, dat: Path, route: Route, grid: list[list[Pose]], laps: int = LAPS) -> list[list[tuple]]:
    """Native states by step and car. `grid` holds each car's poses."""
    text = "".join(pose.text() for step in zip(*grid, strict=True) for pose in step)
    data = subprocess.run([native, dat, str(route.course), "--replay", repr(EXTENT), str(laps), str(len(grid))],
                          check=True, input=text.encode(), capture_output=True).stdout
    records = list(RECORD.iter_unpack(data))
    if len(records) != sum(map(len, grid)):
        raise ValueError("short native replay")
    return [records[i:i + len(grid)] for i in range(0, len(records), len(grid))]


def compare(route: Route, grid: list[list[Pose]], states: list[list[tuple]], laps: int = LAPS):
    """Return the original's states by step and car. Raise at the first difference."""
    original = Original(route, laps, len(grid))
    result, worst = [], 0.0
    for step, (poses, state) in enumerate(zip(zip(*grid), states)):
        for i, pose in enumerate(poses):
            if pose.active == 2:
                place = original.recover(i)
                error = max(abs(a - b) for a, b in zip(place, state[i][POSE]))
                worst = max(worst, error)
                if error > 1e-6:
                    raise ValueError(f"course {route.course} step {step}: recovery {place}, native {state[i][POSE]}")
        values = original.step(poses, state)
        for i, value in enumerate(values):
            native = dict(zip(FIELDS, state[i][25:])) | {"probes": state[i][PROBES]}
            if native["over"]:  # the native results close with the race, and the places stay as they were
                for name in ("over", "place", "passes"):
                    native[name] = value[name]
            if value != native:
                wrong = {name: (value[name], native[name]) for name in value if value[name] != native[name]}
                raise ValueError(f"course {route.course} step {step} car {i}: (original, native) {wrong}")
        result.append(values)
    return result, worst


def run_places(args) -> None:
    """0x40ab00 for a car that crossed no line and has no road below, on every road face."""
    total = 0
    for course in args.courses:
        route = Route(args.native, args.dat, course)
        rows = [line.split() for line in subprocess.run(
            [args.native, args.dat, str(course), "--places"], check=True, capture_output=True,
            text=True).stdout.splitlines()]
        points = [tuple(map(float, row[1:])) for row in rows if row[0] == "POINT"]
        faces = [row[1:] for row in rows if row[0] == "FACE"]
        original = Original(route)
        original._write(COURSE + 0x3850, "2I", POINTS, FACES)
        original.cpu.mem_write(POINTS, b"".join(struct.pack("<3f", *point) for point in points))
        original.cpu.mem_write(FACES, b"".join(
            struct.pack("<6h16x", *map(int, face[:6])) for face in faces))
        for index, face in enumerate(faces):
            original._write(CARS + 0xaf8, "I", 0)
            original._write(CARS + 0xb60, "2i", index, -1)
            original._write(CARS + 0x6f8, "3d", 1e3, 1e3, -1e3)
            original._call(0x40ab00, CARS)
            x, y, z = map(float, face[6:])
            expected = (x, y, z + struct.unpack("<f", struct.pack("<f", 0.2))[0])
            if original.read(CARS + 0x6f8, "3d") != expected:
                raise ValueError(f"course {course} face {index}: {original.read(CARS + 0x6f8, '3d')}, "
                                 f"native {expected}")
        total += len(faces)
    print(f"PASS {total} faces of {len(args.courses)} courses")


def run_cases(args) -> None:
    routes = [Route(args.native, args.dat, course) for course in args.courses]
    failed = []
    for name, case in CASES.items():
        ran, wrong = 0, []
        for route in routes:
            made = case(route)
            if made is None:
                continue  # the course has no fork, or too few checkpoints
            poses, check = made
            hops = carry(poses)
            laps = 8 if name != "either_branch" else 40
            states, _ = compare(route, [hops], replay(args.native, args.dat, route, [hops], laps), laps)
            own = {id(pose) for pose in poses}
            states = [state for pose, (state,) in zip(hops, states) if id(pose) in own]
            ran += 1
            if not check(states):
                wrong.append(route.course)
        if wrong:
            failed.append(name)
        print(f"{name}: {ran} courses", f"UNEXPECTED on {wrong}" if wrong else "as expected")
    if failed:
        raise ValueError(f"unexpected outcome in {', '.join(failed)}")
    print(f"PASS {len(CASES)} situations")


def run_drives(args) -> None:
    totals: dict[str, int] = {}
    worst = 0.0
    for course in args.courses:
        route = Route(args.native, args.dat, course)
        grid = [drive(route, (args.seed * 1000 + course) * 8 + car, args.steps) for car in range(args.cars)]
        states, error = compare(route, grid, replay(args.native, args.dat, route, grid))
        worst = max(worst, error)
        row = {"steps": len(states) * args.cars,
               "recoveries": sum(pose.active == 2 for poses in grid for pose in poses),
               "laps": 0, "checkpoints": 0, "refused finishes": 0, "warnings": 0, "place changes": 0,
               "whole laps ahead": sum(car["passes"] for car in states[-1]), "most candidates": 0}
        for a, b in ((a, b) for before, after in zip(states, states[1:]) for a, b in zip(before, after)):
            row["laps"] += a["laps"] != b["laps"]
            row["checkpoints"] += b["progress"] > a["progress"]
            row["refused finishes"] += bool(b["start_line"] and b["last_segment"] != a["last_segment"]
                                            and b["laps"] == a["laps"])
            row["warnings"] += b["wrong_way"] == 241
            row["place changes"] += a["place"] != b["place"]
            row["most candidates"] = max(row["most candidates"], b["candidates"])
        for name, value in row.items():
            totals[name] = max(totals.get(name, 0), value) if name.startswith("most") \
                else totals.get(name, 0) + value
        print(f"course {course}:", ", ".join(f"{value} {name}" for name, value in row.items()), flush=True)
    print(f"PASS {len(args.courses)} courses:", ", ".join(f"{value} {name}" for name, value in totals.items()),
          f"; recovery error at most {worst:.3g}")


# Courses with long shortcuts (9, 10), jumps (15), neighbouring stretches (5, 18),
# forks, bridges (4, 34), one checkpoint (32) and many (34).
REPRESENTATIVE = ("0", "4", "5", "6", "9", "10", "15", "18", "30", "32", "34")
# The certification suite's share: every situation on those, every road face,
# and a shorter random drive of several cars on every course.
CHECKS = {"route-situations": ["--cases", "--courses", *REPRESENTATIVE],
          "route-recovery-places": ["--places"],
          "route-drives": ["--cars", "3", "--steps", "1000", "--seed", "2"]}


def check(name: str, native: Path) -> dict:
    args = arguments([*CHECKS[name], "--native", str(native)])
    with redirect_stdout(io.StringIO()) as log:
        run(args)
    return dict(status="PASS", mode="instructions", evidence_class="unicorn", exe_sha256=EXE_SHA,
                producer_sha256=hashlib.sha256(native.read_bytes()).hexdigest(),
                courses=len(args.courses), summary=log.getvalue().splitlines()[-1])


def arguments(words: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--native", type=Path, default=NATIVE)
    parser.add_argument("--dat", type=Path, default=DAT)
    parser.add_argument("--courses", type=int, nargs="*", help="default: all, or 0-39 with --cases")
    parser.add_argument("--cars", type=int, default=1, choices=range(1, 9))
    parser.add_argument("--steps", type=int, default=6000)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--local", action="store_true", help="exit 77 without the game or Unicorn")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--cases", action="store_true", help="run the named situations instead")
    mode.add_argument("--places", action="store_true", help="run the recovery on every road face instead")
    args = parser.parse_args(words)
    if not args.courses:
        args.courses = list(range(40) if args.cases else COURSES)
    return args


def run(args: argparse.Namespace) -> None:
    (run_places if args.places else run_cases if args.cases else run_drives)(args)


def main() -> int:
    args = arguments()
    if args.local and not (args.dat.is_file() and EXE.is_file() and importlib.util.find_spec("unicorn")):
        print("SKIP needs the local game files and Unicorn")
        return 77
    try:
        run(args)
    except ValueError as error:
        print("FAIL", error)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
