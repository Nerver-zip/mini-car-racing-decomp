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
the preview within Liga A. This is still partial UI evidence: it does not
establish that Liga A–G are the only selectable categories, count every choice
within each category, or map any displayed choice to a getter row, slot, or DAT
ID. The strings Liga I, Liga J, and Fun-Strecken have not been reached in the
current route. Do not infer the number of selectable tracks from the candidate
table alone. ID 40 is absent from these two tables; this does not prove it is
unavailable through every possible game path.

`FUN_0044ed60` (RVA `0x4ed60`) reads 12-byte triples from ordinary table VA
`0x46cbb8` (RVA `0x2cbb8`) for row indices 0–7, and from special table VA
`0x46cf78` (RVA `0x2cf78`) for row index `-1`. The first dword is treated as
the candidate course resource ID. The other two dwords are unresolved. All
references are for EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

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
| 0 | 0 / 0, 5 | Unknown | Selected ID observed; local race capture `20261103T134051Z-1461740`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 1 | 0 / 1, 6 | Unknown | Selected ID observed; local race capture `20261103T134648Z-1462921`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 2 | 0 / 2, 7 | Unknown | Selected ID observed; local race capture `20261103T143322Z-1469380`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 3 | 0 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 4 | 0 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 5 | 1 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 6 | 1 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 7 | 1 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 8 | 1 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 9 | 1 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 10 | 2 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 11 | 2 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 12 | 2 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 13 | 2 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 14 | 2 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 15 | 3 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 16 | 3 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 17 | 3 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 18 | 3 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 19 | 3 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 20 | 4 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 21 | 4 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 22 | 4 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 23 | 4 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 24 | 4 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 25 | 5 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 26 | 5 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 27 | 5 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 28 | 5 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 29 | 5 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 30 | 6 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 31 | 6 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 32 | 6 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 33 | 6 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 34 | 6 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 35 | 7 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 36 | 7 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 37 | 7 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 38 | 7 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 39 | 7 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 41 | -1 / 0 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 42 | -1 / 1 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 43 | -1 / 2 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 44 | -1 / 3 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 45 | -1 / 4 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 46 | -1 / 5 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 47 | -1 / 6 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 48 | -1 / 7 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 49 | -1 / 8 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 50 | -1 / 9 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |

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
| 97 | Single-right at 96 | Liga A | Preview changed | `525cdba1f3194314a3bae6e4f3b66b5bf68ade43ec3e714822a0b2a4c309538f` |
| 99 | Single-right at 98 | Liga A | Preview changed | `fc7c668a20295075c40b85afcbcf64f09d53561e110f82643ad661bea35b9b2a` |
| 101 | `>>` at 100 | Liga B | Category advanced | `727c99b35f7c17cc59e6e8a1707d6c091d526f140eb378c4215f5eff9a498138` |
| 103 | `>>` at 102 | Liga C | Category advanced | `5f60170faf96a81a8354e24c655882aaec2ce4ad7003442530a7c6f8defc54f2` |
| 105 | `>>` at 104 | Liga D | Category advanced | `0d1c8a256bf9eb269dada1b3b564315b295b7a2606c3afb26fffc8c3a42b7786` |
| 107 | `>>` at 106 | Liga E | Category advanced | `06538cb4f70f3a9915b8d0d4d83e9d5ad9feab2cd47e28b7c56aa7d7f957579a` |
| 109 | `>>` at 108 | Liga F | Category advanced | `fd70461c6a465d3908d6700913abf46b33c22a99f302c62309bcee2799d7a841` |
| 111 | `>>` at 110 | Liga G | Category advanced | `8104d9b4a91a63b0e6ad253cd9f7e8f5e78655e32852e0224a19d962a32350e3` |
| 113 | `>>` at 112 | Liga G | No visible category change | `84eee964bb81b049ca9d1a6eb51b0bfb7c32ed74ae5915788c6295896ad9e43f` |
| 115 | `>>` at 114 | Liga G | No visible category change | `906bbbb6e1ab0ea89068966f286232970fc3618777ef1ed64465de3c505f6ee2` |
| 117 | `>>` at 116 | Liga G | No visible category change | `8a7ddfc51b7232907b9f845a0b46709c14fa00f6557297eb41642a531a5ed853` |
| 119 | Click `Zufall` at 118 | Liga F | Selection preview changed | `7f156a04a67dda6ade4446c1dd8e8f189cb4189ed6d06cf3f9fe1b3bd448cf2b` |

