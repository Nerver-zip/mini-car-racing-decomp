"""Controlled original calls for the signed source window and Deathmatch credit."""
from __future__ import annotations

from dataclasses import dataclass
import hashlib
import struct
import subprocess

from .fun_capture import digest, require
from .rng_oracle import EXE, EXE_SHA
from .state_oracle import Field, Sample, compare


@dataclass(frozen=True)
class Case:
    delay: int
    amount: int
    initial: int
    protection: int
    hazard: bool = False


# All cases begin with an accepted one-point hit by driver 1 on driver 0.
CASES = tuple(Case(delay, amount, amount+delta, armor)
              for delay in (39, 40, 41) for amount in (15, 16, 999, 1000)
              for delta in (0, 1) for armor in (0, 1)) + tuple(
                  Case(delay, 20, health, armor, True) for delay in (1, 39, 40)
                  for health in (20, 21) for armor in (0, 1))
LAYOUT = (("clock_before", "i32", "car+0xb0c"), ("health", "i32", "car+0x908"),
          ("cause", "i32", "car+0xa0c"), ("clock", "i32", "car+0xb0c"),
          ("charge", "u8", "car+0xb8c"), ("penalty", "u8", "car+0x9ec"),
          ("cooldown", "i32", "car+0x7a8"), ("destroyed", "u8", "FUN_0040c840"),
          ("p0_score", "i32", "P0+0xaf4"), ("p1_score", "i32", "P1+0xaf4"),
          ("p0_diagonal", "i32", "P0+0xb38"), ("p1_kills", "i32", "P1+0xb38"))
FIELDS = tuple(Field(name, name, source, kind) for name, kind, source in LAYOUT)
BLOCKS = ((0x40847e, 0x40849d), (0x4099de, 0x4099e4), (0x409cfb, 0x409d0b),
          (0x40c840, 0x40c84f), (0x40d3da, 0x40d43b), (0x40e550, 0x40e594),
          (0x40eb50, 0x40ece8), (0x40ef00, 0x40efc6), (0x4205a2, 0x4205f2))


def original(image):
    require(hashlib.sha256(image).hexdigest() == EXE_SHA, "unexpected damage executable hash")
    try:
        from unicorn import UcError, Uc, UC_ARCH_X86, UC_MODE_32
    except ImportError as exc:
        raise ValueError("E3 requires the optional local Unicorn environment") from exc

    try:
        yield from trials(image, Uc(UC_ARCH_X86, UC_MODE_32))
    except UcError as exc:
        raise ValueError(f"original damage emulation failed: {exc}") from exc


