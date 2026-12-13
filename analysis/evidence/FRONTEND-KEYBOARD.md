---
title: "Frontend keyboard behaviour"
summary: "Static and headless-runtime rules for focus movement, activation, Escape, initial focus, combo lists, the name field and key sounds in the menus, and the native implementation."
category: evidence
status: current
tags:
  - frontend
  - input
  - evidence
---

# Frontend keyboard behaviour

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  English (`/s:0`). Addresses are RVAs (image base `0x400000`), read with
  `objdump -d -M intel`; templates with
  `analysis/scripts/dump_frontend_dialogs.py`.
- Runtime: `run-mcr03-wine.sh --drive` in the headless sandbox, QA shim sound
  trace, private PipeWire null sink. Keys were sent with the Win32 `SendInput`
  helper (`gamekey`; it now accepts `ShiftTab` and the driver an optional hold
  time). Runs `20261129T033102Z-3407869` (137 captures) and
  `20261129T034446Z-3430372` (32). Captures are ignored under
  `analysis/raw/runtime-traces/mcr03/followup/`; the local scripts under
  `analysis/raw/qa-harness/fm/keyboard/`. The profile started from
  `profile-before.ini`; the prefix INI and registry files were restored and
  hash-checked afterwards.

## Static rules

The shared dialog message handler is RVA `0x27300`. Only `WM_KEYDOWN`
(`0x27356`), `WM_KEYUP` (`0x27623`) and `WM_CHAR` (`0x27737`) concern keys.

- A key press first calls the dialog's pre-handler (slot `+0x78`), then, if a
  control is focused, the filter in slot `+0xb0`. The ordinary filter
  (`0x479f0`) queues sound 192 for **every** key; the message-box filter
  (`0x3080`) is silent. The repeat bit of `lParam` is not tested.
- Switch on the virtual key (tables `0x27c3c`/`0x27c58`): Tab and Right follow
  the next link (`0x2753f`), Down its own next link (`0x275b1`), Left and Up the
  previous links (`0x27578`, `0x275ea`), Enter records the pressed control
  (`0x273bc`), Escape (`0x273e7`) clicks the control with template ID 2 when it
  is enabled and visible. Every other key, Space included, does nothing here.
  The image imports neither `GetKeyState` nor `GetAsyncKeyState`, so Shift+Tab
  moves forward.
- Enter activates on release, only if the focus is still the pressed control
  (`0x27623`).
- Links are built in template order without statics (`0x280b7`..`0x2811c`) and
  do not wrap; disabled and invisible controls are skipped.
- Initial focus (`0x28022`..`0x280ad`): control 1, else control 2, else the last
  non-static control. Initializers may override it (`0x29010`; the car selector
  focuses `0x55E`, Buy; the name box focuses its field).
- Opening a child saves the parent's focused control and shows it again
  (`0x281b0`).
- The click Enter sends depends on the control class (`0x27c80`). It carries the
  key message's `lParam` as the position, so a slider (`0x462d0`) goes to its
  minimum and a list (`0x47270`) ignores it. A combo opens its list
  (`0x46ad0`).
- Open combo list (`0x29af0`): Down and Left move down, Up and Right move up,
  clamped; Enter accepts; any other key closes it unchanged.
- Name dialog (`0x404a0`): Enter on field `0x40B` runs OK on the press.
  `WM_CHAR` (`0x290c0`) edits only while the field is focused.

## Observed per screen

"Static" means the rule above applies by the shared code but was not exercised.

