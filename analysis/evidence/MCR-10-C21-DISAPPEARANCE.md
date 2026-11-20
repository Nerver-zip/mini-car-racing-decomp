---
title: "MCR-10 Course-21 Rear-View Partial-Car Disappearance Evidence"
summary: "Independent verification that the course-21 partial-car disappearance at original ticks ~3214-3244 is original behavior reproduced by the native viewer, with aligned yellow-mask counts and bounding boxes, official compare MATCH numbers, the surface/layer telemetry trigger, and the batch-versus-trimmed dense-capture artifact explanation."
category: evidence
status: current
tags:
  - mcr-10
  - course-21
  - rendering
  - visibility
  - qa
---

# MCR-10 course-21 rear-view partial-car disappearance

- Investigation date: 2026-11-20.
- Executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (pinned reference; this session did not execute the original).
- DAT SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Fixture: `analysis/qa_harness/scenarios/c21_disappear_end.json`, course 21,
  model 2, variant 8, replay digest `ccb880f6ae4b7d74`, 4134 ticks, 28
  original capture ticks. Retained original capture:
  `analysis/raw/qa-harness/c21-disappear-end/original/` (produced earlier with
  the 600 s runner timeout noted in `GOAL.md`).
- Tools: `analysis/scripts/mcr_qa_harness.py` (`compare`, `run-native`),
  `build/dev/mcr_race_viewer` (`--original-drive-replay`,
  `--drive-capture-at`), and direct PPM measurements with Python/NumPy/Pillow.
- Classification is marked **observed**, **inferred**, or **unverified** per
  statement below.

## Question

The owner reported that part of the car vanishes near the end of the course-21
snow run, with no obstacle. A dense native sweep appeared to show the rear-view
body collapsing to a thin sliver around native ticks ~3211-3240. Is this a
native-only rendering defect, or does the original do the same thing at aligned
ticks? Is the dense sweep's per-tick shape a capture-cadence artifact?

## Verdict

**Original behavior.** At every retained original capture tick from 3200 to
3250 the original and the exact-tick native frame show the same yellow body
region (pixel counts within 2 px), the same bounding box, and a mean absolute
RGB difference of 0.105-0.115 (a 640x460 frame). The body is complete at
3200-3210, progressively clipped from 3214, reduced to an 8-29 px strip at
3240-3244, and complete again from 3245. The original shows the same progression. **No renderer change is
justified by this evidence; the GOAL item is documentation-only.**

The dense-sweep "collapse" is a real trend but its per-tick values were
capture-cadence artifacts: the untrimmed viewer renders at batch boundaries (up
to 30 ticks apart), so several requested ticks receive the same batch-end
frame. `native_adapter.py` re-runs a trimmed exact-step replay for every
mismatched tick, and the official compare uses those exact frames.

## 1. Independent official compare

The official compare was re-run into a separate directory:

```sh
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c21-disappear-end/original \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/compare-independent
```

It completed with exit 0 and reported (observed):

| Item | Value |
| --- | --- |
| Aligned ticks | 4134 (original 4134, native 4134) |
| First raw world-pose divergence | none within tolerance |
| First spawn-relative divergence | none within tolerance |
| Peak `raw_pos_dist` | `5.0069e-05` at tick 1119 |
| Peak `rel_pos_dist` | `5.1665e-05` at tick 1119 |
| Peak `speed_diff` | `5.1163e-06` at tick 2020 |
| Peak `yaw_diff_rad` | `8.6950e-06` at tick 1155 |
| Peak `pos_z_diff` | `4.9246e-06` at tick 1566 |
| Peak `planar_vel_diff` | `7.0425e-06` at tick 668 |
| Peak `vel_z_diff` | `4.4746e-06` at tick 2313 |

These are identical to the retained official compare's
`diff_report.json`; every re-generated native frame is byte-identical (md5) to
its counterpart in `compare/native/frames/` (all 28 frames, 28/28). The
independent run therefore reproduces the official result.

Frame triptych metrics for the retained original ticks (observed):

