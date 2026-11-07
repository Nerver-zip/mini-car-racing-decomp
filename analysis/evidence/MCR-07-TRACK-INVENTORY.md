---
title: "MCR-07 Track Selector Candidate Inventory"
summary: "Static selector-table candidate resources and per-resource runtime, geometry, native visual, and comparison coverage for the ongoing MCR-07 investigation."
category: evidence
status: in-progress
tags:
  - mcr-07
  - track-selection
  - coverage
---

# MCR-07 track inventory

## Current finding

The pinned executable contains 40 distinct ordinary selector-table resource
IDs (0–39) plus 10 distinct IDs (41–50) in the special row selected by the
getter's `-1` branch. The ordinary table has eight numeric rows, five distinct
IDs per row, and repeats those five in slots 5–9. These are **50 static
candidates**, not yet 50 UI-verified tracks. Row 7 contains IDs 35–39, but
their visible category label and runtime availability remain uncorrelated.

Strings in the executable include `Liga A` through `Liga G`, `Liga I`, `Liga
J`, `Fun-Strecken`, and `Zufall`. A bounded no-debug UI traversal directly
reached Liga A through Liga G with the `>>` control; three further presses at
Liga G left the visible category unchanged. Two separate `Zufall` samples
showed Liga F. In run `20261105T233618Z-2613965`, the repeated sample was
confirmed and the trace read the complete DAT entry for candidate 28, mapped
to Liga F stage 4. This confirms one Zufall-to-resource result, but does not
establish its selection distribution or a special-row resource. The owner
confirms five stages per Liga, and a clean selector run captured five
successive Liga A states: the initial choice and four `>` changes. Race
evidence maps those Liga A stages in order to candidate resources 0–4, matching
row 0's five distinct candidate IDs. A direct selector-lookup trace later
sampled Liga G stage 1 at row 6, slot 0, returning candidate 30; other live
row/slot values remain unsampled. The no-input control shows that the blue
route highlight animates independently; it does not affect the five
input-stepped states.
All five triples repeat identically in slots 5–9, and static menu code indexes
ten positions per row before advancing; these are not ten Liga stages. The
duplicated half's purpose remains unresolved. The broader UI traversal does
not establish that Liga A–G are the only selectable categories. Five
input-stepped Liga B states and post-confirmation
full-entry reads correlate stages 1–5 in order with candidate IDs 5–9; the
same evidence correlates Liga C stages 1–5 with candidate IDs 10–14 and Liga D
stages 1–5 with candidate IDs 15–19. Further labeled previews and complete
post-confirmation reads correlate Liga E stages 1–5 with candidate IDs 20–24,
Liga F with IDs 25–29, and Liga G with IDs 30–34. One live lookup sample
confirms row 6, slot 0 for Liga G stage 1; other stages and row 7 remain
unsampled. A bounded UI traversal showed A–G, then further `>>` presses left G
visible; categories beyond G and possible special selections remain
unresolved. The strings Liga
I, Liga J, and Fun-Strecken have not
been reached. Do not infer
the complete track inventory from the candidate table alone. ID 40 is absent
from these two tables; this does not prove it is unavailable through every
possible game path.

Pinned-EXE follow-up evidence shows localized string-table key `0xbf` resolves
to `Season: Moon` / `Saison: Mond`. Separately, code requests DAT resource IDs
`0xbe`–`0xc1`; the shared numeric ID and a common caller with the row/slot
lookup do not correlate Moon with row 7. The `FUN_00419580` update path has a
row-7 branch followed by a row-8 boundary, but this does not prove campaign
availability. The complete inventory remains open.

`FUN_0044ed60` (RVA `0x4ed60`) reads 12-byte triples from ordinary table VA
`0x46cbb8` (RVA `0x2cbb8`) for row indices 0–7, and from special table VA
`0x46cf78` (RVA `0x2cf78`) for row index `-1`. The first dword is treated as
the candidate course resource ID. The other two dwords are unresolved. All
references are for EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## Row and slot indexing

