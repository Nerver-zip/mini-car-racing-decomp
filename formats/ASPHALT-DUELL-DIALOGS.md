---
title: "Asphalt Duell Frontend Dialog Templates"
summary: "RT_DIALOG templates, caption table and control drawing rules that define the English frontend layout, with native screen status."
category: specification
status: current
tags:
  - format
  - frontend
  - pe-resource
---

# Asphalt Duell frontend dialog templates

## Scope and confidence

- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
  archive SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Observed: 33 `RT_DIALOG` (type 5) resources, language 1031. Coordinates are
  screen pixels, not dialog units. 640x480 templates sit at the origin; smaller
  ones are centred.
- Observed: captions shown in English come from a table in `.data` of 12-byte
  records `{u32 id, char* english, char* german}` (252 records; the record at
  VA offset `0x69BD8` of the file belongs to it).
- The template caption text is a placeholder or German; control ids select the
  English string.
- Print both from a local executable with
  `python3 analysis/scripts/dump_frontend_dialogs.py <exe> --strings`.
  No proprietary data is committed.

## Drawing rules

Fitted to cached English captures in RGB565 (black copy at +2,+2 unless noted;
all rules are observations unless a routine is named).

| Rule | Detail |
| --- | --- |
| Caption | `x = left + (w - textwidth) / 2 - 2`, `y = top + (h - lineheight) / 2`, white. Text wider than its control: `x = left + floor((w - textwidth) / 2) - 4`. |
| Small caption | Static style low byte `0x0C` uses `CGSYSTEMFONT6`. |
| Plate | Static with `SS_NOTIFY` (`0x100`): RGB565 channels `>> 2` over the rectangle. Over an over-long caption it spans text origin to width + 5. |
| Black box | Static with `0x1300` style bits: black fill of `(w+1) x (h+1)`, caption without shadow. |
| Panel | Static with `SS_SUNKEN` (`0x1000`) and no text: panel tint plus DAT 114 frame. |
| Frame strips | Source position `i / (extent - 10) * length` in double precision, truncated. |
| Left window | DAT 110, y 72..447; widths: main 185, drivers 181, name editor 185, picker 203, options 205, multiplayer 187, controls 551. |
| Push button | DAT 111 (focused 113), 112x23 stretched. Disabled: draw, then plate. |
| Check/radio | Button plus DAT 118 state at (+6,+6). |
| 57x31 button | DAT 120 (pressed 121). Focused: caption +1,+1 with a 1-pixel shadow. |
| Garage tab | DAT 122 (selected 123), unstretched; focused as above. |
| Text field / combo | DAT 115, text at (+24,+4) without shadow; combo arrow DAT 119 keyed on black at (+5,+5). |
| Slider | DAT 116 track (25 rows even in a 20-pixel control), DAT 117 handle at `x + 23 + offset`; offset is `(w - 48) * v / max` (max 255 for volume). |
| Driver list | Frame, 16-pixel rows from `top + 5`, highlight `0xA000`, separators `0x4208`, text at `x + 12`. |
| Equipment icons | 16x16 `AR` frames DAT 230/231/232; weapon order bytes `4,0,3,2,8,6,5,1,7`; unavailable cells shifted `>> 3`. |
| Car gauges | `FUN_00440080` (`0x40080`): filled width `value / max * w + 0.5`; red-yellow-green by `(value - min) / (max - min)`. |
| Equipment table | `FUN_0044f380` (`0x4f380`): `[8 models][3 categories][9]` bytes. Prices `FUN_0044f770`, front mounts `FUN_0044f730`. |
| Garage | Blueprint DAT 182 + model, slot frame DAT 181 at (-2,-2), level bar DAT 180 at (0,+50), items are frames of DAT 158..178 (focused-control counter modulo frame count, frame 0 until focused; [animation](../analysis/evidence/FRONTEND-ANIMATION.md)); unavailable list items shifted R1 G2 B2. |
| Garage slots | Front slots by mount count; back and Extra (`0x468`) always; Special (`0x466`) only when the car can mount Ram-Booster or Active armor, drawn without a level bar. |
| Swap buttons | DAT 124 (16x20), black transparent, drawn at the control origin (59,153) and (59,217); one fewer than the front mounts. |
| Game-menu focus | Returning from the garage, a cancelled selector, Options or Controls keeps the opening button focused. |

## Template inventory

Status: `matched` = native composition agrees with an original capture except
pointer and animation; `partial` = some content not reconstructed; `composed`
= native uses the rectangles but no capture or route verifies it; `none` = not
implemented.