| Original tick | MAE (RGB) | RMSE (RGB) | pixels with max-channel diff > 8 |
| ---: | ---: | ---: | ---: |
| 3200 | 0.10 | 0.81 | 0.02% |
| 3205 | 0.11 | 1.26 | 0.02% |
| 3210 | 0.11 | 0.85 | 0.02% |
| 3215 | 0.11 | 1.29 | 0.03% |
| 3220 | 0.11 | 1.17 | 0.03% |
| 3225 | 0.11 | 1.35 | 0.03% |
| 3230 | 0.11 | 1.26 | 0.03% |
| 3235 | 0.11 | 0.89 | 0.02% |
| 3240 | 0.11 | 0.97 | 0.02% |
| 3245 | 0.11 | 0.97 | 0.03% |
| 3250 | 0.11 | 0.84 | 0.02% |

The residual full-frame difference is the normal course/vehicle dither and
edge shading seen in every other verified capture; it does not grow in the
disappearance window.

## 2. Tick alignment

The fixture convention is native tick = original tick + 1. To test it rather
than assume it, each original frame was compared with native frames at offsets
-2, -1, 0, +1, +2 (the dense exact capture covers every native tick
3200-3251). The +1 offset is the unique minimum by two orders of magnitude
(observed):

| Original tick | MAE at -2 | -1 | 0 | +1 | +2 | Best |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 3205 | 20.09 | 18.05 | 13.27 | **0.11** | 15.16 | +1 |
| 3210 | 20.99 | 18.53 | 13.41 | **0.11** | 15.30 | +1 |
| 3220 | 21.44 | 19.76 | 15.55 | **0.11** | 13.70 | +1 |
| 3230 | 20.31 | 18.07 | 13.75 | **0.11** | 13.78 | +1 |
| 3240 | 19.89 | 18.16 | 13.85 | **0.11** | 12.33 | +1 |
| 3250 | 19.26 | 16.83 | 12.37 | **0.11** | -- | +1 |

This also rules out the "mixed tick alignment" explanation for the low MAE:
only the +1 pair matches.

## 3. Aligned body measurements

Mask: `r > 180 and g > 150 and b < 100`, restricted to the car window
`x = 270..400`, `y = 180..260` (PPM row/column coordinates). This isolates the
yellow body paint; it deliberately does not count the black glass, tires,
white decals, or the shadow. Counts and bounding boxes are for that mask.
"State" is a qualitative classification of the visible body area.

| Original tick | Orig yellow px | Orig bbox (x0,y0,x1,y1) | Native tick | Native yellow px | Native bbox | MAE (RGB) | State |
| ---: | ---: | --- | ---: | ---: | --- | ---: | --- |
| 3200 | 514 | (289,203,368,234) | 3201 | 514 | (289,203,368,234) | 0.1049 | complete |
| 3205 | 531 | (288,203,368,234) | 3206 | 530 | (288,203,368,234) | 0.1105 | complete |
| 3210 | 524 | (289,203,368,234) | 3211 | 524 | (289,203,368,234) | 0.1073 | complete |
| 3215 | 499 | (289,207,367,234) | 3216 | 499 | (289,207,367,234) | 0.1145 | partial (top clipped) |
| 3220 | 461 | (290,211,367,235) | 3221 | 459 | (290,211,367,235) | 0.1133 | partial |
| 3225 | 401 | (291,215,365,235) | 3226 | 399 | (291,215,365,235) | 0.1149 | partial |
| 3230 | 274 | (292,220,351,235) | 3231 | 274 | (292,220,351,235) | 0.1145 | partial |
| 3235 | 92 | (296,225,344,235) | 3236 | 92 | (296,225,344,235) | 0.1082 | partial (thin wedge) |
| 3240 | 25 | (293,230,329,235) | 3241 | 25 | (293,230,329,235) | 0.1102 | thin sliver |
| 3245 | 393 | (296,200,353,234) | 3246 | 391 | (296,200,353,234) | 0.1121 | complete again |
| 3250 | 357 | (296,200,350,234) | 3251 | 357 | (296,200,350,234) | 0.1095 | complete |

Observations:

- **The original does the same thing at the same tick.** Counts differ by at
  most 2 px and bounding boxes are identical at all 11 aligned pairs.
