---
title: "MCR-15 Championship viewport rendering"
summary: "Adds one shared-window race view per active local Championship driver, with independent row cameras, vehicle scenes and HUD state. The pinned jump table selects three layouts for one to four local seats."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - local-multiplayer
  - rendering
  - evidence
---

# MCR-15 Championship viewport rendering

## Evidence scope

The canonical executable remains Asphalt Duell SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
This implementation uses the participant-to-camera ownership path recorded in
[MCR-15 local Championship evidence](MCR-15-LOCAL.md#split-viewport-ownership).
The prior two-player Fun scene comparison records separate 640x220 views and
the status area at the bottom of the 640x480 frame in
[MCR-13 full-frame viewport evidence](MCR-13-FULLFRAME-VIEWPORT.md). No new
original runtime capture or native visual comparison was performed for this
implementation.

## Original rectangles

Observed in the pinned executable, image base `0x400000`. The setup call at
`0x42205a` reaches RVA `0x1ed10`. It decrements the count at coordinator
`+0x41000`, rejects unsigned indices above three and dispatches through
`0x41efcc`. The four little-endian addresses are `0x41ed32`, `0x41ed7a`,
`0x41edec`, `0x41edec`. The rectangle writer at RVA `0x416b0` copies
four dwords to renderer `+0x378 + 16*ordinal` and resets the previous
raster origins. Bounds below include the last column and row.

| Seats | Rectangle calls | World bounds in ordinal order |
| --- | --- | --- |
| 1 | `0x41ed5c` | (0,0)–(639,459) |
| 2 | `0x41eda8`, `0x41edd8` | (0,20)–(639,239), (0,240)–(639,459) |
| 3 or 4 | `0x41ee1b`, `0x41ee50`, `0x41ee84`, `0x41eeb4` | X 0–319 then 320–639 in each of the same two row ranges |

The second quadrant reuses the top coordinate written to the stack at
`0x41ee29`. The split paths publish width 640 or 320 and height 220 at
`+0x41068/+0x4106c`. The camera uses those dimensions at `0x42166d`
and `0x4216b4`. With three seats setup still writes all four rectangles.
The camera loop visits only mapped participants.

```sh
exe=original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x41ed10 --stop-address=0x41efcc "$exe"
objdump -s --start-address=0x41efcc --stop-address=0x41efdc "$exe"
objdump -d -M intel --start-address=0x4416b0 --stop-address=0x441701 "$exe"
```

## Implementation

`DriveScene` now renders every active local Championship row into its own
camera state and output rectangle. The selected participant row supplies the
vehicle mesh, projected car pose, course raster camera, nearby vehicles,
pickup and projectile projection, rank, lap, health, warning timers and
equipment counters. The row comes from `ChampionshipLocalInputMap`, so a
remaining local player continues to use its participant row after earlier
players are eliminated.

An early native build put status strips after both worlds, shifting the
upper world up 20 rows. It also squeezed a full 640-column scene into each
320-column target. Native now preserves rows 20–239 and 240–459, with status
strips at the outer edges. For narrow views the central 320 columns of the
scratch scene are sampled before composing the HUD. This preserves the
world's pixel aspect. The HUD still uses a scaled full-width strip and
overlay. Exact HUD layout and unused quadrant content need comparison.

The eight decoded participant scenes stay in the prepared renderer roster.
Each Championship viewport projects its local participant through that roster
alongside the remaining active drivers; the required primary renderer scene is
hidden while this shared path draws the cars. This keeps the participant-to-
scene row mapping stable between views.

The one-player view remains full-frame. A single surviving
human at a nonzero race row also receives a full-frame view following that
row.

Relevant source paths are `include/mcr/app/championship_viewports.hpp`,
`include/mcr/render/native_renderer.hpp`, `src/render/native_renderer.cpp`,
`src/render/native/scanline_pass.cpp`, `src/app/race/callbacks/versus.cpp`,
`src/app/race/scene/frame.cpp`, `src/app/race/scene/other_cars.cpp`,
`src/app/race/scene/compositor.cpp`, `src/app/race/scene/hud.cpp` and
`src/app/race/scene/presentation.cpp`.

## Verification and limits

The asset-free viewport ownership and layout test is
`tests/championship/viewports_test.cpp`. It checks the two-view dimensions,
preserves nonzero participant rows after elimination, and checks both quadrant
layouts and the entire 320-column world crop. It passed with:

```sh
c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude \
  tests/championship/viewports_test.cpp -o /tmp/mcr15-viewports-test
/tmp/mcr15-viewports-test
```

The [desktop runs](MCR-15-SMOKE.md) exercise the native shared-window
path with one through four local players. They establish input separation
and window continuity. Camera ownership after elimination and the larger
grid layouts still need a comparison against original Championship frames.

### Decompiler cross-check

REA with Ghidra 12.2, batch
`ev_a51572475f7c5d79ad8e5f70961f9217a69585a09960e8ae3f73171e73b265bd`,
independently recovered the shared three/four branch, rectangle writer
and HUD dispatch. Private export `analysis/raw/mcr15/rea-views.json`.
At `0x43c39f..0x43c3c6` the HUD's count-three branch calls
`0x441e90` with (320,240)–(639,479) and zero. This is consistent
with a clear of the unused quadrant. It does not establish its later
contents. The rectangle values above come from the x86 instructions.
