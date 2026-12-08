---
title: "Three-driver Fun route and three-car Disruptor pilot"
summary: "Menu route, profile seed, key bindings and grid for three local drivers in Fun Deathmatch; the shim, replay and route changes for a three-car capture; the captured Disruptor pass through two parked cars (observed, native-compared on every car); the first launch that timed out in the menus; and what remains unverified."
category: evidence
status: current
tags:
  - qa-harness
  - frontend
  - multiplayer
  - fun-mode
  - disruptor
  - combat
---

# Three-driver Fun route and three-car Disruptor pilot

Pinned: `AsphaltDuell.exe` SHA-256 `75df2508…18af`, DAT SHA-256 `0ee5d9ef…5ca4`,
English, world 41 (first Fun track). Addresses are RVAs unless noted.

Labels: **observed** (seen in an executed Original run or a scenario file that was
executed), **prepared** (the shim wrote the state before the tick, so the run is a
prepared run), **static** (pinned x86 or course data), **inferred** (from the frontend
graph or from the same click on another screen), **native-compared** (native replay
against the Original trace, exact field values listed in the run record).

## Summary

- Three local drivers in Fun Deathmatch reach the race. One launch with the route below
  captured (`mcr13-three-disruptor-diag-b`, 2026-12-08); an earlier launch with the same
  clicks timed out in the menus (`mcr13-three-disruptor-a`, no race). The cause of the
  timeout is not identified. The driver-1 and driver-2 turns (route rows 12 to 16) are
  therefore **observed** in one run, no longer inferred.
- The shim has a driver-2 key path (`P2KEY`, batch mode, DIK I/J/K/L, U, O). It is
  implemented but **not exercised**: no run steers driver 2, and the victims are parked.
- The shim places any participant at a prepared pose (`FUN_PREPARE_POSE_CAR1` to `7`,
  parked, no weapon), and the duel traces cover every participant (capped at eight).
- The native replay takes extra parked cars (`FUN_PAIR_EXTRA_CARS`), and the pair
  comparator compares every participant (`--extra-models`). `CombatScenario` is unchanged.
- **Result (observed, native-compared):** a garage-bought Disruptor fired by P0 passes
  through two aligned parked cars. P1 goes 60 to 20 at tick 528, P2 goes 60 to 20 at tick
  548, and P0 is not hit. The native three-car replay matches health, EMP, position and
  velocity of all three cars on 402 ticks each, and the projectile slots within 4.9e-9.
- The portable test `tests/combat_three_car_disruptor_test.cpp` still proves the rule on
  the production code without Wine. This run is the first Original evidence for the
  two-victim case.

## Route

Times are seconds from runner start, as in `analysis/qa_harness/fun_duel_run.py`
(`ROUTE`) and `build_route` in the same file (`drivers=3`, `buy1`). The purchase route
of the three-car run is the table below. The existing two-driver route used 6-second gaps
from 76 s; 4-second gaps stalled on the second driver's `Choose your car` screen in one run.

