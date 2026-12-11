---
title: "MCR-13 special-equipment visuals: Nitro exhaust flame (static decode and Original captures)"
summary: "Static x86 decode of the boosted-car emitter in FUN_0040b9c0 (0x40be41..0x40c0f8), two Original captures with and without a Nitro press, the scene-node and sprite-byte identification of the flame, and the native gap. Native does not draw the flame; no native-versus-Original RGB565 comparison exists yet. Jumpjets, Active armor and the car-to-car spark are not started."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - visuals
  - nitro
  - mcr-13
---

# MCR-13 special-equipment visuals: Nitro exhaust flame

Pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`/mnt/asphalt`, verified by the runner). Labels: **observed** (capture or disassembly),
**inferred**, **unverified**.

## Status

| Item | Status |
| --- | --- |
| Nitro exhaust flame | Original draws it (observed). Ported and verified on the 2026-12-11 capture (`MCR-13-NITRO-FLAME-EMITTER.md`): 0 record mismatches over 40 records at ticks 520 and 560; 80 of 80 captured flame blits exact through the DAT 357 compositor (portable, no native frame). The native viewer draws group 1 for the local car; group 2 (second raster, +120,+45) is not drawn. |
| Jumpjets | Static: no emission by this routine (inferred). Not captured. |
| Active armor and shield absorption | Not started. |
| Car-to-car spark (`FUN_00443fc0`) | Not started. Static note: `FUN_00443fc0` only stores a volume byte in the audio record with that handle (`0x443fc0..0x444009`); the visual question remains open. |

## Static decode (observed in `analysis/raw/mcr13-combat/text.dis`)

1. **Gate.** In `FUN_0040b9c0` (RVA `0xb9c0`), after the 26-slot plume ring loop, the code tests
   `car+0x874 > 0` (boost timer) and `car+0x795 != 0` (`0x40be41..0x40be57`). `0x795` is set to 1 by the
   car reset `FUN_0040ab00` (`0x40ab4f`), so the test is an alive-or-active flag, not the low-health latch.
   Otherwise the routine jumps to `0x40c0f8`.
2. **Loops.** An outer loop over `k = 0..1` (`0x40c0ea..0x40c0f2`) and a middle loop over
   `i = 0 .. car+0x308 - 1` (`0x40bf69..0x40c0e0`) produce 20 sprite records per tick when the count is 10.
   The count is inferred from the observed 20 records; `0x308` writers were not located.
3. **Records.** Each record goes to the scene queue at `scene+0x1b84 + 28·count` (`count` at `scene+0xdee0`,
   cap `0x3e8`, overflow flag `scene+0x1afdc = 2` at `0x40c052`), the same 28-byte layout as the rear emitter
   `FUN_0040fb10`. Each record's sprite object is `scene+0x1aa6c + 4·car[0x300]` (`0x40c03e..0x40c067`).
   The record flag at `+0x19` is written 0 (`0x40c0c3`), where the rear emitter writes 1.
4. **Inputs (inferred).** The nozzle base is `car+0x5f8`, which `FUN_00408110` writes at `0x408202`
   (the model-derived emitter offset, as in the plume round 121). The per-nozzle sample blocks are at
   `car+0x604 + 120·k` (written as floats at `-4(%ebp)`, `0x40c033`). Each sample draws one value from the
   cosmetic RNG `0x44fcb0` (`0x40bfda`), the same stream as the plume ring.
5. **Audio only.** Nitro sound loop 380 is started by `FUN_0040c150` (`0x40c16f`, per the combat presentation
   table). `FUN_0040c280` sets
   the loop pitch `car+0xab4` to 8000 while boosting (`0x40c71c..0x40c730`, from 4000 otherwise). The
   boost activation in `FUN_0040aef0` (`0x40b229..0x40b3b8`) calls no draw routine.
6. **Native.** `src/app/native_race_viewer.cpp` and `include/mcr/render` contain no boost flame draw
   (grep for `boost`, `nitro`, `flame` returns only the Ram-Booster and audio paths).

## Original captures (isolated runner, headless, profile restored)

