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

The MCR-03 runner defaults to an isolated Xvfb display. Mount the pinned ISO
read-only, then run the smoke test or a bounded game observation:

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only '/path/to/ISO mount'
MCR03_TIMEOUT_SECONDS=40 MCR03_CAPTURE_DELAY_SECONDS=25 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh '/path/to/ISO mount'
```

For a headless time-series observation, pass `--capture-at SECONDS` more than
once. The runner saves `picker-<SECONDS>s.png` for each requested time in the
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
published.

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
For example, `--key-hold-after 114 Up 3000` sends a three-second Up hold at
runner second 114; use it only when the game's active mapping supports that
key. The mandatory Xvfb smoke exercises key-down and key-up for a bounded hold
before any game launch.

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
ignored per-run directory. Runtime is limited to 120 seconds.
The runner creates Xvfb and its cookie inside bubblewrap, masks host graphical
sockets, and never falls back to a host display. See the
[headless runtime evidence](../analysis/evidence/mcr-03-headless-wine.md) for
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
memory or committed purchase was read. See the [runtime evidence](../analysis/evidence/mcr-03-headless-wine.md)
and [MCR-04 correlation](../analysis/evidence/mcr-04-semantic-resource-reconstruction.md#visible-vehicle-choice-to-model-row).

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

## 5. Suggested first questions to ask an REA-enabled agent

> Analyze the exact SHA-256-pinned Asphalt Duell PE in my local game directory.
> First report platform/architecture, import APIs and entry points, with RVA
> evidence. Identify `AsphaltDuell.exe` separately from `StartUp.exe`.
> Do not generate a full replacement game yet. Next trace the resource loading
> path and propose a small function with independently testable behavior.

REA returns pseudocode/assembly, **not** a reliable complete original C++
source tree. An agent must reconstruct, validate and integrate components.

