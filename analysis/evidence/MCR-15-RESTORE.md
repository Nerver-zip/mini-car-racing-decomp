---
title: "MCR-15 saved Championship restore and CPU queue reconstruction"
summary: "Pinned x86 trace of provisional mode-2 CPU setup, saved-row loading, and per-row equipment queue rebuilding."
category: evidence
status: current
tags:
  - MCR-15
  - championship
  - save-restore
  - cpu
  - reverse-engineering
---

# MCR-15 saved Championship restore

## Provenance and scope

- Investigation date: 2026-12-13
- Canonical executable: Asphalt Duell, SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Static evidence: `objdump -d -Mintel`; image base `0x400000`.
- Relevant routines and call sites: setup defaults `0x418c10`, selector setup
  `0x418da0`, roster setup `0x419000`, saved reader `0x41c220`, shared CPU
  queue builder `0x41b4a0`, CPU row constructor `0x41bfa0`, RNG thunk
  `0x41c120`.
- This note follows the offline Single Player restore path. It does not claim
  runtime validation of a loaded Championship race or every malformed save.

## Observed setup before loading the save

The startup caller at `0x450191` calls `FUN_00418c10`. That routine initializes
coordinator selector `+0x3034` to 5, credits baseline `+0x3040` to 11,500
(`0x418c32–0x418c3b`), and group/difficulty field `+0x3048` to 1
(`0x418c46–0x418c4f`). The same defaults are also written by the separate
local-multiplayer branch at `0x418f56–0x418f8e`.

The offline path in `FUN_00418da0` reaches its call to `FUN_00419000` from
`0x418f93–0x418f95` when `+0x3024` is zero. That branch skips the local-player
writes at `0x418f56–0x418f8e`; `FUN_00418da0` itself copies the selector and
player configuration, but does not overwrite `+0x3040` or `+0x3048`
(`0x418e40–0x418e5a`). Thus the observed pre-load defaults on this route are
11,500 credits and group 1. No later write to either field appears between
that setup and `FUN_00419000` in the inspected path.

`FUN_00419000` seeds the shared LCG at `0x4191a7` by calling
`FUN_0044ebf0`; the raw seed is transformed to `raw * 214013 + 2531011`
modulo 2^32. The field `+0x3048 = 1` maps to the initial profile cursor 11 at
`0x4191af–0x4191d7`. The cursor and defaults here are provisional setup state;
the save reader later replaces the saved fields.

For the one-human offline route, row zero is active and rows 1–7 are empty.
`FUN_00419000` therefore sets row-zero credits to the coordinator baseline and
builds temporary CPUs in the remaining rows. Selector 2 is not among the
skipped selectors 3, 7, 8 and 9 (`0x4192b9–0x4192c8`), so each inactive row
uses the `FUN_0041bfa0` call at `0x4192cd–0x4192e9`. That call receives row
index EBP, car choice 0, the current cursor, and the 11,500-credit baseline;
the cursor is incremented once per row. The temporary profile IDs are
therefore 11–17 for rows 1–7. They are built before the save is loaded and
consume the shared RNG while choosing equipment and constructing their
purchase queues.

## Observed saved-row load and queue call

At `0x41930a–0x419324`, selector 2 is changed to selector 1 before
`FUN_0041c220` is called. The reader initializes eight temporary 0x40-byte
records, then loads saved league, difficulty/group, profile cursor, money,
driver IDs, car blocks and start slots. The saved field writes include
coordinator `+0x3054`, `+0x3048` and `+0x339c` at
`0x41c281–0x41c294`. Per-participant money and car fields are copied into the
0x6c-byte participant rows at `0x41c2b9–0x41c2f7`; coordinator `+0x3040` is not
restored by this loop.

The reader then loops EBP from 1 through 7 (`0x41c2ff–0x41c34d`). At each
iteration it obtains the saved CPU name, pushes zero at `0x41c325`, pushes
EBP at `0x41c32e`, and calls `FUN_0041b4a0` at `0x41c33d`.

The callee's stack adjustment confirms these arguments. At `0x41b4c2`, after
`sub esp,0x3cc` and two pushes, `[esp+0x3d8]` resolves to the caller's first
argument at `[esp+4]`: the row index EBP. At `0x41b531`, after four pushes,
`[esp+0x3e4]` resolves to the second argument at `[esp+8]`: zero. The calls
therefore visit rows 1–7 and disable car choice/replacement. They do not
repeatedly select row zero.

