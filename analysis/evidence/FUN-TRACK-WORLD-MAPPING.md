---
title: "Fun Track World Resource Mapping"
summary: "Maps all eleven Fun selectors to canonical world resources and records native launch, movement, and objective coverage."
category: evidence
status: current
tags:
  - fun-modes
  - track-selection
  - course-world
---

# Fun track world resource mapping

## Identity and evidence boundary

The instruction and table reads below use `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, image
base `0x400000`. The canonical `datfile.dat` SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Classification: **observed static binary data and control flow**, not a
runtime capture of eleven race launches. The Fun selector and its eleven
entries were independently observed as described in
[FRONTEND-LOCAL-PLAYERS.md](FRONTEND-LOCAL-PLAYERS.md). This investigation
extends that evidence to the world loader; race-time initialization, scene,
spawn pose, and successful driving remain separate validation requirements.

## Mapping

For a zero-based Fun selection index, the 12-byte record in the static table
at VA `0x46cf78` contains the world ID and two previously documented preview
IDs. Reading **eleven**, not ten, records produces:

| Index | World DAT ID | Overlay DAT ID | Background DAT ID |
| ---: | ---: | ---: | ---: |
| 0 | 41 | 92 | 104 |
| 1 | 42 | 93 | 106 |
| 2 | 43 | 94 | 103 |
| 3 | 44 | 95 | 106 |
| 4 | 45 | 96 | 104 |
| 5 | 46 | 97 | 105 |
| 6 | 47 | 98 | 108 |
| 7 | 48 | 99 | 106 |
| 8 | 49 | 100 | 106 |
| 9 | 50 | 101 | 105 |
| 10 | 51 | 102 | 106 |

The previous [MCR-07 inventory](MCR-07-TRACK-INVENTORY.md) reported ten
special-table candidates through ID 50. Its ten-entry boundary omitted the
11th record: ID 51. This does not establish that ID 40 is used here. Preview
IDs by themselves are not used to infer world IDs.

## x86 data flow

1. `FUN_0041ac40` reads coordinator stage `+0x3058`, pushes it and literal
   `-1`, and calls `FUN_0044ed60` at VAs `0x41acfc`–`0x41ad12`. The getter `-1` branch at `0x44ed7e`–`0x44ed8c` returns the first dword at
   `0x46cf78 + 12 * stage`. The return is stored at `0x41ad17` in the Fun
   launch descriptor at offset `+0x364`.
2. The dispatcher jump table at VA `0x41b0cc` sends selectors 7, 8 and 9 to
   `0x41af29`, `0x41af3a` and `0x41af4f`; each calls `FUN_004229f0` at
   `0x41af69` with the same descriptor and a distinct mode value 0, 1 or 2.
   Thus the mapping is shared by all three branches. This mapping concerns
   selector numbers and does not itself establish the labels of the mode values.
3. `FUN_004229f0` reads descriptor `+0x364` at `0x422ad7`, writes it to
   race owner `+0x414b0` at `0x422add`, and calls `FUN_0041dd00` at
   `0x422b43`. The loader passes owner `+0x414b0` to DAT selector
   `FUN_0042c800` at `0x41e647`–`0x41e65d`, reads that entry with
   `FUN_0042c870` at `0x41e671`, and supplies its buffer to the course decoder
   `FUN_0044c6f0` at `0x41e689`. This is the world-loading path rather than
   the preview getters.

The initialized PE section maps VA `0x46cf78` to file offset `0x6cf78`.
A compact read against the pinned file is:

```sh
python3 -c 'import struct; f=open("original/asphalt-duell/AsphaltDuell.exe","rb"); f.seek(0x6cf78); [print(i,struct.unpack("<III",f.read(12))) for i in range(11)]'
```

## Spawn pathway and open checks

`FUN_0041ac40` copies eight coordinator dwords from `+0x337c` to the Fun
launch descriptor at `+0x378` (`0x41ad69`–`0x41ad7b`).
`FUN_004229f0` copies that array per participant at `0x422a5b`–`0x422aa0`
and passes it to `FUN_0041fce0` at `0x422cad`–`0x422cb8`. The latter uses
each descriptor to index the loaded course XYZ start array (12-byte stride)
and yaw array (4-byte stride) at `0x41fd7d`–`0x41fda3`. The course loader
publishes these arrays from the course geometry payload as documented in
[MCR-10-START-GRID-DATA.md](MCR-10-START-GRID-DATA.md). Fresh setup writes
`0..7` at coordinator `+0x337c`; intervening mutation and the slot actually
used by a Fun human player remain unverified until a race-time capture. This
static path does not establish the final corrected vehicle pose or camera.

The world IDs, mode dispatch and loader path are supported by the pinned
instructions. Resource 51 is now included in the native asset tests. Those
tests and the representative runtime comparison below do not verify every
track against the original, including objective placement and collision.

### Canonical candidate start coordinates

A direct bounded read of the hash-verified DAT index and each world payload
finds eight XYZ/yaw records per course in the documented start block. Slot 0
is the **inferred fresh single-driver candidate** if the initialized map
survives the pre-copy callbacks; slot 1 is shown for comparison, because
Time Trial uses a different selector branch and its literal slot 1 must not be
assumed for Fun. Coordinates below are the uncorrected payload floats, not
observed car poses; yaw is in radians. The Z component is 0 for both slots
of all eleven resources.

| World | Slot 0 X | Slot 0 Y | Slot 0 yaw | Slot 1 X | Slot 1 Y | Slot 1 yaw |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 41 | 5.482646 | -2.350000 | 1.570796 | 4.852646 | -2.350000 | 1.570796 |
| 42 | 0.165347 | 2.353677 | 0.000000 | 0.165347 | 2.564477 | 0.000000 |
| 43 | 0.973617 | -1.658980 | 1.570796 | 0.743617 | -1.658980 | 1.570796 |
| 44 | 0.332450 | 0.489403 | 1.570796 | 0.121650 | 0.489403 | 1.570796 |
| 45 | 0.668103 | -7.453879 | 0.000000 | 0.668103 | -6.930279 | 0.000000 |
| 46 | -0.189301 | 7.002097 | 0.000000 | -0.189301 | 7.232097 | 0.000000 |
| 47 | 2.163091 | 0.809788 | 1.570796 | 1.764291 | 0.809788 | 1.570796 |
| 48 | 4.303219 | 0.519981 | 3.141593 | 4.303219 | 0.121181 | 3.141593 |
| 49 | 2.611200 | -3.625000 | 1.570796 | 2.120400 | -3.625000 | 1.570796 |
| 50 | -0.730000 | 0.275000 | 1.570796 | -1.160000 | 0.275000 | 1.570796 |
| 51 | 8.618868 | 0.025000 | 1.570796 | 8.388867 | 0.025000 | 1.570796 |

The start record offset `g` comes from `t = header[5] + 4 * header[6]`,
`g = t - 0xf8 + signed32(payload[t+4])`; position is three little-endian
float32 values at `g + slot*12`, yaw at `g + 0xc0 + slot*4`. Reproduce
all eight records using the portable course decoder or the following bounded
read; it does not dump or retain the proprietary payloads:

```sh
python3 - <<'PY'
import struct
with open('extracted/asphalt-duell/datfile.dat', 'rb') as f:
    for resource in range(41, 52):
        f.seek(resource * 8)
        offset, length = struct.unpack('<II', f.read(8))
        f.seek(offset)
        payload = f.read(length)
        header = struct.unpack_from('<7I', payload)
        end = header[5] + 4 * header[6]
        base = end - 0xf8 + struct.unpack_from('<i', payload, end + 4)[0]
        for slot in range(8):
            xyz = struct.unpack_from('<3f', payload, base + slot * 12)
            yaw = struct.unpack_from('<f', payload, base + 0xc0 + slot * 4)[0]
            print(resource, slot, xyz, yaw)
