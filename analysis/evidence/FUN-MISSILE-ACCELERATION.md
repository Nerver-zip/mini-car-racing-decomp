---
title: "ID-3 Missile Launch and Runtime Trajectory Sample"
summary: "Pinned-binary evidence and two original world-41 firing traces establish the ID-3 launch input, seven accelerated trajectory samples, and a tick-570 edge contact; native matches bounded trajectories, edge tick and XY, and one prepared self-impact; broad impact behavior remains open."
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
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Tool: REA 6.9.0 with Ghidra 12.2; isolated Wine/Xvfb runtime trace
- Relevant VAs / RVAs: `0x40aef0` / `0xaef0`, `0x411390` / `0x11390`,
  `0x411b40` / `0x11b40`, `0x4201b0` / `0x201b0`, `0x4528b0` / `0x528b0`,
  `0x4528cd` / `0x528cd`
- Classification: instruction behavior observed in the shipped artifact;
  one original world-41 ID-3 shot compared for ticks 504–510 and captured
  through its tick-570 edge-handler expiry; the post-call XYZ is captured and
  inferred to be the edge-contact position, with native tick/XY comparison.
  Edge identity, natural vehicle impact, broad damage and attribution remain
  unverified


## Prepared original self-impact

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
isolated run `20261206T032112Z-993654` prepared ID 3, one round and interval
-1 before tick 499. Scripted front-1 input fired the original weapon. Before
tick 520, `FUN_PREPARE_PROJECTILE_HIT=4` moved the shooter XY relative to the
first projectile; it did not write health, source or projectile lifetime.
Post-update snapshots changed from health 60/source -1 and one active shot at
tick 519 to health 20/source 0 and zero active shots at tick 520. The original
planar Y velocity was 0.39949778725014623 after the hit. The portable native
fixture checks the same prepared placement and matches health, source and
removal. This is self-impact with a prepared slot and position, not a natural
or opponent hit.

A native attempt to compare Y velocity on the synthetic no-face flat course
produced approximately 0.352937: its shot remained at Z 0.04 before impact,
whereas the original world-41 shot was at Z 0.03. These are different contact
geometries, so the difference is not proof of an engine divergence. A canonical world-41 native replay now reproduces the sampled pre-impact
projectile XYZ (within `1e-5` XY and `1e-6` Z), relocates the car with the
same offset and matches post-impact Y velocity within `1e-5`, along with
health, source and shot removal. This is one prepared case; full XYZ velocity,
call-time pose and other post-hit fields are not compared. Reproduce with
`cmake --build --preset dev --target mcr_fun_objective_candidates_asset_tests`
and `ctest --preset dev -R ^fun-objective-candidates-local-asset$ --output-on-failure`.

`fun_state.bin` SHA-256:
`3ac42821400a908073fa15f0f348142a120987f48d872a8b59d4f6a32b23037e`;
`fun_projectile_trace.bin`:
`07a89463ca8600d3b53bfc07bd4b9c9cdb2d43b304d6c3ebbbfd4e68d0b6f61f`;
`fun_emp.bin`:
`c2bb6329aebadf564f2db40d9a9fb3f494fc4beb63da246e593277070fea9535`;
shim:
`ff592164e9645e723a3518b6afa699543c4ad1925e92a1fc53fe2e47e1860d0b`.
The isolation smoke passed, runner exited 0, media hashes matched before and
after, and the original profile was restored. The ignored probe and traces
are under `analysis/raw/qa-harness/mcr12-missile-impact/`. Reproduce with the
headless route in `FUN-MODE-RULE-STATIC.md`'s shared destruction section,
`MODE=batch`, `FUN_TRACE=1`, `FUN_EMP_TRACE=1`, `FUN_PREPARE_MISSILE=1`,
`FUN_PREPARE_PROJECTILE_HIT=4`, `ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=650`,
`MAX_TOTAL_STEPS=3000`, `EXIT_ON_DONE=1`, and `KEY=500:620:0x40`.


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

At the first participant, the call setup gives `FUN_0040aef0` the vehicle row
at coordinator `+0x234b8` in `ECX`; its prologue copies `ECX` to `ESI`. The
source fields are therefore the selected car's row offsets, not offsets into
the projectile manager or the output record.

In `FUN_0040aef0`, the first output float is the square root of the sum of
squares of the actor's double fields at `+0x738` and `+0x740`. Instructions
`0x40b0b9..0x40b0cb` load and square those two doubles, add them, and call
`FUN_004528b0`. That wrapper calls `FUN_004528cd`; its body contains `FSQRT`
at `0x4528ec`. This resolves and corrects an interim hypothesis: this value
is not a random draw. In the native actor layout these inputs correspond to
the horizontal velocity components, as corroborated by the runtime sample
below. The orientation vector is stored separately at `+0x750/+0x758`.

