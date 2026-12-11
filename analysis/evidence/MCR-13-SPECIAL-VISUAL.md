---
title: "MCR-13 special-equipment visuals: Active-armor absorb, Jumpjets and the Nitro flame raster identity"
summary: "Captures and static decode for three special-equipment visuals. Active armor: an absorbed Missile hit draws no visual, and the unprotected control draws the vehicle-hit explosion that the absorbed hit suppresses. Jumpjets: press and control captures show no emitted sprite or effect record. Nitro: the on-screen flame is the +120,+45 copy on the upper viewport raster; the other copy is not presented in the pre-HUD frame. No native frame comparison was run for these captures."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - visuals
  - nitro
  - armor
  - jumpjets
  - mcr-13
---

# MCR-13 special-equipment visuals

Pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`/mnt/asphalt`, verified by the runner). Labels: **observed** (capture or disassembly),
**inferred**, **unverified**. Tool: `analysis/qa_harness/mcr13_visual_frame_compare.py` (stdlib; reads the
ignored captures under `analysis/raw/qa-harness/`). PNG panels are in `analysis/raw/pr-evidence/mcr13-visual/`
(ignored; names below).

## Status

| Item | Status |
| --- | --- |
| Active armor, absorbed hit | **Observed: draws nothing.** Protected against unprotected Missile hit at tick 531: the unprotected control draws the vehicle-hit explosion (656 changed pixels on the struck car); the protected run draws none and its health bar stays full. Native code draws no armor visual (sound only). Native frame compare **not run**. |
| Active armor, shield message or icon | None found: no HUD or car-draw routine reads `+0xb8c` or `+0xb09` (static), and the protected frame adds no pixels. |
| Standard Missile accepted-hit explosion | **Observed in the control, not drawn natively.** Native has impact visuals only for Laser (ID 4) and EMP (ID 6). Not implemented; `D-41`. |
| Jumpjets | **Observed: nothing emitted.** Press and control: identical sprite-record counts (22 type-0, 0 type-1 at 504, 520, 540, 560), identical effect dumps, identical upper viewport. Only pixel change: a 550-pixel HUD icon in the lower band at 504 and 540. Native Jumpjet visuals: not compared. |
| Nitro exhaust flame | Original draws it (observed). Static decode and record check: `MCR-13-NITRO-FLAME-EMITTER.md`. The flame in the presented upper (P1) viewport is raster `0x2dcb020`'s copy (offset from the other copy +120,+45 at tick 520, +197,+18 at 560). Native draws one copy through its P0 camera (inferred: the other copy). Whether that matches the original is **unverified**. |
| Car-to-car spark (`FUN_00443fc0`) | Not started. `FUN_00443fc0` only stores a volume byte in the audio record with that handle (`0x443fc0..0x444009`). |

## Active armor: absorbed hit (observed 2026-12-11)

### Static decode (`analysis/raw/mcr13-combat/text.dis`)

- `FUN_0040ef00` (VA `0x40ef00`): with `+0xb8c != 0` and `15 < d < 1000` (`0x40ef0f..0x40ef1b`) it calls the
  positional sound routine `0x443e10` with 416 (`push $0x1a0`, `0x40ef47..0x40ef4c`), clears `+0xb8c`
  (`0x40ef51`) and returns 0 (`xor %al,%al`). That branch makes no scene, sprite, HUD or effect call.
- The caller `FUN_004117c0` (projectile manager) tests the result at `0x411984`: `test %al,%al; je 0x4119af`.
  A blocked hit therefore skips `FUN_0040c840` and `FUN_00412650` (vehicle-hit impact, call at `0x4119aa`).
- The EMP check `FUN_0040e5a0` (protected branch `0x40e612..0x40e656`) plays 416 and clears the byte; no
  scene record (`MCR-13-DAMAGE-HANDLING-EFFECTS.md`).
- Complete displacement scan of `text.dis` for `+0xb8c` and `+0xb09`: writers `FUN_0040ed20` (refill copies
  `+0xb09` to `+0xb8c`, `0x40ed60`), `FUN_0040c9f0` (`0x40cd95..0x40cda8`, same copy; trigger not decoded),
  `FUN_0040d380` (destruction clear, `0x40d406`), `FUN_00407ce0` (reset, `0x4080c0`), consumers `FUN_0040e5a0`
  and `FUN_0040ef00`. No HUD or car-draw routine reads either byte.

