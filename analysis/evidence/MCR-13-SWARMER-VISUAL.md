---
title: "Swarmer projectile visual evidence"
summary: "Original Swarmer scene routing and source mesh identity in a bounded garage-purchase capture."
category: evidence
status: current
tags:
  - combat
  - rendering
  - swarmer
---

# Swarmer projectile visual evidence

## Original scene and model (round 134)

The completed isolated `mcr13-r134-swarmer-visual` run used the pinned AsphaltDuell.exe SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, world 41, model 4, and a garage-purchased Swarmer (`weapon:7` in the purchase runner, runtime weapon ID 5). The initial shooter pose was prepared at tick 499; the weapon and projectile state were not prepared. The runner reports verified hooks, race entry, exit 0 and profile restoration. Five scene snapshots at ticks 504, 510, 516, 522 and 528 each contain six active shots. Their manager presentation descriptor is `(scene object slot 5, subtype 0)` and all six type-0 records point to that same live model. At tick 504 their six signed 16-bit yaw words are `-31728, -32142, -32559, 32559, 32142, 31728`, in projectile slot order.

The original subtype-0 branch of `FUN_00411e10` (RVA `0x11e10`) calculates orientation from the shot direction and submits type-0 records at `0x411e56..0x411f9e`. In `FUN_00410860` (RVA `0x10860`), `0x410eac` selects effect-table entry 3 for weapon ID 5; `0x4112a3..0x4112e3` resolves it to a scene slot and subtype. The bundle loader `FUN_00424ca0` (RVA `0x24ca0`) parses the two-byte entry ID, type, parameter byte and four-byte scale at `0x424ce4..0x424d3b`; entry 3 is a model at resource-357 byte offset 6946 with scale float32 `0.9`. The canonical archive SHA-256 is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; the independently extracted local resource-357 SHA-256 is `f13921ed754ef63c8d70a653c22ddca132750e3857b259a31349f0dd4168e929`.

**Observed:** the selected mode-1 mesh has 33 source vertices and 46 source faces. Each of the 33 source coordinate triples matches the corresponding captured live model vertex, and all 46 source face corner counts, vertex references and RGB565-truncated source colors match the captured live object at all five sampled times. The local resource contains other model variants with identical vertex triples, so vertex matching alone does not establish the selected variant; the table lookup, entry ID and face checks are also required. The native viewer still uses a temporary marker for Swarmer; lighting, model scaling, texture/face rasterization, depth ordering, other weapon variants, orientation conversion and full-frame parity remain open. No claim of native 3D appearance is made by this trace.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r134-swarmer-visual --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 550 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --shim FUN_CAPTURE=522 --shim FUN_CAPTURE=528 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_swarmer_visual_verify.py analysis/raw/qa-harness/mcr13-r134-swarmer-visual/qa-io analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
ctest --preset dev -R '^mesh-payload-local-asset$' --output-on-failure
```

All runtime frames, mesh data and extracted resources remain in ignored local directories. The Original gameplay screenshot alone does not prove native parity; matched Original/native in-game captures are still needed after implementation.
