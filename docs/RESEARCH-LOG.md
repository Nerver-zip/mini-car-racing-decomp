---
title: "Research Log"
summary: "Dated chronological investigation record from the static baseline onward. Historical: later entries may supersede earlier conclusions. Consult for chronology, not for current state."
category: evidence
status: historical
tags:
  - history
  - chronology
---

# Research log

> **Historical record.** Entries are dated and later entries may supersede
> earlier conclusions. For the current state read [HANDOFF.md](HANDOFF.md); for
> the document map read [INDEX.md](INDEX.md).

## Static baseline (2026-10-31)

The local Asphalt Duell ISO and loose game executable match the identities in
[`ASPHALT-DUELL-ARTIFACTS.md`](../analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md).
The separate eGames build is not present. No original executable or resource
bytes are tracked. Per [ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md),
Asphalt Duell is the canonical project target; cross-edition comparisons are
not required, and no equivalence to the eGames edition is asserted.

| Date | Build SHA-256 | Finding | Evidence | Confidence | Next test |
| --- | --- | --- | --- | --- | --- |
| 2026-10-31 | `75df2508…26d18af` | PE32 x86, GUI, image base `0x400000`, entry RVA `0x5326e`; imports include DirectDraw, DirectInput and DirectSound | `STARTUP-AND-PLATFORM.md` | Observed | Trace input and surface draw calls |
| 2026-10-31 | `75df2508…26d18af` | `FUN_0042c5f0` loads 425 offset/length pairs; the exact archive forms a contiguous partition | `DATFILE-READER.md` | Observed | Identify representative map/car payloads and codecs |
| 2026-10-31 | `75df2508…26d18af` | DirectDraw creates 640x480 surfaces and uses Blt, BltFast, Flip, and GetPixelFormat; Direct3D IIDs remain unreferenced | `STARTUP-AND-PLATFORM.md` | Observed / unresolved | Trace frame-level drawing, clipping, palettes and D3D interface paths |
| 2026-10-31 | `75df2508…26d18af` | Archive entry 139 is decoded as 16 groups × 32 row records; 16-bit 5:6:5 values are converted to DirectDraw channel masks | `DATFILE-READER.md` | Observed structure / inferred image-like role | Determine row-byte semantics and identify user-facing resource |
| 2026-10-31 | `710d228b…2b3355e` | `StartUp.exe` resolves `AsphaltDuell.exe` and calls `CreateProcessA` | `ASPHALT-DUELL-ARTIFACTS.md` | Observed statically | Runtime launcher behavior remains untested |

### Limits and next checks

- The initial static baseline did not execute the binary. A later, separately
  authorized Wine run first stopped at the original-CD/data check. With the
  `Y:` drive registered as a CD-ROM, a bounded replay opened and read
  `datfile.dat`. The user reports seeing the intro trailer and says skipping
  it would show the main menu. The controlled replay did not capture either
  screen or inspect gameplay; details are in
  `analysis/evidence/MCR-03-RECORD-LINEAGE.md`.
- Five sampled archive windows had moderate-to-high entropy, but this does
  not identify compression. One PCM WAVE payload is validated; entry 139 has
  a color-conversion path but its image role is unknown.
- Next static work: trace remaining indirect writer/consumer paths and the
  resource origin of the 108-byte records; map IDs to track/car/menu
  consumers, resolve entry 139's row-byte semantics, trace frame-level
  DirectDraw operations and DirectInput calls, and keep testing for a
  Direct3D interface path.
- At the end of this baseline, the C++ experiment decoded and bounds-checked
  only the archive index; it was not a game implementation or runtime
  compatibility claim.


## feat: catalog Asphalt Duell resources and parse entry 139 structure

Date: 2026-10-31.

Added a C++20 catalog that reuses the bounded index parser and samples each of
425 entries by seek, with a 256-byte default and 4,096-byte maximum. The checked
metadata-only JSON contains offsets, lengths, signature classifications,
sample entropy, size buckets, ID windows, and repeated-prefix ID groups. Its
SHA-256 is `2ae34bbe975ab438a92df7c873b975f15a8f6b6ef57833902589bf8ef35f1201`.
The largest repeated eight-byte sample-prefix cluster is IDs 253–356; the
prefix bytes are not recorded.

For resource 139, REA/Ghidra analysis plus exact-entry bounds checks support a
16-group × 32-row structure. Rows contain a count and three-byte records; the
last two bytes are 5:6:5 color inputs, while the first byte and coordinate
semantics remain unknown. The structural decoder consumes the full 8,757-byte
specimen but does not export pixels or identify an image, track, or vehicle.
Evidence and the MCR-02 consumer shortlist are in `analysis/evidence/`.

Validation: `cmake --preset dev`, `cmake --build --preset dev`, and
`ctest --preset dev` passed; all 7 tests passed, including synthetic malformed
payload/index cases and the bounded local archive check. The original EXE was
not executed and no payload bytes, screenshots, or previews were committed.

## MCR-02 structured resource consumers (2026-10-31)

Reference identity remains the Asphalt Duell executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and
archive SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Static REA/Ghidra inspection traced `FUN_0041ac40`'s mode path through
`FUN_0041eca0` (RVA `0x1eca0`) into `FUN_0043ab10` (RVA `0x3ab10`), which
loads IDs 198–232 and one mutually exclusive set, 233–242 or 243–252. It
also traced `FUN_004481f0` (RVA `0x481f0`) and the state/setup path through
`FUN_0041cd70` (RVA `0x1cd70`) for IDs 120–124 and table-selected IDs
158–189. The detailed ID extents, branch condition, caller/consumer RVAs,
and evidence references are in
[`MCR-02-STRUCTURED-RESOURCE-MAP.md`](../analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md).

`FUN_0043fd70` (RVA `0x3fd70`) reads a signed-positive count at `+4`,
overwrites `count` slots starting at `+8`, begins records at `+8 + count * 4`,
and advances by the dword at each record's `+0x0c`. Its instruction listing
confirms the slot write and step load at VAs `0x43fd86` and `0x43fd88` (RVAs
`0x3fd86` and `0x3fd88`). `FUN_0043f710` (RVA `0x3f710`) adds the resource
base to each dword in a signed-16-bit-counted table starting at `+12`; it
overwrites header fields with table start/end pointers and packed values.
Neither helper allocates or performs bounds checks. Some `FUN_0043f710`
targets land in later aligned resources, so its transformed table is not
modeled as an independent file-relative format.

The `FUN_0043fd70` layout is specified neutrally in
[`ASPHALT-DUELL-RECORD-CHAIN.md`](../formats/ASPHALT-DUELL-RECORD-CHAIN.md)
and exposed by `decode_asphalt_duell_record_chain()` as a borrowed, bounded
span view. Twenty-eight local resources (IDs 138, 158–178, 180, 228–232)
consume exactly their indexed extents under this parser: 620 total records,
4–42 per resource, with `step_bytes` from 36 to 5,832. These results are
specific to the pinned archive and do not give the records semantic names.

The current candidate ranking is IDs 218–252 first, the shared-object group
158–180 (with observed selections 165/166 and 174/175) second, and IDs
228–232 third. The first group reaches mode-specific consumers, 108-byte
repeated entries, three-slot subrecords, and transform
helpers; the second group reaches descriptor attachments and a 640-by-480
surface path. These observations make the families worth following but do
not identify a track, vehicle, checkpoint, collision mesh, surface type, or
vehicle-physics structure. No track or vehicle resource is confirmed.

Added a C++20 parser with explicit little-endian reads, typed errors, count and
step bounds, overflow-safe extent checks, no allocation or pointer rebasing,
and exact-end validation for the observed local sample. Synthetic tests cover
valid and empty chains, malformed/truncated headers and records, signed and
oversized counts, bad steps, an invalid next record, and trailing bytes. The
optional local-asset test reads 28 indexed resources and parses 620 records;
it returns CTest skip code 77 if the local archive is missing.

Validation on this tree: `cmake --preset dev` and
`cmake --build --preset dev` succeeded; `ctest --preset dev` passed all 9
tests, including the local asset checks. The original executable was not run,
no original files were modified, and no proprietary payload bytes were added
to Git. M1 remains open. The next experiment is to map the fields read from
the 108-byte entries to individual resource starts and continue into scene,
collision, surface/checkpoint, and vehicle-motion consumers.

## MCR-03 record lineage and gameplay consumer tracing (2026-10-31)

Static REA/Ghidra evidence traces the repeated 108-byte records from the
existing object field at `+0x33a0` into the mode handlers. The dispatcher
copies eight records (864 bytes) to a stack descriptor and copies changes back
after the mode 1/5/6 and 7–9 handlers. Mode 3 uses a separate one-off stack
descriptor. The handlers consume static-table indices, per-object table
indices, flag values, two copied dwords, sidecar transform indices, and a
null-terminated string. `FUN_0041fce0` applies sine/cosine transforms and
passes output records to `FUN_0043bc50`.

The dispatcher consumes a copy of the object's `+0x33a0` array, not a direct
pointer into the DAT staging buffer. Follow-up tracing found initialization,
selected-ID population, reset, record-construction, and bulk-update writers.
Some selected descriptors and strings come from a fixed table in the
executable's `.data` section; no direct copy from the loader's staging area to
`+0x33a0`, nor an exact DAT resource ID for these records, was established.
The table indices in two consumer paths resolve into static executable
tables; they are not shown to be archive IDs. A render/object descriptor role
is an inference only. No track, vehicle, checkpoint, collision, surface, or
physics semantics are confirmed. No parser or game logic was added.

A separately authorized Wine 11.21 launch initially showed the original-CD/
data-not-found prompt because the current drive was not registered as a
CD-ROM. A follow-up used a dedicated prefix, network-isolated bubblewrap, and
a read-only ISO mapped to `Y:` with the Wine drive type set to `cdrom`. The
direct `AsphaltDuell.exe` run resolved `Y:\` as its current directory, opened
`Y:\datfile.dat`, and completed repeated `ReadFile` calls before the 15-second
timeout. Hash checks before and after matched the pinned EXE and DAT.

You report seeing the intro trailer from your `StartUp.exe` launch and say
skipping it would show the game's main menu. The controlled follow-up did not
click the launcher or capture either screen, so the trailer/menu report remains
user-reported and is not evidence from that replay. It did not verify
controls or gameplay. Wine logged DirectPlay provider failures after the DAT
reads. The latest runner trace is under the ignored
`analysis/raw/runtime-traces/mcr03/followup/20261101T011356Z-619651/` directory.

Validation after the final documentation and runner updates passed:
`cmake --preset dev`, `cmake --build --preset dev`, and `ctest --preset dev`
(9/9, including both local-asset checks). `bash -n` and a Bubblewrap check of
the home masking/read-write mounts passed. The 15-second Wine replay opened
`Y:\datfile.dat`, completed repeated successful reads, and timed out with
status 124; the pinned executable and DAT hashes matched after the run. The
evidence report is
[`MCR-03-RECORD-LINEAGE.md`](../analysis/evidence/MCR-03-RECORD-LINEAGE.md).

## feat: isolate Wine runtime in a virtual display

Date: 2026-10-31.

The Wine runner now defaults to a private Xvfb display with a pre-created
Xauthority cookie, namespace isolation, a mandatory connection smoke test,
and bounded logs. A Wine virtual desktop exposed the game's 640×480 mode;
the controlled run read the archive and captured an intro frame. Explicit
host mode was checked against a separate isolated virtual X server. Vulkan and
DirectPlay diagnostics remain unresolved, and menu/gameplay behavior was not
validated. Added asset-free fail-closed and log-cap regression checks. See
[`MCR-03-HEADLESS-WINE.md`](../analysis/evidence/MCR-03-HEADLESS-WINE.md).

## MCR-03 post-trailer screen follow-up (2026-11-01)

The isolated Xvfb runner sent one virtual Return to the focused game window at
15 seconds and captured the screen at 20 seconds. The capture shows the
driver setup panel and a driver-creation prompt over a rendered track scene.
The user identifies the post-trailer state as the game's main menu; the
capture independently confirms this immediate screen, while further menu
navigation and gameplay remain unverified. A second bounded capture shows
substantial black rendering areas. Both runs used the pinned EXE/DAT hashes
and timed out at the configured deadline. Screenshots and logs remain under
ignored `analysis/raw/runtime-traces/`; see
[`MCR-03-HEADLESS-WINE.md`](../analysis/evidence/MCR-03-HEADLESS-WINE.md).

## MCR-04 candidate payload decoder (2026-11-01)

REA/Ghidra decompilation of `FUN_00417ae0` (VA `0x417ae0`, RVA `0x17ae0`)
established a bounded mode-0/mode-1 cursor layout containing vertex records,
32-byte face records, 32-bit palette values, and byte-sampled textures. The
portable parser and format specification preserve opaque fields and tail
bytes. All 104 local entries 253–356 parse in eight 13-entry structural
families; no track, car, or menu role has been proven. Details and evidence
references are in
[`MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md`](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md).

`cmake --preset dev`, `cmake --build --preset dev`, and
`ctest --preset dev --output-on-failure` passed on the current tree (12/12).
The local-archive regression directly validated 104 candidate payloads and
their within-family pre-palette prefix behavior. The isolated MCR-03 runner
smoke check also passed with the Return helper enabled.

The controlled runtime transition and the static parser evidence are
independent: the captured driver setup screen does not identify any of these
DAT IDs. REA/Ghidra's required static-analysis operations continue to work on
the exact SHA-pinned x86 PE. The Ghidra provider does not implement the
optional generic `current_document` operation.

## feat: map per-driver vehicle model resources

Date: 2026-11-01.

The static family is now tied to the pinned executable's per-driver selection
and consumer path. `FUN_0044ee10` maps an 8×13 model/variant table in
`DAT_0046c9c4` to IDs 253–356; `DAT_0046c990` supplies the offsets 0–12, and
variant `-1` selects the first ID in a row. `FUN_00407ce0` stores the selected
ID at `+0xb00` in each 3,000-byte driver record. `FUN_0041dd00` selects that
DAT entry, sends it through `FUN_00424f20` and `FUN_00417ae0`, then stores the
returned parser slot at record offset `+0x7ec`. `FUN_0041fce0` reads the same
field, looks up the parsed object in the same slot table, and passes its
geometric bounds through `FUN_00417950` and `FUN_00408110` before
`FUN_0040c100` initializes coordinate/vector fields. Function and table
Evidence IDs, resource extents, and the arithmetic joining the two slot-table
addresses are in
[`MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md`](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md).

The C++20 addition `asphalt_duell_vehicle_model_resource_id()` reproduces the
bounded selection table. A synthetic test checks all 104 outputs, default
variant behavior, and invalid inputs. The optional local-DAT test now uses
that lookup to resolve each model/variant ID through the archive index before
checking payload lengths, counts, bounds, and within-row differences.

An earlier controlled private-Xvfb Wine capture showed the trailer. A single
virtual Return in the follow-up skipped it and exposed the post-trailer main
menu at the driver setup panel, with a creation dialog and a rendered track
scene. This independently establishes the application context, but does not
identify the selected row or resource ID. Seven resource rows
preserve geometry through the face records while palettes differ; row 331–343
also diverges before its palette, so the 13 variants are not labeled
color-only. No named vehicle, track resource, or render-complete port is
claimed. The implementation and tests remain pinned to the EXE and DAT hashes
recorded at the top of the MCR-04 evidence note.

Validation after the code changes: `git diff --check`, `cmake --preset dev`,
`cmake --build --preset dev`, and `ctest --preset dev --output-on-failure`
passed; CTest reported 13/13, including the synthetic mapping test and all
local-asset checks. The canonical EXE/DAT SHA-256 values matched before and
after the checks. The original executable was not launched during this
follow-up.

## feat: add MCR-06 staged vehicle appearance validation

Date: 2026-11-01.

Started MCR-06 from clean `main` after MCR-05 PR #7 merged. The portable
material-preparation path now rejects any texture sample outside the decoded
palette and reports the texture index and sample offset. The native
`--validate-all` JSON uses schema version 2 and records geometry parsing,
indexed-texture decoding, UV mapping, material binding, wheel assembly, GPU
draw, visible geometry, and reference-comparison status separately. Current
runs retain diagnostic face-color rendering and explicitly leave UV/material
binding, wheels, and reference comparison unresolved.

Added an optional canonical-asset CTest and a manual `main`-only protected
workflow. It requires a reviewed GitHub environment and a dedicated Linux
runner with read-only canonical files outside the checkout. It prints stage
counts and does not upload proprietary outputs. The public CI remains
asset-free. The initial Ghidra evidence note records paired face-corner fields,
palette lookup and color-ramp behavior, selector-based mesh extraction, and
five embedded mesh templates without attributing them to wheels.

Validation: dev CTest passed 18/18, including all 104 canonical resource
records under Mesa llvmpipe; graphics-free core CTest passed 16/16. The new
protected workflow passes `actionlint`. The repository's existing
`ubuntu-26.04` hosted-runner label is not in the installed actionlint 1.7.12
label list, so the combined lint command was checked with that one existing
label warning ignored. These results do not establish textured appearance
parity. See
[`MCR-06-VEHICLE-APPEARANCE.md`](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
and [`MCR-06-APPEARANCE-VALIDATION.md`](MCR-06-APPEARANCE-VALIDATION.md).

## feat(mcr-06): add indexed texture preview with explicit limits

Date: 2026-11-01.

Static Ghidra evidence for the pinned executable confirms that
`FUN_004142e0` (RVA `0x142e0`) reads signed face-corner pairs as U/256 and V/64,
then masks the row-major 64-wide sample address with `opaque_word >> 2`. It
also confirms a nearest indexed sample followed by a 32-level palette lookup;
`FUN_004153d0` derives the integer ramp and channel byte order. The wrapper
`FUN_00413df0` dispatches by a prepared packed face-color word, so the preview's
non-`255` selector-to-texture binding remains an interpretation until
reference-image parity is checked. RGB565 masks, lighting, exact quad spans,
and wheel assembly remain unresolved.

The native viewer now applies a per-face indexed-texture preview, records each
pipeline stage in schema 3, and can capture all 104 model/variant combinations.
Regression checks cover signed coordinate scales, masked addresses, selector
preview policy, and the palette ramp. A qualitative review found row 6,
variant 8 (DAT 326) visually closest to the yellow checkerboard car in the
original picker capture; this does not identify the original variant or prove
pixel parity. Static analysis also found four scene-record allocations and a
procedural cylinder candidate, but no placement link to vehicle wheels.

Validation on this tree:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure
cmake --preset core
cmake --build --preset core --parallel 4
ctest --preset core --output-on-failure
```

Dev CTest reported 18/18, including the canonical 104-resource Xvfb/llvmpipe
matrix; core CTest passed 16/16. The protected
canonical-asset GitHub workflow remains unexercised. Keep PR #8 in Draft while
wheel placement and original appearance parity remain open.

## MCR-06 continuation: trace material consumers and review all variants

Date: 2026-11-01.

Continued from the Draft PR after `main` changed to skip Draft checks. Traced
the signed face selector through `FUN_00413e40`, the descriptor lookup and
masked indexed UV read in `FUN_004142e0`, the projected-face dispatch, and the
DirectDraw palette ramp. The isolated 640×480×16 Wine primary-surface log
reports RGB565 masks; the portable renderer now applies the corresponding
mask-width integer conversion while preserving wireframe, texture-atlas,
grayscale-index, and raw-palette diagnostics. Lighting and exact quad edge
rounding remain open.

Extended the embedded-mesh trace through per-vehicle selector component tables
and the projected-object draw. Refined the four-point trail: `FUN_0040b460`
updates four coordinate records and conditionally sends point pairs through
`FUN_00425010` to the clipped screen-space line/pattern path in `FUN_00439590`
and its event recorder `FUN_00439850`. This route does not bind the procedural
cylinder to a wheel draw slot. Wheel assembly remains unverified rather than
guessed; the evidence note records the new function RVAs and Evidence IDs.
Compared the isolated Micro and Kleinwagen captures against their mapped
default DAT resources. Added qualitative comparisons for the later `Meloreas`
and `Hengst` picker captures against row-6/row-7 variant-8 candidates. The
Meloreas/Hengst row associations follow six/seven navigation steps and remain
inferred. Model 6's livery resembles Meloreas but its body is taller and
boxier; model 7's low silhouette and yellow graphics are a closer Hengst
candidate, but camera, scale, missing wheels, and inferred mapping prevent an
identity claim. The schema-4 matrix therefore leaves all 104 reference
comparisons `not_compared`.

The fresh canonical run rendered all 104 combinations with 104 visible and 0
failures. Geometry, decode, pixel conversion, UV addressing, material binding,
texture application, GPU draw, and visibility each passed 104/104; wheel
assembly remained unverified 104/104. The 104-preview catalog and two
qualitative comparison sheets (the original three-pair review plus Meloreas
and Hengst candidate rows) are attached to private PR #8 with GitHub CLI
attachments. The later row assignments are explicitly labeled as inferred.
Full-resolution captures remain ignored locally.

Validation: dev CTest passed 18/18, graphics-free core CTest passed 16/16,
and the resource verifier checked the pinned EXE/DAT hashes and all 104 mesh
tails. The public `linux` check is skipped because PR #8 remains Draft. The
protected workflow is main-only and GitHub currently reports no self-hosted
runners, so no remote protected pass is available. Keep PR #8 Draft; wheel
binding, lighting, matched-camera comparison, quad rasterization, and
protected CI remain follow-up work.

## feat(mcr-06): render inferred contact-point wheel candidates

Date: 2026-11-01.

Continued the MCR-06 Draft follow-up. The mesh/corner trace and textured face
path now feed the native preview using the signed selector, descriptor table,
signed U/256 and V/64 coordinates, nearest indexed reads, and the recovered
32-level palette ramp. Pixel channel quantization and mask packing follow the
observed 640x480x16 Wine RGB565 masks. Other display formats, the native light
transform, and exact quad span rounding remain unverified.

The embedded-mesh and projected-object trace did not reveal a native
mesh-to-wheel binding. The four positions from `FUN_00408230` are updated by
`FUN_0040b460` and feed rolling samples plus the clipped screen-space
line/pattern recorder; they do not reach the projected 3D draw as wheel
instances. Added a separate viewer-only low-poly cylinder at those contact
positions, using inferred dimensions and material. The V toggle controls the
overlay, and wireframe, atlas, grayscale-index, and raw-palette diagnostics
remain available. The schema-5 matrix reports this stage as `inferred` for all
104 resources, with four candidate instances each; it does not claim native
wheel assembly.

Regenerated all 104 textured views after the renderer change and refreshed the
contact catalog plus four qualitative original-picker comparisons (Micro,
Kleinwagen, Meloreas, and Hengst). The first two IDs follow catalog lookup;
the latter row and variant candidates remain inferred from picker navigation
and visual resemblance. Cameras and scales do not match, so the matrix keeps
reference comparison `not_compared`.

Validation: dev CTest passed 18/18, including a native-renderer smoke check
that candidate cylinder sides remain visible with back-face culling enabled;
core CTest passed 16/16. The resource verifier confirmed the pinned EXE and
DAT SHA-256 values and all 104 records.
The final Xvfb/llvmpipe batch rendered 104/104 visible with 0 failures; geometry,
texture decode, RGB565 conversion, UV addressing, material binding, texture
application, GPU draw, and visible geometry each passed 104/104. Candidate
wheel geometry is inferred 104/104. The public `linux` check is skipped by
`main`'s Draft policy. The protected workflow is main-only, is not present on
`main`, and has no configured self-hosted runner, so there is no remote
protected result. PR #8 remains Draft with NEEDS FOLLOW-UP recommendation.

## MCR-06 continuation: classify reused vehicle offsets

Date: 2026-11-01.

Followed additional complete initialized-memory byte-signature hits for
`+0x7d4`, `+0x7d8`, and `+0x7dc` in the pinned executable.
`FUN_004201b0` calls `FUN_0040aef0` at
`0x4203c9` and `FUN_0040e960` at `0x420bba`; `FUN_00420e80` calls
`FUN_0040b9c0` at `0x420ec3`. These procedures reuse the offsets in conditional
event generation or per-vehicle output records, which is distinct from the
four contact points that feed rolling samples and the screen-space
line/pattern recorder.

At `FUN_0040aef0` VA `0x40b2d5`, the code directly calls `FUN_00443e10` after
forming local coordinates from `+0x7d4/+0x7d8`; the decompiler shows argument
ID `0x16e` and actor position `+0x6f8/+0x700`. `FUN_00443e10` appends a
`0x28`-byte record with that ID and writes `0x5622` (22,050) to field `+0x58`.
On the canonical DAT hash, entry 366 is RIFF/WAVE, mono, 22,050 Hz, 8-bit PCM,
12,384 frames. The matching entry number and sample rate strongly suggest a
positional sound-event path; the final queue consumer and exact ID-to-DAT
binding remain unverified. This is a false lead for native wheel geometry and
does not change the viewer candidate stage from `inferred`.

Evidence is added to the MCR-06 appearance note and DAT catalog note. The
104-row matrix and its visual attachments are unchanged. Native wheel identity
and placement, matched-camera parity, non-RGB565 DirectDraw results, exact quad
rasterization, and the protected main-only CI environment remain open.

The documented headless isolation smoke gate passed before any further game
capture was considered:
`bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'`.
It verified the read-only mounted media and the pinned ISO, EXE, DAT, and
launcher hashes in ignored run
`analysis/raw/runtime-traces/mcr03/followup/20261101T203233Z-798553`; it did
not launch the game.

The latest supplemental Ghidra export contains 12 records from the fresh
`Wheel %d` lookup; earlier MCR-06 function observations remain cited by
Evidence ID in the appearance note.

