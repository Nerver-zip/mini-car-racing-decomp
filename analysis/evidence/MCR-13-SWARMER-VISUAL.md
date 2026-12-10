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

**Observed:** the selected mode-1 mesh has 33 source vertices and 46 source faces. Each of the 33 source coordinate triples matches the corresponding captured live model vertex, and all 46 source face corner counts, vertex references and RGB565-truncated source colors match the captured live object at all five sampled times. The local resource contains other model variants with identical vertex triples, so vertex matching alone does not establish the selected variant; the table lookup, entry ID and face checks are also required. At round 134 the native viewer used a temporary marker for Swarmer; lighting, model scaling, texture/face rasterization, depth ordering, other weapon variants, full-frame parity remain open. No claim of native 3D appearance is made by this trace.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r134-swarmer-visual --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 550 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --shim FUN_CAPTURE=522 --shim FUN_CAPTURE=528 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_swarmer_visual_verify.py analysis/raw/qa-harness/mcr13-r134-swarmer-visual/qa-io analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
ctest --preset dev -R '^mesh-payload-local-asset$' --output-on-failure
```

All runtime frames, mesh data and extracted resources remain in ignored local directories. The Original gameplay screenshot alone does not prove native parity; matched Original/native in-game captures are still needed after implementation.

## Original draw and orientation (round 135)

The isolated `mcr13-r135-swarmer-draw` capture uses the same pinned executable and setup, with a read-only, call-through hook at `0x4242c8` around `FUN_004137a0` (RVA `0x137a0`). It recorded the framebuffer before and after each of 12 slot-5 mesh draws at each of ticks 504 and 510, together with their prepared vertices and faces. The individual draws changed 2–19 RGB565 pixels at tick 504 and 4–18 at tick 510; overlapping draws mean these are per-call counts, not whole-frame differences. These are Original-only measurements, not a native comparison. The run reported verified hooks, race entry, exit 0 and profile restoration.

**Observed:** `FUN_00411e10`, instructions `0x411e56..0x411eac` and `0x411f3f..0x411f6f`, uses the flight direction and, for ground-following projectiles, the stored vertical ground correction to construct the yaw and pitch words. The native angle conversion agrees with all 90 angle words in the 30 captured r134 scene records. `FUN_00412190` (RVA `0x12190`), instructions `0x412302..0x412396`, stores a speed-normalized applied vertical adjustment at projectile offset `+0x20` (manager slot `+0x318`); it retains its previous value when immunity blocks downward adjustment. The native simulation agrees within 1e-7 with all 150 sampled r134 corrections. These checks cover this bounded Swarmer run only; zero-speed and other weapon and terrain cases remain unverified. At round 135 the native angle helper and correction had not yet been integrated into a native mesh draw.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r135-swarmer-draw --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_SWARMER_MESH_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_swarmer_draw_capture_verify.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io
c++ -std=c++20 -I include analysis/qa_harness/fun_swarmer_angles_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-swarmer-angles-verify
/tmp/mcr-swarmer-angles-verify analysis/raw/qa-harness/mcr13-r134-swarmer-visual/qa-io
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r135-projectile analysis/qa_harness/fun_proj_native_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
```

For the correction comparison, provide `fun_proj_compare.py` with a run directory containing a `qa-io` symlink to the r134 capture and a `manifest.json` containing `{"world":41,"weapon_id":5,"pose_tick":499,"fire_tick":500,"fire_hold_until":506,"end_tick":528}`; run it with `--native-bin /tmp/mcr-r135-projectile`, then pass the captured `fun_proj_state.bin` and generated `native_replay.csv` to `analysis/qa_harness/fun_swarmer_ground_slope_verify.py`.

## Mode-1 mesh projection (round 136)

For the same SHA-pinned executable, `FUN_00413a60` (RVA `0x13a60`) multiplies source XYZ by the prepared signed 8.8 matrix with 32-bit wrapping (`0x413b70..0x413bec`), finds minimum projected X and maximum projected Y, aligns the mode-1 left bound to an even sample, and normalizes each vertex relative to those bounds (`0x413ceb..0x413d7b`). The draw-local matrix is taken from the captured Original object, so this check does not verify native matrix composition or camera placement independently.

