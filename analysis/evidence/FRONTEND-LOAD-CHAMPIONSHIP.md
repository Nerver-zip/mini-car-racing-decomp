---
title: "Saved championship and Load Championship"
summary: "When the original writes, offers, loads and erases a saved championship, its record layout, the original saves that confirm it and the native boundary."
category: evidence
status: current
tags:
  - frontend
  - profile
  - championship
  - evidence
---

# Saved championship and Load Championship

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`). Addresses are RVAs (image base `0x400000`), read with
  `objdump -d -M intel`.
- `run-mcr03-wine.sh --drive /mnt/asphalt`: headless Xvfb, network unshared,
  synthetic profile with one driver `Alpha`. The previous profile was restored
  byte for byte (SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`).
- Local, ignored captures and saves:
  `analysis/raw/qa-harness/frontend-championship-save/`.

## Static reading

| RVA | Behaviour |
| --- | --- |
| `0x1c130..0x1c214` | Writer. Reads the human driver's record, sets bytes `+0x7e` (league) and `+0x7f` (difficulty), dword `+0x80`, and for eight participants money, name index, 0x40-byte car block and start slot (`+0x84`, `+0xa4`, `+0xc4`, `+0x2c4`), then saves the record. |
| `0x40350..0x40380` | Record save: copies the record and writes the whole `0x1a54`-byte file. |
| `0x19f4a..0x1a205` | The only call of the writer. After the tenth race the league is raised; the writer runs when a participant is left, the league is not 8 and the game mode is 1 (single-player championship), before the New League dialog. |
| `0x19313..0x19324` | Game mode 2 becomes 1 and calls the reader. |
| `0x1c220..0x1c35d` | Reader: league, difficulty, cursor and the per-participant fields; computer names are rebuilt from their indices. It does not write the race counter or points. |
| `0x2e4c9..0x2e56b` | Single Player setup enables control `0x437` when record byte `+0x7e` is not zero and hides `0x4DD`/`0x4DA` otherwise. |
| `0x2e571..0x2e5c8` | With a save: `0x4DD` shows string `0x146 + league`, `0x4DA` the money `+0x84`, and the emblem is car-block word 1 of participant 0. |
| `0x2ea05..0x2ea54` | An enabled Load button is preselected (game mode 2). |
| `0x2f8e6..0x2f9c5` | `Ok` with New Championship and byte `+0x7e` set: box `0xD1` with string `0x144` `Savegame will be lost! Continue?`. `Yes` clears byte `+0x7e` and saves; `No` returns to the setup. |
| `0x1c513..0x1c5b3` | The game menu shows the rank line for game mode 1 and the points needed for mode 5 (except league 7). The difficulty is not tested. |

Static only: losing a league leaves the pilot without a participant and skips
the writer, and finishing the last league (8) skips it too, so an earlier save
stays in both cases. No other store to record bytes `+0x7e..+0x2e3` was found
besides adding and deleting drivers, which zero or move whole records.

## Observed

### State injection

Normal input cannot qualify, so memory of the running original was changed with
`analysis/scripts/mcr03-win32-memory.c`; the executable was not patched. The
championship object was located in a memory dump by its eight participant
records. Written values:

- before shopping, the human's money (`+0x33ec`) set to 60000;
- before the last race, the race counter (`+0x3058`) set to 9 and the human's
  points (`+0x33f0`) to 100000.

The promotion, the money, the standings and therefore the saved computer fields
are **not** results of play. The cars were bought with the original's selector
and garage, and the file was written by the original's own writer. The results
and rating dialogs still read `1. race` and `1 of 10` after the injection.

### Save A

Run `20261129T011238Z-3219532`: Medium, car 1, emblem 10; front rocket level 3,
rear oil level 1, Ram-Booster, special list cell 2 level 1, motor 2, armor 1,
tires 3; one canceled race; `Qualified for a new league! Next league: League B`.

- The file had changed while the New League dialog was open: league `1`,
  difficulty `1`, cursor `23`, money `29700`, car block
  `1,10,1,0,3,2,3,3,-1,0,-1,0,1,1,0,1`. The block equals the memory block read
  before the race, and each value matches the purchases.
- After `Quit`, Single Player shows `Load Championship` enabled and selected,
  the saved emblem, `League B` and `29700`.
- `Ok` opens the game menu with `29700 $`, points `0`, `Rank 1/1. race`,
  `League B`; the garage shows the saved parts. Leaving did not change the file.
- `New Championship`, `Ok` opens the confirmation; `No` returns with New
  Championship still selected. `Ok` again and `Yes` open Championship Options,
  and exactly one byte of the file changed: record `+0x7e`, `1` to `0`.

