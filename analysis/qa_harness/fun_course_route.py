"""Wall-aware route planning over a decoded course's drivable face graph (MCR-12 QA aid).

Input is the text dump written by course_graph_dump.cpp (native decoder, read-only
DAT). Faces are triangles; a neighbor index >= 0 is a drivable shared edge and a
negative index is a physical barrier (see include/mcr/formats/asphalt_duell_course.hpp).

This module is pure Python and never touches the game. It is used only to choose
waypoints for the QA steering controller (fun_ctf_route_driver.py).
"""

from __future__ import annotations

import heapq
import math
from dataclasses import dataclass, field
from pathlib import Path

Point = tuple[float, float]


@dataclass
class Face:
    index: int
    verts: tuple[int, int, int]
    neighbors: tuple[int, int, int]
    layer: int
    flags: int
    face_id: int
    xy: tuple[Point, Point, Point] = field(default_factory=tuple)
    centroid: Point = (0.0, 0.0)


@dataclass
class CourseGraph:
    resource: int
    faces: list[Face]
    vertices: list[tuple[float, float, float]]
    capture_segments: list[tuple[Point, Point]]
    starts: list[tuple[float, float, float]]
    adjacency: dict[int, list[int]]
    barrier_edges: list[tuple[Point, Point]]


def load_course_graph(dump_path: Path) -> CourseGraph:
    """Parse the course_graph_dump.cpp text output."""
    resource = -1
    vertices: dict[int, tuple[float, float, float]] = {}
    faces: dict[int, Face] = {}
    segments: list[tuple[Point, Point]] = []
    starts: list[tuple[float, float, float]] = []
    for line in dump_path.read_text(encoding="ascii").splitlines():
        p = line.split()
        if not p:
            continue
        if p[0] == "COURSE":
            resource = int(p[1])
        elif p[0] == "V":
            vertices[int(p[1])] = (float(p[2]), float(p[3]), float(p[4]))
        elif p[0] == "F":
            i = int(p[1])
            faces[i] = Face(
                index=i,
                verts=(int(p[2]), int(p[3]), int(p[4])),
                neighbors=(int(p[5]), int(p[6]), int(p[7])),
                layer=int(p[8]),
                flags=int(p[9]),
                face_id=int(p[10]),
            )
        elif p[0] == "SEG" and p[2] == "2":
            segments.append(((float(p[4]), float(p[5])), (float(p[6]), float(p[7]))))
        elif p[0] == "START":
            starts.append((float(p[2]), float(p[3]), float(p[4])))
    if resource < 0 or not faces:
        raise ValueError(f"no course data in {dump_path}")
    ordered = [faces[i] for i in range(len(faces))]
    for f in ordered:
        pts = tuple((vertices[v][0], vertices[v][1]) for v in f.verts)
        f.xy = pts  # type: ignore[assignment]
        f.centroid = (sum(p[0] for p in pts) / 3.0, sum(p[1] for p in pts) / 3.0)
    adjacency: dict[int, list[int]] = {f.index: [] for f in ordered}
    barrier: list[tuple[Point, Point]] = []
    for f in ordered:
        for k in range(3):
            n = f.neighbors[k]
            a = f.xy[k]
            b = f.xy[(k + 1) % 3]
            if n >= 0:
                adjacency[f.index].append(n)
            else:
                barrier.append((a, b))
    return CourseGraph(
        resource=resource,
        faces=ordered,
        vertices=[vertices[i] for i in range(len(vertices))],
        capture_segments=segments,
        starts=starts,
        adjacency=adjacency,
        barrier_edges=barrier,
    )


def _signed_area(a: Point, b: Point, c: Point) -> float:
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def point_face_distance(face: Face, x: float, y: float) -> float:
    """Signed-invariant containment: 0 inside, otherwise the distance to the triangle."""
    a, b, c = face.xy
    d1 = _signed_area(a, b, (x, y))
    d2 = _signed_area(b, c, (x, y))
    d3 = _signed_area(c, a, (x, y))
    has_neg = d1 < 0 or d2 < 0 or d3 < 0
    has_pos = d1 > 0 or d2 > 0 or d3 > 0
    if not (has_neg and has_pos):
        return 0.0
    return min(_point_segment_distance((x, y), a, b),
               _point_segment_distance((x, y), b, c),
               _point_segment_distance((x, y), c, a))