| # | Time (s) | Click (x,y) or key | Expected screen | Status and source |
| ---: | ---: | --- | --- | --- |
| 1 | 35 | intro skip, click (320,240) (or key Escape) | Main menu | **observed** (`fun_duel_run.py` ROUTE; `frontend-parity-local-players.json` step 0 uses Escape) |
| 2 | 48 | Multiplayer (82,155) | Multiplayer entry | **observed** (local-players scenario step 1) |
| 3 | 61 | Entry Ok (78,399) with stored slots `[0,1,2,-1]` | Split screen with three names | **observed** (`mcr13-three-disruptor-diag-b` reached the race with three names; `fun_duel_run.py` for two) |
| 4 | 66 | Split screen, Fun mode (531,411) | Split screen, Fun selected | **observed** (`frontend-parity-fun-tracks.json` step 3) |
| 5 | 68 | Split screen Ok (444,449) | Fun options | **observed** (`frontend-parity-fun-tracks.json` step 4) |
| 6 | 72 | Deathmatch radio (319,96) | Fun options, Deathmatch marked | **observed** (fun-tracks step 5). Radios: Deathmatch y 96-97, Capture 126, Keep 156. |
| 7 | 76 | Fun options Ok (245,302) | Vehicle selector, driver 0 | **observed** (fun-tracks step 6) |
| 8 | 73 | Fun options high money (555,259) (purchase route only) | Fun options | **observed** (`fun_upgrade_runtime.py`, `MONEY_HIGH`) |
| 9 | 79, 82, 85 | Driver 0 selector `>` three times (528,368), model 3 (Pickup) | Vehicle selector, driver 0 | **observed** (`fun_purchase_contact_run.py --model`) |
| 10 | 91 | Driver 0 Buy car (439,432) | Championship menu, driver 0 | **observed** (`mcr13-disruptor-m3-a`) |
| 11 | 97, 103, 109 | Garage (170,441); Weapon cell 5 (318,402) = Disruptor; Back (596,456) | Championship menu, driver 0 | **observed** (`mcr13-disruptor-m3-a`) |
| 12 | 115 | Driver 0 Start (55,440) | Vehicle selector, driver 1 | **observed** (`fun_duel_run.py`, two-driver Fun capture) |
| 13 | 121 | Driver 1 Buy car (439,432) | Championship menu, driver 1 | **observed** (`fun_duel_run.py`; `mcr13-disruptor-m3-a`) |
| 14 | 127 | Driver 1 Start (55,440) | Vehicle selector, driver 2 | **observed** (`mcr13-three-disruptor-diag-b`). The same click is **observed** for every non-last Start in four-player Versus (local-players steps 40, 52, 57). |
| 15 | 133 | Driver 2 Buy car (439,432) | Championship menu, driver 2 | **observed** (`mcr13-three-disruptor-diag-b`); **observed** for the last driver in four-player Versus (local-players step 58). |
| 16 | 139 | Driver 2 Start (55,440) | Course selector, "Fun tracks" | **observed** (`mcr13-three-disruptor-diag-b`); the same click is observed for the last driver in Versus (step 61). |
| 17 | 145 | Course selector Ok (443,449) with world 41 selected | Race starts | **observed** (`mcr13-three-disruptor-diag-b`; fun-tracks step 35 for two drivers). World 41 is the first Fun track (the eleven Fun tracks are worlds 41 to 51, `QA-HARNESS.md`). |

Rows 1 to 7 and 17 are the two-driver route; rows 9 to 16 are the purchase route with
`--drivers 3` (`build_route` in `fun_duel_run.py`). Rows 14 to 16 are the third-driver turn.
The clicks and times are those of the captured run's manifest route.

Launch record (both use `fun_purchase_contact_run.py --buy weapon:5 --drivers 3 --model 3`,
P0 pose `5482646,-2439214,0,3141593,-1000000,0` at tick 499, P0 front tap 500:506):

| Run | Captures | Outcome |
| --- | --- | --- |
| `mcr13-three-disruptor-a` | none | **no race**. Runner timeout 600 s; the shim log holds only the hook install, and no pose line. Cause not identified (no menu frame was saved). |
| `mcr13-three-disruptor-diag-b` | 66, 74, 98, 116, 128, 136 s | **captured**, race entered, 181.8 s, profile restored by hash. The runner wrote one frame (the race screen); no menu frame was kept. |

Capture window: the prepared poses are written at tick 499 and the capture ends at tick
900. The race start tick is not measured (**unverified**; the trace starts at tick 0 with
the grid positions).

Native frontend note: `frontend-parity-local-players` ends at the Versus course selector;
native shows the unsupported notice for Fun and Championship starts. The original race is
not in the native frontend.

### Driver 1 and 2 setup (profile seed, not clicks)

Driver records are read from the isolated prefix profile
`analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini` (created by the runner; the runner
path is observed in `fun_duel_run.py`). Records and bindings are written by
`analysis/scripts/mcr-frontend-scenario.py::seeded_profile` with the seed dict. The
three-driver seed is `SEED3` in `analysis/qa_harness/fun_duel_run.py`
(**observed**: the writer and the seed were used by the captured run).

```json
{"drivers": [["Alpha", 0], ["Bravo", 4], ["Charlie", 8]],
 "players": [0, 1, 2, -1],
 "bindings": [[1, 0, 32], [1, 1, 17], [1, 2, 30], [1, 3, 31], [1, 4, 44], [1, 8, 45],
              [2, 0, 38], [2, 1, 23], [2, 2, 36], [2, 3, 37], [2, 4, 22], [2, 8, 24]]}
```

- Record `d` starts at profile byte `0x330 + d*0x2e4`; binding slot `s` at `+0x11 + 12*s`.
  Observed slot order (`formats/ASPHALT-DUELL-PROFILE.md`): 0 right, 1 up, 2 left, 3 down,
  4 left Ctrl (front 1), 8 left Alt (rear).
