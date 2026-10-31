# Roadmap — from unknown Windows binary to a moddable Linux game

These are **gated milestones**, not promises of automatic decompilation.
Advance only with artifacts that a second developer can reproduce. Estimates
below are ranges for one committed developer/agent workflow, not commitments.

## M0 — Preserve and identify (1–3 sessions)

- [ ] Obtain one authorized installed copy of eGames Mini Car Racing and,
      if available, Asphalt Duell. Keep installers and the installed game apart.
- [ ] Inventory files, SHA-256, PE type and size with `tools/inventory.py`.
- [ ] Examine PE imports and dependencies via Ghidra / `llvm-readobj` /
      `objdump -p`; resolve the DirectDraw vs Direct3D question.
- [ ] Identify executable versions, packed/unpacked state, external DLLs,
      archives, configuration and saves. Record what is *not* known.
- [ ] Establish a reproducible Windows or Wine reference run in an isolated
      environment; record menus, settings, video, inputs and runtime traces.

**Exit:** `analysis/evidence/` contains binary identities, verified API claims,
one baseline recording, and a prioritized subsystem/function map.

## M1 — Content archaeology (several sessions to weeks)

- [ ] Identify file formats and archives via magic bytes, references and usage.
- [ ] Trace readers/decompressors and coordinate transforms using REA/Ghidra.
- [ ] Write format specifications in `formats/`, with field offsets and samples.
- [ ] Write parsers/readers with size checks, fuzz-friendly interfaces and
      tests; compare extracted counts/hashes against original resources.
- [ ] Decide whether original files can be loaded directly on Linux or require
      a **local-only** conversion step.

**Exit:** at least one track, one car and needed textures/audio can be parsed
and inspected without rendering. No proprietary bytes are included in Git.

## M2 — Native vertical slice (weeks)

- [ ] Add SDL3 platform services for window, input, timing and audio.
- [ ] Choose rendering based on original evidence, not marketing labels:
      SDL renderer, OpenGL, or a Vulkan backend if justified.
- [ ] Port camera/projection, scene and basic asset display.
- [ ] Reconstruct car controls, collision, steering and track boundaries.
- [ ] Build deterministic, fixed-timestep replays for matching reference runs.

**Exit:** native Linux build runs a single authentic track/car, accepts input,
finishes a lap, and produces comparable reference traces.

## M3 — Gameplay parity (weeks to months)

- [ ] Race state, lap/checkpoint logic, opponents/AI, physics tuning.
- [ ] Combat/weapons, pickups, damage, menu flow, saves and progression.
- [ ] Audio, split-screen and optional network features only when scoped.
- [ ] Compare position, timing, race results and other measured outputs with
      reference captures; track differences explicitly.

**Exit:** a playable, repeatable Linux port with documented deviations.

## M4 — Mods and content tools (weeks, after stable loaders)

- [ ] Versioned human-readable manifests for maps, cars and mod dependencies.
- [ ] Virtual filesystem precedence: base game, selected mods, user overrides;
      validate paths and avoid arbitrary script execution by default.
- [ ] Track and vehicle import/export, preview, validation and error messages.
- [ ] Package a **redistributable** free test track/car to exercise the mod API.
- [ ] Data migration and mod compatibility tests across releases.

**Exit:** user-created maps and cars load without rebuilding the engine.

## M5 — Release and preservation (ongoing)

- [ ] Reproducible Linux build and packaging (initially Arch, then other distros).
- [ ] Clear instructions for supplying one's own original assets locally.
- [ ] Licenses and provenance review before publishing code or artifacts.
- [ ] Automated regression suite and sample mod documentation.

## Critical risks / mitigation

| Risk | Mitigation |
| --- | --- |
| Unknown archive or model format | Work from a small verified sample and bounded parser |
| Decompiler inference is wrong | Instruction/RVA evidence + observable cross-check |
| Old frame-based/fixed-point mechanics | Preserve precision, tick order, RNG, and golden tests |
| Renderer mismatch | Decide after original API import/runtime inspection |
| Launcher/installer no longer runs | Use owned installed files and compare alternate edition |
| Intellectual-property concerns | Separate local assets from redistributable code/tools |

**Prioritize M0 → M1 → one thin M2 slice.** Do not simultaneously rewrite all
physics, menus, content formats, and networking without a baseline.

