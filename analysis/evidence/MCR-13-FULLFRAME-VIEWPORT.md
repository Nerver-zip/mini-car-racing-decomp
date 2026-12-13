---
title: "MCR-13 full-viewport comparison: prepared two-car combat scenes"
summary: "Both viewports of prepared two-car encounters compared in full against the Original. EMP Missile (round 1): P1 pre-HUD exact at seven ticks under a QA camera-subject diagnostic; P0 exact outside HUD boxes. Round 2 adds machine gun (tick 505 exact in both viewports; later ticks keep small residuals), standard Missile (P0 exact at tick 531, P1 and later ticks keep residuals) and Laser elimination (residuals on the target and its effects, and P1 framing off before the hit and after the kill). Round 5: the Original references were re-captured with the current QA shim build, which removes the olive Missile object (a build-dependent artefact, withdrawn); a QA-only target drop from the prepared height and a QA-only post-kill subject camera make the Laser P1 framing exact before the hit and after the kill. Target shading and the fireball core remain open. Every residual is localised below; none is claimed as a faithful match. Nitro and rear-item frames were not measured."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rendering
  - camera
  - full-frame
  - mcr-13
---

# MCR-13 full-viewport comparison: prepared EMP Missile hit

## Scope and references

- Canonical executable `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; canonical
  `datfile.dat` SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
  (recorded in the Original run manifest).
- Original run `mcr13-r161-emp-impact-same-model` (command in
  [MCR-13-MISSILE-VISUAL.md](MCR-13-MISSILE-VISUAL.md#matched-target-paint-and-gameplay-crops-rounds-167168)):
  two drivers in world 41, both model 4; P0 is a garage-purchased EMP Missile at
  ticks 500..506 and P1 is the prepared stationary target. It holds seven pre-HUD
  frames (`qa-io/frames`, 640x460) and seven post-HUD frames (`qa-io/frames_full`,
  640x480) at ticks 529, 530, 534, 538, 545, 560 and 579.
- Native `r187` (`analysis/raw/qa-harness/mcr13-r187-emp-wheel-byte`): default render,
  `MCR_QA_CAPTURE_PRE_HUD=1`, P0 camera, native ticks 425, 426, 430, 434, 441, 456, 475.
  Its PNGs are byte-identical to a re-run of the current tree (ticks 425, 456, 475).
- Native `mcr13-fullframe-p1-subject`: the same fixture with the QA-only camera
  subject `MCR_QA_FUN_CAMERA_SUBJECT=1` (below), same ticks.

## Observed Original layout

- **Observed:** the pre-HUD frame's rows 0..219 hold a complete view centred on P1
  (the red target sits near the centre of the 220-row view). Rows 240..322 are fully
  black at tick 529 and the rest of rows 240..459 is partly drawn, so the pre-HUD
  P0 view is unavailable (the same at ticks 545 and 579).
- **Observed:** the post-HUD frame holds both views. The P0 view (with the `1ST`
  label, `PTS` counter and a target arrow) is at rows 20..239; the P1 view is at
  rows 240..459; bars occupy rows 0..19 and 460..479. At tick 529 the pre-HUD upper
  view equals the post-HUD lower view (P1) except for 3,091 pixels, all in the top
  40 rows (labels and the bar) and in the bottom-left arrow area, so the pre-HUD
  P1 frame is the presented P1 view without HUD overlays.
- **Inferred:** the 220-row view centre is row 110, so a native frame with the
  target anchored at row 230 maps to Original row = native row - 120 (P1), and the
  P0 view maps to native row = post-HUD row + 100.

## Results

Mismatch counts are RGB565 pixels over the full 640x220 viewport. Scene mismatches are
mismatches outside the HUD boxes. The P1 comparison has no HUD boxes.

| Original tick | Native tick | P1 pre-HUD total | P0 post-HUD total | P0 in HUD boxes | P0 scene (outside HUD) |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 529 | 425 | 0 / 140,800 | 2,136 | 2,136 | 0 |
| 530 | 426 | 0 | 2,136 | 2,136 | 0 |
| 534 | 430 | 0 | 2,136 | 2,136 | 0 |
| 538 | 434 | 0 | 2,136 | 2,136 | 0 |
| 545 | 441 | 0 | 2,136 | 2,136 | 0 |
| 560 | 456 | 0 | 2,136 | 2,136 | 0 |
| 579 | 475 | 0 | 2,136 | 2,136 | 0 |

A search over ±4 columns and ±6 rows found no better alignment than the nominal
one at any tick. These are exact matches of the whole viewport, not a sample.

Native P1 is the subject-view render. Native P0 is the default render. The
evidence script is `analysis/qa_harness/fun_fullframe_compare.py`. It also writes
`original`, `native` and `diff` PNGs and a `summary.json` to
`analysis/raw/pr-evidence/mcr13-fullframe/`.

### HUD boxes (P0 viewport coordinates, half-open)

- `(130,0)-(195,42)`: `1ST` position label.
- `(530,0)-(590,26)`: `PTS` points counter.
- `(60,170)-(125,220)`: target arrow.

All 2,136 P0 mismatch pixels at each tick lie inside these boxes. The native
pre-HUD capture does not draw them: no `1ST` or `PTS` text exists in `src/app`, and
the arrow is suppressed under `MCR_QA_CAPTURE_PRE_HUD`. The boxes also cover scene
pixels, which therefore remain unverified in those regions.

## Camera classification

- **P0 (default render):** the native P0 camera matches the Original P0 view.
  Outside the HUD boxes all 140,800 - 2,136 pixels match at all seven ticks, which
  includes the tan P0 car, the red target, its shadow, the EMP smoke and the
  effects.
- **P1 (default render, before the diagnostic):** the P1 view is an exact
  translation of the native P0 render where both are defined (0 mismatches in
  106,920 to 108,020 overlap pixels per tick, with the shift
  `(dx, dy)` = `(-149..-154, 75..77)` varying by tick). The remaining
  32,780 to 33,880 pixels per tick lie outside the native P0 frame (about 23 to 24 %
  of the viewport). These are the left strip of the P1 view, which the single-view
  render never draws.
- **P1 (subject-view diagnostic):** framing the target removes the uncovered
  strip. The complete viewport then matches at offset (0, 120) at all seven ticks.

### Native change (QA diagnostic, default off)

`src/app/native_race_viewer.cpp` adds `MCR_QA_FUN_CAMERA_SUBJECT`. When set, and only
while the local car's shifted projection stays within ±320 columns and ±230 rows of
the target's camera origin, the raster camera is taken from the controlled target
and the local car's anchor is shifted by `local origin - subject origin`. The
body, shadow and projection all share that anchor. The target's own anchor is
unchanged and lands at the centre. Outside that range the ordinary local-car camera
is used. Without the variable the code path is unchanged; the P0 PNG hashes match
r187.

- **Observed:** the first attempt, without the range guard, stopped at tick 0 with
  "following-camera vehicle projection left the A1 viewport", because the target is
  far from the local car before the fixture places it.
- **Inferred:** the Original P1 split view is framed on P1 with the anchor at row
  110. The x86 split-rectangle branches of `FUN_0041ed10` were not traced; the
  anchor and rectangle are pixel-level inferences from this one encounter.

## Round 2: machine gun, standard Missile and Laser elimination

Original references (retained, ignored local raw; executable SHA-256 as above):

- Machine gun `mcr13-v4-mg-line-c`: two cars, P0 purchased Machine Gun (`weapon:2`),
  P0 prepared at tick 499, key 0x40 at 500..560. Full frames at 505, 530 and 569.
- Standard Missile `mcr13-v-missile-dump-a`: P0 purchased Missile (`weapon:3`, model
  0), prepared at tick 499, key 0x40 at 500..506. Hit at 531 (P1 60 to 20). Full frames
  at 531, 532, 533, 534, 536, 538, 545, 560 and 569.
- Laser elimination `mcr13-r83-original-target`: P0 purchased Laser (`weapon:1`),
  P1 target 0.9 m ahead. P1 health 60 to 20 at 518 and to -20 (inactive) at 596. Full
  frames at 510, 514, 518, 590, 595, 600 and 605.
- **Observed (`fun_duel_pose.bin`):** the P1 target is stationary at
  (4.85264635, -2.43921354), yaw pi/2, in the machine-gun and Missile runs (the EMP
  non-same-model prepared pose). In the Laser run P1 is at (5.4826, -1.5392) with z
  settling 0.04 to 0, i.e. 0.9 m ahead of P0.
- **Observed (colour):** the Original P1 is red in all three runs; the stationary QA
  participant, which in the native code draws the owner's mesh and paint, was tan.

### Native changes (QA-only, default off)

- `src/app/native_original_drive_loop.cpp`: the `MCR_QA_FUN_MG_POSE` block also calls
  `prepare_emp_impact_pose(false)`, placing participant 1 at the Original P1 pose.
- `src/app/native_race_viewer.cpp`: when `MCR_QA_FUN_CONTROLLED_PARTICIPANT` is set and
  one of `MCR_QA_FUN_MG_POSE`, `MCR_QA_FUN_TARGET_DISTANCE`, or `MCR_QA_FUN_MISSILE_MATCH`
  with `MCR_QA_FUN_EMP_IMPACT` is set, the QA target loads variant 4 of the owner's model
  (the Original P1 colour). Not x86-verified; see D-45.
- `analysis/scripts/mcr-fun-frontend-smoke.py`: `--controlled-participants` is accepted
  with `--machinegun-fixture` when `MCR_QA_FUN_MG_POSE` is set; the laser-only rows and
  combat checks are skipped; the machine-gun path requires a participant hit.
- `analysis/qa_harness/fun_fullframe_compare.py`: `--pairs` and `--prefix` options. The
  default (EMP) output and `--check` behaviour are unchanged; the default check still
  passes and the machine-gun P0 render was reproduced byte-identically.

### Results

Mismatch counts are RGB565 pixels at the nominal alignment (P1: native row = Original
row + 120; P0: native row = Original row + 100). P0 scene excludes the three HUD boxes;
the HUD count is shown separately. P1 has no HUD boxes, so its total is the scene count.
Native ticks are event-paired (see the reproduction block).

Machine gun (native = Original - 104):

| Original | Native | P1 total | P0 scene | P0 in HUD boxes |
| ---: | ---: | ---: | ---: | ---: |
| 505 | 401 | 0 | 0 | 2,136 |
| 530 | 426 | 45 | 45 | 2,136 |
| 569 | 465 | 177 | 170 | 2,143 |

Standard Missile (native = Original - 104):

| Original | Native | P1 total | P0 scene | P0 in HUD boxes |
| ---: | ---: | ---: | ---: | ---: |
| 531 | 427 | 275 | 0 | 2,136 |
| 532 | 428 | 426 | 151 | 2,136 |
| 533 | 429 | 426 | 151 | 2,136 |
| 534 | 430 | 428 | 153 | 2,136 |
| 536 | 432 | 480 | 205 | 2,136 |
| 538 | 434 | 483 | 208 | 2,136 |
| 545 | 441 | 527 | 252 | 2,136 |
| 560 | 456 | 547 | 272 | 2,136 |
| 569 | 465 | 529 | 254 | 2,136 |

Laser elimination (event-paired: hit 518 = native 414, kill 596 = native 494):

| Original | Native | P1 total | P1 best shift (overlap mismatches) | P0 scene | P0 in HUD boxes |
| ---: | ---: | ---: | --- | ---: | ---: |
| 510 | 406 | 120,840 | (0,-6) (5,642) | 1,780 | 2,158 |
| 514 | 410 | 112,838 | (0,-3) (3,495) | 1,554 | 2,157 |
| 518 | 414 | 96,524 | (0,1) (2,017) | 1,356 | 2,157 |
| 590 | 488 | 878 | (0,0) (878) | 857 | 2,157 |
| 595 | 493 | 890 | (0,0) (890) | 869 | 2,157 |
| 600 | 498 | 125,639 | (4,0) (125,097) | 2,881 | 2,072 |
| 605 | 503 | 125,405 | (4,0) (124,809) | 2,887 | 2,072 |

The Missile and machine-gun P1 totals are at their best shift. For the Laser P1 at
510 to 518, the nominal total overstates the offset: the shift search over +/-40
columns and +/-120 rows gives (0,-3) at tick 514 with 1,575 overlap mismatches.

### Classification

- **Machine gun, tick 505:** exact in both viewports (0 P1 pixels; P0 scene 0).
- **Machine gun, tick 530 (45 px per viewport):** every mismatch lies on that viewport's
  machine-gun tracer segment (P1 box x 393..437, y 118..133; P0 box x 249..293,
  y 75..90), one pixel per column. `mcr_fun_line_pixels_verify` replays the four
  captured Original calls (ticks 505 and 530, two viewports each) with zero mismatches
  over 180 changed pixels, so the blend routine matches the Original on its own inputs.
  **Inferred:** the native tail `V = P - 0.025 D S` differs by about one unit at this
  tick (shot position or speed). Not established; not fixed.
- **Machine gun, tick 569 (170 to 177 px):** the residual lies on the target body (P1 box
  x 316..351, y 81..111). The Original has three target hits (health 60, 54, 48, 42 at
  510, 540 and 560); the native run has one hit by tick 465 (native 406; the next is
  native 486, i.e. Original 590). **Inferred:** a hit-effect or damage-state difference
  from the hit schedule. The native fixture's shot timing (24-tick cadence, fewer hits)
  is a combat-timing difference outside this presentation comparison.
- **Missile, tick 531:** P0 is exact outside HUD boxes. The 275 P1 pixels lie at
  x 404..431, y 0..14, where the Original shows a small olive course object that the
  native view does not draw. Object placement was not established.
- **Missile, ticks 532 to 569:** the P0 residual is on the red target (box
  x 156..181, y 42..57 at 545 and 569). The P1 residual is on the target and its
  explosion (x 300..440, y 2..102). In the Original the target is darker with a white
  hot core on the fireball; the native target is brighter without it. The native target
  has one Missile hit by tick 465 (native 427; the second is at 508). **Inferred:**
  damage-state shading and explosion core; not established.
- **Laser elimination, ticks 510 to 518:** the P0 residual is on the target and its
  effects (box x 481..590, y 22..54). The P1 nominal alignment is off by about three
  rows (best (0,-3) at 514). **Not explained.** Enabling `MCR_QA_FUN_TARGET_PHYSICS=1`
  (`mcr13-fullframe-kill-tp-*`) changes counts by at most 3 pixels, so the target z
  settling is not the cause.
- **Laser elimination, ticks 590 and 595:** P0 residual 857 to 869 px on the target
  (box x 482..590, y 8..40); P1 878 to 890 px in box x 302..410, y 69..101, aligned at
  (0,0). The target and its effects remain the residual; the cause is not established.
- **Laser elimination, ticks 600 and 605 (after the kill):** P0 2,881 to 2,887 px across
  box x 242..590, y 4..37; the P1 view differs over the whole frame (best shift (4,0),
  still about 125,000 mismatches). **Not explained.** The Original camera changes after
  the kill; the native subject camera does not follow.

### Evidence files

`analysis/raw/pr-evidence/mcr13-fullframe/` (ignored local output): `mg-`, `missile-`,
`kill-` and `kill-tp-` prefixed `original`, `native` and `diff` PNGs and
`*-summary.json` files, plus the round-1 `p0-`/`p1-` set. Local only; not attached to a
PR.

## Round 3: x86 checks of the round-2 residuals

This round rechecked each round-2 residual against the pinned executable (SHA-256
`75df2508...`, read with `objdump` only). No original pixels were tracked. The retained
Original and round-2 native runs were reused; one native machine-gun run was repeated
(`mcr13-r2-fullframe-mg-p0`, same command as round 2, ignored local raw).

### Machine gun: producer and projection (observed, x86)

- **Producer `0x41203c`** (case 3 of the switch in `FUN_00411e10`). Per component the x87
  sequence is `fld D_i; fmul S; fmul [0x45c5f8]; fsubr P_i; fstps V_i`, with `0x45c5f8` the
  float32 `0.025`. So `V_i = float32(P_i - (D_i * S) * 0.025f)`; the `fstps` is the rounding
  step. V is written at record `+0x14..+0x1c`.
- **Subtype.** The type-3 loop of `FUN_00423a20` writes the record subtype byte `+0xd = 3`
  (`0x423ad9..0x423aea`).
- **Head.** `FUN_00423910`, called per record, projects the shot position P (float32 at the
  shot pointer `+0/+4/+8`) and stores int16 X/Y at record `+4/+6`.
- **Tail.** The type-3 loop of `FUN_00423a20` (`0x423ad9..0x423ba0`) projects V and stores
  int16 X/Y at `+0x20/+0x24`.
- **Both:** `X = trunc(((z*m2 + y*m1) + x*m0 - bias0 + m3) + 0.5)` and
  `Y = trunc((bias1 - (z*m6 + y*m5 + x*m4 + m7)) + 0.5)`, clamped to `[-32767, 32767]`.
  `trunc` is `FUN_00451f30` (`fistp` with RC = chop). The control word is 53-bit (see
  `MCR-13-PROJECTILE-SLOT-STATE.md` section 8.1), so each step is an IEEE double.
- **Native change.** `render::original_tracer_tail_point` and
  `render::original_tracer_screen_point` (`src/render/fun_tracer_line.cpp`) implement these
  steps; the weapon-0 branch of `src/app/native_race_viewer.cpp` uses them. The shared
  `project_original_race_world_point` is unchanged. It uses `long double` and orders the Y
  terms as `(bias1 - sum) - m7`, where the Original computes `bias1 - (sum + m7)`; this can
  differ in the last bit and was not changed here. Unit test `fun-tracer-line` covers the tail
  store, the projection order and the clamp.
- **Effect on frames (observed).** The tick-401 and tick-465 native PNGs are byte-identical
  before and after the change, and the tick-505 match is unchanged (P0 scene 0). The change
  agrees with x86 but these frames do not show it altering any pixel.

### Machine gun tick 530: a missing tracer, not an endpoint error (observed)

- The native P0 frame at tick 426 (Original 530) draws no tracer. The Original draws two
  shots (`fun_line_pixels.bin` calls 2 and 3, P0 box x 249..293, P1 box x 393..437). The
  native trace at 426 reports `shots=0`. The only native shot (tick 401, screen `263,200`,
  Original `263,80`) is gone before 426, after it reaches the target 0.4 m ahead.
- The 45-pixel residual in each viewport is therefore the Original's tracer pixels. The
  round-2 inference (tail one unit off) is **withdrawn**.
- P0 scene counts after the change (round 2 in brackets): tick 505 0 (0), tick 530 45 (45),
  tick 569 170 (170). P1 was not re-run.
- **Resolved in round 4:** the Original has one live shot at 530, not two, and the native
  fixture's key script was the cause (see Round 4).

### Olive object: specific to the standard Missile run (observed; identity not established; superseded in round 5)

- The olive object at P1 box `(404..431, 0..14)` appears in the Missile run
  `mcr13-v-missile-dump-a` at every tick from 531 to 569 (169 olive-coloured pixels in that box
  at 531..538 and 545..569). It is absent from the P1 frames of the machine-gun (505, 530, 569),
  Laser elimination (510 to 605) and EMP runs (529 to 579).
- The Original's standard Missile record (`fun_proj_state.bin`, weapon byte 3) is present
  through tick 530 at `(4.906, -2.439, 0.03)` and absent from 531 (count 0). The object is
  first seen on the tick that record is removed, and stays at the same place.
- Its outline is vehicle-like and is not matched to any decoded sprite. The native viewer does
  not draw course records (`FunCourseObjectRegistry` is used only by the drive loop), but the
  object's absence from the other world-41 runs argues against a static course record.
  **No change was made.** Round 4 narrowed the candidates; identity is still open.

### Laser elimination: pre-hit framing offset, candidate cause (observed; fixed as QA-only in round 5)

- `mcr13-r83-original-target/qa-io/fun_duel_pose.bin` (64-byte rows, participant 1) places the
  Original target at `(5.482646, -1.539214)` at tick 499 with `z = 0.039792` and forward
  `(9.6e-5, 1.0)`. It then settles: `z` 0.023750 (510), 0.011667 (514), 0.004375 (516), 0
  (518); forward y 0.99907 (510) and 0.99727 (518), then 1.0 from 519.
- The native QA target is fixed at `z = 0` and forward `(0, 1)` in every traced kill frame
  (`kill-p1-subject` and `kill-tp-p1-subject`, ticks 406 to 503).
- The native subject camera is `pos - forward * camera_centre`, projected through the view
  matrix (`render::original_race_camera_anchor`), so z and forward do enter the framing. The
  pre-hit offset (native 406..410 = Original 510..514) lies in the settle window and is absent
  at 518 (`z = 0`), which is consistent with that cause.
- **Not verified:** no pixel test with the settled state. The `MCR_QA_FUN_TARGET_PHYSICS` run
  keeps `z = 0`, so it does not reproduce the settle. A cause-specific test needs the target's
  initial lift and the vehicle settle; none was implemented. The framing after the kill (ticks
  600 and 605) is still unexplained and unchanged.

### Damage shading and fireball core (not investigated in round 3)

The round-2 classification stands. The target paint remains the inferred variant 4 (D-45).

## Nitro and rear items (not measured)

- **Observed (Original only):** in the Nitro run `mcr13-nitro-m7-press-a`, the P0
  post-HUD view changes in 115,544 of 140,800 pixels at tick 520 against the control
  `mcr13-nitro-m7-control-b`, because the boosting car moves the camera. A P0 flame
  therefore cannot be isolated by differencing. The P1 view changes only in its
  flame area, bounding box `(395,1)-(640,170)` at tick 520 (2,131 px) and
  `(96,1)-(640,166)` at tick 560 (3,878 px).
- **Consequence:** the earlier statement that the presented Nitro flame is absent
  from the P0 view was based on the incomplete pre-HUD lower band. The P0 flame is
  unverified; the P1 flame is confirmed.
- **Not done:** no native Nitro frame was compared. The native Nitro fixture
  presses the key at ticks 400..410 and 420..430 with mask `0x400`, whereas the
  Original pressed `0x100` at ticks 500..506. The Original P0 model is 7 and the
  native fixture does not select it. Rear items were not attempted in rounds 1 or 2:
  the Original standard-mine run `mcr13-v1-mine-m4-a` is route-driven (its manifest lists
  the route steps) and no native fixture reproduces that route yet.

## Round 4: machine-gun input script (fixed) and the olive object (open)

### Machine gun ticks 530 and 569: the native QA input, not the projectile model (observed)

- **Original shots (`fun_proj_state.bin`, `mcr13-v4-mg-line-c`, KEY 500:560).** The shot count is
  one at every tick in 504 to 533 and 552 to 557. Spawns are at 504, 528 and 552 (24-tick
  cadence). At 530 the single live shot is at x 5.168. The two tracer draws at 530
  (`fun_line_pixels.bin` calls 2 and 3) are the P0 and P1 viewports of that one shot. The
  round-3 phrase "two live shots" is corrected.
- **Simulation (observed).** `fun_pair_compare.py` on the retained run (`--weapon 0 --rounds 10
  --fire-tick 504 --hold-until 560 --end-tick 570 --pose-at`) reproduces the projectile slots
  over ticks 480 to 560 with no count mismatch and a maximum field difference of 4.8e-9
  (tolerance 2e-5). P0 and P1 health, position and velocity rows match exactly.
- **Cause (observed).** `mcr-fun-frontend-smoke.py` wrote the Laser pull script (`400 410 64`,
  `480 490 64`) for every controlled run, including the machine gun. Held for 11 ticks, the
  trigger (`FunWeaponTrigger`, 24-update interval, counter reset on each fire) fired at 400 and
  480 only. The live log shows `fun_qa_fire tick=400 ammo=9` and `tick=480 ammo=8`, and the
  sidecars report `shots=0` at 424 to 427 and 448 to 449. The run still passed because its
  machine-gun cadence check was under `not controlled_participants`.
- **Fix.** `controlled_input_script()` holds 0x40 over native 400 to 456 for the controlled
  machine gun (Original 500 to 560 minus 104). `check_controlled_machinegun_fire()` requires
  fires at 400 (ammo 9), 424 (ammo 8) and 448 (ammo 7). The Laser and Missile scripts are
  unchanged. Native now fires at those ticks, and the hits at 406, 430 and 454 match the
  Original shot schedule under the 104 mapping. The sidecar at 426 reports `shots=1`.
- **Full-viewport counts (RGB565 mismatches; P1 total, P0 scene excluding HUD boxes).**

| Original | Native | P1 before | P1 after | P0 scene before | P0 scene after |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 505 | 401 | 0 | 0 | 0 | 0 |
| 530 | 426 | 45 | 0 | 45 | 0 |
| 569 | 465 | 177 | 0 | 170 | 0 |

  The P0 HUD-box count is unchanged at 2,136 (HUD boxes are excluded from the scene count). The
  round-2 tail and hit-schedule inferences are withdrawn: the residuals came from the input.
- **Regression.** `tests/test_fun_smoke_controlled_input.py` (CTest `fun-smoke-controlled-input`,
  headless, no asset) models the trigger rule over the script: the machine-gun script fires at
  400, 424 and 448, and the Laser script at 400 and 480. It also checks the fire-cadence assertion.
- **Tooling.** `src/app/native_original_drive_loop.cpp` prints `fun_qa_expired` lines under
  `MCR_QA_FUN_TELEMETRY` (QA only). The smoke harness writes each session log to
  `<capture>/<name>-track<k>-session.log`, because the temporary process log was discarded.

### Olive object (Missile run, ticks 531 to 569): not identified (observed; superseded in round 5)

- **Ruled out or not supported.**
  - Effect slot: the captured Missile-run `scene_effects` snapshots hold one record, the slot-13
    explosion (round 3 table).
  - Scene object added at impact: the `scene_frame` dumps at 531, 536, 545, 560 and 569 contain the
    same 18 object indices (0 to 17, four channels each). Nothing is added at 531.
  - Colour: the olive flat word (RGB565 0xc625, face colour (25,51,6) at light level 31) appears in
    objects 0 and 1 at 531 and 569, and in the machine-gun run's objects 0 and 1 at 505. Colour alone
    does not isolate the object.
- **Not established.**
  - P1 frame differencing: the Missile and machine-gun P1 frames at 569 (`frames/`) differ in
    9,787 pixels across the viewport, so the "absent from the machine-gun P1 frames" statement has
    no same-camera basis.
  - Timing: the retained Missile-run P1 frames start at 531, so "first seen at removal" reflects the
    capture schedule.
- **Next step.** Capture the Missile run with P1 frames at 528 to 531 and scene and effect dumps at
  the same ticks. Compare the object list and the effect pool across 531. Only then assign the
  object to a course object, pickup, debris or effect, and implement it. No native change was made.

### Laser elimination post-kill framing

Not attempted in round 4.

### Verification (round 4)

`ctest --preset dev`: 135 tests, all passed except one asset-gated skip (`native-race-projection-local-capture`, fixture absent). `ctest --preset core`: 128 run, all passed, with the same skip and the disabled `msd-local-asset`. `check_docs.py` and `mcr_preservation_audit.py --check` pass. The generated audit changes are limited to the `FUN_004377a0` limitations text.

## Round 5: reference build, olive object, Laser framing and post-kill camera

This round supersedes the olive-object and Laser statements of rounds 3 and 4 and corrects the round-2 Missile and Laser reference numbers below.

### References and shim build (observed)

- The QA shim DLL changes the Original frames. The retained references were captured with older shim builds: `mcr13-v-missile-dump-a` (shim `e5079486...`) and `mcr13-r83-original-target` (shim `a5eccd01...`). The current captures use shim `84219285...`, executable `75df2508...` and `datfile.dat` `0ee5d9ef...` (the smoke test passed first, evidence `analysis/raw/runtime-traces/mcr03/followup/20261211T171030Z-2230711`):
  - `mcr13-r5-missile-olive-a`: the standard Missile command with `FUN_CAPTURE` at 512, 520, 526, 528, 529, 530, 531 and 532 (route and keys unchanged; P1 frames 512 to 532 and 569).
  - `mcr13-r5-missile-olive-ctrl`: the retained flags exactly (`--special-trace`, captures 531 to 560), current shim.
  - `mcr13-r5-laser-original-a`: the `mcr13-r83-original-target` command re-run (gated start, `FUN_PREPARE_CAR=1`, captures 510 to 605).
- Same flags, different frames: the retained and current Missile P1 frames differ in 275 pixels at 531, 532 and 569, all in the olive box. The retained and current Laser P1 frames differ in 275 pixels at every captured tick (box x 383..410, y 90..104). The Laser `fun_duel_pose.bin` files are byte-identical.

### Olive object: not reproduced (observed; withdrawn, no native change)

- The olive colours `(74,89,33)` and `(33,40,16)` occupy 153 pixels in the P1 box (x 405..431, y 1..13) at 531 in the retained run. The current captures contain none there: `mcr13-r5-missile-olive-a` at 512 to 532 and 569, and `mcr13-r5-missile-olive-ctrl` at 531 to 569.
- Scene object tables match between the runs except for heap addresses (for example `0x02e7b020` against `0x02dcb020`), and the frame blobs of scene objects 2 and 3 differ at 531 and 532. The retained run's object therefore depends on the older shim's memory layout and is not reproduced by the current harness. Its identity is not established, and no native object is added.
- Native P1 Missile subject view against the current Original (`fun_fullframe_compare.py`, pairs 531:427, 532:428, 569:465): P1 0 / 151 / 254 mismatches (round-2 retained reference: 275 / 426 / 529). P0 scene: 0 / 151 / 254, unchanged.

### Laser pre-hit framing: target fall (observed; QA-only fix)

- The Original P1 is prepared at tick 499 with z = 0.04 m (`FUN_PREPARE_POSE` z 40000 micro-units, `FUN_PREPARE_CAR=1`). Rows 499 to 517 of `fun_duel_pose.bin` (n = t - 498) fit `z(n) = 0.04 - (0.04/192) n(n+1)/2` to float precision (n = 1: 0.0397917; n = 19: 0.0004167). Row 518 (the laser hit, health 60 to 20) has z = 0. Forward y falls from 1.0 to 0.997218 by 518 and returns to 1.0 at 519. The post-hit rise (0.00109 at 519) and the touchdown clamp at 518 are not explained.
- Native QA-only change (default off): `MCR_QA_FUN_TARGET_DROP=1`, which requires `MCR_QA_FUN_TARGET_PHYSICS=1`. It calls `FunQaStationaryParticipants::prepare_original_drop_height(0.04)` at native tick 396 (`src/app/native_original_drive_loop.cpp`), and the target then runs the production vehicle physics. The native target's z, forward y and hit match Original rows 499 to 524 with the offset native N = Original N + 104 (max |dz| 3.1e-10 over native 394 to 420; `target=` sidecar lines against `fun_duel_pose.bin`).
- Regression: the new block in `tests/fun/fun_qa_stationary_participant_test.cpp` (CTest `fun-qa-stationary-participant`) checks z(1..19) on a flat world against the formula to 1e-6. Touchdown is not asserted: the flat world does not clamp at n = 20 (z = -0.00375), so the course run's z = 0 at the hit is not isolated.

### Laser post-kill camera (observed; QA-only fix)

- In Original P1 frames 600 and 605 the view stays centred on the destroyed target's last position, and the explosion sits where the target stood. The native `camera_subject_origins` returned no subject for an inactive target, so the native P1 view fell back to the local car and centred on P0.
- Native QA-only change (default off, `MCR_QA_FUN_CAMERA_SUBJECT`): a destroyed target keeps its last state as the subject (`src/app/native_race_viewer.cpp`). The Missile P1 subject view is unchanged (0 / 151 / 254). The camera rule is observed in two frames; the x86 path that selects the camera after death was not traced.

### Laser counts (RGB565 mismatches; event-paired native ticks; before = HEAD behaviour, after = QA drop and subject camera)

| Original (native) | P1 before | P1 after | P0 scene before | P0 scene after |
| ---: | ---: | ---: | ---: | ---: |
| 510 (406) | 120,772 | 0 | 1,526 | 0 |
| 514 (410) | 112,748 | 0 | 1,300 | 0 |
| 518 (414) | 96,421 | 151 | 1,102 | 151 |
| 590 (488) | 603 | 603 | 603 | 603 |
| 595 (493) | 600 | 600 | 600 | 600 |
| 600 (498) | 125,605 | 293 | 2,627 | 2,627 |
| 605 (503) | 125,371 | 290 | 2,624 | 2,624 |

- The best P1 shifts before the change were (0,-6), (0,-3) and (0,1) at 510, 514 and 518; after the change every P1 tick is at (0,0), except 600 and 605 at (4,0) before the change.
- At 600 and 605 every P0 residual pixel lies in rows 0 to 39 at x 242 to 511, which is the "Attack Bonus!" banner. It is HUD text outside the three HUD boxes, not a scene difference, so the P0 scene is otherwise exact there.

### Missile (new reference; native code unchanged)

| Original (native) | 531 (427) | 532 (428) | 569 (465) |
| --- | ---: | ---: | ---: |
| P1 before (retained reference, round 2) | 275 | 426 | 529 |
| P1 after (current reference) | 0 | 151 | 254 |
| P0 scene (current reference) | 0 | 151 | 254 |

### Target shading and fireball core (open)

- Residual pixels on the target fall into two classes (RGB565, Original against native). Body pixels are one palette step darker in the Original, for example (9,20,10) against (11,25,12) and (13,29,14) against (11,25,12), with the largest green difference of 22 at 569. Some pixels are Original white (31,62,31) where native shows red (28,0,0), most clearly at 569 and 590.
- The residual depends on health. Laser P1 at 510 and 514 (health 60) is exact; the residual starts after the first hit (health 20): Laser 518, 590, 595 and 600, and Missile 532 and 569.
- Not established: which Original routine or variable produces the darker and whiter values (candidates: the low-health latch `+0xa14` at health below 30, or the fireball mesh faces). No native change was made. The next step is a call-through probe of the P1 vehicle draws at health 20, similar to the round-2 probes.

### Verification (round 5)

- Smoke test: `analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt` passed (headless, environment unset as required).
- `ctest --preset dev`: 135 of 135 passed; the one skip is `native-race-projection-local-capture` (asset absent).
- `ctest --preset core`: 129 run, all passed; `msd-local-asset` disabled and the same skip.

### Round 5 reproduction

```sh
# Current Original references (one run at a time, headless)
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r5-missile-olive-a --drivers 2 --buy weapon:3 --model 0 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 560 --timeout 480 --shim SCENE_DUMP=1 --shim FUN_CAPTURE=512 --shim FUN_CAPTURE=520 --shim FUN_CAPTURE=526 --shim FUN_CAPTURE=528 --shim FUN_CAPTURE=529 --shim FUN_CAPTURE=530 --shim FUN_CAPTURE=531 --shim FUN_CAPTURE=532 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r5-laser-original-a --drivers 2 --buy weapon:1 --model 0 --world 41 --p0-key 500:506:0x40 --p0-key 578:584:0x40 --pose-um 5482646,-1539214,40000,1570796,0,1000000 --pose-tick 499 --end-tick 680 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim FUN_PREPARE_CAR=1 --shim FUN_PREPARE_FRONT_TICK=576 --shim FUN_PREPARE_FRONT_CAR=0 --shim FUN_PREPARE_FRONT_ID=4 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=514 --shim FUN_CAPTURE=518 --shim FUN_CAPTURE=590 --shim FUN_CAPTURE=595 --shim FUN_CAPTURE=600 --shim FUN_CAPTURE=605 --keep-frames --iso /mnt/asphalt
# Native Laser (P1 subject view; drop the MCR_QA_FUN_TARGET_DROP and MCR_QA_FUN_CAMERA_SUBJECT terms for the before run; P0 runs omit MCR_QA_FUN_CAMERA_SUBJECT)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_CAMERA_SUBJECT=1 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_TARGET_DROP=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=406,410,414,488,493,498,503 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r5-kill-p1-camera --timeout 180
python3 analysis/qa_harness/fun_fullframe_compare.py --original analysis/raw/qa-harness/mcr13-r5-laser-original-a/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-r5-kill-p0-after --native-p1 analysis/raw/qa-harness/mcr13-r5-kill-p1-camera \
  --pairs 510:406,514:410,518:414,590:488,595:493,600:498,605:503 --prefix kill- --out-dir analysis/raw/pr-evidence/mcr13-fullframe-r5-camera