## MCR-06 continuation: picker-thumbnail variant candidates and camera boundary

Date: 2026-11-01.

Reviewed crops of the car thumbnail inside four hash-verified isolated picker
captures against all 13 viewer variants for model rows 0, 1, 6, and 7. The
yellow racing livery visible in each screenshot most closely resembles
variant 8 for the corresponding row: DAT 274, 287, 326, and 339. This is a
visual candidate only; no selected DAT ID or variant was read from process
memory. The `Micro`/`Kleinwagen` names map to rows 0/1 through the MCR-04 text
lookup; `Meloreas`/`Hengst` remain row-6/7 inferences from six/seven picker
steps. The cropped comparison sheet uses each preview thumbnail and the
corresponding viewer render; it does not match the view transforms or raster
output.

Revisited the picker-camera trail in the pinned executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_0041ac40` (RVA `0x1ac40`) dispatches state groups 1/5/6, 3, and 7/8/9 to
`FUN_00421f10`, `FUN_00422290`, and `FUN_004229f0`; all three call
`FUN_0041ed10` (RVA `0x1ed10`). That function chooses full/split scene view
rectangles from the active view count and passes fixed configuration values to
`FUN_004234f0` (RVA `0x234f0`), which copies 13 dwords, applies -45°/-70° matrix
rotations, and scales by 281.6. This is the shared scene-view setup; the
evidence does not connect it to the inset car thumbnail. Picker camera,
lighting, and vehicle orientation therefore remain unverified. The current
Ghidra Evidence IDs and the full hash-bound bundle are recorded in
`analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md` and ignored bundle
`analysis/raw/mcr06-research-evidence-followup-20261101-v3.json` (210 records,
zero unknowns).

The updated comparison sheet is generated by
`analysis/scripts/render_mcr06_pr_evidence.py` and stored locally under
ignored `analysis/raw/mcr06-pr-evidence/`. The 104-resource schema-5 matrix
remains v7: its renderer stages pass 104/104, wheel assembly remains inferred,
and all reference comparisons remain `not_compared`. The fetched `main`
workflow intentionally skips public CI for Draft pull requests; the protected
canonical workflow still has no configured self-hosted runner and has not
produced a remote result. Keep PR #8 Draft with NEEDS FOLLOW-UP recommendation.

## MCR-06 continuation: trace the inset picker renderer

Date: 2026-11-01.

Continued the MCR-06 Draft review work and corrected the remaining picker
mapping uncertainty. In the pinned EXE hash recorded above, the selector body
at VA `0x401ea0` (RVA `0x1ea0`) increments/decrements `this + 0x1820`, wraps
over rows 0–7, and refreshes the model label through `FUN_00402590`. That
updater resolves text ID `row + 0xb0`; the table at VA `0x469bd8` maps `0xb6`
to `Meloreas` and `0xb7` to `Hengst`. Together with the six and seven logged
right-arrow actions, this derives the two captured rows as 6 and 7. The
variant-8 DAT IDs remain visual candidates because no live selection-memory
read was made.

The setup body at VA `0x401bc0` (RVA `0x1bc0`) creates eight preview objects,
sets the initial angle to 90°, and passes a picker-specific parameter block to
`FUN_00413450`: projection type 2, `-0.7853982`, `-1.2217305`, 25, 0, and 0.7,
plus rectangle/renderer values. The draw body at VA `0x402190` (RVA `0x2190`)
selects the object for `this + 0x1820`, rotates by the angle modulo 360 using
the `0.017453292` radians-per-degree constant at `0x45c340`, and calls
`FUN_00413700` then `FUN_004137a0`. It composes the result through the
picker's DirectDraw context and calls the existing Unlock wrapper
`FUN_00441680`. Raw bytes are preserved in
`analysis/raw/mcr06-research-evidence-followup-20261101-v6.json` (330 records,
zero unknowns); the bundle also includes the matrix rotation/multiplication
helpers. Manual disassembly ranges and Ghidra Evidence IDs are listed in the
MCR-06 appearance note. This connects picker selection to the projected-face
consumer while leaving the face-span/locked-surface alias unproven.

Refreshed the qualitative comparison sheet to distinguish derived model rows
from visual variant candidates. The 104-row pipeline report remains v7, with
the same renderer-stage passes, wheel candidates `inferred`, and all reference
comparisons `not_compared`. Fetched `origin/main` is
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`; its CI condition skips public CI
for Draft PRs, and PR #8's `linux` check is confirmed skipped. The repository
reports zero self-hosted runners; the manually dispatched protected workflow
exists only on the feature branch and has no remote result. Keep PR #8 Draft
with NEEDS FOLLOW-UP recommendation.

## MCR-06 continuation: trace the picker variant argument source

Date: 2026-11-01.

On the pinned EXE SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
manual disassembly at VA `0x401d44`–`0x401d64` (RVA `0x1d44`–`0x1d64`)
shows the preview setup reading an index from `this + 0x16cc` and a pointer
from `this + 0x16c8`, then loading a 32-bit value at
`pointer + 108 * index + 0x10`. It pushes that value with row `ebx` and calls
`FUN_0044ee10`; the helper's observed parameter order makes the loaded value
the variant argument. This narrows the live-read target but does not reveal
the captured value or the structure's higher-level meaning. The byte range is
preserved in hash-bound Ghidra memory Evidence
`ev_d8f2e55a65eb79f3f4e2f39bcb06fb95924f3b5c2963856925fb07a34e058f0a`; the
mapper evidence is `ev_42595f8b4e83779a493d884add243dce604d31df0f16c1c1ad33af250ceb0cc4`.

Refreshed PR #8 status against `origin/main` at
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`: its public `linux` check is
`SKIPPED` as expected for a Draft PR. GitHub reports zero self-hosted runners,
so there is still no protected canonical-asset result. The v7 104-resource
matrix and attached visual evidence remain current; all reference comparisons
stay `not_compared`. Keep PR #8 Draft with NEEDS FOLLOW-UP recommendation.

## MCR-06 continuation: conditional profile variant fallback

Date: 2026-11-01.

On the canonical EXE SHA-256 above, `FUN_00419000` (RVA `0x19000`) prepares an
eight-row table with `0x6c`-byte records and passes it to `FUN_0042e2b0` (RVA
`0x2e2b0`). For each row whose model ID is not `-1`, the latter copies the
model descriptor through `FUN_004401b0` (RVA `0x401b0`). If the copied byte at
`+0x81` is `-1`, it stores variant `8` at row `+0x10`; otherwise it uses that
byte. Evidence IDs are `ev_65c741ed591dea138904e7ba4358e6b764ef44d5a810c56cfc16552a61c4d46c`,
`ev_69ffa4cefa34d0d4d270f453fb22b22d8e1475adf9de821dac876b91a2be9b9a`, and
`ev_896d7e7d211428b185457186bd795a8fd2bcd9bf538fc558eee6f9f78bec8cb1`.
The 72-record, zero-unknown Ghidra export is preserved at
`analysis/raw/evidence-bundles/mcr06/mcr06-appearance-followup-20261101-v7.json`.
The picker path loads a pointer through `FUN_004481f0`, then
`FUN_004017b0` stores it at `this + 0x16c8`; those observations do not prove
that it is pointer-identical to the table passed by `FUN_00419000`. The live
picker value therefore remains unverified.

The refreshed v11 comparison sheet places each original picker thumbnail next
to variants 0 and 8 for rows 0, 1, 6, and 7. Variant 8 remains the strongest
visual livery candidate in these qualitative, unmatched-camera views. The v7
104-resource pipeline report is unchanged: renderer stages pass 104/104,
viewer-only wheel assembly is `inferred` 104/104, and comparison stays
`not_compared` 104/104. PR #8 remains Draft; fetched `main` intentionally
skips Draft checks, and the protected workflow still has no self-hosted
runner result.

## feat(mcr-06): resolve picker supersampling into DirectDraw

Date: 2026-11-02.

On the pinned Asphalt Duell executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the
picker setup selects renderer mode 2 and loads its intermediate buffer from
picker `this + 0x1844`. `FUN_00413450` stores that mode at preview `+0x174` and
the buffer at `+0x14c`; the projected-face scanline writer stores 16-bit
samples there. In the picker callback, `FUN_00441470` returns the DirectDraw
lock pointer and half-pitch, the callback stores a selected target address at
preview `+0` and pitch at `+0x14`, then calls `FUN_004137a0` on that same
preview object. Mode 2 doubles projected coordinates. `FUN_00414d00` resolves
its 2x2 source groups into the locked target using the DirectDraw masks,
substituting existing destination pixels for zero samples and leaving all-zero
groups unchanged. This proves a separate supersampled buffer plus resolve for
the picker path; it replaces the earlier open alias question for that path.
Evidence IDs: `ev_8ebbdeff2b4a759a2e943b52179f728bc312e9a9c7e1c85ce88d5c6fb90689e7`,
`ev_0e08458c92f864deb04351b3e9c9a7c62c6dc39b75ebc5d3839ec5ba211b1eeb`,
`ev_43469902f136b381b74d3f0bc772b92a97f3349bf992a17180c18c1fdba27b43`,
`ev_41e6790e25c3d7ece81405a1c68511b861baaa292d201abafa26c69844193f19`,
`ev_c1b6baff2e54b86340903fba1a3a07e0c94968ae90564dcf6ab49bc0a5c995dc`,
`ev_e2fe2ef46fdf4449cfb31446f065a2f2857beb1881e6dcce5bb7497838fdfa51`,
`ev_83cd40be99e39d9a1574d178570ad4b5f816b93f18a5c8cffffa42814c935d73`, and
`ev_5fdc3fa7108670b2ec9ee9d6b1fe5fa243253e726a2d13cac7bdf18125fea2bd`.

Added the platform-independent `resolve_native_2x_rgb16()` helper and
regressions for RGB565 masked averaging, zero-sample underlay composition,
empty spans, invalid dimensions, and target bounds. `cmake --build --preset dev
--parallel 4` succeeded and `ctest --preset dev --output-on-failure` passed
18/18, including the canonical 104-resource matrix test. The tracked v7 row
statuses remain unchanged: viewer pipeline stages pass 104/104, wheel
candidates are `inferred` 104/104, and reference comparisons are
`not_compared` 104/104. The OpenGL viewer does not yet use this helper as its
draw target; main-scene buffer flow, exact face-edge coverage, native wheel
binding, the live variant value, and matched image parity remain unresolved.

## feat(mcr-06): trace main-view DirectDraw pixel path

Date: 2026-11-02.

On the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
the mode-0 projected pixel path is joined conditionally from the per-view
DirectDraw lock to the textured scanline writer. In `FUN_004215c0` (RVA
`0x215c0`), the call at VA `0x4217df` invokes `FUN_00441710`, and `0x421880`
passes its output to `FUN_00423c50`; the frame later unlocks at `0x4218c8` and
flips at `0x42190e`. `FUN_00441710` calls `FUN_004413a0` at `0x44172d` to
obtain the locked surface pointer and half-pitch. In the projected queue,
`FUN_00423c50` binds these at renderer `+0` and `+0x14`, and binds the target
at `+0x14c` when mode `+0x174` is zero. `FUN_004156c0` sets scanline pitch
`+0x28c` from `+0x14` in that mode; `FUN_00413df0` dispatches textured faces
to `FUN_004142e0` at `0x413e24`, whose rows start at
`+0x14c + y * +0x28c * 2`. `FUN_004137a0` calls `FUN_00414d00` only for
nonzero modes. This proves the direct mode-0 composition branch, while the
normal vehicle pass's configured runtime mode remains unobserved. Evidence
includes `ev_14d228ca4e6502b423204254e9ebddbcdd7bb34a503dcb32bcc2cdcba72eb735`,
`ev_45c4fa763784fcf113ac3b40273e7398f50130c7b9d5fa72cdb5cc0f826f7933`,
`ev_33392ed91e2e614df64adabf582341523c72dae950a66c90101d8f92572cb52e`,
`ev_1785941200998ff58f507cdf1c11533c40206099c93472be3072cd1157764dbd`,
`ev_a5d1542ea6379b03fbe0a6afd25b4990e25d13bbc8040e9fcae64c5a8eb2d59c`,
`ev_ab870f64d5a957c8e0b731528bf9b64949a6221713a63a54d568565b9e97d3bf`,
`ev_d1ba01b1ad233fa83443007be7004f6765e6fb366d29e3ffe45245a7a7fc896f`,
`ev_06eaef5b638a9be608c50aa28b3f1bd109995ea9f59e91fe5790f59ad4c4ab10`,
`ev_3e40e28df15466e61bc8a4331153ae95a4e7d64a83db0ee0ce407d12e491aa85`, and
`ev_5d8342d6f841045c9f7601d324e6f1e1ecd3620e24de21a4abf4cf0a4c1ebaf3`.
The post-view composition trace uses
`ev_a9925cbd6dc54ee5a2a26b3121ef8fb6baf30907af7e1e5f46538ee52664eb31` and
`ev_8d7f1d447a158dee205df7840603beadd641bfee57598940a63b52557b29f208`.

Wheel follow-up on the same target shows `FUN_00410460` initializes active
component records with PRNG-selected positions/motion, `FUN_004103a0` advances
and retires them, and `FUN_004106e0` sends active records through the type-0
scene queue. This is consistent with a temporary component/debris path; it
does not bind the repeated procedural cylinder to normal wheel positions.
Native wheel identity and assembly remain unverified. Evidence IDs are
`ev_f273e97a271de31f9aa185cb1e7324c5ba7318fc6914928af503d98ef2957fe5`,
`ev_4c90dcad11ea90cc25d5c732eb995f129fcaf4a8e6858c2a55898f1a4da29461`, and
`ev_f4181d2cfca032116e08556c5ab99e3f72bd542a2ca4efc91617a1582635f74d`.
The updated hash-bound REA export is
`analysis/raw/evidence-bundles/mcr06/mcr06-main-view-directdraw-20261102-v3.json`
(117 records, zero unknowns).

`cmake --build --preset dev --parallel 4` succeeded with no work remaining;
`ctest --preset dev --output-on-failure` passed 18/18, including the canonical
104-resource validation. A fresh headless llvmpipe `--validate-all` plus
`--capture-all` run recorded 104 visible and 0 failed in the schema-5 v8
report. All stage statuses and all 104 PPM captures are byte-identical to v7;
the tracked matrix now points to v8 and retains the same pass/inferred/not-
compared results. Existing PR visual attachments remain current and were
reused without duplicate upload. `origin/main` is
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`; PR #8 stays Draft, its public
`linux` check is expected `SKIPPED`, and GitHub reports zero self-hosted
runners for the protected workflow. The recommendation remains NEEDS
FOLLOW-UP; no matched parity or protected remote result is claimed.

## feat(mcr-06): trace view-mode configuration and vehicle components

Date: 2026-11-02.

On the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, traced
the configured renderer mode beyond the conditional mode-0 pixel path.
`FUN_00423490` (RVA `0x23490`) initializes renderer `+0x40c` to zero.
`FUN_0041ed10` (RVA `0x1ed10`) reads a two-word configuration returned by
`FUN_0044ed20` and copies its first word to the embedded renderer's `+0x40c`.
If game state `+0x16d8` is 1 while that first word is zero, it selects mode 1.
`FUN_004237c0` copies this shared value to each render object's `+0x174`, while
its separate nonzero flag writes 2 to object `+0x18`. The word at VA `0x46f1f8`
is zero in the pinned file image; this is static initialization evidence, not
a live value. The normal vehicle frame's state and option value remain
unobserved, so the direct mode-0 path stays conditional. `FUN_00424500` sets
viewport-related fields but not `+0x40c`.

The vehicle instance path calls `FUN_004102a0` from `FUN_0041fce0`; that
builder creates per-model components through `FUN_00424900` and `FUN_00424a70`,
which allocate render objects with the separate flag set to zero. This joins
normal vehicle components to the shared projected renderer, but it does not
join the procedural cylinder to the four contact points or a wheel draw slot.
The component evidence remains an investigation result, not a tire identity.
The two ignored hash-bound exports are
`analysis/raw/evidence-bundles/mcr06/mcr06-view-mode-source-20261102-v2.json`
(15 records, zero unknowns) and
`analysis/raw/evidence-bundles/mcr06/mcr06-vehicle-mode-components-20261102-v1.json`
(17 records, zero unknowns). Key Evidence IDs include
`ev_412eb536c64ca1cbbf765fe1361db26351dbe153ade14ebfe65282aa099500ac`,
`ev_2e9ab0c9c9eaaaf62070a14fae662323cae41312a3022c44c9381ba75e2bc976`,
`ev_4ed5ac659c9b830a23fbe12e9a5fdf94e9788be568f49c05249814a266d53a17`,
`ev_28e4f3746900fe0a648ca53d4830f4f2fd7081429b83e40908ac911f2a7c4610`,
`ev_5be8a2f3b33d2ab6bf212337db3077525f9f54c6674eb9274de3b183799c1044`,
`ev_93eaa25ed44672dd270e7b6a26b80a66e7277c754d733e7cec92d30e1cf2748a`, and
`ev_d84d845b543a9c8e838cde986bf4b869ffb40cfaef5052d0be6ed1cc58994dd1`.

The schema-5 v8 pipeline report remains 104/104 pass for geometry, decode,
pixel conversion, UV addressing, material binding, texture application, GPU
draw, and visibility; viewer-only wheel candidates remain `inferred` and all
reference comparisons remain `not_compared`. The v8 captures match v7 byte for
byte, so PR #8's existing visual attachments remain current. Fetched `main`
contains the Draft-PR skip condition; PR #8 is open and Draft with its public
`linux` check `SKIPPED` as expected. GitHub still reports zero self-hosted
runners, so no protected canonical-asset result is available. Keep the PR Draft
with NEEDS FOLLOW-UP while wheel binding, runtime mode/variant, matched visual
parity, exact quad spans, other pixel formats, and protected CI remain open.

Validation in this continuation: `git diff --check` passed;
`cmake --build --preset dev --parallel 4` reported no work; dev CTest passed
18/18 including the canonical 104-resource appearance test. The graphics-free
core preset configured and built successfully, then passed 16/16 tests.

## feat(mcr-06): pin component queue call references

Fresh Ghidra queries against `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
confirmed the selected object ID handoff at `FUN_0041fce0` (RVA `0x1fce0`),
then the strided component submission in `FUN_00421170` (RVA `0x21170`) to
`FUN_00424540` (RVA `0x24540`). Direct call references are VAs `0x4211c1`,
`0x4211ee`, and `0x42121b`. The target resolves the ID through renderer table
`+0x1aa6c` and queues the corresponding handle with each transform pointer.
This narrows the native submission path but does not identify the selected
handle as the procedural cylinder or a wheel mesh, nor prove the transform
records match the four contact points. The 16-record export is ignored at
`analysis/raw/evidence-bundles/mcr06/mcr06-wheel-queue-followup-20261102-v1.json`;
the Evidence IDs and remaining binding question are recorded in the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

A one-off `winedbg --gdb` probe tried to read the picker table at the
instruction that loads its variant. The official runner's headless Xvfb smoke,
read-only ISO check, and canonical hashes passed, but WineDbg then reported
`Unknown exception code 0x000006ba` and aborted before any click found a game
window. Run artifacts are ignored under
`analysis/raw/runtime-traces/mcr03/followup/20261101T235635Z-851746/`.
This is a debugger-launch failure, not evidence of game behavior; no runtime
variant or normal-view mode value was captured, so both review gates remain
open.

## feat(mcr-06): trace per-face component groups

2026-11-01. Fresh REA/Ghidra observations are bound to AsphaltDuell.exe SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
loader `FUN_00417ae0` (RVA `0x17ae0`) copies one post-texture byte per face to
object `+0x4c` (`ev_0d9a1dca6966816f1c920a5245af1e1c35f2ac0bca48712c4b71197608ef8ea5`).
`FUN_00416820` selects matching faces and `FUN_00424a70` builds subsets for
values 1–9 (`ev_c14c06c24b7585de3ef785c5fa8624781d127ff43346fb849f9757947e10edf5`,
`ev_f6d811843d5827feb0c7e8686c0d9f184e806c5f0f4ca3708a0fe6e5ce1b4388`). The
active component path queues type-0 objects to the projected-face renderer;
these bytes are distinct from the texture selector at face `+28`. The exact
part names and any relationship to normal wheel placements remain unknown. The
50-record local REA bundle is ignored at
`analysis/raw/evidence-bundles/mcr06-component-group-trace-20261102-v1.json`.

The portable mesh view now exposes the byte only for mode-1 payloads whose
remainder is exactly one byte per face, and `VehicleFace` retains it separately
from the texture selector. The validation report is schema 6 and records
per-resource component-group metadata/counts. The independent verifier checks
all 104 mapped resources, identical group assignments across each 13-variant
family, group values in the observed 0–9 range, and shared-vertex connectivity
of each nonzero group. Canonical values are 0–4; the group names are not
inferred from their geometry.

The v9 Xvfb/llvmpipe batch rendered 104/104 resources with 104 visible and zero
failures. Geometry, texture decode, pixel conversion, UV addressing, material
binding, texture application, component-group metadata, GPU draw, and visible
geometry each pass 104/104. Four viewer-only wheel candidates remain
`inferred`; reference comparison remains `not_compared`. All 104 v9 PPM files
are byte-identical to v8. The v12 comparison sheet regenerated from v9 is also
byte-identical to the existing v11 attachment, so existing PR visual
attachments remain current and were not uploaded again.

The core CTest suite passed 16/16 and the dev suite passed 18/18, including the
canonical 104-resource check. `run_mcr03-wine.sh --smoke-only` passed for the
read-only pinned ISO; prior isolated picker captures still provide only
qualitative, unmatched views. Fetched `main` is
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`; PR #8 remains Draft and its public
`linux` check is skipped by the Draft condition. The protected workflow is not
available from `main`, and GitHub reports zero self-hosted runners, so no
remote protected result exists. Keep the recommendation NEEDS FOLLOW-UP and the
PR Draft while native wheel identity/placement, runtime variant and mode,
matched projection/light/raster comparison, and protected validation remain
open.

Reproduction:

```sh
cmake --preset core
cmake --build --preset core --parallel 4
ctest --preset core --output-on-failure
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure
python3 analysis/scripts/verify_vehicle_resources.py \
  original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix-textured-v9.json \
  --capture-all analysis/raw/mcr06-native-all-variants-v9
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v9.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v9 \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v8 \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md
```

## feat(mcr-06): capture all picker rows and compare representative variants

The isolated runner's display smoke test and canonical ISO/EXE/DAT hash checks
passed before each launch. New isolated runs
`20261102T003907Z-861883`, `20261102T004930Z-864490`,
`20261102T005122Z-865525`, and `20261102T005311Z-866381` reached rows 2–5
after two, three, four, and five right-arrow events from `Micro`. Their visible
labels are `Straßenkreuzer`, `Kleinlaster`, `Transporter`, and `Multi`. The
bounded processes ended with the runner's timeout status after each screenshot;
this is not evidence of normal game exits or live selection-memory reads.
Input logs, screenshots, and post-run hash checks remain ignored in the
per-run directories.

The initialized eight-entry string table at `0x469bd8` (Evidence
`ev_68485a5d7739183a713c7784ceeb9a3bb7e956803891b6fcb0b96bb23d6ee112`) maps
text IDs `0xb0`–`0xb7` to all eight screenshot labels. Rows 2–5's labels agree
with the row derived from each logged arrow count. This links all original
picker rows to the DAT model rows without reading the live selector or chosen
variant.

The all-variant comparison at
`analysis/raw/mcr06-variants-rows2-5-review-v1.png` places each row-2-through-5
picker capture beside all 13 viewer variants. The v14 comparison sheet at
`analysis/raw/mcr06-pr-evidence/vehicle-variant-review-v14.png` covers all
eight original picker labels beside variants 0 and 8. Variant 8 is the closest
qualitative livery candidate across these captures; neither sheet establishes
a selected DAT ID or matched camera/raster parity.

The resource verifier now checks and reports six-coordinate bounds for every
component group, and verifies that the bounds remain stable across each row's
13 variants. Those bounds do not label the groups or establish a wheel mesh;
the native procedural type-3 mesh's local proportions and consumer chain remain
unbound to the four viewer candidate placements. Findings and hash-bound
Ghidra evidence IDs are recorded in the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

Validation for this follow-up: core CTest passed 16/16 and dev CTest passed
18/18, including the all-104 appearance pipeline. The independent verifier
confirmed both pinned hashes and all 104 DAT payloads. Python syntax checks,
all comparison-sheet generation commands, and `git diff --check` passed. The
tracked stage matrix was regenerated from the v9 report and now uses all eight
localized labels from the pinned string table; its 104 resource-stage results
are unchanged. All 104 v9 PPMs match v8 byte for byte. No
reference-comparison status changed.

## fix(mcr-06): implement one-axis DirectDraw resolve

