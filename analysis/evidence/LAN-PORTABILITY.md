---
title: "LAN portability and interruptions"
summary: "Why Intel and AMD computers refused each other and why one stalled computer stopped the others; the shared arithmetic, the host race clock and guest prediction that replace this; measurements before and after, and what has not been run on real hardware."
category: evidence
status: current
tags:
  - multiplayer
  - determinism
  - network
  - evidence
---

# LAN portability and interruptions

The format is in [NATIVE-LAN.md](../../formats/NATIVE-LAN.md) and the decision
in [ADR-0003](../../docs/decisions/0003-NATIVE-LAN.md#amendment-the-host-clock-and-portable-arithmetic).
Everything below is about the native LAN mode. The original's own network
play is described in [MCR-16-NETWORK.md](MCR-16-NETWORK.md).

Machine for every local measurement: Intel Core i5-1135G7, Arch Linux,
GCC 16. ARM64 results come from NDK r27c binaries under user-mode
`qemu-aarch64`, not from a device.

## Processors

**Cause (observed, [MCR-18](MCR-18-DETERMINISM.md)).** The simulation kept the
original's x87 `FSIN`, `FCOS`, `FPTAN` and `FPATAN` for extended-precision
trigonometry. Their last extended bit differs between Intel and AMD, and
ARM64 has neither the instructions nor an 80-bit type. Admission compared an
arithmetic fingerprint and refused each such pair before the race.

**Change.** Two parts, and only the first reaches offline play:

1. [Extended](../../include/mcr/simulation/extended.hpp) names the extended
   type. On x86 with GCC or Clang it is `long double`, as before. Elsewhere,
   and with `-DMCR_SOFT_EXTENDED`, it is a software type with the same 64-bit
   significand and rounding.
2. `dmath::PortableTrigonometry` switches one thread to correctly rounded
   trigonometry after the x87's own 66-bit reduction. A LAN race holds it
   from setup to settlement. Offline play, local multiplayer and the
   comparisons with the original keep the x87 instructions.

**Equality (observed).** `mcr_versus_tracks --all-tracks --computers 7
--shared-math --digests` writes the LAN digest and every car position for each
tick of all 35 courses, 8 cars, 201,221 ticks.

| Build | SHA-256 of the 201,256 lines | Time |
| --- | --- | ---: |
| x86-64, `long double` | `faf160144ae3e854ca13664e730d53dacdfb292da1e0cc21592edfd169907c86` | 102 s |
| x86-64, software type | the same | 136 s |
| ARM64, software type, qemu | the same | 20.5 min |
| x86-64, `long double`, on an AMD Ryzen 5 1400 | the same | |
| x87 trigonometry (offline rules) on the Intel i5, for comparison | `86269e8b…` | 69 s |
| x87 trigonometry on the AMD Ryzen | `21509b67…` | |

The admission fingerprint is `038a607b89472361` in all three shared builds.
The CTests `deterministic-math`, `extended` and `lan-rollback` pin it, the
arithmetic digest `4981f9f42edd4b09` and the digest of four short asset-free
matches with contacts, weapons and flags, `1dcbb93fb9b6cfe4`. A processor or
compiler that differs fails them.

**Effect on the race (observed).** Compared with the x87 rules over the same
35 races: about half of the courses never differ in any bit. The others first
differ between ticks 410 and several thousand, always in the last bits. No car
position differs by more than 0.001 units, every race ends on the same tick
with the same finishing order. The shared arithmetic costs about 0.16 ms more
per tick of eight cars.

**Limits.** Equality of the arithmetic on real Intel and AMD processors is
checked by CI on whichever hosted runners it gets
([CI.md](../../docs/CI.md)). One Intel and one AMD computer have
[raced each other](#intel-against-amd-observed-2026-12-23). ARM64 is emulation
only, and the LAN menu stays disabled there.

## Interruptions

**Cause (observed).** Protocol 3 was pure lockstep on one thread per
computer. The host published a window only after every peer had supplied it,
and nobody moved without it. The window thread also carried the network, so a
slow picture delayed the commands of everyone.

**Method.** Two copies of the game with separate X displays play A1 with
independent keyboard drivers, 60 pictures per second.
[LanProbe](../../src/app/drive/lan_probe.hpp) injects one interruption of each
kind and records every picture, sampled command and correction. The old
version is commit `6d057d1` with the same probe and no other change. Each
number is the longest time the **other, healthy** player saw no movement, over
both assignments (host interrupted, guest interrupted).

| Interruption of one computer | Before: other player stands still | After, loopback | After, degraded LAN |
| --- | ---: | ---: | ---: |
| None | 24 ms | 20 ms | 20 ms |
| Window thread stops for 1 s | 952 ms | 34 ms | 35 ms |
| Every picture takes 120 ms longer, 3 s | 138 ms | 20 ms | 20 ms |
| Controls not sampled for 1.5 s | 1,482 ms | 20 ms | 21 ms |
| Network thread stops for 1 s | 933 ms | 21 ms | 21 ms |
| Link cut for 1 s | 1,001 ms | 38 ms | 38 ms |
| Whole program stops for 1 s | 937 ms | 29 ms | 57 ms |
| Whole program stops for 3 s, guest | 2,911 ms | 22 ms | 44 ms |
| Whole program stops for 3 s, host | 2,934 ms | 992 ms | 998 ms |

The degraded LAN is a pair of network namespaces with 6 ± 1 ms delay, 0.25%
loss, 0.5% duplication and 3% reordering each way.

Further results after the change:

- **Continuity.** The healthy computer kept 118 to 120 ticks per second in
  every section. Before, the average fell to 81 to 109.
- **Agreement.** After every run both journals hold the same confirmed
  windows, the same state digest for each tick, and the same places, awards
  and accounts.
- **Recovery.** The interrupted computer is level with the host within 140 ms
  of the end of a stall. After a three-second host stop the guest needs 1.5 to
  1.7 s, because the host first makes up two seconds of its race.
- **Prediction error.** At the end of a one-second cut the guest's own car was
  at most 0.31 units and others at most 1.2 units from their confirmed
  places; after three seconds, 2.1 units. A car travels about 2 units per
  second. The correction is spread over 250 ms in the picture.
- **Controls.** The delay from a sampled command to the picture that shows it
  rose from 67 to 86 ms (95th percentile, undisturbed). This is the cost of
  the change: a command must now arrive before the host's deadline.
  In race time that is one window of four ticks: 13 ticks instead of 9 from what
  a scripted driver sees to the car that obeys. Under protocol 3 these drivers
  repeated nearly the same race every time, since the race waited for them; now
  each run differs a little. The simple arena driver, which did not look
  ahead, lost its way with the flag in about half of its one-minute matches. It
  now anticipates its own delay, and the suite repeats a match in which nobody
  scored.

The limits enforced by `--case faults` are a longest standstill of 250 ms,
control delay of 200 ms and recovery of 2.5 s for the healthy computer. A
host that is gone for longer than the two seconds a guest may predict is
allowed the remainder.

**A divergence found and fixed on the way.** The race's effects share one
random stream, and the list of skid marks draws from it once it holds 4,000
entries ([D-52](../../docs/DEVIATIONS.md)). While a guest showed a prediction,
the callback that moves the sound listener also aged that list, once per
picture. After about 4,000 ticks of an eight-car race with predictions the
guest drew one number less than the host, and the digest ended the race with
"Race out of sync". Six cuts of 1.5 s in one race with six computers reproduced
it (first difference at tick 3,828, in the effects' stream only, cars equal).
Pictures of a prediction now use a callback of their own that only moves
sounds, and the same run agrees to the end. It stays in the suite as
`lan_suite faults`, row `marks`.

## Intel against AMD (observed, 2026-12-23)

Two computers in one home: the Intel laptop on Wi-Fi and an AMD Ryzen 5 1400 on
a cable, both Arch Linux, the same binary. The frames of a private two-computer
LAN travelled between them over a VPN, because the laptop's firewall drops
broadcast replies.

| Race | AMD as host | Intel as host |
| --- | --- | --- |
| Two Versus races, live keys, second one surrendered | 3,938 and 1,632 ticks | 3,896 and 1,720 ticks |
| One race, all interruptions on the host | 13,688 ticks | 12,419 ticks |

In every race both journals hold the same digest for each tick, and the same
places, awards and accounts. Longest standstill seen by the guest while its host
was interrupted, clocks aligned to about 1 ms (Intel host: 13 ms):

| Interruption of the host | AMD host, Intel guest | Intel host, AMD guest |
| --- | ---: | ---: |
| None | 19 ms | 18 ms |
| Window thread stops for 1 s | 18 ms | 19 ms |
| Every picture 120 ms longer, 3 s | 20 ms | 24 ms |
| No input for 1.5 s | 19 ms | 19 ms |
| Network thread stops for 1 s | 18 ms | 19 ms |
| Link cut for 1 s | 28 ms | 27 ms |
| Program stops for 1 s | 27 ms | 21 ms |
| Program stops for 3 s | 997 ms | 965 ms |

The control delay was 84 to 86 ms (95th percentile), as on one computer.

**Relation to the original.** In the original's network play one command record
can advance a whole group, and a seat without a record keeps its previous
controls ([observed](MCR-16-NETWORK.md#per-seat-delivery)). Holding the last
steering of a late peer is therefore closer to the original than waiting. The
eight-window limit, neutral afterwards, and the prediction are native choices
([D-50](../../docs/DEVIATIONS.md)).

## Reproduce

[QA-HARNESS.md](../../docs/QA-HARNESS.md#interrupted-computers-and-links) has
the commands, including those for two physical computers.

## Unverified

- More than one Intel and one AMD model, and a mixed race with Windows hardware.
- Any ARM64 device, and LAN on ARM64.
- Interruptions on native Windows.
- Links with more than about 25 ms one-way delay. The deadline leaves a
  60 Hz peer about that much; slower commands are merged into later windows.