The 2026-11-28 sample of the [post-race note](FRONTEND-POSTRACE.md) (Easy,
`+0x7e=1`, `+0x80=14`, money `3700`) agrees with this layout: `+0x80` is the
name cursor, not a course.

### Saves B1 and B2

Run `20261129T014808Z-3281543`: Hard, car 4, emblem 12; laser level 1, weapon
cell 3 level 2, weapon cell 5 level 1, rear cell 3 level 2, Active armor, Nitro
level 2, armor 4, motor 3, tires 1. Money was set to 100000 before buying the
car. Two injected promotions in one championship:

| Save | `+0x7e` | `+0x7f` | `+0x80` | Money | Human car block |
| --- | --- | --- | --- | --- | --- |
| B1 | 1 | 2 | 34 | 22250 | `4,12,4,1,1,3,4,1,2,2,6,1,3,2,1,2` |
| B2 | 2 | 2 | 39 | 22450 | unchanged |

The block equals the memory block read after shopping. Each purchase maps to one
word, including weapon ids 4, 2 and 6 for list cells 0, 3 and 5, Active armor
`1` and Nitro id `1`. After B2 the setup shows `League C` and `22450`; the
loaded game menu and garage show the saved state, and `Select car` shows
`Old car 45725`, `Total money 68175`. Loading and leaving did not change the
file. With the race counter set to 3 in memory, quitting and loading again
showed `1. race`. The Hard single-player menu shows `Rank 1/1. race`.

## Native

- Saves A, B1, B2 and the post-race Easy save all decode (checked once with a
  local program).
- `AsphaltDuellSaveFile::championship` decodes the
  [record layout](../../formats/ASPHALT-DUELL-PROFILE.md); out-of-range data is
  refused and keeps Load dimmed.
- `Load Championship` is enabled and preselected for a decoded save. The setup
  shows its emblem, league and money. `Ok` restores league, difficulty, money,
  car, loadout and paint into the game menu, garage and car selector.
- The confirmation box is reproduced; `Yes` clears byte `+0x7e` only.
- Native never writes a saved championship: the original writes one only after
  race results, and native has no championship race. `Start` shows the
  unsupported notice. Garage changes after a load are not persisted, like the
  original before its next promotion.
- The game menu now shows the rank line for single player and `Needed` only
  from the split screen (it previously followed the difficulty). The reference
  `game_menu_1700` is a split-screen capture and is now compared with
  `frontend-parity-split-championship`.

## Game menu picture and the Moon league

Static (instructions only). The game menu draws control `0x451` from
`[dialog+0x1764]` = {league, race}: overlay through `0x44edc0`, background
through `0x44ed90`. Both read the 12-byte records at VA `0x46cbb8` (ten per
league): {track, overlay DAT, background DAT}. Leagues 0..6 give tracks
`5*league + race%5`, overlays `52..86`; league 7 gives tracks 35..39, overlays
87..91 and background DAT 107 for every race. Native shows the first race of the
league (DAT 87 over 107 for Moon), as it has no later race. Seeding league 7 in
a copy of the load scenario showed a lunar landscape with a track outline in
native.

**Observed** 2026-11-29 with a **state-injected** save (synthetic profile,
league 7; run `20261130T012122Z-774114`): the original shows `Moon` on the setup
and the lunar picture on the game menu. In a 258x129 crop of the preview, all
33,282 pixels match, within one RGB565 level, one of five native preview phases;
the 28,677 pixels equal in all five have no mismatch. The best single phase (192)
differs in 87 pixels. The animation phase was not otherwise fitted.

## Comparison

Native scenarios `frontend-parity-load-championship` and `-hard` seed synthetic
records with the human fields of saves A and B2. Parity rows `load_champ_*`: setup, game menu,
confirmation box and Championship Options are identical to the original
captures; the garage and the setup after `No` differ only by the game pointer
(0.06% and 0.03%). The Hard setup and garage differ only by the pointer. Residuals of
the other Hard rows: the game-menu course preview is at another animation phase
(0.93%), and the car selector (2.97%) differs by the unfitted car angle, the
pointer and the `Cancel` button, which this original capture shows highlighted
while four earlier captures of that screen do not (**unexplained**). Its money
rows are identical, including the trade-in value 45725.

## Inferred, unverified or not implemented

- The dwords at `+0x2c4` are the start-slot indices of the static reading in the
  [function map](../../docs/FUNCTION_MAP.md); no loaded race was observed.
- The reader does not write the race counter; the one injected check above
  showed the first race, as native always does. Loading after a real race in
  the middle of a league was not tried.
- League 7 (`Moon`) saves: no such save was produced by the original itself.
- The split-screen championship is never saved (static).

```sh
xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-parity-load-championship.json
xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-parity-load-championship-hard.json
python3 analysis/scripts/mcr_frontend_parity.py
```