The saved reader already changed selector 2 to selector 1. In that mode,
`FUN_0041b4a0` would ordinarily choose an affordable model, but the zero choice
flag branches around that block at `0x41b531–0x41b5e7`. The routine continues
with the model and installed equipment already present in the loaded row.
Rows marked active or with a negative driver ID return at the guards
`0x41b4f4–0x41b50a`; occupied saved CPU rows proceed to queue construction.

## Observed queue reconstruction

For a row that proceeds, `FUN_0041b4a0` enumerates model-eligible fronts,
rear items, special/engine choices and upgrade levels from the loaded row
(`0x41b5eb–0x41bafb`). Existing front items at `+0x33c4..+0x33d8`, rear item
at `+0x33dc`, special/engine fields at `+0x33b4..+0x33c0` and `+0x33e4`, and
motor/tire/armor levels are carried into candidate rows. Empty equipment
slots may select new eligible candidates from the shared RNG.

At `0x41bb12`, the routine zeros the queue count at
`owner + slot*4 + 0x3000`, replacing any queue in that row. It then writes the
new 12-byte candidate rows, shuffles the remaining levels using the RNG thunk
at `0x41c120` (called at `0x41bb62`), and on rows with no installed fronts may
move the tire-upgrade entry into the first five positions with another draw at `0x41bc52`. Other setup draw
sites used by the row builder are `0x41b797` for an empty front slot and
`0x41b978` for an eligible rear candidate. This call constructs a queue; it does not
apply purchases or deduct their prices. The separate purchase routine is
`FUN_0041bcc0`.

**Observed statically:** each of the seven saved-row calls targets its own
participant index; an occupied CPU row's prior queue is cleared and rebuilt
from its restored loadout. Selector 2's provisional CPU setup happens first,
so its queue draws advance the same RNG stream before any restored CPU queue
is generated.

**Inferred for a canonical save:** row zero is the human with driver ID `-1`,
and occupied CPU rows have nonnegative IDs. The portable restore rejects a
noncanonical nonnegative row-zero ID instead of assigning it new semantics.
The effective profile group and money defaults used for provisional setup are
the offline values established above.

**Unverified:** no original runtime capture of the CPU queue after loading a
Championship save was made for this change. The C++ queue reconstruction is
instruction-derived; standalone regressions establish deterministic native
behavior, not parity for all loadouts. Later CPU decisions, their awards, and
the loaded race's full coordinator state are outside this note.

## Native API and focused regressions

`original_championship_restore(save, raw_seed)` seeds the setup stream,
constructs the seven provisional selector-2 rows using profile group 1 and
11,500 credits, restores the saved rows, and rebuilds a queue for each occupied
CPU row. Each restored participant has an optional
`OriginalVersusCpuParticipant` containing the saved loadout, remaining credits
and rebuilt purchase queue. The result reports seven queue calls, how many
occupied rows were rebuilt, provisional setup draws and the RNG state before
and after reconstruction. It does not apply the rebuilt purchases.

The shared queue routine is exposed as
`original_cpu_rebuild_purchase_queue`; selector-6 participants still apply
their first setup purchase pass at construction, while Championship queue
construction defers purchase application to the later caller.

Standalone restore regression:

```sh
c++ -std=c++20 -Wall -Wextra -Werror -Iinclude \
  src/formats/asphalt_duell_profile.cpp \
  src/simulation/cpu_parameters.cpp \
  src/simulation/versus_roster.cpp \
  src/simulation/championship_restore.cpp \
  tests/championship/restore_test.cpp \
  -o /tmp/mcr_championship_restore_test
/tmp/mcr_championship_restore_test
```

Selector-6 roster regression, confirming its seeded setup remains stable:

```sh
c++ -std=c++20 -Wall -Wextra -Werror -Iinclude \
  src/simulation/cpu_parameters.cpp \
  src/simulation/versus_roster.cpp \
  tests/versus/versus_roster_test.cpp \
  -o /tmp/mcr_versus_roster_test
/tmp/mcr_versus_roster_test
```

Both standalone commands pass.

## Prepared restore comparison

