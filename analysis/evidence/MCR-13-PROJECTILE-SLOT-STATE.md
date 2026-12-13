---
title: "MCR-13 projectile slot state: stored ground (D-27) and x87 precision of the edge routine (D-28)"
summary: "Static decode of every write to projectile record +0x314 (spawn FUN_00411390, ground routine FUN_00412190, compaction FUN_004125c0), the carry-over path through reused slots, the first-pass gate difference it causes, the x87 control word set at CRT start (53-bit), and the operation-by-operation precision of the edge routine FUN_00412ad0. The native changes for D-27 and D-28 are applied (section 12): the stored-ground slot memory and 53-bit double arithmetic. Every stored prepared-pose and pair capture is unchanged. No Original run in this note."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - terrain
  - precision
  - mcr-13
---

# MCR-13: projectile slot state (D-27) and edge-routine precision (D-28)

- Date: 2026-12-08. Static analysis (sections 1 to 10) and native changes with stored-capture
  verification (section 12). No Wine, Xvfb or Original runtime was started. The only captured data
  used are the stored captures under `analysis/raw/qa-harness`, read as data or replayed natively.
- Pinned executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (`original/asphalt-duell/AsphaltDuell.exe`, verified before decoding).
- Disassembly: `objdump -d -M intel` on the pinned PE, ranges `0x411390..0x41178d` (spawn),
  `0x4117c0..0x411b2e` (object pass), `0x412190..0x41241f` (ground), `0x4125c0..0x41264e`
  (compaction), `0x412ad0..0x412e4a` (edge). Scratch listings were kept outside the repository.
- Labels: **observed** (Original capture, cited run), **static** (pinned x86), **native-test**,
  **inferred**, **unverified**.
- Slot convention: record `k` of the manager (`manager + 48*k`) has its fields at the offsets
  used in [MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md) section 1. Field `F` of
  record `k` is `manager + 48*k + F`. `+0x314` is record offset `0x1c` (the stored ground).
  The probe row layout (`analysis/qa_harness/shim/dinput_qa_shim.c`, 9 u32 per tick) reads the
  same address (`rec = manager + 0x2f8 + 48*index`, `+0x1c` = ground).

## 1. Answers

| Question | Answer | Label |
| --- | --- | --- |
| Does spawn write `+0x314`? | No. `FUN_00411390` (`0x411390..0x41178d`) has no store to `+0x314`. The only `+0x1c` accesses in it read the weapon-definition row (`ebx`), not the slot. | static |
| Is the whole slot zeroed or memset at spawn? | No. No `rep stos` or call clears a record. Spawn writes individual fields; the only zeroed slot dword is `+0x318` (`0x411488`). `+0x314` is not written. | static |
| Is `+0x314` copied from the car at spawn? | No. Spawn never reads a car record. The native seed `car.ground_z` has no counterpart in the Original. | static |
| Is the record moved on compaction? | Yes, wholesale. `FUN_004125c0` copies 48 bytes (`rep movs`, 12 dwords, `0x41262b`) from the last live record (`count-1`) into the vacated index, rechecks the same index, and decrements `count`. The vacated tail is not cleared, so it keeps the moved record's bytes. | static |
| Who writes `+0x314`? | Only `FUN_00412190` (three sites, section 3). | static |
| Fresh-slot value | 0 at every observed first pass (six Swarmer slots at tick 504; Plasma slot 0 at tick 504, where the pool already held 12 entries, so its freshness is not established). Consistent with zeroed pool memory at process start. The zeroing of the pool allocation was not decoded. | observed; zero-init inferred |
| Reused-slot value | The previous occupant's last stored ground (carry-over through compaction and the uncleared tail). Not observed. | static |

## 2. Spawn: which fields are written (`FUN_00411390`)

