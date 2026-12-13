---
title: "MCR-15 native window lifecycle investigation"
summary: "Checks native window identity across frontend and race renderer handoffs and records the remaining platform verification gap."
category: evidence
status: current
tags:
  - championship
  - frontend
  - rendering
---

# MCR-15 native window lifecycle investigation

## Current path

`run_native_frontend` creates one SDL window and retains its owning smart
pointer for the entire application loop. The frontend creates its SDL renderer
while the window is hidden and retains that renderer for the application
lifetime. Each `Menu` owns its screen-specific textures and state. The race
creates and destroys an SDL OpenGL context on the borrowed window while the
menu renderer stays alive.

The original Time Trial transition change is commit
`5346a6af5516d5380384b66034c0ec205ebac7f6` (PR #21). It moved SDL video and
window ownership outside the menu loop and passed the existing window into the
race viewer. Current `native_renderer_smoke_test` checks the renderer/context
handoff.

## Reproduced cause and fix

SDL3 documents that renderer creation may recreate a window when it needs a
graphics-API-compatible surface. This was reproduced under Xvfb. With the
original lifecycle, X11 native window IDs changed during initial renderer
creation and again when the menu renderer was recreated after the race, even
though the SDL window ID and pointer stayed constant. The application now
creates the window hidden, creates its renderer, then shows the window. It
keeps the renderer alive across every menu and race visit. The window also
supports user resizing and retains its letterboxed 640x480 logical
presentation.

The renderer smoke test checks the X11 window number or Wayland `wl_surface`
pointer, when SDL exposes them, after the renderer is shown, through race GL
context creation/destruction, and after frontend rendering resumes. It also
checks the SDL window ID and object pointer.

## Verification

The `dev` and `core` presets both configured and built successfully with
`nice -n 15` and `-j2`. The dev build was already up to date.
Renderer smoke passed with these commands:

```sh
xvfb-run -a env SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEO_FORCE_EGL=0 build/dev/mcr_native_renderer_smoke_tests
xvfb-run -a env SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEO_FORCE_EGL=1 build/dev/mcr_native_renderer_smoke_tests
xvfb-run -a env SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEO_FORCE_EGL=0 build/dev/mcr_native_renderer_smoke_tests
```

All three runs retained the same X11 window number through the tested
transition. The smoke also resized the renderer to 780x500 and verified that a
window-center mouse event maps back to logical center (320,240). SDL reported
OpenGL 4.6 with Mesa llvmpipe. The dev CTest run completed with 243 tests
registered: 152 passed, 91 skipped, and none failed. Canonical DAT asset
validation passed, including the MSD intro validation. The core CTest run
completed with 235 tests registered: 145 passed, 90 skipped, and none failed;
the core preset disables the MSD asset test. Capture and oracle skips reflect
missing local reference captures or DAT inputs. The docs checker also passed.

### Release application checks

On the subsequent release executable SHA-256
`5926d04327f77577fbe8b8b3dfe96d86132129ef23436b67b2676660f97e017e`
the optional `MCR_WINDOW_TRACE=1` records in
`analysis/raw/mcr15/window-{native,versus,fun}.log` showed SDL ID 2,
display 1, position (0,0), size 640×480 and flags 1570 at each handoff.
The following are separate processes. Window IDs can repeat between servers.

| Isolated frontend runner | Tested transition | X11 ID throughout |
| --- | --- | --- |
| Time Trial | Cancel and re-enter twice | 2097210 |
| Versus | Easy with seven CPUs, cancel, results, relaunch | 4194362 |
| Fun | Deathmatch, Capture and Keep on DAT 41 | 4194362 in each run |

Reproduce each command on a fresh virtual display. The recorded runs used
a wrapper to tee the game output into the private logs.

```sh
game=build/release/mini-car-racing
export MCR_WINDOW_TRACE=1
xvfb-run -a -s '-screen 0 640x480x24 -nolisten tcp' python3 analysis/scripts/mcr-native-frontend-smoke.py --exe "$game"
xvfb-run -a -s '-screen 0 640x480x24 -nolisten tcp' python3 analysis/scripts/mcr-versus-frontend-smoke.py analysis/raw/mcr15/versus-fresh --computers 7 --exe "$game"
xvfb-run -a -s '-screen 0 640x480x24 -nolisten tcp' python3 analysis/scripts/mcr-fun-frontend-smoke.py --track-count 1 --exe "$game"
```

See [Championship desktop coverage](MCR-15-SMOKE.md) for both offline
selectors. Xvfb cannot establish physical multi-monitor placement, compositor
focus behavior or fullscreen transitions. The native window is windowed by
default. No Weston executable was available for Wayland verification.
