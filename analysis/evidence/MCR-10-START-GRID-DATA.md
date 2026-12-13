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

`tests/simulation/original_physics_test.cpp` checks model-2 `+0x80c`, `+0x7dc`, the C2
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

## Selector-3 post-seed pose path (static x86, 2026-11-16)

Scope: read-only static analysis of the pinned `AsphaltDuell.exe` (SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`). REA's
Ghidra provider was unavailable (installed 12.2; REA accepts 12.1.x), Hopper was
not installed, and IDA and Kuna were not configured. Instructions were read with
GNU objdump 2.47 and grepped by function body, so coverage is not exhaustive.
Addresses are VAs (RVA = VA - `0x400000`). No Wine or game run. Labels: *observed*
(instruction read), *inferred*, *unverified*.

Setup facts (observed): FUN_00422290 (RVA `0x22290`) stores descriptor literal
`1` at `[esp+0x18]` (`0x4222c3`), sets `[coord+0x16e0]=1` (`0x4222cd`),
`[coord+0x413ef]=1` (`0x4222df`) and `[coord+0x16d8]=1` (`0x422303`). Driver row
`i` record is `D_i = coord + 0x234b8 + i*0xbb8`; the calls below use `ECX=D_0`.

### 1. Ordered writes (question 1)

Pass 1 is FUN_0041fce0 (RVA `0x1fce0`), called at `0x4224bd`, row 0, slot 1:

| VA | Writer | Fields written, D = `D_0` |
|---|---|---|
| `0x41fd78` | FUN_00408110 | `+0x7dc` center; `+0x80c` half-extent (float32, store at `0x4081e3`) |
| `0x41fd92` | FUN_0040c100 (`&XYZ[slot]`) | `+0x6f8` X, `+0x700` Y, `+0x708` Z (doubles, `0x40c10d/0x40c116/0x40c129`); `+0x7bc=0`; 24 copies of XYZ at `+0x448..+0x564` |
| `0x41fda3..0x41fdc0` | inline x87 | `+0x770` yaw (double, from float); `+0x750` cos(yaw); `+0x758` sin(yaw) |
| `0x41fdc3..0x41fdf8` | inline | `+0xac4=-1`; `+0xac8=coord+0x41420`; `+0xacc=0`; `+0xad4`,`+0xad8=coord+0x8424`; byte `+0xad0=1`; byte `+0xad1=0` |
| `0x420065` | FUN_0040d440 (4 args, `ret 0x10`) | `+0x6f8 -= h*cos(yaw)`, `+0x700 -= h*sin(yaw)` (`0x40d4ef..0x40d500`, `h` = float `+0x80c`); `+0x708` unchanged; `+0x56c` 3x4 matrix = Rz(yaw) (`0x40d502..0x40d525`); plus stores to `+0x8bc/+0x8c0`, `+0xac0`, and others whose meaning is unidentified |

Pitch and roll (`+0x780`, `+0x788`) and grip (`+0x8b0`, `+0x8b4`) have no
writes in the pass-1 or pass-2 bodies (observed).

Pass 2 is the common tail of FUN_00422290, reached after the call at `0x422501`
returns 0 (see section 3):

| VA | Writer | Effect |
|---|---|---|
| `0x4228e2` | FUN_00408110 | re-stores `+0x7dc`/`+0x80c` |
| `0x4228fa` | FUN_0040c100 (`&XYZ[1]`) | resets X/Y/Z to raw slot values, discarding any update movement |
| `0x422905..0x422938` | inline | `+0x770`, `+0x750`, `+0x758` (yaw/cos/sin) |
| `0x42290e..0x42292a` | inline | zero dwords `+0x738`, `+0x73c`, `+0x740`, `+0x744` (pass 1 does not write these) |
| `0x42293e..0x422986` | inline | `+0xad4/+0xad8`, `+0xac4`, `+0xac8`, `+0xacc`, byte `+0xad0=1`, byte `+0xad1=0` |
| `0x4229a0` | FUN_0040d440 (**3 pushes**) | XY correction again on the fresh raw XY |
| `0x4229a5` | FUN_0041efe0 | second update entry |

No seed write touches `+0x7b0` or `+0x708` after pass 1 except through the first
update (section 3).

### 2. Seed-time camera (question 2)

- `0x41fcfb`: FUN_00423590 with `ECX = CAM = coord+0x843c`, before the row loop.
  It reads the model object (`coord+0x1a9a4`), course floats (`+0x3808`, `+0x380c`,
  `+0x3818`), and the constant `0.7f` (`0x3f333333`), and calls FUN_00417690 per
  row. It does not read driver pose in the parts inspected.
- `0x4235f1` calls FUN_00423600(CAM) (heads only read). It passes camera constants
  `0xbf490fdb`, `0xbf9c61aa`, `0x438ccccd` to FUN_00439b20 (`ECX = coord+0xdef0`).
- `0x4227b8` (common path, after update 1 and before pass 2): FUN_00407810 with
  `ECX = coord+0x3a334` stores CAM at `+0x13cc` and the **pointer** `D_0` at
  `+0x13d0`. The camera therefore references the driver record rather than copying
  its pose.
- `0x4228a0` calls FUN_00423600(CAM) again before pass 2.

Inferred: camera pose is read from `D_0` at its own update. Unverified: the
bodies of FUN_00423600 and FUN_00439b20 beyond their heads, and when the first
camera frame reads `D_0`.

### 3. Between seed and first update (question 3)

- After pass 1, `0x4224fa` calls FUN_0040e6a0 (`ECX=D_0`; writes `+0xa58`,
  `+0xa5c`, `+0xa68` only).
- `0x422501` calls FUN_0041efe0. Its prologue writes coordinator fields only.
  For each driver it calls FUN_0040d2b0(zero controls) at `0x41f0eb`
  (`ret 0xc`, `0x40d2b0..0x40d32e`; no XY/Z/yaw writes). It then calls
  FUN_004201b0 unconditionally at `0x41f103`, with no gate on the call itself.
- Observed: no XYZ, yaw, pitch, roll or Z write exists between pass-1 `0x420065`
  and the first `0x41f103`. At that moment `[16d8]=1` (`0x41f04d` selects
  `[coord+0x41014]=0xf0`). FUN_004201b0's zero-control loop is gated on
  `[16d8]==2` (`0x4201c9`), so it is skipped. The `[16d8]=2` store is in a
  different function (FUN_004229f0, `0x422a12`), not FUN_00422290.
- Therefore the first update sees pass-1 pose: `X = slot.x - h*cos(yaw)`,
  `Y = slot.y - h*sin(yaw)`, `Z = slot.z`, `yaw = slot.yaw`.
- Pose writers inside that first update, in static order (observed):
  pairwise FUN_0040d9b0 at `0x4202bd` (writes X/Y at `0x40e039/0x40e049`
  and yaw at `0x40e1b4`); ground query FUN_004083f0 (no pose stores);
  FUN_0040a0a0 at `0x42032f`, which copies `[D+0x7b0]` into `+0x708` (Z) at
  `0x40a5a5/0x40a5ab`, writes grip `[+0x8b0]` at `0x40a259` and `[+0x8b4]=0` at
  `0x40a43f`, and writes `+0x738/+0x740/+0x748`; barrier FUN_00409650 at `0x420344`
  (X/Y at `0x409ba5/0x409bb9`); skid FUN_0040b460 (no pose stores).
- **Open:** FUN_0041efe0 returns 0 (`0x41f3bf`), 3 (`0x41f386`), -1
  (`0x41f3b4`) or a stack value (`0x41f3a1`). Whether pass 2 runs depends on
  the return at `0x422506`, which static reading does not resolve.
- **Arity anomaly (unverified):** the pass-2 call at `0x4229a0` pushes 3 dwords,
  but FUN_0040d440 is `ret 0x10` (`0x40d7b5`) and reads `[ebp+0x14]`. If pass 2
  runs, ESP would be off by 4 after the call. This may mean the pass-2 path is
  rarely reached or the call site is mis-typed in this build.

### 4. Comparison with native `make_original_vehicle_start_state` (question 4)

| Field | Original (observed unless noted) | Native | Status |
|---|---|---|---|
| X | `slot.x - h*cos` (`0x40d4ef`), `h` from `0x408110` | same | match (native `h` not re-verified here) |
| Y | `slot.y - h*sin` | same | match |
| Z at seed | `slot.z` (`0x40c129`) | `pos_z = slot.z` | match |
| Z after update 1 | `[+0x7b0]` copied to `+0x708` (`0x40a5a5`) | `ground_z = slot.z` ("slot-z-assumption") | **discrepancy in mechanism**; numerically consistent on the DAT asset check (29,120 states, Z error 0, per notes) |
| yaw | `slot.yaw` as double (`0x41fda8`) | same | match |
| forward x/y | `+0x750/+0x758` cos/sin | `(cos, sin)` | match; `forward_z` not identified |
| pitch, roll | no seed write (`+0x780/+0x788`) | `0` | consistent; initial source unverified |
| contact | byte `+0xad0=1`, meaning unidentified | `on_ground` | **not established** |
| grip | no seed write; written in update (`0x40a259`, `0x40a43f`) | `grip_state=1` | **no seed-time support** |
| velocity | `+0x738..+0x744` zeroed in pass 2 only | `0` | matches only if pass 2 runs |

Native struct comments (`+0x6f8..+0x788` as a contiguous layout) do not match the
observed original offsets (e.g., original yaw is `+0x770`). This is a
documentation risk only.

Discrepancies to resolve before claiming parity:
(a) the native ground Z is an assumption where the original takes a terrain
value inside update 1;
(b) the original runs update 1 before a re-seed (if the return at `0x422506` is 0),
which resets XYZ and discards update 1's displacement in those fields, and the
native model does not reproduce that;
(c) the original's start grip and contact flags are not established.

### Smallest runtime experiment still needed (not run)

One GDB session on the isolated runner, with raw numeric addresses (the
2026-11-16 symbolic probe failed on arithmetic):
1. Break at `0x422506` and print `eax`. This decides whether pass 2 runs.
2. At `0x422501` and `0x422506`, and at first `0x4201b0` entry, dump `D_0`
   (`coord+0x234b8`): `+0x6f8`, `+0x700`, `+0x708`, `+0x770`, `+0x750`,
   `+0x758`, `+0x80c`, `+0x7dc`, `+0x7b0`, byte `+0xad0/+0xad1`,
   `+0x8b0/+0x8b4`, `+0x780/+0x788`, `+0x738..+0x744`.
3. A hardware watchpoint on `D_0+0x6f8` (8 bytes) from `0x41fce0` to `0x4229a5`
   lists every writer VA. This settles question 3 directly.

### Limits

Static only; no REA/Ghidra output used; no new runtime evidence. Field meanings
for most unnamed offsets are unverified. The FUN_00423600/FUN_00439b20 bodies,
the FUN_0041efe0 return values, and the FUN_004201b0 integration body were not
fully read.


## Original-runtime seed-to-first-update capture (2026-11-17)

Authorized isolated Wine/Xvfb runs (hash-verified ISO, network isolation, no
driving input). The probe's earlier GDB failure was a script bug, not a game
fault: `$ebx`/`$ebp` are `void*`, so the driver-row subtraction was invalid.
The registers are now cast to integers. Raw logs are under the ignored
`analysis/raw/mcr10-start-grid/` (`a1-seed-trace-m2`, `seed-c15-m2`,
`seed-c11-m2`). The A1 model-0 rerun failed at Wine CD-ROM registration before
the game started and produced no data.

**Observed.** In every run the selector-3 seed call at VA `0x4224bd` passed
descriptor pointer `0x1f52a4`; the driver row-0 object was `0x21a614` and the
first-update entry `0x4201b0` (tick 0) saw the post-correction pose below.
`D = pre-correction slot pose (0x420063)`, `post = after FUN_0040d440 (0x42006a)`.
After the first update the driver yaw is rewritten (not merely wrapped): A1 reads `1.570796327`, C2 `3.141592654` and D1 `5.89048622625`, i.e. float64 values within 0.4 float32 ulp of the seed yaw modulo 2π; native keeps the float32 slot yaw, so first-update yaw agreement is within float32 tolerance only.

| Course (model row 2) | Pre (slot 1 XYZ, yaw) | Post-correction XYZ | Native `--drive` XYZ |
| --- | --- | --- | --- |
| A1 (0) | `(-0.0214780, -2.35, 0)`, 1.5707964 | `(-0.0214780, -2.4999501, 0)` | `(-0.0214780, -2.4999501, 0)` |
| C2 (11) | `(7.0579028, -8.2543764, 0)`, -π | `(7.2078530, -8.2543764, 0)` | `(7.2078530, -8.2543764, 0)` |
| D1 (15) | `(-1.1554269, 8.5833988, 0)`, -0.3926991 | `(-1.2939628, 8.6407823, 0)` | `(-1.2939628, 8.6407823, 0)` |

Correction shift equals `+0x80c` (0.149950206) along `-(cos,sin)(yaw)`,
matching `FUN_0040d440` at `0x420065`. C2 pre-pose equals DAT slot 1 (slot 0 has
y=-8.0244). Z is 0 and unchanged through the first update.

**Objects and selector (resolved).** `FUN_0041ac40` dispatches on `[ebp+0x3034]`
at VA `0x41aec8`, where `ebp` (observed `0x252fc4`) is the session object that
holds the menu-chosen mode: selector 3 in every run. The pinned-EXE jump table at
`0x41b0cc` maps selector 3 to `0x41af88`, which does
`lea ecx,[esp+0x7b4]; call 0x422290` (`0x41af94`). That `ecx` object is the
**live race coordinator**, a large stack-resident object in `FUN_0041ac40`'s
frame: it is the same address (`0x1f715c`) the probe's coordinator scan reports
at ticks 1-6 of every run, it carries the selected course at `+0x414b0`, and it
holds the drivers at `+0x234b8`. Its own `+0x3034` reads 0 (the dispatcher's
object, not the race coordinator, holds the selector), so the earlier
"selector read from a different object" concern is explained by design.
Selectors 1/5/6 map to `0x41aef3` (the `[0..7]` path), 7/8/9 to
`0x41af29/3a/4f`. The dispatch-time dumps use the session object and are
invalid for participants and camera; dumps after `0x420063` use the race
coordinator and are valid. The selector's source is the menu configuration:
`FUN_00450260` fills a config struct whose field `+0x14` (defaulted to 1 at
`0x45017d`) `FUN_00418da0` copies into `[ebp+0x3034]` at `0x418e43`; the only
immediate writes to `+0x3034` are 5 (`0x418c18`, `0x418f56`) and 1 (`0x419315`).

**More models and a G course.** Model row 5 on A1: pre `(-0.0214780, -2.35)`,
post `(-0.0214780, -2.4930966)`, extent `0.143096685`; native `--model 5`:
`(-0.0214779761, -2.49309659)`. Model row 7 on G1 (resource 30): pre
`(0.2656137, 3.9894385)`, post `(0.2656137, 3.8546133)`, extent `0.1348252`;
native `--model 7`: `(0.265613741, 3.85461333)`. Both match to float32.
Coverage is now rows 0-2, 5, 7 over leagues A, C, D, G.

**Model rows 3, 4, 6 (observed).** B1 row 3: post `(-0.5195999682, 0.7653602213)`,
extent `0.136006847`; E1 row 4: `(-6.8345169962, -7.8862431645)`, `0.136243165`;
F1 row 6: `(-4.5431628166, -5.2020108551)`, `0.139433607`. Native `--model 3/4/6`
gives `(-0.519599968, 0.765360221)`, `(-6.834517, -7.88624316)`,
`(-4.54316282, -5.20201086)` with identical extents. Model rows 2-7 now have
original samples (rows 0-2 from the saved A1 tick-0 poses), over one stage in each of leagues A-G (7 of 35 courses).

**Camera origin parity (observed).** The capture manifests record the renderer's
raster origin shortly after the first draw (ticks 1-6, delta `(0,0)`, unchanged
at the late sample). Native `--drive --course N --model R` prints
`drive_camera=origin=` and equals the original in all seven cases:
A1 row 5 `(5143,1925)`, B1 row 3 `(5693,1743)`, C2 row 2 `(5454,3444)`,
D1 row 2 `(7112,1342)`, E1 row 4 `(2710,1903)`, F1 row 6 `(3701,1904)`,
G1 row 7 `(6461,1793)`. Native `vector_source` is still the inferred
`OriginalVehicleState.forward`; image-level framing parity is separate.
Seed-time camera inputs: view matrix `199.121277, 199.121277, 0, 0 /
-68.1034851, 68.1034851, 264.617432, 0` (equal to native
`original_race_camera_matrix`) and view shift equal to the course metadata
offsets (C2 `(-5973.63818, 2617.61304)`, D1 `(-5973.63818, 2251.87939)`,
pinned in `tests/formats/course_payload_asset_test.cpp`). The raster origins hold the
`-4000000` sentinel until the first draw.

**Contact/grip (observed + static).** Row init (`0x407e86/0x407e8c`) sets
`+0x8b4 = +0x8b5 = 1`; the trace shows them unchanged through the first update,
with `+0x8b8 = 0x78` and `+0x8bc = 0.6f`. The dynamics branch on
`+0x8b4 == 0` as the sliding case (`0x408eb6`), the collision/skid code clears it
(`0x409df2`, `0x40d294`), and skid emission runs only when it is 0
(`0x40b573`); native `grip_state` follows the same rule (value 1 at start).
The byte at `+0x7a5` is 2 at seed, at first-update entry and exit, and gates the
dynamics ground branch (`0x408eb8`: zero skips it). `+0x7a0` is 0 at seed and
1.0f after the first update; Z (`+0x7b0`) stays 0. Native seeds
`contact_state = on_ground`, `grip_state = 1`, `ground_z = slot.z`, consistent
with these observations. The name of the `+0x7a5` field remains inferred.

**Remaining caveats.** (1) The Zeitfahren menu click is not directly
instrumented: with the debugger attached at second 50 the breakpoint at
`0x418e43` fires once with value 1 and the dispatcher later reads 3, with no
identified writer in between (see the selector-write paragraph below; runs
attached later never see that write). Selector 3 (not the default 1) is
observed on the session object in every run routed through the Zeitfahren radio
(screenshot `ui-mode-93s.png`, click `(530,410)`), which is an association, not
a traced event. (2) The `+0x7a5` field name and any use of its value 2 beyond the
zero test are inferred. (3) Image-level framing was compared only as background raster agreement (see
the framing paragraph below), not frame-locked. (4) The possible second
`FUN_0040d440` pass at `0x4229a0` was not reached at race start in any run (see
the second-pass paragraph).

### Image-level framing and second-pass findings (2026-11-17)

**Framing (observed).** For each of the seven runs (A1 row 5, B1 row 3, C2,
D1, E1 row 4, F1 row 6, G1 row 7) the original runner screenshot
(`*-picker-146s.ppm`, 1024x768, viewport at (0,0)) was compared with the native
`--drive --drive-capture-at 0` frame (640x460) per pixel, tolerance +/-8 per
channel. Agreement: 97.9, 97.3, 96.8, 97.5, 97.1, 97.4, 97.0 percent. Negative
controls on D1: against native C2 5.4 percent, native G1 2.4 percent; an 8-pixel
x or y shift of the correct pair drops it to 27.8 and 23.5 percent. The residual
(~2.5 percent for D1, bounding box x 9-593, y 0-244) is the vehicle, shadow and
overlay region, whose fidelity is outside this goal. The background raster
agreement therefore supports the camera framing for one stage in each of the
seven leagues (7 of 35 courses); it is background raster agreement, not a
frame-locked or full-image parity claim. The screenshot is not frame-locked to the memory reads
(8 seconds after the start click, car stationary; the manifests show the origin
unchanged at the late sample).

**Second `FUN_0040d440` pass (observed, bounded).** The probe now breaks at
`0x422506` (return of `FUN_0041efe0`) and `0x4229a0` (second pass). Neither
fired through the first update and the later capture point, while the first
update completed. `FUN_0041efe0` therefore runs the race from the first update
onward; the second pass is reached only after it returns. It does not run at
race start.

**Selector write (observed).** With the helper attached at runner second 50,
the breakpoint at `0x418e43` fired once: `selector_value=1`, menu config
`0x252fa4`, session object `0x252fc4`; the dispatcher then reads 3 from the same
object. The immediate writes to `+0x3034` are 1 and 5 only, so 3 is stored by
code that writes through a pointer to the struct at `+0x3034` (the
`FUN_00419580` call to `FUN_0041cd70` passes that pointer). A hardware
watchpoint armed from Python was accepted by the debugger stub but reported no
hits, so the exact writing instruction is **not** identified.

**Control route attempt (negative result).** A control run with the same route
minus the Zeitfahren click (`--skip-zeitfahren`, helper attached at second 50)
did not reach a race: the game process exited with status 1 before the
coordinator scan, so no selector value was produced
(`analysis/raw/mcr10-start-grid/control-no-zeitfahren/`). The Neue Meisterschaft
flow needs its own navigation script, which is not built. The Zeitfahren link
to selector 3 therefore remains an observed association (selector 3, not the
default 1, on every Zeitfahren-routed run, with the radio click and label
visible in `ui-mode-93s.png`), not a traced event or a controlled comparison.

**Selector change localized (observed, 2026-11-17).** Brackets added to the probe
(`MCR10_SELECTOR_BRACKET`, helper attached at second 50, three captures under
`analysis/raw/mcr10-start-grid/seed-c0-m2-bracket*/`) print the session
object's `+0x3034` around the calls in `FUN_00419000` and `FUN_0041ac40`:

| Site (pinned EXE VA) | Selector |
| --- | --- |
| `0x418e43` config copy | writes 1 (config default) |
| before / after `call 0x42e2b0` (`0x419150`/`0x419155`) | 1 / 1 |
| before `call 0x447a30` (`0x419159`) | 1 |
| after `call 0x447a30` (`0x41915e`) | **3** (returns 1) |
| before `FUN_00419580` (`0x419347`), `FUN_0041eca0` (`0x41aca0`/`0x41aca5`) | 3 / 3 / 3 |
| `FUN_0041ac40` dispatch (`0x41aec8`) | 3 |

The instruction range `0x419155-0x419347` contains no store to `+0x3034` (the
only immediate writes anywhere are 1 and 5), so the 1 to 3 change is made
through the pointer to `&selector` that `0x42e2b0` was given, inside the modal
UI run `FUN_00447a30` (its handlers execute while the Einzelspieler screen with
the Neue Meisterschaft / Zeitfahren radios is open). This replaces the earlier
"no identified writer in between": the change is localized to that UI call. The
individual handler instruction that stores 3 and the click event itself are still
not traced, and the control route (no Zeitfahren click) could not be run, so
"Zeitfahren radio sets 3" remains the only consistent explanation, not a
controlled comparison.

**Ground-contact flag `+0x7a5` (static, complete writer list).** The EXE has four
stores to `[row+0x7a5]`: `0x407cfa` (row init, value 2), `0x40a379` (value 0,
immediately after the slope/height test that also negates `+0x7bc`),
`0x40a446` (value 0, together with `+0x8b4 = 0`) and `0x40a561` (value 2, after
the ground-height/pitch/roll update `+0x780/+0x788/+0x748` in `FUN_0040a0a0`).
No other value is ever written. The readers (`0x4088a8`, `0x408b6c`,
`0x408c28`, `0x408d1a`, `0x408e29`, `0x408eb8`, `0x408f8c`, `0x40934a`, ...) all
test zero versus nonzero, and `FUN_00408590` skips its ground branch when it is
zero (`0x408ec4`). So the flag is a two-state ground-contact flag: 2 means
grounded, 0 means airborne. The trace observed 2 at seed, at first-update entry
and at first-update exit in every run, and the native Time Trial seed sets
`contact_state = on_ground` with the same gating (`!= airborne`). Together with
`+0x8b4 = 1` (grip, not sliding) and Z = 0 this closes the seed-time
ground/contact gate; native's intermediate `landing` state has no original
counterpart in the observed writers and is not exercised at start.

**Handler search dead ends (static, 2026-11-17).** `0x42e2b0` stores its third
argument (`&selector`, from `FUN_00419000`/`FUN_00419580`) at UI-object field
`+0x1778` (`0x42e338`). The only dereference of that field in this class is at
`0x42fb00-0x42fb11`, which writes 0 to `[ptr]` and `[ptr+4]` (the cancel path);
its accept path (`0x42fb52`) copies eight dwords into `[obj+0x1754]` (the
profile pointer), not into the selector. `FUN_0041cd70` keeps a pointer to the
same struct at `+0x8fa4` but only indexes it for reads in the ranges inspected.
So the instruction that stores 3 is in a handler not reached through these
fields. Remaining smallest experiments: (a) a debug-register or software
watchpoint on the selector address across the pump window with the click
scripted at a known time (winedbg's hardware watchpoints reported no hits, and
single-stepping the whole pump is too slow for the click timing), or (b) a
controlled Neue Meisterschaft route (the control attempt exited before the race)
to show the selector differs without the Zeitfahren click.

**Control route with brackets (negative result, 2026-11-17).** The route minus
the Zeitfahren click, with the selector brackets and helper attached at second
50, shows selector 1 before the modal call at `0x419159` (same as the
Zeitfahren runs) and then the game exits with status 1 inside that call: there
is no `after` bracket and no race. The probe's own trailing error is the
expected consequence (it prints post-update state that was never reached). The
run is under `analysis/raw/runtime-traces/mcr03/followup/20261117T032519Z-388021/`
(ignored). It shows the dialog cannot complete through this route without the
Zeitfahren selection, but it does not give a selector value, so it is not a
controlled comparison either.

**Call-tree change detection attempt (negative result, 2026-11-17).** The probe
can now take a list of call-return sites (`MCR10_EXTRA_SITES` or
`analysis/raw/mcr10-start-grid/selector-sites.txt`, read inside the isolated
runner) and report the first site at which the session selector differs from
its last value. A static call tree rooted at the pump `FUN_00447a30` gave 18, 79
and 227 sites at depths 2, 3 and 4. The first run (sites not visible inside the
runner) saw none; with the sites visible, the game process exited with code 1
at depths 3 and 4 before the selector write, so some statically derived
return sites (objdump call lines can come from data bytes) are not safe
breakpoint addresses. No change report was obtained. A safe next attempt would
validate each site against known function starts (for example from the REA
Ghidra project once that provider runs) before inserting it.

### Zeitfahren to selector 3: controlled comparison (2026-11-17)

**Root cause of the earlier crashes.** `0x447a30` is only a thunk (`jmp
0x427120`); the first call tree was built from unrelated bytes after it. Rooted
at the real pump `FUN_00427120` and using recursive descent (reachable
instructions only), the call tree has 14-17 direct call-return sites. The
probe's change detector (`MCR10_EXTRA_SITES`, or an in-repo
`analysis/raw/mcr10-start-grid/selector-sites.txt`; the file is not kept so
default runs are unaffected) printed the first site at which the session
selector changed.

**With the Zeitfahren click (observed).** Epoch times from one run: the
`game-mode-selection` click at 299.629; pump `FUN_00427120` entered at 306.877
(selector 1); Zeitfahren click `(530,410)` at 307.604; OK click `(443,449)` at
313.609; selector change `old=1 new=3` first seen at site `0x4271da` (return of
`call 0x4267d0`, the modal loop body) at 316.818; the pump then returns 1 at
`0x41915e`. The selector read 1 at every loop-site hit between the Zeitfahren
click and about 3.2 s after the OK click, so the radio click itself does not
store it: the dialog stores the chosen mode when OK is accepted.

**Without the Zeitfahren click (control, observed).** Same route, same attach
(second 50), same sites: pump entered at 487.723 (selector 1), OK click at
495.382, later route clicks until 505.380, and the process exited with status 1
at about 538.6 (roughly 43 s after OK). No selector change was reported, the
pump never returned, and no race started. The only difference between the two
routes is the one Zeitfahren click, so selector 3 is committed at OK only when
Zeitfahren was selected, and OK does not complete the dialog otherwise (in this
profile). This is a controlled comparison, not a trace of the individual store:
the instruction that writes 3 inside the dialog's accept handling (reached
through virtual calls) is still not identified.

### Original-derived 35-course matrix (2026-11-17)

All 35 course resources were captured in the isolated original runtime (28
additional runs, one per remaining course, one attempt each per the batch log;
model row = course mod 8 for those 28, and together with the seven earlier
captures every model row 0-7 is sampled), then compared with native `--drive` by
`analysis/scripts/compare_mcr10_original_matrix.py`. For each case the check
requires: the original's selected course ID equals the requested resource; the
pose after `FUN_0040d440` (`0x42006a`) matches native within 2e-8 in XYZ and yaw;
`+0x80c` matches within 2e-9; and the original renderer raster origin equals
native `drive_camera=origin=` exactly. Result from the committed script (viewer
stopped with SIGINT so its buffered output is kept; an earlier SIGTERM variant
lost one native capture, course 19, which passed on a manual rerun): 35 of 35
PASS, maximum position difference 4.95e-9, maximum yaw difference 4.75e-9,
extents identical at the 9-digit print precision. The 9-digit native print is
the precision floor; an independent QA pass recomputed 19 cases natively and all
35 from the DAT start records and agreed.

| Course | Model row | Result | max pos diff | yaw diff | extent diff | camera origin (original = native) |
| --- | --- | --- | --- | --- | --- | --- |
| 0 (A1) | 5 | PASS | 4.69e-11 | 5.06e-10 | 0.00e+00 | (5143,1925) |
| 1 (A2) | 1 | PASS | 4.95e-09 | 5.06e-10 | 0.00e+00 | (5755,2259) |
| 2 (A3) | 2 | PASS | 1.76e-09 | 5.06e-10 | 0.00e+00 | (3962,1999) |
| 3 (A4) | 3 | PASS | 7.07e-10 | 0.00e+00 | 0.00e+00 | (4211,2281) |
| 4 (A5) | 4 | PASS | 3.73e-09 | 0.00e+00 | 0.00e+00 | (5826,2152) |
| 5 (B1) | 3 | PASS | 2.67e-10 | 5.06e-10 | 0.00e+00 | (5693,1743) |
| 6 (B2) | 6 | PASS | 1.47e-09 | 5.06e-10 | 0.00e+00 | (5018,1889) |
| 7 (B3) | 7 | PASS | 2.85e-09 | 5.06e-10 | 0.00e+00 | (5048,2750) |
| 8 (B4) | 0 | PASS | 6.93e-10 | 5.06e-10 | 0.00e+00 | (6261,2547) |
| 9 (B5) | 1 | PASS | 1.45e-09 | 5.06e-10 | 0.00e+00 | (5228,1795) |
| 10 (C1) | 2 | PASS | 4.76e-09 | 5.06e-10 | 0.00e+00 | (5767,2534) |
| 11 (C2) | 2 | PASS | 4.55e-09 | 1.01e-09 | 0.00e+00 | (5454,3444) |
| 12 (C3) | 4 | PASS | 4.57e-09 | 5.06e-10 | 0.00e+00 | (5962,2877) |
| 13 (C4) | 5 | PASS | 2.07e-09 | 4.75e-09 | 0.00e+00 | (4719,2089) |
| 14 (C5) | 6 | PASS | 2.47e-09 | 5.06e-10 | 0.00e+00 | (3238,1753) |
| 15 (D1) | 2 | PASS | 4.29e-09 | 3.73e-10 | 0.00e+00 | (7112,1342) |
| 16 (D2) | 0 | PASS | 4.49e-09 | 5.06e-10 | 0.00e+00 | (4994,1473) |
| 17 (D3) | 1 | PASS | 3.13e-09 | 5.06e-10 | 0.00e+00 | (3610,1918) |
| 18 (D4) | 2 | PASS | 5.28e-11 | 5.06e-10 | 0.00e+00 | (5488,2042) |
| 19 (D5) | 3 | PASS | 2.53e-09 | 1.01e-09 | 0.00e+00 | (3775,2981) |
| 20 (E1) | 4 | PASS | 4.54e-09 | 5.06e-10 | 0.00e+00 | (2710,1903) |
| 21 (E2) | 5 | PASS | 3.41e-09 | 5.06e-10 | 0.00e+00 | (4665,1694) |
| 22 (E3) | 6 | PASS | 2.09e-09 | 1.01e-09 | 0.00e+00 | (6825,2455) |
| 23 (E4) | 7 | PASS | 2.61e-09 | 5.06e-10 | 0.00e+00 | (3979,1959) |
| 24 (E5) | 0 | PASS | 1.20e-09 | 5.06e-10 | 0.00e+00 | (4926,2110) |
| 25 (F1) | 6 | PASS | 4.92e-09 | 5.06e-10 | 0.00e+00 | (3701,1904) |
| 26 (F2) | 2 | PASS | 7.13e-10 | 5.06e-10 | 0.00e+00 | (5327,2254) |
| 27 (F3) | 3 | PASS | 4.82e-09 | 4.73e-09 | 0.00e+00 | (5690,1863) |
| 28 (F4) | 4 | PASS | 2.73e-09 | 5.06e-10 | 0.00e+00 | (6672,2263) |
| 29 (F5) | 5 | PASS | 1.30e-09 | 5.06e-10 | 0.00e+00 | (7509,3024) |
| 30 (G1) | 7 | PASS | 3.94e-09 | 5.06e-10 | 0.00e+00 | (6461,1793) |
| 31 (G2) | 7 | PASS | 3.41e-09 | 5.06e-10 | 0.00e+00 | (7299,2609) |
| 32 (G3) | 0 | PASS | 4.90e-09 | 5.06e-10 | 0.00e+00 | (4482,2242) |
| 33 (G4) | 1 | PASS | 1.12e-09 | 5.06e-10 | 0.00e+00 | (3710,2242) |
| 34 (G5) | 2 | PASS | 4.46e-09 | 5.06e-10 | 0.00e+00 | (4674,2899) |

Limits of this matrix: it checks seed pose, model extent and camera raster
origin per course; it does not compare images, driving, or contact beyond the
seed (see the contact and framing paragraphs above). Raw captures stay under the
ignored `analysis/raw/mcr10-start-grid/matrix/`.

**Control replicate (observed, course 15, model row 2).** Same no-Zeitfahren
route with the change-detection sites: pump entered at epoch 1794894914.239
(selector 1), OK click at 921.036, further route clicks until 934.042, and the
process exited with status 1 at about 970.5 (about 49 s after OK). No selector
change was reported and the pump never returned, matching the course-0 control
(about 43 s). Two controls without the click against the Zeitfahren runs in which
the selector reads 3 at dispatch on all 35 captures and, in the instrumented
run, changes 1 to 3 at the OK commit. The individual store instruction (reached
through virtual dispatch) remains unidentified.

### Seed-time ground/contact across all 35 original captures (2026-11-17)

The probe's ground-region dump (`+0x7a0..+0x7af`, `+0x7b0` float, and `+0x8b0..`)
was taken at `FUN_004201b0` entry and exit in the original runtime for every
course resource (four earliest captures, courses 0, 11, 15 and 30, were
re-captured into `analysis/raw/mcr10-start-grid/matrix/`; every course has at
least one capture with the dump, though not every older directory has it). In
every course, at both points: byte
`+0x7a5 = 2`, bytes `+0x8b4 = +0x8b5 = 1`, and the float at `+0x7b0` (ground Z)
is 0.0. There are no exceptions, so the seed-time ground-contact state is the
same for every course and model row sampled (rows 0-7). This is observed
behaviour and does not depend on the inferred field names; the static writer and
reader audit above shows `+0x7a5` can only hold 0 or 2 and that the dynamics
branches on zero versus nonzero. Native seeds the matching state
(`contact_state = on_ground`, `grip_state = 1`, `ground_z = slot.z`; slot Z is 0
on all 35 courses per the asset test).

### Zeitfahren click to selector store: identified (2026-11-17)

**Observed chain (isolated original runtime, helper attached at second 50).**
1. Route click `(530,410)` (the Zeitfahren radio) is injected at epoch
   1794897725.077 in the final run (earlier run: click 531.226).
2. The modal loop `FUN_00427120` (`call 0x4267d0` body, standard
   Peek/Translate/DispatchMessage) dispatches a window message through the WndProc
   `0x426050`; its handler for custom message `0x466` performs the virtual call at
   `0x4279cb` (`call [eax+0x64]`). The Python probe (lazily armed at `0x419159`)
   recorded the first such call about 0.45 s after the click: `target=0x42eb50`,
   `this=0x24e6e8`, selector still 1.
3. `FUN_0042eb50` (dialog method, vtable slot `+0x64`) executes the store at
   VA **`0x42eee5`: `mov DWORD PTR [ecx],edx`**. A plain breakpoint there printed
   `store_address=0x255ff8 stored_value=3 old_value=1 dialog_this=0x24e6e8`;
   `0x255ff8 = 0x252fc4 + 0x3034` is the session selector. The change detector
   independently saw `old=1 new=3` 12 ms after the virtual call.
4. The pump returns after the OK click and `FUN_0041ac40` dispatches on 3.

**Static meaning of the store (pinned EXE).** `FUN_0042eb50` reads the control id
word at `[[arg+0x2c]+0x10]`; ids `0x436/0x437/0x438` map through the jump table at
`0x42f004` to radio index 0/1/2 (`0x42ed1b`, `0x42ed51`, `0x42ed57`, stored in
`[esp+0x10]`). The pointer `ecx = [esi+0x1754]` is the selector; the code reads
its current value and, if it is 1, 2 or 3 (`0x42ed2b-0x42ed3e`), stores
`[esp+index*4+0x20]` = {1, 2, 3} (built at `0x42ebf0-0x42ebf8`), otherwise
`[esp+index*4+0x2c]` = {5, 6, 7}. The three radios in order on the Einzelspieler
screen (Neue Meisterschaft, Meisterschaft laden, Zeitfahren, screenshot
`ui-mode-93s.png`) therefore store 1, 2 and 3, and Zeitfahren is the third
radio. The mapping is now observed (see the replicate below). Evidence limits
from the independent QA review that preceded the replicate: the chain combined
two runs (the virtual call and
the 1 to 3 change in the run with the click at 531.226, the store breakpoint in
the run with the click at 1794897725.077), the store breakpoint was observed in
two runs but there is no replicate with a printed control id, and the
earlier no-click runs (course 0: `20261117T030210Z-370229`,
`20261117T032519Z-388021`, `20261117T034945Z-414645`; course 15:
`20261117T055331Z-444546`) only show that the change detector
(armed at the pump loop, which did report the change in the click run) saw no
selector change and that the dialog never returned; the store probe was not
armed in them, so they are supporting, not a probe-level negative. The earlier
statement that the change happens "at OK" came from coarse pump-loop sites and
is superseded by the later runs, which show the store between pump entry and pump return,
with the click earlier; only run `20261117T063708Z-453527` times the virtual call
0.45 s after the click; the earlier timing difference is not otherwise
explained. The no-click durations quoted elsewhere (about 43 s and 49 s) are
derived from GDB-log file modification times and are approximate. Two early runs
that read the wrong driver base (`a1-seed-trace-m2` and
`20261117T020130Z-324411`) are excluded from the contact table.

**Replicate and probe-level negative (observed, course 15, model row 2,
2026-11-17).** The probe now also prints the dialog's control id and radio index at
the store (`[[arg+0x2c]+0x10]` and `[esp+0x10]`).
- *With the Zeitfahren click* (run `20261117T065130Z-459261`; clicks: mode screen
  1794898385.120, Zeitfahren `(530,410)` 393.119, OK 399.119):
  `MCR10_SELECTOR_STORE pc=0x42eee5 store_address=0x255ff8 stored_value=3
  old_value=1 dialog_this=0x24e6e8` and `MCR10_SELECTOR_STORE_CONTEXT
  control_id=0x438 radio_index=2`; the pump then returns and the dispatcher reads 3.
  So control `0x438` (radio index 2, the third radio, Zeitfahren) stores 3 as the
  static map predicts.
- *Without the click, store probe armed* (run `20261117T065420Z-460013`; clicks:
  mode screen 555.762, OK 569.763, later route clicks to 582.764): the breakpoint
  at `0x42eee5` never fired, the pump never returned, and the game exited with
  status 1 (GDB log ends at about 618.5). This is a probe-level negative: without
  the Zeitfahren click the selector store is not executed.
This closes the two residuals recorded in the independent QA verdict (no
replicate with a printed control id, no probe-level negative).

### Image-level framing across all 35 courses (2026-11-17)

`analysis/scripts/compare_mcr10_original_framing.py` compares each course's
original runner screenshot (`*-picker-146s.ppm`, 1024x768, viewport at the
top-left, 640x460) with the native `--drive --drive-capture-at 0` frame for the
same course and model row (a pixel agrees when every channel is within 8).
All 35 courses: match 96.5 to 98.4 percent (course 34 lowest, course 2 highest).
Negative controls per course: the best agreement of the same screenshot with any
other course's native frame is at most 19.8 percent, and an 8-pixel x or y shift
of the correct pair (four directions) gives at most 37.1 percent. The metric is
whole-crop agreement over the 640x460 crop, which includes the HUD (LAP badge and
timer) and the car; the residual 1.6 to 3.5 percent is mostly the HUD (68 to 90
percent of mismatched pixels per independent QA), plus the vehicle and shadow, and
the screenshots
are not frame-locked (taken 8 s after the start click with the car stationary and
the original origin unchanged at the late sample). This supersedes the earlier
seven-case framing figure: the whole-crop framing agrees with the original
on every course resource.

**Second probe-level negative (observed, course 30, model row 7, 2026-11-17).**
Run `20261117T070810Z-464447`, same route minus the Zeitfahren click, helper
attached at second 50, store breakpoint at `0x42eee5` present in the GDB command
file: the pump was entered with the selector at 1, clicks were the mode screen at
1794899386.961, OK at 1794899400.961 and later route clicks until about
1794899459.965, no
`MCR10_SELECTOR_STORE` line was printed, the pump never returned, and the game
exited with status 1 (GDB log ends at about 470.7). With the course-15 run above
this is two probe-level negatives against two runs (course 15 and the earlier
`20261117T065130Z-459261` replicate) in which the store fired with
`control_id=0x438 radio_index=2`.

**Terminology note.** Earlier sections of this note and QA matrix Updates 5-12 use
"background raster agreement" for the framing comparison. The metric is
whole-crop agreement over the 640x460 viewport (HUD and car included, not frame-
locked); the 35-course section above is the current statement, and the older
wording and the seven-case figures are superseded by it.

## Visual heading defect found by the owner (post-QA correction)

Observed by the owner: the car was only aligned with the grid when the course start yaw was the A1 one (north-east); on other courses it looked backwards or sideways and drove sideways relative to its drawing.
Cause: `src/app/native_race_viewer.cpp` drew the body, wheels and shadow at `yaw - start_world_yaw`, where `start_world_yaw` was the *current course's* start yaw. The captured projection matrices come from A1 (yaw pi/2, slot 1), so every course was drawn with the A1 orientation while physics used the true yaw. The numeric pose, extent and camera-origin matrix did not exercise rendering, so it passed.
Fix: heading is now `yaw - pi/2` (named constant `captured_projection_world_yaw`), independent of course and reset. Check: native `--drive --size 640 460 --drive-capture-at 0` crops vs original runner screenshots for courses 3, 8, 11, 15, 19, 26, 31 (distinct yaws) show the same body heading and placement within the grid box by eye. Not a pixel-parity claim: the body uses the A1 matrix as a diagnostic projection, so a few pixels of anchor/size difference remain. Dev 41/41 passes.

## Vehicle body placement recovered from original B1 captures (replaces the proxy)

The owner reported misaligned cars and wheels on non-A1 stages. Instead of tuning, the original renderer was probed: `capture_mcr10_start_state.py` (flag file `analysis/raw/mcr10-start-grid/body-trace.flag`) breaks at VA `0x424278` (FUN_00413700 return, the projected-body B1 site) during the real Zeitfahren start and logs the renderer matrices (`+0x184/+0x1c4/+0x204/+0x244`), wheel fields (`+0x280..+0x2cc`), `+0x2d0..+0x2fc` and every projected vertex record (stride 28).

**Observed (all captured pairs, `analysis/raw/mcr10-start-grid/body-c<course>-m<row>/`):**
- Body node xy minus camera origin is exactly (320,230) for every course and model: the model origin is pinned at a fixed screen point.
- The body is rotated about the prepared-space model origin (0,0), not the axle midpoint. With that pivot and the origin pinned, all compared projected vertices across all 15 `0x424278` captures (`c00 m2`, `c03 m5`, `c11 m2`, `c15 m0..m7`, `c19 m2`, `c22 m6`, `c26 m3`, `c30 m0`) match the original with `0.000-0.013 px` X difference, `0 px` Y difference, equal bounds, and `|dz_16_16| <= 256` (`c15` models 3/6/7 compared over all `210/258/220` records; `c22 m6` and `c26 m3` compared over the first `200` GDB-printed records).
- Renderer `+0x2e0` (loader `FUN_00417ae0`, stored at VA `0x417af9` from its sixth stack argument) reads 0 for models 1, 4, 6 and `0xffffffa7` (-89) for model 7. The caller table at VA `0x41e3c6-0x41e3f7` is zero for rows 0-6 and -89 for row 7.
- `FUN_004176d0` (VA `0x4176d0`): Z centre = min Z over all vertex records (`+0x48`, body plus wheel-ring records, whose ring-local minimum is 0) minus `+0x2e0`; it is subtracted only from the body vertices (`+0x298`). It also shifts wheel Y offsets (`+0x2b4/+0x2b8`) and the wheel height (`+0x2bc`; header -0.88 -> -0.2081 for model 6 with Z translation 172).

**Implementation:** `prepare_native_race_body_source_vertices` caps the body minimum with 0 (race path); the viewer passes the `+0x2e0` table value; the yaw pivot is the model origin and the reference anchor is the projected model origin, pinned at (320,230); the wheel height is adjusted by the Z translation. The earlier "source-minimum Z" baseline, axle pivot and AABB-centre anchor (correct only for DAT 261 at A1 yaw) are removed.

**Not covered (at time of initial B1 body capture):** superseded for shadows and multi-course body coverage by the reconstruction below.

## Reconstructed multi-model ground shadow & 7-direction verification (2026-11-17)

Static x86 disassembly of canonical `AsphaltDuell.exe`
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; REA Evidence
ID `ev_766084f7b04f36c50e59d7a3f9c2f24f9dc8c22dc75b7258269c1933fda94492`, parent
`ev_30d6e15e68796143cacd408362abc0f39463d381e801cf51b64de341b9f621a1`) recovers
the full per-model/per-pose ground-shadow pipeline, removing the earlier A1 quad
hardcode and bounds-centered fallback in `src/app/native_race_viewer.cpp`:

**Observed x86 behavior (`AsphaltDuell.exe`):**
- `0x41eee4` / `0x41ef2c..0x41ef98` -> `FUN_004234f0` -> `FUN_004237c0` -> `FUN_00413450`
  (`0x41358e..0x4136dc`): sun angles `(0.0f, +pi/4)` set directional light
  `(+10498, +10498, 0)` at `[ebx+0x128..+0x130]` and shadow sun-ray offsets
  `(+2560, 0, +2560)` at `[ebx+0x10c..+0x114]`.
- `FUN_004176d0` (`0x417810..0x417820`): updates `[esi+0x2bc]` (`adjusted_vertical_offset`)
  as `header[4] - z_center * (1.0f / 256.0f)`.
- `FUN_00417830` (`0x41784b..0x4178e6`): scans XY min/max across all `[esi+0x48]`
  records (`prepared->vertices` plus the 64 ring-local wheel vertices) and computes
  `z_corner = trunc(adjusted_vertical_offset * 256.0f + 0.5f)` to populate the
  four corners `{min_x,min_y,z_corner}`, `{min_x,max_y,z_corner}`,
  `{max_x,max_y,z_corner}`, `{max_x,min_y,z_corner}`.
- `0x40bbcf..0x40bc05` -> `0x423e49..0x423e64` -> `FUN_00416f50` (`0x416f99`):
  stores `height_above_ground = max(0.0f, pos_z - ground_z)` at `+0x11c`, then
  passes the same vehicle `(screen_x, screen_y)` offset to `FUN_004138d0` (`0x423e64`)
  and `FUN_00413700` (`0x42402e`).
- `FUN_004138d0` (`0x4138e9..0x413a03`) -> `FUN_00413a60(..., 4, 0, 0)`: computes
  `v118 = trunc((-adjusted_vertical_offset * 0.1f - height_above_ground) * 2560.0f + 0.5f)`
  (float `0.1f` at `0x45c60c`, `0x3dcccccd`). With race mode `[edi+0x174] == 1`,
  `FUN_00413a60` scales matrix row 0 by `0.5f` (`0x425200`), quantizes signed
  `8.8`, adds `2560 * v118` to transformed X and Y, normalizes with `mode = 0`,
  translates polygon vertices and `{left, top, right, bottom}` by `(screen_x, screen_y)`,
  and culls off-viewport bounds (`bottom <= 0 || right <= 0 || left >= vw || top >= vh`).

**Observed verification outputs:**
- `project_native_race_ground_shadow` (`include/mcr/render/native_projection.hpp`,
  `src/render/native_projection.cpp`, `tests/render/native_race_projection_asset_test.cpp`):
  reproduces the canonical A1 quad `{18800368,233}`, `{22843402,214}`, `{24471448,222}`,
  `{20428414,241}`, bounds `{286,214,374,242}`, and 539-pixel FNV-1a mask
  `0x74a67a716043d250` bit-for-bit, and produces valid in-viewport shadows for
  all 8 models (`model 0..7` at variant 8).
- `python3 analysis/scripts/compare_mcr10_body_captures.py`: `15 captures, 0 failures`
  (`c00 m2`, `c03 m5`, `c11 m2`, `c15 m0..m7`, `c19 m2`, `c22 m6`, `c26 m3`, `c30 m0`;
  `bounds=eq`, `dy=[0,0]`, `max_abs_dx <= 0.013px`).
- `python3 analysis/scripts/compare_mcr10_original_matrix.py`: `35 cases; 35 PASS`
  (`dpos <= 4.95e-09`, `dyaw <= 4.75e-09`, `dext = 0.00e+00`, `cam = ok`).
- `python3 analysis/scripts/build_mcr10_grid_comparison.py --report analysis/evidence/MCR-10-START-GRID-COMPARISON.md`:
  excludes two retained pre-race menu captures (`body-c0-m2` `140s` `bar_mean=46.5`,
  `body-c15-m7` `161s` `bar_mean=46.3`; `body-c15-m5` has no PPM) and compares all
  44 valid in-race course/model captures across all 35 courses, 8 models, and 7 start
  directions (`97.3%–100.0%` exact, mean `99.7%` within the `(240,170,400,280)` crop).
  Inspection of `c07-m7` (`97.3%`) confirms 0-pixel ground-shadow difference; the
  delta consists of lit green start countdown lights and a 1-ramp-step (`~8/255`)
  hood face-shading difference.

**Inferred / unverified:**
- Start captures reflect flat ground (`height_above_ground = 0`, `pitch = 0`, `roll = 0`)
  and non-frame-locked original countdown timing; airborne `pos_z - ground_z > 0`,
  sloped terrain shadow projection, and frame-locked turning motion remain unverified
  against runtime captures (synthetic unit tests cover nonzero `z_alignment_reference`,
  `height_above_ground`, pose angles, and off-viewport culling in
  `tests/render/vehicle_render_data_test.cpp`).
