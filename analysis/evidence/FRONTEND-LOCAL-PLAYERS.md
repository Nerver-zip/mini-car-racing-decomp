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
Eight `>` clicks showed eight further Fun tracks. The full list and the other
two games are in the Fun-mode course selector section below.

## Fun-mode course selector ("Fun tracks", modes 7 to 9)

### Static reading

Same executable; RVAs.

| RVA | Behaviour |
| --- | --- |
| `0x4d4e..0x4d6c`, `0x4dc8..0x4e24` | Modes 7, 8 and 9 force league `-1`, clamp a stage of 11 or more to 10, disable `0x455` and `0x456`, hide the captions `0x573` and `0x574` and put string `0x150` into `0x57A`. |
| `0x552b..0x5540` | The draw routine skips the record values `0x520` and `0x521` for these modes. |
| `0x4f7d..0x4f9e` | The control handler uses 11 stages in these modes (5 otherwise). |
| `0x4fdd..0x505c`, `0x51c7..0x524c` | `<` and `>` stop at the first and last stage; a press at the end redraws without restarting the preview. |
| `0x5267..0x5281` | `Random`: `rand() % 11`; no league draw when the league is `-1`. |
| `0x4ed80..0x4ede4` (VA `0x46cf78`, 12-byte triples) | With league `-1` the preview getters index by stage only: overlay DAT 92..102 over landscapes `104,106,103,106,104,105,108,106,106,105,106`. The game mode is not an index, so the three Fun games share one list. |
| `0x19339..0x1933f` | A new game (not a load) zeroes league and stage. |
| `0x5880..0x5941` | `Cancel` opens `Really exit game?` (`0xD1`), with no mode test. |

### Observed

Two further runs of the same runner and options, one synthetic driver: run ids
`20261128T232044Z-3042626` (Deathmatch) and `20261128T233035Z-3061443`
(Capture the Flag, then Keep the Flag). Local, ignored captures:
`analysis/raw/qa-harness/frontend-fun-tracks/` `run1`, `run2` and
`sequence/`. The previous profile was restored (same SHA-256 as above).

- Each of the three games opened `Select a course` with `Fun tracks`, dimmed
  `<<` and `>>`, no record captions or values, on the first track. This held
  for Keep the Flag after a Capture the Flag game was left on another track.
- Each game offered the same 11 tracks in the same order under `>`; a further
  `>` kept the eleventh.
- `<` on the first track and clicks on `<<` and `>>` left the track unchanged
  (disabled-arrow clicks sampled in all three games).
- `Random` kept the screen and chose Fun tracks, including repeats.
- `Cancel` shows `Really exit game?`. `No` returned to the same track
  (Deathmatch, Keep the Flag); `Yes` opened the main menu (Capture the Flag).
- `Ok` started a race (Deathmatch, Keep the Flag; the race was not examined).
- Preview animation: every sampled course frame of both runs equals a native
  state of its track (11 Fun previews, 256 phase/direction states each) with
  no pixel differing by more than one RGB565 level, so the overlay formula of
  [preview timing](FRONTEND-PREVIEW-TIMING.md) applies. Cadence was not timed.
- A disabled arrow equals the enabled one at quarter brightness over its 56x32
  template rectangle.

## Native

- Fun `Start` of the last player opens the "Fun tracks" selector with the 11
  tracks, the end clamps, disabled league arrows, one-draw `Random`,
  `Cancel` box and the preview. `Ok` shows the unsupported notice, whose `Ok`
  returns to the selector. No Fun race is run. Scenario
  `frontend-parity-fun-tracks`; parity rows `fun_tracks_*`.
- Combos, both boxes, compaction, stored slots (profile bytes `+0xb..+0xe`),
  split-screen names, four emblems with the collision rule, computer slider
  maximum, per-player selector, game menu, garage and Controls turns, and the
  Versus course selector. Emblems are stored for all present players.
- Racing is not implemented. Championship `Start` of the last player, and `Ok`
  of the Versus and Fun course selectors, show the native notice; its `Ok`
  returns to the screen it was opened over, with the setup kept.
