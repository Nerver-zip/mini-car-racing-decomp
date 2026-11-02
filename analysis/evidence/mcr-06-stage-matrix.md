# MCR-06 full stage matrix

Two controlled race samples now follow picker row 0 (Micro) through variant
selection and live visibility, on both the initial DAT 0 course and the
two-arrow DAT 2 course. Their data is recorded in the live race section below;
the 104-resource pipeline statuses remain unchanged.

This tracked matrix is generated from the fresh schema-9 report at `analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The optional picker camera applies the traced 8.8 matrix conversion, fixed-point vertex transform, and `FUN_004156c0` mode-2 viewport clipping at viewer-chosen centered offsets. The integer preview then applies recovered edge/span and UV stepping, and resolves a 2× RGB565 sample buffer through the traced mode-2 compositor; pipeline passes do not establish native-appearance compatibility or the runtime's picker offsets. A graphics-free port of the native visibility-grid-to-row-run builder passes synthetic regressions, and a hash-pinned metadata audit decodes all 50 table candidates with their static cell/span meanings resolved. Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while keeping the selected vehicle resource fixed. Process-memory probes match all sampled texture buffers from picker rows 0–7 to variant 8 and byte-match the source face selector and component-group sequences to the live-array prefixes. Each live face count equals source faces plus 52 generated faces; pointer spacing yields a 52-byte live face-record stride across all rows. These checks do not compare vertices, corners, UVs, colors, or the generated suffix. In the eight-row picker cycles, all renderer masks are `0x6`, all 240 row-run flags per row are zero, and no preview runs are suppressed. Race-memory probes read live row-pointer arrays, parallel run-count arrays, and masks. Initial/desert samples report 122/90 runs; the two-arrow DAT 2 course reports 121 runs at both 9.52s and 11.14s. These stable race samples have mask `0x6`, flags 0/1, and no suppressed runs; course-map pointers remain unlinked to the shared visibility-map builder.

## Focused runtime selection, picker pose, and visibility checks

Isolated run `20261102T183755Z-1141251` passed the private-Xvfb isolation
smoke. The post-run repository and mounted-media EXE hashes both match
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; DAT
hashes both match
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
bounded runner ended at its configured timeout (Wine status 124). At each
scheduled capture, process memory was sampled after the screenshot file
stabilized, so the image and angle are close samples rather than frame-locked.

The probe reads the live row at the embedded picker child `+0x1820`, selects
the corresponding renderer at `child + 0x1894 + row * 0x2e8`, then follows the
renderer descriptor table at `+0x50`. It hashes each live indexed sample and
compares its bytes with all 13 variants for that model row. The full texture
set has a common exact match at variant 8 for each capture:

| Capture | Label / row | DAT variant 8 | Texture samples | Raw angle → modulo 360 | Picker mask | Row runs / suppressed | Screenshot SHA-256 |
| ---: | --- | ---: | ---: | ---: | ---: | --- | --- |
| 38s | Micro / 0 | 274 | 8/8 exact | 238° → 238° | `0x6` | 240 / 0 | `aa7d694e9d9960fb8ae2d4fa96ebfccf0fb3eb05b774fee67664227665a53fd3` |
| 41s | Kleinwagen / 1 | 287 | 8/8 exact | 348° → 348° | `0x6` | 240 / 0 | `30cf026343c756bf77ef69b5c23a85c66b994a9ee0630084546220f5c9d8f1c2` |
| 45s | Straßenkreuzer / 2 | 261 | 7/7 exact | 502° → 142° | `0x6` | 240 / 0 | `8b181f15647a3f70ff38f1e191257d6d4da2a454659bc982f59477a0147aea65` |
| 49s | Straßenkreuzer / 2 | 261 | 7/7 exact | 664° → 304° | `0x6` | 240 / 0 | `6515580ae6397b065a7607b803e34cfdfb8b2d143516beabbc2e715773acace9` |

Each row-run table had 240 readable pointers, every record flag was zero, and
the `0x6` mask suppressed zero records in all four picker samples. This is
picker-only evidence. A separate race probe below reads the live race arrays and
reports a course-correlated table change; the DAT-to-view-map pointer remains
unobserved. The probe report contains live
addresses, sample hashes, and match sets, but no raw texture sample bytes. Its
SHA-256 is `246455a328ab6eaabe460c3bae2a208fc8405a526d8c26b420aa9c41b83bb07d`; the
buffer-free file-access log SHA-256 is
`9bdb1bc856cbefaf642912635d05bda146bc4e36a3bb82c731577587578eaf08`.

The runtime selection check is independent of the silhouette projection
scores. On the same isolated row-0 and row-1 screenshots, the nearest unculled
10° viewer sweeps are 240° and 350° (each 2° from the sampled raw angle):

| Capture | Runtime angle | Candidate yaw | Variant 0 normalized / centered IoU | Variant 8 normalized / centered IoU | Variant 8 local fit |
| --- | ---: | ---: | ---: | ---: | --- |
| Micro / row 0 | 238° | 240° | 0.569296 / 0.573274 | 0.568595 / 0.571200 | 0.616182, scale 1.030, shift (+7, −3) px |
| Kleinwagen / row 1 | 348° | 350° | 0.661229 / 0.665811 | 0.647152 / 0.658062 | 0.672020, scale 1.035, shift (−2, 0) px |

The local fit uses a fixed yaw and an empirical screen transform. For Micro the
variant-8 fit improves from unit IoU `0.577510` to `0.616182`; for Kleinwagen
it improves from `0.660709` to `0.672020`. The row-0/1 near-pose shape and
centered comparisons slightly favor variant 0, while the live material sample
bytes identify variant 8. This difference points to unresolved projection,
scale, visibility, lighting, or rasterization effects. It is not a reason to
change the 104-resource render path.

A separate row-2 pose run (`20261102T181754Z-1136256`) sampled runtime angles
114° and 286° near its 45s and 49s screenshots. Two-degree sweeps refined the
nearest candidates to 112° and 284°; at those poses variant 8 captured-scale
IoU is `0.624940` / `0.532227`, compared with variant 0 at `0.624276` /
`0.521718`. A fixed-yaw variant-8 local fit reaches `0.645512` (112°, scale
0.970, shift −3,+2 px) and `0.578682` (284°, scale 0.910, shift −9,+1 px).
The second improvement is `+0.062373` over unit projection. These are bounded
silhouette fits; they do not compare textured pixels or establish native
camera parameters.

The review image
`analysis/raw/mcr06-picker-runtime-pose-fit-review-20261102.png` has SHA-256
`0f285f79a8fa1dc1e9089c47cdab741ba6a733c8e284edc09916f98975e497b0`. It
shows row-2 original silhouettes, variants 0 and 8 at unit pose, and the
variant-8 bounded fit. Its material result comes from the separate row-2 probe
run, as captioned. Reports and comparison images stay under ignored
`analysis/raw/`.

## Eight-row runtime selection and picker projection review

Isolated run `20261102T193133Z-1152911` passed the private-Xvfb smoke and
canonical EXE/DAT hash checks. It captured one visible picker state for each
row 0–7 and sampled process memory after each scheduled screenshot stabilized.
The run ended at its configured timeout (Wine status 124). The row/angle and
material report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json`;
the buffer-free DAT read summary has trace SHA-256
`a574bc439b3675fb2b8cc78474a2c54dadc9c03573738e76fae6209497ddacff` and zero
failed reads.

For every capture, the process row at picker child `+0x1820` matches the
visible localized label and row number. The probe follows that row's renderer
descriptor table at `+0x50`, reads each indexed sample pointer, and compares
the bytes with all 13 DAT variants for that model. Each complete sample set
uniquely matches variant 8:

