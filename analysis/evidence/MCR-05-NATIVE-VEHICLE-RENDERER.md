---
title: "MCR-05 Native Vehicle Renderer Evidence"
summary: "Scope, artifact identity and local all-catalog validation of the first SDL3/OpenGL vehicle viewer. Does not claim original-renderer parity."
category: evidence
status: current
tags:
  - rendering
  - viewer
  - mcr-05
---

# MCR-05 — Native vehicle renderer evidence

## Scope and artifact identity

This note records the first SDL3/OpenGL vehicle viewer and the local
all-catalog validation. It does not claim full original-renderer parity or a
playable game.

The independently verified canonical artifacts are:

- `AsphaltDuell.exe` SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The verification command was:

```sh
python3 analysis/scripts/verify_vehicle_resources.py \
  original/asphalt-duell/AsphaltDuell.exe \
  extracted/asphalt-duell/datfile.dat
```

It reported a PE32 x86 image with image base `0x400000`, independently
translated `VA 0x46c990 → RVA 0x6c990` and `VA 0x46c9c4 → RVA 0x6c9c4`, and
matched all 104 IDs against local DAT extents. The summary reported 22,815
triangles, 130 quads, 39 nonzero fourth quad indices, and 8,190 `255` texture
selector sentinels across the 104 resources.

## Existing executable evidence used

MCR-04's Ghidra evidence remains the authority for the reconstructed input
format and resource lookup:

- `FUN_0044ee10` (RVA `0x4ee10`) maps model/variant values through the
  executable table to IDs 253–356.
- `FUN_00417ae0` (RVA `0x17ae0`) consumes the mode-1 header, signed integer
  vertices, 32-byte face records, palette words, texture headers, and sample
  bytes. It establishes the structure read by the portable parser, not the
  native GPU rendering behavior.
- `FUN_004176d0` (RVA `0x176d0`) recenters coordinate words 1 and 2 in the
  native object. `FUN_00417830` (RVA `0x17830`) scans native bounds, and
  `FUN_00417950` (RVA `0x17950`) scales those bounds by `0.000390625` before
  downstream per-driver extent preparation.
- MCR-04 observed face color bytes `+24..+26` entering a DirectDraw-mask
  conversion path and palette entries entering a color-conversion helper.
  The exact channel order and conversion results were not established.
- Face bytes `+8..+23` remain candidate packed UV data. Texture selectors,
  sample layout, orientation, transparency, filtering, wrapping, and the
  face-to-texture draw path are not yet fully traced.

References: [MCR-04 evidence](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md),
[payload specification](../../formats/ASPHALT-DUELL-MESH-PAYLOAD.md),
[vehicle map](../../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md), and
[platform evidence](STARTUP-AND-PLATFORM.md). MCR-05 added focused
loader/helper traces below, but did not complete a trace through the final
DirectDraw face/texture submission path. The renderer's material display must
therefore remain labeled diagnostic.

## MCR-05 material and normal helper trace

REA/Ghidra 12.1.2 analyzed the same verified executable SHA-256 above using
the PE image base 0x400000. These are static shipped-artifact observations,
not runtime observations. The retained local analysis record is
analysis/raw/mcr05-ghidra-evidence.json (ignored); its Evidence IDs
distinguish body output from call-reference output.

- FUN_00417ae0 (RVA 0x17ae0, body Evidence
  ev_0d9a1dca6966816f1c920a5245af1e1c35f2ac0bca48712c4b71197608ef8ea5)
  walks texture records using width and height, reads one sample byte per
  pixel, and indexes the four-byte palette table at palette + 4 * sample.
  It accumulates the palette word low, middle, and high bytes for selected
  textures, computes per-channel averages, and can replace matching
  three-byte face-color keys with those averages. This confirms that texture
  samples are palette indices and that the loader uses palette-derived
  average colors for selected face-color substitutions. It does not identify
  displayed RGB channel order.
- The outgoing references for that loader (Evidence
  ev_7fb5aab1ecb43012824550c3895b1d9675cbbc4d194b37ac967c46883e6d719f)
  record a call at VA 0x417fe7 to FUN_00415550 (RVA 0x15550) and a call at
  0x41801d to FUN_004153d0 (RVA 0x153d0).