- Scenarios `frontend-parity-local-players`, `-championship` and `-fun`
  (synthetic seeded profiles); parity rows `local_*`.

## Comparison

63 `local_*` checkpoints compared: mean 0.10% differing pixels, worst 0.85%. Residuals are
the game pointer, car previews at an unfitted angle (one angle is fitted per
model and paint) and the animated course preview at a fixed phase.

31 `fun_tracks_*` checkpoints: mean 0.29%, worst 0.90%; caption and record
regions are identical. Residuals are the preview, held at phase 0 natively,
and the game pointer.

## Inferred, unverified or not implemented

- Fun tracks: the `Random` draws after other generator callers (the
  [unseeded generator](FRONTEND-PREVIEW-TIMING.md#time-trial-course-sweep-and-generator-seed)
  is established), the track kept after a race, the
  network selector, keyboard input and the absence of a preview restart on a
  clamped `<`/`>` (static only) are **unverified**. Native keeps showing the
  notice for a network Fun game.
- Emblem store point for Fun mode is static only
  ([emblem note](FRONTEND-EMBLEM.md#store-point-after-the-options-boxes)).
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

## Game-menu routes in split-screen Championship and Fun (2026-11-30)

Pinned EXE/DAT, English, two synthetic local drivers (`Alpha`, `Bravo`),
headless runs `20261130T041305Z-986210` and `20261130T041848Z-993573` (first
set) and `20261130T043302Z-1008194` (player 2). Prefix profile restored.

**Observed**

- Split-screen Championship (both players) and Fun (both players) follow the
  Versus and single-player game-menu routes: `Upgrade`/`Ok`,
  `Select car`/`Cancel`, `Options`/`Ok`, `Controls`/`Cancel`, `Escape`/`No`,
  `Quit`/`No`, observed for both players of both modes (split-screen
  Championship player 1 in run `20261130T041305Z-986210`).
- `No` after `Quit` or `Escape` keeps the earlier focus.
- After player 1 closes `Select car` with `Cancel` (`Buy car` dimmed for the
  owned car), player 2's first selector opens with `Buy car` still dimmed and a
  click does nothing; `>` or `<` enables it. A new session opens it enabled.
- Fun player 2: selector `Cancel`, `No`, `Cancel`, `Yes` opens the main menu.

**Native** now keeps the focus and the dimmed button (navigation test;
scenarios `frontend-parity-local-menus`, 37 checkpoints, and
`frontend-parity-local-second-menus`, 42). With one RGB565 level allowed,
differences are the pointer, the course preview phase in game menus and the car
angle in selectors (at most 189 pixels outside the preview box on selector
frames without a menu).

**Not captured:** menu child routes of players 3 and 4 and `Escape` on a second
player's selector. Championship player 1's `Upgrade`, `Options`, `Controls`,
`Escape` and `Quit` frames are not in the rerunnable scenario; they were
compared once, before the focus correction, and differed after `Escape`/`Quit`
`No` only in that focus.

## Garage money and car slots for participant 1 (round 10, 2026-12-08)

Observed in the two-driver Fun runs of the MCR-13 harness (`mcr13-armor-p1-diag-b`, captures at 121 to 139 s;
`mcr13-p1-armor-m2-a`, captures at 127 to 141 s; runtime-traces `followup/20261208T060529Z-389391` and
`20261208T063542Z-422202`, ignored):

- Participant 1's garage shows its own credits: 150200 after a Micro (9800) bought from 160000, and 141000 after a
  Streetcruiser (15000) and Active armor (4000). The seed writes credits only for championship records, so these
  Fun records do not depend on it.
- A Micro has no Special slot (the bottom slots are "Extra position only"). Special cell 2 (Active armor) on a
  Micro reads `Not available for this car!`; on a Streetcruiser (model 2) the purchase registers.
- The harness steps participant 1's selector with `>` before `Buy car` (`--model1`), so a Special purchase for
  participant 1 needs `--model1 2`.