PY
```

Mode-independent `FUN_004229f0` passes the copied slot map for selectors
7, 8 and 9. Static review establishes the initialization to `[0..7]` on the
fresh branch and no direct start-map write in the documented examined modal
helpers; escaped pointers and indirect callback mutation are not eliminated.
The candidate choice therefore remains an inference, not a captured original
Fun start or proof that each spawn is safe after model-bound adjustment.

## Objective candidate construction

In the pinned executable, `FUN_0044d300` samples 64×64 grid points in
row-major order. The coordinate for index `i` is `i * E * 0.03125 - E`,
where `E` is the course half extent (`0x44d335`–`0x44d36c`, constant at
`0x45d9a0`). For each point `FUN_0044c640` selects the corresponding course
face-grid cell and emits its ordered face references; the original returns zero
if the cell requires more than 400 references. For each face,
`FUN_0044d5b0` tests whether the point intersects its XY triangle and computes
its plane Z. It intersects the horizontal line with the three edges, requiring
exactly two intersections. Its interpolation parameters are strictly
between zero and one (`0x44d683`–`0x44d69b`, `0x44d6ff`–`0x44d71b`);
vertical/vertex and horizontal degeneracies deserve specific original-runtime
checks.

For edge `i`, signed face word `+0x06 + 2*i` is the decoded neighbor index.
Only a negative value invokes the oriented edge test
`(dy*(px-ax) - dx*(py-ay)) / sqrt(dx*dx+dy*dy) >= 0.05f`
(`0x44d3b2`–`0x44d42f`; threshold at `0x45c398`); nonnegative neighbor values
skip the test. Each accepted face produces a four-byte record containing its
16-bit face index and the two 8-bit grid indices (`0x44d44c`–`0x44d4ac`).
Multiple accepted faces at a point produce separate records. `FUN_0044d500`
reconstructs XY, interpolates Z using the selected face, and returns the
signed face byte `+0x0c` as layer.

`FUN_00423060` makes up to 20 draws. `FUN_0044ec20` updates a global 32-bit
state with `state = 214013 * state + 2531011` and returns
`(state >> 16) & 0x7fff`. The x86 multiply/shift sequence selects the index
`(random * candidate_count) / 32767`, truncating to integer, not modulo. The
return value 32767 mathematically selects the index one past the end; this
unsafe edge is a static observation, and must be handled explicitly in native
code rather than read out of bounds. A candidate is rejected if a participant
is within XY radius 2 and absolute Z difference at most 0.15, using
`FUN_0040d7c0` at `0x4230f6`. If all attempts are rejected the original keeps
the last candidate. Original world-41 flag positions and one world-42 seeded
startup through its first selected flag position have been captured; this does
not verify every selection attempt or expanded XYZ/layer value.

The portable `fun_objective_candidates` module is a bounded reconstruction
of the grid, plane interpolation, edge clearance, and random generator. Its
point query now uses `CourseCollisionWorld::collect_face_grid_cell` to copy the
decoded cell's ordered references, including duplicates; a cell with more than
400 references yields no candidates, matching the documented static return.
The asset regression compares this accessor to the decoded face-grid ranges
for every cell on all eleven worlds. That verifies native payload plumbing;
the original/native compact list comparison below checks the builder's final
ordered output, not each helper's coordinate-boundary behavior independently.

Isolated canonical original Capture runs captured the complete ordered compact
list on each of worlds 41–51. The native asset regression matches all eleven
record counts and `(face index, grid X, grid Y)` payload digests; counts are
`509, 617, 760, 511, 621, 619, 847, 645, 349, 567, 336`. See
[MCR-12 candidate-list evidence](MCR-12-FUN-CANDIDATE-LIST.md) for run IDs,
full-file hashes, per-world digests and reproduction. The world-51 hook output
and course snapshot were observed, but the runner's final exit status was not
recorded. A separate world-42 trace matches the observed seed, all 28 initial
pickup positions, and the first flag draw/position through the shared RNG
stream. The builder still uses normal C++ float arithmetic rather than x87;
expanded candidate height/layer and boundary equivalence across the set are
not established by compact-record comparison. Synthetic tests cover an
inclined clockwise triangle, overfull cells, row ordering, RNG values and the
out-of-range endpoint.

## Objective visual resource: static identification

The objective at the chosen position has separate logical and visual records.
`FUN_00423060` calls `FUN_0040f630` at `0x42313f`–`0x42314e` with definition
index 11; the definition table gives kind 23 (see
[MCR-10-RACE-LIFECYCLE.md](MCR-10-RACE-LIFECYCLE.md)). On success, it calls
`FUN_00407850` at `0x42315f`–`0x423198` using the same XY and Z+0.01, the
face layer and effect lookup entry 111 at race owner `+0x231de`. That visual
is separate from the logical collision object. Carried-state effects remain a
separate investigation.

`FUN_0041dd00` loads DAT 357 (`0x165`) and passes it to `FUN_00424ca0` at
`0x41e4e5`–`0x41e53d`; that loader reads signed 16-bit entry IDs, type,
auxiliary byte, and a dword before parsing each asset and stores the resulting
index at manager `+0x1acc4 + id*2`. A bounded sequential parse of the
hash-verified DAT 357 locates **entry 111**, type 1, auxiliary byte 0, as a
`BM15` bank beginning at relative offset **142829** and extending 35824
bytes. It contains 23 frames: frame 0 is 76×55 with offset (-38,-17), frame 1
is 68×68, and later frames decrease through 6×6. The immediately preceding
entry 110 has BM15 offset 130138 and is the previously identified collision
spark, independently consistent with
[MCR-11-2-COLLISION-SPARK.md](MCR-11-2-COLLISION-SPARK.md). The differing
frame sizes suggest distance-dependent variants, but their exact selection
and apparent color/appearance still need an original visual observation.

Native integration can read DAT 357 into owned storage, parse its subspan at
142829 with existing `parse_bm15_sprite_bank`, and project/composite a selected
frame through the existing race viewer world-space BM15 billboard path. The
bank borrows the backing bytes. The chosen native frame, visibility masking,
layer order and animation or level-of-detail policy remain approximations until
verified; do not claim full original visual parity.

## Representative original/native world comparison (track 10)

**Observed:** an isolated Wine run using the canonical hashes and a synthetic
profile selected the eleventh preview by ten right-arrow presses and launched
Deathmatch. Its validated input log and frames are retained locally at
`analysis/raw/runtime-traces/mcr03/followup/20261203T041236Z-726317/`
(`w18.png` selector, `w19.png` race). A separate native frontend smoke selected
the same preview and launched the inferred slot-0 setup on DAT 51; its frames
are in `analysis/raw/qa-harness/fun-sandbox-compact/fun-sandbox-last-track/`.
Visual inspection shows the same road, scenery, vehicle start position and
camera framing. The HUD differs and the images were not measured per pixel.
This comparison supports the static mapping and slot inference for this one
track; it does not independently trace the DAT read, verify the other tracks,
or establish their collision and mode-object fidelity.

## Final native recovery matrix (2026-12-03)

The canonical asset checks decode each world, use inferred slot 0, simulate 120
throttle updates, and require finite movement. They also require a nonempty
candidate set and a valid nondegenerate kind-2 Capture segment.

The final native frontend matrix ran with executable SHA-256
ec4a64f2b5b5279bcf3097b19ce628f3cc9f4592466dec4ee654650e92031c16. Its compact
logs are ignored local evidence at
analysis/raw/qa-harness/fun-modes-final/matrix-final.log,
capture-fixtures.log, and keep-fixtures.log.

For every mode/world combination, the smoke verified the selected session
mode, one participant, the selected DAT world ID, changed race frames,
scripted XY movement between ticks 360 and 480, and return to the course
selector in one frontend process. Separate Capture and Keep fixtures passed on
all eleven worlds. They use real candidate/contact and swept-crossing updates;
they do not call scoring methods directly. The Capture fixture rebases probe
history after its test-only reposition, then crosses the first kind-2 line.
Keep acquires the objective and reaches score 2 or higher after the recovered
241-update interval, even when the car is later destroyed and the objective is
replaced.

| Selection | World DAT | Native payload / finite movement | Deathmatch | Capture objective | Keep objective | Original comparison |
| ---: | ---: | --- | --- | --- | --- | --- |
| 0 | 41 | PASS | PASS | PASS | PASS | Not compared |
| 1 | 42 | PASS | PASS | PASS | PASS | Not compared |
| 2 | 43 | PASS | PASS | PASS | PASS | Not compared |
| 3 | 44 | PASS | PASS | PASS | PASS | Not compared |
| 4 | 45 | PASS | PASS | PASS | PASS | Not compared |
| 5 | 46 | PASS | PASS | PASS | PASS | Not compared |
| 6 | 47 | PASS | PASS | PASS | PASS | Not compared |
| 7 | 48 | PASS | PASS | PASS | PASS | Not compared |
| 8 | 49 | PASS | PASS | PASS | PASS | Not compared |
| 9 | 50 | PASS | PASS | PASS | PASS | Not compared |
| 10 | 51 | PASS | PASS | PASS | PASS | Representative start scene inspected |

The track-10 original/native screenshot inspection compares the same world,
vehicle start area, and camera framing qualitatively; the HUD and frames were
not measured for pixel equivalence. No original run has yet compared generated
objective positions, their collision surfaces, candidate counts, score changes,
timer outcomes, or respawn poses. Those behaviors remain NOT_COMPARED or
UNVERIFIED despite the complete native launch and fixture matrix.
