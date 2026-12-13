---
title: "MCR-13 open items, round 12: course-24 reverse drift, pitched muzzle, damage sources and world 40"
summary: "Static x86 re-decode of the drive reverse, steer and slope terms (course-24 drift not explained, native sign path matches), the pitched muzzle direction (dz = sin(pitch), observed in the ramp capture), a per-source damage verification table, float-store fixes in the barrier damage chain and slope term, and the world-40 selector decode (no in-game table path reaches it)."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - physics
  - damage
  - projectile
  - world-selection
---

# MCR-13 open items, round 12

## Scope and identity

- Pinned `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (checked before every read). Disassembly is `objdump -d -Mintel` on that file. Addresses are VAs (image base `0x400000`).
- Canonical `datfile.dat` SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- No Wine, Xvfb or GUI run was made in this round. Every original-side fact below is either a
  static decode or an existing raw capture that is present in this checkout (`analysis/raw/qa-harness`).
- Labels: **observed** = original runtime capture; **static** = pinned x86; **inferred** = reasoned from static
  or observed values; **unverified** = not established.

## 1. Course-24 reverse-phase drift (DEVIATIONS course-24 entry)

### 1.1 What the existing evidence quantifies

- **Source notes only.** The course-24 `left_turn` capture named in
  [MCR-10-COURSE-CONTACT.md](MCR-10-COURSE-CONTACT.md) (`analysis/raw/qa-harness/batch-c24-m7-left_turn`) is
  **not present** in this checkout, and no other worktree on this machine has it. The drift therefore cannot be
  re-measured here. The recorded numbers are: tick 222 signed speed matches; a velocity drift of about 0.001 per
  tick starts at tick 223; the first divergence is the tick-283 wall graze (scaled distance 0.06366 against the
  radius 0.06357 in the note, which is about 9e-5 and not the "3e-5" also written there; the two figures do not
  agree with each other).
- **Reverse and brake pair captures (observed, native-compared).** `mcr13-rev-both-a` and `mcr13-rev-both-b`
  (world 41, flat, no steering, prepared pose, one level-0 Micro per car) match the native replay to
  P0 y 8.9e-16 / 1.8e-15, P0 vx 2.1e-21 / 1.0e-20, P1 vx 3.7e-21 / 3.9e-21 (`pair_compare.json`, ticks 499..700).
  `mcr13-rev-p0-rest-a` produced no race and is not compared.
- **Coverage gap (verified by a manifest scan).** Across every raw QA `manifest.json` in this checkout, only the three rev runs contain a
  down (reverse or brake) span, and none of them contains a steer span. No checked-in capture therefore exercises reverse
  together with steering. The course-24 left turn is steered reverse, so that combination is the open path.

### 1.2 Static decode of the drive reverse, steer and slope terms (`FUN_00408590`)

| Term | Original (x86) | Native | Result |
| --- | --- | --- | --- |
| Speed `+0x730` at tick start | `call 0x4528b0` (sqrt of `vx^2+vy^2`), `0x40874a`, unsigned | `state.speed = sqrt(...)` after booster | match |
| Steer ratio `k_steer` | `+0x730 / +0xaa8`, clamped (`0x408aa1..0x408ac6`) | `speed_ratio` on `state.speed` | match |
| Branch A sign flip | delta nonzero and `dot(v, fwd) < 0` stores `+0x730 = -|v|` (`0x408f63..0x408fc5`) | `speed_negative` and signed `horiz_speed` | match (telemetry) |
| Branch A steered rebuild | `vel = +0x730 * fwd` with the signed value (`0x4090e4..0x409102`) | `vel = horiz_speed * cos/sin(yaw)` | match |
| Branch A zero-delta test | exact `fcomp` with `0.0` on delta (`0x408f63`, `0x408b2c`) | `std::abs(delta) > 1e-7` | **divergence, fixed** |
| Branch B zero-delta test | exact `fcomp` with `0.0` (`0x409148`) | `std::abs(delta) > 1e-7` | **divergence, fixed** |
| Branch B throttle direction | `+0x7a4` from the smoothed throttle sign (`0x409185..0x4091b8`), negates `d_yaw` | `throttle_dir` from `ctrl_throttle_eff`, negates `d_yaw` | match |
| Branch B `d_yaw` | `speed / 120 / radius * K` (`0x409159..0x409177`) | same | match |
| Speed loss | `min(v, loss)`, scale `(v - loss) / v`, `v` unsigned, `|sin(delta)| * v` gated on delta != 0 (`0x408d49..0x408da9`) | same | match |
| Drag | cubic `k_drag v^3 + k_roll` (airborne or recovering: `/5`), `v` unsigned (`0x408c28..0x408c7e`) | same | match |
| Slope drive force | `f_mag` stored as float (`fstp DWORD`, `0x408bd0`); `t1` on `fwd`, `t2` on `yaw + delta`; mean (`0x408b55..0x408c1a`) | `f_mag` was double; `t1`, `t2` same | **float store added** |

- `delta` is `[esp+0x18]` (double, `0x408b00`), so the exact zero test is on the steering delta itself.
- The sign of Branch A's reverse steer is taken from `dot(v_new, fwd_old)` on the same operands in both
  implementations (`0x408f98..0x408fb2`).
- The reverse-with-steer Branch A path is consistent with the static decode. No captured run exercises it, so it
  is decoded and not observed.

### 1.3 Conclusion for the drift

- **Not explained by reverse or brake handling.** Every reverse, brake and steer sign and speed branch of
  `FUN_00408590` matches the native. The two divergences found change behaviour only for `|delta| < 1e-7` (a
  steer-equivalent of about 3e-10) and for the float rounding of one slope product. Neither can produce a
  velocity drift of order 1e-3 per tick: the float rounding of `f_mag` is at most 2^-24 relative to a slope force
  of about 0.87, about 4e-10 per tick at the `/120` scale.
- **Still open.** The drive term responsible for the 0.001/tick drift remains unlocated. The remaining candidates
  need the course-24 capture, which is absent: the slope azimuth and magnitude of the course-24 faces
  (`CourseCollisionWorld::from_course_payload` computes them from the triangle normal), the barrier pass on
  sloped contacts, and the ground-height path. Reverse on a slope and reverse at speed into barriers remain
  unverified (MCR-13-PAIR-REPLAY-STEERING.md, "Unresolved").

## 2. Pitched shots

### 2.1 Decode

- **Trigger (static).** `FUN_0040aef0` (`0x40afc5..0x40b08b`) builds the origin as car position plus the
  matrix at car+0x56c applied to the local muzzle (+0x7f0). Its direction vector is column 0 of the same matrix:
  the third block of the output record is `M[k][0] + M[k][3]` (`0x40b06c..0x40b088`). `FUN_00411390` (called from
  `0x42040e` for the front trigger) normalises that third vector (`0x4114ac`, `fsqrt`), so the shot direction is
  `M e_x / |M e_x|`. The only other caller (`0x41025c`, an eight-way ring) passes `(cos a, sin a, 0)`, so it is never pitched.
- **Matrix (static).** `FUN_00408590` rebuilds the matrix every tick at `0x409404..0x40948c`: init with
  `FUN_004250e0` (identity, zero translation column), then three calls to `FUN_004252c0` with axis 0 and roll,
  axis 1 and `-pitch` (`fchs` at `0x40946a`), axis 2 and yaw. The helper mixes rows 1 and 2 for axis 0
  (`0x4252e1..0x425330`), so each call left-multiplies: `M = R_yaw R_pitch R_roll` (inferred from the row mixing).
- **Result.** `M e_x = (cos p cos y, cos p sin y, sin p)` with `p` the stored pitch, independent of roll (the roll
  rotation fixes e_x). `dz = sin(pitch)` is nonzero for any pitched car.
- **Existence in the original.** A pitched shot exists and was observed: `mcr13-t-w47-ramp-fire-a` fires at
  pitch 0.1655 rad (world 47 ramp, Missile); `mcr13-t-w47-lateral-missile-a` fires at pitch 0.0236 rad. The
  native replays of both match the Original z and position to 9e-8 and 6e-8 over 602 ticks
  ([MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md) section 4.5). The sign of dz is therefore observed.
- **Roll.** Captures carry zero roll, so roll-independence of the direction rests on the static row-mixing
  reading only (unverified by a run).

### 2.2 Native

- `fun_weapon_muzzle` (`include/mcr/simulation/fun_projectile.hpp`) already builds `rotate(1,0,0)` from roll,
  `-pitch` and yaw, which equals the decode above. No change was needed.
- Added test: `tests/fun/fun_projectile_expiry_test.cpp`, block "Pitched muzzle direction" (pitch 0.17, roll 0.31, yaw
  0.4): direction equals `(cos p cos y, cos p sin y, sin p)` to 1e-6, roll does not change it, and a pitched
  Missile moves in z by `step * dz`, with `|dz| > 0.1`.

## 3. Damage sources (what is verified and what is not)

Labels follow section 0. "Static" means the pinned x86 was decoded and the native matches it. The table cites the
runtime evidence that exists in the repository; raw directories cited by other notes but absent from this checkout are
marked so.

| Source | Original routine and amount | Native | Verified | Not verified |
| --- | --- | --- | --- | --- |
| Type-2 hazard (kind 12) | `FUN_0040e550`: 20 damage to self, cooldown 24, `0x40e566` | `self_damage(20)` with cooldown | static | runtime; hazard sound (D3: no key in native, audio only) |
| Self-hit by own rear mine, cluster, EMP mine | `FUN_0040fcd0` callers 30, 40, 10 with the deployer as source (`0x40fd23`, `0x40fe50`, `0x40ff17`) | same table | static | runtime self-hit in this checkout; EMP mine (10) is never armor-blockable |
| Projectile hit (shot table value) | `FUN_004117c0` table value `[mgr+7*id*8+0xc]` (`0x41197f`) | inherited front-world table | static call site | the table initialiser is not traced, so the values are unverified |
| Wall and barrier damage | `FUN_00409650` `0x409c21..0x409d24`: `ftol(10 s + 0.5)`, `s` from `raw / (+0xaa8/2) * 1.4f - 0.45f` clamped to [0, 1] | `original_barrier_impact` (float stores, this round) | static, formula and constants decoded; one course-0 `wall_hit` MATCH is cited in [MCR-10-QA-MATRIX.md](MCR-10-QA-MATRIX.md) (raw absent here) | The divisor is read directly as `fld DWORD [esi+0xaa8]` at `0x409ca9` (verified this round). Mapping `+0xaa8` to `nominal_speed` rests on one hit (MCR-10-RACE-LIFECYCLE.md); no runtime damage integer was re-checked in round 12 |
| Car-to-car collision | `FUN_0040d9b0` impulse, `ftol(10 J + 0.5)`, clamp [0, 1.5], booster x3 (`0x40e363..0x40e3ca`) | `vehicle_collision.cpp` already uses float stores | static ([MCR-13-CAR-COLLISION-RAM-BOOSTER.md](MCR-13-CAR-COLLISION-RAM-BOOSTER.md)); one contact fit cited in the native comment | further contacts; the spark (`FUN_00443fc0`) is unmodelled |
| Armor Up pickup (health = max) | `FUN_00410034`: health set to `+0x904`, latch cleared (`0x410068..0x41006e`) | `current_health = max_health` | static; synthetic test only | natural original pickup (none in the repository) |
| Ammo Up natural collection | `FUN_0040ed20` refill, definition row 10 (static) | refill world | natural drive-over run `mcr12-natural-ammo-up` recorded (ammo 0 to 1 at tick 552) | the raw output is absent from this checkout |
| Countdown and start-line kill | `FUN_00420fb0`, `FUN_004480e0`: 1,000,000 | sets the self-damage latch (D2 fixed) | static | runtime |
| Lava (theme 9) | `FUN_00408590` `0x408901`: 2 damage to self | `self_damage(2)` | static | runtime (course-27 telemetry is cited in code comments only) |
| Active armor | `15 < d < 1000` window, single boolean charge (`FUN_0040ef00`) | same | static; runtime blocked hit (MCR-13 round 7, cited) | the raw run is absent from this checkout |

Native-only gaps closed this round (static decode, asset-free tests):

- **Barrier damage float chain.** `original_barrier_impact` (`include/mcr/simulation/fun_damage.hpp`) stores the head-on
  term, `u`, the planar speed, `v.n/|v|` and the strength as float, as the x87 code does. The native had used double
  throughout. Search result: nominal speed `1.7640000581741333f` with forward (0.6, 0.8), normal (-0.8, 0.6) and velocity
  (0.36, -0.15) gives amount 1 in the double chain and 2 in the float chain. Test: `tests/fun/fun_damage_effects_test.cpp`.
- **Zero-speed case.** The x87 clamp stores -1 for an unordered `v.n/|v|` (speed 0). The helper does the same, so zero
  speed gives amount 0 as before.

## 4. World 40 reachability

### 4.1 Tables the original reads

- **Row table** at VA `0x46cbb8`: 12-byte triples, row `r` slot `s` at index `10 r + s`
  (`FUN_0044ed60`, `0x44ed6d..0x44ed76`). Rows 0..7 hold IDs `5 r + (s mod 5)`, that is 0..39
  (checked over the 80 entries; 40 is absent).
- **Special row -1** at VA `0x46cf78`: stage `s` at index 80 + `s`, IDs 41..51 (checked; the Fun clamp is stage 0..10).
- **Aliasing.** Row 8 starts exactly at `0x46cf78`, so row 8 slot `s` gives ID `41 + s`. Row 9 slot 0 gives 51, and
  row 9 slots 1..9 read float constants, not course records.
- **Negative indices.** The 60 entries before `0x46cbb8` contain no value 40 (checked).
- Conclusion: **no index the getter can address holds 40**.

### 4.2 Selection paths

| Path | Index written | Reachable IDs | Source |
| --- | --- | --- | --- |
| Liga A to G (versus, Time Trial, championship) | row = league `+0x3054` 0..6, slot = stage `+0x3058` 0..9 | 0..34 | [MCR-07 course world](MCR-07-COURSE-WORLD.md), [FRONTEND-LOCAL-PLAYERS.md](FRONTEND-LOCAL-PLAYERS.md) |
| League 7 "Moon" | row 7 | 35..39 | [FRONTEND-LOAD-CHAMPIONSHIP.md](FRONTEND-LOAD-CHAMPIONSHIP.md) (save-driven, observed with a state-injected save) |
| Fun tracks (modes 7..9) | row -1, stage 0..10 | 41..51 | `0x5267..0x5281` (`rand() % 11` for Random) |
| Liga Random (`Zufall`) | league and stage draw | not decoded; observed indices 5..28 (league*5+stage) | [FRONTEND-PREVIEW-TIMING.md](FRONTEND-PREVIEW-TIMING.md) |
| Save record league byte | `+0x7e` read as a signed byte (`0x41c17a`, `0x41c281`) | rows 0..7 valid; 8 gives 41..45 (Fun list); -1 gives Fun | this note, section 4.1 |

### 4.3 Writers of the selection fields

The pinned image contains 33 references to `0x3054` and `0x3058` (`objdump`, full text). The writers are:

- `0x418c61`, `0x418c67`: initialisation.
- `0x419339`, `0x41933f`: a new game zeroes league and stage.
- `0x419f4a..0x419fe0` (`FUN_00419580`): the navigation handler; events 1 and 5 advance the stage, and the
  stage wrap at 10 advances the league.
- `0x41c281`: save load, from the record byte read above.

No instruction writes 40. The reads include the `cmp` against 7 (`0x419bb9`, `0x419c09`) and against 8
(`0x41a149`, `0x41a1e8`), which are the row-7 and row-8 boundaries noted in the track inventory.

### 4.4 Answer

- **No in-game path selects world 40 in the pinned build**, by menus, a save record or a navigation event as
  decoded here. A save with league `7` selects 35..39 only, and a league `8` record aliases the Fun list.
- Not exhaustively traced: keyboard shortcuts outside `FUN_00419580`, and the Liga Random draw rule. A hidden key that
  writes the same two fields would have to appear in the 33 references above, and none writes a constant 40.
- The user's real profiles were not read or edited. World 40 can only be reached by editing the data, which is out of
  scope here.

## 5. Native changes in this round

| File | Change | Test |
| --- | --- | --- |
| `src/simulation/original_physics.cpp` | Branch A and Branch B steering zero tests use exact `delta != 0.0` (three sites, were `> 1e-7`) | `original-physics` `test_tiny_steer_uses_exact_zero_test` |
| `src/simulation/original_physics.cpp` | `f_mag` stored as float (`0x408bd0`) | covered by the physics regression set (no new asset test) |
| `src/simulation/original_physics.cpp` | Barrier damage and sound use `original_barrier_impact` (float chain) | `fun-damage-effects` (float case) |
| `include/mcr/simulation/fun_damage.hpp` | New `original_barrier_impact` and `OriginalBarrierImpact` | `fun-damage-effects` |
| `tests/simulation/original_physics_test.cpp` | New test | runs in `original-physics` |
| `tests/fun/fun_damage_effects_test.cpp` | Barrier float case, zero speed, clamp | runs in `fun-damage-effects` |
| `tests/fun/fun_projectile_expiry_test.cpp` | Pitched muzzle direction block | runs in `fun-projectile-expiry` |

No inventory file, generated JSON or function-map row was changed. The new comment in `original_physics.cpp` refers to
section 3 of this note.

## 6. Validation

- `dev` preset: build succeeded; `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local|viewer"` 99 of 99 passed (one `native-race-projection-local-capture` skipped by design).
- `core` preset: configure, build and `ctest` with the same exclusions: 96 of 96 passed (`msd-local-asset` disabled, `native-race-projection-local-capture` skipped by design).
- Direct runs: `mcr_original_physics_tests`, `mcr_fun_damage_effects_tests`, `mcr_fun_projectile_expiry_tests` (asset part not requested, so the asset-backed pitched-shot replay was not rerun here) pass.
- `analysis/scripts/check_docs.py`: passes. `analysis/scripts/mcr_preservation_audit.py` regenerated; `--check` reports the generated artifacts current.
- Not run: Wine, Xvfb, renderer and headless capture tests (excluded by the brief). The course-24 and course-0 captures were unavailable, so no runtime comparison was repeated.

## 7. Open items after round 12

1. Course-24 drift: the drive term is still unlocated. The capture `batch-c24-m7-left_turn` must be restored to this
   checkout (or regenerated) before any quantification. Reverse with steer on a slope is the untested combination.
2. Roll independence of the muzzle direction is inferred from the matrix order, not observed (all captures have roll 0).
3. Runtime damage integers were not re-checked after the float-chain change. The course-0 wall capture cited in the QA
   matrix is absent here.
4. Armor Up natural collection has no original run.
5. Hazard sound D3 and the low-health latch D4 (unchanged from [MCR-13-DAMAGE-HANDLING-EFFECTS.md](MCR-13-DAMAGE-HANDLING-EFFECTS.md)).
6. Liga Random draw rule and any keyboard shortcut outside `FUN_00419580` are not traced.