**Observed:** applying this operation in the new portable helper to the 24 r135 draw records reproduces all 792 prepared XYZ vertices exactly (2,376 coordinate words), and reproduces each draw's captured viewport bounds. The capture includes both render passes for each of six projectiles at each of two ticks. The headless regression also exercises a negative, odd left bound and an empty model. Face preparation, light, rasterization, draw ordering, and full Original/native images are still unverified for this mesh; at round 136 the native viewer still showed its placeholder.

```sh
cmake --build --preset dev --target mcr_vehicle_render_data
c++ -std=c++20 -I include analysis/qa_harness/fun_swarmer_mesh_projection_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-swarmer-projection-verify
/tmp/mcr-swarmer-projection-verify analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io
ctest --preset dev -R '^vehicle-render-data$' --output-on-failure
```

## Flat-face drawing and native gameplay (round 137)

`FUN_00413e40` (RVA `0x13e40`, pinned SHA-256 above) transforms signed face normals, culls backfaces unless the face flag permits them (`0x413ec1..0x413f08`), calculates depth (`0x413f0e..0x413f60`), and calculates the clamped light level and flat RGB565 word (`0x413f63..0x41406f`). All 46 r135 faces have flag zero and a negative texture selector, hence take the flat branch. Reconstructing normals from the captured source triangles matches all 1,104 face normals across the 24 draws; face visibility counts and all 612 visible depths, light levels and colors match their prepared Original records.

**Bounded Original/native draw comparison:** the native mode-1 renderer composes the captured Original base matrices with the captured scene angles, projects the mesh, sorts and rasterizes its flat faces, and resolves the two horizontal samples over each captured Original framebuffer before draw. All 24 full viewport comparisons have zero RGB565 mismatches (236 Original changed-pixel instances). This uses captured base matrices, light, geometry, screen positions and backgrounds, and no course-visibility mask; it does not prove live camera composition, scene ordering, occlusion, or full gameplay frame parity.

The native viewer now loads effect-entry 3's mesh from the local DAT and renders it at the simulated projectile pose, direction and ground-following correction in mode 1. A purchase-and-fire frontend smoke on world 41 passed and captured a gameplay frame with the mesh. That native fixture has a different pose, vehicle, mode and viewport from the Original r135 run; the two are not a matched image comparison. The viewer currently uses its existing captured A1 camera/light basis, does not interleave this model with the vehicle or other scene objects, and retains the marker fallback in mode 2 or if asset/visibility preparation fails. Shadowed or occluded mesh draws, moving cameras, other model scales and full-frame parity remain open.

```sh
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_swarmer_mesh_draw_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-swarmer-draw-verify
/tmp/mcr-swarmer-draw-verify analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io
MCR_QA_EVIDENCE_TICKS=400,404,410,416 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r137-swarmer-native --timeout 180
```

## State-aligned in-game comparison (round 138)

The native opt-in `MCR_QA_FUN_SWARMER_MATCH=1` fixture prepares model 4 at `(5.482646, -2.439214, 0)`, facing approximately pi, at native tick 399. As in the Original r135 capture, only the car pose is prepared; a garage-purchased Swarmer is fired and updated by the ordinary simulation. The single-player Capture fixture and Original two-player Deathmatch run use the same world 41 but different participant and HUD layouts. The native frontend smoke passed, including the pose and six-shot assertions.