# Missile P1 subject regression (native 427..465; standard Missile flags, not the EMP ones)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_CAMERA_SUBJECT=1 MCR_QA_FUN_MISSILE_MATCH=1 MCR_QA_FUN_EMP_IMPACT=1 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=427,428,429,430,432,434,441,456,465 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --missile-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r5-missile-p1-regress --timeout 180
python3 analysis/qa_harness/fun_fullframe_compare.py --original analysis/raw/qa-harness/mcr13-r5-missile-olive-a/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-fullframe-missile-p0 --native-p1 analysis/raw/qa-harness/mcr13-r5-missile-p1-regress \
  --pairs 531:427,532:428,569:465 --prefix r5-missile- --out-dir analysis/raw/pr-evidence/mcr13-fullframe-r5-regress
```

## Limits

- Round 5: one encounter per fixture (world 41, model 0 owners, paint variant 4 as in D-45). The machine-gun reference was not re-captured with the current shim, so its round-4 numbers stay on the older build. The Laser fall is matched for one prepared height only; the touchdown clamp and the post-hit rise are not explained. The post-death camera rule is observed in two frames only.
- Round 1: one prepared, initially stationary two-car EMP encounter at seven ticks.
  Round 2: one encounter each for machine gun, standard Missile and Laser, on world 41
  with model 0 owners and the QA-only target paint and pose described above. No other
  course, model or moving-target case was measured.
- The P0 comparison uses post-HUD Original frames; scene pixels under the HUD boxes
  are not verified.
- The P1 diagnostic is QA-only and default off. It is not a claim about the default
  game's camera.
- The camera rule and the 230-row anchor are observed in this encounter, and
  the split-rectangle selection is not verified against x86.
- Pickup and course-object placement was not separately checked; no residual
  appears in either viewport at the sampled ticks.

## Reproduction

```sh
# Original (retained): see the r161 command in MCR-13-MISSILE-VISUAL.md.
# Native default pre-HUD (retained as r187):
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_EMP_MISSILE_MATCH=1 MCR_QA_FUN_EMP_IMPACT=1 \
  MCR_QA_FUN_EMP_SAME_MODEL=1 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_CAPTURE_STATE=1 \
  MCR_QA_EVIDENCE_TICKS=424,425,426,430,434,441,456,475 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --missile-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r187-emp-wheel-byte --timeout 180
