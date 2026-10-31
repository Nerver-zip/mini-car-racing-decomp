# Roadmap — from unknown Windows binary to a moddable Linux game

These are **gated milestones**, not promises of automatic decompilation.
Advance only with artifacts that a second developer can reproduce. Estimates
below are ranges for one committed developer/agent workflow, not commitments.

**Canonical target:** Asphalt Duell, using the SHA-256-pinned reference build.
Compatibility with the eGames Mini Car Racing edition is not a milestone gate.
See [ADR-0001](decisions/0001-asphalt-duell-reference.md).

## M0 — Preserve and identify (static baseline)

- [x] Identify the Asphalt Duell ISO, game executable, launcher and archive;
      keep all original/extracted bytes under ignored paths.
- [x] Inventory the local edition, PE type, hashes, file sizes, launcher path
      and disc-level DirectX/Manual payloads.
- [x] Demonstrate REA/Ghidra static analysis and trace startup into the
      archive, DirectDraw and DirectSound setup paths.
- [x] Confirm and document the 425-entry `datfile.dat` index; add a bounded
      C++ decoder and synthetic tests.

**Exit:** the Asphalt Duell static baseline, subsystem map, and bounded archive
index parser are ready for review. Runtime observation is deferred to a later
fidelity milestone and requires separate authorization; cross-edition
comparison is not required.

## M1 — Content archaeology (several sessions to weeks)

- [x] Catalog all 425 archive entries and add a bounded structural decoder for
      resource 139; its semantic type remains unknown.
- [ ] Identify more archive payload formats via signatures, references and
      consumer behavior; map IDs to track/car/menu resources.
- [ ] Trace readers/decompressors and coordinate transforms using REA/Ghidra.
- [ ] Write format specifications in `formats/`, with field offsets and samples.
- [ ] Write parsers/readers with size checks, fuzz-friendly interfaces and
      tests; compare extracted counts/hashes against original resources.
- [ ] Decide whether original files can be loaded directly on Linux or require
      a **local-only** conversion step.

**Exit:** at least one track and one car, plus required textures/audio, can be
parsed and inspected without rendering. No proprietary bytes are included in Git.

## M2 — Native vertical slice (weeks)

- [ ] When separately authorized, establish an isolated Asphalt Duell runtime
      reference for graphics, timing and controls. Until then, report behavioral
      fidelity as unverified.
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
| Original runtime cannot start in Wine/VM | Preserve the static baseline; investigate the canonical build in an isolated environment if authorized |
| Intellectual-property concerns | Separate local assets from redistributable code/tools |

**Prioritize M0 → M1 → one thin M2 slice.** Do not simultaneously rewrite all
physics, menus, content formats, and networking without a baseline.

