---
title: "REA and Ghidra Investigation Workflow"
summary: "Repeatable process: host prerequisites, artifact admission, static analysis, isolated dynamic observation, evidence-to-implementation rules and low-level reconstruction rules."
category: workflow
status: current
tags:
  - workflow
  - ghidra
  - rea
  - runtime
---

# REA + Ghidra investigation workflow

## 0. Host prerequisites

On your Arch Linux machine: Node/npm, a supported JDK, Ghidra, and `procps-ng`
(`ps`). Install these yourself from trusted distribution/upstream sources.
REA's documented agent setup is:

```sh
npx rea-agents setup
```

Run it from a trusted directory **outside** the game data/repository, review
the proposed client changes, then restart the agent. To inspect readiness and
proposed changes without modifying agent configuration, follow the versioned
REA documentation and, when available, run:

```sh
rea doctor --provider ghidra --json
rea doctor --client codex --json
rea setup --client codex --dry-run --json
```

Command syntax can change as REA evolves; use upstream help/docs for your
installed version. Ghidra itself is a separate installation, not bundled by REA.

Sources: https://github.com/morluto/rea and
https://github.com/morluto/rea/blob/main/docs/installation.md .

## 1. Artifact admission

Inventory the canonical `original/asphalt-duell/` build and record the SHA-256
and exact path of **AsphaltDuell.exe**, separately from `StartUp.exe` and
installers. Never assume the launcher *is* the game. Bind every RVA and
Ghidra/REA snapshot to its executable hash. Other editions are out of scope;
if a different hash is later investigated, verify its offsets and layout anew.

## 2. Static analysis

Begin with PE architecture, imports, sections, strings, compiler/library
fingerprints, and embedded resource tables. Use Ghidra/REA to follow:

1. Entry point -> initialization -> main loop -> shutdown.
2. Calls to DirectDraw/Direct3D and window/message input processing.
3. File I/O / archive readers -> level selection -> map loading.
4. Car initialization -> fixed update -> controls -> collision -> rendering.

Snapshot names should include an executable hash or version identifier, and
remain local under `analysis/snapshots/` if they can contain copyrighted data.

## 3. Dynamic reference observation (isolated environment)

Run a game copy **only** with authorization in an isolated Windows VM or Wine
prefix. Capture reproducible experiments: fresh profile, fixed resolution,
specific car and track, keystrokes with frame/time positions, 30–60 seconds of
video or screenshots, save/config changes, and failures. These private assets
belong under `analysis/raw/`, not Git.