**Observed in the pinned EXE** (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`): a complete 960-byte read at VA `0x46cbb8` contains eight rows of ten 12-byte triples. Each row's slots 0–4 are five distinct triples; slots 5–9 repeat those same triples byte-for-byte. REA evidence `ev_32ff7e927d9d2510c6277d4c1847afc9d24914eb13c093cc51cfe0f768326058` records the complete read and per-row comparison. The first dword is the candidate resource ID. The second and third dwords have concrete values but unresolved meanings.

`FUN_0041ac40` (RVA `0x1ac40`) calls `FUN_0044ed60` at VA `0x41ade2` and `0x41aea7` using owner fields `+0x3054` and `+0x3058`. Its instructions at VA `0x41aebc` and `0x41aec5` calculate `row * 10 + slot`. Evidence IDs: pseudocode `ev_a143bceda5f65484fa39503f4268e95f7f728acf54bd067ac31ef6e757bdcf47`; assembly `ev_c93b8d846115c54254d1e2f7f704eb4ba97e1e78c317de94153f2764aaa20d3f`; and the two call and index instructions `ev_19dd7c330521c17dcae925395e03d151450505206204fde1f1211ab31999cedb`, `ev_eb22c48e712eb843f2d3611ed94605a61efc48b2808aa0bf2843f59e27ca751b`, `ev_7bb177f774d62e817653322e3e1d9fd387ed8c63e7dbcd495494d920c151b862`, and `ev_8c877ee2f4718a4a3a8177f4847ce1e2214c45a335be65f2154731a68bf7b431`.

In `FUN_00419580` (RVA `0x19580`), event values 1 and 5 enter the slot-update path at VA `0x419f3c–0x419f5c`: it increments owner `+0x3058`, compares the result with 10, and takes the within-row branch for values below 10. At VA `0x419fa6–0x419fa7` it increments `+0x3054`; at `0x419fe0` it resets `+0x3058` to zero. This establishes a ten-position index in that handler path. It does not establish that every position is a different visible stage or that those event values correspond to the selector's `>` control. Instruction evidence IDs are `ev_54336bf030a0a64fc68241a2e119793cc524335e9138a6f8f8bcc50cf6e81b57`, `ev_f768a2f3bb19f0be32e5baf53f4997ed3a77f23c8595b8bb5bcf40794bb24e1c`, `ev_acf41a351d533e021f20f6679537936f0876c40bd52c9bd766a30582ff79b936`, `ev_ec812f245436c5669b9727ae8698ae0636a3789fc094041113be25998cef5309`, `ev_6725e0f0de05a16c69911566b79dad684d3ea37263b6a2cb8d3a373f13409d76`, `ev_af4746d5f87c1418386697834f87ce547323e2e706531625f6c2538af2ba3bda`, and `ev_ff7a0ad64380ac4a65d664db843d97abadcbad5125ae8c3b6dc0042968673bac`.

## Moon text and row-7 static lead (2026-11-07)

The pinned EXE's localized string table maps key `0xbf` to `Season: Moon` at
VA `0x46a9bc` and `Saison: Mond` at VA `0x46a9ac`. A complete read at VA
`0x46a004` contains that key and both string pointers
(`ev_6ed6a5ad42e2378cb0a8627ed0ef051dac35203feb9082741e0dd198b8b9dd15`); the
string bytes were read at VA `0x46a9ac`
(`ev_c4f18bc2bfdc5934c875d461d24b05ea884bb03b0f9117cfe63e09d5f93adf2e`).

Separately, `FUN_0041b140` (RVA `0x1b140`) calls `FUN_00442d00` with numeric
resource IDs `0xbe`–`0xc1`. The `FUN_00442d00` dossier shows it selects and
caches DAT resources through `FUN_0042c800`
(`ev_0c74cc1a0c9ad909c18da13dd550fc61b8625e75362e4de91d6185ed4a72eeaa`).
`FUN_0041b140` is called at VAs `0x419108` and `0x41b01a`; the first call is
inside `FUN_00419000` and the second is inside `FUN_0041ac40`, which also
fetches the current row/slot candidate with `FUN_0044ed60`. Evidence:
`FUN_00419000` dossier
`ev_9104d82dd23878aa539ec1a238df97cbe7eb9812f9d0676277b3ce79b0563a97`, function dossier
`ev_ea95c176afb02235a39fb4b6738fcd2a96fb07521320192d27b4329a90537cdb`,
caller references `ev_bdd71003af634894fe4755600c5c63e7bea64410addfd33cee880353ba4a332d`,
and `FUN_0041ac40` dossier
`ev_8fb85c7c6426053b8d8e1bdabd2313afe4a6ba264eb3c23dc276ba18db2be8e0`.

This numeric overlap and shared caller are not a semantic link. The canonical
DAT catalog identifies resource 191 as 2,561 bytes (offset `304897323`);
the raw entry hash is
`0dbf6f831d60105c4b0e9f213ed4ca197f15ebd9b2ea69a590ab748d3d4831c4`.
An ASCII scan found no `Moon` or `Season` string in that entry, which does not
classify its non-text payload.

The `FUN_00419580` assembly has a row-7-specific branch at VAs `0x419bb9`
and `0x419c09`, then checks for row 8 at `0x41a0ea` and `0x41a149` after
the row increment. This supports row 7 being processed by that static path;
it does not identify the path as the campaign selector or prove that row 7
is Moon. Row 7 candidates 35–39, their visible label, and deep-campaign
availability remain uncorrelated. The function dossier, including assembly,
is `ev_b715823daa3529947906b861e89bd6bcb533e346880ff4f4f89d13ca915e0c0a`.

The existing source-derived viewer raster captures for candidates 35–39 are
visibly desaturated. For a reproducible coarse comparison, mean HSV
saturation was computed over pixels with grayscale luminance at least 12:
candidate 35–39 values are `0.074`, `0.055`, `0.072`, `0.077`, and `0.070`;
candidate 30–34 values are `0.320`, `0.126`, `0.126`, `0.297`, and `0.163`.
This makes a Moon-like row-7 environment plausible, but these are native
resource previews rather than original-game captures, so the identity remains
an inference. The PNG captures are local under
`analysis/raw/mcr07/candidate-raster-captures/`.

## Per-candidate coverage

`Geometry PASS*` means the hash-gated `course-candidate-local-asset` test
decoded and prepared that candidate's height/triangle prefix from the pinned
local DAT. It does not mean the native viewer presents the original visible
environment. The audit covered DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
and reported `TOTAL pass=50 expected=50 candidate_table_entries=50
excluded_resource=40`.

| Candidate ID | Selector row / slots | Display name and UI procedure | Original runtime / capture | Geometry PASS* | Native visual scene | Original/native comparison |
| ---: | --- | --- | --- | --- | --- | --- |
| 0 | 0 / 0, 5 | Liga A, stage 1; initial choice | UI preview and active race in `20261103T134051Z-1461740`; owner `+0x414b0` selected ID 0 | PASS | Candidate 0 partial raster shows road, start markings/gantry, and green terrain | QUALITATIVE: shared background elements; camera differs |
| 1 | 0 / 1, 6 | Liga A, stage 2; one `>` | UI preview and active race in `20261103T134648Z-1462921`; camera-aligned target in `20261106T181734Z-3027156`; owner `+0x414b0` selected ID 1 | PASS | Candidate 1 default raster shows dry terrain; most race road/bridge absent | PIXEL: 293,397/294,400 exact at camera (5751,2261); 1,003 differ |
| 2 | 0 / 2, 7 | Liga A, stage 3; two `>` | UI preview and active race in `20261103T143322Z-1469380`; pre-generic target in `20261106T164821Z-3005578` | PASS | Default raster shows dry terrain; original target shows diagonal road, bridge, gantry, and cacti | QUALITATIVE: different camera/window state; target may retain prior-frame pixels |
| 3 | 0 / 3, 8 | Liga A, stage 4; three `>` | UI preview and active race in `20261105T184700Z-2378987`; complete resource 3 DAT read after confirmation | PASS | Candidate 3 raster shows road, barriers, green terrain, and trees | QUALITATIVE: shared background elements; camera differs |
| 4 | 0 / 4, 9 | Liga A, stage 5; four `>` | UI preview and active race in `20261105T183657Z-2371589`; complete resource 4 DAT read after confirmation | PASS | Candidate 4 raster shows road, markings, desert, barriers, and cacti | QUALITATIVE: shared background elements; camera differs |
| 5 | 1 / 0, 5 | Liga B, stage 1; one `>>` from the initial Liga A state | Race/read run `20261105T193021Z-2409812`; complete DAT 5 entry after confirmation | PASS | Candidate 5 partial raster shows road layout, markings, and barriers; volcanic terrain is missing | QUALITATIVE: shared road/markings/barriers; volcanic terrain and gantry omitted; camera differs |
| 6 | 1 / 1, 6 | Liga B, stage 2; one `>>`, one `>` | Race/read run `20261105T194024Z-2414540`; complete DAT 6 entry after confirmation | PASS | Candidate 6 partial raster shows road curve, white markings, curbs, and dry/green terrain | QUALITATIVE: shared road, markings, curbs, and terrain; cameras show different sections |
| 7 | 1 / 2, 7 | Liga B, stage 3; one `>>`, two `>` | Race/read run `20261105T194345Z-2416563`; complete DAT 7 entry after confirmation | PASS | Candidate 7 partial raster shows paved road, lane markings, fences, and dry terrain | QUALITATIVE: shared road, markings, fences, and dry terrain; cameras show different sections |
| 8 | 1 / 3, 8 | Liga B, stage 4; one `>>`, three `>` | Race/read run `20261105T194701Z-2419564`; complete DAT 8 entry after confirmation | PASS | Candidate 8 partial raster shows road, edge markings, curbs, cliff rock, and green terrain | QUALITATIVE: shared road, markings, curbs, cliff rock, and green terrain; cameras differ |
| 9 | 1 / 4, 9 | Liga B, stage 5; one `>>` then four `>` | Race/read run `20261105T191517Z-2398521`; complete DAT 9 entry after confirmation | PASS | Candidate 9 partial raster shows road, barriers, and dark volcanic terrain | QUALITATIVE: shared road, markings, barriers, and volcanic terrain; camera differs |
| 10 | 2 / 0, 5 | Liga C, stage 1; two `>>` advances from initial Liga A | Race/read run `20261105T201418Z-2443188`; complete DAT 10 entry after confirmation | PASS | Candidate 10 partial raster shows yellow-marked road, barriers, and dry terrain | QUALITATIVE: shared road markings and dry terrain; different section and camera; gantry omitted |
| 11 | 2 / 1, 6 | Liga C, stage 2; two `>>`, one `>` | Race/read run `20261105T201824Z-2444738`; complete DAT 11 entry after confirmation | PASS | Candidate 11 partial raster shows a road edge, red-white curb, and rocky hillside | QUALITATIVE: shared asphalt, curb, and rocky terrain; different section and camera |
| 12 | 2 / 2, 7 | Liga C, stage 3; two `>>`, two `>` | Race/read run `20261105T203352Z-2461837`; complete DAT 12 entry after confirmation | PASS | Candidate 12 partial raster shows yellow-marked road, desert terrain, and sparse trees | QUALITATIVE: shared road markings and dry terrain; original cacti and gantry are not in this native view |
| 13 | 2 / 3, 8 | Liga C, stage 4; two `>>`, three `>` | Race/read run `20261105T203848Z-2467057`; complete DAT 13 entry after confirmation | PASS | Candidate 13 partial raster shows snow cover, road edge, and a snowman | QUALITATIVE: shared snow, asphalt, and snowman; cameras show different sections |
| 14 | 2 / 4, 9 | Liga C, stage 5; two `>>`, four `>` | Race/read run `20261105T204222Z-2470951`; complete DAT 14 entry after confirmation | PASS | Candidate 14 partial raster shows a paved bend, red-white curbs, grass, and trees | QUALITATIVE: shared road, curbs, green terrain, and trees; cameras differ |
| 15 | 3 / 0, 5 | Liga D, stage 1; three `>>` from initial Liga A | Run `20261105T211113Z-2490343`; complete DAT 15 entry after confirmation | PASS | Candidate 15 raster shows a snowy paved bend, curbs, and trackside signs | QUALITATIVE: shared snow, asphalt, and red-white curbs; cameras differ; original gantry omitted from native view |
| 16 | 3 / 1, 6 | Liga D, stage 2; three `>>`, one `>` | Run `20261105T211950Z-2499226`; complete DAT 16 entry after confirmation | PASS | Candidate 16 raster shows a yellow slope and water, with most of the map unfilled | QUALITATIVE: shared water and slope; original road is absent from the partial native raster |
| 17 | 3 / 2, 7 | Liga D, stage 3; three `>>`, two `>` | Run `20261105T212352Z-2502979`; complete DAT 17 entry after confirmation | PASS | Candidate 17 raster shows mostly snow terrain and a small road edge | QUALITATIVE: shared snow; original curve and gantry are not shown in the default native view |
| 18 | 3 / 3, 8 | Liga D, stage 4; three `>>`, three `>` | Run `20261105T212739Z-2509687`; complete DAT 18 entry after confirmation | PASS | Candidate 18 raster shows a green slope, water, fencing, and a road edge | QUALITATIVE: shared green terrain, fencing, and asphalt; cameras show different sections |
| 19 | 3 / 4, 9 | Liga D, stage 5; three `>>`, four `>` | Run `20261105T213127Z-2515038`; complete DAT 19 entry after confirmation | PASS | Candidate 19 raster shows a paved bend with fencing and green terrain | QUALITATIVE: shared road, fencing, and green terrain; cameras differ |
| 20 | 4 / 0, 5 | Liga E, stage 1; four `>>` advances from the initial Liga A state | Run `20261105T215409Z-2529620`; complete DAT 20 entry after confirmation | PASS | Candidate 20 raster shows road, bridge, railings, water, and dry terrain | QUALITATIVE: shared road, railings, and dry terrain; different sections and cameras |
| 21 | 4 / 1, 6 | Liga E, stage 2; four `>>`, one `>` | Run `20261105T215801Z-2531782`; complete DAT 21 entry after confirmation | PASS | Candidate 21 raster shows snow/ice, a paved curve, red-white curbs, and fencing | QUALITATIVE: shared road, snow/ice, and red-white curbs; cameras differ |
| 22 | 4 / 2, 7 | Liga E, stage 3; four `>>`, two `>` | Run `20261105T220141Z-2533950`; complete DAT 22 entry after confirmation | PASS | Candidate 22 raster shows road, green foliage, and rocky terrain | QUALITATIVE: shared road, foliage, and rocky terrain; cameras differ |
| 23 | 4 / 3, 8 | Liga E, stage 4; four `>>`, three `>` | Run `20261105T220520Z-2536354`; complete DAT 23 entry after confirmation | PASS | Candidate 23 raster shows snow, a paved curve, and red-white curbs | QUALITATIVE: shared snow, road, and curb; cameras differ |
| 24 | 4 / 4, 9 | Liga E, stage 5; four `>>`, four `>` | Run `20261105T221033Z-2541385`; complete DAT 24 entry after confirmation | PASS | Candidate 24 raster shows paved road, yellow markings, and volcanic terrain | QUALITATIVE: shared road markings and volcanic terrain; cameras differ |
| 25 | 5 / 0, 5 | Liga F, stage 1; five `>>` from Liga A | Run `20261105T222606Z-2556321`; complete DAT 25 entry after confirmation | PASS | Candidate 25 raster shows mostly snow terrain and a small road fragment | QUALITATIVE: shared snow; the native raster misses most of the original road |
| 26 | 5 / 1, 6 | Liga F, stage 2; five `>>`, one `>` | Run `20261105T222912Z-2558020`; complete DAT 26 entry after confirmation | PASS | Candidate 26 raster shows a paved loop, snow/ice, and red-white curbs | QUALITATIVE: shared road, snow/ice, and curbs; cameras differ |
| 27 | 5 / 2, 7 | Liga F, stage 3; five `>>`, two `>` | Run `20261105T223228Z-2560686`; complete DAT 27 entry after confirmation | PASS | Candidate 27 raster shows paved road, yellow markings, and volcanic terrain | QUALITATIVE: shared road markings and volcanic terrain; cameras differ |
| 28 | 5 / 3, 8 | Liga F, stage 4; five `>>`, three `>` | Run `20261105T223543Z-2564805`; complete DAT 28 entry after confirmation | PASS | Candidate 28 raster shows a road curve, green terrain, and a water region | QUALITATIVE: shared road, dry hillside, and vegetation; cameras differ |
| 29 | 5 / 4, 9 | Liga F, stage 5; five `>>`, four `>` | Delayed-start run `20261105T224446Z-2575006`; complete DAT 29 entry after confirmation | PASS | Candidate 29 raster is mostly unfilled, with partial road and green terrain | QUALITATIVE: shared road and green terrain; most of the native raster is unfilled |
| 30 | 6 / 0, 5 | Liga G, stage 1; six `>>` from Liga A | Run `20261105T224822Z-2579819`; live lookup row 6 / slot 0 returned ID 30 in `20261106T035826Z-2790066`; complete DAT 30 entry after confirmation | PASS | Candidate 30 raster shows paved road, red-white curbs, and volcanic terrain | QUALITATIVE: shared road, curbs, and volcanic terrain; cameras differ |
| 31 | 6 / 1, 6 | Liga G, stage 2; six `>>`, one `>` | Run `20261105T225137Z-2584095`; complete DAT 31 entry after confirmation | PASS | Candidate 31 raster shows snowy road bends, curbs, and trackside signs | QUALITATIVE: shared snowy road and red-white curbs; cameras differ |
| 32 | 6 / 2, 7 | Liga G, stage 3; six `>>`, two `>` | Run `20261105T225453Z-2587048`; complete DAT 32 entry after confirmation | PASS | Candidate 32 raster shows a paved bend, snow, and red-white curbs | QUALITATIVE: shared road, snow, and curbs; cameras differ |
| 33 | 6 / 3, 8 | Liga G, stage 4; six `>>`, three `>` | Run `20261105T225801Z-2590443`; complete DAT 33 entry after confirmation | PASS | Candidate 33 raster shows a road, yellow markings, cacti, and dry terrain | QUALITATIVE: shared road, lane markings, cacti, and dry terrain; cameras differ |
| 34 | 6 / 4, 9 | Liga G, stage 5; six `>>`, four `>` | Run `20261105T230121Z-2594410`; complete DAT 34 entry after confirmation | PASS | Candidate 34 raster shows paved bends and rocky terrain | QUALITATIVE: shared road and rocky terrain; cameras differ |
| 35 | 7 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 36 | 7 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 37 | 7 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 38 | 7 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 39 | 7 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 41 | -1 / 0 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 42 | -1 / 1 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 43 | -1 / 2 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 44 | -1 / 3 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 45 | -1 / 4 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 46 | -1 / 5 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 47 | -1 / 6 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 48 | -1 / 7 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 49 | -1 / 8 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 50 | -1 / 9 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |

## Native candidate raster batch (2026-11-05)

The native viewer loaded and produced a 1280×800 headless capture for every
static candidate ID (0–39 and 41–50) from the canonical DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. All use
the shared raster camera `(5143,1925)`. The ignored local directory
`analysis/raw/mcr07/candidate-raster-captures/` contains each PNG, a SHA-256
manifest, and `candidate-raster-contact-sheet.png`. Several captures show
unfilled black map regions, so these are partial raster outputs, not complete
track scenes. This verifies that the audited candidates can pass through the
current loader/raster/capture path; it does not establish which resources the
UI selects, adapt the camera to each resource, or compare the other 49
candidates with the original.

## Partial original UI traversal (2026-11-05)

**Observed in isolated no-debug run** `20261105T101555Z-2272401`: the canonical
EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
and ISO SHA-256
`13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee` were
verified. The headless Xvfb isolation smoke passed. The 640×480 game viewport
in the 1024×768 captures shows the `Wähle eine Strecke` selector with the
`Liga A` label, a course-preview image, buttons `<<`, `<`, `>`, `>>`, and
`Zufall`.

The timed menu actions produced these visible states:

| Runner second | Action before capture | Visible category | Observation | Local capture SHA-256 |
| ---: | --- | --- | --- | --- |
| 95 | Initial course choice | Liga A | Initial preview | `f27a89f5d347e1958ee86f86bfc18cb87a85ea62a0a91186c0c4ba95e3f78b7a` |
| 97 | Single-right at 96 | Liga A | Preview changed | `baa7eb16afbcaa40af9cc4b047b8f81492c6998fa7e59cd06908cdb4762a8625` |
| 99 | Single-right at 98 | Liga A | Preview changed again | `ee593f9fc6a275012366908180fdd48c04116b0e2948d31ae35b549e93e17a55` |
| 101 | Double-right at 100 | Liga B | Category and preview changed | `5865f55c0e7ecb40cacc3749cd13698272f9b9ded052c7dcabd19e941e6ba8d7` |
| 103 | Single-right at 102 | Liga B | Preview changed within category | `1f87abe1d7a10db6b8cb47937fda9b086ea0e4c4b2d9a02c818a2d8d76002b96` |

The ignored capture paths are
`analysis/raw/runtime-traces/mcr03/followup/20261105T101555Z-2272401/picker-{95,97,99,101,103}s.ppm`.
This establishes two visible league labels and the effect of the single- and
double-right controls for these samples. It does not enumerate the remaining
categories or prove which `FUN_0044ed60` row, slot, or DAT resource supplied
each preview.

Reproduce the bounded route:

```sh
MCR03_TIMEOUT_SECONDS=106 MCR03_CAPTURE_DELAY_SECONDS=104 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --click-after 92 438 432 --capture-at 95 \
    --click-after 96 513 238 --capture-at 97 \
    --click-after 98 513 238 --capture-at 99 \
    --click-after 100 580 238 --capture-at 101 \
    --click-after 102 513 238 --capture-at 103 \
    '/run/media/nerver/Asphalt Duell'
```

The bounded game process ended with status 124 as configured; no debugger was
attached and the race was not started.

## Evidence still required

- Traverse the remaining original selector UI and identify all category labels
  and special choices. The five stages within Liga A–G are mapped, but the
  total category count and categories beyond G remain unresolved.
- Correlate any newly reached category and its exact input procedure to the
  getter's row/slot and returned DAT resource ID. The visible live row/slot
  fields have not been sampled.
- Capture an original gameplay frame for each newly verified track and
  preserve its run ID and local ignored capture path.
- Extend the native environment view and comparisons beyond the current
  course-0 raster match; existing Liga A–G panels are qualitative and the
  shared-camera rasters remain partial for several stages.

Until those checks are done, this is a candidate resource inventory, not a
complete original-track inventory. The background-raster trace and the current
native viewer's limitations are detailed in
[MCR-07 course-world evidence](MCR-07-COURSE-WORLD.md).

## Category traversal (2026-11-05)

**Observed in isolated no-debug run** `20261105T103330Z-2281431`. The pinned
EXE, DAT, and ISO hashes listed above were checked before and after the run;
the Xvfb isolation smoke passed. The game stayed in the selector until the
runner's configured timeout (status 124), and no race was started. The
640×480 game viewport in the 1024×768 captures shows the following sequence:

| Runner second | Action before capture | Visible category | Observation | Local capture SHA-256 |
| ---: | --- | --- | --- | --- |
| 97 | Single-right at 96 | Liga A | Preview captured; animation not isolated | `525cdba1f3194314a3bae6e4f3b66b5bf68ade43ec3e714822a0b2a4c309538f` |
| 99 | Single-right at 98 | Liga A | Preview captured; animation not isolated | `fc7c668a20295075c40b85afcbcf64f09d53561e110f82643ad661bea35b9b2a` |
| 101 | `>>` at 100 | Liga B | Category advanced | `727c99b35f7c17cc59e6e8a1707d6c091d526f140eb378c4215f5eff9a498138` |
| 103 | `>>` at 102 | Liga C | Category advanced | `5f60170faf96a81a8354e24c655882aaec2ce4ad7003442530a7c6f8defc54f2` |
| 105 | `>>` at 104 | Liga D | Category advanced | `0d1c8a256bf9eb269dada1b3b564315b295b7a2606c3afb26fffc8c3a42b7786` |
| 107 | `>>` at 106 | Liga E | Category advanced | `06538cb4f70f3a9915b8d0d4d83e9d5ad9feab2cd47e28b7c56aa7d7f957579a` |
| 109 | `>>` at 108 | Liga F | Category advanced | `fd70461c6a465d3908d6700913abf46b33c22a99f302c62309bcee2799d7a841` |
| 111 | `>>` at 110 | Liga G | Category advanced | `8104d9b4a91a63b0e6ad253cd9f7e8f5e78655e32852e0224a19d962a32350e3` |
| 113 | `>>` at 112 | Liga G | No visible category change | `84eee964bb81b049ca9d1a6eb51b0bfb7c32ed74ae5915788c6295896ad9e43f` |
| 115 | `>>` at 114 | Liga G | No visible category change | `906bbbb6e1ab0ea89068966f286232970fc3618777ef1ed64465de3c505f6ee2` |
| 117 | `>>` at 116 | Liga G | No visible category change | `8a7ddfc51b7232907b9f845a0b46709c14fa00f6557297eb41642a531a5ed853` |
| 119 | Click `Zufall` at 118 | Liga F | Displayed selection after button press | `7f156a04a67dda6ade4446c1dd8e8f189cb4189ed6d06cf3f9fe1b3bd448cf2b` |

The ignored PPM captures are under
`analysis/raw/runtime-traces/mcr03/followup/20261105T103330Z-2281431/` as
`picker-{97,99,101,103,105,107,109,111,113,115,117,119}s.ppm`. The inputs
support an observed A→B→C→D→E→F→G sequence and one sampled `Zufall` action. The
timed Liga A previews are confounded by thumbnail animation, as shown in the
no-input control below. This traversal alone did not verify the owner-reported
five-stage count or map resources; later input-stepped selector and race/read
evidence below establishes stages 1–5 for Liga A–G. The total category count
and categories beyond G remain open.

Reproduce the bounded traversal:

```sh
MCR03_TIMEOUT_SECONDS=125 MCR03_CAPTURE_DELAY_SECONDS=120 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --click-after 92 438 432 \
    --click-after 96 513 238 --capture-at 97 \
    --click-after 98 513 238 --capture-at 99 \
    --click-after 100 580 238 --capture-at 101 \
    --click-after 102 580 238 --capture-at 103 \
    --click-after 104 580 238 --capture-at 105 \
    --click-after 106 580 238 --capture-at 107 \
    --click-after 108 580 238 --capture-at 109 \
    --click-after 110 580 238 --capture-at 111 \
    --click-after 112 580 238 --capture-at 113 \
    --click-after 114 580 238 --capture-at 115 \
    --click-after 116 580 238 --capture-at 117 \
    --click-after 118 482 270 --capture-at 119 \
    '/run/media/nerver/Asphalt Duell'
```

The canonical assets remained unchanged.

## Timed Liga A preview sequence (2026-11-05)

**Observed in isolated no-debug run** `20261105T104026Z-2287334`, with the
same verified pinned assets and selector-entry route. The initial Liga A
preview was captured, followed by 11 single-right (`>`) clicks two seconds
apart. All captures still show Liga A; the preview image kept changing and did
not visibly return to the initial image within those 11 clicks. The owner
clarifies that each Liga has five stages and the repeated captures in this
sweep show the same circuit/preview animation, not additional stages. The
separate five-stage A–G mapping below is based on input-stepped previews and
post-confirmation resource reads, not this sweep.

| Runner second | `>` clicks completed | Observation | Local capture SHA-256 |
| ---: | ---: | --- | --- |
| 95 | 0 | Initial preview | `46e42471f823697619cd18e53a8afba575ef4dd0c4d9061285d9b353064734b7` |
| 97 | 1 | Thumbnail captured; input effect confounded by animation | `ca4e7fda7e98e0ce49caffee690a0bff86035d0f19b0bce4943e1356874f3515` |
| 99 | 2 | Thumbnail captured; input effect confounded by animation | `ca98947258225319988924ab685205f12c446641f1e67cd8baf7c8a4ca68df91` |
| 101 | 3 | Thumbnail captured; input effect confounded by animation | `beae6510df8b3d16e2cf7c6e3dd46c510787cef10fe04f0e7b6afa6753fb6ded` |
| 103 | 4 | Thumbnail captured; input effect confounded by animation | `0dd8ed84f2fd2332d7f3f3b23915e0385c236ce762af01fc6e0f21351a4efd0b` |
| 105 | 5 | Thumbnail captured; input effect confounded by animation | `6d73cd516d6a17f104146abb95b6757db68dcbcfd18e36e6128d1c7ef9fbbc88` |
| 107 | 6 | Thumbnail captured; input effect confounded by animation | `d67623c5ad24064ad4d5507fcf026149f759284cffc1144e0eedcd6107ee59f7` |
| 109 | 7 | Thumbnail captured; input effect confounded by animation | `6405c82db940310a17d5fa3c7a8fdf60ccb6dcf62830ac59cd81418fe6aaecfe` |
| 111 | 8 | Thumbnail captured; input effect confounded by animation | `d942d5364023701a1e46a29e79cce9481d37869cf28ba79c72f9c6e4e6507ea7` |
| 113 | 9 | Thumbnail captured; input effect confounded by animation | `0b6671749ca62b88dd20bda0a57ef8ac09d35f1a3c74d460c4d955837669b56e` |
| 115 | 10 | Thumbnail captured; input effect confounded by animation | `d3dd736f43ad4f225488fb3b2946b925e5236ae8ef733950ad1030f5f672222d` |
| 117 | 11 | Thumbnail captured; input effect confounded by animation | `53225a544c1fb0432c2a39af2e5dea937848d7704a8ad24232b4e21c5ef38c3c` |

The ignored PPM files are
`analysis/raw/runtime-traces/mcr03/followup/20261105T104026Z-2287334/picker-{95,97,99,101,103,105,107,109,111,113,115,117}s.ppm`.
This historical run did not correlate individual preview frames with DAT IDs
or establish wrap behavior. Do not count its repeated frames as extra stages
or use it to assign the duplicated static table slots to choices.

## No-input preview control (2026-11-05)

**Observed in isolated no-debug run** `20261105T105211Z-2296651`. After entering
the selector, no mouse or keyboard input was sent. Five captures two seconds
apart all show Liga A and the same terrain/course backdrop. The blue-highlighted
portion of the route line changes position between frames. This establishes
that at least part of the thumbnail is animated without user input and
confounds the earlier timed `>` sequence as a stage-count measurement. These
are animation frames of the same circuit preview, not five different stages.

| Runner second | Input after entering selector | Visible category | Local capture SHA-256 |
| ---: | --- | --- | --- |
| 95 | None | Liga A | `62f7a3904d26cca3737715f74b6241b7a392909b6d5153b17fb350b496b9cc23` |
| 97 | None | Liga A | `4073116dbceccb11cd9e64269e5a7b55ff2a7393504ed8175983eacf0f8742da` |
| 99 | None | Liga A | `62e988f561ee60a6bf7c1d15c3a201bb5da62e7dfc85f40ca704776d1fa97129` |
| 101 | None | Liga A | `7e4967ec5ee2bbf1f151cd2542784e4859ed0b59e8f956ada62414c3fafddafc` |
| 103 | None | Liga A | `126b1f0385853318e6a41dff04f5758172f49472c0fe8a80ff7afeae91d8eb16` |

The ignored PPM files are
`analysis/raw/runtime-traces/mcr03/followup/20261105T105211Z-2296651/picker-{95,97,99,101,103}s.ppm`.
The canonical hashes were verified before and after this run, Xvfb isolation
smoke passed, and the bounded process exited with status 124 as configured.

Reproduce the no-input capture after selector entry:

```sh
MCR03_TIMEOUT_SECONDS=106 MCR03_CAPTURE_DELAY_SECONDS=104 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --click-after 92 438 432 \
    --capture-at 95 --capture-at 97 --capture-at 99 \
    --capture-at 101 --capture-at 103 \
    '/run/media/nerver/Asphalt Duell'
```

### Loader-boundary probe status

Run `20261105T102752Z-2276977` attempted to correlate a `>` preview change with
`FUN_0044c6f0`. Its report
`analysis/raw/runtime-traces/mcr03/followup/20261105T102752Z-2276977/runtime-map-loader-entry.json`
has status `not_captured`, with no observed loader entry or resource ID. GDB
timed out without reaching the breakpoint and the Wine game process exited
with status 1. The isolation smoke and post-run asset hash checks passed. This
probe is inconclusive and does not establish whether the preview action calls
the loader.

## Liga A stage-to-resource mapping and visual comparison (2026-11-05)

**Observed:** a clean, no-debug isolated selector run
`20261105T125015Z-2340643` captured the initial Liga A preview and the four
states after one through four `>` clicks. All five captures visibly read
`Liga A`; the sequence matches the owner's report of five stages per Liga.
This run stayed in the selector, passed the Xvfb isolation smoke and canonical
hash checks, and ended at its configured timeout. The no-input control above
shows that the blue route highlight animates independently, so the stage count
is based on the five input-stepped preview states, not route animation.

Race and file-read evidence now maps Liga A stages 1–5 in order to candidate
resources 0–4. Stages 1–3 reuse MCR-06 isolated race traces whose course owner
field `+0x414b0` selected IDs 0, 1, and 2; their selector captures show Liga A
after zero, one, and two `>` clicks. New isolated runs `20261105T184700Z-2378987`
and `20261105T183657Z-2371589` selected stages 4 and 5 with three and four
`>` clicks. After confirmation, the path-filtered DAT trace read the complete
resource 3 entry (3,574,328 bytes at archive offset 10,548,768) and resource 4
entry (3,581,200 bytes at offset 14,123,096), respectively. Each was read in
36 calls with no failed reads. These IDs occupy the first five distinct
entries in ordinary static table row 0 and repeat at slots 5–9. The live
`+0x3054/+0x3058` row/slot fields were not sampled, so their live values remain
unknown. Small
entries 52–56 are also read in step
with the selector previews; their format and role are unresolved and they are
not treated as the race-world resources.

| Liga A stage | Selector action and capture | Race capture and resource evidence | Static row / candidate slots | Native raster and comparison |
| ---: | --- | --- | --- | --- |
| 1 | Initial choice; `20261103T134051Z-1461740/picker-95s.ppm` | `20261103T134051Z-1461740/screen.png`; live owner field `+0x414b0` = DAT 0 | Row 0; ID 0 at slots 0/5 | Candidate 0; partial match of road, start markings/gantry, and green terrain |
| 2 | One `>`; `20261103T134648Z-1462921/picker-101s.ppm` | `20261103T134648Z-1462921/screen.png`; live owner field `+0x414b0` = DAT 1 | Row 0; ID 1 at slots 1/6 | Candidate 1; default partial raster misses most of the race road and bridge |
| 3 | Two `>`; `20261103T143322Z-1469380/picker-102s.ppm` | `20261103T143322Z-1469380/screen.png`; live owner field `+0x414b0` = DAT 2 | Row 0; ID 2 at slots 2/7 | Default partial raster shows dry terrain but misses the race road, bridge, and cacti; a later camera-aligned background comparison is 294,350/294,400 exact pixels |
| 4 | Three `>`; `20261105T184700Z-2378987/picker-101s.ppm` | `20261105T184700Z-2378987/picker-115s.png`; complete DAT 3 read after confirmation | Row 0; ID 3 at slots 3/8 | Candidate 3; road, barriers, green terrain, and trees are visible in both |
| 5 | Four `>`; `20261105T183657Z-2371589/picker-103s.ppm` | `20261105T183657Z-2371589/picker-117s.png`; complete DAT 4 read after confirmation | Row 0; ID 4 at slots 4/9 | Candidate 4; road, lane markings, desert, barriers, and cacti are visible in both |

The 2026-11-05 runs verified the canonical ISO SHA-256
`13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`, EXE
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
and DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. Both
headless isolation smokes passed; both bounded processes ended with status
124 as configured. The race screenshots show the active start area and HUD.
The native captures use the viewer's partial tile raster at its shared map
camera `(5143,1925)`, so they are not camera-matched or pixel-level parity
claims. Original/native panels are kept under the ignored path
`analysis/raw/mcr07/liga-a-comparisons/` and were attached to Draft PR #10:

| Stage | Comparison panel | SHA-256 |
| ---: | --- | --- |
| 1 | `liga-a-stage-1-resource-0.png` | `35c72065fa431f3ceaa00dadcf57f8b3aab4afb2680ab834eb2152487ac54b5c` |
| 2 | `liga-a-stage-2-resource-1.png` | `2f3adec2ae88452cd1403a623d88bd3ce7e767759150a305d8a0cb2731352ce7` |
| 3 | `liga-a-stage-3-resource-2.png` | `f822891c5458780728d0ea520e26fefb94500f4c0fd7daad7f2bb7c2d324eef3` |
| 4 | `liga-a-stage-4-resource-3.png` | `68190a54120bdc54955bb268ce87e1b18fedd4af11572c377890761543312499` |
| 5 | `liga-a-stage-5-resource-4.png` | `6337803d2357401028bdd663c9f3e5b6f22b4d8fa74b41ea7a5169b0a25b724a` |

These comparisons establish recognizable source-derived road/terrain content
for Liga A stages 1, 4, and 5 at the native viewer's default camera. Stages 2
and 3 have visibly incomplete default-map captures, including road portions
and scenery seen in the original race screenshots. All five default panels
omit the original vehicle and HUD and are not camera-aligned. A separate
resource-2 background comparison at its observed race camera matches
294,350/294,400 visible pixels; it does not compare the vehicle, HUD, or full
scene objects/materials. Liga B stages 1–5 have post-confirmation full-entry
correlations to DAT resources 5–9, Liga C stages 1–5 correlate to resources
10–14, Liga D stages 1–5 correlate to resources 15–19, Liga E stages 1–5
correlate to resources 20–24, Liga F stages 1–5 correlate to resources 25–29,
and Liga G stages 1–5 correlate to resources 30–34. One direct lookup sample
confirms row 6 / slot 0 for Liga G stage 1; other live row/slot fields,
categories beyond Liga G, their stage-to-row mapping, and remaining
resource correlations are still open. The broader UI traversal
reached labels Liga A–G, but has not established whether there are additional
categories or how the unused strings `Liga I`, `Liga J`, and `Fun-Strecken`
relate to the selector.

## Liga A stage 2 camera-aligned background comparison (2026-11-06)

The isolated headless smoke passed in run `20261106T181718Z-3027002`.
Bounded run `20261106T181734Z-3027156` followed the Liga A selector route
with one single-right (`>`) stage advance. The visible label remained Liga A;
the live owner field `+0x414b0` supplied raw course resource `1`, which is
Liga A stage 2 under the confirmed five-stage mapping. Post-run repository and
mounted EXE/DAT hashes match the canonical values.

The GDB environment trace attached before race start and passed its complete
course-tile capture. In FUN_004215c0 (RVA `0x215c0`), the call at VA
`0x421718` entered FUN_0044bd80 for resource 1 with a full-screen clip
`(0,0)..(639,459)`, pitch 640 words, and raster camera `(5751,2261)`.
Before generic scene submission at VA `0x421880`, the trace captured the
640×460 RGB565 course target plus a tile pattern, 512 decoded samples, 768
working-color bytes, both lookup tables, and the 256-pixel tile output.
MCR07_ENVIRONMENT_TRACE_CAPTURE=passed; the bounded Wine process ended at
its configured timeout with status 124 after capture and cleanup.

The portable raster at resource 1 and camera (5751,2261) matches
293,397/294,400 pixels exactly (99.659%); 1,003 RGB565 words differ. The
differences are not classified. This compares the course background only; the
car, HUD, and generic scene objects are excluded. The raw target SHA-256 is
a2d2cedf5fb5684013233321d4fbbbafb4122c22db3dfb116b7e25bd49bc6c36. The
native PPM SHA-256 is
fb84a8d4d5f3e864ed73304d345b27f945036af30db8647bc2fac5805a23e8a0. The
comparison panel at
analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/liga-a-stage2-background-comparison-5751-2261.png
has SHA-256
10e287908106e8c52c1e08ce2ea50ead213e20e4373256b01f60f87e0dff00c2.

Reproduce the headless runtime trace after the isolation smoke:

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'

MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 \
MCR03_CAPTURE_DELAY_SECONDS=180 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --capture-at 84 \
    --click-after 92 438 432 --click-after 98 513 238 \
    --capture-at 101 --click-after 105 443 449 \
    --trace-course-environment-before-race 95 60 \
    '/run/media/nerver/Asphalt Duell'
```

Reproduce the native comparison with the canonical local DAT:

```sh
build/dev/mcr_course_tile_map_renderer_tests --compare-target \
  extracted/asphalt-duell/datfile.dat 1 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/mcr07-course-render-target.rgb565 \
  5751 2261 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/liga-a-stage2-native-5751-2261.ppm
```

The runtime log SHA-256 is
d03c198eba3fd054d63b0e4077a3d4a04df850a0abcab89de9ee42922a2a339f; the
GDB trace SHA-256 is
775e7d85dab91dde912d46856a24707c03e04530df83c7ff875cb62c100cfd68.
The raw files and generated images remain ignored local evidence. A comparison
panel is attached to Draft PR #10 with GitHub CLI.

## Liga A stage 3 camera-aligned background comparison (2026-11-06)

The Liga A stage-3/resource-2 follow-up trace is detailed in the
[course-world evidence](MCR-07-COURSE-WORLD.md#camera-aligned-liga-a-stage-3-background-comparison-2026-11-06).
The bounded run `20261106T171906Z-3011821` selected resource 2, the third of
five stages per Liga, and sent a validated 10-second Up hold after the start
gate. Both course-tile redraw gates returned `AL=1`; both DirectDraw Locks
succeeded. The incremental calls used camera `(5914,1463)` with bottom-edge
and right-edge clips. The portable raster at that camera exactly matches
294,350 of 294,400 visible RGB565 pixels from the original target's first 460
rows (99.9830%). Fifty pixels differ and are not yet classified. The target
was captured before generic scene submission; car, HUD, and dynamic objects
are excluded from this comparison. This confirms a camera-aligned background
comparison for this stage only, not full race-scene equivalence.
Four supporting images for this sample were uploaded to Draft PR #10 using
`gh pr edit --attach`; the PR remains open and Draft.

The earlier five-preview-only route is reproducible with the command in the
preceding evidence record. The two race-resource trace routes used the same
menu setup; stage 4 confirms after three single-right clicks, and stage 5
after four. The complete command schedules and raw logs are retained in the
two run directories above. To capture the corresponding native source raster
for either new candidate:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 \
  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  timeout --signal=TERM --kill-after=3s 30s xvfb-run -a \
  -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
    --track 3 --capture analysis/raw/mcr07/stage-4-native.ppm
```

Use `--track 4` for stage 5. The output remains a partial map raster; it does
not reproduce the race camera or the missing road segments seen for stages 2
and 3.

## Liga B five-stage sequence and resource correlations (2026-11-05)

Per owner confirmation, each Liga has five stages. In isolated no-debug run
`20261105T191517Z-2398521`, one `>>` action from the initial Liga A state and
four single-right (`>`) actions produced five successive captures that all
visibly show `Liga B`. The five preview PPMs, captured at runner seconds 101,
103, 105, 107, and 109, are identified by SHA-256 below. Confirmation after
the fourth `>` started the race; the second-123 frame shows LAP 0 at the active
start area. The pinned EXE, DAT, ISO, and launcher hashes and Xvfb isolation
smoke passed; each bounded process ended with status 124.

| Liga B state in input order | Capture time | Action before capture | PPM SHA-256 |
| --- | ---: | --- | --- |
| 1 | 101 | `>>` at 100 | `12e233891e5caee26e65116b4c931cea9c9d6576cb75edd83c865e701df47d64` |
| 2 | 103 | `>` at 102 | `d5e2aa03eb02789760df025db84f5fce05f21e4e28406603bc5422494cbb8a0c` |
| 3 | 105 | `>` at 104 | `0b003d03181f76f032d661971b4481cc0758127cd84725081ca9607732a20ece` |
| 4 | 107 | `>` at 106 | `956cb367b57c4971d10ab4183cca2d4b1e40b597e1a1c15a63269aabe6f4aa30` |
| 5 | 109 | `>` at 108 | `f0d14eb4cb9c6856a8adf8339624882a6068c7a7080b236e1433fc3a1b62e80d` |

Independent isolated race/read runs confirmed each state before racing. The
summaries are under
`analysis/raw/runtime-traces/mcr03/followup/<run-id>/dat-read-summary.json`;
`screen.png` is the active-race capture. Each trace read every byte of the
correlated DAT entry after confirmation with no failed DAT reads. The 3,400
unmapped bytes in each summary are outside the mapped resource ranges.

| Stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; read calls) | Trace SHA-256 |
| ---: | --- | --- | --- | --- | --- |
| 1 | `20261105T193021Z-2409812` | 101; `6594058e3eafb3d1b224c70127d58bf16597dd05604a0aad090a30b2462b39d2` | 103 / 115; `87c8b413eb93d87e069540a74655c21075d4a9f40502824d084b00d72f1ac9e9` | ID 5; 17,704,296; 3,500,508 bytes; 36 | `4d3cfcb144b77dffc287d8d36a91381c8b0dd0a96b1d30f097aaf2f0dc28a3f7` |
| 2 | `20261105T194024Z-2414540` | 103; `81f591d175f0aa0f60afc84823514b9dc355e6edeb78415c4323b70671e7dc1b` | 104 / 117; `a76c5559c327ed1a09c17290be93fbd935d920dc4847c550dc2d7ac812348fbf` | ID 6; 21,204,804; 4,813,108 bytes; 49 | `8df35477387b10c96e769696295db1e09ebf93c553fa25b7c3deca611cb9781c` |
| 3 | `20261105T194345Z-2416563` | 105; `68b495510ed87f7c6e02837348352b0ff63dd09ad79129df4a76041f3edca741` | 106 / 118; `03dec3b14b623c8070aef0255ce5d8708e517cc8a21042a45083c388a5bfdd91` | ID 7; 26,017,912; 6,492,400 bytes; 65 | `ed0bfe60d7cefd144ac171e3344906d0fe604caf59434af0bf979d774fffc0db` |
| 4 | `20261105T194701Z-2419564` | 107; `00f8e22344605e2eb0f12bd0bdb91770bca3005c2cdf20f3d1b8279e686bab9c` | 108 / 120; `d5389dac0f4d85fa25c90f0ff1ff14abec93078b27cda83e65990e8d540638f1` | ID 8; 32,510,312; 6,557,108 bytes; 66 | `dc309444b1a2f647ba15e316b0565d06b075fcc69ec2e69fe60d7ee3a5f51714` |
| 5 | `20261105T191517Z-2398521` | 109; `cabadfc14e9de2e302ffbbc51792d03c4c2f0183d25f4b4b63d0d25381c9a00b` | 111 / 123; `a14950ee3bf7926c8fdf6aee9913f95b9610a9225f8c5d479f5fc2f05e9ffd79` | ID 9; 39,067,420; 4,703,200 bytes; 48 | `173ce1f6b1d89c42c26b030f58b248f8798bd1532402c453787de536ac252e2f` |

For all five entries, the trace's unique-byte count equals the resource length.
These post-confirmation full-entry syscall reads correlate Liga B stages 1–5
in order with candidate IDs 5–9. Static ordinary row 1 contains IDs 5–9 in
its five distinct positions, repeated in slots 5–9. The live owner fields
`+0x3054/+0x3058` were not sampled, so no runtime row/slot values are claimed.

The local original/native comparison panels are ignored by Git:

| Liga B stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-b-stage-1-resource-5.png` | `87be78d105f690769a075322256b5b6e868d18c9e4c0061d71cf4d85d04a69f4` | Road layout, markings, and barriers appear in both; the default native raster misses volcanic terrain and the race gantry. |
| 2 | `liga-b-stage-2-resource-6.png` | `9e2caf24dcabbee35bbfb060b073ac1f1b416e1da6564bd8942f60eb9c955226` | Shared asphalt, white markings, red-white curbs, and dry/green terrain; different course sections. |
| 3 | `liga-b-stage-3-resource-7.png` | `9f2819a42af24598718e574517514cd120a2f6c4a8fc02c412231632e5f38f3b` | Shared paved road, lane markings, fences, and dry desert terrain; different course sections. |
| 4 | `liga-b-stage-4-resource-8.png` | `562867f6c74646497f6bc06a76879d30e6d31eb1b73eb8fe763de0ed09c449dc` | Shared road, edge markings, red-white curbs, cliff rock, and green terrain; cameras differ. |
| 5 | `liga-b-stage-5-resource-9.png` | `b4d782cf96dd84e5b9b2e90bec6d7ebfc577f386d7ef6f54d8c77d9e2e2d620f` | Road, markings, barriers, and dark volcanic terrain appear in both. |

The native panels use the shared partial tile-map camera `(5143,1925)` and
omit the original car and HUD. The original race camera is not matched, and
the pairs do not establish pixel or section alignment or full race-scene
fidelity. All five panels were attached to Draft PR #10.

## Liga C five-stage sequence and resource correlations (2026-11-05)

Per owner confirmation, each Liga has five stages. Separate isolated selector
previews confirmed `Liga C` for all five states before race confirmation. The
input path used two `>>` actions from initial Liga A, then zero through four
single-right (`>`) actions. The preview captures are visible in the run
directories and their PNG hashes were validated by the DAT-read summarizer.
The race screenshots show the active start area. Static ordinary selector
row 2 contains candidate IDs 10–14 in its five distinct positions, repeated
in slots 5–9. The live owner fields `+0x3054/+0x3058` were not sampled, so no
runtime row or slot values are claimed.

| Liga C stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; read calls) | Trace SHA-256 | Runner exit |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | `20261105T201418Z-2443188` | 103; `48b3768b20ac4670e04f2944f947103502f1caf2679a32370997b59050b91e9b` | 104 / 117; `ea8d883d30ced6d013e0eacbd8899d1a2c9b2e1011e8735368447f8f1e71c184` | ID 10; 43,770,620; 5,614,568 bytes; 57 | `49b9276198e1f7d059c7673db8bd429b6a23857c582446bbf084176bd377505b` | 124, deadline |
| 2 | `20261105T201824Z-2444738` | 105; `bb4ebbe24b3c2c257e9536143803dff8725694f7090774490108fefd89492bcf` | 106 / 119; `260f60d7e2c070916f852bb654dfac2330ce764903942326e737e8e8c46bf033` | ID 11; 49,385,188; 9,002,004 bytes; 91 | `e3148b89e2aa48c36cfc1da77921929840370e426d5e90d72fb4005d5afcd434` | 1, deadline |
| 3 | `20261105T203352Z-2461837` | 117; `d476315a5c7eea5674add82c9e2d3ea476a763ea58f9f4de786d5279037abddf` | 118 / 131; `a7592bc3c32f1e7bd895859f4d4e18ada25b8a9ab5f83c237bd760747f6899b3` | ID 12; 58,387,192; 5,639,380 bytes; 57 | `c321da4f9c5e348a3c63c03da0e0750f3e784068ea3c4b874c0177aa0429a121` | 1, deadline |
| 4 | `20261105T203848Z-2467057` | 117; `7eb6020424a9334aa2ddb226eb23eff5fef75e3e9462c3974483df884be5b455` | 118 / 131; `e7bc9277d7e14fabe98b49012f6aec3d26533f85e17d671724234652b1809da4` | ID 13; 64,026,572; 3,546,760 bytes; 36 | `f153a3a22297817bdb7ae3adee83fcbea9f434847b9df8e9a77bc4bda82061c9` | 1, deadline |
| 5 | `20261105T204222Z-2470951` | 119; `f9aa38023f149cbe5a66438da79f75945c72e7c54326759ab0d6b9e740c67ca8` | 120 / 133; `68811e4fa5f8400d143e30349805ba1a6d7361bde8e7f6c202e4ddbfa3c95060` | ID 14; 67,573,332; 6,898,408 bytes; 69 | `741bdf4bfc6b466b8b8c26ac43a697f4490bd6362793d1124bb6138d593e7142` | 1, deadline |

All five traces recorded zero failed reads and 3,400 unmapped bytes outside
the mapped resource ranges. For each candidate, `unique_bytes` equals the
entry length, establishing a complete path-filtered read after confirmation.
All five isolated Xvfb smokes and post-run canonical asset checks passed. The
bounded run reached its deadline marker in every case; the runner reported
status 124 for stage 1 and status 1 for stages 2–5. The latter nonzero status
remains an unresolved runner result and is not called a clean exit. The saved
selector and race captures plus the complete post-confirmation reads remain
available under the run IDs above.

The local original/native panels are ignored by Git:

| Liga C stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-c-stage-1-resource-10.png` | `871cdea3027f672e6f3cbd274f69b05cf3d2664f09830883ac8bbe3d5f57a27a` | Shared road surface, yellow markings, and dry terrain; the native camera omits the race gantry. |
| 2 | `liga-c-stage-2-resource-11.png` | `73fe0a07b39e991ed44535c0cc30cbb625930d99da682f722a814982488d81ac` | Shared asphalt, red-white curbs, rocky hillside, and green roadside scenery; cameras show different sections. |
| 3 | `liga-c-stage-3-resource-12.png` | `890bd829543c49b4fe5f57c9e796253b261123acd9567475e0a9d5da0934de75` | Shared road markings and dry terrain; the native view omits the original cacti and start gantry. |
| 4 | `liga-c-stage-4-resource-13.png` | `0aa87920b66d27792616fdee3310fd126941b46c70538380e1450c7c4d1461de` | Both views show snow, asphalt, and a snowman; cameras show different sections. |
| 5 | `liga-c-stage-5-resource-14.png` | `55ac84ba1d8df24ee9754745dff8ffad8561f0b884e029509039e5fb250c64d8` | Shared road, red-white curbs, green terrain, and trees; cameras differ. |

The native panels use the shared partial tile-map camera `(5143,1925)` and do
not show the original car or HUD. They are qualitative visual comparisons,
not camera-aligned or pixel-level parity claims. All five panels were attached
to Draft PR #10.

## Liga D five-stage sequence and resource correlations (2026-11-05)

Per owner confirmation, Liga D also has five stages. Five isolated runs started
from the initial Liga A preview, advanced three times with `>>` to the visible
Liga D category, then used zero through four `>` actions for stages 1–5.
Each saved selector capture visibly reads `Liga D`; after confirmation, each
run produced an active-race frame and a path-filtered read of one complete DAT
entry. The sequence correlates Liga D stages 1–5 with candidate resources
15–19 in order. This is a UI-action and resource-read correlation; the live
owner row and slot fields `+0x3054/+0x3058` were not sampled. Ordinary static
row 3 contains IDs 15–19 in its five distinct triples and repeats them in
slots 5–9.

| Liga D stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; reads) | Trace SHA-256 | Runner exit |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | `20261105T211113Z-2490343` | 105; `4bdcf1c3c7b9558f505cfa032bded372b3838343e105eee4578505ed0993c3db` | 106 / 119; `c7b1696bcc7e7e867abce0729ce7a2f9313eabcd575c669414ba2d4ba548a27c` | ID 15; 74,471,740; 3,789,152 bytes; 38 | `e2d1374bb1aa2e53c18b026e744dc8c0b0323461108a3d50c13aea9cc2d0e151` | 1, deadline; unresolved |
| 2 | `20261105T211950Z-2499226` | 107; `e5254707211b742537e0941fceb001beae97f0639fe1c067ac42a8dc0a0861d5` | 108 / 121; `d3e551a02e37a1568d5291238a2c40e403bc79b398f38efb7e03fda0a493cc64` | ID 16; 78,260,892; 4,557,232 bytes; 46 | `4c892bde7fdf45b691904dc0eaa36b72a63b2af7b5ef66e6ef51a775609e5266` | 124, deadline |
| 3 | `20261105T212352Z-2502979` | 109; `f8d6b8da4af660c654d2cc9daa7a82eb23bee380d098a38ea94879edc90c17e1` | 110 / 123; `4d754a2493e4be1c7d7a05d0c9631646b3f6d37cfa0798abfb8c8a7c7cce7d06` | ID 17; 82,818,124; 4,472,964 bytes; 45 | `e3b34d04708507e8b960180462bf03e074c51c80aa4bf11fc5490c5404879062` | 124, deadline |
| 4 | `20261105T212739Z-2509687` | 111; `969bcafdd7f8a1c7dc77aee79d701e191bab2210c92a438b01082248a2fe67b5` | 112 / 125; `2f2c70051a2965c42846e80df6d887784fc230a2e8892964bec3a72258977640` | ID 18; 87,291,088; 4,216,060 bytes; 43 | `adf34f0e677b3c873b913b690f02757d860302a2a52ed1254b18940788dd4fbc` | 124, deadline |
| 5 | `20261105T213127Z-2515038` | 113; `7f3045df0ffe031935e6e1d0fa95f69dff5950b769987c01c49b7e234eebe095` | 114 / 127; `69169fc53647c3c39cd1a94670842fe04ee0be0972b54a900bd97e33d4780ec0` | ID 19; 91,507,148; 6,329,768 bytes; 64 | `fa1d5af0519905fcf7a5f5e19c57884c408f8e57971c12d3f5382db084451e13` | 1, deadline; X11 `BadWindow` at shutdown |

All five traces had zero failed reads and 3,400 unmapped bytes outside mapped
resource ranges. For each candidate, `unique_bytes` equals the entry length,
so the path-filtered read covers the complete resource after confirmation.
All five Xvfb isolation smokes passed, and the repository and mounted EXE/DAT
hashes matched the pinned reference before and after each run. Stages 1 and 5
returned status 1 at the deadline; stage 5's log records an X11 `BadWindow`
error during shutdown. These statuses remain unresolved, so they are not
reported as clean exits. The saved selector, race, and trace files remain
under the run IDs in the table.

The local original/native panels are ignored by Git:

| Liga D stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-d-stage-1-resource-15.png` | `94b9d2e31cfc58e4bc892397c7367aedc919b77e67ae680d37b9ddc00c407f5e` | Shared snow, asphalt, and red-white curbs; the start gantry is absent from the native view. |
| 2 | `liga-d-stage-2-resource-16.png` | `388ed52b7a6c07307d6983a93aea607053fc7f7a168df85b59de34209bc1642d` | Shared water and a yellow slope; the native map is largely unfilled and omits the race road. |
| 3 | `liga-d-stage-3-resource-17.png` | `bb634f4cd8d5e39dd956f59783ae0bb49f088c5c76c0afd40753c07d0685b423` | Shared snow; the native view shows mostly terrain while the original shows a paved curve and gantry. |
| 4 | `liga-d-stage-4-resource-18.png` | `d405ce21fbb0ae3f0aed7c9932a05e86e171f7ef66614cc12b683646cf7c7982` | Shared green terrain, fencing, and asphalt; the samples show different sections. |
| 5 | `liga-d-stage-5-resource-19.png` | `e91f6ec5bb3da1aa8c250221dace9ca7f30265c02307acee53118a9d78d349f7` | Shared road, fencing, and green terrain; the cameras show different sections. |

These are qualitative comparisons against the native viewer's shared partial
tile-map camera `(5143,1925)`. They do not show camera alignment, pixel parity,
the original car and HUD in the native viewer, or full-scene reconstruction.
All five Liga D panels were attached to Draft PR #10.

## Liga E five-stage sequence and resource correlations (2026-11-05)

Per owner confirmation, Liga E has five stages. Five isolated runs started
from the initial Liga A preview, advanced four times with `>>` to the visible
Liga E category, then used zero through four `>` actions for stages 1–5.
Each saved selector capture visibly reads `Liga E`; after confirmation, each
run produced an active-race frame and a path-filtered read of one complete DAT
entry. The sequence correlates Liga E stages 1–5 with candidate resources
20–24 in order. This is a UI-action and resource-read correlation; the live
owner row and slot fields `+0x3054/+0x3058` were not sampled. Ordinary static
row 4 contains IDs 20–24 in its five distinct triples and repeats them in
slots 5–9.

| Liga E stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; reads) | Trace SHA-256 | Runner exit |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | `20261105T215409Z-2529620` | 107; `7c4a7c2a3c714a0515ddf10fefb6b5a9b2479aecfdc91b0e58d0bb2f50acaa66` | 108 / 121; `0291c8420e99e01241963fcb17a2980cc9480b763fb70723def2336cd78cf9fe` | ID 20; 97,836,916; 5,830,640 bytes; 59 | `11098e9a9e15e7d7f00e2cbae42cfcfa5d27776ed1576e0f12bc9c9001cf8e7a` | 1; deadline marker present; unresolved |
| 2 | `20261105T215801Z-2531782` | 109; `b24c4a0793d02d64a9f32a0fb259327ea7a20c9add03235a1bfb7d0e29d4353b` | 110 / 123; `6320da41357a2def4181e9cd99b6f1e832b9f0afbf0fc53f2bdf55224692797f` | ID 21; 103,667,556; 5,925,756 bytes; 60 | `79c3c30bd14c9d80c482096145d1e594b744955e37120bd4a6a9167048e3a304` | 1; deadline marker present; unresolved |
| 3 | `20261105T220141Z-2533950` | 111; `4f7da94ea42277dd3e9d49c3b95423a77044734b2186c12a4a49fd87da77081f` | 112 / 125; `a67b471bf9c88e4edcd377568cf0cff2464485a10940f88284ec49acade8138f` | ID 22; 109,593,312; 4,548,480 bytes; 46 | `0fd3ca8e4f6a6d6bdc066a352012db4411bc6cf7250bf33981f1c443ae2f1812` | 124; deadline |
| 4 | `20261105T220520Z-2536354` | 113; `d060b21c3a212557ff674eb2c2f2ad3e8695aa726f1e1f557952d8da9379fad1` | 114 / 127; `2dca3420b15d86c64a07ac2e5bc6e20537a2bf8879c2f5fc503ddca121ba9007` | ID 23; 114,141,792; 7,268,484 bytes; 73 | `6729c8adc6c92e51a36d30ab468f1c7c2fd67f8af3738ee8a5ac468c0b67b0f3` | 1; deadline marker present; unresolved |
| 5 | `20261105T221033Z-2541385` | 115; `b4f4e891a6cd73d23801e3d02a5c51962023bd88a0f7ebc5296e4315cf36dca0` | 116 / 129; `febb54ab403c0146351e13de7564e3f0117625d931d6f7771e1028cb92fcfa7f` | ID 24; 121,410,276; 6,337,728 bytes; 64 | `258f7fdaf00b73d9ac4b02ece8bf39c40c39eed8ed66f1e759e5dda8545729b9` | 124; deadline |