| Id | Size | Purpose | Native screen | Status |
| --- | --- | --- | --- | --- |
| `0x65` | 253x152 | Two-button race pause | `championship_pause` | matched on opaque controls only (diagnostic route) |
| `0x67` | 640x480 | Multiplayer entry | `multiplayer_entry` | matched |
| `0x69` | 640x480 | Drivers | `drivers` | matched |
| `0x6B` | 640x480 | TCP/IP address | none | none |
| `0x6D` | 640x480 | Modem | none | none |
| `0x71` | 640x480 | Serial port | none | none |
| `0x73` | 640x480 | Split screen | `split_screen` | matched (default state) |
| `0x74` | 640x480 | Car upgrade / garage | `championship_garage` | matched; items animate (untested upgrade ladders not modelled) |
| `0x78` | 640x480 | Car purchase / selector | `vehicle_selector`, `championship_car_selector` | matched except the 3D preview |
| `0x79` | 640x480 | Fun-mode options | `fun_options` | matched (chat controls hidden locally) |
| `0x7A` | 640x480 | Course select | `course_selector` | matched |
| `0x7C` | 640x480 | Race results | `race_results` | matched apart from pointer (diagnostic route only) |
| `0x7E` | 640x480 | Versus options | `versus_options` | matched (one and four local players; chat controls hidden locally) |
| `0x80` | 640x480 | Network sessions | none | none |
| `0x82` | 640x480 | Network lobby | none | none |
| `0x85` | 472x382 | In-race network panel | none | none |
| `0x87` | 640x480 | Overall rating | `overall_rating` | matched apart from pointer (diagnostic route only) |
| `0x89` | 640x480 | Championship options | `championship_options` | matched |
| `0x8A` | 472x382 | Network status panel | none | none |
| `0x8C` | 640x480 | Single-player setup | `single_player_setup` | matched (emblem cycling per [evidence](../analysis/evidence/FRONTEND-EMBLEM.md)) |
| `0x8F` | 253x152 | Race pause | `time_trial_pause`, race viewer | matched |
| `0x91` | 640x480 | Not qualified | `not_qualified` | matched apart from pointer (diagnostic route only) |
| `0x93` | 640x480 | New league | `new_league` | matched apart from pointer (diagnostic route only) |
| `0xC3` | 640x480 | Championship game menu | `championship_menu` | matched (race progress not modelled) |
| `0xC9` | 640x480 | Main menu | `main_menu` | matched |
| `0xCB` | 640x480 | Empty template | none | none |
| `0xCF` | 640x480 | Controls | `driver_configuration`, first run | matched |
| `0xD1` | 370x204 | Yes/No box | exit and delete confirmation, finish box | matched |
| `0xD2` | 452x204 | Message box | first-driver prompt, garage funds, unsupported notice | matched |
| `0xD4` | 640x480 | Driver picker | `driver_picker` | matched |
| `0xD6` | 640x480 | Driver name | name editors | matched |
| `0xDB` | 640x480 | Options | `options`, `championship_options_menu` | matched |
| `0xDE` | 640x480 | About | `about` | matched |

## Pointer

DAT 139 is the animated pointer: header `u32` frames (16), width (32), height
(32), hotspot (0,0) and one uninterpreted value (10), a frame offset table, then
per row a pixel count and `{u8 alpha<<5 | x advance, u16 RGB565}` entries;
blending is `(source*a + destination*(7-a)) / 7` (`FUN_0043f3a0`). `FUN_00429380`
draws it at the mouse position and a 50 ms window timer advances the frame.
Five English captures match one frame each with no differing pixel at the click
position.

The colour below a translucent pixel depends on the horizontal bounds.
For a 32-pixel pointer at left coordinate 0 through 607 it is the pixel
being drawn over. Starting at 608, including an exact fit, the clipped
path reads **column zero of the same row** and writes at the accumulated
x. Only the underlay rectangle is clamped before the call. On the
observed 640×480 display the pointer update leaves column 639 and row 479
untouched. [Edge controls](../analysis/evidence/MCR-15-VIEWS.md#pointer-at-the-screen-edge)
separate the sprite instructions from the visible rectangle.

The frame is the 50 ms window-timer counter modulo 16, shared with the garage
item timer. The left-panel slide-in moves `m + m % 20 + 10` pixels (`m` the
rightmost control edge) in eleven flips; see
[animation evidence](../analysis/evidence/FRONTEND-ANIMATION.md).

## Not established

- Garage description line on hover (observed to follow the pointer; native
  writes it on clicks).
- Which event clears the garage description line: native clears it on tab and
  mode changes, box dismissal and clicks on empty space (inferred).
