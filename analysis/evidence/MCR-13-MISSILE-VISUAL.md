---
title: "Missile projectile visual evidence"
summary: "Original purchased Missile model, isolated raster comparisons, and prepared gameplay comparisons."
category: evidence
status: current
tags:
  - combat
  - rendering
  - missile
---

# Missile projectile visual evidence

## Original model and isolated draws (rounds 151–152)

The completed isolated `mcr13-r151-missile-visual` run used the canonical AsphaltDuell.exe SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, world 41, model 0, and a garage-purchased Missile (`weapon:3`, runtime weapon ID 3). The shooter pose was prepared; firing and the projectile used the ordinary game path. The runner reports verified hooks, race entry, exit 0 and restored profile. One active shot appears at each sampled tick 504, 510 and 516; the target later loses 40 health at tick 531. The manager's descriptor selects subtype 0, scene object slot 3, and the scene records identify the same model. The live model's 33 vertices, 46 face corner counts, vertex references and RGB565 channel values match resource 357 entry 1 at all three ticks. The entry's header at byte 1970 specifies scale float32 1.4; its mode-0 payload starts at byte 1978. The locally extracted resource's SHA-256 is `f13921ed754ef63c8d70a653c22ddca132750e3857b259a31349f0dd4168e929`. The entry is distinguished by its face colors: other entries have the same vertex triples.

The pinned executable's `FUN_00411e10` (RVA `0x11e10`) routes subtype-0 projectiles at `0x411e56..0x411f9e`, while `FUN_00424ca0` (RVA `0x24ca0`) reads each resource entry's type and scale at `0x424ce4..0x424d3b`. In the completed `mcr13-r152-missile-draw` run, a read-only call-through probe at `0x4242c8` captures two views at each of ticks 504 and 510. The runner reports verified hooks, race entry, exit 0 and restored profile. Reconstructing the 1.4-scaled view basis and captured scene angles, native mode-1 projection, face preparation and rasterization match all four captured Original draws: 396 projected coordinate words, 100 visible faces and all 180 changed-pixel instances have zero mismatches. The isolated comparison uses Original underlays, screen positions, geometry, light and no course visibility mask; it does not establish general scene parity.

## Prepared in-game comparison (round 152)

The native mode-1 viewer loads entry 1 locally and draws its faces and shadow at the simulated missile pose. `MCR_QA_FUN_MISSILE_MATCH=1` prepares the same shooter pose and aligns the smoke gate; weapon purchase, firing and updates remain on the normal native path. In the Original/native pairs 504/400 and 510/406, camera coordinates align after the viewport offset, the single shot's lifetime and six float32 position/direction values match, and its captured Original mesh changes 45 pixels in each frame. All those pixels and the 60×40 region around the missile match in RGB565 (0/2,400 mismatches in each pair). Each full 640×220 viewport still differs in 3,321/140,800 pixels, including the Original's second participant and HUD. The evidence is limited to two prepared moments on one course; terrain, other angles, mode 2, hits, other missile variants and full scene ordering remain open.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r151-missile-visual --drivers 2 --buy weapon:3 --model 0 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 530 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_missile_visual_verify.py analysis/raw/qa-harness/mcr13-r151-missile-visual/qa-io analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r152-missile-draw --drivers 2 --buy weapon:3 --model 0 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_MISSILE_MESH_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_missile_mesh_draw_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-missile-draw-verify
/tmp/mcr-missile-draw-verify analysis/raw/qa-harness/mcr13-r152-missile-draw/qa-io
MCR_QA_FUN_MISSILE_MATCH=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --missile-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r152-missile-native --timeout 180
python3 analysis/qa_harness/fun_missile_gameplay_compare.py analysis/raw/qa-harness/mcr13-r152-missile-draw/qa-io analysis/raw/qa-harness/mcr13-r152-missile-native --output analysis/raw/qa-harness/mcr13-r152-missile-comparison
```

All extracted resources, runtime traces and screenshots remain in ignored local directories.

## Homing missile and smoke projection (rounds 153–155)

The completed isolated `mcr13-r153-homing-draw` run used the pinned executable, world 41, model 4 and purchased Homing (`weapon:8`, runtime ID 1). The prepared shooter fires normally; hooks, race entry, clean exit and profile restoration are verified. At ticks 504, 510 and 516, the manager descriptor selects subtype 0 and scene slot 2. That live object's 33 vertices, 46 face corner counts, references and RGB565 color channels match resource 357 entry 0, whose header at offset 0 specifies scale float32 1.4 and mode-0 payload starts at offset 8. Entry 0 shares vertex triples with the Missile model but has different face colors. Four call-through original mesh draws at ticks 504 and 510 match the native mode-1 reconstruction on all 396 projected coordinate words, 102 visible faces and 166 changed-pixel instances, with Original backgrounds, light and scene inputs; this is an isolated draw comparison.

The first native Homing comparison had zero mismatches in the first 60×40 region and three in the second. The completed `mcr13-r154-homing-smoke` Original run captured the smoke pool and call-through draw crops under the same prepared conditions, with verified hooks, race entry, exit 0 and restored profile. At tick 510, the three Original and native puff positions, lifetimes, sequence numbers, layers, kinds and quantized directions match. Replaying the two Original smoke calls on their captured underlay using native smoke geometry produced exactly three differing pixels, so the problem is reproduced without the vehicle mesh or native scene ordering.

On the pinned executable, `FUN_00439d10` (RVA `0x39d10`) multiplies and accumulates the x, z and y terms on x87 at `0x439d6e..0x439d8e`, stores the resulting float, then applies camera offsets at `0x439db5..0x439dd4`. The prior native path rounded each float multiplication/addition separately. Native now accumulates those terms in double precision in the observed order before its float store; double is not a general guarantee of x87 extended-precision equality. The captured Homing smoke crop now has 0 mismatches across 29 changed Original pixels; the earlier five-emitter Swarmer smoke replay remains exact across its captured 23 changed pixels. A headless cancellation case checks the accumulation order.

In the recaptured native gameplay, Original/native pairs 504/400 and 510/406 each have 0/2,400 RGB565 differences in the 60×40 region and 0 mismatches among the Original mesh's 45 and 38 changed pixels. Original has a second participant and native does not; the projectile positions and lifetimes match in the samples, while the maximum direction-component difference is `1.12697397e-6`. Full 640×220 viewports differ in 3,321/140,800 pixels in each pair. Other targets, turning shots, camera modes, occlusion and full-scene parity remain unverified. The r155 Swarmer prepared gameplay regions also remain exact at both sampled moments.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r153-homing-draw --drivers 2 --buy weapon:8 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_MISSILE_MESH_PIXELS=2 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_homing_visual_verify.py analysis/raw/qa-harness/mcr13-r153-homing-draw/qa-io analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_homing_mesh_draw_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-homing-draw-verify
/tmp/mcr-homing-draw-verify analysis/raw/qa-harness/mcr13-r153-homing-draw/qa-io
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r154-homing-smoke --drivers 2 --buy weapon:8 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_MISSILE_MESH_PIXELS=2 --shim FUN_SWARMER_SMOKE_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_homing_smoke_raster_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-homing-smoke-verify
/tmp/mcr-homing-smoke-verify analysis/raw/qa-harness/mcr13-r154-homing-smoke/qa-io/fun_swarmer_smoke_pool.bin analysis/raw/qa-harness/mcr13-r154-homing-smoke/qa-io/fun_swarmer_smoke_pixels.bin analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/dat41.bin original/asphalt-duell/AsphaltDuell.exe
MCR_QA_FUN_HOMING_MATCH=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --homing-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r155-homing-native --timeout 180
python3 analysis/qa_harness/fun_homing_gameplay_compare.py analysis/raw/qa-harness/mcr13-r153-homing-draw/qa-io analysis/raw/qa-harness/mcr13-r155-homing-native --output analysis/raw/qa-harness/mcr13-r155-homing-comparison
```