The comparator aligns Original/native ticks 504/400 and 510/406 by all six projectile lifetimes. Across positions and directions the maximum absolute difference is `9.686e-8`; camera coordinates match after the 120-pixel vertical viewport offset. The images are direct gameplay crops: Original `(0,20,640,240)`, native `(0,120,640,340)`. The 60×40 region `(245,65,305,105)` differs in 24/2,400 RGB565 pixels at the first pair and 41/2,400 at the second; complete viewport differences are 3,362/140,800 and 3,379/140,800, including unrelated HUD and participant differences. The union of pixels changed by the six top-view Original mesh draws has 26 pixels in the first frame and 34 in the second; comparing final gameplay frames at those positions yields respectively 0 and 4 mismatches. This is not a proof that the other differences are all caused by the weapon. The second screenshot visibly includes bright and dark marks absent or different in native; their source and the four mesh-region differences require further investigation.

The PR embeds the real gameplay view and an enlarged nearest-neighbor crop, both labeled with the captured ticks. The crop is for inspection; measurements use the unscaled original RGB565 pixels. These two prepared state pairs do not establish parity for other cameras, occlusion, animation, weapons or modes.

```sh
MCR_QA_FUN_SWARMER_MATCH=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412,414 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r138-swarmer-matched --timeout 180
python3 analysis/qa_harness/fun_swarmer_gameplay_compare.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io analysis/raw/qa-harness/mcr13-r138-swarmer-matched --output analysis/raw/qa-harness/mcr13-r138-swarmer-comparison
```

## Swarmer ground shadows (round 139)

The canonical executable (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) sets the subtype-0 record shadow fields in `FUN_00411e10` at `0x411f73..0x411f9a`. The type-0 shadow traversal at `0x423dc2..0x423eb5` calls `FUN_00416f50` (RVA `0x16f50`), `FUN_004138d0` (RVA `0x138d0`) and `FUN_00413a10` (RVA `0x13a10`) before the model pass. For this captured local mesh, source bounds are `(-89,-23)..(118,24)`, its shadow-plane offset is zero, and the course flat shadow RGB565 word is `0x2924`.

The isolated `mcr13-r139-swarmer-shadow` Original run repeats the r135 prepared-pose setup and uses a read-only, call-through probe limited to slot 5 and ticks 504/510. Its manifest reports verified hooks, race entry, exit 0 and profile restoration. It recorded 24 shadow calls across two views and two ticks. The six top-view calls changed 17 pixels at tick 504 and 10 at tick 510; 13 and 10 respectively survive into the corresponding r135 gameplay frames and were missing from the r138 native frames. With the captured Original transforms, positions and pre-draw backgrounds, the native projection matches all 96 recorded corners and the flat shadow raster matches all 24 buffers (54 changed-pixel instances, 0 mismatches). This draw-level test supplies fully visible runs; other terrain visibility and lighting configurations remain unverified.

