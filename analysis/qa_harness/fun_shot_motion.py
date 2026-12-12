"""Inspect global Fun manager calls before terrain, contacts and compaction."""
from __future__ import annotations

import hashlib
import math
import struct

from . import fun_capture as fc
from .rng_oracle import EXE, EXE_SHA
from .state_oracle import Field, Sample

CHANNEL = "fun_oracle_motion.bin"
ROW = struct.Struct("<4I48s48s160s")
POSE = struct.Struct("<ddI")
SHOT = struct.Struct("<8f8xbBBbxBh")
NAMES = ("x", "y", "z", "dx", "dy", "dz", "speed", "ground",
         "weapon", "owner", "immunity", "layer", "mask", "life")
KINDS = ("f32",)*8 + ("i32", "u8", "u8", "i32", "u8", "i32")
OFFSETS = (*range(0, 32, 4), 40, 41, 42, 43, 45, 46)
FIELDS = (Field("slot", "iteration", "RVA 0x117ff", "u32"),
          Field("target", "selected participant", "RVA 0x11c61", "i32"),
          *(Field(name, name, f"shot+{off:#x}", kind, 2e-5 if kind == "f32" else 0.)
            for name, kind, off in zip(NAMES, KINDS, OFFSETS, strict=True)))


def selector():
    """Run only the original selection block. Stop before any steering writes."""
    image = EXE.read_bytes()
    fc.require(hashlib.sha256(image).hexdigest() == EXE_SHA, "unexpected guidance executable hash")
    try:
        from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_PROT_READ, UC_PROT_EXEC
        from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_EAX
    except ImportError as exc:
        raise ValueError("Guidance diagnostics require the optional Unicorn environment") from exc
    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    cpu.mem_map(0x411000, 4096, UC_PROT_READ | UC_PROT_EXEC)
    cpu.mem_write(0x411b40, image[0x11b40:0x11c65])
    cpu.mem_map(0x45c000, 4096, UC_PROT_READ)
    cpu.mem_write(0x45c358, image[0x5c358:0x5c35c])
    manager, cars, stack = 0x100000, 0x107000, 0x10f000
    cpu.mem_map(manager, 0x10000)
    # ID 1 has the steering bit set in its runtime record. The original
    # scan uses only that bit, this slot, driver count, XY and active byte.
    cpu.mem_write(manager + 56 + 6, bytes([1]))

    def choose(shot, participants):
        # 0x411bde reuses the argument slot for the current candidate.
        cpu.mem_write(stack+4, bytes(4))
        cpu.mem_write(manager+0x2f8, shot)
        cpu.mem_write(manager+0x60c4, struct.pack("<II", cars, len(participants)))
        for i, (x, y, active) in enumerate(participants):
            cpu.mem_write(cars+i*3000+0x6f8, struct.pack("<dd", x, y))
            cpu.mem_write(cars+i*3000+0x795, bytes([active]))
        cpu.reg_write(UC_X86_REG_ECX, manager)
        cpu.reg_write(UC_X86_REG_ESP, stack)
        try:
            cpu.emu_start(0x411b40, 0x411c65, count=800)
        except UcError as exc:
            raise ValueError(f"original guidance block failed: {exc}") from exc
        fc.require(cpu.reg_read(UC_X86_REG_EIP) == 0x411c65, "incomplete guidance block")
        target = cpu.reg_read(UC_X86_REG_EAX)
        fc.require(target < len(participants) or target == 0xffffffff, "invalid guidance target")
        return -1 if target == 0xffffffff else target
    return choose


def diagnostic_fields(drivers):
    pre = tuple(Field(f"before.{f.name}", f.source, f.address, f.kind) for f in FIELDS[2:])
    poses = tuple(Field(f"p{i}.{key}", key, "manager call", kind)
                  for i in range(drivers) for key, kind in (("x", "f64"), ("y", "f64"), ("active", "u8")))
    return FIELDS + pre + poses


def original(data, frames, drivers, *, choose=None, diagnostic=False):
    """Check every call, including slots removed before the post-update snapshot."""
    rows = iter(ROW.iter_unpack(data))
    current = next(rows, None)
    previous = 0
    for tick, frame in enumerate(frames, -2):
        records = []
        while current and current[0] == tick:
            _, slot, count, n, before, after, poses = current
            fc.require(slot == len(records) and slot < count <= fc.SHOT_LIMIT and n == drivers,
                       f"bad manager call at {tick}/{slot}")
            if slot == 0:
                total = count
            fc.require(count == total, f"manager count changed during iteration at {tick}")
            targets = list(POSE.iter_unpack(poses))[:n]
            fc.require(all(math.isfinite(x) and math.isfinite(y) and active in (0, 1)
                           for x, y, active in targets), f"invalid candidate at {tick}/{slot}")
            pre, post = SHOT.unpack(before), SHOT.unpack(after)
            owner, weapon = pre[9], pre[8]
            fc.require(0 <= weapon <= 9 and owner < n and pre[8:10] == post[8:10] and
                       all(math.isfinite(x) for x in (*pre[:8], *post[:8])),
                       f"invalid shot at {tick}/{slot}")
            target = -1
            if weapon == 1:
                if choose is None:
                    choose = selector()
                target = choose(before, targets)
            records.append(dict(zip(NAMES, post, strict=True), slot=slot, target=target))
            if diagnostic:
                records[-1].update({f"before.{name}": v for name, v in zip(NAMES, pre, strict=True)})
                for driver, pose in enumerate(targets):
                    records[-1].update({f"p{driver}.{key}": v
                                        for key, v in zip(("x", "y", "active"), pose, strict=True)})
            current = next(rows, None)
        # The rear-object pass creates the eight ID 9 fragments after the
        # manager exits. Their first manager step is on the following tick.
        cluster = (not previous and not records and frame.shot_count == 8 and
                   len(frame.shots) == 8 * SHOT.size and all(s[8] == 9 for s in SHOT.iter_unpack(frame.shots)))
        fc.require((not records or len(records) == total) and
                   (cluster or len(records) >= max(previous, frame.shot_count)),
                   f"missing manager calls at {tick}")
        previous = frame.shot_count
        yield records
    fc.require(current is None, "trailing manager calls")