| Row / label | DAT variant 8 | Exact textures | Runtime angle (raw → modulo 360) | Picker row runs / mask-suppressed |
| --- | ---: | ---: | ---: | --- |
| 0 / Micro | 274 | 8/8 | 236° → 236° | 240/240, flags 0, mask `0x6`, 0 |
| 1 / Kleinwagen | 287 | 8/8 | 350° → 350° | 240/240, flags 0, mask `0x6`, 0 |
| 2 / Straßenkreuzer | 261 | 7/7 | 512° → 152° | 240/240, flags 0, mask `0x6`, 0 |
| 3 / Kleinlaster | 300 | 8/8 | 672° → 312° | 240/240, flags 0, mask `0x6`, 0 |
| 4 / Transporter | 313 | 7/7 | 830° → 110° | 240/240, flags 0, mask `0x6`, 0 |
| 5 / Multi | 352 | 5/5 | 992° → 272° | 240/240, flags 0, mask `0x6`, 0 |
| 6 / Meloreas | 326 | 8/8 | 1170° → 90° | 240/240, flags 0, mask `0x6`, 0 |
| 7 / Hengst | 339 | 5/5 | 1316° → 236° | 240/240, flags 0, mask `0x6`, 0 |

The screenshot hashes and per-buffer hashes are retained in the ignored probe
report. The visible row labels come from the picker screenshots and pinned
MCR-04 text-row mapping; the selected row itself is read from process memory.
The screen and memory samples are near-synchronous, not frame-locked.

Each original screenshot was compared with its own row's variant-0 and
variant-8 viewer sweeps, centered on the sampled runtime angle. The nearest
pose-window normalized shape IoU and a bounded variant-8 scale/translation fit
are:

| Row / label | Runtime yaw | Variant-0 / variant-8 sweep yaw | Shape IoU, v0 / v8 | Variant-8 unit → fitted IoU (delta) |
| --- | ---: | ---: | ---: | ---: |
| 0 / Micro | 236° | 240° / 240° | 0.589980 / 0.589092 | 0.594539 → 0.634365 (+0.039826) |
| 1 / Kleinwagen | 350° | 350° / 350° | 0.679132 / 0.665952 | 0.661115 → 0.687460 (+0.026345) |
| 2 / Straßenkreuzer | 152° | 150° / 150° | 0.654114 / 0.667543 | 0.652353 → 0.686567 (+0.034214) |
| 3 / Kleinlaster | 312° | 310° / 312° | 0.649858 / 0.654615 | 0.603202 → 0.680303 (+0.077102) |
| 4 / Transporter | 110° | 108° / 108° | 0.745944 / 0.745673 | 0.710470 → 0.764862 (+0.054392) |
| 5 / Multi | 272° | 272° / 270° | 0.583133 / 0.576604 | 0.558111 → 0.615549 (+0.057438) |
| 6 / Meloreas | 90° | 90° / 90° | 0.397538 / 0.398144 | 0.392572 → 0.445963 (+0.053391) |
| 7 / Hengst | 236° | 240° / 240° | 0.534789 / 0.538047 | 0.521240 → 0.544079 (+0.022839) |

Rows 0, 1, 2, 6, and 7 use the available 10° viewer sweeps; rows 3–5 use
focused 2° captures spanning ±2° around their sampled poses. The fit searches
uniform scale 0.75–1.25 by 0.01 and translation ±8 pixels, within the nearest
pose window. Its improvements are empirical screen-space silhouette fits,
not recovered camera parameters. The unadjusted nearest-pose comparison favors
variant 0 slightly for rows 0, 1, 4, and 5; direct material bytes still match
variant 8 on every row. The full 104-resource original-image status stays
`NOT_COMPARED`; all viewer stages remain 104/104 `PASS`. The per-resource
course visibility stage remains `NOT_APPLIED`.

The all-row original screenshots and their direct material matches are shown
in `analysis/raw/mcr06-picker-runtime-row-matrix-20261102.png`. The focused
pose overlays for the newly sampled rows 3–5 are in
`analysis/raw/mcr06-runtime-projection-review-rows3-5-20261102.png`. Both are
generated from the ignored run and score outputs; neither is a textured pixel
comparison.

The all-row projection overlay
`analysis/raw/mcr06-picker-runtime-projection-all-rows-20261102.png` has
SHA-256 `7bc325ce4fb1e238dc76885e80599c94fb5d4810f47d06daaf7f6f2169f87fea`.
It shows each original picker silhouette next to the selected-row variant-8
bounded fit and prints the unit-to-fit IoU delta. Recreate it from the
hash-checked probe report and score outputs with:

```bash
python3 analysis/scripts/render_mcr06_picker_runtime_projection_all_rows.py \
  --probe-json analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json \
  --output analysis/raw/mcr06-picker-runtime-projection-all-rows-20261102.png
```

This remains a silhouette diagnostic; it does not claim textured-pixel parity.

### Direct runtime face metadata and refined Multi picker pose

Isolated run `20261102T211925Z-1176495` passed the private-Xvfb smoke and
post-run checks for the pinned repository and mounted EXE/DAT. Its eight
screenshots visually show the matching localized picker labels, and each live
selected-row value agrees with that row. The renderer's complete live texture
buffers uniquely match DAT variant 8 for all rows. Report SHA-256:
`4519d76b4ccf9c5361fc34ab8c26dbc58a8f359ecb99fa4021e4910eebd3cb78`.
The bounded audit report SHA-256 is
`75e5129290d959b507124d64c97eaec2f4282f11dca2d205800443ff0e20f8eb`.

For the source DAT variant-8 face count, the probe compared source face byte
`+28` against live 52-byte face-record byte `+0x2c`, and compared each
post-texture group byte against the live per-face group array. Both sequences
match exactly in the live prefix for all eight selected rows:

| Row / label | DAT | Source faces | Live faces | Source selector prefix | Source group prefix | Live record stride |
| --- | ---: | ---: | ---: | --- | --- | ---: |
| 0 / Micro | 274 | 132 | 184 | exact | exact | 52 bytes |
| 1 / Kleinwagen | 287 | 247 | 299 | exact | exact | 52 bytes |
| 2 / Straßenkreuzer | 261 | 266 | 318 | exact | exact | 52 bytes |
| 3 / Kleinlaster | 300 | 295 | 347 | exact | exact | 52 bytes |
| 4 / Transporter | 313 | 132 | 184 | exact | exact | 52 bytes |
| 5 / Multi | 352 | 264 | 316 | exact | exact | 52 bytes |
| 6 / Meloreas | 326 | 249 | 301 | exact | exact | 52 bytes |
| 7 / Hengst | 339 | 180 | 232 | exact | exact | 52 bytes |

For each row, the live face-flags pointer is `live_face_count × 52` bytes
after the live face-table pointer. This pointer spacing and exact metadata
prefix establish that the source face metadata appears in the same order in
the live arrays. The additional 52 records are count-consistent with the
generated four-wheel assembly; their contents and order were not compared.
The probe stores hashes and mismatch indices only; it does not serialize raw
game-memory bytes. The screenshot contact sheet
`analysis/raw/runtime-traces/mcr03/followup/20261102T211925Z-1176495/picker-row-matrix.png`
has SHA-256 `c705969d3aeb99f9e33c1c0a4e610a935b2459756c177835a4399cf69d710d00`.

