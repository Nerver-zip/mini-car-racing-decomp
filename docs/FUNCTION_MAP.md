---
title: "Function Reconstruction Map"
summary: "Lightweight table of original Asphalt Duell functions that existing evidence has already investigated, with RVA, recovered role, C++ counterpart, implementation status and fidelity status. Consult it before analyzing or reimplementing a function; update it when a milestone changes a row."
category: tracking
status: current
tags:
  - functions
  - reconstruction
  - fidelity
---

# Function reconstruction map

This map is an index, not an inventory of the executable. It lists only
functions that existing evidence in this repository already investigated.
Absence from the table means "not investigated", not "not important". Ghidra's
function list is not a complete accounting of the game's behavior.

**Reference binary:** `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, image base
`0x400000`. RVA = virtual address − `0x400000`. Names are Ghidra defaults
(`FUN_<address>`); no semantic names are invented. Do not reuse a row for any
other binary hash.

## Status vocabulary

Implementation status and fidelity status are tracked separately. An
implemented function is not thereby behaviorally equivalent.

| Implementation status | Meaning |
| --- | --- |
| `IDENTIFIED` | Address and rough role seen in evidence; behavior not worked out. |
| `ANALYZED` | Behavior (partly) documented in an evidence report; no C++ counterpart. |
| `PARTIALLY_IMPLEMENTED` | C++ reproduces some documented behavior; the rest is listed under limitations. |
| `IMPLEMENTED` | C++ reproduces all documented behavior of the routine. |
| `UNRESOLVED` | Role or semantics are open questions. |

| Fidelity status | Meaning |
| --- | --- |
| `NONE` | No comparison against the original beyond reading the disassembly. |
| `BEHAVIOR_VERIFIED` | Outputs compared with traced or captured original values for the stated cases only (see [COMPARISON.md](COMPARISON.md) level 3 or higher). |

A pipeline or unit test passing is not `BEHAVIOR_VERIFIED`. Use the scope
column to say which cases were compared.

## Investigated functions

Evidence column: `A` = [MCR-06 vehicle appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md),
`H` = [MCR-06 handoff](MCR-06-HANDOFF.md), `P` = [mesh payload specification](../formats/ASPHALT-DUELL-MESH-PAYLOAD.md),
`V` = [visibility specification](../formats/ASPHALT-DUELL-VISIBILITY-MAP.md),
`M5` = [MCR-05 renderer evidence](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md).
Search the cited document for the `FUN_` name for the detailed trace.

| Function (RVA) | Recovered responsibility | Impl. status | C++ counterpart | Fidelity | Known limitations | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| `FUN_00417ae0` (`0x17ae0`) | Loads vertices, 32-byte face records, palettes, indexed textures and per-face group bytes from a mode resource. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_mesh_payload.hpp`, `src/render/vehicle_mesh.cpp` | `BEHAVIOR_VERIFIED` for the 104 catalog resources' structural fields and the sampled live-geometry comparisons | Parser is structural, not a complete decoder; picker vertex-buffer lifecycle discrepancy open. | P, A |
| `FUN_004142e0` (`0x142e0`) | Textured edge/span walker with packed U/V stepping and per-texel indexed address expression. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_scanline.hpp`, `src/render/native_scanline.cpp`, `vehicle_mesh.cpp` (address rule) | `NONE` against full original frames | Lighting, quad coverage and final pixels not compared; address rule uses U/256, V/64 texel units. | A, H |
| `FUN_00413e40` (`0x13e40`) | Visible-face dispatch; signed face selector and prepared color word choose the texture path. | `PARTIALLY_IMPLEMENTED` | `src/render/vehicle_mesh.cpp` (selector handling) | `NONE` | Only the selector semantics documented in evidence are reproduced. | A |
| `FUN_004153d0` (`0x153d0`) | 32-level palette ramp used by the textured path. | `ANALYZED` | none | `NONE` | No C++ counterpart; viewer converts palettes through its own diagnostic helpers. | H, A |
| `FUN_00414d00` (`0x14d00`) | Resolve of the picker sample buffer (traced 2×2 resolve; one-axis packed-pair branch for mode 1). | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/material_diagnostic.hpp` | `BEHAVIOR_VERIFIED` only for the traced branches in the single observed RGB565 display mode | Other display formats unverified. | A, H |
| `FUN_00440fd0` (`0x40fd0`) | Extracts DirectDraw RGB mask shifts at runtime. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/material_diagnostic.hpp` | `NONE` beyond one Wine 640×480×16 run (masks `f800/07e0/001f`) | Single observed mode. | A |
| `FUN_00413a60` (`0x13a60`) | Fixed-point projection of vertices to screen X/Z (16.16) using signed 8.8 matrix coefficients. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_projection.hpp`, `src/render/native_projection.cpp` | `NONE` against full frames | Only the mode-2 body/wheel-group-zero portion is reproduced; runtime picker offsets unknown. | A |
| `FUN_004156c0` (`0x156c0`) | Mode-2 viewport placement and clipping. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_projection.hpp` | `NONE` | Viewer supplies centered offsets, not captured runtime values. | A |
| `FUN_00416470` (`0x16470`) | Builds per-part matrices; selects wheel axle offsets and reflection; applies steering (`+0x284`) and spin (`+0x288`). | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/orbit_camera.hpp`, `src/render/vehicle_mesh.cpp` | `NONE` | Live angle values not sampled; nonzero-angle projection unverified. | A, H |
| `FUN_004255d0` (`0x255d0`) | Converts float matrix coefficients to signed 8.8 (×256, +0.5, truncate toward zero via `FUN_00451f30`). | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/orbit_camera.hpp`, `src/render/orbit_camera.cpp` | `NONE` beyond documented picker-matrix checks | Coefficient inputs for the picker are viewer-chosen. | A |
| `FUN_00415d20` (`0x15d20`) / `FUN_00415ec0` (`0x15ec0`) | Mode-1 wheel generation (64 vertices, 52 faces) and cap UV writing over the 64×16 descriptor. | `PARTIALLY_IMPLEMENTED` | `src/render/vehicle_mesh.cpp`, `src/render/pinned_wheel_texture.cpp` | `BEHAVIOR_VERIFIED` for generated geometry in started-race samples (within one coordinate unit) | Live wheel angles and exact raster parity open. | A, H |
| `FUN_0044c0c0` (`0x4c0c0`) | Expands the course visibility grid into row-runs. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_visibility_runs.hpp`, `src/render/native_visibility_runs.cpp` | `BEHAVIOR_VERIFIED` for sampled output rows replayed against three tested courses' grids | Native flag/suppression semantics unknown; viewer does not apply the mask (`NOT_APPLIED`). | V, A, H |
| `FUN_00423c50` (`0x23c50`) | Fills steering/spin fields from angle bytes in both type-0 render queues. | `ANALYZED` | none | `NONE` | Not implemented. | A, H |
| `FUN_00424a70` (`0x24a70`) | Extracts per-face component-group byte (object `+0x4c`). | `ANALYZED` | metadata only (reported by the viewer) | `NONE` | Consumed only as diagnostic metadata. | A |

## How to update

- Add or change a row in the same PR that adds the evidence or code. One row
  per function (or tightly coupled pair); do not paste traces here.
- Link the evidence document and, where possible, the test that exercises the
  C++ counterpart. Name the exact cases compared when marking
  `BEHAVIOR_VERIFIED`.
- Record unimplemented portions of a routine under *Known limitations*; a
  half-reconstructed function is `PARTIALLY_IMPLEMENTED`.
- Never promote a row on the strength of Ghidra pseudocode alone. Follow the
  rules in [WORKFLOW.md](WORKFLOW.md#low-level-reconstruction-rules).
- Do not add coverage percentages.
