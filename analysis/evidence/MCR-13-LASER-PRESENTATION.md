---
title: "MCR-13 Laser presentation path"
summary: "Original Laser scene routing and bounded visual comparison against the native projectile marker."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rendering
  - mcr-13
---

# Laser presentation path

## Reference and observation

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
the canonical DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Both hashes were checked locally. The ignored run
`analysis/raw/qa-harness/mcr13-r79-original-laser-visual-d` bought Laser for
player 0 in a two-driver world-41 Deathmatch, then pressed fire over ticks
500–505. The captured projectile state shows two ID-4 shots at tick 504 and
through tick 520. The full-screen original captures at ticks 510 and 520
show two green streaks ahead of the shooter. The earlier native single-player Laser
fixture showed two white point markers. The player layouts and camera views are
different, so this is an appearance observation, not a pixel-aligned test.

To recapture the original when the local game data and readiness references are
available (the runner uses its isolated headless mode):

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name laser-visual-repeat --drivers 2 --buy weapon:1 --model 0 \
  --world 41 --p0-key 500:506:0x40 --end-tick 570 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=520 \
  --keep-frames --iso /mnt/asphalt
```

The native evidence can be recaptured with:

```sh
MCR_QA_EVIDENCE_TICKS=400,410,420,440 xvfb-run -a \
  python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --laser-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/laser-visual-native-repeat --timeout 120
```

## Static scene path

`FUN_00411e10` (RVA `0x11e10`) is a projectile scene-record producer: its
loop reads the projectile count from manager `+0x60b8` at `0x411e1e`, uses
48-byte records starting at `+0x2f8`, reads the weapon ID at `0x411e35`, and
selects a 20-byte weapon presentation descriptor at manager `+0x230`. The
descriptor subtype at `+0x234` selects the switch at `0x411e3f..0x411e4f`.
The original tick-510 manager snapshot has Laser ID 4's descriptor resource
ID `0xffff`, subtype 4, and subtype parameter byte 0. The same snapshot has
shot trail byte `+0x2c` equal to `0xfe` for both shots. Thus the Laser shots
in this capture do not enter either trail allocation/update branch at
`0x411a08..0x411ad8`: those branches require a nonnegative trail byte or
exactly `0xff`. The earlier suggestion that the Laser's visible streaks were
created by that trail branch was incorrect.

Subtype 4 takes `0x4120b0`, appends a scene record at `scene+0xd024`, and
writes its position pointer, layer, two direction-derived angles, and descriptor
parameter byte (`0x4120ed..0x412155`). The scene renderer's type-4 branch
at `0x42440a..0x4244ce` configures `FUN_00438760`, calls the visibility test
`FUN_00437e10`, and draws via `FUN_00437e70`. Its initializer
`FUN_00437ae0` includes the packed color `0x00ff00` at `0x437b24`, and
initializes four local vertices using coordinates `+17`, `-17`, `+4` and `-4`
at `0x437bba..0x437bfd`. The raw color and vertex constants are static
observations; their complete transform, color selection, blending, depth and
occlusion behavior still need tracing. The association of the green streaks
with this subtype-4 path is supported by the captured active ID and original
scene routing; the renderer was not separately disabled or instrumented to
isolate its contribution.

## Native and remaining work

The viewer now preserves the shot's weapon ID and renders ID 4 using
`draw_approximate_laser` (`src/render/fun_projectile_visual.cpp`). It projects
an oriented, green streak using the original initializer's local coordinate
constants and the existing race camera. Its conversion of those coordinates to
world units, width tuning, opaque raster, color gradient and draw order are
approximations; it does not port `FUN_00437e70` or implement original visibility
and occlusion. Other weapons still use the temporary white 3-by-3 marker.
The headless `vehicle-render-data` test checks visible direction-dependent
output and rejection of invalid inputs. The isolated native frontend Laser
fixture captures ticks 400, 410, 420 and 440 with the command above, and the
PR shows an original/native appearance comparison; their player layouts and
viewport positions still differ. Full pixel parity, movement on slopes, depth
and effect interaction remain unverified.

Recover the original type-4 transform and draw pipeline and compare equivalent
original/native combat states and viewports before claiming visual parity.
Other weapon subtypes and particle paths remain separately unresolved.
Screenshots and original traces stay in ignored local storage; the PR embeds
GitHub-hosted attachments.