| Screen (template) | Initial focus | Observed with keys | Static only |
| --- | --- | --- | --- |
| Main `0xC9` | Quit | Up/Down/Left/Right/Tab/Shift+Tab, no wrap at either end, Space and a letter ignored, Enter on About, focus kept after About, Options, Drivers, Multiplayer | Escape exits (observed earlier, [audio](FRONTEND-AUDIO.md)) |
| About `0xDE` | Aha | Escape ignored, Enter closes | |
| Options `0xDB` | Done | order, no wrap, divider radio skipped, Enter on radio and check box, Space ignored, Enter on volume moves it to minimum without sound 194, Escape cancels | audible level after Enter on volume |
| Drivers `0x69` | Done | list is one stop with a brighter mark, Enter on list ignored, Escape ignored, focus kept after the name box | Delete box return |
| Name `0xD6` | field | Backspace, Space, letter; caret leaves with focus; letters ignored on buttons; Left/Right/Tab move focus; Enter on field is Done; Escape cancels | first-run variant |
| Controls `0xCF` | Ok | order Ok, Default, Cancel, Brake first; Enter starts a binding; keys during capture silent; Escape asks `Cancel changes?` | rest of the binding order |
| Yes/No `0xD1` | No | silent, Up/Down, Enter, Escape ignored | |
| Picker `0xD4` | Ok | list stop, Enter on list ignored, no wrap | Escape cancels (observed earlier) |
| Setup `0x8C` | Ok | emblem is the first stop and Enter cycles it (no focus mark); disabled Load Championship skipped; radios select only with Enter | Escape cancels |
| Car selector `0x78` | Buy | order, no wrap, Escape opens the exit box, focus kept after No | championship variant |
| Course `0x7A` | Ok | order `<<`, `<`, `>`, `>>`, Ok, Cancel, Random; Escape opens the exit box; focus kept after No | |
| Multiplayer `0x67` | Ok | Enter opens a combo; list keys silent; clamped Down; Enter accepts; Escape and a letter close unchanged; Left/Right move as stated; Escape leaves the screen | player combos with several drivers |
| Split screen `0x73`, lobby `0x82` | Ok | not exercised | order emblems, (Ok, Cancel, game types) / (game types, Ok, Cancel) |
| Versus `0x7E`, Fun `0x79`, championship options `0x89`, game menu `0xC3` | Ok | not exercised | template order; Escape = control 2 (game menu: Quit) |
| Garage `0x74`, results, rating, not-qualified, new-league boxes | control 1 | not exercised | no control 2: Escape ignored |

Enter on release was timed: with the key held 3.0 s on Options in the main menu,
192 was queued on the press and the panel sound 193 3.0 s later.

Correction: [driver emblem](FRONTEND-EMBLEM.md) previously stated that keys do
not reach the emblem; that was a native assumption and is false for the
original.

## Native implementation

Observed rules (and the static ones in the table) are implemented. Portable
decisions live in `frontend_navigation` (`frontend_focus_direction`,
`frontend_step_focus`, `frontend_escape_action`, `frontend_combo_key`,
`frontend_restores_focus`); `native_frontend.cpp` maps SDL keys and lists the
controls in template order. Tests: `test_keyboard_rules` in
`tests/app/frontend_navigation_test.cpp` and scenario
`analysis/qa_harness/scenarios/frontend-keyboard.json` (native only; it is not
a pixel or recorded-sound comparison).

Inferred: key repeat acts like further presses (from the untested repeat bit;
`SendInput` produces no repeats).

Not implemented or unverified:

- Network panels and session screens: their keys were not examined; native
  keeps its earlier Escape there. The garage order and its silent keys are in
  [local edges](FRONTEND-LOCAL-EDGES.md#garage-keyboard-order-observed). The race boxes are covered in
  [race boxes](FRONTEND-RACE-BOXES.md).
- Pointer motion over a driver list: native leaves the focus where it was. A
  click gives the list the focus, as observed
  ([local edges](FRONTEND-LOCAL-EDGES.md#pixel-comparison)).
- The pressed look of a button while Enter is held is not drawn.
- Binding capture: a `Q` sent by `SendInput` was not taken while `Enter` was;
  the capture routine was not analysed.
- Keys while driving, the intro, modem and serial dialogs.