### Captures (headless runner, same route as round 7 `mcr13-t-armor-missile-a`)

Route: `--buy weapon:3 --model 0`, prepared pose `--pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499`,
P0 front keys `500:506:0x40` and `620:626:0x40`, second Missile prepared at 600 (`FUN_PREPARE_FRONT_TICK=600`,
`FUN_PREPARE_FRONT_CAR=0`, `FUN_PREPARE_FRONT_ID=3`), P1 parked, end tick 900, `--special-trace`, `--keep-frames`,
`FUN_CAPTURE` 520, 530, 531, 532, 536, 545.

| Run | Difference | Result |
| --- | --- | --- |
| `mcr13-v-armor-prot-a` | `--shim FUN_PREPARE_ACTIVE_ARMOR=1` | exit 0, 161 s, race entered, profile restored |
| `mcr13-v-armor-ctrl-a` | no armor preparation | exit 0, 160 s, race entered, profile restored |

Pose file (`fun_duel_pose.bin`, the same tick in both runs):

| Tick | P1 health protected / control | P1 x protected / control | P0 |
| ---: | --- | --- | --- |
| 525 to 530 | 60 / 60 | 4.8526 / 4.8526 | identical |
| 531 | 60 / 20 (control Missile hit) | 4.8526 / 4.8526 | identical |
| 532 | 60 / 20 | 4.8526 / 4.8501 | identical |
| 545 | 60 / 20 | 4.8526 / 4.8291 | identical |
| 651 (manifest `health_changes`) | 60 to 20 (protected takes the second Missile) / 20 (no change) | | |

Pixel mismatches, RGB565, pre-HUD frames (`mcr13_visual_frame_compare.py bands`):

| Tick | Upper 0..219 | Lower 220..439 | Gap 440..459 | Reading |
| ---: | --- | --- | --- | --- |
| 520, 530 | 0 | 0 | 0 | identical before the hit |
| 531 | 656 (box 319,76..346,109) | 0 | 0 | control explosion on the struck car; protected has none |
| 532 | 69,363 (full view) | 656 (box 303,376..330,409) | 0 | upper view follows P1, which the control pushes; the lower view shows the same 656-pixel explosion |
| 536 | 104,395 | 300 (box 161,222..210,227) | 0 | P1 health-bar segment and knock-back |
| 545 | 113,799 | 2,278 | 0 | knock-back; health bar |
| 909 | 658 (box 307,69..335,102) | 300 | 0 | protected car smokes after its second hit (651), which lands only in the protected run |

Crops: `armor-t531-prot-vs-ctrl-p1-car.png` (protected, control, red difference map; the control explosion is the
only difference in the car area) and `armor-t909-prot-vs-ctrl-p1-car.png`.

**Reading (observed).** The absorbed hit draws no armor visual. The only visual the unprotected hit adds is the
vehicle-hit explosion, and the absorb suppresses it. The protected frame matches the pre-hit frame at the car.
The full-view differences from 532 come from the control's knock-back of P1 and the camera that follows P1 in
the upper viewport; the lower viewport changes only by the explosion, so it follows P0, which both runs leave in place.

### Native

- `emit_projectile_hit_cues` skips blocked hits (`src/simulation/combat_cues.cpp`, `if (hit.blocked) continue`).
- The laser impact list skips blocked hits (`include/mcr/simulation/fun_laser_impact_effects.hpp:30`).
- The native shield path plays `shield_block` only (`src/app/native_race_viewer.cpp`, `fun_shield_block_position`).
- Therefore the native draws no armor visual for an absorbed hit, and no code change was needed for the absorb.
  **Inferred from code; no native frame compare was run** for this pair (no replay of this Fun route exists).

### Gap found, not absorption: standard Missile accepted-hit explosion (`D-41`)

- The control explosion at 531 (above) is the accepted-hit impact that `FUN_00412650` triggers. The native
  viewer has attached impact visuals only for Laser (`FunLaserImpactVisual`) and EMP (`FunEmpImpactVisual`).
- **Observed:** the control shows the explosion in both viewports. **Not implemented:** its effect ID, sprite
  bank and frame timing are not decoded for weapon 3. This is a missing visual for unprotected Missile hits.

## Jumpjets (observed 2026-12-11)

