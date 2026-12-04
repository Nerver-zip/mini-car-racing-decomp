---
title: "ID-3 Missile Static Path"
summary: "Pinned-binary evidence for the ID-3 missile's launch input, zero-spread direction and acceleration; no original missile runtime capture exists."
category: evidence
status: current
tags:
  - fun-modes
  - weapons
  - projectile
  - missile
---

# Evidence: ID-3 missile launch and acceleration

- Investigation date: 2026-12-04
- Exact game edition: Asphalt Duell, canonical reference only
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Tool: REA 6.9.0 with Ghidra 12.2; static analysis only
- Relevant VAs / RVAs: `0x40aef0` / `0xaef0`, `0x411390` / `0x11390`,
  `0x411b40` / `0x11b40`, `0x4201b0` / `0x201b0`, `0x4528b0` / `0x528b0`,
  `0x4528cd` / `0x528cd`
- Classification: instruction behavior observed in the shipped artifact;
  original runtime behavior unverified for ID 3

## Question

Can the captured ID-3 definition be implemented without inventing its launch
speed, spread path or acceleration behavior?

## Observations

The ignored, captured 56-byte definition table
`analysis/raw/qa-harness/fun-weapon-defs/fun_weapon_defs.bin` is 504 bytes. Its
ID-3 row records maximum speed `7.5` at `+0x00`, flags `+0x04..+0x07 =
0,1,0,1`, damage `40` at `+0x0c`, acceleration `10.0` at `+0x10`, zero
lifetime input at `+0x1c`, zero cadence at `+0x24`, one projectile at
`+0x28`, zero spread at `+0x2c`, and zero in the branch byte at `+0x30`.
The captured float `0.5` is at `+0x34`; the examined projectile constructor
does not read it as spread. Byte `+0x06` disables homing; byte `+0x07` requests
removal after vehicle contact. The `+0x24` zero-to-edge-trigger interpretation
follows the existing native trigger convention and is not separately observed
at runtime for ID 3.

`FUN_004201b0` calls `FUN_0040aef0` at `0x4203c9`, then calls
`FUN_00411390` at `0x42040e` when it processes a firing record. The output
record begins at the input buffer plus `0x30`; the caller passes its first
float as `FUN_00411390`'s `param_4`. These relationships are present in the
complete `0x4201b0` instruction Evidence below.

In `FUN_0040aef0`, the first output float is the square root of the sum of
squares of the actor's double fields at `+0x738` and `+0x740`. Instructions
`0x40b0b9..0x40b0cb` load and square those two doubles, add them, and call
`FUN_004528b0`. That wrapper calls `FUN_004528cd`; its body contains `FSQRT`
at `0x4528ec`. This resolves and corrects an interim hypothesis: this value
is not a random draw. In the native actor layout these inputs correspond to
the horizontal forward-vector components; that field-name mapping is an
evidence-backed layout inference, not an ID-3 runtime measurement.

`FUN_00411390` checks definition acceleration at `+0x10`. If it is zero, the
projectile starts at the definition speed. Otherwise it stores `param_4 +
1.0` as initial projectile speed at `+0x310`. For ID 3, this gives
`float(sqrt(forward_x² + forward_y²)) + 1.0`. On a level vehicle whose
horizontal forward vector has unit length, the resulting starting speed is
`2.0`.

`FUN_00411b40` updates nonzero acceleration before moving the projectile:
`speed += acceleration / manager_rate`, caps speed at definition `+0x00`,
then advances XYZ by `(speed / manager_rate) * direction`. The manager rate
`120` is independently derived from the captured Laser trajectory documented
in [Plasma edge evidence](FUN-PLASMA-EDGE.md); this ID-3 speed path has no
original trajectory capture.

`FUN_00411390` reads spread at `+0x2c` and tests byte `+0x30` for the alternate
direction-adjusted branch. ID 3 has both fields zero, so it takes the ordinary
straight branch with one projectile, no spread offset, and a normalized
launch direction. The alternate branch is not enabled by this row.