The ignored PPM captures are under
`analysis/raw/runtime-traces/mcr03/followup/20261105T103330Z-2281431/` as
`picker-{97,99,101,103,105,107,109,111,113,115,117,119}s.ppm`. The inputs
support an observed A→B→C→D→E→F→G sequence and a sampled `Zufall` action. They
do not establish the total category count, the number of course choices within
a category, or the resource ID behind a preview.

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

## Liga A preview progression (2026-11-05)

**Observed in isolated no-debug run** `20261105T104026Z-2287334`, with the
same verified pinned assets and selector-entry route. The initial Liga A
preview was captured, followed by 11 single-right (`>`) clicks two seconds
apart. All captures still show Liga A; the preview image kept changing and did
not visibly return to the initial image within those 11 clicks. This is a
lower-bound observation about displayed preview states, not a count of unique
tracks or resources.

| Runner second | `>` clicks completed | Observation | Local capture SHA-256 |
| ---: | ---: | --- | --- |
| 95 | 0 | Initial preview | `46e42471f823697619cd18e53a8afba575ef4dd0c4d9061285d9b353064734b7` |
| 97 | 1 | Preview changed | `ca4e7fda7e98e0ce49caffee690a0bff86035d0f19b0bce4943e1356874f3515` |
| 99 | 2 | Preview changed | `ca98947258225319988924ab685205f12c446641f1e67cd8baf7c8a4ca68df91` |
| 101 | 3 | Preview changed | `beae6510df8b3d16e2cf7c6e3dd46c510787cef10fe04f0e7b6afa6753fb6ded` |
| 103 | 4 | Preview changed | `0dd8ed84f2fd2332d7f3f3b23915e0385c236ce762af01fc6e0f21351a4efd0b` |
| 105 | 5 | Preview changed | `6d73cd516d6a17f104146abb95b6757db68dcbcfd18e36e6128d1c7ef9fbbc88` |
| 107 | 6 | Preview changed | `d67623c5ad24064ad4d5507fcf026149f759284cffc1144e0eedcd6107ee59f7` |
| 109 | 7 | Preview changed | `6405c82db940310a17d5fa3c7a8fdf60ccb6dcf62830ac59cd81418fe6aaecfe` |
| 111 | 8 | Preview changed | `d942d5364023701a1e46a29e79cce9481d37869cf28ba79c72f9c6e4e6507ea7` |
| 113 | 9 | Preview changed | `0b6671749ca62b88dd20bda0a57ef8ac09d35f1a3c74d460c4d955837669b56e` |
| 115 | 10 | Preview changed | `d3dd736f43ad4f225488fb3b2946b925e5236ae8ef733950ad1030f5f672222d` |
| 117 | 11 | Preview changed | `53225a544c1fb0432c2a39af2e5dea937848d7704a8ad24232b4e21c5ef38c3c` |

The ignored PPM files are
`analysis/raw/runtime-traces/mcr03/followup/20261105T104026Z-2287334/picker-{95,97,99,101,103,105,107,109,111,113,115,117}s.ppm`.
This sequence does not establish whether adjacent previews use distinct DAT
IDs or whether the UI eventually wraps; do not use it to assign the repeated
static table slots to choices.

### Loader-boundary probe status

Run `20261105T102752Z-2276977` attempted to correlate a `>` preview change with
`FUN_0044c6f0`. Its report
`analysis/raw/runtime-traces/mcr03/followup/20261105T102752Z-2276977/runtime-map-loader-entry.json`
has status `not_captured`, with no observed loader entry or resource ID. GDB
timed out without reaching the breakpoint and the Wine game process exited
with status 1. The isolation smoke and post-run asset hash checks passed. This
probe is inconclusive and does not establish whether the preview action calls
the loader.