- The car is never fully absent; the minimum is 8 yellow px at native tick
  3244 (original 3243 + 1). The remaining strip is always at the bottom of the
  car's footprint (`max y` 234-235) while the top edge moves down.
- A wider car-region check (all pixels, not just yellow) gives 0.11-0.49 mean
  absolute channel difference over the `x = 270..400, y = 180..260` window and
  at most 52 px with a channel difference > 24. The difference blobs sit on
  wheel/body edges (e.g. the 3215 diff crop), not on a missing body half. No
  tick was found where the original shows a full body and the exact-tick
  native frame has an unexplained body hole.

### Exact native per-tick trend

The dense exact capture (`/tmp/opencode/c21-dense`, regenerated into
`compare-independent` for the retained ticks) gives the per-tick shape that
the batch sweep lost. Native yellow counts and bbox top edge (observed):

```
tick   yellow  top_y        tick   yellow  top_y        tick   yellow  top_y
3200    524    203          3218    505    208          3236     92    225
3201    514    203          3219    484    209          3237     65    226
3202    518    203          3220    483    210          3238     43    227
3203    522    204          3221    459    211          3239     31    228
3204    520    203          3222    455    212          3240     29    229
3205    520    203          3223    416    213          3241     25    230
3206    530    203          3224    423    214          3242     16    231
3207    532    203          3225    404    215          3243     10    232
3208    541    203          3226    399    215          3244      8    233
3209    535    203          3227    396    216          3245    395    200
3210    534    203          3228    373    217          3246    391    200
3211    524    203          3229    348    218          3247    380    200
3212    528    203          3230    311    219          3248    370    200
3213    523    204          3231    274    220          3249    381    200
3214    505    205          3232    236    221          3250    379    200
3215    501    206          3233    195    222          3251    357    200
3216    499    207          3234    152    223
3217    532    207          3235    126    224
```

The first original captured frame outside the baseline is 3215 (top edge 207,
count 499). The exact native trend places the actual onset one or two ticks
earlier: the top edge first moves at native 3213 (original 3212) and the count
first falls clearly below the 514-541 baseline at native 3214 (original 3213).
The minimum is native 3244 (8 px). Recovery is immediate at native 3245
(395 px, full bbox height). This is consistent with the GOAL's "original ticks
~3214-3244, back at 3245" within the retained five-tick original cadence.

## 4. Telemetry trigger

From `analysis/raw/qa-harness/c21-disappear-end/original/telemetry.csv`
(observed; course id 21 throughout, `pos_z = ground_z = 0.5` throughout, pitch
and roll 0):

| Tick | `ground_face_idx` | `current_layer` | `surface_layer` | `camera_x,y` | `pos_x,y` | `yaw` (rad) | speed |
| ---: | ---: | ---: | ---: | --- | --- | ---: | ---: |
| 3200 | 7 | 127 | 0 | 5880,1617 | -0.00738, 1.18374 | 1.58639 | 1.6641 |
| 3205 | 6 | 127 | 0 | 5891,1612 | -0.01365, 1.25140 | 1.53484 | 1.6232 |
| 3210 | 5 | 127 | 0 | 5904,1607 | -0.01682, 1.31804 | 1.55392 | 1.5959 |
| 3215 | 4 | 127 | 0 | 5917,1602 | -0.01719, 1.38379 | 1.57080 | 1.5702 |
| 3220 | 3 | 127 | 0 | 5931,1598 | -0.01861, 1.44841 | 1.64385 | 1.5392 |
| 3225 | 2 | 127 | 0 | 5943,1594 | -0.02460, 1.51149 | 1.71600 | 1.5093 |
| 3230 | 2 | 127 | 0 | 5953,1589 | -0.03490, 1.57278 | 1.78725 | 1.4804 |
| 3235 | 1 | 127 | 0 | 5963,1584 | -0.04925, 1.63204 | 1.85761 | 1.4525 |
| 3240 | 1 | 127 | 0 | 5972,1579 | -0.06736, 1.68906 | 1.92710 | 1.4254 |
| 3243 | 1 | 127 | 0 | 5976,1576 | -0.07992, 1.72212 | 1.96838 | 1.4095 |
| **3244** | **0** | **5** | **1** | 5978,1575 | -0.08438, 1.73294 | 1.98207 | 1.4043 |
| 3245 | 0 | 5 | 1 | 5979,1574 | -0.08897, 1.74366 | 1.99573 | 1.3991 |
| 3250 | 0 | 5 | 1 | 5985,1569 | -0.11379, 1.79568 | 2.06350 | 1.3736 |