# Native P1 subject-view diagnostic:
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_CAMERA_SUBJECT=1 MCR_QA_FUN_EMP_MISSILE_MATCH=1 \
  MCR_QA_FUN_EMP_IMPACT=1 MCR_QA_FUN_EMP_SAME_MODEL=1 MCR_QA_FUN_TARGET_PHYSICS=1 \
  MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=424,425,426,430,434,441,456,475 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --missile-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-fullframe-p1-subject --timeout 180
# Compare both viewports, write PNGs and check (asset-gated CTest: fun-fullframe-emp-missile-local-capture):
python3 analysis/qa_harness/fun_fullframe_compare.py --check
```

## Round 2 reproduction

All native runs are headless (`xvfb-run -a`); the Original runs are retained and were not
re-launched. The P1 subject view adds `MCR_QA_FUN_CAMERA_SUBJECT=1`.

```sh
# Machine gun (P0 pre-HUD; ticks 401, 426, 465 = Original 505, 530, 569 minus 104)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_MG_POSE=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=401,426,465 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --machinegun-fixture \
  --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-fullframe-mg-p0 --timeout 180
# Machine gun P1: the same command with MCR_QA_FUN_CAMERA_SUBJECT=1, output mcr13-fullframe-mg-p1-subject
# Standard Missile (ticks 427..465, Original 531..569 minus 104)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_MISSILE_MATCH=1 MCR_QA_FUN_EMP_IMPACT=1 MCR_QA_FUN_TARGET_PHYSICS=1 \
  MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=427,428,429,430,432,434,441,456,465 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --missile-fixture \
  --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-fullframe-missile-p0 --timeout 180
