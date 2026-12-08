---
title: "Three-driver Fun route and three-car Disruptor pilot requirements"
summary: "Menu route, profile seed, key bindings and grid for three local drivers in Fun Deathmatch, with every click labelled observed or inferred; the shim and native replay changes needed for a three-car Disruptor pass-through capture; the portable native test that stands in until then."
category: evidence
status: in-progress
tags:
  - qa-harness
  - frontend
  - multiplayer
  - fun-mode
  - disruptor
  - combat
---

# Three-driver Fun route and three-car Disruptor pilot

Nothing here has been run on the original. Wine was not used for this document.
The route is a plan built from recorded observations; every click below is tagged
**observed** (seen in a recorded run or a scenario file that was executed) or
**inferred** (from the frontend graph or from the same click on another screen).

Pinned: `AsphaltDuell.exe` SHA-256 `75df2508…18af`, DAT SHA-256 `0ee5d9ef…5ca4`,
English, world 41 (first Fun track). Addresses are RVAs unless noted.

## Summary

- Three local drivers in Fun Deathmatch need one extra turn in the existing two-driver
  route. The entry screen, the split-screen Fun button and the two-driver Start/Buy chain
  are observed; the third-driver turn repeats clicks observed in four-player Versus, and
  its Fun-specific transition is inferred from the graph.
- Drivers 0 and 1 already have key paths in the shim. Driver 2 has none: the shim
  sends arrows to driver 0 and W/A/S/D/Z/X to driver 1, and only batch-mode `P1KEY`
  spans exist.
- The shim's prepared pose is one shot for one car (`FUN_PREPARE_POSE`, car
  `FUN_PREPARE_CAR`). Placing cars 1 and 2 needs a per-car pose; the duel traces
  hard-code two participants.
- `CombatScenario` already runs 1 to 8 participants (`combat_scenario.hpp`,
  `combat_scenario_max_participants`). The native replay tool (`fun_pair_replay.cpp`)
  and its comparator do not: both are two-car.
- The portable test `tests/combat_three_car_disruptor_test.cpp` proves the three-car
  Disruptor rule on the production code without Wine. It does not prove the original's
  behaviour.

## Route

Times are seconds from runner start, as in `analysis/qa_harness/fun_duel_run.py`
(`ROUTE`). The existing 2-driver route used 6-second gaps from 76 s; 4-second gaps
stalled on the second driver's `Choose your car` screen in one run.

| # | Time (s) | Click (x,y) or key | Expected screen | Status and source |
| ---: | ---: | --- | --- | --- |
| 1 | 35 | intro skip, click (320,240) (or key Escape) | Main menu | **observed** (`fun_duel_run.py` ROUTE; `frontend-parity-local-players.json` step 0 uses Escape) |
| 2 | 48 | Multiplayer (82,155) | Multiplayer entry | **observed** (local-players scenario step 1) |
| 3 | 61 | Entry Ok (78,399) with stored slots `[0,1,2,-1]` | Split screen with three names | **observed** for two stored slots (`fun_duel_run.py`). Three stored slots: **inferred**; the Ok rule closes gaps and writes the slots back (FRONTEND-LOCAL-PLAYERS, static `0x30990..0x30b17`). |
| 4 | 66 | Split screen, Fun mode (531,411) | Split screen, Fun selected | **observed** (`frontend-parity-fun-tracks.json` step 3) |
| 5 | 68 | Split screen Ok (444,449) | Fun options | **observed** (`frontend-parity-fun-tracks.json` step 4) |
| 6 | 72 | Deathmatch radio (319,96) | Fun options, Deathmatch marked | **observed** (fun-tracks step 5). Radios: Deathmatch y 96-97, Capture 126, Keep 156. |
| 7 | 76 | Fun options Ok (245,302) | Vehicle selector, driver 0 | **observed** (fun-tracks step 6) |
| 8 | 80 | Driver 0 Buy car (439,432) | Championship menu, driver 0 | **observed** (fun-tracks step 7; `fun_duel_run.py`) |
| 9 | 84 | Driver 0 Start (55,440) | Vehicle selector, driver 1 | **observed** (`fun_duel_run.py`, two-driver Fun capture) |
| 10 | 90 | Driver 1 Buy car (439,432) | Championship menu, driver 1 | **observed** (`fun_duel_run.py`) |
| 11 | 96 | Driver 1 Start (55,440) | Vehicle selector, driver 2 | **inferred** for Fun. Same click is **observed** for every non-last Start in four-player Versus (local-players steps 40, 52, 57), and the graph edge `start_championship[game=fun,turn=not_last]` leads here (`frontend_transitions.json`). |
| 12 | 102 | Driver 2 Buy car (439,432) | Championship menu, driver 2 | **inferred** for Fun; **observed** for the last driver in four-player Versus (local-players step 58). |
| 13 | 108 | Driver 2 Start (55,440) | Course selector, "Fun tracks" | **inferred** for three Fun players; the same click is **observed** for the last driver in Versus (step 61) and Fun two-player (`fun_duel_run.py` at 96 s). Graph edge `start_championship[game=fun,turn=last]`. |
| 14 | 114 | Course selector Ok (443,449) with world 41 selected | Race starts (original) | **observed** for Fun two-player (`fun_duel_run.py` at 102 s; fun-tracks step 35). The default selection is the first track; world 41 is the first Fun track (**observed**: the eleven Fun tracks are worlds 41 to 51, `QA-HARNESS.md`). |