Confirmed (observed):

- The car stays at `pos_z = 0.5` with `ground_z = 0.5`; there is no jump,
  fall, or height change.
- `current_layer` is 127 for the whole window through tick 3243; it changes to
  5 at tick 3244.
- At tick 3244 the ground face becomes `0`, `current_layer` becomes `5`, and
  `surface_layer` becomes `1`, while `pos_z` stays 0.5. The first complete
  original frame after that is tick 3245 (393 yellow px).
- The yaw turns through 1.586 -> 2.063 rad and the camera coordinates move
  (5880,1617) -> (5985,1569) over the same window. The car's screen position
  stays near (325, 222); it is not moving away from the camera.

The native diagnostic (`compare/native/native_diagnostic.csv`) shows the
aligned fields: `layer = 0` through native 3244, `layer = 1` at native 3245,
`surface_index = 0`, `face_id` 248 -> 244 -> 5 (the native face ids are the
native course's ids and are not the original `ground_face_idx` values). The
one-tick offset is the expected native = original + 1.

### Mechanism (inferred)

The native viewer clips vehicle spans against the course visibility runs. In
`src/render/native_renderer.cpp` (around the race-projection span loop) a face
sample is skipped when the decoded run code is absent or when
`(code & race_visibility_mask) != 0`; `src/app/native_race_viewer.cpp` selects
that vehicle mask as `surface_material == 0 ? 0x6 : 0x4`, attributed to the
original `FUN_004137a0` layer rule. The same source selects `0x7/0x5` for the
ground shadow (`FUN_00413a10`).

The exact-tick frames show the body being cut from the top down by a moving
boundary while the car's screen position is stable, which is the signature of
a visibility-run boundary scrolling with the camera, not of a car that is
rotating, scaling, or leaving the view. When `surface_layer` changes 0 -> 1 at
original tick 3244, the vehicle mask changes 0x6 -> 0x4 and the car is no
longer rejected by that run at native tick 3245; the reappearance in one tick
(8 -> 395 yellow px) coincides with that mask change. The exact run code and
the world-space feature that produces it were not decoded in this session
(**unverified**); the run-code semantics beyond the bit test are not
established in the format note.

## 5. Dense-capture artifact

The dense sweep used `mcr_race_viewer --original-drive-replay` with
`--drive-capture-at`. In trace-paced mode the viewer can advance up to 30
simulation ticks per rendered frame, so a requested tick that falls inside a
batch is captured at the batch-end frame. The harness's
`analysis/qa_harness/native_adapter.py` detects the mismatch
(`actual_tick != target_tick`), writes `trimmed_<tick>.mcrtrace` (the trace's
`start` step count and input spans truncated at the target), re-runs the
viewer, and overwrites the frame with the exact tick.

Reproduction with the requested ticks:

```sh
python3 analysis/scripts/mcr_qa_harness.py run-native \
  --mcrtrace analysis/raw/qa-harness/c21-disappear-end/compare/aligned_original_replay.mcrtrace \
  --course 21 --model 2 --variant 8 \
  --capture-ticks 3211,3216,3221,3226,3231,3236,3241,3246 \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/dense-independent
```

The retained first-pass log in
`analysis/raw/qa-harness/c21-disappear-end/dense-independent/native_stdout.log`
shows the batch placeholders (observed; paths abbreviated):

```
drive_capture=target_tick=3211 actual_tick=3240 path=.../native_003211.ppm
drive_capture=target_tick=3216 actual_tick=3240 path=.../native_003216.ppm
drive_capture=target_tick=3221 actual_tick=3240 path=.../native_003221.ppm
drive_capture=target_tick=3226 actual_tick=3240 path=.../native_003226.ppm
drive_capture=target_tick=3231 actual_tick=3240 path=.../native_003231.ppm
drive_capture=target_tick=3236 actual_tick=3240 path=.../native_003236.ppm
drive_capture=target_tick=3241 actual_tick=3270 path=.../native_003241.ppm
drive_capture=target_tick=3246 actual_tick=3270 path=.../native_003246.ppm
```

A direct untrimmed viewer run with the same eight targets produced six
byte-identical files for 3211-3236 (md5
`4f5142cbe8e64cad908ad0b1ae65059f`, the tick-3240 frame) and two identical
files for 3241/3246 (md5 `c14258c3258dc31a1a82e385edd328c9`, the tick-3270
frame). The harness then re-ran the eight trimmed traces; the frames actually
retained in `dense-independent/frames/` are the exact-tick frames:

| Target tick | First-pass actual | Batch md5 (prefix) | Batch yellow px | Exact md5 (prefix) | Exact yellow px | Exact bbox |
| ---: | ---: | --- | ---: | --- | ---: | --- |
| 3211 | 3240 | `4f5142cbe8` | 29 | `1ad5c6de41` | 524 | (289,203,368,234) |
| 3216 | 3240 | `4f5142cbe8` | 29 | `6c07f9708b` | 499 | (289,207,367,234) |
| 3221 | 3240 | `4f5142cbe8` | 29 | `5ea3976ce0` | 459 | (290,211,367,235) |
| 3226 | 3240 | `4f5142cbe8` | 29 | `ea7ea8fc01` | 399 | (291,215,365,235) |
| 3231 | 3240 | `4f5142cbe8` | 29 | `5531d05969` | 274 | (292,220,351,235) |
| 3236 | 3240 | `4f5142cbe8` | 29 | `d4b409e1c2` | 92 | (296,225,344,235) |
| 3241 | 3270 | `c14258c325` | 270 | `90b58448ba` | 25 | (293,230,329,235) |
| 3246 | 3270 | `c14258c325` | 270 | `5d94f2c745` | 391 | (296,200,353,234) |

The exact frames reproduce the original trend at the aligned original ticks
(compare original 3210/3215/.../3245 with dense-independent native
3211/3216/.../3246: yellow counts 524/499/461/401/274/92/25/393 vs
524/499/459/399/274/92/25/391, identical bboxes, MAE 0.107-0.115).

**Conclusion:** the artifact explanation is correct. The dense sweep's
per-tick collapse was caused by batch-end placeholder frames; the underlying
progressive disappearance is real and is present in the original. The
first-pass log remains misleading because `run_native_replay` stores only the
first pass's stdout (`native_stdout.log`); the exact frames are identified by
the distinct md5s and the `trimmed_*.mcrtrace` files, not by those
`drive_capture` lines.

## 6. What the occluder looks like

From the retained triptychs
`compare/triptychs/triptych_003215.png`, `_003235.png`, `_003240.png`,
`_003245.png` (observed):

- At 3235 the car is a thin yellow wedge with the wheels still visible at its
  leading end; at 3240 only a short strip near the bottom edge of the car's
  footprint remains. The cut edge is roughly horizontal and stable across the
  body, not a rotated silhouette.
- The white dashed lane line is continuous above and below the car; no
  obstacle sprite, wall, or visible terrain silhouette crosses the car at the
  cut. The pixels that replace the body are ordinary road-surface pixels.
- At 3245 the full body is back at the same screen location and heading, with
  no discontinuity in the background.

This is consistent with a foreground course layer (the visibility-run
boundary) sweeping across the car as the camera scrolls, which is what the
original and the native both draw. The GOAL's phrase "behind a raised
road/terrain crest" is a plausible visual reading, but the exact world-space
face/mesh that produces the run was **not** identified here; the supported
statement is that the clip is a course-visibility-layer effect shared by both
renderers, and that no sprite/obstacle is involved.

## 7. Observed, inferred, unverified

**Observed**

- Official compare: 4134/4134 aligned ticks, no tolerance divergence, peak
  raw position `5.0069e-05`, peak yaw `8.6950e-06`, peak `pos_z`
  `4.9246e-06`, peak `vel_z` `4.4746e-06`; independent rerun identical and
  native frames md5-identical.
- Aligned original/native yellow counts differ by <= 2 px and bounding boxes
  are identical at all 11 retained window ticks; full-frame MAE 0.105-0.115.
- Original telemetry: `pos_z = ground_z = 0.5`; `current_layer = 127` and
  `surface_layer = 0` through tick 3243; at tick 3244 `ground_face_idx = 0`,
  `current_layer = 5`, `surface_layer = 1`; `yaw` 1.586 -> 2.063 rad.
- The exact native minimum is 8 px at tick 3244 and recovery is 395 px at
  tick 3245.
- The untrimmed batch path returns identical placeholder frames for multiple
  targets; the trimmed path returns distinct exact-tick frames that match the
  original.

**Inferred**

- The clip is produced by the course visibility-run test (native
  `native_visibility_mode1_code` + vehicle mask, ported from `FUN_004137a0`);
  the original's pixel-identical output implies the original applies the same
  or an equivalent visibility rule.
- The one-tick reappearance is triggered by the `surface_layer` 0 -> 1 change
  at original tick 3244 switching the vehicle mask 0x6 -> 0x4.
- The visual occluder is a foreground course layer, qualitatively a
  road/terrain surface.

**Unverified**

- The exact visibility-run code at the car's pixels and the world-space
  face/mesh/layer identity of the occluder.
- An original frame at tick 3244 itself (the retained original cadence is
  5 ticks; the 3244 statement comes from telemetry plus exact native frames).
- Whether other courses or camera/face combinations produce the same clip
  pattern.
- The original capture was not re-executed in this session (no Wine); the
  original-side evidence is the retained capture and its telemetry.

## 8. Recommendation

- Treat the course-21 partial-car disappearance as **original behavior**.
- Do not change culling, visibility, projection, or car geometry for this
  finding. No renderer change is justified by the current evidence.
- Keep the GOAL item documentation-only and point the next investigation (if
  any) at the visibility-run/face-layer semantics, not at the car renderer.
- When publishing dense captures in the future, either use the trimmed exact
  path per tick or attach the `actual_tick` mapping; do not read per-tick
  values from a batch-end log line.

## Reproduction

```sh
# Independent official compare (native frames and metrics).
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c21-disappear-end/original \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/compare-independent

# Exact-tick capture set used for the artifact demonstration.
python3 analysis/scripts/mcr_qa_harness.py run-native \
  --mcrtrace analysis/raw/qa-harness/c21-disappear-end/compare/aligned_original_replay.mcrtrace \
  --course 21 --model 2 --variant 8 \
  --capture-ticks 3211,3216,3221,3226,3231,3236,3241,3246 \
  --out-dir analysis/raw/qa-harness/c21-disappear-end/dense-independent

# Direct untrimmed viewer run (batch placeholders, diagnostic only).
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 \
  build/dev/mcr_race_viewer --dat extracted/asphalt-duell/datfile.dat \
  --size 640 460 --drive --course 21 --model 2 --variant 8 \
  --original-drive-replay analysis/raw/qa-harness/c21-disappear-end/compare/aligned_original_replay.mcrtrace \
  --drive-capture-at 3211 /tmp/c21-batch/batch_3211.ppm \
  --drive-capture-at 3216 /tmp/c21-batch/batch_3216.ppm \
  --drive-capture-at 3221 /tmp/c21-batch/batch_3221.ppm \
  --drive-capture-at 3226 /tmp/c21-batch/batch_3226.ppm \
  --drive-capture-at 3231 /tmp/c21-batch/batch_3231.ppm \
  --drive-capture-at 3236 /tmp/c21-batch/batch_3236.ppm \
  --drive-capture-at 3241 /tmp/c21-batch/batch_3241.ppm \
  --drive-capture-at 3246 /tmp/c21-batch/batch_3246.ppm

# Documentation validation.
python3 analysis/scripts/check_docs.py
```
