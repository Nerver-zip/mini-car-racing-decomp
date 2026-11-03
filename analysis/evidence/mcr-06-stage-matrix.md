# MCR-06 full stage matrix

Three controlled race samples now cover picker row 0 (Micro) on the initial
DAT 0 and two-arrow DAT 2 courses, plus row 2 (Straßenkreuzer) on DAT 2 during
gated forward motion. They confirm row-specific variant-8 materials and
source-geometry mappings; DAT 2 remains byte-identical as the moving scene's
row-run output changes. The 104-resource pipeline statuses remain unchanged.

This tracked matrix is generated from the fresh schema-9 report at `analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The optional picker camera applies the traced 8.8 matrix conversion, fixed-point vertex transform, and `FUN_004156c0` mode-2 viewport clipping at viewer-chosen centered offsets. The integer preview then applies recovered edge/span and UV stepping, and resolves a 2× RGB565 sample buffer through the traced mode-2 compositor; pipeline passes do not establish native-appearance compatibility or the runtime's picker offsets. A graphics-free port of the native visibility-grid-to-row-run builder passes synthetic regressions, and a hash-pinned metadata audit decodes all 50 table candidates with their static cell/span meanings resolved. Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while keeping the selected vehicle resource fixed. Process-memory probes match all sampled texture buffers from picker rows 0–7 to variant 8 and byte-match the source face selector and component-group sequences to the live-array prefixes. Each live face count equals source faces plus 52 generated faces; pointer spacing yields a 52-byte live face-record stride across all rows. These checks do not compare vertices, corners, UVs, colors, or the generated suffix. In the eight-row picker cycles, all renderer masks are `0x6`, all 240 row-run flags per row are zero, and no preview runs are suppressed. Earlier race-memory probes read live row-pointer arrays, parallel run-count arrays, and masks. New schema-12 probes recover the `FUN_00423c50` caller from those live arrays and byte-match its visibility cell buffer and bounds to DAT 0, DAT 1, or DAT 2 for the initial, one-arrow, and two-arrow courses. Those captures still show mask `0x6`, flags 0/1, and zero suppressed runs; the per-resource viewer visibility stage remains `NOT_APPLIED`.

Subsequent race-start-gated row-3 calls now directly bind the live resource-ID
candidate and visibility grid for DAT 0, DAT 1, and DAT 2, then replay every
captured pointer-contiguous helper row against the selected resource. This
updates runtime-selection evidence for row 3; it does not apply those maps to
the viewer or assign visible/cull semantics to row codes.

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
matrix pipeline. The November 3 schema-12 follow-up below supersedes the
unlinked-map conclusion: it recovers the native caller and exactly matches the
live cell buffers and bounds to DAT 0/1/2.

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
- Native course visibility masks: the per-resource viewer stage remains `NOT_APPLIED` for all 104 resources. Synthetic regressions cover the bounded grid-to-row-run helper; the metadata-only audit decoded all 50 candidate IDs (551,660 cells and 1,821,529 terminated span records) with no bounds or terminator failures. All eight sampled picker renderers have mask `0x6`, 240/240 row-run records, all flags zero, and zero suppressed rows. Four row-2 live race samples match DAT 261 variant 8: DAT 0/1/2 report 122/90/121 runs at 8.00/7.67/9.52s, with a second DAT 2 sample at 11.14s repeating 121 runs. Two row-0 Micro samples match DAT 274 variant 8 on DAT 0 and DAT 2, with 46 runs at 8.62s and 45 at 11.50s. All six have mask `0x6`, flags 0/1, and zero suppressed runs. The paired DAT 0 samples differ in vehicle row counts and race phase, so they do not establish a vehicle-only visibility cause. Schema-12 runtime probes now recover the native DAT-to-map pointer and exactly match DAT 0/1/2 cell bytes and bounds; the selector-pair fields remain unobserved. Later gated-drive timelines observe a transient flag-4/mask-`0x6` overlap in row 0 (50 records) and row 4 (one record at second 121), absent from the matched row-4 no-input timeline at that second. The bitwise overlap is analyzer output; native flag semantics and actual draw omission remain unverified.
- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The 8.8 coefficient conversion matches `FUN_004255d0`; the fixed-point body transform and mode-2 viewport clipping are applied. Eight runtime angle values are now observed near scheduled screenshots; frame-exact screenshot synchronization, native offsets, and lighting remain unmatched. Native DAT-to-map content is exact for DAT 0/1/2, but viewer mask application and a mask-suppressing race span remain open.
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

For picker captures alone, this remained an unresolved coordinate
instrumentation/lifecycle discrepancy, not evidence of a different selected
vehicle. A later active-race sample resolves the Micro row's live coordinates
against its DAT source under one exact translation; that row-specific result
and its limits are recorded below. It does not establish the other seven
picker rows' coordinate transforms. The 104-resource viewer matrix remains
unchanged: 104/104 required stages pass, 104/104 original-image comparisons
remain `NOT_COMPARED`, and course-visibility application remains `NOT_APPLIED`.

### Active-race Micro geometry matches its source after native coordinate adjustment

Isolated run `20261102T233816Z-1213477` passed the private-Xvfb smoke and
verified the canonical repository and mounted EXE/DAT hashes before and after
launch. The bounded run ended at its configured timeout (Wine status 124),
after the scheduled capture and read-only process-memory sample completed. The
v6 report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T233816Z-1213477/runtime-race-renderer-visibility-probe.json`
(SHA-256
`df8eca38c9117ec32c5e6db794dc8d59cd9fd94f62d64c1baaaf52b01b3878a2`); its
buffer-free DAT access log is SHA-256
`a9fd45fe3f5f98210f9c4aabdf5360e1b0407bb840b0cead97720bfd63bd45d5`.
The 118s screenshot SHA-256 is
`fb0643ebd7102d10fd62852bec3762d448357330545de510d5ebed540d93114a`. Its
HUD timer reads about 9.75 seconds after race start, but the viewport is black
except for the HUD, so this capture is not used for appearance or pixel
comparison. Memory was read after screenshot stabilization and is near-time,
not frame-locked. No movement input was sent in this sample.

The selected row is Micro / row 0 from the visible picker sample at 90s. One
live race renderer (`0x22bbeac`) reports mode 1 and face count 184; all eight
live material buffers uniquely match DAT 274 variant 8. Its 132-record vertex
table uses 28-byte records and spans exactly 3,696 bytes up to the descriptor
table. DAT 274 has 68 source vertices, followed in the live allocation by 64
additional records. The 30-row run tables are readable, with 45 runs, flags
0/1, mask `0x6`, and zero suppressed runs.

None of the 65 contiguous live windows is byte-identical to the 68 DAT XYZ
triples. The unique matching window starts at live vertex 0, however, and its
coordinates are an exact identity-plus-translation mapping within the
least-squares precision: tuple word 0 and word 2 match all 68 source values;
word 1 differs for all 68 by the same `+190` live-coordinate offset. The
reported affine matrix is identity, translation is `[0, 190, 0]`, maximum
residual is below `3e-14`, and the source geometry is full-rank. This matches
the effect of pinned-EXE `FUN_004176d0` (RVA `0x176d0`, Evidence
`ev_1239811d938c85a0d3ca10e3fbbd32d864e02255a2a4fd4bc88175c13df6b4e5`),
which recenters coordinate words 1 and 2 while preserving word 0. It supports
the native coordinate-adjustment explanation for this live Micro array; the
sample does not directly trace the function call or prove offsets for other
vehicle rows. A later post-start-gated sample compares the 64-record suffix
against the generated wheel profile and its four group markers.

This closes the Micro race array's source-coordinate identity question. It
does not close original-image comparison, runtime pixel coverage, exact
projection/viewport matching, wheel face attachment, or the seven remaining
picker rows' live coordinate transforms.

### Post-start-gated Arrow Up retry

The owner manually confirmed under Wine that Arrow Up accelerates the car
forward once the race is underway. Isolated run
`20261102T235716Z-1218003` passed private-Xvfb smoke and verified the
canonical repository and mounted EXE/DAT hashes before and after launch. The
input helper observed 74 green-lamp pixels, two following dark captures, then
two successive changes in the race-clock region (270 and 345 changed pixels)
before sending the ten-second Up hold. The gate completed 12.39 seconds after
it began; its clock check took 3.04 seconds. The key was sent after the HUD
clock had advanced, beyond the countdown.

The seven scheduled samples at runner seconds 106, 112, 115, 118, 121, 124,
and 130 all found the Micro / row-0 mode-1 renderer and variant-8 material
buffers. The raw generated-wheel suffix stayed within one coordinate unit for
all 64 vertices; all 64 group markers matched. Steering and spin stayed at
0.0 radians. The car ROI `(270,180)-(390,260)` was pixel-identical to the
106-second frame in every later capture. This verifies race timing but not
game-side receipt of XTEST input; it does not contradict the manual control
observation. Do not repeat this delivery path without changing the route.

The schema-v8 report SHA-256 is
`69dd6448dac9035da13073ecb33febc26eef5ee57fcac3a0e92c1d1e0d6dc30c`; the
buffer-free file-access trace SHA-256 is
`f7db02a19fa1a21a040c4c79ff6939d40ba1b5eb1741f9ac251b4ffc5cd81d3d`. The
106s and 130s screenshots are SHA-256
`1eb44f9c6707e3348cb42add9b973b7bc8b6c08d3cb089e4c93ff85cacccc091` and
`4ad8005f31e5cb31199ae28e994e6af2a9717c6ee273a1f696aa2f9714f3a6e7`.
Captures, reports, and traces remain under ignored `analysis/raw/`.

### Active-race mode-1 surface matches the DirectDraw frame

Isolated run `20261103T001101Z-1220728` passed private-Xvfb smoke, confirmed
the visible `Micro` picker label at runner second 90, and verified the
canonical repository and read-only mounted EXE/DAT hashes before and after
launch. The 115s race screenshot shows an active HUD clock of about 8.47s.
The bounded Wine process ended at timeout status 124 after screenshot and
memory reads. Its v9 report SHA-256 is
`9fce816d705b20f8a0049a7456d2f468ad47a2a80f3f4baa6ac2deef433c793e`; the
buffer-free file-access trace SHA-256 is
`ac651dd87fdaef8f5b00dbd1d0e8e7f3806be1acd405c537f17e796580c5b217`, and the
local race screenshot SHA-256 is
`898428d5013daaef50de17a8ad886b4650cec8209c66c4ba8fba1c7cc10e900a`. The
report stores hashes and aggregate pixel metrics, not raw process-memory data.

The live object at `0x22bbeac` reports renderer mode 1, 184 faces, and eight
material buffers that uniquely match DAT 274 variant 8. Its 30-row table has
46 runs under mask `0x6` and suppresses zero. Its source-body projected
vertices span X `0.900330..109.407898` and Y `0.105545..28.369415` in the
fixed-16.16 fields at `+0x0c/+0x10/+0x14`. The output buffer at `+0x14c` is
110×30 RGB565, with 2,266 nonzero pixels and 276 nonzero colors. The reported
mode-1 output rectangle is exactly `[302,206,357,236]` (55×30); the screenshot
yellow-body bbox is `[306,207,357,233]`.

Pinned-build `FUN_00413700` (RVA `0x13700`, Ghidra pseudocode Evidence
`ev_6734734082fd30762134ac69d6655c8b8cc5d5c31a7da46d68581939b5a94432`)
sets a horizontal divisor of two and a vertical divisor of one for mode 1.
Its caller `FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_69da3ad88b75d38877282290aa6cd99295516e2d2623112da0e11fe745547ca1`)
passes the type-0 model through `FUN_00413700`, visibility-row processing,
and `FUN_004137a0`. The latter (Evidence
`ev_a1ffc242f111c3c9feba86055bc104d939ac02c5702c54d7e656adef4191b227`)
dispatches mode 1 to `FUN_00414d00` (Evidence
`ev_788df736013fadab1229561dd5f42580b60ebb43673eb55f938ace146092d01f`).
At the exact reported destination rectangle, RGB565 channel-pair averaging
matches 1,121 fully covered screenshot pixels: 805 are exact RGB888 matches,
all 1,121 are within one channel level, mean absolute channel error is 0.142,
and maximum error is 1. This is a strong direct projection and pixel-conversion
match for one Micro race frame; it also validates the existing
`resolve_native_2x1_rgb16` helper against the observed mode-1 output.

Pairs containing a zero sample are excluded because the resolver substitutes
the pre-render DirectDraw destination for zero; that underlay was not sampled.
The screenshot and memory reads are near-time, not frame-locked. The row-0
result covers one vehicle, variant, and race frame; comparable samples for
rows 1 and 2 are recorded below. Picker projection, face/corner/UV attribution,
and course-mask application remain open. The 104-resource viewer matrix
remains 104/104 passing its required stages; original-image rows remain
`NOT_COMPARED` and course visibility remains `NOT_APPLIED`.

### Active race mode-1 comparison across all eight vehicle rows

Eight isolated initial-course samples now cover picker rows 0–7. Each later
row was selected from the picker, visibly checked, and confirmed in process
memory before its active-race renderer was compared with the DirectDraw frame.
The seven later runs require two successive changed HUD-clock intervals before
accepting the final sample. No movement input is sent in these appearance
samples.

| Run | Verified picker / row | Live material match | Source geometry transform | Mode-1 buffer → screen rect | Covered pixel comparison |
| --- | --- | --- | --- | --- | --- |
| `20261103T001101Z-1220728` | Micro / 0; picker label verified | DAT 274, variant 8, 8/8 textures | 68 source vertices, identity plus `[0,190,0]`; 64 generated wheel vertices within one unit | 110×30 RGB565 → 55×30 at `[302,206,357,236]` | 1,121; 805 exact; all within 1 channel level; mean error 0.142; max 1 |
| `20261103T002115Z-1222491` | Kleinwagen / 1; `picker-90s.png` label verified | DAT 287, variant 8, 8/8 textures | 126 source vertices, identity plus `[0,208,0]`; 64 generated wheel vertices within one unit | 140×30 RGB565 → 70×30 at `[295,206,365,236]` | 1,301; 979 exact; all within 1 channel level; mean error 0.109; max 1 |
| `20261103T002433Z-1223376` | Straßenkreuzer / 2; `picker-84s.png` label verified | DAT 261, variant 8, 7/7 textures | 134 source vertices, identity plus `[0,138,0]`; 64 generated wheel vertices within one unit | 170×36 RGB565 → 85×36 at `[285,202,370,238]` | 1,758; 1,213 exact; all within 1 channel level; mean error 0.159; max 1 |
| `20261103T014508Z-1242752` | Kleinlaster / 3; `picker-90s.png` label verified | DAT 300, variant 8, 8/8 textures | 146 source vertices, identity plus `[0,187,0]`; 64 generated wheel vertices within one unit | 162×42 RGB565 → 81×42 at `[289,197,370,239]` | 1,952; 1,368 exact; all within 1 channel level; mean error 0.139; max 1 |
| `20261103T014915Z-1243740` | Transporter / 4; `picker-90s.png` label verified | DAT 313, variant 8, 7/7 textures | 68 source vertices, identity plus `[0,240,0]`; 64 generated wheel vertices within one unit | 154×40 RGB565 → 77×40 at `[294,200,371,240]` | 1,972; 1,427 exact; all within 1 channel level; mean error 0.135; max 1 |
| `20261103T015502Z-1244920` | Multi / 5; `picker-93s.png` label verified | DAT 352, variant 8, 5/5 textures | 135 source vertices, identity plus `[0,144,0]`; 64 generated wheel vertices within one unit | 154×32 RGB565 → 77×32 at `[291,205,368,237]` | 1,432; 1,110 exact; all within 1 channel level; mean error 0.106; max 1 |
| `20261103T015825Z-1245976` | Meloreas / 6; `picker-96s.png` label verified | DAT 326, variant 8, 8/8 textures | 194 source vertices, identity plus `[0,235,172]`; 64 generated wheel vertices within one unit | 162×32 RGB565 → 81×32 at `[291,206,372,238]` | 1,549; 1,231 exact; all within 1 channel level; mean error 0.088; max 1 |
| `20261103T020106Z-1246909` | Hengst / 7; `picker-99s.png` label verified | DAT 339, variant 8, 5/5 textures | 156 source vertices, identity plus `[0,268,0]`; 64 generated wheel vertices within one unit | 162×32 RGB565 → 81×32 at `[292,208,373,240]` | 1,485; 1,248 exact; all within 1 channel level; mean error 0.069; max 1 |

All seven added rows report renderer mode 1 and mask `0x6` with no suppressed
row runs. Their active-clock gates pass with changed-pixel sequences
`[331,143,98]`, `[271,143,98]`, `[405,273,228]`, `[197,276,98]`,
`[334,143,98]`, `[298,240,235]`, and `[271,143,298]`. All eight runtime
model rows select variant 8. Each live
source XYZ array matches its DAT sequence by an identity transform and a
row-specific translation: Micro `[0,190,0]`, Kleinwagen `[0,208,0]`,
Straßenkreuzer `[0,138,0]`, Kleinlaster `[0,187,0]`, Transporter `[0,240,0]`,
Multi `[0,144,0]`, Meloreas `[0,235,172]`, and Hengst `[0,268,0]`. This is
consistent with the pinned `FUN_004176d0` adjustment to coordinate words 1
and 2, but the per-run call itself was not traced. Meloreas is the only
sampled row with a nonzero translation on both adjusted axes. Each row's horizontal
RGB565 resolve reproduces its race screenshot to within one channel level
across every fully covered compared pixel. The samples are near-time, not
frame-locked. The remaining gaps are other model variants, picker projection,
source-face/corner/UV pixel attribution, course visibility application, and
full 104-resource original-image comparison. Reports, traces, and screenshots
remain under ignored `analysis/raw/`.

The Kleinwagen report, file-access trace, picker frame, and race frame have
SHA-256 values `84cce6ca7a8ddd78bfe0ea28fe898615d9388b1a6c787a025ac31e73beecb6a6`,
`f8651e363e60112b71d0b41af9cac620ea2cd6faf04635a9844341939468c292`,
`ec7f86497f4709e419c91b3030d56d7ccf2fc4298a87c1d61c8b32ec1d31dfc2`, and
`f08d8c68d02bdcee8e8e805bff6a26ad36fe47558df7d8ebd5c922eefaa0dc68`.
The Straßenkreuzer report, trace, picker frame, and race frame hashes are
`1f164af0076f4d4d8fbf156e96007ef490f58e1790441815b1470f39fc181866`,
`f5b92d47b4a5e9260ccf64b3f1028976db88db3f3829ed750e67598c244c9629`,
`14061ce1e1d0cc253937441299ed853917fb3e7b539114a11be93fd7cd212195`, and
`a7bca8bab67fb8061606001454e621b0b0d2192b172b0c937b89e324210b9ea8`.

The Kleinlaster report, file-access trace, picker frame, and race frame hashes
are `995fc05ce1fe3c46fd7797fff37670bffa752f3873ae7b9665e2f6b7ef9ff6fb`,
`217aa58a678d6ce348cd7117e4f432fb65463e91a7a59b5998459f6856cd41c3`,
`341b1f65d31d4cc6d01ff0c04f5955158de195bc2342e37844ab00690841b57b`, and
`2aeb326199a421ddaead34caa79fa840f273eb176fa182df8c36f2f1475b16ee`.

The Transporter report, file-access trace, picker frame, and race frame hashes
are `92a7c7a1ad8345122b1bdd15fc1a0ce44a9d49e97180c786590682af5eb9f2ff`,
`41c1a830b5adf93ca0f644f4de2026ba5dd3bce08f00ada302248a6b680252ee`,
`438f8cc4060d467faa3702bce6243409af3c0dda66356b9be2f8fc90220bcc63`, and
`d48a0e4f39e121e469df3840e3ba6e073d97d297e1c5b159c7fb339dbb55f4b1`.

