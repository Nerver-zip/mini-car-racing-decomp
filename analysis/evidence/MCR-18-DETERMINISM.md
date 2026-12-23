---
title: "MCR-18 cross-platform simulation determinism"
summary: "Measured floating-point differences between glibc, MinGW-w64, Intel and AMD x87, and ARM64; the deterministic math layer that removes them; fidelity and cross-build equality results. Read before changing simulation arithmetic or the LAN compatibility check."
category: evidence
status: current
tags:
  - determinism
  - floating-point
  - multiplayer
  - evidence
---

# MCR-18 cross-platform simulation determinism

Question: can a Linux build and a Windows build of the shared simulation
produce bit-identical states from the same inputs, so that LAN peers on
both platforms agree on every committed tick? The probes are in
[analysis/scripts/mcr18_math_probes](../scripts/mcr18_math_probes/README.md).

Environment for every measurement below: Intel Core i5-1135G7 (Tiger
Lake). The hosts and runtimes were Arch Linux (GCC 16.2.1, glibc 2.44,
Clang 23.1.5), the `mcr-linux:24.04` container (Ubuntu GCC 13.3.0, glibc
2.39), and the `mcr-mingw:24.04` container (MinGW-w64 GCC 13-posix,
static libmingwex/libstdc++, msvcrt), run under Wine 11.23 in an
isolated prefix with no display. The Android NDK r27c produced static
arm64-v8a binaries, run under `qemu-aarch64` (user mode). None of these
results comes from native Windows or from a non-Intel x86 processor.

## Observed: the C libraries disagree

`libm_probe.cpp` hashed 2,000,000 results per function over the
simulation's argument ranges.

| Function | glibc 2.44 vs glibc 2.39 | glibc vs MinGW-w64 |
| --- | --- | --- |
| `sin`, `cos`, `tan`, `atan`, `atan2`, `hypot`, `pow` (double) | equal | differ |
| `sinf`, `cosf` | equal | differ |
| `atanf`, `atan2f` | **differ** | MinGW equals glibc 2.44 |
| `sinl`, `cosl` | equal | differ |
| `atan2l`, `remainder` | equal | equal |

So the old binary would not even agree with itself across Linux
distributions. Against a 300-bit mpmath reference
(`libm_dump.cpp`, `cr_check.py`, 60,000 inputs), these are the counts of
results that are not correctly rounded:

| Function | glibc 2.44 | glibc 2.39 | MinGW-w64 |
| --- | --- | --- | --- |
| sin / cos | 78 / 92 | 78 / 92 | 29 / 31 |
| tan / atan / atan2 | 129 / 58 / 47 | same | 2,321 / 4,160 / 7 |
| hypot / pow | 337 / 52 | same | 8,255 / 27 |
| sinf / cosf | 762 / 799 | same | 0 / 0 |
| atanf / atan2f | 0 / 0 | 4,169 / 9,815 | 0 / 0 |
| sinl / cosl (64-bit significand) | 1,470 / 1,817 | same | 8,880 / 10,302 |

Further observations, 200,000 inputs each (`sinl_vs_fsin.cpp`):

- glibc `sinl`/`cosl` are software routines. They differ from the x87
  FSIN/FCOS result in about 20% of cases (40,514 and 34,074).
- MinGW-w64 `sin(double)` equals `(double)FSIN` on every input: msvcrt
  uses the instruction.
- `atan2l` equals FPATAN in both runtimes.
- MinGW-w64 `sqrt(double)` in libmingwex is `fld; fsqrt; fstp`. At the
  64-bit x87 precision the simulation pins, this rounds twice. Optimized
  builds inline SQRTSD, but unoptimized ones call it. This was the first
  cross-build divergence: `mcr_state_oracle` output line 877, field
  `speed`, Linux `2.2197245973574842`, Windows `2.2197245973574837`
  (one ulp). The same mechanism produced 1-ulp differences that persisted
  through CPU races (`mcr_versus_tracks --trace-cpus`) and Versus replays.
- Text-mode output on Windows wrote CRLF journals, which invalidated 8
  Championship certification cases by pinned digest alone; the content
  was identical (`diff` after removing CR).

## Observed: Intel x87 transcendentals are not correctly rounded

`fsin_dump.cpp` and `fsin_analyze.py` compared 20,000 FSIN and FCOS results
with the exact value after reduction by the 66-bit pi/2 that the x87
uses. Every error is within 0.75 units of the 64-bit last place. Of the
40,000 results, 1,164 (2.9%) are not the nearest value, and the error
distribution has no exploitable structure. No portable formula reproduces
these bits. Against the exact pi, errors reach 3,667 ulp near multiples
of pi/2 (the 66-bit reduction).

The [MCR-16 slide fixture](MCR-16-NETWORK.md) depends on exactly this:
at yaw `0x1.128f08c1eca5cp+1`, FCOS returns
`-0x1.1618ce25a8102p-1 + 0x1p-54` (64-bit significand). The correctly
rounded value is `-0x1.1618ce25a8101p-1 - 0x1.ff8p-55`, one unit away,
because the exact value lies at 0.55 of a unit. Rounding the product to
binary64 then resolves the tie differently.

## Decision and implementation

[deterministic_math.hpp](../../include/mcr/simulation/deterministic_math.hpp)
replaces every C library call in the shared simulation:

- **double and float** `sin`, `cos`, `tan`, `atan`, `atan2`, `hypot`
  and `pow` are computed in double-double arithmetic with only IEEE +, −,
  ×, ÷ and square root, then correctly rounded to the argument type. On
  the 60,000-input set every result is correctly rounded (0 mismatches
  per function), and the same digest comes out of GCC 16, GCC 13 (Ubuntu
  and MinGW), Clang 23 and NDK Clang on ARM64.