Runs: `mcr13-v-jump-press-a` (`--buy special:3 --model 7 --p0-key 500:506:0x100`) and `mcr13-v-jump-ctrl-a` (same,
no key). Both: `SCENE_DUMP=1`, `FUN_SCENE_ORDER_TRACE=1`, `FUN_EXTRA_TRACE=1`, `FUN_EXTRA_DIK=0x39`,
`FUN_CAPTURE` 504, 520, 540, 560, end 700, `--keep-frames`. Both exit 0, race entered, profile restored.
The control launched with a 1-minute load of 3.04, just above the notes' gate of 3; the run was not repeated.

| Check | Press | Control | Reading |
| --- | --- | --- | --- |
| `scene_sprite_sources` records, ticks 504, 520, 540, 560 | 22 type-0, 0 type-1 | identical | no sprite records emitted |
| `scene_effects_<tick>.bin` | 5,848 bytes | byte-identical | no effect-manager change |
| Sprite dumps | 6 files, one 28x15 object | 6 files, one 28x15 object at a different address and position | same object kind; not a new emission |
| Pose (P0, P1) at start and tick 709 | grid cells | identical | the route has no drive keys; the summary shows no car movement |
| Upper viewport, ticks 504 to 560 | 0 changed pixels | | |
| Lower band, 504 and 540 | 550 changed pixels, box 19,361..117,400 | | a HUD special-status icon (olive in press, white with red cross in control) |
| Lower band, 520 and 560 | 0 | | icon absent in both |

Crop: `jump-lower-band-t504-520-540-560-press-left-ctrl-right.png` (2x; press left, control right).

**Reading (observed).** Jumpjet activation emits no sprite or effect record in this capture, and the upper
viewport is identical with and without the key. The only pixel difference is a HUD special-slot icon, which
flashes at 504 and 540. The static claim (no emitter; `FUN_0040b9c0` reads no Jumpjet field) holds for this
activation. **Limits:** stationary car, model 7, one activation. A moving or airborne car (ramp) is not repeated
here; round 17 covers the motion with a native comparison.

## Nitro flame: raster identity (2026-12-11)

The flame's two blit groups target two 640x220 rasters (`fun_nitro_pixels.bin`, run `mcr13-nitro-m7-press-c`,
80 records; frames from the plain runs `mcr13-nitro-m7-press-a` and `mcr13-nitro-m7-control-b`):

| Tick | Raster | Blit origin (object `+0x50/+0x54`, first record) | Final post-blit raster against pre-HUD frame |
| ---: | --- | --- | --- |
| 520, 560 | `0x2d86420` (520), `0x2e36420` (560), called **A** | (265,89) | no row offset 0..240 matches (best 11.5% sampled equality at offset 13) |
| 520, 560 | `0x2dcb020` (520), `0x2e7b020` (560), called **B** | (385,134) at 520; (462,107) at 560 | **exact match at offset 0 (100% sampled)** at 520: B is the upper pre-HUD viewport |

- Within a tick, B's origin is A's origin plus one constant offset for all 20 records: `(+120,+45)` at tick 520 and
  `(+197,+18)` at tick 560 (checked record by record). The `+120,+45` label is therefore tick-specific. A's first origin
  stays at (265,89) at both ticks while B's moves with the car, which suggests A follows P0's view and B follows P1's
  (inferred from the origin motion; the lower band below matches neither raster).
- Raster base distance `0x44C00` = 220 rows at a 1280-byte pitch.
- The on-screen flame (press against control at 520, box 395..639 x 0..169) lies on B's footprint (406..439 x 134..167
  for the first record). A's first-record footprint (286..319 x 89..122) lies outside every change box, so its
  copy is not visible.
- Camera follow (observed): the upper band changes little while P1 is parked and P0 boosts (3,854 px at 560),
  and the lower band changes by 51,418 px at 560. In the armor pair the upper band moves with the knocked car
  and the lower band does not. So the upper viewport follows P1 and the lower viewport follows P0.