All five traces had zero failed reads and 3,400 unmapped bytes outside mapped
resource ranges. For each candidate, `unique_bytes` equals the complete entry
length and the read covers one contiguous range. All five Xvfb isolation
smokes passed, and repository and mounted EXE/DAT hashes matched the pinned
reference before and after each run. Stages 1, 2, and 4 returned status 1
with a deadline marker; stages 3 and 5 returned 124 at the deadline. These
statuses remain unresolved and are not reported as clean exits.

The local original/native panels are ignored by Git:

| Liga E stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-e-stage-1-resource-20.png` | `7ed3803de1f5aa5c819df4c91ca08e4a07385d5a2a66c47155b1facac466896c` | Shared road, railings, and dry terrain; the native view also shows a bridge over water. |
| 2 | `liga-e-stage-2-resource-21.png` | `f68e64ea1774435df7d3169d7dcbec2be8ccbd596ebadd910f0e32bb0b9a86f3` | Shared road, red-white curbs, fencing, and snow or ice; cameras differ. |
| 3 | `liga-e-stage-3-resource-22.png` | `96274cf6145f74edfeb7942c51954ba91652eb58893140cf19a75697a70bcd8a` | Shared road, green foliage, and rocky terrain; cameras differ. |
| 4 | `liga-e-stage-4-resource-23.png` | `169f3ca8537bbd996edaad146bb74d1cfbb92442adde5c6eb4be570fcac5d385` | Shared snow, road, and red-white curbs; the native view omits the original gantry. |
| 5 | `liga-e-stage-5-resource-24.png` | `62b571068d495e92e749004c4081b4f8624a0094ad36b62653b896d37df257a0` | Shared road markings and volcanic terrain; cameras differ. |

These are qualitative comparisons against the native viewer's shared partial
tile-map camera `(5143,1925)`. They do not show camera alignment, pixel parity,
the original car and HUD in the native viewer, or full-scene reconstruction.
All five Liga E panels were attached to Draft PR #10.

## Liga F five-stage sequence and resource correlations (2026-11-05)

Five isolated runs started from the initial Liga A preview, advanced five
times with `>>` to the visible Liga F category, then used zero through four
`>` actions for stages 1–5. Each accepted selector capture visibly reads
`Liga F`; after confirmation, the run produced an active-race frame and a
path-filtered read of one complete DAT entry. The sequence correlates Liga F
stages 1–5 with candidates 25–29 in order. This is a UI-action and
resource-read correlation; the live owner row and slot fields
`+0x3054/+0x3058` were not sampled. Ordinary static row 5 contains IDs 25–29
in its five distinct triples and repeats them in slots 5–9.

| Liga F stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; reads) | Trace SHA-256 | Runner exit |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | `20261105T222606Z-2556321` | 109; `63a93dc817bc11557aa45a166377f737f27a89488728ed77f2866eff4b3aa398` | 110 / 123; `0dfb1408415fd6fcafaed493bdcfea0b333026fc96dd54a1344b936af84045ae` | ID 25; 127,748,004; 7,035,480 bytes; 71 | `508a13f91421d052f069929d9e1cb1ec3f3edf5f5b7d0d9f618956c8fe3e3797` | 124; deadline |
| 2 | `20261105T222912Z-2558020` | 111; `3e380ee870f6dca0c531c2fe9ef7fbcad13c92fdddb1fd9b412aed99b7dc231` | 112 / 125; `031d4172d66d27805ea1812c556f46f4664caa11d77844676a200b4045b2b017` | ID 26; 134,783,484; 4,014,696 bytes; 41 | `584f90657ca7d135deb7134f827100414fb5c1ca65715c7527ffd6f55f84bf54` | 124; deadline |
| 3 | `20261105T223228Z-2560686` | 113; `bbb3942fe604c3531b2872513a25f4c9f27bb255875c2a0ed34d1c92d06a364e` | 114 / 127; `b61517b0f80fe618ed2011f1cbbd92f4b2d68f9d14c35f950cbd80bf70998da2` | ID 27; 138,798,180; 6,069,092 bytes; 61 | `4e2ab7094cd7ec792d6e0cac7ae07eb6e6cc08da9d8054bff3e73a1d7427f601` | 124; deadline; X11 `BadWindow` at shutdown |
| 4 | `20261105T223543Z-2564805` | 115; `740b189c2c69249d02455a692a103d05dc8f9ca1f58762c4ebdb3f9291a672ec` | 116 / 129; `3b5b2fa83b1d5742425c519b1f5d17e43a9565ad9b3e84c77ab47d4fc8421608` | ID 28; 144,867,272; 5,783,572 bytes; 58 | `133822614502e72be5a242e2866e606ad0ba83dc7738aa1b498da847389ca4d3` | 1; deadline; X11 `BadWindow` at shutdown; unresolved |
| 5 | `20261105T224446Z-2575006` | 119; `d710f050d2c8a6958e30e561754c05293296077f6b1c5383dfd4601ad8dc23cc` | 120 / 133; `de98079f5a7a7c6fd76ea5bf650374afc9c85fb513372dd656f12aa45d422022` | ID 29; 150,650,844; 7,319,844 bytes; 74 | `822c969afb14b0ace58dc7aaf602241cb81adac3dd4fba888c9d218aeabdb5f1` | 1; deadline marker; unresolved |

The first F5 attempt, run `20261105T223932Z-2570287`, is excluded: the
scheduled preview still showed the main menu and the trace contained no course
resource read. The delayed-start run in the table is the accepted F5 evidence.
All five accepted traces had zero failed reads and 3,400 unmapped bytes outside
mapped resources. Each `unique_bytes` count equals the complete entry length
and spans one contiguous range. All five Xvfb isolation smokes passed, and
repository and mounted EXE/DAT hashes matched the pinned reference before and
after each accepted run. F3 and F4 logged X11 `BadWindow` errors at shutdown;
F4 and F5 had status 1 at the deadline. These statuses are unresolved and are
not reported as clean exits.

The local original/native panels are ignored by Git:

| Liga F stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-f-stage-1-resource-25.png` | `c3ad22c93d7c98e26a5751d3e815760bf1d92d5158589aa8802adaca89ecbdb0` | Shared snow/ice terrain; the native raster misses most of the original road. |
| 2 | `liga-f-stage-2-resource-26.png` | `ed61bcaafdb47426fcc4b7760e7060887d2728d52e9150bee01568479cef5a9a` | Shared road, snow/ice, and red-white curbs; cameras differ. |
| 3 | `liga-f-stage-3-resource-27.png` | `613ea186fd8cda572368b762482cc106aba12a29066aef45fad6461c66d42484` | Shared road markings and volcanic terrain; cameras differ. |
| 4 | `liga-f-stage-4-resource-28.png` | `ff7e0697934c4d0177c73d1e87d128a7c0d580006032a4e885881de1fb1f7323` | Shared road, dry hillside, and vegetation; cameras differ. |
| 5 | `liga-f-stage-5-resource-29.png` | `97b571c9e2b4fc468b15c9738802d9a8757b9a2cd0eacb3599f25536f8bdf39e` | Shared road and green terrain; most of the native raster is unfilled. |

