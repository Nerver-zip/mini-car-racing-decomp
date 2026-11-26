---
title: "Collision spark investigation"
summary: "Course-0 collision spark resource, runtime trace, native implementation and limitations."
category: evidence
status: in-progress
tags:
  - collision
  - audio
---

# Collision spark investigation

The reference executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The retained original course-0 capture and the scenario
`analysis/qa_harness/scenarios/spark_obstacle_c0_full.json` locate the first
impact at simulation tick 795. A runtime trace identifies the sprite bank and
draw path described below; full native visual parity is not claimed.

Static x86 inspection of `FUN_00409650` (RVA `0x9650`) identifies a separate
collision audio lead: after damage application at `0x409d24`, instructions
`0x409d29..0x409d65` latch whether the prior `+0xab8` timer was positive and
reset that timer to `+0x8b8 / 6`. If the latch is clear and the float at
`[esp+0x64]` passes the comparison at `0x409d67..0x409d76`, the routine passes
vehicle coordinates and event ID `0x170` to `FUN_00443e10` at `0x409da2..0x409da7`.
On a nonnegative returned index it computes another parameter and calls
`FUN_00443fc0` at `0x409db2..0x409dd5`. The separate damage hit-sound branch is therefore not the only collision audio
candidate. Subsequent runtime tracing observes event 368 at both captured
contacts; the static event-to-resource mapping and playback limitations are
documented in [race audio evidence](MCR-11-2-RACE-AUDIO.md).

## Collision billboard path

The race update caller at `0x420344..0x420372` tests the return byte from
`FUN_00409650` and, when nonzero, calls `FUN_00407850` with the output vector,
effect table entry 110 (`coord+0x231dc`, with type at `coord+0x2336e`),
vehicle layer and flags `-1, 0`. The collision routine sets this return byte
at `0x409ac3` only after the speed comparison with double `1.0` at `0x409a8a`
and a negative `+0x8f4` timer at `0x409aa1..0x409aa9`. It writes the output
position at `0x409af6..0x409b47` before collision response. The timer is then
reset using the random routine at `0x409b4a..0x409b91`. These gates explain why not every barrier contact necessarily emits the visual;
the manager trace below observes a record at both captured contacts.

`FUN_00407850` (RVA `0x7850`) accepts type 1, appends a 36-byte record,
copies the position, and initializes its frame counter from the selected
resource (`0x407850..0x40793f`). `FUN_00407950` decrements the counter and
advances or removes the record according to resource frame count and flags
(`0x40796e..0x407a63`). `FUN_00407a70` submits the records to the scene
renderer. This is a statically established collision-to-billboard path.
The opt-in `scene_dump` QA shim now
also saves this manager and lookup table in ignored `scene_effects_*.bin`
files so a fresh isolated capture can resolve those questions.

### Runtime trace and bank identity

Reproduction (isolated runner, local read-only pinned media):

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/spark_obstacle_c0_full.json \
  --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/spark-effects-trace
```

This completed as `valid_drive`. The manager dump shows no records at ticks
788–794, then one at 795 with position `(0.13190456, 5.48819208, 0.05)`,
object index 11, type 1, frame 0 and countdown 5. The position stays fixed;
frame 1 starts at 800 and frame 2 at 806, consistent with six ticks per frame.
At 860–866 the manager is empty. Contrary to visual inspection alone, a new
record **does** appear at the second contact, tick 867, with frame 0 and
countdown 5. Whether it is visible in that frame is a separate question.

The sprite-blit hook at tick 795 records object `0x02006dcc`, frame 0,
12×9, offset (-5,-4), screen rectangle origin (340,207). At tick 800 it
records frame 1, 14×13, offset (-6,-9). The captured frame-0 index bytes
occur exactly once in the hash-pinned DAT, at resource 357 offset 130674;
the preceding BM15 header is at resource offset 130138, with 10 frames and
256 palette entries. The first two frame dimensions and offsets agree with
the blit trace. This establishes the resource identity for this capture, not
complete composition or pixel parity. Original sprite bytes and trace files
remain in ignored local directories.

### Native first integration

The default viewer loads this bank and emits a world-space billboard from the
barrier collision path. The speed and cooldown gates, position before
penetration correction and six-tick resource cadence follow the traced path.
The original shared RNG is not yet synchronized: the cooldown uses a private
LCG, and composition into the background raster does not reproduce the
original sorted visibility/layer path (D-13). These are approximations, not
original parity. A focused physics test covers free driving, collision spawn,
and suppression under an active cooldown. The local DAT and synthetic BM15
tests cover bank selection.

An initial full-frame comparison (`spark-first-integration`, ticks 794–800
and 867) shows the frame-0 sprite at the first impact; the original/native
crop at tick 795 visually aligns. Full-frame MAE at tick 795 is 0.219, which
also includes unrelated scene and HUD differences and does not prove pixel
parity. The first comparison used an initial six-tick first frame; the code
was subsequently corrected to the observed five-tick first frame. The full
requested comparison was then run at ticks 788–806 and 860–874 into
`analysis/raw/qa-harness/owner-repro/spark-hud-compare-fixed/`. The local
`spark-795-800-crop.png` shows the sprite at the same apparent location and
frame cadence across 795–800, including the frame change at 800. Full-frame
MAE for those six ticks is 0.219, 0.208, 0.206, 0.205, 0.204, 0.203;
this metric includes unrelated differences and is not a spark-only equality
claim. The tick-867 native image differs from the pre-integration native
image only within `(350,211)..(356,215)`; the independent original manager
trace confirms a record there despite the effect being visually subtle.
Layer and occlusion behavior require further evaluation.
