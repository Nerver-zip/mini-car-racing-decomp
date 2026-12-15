"""Prepared qualification flags at 0x419c78, before player elimination."""
from hashlib import sha256
from pathlib import Path
import struct
import subprocess
import sys

from .rng_oracle import EXE, EXE_SHA


def run(native: Path):
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
    from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ESP, UC_X86_REG_EIP

    image = EXE.read_bytes()
    if sha256(image).hexdigest() != EXE_SHA:
        raise ValueError("unexpected executable")
    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    for start, end in ((0x419b62, 0x419c78), (0x44f7c0, 0x44f872)):
        cpu.mem_map(start & ~4095, 4096, UC_PROT_READ | UC_PROT_EXEC)
        cpu.mem_write(start, image[start-0x400000:end-0x400000])
    owner, stack = 0x100000, 0x105000
    cpu.mem_map(owner, 0x6000, UC_PROT_READ | UC_PROT_WRITE)
    cases, reference = [], []
    for mode in (1, 5):
        for league in range(8):
            for level in range(3):
                target = 1400 + 200 * league + 400 * level
                for scores in ([0] * 8, list(range(8)), [-1, 0, 0, 1, 2, 3, 4, 5],
                               [900, 1000, 900, 700, 800, 500, 1000, 600],
                               [target-1, target, 0, 0, target+1, 0, target, 0]):
                    cpu.mem_write(owner + 0x3034, struct.pack("<I", mode))
                    cpu.mem_write(owner + 0x3048, struct.pack("<5I", level, 1, 7, league, 9))
                    for i, score in enumerate(scores):
                        cpu.mem_write(owner + 0x33f0 + i * 0x6c, struct.pack("<i", score))
                    cpu.mem_write(stack + 0x20, b"\xff" * 8)
                    cpu.reg_write(UC_X86_REG_EBP, owner)
                    cpu.reg_write(UC_X86_REG_ESP, stack)
                    cpu.emu_start(0x419b62, 0x419c78, count=2000)
                    flags = cpu.mem_read(stack + 0x20, 8)
                    if cpu.reg_read(UC_X86_REG_EIP) != 0x419c78 or max(flags) > 1:
                        raise ValueError("incomplete qualification pass")
                    reference.append(sum(flag << i for i, flag in enumerate(flags)))
                    cases.append(" ".join(map(str, (mode, league, level, *scores))))
    result = subprocess.check_output([native, "--stream"], input="\n".join(cases)+"\n", text=True)
    for case, expected, actual in zip(cases, reference, result.splitlines(), strict=True):
        if int(actual) != expected:
            raise ValueError(f"{case}: expected {expected}, got {actual}")
    return dict(status="PASS", schema="mcr.championship-qualification.v1",
                evidence_class="prepared", vectors=len(cases), checkpoint="0x419c78",
                exe_sha256=EXE_SHA, native_sha256=sha256(native.read_bytes()).hexdigest())


if __name__ == "__main__":
    print(run(Path(sys.argv[1]).resolve()))
