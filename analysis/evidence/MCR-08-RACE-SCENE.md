---
title: "MCR-08 Race Scene Evidence"
summary: "Evidence and implementation boundaries for composing the original course raster with reconstructed vehicles."
category: evidence
status: current
tags:
  - mcr-08
  - rendering
  - race-scene
---

# MCR-08 race scene evidence

## Baseline and plan

MCR-08 starts at merged MCR-07 main `f58e8b031dd26bf93c7b9218656c6d34f55f2c71`.
The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
the DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Both local files matched on 2026-11-10. The existing vehicle and course
viewers own separate windows and GL contexts; the course raster and vehicle
render data are already portable shared components. Neither viewer's camera
establishes the original race transform.

The integration plan is to trace the A1 scene submission and its view state,
compose the existing RGB565 raster and vehicle data in one native context,
then validate a captured pose before generalizing selection and documenting
the fidelity boundary. A diagnostic transform must remain identified as such
until the original relationship is evidenced. The heightfield viewer's
inferred registration is not an input to this scene.

## Baseline observations

The three existing background-only comparisons were rerun on 2026-11-10:
resource 0 at `(5143,1925)`, resource 1 at `(5751,2261)`, and resource 2 at
`(5914,1463)` each matched 294,400/294,400 RGB565 words. The commands and
original capture provenance are in [MCR-07 course evidence](MCR-07-COURSE-WORLD.md#prefix-destination-correction-2026-11-10).
These comparisons do not include vehicles or HUD.

In A1 run `20261107T202932Z-3354340`, the pre-generic scene snapshot at VA
`0x421880` contains one type-0 vehicle-compatible record and no type 1–4
records. Its target is 640 words wide. The saved 44-byte record contains a
pointer to the vehicle renderer and a pointer to another structure; it does
not capture the pointed-to pose or camera matrix. The original scene order and
the scope of this observation are documented in the
[MCR-07 snapshot](MCR-07-COURSE-WORLD.md#a1-generic-scene-array-snapshot-2026-11-07).
The screenshot and the breakpoint snapshot are not proven to be the same frame.

That 2026-11-07 snapshot did not capture the pointed-to pose or camera matrix.
A later same-frame capture below records the queue source point, scene-view
matrix/offsets, projected queue output, and scene-call camera arguments
together. It does not recover a vehicle body origin or a transform from that
point to the reconstructed body geometry.

## Projected queue record

**Observed:** in the pinned executable, `FUN_00423a20` (RVA `0x23a20`)
iterates type-0 records at scene `+0xa54`, using the count at `+0xdedc` and
stride `0x2c`; VA `0x423a3d` calls `FUN_00423910` (RVA `0x23910`) on each
record. At VAs `0x423918`–`0x423983` that helper loads XYZ through the
pointer at record `+0`, combines them with scene matrix fields
`+0x1ac10..+0x1ac2c` and offsets `+0x1ac90/+0x1ac94`, and calls
`FUN_00451f30`. VAs `0x4239c3`–`0x423a13` clamp the first two results to
`[-32767,32767]` and store signed 16-bit words at record `+4/+6`.
The saved record from the above run contains `(5463,2155)` in those words;
these are transformed outputs, not a captured source pose. The bytes are
retained at the path and digest given in the MCR-07 snapshot.

In the same-frame capture below, scene-call camera arguments `(5143,1925)` and
projected queue outputs `(5463,2155)` differ by `(320,230)`, the center of the
640×460 target. This arithmetic relation is directly observed within one
capture. It does not establish that the projected point is the vehicle body
origin or recover the body transform.

Earlier bounded attempts `20261110T212711Z-71480`,
`20261110T213358Z-73109`, and `20261110T213912Z-75095` failed to capture the
complete queue input and matrix: the first hit a GDB internal assertion, the
second timed out before the breakpoint, and the third rejected a generated
debugger expression after reaching the call. These failures preceded the
successful same-frame capture documented below; none supplied evidence for a
scene transform on its own. Each passed its isolated smoke and canonical hash
gates.

The native A1 diagnostic capture and the original A1 screenshot from
`20261107T202932Z-3354340` were placed side by side under ignored
`analysis/raw/mcr08-race-scene/a1-original-native-unmatched.png`. They do not
share a captured frame or camera: the native vehicle is much larger and
appears to float. This comparison identifies a discrepancy; it is not a
vehicle pixel, pose, silhouette, or frame-parity measurement.

## Bounded affine queue projection helper

The flagged A1 type-0 node participates in two traversals of the sorted list
in `FUN_00423c50`. Static x86 shows the first traversal calls
`FUN_004138d0` and `FUN_00413a10`; the latter sends a cached four-point bounds
quad at renderer `+0xcc` to `FUN_00417050`, not the full vehicle mesh.
`FUN_00417830` constructs the four records at renderer `+0x5c..+0xb0` and
the pointer list at `+0xcc` (VAs `0x4178fe`–`0x41791e`). The later traversal
can call `FUN_00413700` at VA `0x424273` on the mesh at renderer
`+0x40/+0x48`, followed by `FUN_004137a0` at `0x4242c8` when visible. The
same-frame queue capture in run `20261110T214638Z-76879` did not stop at either
body call. A separate initial-course B1/B2 capture below observes the first
visible mesh's projected records and the pre-`FUN_004137a0` call state. Those
separate runs do not establish that the queue source point is the body origin
or link the body matrices to the tile-camera transform in one frame.

The pinned executable (`AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) was
disassembled at VA `0x423910` (RVA `0x23910`) and VA `0x451f30` (RVA
`0x51f30`). The instruction stream at `0x42391c`–`0x42394c` computes screen X
in this order: `z*m[+0x1ac18]`, add `y*m[+0x1ac14]`, add
`x*m[+0x1ac10]`, subtract `+0x1ac90`, add `+0x1ac1c`, then add `0.5` and
call the conversion helper. Screen Y at `0x423951`–`0x423983` computes
`z*m[+0x1ac28] + y*m[+0x1ac24] + x*m[+0x1ac20] + m[+0x1ac2c]`, then uses
`FSUBR [+0x1ac94]` and adds `0.5`. Depth at `0x423988`–`0x4239c1` reuses that
vertical dot product, multiplies it by `256.0`, adds `0.5`, converts, then
negates EAX. The constants are read from the pinned image: VA `0x45c1c0`
contains bytes `00 00 00 3f` (`0.5f`) and VA `0x45c620` contains `00 00 80 43`
(`256.0f`). The first two converted results are clamped to `[-32767,32767]`
and stored as signed 16-bit values at record `+4/+6`; the negated depth is
stored at `+8` as signed 32-bit. The equations and field references are also
consistent with Ghidra Evidence `ev_f37c75dc7bcaee49ca7e17fb9839a92cc5518125da7cfa9554a51d205cfdbc96`.

`FUN_00451f30` saves the incoming x87 control word, ORs `0x0c` into AH (RC
bits set to truncate toward zero), executes `FISTP QWORD`, restores the saved
word, and returns EAX/EDX. Thus its conversion truncates toward zero; it does
not itself add the `0.5` bias. A separate sample recorded control word
`0x027f` at entry to `FUN_00406bf0` (53-bit precision, nearest), but the active
race projection call's precision mode has not been sampled directly.

The graphics-free helper
`project_affine_queue_point_bounded` in
`include/mcr/render/scene_state.hpp` and `src/render/scene_state.cpp` models
the affine expression order and integer outputs for finite float inputs when
the host uses IEEE binary64 round-to-nearest and each biased X, Y, and depth
conversion truncates within signed 32-bit range. It reports unsupported
rounding/precision modes and out-of-domain conversions rather than claiming
the original helper's qword-overflow behavior or full routine compatibility.
Tests cover positive and negative biased truncation, both screen clamps,
depth scaling/sign, non-finite values, and bounded-conversion rejection in
`tests/render/scene_state_test.cpp`. This helper accepts caller-supplied matrix values;
the captured A1 queue point and view inputs below validate one invocation. It
does not establish a body pose or a complete original/native scene comparison.

## Same-frame A1 numeric projection replay

The bounded isolated run `20261110T214638Z-76879` stopped at the scene
submission boundary VA `0x421880`. Its `map-call-entry.log` records, within the
same debugger stop, scene-call arguments with target width `640` and camera
arguments `(5143,1925)`, the eight scene-view matrix words and two offset
words, and the type-0 source XYZ plus projected output. The log SHA-256 is
`4ebb52ec67e4fd78e9d00c8699def24bb57a217b9924fbb28396eb959b5cf5ee`.
The canonical executable and DAT hashes were checked both before and after
the isolated run and match the pinned identities at the top of this report.

The observed source point's binary32 words are
`bcaff294,c022b256,00000000`, corresponding to the captured values
`(-0.021477974951267242,-2.5421347618103027,0)`. The scene-view matrix words,
in memory order from `+0x1ac10` through `+0x1ac2c`, are
`43471f0c,43471f0c,00000000,00000000,c28834fc,428834fc,43844f08,00000000`.
The offset words from `+0x1ac90/+0x1ac94` are
`c5baad1b,44f7f66b`. The matrix artifact SHA-256 is
`178f068870b2278721f255bc365487d9432e13a1d636b169c419e23e9d46330d`; the
offset artifact SHA-256 is
`be7b4898bcac3b32628dd06286655a28391030d803c597aca57c86f439c613e2`.
The captured type-0 record artifact SHA-256 is
`c9b09acd7796e0cce3c07bf98970db4a50cbad55cc76a5c41b221e4c0731f85e`.
The observed projected queue result is X/Y `(5463,2155)` and depth `43945`.

`A1ObservedQueueProjectionFixture` stores only the course/capture metadata,
camera arguments, binary32 source/matrix/offset values as integer bit patterns,
and projected result. `tests/render/scene_state_test.cpp` checks that every bit
pattern round-trips unchanged and that
`project_affine_queue_point_bounded` reproduces `(5463,2155,43945)` for those
inputs. This is a numeric replay of one queue-point projection. The source
point must not be treated as the car's body origin. The separate body capture
below records projected geometry, but it does not establish whole-frame
vehicle placement or native pixel parity.

## A1 body and wheel integration

The body capture below supplies the matrix, raw and projected records for
one stationary A1 vehicle. The shared mode-1 projector reproduces all 198
captured records: 134 body vertices and four 16-vertex wheel groups. The
hash-gated `native-race-projection-local-capture` test compares normalized X,
signed projected Y, depth and group markers and verifies native bounds
`(-70,-28,170,36)` before viewport placement and `(285,202,170,36)` after
the observed `(320,230)` placement. The DAT and both local capture files are
hash checked; a missing file skips the test. This is one zero-angle state,
not evidence for arbitrary live wheel poses or other vehicles' cameras.

`mcr_race_viewer` composes the original RGB565 tile raster with that projection
and the existing reconstructed vehicle material/scanline path. The A1 native
capture `analysis/raw/mcr08-race-scene/a1-mode1-full-vehicle-latest.png` and
the original run `20261110T223240Z-89518/screen.png` show comparable stationary
road positions, but their display captures are not frame-locked. The original
projected rectangle is `(285,202)..(370,238)` and the native projection
reproduces it; that bounds comparison does not establish silhouette or pixel
parity. The renderer uses an inferred projected-winding visibility rule and
face-level depth ordering; exact original normal/flag handling, lighting,
occlusion and full-frame parity remain open. Other vehicles and tracks use the
same A1 view as a diagnostic, with their original camera/pose unverified.

### Display transfer correction

The first native comparison applied an additional linear-to-sRGB framebuffer
conversion to values that already represented the RGB565 display colors. At
background pixel `(100,300)`, the decoded RGB565 word `0x528a` and original
screenshot expand to approximately `(82,81,82)`, while the earlier native
capture displayed `(154,153,154)`. Explicitly disabling
`GL_FRAMEBUFFER_SRGB` in the native vehicle and track renderers restores the
captured native pixel to `(82,81,82)` without changing the RGB565 compositor.
In the 640×460 native capture, outside the vehicle rectangle, 203,487 of
291,340 RGB pixels equal bit-replicated RGB565 expansion exactly; every
channel is within one level. Expansion and display quantization account for
the stated tolerance. The original and native full-frame screenshots remain
separate captures, so this does not establish full-frame or vehicle parity.
The updated local comparison panels are
`analysis/raw/mcr08-race-scene/a1-original-native-display-fixed.png` and
`analysis/raw/mcr08-race-scene/a1-vehicle-display-fixed.png`. The native
renderer smoke tests now include an RGB565 midtone in both direct and
scanline presentation, and the track renderer tests its raster presentation.

The final local comparison panels are
`analysis/raw/mcr08-race-scene/a1-original-native-comparison.png` and
`analysis/raw/mcr08-race-scene/a1-vehicle-crop-comparison.png`. Both label the
original screenshot and the native result; they retain the timing limitation
above. That earlier native capture was visibly brighter before the display
transfer correction described above. In addition to the projection
comparison, all eight model rows at variant 8 and courses A2 and G5 were
captured with Xvfb/Mesa. An isolated keyboard run changed model and course,
changed the diagnostic culling mode, and reset to A1/model 2 and the normal
projection mode before exiting cleanly. These are load and interaction checks,
not original-state verification for the other selections.

The final local checks on 2026-11-10 were `cmake --preset dev && cmake --build
--preset dev && ctest --preset dev --output-on-failure` (32/32), the same
commands for `core` (29/29), `python3 analysis/scripts/check_docs.py`,
`git diff --check`, and `python3 -m unittest tests/test_mcr08_gdb_snapshot.py
tests/test_mcr06_race_visibility.py` (21 tests). A1, A2 and A3 background
comparisons each matched 294,400/294,400 RGB565 pixels using the commands in
the MCR-07 evidence. An AddressSanitizer renderer smoke and a 1280×800 native
capture passed with leak detection disabled; they do not establish leak freedom.

## A1 projected-body B1/B2 capture (2026-11-10)

**Observed:** after the GDB command ordering was corrected, the bounded run
`20261110T223240Z-89518` reached both body breakpoints in the pinned
executable. The repository and mounted executable SHA-256 values were
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; the
repository and mounted `datfile.dat` SHA-256 values were
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
isolated headless smoke passed before launch. Exact commands were:

```sh
analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course initial \
  --trace-map-call-entry --trace-projected-body \
  --map-call-entry-after-runner-second 118
python3 -m unittest tests/test_mcr08_gdb_snapshot.py tests/test_mcr06_race_visibility.py
```

The smoke passed and printed matching repository/mounted EXE and DAT hashes.
The targeted probe/generator tests passed, 21 tests total. The full probe
report is retained at
`analysis/raw/runtime-traces/mcr03/followup/20261110T223240Z-89518/runtime-race-renderer-visibility-probe.json`.
Its projected-body status is `captured`, `visible=true`,
`face_call_status=captured`. The GDB log at
`analysis/raw/runtime-traces/mcr03/followup/20261110T223240Z-89518/map-call-entry.log`
has SHA-256
`34da54146321d134c818f2dec419bdd763b8ac2572cceb740db020f86cbfff6f`.

The static basis is the pinned-build Ghidra analysis of `FUN_00413700` (RVA
`0x13700`, pseudocode Evidence
`ev_348719ad41b028be4dc64836b21608063a8714d57826d415cb0ea2d4a09e30e2`,
updated pseudocode Evidence
`ev_796bf19cd1405eaba423949d9735f6e1f84881613ab434eddb05cc99244b479f`, and
assembly Evidence
`ev_56c36ddf5b9368ee7eefe3b729fcee215b977682e60b2d490d2e5cc4c5b88d0d`) and
`FUN_004137a0` (RVA `0x137a0`, Evidence
`ev_41e6790e25c3d7ece81405a1c68511b861baaa292d201abafa26c69844193f19`),
as detailed in [MCR-06 vehicle appearance evidence](MCR-06-VEHICLE-APPEARANCE.md).
In `FUN_00423c50` (RVA `0x23c50`), the B1 caller return is VA `0x424278`
after the call at `0x424273`; B2 stops at the call instruction VA `0x4242c8`.

At B1, the stop at VA `0x424278` (return from the call to
`FUN_00413700` at VA `0x424273`, RVA `0x23700`) reported
`visible=1`, node `0x1fffec`, scene `0x1ff598`, renderer `0x20bbeac`, group 0,
and flags 1. The caller offsets were `(5143,1925)`, and the projected node
coordinates were `(5463,2155)`. Renderer mode was 1. The output contained 198
projected mesh records of stride 28 (5,544 bytes) at renderer `+0x40/+0x48`;
the high 16 bits of each record's DWORD at `+0x18` give group markers. They
decode to 134 records in group 0 and 16 records in each of groups 1–4. The
captured projected mesh array and the B2 pre-face array are byte-identical, SHA-256
`02394bcc241df788b489e2b2954f12464e9050942376f03a41c5c39a2d72eac6`.
Both raw files remain local under the run directory as
`mcr08-projected-body-vertices.bin` and
`mcr08-projected-body-vertices-before-faces.bin`.

The clip/bounds values at B1 were `(285,202,170,36)`, with clip extra `170`,
screen fields `(320,230)`, and returned rectangle `[285,202]`–`[370,238]`.
The DirectDraw target used pointer `0x2c70020`, pitch 640 words, and its
614,400-byte capture has SHA-256
`13a960545458daac8e8a4481808a29203a13ed802cc150ab99c292e8c5d47db5`. The
intermediate used pointer `0x1f6b9fc`, width 85, height 36; its 6,120-byte
capture has SHA-256
`cd3a16ac228e0766ebc1db8b4bb91b59117f1e0612961bff706fb3550e916083`.

The four captured 64-byte renderer matrices are retained as
`mcr08-body-matrix-{184,1c4,204,244}.bin`. `+0x184` and `+0x204` are
byte-identical (SHA-256
`68a27647345268882309ef2f0d38ea24e50cc915d8247ac2511d3fdeb22bec71`) with
binary32 coefficients
`[24.8901596,24.8901596,0,0,-3.83082104,3.83082104,14.8847313,0,11.6945486,-11.6945486,6.01955462,0,0,0,0,1]`.
`+0x1c4` and `+0x244` are byte-identical (SHA-256
`ed869969bce8c4e19da704f33c14299bf8b40971c28a708e895156ec6a0d9669`) with
coefficients
`[0.707106769,0.707106769,0,0,-0.241844758,0.241844758,0.939692616,0,0.664462984,-0.664462984,0.342020154,0,0,0,0,1]`.
These are observed renderer fields for this one mode-1 sample; they do not
establish the queue point as the source body origin.

The B1 stop also saved the full renderer range `+0x280..+0x2cc` (76 bytes),
SHA-256
`71d7acc3fe2a2a904c7275723c371f8c4e7e16dfb7a4cae12c0283d57230b534`.
Raw little-endian words were `+0x280=0x3f800000`, `+0x284=0`, `+0x288=0`,
`+0x28c=170`, `+0x290=36`, `+0x294=170`, `+0x298=134`,
`+0x29c=0x001ff690`, `+0x2a0=0x001ffcec`, `+0x2a4=0x32000007`,
`+0x2a8=0x020ccfc4`, `+0x2ac=0x01f6b9fc`, `+0x2b0=0x00ffff21`,
`+0x2b4=0x400f4ccd`, `+0x2b8=0xbee6e148`, `+0x2bc=0xbe19999a`,
`+0x2c0=0x3fd9999a`, and `+0x2c4/+0x2c8=0x3e9eb852`. The last six
words are binary32 values `[2.23906255,-0.45093751,-0.150000006,1.70000005,
0.310000002,0.310000002]`; they are recorded without assigning additional
semantics to each field. The steering/spin inputs at `+0x284/+0x288` were
zero in this sample, so nonzero-angle wheel projection remains unverified.

At B2, the breakpoint at VA `0x4242c8` (RVA `0x242c8`) stopped immediately
before the call to `FUN_004137a0`; the call instruction bytes are
`e8 d3 f4 fe ff`. The log records `ecx=renderer=0x20bbeac`, node and scene
pointers as above, stack words at callsite ESP
`(0x1ff9e8,0x1ffcec,0,0x24a3700)`, node group 0, face group 0, and the same
renderer bounds. B2 captured the 198-record vertex array again with the same
hash and recorded target/intermediate metadata (pitch 640; intermediate
85×36). `MCR08_BODY_FACE_CALL_CAPTURE=passed` confirms the bounded pre-call
capture completed. It does not capture the return from `FUN_004137a0`, a
post-face pixel buffer, or final rendered pixels.

Two earlier attempts remain partial and are retained locally. In
`20261110T221816Z-84373`, B1 captured the visible body and 198 vertices, but a
top-level GDB `continue` was generated before B2's breakpoint definition; B2
was never installed. In `20261110T222720Z-87269`, the command order was fixed
and B2 was observed, but GDB's 30-second capture bound expired while dumping a
duplicate 614,400-byte B2 framebuffer. The generator now omits that redundant
B2 framebuffer/intermediate byte dump while retaining B2 arguments, vertex
records, and buffer metadata. Both older JSON reports are explicitly marked
`partial`; the first reports `face_call_status=missing`, and the second
`face_call_status=observed_partial`.

The final original-game process ended with Wine status 124 at its configured
185-second bound after the GDB capture had completed; the probe command itself
returned 0 and its report marks the body trace complete. This is one initial
course body sample, not a complete reconstruction of `FUN_00413700` or
`FUN_004137a0`, and not an original/native visual comparison. The face call was
observed only before execution; lighting, face rasterization, nonzero wheel
angles, body-origin linkage, camera equivalence, other vehicles, and other
courses remain open.

## Shadow follow-up investigation (2026-11-11)

**Observed (static):** On the pinned executable, fresh Ghidra batch evidence
`ev_506b0c8f3447bfcd2c0496abac4b262a0cee3ceb01c47446107413297d15a1d2`
reconfirms `FUN_004137a0` (RVA `0x137a0`) transforms the row-run endpoints
for mode 1 before face dispatch and then resolves the intermediate buffer.
`FUN_004142e0` (RVA `0x142e0`, see instruction evidence cited in the
appearance note) tests the row code against the mask and uses bit 0 to choose
either the face-level palette ramp or level 5. This establishes a possible
pixel treatment, not that the starting-grid shadow uses it in A1.
`FUN_00413e40` (RVA `0x13e40`) uses signed normal components, a transformed
orientation, a high-nibble backface exception and a clamped 5–31 light level.
The transform inputs and per-face results have not been captured for this A1
submission; the viewer remains approximate.

**Observed (runtime):** The first
follow-up run `20261111T033700Z-123993` reached the 198-record mode-1 state
but timed out in GDB during the full target read. A second run
`20261111T034229Z-127126` stopped at the new return breakpoint before the
selected call and failed with an invalid pointer; it supplies no buffer
comparison. The capture generator now gates that breakpoint and limits target
reads to rows 190–249.

The successful isolated run `20261111T034652Z-128359` records both sides of
`FUN_004137a0` at call VA `0x4242c8` and return VA `0x4242cd`, in the same
call and frame. It captured 198 projected records with the existing digest
`02394bcc241df788b489e2b2954f12464e9050942376f03a41c5c39a2d72eac6`.
The 640-word-pitch target rows 190–249 before and after have SHA-256
`fc01f6daab0c04d7bdacfa43d208c0df6279811db3780804fb054c23a7de1751` and
`3aa83b639b4c0d592962c10025176565ba283c263c582f94d8e079c000a4c42e`.
The call changed 1,781 words, with inclusive bounds `(285,203)..(369,236)`;
none lie outside the captured vehicle rectangle `[285,370) × [202,238)`.
The pre-call and earlier post-transform target slices are byte-identical.
A dark road region is already present before this face call. The intermediate
buffer also changes; its pre/post SHA-256 values are
`cd3a16ac228e0766ebc1db8b4bb91b59117f1e0612961bff706fb3550e916083` and
`9c827c4e18362edc5491f1e7d5df649882bf64e9c3406a71bc596a27f2da2573`.
These observations do not distinguish a ground shadow within the car rectangle
from vehicle pixels or prove the provenance of the earlier dark road region.
The local comparison is `analysis/raw/mcr08-race-scene/followup-same-call-before-after.png`.
The Wine run was bounded and ended with status 124 after the successful GDB
capture; this is not a clean game exit.

## A1 course visibility and ground footprint (2026-11-11)

**Observed:** Isolated run `20261111T035710Z-131456` captured the A1
`FUN_004137a0` pre-call row table at VA `0x4242c8` (RVA `0x242c8`). Its
36 rows contain 122 triples: 55 code 0 and 67 code 1; group 0 selects mask
`0x6`. The log SHA-256 is
`983372230c38b95349f06954dcdd35f841ee7c843de959e6cc39e72624c894c8`.
The portable DAT-0 grid decoder and `FUN_0044c0c0` run builder reproduce all
122 captured triples exactly at camera `(5143,1925)` and bounds
`[285,202,370,238]`. The instruction paths at VA `0x41476e`–`0x41479b`
and `0x414c13`–`0x414c38` respectively suppress masked runs and select the
level-5 color on bit 0 for textured and flat faces. Flag-1 runs cross the
visible vehicle region. This supports the environmental darkening, although
individual original texels have not been attributed to a particular span.

The independently captured pre-face target differs from the exact A1 course
background replay at 539 pixels, bounds `(315,215)..(372,232)`. Every changed
pixel is the background RGB565 word with each channel halved. Static x86 at
`FUN_00413a10` (RVA `0x13a10`) passes its cached quad to `FUN_00417050` (RVA
`0x17050`); instructions at VA `0x41756a`–`0x417607` implement the RGB565
channel-halving branch. Run `20261111T040451Z-133583` captured four projected
quad records at the `0x423eb5` call: X 16.16 values
`18800368,22843402,24471448,20428414`, Y values `233,214,222,241`;
artifact SHA-256
`7d02bd291f4522d60812aeeb999da647b981136bcfc2519b68c69c2299f863fc`.
The attempted before/after target captures at that call were identical, so
that attempt does not independently prove the call changed the target. The
quad and separate pre-face capture have matching stationary A1 projection
state but are not a same-frame pair.

**Reconstructed:** The native A1 path decodes the DAT grid once, builds the
captured body row runs, and applies the original flag mask and level-5 choice.
It renders the captured stationary quad before faces with mask `0x7` and
channel-halving. Its footprint overlaps all 539 changed original pixels, with
zero false positives and zero misses in the compared road slice. This is a
captured-state replay, not a recovered live-pose projection. Synthetic tests
exercise run boundaries, masked pixels, channel packing and malformed data;
the hash-bound local projection test checks representative row records and
the 539-pixel footprint.

The independently rendered native and original vehicle-rectangle comparison
(85×36 pixels) has mean absolute RGB-channel error 10.06 and 639 exact pixels,
versus 19.60 and 515 before this follow-up. The original and native captures
are not frame-locked; this is a stationary-state diagnostic, not pixel parity.
The local labelled crop is `analysis/raw/mcr08-race-scene/followup-final-crop.png`.

Reproduce the bounded capture and native image with the canonical local media:

```sh
analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course initial \
  --trace-map-call-entry --trace-projected-body \
  --map-call-entry-after-runner-second 118
xvfb-run -a -s '-screen 0 1280x800x24' env LIBGL_ALWAYS_SOFTWARE=1 \
  build/dev/mcr_race_viewer --size 640 460 \
  --capture analysis/raw/mcr08-race-scene/followup-ground.ppm
```

**Unresolved:** `FUN_00413e40` face-normal transformation and per-face levels
remain unimplemented. The native face visibility and lighting still use an
inferred winding and fixed light; wheel flat-color treatment also remains
approximate. The captured ground quad does not generalize to movement, other
vehicles or courses. The full original call-to-target provenance needs a
same-frame target capture at the correct buffer. MCR-08 is complete for the
static A1 scope; pose generalization and dynamic shadows belong to MCR-09, and
per-face lighting remains pending fidelity work.
