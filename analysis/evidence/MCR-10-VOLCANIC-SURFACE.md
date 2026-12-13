---
title: "MCR-10 Volcanic Theme-9 Off-Road Surface Evidence"
summary: "Independent verification of the course-27 volcanic conclusion: the original does set +0x7c8 (surface index) to 1 on the flagged face, and the missing native behavior was the theme-9 off-road block at 0x408883..0x40897c (velocity-derived timer, -2 health, lava vertical velocity, steering kick); x86 addresses, a tick table, formula checks, the course-27 compare match and the course-8/23 off-road regression are recorded, including the correction of the surface_layer/surface_index premise."
category: evidence
status: current
tags:
  - mcr-10
  - volcanic
  - course-27
  - off-road
  - vehicle-physics
  - theme-9
---

# MCR-10 volcanic theme-9 off-road surface evidence

- Investigation date: 2026-11-20.
- Canonical executable: `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (image base
  `0x00400000`, RVA = VA − `0x00400000`); Ghidra 12.2 via REA.
- Canonical DAT: `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Fixture: [c27_volcanic_ground.json](../qa_harness/scenarios/c27_volcanic_ground.json),
  course 27, model 2, variant 8, 1,184 ticks, 24 captured frames. Retained
  original telemetry: `analysis/raw/qa-harness/c27-volcanic-ground/original/`
  (ignored local path).
- Evidence discipline: **observed** (x86 bytes/disassembly, binary constants,
  telemetry, rendered pixels), **inferred**, or **unverified** per claim.

## 1. Observed x86 rule

`+0x7c8` is the surface index and is written in only three places in the image
(masked byte searches `89 ?? C8 07 00 00` / `C7 86 C8 07 00 00 ?? ?? ?? ??`):
the reset in `FUN_00407ce0` (`0x40801a`, store 0) and the two tail stores in
`FUN_0040a0a0` (`0x40a658`, store 1; `0x40a666`, store 0). There is no other
producer, so the per-tick value is decided by `FUN_0040a0a0` (the ground/contact
query called at `0x42032f` from `FUN_004201b0`).

### 1.1 Surface index from the selected face

| Address | Instruction | Effect |
| --- | --- | --- |
| `0x40a212` | `MOV EBX,0x1` | `BL = 1` for the later mask test |
| `0x40a20c` | `MOV [ESI+0xb64],ECX` | ground-candidate index (`ground_face_idx`) |
| `0x40a21d..0x40a223` | `MOV DL,[EDX+0xd]`; `MOV [ESI+0xa15],DL` | face flags byte → `+0xa15` |
| `0x40a229..0x40a230` | `MOVSX EDX,word [EDX+0xe]`; `MOV [ESI+0xb60],EDX` | face id word → `+0xb60` |
| `0x40a236..0x40a23d` | `MOVSX EDX,byte [EDX+0xc]`; `MOV [ESI+0x7b8],EDX` | face layer → `+0x7b8` |
| `0x40a380` | `JMP 0x40a63e` | face-found tail keeps `+0xa15` |
| `0x40a64a` | `TEST byte [ESI+0xa15],BL` | tests bit 0 (`BL = 1`) |
| `0x40a658` | `MOV [ESI+0x7c8],EBX` | surface index 1 when flag bit 0 set |
| `0x40a666` | `MOV [ESI+0x7c8],0` | surface index 0 |
| `0x40a5c3..0x40a637` | heightfield fallback | clears `+0xa15` (`0x40a637`), then stores 0 |

**Observed:** `+0x7c8 = (face[+0x0d] & 1)`, i.e. the original selects surface
index 1 on exactly the same flagged faces as the native
(`src/simulation/original_physics.cpp`, `state.surface_index = (state.face_flags & 1U) ? 1 : 0`).
`+0x7b8` (layer, `face[+0x0c]`) and `+0xb60` (face id, `face[+0x0e]`) are
separate fields.