Capture window: the existing prepared pilots write their prepared state at tick 499 and
end the capture at tick 900 (`fun_standoff_run.py`, `--end-tick 900`). The same window is
assumed here; the race start tick for this route is not measured (**unverified**).

Native frontend note: `frontend-parity-local-players` ends at the Versus course selector;
native shows the unsupported notice for Fun and Championship starts. The original race is
not in the native frontend.

### Driver 1 and 2 setup (profile seed, not clicks)

Driver records are read from the isolated prefix profile
`analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini` (created by the runner; the runner
path is observed in `fun_duel_run.py`). Records and bindings are written by
`analysis/scripts/mcr-frontend-scenario.py::seeded_profile` with the seed dict
(**observed**: the same writer drives the two-driver fixture).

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
  shim's key map, and no route rebinds keys. Decimal values in the JSON above.
- Emblem: Charlie 8 avoids the Alpha/Bravo values. **Inferred**: the collision rule moves
  duplicates to the next free value (FRONTEND-LOCAL-PLAYERS, `0x2e377..0x2e45a`).
- Prefix profile: check the clean hash (`4cf7647c…`, QA-HARNESS notes) before the run and
  restore it by hash afterwards, as `fun_standoff_run.py` does.

### Key bindings per driver

| Driver | Source of keys in the shim | Status |
| ---: | --- | --- |
| 0 | Arrows, Left Ctrl (front 1), Left Alt (rear): `QA_KEY_*` mask, `kbd_GetDeviceState` | **observed** (default bindings; `shim/dinput_qa_shim.c` lines 4244-4251) |
| 1 | `P1KEY` spans, DIK W/A/S/D/Z/X (batch only) | **observed** (`fun_standoff_run.py`, `fun-duel-contact` runs) |
| 2 | None. Needs a `P2KEY` path (below). | **missing** |

One DirectInput keyboard device is shared by all drivers. The game reads each driver's
bound DIK codes from the same `GetDeviceState` buffer, so every driver can be steered
independently only if the shim sets its own codes.

### Grid for three cars

World 41 start block, eight slots (decoded from the canonical DAT with the bounded
reader in `FUN-TRACK-WORLD-MAPPING.md`; these are payload floats, not poses):

| Slot | X | Y | Yaw | Use |
| ---: | ---: | ---: | ---: | --- |
| 0 | 5.482646 | -2.35 | 1.570796 | driver 0 (**observed** pose (5.482646, -2.439214) at tick 0) |
| 1 | 4.852646 | -2.35 | 1.570796 | driver 1 (**observed** pose (4.852646, -2.439214)) |
| 2 | 4.222646 | -2.35 | 1.570796 | driver 2 (**inferred**: the start rows are a 4 x 2 grid, slots 0-3 on Y -2.35, 4-7 on Y -2.85; the observed Y is -2.439214, a 0.089214 offset on slots 0 and 1, applied to slot 2 by analogy) |

A lane for the Disruptor pilot needs the shooter and the two victims on one line.
Cars on the same row are 0.63 units apart, which is inside the 3-unit contact check used
by the shim's collision trace (`FUN_COLLISION_TRACE`, `FUN_0040d9b0`). Whether the original
then applies car-to-car damage for these spacings is **unverified**; see native changes.

## Participant-count limits (Fun Deathmatch)

| Limit | Value | Status |
| --- | --- | --- |
| Local players on the entry screen | 4 combos, `<No Player>` allowed | **observed** (FRONTEND-LOCAL-PLAYERS; `frontend-parity-local-players` four-player route) |
| Fun options computer slider | none (Limit, Money and the three game types only) | **observed** (fun-tracks and FRONTEND-MULTIPLAYER-ROUTES "Fun options") and static (`0x180e0` reads limit and money) |
| Versus computer opponents | `8 - players` | **static** only (`0x4d800`); Versus, not Fun |
| Participant records in the coordinator | 8 (`FUN_0042e2b0`, `FUN_0041c220`, `FUN_004229f0` start map 0..7) | **static** (FUN-TRACK-WORLD-MAPPING) |
| Fun with 2 local players | works | **observed** |
| Fun with 3 local players | expected to work through the same loop | **inferred**; not run |
| Fun with 4 local players | expected to work | **unverified**; not run in Fun (observed only in Versus) |
| Native harness | `combat_scenario_max_participants = 8` | **implemented** (`combat_scenario.hpp`) |

