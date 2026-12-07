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
resolves the bucket-order question (D-26).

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

Tests: `fun-rear-pool` (`tests/fun_rear_pool_test.cpp`, six checks on the pool
alone) and `fun-rear-contact` (`tests/fun_rear_contact_test.cpp`), which now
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

`FunRearMineWorld` keeps its creation-ordered `mines_` list (so contact order is
unchanged) and a `FunRearObjectPool` for slot occupancy. Each `Mine` records its
`slot`.

- `deploy`: `allocate`; an evicted object is removed from `mines_` (`erase_slot`),
  and `Update::object_evicted` is set. `Update::pool_refused` covers a refusal.
- Consumption (`dispatch` returns true) and natural expiry release the slot
  (`erase_mine`). `reset` clears the pool.
- Full-pool behaviour changes. Not-full behaviour is bit-identical: slot order is
  only recorded, and no existing expectation changed except the old 601st-deploy
  refusal check, which now expects eviction (section 6).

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

Known exception, unproven: the fuse path at `0x40fa82..0x40fae0`. When the
fuse counter `+0x18` reloads and the definition flag `+0x1d4` says expire, the
code sets the timer to `-1` (`0x40facc`) and walks on without unlinking. The
record stays in its chain until its next lifetime visit (`0x40fa7d`). If a
slot is reallocated in that window, the record could be linked into a second
chain. The path needs the fuse marker (`+0xe` bit 0, set at `0x40f81b`) and a
definition whose count `+0x1c4` equals 1. The definition-table builder
(around `0x40f2c0..0x40f460`) was only partly mapped, so its fuse fields are
not decoded and reachability for kinds 0..4 is unverified.

## 9. Unproven

1. The exact success return of `FUN_0040f630` (only the caller test is seen).
2. Meaning of `[this+0x57b0]` and the random byte draw order.
3. The definition-table fields `+0x1c8`, `+0x1d4` and `+0x1d0` per kind, and
   whether the fuse path of section 8 is reachable for kinds 0..4.
4. Callers that pass def 6, 7, 8 and 12. They are not native rear kinds, so
   the native pool omits them. Pickups (defs 9 and 10) are a separate list
   natively; their presence in this pool was not traced.
5. A producer of kind 11 (the protected flag). None was found, so the native
   refusal path is unreachable through the world.
6. Bucket-order contact dispatch: the original collects objects per bucket window
   (`FUN_0040f900`, `0x4083f0`) and processes them in that order. The native pass
   uses creation order. This affects only same-tick contacts with two objects.
7. The contact test `FUN_0040cf60` and its vertical bounds, which are documented in
   FUNCTION_MAP but not re-derived here.
8. The timer and fuse semantics for the expiry hook, which are not modelled
   beyond the kind 4 cluster.