## Liga G five-stage sequence and resource correlations (2026-11-05)

Five isolated runs started from the initial Liga A preview, advanced six
times with `>>` to the visible Liga G category, then used zero through four
`>` actions for stages 1–5. Each saved selector capture visibly reads
`Liga G`; after confirmation, each run produced an active-race frame and a
path-filtered read of one complete DAT entry. The sequence correlates Liga G
stages 1–5 with candidates 30–34 in order. This is a UI-action and
resource-read correlation; the live owner row and slot fields
`+0x3054/+0x3058` were not sampled. Ordinary static row 6 contains IDs 30–34
in its five distinct triples and repeats them in slots 5–9.

| Liga G stage | Run ID | Selector preview (sec; PNG SHA-256) | Confirm / race capture (sec; PNG SHA-256) | DAT entry (offset; length; reads) | Trace SHA-256 | Runner exit |
| ---: | --- | --- | --- | --- | --- | --- |
| 1 | `20261105T224822Z-2579819` | 111; `eaf0b79b397153352437af92c699c5679e26538c5d5d3911cecac3ef80ca20de` | 112 / 125; `53c778976508c58ecf00963e5dc49d509d57b923a110ef648ac4f5a54e7ae7d5` | ID 30; 157,970,688; 7,187,504 bytes; 72 | `64157502d8fcc4e2fc10285b4c84772b3c98efffd8685805dabb3513f4484ad5` | 124; deadline |
| 2 | `20261105T225137Z-2584095` | 113; `757111a970a4d6a85456277b2e765246e609d5b09bf3ab3f5a6f86d66d4a5d60` | 114 / 127; `dc037b9ea8bf71043af7fcb5cc7b425d26f268443c9fb47fe6a7cba691a4cc2b` | ID 31; 165,158,192; 5,310,696 bytes; 54 | `069e703298fc1db163803e380d84ee6de2e243380a36cc32d7d82007817d2054` | 124; deadline |
| 3 | `20261105T225453Z-2587048` | 115; `bfddbec91611b1648e00c4c1bb62bffe77788426753a44bf2e36d791a82390a4` | 116 / 129; `2120d43cd379161b3fb26d93710fc46ac3b76a368d72cc87ae1df5781c4c7bc5` | ID 32; 170,468,888; 5,107,316 bytes; 52 | `14dd6d96b0c063723adfaf449ea4f16c1368f3055be72515316e3329af4d1722` | 124; deadline |
| 4 | `20261105T225801Z-2590443` | 117; `d5d7aa5ce38f50652483aa73607f790c501ff9ed78e3e77ea62ddd77d55de991` | 118 / 131; `5daabbe958cffe8d3bdc025f15d647a2da7244b9e8d38ad2647cbabfa9bd143e` | ID 33; 175,576,204; 8,542,544 bytes; 86 | `642dd71692934fd79741e7da30135159b99bb0a63183618725a612f560883269` | 124; deadline |
| 5 | `20261105T230121Z-2594410` | 119; `c6ba83a547e2b033bf49a7b20299c87ed732251312d5a8c864d5040f719525b2` | 120 / 133; `3a75ec5fa328a9fbc09921823d3a8db8f1bd529a3c5488112d12c00821032fb8` | ID 34; 184,118,748; 8,979,620 bytes; 90 | `cd102921a4c2ceddbfd53ea883d290eb27dc68ece53a476c02b13638393b78e6` | 124; deadline |

