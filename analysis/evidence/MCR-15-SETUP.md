---
title: "MCR-15 Championship setup, roster and schedule leads"
summary: "Pinned executable evidence for the Championship entry and saved roster paths, the shared race setup dispatch, and the limits of the league preview tables."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - setup
  - evidence
---

# MCR-15 setup, roster and schedule leads

## Provenance and scope

This note examines the canonical Asphalt Duell executable, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, and its
DAT, SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The recorded executable RVAs use image base `0x400000`. Static instructions
were checked in `objdump -d -Mintel`; the three-DWORD preview records were
checked with `objdump -s` at VA `0x46cbb8`. The runtime observations below are
from the pre-existing isolated Wine captures cited in the project evidence.
This is a setup investigation. It does not establish a natural Championship
race completion, the effective Championship grid after all callbacks, or the
full race schedule.

## Entry routes and mode identifiers

**Observed in the frontend.** Single Player exposes New Championship and,
when a save is present, Load Championship. The local Multiplayer route passes
through player selection and Versus-Mode, then offers Championship. The
frontend was observed with one, three and four local players. The local
Multiplayer championship menu has Credits, Points and Needed fields, while
the Single Player menu shows Credits, Points and Rank. These are distinct
observed presentations, not evidence that the underlying award formulas
differ. See the `g6`–`g8` runs and menu results in
[FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md#game-menu-0xc3).

**Mode mapping from existing static/runtime records.** The project evidence
maps Single Player Championship to coordinator mode 1, its load/restore entry
to mode 2 before `FUN_00419000` changes the stored selector to 1, and local
Multiplayer Championship to mode 5. The related native start-grid note
distinguishes these from selector value 3, which was actually observed on a
route requested as Zeitfahren. Do not use that selector-3 capture as proof of
Championship behavior. The direct menu-event-to-coordinator-mode edge and a
complete local Multiplayer Championship runtime trace are still missing.

## New and loaded participant state

At `0x41930a–0x419347`, `FUN_00419000` tests coordinator field `+0x3034`.
When it is 2, it writes 1 to that field and calls `FUN_0041c220`. Otherwise it
writes the eight signed slot descriptors `[0,1,2,3,4,5,6,7]` to `+0x337c`,
zeros race counters `+0x3054` and `+0x3058`, and calls `FUN_00419580`. This is
the static default route; it does not by itself prove the descriptors remain
unchanged through subsequent mode callbacks.

`FUN_0041c220` reads the saved league and difficulty bytes, the computer-name
cursor and eight participant records. For each participant, the reader copies
money, name index and the 0x40-byte car/loadout block, then restores the
start-slot descriptor. This matches the separately documented profile layout
and two original saves. It does not restore race counter or championship
points. The evidence and exact profile offsets are in
[FRONTEND-LOAD-CHAMPIONSHIP.md](FRONTEND-LOAD-CHAMPIONSHIP.md#static-reading).

At `0x41ac40`, the race coordinator reads the participant-related fields,
prepares eight 0x6c-byte records and copies eight participant records and
eight slot descriptors into its race bundle (`0x41ad55–0x41ad7b`). The
dispatcher function map records that modes 1, 5 and 6 pass through
`FUN_00421f10`, while mode 3 takes `FUN_00422290`. On the shared 1/5/6 path,
`FUN_00421f10` copies its descriptor sidecar to a local eight-entry slot array
and calls `FUN_0041fce0`; the latter uses the slot to select course start
coordinates and initializes the vehicle. The function-map analysis is in
[FUNCTION_MAP.md](../../docs/FUNCTION_MAP.md#investigated-functions), and the
start data and bounded selector-3 runtime check are in
[MCR-10-START-GRID-DATA.md](MCR-10-START-GRID-DATA.md#provenance-and-scope).

The standard fresh initialization writes `[0..7]`. The [first-race
pairs](MCR-15-ROSTER.md), [second race](MCR-15-ACCOUNTING.md#input-only-finish-and-settlement)
and [native promotion saves loaded by the original](MCR-15-RESTORE.md)
now check the resulting Single Player car positions at launch. These
checks do not trace every intermediate descriptor write or the mode-5
mapping after local eliminations.

## Saved campaign lifecycle

`FUN_0041c130` writes the human driver's record after an eligible promotion.
It stores league, difficulty and the name cursor, followed by eight
participants' money, names, 0x40-byte car blocks and slot indices. The caller
at `0x19f4a–0x1a205` invokes the writer on the tenth-race promotion path when
at least one participant remains, the next league is not 8 and game mode is 1.
The observed save was written by the original writer after a prepared standings
change. The ten canceled-race path naturally reached the Not Qualified screen,
but the promotion result was not naturally earned. A losing league and league
8 skip this writer in the static path. See
[FRONTEND-LOAD-CHAMPIONSHIP.md](FRONTEND-LOAD-CHAMPIONSHIP.md#static-reading)
for the code ranges and capture qualification.

This establishes a Single Player promotion save path. It does not establish a
save for mode 5. No mode-5 save writer path has been demonstrated, and no
evidence here justifies adding one to local Multiplayer.

## League preview table and schedule boundary

At `0x44ed90`, the preview lookup computes `index = league * 10 + stage` and
returns the third DWORD of a 12-byte record beginning at `0x46cbb8`. At
`0x44edc0`, the corresponding lookup returns the second DWORD. For example,
the first table records contain `(stage, resource, resource)` tuples
`(0,52,103)`, `(1,53,106)`, `(2,54,106)`, `(3,55,103)`, `(4,56,106)`.
The next five records repeat those stage values with the same two preview
resources. The race dispatch reads the first word separately.

### Course selection through the loader

Observed in the pinned instructions. At VA 0x41adcb–0x41ade2 the dispatcher
pushes the race index (+0x3058) and league (+0x3054) into FUN_0044ed60.
Its non-Fun branch at 0x44ed69–0x44ed7d loads the first word at
0x46cbb8 + 12 * (10 * league + race). The store at 0x41ae0c precedes
the 8-byte stack adjustment at 0x41ae2e. The bundle passed at 0x41aefa
therefore has this value at +0x364 (0x790 - 8 - 0x424).
Selectors 1, 5 and 6 share the call at 0x41af0a. At 0x422074–0x42207a
the callee copies +0x364 to coordinator +0x414b0, then calls FUN_0041dd00
at 0x4220d6. The resource path at 0x41e647–0x41e689 reads +0x414b0,
selects the DAT entry, reads it and passes the buffer to FUN_0044c6f0.

Static table check, reproducible from the repository root.

```sh
python3 - <<'PYTHON'
from pathlib import Path
from struct import iter_unpack
image = Path("original/asphalt-duell/AsphaltDuell.exe").read_bytes()
rows = list(iter_unpack("<III", image[0x6cbb8:0x6cf78]))
assert len(rows) == 80
for i, (course, overlay, background) in enumerate(rows):
    assert course == 5 * (i // 10) + i % 5 and overlay == course + 52
    assert rows[i] == rows[i // 10 * 10 + i % 5]
    if course >= 35:
        assert background == 107
PYTHON
```

The portable championship_course lookup bounds both inputs. The menu keeps
Moon preview slots separate from Fun indices 35–45. The skin test checks
all 80 course, overlay and background triples. New and loaded menus start
at race index zero. See the [advancement comparisons](MCR-15-PROGRESSION.md)
for course changes in both modes and [Moon motion](MCR-15-MOON.md#ten-race-motion-comparisons)
for all five lunar resources in the same league.

### Save adapter

RVA 0x1c17a–0x1c1ff writes the league, difficulty and cursor, then
transposes eight participant rows with stride 0x6c. Each iteration copies
money from +0x33ec relative to the first row's owner, driver ID from
+0x33a8, 16 car words from +0x33ac and a separate start index from +0x337c.
See the [record layout](../../formats/ASPHALT-DUELL-PROFILE.md#saved-championship).
AsphaltDuellSaveFile::set_championship encodes those fields after checking
the existing decoder bounds. The frontend retains the complete decoded
roster when moving driver records. Tests compare a synthetic complete
profile with an independently packed buffer and exercise 21 league/difficulty
pairs. Later [save and load comparisons](MCR-15-RESTORE.md) cover
promotion writes and native saves consumed by the original.

## Initial questions for the runtime study

The following list guided the [roster](MCR-15-ROSTER.md),
[local](MCR-15-LOCAL.md) and [progression](MCR-15-PROGRESSION.md) studies.

1. Trace Single Player New, Single Player Load and local Multiplayer
   Championship independently from the menu callback through coordinator
   mode, race setup and first loaded course. Capture the exact state at
   `FUN_00421f10` and `FUN_0041fce0` for each supported local roster.
2. Record each callback's writes to participant count, participant-to-driver
   mapping, slot sidecar, initial funds, difficulty and league/race counters.
   Repeat on all three difficulties and compare fresh and loaded Single Player
   entries.
3. Observe one normal finish per entry route and follow the next-race choice
   to the actual DAT course load. Continue that check across league boundaries
   before treating preview IDs or the front-end rating counter as a schedule.
4. Check local multiplayer with one through four actual independent input
   devices. Static menus accepting a player count do not prove that the
   corresponding race roster is supported.


## MCR-15 caller cross-check using REA and Ghidra 12.2

On the pinned EXE above, REA reported these direct callers of
`FUN_0041b4a0` in
`ev_cc7e23453ed0544e3c3ff52ca21c8e07c69235aaf655841766a003e79ac175c8`:
`FUN_0041bfa0` (construction) and `FUN_0041c220` (restoration).
Batch decompilation
`ev_6a0a40aedd8ea966b7eefdc5d03a923c01f7c56305963c3ce1a42baabe64931c`
shows the latter invoking the setup routine with an advancing participant
index and a zero option. Checked independently against x86. An early
interpretation assigned the index to the second argument. At 0x41b4c2
the prologue has subtracted 0x3cc and pushed two registers, so the load
at ESP+0x3d8 addresses entry ESP+4. After two further pushes the byte at
ESP+0x3e4 at 0x41b531 addresses entry ESP+8. Thus the zero pushed at
0x41c325 suppresses car selection and the EBP pushed at 0x41c32e selects
participant 1 through 7. See [restoration](MCR-15-RESTORE.md).

REA batch
`ev_ac86a26bcd6614d6a2f16d4313bdc317bda69f5b3a813e9b5586e601468e4d88`
resolved eight of nine selectors. The ninth (0x437010) was an interior
address and was excluded. The caller at 0x450191 constructs the owner
(0x418c32, 0x418c3c and 0x418c46 set 11500 credits, four laps and
difficulty 1) before the setup handoff at 0x4501cd. The selector's
0x4191a7 RNG seed and 0x4192cd construction precede the selector-2
restore at 0x41931f. Do not substitute the restored difficulty for the
incoming option during provisional construction. The active owner passes
its options to a menu callback before seeding, so defaults alone do not
demonstrate the callback's values on a specific launch.

The additional batches
`ev_c8efbce4e9e069913f12142b071636844a65776f2decbdf257ec8b30bfde71ee`
and `ev_df6642bff64d885d42f91d79810e8dca0b8686a24aed5697cc6960a23de43809`
cover the rating, purchase pass, race and pause loops and setup helpers.
The original 0x4196ff call to 0x41bcc0 follows the game menu. Its
0x41bd03..1d skips human rows, negative IDs and empty queues. At league
change the final argument 1 at 0x41a108 reaches the paint rotation branch
0x41c0bf..110. The departing row releases its paint, the cursor increments
with wrap at 13 and the search skips all paints still in use. The original
cursor is initialized at 0x418db2 and updated on automatic assignment
at 0x419216..20. See tests/championship/session_test.cpp.

The five REA records were exported locally to
`analysis/raw/mcr15/rea-campaign.json`. These are static corroboration.
The executable instructions and the [launch observations](MCR-15-ROSTER.md)
bound the claims. The decompiler's inferred signatures and stack sizes
in the large coordinator functions are unreliable.