- **long double** `sin`, `cos`, `tan`, `atan` and `atan2` execute FSIN,
  FCOS, FPTAN and FPATAN on x86 (the original's instructions). Elsewhere
  a correctly rounded model of the 66-bit reduction is used. That model
  differs from Intel's FSIN in 2.7% of 64-bit results (`x87_check.cpp`,
  400,000 inputs) and is never used by an x86 build.
- **Square roots** go through `dmath::sqrt` builtins, and every GCC or
  Clang target compiles with `-fno-math-errno -ffp-contract=off`.
  x86-64 and ARM64 use the square-root instruction, never a library
  call, and no FMA contraction (Clang contracts by default on ARM64).
  The exception is long double on ARM64, which is software binary128:
  there `sqrtl` is a call into bionic, whose binary128 square root
  (FreeBSD msun) is correctly rounded as IEEE 754 requires.
- `SimulationFloatEnvironment` pins x87 64-bit precision with
  round-to-nearest, and SSE round-to-nearest without FTZ/DAZ, at the step
  entry points (Windows x64 threads may start at 53-bit precision).
- The CTest `simulation-math-imports` fails if the simulation library
  references any non-exact C math function. It exempts the audio gain
  conversion in `combat_cues.cpp`, which never feeds state. (It also allowed
  `sqrtl` on AArch64 until the software extended type replaced binary128.)
- Replay and trace files are written in binary mode.

### Fidelity checks of this decision

A first version also used the portable model for long double. That
version failed 17 dev tests: `original-physics` at the slide fixture
(tick 1336) and 16 Fun-grid `state-oracle-local-grid-*` replays against
original captures. With the x87 instructions restored for long double,
and correctly rounded double/float kept, all 17 pass again. The
replacement of glibc double/float results by correctly rounded ones was
therefore not visible in any of those replays. The full certification
result is recorded in [the MCR-18 report](../../docs/MCR-18-DESKTOP-REPORT.md#verification).

## Admission

Historical values of protocols 2 and 3. Protocol 4 has a different probe and
[one value on every processor](LAN-PORTABILITY.md#processors).

`dmath::arithmetic_fingerprint()` hashes the portable self-test, a
mixed-precision long double/double/float probe in the simulation float
environment, and 2,049 long double transcendental results (including
the slide yaw). It goes into protocol-2 Hello; a host refuses a
different value as "Different simulation versions." Measured values:
`259051f19e1a9626` for the Linux dev build (GCC 16), the Linux package
(GCC 13) on Ubuntu 24.04 and Arch, the Windows package and the Windows
test bundle under Wine (MinGW GCC 13), all on the Intel test machine.
The portable `self_test_digest()` is `ba6e300894d16d37` on every build,
including ARM64. On ARM64 (NDK r27c, qemu), long double is binary128
and the x87 model replaces the instructions. Its fingerprint is
`4ac94648f43e2186`, so an x86 session refuses an ARM64 peer.

The Linux and Windows core tools ran the whole certification suite side
by side: 164 of 164 calls produced the same bytes (223,746,641 bytes of
standard output and 33 written files). See the
[MCR-18 report](../../docs/MCR-18-DESKTOP-REPORT.md#shared-simulation).

## Observed: AMD and Intel x87 results differ (2026-12-17)

GitHub-hosted CI runners are Intel or AMD at random. The same Linux
builds ran the `deterministic-math` and `original-physics` tests on
several of each (CI run 50149487799 and a temporary probe, run
50151785091, which built `original-physics` with non-aborting asserts):

| CPU | Arithmetic fingerprint | `original-physics` Intel values |
| --- | --- | --- |
| Intel Core i5-1135G7 (local), Xeon Platinum 8370C, Xeon Platinum 8573C (Windows), Xeon 6975P-C | `259051f19e1a9626` | all hold |
| AMD EPYC 7763 (Zen 3), EPYC 9V74 (Zen 4), EPYC 9V45 (Zen 5), on Linux and native Windows | `df432dc5e314f283` | the slide case only: `forward_x` and `vel_x` differ; `yaw` and `vel_y` hold |

Observed: the self-test digest (portable double and float arithmetic)
is the same on both vendors; only the x87 long double transcendentals
differ, and each vendor agrees with itself across generations and
operating systems. Every other test, including the Fun-grid replays and
the seeded Versus regression, passes on AMD. The slide case is an
Intel-observed binary64 tie one extended bit away (see above). Inferred,
not observed: the original game executes the same FCOS, so on an AMD CPU
it would round this tie the AMD way too.

Consequences at the time (LAN races have used
[shared arithmetic](LAN-PORTABILITY.md#processors) since protocol 4, which
removes the refusal): an Intel and an AMD machine refuse each other at LAN
admission, before any race. Two machines of the same vendor admit each
other across Linux and Windows. On AMD, single-player results follow the
original as run on AMD, not the Intel captures, at such ties. The
`original-physics` test requires the Intel values only on Intel CPUs.
Making Intel and AMD play together would need a software model of one
vendor's FSIN/FCOS bit pattern, which no portable formula reproduces
(above); this is not attempted.

## Unverified

- Native Windows play. CI runs the asset-free tests natively on Windows
  Server 2025 (the cross-compiled release bundle and an MSYS2 build); the
  fingerprints there match Linux on the same vendor. The player, a race and a LAN session with a GPU have not run
  on native Windows.
- Android devices. Only user-mode qemu was used.