All five traces had zero failed reads and 3,400 unmapped bytes outside mapped
resources. Each `unique_bytes` count equals the complete entry length and
covers one contiguous range. All five Xvfb isolation smokes passed, and
repository and mounted EXE/DAT hashes matched the pinned reference before and
after each run. All runs returned status 124 at the configured deadline; these
are not reported as clean exits.

| Liga G stage | Panel | SHA-256 | Visual finding |
| ---: | --- | --- | --- |
| 1 | `liga-g-stage-1-resource-30.png` | `95591bcc7b74ce979e545ccda5372869a13359fbeaa5b51f8bd6d9379e651978` | Shared road, red-white curbs, and volcanic terrain; cameras differ. |
| 2 | `liga-g-stage-2-resource-31.png` | `c1d9df8c7a3a9c496ae99115e023f771d3f7b0851fd74c93b395f6d7c39820bc` | Shared snowy road and red-white curbs; cameras differ. |
| 3 | `liga-g-stage-3-resource-32.png` | `736c7a0a016a8cf869f5b0f87cc221f89fe3589cc9eafe785551aa9d9ad3952b` | Shared road, snow, and red-white curbs; cameras differ. |
| 4 | `liga-g-stage-4-resource-33.png` | `fd76e684374abddea23a1a92326bfe2e65b06f49d8b923a20db58a502de9eef7` | Shared road, lane markings, cacti, and dry terrain; cameras differ. |
| 5 | `liga-g-stage-5-resource-34.png` | `d72a3cb7485ba836040800adae861708e68822f612c03f6b06c5291dd8f7cb98` | Shared road and rocky terrain; cameras differ. |

