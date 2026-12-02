---
title: "MCR-06 Vehicle Appearance Reconstruction Evidence"
summary: "Large dated evidence record of the MCR-06 investigation: DAT-to-texture path, projection, scanline, RGB565 resolve, wheel geometry, visibility rows, runtime observations and remaining parity gaps. Search by FUN_ name or date rather than reading linearly."
category: evidence
status: current
tags:
  - rendering
  - vehicles
  - textures
  - runtime
  - mcr-06
---

# MCR-06 — Vehicle appearance reconstruction evidence

> **Status note (after merge):** MCR-06 was merged to `main` via PR #8 as
> `a9e11c5`. Dated sections below that describe PR #8 as Draft or the protected
> workflow as absent from `main` record the pre-merge state and are kept
> unchanged. Current state: [HANDOFF.md](../../docs/HANDOFF.md).

## Scope and artifact identity

MCR-06 implements a portable native viewer for the pinned 8 × 13 vehicle
catalog. It reconstructs per-face indexed texture selection, packed UV
sampling, palette conversion, observed RGB565 operations, and the supported
mode-1 wheel assembly while retaining diagnostic views.

The following original-build behavior is verified within the stated samples:

- In the isolated picker, the live row field at child `+0x1820` follows all
  eight displayed rows. Each selected renderer's indexed texture buffers
  exactly match variant 8 of that row's DAT model. This establishes those
  sampled selections, not every runtime variant choice.
- Started-race samples bind all eight rows to their DAT resources. Their live
  source XYZ sequences match DAT geometry after row-specific translations, and
  the generated 64-vertex wheel suffix matches the expected profile within one
  coordinate unit. Across eight near-time mode-1 surface/screenshot pairs,
  9,381 of 12,570 fully covered pixels match exactly; every compared pixel is
  within one RGB channel level after the observed RGB565 horizontal resolve.
  These are original-game buffer comparisons, not native-viewer parity, and
  are not frame-locked.
- The scene owner field `+0x414b0` selects visibility resource IDs 0, 1, and 2
  for the three tested courses. Each live grid byte-matches DAT 0/1/2, and the
  captured `FUN_0044c0c0` output rows replay against the selected grids in the
  sampled row-3 calls. Native row-code meaning and its effect on drawn pixels
  remain unresolved; viewer mask application is `NOT_APPLIED`.
- `FUN_00417ae0` (RVA `0x17ae0`) loads mesh and material data. The signed face
  selector and packed UV corners reach `FUN_004142e0` (RVA `0x142e0`); the
  32-level palette ramp is built by `FUN_004153d0` (RVA `0x153d0`). The
  observed address rule uses U/256 and V/64 texel units.
- In one isolated 640×480×16 Wine run, DirectDraw reports RGB565 masks
  `f800/07e0/001f`. `FUN_00414d00` (RVA `0x14d00`) has a traced 2×2 picker
  resolve and a one-axis packed-pair branch. Other original display formats
  are unverified.
- The mode-1 loader generates four wheel groups, 64 vertices, and 52 faces.
  `FUN_00415ec0` selects the cap descriptor and writes UVs for an executable-
  owned 64×16 indexed texture at file offset 397432. The viewer reads it only
  after validating the pinned EXE hash. Live angles are not sampled by the
  viewer.

Picker geometry snapshots still have a buffer-lifecycle discrepancy: the
latest picker allocation has the expected `source vertices + 64` count and
matching face metadata, but its sampled source XYZ prefix does not match the
DAT triples. This is distinct from the started-race geometry matches above and
is not treated as wrong model selection. Native offsets, lighting, exact
quad/raster output, live flag semantics, exact DirectDraw/root-pixel
provenance, and full viewer-to-original image parity remain unresolved. Earlier
contact-point cylinders were viewer heuristics and are superseded by the
generated mode-1 wheel geometry. The dated sections below retain per-run RVAs,
hashes, evidence IDs, commands, and raw-evidence references.

Canonical inputs:

- `AsphaltDuell.exe` SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The files remain local under ignored `original/` and `extracted/` paths. The
canonical identities were checked with `sha256sum` in this work session and
match [ADR-0001](../../docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md).

## DAT bytes through native objects

| Source bytes or behavior | Native interpretation | Confidence and evidence boundary |
| --- | --- | --- |
| DAT IDs 253–356 | `FUN_0044ee10` (RVA `0x4ee10`) indexes an 8 × 13 model/variant table; `DAT_0046c990` supplies variant offsets and `DAT_0046c9c4` the resource IDs. | Observed in MCR-04 static evidence. Numeric variant correspondence across rows is not proof of shared named skins. |
| Mode-1 resource header, signed coordinate words, 32-byte face records, palette words, texture headers, and indexed sample bytes | `FUN_00417ae0` (RVA `0x17ae0`) advances the resource cursor and builds native arrays. The C++ parser preserves opaque bytes and exposes the same bounded layout. | Observed in the pinned executable; see [MCR-04](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md) and [the format specification](../../formats/ASPHALT-DUELL-MESH-PAYLOAD.md). |
| Texture sample byte `s` | Loader reads the palette word at `palette + 4*s`. The textured-face path reads that one-byte sample and then a 16-bit palette-ramp entry. | Lookup is observed in `FUN_00417ae0` and `FUN_004142e0`; the portable preparation rejects samples outside the decoded palette. |
| Face bytes `+8..+23` | `FUN_00416b40` copies four packed pairs to the internal face. `FUN_004142e0` reads each pair as two signed 16-bit coordinates. | Static code identifies them as texture coordinates: the low halfword supplies horizontal U at 1/256 texel; the high halfword supplies vertical V at 1/64 texel. The preview keeps the pairs unwrapped for interpolation. |
| Face bytes `+24..+26` | `FUN_00415550` (`0x15550`) truncates the three source bytes to the red, green, and blue channel widths obtained from DirectDraw. `FUN_00413e40` (`0x13e40`) multiplies these quantized values by the face level and packs them at the corresponding mask shifts for the flat-color path. | Channel order and integer operations are observed. The viewer uses the same order and operations after deriving a face level from its inferred light direction. |
| Palette words | `FUN_004153d0` (`0x153d0`) creates 32 intensity levels. Each source channel byte is multiplied by `level + 5`, divided by 36 with integer truncation, reduced to its DirectDraw width, and shifted into its mask. Source high/middle/low bytes map to red/green/blue. | The conversion is observed. The isolated Wine run reports RGB565 masks on the primary surface; this format is specific to that captured 640×480×16 environment. |
| Extra wheel-cap descriptor and pixels | `FUN_00416620` initializes the descriptor from the executable-owned block at VA `0x461078` (file offset `397432`): 64×16, opaque mask `0xfff`, 16 palette words, then 1024 indexed samples at file offset `397512`. `FUN_00415ec0` selects this descriptor and writes corners spanning the full texture; `FUN_004142e0` consumes those signed pairs with the same U/256 and V/64 address rule as body textures. | Descriptor/file mapping and selector/UV consumers are observed in the hash-pinned EXE. The viewer now reads and validates this region only when the executable hash matches, then binds the palette and samples as a separate texture layer. No executable bytes are copied into tracked files. |
| Face byte `+28` | `FUN_00417ae0` copies the byte into internal face `+0x2c`. `FUN_00413e40` treats it as signed: a negative selector or flagged backface takes the flat-color path; a zero prepared color word selects the textured path in `FUN_00413df0`. `FUN_004142e0` uses the selector to index a descriptor at `this + 0x50 + selector * 0x18`. | Source selector to descriptor binding is observed. All nonnegative selectors in the canonical 104 resources fit the texture table; `0xff` is the flat sentinel. The viewer uses this binding on the textured face path. |
| Post-texture byte per face | `FUN_00417ae0` copies the `face_count` bytes following the texture samples to native object `+0x4c`. `FUN_00416820` selects faces by equality against that byte; `FUN_00424a70` requests groups 1–9 and builds component subsets. | This group selector is distinct from the texture descriptor selector at face byte `+28`. `FUN_00413e40` also reads the byte's high nibble for a backface exception; canonical values are 0–4, so all high nibbles are zero. Group names and wheel binding remain unknown. |

`FUN_00413df0` (RVA `0x13df0`, Evidence
`ev_b966b91514eb2bfd05ffb2d1fccd63772898fef4e0ff3e668f9d02f34e6c6215`)
preprocesses faces through `FUN_00413e40` and dispatches on the resulting
16-bit face color at internal `face +0x24`: zero calls the textured scanline
path `FUN_004142e0`, and nonzero calls the flat-color path `FUN_004148e0`.
`FUN_00417ae0` (Evidence
`ev_44dd17e8b39b83030956646b00c61f64e66db15ae37e7b01103d7670ab1daafb`)
copies source face byte `+28` into internal `face +0x2c`. In `FUN_00413e40`
(Evidence `ev_ab79065a4f207ae3245179b2f06d43eec3f48675b0f650ef6a3e539cd44c39f2`),
a nonnegative selector on a front-facing canonical face leaves that dispatch
word zero. `FUN_004142e0` then uses the signed selector to locate the texture
descriptor at `this + 0x50 + selector * 0x18`. A negative selector takes the
flat path. Backfaces without the high-nibble face flag are rejected during
preprocessing; if that flag is present, the face is retained and uses flat
color. The canonical 104-resource corpus has no such flags. The viewer now
maps the source selector to that descriptor table and retains the flat branch
for signed-negative selectors.

`FUN_004142e0` (RVA `0x142e0`, fresh pseudocode Evidence
`ev_4c6c23f3926bf5194490629c6b1ae87b5f4bd47e433c81a5142dad0564aa24d7` and
instruction Evidence
`ev_36db83f834eac8ecadabecc345778a2b87c7693116a694e82b55b66608bde9bb`)
builds an integer scanline edge walker from projected vertex x at `+0x0c`,
signed integer y at `+0x18`, and signed per-corner U/V pairs at face
`+0x14/+0x16`. Horizontal edges are skipped. Each remaining edge is ordered
from its minimum-y endpoint and computes x, U, and V increments with signed x86
`IDIV` at VA `0x41435f`, `0x414384`, `0x4143b0`, `0x4143d7`, and `0x4143e9`;
those quotients truncate toward zero. The edge is active for `abs(dy)` rows, so
coverage is top-inclusive and bottom-exclusive. Its fixed-point x and packed UV
accumulators advance once per scanline.

The row path uses arithmetic `SAR 16` at VA `0x414699` and `0x4146a3` on the
16.16 edge x values to obtain integer endpoints, then draws only when left x is
less than right x. This rounds fractional x downward, including negative
values. Visible y is clipped to `[0, this+0x290)` and x to
`[0, this+0x294)`. When the left edge is negative, the U/V accumulator is
advanced by the horizontal step before x is clamped to zero. The horizontal
U/V steps are also signed `IDIV` quotients at VA `0x4146cb` and `0x4146df`,
computed using `right_x - left_x`; the pixel loop writes `[left_x, right_x)`
and advances the packed U/V value once per sample. It writes the selected
16-bit palette-ramp word at VA `0x414819`. No alpha blend is visible in this
path.

The span is further intersected with a renderer-owned row-run table at
`this+0x29c`; VA `0x414725`–`0x414733` selects its row using the mode-2 row
shift. The table carries run endpoints and per-run flags. VA `0x41476e` tests
those flags against `this+0x2a4`; matching bits suppress that run's writes,
while the low flag bit selects one of two palette-ramp bases at `0x414791`–
`0x41479b`.

The row-run producer is now traced through the scene submission path. In
`FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_529e3c526dc007de375cec9e937fe3107f59b99a2ab0fc7eee549d9a3c85406f`),
the view's projected region is passed to `FUN_0044c0c0` (RVA `0x4c0c0`,
Evidence `ev_59b343d21f33015036e784c37a1a5cb249c1fa66c32fe5da4890b54f0d3ad0c5`)
to build row run endpoints and flags from a shared view visibility map. The
same projected vehicle is then passed through `FUN_00413700` and submitted to
`FUN_004137a0` (RVA `0x137a0`, Evidence
`ev_e272f54c5121b82fb4b6b6dd50ce3011e00b70113ab5e17d4e89ab823d08762d`).
That setup stores pointers to the row-record and per-row run-word-count arrays
at `this+0x29c/+0x2a0`, selects a 4-or-6 flag mask at `this+0x2a4` from the
submitted group byte, scales and offsets the spans for renderer modes 0 and 2,
then calls `FUN_00413df0`.
`FUN_00413df0` (Evidence
`ev_0c4595a095947ec7163c235d58025d15d230825e801b264a35247111499ba885`)
prepares face shading and dispatches textured faces to `FUN_004142e0` and flat
faces to `FUN_004148e0`. For renderer modes 1 or 2, the caller subsequently
resolves the intermediate buffer through `FUN_00414d00` or `FUN_00415020`.
The code establishes how visibility runs and group masks reach the pixel loop.
The grid-code expansion and packed-span fields are statically resolved below;
the live visibility-map selection and group-mask value remain unobserved.
The portable walker implements geometric edge/span coverage and UV stepping;
it does not reproduce this per-view row-table filtering or the native
DirectDraw destination writes.

A fresh Ghidra pseudocode read of `FUN_0044c0c0` (RVA `0x4c0c0`, Evidence
`ev_ac3b31668d896e68efc58db8622fefe623402b073791d17323a16636eb9c2d5c`)
confirms the bounded grid-to-row-run transform. It floor-divides signed input
coordinates into 32-pixel tiles, clips tile columns with object fields
`+0x27c4/+0x27c8`, maps tile rows from `+0x27cc` with the separate upper bound
at `+0x27d0`, and indexes the cell table at `+0x27b0` using stride `+0x27d4`.
Cells with code `-1` use three-byte spans referenced through `+0x27b4`: the
first byte chooses a row within the tile, the next packs a five-bit left
coordinate and three-bit run code, and the last packs a seven-bit right
coordinate with its high bit terminating the list. Other nonzero tile codes
cover all 32 rows and the full tile width. The builder writes ordered
left/right/code triples and inserts code-zero gaps. Its scene caller passes a
`0x180`-word run buffer, allowing 128 triples per row.

The grid's loader path is also bounded. `FUN_0041dd00` loads a selected data
block, passes it to `FUN_0044c6f0` for the native object at `+0x44c0`, then
continues object setup. `FUN_00421f10` stores the selected ID from its input
record's `+0x364` field into `this+0x414b0` before calling that loader
(Evidence `ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`;
loader Evidence `ev_95c398843afa98951b069b860197b294d1a5415d7cf81fb3c6c414a03b9f6b96`).
The state dispatcher `FUN_0041ac40` calls `FUN_00421f10` for state values 1,
5, and 6 (call at VA `0x41af0a`; Evidence
`ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`).
Its argument is a prepared state record rather than an immediate resource
literal. A fresh six-record Ghidra export is
`analysis/raw/evidence-bundles/mcr06/mcr06-row-run-dispatch-20261102-v1.json`.
This narrows the map-selection path but does not reveal the record's runtime
selector pair or the loaded grid contents. The state pair's static initializer
is (0,0), which maps to resource ID 0; that default does not identify the ID
selected at a later captured frame.

## 2026-11-02 update: trace the table-backed row-run selector

The remaining static selector source is now bounded against canonical EXE
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_0044ed60` (RVA `0x4ed60`, pseudocode Evidence
`ev_f5a09f6503ca2a790b6a8ecfca55fc6c5f48e2f248ccfd16746e7e806b0e784b`) is a
table lookup, with `FUN_0041ac40` as its only resolved direct caller (caller
Evidence `ev_d3a4666c75f6761b44bb0c108094d0c4c6704efa26a0b50b4f9281830e77baaa`).
`FUN_0041ac40` (RVA `0x1ac40`) calls it at VA `0x41addb` (RVA `0x1addb`) with
the current `this+0x3054` and `this+0x3058` values, then stores the returned
dword beside the copied eight-record array (assembly Evidence
`ev_c05b16229c8325423312af8135468924740dd5916937f8d14a136591e3cadd86`).
That dword is the first trailer field read at `param_1+0x364` by
`FUN_00421f10` (RVA `0x21f10`), at VA `0x422074` (RVA `0x22074`, assembly
Evidence `ev_8b4358d1506d571b9392b7e48dba7e938f1db4e94edf9ea7c967c4534ba2c219`);
the handler passes it to `FUN_0041dd00` (RVA `0x1dd00`) as the resource ID.
The trailer follows the count and eight 108-byte records, rather than being a
field in one of those records.

The helper returns the first dword at
`0x46cbb8 + (param_2 + param_1 * 10) * 0x0c`, or at
`0x46cf78 + param_2 * 0x0c` when `param_1 == -1`. Reading the 1,080 initialized
table bytes (Evidence
`ev_16a033388f3143d94456f2828b2d4d8391ea89db2cd8b63916b7f11d202fd572`)
shows first-column IDs 0–39 for `param_1` 0–7, five IDs repeated twice per
10-value row, and IDs 41–50 for row 8 / the `-1` base. The initializer
`FUN_00418c10` (RVA `0x18c10`) sets both selector fields to zero at VAs
`0x418c61` and
`0x418c67` (assembly Evidence
`ev_e92e87b0badc3083ffb4bea7ba469d5d5fc78471b66226ceed9c57e23e0915be`), so
the initial pair maps to ID 0. This is a static default, not an observed
picker-frame value.

`FUN_00419580` (RVA `0x19580`) advances `this+0x3058` on its state-1/state-5
update path; when it reaches 10, it increments `this+0x3054` and resets
`this+0x3058` to zero (assembly Evidence
`ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae`).
This establishes a dynamic selector source and update pattern. It does not
identify the selected resource's contents as a visibility map, reveal the pair
at a captured frame, or decode any grid cells. The full 104-row matrix
therefore remains `NOT_APPLIED` for native visibility masks and
`NOT_COMPARED` for original-image parity. The 13-record, zero-unknown export is
`analysis/raw/evidence-bundles/mcr06/mcr06-row-run-selector-table-20261102-v1.json`.

`build_native_visibility_runs()` now ports this grid expansion as a
graphics-free helper over a bounded, already-decoded grid view. Regression
vectors cover adjacent full tiles, packed spans and gaps, signed tile origins,
offset clipping, capacity overflow, and malformed span lists. It does not
decode the native object's grid or connect its run flags to the vehicle
viewer. The 104-resource render pipeline therefore remains independent of
these helper tests, and no visibility or reference-comparison stage changes
from `NOT_COMPARED`.

At VA `0x4147d7..0x41480d`, the indexed address is
`(((V >> 6) & 0xff) << 6 | ((U >> 8) & 0x3f)) & (opaque_word >> 2)`. U and V
are signed shorts scaled by 1/256 and 1/64 texel. Canonical textures are 64
pixels wide and power-of-two high; the opaque word is `4 * width * height - 1`,
so the mask wraps the linear row-major sample index. The viewer now has an
optional CPU preview using the integer edge/span and packed-UV walker. It first
projects vertices through the viewer's floating-point camera and truncates
them into the helper's 16.16 x and integer y inputs, then resolves coverage
with a viewer depth buffer and uploads the color image to OpenGL. This applies
the recovered raster arithmetic but does not establish native projection,
row-run, depth, lighting, or DirectDraw parity. Regression vectors and a fresh
104-resource render batch pass; matched original-frame coverage and UV
comparison remain open. The fresh hash-bound pseudocode and assembly bundle is
`analysis/raw/evidence-bundles/mcr06/mcr06-projected-face-scanline-20261102-v1.json`.

## Projected face geometry and frame consumers

The face path is now traced from source vertices to the pixel loop in the
hash-pinned executable. `FUN_00413a60` (RVA `0x13a60`, Ghidra Evidence
`ev_6f21fa503c119d3ab748c37ae3c20cc4ab2ef986f11c8111e4a08d77f2f1779d`)
transforms each 0x1c-byte vertex record and computes projected bounds.
`FUN_00413700` (RVA `0x13700`, Evidence
`ev_348719ad41b028be4dc64836b21608063a8714d57826d415cb0ea2d4a09e30e2`)
invokes that transform and clips the result through `FUN_004156c0`;
`FUN_004137a0` (RVA `0x137a0`, Evidence
`ev_41e6790e25c3d7ece81405a1c68511b861baaa292d201abafa26c69844193f19`)
passes the projected vertex and face arrays to `FUN_00413df0`. There,
`FUN_00413e40` prepares each face and `FUN_004142e0` handles a zero prepared
face-color word. In the sampler, the four face corner indices select projected
vertex records; the raster loop reads x at vertex `+0x0c` and integer y at
`+0x18`, while the corner pairs at face `+0x14/+0x16` provide signed UV values
used to seed and step the span. The signed selector at face `+0x2c` selects the
0x18-byte texture descriptor. Evidence for dispatch and sampling is
`ev_ba4e2317376347d292eb7d3889f1444b1b4ac42b04714d0b16a422644bb0e83f` and
`ev_c0bad10d7faa55714f28a0443016c0f6e10427fb70403ee77759c2826340076c`.
The sampler writes 16-bit palette-ramp values to the renderer's scanline
buffer; it does not expose the final DirectDraw surface pointer by itself.

A fresh Ghidra cross-check against the same EXE hash now records the
vertex-to-pixel boundary at instruction level. `FUN_00413700` (RVA `0x13700`,
pseudocode Evidence `ev_796bf19cd1405eaba423949d9735f6e1f84881613ab434eddb05cc99244b479f`,
assembly Evidence `ev_56c36ddf5b9368ee7eefe3b729fcee215b977682e60b2d490d2e5cc4c5b88d0d`)
passes the vertex pointer/count from object `+0x40/+0x48` to
`FUN_00413a60` at VA `0x413746`, then calls the rectangle clipper
`FUN_004156c0` at `0x41374d`. `FUN_00413a60` (RVA `0x13a60`, pseudocode
Evidence `ev_91245fdd6828efdb1d703de65bf736fdaf9a56e585099af8eb38652a06e04af8`,
assembly Evidence `ev_dfa4bfe408c803c61f48620de79f3e70aa247124a39dd31921930adf38d24bac`)
steps 0x1c-byte records. It reads source XYZ at record offsets `+0/+4/+8`
and writes transformed fixed-point X/Y/Z at `+0x0c/+0x10/+0x14` (for example,
matrix products and stores at VAs `0x413b78`–`0x413bec`). In this call the
signed group field at `+0x1a` selects a transform. After min/max accumulation,
the body normalizes X from the rounded minimum and Y from the rounded maximum
at `0x413d70`–`0x413d81`; the final bounds are stored at object
`+0x144/+0x148/+0x150/+0x154`. The pcode preserves a word-level rounding
path; the viewer's floating-point camera does not reproduce its 8.8 matrix
coefficient quantization.

The corner and destination endpoints are independently present in the fresh
`FUN_004142e0` assembly Evidence
`ev_a5bd77d91b8eae4ae56c207ad13634f7670e339b9aa6f683dc5b4cd94f8077d7`.
Its corner loop follows the prepared face's vertex pointers and the paired
signed UV words; it binds the signed material selector through the 0x18-byte
descriptor table. The row destination is formed from object `+0x14c`, row
pitch `+0x28c`, and two bytes per pixel at `0x4144aa`–`0x4144bf`. At
`0x41476e` it tests each row-run flag against the live view mask, computes the
UV sample and palette-ramp lookup in the pixel loop, and stores the 16-bit
result at `0x414819`. The group-zero scene path binds its locked DirectDraw
pointer to `+0x14c` only when renderer mode is zero, as traced below. Thus the
static chain now reaches the final pixel store. The active-race Micro sample
below observes mode 1, mask `0x6`, 30 readable rows, and no suppressed runs.
The course-visibility map input and a matched native pixel viewport remain
unobserved.

The picker consumer path now closes that gap. Its setup at VA `0x401c28`
loads the buffer pointer from picker `this + 0x1844`; at `0x401c3f` it sets
projection mode 2. `FUN_00413450` stores that mode at preview `+0x174` and,
for a nonzero mode, stores its buffer argument at preview `+0x14c`
(`ev_8ebbdeff2b4a759a2e943b52179f728bc312e9a9c7e1c85ce88d5c6fb90689e7`,
`ev_0e08458c92f864deb04351b3e9c9a7c62c6dc39b75ebc5d3839ec5ba211b1eeb`,
`ev_43469902f136b381b74d3f0bc772b92a97f3349bf992a17180c18c1fdba27b43`).
`FUN_004137a0` doubles projected coordinates for mode 2, renders the faces,
then calls `FUN_00414d00` when the final flag is zero
(`ev_41e6790e25c3d7ece81405a1c68511b861baaa292d201abafa26c69844193f19`).

At VA `0x40229f`–`0x4022a5`, the picker callback calls
`FUN_00441470` on the DirectDraw context. The lock wrapper returns the pixel
pointer and half-pitch. The callback computes the destination inside the
locked surface and stores it in the selected preview object at `+0`, with the
half-pitch at `+0x14`
(`ev_c1b6baff2e54b86340903fba1a3a07e0c94968ae90564dcf6ab49bc0a5c995dc`,
`ev_1821b504910e80a75dd8a10cbfe61aeeae5652e4bc4d1feb05da350e2567b4c8`,
`ev_e2fe2ef46fdf4449cfb31446f065a2f2857beb1881e6dcce5bb7497838fdfa51`).
At `0x402329` and `0x40235e`, it calls `FUN_00413700` and `FUN_004137a0`
with that same selected preview object
(`ev_53945ecaab341d265477e2718ff4ff143b9dd30bb04409e5adc00317fb9a8a94`,
`ev_83cd40be99e39d9a1574d178570ad4b5f816b93f18a5c8cffffa42814c935d73`).
The conditional write at `0x4022fd` does not replace `+0x14c` for this
mode-2 preview; the projected faces go to the configured intermediate buffer.

`FUN_00414d00` then reads source words from preview `+0x14c` and writes to the
locked target at preview `+0`. For mode 2 it reduces the source width and
height by two, averages each 2x2 group in the DirectDraw RGB masks, substitutes
the existing destination pixel for any zero subsample, and leaves a pixel
untouched when all four source samples are zero
(`ev_5fdc3fa7108670b2ec9ee9d6b1fe5fa243253e726a2d13cac7bdf18125fea2bd`).
This establishes a separate supersampled buffer and its resolve into the
locked surface for the picker path; it disproves a direct alias for that path.
The platform-independent `resolve_native_2x_rgb16()` implements the bounded
mask average and zero-sample behavior. It is covered by `vehicle-render-data`
regressions; the OpenGL viewer does not yet use this helper as its draw target,
so the helper does not imply output parity. The new hash-bound Ghidra export is
`analysis/raw/evidence-bundles/mcr06/mcr06-main-view-directdraw-20261102-v3.json`
(117 records, zero unknowns), including the main-view buffer binding and
component activation follow-up.

The frame coordinator `FUN_004215c0` (RVA `0x215c0`, fresh Evidence
`ev_63c8594e41163f1e4dc8c6ea4e86cfb0e507bd5bcbf8ad67172750f0e1ffa434`)
prepares render queues and calls `FUN_00423c50` for each view. After those
passes it calls `FUN_0043c390` (RVA `0x3c390`, Evidence
`ev_437bf2bd72aacd8acdea14f90a027111e98871ed94ed19dc603d51614006fff8`), then
`FUN_00441650` to present the frame. `FUN_0043c390` is a separate post-view
surface-composition pass: it calls `FUN_00441470`
(`ev_4724a8b96f5dc08173d9f857bc161e1e8bd0805bc680e4f46e85d9ec7524a8b0`),
which reaches `FUN_004413a0` (RVA `0x413a0`, Evidence
`ev_8c2b8b10ff83b30e2f45810b300e00caed4b7146d58e98a02e034dfcfb672f39`).
That function calls the surface vtable slot `+0x64` with a `0x7c`-byte
surface descriptor and flags `0x801`, then returns the locked pixel pointer
and half-pitch. `FUN_0043c390` dispatches additional surface draws through
that pointer (fresh pcode Evidence
`ev_a9925cbd6dc54ee5a2a26b3121ef8fb6baf30907af7e1e5f46538ee52664eb31`;
`FUN_00441470` body Evidence
`ev_8d7f1d447a158dee205df7840603beadd641bfee57598940a63b52557b29f208`).
`FUN_00441680` (Evidence
`ev_0566c19f93480c8982b035c91478137539ce95c63ab6791e3d475ff014ffc3e8`)
calls vtable slot `+0x80` to unlock; `FUN_00441650` calls slot `+0x2c` with
`(NULL, 1)` to flip. The post-view composition lock is distinct from the
per-view projected-mesh lock described below. The picker-specific mode-2
callback and its
`FUN_00414d00` resolve are described above. The main-view lock target is now
joined to the projected pixel consumer for renderer entries in mode 0:
`FUN_004215c0` calls `FUN_00441710` at VA `0x4217df` and passes its per-view
outputs to `FUN_00423c50` at VA `0x421880`; the same frame then unlocks at
`0x4218c8` and flips at `0x42190e` (body Evidence
`ev_14d228ca4e6502b423204254e9ebddbcdd7bb34a503dcb32bcc2cdcba72eb735`,
call-reference Evidence `ev_45c4fa763784fcf113ac3b40273e7398f50130c7b9d5fa72cdb5cc0f826f7933`).
`FUN_00441710` calls `FUN_004413a0` at VA `0x44172d` (body Evidence
`ev_9fe633a7b6322b8a0f2d3c9c4ec8fbdfc8969b51a4bbe0b464bd17b907823614`,
call-reference Evidence `ev_33392ed91e2e614df64adabf582341523c72dae950a66c90101d8f92572cb52e`).
The wrapper
`FUN_004413a0` calls the surface method at vtable slot `+0x64` with the
`0x7c`-byte descriptor and `0x801` flags, then returns the locked pixel
pointer and half-pitch (`ev_1785941200998ff58f507cdf1c11533c40206099c93472be3072cd1157764dbd`).
In the projected scene-list path, `FUN_00423c50` stores these values at
renderer `+0` and `+0x14`; when renderer mode `+0x174` is zero, it also binds
the pixel pointer at `+0x14c`
(`ev_a5d1542ea6379b03fbe0a6afd25b4990e25d13bbc8040e9fcae64c5a8eb2d59c`).
That projected-face branch calls `FUN_004137a0` at VA `0x424083`
(`ev_a4c7f916cbf64a51288b95078b075ced7a2dc5613b7ac02aa9529807e855f169`).
`FUN_004156c0` sets row pitch `+0x28c` from `+0x14` in mode 0, while nonzero
modes use the intermediate buffer width
(`ev_ab870f64d5a957c8e0b731528bf9b64949a6221713a63a54d568565b9e97d3bf`).
The textured scanline routine `FUN_004142e0` addresses rows from
`+0x14c + y * +0x28c * 2` and applies the face's texture descriptor, signed
UV pairs, and selector (`ev_d1ba01b1ad233fa83443007be7004f6765e6fb366d29e3ffe45245a7a7fc896f`).
`FUN_00413df0` dispatches textured faces to it at VA `0x413e24`
(`ev_06eaef5b638a9be608c50aa28b3f1bd109995ea9f59e91fe5790f59ad4c4ab10`).
`FUN_004137a0` (RVA `0x137a0`) calls `FUN_00414d00` at VA `0x4138bd` only
for nonzero modes; mode 0 therefore writes projected spans directly to the
locked surface (body Evidence
`ev_3e40e28df15466e61bc8a4331153ae95a4e7d64a83db0ee0ce407d12e491aa85`,
call-reference Evidence `ev_5d8342d6f841045c9f7601d324e6f1e1ecd3620e24de21a4abf4cf0a4c1ebaf3`). This establishes the
mode-0 composition path. The active-race Micro memory sample below observes
mode 1 for one normal vehicle renderer; it does not capture the state that
selected that mode or establish every vehicle pass's mode. Queue type 0 uses
projected meshes; queue type 1 uses a separate clipped 16-bit bitmap path.

A fresh read against the same executable hash independently confirms the
mode-dependent details in `FUN_004137a0` (RVA `0x137a0`, Evidence
`ev_39e87e8563ff600443256682bfa6f46645160ecb339d66ed7864392d57d2e454`).
Mode 0 leaves the projected coordinates unscaled and does not call a resolve
routine. Nonzero modes double the projected corner coordinates around the
stored center; mode 2 also halves the processed line count and calls
`FUN_00414d00` when the final flag is clear. The fresh sampler body
(`FUN_004142e0`, RVA `0x142e0`, Evidence
`ev_9777ab29fda800994611ba01a19af70aeb6dbc6657a4048fd8d01b3327297a9a`)
confirms that its row destination is `+0x14c + y * +0x28c * 2`, that the
signed face selector indexes descriptors at `+0x50 + selector * 0x18`, and
that each scanline sample reads one indexed texture byte followed by one
16-bit color-ramp value. This corroborates the earlier corner-index and UV
trace; the newer assembly record below resolves the integer edge/span rules,
while native-equivalent rendering and matched-frame comparison remain open.

The conversion helpers were also reread from the pinned image:
`FUN_004153d0` (RVA `0x153d0`, Evidence
`ev_be3b1af6cbc4d617c8901e3e3fcc3697d569dd45602a139f82cfbe2d78059b9a`)
builds 32 ramp levels using integer `(channel * (level + 5)) / 36` before
mask-width reduction and shifting. `FUN_00415550` (RVA `0x15550`, Evidence
`ev_63883dc02ba9d0dab3ed05bf586b981d24eea9217592f1d1b2e46a6b94d69a00`)
reduces each face color byte to the channel width. A fresh read of
`FUN_00414d00` (RVA `0x14d00`, Evidence
`ev_ad7311e1c7c92c0d20112a0512fc92966fc6bb8f0a531c5b11fc759643501eea`)
confirms separate one-axis and 2x2 masked-sample resolves. Its `param_1[0x5d]`
condition addresses the renderer's dword field at object `+0x174`: mode 1 uses
the one-axis branch, while mode 2 uses the 2x2 branch. `FUN_00413450` stores the
projection mode at `+0x174`, and the picker explicitly configures mode 2, so
the picker resolve is the 2x2 case. In mode 1, the resolver reads one packed
32-bit word per target pixel, takes its low and high 16-bit samples, substitutes
the current destination for either zero sample, and averages the two
channel-masked values. A zero packed word leaves the target unchanged. The
2x2 branch averages four packed 16-bit samples for each target pixel with the
same zero-coverage rule. The portable `resolve_native_2x1_rgb16()` and
`resolve_native_2x_rgb16()` helpers cover those two observed arithmetic
branches with RGB565 regression vectors. The one-axis helper uses the native
loop's packed-word width (one target pixel per word), not an inferred
odd-width source extent. The optional integer scanline preview now writes its
supersamples through the observed RGB565 masks and calls the 2x2 helper before
expanding the resolved pixels for OpenGL upload. This exercises the picker
resolve arithmetic, but its input projection, row-run masks, underlay image,
lighting and runtime variant still do not match a captured original frame.
The normal view's configured mode at runtime and other DirectDraw formats
remain unverified.

### Picker selection and thumbnail draw path

The picker control path is now tied to the projected-face renderer. The
following callback bodies were decoded directly from the pinned executable;
Ghidra did not define separate function boundaries for the bodies at
`0x401bc0`, `0x401ea0`, and `0x402190`, so the VA/RVA ranges below refer to
manual disassembly, not recovered source functions. Raw Ghidra memory evidence
for the bytes is `ev_d8f2e55a65eb79f3f4e2f39bcb06fb95924f3b5c2963856925fb07a34e058f0a`
and `ev_f868a1cf3db49c56681ba1eea3e67f6362be520ebf12a4448ae4763068ecdca7`;
both are bound to the EXE hash above.

At VA `0x401bc0` (RVA `0x1bc0`), the setup routine allocates eight preview
objects at `this + 0x1894` with stride `0x2e8`, loads model resources through
`FUN_0044ee10`, builds each model with `FUN_00413450`, and loads its DAT
payload. It initializes `this + 0x1824` to 90 and restores the selected model
row into `this + 0x1820`, defaulting `-1` to row 0. The configured projection
block passed at VA `0x401d8a` includes projection type 2, `-0.7853982` rad
(-45°), `-1.2217305` rad (-70°), 25, 0, and 0.7, together with values read
from the preview rectangle and renderer state. This is picker-specific setup;
the shared scene-view camera traced earlier is a separate path. The exact
parameter block is consumed by `FUN_00413450` (Evidence
`ev_2bd2566fdc654a8b0dfeb40d97b11f962fedb9d4e29391abb38792094c68f3cc`): it
applies the two matrix rotations through `FUN_004252c0` (Evidence
`ev_b05a45a794c0ae31f5b13524901a47b61284c52a2b9b75447719a2e630633903`) and,
for projection type 2, passes scale values `(50, 45, 25)` to `FUN_00425200` (Evidence
`ev_b32409d13b2ae0d78befbde5305c93a5901a6cf3c74e4fad64509ea851b8f14b`). The
remaining configuration fields and lighting path are not yet matched against
output pixels.

The setup loop's model/variant call arguments are also traced in the same
hash-bound memory evidence. At VA `0x401d44`–`0x401d64` (RVA
`0x1d44`–`0x1d64`), it reads an index from `this + 0x16cc`, a pointer from
`this + 0x16c8`, then loads a 32-bit value from
`pointer + 108 * index + 0x10`. It pushes that value with the current row in
`ebx` and calls `FUN_0044ee10`. The mapper's observed argument order makes the
loaded value the variant argument. This locates the runtime selection source;
the value stored there during the isolated captures, and the data structure's
higher-level meaning, remain unobserved. The bytes are in Evidence
`ev_d8f2e55a65eb79f3f4e2f39bcb06fb95924f3b5c2963856925fb07a34e058f0a`, and
`FUN_0044ee10`'s row/variant mapping is in Evidence
`ev_42595f8b4e83779a493d884add243dce604d31df0f16c1c1ad33af250ceb0cc4`.

The pinned executable also contains a conditional variant-8 fallback in its
profile/config setup. `FUN_00419000` (RVA `0x19000`, Evidence
`ev_65c741ed591dea138904e7ba4358e6b764ef44d5a810c56cfc16552a61c4d46c`)
passes an eight-row, `0x6c`-stride table to `FUN_0042e2b0` (RVA `0x2e2b0`,
Evidence `ev_69ffa4cefa34d0d4d270f453fb22b22d8e1475adf9de821dac876b91a2be9b9a`).
For each row with model ID other than `-1`, that function copies the selected
model descriptor with `FUN_004401b0` (RVA `0x401b0`, Evidence
`ev_896d7e7d211428b185457186bd795a8fd2bcd9bf538fc558eee6f9f78bec8cb1`). If
the copied descriptor byte at `+0x81` is `-1`, it stores variant `8` at row
`+0x10`; otherwise it stores the copied byte. This is an observed fallback
for active rows in that setup path, not proof that the picker used variant 8
during a particular capture.

The picker setup at `FUN_0041cd70` (RVA `0x1cd70`, Evidence
`ev_10d1ffc2f651eb77f829bcf3ccd72e99a56384252ee3a0e7f80a0dfe346c12e9`)
loads a data pointer through `FUN_004481f0` (RVA `0x481f0`, Evidence
`ev_3f5637253a55b9435589680ee2b758c287c927177ce46a8c3a36394e69ee291f`) and
passes it to `FUN_004017b0` (RVA `0x017b0`, Evidence
`ev_66771bca257b227fa921d3ba522fe734ab7e8bfb09b515018b45baeafc165471`),
which stores it at the picker object's `+0x16c8`. Pointer identity between
this picker table and the normalized table passed by `FUN_00419000` has not
been established. The live value at the picker call site remains unread.
The new static records are preserved in the ignored hash-bound bundle
`analysis/raw/evidence-bundles/mcr06/mcr06-appearance-followup-20261101-v7.json`
(72 records, zero unknowns).

At VA `0x401ea0` (RVA `0x1ea0`), control ID `0x444` decrements the row and
wraps below 0 to 7; `0x445` increments and wraps 8 to 0. Both update
`this + 0x1820`, refresh control `0x55e`, and call `FUN_00402590`. That updater
looks up text ID `row + 0xb0` through `FUN_00426c70` and writes control
`0x53a` (pseudocode Evidence `ev_d48b6f11276fd68a21779a82485bd79d0dcea8e234837cd4f773162f45fe51bc`).
The eight-entry table at `0x469bd8` (Evidence
`ev_68485a5d7739183a713c7784ceeb9a3bb7e956803891b6fcb0b96bb23d6ee112`)
maps each `row + 0xb0` text ID to its German picker label:

| Model row | Text ID | German string VA | Captured picker label | Default DAT ID |
| ---: | ---: | ---: | --- | ---: |
| 0 | `0xb0` | `0x46b17c` | `Micro` | 266 |
| 1 | `0xb1` | `0x46b12c` | `Kleinwagen` | 279 |
| 2 | `0xb2` | `0x46b0a4` | `Straßenkreuzer` | 253 |
| 3 | `0xb3` | `0x46b060` | `Kleinlaster` | 292 |
| 4 | `0xb4` | `0x46affc` | `Transporter` | 305 |
| 5 | `0xb5` | `0x46afbc` | `Multi` | 344 |
| 6 | `0xb6` | `0x46af7c` | `Meloreas` | 318 |
| 7 | `0xb7` | `0x46af38` | `Hengst` | 331 |

Isolated screenshots now show all eight labels. For rows 2–5, the captured
control logs record two, three, four, and five right-arrow events from the
`Micro` state, respectively; rows 6 and 7 show six and seven. Each label
matches the initialized text-table entry for the row derived from that control
sequence. This joins the picker control path to every row label but does not
read the live selection field or committed variant from process memory.

The draw callback begins at VA `0x402190` (RVA `0x2190`). It finds image
control `0x51f`, reads its rectangle, selects the preview object using
`this + 0x1894 + row * 0x2e8`, and applies the current angle from
`this + 0x1824`. The update callback at VA `0x402170` adds 2° before virtual
dispatch. It calls `FUN_00416e60` (rotation Evidence
`ev_24dad0c869efd70d074522a6f391c156811d8c5ac75efcc8a7bdb7f80671ec79`) for
the selected preview transform; that path uses matrix multiplication helper
`FUN_00425560` (Evidence
`ev_5a55b41daaa4116d64e780e349e04efbb7f04875264a87b3ff57cfbff2d89452`). It
prepares the
DirectDraw context at `DAT_0046f164 + 0xbfb8`, then calls `FUN_00413700` for
projected bounds and `FUN_004137a0` for the projected-face scan. Their pcode
Evidence is `ev_9c66593c4204eb98cfd05c1f3bd6c266f2de63f3df83a4f661f49f93a3233240`
and `ev_50dbfacf455921d97b5a67b17732cf621ba11493662bf118968a8ab9a3d638d4`.
The callback then calls `FUN_00441680` (Unlock wrapper Evidence
`ev_0566c19f93480c8982b035c91478137539ce95c63ab6791e3d475ff014ffc3e8`) on
the same DirectDraw context and updates the picker controls. This establishes
the selector-to-preview-to-face render chain. The callback locks the display
surface, stores the selected rectangle's target pointer and half-pitch in the
preview object, then renders through that same object. For picker projection
mode 2, `FUN_00413450` keeps the configured intermediate buffer at `+0x14c`;
`FUN_004142e0` writes scanline samples there. After face rendering,
`FUN_00414d00` resolves that buffer into the locked surface at object `+0`.
This is a separate-buffer composition path, not a direct pointer alias.

The per-frame picker angle input is also traced from the raw code bytes. At
VA `0x4021d4` (RVA `0x21d4`), the callback reads degrees from picker
`this + 0x1824`; instructions `0x4021df`–`0x4021e0` divide by 360 and retain
the signed remainder. The value is converted to radians with the float at VA
`0x45c340` (`0.017453292` radians per degree) at `0x4021f9`–`0x40220a`, then
passed at `0x40220d` to `FUN_00416e60` (RVA `0x16e60`, Evidence
`ev_033d69109fbeaffc4ba9a5fd55a66d167ec1dd28741237e52f247142ea621879`).
The other two rotation arguments are zero, so the callback's per-frame angle
rotates about the source z axis before the preview matrix is combined with the
configured picker transform. Setup stores the initial value 90 at VA
`0x401df2` (RVA `0x1df2`), and the update callback adds 2 degrees; neither
static fact identifies the value at the instant of the captured screenshots.
The raw instruction record is `ev_f868a1cf3db49c56681ba1eea3e67f6362be520ebf12a4448ae4763068ecdca7`,
bound to the EXE SHA-256 above.

These observations establish the model row, a rotating thumbnail renderer,
the static source of the variant argument, and a separate conditional variant-8
fallback. They do not establish the picker table's pointer identity or its
runtime value in the captured state. The current variant-8 DAT assignments
remain visual candidates until the selected runtime resource is read or
compared with a matched frame.

### Picker body transform used for review renders

The pinned body transform is now reconstructed separately from the still-open
screen projection. `FUN_00413450` (RVA `0x13450`, fresh Evidence
`ev_4a96e859a6091c3d7394fecec919fbc0a73cec0e52711c33ab46fb1329144096`)
builds a setup matrix by applying Z `-0.785398185` and X `-1.221729994`
radians, copies that matrix to `+0x1c4`, then scales the same matrix by
`(50, 45, 25)` into `+0x184`. The scale call does not reset the matrix, so the
setup rotations remain in `+0x184`. `FUN_004252c0` (Evidence
`ev_b05a45a794c0ae31f5b13524901a47b61284c52a2b9b75447719a2e630633903`)
and `FUN_00425200` (Evidence
`ev_b32409d13b2ae0d78befbde5305c93a5901a6cf3c74e4fad64509ea851b8f14b`)
provide the observed row-major axis rotations and row scaling.

`FUN_00416e60` (RVA `0x16e60`, Evidence
`ev_8e4fd0b3542ab119bc19a9bf89be42fda87ef7b2ae18cbed3eeed117107bbc1e`)
builds the dynamic Z-angle matrix. `FUN_00425560` (Evidence
`ev_5a55b41daaa4116d64e780e349e04efbb7f04875264a87b3ff57cfbff2d89452`)
combines it with `+0x184` into `+0x204`; reading its row-major loop gives the
composition `+0x184 * dynamic`. For vertex group zero,
`FUN_00416470` (Evidence
`ev_1cc51ef6d6702894397a24790bed0bb0380166605de30f009855d6777217f292`)
copies `+0x204` and performs the observed 8.8 coefficient conversion.
The caller bytes at VA `0x401c28` (RVA `0x1c28`), retained in Evidence
`ev_71ad8287b0f73f9f8fc17844bc46b7ab696d410c71bf6b52d0419868ad28c32b`,
show the picker passing projection mode 2 to `FUN_00413700` (RVA `0x13700`,
Evidence `ev_2e734dfbef81822c8bb706f247bb59ff8d384f25f5ce2358f3bd27928293c008`).
That routine calls `FUN_00413a60` (RVA `0x13a60`, Evidence
`ev_8a6c99d4efe2a37221e0802a12c19663ee5c377ab2d922c7601496f46554af7a`)
with its final transform flag set to 1. The mode-2 half-scale is in the
flag-0 initial-matrix branch, so it is not taken by this picker call. Group
zero therefore retains the `(50,45,25)` row scales from `FUN_00413450`; after
removing their common factor, the effective relative scale is `(2, 1.8, 1)`.

The optional `--native-picker-camera` viewer mode applies this body matrix,
including the row-major to OpenGL conversion, and orthographically fits the
transformed bounds. Its batch captures use the observed setup angle of 90
degrees. Matrix and angle-wrap behavior have a regression in
`vehicle-render-data`; all 104 resources rendered with 104 visible and zero
failures in the v17 batch. This does not reproduce `FUN_00413a60`'s 8.8
coefficient quantization or native viewport/projection arithmetic. The
statically traced integer edge walker is not wired into the OpenGL renderer.
The runtime angle at each isolated screenshot is also
unknown because the picker advances it by 2 degrees per update. Therefore the
four-row angle-90 review is qualitative and all 104 reference statuses remain
`not_compared`. The fresh observations are in the ignored hash-bound bundle
`analysis/raw/evidence-bundles/mcr06/mcr06-picker-projection-calibration-20261102-v3.json`;
the row-major/OpenGL camera implementation is a viewer comparison aid, not a
claim of pixel-matched decompilation.

The native face-normal and intensity arithmetic is also traced.
`FUN_004155b0` (RVA `0x155b0`, assembly Evidence
`ev_a010c48a9d63a13f52789a091e07f93bd7db5c3791eba6ba6e2cf0aeb60c2eb2`)
forms and normalizes a face cross product, scales it to signed-byte range,
rounds through `__ftol`, and clamps each component to [-127, 127].
`FUN_00413e40` (RVA `0x13e40`, Evidence
`ev_60d3d1d9462851effa3bc325da9d29da17408adcadaa6c070f62b5bc7eb37101`)
transforms that normal, computes a weighted fixed-point intensity, clamps it
to 0..26, and adds 5. `FUN_00413450` (RVA `0x13450`, Evidence
`ev_43469902f136b381b74d3f0bc772b92a97f3349bf992a17180c18c1fdba27b43`)
builds the light coefficients from renderer configuration. `FUN_0041ed10`
supplies zero and pi/4 among the values copied into that renderer setup
(Evidence `ev_7bd42043ce5fd6d2f9d955bddb972284352893fc44257252abe73e1967c9af93`).
Fresh call-graph evidence shows `FUN_0041ed10` is called by the mode render
setups `FUN_00421f10`, `FUN_00422290`, and `FUN_004229f0`
(`ev_2c06a8b0df61b39b5d924c15f047d190858c53d9a4c375c939e70a0aab9f0eed`);
the state dispatcher at `FUN_0041ac40` selects those functions for state
groups 1/5/6, 3, and 7/8/9
(`ev_fd9e91a2ea90679ee6b4349bf052c46030d578d20b914a8abc5f02ea065e0c73`).
`FUN_0041ed10` also selects full or split viewport rectangles from the active
view count. This identifies the shared scene-view setup, but not the inset car
thumbnail shown by the picker; the separate picker path is traced above. Its
callee `FUN_004234f0` (RVA `0x234f0`,
Evidence `ev_31ac81965d4a4a95350cd4816a88a9675ea2db0a404a021cf4511eceb85b2e6e`)
copies thirteen configuration dwords, rotates the matrix by -45° and -70°,
and scales it by 281.6. Those values are from the shared scene-view setup and
are not substituted for the distinct picker parameters. The picker rotation
and initial configuration are traced above; its full projection, lighting,
and per-vehicle transform are not yet matched to output pixels. The viewer's
light remains an appearance approximation.

### Main-view renderer mode source

`FUN_00423490` (RVA `0x23490`, Evidence
`ev_412eb536c64ca1cbbf765fe1361db26351dbe153ade14ebfe65282aa099500ac`)
initializes renderer field `+0x40c` to zero. `FUN_0041ed10` (RVA `0x1ed10`,
Evidence `ev_2e9ab0c9c9eaaaf62070a14fae662323cae41312a3022c44c9381ba75e2bc976`)
reads the first word returned by `FUN_0044ed20` (RVA `0x4ed20`, Evidence
`ev_28e4f3746900fe0a648ca53d4830f4f2fd7081429b83e40908ac911f2a7c4610`) and
copies it to the embedded renderer at game `+0x8848` (renderer `+0x40c`). The
word at VA `0x46f1f8` is zero in the pinned file image
(`ev_4ed5ac659c9b830a23fbe12e9a5fdf94e9788be568f49c05249814a266d53a17`).
The exact-address xref query returns the getter at `0x44ed20`
(`ev_c3dab1ef69336a671a2ab77b5b8a42c54df5c62d3a2af589f540e502080d615e`);
because the getter returns the global's address, this direct-xref result does
not rule out writes through an alias.
When game state `+0x16d8` equals 1 and that word is zero, `FUN_0041ed10`
changes the renderer mode to 1 before storing it. `FUN_00424500` (RVA
`0x24500`, Evidence
`ev_5be8a2f3b33d2ab6bf212337db3077525f9f54c6674eb9274de3b183799c1044`)
sets viewport-related fields but does not set `+0x40c`.

`FUN_004237c0` copies the shared `+0x40c` value into each allocated render
object's `+0x174`; the object flag at `+0x18` is separate. The main vehicle
initialization route reaches this allocator from `FUN_0041fce0` through
`FUN_004102a0`, `FUN_00424900`, and `FUN_00424a70`; those calls pass a zero
flag, while the alternate `FUN_00424f20` route passes a nonzero flag. The
supporting records are in ignored bundles
`analysis/raw/evidence-bundles/mcr06/mcr06-view-mode-source-20261102-v2.json`
and `analysis/raw/evidence-bundles/mcr06/mcr06-vehicle-mode-components-20261102-v1.json`.
This traces the mode source and state-dependent override, but does not observe
the state or option value in the vehicle capture. Keep the main-view mode-0
pixel path conditional; the active-race Micro sample below observes mode 1 in
that renderer state.

`FUN_004153d0` Evidence `ev_333ac2dd8564e08e32aa696c1ed01c46143ede88d5bb642706fd4822e5efb149`
confirms palette ramp arithmetic and channel-byte order. `FUN_00415550`
Evidence `ev_451cfa0072211523315bff6348aa9c722365d34f60077101bcbe3abf94b71ace`
confirms that face bytes are truncated to channel widths before flat shading.
`FUN_00413e40` sets levels in the range 5..31 from transformed face normals.
The viewer's mask packing and ramp arithmetic now match those integer steps
for the captured RGB565 format. Its light direction and per-face levels remain
inferred because the native view/light transform has not been reconstructed.

The preview uses `noperspective` interpolation and nearest `texelFetch`, which
matches the recovered screen-space affine and point-sampling model. It splits
quads along diagonal 0–2; the original path rasterizes the polygon boundary as
a scanline span, so exact quad interpolation and edge tie-breaking are not
claimed. `FUN_00440fd0` calls `GetPixelFormat` at VA `0x441241` (RVA `0x41241`).
In isolated run
`analysis/raw/runtime-traces/mcr03/followup/20261101T135243Z-717430/`, the
game selected 640×480×16 (Wine trace line 10887); primary-surface creation
logs RGB565 masks R=`0xf800`, G=`0x07e0`, B=`0x001f` (line 10900), and the
surface's `GetPixelFormat` call is visible at line 10956. This verifies the
mask layout for that Wine run. Other display modes and drivers can return
different masks; the conversion API accepts validated contiguous RGB masks.
DirectDraw surface `Blt`, `BltFast`, and `Flip` calls are documented in
[startup/platform evidence](STARTUP-AND-PLATFORM.md).

The old picker screenshot shows textured bodies, windows, and wheels, but a
screenshot alone cannot identify their resource origin or transform path.
No claim of original pixel-format parity is made.

## Embedded meshes and wheel status

The post-texture byte is now traced through the component consumers. In the
canonical executable (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
`FUN_00417ae0` copies exactly one byte per face from the cursor after the last
texture sample into object `+0x4c` (RVA `0x17ae0`, Evidence
`ev_0d9a1dca6966816f1c920a5245af1e1c35f2ac0bca48712c4b71197608ef8ea5`).
`FUN_00416820` selects faces whose byte equals the requested value (RVA
`0x16820`, Evidence
`ev_c14c06c24b7585de3ef785c5fa8624781d127ff43346fb849f9757947e10edf5`), and
`FUN_00424a70` checks values 1–9 and asks `FUN_004166f0` to create each matching
subset (RVA `0x24a70`, Evidence
`ev_f6d811843d5827feb0c7e8686c0d9f184e806c5f0f4ca3708a0fe6e5ce1b4388`, and
`ev_653dff58cc6fc1289d1a4cae98fc1050777272bbb3b6be49cd0dbcf910483d52`). The
subset is stored in per-model component data by `FUN_004102a0` (RVA `0x102a0`,
Evidence `ev_93eaa25ed44672dd270e7b6a26b80a66e7277c754d733e7cec92d30e1cf2748a`).
This is a separate byte from face `+28`, which chooses a texture descriptor.
The byte's high nibble is also checked by `FUN_00413e40`, but every canonical
tail value is 0–4, so that renderer flag is zero in this corpus.

The consumer chain continues through `FUN_00410460`, which activates
randomized component records, `FUN_004106e0`, which queues active records into
the type-0 projected scene list, and `FUN_00423c50`, which sends type-0 objects
through `FUN_00413700` and `FUN_004137a0` (Evidence
`ev_215dd7f08428ccd5da689e2d54e50a279b4cfa63c5137a2e5aa52b3fdc10798f`,
`ev_1302fd51d5c07ffc7e25c3f72c4a8dda5f752ef9b377be5a2b333f35429c3bab`, and
`ev_e54b2f61698b53d0364cb3a9e7e639b6e824dc2598a2e166a31c1eaaacdaf204`).
That establishes that extracted component meshes can reach the same projected
face renderer. The records are a temporary component path; neither their
labels nor a normal wheel placement is established.

An all-104-resource parse of the canonical DAT reports these per-face group
counts. The assignments and counts are identical across all 13 variants in
each model row:

| Model row | Default DAT | Group 0 | Group 1 | Group 2 | Group 3 | Group 4 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 266 | 100 | 16 | 4 | 12 | 0 |
| 1 | 279 | 231 | 5 | 6 | 5 | 0 |
| 2 | 253 | 258 | 2 | 4 | 2 | 0 |
| 3 | 292 | 279 | 10 | 6 | 0 | 0 |
| 4 | 305 | 102 | 6 | 6 | 18 | 0 |
| 5 | 344 | 238 | 12 | 2 | 6 | 6 |
| 6 | 318 | 222 | 11 | 10 | 6 | 0 |
| 7 | 331 | 160 | 6 | 4 | 2 | 8 |

No canonical vehicle uses groups 5–9. Each nonzero group forms one connected
vertex component in its model mesh, using shared vertices to define face
adjacency; that geometry alone does not name the part. The independent check is
in `analysis/scripts/verify_vehicle_resources.py`. The schema-6 report carries
the same counts for every resource. REA observations are preserved in the
ignored hash-bound bundle
`analysis/raw/evidence-bundles/mcr06-component-group-trace-20261102-v1.json`.

The resource verifier also compares each group's six source-coordinate bounds
across all 13 variants in a model row. Every nonzero group's bounds are stable
within its row. Default-resource bounds are:

| Row / DAT | Nonzero group bounds in source coordinates (`x`, `y`, `z`) |
| --- | --- |
| 0 / 266 | g1 `[-191,192] × [184,384] × [149,176]`; g2 `[-168,169] × [-371,-365] × [18,185]`; g3 `[-161,162] × [-334,57] × [302,314]` |
| 1 / 279 | g1 `[-203,204] × [141,454] × [172,182]`; g2 `[-196,197] × [-492,-464] × [99,182]`; g3 `[-161,162] × [-264,33] × [295,302]` |
| 2 / 253 | g1 `[-186,185] × [235,608] × [182,212]`; g2 `[-234,233] × [-543,-191] × [182,212]`; g3 `[-197,196] × [-149,126] × [313,313]` |
| 3 / 292 | g1 `[-229,230] × [304,558] × [177,243]`; g2 `[-239,240] × [-557,-517] × [54,243]` |
| 4 / 305 | g1 `[-239,244] × [338,593] × [160,208]`; g2 `[-239,244] × [559,594] × [0,160]`; g3 `[-239,244] × [-559,-463] × [0,367]` |
| 5 / 344 | g1 `[-225,225] × [350,629] × [115,200]`; g2 `[-174,184] × [-511,-339] × [193,218]`; g3 `[-183,191] × [-549,-509] × [69,196]`; g4 `[-238,-143] × [25,372] × [58,288]` |
| 6 / 318 | g1 `[-248,249] × [157,594] × [-38,-2]`; g2 `[-248,249] × [-577,-565] × [-114,30]`; g3 `[159,259] × [-226,157] × [-135,85]` |
| 7 / 331 | g1 `[-268,269] × [253,580] × [64,150]`; g2 `[-267,270] × [-561,-558] × [2,173]`; g3 `[-237,238] × [580,580] × [0,64]`; g4 `[178,230] × [-197,104] × [27,238]` |

These bounds show where each selected mesh subset lies in source coordinates,
but they do not label a group or prove that any one group is or is not a wheel.
The orthographic group gallery at
`analysis/raw/mcr06-component-groups-v1.png` is a derived coordinate
view only; it is not an original-game capture or a matching-camera comparison.

`FUN_00424900` (RVA `0x24900`, Ghidra body Evidence
`ev_38e3a6011af7531740a07cccc36ce714dae08ae9a72b0cf798d450b06563b080`)
calls `FUN_00416a20` (RVA `0x16a20`), which returns five (body Evidence
`ev_89b66e00c77226c9922bfd0c6289f723aa33cb4f0fd82850ce29693ce740b376`). It
creates five mesh objects from executable-resident buffers through
`FUN_00416a30` (RVA `0x16a30`, Evidence
`ev_f1fd057a8f647253974a1638535c7b230f855c038f52e5d28a3b7ef392476273`). It
also creates a sixth type-3 procedural mesh through `FUN_00416930` (RVA
`0x16930`) with both scale parameters set to `0.3` (Evidence
`ev_c5bbed1e11b01f45671401ee0bdb2a00980f88e6f8caefdab0bff3eb25761991`). In
that type, `FUN_00415be0` allocates 16 vertices and `FUN_00415a40` allocates 18
faces. `FUN_00415d20` writes vertex pairs over eight angular steps (Evidence
`ev_250ff5b5935d6aec41b80d0c625e66f0ead147ce5b293d2f778a390fa79c4b74`). The
mesh is cylinder-like, but the fresh generator trace below shows elongated
local proportions for its observed input values; wheel use remains unsupported.

`FUN_00424a70` (RVA `0x24a70`, body Evidence
`ev_710e5540e1b5106678f0c0e689b9f4c2eb3593fde9f439090bc3783987778643`)
scans face bytes held at object offset `+0x4c` for values 1 through 9 using
`FUN_00416e30` (RVA `0x16e30`, body Evidence
`ev_f57d54c605459a95d0883a5ce4504a559459b6968b88458741c4459003b6c147`),
then creates selector-specific mesh objects through `FUN_004166f0` (RVA
`0x166f0`, body Evidence
`ev_e1b81fe977403d657b975e18f8f0c320437386637f179b2cdd01c5d19d4f8b53`). This
is observed component extraction. It does not identify any selector or
embedded mesh as a wheel.

`FUN_00424a70` copies the six base handles into its per-model component list
with multiplicities `[1, 1, 1, 2, 3, 3]`, then appends selector-extracted
meshes. Since `FUN_00424900` stores the procedural cylinder as base handle 5,
the component list references that handle three times. This is a concrete
reference to the cylinder in a per-model component list, but those records
have not been joined to the `+0x7cd4` transform records or the queued ID at
`+0x23240`. The three references do not establish wheel identity or placement.

A fresh Ghidra recheck of the same executable hash confirms the constructor
and table flow: `FUN_00424900` (RVA `0x24900`, Evidence
`ev_23fd1fa2e6eb2f67f44666b441bb2666ac910dd76e0b723f0cdb975196ba8554`)
creates the procedural type-3 mesh through `FUN_00416930` (RVA `0x16930`,
Evidence `ev_f74226f26d17aaee8a4e528f11ed7929573b8476081f2d009695fb5e8a52d4c5`).
`FUN_00424a70` (RVA `0x24a70`, Evidence
`ev_f6fe9e7cdc04d0e3afb3f0e3440085c73809fd6e7ca43ee266219d7baf93f0d8`)
copies base handles with multiplicities `[1, 1, 1, 2, 3, 3]`; the generated
handle is the sixth base entry and is therefore referenced three times in the
per-model component list. `FUN_004102a0` (RVA `0x102a0`, Evidence
`ev_a7f1c26e2a2153d9eff0eac54daf29c3f30954d892de68f278c26055903ee239`)
stores those and selector-extracted handles in a separate component table.
The complete resolved-caller query for `FUN_00416930` returns only
`FUN_00424900` (Evidence `ev_3db156df09263164107cf4fc8ce1717364f37cb36c8bd593218e061f58fa9f95`);
its stated scope excludes unresolved computed or indirect calls. A fresh body
for `FUN_00421170` (RVA `0x21170`, Evidence
`ev_4b8177b67c086fd6ac400f418c354645ed243309b6f357e8c375a4b5925d0228`)
still shows the separately queued object ID and `+0x7cd4` transform records.
The hash-bound nine-record export remains local at
`analysis/raw/evidence-bundles/mcr06/mcr06-wheel-assembly-20261102-v1.json`.
This confirms the generator's component-list route but still does not connect
that handle to the normal vehicle queue or the four contact points; wheel
identity and placement remain unverified.

The component activation path was followed further. `FUN_00410460` marks a
model's component group active and uses PRNG results to select and initialize
component records with positions and motion fields
(`ev_f273e97a271de31f9aa185cb1e7324c5ba7318fc6914928af503d98ef2957fe5`).
`FUN_004103a0` advances active records and clears them after the boundary test
(`ev_4c90dcad11ea90cc25d5c732eb995f129fcaf4a8e6858c2a55898f1a4da29461`).
`FUN_004106e0` places only active component records into the type-0 scene list
(`ev_f4181d2cfca032116e08556c5ab99e3f72bd542a2ca4efc91617a1582635f74d`).
This is consistent with a temporary component or debris path; it does not
identify the repeated cylinder as a normal wheel or establish four placements.

The projected-object consumer is now traced. `FUN_004102a0` (RVA `0x102a0`,
Evidence `ev_a2fe0a2fd0848266cf5800431a275f1526a3de86fd0e34032c731b2e7166f53b`)
is called by `FUN_0041fce0` (RVA `0x1fce0`; call-site VA `0x41feee`, function
Evidence `ev_6bf03818481de857aedd76fc748d3644f764ba545c8081deaea2ffbf174055e1`). It
builds per-vehicle component ID tables from mesh selectors. `FUN_004237c0`
(RVA `0x237c0`, Evidence
`ev_0a086244610ae093ac905de0fa62ccdf1cd0bf2fa52396b9b7d95dfec9307e67`)
allocates object slots; `FUN_00424a70` extracts selector-specific subsets and
adds their IDs to the component table. In `FUN_00423c50` (RVA `0x23c50`,
Evidence `ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745`),
the type-0 scene-list branch transforms an object, projects it through
`FUN_00413700`, then submits its projected faces through `FUN_004137a0` (RVA
`0x137a0`, Evidence
`ev_9065f79b66af3563cb09b00da04f9bc9b756b299bc4c87bc54da523bb6796b36`).
This establishes a scene-object draw route, but does not assign the
procedural type-3 mesh handle to a wheel or any of those list entries.

The new builder trace ties this object construction to the active vehicle path:
`FUN_0041fce0` calls `FUN_004102a0`, which calls `FUN_00424900` and
`FUN_00424a70`; both create component render objects through `FUN_004237c0`
with a zero flag. `FUN_004237c0` copies the shared renderer mode into
`+0x174`, while its nonzero-flag branch separately writes 2 to object `+0x18`.
This confirms how vehicle components enter the shared projected renderer, but
the cylinder remains unbound to the four contact points or a normal wheel slot.
Evidence IDs and the two hash-bound bundles are listed above.

The main vehicle path also reaches a separate object-submission queue. In
`FUN_0041fce0` (RVA `0x1fce0`, body Evidence
`ev_3305b345b0ba4ecb090b9940b629f9ebbd3dee9af0baa21b611ae0f6aeb7b108`), a
signed short at `this + 0x23240` is copied to `this + 0x41070`; the ID is
disabled when `this + 0x7cd0` is less than one. `FUN_00421170` (RVA `0x21170`,
Evidence `ev_ddae40271a7a0d7bfb1a16015edb2c195c3850081a578f7f72631edb12f4be51`)
iterates that count and submits the selected ID at transform records beginning
at `this + 0x7cd4`, with a `0x24`-byte stride and status-dependent extra
submissions at offsets `+0x0c` and `+0x18`. `FUN_00424540` (RVA `0x24540`,
Evidence `ev_a8cf9c55a13faf8c3fcfc7784e5b00746b7a50186834d922f3ccaff3b1d046d3`)
resolves the ID through the renderer object table at `+0x1aa6c` and records the
object pointer, transform pointer, and flags in the renderer queue.

Fresh Ghidra call references pin this handoff at VAs `0x4211c1`, `0x4211ee`,
and `0x42121b` (RVAs `0x211c1`, `0x211ee`, and `0x2121b`) from
`FUN_00421170` to `FUN_00424540` (reference Evidence
`ev_057964cab0a0c1d6ceaf5c46cc6cbd4ea6ce3980ec2251a4f57c6f8b35bdbcb9`).
Fresh bodies confirm the selected ID and strided record arguments
(`ev_a45b23c5cd0211f4b18abf0cc6edc94c163c824e123c768dfed2eaa7f8f9ea4b`,
`ev_8a16b08816b098ddaa150fae54782fbed0a147d41896f89d73a15bafcd4407e8`);
the queue call still does not identify which mapped object-table handle is a
vehicle wheel or show that the `+0x7cd4` records are the four contact points.
The new 16-record, hash-bound export is
`analysis/raw/evidence-bundles/mcr06/mcr06-wheel-queue-followup-20261102-v1.json`.

`FUN_00423a20` (RVA `0x23a20`, Evidence
`ev_9d603bc4d31f60cc74ddd7b9591e117ec0f4b8789465cef02ee740d59da9956a`)
marks these records as queue type 1, and `FUN_00424610` (RVA `0x24610`,
Evidence `ev_575b795921fa17f195d5536dc44bcf9a7accde0d7ed12b29cb3a0d5433e38906`)
sorts them. Queue preprocessing consumes the transform records: the type-1
loop in fresh `FUN_00423a20` pseudocode (Evidence
`ev_8616b662f5da501abd25ac96f5fb9dc55ede3638c0383f510dc47f27bd3b620a`)
calls `FUN_00423910` before dispatch. At RVA `0x23910`, the instruction trace
reads the queued point pointer, applies renderer matrix fields
`+0x1ac10..+0x1ac2c` and offsets `+0x1ac90/+0x1ac94`, converts x, y and depth
through `__ftol`, clamps the screen coordinates, and writes them to queue
offsets `+4/+6` and depth at `+8` (assembly Evidence
`ev_5fb8e3d5c5996848fd2bd54f1182744983fc57c587377a82652404270482d1bd`,
instructions `0x42391c..0x4239c9`). `FUN_00423c50` (RVA `0x23c50`, fresh
Evidence `ev_65c58d2f2356a8e515441b9e5d6703407cf8ef0183041b2e8b1db04528f9388a`,
older Evidence
`ev_6e0e82d834c5de9df1b594eaeaaa5a0d3da29a7418af4d871a6a71890778f384`)
dispatches type 1 through `FUN_00401050` (RVA `0x01050`, Evidence
`ev_0974fb52522b1a3e44ee4efa996715c272f092ed1c97b69abc99b3a6c2339d44`) and
`FUN_00401120` (RVA `0x01120`, Evidence
`ev_0c2103bc1e638d8f33e9163a483c9855e37bbe19df114e0f3f6d73751f211e03`). The
first clips a raster rectangle; the second writes indexed, 16-bit pixel rows.
The type-1 blitter consumes projected screen coordinates, a bitmap object, and
coverage data; it is not a projected vehicle-face draw. Thus the pointer from
`+0x7cd4` is used during queue preprocessing, but neither that pointer nor the
queued object ID has been tied to the procedural cylinder or a wheel.

A fresh parent-to-consumer trace confirms where this queue ends. `FUN_00420e80`
(RVA `0x20e80`, Evidence
`ev_2905fc6ad5184227fd9e85d99a8d99fc49e905268b9dab35b38f6d970e71be53`)
calls `FUN_00421170` after preparing the scene queue. `FUN_004215c0` (RVA
`0x215c0`, Evidence
`ev_63c8594e41163f1e4dc8c6ea4e86cfb0e507bd5bcbf8ad67172750f0e1ffa434`)
calls that setup, prepares the list with `FUN_00423a20`, then passes it to
`FUN_00423c50` once per visible vehicle. In the consumer (RVA `0x23c50`, fresh
Evidence `ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745`),
type-0 objects follow the projected-geometry and face path through
`FUN_00413700`/`FUN_004137a0`, while type-1 queue records call
`FUN_00401050`/`FUN_00401120`, the clipped indexed-bitmap pixel path. The
`FUN_00421170` records are the latter type. This closes the queue's consumer
trace: it is separate from textured vehicle faces and does not establish a
type-3 cylinder or wheel binding.

The consumer trace and the earlier wheel-generator trace are preserved in the
59-record local evidence export
`analysis/raw/evidence-bundles/mcr06/mcr06-embedded-mesh-consumer-20261102-v1.json`.
Fresh complete literal-byte searches again find the `+0x23240` field reference
only in the setup load at VA `0x41ffd2`, and the `+0x7cd4` pointer references
only at the three `FUN_00421170` queue submissions (search Evidence
`ev_39cc52eaa2c5b686ae3d9d3fb2c46621c8a6bb084e81c7f0b7b0e0c6af5091c5` and
`ev_95079883d255b39a800a06f08a47538b557bd29fcdea8e08375c4d6d4c902ca2`).
This bounded literal-displacement search does not rule out generic, aliased,
or computed writers, and the runtime table value remains unread.

The type-1 queued ID is not linked to the cylinder handle. `FUN_00424900`
stores that cylinder in base-handle slot 5, and `FUN_00424a70` references it
three times in the per-model component list; no observed write or equality
connects either location to `this + 0x23240`. The cylinder does appear in the
component list used by the separate detached-part path: `FUN_00410460` marks
randomized component records active, `FUN_004106e0` queues active records into
the type-0 scene list, and `FUN_00423c50` sends that list through projected
faces. This proves the procedural mesh can be available to the projected
component renderer when activated, but does not establish that it is a tire or
place it at a wheel location. Keep native wheel identity and assembly
unverified.

To bound direct component-table references, complete Ghidra byte searches for
the little-endian offsets `+0x1a60`, `+0x1a80`, and `+0x1a88` covered 524,856
initialized bytes across six memory blocks. Their matches are confined to
`FUN_004102a0`, `FUN_004103a0`, `FUN_00410460`, and `FUN_004106e0`:
`ev_6f66425ab2fa5eb2015222a75ecab7d337d6d37a8593579c2694064b191a2156`,
`ev_71218dbef803ab0dc31a0f6aa64ad12ca11c972cb18cca35ef597a95a32b0cac`, and
`ev_7ba8525e53908e47ca5fc30fc1cc795e42fc361de2f450ce5c55291d97efc336`.
`FUN_004103a0` (RVA `0x103a0`, pseudocode Evidence
`ev_5660effd2f03b851140c98009456f7ccdc67e8f1a956719b0efc89e8ce45fa90`)
calls `FUN_00410620` and `FUN_004106a0`, then clears the component active byte
when the latter succeeds. Together, these direct accesses describe component
construction, activation, queueing, and reset. The search does not rule out
aliased or computed accesses, and it adds no link from the cylinder to a
normal wheel transform or draw.

A separate fresh literal-byte search for `+0x23240` finds one occurrence: the
load in `FUN_0041fce0` at VA `0x41ffd2` (RVA `0x1ffd2`). The instruction
window is Evidence `ev_d6e3836852031f6db6889682f70241b73e9688`; the complete
search is Evidence `ev_4745d20231ee3543a75e599a623002282df430b1817daa73769c4b763fcca4d5`.
Searches for `+0x7cd4` find only the three reads in `FUN_00421170` (Evidence
`ev_df1b7606d71b6c82569e2fd81234434780a1d907c71808f6f2efa057b01c903`), while
`+0x7cd0` references occur in `FUN_0041fce0` and `FUN_00421170` (Evidence
`ev_116469c8b12715eb4e80a6d5497a1772a78aa148427c31f759e9d98216535f38`).
These are complete searches of literal initialized memory, not proof that the
fields have no computed or aliased writers. They expose no producer and do not
connect the queued object to a wheel.

The four animated points are separately traced through `FUN_0040b460` (RVA
`0x0b460`, Evidence
`ev_c2f9505dc53961aea6d7210f089094fc249f31e51d3a10a3d73e9d2547f25073`). Under
its speed/state branches it loops over four coordinate records and passes each
to `FUN_00413060` (RVA `0x13060`, decompile Evidence
`ev_b071230896d01e07e4e849cb6ea82bb3fe058cb280b7b01af91e40667c58debf`,
incoming-reference Evidence
`ev_1927233d9fdee4c7412f08c83b925494731016d9c2265873f0f659eb6518d126`). That
helper writes rolling coordinate and orientation samples. `FUN_0040b460` also
calls `FUN_00425010` (RVA `0x25010`, incoming-reference Evidence
`ev_1d9cec736dce966d7cc6833912432f7db2d003641ccde2c23d19e60ccc8aa483`), which
converts a point pair to integer coordinates and calls `FUN_00439590` (RVA
`0x39590`, decompile Evidence
`ev_35086075e51b1b80ee613a1d609b7556e0f4fe3e15123abdd1ed1a59698b5ca7`).
`FUN_00439590` clips and steps a screen-space line, alternates its pattern
state, and calls `FUN_00439850` (RVA `0x39850`, decompile Evidence
`ev_e377acd2511ebebec31b6e7f8ae2c9beb8e7189621addbf9eaf39dc707fa2ae9`) to
record matching coordinates and pattern bits. Its incoming-reference Evidence
`ev_cc0c1fe0064410f2b1234891ea5696e0d259cd710e35a1e09e2c09b98774abb4` names
`FUN_00425010` as the only observed caller. This is a screen-space raster and
record path, not evidence that the points select or place wheel meshes.

### Reused offsets in per-vehicle event paths

The direct-offset search also found these offsets in other per-vehicle
procedures; those matches do not share the four-point routine's demonstrated
meaning. The following observations use the same pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

`FUN_004201b0` calls `FUN_0040aef0` at VA `0x4203c9` (RVA `0x203c9`) and
`FUN_0040e960` at VA `0x420bba` (RVA `0x20bba`); its outgoing-reference
Evidence is `ev_6679cfd5bdec8a699841c7030ad7bbfb69a00f25fc27f28dd22b860a9bc0e944`.
In `FUN_0040aef0`, a conditional branch reads `+0x7d4` and `+0x7d8` to form
local coordinates, then calls `FUN_00443e10` with ID `0x16e` and the actor's
`+0x6f8/+0x700` position. The direct call is at VA `0x40b2d5` (RVA `0xb2d5`,
instruction Evidence `ev_cd462e89f2037b157c3e09a43a3893ebac6f0710d0c69a1c94b8f62f12a298d9`).
`FUN_00443e10` appends a `0x28`-byte queue record containing that ID and sets
its `+0x58` field to `0x5622` (22,050); its pseudocode Evidence is
`ev_b730d07d0bbbf05d3348c94a637bab8d1c3b1453effbab5c1060297bdda3eda6`.

The canonical archive catalog identifies DAT entry 366 (`0x16e`) as RIFF/WAVE;
a bounded header read reports mono, 22,050 Hz, 8-bit PCM. The matching ID and
sample rate strongly suggest a positional sound-event request, but no traced
consumer yet proves the queue ID is resolved through that DAT entry. This path
is not evidence for wheel geometry or a wheel mesh binding. The WAV metadata
and its interpretation limits are recorded in the
[archive catalog evidence](DATFILE-CATALOG.md).

`FUN_0040e960` also derives coordinates using `+0x7dc`, then fills 16-byte
records in a caller-provided buffer; its only observed caller is
`FUN_004201b0`. Separately, `FUN_00420e80` calls `FUN_0040b9c0` once per active
vehicle record (stride `0xbb8`); that procedure also uses `+0x7dc` while
building per-vehicle output records. These are additional dynamic update paths,
not a demonstrated mesh submission. Their Ghidra pseudocode remains a
decompiler hypothesis, and no reference joins them to the type-3 cylinder or
to the four points above (`FUN_00420e80` call-reference Evidence
`ev_8a819e03f98d008c944da5ff78298d746b3dc8cd1971f19775187cb18f0cd64c`,
`FUN_0040e960` Evidence
`ev_dc327477f586716afaaed91cea10e6ca4e4074da8bc31a07aa651f7ed1c2e61f`, and
`FUN_0040b9c0` Evidence
`ev_d1b658736274e3f86b3c24e8a7a0d1cab710049dd1f2575d5f14768af924dd03`).

No traced reference joins the type-3 mesh slot to these points or to the
projected scene-list draw. Native wheel dimensions, mesh identity, orientation,
placement, and assembly therefore remain unverified.

### Traced footprint and viewer-only candidate assembly

`FUN_00417950` (RVA `0x17950`, Evidence
`ev_c4edd9d99118398cda980a50fdd6eb454ee0bc56fe58e6254895ce06f1e2cc58`) returns
the vehicle's first two coordinate extrema divided by 2560, header floats
`+0x2b8/+0x2b4` multiplied by 0.1, and a third dimension from
`(+0x2c8 + +0x2c4) * 0.05`. Its caller `FUN_0041fce0` (RVA `0x1fce0`, Evidence
`ev_6bf03818481de857aedd76fc748d3644f764ba545c8081deaea2ffbf174055e1`) passes
those values and scale `(17.6 / 25.6) * 0.88 = 0.605` to `FUN_00408110` (RVA
`0x08110`, Evidence
`ev_27ed9b50e2dcedd9aaa37f6003ffe5a462c3e11356a066c7f9aaa0382e26f736`).
`FUN_00408230` (RVA `0x08230`, Evidence
`ev_3acce1641f21a9a6b4af11ab188f4d41f75cb987e976867655245d1388201508`)
constructs four local points, rotates them by the actor transform, then adds
the actor position:

```text
P0 = (+0x7d0 - +0x7dc, -+0x7d4, 0)
P1 = (+0x7d0 - +0x7dc, -+0x7d8, 0)
P2 = (+0x7cc - +0x7dc, -+0x7d8, 0)
P3 = (+0x7cc - +0x7dc, -+0x7d4, 0)
```

`FUN_0040b460` (RVA `0x0b460`, Evidence
`ev_f0d044cf5261c1523f99a0f8e39b63032de08a5e90d111793cc88922478848a6`)
loops over these records. It passes each to `FUN_00413060` (RVA `0x13060`,
Evidence `ev_b071230896d01e07e4e849cb6ea82bb3fe058cb280b7b01af91e40667c58debf`)
for rolling samples. It also sends point pairs through `FUN_00425010` to
`FUN_00439590` (RVA `0x39590`, Evidence
`ev_35086075e51b1b80ee613a1d609b7556e0f4fe3e15123abdd1ed1a59698b5ca7`), the
screen-space line/pattern rasterizer, and `FUN_00439850` (RVA `0x39850`,
Evidence `ev_e377acd2511ebebec31b6e7f8ae2c9beb8e7189621addbf9eaf39dc707fa2ae9`)
to record raster coordinates and pattern bits. This traces four vehicle
contact/trail locations, not 3D wheel submissions.

The detached-component path is separate. `FUN_00410460` (RVA `0x10460`,
Evidence `ev_82c5808299607164db3c45b3c9ead0a4990c04d822aa6d0c6ca71916deb970a2`)
randomly activates component records. `FUN_004106e0` (RVA `0x106e0`, Evidence
`ev_902913e0168c7ce0f501fa6ff46f2c8f98c5efe884e42302809991c8221a4a4e`)
queues active records into the renderer's type-0 scene list; `FUN_00423a20`
prepares that list and `FUN_00423c50` projects its objects through
`FUN_00413700`/`FUN_004137a0`. `FUN_00420e80` (RVA `0x20e80`, Evidence
`ev_8786acefa6567ff741d8e08bbcb00b2d61c487b270ebb080ee34d84a91b11c3f`)
invokes this path beside the primary vehicle draw. No call or data relation
connects the detached records to the four contact points.

The viewer now draws an optional four-cylinder candidate at the traced
positions. It maps the header axle values back to source units and chooses a
radius of 13.5% of body height and thickness of 4% of track width. The
eight-sided primitive, dimensions, center lift, and dark tire material are
viewer heuristics. The generated type-3 cylinder is not reused or bound to the
points. The matrix labels this stage `inferred`, never a native assembly pass;
the V control toggles the candidates while wireframe, atlas, grayscale-index,
and raw-palette diagnostics remain available.

`FUN_00424900` (RVA `0x24900`, Evidence
`ev_2f5480c2c353df3f68dfbef133e3995613aa3cf4d4048b26018d5089d3bf42e9`) creates
the type-3 procedural object through `FUN_00416930` (RVA `0x16930`, Evidence
`ev_4b739940bee1910444c4cadaf9fd82dbbb35139b57314f7b49f8db8ede136a8a`).
`FUN_00415d20` (RVA `0x15d20`, Evidence
`ev_562bb9f0f8090fdbc4d4a9dc74b7e6ed7ff977319f18c3bfae13f6d54f3b5a5a`)
writes 16 vertices over eight angular steps. This is consistent with a
cylinder-like mesh but does not establish its use as a tire. Fresh pseudocode
refines the shape evidence: `FUN_00415a40` sets 18 faces for type 3 (Evidence
`ev_0e2971dde9106d2f5e77053fde7e99c8d0c401c5b2283ec8eca3b94e19c7e4fa`), and
`FUN_00415ec0` emits eight four-corner records, eight three-corner records,
and two more four-corner records (Evidence
`ev_ba9d3eccf9f47cc6576aca9ed88a0b365c038f299002effe185f291ca834e4f0`). The
generator's fresh instruction trace (`FUN_00415d20`, Evidence
`ev_67963d6040cf84c2651890f9c3061f117ffca7a53688d39baa480540ccc5babd`)
uses eight angular samples, two opposing depth positions, and the supplied
`0.3` scale fields. Referenced constants are observed as `0.1`, `128.0`, and
`1.0` in fresh bytes Evidence
`ev_4c63bbb269b78145ec69ea2d0220fd38924492459e3cadbc84d66bea2de46768`,
`ev_018876a92fa2be1da809f87eef8171d13989b9da71df945aafb81dc72f553edd`, and
`ev_32b6d49a1f80f093a5aab39b9813118ea2fe738a6cb811160e4c1b5fc0ab4d55`.
Before any later object transform, the radial terms are scaled by `0.1` while
the opposing depth terms use `128.0`; this yields an elongated local shape
from the observed `0.3` inputs, not evidence for normal tire proportions.
Downstream scale, axis rotation, and wheel binding remain unverified.
`FUN_00451f30` is the compiler's `__ftol` helper (Evidence
`ev_9624d52ffad1e12b024ae322f81fe706d67c29b3052f73add9b7edb8fef50985`), so
the generator also rounds its coordinates to integers.

The string `Wheel %d` at VA `0x463f80` (RVA `0x63f80`) has an observed xref
at VA `0x42ae95` (RVA `0x2ae95`) inside `FUN_0042ad40` (RVA `0x2ad40`). The
function handles DirectInput device instances and uses that string when the
extracted device-type code equals 6 (function Evidence
`ev_4d2e11a07da7fef43d8c24ed46a2826075b2c38f0822993072ca9662b08ee9d7`, xref
Evidence `ev_0cbfe2802618a53160d9ec435d221cd0cd5995513c90afe6e8f972dbe9111656`,
string Evidence `ev_c95a97a4c75108344ddbeffbd292d2c4b94484f92077894bf02133b9f7b061b4`).
It is a false lead for vehicle wheel geometry. Wheel geometry, resource
sharing, placement, orientation, and runtime assembly remain unresolved.

The latest follow-up Ghidra export at
`analysis/raw/mcr06-research-evidence-followup-20261101-v6.json` contains 330
records and zero unknowns. It includes the projected-face, face-intensity,
DirectDraw lock/unlock/flip, queue-projection, active-view-count camera, and
picker raw-byte evidence. The records are bound to the executable hash above.
Ghidra output is evidence to inspect, not recovered source code.

## Representative visual review

All 104 mapped payloads are structurally parsed. Within each model row,
variants 0–12 preserve vertex/face counts, texture headers, and trailing
bytes. Every nondefault variant changes palette entries and texture samples;
row 7 also changes face-color bytes. Across different model rows, equal
variant indices do not produce byte-identical palettes. These observations
establish data variation only; shared skin semantics and official names remain
unverified.

The 104-capture catalog sheet and isolated Wine picker captures were reviewed
side by side. Fresh run `20261101T211102Z-814519` passed the headless display
smoke and canonical EXE/DAT hash checks; its 45-second screenshot shows the
picker label `Micro`. Further isolated runs passed the same smoke and hash
checks and captured rows 2–5 after two, three, four, and five logged right-arrow
events from `Micro`, showing `Straßenkreuzer`, `Kleinlaster`, `Transporter`,
and `Multi`. Neither these nor the earlier screenshots read live selection
memory or prove a selected DAT variant. Reviewing all 13 viewer variants for
the captured rows makes variant 8 the closest qualitative livery candidate in
each case. This is a visual candidate, not direct evidence of the selected
DAT ID.

| Original picker capture | Catalog resource reviewed | Qualitative result |
| --- | --- | --- |
| `Micro`, run `20261101T211102Z-814519` | Model 0, variant 8, DAT 274 visual candidate | The captured `Micro` label maps to row 0 through the MCR-04 text lookup. The thumbnail livery and box body resemble this variant. |
| `Kleinwagen`, fresh run `20261102T042746Z-976144` | Model 1, variant 8, DAT 287 visual candidate | The captured `Kleinwagen` label maps to row 1 through the MCR-04 text lookup. The new-driver picker crop and low body resemble this variant; live DAT selection remains unread. |
| `Straßenkreuzer`, run `20261102T003907Z-861883` | Model 2, variant 8, DAT 261 visual candidate | The picker reached this item after two logged right-arrow events from `Micro`; its yellow body and circular graphics most resemble variant 8. Row follows the input sequence and picker path; live selector and DAT ID were not read. |
| `Kleinlaster`, run `20261102T004930Z-864490` | Model 3, variant 8, DAT 300 visual candidate | Three logged right-arrow events from `Micro` reach this description; its pickup body and yellow/black graphics most resemble variant 8. |
| `Transporter`, run `20261102T005122Z-865525` | Model 4, variant 8, DAT 313 visual candidate | Four logged right-arrow events reach this description; its van body and yellow graphics most resemble variant 8. |
| `Multi`, run `20261102T005311Z-866381` | Model 5, variant 8, DAT 352 visual candidate | Five logged right-arrow events reach this description; its low multi-seat body and yellow/black graphics most resemble variant 8. |
| `Meloreas`, run `20261101T154802Z-745637` | Model 6, variant 8, DAT 326 visual candidate | The captured label resolves through row ID `0xb6`; six right-arrow events are consistent with the logged sequence. The yellow/black livery resembles this candidate. |
| `Hengst`, run `20261101T154133Z-743834` | Model 7, variant 8, DAT 339 visual candidate | The captured label resolves through row ID `0xb7`; seven right-arrow events are consistent with the logged sequence. The low body and yellow graphics resemble this candidate. |

A fresh isolated run on 2026-11-02 reached the car picker after choosing
time-trial from the single-player setup and clicking the right arrow once. Its
ignored screenshot is
`analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png`;
the displayed description is `Kleinwagen, recht schnell aber miese Reifen`.
This independently supports the visible row-1 label mapping, but does not
expose the selected DAT variant or live model pointer. Before this launch, the
headless isolation smoke passed and the read-only ISO, mounted EXE/DAT/launcher,
and local EXE/DAT/launcher hashes matched the pinned values. The bounded run
captured at 50 seconds and exited with timeout status 124 at 58 seconds. Its
Wine log records the 640×480 surface, pitch 1280, and RGB565 masks at lines
78189–78321. The new eight-row review sheet uses this capture for `Kleinwagen`.

Reproduce the isolated run from the read-only mounted reference media with:

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'
MCR03_TIMEOUT_SECONDS=58 MCR03_CAPTURE_DELAY_SECONDS=50 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --click-after 10 82 110 --click-after 12 82 110 \
    --click-after 22 82 398 --click-after 24 82 398 \
    --click-after 31 530 410 --click-after 33 530 410 \
    --click-after 36 443 449 --click-after 38 443 449 \
    --click-after 46 530 373 '/run/media/nerver/Asphalt Duell'
```

An exploratory color-only ranking compares each picker crop with all 13 viewer
variants. It builds normalized hue histograms after filtering low-saturation
and dark pixels, then ranks Jensen-Shannon divergence. Variant 8 ranks first
for all eight rows under four settings (18, 24, or 36 hue bins and three
saturation/value thresholds). This supports the livery candidate ranking; it
does not compare shape, texture placement, camera, lighting, scale, or pixels,
and it does not read the selected runtime DAT. The latest ranking uses the v18
integer-scanline batch and the fresh isolated `Kleinwagen` capture; it is
ignored at `analysis/raw/mcr06-variant-color-ranking-v4.json`. Variant 8 still
ranks first for all eight rows under each of the four hue-histogram settings.

Reproduce the color-only ranking against the captured rows and v18 viewer batch:

```sh
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --capture 0=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png \
  --capture 1=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png \
  --capture 2=analysis/raw/runtime-traces/mcr03/followup/20261102T003907Z-861883/screen.png \
  --capture 3=analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png \
  --capture 4=analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png \
  --capture 5=analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png \
  --capture 6=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png \
  --capture 7=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v18-scanline \
  --output analysis/raw/mcr06-variant-color-ranking-v4.json
```

The cropped thumbnails and viewer renders use different cameras, lighting,
raster paths, and display sizes. No selected DAT ID or variant was read at
runtime. All eight labels resolve through the traced row-to-text lookup and
initialized table; rows 2–5 also have matching arrow-event logs. The color
ranking corroborates variant 8 as a livery candidate, not a directly observed
selected resource. It does not establish matched-angle or pixel-level parity,
so every matrix row keeps `reference_comparison_status` as `not_compared`. The
viewer retains neutral numeric variant labels. The comparison sheets are
qualitative evidence; full-resolution captures remain under ignored
`analysis/raw/`.

Earlier eight-capture and rows 2–5 sheets document the previous viewer stages.
The latest v18 versions compare the same isolated picker captures against the
integer-scanline viewer output. The eight-capture sheet command is:

```sh
python3 analysis/scripts/render_mcr06_pr_evidence.py \
  --micro-capture analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png \
  --kleinwagen-capture analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png \
  --meloreas-capture analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png \
  --hengst-capture analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png \
  --model-2-capture analysis/raw/runtime-traces/mcr03/followup/20261102T003907Z-861883/screen.png \
  --model-3-capture analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png \
  --model-4-capture analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png \
  --model-5-capture analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v18-scanline \
  --output analysis/raw/mcr06-pr-evidence/vehicle-variant-review-current-picker-scanline-v18.png
```

Reproduce the combined rows 2–5 comparison against every variant with:

```sh
python3 analysis/scripts/render_mcr06_variant_review.py \
  --capture analysis/raw/runtime-traces/mcr03/followup/20261102T003907Z-861883/screen.png \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v18-scanline \
  --model 2 --first-dat-id 253 --label Straßenkreuzer \
  --comparison Kleinlaster 3 292 analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png \
  --comparison Transporter 4 305 analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png \
  --comparison Multi 5 344 analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png \
  --output analysis/raw/mcr06-pr-evidence/mcr06-variants-rows2-5-integer-scanline-v18.png
```

The comparison scripts crop the vehicle thumbnail from the isolated game
capture and isolate the rendered vehicle from each viewer PPM. They normalize
framing for inspection; they do not match camera projection, lighting, or
rasterization. The sheets distinguish picker labels and action-derived rows
from visual DAT variant candidates and remain qualitative evidence only.

## Current implementation and validation

`rasterize_native_projected_polygon()` is a graphics-free implementation of the
edge and span arithmetic in `FUN_004142e0`. It models signed `IDIV` truncation,
16.16 arithmetic shifts, top-inclusive/bottom-exclusive rows, left-inclusive /
right-exclusive spans, viewport clipping, negative-left UV advancement, packed
per-pixel UV stepping, and the indexed descriptor-mask expression. Regression
vectors cover those rules, including negative values. Its documented boundary
excludes the native row-run table, its flags/palette-base selection, and
DirectDraw destination writes.

`NativeFrameOptions::native_scanline_preview` selects an optional CPU preview
path. The interactive viewer toggles it with `E`; the batch renderer accepts
`--integer-scanline-preview`. That path projects mesh corners with the viewer's
current floating-point camera, quantizes them into the helper's screen inputs,
uses a CPU depth buffer, resolves indexed palette colors, and uploads the
resulting image to OpenGL. This exercises the recovered raster arithmetic
without claiming the native camera, row-run filtering, depth rules, lighting,
or final surface writes. The original OpenGL triangle path remains the
interactive default. Wireframe, atlas, grayscale-index, and raw-palette
views remain available.

The schema-9 canonical report and v18 PPM batch are generated from the
hash-pinned DAT and EXE. All 104 model/variant pairs pass geometry, texture
decode, pixel conversion, UV addressing, material binding, texture
application, component-group metadata, generated wheel geometry, GPU draw,
visible geometry, and integer scanline render stages. Every row remains
`NOT_COMPARED` against original imagery. The full [104-row stage matrix](MCR-06-STAGE-MATRIX.md)
includes the new integer-scanline result. The 104-vehicle catalog and
four-vehicle picker review show the optional integer preview next to the
isolated original crops; they are qualitative comparisons because camera,
scale, runtime selection, lighting, and row-run filtering are not matched.
Variant 8 remains a livery candidate only.

The picker-specific DirectDraw resolve is implemented as a separately tested
core helper, but is not part of either viewer draw path. The normal vehicle
pass's live mode, other game-used DirectDraw formats, selected runtime DAT
variant, dynamic wheel steering/spin, and the separate type-3 component
consumer remain open.

Commands for the fresh local batch:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure
cmake --preset core
cmake --build --preset core --parallel 4
ctest --preset core --output-on-failure
python3 analysis/scripts/verify_vehicle_resources.py \
  original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 1024x768x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all --native-picker-camera \
  --integer-scanline-preview \
  --dat extracted/asphalt-duell/datfile.dat \
  --exe original/asphalt-duell/AsphaltDuell.exe \
  --report analysis/raw/mcr06-stage-matrix-textured-v18-scanline.json \
  --capture-all analysis/raw/mcr06-native-all-variants-v18-scanline
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v18-scanline.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v18-scanline \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v17-picker-camera \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md
```

The v18 batch completed with 104 resources visible and zero failures under
Mesa llvmpipe. It wrote 104 PPMs locally under ignored `analysis/raw/`; the
report and captures contain no original-game binary bytes. The updated
`main` commit `33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5` intentionally skips
public checks on Draft PRs. PR #8 remains Draft and its public `linux` check is
`SKIPPED`, which is not a validation result. The protected workflow is not on
`main`, and GitHub reports zero self-hosted runners and no configured
environment or branch protection. No remote protected pass is available.

## Open evidence requirements

- Capture and validate the actual `GetPixelFormat` return structure across
  supported modes, and trace the transformed light inputs. The current RGB565
  masks are observed from one isolated Wine run's primary-surface log. The
  picker mode-2 surface resolve and the main view's conditional mode-0 direct
  surface path are traced. A post-start Micro race sample observes mode 1,
  mask `0x6`, and zero suppressed runs; the latest screenshot viewport is
  black, so no native pixel comparison follows from it. The renderer starts
  at mode 0 and setup can change zero to mode 1 for game state `+0x16d8 == 1`,
  but the state and option value for this sample remain unknown. Confirm the
  other display formats. The optional scanline preview uses the observed
  16-bit RGB565 format and mode-2 resolve, expanded to RGB8 only for its
  OpenGL upload.
- Read the runtime mesh index at `+0x23240` and identify the producer of the
  `+0x7cd4` records. Their consumer is now traced to the type-1 indexed-bitmap
  path, separate from projected vehicle faces; the index and records are still
  not tied to the procedural type-3 cylinder, a selector-extracted part, or the
  four wheel contact points.
- Match selected geometry allocations to their source meshes. Direct runtime
  material-buffer comparisons cover rows 0–7 and match variant 8 across every
  sampled texture. The active-race Micro allocation matches its DAT 274 source
  vertex prefix by an exact `[0, 190, 0]` tuple translation, consistent with
  the statically traced mode-1 coordinate adjustment. The other seven rows'
  live coordinate transforms remain unmeasured. Runtime-centered silhouette
  scores and bounded variant-8 screen fits are recorded for all eight picker
  captures; native projection, lighting, exact scale, texture color, and
  raster parity remain unverified.
- Compare the integrated edge/span preview's pixel coverage and UV samples
  against a matched original frame. The helper regressions and 104-resource
  preview pass, but viewer projection and row-run filtering still differ from
  the captured game state, so all reference rows remain `not_compared`.
- Provision the main-only protected workflow environment and read-only runner,
  then record a remote protected CI result.

## 2026-11-02 update: generated mode-1 wheel geometry

The previous viewer-only cylinder dimensions and contact-point association are
superseded by a direct trace of the canonical mode-1 resource loader. This
update is bound to `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

Observed source path:

- `FUN_00417ae0` (RVA `0x17ae0`, evidence
  `ev_773912179f4749e8775de3b9c7cd229db101c52d3d5c1850a663eebf0e7f98a3`)
  copies the mode-1 header fields, initializes ordinary vertex group markers,
  then calls `FUN_00415be0` and `FUN_00415a40`.
- `FUN_00415be0` (RVA `0x15be0`, evidence
  `ev_eebbbc86ef2901ef09468cbe0ab7e4281b4cb72ee7f9643b84e0cb381827e670`)
  reserves 64 additional 0x1c-byte vertices for mode 1 and calls
  `FUN_00415d20` to create four groups of 16 vertices. The stored short at
  vertex `+0x1a` is the group ID 1–4.
- `FUN_00415d20` (RVA `0x15d20`, evidence
  `ev_922aaccc066a19c2b430562fac2b09c88b9078c6fd5ce97fc2a791293aefcf59`)
  writes eight angular samples, two lateral-side vertices per sample. The
  pinned instruction stream at VA `0x415dc0`–`0x415dd0` adds the float at
  `0x45c394` (`+1.0`), multiplies by radius and `0.1`, then later multiplies
  by `2560.0` at `0x45c608`. The resulting coordinates are radius × 256 ×
  `(sin(theta)+1)` for vertical and radius × 256 × `cos(theta)` for radial;
  the angular step is π/4. Lateral coordinates use the header width × 128.
  These constants are read from the hash-pinned PE image, not copied into the
  viewer as image/resource data.
- `FUN_00451f30` (RVA `0x51f30`) sets the x87 rounding-control bits to
  truncate toward zero before `FISTP`; the wheel generator adds 0.5 before
  each conversion. The viewer preserves this operation order, including for
  negative values.
- `FUN_00415a40` (RVA `0x15a40`, evidence
  `ev_84f419b987047a15add2f9275bc13c0c47f140e59c9cec58786d8facc30741a4`)
  allocates the generated face records. `FUN_00415ec0` (RVA `0x15ec0`,
  evidence `ev_e7d60f83118050eaefcdf8f2d909f72a0db32d5efa138a59cf6f768a58c5a9eb`)
  writes 13 per group: eight side quads, four triangles, and one quad whose
  selector is the extra internal texture descriptor at the DAT texture count.
  The extra descriptor is initialized by `FUN_00416620` (RVA `0x16620`,
  evidence `ev_31718532635c3d9980c6c2a5fef5fca64e74d30912637bf7f2908248d1185552`)
  using executable-owned data. Its pixel bytes are not extracted or copied;
  the later cap-material update below verifies the canonical executable hash,
  then reads and binds this descriptor as a separate renderer texture. No
  executable bytes are tracked or attached.
- `FUN_00416470` (RVA `0x16470`, evidence
  `ev_35b3ed976cd8d5d41e123cafd7ce6d5d0eb5afd1debf0a63ab8fb104389cec98`)
  chooses front/rear radius and axle offset from the group ID, reflects odd
  groups across x, then translates by half the track width, the axle value,
  and the vertical header offset. `FUN_00413a60` (RVA `0x13a60`, evidence
  `ev_59bd3d3a9de0b85306534354be07bc89e04942d4f68a01a648bd7ff3f92dc21e`)
  reads the short at vertex `+0x1a` and calls this transform for the marked
  vertices before projected bounds and faces are consumed.

`FUN_00416470` also applies the wheel-group angle fields: it rotates each
marked group around axis 0 by negative object `+0x288`, then applies object
`+0x284` around axis 2 for groups 1 and 2. The pinned `FUN_00413380`
initializer (RVA `0x13380`, Evidence
`ev_3221e985489b891b7bb4ffc300419ac9171f37f93290187d1cd1f3d8be4929cb`)
sets both fields to zero. In the normal projected scene-list path,
`FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a`)
sets `+0x284` and `+0x288` from queue bytes `+0x1e` and `+0x1f`, each
multiplied by `0.024543691` radians. The picker setup uses `FUN_00413450`
(Evidence
`ev_4a96e859a6091c3d7394fecec919fbc0a73cec0e52711c33ab46fb1329144096`),
which runs the zeroing initializer; its traced callback calls
`FUN_00413700` and `FUN_004137a0` directly without the normal scene-queue
update. This supports zero-angle generated wheels for the picker review path,
but the live field values at any captured frame were not read. The normal
vehicle pass's runtime group angles and movement behavior remain unverified.

The implementation generates all 64 vertices and 52 faces per canonical
resource and applies the static zero-steering/zero-spin placement. The cap
material is detailed in the later update below; dynamic wheel animation remains
unverified. The detached type-3 mesh and separately queued object ID at
`+0x23240` remain unlinked to this loader path; that unresolved queue is not
needed to establish the mode-1 generated wheel mesh.

Regression coverage checks the 64/52 counts, front/rear axle and radius
selection, reflected side positions, vertex conversion rounding, group IDs,
side face indices, cap selector, display bounds, and back-face-culling render
coverage. Dev CTest passed 18/18. Fresh Xvfb/llvmpipe run v11 rendered 104/104
visible with zero failures. Schema 7 reports the wheel geometry stage as
`pass` for all 104 and the wheel material stage as `unverified` for all 104;
all other reported viewer stages also pass 104/104. The reference status
remains `not_compared` for every model/variant because camera, scale, lighting,
runtime variant, and rasterization are not matched. The new report and PPMs
remain ignored under `analysis/raw/`; the tracked [full matrix](MCR-06-STAGE-MATRIX.md)
contains only summaries and per-resource pipeline counts.

The refreshed eight-row sheet (`vehicle-variant-review-v16.png`), rows 2–5
all-variant sheet (`mcr06-variants-rows2-5-review-v3.png`), and 104-resource
catalog (`vehicle-catalog-104-native-wheels-v11.png`) compare the new viewer
renders against existing isolated original-game captures. These remain
qualitative; no matrix row changes to `compared_match` or `compared_mismatch`.

## 2026-11-02 update: selected DirectDraw runtime format

The isolated run at
`analysis/raw/runtime-traces/mcr03/followup/20261102T015049Z-877194/` passed
the headless Xvfb isolation smoke test and verified the read-only ISO, EXE, and
DAT hashes before and after launch. In `wine.log`, `ddraw4_SetDisplayMode`
sets 640×480 at 16 bpp (line 12427). The primary-surface creation request
reports `DDPF_RGB`, 16 bpp, and masks `R=f800`, `G=07e0`, `B=001f` (lines
12431–12436). A subsequent DirectDraw backbuffer lock returns a 640×480
surface with pitch 1280 and the same masks (lines 12687–12695). The isolated
Wine enumerator also lists 32-bit and 8-bit modes, but the game selects 16 bpp
in this run; enumeration is not evidence that the game used those formats.

This run is pixel-format evidence only. Its scheduled clicks did not reach the
vehicle picker, its screenshot remains a main-menu capture, and the runner
ended with status 1 after X11 `BadWindow` during bounded process teardown. It
does not capture the normal vehicle renderer's live `+0x174` mode or establish
appearance parity. The isolated log and screenshot remain ignored; the
hash-pinned binary and DAT were unchanged.

## 2026-11-02 update: executable-backed wheel-cap texture

This update remains bound to the canonical executable SHA-256 listed above.
Static RE evidence now joins the generated cap face to its sampled texels:

- `FUN_00415ec0` (RVA `0x15ec0`, evidence
  `ev_db0c012b16cf5e7bdc85bcbc99e7946d78a164cd70ac234ad70d31d43bbb0ea2`)
  sets the cap face's extra descriptor selector and writes packed corners
  `(0,0)`, `(64<<8,0)`, `(64<<8,16<<6)`, `(0,16<<6)`. The consumer uses
  U/256 and V/64, covering the descriptor's 64×16 texels.
- `FUN_00416620` (RVA `0x16620`, evidence
  `ev_31718532635c3d9980c6c2a5fef5fca64e74d30912637bf7f2908248d1185552`)
  references the executable-owned descriptor at VA `0x461078`. Address
  mapping evidence `ev_aefe2916f14290c9457dbf31fe08eda122f7d73ae0ec281d8827a33b481aad4`
  maps it to file offset 397432; pixel-data mapping evidence
  `ev_012aada634db271265130151a6cf9cc794a03882dcfb2381b220b7f0f1249e27`
  maps VA `0x4610c8` to file offset 397512. The descriptor contains 4 header
  words, 16 palette words, and 1024 indexed samples.
- `FUN_004153d0` (RVA `0x153d0`, evidence
  `ev_4bb06af72a4c798f8abd2b5a017d30f55110da72b50e6358f0153178d4f316e`)
  builds its 32-level ramp with integer `(channel * (level + 5)) / 36`.
  Palette high/middle/low bytes map to red/green/blue. This order is
  cross-checked by `FUN_00417ae0` (evidence
  `ev_e2d3756c21c4be70d065ced0f63d5e42a6b39d31965ebe5dc5f43bf6eb79e8d8`)
  and the face channel/width mapping in `FUN_00415550` (evidence
  `ev_2e1264eb092ff40ebafe9bfb7dc0cb9f6ca899ededa2fe5b4d1dfb50c271303d`).
- The portable loader accepts the descriptor only from the pinned executable
  hash and validates dimensions, mask, palette count, data length, and all
  sample indices. The renderer binds the cap texture with its own palette
  range. Wireframe, atlas, grayscale-index, and raw-palette diagnostic modes
  remain available. The loaded region is read in place; no proprietary sample
  or palette bytes are tracked or published.

The latest schema-9 report is
`analysis/raw/mcr06-stage-matrix-textured-v18-scanline.json`, with 104 PPM
captures under `analysis/raw/mcr06-native-all-variants-v18-scanline/`.
Xvfb/llvmpipe rendered all 104 resources visible with zero failures. Geometry,
texture decode, pixel conversion, UV addressing, material binding, texture
application, component-group metadata, wheel geometry, cap UVs, cap material,
GPU draw, visible geometry, and integer scanline rendering each pass 104/104.
The report records four generated wheel groups, 64 vertices, and 52 faces per
resource. The optional camera applies the traced body transform at the initial
90-degree angle, then orthographically fits the bounds. Dev CTest passed
18/18 and the graphics-free core suite passed 16/16. The latest sheets are
`vehicle-catalog-104-integer-scanline-v18.png` and
`vehicle-picker-review-integer-scanline-v18.png` under ignored
`analysis/raw/mcr06-pr-evidence/`.

These are viewer pipeline results. The scanline helper applies the traced
integer edge/span and UV arithmetic, but it does not generate native per-view
row runs, reproduce their visibility flags, or write to the locked DirectDraw
target. Wheel spin/steering, live variant selection, normal renderer mode,
native viewport projection and exact lighting, the runtime picker angle, and
matched scanline output remain unverified. The available original picker
captures still do not match the viewer's full render state, so reference
comparison remains `not_compared` for all 104 resources. PR #8 remains Draft
with recommendation NEEDS FOLLOW-UP. The public `linux` check is intentionally
skipped by the updated `main` Draft-PR condition; GitHub reports no branch
protection or environment and zero self-hosted runners, so the main-only
protected canonical-asset workflow has no remote result yet.

## 2026-11-02 update: picker pose and silhouette candidates

The scheduled isolated run
`analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/` yielded
five Kleinwagen picker poses at 52–56 seconds. A 37-angle, 10-degree-step
viewer sweep was captured for DAT 279 (variant 0) and DAT 287 (variant 8).
`analysis/scripts/score_mcr06_picker_silhouette.py` independently crops and
normalizes the vehicle silhouettes, then ranks each sweep by intersection over
union. This chooses angle candidates only; it does not align projection,
physical scale, pixel placement, lighting, depth, row-run visibility, or the
live selected DAT variant.

| Original capture | Variant 0 best angle / IoU | Variant 8 best angle / IoU |
| --- | ---: | ---: |
| 52 s | 330° / 0.786 | 90° / 0.629 |
| 53 s | 0° / 0.778 | 0° / 0.687 |
| 54 s | 50° / 0.823 | 50° / 0.860 |
| 55 s | 90° / 0.779 | 90° / 0.760 |
| 56 s | 120° / 0.770 | 290° / 0.638 |

Variant 0 has the higher silhouette score for four frames; variant 8 has the
higher score for one. The earlier color-histogram ranking favors variant 8.
These different rankings keep both as review observations and identify neither
as the runtime selection. The full per-angle scores are in the ignored
`analysis/raw/mcr06-angle-review-v1.json`; the visual summary is
`analysis/raw/mcr06-pr-evidence/vehicle-picker-angle-review-v1.png`. Neither
artifact changes any stage-matrix reference result: all 104 rows remain
`NOT_COMPARED`.

## 2026-11-02 update: fresh 104-resource render after row-run helper

At feature-branch commit `8f56325`, a fresh headless Xvfb/llvmpipe run wrote
schema-9 report
`analysis/raw/mcr06-stage-matrix-textured-v19-rowrun.json` and 104 PPMs under
`analysis/raw/mcr06-native-all-variants-v19-rowrun/`. All 104 resources were
visible with zero failures; geometry, texture decode, pixel conversion, UV
addressing, material binding, texture application, component-group metadata,
wheel geometry/material, GPU draw, visible geometry, and integer scanline
render each pass 104/104. The v19 PPMs are byte-identical to the attached v18
captures, so the existing GitHub visual attachments remain current.

The tracked matrix is regenerated from v19 and records visibility masks as
`NOT_APPLIED` and original-image references as `NOT_COMPARED` for all 104 rows.
The visibility-grid helper is not part of the viewer draw path; this run
confirms the textured renderer remains stable after its addition, not native
visibility parity or appearance compatibility.

## 2026-11-02 runtime debugger attach probe

The isolated run `analysis/raw/runtime-traces/mcr03/followup/20261102T054258Z-992386/`
used the canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The private Xvfb isolation smoke passed before the game launch. Wine GDB
attached to the running process after 23 seconds and installed breakpoints at
VA `0x401d59` (picker selector path) and VA `0x41ed10` (shared view setup).
Neither breakpoint produced a selector or renderer-mode value. During the
debugger session Wine recorded an unhandled `c0000005` at `0xffbc11b0`; the
game window disappeared before the remaining scheduled picker inputs and no
final picker screenshot was produced. The trace does not establish whether
the debugger caused that exception, and it supplies no runtime value evidence.
The runner verified the pinned executable and DAT hashes after the session.

This probe is excluded from appearance and compatibility results. The live
picker variant, normal-view renderer mode, and matched-frame comparison remain
unresolved; the existing isolated captures and all 104 `NOT_COMPARED` matrix
entries are unchanged.

## 2026-11-02 update: verify v19 matrix and existing PR visuals

Rechecked the schema-9 v19 report and captures bound to the canonical
executable and DAT hashes above. Both v18 and v19 contain the same 104 PPM
filenames, and every capture is byte-identical across runs. The v19 report
records 104 visible resources and zero failures. Regenerating
`analysis/evidence/MCR-06-STAGE-MATRIX.md` from the v19 report and captures
produced no diff.

Regenerated the eight-label picker sheet, rows 2–5 variant sheet, 104-vehicle
catalog, and four-vehicle picker comparison from v19. Each PNG is both
byte-identical and pixel-identical to the current v18 visual attachment. The
existing GitHub attachments therefore remain current; no duplicate upload was
made.

PR #8 remains Draft, based on `main`
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`. Its public `linux` check is
`SKIPPED` under the Draft-PR policy. The default branch exposes only the public
CI workflow; GitHub reports zero self-hosted runners, zero environments, and
no branch protection. The protected canonical-asset workflow has no remote
result. Keep the PR Draft with recommendation `NEEDS FOLLOW-UP`.

## 2026-11-02 update: decode selector-backed visibility payloads

The selector table can return 50 DAT IDs: 0–39 and 41–50. The initial object
pair (0,0) maps to ID 0, but no runtime pair was captured. Ghidra evidence for
FUN_0044c6f0 and FUN_0044c0c0 now bounds the grid subset: one signed byte per
cell, a signed relative span pointer for each cell, and three-byte packed
records for cells marked -1. Code 0 emits no span; -1 follows its terminated
record list; any other signed-byte value emits a full 32-pixel tile span on
each of 32 rows. The low code bit selects one of two palette-ramp bases in the
pixel consumer, while the current view group mask remains unobserved.

The metadata-only audit in
analysis/evidence/mcr06-visibility-resource-audit.json is reproducible with
analysis/scripts/inspect_mcr06_visibility_resources.py. It verifies all 50
selector candidates against the canonical DAT hash, including grid extents,
cell counts, span-pointer bounds, row indices, and list terminators. Across
the candidates it decoded 551,660 cells, 61,109 indirect-span cells, and
1,821,529 packed records with zero bounds or termination failures. No source
payload bytes are written to the report. The format subset and exact field
limits are documented in formats/ASPHALT-DUELL-VISIBILITY-MAP.md.

This resolves static run-code expansion and decodes every resource reachable
from the lookup table. It does not identify which resource or view mask was
active in the captured picker frame, and the viewer still does not apply the
row runs. Matrix visibility masks remain NOT_APPLIED and all original-image
comparisons remain NOT_COMPARED.

## 2026-11-02 update: fresh no-debug picker comparison

A new isolated Xvfb smoke passed at
analysis/raw/runtime-traces/mcr03/followup/20261102T061009Z-997665/. A bounded
60-second game replay without a debugger reached the picker and captured
frames at 53–56 seconds under
analysis/raw/runtime-traces/mcr03/followup/20261102T061033Z-997828/. The
53-second frame displays Kleinwagen and its yellow livery; the application
continued through the scheduled capture window and was stopped by the
configured timeout. Wine again logged SetDisplayMode(640, 480, 16).

The fresh frame was ranked against the DAT 279 variant-0 and DAT 287
variant-8 angle sweeps. The normalized silhouette IoU is 0.778 for variant 0
and 0.687 for variant 8 at their respective best angles of 0 degrees. The
visual color and decal match still favors variant 8, while the silhouette
metric favors variant 0. This conflict leaves runtime selection unverified.
The local review sheet is
analysis/raw/mcr06-fresh-kleinwagen-review-20261102.png; the score report is
analysis/raw/mcr06-fresh-kleinwagen-silhouette-20261102.json. Neither result
changes any stage-matrix reference status.

## 2026-11-02 update: isolated race-start vehicle capture

Run `analysis/raw/runtime-traces/mcr03/followup/20261102T063859Z-1002774/`
passed the runner's private-Xvfb isolation smoke and used the pinned read-only
ISO. The menu sequence selected Kleinwagen, advanced to track selection, and
started a race. The scheduled 115-second frame shows the yellow vehicle at the
start line in the live gameplay view. The bounded process ended at its
configured 120-second deadline with status 124; repository and mounted EXE/DAT
hashes matched before and after.

During this run Wine logged a locked 640×480 backbuffer, 1280-byte pitch, and
RGB565 masks. This is a useful normal-gameplay scene and display-format
observation, but it does not expose renderer field `+0x174`, the live DAT
variant, the selected visibility-map ID, or the view-group mask. The vehicle
is small in the top-down camera, so this frame is not suitable for a matched
pixel comparison. All 104 reference rows remain `NOT_COMPARED`; visibility
masks remain `NOT_APPLIED`. The review image is stored locally at
`analysis/raw/mcr06-isolated-race-start-20261102.png` and is separately
attached to Draft PR #8.

## 2026-11-02 update: runtime selector probes and row-2 candidate comparison

The no-debug run
`analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/` passed
the private-Xvfb smoke and completed its bounded 120-second run. Its post-run
repository and mounted EXE/DAT hashes match the canonical values above. The
115-second capture remains in the car picker on `Straßenkreuzer, schlechte
Kurvenlage, keine Beschleunigung, aber schnell`; the scheduled clicks did not
advance to gameplay. It is an isolated picker observation, not a race capture
or a read of the selected DAT resource.

Compared with the v19 model-row-2 viewer catalog, the picker thumbnail ranks
DAT 261 / variant 8 first under all four color-histogram settings. The ignored
machine-readable result is
`analysis/raw/mcr06-variant-color-ranking-v5-new-row2.json`. This extends the
variant-8 livery candidate to a fresh capture; it still does not establish the
runtime variant, camera, scale, lighting, projection, or pixel parity. The
attached comparison sheet is
`analysis/raw/mcr06-pr-evidence/vehicle-picker-street-cruiser-variant8-comparison-v1.png`.

Three bounded startup/runtime selector attempts did not produce trustworthy
live state: runs `20261102T065555Z-1005926` and
`20261102T065748Z-1006683` attempted GDB startup probing, and
`20261102T065942Z-1007449` launched under winedbg. The first lost its game
window after the GDB command stream ended; the second reported Wine exception
`0x000006ba` and lost its window; the third produced no `MCR06_*` values and
its scheduled picker frame was black. These outcomes do not establish that a
debugger caused the failures. All three probes are excluded from compatibility
results and leave the runtime renderer mode, selected DAT variant, visibility
resource, and view mask unknown. All 104 reference rows remain
`NOT_COMPARED`; visibility masks remain `NOT_APPLIED`.

## 2026-11-02 update: row-2 angle and silhouette comparison

For the fresh `Straßenkreuzer` picker run above, captured six original-game
frames at 53, 60, 75, 90, 105, and 115 seconds. Ran the tracked
`analysis/scripts/capture_mcr06_picker_angle_sweep.sh` under its private Xvfb
wrapper for model row 2, variant 0 / DAT 253 and variant 8 / DAT 261. Each
37-frame sweep records its selected resource, pinned EXE/DAT hashes, viewer
mode, and sampled angles in ignored `sweep.json` metadata. This exercises the
viewer camera and does not inspect original-game process state.

The normalized silhouette scorer ranked these best angles and intersection
over union (IoU) values:

| Original picker frame | Variant 0 / DAT 253 | Variant 8 / DAT 261 |
| --- | ---: | ---: |
| 53 s | 10° / 0.609 | 10° / 0.608 |
| 60 s | 40° / 0.770 | 40° / 0.769 |
| 75 s | 280° / 0.799 | 280° / 0.798 |
| 90 s | 160° / 0.843 | 160° / 0.841 |
| 105 s | 40° / 0.804 | 40° / 0.831 |
| 115 s | 80° / 0.825 | 80° / 0.827 |

The mean IoU is 0.7751 for variant 0 and 0.7790 for variant 8; variant 0
scores higher on four frames and variant 8 on two. The mean advantage for
variant 8 is mostly from the 105-second frame. The scorer thresholds rendered
pixels against the background, so its foreground mask includes livery pixels
as well as vehicle shape. Treat these as angle/appearance candidates only;
they do not identify the live DAT variant or establish pixel parity. All 104
reference rows remain `NOT_COMPARED`.

The contact sheet attached to Draft PR #8 is
`analysis/raw/mcr06-pr-evidence/vehicle-picker-streetcruiser-angle-candidates-v4.png`.
Reproduce the candidate sweeps, ranking, and sheet with:

```sh
MCR06_SWEEP_TAG=$(date -u +%Y%m%dT%H%M%SZ)
MCR06_SWEEP_V0="analysis/raw/mcr06-angle-sweep-model2-v0-$MCR06_SWEEP_TAG"
MCR06_SWEEP_V8="analysis/raw/mcr06-angle-sweep-model2-v8-$MCR06_SWEEP_TAG"
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 0 \
  "$MCR06_SWEEP_V0"
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 8 \
  "$MCR06_SWEEP_V8"
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-53s.png' \
  --original-image '60s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-60s.png' \
  --original-image '75s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-75s.png' \
  --original-image '90s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-90s.png' \
  --original-image '105s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-105s.png' \
  --original-image '115s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --candidate "0=$MCR06_SWEEP_V0" \
  --candidate "8=$MCR06_SWEEP_V8" \
  --output analysis/raw/mcr06-angle-review-model2-scripted-20261102.json
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-angle-review-model2-scripted-20261102.json \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-53s.png' \
  --original-image '60s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-60s.png' \
  --original-image '75s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-75s.png' \
  --original-image '90s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-90s.png' \
  --original-image '105s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-105s.png' \
  --original-image '115s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --candidate "0=$MCR06_SWEEP_V0" \
  --candidate "8=$MCR06_SWEEP_V8" \
  --title 'Straßenkreuzer picker angle candidates' \
  --subtitle 'Six poses: mean IoU 0.7751 (v0) vs 0.7790 (v8); frame winners vary and do not resolve selection' \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-streetcruiser-angle-candidates-v4.png
```

## 2026-11-02 update: v21 full matrix and refreshed review sheets

Ran the headless viewer under a private Xvfb display with Mesa llvmpipe,
`--validate-all`, `--native-picker-camera`, `--integer-scanline-preview`, and
`--capture-all`. The ignored schema-9 report is
`analysis/raw/mcr06-stage-matrix-textured-v21-20261102.json`; the ignored
104-image batch is `analysis/raw/mcr06-native-all-variants-v21-rowrun/`. The
report is tied to executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, and the
DAT hash remains
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

All 104 model/variant pairs rendered visibly with zero failures. Geometry,
texture decode, pixel conversion, UV addressing, material binding, texture
application, component-group metadata, generated wheel assembly, GPU draw,
visible geometry, and integer scanline rendering pass 104/104. The 104 v21
PPMs are byte-identical to both v18 and v19. Regenerated the 104-vehicle
catalog, four-vehicle picker comparison, eight-row picker sheet, and rows 2–5
variant sheet from v21; each is byte-identical to the corresponding v18 image.
The refreshed six-pose row-2 sheet is also byte-identical to the v4 sheet
already attached to Draft PR #8, so no duplicate media upload was needed.

The tracked [stage matrix](MCR-06-STAGE-MATRIX.md) now points to the v21 report
and contains all 104 rows. Visibility masks remain `NOT_APPLIED` and all
original-reference comparisons remain `NOT_COMPARED`; these local pipeline
passes and qualitative sheets do not establish pixel parity.

Reproduce the 104-image run and tracked matrix with:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 \
  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  timeout --signal=TERM --kill-after=3s 180s xvfb-run -a \
  -s '-screen 0 1024x768x24 +extension GLX +render -noreset' \
  ./build/dev/mcr_vehicle_viewer --validate-all --native-picker-camera \
    --integer-scanline-preview \
    --dat extracted/asphalt-duell/datfile.dat \
    --exe original/asphalt-duell/AsphaltDuell.exe \
    --report analysis/raw/mcr06-stage-matrix-textured-v21-20261102.json \
    --capture-all analysis/raw/mcr06-native-all-variants-v21-rowrun
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v21-20261102.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v21-rowrun \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v18-scanline \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md
```

## 2026-11-02 update: trace the type-3 projected line overlay

Fresh Ghidra evidence for the pinned EXE
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` resolves
the per-view type-3 queue from producer through pixel consumer. The complete
11-record export is
`analysis/raw/evidence-bundles/mcr06/mcr06-type3-line-overlay-20261102-v1.json`.

- `FUN_00411e10` (RVA `0x11e10`, Evidence
  `ev_4f8a8c28b0cbd2bfa9bac309c584b6ba8e13be2f6d7b6e393592ec1ac87fbd03`)
  walks scene records and, for record kind 3, increments the view object's
  `+0xdee8` count and writes a 40-byte queue entry containing the source record,
  three derived coordinates, and its color/flag bytes. This confirms a direct
  producer for the type-3 queue.
- `FUN_00423a20` (RVA `0x23a20`, Evidence
  `ev_9d603bc4d31f60cc74ddd7b9591e117ec0f4b8789465cef02ee740d59da9956a` in
  `mcr06-row-run-builder-loader-20261102-v1.json`) tags and projects the
  entries. `FUN_00424610` (RVA `0x24610`, Evidence
  `ev_3ce1e5becafa0197b020ddad26df3c2fc31e6e69917340eff564e05d712818f6`)
  includes them in the view's depth-ordered queue.
- `FUN_00423c50` (RVA `0x23c50`, Evidence
  `ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745` in
  `mcr06-embedded-mesh-consumer-20261102-v1.json`) routes kind 3 through
  `FUN_00437660` (RVA `0x37660`, Evidence
  `ev_c33bda17ee5ca478586a2aa316b0c627010ce421160a648314c9a5b573c465b0`).
  That helper prepares and clips a line segment. `FUN_00437750` (RVA
  `0x37750`, Evidence
  `ev_3d2490335b7fe8a0b804511dc2fe29411fdf5b15b08da8438d8719f1c6e04f49`)
  calls `FUN_004377a0` (RVA `0x377a0`, Evidence
  `ev_c7836556dade7a6a33105c002fef80a0fff5f2c354620791ce712935440d6adf`)
  to rasterize the segment with integer stepping.
- `FUN_004379a0` (RVA `0x379a0`, Evidence
  `ev_e846a4b8bd34ca2d2151f3dc153c57f5c3b4b520531b5f48c6173b875a42b5a7`)
  tests the row-run mask and blends masked 16-bit color channels into the
  per-view pixel buffer. It is a line-overlay pixel consumer, separate from
  the textured projected-face and indexed-bitmap routes.

The trace resolves the type-3 queue's role as a projected line-overlay path.
It does not identify the source records as the detached type-3 cylinder
component, the four rolling contact points, or the generated wheel mesh. The
supported wheel reconstruction remains the statically generated four groups;
steering and spin remain unverified.

The development build needed no work and the fresh dev CTest run passed 19/19,
including the canonical 104-resource appearance validator. The graphics-free
core build reconfigured successfully and its CTest run passed 17/17. The v21
schema-9 report and captures regenerated the tracked 104-row stage matrix with
no diff. Its pipeline statuses remain 104/104 passes, visibility masks
`NOT_APPLIED`, and original-image comparisons `NOT_COMPARED`.

On PR #8, `main`'s Draft policy correctly leaves the public `linux` check
`SKIPPED`; this is expected, not a validation result. GitHub still reports no
protected runner, environment, or branch protection, and the protected
canonical-asset workflow is not available from `main`. The PR remains Draft
with recommendation `NEEDS FOLLOW-UP`.

Fresh Ghidra body records for the pinned EXE
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` add a
hash-bound check of the picker projection path. Their six-record,
zero-unknown export is
`analysis/raw/evidence-bundles/mcr06/mcr06-picker-projection-fidelity-20261102-v1.json`:

- `FUN_00413450` (RVA `0x13450`, Evidence
  `ev_75be0703505b6056c907e90680e0c3bd831b4e3cb75f106b38b084f1bcf4f56c`)
  configures projection mode 2; with parameter 9 set to 25, its traced setup
  supplies row scales `(50, 45, 25)`.
- `FUN_00413700` (RVA `0x13700`, Evidence
  `ev_b849b1716c7735920fdc974ea4fe15a82d1bd98d821c11cee85572887b4c7215`)
  routes geometry through `FUN_00413a60` (Evidence
  `ev_977c69f0e57eb48bf79b46d3a2fd50ce4be1cfaa4df3b6cb2018e50d72b903`)
  and `FUN_004156c0` (Evidence
  `ev_324c048d30ae25e6c12ee4568f5d4d02fc285811e49242decd9916dbfc1f9649`)
  for group transforms/bounds and clipping.
- `FUN_00416470` (RVA `0x16470`, Evidence
  `ev_78088050fdc9fe8d4b72b3ad4b24c2102097197e793c9ef2875a738a7bf9650a`)
  uses the group-zero matrix at `+0x204`; `FUN_00425200` (RVA `0x25200`,
  Evidence `ev_fe185e00abb3dd8db55c8a0d4775a1ec1c001c4390a17bd28262e9e70a0d8d9d`)
  confirms the matrix row scales.

These bodies narrow the picker projection and clipping path; they do not
establish a matched native viewport/raster frame. The main-view textured face
consumer and its DirectDraw destination are separately traced above. The
visibility-map ID at a captured frame, live group-mask value, normal-view
mode, runtime angle/variant, and pixel-for-pixel reference comparison remain
open.

## 2026-11-02 update: fresh Kleinwagen candidate and bounded GDB attach

Private-Xvfb run `20261102T081358Z-1021723` passed the isolation smoke check
and verified both pinned files before and after execution. The game remained
in the Kleinwagen picker; its captured thumbnail is in
`analysis/raw/runtime-traces/mcr03/followup/20261102T081358Z-1021723/screen.png`
(SHA-256 `8abfe1c887ee063807f41a30d5a9fc1cc98afe96c59b1c02319d26d9151aef1e`).
The Wine trace records a 640×480×16 DirectDraw surface with RGB565 masks.

The 13-resource comparison report
`analysis/raw/mcr06-variant-color-ranking-v6-runtime-probe.json` ranks DAT 287
/ variant 8 first for all four color-histogram configurations. Its Jensen–
Shannon divergences are 0.27831433 (`h18_s45_v28`), 0.34530534
(`h36_s45_v28`), 0.08777164 (`h24_s65_v32`), and 0.22226211 (`h36_s80_v40`).
This is consistent with the earlier candidate but remains color-only: the picker
thumbnail and viewer differ in camera, scale, lighting, and rasterization. The
comparison sheet
`analysis/raw/mcr06-pr-evidence/vehicle-variant-review-runtime-probe-v1.png`
shows that capture beside all 13 viewer variants. It does not establish the
runtime DAT selection; all 104 original-image comparison rows remain
`NOT_COMPARED`. The sheet is attached to [Draft PR #8](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/8)
as a [GitHub-hosted image](https://github.com/user-attachments/assets/cf2a6389-8f2b-4d47-8381-bafed33489de).

The bounded Wine GDB probe
`20261102T082045Z-1024592` matched the unnamed picker child to the pinned EXE's
mapped image range (`0x00400000–0x0047ffff`) and attached to WPID `0x000000fc`.
GDB set a breakpoint at `FUN_0044ee10` (RVA `0x4ee10`), but the process exited
with status `0xc0000005` before reaching it. The cause is undetermined, no
`MCR06_VARIANT` value was produced, and the debug session supplies no live
selector evidence. Renderer mode, selected DAT variant, visibility-map ID,
view mask, and matched original-image parity remain open.

## 2026-11-02 update: RGB565-resolved 104-resource preview and picker comparisons

The optional integer-scanline preview now stores its resolved colors in the
observed RGB565 layout, invokes the portable 2× compositor, then expands the
result for the OpenGL upload. The helper has explicit RGB packing/unpacking
regressions, and the earlier graphics-free mode-1 resolver coverage remains.
Wireframe, texture atlas, grayscale-index, and raw-palette diagnostics remain
available. This update does not connect the preview to the locked DirectDraw
surface or apply the runtime row-run masks. The source selector, projected
corner, UV, pixel consumer, and DirectDraw traces remain documented above,
including their pinned executable SHA-256 and function RVAs.

The fresh private-Xvfb/llvmpipe v22 batch used the hash-pinned DAT and EXE and
captured all 104 model/variant combinations. Its schema-9 report is
`analysis/raw/mcr06-stage-matrix-textured-v22-20261102.json`; the ignored PPM
batch is `analysis/raw/mcr06-native-all-variants-v22-rgb565-resolve/`. All 104
resources were visible with zero failures. Geometry, texture decode, pixel
conversion, UV addressing, material binding, texture application,
component-group metadata, generated wheel geometry, cap UV/material, GPU draw,
visible geometry, and integer scanline render pass 104/104. The v22 PPMs differ
from v21 after the RGB565 mode-2 resolve. The regenerated tracked matrix keeps
visibility masks `NOT_APPLIED` and every original-image comparison
`NOT_COMPARED`; pipeline success is not evidence of image parity.

The v22 comparisons refresh the all-104 catalog, four-vehicle picker review,
eight-row candidate sheet, rows 2–5 all-variant sheet, and Kleinwagen 13-variant
sheet. The eight-row color-only report ranks variant 8 first for every row
under each of four hue-histogram settings. For the fresh Kleinwagen crop, the
v22 report's divergences are 0.28938633, 0.34291812, 0.33709266, and 0.20298918
for `h18_s45_v28`, `h36_s45_v28`, `h24_s65_v32`, and `h36_s80_v40`. These are
livery candidates only; they do not identify the runtime selector, and they
do not compare geometry, camera, lighting, or pixel placement.

The angle-capture helper now waits for each picker-angle title change before
sending the next key. It captured 37 angles for DAT 253 / variant 0 and DAT 261
/ variant 8, then matched six isolated Straßenkreuzer picker poses. Mean
normalized silhouette IoU is 0.7665 for variant 0 and 0.7662 for variant 8;
variant 0 ranks higher in two poses and variant 8 in four. The near-equal means
and per-pose split remain qualitative because masks include livery and
normalize scale and framing. The v22 score report and contact sheet are
`analysis/raw/mcr06-angle-review-model2-rgb565-resolve-v22.json` and
`analysis/raw/mcr06-pr-evidence/vehicle-picker-streetcruiser-angle-candidates-rgb565-resolve-v22.png`.

A second v22 sweep compares the five Kleinwagen picker frames from run
`20261102T044346Z-980451` against DAT 279 / variant 0 and DAT 287 / variant 8.
The best normalized silhouette candidates give mean IoU 0.7857 for variant 0
and 0.7985 for variant 8; variant 8 ranks higher in four of five frames. These
masks also include livery and normalize scale/framing, so the result is still
qualitative. The report and sheet are
`analysis/raw/mcr06-angle-review-model1-rgb565-resolve-v22.json` and
`analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-rgb565-resolve-v22.png`.

Fresh local validation after the renderer update passed the dev build and
CTest 19/19, including the canonical 104-resource appearance validator; the
graphics-free core suite passed 17/17. PR #8 remains Draft with recommendation
`NEEDS FOLLOW-UP`. The public `linux` check is `SKIPPED` by `main`'s Draft-PR
policy, as expected; this is not a validation pass. No remote protected result
is available because the protected workflow, environment, runner, and branch
protection are not configured on `main`.

## 2026-11-02 update: pinned 8.8 matrix-coefficient conversion

The picker matrix conversion is now implemented from the pinned executable's
instruction trace. For EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00416470` (RVA `0x16470`, Evidence
`ev_78088050fdc9fe8d4b72b3ad4b24c2102097197e793c9ef2875a738a7bf9650a`)
copies the group-zero `+0x204` transform and calls `FUN_004255d0` (RVA
`0x255d0`, assembly Evidence
`ev_ada0a11a5267364a78a4be2177035cfe3361035ed8931ed7c472ca199108b899`).
The coefficient instructions at VA `0x4255e0`–`0x4255f4` load a float,
multiply by the value at `0x45c620`, add the value at `0x45c1c0`, and call
`FUN_00451f30` (RVA `0x51f30`, assembly Evidence
`ev_e4fe1086ad8829daf92a9cdb2e497ae6492ff6bb91bccb2d4e882509ad80e85e`).
The two constant reads are complete and hash-bound: VA `0x45c620` is bytes
`00008043` (256.0; Evidence
`ev_14136b32e54c43ca06419ed73a2b7063245edd0ad3e7423366a0e571eb23c952`),
and VA `0x45c1c0` is bytes `0000003f` (0.5; Evidence
`ev_32b6d49a1f80f093a5aab39b9813118ea2fe738a6cb811160e4c1b5fc0ab4d55`).
In the helper, the x87 control word is changed to truncate toward zero for
`FISTP`, then restored. The observed coefficient result is therefore
`trunc(coefficient * 256 + 0.5)`, including its asymmetric negative behavior.

`native_picker_transform_matrix()` now composes the observed `(50,45,25)`
mode-2 scale and picker rotation, converts the 3×4 coefficients with that
rule, then factors out the common 25 scale for the viewer's fit. Regression
coverage checks positive and negative conversion cases and the resulting
1/6400 normalized coefficient grid. Diagnostic and default camera modes are
unchanged.

This closes coefficient quantization only. `FUN_00413a60`'s raw integer
vertex products, centering and parity adjustments, viewport clipping, live
picker angle, row masks, and exact native pixel placement are still not
reproduced. The fresh v23 report and captures are
`analysis/raw/mcr06-stage-matrix-textured-v23-20261102.json` and
`analysis/raw/mcr06-native-all-variants-v23-fixed-matrix/`: 104/104 visible,
zero failures, with all required viewer stages passing. Those pipeline passes
do not change the 104 `NOT_COMPARED` reference statuses or the 104
`NOT_APPLIED` visibility-mask statuses. Refreshed local images are
`analysis/raw/mcr06-pr-evidence/vehicle-catalog-104-fixed-matrix-v23.png`,
`vehicle-picker-review-fixed-matrix-v23.png`,
`vehicle-variant-review-all-rows-v23.png`,
`vehicle-variant-review-rows2-5-v23.png`, and
`vehicle-variant-review-fresh-kleinwagen-v23.png`.

## 2026-11-02 update: v23 isolated picker comparisons

The fixed-matrix v23 capture now replaces v22 in the local candidate reviews.
The color-only report
`analysis/raw/mcr06-variant-color-ranking-v9-fixed-matrix-v23.json` ranks
variant 8 first for each of the eight captured picker rows under all four hue
histogram settings. For the fresh Kleinwagen crop, the four Jensen–Shannon
divergences are 0.28935806, 0.34295757, 0.33710312, and 0.20311383. This is
livery evidence only; the original runtime variant remains unread.

The picker-angle helper now waits for the expected DAT title after each
selection key, avoiding a dropped-key race observed in the first v23 retry.
Fresh isolated viewer runs captured 37 angles for each of DAT 279 / Kleinwagen
variant 0, DAT 287 / Kleinwagen variant 8, DAT 253 / Straßenkreuzer variant 0,
and DAT 261 / Straßenkreuzer variant 8. The 8.8 conversion changed the
candidate renders, so the old v22 score summaries were recomputed against the
same isolated-game frames:

- Five Kleinwagen poses: mean best-angle silhouette IoU is 0.7856 for variant
  0 and 0.7984 for variant 8; variant 8 ranks higher in four of five frames.
- Six Straßenkreuzer poses: mean best-angle silhouette IoU is 0.7667 for
  variant 0 and 0.7664 for variant 8; variant 8 ranks higher in four of six
  frames.

These are qualitative angle/shape rankings. The mask includes livery pixels,
and the scorer independently normalizes scale and framing. Lighting, depth
rules, row-run visibility, confirmed runtime variant, and pixel parity remain
unmatched. The refreshed ignored reports and contact sheets are
`analysis/raw/mcr06-angle-review-model1-fixed-matrix-v23.json`,
`analysis/raw/mcr06-angle-review-model2-fixed-matrix-v23.json`,
`analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-fixed-matrix-v23.png`,
and
`analysis/raw/mcr06-pr-evidence/vehicle-picker-streetcruiser-angle-candidates-fixed-matrix-v23.png`.

The refreshed v23 visual evidence is stored locally under ignored
`analysis/raw/mcr06-pr-evidence/`: the 104-resource catalog, four-row picker
review, eight-row color candidate sheet, rows 2–5 all-variant sheet, fresh
Kleinwagen 13-variant sheet, and the two angle sheets listed above. The
reviewed captures contain game imagery only. Original-image parity remains
`NOT_COMPARED` for all 104 matrix rows, and runtime visibility masks remain
`NOT_APPLIED`.

After the coefficient change, the local development build succeeded and CTest
passed 19/19, including `mcr06-canonical-appearance-validation`. The
graphics-free core configuration rebuilt successfully and CTest passed 17/17.
The fresh remote status for Draft PR #8 is expected to remain `linux: SKIPPED`
under `main`'s current draft policy, not a pass. GitHub has no protected
environment, matching runner, or branch protection, so no protected remote
result is available.

## 2026-11-02 update: native fixed-point picker vertex stage (v24)

The remaining pre-viewport stage in `FUN_00413a60` is now implemented and
connected to the optional scanline preview's native picker camera. Evidence is
bound to the canonical `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

The assembly for `FUN_00413a60` (RVA `0x13a60`, Evidence
`ev_e9884c7a7944a02599909259f5eff67fb9da11c3e94ecab4043a9e8f8abd1bbc`)
confirms the relevant body/group-zero operations:

- The input record advances by `0x1c` bytes and reads source XYZ at `+0/+4/+8`.
  Each output row uses three signed `IMUL` products and 32-bit `ADD`
  instructions; the translation coefficient is shifted left eight bits before
  addition (`0x413b78`–`0x413bec`). The output X/Y/Z dwords are written at
  `+0x0c/+0x10/+0x14`.
- The minimum transformed X is rounded down to a 16.16 integer boundary and
  maximum transformed Y is rounded up. The object stores the selected origin
  at `+0x144/+0x148`; for nonzero projection modes an odd X origin is moved
  down one pixel, and mode 2 similarly makes the Y origin even
  (`0x413ce3`–`0x413d4a`).
- Each vertex stores X relative to that origin in 16.16, stores the Y delta as
  an arithmetic-shifted signed word, and contributes to the projected bounds
  (`0x413d70`–`0x413d81`, `0x413da4`–`0x413dcb`). Mode-2 bounds are rounded to
  even dimensions for the 2× path.

The call path is confirmed independently. `FUN_00413700` (RVA `0x13700`,
pseudocode Evidence `ev_796bf19cd1405eaba423949d9735f6e1f84881613ab434eddb05cc99244b479f`,
assembly Evidence `ev_56c36ddf5b9368ee7eefe3b729fcee215b977682e60b2d490d2e5cc4c5b88d0d`)
passes the projection mode and group-transform flag to `FUN_00413a60`, then
calls `FUN_004156c0` for viewport handling. The latter's assembly Evidence
`ev_3cde461278c8b1a73351e8a50c82926674cafcff797570d416cbe594f9623dab`
shows it applying caller offsets and clipping/translating vertices; mode 2
uses doubled offsets and adjusts geometry that crosses the viewport origin.
The picker setup values and `(50,45,25)` scale are separately recorded in
`FUN_00413450` pseudocode Evidence
`ev_2c0144b35afee3c2524c666d5a810d4ccef8225a6abc4245c7faa6fb9f6bdba3`.
The coefficient generation is still the previously documented
`FUN_00416470`/`FUN_004255d0` trace and asymmetric truncate-after-half rule.

`project_native_picker_geometry()` implements the evidenced 8.8 row products,
32-bit wrap, translation shift, X-min/Y-max origin rounding, signed-short Y
store, and mode-2 parity in graphics-free code. Tests cover negative
coordinates, even bounds, matrix translation, wrapped multiplication, and
empty input. `OrbitCamera` now exposes the exact 3×4 coefficient array so its
native picker matrix and the integer path use the same quantized coefficients.
The viewer scanline path carries source vertex indices through each face and
uses this projection when the native picker camera is active. It then fits the
transformed X/Y extent into the viewer buffer. That fit is a display
convenience; `FUN_004156c0` viewport offsets/clipping, runtime group values,
row-run masks, native lighting, and final DirectDraw placement are not claimed
as reproduced. Generated wheels are projected as static group-zero points in
this preview; per-wheel steering/spin transforms remain unsupported.

The fresh schema-9 report
`analysis/raw/mcr06-stage-matrix-textured-v24-native-projection-20261102.json`
and ignored PPMs in
`analysis/raw/mcr06-native-all-variants-v24-native-projection/` record 104
visible resources and zero failures. Geometry, texture decode, pixel
conversion, UV addressing, material binding, texture application,
component-group metadata, four-wheel assembly, cap UV/material, GPU draw,
visible geometry, and integer scanline rendering all pass 104/104. Captures
differ from v23 after the fixed-point projection stage. All 104 original-image
comparisons remain `NOT_COMPARED`; all 104 visibility-mask states remain
`NOT_APPLIED`.

The v24 color-only report
`analysis/raw/mcr06-variant-color-ranking-v10-native-projection-v24.json`
ranks variant 8 first for each of eight picker rows under all four histogram
settings. For the fresh Kleinwagen capture, its Jensen–Shannon divergences are
0.49980949, 0.51518388, 0.58227117, and 0.32113234. This is livery-candidate
evidence only. The refreshed ignored v24 catalog, four-row picker comparison,
eight-row candidate sheet, and all-row 0–12 variant comparison are
`vehicle-catalog-104-native-projection-v24.png`,
`vehicle-picker-review-native-projection-v24.png`,
`vehicle-picker-candidates-native-projection-v24.png`, and
`vehicle-variant-review-all-rows-native-projection-v24.png` under
`analysis/raw/mcr06-pr-evidence/`.

The development build and full CTest suite pass 19/19, including the
canonical-asset validator; the graphics-free core build and CTest suite pass
17/17. Draft PR #8 uses the updated main-branch policy that skips public checks
for Draft PRs, so `linux: SKIPPED` is expected and is not validation. The
protected workflow, environment, runner, and branch protection remain absent
from `main`; no remote protected result is available. The PR stays Draft with
recommendation `NEEDS FOLLOW-UP`.

## 2026-11-02 follow-up: mode-2 viewport placement and clipping

This update is bound to the canonical `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Ghidra Evidence was retained in
`analysis/raw/evidence-bundles/mcr06/mcr06-native-projection-runtime-fidelity-20261102-v1.json`.
`FUN_00413700` (RVA `0x13700`, Evidence
`ev_796bf19cd1405eaba423949d9735f6e1f84881613ab434eddb05cc99244b479f`)
stores its caller's X/Y offsets at object `+0x0c/+0x10`, calls
`FUN_00413a60`, then calls `FUN_004156c0` (RVA `0x156c0`, Evidence
`ev_6ce717c80ca46fc0f7525db4b939b4fe4eec481bf2e343276d1ce9fc9acc6166`).
`FUN_004237c0` (RVA `0x237c0`, Evidence
`ev_0a086244610ae093ac905de0fa62ccdf1cd0bf2fa52396b9b7d95dfec9307e67`)
passes the renderer dimensions and mode into `FUN_00413450`; this establishes
the viewport configuration flow but does not establish the live picker
offsets selected at runtime.

The mode-2 branch of `FUN_004156c0` is corroborated against assembly in the
same function body (`0x4156c0–0x415a3f`): it adds twice the Y offset to the Y
origin at `0x4158ad–0x4158b9`, translates signed-short vertex rows and trims
the height when the top crosses zero at `0x4158c2–0x4158fa`, and clips the
bottom against viewport height at `0x415902–0x415920`. It then adds twice the
X offset at `0x415926–0x415932`, translates 16.16 vertex X values and trims
width when the left crosses zero at `0x41593b–0x41598a`, and clips the right
edge against viewport width at `0x41599e–0x4159b0`. The return path rejects an
empty clipped extent at `0x4159c2–0x4159dc`; the nonempty path sets the
intermediate-buffer pitch at `0x4159dd–0x415a26`. The mode-2 `CDQ/SUB/SAR`
sequences implement truncation toward zero for negative odd half-coordinates.

`apply_native_picker_viewport_mode2()` ports these placement, translation,
parity, clipping, and empty-result rules in graphics-free code. Regression
cases cover centered placement, each of the four clipping edges, vertex
translation, negative odd half-coordinate truncation, even-extent correction,
and an object outside the viewport. The optional viewer supplies
centered offsets as display inputs and maps the returned logical origin into
its 2× backing buffer. It no longer rescales projected geometry to fill the
window. Thus the native clipping operation is implemented, but the viewer's
chosen center offsets are not claimed as the original game's live object
coordinates.

The new schema-9 report
`analysis/raw/mcr06-stage-matrix-textured-v25-native-viewport-20261102.json`
and 104 ignored captures in
`analysis/raw/mcr06-native-all-variants-v25-native-viewport/` are bound to the
canonical EXE and DAT hashes. All 104 rows pass geometry, decode, RGB565
conversion, UV addressing, material binding, texture application, component
group metadata, four-wheel geometry, cap UV/material, GPU upload, visible
geometry, integer scanline rendering, and mode-2 viewport clipping. All 104
capture comparisons remain `NOT_COMPARED`; all visibility masks remain
`NOT_APPLIED`.

The refreshed eight-row color report
`analysis/raw/mcr06-variant-color-ranking-v11-native-viewport-v25.json` ranks
variant 8 first in all 32 hue-histogram comparisons. A fresh 37-angle sweep
for Kleinwagen variants 0 and 8 was compared against five isolated picker
poses from run `20261102T044346Z-980451`. The independently normalized best
silhouette means are 0.7776 and 0.7778 for variants 0 and 8; variant 8 scores
higher in four of five poses. These low-margin candidate rankings include
livery pixels and do not establish the live DAT variant, projection, lighting,
or pixel parity. Updated local sheets are
`vehicle-catalog-104-native-viewport-v25.png`,
`vehicle-picker-candidates-native-viewport-v25.png`,
`vehicle-variant-review-all-rows-native-viewport-v25.png`, and
`vehicle-picker-kleinwagen-angle-candidates-native-viewport-v25.png` under
`analysis/raw/mcr06-pr-evidence/`.

After these source edits, the development build and CTest pass **19/19**,
including the canonical 104-resource validation. The fresh matrix records
104/104 native viewport clipping passes. GitHub's current `main` commit is
`33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`; its Draft-PR policy intentionally
skips the public check, so PR #8 reports `linux: SKIPPED`. This is expected
policy behavior, not a validation pass. The protected asset workflow remains
absent from `main`, with no protected environment, matching runner, or branch
protection configured.

## 2026-11-02 follow-up: delayed picker selector probe

Two bounded private-Xvfb runs used the canonical, read-only mounted ISO and
passed the runner's isolation smoke and pinned file hashes. The no-debug run
`20261102T103241Z-1047034` captured the splash at 13 seconds, the player setup
at 30 seconds, and the car picker at 55 seconds. Its Wine task list showed one
unnamed process (PID 236; 218,896 KiB), alongside `explorer.exe`.

The follow-up run `20261102T103509Z-1047874` used the same picker inputs and
attached after the picker appeared. GDB connected to WPID `0x00ec`, installed
a hardware breakpoint at `FUN_0044ee10` (VA `0x0044ee10`, RVA `0x4ee10`), and
continued. The process later exited with `0xc0000005` before the breakpoint
printed a selector value; none was recorded. GDB's `info proc mappings`
command could not identify the remote process PID. Captures at 41 and 46
seconds show the picker; the scheduled 55-second capture failed after the
process exited. The no-debug run remained alive through its 55-second capture.
This timing correlates the exit with the attach attempt, but does not establish
its cause. It is not evidence for a runtime selector or copy-protection
behavior.

The ignored per-run logs and captures remain under `analysis/raw/`; no runtime
image or trace was published. Runtime DAT selection, picker offsets, row-mask
selection, and matched pixel parity remain unverified. The schema-9 v25 matrix
was regenerated from its pinned report and 104 PPMs with no tracked diff. A
fresh dev CTest run passed 19/19, including the canonical 104-resource
validator; core CTest passed 17/17.

## 2026-11-02 follow-up: selector lookup and WOW64 attach failure

This follow-up uses the canonical `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Fresh
Ghidra pseudocode for `FUN_0044ee10` (RVA `0x4ee10`, Evidence
`ev_6a68e4bb74ab2d43ca518667f3cd562ad1ec3b00b3896225e313c054978fe113`)
clarifies that the earlier breakpoint target is a table lookup, not an
established picker input callback. Its first argument selects a table row. A
second argument of `-1` reads the row's base entry; otherwise
`DAT_0046c990[second_argument]` contributes an indexed column offset. The row
stride is 13 dwords (`0x34` bytes), and a `-1` override falls back to the base
entry.

The sole direct caller is `FUN_00407ce0` (caller Evidence
`ev_514b10a83047654941222f3254be8171ec24ac0f4efd86616f572bed264d6c5b`). Its
assembly calls `FUN_0044ee10(param_2,param_3)` at VA `0x408075` and stores the
result at object `+0xb00` (assembly Evidence
`ev_515321f840d037b1f9c8a74749dfe7600b40a15588ea30c9bd735f7cbde00390`,
pseudocode Evidence
`ev_1ebe5bbcc63df19792fb3bf4ee90156956b19731046150875df21d9eb37eb128`).
`FUN_00407ce0` is called from `FUN_00421f10`, `FUN_00422290`, and
`FUN_004229f0` (caller Evidence
`ev_9ee87013f5b9042c0f3fcf8ab33819df45274715a5d94892c2d52c9f81a62bee`).
`FUN_0041ac40` dispatches to those scene setup paths according to its mode
field at `+0x3034` (pseudocode Evidence
`ev_b065844536858a592efff41799b4684b822f01f37918ec1f02738ee5270ac413`). This
static path does not prove that a particular lookup instance is the vehicle
currently shown in the picker or identify the live selector value.

The follow-up runtime controls narrow, but do not resolve, the attach failure.
The no-debug run `20261102T103241Z-1047034` remained at the picker through its
55-second capture. With GDB attached at the picker, the hardware-breakpoint run
`20261102T103509Z-1047874` and the no-breakpoint `continue` run
`20261102T104926Z-1050781` both ended with a WOW64 access violation before a
selector value was recorded. An immediate-detach run with the car-cycle input
(`20261102T105125Z-1051657`) showed Wine's program-error dialog. In
`20261102T105332Z-1052467`, immediate detach without cycling the car was
followed by a purchase-button input; the next capture showed a different UI
state without that error dialog. This is a debugger-correlated failure on the
car-cycle path, not evidence that the original game fails there.

The final isolated run `20261102T105741Z-1054108` captured Wine's error
details after the car-cycle input: `couldn't load main module (18)` and
`Unhandled exception: page fault on read access to 0xffbc11b0 in wow64 32-bit`.
The displayed backtrace reports no code at `0xffbc11b0` and continues through
`ntdll` offsets `+0x4ec7` and `+0x5025d`; it contains no game-module frame.
Therefore the GDB attach/resume route is not suitable evidence for the
runtime picker selector. The cause of the debugger-correlated fault is
undetermined. All logs and captures remain ignored under `analysis/raw/`.

The fresh Ghidra records are retained in
`analysis/raw/evidence-bundles/mcr06/mcr06-selector-render-followup-20261102-v1.json`.
The v25 stage matrix still regenerates without a tracked diff: all 104 viewer
rows pass, while original-image comparisons remain `NOT_COMPARED` and runtime
visibility masks remain `NOT_APPLIED`. Runtime DAT selection, picker offsets,
row-mask selection, and matched pixel parity remain open.

## 2026-11-02 follow-up: v25 angle candidates for four picker vehicles

Four representative original picker crops were scored against matching-model
v25 sweeps for DAT variants 0 and 8. The original captures are from isolated
Wine runs: Micro (`20261101T211102Z-814519`), Kleinwagen
(`20261102T042746Z-976144`), Meloreas (`20261101T154802Z-745637`), and Hengst
(`20261101T154133Z-743834`). Each viewer sweep contains 37 captures at
10-degree yaw steps and its `sweep.json` records the pinned EXE/DAT hashes.

| Picker row | Variant 0 best angle / IoU | Variant 8 best angle / IoU |
| --- | ---: | ---: |
| Micro (model 0) | 100° / 0.795740 | 100° / 0.805876 |
| Kleinwagen (model 1) | 280° / 0.778276 | 280° / 0.788173 |
| Meloreas (model 6) | 120° / 0.632629 | 120° / 0.631618 |
| Hengst (model 7) | 280° / 0.809113 | 280° / 0.807461 |

The four-crop mean is 0.7539 for variant 0 and 0.7583 for variant 8, with two
rows favoring each candidate. These are silhouette candidates only. Both masks
independently normalize framing, and the viewer mask includes every non-
background surface, including the large pale polygonal lower faces visible
under the Kleinwagen, Meloreas, and Hengst candidates. The image review makes
that mismatch visible; the metric cannot separate it from camera or model-shape
error. It does not identify the runtime variant, native projection, lighting,
row-run mask, or pixel parity. All 104 reference rows remain `NOT_COMPARED`,
and all 104 runtime visibility masks remain `NOT_APPLIED`.

The score data and local review image are
`analysis/raw/mcr06-angle-review-four-representatives-native-viewport-v25.json`
and
`analysis/raw/mcr06-pr-evidence/vehicle-picker-angle-candidates-four-representatives-native-viewport-v25.png`.
The latter was attached to Draft PR #8 with `gh pr edit --attach`; the PR was
re-read to verify the GitHub-hosted attachment URL. No local image path is used
as the PR evidence link.

## 2026-11-02 follow-up: projected-winding culling diagnostic

The pinned executable SHA-256 remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Static Ghidra evidence for `FUN_00413e40` (RVA `0x13e40`, evidence
`ev_23be734db220aab4a5b3153b3c533abe0895ef3a79caadc00c0985082630b7f1`)
shows that it reads each face's group byte at `+0x31`, builds the group
transform with `FUN_00416470`, and evaluates a transformed stored-normal dot
product. For a negative result, it checks the face flag byte addressed through
object `+0x4c`; a clear high nibble leaves that face out of the prepared draw
list, while a set high nibble reverses the sign and retains the face. Retained
faces receive the fixed-point lighting level and palette-channel conversion
before dispatch to the polygon or scanline path. This gate depends on the
native transform and face flags.

The viewer's optional `C`/`--culling` diagnostic instead rejects a polygon
from the signed area of its first three projected corners. It does not read
the executable's stored normal, group transform, or flag byte and is not an
instruction-equivalent implementation of `FUN_00413e40`.

For a controlled visual probe, four variant-8 rows (Micro/model 0,
Kleinwagen/model 1, Meloreas/model 6, and Hengst/model 7) each used a 37-angle
sweep at ten-degree steps with culling both off and on. Against the same
isolated original picker crop, best-angle normalized silhouette IoU averaged
0.758282 off and 0.762902 on; culling-on scored higher for Micro, Meloreas, and
Hengst, but lower for Kleinwagen. The masks contain all non-background viewer
surfaces and normalize scale and framing. The inspected sheet still shows
substantial surface and projection mismatches, so this small mixed result does
not establish improved native fidelity. The default 104-resource matrix stays
culling-off, and all 104 original-reference statuses remain `NOT_COMPARED`.

The four-row visual diagnostic is attached to Draft PR #8. Ignored capture
sets are under `analysis/raw/mcr06-angle-sweep-model{0,1,6,7}-v8-native-viewport-v25-culling-on/`;
the per-vehicle scores are under `analysis/raw/mcr06-angle-review-{micro,kleinwagen,meloreas,hengst}-culling-v25.json`, with the aggregate at
`analysis/raw/mcr06-angle-review-four-representatives-culling-v25.json`.
The tracked capture helper accepts `--culling`; its default remains unchanged.
The stage-matrix generator accepts this aggregate through
`--culling-diagnostic-report`, verifies all four off/on sweep manifests against
the pinned hashes and 37-frame variant-8 runs, and adds a qualitative summary
without changing any of the 104 per-resource stages or comparison statuses.

## 2026-11-02 follow-up: path-filtered picker DAT read trace

The isolated run `20261102T115002Z-1066106` used the runner's default headless
mode, passed its Xvfb isolation smoke check, and ended at the bounded 58-second
timeout after capturing the picker at 55 seconds. Post-run hashes for both the
repository files and read-only mounted files match the pinned EXE and DAT
hashes above. The captured picker label reads `Kleinwagen, recht schnell aber
miese Reifen`. This is an observed UI label and screenshot, not a process-memory
read.

The opt-in `MCR03_TRACE_FILE_IO=1` trace uses `strace -P` for the read-only
`Y:/datfile.dat` path and `-s 0`, so it records offsets, lengths and return
counts without recording buffer contents. The ignored
`analysis/raw/runtime-traces/mcr03/followup/20261102T115002Z-1066106/file-access.log.gz`
decompresses to a trace with SHA-256
`1a6544e3632fc5e09fd0c1d399a3ea4c0b1ec574cdde0cf0a6e2ef063e9c5a5c`. It
contains one DAT open, 1,021 read calls totaling 10,024,119 bytes, and 255
seeks. The 850 four-byte reads at the beginning cover the 3,400-byte DAT index.

The remaining file-position reads include one complete payload read of each
resource below. Resource IDs and variant indices are mapped using
`asphalt_duell_vehicle_model_resource_id()` and MCR-04's static 8×13 table;
the reads themselves are directly observed.

| Model row | Model | Variant | DAT ID | DAT offset | Length | Read calls | Unique bytes |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | Micro | 8 | 274 | 306155910 | 37064 | 1 | 37064 |
| 1 | Kleinwagen | 8 | 287 | 306706438 | 45651 | 1 | 45651 |
| 2 | Straßenkreuzer | 8 | 261 | 305668548 | 38170 | 1 | 38170 |
| 3 | Kleinlaster | 8 | 300 | 307265341 | 41331 | 1 | 41331 |
| 4 | Transporter | 8 | 313 | 307752028 | 35004 | 1 | 35004 |
| 5 | Multi | 8 | 352 | 309588429 | 40140 | 1 | 40140 |
| 6 | Meloreas | 8 | 326 | 308446768 | 64965 | 1 | 64965 |
| 7 | Hengst | 8 | 339 | 309076649 | 38132 | 1 | 38132 |

The trace shows that the picker run reads all eight model-row resources at
variant index 8 as a batch. It does not show which already-loaded object the
selected car draws, identify a selected DAT pointer or value, or prove a
variant-8 resource rendered in the 55-second screenshot. The current resource
selection remains unobserved; the existing variant comparisons therefore stay
qualitative, and the 104 per-resource reference statuses remain
`NOT_COMPARED`.

`analysis/scripts/summarize_mcr03_dat_reads.py` validates the four post-run
asset hashes, maps the path-filtered read ranges to the pinned catalog, and
emits only the trace hash and resource-range counts under ignored `analysis/raw/`.
Its four synthetic regressions cover shared descriptor positions, partial and
repeated reads, `pread64`, `_llseek`, unmapped index bytes, and asset-hash
validation. The stage-matrix generator can consume this sanitized report via
`--runtime-dat-read-report`; the resulting table is separate from the 104
viewer pipeline rows and does not change their pass or comparison statuses.

## 2026-11-02 follow-up: generated-wheel pose diagnostic

The canonical executable hash remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Ghidra's
`FUN_00416470` record (RVA `0x16470`, Evidence
`ev_35b3ed976cd8d5d41e123cafd7ce6d5d0eb5afd1debf0a63ab8fb104389cec98`)
shows wheel pose construction: translate the source profile to its radius,
rotate axis 0 by negative object `+0x288`, restore the radius offset, reflect
odd wheel groups across X, apply axis 2 from object `+0x284` to groups 1/2,
then add static track/axle/vertical translation and compose the vehicle
matrix. The rotation formulas come from `FUN_004252c0` (RVA `0x252c0`, Evidence
`ev_f029960bf697c8b6b05b32edeab06496972033db024caaf61ec9078ee606cfca`).
`FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a`)
loads queue bytes `+0x1e`/`+0x1f` into `+0x284`/`+0x288` after multiplying by
`0.024543691` radians. Picker setup `FUN_00413380` (RVA `0x13380`, Evidence
`ev_3221e985489b891b7bb4ffc300419ac9171f37f93290187d1cd1f3d8be4929cb`)
zeros both angle fields. These observations establish the transform order and
the picker baseline; the live normal-pass queue values remain unread.

The viewer's `pose_native_wheel_assembly()` applies that matrix order to a copy
of the traced static assembly. U/O and I/K adjust steering/spin inputs by one
byte step and reupload the posed wheel faces to both renderer paths. Textured
cap binding and the atlas, grayscale, wireframe, culling, and integer-scanline
diagnostics remain available. This is an inspection pose: it uses float
trigonometry on mesh-space points and does not reproduce native coefficient
composition or its later 8.8 transform quantization for nonzero wheel angles.
It is not evidence for the original game's live animation values.

The `vehicle-render-data` regressions verify exact zero-angle retention,
negative-X spin sign, front-group steering after reflection, and unchanged
rear groups under steering. The Mesa/Xvfb `native-renderer-smoke` test draws a
nonzero posed assembly in both GPU and integer-scanline modes. Full local CTest
passed 20/20 in the development preset and 18/18 in the graphics-free core
preset, including canonical-asset 104-resource validation. Those 104 matrix
captures remain the zero-angle textured baseline; live angle values, native
dynamic-wheel 8.8 parity, selected DAT-to-render binding, visibility masks,
matched projection/light, and original-image pixel parity remain open.

## 2026-11-02 follow-up: reject entity `+0x7b8` as a wheel-angle source

The pinned executable SHA-256 remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. In
`FUN_004201b0` (RVA `0x201b0`, Evidence
`ev_8a98dae6f3d141fe5961d4e39bc01ac6f7a28260b8c46b0a0d3b306afa859990`), the
low byte of an entity field at `+0x7b8` is passed as `param_5` to
`FUN_00407850` (RVA `0x7850`, Evidence
`ev_e164ccbb28ce23e08aa70a7bf892bd0ec82a18e6379be4df8597754380dd1958`). That
helper stores it at temporary-record byte `+0x1f` and initializes byte `+0x1e`
to zero. `FUN_00420e80` calls `FUN_00407a70` (RVA `0x7a70`, Evidence
`ev_c516e59183c3e4563d0302cc36ef30159db840644b5f5102d0da73d2f4c27e32`) on
these records. The consumer reads `+0x1f` as a signed byte and branches on its
sign; in the nonnegative branch it also uses the value as an index into
3000-byte entity records. It emits renderer records with `+0x0e = 1`. The
second observed copy in `FUN_0040b9c0` (RVA `0xb9c0`, Evidence
`ev_3c0a6a8170acade344ce5281a1bfe1c930b323e8ec6911ad1022b96308315196`) puts
the same byte in auxiliary field `+0x0c` and likewise marks the renderer record
`+0x0e = 1`.

`FUN_00424610` (RVA `0x24610`, Evidence
`ev_3ce1e5becafa0197b020ddad26df3c2fc31e6e69917340eff564e05d712818f6`)
routes those flagged records through the sorted `+0x1ac04` list. The mesh
transform loop in `FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_5afaa2bf77421059a956b405fcf33ad293a018666b85efe91e3e6f89f71ab71a`)
loads steering/spin from `+0x1e`/`+0x1f` only in its distinct `+0x1ac0c` mesh
list. The observed `+0x7b8` paths therefore do not supply the two angle fields
on that list. This rejects `+0x7b8` as the direct angle-byte source for the
traced component path; the field's broader semantic role and the live
`+0x1ac0c` angle writers remain unresolved. U/O and I/K stay diagnostic, and
the 104-resource baseline remains zero-angle.

## 2026-11-02 follow-up: isolated wheel-pose diagnostic visual

The new `analysis/scripts/capture_mcr06_wheel_pose_diagnostic.py` helper was
run against model 0 / variant 0 using the canonical local DAT and EXE as
read-only viewer inputs. The Linux viewer ran in a private 1024×768 Xvfb with
software OpenGL; the original Windows executable was not launched. The
zero-pose capture shows steering/spin bytes 0/0. The second capture follows 20
`O` and 32 `K` key events, and the window title reported
`wheel pose diagnostic steer=20 spin=32`. The annotated side-by-side image is
`analysis/raw/mcr06-pr-evidence/wheel-pose-diagnostic.png`; the individual
screenshots and viewer log are kept in the same ignored directory.

This visual confirms that the interactive diagnostic changes the generated
wheel assembly while preserving the indexed-texture viewer. It does not show
the game's live values, native nonzero-angle 8.8 projection, or appearance
parity. The PR image was uploaded with GitHub CLI `--attach` and verified in
the Draft description; the raw local capture path is not used as a hosted link.

## 2026-11-02 follow-up: narrow the angle-record producer

The pinned executable SHA-256 remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Fresh
Ghidra pseudocode binds the angle reader to its producer chain. `FUN_004215c0`
(RVA `0x215c0`, Evidence
`ev_8f0b6da565075284bc1ca1424657e2921e608da73f97ac9f438b5d88b9a82994`)
calls `FUN_00420e80`, resets the per-view queue at object `+0x843c`, and later
submits that view through `FUN_00423c50`. `FUN_00420e80` (RVA `0x20e80`,
Evidence `ev_bf3f83e0b3dc1bfa48ebd2d03040dca5ed69069b2232182cd4c1c0607dcae75b`)
calls `FUN_0040fb10` (RVA `0xfb10`, Evidence
`ev_a4072db02292321a61764a2db9c9eabc212bf8c5fc9a8c22339eef30fb43b194`) to
materialize one class of component records.

`FUN_0040fb10` walks linked-list heads in its input object at `+0x57d8`. For
entries whose classifier is 1, it writes a 0x1c-byte record into the view
array at `+0x1b84 + index * 0x1c`, stores the source pointer and two metadata
bytes, sets record byte `+0x0e` to zero, and sets marker `+0x19` to one. It
does not write record bytes `+0x1e` or `+0x1f`. `FUN_00424610` (RVA `0x24610`,
Evidence `ev_3ce1e5becafa0197b020ddad26df3c2fc31e6e69917340eff564e05d712818f6`)
routes unflagged records from that array into list `+0x1ac0c`; its type-2
array goes to the separate `+0x1ac08` list, while records with `+0x0e != 0`
go to sorted list `+0x1ac04`.

`FUN_00424540` (RVA `0x24540`, Evidence
`ev_8a16b08816b098ddaa150fae54782fbed0a147d41896f89d73a15bafcd4407e8`)
also constructs records in the `+0x1b84` array. Its only resolved caller,
`FUN_00421170` (RVA `0x21170`, Evidence
`ev_a45b23c5cd0211f4b18abf0cc6edc94c163c824e123c768dfed2eaa7f8f9ea4b`),
passes `+0x0e = 1` for entries sourced from the object-ID list at `+0x7cd4`;
those records therefore go to sorted list `+0x1ac04`. This constructor also
leaves `+0x1e/+0x1f` unwritten. The observed object-ID path does not supply the
pose bytes consumed from `+0x1ac0c`.

`FUN_00423c50` (RVA `0x23c50`, Evidence
`ev_e54b2f61698b53d0364cb3a9e7e639b6e824dc2598a2e166a31c1eaaacdaf204`)
reads bytes `+0x1e` and `+0x1f` from each `+0x1ac0c` entry, converts them with
`0.024543691` radians per byte, stores the results in the referenced object's
`+0x284` and `+0x288` fields, and submits its geometry for projection. This
establishes one component-record producer and the consumer path, but the
inspected producer does not supply the angle values. The record class has not
been identified as specifically a wheel class. The `+0x7b8` entity path
remains excluded as the direct writer, and live angle values and their writer
remain unresolved.

## 2026-11-02 follow-up: resolve wheel-angle producers and mesh consumer

The executable remains pinned to SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. This
section corrects the preceding producer hypothesis: category-1 records can
enter `+0x1ac0c`, but they are tagged type 1 and do not feed the angle transform.

`FUN_00423a20` (RVA `0x23a20`, Evidence
`ev_8616b662f5da501abd25ac96f5fb9dc55ede3638c0383f510dc47f27bd3b620a`)
tags the category-0 array at `+0xa54`, stride `0x2c`, with type 0 and the
category-1 array at `+0x1b84`, stride `0x1c`, with type 1. `FUN_00423c50`
(RVA `0x23c50`, assembly Evidence
`ev_56c58b3b795e00684cfb126856e2d87b38ea4c4b85a4673fd2d858638af67a5ad0c`)
has a type-0 branch in both the unflagged `+0x1ac0c` queue and the depth-sorted
`+0x1ac04` queue. In each branch it loads `+0x1e/+0x1f`, multiplies each byte
by the executable constant at `0x45cfa8` (`0.0245436914265`, float; Evidence
`ev_914e8faba790c0bf12685634f61f15c9d47ad2c7bc18f79cf5ed93fc993ae7c0`),
stores the radians into the pointed-to object's `+0x284/+0x288`, then calls
`FUN_00413700` and `FUN_004137a0`. The unflagged-queue reads are at
`0x423fe5`, `0x423ffe`, `0x42402e`, and `0x424083`; the sorted-queue reads and
calls are at `0x42422a`, `0x424243`, `0x424273`, and `0x4242c8`. Type-1 entries
use `FUN_00401050`/`FUN_00401120` and skip these angle loads.

This is a wheel transform, not only a generic mesh transform. In
`FUN_00413a60` (RVA `0x13a60`, assembly Evidence
`ev_b8c3e9955f0bcc9ece21d376bfc9c8760e34fca7d438844c84fa42853c739e8c`),
instruction `0x413b4c` reads the vertex group marker at `+0x12` and
`0x413b64` passes it to `FUN_00416470`. In `FUN_00416470` (RVA `0x16470`,
pseudocode Evidence
`ev_35b3ed976cd8d5d41e123cafd7ce6d5d0eb5afd1debf0a63ab8fb104389cec98`,
assembly Evidence
`ev_9d36eaced7274ba23a4dfcb2bad8a6a5ae801ad103f827254f9eafb89a16c84f`),
the transform reads `+0x288` at `0x4164bd` for every group and reads
`+0x284` at `0x416504` only when the group marker is below 3. For the generated
wheel markers 1–4, `+0x284` therefore steers groups 1 and 2 (the front pair),
while `+0x288` spins all four. The viewer already applies this matrix order,
side reflection, front-pair steering rule, and one-byte diagnostic steps from
the zero-angle assembly.

Two writers now reach those consumers:

1. `FUN_0040b9c0` (RVA `0xb9c0`, pseudocode Evidence
   `ev_5b4f4a0f6113e37bd380d9053849ed789cf7d91f87067ec249b4c3140316e8ee`,
   assembly Evidence
   `ev_79a0c878999f79437e19ff78de8ee869dd37e7df1ec0a32085da0215411bc795`)
   is called by `FUN_00420e80` (RVA `0x20e80`; caller Evidence
   `ev_80cbbc25460ae2195f9c2bc5ab76bffa8c50f5aba9b76899ee4e89b011a0ec94`).
   It writes the calculated byte at record `+0x1e` at instruction `0x40bba3`
   from vehicle-state float `+0x778`, divided by `1.3` and `pi`, then scaled
   by 256 and passed through `FUN_00451f30` (`__ftol`, Evidence
   `ev_f2b3ae7edabc7214f75ea0c710894942807163f352d16295c9c4711ff9603481`).
   It writes `+0x1f` at `0x40bbc3` from state float `+0x790`, divided by 2
   and `pi`, then scaled by 256 and converted the same way. The constants at
   `0x45c4cc` (1.3), `0x45c3d8` (pi), `0x45c3a0` (2), and `0x45c4f8` (256)
   were read from the pinned binary (Evidence `ev_cdf3f2b368bd2e0a32e8a5ff1df711c126dbf9b497556a750a5e1307e6c2e18f`,
   `ev_da2ad9d6271856f7b96c616db5e03e052adadabfd0aa0f878d2e92fff4e045ff`,
   `ev_34d8ab922bea19bbffe1e60b28d374583c322257111d4db390f9e69b4178f8a7`,
   and `ev_af6c221d28b87246e4ad809efea39d712c9143a08dec519d14b9e0213dcc5794`).
   This category-0 record sets `+0x0e = 1`, so `FUN_00424610` places it in
   the sorted `+0x1ac04` queue, whose type-0 consumer applies the values.
2. `FUN_0040e6c0` (RVA `0xe6c0`, pseudocode Evidence
   `ev_315d9c94ce1a815112fb80af2e2c7c7d382ef5182090d86b4f82b51f485060ca`,
   assembly Evidence
   `ev_c4888b15a7c783a7432a0b50d4e3673f4d62870a4a241b05103bbb1ae1606ad6`)
   is also called by `FUN_00420e80` (caller Evidence
   `ev_14d4ea450063d8499e43318139ade19fa0857ebc8715054375aedfc9095b2473`)
   when the top-level flag `+0x413ed` is set. It reads 16-byte samples from
   `+0x413f0`, indexed by `(+0x16d4 >> 2)` with count `+0x4142c`, copies sample
   bytes `+0x0b/+0x0c` to destination queue bytes `+0x1e/+0x1f` at instructions
   `0x40e92d/0x40e933`, and clears the destination flag `+0x0e`. The category-0
   type-0 record then enters `+0x1ac0c`. The producer of this optional sample
   stream and its live sample values are not identified.

The computed state fields used by `FUN_0040b9c0` are updated in the same
vehicle motion path. `FUN_00408470` (RVA `0x8470`, pseudocode Evidence
`ev_55d866274464614ed79487343e68ef8ad872c63a59bbbe1ac5554ee3371c477f`,
assembly Evidence
`ev_e7db3569161606ad50d811c3e18fc2545d0539619f1b8c7b5e47528f8ccbeab7`)
calls `FUN_00408590` at `0x40852d` when the vehicle update flag is set; its
resolved caller is `FUN_004201b0` (caller Evidence
`ev_44eb5190f653c8ce3862ce2ac36d607112a6f5a59801d595b64b1694a2d652a6`).
`FUN_00408590` (RVA `0x8590`, pseudocode Evidence
`ev_71feeab048dc2a3cae83eeab2df474cce42839d8574366979493a8c05461e6a6`,
assembly Evidence
`ev_0d93072217d948b1919fcf27d287370ebac1d646304aa61d77d51ea457cf190b`)
writes state `+0x778` at `0x408b22` from `+0x86c`, `+0x8a8`, and a speed-
dependent weighting derived from `+0x730/+0xaa8`. It updates `+0x790` at
`0x409434` by adding the projection of the `+0x738/+0x740` motion vector onto
the `+0x750/+0x758` direction, divided by twice the product of update count
`+0x8b8` and scale `+0x7e8`. This gives a direct static state-production path
for the two values consumed by the normal type-0 vehicle record and
strengthens the steering (`+0x778` to front-group `+0x284`) and spin (`+0x790`
to all-group `+0x288`) interpretation. The field names and exact live values
are still not observed; the formula-to-role labels remain an inference from
the traced group application.

`FUN_0040fb10`'s classifier-1 records remain category 1 and are skipped by the
angle branches after type tagging. Its classifier-0 category-0 records enter
the unflagged mesh queue but leave `+0x1e/+0x1f` untouched. The earlier
`FUN_00407850` `+0x7b8` path writes a separate temporary record consumed as a
signed category/index by `FUN_00407a70`; it does not provide the wheel angle
bytes used by the type-0 mesh path.

Observed statically: both producer-to-field paths, the motion-update formulas
feeding `+0x778/+0x790`, byte-to-radian conversion, front-pair steering and
four-wheel spin transform. Inference: `+0x778/+0x790` are steering/spin state
based on their update formulas and group application in `FUN_00416470`.
Unverified: captured live values in the original process, the optional sample
stream's producer semantics, and pixel parity for a nonzero native wheel pose.
The offline diagnostic is now evidence-mapped but still does not sample game
state; the 104-resource catalog remains the zero-angle baseline.

## 2026-11-02 follow-up: eight-row runtime picker and projection review

This pass is limited to picker row selection, variant candidates, projected
silhouettes, and visibility behavior. The canonical inputs remain bound to
`AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and
`datfile.dat` SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

### Observed in the isolated runtime

The headless Wine/Xvfb picker run `20261102T135021Z-1083342` reached the
vehicle picker. One row cycle captured the visible labels at 52, 56, 60, 64,
68, 72, 76, and 80 seconds: `Kleinwagen`, `Straßenkreuzer`, `Kleinlaster`,
`Transporter`, `Multi`, `Meloreas`, `Hengst`, then `Micro`. The screenshots and
input logs are local under the ignored run directory. Their hashes and
label-to-row mapping are recorded in the [updated stage matrix](MCR-06-STAGE-MATRIX.md).
A later scheduled repeat, `20261102T140735Z-1088123`, remained at the main menu
and read only startup/profile resources; it is excluded from the picker sample.

The path-filtered, buffer-free DAT trace has SHA-256
`1f33f68c86e4de99faa5ba0ca4eaf710b783a9df25aa008f908a04a45ac1f0f1` and no
failed reads. It records one full read of each variant-8 model payload:
Micro 274, Kleinwagen 287, Straßenkreuzer 261, Kleinlaster 300, Transporter
313, Multi 352, Meloreas 326, and Hengst 339. For every row the unique bytes
equal the DAT entry length. These are the final eight distinct resources first
read, at consecutive ordinals 42–49, by PID 165 in model-row order between
10:51:12.848448 and 10:51:12.857003. The trace contains no read buffer
contents.

| Model row | Model | DAT ID | First-read ordinal | Timestamp | PID |
| ---: | --- | ---: | ---: | --- | ---: |
| 0 | Micro | 274 | 42 | 10:51:12.848448 | 165 |
| 1 | Kleinwagen | 287 | 43 | 10:51:12.849585 | 165 |
| 2 | Straßenkreuzer | 261 | 44 | 10:51:12.850739 | 165 |
| 3 | Kleinlaster | 300 | 45 | 10:51:12.852192 | 165 |
| 4 | Transporter | 313 | 46 | 10:51:12.853368 | 165 |
| 5 | Multi | 352 | 47 | 10:51:12.854458 | 165 |
| 6 | Meloreas | 326 | 48 | 10:51:12.855555 | 165 |
| 7 | Hengst | 339 | 49 | 10:51:12.857003 | 165 |

No resource ID in the visibility-selector candidate set 0–39 and 41–50 was
read during this picker cycle. That observation does not identify a selected
visibility payload or prove a particular row-run mask was applied; the runtime
map and group mask remain unobserved.

The pinned type-0 scene path supplies positive static evidence for the
visibility helper: `FUN_00423c50` (RVA `0x23c50`, pseudocode Evidence
`ev_e54b2f61698b53d0364cb3a9e7e639b6e824dc2598a2e166a31c1eaaacdaf204`)
conditionally calls `FUN_0044c0c0` (RVA `0x4c0c0`) before submitting projected
faces. The direct call-path Evidence is
`ev_0aa3fdb2bed6b2696ec89079419c54ba10b2f9c2f0af92c0b242b56681b5bd6a`.
However, the Ghidra traversal from picker setup `0x41cd70` to that helper is
unknown because indirect call targets are omitted
(`ev_e8e50c767bf993c5fa23e0c68be710f20704004e3be9ded052348863d4672412`).
The missing DAT reads therefore leave open whether the picker calls this path
or uses a previously loaded map; they do not prove visibility is skipped.

### Static model-row binding corroboration

On this pinned executable, `FUN_0041cd70` (RVA `0x1cd70`; pseudocode Evidence
`ev_10d1ffc2f651eb77f829bcf3ccd72e99a56384252ee3a0e7f80a0dfe346c12e9`,
assembly Evidence
`ev_5bad48b9e0e9a8065a29f1df4e44ec5dbea958fdcfbb67d15b59d0b0869558f2`)
creates one picker preview child at `this + 0x5fc8` and calls `FUN_004017b0`
at VA `0x41ce38`. The child stores the root model-table pointer at `+0x16c8`;
the parent loop writes row indices 0–7 to child `+0x16cc` at VA `0x41cf1c`,
advancing through eight 108-byte records (`0x6c` bytes each). `FUN_004017b0`
(RVA
`0x17b0`; pseudocode Evidence
`ev_66771bca257b227fa921d3ba522fe734ab7e8bfb09b515018b45baeafc165471`,
assembly Evidence
`ev_8b6857e7ae66e505da2ca6402ecd98f8dd963553b20a0f98647b0baff190051c`)
stores the table pointer and builds the preview buffers.

The consumer block at VA `0x401d44` (RVA `0x1d44`) reads the current row from
`this+0x16cc`, the table pointer from `this+0x16c8`, indexes the 108-byte row,
and reads its model/variant selector at `+0x10` (instructions
`0x401d44`–`0x401d5d`). It calls `FUN_0044ee10` at VA `0x401d5f`. The lookup
(RVA `0x4ee10`, pseudocode Evidence
`ev_cf842f2023fad28e21b4f235ed8203cbf2cd5449f53d49523db4109ea395cd3d`; call
reference Evidence
`ev_eb934d7ff7f1635b886aa8f74902d756d0a4aed84716aa6e68340fb9af33e784`)
maps the model/variant selector to a DAT ID. The runtime first-read sequence
matches the static row loop and table lookup order, supporting variant 8 for
each row update in this run. The trace does not sample the live selector field,
the row visible at each first read, or the resource pointer submitted to the
pixel renderer.

### Variant and projection candidates

The original picker thumbnails were compared with all 13 local viewer variants
for each of the eight captured rows. A normalized hue-histogram ranking places
variant 8 first in 30 of 32 row/threshold comparisons: all four metrics for
seven models; for `Kleinwagen`, variants 8 and 12 lead two metrics each. This
supports variant 8 as the leading visual candidate, not as a verified live
selection. The attached sheet displays each original thumbnail beside all 13
candidates; camera, scale, lighting, and raster placement remain unmatched.

Same-model variant-8 angle sweeps cover all eight rows at 10-degree yaw steps.
Best independently normalized silhouette IoU averages 0.769395 with viewer
projected-winding culling off and 0.775150 on. Culling-on improves five rows
and reduces three; the best yaw is unchanged for each row. The small mixed
change does not establish native visibility behavior, so the 104-resource
baseline stays culling-off. The per-row angles, scores, deltas, and screenshot
hashes are in the [stage matrix](MCR-06-STAGE-MATRIX.md).

A scale-preserving comparison then keeps each viewer silhouette at its
captured pixel dimensions and aligns only its bounding-box center to the
original thumbnail. Mean IoU is 0.767115 off and 0.770136 on; culling-on again
improves five rows and reduces three. The selected yaw is unchanged by this
scale-preserving rank for every row. Original/viewer bounding-box width ratios
range from 0.948 to 1.048 and height ratios from 0.953 to 1.000. The center
correction needed to align each car ranges from -9 to 0 pixels horizontally
and -4 to +6 vertically. This indicates that the viewer's captured model
scale is already close to the picker thumbnails, while the remaining center
offset varies by row. It does not recover the native viewport transform or
establish pixel parity. The measurement method and per-row values are recorded
in the [stage matrix](MCR-06-STAGE-MATRIX.md).

A shared-fit diagnostic applies one scale and one center-relative translation
to all eight matching variant-8 sweeps, while allowing each row to select its
best captured 10-degree yaw. The fit is scale `1.0050`, translation
`(-2.0, +0.0)` px, and mean silhouette IoU `0.717416`, versus `0.706868` with
no added fit (`+0.010548`, six rows improved). Independent per-row centering
scores `0.767115`, showing that a common transform explains some but not all
of the row offsets and shape differences. This is an empirical screenshot fit,
not a recovered native projection. Per-row yaws and scores are recorded in the
[stage matrix](MCR-06-STAGE-MATRIX.md).

### Evidence status

- **Observed:** eight visible picker labels in one isolated row cycle; eight
  complete variant-8 DAT first reads at consecutive ordinals 42–49 in row
  order and one process; the pinned child row loop and `+0x10` selector lookup;
  in two controlled race-entry runs with the same vehicle selection, two full
  DAT 287 reads per run; the initial course fully read only candidate DAT 0,
  while one next-arrow step to a desert course fully read only candidate DAT 1.
- **Inferred:** visible labels map to rows 0–7 through the pinned label table;
  the runtime read sequence joins the row loop and supports variant 8 for each
  row update in this run; the post-OK DAT 287 reread and race-start screenshot
  strongly support Kleinwagen variant 8 as the selected race vehicle; changing
  only the course selector while retaining DAT 287 supports course-dependent
  loading of the visibility candidate.
- **Unverified:** the live current-row/variant field values, which row's DAT
  pointer was submitted at a particular screenshot, exact picker projection and
  lighting, whether DAT 0 or DAT 1 reached the row-run helper, the runtime
  selector pair and applied group mask, and pixel parity. The complete 104-row
  matrix still reports every original reference as `NOT_COMPARED` and every
  runtime visibility mask as `NOT_APPLIED`.

## 2026-11-02 follow-up: focused 2-degree picker yaw refinement

The prior 37-frame, 10-degree sweeps identified a leading same-model yaw for
each visible picker row. This pass sampled 11 yaws at 2-degree spacing within
±10 degrees of each prior candidate, for both projected-winding culling-off and
culling-on viewer captures. Each focused manifest records the pinned EXE/DAT
hashes, model, variant 8, center angle, radius, culling state, and capture list.
The sweep remains local around the previous candidate; it is not a global yaw
search or a native projection change.

At the same normalized-silhouette metric, culling-off mean IoU rises from
`0.769395` to `0.775730` (+`0.006335`): six rows improve, two tie, and none
decline. Culling-on rises from `0.775150` to `0.785714` (+`0.010564`): five
rows improve, three tie, and none decline. Keeping the viewer's captured pixel
scale and aligning only silhouette centers raises the means from `0.767115`
to `0.774340` off and from `0.770136` to `0.783577` on. These are measured
shape/placement diagnostics against the eight isolated game screenshots; they
do not compare lighting, visibility masks, texture pixels, or rasterization.
The detailed row scores and selected angles are in the [refreshed stage
matrix](MCR-06-STAGE-MATRIX.md).

Re-fitting one shared scale and translation over the focused candidates selects
scale `1.0050` and center-relative translation `(-2.0, +0.0)` pixels. Within
this focused candidate set, the mean silhouette IoU rises from `0.711344` with
no added transform to `0.726777` (`+0.015433`), with seven rows improving.
Independent row centers score `0.774340`. The fit is empirical; its yaw search
is limited to the recorded local windows, and the scale/translation are not
recovered native viewport parameters. The coral/cyan/white overlay is retained
under ignored `analysis/raw/mcr06-picker-fine-angle-v1/` and published to Draft
PR #8 through GitHub CLI `--attach`.

No rendering code in the 104-resource pipeline changed. Its schema-9 v26
captures remain byte-identical to v25; all viewer stages remain 104/104
`PASS`, while all 104 original-reference comparisons remain `NOT_COMPARED` and
all runtime visibility masks remain `NOT_APPLIED`.

This pass did not repeat the prior GDB attach route, whose bounded attempts
ended with an unexplained WOW64 `0xc0000005`. The current-row selector field and
the render-submission DAT pointer therefore remain unobserved. The ordered
runtime reads still support variant 8 being loaded for each row update, and the
color ranking still puts variant 8 first in 30/32 comparisons; neither
observation samples the live field. Likewise, no visibility-selector
candidate resource was read in the picker cycle, but the pinned type-0 path
does conditionally call `FUN_0044c0c0`; its reachability from the picker remains
unknown because Ghidra leaves indirect call targets unresolved. The absent
reads do not prove that the picker skips visibility.

The later race-entry run provides positive resource-read evidence: it loads
only candidate DAT 0 immediately after the selected car is reread, while the
picker-only run above read none of the visibility candidates. This supports a
scene-entry resource load but still does not establish picker reachability or
the selected visibility state for a vehicle draw.

## 2026-11-02 follow-up: race-entry model and visibility-resource correlation

Isolated run `analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/`
replayed the established menu sequence through the picker, track selection,
and race start using the pinned read-only ISO. The mandatory private-Xvfb smoke
passed. Repository and mounted EXE/DAT hashes matched before and after the
run. The game stopped at its configured 120-second deadline with status 124;
this is the runner's expected bounded cleanup. `MCR03_TRACE_FILE_IO=1` kept the
DAT trace path-filtered and buffer-free.

The 70-second screenshot shows `Micro`; the 80-second screenshot shows
`Kleinwagen`; the 95-second screenshot shows track selection; and the
115-second screenshot shows the yellow car at the race start. The last click
at `(443,449)` sent the track screen's `OK` action at 12:45:44.304 local time.
The capture hashes are:

| Capture | Observed screen | SHA-256 |
| ---: | --- | --- |
| 70s | Micro picker | `54f23b58c121ea0108514673cdd74a1bd14f6b1783bfb9f5e0495a0fa99a2ae4` |
| 80s | Kleinwagen picker | `0ff31f22e8e1725eb44c7eb83b907fe376df181633e0a0e8792861bf1067f2ff` |
| 95s | Track selection | `7d6e445404989d399bc584c7dcf11ce1f1ad7b3b62ae04c2b017e69479005652` |
| 115s | Kleinwagen at race start | `5e6c3ecb30a32b7a9d8cbddf035c53ceaa44c502decc3c75d8622f45e5398d9f` |

The raw DAT trace SHA-256 is
`4a4148848deff453918de31040af49d88cc2557970b14f5c6f9e8dffd20ba074`. It
contains 1,233 `read` calls, zero failed reads, and no read buffers. The first
eight complete row resources remain variant 8, including DAT 287 for
Kleinwagen at first-read ordinal 43. More directly, the same process reread
all 45,651 bytes of DAT 287 at 12:45:44.639674, about 0.336 seconds after the
track-screen `OK` click. That supports DAT 287 / model row 1 / variant 8 being
loaded for the selected race vehicle. The 115-second gameplay capture is
visually consistent with the selected yellow Kleinwagen. The actual render
pointer was not sampled, so this is a strong runtime correlation rather than a
direct memory read.

At 12:45:44.737691, about 0.098 seconds after the vehicle reread, the same
process began a full read of DAT 0. The complete 3,088,384-byte entry was read
in 31 calls; its first-read ordinal is 95. DAT 0 is one of the 50 IDs reachable
from the pinned visibility-selector table, and it is the only candidate ID
read in this run. The timing supports DAT 0 being loaded at the scene
transition and narrows the active visibility-resource candidate to ID 0. The
trace does not prove which native caller loaded it, capture the selector pair,
or show that the row-run helper applied it to the vehicle. The group mask and
the faces hidden by that mask remain unknown. This does not change the
104-resource matrix: all visibility masks remain `NOT_APPLIED`, and every
original-image row remains `NOT_COMPARED`.

The machine-readable DAT summary is
`analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/dat-read-summary.json`;
the screenshots, full trace, pre/post hash checks, and runner logs stay under
ignored `analysis/raw/`. The [stage matrix](MCR-06-STAGE-MATRIX.md) records the
race-entry read counts and screenshot hashes.

## 2026-11-02 follow-up: course choice and visibility-resource selection

Repeated the isolated menu sequence in run
`analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036/`, then
clicked the track screen's right-arrow control once before confirming. The
private-Xvfb smoke passed; the repository and mounted EXE/DAT hashes matched;
and the dedicated Wine process stopped at the configured 120-second bound with
status 124. The trace stayed path-filtered and buffer-free.

The 101-second course-picker capture shows the desert course preview after the
single next-arrow click. The 118-second race capture shows that course at the
start line with the same yellow Kleinwagen. Their SHA-256 values are
`1aa509383a32ae7d7d913dff6cb99f1e9382aef11a95bc803253794dd3d19d09` and
`06ec47ffdb66946d36184b6cca6abf1c3ddbc2c552498f6db151610f73ab1c6a`.

The new trace SHA-256 is
`2230bc85f0b8da4f180018865690c3f00c8999286b96069ca308aba5af1b8d1a`;
it contains 1,245 reads and zero failures. The process fully reads DAT 287
twice (45,651 bytes each), then fully loads visibility candidate DAT 1 in 41
calls (4,026,544 bytes), first-read ordinal 97 at `13:03:01.549201`. No other
visibility candidate ID is read in this run.

Compared with the prior run, the vehicle selection and menu sequence stay the
same while the course preview advances once. The initial green/hillside course
run reads only visibility candidate DAT 0; the desert course run reads only
candidate DAT 1. Both runs fully read DAT 287 twice and show the yellow
Kleinwagen at race start. This is runtime evidence for a course-dependent
visibility-resource load, not evidence that either resource reached the
row-run helper or that a particular group mask was applied. The selector pair,
render pointer, mask, and hidden face set remain unobserved. As a result, all
104 matrix visibility masks remain `NOT_APPLIED`, and all original-image rows
remain `NOT_COMPARED`.

The alternate run's summary, screenshots, read trace, hash checks, and runner
logs remain under ignored `analysis/raw/`. The [stage matrix](MCR-06-STAGE-MATRIX.md)
checks both run summaries and screenshot hashes before recording the paired
course/resource result.

## 2026-11-02 follow-up: selected Straßenkreuzer resource and picker projection

Isolated run `analysis/raw/runtime-traces/mcr03/followup/20261102T161245Z-1109065/`
advanced two picker rows from the initial Kleinwagen to the visible
`Straßenkreuzer`, bought the selected vehicle, confirmed the initial course,
and captured the picker, track screen, and race start. The mandatory private
Xvfb smoke passed; the canonical read-only ISO and repository/mounted EXE/DAT
hashes matched; and the bounded 120-second run stopped with expected status
124. The trace contains 1,238 reads, zero failures, and no syscall buffers.
Its SHA-256 is
`7ede2e4d1fab9d50dba93c10aea6da704c4c21125a067e854e44858b6a97a6d3`.

The first resource reads are DAT 287 at `13:14:04.856920` (ordinal 43) and
DAT 261 at `13:14:04.857885` (ordinal 44). DAT 261 is the row-2 variant-8
entry; the picker screenshot displays the row-2 `Straßenkreuzer` label. The
originally reported click-to-read timing below was derived from file
modification metadata; the retained click log has no event timestamp, so the
click time and 0.113-second interval are not independently reproducible. After
the final track-confirm click at `13:14:42.746131`, the same process rereads
all 38,170 bytes of DAT 261 at `13:14:42.859039`, 0.113 seconds later. DAT
287 is read only once in this run. This strongly supports DAT 261 being loaded
for the selected race vehicle, while the submitted DAT-to-render pointer
remains unsampled. The same initial course loads visibility candidate DAT 0,
consistent with the earlier Kleinwagen run; the paired course-arrow run
changes DAT 0 to DAT 1 while keeping DAT 287. These reads distinguish the
selected vehicle payload from a course-dependent visibility-resource load,
but they do not prove which caller selected the map or whether a row-run mask
reached the vehicle renderer.

A fourth controlled run, `analysis/raw/runtime-traces/mcr03/followup/20261102T162846Z-1111593/`,
kept `Straßenkreuzer` selected and advanced the course preview once to the
desert circuit before confirmation. The private-Xvfb smoke and pinned mounted
media checks passed; the isolated Wine process reached its configured
120-second timeout and cleaned up. The 101-second capture shows the desert
course preview, and the 118-second capture shows the same yellow/black car at
the desert race start. Their SHA-256 values are
`b06a36a3fb3a751c7521941a81e6172947b7bb3acc659474cfc348784d7c9278` and
`a7ce40c7347274535d11cf8a8fcca26d79fafef1c5c7f867a420ababd3e41532`.

This run reads DAT 287 once (`13:30:04.615582`), then reads all 38,170 bytes
of DAT 261 twice (`13:30:04.616669` and `13:30:44.792855`). The second DAT
261 read was historically reported to begin 0.231 seconds after the final
track-confirm click at `13:30:44.561523`; this click-to-read interval likewise depends on file
modification metadata and is not independently reproducible. It then fully
reads visibility candidate DAT 1 in 41 calls
(4,026,544 bytes), beginning at `13:30:44.871383`; DAT 0 is not read. The
DAT 1 read begins 0.079 seconds after the second DAT 261 read. In the initial
course Straßenkreuzer run, candidate DAT 0 begins 0.047 seconds after the same
second full DAT 261 read.
buffer-free trace SHA-256 is
`75f7129e1cc4565fe83593ba87775b781696564e1557fc831a63736bd5ce47cb` (1,250
reads, zero failures).

The four controlled race-entry cases now vary vehicle and course independently:
Kleinwagen loads DAT 287 with candidate DAT 0 on the initial course and DAT 1
after the course arrow; Straßenkreuzer loads DAT 261 with candidate DAT 0 on
the initial course and DAT 1 after the same arrow. This strengthens the
course-dependent resource-load finding across two vehicle choices. It still
does not expose the selector pair, prove candidate data reached
`FUN_0044c0c0`/the row-run consumer, or identify the active group mask.

The new 84-second picker screenshot also enables a matched-size projection
comparison. Shape-normalized silhouette IoU is 0.790159 for model-2 variant 0
and 0.788671 for variant 8, so that metric alone does not distinguish these
resources. At the viewer's captured pixel scale after centering the silhouette
boxes, variant 8 scores 0.779269 and variant 0 scores 0.293905. This scale
comparison supports variant 8 and agrees with the complete DAT 261 reread.
The separate color-histogram diagnostic ranks variant 8 first in all four
settings for this capture; these independent image measures still do not
sample the renderer pointer.

For variant 8, the unit screen projection at yaw 120 scores 0.766535 on the
new picker silhouette. The reproducible local search uses yaws within ±10° of
the normalized best and scales 0.90–1.10 in 0.005 steps, with x shifts from
−6 to +6 px and y shifts from −4 to +4 px. It scores 0.805068 at yaw 120,
scale 1.005, and shift (+5, 0) px, a +0.038533 change. The coral/cyan/white
fit overlay is
`analysis/raw/runtime-traces/mcr03/followup/20261102T161245Z-1109065/variant-projection-fit.png`
under ignored `analysis/raw/`. This fit is calibrated to one picker image; it
does not establish native screen parameters, visibility, lighting, or pixel
parity.

## 2026-11-02 preliminary follow-up: three-frame picker sample

Isolated run `analysis/raw/runtime-traces/mcr03/followup/20261102T163936Z-1113987/`
reached the car picker and captured the visibly selected `Straßenkreuzer` at
84, 87, and 90 seconds. Its private-Xvfb isolation smoke passed. The canonical
EXE and DAT hashes matched the mounted read-only media and repository copies;
the bounded Wine process stopped at its expected 95-second timeout (exit 124).
The buffer-free DAT trace has SHA-256
`9f99a91af4b2f67fe5fce9f7f18e2f73947c3077167e1a45bd3cbfcad2fe3874`, 1,120
read calls, and zero failures. It fully reads DAT 261 (38,170 bytes) and DAT
287 (45,651 bytes) in the same picker run. This is consistent with the visible
row-2 selection and the earlier controlled race-entry rereads of DAT 261, but
the picker may load multiple candidate rows; these reads do not identify the
live DAT-to-render pointer.

The same selected car visibly rotates between captures. The 10-degree viewer
sweeps rank variant 8 at 120°, 240°, and 0° for these three frames. This
initial sample suggested a 120-degree pose change every three seconds, but the
repeat below does not reproduce that rate or the missing backdrop. Treat this
sample's timing and culling comparison as preliminary; yaw is inferred from
silhouettes, not read from a game angle field. Do not use one picker screenshot
as a fixed-yaw reference.

| Capture | Variant 8 best yaw | Variant 8 normalized IoU | Variant 0 normalized IoU | Variant 8 best captured-scale IoU | Variant 0 best captured-scale IoU |
| --- | ---: | ---: | ---: | ---: | ---: |
| 84 s | 120° | 0.788671 | 0.790159 | 0.779269 | 0.293905 |
| 87 s | 240° | 0.853990 | 0.804598 | 0.849005 | 0.223086 |
| 90 s | 0° | 0.836877 | 0.826554 | 0.838763 | 0.267115 |

Captured-scale scores use the best angle independently for each variant and
only center the silhouette boxes; they do not align native placement or
lighting. Variant 8 remains the much closer size match across these three
frames, while normalized shape alone is inconclusive at 84 seconds. These are
silhouette diagnostics, not textured pixel parity.

Visibility control was compared at the same variant-8 poses:

| Capture pose | Culling off IoU | Culling on IoU | Difference (on − off) |
| ---: | ---: | ---: | ---: |
| 120° | 0.788671 | 0.808146 | +0.019475 |
| 240° | 0.853990 | 0.827678 | −0.026312 |
| 0° | 0.836877 | 0.842722 | +0.005845 |

In this three-frame sample, back-face culling does not win consistently across
poses. This does not establish the native visibility mask. The 104-row
pipeline and stage matrix are unchanged: viewer stages remain `PASS`, every
visibility mask remains `NOT_APPLIED`, and all original-image rows remain
`NOT_COMPARED`. The row-run consumer, active mask, submitted DAT pointer, and
matched textured pixels remain open.

The 104-resource v26 textured render pipeline is unchanged and its PPM captures
remain byte-identical to v25. The regenerated [stage
matrix](MCR-06-STAGE-MATRIX.md) retains all 12 viewer stages at 104/104
`PASS`, while the original-image comparisons remain `NOT_COMPARED` and every
visibility mask remains `NOT_APPLIED`. The stage matrix now checks the
selected-car trace, click timing, candidate 0/8 sweep manifests, and the
projection-score report before recording this comparison. The PR remains
Draft with recommendation `NEEDS FOLLOW-UP`; its public `linux` check remains
`SKIPPED` under the updated `main` policy. Exact submitted-pointer evidence,
active visibility selectors, row-run application, group masks, and textured
pixel comparison remain open.

## 2026-11-02 correction: repeatable seven-frame picker review

The three-frame sample above is superseded for angle-rate and culling
conclusions by a repeat with the same selection sequence:
`analysis/raw/runtime-traces/mcr03/followup/20261102T164556Z-1115494/`. It
keeps the backdrop and preview border visible in all one-second captures from
84 through 90 seconds. The first run's missing backdrop at 87 and 90 seconds
was not reproduced; its cause remains unknown, and it does not establish a
selected visibility mask.

The private-Xvfb smoke passed, the mounted read-only media matched the pinned
EXE/DAT hashes, and the bounded run ended at status 124 as configured. Its
buffer-free trace SHA-256 is
`2e0f6d03de52b26341c001a1045a5e0d1ffc4b21a202d002cc841f10d72f4fbd`; it has
1,125 read calls and zero failures. With the visible picker label
`Straßenkreuzer`, the process reads all 38,170 bytes of DAT 261 and all 45,651
bytes of DAT 287. This supports the row-2 variant-8 candidate, consistent with
the prior controlled race-entry rereads, but the picker still loads multiple
rows and the trace does not expose the submitted DAT pointer.

| Capture | Screenshot SHA-256 |
| ---: | --- |
| 84s | `eb983c363e43cc2643d47fba23c4dab2a37893432da8a54f220dd0763c682dad` |
| 85s | `c1835ef3e07aed5bfe82baebd1a0336c25c38a7b5740b2b0461d3c3f3ee5ed49` |
| 86s | `51da5a9fdcbf4b0164968f11a3573c97f511d268a5ee746dd0cc7067783231de` |
| 87s | `177a7664d9a92b2ecc3a8f12f6c816198848a1b16f66e8d1176518e716ff71ef` |
| 88s | `c87e1202b818f8a2f8fb55067d2013d4bb8257519adfea3b25ac8b0f1798e697` |
| 89s | `376dfee2c8c47bfc76ebe36a143501f31fe384f8800215cda3468b68b2355601` |
| 90s | `30a0731f26bdea93a101009fcfc50c8daa47998b2044246421a8d5d0dd176df6` |

Both model-2 variants have the same best-fit yaw in each image. It advances
from 60° to 200° in six seconds, with 20–30° changes per nominal second. Since
capture scheduling and the 10° viewer sweep are discrete, no exact native
rotation rate is claimed. The old 40°/s estimate is not repeatable.

| Capture | Best-fit yaw | Variant 0 shape IoU | Variant 8 shape IoU | Variant 0 best captured-scale IoU | Variant 8 best captured-scale IoU |
| --- | ---: | ---: | ---: | ---: | ---: |
| 84 s | 60° | 0.801851 | 0.807920 | 0.214509 | 0.816638 |
| 85 s | 80° | 0.858245 | 0.818450 | 0.250446 | 0.787970 |
| 86 s | 100° | 0.839167 | 0.814882 | 0.285702 | 0.794865 |
| 87 s | 130° | 0.812753 | 0.786842 | 0.295223 | 0.787053 |
| 88 s | 150° | 0.839623 | 0.810309 | 0.287175 | 0.820907 |
| 89 s | 170° | 0.838749 | 0.832593 | 0.276018 | 0.794050 |
| 90 s | 200° | 0.832270 | 0.788034 | 0.237711 | 0.798193 |

Mean normalized shape IoU is 0.831808 for variant 0 and 0.808433 for variant 8.
Mean best captured-scale IoU is 0.263826 for variant 0 and 0.800952 for
variant 8. Thus the scale measure strongly favors variant 8, while normalized
shape alone does not. The scale measure independently chooses each variant's
best angle and center-aligns only silhouette boxes; it is not textured pixel
parity, native placement, or lighting comparison.

At the same seven poses, back-face culling improves normalized IoU in six
frames (mean +0.011764) and captured-scale IoU in all seven (mean +0.013180):

| Pose | Culling off IoU | Culling on IoU | Difference |
| ---: | ---: | ---: | ---: |
| 60° | 0.807920 | 0.823924 | +0.016004 |
| 80° | 0.818450 | 0.808712 | −0.009738 |
| 100° | 0.814882 | 0.822616 | +0.007734 |
| 130° | 0.786842 | 0.790680 | +0.003838 |
| 150° | 0.810309 | 0.835901 | +0.025592 |
| 170° | 0.832593 | 0.862675 | +0.030082 |
| 200° | 0.788034 | 0.796871 | +0.008837 |

This makes culling-on a closer silhouette candidate for this selected row-2
variant-8 sample. It does not show that the original uses global back-face
culling or establish its selector-based row-run mask. Keep the culling-off
104-resource baseline unchanged until this behavior is checked across rows and
matched textured pixels. The full matrix remains at 104 viewer-stage passes,
104 `NOT_APPLIED` visibility masks, and 104 `NOT_COMPARED` original-image rows.

## 2026-11-02 follow-up: runtime picker row, face table, and projection

The focused isolated run is
`analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/`. The
runner's private-Xvfb isolation smoke passed, repository and mounted EXE/DAT
hashes matched the canonical inputs, and the bounded game run ended at its
configured timeout (Wine status 124). The buffer-free file-access trace has
SHA-256
`96eab4ddc3a708a46727cd21d54aa00e7058363ac8cf398ccc2908c6c01c3aa0`; the
captured process-memory summary is
`runtime-picker-selection-angle.json` in that ignored run directory. Its
`angle_1824_degrees` JSON field was mistakenly formatted as a float in the
original summary. Use the adjacent raw `angle_1824_bits` as an unsigned
integer; do not use the float field.

At the four scheduled capture points, the root candidate was `0x23e6c4` and
its embedded preview child was `0x24468c` (`root + 0x5fc8`). The child
`+0x1820` row values were `0, 1, 2, 2`, matching the visible labels
`Micro`, `Kleinwagen`, `Straßenkreuzer`, `Straßenkreuzer` in screenshots at
38, 41, 45, and 49 seconds. The child `+0x16cc` stayed `0` in all four
samples. Its `+0x16c8` table pointer was `0x256364`; the eight observed
`+0x10` selectors in 108-byte entries were `[8, 1, 2, 3, 4, 5, 6, 7]`.
These selectors' relationship to the later draw submission remains
unverified. This distinguishes the live displayed row from the setup/preload
index and prevents treating the earlier ordered variant-8 file reads as proof
of the highlighted row's submitted DAT.

The pinned draw callback chooses the preview renderer at
`child + 0x1894 + row * 0x2e8`, applies `child + 0x1824`, then calls
`FUN_00413700` for projected bounds and `FUN_004137a0` for faces. Runtime
entry addresses were `0x245f20` (row 0), `0x246208` (row 1), and `0x2464f0`
(row 2); row 2 remained the same entry at 49 seconds. The entry's `+0x3c`
pointer values were `0x02245c1c`, `0x02260274`, and `0x0227733c`, respectively.
Static `FUN_00413e40` reads renderer `+0x3c` as its face-table pointer and
`+0x44` as its face count, so the row-specific pointer is tied to submitted
face preparation. `FUN_00413e40` also consults the renderer's per-face flag
array at `+0x4c` when deciding whether a back-facing face is admitted. This
per-face orientation path is distinct from the course-dependent DAT 0/DAT 1
grid-to-row-run resource. A later race-memory sample reads the live row arrays
and mask, but does not directly link either DAT payload to the shared view map.

The `+0x1824` values, read as unsigned integer degrees, were `192`, `310`,
`460`, and `592` (effective angles `192`, `310`, `100`, and `232` modulo 360).
The corresponding screenshots have SHA-256 values:

| Capture | Visible row | Screenshot SHA-256 | Runtime `+0x1824` raw value |
| ---: | --- | --- | ---: |
| 38s | Micro / 0 | `f5d969ddeb8f93c5b7229738e1aae08462d86ba52d852f254b0fc09aee367e68` | 192 |
| 41s | Kleinwagen / 1 | `1277194ab549ae108f5634e06f2917c854fe672cffbfa23696b8c46ea9d2b728` | 310 |
| 45s | Straßenkreuzer / 2 | `95749280b627425aca2889487a7b805feb9d0706119df553873f68a7d68a8b5d` | 460 |
| 49s | Straßenkreuzer / 2 | `800af068e926989a53f3960a07bf60b6bdb1d059384eb1d464a41f76903751c0` | 592 |

These are scheduled process snapshots near the screenshots, not a frame-locked
image/state pair. On the nearest 10-degree viewer sweeps, normalized silhouette
IoU at the sampled angle is `0.691124` / `0.694621` for Kleinwagen variants 0
and 8 at 310 degrees, and `0.439801` / `0.470193` for Straßenkreuzer variants
0 and 8 at 230 degrees (the latter capture's sampled angle is 232 degrees).
Independent best-fit yaws are 280 degrees for both Kleinwagen variants, with
IoU `0.776580` / `0.783827`, and 190 degrees for both Straßenkreuzer
variants, with IoU `0.822372` / `0.830536`. These modest variant-8 advantages
are silhouette diagnostics; the distinct live/best-fit yaws, unmatched
lighting and visibility, and unresolved selected DAT pointer preclude pixel
parity claims. A row-matched comparison sheet is
`analysis/raw/mcr06-picker-focus-review-20261102.png` under ignored
`analysis/raw/`.

The 104-resource v26 render pipeline is unchanged. Its viewer stages remain
104/104 `PASS`; all 104 course visibility masks remain `NOT_APPLIED`; all 104
original-image rows remain `NOT_COMPARED`.

## 2026-11-02 focused live model, material, and visibility probe

The tracked probe
[`probe_mcr06_picker_material_visibility.py`](../scripts/probe_mcr06_picker_material_visibility.py)
repeats the picker sequence under the canonical headless runner. Isolated run
`20261102T183755Z-1141251` passed the private-Xvfb isolation smoke and pinned
EXE/DAT hash checks, then ended at its configured timeout (Wine status 124).
The process-memory read followed screenshot stabilization, so it is a nearby
state sample rather than a frame-locked one. The buffer-free file trace is
`analysis/raw/runtime-traces/mcr03/followup/20261102T183755Z-1141251/file-access.log.gz`.

Static `FUN_004142e0` (RVA `0x142e0`, fresh Evidence
`ev_f49f4f85feb6cc17dff75a258861798819dfca502daea53213c911b5f99de4ec`) reads
the selected renderer's texture-table pointer at `+0x50`, then dereferences
the sample pointer at descriptor `+0x10`. The probe reads the live selected
row from picker child `+0x1820`, uses the traced row stride to reach its
renderer, and hashes the bytes at those descriptor sample pointers. For every
capture, each descriptor's byte array matches one model-row DAT variant, and
the intersection across the complete texture set is variant 8:

| Picker capture | Selected row | Matching DAT resource | Exact texture matches | Runtime angle | Screenshot SHA-256 |
| ---: | ---: | ---: | ---: | ---: | --- |
| 38s, Micro | 0 | 274 | 8/8, variant 8 | 238° | `aa7d694e9d9960fb8ae2d4fa96ebfccf0fb3eb05b774fee67664227665a53fd3` |
| 41s, Kleinwagen | 1 | 287 | 8/8, variant 8 | 348° | `30cf026343c756bf77ef69b5c23a85c66b994a9ee0630084546220f5c9d8f1c2` |
| 45s, Straßenkreuzer | 2 | 261 | 7/7, variant 8 | 502° (142° mod 360) | `8b181f15647a3f70ff38f1e191257d6d4da2a454659bc982f59477a0147aea65` |
| 49s, Straßenkreuzer | 2 | 261 | 7/7, variant 8 | 664° (304° mod 360) | `6515580ae6397b065a7607b803e34cfdfb8b2d143516beabbc2e715773acace9` |

This is direct runtime material-buffer evidence for rows 0–2. It does not
byte-match the selected renderer's full geometry allocation to the DAT mesh.
In each sample the renderer has visibility mask `0x6`; 240 row-run pointers
are readable, all records have flags zero, and the mask suppresses zero rows.
This describes picker frames. A separate race probe below reads the active
race renderer arrays, but does not directly link DAT 0/1/2 bytes to the shared
visibility-map builder.

The original-image measurements are in the [focused stage-matrix section](MCR-06-STAGE-MATRIX.md#focused-runtime-selection-picker-pose-and-visibility-checks).
On the row-0/1 captures, the nearest 10° viewer poses (240°/350°, each within
2° of the recorded runtime angle) slightly favor variant 0 on the untransformed
shape and captured-scale metrics. A bounded fixed-yaw fit of variant 8 improves
the screen-space IoU to 0.616182 for Micro and 0.672020 for Kleinwagen. On the
separate row-2 pose run, the 2° windows and local fit improve variant-8
silhouette scores at two near-sampled poses. The reports and overlays remain
diagnostics; they do not match texture color, native placement, lighting, or
pixel rasterization.

The row-2 diagnostic image
`analysis/raw/mcr06-picker-runtime-pose-fit-review-20261102.png` was regenerated
with explicit captions that the material-binding and pose samples come from
separate isolated runs. Its SHA-256 is
`0f285f79a8fa1dc1e9089c47cdab741ba6a733c8e284edc09916f98975e497b0`.
The 104-resource v26 pipeline remains untouched: all 12 viewer stages are
104/104 `PASS`, all course visibility masks remain `NOT_APPLIED`, and all
original-image rows remain `NOT_COMPARED`.

## 2026-11-02 live race renderer and course row-run comparison

The race probe
[`probe_mcr06_race_visibility.py`](../scripts/probe_mcr06_race_visibility.py)
finds one low-address renderer-shaped object whose face count is 318 and whose
seven live texture buffers exactly match variant 8 for row 2 / DAT 261. It
reads the row-record pointer array at `+0x29c`, the parallel per-row run-word
count array at `+0x2a0`, the mode at `+0x174`, the projected height at `+0x154`,
and the mask at `+0x2a4`. The memory sample follows the scheduled screenshot
stabilization and is near the frame, not synchronized to a rendered pixel.

This array interpretation is confirmed by the pinned EXE's `FUN_004137a0`
(RVA `0x137a0`, Evidence
`ev_e272f54c5121b82fb4b6b6dd50ce3011e00b70113ab5e17d4e89ab823d08762d`):
VA `0x4137b4` stores the count-array pointer at `+0x2a0`, VA `0x4137c3` stores
the row-record pointer array at `+0x29c`, and VAs `0x4137fd`–`0x41380e` load
the per-row word count and record pointer. The preparation loop advances the
count by three words and each record pointer by six bytes per run. In
`FUN_004142e0` (RVA `0x142e0`, Evidence
`ev_4c6c23f3926bf5194490629c6b1ae87b5f4bd47e433c81a5142dad0564aa24d7`), VA
`0x41476e` tests each run flag against the mask; matching bits suppress the
write, and flag bit 0 selects a palette-ramp base.

The paired run traces keep the vehicle sequence fixed. The initial course
fully reads DAT 0 and the selected DAT 261 twice; the desert sequence fully
reads DAT 1 and DAT 261 twice. DAT 287 is also read once as part of the same
preload sequence. The resource summary reports zero failed reads in both runs.

| Course | Isolated memory run / capture | Race clock | Live renderer | Row-run state | Mask / suppressed | Selected resources |
| --- | --- | ---: | --- | --- | --- | --- |
| Initial green/hillside | `20261102T191339Z-1149190`, 115s | 8.00s | mode 1, height 36; variant 8, 7/7 exact | 36/36 rows readable; 122 runs: flag 0 = 55, flag 1 = 67 | `0x6` / 0 | DAT 0: 3,088,384 bytes in 31 reads; DAT 261: 38,170 bytes ×2 |
| Desert after one next-arrow step | `20261102T192245Z-1151247`, 116s | 7.67s | mode 1, height 36; variant 8, 7/7 exact | 36/36 rows readable; 90 runs: flag 0 = 45, flag 1 = 45 | `0x6` / 0 | DAT 1: 4,026,544 bytes in 41 reads; DAT 261: 38,170 bytes ×2 |
| Course after two next-arrow steps | `20261102T195154Z-1157612`, 118s | 9.52s | mode 1, height 36; variant 8, 7/7 exact | 36/36 rows readable; 121 runs: flag 0 = 54, flag 1 = 67 | `0x6` / 0 | DAT 2: 3,430,440 bytes in 35 reads; DAT 261: 38,170 bytes ×2; DAT 287: 45,651 bytes once |
| Two-arrow repeat with earlier confirmation | `20261102T200859Z-1160680`, 118s | 11.14s | mode 1, height 36; variant 8, 7/7 exact | 36/36 rows readable; 121 runs: flag 0 = 54, flag 1 = 67 | `0x6` / 0 | DAT 2: 3,430,440 bytes in 35 reads; DAT 261: 38,170 bytes ×2; DAT 287: 45,651 bytes once |

All four stable samples have 36 readable rows and no invalid records. Their
race clocks are 8.00s, 7.67s, 9.52s, and 11.14s. The later DAT 2 sample repeats
the same 121 runs and flag frequencies as its 9.52s sample; the vehicle remains
at the start grid. The 122/90/121/121 counts are course-correlated observations,
not a causal comparison of DAT 0/1/2. Flags 0 and 1 do not overlap mask `0x6`,
and no sampled run is suppressed. An earlier two-arrow sample at 6.38s had a
transient mask `0x7` and 36 invalid row records; it is excluded from the
stable comparison. These captures confirm the live race consumer arrays and
mask but do not identify the DAT-to-view-map input or show an applied
suppressing flag.

The memory reports are
`analysis/raw/runtime-traces/mcr03/followup/20261102T191339Z-1149190/runtime-race-renderer-visibility-probe.json`
and
`analysis/raw/runtime-traces/mcr03/followup/20261102T192245Z-1151247/runtime-race-renderer-visibility-probe.json`,
`analysis/raw/runtime-traces/mcr03/followup/20261102T195154Z-1157612/runtime-race-renderer-visibility-probe.json`, and
`analysis/raw/runtime-traces/mcr03/followup/20261102T200859Z-1160680/runtime-race-renderer-visibility-probe.json`.
Their buffer-free DAT trace SHA-256 values are
`110858a18ed18d1c6fc22edafb2e4443ceca6c740fae025d6d550e04d03104f7`,
`959eebac38d22ad785bc2e4061f765ef81936bc677eb8ed1899bfd1c543166dc`,
`0064ec6ae1792c044061bbd1be4f04917aa2763839d7e6a4c562a0cc79bf7`, and
`9e04631205f55c304fa7a6590c1cb4f5fa818d266d644efea88200bc2a9aaa85`.
All four stable runs passed the private-Xvfb smoke. Post-run hashes for both
the repository and mounted executable/DAT matched the canonical EXE and DAT;
each bounded run ended at its configured timeout (Wine status 124).

The visual context sheet
`analysis/raw/mcr06-race-course-visibility-context-20261102.png` shows the
exact initial, desert, and two-arrow screenshots used by the three memory
probes (115s, 116s, and 118s). Its SHA-256 is
`3ddf13cdbba57beb51daa03e43376bf35e5ddd13bd1ed6a1251de052e7fa9876`.
These are separate isolated runs, not a pixel-matched comparison; the sheet
shows course context only. Memory was sampled after each screenshot stabilized,
so it is near in time but not frame-locked. This is not an appearance-parity
claim.

The per-resource viewer matrix remains unchanged: all 12 viewer stages pass
104/104, all 104 viewer course-mask stages remain `NOT_APPLIED`, and all 104
original-image rows remain `NOT_COMPARED`.

## 2026-11-02 controlled Micro selection and race visibility sample

Isolated run `20261102T204404Z-1169334` passed the private-Xvfb smoke and used
the hash-pinned, read-only ISO. Two picker left-arrow actions changed the
captured default row 2 to Micro / row 0 before race confirmation. The 90s
picker capture displays the Micro label and sprite but has an incomplete
black backdrop; it is not used as a projection reference. Post-run repository
and mounted executable/DAT hashes matched the canonical values. The Wine run
ended at its configured 120s timeout (status 124).

At runner second 118 (HUD 11.50s), one process-memory candidate renderer
matched all eight indexed texture buffers to variant 8 across row-0 DAT IDs
266–278. Its mode-1 face count is 184; its 30-row pointer and count tables are
readable and valid, with 45 nonempty runs (flag 0:30, flag 1:15), active mask
`0x6`, and zero suppressed runs. The screenshot SHA-256 is
`d8faebc75b243a9e1c860c140a4927a1b173e2ad826a718cbb163088cdf20fec`. The
buffer-free DAT trace SHA-256 is
`d0e6fa7a5a5f6b6604daa2ea2c0faa01e9199b5ec548030dde7941ade054f9f2`; its
summary confirms DAT 2 fully read (3,430,440 bytes in 35 calls), DAT 274
first-read (37,064 unique bytes), DAT 287 read once, and zero failed reads.

The manual's configuration screenshot labels Up as Gas. The XTEST helper log
confirms that an Up key-down/key-up hold reached focused X11 window `0x800042`
for 3,000ms starting at runner second 114. The active game binding was not
verified in the controls UI. A pixel comparison of screenshots from runner
seconds 112, 115, 118, and 119 reports zero changed pixels in the vehicle ROI
`(270,180)-(390,260)` for all three later frames. The full 640×460 viewport
changes by 676, 659, and 665 pixels, localized to the HUD/start-light region.
This is evidence of no visible movement in the sampled car pixels, not proof
that the input was applied or rejected. The comparison JSON is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/micro-up-hold-pixel-comparison.json`
(SHA-256
`b219089ab1e7b3eec3d1c4d2be04498380c7106518467743e031f094745abae2`). The
process report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/runtime-race-renderer-visibility-probe.json`
(SHA-256
`2016f7aa2f7c62836f7e04c80d9f5b58323a5b7d05937d0b9b50e814b4326fd1`).

The row-0 observation extends the race memory sample set; it does not change
the viewer matrix. The 104-resource rendering stages remain passing, course
visibility remains unapplied to viewer resources, and original-image pixel
parity remains unmeasured.

## 2026-11-02 matched initial-course Micro race visibility sample

Run `20261102T205545Z-1172197` selects Micro / picker row 0 with two left-arrow
clicks, then chooses the initial green/hillside course. The isolated picker
capture at 90 seconds visibly shows the `Micro` label and car with the scene
backdrop; its SHA-256 is
`d0a4986d4e46db23cb56e085216ecd7a3f60adf5f891f8f0d73c4c0dfded9b14`. The
115-second race capture shows the selected car at the start grid at HUD 8.62s
(SHA-256
`18a7937663440bb69b0e4421b1177b7e874827093300a9da75d162bf691b53df`).

The selected mode-1 renderer has 184 faces and uniquely matches all eight
live texture buffers to DAT 274 / variant 8. Its row-pointer and count arrays
contain 30 readable rows, no invalid or empty rows, and 46 nonempty runs
(flag 0:30, flag 1:16); mask `0x6` suppresses zero runs. The buffer-free DAT
summary records zero failed reads: course DAT 0 is fully read (3,088,384
bytes in 31 calls), DAT 274 is read twice (37,064 unique bytes), and DAT 287
once (45,651 bytes). The DAT trace SHA-256 is
`2763a24ede123d2fbc1fa5b604a77d9c071c319c93d37346cc523f3f9f77de70`; the
summary SHA-256 is
`d7854c4e710daf95ef303678bfbe8ae944e5f92beb8db4c9679a26819e7f69f0`; the
process-memory report SHA-256 is
`2a7d161b601be41978ee07ef6e28fddd94a46df815860ff23b290b8670c3c34a`.

The private-Xvfb isolation smoke passed. The pinned repository and mounted
EXE/DAT hashes all matched after the run; Wine reached the configured 120s
timeout (status 124). The same initial course was sampled with row 2 / DAT 261
variant 8 at HUD 8.00s: that renderer had 36 readable rows and 122 runs
(flags 0:55, 1:67), also with mask `0x6` and zero suppressed runs. Both
captures fully read course DAT 0. Their 0.62s race-phase difference and
different geometry mean the row-count and run-count changes (36/122 versus
30/46) are observations, not an isolated vehicle-only visibility effect.
Neither sample records a run suppressed by the mask or links the DAT 0 bytes
to the shared view-map builder. The new screenshot and traces remain in the
ignored run directory
`analysis/raw/runtime-traces/mcr03/followup/20261102T205545Z-1172197/`.

![Isolated Asphalt Duell picker showing Micro / row 0 with the initial-course scene visible.](https://github.com/user-attachments/assets/e079e3dd-70ad-4cf5-9515-78d61985acbd)

![Isolated initial-course race capture with Micro at the start grid at HUD 8.62 seconds.](https://github.com/user-attachments/assets/ccb9ccd5-dafc-47ff-bf36-92d2eec73993)


## 2026-11-02 all-row live picker material and projection follow-up

The isolated run `20261102T193133Z-1152911` passed the headless isolation
smoke; post-run hashes for the repository and mounted EXE/DAT matched the
pinned values. It ended at the configured Wine timeout (status 124). The full report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json`;
its DAT summary reports zero failed reads. The probe reads the displayed row
from picker child `+0x1820`, the integer angle from `+0x1824`, and the selected
renderer texture descriptors at `+0x50`. For each model, it compares every
live indexed sample against all 13 DAT variants. The complete live sample
sets uniquely match variant 8 for rows 0–7: DAT 274, 287, 261, 300, 313, 352,
326, and 339. This is direct runtime texture-buffer identity, not a match of
the full geometry allocation.

Each selected picker renderer reports mask `0x6`; its 240 readable row-run
records have flag zero, so no picker runs are suppressed. The all-row
projection review pairs each isolated screenshot with variant 0 and 8 sweeps
for the same model and centers the score on the sampled angle. The nearest
pose normalized-shape IoU and bounded variant-8 screen-fit IoU are recorded
in the [stage matrix](MCR-06-STAGE-MATRIX.md#eight-row-runtime-selection-and-picker-projection-review).
The fitted IoU improves over unit projection for all eight rows, while the
unadjusted nearest pose slightly favors variant 0 for several captures. These
are binary-silhouette measurements; their fit does not recover camera
parameters or establish textured-pixel parity. The specific rows 3–5 overlays
and eight original picker screenshots are generated from the ignored run
outputs by the renderers in `analysis/scripts/`. The all-row variant-8 fit
sheet is `analysis/raw/mcr06-picker-runtime-projection-all-rows-20261102.png`
(SHA-256
`7bc325ce4fb1e238dc76885e80599c94fb5d4810f47d06daaf7f6f2169f87fea`); it
visualizes the unit-to-fit score changes and remains silhouette-only.

The screenshots and process snapshots were taken after each scheduled capture
stabilized and are near-synchronous, not frame-locked. The live picker mask
samples do not identify or apply the race course visibility map. The 104-row
viewer pipeline remains unchanged: all viewer stages are `PASS`, all
per-resource viewer course-visibility states remain `NOT_APPLIED`, and all
original-image matrix rows remain `NOT_COMPARED`.

## 2026-11-02 direct runtime face-metadata match and Multi projection refinement

The all-row picker/material probe was extended to read the selected renderer's
bounded face-table allocation and per-face group array. It parses the pinned
DAT variant-8 face selectors at source byte `+28` and the one-byte-per-face
component groups after the last texture sample. For every selected row, the
runtime prefix selector at internal face byte `+0x2c` and the runtime group
array exactly match the corresponding source sequences. The complete result
is in the
[runtime matrix](MCR-06-STAGE-MATRIX.md#direct-runtime-face-metadata-and-refined-multi-picker-pose).

Run `20261102T211925Z-1176495` passed the headless private-Xvfb isolation
smoke; post-run repository and mounted EXE/DAT hashes match the pinned build.
The bounded Wine session ended at its 72-second limit (status 124) after all
eight row samples were recorded. Its report SHA-256 is
`4519d76b4ccf9c5361fc34ab8c26dbc58a8f359ecb99fa4021e4910eebd3cb78`; the
count/stride audit report SHA-256 is
`75e5129290d959b507124d64c97eaec2f4282f11dca2d205800443ff0e20f8eb`. The
probe stores hashes, equality results, and bounded mismatch indices, not raw
game-memory bytes. All eight live renderer texture sets still uniquely match
variant 8. Each live face count is its DAT face count plus 52, and each
`face_flags - face_table` pointer difference is exactly `face_count × 52`
bytes. The exact selector and group prefixes establish those metadata fields
in source order; they do not byte-match vertices, corner indices, UVs, colors,
or the 52-face generated suffix. The full 104-resource viewer pipeline is
unchanged at 104/104 passes; reference statuses remain `NOT_COMPARED` and
viewer course-visibility states remain `NOT_APPLIED`.

The same isolated picker screenshots provide two Multi / row-5 comparisons
with live variant-8 buffers. A focused 2° sweep around each screenshot's best
silhouette pose yields the same empirical relationship: live angle 272° maps
to viewer yaw 244°, and live angle 256° maps to viewer yaw 228°. Both pairs
have a −28° offset. At the two best yaws, unit pixel-scale silhouette IoU is
`0.743745` and `0.750415`; bounded local screen fits reach `0.816766` and
`0.861749`, respectively. The second fit uses scale 1.000 and translation
`(-4, 0)` pixels. For the 256° capture, the exact 256° viewer pose scores
`0.542791` at unit transform and `0.569803` after a bounded fit. The combined
two-capture overlay is
`analysis/raw/runtime-traces/mcr03/followup/20261102T211925Z-1176495/multi-angle-offset-two-captures.png`.

This repeated offset and IoU improvement are silhouette evidence, not proof
that the live angle field is passed as a direct yaw or that −28° is a native
transform. The process reads follow screenshot stabilization and are not
frame-locked; further work should capture the angle and rendered frame more
tightly before changing the native-camera path. The focused 11-frame sweep
also exposed that the scoring tool accepted only three-frame 2° manifests. Its
validator now accepts a contiguous odd-length focused window when its angles
match the manifest center and radius; the existing three-frame format remains
valid.

The Micro visibility timeline sampled the initial-course race at runner
seconds 106, 109, 112, 115, and 117. The car ROI had zero changed pixels
between these captures; whole-viewport differences were confined to HUD and
start-light pixels. This documents no visible car movement in the sampled
frames, without identifying why. A separate attempted desert navigation run
(`20261102T210729Z-1174687`) remained on the main menu and found no renderer;
it is excluded as a navigation failure. The race probe's expected row and
label now identify a selection attempt until a screenshot visually confirms
the UI.

## 2026-11-02 warmed runtime angle sample and all-row picker pose comparison

The previous all-row angle comparison excluded Micro because its only
selected-angle read was 332.836 ms after the screenshot file mtime. The probe
now takes a 36-second warm-up capture after entering the picker, starts a
100-Hz poll of the adjacent selected-row word at child `+0x1820` and angle
word at `+0x1824`, and scores Micro at 38 seconds. The nearest live-angle poll
is 3.294 ms before the screenshot
mtime. Its full renderer read is later (+273.888 ms), so the near-time value
comes specifically from the lightweight poll, not that delayed snapshot.
Run `20261102T223148Z-1193581` passed its private-Xvfb isolation smoke and
post-run EXE/DAT hash checks. It reached the configured Wine timeout after all
captures (status 124).

The new eight-row cycle displays each localized picker label; the selected row
at child `+0x1820` and integer angle at `+0x1824` agree with each screenshot.
Every sampled texture buffer
matches the same row's variant 8, and the source selector/group prefixes
match the live face arrays. For Micro the target is DAT 274 / variant 8 at
218°, and the sample is −3.294 ms from the screenshot mtime. The previous
near-synchronous capture set supplies rows 1–7. These samples are close in
wall-clock time but are not frame-presentation locks.

An opt-in viewer transform offset of −16° improves exact-pose normalized
silhouette IoU on all eight model rows. The mean changes from `0.671853` to
`0.754637`, and the scale-preserving centered mean changes from `0.664835` to
`0.745196`. Micro changes from `0.722385` to `0.873130`. Each pair uses the
same sampled angle and variant-8 geometry; the viewer sweeps are three frames
at two-degree spacing, and the score selects only the center pose. The offset
is an empirical viewer calibration, not a recovered constant from
`AsphaltDuell.exe` and not a change to the default 104-resource camera.

The all-row score record is ignored at
`analysis/raw/mcr06-picker-angle-calibration-runtime-rows0-7.json`; the seven-row
and Micro comparison figures stay under `analysis/raw/`. The merged report
SHA-256 is
`81574de4ed19c0fda747485eb8cc0e1b85038c6a552e7f1859bc2351256a7a42`; the
seven-row and Micro panel hashes are
`caabcae5e19a62f049facff98e4b3f9151ec3f89f0233edd85bda8b6247e60ca` and
`7d33ba84bbd97a951f3dee225b857b6f9c9a62c63b6e18ed5597f655aa631b14`.
The pinned EXE is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; the
canonical DAT is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
viewer still uses its orbit projection, so this silhouette gain does not
establish native projection, lighting, texture color, visibility, or pixel
parity. The 104-resource default render remains angle 0° with reference
comparisons `NOT_COMPARED` and course-mask application `NOT_APPLIED`.

The owner separately confirmed manually under Wine that Arrow Up accelerates
the car forward after the race has started. Automated run
`20261102T221713Z-1190248` began its race-start gate at runner second 106. The
gate saw 74 green-lamp pixels, then two dark captures 11.27 seconds later;
only then did it hold Up for ten seconds on the focused private X11 window.
The runner-second-130 screenshot shows the race clock at `00:21:38`. The
car ROI `(270,180)-(390,260)` is pixel-identical to the second-106 baseline at
112, 115, 118, 121, 124, and 130 seconds. Full-viewport changes are 630, 625,
288, 432, 366, and 423 pixels, respectively, while the timer/HUD advances.
This is an in-race test. It still does not show game-side receipt of XTEST
input, so the no-motion result remains an automation-delivery gap and does not
contradict the manual control observation. The bounded memory report SHA-256
is `d0e314b3720752516edc604d8d98d39765f7dd81409c7566d422f3b92d86e624`; the
ROI difference report SHA-256 is
`225a0f534b75730119f64afc5bb5a7c10b9504fb95d9f0a59889998e1180c2ac`. The
before/after panel is
`analysis/raw/runtime-traces/mcr03/followup/20261102T221713Z-1190248/race-start-gated-up-comparison.png`
(SHA-256
`7f0986c63bf0e518430dfa7007fbdd03a6d11a532cd28492c8407c680c9a7ed8`). Do
not repeat this same injection without changing the delivery method.

The current `cmake --build --preset dev --parallel 4` and
`ctest --preset dev --output-on-failure` pass; CTest reports 20/20, including
the hash-bound 104-resource canonical appearance validation. A direct
`mcr_vehicle_viewer --validate-all --native-picker-camera
--native-picker-angle-offset -16` check is rejected before batch rendering,
preserving the calibrated offset as an interactive diagnostic only.

## 2026-11-02 update: direct runtime vertex-allocation comparison

Isolated run `20261102T224906Z-1196174` passed the private-Xvfb isolation
smoke and post-run checks for the pinned executable, DAT, and mounted media.
The schema-v6 picker probe records the renderer vertex pointer at entry
`+0x40` and count at `+0x48`. The source DAT coordinates are read from the
variant-8 resource table. It compares only SHA-256 digests, equality results,
and bounded mismatch indices; no live process-memory bytes are written to the
report. All eight live texture sets still uniquely match variant 8, and the
source face-selector and component-group prefixes still match exactly.

The pointer to the live texture-descriptor table at `+0x50` is exactly
`vertex_table + live_vertex_count × 28` in every sampled row. Runtime counts
are source vertices plus 64 generated vertices on all eight rows, consistent
with the four-wheel assembly count. However, each sampled first-12-byte XYZ
prefix differs at every source vertex. Row 1's prefix hash is identical at
the 41s and 42s captures while its sampled picker angle changes from 350° to
32°. This makes the mismatch repeatable across those two captures, but does
not establish which resource or writer produced the sampled coordinates.

The static loader/consumer evidence is tied to executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`:

- `FUN_00417ae0` (RVA `0x17ae0`, Ghidra Evidence
  `ev_289000bcda5076b7164ecf36ff55d9ad24e6f95a10c9c70700f5082f4fb7d89b`)
  reads the mode-1 vertex triples from payload offset 40 and copies their
  three dwords into records with a `0x1c` stride.
- `FUN_00415be0` (RVA `0x15be0`, Evidence
  `ev_7fc10e5c82299b925ca45e4120896f70bcd3114218e9a60bebd29d9719f1e24c`)
  copies those seven-dword records to the renderer vertex allocation and
  reserves the additional 64 generated vertices.
- `FUN_00413700` (RVA `0x13700`, assembly Evidence
  `ev_c9eb8ae50723b6aa976dd2d92e6bbc2c978358a066931636852f883392c13edf`)
  passes the renderer `+0x40/+0x48` fields to `FUN_00413a60`.
- `FUN_00413a60` (RVA `0x13a60`, assembly Evidence
  `ev_f7344e5540cb95310fef333b3e8b6253a4c76d915f3abf475ca7c16b74798f5e`)
  reads coordinates at `+0/+4/+8`, writes transformed values at
  `+0x0c/+0x10/+0x14`, and later normalizes the projected fields. The
  mode-2 clipper `FUN_004156c0` (RVA `0x156c0`, Evidence
  `ev_ab870f64d5a957c8e0b731528bf9b64949a6221713a63a54d568565b9e97d3bf`)
  also updates projected fields.

These static paths do not explain the mismatch in the post-capture memory
sample. It is not evidence that the displayed car selected another DAT row.
The next probe should establish the same allocation's address and bytes at an
earlier point in its lifecycle before changing geometry import, wheel data, or
picker projection. The 104-resource rendering pipeline remains unchanged.

## 2026-11-03 follow-up: live mode-1 DirectDraw pixel comparison

The final projected-geometry and DirectDraw consumer are now correlated for
one active Micro race frame. Isolated run
`20261103T001101Z-1220728` reads the row-0 renderer in mode 1, matches all
eight live material buffers to DAT 274 variant 8, and samples its 110×30
RGB565 output surface at `+0x14c`. Its runtime rectangle is
`[302,206,357,236]`; the corresponding 55×30 screen output matches 1,121
covered pixels from the near-time DirectDraw screenshot after the native
RGB565 horizontal-pair resolve: 805 exact RGB888 values, all within one
channel level, mean absolute channel error 0.142. The live projected vertex
extents and pinned `FUN_00413700` → `FUN_004137a0` → `FUN_00414d00` path
support this projection and conversion match. See the
[run evidence and caveats](MCR-06-STAGE-MATRIX.md#active-race-mode-1-surface-matches-the-directdraw-frame).

This establishes a strong single-frame race-render match, not general
appearance parity: the screenshot and memory read are near-time rather than
frame-locked; zero-containing pairs are omitted because the pre-render
DirectDraw underlay was not sampled; additional model/variant frames, picker
projection, individual corner/UV attribution, and course-mask effects remain
open. The 104-resource pipeline is unchanged at 104/104 required viewer-stage
passes; all 104 original-image rows remain `NOT_COMPARED` and course
visibility remains `NOT_APPLIED`.

## 2026-11-03 follow-up: repeat on Kleinwagen and Straßenkreuzer

The next two isolated initial-course samples reproduce the live model,
variant, geometry, and mode-1 pixel results for picker rows 1 and 2. Both runs
passed private-Xvfb smoke and the canonical read-only EXE/DAT checks; their
HUD-clock capture gates passed before the final renderer sample. The picker
frames visibly confirm `Kleinwagen` and `Straßenkreuzer`, respectively.

For Kleinwagen / row 1, run `20261103T002115Z-1222491` reads all eight live
materials as DAT 287 variant 8. The 126 source XYZ triples match the start of
the live vertex table exactly after translation `[0,208,0]`; the following 64
generated wheel vertices are within one coordinate unit and all group markers
match. The mode-1 surface is 140×30 RGB565 at `[295,206,365,236]` after its
horizontal pair resolve. Against the race screenshot, 979 of 1,301 covered
pixels are exact RGB888 matches, all are within one channel level, and mean
absolute channel error is 0.109.

For Straßenkreuzer / row 2, run `20261103T002433Z-1223376` uniquely matches
all seven live materials to DAT 261 variant 8. Its 134 source XYZ triples
match the live table after translation `[0,138,0]`; its generated 64-vertex
wheel suffix is within one coordinate unit and all group markers match. The
170×36 RGB565 mode-1 surface maps to `[285,202,370,238]`; 1,213 of 1,758
covered pixels match exactly, all within one channel level, with mean absolute
channel error 0.159. The row-2 renderer has 36 readable visibility rows, 122
runs, mask `0x6`, and zero suppressed runs.

Across Micro, Kleinwagen, Straßenkreuzer, Kleinlaster, Transporter, and Multi,
the active race renderer is mode 1 and selects variant 8 for DAT rows 274,
287, 261, 300, 313, and 352.
Each live source mesh has an exact identity-plus-translation relationship to
its corresponding DAT XYZ sequence, and the current RGB565 resolve matches
each screenshot within one channel level for every fully covered comparison
pixel. The exact values, run hashes, and remaining caveats are in the
[stage-matrix comparison](MCR-06-STAGE-MATRIX.md#active-race-mode-1-comparison-across-all-eight-vehicle-rows).
These matches are not frame-locked; the zero-sample underlay, other model and
variant combinations, picker projection, per-face UV attribution, and course
mask application remain unresolved. The 104-resource viewer pipeline remains
unchanged.

## 2026-11-03 follow-up: five-row picker DirectDraw target and origin

The picker probe now samples the mode-2 target at the projected origin used by
the pinned executable. In `FUN_00414d00` (RVA `0x14d00`, evidence
`ev_5fdc3fa7108670b2ec9ee9d6b1fe5fa243253e726a2d13cac7bdf18125fea2bd`, EXE
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
the destination address is derived from target base `+0`, pitch `+0x14`, and
the renderer origin at `+0x144/+0x148`. The earlier target comparison omitted
that origin and its Micro 100% panel score is withdrawn as vehicle-pixel
evidence. A regression test now covers nonzero origin offsets and padded
DirectDraw pitch.

Isolated run `20261103T011959Z-1236635` passed private-Xvfb smoke and the
canonical post-run EXE/DAT checks. Its screenshots visibly show Micro,
Kleinwagen, Straßenkreuzer, Kleinlaster, and Transporter; the corresponding
sampled memory rows are 0–4. Each target buffer was stable on an immediate
repeat and was sampled within 7.846 ms of its screenshot mtime. The corrected
origin-aware search placed the mode-2 outputs over the visible cars. Exact
RGB888 agreement ranged from 19.63% to 45.47%, with mean absolute channel
error from 23.96 to 69.93 and maximum error 255. These scores include
destination-underlay pixels and are partial matches, not parity.

The run directly observes the picker renderer's mode 2, live row selection,
the per-row intermediate surface dimensions and origin, and the final
RGB565 target contents. It does not isolate the remaining color/pose error or
attribute source pixels to individual face selectors, corners, UVs, and
material descriptors. The other three picker rows and frame-locked matching
remain open. The full 104-resource viewer pipeline remains 104/104 required
stages passing; original-image comparisons remain `NOT_COMPARED`, and course
visibility remains `NOT_APPLIED`. The stage-matrix table records the run
metrics and report hashes.

## Foreground-targeted Arrow Up hold after race start

The automated hold was sent only after the start lamps cleared and the HUD
clock advanced twice. The first Win32 helper launch had no foreground window;
launching it on the same named Wine desktop as the game corrected that
context. In isolated run `20261103T013916Z-1241358`, Wine reported foreground
class/title `AsphaltDuell` and accepted one `SendInput` key-down and key-up
for Up held 10 seconds.

The vehicle ROI is pixel-identical to the runner-second-106 baseline at all
six later captures through second 130. The full viewport changes only in the
clock/start-light regions; masking those leaves zero changed pixels. Runtime
state still selects Micro / row 0 / DAT 274 variant 8 and reports zero steering
and spin at the samples. This automated run does not show movement despite a
foreground-targeted API event; the owner's manual Arrow Up confirmation
remains separate verified evidence. The comparison does not establish which
game-side input-processing stage failed to produce visible movement.

The machine-readable ROI and viewport comparison is
`analysis/raw/runtime-traces/mcr03/followup/20261103T013916Z-1241358/race-start-sendinput-roi-diff.json`
(SHA-256
`f2a572dceb0c8c32b64dc9a31d05cd759b36b08ad254dfe7c2e8788d821d6350`). The
runtime report SHA-256 is
`1e7a4113d4cfeeb5057db6a481faabd6e7f35306f20b4d7df5d63a3b4eb78801`, and the
buffer-free file-access trace is
`e4abb369e8a6a905bdb46395177d25b1ba375b8fc1c3dbb585f24313e6564b84`. All
media and traces remain ignored under `analysis/raw/`.

## Kleinlaster / row 3 active-race appearance

Run `20261103T014508Z-1242752` selected Kleinlaster with one right-arrow click
from the default Straßenkreuzer row. The `picker-90s.png` frame visibly reads
`Kleinlaster`, and the live selected-row field reports 3. The active HUD-clock
gate passed with changed-pixel counts `[405,273,228]` between runner seconds
106, 109, 112, and 115.

The live mode-1 renderer has 347 faces and eight material buffers that each
uniquely match variant 8 of DAT 300. Its 146 source XYZ vertices match the
corresponding DAT sequence under identity transform plus `[0,187,0]`; the 64
generated wheel vertices are within one coordinate unit, with all group
markers matching. The visibility table exposes 42 rows and 132 nonempty runs,
flags 0/1, mask `0x6`, and zero suppressed runs.

The 162×42 RGB565 surface resolves horizontally to the screen rectangle
`[289,197,370,239]`. Of 1,952 fully covered screenshot pixels, 1,368 match
exactly; all are within one channel level (mean absolute error 0.139, max 1).
The screenshot and memory reads are near-time, not frame-locked. This extends
the direct active-race mode-1 comparison to six model rows; the remaining
rows, variants, original-image matrix, picker projection, and per-face
corner/UV attribution remain open. The 104-resource pipeline is unchanged.

The run report, file-access trace, picker frame, and race frame SHA-256 values
are `995fc05ce1fe3c46fd7797fff37670bffa752f3873ae7b9665e2f6b7ef9ff6fb`,
`217aa58a678d6ce348cd7117e4f432fb65463e91a7a59b5998459f6856cd41c3`,
`341b1f65d31d4cc6d01ff0c04f5955158de195bc2342e37844ab00690841b57b`, and
`2aeb326199a421ddaead34caa79fa840f273eb176fa182df8c36f2f1475b16ee`.

## Transporter / row 4 active-race appearance

Run `20261103T014915Z-1243740` selected Transporter with two right-arrow
clicks from the default row. The `picker-90s.png` frame visibly reads
`Transporter`, and live memory reports selected row 4. Its active-clock gate
passed with changed-pixel counts `[197,276,98]` across seconds 106, 109, 112,
and 115.

The live mode-1 renderer has 184 faces and seven material buffers uniquely
matching DAT 313 variant 8. Its 68 source XYZ vertices match the DAT sequence
under identity transform plus `[0,240,0]`; the 64 generated wheel vertices
are within one coordinate unit, with all group markers matching. The
visibility table exposes 40 rows and 136 nonempty runs, flags 0/1, mask `0x6`,
and zero suppressed runs.

The 154×40 RGB565 surface resolves to `[294,200,371,240]`. Of 1,972 fully
covered screenshot pixels, 1,427 match exactly; all are within one channel
level (mean absolute error 0.135, max 1). The screenshot and memory reads are
near-time, not frame-locked. This extends the direct race comparison to six
model rows while the 104-resource viewer pipeline remains unchanged.

The run report, file-access trace, picker frame, and race frame SHA-256 values
are `92a7c7a1ad8345122b1bdd15fc1a0ce44a9d49e97180c786590682af5eb9f2ff`,
`41c1a830b5adf93ca0f644f4de2026ba5dd3bce08f00ada302248a6b680252ee`,
`438f8cc4060d467faa3702bce6243409af3c0dda66356b9be2f8fc90220bcc63`, and
`d48a0e4f39e121e469df3840e3ba6e073d97d297e1c5b159c7fb339dbb55f4b1`.

## Multi / row 5 active-race appearance

Run `20261103T015502Z-1244920` used the generalized `--select-row 5` path.
Three right-arrow clicks from the default Straßenkreuzer row led to a
`picker-93s.png` frame visibly labeled `Multi`; the live selected row is 5.
The probe shifted its race schedule by three seconds and the active-clock gate
passed at 109, 112, 115, and 118 seconds with changed-pixel counts
`[334,143,98]`.

The live mode-1 renderer has 316 faces and five material buffers uniquely
matching DAT 352 variant 8. Its 135 source vertices match the DAT sequence
exactly under identity transform plus `[0,144,0]`; the 64 generated wheel
vertices are within one coordinate unit, with all group markers matching. The
32-row visibility table contains 114 nonempty runs, flags 0/1, mask `0x6`, and
zero suppressed runs.

The 154×32 RGB565 surface resolves to `[291,205,368,237]`. Of 1,432 fully
covered screenshot pixels, 1,110 match exactly; all are within one channel
level (mean absolute error 0.106, max 1). The screenshot and memory samples
are near-time, not frame-locked. This verifies the three-click selection
timing as well as another model's race material and pixel path. The remaining
rows and variants, original-image comparisons, picker projection, and
per-face corner/UV attribution remain open; the 104-resource viewer pipeline
remains unchanged.

The run report, file-access trace, picker frame, and race frame SHA-256 values
are `d4b39f451187af7b9e687fc6ec2061bddae8a331e09d55b2e17c69207490c820`,
`81855a6d199834def552e720678d709ff27b9ef059bd6063d56bf09d2f959d4b`,
`aa59c7db06d419ef32c8f60cbd464eb26a00778f521e752ad61c4e189770a5bd`, and
`ed69fcafd609858bec369f53143022746065148e23b996efe36cc778b674655b`.

## Meloreas and Hengst / rows 6–7 active-race appearance

The generalized `--select-row` path also reached Meloreas and Hengst. Their
picker captures visibly show the expected labels, and the live selected-row
values are 6 and 7. Both initial-course runs passed the active HUD-clock gate.
Meloreas changed `[298,240,235]` pixels across captures at seconds 112, 115,
118, and 121; Hengst changed `[271,143,298]` at seconds 115, 118, 121, and 124.

Meloreas / row 6 uses DAT 326 variant 8, with all eight live material buffers
matching. Its 194 source vertices have an identity-plus-translation match at
`[0,235,172]`; 64 generated wheel vertices are within one unit and all wheel
group markers match. The mode-1 visibility table has 32 rows and 117 nonempty
runs, flags 0/1, mask `0x6`, and no suppressed runs. The 162×32 RGB565 surface
resolves to `[291,206,372,238]`; 1,231 of 1,549 fully covered pixels match
exactly, all are within one channel level (mean error 0.088, max 1).

Hengst / row 7 uses DAT 339 variant 8, with all five live material buffers
matching. Its 156 source vertices have an identity-plus-translation match at
`[0,268,0]`; the 64 generated wheel vertices are within one unit and all wheel
group markers match. The visibility table has 32 rows and 121 nonempty runs,
flags 0/1, mask `0x6`, and no suppressed runs. Its 162×32 RGB565 surface
resolves to `[292,208,373,240]`; 1,248 of 1,485 fully covered pixels match
exactly, all within one channel level (mean error 0.069, max 1).

These are near-time memory/screenshot comparisons, not frame-locked captures.
The transform matrix across all eight rows is Micro `[0,190,0]`, Kleinwagen
`[0,208,0]`, Straßenkreuzer `[0,138,0]`, Kleinlaster `[0,187,0]`,
Transporter `[0,240,0]`, Multi `[0,144,0]`, Meloreas `[0,235,172]`, and Hengst
`[0,268,0]`. A previous stage-matrix draft incorrectly recorded Multi's
translation as zero; its raw report records `[0,144,0]`.

On the hash-pinned executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, Ghidra
Evidence `ev_1239811d938c85a0d3ca10e3fbbd32d864e02255a2a4fd4bc88175c13df6b4e5`
and assembly Evidence `ev_18e91e64197993af327f4e5132a891eed9de6414d1feaea0a7a69f43037f612c`
show `FUN_004176d0` (RVA `0x176d0`) scanning 28-byte vertex records and
subtracting model-derived offsets from coordinate words 1 and 2. Static
`FUN_00417690` evidence `ev_5e8c4db014612cecfe35d44fe6644245a58d99117ceefd22330d74bfd0b4b24e`
dispatches that adjustment when its mode field is 1. The eight live
identity-plus-translation matches agree with those operations, but these race
samples do not trace a per-run call into either function.

The complete eight-row mode-1 measurements are in the
[stage matrix](MCR-06-STAGE-MATRIX.md#active-race-mode-1-comparison-across-all-eight-vehicle-rows).
The Meloreas report, trace, picker frame, and race frame hashes are
`7ccab4f68f48f1dfa56df8eb8e7e70f77076e32a4fb0d6d9e344d85711216cb4`,
`b4687240fdd7d59b6b106a07a868f6cf2cf644836f82017c8e022babb8926d30`,
`05f08a2d5fac0b9d286fa9f77e06a0683adf6bfcc20d8249cc3a917eb257edf7`, and
`a08c19f03aa80b79aec83455c11573264430cfa0431401d080e8c626e05f4cd0`. The
Hengst report, trace, picker frame, and race frame hashes are
`b22f638b7a82b84929d21b392949718c511e3e13419542a04f9ffc4a594d6f29`,
`5cd4e803111442283b6ac02ce34a1f2b3f36a846ca8c2636f3f83289892fa4b9`,
`3284e1f68e5569f9e7705e32113527ab1bab36e4d97c48ff32548bd728e57fe9`, and
`d295ecf25e22cd55ef450429913dd68a9fb246372b1eaa38d8d13d11d32687d2`.

## 2026-11-03 follow-up: mode-2 picker target across rows 5–7

The schema-v12 picker probe captured Multi, Meloreas, and Hengst after five,
six, and seven right-arrow steps from default row 0. The screenshots visibly
show the localized labels, and near-time process samples report live rows
5–7. The mode-2 source and locked RGB565 target were each stable on immediate
repeat; the target reads were within 8.515, −8.046, and −3.921 ms of the
respective screenshot file mtimes.

| Row / label | Angle | Mode-2 surface → output | Locked target origin | Best target placement | Exact RGB888 / compared | Mean error; max |
| --- | ---: | --- | --- | --- | ---: | --- |
| 5 / Multi | 222° | 104×98 → 52×49 | `[59,11]` | `[465,259,517,308]` | 283 / 2,548 (11.11%) | 54.84; 255 |
| 6 / Meloreas | 150° | 248×86 → 124×43 | `[21,18]` | `[422,267,546,310]` | 1,606 / 5,332 (30.12%) | 34.35; 255 |
| 7 / Hengst | 60° | 156×86 → 78×43 | `[46,20]` | `[449,268,527,311]` | 870 / 3,354 (25.94%) | 31.40; 255 |

The origin-aware target search examined 13,858, 8,536, and 12,584 placements
inside the observed vehicle panel for rows 5, 6, and 7. It locates the output
over each visible car, but the exact-pixel rates and maximum errors do not
establish appearance parity. Together with the earlier rows 0–4, all eight
picker model rows now have a live mode-2 intermediate and destination-buffer
sample. The 104-resource pipeline remains 104/104 required stages passing;
all reference-image rows remain `NOT_COMPARED`, and course visibility remains
`NOT_APPLIED`.

The report SHA-256 is
`85af42023cf28ce2ed11ba4716ec283f3a1783d1f2cc10d30e14e6983deab79c`; the
file-access trace SHA-256 is
`17a25a2a024034805905eeff6babc26f68010130d9579dbd1ee5cf29b49761f5`. The
picker screenshots for Multi, Meloreas, and Hengst have SHA-256 values
`1dee2657db461524dc5593a1757c39fda5c2d61bef72f4d130428386aaa5d839`,
`3e6da63e7f4598b83643c1f2c5764265f1c6c0ceb9f54e0e3a930163d0d69f18`, and
`ba8e3b6d7cf5a7742c5c325a3fdf131b64758361110beaa019c656d4385e0b03`.

## 2026-11-03 follow-up: score picker coverage at shared placements

The schema-v13 coverage search allowed the whole target and the source-covered
subset to choose different screen placements. Their ratios were not directly
comparable. The schema-v14 report retains both independent searches and adds a
third score for covered pixels at the same top candidate placements chosen by
the whole-target search. This separates a location mismatch from a covered
pixel mismatch without discarding the underlay-inclusive result.

Isolated run `20261103T022415Z-1251341` passed the private-Xvfb isolation
smoke, used the read-only pinned ISO, and verified the mounted executable and
DAT hashes after the bounded run. The three screenshots visibly read Multi,
Meloreas, and Hengst; their sampled selected rows are 5, 6, and 7. The source
and destination buffers were stable on immediate repeat. The nearest angle
samples were within 0.75 ms of screenshot file mtimes; the source-surface
samples were within 9.73 ms. File mtimes are not presentation timestamps.

| Row / label | Angle | Source → output | Target origin | Whole-target best placement | Whole-target exact | Covered at same placement | Independently aligned covered exact |
| --- | ---: | --- | --- | --- | ---: | ---: | ---: |
| 5 / Multi | 216° | 122×102 → 61×51 | `[55,10]` | `[412,279,473,330]` | 708 / 3,111 (22.76%) | 1 / 2,301 (0.04%) | 98 / 2,301 (4.26%) at `[452,257,513,308]` |
| 6 / Meloreas | 136° | 232×80 → 116×40 | `[25,19]` | `[429,268,545,308]` | 1,188 / 4,640 (25.60%) | 261 / 3,382 (7.72%) | 267 / 3,382 (7.89%) at `[428,269,544,309]` |
| 7 / Hengst | 56° | 140×86 → 70×43 | `[50,20]` | `[454,268,524,311]` | 767 / 3,010 (25.48%) | 330 / 2,252 (14.65%) | 344 / 2,252 (15.28%) at `[455,267,525,310]` |

The v14 searches find materially different locations for Multi: the full-target
winner is 40 pixels from the independently aligned covered-pixel winner. That
run did not record the X11 capture interval, so the placement gap does not
establish that underlay pulled the vehicle match away. The matched-request
Multi capture documented below places the covered-pixel winner one pixel from
the full-target winner, making capture-to-surface timing a plausible v14
confounder, though the changed angle/cycle prevents causal attribution. For
Meloreas and Hengst, the v14 placements are adjacent but their covered-pixel
exact rates remain low. The source-only search is a panel search, not a
verified native screen origin; exact original-image parity, picker screen
transform, and face/corner/UV pixel attribution remain open.

The v14 report SHA-256 is
`e80f175a42a7aedb57dc2b6d80fd2c2207588afcae77212c77d1747fde3926de`; the
buffer-free file-access trace SHA-256 is
`9a4e634a094232f49e6fa50b50b17c12bb6930221f92550aa572eb935481f836`. The
Multi, Meloreas, and Hengst screenshots have SHA-256 values
`0a8b39ed8af9987aec096c3db3361c740d5054a807711cac8f195aee4b26336d`,
`05aeece68839273585677cca23d68dadcb512eb55a9a8e7ff5e66f9c13cff811`, and
`0746ab0c4ab48d85fa69173e3170274723658ffd33a17b41df27f6756cae1fa1`.
All outputs remain in ignored `analysis/raw/`.

## 2026-11-03 follow-up: tie picker pixels to the X11 request interval

Isolated run `20261103T024824Z-1258508` sampled a four-frame PPM burst while
the picker displayed Micro / row 0. Each X11 request took 187.580–240.869 ms;
the surface sampler retained stable source and destination snapshots every
23.386 ms median. For the first screenshot, the selected sample was 20.200 ms
after the request began, at angle 112°. Its DirectDraw target buffer matches
the visible car at `[455,263,537,306]` with 2,617 / 3,526 exact full-target
pixels (74.22%), all within one channel level (mean absolute error 0.124,
maximum 1). Source-covered pixels at that same placement match 1,480 / 2,349
(63.01%).

The same-location score falls to 1,572 / 3,526 (44.58%) for the request-
midpoint sample and 512 / 2,349 (21.74%) for covered pixels. That midpoint and
end samples have identical buffer hashes. The image capture therefore aligns
better with the near-start surface sample than with the later in-request
sample. This is useful temporal evidence, but the X11 request is not a native
presentation event: the four requests cover several 50 Hz polling intervals,
and the file mtime trails the first request sample by 167 ms in frame 0.

The report records start/midpoint/end angle and buffer hashes for each frame.
Frames 1–3 show angle increments within the 188–241 ms request windows; frame
0 also changes source and destination hashes while the reported angle stays
at 112°. This demonstrates that angle alone does not identify a render
buffer. The precise additional state change remains unknown. The row and
vehicle remain directly identified only as Micro / row 0 for this capture.

Schema-v16 report SHA-256 is
`7123064f5a49c0407cd5ea27f24bfb6b468f3068208de770750a5d033094ad21`; its
buffer-free file-access trace SHA-256 is
`58684d6de5196a9709b4276518c963cd3795a5cd93527df4709579040567961a`. The
four screenshots and image hashes are recorded in the
[stage matrix](MCR-06-STAGE-MATRIX.md#schema-v16-picker-capture-interval-calibration).
All run artifacts remain ignored under `analysis/raw/`.

## 2026-11-03 follow-up: request-interval cross-check on Meloreas

The Micro capture interval result was checked on a different selected model in
isolated run `20261103T025323Z-1259988`. The picker visibly shows Meloreas and
the live selected row is 6. At row 6 angle 122°, the first stable sample
inside the 55.701 ms X11 request starts 7.917 ms after the request begins.
The locked DirectDraw destination at its origin `[22,20]` projects to
`[434,268,557,309]`. It matches 4,144 / 5,043 full-target pixels exactly
(82.17%, mean channel error 0.080, max 1); 2,534 / 3,372 fully covered pixels
are exact (75.15%, mean 0.111, max 1).

At the same screen top-left, the request-end sample at 124° matches 2,087 /
4,920 full-target pixels (42.42%) and 739 / 3,404 covered pixels (21.71%).
The end buffer is shorter by one projected row, and its score uses that
changed extent without moving the top-left. The midpoint and start sample
hashes are identical, so only the changed end buffer needed a second pixel
comparison. The screenshot is consequently a much closer explanation from
the near-start surface sample in this second vehicle too.

This adds a second representative row and confirms the selected label/row
association for this capture. The request took 56 ms here, compared with
188–241 ms for the earlier Micro burst; capture duration and screenshot mtime
must still be measured per request. Neither measurement supplies a true
DirectDraw presentation timestamp, and neither covers every row, variant, or
original-game view. The report and four screenshot hashes are in the
[stage matrix](MCR-06-STAGE-MATRIX.md#meloreas-cross-check). The report
SHA-256 is
`409097ce4597d4c79cc1dbb9b311bfff9134841c9d5f9d21e48ded988e16d3f1`; the
buffer-free trace SHA-256 is
`217b85aa980123bc4a3bf9d8aed10f8063396a4b0c3758a488e189cba87a907d`.

## 2026-11-03 follow-up: matched-request placement on Multi

The earlier v14 Multi report had a 40-pixel difference between its whole-
target winner and independently aligned covered-pixel winner. A four-frame
isolated burst in run `20261103T025801Z-1260974` captures each X11 request
interval against the stable DirectDraw sample ring. The screenshot visibly
shows Multi; runtime memory reports selected row 5 in all four captures.

In frame 0, the first stable source/destination sample inside the capture
request occurs 0.073 ms after request start at 188°. The locked 206×96 RGB565
surface and origin `[36,12]` project to 103×48 pixels. At full-target
placement `[482,285,585,333]`, 2,863 / 2,906 fully covered pixels match
exactly (98.52%); mean error is 1.032 and maximum 223. Independent covered
alignment selects `[483,286,586,334]` and matches 2,889 / 2,906 (99.42%). The
full-target and vehicle-covered positions are now adjacent for this
frame-locked capture. Whole-target RGB888 comparison is 4,183 / 4,944 exact
(84.61%); its higher mean/error includes the surrounding underlay.

The request-midpoint and end surfaces differ from the request-start surface
even though all three angle reads remain 188°. At the same top-left, those
later samples match 1,176 full-target pixels (23.76%) and none of the covered
pixels. This shows why the earlier file-mtime sample could give a misleading
vehicle placement, and why sampled angle alone cannot synchronize a draw.
The v14 40-pixel discrepancy is consistent with frame mismatch, but the
different run and angle do not prove that as the sole cause. The remaining 43
covered-pixel mismatches and the full-target underlay differences remain
unresolved. Report SHA-256 is
`1a6be681666280c581a3dae6611b27e632ae2e9e4dbf6ecbcd6467f213946edd`; trace
SHA-256 is
`889ec72b47010df3b04cc90c45e6d124c98de1366b4c7819eba03281bca68170`. The
four screenshots and hashes are listed in the
[stage matrix](MCR-06-STAGE-MATRIX.md#multi-matched-capture-cross-check).

## 2026-11-03 follow-up: gated forward input and runtime course-map resolution

The owner confirmed that physical Arrow Up accelerates forward under Wine.
Run `20261103T032458Z-1268057` tested a Win32 `SendInput` extended scan code
only after the isolated gate observed 74 green pixels, two dark frames, and
two changing HUD-clock samples (226 and 496 changed pixels). The log records
Up scan code `0x48`, the E0 extended flag, a 10-second hold, one key-down, one
key-up, no key-up error, and the focused `AsphaltDuell` foreground window.
The car ROI remained unchanged through runner second 121, then changed by
17,384/18,438/18,247 pixels at 124/127/133. Captures show the car progressing
across the bridge and through later track sections, with `LAP 1` at 124. Its
sampled wheel-spin field changed `0.0 → 5.767767 → 4.442408 → 0.147262`, and
the mode-1 output origin changed from `[291,205]` to `[291,199]` at the first
moving sample. Together these pixels and memory values verify forward motion
for this gated Wine input path; they do not imply that the earlier XTEST path
worked.

The next schema-12 memory probes close the DAT-to-native-map gap for the three
tested course choices. The pinned callsite is `FUN_00423c50` →
`FUN_0044c0c0` at VA `0x423d9d` (canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, Ghidra
Evidence `ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745`).
The `FUN_0044c6f0` loader evidence
`ev_17660f4a2f24134ff4f99a101763fff8d603519be75c2dff3e190db2381a448b` shows
the object fields for cells (`+0x27b0`), span pointers (`+0x27b4`), X/Y bounds
(`+0x27c4..+0x27d0`), row stride (`+0x27d4`), and row count (`+0x27d8`).

At runtime, the two live renderer fields `+0x29c/+0x2a0` identify the caller's
row-pointer and run-count arrays. Subtracting static call offsets `0x450` and
`0x754` from those independently yields the same caller base. The probe follows
caller `+0x414` to the map object and records the call's persistent output and
scratch pointers, the `0x180`-word scratch stride, and the decoded map bounds.
The frame-local projected rectangle and camera-offset values are not retained
by the post-screenshot sample, so those arguments remain open.

In all three runs the picker visibly labels the fixed vehicle selection as
Multi / row 5; no driving input was sent during map sampling. The initial
course passed a screenshot-based active-clock gate. The desert and two-arrow
race screenshots show nonzero HUD times (`00:09.65` and `00:04.57`). For each
course, the map object's dimensions, bounds, and complete cell bytes match one
decoded candidate payload exactly:

| Course selection | Run / capture | Exact map candidate | Bounds `[minX,maxX,minY,maxY]` | Grid size / SHA-256 | Row runs / flags / mask |
| --- | --- | --- | --- | --- | --- |
| Initial, zero arrows | `20261103T034450Z-1272501`, 118s | DAT 0 | `[116,257,47,75]` | 3,948 / `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2` | 114 / 0:50, 1:64 / `0x6` |
| Desert, one arrow | `20261103T034722Z-1273408`, 119s | DAT 1 | `[139,273,31,93]` | 8,308 / `362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1` | 82 / 0:40, 1:42 / `0x6` |
| Two-arrow course | `20261103T034208Z-1271649`, 121s | DAT 2 | `[112,263,52,88]` | 5,436 / `8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8` | 109 / 0:48, 1:61 / `0x6` |

Each trace fully reads its matching map resource (DAT 0: 3,088,384 bytes in
31 calls; DAT 1: 4,026,544 bytes in 41; DAT 2: 3,430,440 bytes in 35) and has
zero failed reads. The 32 sampled row records per course carry only flags 0
and 1, none of which overlaps mask `0x6`; no run is suppressed. The different
race clocks and projected positions make the 114/82/109 row totals
course-correlated observations, not a causal comparison. Those map-only runs
did not record the runtime selector-pair fields. The native map contents are now
identified, but the 104-resource viewer has not applied those masks: all
per-resource visibility states remain `NOT_APPLIED`, and original-image rows
remain `NOT_COMPARED`.

## 2026-11-03: row-2 race selection and motion on the same DAT 2 map

Run `20261103T040213Z-1276330` starts with the picker visibly labeling the
default selection `Straßenkreuzer` (row 2). The mode-1 race renderer's seven
live material buffers uniquely match DAT 261 / variant 8. Its 134 source
vertices map to the first 134 of 198 live vertices by identity plus
`[0,138,0]`, with zero fit residual; the 64-vertex suffix matches the
generated wheel profile within one unit. This confirms the selected row's
active race model and materials beyond the earlier file-read association.

After the start lamps cleared and the HUD clock changed twice, the isolated
Win32 helper delivered Arrow Up scan code `0x48/E0`. A 110×80 RGB crop at
`[225,145,335,225]` remains unchanged through runner second 118, then changes
by 7,344, 8,642, and 8,615 pixels over 118→121, 121→124, and 124→130. Wheel
spin becomes nonzero and the screenshots show the selected vehicle leaving
the start area and advancing around the track. In those same seven samples,
the live visibility map remains an exact DAT 2 cell-grid match (5,436 bytes;
SHA-256
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`), while
row runs change from 121 to 46 and then 36. This links the second selected
vehicle's moving renderer and row output to a stable course map; no flag in
these rows overlaps mask `0x6`.

The mode-1 surface and screenshot were sampled after each screenshot
stabilized, not in a frame-locked ring. Their pixel comparison is therefore
not used as a fidelity result. The report SHA-256 is
`70e518f93b373c7c23cd3a47b21bf301606823cbd4608dea123a47e7fe19d8b5` and the
buffer-free access-trace SHA-256 is
`ac77e1349fd924d5792141bc14cd04c8fcecfa2b01069198742a10a8f5fe51e7`. The
screenshots and contact sheet remain ignored under `analysis/raw/`.

The report and trace hashes, per-run screenshots, and reproduction commands
are in the [focused stage-matrix section](MCR-06-STAGE-MATRIX.md#2026-11-03-follow-up-gated-scan-code-motion-and-exact-course-map-identity).
All runtime reports and captures remain under ignored `analysis/raw/`.

## 2026-11-03: sampled root fields and visibility suppression during row-2 motion

The follow-up run `20261103T042902Z-1282621` adds the in-process-lineage
`--trace-resource-selectors` sampler. Its root candidate is validated by
vtable `0x45ccac`, child vtable `0x45c1c4`, and model-selector table
`[8,1,2,3,4,5,6,7]`. Of 2,600 readable 100 Hz samples, all report
`+0x3054/+0x3058 = (0,0)` and state `+0x3034 = 0`, while the child row changes
from 0 through 1 to 2. The sampled fields are therefore not the vehicle-row
selector. This does not establish the still-unknown DAT-map selector.

The run also samples a genuine mask-overlap frame while the car moves. At
second 124 the live DAT 2 map remains byte-exact, the renderer mask is `0x6`,
and 16 of 55 row runs carry flag `4` and are suppressed. At second 130, 36
flag-`0` rows remain and none is suppressed. The race-start gate again passed
before the Win32 Up hold; the `110×80` car-region crop changes by 7,496 and
8,150 pixels over 121→124 and 124→130. The reviewed contact sheet shows the
vehicle progress from the start area along the course. The surface-to-screen
comparison remains non-frame-locked and is not used as a visual-fidelity
score.

The repeated map-builder observation reconstructs the `0x423d9d`
`FUN_00423c50 → FUN_0044c0c0` caller base from both live output arrays and
matches the resulting cell grid to DAT 2. Persistent arguments and the map
object are observed; the frame-local projected rectangle and camera offsets
remain unavailable. The selector trace, hashes, and full measurements are in
the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-root-field-trace-live-dat-2-suppression-and-gated-motion).
The 104-resource pipeline was not changed or rerun; its viewer-visibility and
original-image comparison stages remain `NOT_APPLIED` and `NOT_COMPARED`.

## 2026-11-03: reject a row-run caller-base map-selector candidate

The probe now reads the pair at `+0x3054/+0x3058` from the caller base
reconstructed from the live row-pointer and run-count arrays, and evaluates
the candidate with the `FUN_0044ed60` lookup formula. It labels that read as a
candidate: static evidence has not established that this caller base is the
lookup function's `this` object. The pinned EXE hash and instruction evidence
are recorded in the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-cross-course-control-rejects-the-row-run-caller-pair).

Two isolated row-2 captures held the vehicle selection constant. The initial
course produced pair `(0,0)`, table value 0, and an exact DAT 0 live grid. The
desert control produced the same pair and table value, while the complete live
grid matched DAT 1. The candidate therefore does not select the active map.
The prior root-object pair also remained `(0,0)` across DAT 0/1/2 and is not a
vehicle-row field. The actual DAT-map selector remains unresolved. The exact
grid hashes, buffer-free file traces, report hashes, and reproduction commands
are in the [focused stage-matrix section](MCR-06-STAGE-MATRIX.md#2026-11-03-cross-course-control-rejects-the-row-run-caller-pair).

This is a useful negative result: another sample of the same caller pair is
unlikely to help. The next selector experiment should observe the resource ID
at the loader boundary or follow the actual DAT-backed buffer into
`FUN_0044c6f0`, while retaining the already verified DAT 0/1/2 grid matches.
The 104-resource viewer and its `NOT_APPLIED` visibility state remain
unchanged.

## 2026-11-03: triangulate the live map object and projected helper inputs

The pinned `FUN_004215c0` assembly passes its owner plus `0x843c` to
`FUN_00423c50` at VA `0x421880`; its pseudocode passes that same owner plus
`0x44c0` to `FUN_0044bd80`. `FUN_00423c50` then loads the map-helper `this`
pointer from its `+0x414` field and calls `FUN_0044c0c0` at VA `0x423d9d`.
These facts are tied to the canonical EXE SHA-256 and Evidence IDs recorded in
the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-triangulate-the-visibility-map-owner-and-call-inputs).

In four isolated samples spanning DAT 0 and DAT 1 and selected rows 2 and 3,
the caller base recovered independently from both output arrays was
`0x1ff598`, and the live map pointer read from `this + 0x414` was `0x1fb61c`.
Both offset derivations produce the same owner address (`0x1f715c`). This
runtime/static match establishes the parent-to-map pointer lineage for these
samples. The field guesses at that owner are still rejected: they stayed
`(0,0)` / candidate DAT 0 while the DAT-1 cell bytes matched exactly.

The row-3 memory sample records map, run-record, row-pointer, scratch, and
run-count pointers for the helper; the static call establishes the `0x180`
word stride and the stack argument order. The other two inputs are a local
projected rectangle written by `FUN_004138d0` and projected object X/Y offsets
after half-viewport subtraction in `FUN_004215c0`. The memory probe samples
post-render fields, not the call-entry stack; those rectangle and X/Y values
remain unknown. The race-helper probe now reports the independently derived
owner lineage and no longer samples the rejected selector-field offsets.

This advances the unresolved question from “which object owns the sampled map
pointer?” to “what exact projected rectangle and centered X/Y values enter the
map helper, and which resource ID initialized this confirmed map subobject?”
The next run should observe `0x423d9d` at call entry inside the normal
headless-isolated Wine boundary. The 104-resource viewer was not changed or
rerun; visibility remains `NOT_APPLIED`, original-image comparisons remain
`NOT_COMPARED`, and no driving input was sent in these pointer/projection
captures.

## 2026-11-03 update: active-race helper call-entry capture

An isolated, race-gated WineDbg/GDB breakpoint at VA `0x44c0c0` captured the
map object and all eight stack arguments for selected picker row 2. The picker
image visually confirms Straßenkreuzer; its loaded model is DAT 261, variant
8. At entry, `ECX=0x1fb61c`; output pointers are run records `0x1f8b9fc`, row
table `0x1ff9e8`, scratch buffer `0x1f939fc`, and count table `0x1ffcec`. The
stride argument is `0x180` (384 words / 768 bytes). The local signed rectangle
is `[286,214,374,242]`; the transformed X/Y inputs are `0x1677` and `0x8d5`.
Their units remain unresolved. Both output-table formulas derive caller base
`0x1ff598`, independently matching the earlier pointer-lineage samples.

The same run's post-render visibility grid matches DAT 1 exactly, with bounds
`[139,273,31,93]` and 134×62 cells. Thus the row-2 vehicle, desert map, and
helper call are now directly linked in one runtime sample. The map-selector
field remains unknown, the breakpoint rectangle has not yet been frame-locked
to the visible car pixels, and the viewer still does not apply visibility.
Exact hashes and the race-start gate are recorded in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-capture-active-race-map-helper-arguments).

## 2026-11-03 update: same-frame rectangle measurement

The follow-up captured the private Xvfb root while stopped at the map-helper
entry breakpoint. Its PPM hash exactly matches the scheduled 130-second frame.
For the row-2 desert car, the signed helper rectangle is `[286,214,374,242]`.
A documented bright-yellow mask in the local car crop selects 511 pixels; 398
(77.89%) are inside the rectangle. The main two body-color components are
inside, while the 85-pixel roof component is almost entirely outside (5 pixels
inside). Thus this rectangle is not the whole visible yellow-car bounds for
this frame. This is a color-mask measurement, not a full silhouette or a
semantic interpretation of the helper's rectangle. The machine-readable
measurements and hashes are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-map-helper-rectangle-with-its-paused-frame).

## 2026-11-03 update: row-3 projection inputs

The same gated breakpoint on desert row 3 confirms the picker label
“Kleinlaster, für den Offroad-Fan.”, model DAT 300 variant 8, and the same live
DAT 1 grid as row 2. Its helper rectangle is `[292,216,372,240]`, versus
`[286,214,374,242]` for row 2. The rectangle's center shifts only two screen
coordinates right while its extent drops from 88×28 to 80×24. The projected
X/Y words change from `0x1677/0x8d5` to `0x1679/0x8d4`. Both same-frame color
masks leave most of the roof cluster outside the rectangle, so the rectangle
is not a full visible-car box in either capture. This establishes row-dependent
helper input, not its semantic. The exact cross-row measurements are in the
[stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-cross-row-map-helper-projection-on-desert-dat-1).

## 2026-11-03 update: course resource field and repeated forward motion

The loader entry at `FUN_0044c6f0` directly observed `owner+0x414b0 = 1` for
the desert selection, with loader `this=0x1fb61c` and payload pointer
`0x21ebbd8`. The later map sample used that same object and matched DAT 1's
8,308-byte grid exactly. A read-only extension then sampled this field for the
initial and two-arrow courses: values 0 and 2 match DAT 0 and DAT 2's complete
live grids. Together the three observations identify the tested
`owner+0x414b0` field as the active course-map resource ID. The separate
`+0x3054/+0x3058` pair remains unresolved and does not select these maps. The
loader run's later frame was covered by a Wine Debugger/Program Error modal;
its loader entry and memory correlation are retained, while that frame is
excluded from visual claims. See the [stage-matrix selector
record](MCR-06-STAGE-MATRIX.md#2026-11-03-loader-resource-id-matches-all-three-live-course-grids).

A matched no-input control and a repeated gated scan-code run give a cleaner
forward-motion check for row 2 / DAT 261 variant 8. The race-start gate now
uses a pre-countdown HUD-clock frame: after green lamps clear, it requires the
clock to differ from that frame and then change again during active play. In
the controlled run, Wine reported an `AsphaltDuell` foreground window and
successful Up scan-code `0x48/E0` key-down and key-up. The no-input and input
screenshots differ by only 91 and 110 pixels at seconds 118 and 121, with no
changes in the car neighborhood. At 124 and 130, their 640×480 viewports
differ by 282,511 and 288,497 pixels; the screenshots show `LAP 1` on the
bridge and then the car farther along the shoulder. The live wheel-spin sample
also advances from `0.0` to `1.472621` and `2.72435`; steering remains `0.0`.
This directly confirms the automated Win32 path moves the car after the race
has started. The sample timing is close but not frame-locked, and none of these
scores measures viewer parity. Per-run hashes and the reproducible pixel
comparison are in the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-repeat-gated-scan-code-motion-against-a-same-second-control).

The 104-resource viewer pipeline remains unchanged and was not rerun. Course
visibility remains `NOT_APPLIED`, original-image parity remains
`NOT_COMPARED`, and PR #8 remains Draft. The next cross-check can hold one
course fixed while changing the picker row, then confirm the resource ID stays
course-bound while the model and projected vehicle rectangle change.

That cross-row check completed in run `20261103T071243Z-1345313`. The
90-second picker capture visibly identifies Kleinlaster / row 3; the active
116-second race sample reads model DAT 300 variant 8, 210 vertices, and 347
faces. On the same desert selection, `owner+0x414b0` remains 1 and the 8,308
live map bytes still match DAT 1 exactly. The row-run table has 96 valid runs
with flags 0/1 and no mask suppression. This is a second vehicle row on the
same course, confirming that the observed owner field tracks the map while
vehicle geometry and the row output change. The schema-v16 report SHA-256 is
`aea58e46cdbf9ca44d73f028ad34407eabc37deb5ab644928b8f1eb71e372988`; the
picker and race PPM hashes are `60bf76f7e01d65868251d9dfe585cf1f7be469e714ebfb59be9a5663653234c9`
and `2a54e9634c74bab0a0b4e96f99d3ea5d3c0ef9db204d4c700be96b386c741a68`.
The next geometry comparison should use a healthy, frame-matched race capture
to track the helper rectangle and projected X/Y while the selected vehicle
moves; the earlier GDB loader modal remains excluded from visual evidence.

## 2026-11-03 update: row-0 appearance and movement under gated input

An isolated row-0 race visually confirms **Micro** in the picker and uses
renderer `0x20bbeac` with 132 vertices and 184 faces. Its live body geometry
matches DAT 274 after the sampled row translation; the generated 64-vertex
wheel suffix matches the source wheel profile within one coordinate unit.
Every one of the eight live material buffers matches variant 8. The same
sample reports renderer mode 1 and an affine fit of the live Q16.16 body
vertices to the DAT 274 source coordinates. This is direct runtime model,
material, and projected-vertex evidence; the frame-local transform units,
screen origin/clipping relationship, and pixel parity remain open.

The run waits for the green-lamp to dark-frame sequence and two advancing
active-clock samples before sending a 10-second Win32 `SendInput` Up event
(`0x48/E0`). The wheel spin sample stays at zero through second 118, then reads
`4.761476`, `5.154175`, and `5.325981` at seconds 121, 124, and 130 while
steering remains zero. A same-second no-input control shows no changed pixels
in the 100×60 car neighborhood through second 121. At second 124 the input
screen differs by 5,673/6,000 pixels in that region, and at second 130 the
input image shows `LAP 1` and the car on a later track section while the
control remains at the bridge start on `LAP 0`. This confirms the gated input
produces movement for a second selected vehicle row, with the runtime angle
observation tied to the resulting behavior.

During the same movement timeline the visibility mask remains `0x6`, while
the sampled row-run table changes from 45 flag-0/1 runs with no suppressed
runs, to 112 runs including 50 flag-4 entries at second 121, then to 30
flag-0 runs at seconds 124 and 130. The samples follow scheduled screenshots,
not the exact helper call frame; the meaning of that transient flag-4 overlap
is unresolved and should be checked with repeated frame-locked samples.

The RGB565 surface comparison was within one channel level for all 1,121
compared pixels before motion, but only 65/1,115 pixels at second 124. Because
the memory sample is not locked to the screenshot, the latter score is not a
parity result. No viewer rendering code changed, and no original-vs-viewer
image score was produced. The input run, direct no-input manifest, screenshots,
and comparison hashes are recorded in the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-row-0-gated-acceleration-with-a-same-second-no-input-control).

## 2026-11-03 update: moving helper-entry rectangle for Micro

A second gated row-0 run captures `FUN_0044c0c0` while the DAT 274 / variant-8
Micro is moving on course-map DAT 2. At the paused call entry, `ECX=0x1fb61c`,
the scratch stride is 384 words, and the projected rectangle is
`[303,219,359,237]`; raw X/Y are `0x16d5/0x5a6`. The paused frame visibly shows
the car on `LAP 1`. The same-frame yellow threshold finds 84 of 211 pixels
inside the rectangle, while the 58-pixel roof component lies outside. Since
the native endpoint convention, X/Y units, and complete silhouette are not
known, this does not establish that the rectangle bounds the car or justify a
viewer projection change.

The live course field is 2 and the full sampled grid matches DAT 2; seven
scheduled post-render samples retain the same map-object pointer as call-entry
`ECX`. Call-local geometry is now kept separate from those scheduled samples
in the machine-readable report. The pause-frame, threshold-comparison, WineDbg,
and corrected report hashes are recorded in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-moving-frame-fun_0044c0c0-entry-for-micro). The
104-resource pipeline and viewer were not changed or rerun; race visibility is
still `NOT_APPLIED`, and original-image parity remains `NOT_COMPARED`.

## 2026-11-03 update: repeated projection sample at runner second 124

A second isolated run keeps the same selected Micro, DAT 2 course, and gated
Up schedule, then delays the active-clock debugger gate from runner second 120
to 124. The helper rectangle remains `[303,219,359,237]`; raw X changes only
from `0x16d5` to `0x16d7`, while raw Y stays `0x5a6`. The later paused frame
shows a substantially changed scene (280,957 changed viewport pixels), but
the yellow threshold is still noisy around the car: 96 of 210 pixels fall
inside the rectangle, with the largest color component outside. This is
evidence that the helper inputs update during the moving run; it does not
establish rectangle semantics or provide a pixel match for the viewer.

The runtime log, paused frame, report, and two-frame comparison are indexed in
the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-repeat-the-moving-helper-entry-at-runner-second-124). The
comparison script now reproduces threshold overlap from the paused root and
can compare two paused captures. No vehicle rendering or 104-resource
pipeline code changed; course visibility remains `NOT_APPLIED`, and
original-image parity remains `NOT_COMPARED`.

## 2026-11-03 update: DirectDraw Lock target and post-Flip boundary

Run `20261103T094746Z-1410795` keeps the visually confirmed Micro / row 0 / DAT
274 variant 8 on DAT 2, and sends Win32 Up scan code `0x48/E0` only after the
green-lamp, dark-frame, and advancing-HUD race-start gate. At the moving
`FUN_0044c0c0` entry, the live rectangle is `[302,225,358,235]` and raw X/Y are
`0x138d/0x63c` (units unresolved). The first map output rows directly contain
`(275,371,0)` and `(275,318,0),(318,320,4),(320,371,0)`; code `4` is not
assigned a meaning.

The static-to-runtime chain is now stronger than the earlier target-field
hypothesis. Pinned `FUN_004413a0` evidence
`ev_1785941200998ff58f507cdf1c11533c40206099c93472be3072cd1157764dbd` calls
the DirectDraw surface vtable at `+0x64` (Lock) and returns the pixel pointer
and half-pitch through output arguments. At `FUN_004215c0` callsite
`0x421880`, the runtime Lock outputs (`0x2d20020`, `640`) equal the values
passed into `FUN_00423c50` and stored at the vehicle renderer's
`+0x104/+0x108` fields. `FUN_00417050` reads those fields as its word target
base and pitch. Therefore the `+0x104` target is directly bound to this run's
DirectDraw-locked pixel memory.

After the helper and `FUN_00413a10`, 235/560 sampled RGB565 words differ
(41.964%, bounds `[302,226,356,234]`). The independent `+0x14c` renderer
surface stays identical. The subsequent `FUN_00441650` wrapper calls the
DirectDraw Flip vtable slot `+0x2c` and returns success at `0x421913`. At that
pause, the Flip object (`0x12e0f24`), Lock object (`0x13bfb7c`), and other
surface (`0x13bfec4`) are distinct COM pointers, with the current-unlock slot
cleared. The captured Xvfb root frame is byte-identical before and after Flip:
0/307,200 viewport pixels and 0/560 helper-region pixels change. This does
not prove the lock target is presented; the surface attachment/Blt path remains
unresolved.

The stage matrix records the pinned EXE and DAT hashes, Ghidra evidence IDs,
callsite RVAs, control gate, output triples, capture/comparison hashes, and
reproduction command. Raw captures remain ignored under `analysis/raw/`. The
104-resource pipeline was not changed or rerun; `NOT_APPLIED` course visibility
and `NOT_COMPARED` original-image parity remain as recorded. PR #8 is still
Draft. A subsequent capture below tests the two pinned Blt callsites; neither
executes between helper entry and Flip return, so that same interval should
not be reprobed without another call-graph lead.

## 2026-11-03 update: gated Up input against a no-input race capture

The second-90 picker image in isolated run `20261103T095847Z-1413386`
visually confirms `Micro` / row 0. Its live texture samples match variant 8,
whose row-0 DAT resource is 274. The game then enters the two-arrow course
(DAT 2). The start gate observed 74 green-lamp pixels, two consecutive dark
frames, and advancing HUD time before `SendInput` sent Up (`0x48/E0`) for ten
seconds; both key-down and key-up succeeded.

The gate was scheduled for runner second 106 but spent 11.23 seconds confirming
that the race had started. At second 118, the input and no-input car-neighborhood
captures therefore differ by 0/6,000 pixels: this sample lands about one
second after Up begins. At second 130, after the complete hold and release, the
input screenshot shows `LAP 1` and the car beyond the start section. A no-input
run with the same row and course remains at `LAP 0` on the start section at
second 130, while its displayed race clock is later. The same-runner-second
comparison reports 5,747/6,000 changed car-neighborhood pixels and
286,198/307,200 changed viewport pixels. This directly supports the Wine
scancode path moving the car forward under the observed race-start gate; it is
not a frame-locked physics measurement or a viewer-to-original appearance
score.

The input screenshot SHA-256 is
`7ec0b9b5ab3796affa80ed9a962c75e986fff84b37d84e1b1ac31c0ea56ef424`; the
no-input screenshot is
`7dce2cb44d844c6a5fe89b2b680bbc6493718e6ac9b6c449b5cd1cd640a6e76d`. Their
same-second comparator report is
`19d93a30ff86fc79b52b50f70f391caf2a9de967b83d9ec5963a017345e7d283`. The
earlier second-118 comparator report
`54e067166edfebfead254d2a9da51ceb62f88253dea6331e9922b328686114a2`
documents why that first scheduled sample is too early. Full commands,
canonical asset hashes, report hashes, and limitations are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-bound-the-transfer-call-interval-and-compare-gated-forward-motion).

The no-input second-130 run's optional map-helper debugger attach timed out
after 12 seconds; its scheduled screenshot and canonical hash checks were
already saved, and the pixel comparator completed. No memory conclusion is
drawn from that failed attach. The 104-resource viewer pipeline remains
unchanged; original-image parity is still `NOT_COMPARED` pending a matched
vehicle pose and camera.

## 2026-11-03 update: runtime-confirmed Micro livery and picker silhouette

The second-90 picker capture from the same isolated row-0 run is a fresh
original reference for `Micro`; its SHA-256 is
`3c2614a2b514c87a395880076d2c1667e128663cbbe9b50a2c23baa039a72107`. Later
race memory in that run samples all eight live texture descriptors and
byte-matches them to DAT 274 / variant 8. A contact sheet compares the picker
crop to each of the 13 existing v26 viewer captures. The separate hue-histogram
ranker places the live-confirmed variant 8 first under all four settings. The
ranking is color-only; it does not validate UV placement, lighting, or pixels.

The existing v25 Micro angle sweeps place both variants 0 and 8 at best angle
0° against this screenshot. Variant 8's normalized silhouette IoU is 0.844442;
the supplemental scale-preserving IoU is 0.838557, with viewer/original bounds
ratios 0.974359 wide and 0.976744 high. The score aligns box centers by
`(-3,+1.5)` pixels, so it does not reproduce the original placement. Variant 0
scores 0.845839, showing that this comparison primarily measures the shared
body shape. The contact sheet and report hashes,
commands, and individual capture hashes are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-live-confirmed-micro-variant-against-a-fresh-picker-image).

This confirms the candidate variant and gives a useful one-row silhouette
reference, but it does not close the camera, lighting, rasterization, or
full-frame appearance gap. The 104-resource pipeline is unchanged and
full-catalog pixel parity remains `NOT_COMPARED`.

## 2026-11-03 update: two live faces through mode-1 resolve

One race-start-gated face trace each for Micro / DAT 274 and Straßenkreuzer /
DAT 261 now observes source-face corner indices and UVs at the live
`FUN_004142e0` consumer, the actual indexed texel and palette word, and the
mode-1 `FUN_00414d00` target resolve. The pinned source face records match the
live selectors, indices and UVs exactly. In the first trace the face's sampled
palette word survives into a packed RGB565 pair average. In the second, a
later scratch read shows that the face's store has been replaced before
resolve, directly exposing composition at that one pixel. In both runs
`FUN_0044c0c0` also provides a direct call-local visibility-map pointer, output
buffers, rectangle and raw offsets; offset units and a map-cell snapshot at
that exact breakpoint remain open.

These captures improve the evidence chain for texture sampling and mode-1
conversion on two representative runtime variants. They do not establish that
the locked target is transferred to the displayed frame: the root screenshot
is unchanged across the helper-to-Flip interval, and the locked and Flip
surface COM pointers differ. One captured screen pixel is within one channel
level of its resolve under floor-scaled 8-bit channel expansion in the Micro
run and exactly equals the expanded RGB565 word in the Straßenkreuzer run,
but those static color matches are not causal presentation evidence. Full
artifact hashes, pinned DAT payload cross-checks, commands and boundaries are
in the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-gate-runtime-face-samples-through-the-projected-pixel-consumer).

No viewer rendering code or 104-resource report changed or reran. The catalog
remains 104/104 on required viewer stages; all original-image comparisons stay
`NOT_COMPARED` and per-resource course visibility remains `NOT_APPLIED`.

## 2026-11-03 update: capture DAT 274 face 53 during gated motion

A later row-0 run passed the green-to-dark race-start sequence and advancing
clock gate before sending Up through Wine `SendInput` (`0x48/E0`). The
same-second no-input comparison shows 4,217/6,000, 4,419/6,000, and 4,945/6,000
changed car-neighborhood pixels at runner seconds 121, 124, and 130; its final
capture visibly shows `LAP 1`. At runner second 124 the live `FUN_0044c0c0`
call and face-53 consumer were then captured in that driven run.

Face 53 repeats the pinned DAT 274 selector, corners and UVs, samples byte 118
at texture offset 1981, stores `0xbde0`, and resolves `0xb580` to the locked
target at `(339,209)`. The target word changes from `0xa469` to the expected
pair result. The helper rectangle remains `[303,219,359,237]`, while its raw
X/Y offsets change to `0x16c5/0x5a4`; units remain unresolved. This is the
first face-to-target trace from a run with independently measured car motion.

The helper-entry and post-Flip root images remain byte-identical, the Lock and
Flip COM objects differ, and no transfer call was seen. The screen color at the
sample coordinate is within one level of the floor-scaled RGB565 value, so
the moving sample still does not identify the presentation path. The gate,
trace, comparator hashes, timeout correction, command and limits are in the
[stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-trace-the-same-micro-face-during-gated-forward-motion).
The viewer and 104-resource report were not changed or rerun.

## 2026-11-03 update: map captured row runs to DAT 2 cells

A bounded comparison now replays `FUN_0044c0c0`'s return rows from the exact
DAT 2 grid using the two call-entry offset values directly. The no-input
runner-second-124 sample matches all 26 contiguous rows; its code-1 intervals
come from packed spans in cells `(133,69)` and `(134,69)`. The gated moving
sample matches all 32 captured rows from a 33-row projected range; its
in-bounds cells `(191,52)` through `(193,52)` are zero. Discontinuous later
row pointers in the control are treated as stale and excluded.

This resolves the source cells and sample-local integer-offset application,
not the visual meaning of code 1. Wine's `+ddraw` trace also identifies the
mode-1 Lock target as the attached backbuffer of the successful main-view Flip
surface. The runtime root image is still byte-identical across the bounded
helper-to-Flip interval, so a row span or resolved pixel has not yet been
shown to cause a displayed-pixel change. The comparison JSON hash is
`2a8df0b3b6509432aec10bb67f7499510aedec04e4f608239c4971160104edfc`; full
cell indices, source span bytes, gates, commands, and caveats are recorded in
the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-replay-matched-helper-rows-against-exact-dat-2-cells).
No viewer code or 104-resource output changed or reran.

## 2026-11-03 update: correlate Transporter selection, live transform, and motion

Two row-4 runtime runs now cross-check the picker row field at `child+0x1820`
against the visible `Transporter` label. At 100-Hz sampling, the field moves
through rows 0–4 during the menu clicks, reads row 2 at the second-84 capture,
and reads row 4 at second 90 and through the race. The active-race renderer's
seven material descriptors uniquely match DAT 313 variant 8 within the row;
its 68 body vertices match the source XYZ sequence under `[0,240,0]`, with 64
generated wheel vertices following them. This verifies the selected row and
variant for these captures. The separate scene fields `+0x3054/+0x3058` stay
`(0,0)` and remain semantically unresolved.

The runtime signed-Q16.16 transform of the 68 source vertices yields the same
affine coefficients at no-input second 118 and gated-drive second 130, with
zero measured residual. Screen origin and clipping offsets are still open.
The second-130 mode-1 RGB565 surface comparison has 1,433/1,975 exact covered
pixels and 1,974/1,975 within one channel level; one pixel differs by up to
148, and the screenshot/memory reads are not frame-locked.

For the gated-drive sample, Up was sent only after 74 green start-lamp pixels,
two dark frames, and two advancing HUD-clock intervals. The 10-second Wine
`SendInput` scan-code hold reached both key-down and key-up. Against a matched
no-input row-4/course control, the car ROI changes 0/6,000 pixels at second
118, then 3,580/6,000, 5,649/6,000 and 4,163/6,000 at seconds 121, 124 and 130;
the driven run shows `LAP 1` while the control remains at `LAP 0`. The second-
130 live visibility table has 40 all-zero-flag runs under mask `0x6`; its live
grid exactly matches DAT 2. It suppresses no runs, and its run-count difference
from the no-input second-118 sample is not isolated to movement.

The same-second motion comparator now also measures the largest 8-connected
bright-yellow component in `[280,190,380,250]` using
`R>140, G>140, B<125, abs(R-G)<40, G-B>50`. This diagnostic component is the
Transporter's yellow livery candidate, not a general vehicle detector. In the
no-input control it stays at bbox `[302,200,371,232]`, centroid
`[336.974,215.000]`, across all seven sampled seconds. Under gated Up, its
centroid differs from control by `[0,0]` through second 118, then `[-0.070,
0.351]`, `[-0.993,0.450]` and `[-0.033,0.239]` pixels at seconds 121, 124 and
130; bounding-box deltas are at most 1 pixel horizontally and 6 vertically.
The same frames change 280,803–288,513 of 307,200 viewport pixels. This
supports the observed vehicle staying nearly screen-fixed while the course
scene moves; it does not identify camera internals or determine the full body
projection.

The first selector-trace summary omitted the `+0x1820` child row from its
aggregate; raw JSONL reanalysis corrected that omission. The probe now reports
row counts and transitions on subsequent runs, with an explicit per-run
cross-check boundary; this capture's aggregate predates that code change. The
three repeated GDB face-target attempts remain blocked by the same GDB 18.1
internal assertion before face attribution; they are not treated as game
failures. Detailed commands, hashes, screenshots and all evidence limits are
in the [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-correlate-runtime-picker-row-transporter-renderer-and-gated-motion).
The 104-resource viewer remains unchanged at its existing 104/104 required
stages; full image parity is still `NOT_COMPARED`, per-resource race visibility
is still `NOT_APPLIED`, and PR #8 remains Draft.

## 2026-11-03 update: matched row-4 movement and visibility timelines

The Transporter driven run now has a same-course, same-selection no-input
control with renderer memory sampled at seconds 106, 112, 115, 118, 121, 124
and 130. Both active-race checks pass, and both continue to identify DAT 313
variant 8 with the same exact DAT 2 map-grid hash. At second 121 the driven
row table has 45 runs, including one flag-4 record that overlaps the observed
mask `0x6`; the control has 131 runs with flags 0/1 and no overlap. The driven
row table then has 42 all-zero-flag runs at second 124 and 40 at second 130.
Across seconds 106–118, both runs have 131 runs with 60 flag-0 and 71 flag-1
records. The row-0 Micro movement trace had independently shown 50 such
flag-4 overlaps at second 121; the two rows therefore show a movement-correlated
transient table change, not the native meaning of the flag or proof that a
face was omitted from the display.

The no-input memory probe completed all seven samples and wrote its report
before the bounded runner timeout; status 1 reflects timeout cleanup, not a
game assertion. The successful report SHA-256 is
`8686e4af9263791f4527a3fafd8cdd4c2056a4e69d6afcd4d6a478b75364834d`; the
paired comparison SHA-256 is
`b01cf6bf849d473468e0123df418524ff2c759ad8d982182924fca1008840c16`. The
comparison command and complete boundaries are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-compare-the-row-4-visibility-timeline-with-an-active-no-input-control).
No viewer code or 104-resource output changed; `NOT_APPLIED` visibility and
`NOT_COMPARED` full image parity remain unchanged.

## 2026-11-03 update: cross-check screen tracking on Micro

Applied the same livery-component comparator to row 0 (Micro / DAT 274
variant 8) at runner second 130, using gated run
`20261103T105126Z-1427244` and no-input control
`20261103T110608Z-1429528`. The driven image shows `LAP 7`; the control shows
`LAP 0`. The viewport changes in 288,899/307,200 pixels, while the yellow
feature component's centroid differs by only `[0.089,-0.253]` pixels. Its
bounding box changes by `[0,-2,0,0]` pixels and it encloses only a central
livery feature, not the whole vehicle silhouette. This independent model row
supports the screen-tracking observation but does not resolve a universal
camera transform or exact full-body projection.

The same-second comparison JSON SHA-256 is
`0a479d800241ca0de5e9692edd8ad8b9fdef97f3071ba994a1d285d8116684e7`; the
zoomed crop inspection remains ignored at
`analysis/raw/runtime-traces/mcr03/followup/20261103T105126Z-1427244/micro-vehicle-mask-check.png`.
Full evidence and the bounded-mask definition are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-cross-check-screen-tracking-on-micro).

## 2026-11-03 update: row-3 projection and visibility under gated motion

New paired call-entry runs select Kleinlaster / row 3 / DAT 300 variant 8 on
`second-next`: moving run `20261103T124920Z-1452863` and no-input control
`20261103T125342Z-1453946`. Both select the same mode-1 renderer (210 vertices,
347 faces), and `FUN_0044c0c0` sees the exact 5,436-byte DAT 2 grid with hash
`8133773e825efb18b858bc2df5319afc173113b844514bc9b0453ceac5d85ec8`.

The moving run passed the green-to-dark and advancing-HUD gate before Wine
`SendInput` held extended Up `0x48/E0` for ten seconds; key-down and key-up
succeeded. It reached LAP 1; the no-input control remained at LAP 0. At the
active helper entry both calls use rectangle `[292,216,372,240]`, while their
raw inputs change from `0xf7c/0x7ce` at no input to `0x16a5/0x5a4` in the
moving sample. The paused frames differ in 287,777/307,200 viewport pixels
and 3,489/5,250 pixels in the fixed car-neighborhood ROI. These are separate
runner-second-124 captures, not simulation-tick-locked frames.

Direct replay of the helper output against the pinned grid matches all 26
pointer-contiguous control rows and all 32 captured moving rows. The control's
34 nonzero code-1 spans originate in DAT 2 cells `(133,69)` and `(134,69)`;
the moving query touches zero cells `(190,52)`–`(192,52)`. The moving capture
contains 32 of 36 replay rows; no later discontinuous row pointer is treated
as current output. This is evidence that the same vehicle's helper output and
map query region differ between a gated-drive sample and a no-input sample. It
does not show that Up alone caused the row changes at a particular game tick,
nor does it assign a visible draw/cull meaning to code 1.

The half-open threshold mask places 283/450 selected yellow pixels inside the
moving rectangle and 246/416 in the control. Its largest components are mostly
inside, while roof/livery components above y=216 are outside. The helper
rectangle is therefore a partial region, not the full visible-car silhouette.
In the same moving call, face 98 reaches `FUN_004142e0` with selector 4 and UVs
`(16040,-1294)`, `(12960,-1804)`, `(15032,-223)`. The indexed sample is byte 65
at texture offset 766 and palette word `0xffe5`. The mode-1 horizontal pair
resolve reads `0xce60`/`0xbdc0`, writes `0xc600` at `(337,204)`, and the target
word equals the expected pair result. The face store did not survive the later
composition. At `(337,204)`, the unchanged root screenshot is RGB `(197,194,0)`;
floor expansion of `0xc600` is `(197,0,0)`, differing by 194 in green. The
root image is byte-identical across helper entry, post-render and Flip return,
so this sample does not connect the resolved memory word to a displayed pixel.

Generalized `compare_mcr06_map_call_output.py` from the earlier row-0-only
comparison to the eight verified row/variant-8 DAT bindings and the three
course resources DAT 0/1/2. It checks the owner-selected course resource,
canonical payload, and pointer-contiguous output prefix before replay. The
row-3 replay JSON SHA-256 is
`35859b41db674d12f14479058720066f6ba36560b9641922cb3153b8a1c65946`; the
paused-frame comparison is
`637640a963cda2f627ef3af107cabda1e0590e3a78f5e6c5040c612dde966ede`. The
annotated local contact sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863/kleinlaster-call-rectangle-pixel-pair.png`
(SHA-256
`136c4497b81ecfcc621540042887827623b33a28f52eabe4f4dbd38f323d7f69`). Report
hashes, commands, frame hashes, and interpretation limits are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-row-3-helper-output-and-projection-under-gated-motion).
The 104-resource viewer pipeline was not changed or rerun; original-image
parity remains `NOT_COMPARED`, per-resource visibility remains `NOT_APPLIED`,
and PR #8 remains Draft.

## 2026-11-03 update: row-3 output replay and face-pixel repeat on DAT 0

Clean active-race run `20261103T132217Z-1458735` selects the visible
Kleinlaster / row 3 / DAT 300 variant 8 on the initial course, with DAT 0 as
the exact runtime map. The gated HUD clock changes by 383 and 507 pixels and
no driving input is sent. `FUN_0044c0c0` receives rectangle
`[292,216,372,240]` and raw offsets `0x1419/0x785`; all 32 captured contiguous
rows replay exactly against DAT 0, for 32 of 35 expected rows. The grid hash
is `14c6c287ed68d76960ff67390f904b3fb64794c4d0c067b916596dd3421170f2`.
This adds a direct initial-course output sample to the earlier row-3 DAT 2
pair. The portable replay does not assign a draw/cull meaning to code 1.

On this course the face-98 mode-1 trace again resolves `0xc600` at `(337,204)`;
the root screenshot reads `(197,194,0)`, 194 green-channel levels above the
floor-expanded resolve `(197,0,0)`. The entry, post-render, and post-Flip root
captures are identical, SHA-256
`5375dc8ace28a85df9122cfca9b7ef8b6d4d86692ac9117f110832ad404d88f0`. The
same memory/root pixel difference repeats in the no-input DAT 2 sample. It is
a cross-course fidelity observation, but does not establish which later draw
or presentation operation supplied the root pixel.

The ignored cross-course contact sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735/row3-course-target-pixel-comparison.png`
(SHA-256
`7db82e54dfa7b3604f51ea7b8b2f2aa99a96d8497ee735d07c992a592ddbbd20`). The
single-run output comparison SHA-256 is
`210a3b3a55b36f8e10aae13eb22cb0d82595d389770e5ef3639028dd6656fed7` and the
runtime report SHA-256 is
`1c30f0fb5f4db96ee49085cd5a45c8314018bf20bb6fabd5a58884eea4de7ddf`. A
first attempt exceeded the old 12-second GDB wrapper window after recording
the call and was excluded; the clean repeat used a 30-second bound and outer
probe status 0. Full commands and interpretation boundaries are in the
[stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-direct-row-3-output-replay-on-initial-course-dat-0).
The 104-resource viewer pipeline was not changed or rerun.

## 2026-11-03 update: follow the target coordinate to the next scene-render call

In isolated row-3 / DAT 0 run `20261103T134051Z-1461740`, the mode-1 resolve
target at `(337,204)` reads `0xc600` at successful Flip return from render-
target pointer `0x2d20020`. The next `FUN_00423c50` scene-render call at VA
`0x421880` receives target pointer `0x2c70020`; the same coordinate there reads
`0x52aa`. Its private root capture still reads RGB `(197,194,0)`. Static
disassembly confirms `0x421880` calls `FUN_00423c50`; it is not a DirectDraw
Lock call. The pointer/pitch match the renderer fields, and the preceding
`FUN_00441710` / `FUN_004413a0` path obtains a target through the DirectDraw
Lock slot.

The ordered trace records a `BltFast` call after Flip return and before that
next scene-render call: source COM pointer `0x139cdf4`, destination `0x139d13c`,
origin `(0,0)`, flags `0x10`. Its return/result was not sampled in this DAT 0
run. The two scene-render target pointers and words differ, but do not identify
front/back semantics or link either word to the root pixel. See the corrected
contact sheet and full evidence in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-correction-sample-the-target-at-the-next-scene-render-call).
The viewer renderer and 104-resource pipeline were not changed.

## 2026-11-03 update: match the row-3 desert visibility output to DAT 1

Started-race run `20261103T134648Z-1462921` selects Kleinlaster row 3 / DAT
300 variant 8 on the desert course. Its race gate records cleared start lamps
and two advancing-clock captures; the picker is already at LAP 0 in the live
desert scene. The runtime scene owner reads candidate resource ID 1 at
`+0x414b0`, and the captured grid exactly matches DAT 1. The same call's 32
pointer-contiguous `FUN_0044c0c0` output rows all replay against that grid
(52 rows are predicted in total). The projected rectangle is
`[292,216,372,240]`, with raw offsets `0x1679/0x8d4`.

At Flip return, `(337,204)` contains `0xc600` in render-target pointer
`0x2c70020`; at the next `FUN_00423c50` scene-render call, target pointer
`0x2d20020` contains `0x5acb`, while the root screenshot reads `(197,194,0)`.
This repeats the DAT 0 observation with the target pointer values reversed.
The DAT 1 helper replay and exact runtime evidence are in the [stage
matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-direct-row-3-output-replay-on-desert-course-dat-1).
The viewer and 104-resource pipeline remain unchanged.
The ignored three-course reference sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/row3-three-course-entry-pixel-comparison.png`
(SHA-256 `5fa37c408078232f30822ae61a010f7e0be0fe02265d3b14ede42a103ddb030f`).


## 2026-11-03 update: observe successful BltFast return on the Wine backbuffer

Run `20261103T135931Z-1464649` samples the same row-3 desert variant after the
race-start gate, with no driving input. The post-Flip `BltFast` call returns
HRESULT 0; the tracked target word remains `0xc600`, and Wine's DirectDraw log
identifies the source COM surface as a 640×480, 16-bit RGB565 `BACKBUFFER`.
The next scene-render target pointer contains `0x5acb`; both post-transfer and
next-call root captures have RGB `(197,194,0)` at the sampled coordinate. The
post-transfer and next-call root images are byte-identical, while 315 viewport
pixels differ from the Flip capture. This gives a successful transfer result
and direct Wine backbuffer metadata, but the exact root-pixel source remains
unproven. The [stage matrix](MCR-06-STAGE-MATRIX.md#2026-11-03-sample-successful-bltfast-return-and-the-wine-backbuffer-trace)
records hashes, runtime and static boundaries, and reproduction commands.

## Picker depth sense correction (frontend milestone)

**Observed:** the mode-1 projected Z grows toward the viewer in the picker path
as in the race path. The native software scanline preview inverted its depth
only for the race, so the frontend picker showed each car's underside. Applying
the same sense to both paths gives previews of Micro (model 0, angle 288) and
Straßenkreuzer (model 2, angle 108) whose silhouettes differ from the English
captures by at most two pixels in size, without mirroring. Placement and face
lighting still differ (**unverified** cause).

## Picker placement and vehicle re-centring (frontend milestone)

**Observed (static, canonical EXE `75df2508…8af`):**

- The picker draws into template control `0x51F` (412,238,171,93), 10 pixels
  lower (`0x4022b2..0x4022df`), and passes half the control size to
  `FUN_00413700` as the model origin (`0x402303..0x402330`).
- The picker setup loads each car with a per-row Z reference, zero except -89
  for row 7 (`0x401cf8..0x401d1e`, `0x401da1..0x401db5`), then calls
  `0x417690` with a zero flag (`0x401dba..0x401dc5`). `FUN_004176d0` therefore
  re-centres the car as in a race, without the extra one-third Y correction.
  The minimum-Z loop runs before that flag is read.
- The paint variant passed to the resource lookup comes from the player record
  (`+0x10`, record stride `0x6c`, `0x401d44..0x401d5f`).

**Observed (comparison):** with both applied, an exhaustive angle and offset
sweep places Micro and Streetcruiser at offset (0,0) against the original
captures. Before, Micro was 3 pixels off vertically and Streetcruiser
(2,-3). This closes the earlier picker vertex prefix discrepancy's likely
cause (inferred; the live buffers were not compared again).

**Unverified:** the six other rows, lighting, and which player field selects the
variant for a second local player. Native keeps variant 8.

## Picker face lighting (frontend milestone)

**Observed (static):** `FUN_00413450` builds the renderer light as `(58,0,0)`
rotated about Z by the camera's `+0x2c` angle, in 8.8
(`0x4135b0..0x413630`). The picker passes 0.7 radians (`0x401c6b`), giving
`(58*196, 58*165, 0)`. The same rule with pi/4 gives the previously captured
race light `(10498,10498,0)`. Face normals are lit with the unscaled picker
rotation (renderer `+0x244`, `FUN_00416e60`) by the `FUN_00413e40` level rule
already verified in races.

**Observed (comparison, fitted angle, rows above the price plate):** RGB565
pixel differences are 55 of 2190 car pixels (Streetcruiser), 169 of 2341
(Micro) and 188 of 3496 (second Streetcruiser capture); mean absolute error
0.07..0.16. The earlier viewer-invented light gave a mean absolute error of
12..15 including the plate rows.

**Unverified:** the cause of the remaining wheel and edge pixels (the wheel
pivot is still a race-sample approximation), the other six rows, and an
exact-phase comparison, since the original angle is fitted.

The parity scenarios now pin these fitted angles
(`MCR_FRONTEND_VEHICLE_ANGLES`). Five car-selector checkpoints then differ in
0.06..0.14% of full-frame pixels (previously 0.9..1.6% with the angle
uncontrolled), including a fit of row 1 at 34 degrees. The exit box over the
selector remains uncontrolled.

All eight rows were then compared against the `g7-tt-car*` and `g7-ch-car*`
captures of the [garage routes note](FRONTEND-GARAGE-ROUTES.md), at angles
fitted per capture (rows above the price plate, RGB565): 4.1..13.0% of car
pixels differ in 15 captures; the Time Trial row 0 capture differs in 24.8%
(cause unverified; its fitted angle may fall between two native steps). Geometry
and livery agree visually in all 16.

## Picker wheel and edge residual closed (frontend milestone)

Canonical EXE `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

**Observed (static):**

- The picker draw (`0x402303..0x40235e`) calls `FUN_00416e60`, `FUN_00413700`
  and `FUN_004137a0` on a preview object in projection mode 2 (`0x401c3f`).
- `FUN_00413700` (RVA `0x13700`) calls `FUN_00413a60` with its group flag set
  (`0x413733`), so each vertex group gets a `FUN_00416470` matrix
  (`0x413b4c..0x413b64`), composed before 8.8 quantization, as in a race.
- `FUN_004137a0` reaches `FUN_00413df0`, which runs `FUN_00413e40` (face gate
  and light) and then `FUN_00414140` (depth sort) for either mode
  (`0x413dfc`, `0x413e06`). There is no per-pixel depth test.
- `FUN_004155b0` (RVA `0x155b0`) scales each unit-normal component by the
  binary32 at VA `0x45c610`, which is **128.0**, adds 0.5, calls `__ftol`
  (`0x451f30`: control word `or ah,0x0c`, truncation) and clamps to
  [-127, 127] (`0x41567a..0x4156a5`).

**Corrections:** native projected the picker's wheels with the whole-body
matrix, used a depth buffer and screen winding there, and built face normals
(race and picker) with 127 and round-to-nearest-even. The earlier statement
that the captured control word makes `__ftol` round to nearest is wrong for
this helper. A zero-length normal now gives 0 (low dword of the x87 integer
indefinite; **inferred**, no capture of such a face), not -127.
`project_native_picker_vehicle` now shares the race pipeline.

**Observed (comparison):** the 16 `g7-tt-car*`/`g7-ch-car*` captures against
all 360 integer angles (`+0x1824` is an integer), paint 8, comparing pixels
the native car covers in the 171x93 control rectangle. Each best angle is
unique: its neighbours differ in at least 42% of car pixels.

| Model | Angle TT/CH | Before TT/CH (% car pixels) | Pipeline only | Pipeline and normals |
| - | - | - | - | - |
| 0 | 196/184 | 22.20/5.53 | 17.24/0.00 | 0/0 |
| 1 | 356/344 | 11.61/9.16 | 5.60/3.51 | 0/0 |
| 2 | 156/144 | 4.30/3.61 | 0.00/0.00 | 0/0 |
| 3 | 316/304 | 5.34/4.12 | 0.00/0.00 | 0/0 |
| 4 | 116/104 | 4.47/5.27 | 0.26/0.72 | 0/0 |
| 5 | 276/264 | 8.31/5.40 | 2.37/0.13 | 0/0 |
| 6 | 76/64 | 7.76/6.52 | 1.60/0.86 | 0/0 |
| 7 | 236/224 | 4.90/3.79 | 0.00/0.00 | 0/0 |

The remainder after the pipeline change was one-step shade differences on
whole faces, which the normal rule removed.

**Race effect of the normal rule:** `mcr_race_viewer` before and after this
rule was compared with cached original frames of `audio-c4-booster`,
`audio-c3-drift`, `audio-c0-crash` and `spark-effects-trace` (64 frames).
Mean MAE fell in all four runs (for example 0.15222 to 0.15206 on course 4).
Of 821 pixels that changed, 525 became exact and 14 stopped being exact; seven
frames have one more differing pixel and none more than one. The cached runs
cover models 2 and 7 only.

**Parity rows:** after the change, selector rows with a controlled angle have
no differing pixel in the preview region. `local_run1_p2_no` and
`garage_g7_ch_cancel_no` still differ there only because the scenario angle is
not their capture phase: a sweep matches them with zero differing car pixels
(model 0, paint 11, 182 degrees; model 7, paint 8, 344 degrees). Other full
frame differences lie outside the preview.

**Limits:** the angle is still fitted per capture, not read from the running
original. The local prepared-face capture behind the MCR-09 132-face level
comparison was not available, so that count was not re-run; the A1 sample
levels in `mcr_native_race_projection_asset_tests` still hold. Apart
from the paint 11 capture above, other paints were not swept.

Reproduce: run `frontend-parity-single-player`, `-time-trial` and
`-garage-selector`, then `python3 analysis/scripts/mcr_frontend_parity.py`.