2026-11-02. Fresh Ghidra pseudocode for pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` identifies
the renderer-mode-1 branch of `FUN_00414d00` (RVA `0x14d00`, Evidence
`ev_ad7311e1c7c92c0d20112a0512fc92966fc6bb8f0a531c5b11fc759643501eea`). It
reads one packed 32-bit word per target pixel; its low and high halfwords are
averaged under the observed RGB masks, zero samples reuse the destination
underlay, and a zero word leaves the destination untouched. Ghidra's
`param_1[0x5d]` is the dword field at object `+0x174`, which selects mode 1's
one-axis branch; the picker configures mode 2 and uses the 2×2 branch. The
portable core helper mirrors the one-axis packed-word width and the regression
vectors cover mixed-channel averaging (`0x7be0`), underlay averaging
(`0x780f`), empty coverage, and bounds. The helpers remain independent of the
OpenGL draw path. The normal view's live mode, other DirectDraw pixel formats,
quad edge coverage, wheel binding, and matched appearance parity remain open.

`cmake --preset dev`, `cmake --build --preset dev --parallel 4`, and
`ctest --preset dev --output-on-failure` passed (18/18); the corresponding core
preset build and CTest passed (16/16), including the canonical 104-resource
appearance validation. Fetched `main` includes the Draft-PR skip condition;
the PR's public `linux` check is therefore skipped as configured. This is not
remote validation. The protected workflow still has no available self-hosted
runner, so its remote result remains unavailable.

## docs(mcr-06): refresh embedded mesh caller evidence

2026-11-02. A fresh read of the canonical executable confirms that
`FUN_00424900` (RVA `0x24900`) allocates the procedural type-3 mesh through
`FUN_00416930` (RVA `0x16930`). `FUN_00424a70` copies six base handles using
multiplicities `[1, 1, 1, 2, 3, 3]`, so the sixth generated handle is present
three times in its per-model component list. `FUN_004102a0` stores these IDs
and selector-extracted subsets in the separate component table. The complete
resolved-caller query for `FUN_00416930` lists only `FUN_00424900`, while
explicitly leaving computed or indirect references outside its coverage. A
fresh `FUN_00421170` read still shows the separately queued object ID and
`+0x7cd4` transform records; no evidence joins those records to the generated
handle or four contact points. Evidence IDs and the ignored nine-record export
are recorded in the [MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).
The new hash-bound export is
`analysis/raw/evidence-bundles/mcr06/mcr06-wheel-assembly-20261102-v1.json`.
This recheck narrows the component constructor path but does not establish a
wheel identity or placement, so the vehicle wheel assembly remains unverified.

## feat(mcr-06): render traced mode-1 wheel assembly

2026-11-02. Bound the reconstruction to the canonical `AsphaltDuell.exe`
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and `datfile.dat` SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
mode-1 loader evidence now establishes its generated wheel geometry, separate
from the unbound type-3 component handle and queued object path. The traced
loader generates four groups of 16 vertices; its face constructor emits 13
faces per group. `FUN_00413a60` reads each group marker and calls
`FUN_00416470` to apply the static axle, track, radius, and lateral reflection.
Pinned pseudocode, RVAs, instruction constants, and evidence IDs are documented
in [the MCR-06 evidence note](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
and the ignored hash-bound bundle
`analysis/raw/evidence-bundles/mcr06/mcr06-native-wheels-20261102-v1.json`.

The viewer now constructs those 64 vertices and 52 faces and keeps the existing
wireframe, atlas, grayscale-index, and raw-palette diagnostics. The embedded
cap descriptor is still executable-owned, so its pixels are not copied; a dark
fallback represents its material. Dynamic steering/spin remains unverified.
The texture path retains the signed selector, face UVs, indexed nearest
sampling, observed RGB565 mask conversion, and 32-level palette ramp. The
OpenGL view does not claim to reproduce the DirectDraw resolver or native quad
edge coverage.

The schema-7 canonical batch rendered all 104 model/variant combinations with
zero failures. Each row passes geometry, texture decode, pixel conversion, UV
addressing, material binding, texture application, component-group metadata,
generated wheel geometry, GPU draw, and visible geometry. Wheel cap material
is `unverified`; every reference comparison remains `not_compared`. The v11
contact sheet and representative original-picker comparisons are regenerated
and attached to PR #8 using `gh pr edit --attach`. Captures remain under
ignored `analysis/raw/`; the tracked 104-row summary is
[the stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md).

Validation on the final local source: `cmake --build --preset dev --parallel
4` and `ctest --preset dev --output-on-failure` passed (18/18, including the
canonical 104-resource test); the core preset build and CTest passed (16/16).
Python syntax checks and `git diff --check` passed. The isolated original
screenshots have unmatched runtime variant, projection, scale, lighting, and
raster behavior, so the visual sheets are qualitative and do not establish
pixel parity. On `main` at
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`, the public workflow condition
skips Draft pull requests; the current `linux` check is expected to be skipped,
not passed. GitHub reports zero self-hosted runners, so no protected canonical
remote result is available. PR #8 remains Draft with recommendation
`NEEDS FOLLOW-UP` until the cap material, dynamic wheel behavior, matched
projection/raster, and protected result are resolved.

## MCR-06 continuation: verify selected DirectDraw surface format

2026-11-02. The default headless runner's isolation smoke passed before the
follow-up, and the pinned read-only ISO/EXE/DAT hashes matched before and
after. In ignored run
`analysis/raw/runtime-traces/mcr03/followup/20261102T015049Z-877194/`,
`wine.log:12427` records `SetDisplayMode(640, 480, 16)`. The primary-surface
creation at lines 12431–12436 reports `DDPF_RGB`, 16 bpp, masks `f800/07e0/001f`.
The returned locked backbuffer descriptor at lines 12687–12695 is 640×480,
pitch 1280, and reports the same format. Wine enumerates 32-bit and 8-bit
modes too, but this run shows the game selecting 16 bpp; the enumerated formats
are not evidence of game use.

