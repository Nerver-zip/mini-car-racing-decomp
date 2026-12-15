---
title: "MCR-15 native window lifecycle investigation"
summary: "Checks X11 and Wayland identity across frontend and race handoffs, including failure recovery, focus and fullscreen on two virtual outputs."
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
checks the SDL window ID and object pointer. The application trace also
records the SDL renderer address at each race handoff. The checker accepts
older traces that recorded only the renderer name. When the address is
present, the checker requires it throughout and rejects any change even if
the renderer name stays the same.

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
selectors. The native window is windowed by default.

### Two virtual Wayland outputs

The [desktop protocol](../../docs/QA-HARNESS.md#two-output-window-check)
uses a private Sway 1.12 session, with Xwayland disabled. It places
1280×720 and 1440×900 outputs side by side. The compositor moves the
application to the other output and resizes it to 800×540 before the
first launch. The check takes a new placement baseline after each
explicit fullscreen change. The process must keep keyboard focus, one
visible container, its chosen output and the baseline rectangle at
each sampled handoff. Compositor screenshots must contain image detail.

Run `20261213T204224.804383Z` used release SHA-256
`18f937a3a936419bb7d64eeba176856b72dd6437ef301a566a9adb3b95a64a32`.
Each row is a separate process. Container IDs below come from Sway.
SDL ID 5, the native `wl_surface` and `xdg_toplevel` pointers and
the frontend renderer stayed constant within each row.

| Route | Container | Chosen output | Windowed origin | Launch attempts |
| --- | ---: | --- | --- | ---: |
| Time Trial | 7 | HEADLESS-1 | 240,90 | 7 |
| Versus | 8 | HEADLESS-2 | 1600,180 | 7 |
| Deathmatch | 9 | HEADLESS-1 | 240,90 | 7 |
| Capture | 10 | HEADLESS-2 | 1600,180 | 7 |
| Keep | 11 | HEADLESS-1 | 240,90 | 7 |
| Single Player Championship | 12 | HEADLESS-2 | 1600,180 | 7 |
| Four-player Championship | 13 | HEADLESS-1 | 240,90 | 7 |

Each first launch deliberately requested a missing private input file.
After return to the caller the harness supplied that file, retried,
paused, resumed and cancelled five races, alternating windowed and
fullscreen. The last race received a compositor close request and each
process exited successfully. The [trace checker](../qa_harness/window_trace.py)
requires one show and one final destruction, paired race GL context
events and no replacement visible window. All 49 attempts passed.
Negative controls reject an extra show, hidden window during handoff,
changed surface or toplevel, mismatched context and missing return.

Earlier release runs `20261213T195920.565017Z` (four rounds without a
failed start) and `20261213T195729.734487Z` (one round plus recovery)
also passed all seven routes. The native race finish and long-session
evidence is separate from this cancellation and re-entry test.

### Mixed output scaling

Private Sway run `20261215T003041.794667Z` used `--mixed-scale --rounds 2
--failed-launch` with release SHA-256
`2fc964bc5944427b4062e982391c50bbc3d8c44fcbad9a08743c7cbccdc577ec`.
The compositor confirmed scales 1 and 1.5. The 150% output measured
960×600 in logical coordinates. Versus, Capture and Single Player
Championship exercised their handoffs on that output. The other four
routes exercised the 100% output. All 28 attempts preserved window
identity and the expected output, geometry and focus at sampled handoffs.
These attempts include seven failed launches with successful recovery,
tested windowed and fullscreen returns, and seven closes during a race.
Physical display placement, hardware presentation and other compositors'
focus policies remain manual checks.

### Releasing a key while switching away

On a private Wayland compositor, holding Return and switching to an empty
workspace activated the Time Trial pause dialog's focused button on dev build
`0440056fa934399cb36b9d354b6ef3357fff57e215e1ffc6797da92421252e2a`.
The same sequence on the main menu activated Quit and exited the app. The
probe used `wtype -P Return -s 2000 -p Return` and moved focus with
`swaymsg workspace number 97` while Return was held.

The focus-loss handler cancels pending button presses and pointer drags.
Release handling also checks the window's current keyboard focus so a release
delivered during a focus transfer cannot complete the press. The pause dialog
keeps keyboard and mouse presses independent. The navigation test covers
both press sources, cancellation and the next fresh press.

Dev build `59e0559d7526f446b1c8048d20108f922328d5ea8220c2255d1a947560467455`
stayed in the pause dialog and at the main menu in the two corresponding
private Wayland runs. Restoring focus and pressing Return again activated the
expected button in each case.

The same build passed three checks on private X11. XTEST held Return in
the main menu and in the Time Trial pause dialog, and held the left mouse
button on Quit in a third run. In each run the harness moved focus to the
Xvfb root before releasing the input. It observed SDL's focus-loss event,
zero button activations during the transfer, the same XID after restoring
focus, and one activation on a fresh press.

### Review build confirmation

On release SHA-256
`611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`,
private Sway run `20261214T113039.960341Z` repeated the seven rows
above. All seven process reports named that executable, recorded seven
launch attempts and confirmed recovery. Each retained its own native
identifiers for all 49 attempts in aggregate. A preliminary session
could not load the private compositor library and stopped before
starting the game. The successful run used the local Sway launcher.

Separate Xvfb runs of the three commands above recorded renderer creation,
race entry and return on the same SDL ID 2 in each process. Time Trial
kept XID 2097210 through two races. Versus kept XID 4194362 through
two races. Deathmatch, Capture and Keep each used XID 4194362 for one
race per process. Window IDs can be reused across virtual displays.
The [normal Championship checks](MCR-15-SMOKE.md) use the same build.
These checks leave physical output placement and desktop focus policy
on the owner's compositor open.

The dev executable with SHA-256
`f24e781e93027faea87eed6aafeff50020651b25caa29a59d58ee0fb2f9e4e61`
passed all seven routes again in private Sway run
`20261214T152736.496653Z`. The check used two rounds and `--failed-launch`.
Each route recovered from the failed launch, returned from a windowed and
a fullscreen race, and exited cleanly when closed during the last race.
All 28 attempts kept each route's native surface and toplevel. The two
virtual outputs both received tested routes.

After adding renderer address logging, private run
`20261214T153114.892941Z` used dev SHA-256
`07f26f4845901bf39a074af8b8788341f94888f3122326d865aaa082bbb1f380`.
Four-player Championship kept one renderer address in all seven trace
records across the failed launch, a windowed race and a close during the
last race. Replacing one address in the saved trace while keeping the
renderer name caused the checker to reject it.

### Full season on X11

The `season73-single/single-new` replay completed all 80 races on Xvfb
using release SHA-256
`d33ac3b7a486286289c7a4897be7decbee63c25e76cf1d552d2b8d8d2ebf05b4`.
The X server reported only XID `0x40003a` in all 74,306 samples over
4,032 seconds. The application trace paired all 80 GL context creations
with their destruction and reported SDL window ID 2 at all handoffs.
The run checked 640 ordered result rows and seven promotion saves. It
returned to the frontend after presenting 2,079 ending frames, with zero
reported drops. It used recorded keyboard input, a disposable profile
and dummy audio on one virtual display. This trace predates the renderer
address field.

### Cleanup on a desktop test timeout

Killing only the `xvfb-run` wrapper during a disposable test left its worker,
X server socket and Xauthority file behind. The Championship desktop runner
now starts a separate process group with a per-run temporary directory. The
timeout sent to a test worker that ignored `SIGTERM` stopped the worker and
removed both the socket and the authority directory. A normal
`--probe-xvfb` run still observed an empty private root and captured the
expected 640×480 image. A forced timeout on the native `local-3` route
reported timeout status 124 after the game had started. A check of the
private display socket and process table found neither the X server socket
nor the game using the disposable profile after the runner returned.
