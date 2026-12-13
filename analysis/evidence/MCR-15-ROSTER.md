---
title: "MCR-15 Championship CPU roster construction and initial shopping"
summary: "Pinned x86 evidence for single-player and local-multiplayer participant fill, CPU identity cursors, names, paint, starting money, initial car selection, and purchases."
category: evidence
status: current
tags:
  - MCR-15
  - championship
  - cpu
  - roster
  - reverse-engineering
---

# MCR-15 Championship CPU roster construction

## Provenance and scope

- Investigation date: 2026-12-13
- Exact game edition: hash-pinned Asphalt Duell build
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Static evidence: `objdump -d -Mintel` over the pinned PE32; image base `0x400000`.
- Relevant RVAs: `FUN_00418da0` (`0x18da0`), `FUN_00419000` (`0x19000`), `FUN_0041bfa0` (`0x1bfa0`), `FUN_0041b4a0` (`0x1b4a0`), `FUN_0044f060` (`0x4f060`), `FUN_0044f990` (`0x4f990`), `FUN_00421f10` (`0x21f10`), `FUN_0041fce0` (`0x1fce0`).
- Scope: fresh single-player Championship (mode 1) and local Multiplayer Championship (mode 5) participant construction, initial CPU setup, and the shared start-grid path. The promotion replacement caller is identified but not reconstructed here.
- Static instruction observations are distinguished from frontend observations and unverified gameplay behavior below.

## Entry counts and eight-row fill

`FUN_00418da0` reads the entry descriptor at VA `0x418e0a–0x418e54`. Its `+0x1c` dword becomes coordinator `+0x304c`; the function stores `8 - +0x1c` at `+0x3050` (`0x418e2f–0x418e3a`). It also copies descriptor `+0x14` to mode field `+0x3034`, byte `+0x18` to `+0x3024`, and descriptor dword `+0x00` to `+0x3028` (`0x418e40–0x418e58`). The total participant count represented by `+0x304c + +0x3050` is eight.

The selector jump at `0x418f27–0x418f45` has a local-multiplayer branch. When `+0x3024` is set, the branch at `0x418f4c–0x418f93` writes mode 5, zero to `+0x3038`, 10 to `+0x303c`, 11,500 to `+0x3040`, 4 to `+0x3044`, and 1 to `+0x3048`, then calls `0x4351a0`. The branch subsequently calls `FUN_00419000` at `0x418f95`. This is direct static evidence that this local route configures mode 5 and a starting balance of 11,500; it does not identify all front-end choices that reach the branch.

`FUN_00419000` initializes the remaining rows and visits eight 0x6c-byte participant records (`0x4190c2–0x419106`, `0x4191dd–0x419304`). Rows from index `+0x304c` through 7 have their active marker cleared and selected fields set to `-1` or zero before CPU fill. During the later eight-row pass, a row whose active byte at row `+0x00` is already nonzero is treated as occupied; its balance at row `+0x4c` is set from coordinator `+0x3040` (`0x41922a–0x4192f6`). Empty rows are passed to `FUN_0041bfa0` with the current cursor profile and coordinator `+0x3040` (`0x4192cd–0x4192e9`). Thus the static construction contract fills each unoccupied row through row 7, subject to the mode exclusions below.

