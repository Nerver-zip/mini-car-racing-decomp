# MCR-06 — Vehicle appearance reconstruction evidence

## Scope and artifact identity

The viewer now applies decoded indexed textures per face using the UV address
and palette lookup recovered from the pinned executable. The preview uses an
inferred RGB565 mask layout and an inferred light direction. Wheel assembly,
exact quad scan conversion, and original-image parity remain unverified.

Canonical inputs:

- `AsphaltDuell.exe` SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The files remain local under ignored `original/` and `extracted/` paths. The
canonical identities were checked with `sha256sum` in this work session and
match [ADR-0001](../../docs/decisions/0001-asphalt-duell-reference.md).

## DAT bytes through native objects

| Source bytes or behavior | Native interpretation | Confidence and evidence boundary |
| --- | --- | --- |
| DAT IDs 253–356 | `FUN_0044ee10` (RVA `0x4ee10`) indexes an 8 × 13 model/variant table; `DAT_0046c990` supplies variant offsets and `DAT_0046c9c4` the resource IDs. | Observed in MCR-04 static evidence. Numeric variant correspondence across rows is not proof of shared named skins. |
| Mode-1 resource header, signed coordinate words, 32-byte face records, palette words, texture headers, and indexed sample bytes | `FUN_00417ae0` (RVA `0x17ae0`) advances the resource cursor and builds native arrays. The C++ parser preserves opaque bytes and exposes the same bounded layout. | Observed in the pinned executable; see [MCR-04](mcr-04-semantic-resource-reconstruction.md) and [the format specification](../../formats/asphalt-duell-mesh-payload.md). |
| Texture sample byte `s` | Loader reads the palette word at `palette + 4*s`. The textured-face path reads that one-byte sample and then a 16-bit palette-ramp entry. | Lookup is observed in `FUN_00417ae0` and `FUN_004142e0`; the portable preparation rejects samples outside the decoded palette. |
| Face bytes `+8..+23` | `FUN_00416b40` copies four packed pairs to the internal face. `FUN_004142e0` reads each pair as two signed 16-bit coordinates. | Static code identifies them as texture coordinates: the low halfword supplies horizontal U at 1/256 texel; the high halfword supplies vertical V at 1/64 texel. The preview keeps the pairs unwrapped for interpolation. |
| Face bytes `+24..+26` | `FUN_00415550` (`0x15550`) truncates three bytes to the channel widths obtained from DirectDraw. | Width-dependent conversion is observed. Exact mapping of these face-color bytes to named RGB masks remains unresolved; flat faces still use source-byte order in the preview. |
| Palette words | `FUN_004153d0` (`0x153d0`) creates 32 intensity levels. Each low, middle, and high source byte is scaled by `(level + 5) / 36` with integer truncation. | Source high/middle/low bytes map to red/green/blue. Runtime selected 16-bit mode in the captured Wine trace; RGB565 masks are inferred, because the trace did not expose the three returned mask values. |
| Face byte `+28` | The loader copies this byte into the internal face. In the 104 payloads, non-`255` values fall within the texture-table bounds and `255` occurs as a sentinel. | The viewer treats non-`255` values as texture-array indexes. The original wrapper dispatches on a prepared packed face-color word, not this source byte directly, so that one-to-one binding remains a viewer interpretation pending reference parity. |

`FUN_00413df0` (RVA `0x13df0`) first preprocesses faces, then dispatches each
face by its prepared packed color word: zero calls the textured polygon
scanline path `FUN_004142e0` (RVA `0x142e0`), and nonzero calls the flat-color
path `FUN_004148e0` (RVA `0x148e0`). The source selector at byte `+28` is not
the dispatch condition in this wrapper. The preview maps valid non-`255`
selectors to texture-array layers based on the canonical payload invariants;
the native link between that selector and the textured branch still needs
reference-image confirmation.

`FUN_004142e0` builds edge slopes from the per-corner signed
pairs, interpolates them across screen-space scanlines, and writes one 16-bit
sample per pixel. The sample address at VA `0x4147d7..0x41480d` is equivalent
to `(((V >> 6) & 0xff) << 6 | ((U >> 8) & 0x3f)) & (opaque_word >> 2)`. Canonical
textures are 64 pixels wide and power-of-two high; their opaque word is
`4 * width * height - 1`, so the mask wraps the linear row-major sample index.
The sample byte selects a palette entry in the 32-level ramp. Texture filtering
is a direct indexed point read; no transparency operation is visible in this
path. See Evidence `ev_6df32328dca6a09215fea1ff9d5682dfd4d6886e9de25e2b6488c7a0ec6f6318`.