| Address | Write | Field |
| --- | --- | --- |
| `0x411488` | `mov [edx+esi+0x318], eax` with `eax = 0` | `+0x318` (= 0) |
| `0x4114dc`, `0x411528` (and loop) | position stores | `+0x2f8..+0x300` |
| `0x4114fa`, `0x411586` | direction stores | `+0x304..+0x30c` |
| `0x4115b7`, `0x4115c0..0x4115ce` | speed | `+0x310` |
| `0x4115e5`, `0x4115fc` | weapon ID and second byte | `+0x320`, `+0x321` |
| `0x41160f` | byte zero | `+0x325` |
| `0x411641` / `0x411656` | owner immunity (`rate/20` or 1) | `+0x322` |
| `0x4116b4` | layer byte = 0 | `+0x323` |
| `0x4116a0`, `0x41167a` | lifetime word | `+0x326` |
| `0x4116dc`, `0x4116f1` | byte | `+0x324` |
| `0x41172f`, `0x411744` | dword (sound handle or `-1`) | `+0x31c` |
| `0x41175e`, `0x411768` | count and high-water mark | `0x60b8`, `0x60d8` |

`+0x314` is absent from this list. The layer byte `+0x323` is zeroed at spawn, so the first
edge pass tests against layer 0, which the native also seeds. `+0x314` is the only per-shot
field that the spawn leaves unset.

## 3. Ground routine `FUN_00412190`: when `+0x314` is stored

Entry state after the edge pass: slot index `k` (argument 4), manager, candidate array,
vertex base. The routine tests candidate faces against the slot XY (three 2D sign tests per
face, `0x4121e2..0x412247`). For a face that passes all three tests (`0x412249..0x412254`), it
calls `FUN_00412430` for the height `h` at the slot XY (value left in st0). Two frame locals
drive the store:

- local 4 (`[esp+0x14]` after the pushes) is the chosen candidate index, initialised to `-1`
  at `0x4121a6`;
- local 0 (`[esp+0x10]`) is the outer candidate index.

| Site | Condition | Stored value | Effect |
| --- | --- | --- | --- |
| `0x412270` (`fstp [esi+0x314]`) | face passed, no candidate chosen yet (local 4 < 0) | `h` | chooses this candidate |
| `0x412291` (`fstp [esi+0x314]`) | face passed, a candidate already chosen, and `h < z` (`fcom [slot+0x300]`, `0x41227c..0x412287`) | `h` | chooses this candidate |
| (no store) | face passed, candidate already chosen, `h >= z` | none | previous `+0x314` kept |
| `0x4123f6` (`fst [esi+0x314]`) | no candidate chosen after the loop, or no candidate at all (`0x4123d2`) | `FUN_0044cf80(x, y)`, unconditional | fallback height |

After the store, the expiry test `0x4123b9..0x41240d` compares slot `z` with the stored value
and expires the shot when `z < stored` (impact sound `FUN_004128f0`, lifetime `-1`). The layer
byte `+0x323` is written from the chosen face (`0x4122dc`).

Consequence (static, corrected 2026-12-08): the stored value after the routine equals the
native `height` in every branch. A later containing face with `h >= z` leaves the earlier store
in the Original, and the native's `height` is likewise unchanged (`if (!chosen || next < z)`). So
the native per-call update `shot.ground_height = ground.height` reproduces the final stored value.
The stored-ground difference is the seed at spawn and the slot memory (sections 1, 2, 6, 12), not
the store rule. The previous text ("differs when two or more faces pass") was wrong.

## 4. Compaction `FUN_004125c0`

Called at the end of the object pass `FUN_004117c0` (`0x411b22`, after the loop that advances,
edge-tests and ground-tests each record). Per index `i`, from 0:

1. `dec` the lifetime word (`0x4125dd`);
2. if `< 0`: EMP-missile (ID 6) terrain impact `FUN_004128f0` (`0x4125f1`), then sound stop
   `FUN_00443f30` if the handle is non-negative;
3. if `i < count-1`: `rep movs` of 48 bytes from record `count-1` into record `i`
   (`0x41261f..0x41262b`);
4. `dec count` (`0x412631`), then recheck `i` without advancing (`0x412641`).

So the native `for (i...) if (lifetime < 0) { shots_[i] = shots_.back(); pop_back(); }` has the
same index order and the same swap-and-recheck. Native does not reproduce the uncleared tail
bytes. The moved record keeps its `+0x314`; the vacated index keeps its old `+0x314`.

## 5. Captured evidence (`fun_d27_edge.bin`, read as data)

Rows are 9 u32 per tick at the edge call site `0x4118a2`, after the advance and before the edge
routine. The parser reads the stored ground at column 3 and `z` at column 8.

