---
title: "Driver emblem and car paint"
summary: "Emblem click handler, cycle order, collision rule, persistence in record byte 0x7d, and its use as car paint in the selector and race."
category: evidence
status: current
tags:
  - frontend
  - emblem
  - profile
  - vehicle
  - evidence
---

# Driver emblem (controls `0x439`..`0x440`)

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English. Addresses below are RVAs (image base `0x400000`), read with
  `objdump -d -M intel`.
- Headless runner (`run-mcr03-wine.sh --drive`), disposable profile restored
  afterwards. Runs `20261128T155411Z-2434361` (single driver, emblem byte reset
  to `0xff`) and `20261128T155918Z-2439556` (four drivers `Player`..`Player4`
  with bytes `ff ff 03 03`).

## Static reading

The value is the player record dword `+0x10` (stride `0x6c`), range `0..12`.

| RVA | Behaviour |
| --- | --- |
| `0x2ec3d` (table `0x2f004`) | Click on `0x439 + p`: locally `value = next(value)`, stop the hint, redraw. In a network game a non-host sends a request instead (`0x365f0`). |
| `0x2fda0` | `next(v)`: `13` wraps to `0`; while any of the eight records holds `v` (the clicking one included) increment and wrap. No backwards step. |
| `0x2e377..0x2e3ee` | On opening a setup, a record with a driver takes profile byte `+0x7d`, or `8` when it is `0xff`. |
| `0x2e3f6..0x2e45a` | Present players holding an equal value are then moved with `next`. |
| `0x2e4c9..0x2e5df` | Single Player: the "Click here" flag is set exactly when byte `+0x7d` is `0xff`. When record byte `+0x7e` is not zero the value comes from the saved championship instead. Multiplayer setups clear the flag (`0x2e4bd`). |
| `0x304a0`, `0x30045` | The hint (string `0x166`) toggles every twelfth dialog tick and is drawn over the 62x44 image at the control origin. |
| `0x2e675..0x2e6c0` | Loads thirteen images through table VA `0x46cb64`: DAT 125, 128, 127, 126, 129, 130, ..., 137. |
| `0x2faac..0x2faf4` | Writes `value` to byte `+0x7d` of every player's driver and saves the record (`0x40350`). |
| `0x1d34..0x1d5f` | The car picker passes the value as variant to `FUN_0044ee10(model, variant)`. |
| `0x220b1`, `0x223aa`, `0x227c4`, `0x22b14` | Race setup passes player `+0xc` (model) and `+0x10` to `FUN_00407ce0`, which resolves the mesh with `FUN_0044ee10` (`0x8075`). |

So the emblem is the car paint: DAT mesh `ids[model][value]`. The eight times
thirteen meshes share vertices, face indices, corner counts and component
groups within each model (checked with the native decoder); only paint data
differs.

## Observed

- A never-chosen driver shows DAT 133 (value 8, yellow) with a blinking red
  `Click here!`. The first click shows value 9 and ends the hint.
- Thirteen clicks give `9, 10, 11, 12, 0, 1, 2, 3, 4, 5, 6, 7, 8`; the
  fourteenth gives `9`. All thirteen images equal the table above except for
  the pointer.
- `Tab`, `Space` and `Right` changed nothing and no focus mark appeared.
- After a click the previously highlighted `Ok` is no longer highlighted
  (`emblem_click01`): the pointer moved the focus to the emblem.
- `Cancel` then `Yes` leaves byte `+0x7d` unchanged; reopening shows the old
  value and, if it was `0xff`, the hint.
- Time Trial `Ok` stores the value (read back from the profile); reopening shows
  it without hint.
- Selector previews with values 0, 4 and 10 show tan, red and green-flame
  paint. A Time Trial race on course 0 with value 4 shows the red Micro.
- Split screen with stored bytes `ff ff 03 03` opens as `8, 9, 3, 4`. Player 1
  clicked: `10` (9 is taken); player 2: `11`; player 1: `12`. No hint. The
  profile was unchanged on the Championship options box and held `12 11 03 04`
  after its `Ok`.
- An earlier lobby run kept the host's chosen emblem across sessions
  ([network note](FRONTEND-NETWORK.md)).

## Native

- `next_frontend_emblem`, `frontend_emblem_art_index` and the setup and lobby
  control of player 1 and split-screen controls of players 1 to 4 (collision
  rule included, see [local players](FRONTEND-LOCAL-PLAYERS.md)) (focus without a mark; keys reach and
  activate it too, see [keyboard](FRONTEND-KEYBOARD.md)); hint toggling every
  600 ms (twelve 50 ms ticks, not timed in the original).
- The value is read from and written to record byte `+0x7d`; it paints the
  picker preview and the Time Trial car. The race viewer's destruction and A1
  checks now depend on the model only, not on the paint.
- Parity rows `emblem_*`; scenarios `frontend-parity-emblem` and
  `frontend-emblem-race`.

## Store point after the options boxes

Static (instructions only). `0x42f840` switches on the game type (table
`0x42fb88`): the New Championship, split Championship (`0x89`), Versus (`0x7E`)
and Fun (`0x79`, object `+0x1780`) cases run their dialog and then all reach
`0x42fa76`. That loop writes byte `+0x7d` for every present player
(`0x42fa76`..`0x42faf4`) **before** the dialog result is tested (`0x42fafa`).
So `Cancel` followed by `Yes` on an options box stores the emblems too; only
`No` on `Savegame will be lost!` returns without storing (`0x42fa25`). `Cancel`
on the setup screen itself is a different path and keeps the old value
(observed). Native now stores on `Yes` from the three options boxes (tests in
`frontend_navigation_test`).

**Observed** 2026-11-29 (run `20261130T012122Z-774114`): the profile file was
read after each step. After an emblem click and `Ok`, byte `+0x7d` was unchanged
with the options box open and still unchanged after `Cancel`; after `Yes` it
held the new value (5 to 6 from Championship Options on Single Player, 6 to 7
from Fun mode options on split screen). The Championship `Yes` also rewrote the
stored player slot `+0xb`. Versus and split Championship were not repeated.

## Paint comparison

Run `20261129T151929Z-4172993` cycled the emblem through all thirteen values on Single Player setup
and captured the Time Trial car selector: Micro with value 9, and models 1 and
2 with each of the other twelve values (25 captures). Scenario
`frontend-parity-paints`, rows `paint_*`: with the angle fitted per capture over
360 integer angles, every full frame differs only inside the pointer sprite.
Together with the paint 8 captures of the eight models and one paint 11
capture, all thirteen values are compared, but not every model with every
value (104 combinations).

## Unverified or not implemented

- Players 5 to 8 (network only) are not modelled.
- Network requests and synchronisation of emblems.
- Network games' store point; Versus and split Championship store points are
  static only ([below](#store-point-after-the-options-boxes)).
- The saved-championship source (byte `+0x7e`) is not modelled.
- Emblem hover queuing 192 is observed; no sound on click is static
  ([audio note](FRONTEND-AUDIO.md)).
- Garage and game menu were not examined for a use of the paint beyond the car
  selector; race paint was observed for one model and value only.
