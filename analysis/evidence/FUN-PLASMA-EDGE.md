---
title: "MCR-12 Plasma projectile and boundary reflection"
summary: "Pinned x86, an original ID-2 shot and a bounded world-41 native replay support Plasma projectile movement and one sampled direction change."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - projectiles
  - plasma
---

# MCR-12: Plasma projectile and boundary reflection

- Investigation date: 2026-12-04.
- Canonical executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- Runtime definition capture: local ignored `analysis/raw/qa-harness/fun-weapon-defs/fun_weapon_defs.bin`, 504 bytes, SHA-256
  `b74d1164f0b0e65dc8c57fb6a8c983455d04423aa9829c15e24f89c60337daff`.
- The same definition-table digest was found in the retained machine-gun,
  equipped-weapon and Laser-fire runs. The raw captures remain local and are
  not part of this change.
- REA Evidence from Ghidra 12.2: instruction records for `FUN_00411390`
  (`ev_7b729f5cfda19c0be0ade7d6dd4f379fd1a4e0038fba7d5018665aab7806f102`),
  `FUN_00411b40`
  (`ev_974d16a8ccd562ecbbd158725edd25f6f075fc457b2264d69a3ea46b3f2936c5`),
  `FUN_004117c0`
  (`ev_fb1e98ad4f36130dcd4e9493971e45e4299da0ee2864a4920843457df1733052`) and
  `FUN_00412ad0`
  (`ev_fce217aa19d7f3173065c872cdda9f03d6a897d57c03a2d732b252a93c0912f3`).
  The edge routine's Ghidra pseudocode is retained as hypothesis in Evidence
  `ev_27de2c2059a8fd3f7497f27317d3dc916ec6fb2018b3dc21979a1`; it is not
  original source. The complete exported bundle is ignored at
  `analysis/raw/rea/mcr12-fun-plasma-evidence.json`.

## Static and captured facts

The runtime capture stores nine 56-byte weapon definitions at coordinator
`+0x2dd4c`. Record 2 has the following values at offsets used by the firing,
movement, hit and edge routines:

| Record field | Captured value | Bounded interpretation from x86 |
| --- | ---: | --- |
| `+0x00` | `4.5f` | Maximum projectile speed |
| byte `+0x04` | `1` | Enables the reflecting edge branch in `FUN_00412ad0` |
| byte `+0x06` | `0` | Skips target steering in `FUN_00411b40` |
| byte `+0x07` | `1` | Projectile is removed after a vehicle hit |
| `+0x0c` | `30` | Damage argument passed by `FUN_004117c0` |
| `+0x10` | `0.0f` | No projectile acceleration |
| `+0x1c` | `4.0f` | Lifetime input; multiplied by manager rate 120 to produce 480 ticks |
| `+0x24` | `0.0f` | Zero cadence value; the native trigger maps this to edge-triggered firing (inferred) |
| `+0x28` | `1` | One projectile per shot |
| `+0x2c` | `0.0f` | No lateral spread |

The native frontend's captured display order maps display cell 3 to weapon ID
2; its garage label is “Plasma.” That mapping identifies the item row but does
not establish original Plasma flight behavior.

In the pinned executable, `FUN_00411390` computes the definition address from
`weapon_id * 0x38` and reads count, spread, speed, lifetime and other flags.
At `0x41165e..0x4116a8`, it reads row `+0x1c`, multiplies by manager rate
`+0x60bc`, converts that value and stores it in the projectile's signed
lifetime word. The 120-update rate is derived separately from original Laser
run `20261203T140427Z-1497136`: a speed-6 shot moved 0.30 world units across
six updates. Thus the captured ID-2 field `4.0f` yields a 480-tick initial
lifetime at that observed rate. This corrects the earlier 120-tick reading.
The race coordinator calls it at `0x42040e`; `FUN_004117c0` is reached from
the same coordinator at `0x4204e1`. The latter calls `FUN_00411b40` at
`0x4117ff`, `FUN_00412ad0` at `0x4118a2`, then `FUN_00412190` at `0x4118c5`
for a surviving projectile. It checks vehicle contact at `0x4118f8` and passes
the definition's damage to `FUN_0040ef00` at `0x41197f`. The curated callgraph
records `FUN_004117c0` as the only resolved direct caller of the two movement
and edge routines, and `FUN_004201b0` as its direct caller.