def native(lines, drivers, end):
    source = iter(lines)
    line = next(source, None)
    for tick in range(-2, end+1):
        shots = []
        while line:
            cols = line.split(",")
            fc.require(len(cols) == len(FIELDS)+2 and cols[0] == "M", "malformed motion record")
            if int(cols[1]) != tick:
                break
            row = {f.name: (float if f.kind == "f32" else int)(v)
                   for f, v in zip(FIELDS, cols[2:], strict=True)}
            fc.require(row["slot"] == len(shots) < fc.SHOT_LIMIT and
                       -1 <= row["target"] < drivers and row["owner"] < drivers,
                       f"invalid motion slot at {tick}")
            shots.append(row)
            line = next(source, None)
        yield shots
    fc.require(line is None, "trailing motion records")


def verify_interaction(kind, calls, snapshots):
    """Witnesses for the input-only three-driver cases, each with one purchase per owner."""
    if not kind:
        return {}
    owners = {row["owner"] for frame in calls for row in frame}
    fc.require(len(owners) >= 2, "missing second firing driver")
    if kind == "busy":
        for tick, group in enumerate(calls, -2):
            if len(group) >= 12 and [shot["owner"] for shot in group] == [0]*6 + [1]*6:
                return dict(busy_tick=tick, simultaneous=len(group))
        raise ValueError("missing simultaneous twelve-shot window")
    if kind == "persistent":
        for frame in snapshots:
            for slot, record in enumerate(SHOT.iter_unpack(frame.shots)):
                weapon, owner, mask = record[8], record[9], record[12]
                if weapon == 8 and owner == 1 and mask & 5 == 5:
                    return dict(persistent_tick=frame.tick, slot=slot, mask=mask)
        raise ValueError("missing persistent P0 and P2 interaction")
    if kind == "retarget":
        # This script has one guided round. Do not combine decisions
        # belonging to distinct rounds after a slot swap.
        previous = None
        for tick, group in enumerate(calls, -2):
            guided = [s for s in group if s["owner"] == 1 and s["weapon"] == 1]
            fc.require(len(guided) <= 1, "ambiguous guided projectile")
            current = guided[0]["target"] if guided else -1
            if previous == 2 and current == 0:
                return dict(retarget_tick=tick, old_target=previous, new_target=current)
            previous = current
        raise ValueError("missing guided target change from P2 to P0")
    raise ValueError("unknown manager interaction")


CONTACT_CHANNEL = "fun_oracle_contacts.bin"
CONTACT_ROW = struct.Struct("<8I")
CONTACT_NAMES = ("slot", "participant", "contact", "owner", "weapon", "immunity", "mask")
HIT_NAMES = ("sequence", "owner", "participant", "weapon")
CONTACT_POOLS = {
    key: tuple(Field(name, name, "RVA 0x118f8" if key == "predicates" else "RVA 0x11943", "u32")
               for name in names)
    for key, names in (("predicates", CONTACT_NAMES), ("hits", HIT_NAMES))
}


def accepted(test):
    player = test["participant"]
    return (test["contact"] and (player != test["owner"] or not test["immunity"])
            and not (test["mask"] & (1 << player)))


def attach_contacts(samples, records, drivers, hits=None):
    """Original calls stop at the first accepted contact per slot. Retain unsuccessful tests too."""
    source = iter(records)
    current = next(source, None)
    emitted = iter(hits) if hits is not None else None
    hit = next(emitted, None) if emitted is not None else None
    for sample in samples:
        tests, events = [], []
        for step in sample.pools["motion"]:
            for player in range(drivers):
                fc.require(current is not None and current[:3] == (sample.tick, step["slot"], player),
                           f"missing or unordered projectile predicate at {sample.tick}/{step['slot']}/{player}")
                test = dict(zip(CONTACT_NAMES, current[1:], strict=True))
                fc.require(test["contact"] in (0, 1) and test["owner"] == step["owner"] and
                           test["weapon"] == step["weapon"] and test["mask"] < (1 << drivers)
                           and test["immunity"] <= 255, "invalid contact result or shot identity")
                tests.append(test)
                current = next(source, None)
                if accepted(test):
                    if emitted is None:
                        events.append(dict(sequence=len(events), owner=test["owner"],
                                           participant=player, weapon=test["weapon"]))
                    break
        if emitted is not None:
            while hit and hit[0] == sample.tick:
                events.append(dict(zip(HIT_NAMES, (len(events), *hit[1:]), strict=True)))
                hit = next(emitted, None)
        yield Sample(sample.tick, sample.values, sample.pools | {"predicates": tests, "hits": events})
    fc.require(current is None and hit is None, "trailing projectile contacts")


def observed_contacts(samples, capture):
    fc.require(CONTACT_CHANNEL in capture.manifest["outputs"], "missing projectile contacts")
    data = (capture.root/"qa-io"/CONTACT_CHANNEL).read_bytes()
    return attach_contacts(samples, CONTACT_ROW.iter_unpack(data), len(capture.plan["roster"]))