The native mode-1 viewer now draws the six Swarmer ground shadows before vehicle/projectile bodies, with course visibility and the configured shadow mode. In the same prepared gameplay comparison, the 60×40 region differences decrease from 24 to 11 pixels at Original/native 504/400 and from 41 to 31 at 510/406. The 26 Original mesh pixels still match at the first pair; 4 of 34 still differ in the second. The full 640×220 view differs at 3,349 and 3,369 pixels respectively, including layout/participant differences. This confirms the missing dark marks in these two bounded views; it does not explain the remaining bright mark or establish general visual parity. Mode 2 and other weapon shadow models remain open.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r139-swarmer-shadow --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_SWARMER_SHADOW_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_swarmer_shadow_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-swarmer-shadow-verify
/tmp/mcr-swarmer-shadow-verify analysis/raw/qa-harness/mcr13-r139-swarmer-shadow/qa-io/fun_swarmer_shadow_pixels.bin
MCR_QA_FUN_SWARMER_MATCH=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412,414 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r139-swarmer-native --timeout 180
python3 analysis/qa_harness/fun_swarmer_gameplay_compare.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io analysis/raw/qa-harness/mcr13-r139-swarmer-native --output analysis/raw/qa-harness/mcr13-r139-swarmer-comparison
```

## Projectile smoke trails (round 140–145)

On the pinned executable, `FUN_00411390` allocates an emitter with `FUN_00412fd0` at `0x4116bf..0x4116dc` when weapon definition byte `+0x08` is nonnegative. `FUN_004117c0` calls `FUN_00412e50` and `FUN_00413060` at `0x411a08..0x411a54` for each surviving projectile after movement. The six Swarmer shots have emitter IDs 8–13 in the two-participant Original run and definition smoke kind 3. `FUN_00412f50` initializes 80 emitter slots; `FUN_00412fd0` scans from the participant-reserved range. `FUN_00413220` decrements each live puff's lifetime and advances the shared three-phase cursor gate. In this capture, projectile emission precedes that aging pass.

The isolated r140 run used the r135 prepared pose, verified hooks, entered the race, exited 0 and restored the profile. The call-through crop probe at `FUN_0043a090` (RVA `0x3a090`) shows that five separate smoke quads successively brighten pixel `(272,82)` from RGB565 `0x52ab` to `0xc658` at tick 510. Thus the bright mark in the r139 screenshot is an Original trail, not an inferred projectile shape. The r141 run captures the 80-slot smoke pool at ticks 495–520 under the same isolated setup. Both runs keep raw data ignored.

The native local-projectile path now allocates dynamic smoke emitters, feeds surviving projectile positions and normalized directions into the shared smoke pool, retains fading trails after projectile removal, and draws type-0 projectile meshes after the smoke pass. The native smoke clock is advanced once in this QA fixture only to match the Original's recorded phase; the fixture still uses normal weapon firing and projectile updates. Across Original/native ticks 504/400 and 510/406, all 24 visible puff records match position exactly and match lifetime, sequence, layer, kind and quantized direction. Original emitter IDs 8–13 correspond to native IDs 4–9 because the Original fixture reserves wheel emitters for two players and the native fixture reserves them for one.

In state-aligned gameplay, the 60×40 projectile region has 11/2,400 RGB565 mismatches at 504/400 and 14/2,400 at 510/406 (before the trail: 11 and 31). Full viewports differ at 3,349/140,800 and 3,352/140,800 pixels, including participant and HUD differences. The comparison does not establish full-scene or general trail parity. Other weapons with statically identified trails use the same local path but have not been compared dynamically; hosted participants, simultaneous emitters, collisions and expiry, alternative views, scene ordering with other object types, and allocator exhaustion remain open. Mode 2 Swarmer mesh rendering remains a marker.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r141-swarmer-trails --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_SWARMER_SMOKE_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_swarmer_smoke_pixels_verify.py analysis/raw/qa-harness/mcr13-r141-swarmer-trails/qa-io/fun_swarmer_smoke_pixels.bin
MCR_QA_FUN_SWARMER_MATCH=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412,414 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r145-swarmer-native --timeout 180
python3 analysis/qa_harness/fun_swarmer_smoke_compare.py analysis/raw/qa-harness/mcr13-r141-swarmer-trails/qa-io/fun_swarmer_smoke_pool.bin analysis/raw/qa-harness/mcr13-r145-swarmer-native
python3 analysis/qa_harness/fun_swarmer_gameplay_compare.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io analysis/raw/qa-harness/mcr13-r145-swarmer-native --output analysis/raw/qa-harness/mcr13-r145-swarmer-comparison
```

## Car flat-color correction and residual attribution (round 146)

The two r145 gameplay regions differed at the same 11 car pixels; the second also differed at three projectile pixels. A read-only probe around `FUN_004137a0` at `0x4242c8` captured the actual model-4 car's pre/post framebuffer in the isolated `mcr13-r146-swarmer-car` Original run. The runner reports verified hooks, race entry, exit 0 and profile restoration. At both sampled ticks, all 11 persistent region differences are pixels changed by the Original car draw and preserved in its final frame. They are not missing projectile pixels.

