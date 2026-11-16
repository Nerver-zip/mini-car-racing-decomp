---
title: "MCR-10 Start Grid and Camera QA"
summary: "Original start-array evidence, mode-value 3 slot-1 branch, A1 all-variant corrected candidates, and explicit 35-course status matrix."
category: evidence
status: current
tags:
  - mcr-10
  - start-grid
  - runtime
  - qa
---

# MCR-10 start-grid and camera QA

## Provenance

- Investigation date: 2026-11-16.
- Reference: Asphalt Duell only; MCR-10 branch baseline `a3cfa21`.
- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Original runtime path: `analysis/scripts/run-mcr03-wine.sh`, default isolated headless Xvfb, bubblewrap network isolation, dedicated ignored Wine prefix, read-only mounted ISO. Earlier attempts stopped at display/process discovery. The authorized run `20261116T001732Z-52391` resolved the game PID from Wine's `NtCreateUserProcess` log, attached the bounded GDB probe, and captured the selector-3 seed call before the probe stopped short of post-seed/first-update markers. The resolver has therefore been exercised in the game runner. No host display, network, or driving input was used.
- Runtime reads: earlier telemetry uses Linux `process_vm_readv`; the 2026-11-16 seed-boundary trace uses read-only GDB breakpoints through the isolated WineDbg proxy. It does not modify target memory.
- Static function evidence: RE inspection identified `FUN_00421f10` -> `FUN_0041fce0`, with coordinator `this` and driver array `this+0x234b8` (stride 3000 bytes). `FUN_0041fce0` loads pointer fields at `this+0x7cdc` and `this+0x7ce0`; at those pointers it indexes XYZ floats by `driver_index*12` and yaw floats by `driver_index*4`. Runtime addresses must be resolved afresh because process state can change. The participant-to-driver map is at coordinator `+0x2b0bc`; controller dispatch also checks the mapped driver's flags at `+0x2af9c`. Driver 0 is the control target only when the observed map selects row 0 and the corresponding flag bit permits input dispatch. The later C2 trace associates the requested Zeitfahren route with selector 3; the exact UI event/result edge remains uninstrumented.
- Runtime screenshots and JSON remain under ignored `analysis/raw/mcr10-start-grid/`; original game assets remain local-only.

## Authorized C2 seed-boundary runtime trace (2026-11-16)

The run targeted C2/resource 11, model row 2 through the scripted Zeitfahren
route. At `FUN_0041ac40` RVA `0x1ac40`, entry VA `0x41aec8`, the trace observed
selector value `3`. It then hit the selector-3 seed call in `FUN_00422290` at
VA `0x4224bd`; the call-side course resource was 11 and its descriptor pointer
`0x1f52a4` contained `1`. The call-side state dump reported one participant,
one driver, participant 0 mapped to driver row 0, and row-0 flags `1`; the
controller path in `FUN_00447f50` skips only when flag bit 1 is set, so row 0
is eligible. The pinned dispatcher table and branch stores independently
identify selector 3 as the initializer that supplies this literal descriptor.

This resolves the apparent slot-0/slot-1 contradiction for the captured route:
the `[0..7]` expectation is the separate selector 1/5/6 path through
`FUN_00421f10`, while selector 3 reaches `FUN_00422290` and seeds row 0 from
slot 1. The course loader supplies course-local start arrays before dispatch,
so this descriptor rule applies to each selected course without per-track
coordinates. The direct menu-control event/result was not instrumented; the
observed association is the requested Zeitfahren route reaching selector 3.

