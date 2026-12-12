"""Prepared full-pool allocation trials against the original x86 allocator."""
from __future__ import annotations

import hashlib
import struct
import subprocess

from .fun_capture import OBJECTS, digest, require
from .rng_oracle import EXE, EXE_SHA
from .state_oracle import Field, Sample, compare

# World-41-like mixed kinds followed by flags. Artificial layouts deliberately
# place the two preferred victims out of bucket order. All timers are long.
TRIALS = (
    ((9, 10, 5, 11, 4, 0, 1, 2), (11, 3, 5)),
    ((11, 9, 5, 10, 4) + (11,)*593, (2, 1, 11, 11, 11, 11, 11, 11, 11)),
    ((11,)*599 + (1,), (11, 0)),
    ((11,)*600, (9, 1, 2, 4, 11)),
)
FIELDS = (Field("slot", "allocated slot", "0x40f77e", "i32"),
          Field("evicted", "replacement", "0x40f6cb/0x40f744", "u8"),
          Field("cosmetic", "word", "0x470c4c", "u32"),
          Field("active", "occupied slots", "manager+0x348", "u32"))
NAMES = ("bucket", "index", "kind", "life", "x", "y", "z")
OBJECT = tuple(Field(name, name, source, kind) for name, source, kind in zip(
    NAMES, ("manager+0x57d8", "slot", "object+0xc", "object+0x10", "object", "object+4", "object+8"),
    ("u32", "u32", "u32", "i32", "f32", "f32", "f32"), strict=True))
MANAGER = 0x100000
BASE = 0x348
LINKS = 0x57d8
LONG = 0x40000000
WORD = struct.Struct("<I")


def snapshot(memory):
    """Walk actual head and next pointers, preserving the original chain order."""
    rows, seen = [], set()
    for bucket in range(64):
        ptr = WORD.unpack_from(memory, LINKS + 4*bucket)[0]
        while ptr:
            slot, offset = divmod(ptr - MANAGER - BASE, 32)
            require(not offset and 0 <= slot < OBJECTS and slot not in seen, "invalid pool chain")
            seen.add(slot)
            x, y, z, kind, life, ptr = struct.unpack_from("<3fH2xi8xI", memory, BASE+32*slot)
            require(life >= 0, "inactive linked object")
            rows.append(dict(zip(NAMES, (bucket, slot, kind, life, x, y, z), strict=True)))
    require(seen == {i for i in range(OBJECTS) if struct.unpack_from("<i", memory, BASE+32*i+16)[0] >= 0},
            "unlinked active object")
    return rows


def initial(kinds):
    data = bytearray(0x6000)
    struct.pack_into("<f", data, 0x57b8, 32.)
    struct.pack_into("<i", data, 0x57c0, len(kinds)-1)
    for i in range(OBJECTS):
        if i >= len(kinds):
            struct.pack_into("<i", data, BASE+32*i+16, -1)
            continue
        x = i % 7 - 3
        link = LINKS + 4*(32+x)
        struct.pack_into("<3fH2xi8xI", data, BASE+32*i, x, i, 0, kinds[i], LONG,
                         WORD.unpack_from(data, link)[0])
        WORD.pack_into(data, link, MANAGER + BASE + 32*i)
    return bytes(data)


