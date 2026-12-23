"""Keyboard controllers for the paired Fun checks. Never set a car's pose."""

from collections import deque
import math
from pathlib import Path
import struct
import subprocess

from .fun_course_route import load_course_graph, locate_face, nearest_face, segment_midpoint
from .fun_ctf_route_driver import RouteFollower, drive_mask, OFF_ROUTE


def course_graph(dat, tool, target):
    """Derive the navigation graph and capture line from the local DAT."""
    with target.open("xb") as out:
        subprocess.run([str(tool), str(dat), "41"], stdout=out, timeout=30, check=True)
    graph = load_course_graph(target)
    if graph.resource != 41 or not graph.capture_segments:
        raise ValueError("missing arena capture line")
    return graph


def objective(values):
    carrier = int(values[5])
    flag = (tuple(struct.unpack("<f", struct.pack("<I", int(v)))[0] for v in values[8:10])
            if int(values[7]) else None)
    return carrier, flag


class Navigator:
    """Chase a visible flag, then cross the capture line or hold still."""

    def __init__(self, graph):
        self.graph = graph
        self.home = segment_midpoint(graph.capture_segments[0])
        self.route = RouteFollower(graph)
        self.last_face = None
        self.history = deque()
        self.turning = False
        self.recovery = None
        self.attempt = 0

    def drive(self, tick, pos, yaw, goal):
        if goal is None:
            self.history.clear()
            self.recovery = None
            return 0
        if self.recovery is not None:
            since = tick - self.recovery
            if since < 24:
                return 6 if self.attempt % 2 else 10
            if since < 60:
                return 9 if self.attempt % 2 else 5
            self.recovery = None
            self.route.goal_key = None
        if self.route.goal_key != goal or self.route.distance(pos) > OFF_ROUTE:
            start = locate_face(self.graph, *pos, prefer=self.last_face)
            if start is None:
                start = nearest_face(self.graph, *pos)[0]
            end = locate_face(self.graph, *goal)
            if end is None:
                end = nearest_face(self.graph, *goal)[0]
            self.last_face = start
            self.route.plan(goal, pos, start, goal, end)
        self.history.append((tick, pos))
        while tick - self.history[0][0] > 64:
            self.history.popleft()
        first, origin = self.history[0]
        if tick-first >= 52 and math.dist(origin, pos) < .08 and math.dist(goal, pos) > .25:
            self.history.clear()
            self.attempt += 1
            self.recovery = tick
            return 6 if self.attempt % 2 else 10
        target = self.route.target(pos)
        error = math.remainder(math.atan2(target[1]-pos[1], target[0]-pos[0])-yaw, math.tau)
        command, self.turning = drive_mask(error, self.turning)
        return command


def pulse(age):
    # Five distinct trigger presses. The second seat holds the adjacent
    # starting position for a natural two-car elimination and respawn.
    return 16 if 0 <= age < 160 and age % 32 < 16 else 0


# A key pressed now moves the car three windows later (protocol 4).
REACTION = 12


class Driver:
    def __init__(self, config, row, delay):
        self.row = row
        self.mode = config["arena"]
        self.leader = row == config["leader"]
        self.delay = delay
        self.nav = Navigator(load_course_graph(Path(config["graph"]))) if self.mode != "death" else None
        self.start = self.release = None
        self.index = 0
        self.seen = None

    def anticipate(self, tick, pos, yaw):
        """Where the car will be when the next key takes effect."""
        before, self.seen = self.seen, (tick, pos, yaw)
        if before is None or not 0 < tick - before[0] <= 8 or math.dist(pos, before[1]) > .5:
            return pos, yaw  # the first look, or a recovery
        ahead = REACTION / (tick - before[0])
        turn = math.remainder(yaw - before[2], math.tau)
        return tuple(p + (p-q)*ahead for p, q in zip(pos, before[1])), yaw + turn*ahead

    def next(self, tick, pos, yaw, carrier, flag):
        if tick < self.delay:
            return 0
        if self.mode == "death":
            if not self.leader:
                return 4 if tick < self.delay + 60 else 0
            if self.release is None:
                if abs(yaw - math.pi/2) < .74:
                    return 10 if self.row == 0 else 6
                self.release = tick
            return pulse(tick - self.release - 48)
        if carrier != 255:
            flag = self.nav.home if carrier == self.row and self.mode == "capture" else None
        mask = self.nav.drive(tick, *self.anticipate(tick, pos, yaw), flag)
        self.index = self.nav.route.seg_idx
        return mask
