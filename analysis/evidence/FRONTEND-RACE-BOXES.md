---
title: "Frontend race boxes: pause and Race again"
summary: "Original keyboard and mouse behaviour of the in-race Time Trial Pause and finish boxes, phase-matched pause pixels, recorded pause audio and the native implementation."
category: evidence
status: current
tags:
  - frontend
  - input
  - audio
  - evidence
---

# Race boxes: `Pause` (`0x8F`) and `Race again?` (`0xD1`)

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English, headless `run-mcr03-wine.sh --drive`, run `20261129T192731Z-354600`.
- QA shim batch mode with the `lap_c0_finish_full.json` inputs (course 0,
  model 2); `Escape` and the other keys were sent with Win32 `SendInput`.
  The driver gained `keyshot KEY HOLD_MS SHOT` for a capture while a key is
  held. Local captures and scripts are ignored under
  `analysis/raw/qa-harness/fm/racebox/`. The profile INI and registry files
  were restored from copies afterwards.

## Static

Both boxes use vtable `0x45c288` and the shared handler at RVA `0x27300`
([keyboard rules](FRONTEND-KEYBOARD.md), [button press](FRONTEND-BUTTON-PRESS.md)).
In that vtable the key pre-handler `+0x78` is a bare `ret 8` (`0x429860`) and
the filter `+0xb0` returns true silently (`0x403080`). Template `0x8F` has
controls `0x435` (`Start again`), `0x430` (`Cancel race`) and `1` (`Ok`);
`0xD1` has `0x58F` (`Yes`) and `0x590` (`No`). Neither has control 2, so
`Escape` has nothing to click; initial focus is control 1 (`Ok`), or else the
last control (`No`).

## Observed

| Input | `Pause` | `Race again?` |
| --- | --- | --- |
| Initial focus | `Ok` | `No` |
| `Escape`, `Space` | nothing | nothing |
| Up, Left | previous button, stops at `Start again` | previous, `Yes` (Left observed after Right) |
| Down, Right | next button, stops at `Ok` | next, stops at `No` |
| `Tab` | next button | next, stops at `No` |
| `Shift`+`Tab` | moves forward | not sent |
| `Enter` held 3 s | box stays, focused art (no pressed art); acts on release (`Ok`) | same (`Yes`) |
| Pointer over a button | takes the focus | takes the focus |
| Left button held on a button | pressed art; nothing happens | pressed art |
| Held, pointer moved away | focused art on the pressed button; no focus elsewhere | same |
| Held, moved back | pressed art | not sent |
| Release outside, or over another button; press outside then release on a button | nothing | release outside: nothing |

Activation by a mouse release over the pressed button was observed in the
`Pause` box (`Ok`); on `Yes`/`No` it rests on the shared handler.

## Native

`app::FrontendRaceBox` (portable, `test_race_box_input` in
`tests/app/frontend_navigation_test.cpp`) holds these rules; `run_race_dialog`
feeds it, draws DAT 112 for a held button and still drains queued events and
presents once per batch. Key repeats move the focus again (inferred from the
untested repeat bit, as for menus). Before this change native wrapped the
focus, activated on the key or button press, and let `Space` activate.

Scenario `frontend-race-box-input` replays the inputs in the live frontend and
checks the box's focus, pressed look and activations (`MCR_QA_RACE_BOX_LOG`).
`Enter` held and the finish box are covered by the unit test only.

## Phase-matched pause pixels

The original was paused during the lap at driver race ticks 425 and 2224
(telemetry and HUD `00:03:54`; HUD `00:18:53`). Race frames captured natively
around those ticks match only at race ticks 783 and 2582 (tick + 358; 610 and
508 pixels over one RGB565 level outside the box, against more than 100,000 one
tick away). `MCR_QA_RACE_PAUSE_TICKS` (QA only) opens the real native pause box
at those ticks. Full 640x480 comparison, including the pointer:

Re-measured in the closing pass (2026-11-29) against the same original
captures, after the health-bar formula and the HUD sprite height were fixed
(native run `frontend-race-box-input`; full 640x480 frame):

| Pause | Differing | Over one level | Pointer | Status strip | Minimap marker | Skid-mark edges | HUD, rest of box |
| --- | --- | --- | --- | --- | --- | --- | --- |
| tick 425 | 2,874 | 431 (0.14%) | 148 | 207 | 21 | 55 (19 inside the box rectangle) | 0 |
| tick 2224 | 3,073 | 623 (0.20%) | 160 | 207 | 22 | 233 | 1 (box) |

Attribution of the pixels over one level, by region and visual inspection:

- Pointer: the animated pointer frame.
- Status strip: the same 207 pixels in both frames, at the strip ends and
  beside the health slot. The strip is a block-mean reconstruction of the
  original gradient ([HUD note](MCR-11-1-HUD-FULL-FRAME.md#6-status-strip-and-health-bar)).
- Skid-mark edges: one-pixel differences along the dark marks. The cause
  (line rasterisation) is inferred.
- Minimap marker: the native diamond differs from the original dot; its shape
  was fitted, not recovered.

Before the sprite fix, 47 further pixels (tick 425: 26 below `LAP`, the lap
digit and the timer; 2224: 22) came from `decode_hud_sprite` dropping the last
row. A DAT 218 pixel of the original, RGB565 `(18, 41, 23)`, is exactly that
row's half coverage over the native background `(6, 20, 15)`.

Rechecked 2026-11-30 after the wheel and audio changes: the totals are
unchanged (431, 623). At tick 425 the original and native marker sprites have
the same 21 shades, native displaced one pixel right and one up; the offset at
tick 2224 was not read. The position comes from the fitted
`course_minimap_position`; the original's marker placement was not recovered.
Skid-mark edges were not investigated.

### Marker recovered and skid edges bounded (2026-11-30)

The marker placement is now recovered (**static**, executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, race HUD
RVA `0x3c390`, instructions `0x3d18c`..`0x3d243`): with `a`, `b` the car's
doubles `+0x6f8`, `+0x700`, `c` and `s` the cosine and sine of the double at VA
`0x45d7f0` (-0.78539815) and `k` the float at `+0x3800`,
`x = trunc((a c - b s) k + 0.5) + W/2 - 2` and
`y = trunc(-(a s + b c) k + 0.5) + W/2 - 2`, where `W/2` is half the mask width
(155 is taken from the decoded mask), negative values become 0 and a row over
480 becomes 474. The fitted transform used `floor` and an offset one pixel
larger in `x`, which explains the observed displacement. Native
`course_minimap_marker_pixel` now follows this (`time_trial_hud_test`).

Native run `20261130T063118.979272Z` of `frontend-race-box-input` against the
same original captures: the top-left 160x160 has no pixel over one level at
tick 425, and at tick 2224 only the 28 skid-mark pixels that cross it; the
marker colours select 804 and 364 pixels in both images.

| Pause | Over one level | Pointer | Status strip | Skid-mark edges |
| --- | --- | --- | --- | --- |
| tick 425 | 467 | 205 (animated frame differs per run) | 207 | 55 (0.018%) |
| tick 2224 | 601 | 160 | 207 | 234 (0.076%, one of them in the box) |

Skid-mark bound (**observed** from the two frames): every remaining pixel
outside pointer and strip lies on or beside a dark mark; 49 of 55 and 208 of
234 original values occur in the native frame within one pixel (51 and 212 the
other way). In the earlier classification of this run the full-intensity mark
colour `0x2104` covers 1943/1963 pixels (original/native, 1920 shared) at tick
425 and 3106/3102 (2972 shared) at tick 2224, and the largest 8-connected
cluster of differing pixels is 4 and 14. No record is old enough to fade at tick
783 (lifetime 3600..4200, fade over the last 1200), so the lifetime draw of
the private random generator does not explain tick 425. The cause is not
established; a one-pixel difference in projected sample positions is
**inferred**. The residual is accepted as bounded, not as matched.

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-race-box-input.json
```

The held `Cancel race` button art differs from the original only inside the
pointer. Before the first fix the totals were 835 and 669.

## Recorded audio across pause, cancel and re-entry

See [frontend audio](FRONTEND-AUDIO.md#race-pause-cancel-and-re-entry-recorded).

## Not established

Key repeat; several keys or buttons at once; input on the two-button `0x65`
pause beyond `Ok`, `Escape` and `Cancel race` ([composition](FRONTEND-POSTRACE.md#two-button-pause-0x65)); the
effect of losing the window focus while a button is held; pressed art on a
physical display.

## Skid-mark causes established (2026-11-30)

Executable SHA-256 as above. Supersedes the skid bound and "cause not
established" statements earlier in this note.

**Observed** in the instructions:

- The wheel anchors (driver `+0x8c4`) are written only by `FUN_00408230`, called
  at `0x408534` in the per-driver update. `FUN_0040b460` emits from them after
  course contact without recomputing. Native recomputed them after contact, so
  its marks used the settled pose. This is the cause of the measured pixels.
- `FUN_00425010` walks from the stored raster point (`+0xb10`, seeded by
  `FUN_00424f80` at `0x40b62d`) and `FUN_00439590` writes the stepped endpoint
  back. With equal endpoints the walk takes the y-major branch with count one
  (`0x439721..0x439757`): one sample, one phase toggle, stored point one row
  further. Native now keeps both (`NativeSkidWheelTrail`).

**Observed** frames, native `frontend-race-box-input` against the same original
pause captures, pixels over one level: tick 425 468 -> 382, tick 2224 568 -> 368
after the anchor change; no differing pixel on a skid mark at either tick. The
endpoint change alone moved tick 2224 from 601 to 568 and did not account for
the rest.

Tests: `vehicle-render-data` (equal endpoints, wheel trail), `original-physics`
(anchors keep the pre-contact pose).

Final rerun with the strip and health sprites: pauses differ in 187 and 160
pixels over one level, all in the pointer box. The finish box capture of
`frontend-time-trial-finish` against the original of 2026-11-27 has no pixel over
one level in the box; 144 fading mark pixels (at most 11 levels) and the pointer
differ. Fading follows the per-record lifetime drawn from the original's shared
random stream, which native does not reproduce.