The Multi report, file-access trace, picker frame, and race frame hashes are
`d4b39f451187af7b9e687fc6ec2061bddae8a331e09d55b2e17c69207490c820`,
`81855a6d199834def552e720678d709ff27b9ef059bd6063d56bf09d2f959d4b`,
`aa59c7db06d419ef32c8f60cbd464eb26a00778f521e752ad61c4e189770a5bd`, and
`ed69fcafd609858bec369f53143022746065148e23b996efe36cc778b674655b`.

The Meloreas report, file-access trace, picker frame, and race frame hashes
are `7ccab4f68f48f1dfa56df8eb8e7e70f77076e32a4fb0d6d9e344d85711216cb4`,
`b4687240fdd7d59b6b106a07a868f6cf2cf644836f82017c8e022babb8926d30`,
`05f08a2d5fac0b9d286fa9f77e06a0683adf6bfcc20d8249cc3a917eb257edf7`, and
`a08c19f03aa80b79aec83455c11573264430cfa0431401d080e8c626e05f4cd0`.

The Hengst report, file-access trace, picker frame, and race frame hashes
are `b22f638b7a82b84929d21b392949718c511e3e13419542a04f9ffc4a594d6f29`,
`5cd4e803111442283b6ac02ce34a1f2b3f36a846ca8c2636f3f83289892fa4b9`,
`3284e1f68e5569f9e7705e32113527ab1bab36e4d97c48ff32548bd728e57fe9`, and
`d295ecf25e22cd55ef450429913dd68a9fb246372b1eaa38d8d13d11d32687d2`.

### Picker mode-2 target reads now include the projected destination origin

