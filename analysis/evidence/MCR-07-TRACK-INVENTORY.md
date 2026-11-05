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
candidates**, not yet 50 UI-verified tracks.

Strings in the executable include `Liga A` through `Liga G`, `Liga I`, `Liga
J`, `Fun-Strecken`, and `Zufall`. A bounded no-debug UI traversal directly
reached Liga A through Liga G with the `>>` control; three further presses at
Liga G left the visible category unchanged. A separate click on the `Zufall`
button changed the displayed selection to Liga F in that sample. `>` changed
the captured thumbnail state within Liga A, but a timed no-input control shows
that its blue route highlight animates on its own. The preview sequence is not
evidence for a stage count. **User-provided context for this continuation:**
there are five stages per Liga. The ordinary table's five distinct candidate
triples per row are consistent with that count; all five triples repeat
identically in slots 5–9. Static menu code nevertheless indexes ten positions
per row before advancing the row, so the repeated half's purpose and its
relationship to visible stages remain unresolved. No UI stage has yet been
mapped to a row, slot, or DAT ID. This is still partial UI evidence: it does
not establish that Liga A–G are the only selectable categories or map each
stage to a resource. The strings Liga I, Liga J, and Fun-Strecken have not been
reached in the current route. Do not infer the complete track inventory from
the candidate table alone. ID 40 is absent from these two tables; this does
not prove it is unavailable through every possible game path.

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
| 0 | 0 / 0, 5 | Unknown | Selected ID observed in `20261103T134051Z-1461740`; active-race target in `20261105T113016Z-2313413` matches the prior course-0 raster; UI row/slot uncorrelated | PASS | Course-0 tile raster (99.5526% in one target state); vehicle/HUD not rendered | PARTIAL: background raster only |
| 1 | 0 / 1, 6 | Unknown | Selected ID observed; local race capture `20261103T134648Z-1462921`; UI row/slot uncorrelated | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 2 | 0 / 2, 7 | Unknown | Selected ID observed; local race capture `20261103T143322Z-1469380`; UI row/slot uncorrelated | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 3 | 0 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 4 | 0 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 5 | 1 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 6 | 1 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 7 | 1 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 8 | 1 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 9 | 1 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 10 | 2 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 11 | 2 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 12 | 2 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 13 | 2 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 14 | 2 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 15 | 3 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 16 | 3 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 17 | 3 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 18 | 3 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 19 | 3 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 20 | 4 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 21 | 4 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 22 | 4 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 23 | 4 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 24 | 4 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 25 | 5 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 26 | 5 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 27 | 5 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 28 | 5 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 29 | 5 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 30 | 6 / 0, 5 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 31 | 6 / 1, 6 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 32 | 6 / 2, 7 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 33 | 6 / 3, 8 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
| 34 | 6 / 4, 9 | Unknown | Static table only | PASS | Partial tile raster captured; not original-compared | NOT_COMPARED |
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

- Traverse the entire original selector UI and count the choices shown by the
  executable, including all league/category labels and the special selection.
- Correlate each visible choice and its exact input procedure to the getter's
  row/slot and returned DAT resource ID; the partial navigation above has not
  established that the static getter supplies these previews.
- Capture one original gameplay frame per UI-verified track and preserve its
  run ID and local ignored capture path.
- Integrate a source-derived visual environment into the native viewer and
  make a closest-practical comparison capture for each supported track.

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
support an observed A→B→C→D→E→F→G sequence and a sampled `Zufall` action. The
timed Liga A previews are confounded by thumbnail animation, as shown in the
no-input control below. This category traversal does not independently verify
the owner-provided five-stage count. The total category count and
stage-to-resource mapping remain open.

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
not visibly return to the initial image within those 11 clicks. The five-stage
count is owner-provided context, not a result of this run. The timed no-input
control below shows that the route highlight animates independently, so these
frames do not establish how many distinct stages the clicks selected or whether
any previews repeat.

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
This sequence does not establish whether adjacent previews use distinct DAT
IDs or whether the UI eventually wraps; do not use it to assign the repeated
static table slots to choices.

## No-input preview control (2026-11-05)

**Observed in isolated no-debug run** `20261105T105211Z-2296651`. After entering
the selector, no mouse or keyboard input was sent. Five captures two seconds
apart all show Liga A and the same terrain/course backdrop. The blue-highlighted
portion of the route line changes position between frames. This establishes
that at least part of the thumbnail is animated without user input and
confounds the earlier timed `>` sequence as a stage-count measurement.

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

## Five-snapshot Liga A follow-up (2026-11-05)

**Observed in clean isolated no-debug run** `20261105T125015Z-2340643`. The
canonical EXE, DAT, ISO, and launcher hashes matched; the Xvfb isolation smoke
passed. The game stayed in the track selector and the bounded process exited
with status 124 as configured; no race was started. The initial capture and
four single-right (`>`) clicks two seconds apart all show the `Liga A` label.
The thumbnail contents change across the snapshots, including changes in the
landscape and route image. This is consistent with the owner-provided
five-stage-per-Liga count, but it does not independently verify that count or
map any preview to a getter row, slot, or DAT ID. The route overlay also
animates without input, as shown by the control above.

| Runner second | Action before capture | Visible category | Local capture SHA-256 |
| ---: | --- | --- | --- |
| 95 | Initial selection | Liga A | `3255bbfc2b682adb5a19c9d35a59397414dec64d9f1fa5f3c17fb65532a5f9b9` |
| 97 | Single-right at 96 | Liga A | `3c273a73a165dce75a2053a1b41f6050a366394ac97e49b04325ec55546cf8a6` |
| 99 | Single-right at 98 | Liga A | `51014217d35a9f96f2a9d1f7a437ac11a99e11899cef379c3727a7ced60ae2cd` |
| 101 | Single-right at 100 | Liga A | `de7af2af081608f9f90f023fb5f7d8d409544200c9a709596c73e0e6459297f1` |
| 103 | Single-right at 102 | Liga A | `5e56a49cfd78886af0266a33748004d416f96baae87609e7eae8510514181f19` |

The ignored full-screen PPM files are under
`analysis/raw/runtime-traces/mcr03/followup/20261105T125015Z-2340643/` as
`picker-{95,97,99,101,103}s.ppm`. A local, cropped preview contact sheet is
`liga-a-five-previews.png` in that directory (SHA-256
`ad362f3ee33d12d681625bf80c3b1ff170e3c6e22fa26ada056bc07c919fb3eb`). It is
derived from original-game captures and remains local-only.

Reproduce the bounded five-snapshot route:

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
    --click-after 100 513 238 --capture-at 101 \
    --click-after 102 513 238 --capture-at 103 \
    '/run/media/nerver/Asphalt Duell'
```
