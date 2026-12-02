---
title: "Frontend local-play edges"
summary: "Headless observations of unobserved local-play transitions: drivers, driver configuration, first car purchase, garage Sell mode, course selectors and Single Player setup, with the native differences found."
category: evidence
status: current
tags:
  - frontend
  - state-machine
  - garage
  - evidence
---

# Local-play edges

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`), canonical read-only media.
- `run-mcr03-wine.sh --drive`, headless, network unshared. Synthetic profiles;
  the previous profile and Wine registry files were restored and hash-checked.
- Run L1 `20261129T130448Z-4051009`: four drivers (Alpha to Delta), no save.
- Run L2 `20261129T131808Z-4064182`: Alpha with a synthetic save and Throttle
  bound to `W`; Bravo with a save whose money is `-5`, which native refuses.
- Both runs ended with `quit` in the driver. Captures are ignored
  (`<run directory>/<name>.png` under `analysis/raw/runtime-traces/mcr03/followup/`).
  "Observed" means a capture one to three seconds after the input.

## Observed

| Run, captures | Statement |
| --- | --- |
| L1 `b0`..`b2`, `b6` | Drivers opens with the last driver highlighted; a click selects an occupied or an empty row. |
| L1 `b3`..`b5` | Controls and Delete on an empty row did nothing. |
| L1 `c0`, `c1` | Delete box, `No` with several drivers returned to Drivers with the same row. |
| L1 `c2` | `Yes` with several drivers removed the row, moved later drivers up and highlighted the last driver. |
| L1 `d1` | Controls from Drivers, `Ok` returned to Drivers. |
| L1 `e0`, `e1` | The driver picker opens on the stored pilot, not on the Drivers highlight; a click selects another row. |
| L1 `e2`, `e3` | Single Player setup without a save opens with New Championship marked; `Ok` opens Championship Options. |
| L1 `f1`, `f2` | First car selector, single-player Championship, `Buy car` at 15000 with 11500 shows `Not enough money!`; `Ok` returns to the selector. |
| L1 `g5`, `o2`; L2 `v0` | The same box appears for an unaffordable first car in Versus, Fun and split-screen Championship. |
| L1 `g4` | Time Trial course selector: `<` returns to the previous course. |
| L1 `n0`..`n5` | Versus course selector: `>`, `<`, `>>`, `<<` and `Random` change the course. |
| L1 `o0`, `o1` | Versus course selector `Cancel`, `Yes` opens the main menu. |
| L1 `r0`..`r2` | Fun tracks: `<` returns to the previous track. |
| L1 `j1`..`j5` | Garage Sell mode: empty front, back, special and extra slots and stock armor do nothing. |
| L1 `j6`, `k3`, `k5` | Garage Sell mode: a click on a list item switches to Buy mode; an installable item is bought, an unavailable one is only described. |
| L1 `k1`, `k2`, `k4` | A tab keeps Sell mode; `Buy` returns to Buy mode. |
| L1 `j9`, `m1` | Garage Buy mode: empty front, back and extra slots do nothing. |
| L1 `l4` | An unaffordable front slot upgrade shows `Not enough money!`. |
| L1 `l5` | Escape leaves the garage `Not enough money!` box open. |
| L1 `l6`, `l7` | The same box for the back slot and for Jumpjets, with `Upgrading for 1000 Credits!`. |
| L1 `m2`, `m3` | Sell mode on upgraded armor sells one level (3000 to 4000). |
| L1 `m4` | Sell mode swap button shows `Swap weapons!`. |
| L1 `p0` | Game-menu Controls: a binding button enters capture. |
| L2 `w1`, `w2` | Game-menu Controls: `Default` replaced `W` with `UP`; `Cancel` then showed `Cancel changes?`. |
| L2 `x0` | `Yes` in that box returned to the game menu. |
| L2 `t0`..`t2` | With a save, Load is preselected; Time Trial then `Ok` opens the car selector. |
| L2 `u0`, `u1` | With money `-5` the original still offers and preselects Load, and selects it again after Time Trial. |
| L2 `u2`, `u3` | With that save, New Championship, `Ok` shows `Savegame will be lost! Continue?`; `No` returns. |
| L2 `u4` | With that save, Time Trial, `Ok` opens the car selector. |
| L2 `x1`..`x3` | Deleting the last driver shows `Please create your first driver!`. |
| L2 `x4` | Escape leaves the first-driver box open. |
| L2 `y1` | First-run configuration `Default` stays on the configuration (bindings were already the defaults). |

Injected keys never reached the binding capture itself, so a new driver's
bindings could not be changed.

Correction: `b4` is a later frame of `b3`; the Delete click on the empty row
is captured as `b5`.

## Static

- RVA `0x2c430`, the configuration `Cancel` handler, compares four `0x6c`-byte
  player records with the opening copies and has no test of the caller: a
  changed configuration asks `Cancel changes?` also for a new driver, `Yes`
  closes the configuration and `No` (`0x590`) returns to it. The capture of the
  [investigation](FRONTEND-INVESTIGATION.md) and `w2` agree for existing drivers.
- A `Not enough money!` box has no control 2, so Escape is ignored over the
  car selectors as over the garage (rule of the [keyboard note](FRONTEND-KEYBOARD.md)).
- RVA `0x4f300` returns 1000 for each of the five Jumpjet levels and
  2000 to 4000 for Nitro; RVA `0x4f360` returns one price for Ram-Booster
  (3300) and Active armor (4000).

## Native

Changed to match, with tests in `frontend_navigation_test.cpp` and
`frontend_garage_test.cpp` (rows compared below where stated):

- Controls and Delete on an empty driver row are ignored.
- Single Player setup without a loadable save opens on New Championship.
- An unaffordable first car opens `Not enough money!`.
- A garage list click in Sell mode returns to Buy and buys. Empty list cells
  keep the mode (**unverified** in the original).
- Jumpjets can be raised at 1000 per level.
- The Drivers highlight is separate from the pilot: the panel opens on the
  last driver, highlights it again after a delete, and neither moves the pilot.
  A pilot slot emptied by a delete falls back to the first driver (native
  choice; the original does not adjust the stored slot, **static**).

Unverified: native makes a newly created driver the pilot; the original's
pilot after creating a driver was not observed.

## Pixel comparison

Scenarios `frontend-parity-multi-drivers` and `frontend-parity-money-box`
(synthetic drivers; Charlie seeded with emblem 2), rows `multi_drivers_*`,
`multi_picker_*` and `money_box` of the parity manifest.

- Drivers `b0`..`b3`, `b5`, `b6`, `c0`..`c2`, `d0`, `d1`, picker `e0`, `e1`,
  setup `e2` and options `e3`: every differing pixel is inside the pointer
  sprite (at most 0.066% of the frame; the native frame leaves it out).
- `b1`, `b2` and `e1` first differed: the original gives the list the focus on
  a click (bright mark, `Done`/`Ok` unlit). Native now does the same.
  The older `driver_picker_empty_row` capture was taken after a further `Ok`
  click; its scenario now includes that click.
- Money box `f1`: pointer only (0.053%) at fitted car angle 316. `f0` and `f2`
  likewise matched except the pointer in temporary runs at angles 298 and 36
  (not kept as manifest rows). `g5`, `o2` and `v0` were not compared.
- Not compared: the garage captures of this note (`j*`, `l*`, `m*`), the
  configuration, course and `x*`/`y*` captures.

Still different:

- A save native cannot decode keeps Load dimmed and preselects New
  Championship; the original offers and preselects Load (native choice).

## Garage keys, menu sounds and remaining local edges

Run L3 `20261129T215134Z-511239`: same executable and runner, QA shim sound
trace on a private null sink, one driver, Medium difficulty, first car
bought for 9800 of 11500. Captures `sNNNN.png`; the profile and registry files
were restored and hash-checked. Sound IDs are queue requests, not recordings.

### Garage keyboard order (observed)

From the initial focus `Ok`: `Tab` goes to `Buy`, `Sell`, front slot, back
slot, motor, armor, the four tire boxes in template order, extra slot,
`Weapons`, `Defense`, `Special`, then all nine list cells, and stops
(`s0025`..`s0054`; 21 `Up` and 2 `Down` in `s0055`..`s0077` retrace it).
Focus on empty or dim boxes draws nothing; it was inferred from the step count
between visible neighbours, which agrees in both directions. This car has one
front mount (no swap button) and no special slot. Template `0x74` places `Ok`,
`Buy`, `Sell`, both swaps, three front, back, motor, armor, four tires,
special, extra, tabs and list cells in that order (**static**).

### Garage and game-menu sounds

| Screen | Input | IDs (observed) |
| --- | --- | --- |
| Game menu | open | none |
| Game menu | pointer onto another button; `Right` | 192 |
| Game menu | `Options` | 193 |
| Game-menu Options | volume slider click | 194 |
| Game menu | `Upgrade`, `Quit` | none beyond the pointer's 192 |
| Exit box | `Yes` (main menu appears) | 193 |
| Garage | open; pointer motion; `Tab`, `Up`, `Down`; slot, tab, `Buy`, `Sell`, `Ok` clicks | none |
| Garage | `Not enough money!` appears and its `Ok` | none |
| Garage | list purchase (also from Sell mode) | 194 |
| Garage | sale of a front weapon | 195 |
| Garage | Sell click on an empty or stock box | none |

**Static**: the functions at `0x449580`..`0x449766` queue `0xC2` (194) only on a
completed list purchase; the slot handlers at `0x44ad60`..`0x44b8d6` queue 194
after an upgrade and `0xC3` (195) after a sale; the refusal path `0x44a4a0` and
the swap buttons have no queue call among these. Slot upgrades were not
exercised.

### Other edges (observed unless marked)

- Options: `Excellent` then `Good` selected Good (`s0002`, `s0003`).
- Split-screen Championship Options: `Easy`, `Hard`, `Medium` move the mark
  (`s0124`..`s0126`).
- Multiplayer: network combo `TCP/IP`, then `No network` (`s0113`..`s0115`).
- `You cannot select a driver twice!`: Escape does nothing and is silent
  (`s0132`, `s0133`).
- A Sell-mode list click that cannot be paid: **static**, it leaves Sell mode
  and reaches the same refusal `0x449671` as in Buy mode.

### Native

Native frames after one and two `Tab` presses equal `s0025`, `s0026` in the
`Buy`, `Sell` and `Ok` rectangles (0 differing pixels), and
`frontend-garage-sounds` requests the listed IDs for these inputs.

Changed: the garage keyboard order; no hover or key sounds in the garage;
194 on a purchase and 195 on a sale; 193 for game-menu `Options` and when
`Yes` returns to the main menu, and keys are silent under the duplicate-driver
box (`frontend_keys_are_silent`, unit test only). Local edges left unobserved: window close (`O03`); the
unsupported-notice rows and diagnostic `O22` are native-only screens with no
original counterpart (**inferred**). Also not observed: slot-upgrade sounds, swap
and special-slot keys, and the car selector's money box keys.

## Edge walks (2026-11-30)

Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
English, `mcr_frontend_walk_original.py`: the inputs of each native scenario
`frontend-edges-*` were replayed with the same seeded profile in one headless
`run-mcr03-wine.sh --drive` session each, and every settled frame was compared
with the native frame outside a box around the pointer. The Wine profile and
registry files were restored and hash-checked. Captures `wNN.png` and
`walk-report.json` are ignored in the run directories.

How verified (**observed**): the comparison is automatic. Frames either have
no pixel over 8 levels or differ only inside the rotating car or course
preview; the Championship pause frames (native shows its unsupported notice)
and a sample of the preview-only frames were checked by eye. The capture
numbers below are the ones cited for a transition edge.

**Walker audit, 2026-12-02.** The Win32 helper is case-sensitive. The former
walker passed X11 names `Return` and `BackSpace` unchanged, and Wine's
explorer could report success even when the helper logged usage. The walk
records `20261130T064943Z-1161430` and
`20261130T065143Z-1163702` each contain a failed `Return` after their
respective cited ranges (0..20 and 0..4); no claim after those failures is
supported by those runs. The remaining listed edge-walk logs had no helper
usage or lost-window messages in this audit. The walker now translates these
key names and rejects incomplete sequences, failed inputs and missing shots;
the application state must still be checked by comparison. The initially
failed empty-name walk `20261202T114333Z-3572733` is not evidence: its
`BackSpace` inputs were rejected by the helper.

| Scenario | Run | Covers | Captures cited |
| --- | --- | --- | --- |
| `frontend-edges-single` | `20261130T065658Z-1170536` | single-player Championship: Escape on setup, options, car selector, game menu, garage and game-menu screens; both `Not enough money!` boxes; a Sell-mode list click that buys | 4, 5, 8, 9, 15, 21, 22, 25, 27, 30, 32, 36, 41 |
| `frontend-edges-split` | `20261130T065933Z-1173266` | split-screen Championship with two drivers: exit boxes (`Yes` and `No`), game-menu children, the second player turn, and `Escape` twice in the Championship race (the pause box stays open) | 5, 6, 9, 10, 13, 14, 18, 19, 20, 21, 22, 25, 26, 27, 28, 30, 33, 35, 37, 46 |
| `frontend-edges-fun` | `20261130T070238Z-1176702` | Fun mode with two drivers: exit boxes (`Yes` and `No`), game-menu children, `Quit`, the second player turn and the Fun course selector | 6, 7, 14, 15, 20, 21, 25, 26, 27, 28, 29, 32, 33, 34, 35, 37, 40, 42, 46, 54, 55 |
| `frontend-edges-versus` | `20261130T070654Z-1180979` | Versus with two drivers: exit boxes from options, car selector, game menu and course selector; course arrows at both ends | 5, 6, 9, 10, 13, 14, 22, 28, 40, 41 |
| `frontend-edges-tt` | `20261130T070922Z-1183582` | Time Trial: exit boxes from setup, car selector and course selector; course arrows at both ends | 3, 4, 8, 9, 12, 18, 31 |
| `frontend-edges-savegame` | `20261130T065601Z-1169295` | a saved championship: `Escape` leaves `Savegame will be lost!` open | 5 |
| `frontend-edges-drivers` | `20261130T064943Z-1161430` | Drivers and two drivers with `Throttle` bound to `W`: configuration `Escape`, `Default`, `Cancel changes?` (`Escape`, `No`, `Yes`), delete box `Escape`, and a new driver (captures 0..20 only) | 4, 8, 13, 17 |
| `frontend-edges-gamemenu-bind` | `20261130T065353Z-1166546` | game-menu `Controls` after `Default`: `Cancel changes?` with `Escape`, `No`, `Yes` | 8, 9, 10 |
| `frontend-edges-first-run` | `20261130T065143Z-1163702` | no profile: `Escape` on the first name box (captures 0..4 only) | 2 |
| `frontend-edges-first-run-plain` | `20261130T065302Z-1165430` | no profile: first driver, `Escape` on the unchanged configuration opens Main | 3 |
| `frontend-edges-delete-last` | `20261130T065510Z-1168065` | one driver: `Escape` leaves the delete box open | 3 |

Native differences found and corrected:

- `No` in the exit box over Championship Options gave the focus to `Ok`; the
  original shows the control focused before the box (`Hard` after the pointer
  crossed it). Native now restores it on every screen.
- `Yes` in `Cancel changes?` focused `Done!` (Drivers) or `Start` (game menu);
  the original keeps `Controls`.
- Opening the configuration after naming a new driver focused `Ok`; the
  original keeps the button last used to leave that dialog (`Default`).

### Edges that could not be observed

| Group | Missing evidence | Attempted | Failure | Impact | Next step |
| --- | --- | --- | --- | --- | --- |
| Changed configuration of a new or first-run driver (7 edges: `Cancel` and `Escape` opening `Cancel changes?`, and `Escape`, `Yes`, `No` in that box) | The box for a driver whose bindings were changed in that session | `W` through X11 and `Enter` through `SendInput` after clicking `Throttle` (`frontend-edges-drivers` capture 21, `first-run` capture 5); earlier `SendInput` `Q` ([keyboard](FRONTEND-KEYBOARD.md)) | The original stayed in capture; no injected key became a binding, and `Default` cannot change default bindings | Native behaviour rests on the handler at `0x2c430` (no test of the caller) and the observed existing-driver cases | Feed the capture through the DirectInput shim, or use a physical keyboard |
| Native unsupported-mode notice (4 edges: `Ok` and `Escape` from the game menu and course selector) | Any original counterpart | `Start` of a Championship walked (`frontend-edges-split` capture 44) | The original starts the race; the box exists only natively | The edges are native-defined | Remove them when the race modes are implemented (later PR) |

## Binding changes for new and first-run drivers (2026-11-30)

The binding capture (`0x42ba60`) is a blocking loop that polls the DirectInput
keyboard state (`FUN_0042b730`, `GetDeviceState` at `0x42b6cd`) for up to
20,000 ms without pumping messages. **Observed:** with `MENU_KEYS=1` the QA
`dinput.dll` shim reports `Q` and `W` from `GetAsyncKeyState` outside a race,
and a held `W` sent by the Win32 `SendInput` helper binds it. XTest keys did not
(shim loaded, original stayed in capture).

Scenarios `frontend-edges-drivers` and `frontend-edges-first-run`
(`original_dinput_keys`) now bind `W` to `Throttle` of a new driver and a
first-run driver. Runs `20261130T110710Z-1397329` and
`20261130T110551Z-1395624`: every step (27 and 11) has no pixel over 8 levels
outside the pointer box, including `Cancel` and `Escape` opening
`Cancel changes?` and `Escape`, `No`, `Yes` in it. Wine profile restored by the
walk script. This supersedes the blocked group of 7 edges above; native needed
no change.

```sh
python3 analysis/qa_harness/build_shim.py
winegcc -o analysis/raw/mcr03-win32-sendinput.exe \
  analysis/scripts/mcr03-win32-sendinput.c -luser32
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-edges-first-run.json
python3 analysis/scripts/mcr_frontend_walk_original.py \
  frontend-edges-first-run=<native capture directory>
