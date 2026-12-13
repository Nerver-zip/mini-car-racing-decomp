---
title: "Frontend post-race screens, hover text and remaining local controls"
summary: "Original captures of race results, overall rating, not qualified and new league, the two-button pause, Load Championship, garage hover text and player 3/4 emblems, with the diagnostic native composition."
category: evidence
status: current
tags:
  - frontend
  - state-machine
  - garage
  - evidence
---

# Post-race screens, hover text and remaining local controls

## Provenance and method

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`), canonical read-only media, headless runner.
- `run-mcr03-wine.sh --drive` runs
  `analysis/scripts/mcr-frontend-drive.py` inside the private Xvfb session. It
  executes click, pointer, key and capture lines appended to `drive.cmd`.
  `gamekey` uses the existing Win32 `SendInput` helper. Race Escape needs it.
  The runtime limit with `--drive` is 900 seconds. The Wine prefix
  configuration and DLLs were not changed.
- `AsphaltDuell.ini` was restored after the runs (final SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`).

| Run | Run id | Subject | End |
| --- | --- | --- | --- |
| 1 | `20261128T115537Z-2106848` | Easy championship, ten canceled races, not qualified, garage hover | stopped |
| 2 | `20261128T120740Z-2125683` | **state-injected** championship up to New league, Load Championship, hidden option box | normal exit |
| 3 | `20261128T121954Z-2147067` | four local players, emblems, garage hover on a three-slot car | stopped |

Local captures: `analysis/raw/qa-harness/frontend-postrace/` and the run
directories under `analysis/raw/runtime-traces/mcr03/followup/`.

### State injection in run 2

Normal input could not finish ten races well enough to qualify. After race 3 the
seven computer drivers' values in the standings table were overwritten with
`-100000` with `analysis/scripts/mcr03-win32-memory.c` (addresses found by
searching a memory dump for the displayed points; heap addresses, valid for that
process only). The executable was not patched. The standings from race 4 onward,
and the qualification, are therefore **not** results the game produced from play.
The screens, texts and transitions that followed are observed.

## Two-button pause (`0x65`)

- Observed: Escape in a Championship race opens `Pause` with `Cancel race` and
  `Ok`. `Ok` closes it and the race continues; a second Escape opens it again.
  `Cancel race` shows `Race results` without a confirmation (captured 1.5 s
  later).
- Compared with that capture (`pause-two-button.png`, run 1) against the native
  diagnostic composition, in RGB565 allowing one level: the `Ok` face (3,927
  pixels sampled), the title glyphs and the four inner pixel rings of the frame
  do not differ; `Cancel race` differs in 94 pixels, all under the pointer. The
  translucent interior and the area outside were not compared, because native
  has no Championship race to draw behind the box. The comparison found that
  native opened the box without focus; the original highlights `Ok` (control 1
  of template `0x65`), and native now does too (`frontend-postrace-pause`
  presses `Enter`). No new game run; the box needs no network play. Still
  missing natively: `Escape` in the diagnostic race does not reopen the box.

## Race results (`0x7C`) and overall rating (`0x87`)

Observed:

- Results over DAT 151 (**inferred** from the pixel match): title, `N. race`,
  ten header plates with `Kills`, `Accidents`, `Extras`, `Rank`, `Total` and
  `Points`, eight rows, `Ok`.
- `Ok` opens `Overall Rating`: `Ranking after N of 10 races`, `League: League A`,
  eight rows with place, 16x16 emblem, name and points. In the Easy runs the
  first four rows are green. A capture of 2026-11-26 whose difficulty is not
  recorded shows no green row.