## EMP missile model and gameplay (round 156)

The completed isolated `mcr13-r156-emp-missile-draw` run used the hash-pinned Original, world 41, model 4 and a purchased EMP-Missile (`weapon:6`, runtime ID 6). The shooter pose was prepared at tick 499; purchase, firing and projectile movement followed the normal Original path. The runner reports verified hooks, race entry, exit 0 and restored profile. Its manager descriptor selects subtype 0, scene slot 4. At ticks 504, 510 and 516, the live model's 33 vertex triples and all 46 face corner counts, vertex references and RGB565 colors match resource 357 entry 2. This entry has a float32 scale of 1.4, a header at byte 3940, and a mode-1 payload beginning at byte 3948. Its local resource hash is recorded above; vertices alone do not distinguish the three missile entries.

The read-only call-through probe captured four draws across two views at ticks 504/510. With captured scene inputs and backgrounds, the native mode-1 mesh reconstruction matches all 396 projected coordinate words, 102 visible faces and 166 changed-pixel instances, with zero framebuffer mismatches. This isolated check does not establish other camera or visibility behavior.

The native viewer now selects entry 2 for EMP-Missile ID 6 and uses its captured scale in the existing mesh and shadow paths. A native fixture purchased the same weapon and prepared the same model-4 pose. Original/native pairs 504/400 and 510/406 have matching projectile positions, directions and lifetimes; each 60×40 region has 0/2,400 RGB565 mismatches. The 45 and 38 pixels changed by the Original mesh in the two top-view draws also match the native final frames. Each complete 640×220 viewport differs by 3,321/140,800 pixels, including participant and HUD differences. This compares two prepared in-flight moments, not EMP impact animation, all trajectories, alternate view modes or full-scene parity.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r156-emp-missile-draw --drivers 2 --buy weapon:6 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_MISSILE_MESH_PIXELS=3 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_emp_missile_visual_verify.py analysis/raw/qa-harness/mcr13-r156-emp-missile-draw/qa-io analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_emp_missile_mesh_draw_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-emp-missile-draw-verify
/tmp/mcr-emp-missile-draw-verify analysis/raw/qa-harness/mcr13-r156-emp-missile-draw/qa-io
MCR_QA_FUN_EMP_MISSILE_MATCH=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --missile-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r156-emp-missile-native --timeout 180
python3 analysis/qa_harness/fun_emp_missile_gameplay_compare.py analysis/raw/qa-harness/mcr13-r156-emp-missile-draw/qa-io analysis/raw/qa-harness/mcr13-r156-emp-missile-native --output analysis/raw/qa-harness/mcr13-r156-emp-missile-comparison
```