The F and G panels are qualitative comparisons against the native viewer's
shared partial tile-map camera `(5143,1925)`. They do not show camera
alignment, pixel parity, the original car and HUD in the native viewer, or
full-scene reconstruction. All ten F/G panels were attached to Draft PR #10.

## Selector follow-up: Zufall and end-of-Liga inputs (2026-11-05)

Two additional bounded runs passed the private-display smoke test and matched
the pinned EXE and DAT hashes before and after execution. Both ended at the
configured deadline (status 124), after captures showed an active race and its
timer advancing; neither status is treated as a clean exit.

| Run | Input and visible selector result | Confirmed race resource | Read evidence |
| --- | --- | --- | --- |
| `20261105T233618Z-2613965` | Six `>>` advances reached Liga G; clicking `Zufall` at runner second 112 changed the label to Liga F in the second sample (`picker-113s.png`, SHA-256 `1110a39152b884d6ad041948b2a7a63c3ed0cca9907c9cbeacb18f9f3dfcc42`). | Candidate 28, Liga F stage 4 | Full 5,783,572-byte entry at offset 144,867,272; 58 reads; one contiguous range; zero failed reads. Trace SHA-256 `a3efc35622d4a5141cb2df061644f90fa7a20f354d0a87ad9603b571e344c39d`. |
| `20261105T234209Z-2615700` | One extra `>>` after six advances left the label at Liga G (`picker-113s.png`, SHA-256 `8b99fbe525e216a04384213fecc47b1650157aefaf86b66e62f3f585e7660f97`). | Candidate 30, Liga G stage 1 | Full 7,187,504-byte entry at offset 157,970,688; 72 reads; one contiguous range; zero failed reads. Trace SHA-256 `c732b82178349000dcabde22c7d8aabe556adfa68fc2930d42037dbac95e8f1f`. |