## Evidence records

The complete local REA bundle is retained at
`analysis/raw/rea/mcr12-missile-evidence.json` (ignored by Git). Relevant
Evidence IDs:

- `ev_fd0d9ce7ad50ca3d10ca2d84cbb898a3e63911c0186cfbfbf5afdb071db84341` —
  complete instructions for caller `FUN_004201b0`, including both call sites.
- `ev_681f3be7e2fa3b67b88b885aa80959e96cd47d70a5840805480f9cfe3fcacae0` —
  full analysis dossier for `FUN_0040aef0`.
- `ev_af218a5365c24a73b2b44860a9720b4d00f0590762ade58f56297055e4824edc` —
  complete assembly view for `FUN_0040aef0`, including the squared-double
  calculation at `0x40b0b9..0x40b0cb`.
- `ev_231296cfaa58ae4ad58bb12213029801487be7ff22c7dc5912931e5e07592cab` and
  `ev_4be658ae7ca51bf08431246199acccf7cc503a63a79616ebceb6b83745e7f8fc` —
  instruction records for the square-root wrapper and `FSQRT` body.
- `ev_66fda5a73c2dcb70a5e9fa2cd5dd2b8e7d853ddff7ca6008799edf4463e48142` and
  `ev_7b729f5cfda19c0be0ade7d6dd4f379fd1a4e0038fba7d5018665aab7806f102` —
  `FUN_00411390` analysis and instructions.
- `ev_623fa9689596afa4dd622e1c3ce667dcefb89a8a70d366b01b31f217a9a81ec1` and
  `ev_974d16a8ccd562ecbbd158725edd25f6f075fc457b2264d69a3ea46b3f2936c5` —
  `FUN_00411b40` analysis and instructions.

## Hypothesis / uncertainties

The `+0x738/+0x740` fields are treated as the native actor's `forward_x` and
`forward_y` values using the existing vehicle-state layout and orientation
updates. This mapping and the resulting initial-speed formula are statically
supported but lack a captured ID-3 runtime value. The weapon's visual asset,
sound, impacts, collision path on other surfaces, and damage attribution still
need original comparisons. No original ID-3 shot, hit or accelerated trajectory
was captured.

## Original runtime probe attempt

Bounded attempt `20261204T145552Z-3256611` configured the isolated headless
runner with `FUN_TRACE=1`, a route to a Deathmatch Missile purchase and a
tick-indexed front-slot input. The isolation smoke passed and the canonical
executable, DAT and launcher hashes matched. The dedicated Wine prefix update
then timed out in `wineboot -u` after 120 seconds, before the game process or
input route started; `prefix-init.log` remained empty, no QA trace files were
written, and the pre-run profile hash was restored. This is a runner setup
failure, not original-runtime evidence about the missile or its controls.

## Implementation / tests

The native path now implements ID 3's one-shot trigger, captured definition,
zero-spread straight launch, horizontal-forward initial-speed input and capped
acceleration. `fun-mode-session` checks the captured row values, launch
direction, ammunition consumption, six-update speed and lifetime, then confirms
the cap at update 70. These are native-only checks and do not establish original
runtime parity. The native frontend smoke now also buys the ID-3 cell through
the Capture garage on world 41, scripts the front-slot input at tick 400, and
checks that one round is consumed and one projectile is created in the
integrated race path:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --missile-fixture --track-count 1
```

This confirms native purchase-to-fire integration only. The original shot,
accelerated trajectory, impact and damage still require an isolated reference
capture. Combining `--missile-fixture --ammo-pickup-fixture` also verifies a
prepared definition-10 Ammo Up contact after the shot: the empty one-round
slot is restored to capacity and requests sound event 419. This is native-only
integration; neither the pickup's natural geometry nor Missile Ammo Up behavior
has been compared with the original.

---
