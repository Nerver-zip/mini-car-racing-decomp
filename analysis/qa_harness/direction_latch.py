"""Prepared crossing/turn control for the signed warning counter. No Wine or graphics."""
import hashlib
import struct

from .rng_oracle import EXE, EXE_SHA


def run():
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE
    from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESP, UC_X86_REG_EIP

    image = EXE.read_bytes()
    if hashlib.sha256(image).hexdigest() != EXE_SHA:
        raise ValueError("unexpected executable")
    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    # A single ordinary line never takes the lap/audio calls. Map only the
    # verified routine, constants, private car, candidate list and stack.
    entry, stop = 0x40c9f0, 0x40ce99
    cpu.mem_map(0x40c000, 4096, UC_PROT_EXEC | UC_PROT_READ)
    cpu.mem_write(entry, image[0xc9f0:0xce99])
    cpu.mem_map(0x45c000, 4096, UC_PROT_READ)
    cpu.mem_write(0x45c000, image[0x5c000:0x5d000])
    car, line, candidates, stack = 0x100000, 0x101000, 0x101100, 0x101800
    cpu.mem_map(car, 8192, UC_PROT_READ | UC_PROT_WRITE)
    cpu.mem_write(line, struct.pack("<6f", 0, 1, 0, 0, -1, 0))
    cpu.mem_write(candidates, struct.pack("<I", line))
    cpu.mem_write(car + 0xad0, bytes([1]))
    cpu.mem_write(car + 0xac8, struct.pack("<i", 3))
    # x before/after, heading, velocity, active, expected flag and counter.
    steps = [(0.5, -0.5, -1, -0.02, 1, 0, 1)]
    steps.extend([(-0.5, -0.5, -1, -0.02, 1, 0, k) for k in range(2, 241)])
    steps.extend([(-0.5, -0.4, 1, 0.02, 1, 0, 241),
                  (-0.4, -0.4, 1, 0, 0, 0, 241),
                  (-0.4, 0.5, 1, 0.02, 1, 1, 0)])
    for tick, (before, after, heading, speed, active, flag, count) in enumerate(steps, 1):
        cpu.mem_write(car + 0x795, bytes([active]))
        cpu.mem_write(car + 0x710, struct.pack("<8f", before, 0, before, 0, after, 0, after, 0))
        cpu.mem_write(car + 0x738, struct.pack("<6d", speed, 0, 0, heading, 0, 0))
        cpu.mem_write(stack, struct.pack("<III", stop, candidates, 1))
        cpu.reg_write(UC_X86_REG_ECX, car)
        cpu.reg_write(UC_X86_REG_ESP, stack)
        cpu.emu_start(entry, stop, count=1000)
        result = (cpu.mem_read(car + 0xad0, 1)[0], struct.unpack("<i", cpu.mem_read(car + 0xa18, 4))[0])
        if cpu.reg_read(UC_X86_REG_EIP) != stop or result != (flag, count):
            raise ValueError(f"step {tick}: {result}, expected {(flag, count)}")
    print(f"Prepared 0xc9f0 control passed {len(steps)} steps including forward return at 241")


if __name__ == "__main__":
    run()