The same run captured Multi / row 5 at live angle 256°. A focused two-degree
sweep finds its best nearby silhouette at viewer yaw 228° (live angle minus
28°): normalized IoU `0.860231`, unit pixel-scale IoU `0.750415`, and bounded
screen-fit IoU `0.861749` at scale `1.000` and translation `(-4, 0)` pixels.
At the exact 256° viewer yaw, unit IoU is `0.542791` and the bounded fit is
`0.569803`. A second isolated Multi capture at live angle 272° yields best
viewer yaw 244° (also minus 28°), unit IoU `0.743745`, and bounded fit IoU
`0.816766` at scale `0.990` and the same `(-4, 0)` translation. The two
two-degree refinements therefore repeat the measured angle offset and improve
the same reference silhouettes. This is an empirical pose relationship, not
proof that the field is consumed as a direct yaw or that this offset is a
native rule: screenshots and process reads are near-synchronous, not
frame-locked, and the comparison uses binary silhouettes only. The two-sample
overlay is retained at
`analysis/raw/runtime-traces/mcr03/followup/20261102T211925Z-1176495/multi-angle-offset-two-captures.png`.

An additional Micro timeline run sampled the same race car at 106, 109, 112,
115, and 117 seconds. The car ROI changed by zero pixels between sampled
frames; viewport differences were confined to HUD/start-light content. This
records no visible car movement in those sampled frames, without establishing
why. A separate attempted desert sequence (`20261102T210729Z-1174687`) stayed
on the main menu and produced no renderer sample; it is excluded from all
vehicle and visibility conclusions. The probe now records expected label and
row as a selection attempt until the screenshot visibly confirms the UI.

These updates do not change the schema-9 matrix: all 14 required viewer stages
remain 104/104 `PASS`, all 104 reference statuses remain `NOT_COMPARED`, and
all 104 course-visibility states remain `NOT_APPLIED`.

### Live race renderer row-runs by course