The scheduled menu clicks missed the intended car-picker transition. The
captured screen is the main menu, and the bounded process teardown ended with
X11 `BadWindow` and status 1. I use this run only for the DirectDraw mode and
surface descriptor, not as visual or normal-vehicle-pass evidence. The normal
renderer mode at `+0x174`, runtime vehicle selection, and matched image parity
remain open. The observation and limitations are in the
[hash-bound appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

## fix(render): correct picker body scale calibration

2026-11-02. Re-read caller bytes from the hash-pinned Asphalt Duell executable
(SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`).
Evidence `ev_71ad8287b0f73f9f8fc17844bc46b7ab696d410c71bf6b52d0419868ad28c32b`
retains bytes at VA `0x401c28` / RVA `0x1c28`; together with the `FUN_00413700`
and `FUN_00413a60` evidence, it shows the picker passes transform flag 1 and
bypasses the mode-2 flag-0 half-scale path. Group zero therefore retains
`(50,45,25)`, or relative row scale `(2,1.8,1)`, rather than `(1,0.9,1)`.
The corrected evidence bundle is
`analysis/raw/evidence-bundles/mcr06/mcr06-picker-projection-calibration-20261102-v3.json`.

Updated `native_picker_transform_matrix`, its documentation, and regression
expectations. The fresh isolated Xvfb/llvmpipe schema-8 run rendered 104/104
resources visible with zero failures. The dev preset build and CTest passed
18/18; the graphics-free core preset build and CTest passed 16/16. The full
stage matrix now points to v17, with all viewer pipeline stages passing 104/104
and all reference comparisons remaining `not_compared`. Refreshed 104-resource
and four-vehicle v17 sheets, the v19 eight-row and v6 rows-2-through-5
variant sheets, and a v2 color-only ranking were regenerated. Variant 8 ranks
first in all 32 row/metric combinations, but that metric only ranks color and
does not read live selection. The isolated picker crops still have unmatched
projection, lighting, runtime variant, and rasterization, so the comparisons
remain qualitative.

The fetched `main` Draft condition skips the public `linux` check, which is
currently `SKIPPED`; this is policy behavior, not a validation pass. No remote
protected canonical-asset result is available because its workflow is not on
`main` and the repository has no configured environment, branch protection,
or self-hosted runner. PR #8 remains Draft with recommendation NEEDS FOLLOW-UP.

## docs(mcr-06): trace generated wheel group angles

2026-11-02. The pinned `FUN_00416470` transform applies object field `+0x288`
as the negative axis-0 rotation for each marked wheel group, then applies
`+0x284` around axis 2 for groups 1 and 2. Its evidence ID is
`ev_35b3ed976cd8d5d41e123cafd7ce6d5d0eb5afd1debf0a63ab8fb104389cec98`.
`FUN_00413380` (RVA `0x13380`, evidence
`ev_3221e985489b891b7bb4ffc300419ac9171f37f93290187d1cd1f3d8be4929cb`)
initializes both fields to zero. In the normal projected scene-list path,
`FUN_00423c50` (RVA `0x23c50`, evidence
`ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a`)
sets them from queue bytes `+0x1e` and `+0x1f`, each scaled by
`0.024543691` radians. This identifies the angle inputs without establishing
their runtime values or semantics in a live vehicle frame.

The picker setup's `FUN_00413450` evidence
`ev_4a96e859a6091c3d7394fecec919fbc0a73cec0e52711c33ab46fb1329144096`
shows the zeroing initializer followed by the picker callback, whose traced
projection calls do not perform the normal scene-list update. This supports
zero-angle generated wheels for the picker review path by static call-path
inference; no live object memory was captured. Runtime steering/spin values and
wheel-motion parity remain open. The appearance evidence report also updates
its wheel-cap summary to reflect the later hash-checked material binding.

## analysis(mcr-06): recover projected scanline edge arithmetic

2026-11-02. A fresh pseudocode and instruction read of `FUN_004142e0` (VA
`0x4142e0`, RVA `0x142e0`) is bound to the canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Pseudocode Evidence is
`ev_4c6c23f3926bf5194490629c6b1ae87b5f4bd47e433c81a5142dad0564aa24d7`; the
instruction Evidence is
`ev_36db83f834eac8ecadabecc345778a2b87c7693116a694e82b55b66608bde9bb`.
The two-record, zero-unknown export is retained locally at
`analysis/raw/evidence-bundles/mcr06/mcr06-projected-face-scanline-20261102-v1.json`.

The function walks each non-horizontal polygon edge using signed projected y
at vertex `+0x18`, 16.16 x at vertex `+0x0c`, and the signed U/V pairs at face
`+0x14/+0x16`. It orders edge endpoints by minimum y, computes the x/U/V
per-row increments with signed x86 `IDIV`, and advances each edge for
`abs(dy)` rows. This yields a top-inclusive, bottom-exclusive y interval.
Per-row x is converted from 16.16 with arithmetic `SAR 16`; the span is
left-inclusive and right-exclusive. Both edge and span divisions truncate
toward zero: edge divisions occur at `0x41435f`, `0x414384`, `0x4143b0`,
`0x4143d7`, and `0x4143e9`; the 16.16 x shifts are at `0x414699` and
`0x4146a3`; span divisions are at `0x4146cb` and `0x4146df`. The function
clips y and x to its renderer bounds, advances U/V when clipping a negative
left x, then writes one palette-ramp word per indexed sample. VA
`0x4147d7`–`0x414819` contains the descriptor-mask address, texture lookup,
and direct palette-word write.

This closes the static edge/span arithmetic trace. The viewer still delegates
pixel coverage and interpolation to OpenGL triangles, so no native-equivalent
raster path or matched native-frame comparison is claimed. Applying the traced
integer walk, validating it with regression vectors, and comparing output
against a captured matching scene remain open.

## feat(mcr-06): integrate projected scanline preview and trace row-run producer

2026-11-02. Implemented a graphics-free projected-polygon walker in
`include/mcr/render/native_scanline.hpp` and
`src/render/native_scanline.cpp`, with regression vectors for signed x86
`IDIV` truncation, 16.16 `SAR`, half-open edge/span coverage, viewport clipping,
negative-left UV advancement, and masked texture indexing. The optional viewer
path (`E` / `--integer-scanline-preview`) uses the current viewer projection,
applies the recovered integer coverage and packed UV stepping, then uploads
the resolved pixels through OpenGL. The original triangle path and wireframe,
atlas, grayscale-index, and raw-palette diagnostics remain available.

Follow-up Ghidra analysis remains bound to the canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_00423c50` (Evidence
`ev_529e3c526dc007de375cec9e937fe3107f59b99a2ab0fc7eee549d9a3c85406f`)
calls `FUN_0044c0c0` (Evidence
`ev_59b343d21f33015036e784c37a1a5cb249c1fa66c32fe5da4890b54f0d3ad0c5`) to
build view row runs from a shared visibility map, then projects vehicle
geometry and calls `FUN_004137a0` (Evidence
`ev_e272f54c5121b82fb4b6b6dd50ce3011e00b70113ab5e17d4e89ab823d08762d`).
That setup stores pointers to the per-row run records and per-row run-word
counts at `this+0x29c/+0x2a0`, plus the group-dependent 4/6 mask at `+0x2a4`,
transforms spans for renderer modes
0/2, and calls `FUN_00413df0` (Evidence
`ev_0c4595a095947ec7163c235d58025d15d230825e801b264a35247111499ba885`).
Textured faces reach `FUN_004142e0`; flat faces reach `FUN_004148e0`. Modes 1
and 2 subsequently resolve the intermediate draw buffer. The live visibility
map and per-run code meanings remain unknown, so the viewer does not synthesize
or claim those masks. The supplemental Ghidra export is
`analysis/raw/evidence-bundles/mcr06/mcr06-scanline-integration-20261102-v1.json`
(10 evidence records, 0 unknowns).

The fresh schema-9 v18 llvmpipe batch rendered all 104 model/variant resources
with 0 failures; the integer scanline stage passes 104/104. The dev preset
passed 18/18 and the graphics-free core preset passed 16/16. The updated
tracked 104-row matrix is `analysis/evidence/MCR-06-STAGE-MATRIX.md`. Fresh
ignored evidence sheets are
`analysis/raw/mcr06-pr-evidence/vehicle-catalog-104-integer-scanline-v18.png`
and `analysis/raw/mcr06-pr-evidence/vehicle-picker-review-integer-scanline-v18.png`.
The eight-row candidate sheet and rows 2–5 all-variant sheet were also
regenerated from v18 as
`vehicle-variant-review-current-picker-scanline-v18.png` and
`mcr06-variants-rows2-5-integer-scanline-v18.png`. The v18 color-only ranking
was rerun to `analysis/raw/mcr06-variant-color-ranking-v4.json`; variant 8
still ranks first for all eight rows under the same four histogram settings.

A new bounded picker capture supplies a current original-game comparison for
Kleinwagen. The headless isolation smoke passed before launch; the read-only
ISO, EXE, DAT, and launcher hashes matched the canonical values. The click
sequence entered single-player time-trial and chose the right-arrow control at
`(530,373)`. Screenshot
`analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png`
shows `Kleinwagen, recht schnell aber miese Reifen`. The display confirms the
visible label, not a live DAT ID or variant. `wine.log` lines 78189–78321
record 640×480, pitch 1280, and RGB565 masks. The capture completed at 50
seconds; the isolated process ended at its 58-second timeout with status 124.
The refreshed eight-row sheet and v4 histogram ranking use this Kleinwagen
capture.
The representative sheet compares four isolated picker crops to viewer
renders, but projection, runtime variant, lighting, and row-run filtering do
not match; all 104 references stay `NOT_COMPARED`.

PR #8 remains Draft with recommendation NEEDS FOLLOW-UP. The `linux` check is
`SKIPPED` by the updated `main` Draft condition, not a pass. GitHub still has
no default-branch protected workflow, branch protection, configured
environment, or self-hosted runner for the canonical-asset gate, so no remote
protected result exists. The attached evidence and PR description must retain
that boundary.

## MCR-06 continuation: rank picker angle candidates (2026-11-02)

Added bounded repeated `--capture-at` actions to the isolated MCR-03 runner and
recorded the five Kleinwagen frames from run `20261102T044346Z-980451`. Swept
37 viewer angles for DAT 279 and DAT 287, then ranked independently normalized
silhouettes. Variant 0 scores higher for four of five frames; variant 8 for
one. The previous hue-histogram ranking favors variant 8. These are
shape/color candidate signals only; they do not identify runtime selection or
establish pixel parity, and the 104 reference statuses remain
`NOT_COMPARED`.

Fresh hash-pinned Ghidra bodies for `FUN_00413450`, `FUN_00413700`,
`FUN_00413a60`, `FUN_004156c0`, `FUN_00416470`, and `FUN_00425200` narrow the
picker projection/group transform/clipping path. Existing main-view face and
DirectDraw consumer traces remain separate. The new projection evidence,
per-frame IoU values, runner reproduction, and ignored contact sheet are in
the [appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
and [validation guide](MCR-06-APPEARANCE-VALIDATION.md).

## feat(mcr-06): port visibility grid row-run expansion

2026-11-02. Added a graphics-free `build_native_visibility_runs()` helper in
`include/mcr/render/native_visibility_runs.hpp` and
`src/render/native_visibility_runs.cpp`. The helper ports the pinned
`FUN_0044c0c0` grid-to-row-run expansion for bounded, already-decoded inputs:
signed 32-pixel tile division, x/y map bounds, full-tile codes, packed
three-byte spans, code-zero gaps, output offsets, and the caller's 128-interval
row capacity. It does not decode the game-world visibility map or apply those
flags in the viewer.

Fresh Ghidra evidence is bound to the canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_0044c0c0` pseudocode Evidence is
`ev_ac3b31668d896e68efc58db8622fefe623402b073791d17323a16636eb9c2d5c`.
The loader `FUN_0041dd00` passes its selected data block to
`FUN_0044c6f0`; `FUN_00421f10` copies its input record's `+0x364` value to
`this+0x414b0` before invoking the loader. The record value at runtime and the
visibility map's flag meanings remain unresolved. The 53-record, zero-unknown
Ghidra export is retained locally at
`analysis/raw/evidence-bundles/mcr06/mcr06-row-run-builder-loader-20261102-v1.json`.

Synthetic regression vectors cover adjacent tile codes, packed runs and clear
gaps, negative tile origins, nonzero offsets, final tile bands, caller-buffer
overflow, and malformed lists. The dev build and CTest passed 18/18, including
the canonical 104-resource rendering validation; the graphics-free core build
and CTest passed 16/16. These 104 viewer pipeline results do not include the
visibility-map masks, and all original-image reference statuses remain
`NOT_COMPARED`. The tracked full stage matrix records that boundary.

## docs(mcr-06): record fresh 104-resource render

2026-11-02. Re-ran the canonical viewer from feature-branch commit `8f56325`
under headless Xvfb and Mesa llvmpipe after adding the bounded row-run helper.
The schema-9 v19 report records 104 visible resources, zero failures, and
104/104 passes for the geometry, texture, pixel, UV, material, wheel, GPU,
visible-geometry, and integer-scanline stages. All 104 v19 PPMs are byte-identical
to the existing v18 captures.

Regenerated `analysis/evidence/MCR-06-STAGE-MATRIX.md` from the v19 report.
Every row remains `NOT_APPLIED` for runtime visibility masks and
`NOT_COMPARED` for original-image parity because the selected map and matched
native view are unresolved. The five existing GitHub-hosted visual attachments
remain byte-accurate; no duplicate media was uploaded.

## MCR-06 continuation: bound the visibility-map state dispatch (2026-11-02)

Fresh Ghidra evidence against canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` shows
`FUN_0041ac40` dispatching to `FUN_00421f10` for state values 1, 5, and 6 at
VA `0x41af0a` (Evidence
`ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`).
`FUN_00421f10` copies the chosen record's `+0x364` value to `this+0x414b0`,
then calls `FUN_0041dd00`; that loader passes its selected data block to
`FUN_0044c6f0` to initialize the object at `+0x44c0`. The state dispatcher
does not expose the selected value or grid contents. The six-record, zero-
unknown export is
`analysis/raw/evidence-bundles/mcr06/mcr06-row-run-dispatch-20261102-v1.json`.

This closes the static dispatch-to-loader link but does not decode or connect
the runtime visibility map. The row-run helper remains tested on synthetic
grids only; the 104-row visibility-mask and original-image statuses stay
`NOT_APPLIED` and `NOT_COMPARED`.

## MCR-06 continuation: isolated GDB attach did not reach picker state (2026-11-02)

After a fresh private Xvfb isolation smoke pass, attached Wine GDB to the
running canonical game at 23 seconds in run
`analysis/raw/runtime-traces/mcr03/followup/20261102T054258Z-992386/`. The
canonical EXE and DAT hashes matched before and after. Breakpoints at VA
`0x401d59` and `0x41ed10` installed, but neither reported a runtime picker
variant or renderer mode. During the attached session Wine logged an unhandled
`c0000005` at `0xffbc11b0`; later X11 clicks found no application window and
the scheduled final capture was not produced. This does not prove the
debugger caused the exception, so the run is excluded from compatibility
results. The probe yielded no runtime state evidence and did not change any
104-resource matrix status. Details are recorded in the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

## docs(mcr-06): verify v19 matrix and review visuals

2026-11-02. Rechecked the schema-9 v19 run: all 104 resources are visible with
zero failures, and every v19 PPM is byte-identical to its same-named v18
capture. Regenerating the tracked matrix from v19 produced no diff. Four review
sheets regenerated from v19 (eight picker labels, rows 2–5 variants, the
104-resource catalog, and four representative vehicles) are byte-identical and
pixel-identical to the existing v18 PNGs. No duplicate media upload was made.

PR #8 remains Draft over base `main` at `33aab3a`; its public `linux` check is
`SKIPPED`. GitHub lists only the public CI workflow on `main`, zero
self-hosted runners, zero environments, and no branch protection. The
protected canonical-asset workflow has no remote result. The exact matrix,
visual, and CI checks are recorded in the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

## MCR-06 continuation: trace the table-backed row-run selector

2026-11-02. Against the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, traced
`FUN_0044ed60` (RVA `0x4ed60`) from `FUN_0041ac40` (RVA `0x1ac40`), called at
VA `0x41addb` (RVA `0x1addb`). It returns a resource ID from a `.data` table
indexed by state fields `+0x3054/+0x3058`; the result becomes the trailer ID at
`+0x364` consumed by `FUN_00421f10` (RVA `0x21f10`), then reaches loader
`FUN_0041dd00` (RVA `0x1dd00`). The 80-entry base table returns IDs 0–39 over
rows 0–7; its adjacent 10-entry alternate table returns IDs 41–50 for row 8
or `param_1 == -1`.
`FUN_00418c10` (RVA `0x18c10`) initializes the pair to `(0,0)`, while
`FUN_00419580` (RVA `0x19580`) advances it in state 1/5 update paths. This
bounds the static source and update pattern, but the pair at a captured frame
and the selected resource's grid contents remain unknown. The 104-row
visibility-mask and reference
statuses remain `NOT_APPLIED` and `NOT_COMPARED`. The hash-bound 13-record
export is `analysis/raw/evidence-bundles/mcr06/mcr06-row-run-selector-table-20261102-v1.json`;
full addresses and Evidence IDs are in the
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

## feat(mcr-06): decode selector-backed visibility grids

2026-11-02. Added a bounded decoder and synthetic regression vectors for the
grid and packed-span subset consumed by the pinned executable. The audit
verified all 50 IDs reachable from FUN_0044ed60 in the canonical DAT: 551,660
cells, 61,109 indirect-span cells and 1,821,529 terminated packed records,
with zero bounds or terminator failures. Static row-code expansion is now
documented; the runtime-selected ID, view mask and connection to vehicle pixel
writes remain open. Added the format spec and metadata-only audit report.

A clean isolated replay without GDB reached the Kleinwagen picker and produced
four scheduled frames. For the 53-second frame, the silhouette score favors
DAT 279 variant 0 (IoU 0.778) while the yellow livery visual favors DAT 287
variant 8; neither resolves runtime selection. The new comparison sheet is
attached to PR #8 through gh pr edit --attach. The PR remains Draft with
NEEDS FOLLOW-UP.

## MCR-06 continuation: pin projected vertices to final textured stores

2026-11-02. Fresh Ghidra pseudocode and assembly against the canonical EXE
SHA-256 extend the face-selector/corner trace through `FUN_00413700`
(`ev_796bf19cd1405eaba423949d9735f6e1f84881613ab434eddb05cc99244b479f`,
`ev_56c36ddf5b9368ee7eefe3b729fcee215b977682e60b2d490d2e5cc4c5b88d0d`) and
`FUN_00413a60` (`ev_91245fdd6828efdb1d703de65bf736fdaf9a56e585099af8eb38652a06e04af8`,
`ev_dfa4bfe408c803c61f48620de79f3e70aa247124a39dd31921930adf38d24bac`). The
projector steps 0x1c-byte vertex records, transforms source XYZ into fixed-
point projected XYZ, normalizes them against rounded projected bounds, and
returns a clipped rectangle. `FUN_004142e0` assembly
`ev_a5bd77d91b8eae4ae56c207ad13634f7670e339b9aa6f683dc5b4cd94f8077d7`
confirms the prepared face's vertex pointers, signed UV words, selector-bound
texture descriptor, row-run mask test, and final 16-bit scanline store. The
scene's locked DirectDraw pointer feeds that writer in mode 0; picker mode 2
uses a separate intermediate buffer and resolve. The normal scene mode,
runtime map/mask, and matched viewport are still unobserved.

Refreshed the schema-9 v19 run across all 104 resources: 104 visible, zero
failures, and all 104 PPMs byte-identical to v18. The full matrix remains
104/104 for texture, pixel conversion, UV, material, generated wheel, GPU, and
integer scanline stages; visibility masks remain `NOT_APPLIED` and original
comparisons remain `NOT_COMPARED`. Dev CTest passed 19/19.

Refreshed Draft PR #8 with the unique no-debug Kleinwagen comparison sheet
using `gh pr edit --attach`. Current GitHub state is Draft over `main` at
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`; its public `linux` result is
`SKIPPED` by the Draft condition. The only workflow on `main` is public CI,
the self-hosted runner count is zero, the environment list is empty, and the
branch-protection endpoint reports no protected branch. No remote protected
canonical-asset result exists; retain `NEEDS FOLLOW-UP`.

## MCR-06 continuation: row-2 candidate and bounded selector probes

2026-11-02. A fresh no-debug private-Xvfb run
`20261102T065320Z-1005075` passed its isolation smoke and pinned EXE/DAT hash
checks, then captured the `Straßenkreuzer` picker at 115 seconds. It remained
in the picker and did not reach gameplay. Compared with the v19 row-2 catalog,
DAT 261 / variant 8 ranks first under all four hue-histogram settings; the
report is `analysis/raw/mcr06-variant-color-ranking-v5-new-row2.json`. This
supports a livery candidate only. The comparison sheet was added to Draft PR
#8 with GitHub CLI attachment support.

Three bounded debugger probes (`20261102T065555Z-1005926`,
`20261102T065748Z-1006683`, and `20261102T065942Z-1007449`) produced no
trustworthy runtime selector values. The first two GDB attempts lost the game
window (the second also reported Wine exception `0x000006ba`); the winedbg
attempt reported no `MCR06_*` values and a black scheduled frame. The evidence
does not establish that debugging caused these outcomes, so they are excluded
from compatibility results. Renderer mode, selected DAT variant, visibility
resource, and view mask remain unknown. All 104 original-image comparisons remain
`NOT_COMPARED`, and visibility masks remain `NOT_APPLIED`.

## MCR-06 continuation: row-2 silhouette candidates

2026-11-02. Added a tracked private-Xvfb viewer sweep helper and captured 37
angles for model row 2, variant 0 / DAT 253 and variant 8 / DAT 261. Both
manifests record the canonical EXE/DAT hashes and selected resource. Scored six
isolated `Straßenkreuzer` picker frames from run `20261102T065320Z-1005075`.
Mean normalized silhouette IoU is 0.7751 for variant 0 and 0.7790 for variant
8; variant 0 scores higher in four frames and variant 8 in two. The 105-second
frame supplies most of the variant-8 mean advantage. Since the thresholded
mask includes rendered livery pixels, the result is inconclusive on runtime
selection. The updated angle sheet is attached to Draft PR #8. Original-image
parity remains `NOT_COMPARED` for all 104 resources.

## docs(mcr-06): trace queued pixel consumer and refresh v21 matrix

2026-11-02. Fresh Ghidra analysis traces the separate `+0x23240` submission
through `FUN_00421170` and `FUN_00424540`, then through `FUN_00423a20` into
`FUN_00423c50`. Its type-1 entries terminate in the clipped indexed-bitmap
pixel path (`FUN_00401050`/`FUN_00401120`); the type-0 vehicle-face route uses
`FUN_00413700`/`FUN_004137a0`. The queue is not evidence for a type-3 cylinder
or wheel binding. Literal displacement searches expose no producer for the
`+0x7cd4` transform pointer, but do not rule out generic or computed writers.
The 59-record local REA bundle is
`analysis/raw/evidence-bundles/mcr06/mcr06-embedded-mesh-consumer-20261102-v1.json`.

The fresh private-Xvfb/llvmpipe v21 run captured all 104 model/variant pairs:
104 visible, zero failures, and every required geometry, texture, conversion,
UV, material, component-group, wheel, GPU, visible-geometry, and integer-scanline
stage passed 104/104.
All 104 PPMs are byte-identical to v18 and v19. Regenerated catalog and picker
comparison sheets also match their v18 counterparts; the six-pose row-2 sheet
matches the v4 image already attached to Draft PR #8. The tracked 104-row matrix
now uses the v21 report. Original-reference comparisons remain
`NOT_COMPARED`; visibility masks remain `NOT_APPLIED`.

## docs(mcr-06): trace type-3 line overlay and refresh validation

2026-11-02. Fresh Ghidra evidence for the pinned EXE
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` traces the
per-view type-3 queue from `FUN_00411e10` through `FUN_00423a20`,
`FUN_00424610`, and `FUN_00423c50`. Kind-3 scene records populate a 40-byte
queue entry with a source record, derived coordinates, color, and flags. The
consumer routes entries through `FUN_00437660` and `FUN_00437750` to the
integer line rasterizer `FUN_004377a0`; `FUN_004379a0` applies row-run coverage
and blends masked 16-bit channels into the destination buffer. The export is
`analysis/raw/evidence-bundles/mcr06/mcr06-type3-line-overlay-20261102-v1.json`.
This resolves a line-overlay consumer, not a textured mesh consumer, and does
not link the records to the detached type-3 cylinder or generated wheels.

The fresh dev build needed no work and CTest passed 19/19, including the
canonical 104-resource appearance validator. The graphics-free core build
reconfigured cleanly and CTest passed 17/17. Regenerating the tracked 104-row
matrix from the v21 report/captures produced no diff; the existing v21 visual
attachments remain current, so no duplicate uploads were made.

PR #8 remains Draft. Its public `linux` check is `SKIPPED` under the updated
Draft policy, which is expected and is not a validation result. GitHub still
reports no protected workflow on `main`, self-hosted runner, environment, or
branch protection; no remote protected canonical-asset result is available.
Runtime renderer mode, selected DAT variant, visibility resource/mask, and
matched original-image comparison remain unresolved.

## MCR-06 continuation: fresh Kleinwagen capture and bounded GDB result

2026-11-02. Private-Xvfb run `20261102T081358Z-1021723` passed its smoke and
canonical EXE/DAT hash checks, remained at the Kleinwagen picker, and recorded
a 640×480×16 RGB565 DirectDraw surface. The fresh thumbnail ranks DAT 287 /
variant 8 first under all four color-histogram settings. The ignored schema-1
report is `analysis/raw/mcr06-variant-color-ranking-v6-runtime-probe.json`; its
sheet compares the captured thumbnail against all 13 v21 variants. This is a
livery candidate only and leaves every full-matrix reference row
`NOT_COMPARED`. The sheet was uploaded with `gh pr edit --attach`; the updated
Draft PR body was reread to verify the GitHub-hosted URL and confirm it contains
no local image path.

A final isolated Wine GDB attach probe (`20261102T082045Z-1024592`) identified
the launched process from its mapped image range matching the pinned EXE's PE
base and size. GDB attached to WPID `0x000000fc` and set a breakpoint at
`FUN_0044ee10` (RVA `0x4ee10`), but the target exited with `0xc0000005` before
the breakpoint; no runtime selector value was captured. The cause is
undetermined. Temporary runner hooks were removed, and no debugger output was
added to compatibility claims.

The full v21 stage matrix was regenerated from its 104-resource report and
captures with no per-resource comparison upgrade; each model still has 13
rows, all viewer pipeline stages pass 104/104, visibility masks remain
`NOT_APPLIED`, and original references remain `NOT_COMPARED`. Draft PR #8
continues to show the public `linux` check as `SKIPPED` under current `main`
policy; this is expected Draft behavior, not a protected validation pass.

## feat(mcr-06): resolve scanline preview through RGB565 compositor

2026-11-02. The optional integer scanline preview now packs RGB8 colors into
the observed RGB565 layout, renders at 2× resolution, applies the traced
mode-2 `FUN_00414d00` resolve, then expands the 16-bit result for OpenGL upload.
Portable pack/unpack regressions cover RGB565 primaries and the native zero
face-color fallback. Wireframe, atlas, grayscale-index, and raw-palette modes
remain available. This uses the compositor in the preview; it does not write
to the locked DirectDraw surface or apply the unobserved runtime row masks.

The fresh schema-9 v22 run rendered 104/104 canonical DAT variants with zero
failures. All viewer pipeline stages pass 104/104; the tracked matrix now uses
v22, whose PPMs differ from v21 after the RGB565 resolve. Original-image
comparisons remain `NOT_COMPARED`, and visibility masks remain `NOT_APPLIED`.
The v22 color-only ranking puts variant 8 first for all eight rows under four
histogram settings. Refreshed 37-angle Kleinwagen and Straßenkreuzer studies
are qualitative; they do not identify the runtime variant or establish pixel
parity. The angle-capture script now waits for each window-title angle update
before sending its next key, and each v22 sweep completed all 37 frames.

The all-104 catalog, four-vehicle review, eight-row comparison, all-variant
rows 2–5 sheet, both angle-review sheets, and fresh Kleinwagen 13-variant
comparison were uploaded with `gh pr edit --attach`. Re-reading PR #8 confirmed
all eight image references are GitHub-hosted attachments, the recommendation
remains `NEEDS FOLLOW-UP`, and the PR remains Draft. On `main` at
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`, the public `linux` check is
`SKIPPED` by the Draft policy. This is expected, not a validation result. The
protected workflow, environment, runner, and branch protection remain
unconfigured, so no protected remote result is available.

## docs(mcr-06): record delayed selector attach outcome

2026-11-02. The no-debug isolated run `20261102T103241Z-1047034` reached the
vehicle picker. A second private-Xvfb run, `20261102T103509Z-1047874`, attached
GDB to the unnamed Wine child after the picker appeared and installed a
hardware breakpoint at `FUN_0044ee10` (RVA `0x4ee10`). The target exited with
`0xc0000005` before the breakpoint fired; no selector was captured. This
correlates the failure with the attach attempt but does not establish cause.
The detailed evidence and limitations are recorded in
`analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md`.

Regenerated the v25 104-resource stage matrix from its hash-bound report and
PPM captures; it produced no tracked diff. All 14 viewer stages pass 104/104,
while all reference comparisons remain `NOT_COMPARED`. Fresh dev CTest passed
19/19, including canonical appearance validation; core CTest passed 17/17.
Draft PR #8 still reports `linux: SKIPPED` under `main`'s Draft policy. No
protected branch, environment, or self-hosted runner is configured, so a
protected remote asset result remains unavailable.

## docs(mcr-06): clarify selector lookup and WOW64 debugger fault

2026-11-02. Fresh Ghidra evidence shows `FUN_0044ee10` (RVA `0x4ee10`) is a
13-entry-per-row lookup invoked by `FUN_00407ce0` during scene-object setup;
the earlier probe did not establish it as the picker input callback. The
lookup result is stored at object `+0xb00`. This narrows the static call chain
but does not reveal the live picker value.

No-breakpoint GDB and immediate-detach controls were run in the isolated Wine
prefix. After the car-cycle input, Wine showed a WOW64 read page fault at
`0xffbc11b0`; the details report no code at that address and only `ntdll`
frames. The immediate-detach control without car cycling showed a different
UI state and no error dialog. The fault is debugger-correlated, its cause is
unknown, and it is not claimed as an original-game behavior. Runtime selector,
offsets, visibility mask, and matched pixel parity remain unverified. Full
evidence and run paths are in
`analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md`.

Regenerated the v25 matrix with its color, angle, and previous-capture inputs;
the tracked 104-row matrix is unchanged. All viewer stages remain 104/104,
and original-image status remains `NOT_COMPARED`. PR #8 stays Draft with
`NEEDS FOLLOW-UP`; its public check is `SKIPPED` by current `main` policy.
Protected remote validation remains unavailable because the workflow is
absent from `main`, with no protected environment, runner, or branch
protection.

## docs(mcr-06): compare four picker vehicle candidates

2026-11-02. Captured v25 native-viewport angle sweeps for DAT variants 0 and 8
of Micro, Meloreas, and Hengst; the matching Kleinwagen sweeps were already
available. Scored each model only against its corresponding isolated original
picker crop, then rendered and inspected one four-row comparison sheet. Mean
best-angle silhouette IoU is 0.7539 / 0.7583 for variants 0 / 8, with two
vehicle rows favoring each candidate. The viewer masks include the large pale
lower polygons visible under three candidates, so the score is qualitative and
does not establish pixel parity or runtime variant selection.

Updated the full schema-9 stage matrix with the four-crop summary while
retaining `NOT_COMPARED` on all 104 original-reference rows and `NOT_APPLIED`
for runtime visibility masks. The angle-review renderer now reads each row's
candidate directory from the report when no shared candidate directory is
supplied, preventing cross-model sweep reuse. `python3 -m py_compile` passed;
the four-row renderer and stage-matrix regeneration completed from the local
pinned report and 104 captures. The matrix reports all 14 viewer fields passing
104/104, with four wheel groups, 64 vertices, and 52 faces per resource. Fresh
`cmake --preset dev`, build, and CTest completed with 19/19 passing, including
canonical appearance validation; the corresponding core commands completed
with 17/17 passing. No C++ source changed in this follow-up.

Uploaded the inspected comparison with `gh pr edit --attach` and re-read PR #8:
all seven image references are GitHub-hosted and no image reference points to a
local path. The PR remains Draft with `NEEDS FOLLOW-UP`. Its `linux` check is
`SKIPPED` as intended by current `main` policy; `main` has no branch protection,
configured environment, or self-hosted runner, so no protected remote result is
available.

## docs(mcr-06): record projected-winding culling diagnostic

2026-11-02. Compared 37-angle, variant-8 viewer sweeps with projected-winding
culling off and on for Micro, Kleinwagen, Meloreas, and Hengst. Mean normalized
silhouette IoU changed from 0.758282 to 0.762902, with culling-on higher for
three rows and lower for Kleinwagen. The visual sheet still shows substantial
surface and projection mismatches; the score is qualitative and does not show
pixel parity.

Static `FUN_00413e40` evidence (pinned EXE RVA `0x13e40`, evidence
`ev_23be734db220aab4a5b3153b3c533abe0895ef3a79caadc00c0985082630b7f1`)
uses a transformed stored-normal dot product and a face high-nibble flag. The
viewer diagnostic tests projected polygon winding, so it is not a native
replacement. Kept default culling off and the 104-resource matrix unchanged.
The evidence note records the exact paths and limitations.

## docs(mcr-06): include culling diagnostic in stage matrix

2026-11-02. Extended the stage-matrix renderer with an optional culling-report
input. It validates four off/on comparisons against each sweep manifest's pinned
EXE/DAT hashes, model row, variant 8, and 37 captures before adding a qualitative
summary. Regenerated the matrix from the schema-9 v25 report, 104 PPMs, existing
color and angle reports, and the culling diagnostic. The only matrix change is
the summary line; all 104 viewer stages remain passing, reference comparisons
remain `NOT_COMPARED`, and visibility masks remain `NOT_APPLIED`.

`python3 -m py_compile analysis/scripts/render_mcr06_stage_matrix.py`, matrix
generation, and `git diff --check` passed. The command is recorded in the
appearance-validation guide.

## analysis(mcr-06): record isolated picker DAT preload reads

2026-11-02. Added opt-in `MCR03_TRACE_FILE_IO=1` to the isolated Wine runner.
The strace output is restricted to the read-only DAT path and uses `-s 0` to
exclude read buffers. In run `20261102T115002Z-1066106`, pre- and post-run
checks matched both repository and mounted EXE/DAT hashes; the private Xvfb
smoke check passed and the run ended at its expected 58-second bound. The
55-second screenshot visibly labels the picker selection `Kleinwagen`.

The complete filtered trace has SHA-256
`1a6544e3632fc5e09fd0c1d399a3ea4c0b1ec574cdde0cf0a6e2ef063e9c5a5c` and
records one DAT open, 1,021 reads totaling 10,024,119 bytes, and 255 seeks.
After the 3,400-byte index table, the resource reads include complete single
reads of variant-8 DAT IDs 274, 287, 261, 300, 313, 352, 326, and 339. The
static resource map associates these with the eight model rows. Because the
resources were read as a batch, this does not reveal which one the selected
car rendered or prove the runtime selection value.

Added a buffer-free trace summarizer, synthetic parser regressions, and a
separate runtime-read table in the generated v25 matrix. The existing 104
viewer pipeline rows remain unchanged; every original-reference cell remains
`NOT_COMPARED`. Dev configure/build/CTest passed 20/20, including canonical
appearance validation; core configure/build/CTest passed 18/18. Python
compilation, shell syntax checks, matrix regeneration, and `git diff --check`
passed. The new evidence and read summary stay out of the tracked tree except
for resource IDs, offsets, read counts, and hashes.

Draft PR #8 remains `NEEDS FOLLOW-UP`. On the latest `main`, the public `linux`
check is `SKIPPED` by Draft policy. The default branch contains only the
asset-free CI workflow; GitHub reports zero self-hosted runners, zero
environments, and no branch protection. Therefore no protected remote result
can be recorded while preserving the current Draft state and infrastructure.

## feat(mcr-06): add diagnostic wheel pose controls

2026-11-02. Added an interactive viewer pose diagnostic for the wheel matrix
order observed in pinned `FUN_00416470` (RVA `0x16470`) and
`FUN_004252c0` (RVA `0x252c0`). U/O step steering and I/K step spin by one
`0.024543691`-radian byte unit. Each pose derives from the traced zero-angle
assembly and updates the textured GPU and integer-scanline wheel geometry;
existing atlas, grayscale, wireframe, culling, and texture modes remain
available. This does not read live queue angle values or reproduce native 8.8
projection for dynamic wheel transforms.

Added regressions for exact zero-pose preservation, the negative X spin angle,
front steering after reflection, and rear wheels remaining unsteered. Extended
the Mesa/Xvfb renderer smoke test to draw a nonzero pose in both GPU and
integer-scanline modes. Updated the viewer guide, MCR-06 evidence, validation
guide, roadmap, matrix generator, and regenerated the tracked zero-angle 104-row
stage matrix. The matrix still records all 104 textured resources passing and
all original-image comparisons as `NOT_COMPARED`.

`cmake --build --preset dev --parallel 2`, `ctest --preset dev
--output-on-failure` (20/20), `cmake --build --preset core --parallel 2`, and
`ctest --preset core --output-on-failure` (18/18) passed. This includes the
canonical-asset 104-resource validation and the nonzero GPU/scanline smoke.
`python3 -m py_compile analysis/scripts/render_mcr06_stage_matrix.py`, matrix
regeneration from the pinned v25 report, and `git diff --check` passed.

PR #8 remains Draft. The `linux` PR check is `SKIPPED` by the updated Draft
policy. GitHub still reports no self-hosted runners, environments, or branch
protection, and the protected asset workflow is not on `main`; no protected
remote result is available. Live angle values, selected DAT-to-render binding,
visibility masks, matched projection/light, and pixel parity remain open.

## analysis(mcr-06): correlate race-entry vehicle and visibility loads

2026-11-02. Ran the established isolated headless sequence through the picker,
track selection, and race start with `MCR03_TRACE_FILE_IO=1`. The private-Xvfb
smoke passed, the read-only ISO plus repository/mounted EXE and DAT hashes
matched, and the 120-second bound cleaned up Wine with the expected status 124.
The buffer-free trace SHA-256 is
`4a4148848deff453918de31040af49d88cc2557970b14f5c6f9e8dffd20ba074`.

The row preload again read variant-8 DAT 287 for Kleinwagen. After the final
track-screen OK click, the same process read the complete 45,651-byte DAT 287
payload again 0.336 seconds later. A complete 3,088,384-byte read of visibility
candidate DAT 0 followed 0.098 seconds later; no other visibility candidate was
read in the run. The 115-second private-Xvfb capture shows the yellow Kleinwagen
at race start. This strongly supports variant 8 being loaded for the active
race car and candidate 0 being loaded for its scene, while the DAT-to-render
pointer, runtime visibility selector pair, row-run application, and group mask
remain unobserved.

Extended `render_mcr06_stage_matrix.py` with `--race-entry-dat-read-report`.
It checks the trace hash, pinned asset hashes, full DAT 287/DAT 0 reads, and the
track/race screenshot hashes before adding a compact race-entry section. The
104-resource matrix still has all required viewer stages `PASS`, its v26 PPMs
remain byte-identical to v25, and original-image/visibility statuses stay
`NOT_COMPARED` / `NOT_APPLIED`. Added reproduction and evidence notes without
changing renderer code. Python compilation, matrix regeneration, and
`git diff --check` passed; no C++ build or test suite was run in this follow-up.

The fresh race-start capture replaces the previous gameplay image in Draft PR
#8 through `gh pr edit --attach`; the hosted image and Draft state were checked.
`linux` remains `SKIPPED` under `main`'s Draft-PR policy. Protected remote
validation remains unavailable because `main` has no protected asset workflow,
matching environment, self-hosted runner, or branch protection.

## analysis(mcr-06): compare course-dependent visibility-resource reads

2026-11-02. Repeated the isolated race-entry sequence with the same Kleinwagen
selection, then advanced the course preview once before confirming. The
private-Xvfb smoke passed, the read-only ISO and repository/mounted asset hashes
matched, and the bounded 120-second run cleaned up Wine with the expected
status 124. Its buffer-free trace SHA-256 is
`2230bc85f0b8da4f180018865690c3f00c8999286b96069ca308aba5af1b8d1a`.

The 101-second track-picker capture shows the desert preview after one
next-arrow input; the 118-second isolated race capture shows the same yellow
Kleinwagen at the start. The process reads DAT 287 twice, each time covering
all 45,651 bytes. Its only visibility-table candidate is DAT 1: all 4,026,544
bytes were read in 41 calls, first-read ordinal 97 at `13:03:01.549201`. The
paired prior run without that course-arrow step reads DAT 287 twice and only
candidate DAT 0 while showing the initial green/hillside course. This supports
course-dependent visibility-resource selection and keeps the selected vehicle
constant. The selector fields, helper application, group mask, and render
pointer remain unobserved.

Extended the stage-matrix renderer to validate both hash-bound summaries, the
matching screenshot hashes, full DAT 287 reads, one complete visibility
candidate per course, and the DAT 0-to-DAT 1 change. Updated the validation
guide, appearance evidence, roadmap, and Draft PR evidence plan. The 104
pipeline rows, reference `NOT_COMPARED` states, visibility `NOT_APPLIED`
states, and v26/v25 byte identity are preserved. `python3 -m py_compile`,
stage-matrix regeneration, and `git diff --check` passed. No C++ code or tests
changed.

Attached the alternate course-picker and race-start screenshots to Draft PR #8
with GitHub CLI `--attach`, then verified both hosted attachment links and the
updated body. The PR remains Draft and its public `linux` check remains
`SKIPPED` under the Draft policy.

## analysis(mcr-06): measure selected-car picker projection

2026-11-02. Correlated isolated run `20261102T161245Z-1109065` with a visible
`Straßenkreuzer` picker selection and race-start frame. Its buffer-free trace
records DAT 287 once and the complete DAT 261 row-2 variant-8 payload twice;
the second DAT 261 read starts 0.113 seconds after final track confirmation.
The same initial course reads candidate DAT 0. This supports vehicle-resource
selection and course-dependent map loading, while the submitted renderer
pointer, selector pair, and row-run mask remain unobserved.

Added `score_mcr06_picker_single_fit.py` for a hash-pinned model/variant
silhouette comparison and bounded local projection fit. On the new picker
capture, scale-preserving IoU is 0.779269 for variant 8 versus 0.293905 for
variant 0; normalized shape IoU is 0.788671 versus 0.790159. For variant 8,
the unit projection scores 0.766535 and a scale-1.005, +5-pixel horizontal
fit scores 0.805068 (+0.038533). The overlay and reports stay under ignored
`analysis/raw/`; the result is a single-image diagnostic, not pixel parity.

Extended the trace summary with per-resource read timestamps/offsets and the
stage-matrix renderer with checks for the selected-car read events, click
timing, screenshot hash, candidate sweep manifests, and fit report. Updated
appearance evidence, validation instructions, and the roadmap. The regenerated
schema-9 matrix still records 104/104 pipeline passes, 104 `NOT_APPLIED`
visibility masks, and 104 `NOT_COMPARED` original-image rows; v26 remains
byte-identical to v25. Python compilation and the DAT trace regression tests
passed (4/4); matrix regeneration, the 104-row status audit, and
`git diff --check` passed. No C++ renderer code changed.

PR #8 remains Draft with recommendation `NEEDS FOLLOW-UP`. The public `linux`
check is intentionally `SKIPPED` by `main`'s Draft policy. The protected
canonical-asset workflow still has no remote protected result.

Added a fourth isolated race-entry comparison, holding `Straßenkreuzer` / DAT
261 constant while advancing the course once. The same process reads DAT 261
twice and DAT 287 once, then fully reads candidate DAT 1; it does not read DAT
0. With the paired Kleinwagen runs and the initial-course Straßenkreuzer run,
this completes a two-vehicle/two-course resource-load comparison. The row-run
consumer and active mask remain unknown. Updated the stage-matrix validation
to require this fourth summary and its desert-preview/race screenshot hashes.

Pushed commit `531df14` to the existing feature branch and updated Draft PR #8
with five new images using GitHub CLI 2.102.1 `--attach`: the selected-car
picker and initial race start, the desert preview and race start, and the
single-image projection-fit overlay. `gh pr view` confirms all five links use
GitHub-hosted user attachments with no local `analysis/raw/` paths, the PR is
still Draft at that head, and its public `linux` check is `SKIPPED` under the
base branch's Draft policy.

## analysis(mcr-06): stabilize timed picker projection comparison

2026-11-02. Repeated the isolated `Straßenkreuzer` picker capture with seven
one-second frames after the first three-frame run lost its backdrop at 87 and
90 seconds. The repeat kept the backdrop visible. Its buffer-free DAT trace
read DAT 261 and DAT 287 completely with zero failures; the visible row label
and DAT 261 support the row-2 variant-8 candidate, but do not reveal the live
renderer pointer. The angle sweep ranks both model-2 variants at 60°, 80°,
100°, 130°, 150°, 170°, and 200°. Since that rate disagrees with the first
run, no fixed native rotation rate is claimed; the missing backdrop remains an
unresolved cross-run presentation/capture discrepancy.

Across these frames, variant 8's mean captured-scale silhouette IoU is 0.800952
versus 0.263826 for variant 0. Normalized shape means are 0.808433 and
0.831808 respectively, so shape alone does not settle the variant. At matched
poses, culling-on improves normalized IoU in six of seven frames (mean
+0.011764) and captured-scale IoU in all seven (mean +0.013180). This supports
culling-on as a closer diagnostic for this one vehicle/variant, not a global
visibility rule. The 104-resource pipeline and matrix remain unchanged at
104/104 viewer stages `PASS`, 104 `NOT_APPLIED` masks, and 104
`NOT_COMPARED` original-image rows. The native angle, submitted DAT pointer,
row-run mask, and textured pixel parity remain open.

Updated the appearance evidence, validation guide, and roadmap with the
repeatable capture command, trace hash, pose/variant scores, culling comparison,
and explicit treatment of the first run's missing backdrop. The isolated
private-Xvfb smoke passed, the pinned EXE/DAT hashes matched, and the bounded
Wine run stopped with its configured status 124 after all captures. Attached
the seven-frame montage to Draft PR #8 using GitHub CLI 2.102.1 `--attach`;
`gh pr view` confirms the hosted attachment URL, Draft state, and expected
`linux: SKIPPED` status under `main`'s Draft policy.

2026-11-02. A bounded race-memory probe now matches all seven live
Straßenkreuzer texture buffers to DAT 261 variant 8 and reads the native
row-record and run-count arrays plus mask `0x6`. The paired initial/desert
traces fully load DAT 0/DAT 1 while rereading DAT 261 twice. At race clocks
8.00s and 7.67s, the renderer reports 122 and 90 runs respectively, with flags
0/1 and no mask-suppressed runs. The 0.33s clock gap and projected-position
differences make this course-correlated evidence, not a causal attribution to
the DAT payload. The DAT-to-view-map pointer remains open; all 104 viewer-stage
results remain unchanged.


2026-11-02. One isolated picker cycle sampled all eight displayed rows and
integer angles, then compared every selected renderer texture buffer with all
13 DAT variants for that model. All eight full sample sets uniquely matched
variant 8; each picker renderer had mask `0x6`, 240 readable row-run records,
all flags zero, and no suppressed preview runs. Runtime-centered silhouette
scores compare variants 0 and 8 for all eight original screenshots. A bounded
variant-8 screen fit improves silhouette IoU in every row, while several
unadjusted poses still slightly favor variant 0. Rows 3–5 now have focused 2°
viewer comparisons. These results close direct picker material-selection
coverage, but not native camera/pixel parity, gameplay map linkage, or a
mask-suppressed race span. The 104-row viewer pipeline is unchanged; the
reference and per-resource viewer-visibility states remain `NOT_COMPARED` and
`NOT_APPLIED` respectively.

## MCR-06 focused stabilization: three-course visibility and review artifacts

2026-11-02. Repeated the two-arrow race entry after an earlier capture at
6.38s sampled during transition with a transient mask `0x7` and 36 invalid row
records. The stable isolated run `20261102T195154Z-1157612` displays the same
selected yellow Straßenkreuzer and samples at 9.52s. It reads all 3,430,440
bytes of course candidate DAT 2 in 35 reads, matches all seven live row-2
texture samples to DAT 261 / variant 8, and reads a valid 36-row table with
121 runs (flags 0:54, 1:67), mask `0x6`, and zero suppressed runs. The
buffer-free trace SHA-256 is
`0064ec6ae1792c044061bbd1be4f04917aa2763839d7e6a4c562a0cc79bf7`; the
race-start screenshot SHA-256 is
`28d98848353656a11361d1074432201e8768eb3a8fff50eedab7ac7bcb22568e`.

Together with the stable initial/desert runs, the observed DAT 0/1/2 row
counts are 122/90/121 at clocks 8.00/7.67/9.52s. Different clocks and
projected positions prevent causal attribution to a course payload. None of
the three flag sets overlaps mask `0x6`; the DAT-to-view-map input remains
unlinked. Regenerated the ignored course-context sheet from the exact three
memory-sampled screenshots (`3ddf13cdbba57beb51daa03e43376bf35e5ddd13bd1ed6a1251de052e7fa9876`).
Updated the stage matrix, evidence note, validation guide, and roadmap; the
104-resource viewer matrix remains 104/104 visible with zero failed rows and
all original-image and per-resource visibility statuses remain
`NOT_COMPARED`/`NOT_APPLIED`.

Generated an all-eight-row original-versus-fit silhouette sheet with the
recorded unit-to-fit IoU for each variant-8 local projection fit. Updated
Draft PR #8 using GitHub CLI 2.102.1 `--attach` for the three-course context,
all-row picker material, rows 3–5 fit, and all-row fit sheets. `gh pr view`
confirms 25 GitHub-hosted media links, no
local image links, and `isDraft=true`; the `linux` check remains `SKIPPED`
under `main`'s Draft-PR policy. Python compilation for the focused probe and
render scripts and `git diff --check` passed. The 104-row matrix audit still
reports all 14 stages passing on 104/104 resources. No test suite was run.

## MCR-06 focused late-clock visibility repeat and review sync

2026-11-02. Added an opt-in `--advance-race-start` timing to the isolated
race-visibility probe. For the two-arrow course only, it confirms the course
two seconds earlier while retaining the 118-second screenshot schedule. This
produced run `20261102T200859Z-1160680` at a HUD race clock of 11.14s. The
read-only mounted and repository EXE/DAT hashes matched the pinned values; the
private-Xvfb smoke passed and the bounded Wine run ended at timeout status 124.

The live row-2 renderer again matches all seven DAT 261 / variant-8 texture
buffers. Its 36 row records are readable and valid, with 121 runs (flags 0:54,
1:67), mask `0x6`, and zero suppressed runs. This repeats the 9.52s DAT 2
sample's table and flag frequencies; the vehicle remains at the start grid.
The trace SHA-256 is
`9e04631205f55c304fa7a6590c1cb4f5fa818d266d644efea88200bc2a9aaa85`; the
race screenshot SHA-256 is
`589934459d9ec73ddb0cfacd945e33c635dc956e88f5c5cce4ad8ee6a9fea89a`.
The sample adds stability evidence but does not link the DAT-to-view-map input
or exercise mask suppression.

Updated the active matrix, appearance evidence, validation guide, and roadmap
to report four stable race samples. The eight-row picker material matches and
bounded silhouette-fit measurements remain the primary selection/projection
evidence: direct live texture bytes match variant 8 for rows 0–7, and fitted
silhouette IoU improves in all eight rows without establishing native camera
or textured-pixel parity. The stage-report audit still finds 104 visible
resources, zero failed rows, and all 14 rendering stages passing for all 104;
viewer course masks remain `NOT_APPLIED` and original-image rows remain
`NOT_COMPARED`.

Updated PR #8's review text without reuploading existing media. `gh pr view`
confirmed Draft status, the `NEEDS FOLLOW-UP` recommendation, four-sample
wording, and 25 GitHub-hosted visual attachments with no local image paths.
The public `linux` check remains `SKIPPED` under the Draft policy. Focused
Python compilation and `git diff --check` passed; no test suite was run.

## MCR-06 post-push protected CI status

2026-11-02. The pushed PR head `52d937ab172738fb47b13429410253d677aa83c9`
has one completed `linux` check run, conclusion `skipped` (Actions run
`41518178195`); this is not a remote validation pass. Current `origin/main`
is `33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`, whose active `CI` workflow
skips the job for Draft pull requests. The protected-asset workflow file is
present on this feature branch but absent from `main`; the repository reports
no configured Actions environments, no self-hosted runners, no branch
protection, and zero rulesets. Therefore no protected-asset result can run or
be required yet. PR #8 remains Draft with recommendation `NEEDS FOLLOW-UP`.

## MCR-06 focused row-0 runtime selection and visibility follow-up

2026-11-02. Added a bounded private-X11 key hold to the isolated runner and
extended the race visibility probe to select a vehicle row and derive texture
counts from that row's DAT variants. The helper's Xvfb smoke observes both
Up key-down and key-up; runner limits reject holds longer than 10 seconds.
Four focused probe tests and 11 headless runner safety tests pass. Three
initial row-selection attempts were excluded after exposing stale row-2-only
scanner assumptions or report metadata; their bounded runners cleaned up. The
final successful run is `20261102T204404Z-1169334`.

Two left-arrow actions moved the picker from its captured default row 2 to
Micro / row 0 before race confirmation. At runner second 118 (HUD 11.50s),
the memory probe uniquely matched all eight live texture buffers to variant 8
for row-0 DAT IDs 266–278. It found 30 valid rows and 45 runs (flags 0:30,
1:15), mask `0x6`, and zero suppressed runs. The trace fully reads course DAT
2 and reports zero failed reads; post-run repository and mounted EXE/DAT
hashes match the pinned values. The picker screenshot at 90s shows the selected
Micro label and sprite but has an incomplete black backdrop, so it is not used
for projection scoring.

The manual labels Up as Gas; a 3-second Up hold was logged against focused
private X11 window `0x800042`. The active profile binding was not verified in
the game controls UI. Pixel comparisons show zero changes in vehicle ROI
`(270,180)-(390,260)` from the pre-hold capture at 112s through captures at
115s, 118s, and 119s. Thus this run records no visible movement, without
establishing whether the game applied the input. A preceding row-2 attempt
selected the car whose picker description says it has no acceleration and is
not treated as a valid motion test.

Updated the stage matrix, appearance evidence, validation guide, and roadmap
with the row-0 material and visibility result. The 104-resource matrix still
has 104/104 resources passing all 14 viewer stages; all 104 original-image
rows remain `NOT_COMPARED`, and course visibility remains `NOT_APPLIED` to the
viewer resources. PR #8 stays Draft, existing attachments remain unchanged,
and the `linux` check remains skipped under `main`'s Draft policy.

## MCR-06 matched initial-course Micro race sample

2026-11-02. Extended the selected-row visibility probe to run Micro / picker
row 0 on the initial green/hillside course, matching an earlier row-2 sample
on the same course. Run `20261102T205545Z-1172197` passed the private-Xvfb
smoke; post-run hashes for the repository and mounted EXE/DAT matched the
pinned build. Wine ended at the bounded 120-second timeout (status 124).

The 90-second picker screenshot visibly confirms the Micro label and car; at
115 seconds the race screenshot shows HUD 8.62s. The selected mode-1 renderer
has 184 faces and matches all eight live texture buffers to DAT 274 / variant
8. Its live row arrays contain 30 valid rows and 46 nonempty runs (flags
0:30, 1:16), mask `0x6`, and zero suppressed runs. The buffer-free read
summary reports zero failed reads and a complete DAT 0 read (3,088,384 bytes,
31 calls); it also records DAT 274 twice and DAT 287 once. The DAT trace SHA is
`2763a24ede123d2fbc1fa5b604a77d9c071c319c93d37346cc523f3f9f77de70`; the
memory report SHA is
`2a7d161b601be41978ee07ef6e28fddd94a46df815860ff23b290b8670c3c34a`.

The paired row-2 DAT 261 / variant-8 sample on the same initial course reads
36 valid rows and 122 runs at HUD 8.00s. Both samples fully read DAT 0 and use
mask `0x6` without suppressing any run. The 0.62-second phase difference and
different car geometry mean the row/run-count difference is not a vehicle-only
causal result. This verifies Micro selection, its race material, and an
additional live visibility table for the same course; the DAT-to-view-map
input and an overlapping suppressing flag remain unknown. The runtime probe
and raw captures stay under ignored `analysis/raw/`; the two screenshots were
published to PR #8 with GitHub CLI attachments.

Updated the stage matrix, appearance evidence, validation guide, and roadmap.
The 104-resource viewer pipeline remains unchanged at 104/104 resources
passing all 14 stages; original-image rows remain `NOT_COMPARED`, viewer
course masks remain `NOT_APPLIED`, and PR #8 remains Draft.

## MCR-06 direct runtime face metadata and Multi picker-pose refinement

2026-11-02. Extended the all-row picker probe to compare two bounded live
arrays with the pinned DAT variant-8 source: face-record selector byte
`+0x2c` against DAT face byte `+28`, and the per-face group array against the
post-texture group bytes. Isolated run `20261102T211925Z-1176495` passed the
private-Xvfb smoke and post-run EXE/DAT hash checks. All eight screenshots
visually confirm their picker labels; live selected-row values, all texture
buffers, and both face-metadata prefixes match the same row's DAT variant 8.

Live face counts are source counts plus 52 in all rows. The per-face group
pointer starts exactly 52 bytes per live face after the face-table pointer.
The audit verifies eight rows, eight exact selector/group prefix matches, and
a common 52-byte record stride. The probe serializes hashes and mismatch
indices but no raw memory. This does not compare vertex coordinates, corner
indices, UVs, color fields, or the generated 52-face suffix. The runtime probe
SHA-256 is
`4519d76b4ccf9c5361fc34ab8c26dbc58a8f359ecb99fa4021e4910eebd3cb78`; the
audit SHA-256 is
`75e5129290d959b507124d64c97eaec2f4282f11dca2d205800443ff0e20f8eb`. Wine
reached its bounded 72-second timeout after the captures (status 124).

A focused 11-frame two-degree sweep around the Multi reference's best 10-degree
candidate raised normalized shape IoU to `0.860231` at viewer yaw 228° for a
near-synchronous live angle of 256°. Unit pixel-scale IoU is `0.750415`; the
bounded screen fit reaches `0.861749` at scale 1.0 and translation `(-4,0)`.
A second isolated Multi sample at angle 272° best matches viewer yaw 244°,
again a -28° difference, with unit/fitted IoUs `0.743745/0.816766`. At the
first sample's exact 256° viewer yaw, unit/fitted IoUs are `0.542791/0.569803`.
The repeat suggests an empirical angle relationship but does not prove direct
yaw consumption: memory reads follow screenshot stabilization and are not
frame-locked. The fit is silhouette-only and does not recover a native camera.

The 11-frame capture exposed a validator restriction: the scoring tool rejected
focused 2° sweeps unless they contained exactly three frames, despite the
capture helper allowing a wider focus radius. Relaxed the validator to accept
an odd contiguous sequence matching the manifest center/radius and added tests
for three- and eleven-frame windows.

The separate Micro visibility timeline has zero changed pixels in the car ROI
at 106, 109, 112, 115, and 117 seconds; whole-viewport changes are confined to
HUD/start-light pixels. This records no visible movement in those frames, not
its cause. The desert-selection attempt `20261102T210729Z-1174687` stayed at
the main menu, found no renderer, and is excluded. The race probe now labels
requested rows as selection attempts until screenshots visually confirm the
UI.

Updated the full stage matrix, appearance evidence, reproduction guide, and
roadmap. The v26 104-resource pipeline remains 104/104 across all 14 viewer
stages; original-image comparisons remain `NOT_COMPARED` and viewer course
visibility remains `NOT_APPLIED`. PR #8 stays Draft, and `linux` is still
skipped by `main`'s Draft-PR policy.

## MCR-06 warm the live picker-angle sample and extend projection comparison to Micro

2026-11-02. The earlier row-0 memory read followed the screenshot by 332.836
ms, too late for a tight angle comparison. Added a 36-second Micro warm-up
capture to the isolated probe; it starts a 100-Hz poll of the selected-row and
angle words before the scored 38-second screenshot. The next isolated run,
`20261102T223148Z-1193581`, passed private-Xvfb smoke and post-run pinned
EXE/DAT hash checks. The nearest 100-Hz angle sample was 3.294 ms before the
screenshot mtime. Its full renderer read was 273.888 ms after that mtime,
showing why the poll timing matters. The run ended at its bounded 72-second
Wine timeout (status 124).

The full picker cycle again matched all eight visible rows to the live row
field and matched every selected renderer's texture buffers to that row's
variant 8. Source face-selector and component-group prefixes exactly matched
the live face arrays. This resolves the timing defect for Micro and repeats
the runtime selection result, but does not lock angle sampling to actual
presentation.

Ran focused three-frame sweeps at each same near-time angle with viewer offset
0° and −16°. Micro / DAT 274 / variant 8 scores `0.722385 → 0.873130` at
218°. With the seven earlier exact-angle comparisons, all eight picker rows
improve; mean normalized shape IoU rises `0.671853 → 0.754637` (+0.082784).
The scale-preserving centered mean rises `0.664835 → 0.745196` (+0.080361).
This provides a measurable projection improvement and supports continued
runtime camera work. The offset remains empirical, viewer-only, and
silhouette-based; lighting and textured-pixel parity are unresolved. The
default zero-offset validation report remains 104/104 visible with zero
failures, and the full v26 stage matrix remains unchanged. The seven-row and
Micro figures and combined report remain under ignored `analysis/raw/`.

The user manually confirmed Arrow Up accelerates forward once the race has
started. Isolated run `20261102T221713Z-1190248` gated its automated ten-second
Up hold on 74 green-lamp pixels followed by two dark captures, then showed
race clock `00:21:38` at runner second 130. The car ROI stayed pixel-identical
to runner second 106 at all six later samples. The helper confirms focus and
key emission, not game-side receipt; record the manual control as verified and
the automated injection path as unresolved. The report and before/after panel
remain in the ignored run directory. Do not repeat the same XTEST experiment
without changing the delivery path.

The current development build passed. `ctest --preset dev
--output-on-failure` passed 20/20, including the canonical-asset appearance
test. A CLI check confirmed the nonzero picker offset is rejected during
batch validation, leaving the 104-resource default at angle 0°.

Updated the picker probe, stage matrix, appearance evidence, validation guide,
and roadmap. The next high-value cycle should capture runtime angle and frame
more tightly while comparing textured appearance, or vary the automated input
delivery path before using movement as visibility evidence. The PR remains
Draft; no merge was performed.

## MCR-06: compare a live race surface with DirectDraw pixels

2026-11-03. Isolated Wine run `20261103T001101Z-1220728` passed the private
Xvfb smoke and canonical EXE/DAT checks, reached the active race clock, and
sampled the Micro / row-0 / variant-8 mode-1 renderer. Its 110×30 RGB565
offscreen surface projects to `[302,206,357,236]`. Against the near-time
DirectDraw screenshot, the existing horizontal RGB565 pair resolve matches
805 of 1,121 fully covered pixels exactly; all 1,121 are within one channel
level, with mean absolute channel error 0.142. This is direct evidence for
one vehicle/frame's projection rectangle and pixel conversion, not all-row
parity. Screenshot and memory reads are not frame-locked, and pairs containing
zero are excluded because the DirectDraw underlay was not captured.

The post-start Arrow Up helper now treats the lamp transition and two
successive HUD-clock changes as one bounded gate, so no key is sent when the
active race cannot be verified within the configured wait. The gated XTEST
retry still produced no observed motion; the manually confirmed control
mapping stands, while automated game-side receipt remains unresolved. The
next useful runtime comparison is a different model row; an identical XTEST
retry is not justified by the current evidence. The focused race probe now
selects Kleinwagen explicitly and records its picker label for that cycle.

The 104-resource viewer pipeline remains unchanged at 104/104 required stages;
original-image comparisons remain `NOT_COMPARED` and viewer course masks
remain `NOT_APPLIED`. Draft PR #8 was not merged or marked ready.

## MCR-06: correct picker target origin and compare five live rows

The picker probe initially compared bytes from the locked target pointer base.
The pinned `FUN_00414d00` pseudocode (RVA `0x14d00`, evidence
`ev_5fdc3fa7108670b2ec9ee9d6b1fe5fa243253e726a2d13cac7bdf18125fea2bd`)
shows its destination write starts at that base plus renderer origin fields
`+0x144/+0x148`, using pitch `+0x14`. I fixed the bounded sampler to read and
score the actual origin-offset rectangle, with a regression for padded pitch.
The earlier originless 100% Micro panel match is withdrawn as vehicle-pixel
evidence.

Isolated run `20261103T011959Z-1236635` used the canonical hash-pinned EXE/DAT,
passed private-Xvfb smoke and post-run checks, and completed five picker rows
with matching visible labels and sampled memory rows. Mode-2 output extents
range from 45×48 through 127×45; each target sample is within 7.846 ms of its
screenshot file mtime. Corrected best ROI placements overlap the cars, with
19.63–45.47% exact RGB888 pixels and mean channel errors 23.96–69.93. The
comparison includes destination underlay and is partial evidence, not parity.
Report SHA-256 is
`fd4e9cd0c3e5f0f5efa0556f9fc45052ed07dec0b61807d38c4982fc3f8e005a`; the
buffer-free file-access trace SHA-256 is
`0aa44da55d2a42f5716b54930c99c9e23b75f41c6b2292a89bb8b919e6fd26b3`. All
captures and traces remain ignored under `analysis/raw/`.

The origin correction establishes the live destination layout and plausible
screen placement but leaves substantial pixel error. The next focused work is
to reduce screenshot/presentation phase uncertainty and separate underlay from
vehicle coverage. The owner-confirmed Up control will be sampled only after a
race-start gate observes cleared lamps and advancing HUD time. The 104-resource
pipeline remains 104/104 required stages passing; original-image comparisons
remain `NOT_COMPARED`, course visibility remains `NOT_APPLIED`, and PR #8
remains Draft.

## MCR-06: replicate active race projection on three model rows

2026-11-03. Added an explicitly selected Kleinwagen / row-1 path to the race
probe and a fail-closed active-clock check for appearance captures. The
initial-course probe captures the HUD clock at 106, 109, 112, and 115 seconds
and refuses the final renderer sample unless two successive intervals change
at least eight pixels in the clock region. No key is sent in these appearance
runs. The Kleinwagen run passed with deltas `[331,143,98]`; its picker label is
visually confirmed, all eight live material buffers match DAT 287 variant 8,
and its 126 source vertices match the DAT sequence after translation
`[0,208,0]`. Its 64 generated wheel vertices are within one coordinate unit,
with all group markers matching.

The default Straßenkreuzer / row-2 run passed the same clock check with
`[271,143,98]`, and its picker label is visibly confirmed. All seven live
material buffers match DAT 261 variant 8; 134 source vertices match the DAT
sequence after translation `[0,138,0]`, and all 64 generated wheel vertices
are within one unit with group markers matching. Both rows report live mode 1,
mask `0x6`, and zero suppressed row runs. Along with Micro / row 0 / DAT 274
from run `20261103T001101Z-1220728`, this gives three distinct runtime model
selections that use variant 8 and reproduce the source mesh after an exact
row-specific translation.

At their measured screen rectangles, the native RGB565 horizontal-pair
resolve matches 979/1,301 Kleinwagen pixels and 1,213/1,758 Straßenkreuzer
pixels exactly; every compared pixel is within one channel level (mean
absolute errors 0.109 and 0.159; max error 1). The prior Micro result is
805/1,121 exact, also with max error 1. These near-time captures provide new
verified geometry and appearance behavior for three models; they do not
recover picker projection, explain zero-pixel underlay, attribute individual
face corners/UVs, or apply course masks. The 104-resource original-image
matrix remains `NOT_COMPARED` even though these three live race frames now
have direct surface-to-screenshot comparisons. The 104-resource viewer
pipeline remains unchanged at 104/104 required stages. Next investigate the
picker's final projection/pixel consumer using the same live-surface method.

## MCR-06: named-desktop SendInput and post-start movement check

2026-11-03. The owner confirmed Arrow Up accelerates after the race starts.
The prior XTEST attempt had passed an active-race gate but showed no movement,
so I changed the input delivery route to Win32 `SendInput`. A first helper
attempt returned zero events, error 5, and a null foreground HWND because it
started outside the game's Wine desktop. The helper now launches on the same
`mcr03` desktop as `AsphaltDuell`, logs its foreground window and key counts,
and refuses to send when no Win32 foreground window exists.

Isolated run `20261103T013916Z-1241358` passed private-Xvfb isolation. The
race-start gate observed 74 green-lamp pixels followed by cleared lamps and
two advancing HUD-clock samples (149 and 447 changed pixels). Wine identified
the foreground as class/title `AsphaltDuell`; `SendInput` accepted one Up
key-down and one key-up over 10,000 ms. This verifies the delivery target and
API event, not game-side control processing.

All six later screen samples through runner second 130 are pixel-identical to
the second-106 baseline inside the car ROI `(270,180)-(390,260)`. The 640×480
viewport has 1,016–1,366 differing pixels before masking; after excluding the
race-clock and start-lamp regions, zero changed pixels remain. Runtime memory
continues to identify Micro / row 0 / DAT 274 variant 8, and sampled steering
and wheel-spin angles remain 0.0. This produced no measurable visual response
to automated input even though the target game window accepted the API event.
It does not contradict the owner's manual observation. Because the
foreground-targeted path is now observed and the scene still does not respond,
further repetitions of the same hold are low-value; the next cycle returns to
runtime row selection and projected appearance.

The v9 renderer report SHA-256 is
`1e7a4113d4cfeeb5057db6a481faabd6e7f35306f20b4d7df5d63a3b4eb78801`; the
buffer-free file-access trace SHA-256 is
`e4abb369e8a6a905bdb46395177d25b1ba375b8fc1c3dbb585f24313e6564b84`; and the
derived ROI/viewport comparison SHA-256 is
`f2a572dceb0c8c32b64dc9a31d05cd759b36b08ad254dfe7c2e8788d821d6350`. All
screenshots and traces remain under ignored `analysis/raw/`. The 104-resource
pipeline remains 104/104 required stages; original-image comparisons stay
`NOT_COMPARED`, course visibility stays `NOT_APPLIED`, and PR #8 remains Draft.

## MCR-06: active-race Kleinlaster selection and pixel comparison

2026-11-03. Extended the race probe to select picker row 3 with one right-arrow
click from the default Straßenkreuzer row, record the selection attempt, and
capture the visible label before race entry. The new focused test checks that
the scheduled click and label capture match that path.

Isolated run `20261103T014508Z-1242752` visibly shows `Kleinlaster` at picker
second 90; the sampled live row is 3. Its active-clock gate passes with pixel
deltas `[405,273,228]`. The mode-1 renderer has 347 faces, 8/8 material buffers
uniquely matching DAT 300 variant 8, and a 146-vertex DAT mesh match after
translation `[0,187,0]`. The 64 generated wheel vertices are within one
coordinate unit with all markers matching. The 42-row visibility table has
132 nonempty runs, flags 0/1, mask `0x6`, and no suppressed rows.

The 162×42 RGB565 surface resolves to `[289,197,370,239]`; 1,368 of 1,952
covered pixels match exactly and all are within one channel level (mean
absolute error 0.139). This adds a fourth live vehicle row with measured
geometry, selection, and appearance behavior. Report SHA-256 is
`995fc05ce1fe3c46fd7797fff37670bffa752f3873ae7b9665e2f6b7ef9ff6fb`, the
buffer-free file-access trace SHA-256 is
`217aa58a678d6ce348cd7117e4f432fb65463e91a7a59b5998459f6856cd41c3`, and
picker/race screenshot hashes are
`341b1f65d31d4cc6d01ff0c04f5955158de195bc2342e37844ab00690841b57b` and
`2aeb326199a421ddaead34caa79fa840f273eb176fa182df8c36f2f1475b16ee`.
The screenshots and traces remain under ignored `analysis/raw/`. The 104-resource
pipeline remains unchanged at 104/104 required stages; all original-image
comparisons remain `NOT_COMPARED`, course visibility remains `NOT_APPLIED`,
and PR #8 remains Draft.

## MCR-06: reconcile live race transforms and complete picker mode-2 row coverage

2026-11-03. Reviewed the raw renderer reports for all eight selected race
rows before extending the projection probe. The runtime samples match the
visible picker row and uniquely match variant 8 for each DAT model. Source XYZ
arrays match their corresponding live vertex prefixes under identity plus a
row-specific translation: Micro `[0,190,0]`, Kleinwagen `[0,208,0]`,
Straßenkreuzer `[0,138,0]`, Kleinlaster `[0,187,0]`, Transporter `[0,240,0]`,
Multi `[0,144,0]`, Meloreas `[0,235,172]`, and Hengst `[0,268,0]`. A prior
stage-matrix transcription incorrectly recorded Multi as zero; its raw report
and the appearance evidence now give `[0,144,0]`.

The hash-pinned `AsphaltDuell.exe` SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Ghidra 12.1.2 pseudocode Evidence `ev_1239811d938c85a0d3ca10e3fbbd32d864e02255a2a4fd4bc88175c13df6b4e5`
and assembly Evidence `ev_18e91e64197993af327f4e5132a891eed9de6414d1feaea0a7a69f43037f612c`
show `FUN_004176d0` at RVA `0x176d0` scanning 28-byte vertex records at
`this+0x40`, then subtracting model-derived offsets from coordinate words 1
and 2. `FUN_00417690` Evidence
`ev_5e8c4db014612cecfe35d44fe6644245a58d99117ceefd22330d74bfd0b4b24e`
calls that adjustment when its mode field is 1. The runtime transforms agree
with that static behavior, but these reports are post-adjustment snapshots;
the function entry and caller are not directly traced in the per-row runs.

Across all eight active-race mode-1 samples, variant-8 material buffers
match their DAT source. Their horizontal RGB565 pair resolve matches every
fully covered screenshot pixel within one channel level. Exact counts range
from 805/1,121 to 1,427/1,972 for the earlier rows and 1,110/1,432, 1,231/1,549,
and 1,248/1,485 for Multi, Meloreas, and Hengst. These are near-time, not
frame-locked comparisons; source-face corner and UV attribution remain open.
The direct values and reports are linked in the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#active-race-mode-1-comparison-across-all-eight-vehicle-rows).

The picker probe now accepts `--rows` subsets and calculates the row-click,
capture, and bounded-timeout schedule. Focused verification passed:

```sh
python3 -m py_compile analysis/scripts/probe_mcr06_picker_material_visibility.py
python3 -m unittest discover -s tests -p 'test_mcr06_picker_geometry.py'
git diff --check
```

The tests cover the rows 5–7 timing, the capture bounds, and invalid row sets.
Isolated run `20261103T021101Z-1248761` used the pinned read-only ISO; its
private-Xvfb smoke and post-run canonical hashes passed. Visible screenshots
read Multi, Meloreas, and Hengst while sampled memory rows agree at 5, 6, and
7. Each stable mode-2 RGB565 surface and DirectDraw target was sampled within
9 ms of its screenshot mtime. The origin-aware target alignment search scores
283/2,548 (11.11%) for Multi, 1,606/5,332 (30.12%) for Meloreas, and 870/3,354
(25.94%) for Hengst. Maximum channel error is 255 in each; these observations
extend runtime coverage to all eight picker rows without establishing pixel
parity.

The v12 report SHA-256 is
`85af42023cf28ce2ed11ba4716ec283f3a1783d1f2cc10d30e14e6983deab79c`; its
buffer-free file-access trace SHA-256 is
`17a25a2a024034805905eeff6babc26f68010130d9579dbd1ee5cf29b49761f5`. The
three screenshots and hashes are recorded in the appearance evidence; all
runtime outputs remain ignored under `analysis/raw/`.

This cycle adds direct row and surface observations for the remaining picker
models and corrects a stale transform entry. The 104-resource viewer pipeline
remains 104/104 required stages passing; all original-image rows remain
`NOT_COMPARED` and course visibility remains `NOT_APPLIED`. The next visual
investigation should isolate the mode-2 target-to-screen color/placement error
or sample face/corner/UV contributions from a matched frame; repeating another
row-5-to-7 capture with the same alignment search would be low-value.

## MCR-06: pair picker coverage scores at shared screen placements

2026-11-03. The schema-v13 score added a source-covered mask but let the
whole-target and covered-pixel searches independently optimize their screen
positions. Their match rates could not be compared as an underlay test. Added
schema-v14 field `covered_source_pixels_at_full_target_placements`: it scores
the covered subset at the exact top placements selected by the full-target
search, while retaining the independent covered-pixel search for localization.
Focused tests verify that the shared-placement score does not re-optimize its
position.

The private-Xvfb run `20261103T022415Z-1251341` passed its smoke test and
post-run canonical EXE/DAT checks, using the pinned read-only ISO. It captured
Multi / row 5, Meloreas / row 6, and Hengst / row 7, with matching live row
samples and visible picker labels. The source and destination buffers were
stable on immediate repeat. Angle samples were within 0.75 ms and source
surface samples within 9.73 ms of screenshot file mtimes; file mtimes do not
mark presentation time.

| Row / label | Full target exact | Covered at full-target winner | Independent covered exact |
| --- | ---: | ---: | ---: |
| 5 / Multi | 708 / 3,111 (22.76%) | 1 / 2,301 (0.04%) at `[412,279,473,330]` | 98 / 2,301 (4.26%) at `[452,257,513,308]` |
| 6 / Meloreas | 1,188 / 4,640 (25.60%) | 261 / 3,382 (7.72%) at `[429,268,545,308]` | 267 / 3,382 (7.89%) at `[428,269,544,309]` |
| 7 / Hengst | 767 / 3,010 (25.48%) | 330 / 2,252 (14.65%) at `[454,268,524,311]` | 344 / 2,252 (15.28%) at `[455,267,525,310]` |

The v14 whole-target winner for Multi was 40 pixels from the independent
source-covered winner, but the capture did not include an X11 request interval
and therefore did not isolate underlay as the cause. The schema-v16 matched-
request Multi capture below scores 98.52% of covered pixels at the full-target
winner and places the independently aligned winner one pixel away. This makes
sample timing a plausible v14 confounder; the changed view and angle leave the
causal explanation open. Meloreas and Hengst retain low v14 covered scores,
but their captures also lack request-level timing. Broadly repeating those
same alignment searches is low-value. The planned X11 interval measurement is
now complete; the next cycle should add full selected-row face/material state
to a matched frame or sample a specific embedded mesh consumer.

The owner reiterated that any race-driving test must wait until the race has
started. This picker-only cycle sent no driving input. Any future Arrow Up
probe must retain the existing gate for cleared start lamps and advancing HUD
time; the prior foreground-targeted SendInput run already passed that gate but
showed no vehicle movement, so another identical input run would not add
evidence.

Focused verification passed:

```sh
python3 -m py_compile analysis/scripts/probe_mcr06_race_visibility.py analysis/scripts/probe_mcr06_picker_material_visibility.py
python3 -m unittest discover -s tests -p 'test_mcr06_race_wheel_geometry.py'
python3 -m unittest discover -s tests -p 'test_mcr06_picker_geometry.py'
git diff --check
```

The results were 15 race visibility/geometry tests and 14 picker geometry
tests, both passing. The v14 report SHA-256 is
`e80f175a42a7aedb57dc2b6d80fd2c2207588afcae77212c77d1747fde3926de`; its
buffer-free file-access trace SHA-256 is
`9a4e634a094232f49e6fa50b50b17c12bb6930221f92550aa572eb935481f836`. The
three screenshot hashes are in the appearance evidence. Runtime output remains
ignored under `analysis/raw/`.

The canonical 104-resource pipeline is unchanged at 104/104 required stages
passing. Reference-image statuses remain `NOT_COMPARED`, course visibility
remains `NOT_APPLIED`, and PR #8 remains Draft; no merge or PR update occurred.

## MCR-06: correlate picker pixels with runtime surface samples

2026-11-03. Updated the picker probe's evidence description to reflect its
fixed-placement midpoint and end checks: after one full panel search on the
first burst screenshot, later samples are scored at the same winner without
re-optimizing placement. A four-frame PPM run on Micro / row 0
(`20261103T024824Z-1258508`) passed the private-Xvfb smoke and post-run pinned
EXE/DAT checks. The visible label and sampled row both identify Micro.

The four isolated X11 capture requests took 202.493, 187.580, 240.869, and
194.734 ms. Stable memory samples were retained at a 23.386 ms median
interval. For frame 0 the screenshot best matches the first stable sample
inside the request, at angle 112° and 20.200 ms after request start. At
`[455,263,537,306]`, full-target RGB888 matching is 2,617 / 3,526 exact
(74.22%), all within one channel level; the source-covered score at that
placement is 1,480 / 2,349 (63.01%). At the same location the midpoint sample
falls to 1,572 / 3,526 (44.58%) and 512 / 2,349 (21.74%) for covered pixels.
The end and midpoint buffers match in this frame. The request-start buffer is
thus a better pixel explanation for this capture than the later samples, but
the X11 request does not mark the actual DirectDraw presentation time.

Frames 1–3 show two-degree angle changes within some request intervals. Frame
0 changes its source and target hashes between request-start and midpoint
while the sampled angle remains 112°, so angle is not a complete render-state
key. The specific additional state is unresolved. The measured requests were
188–241 ms despite a requested 50 ms minimum interval; file mtime remains too
late to stand in for frame time. This cycle adds useful capture-to-buffer
association for one vehicle and does not generalize the result to other rows.
Full details, screenshot hashes, and run limitations are in the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#schema-v16-picker-capture-interval-calibration).

The canonical 104-resource pipeline remains at its documented 104/104 state;
this cycle changed only capture instrumentation and evidence documents, and
did not run the catalog pipeline. Original-image comparisons remain
`NOT_COMPARED`, course visibility remains `NOT_APPLIED`, and PR #8 remains
Draft with no PR mutation or merge.

## MCR-06: verify capture-to-buffer timing on Meloreas

2026-11-03. To check that the Micro result generalized beyond one geometry,
captured a four-frame PPM burst for the visibly labeled Meloreas / row 6. The
isolated smoke and post-run canonical EXE/DAT checks passed; all four live
samples report row 6. No driving input was sent.

The first request lasted 55.701 ms. Its first in-request sample, 7.917 ms
after request start at angle 122°, matches the screenshot's mode-2 DirectDraw
pixels at `[434,268,557,309]`: 4,144 / 5,043 full-target pixels (82.17%) and
2,534 / 3,372 source-covered pixels (75.15%) are exact, with max channel
error 1. At the same top-left the request-end sample, angle 124°, matches
2,087 / 4,920 full-target pixels (42.42%) and 739 / 3,404 covered pixels
(21.71%). Its output height decreases one pixel; the end image was not
re-aligned. The start and midpoint buffer hashes match, so only the differing
end sample was rescored.

This reproduces the start-sample association on a second vehicle and shows
that request lengths can vary substantially: 56–62 ms for this four-frame
burst versus 188–241 ms for Micro. The actual X11 request and sampled-memory
times therefore need to remain explicit; file mtime and nominal interval
cannot act as frame timestamps. The exact presentation event and all-row
generalization remain unverified. Detailed row data and screenshot hashes are
in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#meloreas-cross-check).
Report SHA-256 is
`409097ce4597d4c79cc1dbb9b311bfff9134841c9d5f9d21e48ded988e16d3f1`; the
file-access trace SHA-256 is
`217b85aa980123bc4a3bf9d8aed10f8063396a4b0c3758a488e189cba87a907d`.

This was the first cross-check after Micro; the subsequent Multi / row-5
matched-request measurement is recorded below. Three representative rows now
show request-to-surface alignment, so another identical timing burst would be
lower value. Vehicle driving tests remain separately gated: send Arrow Up
only after the start lamps clear and the race clock advances, as the owner
confirmed is necessary for the car to move.

## MCR-06: matched-request Multi capture resolves the large placement gap

2026-11-03. The prior schema-v14 Multi full-target and independently
covered-pixel winners were 40 pixels apart. That capture did not log the X11
request interval, so I ran a bounded PPM burst on Multi / row 5 with start,
midpoint, and end surface samples. The private-Xvfb smoke and canonical
post-run EXE/DAT checks passed; all four visible labels and sampled rows
identify Multi / 5. No movement input was sent.

Frame 0's stable in-request sample is 0.073 ms after request start at 188°.
Its 206×96 mode-2 surface and origin `[36,12]` produce 103×48 output pixels.
At `[482,285,585,333]`, the full-target match is 4,183 / 4,944 pixels
(84.61%). Of the 2,906 covered source pixels, 2,863 match exactly at that
same location (98.52%). An independent covered-pixel search selects
`[483,286,586,334]` and matches 2,889 / 2,906 (99.42%), only one pixel away.
The previous 40-pixel gap is therefore not evidence by itself that underlay
pulled the vehicle location; a frame mismatch is a plausible confounder.

At the same top-left, request-midpoint/end samples match only 1,176 full-target
pixels (23.76%) and zero covered pixels. Their source and target hashes differ
from the request-start sample even though the sampled angle remains 188°.
This directly confirms that angle is not a complete draw-state identifier.
It does not prove timing alone caused the earlier gap, because the view and
angle differed between runs. The exact cause, 43 residual covered-pixel
mismatches, and underlay comparison remain open. Report SHA-256 is
`1a6be681666280c581a3dae6611b27e632ae2e9e4dbf6ecbcd6467f213946edd`; the
file-access trace SHA-256 is
`889ec72b47010df3b04cc90c45e6d124c98de1366b4c7819eba03281bca68170`. Full
measurements and all four screenshot hashes are in the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#multi-matched-capture-cross-check).

This cycle produced a meaningful re-evaluation of the old placement
hypothesis and strong direct pixel evidence for one synchronized Multi frame.
Further repeated timing bursts would be low-value; the next cycle should use
this frame association to target unresolved picker projection/appearance on a
different representative row or directly sample one embedded mesh consumer.

## MCR-06 continuation: scan-code motion and exact native course-map buffers (2026-11-03)

### Forward input after the active-race gate

The owner confirmed that physical Arrow Up accelerates forward in Wine. The
isolated probe now waits for green lamps, two dark frames, and two successive
HUD-clock changes before sending a key. Run
`20261103T032458Z-1268057` passed that gate (74 green pixels; clock changes
226/496) and sent Win32 `SendInput` scan code `0x48` with E0 extended flag for
10 seconds. The helper reported one key-down, one key-up, no key-up error, and
the focused `AsphaltDuell` window.

The car ROI remained unchanged through runner second 121, then changed by
17,384/18,438/18,247 pixels at seconds 124/127/133. The screenshots show the
vehicle past the bridge and then along later track sections, with `LAP 1` at
124. The live wheel-spin field changed from `0.0` to `5.767767`, `4.442408`,
and `0.147262`; the mode-1 output origin moved up six pixels at the first
moving sample. This verifies forward movement for the gated Win32 scan-code
path. The older XTEST attempt remains a separate failure.

### DAT 0/1/2 selection resolves to the live builder map

The pinned `FUN_00423c50` callsite at VA `0x423d9d` passes the map object from
caller `+0x414` to `FUN_0044c0c0`. The schema-12 probe derives that caller from
both live renderer arrays (`+0x29c` row pointers and `+0x2a0` run counts) and
requires the `-0x450` and `-0x754` base calculations to agree. It then reads
the map object's cell pointer (`+0x27b0`), span pointer table (`+0x27b4`),
bounds, stride, and row count. `FUN_0044c6f0` loader evidence establishes
max-minus-min bounds for stride and row count. The probe stores bounded
hashes/counts only, never raw map bytes.

Three isolated runs keep Multi / row 5 selected and compare the entire live
cell buffer against each decoded candidate DAT payload. The picker screenshots
visually show Multi. The initial course passes the active-clock screenshot
gate; the desert and two-arrow race screenshots show HUD clocks `00:09.65`
and `00:04.57`. No driving input was sent in these map-only runs.

| Course choice | Run / sample | Exact live map match | DAT read | Runtime row runs; mask |
| --- | --- | --- | --- | --- |
| Initial | `20261103T034450Z-1272501`, 118s | DAT 0; bounds `[116,257,47,75]`, 3,948 bytes, SHA `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2` | 3,088,384 bytes / 31 reads | 114, flags 0:50 / 1:64; `0x6` |
| One arrow, desert | `20261103T034722Z-1273408`, 119s | DAT 1; bounds `[139,273,31,93]`, 8,308 bytes, SHA `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` | 4,026,544 bytes / 41 reads | 82, flags 0:40 / 1:42; `0x6` |
| Two arrows | `20261103T034208Z-1271649`, 121s | DAT 2; bounds `[112,263,52,88]`, 5,436 bytes, SHA `8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8` | 3,430,440 bytes / 35 reads | 109, flags 0:48 / 1:61; `0x6` |

All three file traces have zero failed reads, and every cell byte, bound, and
dimension matches exactly. This resolves the native map input for the three
tested course choices. It does not expose the selector-pair fields themselves
or prove a causal row-run count difference: HUD clock and projected geometry
differ among captures. All sampled flags are 0/1, so no run overlaps mask
`0x6` and none is suppressed. The 104-resource viewer visibility stages
remain `NOT_APPLIED`; original-image comparisons remain `NOT_COMPARED`.

The first schema-11 map read in run `20261103T033327Z-1269916` treated the
loader's absolute maximum Y as a relative count and read beyond the decoded
grid size. Its clock gate failed and the scan-code helper was correctly
withheld. That sample is excluded. The probe now derives both extents from
the loader's max-minus-min fields, and the three schema-12 full-grid matches
above validate the corrected bound.

### Second selected race vehicle under gated movement

Run `20261103T040213Z-1276330` sampled the visibly selected Straßenkreuzer
(row 2) on the same two-arrow course. Its live race renderer's seven texture
buffers all match DAT 261 / variant 8. Its 134 source vertices align with the
198-record live table at exact translation `[0,138,0]`; the final 64 records
match the generated wheel profile within one unit. This directly confirms the
active race model and variant for a second selected row, beyond DAT read
timing.

The gated scan-code path again waited for green lamps, their clearance, and
two advancing HUD-clock samples before sending Up. A 110×80 vehicle-region
crop remains unchanged through second 118, then changes by 7,344/8,642/8,615
pixels. Wheel spin becomes nonzero. Across the same seven captures, the full
DAT 2 grid hash and bounds remain exact and stable, while the row-run count
changes from 121 to 46 and then 36. This is new runtime evidence that the
selected map remains bound during car/camera progression. The sampled flags
still do not overlap mask `0x6`, so mask suppression is not yet observed.

The pixel-surface comparison remains non-frame-locked and is excluded from
fidelity claims. The research cycle produced a verified second race model and
variant, motion after the race-start gate, and a map-stable row-run change;
the 104-resource pipeline was not changed or rerun. The report and trace
hashes, and all private-display captures, are recorded in the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#row-2-runtime-selection-during-gated-forward-motion).

The next run adds an opt-in 100 Hz sampler for the validated root/child
objects. In 2,600 readable samples, the root `+0x3054/+0x3058` fields remained
`(0,0)` as the picker child changed rows `0 → 1 → 2`; those fields are not the
vehicle-row selector, and their relationship to the DAT-map selector remains
unproven. This run also observed 16 flag-`4` rows suppressed by mask `0x6` at
second 124, followed by 36 flag-`0` rows at second 130, while the DAT 2 grid
stayed exact. The movement screenshot crop changed by 7,496 and 8,150 pixels
over 121→124 and 124→130 after the active-race gate.

The next high-value step is to identify the actual DAT-map selection owner and
recover the `FUN_0044c0c0` frame-local projected rectangle and camera offsets.
The live caller base, persistent map object, and output arrays are recovered;
the 104-resource viewer still does not apply the mask, and the current
mode-1-surface comparison is not frame-locked. Keep the viewer baseline
unchanged until a frame-locked map-to-pixel comparison can measure an
implementation against the isolated game capture. Python compilation and
`git diff --check` pass; the full unit suite and 104-resource pipeline were not
rerun.

## MCR-06 continuation: reject the row-run caller pair as the DAT-map selector

The race probe now reads candidate selector fields at the caller base recovered
from the live row-pointer and run-count arrays and applies the pinned
`FUN_0044ed60` table formula. The static relationship between that base and the
lookup function's `this` object remains unverified, so the probe labels the
result a candidate.

Two new isolated row-2 captures hold `Straßenkreuzer` fixed. The initial course
reports `(0,0) → DAT 0` from the candidate lookup and its live grid matches DAT
0 exactly. The desert control reports the same `(0,0) → DAT 0`, but its live
grid matches DAT 1 byte-for-byte. That cross-course control rejects this
caller-base pair as the selector for the active visibility map. The root pair
sampled earlier is likewise constant across courses and remains unrelated to
the visible picker row. The native map identity is confirmed, but the field
that chooses it is still unresolved.

The isolated DAT 0 run passed its active-clock captures before any control
input. The DAT 1 race screenshot visibly shows an advancing clock at `00:09.31`;
no driving input was sent in either run. Both matching DAT entries were read
exactly in the buffer-free traces (3,088,384 bytes / 31 reads for DAT 0 and
4,026,544 bytes / 41 reads for DAT 1). The DAT 0 report/trace hashes are
`a4441971ea24622e4a4ea58029ae6c50e858a5fb56d0d22d625606313ee63e85` /
`e53a6d3f22d3f1d4294666e749a438ffdea38c46ec67d7949ec0ce413ab76ea3`; DAT 1 is
`b8cec18a17b97102f7a510e8025bc8b55c1b3735f8a07e4b325339c1e01367c5` /
`1495798130146985bfb102df8800f12792950ac047a91a80752294c892fe7695`.

This cycle resolves a candidate's meaning by direct contradiction rather than
repeating the same poll. The next high-value attempt should observe the
resource ID at the loader boundary or trace the DAT-backed buffer through
`FUN_0041dd00` into `FUN_0044c6f0`, then recover the frame-local projection
rectangle/camera arguments. The 104-resource viewer was not changed or rerun;
its course-visibility stage remains `NOT_APPLIED`, original-image comparisons
remain `NOT_COMPARED`, and PR #8 stays Draft.

## MCR-06 continuation: triangulate map-owner lineage and call layout

Fresh Ghidra inspection of the pinned EXE confirms that `FUN_004215c0` is the
only resolved direct caller of `FUN_00423c50`. At VA `0x421880`, it passes
`param_1 + 0x843c` as scene-renderer `this`; the same function passes
`param_1 + 0x44c0` as `this` to `FUN_0044bd80`. `FUN_00423c50` reads its
`FUN_0044c0c0` map pointer from `this + 0x414`, then calls the helper at
`0x423d9d`. Function evidence, instruction references, and the canonical EXE
SHA-256 are indexed in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-triangulate-the-visibility-map-owner-and-call-inputs).

The post-render memory samples give a two-way runtime derivation. The caller
base comes independently from row-pointer-table `- 0x450` and run-count-table
`- 0x754`; subtracting `0x843c` yields `0x1f715c`. The map pointer sampled
from caller `+ 0x414` is `0x1fb61c`; subtracting `0x44c0` yields the same
address. This repeats on DAT 0 and DAT 1 and for row-2 and row-3 vehicles. It
confirms the sampled map subobject's owner relationship. It does not reveal
the course resource ID or the field that selects it.

The live probe now records the independently derived owner lineage and stops
reading the rejected pair at `+0x3054/+0x3058` and guessed owner ID fields. The
row-3 report contains runtime helper pointers for map, row records, row-pointer
output, scratch storage, and run-count output. Static assembly identifies the
`0x180`-word scratch stride and the remaining helper arguments: a four-int
projected region on the caller stack, followed by projected object X/Y minus
half viewport width/height. The current read-only probe does not stop at the
call instruction, so those stack values remain unobserved at entry.

This cycle provides a verified structural pointer match and more precise call
semantics, but no new visual improvement. The next targeted runtime attempt is
a bounded call-entry capture at `0x423d9d` under the existing isolated Wine
runner, limited to the rectangle and projected X/Y values plus the map pointer.
Do not repeat selector-pair polling or the rejected ID offsets. The 104-resource
pipeline remains unchanged and was not rerun; race visibility stays
`NOT_APPLIED`, original-image comparisons stay `NOT_COMPARED`, PR #8 remains
Draft, and these runs sent no movement input.

### 2026-11-03: observe `FUN_0044c0c0` arguments at race time

The focused WineDbg/GDB action passed the active-race gate after 22.21 seconds:
92 green-lamp pixels followed by cleared lamps and HUD-clock changes of 514
and 339 pixels. It sent no input. The picker screenshot confirms row 2 is
Straßenkreuzer; the same run loads DAT 261 variant 8 in mode 1. At VA
`0x44c0c0`, the one-shot breakpoint observed `ECX=0x1fb61c`, then stack
arguments `0x1f8b9fc`, `0x1ff9e8`, `0x1f939fc`, `0x180`, `0x1ffcec`, rectangle
pointer `0x1f51e0`, X `0x1677`, and Y `0x8d5`. The rectangle's four signed
values were `[286,214,374,242]`. X/Y units and rectangle endpoint semantics
remain unresolved.

The row-pointer and count outputs match the later memory sample and independently
recover caller base `0x1ff598`; the map/caller offset derivations still match at
`0x1f715c`. The live grid hash exactly matches DAT 1, bounds `[139,273,31,93]`,
134×62 cells. The screenshot at 130 seconds shows the selected vehicle at the
desert start after the HUD clock advanced. This closes the missing function
entry observation for this row/course without claiming a pixel-perfect
projected rectangle or changing the viewer. The v14 report, breakpoint log,
and capture hashes are indexed in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-capture-active-race-map-helper-arguments).

The next high-value visual measurement is to capture the private Xvfb root
while execution is stopped at this breakpoint, then compare the call-local
rectangle to the original game's car pixels in the same frame. Keep the raw
projected X/Y units unresolved until a second runtime comparison establishes
their scale. The DAT-map selector still needs a loader-boundary trace. The
104-resource pipeline remains unchanged, visibility stays `NOT_APPLIED`, and
original-image parity stays `NOT_COMPARED`.

### 2026-11-03: same-frame rectangle-to-pixel measurement

The next isolated run captured the Xvfb root from inside the GDB breakpoint
commands while the game was stopped at `FUN_0044c0c0`. It passed the start gate
(92 green pixels and two advancing race-clock samples), sent no movement input,
and captured the same selected row 2 / desert setup. The breakpoint frame and
runner-second-130 capture have identical PPM hashes:
`17eae3dc3c8d30094d5061ef5578cfbdbf1001b20e71297cb38513958013dbb9`.

The observed rectangle `[286,214,374,242]` is not the full visible yellow-car
bounds in this frame. In ROI `[280,200,380,245]`, the fixed mask
`R>170 && G>145 && B<105 && R-G<70` selects 511 pixels; 398 (77.89%) are inside
the rectangle. The main body clusters are inside, while an 85-pixel roof
cluster at `[336,206,359,215]` has only five pixels inside. This is a
color-threshold measurement, not a full-car silhouette or an inferred
semantic for `param_6`. The raw calculation and connected-component table are
in ignored `map-call-entry-rectangle-pixel-comparison.json`; its SHA-256 and
the v15 runtime report are indexed in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-map-helper-rectangle-with-its-paused-frame).

This produces a repeatable same-frame coordinate relation, but no renderer
change or original-vs-reconstruction score. The next test holds the desert
camera and map constant while selecting row 3; a different helper rectangle
would show model dependence, while a matching rectangle would point to a
course/camera or helper-region role. Keep that interpretation as a hypothesis
until the corresponding runtime capture is measured. The 104-resource viewer
remains unchanged and its course visibility stays `NOT_APPLIED`.

### 2026-11-03: cross-row rectangle probe

Holding the desert course constant, a race-gated row-3 run visually confirms
Kleinlaster / DAT 300 variant 8. Its 8,308-byte map grid is byte-identical to
row 2's DAT 1 grid. At the same helper entry, the row-3 rectangle is
`[292,216,372,240]`, 80×24 centered at `[332,228]`; row 2 was
`[286,214,374,242]`, 88×28 centered at `[330,228]`. Projected X/Y change by
only `+2/-1` raw units. On a shared ROI and yellow threshold, 272/439 row-3
pixels and 398/514 row-2 pixels fall inside the helper rectangles; the roof
component is mostly outside in both. The byte-identical paused and scheduled
frames make this a same-frame geometry comparison. It verifies row-dependent
rectangle values while the map and course remain fixed, but not a full vehicle
bounds interpretation. The row-2/row-3 report hashes and machine-readable
calculation are indexed in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-cross-row-map-helper-projection-on-desert-dat-1).

The same selector-field guesses remain contradicted by the live grid. The next
high-value trace is the DAT-backed initialization path through
`FUN_0041dd00`/`FUN_0044c6f0`, captured before course rendering, to identify the
resource/buffer handoff that chooses DAT 0/1/2. No viewer visibility behavior
was changed; the 104-resource pipeline remains intact and `NOT_APPLIED`.

### 2026-11-03: correlate the loader resource ID and confirm gated motion

A one-shot WineDbg/GDB breakpoint at `FUN_0044c6f0` recorded
`owner+0x414b0 = 1`, map object `this=0x1fb61c`, and payload `0x21ebbd8` for
the desert selection. The same run's later memory sample used the same map
object and matched its complete 8,308-byte grid to DAT 1. Read-only samples
then recorded owner-field values 0 on the initial course and 2 on the two-arrow
course; each matched the full live cell grid to DAT 0 and DAT 2 respectively.
Together with the loader-entry capture, this identifies the field as the
course resource ID for these three tested selections. The guessed
`+0x3054/+0x3058` pair remains rejected. The loader run later displayed a Wine
error modal, so its later screenshot is excluded from visual evidence.

I also repeated the row-2 / two-arrow race with the Wine Win32 scan-code path.
The gate initially proved too strict because its total wait expired just after
the start lamps cleared; it correctly sent no key in that attempt. The revised
gate captures a pre-countdown clock baseline, then requires the green-to-dark
lamp sequence, a clock change from baseline, and another active-play change.
In the successful run Wine reported the game window foreground and successful
Up scan-code `0x48/E0` key-down/up. A same-second no-input control matches the
car neighborhood at 118/121; at 124/130 the viewport differs by 282,511 and
288,497 pixels, and the original screenshots show lap 1 and subsequent course
movement. Runtime wheel spin also changes from zero while steering remains
zero. The machine-readable pixel-diff report is in the ignored run directory;
`analysis/scripts/compare_mcr06_race_motion.py` reproduces the pixel counts.

These cycles provide direct resource selection and input/movement observations,
without changing the 104-resource viewer. Course visibility remains
`NOT_APPLIED`, original-image parity remains `NOT_COMPARED`, and PR #8 stays
Draft. The follow-up held the desert course fixed and changed the picker from
Straßenkreuzer / DAT 261 to Kleinlaster / DAT 300. The 90-second picker frame
visibly confirms Kleinlaster. The later race sample reads DAT 300 variant 8,
210 vertices, 347 faces, and `owner+0x414b0 = 1`; its 8,308 live map bytes
still exactly match DAT 1. The row table has 96 valid runs, flags 0/1, and no
mask suppression. This cross-row result supports the field's course meaning
independently of model selection. The row-3 schema-v16 report SHA-256 is
`aea58e46cdbf9ca44d73f028ad34407eabc37deb5ab644928b8f1eb71e372988`.

The next useful comparison is a healthy frame-matched sample that follows the
call-local rectangle and projected X/Y while the selected car moves; the
loader GDB run's later Wine error modal remains excluded from visual evidence.

### 2026-11-03: row-0 gated motion and same-second no-input control

The new isolated race pair keeps picker row 0 / Micro and the two-arrow course
fixed. The input run `20261103T071937Z-1347788` passes the green-lamp, dark-frame,
and advancing-clock gate before Win32 `SendInput` holds Up scan code `0x48/E0`
for 10 seconds. The gate saw 74 green pixels and clock-region changes of 332
and 459 pixels over 12.06 seconds; key-down and key-up both succeeded. Its
picker capture visibly shows Micro, while live memory samples renderer
`0x20bbeac`, 132 vertices, 184 faces, and exact variant-8 matches for all eight
texture buffers. The body records fit DAT 274's source geometry after a
row-specific translation, and its generated 64-vertex wheel suffix matches
the source profile within one coordinate unit. The live course field is 2;
all 5,436 cell bytes match DAT 2 exactly.

The no-input control `20261103T072540Z-1350582` repeats the selection and course
clicks with the same scheduled image seconds. At 106, 112, 115, 118, and 121,
the 100×60 car ROI is identical between runs (0/6,000 changed pixels), while
only 0–249 viewport pixels differ, in the clock region. At 124 the viewport
diff is 287,256/307,200 and the car ROI is 5,673/6,000; at 130 they are
288,813/307,200 and 4,934/6,000. The input screenshot shows `LAP 1` on a later
course segment; the no-input image stays at the bridge on `LAP 0`. Runtime
wheel spin is 0.0 through second 118 and then 4.761476, 5.154175, and 5.325981
at seconds 121/124/130, with steering 0.0. This directly verifies the gated
input/movement result on another vehicle row, but the memory reads follow the
screenshot schedule and are not frame-locked.

The row-run state changes in the same memory timeline: flags 0/1 with 45 runs
and no mask-suppression before movement, flags 0/4 with 112 runs and 50
suppressed entries at second 121, then 30 flag-0 runs with no suppression at
124/130. The mask stays `0x6`. This is a runtime state transition, but the
single post-capture samples do not establish the meaning of flag 4 or its
relationship to visibility. The mode-1 surface-to-screen comparison also
loses its close RGB match after movement, but it is not frame-locked and cannot
be treated as an appearance regression.

`compare_mcr06_race_motion.py` now accepts all eight picker rows and supports
either a normal no-input probe report or a hash-checked direct-run manifest.
The same-second report is reproducible for this pair. The comparison and
capture hashes are indexed in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-row-0-gated-acceleration-with-a-same-second-no-input-control).
This cycle adds verified runtime behavior and a reusable comparison path; no
vehicle-viewer or 104-resource-pipeline code changed. Original-image parity
remains `NOT_COMPARED`, per-resource course visibility remains `NOT_APPLIED`,
and PR #8 remains Draft. Next, capture helper rectangle, projected inputs, and
the DirectDraw surface within one moving frame, then repeat the short-lived
row-run flag transition to establish whether it is stable.

### 2026-11-03: capture map-helper projection inputs during gated motion

The row-0 Micro run already passed the green-lamp, dark-frame, and advancing
clock gate before Win32 `SendInput` sent Up (`0x48/E0`) for ten seconds. A
second active-clock gate then permitted WineDbg to stop at
`FUN_0044c0c0` during the drive window. At entry, `ECX=0x1fb61c`, the output
arrays derive caller base `0x1ff598`, the projected rectangle is
`[303,219,359,237]`, and raw X/Y are `0x16d5/0x5a6`. The paused capture visibly
shows `LAP 1`, while the same-run owner field and full grid match course map
DAT 2.

The paused-frame threshold mask contains 211 bright-yellow pixels; 84 fall
inside the half-open rectangle and 127 outside. The largest 58-pixel roof
component is outside. This measures the helper rectangle against pixels from
the exact paused display frame, but does not establish a full car box, native
endpoint semantics, or X/Y units. Seven post-render memory samples match the
call-entry map pointer, but those samples are not frame-locked and receive no
copied call-local rectangle/offset values. The runtime probe was corrected
after this run to preserve that evidence boundary; the saved report was
repaired and rehashed. Full hashes, raw path, and reproduction command are in
the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-moving-frame-fun_0044c0c0-entry-for-micro).

This is a useful projection/visibility input capture and confirms the
Win32-scancode movement route. It produced no measurable viewer improvement;
the 104-resource pipeline is unchanged, course visibility remains
`NOT_APPLIED`, original-image parity remains `NOT_COMPARED`, and PR #8 remains
Draft. The next comparison should pause a later moving call while sampling the
DirectDraw surface in that same frame.

### 2026-11-03: repeat the moving projection sample later in the race

The later call-entry run keeps Micro / DAT 274 variant 8, course-map DAT 2,
and the same gated scan-code input, then starts the debugger's active-clock
gate at runner second 124 instead of 120. `FUN_0044c0c0` again receives map
object `0x1fb61c`, the same output buffers and caller base, and exactly the
same signed rectangle `[303,219,359,237]`. Its raw projected X changes by two
(`0x16d5 → 0x16d7`) while Y stays `0x5a6`. The live course grid remains an
exact DAT 2 match.

The two direct paused frames differ by 280,957/307,200 viewport pixels and
4,967/5,250 pixels in the comparison ROI. The repeatable yellow mask puts
84/211 pixels inside the rectangle in the earlier frame and 96/210 in the
later frame; in both, the largest color component is outside. The helper
rectangle remains stable while the scene changes, but its native purpose is
still unresolved. Both frames show active `LAP 1` clocks and are not
simulation-tick-locked. The checked comparison tool, exact hashes, commands,
and limits are in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-repeat-the-moving-helper-entry-at-runner-second-124).

This cycle produces one verified dynamic-argument delta and repeats the
same-rectangle result, with no viewer improvement. The next focused pass binds
the projected writer to DirectDraw Lock and follows execution through Flip.

### 2026-11-03: DirectDraw-locked target and Flip surface chain

Run `20261103T094746Z-1410795` visually confirms picker `Micro` / row 0 / DAT
274 and matches all eight live texture buffers to variant 8. The active-race
gate saw 74 green pixels, two dark frames, and an advancing HUD clock before
the 10-second Win32 Up scan-code hold. At `FUN_0044c0c0`, the helper rectangle
is `[302,225,358,235]`, raw X/Y are `0x138d/0x63c`, and row 0 returns
`(275,371,0)`; row 1 returns `(275,318,0),(318,320,4),(320,371,0)`.

Pinned `FUN_004413a0` Evidence
`ev_1785941200998ff58f507cdf1c11533c40206099c93472be3072cd1157764dbd`
confirms its vtable `+0x64` call is DirectDraw Lock and returns pixel pointer
plus half-pitch. At caller VA `0x421880`, runtime values `0x2d20020/640`
match renderer `+0x104/+0x108`, the fields `FUN_00417050` reads as its target
base and word pitch. The target region changes 235/560 words after the helper
and `FUN_00413a10`.

The main view then calls `FUN_00441650` (VA `0x441650`), whose vtable `+0x2c`
Flip succeeds (`EAX=1`) at return VA `0x421913`. The live Flip, Lock, and other
surface COM pointers are distinct (`0x12e0f24`, `0x13bfb7c`, `0x13bfec4`);
the current-unlock slot is zero. The Xvfb root PPM hashes are identical across
helper entry and Flip return, with 0 changed pixels in the 640×480 viewport
and 0 in the helper rectangle. This does not prove the locked target reaches
the displayed frame; its attachment or Blt path is still open.

The full trace and hashes are in the [MCR-06 stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-bind-projected-vehicle-writes-to-directdraw-lock-and-flip).
The viewer and 104-resource pipeline are unchanged; course visibility remains
`NOT_APPLIED`, original-image parity remains `NOT_COMPARED`, and PR #8 remains
Draft. A bounded follow-up below arms the static Blt/BltFast callsites after
the helper entry and records a same-course no-input comparison. Neither
transfer call is observed in the helper-to-Flip interval.

### 2026-11-03: test DirectDraw transfer sites and verify gated forward motion

Run `20261103T095847Z-1413386` repeats the canonical executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
second-90 image visibly confirms Micro; the live row is 0, and its sampled
texture buffers match variant 8 / DAT 274. The selected course is DAT 2.
Before Up was sent, the gate observed 74 green-lamp pixels, two dark frames,
and two advancing HUD-clock intervals from the pre-countdown frame. Wine
`SendInput` then reported successful key-down and key-up for the extended Up
scan code `0x48/E0` held for 10 seconds.

The gated call-entry sample has rectangle `[303,213,359,237]`, raw X/Y
`0x11da/0x6d0`, and renderer target pointer/pitch equal to the DirectDraw Lock
output (`0x2d20020/640`). The bounded comparison finds 544/1,344 target words
changed after the helper and `FUN_00413a10` (40.476%), while the separate
640×24 mode-1 surface remains byte-identical. Main-view Flip succeeds at
`0x421913`, but the Xvfb root remains byte-identical across the pause
boundaries. The Flip, Lock, and other COM pointers are distinct.

The pinned executable has direct DirectDraw transfer sites at
`FUN_00441b60` RVA `0x41b60` / BltFast call VA `0x441b8b` RVA `0x41b8b`, and
`FUN_00441de0` RVA `0x41de0` / Blt call VA `0x441e39` RVA `0x41e39` (binary
SHA-256 above; static REA listings are indexed in
`analysis/evidence/STARTUP-AND-PLATFORM.md`). One-shot breakpoints at those
instructions were armed after the moving `FUN_0044c0c0` entry. Neither fired
before the main-view Flip return. This bounds the negative result to that
interval; it does not rule out transfer calls elsewhere. Repeating these exact
breakpoints without another static or runtime call-graph lead is low yield.

The same gated input run was compared to no-input controls at runner second
118 and 130. The second-118 neighborhood is identical (0/6,000 pixels); the
start gate had consumed 11.23 seconds from the schedule point, so that capture
is only about one second into Up. At second 130, after the 10-second hold and
release, the input capture visibly shows `LAP 1`; the no-input capture remains
`LAP 0` at the start section despite a later race clock. The comparator finds
5,747/6,000 changed pixels in the neighborhood and 286,198/307,200 in the
viewport. These scheduled images are not frame-locked, but the lap/scene
change supports the owner's manual observation that Up accelerates forward.

The no-input second-130 run captured its screenshot and verified canonical
hashes, but its optional map-helper GDB attach timed out after 12 seconds and
returned status 1; no memory claim uses that trace. The same-second comparison
report hashes are `54e067166edfebfead254d2a9da51ceb62f88253dea6331e9922b328686114a2`
at 118 and `19d93a30ff86fc79b52b50f70f391caf2a9de967b83d9ec5963a017345e7d283`
at 130. Runtime report, GDB log, screenshots, controls, and full reproduction
commands are indexed in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-bound-the-transfer-call-interval-and-compare-gated-forward-motion).

The 104-resource pipeline is unchanged; this validates input-driven scene
motion, not viewer appearance. A fresh picker-to-viewer comparison below
confirms the live Micro variant candidate and adds one normalized silhouette
score. The next high-value trace is a single textured face's corner and UV
values through the projected pixel consumer; the DirectDraw transfer path
should only be revisited with a new call-graph lead.

### 2026-11-03: compare the live-confirmed Micro variant against the picker

The second-90 image from run `20261103T095847Z-1413386` visibly labels the
selected car `Micro` / row 0. In the later same-run race memory sample, all
eight row-0 texture descriptors byte-match variant 8 / DAT 274. The v26 viewer
capture `model-0-variant-8-dat-274.ppm` has SHA-256
`d40c67f471f1dacb2c3dfbd64226fc5e65043c10cc1cfe6aec23a34b091f062b`. A
current picker crop ranked DAT 274 first across four hue-histogram settings,
corroborating the directly sampled variant but not proving texture placement
or lighting. The color report SHA-256 is
`1ad848b929d9ecf775964b2548ce6deb89d9eab47e676b5aa7d2fb073b50f664`.

An existing v25 angle sweep gives angle 0° as the best match for both variant
0 and variant 8. Variant 8's normalized silhouette IoU is 0.844442; the
scale-preserving IoU is 0.838557, with bounding-box ratios 0.974359 wide and
0.976744 high and a center alignment shift of `(-3,+1.5)` pixels. Variant 0
scores 0.845839, showing the metric mostly captures shared body geometry. The
review is normalized and omits native camera placement, lighting, raster
parity, and visibility; it supplies a useful baseline but is not a pixel match.
The silhouette report SHA-256 is
`50fc46c32aa0827220051747c5a4e82bb7267a545a347276d6632c7fc215711f`; the
angle sheet SHA-256 is
`2cd04985edfcc25eb5a824926ac87d5336baffaa702e4fb7a0dfce2a94fe1465`.

The all-variant contact sheet, scripts, full hashes, and comparison limits are
in the [MCR-06 stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-live-confirmed-micro-variant-against-a-fresh-picker-image).
No 104-resource viewer code changed or reran; the full-catalog pixel-parity
status remains `NOT_COMPARED`. The next cycle captured one live textured face
per vehicle through the mode-1 target resolve; the remaining presentation
boundary is whether that target reaches a changing displayed frame.

## MCR-06 continuation: two gated vehicle-face consumers and map-call inputs

2026-11-03. Added a bounded GDB trace at `FUN_004142e0` and the pinned texel
read/store sites (`0x41480a` / `0x41481c`), then followed the optional
`FUN_00414d00` mode-1 resolve. The two isolated runs passed the private-Xvfb
smoke and canonical SHA checks. In each, the active-race gate saw 74 green
pixels and advancing race-clock samples before the breakpoint. No input was
sent; these runs sampled active race rendering state but did not test car
movement.

The Micro run (`20261103T103056Z-1421599`, row 0) visually confirms its picker
label and directly matches live face 53's selector 2, three corner indices,
and UVs to DAT 274 / variant 8. Indexed sample offset 1981 / byte 118 yields
palette word `0xbde0`, which survives at scratch `(74,3)`. The mode-1 pair
resolve writes `0xb580` to DirectDraw-locked screen coordinate `(339,209)`;
the screen RGB differs from its expansion by one red level.

The Straßenkreuzer run (`20261103T103659Z-1422956`, row 2) matches live face
118's selector 4, corners, and UVs to DAT 261 / variant 8. Offset 321 / byte
194 yields palette word `0xc605`, but that face's scratch value is overwritten
before resolve. The resolve writes `0xffe6` at `(344,209)` and matches its
two-lane expected value; the captured screen RGB equals the floor-scaled
RGB565 expansion of that word.
This establishes one local scratch-overwrite case, not the identity of the
writer or full-frame parity.

The same runs stop at `FUN_0044c0c0` entry and expose a caller-bound map
pointer, row/run output buffers, projected rectangle, and raw X/Y offsets for
each selected vehicle. The offsets' units and full rectangle semantics remain
unresolved. In the row-2 interval the locked and Flip surface COM pointers
differ, no Blt/BltFast transfer site fires, and the private-Xvfb root frame is
byte-identical at helper entry and after Flip. Thus the single-pixel color
agreement is not causal evidence that the resolved locked target was
presented.

Full commands, source-payload cross-checks, report/log/frame hashes and the
evidence boundaries are recorded in the [MCR-06 stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-gate-runtime-face-samples-through-the-projected-pixel-consumer).
This cycle resolves the live face sample and conversion chain for two
representative resources but produces no change to the viewer. The 104-resource
pipeline remains 104/104 required stages; source-image parity stays
`NOT_COMPARED`, per-resource course visibility stays `NOT_APPLIED`, and PR #8
remains Draft. The moving-frame follow-up below captures the same Micro face
after the start gate; the remaining question is how the locked target reaches
the visible surface.

## MCR-06 continuation: moving Micro face sample after the start gate

2026-11-03. A first runner-second-124 request (`20261103T104653Z-1425897`)
passed the green/dark/advancing-clock race-start gate and Wine `SendInput`
delivered Up, but GDB did not capture the render call before the fixed
136-second process timeout. Same-second screenshots against the no-input
control still showed movement from second 121 onward. The missed call exposed
that the 124-second gate left only 12 seconds for the debugger attach.

Updated `race_command` so during-drive call captures set a process deadline of
`min(180, max(136 + row_schedule_shift, effective_gate_second + 45))`. The
retry `20261103T105126Z-1427244` passed the same isolated headless checks and
again confirmed active play before sending the extended Up scan code
`0x48/E0` for 10 seconds. The gate observed 74 green pixels, two dark frames,
and two advancing HUD-clock intervals (208 and 414 pixels); key-down and
key-up both succeeded. The run's second-130 screenshot shows `LAP 1`. Against
the same-course/row no-input control `20261103T072540Z-1350582`, the
car-neighborhood changes are 4,217/6,000 at second 121, 4,419/6,000 at 124,
and 4,945/6,000 at 130, with zero car ROI differences at 106–118.

At the post-start runner-second-124 helper entry, `FUN_0044c0c0` captures
rectangle `[303,219,359,237]` and raw offsets `0x16c5/0x5a4`; the earlier
non-driving row-0 call had the same rectangle and offsets `0xf85/0x7cb`. Their
units remain unknown. In the same moving run, the face-53 trace repeats DAT
274 / variant 8 selector 2, corner indices `(40,17,47)`, UVs, texture sample
offset 1981 / byte 118, and palette store `0xbde0`. The face store survives at
scratch `(74,3)` and `FUN_00414d00` resolves `0xb580` at `(339,209)`, changing
the target from `0xa469` to the expected pair average.

The 640x18 mode-1 surface is captured after `FUN_00413a10`; the target matches
DirectDraw Lock and the main-view Flip succeeds. The Lock and Flip COM pointers
are still distinct and neither Blt nor BltFast fired in the traced interval.
The private-Xvfb images at helper entry and after Flip are identical, and the
one screen pixel remains within one level of the floor-scaled resolve. Motion
and the live face-to-target path are now directly observed in the same run, but
the locked-to-visible surface path is not resolved.

The full evidence is in the [MCR-06 stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-trace-the-same-micro-face-during-gated-forward-motion). The moving comparison SHA-256 is
`59034ce9ba52ea135ea260b0b1feebd96d8e2787342ce5bdb9e2fa01ebf5b946`; the
runtime report is
`2f3caa54f4f45634d09d8e9a4957b63c0e61e43bc36d798a15d36778e24ce400` and GDB
log is `817a7325271455e65647b3928a21612e4dcc1649f41c0849da519247000a56fd`.
Only the analysis probe timeout changed; the 104-resource viewer was not
changed or rerun, its viewer stages remain 104/104, and parity/visibility stay
`NOT_COMPARED` / `NOT_APPLIED`. PR #8 remains Draft. Next isolate the surface
attachment or transfer relation instead of repeating the same movement hold.

## MCR-06 continuation: replay the moving and no-input map-call outputs

2026-11-03. The moving run `20261103T105126Z-1427244` and no-input control
`20261103T110608Z-1429528` both select Micro / DAT 274 variant 8, use the
two-arrow DAT 2 course, and stop at `FUN_0044c0c0` after an active-clock gate
at runner second 124. The moving run sent Win32 Up only after the green lamps,
two dark frames, and advancing HUD clock; the control sent no movement key.
Both post-run hash checks retain the pinned EXE/DAT digests.

Added `analysis/scripts/compare_mcr06_map_call_output.py` to replay the bounded
row arrays against the exact DAT 2 payload and verify the captured row-pointer
and count buffers. Applying raw stack offsets `0xf85/0x7cb` directly reproduces
the control's first 26 contiguous output rows. Its later six captured slots
have discontinuous pointers and are not treated as this call's result. Those
26 rows map to tile columns 133–135 at tile row 69; the 34 nonzero spans come
from cells `(133,69)` and `(134,69)`, with linear indices 2588 and 2589.

Applying `0x16c5/0x5a4` directly reproduces the moving call's first 32 captured
rows from a 33-row range. Its in-map cells are `(191,52)`–`(193,52)` and all
are zero; tile row 51 is outside DAT 2. This is a matched runtime observation
that the call's row output tracks a different grid region while the DAT 2
payload stays unchanged. It supports direct integer application of the raw
offsets for these two samples, not a universal unit convention or the visual
meaning of code 1.

Wine's `+ddraw` trace now links the main Flip surface to the exact attached
backbuffer object whose Surface4 interface is locked for the renderer target.
This resolves attachment identity, but the private root image remains byte-
identical across the bounded helper-to-Flip interval, and no captured
code-1-aligned face pixel distinguishes its output on screen. The next useful
runtime cycle should target a projected face sample inside one recovered
code-1 interval and compare its palette/resolve values to the locked backbuffer
and following frame. Do not infer a visibility or material semantic from the
code alone.

The comparator report SHA-256 is
`2a8df0b3b6509432aec10bb67f7499510aedec04e4f608239c4971160104edfc`. Its
script command, exact source cells, and capture boundary are in the
[MCR-06 stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-replay-matched-helper-rows-against-exact-dat-2-cells). No
viewer code or 104-resource report changed or reran; parity/visibility remain
`NOT_COMPARED` / `NOT_APPLIED`, and PR #8 remains Draft.

## MCR-06 continuation: verify Transporter row selection and gated motion (2026-11-03)

Repeated the row-4 `Transporter` selection with a 100-Hz scene-memory poll in
no-input run `20261103T115038Z-1438751` and gated-drive run
`20261103T115943Z-1440549`. Re-reading the JSONL corrected an incomplete
selector summary: the child field at `+0x1820` transitions through 0–4, is row
2 at the second-84 frame, and is row 4 when the second-90 picker visibly reads
`Transporter`. The separate `+0x3054/+0x3058` pair stays `(0,0)` and does not
track this selection. Updated the probe aggregate to include candidate child
row counts and transitions, while keeping a per-run screenshot/renderer
cross-check as its semantic boundary. The counts above were derived from the
existing raw JSONL; the stored aggregate predates this instrumentation update,
so a later runtime report will exercise the new fields.

At runner second 130 in the active race, seven live material descriptors match
DAT 313 variant 8, the row-4 variant, and the 68 source body vertices match
the live sequence under `[0,240,0]`; 64 generated wheel vertices follow the
body. The transformed signed-Q16.16 fields give the same affine fit at no-input
second 118 and gated second 130, with zero residual over all 68 body vertices.
Final screen-origin and clip offsets remain unresolved. The near-time RGB565
surface comparison at second 130 has 1,433/1,975 exact fully covered pixels,
1,974 within one channel level, and one larger outlier (maximum error 148);
this is not a frame-locked comparison.

The row-4 Up run passed the race-start gate before sending input: 74 green
lamp pixels, two dark captures, then two advancing HUD-clock intervals (269
and 449 changed pixels) after an 11.31-second wait. Wine `SendInput` delivered
extended scan code `0x48/E0` for 10 seconds with successful key-down and
key-up. Against a hash-checked no-input run with identical row/course clicks,
car-neighborhood differences are 0/6,000 at second 118, then 3,580/6,000,
5,649/6,000 and 4,163/6,000 at 121, 124 and 130. The driven capture reaches
`LAP 1`; the control stays at `LAP 0`. This independently repeats the owner's
manual Arrow Up observation on Transporter while keeping the start gate
explicit.

The live second-130 visibility table has 40 nonempty runs, all flag 0 under
mask `0x6`, with no suppressed runs; the 5,436-byte map grid exactly matches
DAT 2. The earlier no-input second-118 renderer sample has 131 runs with flags
0/1 and also suppresses none. Since they differ in run time and were not
captured at the helper entry, the pair does not identify what caused the
run-table difference or assign semantics to either flag.

Three attempts to stop at a textured face targeting `(305,230)` reached the
helper entry and post-`FUN_00413a10` surface, then repeated GDB 18.1's
`finish_step_over` assertion at `infrun.c:6830` before a face marker or Flip
return. Face-to-screen attribution remains unknown. This route is parked after
three identical failures while runtime memory captures continue to make
progress on selection, transformed geometry, active movement and course-grid
identity.

Reproduce the movement sample and comparison with:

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

Full artifact hashes, the direct-run control command/manifest, and remaining
limits are in the [MCR-06 stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-correlate-runtime-picker-row-transporter-renderer-and-gated-motion).
No viewer code or 104-resource output changed or reran. Its 104/104 required
stages are preserved; full parity and per-resource visibility stay
`NOT_COMPARED` and `NOT_APPLIED`, and PR #8 remains Draft.

## MCR-06 continuation: compare row-4 visibility with a no-input timeline (2026-11-03)

Added no-input `second-next` visibility sampling to
`probe_mcr06_race_visibility.py`, with a checked active-race HUD clock and the
same seven capture seconds as the gated Transporter run. A first attempt
exposed a capture-delay/row-shift calculation error and produced no renderer
samples; after correcting the schedule calculation, the successful run wrote
all seven memory samples before its bounded timeout. Its exit status 1 is the
timeout cleanup, not a game failure. Added
`compare_mcr06_race_visibility.py` to validate the pinned EXE/DAT hashes, run
identity, screenshots and active-input/control gates before comparing row
counts, flags, mask-overlap counts and map-grid hashes.

The exact DAT 2 grid and DAT 313 variant 8 renderer persist in both Transporter
runs. At second 121, four seconds after the gated Up hold begins, the driven
table has one flag-4 record that overlaps mask `0x6`; its same-second no-input
control has 131 rows with flags 0/1 and no overlap. The driven table returns
to all-zero flags at seconds 124 and 130. This extends the independently
observed 50-overlap row-0 Micro sample: movement correlates with transient
row-table changes across two vehicle rows, but flag meaning and pixel-level
draw omission remain unknown. The complete per-second comparison and hashes
are recorded in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-row-4-visibility-timeline-with-an-active-no-input-control).

The updated row-4 appearance note records the matched control. No viewer code
or 104-resource output changed. Visibility remains `NOT_APPLIED`, full image
parity remains `NOT_COMPARED`, and PR #8 remains Draft. The GDB face-pixel
route remains parked after three identical GDB 18.1 assertions; next work
should target a different runtime path to link live row state to pixel output,
or improve a measured projection discrepancy, rather than repeat that route.

## MCR-06 continuation: measure the moving Transporter's screen-space position (2026-11-03)

Extended `compare_mcr06_race_motion.py` so the same-second movement report
separates whole-ROI pixel changes from a diagnostic bright-yellow livery
component. The mask is bounded to the known car neighborhood and largest
8-connected component; it is useful for this yellow Transporter only and is
not semantic segmentation. The comparator records its area, bounding box and
pixel centroid for the gated-input and no-input screenshots.

The control candidate stays at 664 pixels, bbox `[302,200,371,232]`, centroid
`[336.974,215.000]` across all seven sampled times. It matches exactly through
second 118 in the driven run. At seconds 121, 124 and 130, the gated candidate
centroids move only `[-0.070,0.351]`, `[-0.993,0.450]` and `[-0.033,0.239]`
pixels relative to control; bbox changes remain within one pixel horizontally
and six vertically. At those times, 280,803, 288,513 and 287,773 of 307,200
viewport pixels differ. In the inspected contact sheet the yellow vehicle
stays nearly fixed while road/scene pixels move substantially. This is direct
pixel evidence for a screen-tracking vehicle/camera relationship on the
Transporter / DAT 2 run, but it does not identify the camera implementation or
provide the vehicle's full silhouette.

Reproduce with the seven-second motion comparator command above. The updated
JSON SHA-256 is
`91f3f8a67fa3836eabc7f4ddc4e13e5b597583a91bbcc02b69dd05793b5b8af0`; the
ignored contact sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T115943Z-1440549/transport-motion-contact.png`
with SHA-256
`0dc20e8696de3e94409348f81ed790292616dc6a908cfc6f338e6b8e022a1567`. The
full measurements and caveats are in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-separate-transporter-screen-position-from-course-scene-change).
The 104-resource pipeline remains unchanged and PR #8 remains Draft.

## MCR-06 continuation: cross-check screen tracking on Micro (2026-11-03)

Applied the updated motion comparator to row-0 Micro / DAT 274 variant 8 using
the existing same-second runner-130 captures from gated run
`20261103T105126Z-1427244` and no-input control `20261103T110608Z-1429528`.
The report validates row/course/hash identity, the active-race input gate and
successful scan-code delivery. The images show `LAP 7` versus `LAP 0` and
288,899/307,200 changed viewport pixels. The largest bright-yellow connected
component moves only `[0.089,-0.253]` pixels in centroid, with a `[-2,0]`
change to its vertical bbox endpoints. Visual inspection shows the component
is central livery detail, not a full car mask. This cross-row observation
supports a screen-tracking relationship for the vehicle/scene in both Micro
and Transporter captures; it does not prove a shared camera matrix or full
silhouette coordinates.

The comparator output SHA-256 is
`0a479d800241ca0de5e9692edd8ad8b9fdef97f3071ba994a1d285d8116684e7`; the
crop inspection is ignored at
`analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/micro-vehicle-mask-check.png`.
The per-pixel measurements and boundaries are in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-cross-check-screen-tracking-on-micro).
This was a read-only analysis of existing captures: no Wine input or 104-row
viewer output was changed, and PR #8 remains Draft.

## MCR-06 Draft PR evidence refresh (2026-11-03)

Refreshed PR #8's status and remaining-gates text to distinguish the earlier
negative X11 XTEST attempt from the now-verified post-start Wine Win32
scan-code path, and to record the observed transient mask overlaps without
assigning them a draw meaning. The body now also summarizes eight active-race
mode-1 comparisons: 12,570 fully covered pixels, 9,381 exact, all within one
channel level, clearly separated from the 104-row viewer-to-original parity
matrix that remains open. Added the matched Transporter time-series crop and
the row-0 Micro LAP 0/LAP 7 comparison. `gh` 2.102.1 uploaded both through
`gh pr edit --attach`; a fresh `gh pr view` confirmed GitHub-hosted attachment
URLs replaced the local references and the two images appear with their
captions. The repository is private, so no public accessibility claim is made.

The PR remains open and Draft. At head `0932830`, GitHub returned an empty
check rollup; the most recent recorded `CI` run was on prior head `21eaace` and
concluded `skipped` under `main`'s Draft-PR condition. Neither is validation.
After the follow-up documentation push, head `7dba6bd` reports `linux:
SKIPPED` under the same Draft condition; this also is not validation. No
protected build/test result is available, and no merge was performed.

## MCR-06 continuation: row-3 map-helper output during gated movement (2026-11-03)

Captured paired active-race `FUN_0044c0c0` entry points for Kleinlaster / row
3 / DAT 300 variant 8 on `second-next`: gated-Up run
`20261103T124920Z-1452863` and no-input control
`20261103T125342Z-1453946`. The movement run sent Up only after green lamps
cleared and two HUD-clock advances; its race capture shows LAP 1, while the
control remains at LAP 0. Both calls retain the exact DAT 2 grid and the same
projected rectangle `[292,216,372,240]`, although raw X/Y inputs differ.

Generalized `compare_mcr06_map_call_output.py` from row-0/second-next to all
eight verified variant-8 vehicle rows and DAT 0/1/2. The row-3 control's 26
current output rows replay exactly, including 34 nonzero code-1 spans from
cells `(133,69)` and `(134,69)`. All 32 captured moving rows also replay
exactly; their in-map cells `(190,52)`–`(192,52)` are zero. This ties a
movement-associated query change to the pinned grid while preserving the
separate-run/no-tick-lock boundary. Code 1's visual effect remains unresolved.

The same paused-frame comparator finds 287,777/307,200 viewport pixels
different, while the helper rectangle is identical. Its yellow threshold
captures part of the visible vehicle and excludes raised roof components; it
is not a full-car silhouette. A face-98 trace observes the indexed sample and
the `0xc600` RGB565 resolve word at `(337,204)`. The unchanged root pixel there
is `(197,194,0)` while floor-expanded resolve is `(197,0,0)`; helper-entry,
post-render, and post-Flip root images are byte-identical. Displayed-pixel
causality is still open. The analysis comparator and full hashes/commands are recorded in
the [MCR-06 stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-row-3-helper-output-and-projection-under-gated-motion).
No viewer rendering code changed; the 104-resource matrix remains unchanged.

## MCR-06 continuation: replay row-3 map output on initial DAT 0 (2026-11-03)

Added `--single-run` to `compare_mcr06_map_call_output.py`, preserving its
matched input/no-input pair mode. A single call still validates the pinned
EXE/DAT, selected vehicle row and variant-8 resource, runtime course-map
identity, active-race gate, and only the pointer-contiguous output prefix.
The existing row-3 DAT 2 no-input capture replayed 26/26 rows through the new
mode.

The initial-course attempt first recorded a complete call but failed because
the bounded GDB wrapper timed out after 12 seconds. Increased that internal
bound to 30 seconds (under the runner's 75-second cap), then repeated the
same isolated active-race sample. Clean run `20261103T132217Z-1458735` selected
Kleinlaster / row 3 / DAT 300 variant 8, observed active HUD-clock changes of
383 and 507 pixels, and sent no driving input. The live map exactly matches
DAT 0, and all 32 captured helper rows match the local DAT 0 replay; the
replay expects 35 rows. The helper rectangle is `[292,216,372,240]` with raw
offsets `0x1419/0x785`. Nonzero source cells are `(169,66)`, `(169,67)`,
`(170,67)`, `(171,67)`, and `(172,67)`. This is direct second-course
validation of the portable helper replay, not evidence for code-1 draw/cull
semantics or the three uncaptured rows.

The face-98 sample again writes RGB565 `0xc600` at `(337,204)`, while the root
capture has RGB `(197,194,0)`, a 194-level green-channel difference from
`(197,0,0)` floor expansion. The same root pixel repeats for row 3 on DAT 0
and DAT 2; each run's entry, post-render, and post-Flip images are internally
byte-identical. This strengthens the cross-course appearance observation but
does not identify a later writer or prove the root image's display causality.
The compared frames are in the ignored
`row3-course-target-pixel-comparison.png` contact sheet. Full hashes and the
single-call reproduction are in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-direct-row-3-output-replay-on-initial-course-dat-0).

This cycle added direct runtime output evidence and generalized replay
coverage to a single captured call, with no viewer-rendering changes. The
104-resource pipeline was not rerun. The next high-value question is the
specific post-resolve write/presentation boundary for pixel `(337,204)`; any
new breakpoint should follow that address only and stop if the target address
cannot be kept bound to the locked surface.

## MCR-06 continuation: sample the target coordinate across Flip and scene rendering (2026-11-03)

The follow-up isolated run `20261103T134051Z-1461740` passed private-Xvfb
smoke, canonical EXE/DAT hash checks, and the post-start HUD-clock gate
(changed-pixel counts 325, 240, 325). It selected Kleinlaster row 3 / DAT 300
variant 8 on DAT 0 and sent no driving input. The face resolve word `0xc600`
at `(337,204)` remains in render-target pointer `0x2d20020` at successful
main-view Flip return. The next `FUN_00423c50` scene-render call at VA
`0x421880` receives pointer `0x2c70020`, where the same coordinate reads
`0x52aa`; its private-root capture still reads `(197,194,0)` at `(337,204)`.
Pinned disassembly shows `0x421880` is a call to `FUN_00423c50`, not a
DirectDraw Lock. The preceding `FUN_00441710` / `FUN_004413a0` path obtains the
target through the DirectDraw Lock slot and passes its pointer/pitch through
this scene-render call.

The GDB log orders a `BltFast` call at `0x441b8b` after Flip return and before
that next scene-render call. At the call boundary the recorded source is
`0x139cdf4`, destination `0x139d13c`, origin `(0,0)`, flags `0x10`. This DAT 0
sample did not capture its return status. The different render-target
pointers and words do not by themselves identify DirectDraw front/back
semantics or the source of the root pixel. Runtime report SHA-256:
`505608ffcea2b4ffaa449f0df2856c373cec146640cd44e76e0c64b682282769`. The
corrected ignored contact sheet SHA-256 is
`1e95d89acb3a6101c5423f57d22cdc186043c91ea732109ff1923dc19d6f0b66`. Detailed
commands and boundaries are in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-correction-sample-the-target-at-the-next-scene-render-call).

