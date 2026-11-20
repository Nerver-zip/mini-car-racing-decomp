---
title: "MCR-10 Volcanic Off-Road and Course-21 Occlusion Goal Report"
summary: "Status of the two GOAL.md workstreams: the theme-9 volcanic off-road periodic effect recovered from FUN_00408590 and verified on course 27, and the course-21 partial-body disappearance proven to be original terrain occlusion rather than a native-only rendering defect; includes the dense-capture artifact explanation, commands, limits and next step."
category: tracking
status: current
tags:
  - mcr-10
  - volcanic
  - course-27
  - course-21
  - off-road
  - rendering
  - report
---

# MCR-10 volcanic off-road and course-21 occlusion goal report

Branch `mcr-10a-dynamics-foundation` (Draft PR #13, not merged). Reference
binary: `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Raw captures remain under the ignored `analysis/raw/qa-harness/`.

## Overall classification

| GOAL.md item | Status | Summary |
| --- | --- | --- |
| Course-27 volcanic surface rule | **Verified** | The original does switch `surface_index` to 1 on the flagged volcanic face; the missing original rule was the theme-9 off-road periodic effect at `0x408883..0x40897c`. Course-27 official compare now MATCHes all 1,184 ticks with peak raw pose `6.9e-6`. |
| Course-21 disappearing car | **Verified as original behavior** | The original frames show the same progressive body occlusion at the aligned ticks; native exact-tick frames match the original counts and MAE. No renderer change was justified. |
| No regression in verified off-road behavior | **Verified** | Course-8/course-23 class-1 off-road captures still MATCH; the new effect is gated on `surface_index != 0 && theme == 9`. |
| Official compares still MATCH | **Verified** | Course-27 and course-21 rechecks have no first divergence; 27 of 28 re-compared battery fixtures MATCH, the exception being the pre-existing `c4-bounce` tick-2803 residual that is byte-identical to its pre-change report. The heavy 140-frame `c4-shadow-bounce-dense` capture was not rerun; the change is theme-9-gated and its theme-4 sibling captures MATCH. |
| Evidence, tests, docs | **Verified** | Evidence notes, focused unit tests, `HANDOFF`/`FUNCTION_MAP` updates and this report. |
| PR #13 remains Draft | **Verified** | `gh pr view 13` reports `isDraft: true`, `state: OPEN`, no merge performed. |

## 1. Volcanic rule (course 27, theme 9)

### Observed x86 rule

`FUN_0040a0a0` (RVA `0xa0a0`) sets `+0xa15 = face[+0x0d]`, `+0x7b8 =
face[+0x0c]`, then at `0x40a64a..0x40a666` (face-found path; the heightfield
fallback clears `+0xa15` at `0x40a637`):

- `(flags & 1) != 0` stores `+0x7c8 = 1` and returns;
- otherwise `+0x7c8 = 0`.

So the original **does** select surface index 1 on the volcanic face. The
GOAL's starting table compared the original `surface_layer` (`+0x7b8`, the
face layer, 0) with the native `surface_index` (`+0x7c8`, 1); those are
different fields, and the original's `+0x7c8` is 1 on the same window as the
native's. The real divergence is the theme-9 off-road effect in
`FUN_00408590` (RVA `0x8590`), `0x408883..0x40897c`:

1. Skip unless `+0x7c8 != 0` and course theme `+0xa10 == 9`.
2. If timer `+0x890 < 1` and grounded (`+0x7a5 != 0`):
   - `u = int32((vel_x + vel_y) * 65536.0) & 0xff` (`+0x738/+0x740`,
     `0x4088b4..0x4088d3`; `0x45c3b0` is the double `65536.0`);
   - `+0x890 = (120 * (u + 0x40)) / 800` (`0x4088d9..0x4088f2`);
   - `FUN_0040ef00(2, +0xaa4)` subtracts 2 from health `+0x908`
     (`0x4088fe..0x408901`);
   - `FUN_0040d190(((u + 0x100) * 0.88 / 800) * speed / 3)` overwrites
     vertical velocity `+0x748` with
     `dot(forward_xy, planar_vel) * sin(pitch) + arg`
     (`0x40890c..0x408942`, `FUN_0040d190` at `0x40d190`);
   - `+0x88c = (int32)(u - 0x80) / 2000.0` (`0x408947..0x408964`).
3. Every tick: `--+0x890; +0x894 += +0x88c` (`0x40896a..0x40897c`).

The byte is **not** an RNG draw: it is derived from the current planar
velocity, so the sequence is deterministic and reproduced without the shared
`DAT_00470c4c` stream.

### Tick evidence (native tick = original tick + 1)

| Original tick | Orig `surface_index` | Orig `surface_layer` | Native `surface_index` | Health (orig/native) | Timer (orig) | `steer_smoothed` (orig) | `pos_z` (orig/native) | `vel_z` (orig/native) |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 626 | 0 | 0 | 0 | 80/80 | 0 | 1.000 | 0/0 | 0/0 |
| 628 | 1 | 0 | 0 | 80/80 | 0 | 1.000 | 0/0 | 0/0 |
| 629 | 1 | 0 | 1 | 78/78 | 18 | 0.968 | 0.0008/0.0008 | 0.0960/0.0960 |
| 630 | 1 | 0 | 1 | 78/78 | 17 | 0.936 | 0.0014/0.0014 | 0.0710/0.0710 |
| 647 | 1 | 0 | 1 | 78/78 | 0 | 0.808 | 0/0 | 0/0 |
| 648 | 1 | 0 | 1 | 76/76 | 11 | 0.946 | 0.0007/0.0007 | 0.0808/0.0808 |
| 660 | 1 | 0 | 1 | 74/74 | 20 | 0.975 | 0.0008/0.0008 | 0.1017/0.1017 |
| 950 | 1 | 0 | 1 | 54/54 | 6 | 1.159 | 0/0 | 0/0 |

Formula check on the original CSV (velocity from the previous tick):
tick 629 uses `planar_vx+planar_vy = -1.186534` at tick 628 → `u = 64`,
timer `19` before the trigger-tick decrement = observed `18`, kick
`(64-128)/2000 = -0.032` = observed `1.000 -> 0.968`; tick 648 uses
`-1.13252` at 647 → `u = 20`, timer `12 -> 11`, kick `-0.054` =
observed `1.000 -> 0.946`; tick 660 uses `-1.09257` → `u = 78`,
timer `21 -> 20`, kick `-0.025` = observed `1.000 -> 0.975`.

### Compare result

`python3 analysis/scripts/mcr_qa_harness.py compare --original-run
analysis/raw/qa-harness/c27-volcanic-ground/original --out-dir
analysis/raw/qa-harness/c27-volcanic-ground/compare` (rerun after the fix):

| Channel | Peak absolute delta |
| --- | ---: |
| raw position | `6.899e-6` |
| spawn-relative position | `1.114e-5` |
| speed | `5.092e-6` |
| yaw | `9.926e-6` |
| `pos_z` | `5.529e-9` |
| `vel_z` | `4.340e-7` |

Aligned ticks 1,184; `first_raw_divergence = null`;
`first_relative_divergence = null`. The former tick-637 `raw_yaw_rad`
divergence (`0.022286 > 0.02` tolerance) is gone. Frame MAE over the 24
captured ticks dropped from mean `22.4626` (max `41.93` at tick 966) to mean
`0.1436` (max `0.2131` at tick 0, the pre-green frame); the tick-630
comparison that was `14.69` is now `0.1435`.

## 2. Course-21 disappearing car

The retained aligned frames show that the original does the same thing. Using
a yellow-body mask restricted to the car region (`x 270-400`, `y 180-260`),
original frame `t` and native frame `t+1`:

| Original tick | Original yellow px | Native yellow px | Frame MAE |
| ---: | ---: | ---: | ---: |
| 3200 | 514 | 514 | 0.105 |
| 3205 | 531 | 530 | 0.111 |
| 3210 | 524 | 524 | 0.107 |
| 3215 | 499 | 499 | 0.115 |
| 3220 | 461 | 459 | 0.113 |
| 3225 | 401 | 399 | 0.115 |
| 3230 | 274 | 274 | 0.115 |
| 3235 | 92 | 92 | 0.108 |
| 3240 | 25 | 25 | 0.110 |
| 3245 | 393 | 391 | 0.112 |
| 3250 | 357 | 357 | 0.110 |

The car is on `z = 0.5`, face/layer 127, and turns from yaw `1.55` to `2.06`
rad between ticks 3210 and 3250; the reappearance at tick 3244 coincides with
the selected face changing to face 0 / layer 5 (original `surface_layer` 0 ->
1, native `layer` 0 -> 1 at native 3245), which switches the vehicle
visibility mask `0x6 -> 0x4` in the inferred mechanism. The yellow count falls
gradually from 499 to 8 (dense exact native frames) because the car is
progressively clipped by a moving course visibility-layer boundary (the
visual occluder is qualitatively a raised road/terrain crest; the exact
face/mesh is unverified), not because the car geometry or the projection
collapses. Both renderers hide the same part of the body; the owner's "not the
whole car" description matches this shared clip.

### Dense-capture artifact

A direct `--drive-capture-at` sweep of consecutive ticks initially reported
identical frames for a run of targets (e.g. 29 yellow pixels for 3216-3240),
which is the source of the "collapse to a thin sliver" observation. The
drive loop advances up to 30 fixed steps per rendered frame, so a
`--drive-capture-at` target inside a batch is satisfied by the batch-end
render. `native_adapter.py` detects `actual_tick != target_tick` and reruns a
trimmed exact-step replay per target; the official compare uses that path.
The exact dense run (native ticks 3200-3251) yields a smooth
`524, 514, 518, ... 31, 29, 25, 16, 10, 8, 395, ...` sequence, and the
sparse official frames match the original counts to 0-2 pixels.

No native-only rendering defect was found; no visibility/culling constants
were changed.

## 3. Retained regression battery

All of the following retained originals were re-compared against the fixed
native with `compare --original-run`; "MATCH" means no first raw or
spawn-relative divergence within the existing tolerances. The measured peaks
stay in the `1e-6..1e-5` band unless noted.

| Group | Fixtures and result |
| --- | --- |
| Straights/turns/chicanes | `batch-c3-m5-straight_launch`, `batch-c9-m0-left_turn`, `batch-c14-m6-chicane`, `batch-c19-m3-straight_launch`, `batch-c24-m7-left_turn`, `batch-c29-m4-chicane`, `batch-c33-m1-straight_launch` — MATCH |
| Boosters | `boost-c20`, `boost-c23-red`, `boost-c23-rev` — MATCH |
| Hazard/glue/off-road | `glue-c23`, `haz-c23-oil`, `haz-c24-t2hit`, `haz-c24-type2`, `haz-c32-t5`, `spin-c32-pos`, `spin-c32-zero`, `offroad-c8`, `offroad-c23` — MATCH |
| Collision/lifecycle | `wall-hit-c0` (360), `lap-c0` (3,468) — MATCH |
| Jump/airborne | `c4-ramp-jump` (1,398), `c4-shadow-bounce` (1,456) — MATCH; `c4-bounce` (2,820) keeps its documented tick-2803 `raw_pos_z` residual (`0.05529 > 0.05`) and tick-2804 relative `0.06680 > 0.05`, byte-identical to the pre-existing `compare-fixed2` report, not caused by this change |
| Bridge | `bridge-c10` (6,450 ticks) — MATCH, peak raw pose `7.1e-6`; `c11-bridge-underpass` (240) — MATCH |
| Drift/dust | `c3-drift-lean` (1,134), `c8-offroad-dust` (1,737) — MATCH |
| Theme 9 (new rule) | `c27-volcanic-ground` (1,184) — MATCH; `c30-lava-trap` (1,599, theme 9 but no flagged off-road window) — MATCH |
| Course 21 | `c21-disappear-end` (4,134) and `c21-ice-slide` (1,974) — MATCH |

The retained `c4-shadow-bounce-dense` 140-frame capture was **not rerun**
because its trimmed per-tick replay path is very slow. Its retained pre-change
report (MATCH, 140 frames, mean MAE `0.1972`) remains the renderer reference,
and the post-change `c4-shadow-bounce` (1,456 ticks) and `c4-ramp-jump`
(1,398 ticks) runs MATCH; the only physics delta in this change is gated to
course theme 9, while course 4 is theme 4. `c4-bounce` and the two pre-green
`false-start-*` captures are the known open/not-in-battery cases documented
before this goal; neither was changed by this work.

Local suites at the final tree: `ctest --preset dev` 47/47,
`ctest --preset core` 43/43, `python3 analysis/scripts/check_docs.py` passes,
`git diff --check` clean.

## 4. Reproduction commands

```sh
# Volcanic rule
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c27-volcanic-ground/original \
  --out-dir analysis/raw/qa-harness/c27-volcanic-ground/compare

# Course-21 occlusion
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c21-disappear-end/original \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/compare

# Exact dense native window (the harness reruns a trimmed replay per tick)
python3 analysis/scripts/mcr_qa_harness.py run-native \
  --mcrtrace analysis/raw/qa-harness/c21-disappear-end/compare/aligned_original_replay.mcrtrace \
  --course 21 --model 2 --variant 8 \
  --capture-ticks "$(seq -s, 3200 3251)" \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/dense

# Focused physics test and suites
ctest --preset dev -R '^original-physics$' --output-on-failure
ctest --preset dev --output-on-failure
ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
```

## 5. Limitations and unverified items

- The volcanic off-road **effect** is original-verified only on course 27 /
  model 2 / variant 8 and only through the 1,184-tick retained capture. Course
  30 is also theme 9 and its retained 1,599-tick capture still MATCHes, but
  that route does not enter the flagged off-road window, so it does not
  exercise the block. Broader model/variant and other-theme-9 generalization
  is **unverified**; the rule is theme-based rather than course-based.
- `FUN_0040ef00`'s HUD/damage bookkeeping fields (`+0xb0c`, `+0xb90`,
  `+0xa0c`, `+0x9ec`) are not modeled; only the health subtraction and the
  velocity/steering effects that feed dynamics are. This does not affect the
  compared world state but is a renderer/HUD gap.
- Course-21 frame evidence covers the retained 5-tick original capture and
  the exact dense native window. The clip is attributed to the course
  visibility-run/layer mechanism; the exact run code and world-space
  face/mesh that produce it are **unverified**, and no original frame exists
  at tick 3244 itself (the retained cadence is 5 ticks).
- A native-only defect was not found, so the "complete car in all dense
  frames" acceptance branch is not applicable; the original-behavior branch
  is proven by the aligned frames and documented here.
- PR #13 remains Draft; no merge.
