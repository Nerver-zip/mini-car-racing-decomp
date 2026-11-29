---
title: "Frontend button hover and press"
summary: "Main-menu hover, held-button and release behaviour from the original, the native activation-on-release and pressed art, and the pixel comparison."
category: evidence
status: current
tags:
  - frontend
  - pointer
  - evidence
---

# Button hover and press

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English, headless `run-mcr03-wine.sh --drive`, run `20261129T151929Z-4172993`.
- The driver gained `press X Y` and `release X Y` (left button alone).
- Profile ini unchanged after the run; the Wine registry files were restored
  and compared with the pre-run copies.

## Static

Dialog window procedure, read with `objdump -d -M intel` (RVAs):

| RVA | Behaviour |
| --- | --- |
| `0x27a23`..`0x27a7b` | Button down: the control under the pointer becomes focus (`+0x169c`), pressed look (`+0x16a0`) and capture (`+0x16a4`). |
| `0x277c0`..`0x27883` | Motion with a capture: pressed look only while the pointer is over the captured control. Focus moves only without a capture. |
| `0x27906`..`0x2797f` | Button up: calls the dialog's release slot `+0x80`, then clears pressed look and capture. |

## Observed (main menu)

| Captures | Statement |
| --- | --- |
| `hover_single` .. `hover_quit`, `hover_off` | Hover gives the button the focused art; it stays after the pointer leaves. |
| `press_drivers`, `press_quit` | Held button: pressed art, caption one pixel down-right over a 1-pixel shadow; no action while held. |
| `press_drivers_away`, `press_drivers_other` | Pointer moved off, or over another button, while held: focused art on the pressed button, no highlight on the other. |
| `press_back` | Moving back while held restores the pressed art. |
| `after_release`, `release_over_other`, `cross_done` | Release outside or over another button does nothing. |

## Native

- Push controls (button, radio, arrow, special, tab) now activate on release
  over the pressed control; the pointer does not move the focus while held.
  Lists, sliders, fields and hit areas still act on the press.
- Ordinary buttons and radios draw DAT 112 while pressed.
- Scenario `frontend-main-states` replays the sequence; its last release over
  Drivers must open Drivers.
- All 17 `main_state_*` comparisons differ only inside the pointer sprite
  (at most 0.066% of the frame).

## Unverified or not implemented

- Release activation outside the main menu and the
  [race boxes](FRONTEND-RACE-BOXES.md) rests on the shared static handler.
- Pressed art: radios inferred from the shared button art; arrows, special
  buttons, tabs (the dialog specification names DAT 121) and message-box
  buttons draw no pressed state natively.
- Pressed look while Enter is held, and hover states of screens other than
  those captured in other comparisons.