Before cleanup, [check the log inventory](QA-HARNESS.md#keep-the-capture-and-its-runner-logs).
Preserve each QA capture with its matching `runtime-traces/mcr03/followup/`
directory, including independent repeats. The tests read both directories.

The MCR-03 runner defaults to an isolated Xvfb display. Mount the pinned ISO
read-only, then run the smoke test or a bounded game observation:

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/path/to/ISO mount'
MCR03_TIMEOUT_SECONDS=40 MCR03_CAPTURE_DELAY_SECONDS=25 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh '/path/to/ISO mount'
```

For a headless time-series observation, pass `--capture-at SECONDS` more than
once. The runner saves `picker-<SECONDS>s.ppm` for each requested time in the
same ignored run directory; set `MCR03_CAPTURE_DELAY_SECONDS` to the first
capture time to also choose the conventional `screen.png` frame. Each time
must be before the bounded timeout. Scheduled captures are available only in
headless mode and still require the isolation smoke test to pass.

For a bounded syscall trace of file reads, set `MCR03_TRACE_FILE_IO=1`. The
runner then adds `read`, `pread64`, and seek calls to its existing open trace;
the default remains open-only. It filters to the read-only `Y:/datfile.dat`
path. Read calls omit their buffer contents with `strace -s 0`, while `-yy`
keeps file paths visible. The resulting
`file-access.log` stays in the ignored per-run directory and should not be
published. Once a run is complete, it can be archived as
`file-access.log.gz`; the trace summary and validation scripts transparently
read either form and hash the uncompressed bytes.

```sh
MCR03_TIMEOUT_SECONDS=58 MCR03_CAPTURE_DELAY_SECONDS=52 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --click-after 15 82 110 --click-after 17 82 110 \
    --click-after 23 82 398 --click-after 25 82 398 \
    --click-after 32 530 410 --click-after 34 530 410 \
    --click-after 37 443 449 --click-after 39 443 449 \
    --click-after 47 530 373 \
    --capture-at 53 --capture-at 54 --capture-at 55 --capture-at 56 \
    '/path/to/read-only/ISO mount'
```

That sequence produced the latest five-frame `Kleinwagen` series in this
environment. Startup timing varies, so verify the visible picker label before
using a capture as vehicle evidence.

For a keyboard control documented by the reference or confirmed in the
in-game mapping, `--key-hold-after SECONDS KEY MILLISECONDS` holds and releases
one X11 key on the same private display. The hold is capped at 10 seconds,
requires a captured headless run, and cannot extend past the runner timeout.
For race controls, use
`--key-hold-after-race-start AFTER_SECONDS MAX_WAIT_SECONDS KEY MILLISECONDS`.
At the scheduled time it captures a pre-countdown HUD-clock baseline, then
waits for green start lamps and two dark captures. Before sending the key, the
HUD clock must differ from that baseline and change again during active play.
Clock samples are about 1.1 seconds apart. The maximum wait covers the complete
gate; the clock check is limited to eight seconds within that budget. If the
lights or active clock do not meet the gate, the helper exits without sending
the key. For example,
`--key-hold-after-race-start 106 16 Up 3000` waits for a confirmed active race
and then holds Up for three seconds. Schedule a later capture to observe the
result, and use the isolated headless runner. The mandatory Xvfb smoke
exercises key-down and key-up for a bounded hold before any game launch.

For the Wine Win32 scan-code path, use
`--win32-key-hold-after-race-start AFTER_SECONDS MAX_WAIT_SECONDS Up MILLISECONDS`.
Its bounded helper calls `SendInput` with the Up scan code (`0x48`) and the
extended-key flag. It uses the same green-lamp, dark-frame, and baseline-plus-
advancing-clock gate; the isolated MCR-06 run verified forward movement after
that gate. The current helper supports Up only and caps holds at 10 seconds.

To compare same-second captures from a gated-input run and its no-input
control, use `analysis/scripts/compare_mcr06_race_motion.py`. It supports
picker rows 0 through 7, validates the canonical EXE/DAT checks and matching
course/model selection, then reports exact pixel counts for the viewport, a
car-neighborhood ROI, and the HUD clock. A direct runner control without a
memory-probe report can be recorded in a `no-input-control-metadata.json`
manifest beside its hash checks and scheduled images; record the selection,
course actions, exact command, environment, and capture seconds. The
comparison checks that the manifest names a no-input run and matches the
canonical hashes. The screenshots are scheduled samples, not frame-locked
simulation captures. The 2026-11-03 Micro sample found no car-neighborhood
change at second 118 because the start gate delayed Up until about second 117;
at second 130, after the full hold, the input image showed LAP 1 while the
same-runner-second no-input control remained at LAP 0. Inspect HUD time and
course/model identity with the pixel counts; same runner time does not mean the
same simulation tick.

For a direct `FUN_0044c0c0` call-entry sample, run
`probe_mcr06_race_visibility.py` with `--trace-map-call-entry`. The probe
starts its one-shot breakpoint after a green-light, lamp-clearance, and
advancing-clock gate; it sends no driving input. It records the map pointer,
eight stack arguments, and caller-local rectangle, then captures the private
Xvfb root while execution is stopped there. The breakpoint itself must fire
before the selected Wine PID is
considered the game process; Wine may list it only as an unnamed Explorer
child. The result is runtime evidence for that selected vehicle/course, not a
viewer-visibility or image-parity result.

For deterministic 120 Hz Original-vs-Native differential comparison, frame-locked
pre-HUD captures, and interactive chunked agent play inside the same isolated
Xvfb/bubblewrap sandbox, see [QA-HARNESS.md](QA-HARNESS.md) and
`analysis/scripts/mcr_qa_harness.py`.

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/ISO mount' --course desert --select-row 2 \
  --trace-map-call-entry
```

To compare helper outputs at runner second 124 without movement input, add
`--map-call-entry-after-runner-second 124`. The probe waits for an active HUD
clock before attaching and sends no driving key:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --trace-map-call-entry \
  --map-call-entry-after-runner-second 124
```

To collect the helper arguments while the selected car moves, add
`--advance-race-start --drive-forward --drive-input-method win32-scancode`
and `--trace-map-call-entry-during-drive`. The first gate waits for the lamps
to clear and the active HUD clock to advance before sending Up. The later
debugger gate independently checks that the race clock is still advancing
before attaching. Use `map-call-entry-frame.ppm` with the top-level
`map_helper_call_entry.observed_call` rectangle for a same-paused-frame pixel
comparison. Scheduled memory captures are later samples; the call-local
rectangle and projected X/Y must not be assigned to those samples.

To sample later in the same drive timeline, add
`--map-call-entry-drive-after-second 124`; this is a runner second before the
selected-row schedule shift. The default is 120. The runner still enforces the
capture and timeout bounds. Recompute the same-frame color-mask overlap, or
compare two paused frames, with:

```sh
python3 analysis/scripts/compare_mcr06_map_call_rectangle.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/<run-id> \
  --reference-run analysis/raw/runtime-traces/mcr03/followup/<earlier-run-id>
```

The comparison crops the configured 640×480 game viewport from the private
Xvfb root capture, verifies each paused-frame hash, and uses a documented
bright-yellow threshold in a fixed game-space ROI. Its half-open rectangle
calculation is for repeatable analysis only; the game's endpoint convention
and a full vehicle silhouette remain unverified.

To replay matched input/no-input `FUN_0044c0c0` return rows against the pinned
DAT 2 cells, pass the two ignored run directories to:

```sh
python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --moving-run analysis/raw/runtime-traces/mcr03/followup/<moving-run-id> \
  --no-input-run analysis/raw/runtime-traces/mcr03/followup/<control-run-id> \
  --output analysis/raw/runtime-traces/mcr03/followup/<moving-run-id>/map-call-dat2-output-comparison.json
```

The comparator verifies the pinned hashes and exact runtime DAT 2 grid match,
then treats only the pointer-contiguous prefix as current-call output. This
prevents old row-pointer slots from being mistaken for rows returned by the
current helper call.

To bind the projected writer to DirectDraw Lock and compare its later display
boundary, keep the `--advance-race-start --drive-forward --drive-input-method
win32-scancode --trace-map-call-entry-during-drive` gate enabled. It waits for
the green lamps to clear and the active HUD clock to advance before sending
Up, then independently checks the advancing clock before attaching WineDbg.
The one-shot breakpoint at caller VA `0x421880` captures the `FUN_00423c50`
Lock output pointer/pitch alongside the `FUN_0044c0c0` owner. The probe saves
the bounded renderer target before the helper and after `FUN_00413a10`, then
continues to the main-view `FUN_00441650` Flip return at VA `0x421913` and
captures the private Xvfb root there.

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/path/to/read-only ISO mount' --course second-next --select-row 0 \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 116
python3 analysis/scripts/compare_mcr06_call_consumer_surface.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/<run-id>
```

The comparison reports pointer/pitch equality, changed target words, and
viewport pixels changed between helper entry and Flip return. It also arms
one-shot breakpoints at the pinned `BltFast` call VA `0x441b8b` and `Blt` call
VA `0x441e39` after helper entry. In the latest run neither call occurred
before Flip return; treat this as an interval-bounded result, not evidence that
the binary never uses those methods. The locked target and Flip COM objects can
be distinct; do not infer that target-buffer changes appeared on screen. Their
Wine's `+ddraw` trace identifies the locked target as the backbuffer attached
to the main Flip surface. The root capture remains byte-identical across the
bounded helper-to-Flip interval, so pixel causality and parity remain open.

The smoke test checks the private Xauthority cookie, X11 connection, display
geometry, and Wine's `DISPLAY` before game execution. When Tk and libXtst are
available it also sends keyboard and mouse events to its own virtual test
window, including a Return event sent by the trailer-input helper. Screenshots
and traces are saved only in the ignored run directory.
The display check always captures `smoke.png` from the private Xvfb display,
including before a game launch; this smoke capture is independent of
`MCR03_CAPTURE_SCREEN` and never captures the host desktop. Optional gameplay
capture writes `screen.png` from that same virtual display only when
`MCR03_CAPTURE_SCREEN=1`; it is disabled by default. Both images stay under the
ignored per-run directory. Standard observations are limited to 120 seconds.
The focused MCR-06 map-call capture can use an extended 185-second bound so
its post-start gate and debugger detach finish before cleanup.
The runner creates Xvfb and its cookie inside bubblewrap, masks host graphical
sockets, and never falls back to a host display. See the
[headless runtime evidence](../analysis/evidence/MCR-03-HEADLESS-WINE.md) for
the measured startup and limitations.

The startup trailer precedes the game's main menu. Skipping the trailer takes
the game to that menu; the initial menu state may show the driver setup panel
and a prompt to create a driver. To capture that transition after sending a
Return to the game window under `(320, 240)`, opt in explicitly:

```sh
MCR03_TIMEOUT_SECONDS=30 MCR03_CAPTURE_DELAY_SECONDS=20 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 15 '/path/to/ISO mount'
```

Input is sent only to the private headless Xvfb window. Later controlled
captures reached the driver list, single-player setup, and car picker. The
car picker showed `Micro`, then changed to `Kleinwagen` after one right-arrow
click at `(530, 373)`. The MCR-04 static UI/dataflow analysis maps these
captured descriptions to model rows 0 and 1 and default DAT IDs 266 and 279.
The variant `-1` is inferred from new-driver initialization; no live selection
memory or committed purchase was read. See the [runtime evidence](../analysis/evidence/MCR-03-HEADLESS-WINE.md)
and [MCR-04 correlation](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md#visible-vehicle-choice-to-model-row).

For user-authorized manual debugging on the host display, select it explicitly:

```sh
bash analysis/scripts/run-mcr03-wine.sh --display-mode host '/path/to/ISO mount'
```

The runner does not capture host screenshots. Host mode exposes the selected
graphical session and should be used only on explicit request.

## 4. Evidence -> implementation -> tests

For each recovered behavior, add one file based on
`analysis/evidence/TEMPLATE.md` describing confirmed observations, hypothesis,
instruction/RVA/strings references and comparison vectors. Write the C++ code
in an isolated subsystem, then compare to captured outputs. If original vs
reconstruction results diverge, log the delta; do not hide it.

After each change, update the function's row in [FUNCTION_MAP.md](FUNCTION_MAP.md)
(link the evidence note, do not copy it), state the comparison level reached
using [COMPARISON.md](COMPARISON.md), record any intentional difference in
[DEVIATIONS.md](DEVIATIONS.md), and refresh [HANDOFF.md](HANDOFF.md) if the
current state or next step changed.

## Low-level reconstruction rules

These apply to every reconstructed routine. `AGENTS.md` holds the short
normative form; this section holds the procedure.

1. **Instruction semantics come from the instructions.** Decompiler output is
   a hypothesis. Before encoding a comparison, shift, widening or arithmetic
   step, read the x86 and confirm:
   - signed versus unsigned conditions (`jl`/`jg`/`jle`/`jge` versus
     `jb`/`ja`/`jbe`/`jae`) and the width of the operands compared;
   - sign versus zero extension (`movsx`/`cbw`/`cwde` versus `movzx`) and
     whether a byte or word is read as signed;
   - arithmetic (`sar`) versus logical (`shr`) shifts, and shift counts;
   - overflow and wraparound at the register width actually used (`imul`
     forms, `mul`/`div`/`idiv` remainders, truncation toward zero);
   - fixed-point scaling and rounding: where the bias is added, which
     operand is shifted, and x87 control-word rounding (for example the
     truncate-toward-zero helper behind `FUN_00451f30`).
   Cite the instruction addresses in the evidence note and put a regression
   vector in the test that exercises the sign/overflow edge.
2. **Recover the whole routine.** Walk the function to its returns, including
   later instructions that update other fields, flags or counters after the
   first recognizable output. If only part is reconstructed, mark the row
   `PARTIALLY_IMPLEMENTED` and list the omitted portion under *Known
   limitations*. Do not stop at the first consumer you recognize.
3. **Verify the calling context.** A correct helper fed wrong state is still
   wrong. For each reconstructed helper inspect, in the original:
   - how its state is initialized and which fields are its inputs;
   - call ordering relative to sibling routines;
   - where results are published and which downstream routines consume them;
   - the frame/tick relationship (what runs once per frame versus per event);
   - dependencies on other subsystems.
   Isolated unit tests do not establish integration; say which was tested.
4. **Keep the evidence discipline.** Label statements *observed*, *inferred*
   or *unverified*, bind them to the executable SHA-256 and RVA, and record
   negative results and unresolved questions rather than deleting them.

## 5. Executable inventory maintenance

The MCR-11 inventory is the shared index for original-routine work. Consult it
before opening Ghidra or REA:

| Artifact | Use |
| --- | --- |
| [EXECUTABLE-INVENTORY.md](EXECUTABLE-INVENTORY.md) | Recognition totals, taxonomy, call graph and discovery gaps |
| [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) | Understanding/implementation/fidelity dimensions, evidence bands, divergences and priorities |
| [RACE-PATH-MAP.md](RACE-PATH-MAP.md) | Curated end-to-end race path and native entry points |
| [FUNCTION_MAP.md](FUNCTION_MAP.md) | Curated per-routine status, native counterpart, fidelity and limitations |
| `analysis/inventory/callgraph.json` | Direct callers/callees and call sites |
| `analysis/inventory/COVERAGE-SUMMARY.md` | Generated counts; never edited by hand |

The data is a snapshot of the pinned executable and the stated Ghidra analysis.
It is not a substitute for reading the instructions and does not prove complete
function discovery.

### Maintenance levels

| Level | Trigger | Required work |
| --- | --- | --- |
| Ordinary native implementation change | Code or tests change without new original evidence | Build and run the relevant tests. No inventory regeneration, Ghidra export, Wine session or differential gameplay run. |
| New or revised reverse-engineering evidence | New/updated evidence note, implementation status, fidelity judgment, known divergence or adjudication | Update the curated FUNCTION_MAP row and, when applicable, `analysis/inventory/manual_review.json`; run `python3 analysis/scripts/mcr_preservation_audit.py`; run `--check`. |
| Inventory/analysis change | Ghidra function discovery, function boundaries, analysis configuration or a new executable snapshot | Run `bash analysis/scripts/export_mcr_inventory.sh` (or `--reanalyze`), then regenerate the audit and run `--check` and the tests. |

Do not run the full export for ordinary source changes. Do not require a Wine
session or original captures to update a classification or metric; those
investigations are scheduled separately in the preservation audit.

### Change procedure

1. Record observations in an evidence note and update the curated
   `docs/FUNCTION_MAP.md` row. Do not copy the evidence into the row.
2. Put independent judgments in `analysis/inventory/manual_review.json`:
   classification, implementation/understanding/fidelity overrides, known
   divergences, evidence-only addresses, race-path stages and status
   adjudications. Every status adjudication needs a `resolution`, rationale and
   evidence list.
3. Regenerate: `python3 analysis/scripts/mcr_preservation_audit.py`.
4. Verify: `python3 analysis/scripts/mcr_preservation_audit.py --check`. It
   recomputes the audit from the inventory, FUNCTION_MAP and manual review and
   compares all six committed generated artifacts byte-for-byte. It never
   writes; a stale or missing file fails with the first difference and the
   regeneration command.
5. Run `python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v`
   and the repository test presets required by `AGENTS.md`.

### Status conflicts

When two curated rows give the same address different implementation statuses,
the generator does not choose the most optimistic value. The address needs a
`status_adjudications` entry in `manual_review.json`:

- `different_scopes` — one routine, two documented scopes;
- `superseded` — newer evidence reinterprets the older row;
- `outdated_entry` — an old row was overtaken by later reconstruction work;
- `unresolved_conflict` — evidence is insufficient; use the weakest observed
  status and keep the conflict visible.

Validation rejects a missing adjudication, an adjudication stronger than every
curated row, and an unresolved conflict that does not use the weakest status.
The original rows remain in FUNCTION_MAP with cross-reference notes; the
generated reconciliation and coverage summary expose both statuses and the
resolution.

### Fidelity claims

- `verified_any` is the union of direct bounded/runtime, indirect-only and
  strong-equivalence bands. Quote the band, not just the union, when the
  distinction matters.
- Known divergences are outside every verification band.
- Compilation, passing unit tests, static reachability and indirect
  observations are not fidelity evidence by themselves.
- Never hand-edit generated JSON or `COVERAGE-SUMMARY.md`. Change the curated
  input and regenerate.

Detailed schema and provenance: `analysis/inventory/README.md`.

## 6. Suggested first questions to ask an REA-enabled agent

> Analyze the exact SHA-256-pinned Asphalt Duell PE in my local game directory.
> First report platform/architecture, import APIs and entry points, with RVA
> evidence. Identify `AsphaltDuell.exe` separately from `StartUp.exe`.
> Do not generate a full replacement game yet. Next trace the resource loading
> path and propose a small function with independently testable behavior.

REA returns pseudocode/assembly, **not** a reliable complete original C++
source tree. An agent must reconstruct, validate and integrate components.

