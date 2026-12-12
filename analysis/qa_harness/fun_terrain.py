"""Isolated original edge decisions and containing-face observations for the prepared deck."""
from __future__ import annotations

import hashlib
import math
import struct

from . import fun_capture as fc, fun_shot_motion as motion
from .rng_oracle import EXE, EXE_SHA
from .state_oracle import Field, Sample, compare

CHANNELS = ("fun_oracle_edges.bin", "fun_oracle_faces.bin", "fun_proj_face_calls.bin",
            "fun_proj_edge_calls.bin", "fun_proj_ground_calls.bin", motion.CHANNEL)
HEADER = struct.Struct("<4I")
TRIANGLE = struct.Struct("<3h")
HEIGHT = struct.Struct("<IIff3hH")
NONE = (-1, -1, -1)
FIELDS = tuple(Field(name, name, address, "i32", entity="projectile[0]")
               for address, group in (("RVA 0x12c9f", ("edge", "boundary_a", "boundary_b", "boundary_c")),
                                      ("RVA 0x1225f", ("ground_a", "ground_b", "ground_c")))
               for name in group)


def edge_selector():
    """Replay the x87 scan, stopping at the first accepted edge, before reflection or expiry."""
    image = EXE.read_bytes()
    fc.require(hashlib.sha256(image).hexdigest() == EXE_SHA, "unexpected terrain executable")
    try:
        from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_PROT_READ, UC_PROT_EXEC
        from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP
    except ImportError as exc:
        raise ValueError("terrain diagnostics require Unicorn") from exc
    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    cpu.mem_map(0x412000, 4096, UC_PROT_READ | UC_PROT_EXEC)
    cpu.mem_write(0x412ad0, image[0x12ad0:0x12e4d])
    cpu.mem_map(0x45c000, 4096, UC_PROT_READ)
    cpu.mem_write(0x45c358, image[0x5c358:0x5c398])
    manager, pointers, records, vertices, stack = 0x100000, 0x110000, 0x120000, 0x140000, 0x1f0000
    cpu.mem_map(manager, 0x100000)
    initial = cpu.context_save()

    def choose(shot, rate, candidates):
        cpu.context_restore(initial)
        cpu.mem_write(manager+0x60bc, struct.pack("<I", rate))
        cpu.mem_write(manager+0x2f8, shot)
        for i, record in enumerate(candidates):
            cpu.mem_write(pointers+4*i, struct.pack("<I", records+i*28))
            cpu.mem_write(records+i*28, record[:28])
            for j, index in enumerate(TRIANGLE.unpack_from(record)):
                fc.require(index >= 0, "invalid vertex")
                cpu.mem_write(vertices+index*12, record[28+j*12:40+j*12])
        # Slot zero is the sole caller in this diagnostic. A miss returns
        # with RET 0x10. A hit retains the 0x44-byte stack frame and ESI.
        cpu.mem_write(stack, struct.pack("<5I", 0x412c9f, pointers, len(candidates), vertices, 0))
        cpu.reg_write(UC_X86_REG_ECX, manager)
        cpu.reg_write(UC_X86_REG_ESP, stack)
        try:
            cpu.emu_start(0x412ad0, 0x412c9f, count=1500000)
        except UcError as exc:
            raise ValueError(f"original terrain scan failed: {exc}") from exc
        fc.require(cpu.reg_read(UC_X86_REG_EIP) == 0x412c9f, "incomplete edge scan")
        sp = cpu.reg_read(UC_X86_REG_ESP)
        if sp == stack+20:
            return -1, *NONE
        fc.require(sp == stack-0x44, "unexpected edge frame")
        edge = cpu.reg_read(UC_X86_REG_ESI)
        index, = struct.unpack("<I", cpu.mem_read(sp+0x1c, 4))
        fc.require(edge < 3 and index < len(candidates), "edge selection outside candidates")
        return edge, *TRIANGLE.unpack_from(candidates[index])
    return choose


def candidates(data):
    pos = 0
    while pos < len(data):
        tick, slot, count, rate = HEADER.unpack_from(data, pos)
        pos += HEADER.size
        fc.require(slot == 0 and count <= 4096 and pos+count*64 <= len(data) and rate == 120,
                   "incomplete or invalid terrain candidates")
        yield tick, rate, [data[i:i+64] for i in range(pos, pos+count*64, 64)]
        pos += count*64


