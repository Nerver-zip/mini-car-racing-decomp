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
[MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
  --output analysis/evidence/mcr-06-stage-matrix.md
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
[MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
are recorded in the [MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).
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
in [the MCR-06 evidence note](../analysis/evidence/mcr-06-vehicle-appearance.md)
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
[the stage matrix](../analysis/evidence/mcr-06-stage-matrix.md).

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
[hash-bound appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
tracked 104-row matrix is `analysis/evidence/mcr-06-stage-matrix.md`. Fresh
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
the [appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md)
and [validation guide](mcr-06-appearance-validation.md).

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

Regenerated `analysis/evidence/mcr-06-stage-matrix.md` from the v19 report.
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
[MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
[MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
[MCR-06 appearance evidence](../analysis/evidence/mcr-06-vehicle-appearance.md).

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
`analysis/evidence/mcr-06-vehicle-appearance.md`.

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
`analysis/evidence/mcr-06-vehicle-appearance.md`.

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