For record 2, the zero homing flag and zero acceleration select the straight,
constant-speed branch of `FUN_00411b40`. `FUN_00412ad0` tests the record's byte
`+0x04`; when set, its x86 path restores the projectile to the pre-step XY,
reflects its XY direction across the encountered edge tangent and advances one
full step in that new direction. The routine uses the candidate face's edge
indices and layer. This describes the static branch; the later runtime sample
below observes a direction change without identifying the selected edge.

## Native change and validation boundary

`FunFrontProjectileWorld` now accepts IDs 0, 2, 3, 4 and 8 from captured
definitions. ID 2 uses the captured speed, damage, one-shot count, 480-tick
lifetime and edge-reflection flag. The edge contact record now retains which
of the triangle's three edges was crossed so the world can apply the reflected
direction. Existing Laser and machine-gun paths retain their prior values.

The native regression fires ID 2 from a vehicle into a synthetic vertical
course edge. It checks ammunition consumption, damage value, the 474-tick
remaining lifetime after six updates, and reversal of the X direction.
`--plasma-fixture --mode capture
--track-count 1` additionally buys Plasma through the native garage and checks
one projectile at tick 400. These are native tests; they do not verify original
runtime parity.

ID 3's independent zero-spread launch and acceleration path is implemented
from the same captured table and pinned instructions. Its bounded original
trajectory comparison and remaining gaps are recorded in
[Missile acceleration evidence](FUN-MISSILE-ACCELERATION.md).

## Original runtime capture attempt

Run `20261204T225503Z-3559305` reached the original weapon board after a
second menu-navigation attempt. Its `selected2.png` shows Plasma installed
and the 1,100-credit description. With `FUN_TRACE=1` and input
`KEY=500:620:0x40`, the shim reports race entry and records an ID-2 projectile
at tick 504. The 151-row, 104-byte-per-row trace is kept locally at
`analysis/raw/qa-harness/mcr12-plasma-20261204/qa-io-fourth/fun_projectile_trace.bin`
(SHA-256 `26e76eb87bcd9ce6ac2f47dc32ee1332ded41d9daa3476158ab5de460a5dbc57`).
At tick 559 its position is `(5.482646465, -0.249999613, 0.04)`, direction
approximately `(0, 1, 0)`, speed `4.5` and lifetime `424`. At tick 560 it
remains active at `(5.449543953, -0.232379004, 0.04)`, direction
`(-0.882728636, 0.469883054, 0)`, speed `4.5` and lifetime `423`.
This observes a direction change consistent with a boundary bounce, but the
selected edge and call-level cause were not captured in this window. The
canonical world-41 native asset regression now matches XY position, XY direction and
lifetime at ticks 504, 559, 560 and 561 within 0.00002 for float values; it
does not establish edge identity, repeated bounces or complete weapon parity.
The isolation smoke passed and the EXE and DAT
hashes matched on the repository and read-only mount after the run. Scripted
`quit` ended the Wine process with status 143 before the runner wrote its usual
post-run hash report, so those hashes were checked manually.

Follow-up run `20261204T232259Z-3598357` uses the same purchased Plasma and
input, with a new pre/post hook at call site `0x4118a2` to
`FUN_00412ad0` (RVA `0x12ad0`). At tick 560, slot 0 enters the call at
position `(5.482646465, -0.212499619, 0.04)` and direction approximately
`(0, 1, 0)`; it returns at `(5.449543953, -0.232379004, 0.04)` with
direction `(-0.882728636, 0.469883054, 0)`. The hook records nine candidate
faces but not the selected face or edge. Thus the direction change is observed
inside this call; edge identity remains unverified. The 180-byte trace SHA-256
is `e35bcf598f5e48ecf781f71fcb305f879ef7ccc8a2de2fa2bf3343ed42775a80`
and remains under ignored local `analysis/raw/qa-harness/mcr12-plasma-20261204/qa-io-edge/`.
The headless isolation smoke and pre-run hash checks passed. Two early intro
clicks were rejected because no window was present; subsequent route actions
reached the purchased weapon and race. Scripted quit ended the runner with
status 143 before its usual post-run hash report.
Manual post-run SHA-256 checks matched the pinned executable and DAT both in
the repository and on the read-only mount.

