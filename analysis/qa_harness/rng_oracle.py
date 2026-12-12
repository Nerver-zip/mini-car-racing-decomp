"""Optional single-call oracle for the canonical Fun gameplay RNG (RVA 0x4ec20)."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct
import subprocess

from .build_shim import REPO_ROOT, sha256_file
from .drive_oracle import DEFAULT_NATIVE, EXE_SHA
from .state_oracle import Field, Sample, compare

EXE = REPO_ROOT / "original/asphalt-duell/AsphaltDuell.exe"
FIELDS = (Field("state", "state", "0x46f1ec", "u32", entity="fun_rng"),
          Field("value", "eax", "EAX", "u32", entity="fun_rng"))


def seeds(count: int) -> list[int]:
    # Include the boundaries and generate independent states without using
    # either implementation of the recurrence under test.
    if not 5 <= count <= 65536:
        raise ValueError("expected 5..65536 RNG cases")
    result = [0, 1, 0x7fffffff, 0x80000000, 0xffffffff]
    seen = set(result)
    i = 0
    while len(result) < count:
        candidate = int.from_bytes(hashlib.sha256(struct.pack("<I", i)).digest()[:4], "little")
        i += 1
        if candidate not in seen:
            result.append(candidate)
            seen.add(candidate)
    return result


def original_draws(image: bytes, inputs: list[int]):
    # This build's .text has RVA == file offset. Execute only the verified
    # leaf routine, with no OS, imports or host callbacks.
    if hashlib.sha256(image).hexdigest() != EXE_SHA:
        raise ValueError("unexpected AsphaltDuell.exe hash")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
    from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    entry, stop, stack = 0x44ec20, 0x44eff0, 0x100800
    cpu.mem_map(0x44e000, 4096, UC_PROT_READ | UC_PROT_EXEC)
    cpu.mem_write(entry, image[0x4ec20:0x4ec57])
    for page in (0x46f000, 0x100000):
        cpu.mem_map(page, 4096, UC_PROT_READ | UC_PROT_WRITE)
    cpu.mem_write(stack, struct.pack("<I", stop))
    for i, seed in enumerate(inputs):
        counter = (i - 1) & 0xffffffff  # includes DEC/INC boundary at zero
        cpu.mem_write(0x46f1ec, struct.pack("<II", seed, counter))
        cpu.reg_write(UC_X86_REG_ESP, stack)
        cpu.emu_start(entry, stop, count=32)
        state, calls = struct.unpack("<II", cpu.mem_read(0x46f1ec, 8))
        if (cpu.reg_read(UC_X86_REG_EIP) != stop or cpu.reg_read(UC_X86_REG_ESP) != stack + 4
                or calls != i):
            raise ValueError(f"original call/return or draw count invalid at case {i}")
        yield Sample(i, dict(state=state, value=cpu.reg_read(UC_X86_REG_EAX)))


def native_draws(native: Path, inputs: list[int]):
    proc = subprocess.run([native, "--rng"], input="".join(f"{s}\n" for s in inputs),
                          text=True, capture_output=True, timeout=30)
    if proc.returncode:
        raise ValueError(f"native RNG exited {proc.returncode}: {proc.stderr.strip()}")
    for i, line in enumerate(proc.stdout.splitlines()):
        state, value = map(int, line.split())
        yield Sample(i, dict(state=state, value=value))


def run(args) -> int:
    inputs = seeds(args.cases)
    result = compare(FIELDS, original_draws(args.exe.read_bytes(), inputs),
                     native_draws(args.native, inputs), expected=len(inputs), strict=True)
    result.update(schema="mcr.fun-rng.v1", mode="single-step", exe_sha256=EXE_SHA,
                  native_sha256=sha256_file(args.native), cases=result.pop("ticks"))
    if detail := result["first_divergence"]:
        detail["input_state"] = inputs[detail["tick"]]
    print(json.dumps(result, indent=2))
    return int(result["status"] != "PASS")


def register(sub):
    parser = sub.add_parser("oracle-rng", help="Single-step the canonical Fun RNG (optional Unicorn)")
    parser.add_argument("--exe", type=Path, default=EXE)
    parser.add_argument("--native", type=Path, default=DEFAULT_NATIVE)
    parser.add_argument("--cases", type=int, default=4096)
    parser.set_defaults(func=run)