An exploratory run (`20261105T234746Z-2617203`) sent ten single-right click
actions one second apart after reaching Liga G. Captures at runner seconds 104
and 115 both show the `Liga G` label; the latter SHA-256 is
`14bf94c304c71b7fd44f259e9ac470f67982d0de3c031474c3d7316bf1c0906f`. After
confirmation, the trace read complete candidate 34 (Liga G stage 5): 8,979,620
bytes at offset 184,118,748 in 90 reads, one contiguous range, and zero failed
reads. Trace SHA-256:
`0abd3b88a2c18b03de221185433dbac703d96560ee4420b8ad9e98e4bf6e4d88`.
Because the ten inputs were deliberately compressed to one-second intervals,
this run does not establish that each click was accepted or reveal live
row/slot values. It confirms one outcome at G stage 5; it does not add stages
to a Liga's five-stage sequence.

These observations do not establish a total category count, the meaning of
the duplicated selector slots, or whether `Zufall` uses the special table.
All run artifacts remain under the ignored
`analysis/raw/runtime-traces/mcr03/followup/` tree.

## Static selector tail and label data (2026-11-06)

This pass uses the pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Evidence is retained in the ignored bundle
`analysis/raw/evidence-bundles/mcr07/mcr07-selector-labels-20261106-v1.json`.