`FUN_00411390` checks definition acceleration at `+0x10`. If it is zero, the
projectile starts at the definition speed. Otherwise it stores `param_4 +
1.0` as initial projectile speed at `+0x310`. For ID 3, this gives
`float(sqrt(vel_x² + vel_y²)) + 1.0`. A stationary vehicle therefore starts
at speed `1.0`; a moving vehicle adds one to its horizontal velocity
magnitude.

`FUN_00411b40` updates nonzero acceleration before moving the projectile:
`speed += acceleration / manager_rate`, caps speed at definition `+0x00`,
then advances XYZ by `(speed / manager_rate) * direction`. The manager rate
`120` was first derived from the Laser trace and is also supported by this
missile trace's speed increments and position deltas.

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
- `ev_fce217aa19d7f3173065c872cdda9f03d6a897d57c03a2d732b252a93c0912f3` —
  `FUN_00412ad0` instructions, including the non-reflecting edge branch,
  contact-state call and lifetime write. Ghidra's decoded instructions are
  used as evidence; pseudocode remains a hypothesis.

## Hypothesis / uncertainties

The native implementation originally used `forward_x/forward_y` for the
launch scalar. The original capture below disproved that mapping: the car's
orientation was approximately `(0,1)`, while the planar-velocity input was
`(0,0)`, and the observed projectile speed was consistent with base speed
`1.0` followed by one `10/120` acceleration update. The native formula and
regression now use `vel_x/vel_y`. The weapon's visual asset, sound, impact,
later collision and damage attribution still need original comparisons.

## Original runtime runs

Bounded attempt `20261204T145552Z-3256611` configured the isolated headless
runner with `FUN_TRACE=1`, a route to a Deathmatch Missile purchase and a
tick-indexed front-slot input. The isolation smoke passed and the canonical
executable, DAT and launcher hashes matched. The dedicated Wine prefix update
then timed out in `wineboot -u` after 120 seconds, before the game process or
input route started; `prefix-init.log` remained empty, no QA trace files were
written, and the pre-run profile hash was restored. This is a runner setup
failure, not evidence about missile behavior.

The later bounded run `20261204T155237Z-3334038` completed the isolated
frontend route on world 41, bought the Missile garage entry (weapon ID 3), and fired it
with the QA shim's `KEY=500:620:0x40` input. The isolation smoke passed; the
canonical ISO was mounted read-only at `/mnt/asphalt`, and the executable, DAT
and launcher hash checks passed before and after the run. Only `FUN_TRACE=1`
was enabled; no state-preparation hook was used for the shot. The raw trace
`analysis/raw/runtime-traces/mcr03/followup/20261204T155237Z-3334038/qa-io/fun_projectile_trace.bin`
is 15,704 bytes (SHA-256
`4c173cf182d98aa19546f1d06c327759a442dfeacfe0a25f48ee5124162bd9f1`). Its
151 rows cover ticks 500–650; each row is an 8-byte `(tick, active_count)`
header followed by the first two 48-byte projectile slots. The matching car snapshot is 1,312 bytes
(SHA-256 `1b4160201acbfcd4f8b0f5c172bd58b49f7b9306cf09002bdfb40ac743bf7cb6`).

The projectile manager's active count first becomes 1 at tick 504. The record
contains weapon ID 3, direction approximately `(-4.37114e-8, 1, 0)`, speed
`1.083333373`, lifetime `32766`, and position
`(5.482646465, -2.340971947, 0.04)`. At that same tick the car has
`+0x738/+0x740 = (0,0)`, orientation `+0x750/+0x758 ≈ (0,1)`, and yaw
`1.570796327`. This distinguishes the velocity-magnitude input from the
unit-length orientation hypothesis: the launch constructor's base speed is
consistent with `1.0`, then the manager adds `10/120` before the sampled
movement. Native now matches the original's direction, position, speed and
lifetime for ticks 504–510 within the test tolerances (position/speed
`1e-5`, direction `1e-6`). The sampled Y positions are `-2.340971947`,
`-2.331249714`, `-2.320832968`, `-2.309721947`, `-2.297916412`,
`-2.285416365`, and `-2.272221804`; speed rises from `1.083333373` to
`1.583333611` in `1/12` increments.

The first run's active count remains 1 through tick 569 and is 0 at tick 570.
It did not identify why the projectile left the pool because its edge hook was
sampled only at ticks 540–550.

A second bounded run `20261204T184019Z-3383916` repeated the world-41 menu
route with the same tick-indexed fire input and added post-call edge logging
for ticks 540–550 and 565–575. Its isolation smoke passed and the canonical
executable and DAT hashes matched after the run. The route wrapper rejected the
first, redundant intro click at t=10 because no X11 window was under the
pointer; all subsequent scripted clicks completed on the private display, the
route reached the race, and the projectile traces were written. Treat this as
a captured original shot with an explicit startup-input caveat, not a
completely clean route-validation result. The app ended through its scripted
`quit` cleanup.