def selected_faces(data):
    result = {}
    previous = -1
    for tick, slot, height, z, a, b, c, pad in HEIGHT.iter_unpack(data):
        fc.require(tick >= previous and not slot and not pad and min(a, b, c) >= 0
                   and math.isfinite(height) and math.isfinite(z), "invalid terrain height candidate")
        # 0x412264..0x41229b accepts the first candidate, then each one strictly below slot Z.
        if tick not in result or height < z:
            result[tick] = ((a, b, c), height)
        previous = tick
    return result


def reference(capture, choose):
    folder = capture.root / "qa-io"
    data = {key: (folder / key).read_bytes() for key in CHANNELS}
    face = selected_faces(data[CHANNELS[1]])
    fc.require(len(data[CHANNELS[2]]) // 32 == len(data[CHANNELS[1]]) // HEIGHT.size < 8000
               and not len(data[CHANNELS[2]]) % 32, "missing or saturated face channel")
    grounds = {}
    for tick, slot, count, _, _, _, height, _ in struct.iter_unpack("<3I2i3f", data[CHANNELS[4]]):
        fc.require(slot == 0 and tick not in grounds and math.isfinite(height), "invalid ground call")
        grounds[tick] = (count, height)
    edges = iter(struct.iter_unpack("<3I2i3f", data[CHANNELS[3]]))
    query = iter(candidates(data[CHANNELS[0]]))
    for tick, slot, count, drivers, _, shot, _ in motion.ROW.iter_unpack(data[motion.CHANNEL]):
        fc.require((slot, count, drivers) == (0, 1, 2), "expected one deck round")
        edge = next(edges, None)
        if not edge or edge[0] != tick:
            fc.require(motion.SHOT.unpack(shot)[-1] < 0 and edge is None, "missing edge call")
            yield tick, -1, *NONE, *NONE
            continue
        block = next(query, None)
        fc.require(block and tick == block[0] and edge[1:3] == (0, len(block[2])), "wrong terrain call")
        selected = choose(shot, block[1], block[2])
        triangle, height = face.pop(tick, (NONE, None))
        ground = grounds.pop(tick, None)
        fc.require((ground is not None) == (edge[4] >= 0) and
                   (height is None or ground and height == ground[1]), f"wrong ground selection at {tick}")
        yield tick, *selected, *triangle
    fc.require(not face and not grounds and next(query, None) is None and next(edges, None) is None,
               "trailing terrain records")


def project(rows, start, end):
    source = iter(rows)
    row = next(source, None)
    for tick in range(start, end+1):
        evidence = []
        if row and row[0] == tick:
            evidence.append(dict(zip((f.name for f in FIELDS), row[1:], strict=True)))
            row = next(source, None)
        yield Sample(tick, {"count": len(evidence)}, {"terrain": evidence})
    fc.require(row is None, "duplicate or trailing terrain observation")


def check(capture, stderr, report):
    fc.require(capture.manifest.get("face_trace") is True and
               set(CHANNELS) <= capture.manifest["outputs"].keys(), "missing terrain evidence")
    original = list(reference(capture, edge_selector()))
    native = []
    for line in stderr.read_text().splitlines():
        if line.startswith("TERRAIN,"):
            tick, slot, *fields = map(int, line.split(",")[1:])
            fc.require(slot == 0, "unexpected native terrain slot")
            native.append((tick, *fields))
    first, last = report["first_tick"], report["last_tick"]
    result = compare((Field("count", "calls", "RVA 0x118a2", "u32"),), project(original, first, last),
                     project(native, first, last), pools={"terrain": FIELDS}, strict=True,
                     expected=last-first+1, start=first)
    edges = [r[:5] for r in original if r[1] >= 0]
    fc.require(original and original[0][0] == 504 and len(edges) >= 7 and
               any(r[-1] >= 0 for r in original), "missing deck edge or ground contacts")
    result.update(edges=edges, calls=len(original), native_sha256=fc.digest(stderr))
    report["terrain"] = result
    if result["status"] == "DIVERGED":
        old = report["first_divergence"]
        report["status"] = "DIVERGED"
        if not old or result["first_divergence"]["tick"] < old["tick"]:
            report["first_divergence"] = result["first_divergence"]