Citation note: an earlier working-tree comment cited `FUN_0040a0a0
`0x40a5f0..0x40a60e` for this decision. Those addresses are the heightfield
fallback's ground-height store (`+0x7b0/+0x7b4`); the surface-index decision is
at `0x40a64a..0x40a666` as tabulated above. The source comment and the goal
report now use the corrected addresses. The conclusion is unchanged.

### 1.2 Theme-9 off-road block (`FUN_00408590`, `0x408883..0x40897c`)

`EBX` is zero for the whole movement routine (`XOR EBX,EBX` at `0x4085a2`), so
the first compare is against 0. The block runs after the grip branch and
before the neutral-steer snap.

| Address | Instruction | Effect |
| --- | --- | --- |
| `0x408883/0x408889` | `CMP [ESI+0x7c8],EBX`; `JZ 0x408982` | skip unless off-road (`+0x7c8 != 0`) |
| `0x40888f/0x408896` | `CMP [ESI+0xa10],0x9`; `JNZ 0x408982` | skip unless course theme 9 |
| `0x40889c/0x4088a2` | `CMP [ESI+0x890],EBX`; `JG 0x40896a` | if timer > 0, apply-only |
| `0x4088a8/0x4088ae` | `CMP byte [ESI+0x7a5],BL`; `JZ 0x40896a` | trigger only while grounded (`+0x7a5 != 0`) |
| `0x4088b4..0x4088c6` | `FLD qword [ESI+0x738]`; `FADD qword [ESI+0x740]`; `FMUL qword [0x45c3b0]`; `CALL 0x451f30` | `__ftol((vx + vy) * 65536.0)` |
| `0x4088d3` | `AND EDI,0xff` | `u = low byte` |
| `0x4088d9..0x4088f2` | `LEA EAX,[EDI+0x40]`; `IMUL ECX,EAX` (`ECX=[ESI+0x8b8]`); signed `/800` magic `0x51eb851f`, `SAR 8` | `+0x890 = (120 * (u + 0x40)) / 800` |
| `0x4088f8..0x408901` | `PUSH [ESI+0xaa4]`; `PUSH 2`; `CALL 0x40ef00` | damage 2 (see 1.3) |
| `0x408906..0x40893f` | `LEA EAX,[EDI+0x100]`; `FILD`; `FMUL [0x45c428]`; `FDIV [0x45c480]`; `FMUL float(speed +0x730)`; `FDIV [0x45c47c]`; `FSTP [ESP]` | argument `((u + 0x100) * 0.88 / 800) * speed / 3` |
| `0x408942` | `CALL 0x40d190` | overwrite `+0x748` (see 1.3) |
| `0x408947..0x408964` | `ADD EDI,-0x80`; `FILD`; `FDIV [0x45c478]`; `FSTP [ESI+0x88c]` | kick `(int32)(u - 0x80) / 2000.0` |
| `0x40896a` | `DEC [ESI+0x890]` | timer decrement every gated tick |
| `0x408970..0x40897c` | `FLD [ESI+0x88c]`; `FADD [ESI+0x894]`; `FSTP [ESI+0x894]` | smoothed steering `+=` kick |

Constants read from the pinned image (Little-endian bytes, VA → file offset
via the section table):

| VA | Type | Value |
| --- | --- | --- |
| `0x45c3b0` | double | `65536.0` |
| `0x45c428` | float | `0.8799999952316284` (`0x3f6147ae`) |
| `0x45c480` | float | `800.0` (`0x44480000`) |
| `0x45c47c` | float | `3.0` (`0x40400000`) |
| `0x45c478` | float | `2000.0` (`0x44fa0000`) |

`[ESI+0x8b8]` is the 120 Hz integration divisor (`kOriginalIntegrationDivisor =
120`), and `0x451f30` is the Visual Studio `__ftol` (`fistp` with truncation,
returns the low 32 bits in `EAX`).

`FUN_0040d190` (`0x40d190`) is a vertical-velocity writer: it computes
`(float)((fwd_y * vel_y + fwd_x * vel_x))` from `+0x758/+0x740/+0x750/+0x738`,
multiplies it by `(float)sin(+0x780)` (`FUN_00452750` → `FSIN`), adds the
single float argument, and stores the result as a double to `+0x748`.

`FUN_0040ef00(2, +0xaa4)` (pseudocode at `0x40ef00`): the `15 < amount < 1000`
sound branch is skipped for `amount = 2`; it then stores `+0x908 -= 2`
(health), `+0xb90 = 2`, `+0xa0c = +0xaa4`, `+0xb0c = 120/3 = 40`, calls
`FUN_0040c840` (health check) and writes the `+0x9ec` destruction latch.

### 1.3 Tick order

`FUN_004201b0` calls, in order: `FUN_0040d2b0` (`0x4201fd`, input latch),
`FUN_00408470` (`0x42027d`), `FUN_0040d9b0` (`0x4202bd`), `FUN_004083f0`
(`0x42030d`, which calls `FUN_00408590` at `0x40852d`), `FUN_0044c4c0`
(`0x42031d`), `FUN_0040a0a0` (`0x42032f`, ground update), `FUN_00409650`
(`0x420344`, barrier). The theme-9 block therefore reads `+0x7c8`, `+0x7a5`
and `+0x7b8` from the previous tick's ground query, while the sampled state
shows the just-updated face. The native sets `surface_index` at the top of the
step from the previous step's `face_flags` and queries the ground later in the
same step, which is behavior-equivalent for the movement block.

## 2. Tick evidence

Original telemetry columns: `surface_index` (`+0x7c8`), `surface_layer`
(`+0x7b8`). The native diagnostic CSV exposes `surface_index` and `layer` but
not `oil_spin_timer` or `steer_smoothed`; the native `layer` column is
`state.current_layer`, which is the face layer (`+0x7b8`). Native tick =
original tick + 1. Values are from
`analysis/raw/qa-harness/c27-volcanic-ground/original/telemetry.csv` and
`.../compare-verify/native/native_diagnostic.csv`.

| Orig tick | Orig `surface_index` | Orig `surface_layer` | Nat tick | Nat `surface_index` | Nat `layer` | Health orig/nat | Orig oil timer | Orig `steer_smoothed` | `pos_z` orig/nat | `vel_z` orig/nat |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 626 | 0 | 0 | 627 | 0 | 0 | 80/80 | 0 | 1.000000 | 0/0 | 0/0 |
| 628 | 1 | 0 | 629 | 0 | 0 | 80/80 | 0 | 1.000000 | 0/0 | 0/0 |
| 629 | 1 | 0 | 630 | 1 | 0 | 78/78 | 18 | 0.968000 | 0.0008000/0.0008000 | 0.0960016/0.0960016 |
| 630 | 1 | 0 | 631 | 1 | 0 | 78/78 | 17 | 0.936000 | 0.0013917/0.0013917 | 0.0710016/0.0710016 |
| 636 | 1 | 0 | 637 | 1 | 0 | 78/78 | 11 | 0.744000 | 0.0005668/0.0005668 | −0.0789984/−0.0789984 |
| 637 | 1 | 0 | 638 | 1 | 0 | 78/78 | 10 | 0.712000 | 0/0 | 0.0324128/0.0324128 |
| 642 | 1 | 0 | 643 | 1 | 0 | 78/78 | 5 | 0.968000 | 0/0 | 0/0 |
| 647 | 1 | 0 | 648 | 1 | 0 | 78/78 | 0 | 0.808000 | 0/0 | 0/0 |
| 648 | 1 | 0 | 649 | 1 | 0 | 76/76 | 11 | 0.946000 | 0.0006731/0.0006731 | 0.0807754/0.0807754 |
| 659 | 1 | 0 | 660 | 1 | 0 | 76/76 | 0 | 0.352000 | 0/0 | 0/0 |
| 660 | 1 | 0 | 661 | 1 | 0 | 74/74 | 20 | 0.975000 | 0.0008474/0.0008474 | 0.1016856/0.1016860 |
| 1183 | 0 | 0 | 1184 | 0 | 0 | 48/48 | 22 | 0.000000 | 0/0 | 0/0 |

Observed across the full run: health matches at all 1,184 aligned ticks
(0 mismatches), and `surface_layer` matches native `layer` at all 1,184 ticks.
The recorded `surface_index` transitions differ only at the two edges
(original 0→1 at 628, 1→0 at 1055; native 0→1 at 630, 1→0 at 1057) because the
native publishes the field one tick later; comparing original tick `t` with
native tick `t+2` gives 0 mismatches. This is a diagnostic-state phase offset,
not a movement difference: the block consumes the previous ground query in
both engines.

The timer continues to decrement and the kick continues to be added while the
car is airborne (on-ground flag bit clear at rows 629–636 and 638) and after
the landing, because only the trigger is gated on `+0x7a5`; the patch
reproduces that.

## 3. Formula checks

`u = int32((planar_vx + planar_vy) * 65536.0) & 0xff`, using the previous
tick's `planar_vx/planar_vy` (the values `+0x738/+0x740` hold at the block):

| Trigger tick | `vx + vy` at `t−1` | Product | `u` | Timer stored → observed | Kick | `steer` before → after | Health |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 629 | −1.186533763 | −77760.677 | 64 | 19 → 18 | −0.032 | 1.000 → 0.968 | 80 → 78 |
| 648 | −1.132520487 | −74220.863 | 20 | 12 → 11 | −0.054 | 1.000 → 0.946 | 78 → 76 |
| 660 | −1.092569745 | −71602.651 | 78 | 21 → 20 | −0.025 | 1.000 → 0.975 | 76 → 74 |

All **16** health drops in the capture follow the same rule: the observed
timer equals `(120 * (u + 0x40)) / 800 − 1` (the trigger-tick `DEC`) and the
health delta is exactly 2. Within each trigger window the original
`steer_smoothed` changes by exactly the predicted kick on every non-latch tick
(e.g. −0.035 for 17 ticks at 681–697, +0.0165 for 29 ticks at 699–730).

Lava vertical velocity at the same triggers:

| Tick | `u` | Speed `+0x730` | Argument `((u+256)*0.88/800)*speed/3` | Same-tick gravity `5.0*0.6/120` | Predicted `vel_z` | Recorded `vel_z` |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 629 | 64 | 1.0312634 | 0.1210016 | −0.0250000 | 0.0960016 | 0.0960016 |
| 648 | 20 | 1.0452111 | 0.1057754 | −0.0250000 | 0.0807754 | 0.0807754 |
| 660 | 78 | 1.0344496 | 0.1266856 | −0.0250000 | 0.1016856 | 0.1016856 |

The recorded `vel_z` is the block's `FUN_0040d190` result **minus** the same
tick's gravity step (`0x408dbb..0x408e1d`), and `pos_z` advances by
`vel_z/120`. All 16 triggers occur with the previous tick's `pitch = 0.0`, so
the `dot(forward, planar_vel) * sin(pitch)` term is instruction-verified but
not exercised by this capture.

## 4. Compare results

Command (rerun independently for this note; the fixture is the retained
original capture, native binary built from the current working tree):

```sh
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c27-volcanic-ground/original \
  --out-dir analysis/raw/qa-harness/c27-volcanic-ground/compare-verify
