---
title: "MCR-13 Homing with two controlled opponents"
summary: "Purchased Homing missile against a moving and a parked opponent, original/native comparison, and an explicitly inferred target switch."
category: evidence
status: current
tags:
  - evidence
  - combat
  - projectile
  - mcr-13
---

# Homing with two controlled opponents

## Round 69: moving and parked opponents

The isolated `mcr13-r69-homing-three-moving-a` capture uses canonical `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. P0 bought one Homing missile (`weapon:8`, runtime ID 1) on model 4. At tick 499 the shim prepared P0 at `(5.482646,-2.439214,0)` facing -X, P1 at `(4.852646,-2.25,0)` and P2 at `(4.552646,-2.64,0)` facing +Y. Controlled P1 throttle ran ticks 500–559; P2 stayed parked. P0 fired at tick 504. Hooks and race entry were verified, the runner exited 0, and the profile was restored. The missile was purchased, but the positions were prepared; no AI behavior is involved.

**Observed:** the original missile is live from tick 504 through 608 and hits neither car. Its Y direction grows from `0.005235876` at 504 to `0.366907090` at 544, falls to `0.354515374` at 545 and `0.302473813` at 549, then remains at that value through 560. Its position at 545 is `(4.730441093,-2.315685034,0.03)`. The edge call `FUN_00412ad0` (RVA `0x12ad0`) marks the missile expired at tick 609; P1 and P2 retain 60 health. P1 moves from Y `-2.249652778` at tick 504 to `-1.752979358` at 560; P2 stays at `(4.552646,-2.64)`.

**Inferred target change:** the static scan in `FUN_00411b40` (RVA `0x11b40`) considers active opponents ahead and keeps the nearest. From the recorded post-update positions, P1 is closer at tick 544 (squared distances `0.13303304` versus `0.13945235`); P2 is closer at 545 (`0.13679129` versus `0.14099674`) and both have positive forward dot products at that sample. The direction reversal coincides with the crossing. A native counterfactual with P2 omitted follows the original through 544 but first differs at 545 (native direction Y `0.379234016` versus original `0.354515374`). These observations support a switch from P1 to P2; the original's selected target pointer was not instrumented, and post-update geometry does not directly prove its internal selection.

**Native comparison:** the full three-participant `CombatScenario` replay matches all three participants' health and planar state over 402 recorded ticks (499–900); P1's maximum planar error is `1.78e-15`. Projectile count and fields match at `2e-5` tolerance, with maximum error `4.99e-9`, including the turn and edge removal. The canonical-asset `fun-rear-pair-local-asset` test embeds six original projectile samples through tick 560 and checks that both opponents remain undamaged. The P1-only replay is a deliberate counterfactual, not an original comparison with a naturally absent P2. Other arrangements, equal-distance ties, two moving opponents, hits, destroyed-target retargeting and natural pursuit remain open.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r69-homing-three-moving-a \
  --drivers 3 --buy weapon:8 --model 4 --world 41 \
  --pose-um 5482646,-2439214,0,3141593,-1000000,0 --p0-key 500:506:0x40 \
  --p1-key 500:560:0x01 --shim FUN_PREPARE_POSE_CAR1=4852646,-2250000,0,1570796,0,1000000 \
  --shim FUN_PREPARE_POSE_CAR2=4552646,-2640000,0,1570796,0,1000000 \
  --d27-probe --end-tick 900 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --timeout 480 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r69-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r69-homing-three-moving-a \
  --native-bin /tmp/mcr-r69-pair --model0 4 --model1 0 --extra-models 0 --weapon 1 --rounds 1 \
  --fire-tick 504 --hold-until 506 --end-tick 900 --pose-at
# Counterfactual: copy the run's manifest to an ignored adapter and link its qa-io;
# invoke the same command on the adapter, omitting --extra-models 0.
ctest --preset dev -R '^fun-rear-pair-local-asset$' --output-on-failure
```

Ignored SHA-256: projectile trace `6a0bf64452c002d7a6f20a2b66415b943ede3f2a3d7a827e95c545c2bcfe4cf1`; participant trace `9399f529bb94667d8803b7535939f78bcc4679e6fec19666ee45639e8d40ee76`; edge-call trace `48ffaa4ad3c04efc84641de9177fbab21be75ebf76e7b1dd57ddb9e4db24a798`; full pair comparison `45caa6d434665838003e57cb1c0aec6848eb50afec890d3c08833da093aed369`; counterfactual comparison `47f259952b761fcaa7c4135e7f3a4d7a996fd162499d10a02fc0f1a8b407cc71`.