The pinned executable's driver resource loader `FUN_0041dd00` supplies model 4 texture mask `0x9` and the single RGB key `0xc8c8c8` to `FUN_00417ae0` via `FUN_00424f20` (`0x41e121..0x41e14d`, `0x41e2eb..0x41e303`, `0x41e3b9..0x41e3c2`, `0x41e479..0x41e4b5`). `FUN_00417ae0` accumulates palette components for selected texture samples (`0x417dea..0x417e6b`), divides by sample count (`0x417e84..0x417eb0`), and replaces matching face colors (`0x417eb2..0x417f12`) before `FUN_00415550` converts channels to the target format. For locally extracted canonical DAT resource 305, textures 0 and 3 average to RGB `(155,136,111)` and replace `(200,200,200)`. Applying this rule reproduces all RGB565 channel values of the 132 Original model-4 body faces at tick 510. The native race loader previously retained the source key; it now applies the model-4 replacement. The rule and other model/variant mappings are not yet dynamically verified outside this case.

With that correction, the same Original/native gameplay comparisons have **0/2,400** differing RGB565 pixels in the first 60×40 region and **3/2,400** in the second. Full 640×220 viewports still differ in 3,321 and 3,324 pixels, including different participant and HUD content; the three remaining region pixels are projectile pixels and remain under investigation. The attached comparisons are actual gameplay crops, with prepared poses and separately aligned smoke-gate phase, not full-frame or general parity claims.

Separately, a native smoke compositor replay of the first ten consecutive Original tick-510 smoke draws (five emitters) matches every pixel in the captured 80×50 crop, including all 23 changed pixels. It uses Original puff states and initial background, local canonical course visibility and the pinned executable noise table. The next captured smoke call starts from a different framebuffer state; its ordering and the three residual projectile pixels remain unresolved. The Original instruction path places its smoke-list traversal before the model-list traversal, so framebuffer differences alone must not be used to infer a different global pass order.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r146-swarmer-car --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_CAR_MESH_PIXELS=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_swarmer_car_attribution.py analysis/raw/qa-harness/mcr13-r146-swarmer-car/qa-io/fun_car_mesh_pixels.bin analysis/raw/qa-harness/mcr13-r145-swarmer-comparison
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_car_face_color_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-car-face-color-verify
/tmp/mcr-car-face-color-verify analysis/raw/qa-harness/mcr13-r146-swarmer-car/dat305.bin analysis/raw/qa-harness/mcr13-r146-swarmer-car/qa-io/scene_frame_000510_0_0.bin
c++ -std=c++20 -O2 -I include analysis/qa_harness/fun_swarmer_smoke_raster_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-swarmer-smoke-raster-verify
/tmp/mcr-swarmer-smoke-raster-verify analysis/raw/qa-harness/mcr13-r141-swarmer-trails/qa-io/fun_swarmer_smoke_pool.bin analysis/raw/qa-harness/mcr13-r141-swarmer-trails/qa-io/fun_swarmer_smoke_pixels.bin analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/dat41.bin original/asphalt-duell/AsphaltDuell.exe
MCR_QA_FUN_SWARMER_MATCH=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412,414 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r146-swarmer-native --timeout 180
python3 analysis/qa_harness/fun_swarmer_gameplay_compare.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io analysis/raw/qa-harness/mcr13-r146-swarmer-native --output analysis/raw/qa-harness/mcr13-r146-swarmer-comparison
```

The DAT-305 resource for the asset verifier is extracted locally from the hash-pinned archive's index entry 305 into the ignored r146 directory; the DAT-41 input similarly comes from entry 41. Do not commit these resources or screenshots.

## Scene ordering trace (round 147)

An isolated call-through trace at tick 510 records draw order, framebuffer identity and RGB565 values at the three residual coordinates. In the first view, five pairs of smoke calls precede six projectile mesh calls and the car mesh call. Another pair of smoke calls then uses the same framebuffer; its first call changes `(268,82)` from `0x2124` to `0x2144` and `(269,82)` and `(270,82)` from `0x2985` to `0x29a5`. Those are exactly the three final Original/native differences in the r146 crop. A second view uses a distinct framebuffer. This establishes the later smoke call on the same framebuffer, but does not identify its scene invocation or owner. Multiple scene submissions sharing a framebuffer remain possible, so it does not establish an interleaved object ordering or contradict the static per-invocation pass order. The caller and ownership must be reconstructed before changing native rendering.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r147-swarmer-order --drivers 2 --buy weapon:7 --model 4 --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --end-tick 520 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_SWARMER_ORDER_TRACE=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --keep-frames --iso /mnt/asphalt
```