- FUN_004153d0 (RVA 0x153d0, body Evidence
  ev_be3b1af6cbc4d617c8901e3e3fcc3697d569dd45602a139f82cfbe2d78059b9a)
  builds 32 intensity entries per input palette word. Its per-level factor is
  (level + 5) / 36; it independently scales the word's three low bytes and
  packs them into 16-bit output using channel-width and bit-position fields
  held by the caller object. A packed zero is replaced by a value with one
  bit set at each channel's starting position. The helper is also called from
  a second face-construction path at VA 0x416c58 (RVA 0x16c58; call-reference
  Evidence ev_91ff6a462b085a6df25b7d5e09f321f3e054f54f79b94afca2db1c68bd9a8bfe).
- FUN_00415550 (RVA 0x15550, body Evidence
  ev_63883dc02ba9d0dab3ed05bf586b981d24eea9217592f1d1b2e46a6b94d69a00)
  shifts the three component bytes in each internal 0x34-byte face record
  right by 8 - channel_bit_count. The loader call is at VA 0x417fe7; another
  call at 0x416da5 follows raw face-record construction in FUN_00416b40
  (RVA 0x16b40, body Evidence
  ev_38d1f47b311f819c42c1fda83c423e9b4e0ac75dce977e53d5e596422bc53b86).
  This is evidence of pixel-format-dependent face-color precision reduction;
  the fields have not yet been tied to named DirectDraw mask channels.
- FUN_004155b0 (RVA 0x155b0, pseudocode Evidence
  ev_9cc289d0b0788fc28ff88335de3f4ded6c9fe9d332896baa471c9955cee44fa3,
  instruction Evidence
  ev_acc9ccc34ffbcb05ec0099647ea80ce73f2723bc57d21100c4bd47541cbf9454)
  derives a face normal from the cross product of two vertex differences,
  divides by its length, scales each component by the float at VA 0x45c610
  (128.0), adds the float at 0x45c1c0 (0.5), converts it, clamps to
  [-127, 127], and stores three signed bytes at internal face offsets
  +0x2e..+0x30. The decisive instruction range is 0x415620..0x41568a:
  cross-product multiply/subtract operations, square root and normalization,
  followed by the call to __ftol at 0x41568a. The two constant reads are
  retained as Evidence ev_f2110e59e4e30b5675d9cef2f04b239d802e5b4a130426082b1086ac2c8406fb
  and ev_32b6d49a1f80f093a5aab39b9813118ea2fe738a6cb811160e4c1b5fc0ab4d55.

These observations extend the MCR-04 loader evidence. They do not establish
which DirectDraw channel each palette byte represents, how selectors bind
faces to textures, how packed UV words become sampling coordinates, whether
rows are flipped, or how transparency, filtering, wrapping, and lighting
reach the final draw call. The viewer therefore implements the confirmed
sample-to-palette lookup only as a preview data relationship; byte-channel
display and face-color shading remain diagnostic approximations.

## Implemented data path

```text
local datfile.dat
  -> DAT index parser
  -> existing 8-by-13 resource map
  -> existing mode-payload parser
  -> owned VehicleMesh + DiagnosticMaterial
  -> OpenGL 3.3 buffers and palette/index textures
  -> SDL3 viewer window
```

The portable `VehicleMesh` keeps signed source coordinates, face indices,
packed corner words, raw color components, selector bytes, and unknown face
fields. It rejects empty geometry, non-triangle/non-quad faces, negative
indices, and active indices outside the vertex table. Its deterministic quad
rule uses diagonal 0–2: `(0,1,2)` followed by `(0,2,3)`. The wire index list
deduplicates polygon boundary edges and omits the quad diagonal.

GPU positions apply an explicit viewer-only transform: subtract the source
bounds center and scale the largest bounds extent to one. The parser's source
integers are unchanged. The orbit camera fits transformed bounds, clamps
pitch/zoom, and derives clipping planes from the fitted radius. Face vertices
are expanded on the GPU side to retain per-face diagnostic colors; the CPU
mesh remains indexed. Back-face culling starts disabled because face winding
and one-sided behavior have not been verified.

