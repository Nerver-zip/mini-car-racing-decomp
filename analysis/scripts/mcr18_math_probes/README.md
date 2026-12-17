---
title: "MCR-18 floating-point probes"
summary: "Small programs that measured runtime math differences, Intel x87 transcendental accuracy and the deterministic math layer. Read with the MCR-18 determinism evidence note."
category: directory-guide
status: current
tags:
  - determinism
  - floating-point
---

# MCR-18 floating-point probes

These programs back [MCR-18 determinism evidence](../../evidence/MCR-18-DETERMINISM.md).
Build them with the host compiler, in `mcr-linux:24.04` and in
`mcr-mingw:24.04` (`packaging/in-container.sh`), and run the Windows
binaries under the isolated Wine prefix. The Python checkers need
`mpmath` in a private virtual environment.

| File | Measures |
| --- | --- |
| `libm_probe.cpp` | FNV digests of 2,000,000 results per C library function |
| `libm_dump.cpp`, `cr_check.py` | Per-input results and their distance from correct rounding (mpmath, 300 bits) |
| `dmath_dump.cpp` | The same inputs through `mcr::simulation::dmath` |
| `sinl_vs_fsin.cpp` | `sinl`/`cosl`/`atan2l` and `sin(double)` against the x87 instructions |
| `fsin_dump.cpp`, `fsin_analyze.py` | Intel FSIN/FCOS error after the 66-bit pi/2 reduction |
| `x87_check.cpp` | The portable x87 model against FSIN/FCOS/FPTAN/FPATAN |
| `gen_vectors.py` | Reference vectors in `tests/simulation/deterministic_math_test.cpp` |
| `fpcw.cpp` | x87 control word and MXCSR on the main thread and a new thread |
