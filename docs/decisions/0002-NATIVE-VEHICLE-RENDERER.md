---
title: "ADR-0002: SDL3 and OpenGL for the Native Vehicle Viewer"
summary: "Accepted decision to use SDL3 and OpenGL 3.3 Core for the viewer, keeping portable data preparation separate from the graphics backend."
category: decision
status: current
tags:
  - adr
  - rendering
  - sdl3
---

# ADR-0002 — SDL3 and OpenGL for the native vehicle viewer

- **Status:** Accepted
- **Date:** 2026-11-01
- **Decision owner:** Project maintainer

## Context

MCR-04 provides a portable DAT index reader, the verified 8-by-13 resource
map, and a bounded mode-resource parser. In the canonical executable
(`AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
`FUN_00417ae0` (RVA `0x17ae0`) parses vertices, faces, palettes, and texture
samples. Focused MCR-05 Ghidra analysis confirms that texture sample bytes
index four-byte palette entries, that a helper builds a 32-step packed color
ramp, and that the loader reduces face-color components to channel bit widths.
The final DirectDraw face/texture submission, channel-to-mask mapping, and UV
sampling behavior remain unresolved. Existing platform evidence confirms
DirectDraw surface creation and presentation operations; it has not
established a Direct3D render path. See the
[MCR-04 evidence](../../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md)
and the [MCR-05 renderer evidence](../../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md).

## Decision

1. Use **SDL3** for native window creation, OpenGL context management, resize
   events, keyboard input, mouse input, and presentation.
2. Use **OpenGL 3.3 Core** for indexed buffers, vertex and fragment shaders,
   depth testing, diagnostic lighting, and palette-index texture previews.
   Keep the rendering API behind `mcr_native_renderer`; the portable mesh
   preparation and camera code remain independent of SDL and OpenGL.
3. Require SDL 3.2 or newer and an OpenGL 3.3-capable driver. Use system
   development packages through CMake `find_package`; local configuration
   does not install packages or download third-party source. Set
   `MCR_BUILD_VIEWER=OFF` or use the `core` preset to build tools and tests
   without graphics dependencies.
4. Keep GPU buffers and textures in an owned scene object. Build replacement
   GPU resources before swapping scenes; destroy them while the SDL OpenGL
   context is still current.
5. Use the confirmed sample-to-palette index relationship in the atlas, while
   keeping palette channel display, face-color shading, UV interpretation,
   texture-row orientation, and sampling behavior diagnostic until their
   native consumers are verified. Preserve raw fields and report the limits
   in the viewer and catalog output.

## Rationale

SDL3 is the project's provisional platform layer and directly provides the
window, input, event, and OpenGL context services needed here. Its OpenGL
context API is available from SDL 3.2.0 onward ([SDL3 context API](https://wiki.libsdl.org/SDL3/SDL_GL_CreateContext),
[SDL3 context attributes](https://wiki.libsdl.org/SDL3/SDL_GL_SetAttribute)).
OpenGL 3.3 Core provides a small, established programmable 3D path for the
viewer and can run through Mesa software rendering in the isolated Xvfb test.
The observed DirectDraw calls are useful historical context, but a 2D SDL
renderer would not meet the indexed 3D mesh, depth, and shader requirements.
SDL_GPU or Vulkan would add a second shader/pipeline setup without improving
the evidence needed for this milestone.

The Linux CI workflow pins Ubuntu 26.04 and SDL's development package to
`3.4.2+ds-1ubuntu1` ([Ubuntu package record](https://packages.ubuntu.com/resolute/libsdl3-dev)).
It installs Mesa's DRI driver and GLX vendor library, plus the Xorg GLX server
module, explicitly for the Xvfb-backed smoke test. The local development host
was tested with SDL 3.4.18, OpenGL 4.6, and Mesa llvmpipe. CMake checks the
minimum API versions rather than hiding missing system dependencies behind
automatic downloads.
The diagnostic renderer does not request an sRGB framebuffer visual, so
software and headless GLX implementations can choose a compatible format
([SDL hint reference](https://wiki.libsdl.org/SDL3/SDL_HINT_OPENGL_FORCE_SRGB_FRAMEBUFFER)).

## Consequences

- Core decoding, mesh preparation, catalog selection, and camera fitting can
  be built and tested without a display server or SDL3.
- The real renderer can be tested with Mesa software OpenGL under Xvfb; the
  test checks a created context and rendered pixel/depth coverage.
- GPU meshes expand source faces for per-face diagnostic colors, while the
  CPU-side `VehicleMesh` retains original integer vertices and indexed faces.
- This decision establishes a reusable native viewer backend. It does not
  establish compatibility with the original DirectDraw renderer or prove
  original-game color, UV, lighting, or texture semantics.