`FUN_004153d0` Evidence `ev_333ac2dd8564e08e32aa696c1ed01c46143ede88d5bb642706fd4822e5efb149`
confirms palette ramp arithmetic and channel-byte order. `FUN_00413e40` Evidence
`ev_ab79065a4f207ae3245179b2f06d43eec3f48675b0f650ef6a3e539cd44c39f2`
sets a face level in the range 5..31; its lighting inputs include the
transformed face normal. The current preview builds the exact integer ramp for
the inferred RGB565 masks, then estimates a face level with the viewer's fixed
light direction. The exact game mask values, transform/light vector, and
rounding parity remain open.

The preview uses `noperspective` interpolation and nearest `texelFetch`, which
matches the recovered screen-space affine and point-sampling model. It splits
quads along diagonal 0–2; the original path rasterizes the polygon boundary as
a scanline span, so exact quad interpolation and edge tie-breaking are not
claimed. `FUN_00440fd0` queries `GetPixelFormat` at VA `0x441241` (RVA
`0x41241`); the captured original run selected 640×480×16. The actual returned
RGB masks were not recorded. DirectDraw surface `Blt`, `BltFast`, and `Flip`
calls are documented in [startup/platform evidence](startup-and-platform.md).

The old picker screenshot shows textured bodies, windows, and wheels, but a
screenshot alone cannot identify their resource origin or transform path.
No claim of original pixel-format parity is made.

## Embedded meshes and wheel status

`FUN_00424900` (RVA `0x24900`, Ghidra body Evidence
`ev_a0b14f5f1122c730366f835b00907cb12b02bb75023669e9b66e18959f82c10d`)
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
`ev_250ff5b5935d6aec41b80d0c625e66f0ead147ce5b293d2f778a390fa79c4b74`),
which is consistent with a short low-poly cylinder. This is an inferred wheel
candidate, not a confirmed wheel. `FUN_004102a0` is called by `FUN_0041fce0`
and builds component tables, but the transform and draw consumers that place
this primitive at four vehicle corners have not been traced.

`FUN_00424a70` (RVA `0x24a70`, body Evidence
`ev_826d9d4f7e170a47f078c9f5be422fb4e9fd5f1f7c1a404015ba5ff9354e8e09`)
scans face bytes held at object offset `+0x4c` for values 1 through 9 using
`FUN_00416e30` (RVA `0x16e30`, body Evidence
`ev_f57d54c605459a95d0883a5ce4504a559459b6968b88458741c4459003b6c147`),
then creates selector-specific mesh objects through `FUN_004166f0` (RVA
`0x166f0`, body Evidence
`ev_e1b81fe977403d657b975e18f0c320437386637f179b2cdd01c5d19d4f8b53`). This
is observed component extraction. It does not identify any selector or
embedded mesh as a wheel.

The setup path narrows the component trail without resolving it. `FUN_004102a0`
(RVA `0x102a0`, Evidence
`ev_98085faa226deb0a14b1f9e0ff4f122a2087692880afb1a93601a406a563a1fe`) is
called by `FUN_0041fce0` (RVA `0x1fce0`; call-site VA `0x41ff30`, Evidence
`ev_e5adf6b89502a5cfdde724b65851a1e70879edee43566922623eaafecc93a3e0`).
The caller also allocates four generic scene records through `FUN_00412fd0`
(RVA `0x12fd0`, Evidence
`ev_82bf7b0253082159d41262ebf6692e7cb3a18b2c75ed059074b55d2ffe54914d`;
incoming call references `ev_3802da144816b4788063019eedfaf9f3b21839a255a1912740f683518f2f5d04`).
`FUN_00413060` (RVA `0x13060`, Evidence
`ev_3abb3ea78a2aed0160472e450bc1586a115b38067f70ad0baebdd3659c55c58a`)
stores position and rotation fields in scene records. Its observed callers
include `FUN_004117c0` and `FUN_0040b460` (incoming references Evidence
`ev_dab6be63e551f6c253e5269b3c3814a84492bbdcdef85f6a19b7ea16d37f3756`). No
evidence yet connects those records, a selector value, or a procedural mesh
slot to four wheel positions.

The string `Wheel %d` at VA `0x463f80` (RVA `0x63f80`) has an observed xref
at VA `0x42ae95` (RVA `0x2ae95`) inside `FUN_0042ad40` (RVA `0x2ad40`). The
function checks DirectInput device type byte 6 and formats the device label
with that string (function Evidence
`ev_26c536137603b61a9e46e9e22f4d5a96d00c009f55262832c2fd35fa00afe286`, xref
Evidence `ev_0cbfe2802618a53160d9ec435d221cd0cd5995513c90afe6e8f972dbe9111656`,
string Evidence `ev_c95a97a4c75108344ddbeffbd292d2c4b94484f92077894bf02133b9f7b061b4`).
It is a false lead for vehicle wheel geometry. Wheel geometry, resource
sharing, placement, orientation, and runtime assembly remain unresolved.