| Run | Rows | Tick | Stored `+0x314` | `z` |
| --- | --- | --- | --- | --- |
| `mcr13-t-w43-plasma-desc` (car ground 0.75) | slot 0, 481 ticks (504..984) | 504 | 0 | 0.79 |
| same | | 505 | 0.75 | 0.79 |
| same | | 506..517 | 0.75 | 0.79 |
| same | | 518..555 | 0.7393 falling to 0.2761 | 0.79 |
| `mcr13-swarmer-m4-b` (flat, ground 0) | six slots, tick 504 | 504 | 0 (all six) | 0.04 |

The Plasma first pass reads 0 although the car ground is 0.75 (observed). From tick 505 the
stored value follows the ground (observed, every tick while the ground is below `z`). The Swarmer
rows stay 0 because the ground is 0, so these rows cannot distinguish a stored 0 from no store
on flat ground.

## 6. D-27: the difference and when it is observable

Native seeds the first-pass gate with `G = car.ground_z` (`fun_front_projectile_world.hpp`,
`shots_.push_back` in `update`). The Original seeds it with the slot's previous `+0x314`, which is
0 for a never-used index and the previous occupant's last stored ground for a reused index.

Gate decisions on the first pass, with post-advance height `z1` (the muzzle is at car `z + 0.04`,
so `z1 = G + 0.04` on the ground):

- native gate open iff `z1 - G < 0.05`, which is always true for an on-ground car (`0.04 < 0.05`);
- Original gate open iff `z1 - S < 0.05`.

They differ when a boundary edge is hit on the first pass (layer match, face bit 2 clear, edge
test passes) and one gate is open while the other is closed. For a fresh slot (`S = 0`) the
Original is open only when `z1 < 0.05`, that is when the car ground is below about 0.01.

So the difference is observable exactly when all of the following hold:

1. the shot's first advance (one step, `speed/120`) crosses a boundary edge of the shot's layer
   on a face whose bit 2 is clear, i.e. the muzzle is within one step of a wall in the fire
   direction;
2. the car is elevated (`G` at least about 0.01 for a fresh slot), or the reused slot's old
   stored ground differs from `G` so that the two gates disagree.

Effect when it happens: native reflects (Plasma) or expires (other rows) on the first pass;
the Original's gate is closed, so it lets the shot pass and runs the ground routine only. The
output then diverges from that tick on. The Plasma capture's first advance did not cross a
boundary (MCR-13-TERRAIN-COVERAGE section 1.1), so the divergence is latent in that run. No run
on file separates it.

Verdict: native seeding from `car.ground_z` does not match the Original. It agrees only when
the car is at ground 0 (or within about 0.01 of it), or when no boundary edge is crossed on the
first pass.

## 7. Native change for D-27 (applied; section 12)

Mirror the slot memory for the stored ground, not the car (as applied in
`include/mcr/simulation/fun_front_projectile_world.hpp`; section 12 records the change from the
first version of this proposal, whose compaction copy ran before the pop):

```cpp
// fun_front_projectile_world.hpp (as applied)
std::array<float, 500> slot_memory_ground_{};   // zero at process start (assumed); never cleared

// spawn in update(): seed from the slot the original would reuse
const float seed = slot_memory_ground_[shots_.size()];     // not car.ground_z
shots_.push_back({motion, ..., seed, ...});

// ground routine: store only where FUN_00412190 stores (section 3)
// (today: shot.ground_height = ground.height, unconditional)

// compaction, before pop_back of index n-1 (n = shots_.size()):
slot_memory_ground_[n - 1] = shots_[n - 1].ground_height;  // the original keeps the bytes
if (i + 1U != n) shots_[i] = shots_.back();                 // carries ground_height
```

Open for this change: the zero state of the pool at race start (not decoded: the reset path
at `0x411374` writes the count and `0x60d8` but does not clear records), and the store rule of
section 3 (the native still updates every tick). Both are latent for the captured runs.

## 8. D-28: x87 precision of the edge routine (applied; section 12)

### 8.1 Control word