[League H](MCR-15-MOON.md#prepared-original-league-h-launch) first differed
at tick −2 on row 1, rear level 4 in the original versus 5 natively.
At draw 205 the original used VA `0x41b978` (2548224559 → 4007633974,
value 28383) while native had reached `0x41bb62`. At `0x41b909..0x41b937`
an existing nonnegative rear ID below level five produces a one-entry
pool and jumps to `0x41b96c`. The draw still occurs. The candidate
level resets to 3 for IDs 1 and 2, otherwise 0 (`0x41b9b3..0x41b9ca`).
Two purchases brought level 2 to 4. New and restored CPUs share
`original_cpu_rebuild_purchase_queue`. With the regression in
`tests/championship/restore_test.cpp` and the queue correction, all
684 setup draws and the equipment samples matched. The separate
motion failure is documented in the Moon comparison.

### Independent League B case

The native ten-race fixture produced save SHA-256
`80f705a37b21c820abfc17c516eff3dbd319e769b116ed56b2a36b8506558ea6`.
The original loaded it in `20261213T131120Z-3857965` and
`20261213T131518Z-3861577`. The first mismatch was draw 250.
The original called `0x41b978` for CPU 3. Native drew the same 15994
(2665622786 → 3195707325) at the tire swap site for CPU 2.
Row 3 then lacked extra 0 at tick −2. The close motion match alone
would have missed this error.

At VA `0x41b648..0x41b67d`, `[esp+0x38]` counts installed front IDs.
It controls both initial selection and the late tire search. If nonzero,
`0x41bc17..0x41bc1d` bypasses the search. EDI holds 3 from the
upgrade loop (`0x41baf7..0x41bb0a`, restored at `0x41bc13`), so the
signed branch at `0x41bc4e` exits without a draw. The shared queue
builder now gates both operations on the same count. The asset-free
row 2 case checks exactly 22 draws starting from state 464325300.

```sh
python3 -m analysis.qa_harness.championship_capture check easy --league 1
```

The restored Easy DAT 5 race uses profiles 0, 1, 2, 7, 8, 9 and 10.
Both `mcr.championship-grid.v3` comparisons pass including 509 setup draws
excluding the seed (final state 1348910950), roster, controllers, targets,
inputs and 483 × 232 equipment/event fields. The original repeat is
strict across 481 × 80 fields. Native maximum absolute error was
2.2194289810563424e-21 on P7 VX. The League H case still passes.
These samples observe the queue's RNG calls and the installed equipment.
They do not read every pending purchase or establish a natural promotion.

## Reproduction

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x418c10 --stop-address=0x418d20 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x418da0 --stop-address=0x419000 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x419000 --stop-address=0x419360 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41c220 --stop-address=0x41c360 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41b4a0 --stop-address=0x41bcb2 original/asphalt-duell/AsphaltDuell.exe
```

## Resume from earned native promotions

See the [League H save and desktop route](MCR-15-SMOKE.md#earned-league-h-load)
for executable and profile hashes. The native pilot used profile 24
and a new process with seed 10000. Both the uninterrupted race 71
and the first race after reload began at DAT 35 with 68150 credits,
model 0, motor 5, tires 5 and armor 5. Both finished fourth. The first
race summaries already differed. The respective exit ticks were 25712
and 25882, with five and three CPU finishers. The uninterrupted final
score was 4200 versus the leader's 7800. After reloading the earned
checkpoint the human won 6200 to 4000.

The file preserves promotion state and does not serialize a running
RNG stream. A fresh session calls `original_championship_restore` with a
new seed input and consumes provisional setup draws as described above.
A checkpoint is therefore insufficient to reproduce every subsequent
race from the uninterrupted session. These summaries do not isolate
the first differing simulation instruction. The original tests above
used prepared rosters and do not cover this earned file.

```sh
build/release/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --season --load-promotion analysis/raw/mcr15/earned/league-7.ini --max-ticks 60000
```

A fresh process using the same command with `league-1.ini` instead of
`league-7.ini` began on race 11 and went on to win the final league
4800 to 4500. The uninterrupted `--pilot-profile 27` win repeated with
`--record-promotions`, 6000 to 4400. Its League H checkpoint SHA-256
was `d00584f34909c460b9b417c91ff9c7426642bb019488590b4a0ba3694b8dabd9`.
