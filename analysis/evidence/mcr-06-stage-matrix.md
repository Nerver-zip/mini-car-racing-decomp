# MCR-06 full stage matrix

This tracked matrix is generated from the fresh schema-9 report at `analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json` (ignored local run output). The report is bound to the canonical executable and DAT hashes recorded in [the appearance evidence](mcr-06-vehicle-appearance.md). It records component-group metadata separately from texture selectors, plus per-resource face counts for each group and generated wheel geometry. The optional picker camera applies the traced 8.8 matrix conversion, fixed-point vertex transform, and `FUN_004156c0` mode-2 viewport clipping at viewer-chosen centered offsets. The integer preview then applies recovered edge/span and UV stepping, and resolves a 2× RGB565 sample buffer through the traced mode-2 compositor; pipeline passes do not establish native-appearance compatibility or the runtime's picker offsets. A graphics-free port of the native visibility-grid-to-row-run builder passes synthetic regressions, and a hash-pinned metadata audit decodes all 50 table candidates with their static cell/span meanings resolved. Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while both runs load vehicle DAT 287. The selector pair and applied group mask remain unknown. Two Straßenkreuzer race-entry runs read DAT 261 twice and DAT 287 once each; the initial course loads candidate DAT 0, and one course-arrow step changes it to candidate DAT 1.

## Aggregate results

- Matrix shape: 8 models × 13 variants = 104 rows.
- Required viewer stages (geometry, texture decode, pixel conversion, UV addressing, material binding, texture application, component-group metadata, generated wheel geometry, integer scanline render, native viewport clipping, GPU upload, and visible geometry): Geometry 104/104 `PASS`; Texture decode 104/104 `PASS`; Pixel conversion 104/104 `PASS`; UV addressing 104/104 `PASS`; Material binding 104/104 `PASS`; Texture application 104/104 `PASS`; Component-group metadata 104/104 `PASS`; Wheel geometry 104/104 `PASS`; GPU draw 104/104 `PASS`; Visible geometry 104/104 `PASS`; Integer scanline render 104/104 `PASS`; Native viewport clipping 104/104 `PASS`.
- Generated wheel geometry: 104/104 `PASS`, with four groups, 64 generated vertices, and 52 generated faces per resource. Wheel cap UV mapping: 104/104 `PASS`; pinned executable material binding: 104/104 `PASS`. The embedded palette and indexed texture are read from the ignored local executable by hash and are not stored in Git. Angle bytes are traced to steering on wheel groups 1-2 and spin on all four groups; the viewer exposes byte-stepped diagnostic poses, while batch captures retain the zero-angle baseline. Live vehicle values and matched nonzero-angle projection remain unverified.
- Native visibility masks: `NOT_APPLIED` for all 104 resources. Synthetic regressions cover the bounded grid-to-row-run helper; the metadata-only audit decoded all 50 candidate IDs (551,660 cells and 1,821,529 terminated span records) with no bounds or terminator failures. A controlled course-choice comparison fully reads candidate DAT 0 for the initial course and DAT 1 after one next-arrow step, with DAT 287 loaded in both runs; the runtime selector pair and applied view mask remain unobserved. With Straßenkreuzer held at DAT 261, one course-arrow step changes the sole candidate read from DAT 0 to DAT 1; paired Kleinwagen runs show the same course-dependent change while DAT 287 stays fixed.
- Picker body transform: reconstructed from the pinned executable and applied in the optional review camera at the observed initial 90-degree angle. The 8.8 coefficient conversion matches `FUN_004255d0`; the fixed-point body transform and mode-2 viewport clipping are applied. Center placement is a viewer input; native runtime offsets, live angle, lighting, and renderer row-span masks remain unmatched.
- Original-image comparison: 104/104 `NOT_COMPARED`; the eight-row silhouette diagnostics below now quantify captured scale and a shared translation fit, but still do not match lighting, visibility, rasterization, or final pixel parity.
- Color-only candidate ranking from `analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/variant-color-ranking.json`: variant 8 ranked first in 30/32 hue-histogram comparisons (Micro 4/4; Kleinwagen 2/4 (variant 12 leads 2); Straßenkreuzer 4/4; Kleinlaster 4/4; Transporter 4/4; Multi 4/4; Meloreas 4/4; Hengst 4/4). This is candidate evidence, not a live runtime DAT selection or appearance-parity result.

## Isolated picker row cycle and startup DAT reads

The path-filtered trace from isolated run `20261102T135021Z-1083342` records one complete read of each model's variant-8 resource. The run captured the eight picker rows in one cycle. Labels were read visually from the private-Xvfb screenshots; model-row associations use the pinned MCR-04 label table and are not live memory reads. The DAT ID-to-model/variant association comes from the static MCR-04 table mapping. The eight model-resource first reads occur consecutively in row order at distinct-resource ordinals 42–49, all from PID 165 between 10:51:12.848448 and 10:51:12.857003. In the pinned picker code, one preview child receives the current row in its +0x16cc field; the row loop advances 0–7 in 108-byte table records, and the preview lookup reads each record's +0x10 selector before mapping it to a DAT ID. The observed read order matches that row sequence and supports variant 8 being loaded for each row update in this run. The live field value and submitted render pointer were not sampled from process memory.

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

Runtime labels map to model rows through the pinned MCR-04 text table. The picker loop updates one preview child's row field through rows 0–7; its resource lookup reads the current 108-byte table record's `+0x10` model/variant selector. In the isolated run, the eight corresponding variant-8 DAT payloads are the final eight distinct first-read resources, consecutively in the same row order. This supports variant 8 being loaded for each row update in this run, while the live field value and submitted render pointer remain unsampled. Color ranking independently places variant 8 first in 30/32 comparisons, with the Kleinwagen 8/12 split noted above.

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

The component-group byte is separate from the texture selector; canonical resources use group values 0–4. All 104 local PPM captures and the full report remain ignored under `analysis/raw/`. The isolated RGB565 masks describe one Wine 640×480×16 run. The picker preview applies the native fixed-point vertex transform and `FUN_004156c0` mode-2 clipping at viewer-centered offsets, then uses the recovered scanline edge and UV divisions, writes RGB565 pixels, and applies the mode-2 2× resolve before OpenGL upload. Runtime offsets, renderer row-span masks, exact lighting, live angle values, and the current row's submitted DAT-to-pixel pointer remain open. The ordered runtime/static trace supports variant 8 for each row update in the captured picker setup; Paired isolated race-entry traces load visibility candidate DAT 0 for the initial green/hillside course and DAT 1 after one next-arrow step to the desert course, while both runs load vehicle DAT 287. The selector pair and applied group mask remain unknown. Two Straßenkreuzer race-entry runs read DAT 261 twice and DAT 287 once each; the initial course loads candidate DAT 0, and one course-arrow step changes it to candidate DAT 1. The exact submitted pointer and applied row-run mask remain unobserved. Protected remote validation is unavailable: the protected workflow is absent from `main`, GitHub reports no branch protection, environment, or self-hosted runner. The public Draft check is skipped by policy and is not counted as validation. See [reproduction and protected-CI status](../../docs/mcr-06-appearance-validation.md).
The 104 PPM captures in `analysis/raw/mcr06-native-all-variants-v26-angle-trace` are byte-identical to `analysis/raw/mcr06-native-all-variants-v25-native-viewport`.