The 544-byte `qa-io/fun_edges.bin` contains 17 post-call records: ticks
540–550 and 565–570 (SHA-256
`19fc3a8745b56082f9560bb5d5b10adf8ee17b1978996bdf6a9f6a6725781d7e`). The
shim hook at call site `0x4118a2` records the dword at slot `+0x2c` before and
after `FUN_00412ad0`. At ticks 565–569 slot 0's signed high halfword counts
from 32706 down to 32702 and is unchanged across each edge call. At tick 570,
with nine candidate faces supplied to the routine, the word changes from
`0x7fbd0004` to `0xffff0004`: the signed high halfword changes from 32701 to
-1. The same run's projectile trace has active count 1 through tick 569 and 0
at tick 570. This directly ties the removal to the edge-handler call for this
shot. The same row stores post-call XYZ from the projectile slot's offsets
`+0x2f8/+0x2fc/+0x300`: `(5.482646465, -0.225300953,
0.0299999993)`. It reports nine candidate faces, but does not identify the
selected face or edge.

For the pinned executable SHA above, the Ghidra instruction record for
`FUN_00412ad0` (VA `0x412ad0`, RVA `0x12ad0`, Evidence ID
`ev_fce217aa19d7f3173065c872cdda9f03d6a897d57c03a2d732b252a93c0912f3`)
shows the non-reflecting branch at `0x412dbf`. Instructions
`0x412dfd..0x412e33` rewind the projectile's XYZ by the computed segment
fraction, `0x412e35` calls `FUN_004128f0`, and `0x412e3a` stores lifetime
`-1`. This supports interpreting the hook's returned XYZ as the edge-contact
state; the helper's Z update and selected face/edge are not independently
reconstructed. The later `missile-after-fire.png` screenshot shows the race,
not the contact.

## Implementation / tests

The native path now implements ID 3's one-shot trigger, captured definition,
zero-spread straight launch, horizontal-velocity initial-speed input, capped
acceleration and non-reflecting edge expiry. `fun-mode-session` retains the
launch, ammunition, six-update speed/lifetime and speed-cap checks, compares
seven native world-41 samples with original ticks 504–510, and checks that a
non-reflecting ID-3 shot expires on first contact with a synthetic boundary
(tick 13 in that fixture). The canonical-asset test now starts from the
captured tick-504 state, replays acceleration against world 41, and finds an
edge intersection at tick 570 whose X/Y match the captured post-call values
within `0.00002`. It does not compare the selected original face/edge or claim
3D contact parity by itself. The native frontend smoke also buys the ID-3 cell
through the Capture garage on world 41, scripts the front-slot input at tick
400, and checks that one round is consumed and one projectile is created in
the integrated race path:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --missile-fixture --track-count 1
```

The smoke confirms native purchase-to-fire integration. The original
launch comparison covers the first seven projectile samples; a separate prepared self-impact is documented above. Natural and opponent impacts remain unverified. Combining
`--missile-fixture --ammo-pickup-fixture` also verifies a prepared
definition-10 Ammo Up contact after the shot: the empty one-round slot is
restored to capacity and requests sound event 419. This is native-only
integration; neither the pickup's natural geometry nor Missile Ammo Up behavior
has been compared with the original.

## Ground following and owner immunity

The full original projectile records from the same run show that Z already
changes before edge contact: it is `0.04` through tick 510, `0.0344444439`
at 511, and `0.03` from 512 through the tick-570 edge call. The post-update
owner-immunity byte at slot `+0x2a` is 6 at tick 504, counts down to 0 at
510, and remains zero. On executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00411390` RVA `0x11390`, instructions `0x411617..0x411656`, initializes
that byte to integer manager rate / 20 when definition byte `+5` is set,
otherwise 1. `FUN_004117c0` RVA `0x117c0`, instructions `0x4118f8..0x41192e`,
decrements it only when the owner does not intersect the projectile.

For a selected containing face and definition byte `+5` set,
`FUN_00412190` RVA `0x12190`, instructions `0x4122e2..0x4123b3`, clears
vertical direction, approaches ground + `0.03F` by at most
`0.4F * speed / manager_rate`, suppresses a downward step while that byte is
nonzero, and clamps Z to at least ground + `0.03F`. With no selected face,
the separate heightfield fallback does not execute this adjustment. The
captured ID-1, 3, 5, 6 and 7 definition rows have byte `+5` set. The native
projectile world now follows this bounded path and uses the six-count at
120 Hz. Its canonical world-41 asset fixture compares original Z and immunity
at every tick 504–569 and verifies expiry at 570. The earlier independent
edge-intersection fixture still matches contact XY; constant Z and zero
vertical direction at the edge support the observed contact Z of `0.03`, but
the native test does not capture the removed shot's contact record directly.
Other surfaces, airborne shots, floating-point boundaries and full 3D contact
behavior remain unverified.

---