Smoke test before the first run: `analysis/raw/runtime-traces/mcr03/followup/20261211T072306Z-1897419`, passed.
All runs: `fun_purchase_contact_run.py --buy special:4 --model 7`, `FUN_EXTRA_TRACE=1`, `FUN_EXTRA_DIK=0x39`,
end tick 700, pinned executable and DAT verified, `hooks_verified: true`, `profile_restored: true`.

| Run (ignored raw under `analysis/raw/qa-harness/`) | P0 keys | Scene dump | Frames |
| --- | --- | --- | --- |
| `mcr13-nitro-m7-press-a` | `500:506:0x100` (SPACE, Nitro press) | no | 520, 560, 600, 640, 680, 709 |
| `mcr13-nitro-m7-control-b` | `500:506:0x00` (no press) | no | same ticks |
| `mcr13-nitro-m7-press-b` | as press-a | `SCENE_DUMP=1`, `FUN_SCENE_ORDER_TRACE=1` | 520, 560 |
| `mcr13-nitro-m7-control-c` | as control-b | as press-b | 520, 560 |

**Observed visual.** The press run shows an orange-red exhaust flame at the car's rear. The control has
none (`analysis/raw/pr-evidence/mcr13-visual/nitro-t520-region-press-vs-control.png`, crop 395..639 by 0..169;
and `nitro-t560-full-press-vs-control.png`, full pre-HUD frame). The panels are press, control and a
difference map in RGB565.

**Observed scene nodes.** At ticks 520 and 560 the press dump has 20 extra type-1 nodes (object
`0x022191dc`, outside the 19-object list), and the control has none. The other nodes match the control.
The extra nodes sit in a tight cluster behind the car. Their per-node frame byte (record `+0x18`) is not
in the node dump.

**Observed sprite bytes.** The shim's sprite dump for object `0x022191dc` (tick 520) has frame 0 of
76×55 with offsets (-38,-17). Its colour indices (4180 bytes) and alpha nibbles (2090 bytes) match the local
DAT 357 copy byte for byte at offsets 143365 and 147545. The enclosing BM15 bank starts at offset 142829
with 23 frames, sized from 76×55 down to 6×6 (`formats` layout: header `BM15`, palette 256 entries,
8-byte frame headers). The local DAT 357 copy is not tracked.

**Frame differences (press-a against control-b, RGB565 mismatches over 640×460).**

| Tick | Mismatches | Bounding box | Note |
| ---: | ---: | --- | --- |
| 520 | 2,132 | 395,0 .. 639,169 | flame and car shift |
| 560 | 65,845 | full | car moved under boost; flame visible |
| 600 | 63,029 | full | same |
| 640 | 71,156 | full | same |
| 680 | 69,902 | full | same |
| 709 | 71,999 | full | same |

These counts include car motion, so they cannot isolate the flame. No flame-only mismatch count exists.

**Caveat.** A `SCENE_DUMP=1` run is not pixel-equivalent to a plain run: press-b and press-a differ in
60,747 pixels at tick 520 over the full frame. Scene-dump frames must not be used for pixel comparisons.

## Not verified

1. Draw depth of the flame against the native car and the native frame. Record positions, frame bytes and
   layers now match the original (`MCR-13-NITRO-FLAME-EMITTER.md`); the native frame has not been compared.
2. Whether the flame persists for every boosting tick (only 520 and 560 were dumped), the record count for
   models other than 7, and the writers of `count` (`+0x308`) and sprite index (`+0x300`).
3. Group 2 of the original draws (same records at +120,+45, second raster base): its target is not identified.
4. Jumpjets (static: no emission; not captured), Active armor (`FUN_0040ef00`, sound-only static candidate)
   and the car-to-car spark.

## Run incident (for the record)

One control launch (`mcr13-nitro-m7-control-a`) was started in a subshell that the tool lost track of.
Its run directory was deleted while the game was still running, and the profile was restored from the
runner backup and then re-seeded by the live process. The live process was terminated with SIGTERM.
The profile was restored from the intact `profile-before.ini` of `mcr13-nitro-m7-press-a` (hash `4cf7647c`),
and every later run reports `profile_restored: true` with a matching hash. The broken directory was removed.