The CRT initialiser at `0x451ee0` (address present in the CRT init table, file offset
`0x6e1f0`) calls `0x4533ad`, which runs `_controlfp(0x10000, 0x30000)`, that is `_PC_53` under
`_MCW_PC`, and then `fnclex`. No `fninit` exists in the binary, and no other `_controlfp` call
with a precision bit is present. So the x87 precision control is 53-bit (double) for the whole
run, as set by the CRT. The trig wrappers (`0x452772..0x452782`, `0x452818..`, `0x452988..`)
compare the control word with `0x027F` and set it only when it differs.

- Static: `0x4533ad` and the init-table entry. Runtime value: **unverified** (no Wine run).
  DirectDraw, DirectSound and DirectInput were not decoded for FPU changes.
- Consequence: x87 arithmetic in this binary rounds every intermediate to a 53-bit significand.
  That is IEEE `double` arithmetic. Only `DWORD` stores round to float32. The 64-bit `long double`
  that `fun_projectile.hpp` uses (advance, reflection) is wider than the Original.

### 8.2 Edge routine operations (`FUN_00412ad0`)

| Step | Operation (address) | Intermediate precision | Stored |
| --- | --- | --- | --- |
| step | `fild rate`, `fdivr speed` (`0x412ad0..0x412aea`) | double | `float` (`0x412b17`) |
| P | `P.x = -(step*dir.x)` (`0x412b1f..0x412b27`), `P.y` (`0x412b2b..0x412b37`) | double | `float` |
| e | `e.x = b.x - a.x` (`0x412ba0..0x412baa`), `e.y` (`0x412bae..0x412bb5`) | double | `float` |
| V1 | `ex*Py - ey*Px` (`0x412bb9..0x412bc9`) | double | not stored; skip if 0 |
| inv | `1.0 / V1` (`0x412bdc..0x412be4`) | double | `float` |
| t | `N_t = (cur-a) x P` (`0x412bea..0x412c02`), `t = N_t * inv` | double | not stored; tested in [0,1] (`0x412c04..0x412c1d`) |
| rev | `N_r = (a-cur) x e`, `rev = -N_r * inv` (`0x412c22..0x412c42`) | double | `float` (`0x412c42`) |
| rev range | `rev >= 0` on the double (`0x412c46`), `float(rev) <= 1` (`0x412c53..0x412c5f`) | double / float | not stored |
| gate | `z - S` (`0x412cd2..0x412cdd`, `0x412dc8..0x412dd2`) compared with the double constant 0.05 (`ds:0x45c488`, `fcomp QWORD`) | double | not stored |
| reflect normal | `len = sqrt(ex^2+ey^2)` (`0x412d1d..0x412d2b`), `n.x = float(-ey/len)` (`0x412d35`), `n.y = ex/len` | double | `n.x` float |
| reflect dir | `f1`, `f2` (`0x412d41..0x412d83`), `d' = (f2*n.x - f1*n.y, f1*n.x + f2*n.y)` | double | `float` (`0x412d73`, `0x412d83`) |
| undo / advance | `x = float(x + Px)` (`0x412cf7..0x412d03`); after reflection `x = float(step*d'.x + x)` (`0x412d8b..0x412d9b`) | double | `float` |
| expiry | x: `cur - ((rev_f*step_f)*dir.x)`; y and z: `cur - ((rev_f*dir)*step_f)` (`0x412de5..0x412e33`; z uses `dir.z` at `+0x30c`) | double, product order as the x87 code runs (corrected 2026-12-08: y and z multiply by the direction first) | `float` |

Two facts for the native proposal:

- The edge test is a segment from the current point `cur` in direction `P = -(step_f * dir)`.
  It is not the segment from the pre-advance point. The original uses the nominal step vector,
  not the difference of two rounded positions.
- `inv` is rounded to float before the fraction products, so `t` and `rev` carry a
  float-rounded reciprocal. `rev` is stored as float and its upper bound is tested on the stored
  value.

### 8.3 Native versus Original (`find_fun_projectile_edge_contact`, `advance_fun_projectile`, reflection)