```

| Channel | Peak absolute delta | Tick |
| --- | ---: | ---: |
| raw position | `6.899e-6` | 1149 |
| spawn-relative position | `1.114e-5` | 1149 |
| speed | `5.092e-6` | 429 |
| yaw | `9.926e-6` | 817 |
| `pos_z` | `5.529e-9` | 918 |
| `vel_z` | `4.340e-7` | 1032 |

Aligned ticks `1184` (original `1184`, native `1184`),
`first_raw_divergence = null`, `first_relative_divergence = null`; report
section "Raw world pose: MATCH within tolerances" and "Spawn-relative
kinematics: MATCH". The former tick-637 `raw_yaw_rad` divergence
(`0.022286 > 0.02`) reported in `GOAL.md` is absent. The 24 comparison frames
also match: mean RGB MAE `0.1436`, max `0.2131` at tick 0 (first frame), and
`0.14` at the tick-630 frame (the orchestrator's pre-fix report lists `14.69`
for that frame; the pre-fix run was not independently repeated here).

The pre-fix tick-637 numbers are quoted from `GOAL.md` §2; they were not
reproduced here because reverting the working tree was out of scope. The
current result is a full-length match.

## 5. Off-road regression checks

Courses 8 and 23 (verified class-1 off-road captures) were re-compared with
the current tree. Both `diff_report.md` files report "Raw world pose: MATCH"
and "Spawn-relative kinematics: MATCH" with no first divergence.

| Fixture | Ticks | Raw pos | Speed | Yaw | `pos_z` |
| --- | ---: | ---: | ---: | ---: | ---: |
| `offroad-c8` | 720 | `7.070e-6` | `5.061e-6` | `5.028e-5` | 0 |
| `offroad-c23` | 720 | `6.878e-6` | `5.208e-6` | `9.034e-6` | 0 |

These peaks are identical to the retained `compare-battery` reports, so the
theme-9 block (gated on `surface_index != 0 && theme == 9`) changes nothing on
the verified class-1 courses. The stale root-level `offroad-c8/diff_report.json`
from 2026-11-18 (raw pos `0.875`, first divergence at tick 237) predates the
verified baseline and was not used as the reference.

The second theme-9 course with a retained original capture, course 30
(`c30-lava-trap`, 1,599 ticks, theme 9 confirmed from DAT `metadata_words[40]`),
also re-compared after the fix: no first divergence, peak raw pose
`5.015e-5`, speed `5.047e-6`, yaw `8.657e-6`, `pos_z` `5.735e-7`, `vel_z`
`6.467e-7` (output `analysis/raw/qa-harness/c30-lava-trap/compare-volcanic`).
Its route does not enter the flagged off-road window, so the block is not
exercised there; it confirms that adding the rule did not perturb a second
theme-9 capture.

## 6. Focused test

`ctest --preset dev -R '^original-physics$' --output-on-failure`:

```text
1/1 Test #5: original-physics ... Passed 0.11 sec
100% tests passed out of 1
```

The added case in `tests/simulation/original_physics_test.cpp` uses the theme-9 fixture
world (`CourseCollisionWorld::from_triangles(..., 9U)`), drives `vel_x + vel_y =
1.25` so `u = 0`, and asserts `surface_index == 1`, health `80 → 78`,
`oil_spin_timer == 8`, `oil_spin_dir == -0.064`, `vel_z > 0` and
`pos_z` increasing; a theme-0 control asserts no health/timer/kick/hop.

## 7. Classification

**Observed**

- `+0x7c8 = (face[+0x0d] & 1)` and the original selects surface index 1 on the
  course-27 flagged face (x86 plus original telemetry rows 628–1054).
- The theme-9 block conditions, timer, damage, lava argument and steering kick
  at the addresses and constants in section 1.
- `+0x88c` is shared by `FUN_0040efd0` (`0x40eff8/0x40f032/0x40f044`, ±1.0) and
  the theme-9 block, so the renamed `oil_spin_dir` is the same original field
  as the type-5 spin direction.
- Course-27 full-run compare and frame match; course-8/23 off-road match;
  focused test pass.

**Inferred**

- That the 1,184-tick course-27 capture's match is caused by this block rather
  than by another simultaneous change: the `src/`+`include/` diff contains only
  this block plus the field rename, and the health, timer, kick and hop each
  match the recovered arithmetic, but no pre-fix binary was rebuilt for an A/B
  test.
- That `FUN_0040c840`/`+0x9ec` would destroy the car if the lava damage drove
  health below zero; not triggered in this capture (final health 48).

**Unverified**

- Any theme-9 course other than course 27, any model/variant other than
  model 2 / variant 8, and any tick beyond 1,184.
- The `dot(forward, planar_vel) * sin(pitch)` term at a trigger with nonzero
  pitch (all 16 captured triggers had pitch 0).
- The `+0xb0c` (40), `+0xb90` (2), `+0xa0c` and `+0x9ec` bookkeeping/HUD fields
  written by `FUN_0040ef00`; only health is modeled. If a future capture shows
  a HUD/destruction change from the lava damage, that block is the gap.

## 8. Correction of the GOAL premise

`GOAL.md` fixture 1 states "native applies off-road dynamics to volcanic ground
that the original treats as normal surface" and tabulates original
`surface_layer` `0` against native `surface_index` `1` at ticks 626/629/637.
That reading compares two different original fields:

- the original **does** set `surface_index` (`+0x7c8`) to 1 on the flagged
  volcanic face from tick 628 to 1054 (original `telemetry.csv` column
  `surface_index`);
- `surface_layer` (`+0x7b8`, the face layer) stays 0 on that face and matches
  the native `layer` at all 1,184 ticks;
- the compare JSON field named `orig_surface` is `o.surface_layer`
  (`+0x7b8`) — see `analysis/qa_harness/comparator.py` line 386 — not
  `o.surface_index` (`+0x7c8`). The report's "orig layer" is `o.current_layer`
  (`+0xb60`, face id), not `+0x7b8`, and the native `face_id` column is
  `+0xb60` while `ground_face_idx` is `+0xb64`; those two diagnostic channels
  are therefore mislabeled relative to each other (they differ at 966 of 1,184
  ticks, unrelated to the compared world state).

The real missing behavior is the theme-9 effect: the original applies a
velocity-derived steering kick, a −2 health hit, and a lava vertical impulse
that the native never applied, which produces the observed world-state
divergence beginning shortly after the first trigger at tick 629. The
orchestrator's conclusion is therefore **verified**, with the citation
correction in section 1.1 and the diagnostic mapping caveat above.

## 9. Limitations

- One theme-9 off-road capture (course 27), one model/variant (2/8), 1,184
  ticks. Course 30 is also theme 9 but its retained 1,599-tick route does not
  enter the flagged off-road window; it was re-compared, not re-captured, and
  does not exercise the block.
- `FUN_0040ef00`'s `+0xb0c/+0xb90/+0xa0c/+0x9ec` fields are not modeled; only
  the health subtraction and the dynamics-feeding `FUN_0040d190`/`+0x88c`
  effects are.
- The native diagnostic CSV does not record `oil_spin_timer` or
  `steer_smoothed`, so those are shown from the original capture; the native
  consequence is observed through health, `pos_z`, `vel_z`, yaw and the frame
  comparisons.
- The recorded `surface_index` state field is published one tick later by the
  native (section 2); movement consumers are phase-equivalent, but the
  diagnostic channel is not directly comparable at the transition ticks.

## 10. Reproduction

```sh
cmake --preset dev && cmake --build --preset dev
ctest --preset dev -R '^original-physics$' --output-on-failure

python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c27-volcanic-ground/original \
  --out-dir analysis/raw/qa-harness/c27-volcanic-ground/compare-verify
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/offroad-c8/original \
  --out-dir analysis/raw/qa-harness/offroad-c8/compare-volcanic-verify
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/offroad-c23/original \
  --out-dir analysis/raw/qa-harness/offroad-c23/compare-volcanic-verify

python3 analysis/scripts/check_docs.py
```