For a future edge-identity probe, the pinned x86 at `0x412c68..0x412c8f`
increments the edge loop in `ESI` and the candidate ordinal at
`[ESP+0x1c]`; the accepted intersection path reaches `0x412c9f` before
the reflection branch. This is a static instrumentation lead, not an
observed face or edge for the captured shot. Any breakpoint or hook there
must preserve the x87 and register state and validate its own calling context.

Run `20261204T233717Z-3617827` captured the ordered input candidates at
the same edge call. The isolated original run shows Plasma purchased, enters
the race and records the same tick-560 pre/post motion. Its private 260-byte
`fun_edge_candidates.bin` has tick 560, count 9, and nine 28-byte face
records; SHA-256 is
`f9b0da565d38bca3cdbaf61553f979dba526ef1cc5033fc23f050556d98dc86f`.
Their first three signed vertex indices, in input order, are
`(73,72,74)`, `(73,74,75)`, `(75,74,76)`, `(75,76,77)`,
`(77,76,78)`, `(77,78,79)`, `(79,78,80)`, `(79,80,81)`, and
`(81,80,82)`. This captures the input list, not the selected face or edge.
The isolation smoke and pre-run hashes passed; manual post-run executable and
DAT hashes matched on both repository and read-only mount. Scripted quit
returned status 143 before the runner wrote its normal post-run hash report.
The canonical world-41 asset regression finds all nine captured vertex triples
in the native face table and confirms that native candidate collection returns
the same nine triples in the same order for the sampled segment. For the sampled tick-559 to tick-560 segment, the
native edge search selects face index 89, edge 1, on the triple `(77,76,78)`,
which is candidate ordinal 4 in the original list (zero-based). This is a
native geometric result consistent with the captured input list and trajectory;
the original selected face and edge were not directly recorded.

Bounded menu-only run `20261204T094852Z-3104719` used the isolated headless
runner and verified the canonical executable and DAT hashes before and after.
Screens captured at 5, 10 and 15 seconds are black. The Wine log reaches
DirectDraw cooperative-level setup and reports Direct3D initialization, then
the configured 25-second timeout terminates Wine; cleanup also reports X11
`BadPixmap`. No Fun session, Plasma input or projectile trace was reached.
This attempt does not identify the cause of the earlier in-race black captures
and is not runtime evidence for Plasma behavior.

Follow-up `20261204T223358Z-3535969` used timed clicks but remained in the
main menu until timeout, with no Fun trace. Interactive run
`20261204T224703Z-3550411` reached the original weapon board; clicking
`(150,395)` selected the visibly labelled Standard machinegun for 1,200
credits. It ended before race entry, so it adds no Plasma projectile evidence.
Confirm the visible weapon label in a future run before starting the race.
The earlier [garage item inventory](FRONTEND-GARAGE-ROUTES.md) identifies
Plasma as the fourth cell from the left, priced at 1,100 credits; that
observation identifies the menu entry and does not establish projectile flight.

Unverified: the selected original edge of the sampled direction change; impact position and
floating-point residual over repeated bounces; actual vehicle hits, attribution
and scoring; Plasma effects/sound/rendering; higher-level ammo behavior; and
how the zero-cadence trigger behaves under all original input bindings. Homing
weapons and the reflecting Quantumtorpedo variant remain unsupported. ID 8's
captured row and persistent hit-mask branch now have a bounded native
implementation; one original stationary launch now matches native samples,
while impact, effects and damage comparison remain open. No claim of full weapon reconstruction or behavioral equivalence
follows from these bounded implementations.