| Item | Original | Native (`fun_projectile.hpp`, `fun_front_projectile_world.hpp`) | Effect |
| --- | --- | --- | --- |
| Edge segment | `(cur, P)` with `P = -float(step*dir)` | `(cur, prev - cur)` with `prev - cur` of two rounded floats | the current position is rounded once, so `prev - cur` misses `P` by up to half an ulp of the position (2.4e-7 at |x| in 4..8, ulp 4.8e-7) against a step of about 8e-3: relative error up to about 3e-5 in `t` and `rev`; decides only vertex-exact or near-boundary hits, and shifts the expiry point by at most a few 1e-7 |
| Edge arithmetic | double, float only at stores | float products and differences (`cross` of floats) | rounding at each product; decides near-boundary accept/reject |
| `inv` | `float(1/V1)` | float division | 1 float ulp of `t` and `rev` |
| `t` bounds | double | float | boundary ties only |
| `rev` bounds | `>= 0` on double, `<= 1` on float | `>= 0` and `<= 1` on float | same for `<= 1`; `>= 0` differs only for sub-float values |
| Expiry | `cur - (rev_f*step_f)*dir` | `current + rev*(prev - current)` | last-bit position, not observed |
| Gate | `z - S` in double vs double 0.05 | float subtraction vs double 0.05 | differs only when `z - S` is within one float ulp of 0.05 |
| Advance | `float(step_d*dir + pos)`, `step_d` double (PC 53) | `long double` step and sum, then `float` | wider than the Original; rare double-rounding ties |
| Reflection | double intermediates, float stores | `long double` intermediates, float stores | same as advance |

Observed agreement: the Missile expiry at the south boundary (world 43, tick 543, y -9.3) matches
within 4.3e-8 across the run, which is below one float ulp at that magnitude (9.5e-7), so the
Original and Native expiry floats coincide there. The Plasma bounce run matches within 5e-9.
So the D-28 differences are not observed in any capture.

### 8.4 D-32 coverage

D-32 (`fun_weapon_muzzle`, `original_projectile_vehicle_contact`) covers the muzzle origin
(float32 car position plus offset) and the owner-contact predicate (float32 stores, double
between stores). It does not touch the edge routine, the gate subtraction, the reflection or
the advance. Its header comment says double is "at least as wide as the x87 expression". With
the 53-bit control word that is exact, not just "at least as wide": double reproduces the
Original's intermediates bit for bit. The D-28 items above are not covered by D-32.

### 8.5 Native changes for D-28 (applied; section 12)

1. `find_fun_projectile_edge_contact`: take the nominal step vector. Pass
   `P = (-(float)(step_f * dir.x), -(float)(step_f * dir.y))` with `step_f = float(speed / 120.0)`,
   and test the segment from `cur`. Update the corner and layer tests that call the function.
2. Use `double` for every intermediate (products, `V1`, `t`, `rev`, the gate difference and the
   reflection), with the stores exactly as listed in section 8.2 (`e`, `P`, `inv`, `rev`,
   `step`, positions and directions as `float`).
3. Expiry (corrected 2026-12-08 from the disassembly): `pos.x = float(cur.x - (double(rev_f) * double(step_f)) * dir.x)`;
   `pos.y = float(cur.y - (double(rev_f) * dir.y) * double(step_f))`, and `pos.z` the same with `dir.z`.
4. Advance and reflection: `long double` to `double`. Keep the float stores at the same points.
5. Gate: `double(p.z) - double(g) < 0.05` (the constant is already double in the native).

None of these is observable in the captures on file. They are the faithful arithmetic for the
53-bit control word. Section 12 records the verification.

## 9. Limits

- Static decode of the pinned binary. The runtime control word, the pool allocation state at
  race start and the candidate-face tie rule were not observed.
- The first-pass D-27 difference is not reproduced by any capture; it is derived from the
  decoded gate and the observed stored values.
- The stored-ground store rule (section 3) and the native's per-tick update agree on every
  captured tick (all captured ticks have `h < z`). The `h >= z` branch is decoded but not
  exercised.
- Native tests (added 2026-12-08, section 12) pin the native arithmetic and the slot memory on
  synthetic inputs. They do not show the Original's memory or FPU state; the Original-side facts
  stay static.

