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
- Ordinary buttons draw DAT 112 while pressed. Radios do not; see
  [held buttons in Classic and Enhanced](#held-buttons-in-classic-and-enhanced-2026-12-23).
- Scenario `frontend-main-states` replays the sequence; its last release over
  Drivers must open Drivers.
- All 17 `main_state_*` comparisons differ only inside the pointer sprite
  (at most 0.066% of the frame).

## Unverified or not implemented

- Release activation outside the main menu and the
  [race boxes](FRONTEND-RACE-BOXES.md) rests on the shared static handler.
- Pressed art of radios, arrows, special buttons and tabs was open here. The
  later sections settle it.
- Pressed look while Enter is held, and hover states of screens other than
  those captured in other comparisons.

## Closing-pass observations (2026-11-29)

Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
English, headless runner `--drive` with the shim's queue trace, run
`20261130T020916Z-848992`; captures stay under `analysis/raw/`. Profile INI
restored afterwards.

Observed on the original:

- Held arrows on the car and course selectors (`>`, `>>`, `Random`) show
  recessed art; the selection changes on release. `Enter` held on the car
  selector's arrow shows the same art. `Enter` held on `Options` (main menu)
  and on `Yes` shows only the focused art.
- A held `Yes` of `Really exit game?` shows pressed art; moved away it shows
  focused art and release does nothing.
- Selector sound requests: 192 for hover and key focus; none for arrow,
  `Random` or `Buy car` activation, nor in the message box.
- Volume slider: press and drag queue nothing, release queues 194; `Left` and
  `Up` move the focus (192) instead of stepping the value.
- Moving the pointer onto the Drivers list gives the list the focus (bright
  highlight, one 192) and it keeps it when the pointer leaves.
- Reopened `Controls` keeps `Cancel` focused. A new driver may repeat an
  existing name.
- `You cannot select a driver twice!`: `Left`, `Right`, `Space`, `Tab` and
  `Down` do nothing; held `Enter` shows focused art and closes on release.

Static: key captions come from a pointer table indexed by DirectInput code,
filled around RVA `0x2a444` (English strings when the language flag is not 1)
and read at VA `0x42be6b`, with `???` (`0x463fac`) for an empty entry. Observed
captions (nine defaults and some letters) agree. Digit, keypad and other
captions are static only; F1..F12 have no entry in that routine and their
on-screen caption was not observed.

**Runtime follow-up (2026-12-02):** the original was run with one synthetic
driver and nine DirectInput bindings: digits 1, 2, 0 and keypad 7, 8, 9,
subtract, add, decimal (codes 2, 3, 11, 71, 72, 73, 74, 78, 83).
`20261202T170230Z-3945695/keypad-bindings.png` and the certified native
`frontend-parity-keypad-bindings` frame differ at 169 RGB565 pixels, all
within the pointer box (81..100, 346..366); the captions match. Wine exited
with status 1 after the scripted forced quit. Profile and registry were
restored and hash-checked. A second isolated run `20261202T171729Z-3965595` compared the other digits
3..9, keypad 0..6, multiply, divide, Enter and Num Lock (codes 4..10, 75..77,
79..82, 55, 181, 156, 69). The two frames differ at 194 and 122 RGB565 pixels,
all within the pointer; all shown captions match. Wine exited with status 1
after scripted forced quit; the prefix profile and registry were hash-restored.

Native: `frontend-selector-press` reproduces the ten sound requests of the
same inputs (after the menu's arrival 193) and its arrow-pressed and
`Yes`-pressed captures differ from the originals over those buttons only in
the pointer (135, 106 and 91 pixels). `frontend-focus-memory` matches the
reopened `Controls` button row with no differing pixel and the focused list
except 192 pointer pixels. Held-`Enter` arrow art is implemented but not
captured natively. Pressed art of the special (garage) buttons is inferred from
the arrows; tab pressed art is not drawn. `Space` and arrows on the
duplicate-driver box do nothing natively by code, not scripted. Focus memory
after leaving the Drivers screen is inferred.

## Second closing pass (2026-11-30)

Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
English, headless runner. Captures stay under `analysis/raw/`; the prefix
profile and registry files were restored afterwards.

**Observed** (run `20261130T035535Z-967027`, `--drive`):

- A held garage tab, selected or not, shows only the focused art; moving away
  and releasing selects nothing.
- Held `Buy` and `Sell` show no pressed art; only the selected one is recessed.
- Held garage `Ok` and game-menu `Quit` show the recessed art, so the earlier
  inference holds for these two.
- A binding button stays recessed while its capture waits for a key.

**Native:** `Buy`/`Sell` no longer take a pressed look (the previous inference
was wrong) and the capturing button stays recessed. Scenario
`frontend-garage-press`: the `away` captures of the tab and `Sell` differ in no
pixel of the button rectangle; the held captures of tab, `Sell`, `Buy`, `Ok`
and `Quit` differ in 70..137 pixels, all inside the pointer at the click
position. This resolves the tab and special-button items listed above.

## Held buttons in Classic and Enhanced (2026-12-23)

Same executable and DAT hashes, English, headless runner. Original run
`20261223T061958Z-2801679`. The scenario `frontend-held-buttons` sends the same
42 steps to the original and to the native build: hold, drag off, drag back,
release and repeated clicks on ordinary buttons, a radio, an arrow, `Buy car`,
the garage buttons, a tab and `Quit` in the game menu.

### Reported defect

In Enhanced, held `Ok`, `Quit` and arrows and the selected `Buy` or `Sell`
showed the bright border of the resting button around the recessed one.

**Cause (observed natively).** All of them draw DAT 121 (57x31), whose frame is
black. The Enhanced art catalogue stores black as transparent because the HUD
draws some of these entries with a colour key. The menus draw them without a
key, where black must cover what is below. `MenuArt` recorded no such
difference, and `TapePlayer` laid black below a picture only when it had no art
of its own. It happened with original and generated art, in every window size.
Classic was not affected, and neither were the generated files.

**Fix.** A step now says whether it is `opaque`, set wherever the Classic canvas
copies without a key, and the player lays black below every opaque step. HUD
tiles used a separate black step for the same purpose and now share the flag.
Generated art stays valid, so nothing has to be generated again.

### Radio buttons

**Observed.** A held `Versus-Mode` radio keeps the focused art and moves only its
caption. The native build drew the recessed DAT 112.

**Static.** In the radio routine (`0x00446370`), `0x4463c0`..`0x4463d1` compares
the control with the focus (`+0x169c`) to choose the art, and only
`0x446637` reads the pressed control (`+0x16a0`), for the caption. The ordinary
button (`0x004458a0`) also reads `+0x16a0` at `0x44590e` to choose art 1.

### Result

Pixels inside the button that differ from the original, over the 33 captures
that follow a button and stay on its screen, with the pointer masked and a
tolerance of 8 levels per channel:

| 640x480 picture | Before | After |
| --- | --- | --- |
| Classic | 3,213 (the held radio) | 0 |
| Enhanced on whole pixels, original art | 6,643 | 258, at most 63 in one capture |

The Enhanced row checks the drawing order. It is no claim that Enhanced matches
the original; its remaining pixels are rounding in text and scaled edges.
Tests: `frontend-compose` (art of each kind of button at rest, under the pointer
and held), `hd-tape` and `hd-tape-player` (black covers, at three scales, with
and without filtering).
