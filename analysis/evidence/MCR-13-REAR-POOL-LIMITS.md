---
title: "MCR-13 rear-object pool: allocation, eviction and lifetime (static)"
summary: "Recovered semantics of the 600-slot world-object pool (FUN_0040f630 allocate, FUN_0040f900 per-tick update): index-order free-slot and eviction scans (bucket lists are membership only, so D-26 is resolved), the kind rules, refusal, expiry, and the integration into FunRearMineWorld with its tests. One unproven fuse-path edge remains."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rear-items
  - object-pool
  - mcr-13
---

# MCR-13 rear-object pool: allocation, eviction and lifetime

Source: static x86 reading (`objdump -d -M intel`) of the pinned
`original/asphalt-duell/AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. REA could
not analyse the binary (see MCR-13-EQUIPMENT-CAPACITY.md, section header).
Status vocabulary follows that note.

Scope: the pool and its integration into `FunRearMineWorld` (section 7). Section 8
resolves allocation order; section 10 records the later contact-order traces and remaining window divergence.

## 1. Layout (observed)

- Pool base: `this+0x3b70c` (the object manager passed to `FUN_0040f630` and
  `FUN_0040f900`). Object records are at `base+0x348+0x20k`, `k = 0..599`.
  Capacity **600 = 0x258**. The loop bound is `cmp ebx,0x258`
  (`0x40f654`, `0x40f65a`).
- Record fields (observed offsets from the record base):
  - `+0x0` position x, `+0x4` y, `+0x8` z (copied from the argument position with three dwords at `0x40f874..0x40f887`);
  - `+0xc` word: definition kind (`mov [edi+0x354],cx`, the def argument);
  - `+0x10` dword: lifetime timer. Negative means free (`cmp [eax],0; jl`, `0x40f64b`);
  - `+0x14` byte and `+0x17`, `+0x18` bytes: per-object counters used by the definition table;
  - `+0x1c` dword: next pointer in a spatial bucket list.
- Bucket lists: `this+0x57d8 + 4*bucket`. The bucket is
  `int((x + K) * c / (2K))`, with `K = [this+0x57b8]` and `c` a float constant at
  `0x45c5b8` (`0x40f8a1..0x40f8b5`; the same expression in the scan at
  `0x40f6f9..0x40f711`). `FUN_0040f900` clamps the bucket index to `0x3f`
  (`0x40f97f..0x40f984`), so there are 64 buckets (`c` inferred as 64).
- Per-definition table: 28-byte records at `this+0x1cc+28*def`, with flag byte
  `+0x0`, count `+0x1c4`, multiplier `+0x1c8`, byte `+0x1d0`, float `+0x1d8`
  and flags `+0x1d4` (`0x40f80b..0x40f83b`, `0x40fa82..0x40fae0`).

## 2. Allocation, `FUN_0040f630(def, ...)` (observed)

Returns `al = 1` when an object is created and `al = 0` otherwise. The original
static inference from the caller (`test al,al; je` at `0x420112`) is confirmed
for the prepared full-pool success and refusal cases in section 13.

1. **Free slot first.** Scan `k = 0..599` for the first slot with `+0x10 < 0`
   (`0x40f645..0x40f65a`). If found, use it.
2. **Pass 1 (full pool).** Scan `m = 0..599` over the objects. An object is a
   candidate when its kind word is **1 or 2** (`cmp ax,1`, `cmp ax,2`,
   `0x40f670..0x40f67e`). The candidate is evicted when it is found in the
   bucket list at its own bucket (`0x40f6ab..0x40f6cb`). The eviction sets
   `+0x10 = -1` and reuses slot `m`. Free objects are not in any list, so they are
   never candidates.
3. **Pass 2.** If pass 1 found nothing, scan again. The candidate is any linked
   object whose kind is **not 11 (0xb)** (`cmp word [edi+0xc],0xb; je`,
   `0x40f6f2..0x40f6f7`). The same bucket test and eviction apply.
4. **Refusal.** If neither pass evicts, the routine returns `al = 0` and creates
   nothing (`0x40f75b..0x40f769`).

Eviction order is therefore: free slot, then the first kind 1/2 object (oil and
glue by the FUNCTION_MAP kind map), then the first non-11 object (any rear item
or EMP-mine or cluster in index order, but never the type-11 flag).

Additional allocation effects (observed):

- Timer: if the definition float at `+4` is `<= 0`, the timer is `0x40000000`
  (`0x40f7ca`). Otherwise it is `int(K' * def.float + 1)` with
  `K' = [this+0x57b0]` (`0x40f7d6..0x40f7ea`). The value is not an RNG draw. The
  semantic of `K'` is not identified.
- Byte `+0x35f`: cleared when the definition flag byte is set. In that case,
  if the definition count `+0x1c4` equals 1, bit 0 of `+0xe` is set and a second
  byte is written from `+0x1d0` (`0x40f80b..0x40f837`). If the flag is clear, the
  byte is drawn through `FUN_0044fcb0` (`0x40f839..0x40f85a`).
- Running float `[this+0x350]` += definition `+0x1d8` (`0x40f889..0x40f899`).
- High-water mark `[this+0x57c0]` is raised to the slot index used
  (`0x40f770..0x40f778`).

## 3. Per-tick update, `FUN_0040f900` (observed)

Called from `0x4204ec` (the caller's loop was not traced, so the call rate is unverified).

- For each participant (`[this+0x57b4]` count, stride `0xbb8`), it computes a
  window of buckets from the vehicle position (`FUN_004083f0`), collects the
  linked objects with `+0x10 >= 0` into `this+0x4e48`, then runs the contact
  test `FUN_0040cf60` on each.
- A successful contact calls `FUN_0040fcd0` (the interaction dispatcher; see
  FUNCTION_MAP). The object's flag byte `+0x16` is read and set in this pass
  (`0x40fa07..0x40fa21`); its meaning is not identified.
- Lifetime pass over the 64 buckets (`0x40fa56..0x40faf1`): decrement `+0x10`.
  If the result is negative, kind 4 calls `FUN_004101c0` (cluster fragments)
  before the object is unlinked. Otherwise, with bit 0 of `+0xe` set, the
  fuse counter `+0x18` decrements. At zero it reloads from the definition, and
  `+0x17` is compared with `[def+0x1c8]`. The definition flags `+0x1d4`
  decide between expiry (`+0x10 = -1`), resetting `+0x17`, or decrementing it.

## 4. Kind map

| Kind | Object | Source |
| --- | --- | --- |
| 0 | standard mine | FUNCTION_MAP `FUN_0040f630` row; `FUN_0040f060` table entry 0 |
| 1 | oil | same |
| 2 | glue | same |
| 3 | EMP mine | same |
| 4 | cluster mine (expiry spawns fragments) | same; `FUN_004101c0` |
| 11 (0xb) | type-11 flag | same |

Kinds 9 and 10 (repair and ammunition pickups) are handled by the same
contact dispatcher `FUN_0040fcd0`. The round-77 capture and round-207 allocator probe establish that they occupy this same 600-slot pool. Native retains separate vectors but now shares slots with rear items (section 19).

Callers (observed, `0x42010d..0x42017d`): one unconditional call with def 6,
then calls with def 7, 8 and 12 that are conditional on the kind word of the
source object (`cmp word [esi-2], 1`, `2`, `5`). These secondary defs are not
mapped to a named object here. Their meaning is **unverified**.

## 5. Limits

- Capacity: 600 records (`cmp ebx,0x258`, `0x40f65a`, `0x40f6c1`). Creation
  takes a free slot first. A full pool evicts (section 2) and refuses only when
  every record is kind 11.
- Kind-specific rules: pass 1 evicts oil and glue before anything else. The
  kind 11 flag is never evicted by pass 2.
- Eviction is silent: it unlinks and reuses the slot, and does not run the kind
  4 expiry hook (`0x4101c0` is reached only from the lifetime pass, `0x40fa75`).
  An evicted cluster therefore creates no fragments.
- Mine counts: each vehicle's remaining rear charges (`rear_remaining`, the
  refill slot) bound deployment. The decrement at deploy time was not traced
  and is not part of this pool. The native model consumes the charge before the
  allocation attempt, as before this change.
- High-water mark `[this+0x57c0]` is raised to the slot used (`0x40f770`). Not
  modelled; it is not read by the native race.

## 6. Native helper and tests

`include/mcr/simulation/fun_rear_pool.hpp` implements `FunRearObjectPool`:

- `allocate(Placement)`: first free slot in index order, then pass 1 (kinds 1 and 2),
  then pass 2 (any kind except 11), else `nullopt`. The result names the evicted slot.
- `release(slot)`: frees a slot whose object was consumed or expired (the native
  equivalent of unlink plus timer `-1`).
- `tick(on_expire)`: decrements active timers. A negative result calls the
  expiry hook, which receives the slot and kind, then frees the slot.
- `clear()`.
- Timer convention: a timer of `n` survives `n` ticks and expires on tick `n+1`
  (native `dec; jns`).

Tests: `fun-rear-pool` (`tests/fun/fun_rear_pool_test.cpp`, six checks on the pool
alone) and `fun-rear-contact` (`tests/fun/fun_rear_contact_test.cpp`), which now
covers the pool through the real world: 600 deploys fill slots 0..599 in order;
the 601st evicts slot 0; a pass 1 sequence evicts glue (slot 9) then oil (slot
407) before any kind 0; a cluster evicted by pass 2 creates no fragments; a
consumed object frees slot 0 for reuse and the next full-pool deploy evicts it
again; natural cluster expiry (tick 109) frees its slot; and the
`object_slot_available=false` override consumes the charge without an object.

Run history (earlier session): the first build of `fun-rear-pool` failed 4 checks,
because the test assumed a timer of 1 expires after one tick. The native
convention (negative after decrement) is kept and the test uses timer 0. This is a
regression of the recovered rule, not a test-first demonstration. The 2026-12-07
integration session ran the dev and core suites (display tests excluded).

Refusal is not reachable through `FunRearMineWorld::deploy` with native rear
kinds 0..4. The pool test covers refusal with kind 11 objects, and
`pool_refused` is reported if that state ever occurs.

## 7. Integration (done)

`FunRearMineWorld` retains a creation-ordered `mines_` list and a `FunRearObjectPool`
for slot occupancy. Each `Mine` records its `slot`. Since rounds 54–57 it sorts
contact and lifetime processing by bucket and chain order (section 10).

- `deploy`: `allocate`; an evicted object is removed from `mines_` (`erase_slot`),
  and `Update::object_evicted` is set. `Update::pool_refused` covers a refusal.
- Consumption (`dispatch` returns true) and natural expiry release the slot
  (`erase_mine`). `reset` clears the pool.
- The original pool integration changed full-pool behavior and the old 601st-deploy
  refusal expectation (section 6). The later bucket ordering change also affects
  not-full pools when multiple objects are processed in one update (section 10).

## 8. D-26: bucket order versus index order (resolved)

Static reading of `objdump -d -M intel` on the pinned image (SHA-256 above).

- Free-slot scan, `0x40f645..0x40f65a`: index order over records, `+0x10 < 0`.
- Pass 1, `0x40f668..0x40f6e8`: an index-order loop over the 600 records
  (`edi += 0x20`, `ebp` 0..0x257). A record of kind 1 or 2 (`cmp ax,1`, `cmp ax,2`)
  is a candidate. Its bucket is computed from its own x, `(x+K)*c/(2K)`, through
  `call 0x451f30`, and the code walks that bucket's chain at `this+0x57d8+4*b`
  to test whether the record is linked. The first linked candidate in index order
  is evicted (`0x40f6cb..0x40f6dd`: unlink, `+0x10 = -1`, slot reused).
- Pass 2, `0x40f6ea..0x40f740`: the same index-order loop. The candidate is any
  record whose kind is not 11 (`cmp word [edi+0xc],0xb`), with the same
  membership test.
- Creation, `0x40f8b7..0x40f8c9`: the record is linked at the head of the chain of
  bucket `b(x)`. `+0x1c` holds the next pointer.
- Expiry, `0x40fa62..0x40fa7d`: a negative timer unlinks the record.

Conclusion (inferred from the code, not run): the bucket chains never choose the
slot. They answer only "is this record linked?", and a linked record is one
with `+0x10 >= 0`. So index order is exact, and the port uses index order
without buckets. D-26 is resolved for allocation and eviction; the native
deviation that remains is the bucket index itself (contact order, section 9).

Potential exception (not reachable with the captured definitions in section 14): the fuse path at `0x40fa82..0x40fae0`. When the
fuse counter `+0x18` reloads and the definition flag `+0x1d4` says expire, the
code sets the timer to `-1` (`0x40facc`) and walks on without unlinking. The
record stays in its chain until its next lifetime visit (`0x40fa7d`). If a
slot is reallocated in that window, the record could be linked into a second
chain. The path needs the fuse marker (`+0xe` bit 0, set at `0x40f81b`) and a
definition whose count `+0x1c4` equals 1. The definition-table builder
(around `0x40f2c0..0x40f460`) is only partly mapped. Section 14 captures the
initialized fields for one world-41 configuration; other configurations remain unverified.

## 9. Unproven

1. The success and refusal return values are observed for the prepared full-pool cases in section 13; other calling configurations remain unverified.
2. Meaning of `[this+0x57b0]` and the random byte draw order.
3. The definition-table fields `+0x1c8`, `+0x1d4` and `+0x1d0` per kind, and
   whether the fuse path of section 8 is reachable under definitions other than the captured world-41 configuration (section 14).
4. Callers that pass def 6, 7, 8 and 12. They are not native rear kinds, so
   the native pool omits them. Pickups (defs 9 and 10) are a separate list
   natively; their presence in this pool was not traced.
5. A producer of kind 11 (the protected flag). None was found, so the native
   refusal path is unreachable through the world.
6. Bucket-window filtering and latch behavior remain open; section 10 compares
   same- and adjacent-bucket dispatch order and records the observed divergence.
7. The contact test `FUN_0040cf60` and its vertical bounds, which are documented in
   FUNCTION_MAP but not re-derived here.
8. The timer and fuse semantics for the expiry hook, which are not modelled
   beyond the kind 4 cluster.

## 10. Rear bucket traversal and owner-separation window (rounds 54–57)

Pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; canonical DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The isolated headless runs below verified hooks and race entry, exited successfully and restored the profile. They prepare two mine charges, script two drops, and teleport the owner away and back; these are prepared-state observations. The optional `FUN_REAR_ORDER_TRACE` call-site wrapper records the original `FUN_0040fcd0` (RVA `0xfcd0`) dispatch arguments and then calls it unchanged.

**Static:** `FUN_0040f900` (RVA `0xf900`) advances bucket pointers from lower to higher (`0x40f993..0x40f9c2`), walks each linked chain from its head (`0x40f99d..0x40f9bc`), then dispatches the resulting list (`0x40f9d0..0x40fa25`). Creation inserts at the bucket head (`0x40f8b7..0x40f8c9`); the lifetime walk uses the same bucket and chain order (`0x40fa48..0x40faf1`). The scale is `trunc((x + K) * 64 / (2*K))` (`0x40f8a1..0x40f8b5`, constant 64 at `0x45c5b8`, truncation helper `0x451f30`). `0x422127..0x422157` passes coordinator `+0x840c` as K to `FUN_0040f060`, which stores it at manager `+0x57b8` (`0x40f325..0x40f32c`). The course object starts at coordinator `+0x44c0` and its half-extent is `+0x3f4c`, equal to `+0x840c` ([course evidence](MCR-07-COURSE-WORLD.md#static-loader-and-consumers)). The original clamps the *query* window; out-of-range insertion behavior remains unverified.

**Observed, same bucket:** `mcr13-r54-rear-order-a` places slots 25 and 26 at identical coordinates, separates the owner at tick 525, and returns it at tick 540. Both dispatch at 540, slot **26 then 25**; health drops 60 to 0. **Observed, adjacent buckets:** `mcr13-r57-rear-bucket-order-a` prepares P0 at X -0.01 and shifts X by +0.02 at tick 511 before the second drop; after a +0.14 separation at 525 and return to the first mine at 540, the original dispatches slot **25 at -0.01 then 26 at +0.01**, despite their creation order. Both separation latches are set at 525, both mines are consumed at 540, and health falls 60 to 0. The instrumented manager records K = 15 and broadphase expansion `0.14000000059604645`; the first and second X values therefore fall in buckets 31 and 32. The paired regression `fun-rear-contact` reproduces these two original orders using native slots 0/1 and the same prepared positions and health; it also checks simultaneous cluster expiry ordering against the static lifetime walk. These are bounded ordering comparisons, not complete gameplay replays.

**Previously observed divergence (fixed for the captured case in section 11):** in `mcr13-r55-rear-bucket-order-a`, the same adjacent mines use a +0.20 owner separation at 525. Slot 25's latch remains 0 through tick 540 while slot 26's latch becomes 1; only slot 26 dispatches at 540. The original gathers only the bucket window derived from the transformed wheel anchors (`FUN_004083f0`, RVA `0x83f0`); the latch difference is consistent with slot 25 being outside that window, but the candidate list and anchor bounds were not captured. The earlier native all-object pass armed both. Section 11 adds the candidate window and compares this case; the fuse-path exception remains open (section 8). Fixture positions outside the world are clamped in native sorting; original out-of-range insertion is unverified.

Reproduction (the second run adds the indicated flags; use distinct names):

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r54-rear-order-a \
  --buy none --model 0 --world 41 --p0-key 500:506:0x80 --p0-key 512:518:0x80 \
  --rear-trace --shim FUN_PREPARE_REAR=1 --shim FUN_PREPARE_REAR_CONTACT=1 \
  --shim FUN_REAR_ORDER_TRACE=1 --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
# For r57, also use --pose-um=-10000,2400000,0,0,1000000,0 --pose-tick 499,
# --shim FUN_REAR_ORDER_SHIFT=1 and --shim FUN_REAR_ORDER_NEAR_SEPARATE=1.
python3 analysis/qa_harness/fun_rear_order_trace.py analysis/raw/qa-harness/mcr13-r54-rear-order-a/qa-io
python3 analysis/qa_harness/fun_rear_order_trace.py analysis/raw/qa-harness/mcr13-r57-rear-bucket-order-a/qa-io
```

Ignored trace SHA-256: r54 `fun_rear_dispatch.bin` `63b99c4f59f38c2df27e54774e514a26be2eed9d93a1a010d739dffefcd7b932`; r55 `fun_rear_objects.bin` `5f57705ea591adc8b3fd6807f50f8288c6f52340bad89db6328907fc6d4d8df6`; r57 `fun_rear_dispatch.bin` `f5a3b10b770c0c237ad236d2527ed6a185258798d4c5b5058d7c89cd3887d0bb`, `fun_rear_order_meta.bin` `2eb78ad210cf8ac8324d3d9829ebed43f27651a4da6483093929acd20e13fec5`.

Validation note: the isolated 33-selection frontend smoke passed, and the single-track `--mode capture --track-count 1 --mine-fixture` passed. An additional `--mode deathmatch --track-count 3 --mine-fixture` initially passed worlds 41 and 42 but failed world 43. Native diagnostic telemetry showed that the fixture moved the car +0.2 X at tick 425; at tick 426 it was off the mesh, below the heightfield, and destroyed by the existing off-mesh physics path before the planned mine return. Changing the QA-only separation to -0.2 X allowed the three-track fixture to pass, including world 43. This verifies the prepared native fixture, not original-game parity on world 43. Other tracks and separation positions remain unverified.

## 11. Rear candidate window and owner latch (round 58)

The isolated `mcr13-r58-rear-bounds-a` capture repeats the prepared r55 two-mine setup using the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The optional fail-closed `FUN_REAR_ORDER_TRACE` wrapper now also records the result of the original `FUN_004083f0` (RVA `0x83f0`) at call site `0x40f92c`; it calls the original first and changes no game state. Hooks and race entry were verified, the runner exited 0, and the profile was restored. The owner pose, two charges, +0.02 X shift and +0.20 separation/return were prepared; this is not natural gameplay.

**Observed:** manager half-extent is 15 and maximum expansion is `0.14000000059604645`. At ticks 525–539 P0's original anchor X bounds are `[0.1414926946, 0.2369919568]`. `FUN_0040f900` (`0x40f931..0x40f984`) converts those expanded bounds to bucket window `[32, 32]`, excluding slot 25 at X -0.01 (bucket 31) and including slot 26 at X +0.01 (bucket 32). On return at 540, bounds `[-0.0585072935, 0.0369919613]` give window `[31, 32]`; only slot 26 dispatches because slot 25's separation latch remains zero. P0 health falls 60 to 30. This directly confirms the window explanation inferred in section 10 for this prepared case.

**Native change:** the rear pass now uses the latest published four wheel-anchor positions, the original 0.14f expansion and the course half-extent to restrict candidate buckets before contact and latch updates. The physics step marks its wheel anchors valid; explicitly repositioned QA participants without published anchors use reconstructed model anchors, or the existing approximate wheel fallback if model data is absent. That fallback and original out-of-world insertion remain unverified. The QA-only owner teleport invalidates stale anchors so they are reconstructed at the prepared pose.

**Differential:** `fun_pair_compare.py` drives both cars through the original setup, including two rear charges, the tick-511 X shift and the 525/540 owner moves. It matches health and rear-object sets on all 102 recorded ticks per participant; P0 XY differs by at most `2.41e-12`, planar velocity by `2.12e-11`, and rear positions by `4.64e-9` at tolerance `2e-5`. The `fun-rear-contact` regression embeds the captured 525 and 540 bounds, verifies that only slot 1 is armed during separation, and checks the single hit and 60-to-30 health on return. Existing r54/r57 order regressions remain. A re-run of the earlier purchased model-4 owner-return capture `mcr13-r32-own-mine-a` also matches health and XY over 142 rows per participant and rear-object positions within `4.03e-9`. This resolves the recorded r55 latch mismatch; natural traffic, other model/upgrade configurations, boundary arithmetic and the no-model anchor fallback remain open.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r58-rear-bounds-a \
  --buy none --model 0 --world 41 --pose-um=-10000,2400000,0,0,1000000,0 --pose-tick 499 \
  --p0-key 500:506:0x80 --p0-key 512:518:0x80 --rear-trace \
  --shim FUN_PREPARE_REAR=1 --shim FUN_PREPARE_REAR_CONTACT=1 \
  --shim FUN_REAR_ORDER_TRACE=1 --shim FUN_REAR_ORDER_SHIFT=1 --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 analysis/qa_harness/fun_rear_order_trace.py analysis/raw/qa-harness/mcr13-r58-rear-bounds-a/qa-io
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r58-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_REAR_CHARGES=2 FUN_PAIR_REAR_OWNER_RETURN=1 FUN_PAIR_REAR_ORDER_SHIFT=1 \
  python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r58-rear-bounds-a \
  --native-bin /tmp/mcr-r58-pair --model0 0 --model1 0 --weapon -1 --rounds 0 \
  --rear-id 0 --fire-tick 504 --hold-until 518 --end-tick 600 --pose-at
```

Ignored trace SHA-256: `fun_rear_bounds.bin` `bde285192d19567166a2a6d47511d0eb6fb188e76da0dbba664f4822f67305bc`; `fun_rear_dispatch.bin` `a99f774228873f5aeaa4e9b7da595f0e0f24e89611e201eb9e4dc77b7f1d2921`; `pair_compare.json` `a9bf41460627da65ccedba1f39b6d8f5174a47d0c118c6d8754cf0197a823791`. Shim SHA-256 `f5aa06d2d0a1011d12bc77a942eb72cfe4bdbc7c7f7d552f6fe4515701d5e329`.

## 12. Model-dependent rear candidate window (round 62)

The isolated `mcr13-r62-rear-model4-a` capture repeats round 58's prepared two-mine pose, charges, 0.02 X shift and owner separation/return with purchased model 4 for P0 and model 0 for parked P1. The canonical executable and DAT hashes are those in section 11. The runner exited 0, verified the hooks and race entry, and restored the profile. This is prepared state, not natural traffic.

**Observed:** model 4's wider original anchor X bounds at tick 525 are `[0.1244269758, 0.2612174749]`; the same 0.14f expansion and half-extent 15 include buckets 31 and 32. Unlike the model-0 capture, both mines become eligible on separation. On return at tick 540, the original dispatches slots 25 then 26 and P0 health falls from 100 to 40. The original return bounds are `[-0.0755730197, 0.0612174943]`. These are bounds reported by `FUN_004083f0` at `0x40f92c`, not inferred vehicle dimensions.

**Comparison:** the native pair replay agrees on both participants' health and rear-object sets for all 102 recorded ticks per participant; P0 X differs by at most `8.43e-13`, X velocity by `7.52e-12`, and rear-object positions by `4.64e-9` (comparison tolerance `2e-5`). `fun-rear-contact` embeds the measured bounds and checks that both latches arm and the two contacts occur in bucket order. This comparison covers only these poses, models and unupgraded configuration; other models, upgrades, boundaries, natural movement and the no-model anchor fallback remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r62-rear-model4-a \
  --buy none --model 4 --world 41 --pose-um=-10000,2400000,0,0,1000000,0 --pose-tick 499 \
  --p0-key 500:506:0x80 --p0-key 512:518:0x80 --rear-trace \
  --shim FUN_PREPARE_REAR=1 --shim FUN_PREPARE_REAR_CONTACT=1 \
  --shim FUN_REAR_ORDER_TRACE=1 --shim FUN_REAR_ORDER_SHIFT=1 --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 analysis/qa_harness/fun_rear_order_trace.py analysis/raw/qa-harness/mcr13-r62-rear-model4-a/qa-io
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r62-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_REAR_CHARGES=2 FUN_PAIR_REAR_OWNER_RETURN=1 FUN_PAIR_REAR_ORDER_SHIFT=1 \
  python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r62-rear-model4-a \
  --native-bin /tmp/mcr-r62-pair --model0 4 --model1 0 --weapon -1 --rounds 0 \
  --rear-id 0 --fire-tick 504 --hold-until 518 --end-tick 600 --pose-at
```

Ignored trace SHA-256: `fun_rear_bounds.bin` `c89488ff351beb6f857ba8181937a44c1fff2fe1fdbb43df769845eeb1b50dc2`; `fun_rear_dispatch.bin` `f5a3b10b770c0c237ad236d2527ed6a185258798d4c5b5058d7c89cd3887d0bb`; `pair_compare.json` `0f0e70595e957efa3b98e9d0832b5c99374e610f4e228fc9a94debccbd252b40`.

## 13. Prepared full-pool allocator comparison (round 65)

The isolated `mcr13-r65-rear-full-pool-b` capture uses executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. Hooks and race entry were verified, the runner exited 0, and the profile was restored. This is a prepared allocator experiment, not a natural full race pool.

At tick 499, the opt-in shim copies the initialized original object manager to aligned private storage, clears its bucket heads and marks all 600 records free. It calls the original `FUN_0040f630` (RVA `0xf630`) with audio disabled 600 times at `(0,0,0)`, using kind 1 for slot 5, kind 2 for slot 501, and kind 0 for the others. The allocator builds the real bucket links in the clone. Three further kind-0 calls use unique X markers 1, 2 and 3; the probe finds their resulting slots by scanning the clone. For the final refusal case only, it directly changes every live record's kind word to 11 while retaining those links, then attempts another kind-0 allocation with marker X=4. The cosmetic RNG at `0x470c4c`, advanced by allocator calls, is saved and restored; the live manager is not changed. The probe copies manager configuration from the active race, so this is not evidence for arbitrary manager configurations.

**Observed:** all 600 initial calls return 1 and 600 records are active. The next calls return 1 and place their markers in slots 5, 501 and 0 respectively: the first kind-1 and kind-2 records are selected before the first ordinary record. With all kinds directly prepared as 11, the next call returns 0, no X=4 marker is present, and 600 records remain active. The separate earlier run `mcr13-r65-rear-full-pool-a` produced identical result bytes. The return paths correspond to success at `0x40f8f8` and refusal at `0x40f766`.

**Native comparison:** `fun-rear-pool` fills the native pool with the same kinds and checks slots 5, 501 and 0 plus active count; a separately constructed native all-kind-11 pool checks refusal and count. This covers the allocator-visible prepared sequence only. It does not demonstrate natural saturation, a natural 600-flag state, full-pool cluster expiry, or behavior of corrupted/unlinked bucket records.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r65-rear-full-pool-b \
  --buy none --model 0 --world 41 --shim FUN_REAR_POOL_PROBE=1 --end-tick 520 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 -c 'import struct; from pathlib import Path; p=Path("analysis/raw/qa-harness/mcr13-r65-rear-full-pool-b/qa-io/fun_rear_pool_probe.bin"); print(struct.unpack("<12I", p.read_bytes()))'
ctest --preset dev -R '^fun-rear-pool$' --output-on-failure
```

The 12 output words are magic `0x35365052`, failed fill count, active fill count, three `(return, marker slot)` pairs, refusal return, refusal marker count, and final active count. Ignored trace SHA-256 `3e7a8c1c995736797e921dc7256fe6a4ed88cea00e2718d046f6f29b0d8fe38d`; shim SHA-256 `c5f4145c6f65cb291bfe9308e07f0240ff44a1a00b27e0ad3b34a6c33aa2409d`.

## 14. Rear-object animation counters and fuse flags (round 66)

The isolated `mcr13-r66-rear-defs-a` capture uses executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The opt-in pool probe copies 13 initialized 28-byte definition records before preparing its private pool; it does not alter the live manager. Hooks and race entry were verified, the runner exited 0, and the profile was restored. This is one initialized world-41 Deathmatch configuration, not a survey of all modes or game states.

| Kind | Item | Count `+0x1c4` | Animated `+0x1cc` | Frame limit `+0x1c8` | Reload `+0x1d0` | Flags `+0x1d4` |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 0 | Mine | 1 | 1 | 10 | 8 | 2 |
| 1 | Oil | 1 | 0 | 10 | 120 | 2 |
| 2 | Glue | 1 | 0 | 10 | 120 | 2 |
| 3 | EMP mine | 1 | 1 | 10 | 8 | 2 |
| 4 | Cluster mine | 1 | 1 | 1 | 8 | 2 |

**Observed and static:** the stored purchased mine and EMP-mine traces set the object `+0xe` bit 0 and show `+0x17` progress 0 through 9, wrapping to 0 at tick 583, with `+0x18` reloading to 8; the mine is active afterward. In the captured initialized table, bit 0 of the definition flags is clear and bit 1 is set for all five kinds. Thus the `0x40facc` mark-free branch is not reachable for these definitions while the table is unchanged: `0x40fac7` tests bit 0 first, and `0x40fada` resets the frame on bit 1. This does not exclude different or modified definitions. Oil and glue have the animation marker clear in the purchased captures; their initial frame comes from the cosmetic RNG path (compared for two draws in section 15).

`FUN_0040fb10` (RVA `0xfb10`, `0x40fbcf..0x40fbd8`) copies the object's `+0x17` byte into the type-1 scene record `+0x18`; `FUN_00423c50` (`0x423efb..0x423f11`) passes that byte to `FUN_00401050`, which indexes 16-byte frame records (`0x401050..0x401065`). Native now keeps an independent eight-tick, ten-frame counter per standard and EMP mine and uses it in the viewer. `fun-rear-contact` checks the placement tick, independent timing for two objects, and the 80-tick wrap for both items. The animation-only native replay also matches all 106 recorded frame and countdown pairs for the older r58 standard mine at ticks 504–609; it omits owner contact and does not compare other state. This fixes the prior shared race-clock selection for those frames, but no original/native rendered pixel comparison is claimed; other sprite details remain open; section 15 compares two oil/glue random selections.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r66-rear-defs-a \
  --buy none --model 0 --world 41 --shim FUN_REAR_POOL_PROBE=1 --end-tick 520 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 -c 'import struct; from pathlib import Path; b=Path("analysis/raw/qa-harness/mcr13-r66-rear-defs-a/qa-io/fun_rear_pool_defs.bin").read_bytes(); print([(i,struct.unpack_from("<i",b,i*28)[0],struct.unpack_from("<i",b,i*28+4)[0],b[i*28+8],b[i*28+12],struct.unpack_from("<I",b,i*28+16)[0]) for i in range(5)])'
ctest --preset dev -R '^fun-rear-contact$' --output-on-failure
c++ -std=c++20 -O1 -Iinclude analysis/qa_harness/fun_rear_animation_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a -o /tmp/mcr-r66-frame
python3 analysis/qa_harness/fun_rear_animation_compare.py \
  analysis/raw/qa-harness/mcr13-r58-rear-bounds-a/qa-io/fun_rear_objects.bin --native-bin /tmp/mcr-r66-frame
```

Ignored SHA-256: definitions `9af8de6b47df3bddbe988d53a444de0ca66fa93901657ad686d849b2d5f5efc6`; round-58 mine object trace `c3b04958354356e89f7dfc67a2deabd70a73cebeffd9e5c3f473f8c3cb3b433f`; purchased EMP object trace `e272427f2a518d0544dd8642ee43280903bb7266b297f8e2c8363abe7e6bfed5`; shim `b2ea224c420913db735fc83db12333f18dad2829ec5097aa5481d4ba1c16cae3`.

## 15. Oil and glue frame draws (round 67)

The isolated `mcr13-r67-oil-frame-a` and `mcr13-r67-glue-frame-a` captures use executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. Both use world 41, model 0, parked P1, prepared rear ID and two charges, and controlled rear input at ticks 500–506 and 512–518. Only the item ID differs. A fail-closed call-site hook traces `FUN_0044fcb0` at `0x40f839` without changing its result. Both runners verified hooks and race entry, exited 0 and restored the profile. These are prepared equipment captures, not natural garage purchases.

**Observed:** each run calls the original cosmetic RNG at tick 504 with state `0xd2f65b55`, returning 2437 and leaving state `0x098520c4`; the slot-25 object records frame 0. At tick 516 the next call begins at that state, returns 8855, leaves `0xa2974c77`, and the slot-26 object records frame 2. Both objects retain their frames through the recorded interval. Oil and glue therefore match for these two controlled draws. Their definition's animated flag is clear (round 66), and the original allocator chooses the initial frame at `0x40f839..0x40f85a`. The signed multiply/shift there equals `floor(draw * 10 / 32767)` across all 32768 possible 15-bit draws; the maximum maps to index 10, despite the decoded banks having ten frames.

**Native change and comparison:** successful oil and glue placements consume a draw from the same cosmetic stream used for projectile impacts and store the resulting frame per object. Refused placements and animated mine placements consume no rear-frame draw. The live Fun loop supplies its process-lifetime cosmetic RNG; hosted rear deployers share the same world, and `CombatScenario::set_cosmetic_trace` supplies it to controlled scenarios. Without a supplied RNG the rear world uses its own fallback. The renderer reads the stored frame instead of the vector index. The two original traces each match native frame and post-draw RNG state at both placements using `fun_rear_random_compare.py`; `fun-rear-contact` checks these states, refusal and arithmetic endpoints, and `combat-cues` checks a native oil draw followed by a projectile draw on one shared stream. This does not prove natural interleaving with all other cosmetic callers, which remain incomplete. The native sprite compositor currently wraps index 10 modulo the bank size; the original's out-of-range rendering behavior at the maximum draw is unverified and may differ. No original/native pixel match is claimed.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r67-oil-frame-a \
  --buy none --model 0 --world 41 --p0-key 500:506:0x80 --p0-key 512:518:0x80 \
  --rear-trace --shim FUN_PREPARE_REAR=2 --shim FUN_COSMETIC_RNG_TRACE=1 --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
# Repeat with --name mcr13-r67-glue-frame-a and FUN_PREPARE_REAR=3.
c++ -std=c++20 -O1 -Iinclude analysis/qa_harness/fun_rear_random_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a -o /tmp/mcr-r67-replay
python3 analysis/qa_harness/fun_rear_random_compare.py analysis/raw/qa-harness/mcr13-r67-oil-frame-a/qa-io --kind 1 --native-bin /tmp/mcr-r67-replay
python3 analysis/qa_harness/fun_rear_random_compare.py analysis/raw/qa-harness/mcr13-r67-glue-frame-a/qa-io --kind 2 --native-bin /tmp/mcr-r67-replay
ctest --preset dev -R '^(fun-rear-contact|combat-cues)$' --output-on-failure
```

Ignored SHA-256: both RNG call traces `e306bfd3f23ea1853b204322f49838a72c232535d6b034cf0f5434888b60db20`; oil object trace `c590155205332e9a3a12ba2b5e78fbac952045cdf7b86d3ffc4814746e0b2b11`; glue object trace `4b727fcb954cbef6a6fdf8f494efa53bb2ca8dd663fdd7f699b7702e89d5c008`; shim `4a41995288f9295c928a374ac54e24e855a9e5bbbd245e33de757cac2359107b`.

## 16. Mixed Armor Up and mine ordering divergence (round 77)

**Observed:** isolated `mcr13-r77-armor-mine-order-a` used the pinned executable and DAT on world 41. P0 bought and deployed a standard mine at tick 504. The shim moved P0 away at 510, set P1 health to 20 at 519, then used the original `FUN_0040f630` allocator (RVA `0xf630`) to create an Armor Up at the mine and prepared P1's position there at 520. The allocator links the new pickup into the original bucket; neither object dispatch nor damage was replaced. At tick 520 the call-through trace records slot 26, definition 9, victim 1, then slot 25, definition 0, victim 1, both at `(4.8526458740234375, -1.2000000476837158, 0)`. The original requests Armor Up key 420, mine explosion key 409, then replacement key 423. P1 health is 20 at 519 and 30 at 520; P0 stays at 100. Hooks and race entry were verified, the runner exited 0 and its profile was restored. This is a prepared contact and original-allocated pickup, not natural traffic or a natural pickup creation sequence.

**Previously observed native divergence (bounded gameplay case fixed in round 78):** the live native loop executed the rear-object pass before `FunRefillWorld::collect`, independently of object bucket order. The earlier synthetic flat-course same-position diagnostic started P1 at health 20/60: the mine first reduced it to -10 and Armor Up then restored it to 60, while the original prepared case dispatched repair then mine and ended at 30. Round 78 below updates that diagnostic and fixes the bounded gameplay ordering; flags, shared pool capacity and cross-kind cue ordering remain open.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r77-armor-mine-order-a \
  --drivers 2 --buy defense:1 --model 4 --world 41 \
  --pose-um 4852646,-1200000,0,1570796,0,1000000 --p0-key 500:506:0x80 \
  --rear-trace --special-trace --audio-trace --shim FUN_PREPARE_ARMOR_MINE=1 \
  --shim FUN_REAR_ORDER_TRACE=1 --end-tick 620 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r77-native \
  analysis/qa_harness/fun_mixed_object_probe.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
/tmp/mcr-r77-native
```

Ignored SHA-256: dispatch trace `880f875eb9042bbfe1303767d0c37add9636c67e75dd7bfbcdbc84ef024c6809`; participant trace `8aea59455d26fa9e29c361a85aed231b177b76eafa52968851606e0edf2ccdc2`; audio requests `c4b0f7475fc7a148d97e4ebbc23b50293cbfcb05d1ab3058acc5de78b6fac32f`.

## 17. Shared pickup and rear-contact order (round 78)

The live loop now gives pickup and rear collections a shared monotonic creation clock and merges their candidate entries for each participant by ascending bucket and descending creation order. It runs the existing pickup and rear dispatch operations in that order. The `fun-rear-pair-local-asset` regression prepares the original round-77 object coordinates, creation order and victim health and now matches the observed final health 30 and both consumptions. `fun-low-health-latch` also tests the reverse creation order (mine first, final health 60) and an older pickup in a lower adjacent bucket (pickup first, final health 30). The synthetic diagnostic above now reports `health=30 mine_contacts=1 pickups=1`.

This fixes the captured gameplay outcome, not the complete original shared-object manager. Native flags still use a separate pass; at this stage pickup and rear capacity and eviction used separate collections (section 19 changes this); callbacks still emitted rear and pickup cues in separate groups; section 18 fixes the captured mixed cue ordering. The creation clock is a native approximation of bucket-head chronology rather than the original 600-slot linked pool, and original natural mixed contacts and live window playback remain unverified.

## 18. Mixed pickup and rear-contact sound order (round 206)

**Observed:** the preserved round-77 Original `audio_events.txt` records, all at tick 520, Armor Up key 420 from `0x4100f5`, mine impact key 409 from `0x40fedc`, and replacement key 423 from `0x423047`, in that order. The pinned executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; `FUN_0040f900` (RVA `0xf900`) invokes the shared contact dispatcher `FUN_0040fcd0` at `0x40fa12` during its candidate walk. This was a prepared two-car contact with a purchased mine and an original-allocated pickup, not a natural encounter.

**Native change:** the shared contact pass records pickup, shield, mine, oil and glue cue requests as each contact dispatch completes, in the same candidate order used for gameplay. The existing rear callback plays those ordered requests; the later refill callback now plays only replacement requests, avoiding duplicate pickup sounds. Cluster-expiry cues remain after the contact pass. A headless regression reproduces the prepared same-position Armor Up/mine dispatch and asserts cue keys **420, 409, 423**, while also checking reverse creation order and the separate legacy cue path. This verifies the native dispatch and cue-event sequence, not audible playback or general ordering with flags, other audio sources and the Original's shared 600-slot pool. The recorded replacement position is not replayed by this synthetic check. The native frontend repair fixture also passes its key-420 audio-event check after the callback change; it does not test simultaneous mixed contacts.

```sh
cmake --build --preset core --target mcr_fun_low_health_latch_tests mcr_combat_cues_tests
ctest --preset core -R '^(fun-low-health-latch|combat-cues)$' --output-on-failure
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --repair-fixture --track-count 1 --timeout 180
rg 'tick=520 ' analysis/raw/qa-harness/mcr13-r77-armor-mine-order-a/qa-io/audio_events.txt
```

## 19. Shared pickup and rear allocation (round 207)

**Original observation:** the isolated `mcr13-r207-mixed-pool` run used the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and the existing read-only media. A QA-only probe copied the initialized object manager into private memory, cleared its records and bucket heads, and used the unmodified `FUN_0040f630` allocator (RVA `0xf630`) to create 600 linked records: Armor Up in slot 0, Ammo Up in slot 1, oil in slot 5, and mines elsewhere. Four further allocations—mine, mine, Ammo Up, Armor Up—each succeeded in slots **5, 0, 0, 0** respectively; active count remained 600. The probe restores the shared cosmetic RNG after calling the allocator and does not modify the live manager. The runner reported verified hooks, race entry, exit 0 and restored profile. This is a prepared saturated clone, not naturally accumulated gameplay.

**Native change:** pickup and rear worlds using the same `FunObjectClock` now allocate through one 600-slot `FunRearObjectPool`, retaining the observed first-free, oil/glue-first and non-flag eviction rules. Each allocation has a generation and creation order; each world removes evicted entries and only releases a slot it still owns. This prevents a stale mine or pickup from deleting the object that replaced it. The live frontend republishes the rear-object list when a replacement pickup evicts one. A headless regression fills the mixed pool and checks the four Original slot outcomes, cross-kind eviction, and stale-owner reset. Existing contact and native frontend tests remain relevant. At this stage flags and static course objects did not occupy this pool; section 20 adds the flag. Section 21 supersedes the course-object part of this sentence. Complete race capacity, allocation slot identity in ordinary sessions and natural saturation remain **unverified**. Pickup placement overlap and failed-allocation details also remain open. The world-41 native Capture repair, Ammo Up and mine frontend scenarios pass after this change; they do not cover a saturated race.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r207-mixed-pool --buy none --model 0 --world 41 --shim FUN_REAR_POOL_PROBE=2 --end-tick 520 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 -c 'import struct; from pathlib import Path; p=Path("analysis/raw/qa-harness/mcr13-r207-mixed-pool/qa-io/fun_mixed_pool_probe.bin"); print(struct.unpack("<12I", p.read_bytes()))'
ctest --preset core -R '^(fun-low-health-latch|fun-rear-contact|fun-rear-pair-local-asset)$' --output-on-failure
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --repair-fixture --track-count 1 --timeout 180
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --mine-fixture --track-count 1 --timeout 180
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --ammo-pickup-fixture --track-count 1 --timeout 180
```

Probe words: magic `0x37305052`, failed fills 0, active fills 600, four success/slot pairs `(1,5), (1,0), (1,0), (1,0)`, final active count 600. Probe SHA-256 `b1a32673d66756c130fcf531539f408e03962a9788dd11198d837b98355a7ffa`; shim SHA-256 `93bb1055d6ce82da0c2e62e3fdb8d52f05398a57c023fa524e4a98418b9b1525`.

## 20. Protected flag allocation and release (round 208)

**Original observation:** the isolated `mcr13-r208-flag-pool` run used canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. A private initialized manager clone was filled using the unmodified `FUN_0040f630` allocator (RVA `0xf630`) with a real definition-11 allocation in slot 0, Armor Up in slot 1 and mines in slots 2–599. A further mine and then another definition-11 allocation both reused slot 1; slot 0 remained definition 11 and 600 records remained active. All calls succeeded. The shim restored cosmetic RNG and did not alter the live manager. Hooks and race entry were verified, the runner exited 0 and restored the profile. Two simultaneous flags are a deliberately prepared allocator fixture, not a claim about natural sessions.

**Static:** `FUN_00423060` (RVA `0x23060`, `0x423130..0x423155`) allocates definition 11 and aborts its placement if allocation fails. `FUN_0040fcd0` (RVA `0xfcd0`, `0x410083..0x4100ad`) marks the contacted flag inactive and publishes the carrier. The original pool's fallback scan skips kind 11. These instructions and the probe are for the pinned executable only.

**Native change:** the live flag world now registers its ground flag in the shared pickup/rear pool, releases the owned slot on contact, reset or detachment, and reports refusal when no slot is available. A flag allocation that evicts an object refreshes the visible rear and pickup lists without replaying sounds or banner updates. Race reset releases the previous flag before initializing pickups. A headless regression recreates the prepared clone's slot outcomes, tests flag protection, release/reuse, stale-owner reset, and a synthetic all-protected refusal. Native world-41 Capture and Keep objective frontend fixtures both pass after this integration; they do not test a saturated race. Flag contact still uses its separate native stage rather than the original shared contact dispatch and static course objects are still absent from the pool **(both superseded by section 21: the flag now enters the shared contact pass and course records are registered)**; allocation timing and audio ordering against other contacts are unverified, and natural saturation is not claimed.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r208-flag-pool --buy none --model 0 --world 41 --shim FUN_REAR_POOL_PROBE=3 --end-tick 520 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 420 --iso /mnt/asphalt
python3 -c 'import struct; from pathlib import Path; p=Path("analysis/raw/qa-harness/mcr13-r208-flag-pool/qa-io/fun_flag_pool_probe.bin"); print(struct.unpack("<9I", p.read_bytes()))'
ctest --preset core -R '^(fun-flag-world|fun-low-health-latch|fun-rear-contact)$' --output-on-failure
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --objective-fixture --track-count 1 --timeout 180
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --objective-fixture --track-count 1 --timeout 180
```

Probe output: magic `0x38305052`, 0 failed fills, allocation pairs `(1,1), (1,1)`, kinds 11 in slots 0 and 1, and 600 active records. Probe SHA-256 `aab5259d9a8c7a8de132562ffb58bb35f6f8ccb3ec6f288f149f7f11550b6a90`; shim SHA-256 `c293acd8a7e232e6b86d1f9ba5a72aef6ea293eebf90fa52ed2bb2c75afb40cc`.

## 21. Static course objects and flag contact order (round 209)

**Scope.** Static disassembly of the pinned executable (SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) and the local canonical DAT census. No Original run was made for this section; no Wine or Asphalt Duell process was launched.

**Original observation (static):**

- `FUN_0041fce0` (RVA `0x1fce0`). The mode test at `0x4200b9` (`cmp [ebx+0x16d8],1`) skips only the pickup call `FUN_00421920` (`0x4200c4`). The course-record loop at `0x4200d9..0x42018a` follows and has no mode test. For each record of type 0, 1, 2 or 5 it calls `FUN_0040f630` with definition 6, 7, 8 or 12 (`0x4200f2..0x42018a`). Types 3 and 4 (boosters) are not allocated. A failed course allocation returns 0 from setup at `0x4200cd` (`0x420112`, `je 0x4200cd`).
- Course records are passed `-1` as the fourth stack argument of `FUN_0040f630` (`0x420100`). Corrected in section 22: `-1` is the owner (deployer) index, not a lifetime.
- `FUN_0040fcd0` (RVA `0xfcd0`) does not switch on the definition number. It reads the dword at `this + 32*def` (`0x40fce1..0x40fce4`), sends values above 23 to the empty case `0x4100fa` (`0x40fce7..0x40fcea`), and maps the rest through byte table `0x410134` into jump table `0x410104` (`0x40fcf2..0x40fcf8`). The per-definition dispatch key is written by `FUN_0040f060` (`0x40f4f8..0x40f5d5`, stack-to-record copy).
- Decoded key table (observed through the listing and the initializer; consistent with existing physics comments and the `FUN_0040e550` 20-damage timer `+0x8b8/5 = 24` ticks observed on world 46): def 0 (mine) to key 0, case 0, 30 damage; def 1 (oil) to key 10, case 3, recovery 180; def 2 (glue) to key 11, case 4; def 6 to key 10; def 7 to key 11; def 8 to key 12, case 5, 20 damage; def 9 (Armor Up) to key 21, case 8; def 10 (Ammo Up) to key 22, case 9; def 11 (flag) to key 23, case 10 (`0x410083`); def 12 to key 13, case 6 (oil spin).
- Eviction is unchanged from section 2: pass 1 evicts definitions 1 and 2, pass 2 evicts any definition except 11. Definitions 6, 7, 8 and 12 are therefore pass-2 victims only.
- Flag contact (`0x410083..0x4100ad`) sits in the same `FUN_0040f900` pass as rear items and pickups (bucket ascending, creation descending, section 17). The window helper `FUN_004083f0` is called per bucket. Inferred: the flag uses the same window; not checked per object kind.

**Census (native decoder, local canonical DAT; allocated records per resource; not runtime evidence):** resource 7 = 4 (types 0, 0, 1, 1); 8 = 1; 9 = 2; 12 = 1; 13 = 1; 15 = 3; 17 = 4; 21 = 3; 22 = 1; 23 = 2; 24 = 8 (all type 2); 25 = 5; 26 = 2; 29 = 2; 30 = 3; 32 = 4; 33 = 2; 41 = 3 (all type 5); 45 = 3; 46 = 4; 49 = 2. Every other resource through 51 has none. The largest count is 8, so course objects alone cannot saturate the 600-slot pool.

**Native change:**

- `FunCourseObjectRegistry` (`include/mcr/simulation/fun_course_objects.hpp`) allocates the course records in record order after the pickups, through the shared `FunObjectClock`, with one cosmetic draw per creation (`next_fun_cosmetic_random`). Course objects take timer `0x40000000` (the allocator result for a zero row timer), with owner -1. An evicted record is deactivated in `CourseCollisionWorld` (`CourseHazard::pool_active`), so it stops contacting cars.
- The drive loop prints `fun_course_objects=refused` when allocation fails. It does not reproduce the Original setup failure at `0x4200cd`.
- `FunRearMineWorld::contact_pass` takes the ground flag as an entry in its bucket, ordered by creation, and emits the flag cue in that order. `FunFlagWorld::stage_update` runs only when the pass did not evaluate the flag.

**Regression coverage:** `fun-course-objects` (mapping, plan order, slots 22 to 26, RNG draws, pass-1 and pass-2 eviction, flag protection, refusal, release and reuse, the apply gate), `fun-course-objects-local-asset` (census resources 41, 24, 7 and 51; RNG `0xd2f65b55` for world 41), `fun-object-pass` (flag and mine in one bucket, newer flag first, carrier block, fallback and no double test), and `original-physics` (evicted type-0 record never fires; active record fires).

**Inferred:**

- The Original's course-record contact is the pool dispatch (`FUN_0040f900` to `FUN_0040fcd0`), because the records are pool objects. Eviction therefore ends the hazard. Not observed.
- The timer `0x40000000` is the allocator result for a zero dispatch-row timer (section 22). It is not a mapping of `-1`.

**Unverified:**

- Course-record contacts ran in the native vehicle pre-pass in round 209. Resolved in section 22 for Fun sessions.
- Flag window application, and the carrier and owner-latch behaviour inside the pass, are not checked against the Original.
- Refusal of course allocation is reported natively but not reproduced as a setup failure. Natural pool saturation is not claimed.

**Correction:** the MCR-10 hazard table (`0x40fcd0..0x410101`) stated that definitions 6, 7 and 8 hit the empty case `0x4100fa`. That was wrong: the switch key is the dispatch key at `this + 32*def`, so definitions 6, 7, 8 and 12 map to keys 10, 11, 12 and 13 (cases 3 to 6). MCR-10 is corrected.

**Reproduce (agent build directory):**

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER ctest --test-dir build/agent-pool -R '^(fun-course-objects|fun-course-objects-local-asset|fun-object-pass|original-physics|fun-rear-pool|fun-rear-contact|fun-flag-world)$' --output-on-failure
```

## 22. Course-record pass contacts, owner -1, radius, mode 1 and cue tick (round 210)

**Scope.** Static disassembly of the pinned executable (SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`), the saved listings of `FUN_0040f060`, `FUN_0040f900`, `FUN_0040fcd0`, `FUN_0040f630`, `FUN_00443e10` and `FUN_004201b0` (scratch, not committed), and the local canonical DAT. No Wine or Asphalt Duell process was launched in this round.

**Original observation (static):**

- Mode guard on the object pass. `FUN_004201b0` calls `FUN_0040f900` at `0x4204ec` with no mode test on that call. Mode-dependent code in the coordinator is limited to the countdown control zeroing at `+0x16d8 == 2`. Observed.
- Mode values at coordinator `+0x16d8`: 0 default race, 1 Time Trial (`FUN_00422290` writes 1 at `0x422303`), 2 Fun (`FUN_004229f0` writes 2 at `0x422a12`). Mode 1 skips the initial pickup call `FUN_00421920` (`0x4200c4`) through the test at `0x4200b9`. The course-record loop that follows has no mode test. Observed.
- Owner `-1`. `FUN_0040f630` stores the fourth argument as the deployer byte at node `+0x14` (`-1` means none). The lifetime comes from the dispatch row timer (`+0x04`, a float): a zero timer yields `0x40000000`. Course records therefore have owner -1 and timer `0x40000000`. Observed in the allocator; the mapping is not a lifetime.
- Type-5 radius. The definition-12 row is built at `[esp+0x204]` (key `0xd`, key 13 for case 6) and its `+0x10` radius is stored at `0x40f436` as `0x3e0f5c29` (0.14f). Definitions 6, 7 and 8 store `eax` at `+0x10` (`0x40f229`, `0x40f265`, `0x40f2a1`); `eax` is zero from `0x40f06c` and is not written in that range, so their radius is 0. Definition 0 (mine) stores `0x3c23d70a` (0.01f) at `0x40f0a1`, matching the native mine rule. Observed.
- Flag cue stamp. `FUN_00443e10` stamps each queued sound with `[sound+0x14]` and then increments it: a monotonic serial, not a time value. The per-frame flush `FUN_00444260` plays in that order. The stamp orders events; it does not carry a tick. Observed.
- Course-record contact in the pass. `FUN_0040f900` visits buckets ascending and chain nodes newest first, with the candidate window of section 12. Course nodes are pool nodes and take the same path as mines (`FUN_0040cf60` contact, `FUN_0040fcd0` dispatch with the participant index). Inferred from the shared pool and dispatch; the course rows were not run through the window in the Original.

**Native change:**

- `FunRearMineWorld::contact_pass` takes course entries (`FunCourseObjectPassEntry`) and merges them into the bucket-ordered list. Bucket and order come from the shared clock (`FunCourseObjectRegistry::pass_entries`), the window from `fun_object_candidate_window`, the contact test from `original_object_contact` with radius `fun_course_object_radius` (0.14 for definition 12, 0 otherwise), and owner -1 (every participant contacts a course object).
- Dispatch: definition 6 oil (recovery 180, oil cue), definition 7 glue (glue flag), definition 8 20 damage with the 24-tick cooldown, source from `fun_barrier_damage_source` (the rule of the vehicle pre-pass), and definition 12 oil spin through `apply_course_oil_spin_contact`, which the vehicle pre-pass now shares.
- `CourseHazard::in_object_pass` is set by `FunCourseObjectRegistry::apply` for every registered record, and the vehicle pre-pass skips such records. Each contact is therefore applied once. Non-Fun races have no registry and keep the pre-pass unchanged.
- The drive loop passes `fun_course_objects.pass_entries(...)` to `contact_pass` on every Fun tick. The rear pass sits under `if (fun_session)` outside the `run_physics` branch, so it runs whether or not the car steps, as the unconditional object pass does.
- Initial pickup pass: `fun_initial_pickup_pass_runs(time_trial)` (`include/mcr/simulation/fun_refill_world.hpp`) gates `initialize_original`; when false the refill world is reset and the course objects are still allocated. The native Fun session throws on Time Trial (`src/app/native_original_drive_loop.cpp`), so this branch is a structural mirror that cannot be reached through the drive loop today.
- Cue tick: `on_fun_session` sets `fun_audio_tick` only at reset and start, so every later pass or refill cue carried a stale reset-time tick. The `on_fun_rear_mines` callback, which runs each Fun tick before the refill path, now sets `fun_audio_tick = car.tick - 1` (`src/app/native_race_viewer.cpp`). This is the base the staged flag cue already uses. The tick feeds `records.enqueue(tick + clip_ticks)`, so the change alters sound-record timing for pass and refill cues.

**Regression coverage:** `fun-object-pass` (owner -1 contact of an oil record, oil recovery 180 and its cue, 20-damage hit with the 24-tick cooldown blocking a second hit, spin record at 0.1 m with the oil sound, registered records marked pass-owned and pool-active), `fun-course-objects` (definition-12 radius 0.14 and zero for 6, 7 and 8; the time-trial pickup predicate), `fun-course-objects-local-asset` (records of worlds 41 and 24 lie inside the course half extent), with `original-physics`, `fun-rear-contact`, `fun-rear-pair-local-asset`, `original-differential-local-asset` and `fun-audio-compare-unit` unchanged and passing.

**Inferred:**

- Course-record contact order in the Original is the pool order of section 17, applied to course nodes. Not observed in a run.
- Non-Fun races keep course records in the vehicle pre-pass. No other pool object exists there, so the order is not observable in that mode. Inferred, not checked.

**Unverified:**

- The viewer change has no unit test; its effect is checked only by build and the audio compare tests.
- Course contacts now apply after `step_original_vehicle` rather than inside it. Glue and spin flags are therefore set after the step and read at the next step, the same path the rear glue already uses. The existing physics, differential and rear tests pass, but no Original trace of this ordering was taken.
- A record outside the course half extent gets an empty window (the x86 `-1` index of `fun_object_candidate_window`) and would no longer contact cars. Checked only for worlds 41 and 24 on the local DAT.
- No Wine run; no differential or gameplay comparison.

**Reproduce (agent build directory):**

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER ctest --test-dir build/agent-pool -R '^(fun-object-pass|fun-course-objects|fun-course-objects-local-asset|original-physics|fun-rear-contact|fun-rear-pair-local-asset|original-differential-local-asset|fun-audio-compare-unit)$' --output-on-failure
```

## 23. Course-hazard oil capture, flag and object contact formula (round 211)

**Scope.** Three questions: which extents the flag and course-object contact test uses (task: the flag radius 0.05 against the 0.0892 cited in MCR-12); whether a course-hazard contact has the timing and cue order that the native pass implements; and what the cue tick fix can be checked against. Binary: `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, checked before every launch. Listing: `analysis/raw/mcr13-combat/text.dis` (scratch, ignored). Run: `analysis/raw/qa-harness/mcr13-c49-oil-a` (ignored; isolated headless runner, smoke test passed first).

**Static contact test (observed in the listing).**

- `FUN_0040cf60` (`0x40cf60`) takes `this` = car, arg1 = object position pointer, arg2 = object radius (float), arg3 = mode (`0x40cfe7`: `test` at `0x40cff7`, latch block skipped when zero), arg4 = owner byte. `ret $0x10`.
- Gate: `car+0x795` must be nonzero (`0x40cf6e`, `0x40cfc4` path).
- Vertical window: `|v| <= 0.02` with `v` the dot product of the offset with the car up vector at `car+0x798..0x7a0` (`0x40cf96` loop); the constants are `0x45c544 = +0.02f` and `0x45c548 = -0.02f` (`objdump` of `.rdata`).
- Planar test: `dx`, `dy` (object minus `car+0x6f8/0x700`); `along = (fy*dy + fx*dx) * car+0x7e4`; `side = -fx*dy + fy*dx`; `rx = side*fy + along*fx`; `ry = -side*fx + along*fy` (forward at `car+0x750/0x758`).
- Reach: `rx^2 + ry^2 < (car+0x7e0 + arg2)^2` (strict; `0x40d14e..0x40d169`). The extent is `car+0x7e0`, not `car+0x80c`.
- Car extents (writer `FUN_00408110`, `0x408149..0x408208`): `+0x7e0 = s*(eax[1]-eax[0])/2` (lateral half-width, the native `bounding_radius`), `+0x7e4 = +0x7e0 / (+0x80c)` (the native `aspect_scale`), `+0x80c = s*(eax[3]-eax[2])/2` (half-length). `+0x80c` is copied to `+0x7f0` at `0x408208`, the value the probes use (`original_model_start_half_extent`). Numerically `0x7e0 / 0x7e4 = 0.0892138705 = 0x80c`.
- Definition radius (dispatch row, `this + 32*def + 0x10`, built on the stack in `FUN_0040f060`): definition 11 (flag, key `0x17`) stores `0x3d4ccccd` = 0.05f at `0x40f3f9`; definition 9 and 10 also 0.05f (`0x40f371`, `0x40f3b5`); definition 12 0.14f (`0x40f436`); definitions 6, 7 and 8 store `eax = 0` (`0x40f229`, `0x40f265`, `0x40f2a1`).
- The pass call `0x40f9f4` pushes the row radius (`[row+0x10]`) and the mode (`[row+0x1c]`, zero on the flag path: `eax` is zero from `0x40f06c` through the flag row build). Owner: the node byte at `+0x14`.
- Window and bucket: `FUN_0040f900` calls the candidate-window helper `FUN_004083f0` per bucket (`0x40f92c`) before it tests the chain nodes (`0x40f9f4`). The flag is a pool node (`FUN_0040f630` allocation below), so the flag shares the window with mines and course records. The mine and course-record path is unchanged.
- Flag owner: the flag allocation (`0x42314e`) pushes definition `0xb` and owner `0xffffffff` (`0x423138`, `0x42313f`). Verified (static); the owner-latch path of the contact pass is still the native model.

**Native comparison (this round).**

- `original_object_contact` (`src/simulation/original_object_contact.cpp`) implements the same formula: `reach = bounding_radius + object_radius` with `bounding_radius` from `(max-min)/2*scale` (the x86 `+0x7e0`) and `aspect_scale` (x86 `+0x7e4`). The flag pass passes 0.05 (`src/simulation/fun_flag_world.cpp`), matching the row. Native probes use `probe_half_extent` = the model half-length (`+0x80c`). The MCR-12 test already used 0.0452568382 for the contact and 0.0892138705 for the probe.
- Flag onset (`mcr13-pickup-flag-audio-a`, flag at `(-0.9375, 5.15625, 0)`, model 0): tick 2534 is outside by `0.0433` with `+0x7e0`; with `+0x80c` (0.0892) the same tick is inside by `0.0006`. Tick 2539 is outside by `+0.0025` and 2540 inside by `-0.0060` with `+0x7e0`, matching the MCR-13 note. The captured onset therefore refutes the 0.0892 extent, which would have picked the flag up six ticks early.
- The pinned test (`tests/fun/fun_flag_world_test.cpp`, `fun-flag-world`, asset-free) asserts ticks 2534 (outside with `+0x7e0`, inside with `+0x80c`), 2539 and 2540 with the exact telemetry poses.
- Float precision: the x86 rounds `dx`, `dy`, `along`, `side` and the rotated components to float32 at each store; the native uses double. The margins above are two to four orders of magnitude larger than that rounding, so this is a known bounded difference, not a fix target.

**Course-hazard capture (observed, Original).** Run `mcr13-c49-oil-a`: world 49, one type-0 record (definition 6, oil) at `(0.030587, -6.122852)`; P0 placed at `(-0.269413, -6.122852)`, heading +x, key 0x01 for ticks 500 to 560; no mine and no weapon; `--audio-trace`; profile restored; race entered. Reproduce:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-c49-oil-a --buy none --world 49 \
  --pose-um -269413,-6122852,0,0,1000000,0 --pose-tick 499 --p0-key 500:560:0x01 --end-tick 700 \
  --audio-trace --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 540
```

- Telemetry: recovery timer 0 at tick 538 and 180 at tick 539 (post-update); speed `1.31460` (538), `1.34374` (539), `1.34374` (540), `1.38298` (541); health 60 throughout.
- Audio: tick 539, call `0x4100f5`, key 411, position `(0.03058, -6.12285)` (the record position). Tick 576: key 420 (Armor Up) and key 423 (replacement) at `(0.61275, -6.12273)` and `(-1.09132, -6.60773)`.
- Native contact formula on the telemetry (radius 0, model-0 extent): tick 538 outside by `+0.00230`, tick 539 inside by `-0.00338`. The first contact tick is the Original's 539.
- Native replay (`fun_pair_replay`, built from the dev libraries, `FUN_PAIR_LEVELS=0,0,0`, run through `fun_pair_compare.py`): P0 and P1 position and velocity match on all 202 rows (maximum |dx| 1.4e-17, all other fields 0). This includes the post-contact motion, so the oil effect (180 latch) and its tick match in the native object pass, which runs after `step_original_vehicle`.
- Full-health Armor Up (same run, object `(0.61275, -6.12273)`, radius 0.05): contact at tick 576 (tick 575 outside by `+0.00126`, tick 576 inside by `-0.00539`, same margin formula as the flag), health 60 before and after, keys 420 and 423 in the same tick. The "full-health pickup" item of the static list is now observed for consumption and replacement with no health change.
- Pinned in `fun-flag-world`: tick 538 outside, 539 inside (oil, radius 0), 575 outside, 576 inside (Armor Up, radius 0.05), with exact poses.

**Type-2 hazard recheck.** `mcr13-r13-haz46-audio-a` (world 46 type-2 record, 20 damage at tick 539) rerun on a scratch copy with the current build: P0 health and positions match all 202 rows (health exact, position within 4e-16). The round-210 move of course contacts into the object pass does not change that run.

**Cue tick and mixed order (not verified).**

- The Original plays the oil cue (key 411) at tick 539, the contact tick. The native cue is emitted by `on_fun_rear_mines` in `src/app/native_race_viewer.cpp` with `fun_audio_tick = car.tick - 1` (round 210). That callback is in the SDL viewer; the headless replay has no course-cue output (`FUN_PAIR_PRINT_WORLD_CUES=1` printed no row for this contact). The cue-tick base is therefore not checked against the Original. It is the same base the flag cue uses, but that is still the inference the earlier note made.
- Same-tick rear mine and course contact: not captured. The run has no mine. A combined run needs a second car to deploy a mine at the record, and was not attempted.

**Reproduce (native test and tools):**

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER ctest --preset dev -R '^fun-flag-world$' --output-on-failure
c++ -std=c++20 -O1 -Iinclude -o <scratch>/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 -I analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-c49-oil-a --native-bin <scratch>/fun_pair_replay \
  --model0 0 --weapon -1 --rounds 0 --model1 0 --fire-tick 504 --hold-until 504 --end-tick 700 --world 49
```