So the Fun cap is the four local combos; eight is the structural limit, and no route
reaches it.

## Shim changes needed (`analysis/qa_harness/shim/dinput_qa_shim.c`)

Read-only for this task; the other agent owns the runtime. These are the required changes:

1. **Per-driver key state for driver 2.** Add a `P2KEY=START:END:0xMASK` parser and span
   table, parallel to `P1KEY` (lines 1014-1027, `g_p1_key_spans`). In
   `kbd_GetDeviceState` (line 4256) add a driver-2 block that sets DIK 0x26, 0x24, 0x25, 0x17,
   0x16, 0x18 from the mask bits used by `P1KEY` (`QA_KEY_RIGHT`, `LEFT`, `DOWN`, `UP`, `FRONT1`,
   `REAR`). Batch mode only, as `P1KEY`.
2. **Prepared pose for cars 1 and 2.** `FUN_PREPARE_POSE` (line 2703) writes one car
   (`prepare_car_ptr(coord, g_fun_prepare_car)`) once (`g_fun_pose_applied`). Add a per-car
   list, for example `FUN_PREPARE_POSE_CAR=<index>` applied to each entry at the same
   `FUN_PREPARE_POSE_TICK`, each with its own applied flag. The weapon keys
   (`FUN_PREPARE_POSE_WEAPON`, `FUN_PREPARE_DISRUPTOR`, `FUN_PREPARE_FRONT_*`) follow
   `g_fun_prepare_car`, so the shooter keeps car 0 and the victims get no weapon.
3. **Trace all cars.** `fun_duel_pose.bin` (line 3134), the EMP trace (lines 3163, 3184),
   the special trace (line 3207) loop `i < 2U`. Change each to the participant count
   (capped at 8). The gates `>= 2U` can stay. The row layout is per participant already
   (stride `0xbb8`, `OFF_COORD_CAR0`).
4. **Check, do not assume:** `FUN_PROJ_STATE` and `FUN_COLLISION_TRACE` should already be
   participant-generic; confirm by reading before the run (**unverified**).

The shim build, its exports and the runner are unchanged (`build_shim.py`,
`run-mcr03-wine.sh`).

## Native changes (portable, not yet made)

- `CombatScenario` (`combat_scenario.hpp`): **no change**. It already takes 1 to 8
  participants, sorts them by id, and runs `FunFrontProjectileWorld` per shooter and
  `vehicle_collisions` for every pair when enabled.
- `analysis/qa_harness/fun_pair_replay.cpp` (**read-only here**): fixed to 23 arguments, two
  participants (`config.participants = {p0, p1}`), output loops `id < 2`, and collision
  inputs only for P0 and P1 (`FUN_PAIR_COLLISION_P0/P1`). A three-car replay needs an N-car
  argument form (or a new `fun_multi_replay.cpp`) with per-car pose, model and collision
  body inputs.
- `analysis/qa_harness/fun_pair_compare.py`: uses `pose[(0,1)]` and `precall_start(qa,
  pose_tick, 1)`, and compares `who` in {0,1}. It needs loops over all participants and a
  compare for each (shooter, victim) pair.
- Car-to-car collision: the native step is opt-in and needs `collision_extents` and
  `collision_mass` per car, which are not derived natively (`combat_scenario.hpp`, lines
  120-125). For a three-car lane either supply the body inputs for all three cars, or
  confirm the spaced lane never overlaps, before comparing damage.

## Native test (portable, done)

`tests/combat_three_car_disruptor_test.cpp` (CTest `combat-three-car-disruptor`) runs
production `CombatScenario` with three cars in two lane orders (ids 1 near / 2 far, and
the swap). It checks: one round is two projectiles (weapon row +0x28 = 2,
`FUN-DISRUPTOR-PERSISTENCE.md`); each victim takes two hits on one tick, the nearer victim
first; the projectile hit mask gains each victim's own bit and never bit 0; the shot is
still alive after the second hit; attribution is per victim to participant 0; the shooter
is not hit; final victim health 40. The fixture model is the synthetic combat test model,
so this proves the rule on the production code, not the real car ellipse.

## What is verified and what is not

- Verified here: the frontend click coordinates listed as observed (from the executed
  scenario files and the two-driver fixture); the DAT grid decode (read-only); the native
  three-car rule (new test).
- Not verified: the three-driver route itself (steps 11-14 for Fun, the three-stored-slot
  entry, and the driver-2 Start/Buy coordinates); the driver-2 keys; the three-car grid
  placement and its y offset; the original's behaviour with three participants (the
  `COMPARISON.md` NOT_COMPARED list names "multi-participant timer ties", and the
  three-participant results, HUD and car-to-car damage are not compared anywhere).