```


## Full driver list (2026-12-02)

The original was launched with eight synthetic drivers, Alpha through Hotel,
using the isolated runner and read-only media. In run
`20261202T152848Z-3818391`, Drivers opened with no highlighted row; selecting
first and eighth rows worked, as did selecting the eighth driver in the picker.
In run `20261202T153255Z-3825114`, with no row selected, `Controls`, `Delete`
and `New Driver` left the full list open. Run `20261202T154006Z-3836090`
confirmed `New Driver` also leaves the list open after selecting the eighth
driver. A full list without a selected row ignores Controls, Delete and New Driver.
All three forced exits returned Wine
status 1; the saved prefix profile and registry files were restored byte for
byte and hash-checked.

Native previously highlighted the eighth row on opening, allowed a ninth driver
editor, and could open controls or deletion before a choice. The full list now
opens with no selection and those three actions are ignored until appropriate.
`frontend-parity-eight-drivers` exercises the path and checks the list region.
Eight original/native comparisons: the initial Drivers screen has no differing
RGB565 pixels; first and eighth selection, the two picker states, and the three
ignored-action states differ in 187, 194, 196, 147, 187, 145 and 182 pixels
respectively, all within the pointer bounds.
The original captures remain ignored under the run directory; the matching
scenario has a completed-run integrity marker.