This cycle corrected the call boundary and converted the presentation
hypothesis into an ordered runtime observation of a post-Flip `BltFast` call
and the next scene-render call. It did not resolve pixel provenance. The
104-resource viewer pipeline and renderer are unchanged.

## MCR-06 continuation: replay the desert course map call (2026-11-03)

Run `20261103T134648Z-1462921` directly observes Kleinlaster row 3 / DAT 300
variant 8 in a started desert race. The active gate reports cleared lamps and
HUD-clock pixel changes `[209,293]` over 5.05 seconds, and the run sent no
driving input. The scene owner's `+0x414b0` candidate is resource ID 1, and the
runtime visibility grid matches canonical DAT resource 1 byte-for-byte (grid
SHA-256 `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1`,
bounds `[139,273,31,93]`). The row-call comparator replays all 32
pointer-contiguous captured rows exactly; its pinned-grid replay predicts 52.
The captured rectangle is `[292,216,372,240]`, raw offsets `0x1679/0x8d4`.

This is direct runtime support for the desert resource selector and its helper
output on row 3. It completes that row's observed direct output replays across
course resources DAT 0/1/2, but does not settle the meaning of signed grid
cells or apply visibility in the viewer. The same run traces face 98 through
selector 4, UVs `(16040,-1294)`, `(12960,-1804)`, `(15032,-223)`, byte 65 at
offset 766, palette word `0xffe5`, and resolve `0xc600` at `(337,204)`. At the
next `FUN_00423c50` scene-render call, the other observed target pointer has
word `0x5acb` there; root RGB remains `(197,194,0)`. Its trace again observes
`BltFast` after Flip return and before that call. Full commands and limits are
in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-direct-row-3-output-replay-on-desert-course-dat-1).