- The initial image comparison fitted downsampled DAT 125..137 icons.
  The [pinned rating routine](MCR-14-RESULTS.md#driver-identity-and-result-layout)
  selects the 16×16 frames of DAT 138 at `0x436ec7..efe` and
  `0x437531..592`. Mode 6 now uses that bank.
- `Ok` returns to the game menu after races 1 to 9. The menu shows `Points 0`,
  `Rank 8/3. race` style place and next race, and the league.

## Not qualified (`0x91`) and new league (`0x93`)

Observed:

- After the tenth rating without qualification: DAT 157 (`GAME OVER`), plates
  `You haven't qualified!` and the driver name, button `Really bad!`. The button
  returns to the Main menu.
- After the tenth rating with the first place (state-injected): DAT 154, the
  200x199 DAT 155 `New League` title, plates `Qualified for a new league!` and
  `Next league: League B`, `Ok`. `Ok` opens the game menu with `League B`,
  `Rank 1/1. race`, `Points 0` and the accumulated credits.
- The title is drawn white from two pixels above and left of control `0x53B`
  with a black copy four pixels further down and right. It uses the run coding
  and edge weights of the HUD sprite blitter, and the native title region has no
  differing pixel. DAT 156 holds the German title (**inferred** from its content).

## Load Championship (`0x8C`)

Observed:

- It stayed dimmed, and a click did nothing, after creating a championship and
  after one race followed by `Quit`.
- After the league promotion, `Quit` to the Main menu and Single Player showed
  it enabled **and selected**, with `League B` and `Credits 3700`. `Ok` opens
  the game menu with the same league and credits.

Profile bytes written at the normal exit of run 2, driver record 0 (offset
`0x330` in the file): `+0x7e` changed from `0` to `1`, the dword at `+0x80` is
`14`, the dword at `+0x84` is `3700`, followed by seven more money values and a
block of per-participant data.

- The layout, the writing event and the native behaviour were recovered later:
  [saved championship](FRONTEND-LOAD-CHAMPIONSHIP.md). `+0x7e` is the league
  and `+0x80` the computer-name cursor.

## Garage description line on hover

Observed in runs 1 and 3 (one capture about one second after the pointer move):

| Pointer over | Buy mode | Sell mode |
| --- | --- | --- |
| list cell | item text and price, or `Not available for this car!` | same text |
| stock motor, armor, tire | upgrade text and price | blank |
| filled front slot | `Upgrading for N Credits!` | `You'll get N Credits, if you sell it!` |
| motor at level 5 | `No more upgrades available!` | refund of that level (4500) |
| filled Special slot (Ram-Booster) | `No upgrades possible!` | `You'll get 1650 Credits, if you sell it!` |
| empty slot | blank | blank |
| swap button | `Swap weapons!` | `Swap weapons!` |
| Buy, Sell, tab, Ok, empty space | blank | not captured |

A purchase click left the cell text in place while the pointer stayed.

- **Inferred**: partly upgraded motor, armor and tires offer the next level;
  other controls in Sell mode blank the line; the line is rewritten only when the
  pointer enters another control.
- Native: `hover_frontend_garage` and `garage_hover_slot`.

## Other controls

- Options hidden check box (`0x442`): nothing is drawn and a click at its
  rectangle changes nothing. The template style is without `WS_VISIBLE` and
  disabled.
- Split screen with four local players: emblems 3 and 4 change on each click.
  Native models one local player, so these stay absent.
- Three drivers were created through the editor with typed digits (default
  `Player` plus the digit); the profile was not saved.

## Native comparison

Parity mismatch (full frame, pointer included): race results 0.33%, overall
rating 0.52%, not qualified 0.06%, new league 0.05%. Fitted from the captures,
with no routine traced: the header plates (one spans the template columns 163 to
512, the `Points` plate starts at 548), a two-pixel left shift of result names
that nearly fill their control, and rating points six pixels right of the
template origin. The garage line region matches in all five hover checkpoints.

The above measurements predate the [Versus comparison](MCR-14-RESULTS.md#eight-driver-results).
For mode 6 the instruction trace identifies eleven plates, width expansion
after measuring the label, and a width-seven points field anchored at X 419.
The compared two- and eight-driver tables have no differing RGB565 pixels.
Championship results have no new capture here.

## Not exercised

Network dialogs (Wine DirectPlay stops before them) and the chat inputs, which
are not shown in local play.

## Native composition and its boundary

Native has no Championship race. The post-race screens are composed from the
templates and reached only through the diagnostic variable
`MCR_FRONTEND_POST_RACE`, which the `frontend-postrace-*` scenarios fill with
tables transcribed from run 1 captures. No user path produces results: Start in a
Championship still stops at the unsupported-mode notice.

```sh
for s in results rating new-league pause; do
  xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py \
    analysis/qa_harness/scenarios/frontend-postrace-$s.json
done
xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-garage-hover.json
python3 analysis/scripts/mcr_frontend_parity.py
```