- Driver 1 values are the existing `P1_ISOLATED_BINDINGS` (W/A/S/D, Z, X; DIK 0x11, 0x1E, 0x1F,
  0x20, 0x2C, 0x2D). Driver 2 uses I/J/K/L, U (front 1) and O (rear): DIK 0x17 up, 0x24 left,
  0x25 down, 0x26 right, 0x16 front 1, 0x18 rear. **Inferred**: these codes are free in the
  shim's key map, and no route rebinds keys (driver 2 is not steered in any run).
- Emblem: Charlie 8 avoids the Alpha/Bravo values. **Inferred**: the collision rule moves
  duplicates to the next free value (FRONTEND-LOCAL-PLAYERS, `0x2e377..0x2e45a`).
- Prefix profile: the clean hash (`4cf7647c…`) was checked before and after each run and
  restored by hash afterwards, as `fun_standoff_run.py` does.

### Key bindings per driver

| Driver | Source of keys in the shim | Status |
| ---: | --- | --- |
| 0 | Arrows, Left Ctrl (front 1), Left Alt (rear): `QA_KEY_*` mask, `kbd_GetDeviceState` | **observed** (default bindings; `shim/dinput_qa_shim.c`) |
| 1 | `P1KEY` spans, DIK W/A/S/D/Z/X (batch only) | **observed** (`fun-duel-contact` runs) |
| 2 | `P2KEY` spans, DIK I/J/K/L/U/O (batch only) | **implemented, not exercised** (round 9); victims are parked in every run |

One DirectInput keyboard device is shared by all drivers. The game reads each driver's
bound DIK codes from the same `GetDeviceState` buffer, so every driver can be steered
independently only if the shim sets its own codes.

### Grid for three cars

World 41 start block, eight slots (decoded from the canonical DAT with the bounded
reader in `FUN-TRACK-WORLD-MAPPING.md`; these are payload floats, not poses):

| Slot | X | Y | Yaw | Use |
| ---: | ---: | ---: | ---: | --- |
| 0 | 5.482646 | -2.35 | 1.570796 | driver 0 (**observed** pose (5.482646, -2.439214) at tick 0) |
| 1 | 4.852646 | -2.35 | 1.570796 | driver 1 (**observed** tick-0 pose (4.852646, -2.439214) in the captured run) |
| 2 | 4.222646 | -2.35 | 1.570796 | driver 2 (**observed** tick-0 pose (4.222646, -2.439214) in the captured run) |

The grid heading is +Y (`fy` 1.0). The Disruptor lane of the captured run is different:
P0 is prepared at the car-0 cell facing -X (yaw 3141593), and P1 and P2 are prepared at
the next two cells on the same row, also facing -X (`FUN_PREPARE_POSE_CAR1/2`). The cells
are 0.63 units apart, and the parked cars never came into contact in the captured run
(their positions match the native replay exactly on every tick).

## Participant-count limits (Fun Deathmatch)

| Limit | Value | Status |
| --- | --- | --- |
| Local players on the entry screen | 4 combos, `<No Player>` allowed | **observed** (FRONTEND-LOCAL-PLAYERS; `frontend-parity-local-players` four-player route) |
| Fun options computer slider | none (Limit, Money and the three game types only) | **observed** (fun-tracks and FRONTEND-MULTIPLAYER-ROUTES "Fun options") and static (`0x180e0` reads limit and money) |
| Versus computer opponents | `8 - players` | **static** only (`0x4d800`); Versus, not Fun |
| Participant records in the coordinator | 8 (`FUN_0042e2b0`, `FUN_0041c220`, `FUN_004229f0` start map 0..7) | **static** (FUN-TRACK-WORLD-MAPPING) |
| Fun with 2 local players | works | **observed** |
| Fun with 3 local players | works in one run (`mcr13-three-disruptor-diag-b`); one launch with the same clicks timed out in the menus | **observed** (one captured run) |
| Fun with 4 local players | expected to work | **unverified**; not run in Fun (observed only in Versus) |
| Native harness | `combat_scenario_max_participants = 8` | **implemented** (`combat_scenario.hpp`); the replay and compare now take N cars |

## Shim changes (`analysis/qa_harness/shim/dinput_qa_shim.c`, round 9)