These new Ghidra observations are preserved locally in the ignored
`analysis/raw/mcr06-research-evidence.json`, bound to the executable hash at
the top of this note. Ghidra output is evidence to inspect, not recovered
source code.

## Variant evidence

All 104 mapped payloads are structurally parsed. Within each model row,
variants 0–12 preserve vertex/face counts, texture headers, and trailing
bytes. Every nondefault variant changes palette entries and texture samples;
row 7 also changes face-color bytes. Across different model rows, equal
variant indices do not produce byte-identical palettes. These comparisons
establish data variation only; shared visual skin semantics and official
names remain unverified. A qualitative review of the 104 local native captures
found that catalog row 6, variant 8 (DAT ID 326) is the closest visible
candidate for the yellow and black checkerboard livery in the original picker
capture. This is only a visual inference: the picker frame does not expose the
model/variant index,
camera angles differ, wheels are absent from the native mesh preview, and no
pixel-level comparison was run. The viewer continues to use neutral numeric
variant labels and selects the authentic DAT resource for the chosen
model/index.

## Current implementation and validation

`prepare_material_diagnostic()` checks every texture sample against the
decoded palette count. `native_texture_coordinate()` and
`native_texture_sample_index()` implement the signed scales and descriptor
mask with unit regressions. The renderer currently binds non-`255` selectors
to an indexed texture array and the 32-level palette ramp. That layer-binding
rule remains an interpretation until checked against original pixels. The
shader uses nearest sampling and screen-affine UV interpolation. The atlas
shows raw palette bytes in stored order; it is separate from the converted
per-face intensity ramp.

The schema-version-3 `--validate-all` report records `geometry_pass`,
`texture_decode_pass`, `uv_mapping_pass`, `material_binding_pass`,
`texture_application_pass`, `wheel_assembly_pass`, `gpu_draw_pass`,
`visible_geometry_pass`, and `reference_comparison_status` independently. The
latest canonical DAT run reports 104/104 geometry, indexed decode, UV path,
viewer selector binding, textured draw, GPU draw, and visible geometry passes.
Wheel assembly is `unverified` and the batch report records no automated
reference comparison for all 104. The qualitative candidate review above is
not a parity result. The report is local-only at
`analysis/raw/mcr06-stage-matrix-textured.json`; it documents inferred shading
and unresolved quad and wheel behavior rather than claiming parity.

Commands run:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix-all-variants.json \
  --capture-all analysis/raw/mcr06-native-all-variants
```

Dev CTest passed 18/18 after the textured preview changes, including the
synthetic renderer smoke, local-asset decoder checks, and the canonical
104-resource matrix. The direct batch run reported 104/104 textured draws and
visible geometry under Mesa llvmpipe. Native PPM captures for all 104
model/variant pairs remain ignored local files; their qualitative review
identified a livery candidate but did not establish original-image parity.

The public `ci.yml` remains asset-free. The new
`mcr06-protected-assets.yml` is a manual, `main`-only workflow for a dedicated
self-hosted Linux runner. Before use, the maintainer must configure the
`original-asset-validation` GitHub environment with required reviewers and
provide the `mcr-private-assets` runner label. The runner must expose the
canonical EXE and DAT read-only outside its checkout at
`/srv/mcr-private-assets/AsphaltDuell.exe` and
`/srv/mcr-private-assets/datfile.dat`, and have the viewer's SDL3/OpenGL/Xvfb
build dependencies installed. The workflow verifies both hashes, configures
the optional DAT-backed CTest path, and emits only status counts; it does not
upload the private report or copy assets into the checkout. This protected
workflow has not yet been exercised on GitHub.
See [the validation guide](../../docs/mcr-06-appearance-validation.md) for
runner provisioning and reproducible commands.

## Open evidence requirements

- Record the exact returned DirectDraw RGB masks and the transformed lighting
  inputs, then compare native palette levels and flat-face colors.
- Trace the procedural cylinder's position/rotation consumers and confirm
  whether it is assembled as a wheel in the car picker and runtime vehicle.
- Identify the original picker model and variant for the yellow checkerboard
  candidate, then compare captures at matched camera angles and scale. Capture
  the missing picker rows and representative variants as well.
- Determine original quad edge and span rounding behavior before claiming
  pixel-level UV interpolation parity.