`FUN_0044ed60` (VA `0x44ed60`, RVA `0x4ed60`) selects one 12-byte record from
the ordinary table at VA `0x46cbb8` (RVA `0x2cbb8`) or, for row `-1`, the
special table at VA `0x46cf78` (RVA `0x2cf78`). Its x86 instructions at
`0x44ed69`–`0x44ed76` compute `row * 10 + slot`, scale by three dwords, and
load the first dword of the record. `FUN_0041ac40` (VA `0x41ac40`, RVA
`0x1ac40`) passes the state fields at `+0x3054` and `+0x3058`; instructions
`0x41aebc`–`0x41aec5` independently form the same linear index. The complete
ordinary table read is 960 bytes: eight ten-slot rows of 12-byte records.
Each row has five distinct first-dword IDs repeated in slots 5–9. The handler
`FUN_00419580` increments the slot field and compares it with 10 at
`0x419f4a`–`0x419f59`; this is static control flow, not a runtime observation
of which row or slot the visible picker reaches.

Rows 0–6 already correlate by labeled selector previews and complete
post-confirmation resource reads with Liga A–G stages 1–5. Row 7 contains
IDs 35, 36, 37, 38, and 39, repeated in the second five slots. This is an
observed five-entry table group. It is not yet evidence that the group is
reachable in the UI or that it has a particular Liga name. The owner's
five-stage clarification remains consistent with the five distinct IDs per
row; duplicated slots do not constitute additional stages.

A separate 512-byte initialized-data read beginning at VA `0x46a8d0` (RVA
`0x2a8d0`) contains strings including `Liga I`, `League I`, `Liga J`,
`League J`, `Mond`, `Moon`, Liga G–A, and localized season names. The observed
range contains no `Liga H` string. Direct xref queries to the nearby pointer
table at `0x46a000` and the text at `0x46a8d0` returned no references. This
does not rule out computed or indirect access, and the text strings are not
linked to row 7. In particular, the adjacency of `Moon`/`Mond` text to other
labels is not evidence that row 7 selects a Moon course.

**Owner-provided scope clarification:** Moon is a special Liga H reached only
after deep campaign progression. This campaign route was not investigated in
the A–G pass and is not a reverse-engineered link between the static row-7
table and the Moon course.

Evidence IDs in the bundle:

- Getter assembly: `ev_5dda80cca7c696e9bb708d6d88fe606e3c9f012ab0f87bd3fc3bb7c8e4769888`.
- Caller assembly: `ev_c93b8d846115c54254d1e2f7f704eb4ba97e1e78c317de94153f2764aaa20d3f`.
- Handler assembly: `ev_84b8c229b0edd993cf09d0406ad240662a06a5a1894dbc55de3948c2c8bf4b22`.
- Full table read: `ev_32ff7e927d9d2510c6277d4c1847afc9d24914eb13c093cc51cfe0f768326058`.
- Text read: `ev_8d76ed23405caaa6b3c811fae617e4df8da0d4c17c662aba5956f0d0b102b7e6`.
- Empty xref results for `0x46a000` and `0x46a8d0`:
  `ev_acfabca4b1ae443583f5fa184ef09b1c70057ab14c54872e93867fae4df15379`
  and `ev_a8e7e57cd6df2fa9b7bf473ffedbb4c49556c6c662fedaef5c1f806010359ed1`.

Two earlier headless runs, `20261106T020315Z-2696749` and
`20261106T020857Z-2701648`, passed isolation smoke and canonical hash checks
but remained at the main menu. In the second run, early clicks targeted
transient X11 windows; neither run is selector or track evidence.

## Stable selector navigation and post-G confirmation (2026-11-06)

Run `20261106T030414Z-2746599` passed the Xvfb isolation smoke and verified
the pinned executable and DAT hashes in both the repository and read-only
mount. The updated input helpers waited for the same non-root X11 window to
remain under the pointer for three observations before focusing it. All 25
click logs identify game window `0x800042`, stable for 0.20–0.21 seconds.
The accepted captures at runner seconds 117 and 118 visibly show `Liga G`
after five additional clicks on the selector's `>>` control. The owner's
five-stage-per-Liga clarification distinguishes these league-control inputs
from extra stage choices.

The run confirmed the selection at runner second 119 and entered the active
race. A path-filtered DAT trace read candidate 30 in full: 7,187,504 bytes at
offset 157,970,688, across 72 read calls and one contiguous range, with zero
failed reads. The tracked matrix maps candidate 30 to Liga G stage 1. The
five additional `>>` inputs therefore did not expose row-7 candidate 35 on
this tested route, despite a changed route highlight in the small preview.
This does not rule out another route to row 7 or establish the runtime role of
all row-7 candidates. The live `+0x3054`/`+0x3058` row/slot values were not
sampled in this run.

The visible label was recorded in `picker-117s.png` (SHA-256
`08f727c398b772fa9d4e779963edad42b177153b3f20fe6e2db2463aea534d58`) and
`picker-118s.png` (SHA-256
`3744ae192efb61f5a2fb771aef3507b4a6697f8a712228ed0e4b826c0ad39e1b`). The
sanitized DAT summary is
`analysis/raw/runtime-traces/mcr03/followup/20261106T030414Z-2746599/dat-read-summary.json`;
the underlying trace SHA-256 is
`2ca20ff7480ea589969c64ca2a10c8e95425aa368c5537fdc3be8f4464a8c924`.
All captures and traces remain under the ignored runtime directory. The
total visible category count, alternate selector paths, and row-7 mapping
remain open.

## Direct live selector lookup for Liga G stage 1 (2026-11-06)

Headless run `20261106T035826Z-2790066` followed the successful Xvfb isolation
smoke `20261106T035029Z-2781538`; the runner verified the pinned executable
and DAT hashes before and after the run. The accepted `picker-117s.ppm` and
`picker-118s.ppm` captures show Liga G after five extra clicks on `>>`; their
SHA-256 values are `2d92871e95aae3bebe469beec0f260ddbc22ea78c320c032825580a4a61e4b7a`
and `c3f268be7b0273e201b0c010db5b11f4770614b0fac0cf6fbbf8cef4e4668e52`.

The trace used the selector's actual lookup return at VA `0x41ade7` (RVA
`0x1ade7`), immediately after `FUN_0041ac40` calls `FUN_0044ed60` at VA
`0x41ade2`. At function entry, instruction `0x41ac61` copies `ECX` to `EBP`;
the caller loads owner `+0x3054` and `+0x3058` as the lookup row and slot
before the call. GDB recorded owner `0x252fc4`, row 6, slot 0, and returned
course resource ID 30, then detached cleanly. The pinned executable SHA-256
is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
static instruction and function evidence is listed above. The GDB log SHA-256
is `0826e96f83c1cc2f7d4362f3ec7deff03bdb5a422dc6499e985c948b5820434d`.

After the five extra `>>` presses, the visible label remained Liga G. The
confirmation entered a race; the path-filtered DAT trace read resource 30 in
full: 7,187,504 of 7,187,504 bytes, 72 calls, one contiguous range, and zero
failed reads. Resource 30 begins at archive offset 157,970,688. The trace
SHA-256 is
`1a3393a0b5868459e8aa383aaaedb50e98724df5f028a35ce57ae1e45e6ed60d`.
The race capture at runner second 122 is retained as `picker-122s.ppm` (SHA-256
`807cd99e7db8f02dea621ba9dd648656478cc124c597b9979aeeb93c7bb4555c`). A
The bounded run ended with status 124 at its 145-second limit. A later runner
capture showed a Wine program-error dialog; no later frame is used as race
evidence.

This direct sample confirms the live selector values only for Liga G stage 1.
The tracer detached at the first row-6/slot-0 match, before the five extra
`>>` clicks; the subsequent label and full DAT read show that this tested
route still ended at candidate 30. Row 7 and the live values for other stages
remain open.