All changes are gated: unset keys change nothing, and a two-car run keeps the same
participant count, so its traces are unchanged. Built with `build_shim.py`; the DLL
(`analysis/raw/qa-harness/bin/dinput.dll`) is SHA-256 `65957c8b…6901896`, replacing the
round-7 build `f129c92c…` (the previous DLL is not kept in the repository).

1. **Per-driver key state for driver 2 (done, not exercised).** `P2KEY=START:END:0xMASK`
   (`g_p2_key_spans`, `lookup_p2_key_mask`); `kbd_GetDeviceState` sets DIK I, J, K, L, U and
   O from the mask bits, in batch mode only, as `P1KEY`.
2. **Prepared pose for cars 1 to 7 (done, exercised).** `FUN_PREPARE_POSE_CAR<N>=x,y,z,yaw,fx,fy`
   (micro-units) writes participant N at `FUN_PREPARE_POSE_TICK`, with its own applied flag,
   no weapon, and the same writer as car 0 (`write_pose_um`). A participant outside the race
   is refused with an `ERROR` line. Observed in the captured run: `FUN_PREPARE_POSE_CAR applied
   car=1` and `car=2` at tick 499.
3. **Trace all cars (done, exercised).** The four per-car traces (`fun_duel_pose.bin`, the EMP
   and recovery rows, `fun_duel_special.bin`) loop over `trace_participants(cptr)` (the
   participant count, capped at eight) instead of `i < 2`. The `>= 2U` gates are unchanged.
4. **Checked by reading.** `FUN_COLLISION_TRACE` is indexed by car pointer (generic).
   `FUN_PROJ_STATE` writes the car words of car 0 only (`cptr + OFF_COORD_CAR0`); it is not
   generalized, and no run has a victim that fires.

## Native and tool changes (round 9)

- `analysis/qa_harness/fun_pair_replay.cpp`: `FUN_PAIR_EXTRA_CARS="model,x,y,z,yaw,fx,fy[;...]"`
  adds parked participants 2, 3, ... (neutral script, P0's upgrade levels, no equipment);
  the shot output loops over all participants. The 23-argument form is unchanged. Regression
  on `mcr13-disruptor-m3-a` (two cars, copied to `/tmp`): players identical, projectile slots
  max 4.9e-9, the same as the recorded run.
- `analysis/qa_harness/fun_pair_compare.py`: `--extra-models` (participants 2 and up). Each
  start is the car's `FUN_PREPARE_POSE_CAR<N>` micro-unit pose from the manifest (exact, as
  the shim writes it) and otherwise its traced tick-0 pose. Players and special state are
  compared for every participant. A garage Active armor for P1 (`buy1` = `special:2`) sets
  `FUN_PAIR_P1_PROTECTION`. Results for participants 2 and up are compared, not only P0 and P1.
- `analysis/qa_harness/fun_duel_run.py`: `build_route(..., drivers=2|3, buy1=None)` with the
  shared `garage_visit` helper. The six routes checked before the change (no purchase,
  `weapon:5`, `weapon:6` with model 4, `defense:1`, `special:2`, control) are unchanged.
- `analysis/qa_harness/fun_purchase_contact_run.py`: `--drivers 3`, `--buy1`, `--p2-key`,
  the three-driver seed, and per-driver summaries in the manifest.
- `CombatScenario` (`combat_scenario.hpp`): **no change**. `tests/combat_three_car_disruptor_test.cpp`
  (CTest `combat-three-car-disruptor`) is unchanged and still passes.

## What is verified and what is not

- **Verified (observed, native-compared):** the three-driver Fun route to the race in one run;
  the Disruptor passing through two parked cars with each victim's health change at its
  own tick, the shooter untouched, and the native replay exact on every car (402 ticks).
- **Not verified:**
  - the reproducibility of the three-driver launch: one of two launches with the same clicks
    timed out in the menus, and the difference between them (the captures in the second
    run) is not explained;
  - steering of driver 2 (`P2KEY` is implemented but no run uses it, and the native replay
    has no driver-2 input);
  - car-to-car damage between moving cars: the parked cars never moved, so the car-to-car
    step (`FUN_PAIR_VEHICLE_COLLISIONS`) was not enabled and no car-to-car effect is claimed;
  - Active armor for participant 1 by garage purchase (see
    [QA-HARNESS round 9](../../docs/QA-HARNESS.md#three-car-disruptor-and-p1-armor-pilots-round-9-mcr-13-2026-12-08)):
    three launches, the armor state never set;
  - four local drivers in Fun.