The SDL3 renderer owns the OpenGL context, programs, buffers, and textures.
Scene replacement uploads a complete candidate first, then releases the old
scene. The renderer is destroyed before its window/context. The interactive
viewer supports model/variant changes, camera orbit/pan/zoom/reset, solid and
wireframe modes, culling, atlas visibility, reload, and title/terminal status.

## All-104 local rendering result

The native test was run under an isolated Xvfb server with Mesa software
rendering:

```sh
xvfb-run -a -s '-screen 0 800x600x24' env LIBGL_ALWAYS_SOFTWARE=1 \
  build/dev/mcr_vehicle_viewer \
  --validate-all \
  --dat extracted/asphalt-duell/datfile.dat \
  --report analysis/raw/mcr05-catalog-validation.json \
  --capture-defaults analysis/raw/mcr05-default-captures
```

The context reported `OpenGL 4.6 / llvmpipe (LLVM 23.1.4, 256 bits)`. The
machine-readable report contains 104 records: all extents resolved, payloads
parsed, meshes and material diagnostics prepared, GPU buffers/textures
created, draw calls completed, and geometry depth coverage exceeded the
250-pixel threshold. Result: **104 visible, 0 failed**. The run captured the
eight default variants as local PPM files under ignored `analysis/raw/`.

| Model row | Resource IDs | Vertices | Faces | GPU triangles per resource | Quads per resource | Textures | Minimum covered pixels |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 266–278 | 68 | 132 | 132 | 0 | 8 | 83,766 |
| 1 | 279–291 | 126 | 247 | 243 | 4 | 8 | 61,665 |
| 2 | 253–265 | 134 | 266 | 262 | 4 | 7 | 59,535 |
| 3 | 292–304 | 146 | 295 | 293 | 2 | 8 | 65,609 |
| 4 | 305–317 | 68 | 132 | 132 | 0 | 7 | 74,658 |
| 5 | 344–356 | 135 | 264 | 264 | 0 | 5 | 55,056 |
| 6 | 318–330 | 194 | 249 | 249 | 0 | 8 | 59,508 |
| 7 | 331–343 | 156 | 180 | 180 | 0 | 5 | 59,687 |

Each value in the table is shared across the 13 variants in that row. The
report separates parsing, mesh preparation, material preparation, GPU
creation, draw, and visible-geometry checks. The 250-pixel test is a bounded
coverage signal, not proof that every surface is correctly oriented or
faithfully shaded. Repeating 104 sequential scene replacements also exercised
GPU resource cleanup without a crash or visible stale-scene failure; no
long-duration memory profiler was run.

## Material measurements and fallback

The local DAT inspection and 104 material-preparation results establish that
each model family contains 256 palette words and 5–8 texture records. In the
eight default resources, all 256 four-byte palette entries are distinct and
the high byte is zero. Texture samples are one byte each; all 104 resources
prepare successfully with their face texture selectors either in the parsed
texture table or equal to `255`.

Across each model family, all 12 nondefault variants change palette and
texture-sample bytes. Rows 0–6 retain their face records. Row 7 also changes
the three face color bytes. These differences come from the MCR-04 local
asset comparison and are now loaded into the diagnostic atlas when a variant
is selected; the viewer does not tint a default model to imitate another
variant.

The current display uses two explicitly approximate paths:

1. Vehicle faces use bytes `+24..+26` as stored-order RGB values, with neutral
   gray for all-zero faces. The original channel order, mask conversion, and
   lighting are unresolved.
2. The original loader trace confirms that each texture sample indexes a
   palette word. The atlas uses that relationship and displays the first
   three little-endian palette bytes in stored order. A grayscale mode exposes
   sample magnitudes without a channel-order assumption. The atlas does not
   map textures onto vehicle faces because the UV coordinate scale/origin and
   consumer behavior are unknown.

Both preview modes preserve the original raw palette words and sample bytes in
the portable diagnostic object. The fourth palette byte and opaque texture
header word are retained but not rendered. Row order is shown directly; its
original orientation is not known.

## Isolated original-game comparison

Before the controlled comparison, the project runner's headless smoke gate
passed at `analysis/raw/runtime-traces/mcr03/followup/20261101T153756Z-742723/`.
It verified read-only ISO media, private Xvfb/Xauthority, and repository plus
mounted executable/DAT/launcher hashes.

