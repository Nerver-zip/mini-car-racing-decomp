---
title: "MCR-10 Original Start Grid Data"
summary: "Pinned-binary selector-3 start assignment, the authorized C2 descriptor capture, model correction, and native A-G validation with runtime limits."
category: evidence
status: current
tags:
  - mcr-10
  - start-grid
  - dat
---

# MCR-10 original start-grid data

## Provenance and scope

This note and decoder target the canonical Asphalt Duell files only:

- `AsphaltDuell.exe` SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256:
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The payload decoder exposes eight DAT start slots. The selector-value-3 arm
dispatches through the pinned jump table to `FUN_00422290`, which passes the
literal descriptor `1` for driver row 0 into `FUN_0041fce0`. The authorized C2
run targeting the Zeitfahren route observed selector 3 at dispatcher entry,
then hit that branch's seed call with C2/resource 11 and descriptor `1`.
The standard mode-1/5/6 path is a separate path that defaults to descriptors
`[0..7]`; it does not define the selector-3 route. The selector-3 rule is
course-generic because both paths load the selected course's shared start
arrays before dispatch. The native `--drive` path now selects slot 1 through
an explicit race-mode rule, applies the existing model-bound correction, and
initializes the reconstructed camera from that state. The asset test covers
all 35 courses and 104 model resources. Exact UI-event-to-selector linkage,
immediate post-seed/first-update state, original ground-contact flags, and full
camera parity remain unverified; see the runtime record in the QA note.

## C2 selector and descriptor capture (2026-11-16)

This bounded original-runtime trace used the established isolated runner with
the read-only, hash-verified ISO, network isolation, and no driving input. The
reference EXE SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; the DAT
SHA-256 is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The run is retained under
`analysis/raw/runtime-traces/mcr03/followup/20261116T001732Z-52391/`.
Its GDB log SHA-256 is
`2795ba04766761da77a44836cc7ca34c1db1c770f5eb6906e9824d4bfab8ff58`.

At `FUN_0041ac40` RVA `0x1ac40`, entry VA `0x41aec8`, GDB read selector `3`.
At the unique selector-3 seed call site VA `0x4224bd` in
`FUN_00422290` (RVA `0x22290`), the trace observed course resource `11`,
descriptor pointer `0x1f52a4`, and descriptor dword `1`. The call-side state
dump showed one participant and one driver, participant entry 0 mapped to
driver row 0, and row-0 flags `1` (bit 1 clear, so the controller path does
not skip that row). These values agree with the stores in
`FUN_00422290` and the controller filter in `FUN_00447f50` (RVA `0x47f50`).
The race screenshot at the same run shows the game in its active starting
scene. The route script targeted Zeitfahren, but it did not record a control
ID/result event; the observed selector-to-menu-event edge is therefore a
bounded runtime association, not a directly instrumented UI event.

The seed-call breakpoint is inside a helper context, not at the dispatcher
coordinator. The old probe printed `selector=0` from that temporary context;
that field is not a selector observation. Selector `3` is read from the
coordinator at dispatcher entry, and static control flow plus the subsequent
hit at VA `0x4224bd` ties it to the literal-descriptor branch. The probe
stopped before the mode-3 post-seed marker and before the first
`FUN_004201b0` update; GDB reported `Argument to arithmetic operation not a
number or boolean`. Therefore this run establishes the copied descriptor,
selected course, participant/driver assignment, and direction input, but not
the exact driver XYZ immediately after `FUN_0040d440`, first-update pose,
ground-contact flags, or seed-time camera. Later C2 samples remain post-setup
corroboration only.

The apparent slot-0/slot-1 contradiction is resolved: the earlier `[0..7]`
expectation belongs to selector values 1/5/6 and `FUN_00421f10`; the observed
selector-3 branch calls `FUN_00422290`, which passes slot 1 directly. The C2
slot-1 match is no longer only a numeric candidate. The generic course loader
publishes the same XYZ/yaw start arrays for resources 0–34, and selector 3's
literal descriptor is independent of course ID. The 35-course native asset
matrix verifies that this slot exists and yields valid transformed states for
all supported models; it is not 35 separate original-runtime observations.

**Historical-note boundary:** Dated analyses below retain their contemporaneous
scope. Any earlier statement that the C2 selector or descriptor was unknown
reflects the captures available then; the 2026-11-16 result above is current
for the requested C2 route.

## Static path and data layout

`FUN_0041ac40` calls `FUN_0044ed60` to select the course resource ID, then
`FUN_0041dd00` reads that DAT entry and calls `FUN_0044c6f0` (RVA `0x4c6f0`,
call VA `0x41e689`) with the course object at coordinator `+0x44c0`. The
pinned x86 instructions in `FUN_0044c6f0` establish the relative-pointer
calculation (VAs are image-base `0x400000` addresses): `0x44c89a` computes
`EAX = EAX + EBX*4` from the pointer-table base and count; `0x44c89d` adds
4; `0x44c8a4` loads the relative dword into `ECX`; `0x44c8a6` advances `EAX`
by another 4; and `0x44c8b5` executes `LEA EAX,[EAX+ECX-0x100]`. If
`table_end = header[5] + header[6]*4`, then `ECX` is the dword at
`table_end+4`, the LEA base is `table_end+8`, and the result is
`table_end - 0xf8 + ECX` in 32-bit address arithmetic. There is no separate
sign-extension instruction: interpreting the encoded relative dword as
`int32` for bounded resource-offset arithmetic is equivalent modulo 2^32 to
the instruction's addition, while allowing the portable parser to reject
negative or out-of-payload results. The result is the same `geometry_base`
derived by the existing course payload decoder.

