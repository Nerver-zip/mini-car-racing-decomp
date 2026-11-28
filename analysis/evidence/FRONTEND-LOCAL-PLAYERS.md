---
title: "Local players 1 to 4"
summary: "Multiplayer entry combos, refusals, stored slots, emblem collision, per-player car and game-menu turns and the course selector after the last Start."
category: evidence
status: current
tags:
  - frontend
  - multiplayer
  - profile
  - evidence
---

# Local players on one computer

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`). Addresses are RVAs (image base `0x400000`), read with
  `objdump -d -M intel`.
- `run-mcr03-wine.sh --drive /mnt/asphalt`: headless Xvfb, network unshared.
  Synthetic profiles with drivers `Alpha`, `Bravo`, `Charlie`, `Delta`; the
  previous profile was restored afterwards (SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`).
- Local, ignored captures: `analysis/raw/qa-harness/frontend-local-players/`
  `run1` to `run3` with their `drive.log`.

| Run | Run id | Starting slots `+0xb..+0xe`, emblem bytes | Subject |
| --- | --- | --- | --- |
| run1 | `20261128T204356Z-2770748` | `0,-1,-1,-1`; `ff ff 03 03` | combos, refusals, gaps, four-player Versus |
| run2 | `20261128T205549Z-2792044` | left by run1 | restart, pilot, two players after four, Championship |
| run3 | `20261128T210148Z-2802693` | `0,1,-1,-1`; `00 04 03 03` | two-player Fun mode, one-player Versus |

## Static reading

| RVA | Behaviour |
| --- | --- |
| `0x30760..0x3097f` | Fills combos `0x42B..0x42E` with the driver names and `<No Player>` (string `0x3f8`) from profile bytes `+0xb..+0xe`, signed. Player 1 with `-1` shows the first driver; players 2 to 4 with `-1` show `<No Player>`; an index above the driver count is clamped to `<No Player>`. |
| `0x30990..0x30b17` | `Ok`: count the selections; none gives box `0xD2` with string `0x3ed`. Otherwise gaps are closed and a driver selected twice gives string `0x3ee`. |
| `0x30b6c..0x30bae` | Writes the four compacted slots back to `+0xb..+0xe` (before the network branch). |
| `0x429a7` | The same byte `+0xb` is the Single Player pilot. |
| `0x2e377..0x2e45a` | A setup loads each present player's emblem byte `+0x7d` (`0xff` gives 8), then moves every other player holding an earlier player's value to the next free value. |
| `0x40200..0x4029e` | Deleting a driver moves later records down; this routine does not touch `+0xb..+0xe` (other writers were not searched exhaustively). |
| `0x4d800` | Versus computer opponents: `8 - players`. |
| `0x4d10..0x4e24` | Course selector: modes 7 to 9 use the "Fun tracks" caption (string `0x150`), hide the record fields and the league arrows; other modes show records. |

## Observed

### Multiplayer entry (`0x67`)

- Every combo lists all drivers, then `<No Player>`, whatever the others hold.
  Rows are 16 pixels; the highlight marks the current selection and does not
  follow the pointer.
- All four `<No Player>`, `Ok`: `Please select at least one driver!`. One driver
  twice: `You cannot select a driver twice!`. `Ok` returns with the combos kept.
- `<No Player>`, Bravo, `<No Player>`, Delta opens the split screen with Bravo
  and Delta as players 1 and 2. Reopening `0x67` shows them compacted.
- `Cancel` keeps nothing: reopening shows the earlier selections.
- The file was not rewritten by `0x67` `Ok`; it held the new slots after a mode
  options `Ok`. Players 2 to 4 survived a restart. Choosing Bravo in the Single
  Player picker made Bravo player 1.

### Split screen (`0x73`)

- Names and emblems of present players only; absent positions are black and a
  click on one changed nothing visible.
- Stored `ff ff 03 03` opens as `8, 9, 3, 4`. One click each on players 1 to 4
  gave `10, 11, 5, 6`.
- Two players after four: seven clicks on player 1 (from 10, player 2 on 11)
  ended on 5, the value the absent player 3 had held. Only present players take
  values.
- After a Versus options `Ok`, and after a Championship options `Ok`, bytes
  `+0x7d` held every present player's value. Fun options were not separable in
  run3 (unchanged values).

### Turns

- Versus, four players: computer slider 4. Each player's selector shows that
  driver's name and paint, opens on the Micro with the full starting money, and
  `Buy car` opens that player's game menu with the remaining credits.
- `Start` there opens the next player's selector. Selector `Cancel` for player 2
  shows `Really exit game?`; `No` returns to that selector.
- `Controls` is titled `Configuration for <that driver>`. All drivers had the
  same default keys and no conflict notice appeared. The options panel is shared:
  a shadow toggle by player 3 showed in player 4's panel. The garage shows the
  player's name and credits.
- Championship, two players: 11500 each, game menu rows `Credits`, `Points`,
  `Needed` 1800, `League A`.

### Start of the last player

| Mode | Observed |
| --- | --- |
| Championship | race, split screen |
| Versus (one and four players) | `Select a course` (League A, records, `Random`), then `Ok` starts the race |
| Fun mode (Deathmatch, two players) | `Select a course` titled `Fun tracks`, league arrows dimmed, no record fields |

Versus and Fun course selector `Cancel` shows `Really exit game?`. In Versus,
`No` returns with `Cancel` highlighted; in Fun, `Yes` opens the main menu.
Eight `>` clicks showed eight further Fun tracks; the total (static clamp
suggests 11, **inferred**) and the sets of the other two Fun games were not
captured.

## Native

- Combos, both boxes, compaction, stored slots (profile bytes `+0xb..+0xe`),
  split-screen names, four emblems with the collision rule, computer slider
  maximum, per-player selector, game menu, garage and Controls turns, and the
  Versus course selector. Emblems are stored for all present players.
- Racing is not implemented. Championship and Fun `Start` of the last player,
  and `Ok` of the Versus course selector, show the native notice; its `Ok`
  returns to the screen it was opened over, with the setup kept.
- Scenarios `frontend-parity-local-players`, `-championship` and `-fun`
  (synthetic seeded profiles); parity rows `local_*`.

## Comparison

62 checkpoints compared: mean 0.10% differing pixels, worst 0.85%. Residuals are
the game pointer, car previews at an unfitted angle (one angle is fitted per
model and paint) and the animated course preview at a fixed phase.

## Inferred, unverified or not implemented

- The Fun-track course selector is not implemented; native shows the notice from
  the game menu instead (**missing**).
- Emblem store point for Fun mode (**inferred** from the other two).
- What follows a race for several players (whose menu, second-race selectors)
  was not mapped; native stays on the last player's menu after the notice.
- Selector `Cancel` then `Yes` for players 2 to 4 (**inferred**).
- Network games with several local players: native's lobby models the host
  only. Network Versus course selector not implemented.
- Native writes the profile on each screen change, earlier than the original.
- Rebinding a key was not possible in this runner; per-driver capture relies on
  the screen title and the stored record layout.
- Course selection shared between the Time Trial and Versus selectors, combo and
  box sounds, keyboard handling of the combos: **unverified**.
- A Versus course selector with an existing record was not captured; showing it
  follows the static reading.
