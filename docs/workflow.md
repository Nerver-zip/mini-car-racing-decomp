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