The run reports verified hooks, race entry, exit 0 and profile restoration. Each ignored `fun_swarmer_order.bin` record consists of seven little-endian 32-bit words: tick, event (smoke before/after 1/2, projectile mesh before/after 3/4, car mesh before/after 5/6), framebuffer pointer, object pointer, and the three pixel values.

## Sorted smoke path and sort position (round 148)

Static analysis of pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` resolves the two possible smoke paths. `FUN_00411390` passes sort flag 1 to `FUN_00412fd0` at `0x4116c7..0x4116cb`. `FUN_00420e80` copies the emitter flag into its type-2 scene record at `0x420f3d..0x420f4a`; `FUN_00424610` routes flagged records into its depth-sorted list at `0x4246de..0x424738`. `FUN_00423c50` draws those type-2 records through `FUN_00439eb0` at `0x42437c..0x4243c4`, distinct from the unsorted smoke-list call at `0x4240f6`.

The r148 call-through trace explicitly identifies the sorted call site. Its first view records five sorted smoke calls, six projectile model calls, the car call, then a sixth sorted smoke call that changes the same three residual RGB565 values. The shim log confirms verified hooks, race entry and clean QA session completion, and the target tick-510 output is present. The supervising capture process exited 143 before writing a completion manifest; after confirming no Wine or Xvfb process remained, the pre-run profile was restored from its backup and its SHA-256 verified. This is a useful call-site observation, but is not reported as a fully completed runner capture.

`FUN_00413220` initializes a live-puff counter once at `0x41322d`, clears each active emitter's position at `0x413264..0x413280`, sums live float32 puff coordinates at `0x413290..0x4132a5`, increments the counter at `0x4132c4`, and divides that emitter's sum by the cumulative counter at `0x4132dd..0x4132f3`. The counter is not reset for each emitter. Comparing all 102 active-emitter records in the verified r141 smoke-pool capture produces zero bitwise position mismatches. Native exposes this calculation for its current puff pool and has an asset-free regression for the shared divisor; the r149 viewer uses it for projectile smoke ordering. The r141 fixture does not exercise all puff flags or emitter lifecycles.

```sh
python3 analysis/qa_harness/fun_smoke_sort_positions_verify.py analysis/raw/qa-harness/mcr13-r141-swarmer-trails/qa-io/fun_swarmer_smoke_pool.bin
ctest --preset dev -R '^original-physics$' --output-on-failure
```

## Sorted projectile trails in gameplay (round 149)

The native viewer now projects the recovered emitter sort positions, orders dynamic projectile smoke with type-0 projectile meshes, and places both relative to the local car. The unsorted wheel-smoke pass remains separate. At the two prepared Original/native state-aligned tick pairs 504/400 and 510/406, the 60×40 projectile regions now both have **0/2,400** RGB565 differences. The complete 640×220 views still differ by 3,321/140,800 pixels each, including participant and HUD differences. This is a bounded visual result, not full-frame or general combat parity. Other scene objects, sprite/quad interleaving, equal-depth ties, hosted participants, smoke rise flags and alternate views remain unverified.

```sh
MCR_QA_FUN_SWARMER_MATCH=1 MCR_QA_EVIDENCE_TICKS=400,402,404,406,408,410,412,414 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r149-swarmer-native --timeout 180
python3 analysis/qa_harness/fun_swarmer_gameplay_compare.py analysis/raw/qa-harness/mcr13-r135-swarmer-draw/qa-io analysis/raw/qa-harness/mcr13-r149-swarmer-native --output analysis/raw/qa-harness/mcr13-r149-swarmer-comparison
```
