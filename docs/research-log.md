# Research log

## Static baseline (2026-10-31)

The local Asphalt Duell ISO and loose game executable match the identities in
[`asphalt-duell-artifacts.md`](../analysis/evidence/asphalt-duell-artifacts.md).
The separate eGames build is not present. No original executable or resource
bytes are tracked. Per [ADR-0001](decisions/0001-asphalt-duell-reference.md),
Asphalt Duell is the canonical project target; cross-edition comparisons are
not required, and no equivalence to the eGames edition is asserted.

| Date | Build SHA-256 | Finding | Evidence | Confidence | Next test |
| --- | --- | --- | --- | --- | --- |
| 2026-10-31 | `75df2508…26d18af` | PE32 x86, GUI, image base `0x400000`, entry RVA `0x5326e`; imports include DirectDraw, DirectInput and DirectSound | `startup-and-platform.md` | Observed | Trace input and surface draw calls |
| 2026-10-31 | `75df2508…26d18af` | `FUN_0042c5f0` loads 425 offset/length pairs; the exact archive forms a contiguous partition | `datfile-reader.md` | Observed | Identify representative map/car payloads and codecs |
| 2026-10-31 | `75df2508…26d18af` | DirectDraw creates 640x480 surfaces and uses Blt, BltFast, Flip, and GetPixelFormat; Direct3D IIDs remain unreferenced | `startup-and-platform.md` | Observed / unresolved | Trace frame-level drawing, clipping, palettes and D3D interface paths |
| 2026-10-31 | `75df2508…26d18af` | Archive entry 139 is decoded as 16 groups × 32 row records; 16-bit 5:6:5 values are converted to DirectDraw channel masks | `datfile-reader.md` | Observed structure / inferred image-like role | Determine row-byte semantics and identify user-facing resource |
| 2026-10-31 | `710d228b…2b3355e` | `StartUp.exe` resolves `AsphaltDuell.exe` and calls `CreateProcessA` | `asphalt-duell-artifacts.md` | Observed statically | Runtime launcher behavior remains untested |

### Limits and next checks

- The initial static baseline did not execute the binary. A later, separately
  authorized Wine run first stopped at the original-CD/data check. With the
  `Y:` drive registered as a CD-ROM, a bounded replay opened and read
  `datfile.dat`. The user reports seeing the intro trailer and says skipping
  it would show the main menu. The controlled replay did not capture either
  screen or inspect gameplay; details are in
  `analysis/evidence/mcr-03-record-lineage.md`.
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
[`mcr-02-structured-resource-map.md`](../analysis/evidence/mcr-02-structured-resource-map.md).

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
[`asphalt-duell-record-chain.md`](../formats/asphalt-duell-record-chain.md)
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
[`mcr-03-record-lineage.md`](../analysis/evidence/mcr-03-record-lineage.md).

## feat: isolate Wine runtime in a virtual display

Date: 2026-10-31.

The Wine runner now defaults to a private Xvfb display with a pre-created
Xauthority cookie, namespace isolation, a mandatory connection smoke test,
and bounded logs. A Wine virtual desktop exposed the game's 640×480 mode;
the controlled run read the archive and captured an intro frame. Explicit
host mode was checked against a separate isolated virtual X server. Vulkan and
DirectPlay diagnostics remain unresolved, and menu/gameplay behavior was not
validated. Added asset-free fail-closed and log-cap regression checks. See
[`mcr-03-headless-wine.md`](../analysis/evidence/mcr-03-headless-wine.md).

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
[`mcr-03-headless-wine.md`](../analysis/evidence/mcr-03-headless-wine.md).

## MCR-04 candidate payload decoder (2026-11-01)

REA/Ghidra decompilation of `FUN_00417ae0` (VA `0x417ae0`, RVA `0x17ae0`)
established a bounded mode-0/mode-1 cursor layout containing vertex records,
32-byte face records, 32-bit palette values, and byte-sampled textures. The
portable parser and format specification preserve opaque fields and tail
bytes. All 104 local entries 253–356 parse in eight 13-entry structural
families; no track, car, or menu role has been proven. Details and evidence
references are in
[`mcr-04-semantic-resource-reconstruction.md`](../analysis/evidence/mcr-04-semantic-resource-reconstruction.md).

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
[`mcr-04-semantic-resource-reconstruction.md`](../analysis/evidence/mcr-04-semantic-resource-reconstruction.md).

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
[`mcr-06-vehicle-appearance.md`](../analysis/evidence/mcr-06-vehicle-appearance.md)
and [`mcr-06-appearance-validation.md`](mcr-06-appearance-validation.md).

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
`analysis/evidence/mcr-06-vehicle-appearance.md` and ignored bundle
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
