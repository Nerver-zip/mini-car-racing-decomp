# MCR-06 — Vehicle appearance reconstruction evidence

## Scope and artifact identity

This is the initial evidence record for MCR-06. The viewer still renders
diagnostic face colors and a separate indexed-texture atlas; this note does
not claim recovered UV semantics, wheel assembly, or original-appearance
parity.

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
| Texture sample byte `s` | Loader reads the palette word at `palette + 4*s`, accumulates its low, middle, and high bytes for selected textures, and substitutes matching three-byte face-color keys with computed averages. | Observed in `FUN_00417ae0`; palette byte order as displayed RGB remains unresolved. The newly added portable check rejects a sample index outside the decoded palette. |
| Face bytes `+8..+23` | `FUN_00416b40` (RVA `0x16b40`) copies the eight 16-bit quantities as four pairs into the internal 0x34-byte face record. The parser retains these as four dwords. | Paired-coordinate interpretation is strongly suggested by the copy shape. Their role as UVs, signedness, fixed-point scale, origin, orientation, and normalization are still unverified. |
| Face bytes `+24..+26` | `FUN_00415550` (RVA `0x15550`) right-shifts three component bytes according to three channel widths derived from the queried DirectDraw pixel format. | Width reduction is observed; mapping each byte/width to RGB masks and the displayed channel order are unresolved. |
| Palette words | `FUN_004153d0` (RVA `0x153d0`) creates 32 packed intensity entries per input word. The per-level factor is `(level + 5) / 36`; channel widths and shifts are applied by the helper path. | The arithmetic is observed in the Ghidra pseudocode. Which ramp entries reach the final face draw remains unresolved. |
| Face byte `+28` | `FUN_00417ae0` copies the selector into an internal face field; all 104 resources use an in-range texture index or `255`. | Copy and value distribution are observed. The final selector-to-draw binding is not established. |

`FUN_00440fd0` queries `IDirectDrawSurface4::GetPixelFormat` at VA
`0x441241` (RVA `0x41241`). DirectDraw surface `Blt`, `BltFast`, and `Flip`
calls are independently mapped in
[startup/platform evidence](startup-and-platform.md). These operations
establish a DirectDraw surface/pixel-format path, but they do not establish
whether polygons are rasterized in software or how face textures reach the
surface. No Direct3D import or Direct3D draw call has been tied to these
vehicle records.

The old picker screenshot shows textured bodies, windows, and wheels, but a
screenshot alone cannot identify their resource origin or transform path.
No claim of original pixel-format parity is made.

## Embedded meshes and wheel status

`FUN_00424900` (RVA `0x24900`, Ghidra body Evidence
`ev_b001cccaeeaba0dab6d032c31f2ece54e00ab39f5baf2dbd3b879860326f6629`)
calls `FUN_00416a20` (RVA `0x16a20`), which returns five (body Evidence
`ev_5bcaac8d2c6aa3110be9486e75e066054e2d3cfb4ebdc8283fa8c65a05f19075`). It
creates five mesh objects from executable-resident buffers through
`FUN_00416a30` (RVA `0x16a30`, body Evidence
`ev_6392618a7b940a353d23c7473739141a12c5f1c8dd19ff5c368e900bdd1e35d5`) and
`FUN_00416b40`. The caller list for `FUN_00424900` names `FUN_004102a0` (RVA
`0x102a0`). It also constructs a sixth object through `FUN_00416930` (RVA
`0x16930`) with two `0.3` scale arguments. These observations establish
additional embedded/generated mesh objects outside the 104 DAT resources.
Their purpose and relation to the car picker remain unknown.

`FUN_00424a70` (RVA `0x24a70`, body Evidence
`ev_82203ce70aa8c8b7924771c7c12daa43dc9802d39de84d72040825b19b3ae15b`)
scans face bytes held at object offset `+0x4c` for values 1 through 9 using
`FUN_00416e30` (RVA `0x16e30`, body Evidence
`ev_541949283444ce3b5a68c72db8d9390ac268233f7fdc74bbe4eab7a1973c1e4b`),
then creates selector-specific mesh objects through `FUN_004166f0` (RVA
`0x166f0`, body Evidence
`ev_82d9825c9d8a8e0b378ff02cc4585054820a3036f448a4702eaebac30a7d87bb`). This
is observed component extraction. It does not identify any selector or
embedded mesh as a wheel.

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
names remain unverified. The viewer continues to use neutral numeric variant
labels and selects the authentic DAT resource for the chosen model/index.

## Current implementation and validation

`prepare_material_diagnostic()` now checks every texture sample against the
decoded palette count while retaining the raw words and bytes. Its tests cover
an out-of-range index. The interactive renderer still uses diagnostic solid
face colors; the atlas remains separate and is not a vehicle material path.

The schema-version-2 `--validate-all` report records `geometry_pass`,
`texture_decode_pass`, `uv_mapping_pass`, `material_binding_pass`,
`wheel_assembly_pass`, `gpu_draw_pass`, `visible_geometry_pass`, and
`reference_comparison_status` independently. On the canonical DAT run in this
work session, 104 resources passed geometry parsing, indexed-sample checks,
diagnostic GPU drawing, and the existing 250-pixel visible-geometry test.
UV mapping, material binding, and wheel assembly are `unverified` for all 104;
reference comparison is `not_compared` for all 104. The generated report is
local-only at `analysis/raw/mcr06-stage-matrix-initial.json` and is not a
faithful-texture rendering result.

Commands run:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix-initial.json
```

Dev CTest passed 18/18, including the synthetic renderer smoke, local-asset
decoder checks, and the new 104-resource stage-matrix test. Graphics-free core
CTest passed 16/16. The batch run reported 104/104 diagnostic draws and visible
geometry under Mesa llvmpipe. Neither result establishes visual compatibility.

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

- Trace the selector and packed corner fields through their final face-draw
  consumers, including the route from projected vertices to DirectDraw pixels.
- Resolve palette-byte/mask correspondence, use of intensity ramps, UV
  encoding/origin/orientation, texture address mode, filtering, transparency,
  and triangle/quad sampling behavior.
- Determine the purpose and draw consumers of the five embedded meshes and
  selector-extracted objects before classifying any as wheels.
- Observe model/variant selection and representative appearances in the
  isolated original game; only rows 0 and 1 currently have direct picker-name
  observations.
- Implement and visually validate faithful textured rendering, then process
  all 104 combinations through that path and report the verified stages.
