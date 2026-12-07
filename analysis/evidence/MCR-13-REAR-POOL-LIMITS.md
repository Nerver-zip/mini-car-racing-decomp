---
title: "MCR-13 rear-object pool: allocation, eviction and lifetime (static)"
summary: "Recovered semantics of the 600-slot world-object pool (FUN_0040f630 allocate, FUN_0040f900 per-tick update): free-slot order, the two eviction passes and their kind rules, the refusal when full, expiry, and the native helper fun_rear_pool.hpp with its test plan. Not yet integrated into FunRearMineWorld."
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

Scope: this recovers the pool only. The native `FunRearMineWorld` file is being
edited elsewhere, so the helper lives in `include/mcr/simulation/fun_rear_pool.hpp`
and is not yet used by the race.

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

Returns `al = 1` when an object is created and `al = 0` otherwise. The success
value was not traced in full, so the boolean mapping is inferred from the
callers (`test al,al; je` at `0x420112`).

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
contact dispatcher `FUN_0040fcd0`. Whether they occupy this 600-slot pool was
not traced. The native `initial_fun_pickups` keeps them in a separate vector.

Callers (observed, `0x42010d..0x42017d`): one unconditional call with def 6,
then calls with def 7, 8 and 12 that are conditional on the kind word of the
source object (`cmp word [esi-2], 1`, `2`, `5`). These secondary defs are not
mapped to a named object here. Their meaning is **unverified**.

## 5. Limits

- Capacity: 600 objects. A full pool refuses a create unless a kind 1/2 or a
  non-11 object exists to evict.
- Kind-specific rules: pass 1 evicts oil and glue before anything else. The flag
  (11) is never evicted by pass 2.
- Mine counts: each vehicle's remaining rear charges (`rear_remaining`, the
  refill slot) bound deployment. The decrement at deploy time was not traced
  and is not part of this pool.
- Shared object limits: the only global limits are the 600 slots and the
  high-water mark. No per-kind count cap appears in the allocator.

## 6. Native helper and tests

`include/mcr/simulation/fun_rear_pool.hpp` implements `FunRearObjectPool`:

- `allocate(Placement)`: free slot in index order, then pass 1 (kinds 1 and 2),
  then pass 2 (any kind except 11), else `nullopt`.
- `tick(on_expire)`: decrements active timers. A negative result calls the
  expiry hook, which receives the slot and kind, then frees the slot.
- Timer convention: a timer of `n` survives `n` ticks and expires on tick `n+1`
  (native `dec; jns`).

Not modelled: the definition table at `+0x1cc`, the fuse counters, and the
kind-4 hook body. The spatial buckets are replaced by index order. The
equivalence holds if every linked object sits in the bucket of its position,
which the allocation and update code maintains. That invariant is **inferred**.

### Test plan (`tests/fun_rear_pool_test.cpp`, registered as `fun-rear-pool`)

1. Capacity is 600; filling an empty pool uses slots 0..599 in order without
   eviction.
2. A timer of 0 expires on the first tick, and the freed slot is reused before
   any eviction.
3. Pass 1: with one kind 2 object at slot 407 and kind 0 elsewhere, a create
   on a full pool evicts slot 407.
4. Pass 2: with kind 11 everywhere except slot 599 (kind 0), a create evicts 599.
5. All-11 pool refuses the create and leaves the pool unchanged.
6. The expiry hook receives slot and kind before the slot is freed.

Run history: the first build compiled, and the first run failed 4 checks. The
cause was the test's timer convention (a timer of 1 was assumed to expire after
one tick). The native code expires when the timer goes negative, so the test was
changed to use timer 0. No header change was needed, and all six tests then
passed. The test is therefore a regression of the recovered rule, not a
test-first demonstration.

## 7. Integration (not done)

When `FunRearMineWorld` is free to edit, its object storage should move to
`FunRearObjectPool`, with the kind-to-definition mapping above. Until then this
note and the helper record the semantics only. The current race
(`FunRearMineWorld`) keeps its existing storage and is not verified against the
600-slot limit.

## 8. Unproven

- The exact success return of `FUN_0040f630` (only the caller test is seen).
- Meaning of `[this+0x57b0]` and the random byte draw order.
- The definition table fields `+0x1c8`, `+0x1d4` and `+0x1d0` for each kind.
- Callers that pass def 6, 7, 8 and 12.
- The contact test `FUN_0040cf60` and its vertical bounds, which are documented in
  FUNCTION_MAP but not re-derived here.
- The bucket equivalence in section 6 (inferred from the code).