def _point_segment_distance(p: Point, a: Point, b: Point) -> float:
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2))
    qx, qy = ax + t * dx, ay + t * dy
    return math.hypot(p[0] - qx, p[1] - qy)


def locate_face(graph: CourseGraph, x: float, y: float, prefer: int | None = None,
                tol: float = 1e-7) -> int | None:
    """Return a face containing (x, y); on overlap prefer `prefer` if it contains the point."""
    hits = [f.index for f in graph.faces if point_face_distance(f, x, y) <= tol]
    if not hits:
        return None
    if prefer is not None and prefer in hits:
        return prefer
    return hits[0]


def nearest_face(graph: CourseGraph, x: float, y: float) -> tuple[int, float]:
    best = min(graph.faces, key=lambda f: point_face_distance(f, x, y))
    return best.index, point_face_distance(best, x, y)


def shortest_face_path(graph: CourseGraph, src: int, dst: int) -> list[int]:
    """Dijkstra over drivable (non-barrier) face adjacency, weighted by centroid distance."""
    if src == dst:
        return [src]
    dist = {src: 0.0}
    prev: dict[int, int] = {}
    heap = [(0.0, src)]
    while heap:
        d, u = heapq.heappop(heap)
        if u == dst:
            break
        if d > dist.get(u, math.inf):
            continue
        cu = graph.faces[u].centroid
        for v in graph.adjacency[u]:
            cv = graph.faces[v].centroid
            nd = d + math.hypot(cu[0] - cv[0], cu[1] - cv[1])
            if nd < dist.get(v, math.inf):
                dist[v] = nd
                prev[v] = u
                heapq.heappush(heap, (nd, v))
    if dst not in dist:
        raise ValueError(f"no drivable face path {src} -> {dst}")
    path = [dst]
    while path[-1] != src:
        path.append(prev[path[-1]])
    path.reverse()
    return path


def portal_midpoint(graph: CourseGraph, a: int, b: int) -> Point:
    """Midpoint of the shared edge between adjacent faces a and b."""
    fa = graph.faces[a]
    fb = graph.faces[b]
    shared = [p for p in fa.verts if p in fb.verts]
    if len(shared) != 2:
        raise ValueError(f"faces {a} and {b} do not share an edge")
    pa = graph.vertices[shared[0]]
    pb = graph.vertices[shared[1]]
    return ((pa[0] + pb[0]) * 0.5, (pa[1] + pb[1]) * 0.5)


def route_waypoints(graph: CourseGraph, face_path: list[int], start: Point, goal: Point) -> list[Point]:
    """Polyline start -> portal midpoints -> goal, all inside the faces of face_path.

    Consecutive points lie on or inside one convex face, so the polyline stays on the
    drivable surface by construction (offline check: validate_route).
    """
    pts: list[Point] = [start]
    for a, b in zip(face_path, face_path[1:]):
        pts.append(portal_midpoint(graph, a, b))
    pts.append(goal)
    return pts


def barrier_clearance(graph: CourseGraph, x: float, y: float) -> float:
    return min(_point_segment_distance((x, y), a, b) for a, b in graph.barrier_edges)


def validate_route(graph: CourseGraph, face_path: list[int], waypoints: list[Point],
                   samples_per_leg: int = 20) -> dict[str, float | int | bool]:
    """Offline checks for a planned route; returns metrics for the validation record."""
    connected = all(graph.faces[b].index in graph.adjacency[a] for a, b in zip(face_path, face_path[1:]))
    inside = True
    min_clear = math.inf
    for a, b in zip(waypoints, waypoints[1:]):
        for k in range(samples_per_leg + 1):
            t = k / samples_per_leg
            x = a[0] + (b[0] - a[0]) * t
            y = a[1] + (b[1] - a[1]) * t
            if not any(point_face_distance(graph.faces[f], x, y) <= 1e-6 for f in face_path):
                inside = False
            min_clear = min(min_clear, barrier_clearance(graph, x, y))
    length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(waypoints, waypoints[1:]))
    return {
        "faces": len(face_path),
        "connected": connected,
        "inside_faces": inside,
        "min_barrier_clearance": min_clear,
        "length": length,
    }


def segment_midpoint(seg: tuple[Point, Point]) -> Point:
    return ((seg[0][0] + seg[1][0]) * 0.5, (seg[0][1] + seg[1][1]) * 0.5)
