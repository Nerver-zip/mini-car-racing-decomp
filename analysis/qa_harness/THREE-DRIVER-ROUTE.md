---
title: "Three-driver Fun route and three-car Disruptor pilot"
summary: "Menu route, profile seed, key bindings and grid for three local drivers in Fun Deathmatch; the shim, replay and route changes for a three-car capture; the captured Disruptor pass through two parked cars (observed, native-compared on every car); driver-2 steering with throttle, left steer and reverse (observed, native-compared, round 10); the launches that timed out in the menus; and what remains unverified."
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
- The shim's driver-2 key path (`P2KEY`, batch mode, DIK I/J/K/L, U, O) is **observed** (round 10,
  `mcr13-p2-steer-a`): driver 2 is steered through throttle, left steer, brake and reverse with left
  steer, and the native three-car replay matches its position and planar velocity on 207 ticks
  (largest difference 1.4e-8). Front and rear keys for driver 2, and right steer, are not run. Driver 0 and
  driver 1 stay parked there. See [QA-HARNESS round 10](../../docs/QA-HARNESS.md#driver-1-active-armor-and-driver-2-steering-pilots-round-10-mcr-13-2026-12-08).
- The shim places any participant at a prepared pose (`FUN_PREPARE_POSE_CAR1` to `7`,
  parked, no weapon), and the duel traces cover every participant (capped at eight).
- The native replay takes extra parked cars (`FUN_PAIR_EXTRA_CARS`), and the pair
  comparator compares every participant (`--extra-models`). `CombatScenario` is unchanged.
- **Result (observed, native-compared):** a garage-bought Disruptor fired by P0 passes
  through two aligned parked cars. P1 goes 60 to 20 at tick 528, P2 goes 60 to 20 at tick
  548, and P0 is not hit. The native three-car replay matches health, EMP, position and
  velocity of all three cars on 402 ticks each, and the projectile slots within 4.9e-9.
- The portable test `tests/fun/combat_three_car_disruptor_test.cpp` still proves the rule on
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
| 13 | 121 | Driver 1 Buy car (439,432) | Championship menu, driver 1 | **observed** (`fun_duel_run.py`; `mcr13-disruptor-m3-a`). Round 10: with `model1 = N` (`--model1 N`) the driver-1 selector takes N `>` clicks (528,368) at 3 s steps before this click; a garage Special needs a model with a Special slot, so N from 1 to 7 (N = 2 in `mcr13-p1-armor-m2-a`; the Micro, N = 0, has none). |
| 14 | 127 | Driver 1 Start (55,440) | Vehicle selector, driver 2 | **observed** (`mcr13-three-disruptor-diag-b`). The same click is **observed** for every non-last Start in four-player Versus (local-players steps 40, 52, 57). |
| 15 | 133 | Driver 2 Buy car (439,432) | Championship menu, driver 2 | **observed** (`mcr13-three-disruptor-diag-b`); **observed** for the last driver in four-player Versus (local-players step 58). |
| 16 | 139 | Driver 2 Start (55,440) | Course selector, "Fun tracks" | **observed** (`mcr13-three-disruptor-diag-b`); the same click is observed for the last driver in Versus (step 61). |
| 17 | 145 | Course selector Ok (443,449) with world 41 selected | Race starts | **observed** (`mcr13-three-disruptor-diag-b`; fun-tracks step 35 for two drivers). World 41 is the first Fun track (the eleven Fun tracks are worlds 41 to 51, `QA-HARNESS.md`). |

Rows 1 to 7 and 17 are the two-driver route; rows 9 to 16 are the purchase route with
`--drivers 3` (`build_route` in `fun_duel_run.py`). Rows 14 to 16 are the third-driver turn.
The clicks and times are those of the captured run's manifest route.

Launch record (the first two rows use `fun_purchase_contact_run.py --buy weapon:5 --drivers 3 --model 3`,
P0 pose `5482646,-2439214,0,3141593,-1000000,0` at tick 499, P0 front tap 500:506; the third uses
`--buy none --drivers 3`, the same route without the P0 garage visit):

| Run | Captures | Outcome |
| --- | --- | --- |
| `mcr13-three-disruptor-a` | none | **no race**. Runner timeout 600 s; the shim log holds only the hook install, and no pose line. Cause not identified (no menu frame was saved). Round 10: the executable opened at +35 s from the runner start, the same as the first click (`QA-HARNESS.md` round 10). |
| `mcr13-three-disruptor-diag-b` | 66, 74, 98, 116, 128, 136 s | **captured**, race entered, 181.8 s, profile restored by hash. The runner wrote one frame (the race screen); no menu frame was kept. |
| `mcr13-p2-steer-a` (round 10) | none | **captured**, race entered, profile restored by hash. Three drivers, no garage visit, P2 keys as in the Key bindings section; driver 2 was steered and native-compared (see round 10). |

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
  shim's key map, and no route rebinds keys. Round 10: up, left and down moved driver 2 in
  `mcr13-p2-steer-a` (**observed**); right (0x26) and the front and rear codes (0x16, 0x18) are not yet observed.
- Emblem: Charlie 8 avoids the Alpha/Bravo values. **Inferred**: the collision rule moves
  duplicates to the next free value (FRONTEND-LOCAL-PLAYERS, `0x2e377..0x2e45a`).
- Prefix profile: the clean hash (`4cf7647c…`) was checked before and after each run and
  restored by hash afterwards, as `fun_standoff_run.py` does.

### Key bindings per driver

| Driver | Source of keys in the shim | Status |
| ---: | --- | --- |
| 0 | Arrows, Left Ctrl (front 1), Left Alt (rear): `QA_KEY_*` mask, `kbd_GetDeviceState` | **observed** (default bindings; `shim/dinput_qa_shim.c`) |
| 1 | `P1KEY` spans, DIK W/A/S/D/Z/X (batch only) | **observed** (`fun-duel-contact` runs) |
| 2 | `P2KEY` spans, DIK I/J/K/L/U/O (batch only) | **observed** (round 10, `mcr13-p2-steer-a`: throttle, left steer, brake, reverse with left steer). Front and rear keys (U, O) are still not run. |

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
| Fun with 3 local players | works in two captured runs (`mcr13-three-disruptor-diag-b` with a P0 Disruptor; `mcr13-p2-steer-a` with no garage visit). The three-driver launch `mcr13-three-disruptor-a` timed out in the menus (cause not identified). | **observed** (two captured runs, one timeout) |
| Fun with 4 local players | expected to work | **unverified**; not run in Fun (observed only in Versus) |
| Native harness | `combat_scenario_max_participants = 8` | **implemented** (`combat_scenario.hpp`); the replay and compare now take N cars |

## Shim changes (`analysis/qa_harness/shim/dinput_qa_shim.c`, round 9)

All changes are gated: unset keys change nothing, and a two-car run keeps the same
participant count, so its traces are unchanged. Built with `build_shim.py`; the DLL
(`analysis/raw/qa-harness/bin/dinput.dll`) is SHA-256 `65957c8b…6901896`, replacing the
round-7 build `f129c92c…` (the previous DLL is not kept in the repository).

1. **Per-driver key state for driver 2 (done, exercised in round 10).** `P2KEY=START:END:0xMASK`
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
- `CombatScenario` (`combat_scenario.hpp`): **no change**. `tests/fun/combat_three_car_disruptor_test.cpp`
  (CTest `combat-three-car-disruptor`) is unchanged and still passes.

## Native and tool changes (round 10)

- `analysis/qa_harness/fun_pair_replay.cpp`: `FUN_PAIR_EXTRA_KEYS=ID=START:END:MASK[,...][;ID=...]` scripts
  extra participants (ID 2 and up) with the shim's key masks, so driver 2 can be steered natively. Unset, the
  extra cars stay neutral. Regression: `mcr13-three-disruptor-diag-b` re-run through the new binary gives the
  recorded result (players identical, projectiles 4.9e-9, special identical).
- `analysis/qa_harness/fun_pair_compare.py`: runs without a prepared P0 pose (each car starts at its traced tick-0
  pose; the window starts at tick 0). Manifest `p2_keys` become `FUN_PAIR_EXTRA_KEYS` for participant 2
  (`--extra-models 0`).
- `analysis/qa_harness/fun_duel_run.py` and `fun_purchase_contact_run.py`: `model1` / `--model1` steps participant 1's
  selector before its Buy car. With `model1 = 0` the route is unchanged.
- `original_physics`, `CombatScenario` and the damage and projectile files: no change. Both round-10 pilots matched
  without one.

## What is verified and what is not

- **Verified (observed, native-compared):** the three-driver Fun route to the race in two runs (round 9 and round 10);
  the Disruptor passing through two parked cars with each victim's health change at its
  own tick, the shooter untouched, and the native replay exact on every car (402 ticks); driver 2 steered through
  throttle, left steer, brake and reverse with left steer, native exact on 207 ticks (`mcr13-p2-steer-a`, round 10).
- **Not verified:**
  - the reproducibility of the three-driver launch: of three three-driver launches (`-a`, `diag-b`, `p2-steer-a`),
    one timed out in the menus (`-a`, same clicks as `diag-b`); the cause is not established (launch timing in
    QA-HARNESS round 10). The two-driver P1 armor launches of round 10 also failed twice (`-a`, `-b`);
  - driver 2 right steer, front and rear keys; driver 2 near another car (no contact is visible, but it was not searched);
  - car-to-car damage between moving cars: the parked cars never moved, so the car-to-car
    step (`FUN_PAIR_VEHICLE_COLLISIONS`) was not enabled and no car-to-car effect is claimed;
  - Active armor for participant 1 by garage purchase: **observed** in round 10 (`mcr13-p1-armor-m2-a`, native-compared;
    the purchase needs participant 1 on a model with a Special slot, see
    [QA-HARNESS round 10](../../docs/QA-HARNESS.md#driver-1-active-armor-and-driver-2-steering-pilots-round-10-mcr-13-2026-12-08));
    the round-9 failures (`mcr13-armor-p1-*`, Micro) are explained by the Micro's missing Special slot;
  - four local drivers in Fun.

## Driver 2 steering (round 10)

Run `mcr13-p2-steer-a` (`fun_purchase_contact_run.py --buy none --drivers 3 --model 0 --p2-key 500:520:0x01
--p2-key 520:560:0x05 --p2-key 560:600:0x01 --p2-key 600:640:0x02 --p2-key 640:680:0x06 --end-tick 700`).
Driver 2 is participant 2 at its grid cell (4.222646, -2.439214), heading +Y. Its keys are the seeded I/J/K/L
codes (up 0x17, left 0x24, down 0x25) and the shim's `P2KEY` (batch mode). Drivers 0 and 1 are parked.

- Observed: driver 2 accelerates from rest, turns left while throttling (x falls from 4.22 to 3.51 at tick 640),
  brakes at 600 (vy 1.41 to -0.02 by 640), reverses with left steer from 640 and coasts from 680. Drivers 0 and 1
  keep their grid positions and 60 health. Captured, race entered, profile restored by hash.
- Native (`fun_pair_compare.py … --extra-models 0 --fire-tick 500 --hold-until 500 --end-tick 700 --world 41`, the
  replay reads the same spans through `FUN_PAIR_EXTRA_KEYS`): driver 2 position and planar velocity equal the Original
  on 207 ticks (494 to 700), largest difference 1.1e-8 (x), 5.6e-9 (y), 1.4e-8 (vx), 1.2e-8 (vy). Health, EMP and glue
  rows equal for all three cars, and the P0 ammunition rows are equal.
- Not checked here: front (`0x40`) and rear (`0x80`) keys for driver 2, right steer (`0x08`, which would turn it toward
  driver 1), and contact with another car. The native car-to-car step is off; the Original shows no health change in
  any car.
- Full record: [QA-HARNESS round 10](../../docs/QA-HARNESS.md#driver-1-active-armor-and-driver-2-steering-pilots-round-10-mcr-13-2026-12-08).

## Round 11: driver-2 right steer, front and rear items (observed, native-compared where modelled)

Runs (purchase runner, `--drivers 3`, readiness-gated clicks; see [QA-HARNESS round 11](../../docs/QA-HARNESS.md#readiness-gated-launches-driver-2-and-the-world-40-probe-round-11-mcr-13-2026-12-08)):

- `mcr13-r11-p2-missile-a`: driver 2 buys a Missile (`--buy2 weapon:3 --model2 0`); keys `500:510:0x09` (right steer
  with throttle), `510:600:0x01` (throttle), `540:546:0x40` (U, front 1).
- `mcr13-r11-p2-oil-rear-c`: driver 2 buys Oil (`--buy2 defense:2 --model2 0`); keys as above with `540:546:0x80`
  (O, rear). `mcr13-r11-p2-glue-rear-b` tried Glue on the Micro, which has no Glue slot (the purchase did not register).

Observed:

- **Right steer (P2 right, key L, mask 0x08 with throttle).** Driver 2's forward x-component is 0.0024 at tick 505,
  0.0153 at 510 and 0.0110 at 515, then straight after the release. Its x rises from 4.22265 to 4.22842 by tick 700 (P1, parked
  at x 4.85265, is 0.63 units to the right; no contact is seen).
- **Front item (P2 U).** One projectile appears at tick 540 at (4.225, -2.101), flying along +Y, and is gone by tick 640.
- **Rear item (P2 O).** One rear object with deployer 2 (kind 1, inferred Oil) appears at tick 540. The P0 glue reference
  (`mcr13-glue-m4-rear-b`) shows its drop with deployer 0 at tick 504.
- No health change in any car; P0 and P1 stay on their grid cells in all three runs.

Native (`fun_pair_compare.py … --model0 0 --weapon -1 --rounds 0 --model1 0 --extra-models 0 --fire-tick 500
--hold-until 500 --end-tick 700 --world 41 --levels 0,0,0`, replay rebuilt from the current libraries):

- Driver 2 position and planar velocity equal the Original on 207 rows (ticks 494 to 700); largest difference 2.8e-11. P0 and P1
  health, EMP, glue, position and velocity equal on every row.
- The only mismatch is the projectile count at tick 540 (Original 1, native 0): the replay has no driver-2 shot.
  The rear object is not compared (the native replay has no driver-2 rear item; the Original-side trace shows the object).

Not established: the front and rear effects on a target (none was in the path); four local drivers; a driver-2 shot
against a driver (the native replay models only P0's shots, so the driver-2 shot is **not** native-compared).