# Laser elimination (ticks 406, 410, 414, 488, 493, 498, 503)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_FUN_CAPTURE_STATE=1 \
  MCR_QA_EVIDENCE_TICKS=406,410,414,488,493,498,503 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture \
  --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-fullframe-kill-p0 --timeout 180
# Compare (Original directories are the retained qa-io folders)
python3 analysis/qa_harness/fun_fullframe_compare.py \
  --original analysis/raw/qa-harness/mcr13-v4-mg-line-c/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-fullframe-mg-p0 \
  --native-p1 analysis/raw/qa-harness/mcr13-fullframe-mg-p1-subject \
  --pairs 505:401,530:426,569:465 --prefix mg-
python3 analysis/qa_harness/fun_fullframe_compare.py \
  --original analysis/raw/qa-harness/mcr13-v-missile-dump-a/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-fullframe-missile-p0 \
  --native-p1 analysis/raw/qa-harness/mcr13-fullframe-missile-p1-subject \
  --pairs 531:427,532:428,533:429,534:430,536:432,538:434,545:441,560:456,569:465 --prefix missile-
python3 analysis/qa_harness/fun_fullframe_compare.py \
  --original analysis/raw/qa-harness/mcr13-r83-original-target/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-fullframe-kill-p0 \
  --native-p1 analysis/raw/qa-harness/mcr13-fullframe-kill-p1-subject \
  --pairs 510:406,514:410,518:414,590:488,595:493,600:498,605:503 --prefix kill-
