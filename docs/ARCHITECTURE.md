---
title: "Architecture Assessment"
summary: "Evidence-supported architecture: canonical reference, implementation boundaries, confirmed constraints, recommended design and fidelity policy. Consult before adding subsystems or platform interfaces."
category: architecture
status: current
tags:
  - architecture
  - design
  - fidelity
---

# Architecture assessment after the first static baseline

> **Current state:** the body was written at the static baseline and has MCR-05
> additions. For the latest integrated state (MCR-06, PR #8 merged as
> `a9e11c5`), read [HANDOFF.md](HANDOFF.md) first. Where "Confirmed constraints",
> "Alternatives and open decisions" or "Next design gate" describe the earlier
> view, the evidence notes govern. For example, MCR-04 static picker-text
> mapping labels rows 0 and 1 (`Micro`, `Kleinwagen`); MCR-05 added the portable
> `mcr_vehicle_render_data` library and the viewer, so a renderable portable
> representation now exists; MCR-05 and MCR-06 traced the vehicle face, palette
> and UV consumers; and the MCR-06 follow-up traced parts of the DirectDraw
> submission path.

This assessment records the architecture after the first static baseline. The Asphalt Duell build confirms a
Win32/DirectDraw/DirectSound platform boundary and a separate 425-entry
`datfile.dat` index. It does not yet establish vehicle simulation, track data,
the full frame-render path, or Direct3D usage. See the
[startup/platform map](../analysis/evidence/STARTUP-AND-PLATFORM.md) and
[datfile specification](../formats/DATFILE.md).

MCR-05 has since added a native SDL3/OpenGL vehicle viewer. It does not claim
to reconstruct the game's complete frame renderer or simulation; see
[ADR-0002](decisions/0002-NATIVE-VEHICLE-RENDERER.md) and the
[MCR-05 evidence note](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md).

## Canonical reference

**Asphalt Duell** is the sole reference build for reconstruction and Linux
porting, pinned by `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The project does not require comparison or compatibility with the eGames Mini
Car Racing edition. Their relationship is unverified; no cross-edition claims
may be inferred from Asphalt Duell findings. See
[ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md).

```text
Application / state processing (candidate)
    |
    +-- Game state / rules (not yet mapped)
    |      +-- Simulation: vehicle state, physics, collision (unknown)
    |      +-- Content model: per-driver vehicle-model IDs mapped; tracks/items unknown
    |
    +-- Content service
    |      +-- Asphalt Duell datfile index reader and bounded catalog
    |      +-- Resource-139 and variable-step record-chain views
    |      +-- MCR-04 vehicle model/variant lookup and bounded mode-payload view
    |
    +-- Platform interfaces
           +-- Window / input / timing / audio adapters
           +-- Replaceable rendering backend
           +-- Native filesystem