The loader publishes `geometry_base` as the course object's `+0x381c` field
with `MOV [ESI+0x381c],EAX` at VA `0x44c8be`; `ADD EAX,0xc0` is at
`0x44c8c4`; and `MOV [ESI+0x3820],EAX` is at VA `0x44c8cf`. Since the course
object is coordinator `+0x44c0`, these are coordinator pointers `+0x7cdc`
(XYZ) and `+0x7ce0` (yaw). `FUN_0041fce0` (RVA `0x1fce0`) obtains the grid
slot for driver row `i` from `param_2[i]`, indexes XYZ at `slot * 12` and yaw
at `slot * 4`, then passes XYZ to `FUN_0040c100` (RVA `0xc100`). This bounds
the table to eight slots: 96 bytes of XYZ, an opaque 96-byte interval, and 32
bytes of yaw at base `+0xc0`.

On the fresh non-state-2 branch, `FUN_00419000` initializes coordinator
`+0x337c` to the eight dwords `0,1,2,3,4,5,6,7` at VAs
`0x419326–0x419337`, then calls `FUN_00419580` at `0x419347`. The state-2
branch instead calls `FUN_0041c220` and is not covered by that initialization
claim. The standard mode 1/5/6 setup calls
`FUN_00421f10` (RVA `0x21f10`) from `FUN_0041ac40` at VA `0x41af0a`. At
`0x421f8e`, `FUN_00421f10` forms the
sidecar pointer as `param_1 + 0x370` bytes (`param_1 + 0xdc` dwords); its loop
copies successive sidecar dwords into a local eight-element array at
`0x422016–0x422028`. That array is passed to `FUN_0041fce0` at VA `0x422244`.
In `FUN_0041ac40`, eight dwords are copied from coordinator-relative
`EBP + 0x337c` into stack descriptors at VAs `0x41ad69–0x41ad7b` and
`0x41ae21–0x41ae31`; the latter copy is the sidecar passed to
`FUN_00421f10`. In `FUN_00421f10`, the sidecar at second-argument base `+0x370`
is read at VA `0x421f8e` and copied into a local slot array at
`0x422016–0x422028`, before it is consumed by `FUN_0041fce0` at `0x422244`.
After `FUN_00421f10` returns, `FUN_0041ac40` calls `FUN_0041b1c0` at
`0x41b059`. That routine resets coordinator `+0x337c` to zero at
`0x41b44d–0x41b45c`, then writes a 0..count-1 remap from `+0x335c` at
`0x41b45e–0x41b479`. Consequently, runtime reads of `+0x337c` after setup
(including the tick-5 capture) are post-clear/remap state, not the copied slot
array. Thus, on the fresh standard branch, the statically initialized copied
sidecar is `[0,1,2,3,4,5,6,7]`; absent an intervening indirect mutation,
`FUN_0041fce0` uses slot `i` for driver row `i`. The stack copy itself has not
been captured live, and event-driven mutation through the escaped `+0x335c`
pointer path has not been ruled out. This mode-1/5/6 path is separate from the participant-to-driver map
`+0x2b0bc` and from selector 3. The C2 run later captured selector 3 and its
literal descriptor 1 directly, resolving the earlier apparent row-0/slot-0
conflict. The participant map does not choose the start slot. Static analysis
still shows branch-dependent first-update X/Y writers in `FUN_00408590` and
a possible pairwise-collision writer in `FUN_0040d9b0`; because the trace
stopped before the first update, movement and contact changes remain
unmeasured even though the C2 slot descriptor is known.

