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
`tests/frontend_navigation_test.cpp`) holds these rules; `run_race_dialog`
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

| Pause | Pixels differing | Over one level | Of which status strip (y 460..479) | Box (253x152) outside pointer, over one level | Scene outside both |
| --- | --- | --- | --- | --- | --- |
| tick 425 | 3,287 | 835 | 507 | 19 | 103 |
| tick 2224 | 3,119 | 669 | 207 | 1 | 301 |

At tick 425 the native health bar showed about 5 pixels of damage while the
original bar was full; at 2224 the bars looked the same. The cause was the
native bar quantisation, not damage: an earlier capture with identical `KEY`
inputs has health 75/80 from the barrier contact at sim tick 282, and the
original draws frame `trunc((health - 1) * 11 / max)`, full at 75
([HUD note](MCR-11-1-HUD-FULL-FRAME.md#6-status-strip-and-health-bar)). The
formula is now native; the phase-matched pixel counts above predate it and were
not re-measured. The remaining scene pixels were not attributed. The held
`Cancel race` button art differs from the original only inside the pointer.

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-race-box-input.json
```

## Recorded audio across pause, cancel and re-entry

See [frontend audio](FRONTEND-AUDIO.md#race-pause-cancel-and-re-entry-recorded).

## Not established

Key repeat; several keys or buttons at once; input on the two-button `0x65`
pause beyond `Ok`, `Escape` and `Cancel race` ([composition](FRONTEND-POSTRACE.md#two-button-pause-0x65)); the
effect of losing the window focus while a button is held; pressed art on a
physical display.