## 10. Reproduction

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x411390 --stop-address=0x41178d original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x412190 --stop-address=0x41241f original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4125c0 --stop-address=0x41264e original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x412ad0 --stop-address=0x412e4a original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4533ad --stop-address=0x4533bf original/asphalt-duell/AsphaltDuell.exe
python3 -I analysis/raw/qa-harness/mcr13-t-w43-plasma-desc/qa-io/fun_d27_edge.bin  # use a row parser (9 u32 per 36-byte row)
```

## 11. Related

- [MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md): earlier D-27 and D-28 statement,
  edge gate operand (section 1), D-32 (section 1.2 and 4.1).
- [DEVIATIONS.md](../../docs/DEVIATIONS.md): D-27 and D-28 rows.
- [FUNCTION_MAP.md](../../docs/FUNCTION_MAP.md): `FUN_00411390`, `FUN_004125c0`, `FUN_00412190`,
  `FUN_00412ad0` rows.

## 12. Applied changes and verification (2026-12-08)

Order: D-28 first, then D-27, each verified before the next. No change was reverted: both kept
changes leave every compared capture unchanged.

### 12.1 Changes

| Change | Files | Decoded basis |
| --- | --- | --- |
| D-28: double intermediates, float stores; advance step in double; edge segment `P = -float(step*dir)` from the stored float step; expiry `cur - ...` with the decoded product order; gate `z - S < 0.05` in double; reflection with the normal's x and the reflected direction stored as float | `include/mcr/simulation/fun_projectile.hpp` (`fun_projectile_step`, `advance_fun_projectile`, `fun_projectile_edge_segment`, `fun_projectile_height_gate_open`, `fun_projectile_reflect_direction`, `fun_projectile_expiry_position`, `find_fun_projectile_edge_contact`), `include/mcr/simulation/fun_front_projectile_world.hpp` (`update`) | sections 8.1 to 8.2; disassembly of `0x412b00..0x412d9b` and `0x412de0..0x412e35` rechecked for this change |
| D-27: stored-ground slot memory (`std::array<float, 500>`, zero at construction, not cleared by `reset`); spawn seeds the new shot from the memory at its index (fire and cluster); the ground routine's result is written at its call; a compaction move copies the moved record's stored ground into the vacated index (the last index keeps its value) | `include/mcr/simulation/fun_front_projectile_world.hpp` (`slot_memory_ground_`, `spawn_cluster`, `update`) | sections 1, 2, 4 and 6 |

Correction of the note's own statements (found while applying): the expiry multiplies `rev*dir`
before `step` for y and z (section 8.2); the stored value after the ground routine equals the
native `height` in all branches (section 3). The earlier 'differs when two or more faces pass'
claim was wrong.

### 12.2 Verification

Comparison set (the same runs before and after): `fun_proj_compare.py` over the 22 prepared-pose
captures `mcr13-w42-*`, `mcr13-w43-*` and `mcr13-t-w41/w43-*` (the `mcr13-t-armor-missile-a` and
`mcr13-t-mg-sustained-b` captures have no `fire_tick` and are replayed with the pair compare);
`fun_pair_compare.py` over 19 pair captures: the 16 with a recorded pair summary and three rear-item
captures run without one (`mcr13-mine-m4-rear-a`, `mcr13-mine-m4-rear-b`, `mcr13-oil-m4-rear-a`).
The pair arguments come from each run's recorded `native_command`. `mcr13-ram-buy-m4-a`,
`mcr13-ram-control-m4-a` and `mcr13-cluster-m6-frag-a` need `--collision` (car-to-car step; see
`MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md`); without it they mismatch, so the flag is passed for
those three only. The stored pair summaries for `mcr13-disruptor-m3-a`, `mcr13-homing-m4-a` and
`mcr13-swarmer-m4-b` were stale against the current replay, so the baseline is a fresh replay of
the pre-change tree, not the stored files.

Verification (`/tmp/mcr13w/scripts/verify.sh`, outputs in `/tmp/mcr13w/final`; the replay tools
are rebuilt from the final `build/dev` libraries): every projectile and pair summary is identical
to the baseline (`identical_to_base=True`, 0 mismatches), and the script reports `BAD: none`.
Max absolute error per capture, before and after (identical, so before = after):

| Set | Capture | Max error before | Max error after | Mismatch markers | Identical |
| --- | --- | --- | --- | --- | --- |
| projectile | `mcr13-t-w41-plasma-bounce-a` | 4.99e-09 | 4.99e-09 | None | yes |
| projectile | `mcr13-t-w43-missile-bound` | 4.35e-08 | 4.35e-08 | None | yes |
| projectile | `mcr13-t-w43-plasma-desc` | 6.01e-08 | 6.01e-08 | None | yes |
| projectile | `mcr13-t-w43-quantum-bank` | 1.05e-07 | 1.05e-07 | None | yes |
| projectile | `mcr13-w42-clustermine` | 5.00e-09 | 5.00e-09 | None | yes |
| projectile | `mcr13-w42-disruptor` | 8.76e-08 | 8.76e-08 | None | yes |
| projectile | `mcr13-w42-emp` | 8.95e-08 | 8.95e-08 | None | yes |
| projectile | `mcr13-w42-homing-probe` | 7.45e-08 | 7.45e-08 | None | yes |
| projectile | `mcr13-w42-homing-target` | 6.71e-08 | 6.71e-08 | None | yes |
| projectile | `mcr13-w42-homing2` | 7.45e-08 | 7.45e-08 | None | yes |
| projectile | `mcr13-w42-laser` | 8.19e-08 | 8.19e-08 | None | yes |
| projectile | `mcr13-w42-mg` | 4.94e-08 | 4.94e-08 | None | yes |
| projectile | `mcr13-w42-missile` | 8.95e-08 | 8.95e-08 | None | yes |
| projectile | `mcr13-w42-plasma-face` | 4.84e-08 | 4.84e-08 | None | yes |
| projectile | `mcr13-w42-plasma-try2` | 4.84e-08 | 4.84e-08 | None | yes |
| projectile | `mcr13-w42-plasma` | 4.84e-08 | 4.84e-08 | None | yes |
| projectile | `mcr13-w42-quantum-face` | 1.34e-07 | 1.34e-07 | None | yes |
| projectile | `mcr13-w42-quantum` | 1.34e-07 | 1.34e-07 | None | yes |
| projectile | `mcr13-w42-swarmer-face` | 4.81e-07 | 4.81e-07 | None | yes |
| projectile | `mcr13-w42-swarmer` | 4.81e-07 | 4.81e-07 | None | yes |
| projectile | `mcr13-w43-plasma` | 4.87e-09 | 4.87e-09 | None | yes |
| projectile | `mcr13-w43-quantum` | 1.20e-07 | 1.20e-07 | None | yes |
| pair | `mcr13-cluster-m6-frag-a` | 9.97e-09 | 9.97e-09 | 0 | yes |
| pair | `mcr13-cluster-m6-frag-b` | 1.13e-08 | 1.13e-08 | 0 | yes |
| pair | `mcr13-cluster-m6-rear-a` | 7.74e-09 | 7.74e-09 | 0 | yes |
| pair | `mcr13-disruptor-m3-a` | 4.93e-09 | 4.93e-09 | 0 | yes |
| pair | `mcr13-emp-m4-a` | 4.89e-09 | 4.89e-09 | 0 | yes |
| pair | `mcr13-emp-mine-m4-rear-a` | 6.84e-09 | 6.84e-09 | 0 | yes |
| pair | `mcr13-glue-m4-rear-b` | 1.20e-09 | 1.20e-09 | 0 | yes |
| pair | `mcr13-homing-m4-a` | 4.69e-09 | 4.69e-09 | 0 | yes |
| pair | `mcr13-homing-m4-mov-a` | 4.99e-09 | 4.99e-09 | 0 | yes |
| pair | `mcr13-homing-p1mov-a` | 3.02e-08 | 3.02e-08 | 0 | yes |
| pair | `mcr13-mine-m4-rear-a` | 1.20e-09 | 1.20e-09 | 0 | yes |
| pair | `mcr13-mine-m4-rear-b` | 1.20e-09 | 1.20e-09 | 0 | yes |
| pair | `mcr13-oil-m4-rear-a` | 1.20e-09 | 1.20e-09 | 0 | yes |
| pair | `mcr13-ram-buy-m4-a` | 2.98e-08 | 2.98e-08 | 0 | yes |
| pair | `mcr13-ram-control-m4-a` | 2.98e-08 | 2.98e-08 | 0 | yes |
| pair | `mcr13-swarmer-m4-b` | 3.35e-07 | 3.35e-07 | 0 | yes |
| pair | `mcr13-swarmer-m4-c` | 3.35e-07 | 3.35e-07 | 0 | yes |
| pair | `mcr13-t-armor-missile-a` | 4.74e-09 | 4.74e-09 | 0 | yes |
| pair | `mcr13-t-mg-sustained-b` | 4.76e-09 | 4.76e-09 | 0 | yes |

Tests on the final tree: dev preset build passes; ctest `dev` runs 105 tests: 103 pass,
`native-race-projection-local-capture` is skipped (as before), and `inventory-audit-check` fails
only because the generated `reconciliation.json` and `coverage.json` were stale after the
FUNCTION_MAP edit (regenerated with `mcr_preservation_audit.py`; see the final check below).
ctest `core`: 98 tests, the same audit-check failure, `msd-local-asset` disabled by the preset
(it runs and passes under dev), `native-race-projection-local-capture` skipped. The asset tests
`fun-terrain-edge-local-asset`, `fun-objective-candidates-local-asset` and
`fun-projectile-original-trace-local-asset` pass in both presets against the canonical DAT
(`extracted/asphalt-duell/datfile.dat`, SHA-256 beginning `0ee5d9ef`).

Regression pins added to `tests/fun/fun_projectile_owner_test.cpp` (asset-free, ctest
`fun-projectile-owner`):

- D-28 advance: position `0x1.b92ep-5`, direction `-0x1.636ep-1`, speed `0x1.0069p+3`; the stored
  double-step result is `0x1.eb94p-8` (the long double form stores `0x1.eb93fep-8`).
- D-28 gate: z `0x1.d999acp-5`, ground `0x1.00004ap-7`: the float difference rounds to 0.05 and
  is therefore closed in float, but the exact difference is below 0.05 and the gate is open.
- D-28 reflection: edge `(-0x1.d7569cp-2, -0x1.1d7182p-1)`, direction `(0x1.22cdcp-3, -0x1.79199ep-1)`;
  y stores `-0x1.eccd24p-27` (the long double form stores `-0x1.eccd22p-27`).
- D-28 edge contact on a synthetic triangle: the stepped segment gives reverse fraction
  `0x1.3e1882p-1` and expiry `(0x1.b2e24ap-2, 0x1.b2e24ap-2)`; the segment from `prev - cur` gives
  `0x1.3e1894p-1`.
- D-27 fresh slot: a plasma shot from a car with ground 0.5, one step short of a boundary: the
  seed is 0, the gate is closed, the shot is not reflected.
- D-27 reused slot: eight cluster fragments on a 0.5 floor store 0.5 and expire; the next shot in
  slot 0 seeds 0.5 from that memory and is reflected, although the car's ground is 0.

Each D-27 pin was checked against the old seed (`static_cast<float>(car.ground_z)` restored in a
scratch copy): both fail. The D-28 pin values are the expected values in the test file. The old
forms are not compiled into the test, because the helpers are new, so the D-28 pins show the
decoded result rather than a failing old build.

Two expected-value edits were made during the work, each recorded here: the two-position overload
used `previous - current` as the direction and failed two existing tests (fixed to
`current - previous`); and the D-27 reused-slot pin initially used a counter-clockwise floor,
which the clockwise-only point test rejects (fixed with clockwise faces).

### 12.3 Limits that remain

- Expiry product order (y and z): faithful to the decode, but the rounding difference is far below
  float resolution, so no input was found that shows it; not pinned separately.
- Compaction copy of the stored ground: no test separates the copy from keeping the old memory
  value at the vacated index, so this step is decoded but not pinned.
- Pool memory at process start is assumed zero (not decoded); the native memory lives in the
  `FunFrontProjectileWorld` object, so a new world (a new race in the native app) starts from zero,
  whereas the original keeps the memory for the process. This is not exercised by any capture.
- The `h >= z` store branch is decoded; the native matches it by construction, and no capture
  exercises an overlapping face.
- The 53-bit control word is static (`_controlfp` at `0x4533ad`); the runtime value is unverified.