The schema-v11 picker probe corrected an earlier target-buffer comparison.
Pinned-build `FUN_00414d00` (RVA `0x14d00`, Ghidra evidence
`ev_5fdc3fa7108670b2ec9ee9d6b1fe5fa243253e726a2d13cac7bdf18125fea2bd`,
EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`)
addresses its locked RGB565 target as
`base + ((origin_y + output_y) * pitch + origin_x) * 2`. The probe previously
read from the target pointer without applying object `+0x144/+0x148`; its
100% match for Micro at `[412,238]` in run `20261103T005927Z-1231267` matched
panel underlay and is not valid vehicle-pixel evidence. The bounded sampler
now reads through that origin and extracts the half-width/half-height output
at the traced pitch. A regression checks nonzero origins with padded rows.

Isolated run `20261103T011959Z-1236635` passed the private-Xvfb smoke and
post-run canonical EXE/DAT checks; the bounded game ended at status 124 after
all captures. The warm-up started sampling at second 67. For each scored
frame, the selected row in process memory matched the visible picker label,
the mode-2 source and destination buffers were stable on immediate repeat,
and the target sample was within 7.846 ms of the screenshot file mtime. The
run report SHA-256 is
`fd4e9cd0c3e5f0f5efa0556f9fc45052ed07dec0b61807d38c4982fc3f8e005a`; its
buffer-free file-access trace SHA-256 is
`0aa44da55d2a42f5716b54930c99c9e23b75f41c6b2292a89bb8b919e6fd26b3`.
Screenshots and process samples remain in ignored `analysis/raw/`.

| Row | Visible label | Live angle | Intermediate surface → output extent | Target origin | Best panel placement | Exact RGB888 pixels / compared | Mean channel error |
| --- | --- | ---: | --- | --- | --- | ---: | ---: |
| 0 | Micro | 230° | 90×96 → 45×48 | `[62,10]` | `[426,256,471,304]` | 424 / 2,160 (19.63%) | 69.93 |
| 1 | Kleinwagen | 180° | 198×96 → 99×48 | `[36,12]` | `[447,260,546,308]` | 1,858 / 4,752 (39.10%) | 34.25 |
| 2 | Straßenkreuzer | 140° | 254×90 → 127×45 | `[27,13]` | `[439,261,566,306]` | 1,668 / 5,715 (29.19%) | 33.11 |
| 3 | Kleinlaster | 100° | 242×118 → 121×59 | `[27,5]` | `[435,254,556,313]` | 3,246 / 7,139 (45.47%) | 23.96 |
| 4 | Transporter | 64° | 158×114 → 79×57 | `[46,10]` | `[461,275,540,332]` | 1,120 / 4,503 (24.87%) | 46.04 |
| 5 | Multi | 222° | 104×98 → 52×49 | `[59,11]` | `[465,259,517,308]` | 283 / 2,548 (11.11%) | 54.84 |
| 6 | Meloreas | 150° | 248×86 → 124×43 | `[21,18]` | `[422,267,546,310]` | 1,606 / 5,332 (30.12%) | 34.35 |
| 7 | Hengst | 60° | 156×86 → 78×43 | `[46,20]` | `[449,268,527,311]` | 870 / 3,354 (25.94%) | 31.40 |

Schema-v12 isolated run `20261103T021101Z-1248761` adds rows 5–7 to the
mode-2 observation. The `picker-105s.png`, `picker-112s.png`, and
`picker-119s.png` frames visibly read Multi, Meloreas, and Hengst; their live
selected rows agree. The bounded surface sample is within 8.515, −8.046, and
−3.921 ms of each screenshot file mtime, and each locked-target buffer is
stable on an immediate repeat. The candidate-placement search tests 13,858,
8,536, and 12,584 positions for those rows. New best placements produce only
11.11%, 30.12%, and 25.94% exact RGB888 matches, with maximum error 255. These
measurements add direct mode-2 surface and origin observations for every
picker row; the pixel mismatch remains unresolved.

The placement search overlaps the visible vehicle in every picker frame, but
the partial exact-pixel rates and large channel errors do not establish
appearance parity. Remaining differences may include projection, palette or
underlay behavior, viewport clipping, or another consumer-state mismatch.
The complete eight-row sample now directly observes mode 2, live row changes,
per-row surface dimensions/origins, the DirectDraw destination layout, and
bounded RGB565 output. All 104 original-image comparisons remain open. The
104-resource viewer pipeline remains 104/104 required stages passing;
reference-image statuses remain `NOT_COMPARED`, and course visibility remains
`NOT_APPLIED`.

The schema-v12 report SHA-256 is
`85af42023cf28ce2ed11ba4716ec283f3a1783d1f2cc10d30e14e6983deab79c`; its
buffer-free file-access trace SHA-256 is
`17a25a2a024034805905eeff6babc26f68010130d9579dbd1ee5cf29b49761f5`. The
three screenshots remain under ignored `analysis/raw/` and have SHA-256 values
`1dee2657db461524dc5593a1757c39fda5c2d61bef72f4d130428386aaa5d839`,
`3e6da63e7f4598b83643c1f2c5764265f1c6c0ceb9f54e0e3a930163d0d69f18`, and
`ba8e3b6d7cf5a7742c5c325a3fdf131b64758361110beaa019c656d4385e0b03`.

### Schema-v14 source coverage scored at shared and independent placements

The v13 whole-target and source-covered searches each optimized their own
placement. Schema v14 adds covered-pixel scores at the whole-target search's
same candidate rectangles, so the two scopes can be compared at one location.
The independent covered-pixel placement remains useful for vehicle localization
but is reported separately.

| Row / label | Whole-target winner | Whole-target exact | Covered at same position | Independently aligned covered exact |
| --- | --- | ---: | ---: | ---: |
| 5 / Multi | `[412,279,473,330]` | 708 / 3,111 (22.76%) | 1 / 2,301 (0.04%) | 98 / 2,301 (4.26%) at `[452,257,513,308]` |
| 6 / Meloreas | `[429,268,545,308]` | 1,188 / 4,640 (25.60%) | 261 / 3,382 (7.72%) | 267 / 3,382 (7.89%) at `[428,269,544,309]` |
| 7 / Hengst | `[454,268,524,311]` | 767 / 3,010 (25.48%) | 330 / 2,252 (14.65%) | 344 / 2,252 (15.28%) at `[455,267,525,310]` |

The v14 whole-target and independently covered-pixel winners differ by 40
pixels for Multi. That run did not record the X11 request interval, so the
disagreement does not isolate underlay as its cause. The later matched-request
Multi capture below places covered pixels within one pixel of the full-target
winner. This makes a screenshot-to-surface timing mismatch a plausible
confounder in v14; the earlier result remains historical data, not proof that
the underlay displaced the vehicle. Meloreas and Hengst retain their low v14
covered scores; neither those runs nor the new Multi sample establishes
all-row appearance parity. Full v14 details remain in the
[appearance evidence](mcr-06-vehicle-appearance.md#2026-11-03-follow-up-score-picker-coverage-at-shared-placements).

Schema-v14 report SHA-256 is
`e80f175a42a7aedb57dc2b6d80fd2c2207588afcae77212c77d1747fde3926de`; the
buffer-free file-access trace SHA-256 is
`9a4e634a094232f49e6fa50b50b17c12bb6930221f92550aa572eb935481f836`.

### Active-race Win32 input delivery and movement observation

The owner confirmed that Arrow Up accelerates forward after the race starts.
The automated probe now gates the hold on observed green lamps, their
subsequent clearance, and two advancing HUD-clock samples. An initial
Win32-helper launch returned `SendInput` count 0/error 5 with no foreground
window; this showed the helper had started outside Wine's named game desktop.
The helper now launches on the same `mcr03` desktop and refuses to send if
`GetForegroundWindow()` is null.

Isolated run `20261103T013916Z-1241358` passed the private-Xvfb smoke. Its gate
saw 74 green pixels, then cleared lamps, and two advancing clock samples
(149 and 447 changed pixels). The helper observed foreground HWND `0x1005e`,
class/title `AsphaltDuell`, and Win32 `SendInput` returned one key-down and one
key-up for the bounded 10-second Up hold. The bounded runner ended with
expected status 124 after the final scheduled capture.

Against the runner-second-106 baseline, the car ROI `(270,180)-(390,260)` had
zero changed pixels in every later sample at 112, 115, 118, 121, 124, and 130.
The 640×480 viewport changed in 1,016–1,366 pixels, all within the HUD clock
and start-lamp regions; after masking those regions, the viewport had zero
changed pixels. Live renderer memory continued to identify Micro / row 0,
DAT 274 variant 8, mode 1, mask `0x6`; sampled steering and spin remained
0.0. Thus the API event reached the game's foreground window, but this
automated race produced no visible car or scene movement. That does not
override the owner's manual control observation or establish why the game
did not visibly respond.

The v9 runtime report SHA-256 is
`1e7a4113d4cfeeb5057db6a481faabd6e7f35306f20b4d7df5d63a3b4eb78801`; the
buffer-free file-access trace SHA-256 is
`e4abb369e8a6a905bdb46395177d25b1ba375b8fc1c3dbb585f24313e6564b84`; and the
derived pixel-difference report SHA-256 is
`f2a572dceb0c8c32b64dc9a31d05cd759b36b08ad254dfe7c2e8788d821d6350`. The
helper source, wrapper, and binary hashes are recorded in the runtime report.
Screenshots, reports, and traces remain under ignored `analysis/raw/`.
That conclusion was superseded by the later gated Win32 scan-code experiment
in the November 3 continuation below, which produced visible car-ROI changes
and wheel-spin updates after the race-start gate.

The 104-resource viewer pipeline remains 104/104 required stages passing;
original-image comparisons remain `NOT_COMPARED`, course visibility remains
`NOT_APPLIED`, and PR #8 remains Draft.

## Schema-v16 picker capture interval calibration

Isolated run `20261103T024824Z-1258508` passed the private-Xvfb smoke, used the
hash-pinned read-only media, and verified the mounted executable and DAT after
the bounded run. The four PPM captures visibly show Micro / row 0, matching
the live selected row. No driving input was sent. The capture helper records
each X11 request's start and finish and pins start, midpoint, and end samples
from the 50 Hz DirectDraw surface ring.

| Frame | X11 request (ms) | Start / midpoint / end angle | Buffer change inside request | Start-sample match |
| ---: | ---: | --- | --- | --- |
| 0 | 202.493 | 112° / 112° / 112° | Source and destination hashes change by midpoint | 2,617 / 3,526 exact (74.22%) |
| 1 | 187.580 | 114° / 114° / 116° | Destination hash changes by end; source stays stable | Timing samples only |
| 2 | 240.869 | 116° / 118° / 118° | Source and destination change by end | Timing samples only |
| 3 | 194.734 | 120° / 120° / 122° | Source and destination change by end | Timing samples only |

For frame 0, the first in-request stable sample is 20.200 ms after request
start and is compared against the visible car at `[455,263,537,306]`. All
3,526 full-target pixels are within one channel level (mean error 0.124, max
1); the 2,349 fully source-covered pixels have 1,480 exact matches (63.01%).
At that same rectangle, the request-midpoint sample matches 1,572 / 3,526
(44.58%) full-target pixels and 512 / 2,349 (21.74%) covered pixels. The end
sample has the same hashes and scores as the midpoint sample. The screenshot
therefore matches the request-start render buffer more closely than the later
sampled buffer at one fixed placement. This links the captured pixels to a
near-start runtime sample, but is not a presentation timestamp or proof of
the exact frame DirectDraw presented.

The X11 requests took 187.580–240.869 ms despite a requested minimum interval
of 50 ms. Their file mtimes lagged the in-request source samples by roughly
152–221 ms and must not be used as frame timestamps. This timing probe adds a
useful frame/buffer association for Micro; the start/midpoint pixel changes at
the same 112° angle leave the specific non-angle render-state update
unidentified. The full report SHA-256 is
`7123064f5a49c0407cd5ea27f24bfb6b468f3068208de770750a5d033094ad21`; the
buffer-free file-access trace SHA-256 is
`58684d6de5196a9709b4276518c963cd3795a5cd93527df4709579040567961a`. The
four screenshot SHA-256 values are
`0db2d5d91e2f313468052ca87c436be1b8e66b5b3b8744c54df7ceed478b2664`,
`03785fb25d9a6b053fa4e3063a43856efc7d4b4e7fc4e2d3e1051b141f22c926`,
`32c8b56f6e5dbae02022dbdc51c63a3c04f303aabf8a9c12c0b8be69236f7087`, and
`a57ae642a13599d71222528d9c13377e1ae76de184f367741442e389e6427c1c`.
Reports, traces, and images remain under ignored `analysis/raw/`.

### Meloreas cross-check

Run `20261103T025323Z-1259988` repeats the request-interval measurement on
Meloreas / row 6. The private-Xvfb smoke passed, the screenshot visibly reads
“Meloreas,” every captured live row is 6, and post-run EXE/DAT hashes match
the canonical build. No driving input was sent.

| Frame | Request duration (ms) | Start / midpoint / end angle | Source/target hashes | Start-sample full / covered exact |
| ---: | ---: | --- | --- | --- |
| 0 | 55.701 | 122° / 122° / 124° | Start=midpoint; end differs | 4,144 / 5,043 (82.17%); 2,534 / 3,372 (75.15%) |
| 1 | 57.359 | 126° / 126° / 128° | Start=midpoint; end differs | Timing samples only |
| 2 | 58.344 | 130° / 132° / 132° | All three source and target hashes equal | Timing samples only |
| 3 | 61.999 | 136° / 136° / 138° | Start=midpoint; end hash unchanged in this interval | Timing samples only |

Frame 0's start sample was 7.917 ms after request start. At the start winner
`[434,268,557,309]`, the request-end sample scores 2,087 / 4,920 exact full-
target pixels (42.42%) and 739 / 3,404 covered pixels (21.71%) at the same
top-left. The destination's projected height falls by one pixel with this
angle change; the end sample is not re-aligned. The midpoint source and
destination hashes equal the start sample, so no redundant midpoint pixel
search was run. This second vehicle reproduces the near-start screen match
with a much shorter 56–62 ms capture window; request duration is therefore
not stable enough to supply frame timing by itself.

The v16 report SHA-256 is
`409097ce4597d4c79cc1dbb9b311bfff9134841c9d5f9d21e48ded988e16d3f1`; its
buffer-free file-access trace SHA-256 is
`217b85aa980123bc4a3bf9d8aed10f8063396a4b0c3758a488e189cba87a907d`. The
four screenshot SHA-256 values are
`f491887f84f1f544f8a38153785406b1ab2155b36313527d6b2ce51a7d102890`,
`cfdf249f5532c9402bb31c96c81fa5df25a195201efb47b91da0b0c9734c85f2`,
`00a8dcf072eacdb1fe536091193c8941d0bd26bc691b65fcff87f54d1810332f`, and
`ad7be2a80d57194d87e4a6a198d594cca65f9a002e3f42e92191cd2354e873b5`.
Artifacts remain ignored under `analysis/raw/`.

### Multi matched-capture cross-check

Isolated run `20261103T025801Z-1260974` passed the private-Xvfb smoke and
post-run canonical EXE/DAT checks. The screenshots visibly read Multi and
all four samples report selected row 5. No driving input was sent. This run
uses the same mode-2 start/midpoint/end sampling as the Micro and Meloreas
checks, targeted at the v14 40-pixel placement discrepancy.

| Frame | Request duration (ms) | Start / midpoint / end angle | Hash change | Start-sample full / covered exact |
| ---: | ---: | --- | --- | --- |
| 0 | 59.364 | 188° / 188° / 188° | Source and destination differ by midpoint | 4,183 / 4,944 (84.61%); 2,863 / 2,906 (98.52%) |
| 1 | 58.042 | 192° / 192° / 194° | Source and destination differ by end | Timing samples only |
| 2 | 59.717 | 196° / 196° / 198° | Source and destination differ by end | Timing samples only |
| 3 | 70.939 | 200° / 202° / 204° | Start/midpoint equal; end differs | Timing samples only |

Frame 0's nearest in-request sample is 0.073 ms after request start. Its
206×96 RGB565 surface, with mode-2 origin `[36,12]`, resolves to 103×48
pixels. The whole-target winner is `[482,285,585,333]`; its 2,906 fully
covered source pixels match 2,863 exactly at that position. An independently
optimized covered-pixel search chooses `[483,286,586,334]`, only one pixel
away, and matches 2,889 / 2,906 (99.42%). Thus the synchronized sample
removes the earlier 40-pixel localization gap for this frame, while the
whole-target score still includes a mismatching underlay (mean error 13.78,
max 255).

At the same top-left, the request-midpoint/end buffer matches only 1,176
full-target pixels (23.76%) and zero fully covered pixels. The start and
midpoint angles are both 188°, but their source and destination hashes differ.
This is direct evidence that angle alone is not a frame key. The strong
start-sample match and weak later-sample match support capture timing as a
confounder in the earlier Multi search; because row angle and capture cycle
also differ, this does not prove that timing alone caused v14's 40-pixel gap.
The 43 remaining covered-pixel mismatches and the underlay remain unresolved.

The report SHA-256 is
`1a6be681666280c581a3dae6611b27e632ae2e9e4dbf6ecbcd6467f213946edd`; the
buffer-free file-access trace SHA-256 is
`889ec72b47010df3b04cc90c45e6d124c98de1366b4c7819eba03281bca68170`. The
four screenshot SHA-256 values are
`67c35a613f786b39758f61f95d52b87ee0805c909ae1fe621c9510a595fce8e4`,
`e79300c7ff5ee53c45c1009d5be870d73871a4b66b12846215ac0b3f90e8e6fa`,
`e256efa9e585a38e9d6289bfb5aacc15771f7f7a49977e2a081ace2d8de10d00`, and
`d2ddc869aa4a952999f6d1f1d2855737201d9b0b91dcbe8a38798462c00bb4d8`.
All artifacts remain ignored under `analysis/raw/`.

## 2026-11-03 follow-up: gated scan-code motion and exact course-map identity

### Forward-input result after race start

The owner confirmed that physical Arrow Up accelerates the car forward under
Wine. The isolated probe now waits for green lamps, their clearance, and two
successive HUD-clock changes before sending a bounded Win32 input. In run
`20261103T032458Z-1268057`, the gate observed 74 green pixels, two dark frames,
and two changing clock samples (226 and 496 changed pixels) after 12.10 seconds.
The focused `AsphaltDuell` window then received a 10-second DirectInput-style
extended scan-code event through `SendInput`: scan code `0x48`, E0 extended
flag, one key-down, one key-up, and no key-up error. The X11 XTEST attempt
remains a separate unsuccessful result; this run verifies the Win32 path.

The car ROI stayed pixel-identical through runner second 121. It then changed
by 17,384 pixels from 121→124, 18,438 from 124→127, and 18,247 from 127→133.
The isolated screenshots show the car crossing the bridge, then reaching a
bend and a later track section; `LAP 1` appears at 124. The live wheel-spin
field changed from `0.0` to `5.767767`, `4.442408`, and `0.147262` at those
moving samples. The mode-1 surface origin moved from `[291,205]` to `[291,199]`
at 124, then returned to `[291,205]`. These independent image and memory
changes establish forward movement in the gated test; they do not establish
that every key-delivery path or vehicle state is equivalent to the physical
keyboard.

The scan-code run report SHA-256 is
`933460da8e893b3e2f1814489445035c65e314efd92c1e0c78ce072f100baea1`; its
buffer-free DAT trace SHA-256 is
`bfbb1a64ec358be7ed181a25cdc8086fb9f2f0be12e120be25a2d8c660cd7e9d`. The
seven screenshots, including the picker label and movement timeline, remain
under the ignored run directory.

### Live `FUN_0044c0c0` arguments and map-buffer matches

The static callsite `FUN_00423c50` calls `FUN_0044c0c0` at VA `0x423d9d`
(canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, Ghidra
Evidence `ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745`).
The loader `FUN_0044c6f0` sets the map object's cell pointer at `+0x27b0`,
packed-span pointer table at `+0x27b4`, X bounds at `+0x27c4/+0x27c8`, Y bounds
at `+0x27cc/+0x27d0`, row stride at `+0x27d4`, and row count at `+0x27d8`
(Evidence `ev_17660f4a2f24134ff4f99a101763fff8d603519be75c2dff3e190db2381a448b`).
The row stride and row count are the respective max-minus-min bounds. The
bounded visibility payload parser decodes the same selector-backed DAT grids
without retaining their payload bytes.

The schema-12 probe derives the live caller base independently from the
renderer row-pointer field `+0x29c` minus caller offset `0x450` and the
parallel run-count field `+0x2a0` minus caller offset `0x754`; both derivations
must agree before it follows the caller. It then reads the map pointer at
caller `+0x414`, the output run-record pointer at `+0x44c`, row-pointer table
at `+0x450`, scratch pointer at `+0x750`, fixed per-row scratch stride `0x180`
words, and run-count table at `+0x754`. It reads the map's bounded cell grid
and span-pointer table with `process_vm_readv`, retaining only hashes, bounds,
counts, and pointer summaries. The call's stack-local projected rectangle
and camera-offset values are not retained at the post-frame sample and remain
unobserved.

Each run held the visibly confirmed picker selection at Multi / row 5. The
initial-course capture passed its active-clock gate; the desert and two-arrow
captures show nonzero race-clock values in the isolated root screenshots. No
driving key was sent in these map-only runs. All three selected map payloads
were fully read from the pinned DAT archive with zero failed reads, and the
live cell bytes matched the decoded candidate byte-for-byte:

| Course selection | Isolated run / sample | DAT read | Runtime bounds `[minX,maxX,minY,maxY]` | Live cells / SHA-256 | Row runs / flags / mask |
| --- | --- | --- | --- | --- | --- |
| Initial green/hillside | `20261103T034450Z-1272501`, 118s; clock gate passed | DAT 0: 3,088,384 bytes in 31 reads | `[116,257,47,75]` | 3,948 / `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2` | 114; 0:50, 1:64; `0x6` |
| Desert, one next-arrow step | `20261103T034722Z-1273408`, 119s; HUD `00:09.65` | DAT 1: 4,026,544 bytes in 41 reads | `[139,273,31,93]` | 8,308 / `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` | 82; 0:40, 1:42; `0x6` |
| Two next-arrow steps | `20261103T034208Z-1271649`, 121s; HUD `00:04.57` | DAT 2: 3,430,440 bytes in 35 reads | `[112,263,52,88]` | 5,436 / `8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8` | 109; 0:48, 1:61; `0x6` |

Reproduce the three map captures with a mounted, read-only copy of the pinned
ISO (replace the path below with its mount point):

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course initial --select-row 5
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course desert --select-row 5
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course second-next --select-row 5
```

To reproduce the gated forward-input experiment, add
`--advance-race-start --drive-forward --drive-input-method win32-scancode` to
the `second-next` command. That action waits for the race-start gate before it
sends any key. All three map runs completed the isolated runner with status 0;
the bounded Wine game process ended at its configured timeout (status 124),
and post-run EXE/DAT checks matched the canonical hashes.

For all three comparisons, the live row stride and dimensions match the
decoded payload, and every cell byte is exact. The race-renderer row-run
arrays contain 32 readable rows and flags 0/1; none of those flags overlaps
mask `0x6`, so no run is suppressed in these samples. Different capture
clocks and projected positions mean the 114/82/109 run totals are course-
correlated, not a causal comparison of the DAT maps. This closes the earlier
DAT-to-native-builder pointer/content hypothesis for selectors 0, 1, and 2.
It does not read the game's selector-pair fields directly, observe a
mask-suppressed run, connect the map to the viewer, or close original-image
parity. The 104-resource viewer matrix remains 104/104 passing, while its
visibility stages remain `NOT_APPLIED` and reference rows remain
`NOT_COMPARED`.

Schema-12 report SHA-256 values are `c5659a6359c7620d36bbba12a310d7e19b72648a164ebc9e8fd00da9443c2785`
for the two-arrow run, `6ff5cde4a0455898308e52c9f4241ed9722ea9d345b235af3da125c6c0ccb34c`
for the initial course, and `9023e79d77633425f43bae3963a54c1516c2454e0fcf0716b4a955aa31e476be`
for the desert course. Their buffer-free DAT trace SHA-256 values, in the same
order, are `ac5dd9277b5c9efc800e7e2ff9c7d827fd86e97d1e59117c143ae591b8cb470c`,
`8659704493e365157d199d0280c2548f618b7972b28348ea7143ca115f479ba4`, and
`c59f8e1bb8983d27011a77095b9cd528b173bf552ebd768e451cd34439bfc1d5`. All
run artifacts remain under ignored `analysis/raw/`.

### Row-2 runtime selection during gated forward motion

Run `20261103T040213Z-1276330` kept the default picker selection at row 2;
the isolated 90-second screenshot visibly labels it `Straßenkreuzer`. The
active race renderer `0x20bbeac` uses mode 1, has 198 live vertices and 318
faces, and its seven live material buffers match DAT 261 / variant 8 at all
seven timeline samples. The 134 source XYZ triples match the live prefix with
zero residual after translation `[0,138,0]`; the remaining 64 vertices match
the generated wheel profile within one coordinate unit. This directly extends
the earlier Micro and Multi race samples with a second selected model's race
renderer and material.

The Win32 scan-code helper waited for 74 green-lamp pixels, two dark frames,
and two changing race-clock samples (416 and 337 changed pixels) over
12.14 seconds. It then sent Up (`0x48`, E0 extended) for 10 seconds with one
key-down and one key-up and no release error. A 110×80 RGB crop at
`[225,145,335,225]` had 0 changed pixels through 118 seconds, then 7,344,
8,642, and 8,615 changed pixels over 118→121, 121→124, and 124→130. The
screenshots show the car leaving the start area and progressing across the
bridge and around the next bend. Wheel spin changes from `0.0` through
`0.441786`, `5.964117`, and `3.092505` in the moving samples.

The complete live DAT 2 grid remains bounds `[112,263,52,88]`, 5,436 bytes,
and SHA-256
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8` at all
seven samples. The same renderer's row-run table contains 121 runs through
118 seconds, then 46 at 121 and 36 at 124/130. Its mask stays `0x6`; flags
change from 0/1 to 0 only, so this capture still observes no mask-suppressed
run. The map is stable while the output rows change during motion. This
confirms the live builder is using the selected DAT 2 map across the moving
sequence, but does not isolate which camera/input value caused each row-table
change.

The direct mode-1-surface-to-screenshot comparison in this probe is explicitly
not frame-locked; its pixel scores are excluded from appearance-parity claims.
The contact sheet and screenshots remain under the ignored run directory. The
report SHA-256 is
`70e518f93b373c7c23cd3a47b21bf301606823cbd4608dea123a47e7fe19d8b5` and the
buffer-free file trace SHA-256 is
`ac77e1349fd924d5792141bc14cd04c8fcecfa2b01069198742a10a8f5fe51e7`.
Original-image status remains `NOT_COMPARED`, viewer visibility remains
`NOT_APPLIED`, and the DAT-map selector plus frame-local projection
rectangle/camera offsets remain open. The 104-resource v26 baseline was not
rerun or changed.

### 2026-11-03: root-field trace, live DAT 2 suppression, and gated motion

Run `20261103T042902Z-1282621` repeats row 2 on the two-arrow course and adds
`--trace-resource-selectors`. The opt-in sampler runs in the race probe's
process lineage, validates the root and picker-child vtables (`0x45ccac` and
`0x45c1c4`) plus the eight-entry model table, and samples the root at 100 Hz.
Across 2,600 readable records, the selected-row field changes `0 → 1 → 2`
while root `+0x3054/+0x3058` and state `+0x3034` remain `(0,0)` and `0`.
There are no selector-pair transitions. A further 310 teardown records are
unreadable and excluded from that count. This rules out the sampled pair as
the vehicle-row selector; it does not identify the DAT-map selector.

Static context is bound to canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Ghidra assembly Evidence `ev_38e1b09ba925d2d4937e8c87b2ab53de3cfdc719de7940f481560e0c731b742f`
shows the `FUN_00423c50` argument setup at call VA `0x423d9d`, and pseudocode
Evidence `ev_ac3b31668d896e68efc58db8622fefe623402b073791d17323a16636eb9c2d5c`
describes the `FUN_0044c0c0` map-object field reads. The separate root-field
candidate is accessed by the `FUN_0041ac40` path in assembly Evidence
`ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae` at
`0x419a66`; caller Evidence `ev_a493cbd682746fc440a669ef3310f47864cb7994f6da154a0376b90515783f3a`
resolves its direct caller at `0x419347`. This static path identifies the
candidate fields that were sampled; it does not assign them the DAT-map
selection meaning.

The same run recovers the `FUN_00423c50 → FUN_0044c0c0` caller layout from the
live row-pointer and run-count arrays: subtracting `0x450` and `0x754` yields
the same caller base `0x1ff598`. That caller's `+0x414` points to map object
`0x1fb61c`; the observed call arguments include its run-record output, row
pointer output, per-row scratch buffer, 384-word/768-byte scratch stride, and
run-count output. The post-frame probe does not retain the frame-local
projected rectangle or camera offsets.

The map object's bounds `[112,263,52,88]`, 151-cell row stride, and all 5,436
cell bytes match DAT 2 exactly at every one of the seven captures (grid
SHA-256 `8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`).
The renderer keeps mask `0x6`. Row output is 121 through second 118, 117 at
121, then 55 at 124 with 16 flag-`4` rows suppressed, and 36 at 130 with only
flag `0` remaining. This is the first sampled mask-overlap case in the
two-arrow race sequence.

The race-start gate observed 74 green-lamp pixels, two dark frames, and HUD
clock changes of 406 and 311 pixels before sending Up (`0x48`, E0 extended)
for 10 seconds. In the `[225,145,335,225]` car-region crop, 121→124 and
124→130 change 7,496 and 8,150 pixels; the reviewed isolated screenshots show
the car leaving the start area and progressing along the course. These
post-gate changes are movement evidence, not a frame-locked appearance score.

Reproduce with the canonical read-only ISO mount:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course second-next --advance-race-start --drive-forward --drive-input-method win32-scancode --select-row 2 --trace-resource-selectors
```

The report SHA-256 is
`284e1efe6e0cab95c5a7422f78c3c92533c1c410a491929c3087c3c73364f4f7`; the
selector poll SHA-256 is
`072e58bbe990f8659cc90cbab9a051707a2957cf5fcbeb6515328dde13991fab`; and the
buffer-free file-access log SHA-256 is
`574b0bdce6e9092f1be7be23bbf05ffcde52d702a02f6e27269e987e1fa8343a`. The
private captures, poll records, and contact sheet remain under ignored
`analysis/raw/`. The 104-resource viewer pipeline was not changed or rerun;
its visibility stage remains `NOT_APPLIED`, and original-image comparisons
remain `NOT_COMPARED`.

### 2026-11-03: cross-course control rejects the row-run caller pair

The race probe now samples two candidate fields at the caller base recovered
from the live row-pointer and run-count outputs, then evaluates the pinned
`FUN_0044ed60` table formula. The base is `0x1ff598` in both captures; the
pair reads are explicitly exploratory because the static identity between
this output-array base and the lookup function's `this` object is not
established. Static context is bound to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`:
`FUN_00423c50` callsite Evidence
`ev_38e1b09ba925d2d4937e8c87b2ab53de3cfdc719de7940f481560e0c731b742f` and
`FUN_0044ed60` lookup Evidence
`ev_f5a09f6503ca2a790b6a8ecfca55fc6c5f48e2f248ccfd16746e7e806b0e784b`.

| Course | Isolated run / capture | Caller-base pair | Table result candidate | Exact live grid | Race evidence |
| --- | --- | --- | ---: | --- | --- |
| Initial | `20261103T045149Z-1288685`, 115s | `(0,0)` | DAT 0 | DAT 0; 3,948 bytes; SHA `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2` | Four active-clock captures passed; no driving input |
| Desert | `20261103T045437Z-1290115`, 116s | `(0,0)` | DAT 0 | DAT 1; 8,308 bytes; SHA `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` | Race HUD showed `00:09.31`; no driving input |

The second row is the control: although the candidate pair and lookup result
remain `(0,0) → DAT 0`, every live cell byte and all map bounds match DAT 1.
This rejects the sampled caller-base pair as the active DAT-map selector; it
does not resolve which other runtime field supplies the selected map ID. The
same live map-object pointer and output-array base recur across both runs.
The picker frames visually confirm `Straßenkreuzer` / row 2, keeping vehicle
selection fixed. The DAT 0 and DAT 1 file traces also each read their matching
catalog entry exactly (3,088,384 bytes in 31 reads and 4,026,544 bytes in 41
reads, respectively), alongside the exact in-memory grid comparisons.

Reproduce each bounded, isolated run with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course initial --select-row 2
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course desert --select-row 2
```

The DAT 0 report and file-access trace SHA-256 values are
`a4441971ea24622e4a4ea58029ae6c50e858a5fb56d0d22d625606313ee63e85` and
`e53a6d3f22d3f1d4294666e749a438ffdea38c46ec67d7949ec0ce413ab76ea3`. The DAT
1 report and trace SHA-256 values are
`b8cec18a17b97102f7a510e8025bc8b55c1b3735f8a07e4b325339c1e01367c5` and
`1495798130146985bfb102df8800f12792950ac047a91a80752294c892fe7695`. Reports,
traces, and screenshots remain under ignored `analysis/raw/`. This cycle
changes no viewer behavior: the 104-resource pipeline remains intact, course
visibility stays `NOT_APPLIED`, and original-image comparisons stay
`NOT_COMPARED`.

### 2026-11-03: repeatable row-2/row-3 race projection fit

The probe now fits DAT source XYZ to the live renderer's transformed vertex
fields at record `+0x0c`, decoded as signed Q16.16 by the pinned
`FUN_00413a60` path (RVA `0x13a60`, pseudocode Evidence
`ev_91245fdd6828efdb1d703de65bf736fdaf9a56e585099af8eb38652a06e04af8`,
assembly Evidence
`ev_dfa4bfe408c803c61f48620de79f3e70aa247124a39dd31921930adf38d24bac`; EXE
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`).
Both captures are isolated desert/DAT-1 races at runner second 116. The picker
screenshots visibly confirm the selected vehicle labels, and all live material
buffers match variant 8.

| Vehicle | Run | DAT / source vertices | Live vertices | Source-to-live input offset | Mode-1 surface origin / size | Surface-to-screenshot |
| --- | --- | --- | ---: | --- | --- | --- |
| Straßenkreuzer / row 2 | `20261103T050636Z-1294593` | DAT 261 / 134 | 198 | `[0,138,0]` | `[285,202]` / `170×36` | 1,234/1,758 exact; 1,758/1,758 within 1 channel level |
| Kleinlaster / row 3 | `20261103T051004Z-1295831` | DAT 300 / 146 | 210 | `[0,187,0]` | `[289,197]` / `162×42` | 1,394/1,952 exact; 1,952/1,952 within 1 channel level |

For all 134 row-2 and 146 row-3 source vertices, the observed transformed
coordinates fit the same 3×3 linear map within one Q16.16 unit. Target axes
are rows and source axes are columns:

```text
[[ 0.097229004,  0.097229004,  0.000000000],
 [ 0.014953613, -0.014968872, -0.058135986],
 [ 0.045684814, -0.045669556,  0.023513794]]
```

The source-to-projected translations are `[83.417603,25.934296,-6.302399]`
for row 2 and `[80.181824,30.200821,-8.540207]` for row 3. Factoring each
directly observed source-to-live input offset yields `[70,28,0]` and `[62,33,0]`.
This demonstrates a repeatable linear transform across two model rows in this
course/start capture; the remaining translation varies by row and is not yet
assigned a native semantic. The report retains hashes and aggregates, not raw
vertex records.

The DirectDraw surface comparisons include only fully covered horizontal
pairs; they are not frame-locked. Their all-within-one-channel result supports
the sampled RGB565 conversion on these two captures, but it is not a matched
viewer-to-game parity result. Both live map grids still match DAT 1 exactly.
No driving input was sent. The 104-resource viewer remains unchanged, its
course-visibility stage stays `NOT_APPLIED`, and original-image comparisons
stay `NOT_COMPARED`.

Reproduce with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course desert --select-row 2
python3 analysis/scripts/probe_mcr06_race_visibility.py --iso '/run/media/nerver/Asphalt Duell' --course desert --select-row 3
```

The row-2 report/file-access hashes are
`b191b633d7961b2ed2b8096c325ca0ed20d284006e56975d1e4bfdb2cb5233d2` /
`cc6932965c848ce293cdacde1b7c19944d5fafbd83f6bd82229bbc8572805fad`. The
row-3 values are
`2831ee0ac6cb74101112c5b0beb63c15f9e912991cd4a551b7cab2ac1c6c1ada` /
`c350a31b4e19c0894ba2fa4930dcc102d1de6ede5d96f537e166c41b54a08e0e`. All
runtime reports, traces, and screenshots remain under ignored `analysis/raw/`.

### 2026-11-03: triangulate the visibility-map owner and call inputs

Static evidence is pinned to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_004215c0` is the only resolved direct caller of `FUN_00423c50` (callers Evidence
`ev_c09281f4e216854aaa4796ecd7ab8e27530d4a9afdd96f3b5a8dfb235a1fb4f3`). Its
assembly Evidence `ev_2e34fed33de669c8ef63b885b52e28b5e11c9fe237e18776465bdfe3c6282d6d`
shows call `0x421880` passing `param_1 + 0x843c` as the scene-renderer `this`.
The same function's pseudocode Evidence
`ev_8f0b6da565075284bc1ca1424657e2921e608da73f97ac9f438b5d88b9a82994` passes
`param_1 + 0x44c0` as `this` to `FUN_0044bd80`. In `FUN_00423c50` assembly
Evidence `ev_38e1b09ba925d2d4937e8c87b2ab53de3cfdc719de7940f481560e0c731b742f`,
`0x423d82` loads the `FUN_0044c0c0` map object from scene `this + 0x414`, and
`0x423d9d` calls the grid-to-row-run helper.

For every compared live sample below, both output-table addresses independently
recover scene `this = 0x1ff598`. The sampled map pointer is `0x1fb61c`; therefore
`scene_this - 0x843c` and `map_pointer - 0x44c0` both equal `0x1f715c`.
This cross-check was present in the initial-course row-2 run
`20261103T045149Z-1288685`, the DAT-1 row-2 run
`20261103T045437Z-1290115`, and both DAT-1 projection runs
`20261103T050636Z-1294593` / `20261103T051004Z-1295831`. The addresses are
specific to this Wine allocation; the supported result is the matching static
offset lineage across DAT 0 and DAT 1 and across two selected vehicles. This
establishes the parent/map-object pointer relationship. It does not recover the
resource ID or prove which field selects DAT 0/1/2.

The row-3 post-render sample reports the live helper pointers as map `0x1fb61c`,
run records `0x1f8b9fc`, row-pointer output `0x1ff9e8`, scratch buffer
`0x1f939fc`, and run-count output `0x1ffcec`. Static call arguments identify
the scratch stride as `0x180` words (768 bytes). Assembly also shows the
remaining inputs: a four-integer projected rectangle on the caller stack, then
the caller's projected X and Y coordinates after subtracting half the viewport
width and height. The live probe reads the persistent pointer fields after the
renderer has written its outputs; it does not stop at `0x423d9d`. The stack
rectangle and projected X/Y values remain unobserved at call entry.

The probe now reports this owner lineage and stops rereading the rejected
`+0x3054/+0x3058` selector pairs and the guessed owner ID fields. The candidate
values from the DAT-1 row-2 report (`resource ID 0`, mapped field
`1073741824`, pair `(0,0)`, table result `DAT 0`) contradicted the exact DAT-1
live grid and remain rejected. The next high-value runtime capture is a
bounded call-entry observation of `0x423d9d` inside the isolated Wine runner,
focused on the local rectangle and projected X/Y arguments. No further offset
search is justified by the current evidence.

The existing 104-resource viewer pipeline was not changed or rerun. Its course
visibility remains `NOT_APPLIED`, original-image rows remain `NOT_COMPARED`,
and these race samples sent no driving input.

### 2026-11-03: capture active-race map-helper arguments

The next bounded run passed the private-Xvfb smoke and reached the active race
without sending movement input. At runner second 100 the detector required the
green start lights, their clearance, and two advancing HUD-clock samples. It
observed 92 green pixels and clock-region changes of 514 and 339 pixels over
22.21 seconds. The same run's 90-second picker capture visibly confirms row 2
as “Straßenkreuzer, schlechte Kurvenlage, keine Beschleunigung, aber schnell.”
Its 130-second capture shows the selected car on the desert start line after
the race clock advanced.

Wine's process list exposed one unnamed child under `explorer.exe`; the trace
attached to that candidate using its hexadecimal Wine PID. A one-shot software
breakpoint then fired at `FUN_0044c0c0` entry (VA `0x44c0c0`), and the sampled
post-render process was `AsphaltDuell.ex`. The call-entry and memory outputs
agree: `ECX` is map object `0x1fb61c`; argument 2 is row-pointer table
`0x1ff9e8`; argument 5 is run-count table `0x1ffcec`. Both output tables
independently recover caller base `0x1ff598` (`-0x450` and `-0x754`). The
map-object and caller-base offset derivations still meet at `0x1f715c`.

| Entry value | Directly observed value | Evidence boundary |
| --- | --- | --- |
| `ECX` / map object | `0x1fb61c` | Register at function entry |
| arg 1 / run-record output | `0x1f8b9fc` | Stack at function entry |
| arg 2 / row-pointer output | `0x1ff9e8` | Stack at entry; equals post-render table |
| arg 3 / scratch buffer | `0x1f939fc` | Stack at function entry |
| arg 4 / scratch-row stride | `0x180` = 384 words = 768 bytes | Stack at function entry |
| arg 5 / run-count output | `0x1ffcec` | Stack at entry; equals post-render table |
| arg 6 / local rectangle | pointer `0x1f51e0`; signed endpoints `[286,214,374,242]` | Local memory read while stopped at entry |
| arg 7 / transformed X input | raw `0x1677` (5751) | Stack at entry; units unresolved |
| arg 8 / transformed Y input | raw `0x8d5` (2261) | Stack at entry; units unresolved |

The static caller establishes that args 7/8 are transformed object X/Y after
half-viewport subtraction. Their scale and units are still unresolved. The
rectangle was sampled directly, but this capture does not establish endpoint
inclusivity or prove a frame-locked match to the car's pixel bounds. The live
map cell hash `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1`
matches DAT 1 exactly (bounds `[139,273,31,93]`, 134×62 cells); the row-2
renderer uses DAT 261 variant 8, mode 1, with 198 vertices and 318 faces.
Its post-render row table contains 36 readable rows and 90 runs, with run
flags 0/1 split 45/45. This verifies the selected model, loaded map, and
helper call together for this sample, while the field that selects DAT 0/1/2
remains unresolved.

Reproduce with the canonical read-only ISO mounted locally:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/ISO mount' --course desert --select-row 2 \
  --trace-map-call-entry
```

The schema-v14 report SHA-256 is
`5595d5675bf9f25f057dda8ebd00cab3502a7b3151cc367c4bed65b61b82b055`; its
call-entry log SHA-256 is
`a6b9382859c90bdb30da2572c0de71e99a97ee1eb6a974dfe5e3102b4cb3781c`. The
picker and active-race PPM SHA-256 values are
`51ebae50f18425cde6cf315ed472e50d454eac50e8ace1e4dcabeedaf8a21a96` and
`a47f3d669a8a93770c66327c94f85564ac6c3c0c72af7b5a31e53830976e66f1`.
Post-run repository and mounted-media EXE/DAT hashes matched the canonical
pins. The runner reached its 185-second bound (exit 124) after the scheduled
captures; its Wine/Xvfb cleanup completed. All artifacts remain ignored under
`analysis/raw/`.

This cycle resolves the previously missing helper call-entry values and
visually confirms the selected picker row, but it does not improve the
104-resource viewer's appearance yet. Keep course visibility `NOT_APPLIED`
and original-image parity `NOT_COMPARED`; no mask has been applied to viewer
faces. The next visual measurement can compare the captured rectangle to a
frame captured at the same breakpoint, without guessing the projected-value
units.

### 2026-11-03: compare the map-helper rectangle with its paused frame

The follow-up retained the same desert/row-2 setup and passed the race-start
gate (92 green pixels, then two advancing clock samples). The helper breakpoint
captured the private-Xvfb root while stopped at `FUN_0044c0c0`; it sent no
movement input. The breakpoint frame and the scheduled runner-second-130 frame
are byte-identical (SHA-256
`17eae3dc3c8d30094d5061ef5578cfbdbf1001b20e71297cb38513958013dbb9`). The
frame visibly shows the yellow Straßenkreuzer on the desert start line and an
advanced race clock. The picker capture separately confirms the full row-2
label.

The entry-time rectangle remains `[286,214,374,242]` (88×28 endpoint
difference). In a local car ROI `[280,200,380,245]`, a reproducible bright-
yellow mask (`R>170`, `G>145`, `B<105`, `R-G<70`) selected 511 pixels with
bounds `[289,200,369,233]`. Of those, 398 (77.89%) fall inside the helper
rectangle; 113 fall outside. The largest body clusters (220 pixels at
`[289,214,351,229]` and 94 at `[338,217,360,229]`) are inside. The separate
85-pixel roof cluster at `[336,206,359,215]` contributes only five pixels
inside the rectangle. This rules out treating the sampled rectangle as the
full visible yellow-car bounding box in this frame. The color mask is not a
full silhouette segmentation, and the measurement does not establish the
rectangle's semantic meaning or endpoint convention.

The machine-readable pixel comparison SHA-256 is
`ba036715568cccb7ae039e3feec7a624362a25436788a2f2eba930053db5feff`; it records
the ROI, predicate, connected components, and interpretation boundary. The
schema-v15 runtime report SHA-256 is
`e2c291bbb20d69511186231e6dc74ead9214172edbeb37bd48f0e27d1c07b18d`, and the
call-entry log SHA-256 is
`77b6544785a5c7e68dd30124d7f3b5d99c47a78f5c79e624c42bf09543f95c14`. The
picker screenshot SHA-256 is
`51ebae50f18425cde6cf315ed472e50d454eac50e8ace1e4dcabeedaf8a21a96`. All
captures remain under ignored `analysis/raw/`; the pinned EXE/DAT hashes and
private-Xvfb smoke passed, and the runner completed its bounded cleanup.

This is a measurable same-frame relation for one selected vehicle, not a
rendering-parity result. The 104-resource pipeline was not changed or rerun;
visibility remains `NOT_APPLIED`, and original-image parity remains
`NOT_COMPARED`. The next high-value comparison is the same gated capture for
row 3 to determine whether the rectangle changes with vehicle geometry while
the camera and course remain fixed.

### 2026-11-03: cross-row map-helper projection on desert DAT 1

The row-3 follow-up passed the same active-race gate (92 green pixels; clock
changes 396 and 383) and sent no movement input. Its picker capture visibly
confirms “Kleinlaster, für den Offroad-Fan.” The live renderer is mode 1 with
210 vertices and 347 faces, and its variant-8 model resource is DAT 300. The
map object and its 8,308-byte cell grid are unchanged from row 2; the grid hash
`362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` matches
DAT 1 exactly.

| Picker row | Helper rectangle | Extent / center | Raw projected X/Y | Yellow-mask pixels inside same ROI |
| ---: | --- | --- | --- | ---: |
| 2, Straßenkreuzer / DAT 261 v8 | `[286,214,374,242]` | 88×28 / `[330,228]` | `0x1677` / `0x8d5` | 398 / 514 (77.43%) |
| 3, Kleinlaster / DAT 300 v8 | `[292,216,372,240]` | 80×24 / `[332,228]` | `0x1679` / `0x8d4` | 272 / 439 (61.96%) |

Both pixel masks use the same local ROI `[280,195,385,245]` and predicate
`R>170`, `G>145`, `B<105`, `R-G<70`. Each breakpoint frame is byte-identical
to its scheduled 130-second PPM. In both rows, the visible roof cluster falls
mostly outside the helper rectangle. Row 3 narrows the rectangle by 8×4
pixels and shifts its center right by 2 pixels; projected X/Y change by only
`+2` and `-1` raw units. This verifies row-dependent rectangle values while
the map, course, and near-center projected inputs stay constant. It does not
show that the rectangle bounds the whole model; the row-3 yellow-mask bbox is
75×35 while its helper rectangle is 80×24.

The cross-row calculation SHA-256 is
`16ce7d30fb5ff27d970f321bd5582de085fbb94a689d0438f4d34bcc766e59a9`. The
row-2 and row-3 schema-v15 report hashes are
`e2c291bbb20d69511186231e6dc74ead9214172edbeb37bd48f0e27d1c07b18d` and
`f965d73c3d89f12bcc49adba3f92a302c735662fd85767aff98d3054f365e322`; the
row-3 call log SHA-256 is
`cc29bd8882b4cf12404e116f6755cfc686159f1cfc841ff92be1add417fbdeac`. Both
runs matched canonical repository and mounted EXE/DAT hashes, passed private
Xvfb smoke, and cleaned up at the 185-second runner bound. Evidence stays in
ignored `analysis/raw/`.

This cycle converts the previous single-row rectangle hypothesis into a
cross-row observation and rules out a full visible-car bounding-box reading
for both samples. The viewer still does not apply the course mask, and no
viewer-vs-game parity score changed. The next runtime investigation is the
DAT-backed map initialization boundary (`FUN_0041dd00` / `FUN_0044c6f0`) to
identify which input buffer selects DAT 0/1/2, rather than revisiting the
rejected owner-field guesses.

### 2026-11-03: loader resource ID matches all three live course grids

The loader-entry capture in run `20261103T064400Z-1334458` hit
`FUN_0044c6f0` at VA `0x44c6f0` in the pinned EXE. Static `FUN_0041dd00`
assembly reads `owner+0x414b0` before the loader call (Ghidra Evidence
`ev_1d63a4269d14c802451fdc488a9a112770a42f6ed621e5196d1fd3fe5d9b4831`; the
loader call is also present in pseudocode Evidence
`ev_95c398843afa98951b069b860197b294d1a5415d7cf81fb3c6c414a03b9f6b96`). At
entry, `this=owner+0x44c0=0x1fb61c`, `owner=0x1f715c`,
`owner+0x414b0=1`, and the payload pointer is `0x21ebbd8`; header word `d6` is
`0x2074` (8,308). A later memory sample in the same run reads the same map
object and matches all 8,308 grid bytes to DAT 1, hash
`362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1`.

The memory probe now samples the same owner field without a debugger attach.
Across the initial and two-arrow courses, its value matches the exact live DAT
grid ID; the desert value is independently observed at the loader call entry:

| Course / vehicle row | Run / sample | `owner+0x414b0` | Live map bounds `[minX,maxX,minY,maxY]` | Exact live grid match |
| --- | --- | ---: | --- | --- |
| Initial green/hillside / row 2 | `20261103T070354Z-1341610`, 115s | 0 | `[116,257,47,75]` | DAT 0, 3,948 bytes, `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2` |
| Desert / row 2 | `20261103T064400Z-1334458`, loader entry | 1 | `[139,273,31,93]` | DAT 1, 8,308 bytes, `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` |
| Two next-arrow steps / row 2 | `20261103T070641Z-1342579`, 118s | 2 | `[112,263,52,88]` | DAT 2, 5,436 bytes, `8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8` |
| Desert / row 3, Kleinlaster | `20261103T071243Z-1345313`, 116s | 1 | `[139,273,31,93]` | DAT 1, 8,308 bytes, `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` |

The initial and two-arrow race samples keep row 2 / DAT 261 variant 8. Their
renderer mask is `0x6`, with 122 / 121 valid row runs carrying flags 0/1 and
no suppressed runs. The two-arrow screenshot shows active HUD time `00:09.39`.
On the desert, changing the picker row from Straßenkreuzer / DAT 261 to
Kleinlaster / DAT 300 changes the renderer from 198/318 to 210/347
vertices/faces, while the sampled textures still match variant 8 and the map
field stays 1 with the same exact DAT 1 grid. This directly cross-checks the
field against a vehicle change. The 90-second picker screenshot visibly shows
“Kleinlaster, für den Offroad-Fan.” (SHA-256
`60bf76f7e01d65868251d9dfe585cf1f7be469e714ebfb59be9a5663653234c9`); the
116-second race frame shows HUD `00:07:07`. The direct desert loader hit ties
value 1 to the passed payload and later grid. Together these course and
vehicle samples resolve `owner+0x414b0` as the DAT map resource ID for the
tested canonical choices; the rejected `+0x3054/+0x3058` pair remains
unrelated. The loader run's later 130-second window showed a Wine
Debugger/Program Error modal, so it contributes loader and process-memory
evidence only, not a healthy visual frame.

The selector probe report hashes are
`eb44b58ccffe04d9fafa72b931fd1beb477b9923d99bbe277ee9b7001d6073f8` (initial),
`b5db49dfbcd846bfd19296efec5e826b88c7ce40281e7fbcc17e18dd82c1d70f` (desert
loader capture), and
`bec658812cc969c0f83c653341d6d1fef81351e564e34113ae871cd6378fd515`
(two-arrow), and
`aea58e46cdbf9ca44d73f028ad34407eabc37deb5ab644928b8f1eb71e372988`
(desert row 3). The loader GDB log SHA-256 is
`404b00388c68f43477b16d9f72ed4362df3ccf7536d401006aee660a2e09c0d7`. Raw
reports and captures remain under ignored `analysis/raw/`.

### 2026-11-03: repeat gated scan-code motion against a same-second control

Run `20261103T065503Z-1339071` repeats the row-2 / two-arrow course with a
10-second Wine `SendInput` Up hold. The revised gate saw 74 green-lamp pixels,
two dark frames, and a HUD clock change from its pre-countdown baseline plus a
further active-play change (269 and 473 pixels) after 13.72 seconds. The helper
reported foreground window class/title `AsphaltDuell`, scan code `0x48/E0`,
`key-down=1`, `key-up=1`, and no release error. The initial stricter gate run
`20261103T064843Z-1336070` sent no input because its shared timeout expired
before clock confirmation; it supplies the matched no-input captures.

The same-second comparison checks that both runs use picker row 2, the same
course, and DAT 261 variant 8. At runner seconds 118 and 121 the 640×480
screens differ only in the HUD clock (91 and 110 changed pixels); the 100×60
car-neighborhood ROI is identical. After the gated hold, the 640×480 viewport
differs by 282,511/307,200 pixels at second 124 and 288,497/307,200 at second
130; the car-neighborhood ROI changes by 4,971/6,000 and 4,582/6,000 pixels.
The original screenshots show `LAP 1` on the bridge at 124 and the car farther
along the course shoulder at 130. Runtime memory keeps renderer `0x20bbeac`,
model DAT 261 / variant 8, mode 1, 198 vertices, 318 faces, and all seven
variant-8 material matches. Sampled wheel spin changes from `0.0` before
motion to `1.472621` at 124 and `2.72435` at 130; steering remains `0.0`.
These are close post-capture memory samples, not frame-locked graphics
measurements. This verifies the Win32 input path and a changed live race scene;
it does not measure reconstruction parity.

Reproduce the controlled run and pixel report with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 2 \
  --drive-forward --drive-input-method win32-scancode
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T065503Z-1339071 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T064843Z-1336070 \
  --seconds 118 121 124 130
```

The controlled report SHA-256 is
`e89786b7eba28be8b1a4996a44bfffb8b60e1431752724b8622020de2eee8b7f`; the
same-second pixel report SHA-256 is
`52effcd182c98fdc02c67c7eed6ef107609f82f74120be6c97d43ab58cd0bfe2`. PPM
hashes and per-region counts are in that ignored report. The 104-resource
viewer was not changed or rerun; all 104 stages remain at their prior status,
course visibility remains `NOT_APPLIED`, original-image parity remains
`NOT_COMPARED`, and PR #8 remains Draft.

### 2026-11-03: row-0 gated acceleration with a same-second no-input control

The isolated input run `20261103T071937Z-1347788` uses picker row 0. Its
90-second screenshot visibly identifies **Micro**; the vehicle-confirmation
sequence then enters the two-arrow course. The canonical executable and DAT
hashes match the pinned build. The private-Xvfb smoke completed before Wine
started. At the race-start gate, the detector saw 74 green-lamp pixels, two
dark frames, then HUD-clock changes of 332 and 459 pixels over 12.06 seconds.
Only after that gate did the Wine helper call `SendInput` with Up scan code
`0x48`, extended-key flag set, for 10 seconds; key-down and key-up both
succeeded, with no release error. The gate/helper log SHA-256 is
`136c8e8c7630618f1189980210f612feb5f66f63ddd0ca228a9e030c51068198`.

The same run directly samples renderer `0x20bbeac`: 132 vertices, 184 faces,
and all eight material buffers exactly match variant 8 of the row-0 model,
DAT 274. The first 68 live body vertices are an exact source-geometry match
after the observed row translation; the 64-vertex suffix matches the generated
wheel profile within one source-coordinate unit. The probe's Q16.16 affine fit
also matches the DAT 274 body vertices at the recorded samples. The course
field reads 2, and its 5,436-byte live cell grid exactly matches DAT 2
(`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`). This
adds a different selected vehicle to the runtime row-0/variant-8 and
course-resource observations.

The wheel-spin field is `0.0` at runner seconds 106, 112, 115, and 118, then
`4.761476` at 121, `5.154175` at 124, and `5.325981` at 130; steering remains
`0.0`. The race images at 106 and 118 have the same car-neighborhood pixels,
even though the clock advances. At 124 the input image shows `LAP 1` on a
later course section; at 130 it shows the car farther along. These memory
samples are taken after scheduled screenshots and are not frame-locked.

A separate no-input run, `20261103T072540Z-1350582`, repeats the same row-0
selection, course clicks, and screenshot seconds. Its picker image also
visually confirms Micro; its race image at 130 remains on the bridge with lap
0. The manifest records the exact runner argv and environment, and the
runner's hash-check file matches the canonical build. Same-second RGB
comparisons are:

| Runner second | Changed pixels in 640×480 viewport | Changed pixels in 100×60 car ROI |
| ---: | ---: | ---: |
| 106 | 0 / 307,200 | 0 / 6,000 |
| 112 | 115 / 307,200 | 0 / 6,000 |
| 115 | 115 / 307,200 | 0 / 6,000 |
| 118 | 249 / 307,200 | 0 / 6,000 |
| 121 | 249 / 307,200 | 0 / 6,000 |
| 124 | 287,256 / 307,200 | 5,673 / 6,000 |
| 130 | 288,813 / 307,200 | 4,934 / 6,000 |

Through second 121, differences are confined to the HUD-clock region and the
car ROI is identical; at 124 and 130 the car neighborhood and most of the
viewport differ. The capture schedule is matched by runner seconds, not locked
to individual simulation ticks. The result demonstrates a changed race scene
after gated input for Micro and provides a direct no-input control; it does not
measure viewer parity or independently prove the game physics model.

The live map helper's row-run summary also changes during this sequence while
the renderer mask stays `0x6`: the initial 45 runs have flags 0/1 and no
mask-suppressed runs; at second 121 there are 112 runs, including 50 with flag
4 that the probe counts as suppressed; at 124 and 130 there are 30 flag-0
runs and no suppression. This is one post-capture memory sample per scheduled
frame. The temporal change is observed, but flag 4's role in this moving
state, and whether the brief overlap indicates visibility, clipping, or a
sampling boundary, remain unresolved.

The direct mode-1 RGB565 buffer comparison is not frame-locked. Before input,
the sampled surface is within one RGB level at all 1,121 compared pixels; at
the 124-second sample only 65 of 1,115 pixels are within one level. Treat this
as evidence that the current post-capture read cannot be used as a matched
screen comparison after motion, not as a renderer regression or parity score.

The probe report SHA-256 is
`de76c284900dfe4879ed5635cda5cd4aafdc28363b0417532d2a4c1201ea93ca`; the
input screenshots at 90/106/118/124/130 hash to
`42eb0afae4ec476e9e68130ae134ad778a8c20992793eb3b0780b30d85671739`,
`1536a0e441bd38636c70671b3ce2494b8a63fc9b762f5fd2f330f2c1acc1a430`,
`85534a107b06431e408c6858f9444bfdb216c038c7c82a7e94e5f23c7dac2e5b`,
`ab40e0fc7d9eda6439caede74c43066ac87572993c129321c9c7c2e3bb24f5dc`, and
`729e8c85a2acca795abc4cdb1c08d9e2a56746411be3f653a08d6af0374a3f5d`.
The no-input manifest SHA-256 is
`7e5651044e7c00e815404392d6c2a75ee84a10e6786e670f4eb4818bae99b1c1`; the
same-second comparison report is
`263b4b9ffda4c930db1d251ef0e48fd4ed88b145153aefe033708bc0ba17f1fa`.
The row-0 single-run timeline calculation is
`915d3d9aba22166f5474c2f1b0857744a2a45233920a0f120e3f8cc4703cef09`.
Raw images and reports remain under ignored `analysis/raw/`.

Reproduce the input run with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode
```

Recreate the no-input side with the same row/courses, click schedule, and
capture seconds:

```sh
MCR03_TIMEOUT_SECONDS=136 MCR03_CAPTURE_DELAY_SECONDS=130 \
MCR03_CAPTURE_SCREEN=1 MCR03_TRACE_FILE_IO=1 \
bash analysis/scripts/run-mcr03-wine.sh \
  --skip-trailer-after 15 \
  --click-after 37 82 110 --click-after 39 82 110 \
  --click-after 47 82 398 --click-after 49 82 398 \
  --click-after 56 530 410 --click-after 58 530 410 \
  --click-after 65 443 449 --click-after 67 443 449 \
  --click-after 78 530 373 --click-after 81 530 373 \
  --capture-at 84 --click-after 85 466 373 --click-after 88 466 373 \
  --capture-at 90 --click-after 92 438 432 \
  --click-after 96 513 238 --click-after 99 513 238 --capture-at 102 \
  --click-after 103 443 449 \
  --capture-at 106 --capture-at 112 --capture-at 115 --capture-at 118 \
  --capture-at 121 --capture-at 124 --capture-at 130 \
  '/path/to/read-only ISO mount'
```

Run the same-second comparison after recording the direct runner control in
`no-input-control-metadata.json` beside its hash checks and captures:

```sh
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T071937Z-1347788 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T072540Z-1350582 \
  --seconds 106 112 115 118 121 124 130
```

This cycle adds verified row-0 selection and motion behavior but no viewer
change. The 104-resource pipeline was not run; course visibility remains
`NOT_APPLIED`, original-image parity remains `NOT_COMPARED`, and PR #8 remains
Draft. The next high-value capture is a later moving helper-entry sample plus
a DirectDraw surface read locked to that same frame, followed by a repeated
sample of the transient row-run flags.

### 2026-11-03: moving-frame `FUN_0044c0c0` entry for Micro

Run `20261103T074017Z-1356229` repeats the row-0 Micro / DAT 274 variant-8
selection on the two-arrow course. The isolated Wine runner passed its Xvfb
isolation smoke before launching the hash-pinned EXE and DAT. It observed 74
green-lamp pixels, two dark frames, and two advancing HUD-clock comparisons
before sending Up with Win32 `SendInput` scan code `0x48/E0` for ten seconds;
key-down and key-up both succeeded. The later screenshots show `LAP 1` and the
car on the next course segment. The input gate log SHA-256 is
`0cc693fe39ad0ebb89674fd2c5ddfbd39ad035260dfbcf2b73f4da09e3`.

After the drive began, a second active-clock gate passed at runner second 120
(two clock changes of 2,473 and 2,460 pixels after 4.46 seconds). WineDbg
stopped at `FUN_0044c0c0` VA `0x44c0c0` while the car was moving and captured
the private-Xvfb root at that pause. Entry values were `ECX=0x1fb61c`, run
records `0x1f8b9fc`, row-pointer table `0x1ff9e8`, scratch buffer `0x1f939fc`,
stride `0x180` words (768 bytes), and run-count table `0x1ffcec`. Both output
table formulas derive caller base `0x1ff598`. The direct signed rectangle is
`[303,219,359,237]`; projected X/Y are raw `0x16d5` and `0x5a6`, with units
unresolved. The row-0 course field is 2 and its complete live cell grid again
matches DAT 2 exactly (SHA-256
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`).

The paused frame visibly shows `LAP 1`. A same-frame bright-yellow threshold
over ROI `[280,195,385,245]` selects 211 pixels with predicate `R>170`,
`G>145`, `B<105`, and `R-G<70`. Under the comparison's half-open rectangle
convention, 84 pixels (39.81%) fall inside and 127 outside; the threshold-mask
bounds are `[294,199,357,233]`. The largest 58-pixel roof-color component is
outside the helper rectangle. This is a color-threshold comparison, not a full
vehicle silhouette, and the helper's native endpoint convention remains
unverified. The raw projected X/Y units and rectangle semantics are therefore
still open; the measurement does not justify changing the viewer.

The entry map pointer equals `0x1fb61c` in each of the seven scheduled
post-render samples from seconds 106 through 130. The corrected report stores
that pointer correlation separately and leaves call-local rectangle/X/Y only
under `map_helper_call_entry.observed_call`; scheduled screenshots and memory
samples are not frame-locked to the breakpoint. The paused-frame hash is
`186293472c3979db0847b2106dece9cd446f750a32cd0869a5a2c816c9dc14dd`; the
pixel-comparison report hash is
`364e76ea929391d75acf777ee15ab0b35fbd584680a7182abe989729d17407d3`, the
WineDbg log hash is
`9c30c2af388417fa4bef811c741072e261eb7f5f32788a70f00bba18e6e41397`, and the
corrected runtime report hash is
`54a133b079a9784cc7230a917a12271e4c9a7713059b69c39e4ac3d3d627532e`.
These files and all screenshots stay under ignored `analysis/raw/`.

Reproduce the gated drive and moving call-entry capture with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive
```

This cycle verifies the DirectInput-path concern does not block automated
movement: the bounded Win32 scan-code path already moves this selected car
after the race-start gate. No game-viewer code or 104-resource pipeline was
changed or rerun. Course visibility remains `NOT_APPLIED`, image parity remains
`NOT_COMPARED`, and PR #8 remains Draft. The next runtime pass should sample a
later helper call and the DirectDraw surface at the same pause before drawing
conclusions about rectangle bounds or appearance.

### 2026-11-03: repeat the moving helper entry at runner second 124

The follow-up run `20261103T075427Z-1365816` holds the same row-0 Micro,
DAT 274 variant 8, two-arrow course and post-start Up input schedule. It moves
only the later debugger gate from runner second 120 to 124. The first green-
lamp/active-clock gate again passed before sending Up for 10 seconds; the
second active-clock gate then passed at second 124 with clock changes 2,447
and 2,426 after 3.64 seconds. The game remained on `LAP 1` at both paused
captures.

The second `FUN_0044c0c0` entry returns the same map object (`ECX=0x1fb61c`),
buffer pointers, caller base `0x1ff598`, and rectangle `[303,219,359,237]` as
the runner-second-120 sample. Raw projected X changes from `0x16d5` to
`0x16d7` (+2); raw Y remains `0x5a6`. The same-run live owner field remains 2,
and the full 5,436-byte grid still matches DAT 2. The screen-space rectangle
therefore remains unchanged over these two moving snapshots while its raw X
input changes slightly. The screenshots are not simulation-tick-locked and
do not establish whether the rectangle is a crop, clip region, or vehicle box.

The reproducible threshold comparison reports 211 then 210 yellow-mask pixels
in the same 105×50 ROI. Under the same half-open calculation, 84/211 (39.81%)
then 96/210 (45.71%) lie inside the unchanged rectangle; the largest
threshold component remains outside. Between paused frames, 280,957/307,200
viewport pixels and 4,967/5,250 ROI pixels change. This confirms a different
visible scene at the later active clock but does not score viewer parity or
assign native endpoint semantics.

The later WineDbg log SHA-256 is
`418bb5826db86b3c61e49f9f348529597f9d425c809a45c30822189625e13015`, its
paused-root SHA-256 is
`af1831bb4e4895422d8721c9fbf4aab9de90ec8c28cb5632df2242bbfb9c8f3a`, the
corrected runtime report SHA-256 is
`bda569f33cd734ebda492d63c54bb7bd79badc77b4f5f4eeb357754c667d4e40`, and the
two-frame comparison report SHA-256 is
`931aa98aa15307877b13d5aec7833dc326e24454fe938edf4cbf83890b06964a`. The
scan-code gate log SHA-256 is
`0562a97ed17e5ea654e91df45df1174389e83890a1cda5e63688ad4c98649571`. All raw
files remain under ignored `analysis/raw/`.

The optional later gate is reproducible with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 124
python3 analysis/scripts/compare_mcr06_map_call_rectangle.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/20261103T075427Z-1365816 \
  --reference-run analysis/raw/runtime-traces/mcr03/followup/20261103T074017Z-1356229
```

This repeat added a verified time-varying input (`+2` raw X) but no rectangle
change and no viewer improvement. A later cycle now binds the projected writer
to a DirectDraw-locked pixel pointer and follows the call through the main-view
Flip; the visible Xvfb root still does not change at those pause boundaries.

### 2026-11-03: bind projected vehicle writes to DirectDraw Lock and Flip

Isolated run `20261103T094746Z-1410795` used the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
catalog SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
picker capture at second 90 visually shows `Micro` and hashes to
`d2e19cf7605be64ee96db8c00314fd448af76588ab75f651fd677818d33a32c6`; its live
renderer is row 0 / DAT 274, with eight of eight texture buffers matching
variant 8. The live course grid matches DAT 2 exactly (5,436 bytes,
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`). These
scheduled memory reads and the later call-entry pause share the same process,
but are not simulation-tick-locked.

The Win32 `SendInput` Up scan-code `0x48/E0` was sent for 10 seconds only after
the race-start gate saw 74 green-lamp pixels, two dark frames, and two advancing
HUD-clock intervals. Key-down and key-up succeeded. At `FUN_0044c0c0` entry
(VA `0x44c0c0`, RVA `0x4c0c0`), the selected renderer is `0x20bbeac`, owner
scene `0x1ff598`, and map object `0x1fb61c`. The caller rectangle is
`[302,225,358,235]`; raw X/Y are `0x138d/0x63c`, with units unresolved. The
first return row contains `(275,371,0)`; the next contains
`(275,318,0)`, `(318,320,4)`, `(320,371,0)`. These are observed output
triples; code `4` and the numeric coordinate units remain uninterpreted.

The pinned-build REA bundle ties this call path to static evidence:

- `FUN_004215c0` / `ev_14d228ca4e6502b423204254e9ebddbcdd7bb34a503dcb32bcc2cdcba72eb735`
  calls `FUN_00441710` and passes its output pointer and half-pitch to
  `FUN_00423c50`.
- `FUN_00441710` / `ev_9fe633a7b6322b8a0f2d3c9c4ec8fbdfc8969b51a4bbe0b464bd17b907823614`
  calls `FUN_004413a0`; `FUN_004413a0` / `ev_1785941200998ff58f507cdf1c11533c40206099c93472be3072cd1157764dbd`
  calls the DirectDraw surface vtable at offset `0x64` (Lock), then writes the
  returned pixel pointer and half-pitch through its output arguments.
- `FUN_00423c50` / `ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a`
  stores the two arguments at renderer `+0x104/+0x108` (VA `0x423ce0/0x423cda`).
  Pinned `FUN_00417050` instructions at VA `0x4171b2–0x4171c8` read those
  fields as the target base and word pitch.

At the callsite `0x421880` (RVA `0x21880`), the runtime pointer/pitch passed to
`FUN_00423c50` are `0x2d20020/640`; the helper's renderer fields match both,
and the call `this` matches the map-helper owner. This directly binds the
`FUN_00417050` target to the pixel pointer returned by DirectDraw Lock in this
run. Between the pre-helper snapshot and the return after `FUN_00413a10`,
235/560 RGB565 words change (41.964%); inclusive changed bounds are
`[302,226,356,234]`. The separate renderer `+0x14c` surface is 640×10 and
remains unchanged (SHA-256
`10b68e3535ed28bb17b3526cd72e7c79b4f4493379fc00fc37116883ee76656e`).

The caller then reaches `FUN_00441650` at VA `0x42190e`; the wrapper invokes
the DirectDraw surface vtable at `+0x2c` (Flip) and returns success (`EAX=1`)
at `0x421913`. At that stop, manager `0x2626ac` contains three distinct COM
surface pointers: Flip target `0x12e0f24`, Lock surface `0x13bfb7c`, and other
surface `0x13bfec4`; its current-unlock slot is zero. The private Xvfb root is
byte-identical at helper entry and after the successful Flip (both PPM SHA-256
`6a746731530b536363e0891d7ade160a4dc441096acafadb43e47d274fc909ed`): 0/307,200
game-viewport pixels and 0/560 pixels in the reported rectangle changed.
Thus, the lock target is verified, but its attachment/blit relationship to
the Flip surface and its displayed-pixel path remain unresolved. Do not treat
the target-buffer delta as a visible-frame delta or as viewer parity.

Reproduction and comparator:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 116
python3 analysis/scripts/compare_mcr06_call_consumer_surface.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/20261103T094746Z-1410795
```

The runtime report SHA-256 is
`898d3cfbd0b4d4ea48283d32ea788503393198e7c0152a871288c86c02475ec2`; the
comparison report SHA-256 is
`a94f6dce73050db623acc092d7fe4e8272f911d05ed0c1d804d5cfdad7898584`; the
WineDbg aggregate log SHA-256 is
`d057f6eab0749717c18355590e00186371f0653b75203cdf7767f6c2af48c6d6`. Raw
screenshots and memory captures stay under ignored `analysis/raw/`. The
104-resource viewer pipeline was not changed or rerun; course visibility stays
`NOT_APPLIED`, original-image parity stays `NOT_COMPARED`, and PR #8 remains
Draft. The follow-up below arms the two statically identified Blt callsites in
the interval; neither ran before Flip return. The surface path remains open,
and repeating those same callsite probes without a new call-graph lead is low
yield.

### 2026-11-03: bound the transfer-call interval and compare gated forward motion

Run `20261103T095847Z-1413386` uses the canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The second-90 picker screenshot visibly confirms `Micro`; its SHA-256 is
`3c2614a2b514c87a395880076d2c1667e128663cbbe9b50a2c23baa039a72107`. The
runtime report selects row 0, whose variant table maps variant 8 to DAT 274;
the two-arrow course is DAT 2. The report and gated input log record the green
lamps, two dark frames, advancing race clock, and successful Win32 `SendInput`
Up scan code `0x48/E0` held for 10 seconds. The input gate took 11.23 seconds
after its runner-second-106 schedule point.

At `FUN_0044c0c0` entry (VA `0x44c0c0`, RVA `0x4c0c0`), the projected region is
`[303,213,359,237]` and raw X/Y are `0x11da/0x6d0` (units unresolved). The
directly matched DirectDraw Lock target is `0x2d20020` with word pitch 640.
Across the helper and `FUN_00413a10`, 544/1,344 RGB565 target words change
(40.476%; inclusive bounds `[303,214,357,236]`). The separate mode-1 surface
is 640×24 and its 15,360 words remain identical. The main-view
`FUN_00441650` Flip returns success at VA `0x421913`; its Flip, Lock, and other
COM pointers are `0x12e0f54`, `0x13bfe74`, and `0x139c1cc`. The private Xvfb
root hash is unchanged across helper entry and Flip return
(`7ec0b9b5ab3796affa80ed9a962c75e986fff84b37d84e1b1ac31c0ea56ef424`), so
the changed Lock target is not evidence of a displayed-pixel delta.

Static disassembly of this pinned executable identifies
`FUN_00441b60` (RVA `0x41b60`) calling `IDirectDrawSurface4::BltFast` at VA
`0x441b8b` (RVA `0x41b8b`), and `FUN_00441de0` (RVA `0x41de0`) calling
`IDirectDrawSurface4::Blt` at VA `0x441e39` (RVA `0x41e39`). One-shot WineDbg
breakpoints at both instructions were enabled only after the active-race map
helper entry. Neither breakpoint fired before Flip return. This is a bounded
negative result for that interval; it does not show that the calls never run
elsewhere. The WineDbg log is SHA-256
`737d3d3e88e56214b328c8c0888080f75d1204bb93ffbec95a69b6fa3493a8df` and the
runtime report is
`49c6e6199e20f04dd87fa1dff28531ba3b36f30ec724b1c25f430db44a5bbc38`.

The gated-input run and no-input controls use the same runner schedule, row 0,
course `second-next`, and row-to-DAT table. At runner second 118 the car-neighbor
ROI is identical (0/6,000 pixels); because the gate delayed Up until about
second 117, this is only an early-in-hold sample. At second 130, after the
10-second hold and release, the input screenshot shows `LAP 1` and the car has
passed the start section; the no-input screenshot still shows `LAP 0` at the
start line despite a later displayed race clock. The matched comparator reports
5,747/6,000 changed pixels in the car-neighborhood ROI and 286,198/307,200 in
the viewport. These are same-runner-second captures, not frame-locked ticks;
they directly support forward motion from the gated Up path but do not recover
physics values or establish viewer appearance parity.

The 118-second comparator report SHA-256 is
`54e067166edfebfead254d2a9da51ceb62f88253dea6331e9922b328686114a2`; the
130-second comparator report is
`19d93a30ff86fc79b52b50f70f391caf2a9de967b83d9ec5963a017345e7d283`. The
input run screenshot hash at 130 is
`7ec0b9b5ab3796affa80ed9a962c75e986fff84b37d84e1b1ac31c0ea56ef424`; the
no-input screenshot hash is
`7dce2cb44d844c6a5fe89b2b680bbc6493718e6ac9b6c449b5cd1cd640a6e76d` and its
report hash is
`41dd08690ada72a1afac0abf1b3041643c418f4600bb023f47b1103fb96f9be9`. That
control's optional map-helper WineDbg attach timed out after 12 seconds
(`map-call-entry.log` SHA-256
`67d5e7b503381bea2d6184ad246529592342d6d9a0e801f9ddfaac6748cd4b1f`), but
the scheduled screenshot, report, and canonical hash checks were written and
the pixel comparison completed. It supplies no call-entry memory evidence.

Reproduction:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 116
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --trace-map-call-entry
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T100339Z-1414652 \
  --seconds 118 --output analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386/same-second-control-pixel-diff-at-118.json
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T100637Z-1415625 \
  --seconds 130
```

This cycle verifies the race-start scancode path and produces a measurable
original-game motion reference. It does not change the 104-resource pipeline.
The next visual pass can use the now-confirmed Micro/variant-8 identity and
active-race captures against the diagnostic viewer; the DirectDraw presentation
path should be revisited only with a new static or runtime call-graph lead.

### 2026-11-03: compare the live-confirmed Micro variant against a fresh picker image

The second-90 image from `20261103T095847Z-1413386` visibly identifies the
selected vehicle as `Micro` / row 0. Its SHA-256 is
`3c2614a2b514c87a395880076d2c1667e128663cbbe9b50a2c23baa039a72107`. Later
in this same run, the race renderer's eight sampled texture descriptors all
match variant 8 exactly; row 0's variant table maps variant 8 to DAT 274. The
existing v26 viewer capture for model 0 / variant 8 / DAT 274 is SHA-256
`d40c67f471f1dacb2c3dfbd64226fc5e65043c10cc1cfe6aec23a34b091f062b`.

The current picker crop was reranked against all 13 v26 model-0 viewer captures
using four hue-histogram settings. DAT 274 / variant 8 ranks first in all four
settings; the next candidates are DAT 278 / variant 12 in the first three and
DAT 273 / variant 7 in the high-saturation setting. This independently agrees
with the live texture-buffer match, but it is color-only evidence and not a
texture-placement or lighting match. The ranking report SHA-256 is
`1ad848b929d9ecf775964b2548ce6deb89d9eab47e676b5aa7d2fb073b50f664`; the
all-variant contact sheet SHA-256 is
`910086f8889508c12ad768119763f64823d9113a67d94c62ee9e67fc084cb7e0`.

For shape, the current original picker crop was compared to the existing v25
angle sweeps for model 0 variants 0 and 8. Both score best at viewer angle 0°.
Variant 8 reaches 0.844442 independently normalized silhouette IoU and
0.838557 scale-preserving IoU; its captured bounding box is 0.974359 of the
original width and 0.976744 of its height, with a center alignment shift of
`(-3,+1.5)` pixels in the comparison crop. Variant 0 is nearly identical in
silhouette (0.845839 IoU), as expected when the body geometry is shared. This
is a useful matched-model shape result, but the old sweep, crop normalization,
and translation fit do not establish native camera placement, pixel parity,
lighting, or runtime visibility. The score report SHA-256 is
`50fc46c32aa0827220051747c5a4e82bb7267a545a347276d6632c7fc215711f`; the
visual angle sheet is
`2cd04985edfcc25eb5a824926ac87d5336baffaa702e4fb7a0dfce2a94fe1465`.

Reproduction commands:

```sh
python3 analysis/scripts/render_mcr06_variant_review.py \
  --capture analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386/picker-90s.ppm \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --model 0 --first-dat-id 266 --label 'Micro picker | live DAT 274 variant 8' \
  --output analysis/raw/mcr06-current-micro-picker-v26-variant-review.png
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --capture '0=analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386/picker-90s.ppm' \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --allow-subset --output analysis/raw/mcr06-current-micro-picker-v26-color-ranking.json
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image 'Micro-2026-11-03=analysis/raw/runtime-traces/mcr03/followup/20261103T095847Z-1413386/picker-90s.ppm' \
  --candidate '0=analysis/raw/mcr06-angle-sweep-model0-v0-native-viewport-v25-retry1' \
  --candidate '8=analysis/raw/mcr06-angle-sweep-model0-v8-native-viewport-v25' \
  --output analysis/raw/mcr06-current-micro-silhouette-v25-sweep.json
```

The 104-resource viewer pipeline was not modified or rerun. This cycle
strengthens runtime variant selection and one-row color/shape comparison, but
does not change the 104/104 original-pixel-parity status (`NOT_COMPARED`).

## 2026-11-03: gate runtime face samples through the projected pixel consumer

Two isolated Wine runs add a bounded runtime trace from a live vehicle face to
the mode-1 RGB565 resolve. Both passed the private-Xvfb isolation smoke and
canonical media hash checks for executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
active-race gate observed 74 green-lamp pixels plus advancing HUD-clock
samples before each one-shot debugger capture. No movement input was sent in
these face samples; they verify race-phase rendering state, not acceleration.
The picker screenshots visibly identify row 0 as `Micro` and row 2 as
`Straßenkreuzer`.

In run `20261103T103056Z-1421599`, row 0 selects DAT 274 / variant 8. The live
renderer enters `FUN_004142e0` at face 53 with three corners, selector 2, UVs
`(16384,-1441)`, `(14214,-115)`, `(15860,-112)`, and `(40,17,47)` live vertex
indices. The live source tuple and UVs match DAT 274 face 53 in the pinned
payload (payload SHA-256
`138fc9b700d5496e3597573bb9cde3b0a563a076b390c870ee4dcd41ec1a36e7`). The
sample instruction at VA `0x41480a` reads offset 1981 / byte 118 from the
64x32 descriptor and the post-store site at `0x41481c` writes palette word
`0xbde0` at scratch `(74,3)`. `FUN_00414d00` then resolves the same scratch
surface to the view's locked target (`0x2c70020`, pitch 640) at screen
`(339,209)`. Its two source words `0xbde0` and `0xad40` resolve to `0xb580`,
which matches the target word. The captured screen pixel is `(181,178,0)`;
floor-scaled RGB565 expansion (`channel*255/max`) is `(180,178,0)`, within
one channel level.

Run `20261103T103659Z-1422956` visibly selects row 2 / `Straßenkreuzer`, with
live texture buffers matching DAT 261 / variant 8. Live face 118 has selector
4, UVs `(-16025,346)`, `(-14097,316)`, `(-16339,210)`, and corner indices
`(67,56,74)`; these match DAT 261 face 118 in the pinned payload (SHA-256
`466a4fe374acb49c76145daf4c42664482c88d5dfed383c8a5e79dacb46748ca`). The
64x128 descriptor sample at offset 321 is byte 194 and writes palette word
`0xc605` to scratch `(119,7)`. Before resolve, that scratch pixel no longer
contains the face's store. The resolver sees `0xffe6` in both source lanes and
writes `0xffe6` to target screen `(344,209)`; the target matches the pair
average. The captured screen RGB at that coordinate is `(255,255,49)`, exactly
the floor-scaled RGB565 expansion of `0xffe6`. The overwritten scratch value
establishes that this face's texel was not the final composed value at that
location; the writer that replaced it was not identified.

Both `FUN_0044c0c0` entry captures bind the helper's `this` pointer
`0x1fb61c` to the scene's visibility-map field and caller scene object
`0x1ff598`; the row-pointer and run-count output bases independently derive
that same caller object. The runtime rectangle and raw offset arguments differ
by selected row: Micro has `[303,219,359,237]` with raw X/Y `0xf85/0x7cb`,
while Straßenkreuzer has `[286,214,374,242]` and `0xf7a/0x7cf`. The offsets'
units and the rectangle's complete semantic role remain unresolved. These
captures establish the call-local map pointer, buffers, rectangle and values;
they do not independently snapshot the map cells at the helper breakpoint.

The row-2 trace also captures the mode-1 surface and a successful main-view
Flip, but the locked surface COM pointer (`0x12e491c`) differs from the Flip
surface (`0x13bfcf4`) and no Blt/BltFast transfer call was observed between
the helper and Flip. Root PPMs at helper entry and after Flip are byte-identical
(`aff58bf...`); the one-pixel color agreement therefore does not establish
that this resolve caused the displayed pixel. For row 0 the corresponding
entry and post-Flip frames are also identical (`926a8e10...`). This closes a
two-model face-sample-to-locked-target trace, not full frame presentation,
native picker projection, or all-resource appearance parity.

Trace artifacts remain ignored under `analysis/raw/`. Report SHA-256 values
are `440fa5d1816d6a62f6ab45cec5d864f60b70cbf6b65bba282b856e7593fa6267`
(Micro) and
`4337213d99c37b8424ebde2d614f8c07a870e47eb9a8fd8cb3d142510b6f22b6`
(Straßenkreuzer). The GDB logs are
`d50474be717fd3b89cf410b53ee633f03948e5902caa727cd776622192aeb015`
and `5a15593327220b1e7e8a7cc629de9960253dbdaa61d76251da85eb70b1c10677`;
the breakpoint logs are
`093527707d3f4444f8831f3dd45ef89dedeb65010d76eca0cd84d5849f32ff2a` and
`dab5cb05b2621c69e3681145a988250e35d90903aa8d968886e21378f9c0dab3`.

Reproduction commands:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --select-row 0 --trace-map-call-entry
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --select-row 2 --trace-map-call-entry
```

This cycle resolved live corner indices, UVs, selected face texture samples,
palette output, and one mode-1 target pixel on two vehicle resources. A later
moving-frame capture below binds the same Micro face into a gated-drive render
pass. The moving-run DirectDraw trace below also identifies the locked surface
as the backbuffer attached to the main Flip surface. The remaining pixel-level
question is whether a changed resolved face value can be distinguished on the
displayed frame. The 104-resource viewer and its pipeline were not changed or
rerun; its stages remain 104/104 `PASS`, original-image parity remains
`NOT_COMPARED`, per-resource course visibility remains `NOT_APPLIED`, and PR
#8 remains Draft.

## 2026-11-03: trace the same Micro face during gated forward motion

The first runner-second-124 attempt (`20261103T104653Z-1425897`) passed the
race-start gate and delivered Up, but its fixed 136-second process deadline
left 12 seconds for the active-clock gate and debugger attach. Wine exited
before `FUN_0044c0c0` was captured. The same-second motion comparison still
showed the car ROI diverging from the no-input control at seconds 121/124/130,
but that run contributes no face-trace evidence.

The probe now gives during-drive map-call captures a timeout of
`min(180, max(136 + row_schedule_shift, effective_gate_second + 45))`. The
single retry `20261103T105126Z-1427244` passes private-Xvfb isolation and the
canonical EXE/DAT hash checks. Its selected row 0 is visibly `Micro`. The
race-start gate observed 74 green-lamp pixels, two dark frames, and two HUD
clock advances (208 and 414 changed pixels) before Win32 `SendInput` held Up
scan code `0x48/E0` for 10 seconds; key-down and key-up both succeeded. At
runner second 130, the screenshot visibly shows `LAP 1` with the car on the
desert course. Same-second comparison with no-input run
`20261103T072540Z-1350582` finds car-neighborhood deltas of 4,217/6,000,
4,419/6,000, and 4,945/6,000 at seconds 121, 124, and 130; there are no car
ROI differences at 106–118. This confirms post-start movement for this run.

During the moving interval, `FUN_0044c0c0` receives the same Micro helper
rectangle `[303,219,359,237]` as the earlier non-driving sample, while its raw
X/Y arguments are `0x16c5/0x5a4` instead of `0xf85/0x7cb`; units remain
unresolved. The live face-53 selector, DAT 274 source corners and UVs, texture
sample offset 1981 / byte 118, and palette word `0xbde0` repeat. The face
store survives at scratch `(74,3)` and mode-1 resolve writes pair average
`0xb580` to locked target coordinate `(339,209)`, changing the prior target
word from `0xa469`. The active face sample and helper inputs are now observed
after the race has started and while the same run is measurably moving.

The caller-return surface capture is 640x18, clipped to width 56 at origin
`(303,219)`; its pointer matches the DirectDraw Lock output. The main-view Flip
succeeds. GDB reports distinct parent Flip and Lock COM pointers
(`0x13bf83c` and `0x139c6dc`), while the same run's Wine `+ddraw` trace shows
`GetAttachedSurface` on the parent returns surface base `0x139c6d8`, whose
Surface4 Lock interface is `0x139c6dc`. The parent caps are `0x1000c238`
(low DirectDraw caps `0x238`: primary/front/flip/complex); the attached
surface caps are `0x1000401c` (low caps `0x1c`: backbuffer/flip/complex).
This directly identifies the rendered target as the attached backbuffer in
the main Flip chain for this Micro run. GDB still observes no Blt/BltFast call
between the helper and Flip; the complete Wine log has other transfers outside
that bounded interval.

Helper-entry and post-Flip root frames are byte-identical
(`4024be87...`); pixel `(339,209)` reads `(181,178,0)`, within one level of
the resolved word under floor-scaled RGB565 expansion. Thus the attachment
link is now established, but this static screen color does not distinguish
the face update from the preceding displayed pixel.

The movement comparison SHA-256 is
`59034ce9ba52ea135ea260b0b1feebd96d8e2787342ce5bdb9e2fa01ebf5b946`. The
runtime report is
`2f3caa54f4f45634d09d8e9a4957b63c0e61e43bc36d798a15d36778e24ce400`, the GDB
log is `817a7325271455e65647b3928a21612e4dcc1649f41c0849da519247000a56fd`,
the entry log is
`0b74c1c060dff2092367de9d95557db2cde5bc1430cefc9575d62b576d11900f`, and
the mode-1 surface dump is
`f9a9194747367186bd93388c727cbcfad2b41bc9f7a481cb6fb269074e3213ad`. All raw
artifacts remain ignored under `analysis/raw/`.

Reproduction command:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --select-row 0 --trace-map-call-entry-during-drive \
  --map-call-entry-drive-after-second 124
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T072540Z-1350582 \
  --seconds 106 112 115 118 121 124 130 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/race-motion-comparison.json
```

This closes the “did the probe run before the race could move?” concern for
the moving face sample: both input and helper capture occur after start, and
the same-run/no-input image comparison measures car motion. The lock-to-Flip
backbuffer attachment is also verified in Wine's runtime DirectDraw trace.
The precise sampled-pixel change is not distinguishable on the root screenshot,
which already had the same RGB at that coordinate before the resolve.
No vehicle-viewer code or 104-resource stage was changed or rerun; stage
passes remain 104/104, full pixel parity is `NOT_COMPARED`, per-resource
course visibility is `NOT_APPLIED`, and PR #8 remains Draft.

## 2026-11-03: compare visibility-helper output at the same active-race second

The matched pair uses the same pinned EXE/DAT, picker row 0 / Micro, two-arrow
course selection, and active-race gate at runner second 124. The moving run
`20261103T105126Z-1427244` passed the start gate and sent Win32 Up; the no-input
run `20261103T110608Z-1429528` passed the active-clock gate and sent no movement
input. Both helper breakpoints are captured after that gate at runner second
124. Their private-Xvfb images in the `(280,190)-(380,250)` car neighborhood
differ in 4,942/6,000 pixels; the runner-second-130 moving image shows `LAP 1`,
while the no-input image stays at `LAP 0` on the start bridge.

Both `FUN_0044c0c0` calls use rectangle `[303,219,359,237]` and the same
DAT 2 map object (`0x1fb61c`) tied to the scene field. The raw X/Y arguments
are `0x16c5/0x5a4` in the moving run and `0xf85/0x7cb` in the no-input run;
their sample-local application is resolved in the replay section below. The
moving call returns 32 captured triples, all `[283,379,0]`. The raw 32-slot
no-input snapshot decodes to 80 triples (36 code 0 and 44 code 1), including
four full-span `[283,379,0]` records. The pointer-contiguous current-call
prefix is only 26 rows / 64 triples (30 code 0 and 34 code 1); the six later
slots are discontinuous and excluded as stale caller contents.
The same-run post-render memory samples at runner second 130 byte-match the
DAT 2 grid in both reports (5,436 bytes, bounds/layout and the
`owner+0x414b0` resource-ID candidate all agree). Both masks are `0x6`; the
sampled renderer row-run summary is 30 all-code-0 runs in the moving run and
45 runs with code 0/1 in the no-input run. Those later renderer samples are
not tick-locked to the helper return.

This is direct evidence that the helper's returned row-run data changes
between a matched same-second moving and no-input capture while selected
vehicle and course map stay fixed. The pinned write order decodes each triple
as left/right/code; the meaning of code 0 versus code 1 is still unknown, and
the one pair does not isolate movement from every race-state difference. The
screen pixel `(339,209)` is `(181,178,0)` in both call-entry frames; its color
does not identify the cause of the broader output change.

The comparison JSON SHA-256 is
`076c74de8d4b061768ef1a6aac06f4cb637e50363af7c7e9bcdd5792209b556e`. Its
input report is `2f3caa54f4f45634d09d8e9a4957b63c0e61e43bc36d798a15d36778e24ce400`;
the no-input report is
`ee2cecfc21dcd075659c75926d81bb130bf2c9eda05fb632765f025a794b8179`. The
moving run's Wine `+ddraw` log SHA-256 is
`bda05487354776fb554064b1a3662f816e3e3cdda0a1ed31dde2257eff3aedda`; it
records the attached-surface relationship and repeated calls. All artifacts
remain under ignored `analysis/raw/`.

Reproduction commands:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --select-row 0 --trace-map-call-entry \
  --map-call-entry-after-runner-second 124
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --select-row 0 --trace-map-call-entry-during-drive \
  --map-call-entry-drive-after-second 124
```

This cycle converts the former row-code hypothesis into a paired runtime
observation and closes the locked-surface attachment question for Micro. The
follow-up below maps the contiguous helper output back to exact DAT 2 cells;
it does not assign gameplay meaning to code 0 or code 1. The 104-resource
viewer is unchanged and not rerun; stages remain 104/104 `PASS`, image parity
remains `NOT_COMPARED`, per-resource course visibility remains `NOT_APPLIED`,
and PR #8 stays Draft.

## 2026-11-03: replay matched helper rows against exact DAT 2 cells

The new bounded comparator reads the two call-return captures, verifies their
post-run EXE/DAT hashes, confirms the runtime grid still byte-matches DAT 2,
and replays the existing `NativeVisibilityRuns` algorithm with the captured
integer offsets. Its output is
`analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/map-call-dat2-output-comparison.json`
(SHA-256
`2a8df0b3b6509432aec10bb67f7499510aedec04e4f608239c4971160104edfc`).

For the no-input control at runner second 124, raw offsets `0xf85/0x7cb`
translate the projected bounds `[303,219,359,237]` to tile columns 133–135
and tile row 69 in DAT 2. The helper's output extent is `[283,379]`. Only the
first 26 row-pointer slots form a contiguous current-call output; all 26
replay exactly. Slots 26–31 point back into earlier record-buffer locations
and are excluded as stale caller contents. DAT 2 cells `(133,69)` and `(134,69)`
are signed code `-1` at linear indices 2588 and 2589, with 22 and 12 packed
spans. Their 34 code-1 spans account for every nonzero output triple in those
26 rows. Cell `(135,69)`, index 2590, is code zero. For example, output slot 4
uses tile-local row 10 and span 0 from cell `(133,69)` (`0x20/0x03`) to emit
`[283,286,1]`.

For the gated moving call, offsets `0x16c5/0x5a4` translate to columns
191–193 and tile rows 51–52. Row 51 lies above DAT 2's minimum tile Y of 52;
the in-map cells `(191,52)` through `(193,52)` are all zero. The helper model
produces 33 rows, of which the capture contains the first 32; all 32 captured
pointer-contiguous rows match `[283,379,0]` exactly. This matches the paired
runtime change from code-1 spans in the no-input position to clear code-0 runs
in the moving position on the same unchanged DAT 2 grid.

For these two captures, supplying the raw stack values directly as integer
offsets reproduces the captured rows without an extra fixed-point scale. This
is sample-specific behavioral evidence for the projected inputs; it does not
establish a global unit convention or the visual meaning of run code 1. The
moving sample sent Win32 Up only after 74 green start-lamp pixels, two dark
frames, and advancing HUD-clock frames; the control passed its active-clock
gate and sent no driving input. Same runner time is not a simulation-tick
lock, and the unchanged screen value at `(339,209)` does not identify a
code-1 face pixel.

Reproduce the bounded row replay from the ignored captures with:

```sh
python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --moving-run analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244 \
  --no-input-run analysis/raw/runtime-traces/mcr03/followup/20261103T110608Z-1429528 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/map-call-dat2-output-comparison.json
```

The next useful runtime comparison is a projected face whose sample target
falls inside one of the recovered code-1 intervals, so its palette selection
can be checked against the actual locked backbuffer and subsequent frame.
Until then the 104-resource visibility stage remains `NOT_APPLIED`, image
parity stays `NOT_COMPARED`, and PR #8 stays Draft.

## 2026-11-03: correlate runtime picker row, Transporter renderer, and gated motion

Two isolated runs selected the visible `Transporter` from picker row 2 with two
right-arrow clicks, then entered `second-next`:

- No-input renderer sample: `20261103T115038Z-1438751`, capture at runner
  second 118.
- Gated movement sample: `20261103T115943Z-1440549`, capture at runner
  second 130.
- Same-second no-input control: `20261103T120412Z-1441899`, captures at
  seconds 106, 112, 115, 118, 121, 124 and 130.

The pinned executable and DAT hashes match the canonical build in all three
runs. The picker screenshots at second 90 visibly read `Transporter`. In the
two memory-sampled runs, the candidate child field at `child+0x1820` progresses
through rows 0, 1, 2, 3 and 4 as the UI advances; it is row 2 at the second-84
frame and row 4 by the second-90 Transporter frame. The 100-Hz JSONL contains
1,861 readable samples in the no-input run and 2,475 in the gated run. This
cross-check validates the field as the selected picker row for this UI path.
An earlier summary omitted this child field and reported only the separate
`+0x3054/+0x3058` pair, which stayed `(0,0)`; re-reading the raw samples
corrected that interpretation. The pair remains unresolved and is not a
vehicle-selection signal in these captures. The sampler now records candidate
child-row sample counts and transitions explicitly, while retaining the
per-run screenshot and renderer cross-check requirement. The counts above are
computed from the raw JSONL because its aggregate summary predates this code
change; subsequent runtime reports will emit them directly.

At the active-race second-130 sample, the visible selection still matches the
row-4 renderer: all seven sampled material descriptors uniquely match DAT 313
variant 8 within row 4, the 68 source body vertices match the DAT XYZ sequence
under `[0,240,0]`, and the renderer contains 64 additional generated-wheel
vertices. The mode-1 renderer has 184 faces and uses a 154×40 RGB565 output
surface at `[294,200]`. The no-input second-118 and gated second-130 samples
produce the same source-to-live signed-Q16.16 affine transform, with zero
measured residual across all 68 body vertices:

```text
[[ 0.097229,  0.097229,  0.000000],
 [ 0.014954, -0.014969, -0.058136],
 [ 0.045685, -0.045670,  0.023514]]
translation = [75.334961, 26.407471, -10.960693]
```

This fits the transformed model fields, not the final screen origin or clipping
offsets; those remain unresolved. The second-130 surface sample and nearby
screen image compare 1,433/1,975 fully covered RGB pixels exactly, 1,974/1,975
within one channel level, and have a maximum channel difference of 148 on the
remaining pixel. The sample is not frame-locked, so that outlier is not
attributed to a specific renderer stage.

The movement input followed the race-start gate at runner second 106. The log
records 74 green start-lamp pixels, two dark frames, and two advancing HUD
clock intervals (269 and 449 changed pixels) after an 11.31-second wait. Wine
`SendInput` then held Up as extended scan code `0x48/E0` for 10 seconds; both
key-down and key-up succeeded. Against the same-second no-input row-4 control,
the car neighborhood is unchanged at second 118 (0/6,000), then differs by
3,580/6,000 at 121, 5,649/6,000 at 124 and 4,163/6,000 at 130. The gated
screenshots show `LAP 1` from second 121; the controls remain on `LAP 0`.
These scheduled captures share row, course and runner second, but are not
simulation-tick locked.

The second-130 visibility snapshot has 40 valid nonempty row runs, all flag 0,
mask `0x6`, and no suppressed runs. Its 5,436-byte live cell grid exactly
matches DAT resource 2. The no-input second-118 renderer snapshot has 131 runs
with flags 0/1 and also suppresses none. These are separate near-time samples,
not a controlled explanation of the run-count difference or the meaning of
either flag. The map pointer and arrays are reconstructed from live owner
fields after rendering here; this row-4 capture is not a `FUN_0044c0c0`
call-entry trace.

The sample report SHA-256 is
`da102fc951dbafd4b5d650a49d18694e2ffca43b5fb96a48459f42bf2beac9f0`; its
selector JSONL is
`e913b02c9ee4775bc90b20409235fd5af388804db901d3230e94a881441f7a85`, the
start-gate/SendInput log is
`e908f186d2a7dff5a215a2c499c403dc874ef9ab175a2633500cf5e4354d1815`, and the
same-second comparison JSON is
`91f3f8a67fa3836eabc7f4ddc4e13e5b597583a91bbcc02b69dd05793b5b8af0`. The
direct no-input control manifest is
`c41f59d6051d3b8db960f0d2e300913d3bc7dc29ac7264bfeb10d6383fd4ad4b`; its
files and all captures remain under ignored `analysis/raw/` paths.

## 2026-11-03: pause the GDB target-pixel route after repeated internal errors

Three target-pixel attempts at `(305,230)`—runs `20261103T113645Z-1434648`,
`20261103T114157Z-1436126` and `20261103T114628Z-1437483`—all passed the
isolated display and race-clock gates and captured `FUN_0044c0c0` entry, its
row outputs, and the post-`FUN_00413a10` surface. Each then hit the same GDB
18.1 internal assertion at `infrun.c:6830` (`finish_step_over`,
`trap_expected`) before a textured-face target marker or Flip-return capture.
The helper-entry and post-render root images are equal within each run. No
face-to-target attribution was obtained; target pixel status remains unknown.
The repeated debugger failure is the blocker for this instrumentation path,
not evidence of a game crash or of a missing pixel. Further identical GDB
cycles are deferred while runtime memory samples cover selection, active
movement, transformed vertices and the selected DAT 2 grid.

The three GDB log SHA-256 values, in run order, are
`9c80efacef8338d8571e721fd03296a2bf2eb16dcd7378b6f65b3fd7f503cc5f`,
`f71313053eb4cbf9e0d270dfdcf1db2c859e5d0b481c8d5e28d87285c76fa928`, and
`190164aeb5c00a0afe709847fdd5eca42c6340f4ed37aa763ff32eb3471303be`.
Their raw artifacts remain local and ignored. The 104-resource pipeline and
viewer are unchanged; its existing `104/104` stage result is preserved, while
full image parity remains `NOT_COMPARED` and per-resource race visibility
remains `NOT_APPLIED`. PR #8 remains Draft.

Reproduce the gated row-4 run and its pixel comparison with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --drive-forward \
  --drive-input-method win32-scancode --select-row 4 \
  --trace-resource-selectors

python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T120412Z-1441899 \
  --seconds 106 112 115 118 121 124 130 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549/same-second-transport-motion.json
```

The no-input control used the same click schedule and captured the same
runner-seconds without a driving key:

```sh
MCR03_TIMEOUT_SECONDS=136 MCR03_CAPTURE_DELAY_SECONDS=130 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --capture-at 84 --click-after 85 529 373 \
    --click-after 88 529 373 --capture-at 90 \
    --click-after 92 438 432 --click-after 96 513 238 \
    --click-after 99 513 238 --capture-at 102 \
    --click-after 103 443 449 \
    --capture-at 106 --capture-at 112 --capture-at 115 \
    --capture-at 118 --capture-at 121 --capture-at 124 --capture-at 130 \
    '/run/media/nerver/Asphalt Duell'
```

Its hash-checked control manifest is also in
`analysis/raw/runtime-traces/mcr03/followup/20261103T120412Z-1441899/no-input-control-metadata.json`.
For the face-target blocker, the repeated command shape was:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --select-row 0 --trace-map-call-entry \
  --map-call-entry-after-runner-second 124 --texture-target-pixel 305 230
```

## 2026-11-03: compare the row-4 visibility timeline with an active no-input control

The row-4 gated-drive sample above is now paired with a no-driving-input
memory timeline on the same `second-next` course and Transporter selection.
Both runs pass their active-race clock evidence; the control gate reports
changed-pixel counts `[154,195,218]` across captures at seconds 106, 112, 115
and 130. Its runner wrote all seven scheduled renderer samples before the
bounded 136-second timeout; the wrapper records exit status 1 after that
timeout, so this is not a claim about graceful game shutdown.

At seconds 106, 112, 115 and 118, the driven and control samples have the same
40-row table: 131 runs, 60 with flag 0 and 71 with flag 1, with zero mask
overlaps. At second 121, about four seconds into gated Up, the driven sample
has 45 runs: 44 flag 0 and one flag 4. With mask `0x6`, the probe's bitwise
flags/mask predicate marks that record as one mask-overlap run. The same-second
no-input control remains at 131 runs with flags 0/1 and no overlap. This
coincides with the independently measured 3,580/6,000 car-neighborhood pixel
difference at second 121. At seconds 124 and 130, the driven table has 42 and
40 runs, all flag 0; the control remains at 131 runs with flags 0/1.

Every sample in both timelines keeps the same 5,436-byte live map grid, which
byte-matches DAT 2 with SHA-256
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`. The
selected renderer keeps matching DAT 313 variant 8. This paired trace now
observes a transient flag-4/mask-`0x6` overlap in two vehicle rows (the earlier
Micro run recorded 50 such entries at second 121; this Transporter run records
one) and shows none in matched no-input snapshots. It does not identify the
native meaning of flag 4 or prove which face, if any, was omitted from the
display. The reads follow scheduled screenshots, not a locked simulation tick
or a `FUN_0044c0c0` call-entry breakpoint.

The new no-input mode extends `--visibility-timeline` to the gated
`second-next` course and explicitly checks its active HUD clock. The first
invocation exposed and corrected a capture-delay/row-shift calculation bug;
that attempt stopped before memory sampling and is excluded from this result.
The successful control report SHA-256 is
`8686e4af9263791f4527a3fafd8cdd4c2056a4e69d6afcd4d6a478b75364834d`; its
selector summary is
`dca96b06a9f4535bc59a2a8a11dc31229a14aa63210836716c68edca4d868c48`. The
paired row-run comparison is
`b01cf6bf849d473468e0123df418524ff2c759ad8d982182924fca1008840c16`. All
captures and reports stay under ignored `analysis/raw/`.

Reproduce the no-input timeline and comparison with:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --select-row 4 --visibility-timeline \
  --trace-resource-selectors

python3 analysis/scripts/compare_mcr06_race_visibility.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T121843Z-1447331 \
  --seconds 106 112 115 118 121 124 130 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549/same-second-visibility-timeline-comparison.json
```

This establishes a sample-local, cross-row runtime association between gated
movement and transient row-run/mask state. The per-resource viewer visibility
stage remains `NOT_APPLIED`; pixel-level draw omission and mask semantics remain
open. No 104-resource viewer stage changed, and PR #8 remains Draft.

## 2026-11-03: separate Transporter screen position from course-scene change

Extended `compare_mcr06_race_motion.py` with a bounded bright-yellow livery
candidate measurement over the existing car neighborhood `[280,190,380,250]`.
The diagnostic mask is `R>140, G>140, B<125, abs(R-G)<40, G-B>50`; the report
selects its largest 8-connected component and records its pixel count, bounding
box and pixel-centroid. This is a color-mask measurement for the yellow
Transporter capture, not semantic segmentation or a general vehicle detector.

At every matched no-input second, the largest component is 664 pixels at
`[302,200,371,232]`, centroid `[336.974,215.000]`. The gated-input component
matches exactly through second 118. At seconds 121, 124 and 130 its bbox delta
from control is `[0,0,0,2]`, `[-1,0,0,6]` and `[0,0,-1,2]`; centroid deltas are
`[-0.070,0.351]`, `[-0.993,0.450]` and `[-0.033,0.239]` pixels. During the same
captures, 280,803/307,200, 288,513/307,200 and 287,773/307,200 viewport pixels
change, respectively. Thus the livery candidate remains nearly screen-fixed
while most of the viewport changes under gated movement. This supports a
screen-tracking vehicle/camera relationship for this row and course; it does
not identify camera internals or make the binary color mask the vehicle's full
silhouette.

The updated same-second motion report SHA-256 is
`91f3f8a67fa3836eabc7f4ddc4e13e5b597583a91bbcc02b69dd05793b5b8af0`. The local
four-second crop sheet at
`analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549/transport-motion-contact.png`
has SHA-256
`0dc20e8696de3e94409348f81ed790292616dc6a908cfc6f338e6b8e022a1567`. Both
artifacts stay ignored under `analysis/raw/`. The `104/104` viewer pipeline
and its reported stages remain unchanged.

## 2026-11-03: cross-check screen tracking on Micro

The same diagnostic component measurement was applied to an existing matched
row-0 Micro / DAT 274 variant-8 pair on `second-next`: gated-drive run
`20261103T105126Z-1427244` and no-input run `20261103T110608Z-1429528`, at
runner second 130. The screenshot shows `LAP 7` in the driven run and `LAP 0`
in the control; the comparator also verifies matching course, row, and
canonical DAT identity, plus the input gate and successful Wine scan-code
delivery.

The 100×60 neighborhood changes 4,945/6,000 pixels and 288,899/307,200
viewport pixels. The largest bright-yellow component in the control has 199
pixels, bbox `[315,211,354,233]`, and centroid `[337.490,222.852]`. In the
driven capture it has 203 pixels, bbox `[315,209,354,233]`, and centroid
`[337.579,222.599]`: a `[0.089,-0.253]`-pixel centroid delta. Visual inspection
of the zoomed crop confirms this component tracks a central yellow livery
feature, not the Micro's complete silhouette. This independent row therefore
supports nearly screen-fixed vehicle detail while the race scene changes, but
does not establish a universal camera transform or exact body bounds.

The row-0 comparison report SHA-256 is
`0a479d800241ca0de5e9692edd8ad8b9fdef97f3071ba994a1d285d8116684e7`; its local
mask inspection sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/micro-vehicle-mask-check.png`
with SHA-256
`7014ecf839de365ac0199c3c9e95426a5c02337136fd8ec1299425b73d28fd42`. These
ignored captures cross-check the Transporter result. The livery component
remains diagnostic and does not change `NOT_COMPARED` full appearance parity
or the `NOT_APPLIED` viewer visibility stage.

Reproduce the row-0 same-second measurement with:

```sh
python3 analysis/scripts/compare_mcr06_race_motion.py \
  --input-run analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244 \
  --control-run analysis/raw/runtime-traces/mcr03/followup/20261103T110608Z-1429528 \
  --seconds 130 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/same-second-micro-motion.json
```

## 2026-11-03: row-3 helper output and projection under gated motion

Paired isolated calls for Kleinlaster / row 3 on `second-next` now sample
`FUN_0044c0c0` at runner second 124 with and without driving input:

- Gated Up run `20261103T124920Z-1452863` uses DAT 300 / variant 8.
- No-input control `20261103T125342Z-1453946` uses the same row, variant, and
  course, and passes the active-race clock gate without sending a driving key.

Both calls identify the same active mode-1 renderer (`210` vertices, `347`
faces) and the same 5,436-byte DAT 2 grid, SHA-256
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`.

The call-local rectangle is `[292,216,372,240]` in both paused frames. Its raw
X/Y inputs differ: Up uses `0x16a5/0x5a4`, while the no-input call uses
`0xf7c/0x7ce`. Between these independently paused second-124 captures,
287,777/307,200 viewport pixels and 3,489/5,250 pixels in ROI
`[280,195,385,245]` differ. The equal rectangle alongside changing raw inputs
and scene pixels repeats the screen-position association for this model row;
runner seconds in separate runs are not a simulation-tick lock.

The same-frame yellow threshold (`R>170`, `G>145`, `B<105`, `R-G<70`) selects
450 pixels in the moving frame and 416 in the control. Respectively, 283/450
(62.89%) and 246/416 (59.13%) lie inside the helper rectangle. Their largest
8-connected components have 267 and 230 pixels; 259 and 222 lie inside. The
other large yellow components sit above the rectangle, so it is not the full
vehicle silhouette or a complete visible-car bound.

The row-output capture also adds a directly observed movement-associated
change. The no-input call's 26 current pointer-contiguous rows replay exactly
from DAT 2 cells `(133,69)` and `(134,69)`, whose packed spans generate 34
nonzero code-1 intervals; the sixth later pointer slots are stale and excluded.
The moving call captures 32 of 36 expected rows, all matching exactly. Its
in-map cells `(190,52)`, `(191,52)`, and `(192,52)` are zero, so the replay has
no nonzero sources. Raw offsets replay as integer inputs in these two samples;
this does not establish a global unit convention or the visual meaning of
code 1.

The moving run passes the race-start gate before `SendInput` sends Up: 74 green
lamp pixels, two dark frames, then HUD clock changes of 178 and 461 pixels.
The extended scan code `0x48/E0` is held for ten seconds, with successful
key-down and key-up. The screenshots show LAP 1 for the driven run and LAP 0
for the control. The no-input call independently verifies active HUD-clock
changes of 321 and 344 pixels. The runner ends at its configured timeout after
writing all captures; this is not treated as a crash or graceful-exit result.

The moving call also traces face 98 through the pinned `FUN_004142e0` consumer:
selector 4, sample offset 766, indexed byte 65, and palette word `0xffe5`.
The mode-1 horizontal resolve reads `0xce60` and `0xbdc0`, writes expected
RGB565 `0xc600` at `(337,204)`, and the captured target word equals that
expected pair result. The face store itself did not survive composition. At
`(337,204)`, the unchanged paused root pixel is RGB `(197,194,0)`, while floor
expansion of the resolved RGB565 word `0xc600` is `(197,0,0)`: a 194-level
green-channel mismatch. The root screenshot is byte-identical across helper
entry, post-render, and Flip return, so this sample does not establish that
the resolved word caused a displayed pixel.

The comparator `compare_mcr06_map_call_output.py` now accepts all eight
vehicle rows and the three verified course resources (DAT 0/1/2). It validates
the expected row's variant-8 DAT ID, the runtime owner/resource match, the
canonical map payload, and the contiguous output prefix before replay. The
row-3 pair result SHA-256 is
`35859b41db674d12f14479058720066f6ba36560b9641922cb3153b8a1c65946`; the
paused-frame comparison is
`637640a963cda2f627ef3af107cabda1e0590e3a78e5f6c5040c612dde966ede`. The
annotated local contact sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863/kleinlaster-call-rectangle-pixel-pair.png`
with SHA-256
`136c4497b81ecfcc621540042887827623b33a28f52eabe4f4dbd38f323d7f69`. The
runtime report hashes are `ee9471266ca25c2e27ee8b699f5e21a600dea0481461608737f39de484f31ac1`
for the moving run and
`00802944fb77c786193a475f4589dc8bcfd2aa58caee735bbeb1d9b1080a2df7` for the
control. Captures and comparisons remain ignored under `analysis/raw/`.

Reproduce the paired runtime samples and replay with:

```sh
MCR03_TIMEOUT_SECONDS=175 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course second-next \
    --advance-race-start --drive-forward --drive-input-method win32-scancode \
    --select-row 3 --trace-resource-selectors \
    --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 124

MCR03_TIMEOUT_SECONDS=175 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course second-next \
    --advance-race-start --select-row 3 --trace-resource-selectors \
    --trace-map-call-entry --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --moving-run analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863 \
  --no-input-run analysis/raw/runtime-traces/mcr03/followup/20261103T125342Z-1453946 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863/map-call-dat2-output-comparison.json

python3 analysis/scripts/compare_mcr06_map_call_rectangle.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863 \
  --reference-run analysis/raw/runtime-traces/mcr03/followup/20261103T125342Z-1453946 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863/map-call-rectangle-paired-comparison.json
```

This cycle produced a verified cross-row call/output sample and a measurable
same-rectangle/different-map-position comparison. It does not assign native
visibility semantics or close presentation and viewer-parity gaps. The
104-resource viewer pipeline remains unchanged; its full original-image
matrix is still `NOT_COMPARED` and per-resource visibility remains
`NOT_APPLIED`.

## 2026-11-03: direct row-3 output replay on initial course DAT 0

The same Kleinlaster / row 3 / DAT 300 variant-8 selection was sampled on the
initial course in isolated run `20261103T132217Z-1458735`. The private Xvfb
smoke passed; the active-race clock gate observed 383 and 507 changed pixels
after the start lamps were already dark, and sent no driving input. The helper
call was captured at runner second 124. The runtime grid has 3,948 cells,
bounds `[116,257,47,75]`, and matches DAT 0 byte-for-byte (grid SHA-256
`14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2`).

`FUN_0044c0c0` receives the same rectangle `[292,216,372,240]` as the row-3
DAT 2 samples, with raw X/Y offsets `0x1419/0x785` (units remain unresolved).
The output capture contains 32 contiguous current-call rows; all 32 replay
exactly from the pinned DAT 0 grid, while the replay predicts 35 rows. Its
nonzero-source cells span `(169,66)`, `(169,67)`, `(170,67)`, `(171,67)`, and
`(172,67)`. This extends exact helper-output replay to a second course and
directly ties the selected initial-course map to the captured call result; it
does not assign draw/cull semantics to code 1 or explain the three uncaptured
rows.

The same face-98 texture trace reads selector 4, UV sample byte 65 at offset
766, palette word `0xffe5`, and mode-1 pair inputs `0xce60/0xbdc0`. The resolve
writes the expected RGB565 `0xc600` at `(337,204)`. The private root capture
at that point reads RGB `(197,194,0)`, 194 green-channel levels from the
floor-expanded resolve value `(197,0,0)`. Entry, post-render, and post-Flip
root captures are byte-identical with SHA-256
`5375dc8ace28a85df9122cfca9b7ef8b6d4d86692ac9117f110832ad404d88f0`.
The same mismatch repeats in the row-3 DAT 2 no-input capture, so this is a
cross-course appearance observation, not proof that this resolve word caused
the presented pixel.

The comparison report SHA-256 is
`210a3b3a55b36f8e10aae13eb22cb0d82595d389770e5ef3639028dd6656fed7`; the
runtime report is
`1c30f0fb5f4db96ee49085cd5a45c8314018bf20bb6fabd5a58884eea4de7ddf`. The
cross-course contact sheet SHA-256 is
`7db82e54dfa7b3604f51ea7b8b2f2aa99a96d8497ee735d07c992a592ddbbd20` at
`analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735/row3-course-target-pixel-comparison.png`.
The first attempt at this course produced complete call artifacts but exited
nonzero because the GDB wrapper's 12-second process window elapsed after its
capture. That attempt is excluded; the recorded run above repeated it with a
30-second GDB bound and exited cleanly (outer probe 0, bounded Wine game 124).

Reproduce the clean sample and single-call replay with:

```sh
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course initial \
    --select-row 3 --trace-resource-selectors --trace-map-call-entry \
    --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --single-run analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735/map-call-dat0-single-output-comparison.json
```

`compare_mcr06_map_call_output.py` now supports both a single gated call and
the matched moving/no-input mode. The 104-resource viewer pipeline was not
changed or rerun; viewer course visibility remains `NOT_APPLIED` and full
original-image parity remains `NOT_COMPARED`.

## 2026-11-03 correction: sample the target at the next scene-render call

Isolated run `20261103T134051Z-1461740` selected Kleinlaster row 3 / DAT 300
variant 8 on initial-course DAT 0. The private-Xvfb smoke and canonical-media
hash checks passed. The active-race clock gate passed with three successive
change counts of 325, 240, and 325 pixels after the start lamps cleared; no
driving input was sent.

Evidence correction: earlier notes and GDB markers called the call at VA
`0x421880` a main-view Lock. Disassembly of the pinned executable shows the
instruction at VA `0x421880` / RVA `0x21880` is a five-byte call from
`FUN_004215c0` (VA `0x4215c0` / RVA `0x215c0`) to `FUN_00423c50` (VA
`0x423c50` / RVA `0x23c50`); the caller resumes at `0x421885`. Its first
two stack arguments are the render-target pointer and word pitch, which the
run checks against the mode-1 renderer fields `+0x104/+0x108`. The callsite is
a scene-render call, not a DirectDraw Lock. The old logs preserve the pointer
and memory samples; their interpretation is corrected here. The preceding
path calls `FUN_00441710` at VA `0x4217df`; its pinned implementation reaches
`FUN_004413a0`, which invokes the DirectDraw surface vtable's `+0x64` Lock
slot and returns the pixel pointer and half-pitch. The runtime target can
therefore originate from a DirectDraw Lock without `0x421880` itself being
that call.

The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Verify
the corrected call boundary with:

```sh
objdump -D -Mintel --start-address=0x421878 --stop-address=0x42188a \
  '/run/media/nerver/Asphalt Duell/AsphaltDuell.exe'
```

At the mode-1 resolve target `(337,204)`, the render-target word is `0xc600`
at successful main-view Flip return, using target pointer `0x2d20020`. At the
next `FUN_00423c50` scene-render call, incoming target pointer `0x2c70020`
holds `0x52aa` at the same screen coordinate. A private-Xvfb root capture at
that call still reads RGB `(197,194,0)` at `(337,204)`. The root frame hashes
are `2cf57250647ff49209d990c616b89bc934c4a173028911abfc874a9929aeeecc` at
Flip return and
`beffbd5385a31f06ea28b4d92fe11286018f627cdafbc5addaa405195f4b7c96` at the
next scene-render call; only the sampled root pixel is equal, not the full
frames.

The GDB event order also records `BltFast` call site `0x441b8b` after the
successful Flip return and before the next `FUN_00423c50` scene-render call.
At its call boundary, the wrapper fields identify source surface `0x139cdf4`,
destination `0x139d13c`, and `(x,y)=(0,0)` with flags `0x10`. This DAT 0
sample did not capture the transfer return. The two scene-render target
pointers and words establish different target addresses and contents at
successive calls; they do not identify DirectDraw front/back semantics or
pixel causality.

The runtime report SHA-256 is
`505608ffcea2b4ffaa449f0df2856c373cec146640cd44e76e0c64b682282769`; the
single-call DAT 0 replay report is
`782d6ff2542329679dd04c3c02979db733ff071afe506a60d310090456eb791f`. The
corrected ignored contact sheet
`analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740/flip-next-scene-render-pixel-pair.png`
has SHA-256
`1e95d89acb3a6101c5423f57d22cdc186043c91ea732109ff1923dc19d6f0b66`.
Reproduce the bounded call and replay with:

```sh
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course initial \
    --select-row 3 --trace-resource-selectors --trace-map-call-entry \
    --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --single-run analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740/map-call-dat0-single-output-comparison.json
```

This cycle samples the render-target address at Flip return and at the next
scene-render call, with a post-Flip `BltFast` call between them. The specific
transfer result and root-pixel source remain unresolved for this DAT 0 run. No
viewer code or 104-resource pipeline output changed.

## 2026-11-03: direct row-3 output replay on desert course DAT 1

Run `20261103T134648Z-1462921` selected the visible Kleinlaster / row 3 / DAT
300 variant 8 on the desert course. The private-Xvfb smoke and canonical
executable/DAT hash checks passed. The active-race gate in
`map-call-entry.log` records cleared start lamps and two HUD-clock changes
`[209,293]` over 5.05 seconds; no driving input was sent. The independent
race-start screenshot shows LAP 0 with the active course scene, so this is a
started-race sample, not a picker/menu capture.

At runtime, `FUN_00423c50`'s caller-bound map pointer at scene `+0x414`
matches the `FUN_0044c0c0` `this` pointer (`0x1fb61c`). Scene owner `+0x414b0`
reads resource-ID candidate 1; the exact runtime visibility grid matches DAT
resource 1. The grid SHA-256 is
`362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1`, with
bounds `[139,273,31,93]`. `FUN_0044c0c0` uses rectangle `[292,216,372,240]`
and raw offsets `[5753,2260]` (`0x1679/0x8d4`). The single-call comparator
matches all 32 pointer-contiguous captured output rows against DAT 1; the
portable replay expects 52 rows. The touched source cells are
`(188,77)–(191,78)`. The result directly ties the desert owner candidate and
runtime map to DAT 1 and reproduces the captured helper prefix, but does not
assign draw/cull meaning to signed cell codes or explain uncaptured rows.

The same call samples face 98 of the mode-1 renderer (210 vertices, 347 faces).
All eight live material buffers match DAT 300 / variant 8. Its UV corners and
selector match the repeated row-3 trace; indexed sample byte 65 at offset 766
resolves through palette word `0xffe5` to RGB565 `0xc600` at `(337,204)`. The
word equals the resolve at successful Flip return in render-target pointer
`0x2c70020`. At the next `FUN_00423c50` scene-render call, target pointer
`0x2d20020` holds `0x5acb` at that coordinate, while the root capture reads
`(197,194,0)`. This DAT 1 run therefore reproduces the changing-target
observation with the two render-target pointer values reversed from DAT 0 run
`20261103T134051Z-1461740`. The GDB log orders a `BltFast` call after Flip
return and before the next scene-render call. These addresses and words are
sample-local observations; they do not establish surface roles or
displayed-pixel causality.

Static cross-reference: pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0044c0c0` VA `0x44c0c0` / RVA `0x4c0c0`; its caller is
`FUN_00423c50` at callsite VA `0x423d9d`. `FUN_0041dd00` reads owner
`+0x414b0` before passing the selected resource buffer to `FUN_0044c6f0`;
the sampled candidate value 1 is independently checked against the exact DAT
1 runtime grid above. The post-Flip DirectDraw transfer call is at VA
`0x441b8b` / RVA `0x41b8b`; disassembly of the same pinned executable shows
the three-byte indirect vtable call at `+0x1c`, with immediate return site
`0x441b8e` / RVA `0x41b8e`:

```sh
objdump -D -Mintel --start-address=0x441b83 --stop-address=0x441b93 \
  '/run/media/nerver/Asphalt Duell/AsphaltDuell.exe'
```

The runtime report SHA-256 is
`f9598c2fc0e3e0f08b0d7f650b2914d5bf8217965b5058bccdafacfa1f819608`; the
single-call replay JSON SHA-256 is
`c629a0ef02ed558c98c29c63b01d5dc99734e4a77d0ddffe214a96d87af6a92d`. The
helper log SHA-256 is
`e1825d00be9d6d38307b1fbc64d3fbe2370227543b044b5c894ca2c414c996c1`; the
private root capture at the next scene-render call (legacy raw
filename `map-call-next-lock-frame.ppm`) has SHA-256
`eb5c6b065d8eaa8ece0d4bc514a80f4b95506ee69c59cb80ab93f4ab9feef72e`.
The three-course capture sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/row3-three-course-entry-pixel-comparison.png`
with SHA-256
`5fa37c408078232f30822ae61a010f7e0be0fe02265d3b14ede42a103ddb030f`.
Reproduce the sample and replay with:

```sh
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course desert \
    --select-row 3 --trace-resource-selectors --trace-map-call-entry \
    --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --single-run analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/map-call-dat1-single-output-comparison.json
```

This closes row-3 direct helper-output replay coverage across DAT 0, DAT 1,
and DAT 2 using the same selected vehicle row and variant. It does not complete
course visibility in the viewer; that pipeline remains unchanged and
`NOT_APPLIED`.

## 2026-11-03: sample successful BltFast return and the Wine backbuffer trace

Run `20261103T135931Z-1464649` repeats Kleinlaster row 3 / DAT 300 variant 8
on desert course resource 1. The private-Xvfb and pinned-media checks passed;
the active-race gate records two advancing HUD-clock captures `[222,267]`
over 5.07 seconds, with no driving input. The DAT 1 helper replay again
matches all 32 captured pointer-contiguous rows (52 predicted).

The successful main-view Flip returns `EAX=1` at VA `0x421913`; the tracked
render target `0x2c70020` still contains face-resolve word `0xc600` at
`(337,204)`. The wrapper `FUN_00441b60` (VA `0x441b60` / RVA `0x41b60`)
then calls the pinned three-byte indirect vtable instruction at VA
`0x441b8b` / RVA `0x41b8b`; it resumes at `0x441b8e` / RVA
`0x41b8e`. Runtime call fields record destination `0x139d46c`, source
`0x12e50dc`, origin `(0,0)`, flags `0x10`. At the return instruction the
HRESULT is `0` and the tracked target address `0x2cafec2` still contains
`0xc600`. The next `FUN_00423c50` scene-render call receives target pointer
`0x2d20020` / pitch 640, where `(337,204)` contains `0x5acb`. The call's scene
pointer matches the helper owner, and the render-target pointer/pitch match
the live renderer fields.

The same-run Wine `+ddraw` trace corroborates the surface objects and the
successful transfer boundary: its line 175063 records the `BltFast` call on
interface `0139D46C` with source `012E50DC`; lines 175065 and 175076 record
`Lock` on `012E50DC`. Wine reports that locked surface as
`DDSCAPS_BACKBUFFER`, 640×480, pitch 1280 bytes, RGB565 masks
`f800/07e0/001f` (lines 175067–175073 and 175078–175084). The manager's
runtime `lock_surface_com` field is the same COM pointer `0x12e50dc`, and
static `FUN_004413a0` (VA `0x4413a0` / RVA `0x413a0`) evidence shows the
Lock result pointer/half-pitch flow into the renderer. This binds the sampled
scene target to the locked
backbuffer path in this Wine run; it does not assign native Windows surface
roles or establish which later copy supplied the root pixel.

The post-`BltFast` root capture and next scene-render root capture are
byte-identical (SHA-256
`3c783260da72f9921699299b47c4588e5e4324eb724cdc1fed5f0614f2e69697`). They
both read RGB `(197,194,0)` at the marked coordinate, the RGB565 expansion of
`0xc600`. The successful transfer did not change the tracked source-target
word at its return; the next target pointer instead reads `0x5acb`. The
post-Flip and post-transfer root captures differ in 315/307,200 viewport
pixels, but the trace does not link those changes causally to `BltFast` or
identify the displayed pixel's exact source. The corrected ignored sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T135931Z-1464649/flip-bltfast-next-scene-render-pixel.png`
(SHA-256
`37a1b0e60ddff5405f13d0e7a6c55991901039d9a97938e576f8fec4b6083ffa`).

Pinned executable SHA-256:
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Confirm
the two disassembly boundaries with:

```sh
objdump -D -Mintel --start-address=0x421878 --stop-address=0x42188a \
  '/run/media/nerver/Asphalt Duell/AsphaltDuell.exe'
objdump -D -Mintel --start-address=0x441b83 --stop-address=0x441b93 \
  '/run/media/nerver/Asphalt Duell/AsphaltDuell.exe'
```

The private runtime report SHA-256 is
`bc758e664142f5c230ba9335b156150de3d8ff1efc3ce48074708648375a5460`; the
DAT 1 single-call replay JSON SHA-256 is
`566b86b57177a3bfefea85f64324143e83358bbb2d8053d1e0c69e4c04fb58db`. The
helper/GDB log SHA-256 is
`af17c47f7e715f7ea6f911016de982fe490e7853115f9c73743e26b5eff37f97`, and the
ignored Wine trace SHA-256 is
`e0614e5dee2f8dc3b2e967b8bb773e7a2c9a730acc5f994ba79c8210ddee4bf0`. Raw
GDB marker names in this run use the earlier `VIEW_CALLSITE` / `NEXT_LOCK`
labels; the corrected parser accepts those legacy markers while representing
the event as the next scene-render call. New captures use the corrected names.

Reproduce the runtime capture and deterministic helper replay with:

```sh
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course desert \
    --select-row 3 --trace-resource-selectors --trace-map-call-entry \
    --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --single-run analysis/raw/runtime-traces/mcr03/followup/20261103T135931Z-1464649 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T135931Z-1464649/map-call-dat1-single-output-comparison.json
```

This cycle adds a successful transfer return plus a directly observed Wine
backbuffer description and measurably corrects the call-boundary evidence. It
narrows, but does not solve, root-pixel provenance; the 104-resource viewer
pipeline and course-visibility status remain unchanged.