def trials(image, cpu):
    from unicorn import UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
    from unicorn.x86_const import (UC_X86_REG_EAX as A, UC_X86_REG_ESI as SI, UC_X86_REG_EDI as DI,
                                   UC_X86_REG_EIP as IP, UC_X86_REG_EBP as BP, UC_X86_REG_EBX as B,
                                   UC_X86_REG_ECX as C, UC_X86_REG_ESP as SP)
    for page in sorted({start & ~4095 for start, _ in BLOCKS}):
        cpu.mem_map(page, 4096, UC_PROT_READ | UC_PROT_EXEC)
    for start, stop in BLOCKS:
        cpu.mem_write(start, image[start-0x400000:stop-0x400000])
    stack, car, course = 0x101000, 0x104000, 0x108000
    coord, other, stop = car-0x234b8, car+3000, 0x40eff0
    cpu.mem_map(0x100000, 0xd000, UC_PROT_READ | UC_PROT_WRITE)

    def read(off, fmt="i"):
        return struct.unpack("<"+fmt, cpu.mem_read(car+off, struct.calcsize("<"+fmt)))[0]

    def put(off, word, fmt="i"):
        cpu.mem_write(car+off, struct.pack("<"+fmt, word))

    def execute(begin, end):
        cpu.emu_start(begin, end, count=160)
        require(cpu.reg_read(IP) == end, f"short original damage block at {begin:#x}")

    def call(address, *args):
        cpu.mem_write(stack, struct.pack("<I"+"i"*len(args), stop, *args))
        cpu.reg_write(SP, stack)
        cpu.reg_write(C, car)
        # Observe the shield cue at the external audio call. Return from
        # its boundary with three arguments consumed. No mixer runs here.
        cpu.emu_start(address, stop, count=128, timeout=0)
        require(cpu.reg_read(IP) == stop and cpu.reg_read(SP) == stack + 4*(1+len(args)),
                f"original call/return failure at {address:#x}")
        return cpu.reg_read(A) & 255

    def sound(uc, address, size, user):
        sp = uc.reg_read(SP)
        ret, key = struct.unpack("<II", uc.mem_read(sp, 8))
        require((ret, key) == (0x40ef51, 416), "unexpected audio boundary")
        uc.reg_write(SP, sp+16)
        uc.reg_write(IP, ret)

    from unicorn import UC_HOOK_CODE
    cpu.mem_map(0x443000, 4096, UC_PROT_READ | UC_PROT_EXEC)
    cpu.hook_add(UC_HOOK_CODE, sound, begin=0x443e10, end=0x443e10)
    for i, case in enumerate(CASES):
        cpu.mem_write(car, bytes(6000))
        for base in (0, other-car):
            put(base+0x8b8, 120)
        put(0x908, case.initial)
        put(0xb8c, case.protection, "B")
        put(0xac8, 1)
        put(0xaf4, 1)
        require(call(0x40ef00, 1, 1) == 1, "initial hit rejected")
        for _ in range(case.delay):
            cpu.reg_write(DI, car)
            cpu.reg_write(A, course)
            execute(0x40847e, 0x40849d)
        before = read(0xb0c)
        if case.hazard:
            call(0x40e550)
        else:
            cpu.reg_write(SI, car)
            execute(0x4099de, 0x4099e4)
            execute(0x409cfb, 0x409d0b)
            call(0x40ef00, case.amount, cpu.reg_read(BP))
        penalty = read(0x9ec, "B")
        destroyed = call(0x40c840)
        if destroyed:
            cpu.reg_write(SP, stack)
            cpu.reg_write(SI, car)
            cpu.reg_write(B, 0)
            execute(0x40d3da, 0x40d43b)
            cpu.mem_write(stack+16, bytes(4))
            cpu.reg_write(SI, coord)
            cpu.reg_write(B, car+0xac4)
            cpu.reg_write(BP, 0xb38)
            execute(0x4205a2, 0x4205f2)
        values = (before, read(0x908), read(0xa0c), read(0xb0c), read(0xb8c, "B"),
                  penalty, read(0x7a8), destroyed, read(0xaf4), read(other-car+0xaf4),
                  read(0xb38), read(other-car+0xb38))
        yield Sample(i, dict(zip((f.name for f in FIELDS), values, strict=True)))


def native_rows(data):
    for i, (case, line) in enumerate(zip(CASES, data.splitlines(), strict=True)):
        values = list(map(int, line.split()))
        require(values[:5] == [case.delay, case.amount, case.initial, case.protection, int(case.hazard)],
                f"reordered or missing damage trial {i}")
        yield Sample(i, dict(zip((f.name for f in FIELDS), values[5:], strict=True)))


def check(native):
    identity = digest(native)
    stream = "".join(f"{c.delay} {c.amount} {c.initial} {c.protection} {int(c.hazard)}\n"
                     for c in CASES)
    run = subprocess.run([native], input=stream, capture_output=True, text=True, timeout=30)
    require(not run.returncode and digest(native) == identity, "invalid native damage producer")
    report = compare(FIELDS, original(EXE.read_bytes()), native_rows(run.stdout),
                     start=0, strict=True, expected=len(CASES))
    if report["first_divergence"]:
        failure = report["first_divergence"]
        failure["case"] = vars(CASES[failure["tick"]])
    report.update(schema="mcr.damage.v1", mode="deathmatch", evidence_class="single-step", drivers=2,
                  first_tick=0, last_tick=len(CASES)-1, reference_sha256=EXE_SHA,
                  barrier_trials=sum(not c.hazard for c in CASES), hazard_trials=sum(c.hazard for c in CASES),
                  producer_sha256=identity, commands_sha256=hashlib.sha256(stream.encode()).hexdigest(),
                  export_sha256=hashlib.sha256(run.stdout.encode()).hexdigest())
    return report