For ordinary selector values, `FUN_00419000` skips automatic CPU construction for modes 3, 7, 8 and 9 (`0x4192b9–0x4192c6`). Modes 1 and 5 take the sequential CPU construction branch. Combined with `+0x3050 = 8 - local_count`, this yields a static eight-participant roster: occupied human rows plus CPU rows filling remaining slots. For one through four local humans, the corresponding static fill is seven through four CPUs. The frontend admitted player-count choices 1, 3 and 4 in a menu capture ([FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md#other-controls-and-exit-box-outcomes-g6-g8)); that capture does not prove those counts reached a natural mode-5 race.

## Identity cursor and names

`FUN_00419000` initializes profile cursor `+0x339c` from coordinator `+0x3048`: values 0, 1 and 2 map to 0, 11 and 22 (`0x4191af–0x4191d7`). The mode-5 entry branch above explicitly sets `+0x3048 = 1`, so its fresh profile cursor begins at 11. For modes 1 and 5, the standard empty-row branch passes the current `+0x339c` to `FUN_0041bfa0` and increments it by one before the call (`0x4192cd–0x4192e9`). There is no random profile draw or duplicate scan in this branch. Fresh CPU profile IDs are consecutive from the selected cursor, in participant-row order. The starting cursor's relationship to each single-player difficulty is not established by this instruction slice; do not infer it from the field's numeric values alone.

The mode-6 branch is different: it draws candidates at `0x419254`, scales the 15-bit result into profile IDs, checks for an existing profile in all eight rows, and retries duplicates (`0x419254–0x4192a3`). That Versus random-without-replacement path is not the mode-1/5 fresh roster path.

Human and computer identity fields are separate. The human setup copies its name/profile index to row `+0x04` and uses `FUN_004401b0` to obtain the name (`0x418eb5–0x418efb`). CPU construction writes its profile ID to row `+0x08` (`0x41bfc2–0x41bfd5`) and `FUN_0044f990` returns the corresponding computer name, copied to row `+0x58` (`0x41c085–0x41c0b0`). Static table analysis in [MCR-14 results](MCR-14-RESULTS.md#driver-identity-and-result-layout) maps the 64 profile IDs to the executable's aligned name strings. The profile ID is the stable computer identity used by this setup path; a name alone does not demonstrate a special personality.

The cursor `+0x339c` is also saved as the computer-name cursor in Single Player campaign saves (`+0x80` in the profile record). The saved Championship reader restores it together with all eight participant records; see [saved Championship](FRONTEND-LOAD-CHAMPIONSHIP.md#static-reading). This establishes serialized identity state for that save path, not which drivers survive a natural league transition in mode 1 or mode 5.

## Row fields, paint and starting balance

`FUN_0041bfa0` builds a CPU row at `0x41bfa0–0x41c11a`. It stores the selected profile ID at row `+0x08`, zeroes the points field at `+0x50`, initializes equipment fields, computes the car/category with `FUN_0044f880`, invokes the setup/purchase routine `FUN_0041b4a0`, and copies the profile-indexed name to row `+0x58`.

For modes other than selector 6, `FUN_0041bfa0` copies its passed money argument into row `+0x4c` (`0x41bfdb–0x41bfea`). The mode-1/5 caller passes coordinator `+0x3040` (`0x4192cd–0x4192e9`). In the mode-5 branch this is the statically assigned 11,500. The equivalent Single Player Easy game menu also visibly showed 11,500 credits and displayed car selector models 0–7 ([FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md#car-selector-0x78)); other Single Player difficulty balances were not established by that capture.

The human paint value occupies row `+0x10`; `FUN_00419000` visits the eight records and fills only paint values initially equal to `-1`. It starts at 1, scans all eight rows for a collision, and selects the first unused positive value (`0x4191dd–0x419226`). Existing human paints survive. The fresh CPU constructor is passed a zero for its optional alternate paint-selection flag (`0x4192ab–0x4192b2` and `0x4192d3–0x4192e9`), so this outer roster pass owns fresh paint assignment. A separate constructor call during promotion passes one at `0x41a102–0x41a119`, allowing its paint routine at `0x41c0bf–0x41c110` to choose a free value. Promotion eligibility and the replacement budget are outside this note.

## Mode-specific CPU car affordability and shared shopping path

Fresh mode-1 and mode-5 CPUs use the same row constructor and shopping routine as Versus, but the car affordability threshold differs by selector. At `0x41b510–0x41b52c`, selectors 1 and 5 select local constant index 1; selector 6 selects index 2. `FUN_0044f060` at `0x44f060–0x44f074` returns `0x46d000 + 0x38 * profile_id` and ends in a plain `RET`, leaving its caller-pushed profile argument on the caller stack. Following the x86 stack adjustments at `0x41b4a0–0x41b54e`, selector 1/5 loads multiplier 35 and addend 60, while selector 6 loads multiplier 45 and addend 35. The positive profile word at row `+0x34` is scaled with the `0x80010003` multiply/shift sequence and sign correction. With in-range profiles, the thresholds are:

| Selector | Percentage | Budget threshold |
| --- | --- | --- |
| 1 or 5 | `60 + floor(profile_word * 35 / 32767)` | `floor(percentage * row_balance / 100)` |
| 6 (Versus) | `35 + floor(profile_word * 45 / 32767)` | `floor(percentage * row_balance / 100)` |

The scaled money threshold is computed at `0x41b566–0x41b586` using signed multiply/divide-by-100 instructions. The mode-1/5 profile percentage runs from 60 to 95; selector 6 runs from 35 to 80. For the observed 11,500 starting balance, selector 1/5 thresholds range from 6,900 to 10,925 credits. These thresholds are only used to choose a profile-specific car from five candidates; `FUN_0044f770` supplies the model prices and the selected model's full price is then deducted from row `+0x4c` (`0x41b588–0x41b5e5`). Do not apply the Versus 45/35 formula to Championship.

After model selection, the rest of `FUN_0041b4a0` builds model-eligible front, rear, special/engine, motor, tire and armor candidates, randomizes their level queue, and applies purchases to the remaining balance (`0x41b5eb–0x41bca7`). The first front candidate is constrained to price at most 1,900; later candidates and the remaining upgrade queue use the common mode-independent path described with its table evidence in [MCR-14 setup](MCR-14-SETUP.md#versus-cpu-roster-and-budgeted-setup). `FUN_0041c120` tail-jumps to `FUN_0044ec20`, so setup purchases consume the current shared LCG state. `FUN_00419000` seeds that state from `GetTickCount` on the local/offline path at `0x41917c–0x4191ac`; the fresh profile sequence itself consumes no random values in selectors 1 or 5.

The shared roster builder and the Single Player captures below now
cover initial CPU purchases at all three difficulties. A complete purchase
queue comparison and local multiplayer traces are still needed.

## Start-grid initialization boundary

On the fresh non-state-2 route, `FUN_00419000` writes the eight descriptors `[0,1,2,3,4,5,6,7]` to coordinator `+0x337c` and calls `FUN_00419580` (`0x41930a–0x419347`). The standard selector 1/5 race setup goes through `FUN_00421f10` and then `FUN_0041fce0`; the descriptor sidecar selects course start coordinates by row. See the full pointer and call chain in [start-grid data](MCR-10-START-GRID-DATA.md#static-path-and-data-layout).

Assigned descriptors and effective starting positions are distinct.
The fresh Single Player traces below check all eight starting poses.
The [second launch](MCR-15-ACCOUNTING.md#input-only-finish-and-settlement)
checks the result of a new grid order and the [restore pair](MCR-15-RESTORE.md)
exercises saved order. The local menu accepts one through four drivers.
The static selector-5 path fills the remaining rows but the exact mode-5
CPU name sequence and initial driver positions still need runtime checks.

## Reproduction

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x418da0 --stop-address=0x419360 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41bfa0 --stop-address=0x41c120 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41b4a0 --stop-address=0x41bcb2 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44f060 --stop-address=0x44f078 original/asphalt-duell/AsphaltDuell.exe
```

No Wine run or Championship runtime capture was performed for this note.

## Original launch comparisons

The initial static investigation above preceded the following first-race runs.
The test uses the pinned executable, synthetic single-driver profile Alpha
(paint 0), controlled seed 10000, normal Single Player menus, first car
purchase, no garage changes and neutral controls. The hook observes race
setup, tick -1 and 481 post-motion samples (0 through 480). It does not
inject participant state. These runs do not test a finish or a promotion.

```sh
python3 -m analysis.qa_harness.championship_capture capture easy
python3 -m analysis.qa_harness.championship_capture capture easy --second
python3 -m analysis.qa_harness.championship_capture check easy --native build/core/mcr_versus_tracks
```

For `mcr.championship-launch.v1`, both runs must admit the same input,
media and independent observations. Check CPU controller binding and
difficulty, profile IDs, all vehicle resources and lap limits. Compare eight
cars' positions, horizontal velocities, yaw, checkpoint, lap counter,
crossing flag and direction counter. Strict repeat first, then native live
CPU decisions with no recorded commands supplied, exact integer fields and
1e-6 absolute tolerance on doubles.

| Difficulty | Original | Repeat | Profiles | Resources in participant order | Laps | Repeat | Native max error |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Easy | 20261213T122635Z-3809840 | 20261213T123139Z-3815423 | 0–6 | 266 267 281 269 283 271 285 273 | 4 | 481 × 80 exact | 1.0842021724855044e-19 P4 VX |
| Medium | 20261213T123701Z-3820800 | 20261213T124220Z-3827216 | 11–17 | 266 280 268 282 270 284 272 286 | 4 | 481 × 80 exact | 5.551115123125783e-17 P1 VX |
| Hard | 20261213T124633Z-3831805 | 20261213T125059Z-3836331 | 22–28 | 266 267 281 269 283 271 285 273 | 4 | 481 × 80 exact | 2.7755575615628914e-17 P3 VX |

The Easy menu images show Single Player, the difficulty dialog, the 11500
purchase screen and 1700 credits left on the game menu. The Easy pair
reported 254 draws at initialization and Medium reported 245. The native course runner constructs
the campaign using the application session and runs the shared race
coordinator. Agreement on pose is indirect evidence for the grid. No
direct comparison of the full queue, cursor or balances is implied.


The extended `mcr.championship-grid.v3` projection also compared 483 × 232
equipment and event fields exactly at setup, initialization and 481 steps
for each pair and the native run. This includes event 0 and repair counts,
combos and timers. No positive pickup event is required by these short cases.
Excluding the seed, ordered RNG caller, input state, value and output state
matched on every draw. Easy and Hard each used 253 draws and ended at
2351169126. Medium used 244 and ended at 2642361335. The comparison uses
`versus_setup.compare_setup` and `cpu_comparison.equipment_fields`.