The targeted isolated probe reads the row-pointer array at renderer `+0x29c`,
the parallel per-row run-word-count array at `+0x2a0`, and the active mask at
`+0x2a4`. Four row-2 race samples match all seven live material buffers to DAT
261 variant 8. Two row-0 Micro samples match all eight buffers to DAT 274
variant 8. The native setup stores the array pointers at VAs `0x4137b4` and
`0x4137c3`, then loads each row's count and record pointer at VAs
`0x4137fd`–`0x41380e`. See the detailed
[race renderer evidence](mcr-06-vehicle-appearance.md#2026-11-02-live-race-renderer-and-course-row-run-comparison).

| Course | Race clock | Vehicle | Course DAT read | Mode / height | Rows / runs | Flags | Mask / suppressed |
| --- | ---: | --- | --- | --- | --- | --- | --- |
| Initial green/hillside | 8.00s | DAT 261, variant 8 | DAT 0, 3,088,384 bytes | 1 / 36 | 36 / 122 | 0: 55; 1: 67 | `0x6` / 0 |
| Initial green/hillside with Micro row 0 | 8.62s | DAT 274, variant 8 | DAT 0, 3,088,384 bytes | 1 / 30 | 30 / 46 | 0: 30; 1: 16 | `0x6` / 0 |
| Desert after one arrow step | 7.67s | DAT 261, variant 8 | DAT 1, 4,026,544 bytes | 1 / 36 | 36 / 90 | 0: 45; 1: 45 | `0x6` / 0 |
| Course after two arrow steps | 9.52s | DAT 261, variant 8 | DAT 2, 3,430,440 bytes | 1 / 36 | 36 / 121 | 0: 54; 1: 67 | `0x6` / 0 |
| Two-arrow repeat with earlier confirmation | 11.14s | DAT 261, variant 8 | DAT 2, 3,430,440 bytes | 1 / 36 | 36 / 121 | 0: 54; 1: 67 | `0x6` / 0 |
| Two-arrow course with Micro row 0 | 11.50s | DAT 274, variant 8 | DAT 2, 3,430,440 bytes | 1 / 30 | 30 / 45 | 0: 30; 1: 15 | `0x6` / 0 |

The four stable row-2 samples show race clocks 8.00s, 7.67s, 9.52s, and 11.14s;
each has 36 readable rows and no invalid row records. The two row-0 Micro
samples show 8.62s and 11.50s, each with 30 readable rows and no invalid
records. The repeated DAT 2 row-2 sample retains the same 121 runs and flag
frequencies as the 9.52s capture. The initial course is now sampled with both
DAT 261 / row 2 and DAT 274 / row 0 selected: both runs fully read course DAT
0, while the selected car resources and row tables differ. Their clocks and
projected geometry are not frame-matched, so the 122 versus 46 runs do not
isolate a vehicle-only cause. All six race samples have mask `0x6`, flags 0/1,
and zero suppressed runs. The DAT-to-view-map input remains unlinked. An
earlier two-arrow sample at 6.38s had 36 invalid row records and a transient
`0x7` mask; it is excluded. The per-resource viewer course-mask stage remains
`NOT_APPLIED` for all 104 rows; this live-game evidence does not change the
matrix pipeline.

The stable memory reports are in ignored run directories
`20261102T191339Z-1149190`, `20261102T192245Z-1151247`,
`20261102T195154Z-1157612`, and `20261102T200859Z-1160680`. Their DAT trace
summaries report zero failed reads
and SHA-256 values
`110858a18ed18d1c6fc22edafb2e4443ceca6c740fae025d6d550e04d03104f7`,
`959eebac38d22ad785bc2e4061f765ef81936bc677eb8ed1899bfd1c543166dc`,
`0064ec6ae1792c044061bbd1be4f04917aa2763839d7e6a4c562a0cc79bf7`, and
`9e04631205f55c304fa7a6590c1cb4f5fa818d266d644efea88200bc2a9aaa85`.
The visible course-context sheet is
`analysis/raw/mcr06-race-course-visibility-context-20261102.png` with SHA-256
`3ddf13cdbba57beb51daa03e43376bf35e5ddd13bd1ed6a1251de052e7fa9876`. It uses
the exact screenshots from the three memory runs; they are separate isolated
captures and are not pixel-matched.

The controlled Micro sample is run `20261102T204404Z-1169334`. Two left-arrow
selections from the captured default row 2 show Micro / row 0 in the picker;
the 90s screen includes the model label but has an incomplete black backdrop,
so it is not used for projection scoring. At 118s (HUD 11.50s), the selected
race renderer's eight indexed texture samples match variant 8 for DAT IDs
266–278. Its mode-1 buffer has 30 readable rows and 45 runs (flag 0: 30, flag
1: 15), with mask `0x6` and zero suppressed runs. The run fully reads course
DAT 2 (3,430,440 bytes) and first-reads DAT 274 (37,064 unique bytes), along
with preload DAT 287. The buffer-free read summary reports zero failed reads
and trace SHA-256
`d0e6fa7a5a5f6b6604daa2ea2c0faa01e9199b5ec548030dde7941ade054f9f2`.

The manual's configuration example labels Up as Gas, and the private X11
helper confirms a 3s Up hold reached the focused game window at runner second
114. The active profile mapping was not independently read from the game's
controls UI. Pixel comparison against the same-run 112s frame finds zero
changed pixels in the car ROI `(270,180)-(390,260)` at 115s during the hold,
118s after release, and 119s. The whole 640×460 game viewport differs by
676/659/665 pixels at those times, confined to the HUD/start-light region;
the sample therefore shows no visible car movement in this sequence without
proving whether the game applied the input. The pixel-difference report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/micro-up-hold-pixel-comparison.json`
(SHA-256
`b219089ab1e7b3eec3d1c4d2be04498380c7106518467743e031f094745abae2`). The
race-memory report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/runtime-race-renderer-visibility-probe.json`
(SHA-256
`2016f7aa2f7c62836f7e04c80d9f5b58323a5b7d05937d0b9b50e814b4326fd1`).

## Aggregate results

- Matrix shape: 8 models × 13 variants = 104 rows.
- Required viewer stages (geometry, texture decode, pixel conversion, UV addressing, material binding, texture application, component-group metadata, generated wheel geometry, integer scanline render, native viewport clipping, GPU upload, and visible geometry): Geometry 104/104 `PASS`; Texture decode 104/104 `PASS`; Pixel conversion 104/104 `PASS`; UV addressing 104/104 `PASS`; Material binding 104/104 `PASS`; Texture application 104/104 `PASS`; Component-group metadata 104/104 `PASS`; Wheel geometry 104/104 `PASS`; GPU draw 104/104 `PASS`; Visible geometry 104/104 `PASS`; Integer scanline render 104/104 `PASS`; Native viewport clipping 104/104 `PASS`.
- Generated wheel geometry: 104/104 `PASS`, with four groups, 64 generated vertices, and 52 generated faces per resource. Wheel cap UV mapping: 104/104 `PASS`; pinned executable material binding: 104/104 `PASS`. The embedded palette and indexed texture are read from the ignored local executable by hash and are not stored in Git. Angle bytes are traced to steering on wheel groups 1-2 and spin on all four groups; the viewer exposes byte-stepped diagnostic poses, while batch captures retain the zero-angle baseline. Live vehicle values and matched nonzero-angle projection remain unverified.
- Native course visibility masks: the per-resource viewer stage remains `NOT_APPLIED` for all 104 resources. Synthetic regressions cover the bounded grid-to-row-run helper; the metadata-only audit decoded all 50 candidate IDs (551,660 cells and 1,821,529 terminated span records) with no bounds or terminator failures. All eight sampled picker renderers have mask `0x6`, 240/240 row-run records, all flags zero, and zero suppressed rows. Four row-2 live race samples match DAT 261 variant 8: DAT 0/1/2 report 122/90/121 runs at 8.00/7.67/9.52s, with a second DAT 2 sample at 11.14s repeating 121 runs. Two row-0 Micro samples match DAT 274 variant 8 on DAT 0 and DAT 2, with 46 runs at 8.62s and 45 at 11.50s. All six have mask `0x6`, flags 0/1, and zero suppressed runs. The paired DAT 0 samples differ in vehicle row counts and race phase, so they do not establish a vehicle-only visibility cause. The DAT-to-view-map input and selector pair remain unobserved.
- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The 8.8 coefficient conversion matches `FUN_004255d0`; the fixed-point body transform and mode-2 viewport clipping are applied. Eight runtime angle values are now observed near scheduled screenshots; frame-exact screenshot synchronization, native offsets, lighting, DAT-to-view-map linkage, and mask-suppressing race spans remain unmatched.
- Original-image comparison: 104/104 `NOT_COMPARED`; the eight-row silhouette diagnostics below quantify captured scale and a shared translation fit. New row-0/1 comparisons score the nearest runtime poses from 10° sweeps, and row-2 comparisons use 2° yaw windows centered within 2° of runtime angle samples. The bounded fits improve silhouette IoU but still do not match texture colors, lighting, gameplay visibility, rasterization, or final pixel parity.
- Color-only candidate ranking from `analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/variant-color-ranking.json`: variant 8 ranked first in 30/32 hue-histogram comparisons (Micro 4/4; Kleinwagen 2/4 (variant 12 leads 2); Straßenkreuzer 4/4; Kleinlaster 4/4; Transporter 4/4; Multi 4/4; Meloreas 4/4; Hengst 4/4). The histogram is candidate evidence; the later direct live material-buffer comparison confirms variant 8 across rows 0–7. Neither result establishes full appearance parity.

## Isolated picker row cycle and startup DAT reads

The path-filtered trace from isolated run `20261102T135021Z-1083342` records one complete read of each model's variant-8 resource. The run captured the eight picker rows in one cycle. Labels were read visually from the private-Xvfb screenshots; model-row associations use the pinned MCR-04 label table and are not live memory reads. The DAT ID-to-model/variant association comes from the static MCR-04 table mapping. The eight model-resource first reads occur consecutively in row order at distinct-resource ordinals 42–49, all from PID 165 between 10:51:12.848448 and 10:51:12.857003. In the pinned setup/preload path, a loop uses a child `+0x16cc` index through eight 108-byte table records and reads each record's `+0x10` selector before mapping it to a DAT ID. The observed read order matches that loop and supports variant 8 being loaded for each row update in this run. It is preload evidence, not the live displayed row or proof of the resource submitted by the renderer.

No DAT resource in the visibility-selector candidate set (IDs 0–39 and 41–50) was read during this picker cycle. The pinned type-0 scene path conditionally calls `FUN_0044c0c0` from `FUN_00423c50`, but Ghidra cannot resolve whether the picker path reaches that helper because indirect call targets are missing. The absent reads do not prove the picker skips visibility; its selected row-run map and applied group mask remain unknown.

| Capture | Visible picker label | Model row from the pinned label table | Screenshot SHA-256 |
| ---: | --- | ---: | --- |
| 52s | Kleinwagen | 1 | `1a1987a878bd6256b98b6ca1b5885220c4a197f22dc2fe7222156bf04807d910` |
| 56s | Straßenkreuzer | 2 | `9afc8ba7daf57116b4301aa663110ed1a5daf6ef469f30af8542e23ae816d33a` |
| 60s | Kleinlaster | 3 | `81123bbe11a59b90edacec439f58c79101bd139b48b78d1ce7a4123379907717` |
| 64s | Transporter | 4 | `0f377e8908f943bbc19779fc2ce0a67164c9a1f28ee45361e5843d8d43e5bd9a` |
| 68s | Multi | 5 | `ed23deeb0548adb8592c0628e7379fc00ca4e184fb1cb2f8bfe2eaa17db9fd95` |
| 72s | Meloreas | 6 | `63c934c8e85a5187a61c29975a8a833cf8fe4a9ed243b0b3d8a3bae7ac794905` |
| 76s | Hengst | 7 | `88750319747ab8b4ac2e91df596e425eb2bf4a7af8551597097a18af1f613038` |
| 80s | Micro | 0 | `0223817d0da39e1130ad78f08ed431711b669d13586deddc98872344b8240bb1` |

| Model | Model row | DAT ID | Variant | First-read ordinal / time / PID | Archive offset | Length | Read bytes | Unique bytes | Read calls |
| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| Micro | 0 | 274 | 8 | 42 / 10:51:12.848448 / 165 | 306155910 | 37064 | 37064 | 37064 | 1 |
| Kleinwagen | 1 | 287 | 8 | 43 / 10:51:12.849585 / 165 | 306706438 | 45651 | 45651 | 45651 | 1 |
| Straßenkreuzer | 2 | 261 | 8 | 44 / 10:51:12.850739 / 165 | 305668548 | 38170 | 38170 | 38170 | 1 |
| Kleinlaster | 3 | 300 | 8 | 45 / 10:51:12.852192 / 165 | 307265341 | 41331 | 41331 | 41331 | 1 |
| Transporter | 4 | 313 | 8 | 46 / 10:51:12.853368 / 165 | 307752028 | 35004 | 35004 | 35004 | 1 |
| Multi | 5 | 352 | 8 | 47 / 10:51:12.854458 / 165 | 309588429 | 40140 | 40140 | 40140 | 1 |
| Meloreas | 6 | 326 | 8 | 48 / 10:51:12.855555 / 165 | 308446768 | 64965 | 64965 | 64965 | 1 |
| Hengst | 7 | 339 | 8 | 49 / 10:51:12.857003 / 165 | 309076649 | 38132 | 38132 | 38132 | 1 |

Trace SHA-256: `1f33f68c86e4de99faa5ba0ca4eaf710b783a9df25aa008f908a04a45ac1f0f1`. The trace contains no read buffer contents; the summarized report is `analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/dat-read-summary.json` under ignored `analysis/raw/`.

## Runtime picker row and projection sample

Isolated run `20261102T175204Z-1130935` passed the private-Xvfb smoke, verified the pinned EXE/DAT hashes, and ended at the configured timeout (Wine status 124). Its buffer-free file-access trace SHA-256 is `96eab4ddc3a708a46727cd21d54aa00e7058363ac8cf398ccc2908c6c01c3aa0`. Process memory identifies the embedded preview child at `root + 0x5fc8`; its `+0x1820` values are `0, 1, 2, 2` across the visible labels `Micro`, `Kleinwagen`, `Straßenkreuzer`, `Straßenkreuzer`. Its `+0x16cc` stays 0 during those same captures, so it is not the visible current-row field. The `+0x16c8` table pointer is `0x256364`, with selectors `[8, 1, 2, 3, 4, 5, 6, 7]`; their binding to the submitted renderer remains unresolved.

The renderer selected by `child + 0x1894 + row * 0x2e8` has row-specific `+0x3c` values `0x02245c1c`, `0x02260274`, and `0x0227733c` for rows 0–2. Static `FUN_00413e40` consumes `+0x3c` as the face-table pointer and consults the per-face flag array at `+0x4c` during its orientation/culling decision. This confirms a face-visibility path for the selected geometry. It does not identify whether course candidates DAT 0/1/2 reach the row-run helper or what group mask is applied.

The raw `+0x1824` angle values are integer degrees: `192`, `310`, `460`, and `592` (modulo 360: `192`, `310`, `100`, `232`). The source JSON's `angle_1824_degrees` float was mistakenly formatted; use the recorded raw bits. At the nearest 10-degree viewer yaw, normalized silhouette IoU for variant 0/8 is `0.691124/0.694621` for Kleinwagen at 310 degrees and `0.439801/0.470193` for Straßenkreuzer at 230 degrees. Independently best-fit yaws are 280 degrees for both Kleinwagen candidates (`0.776580/0.783827`) and 190 degrees for both Straßenkreuzer candidates (`0.822372/0.830536`). Those are shape diagnostics with unmatched lighting, visibility, exact frame timing, and placement; they are not pixel comparisons. The row-matched review image is `analysis/raw/mcr06-picker-focus-review-20261102.png` under ignored `analysis/raw/`.

The per-resource stage matrix below is unchanged: viewer pipeline stages remain 104/104 `PASS`, visibility masks remain 104 `NOT_APPLIED`, and original-image comparisons remain 104 `NOT_COMPARED`.

## Race-entry vehicle and course-dependent visibility-resource reads

The runs `20261102T154348Z-1104517` and `20261102T160102Z-1107036` use the pinned isolated headless runner. Each reads the complete 45,651-byte Kleinwagen row-1 variant-8 entry (DAT 287) twice; the submitted render pointer remains unsampled.

Across the same vehicle-selection sequence, advancing the course selector once changed the visible course preview and the sole fully read visibility-table candidate from DAT 0 to DAT 1; both runs fully read DAT 287 twice and show the yellow Kleinwagen at race start. This supports a course-dependent visibility-resource load. It still does not reveal the runtime selector pair, prove the row-run helper applied either payload, or identify the view-group mask. Visibility masks therefore remain `NOT_APPLIED` for all 104 viewer rows.

| Course choice | Vehicle resource loaded | Visibility candidate | First-read ordinal / time | Track screenshot SHA-256 | Race-start screenshot SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Initial course (green/hillside preview) | `DAT 287` / Kleinwagen variant 8 | `DAT 0` | 95 / 12:45:44.737691 | `7d6e445404989d399bc584c7dcf11ce1f1ad7b3b62ae04c2b017e69479005652` | `5e6c3ecb30a32b7a9d8cbddf035c53ceaa44c502decc3c75d8622f45e5398d9f` |
| One next-arrow step (desert preview) | `DAT 287` / Kleinwagen variant 8 | `DAT 1` | 97 / 13:03:01.549201 | `1aa509383a32ae7d7d913dff6cb99f1e9382aef11a95bc803253794dd3d19d09` | `06ec47ffdb66946d36184b6cca6abf1c3ddbc2c552498f6db151610f73ab1c6a` |

Buffer-free DAT trace SHA-256 values are `4a4148848deff453918de31040af49d88cc2557970b14f5c6f9e8dffd20ba074` (1233 reads) and `2230bc85f0b8da4f180018865690c3f00c8999286b96069ca308aba5af1b8d1a` (1245 reads). Full summaries are `analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/dat-read-summary.json` and `analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036/dat-read-summary.json` under ignored `analysis/raw/`.

## Runtime model selection across picker and race entry

In isolated run `20261102T161245Z-1109065`, the 84-second picker frame visibly labels the selected model `Straßenkreuzer` (model row 2). The same process reads the row-2 variant-8 resource DAT 261 fully twice, while Kleinwagen DAT 287 is read once. Its second full DAT 261 read starts at `13:14:42.859039`, 0.113 seconds after the final track-confirm click at `13:14:42.746131`; the 115-second race-start capture shows the selected yellow Straßenkreuzer. The neighboring first-read order is DAT 287 ordinal 43, then DAT 261 ordinal 44. This strongly supports DAT 261 / row 2 / variant 8 being loaded for the race vehicle, but the submitted render pointer remains unsampled.

The initial-course run retains visibility candidate DAT 0, and the same Straßenkreuzer selected with one course-arrow step loads candidate DAT 1. Both runs read all of DAT 261 twice and DAT 287 once; the DAT 261 rereads begin 0.113s and 0.231s after their final confirmation clicks, followed 0.047s and 0.079s later by the selected course map. Together with the Kleinwagen DAT 287 / candidate DAT 0-to-DAT 1 pair, these four runs separate vehicle-resource choice from course-dependent visibility-resource loading. They still do not prove the row-run helper applied either map or identify the active group mask.

| Straßenkreuzer course choice | Complete vehicle reads | Visibility candidate first read |
| --- | --- | --- |
| Initial course | `DAT 261` ×2; `DAT 287` ×1 | `DAT 0` / ordinal 95 at `13:14:42.906353` (0.047s after DAT 261 reread) |
| One next-arrow step (desert) | `DAT 261` ×2; `DAT 287` ×1 | `DAT 1` / ordinal 97 at `13:30:44.871383` (0.079s after DAT 261 reread) |

| Capture | Visually observed screen | Screenshot SHA-256 |
| ---: | --- | --- |
| 84s | Straßenkreuzer | `e1e19403cc77b6b34dff0eab8b16adcdd69fac8e6648be5eb165222d19d1f51f` |
| 95s | Track selection | `4f381c4a4a67cb610e70d369c57954da0abbc35d78df0c4db56f78996d85fa92` |
| 101s | Track selection after one next-arrow click | `b06a36a3fb3a751c7521941a81e6172947b7bb3acc659474cfc348784d7c9278` |
| 115s | Race start | `030e6ed370323bab7a13e054d442679d4d55ffc3cd82525935762edd5862af3a` |
| 118s | Race start | `a7ce40c7347274535d11cf8a8fcca26d79fafef1c5c7f867a420ababd3e41532` |

Against the 84-second picker capture (SHA-256 `e1e19403cc77b6b34dff0eab8b16adcdd69fac8e6648be5eb165222d19d1f51f`), normalized silhouettes rank model-2 variants 0 and 8 almost evenly at 0.790159 and 0.788671; normalized shape alone does not distinguish them. At captured viewer scale after bounding-box centering, variant 8 scores 0.779269, versus 0.293905 for variant 0. The full DAT 261 reread and pixel-scale comparison both support variant 8, while the render pointer is still unsampled.

The variant-8 unit projection at yaw 120 scores 0.766535. A local fit within ±10° and the recorded scale/translation grid reaches 0.805068 (Δ+0.038533) at yaw 120°, scale 1.005, and shift (+5,+0) pixels. This is a single-image silhouette calibration; it does not recover native screen parameters or establish texture, lighting, visibility, or pixel parity.

Buffer-free trace SHA-256 values are `7ede2e4d1fab9d50dba93c10aea6da704c4c21125a067e854e44858b6a97a6d3` (1238 reads) and `75f7129e1cc4565fe83593ba87775b781696564e1557fc831a63736bd5ce47cb` (1250 reads); both contain zero failed reads. Their summaries are `analysis/raw/runtime-traces/mcr03/followup/20261102T161245Z-1109065/dat-read-summary.json` and `analysis/raw/runtime-traces/mcr03/followup/20261102T162846Z-1111593/dat-read-summary.json` under ignored `analysis/raw/`; they retain per-resource read timestamps and offsets without syscall buffers.

## Picker model, variant candidate, and projection review

Runtime labels map to model rows through the pinned MCR-04 text table. The picker setup/preload loop indexes eight 108-byte table records through child `+0x16cc` and reads each record's `+0x10` model/variant selector. In the isolated run, the eight corresponding variant-8 DAT payloads are the final eight distinct first-read resources, consecutively in the same row order. This supports variant-8 preload for each row. A later memory sample observes the live row separately at child `+0x1820` and identifies the selected preview renderer and face-table pointer, but does not map the pointer to a DAT variant. Color ranking independently places variant 8 first in 30/32 comparisons, with the Kleinwagen 8/12 split noted above.

A focused 2-degree sweep samples 11 yaws within ±10° of each model's prior 10-degree candidate. Mean normalized silhouette IoU is 0.775730 with projected-winding culling off and 0.785714 on. Culling-on wins 6 rows and loses 2; this local search does not establish a global best angle or native visibility. The scores also do not compare screen scale, position, lighting, occlusion, or pixels.

| Model | Row | Original capture | Variant-8 color rank | Best yaw, culling off | Silhouette IoU, off | Best yaw, culling on | Silhouette IoU, on | Δ IoU (on-off) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Micro | 0 | 80s | 8: 4/4 | 198° | 0.851318 | 198° | 0.880623 | +0.029305 |
| Kleinwagen | 1 | 52s | 8: 2/4; 12: 2/4 | 164° | 0.785628 | 156° | 0.782195 | -0.003433 |
| Straßenkreuzer | 2 | 56s | 8: 4/4 | 316° | 0.792208 | 320° | 0.802714 | +0.010506 |
| Kleinlaster | 3 | 60s | 8: 4/4 | 118° | 0.706633 | 118° | 0.702805 | -0.003828 |
| Transporter | 4 | 64s | 8: 4/4 | 286° | 0.830999 | 280° | 0.846100 | +0.015101 |
| Multi | 5 | 68s | 8: 4/4 | 80° | 0.752149 | 80° | 0.772095 | +0.019946 |
| Meloreas | 6 | 72s | 8: 4/4 | 238° | 0.662405 | 240° | 0.669152 | +0.006747 |
| Hengst | 7 | 76s | 8: 4/4 | 38° | 0.824501 | 38° | 0.830027 | +0.005526 |

A second comparison keeps each candidate at its viewer-captured pixel scale and aligns only the silhouette bounding-box centers. It compares the original `(416, 242)–(584, 326)` thumbnail crop with the viewer `(0, 112)–(960, 912)` scene crop. Mean scale-preserving IoU is 0.774340 off / 0.783577 on (+0.009237); culling-on wins 7 and loses 1. Scale-preserving and normalized rankings select the same yaw for 3/8 rows. Original/viewer bounding-box width ratios range 0.975–1.009; height ratios range 0.953–1.000. The score removes translation; the reported center shifts show the correction needed to align each candidate with its original thumbnail, not recovered native renderer offsets.

| Model | Scale-preserving yaw, off / on | Scale-preserving IoU, off / on | Original/viewer bbox width ratio | Original/viewer bbox height ratio | Center correction Δx, Δy (px) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Micro | 198° / 198° | 0.840491 / 0.862710 | 0.985 / 0.985 | 0.980 / 0.980 | -2.5, -2.5 |
| Kleinwagen | 164° / 162° | 0.787430 / 0.785101 | 1.009 / 1.009 | 0.956 / 0.956 | -1.5, -1.0 |
| Straßenkreuzer | 318° / 320° | 0.793327 / 0.798077 | 1.000 / 1.000 | 0.953 / 0.953 | -9.0, -1.0 |
| Kleinlaster | 118° / 122° | 0.697914 / 0.698309 | 1.000 / 1.017 | 0.966 / 0.982 | +0.0, -4.0 |
| Transporter | 286° / 276° | 0.831508 / 0.839983 | 0.975 / 1.009 | 0.984 / 0.953 | -4.5, -3.5 |
| Multi | 78° / 76° | 0.748995 / 0.772608 | 1.000 / 1.032 | 1.000 / 1.000 | +0.0, +3.0 |
| Meloreas | 238° / 240° | 0.665504 / 0.676056 | 1.000 / 1.000 | 1.000 / 1.000 | -3.0, +1.0 |
| Hengst | 38° / 38° | 0.829550 / 0.835770 | 0.985 / 0.985 | 1.000 / 1.000 | -2.5, +5.0 |

### Shared picker projection fit (diagnostic)

A single uniform 2D fit across the eight original picker crops selects scale 1.0050 and center-relative translation (-2.0, +0.0) px. Mean silhouette IoU is 0.726777, compared with 0.711344 at the captured projection with no added fit (+0.015433); 7/8 rows improve. Per-row center alignment reaches 0.774340, which is a looser diagnostic because it permits a different translation for every vehicle. This fit is empirical and does not identify native viewport parameters, visibility, or pixel parity.

| Model | Shared-fit yaw | Shared-fit IoU | Individual-center IoU | Individual correction Δx, Δy (px) |
| --- | ---: | ---: | ---: | ---: |
| Micro | 196° | 0.788968 | 0.840491 | -2.5, -2.5 |
| Kleinwagen | 158° | 0.804141 | 0.787430 | -1.5, -1.0 |
| Straßenkreuzer | 316° | 0.743814 | 0.793327 | -9.0, -1.0 |
| Kleinlaster | 110° | 0.663163 | 0.697914 | +0.0, -4.0 |
| Transporter | 274° | 0.807992 | 0.831508 | -4.5, -3.5 |
| Multi | 80° | 0.700735 | 0.748995 | +0.0, +3.0 |
| Meloreas | 238° | 0.645730 | 0.665504 | -3.0, +1.0 |
| Hengst | 38° | 0.659674 | 0.829550 | -2.5, +5.0 |

## Per-resource matrix

Pipeline order: Geometry / Decode / Pixel / UV / Material / Apply / Groups / Wheel geometry / GPU / Visible / Integer scanline / Native viewport clipping. Group entries list `group_id:face_count` for every byte value present in that resource.

| Model | Variant | DAT | Vertices | Faces | Textured faces | Textures | Groups (face counts) | Pipeline | Wheels | Wheel UV | Wheel material | Visibility masks | Reference |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- | --- | --- | --- | --- | --- |
| Micro | 0 | 266 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 1 | 267 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 2 | 268 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 3 | 269 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 4 | 270 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 5 | 271 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 6 | 272 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 7 | 273 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 8 | 274 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 9 | 275 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 10 | 276 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 11 | 277 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Micro | 12 | 278 | 68 | 132 | 96 | 8 | 0:100, 1:16, 2:4, 3:12 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 0 | 279 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 1 | 280 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 2 | 281 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 3 | 282 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 4 | 283 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 5 | 284 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 6 | 285 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 7 | 286 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 8 | 287 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 9 | 288 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 10 | 289 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 11 | 290 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinwagen | 12 | 291 | 126 | 247 | 178 | 8 | 0:231, 1:5, 2:6, 3:5 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 0 | 253 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 1 | 254 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 2 | 255 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 3 | 256 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 4 | 257 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 5 | 258 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 6 | 259 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 7 | 260 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 8 | 261 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 9 | 262 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 10 | 263 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 11 | 264 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Straßenkreuzer | 12 | 265 | 134 | 266 | 204 | 7 | 0:258, 1:2, 2:4, 3:2 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 0 | 292 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 1 | 293 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 2 | 294 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 3 | 295 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 4 | 296 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 5 | 297 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 6 | 298 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 7 | 299 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 8 | 300 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 9 | 301 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 10 | 302 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 11 | 303 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Kleinlaster | 12 | 304 | 146 | 295 | 107 | 8 | 0:279, 1:10, 2:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 0 | 305 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 1 | 306 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 2 | 307 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 3 | 308 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 4 | 309 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 5 | 310 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 6 | 311 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 7 | 312 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 8 | 313 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 9 | 314 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 10 | 315 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 11 | 316 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Transporter | 12 | 317 | 68 | 132 | 86 | 7 | 0:102, 1:6, 2:6, 3:18 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 0 | 344 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 1 | 345 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 2 | 346 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 3 | 347 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 4 | 348 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 5 | 349 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 6 | 350 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 7 | 351 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 8 | 352 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 9 | 353 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 10 | 354 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 11 | 355 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Multi | 12 | 356 | 135 | 264 | 155 | 5 | 0:238, 1:12, 2:2, 3:6, 4:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 0 | 318 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 1 | 319 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 2 | 320 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 3 | 321 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 4 | 322 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 5 | 323 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 6 | 324 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 7 | 325 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 8 | 326 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 9 | 327 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 10 | 328 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 11 | 329 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Meloreas | 12 | 330 | 194 | 249 | 207 | 8 | 0:222, 1:11, 2:10, 3:6 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 0 | 331 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 1 | 332 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 2 | 333 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 3 | 334 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 4 | 335 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 5 | 336 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 6 | 337 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 7 | 338 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 8 | 339 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 9 | 340 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 10 | 341 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 11 | 342 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |
| Hengst | 12 | 343 | 156 | 180 | 102 | 5 | 0:160, 1:6, 2:4, 3:2, 4:8 | PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS / PASS | PASS (4/64/52) | PASS | PASS | NOT_APPLIED | NOT_COMPARED |

The mode-1 loader generates two 16-vertex front/rear wheel pairs using the header radii and width, then emits eight side quads, four tire-side triangles, and one cap quad per wheel. `FUN_00416470` selects the front/rear axle offsets and alternates lateral reflection. The same function applies field `+0x284` as steering to wheel group markers 1-2 and field `+0x288` as spin to all four markers; `FUN_00423c50` fills these fields from angle bytes in both type-0 render queues. The viewer steps those byte inputs through its geometric diagnostic but does not sample live game state. `FUN_00415ec0` maps the cap quad across the embedded 64×16 descriptor. The viewer reads its 16-entry palette and indexed pixels from the hash-pinned executable at file offset 397432 and binds them as a separate palette-backed layer. Live per-frame values, matched nonzero-angle projection, native lighting, and exact raster parity remain open.

The component-group byte is separate from the texture selector; canonical resources use group values 0–4. All 104 local PPM captures and the full report remain ignored under `analysis/raw/`. The isolated RGB565 masks describe one Wine 640×480×16 run. The picker preview applies the native fixed-point vertex transform and `FUN_004156c0` mode-2 clipping at viewer-centered offsets, then uses the recovered scanline edge and UV divisions, writes RGB565 pixels, and applies the mode-2 2× resolve before OpenGL upload. Native per-face orientation checks are traced, while the course row-run mask, runtime viewport offsets, exact lighting, and full geometry-byte match remain open. The process-memory probe directly matches the displayed row at `+0x1820`, its complete live texture set to variant 8, and the source face-selector/group sequences to the live array prefixes for rows 0–7; it does not compare vertices, corner indices, UVs, colors, or generated-face contents. Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while both runs load vehicle DAT 287. The selector pair and applied course group mask remain unknown. Protected remote validation is unavailable: the protected workflow is absent from `main`, GitHub reports no branch protection, environment, or self-hosted runner. The public Draft check is skipped by policy and is not counted as validation. See [reproduction and protected-CI status](../../docs/mcr-06-appearance-validation.md).
The 104 PPM captures in `analysis/raw/mcr06-native-all-variants-v26-angle-trace` are byte-identical to `analysis/raw/mcr06-native-all-variants-v25-native-viewport`.

## 2026-11-02 runtime picker angle calibration across all rows

An isolated follow-up filled the timing gap in the first Micro sample. Run
`20261102T223148Z-1193581` passed the private-Xvfb smoke, verified the mounted
ISO, and ended at the bounded 72-second Wine timeout (status 124). A 36-second
Micro capture warmed the selected-row/angle poll; its 38-second screenshot
then had a nearest 100-Hz angle sample 3.294 ms before the screenshot file
mtime. The closest poll is a memory/time sample, not a frame-presentation
timestamp. In the same run, all eight localized picker labels agreed with the
live row at child `+0x1820` and integer angle at `+0x1824`; each row's texture buffers matched variant 8, and
the source face-selector and component-group prefixes matched the live arrays.
The run report is ignored at
`analysis/raw/runtime-traces/mcr03/followup/20261102T223148Z-1193581/runtime-picker-material-visibility-probe.json`.
Its SHA-256 is
`d471833466b3b1d15071240f857f53b4929e02203b643539572423f47961bae0`; the EXE
and DAT repository and mounted-media hashes match the pinned build.

The projection calibration pairs the near-time angle with a three-frame,
two-degree viewer sweep for the same model/variant. `pose_angle` and
`yaw_radius=0` score the exact measured input angle, holding scale and
translation fixed for the shape metric. Rows 1–7 use run
`20261102T215945Z-1185759`; Micro / row 0 uses the warmed run above.

| Row | Picker label | DAT / variant | Live angle | Sample − screenshot mtime | IoU, offset 0° → −16° | Delta |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 0 | Micro | 274 / 8 | 218° | −3.294 ms | 0.722385 → 0.873130 | +0.150745 |
| 1 | Kleinwagen | 287 / 8 | 340° | −3.404 ms | 0.709348 → 0.778468 | +0.069120 |
| 2 | Straßenkreuzer | 261 / 8 | 140° | +3.350 ms | 0.713765 → 0.763789 | +0.050024 |
| 3 | Kleinlaster | 300 / 8 | 304° | +3.986 ms | 0.674408 → 0.722937 | +0.048529 |
| 4 | Transporter | 313 / 8 | 110° | +0.618 ms | 0.733667 → 0.823408 | +0.089741 |
| 5 | Multi | 352 / 8 | 262° | +4.156 ms | 0.617702 → 0.766279 | +0.148577 |
| 6 | Meloreas | 326 / 8 | 70° | −1.208 ms | 0.446388 → 0.525040 | +0.078652 |
| 7 | Hengst | 339 / 8 | 148° | +1.294 ms | 0.757162 → 0.784046 | +0.026884 |

The mean normalized shape IoU increases from `0.671853` to `0.754637`
(`+0.082784`); all eight rows improve. The scale-preserving centered IoU
increases from `0.664835` to `0.745196` (`+0.080361`) on the same comparisons.
Rows 1–7 are in the source report
`analysis/raw/mcr06-picker-angle-calibration-runtime-rows1-7.json`; the merged
row 0–7 metrics are in
`analysis/raw/mcr06-picker-angle-calibration-runtime-rows0-7.json`. The local
comparison panels are `analysis/raw/mcr06-picker-angle-calibration-runtime-rows1-7.png`
and `analysis/raw/mcr06-picker-angle-calibration-micro-row0.png`; both remain
ignored. The merged metric report SHA-256 is
`81574de4ed19c0fda747485eb8cc0e1b85038c6a552e7f1859bc2351256a7a42`; the
seven-row and Micro panel hashes are
`caabcae5e19a62f049facff98e4b3f9151ec3f89f0233edd85bda8b6247e60ca` and
`7d33ba84bbd97a951f3dee225b857b6f9c9a62c63b6e18ed5597f655aa631b14`.
The viewer-only offset and all scored captures are empirical; this
does not recover the native picker camera, lighting, texture color, visibility
mask, or rasterization.

The default batch report
`analysis/raw/mcr06-picker-angle-calibration-default-validation.json` records
104/104 visible resources and zero failures with angle 0° and native projection
parity still unreproduced. The calibrated offset is opt-in and is rejected in
batch validation/capture modes. The full v26 matrix remains at its prior
104/104 stage status; course visibility remains `NOT_APPLIED` and original
image comparisons remain `NOT_COMPARED`. The current development build and
`ctest --preset dev --output-on-failure` pass 20/20, including
`mcr06-canonical-appearance-validation`. A direct CLI check also confirmed
that `--native-picker-angle-offset -16` is rejected with `--validate-all`.

## Race-start-gated Arrow Up attempt

The owner manually confirmed Arrow Up accelerates the car forward after the
race starts. Isolated run `20261102T221713Z-1190248` gates the automated hold:
at runner second 106 it begins watching the start-light region, sees 74 green
pixels, then two consecutive captures with red/green lamps dark 11.27 seconds
later. It holds Up for 10 seconds on the private X11 display. The final
runner-second-130 frame shows the race clock at `00:21:38`.

The outlined `(270,180)-(390,260)` vehicle ROI is pixel-identical to the
runner-second-106 baseline in captures at 112, 115, 118, 121, 124, and 130
seconds. Full-viewport pixel differences are 630, 625, 288, 432, 366, and 423,
mainly from the HUD/timer; there is no visible movement in the car ROI. The
helper confirms private-window focus and key-event emission, not game-side
receipt. This does not contradict the manual control observation. The
machine-readable ROI report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T221713Z-1190248/race-start-gated-up-roi-diff.json`
(SHA-256
`225a0f534b75730119f64afc5bb5a7c10b9504fb95d9f0a59889998e1180c2ac`). The
visual before/after panel is
`analysis/raw/runtime-traces/mcr03/followup/20261102T221713Z-1190248/race-start-gated-up-comparison.png`
(SHA-256
`7f0986c63bf0e518430dfa7007fbdd03a6d11a532cd28492c8407c680c9a7ed8`). The
game input delivery path remains unresolved; do not repeat the same XTEST
hold without changing the delivery method.

### Direct runtime vertex allocation and source-prefix check

Isolated run `20261102T224906Z-1196174` passed the private-Xvfb isolation
smoke and verified the canonical repository and mounted EXE/DAT hashes. The
picker screenshots and process reads cover all eight displayed rows; live row
and angle samples remain near-synchronous to the screenshots, not
frame-locked. The v6 probe report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T224906Z-1196174/runtime-picker-material-visibility-probe.json`
(SHA-256
`0575ff7f676fc0ddfe33d29d97ade578d9c880a013df07a2144b3784254b0b09`); its
buffer-free DAT trace is SHA-256
`d84b84ab6795ede22592d1f3aff4f4062e28194dd1d83940628a105bfdfb25d0`. The
machine-readable audit is
`analysis/raw/mcr06-runtime-mesh-count-audit-20261102T224906Z.json` (SHA-256
`f8fcc1287ebc3392d28e0bbc379bf3299a8c09825919b93078a12b831b6dfee0`).
The contact sheet with all eight visibly matching localized labels is
`analysis/raw/mcr06-picker-vertex-runtime-row-matrix-20261102.png` (SHA-256
`26195747bb1168c5a5dfd4ba641f775f998510a5789f2dccf0b45bd1a0c8a3d7`).

Every live texture set uniquely matches its row's variant 8; all eight source
face-selector and component-group prefixes remain exact. The entry's `+0x40`
vertex pointer and `+0x48` count describe a 28-byte-stride table whose extent
ends exactly at the `+0x50` descriptor table. Each row contains the source
vertex count plus 64 additional vertices, matching the wheel-assembly count:

| Row / label | DAT | Source vertices | Live vertices | Count delta | Source XYZ prefix |
| ---: | --- | ---: | ---: | ---: | --- |
| 0 / Micro | 274 | 68 | 132 | +64 | mismatch, 68/68 |
| 1 / Kleinwagen | 287 | 126 | 190 | +64 | mismatch, 126/126 |
| 2 / Straßenkreuzer | 261 | 134 | 198 | +64 | mismatch, 134/134 |
| 3 / Kleinlaster | 300 | 146 | 210 | +64 | mismatch, 146/146 |
| 4 / Transporter | 313 | 68 | 132 | +64 | mismatch, 68/68 |
| 5 / Multi | 352 | 135 | 199 | +64 | mismatch, 135/135 |
| 6 / Meloreas | 326 | 194 | 258 | +64 | mismatch, 194/194 |
| 7 / Hengst | 339 | 156 | 220 | +64 | mismatch, 156/156 |

The compare hashes only the first 12 bytes of each source-count-length prefix
against the DAT triples; it stores no process-memory bytes. For row 1 the live
XYZ-prefix hash is identical in the 41s and 42s captures while the sampled
angle changes from 350° to 32°. Thus this observed prefix is stable across
those two picker samples. It does not identify which resource or earlier
writer produced the values.

This is an unresolved instrumentation/lifecycle discrepancy, not evidence
that a different vehicle was selected. Static evidence for the pinned EXE
shows `FUN_00417ae0` copying the source triples into 28-byte working records,
`FUN_00415be0` copying those records to the renderer vertex array, and
`FUN_00413a60` reading XYZ at `+0/+4/+8` while writing transformed fields at
`+0x0c/+0x10/+0x14`; `FUN_004156c0` adjusts projected fields during clipping.
The report was sampled after screenshots stabilized, so the next check must
establish the same array's values and address earlier in its lifecycle before
changing geometry import or projection. The 104-resource viewer matrix remains
unchanged: 104/104 required stages pass, 104/104 original-image comparisons
remain `NOT_COMPARED`, and course-visibility application remains `NOT_APPLIED`.