def original(image):
    require(hashlib.sha256(image).hexdigest() == EXE_SHA, "unexpected allocator executable")
    try:
        from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
        from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_EAX
    except ImportError as exc:
        raise ValueError("E4 requires the optional Unicorn environment") from exc
    try:
        cpu = Uc(UC_ARCH_X86, UC_MODE_32)
        for start, stop in ((0x40f630, 0x40f8fe), (0x451f30, 0x451f57), (0x44fcb0, 0x44fcda),
                            (0x45c000, 0x45d000)):
            cpu.mem_map(start & ~4095, 4096, UC_PROT_READ | (UC_PROT_EXEC if start != 0x45c000 else 0))
            cpu.mem_write(start, image[start-0x400000:stop-0x400000])
        stack, position, sentinel = MANAGER+0x7900, MANAGER+0x7000, 0x40f8fe
        cpu.mem_map(MANAGER, 0x8000, UC_PROT_READ | UC_PROT_WRITE)
        cpu.mem_map(0x470000, 4096, UC_PROT_READ | UC_PROT_WRITE)
        step = 0
        for kinds, requests in TRIALS:
            cpu.mem_write(MANAGER, initial(kinds))
            cpu.mem_write(0x470c4c, bytes(4))
            occupied = len(kinds)
            for i, kind in enumerate(requests, occupied):
                cpu.mem_write(position, struct.pack("<fff", i % 7 - 3, i, 0))
                # Zero definition flags, zero duration, owner 255, no audio.
                cpu.mem_write(stack, struct.pack("<6I", sentinel, position, kind, 0, 255, 0))
                cpu.reg_write(UC_X86_REG_ECX, MANAGER)
                cpu.reg_write(UC_X86_REG_ESP, stack)
                cpu.emu_start(0x40f630, sentinel, count=50000)
                require(cpu.reg_read(UC_X86_REG_EIP) == sentinel, "allocator instruction limit")
                success = cpu.reg_read(UC_X86_REG_EAX) & 255
                rows = snapshot(cpu.mem_read(MANAGER, 0x6000))
                added = [row["index"] for row in rows if row["y"] == i]
                require(len(added) == success <= 1, "allocator return disagrees with insertion")
                rng = WORD.unpack(cpu.mem_read(0x470c4c, 4))[0]
                yield Sample(step, dict(slot=added[0] if added else -1, evicted=int(success and occupied == OBJECTS),
                                        cosmetic=rng, active=len(rows)), {"objects": rows})
                step += 1
                occupied = len(rows)
    except UcError as exc:
        raise ValueError(f"allocator emulation failed: {exc}") from exc


def native_rows(output):
    lines = iter(output.splitlines())
    step = 0
    for kinds, requests in TRIALS:
        for i, kind in enumerate(requests, len(kinds)):
            sequence, key, slot, evicted, cosmetic, active = map(int, next(lines, "").split())
            require((sequence, key) == (i, kind) and 0 <= active <= OBJECTS, "wrong allocation request")
            rows = []
            for _ in range(active):
                parts = next(lines, "").split()
                values = (*map(int, parts[:4]), *map(float, parts[4:]))
                rows.append(dict(zip(NAMES, values, strict=True)))
            yield Sample(step, dict(slot=slot, evicted=evicted, cosmetic=cosmetic, active=active), {"objects": rows})
            step += 1
    require(next(lines, None) is None, "trailing allocator data")


def check(native):
    identity = digest(native)
    commands = "".join(" ".join(map(str, (len(k), len(r), *k, *r))) + "\n" for k, r in TRIALS)
    proc = subprocess.run([native], input=commands, capture_output=True, text=True, timeout=30)
    require(not proc.returncode and digest(native) == identity, "invalid native pool producer")
    samples = list(original(EXE.read_bytes()))
    slots = [r.values["slot"] for r in samples]
    require(slots[3:12] == [598, 599, 598, 599, 1, 2, 3, 4, -1] and slots[12:] == [599]+[-1]*6,
            "missing free, eviction or refusal outcome")
    report = compare(FIELDS, samples, native_rows(proc.stdout), expected=sum(len(q) for _, q in TRIALS),
                     strict=True, pools={"objects": OBJECT})
    report.update(schema="mcr.pool.v1", mode="world-allocator", evidence_class="prepared", capacity=OBJECTS,
                  first_tick=0, last_tick=len(samples)-1, slots=slots, reference_sha256=EXE_SHA,
                  producer_sha256=identity, commands_sha256=hashlib.sha256(commands.encode()).hexdigest(),
                  export_sha256=hashlib.sha256(proc.stdout.encode()).hexdigest())
    return report
