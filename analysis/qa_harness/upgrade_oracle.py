"""Isolated execution of the original model loads and upgrade loops, normal theme."""
from __future__ import annotations

import hashlib
import itertools
import struct
import subprocess

from .fun_capture import digest, require
from .rng_oracle import EXE, EXE_SHA
from .state_oracle import Field, Sample, compare

SCHEMA = "mcr.upgrades.v1"
CASES = tuple(itertools.product(range(8), range(6), range(6), range(6)))
LAYOUT = (("power", 0x848, "d"), ("drag", 0x850, "d"), ("rolling", 0x858, "d"),
          ("acceleration", 0x868, "f"), ("threshold", 0x860, "d"), ("health", 0x904, "i"))
FIELDS = tuple(Field(key, key, f"car+{offset:#x}", {"d":"f64", "f":"f32", "i":"i32"}[fmt],
                     entity="model") for key, offset, fmt in LAYOUT)
# Load model attributes and armor. Skip the unrelated steering conversion
# and enter the upgrade arithmetic with EBX = 0, just before the solver.
BLOCKS = ((0x407d98, 0x407dc4), (0x407dde, 0x407df4), (0x40d633, 0x40d6ae))


def original(image):
    require(hashlib.sha256(image).hexdigest() == EXE_SHA, "unexpected upgrade executable hash")
    try:
        from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
        from unicorn.x86_const import (UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EIP,
                                       UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_FPCW)
    except ImportError as exc:
        raise ValueError("E2 requires the optional local Unicorn environment") from exc

    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    for page in (0x407000, 0x40d000, 0x45c000, 0x46c000):
        cpu.mem_map(page, 4096, UC_PROT_READ | (UC_PROT_EXEC if page < 0x410000 else 0))
    for start, stop in (*BLOCKS, (0x45c560, 0x45c570), (0x46c8b0, 0x46c8b0 + 8*28)):
        cpu.mem_write(start, image[start-0x400000:stop-0x400000])
    car, args = 0x100000, 0x101000
    cpu.mem_map(car, 8192, UC_PROT_READ | UC_PROT_WRITE)
    cpu.reg_write(UC_X86_REG_FPCW, 0x37f)
    for index, (model, motor, tire, armor) in enumerate(CASES):
        cpu.mem_write(car, bytes(4096))
        cpu.mem_write(args+8, struct.pack("<3i", armor, tire, motor))
        cpu.reg_write(UC_X86_REG_EBP, args)
        cpu.reg_write(UC_X86_REG_ESI, car)
        cpu.reg_write(UC_X86_REG_EDI, 0x46c8b0 + model*28)
        cpu.reg_write(UC_X86_REG_EBX, 0)
        for start, stop in BLOCKS:
            cpu.emu_start(start, stop, count=128)
            require(cpu.reg_read(UC_X86_REG_EIP) == stop, f"short original block at {start:#x}")
        data = cpu.mem_read(car, 4096)
        yield Sample(index, {key: struct.unpack_from("<"+fmt, data, offset)[0]
                             for key, offset, fmt in LAYOUT})


def native_rows(text):
    for i, (case, row) in enumerate(zip(CASES, text.splitlines(), strict=True)):
        words = row.split()
        require(tuple(map(int, words[:4])) == case, f"missing or reordered upgrade row {i}")
        yield Sample(i, {k: (int if fmt == "i" else float)(raw)
                         for (k, _, fmt), raw in zip(LAYOUT, words[4:], strict=True)})


def check(native):
    identity = digest(native)
    run = subprocess.run([native, "--upgrades"], capture_output=True, text=True, timeout=30)
    require(not run.returncode and digest(native) == identity, "invalid native upgrade producer")
    report = compare(FIELDS, original(EXE.read_bytes()), native_rows(run.stdout),
                     start=0, strict=True, expected=len(CASES))
    if report["first_divergence"]:
        failure = report["first_divergence"]
        failure["model_motor_tire_armor"] = CASES[failure["tick"]]
    report.update(schema=SCHEMA, mode="upgrades", evidence_class="single-step", models=8,
                  levels=[0, 5], baseline=8, maximum=8, other_combinations=len(CASES)-16,
                  first_tick=0, last_tick=len(CASES)-1, reference_sha256=EXE_SHA,
                  producer_sha256=identity, export_sha256=hashlib.sha256(run.stdout.encode()).hexdigest())
    return report