# Machine-gun line verifier on the Original dumps (zero mismatches expected)
./build/dev/mcr_fun_line_pixels_verify analysis/raw/qa-harness/mcr13-v4-mg-line-c/qa-io/fun_line_pixels.bin \
  analysis/raw/qa-harness/mcr13-v4-mg-line-c/qa-io/fun_line_dda.bin
```

## Round 4 reproduction

```sh
# Native machine-gun fixture after the input fix (P0; then the same with MCR_QA_FUN_CAMERA_SUBJECT=1 for P1)
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_MG_POSE=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=401,426,465 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --machinegun-fixture \
  --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r4-mg-fix-p0 --timeout 180
python3 analysis/qa_harness/fun_fullframe_compare.py --original analysis/raw/qa-harness/mcr13-v4-mg-line-c/qa-io \
  --native-p0 analysis/raw/qa-harness/mcr13-r4-mg-fix-p0 --native-p1 analysis/raw/qa-harness/mcr13-r4-mg-fix-p1-subject \
  --pairs 505:401,530:426,569:465 --prefix mg- --out-dir analysis/raw/pr-evidence/mcr13-fullframe-r4
# Simulation replay of the retained Original run (scratch binary, outside the repository)
c++ -std=c++20 -O1 -Iinclude -o "$SCRATCH/fun_pair_replay" analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
python3 -I analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-v4-mg-line-c \
  --native-bin "$SCRATCH/fun_pair_replay" --model0 0 --model1 0 --weapon 0 --rounds 10 --fire-tick 504 \
  --hold-until 560 --end-tick 570 --pose-at
```