The caller value above is not evidence that Time Trial takes the standard
branch. `FUN_0042df30` registers the visible `Zeitfahren` control with ID 2
(string resource `0x95`); its `WM 0x466` callback path returns result 2 through
`FUN_0042e000`, `FUN_004272e0`, and `FUN_00427120`. In the resolved
`FUN_00450040` single-player path, `FUN_00450260` maps result 2 to a zero
return, and the caller skips its direct `FUN_00418da0` call at VA `0x4501cd`.
Static x86 identifies a separate coordinator selector-value-3 branch in
`FUN_0041ac40`: it calls one-participant initializer `FUN_00422290`, which
passes literal start descriptor 1 for driver row 0 to `FUN_0041fce0`. The
authorized C2 trace later observed selector 3 at dispatcher entry and
descriptor 1 at the resource-11 seed call while targeting the Zeitfahren
route. The exact menu event ID/result was not recorded, so the mode association
is runtime-corroborated for that route rather than directly instrumented. See
the capture section above for the immediate-pose and camera limits.
See the detailed pinned-instruction chain in
[start-grid QA](MCR-10-START-GRID-QA.md#zeitfahren-control-event-versus-race-selector-pinned-x86-2026-11-15).

`FUN_0040c100` writes the selected float32 XYZ directly as three doubles at
driver `+0x6f8/+0x700/+0x708` (VAs `0x40c10b–0x40c129`). The same
`FUN_0041fce0` initialization loop then calls `FUN_0040d440` at VA `0x420065`.
Before that, `FUN_00417950` at VA `0x41fd57` writes four float32 bounds into
the per-driver setup buffer. Its instructions `0x417950–0x417983` use
`FILD dword` on signed int32 fields at model object `+0x5c/+0x94/+0x60/+0x7c`,
multiply each by the float32 constant at `0x45c628` (`0.000390625`), then
`FSTP float` to output offsets `0/+4/+8/+0xc`. The field order is min-X,
max-X, min-Y, max-Y. Those model fields are written by `FUN_00417830` (RVA
`0x17830`): it scans signed dword coordinates in vertex records, count at
`+0x48`, array at `+0x40`, stride `0x1c` (`0x41786b–0x417897`), and publishes
the two-axis min/max at `+0x5c/+0x60/+0x94/+0x7c` (`0x4178a1–0x4178c4`).
`FUN_004176d0` (RVA `0x176d0`) recenters vertex coordinate words before this
scan; its uniform integer translation of the second scanned coordinate does
not change that coordinate's extent.

`FUN_00408110` at VA `0x41fd78` computes a float32 scale from its float32
argument `17.6`: `FLD float [ESP+0x10]`, `FDIV float [0x45c42c]` (25.6),
`FMUL float [0x45c428]` (0.88), then `FSTP float [ESP+0x10]` at
`0x408110–0x408120`. Its `+0x7dc` store is the scaled midpoint of the two
float32 Y bounds: `FLD [EAX+0xc]`, `FADD [EAX+8]`, `FDIV [0x45c3a0]` (2.0),
`FMUL [ESP+0x10]`, `FSTP float [ECX+0x7dc]` at `0x408168–0x408178`. Its
`+0x80c` store is the scaled positive half-extent:
`FLD float [ESP+0x10]`, `FMUL float [EAX+0xc]`, `FSUB float [ECX+0x7dc]`,
`FSTP float [ECX+0x80c]` at `0x4081d0–0x4081e3`. Each output is stored as
float32; the x87 operations consume float32 operands and round when stored.
Algebraically, `+0x80c = scale * (maxY - minY) / 2`, subject to those
intermediate float32 stores.

This extent is available from C++ as
`AsphaltDuellMeshPayloadView::vertex_bounds()` in
`src/formats/asphalt_duell_mesh_payload.cpp` and retained as
`VehicleMesh::source_bounds` by `prepare_vehicle_mesh()` in
`src/render/vehicle_mesh.cpp`; its second-coordinate extent is
`maximum.y - minimum.y`. The raw payload bounds precede the original native
coordinate recentering, but that uniform integer translation preserves the
extent. The engine's axis semantics remain unassigned here.

The camera-center scalar `+0x7dc` depends on the recentered bounds midpoint,
not only on the preserved extent. `FUN_00417690` calls `FUN_004176d0` only
when object `+0x58 == 1` (`0x41769d–0x4176b1`); its observed mode-1 callers
pass the correction flag 1 at VAs `0x4235cb`, `0x424998`, and `0x424b84`.
`FUN_004176d0` computes its signed integer Y translation from the two float32
header fields at object `+0x2b4/+0x2b8`, not from the vertex-bound midpoint.
For each field, x87 executes `FLD float`, `FMUL float [0x45c60c]` (`0.1f`),
`FMUL float [0x45c608]` (`2560.0f`), `FADD float [0x45c1c0]` (`0.5f`), then
calls `FUN_00451f30` at `0x41772f–0x417757` and `0x41775c–0x417776`.
`FUN_00451f30` sets x87 rounding-control bits to truncate before `FISTP
QWORD` and restores the prior word (`0x451f36–0x451f4c`). Let the resulting
signed dwords be `a` for `+0x2b4` and `b` for `+0x2b8`. The base translation is
`trunc0(wrap32(a+b)/2)`. When the caller flag is nonzero, the code adds
`trunc0((b-a)/3)`; the signed divide-by-three sequence is at
`0x417793–0x4177a7`. `FUN_004176d0` subtracts this integer from every vertex
second coordinate with a 32-bit `SUB` at `0x4177c2–0x4177c8`, then
`FUN_00417830` recomputes min/max over the transformed vertices. A uniform
translation normally preserves the extent, but float32 endpoint rounding can
change the final `+0x80c`, and signed wrap can change which vertices are
extrema. The native start helper therefore applies the wrapped subtraction to
every decoded second coordinate and rescans the extrema instead of translating
only the raw min/max.

`FUN_00417950` converts these post-recenter dword bounds to float32 using
`FILD dword`, `FMUL float [0x45c628]` (`0.000390625f`), `FSTP float` at
`0x41796e–0x417983`. `FUN_00408110` then derives `+0x7dc` from the scaled
`minY'` and `maxY'`: `FLD [maxY']`, `FADD [minY']`, `FDIV float [0x45c3a0]`
(`2.0f`), `FMUL float [ESP+0x10]`, `FSTP float [ECX+0x7dc]` at
`0x408168–0x408178`. The last multiplier is the float32 result of its
`17.6f / 25.6f * 0.88f` x87 sequence at `0x408110–0x408120`. The native start
helper uses the header fields to reproduce the integer recenter, scans each
translated vertex, converts the resulting endpoints through the observed
float32 stores, then evaluates this midpoint/extent sequence. The existing
renderer helper
`native_projection_coefficient_to_8_8()` expresses the common arithmetic as
`trunc0(value * 256 + 0.5)`; the x86 instruction sequence uses `0.1f * 2560.0f`
instead, so half-integer boundary cases require checking that constant-product
rounding before claiming bit-exact equivalence.

`FUN_0040d440` loads `+0x80c` at `0x40d44e`, then for two coordinates executes
`FLD float [ESP+0x10]` / `FMUL double [EAX+0x58]` / `FSUBR double [EAX-8]` /
`FSTP double [EAX-8]` at `0x40d4ef–0x40d4fd`, with EAX starting at driver
`+0x6f8`. This is the observed post-seed correction
`position.xy -= value(+0x80c) * (cos(yaw), sin(yaw))`.

For the final C2 capture, the fresh standard-branch static default predicts
driver row 0 is seeded from resource-11 slot 0, absent mutation before the
sidecar copy. Applying the observed `+0x80c = 0.1499502063` correction along
the captured forward direction predicts about `(7.207853,-8.024376,0)`. The
direct driver0 state sampled at tick 5 is `(7.207853,-8.254376,0)`, differing
from corrected slot 0 by approximately `(0,-0.230001,0)`. It instead
numerically matches slot 1 plus the same correction. The captured `+0x337c`
values are post-clear and do not expose the copied setup sidecar. This is a
static/runtime discrepancy: the tick-5 pose is later than the seed, so it does
not show the immediate post-`FUN_0040d440` state or establish whether the
first update's possible position writers explain the Y change. This tick-5
pose is numeric corroboration only and cannot show how the pose changed after
seeding. The separate authorized seed-boundary trace observed selector 3 and
descriptor 1 at the C2 seed call, directly establishing slot 1 for that route;
the common course loader applies the same descriptor to each selected course's
own start arrays.

The start-grid parser reuses the course parser's resolved geometry base and
reads eight XYZ/yaw records from that address. The existing preceding geometry
bound requires at least `0x104` bytes from the base, which covers the `0xe0`
start block; a compile-time assertion keeps this relationship true if the
layout constants change. It does not parse a DAT index or introduce a separate
resource loader. The unknown 96-byte interval is retained but not interpreted.

## Runtime corroboration and unresolved semantics

The first isolated start-array capture, visually identified as A5 and later
mapped to resource 4, recorded all eight runtime XYZ slots and zero yaw. The
24 XYZ float32 values match DAT entry 4 exactly at archive offset `0x10b8b95`
(entry-relative `0x340b3d`); the eight yaw float32 values match at relative
`0x340bfd` (`base + 0xc0`). This is a byte-for-byte confirmation that this
runtime pointer pair referenced the corresponding DAT start block for that
capture. See `analysis/evidence/MCR-10-START-GRID-QA.md` and ignored local
capture `analysis/raw/mcr10-start-grid/mcr10-start-requested-course-05-actual-a5-model-2.json`.

The tick-1 A5 driver0 pose in that capture is `(2.8640132546,
-1.9488936663,0)` at yaw 0. The row-2 `+0x80c=0.149950206` candidate gives a
corrected slot-1 position within `2.80e-10` world units; corrected slot 0
remains `0.210800052` away in Y. The all-variant A1 audit below confirms the
row-2 geometry and correction are identical across all 13 pinned variants.
The capture does not record its selected resource ID, participant map, model
variant, or live `+0x80c`; the A5 resource identity is established by the exact
match of all eight captured start records to DAT resource 4. The pose match is
therefore numeric corroboration, not proof of player-row selection.

An offline audit of existing original captures also reproduces slot 1 for
A1/resource 0 at tick 0 (model rows 0–2) and C2/resource 11 at tick 5. For A1,
all 13 resources in each of the three model rows have the same header-plus-
vertex prefix and the same computed `+0x80c`: `0.08921387046575546`,
`0.12241797149181366`, and `0.14995020627975464`. Slot 1 is the best match for
all 39 model-row/variant candidates; the computed residual is zero at the
stored values and slot 0 is `0.1987999976` world units away. Original variant
selection remains unrecorded. C2's captured `+0x80c=0.14995020627975464` gives
zero computed position residual for slot 1, while corrected slot 0 is
`0.230000496` away in Y. The C2 map identifies its sole input-eligible
participant as driver0, but its captured `+0x337c` is post-remap. Reproduce
the saved-capture and variant calculations with:

```sh
python3 analysis/scripts/audit_mcr10_saved_start_slot_matches.py \
  --output-json analysis/raw/mcr10-start-grid/saved-start-slot-variant-envelope-audit-20261114.json
```

The ignored variant-envelope report SHA-256 is
`031cd81a5dd68983d6a15f776963e1b5192893b3959e5aa3ca83c6041c8e809a`. It
confirms the A1 numeric correction across the captured model rows, but does not
capture the descriptor copied into the original seed routine and does not
resolve the standard-path slot-0 prediction.

The ignored JSON result is
`analysis/raw/mcr10-start-grid/saved-start-slot-match-audit-20261114.json`
(SHA-256 `0503a88276230f5f4fc59afc9ac1be014dc5a28a8ba663330b3b244369993131`).
All samples show zero velocity and controls at the sampled tick; this does not
claim they remained motionless throughout their full capture intervals. A1
samples lack an explicit `course` field in two of the three trace files, but
their A1/resource-0 identity is recorded in the companion runtime comparison
and saved native comparison report. These saved-pose samples do not reveal the
copied pre-clear descriptor. The later C2 seed-boundary trace captured
selector 3 and descriptor 1; the shared course loader and literal selector-3
descriptor support applying this rule to each course's own slot arrays.

An asset-backed local check decodes all 35 confirmed A-G resource IDs through
the existing course payload parser and checks that each of the eight XYZ/yaw
slots is present and finite. This establishes a common bounded data layout in
the pinned DAT for those resources, not a complete runtime matrix.

The resolved `FUN_00450040` selector path sets setup fields `+0x14=1` and
`+0x18=0`; its optional `FUN_00450260` helper does not dereference or forward
the setup pointer. `FUN_00418c10` initially sets mode 5 at VA `0x418c18`, but
that caller overwrites the setup mode to 1 and flag to 0 before
`FUN_00418da0` copies them. `FUN_00419000` then passes coordinator `+0x3034`
to `FUN_0042e2b0` at VA `0x419150`; the parser reads `*param_3` at
`0x42e463` and has no direct store through it in the analyzed body, but passes
it to `FUN_0044d780`. That helper stores it at `+0x16cc` (VA `0x44d791`) and
does not dereference it in its analyzed body; later UI consumers or callback
effects remain unverified. On the resolved static caller path, the standard
branch maps setup row 0 to slot 0. At the time of this analysis, it was
unknown which route or runtime selector value the C2 capture used, and the
tick-5 pose alone could not distinguish seed-time slot 1 from later movement.
The later authorized C2 seed-boundary trace captured selector 3 and descriptor
1 for participant 0 → driver row 0, resolving that route's initial slot
assignment. At the captured yaw of π, the `FUN_0040d440`
`+0x80c` correction changes X and leaves Y unchanged to float precision
(`0x40d4ef–0x40d4fd`); it cannot explain the approximately `-0.230001` Y
difference from the slot-0 prediction, which equals the slot spacing. A1
resource-0 row 1 matches prior observed player XY directionally, with
model-dependent offsets, but those captures also do not isolate the immediate
post-seed state. The earlier A5 capture did not record its selected resource
ID directly. C2 camera samples verify one numeric transform and projection
path, not course-wide following behavior or screenshot-frame parity. See the
native implementation and current QA boundary below.

The read-only Ghidra 12.1.2 mode-pipeline bundle is retained at
`analysis/raw/mcr10-start-grid/rea-mcr10-mode-pipeline-evidence-20261114.json`
(SHA-256
`45fb79f838bed904843bd0a9aa77df2d40cf526fd3534f0490e62d7801ec8153`).
Relevant records include `FUN_00418c10` assembly
`ev_e92e87b0badc3083ffb4bea7ba469d5d5fc78471b66226ceed9c57e23e0915be`,
`FUN_0042e2b0` pseudocode/assembly
`ev_69ffa4cefa34d0d4d270f453fb22b22d8e1475adf9de821dac876b91a2be9b9a` /
`ev_d58dc84f5e46bd80ccf0435beea56848fad82693c89c5cc20fb09ee483355e37`, and
`FUN_00418da0` assembly
`ev_91ffe124b71afb7c752475d6b1986ce50b3f7333377a1c0edd021f553a1cbbe2`.

The native-only A1 numeric cross-check compares preserved initialized tick-0
poses for model rows 0–2 with the slot-1, variant-0 native initializer. All
three XYZ values match at nine significant digits, and each original heading
matches after float32 conversion. The separate 13-variant audit shows the
correction extent is invariant within each captured model row. The original
capture has no selected-variant or copied-descriptor field; this corroborates
the numeric candidate but does not resolve original slot selection or the
all-course rule. Reproduce the native comparison with:

```sh
python3 analysis/scripts/compare_mcr10_a1_native_start.py \
  --log-dir analysis/raw/mcr10-start-grid/a1-native-start-slot1-20261114 \
  --output-json analysis/raw/mcr10-start-grid/a1-native-start-slot1-20261114.json
```

The report is ignored local evidence with SHA-256
`accc67b7712c9e1281595af9580e55a6e78e6c2320cd046b0ae472b3150ab1ca`.

## Native start initializer implementation

The current worktree replaces the pre-edit face-0 centroid and canonical-A1
fallback with a data-backed implementation. In
`src/app/native_race_viewer.cpp`, `make_course_initial_state` selects
`OriginalRaceMode::time_trial` and calls
`simulation::make_original_race_start_state`. That mode maps to slot 1 from the
selector-3 literal descriptor observed in the C2 seed call. The helper reads
the selected course's own slot XYZ/yaw and calls
`make_original_vehicle_start_state`, which applies the model-bound correction
from `FUN_0040d440`. The shared branch is course-independent; the native asset
matrix validates the result for all 35 courses and 104 model resources.

`simulation::original_model_start_half_extent` reproduces the mode-1
`FUN_004176d0` / `FUN_00417830` / `FUN_00417950` / `FUN_00408110` path: it
converts `header_words[2]` and `[3]` with the x87 `0.1f * 2560.0f + 0.5f`
sequence and truncation, applies the wrapped signed-dword recenter to every
vertex second coordinate, rescans the recentered extrema, converts each bound
through float32 `0.000390625f`, forms the float32 scale from
`17.6f / 25.6f * 0.88f`, and stores the scaled midpoint and positive
half-extent at the corresponding float32 boundaries. The XY correction follows
`FUN_0040d440`'s `+0x80c * (cos(yaw), sin(yaw))` subtraction. The helper
requires a mode-1 payload; mapping payload mode to the original object's
`+0x58 == 1` flag is supported by the traced standard race path but remains an
explicit context assumption.

For model-resource bounds `[-594,675]` (DAT resource 261), the helper returns
`+0x80c = 0.1499502063f` and camera-center `+0x7dc = 0.0421845727f`. Applied
to C2 resource 11 slot 1, the native initializer predicts the later sampled
driver0 position `(7.207853,-8.254376,0)` within source float32/double-store
precision at yaw `-pi`. The authorized seed-boundary run independently
captured selector 3 and descriptor 1 before the original seed call. The
immediate post-correction original pose remains unavailable, so the later
sample corroborates the transform but is not a seed-time parity measurement.

The complete 221-instruction Ghidra assembly view of `FUN_0040d440` (RVA
`0xd440`) shows the model correction explicitly: it loads `+0x80c` at VA
`0x40d44e`, starts a two-iteration loop at driver `+0x6f8`, reads one double
direction component at a time, and stores the corrected X/Y values at
`0x40d4ef–0x40d500`. The remaining body initializes model, upgrade, steering,
and contact-related fields; it has no additional world-position adjustment.
Therefore `FUN_0040d440` does not explain the residual `-0.230001` Y difference
between corrected slot 0 and the tick-5 C2 sample. The captured selector-3
descriptor 1 resolves the slot-index difference; the remaining unavailable
measurement is the immediate post-correction pose and first-update state.

Native startup currently sets `ground_z` equal to the DAT slot Z and marks the
state on-ground. These are native simulation policy choices: original setup
evidence establishes the copied Z, but does not establish a terrain query,
ground height, contact flag, grip flag, or immediate snap before the first
update. The native renderer now uses `original_race_camera_matrix`, the course
projection biases, the model's `+0x7dc` camera-center scalar, and a projected
vehicle anchor. The C2 input-eligible driver's sampled origin is `(5454,3444)`;
the current slot-1 candidate and model camera-center reproduce that origin in
the local regression check. `OriginalVehicleState.forward` is used as the
camera `+0x750` vector based on one C2 sample where both yield the same
float32 anchor/origin. That field mapping remains inferred. The native C2
capture shows the car on the road, but it is not frame-locked to the original
image. Ground contact and general race-camera parity remain unverified.

The `+0x335c` pointer escape is bounded more precisely than the prior note:
VA `0x419e13` forms the address and `0x419e19` pushes it as the seventh stack
argument to `FUN_00444750` (VA `0x444750`) at `0x419e47`. That callee loads
argument 7 and stores the pointer in its temporary helper object at `+0x16ec`
(`0x4447a2–0x4447af`); this body does not write through the pointer. The
separate `FUN_00447f50` (VA `0x447f50`) is the six-tick controller sampler,
called from `0x41f17d`, and is not the `0x419e47` target. The identified
`FUN_00444d30` consumer reads the escaped pointer's entries for UI formatting;
no write through it was found. A later callback-boundary trace narrows the
remaining indirect-write possibility to event/virtual calls in
`FUN_00419580` before its `FUN_0041ac40` setup call; none has been shown to
write the slot array (details below).

A further read-only Ghidra 12.1.2 review of the pinned EXE found no
statically established pre-copy slot mutation on the separate mode-1/5/6
standard path. `FUN_00419580` (RVA `0x19580`)
calls `FUN_0041c130` at VA `0x41a200`; that function reads coordinator
`+0x337c` into a local structure at `0x41c18c–0x41c1ea` before calling
`FUN_00440350`, with no direct store to the coordinator array in its body.
`FUN_00444d30` (RVA `0x44d30`) consumes the escaped `+0x335c` pointer from the
helper object at `0x444efa`, reads its entries at `0x444f00` and
`0x444f35` onward, and formats UI fields; no write through that pointer was
identified. A literal displacement scan found direct `+0x335c` references at
VAs `0x419e15`, `0x41b387`, `0x41b3fe`, and `0x41b466`; the latter three are
inside `FUN_0041b1c0` and occur after `FUN_00421f10` returns. This rules out a
known direct writer in the inspected path, not every alias or opaque callback.
That mode-1/5/6 copied stack sidecar remains uncaptured; the selector-3 C2
descriptor is captured in the 2026-11-16 runtime section above.

A separate read-only follow-up traced the source of the post-setup map.
`FUN_004231b0` (RVA `0x231b0`) rebuilds `+0x4148c` from active participant
count `+0x40ffc`, participant arrays `+0x41018/+0x41038`, and flags at
`+0x2af9c`. `FUN_0041b1c0` calls it with parameter 1 when `+0x41488` is zero,
then copies `+0x4148c` to `+0x335c` before remapping `+0x337c`. Selector event
`0x430` in `FUN_0041f960` calls the same routine with parameter 0 at VA
`0x41fb3f`. This identifies a participant-configuration-dependent producer
for the later coordinator map; it does not establish which descriptor slot
seeded the C2 input-controlled row before setup returned. The C2
capture does record the post-setup input-dispatch map (`+0x2b0bc`, sole
participant -> driver0) and flags (`+0x2af9c`, value 1) at tick 5. It does not
record the source participant arrays/flags used by `FUN_004231b0`, the
generated `+0x335c` map immediately before start seeding, or the copied
`param+0xdc` sidecar. At the time of this 2026-11-14 follow-up, the slot-1
rule remained unverified and no new runtime capture was used. The later
authorized 2026-11-16 trace above resolves the selector-3 descriptor for the
requested C2 route; the immediate post-seed pose remains unavailable.

Evidence IDs: `ev_6159953ea6b7de42fb8e416c83968f467545eb8a19e18a891bb251fa27b71959`
(`FUN_0041b1c0`),
`ev_1ea725555b006fcd1dd8e20cf9a642898b04e0e90ad7c28d8e9cd7e2cd466dc7`
(`FUN_004231b0`), and
`ev_b37241d09f8436a9a4ecf4bc36cd829c067dcc4ac24a61b2aa60572d8f8a823f`
(`FUN_0041f960`). The retained bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-static-ui-map-followup-20261114.json`
(SHA-256 `81f2a51fe0e22454c21df9cafa9c5b23eec77ff21b6d80d6811cfaab00cd0994`).

The retained read-only Ghidra Evidence bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-slot-camera-evidence.json` (SHA-256
`2a7b51737acb8ff8552bac68703d9db05e2b9d793f3f4a1dcca26cf9d9ec27b4`, 28
records). The file is ignored by Git under `/analysis/raw/`.

`tests/original_physics_test.cpp` checks model-2 `+0x80c`, `+0x7dc`, the C2
slot-1 correction, and the composed candidate camera origin. The canonical
asset check examines all eight start slots on each of the 35 confirmed A-G
courses. Each of the 280 slot positions lies in at least one face whose
observed flag bit 0 selects the road-profile surface, and its barycentric face
Z equals the slot Z exactly. It applies the helper to all 104 vehicle variants
at every slot: 35 courses × 8 slots × 104 variants = 29,120 corrected states.
All 29,120 remain inside a road-profile face at the same height; the largest
measured absolute Z error is 0. The test also calculates a bounded integer
camera origin for each of those states. The check allows eight float32
epsilons in barycentric coordinates and scales its Z tolerance by the largest
input vertex/slot height. These checks establish DAT geometry and helper
coverage, not original runtime player-row selection, contact flags, or rendered
start parity across tracks. They do not resolve the C2 slot-semantics
discrepancy.

### Pre-copy callback targets (read-only Ghidra, 2026-11-14)

A later static follow-up resolved the vtables used by the local selector
objects in `FUN_00419580` (RVA `0x19580`). The object at VA `0x419740` uses
vtable `0x45cbf4`; objects at `0x419977/0x4199ec` use `0x45cb3c`. Both tables
map slot `+0` to the `FUN_00447a30` thunk for `FUN_00427120`, and slot `+0x24`
to `FUN_00447500`. The event pump calls slots `+0x1c`, `+0x5c`, `+0x10`, and
`+0x60`. For `0x45cbf4`, those targets are `FUN_0041b490`, `0x4343a0`,
`FUN_00427d40`, and the no-op `FUN_00429840`; for `0x45cb3c`, they are
`FUN_00447390`, `0x404d10`, `FUN_00427d40`, and `FUN_00429840`.

The traced handler bodies and instructions operate on dialog/UI helper state;
no direct write to coordinator `+0x337c` or the copied slot descriptor was
identified. Follow-up disassembly resolves the discovered `WM 0x465` path to
the registered procedure at VA `0x426050` (RVA `0x26050`). It checks
coordinator `+0xc5cc == 0`, compares `lParam` with `+0xcb10`, then dispatches
internal `WM_PAINT` to VA `0x427300` or calls redraw helper VA `0x426a60`.
Direct stores in the procedure target `+0xc3b0`, `+0xc5cc`, `+0x11a4`, and
`+0xcb38`; no direct store to `+0x337c` or `+0x335c` was identified. The
selector object stored at `+0xcb10` has resolved direct `WM_PAINT` targets at
vtable slots `+0x2c/+0x90` for both pre-copy vtables; those methods show no
direct map/descriptor store. Nested child vtable calls and alias effects
remain unresolved, so an indirect mutation is not ruled out. The only
discovered `GetMessageA`/`DispatchMessageA` callsites are in
`FUN_004267d0`, not an exhaustive proof that no other dispatch path exists.
See the pinned x86 disassembly and bundle details in
[start-grid QA](MCR-10-START-GRID-QA.md#resolved-pre-copy-virtual-call-targets-read-only-ghidra-2026-11-14).

Within `FUN_0041ac40` (RVA `0x1ac40`), the coordinator slot array is copied to
stack descriptors at VAs `0x41ad69–0x41ad7b` and `0x41ae21–0x41ae31`; for
modes 1, 5, and 6 it then directly calls `FUN_00421f10` at `0x41af0a`. No
indirect call lies between the latter descriptor copy and that direct call.
The known `+0x335c` escape to `FUN_00444750` at `0x419e47`, and the following
event pump at `0x419e53`, occur after `FUN_0041ac40` has returned. The analyzed
`FUN_00444750`/`FUN_00444d30` path retains and reads the pointer for display;
it has no identified write-through and does not establish a pre-copy change.

This is a static call-boundary result for the pinned EXE
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`), not a
runtime trace. At that time, the copied `param+0xdc` sidecar and immediate
post-seed pose were still uncaptured. The later authorized selector-3 capture
above resolves the slot descriptor for the requested C2 route, but the
immediate post-seed pose remains unavailable. The 22-record
Ghidra bundle is retained under ignored `analysis/raw/` as
`analysis/raw/mcr10-start-grid/rea-mcr10-sidecar-callback-boundary-20261114.json`
(SHA-256 `2769bce14c433e0c1608786e091e8f52332f6af723ca55cefe7320d7537512d4`).
The 395-record vtable follow-up is
`analysis/raw/mcr10-start-grid/rea-mcr10-early-event-vtable-trace-20261114.json`
(SHA-256 `649c8d956ed05835ffeba35bd2a60a79e55164abb6bec9fe683c6c8c806e8c56`).
Supporting Evidence IDs are `ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae`
(`FUN_00419580` assembly),
`ev_2d7dbd995ccab2d385a8840d7342b601e2dabf3c42f4912805fdb1634bf06a72`
(`FUN_00419580` pseudocode; Ghidra reports a restart-limit warning),
`ev_c05b16229c8325423312af8135468924740dd5916937f8d14a136591e3cadd86`
(`FUN_0041ac40` assembly),
`ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`
(`FUN_0041ac40` pseudocode),
`ev_f3d05069eaed8351d3987f7404dff8caef98b0f06677a162fd3d86d8d1e7f5df`
and `ev_f66097014d3409563cfae9d457ba8d494cd60faf60256ad61c767439122ae3a0`
(`FUN_00427120` pseudocode and assembly),
`ev_8fba1df573b3189c9eac6d16e90e2f34157e366c076edf3f0fbe79f8e5d48252`
(`FUN_00447a30` thunk resolution),
`ev_f58f35c9dc7fc86befc1e770e3c7db75a5cdd0cbfdf7b8fc6b201f7e24ac2030`
(`FUN_00444750` pseudocode), and
`ev_19422a54084e689ba9d1a16325470bc9bcccc591344bed2185d5a6e0bf77085b`
(`FUN_00444d30` pseudocode). No Wine or runtime capture was used.

## Manual native Time Trial check

Run the native viewer with a local display to inspect a selected course/model
start. Course IDs are the 35 zero-based resource IDs; model rows are the
existing picker rows 0–7.

```sh
build/dev/mcr_race_viewer \
  --dat extracted/asphalt-duell/datfile.dat \
  --exe original/asphalt-duell/AsphaltDuell.exe \
  --course 11 --model 2 --variant 0 --drive --size 640 460
```

The C2/resource-11 model-row-2 native run printed
`slot=1 slot_selection=selector3-literal-descriptor`, position
`(7.20785302,-8.25437642,0)`, yaw `-3.14159274`, and
`contact=on-ground-assumption`. This is native output from the implemented
rule; it does not claim an immediate original post-seed or ground-contact
match.

## Validation boundary

The focused synthetic regression covers byte offsets, slot decoding, and
out-of-range access. The local DAT asset test validates the 35 resource blocks
and the native Time Trial initializer for all 35 courses × 104 models,
including reset and bounded camera projection. If the hash-pinned archive is
missing, the asset test reports a skip. Native asset coverage does not replace
the bounded original trace or establish original pose/contact/camera parity.