- Lower band content (rows 340..459): it matches neither A nor B at any offset, and it shows no flame at 520 or 560.
  Either later draws change raster A after its last blit, or A is not presented. These two cases are not
  separated here (B's final content equals its last blit exactly, so later draws do not touch B).

**Conclusion.** The flame that the original presents in its upper pre-HUD viewport is the B copy (raster
`0x2dcb020`, a P1-centred view of P0's flame). The A copy (raster `0x2d86420`, a P0-centred view by origin motion) is
not in the pre-HUD frame at 520 or 560. The native viewer draws one copy through its P0 camera
(`src/app/native_race_viewer.cpp`, `camera_origin_for_state(orig_state)`), which by that camera is the A-type copy
(inferred). Native therefore draws a flame in a view where this capture shows none, and does not draw the B copy
that the original shows in the P1 view; the single-view native viewer has no path to that view. Whether the native
P0 view corresponds to any presented original view is **unverified**: a viewport-registered native comparison is
needed. No code change was made on this basis.

Crops: `nitro-t520-upper-press-vs-ctrl.png`, `nitro-t560-upper-press-vs-ctrl.png` (press, control and difference),
`nitro-t560-full-press-a.png` and `nitro-t560-full-control-b.png` (full pre-HUD frames).

## Nitro static decode and earlier captures (2026-12-11)

1. **Gate.** In `FUN_0040b9c0` (RVA `0xb9c0`), after the 26-slot plume loop, `car+0x874 > 0` and `car+0x795 != 0`
   (`0x40be41..0x40be57`); otherwise the routine jumps to `0x40c0f8`.
2. **Loops.** Outer `k = 0..1` (`0x40c0ea..0x40c0f2`) and middle `i = 0 .. car+0x308 - 1` (`0x40bf69..0x40c0e0`):
   20 records per tick when the count is 10 (count inferred from the observed 20 records).
3. **Records.** Each goes to the scene queue at `scene+0x1b84 + 28·count` (cap `0x3e8`, overflow flag at
   `0x40c052`). Sprite object `scene+0x1aa6c + 4·car[0x300]` (`0x40c03e..0x40c067`); record flag `+0x19` is 0.
4. **Inputs (inferred).** Nozzle base `car+0x5f8` (set at `0x408202`); samples at `car+0x604 + 120·k`; one draw per
   sample from the cosmetic RNG `0x44fcb0` (`0x40bfda`).
5. **Audio only in the boost path.** Sound loop 380 (`FUN_0040c150`, `0x40c16f`); pitch `car+0xab4` 8000 while
   boosting (`FUN_0040c280`, `0x40c71c..0x40c730`). `FUN_0040aef0` (`0x40b229..0x40b3b8`) calls no draw routine.
6. **Sprite.** DAT 357 BM15 bank at offset 142829, frame 0 76x55 at (-38,-17) (byte match with the captured
   sprite object at tick 520).

Captures for the frame differences (press-a against control-b, RGB565 over 640x460; includes car motion):

| Tick | Mismatches | Bounding box | Note |
| ---: | ---: | --- | --- |
| 520 | 2,132 | 395,0 .. 639,169 | flame and car shift |
| 560 | 65,845 | full | car moved under boost |
| 600 | 63,029 | full | same |
| 640 | 71,156 | full | same |
| 680 | 69,902 | full | same |
| 709 | 71,999 | full | same |

Scene-dump runs are not pixel-equivalent to plain runs (press-b and press-a differ in 60,747 pixels at tick 520),
so the plain pairs above are used for pixel work.

## Not verified

1. Native frame comparison for the armor pair, the Nitro flame and the Jumpjet HUD icon. No native replay of these
   Fun routes exists, so native mismatch counts are **not measured** for this round.
2. Which native viewer (P0 camera) corresponds to raster A or B, and whether the native copy matches the presented flame.
3. What raster A is in the final frame (later draws or not presented), and what the lower band's P0 car looks like.
4. Standard Missile impact explosion: effect ID, sprite bank and frame timing (`D-41`).
5. Armor visuals on the EMP path (`FUN_0040e5a0`) and with a purchased armor on a moving target.
6. Jumpjets with a moving or airborne car; Nitro with P1 moving.

## Run incident (for the record)

One control launch (`mcr13-nitro-m7-control-a`) was started in a subshell that the tool lost track of.
Its run directory was deleted while the game was still running, and the profile was restored from the
runner backup and then re-seeded by the live process. The live process was terminated with SIGTERM.
The profile was restored from the intact `profile-before.ini` of `mcr13-nitro-m7-press-a` (hash `4cf7647c`),
and every later run reports `profile_restored: true` with a matching hash. The broken directory was removed.
This round's runs (`mcr13-v-armor-*`, `mcr13-v-jump-*`) all report `profile_restored: true` and profile hash `4cf7647c`.