```

The portable archive-index parser, resource-139 structural decoder,
variable-step record-chain view, vehicle model/variant lookup,
mode-resource payload view, and renderer-independent vehicle-mesh preparation
are the current reconstructed content readers.
They validate observed payload shapes and preserve unknown fields. The
record-chain view does not rebase pointer values; the mode-resource view does
not load the whole archive or claim game compatibility.

## Implementation boundaries

1. `include/mcr/core/`, `src/core/`: portable game-logic primitives and
   deterministic state transitions, not coupled to platform calls.
2. `src/platform/` (future): window/input/audio/timer adapters; keep graphics
   backend replaceable.
3. `formats/` and future `src/formats/`: safe binary parsers; explicit field
   widths, endian conversions, bounds and version tests.
4. `src/content/` (future): normalized content model, legacy-resource loading
   and eventual mod resolution.
5. `tests/`: compare recovered functions against fixtures, golden traces or
   captured original behavior; distinguish unit from compatibility tests.

## MCR-05 native vehicle viewer

- `mcr_vehicle_render_data` owns source-index validation, deterministic
  triangle/quad preparation, reversible viewer bounds normalization, catalog
  selection, camera math, and byte-preserving material diagnostics. It has no
  SDL, OpenGL, or filesystem dependency.
- `mcr_native_renderer` owns the SDL3 window/context and OpenGL programs,
  vertex/index buffers, and diagnostic palette/texture preview objects.
  Replacement scenes are uploaded before the prior GPU scene is released;
  the renderer destroys GPU objects before destroying its context.
- `mcr_vehicle_viewer` owns local DAT file I/O, resource selection, event
  handling, metadata display, and optional 104-resource validation. The
  parser continues to receive bounded spans and remains independent of the
  filesystem.
- OpenGL 3.3 Core is the selected vehicle-viewer backend. Its current
  diagnostic shader and gallery do not establish the original face-color,
  palette-channel, UV, filtering, or lighting semantics.

## Confirmed constraints

- The game is a 32-bit x86 GUI PE. Its main executable imports DirectDraw,
  DirectInput and DirectSound. The DirectDraw path queries an
  `IDirectDraw4` interface and creates/configures display surfaces.
- The game uses an indexed `datfile.dat` reader with 425 file-relative extents
  in the tested Asphalt Duell build. The table can be decoded without SDL or
  filesystem access.
- A read-only catalog samples each indexed extent with a bounded limit and
  reports metadata without copying payload bytes into the repository.
- REA/Ghidra's `FUN_00417ae0` (RVA `0x17ae0`) cursor sequence is represented by
  a bounded mode-0/mode-1 payload parser. `FUN_0044ee10` maps eight
  per-driver model indices and thirteen variants to IDs 253–356; the selected
  ID is stored in each driver record and reaches the payload parser. This is
  strong static evidence for vehicle-model resources, but no individual car
  names or track IDs are recovered. The portable parser does not render them.
- The DirectDraw path creates 640x480 surfaces, queries surface pixel masks,
  and calls Blt, BltFast and Flip. Entry 139 has a 16-by-32-row packed-color
  consumer and a bounded C++ structure decoder; it converts 5:6:5 source
  values for the selected display format, but its exact resource role remains
  unknown.
- `FUN_0043fd70` (RVA `0x3fd70`) rewrites `count` slots at `+0x08`, then
  walks records from `+0x08 + count * 4` using the dword at each record's
  `+0x0c`. A bounded C++ view validates that chain for 28 local resources
  without changing serialized slots into process pointers. The resources'
  semantic role and the meaning of the step field remain unknown.
- Priority-A resources 218–252 flow through mode-specific consumers and
  coordinate/color transforms. Priority-B resources 158–189 and 120–124 are
  loaded through descriptor and surface operations; an interface/setup role
  is an inference. The MCR-04 path maps vehicle-model resources, while a track,
  checkpoint, collision structure, and vehicle-physics record remain unknown.
- The mode consumers receive a stack descriptor around an 864-byte copy of
  eight 108-byte records from object offset `+0x33a0`; the DAT staging buffer
  is a separate pointer. Initialization, selected-ID population, reset,
  construction, and bulk-update writers for these records are now identified.
  Some setup values come from a fixed executable table. A direct copy from the
  DAT staging area, the records' exact resource origin, and their gameplay
  roles remain unresolved. Their consumers reach static lookup tables,
  per-object tables, trigonometric transforms, strings, and output records;
  see the [MCR-03 trace](../analysis/evidence/MCR-03-RECORD-LINEAGE.md).
- The launcher and game executable are separate. The disc autorun names
  `StartUp.exe`; the launcher calls `CreateProcessA` for `AsphaltDuell.exe`.
- Direct3D interface GUID constants are present but have no Ghidra xrefs in
  the observed image. This does not eliminate all dynamic or indirect use.
- No runtime timing, fixed-step behavior, physics precision, track schema,
  car names, or render operation order is known.

## Recommended design

- Keep format parsing in platform-independent `mcr::formats` code. Pass the
  index/payload spans and archive size explicitly; use fixed-width types,
  bounded arithmetic and caller-owned I/O.
- Preserve an interface between state/game logic and platform services.
  SDL3 is integrated for the MCR-05 viewer's window, input, and events; audio,
  game timing, and game-state services remain future work.
- Keep rendering behind its own interface. OpenGL 3.3 Core is selected for
  the MCR-05 viewer after the DirectDraw/Direct3D audit; this choice does not
  assert that OpenGL matches the original renderer. See ADR-0002.
- Normalize resources after local decoding. Keep the original numeric archive
  ID as source metadata; assign human-readable track/car identities only
  after their payloads are identified.
- Treat deterministic simulation as a goal for the reconstruction, not as an
  observed property of the original. Recover time/update order before fixing a
  compatibility timestep.
- Keep original assets local. A future import/conversion tool should not
  require proprietary bytes in source or CI.

## Alternatives and open decisions

- Direct3D use is not confirmed: the executable has dormant, unreferenced
  Direct3D IID constants but no Direct3D imports or observed interface calls.
  DirectDraw surfaces are confirmed with Blt, BltFast and Flip, though the full
  frame path is not mapped.
- Directly loading some original assets may be possible. One WAVE file is
  signature-validated; entry 139 has an inferred image-like packed-color path,
  but its type and role remain unknown. The variable-step chain has no
  established semantic type. IDs 253–356 are mapped to per-driver vehicle
  model selections, though individual model names and rendering behavior are
  unresolved. Track, checkpoint, and collision data remain unresolved. A
  local conversion stage may be needed for other content.
- No game audio/timing adapter, mod API, or game rules are implemented. The
  vehicle viewer is not a playable native port.

## Next design gate

1. Trace the frame-level DirectDraw path, clipping, palettes and lock behavior;
   continue searching for constructed or indirect Direct3D interfaces.
2. Continue tracing remaining indirect writer and consumer paths; connect the
   108-byte records to individual resource starts and identify track data.
   MCR-04 maps vehicle model IDs but does not yet provide named models or a
   renderable portable vehicle representation.
3. Continue runtime observation only within authorized isolated runs. The
   bounded replay captured the trailer; a follow-up Return reached a driver
   setup panel with a creation dialog, which the user identifies as the
   post-trailer main-menu state. Further menu navigation and gameplay remain
   unverified.
4. Trace the vehicle face-color, palette, UV, texture, and geometry consumers
   beyond the MCR-04 loader path. Use the local MCR-05 viewer as a diagnostic
   comparison tool, not as evidence of original rendering semantics.

## Fidelity policy

Recovered logic and modern interfaces should be separated. Name functions and
fields conservatively; use `unknown_...` where identity is uncertain. For every
algorithm, state original source RVA, input/output observations, test vectors,
and any intended difference from the original. Do not silently "improve" game
rules during the parity stage.