Existing isolated picker captures show `Micro` at
`20261101T135829Z-720630/screen.png` and `Kleinwagen` after one right-arrow
click at `20261101T140149Z-721594/screen.png`. A six-click follow-up at
`20261101T154802Z-745637/screen.png` displays `Meloreas. Die Zukunft ist
jetzt`; the seven-click capture at `20261101T154133Z-743834/screen.png`
displays `Hengst`. Their row-6 and row-7 associations follow the picker step
count and recovered lookup order and remain inferences; process memory was not
read. Both bounded runs ended at their configured timeout (124) after the
screenshots, observed DirectDraw surface creation, and used the hash-verified
mounted files.

The original picker images show small rendered cars with windows and visible
wheels. Native screenshots such as
`analysis/raw/mcr05-default-captures/model-0-variant-0-dat-266.ppm` and
`model-7-variant-0-dat-331.ppm` show the parsed body silhouette and wheel
openings, but do not show equivalent wheel detail or original colors/texture
placement. Camera, scale, and background differ, so only broad silhouette and
proportion comparisons are appropriate. The six-click picker capture is a
representative view of the structurally distinct model-6 family, though its
row association remains inferred. All cited runtime images and native captures
are ignored local artifacts; none are committed.

## Hosted GLX smoke diagnosis

**Observed:** On the pinned Ubuntu 26.04 runner, Mesa `glxinfo -B` reported
GLX 1.4 and OpenGL 4.5 Core through llvmpipe, while the SDL 3.4.2 smoke
window still failed visual selection (`[failed run](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/runs/41325275582)`).
The printed GLX table included RGBA 8/8/8/8, double-buffered, depth-24
configurations.

**Source-backed explanation:** SDL 3.4.2 initializes
`framebuffer_srgb_capable` to `-1` ([SDL video defaults](https://github.com/libsdl-org/SDL/blob/release-3.4.2/src/video/SDL_video.c#L4584-L4633)).
Its X11 GLX backend treats that nonzero default as an sRGB requirement and
adds `GLX_FRAMEBUFFER_SRGB_CAPABLE_ARB=True`; the documented `skip` hint omits
that attribute ([SDL GLX visual selection](https://github.com/libsdl-org/SDL/blob/release-3.4.2/src/video/x11/SDL_x11opengl.c#L537-L549),
[SDL hint reference](https://wiki.libsdl.org/SDL3/SDL_HINT_OPENGL_FORCE_SRGB_FRAMEBUFFER)).
This explains the mismatch between available GLX contexts and SDL's requested
window visual.

**Confirmed by change:** Setting the hint to `skip` before video
initialization cleared the smoke failure; the pinned hosted run then passed
both graphical and graphics-free builds ([passing run](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/runs/41325522488)).
The same renderer change was followed by a local 104-resource batch: 104 draws,
104 visible resources, and 0 failures under llvmpipe.

## Automated tests

The full `dev` configuration passed 17 CTests, including synthetic quad
triangulation, invalid/empty geometry, signed-coordinate/viewer transform,
camera fitting, catalog selection through all 104 map pairs, palette/sample
diagnostics, the real OpenGL smoke draw, and all existing canonical-DAT tests.
The separate graphics-free `core` configuration passed 16 CTests with
`MCR_BUILD_VIEWER=OFF`.

## Remaining fidelity work

- Trace the observed palette-ramp and face-color helpers through DirectDraw
  pixel-format mask setup and final draw calls; establish channel-to-mask
  mapping, selector use, UV reconstruction, transparency, sampling, and native
  lighting in the pinned executable.
- Determine whether wheels are stored in another resource or assembled by a
  separate native path.
- Establish the menu-to-row mapping for rows 2–7; current model-6 and model-7
  picker label associations are inferred from navigation steps.
- Review the diagnostic RGB and palette-byte hypotheses against consumer
  evidence before calling them original rendering behavior.
- Review the documented material, wheel-geometry, and picker-mapping gaps
  before changing the PR from Draft; hosted CI passes on the pinned Ubuntu
  runner.