The GDB trace did not reach `MCR10_MODE_3_POST_SEED` or the first
`FUN_004201b0` update. It ended with `Argument to arithmetic operation not a
number or boolean`. The seed-call output also included `selector=0` from a
temporary helper pointer; that value is invalid for selector identification.
Use selector `3` from dispatcher entry, not the helper-context field. This
run establishes the selected slot descriptor, course, and driver mapping, but
does not directly establish the post-correction XYZ, first active pose,
original ground-contact flags, or seed-time camera state. Exact current
captures and hashes are recorded in
[start-grid data](MCR-10-START-GRID-DATA.md#c2-selector-and-descriptor-capture-2026-11-16).

**Historical-note boundary:** Dated sections below preserve the scope and
conclusions of earlier static reviews and failed captures. The current C2
selector/descriptor verdict is recorded above and in the mission-gate table
near the end of this note.

## Question

Does the native drive viewer begin each of the 35 confirmed A-G courses at the original race start, with the correct orientation and camera? Which runtime values are established, and which remain inferred?

## Baseline observation

At baseline, `src/app/native_race_viewer.cpp` (`make_course_initial_state`, lines 837-856) uses a canonical A1 state for course 0. For other courses it selects the first collision face, spawns at its triangle centroid, assumes yaw `pi/2`, sets `ground_z=pos_z`, and marks the car on-ground. This path does not use the original shared start arrays. It is a concrete native fallback and a **FAIL** for claiming original non-A1 placement fidelity.

The four retained MCR-10 JSON traces begin with zeroed `(0,0,0)` position and yaw 0 before race initialization. Those early samples are not valid spawn evidence. The initialized A1 active-race state is the later tick-0 sample with nonzero position and yaw `pi/2`; first-moving samples after user input are not start placement. Observed initialized A1 samples currently cover rows 0, 1 and 2 only:

| Model row | Course | XYZ at initialized tick 0 | Yaw | Capture |
| ---: | --- | --- | ---: | --- |
| 0 | A1 | `(-0.021478, -2.439214, 0)` | `1.570796327` | `analysis/raw/mcr10_telemetry_flash2_row0_micro.json` |
| 1 | A1 | `(-0.021478, -2.472418, 0)` | `1.570796327` | `analysis/raw/mcr10_telemetry_comparison_row1_row1.json` |
| 2 | A1 | `(-0.021478, -2.499950, 0)` | `1.570796327` | `analysis/raw/mcr10_telemetry_baseline_row2.json` and `mcr10_telemetry_flash2_row2_drift_collision.json` |

The four saved telemetry streams show the first nonzero initialized pose at
tick 0, with zero measured XYZ velocity, throttle, and steering. The pose is
unchanged at the first sampled positive tick: tick 4 for model rows 0 and 1
and the baseline row-2 capture, and tick 6 for the second row-2 capture. The
first active sample indices are 45, 34, 21, and 56 respectively. This is
bounded evidence about the saved A1 streams; it does not establish whether
initialization work preceded tick 0, capture the copied slot sidecar, or
resolve the separate C2 tick-5 sample. The source-file SHA-256 values, in row
order above, are `be014919541dac0510b310114b890bd47d49347d60d55e62be2e710d64f40956`,
`b0c6b86031dd74400ae42bef6aa189d5753cdb39cfcdb9cd49b2ad1758673a11`,
`b8439dc6c3ac6b31036ae6351cc932ed7a4d55c22f32c46d90050f28378256f6`, and
`e465d9a51840253d51f04b9d2fdcb1bfe5993819adb29e9bc2a816daaad2f785`.

The model-dependent A1 Y values are an **open question**: they may be car-selection-dependent grid offsets, race-mode effects, or initialization timing. Existing telemetry arrays and prior differential reports used driver 0 as the player; the participant map means those prior player-specific interpretations require revalidation. Do not infer a selection rule from these three values alone.

A bounded native-only numeric check on 2026-11-14 compared those initialized
tick-0 samples with `mcr_race_viewer --drive` using A1/resource 0, slot 1,
variant 0, and model rows 0–2. Native printed XYZ matched each original sample
at nine significant digits; converting the original heading to float32 also
matched the native printed yaw. Maximum absolute XYZ differences from the
printed native values were `4.9016764e-9`, `3.8756181e-9`, and `9.1232311e-10`
for rows 0, 1, and 2. The original telemetry does not record the vehicle
variant, so this is numeric corroboration for the slot-1 candidate only. It
does not establish which slot was copied at original initialization or the
selection rule on any course. The exact native command, per-row log hashes,
and report are in ignored
`analysis/raw/mcr10-start-grid/a1-native-start-slot1-20261114/`; the report
SHA-256 is `accc67b7712c9e1281595af9580e55a6e78e6c2320cd046b0ae472b3150ab1ca`.

### A1 saved-pose correction across all model variants

The original A1 traces do not record a vehicle variant. The offline audit now
reads the 8-by-13 resource table directly from the pinned PE at VA `0x46c9c4`,
decodes all 13 DAT resources for each captured model row, hashes each
header-plus-vertex prefix, and recomputes the mode-1 `+0x80c` candidate. Within
each of model rows 0, 1, and 2, all 13 resources have identical geometry
prefixes and the same correction extent. Across all 13 candidates, slot 1 is
the best match for each saved tick-0 A1 pose; the calculated slot-1 positional
residual is `0.0` at the stored values, while slot 0 remains `0.1987999976`
world units away. The three invariant extents are `0.08921387046575546`,
`0.12241797149181366`, and `0.14995020627975464` for model rows 0–2. Each
recomputed variant-0 extent agrees with the retained native `--drive_start`
report within `4.92e-10`, the precision limit of the printed native values.

This removes the variant-0 assumption from the A1 *numeric correction* result;
it does not identify the original selected variant, capture the copied start
descriptor, or resolve why the static standard setup maps driver row 0 to slot
0. The variant invariance also applies to the row-2 correction used for the
A5 tick-1 candidate, but A5 remains a post-update sample without its original
variant or participant map.

Reproduce the full saved-pose and 39-resource audit with:

```sh
python3 analysis/scripts/audit_mcr10_saved_start_slot_matches.py \
  --output-json analysis/raw/mcr10-start-grid/saved-start-slot-variant-envelope-audit-20261114.json
```

The ignored report SHA-256 is
`031cd81a5dd68983d6a15f776963e1b5192893b3959e5aa3ca83c6041c8e809a`.

## Shared original start-state path

Static x86 tracing identified the start-state producer path `FUN_00421f10` to `FUN_0041fce0` and its consumer `FUN_0040c100`. It reads per-driver XYZ and yaw from coordinator-owned pointer tables and seeds position plus four wheel/contact XYZ values. This establishes where the original start data are read from, but not which code fills the pointer tables, the full configuration semantics, or a validated A-G runtime matrix.

For the fresh non-state-2 branch, `FUN_00419000` initializes coordinator `+0x337c` with descriptor dwords `[0,1,2,3,4,5,6,7]` at VAs `0x419326–0x419337`, then calls `FUN_00419580` at `0x419347`.
`FUN_0041ac40` copies those dwords to the stack descriptor passed to `FUN_00421f10` at `0x41ae21–0x41ae31`; `FUN_00421f10` copies that sidecar from second-argument `+0x370` into its local slot array at `0x422016–0x422028`, then passes it to `FUN_0041fce0`. That consumer indexes `param_2[i]`, so absent an intervening mutation the static default maps driver row `i` to start row `i`. After the call, `FUN_0041b1c0` clears `+0x337c` at `0x41b44d–0x41b45c` and remaps from `+0x335c` at `0x41b45e–0x41b479`. The `+0x335c` pointer is passed to `FUN_00444750` at `0x419e47`, where the UI helper retains it at `+0x16ec`; no write through it is shown in that helper body. The later callback-boundary trace locates unresolved virtual/event processing before the `FUN_0041ac40` sidecar copy, while the known `+0x335c` display path occurs after setup. The C2 runtime read at tick 5 is post-clear and does not capture the copied descriptors.

An additional pinned-x86 def-use trace rules out a hidden `+1` through the
participant map. In `FUN_00421f10` (RVA `0x21f10`), the second argument's
start-slot dwords begin at `+0x370` (`0x421f8e`) and are copied one per driver
row into a local slot array at `0x422016–0x422028`. Separately, when a driver
row is an active participant, the loop appends that driver-row index to
coordinator `+0x2b0bc` at `0x421fb9` and increments participant count
`+0x41000` at `0x421fc0–0x421fc7`. Thus `+0x2b0bc` maps participant entry to
driver row; it does not select a start slot. `FUN_0041fce0` then uses the
copied sidecar value for row `i` to index the course XYZ table
(`0x41fd81–0x41fd92`) and yaw table (`0x41fd9b–0x41fda8`). A participant
mapped to driver row 0 therefore uses descriptor row 0. Under the ordinary
`[0..7]` initializer that is slot 0. The resolved direct caller route sets
mode 1 and takes that ordinary branch; the state-2 profile restore is separate
and is not demonstrated for these captures. The C2 call-entry descriptor was not captured in this earlier analysis; the
authorized 2026-11-16 run later captured descriptor 1 on the selector-3 path,
documented at the top of this note.

Against the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the
`FUN_00421f10` dossier/pseudocode Evidence IDs are
`ev_72b22ee1038c4e4e86de54fb38ee7fc642369c6e5b9436b935349135b0ed4877` /
`ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`;
the `FUN_0041fce0` assembly/pseudocode IDs are
`ev_8032c0f0898c2ba6ad2531b7dbc7d8d0cc304f41bdab7f699a889b8bec4cc0e3` /
`ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b`.
Reproduce the relevant instructions with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x421f80 --stop-address=0x422058 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41fd81 --stop-address=0x42006e original/asphalt-duell/AsphaltDuell.exe
```

### Mode-value 3 one-participant start branch (2026-11-15)

A fresh pinned-x86 call trace identifies a separate start initializer from
the previously traced mode-1/5/6 `FUN_00421f10` route. In
`FUN_0041ac40` (RVA `0x1ac40`), the selector dword at coordinator `+0x3034`
is decremented and used to index the jump table at VA `0x41b0cc`
(`0x41aec8–0x41aeec`). Selector value 3 gives table index 2; its dword at
`0x41b0d4` is `0x0041af88`. That arm passes the coordinator and a local setup
record to `FUN_00422290` at call VA `0x41af94`.

At its separate function entry VA `0x422290`, `FUN_00422290` initializes the
three coordinator count fields `+0x41000`, `+0x40ffc`, and `+0x41004` to 1,
the first participant-to-driver entry `+0x2b0bc` to 0, and the corresponding
flags dword `+0x2af9c` to 1 (`0x4222e5–0x4222fd`). It sets a local descriptor
dword at `[ESP+0x18]` to literal 1 (`0x4222c3`). No instruction before the
seed call rewrites that dword; its address is passed to `FUN_0041fce0` at
`0x4224b5–0x4224bd`. In `FUN_0041fce0`, the descriptor dword is read as the
index into the course XYZ and yaw arrays (`0x41fd81–0x41fda8`), then XYZ is
seeded through `FUN_0040c100` and the correction helper follows. Thus, when
coordinator selector value 3 reaches this branch, driver row 0 is initialized
from course slot 1. The descriptor is literal and course-independent in this
branch; the course-specific start values still come from the selected course
arrays.

The same dispatch table sends selector values 7, 8, and 9 through
`FUN_004229f0` (call VA `0x41af69`). That function copies one descriptor dword
per row from each input record's `+0x378` field (record stride `0x6c`, copy at
`0x422a5b–0x422ab8`) into a local array, then passes it to
`FUN_0041fce0` at `0x422cb8`. Those three branches therefore have
input-dependent start slots; they are not covered by the selector-3 literal
slot-1 result.

This resolves the start-slot behavior of the selector-value-3 branch. Static
analysis alone does not map the visible `Zeitfahren` control (ID 2) to that
selector: the traced direct `FUN_00450040` caller supplies selector 1 only if
its conditional `FUN_00418da0` call is reached, and the corresponding ID-2
result skips that direct call. The later authorized C2 run targeted the
Zeitfahren route and observed selector 3 at dispatcher entry followed by the
selector-3 seed call with descriptor 1. The UI event ID/result itself was not
instrumented, so the mode association is runtime-corroborated for the
requested route rather than proven by a direct click-to-selector trace.

The other direct `FUN_0041fce0` caller in this setup dispatcher is also
separate: selector values 7, 8, and 9 reach `FUN_004229f0` through the switch
arms at `0x41af29`, `0x41af3a`, and `0x41af4f`. That routine copies per-row
descriptor dwords from its input bundle at `+0x378` into a local array
(`0x422a5b–0x422ab8`) and passes the array to `FUN_0041fce0` at `0x422cb8`.
Unlike the selector-value-3 branch, this route does not use a literal slot
descriptor. It has not been linked to the Zeitfahren event or the retained C2
run; its descriptor values remain input-dependent.

Reproduce the switch, jump-table entry, initializer and descriptor consumer
against the pinned binary with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41aec8 --stop-address=0x41af9d original/asphalt-duell/AsphaltDuell.exe
objdump -s --start-address=0x41b0cc --stop-address=0x41b0ec original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x422290 --stop-address=0x4224c2 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x422a54 --stop-address=0x422abc original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x422ca9 --stop-address=0x422cc0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41fd81 --stop-address=0x41fdbb original/asphalt-duell/AsphaltDuell.exe
```

The coordinator is found by scanning writable process memory for vtable value `0x0045CED0` and verifying the divisor at `candidate+0x234b8+0x8b8`. Prior telemetry located it at `0x001F715C`, with driver 0 at `0x0021A614`; these addresses are historical examples only. Current captures resolve pointers each run and record all eight start-array slots. The active participant count is at `+0x41000`; `+0x2b0bc` contains an inline `int32_t` participant-to-driver map, and `+0x2af9c` contains inline flags. The pinned executable's `FUN_0041efe0` setup at `0x41efaa–0x41efba` passes the driver array, participant count, map and flags to the controller bundle. `FUN_00447f10` stores them at bundle offsets `+0`, `+4`, `+8` and `+0xc` (`0x447f18–0x447f2a`). `FUN_00447f50` loops participant entries, reads `map[i]`, tests byte `flags[driver_index] & 2`, and when clear calls `FUN_0040d2b0` for that driver's 3000-byte-stride record (`0x44806c–0x448079`, `0x4480b2–0x4480c8`). In the selector-value-3 initializer, count is 1, map entry 0 is driver 0 and flags are 1; therefore that branch dispatches normalized controls to driver row 0. Retained C2 tick-5 map/flags likewise select row 0 with bit 2 clear, but do not record a nonzero controller sample or the setup selector. This establishes the control target conditional on those values. The separate authorized seed-boundary trace later observed selector 3 and descriptor 1 at the C2 call site, resolving the requested route's slot rule; it did not instrument the exact UI event/result edge or a controller input sample. Record those fields and all driver states before assigning a user-facing player identity.

Reproduce the controller-bundle and input-dispatch instructions against the pinned executable SHA-256 above with:

```sh
objdump -d -Mintel --start-address=0x41ef88 --stop-address=0x41efc8 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447f10 --stop-address=0x447f4c original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44806c --stop-address=0x4480d9 original/asphalt-duell/AsphaltDuell.exe
```

## Cross-league capture route

The tracked probe `analysis/scripts/capture_mcr10_start_state.py` reuses the isolated runner's menu sequence and direct `process_vm_readv` reads. It drives only the menu, sends no race-driving input, waits for coordinator tick `>0`, reads the shared start-array pointers and slots, participant map/flags, each direct driver state, renderer camera origins, and view coefficients, then schedules a private Xvfb screenshot. It records both requested UI actions and the actual selected resource ID from coordinator `+0x414b0`; only the latter may identify the captured course. To request resource N among the confirmed A-G stages, `--course N` sends `N // 5` `>>` league advances and `N % 5` `>` stage advances. A previous probe omitted the `>>` action: `--course 5` produced a screenshot that visually shows A5; its 24 XYZ floats match DAT resource 4 at relative `+0x340b3d`, but that run did not record `+0x414b0`, so its selected ID remains unverified directly. Course values are zero-based resources: league representatives A1/B1/C1/D1/E1/F1/G1 are `0/5/10/15/20/25/30`; a complete matrix uses `0..34`. The scheduled screenshot is a camera image, not a frame-locked camera-state measurement. No controller edge timestamps are inferred from the samples. For numeric camera origin, static tracing identifies `FUN_004215c0`'s raster origin as the value passed to `FUN_00441740`; its previous origins are stored per participant at the renderer owner `+0x3d8/+0x3e8`, with frame deltas at `+0x3b8/+0x3c8`. The renderer owner is resolved as `read32(0x0046f164)+0xbfb8` on each run.

The verified menu timing now used by the tracked probe is: Return at second 60 to dismiss the trailer (the old `--skip-trailer-after 15` arrives too early), main menu visible by 72; click `(82,110)` at 76 and 80 for single player; `(82,398)` at 86 for mode selection; `(530,410)` at 94 for Zeitfahren; `(443,449)` at 100 for car selection; model-row clicks `(530,373)` beginning at 110, spaced 3 seconds apart; `(438,432)` to enter the course selector; course selector visible by four seconds later; then `>>` and `>` stage navigation at 2-second intervals, followed by OK `(443,449)`. The course start confirmation is delayed six seconds after the final selector action. The high-water route (`--course 34 --model-row 7`) schedules its last course navigation at second 159, start at 167, screenshot at 175, and runner timeout at 178 seconds, within the 185-second bound.

The retained C2 capture follows the probe's intended Zeitfahren route: its
`start_click_runner_second` is 138, and its course-navigation clicks are at
126, 128 and 130. The archived C2 JSON does not preserve the earlier
Zeitfahren-selection click or a selector value before setup, so this is route
intent corroboration rather than a captured mode identifier. It still samples
at tick 5, after the start descriptor was consumed and `+0x337c` was reset.
The existing pose match therefore cannot establish whether row 0 used slot 0
at seed time and moved later, or whether a different descriptor reached the
seed routine.

### Seed-boundary probe preparation (2026-11-15)

The tracked `capture_mcr10_start_state.py` records every scheduled menu action,
including the requested Zeitfahren click, and defaults to a bounded WineDbg
GDB remote trace through the existing isolated runner pattern. It now captures
selector `+0x3034` at dispatcher entry `0x41aec8` and the descriptor at each
direct `FUN_0041fce0` call boundary: `0x422244` for selectors 1/5/6,
`0x4224bd` for selector 3, and `0x422cb8` for selectors 7–9. The latter
records the local descriptor array copied from input records at `+0x378`.
Post-seed breakpoints `0x422249`, `0x4224c2`, and `0x422cbd` capture the
branch-specific results. The common initializer join is `0x41af9d`; it runs
before the later conditional `FUN_0041b1c0` remap at `0x41b059` (selector 3
skips that remap). The probe also samples `0x420063` and `0x42006a`, directly
before and after the `FUN_0040d440` correction inside `FUN_0041fce0`, and
`0x4201b0` for the first update before and after. Its output includes profile
index `+0x33a4`, resource `+0x414b0`, participant map/flags, source and copied
slot maps, course XYZ/yaw arrays, all eight driver poses and model correction
fields, raw contact-region bytes, and camera origins/matrix fields. A capture
fails if GDB or WineDbg is unavailable, the Wine process is ambiguous, or the
remote session does not resolve the breakpoints; `--no-seed-boundary-trace` is
legacy passive polling and does not satisfy this gate.

Probe syntax compilation and the offline probe suite passed (7/7) on
2026-11-15. The first bounded C2 invocation used the runner's default isolated
headless mode and stopped before game launch because its Wine `DISPLAY` probe
did not report `:99`. Its logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261115T214226Z-30847`; the Xvfb
and input-helper smoke passed, while the Wine probe log contains only Mesa
DRI3 warnings and X-connection shutdown.

A later bounded C2 invocation at
`analysis/raw/runtime-traces/mcr03/followup/20261115T233727Z-45746` passed the
full smoke, including `Wine DISPLAY confirmed`, and verified the pinned EXE,
DAT, launcher, and read-only mounted ISO hashes. The trace log records
`NtCreateUserProcess` for `Y:\AsphaltDuell.exe` as Wine process `0x00ec`; the
file-access log records reads of the EXE and `datfile.dat` from the read-only
mounted media, and the Wine log records 640x480 DirectDraw surfaces. The probe
then failed at `find_wine_game_process`: its single immediate `winedbg info
proc` query listed Explorer and Wine services but no `AsphaltDuell.exe`, even
though the runtime log shows that process had just been created. GDB did not
attach, so this attempt provides no selector, copied descriptor, seed-time
pose, or camera measurement. The probe now retries Wine process discovery for
up to 12 seconds; the retry path is covered by the offline probe test but
remains unverified in Wine. No host-display fallback was used. Do not treat
either failed capture attempt or the prepared probe code as selector/seed
evidence.

The original intended run sequence (historical; a multi-course sweep is outside the bounded C2 trace attempt) was:

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/run/media/nerver/Asphalt Duell'
python3 analysis/scripts/capture_mcr10_start_state.py --course 0 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 5 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 10 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 15 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 20 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 25 --model-row 2
python3 analysis/scripts/capture_mcr10_start_state.py --course 30 --model-row 2
```

The proposed first-stage league representatives and high-water course index 34 were not captured. The retained C2 and A5 files are limited observations described in the matrix; they do not complete a 35-course runtime sweep. A later authorized C2 seed-boundary capture is recorded above, but no additional original runtime course sweep was run.

## Explicit 35-course status matrix

The selector-3 assignment rule is **PASS** for the requested Zeitfahren C2
route: the runtime dispatcher selected 3, and its seed call used descriptor 1
for driver row 0. Static control flow takes the same selector-3 branch after
loading each selected course's start arrays. The native resource matrix
validates that slot 1 and the corrected pose work across all 35 course
resources and all 104 model resources. The table below records direct
per-course original runtime pose/camera samples; a generic selector rule does
not fabricate missing per-course runtime snapshots. “Native baseline”
describes the pre-edit code path.

| Resource | Course | Native baseline at `a3cfa21` | Original runtime pose evidence | Camera evidence |
| ---: | --- | --- | --- | --- |
| 0 | A1 | canonical fixed state | Partial: rows 0/1/2 initialized tick-0 poses numerically match corrected DAT slot 1 across all 13 variants per model row; active player map and copied descriptor are absent | Existing A1 screen evidence; no synchronized camera fields |
| 1 | A2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 2 | A3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | Existing observed raster camera is not race-start camera evidence |
| 3 | A4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 4 | A5 | face-0 centroid, yaw `pi/2` | **Observed numeric candidate** at tick 1: the captured eight-slot array matches DAT resource 4, and driver0's direct pose matches corrected slot 1 using the row-2 correction `+0x80c=0.149950206` (position residual `2.80e-10`). The row-2 correction is identical across all 13 pinned variants. Corrected slot 0 is `0.210800052` away in Y. The capture lacks a direct selected-resource field, participant map/flags, original model variant, and original `+0x80c`; the `player` record is the historical driver0 pointer. This is not a semantic player-slot pass. | First-run screenshot visibly shows A5's grid/gantry; numeric camera origin **UNVERIFIED** |
| 5 | B1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED**; retake with the corrected `>>` league advance and verify coordinator `+0x414b0`. | **UNVERIFIED** |
| 6 | B2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 7 | B3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 8 | B4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 9 | B5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 10 | C1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 11 | C2 | **FAIL (historical baseline)** at native tick 0: the removed face-0 centroid and A1 projection placed the car on green scenery. Current native slot-1/camera path capture shows the vehicle on the C2 asphalt grid; this is a native diagnostic result, not original/native parity. | **Selector/slot PASS; exact pose UNVERIFIED**: dispatcher selector 3 was observed at VA `0x41aec8`; its seed call at VA `0x4224bd` used course resource 11 and descriptor 1. The call-side state reports participant 0 → driver row 0 and eligible row-0 flags. The immediate post-`FUN_0040d440` state and first update were not captured. The tick-5 pose independently matches corrected slot 1 numerically. | **C2 numeric camera path PASS (bounded samples)**: tick-5 and tick-633 raster origin is `(5454,3444)` with the captured matrix/bias/viewport. Current native candidate reproduces that origin; its `OriginalVehicleState.forward` mapping to `+0x750` remains inferred. Native screenshot shows the road, but original/native image and course-wide camera parity remain **UNVERIFIED**. The old `(5776,2210)` course view was navigation-only. |
| 12 | C3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 13 | C4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 14 | C5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 15 | D1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 16 | D2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 17 | D3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 18 | D4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 19 | D5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 20 | E1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 21 | E2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 22 | E3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 23 | E4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 24 | E5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 25 | F1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 26 | F2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 27 | F3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 28 | F4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 29 | F5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 30 | G1 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 31 | G2 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 32 | G3 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 33 | G4 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |
| 34 | G5 | face-0 centroid, yaw `pi/2` | **UNVERIFIED** | **UNVERIFIED** |

## Historical limitations and next checks (2026-11-14 snapshot)

- **Observed:** the native pre-edit fallback and static original shared-array reader described above; initialized A1 states for model rows 0-2; A5 tick-1 shared start-array values for slots 0-7 and an A5 grid screenshot from a run requested as course index 5, later identified as DAT resource 4/A5 by its captured start-array bytes and image; exact canonical local hashes; isolated runner smoke pass. The native C2 tick-0 capture shows the vehicle on green/rocky scenery away from the roadway; C2 face-0 vertices and centroid are in `analysis/raw/mcr10-start-grid/native-c2-face0.txt`.
- **Inferred:** one runner click moves one course selector item; a screenshot at start-click plus eight seconds shows the static starting camera after the start gate. This must be checked in the output logs and image for each course.
- **Unverified at this snapshot:** pre-seed participant source arrays/flags and active driver-row-to-slot mapping for A1, A5, and other setup selectors; all-course original start positions/yaw; numerical camera state; race-mode effects; and whether row-dependent A1 offsets are true car-selection offsets or a capture/init-state difference. The later authorized C2 trace resolved selector 3, participant 0 → driver row 0, and descriptor 1 for the requested Zeitfahren route, as recorded above.
- Captures requested by 100 Hz polling are not guaranteed to coincide with the start initialization instruction. Keep the first active tick record as a sampled runtime value. The remaining original-runtime gaps are the UI event/result edge and the immediate post-correction/first-update state, contact fields, and seed-time camera.
- Do not use this note to claim course-start parity. The native course raster uses a separate navigation/camera transform and is not evidence of the original race camera.

### Corrected C2 capture attempt (2026-11-13)

The first tracked probe route for resource 11/C2 was launched after a passing isolated
runner smoke check, with the old menu clicks, league advances at runner seconds 100 and 102, a stage
advance at 104, start at 111, and screenshot scheduled at 119. The probe failed
before coordinator discovery and before any `first_active` sample was written:
`TimeoutError: timed out waiting for AsphaltDuell.exe`. Therefore it produced no
selected-resource ID, active start arrays, participant mapping, or synchronized
camera values; C2 original start remains **UNVERIFIED**. The runner's ignored
evidence directory is
`analysis/raw/runtime-traces/mcr03/followup/20261113T195448Z-1725558/`.
`wine.log` shows the Windows game process (`00f0`) created, but Linux `/proc`
descendant discovery did not find a matching PID. The isolated runner ended
status 1 and its `trailer-input.log` reports that no X11 window remained under
the pointer for three observations. Existing ignored probe discovery code has
the same descendant-only assumption, so this is a Wine process-topology issue
to resolve before another launch, not evidence about C2 selection or start
placement. Preserve this failed attempt as a harness limitation; do not infer
that C2 was captured from its screenshot or the runner's requested route.

The tracked probe's process discovery was then changed to scan `/proc`
globally for a live candidate only when all identity checks pass: its Linux
comm starts with `AsphaltDuell` (the observed comm is truncated as
`AsphaltDuell.ex`), its command line contains `AsphaltDuell.exe`, its
environment contains the exact
dedicated `WINEPREFIX`, and its `MCR03_RUN_DIR` resolves to a newly-created
direct child of the isolated `followup/` run directory. The pre-launch set of
run directories is captured before starting the runner. A missing or
inaccessible environment, stale run directory, wrong prefix, or absent game
name rejects the candidate. Deterministic metadata fixtures passed using
`python3 analysis/scripts/test_capture_mcr10_process_discovery.py`. This
addresses the observed descendant-only discovery mismatch, but had not yet
been validated against a new Wine launch at that point; original C2/B1/A1
runtime values remained **UNVERIFIED**.

The scheduled C2 image also resolves why there are no runtime values: both
`picker-119s.ppm` and `screen.png` show the German top-level menu
(`Einzelspieler`, `Mehrspieler`, `Fahrer`, `Optionen`, `Info`, `Beenden`), not a
course selector or active race. The PPM and PNG are 1024x768; game content is
rendered in the same 640x480 upper-left area as the prior successful A5 race
image, with the rest black. They differ only in the pointer pixels. The earlier
A5 run (`20261113T193557Z-1716486`) shows the race countdown and grid at its
scheduled `picker-118s.ppm` capture.

Subsequent controlled checkpoints show that sec15 Return misses the intro
window; a Return at 60 succeeds, with the main menu visible by 72. The failed
C2 schedule therefore had no verified menu state before its sec37-92 clicks.
Its later clicks at (530,373) and (438,432) were scheduled as car/course
actions although its final image remained at the main menu. This stale schedule
and absence of state checkpoints explain why this run cannot support C2 course
selection. XTEST logs show event injection only, not menu handling. A secondary
difference is C2's first click targeting X11 XID `0xa00003` while subsequent
C2 clicks and all A5 clicks targeted `0x800042`; this was retained as a signal
but is not needed to explain the known stale schedule. No game state is
attributed to this failed C2 run.

The earlier A5 screenshot/runtime sample did reach the race and is retained as
an observed A5 image/array sample, but its old fixed-time route has no
intermediate menu screenshots to explain its progression. Its exact transition
sequence is therefore **UNVERIFIED** and is not evidence that the old schedule
is reliable. The tracked probe now uses the checkpoint-validated sec60 Return
route above. It captures start arrays and participant mapping at the first
active tick, then separately samples late camera values near the scheduled
screenshot: tick, participant map/flags, raster origin/delta, source driver
vectors, scale/scratch, view coefficients/bias, and viewport dimensions. The
two samples are independently timestamped and are not asserted to share a
frame. The corrected C2 capture and its outcome are recorded below; no further
run is included in this evidence update.

### Corrected C2 start capture (2026-11-13)

The corrected tracked probe used Return at 60, the menu checkpoint route above,
then two Liga `>>` clicks and one stage `>` for requested resource 11. The
actual value read from `coordinator+0x414b0` is **11**, so the course
attribution is validated. The race screenshot is
`analysis/raw/mcr10-start-grid/mcr10-start-course-11-model-2-screen.png`; it
shows the yellow car on the C2 roadway at the grid/gantry. The scheduled
isolated capture is
`analysis/raw/mcr10-start-grid/mcr10-start-course-11-model-2-picker-146s.ppm`.
Raw process telemetry is in
`analysis/raw/mcr10-start-grid/mcr10-start-course-11-model-2.json`, with runner
logs under `analysis/raw/mcr10-start-grid/` and the full ignored run directory
`analysis/raw/runtime-traces/mcr03/followup/20261113T204616Z-1756517/`.

At first sampled nonzero coordinator tick **6**, the participant count was 1,
participant map entry 0 mapped to driver 0, and mapped driver flags were 1;
driver0 satisfies the static input-target predicate (`flags & 2 == 0`). This
input mapping does not identify a start-array descriptor slot. The selected
resource ID is 11 and all eight runtime array rows byte-match DAT resource 11:

| Driver slot | XYZ | Yaw (radians) |
| ---: | --- | ---: |
| 0 | `(7.057903,-8.024376,0)` | `-3.141593` |
| 1 | `(7.057903,-8.254376,0)` | `-3.141593` |
| 2 | `(7.057903,-8.484376,0)` | `-3.141593` |
| 3 | `(7.057903,-8.714376,0)` | `-3.141593` |
| 4 | `(7.581746,-8.024536,0)` | `3.140303` |
| 5 | `(7.581450,-8.254536,0)` | `3.140303` |
| 6 | `(7.581153,-8.484536,0)` | `3.140303` |
| 7 | `(7.580856,-8.714535,0)` | `3.140303` |

Driver0 direct state at tick6 is `(7.2078530,-8.2543764,0)`, yaw `+3.1415927`.
Runtime slot1 is `(7.0579028,-8.2543764,0)`, yaw `-3.1415927`; the positions
differ by approximately `(+0.1499502,0,0)`. This mirrors the earlier A5
observation: resource4 slot1 `(3.0139635,-1.9488937,0)`, yaw0 versus direct
driver0 `(2.864013,-1.948894,0)`, approximately `(-0.149950,0,0)`. The paired
offsets resemble a `-0.15` displacement along the heading vector, but remain
an **inference/question** about physical body origin and selected array slot.
Static tracing now establishes that `FUN_0040c100` copies the point selected by
its descriptor index into driver XYZ; the writer's descriptor index is not
traced, so these runtime comparisons do not establish which row initialized
driver0. Keep the exact DAT byte match separate from runtime slot semantics.

The first-active sample also contains camera raster origin `(5454,3444)`,
delta `(0,0)`, view matrix coefficients
`[199.12128,199.12128,0,0,-68.10349,68.10349,264.61743,0]` and bias
`(-5973.6382,2617.6130)`. The separately requested late sample is null. The
probe anchored its late-sample deadline to discovery of the game executable,
which occurred about 27 seconds after runner start; adding the full 146-second
capture delay to that late anchor put the target beyond the 149-second timeout.
This capture predates the action-clock marker and records no action-clock elapsed
time for either first-active sampling or screenshot capture. The process-discovery
elapsed value cannot be converted reliably into runner action time. No timing
proximity or frame lock can be claimed for this capture.
The captured screenshot verifies the C2 grid visually, not exact camera-state
parity. The first-run JSON predates per-driver camera scale `+0x7dc`, scratch
floats `+0xb68`, and viewport dimensions in the first-active sample.

### C2 camera follow-up (2026-11-13)

After the single-camera follow-up, selected resource ID remained 11 and a
non-null `late_camera_sample` was recorded in
`analysis/raw/mcr10-start-grid/c2-camera-followup-20261113T205817Z/mcr10-start-course-11-model-2.json`.
It includes driver0 source vectors, camera scale `0.04218457`, scratch
`(7.250037,-8.254376,0)`, raster origin/delta `(5454,3444)/(0,0)`, view matrix,
bias and viewport `(640,460)`. However, it is not a later camera frame: both
the first-active and follow-up reads are tick 6, with game-process elapsed
values `116.7880` and `116.7911` seconds (about 3 ms apart). The `screen.png`
and `picker-146s.ppm` from this follow-up show only the HUD on a black playfield;
they do not visually confirm the track. The earlier corrected C2 image remains
the visual grid evidence.

The run-directory timestamp is `20:58:35Z`; the first scheduled click (sec76)
was logged at `21:00:24Z`, and the `picker-146s.ppm` capture at `21:01:34Z`.
This shows that runner setup precedes the headless session's click/capture
timer. In this follow-up, outer-wrapper elapsed at first-active was `177.6482`,
while the configured capture delay was 146 seconds. Driver0's source position
is `(7.207853019,-8.254376425,0)`, forward vector
`(-1,-4.1e-10,0)`, and scale `0.042184573`; the pre-rounding double
`position - vector*scale` X value differs from scratch by `3.9861e-7`. After
the x86 float32 store, predicted X is `7.2500376701` versus observed
`7.2500371933`, exactly one ULP (`4.7683716e-7`); Y differs by `1.3092e-8`.
The documented
projection/truncate/viewport path also yields raster origin exactly
`(5454,3444)` for this sample. The single-tick numeric transform is
behavior-verified; visual camera parity remains unverified because the
follow-up playfield is black and both reads are tick6 about 3 ms apart.

The outer `Popen` timestamp does not match the headless-session action clock.
`mcr03-headless-session.sh` now writes a monotonic timestamp to
`action-clock-start-monotonic-ns` immediately after `game_pid=$!`; the final
bounded run used that marker for late-camera deadlines and elapsed fields.
The marker/deadline helper tests pass and the runtime capture exercised it.

### Final C2 sidecar and correction capture (2026-11-13)

The final no-driving-input capture used a distinct ignored output directory:
`analysis/raw/mcr10-start-grid/c2-final-sidecar-20261113T211009Z/`; full runner
logs are in
`analysis/raw/runtime-traces/mcr03/followup/20261113T211037Z-1767545/`. The
actual selected resource ID is 11. At first active tick 5, `coordinator+0x337c`
contained eight int32 zero values after the initial descriptor-array copy/clear;
static RE review confirms these are post-clear values, not selected slot
indices. Driver0 `+0x80c` was float32
`0.1499502063` (raw bytes `8c8c193e`). Participant count/map/flags were
unchanged: one participant maps to driver0, flags1, satisfying the static
input-target predicate. The direct pose and start rows are preserved in the
JSON beside these raw fields. Direct driver0 pose is
`(7.207853,-8.254376,0)`; start-array row0 is
`(7.057903,-8.024376,0)`; row1 is `(7.057903,-8.254376,0)`. Direct pose
differs from row0 by approximately `(+0.149950,-0.230001,0)`. The observed
`+0x80c` correction is `0.1499502063`; with yaw near `+pi`, its direction
accounts for the approximately `+0.149950 X` component but not the `-0.230001 Y`
component. Row1 has matching Y and differs by `+0.149950 X`, but the static
fresh-setup default is driver row0 to array row0, absent mutation before the
copy. These observations therefore do not establish that the sampled direct
state is the immediate initializer output or that row1 initialized driver0.
Tick-5 state may reflect later updates; the copied descriptor array was not
captured. The runtime pose/initializer relationship remains **UNVERIFIED**.
The post-clear `+0x337c` zeros cannot resolve this discrepancy.

The camera sample was read at tick 633, action-clock second `145.7017`, for
scheduled screenshot second 146. It carries source position/vector, scale,
scratch, renderer origin/delta, view coefficients/bias and dimensions. Its
float32 scratch X matches the correctly rounded `position-vector*scale` result
exactly (`7.2500376701`); the camera projection yields `(5454,3444)`. The final
`screen.png` and `picker-146s.ppm` visibly show the yellow C2 car on the grid and
road. The telemetry sample and screenshot are close in time but not
frame-locked. An earlier follow-up screenshot at the same course was black;
this final capture provides the valid visual C2 reference. No further Wine run
was performed. The final isolated smoke passed in
`analysis/raw/runtime-traces/mcr03/followup/20261113T211009Z-1767209/` before
capture. Validation passed: Python compilation, 3 process/timing fixtures,
`bash -n` on both runner scripts, and `python3 analysis/scripts/check_docs.py`.
The capture command was:

```sh
python3 analysis/scripts/capture_mcr10_start_state.py --course 11 --model-row 2 --outdir analysis/raw/mcr10-start-grid/c2-final-sidecar-20261113T211009Z
```


## Mission-gate status after C2 trace (updated 2026-11-16)

The selector-3 route is now observed at dispatcher entry and at its seed call:
resource 11, participant 0 to driver row 0, descriptor 1. The earlier
mode-1/5/6 slot-0 expectation described a different branch and does not
contradict the captured selector-3 assignment. The native mode-specific
initializer selects slot 1 and applies the traced model correction. The
selector-3 branch is course-generic; all 35 course/model combinations are
covered by the local native asset matrix.

**Verdict:** PASS for the selector-3 player-to-slot rule and the native A–G
initialization matrix. The start-selection P0 can close. Keep full
original/native initial-pose, ground-contact, and camera parity **UNVERIFIED**:
the single authorized trace stopped before the post-correction and first
update snapshots, and the menu event-to-selector edge was not captured. This
separates the now-resolved slot assignment from the remaining pose/camera
measurements.

The A1 tick-0 comparison above remains bounded numeric corroboration for three
model rows. The C2 trace now resolves the slot descriptor directly for the
requested route; the old A1/A5/C2 position comparisons still do not capture
the immediate post-correction pose.

A read-only Ghidra review of the pinned executable found no direct pre-copy
mutation that explains the discrepancy. `FUN_00419580` calls
`FUN_0041c130` (RVA `0x1c130`, call VA `0x41a200`); the inspected routine reads
`+0x337c` into a local structure but has no direct coordinator-array store.
The escaped `+0x335c` pointer reaches `FUN_00444d30` (RVA `0x44d30`), whose
identified accesses read entries and format UI fields; no write through that
pointer was identified. `FUN_0041b1c0` clears/remaps the arrays only after
`FUN_00421f10` returns. These direct-reference findings still cannot rule out
an opaque alias/callback write. Full static references and boundaries are in
[start-grid data](MCR-10-START-GRID-DATA.md).

### Static start-configuration branch trace (2026-11-13)

Read-only inspection of the pinned executable narrows the C2 discrepancy but
does not resolve it. In `FUN_00419000` (RVA `0x19000`), the branch at VA
`0x41930a` tests coordinator `+0x3034 == 2`. The standard branch writes
`[0,1,2,3,4,5,6,7]` to `+0x337c` at VAs `0x419326–0x419337`, then enters
`FUN_00419580` (RVA `0x19580`). The state-2 branch changes the mode field and
calls `FUN_0041c220` (RVA `0x1c220`, VA `0x41931f`) before that setup.

`FUN_0041c220` reads the selected mutable record index from coordinator
`+0x33a4` (VAs `0x41c252–0x41c265`), calls `FUN_004401b0`, and copies eight
record dwords at offsets `+0x2c0..+0x2dc` into coordinator `+0x337c`. The
record accessor `FUN_0044ed40` returns `0x46f528 + index*0x2e4`. A follow-up
trace established that this is the persisted profile table: `FUN_0044ed20`
returns buffer base `0x46f1f8`; `FUN_0044fdf0` initializes eight `0x2e4`-byte
records at base `+0x330`, reads exactly `0x1a54` bytes from
`%WindowsDirectory%\AsphaltDuell.ini`, validates the dword at `+0x1a50`, and
writes the same-sized buffer back. `FUN_004401b0` writes the record index to
its local first dword and copies the record to the following dword, so the
`FUN_0041c220` source array is record payload offset `+0x2c0`.

The ignored prefix file
`analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini` is SHA-256
`adf4857f8c49f5fb43500b7ed7cc9d3e0ac36a915abb468b28aba0897b8961b3`, size
`0x1a54`, with footer value 2 at `0x1a50`. All eight records' arrays at
`0x330 + index*0x2e4 + 0x2c0` contain eight zero dwords. Those persisted values
would map each row to slot 0 if copied unchanged; this available profile does
not explain C2's slot-1 fit. The exact runtime branch and the pre-copy values
of coordinator `+0x3034`, `+0x33a4`, and `+0x337c` remain uncaptured. The
retained `+0x337c` value is post-remap. The profile file is an on-disk
observation, not a snapshot of the coordinator memory at race initialization.

The separate `FUN_00419580` / `FUN_0041ac40` trace confirms that the standard
branch's descriptor map is copied into the sidecar before the later
`FUN_0041b1c0` clear/remap. The earlier inspection of `FUN_0041c130` (RVA
`0x1c130`, call VA `0x41a200`) found reads of `+0x337c` but no coordinator
array stores in that routine. Those results constrain the standard path; the
state-2 restore above is a distinct pre-setup path.

Evidence identifiers for this static trace (all against executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`):
`FUN_00419000` `ev_577fe2db6630e143c01f3a8cf01667fae88dd88e554e0d20f0942962808d1947`;
`FUN_00419580` `ev_218da8162e359c309d897ead3c3414c1f4541ae98cef7490c80cf884a8fa816e`;
`FUN_0041ac40` `ev_245e75955af8f4f60681ae4004eacab4adb77e17e0b3b7bb4d995823d247f866`;
`FUN_0041c220` `ev_46b7d8736a90a3375a2395a8384409f752437f42a408dae2f96fe3be0f0504cf`;
`FUN_004401b0` `ev_1d178aa6d3117e3b57859cecfc94112d933d43819993754e20437949904cb3bc`;
`FUN_0044ed40` `ev_81766c0d6acc967a4106a8b90d3e63794fbe54a5fe758f50738d84c68d094a82`;
initial record bytes `ev_fe58d7cae676cba8de5f3f2c0ec3dd16991d8441a11972d950858228b2ff57e2`;
`FUN_0041b1c0` `ev_57856867eab229046d18014ab68fb60117c19a66e26cd4431d4834e97bafa1f5`.
No Wine run or runtime-memory read was performed for this follow-up.

Profile-path evidence against the same executable SHA-256:
`FUN_00419000` assembly `ev_70d03e7c8b3b45907052564db8545aa22747a0c82feca85b40d86b2faff257ad`;
`FUN_0041c220` assembly `ev_18635eb3c756383fd164bcab8dcee670f684f8901ba6258faaac9b06149f2cf5`;
`FUN_004401b0` assembly `ev_680a747156139dac14fdc5883bbb7acf29fd8dd45da30ad3c0a312f4dcd1f978`;
`FUN_0044fdf0` pseudocode/assembly `ev_44c11e931e425164164ac0e82f585251228b231759aac2db7f623d2293551ca7` / `ev_66ced54bbafb401ef5e54f03a611caebef170a8382d8ec294bc41b7deeec2751`;
`FUN_00426da0` / `FUN_00426eb0` `ev_ab42d2911ee8baa89faa0ce584d1dc07ddff3c81926abf36a9101a1e4efaedd0` / `ev_f2a261ce2707f880c91f4e6a2e167f856a35ebb03d8b0f45ef77aa0d8bfe951c`;
profile buffer accessors `FUN_0044ed20` / `FUN_0044ed40` `ev_a627d34fcba64fca527f69804f1f208b0871aec38d7a5940931f892ef0d3933c` / `ev_750971dd3ea1def274b4f71e87bac4ebf297586076ac5489faf6c3780993ad64`;
the `.ini` path string and references `ev_c9755c2eea5d16cc2dd2c816f4c69eb76bda3b0f7687e991718acf185423be3c` / `ev_822269ac02d57e804a9ab08b005709e62c7adc6fa9fded47ac3fb661af4d6e7f`.

### Setup selector source (read-only Ghidra follow-up)

The state-2 branch input has a static producer. `FUN_00418da0` (RVA
`0x18da0`) receives a setup-buffer pointer, reads its dword at `+0x14` at VA
`0x418e40`, and stores it to the temporary selector object's `+0x3034` at
`0x418e43`. It reads the byte at setup-buffer `+0x18` at `0x418e49`; if that
flag is nonzero, the branch at `0x418f52` instead forces `+0x3034` to 5 at
`0x418f56`. Otherwise the copied dword is passed into `FUN_00419000` at
`0x418f95`. There, value 2 selects the profile restore path already described
above; the non-profile path writes `[0..7]`, which the mode-1/5/6 seed branch consumes.

`FUN_00450040` is the only resolved direct caller of `FUN_00418da0` in the
complete Ghidra caller result. A full disassembly search of the pinned `.text`
also finds one direct call instruction, at VA `0x4501cd`. The surrounding
instructions initialize a setup context and pass its buffer to
`FUN_00418da0`; they set the buffer's `+0x14` dword to 1 and `+0x18` byte to
0. This confirms the direct-call path takes the standard branch, while leaving
indirect calls and the actual C2 runtime route outside this static result. It
identifies where the branch value comes from, but not how a selected UI option
populates the buffer or which route C2 used. The C2 capture did not record
this buffer, `+0x3034` before the branch, or selected profile index `+0x33a4`;
its post-remap `+0x337c` cannot distinguish the standard and profile paths.
Thus the branch producer was **PARTIALLY TRACED** in this static-analysis
snapshot. The later authorized 2026-11-16 C2 capture observed selector 3 at
dispatcher entry and descriptor 1 at the seed call; it resolves the requested
Zeitfahren route's slot selection. The precise UI event/result edge and
post-seed state remain unverified. The 2026-11-15 attempt described here
stopped at its prelaunch Wine `DISPLAY` check; that failure is historical.

The direct caller initializes the setup fields: `FUN_00450040` loads 1 into
`ESI` at VA `0x450158`, writes it to setup-buffer `+0x14` at `0x45017d`, and
writes zero to byte `+0x18` at `0x450174`. It optionally calls
`FUN_00450260` at `0x4501b7`, pushing the setup-buffer pointer first and `EBP`
(the allocated `puVar3` buffer) second; caller cleanup at `0x4501bc` confirms
the two stack arguments. In `FUN_00450260`, the first argument is passed to
`FUN_0042cce0`, which loads DAT resource `0x99` into that buffer through
`FUN_004297d0`. The setup-buffer pointer is the second argument: the helper
loads its value at `0x4503f0`, saves it at `0x450418`, and restores it through
`FS:[0]` at `0x4506c5`; the pointer is not dereferenced or forwarded to a
callee. This rules out a write through that pointer inside this helper, but
does not establish that this is the C2 race-setup route.

### Zeitfahren control event versus race selector (pinned x86, 2026-11-15)

The mode-selection screen shows the `Zeitfahren` button (ignored screenshot
`analysis/raw/mcr10-start-grid/ui-mode-89s.png`, SHA-256
`0b15e8c8c307fdbc3d809dbd93dec0d1217477d62ba5a98f1d4ba101fb8fcb54`). In
`FUN_0042df30` (RVA `0x2df30`), VA `0x42df56` obtains string resource `0x95`,
then pushes control ID 2 at `0x42df65` with that string to `FUN_00428e00`.
The screenshot identifies that visible control as `Zeitfahren`; it establishes
the UI control/event ID, not coordinator selector `+0x3034`.

In the resolved direct caller `FUN_00450040`, single-player state
(`byte [0x46f164+0xc637] == 0`) invokes dialog-result handler
`FUN_00450260` at `0x4501b7`. The handler reads the selected result through
thunk VA `0x447a30` (to `FUN_00427120`) at `0x450437`. Result 2 branches to
cleanup at `0x4504a4`; the handler returns zero at `0x4505a9`. The caller tests
that return at `0x4501bf` and takes cleanup at `0x4501e8`, skipping its direct
`FUN_00418da0` call at `0x4501cd`. The control-to-result mapping is visible in
the pinned instructions: `FUN_0042dd10` sets the dialog root vtable to
`0x45d220` at `0x42de59`; that table's slot `+0x64` (`0x45d284`) points to
`FUN_0042e000`. `FUN_00427300` dispatches the relevant `0x466` child event
through slot `+0x64` at `0x4279cb`. `FUN_0042e000` reads the selected child's
ID at `0x42e014–0x42e01b`; ID 2 dispatches argument 2 through root vtable slot
`+0x04` at `0x42e05b–0x42e061`. That slot points to `FUN_004272e0`, which
stores 2 in the root result field `+0x8` at `0x4272e7–0x4272ef`. The event
pump `FUN_00427120` returns that field at `0x42720e–0x427213`. Thus a child
event for this Zeitfahren control, if delivered through this callback, returns
result 2 to `FUN_00450260`, which returns zero and causes `FUN_00450040` to
skip its direct `FUN_00418da0` call. No retained C2 artifact records the
click/event transition. Result `0x3ea`
is a distinct branch that returns true; it is not the result produced by this
control-ID-2 callback path. The control ID is not itself coordinator selector
`+0x3034`, and the constructor's separate temporary `+0x3034=5` is not
evidence of the active race selector.

Consequently, this direct caller's standard `[0..7]` initialization is
skipped for the corresponding single-player dialog-event path. This static
callback trace does not reveal the subsequent race-mode entry. A later
authorized C2 run targeting Zeitfahren observed selector 3 at dispatcher
entry, then hit the selector-3 seed call at VA `0x4224bd` with descriptor 1
for resource 11. That runtime result resolves the slot rule for the requested
route and supersedes the earlier pose-only inference. The direct control
ID/result transition itself remains unrecorded, so the precise UI event-to-mode
edge remains an open measurement.

A read-only mode-pipeline check adds one boundary to that inference. The
`FUN_00418c10` initializer writes mode 5 at VA `0x418c18`, but the resolved
`FUN_00450040` caller later sets setup `+0x14=1` and `+0x18=0` before calling
`FUN_00418da0`. In `FUN_00419000`, the call to `FUN_0042e2b0` at VA
`0x419150` passes the address of selector `+0x3034`; `FUN_0042e2b0` reads
`*param_3` at `0x42e463` but does not directly store through that pointer in
its analyzed body. It passes the pointer to `FUN_0044d780`, which stores it in
temporary helper field `+0x16cc` at VA `0x44d791` without directly
dereferencing it in that body. Later UI consumers or callback effects remain
unverified. At the time of this static pass, the C2 live branch and copied map
were uncaptured. The later authorized 2026-11-16 trace captured selector 3 and
descriptor 1 for the requested Zeitfahren route, resolving slot selection but
not the menu event/result edge. Also, at the
captured yaw of π, `FUN_0040d440`'s `+0x80c` correction changes X and leaves Y
unchanged to float precision (`0x40d4ef–0x40d4fd`). It cannot explain the
approximately `-0.230001` Y difference between the slot-0 prediction and C2
tick-5 driver0 pose; that value equals the slot-0-to-slot-1 row spacing.

Additional Ghidra evidence against the same EXE hash: `FUN_00418da0` complete
dossier `ev_118ee4834a214b432dffa0d0ab82af3ffc95aec21d7b00861c4a7a4024766d26`,
its assembly page `ev_9f1af8caa79af9625d7083687484ed10fb75d38bf28560fb20b3bdd10a4a411d`,
and `FUN_00450040` dossier
`ev_f8fc85ab6b0e62ccdeaffd3c6521820a36aac251722439364de41e6572b8b050`;
the branch body dossier for `FUN_00419000` is
`ev_98de7bf506694f009a16906a27412de8c8c95cd5d24e89d72e80fe28b7972809`.
The follow-up call-site assembly is `ev_97816c28053e900c815a7218f3e684dd04747b3a00b7ba053f6857b476929820`; direct caller results are
`ev_afafb402a78e6b4267e5875580d7905621004cdd3401ed784ecc5852e463b20b` for
`FUN_00418da0` and `ev_da1a61bc9864890b54e6b124064cb0bf0e6a4ec1c62d789594c24f003363c330`
for `FUN_00450040`. The current-session 15-record bundle, including the
`FUN_00450260`, `FUN_0042cce0`, and `FUN_004297d0` dataflow review, is retained under ignored
`analysis/raw/mcr10-start-grid/rea-mcr10-selector-caller-evidence-20261114.json`
(SHA-256 `12c6ef50eba97af15b6285fa67a472d1ad2c675633496dd1df2db52e60d2d916`).
The 13-record mode-pipeline bundle is retained at
`analysis/raw/mcr10-start-grid/rea-mcr10-mode-pipeline-evidence-20261114.json`
(SHA-256 `45fb79f838bed904843bd0a9aa77df2d40cf526fd3534f0490e62d7801ec8153`).
Its `FUN_0042e2b0` pseudocode/assembly evidence IDs are
`ev_69ffa4cefa34d0d4d270f453fb22b22d8e1475adf9de821dac876b91a2be9b9a` /
`ev_d58dc84f5e46bd80ccf0435beea56848fad82693c89c5cc20fb09ee483355e37`.
The selector helper follow-up is retained in the two-record
`rea-mcr10-selector-ui-helper-evidence-20261114.json` bundle (SHA-256
`919ff792b742b4593674997ce7c4ababe272d1ab55e463c41d6ab03ecb4d05a5`);
`FUN_0044d780` pseudocode/assembly IDs are
`ev_fbffd9b2667c6e9a0039ebedd311b652afec6152b8ae48ab340d0ea88519e01e` /
`ev_52ac97c9094fbbea236da7f4af3d94bfb7241e9a6a3c7366917d6bbbd9a8a82b`.
The post-seed helper assembly is retained in the eight-record
`rea-mcr10-postseed-offset-evidence-20261114.json` bundle (SHA-256
`84fd58cea499dcc18b2ae6cbbc5d44c53db2a97a229f8b9c3f61f84df9a1886d`), with
`FUN_0040d440` assembly ID
`ev_a03e169d324ce67d763930047f1944f9584fe4aae8bdf81c73fdf4566def3daa`.

The independent review also checked the model recenter/extent arithmetic
against `FUN_004176d0`, `FUN_00417830`, `FUN_00417950`, `FUN_00408110`, and
`FUN_0040d440`. It supports the bounded mode-1 helper; payload-mode/object-mode
mapping and native on-ground/contact assignments remain assumptions without
direct original contact-state evidence.

Local verification of the current asset/helper matrix reports:

```text
finite_start_slots=280/280
road_face_start_slots=280/280
road_face_model_starts=29120/29120
max_start_surface_z_error=0
static_course_model_start_states=29120/29120
static_camera_origins=29120/29120
finite_model_camera_centers=104/104
```

The 29,120 combinations are 35 courses × 8 slots × 104 model/variant
resources. They establish DAT road-face containment, model correction, and
bounded camera-origin calculations. They do not validate original slot
selection, contact flags, screen framing, or per-course runtime camera state.

A bounded native C2 Xvfb capture uses slot 1 and the reconstructed camera path;
its ignored artifacts are
`analysis/raw/mcr10-start-grid/native-c2-camera-slot1.ppm` and the later
640×460 capture
`analysis/raw/mcr10-start-grid/native-c2-camera-slot1-640x460.ppm`. Both show
the car on the C2 asphalt grid. The 640×460 request was saved from a 917×1044
drawable; its viewport begins at `(0,584)`. See the QA matrix and camera note
for the bounded static-background pixel comparison. The initial capture
command used was:

```sh
timeout --signal=INT --kill-after=2s 8s xvfb-run -a build/dev/mcr_race_viewer \
  --dat extracted/asphalt-duell/datfile.dat \
  --exe original/asphalt-duell/AsphaltDuell.exe --course 11 --drive \
  --drive-diagnostics --drive-capture-at 1 \
  /tmp/mcr10-c2-camera-native-slot1.ppm
```

The original camera path is reconstructed numerically for the sampled C2 data:
constructor matrix, model camera-center scalar, course biases, anchor,
projection, viewport centering, and raster origin `(5454,3444)`. The
`OriginalVehicleState.forward` to original `+0x750` vector mapping is inferred
from C2; its matching raster output does not identify field semantics. Start
framing and course-wide following-camera parity remain unverified.

| Gate | Status | Evidence boundary |
| --- | --- | --- |
| Pre-change non-A1 face-centroid/A1 fallback | **FAIL (historical baseline; removed)** | The C2 tick-0 native baseline placed the face-0 centroid over green scenery. Current startup no longer uses that heuristic. |
| Current native C2 road placement | **PASS (native diagnostic only)** | The slot-1 camera-path screenshot places the car on the C2 asphalt. No synchronized original/native screenshot comparison exists. |
| Original start slot and pose semantics for C2 | **PASS (slot assignment); exact pose UNVERIFIED** | The seed call at VA `0x4224bd` captured resource 11 and descriptor 1 for the selector-3 route, with participant 0 mapped to eligible driver row 0. The probe stopped before the post-correction state and first update; tick-5/6 remains later numeric corroboration only. |
| Slot-selection rule across all 35 courses | **PASS (shared selector-3 branch); exact pose/camera parity UNVERIFIED** | Selector 3 dispatches to the initializer that passes slot 1 to the common course-array consumer. The C2 runtime trace confirmed this branch; native asset coverage checks all 35 resources × 104 models for transformed pose, road height, reset and camera projection. The direct UI-event edge, post-correction runtime pose, contact flags, and original camera remain unmeasured. |
| 35-course × 8-slot × 104-variant DAT geometry/helper matrix | **PASS (asset/helper coverage only)** | All 29,120 corrected states lie on road-profile faces at slot Z; maximum measured Z error is 0. Static camera origins are calculable for all combinations. |
| Model start correction and camera-center helper | **PASS (bounded static/runtime checks)** | Mode-1 arithmetic was independently reviewed; all 104 variants are finite. C2 `+0x80c` and camera-center scalars have one runtime cross-check each. |
| C2 numeric follow-camera projection and raster origin | **PASS (sampled values)** | Captured C2 data and the current candidate path yield `(5454,3444)`; active-start and tick-633 samples are not frame-locked to screenshots. |
| C2 static background pixel regions | **PASS (bounded asynchronous images)** | Original/native image regions `240x320+400+140` and `640x180+0+280` match exactly after viewport crops; the union is 148,800 pixels. Full-frame, car, HUD, and camera-follow parity are not established. |
| Camera image and following-motion parity | **UNVERIFIED** | Native C2 screenshot is diagnostic; no synchronized original/native frame or motion sequence exists. Other courses are unmeasured. |
| Initial ground/contact state | **UNVERIFIED** | Original copied Z is observed; native on-ground/grip assignments and immediate terrain snap lack direct original field evidence. |
| Other course starts/cameras | **PASS (slot rule); exact per-course runtime pose/camera UNVERIFIED** | Selector 3 uses the same course loader and literal slot 1 for each selected resource. The native asset suite covers the per-course DAT geometry; no original runtime pose/camera snapshots were collected for the other 34 resources. |

### Participant-map rebuild and selector display (read-only Ghidra follow-up, 2026-11-14)

The retained `+0x335c` pointer now has an identified display consumer. In
`FUN_00444750` (RVA `0x44750`), the seventh caller argument is stored in helper
field `+0x16ec` at VA `0x4447af`. `FUN_00444d30` (RVA `0x44d30`) reads that
array to display participant names: it skips `-1` entries, then indexes the
helper record array through `+0x16c8 + 0x58 + index*0x6c`. The analyzed body
contains reads through this pointer and no write-through. This resolves one
display use; it does not rule out writes through other callbacks or aliases.

Instruction order in `FUN_00419580` places virtual/event calls at VAs
`0x4197ab` and `0x4197d8`, plus `FUN_00447a30` calls at `0x4199b3` and
`0x419a28`, before the `FUN_0041ac40` setup call at `0x419a66`. The later
`FUN_00444750` call at `0x419e47` and modal event pump at `0x419e53` occur
after setup. The `FUN_00419580` decompiler dossier reported that it exceeded
its restart limit, so this ordering is based on instruction-list evidence.

`FUN_004231b0` (RVA `0x231b0`) rebuilds participant ordering in `+0x4148c`
using active count `+0x40ffc`, arrays `+0x41018/+0x41038`, and flags at
`+0x2af9c`. `FUN_0041b1c0` calls it with parameter 1 when `+0x41488` is zero,
copies the resulting `+0x4148c` map into `+0x335c`, and remaps `+0x337c` after
standard setup. A separate selector event path in `FUN_0041f960` calls it
with parameter 0 at VA `0x41fb3f` for event `0x430`. These routines establish
that the later coordinator remap is participant-configuration dependent.
They do not establish which value was copied into `FUN_00421f10`'s start
descriptor before the post-setup remap, or which row seeded C2 driver0.

The follow-up is static analysis of the pinned EXE
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`); no
Wine or runtime capture was used. Supporting Evidence IDs are
`ev_169cb8356d3d6fac48c1fc87efa920f1441a728d95b893ca8fd312007951b25c`
(`FUN_00419580` instruction list),
`ev_ada17d29c0fe16186b8328441c99e504216e726aea20292805b263a0855d8d2e`
(`FUN_00444750`),
`ev_7452d1f5781383551adee9611197ae156cf8f7497ed323f9e794796f4510d2f6`
(`FUN_00444d30`),
`ev_6159953ea6b7de42fb8e416c83968f467545eb8a19e18a891bb251fa27b71959`
(`FUN_0041b1c0`),
`ev_1ea725555b006fcd1dd8e20cf9a642898b04e0e90ad7c28d8e9cd7e2cd466dc7`
(`FUN_004231b0`), and
`ev_b37241d09f8436a9a4ecf4bc36cd829c067dcc4ac24a61b2aa60572d8f8a823f`
(`FUN_0041f960`). The 14-record evidence bundle is retained under ignored
`analysis/raw/mcr10-start-grid/rea-mcr10-static-ui-map-followup-20261114.json`
(SHA-256 `81f2a51fe0e22454c21df9cafa9c5b23eec77ff21b6d80d6811cfaab00cd0994`).
This 2026-11-14 static-only follow-up did not establish the slot-1 rule or
support a gameplay selection change. The authorized C2 runtime trace later
recorded selector 3 and descriptor 1; the current verdict is summarized in
the 2026-11-16 mission-gate section.

### Resolved pre-copy virtual-call targets (read-only Ghidra, 2026-11-14)

The initial 22-record trace left the vtable targets unresolved. A 395-record
static follow-up resolves the selector objects used before the slot descriptor
copy. At VA `0x419740`, `FUN_00419580` installs vtable `0x45cbf4`; at
`0x419977/0x4199ec`, it installs `0x45cb3c`. Both map slot `+0` to
`FUN_00447a30` -> `FUN_00427120` and slot `+0x24` to `FUN_00447500`. The event
pump invokes slots `+0x1c`, `+0x5c`, `+0x10`, and `+0x60`. For `0x45cbf4`,
the targets are `FUN_0041b490` (returns true), `0x4343a0` (dialog handler),
`FUN_00427d40`, and no-op `FUN_00429840`. For `0x45cb3c`, they are
`FUN_00447390`, `0x404d10` (UI control handler), `FUN_00427d40`, and
`FUN_00429840`.

The inspected handler bodies and instruction sequences operate on dialog/UI
helper state; no direct write to coordinator `+0x337c` or the copied slot
descriptor was identified. Ghidra does not define `0x404d10` as a procedure,
so its evidence is a bounded instruction inspection. A follow-up traced the
discovered `WM 0x465` dispatch path through the registered window procedure
at VA `0x426050` (RVA `0x26050`). The procedure compares `uMsg` to `0x465` at
`0x42649c`, requires coordinator `+0xc5cc == 0` (`0x4264a8–0x4264b5`), and
compares `lParam` with coordinator `+0xcb10` (`0x4264bb–0x4264c7`). A match
dispatches internal `WM_PAINT` (`0x0f`) to VA `0x427300` at `0x4264d3`; the
other branch calls VA `0x426a60` at `0x4264e6`. The direct stores found in
this window procedure target `+0xc3b0`, `+0xc5cc`, `+0x11a4`, and `+0xcb38`;
none directly targets `+0x337c` or `+0x335c`. The paint path passes the
selector pointer stored in coordinator `+0xcb10` to `FUN_00427300`; the
procedure's direct `+0x2c` and `+0x90` vtable targets are resolved below.
They show no direct map/descriptor store. Nested child vtable calls and alias
effects remain open. The only discovered `GetMessageA` and
`DispatchMessageA` callsites are inside `FUN_004267d0`; this does not prove
that no other indirect window path exists. In `FUN_0041ac40` (RVA `0x1ac40`), the slot array is
copied at VAs `0x41ad69–0x41ad7b` and `0x41ae21–0x41ae31`, then modes 1, 5,
and 6 directly call `FUN_00421f10` at `0x41af0a`, without an intervening
indirect call. The known `+0x335c` display path occurs after this setup call
and has no identified write-through. This 2026-11-14 static trace did not
resolve the player-row/slot discrepancy at that time. The authorized
2026-11-16 C2 seed-boundary trace later observed participant 0 → driver row 0
and descriptor 1 at the selector-3 call, resolving the requested route's slot
assignment. Immediate post-seed pose and first-update state remain uncaptured.

Evidence is pinned to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
22-record boundary bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-sidecar-callback-boundary-20261114.json`
(SHA-256 `2769bce14c433e0c1608786e091e8f52332f6af723ca55cefe7320d7537512d4`);
the 395-record follow-up is
`analysis/raw/mcr10-start-grid/rea-mcr10-early-event-vtable-trace-20261114.json`
(SHA-256 `649c8d956ed05835ffeba35bd2a60a79e55164abb6bec9fe683c6c8c806e8c56`).
Key follow-up Evidence IDs: `ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae`
(`FUN_00419580` assembly),
`ev_1751df3ff1e32b341e1373065e285aeee7799c2a747beb71b72370eb9d38d9bf`
and `ev_9d63e163bc92e158c4feb1167b920b63d352f14c6b4a56919d2fdda790516acd`
(vtable bytes),
`ev_f66097014d3409563cfae9d457ba8d494cd60faf60256ad61c767439122ae3a0`
(`FUN_00427120` assembly),
`ev_49b66a236375124054d31401e92be207148599a2553d4dbb2d956811877a125a`
and `ev_1de0b3a66a1bca55a1df862242ebeabf907cf50b26142b33d0740279e999824b`
(`FUN_0041b490` instructions),
`ev_f4edf404b588cda977a857220d9b50d1c8d628f148ca4b9fa7712af35b24d2cc`
(`0x4343a0` instruction),
`ev_a72b0a2ee3304b09ce7b3a1e2772613498cc4f21095f37f1436e123f99bd4b2c`
(`FUN_00434b20` helper pseudocode),
`ev_305c01c3f03ddfee6722b6a156311dbcfd0c247a509760a5c57109717ed00c4a`
(`FUN_00447390` pseudocode),
`ev_83102d6c12a71b98236aff45f688d89b68997537eca7d102570d0f02c5776b01`
(`0x404d10` first instruction), and
`ev_93757588d554a90710c3f5cbf82c3c0d1cdc32955d4b9da7378ae5af02297e68`
(`FUN_00426a60` message behavior). Evidence is static and bundle-backed.

The message-dispatch follow-up is retained in
`analysis/raw/mcr10-start-grid/rea-mcr10-wm465-handler-trace-20261114.json`
(62 records; SHA-256
`c9cb619fdcba71141b5cf257e0e604801bc4bab5d46a2d05d2febc75376f9786`). Its
registration and message-pump records include Evidence IDs
`ev_9cc85e024f8d748840020c8515ee811681ec40a972d480a58d5a0a79285dbcce`
(`FUN_00425a10` window-class/handler owner),
`ev_901e8a52da980ad67abe58e3cf73c4aa1d53cebc5cc6301badb7603c29555728`
(entry instruction at `0x426050`), and
`ev_cfb44db1003fdc127039df80aa73534541a2337b837aa58b4c582673edc4146e`
(`FUN_004267d0` message pump). The handler instruction addresses above were
checked against the same pinned PE with GNU `objdump`; reproduce with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x426050 --stop-address=0x426570 original/asphalt-duell/AsphaltDuell.exe
```

The required SHA-256 remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

### WM_PAINT vtable targets (Ghidra and pinned x86, 2026-11-14)

`FUN_00426930` (RVA `0x26930`) stores its selector-object argument in
coordinator `+0xcb10` at VA `0x42699e`. Its resolved direct callers are
`FUN_00427120` and `FUN_00427220`; both pass their current selector object.
The WndProc compares `lParam` with that field, leaves the object pointer in
`ECX`, then calls `FUN_00427300` for internal `WM_PAINT`. That handler's
`WM_PAINT` case calls the object's vtable slots `+0x2c` and `+0x90`.

The two vtables already identified in the pre-copy path map those slots as
follows:

| Vtable | `+0x2c` target | `+0x90` target |
| --- | --- | --- |
| `0x45cbf4` | VA `0x434ec0` | VA `0x429860` (`RET 8`) |
| `0x45cb3c` | VA `0x428190` | VA `0x405380` |

The pinned x86 bodies at `0x428190` and `0x434ec0` update selector/dialog
fields, including coordinator `+0xc3b0`, and dispatch methods on child UI
objects; neither body directly stores to `+0x337c` or `+0x335c`. Target
`0x429860` is a bare `RET 8`. Target `0x405380` writes its control object's
fields `+0x1778`, `+0x177c`, and `+0x177d`, then calls child vtable slot
`+0x3c`. In the pinned EXE, vtable `0x45cb3c` has target `0x405970` at slot
`+0x3c` (pointer bytes at VA `0x45cb78`; file offset `0x5cb78`). At
`0x40597d–0x405983`, the handler checks whether the child control ID is
`0x451`. That branch updates the handler object's `+0x177e`, `+0x1780`, and
`+0x1784` fields and draws the selected text. Other IDs fall through at
`0x405a7c–0x405a7f` to `0x447590`. Thus the CourseSelect controls `0x57a`,
`0x520`, and `0x521` reach the generic UI handler. Its instruction at
`0x44769a` calls a further virtual method through slot `+0xb4`; the exact table
word and target body are resolved below. This UI dispatch path must be kept
separate from the pre-copy modal message pumps in `FUN_00419580`. Ghidra
reports `not_in_procedure` for code addresses `0x405380` and `0x405970`, so
these statements are bounded x86 disassembly and vtable-byte observations,
not recovered functions or Ghidra pseudocode.

Reproduce the target mapping and the two handler ranges against the pinned EXE:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x442d80 --stop-address=0x442dd0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x443580 --stop-address=0x4435b0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x443c00 --stop-address=0x443c80 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cb78 -l 4 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405970 --stop-address=0x405a8b original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447590 --stop-address=0x44784f original/asphalt-duell/AsphaltDuell.exe
```

In the pre-copy selector object at vtable `0x45cb3c`, slot `+0x24` points to
`FUN_00447500` (VA `0x447500`). The selector setup path calls this slot with
resource ID `0x7a`; `FUN_00447500` passes that ID to `FUN_00427de0`, which
loads an `RT_DIALOG` resource and builds the dialog's control list. The pinned
PE resource tree identifies type 5 / ID 122 (`0x7a`), language 1031, with an
870-byte payload at file offset 469672 and SHA-256
`67b3d7b00f7f02ad7ec5895c548e9441256fc45939e8cb4c799e92044742355a`. The
standard dialog template caption is `CourseSelect` and declares 21 controls.
The IDs that `0x405380` visits are declared as standard static controls:

| Control ID | Class ordinal | Template caption |
| --- | ---: | --- |
| `0x451` | `0x82` (static) | empty |
| `0x520` | `0x82` (static) | `Static` |
| `0x521` | `0x82` (static) | `Static` |
| `0x57a` | `0x82` (static) | `Static` |

The pinned resource bytes also distinguish the displayed selector controls
from the navigation buttons: `0x451`, `0x520`, `0x521`, and `0x57a` are class
`0x82` controls with styles `0x50820201`, `0x40820000`, `0x40820000`, and
`0x40020000`; the `<<`, `<`, `>`, `>>`, and `XRANDX` controls are class
`0x80` buttons with IDs `0x456`, `0x457`, `0x459`, `0x455`, and `0x58d`.

The child-handler path is now resolved farther from pinned x86. The
`0x45cb3c` vtable has `0x404f70` at slot `+0x64` (pointer at VA `0x45cba0`);
that method dispatches the button IDs above and updates the selector object's
`+0x16d0` selection pair and UI state, including the displayed course label.
The child `+0x3c` target `0x405970` handles control `0x451`; other IDs fall
through to `0x447590`. Its conditional call at `0x44769a` uses vtable slot
`+0xb4` at VA `0x44769a`. In the `0x45cb3c` table, that word is at VA
`0x45cbf0` / file offset `0x5cbf0` and points to `0x447a40`, a UI child/bounds
helper. The adjacent `+0xb8` word at VA `0x45cbf4` / file offset `0x5cbf4`
points to `0x447a30`, which tail-jumps to `0x427120`, the modal message loop.
The `0x447a40` body is distinct: it enters through the renderer owner,
consults child geometry and calls UI helpers; it is not the `0x427120` message
loop. In the pinned x86 range `0x447a40–0x447e5f`, the direct instructions
use renderer owner `global+0xbfb8`, view state at `global+0xe80`, and child
geometry; calls go to `0x441470`, `0x43f9a0`, `0x451f30`, and `0x441680`.
The range contains no literal displacement reference to coordinator
`+0x337c` or `+0x335c`. This rules out a direct start-map access in the
inspected body. The direct call at `0x447a9c` targets `FUN_0043f9a0`
(RVA `0x3f9a0`). On the pinned executable, Ghidra reports the complete
943-byte body at `0x43f9a0–0x43fd4e` (procedure Evidence
`ev_10bbe9a7930baded2a2775207452ba6e28e68bd57f322673bfaf252499c50fa9`;
pseudocode Evidence
`ev_6f0b6e038978e9f39e4a0d9e86f37cecd88d3cd4792cdbfedb6b19786bb737c1`).
Its five modes read 16-bit color fields at `this+0x14`, `+0x20`, and `+0x2c`,
then blend pixels through destination-pointer and stride arguments. The pinned
x86 stores at `0x43fa35`, `0x43fae7`, `0x43fba3`, `0x43fc4f`, and `0x43fd19`
corroborate the per-pixel writes. `FUN_00441470` and `FUN_00441680` are the
existing DirectDraw lock/unlock wrappers, and `FUN_00451f30` is the
integer-conversion helper. This closes the direct-callee effects for the
`0x447a40` surface-composition callback: its calls operate on the locked
display buffer, not the start-map fields. Other message branches and unrelated
callback aliases remain unverified.

The selector setup arguments for this path are also bounded. At the
`FUN_00404c80` setup call in `FUN_00419580`, the retained selector pointers
resolve to coordinator `+0x33a0` and `+0x3054`; `FUN_00404c80` stores them at
selector `+0x16cc` and `+0x16d0`, respectively. The `0x404f70` navigation
handler writes the selection pair at `+0x3054/+0x3058` through the latter
pointer; no direct write to the start map or copied descriptor appears in the
inspected handler. The pinned dialog builder `FUN_00427de0` constructs child
controls from resource `0x7a` (`CourseSelect`); the inspected `+0x3c` dispatch
routes control `0x451` to `0x405970` and the recorded static controls
`0x520/0x521/0x57a` to `0x447590`, then to the surface helper `0x447a40`.
Evidence IDs are `FUN_00404c80`
`ev_b41ab1010377ed34ea1d3354aac3221ee15af4c582199cab0ef451e57b6cbb12` and
`FUN_00427de0`
`ev_1a020d1bdc29321e1d9f985ddf13f785fae56265b097009cf98984cd9d97e96a` in
`analysis/raw/mcr10-start-grid/rea-mcr10-window-paint-callbacks-20261114.json`
(SHA-256 `95ecf3d80659464934a63d3d27c1603433e24a6b0677061aa1a5552063c1f7e7`).
The message-pump pseudocode is in
`analysis/raw/mcr10-start-grid/rea-mcr10-wm465-handler-trace-20261114.json`
(SHA-256 `c9cb619fdcba71141b5cf257e0e604801bc4bab5d46a2d05d2febc75376f9786`,
Evidence `ev_cfb44db1003fdc127039df80aa73534541a2337b837aa58b4c582673edc4146e`).
These findings bound only the inspected resource controls and handler bodies;
other control IDs, message branches and writes through unrelated aliases remain
unverified.

Two remaining internal event-dispatch calls in `FUN_00427300` use vtable slot
`+0xb0` at VAs `0x427393` and `0x4278b3`. In the pinned tables,
`0x45cb3c+0xb0` points to `0x4479f0`, while `0x45cbf4+0xb0` points to
`0x403080`. The latter only returns `AL=1` (`RET 8`). `0x4479f0` calls
`0x443e10` and `0x444260` with `ECX` set to coordinator-global `+0x1274`, then
also returns `AL=1`; its body contains no direct access to `+0x337c` or
`+0x335c`. A full pinned-EXE displacement scan lists no references to those
map offsets in either target. This resolves the two `+0xb0` targets only;
other event callbacks and writes through aliases remain open.

The pinned message-path callback `0x4479f0` was followed one level farther.
Instructions `0x447a04` and `0x447a1b` call `FUN_00443e10` and
`FUN_00444260` with `ECX = coordinator + 0x1274`. Ghidra evidence for
`FUN_00443e10` (`ev_fbf29c123fa7bebde44d10e2bbc017437018d67d407da0025a5ee48493ef6d26`)
and its x86 instructions `0x443e20–0x443edc` show a count-limited queue
(`count < 100`) with `0x28`-byte records; its highest direct field offset is
`this+0xfdc`, below coordinator `+0x337c` when based at `+0x1274`.
`FUN_00444260` compacts/removes those records and calls `FUN_00443050`,
`FUN_00443c70`, `FUN_00444300`, `FUN_004444a0`, and `FUN_00443170` (Evidence
`ev_3bc27d5076128ccd7259abb30213cb2c07dd65d1a3343802db458791e95b1626`;
outgoing references `ev_1fde1114d8e24a34db6a4add4c8c45534557a58c9cb9fbbacc64531204da0919`).
The nested processors contain six computed vtable call sites in
`FUN_00443050` and seventeen in `FUN_00443170`, but a follow-up traced their
receiver provenance through the pinned audio-manager setup. `FUN_004257d0`
constructs the manager at coordinator `+0xad3c`; `FUN_00425a10` initializes it
through `FUN_00442b50` and passes it to `FUN_00443c00` for the event queue at
coordinator `+0x1274`. At VAs `0x443c0b` and `0x443c5c–0x443c62`,
`FUN_00443c00` stores the manager pointer at queue `+0xc` and the manager's
`+0xb5c` channel table at queue `+0x10`. `FUN_00444260` passes the queue's
manager pointer to `FUN_00443050` and `FUN_00443170`. The manager's buffer
creation path calls interface vtable slot `+0xc` at `0x442da3` in
`FUN_00442d00`; its channel setup calls slot `+0x14` at `0x443598` in
`FUN_004434f0` and stores the returned buffer pointer in an active channel
record. Given the `DirectSoundCreate` result and documented `IDirectSound`
interface, these ordinals match `CreateSoundBuffer` and `DuplicateSoundBuffer`.
The computed calls in the two channel processors therefore dispatch through
manager-owned `IDirectSoundBuffer*` records. This closes the audio queue branch
as a coordinator-child callback alias candidate; it does not close other event
or window-message branches, uninspected `+0x3c` child controls, or global
alias effects elsewhere. The DirectSound method-name mapping is an ABI
inference from the pinned x86 call sites, corroborated by Microsoft's
[`IDirectSound::CreateSoundBuffer`](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/mt708943%28v%3Dvs.85%29)
and
[`IDirectSound::DuplicateSoundBuffer`](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/mt708944%28v%3Dvs.85%29)
documentation; no audio output or runtime callback was captured. This
2026-11-14 static analysis did not capture the copied descriptor or establish
a player-row/start-slot rule. The later authorized 2026-11-16 C2 trace captured
participant 0 → driver row 0 and descriptor 1 at the selector-3 seed call,
resolving that route's assignment. Post-seed pose and first-update state
remain uncaptured.

These resolved selector methods directly update course-selection and UI
fields; their inspected bodies do not directly store to coordinator
`+0x337c` or the copied start descriptor. The actual pre-copy modal pumps are
the direct `0x447a30` calls at VAs `0x4199b3` and `0x419a28` in
`FUN_00419580`; they enter `0x427120`, whose message path reaches
`FUN_004267d0` and WndProc `0x426050`. The inspected WndProc direct stores
target UI fields rather than `+0x337c` or `+0x335c`. Remaining message
branches and indirect callback aliases are not fully ruled out. This
2026-11-14 pass did not capture the call-entry descriptor and did not use
Wine; the later authorized 2026-11-16 C2 trace captured descriptor 1 for the
requested selector-3 route. The exact UI event/result edge remains uncaptured.

### Remaining WndProc branch audit (read-only Ghidra and pinned x86, 2026-11-14)

A second static pass resolves the custom-message dispatcher at VA `0x427300`
and checks its targets against the two selector vtables used by the pre-copy
modal path. It corrects one branch label: the WndProc jump-table target at VA
`0x426216` is the `WM_DESTROY` case (`uMsg=2`); `WM_CREATE` (`uMsg=1`) falls
through to `DefWindowProcA` at `0x426570`. The destroy branch calls
`0x440e80`, `0x42a0b0`, and `0x442b10` with coordinator subobjects
`+0xbfb8`, `+0x22a8`, and `+0xad3c`. Their inspected direct bodies release or
clear renderer/resource/audio state; none directly writes or forwards
`+0x337c`, `+0x335c`, or the copied descriptor. Their indirect COM-release and
helper effects remain unresolved.

For the inspected `0x45cb3c` and `0x45cbf4` vtables, message `0x465` dispatches
paint or repaint handling, `0x467` scans registered selector pointers in
coordinator `+0xcb10..+0xcb34`, and `0x469` reaches UI-control update/redraw
handlers. The checked targets for keyboard, mouse and timer slots include
return stubs. No direct start-map or descriptor write was found in the WndProc;
its direct stores are to `+0xc3b0`, `+0xc5cc`, `+0x11a4`, and `+0xcb38`. This
closes only those direct branches and the identified selector-vtable targets.
It does not close indirect releases/helpers, other selector/control vtables,
or global alias effects; the copied descriptor and runtime C2 setup branch
remain uncaptured.

The additional selector callback bodies inspected directly with x86
disassembly are `0x405600–0x40567d`, `0x405710–0x405809`,
`0x405810–0x40587b`, `0x405880–0x405969`, `0x434540–0x43494c`,
`0x4349e0–0x434aaf`, and `0x434ab0–0x434b10`. They operate on UI selection,
device, audio, and control state. `0x405710` writes through selector pointer
`+0x16d0` to the known selection pair at coordinator `+0x3054/+0x3058`;
`0x434540` writes coordinator `+0xc3b0` at `0x4348be`. None of these direct
bodies references or passes the start map or copied descriptor. Calls to
`0x435e60`, `0x418ac0`, `0x433090`, child-control vtables, and COM release
methods remain transitive unknowns. This is a bounded direct-body audit, not
a complete alias proof; no new Ghidra record was produced for these ranges.

The message pump `FUN_004267d0` filters selected key and mouse messages, then
dispatches through `DispatchMessageA`; its observed direct state write is
coordinator `+0xcb39`. Evidence is pinned to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
WndProc entry/pump records are `ev_901e8a52da980ad67abe58e3cf73c4aa1d53cebc5cc6301badb7603c29555728` /
`ev_cfb44db1003fdc127039df80aa73534541a2337b837aa58b4c582673edc4146e`;
the dispatcher pseudocode is `ev_d8f7513517537380d1a9a2cc35aaeb0cf4a3b10f5b424ea031b53d4765bd22e5`,
and the vtable bytes are `ev_fce4df430dfb015903d8a5e9b7ccb5d2a9493257ec24bfeebfe23602168df1a7`.
They are retained in ignored bundles `rea-mcr10-wm465-handler-trace-20261114.json`
(SHA-256 `c9cb619fdcba71141b5cf257e0e604801bc4bab5d46a2d05d2febc75376f9786`)
and `rea-mcr10-window-paint-callbacks-20261114.json` (SHA-256
`95ecf3d80659464934a63d3d27c1603433e24a6b0677061aa1a5552063c1f7e7`).
The branch identities and direct calls can be checked against the same image
with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x426216 --stop-address=0x426270 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42649c --stop-address=0x426590 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x440e80 --stop-address=0x440ee6 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42a0b0 --stop-address=0x42a162 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x442b10 --stop-address=0x442b4a original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405600 --stop-address=0x40567d original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405710 --stop-address=0x405809 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405810 --stop-address=0x40587b original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405880 --stop-address=0x405969 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x434540 --stop-address=0x43494c original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x4349e0 --stop-address=0x434aaf original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x434ab0 --stop-address=0x434b10 original/asphalt-duell/AsphaltDuell.exe
```

A full executable-code-section explicit-displacement scan against this same EXE found
`+0x337c` references at `0x419328` (standard-map base), `0x41ad69` and
`0x41ae21` (descriptor copies), `0x41b44d` and `0x41b46f` (post-setup clear
and remap), and `0x41c18c` / `0x41c29a` (profile path). The `+0x335c`
references are at `0x419e13`, `0x41b385`, `0x41b3fc`, and `0x41b464`, all
in the later display/remap path. The only literal indexed map store in this
scan is the known post-setup remap instruction at `0x41b46f`; the standard
initializer and profile restore construct a base pointer before their loops.
This bounds direct x86 references only: writes through a pointer alias or a
computed address do not have to contain either literal displacement. Reproduce
the scan with:

```sh
objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe | rg '\+0x337c|\+0x335c|0x337c|0x335c'
```

### DirectSound event-flush trace (read-only Ghidra, 2026-11-14)

The executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
22-record Ghidra export is
`analysis/raw/mcr10-start-grid/rea-mcr10-audio-callback-closure-20261114.json`
(SHA-256
`f583a48d3901ae8abf005005c70cea270566796ffacc48e2af0df4d241322d3b`). Key
Evidence IDs: `FUN_00425a10` `ev_c38ee9982edcfe66bf92ce252510589e1d015686c7cf4006c867bb6a6db11397`,
`FUN_004257d0` `ev_41d2e42c9960cc6d59dafe58c35e3b0b3ad49ec3d7da4e064135165b5103031a`,
`FUN_00442b50` `ev_191fe1937dfc5c10fa7c95eba69cba0b8b32b2f86c70279a41d9b6409d1589a4`,
`FUN_00443c00` `ev_070b2aaac7cb78f0714d42c5e0d2f8d4322aa1c048d291e290474555134095a6`,
`FUN_00442d00` `ev_cd2812c50bd540bb71f93e7e074c62c70ed18b971e9f6fc46370960ea7c6ae92`,
`FUN_004434f0` `ev_a4a5a6c8c3f58030183e24fa3fc32dea295a4dcb6639323d639bfb5fe7417c28`,
`FUN_00444260` `ev_661dbcce4bdb092f7400f59a5198e7bb6f99ce59ec0e7e2d2f7ef4915731039d`,
`FUN_00443050` `ev_415198f63667e007fa0d184fe5fb54cede696dbf3387d34793e79afd82b59474`,
and `FUN_00443170` `ev_2785abf9d3ffb04b400d3ad635e67c8031768dd60f5d11ba3deda62c702570f7`.
The queue field stores and the two interface calls can be reproduced with the
bounded `objdump` commands below. This closes only the audio-queue receiver
question; it does not show which pre-copy C2 branch ran, recover the copied
map, resolve unrelated selector children, or prove the all-course player-slot
rule.

Reproduce the additional vtable and instruction checks against the pinned PE:

The complete 17-record Ghidra Evidence export for this bounded static follow-up
is kept under ignored `analysis/raw/`:
`analysis/raw/mcr10-start-grid/ghidra-static-callback-follow-up-20261114.json`
(SHA-256 `d2e101f56c59b9ec1de6a65eeae16e031e1655aa95027863c4ceaf5a4fb9291d`).

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cb78 -l 4 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cba0 -l 4 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cbf0 -l 8 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405970 --stop-address=0x405a8b original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x404f70 --stop-address=0x405379 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447590 --stop-address=0x44784f original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447a30 --stop-address=0x447a80 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x427120 --stop-address=0x427214 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x427380 --stop-address=0x4273a0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x4278a0 --stop-address=0x4278c0 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cbec -l 4 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cca4 -l 4 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cbcc -l 4 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x403080 --stop-address=0x403085 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x4479f0 --stop-address=0x447a25 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x443e10 --stop-address=0x443ef0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x444260 --stop-address=0x444300 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x43f9a0 --stop-address=0x43fd50 original/asphalt-duell/AsphaltDuell.exe
xxd -g4 -s 0x5cb78 -l 4 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x405380 --stop-address=0x4055de original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x447a40 --stop-address=0x447e60 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe | rg '0x337c|0x335c'
```

The updated 103-record follow-up is
`analysis/raw/mcr10-start-grid/rea-mcr10-window-paint-callbacks-20261114.json`
(SHA-256 `95ecf3d80659464934a63d3d27c1603433e24a6b0677061aa1a5552063c1f7e7`).
Key Evidence IDs are
`ev_dd93b38f596149dbd69d42234cf1eadcfa5f4db22cae03897acf2b760ebc1200`
(`FUN_00426930`),
`ev_a2744362ce8cbb4d5b73a919f23328ac1d4598690e88c59223c2812d0de4b5f6`
(its resolved callers),
`ev_d8f7513517537380d1a9a2cc35aaeb0cf4a3b10f5b424ea031b53d4765bd22e5`
(`FUN_00427300`), and
`ev_fce4df430dfb015903d8a5e9b7ccb5d2a9493257ec24bfeebfe23602168df1a7`
(complete vtable bytes covering both tables). The selector setup target
`FUN_00447500` and dialog loader `FUN_00427de0` are
`ev_f266f2198abfb7d258b1a641bc94bbfd2bdbf41454b8f445957abcae5fe47de5` and
`ev_1a020d1bdc29321e1d9f985ddf13f785fae56265b097009cf98984cd9d97e96a`;
the exact vtable slot bytes at `0x45cb60` are
`ev_d6e70025af33b4d85fe6e6da602ccfa9e248a2307494d367940c8f3280d17c97`.
The PE resource inventory and complete dialog bytes are
`ev_15939db2e34ae51c13f3c499311278d281a3d439d8a70d033d6f630af0224135` and
`ev_ce914501bf3cb39935b0024939c9d0e39d88cd3bebe8d3931e8df922ac11c41d`.
The `FUN_00404c80` helper body is
`ev_b41ab1010377ed34ea1d3354aac3221ee15af4c582199cab0ef451e57b6cbb12`.
References to vtable `0x45cb3c` at VAs `0x419977` and `0x4199ec` are
`ev_e28ad545103791f3f3bf0414fb1a423fae8d61eaf04a75d5abfbba81fd6c576d`;
the containing `FUN_00419580` assembly is
`ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae`.
Ghidra's `not_in_procedure` observations for `0x405380` and `0x405970` are
`ev_c2e7403162641c1e013f7238c03209c004779e289f80eba4f185fa3bb74a7650` and
`ev_db8df80a8737a56a467abab8a8f96dfc77741ef11b78526a7df699c27bc13cc0`.
Reproduce the pinned instruction and resource-byte inspection with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x428190 --stop-address=0x428253 original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x434ec0 --stop-address=0x434f51 original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x405380 --stop-address=0x4055de original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x429860 --stop-address=0x429863 original/asphalt-duell/AsphaltDuell.exe
objdump -s --start-address=0x45cb3c --stop-address=0x45cb64 original/asphalt-duell/AsphaltDuell.exe
xxd -g1 -s 469672 -l 870 original/asphalt-duell/AsphaltDuell.exe
```

The required executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. This
was static inspection only; no Wine or game run occurred.

### Direct selector-helper writes (pinned x86 disassembly, 2026-11-14)

The parent routine also has direct calls around the event pumps. In
`FUN_00419580` (`0x19580`), VA `0x4196ff` calls `FUN_0041bcc0` before the
first local UI object is created; VA `0x4198c7` calls `FUN_0041bfa0` after
the first `FUN_00427120` pump. These direct helpers were checked in the
canonical PE with GNU `objdump`, independently of the Ghidra pseudocode.

`FUN_0041bfa0` (RVA `0x1bfa0`, returns at VA `0x41c11a`) computes the
participant-record address as `this + 0x33a0 + 0x6c * participant_index`
(`0x41bfad–0x41bfbb`) and writes fields within that record. Its visible
stores do not target coordinator `+0x337c`. `FUN_0041bcc0` (RVA `0x1bcc0`,
returns at `0x41bf9a`) updates selection and participant state through its
direct instruction sequence; no direct store to `+0x337c` appears. These
observations do not establish what the called profile/selection helpers or
Windows message handlers do through aliases, so indirect effects remain open.
No runtime behavior is inferred from these static reads.

Reproduce against the canonical executable with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x41bcc0 --stop-address=0x41bfa0 original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x41bfa0 --stop-address=0x41c130 original/asphalt-duell/AsphaltDuell.exe
```

The required SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The call sites are also present in the pinned `FUN_00419580` assembly
Evidence `ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae`.

### Participant-configuration helper boundary (Ghidra and pinned x86, 2026-11-14)

The `FUN_0041bfa0` participant setup path calls `FUN_0041b4a0` (RVA
`0x1b4a0`). Its complete Ghidra body covers VAs `0x41b4a0–0x41bcb3` (2,068
bytes, 640 instructions). The helper reads and updates the current participant
record, fills participant configuration fields including `+0x33ac/+0x33ec`,
and writes a participant-indexed output count at coordinator `+0x3000`. This
`+0x3000` field is not the start-slot map at `+0x337c`.

The instruction record contains 15 direct calls at VAs `0x41b541`,
`0x41b58c`, `0x41b5a4`, `0x41b5ac`, `0x41b5cf`, `0x41b5fc`, `0x41b616`,
`0x41b797`, `0x41b867`, `0x41b887`, `0x41b949`, `0x41b978`, `0x41ba43`,
`0x41bb62`, and `0x41bc52`; no indirect call instruction occurs in the
observed body. The resolved direct callees are `0x41c120`, `0x44f060`,
`0x44f080`, `0x44f380`, `0x44f730`, `0x44f770`, and `0x44f970`. Ghidra
classifies `0x41c120` as a thunk to `0x44ec20`, whose body updates the global
RNG state. No direct store to coordinator `+0x337c` or `+0x335c` appears in
`FUN_0041b4a0`; this removes its own body from direct start-map-writer
candidates, but does not resolve the nested UI child callbacks or the C2
pre-copy descriptor.

The 103-record ignored REA bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-window-paint-callbacks-20261114.json`
(SHA-256 `95ecf3d80659464934a63d3d27c1603433e24a6b0677061aa1a5552063c1f7e7`).
The `FUN_0041b4a0` pseudocode, complete instruction list, direct-callee list,
and RNG-thunk metadata are Evidence IDs
`ev_6df4efb33ea0505583e95bda4054f4f7efb6ba7b0c9db0cb8118a8c4515c0e07`,
`ev_a13b539d3b168f8a2e916acd3d59c3a7b65ca7df71c6725fa03f01a418736531`,
`ev_017c555cac7f0d7d3fb82b122a1e4d41b86bbb91ea6ceb6a11f0856b0a202ad5`,
and `ev_3e43d545e6a117c642b43f3211aacb47e33955c56f01098c63eb07a5117b73b3`
(`0x41c120` thunk identity); its target pseudocode is
`ev_1ccdf4e60cc06155b4dc0c16be628593c74739f9e013f0348072f0bf39a49adb`.
The executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Reproduce the instruction-range inspection with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d --start-address=0x41b4a0 --stop-address=0x41bcb4 original/asphalt-duell/AsphaltDuell.exe
```

All of this is static binary evidence. It does not establish which start slot
the original race assigns to the input-eligible driver.

### Saved-pose slot audit (offline, 2026-11-14)

The new read-only audit script compares retained original driver poses with
each course's DAT starts after applying the traced model-origin correction
`position.xy -= +0x80c * (cos(yaw), sin(yaw))`. It launched neither game nor
Wine. The best numerical candidate is slot 1 in all three captured course
groups:

| Capture | Sample | Correction source | Best corrected slot | Boundary |
| --- | --- | --- | --- | --- |
| A1 / resource 0, model rows 0–2 | Tick 0; zero velocity and controls at each sampled tick | All 13 pinned variants per row have one shared geometry prefix and shared `+0x80c`: `0.08921387046575546`, `0.12241797149181366`, `0.14995020627975464`; original variants are not recorded | Slot 1 for all 39 resource/model-row combinations; calculated residual 0; slot 0 residual `0.1987999976` world units | Two original trace files omit the course field; the companion runtime report identifies the A1 captures. Driver0 mapping and copied descriptor are absent. A small Z fall occurs later before the first input in these traces, so this reports the tick-0 state only. |
| A5 / resource 4 | Tick 1; zero velocity and controls | Model-row-2 correction `+0x80c=0.149950206`; invariant across all 13 pinned variants, though original variant is not recorded | Slot 1; residual `2.80e-10` world units | All eight captured DAT starts match resource 4 exactly, but selected resource ID and participant map are absent. The `player` pointer is the recorded driver0 address. Corrected slots 0 and 2 are each `0.210800052` away in Y. |
| C2 / resource 11, model row 2 | Tick 5; sole participant maps to driver0 with flags 1; zero velocity and controls | Original `+0x80c=0.14995020627975464` sampled directly | Slot 1; computed position residual 0 and circular yaw residual `8.78e-8` rad | Start array matches resource 11 exactly. Tick 633 has the same pose and zero input; these telemetry captures omit the pre-clear descriptor and immediate post-seed pose. The separate authorized seed-boundary trace later captured descriptor 1. Corrected slot 0 is `0.230000496` away in Y. |

Reproduce with:

```sh
python3 analysis/scripts/audit_mcr10_saved_start_slot_matches.py \
  --output-json analysis/raw/mcr10-start-grid/saved-start-slot-match-audit-20261114.json
```

The ignored output is
`analysis/raw/mcr10-start-grid/saved-start-slot-match-audit-20261114.json`
(SHA-256 `0503a88276230f5f4fc59afc9ac1be014dc5a28a8ba663330b3b244369993131`).
This is a three-course numeric candidate pattern, not proof of original slot
selection for these modes or for the remaining 32 tracks.

### Post-seed position-write boundary (read-only Ghidra, 2026-11-14)

The complete `FUN_0041fce0` body (RVA `0x1fce0`, VA range
`0x41fce0–0x4201a8`) reads `param_2[i]` at VAs `0x41fd81–0x41fd92`, passes
that slot's XYZ to `FUN_0040c100` at `0x41fd92`, loads yaw from the selected
course yaw table at `0x41fd9b–0x41fda6`, and calls `FUN_0040d440` at
`0x420065`. For C2 yaw `-pi`, the recorded model correction explains the
`+0.149950206` X shift from slot 0; it leaves Y at `-8.024375916`, while the
sampled driver0 Y is `-8.254376425`, the slot-1 Y. Thus the correction inside
`FUN_0040d440` cannot turn the standard row-0/slot-0 seed into the captured
slot-1 lane position.

After the correction, the conditional call to `FUN_00403530` at VA `0x420088`
initializes a separate sidecar/context object; its body contains no writes to
driver position fields `+0x6f8/+0x700/+0x708`. When selector state
`+0x16d8 != 1`, `FUN_0041fce0` also calls `FUN_00421920` at `0x4200c4`.
That helper's tested calls to `FUN_0040d7c0` and `FUN_00410150` read driver
positions and check candidate-point proximity; they do not write those
position fields. No direct post-seed driver-position write was identified in
this inspected `FUN_0041fce0` setup path.

The first simulation update is a separate path. `FUN_004201b0` calls
`FUN_00408470` at VA `0x42027d`, pairwise collision `FUN_0040d9b0` at
`0x4202bd`, then course collision `FUN_004117c0` at `0x4204e1`. Its vehicle
dynamics routine `FUN_00408590` has branch-dependent X/Y stores: one path
writes driver `+0x6f8/+0x700` at `0x409091/0x40909c`; other paths write X at
`0x409130` or `0x4093cc` and Y at `0x4093e6`. The collision routine can also
alter both drivers' X/Y when their polygons overlap. These are possible early
position writers, not proof that one caused C2's approximately `-0.23` Y
difference. The captured C2 pose is at
tick 5, after update processing; zero velocity and input at that sample do not
reveal the pre-update values. The inspected course-contact helpers do not
directly store driver position fields, and no evidence links them to this
specific displacement.

A full-image direct-call scan of the pinned executable found one direct call
to `FUN_00408590`: VA `0x40852d` in `FUN_00408470`; that caller is itself
reached from `FUN_004201b0` at `0x42027d`. The only direct call to
`FUN_0040d9b0` is VA `0x4202bd` in `FUN_004201b0`. This places both candidate
writers on the per-update path for these direct references and rules out a
direct race-setup call to either function. It does not rule out indirect calls
or other position stores, and it cannot determine whether an update changed
C2's seeded row-0 pose before the retained tick-5 sample.

Reproduce the direct-call inventory against the same pinned image with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe | rg 'call.*0x408470|call.*0x408590|call.*0x40d9b0'
```

The executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
relevant direct-call instructions are at VAs `0x40852d` (`e8 5e 00 00 00`),
`0x42027d` (`e8 ee 81 fe ff`), and `0x4202bd` (`e8 ee d6 fe ff`).

The static/runtime conflict therefore remains **UNVERIFIED**: the known
fresh mode-1/5/6 map is `[0..7]`, while A1/A5/C2 saved poses fit slot 1. The
specific hypothesis that the standard seed and `FUN_0040d440` alone produce
the C2 slot-1 Y coordinate is **FAIL**. Resolution requires the actual
`+0x3034` mode, state-2 `+0x33a4` record when applicable, the copied
`param+0xdc` sidecar at `FUN_00421f10` entry, and driver0's immediate
post-`FUN_0041fce0` pose before the first `FUN_004201b0` update. A before/after
sample across that first update, including driver velocity and collision
context, would establish whether its position writers account for any later
offset. None is in the retained runtime captures; no Wine run was made.

Evidence uses the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_00421f10` and `FUN_0041fce0` pseudocode records are
`ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0` and
`ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b` in
the existing ignored 15-record
`rea-mcr10-selector-caller-evidence-20261114.json` bundle (SHA-256
`12c6ef50eba97af15b6285fa67a472d1ad2c675633496dd1df2db52e60d2d916`). The
new 5-record Ghidra bundle includes the complete `FUN_0041fce0` dossier
`ev_8032c0f0898c2ba6ad2531b7dbc7d8d0cc304f41bdab7f699a889b8bec4cc0e3`,
`FUN_00421920` `ev_4b1f6b9a96fe7c2bd57e78c9fd0b0b4f2ae4348e9618952f3511f6877695f27d`,
`FUN_0040d7c0` `ev_fd8793f86f938a8d88ce32a6ba0f727d04f88503e12b09885c07eac24e1db986`,
`FUN_00410150` `ev_296b5236ea2a3f85e2d10b1f7be39a24846cc7aa68e527c7973b1b961b39dc4e`,
and `FUN_00403530` `ev_d09a62a778adcbe9da4df9fb110ee68ec86dd7010734df8e691f9ff4fbdce584`.
It is retained under ignored
`analysis/raw/mcr10-start-grid/rea-mcr10-postseed-start-flow-20261114.json`
(SHA-256 `409d9353c4bb5063296bbf293f8670f89cba9c49d0ed5ac5a365bc9434a6b198`).
The separate 7-record first-update bundle is
`analysis/raw/mcr10-start-grid/mcr10-early-position-update-rea-20261114.json`
(SHA-256 `26a551425cf1583f49f790b542eff6017d2a45932d6fdc5b79bfd52171769625`)
and is ignored under `analysis/raw/`. Its Evidence IDs include
`ev_c8b5336f9a8101376e98e0304c34527cdf58e9cc0c1e38c6d956e7199ba56abc`
(`FUN_004201b0` assembly),
`ev_6a7da638834297c66e5de16ec151bb993dd3fd0ef06c332460046bd0abe28aa1`
(`FUN_00408590` assembly),
`ev_3a0ad43f01777af2b0c5c21fb6ae69201d3557f0744e002b4c2ea0683a8ea651`
(`FUN_00408590` pseudocode), and
`ev_9ae3d5f5cdf6b736a96107abe6d8b6b2731b40d43c627f9da8e78bf8ea585a22`
(`FUN_0040d9b0` pseudocode). The bundle is pinned to the same EXE SHA-256
above. Static analysis found potential update writers only; it did not show
that they caused the retained C2 displacement.

### Reset-to-first-update bounds (static x86, 2026-11-14)

On the inspected mode-1/5/6 standard setup path, `FUN_00421f10` calls the per-driver
reset `FUN_00407ce0` at VA `0x4220bb`, then reaches `FUN_0041fce0` at
`0x422244`. The reset does **not** leave planar velocity at zero: `+0x738`
is initialized to the 64-bit double `1.0` (`EAX=0x3ff00000` at `0x407de1`,
low dword zero at `0x407e3c`, high dword at `0x407e42`), while `+0x740` is
zero (`0x407e54/0x407e5a`). It resets `+0x870/+0x874` at
`0x407fc8/0x407fc2`, `+0xa54` at `0x40804a`, and sets `+0x970=-1` at
`0x407fb0` (`EAX` was set to `0xffffffff` at `0x407f7f`). The selected-start
consumer calls `FUN_0040c100` at `0x41fd92`; that helper copies XYZ into
`+0x6f8/+0x700/+0x708` and does not write the planar velocity fields.

If the reset counters reach the first update unchanged, `FUN_00408590` sees
`+0x874 <= 0` and clears `+0x870` (`0x408629–0x408688`); it skips the
`+0xa54` displacement when that counter is nonpositive (`0x40868e–0x4086ed`).
The separate routine that loads `+0x870=4.0` and arms `+0x874` requires
`+0x970==1` at `0x40b364–0x40b3b2`, so reset value `-1` does not arm that
particular impulse path unless later code changes the field. These counter
values do not by themselves explain C2's offset.

The reset temporarily leaves a nonzero planar velocity source `(+1.0, 0.0)`,
and writes `+0x7a5=2` (`0x407cfa`). If those values survive setup and any
activation branch, ordinary dynamics can move the car on the first update;
`FUN_00408590` has position integration stores at `0x409091/0x40909c`,
`0x409130`, and `0x4093cc/0x4093e6`. A zero input sample at tick 5/6 does not
show the values consumed on earlier updates. The row-0 activation path below
clears that reset velocity before its first `FUN_00408590` call on the
inspected standard path. Setup-helper alias effects, the exact `+0xb64`
activation branch, and the copied slot descriptor remain unresolved, so the
C2 observation cannot distinguish a pre-seed slot-map change from other
first-update changes. No new Wine/runtime sampling was used for this analysis.

Reproduce the reset, seed, and first-update instruction windows against the
pinned image with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe | rg '407cfa|407de1|407e3c|407e42|407e54|407e5a|407f7f|407fb0|407fc2|407fc8|40804a|408629|40868e|409091|40909c|409130|4093cc|4093e6|40b364|40b37f|40b3b2|41fd92|4220bb|422244'
```

The image hash is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The reset and setup Evidence IDs are `ev_d36ee04d04107e207b7a2838c649bce2f96db684fafa54f6a45364e1c633a66a`
(`FUN_00407ce0`) and `ev_0ec476b56224f5d8c6d19da2b0bcddda0ca3bcac4f997c59673eea8f837b07a3`
(`FUN_00421f10`) in ignored bundle
`analysis/raw/mcr10-start-grid/rea-mcr10-skid-phase-init-20261114.json`
(SHA-256 `261ea9eb0b2bc1b4d8535fa3d39bbce8cd48c0168743f9e48cabff7a16139d2d`).
`FUN_0041fce0` is in the retained post-seed bundle; the first-update assembly
and pseudocode IDs are listed above. This is static evidence, not a runtime
reconstruction of the first update.

### Driver-row-0 activation before its first physics call (static x86/Ghidra, 2026-11-14)

The reset's `+0x738 = 1.0` value does not reach driver row 0's first
`FUN_00408590` invocation on the inspected standard path. In `FUN_00421f10`,
the per-driver loop sets `EBP = 0` at VA `0x42209e`, pushes that row index at
`0x4220b8`, and calls `FUN_00407ce0`. The reset copies the low byte of that
argument to driver `+0x795` at `0x407edb`; row 0 therefore begins with
`+0x795 = 0`. The same reset writes `+0x90c = 0`, `+0xaf8 = 0`, and
`+0xb0a = 0` at `0x407d01`, `0x407fa0`, and `0x4080d8`. The later setup
helper `FUN_0040d440` also writes zero to `+0xb0a` at `0x40d7a9`.

`FUN_004201b0` calls `FUN_00408470` once per driver at `0x42027d`. For row 0,
the gate sees `+0x795 = 0` and `+0x90c = 0`; with `+0xb0a = 0`, it calls
`FUN_0040ab00` at `0x4084d2`. That helper sets `+0x795 = 1`, clears planar
velocity `+0x738/+0x740` and related transient counters, then returns to
`FUN_00408470`. The gate rereads the now-nonzero `+0x795` and calls
`FUN_00408590` at `0x40852d` during that same update. Thus the reset's
`+1.0` planar-velocity value is cleared before row 0's first dynamics call.

The activation helper can also rewrite XYZ, but its inspected branch is
conditional. Reset leaves `+0xaf8 = 0`; under that branch, `FUN_0040ab00`
writes driver `+0x6f8/+0x700/+0x708` only if `+0xb64 < 0`. The pre-update
value of driver `+0xb64` remains unknown. Within `FUN_004201b0`, the calls to
`FUN_0040d380` at `0x420537` and `FUN_0040c9f0` at `0x420685` also occur after
the per-driver `FUN_00408470` pass, so their direct writes to activation/timer
state and `+0xaf8` cannot change this gate's inputs on the same update. The
observed direct per-frame writer `FUN_0040a0a0` is called at `0x42032f`, also
after the gate; its `+0xb64` store cannot establish the value consumed earlier
by the activation helper. Setup-helper alias effects before the first update
are still not excluded. This narrows possible first-update effects but
does not establish the exact post-correction or first-update pose. The separate
authorized C2 seed-boundary trace resolves descriptor 1 for selector 3, and
the common course loader supports applying that slot rule across all courses.

Evidence is pinned to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The ignored 35-record Ghidra bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-first-update-activation-20261114.json`
(SHA-256 `24fc882b0ed25df09121d9e8e4b616d5a94d9f0408577428ed3a99047160845e`).
Relevant Evidence IDs are `ev_bfdc610725b0461e1367c0f2d9adf906fe9d6221462003823d6d015aff2f9aeb`
(`FUN_00421f10` assembly),
`ev_2059a30f1500e655aacacac2d335e2379838a3635cf83adf8f0787d7197c7bea`
(`FUN_00407ce0` assembly),
`ev_c3fbab010f6cc8c10f30acca6ca223b4d186ebd197305c0a437c97f4b6d905ca`
(`FUN_00408470` assembly),
`ev_622d775fdffe7659c999e596bb3978024030677a59ae52d98f1b4265474b0dcf`
(`FUN_0040ab00` pseudocode),
`ev_4a6d7922740d3d88d657b9be986acc61a039315a72bcfc5cd1de52bafbcc08db`
(`FUN_0040d440` assembly), and the retained
`ev_c8b5336f9a8101376e98e0304c34527cdf58e9cc0c1e38c6d956e7199ba56abc`
(`FUN_004201b0` assembly),
`ev_e829da29ba14a770d367a1ae6921602bc8e7018d73930f0efe88a6c56e4caeef`
(`FUN_0040d380` assembly), and
`ev_3b0a1ffd337b3d17b6e166a5ae5869dcfd312ba3bef2919f44f1117f0f28a6c5`
(`FUN_0040c9f0` assembly). Static analysis only; no Wine run was made.

### Setup-helper direct-body boundary (static x86, 2026-11-14)

The reset-to-seed path in `FUN_00421f10` calls `FUN_0041dd00` at
`0x4220d6`, `FUN_00410860` at `0x422122`, `FUN_0040f060` at `0x422157`,
then per-row helpers `FUN_0040cea0` at `0x4221ba` and `FUN_0040cf30` at
`0x4221e6`, before the seed call at `0x422244`. An aligned disassembly of
their pinned-image bodies found:

- `FUN_00410860` (`0x410860–0x411388`) and `FUN_0040f060`
  (`0x40f060–0x40f629`) contain no call instruction and no explicit
  displacement reference to driver position, velocity, control, or slot-map
  fields. Both receive the driver array among their arguments, so computed
  pointer writes are not excluded by this check.
- `FUN_0040cea0` (`0x40cea0–0x40cf29`) stores to its context fields
  `+0x910/+0x914/+0x91c/+0x920/+0x924` and has one conversion-helper call at
  `0x40cf1c`; its computed `[ecx+eax*8]` store is also an alias boundary.
  `FUN_0040cf30` (`0x40cf30–0x40cf5d`) stores to
  `+0x958/+0x95c/+0x960/+0x964/+0x96c` and has no call instruction.
- `FUN_0041dd00` (`0x41dd00–0x41e69c`) receives the coordinator and contains
  no explicit displacement reference to the tracked driver or slot fields.
  It does make UI/resource calls and has an indirect call through
  `[edx+0x20]` at `0x41e0c3`; the installed-vtable target is resolved below.
  Transitive/global callback alias effects remain unresolved.

The inspected direct bodies provide no direct evidence that these helpers
change the driver's position, velocity, controls, or copied start slot. They
do not prove the reset values survive all setup helpers unchanged, and they do
not resolve the slot-map discrepancy. Reproduce the bounded body scans with:

```sh
objdump -d -Mintel --start-address=0x41dd00 --stop-address=0x41e69d original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x410860 --stop-address=0x411389 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x40f060 --stop-address=0x40f62a original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x40cea0 --stop-address=0x40cf2a original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x40cf30 --stop-address=0x40cf5e original/asphalt-duell/AsphaltDuell.exe
```

All ranges are from EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
This closes only the listed direct-body checks; it is not a transitive
alias proof or a runtime reconstruction.

### Indirect setup callback target (static x86 + retained Ghidra, 2026-11-14)

The call through `[edx+0x20]` in `FUN_0041dd00` at VA `0x41e0c3` is no longer
an unknown target for the initialized coordinator object. The preceding
coordinator-construction body sets `ECX = coordinator+0x29278` at
`0x41db2a` and calls `FUN_0042ca20` at `0x41db35`; that constructor writes
vtable `0x45d140` to the subobject at `0x42cbc4`. At the later call site,
`ECX` is again `&coordinator+0x29278` (`0x41e0b0`) and `EDX` is its vtable
(`0x41e0aa`). The pinned table words at `0x45d160` and `0x45d164` resolve
slot `+0x20` to `FUN_0042cce0` (RVA `0x2cce0`) and slot `+0x24` to
`FUN_00427de0` (RVA `0x27de0`), respectively.

`FUN_0042cce0` tests a global mode-bit field; on its fall-through path it
checks the subobject's `+0x168c`, may invoke slot `+0x24` with resource ID
`0xcb`, initializes receiver-relative layout fields, then calls
`FUN_004297d0(this, 0x99, param_1)` and returns an adjusted pointer. The
resolved `FUN_00427de0` body passes the low 16 bits of its argument to
`FindResourceA` with resource type 5 (`RT_DIALOG`), loads and locks the
resource, stores the resource pointer in `this+0x168c`, and builds child
control records under `this+0x38`. This identifies the vcall's direct path
as dialog/resource setup. Its explicit receiver stores are outside the
tracked per-driver fields and copied slot map; `param_1`, loaded from
coordinator `+0x16c8`, is passed into the resource helper, so writes through
that pointer or other transitive/global effects are not ruled out. Its static
provenance is now partly resolved: `FUN_0041ed10` loads buffer base `B` from
coordinator `+0x16c0` at `0x41ef5e`, passes `B` to `FUN_004234f0` at
`0x41ef7d`, then stores the return value at coordinator `+0x16c8` at
`0x41ef86`. In `FUN_004234f0`, `B` is stored at view `+0x408`; the routine
derives view buffers at `B+0x20000` and `B+0x28000`, computes `B+0x2e000`,
rounds that address up to a four-byte boundary, and returns it at `0x423580`.
`FUN_004297d0` passes that returned pointer to `FUN_0042c870` when the `0x99`
resource lookup succeeds; `FUN_0042c870` calls the pinned `ReadFile` import
at IAT VA `0x45c080` with it as the destination buffer. The producer and
allocation extent of coordinator `+0x16c0` are unresolved. Therefore the
destination's bounds and any overlap with driver rows or the slot map remain
unknown: this is a statically identified conditional write path, but neither
an alias nor disjointness is established, and execution in C2 is unverified.
This closes the callback-target and pointer-derivation questions only; it does
not prove the driver's reset values survive setup. The C2 runtime selector
path was subsequently captured at selector 3 with descriptor 1, resolving the
requested route's slot assignment; the exact UI event/result edge remains
uncaptured.

The pinned x86 checks are reproducible with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41e0a4 --stop-address=0x41e0c6 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41db2a --stop-address=0x41db3a original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42cbc2 --stop-address=0x42cbcc original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41ef58 --stop-address=0x41ef8c original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42350f --stop-address=0x423541 original/asphalt-duell/AsphaltDuell.exe
objdump -s --start-address=0x45d140 --stop-address=0x45d168 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42cce0 --stop-address=0x42cd75 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x427de0 --stop-address=0x42812a original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x4297d0 --stop-address=0x429830 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x42c870 --stop-address=0x42c985 original/asphalt-duell/AsphaltDuell.exe
objdump -p original/asphalt-duell/AsphaltDuell.exe | rg '0005c080'
```

The Ghidra pseudocode Evidence for `FUN_0042cce0` (`ev_7022b8d5eb7671e19e8e230dbc66ae35d8fa81645f9677b00d043a21c79406c9`) and
`FUN_004297d0` (`ev_073f1a89590c2702ff9ccdca811b4cf56069b595995b221f82bbe81ca93d8f4a`) is in ignored bundle
`analysis/raw/mcr10-start-grid/rea-mcr10-selector-caller-evidence-20261114.json`
(SHA-256 `12c6ef50eba97af15b6285fa67a472d1ad2c675633496dd1df2db52e60d2d916`).
The `FUN_00427de0` pseudocode Evidence is
`ev_1a020d1bdc29321e1d9f985ddf13f785fae56265b097009cf98984cd9d97e96a` in
`analysis/raw/mcr10-start-grid/rea-mcr10-window-paint-callbacks-20261114.json`
(SHA-256 `95ecf3d80659464934a63d3d27c1603433e24a6b0677061aa1a5552063c1f7e7`).
All are shipped-artifact observations for EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
No new runtime or Wine observation was made.

### Copy-to-consumer preservation boundary (read-only Ghidra, 2026-11-14)

On the canonical EXE, the second `FUN_0041ac40` slot-map copy at VA
`0x41ae21–0x41ae31` copies eight dwords from coordinator `+0x337c` to the
stack descriptor region. After its `add esp,8` at `0x41ae2e`, the same array
is addressed at current `ESP+0x794`. The later argument setup at `0x41aefa`
passes the descriptor base; `FUN_00421f10` reads its sidecar at byte offset
`+0x370` (`0x421f8e`), which resolves to that same stack array. It copies the
eight dwords into its local map at `0x422016–0x422028` before passing them to
`FUN_0041fce0`.

The direct calls between that copy and `FUN_00421f10` do not rewrite the
sidecar. `FUN_0041ab80`, called at `0x41ae62` and `0x41ae83` with `ECX=ESP+0x20`,
writes only through `ECX+0x3c`; these local initialization writes are
disjoint from the sidecar at `ESP+0x794`. The intervening `FUN_0044ed60`
lookup reads from the static tables at `0x46cbb8` or `0x46cf78` and returns a
value; its body has no stores. The next consumer is the direct call to
`FUN_00421f10` at `0x41af0a`. Thus the value present in the copied sidecar
reaches the per-driver slot map unchanged along this analyzed mode-1/5/6 call
path.

Combined with the fresh mode-1/5/6 initialization `[0..7]` at
`0x419326–0x419337`, this establishes a conditional result: if that standard
map reaches the copy unchanged and the relevant vehicle is driver row 0,
`FUN_0041fce0` seeds it from slot 0. This narrows the static question; it does
not establish C2's runtime selector/profile branch, pre-copy mutation state,
which driver row is the human vehicle at seed time, or the immediate post-seed
pose. The retained C2 sample remains post-update and numerically fits slot 1.
No native slot change or original-parity claim is supported by this static
boundary alone.

Reproduce the instruction window against the pinned image with:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41ae21 --stop-address=0x41af10 original/asphalt-duell/AsphaltDuell.exe
```

The 28-record Ghidra Evidence bundle is retained under ignored
`analysis/raw/mcr10-start-grid/rea-mcr10-copy-boundary-20261114.json` (SHA-256
`a7c03ab5e49bf34734164d9cc2ede8d66d3afe9e2ee3d0752a23a0e21aa38d23`). It
contains `FUN_0041ac40` instructions
`ev_e2baafdaf49921e526e61f0c044fafdca413e8e503c708ccb4a9890f8af5c781`,
`FUN_00421f10` instructions
`ev_efe056a9a4dcf417eb4cc15008768afeaa21426bd885264d06edd1ee53d42e98` and
pseudocode `ev_7e07bd33cddd71dafa4eca4b318220676bc0dbb7a85157f0568250bf9d88d6ee`,
`FUN_0041ab80` instructions `ev_1a8bfecf9a73a37f248750bce4b1aa9341347a7eb052d1465960b56d6d307d21`,
and the read-only `FUN_0044ed60` table lookup
`ev_2d98063d0bb062f69f4ea55b8ef7c56774d58c206fbb77f2c67a4b7c61d58eda`.
The bundle is pinned to EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

### Pre-copy direct-write boundary (static x86, 2026-11-14)

The caller `FUN_0041ac40` preserves the incoming coordinator in `EBP` at VA
`0x41ac61`. Before the slot copies, it calls `FUN_0041eca0` at `0x41aca0`
with `ECX=ESP+0x7c0` (`0x41ac99`), a stack-local context address. That helper
copies `ECX` to `ESI` and writes its own fields at `ESI+0x44b8`, `+0x44bc`,
`+0x16c0`, and `+0x16cc`; it calls `FUN_0043ab10` with `ECX=ESI+0x4107c`
(`0x41ecd3`) and `FUN_00447ed0` with `ECX=ESI+0x2341c` (`0x41ecf0`). The
explicit helper pointers are into this stack-local context, not coordinator
`EBP+0x337c`. The other pre-copy call `FUN_0044fc10` at `0x41ac8b` is a leaf
that returns constant `0x00d00000` (`0x44fc10–0x44fc15`) and does not use its
pointer arguments. In `FUN_0041ac40`, the direct references to coordinator
`+0x337c` are the two source addresses for the eight-dword descriptor copies
at `0x41ad69` and `0x41ae21`; neither is a store back to the coordinator map.

This excludes a direct `+0x337c` rewrite in the analyzed `FUN_0041ac40` and
`FUN_0041eca0` instructions before the copy. It does not exclude a global or
computed alias effect inside their callees, selector callbacks before entry,
or the state-2 profile producer; those paths are not proven absent by this
instruction window. The mode-1/5/6 `[0..7]` result therefore remains conditional
on the map reaching `FUN_0041ac40` without an earlier alias mutation. C2's
runtime selector and pre-copy values remain missing.

Reproduce the caller/helper window against the pinned image with:

```sh
objdump -d -Mintel --start-address=0x41ac40 --stop-address=0x41aca5 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41eca0 --stop-address=0x41ed01 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44fc10 --stop-address=0x44fc16 original/asphalt-duell/AsphaltDuell.exe
```

All observations are from EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

### Delayed C2 seed-boundary trace attempt (2026-11-16)

The read-only ISO mount was verified as `iso9660,ro`; the isolated Xvfb smoke
passed and the pinned executable opened `Y:\AsphaltDuell.exe` and
`Y:\datfile.dat`. The requested route targeted C2/resource 11 and model row 2,
with course navigation clicks scheduled at seconds 126–130 and the race-start
click at second 138. The helper was delayed until second 108 so Wine could
finish startup, but its `winedbg --command "info proc"` calls timed out for 12
seconds even though the Wine log contained the game process creation record
with Windows PID `00ec`. The probe stopped before the course-navigation clicks;
it captured no mode selector, descriptor, seeded pose, first update, or race
camera. Run logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261116T000651Z-50198/`; the
capture driver's failure record is under
`analysis/raw/mcr10-start-grid/c2-seed-trace-20261116-final/`.

The helper now parses the PID from Wine's exact
`NtCreateUserProcess ... AsphaltDuell.exe ... pid ... tid` log line before
falling back to `winedbg info proc`. Offline tests cover the observed log
format. This fix is not runtime-validated, and no further original run has been
authorized. The Time Trial selector-to-dispatch mapping and the copied
driver-to-slot descriptor therefore remain the exact missing measurements.