The ignored three-course capture sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/row3-three-course-entry-pixel-comparison.png`
(SHA-256 `5fa37c408078232f30822ae61a010f7e0be0fe02265d3b14ede42a103ddb030f`).

The DAT 1 output replay is a concrete research yield. The subsequent
`20261103T135931Z-1464649` run captured the post-Flip transfer return and Wine
backbuffer descriptor; that targeted cycle is documented below. Keep PR #8
Draft and the 104-resource pipeline unchanged.


## MCR-06 continuation: capture the successful transfer return and Wine backbuffer (2026-11-03)

Run `20261103T135931Z-1464649` repeats the started-race row-3 / DAT 1 sample
with no driving input and again replays 32/32 captured map rows. The post-Flip
BltFast vtable call returns HRESULT 0 at `0x441b8e`; the tracked render-target
word remains `0xc600`. Wine's same-run `+ddraw` trace identifies source COM
surface `0x12e50dc` as a 640×480 RGB565 `DDSCAPS_BACKBUFFER` with pitch 1280,
then the next scene-render call uses target pointer `0x2d20020`, where the
tracked coordinate reads `0x5acb`. This joins the static Lock-output path to
Wine's direct backbuffer description and records a successful transfer.

The root images captured just after BltFast and at the next scene-render call
are byte-identical. Their marked pixel is `(197,194,0)`, the RGB565 expansion
of `0xc600`; 315/307,200 viewport pixels differ from the Flip-return capture.
The transfer return itself leaves the tracked target word at `0xc600`, so the
root-pixel source remains unresolved and the changed viewport pixels are not
attributed to BltFast. Runtime report SHA-256:
`bc758e664142f5c230ba9335b156150de3d8ff1efc3ce48074708648375a5460`; Wine
trace SHA-256:
`e0614e5dee2f8dc3b2e967b8bb773e7a2c9a730acc5f994ba79c8210ddee4bf0`; corrected
contact-sheet SHA-256:
`37a1b0e60ddff5405f13d0e7a6c55991901039d9a97938e576f8fec4b6083ffa`. The
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-sample-successful-bltfast-return-and-the-wine-backbuffer-trace)
contains callsite disassembly, full hashes, and reproduction commands.

This cycle produced new directly observed runtime information and narrowed
but did not close the presentation question. The next targeted sample should
bind the destination surface's `(337,204)` pixel to backing memory at the
BltFast return and compare it with the root and following scene-render target.
Stop if that destination pointer cannot be bounded and tied to the observed
COM surface. Keep PR #8 Draft and preserve the 104-resource pipeline.

## MCR-06 finalization and handoff (2026-11-03)

The research record is consolidated for review; no new Wine, Ghidra, or GDB
investigation was started during this pass. The [handoff](MCR-06-HANDOFF.md)
is the concise entry point, the [roadmap](ROADMAP.md) marks MCR-06 complete,
and the [appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
and [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md) retain the
RVA mappings, run-by-run hashes, and historical limits. The summaries
distinguish the verified picker row/material selections and DAT 0/1/2 runtime
map selection from unresolved mask meaning, picker-buffer lifecycle, and
viewer-to-original image parity.

Final local checks on the pinned inputs:

- `cmake --preset dev`, clean dev build, and `ctest --preset dev
  --output-on-failure`: 20/20 passed.
- The verbose canonical appearance test: 104/104 resources visible, zero
  failures, all 14 reported stages 104/104 `PASS`; reference comparisons are
  104 `NOT_COMPARED`.
- `cmake --preset core`, clean core build, and `ctest --preset core
  --output-on-failure`: 18/18 passed.
- `python3 -m unittest discover -s tests -v`: 107 tests passed.
- Python bytecode compilation, `bash -n` for the three changed shell scripts,
  `git diff --check`, and Gitleaks: passed.
- Actionlint reports only its stale embedded runner-label list rejecting
  `ubuntu-26.04` in the unchanged public `main` CI workflow; rerunning with
  that one diagnostic ignored passes. GitHub currently has no protected asset
  workflow on `main`, no self-hosted runner or environment, and no branch
  protection. The Draft PR's `linux` check is skipped, not passed.

No reproducible implementation-level blocker was found in the final audit.
The technical recommendation is **READY FOR REVIEW**; PR #8 remains Draft and
unmerged. Exact DirectDraw pixel provenance, runtime visibility semantics,
picker allocation lifecycle, and frame-matched native image parity are
deferred to later work. The earlier suggestion to bind the BltFast destination
pixel is therefore a future investigation, not an MCR-06 continuation task.

## MCR-09: implement native A1 driving slice (2026-11-11)

The native race viewer now has an interactive A1 drive mode backed by a portable
120 Hz deterministic simulation and tick-indexed input replay. The inferred
plane-to-raster camera mapping scrolls the original course image; projected
body, steering and spinning wheels, and the reconstructed shadow update with
the simulated pose. A persistent course render cache and incremental raster
scroll keep the moving scene responsive. The pinned Asphalt Duell hashes,
static input/update evidence, isolated original Up-hold observation, native
replay, and explicit compatibility limits are recorded in the
[MCR-09 vehicle-dynamics evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).
The original observation is qualitative: numeric physics, brake/reverse and
steering parity remain unverified.

Local validation passed: dev build and 33/33 tests; core build and 30/30
tests; canonical local-asset checks; documentation validation; and
`git diff --check`. A bounded 640×460 native Xvfb/Mesa sequence completed
forward, coasting, steering, braking, reverse and replay without clock-drop
warnings. After raster-cache work, the measured average scene update and
raster refresh were below 1 ms each; full-frame cost remained dominated by
software rendering. Captures and binary traces remain ignored under
`analysis/raw/`.
