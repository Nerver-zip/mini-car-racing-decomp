---
title: "Documentation Index"
summary: "Single global map of every tracked Markdown document, grouped by purpose, with the frontmatter vocabulary and document ownership table. Start here to find what to read before working on a subsystem."
category: index
status: current
tags:
  - navigation
  - index
  - agents
---

# Documentation index

This file owns the global documentation map. Directory READMEs give local
navigation only. `python3 analysis/scripts/check_docs.py` verifies that every
tracked `.md` file is listed here, has valid frontmatter, and has working links.

## Start here

| Document | Purpose |
| --- | --- |
| [README.md](../README.md) | Introduction for players: trailer, features, installation, controls and legal notes. |
| [DEVELOPMENT.md](DEVELOPMENT.md) | Build, test and package from a checkout, run with local data, project layout and milestone status. |
| [CHANGELOG.md](../CHANGELOG.md) | What each released version changed; source of the release notes. |
| [AGENTS.md](../AGENTS.md) | Mandatory agent rules and safety invariants (current). |
| [HANDOFF.md](HANDOFF.md) | Current state, open questions, next step, reproduction commands. |
| [MCR-18-DESKTOP-REPORT.md](MCR-18-DESKTOP-REPORT.md) | Windows and Linux packages, Windows–Linux LAN cross-play, Android headless build, verification and gaps. |
| [MCR-19-LAUNCHER-REPORT.md](MCR-19-LAUNCHER-REPORT.md) | Launcher milestone: acceptance results by platform, how to repeat them, clean-machine checklist and owner steps. |
| [MCRE-01-REPORT.md](MCRE-01-REPORT.md) | Classic release comparisons, gamepad and haptics tests, launcher and profile checks, platform evidence and limitations. |
| [MCRE-02-POC-REPORT.md](MCRE-02-POC-REPORT.md) | Validated experiment (tag `mcre-02-poc`): native Full HD and enhanced textures in one race, with measurements, failures and a recommendation. |
| [MCRE-02-PLAN.md](MCRE-02-PLAN.md) | High definition for the whole game: findings, architecture, milestones and the graphics coverage matrix. |
| [MCRE-02-REPORT.md](MCRE-02-REPORT.md) | Enhanced graphics for the whole game: Classic regression, coverage, quality against the experiment, cost, packages and what was not checked. |
| [MCRE-04-REPORT.md](MCRE-04-REPORT.md) | Driver Statistics: what is counted, coverage of the goal, checks in real races and on the LAN, saves, performance and limits. |
| [MCRE-05-REPORT.md](MCRE-05-REPORT.md) | World Tour as a campaign of its own: findings, architecture, rules, economy, whole campaigns in the real game, saves, Championship regression and limits. |
| [MCRE-06-REPORT.md](MCRE-06-REPORT.md) | Experimental League (Off the Road): the 21 new tracks, how they were checked, engine changes, performance, limits of the engine and open points. |
| [MCR-16-LAN-REPORT.md](MCR-16-LAN-REPORT.md) | Linux play instructions, validation and platform coverage. |
| [MCR-15-CHAMPIONSHIP-REPORT.md](MCR-15-CHAMPIONSHIP-REPORT.md) | Campaign coverage, validation and remaining checks. |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Find the source files and tests for a change. Follow a race from menu selection through simulation and rendering to results. |
| [CONTRIBUTING.md](../CONTRIBUTING.md) | PR requirements and test categories with commands. |

Agent reading order: `AGENTS.md` → `HANDOFF.md` → this index → the documents
for your subsystem (see sections below) → [FUNCTION_MAP.md](FUNCTION_MAP.md)
rows for the functions you touch. Read the research log only for chronology.

Subsystem starting points: archive/resources → `formats/DATFILE.md` and
`DATFILE-READER.md`; vehicle data → `ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md` and
`ASPHALT-DUELL-MESH-PAYLOAD.md`; vehicle rendering → `MCR-06-HANDOFF.md`, then
`MCR-06-VEHICLE-APPEARANCE.md` searched by `FUN_` name; course world →
`ASPHALT-DUELL-COURSE-WORLD.md` and `MCR-07-COURSE-WORLD.md`; original-runtime
observation → `WORKFLOW.md` section 3 and `MCR-03-HEADLESS-WINE.md`.

## Current project state

| Document | Purpose |
| --- | --- |
| [HANDOFF.md](HANDOFF.md) | The single current-state statement: last milestone, verified capabilities, open questions, next step (current). |
| [FRONTEND-GAPS.md](FRONTEND-GAPS.md) | Active frontend behavior, audiovisual parity, and differential QA remediation queue. |
| [FRONTEND-REPORT.md](FRONTEND-REPORT.md) | Frontend completion report: what was corrected, measured coverage, remaining differences and blocked items. |
| [FRONTEND-CONTROL-COVERAGE.md](FRONTEND-CONTROL-COVERAGE.md) | Generated per-control original/native coverage over the 33 dialog templates. |
| [FRONTEND-TRANSITION-COVERAGE.md](FRONTEND-TRANSITION-COVERAGE.md) | Generated matrix of frontend behaviour edges: original evidence, native unit and scenario checks, missing and unmodelled edges. |
| [EXECUTABLE-INVENTORY.md](EXECUTABLE-INVENTORY.md) | Complete inventory of Ghidra-recognized functions, classification, call-graph metadata, recognition gaps and FUNCTION_MAP reconciliation. |
| [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) | Independent binary-understanding, implementation and fidelity metrics with denominators, divergences and the prioritized MCR-11 shortlist. |
| [RACE-PATH-MAP.md](RACE-PATH-MAP.md) | End-to-end single-player race path: original routines, native entry points, call order, evidence, open branches and deviations. |
| [MCR-10-HISTORY.md](MCR-10-HISTORY.md) | Reconstructed MCR-10 history from the merged MCR-09 baseline to code head `18486d2`: phase chronology, corrections, preserved visual evidence and current limits. |
| [ROADMAP.md](ROADMAP.md) | Milestone status and exit gates (current). |
| [COMPARISON.md](COMPARISON.md#mcr-12-offline-fun-modes) | Current Fun-mode verification boundary plus earlier vehicle and course comparisons. |

## Architecture and development

| Document | Purpose |
| --- | --- |
| [Code map](ARCHITECTURE.md#where-to-change-something) | Source ownership, [build targets](ARCHITECTURE.md#build-boundaries) and [focused checks](ARCHITECTURE.md#focused-tests). |
| [CI.md](CI.md) | GitHub-hosted CI: Linux distribution matrix, native Windows build and packaged tests, desktop packages, cross-platform race digest check, release workflows. |
| [ROADMAP.md](ROADMAP.md) | Milestones and exit gates. |
| [MCR-05-NATIVE-VEHICLE-VIEWER.md](MCR-05-NATIVE-VEHICLE-VIEWER.md) | Viewer usage, controls and catalog-validation command. |
| [MCR-07-TRACK-WORLD-VIEWER.md](MCR-07-TRACK-WORLD-VIEWER.md) | Source-derived course raster, textured free-camera surface, controls, and headless capture. |
| [LEGAL.md](LEGAL.md) | Copyright and distribution boundary. |
| [assets/README.md](../assets/README.md) | The project's own asset packages: rules, and how to change or add one. |
| [packaging/computed/README.md](../packaging/computed/README.md) | The manifests of asset packages that are too large for git, and what checks the published copies. |
| [LAUNCHER.md](LAUNCHER.md) | Launcher, installation, updates, recovery, file ownership, troubleshooting and uninstall. |
| [GRAPHICS.md](GRAPHICS.md) | Choose sharper and wider Enhanced pictures, make the enhanced artwork on your computer, and find help with both. |
| [DYNAMIC-LIGHTING.md](DYNAMIC-LIGHTING.md) | Enhanced-mode dynamic nighttime lighting and vehicle headlights: architecture, G-buffer format, track author guide, benchmarks and limits. |
| [ENHANCED.md](ENHANCED.md) | Choose Classic or Enhanced, set up a controller, tune analog driving and vibration, and assign local players. |
| [WORLD-TOUR.md](WORLD-TOUR.md) | Play the World Tour: leagues, worlds, goals, money, replays, records, saves, and what happened to the Championship Tour. |
| [DRIVER-STATISTICS.md](DRIVER-STATISTICS.md) | See what each driver has done: pages, what counts, money, personal bests, drivers and saves. |
| [EXPERIMENTAL-LEAGUE.md](EXPERIMENTAL-LEAGUE.md) | Off the Road, the 21 new tracks of the Time Trial: get and play them, build them, catalogue, checks, limits. |
| [LIVE-TRACK-REVIEW.md](LIVE-TRACK-REVIEW.md) | Live driving telemetry, voice-latency feedback correlation, and headless replay verification harness for the Experimental League. |
| [GLACIAL-VOLCANIC-CIRCUITS.md](GLACIAL-VOLCANIC-CIRCUITS.md) | The ten glacial and volcanic Time Trial circuits: build and start them, ideas, measured times, hazards, and how to change one. |
| [TRACK-STUDIO.md](TRACK-STUDIO.md) | Make or change a track of the Experimental League: view, physics limits, tools, and what a track must be. |
| [tools/tour_art/README.md](../tools/tour_art/README.md) | How the pictures of the World Tour are computed and rebuilt, and their licence. |
| [RELEASING.md](RELEASING.md) | Version tags, the release and update-feed workflows, signing keys and withdrawal, for the owner. |
| [third_party/README.md](../third_party/README.md) | Vendored sources with versions, hashes and licenses. |
| [mods/README.md](../mods/README.md) | Future modding design (no format exists). |

## Reconstruction workflow

| Document | Purpose |
| --- | --- |
| [WORKFLOW.md](WORKFLOW.md) | REA/Ghidra workflow, isolated runtime, low-level reconstruction rules. |
| [QA-HARNESS.md](QA-HARNESS.md) | Deterministic PE32 `dinput.dll` QA harness, scenarios, interactive play, Native diffing. |
| [QA-OPPONENT-READINESS.md](QA-OPPONENT-READINESS.md) | Proposed scenario matrix, delivery order and evidence required before implementing the first opponent. |
| [analysis/qa_harness/THREE-DRIVER-ROUTE.md](../analysis/qa_harness/THREE-DRIVER-ROUTE.md) | Three-driver Fun Deathmatch route with observed/inferred clicks, driver-2 bindings and grid, participant limits, and the shim and native changes for a three-car Disruptor capture. |
| [analysis/evidence/TEMPLATE.md](../analysis/evidence/TEMPLATE.md) | Template for an evidence note. |
| [analysis/baselines/README.md](../analysis/baselines/README.md) | Where baseline scenario descriptions go. |
| [analysis/scripts/mcr18_math_probes/README.md](../analysis/scripts/mcr18_math_probes/README.md) | Probes that measured libm and x87 differences for MCR-18 and how to rerun them. |

### Local workspace agent skills

| Skill | Purpose |
| --- | --- |
| [qa-differential-harness](../.agents/skills/qa-differential-harness/SKILL.md) | Batch Original-vs-Native comparison and fast `<5s` cached re-comparison ([schema](../.agents/skills/qa-differential-harness/references/TELEMETRY-SCHEMA.md)). |
| [live-track-review](../.agents/skills/live-track-review/SKILL.md) | Live Voice Mode track review: monitor telemetry, correlate spoken notes, freeze PNGs, export backlogs, and verify fixes. |
| [agent-race-play](../.agents/skills/agent-race-play/SKILL.md) | Paused 120 Hz chunked interactive Wine play and live inspection. |
| [reconstruct-subsystem](../.agents/skills/reconstruct-subsystem/SKILL.md) | End-to-end subsystem reconstruction loop using differential QA. |
| [track-circuit-design](../.agents/skills/track-circuit-design/SKILL.md) | Design a Track Studio layout: corners, elevation, boost ramps, hazards and difficulty ([benchmarks](../.agents/skills/track-circuit-design/references/ORIGINAL-CIRCUIT-BENCHMARKS.md)). |
| [track-terrain-dressing](../.agents/skills/track-terrain-dressing/SKILL.md) | Dress terrain, road paint, signs and landmarks of a track ([visual language](../.agents/skills/track-terrain-dressing/references/ORIGINAL-VISUAL-LANGUAGE.md), [night lighting](../.agents/skills/track-terrain-dressing/references/NIGHT-LIGHTING.md)). |
| [track-quality-audit](../.agents/skills/track-quality-audit/SKILL.md) | Audit a finished track for hops, terrain, road paint, overpass, CPU route and night lighting defects ([diagnostics](../.agents/skills/track-quality-audit/references/AUDIT-DIAGNOSTICS.md)). |

## Binary formats

| Document | Purpose |
| --- | --- |
| [formats/README.md](../formats/README.md) | Format overview. |
| [formats/LAUNCHER-PACKAGES.md](../formats/LAUNCHER-PACKAGES.md) | Component packages and setup programs. |
| [formats/EXPERIMENTAL-LEAGUE.md](../formats/EXPERIMENTAL-LEAGUE.md) | Packages and records of the Experimental League, its pictures in high definition, and the bits it adds to a course. |
| [formats/ASSET-PACKAGES.md](../formats/ASSET-PACKAGES.md) | The project's own art and data: folder, manifest, layouts, and the package with the World Tour's pictures. |
| [formats/LAUNCHER-FEED.md](../formats/LAUNCHER-FEED.md) | Signed release feed, root rotation and threat table. |
| [formats/NATIVE-LAN.md](../formats/NATIVE-LAN.md) | Native LAN frames, compatibility, game commands and result agreement. |
| [formats/WORLD-TOUR-SAVE.md](../formats/WORLD-TOUR-SAVE.md) | `WorldTour.json`: fields, checks, changed content, and what is taken over from the Championship Tour. |
| [formats/CHAMPIONSHIP-TOUR-SAVE.md](../formats/CHAMPIONSHIP-TOUR-SAVE.md) | `ChampionshipTour.json` of the 0.4.0 betas, which the World Tour only reads. |
| [formats/DRIVER-STATISTICS-SAVE.md](../formats/DRIVER-STATISTICS-SAVE.md) | `DriverStats.json`: fields, limits, checks, writing, damaged and newer files. |
| [SHORTCUT-WARNING.md](SHORTCUT-WARNING.md) | The *Illegal Shortcut!* message of Enhanced: when it is shown, the rule, checks on every course and limits. |
| [DRIVER-STATISTICS-REFERENCE.md](DRIVER-STATISTICS-REFERENCE.md) | Definition of every statistic: meaning, unit, source, modes, how it adds up, exceptions and limits. |
| [formats/DATFILE.md](../formats/DATFILE.md) | `datfile.dat` index specification. |
| [formats/ASPHALT-DUELL-AUDIO.md](../formats/ASPHALT-DUELL-AUDIO.md) | DirectSound PCM formats and native decoder boundary. |
| [formats/RESOURCE139.md](../formats/RESOURCE139.md) | Resource 139 structure. |
| [formats/ASPHALT-DUELL-HUD-SPRITE.md](../formats/ASPHALT-DUELL-HUD-SPRITE.md) | Race-HUD digit/word sprites (DAT resources 198..225). |
| [formats/ASPHALT-DUELL-SYSTEM-FONT.md](../formats/ASPHALT-DUELL-SYSTEM-FONT.md) | System bitmap font resources (GDATA CGSYSTEMFONT6/8). |
| [formats/ASPHALT-DUELL-RECORD-CHAIN.md](../formats/ASPHALT-DUELL-RECORD-CHAIN.md) | Variable-step record chain. |
| [formats/ASPHALT-DUELL-MESH-PAYLOAD.md](../formats/ASPHALT-DUELL-MESH-PAYLOAD.md) | Mode resource payload read by `FUN_00417ae0`. |
| [formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md](../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md) | Model/variant to resource lookup. |
| [formats/ASPHALT-DUELL-VISIBILITY-MAP.md](../formats/ASPHALT-DUELL-VISIBILITY-MAP.md) | Selector-backed visibility payload. |
| [formats/ASPHALT-DUELL-COURSE-WORLD.md](../formats/ASPHALT-DUELL-COURSE-WORLD.md) | Course map row/cell index, height/triangle prefix and partial visible tile-pattern bitstream. |
| [formats/ASPHALT-DUELL-TEXTURE-BANK.md](../formats/ASPHALT-DUELL-TEXTURE-BANK.md) | Sequential `AR` texture banks (DAT 138/230) and type-0 RGB565 frames. |
| [formats/ASPHALT-DUELL-FRONTEND-IMAGE.md](../formats/ASPHALT-DUELL-FRONTEND-IMAGE.md) | Inferred palette/run decoder for DAT frontend image resources 140-144 and 153. |
| [formats/ASPHALT-DUELL-DIALOGS.md](../formats/ASPHALT-DUELL-DIALOGS.md) | Frontend RT_DIALOG templates, caption table, drawing rules and native screen status. |
| [formats/ASPHALT-DUELL-COURSE-PREVIEW.md](../formats/ASPHALT-DUELL-COURSE-PREVIEW.md) | Course selector overlay sprite records, landscape mapping and RGB565 blend. |
| [formats/ASPHALT-DUELL-PROFILE.md](../formats/ASPHALT-DUELL-PROFILE.md) | `AsphaltDuell.ini` profile buffer, 200-entry best-time tick table, course-to-index mapping and centisecond conversion. |

## Function and subsystem maps

| Document | Purpose |
| --- | --- |
| [FUNCTION_MAP.md](FUNCTION_MAP.md) | Investigated functions: RVA, role, C++ counterpart, status. |
| [analysis/inventory/README.md](../analysis/inventory/README.md) | Schema, provenance and regeneration of the machine-readable inventory, call graph, classification and audit data. |
| [analysis/inventory/COVERAGE-SUMMARY.md](../analysis/inventory/COVERAGE-SUMMARY.md) | Generated coverage digest with explicit denominators (do not hand-edit). |
| [DEVIATIONS.md](DEVIATIONS.md) | Intentional differences from the original. |
| [analysis/evidence/RESOURCE-CONSUMERS.md](../analysis/evidence/RESOURCE-CONSUMERS.md) | Prioritized archive consumers. |
| [analysis/evidence/STARTUP-AND-PLATFORM.md](../analysis/evidence/STARTUP-AND-PLATFORM.md) | Startup, platform and graphics boundaries. |
| [analysis/evidence/FRONTEND-INVESTIGATION.md](../analysis/evidence/FRONTEND-INVESTIGATION.md) | English frontend reference, native route smoke, audio leads and outstanding coverage. |
| [analysis/evidence/FRONTEND-TIME-TRIAL-FINISH.md](../analysis/evidence/FRONTEND-TIME-TRIAL-FINISH.md) | Post-finish run-out, race-again box, record update and pixel-verified widget composition. |
| [analysis/evidence/FRONTEND-AUDIO.md](../analysis/evidence/FRONTEND-AUDIO.md) | No menu or race music found; pause and finish box silence; looping-sound call sites and null-sink captures. |
| [analysis/evidence/FRONTEND-RACE-BOXES.md](../analysis/evidence/FRONTEND-RACE-BOXES.md) | In-race Pause and "Race again?" keyboard and mouse rules, phase-matched pause pixels and the native implementation. |
| [analysis/evidence/FRONTEND-KEYBOARD.md](../analysis/evidence/FRONTEND-KEYBOARD.md) | Menu keyboard rules: focus order, Enter, Escape, initial focus, combo lists, name field and key sounds, with a per-screen table. |
| [analysis/evidence/FRONTEND-MULTIPLAYER-ROUTES.md](../analysis/evidence/FRONTEND-MULTIPLAYER-ROUTES.md) | Multiplayer entry, split screen, Versus and Fun-mode routes, edge table and unreached network dialogs. |
| [analysis/evidence/FRONTEND-LOAD-CHAMPIONSHIP.md](../analysis/evidence/FRONTEND-LOAD-CHAMPIONSHIP.md) | When the original writes, offers, loads and erases a saved championship, its layout and the native boundary. |
| [analysis/evidence/FRONTEND-LOCAL-EDGES.md](../analysis/evidence/FRONTEND-LOCAL-EDGES.md) | Observed local-play edges: drivers, first-car money box, garage Sell mode, course selectors, setup preselection and remaining native differences. |
| [analysis/evidence/FUN-TRACK-WORLD-MAPPING.md](../analysis/evidence/FUN-TRACK-WORLD-MAPPING.md) | Fun track world-resource mapping and spawn evidence. |
| [analysis/evidence/MCR-12-CURRENT-STATE-AUDIT.md](../analysis/evidence/MCR-12-CURRENT-STATE-AUDIT.md) | Fun mode evidence boundaries, native coverage and open comparisons. |
| [analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md](../analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md) | Original Capture candidate lists for worlds 41–51 and one world-42 seeded pickup-to-flag sequence matched against native placement. |
| [analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md](../analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md) | Solo Deathmatch and prepared-possession Keep pause and cancellation through results and rating to the Fun track selector. |
| [analysis/evidence/MCR-12-FUN-TIME-LIMIT.md](../analysis/evidence/MCR-12-FUN-TIME-LIMIT.md) | Original CTF countdown origin, natural one-minute expiry and one-player Results screen, plus a prepared branch probe. |
| [analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md](../analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md) | Target-guided natural world-41 CTF pickup, capture score, replacement, and sampled native replay boundaries. |
| [analysis/evidence/MCR-12-FUN-NATURAL-KEEP.md](../analysis/evidence/MCR-12-FUN-NATURAL-KEEP.md) | Five instrumented target-guided world-41 Keep runs; the fifth records thirteen natural periodic points, with sampled native cadence and score-preservation regressions. |
| [analysis/evidence/MCR-12-FUN-KEEP-LATE-SCORE.md](../analysis/evidence/MCR-12-FUN-KEEP-LATE-SCORE.md) | One original periodic Keep award from a prepared score-14 baseline and a native fourteen-interval regression; natural score growth beyond thirteen remains unverified. |
| [analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md) | Prepared and natural world-41 Keep loss traces; the natural run records next-update ownership clear/replacement, one sampled RNG/XYZ match, and a 120-update respawn. |
| [analysis/evidence/FUN-MODE-RULE-STATIC.md](../analysis/evidence/FUN-MODE-RULE-STATIC.md) | Fun mode scoring, flag interactions and rule evidence. |
| [analysis/evidence/MCR-13-EQUIPMENT-INVENTORY.md](../analysis/evidence/MCR-13-EQUIPMENT-INVENTORY.md) | MCR-13 Phase A audit of all weapons, rear items, specials, upgrades and pickups with status and gaps. |
| [analysis/evidence/MCR-13-LASER-PRESENTATION.md](../analysis/evidence/MCR-13-LASER-PRESENTATION.md) | Captured Laser visual and static projectile scene routing, with native rendering limitations. |
| [analysis/evidence/MCR-13-SWARMER-VISUAL.md](../analysis/evidence/MCR-13-SWARMER-VISUAL.md) | Original Swarmer scene routing and captured source mesh identity. |
| [analysis/evidence/MCR-13-MISSILE-VISUAL.md](../analysis/evidence/MCR-13-MISSILE-VISUAL.md) | Purchased Missile model identity, isolated raster draws and aligned gameplay. |
| [analysis/evidence/MCR-13-FULLFRAME-VIEWPORT.md](../analysis/evidence/MCR-13-FULLFRAME-VIEWPORT.md) | Full-viewport RGB565 comparison of one prepared EMP Missile hit: P1 pre-HUD exact under a QA camera-subject diagnostic, P0 exact outside HUD boxes. |
| [analysis/evidence/MCR-13-COMBAT-PRESENTATION.md](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md) | Static inventory of combat sound keys from the pinned executable (enqueue call sites, per-weapon fire table, rear and pickup definition rows, loop records), the portable cue table, native wiring, and unresolved keys. |
| [analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md](../analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md) | Static x86 decode of the car-to-car collision `FUN_0040d9b0` and AABB helper `FUN_0040d850`, the damage and impulse formulas, the Ram-Booster source flag, and every observed special-field store and read; standalone native port with tests. |
| [analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md](../analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md) | Static x86 reading of the rear object pass `FUN_0040f900`/`FUN_0040fcd0`/`FUN_004101c0`/`FUN_0040f630`: deployer latch, non-deployer contact, deployer-caused damage, natural-only cluster fragments, pool eviction gaps, and the `FUN_004201b0` collision call order; native opt-in collision step and tests. |
| [analysis/evidence/MCR-13-PAIR-REPLAY-STEERING.md](../analysis/evidence/MCR-13-PAIR-REPLAY-STEERING.md) | Two-car replay steering: the original's keyboard-to-steer path (6-tick poll, full-scale latched bytes, no ramp), the implied wheelbase 0.19542 m against the native 0.4 m fallback (CombatScenario did not bind the model's contact anchors), the half-open key-span and P1 yaw quantization fixes, and the asset-free per-tick regression. |
| [analysis/evidence/MCR-13-HOMING-MULTI-TARGET.md](../analysis/evidence/MCR-13-HOMING-MULTI-TARGET.md) | Homing against multiple opponents, including R219 concurrent owners and steering after target destruction. |
| [analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md) | Damage and protection instructions, signed attribution clock, destruction and respawn, zero-health and Deathmatch controls, and nine local differential replays. |
| [analysis/evidence/MCR-13-MOVING-TARGET-PILOTS.md](../analysis/evidence/MCR-13-MOVING-TARGET-PILOTS.md) | MCR-13 moving-target pilots: EMP-Missile, Swarmer, Disruptor, glue and cluster fragments against a driven second car (Original captures and exact native replays), plus the engine-level-3 drive and the unverified Nitro and Jumpjets boost. |
| [analysis/evidence/MCR-13-NATURAL-CONTACT-ORDER.md](../analysis/evidence/MCR-13-NATURAL-CONTACT-ORDER.md) | MCR-13 natural car-to-car sequence (`mcr13-mine-natural-a`): the per-tick order of motion, car-to-car pass and boundary contact, the x86 call sites, and the fix that makes all 143 rows match; the Fun drive loop uses the same order (round 21, headless test). |
| [analysis/evidence/MCR-13-PARITY-MATRIX.md](../analysis/evidence/MCR-13-PARITY-MATRIX.md) | Per-item combat and equipment comparisons, evidence classes, limitations and the current section 22 acceptance checklist. |
| [analysis/evidence/MCR-13-PR-EVIDENCE.md](../analysis/evidence/MCR-13-PR-EVIDENCE.md) | MCR-13 GOAL section 23 PR evidence package: each gallery item mapped to its original captures, comparison outputs, numeric results, reproduction commands, parity summary, validation and storage; items without an original comparison; draft PR body. |
| [analysis/evidence/MCR-13-PR-DESCRIPTION.md](../analysis/evidence/MCR-13-PR-DESCRIPTION.md) | MCR-13 Draft PR body (round 11): implementation, original gallery mapping, parity summary, local validation, storage and known gaps. Not pushed. |
| [analysis/evidence/MCR-13-UPGRADE-FORMULAS.md](../analysis/evidence/MCR-13-UPGRADE-FORMULAS.md) | Instruction-level engine/tire/armor upgrade arithmetic of `FUN_0040d440` from the pinned EXE, the float-sine fidelity fix, golden tests for levels 0-5 over 8 models, and open caller and theme-5 questions. |
| [analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md](../analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md) | Original-vs-native driving with purchased engine, tire and armor levels on model 0 (round 19): per-run max error, the tire-5 and tick-504 divergences resolved as control errors, and the level guard. |
| [analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md](../analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md) | Static recovery of front, rear, extra and special capacities and initial charges per purchased level, the Ammo Up refill per slot, the Armor Up pickup and the `+0xa14` low-health latch with its consumer; unproven items. |
| [analysis/evidence/MCR-13-PICKUP-REPLACEMENT.md](../analysis/evidence/MCR-13-PICKUP-REPLACEMENT.md) | Static audit and natural original captures of the Ammo Up, Armor Up and CTF flag pickups, the x87 rounding of replacement placement (`FUN_00422e00`) with seven captured replacements matched bit-exact, and the open items. |
| [analysis/evidence/MCR-13-REAR-POOL-LIMITS.md](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md) | Recovered 600-slot rear-object pool semantics (free slot, kind 1/2 then non-11 eviction, refusal when full, lifetime), the native helper and its test plan. |
| [analysis/evidence/FUN-PLASMA-EDGE.md](../analysis/evidence/FUN-PLASMA-EDGE.md) | Captured ID-2 Plasma definition and x86 edge branch, plus a bounded original/native world-41 trajectory comparison. |
| [analysis/evidence/FUN-MISSILE-ACCELERATION.md](../analysis/evidence/FUN-MISSILE-ACCELERATION.md) | ID-3 Missile launch scalar, zero-spread definition, acceleration and native-only boundary. |
| [analysis/evidence/MCR-13-TERRAIN-SLOPE-MATRIX.md](../analysis/evidence/MCR-13-TERRAIN-SLOPE-MATRIX.md) | Static ground-follow and edge-reflection field use (RVAs), world slope survey (ramp with side walls on world 42), labelled weapon-by-terrain classification and native discrepancies D1–D3; no Original runtime capture. |
| [analysis/evidence/MCR-13-TERRAIN-COVERAGE.md](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md) | Static decode of the edge routine `FUN_00412ad0` (height-gate operand, reflection, expiry, call order), a native wall-hit matrix over worlds 40-43 with per-ID classification, the GOAL section 6 terrain coverage table, and open divergences D-27 (first-pass stored ground) and D-28 (rounding). |
| [analysis/evidence/MCR-13-SLOPE-FIRING.md](../analysis/evidence/MCR-13-SLOPE-FIRING.md) | Course-43 slope firing: 48 prepared Original runs (downward, upward, airborne, corner-vertex, Plasma and Quantumtorpedo at slope walls under open and closed height gates) matched to 9.6e-7 with no native change; one asset-gated regression test; 34 matrix cells observed. |
| [analysis/evidence/MCR-13-SPECIAL-VISUAL.md](../analysis/evidence/MCR-13-SPECIAL-VISUAL.md) | Special-equipment visuals: static decode of the boosted-car flame emitter (`FUN_0040b9c0`), Original captures with and without a Nitro press, scene-node and DAT 357 byte identification of the flame; status points to the Nitro port evidence (D-39). Jumpjets, armor and spark not captured. |
| [analysis/evidence/MCR-13-PROJECTILE-IMPACT-SLOTS.md](../analysis/evidence/MCR-13-PROJECTILE-IMPACT-SLOTS.md) | Projectile impact slots: static decode of the vehicle-hit and terrain dispatches of `FUN_00412650` and `FUN_004128f0`, the effect-pool spawner `FUN_00407850`, Missile slot-13 captures, native timing and pixel comparison. Missile explosion implemented; other IDs static. |
| [analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md](../analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md) | Nitro flame emitter port (`FUN_0040b9c0`, x87 order, RNG per render call): 0 record mismatches at ticks 520 and 560, 80 of 80 captured flame blits exact through DAT 357, native group 1 only; Jumpjets and Active armor static findings. |
| [analysis/evidence/MCR-13-LAYERED-TERRAIN.md](../analysis/evidence/MCR-13-LAYERED-TERRAIN.md) | Layered terrain: pinned-x86 audit of the projectile ground, edge and layer handling; the QA course-resource override; course 10 bridge-deck runs (layer switch and deck-wall reflections matched); the triangle-containment precision fix (D-38); the course reachability census; the blocked world-40 overpass attempt. |
| [analysis/evidence/MCR-13-PROJECTILE-SLOT-STATE.md](../analysis/evidence/MCR-13-PROJECTILE-SLOT-STATE.md) | Static decode of projectile record `+0x314` (spawn, ground routine, compaction), the first-pass gate difference behind D-27 and its observability condition, the 53-bit x87 control word and per-operation precision of the edge routine (D-28), with proposed native changes as text; no Original run. |
| [analysis/evidence/MCR-13-OPEN-ITEMS-ROUND12.md](../analysis/evidence/MCR-13-OPEN-ITEMS-ROUND12.md) | MCR-13 round 12: static re-decode of the reverse, steer and slope terms (course-24 drift not explained by them; float-store and exact-zero fixes), pitched muzzle direction (dz = sin pitch, observed in the ramp capture), per-source damage verification table, and world-40 selector decode (no in-game path reaches it). |
| [analysis/evidence/MCR-13-OPEN-ITEMS-ROUND13.md](../analysis/evidence/MCR-13-OPEN-ITEMS-ROUND13.md) | MCR-13 round 13: car-to-car separating branch, victim-only nominal speed and spark volume byte (`FUN_0040d9b0`), pickup kinds 20 to 23 and respawn counters, sound keys 362, 417, 418 and 421, and the computer-car scope decision. |
| [analysis/evidence/MCR-13-ROUND16-NATIVE.md](../analysis/evidence/MCR-13-ROUND16-NATIVE.md) | MCR-13 round 16 (native, no Wine): P1-shooter EMP-latched Nitro press replayed and matched to the Original, asset-free EMP-latch test, and the static decode and native wiring of the CTF and Keep flag cue (key 421, kind 23). |
| [analysis/evidence/MCR-13-ROUND17-NATIVE.md](../analysis/evidence/MCR-13-ROUND17-NATIVE.md) | MCR-13 round 17 (native, no Wine): offline playback chain for the spark, key 362, hazard loop 417 (checked against the Original loop log), terrain impacts and key 421; the car-to-car pass default in the QA fixture; and the partial-row audit of the parity matrix. |
| [analysis/evidence/MCR-13-ROUND19-CONTACT.md](../analysis/evidence/MCR-13-ROUND19-CONTACT.md) | MCR-13 round 19: prepared faster separating contact and bounded native replay. |
| [analysis/evidence/MCR-13-ROUND18-NATIVE.md](../analysis/evidence/MCR-13-ROUND18-NATIVE.md) | MCR-13 round 18 (native, no Wine): the follower pose probe (`CombatScenario::probe_set_car_pose`, `FUN_PAIR_POSE_AT`) and its test and smoke, stored drive compares regenerated for the Jumpjets and Nitro runs, and the round 15 to 17 partial-row re-audit (vehicle collision moved to verified, bounded). |
| [analysis/evidence/MCR-13-OPEN-ITEMS-ROUND14.md](../analysis/evidence/MCR-13-OPEN-ITEMS-ROUND14.md) | MCR-13 round 14: wiring of the spark volume byte, key 362 (tracked segment) and key 417 (hazard loop presenter), the 100-record sound queue, pickup placers of kinds 20 and 23 (418 not used in Fun, 421 flag), the car-to-car pass default with CombatScenario equivalence, and the course-24 drift re-derived (float fixes do not explain it). |
| [analysis/evidence/MCR-13-SPECIAL-ACTIVATION.md](../analysis/evidence/MCR-13-SPECIAL-ACTIVATION.md) | MCR-13 rounds 14 and 15 (round 15: SPACE Jumpjets and Nitro observed against the native replay; the EMP-latched press observed in the Original): static decode of the player-0 key records and held mask (SPACE is the special, LMENU the rear, LShift is front slot 2 in the owner's profile), the special dispatch and the Nitro and Jumpjets effects, why the pilot keys X, Z and LShift did not fire, the native gate comparison, and the open EMP deferral. |
| [analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md](../analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md) | Captured ID-8 definition, pinned x86 hit-mask path, and bounded original launch and prepared self-impact comparisons. |
| [analysis/evidence/FRONTEND-LOCAL-PLAYERS.md](../analysis/evidence/FRONTEND-LOCAL-PLAYERS.md) | Local players 1 to 4: combos, refusals, stored slots, emblem collision, turns and the course selector after the last Start. |
| [analysis/evidence/FRONTEND-GARAGE-ROUTES.md](../analysis/evidence/FRONTEND-GARAGE-ROUTES.md) | Garage items, prices, slots and sale rules for all eight cars, selector previews, game-menu routes and exit-box outcomes. |
| [analysis/evidence/FRONTEND-ANIMATION.md](../analysis/evidence/FRONTEND-ANIMATION.md) | Garage item and pointer animation rules, Options panel slide-in frames and sequence comparisons. |
| [analysis/evidence/FRONTEND-NETWORK.md](../analysis/evidence/FRONTEND-NETWORK.md) | Network sessions, lobby, options and in-race panels with native DirectPlay on loopback, and the sandbox option. |
| [analysis/evidence/FRONTEND-BUTTON-PRESS.md](../analysis/evidence/FRONTEND-BUTTON-PRESS.md) | Button hover, held and release behaviour on the main menu, activation on release and pressed art. |
| [analysis/evidence/FRONTEND-CAR-GRAPHICS.md](../analysis/evidence/FRONTEND-CAR-GRAPHICS.md) | What the Car Graphics and realistic car shadow settings change in the original, the Time Trial overrides, the native 2x2 path and the comparison. | `evidence` | `current` |
| [analysis/evidence/CAR-SHADE.md](../analysis/evidence/CAR-SHADE.md) | How the original darkens cars under bridges, and the Enhanced texture filtering defect that lost it. |
| [analysis/evidence/FRONTEND-EMBLEM.md](../analysis/evidence/FRONTEND-EMBLEM.md) | Driver emblem click handler, cycle, collision rule, persistence and car paint. |
| [analysis/evidence/FRONTEND-GHOST.md](../analysis/evidence/FRONTEND-GHOST.md) | Time Trial ghost car recording, lifetime, playback, destruction handling and drawing, with the native comparison. |
| [analysis/evidence/FRONTEND-POSTRACE.md](../analysis/evidence/FRONTEND-POSTRACE.md) | Post-race screens, two-button pause, Load Championship, garage hover text and player 3/4 emblems. |
| [analysis/evidence/FRONTEND-PREVIEW-TIMING.md](../analysis/evidence/FRONTEND-PREVIEW-TIMING.md) | Vehicle rotation, course preview sweep and Random button behaviour. |
| [analysis/evidence/FRONTEND-INTRO-DECODER.md](../analysis/evidence/FRONTEND-INTRO-DECODER.md) | Original MSD0 decoder evidence, bounded native video/audio implementation, full-entry validation, and unresolved parity. |
| [FRONTEND-STATE-GRAPH.md](FRONTEND-STATE-GRAPH.md) | Working UML state and transition map, including unexplored frontend branches. |
| [formats/ASPHALT-DUELL-MSD.md](../formats/ASPHALT-DUELL-MSD.md) | MSD0 framing, native English intro decoder/player, and original/native fidelity limits. |

## Verification and fidelity

| Document | Purpose |
| --- | --- |
| [COMPARISON.md](COMPARISON.md) | Fidelity levels, status words, MCR-06 baseline. |
| [MCR-06-APPEARANCE-VALIDATION.md](MCR-06-APPEARANCE-VALIDATION.md) | Asset-validation commands and dated validation history (historical). |

## Evidence and research history

| Document | Purpose |
| --- | --- |
| [analysis/evidence/README.md](../analysis/evidence/README.md) | Evidence directory guide. |
| [RESEARCH-LOG.md](RESEARCH-LOG.md) | Dated investigation chronology (historical). |
| [analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md](../analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md) | Disc and executable inventory, hashes. |
| [analysis/evidence/DATFILE-READER.md](../analysis/evidence/DATFILE-READER.md) | DAT index reader evidence. |
| [analysis/evidence/DATFILE-CATALOG.md](../analysis/evidence/DATFILE-CATALOG.md) | Bounded DAT catalog. |
| [analysis/evidence/RESOURCE-139.md](../analysis/evidence/RESOURCE-139.md) | Resource 139 evidence. |
| [analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md](../analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md) | MCR-02 structured resource consumers. |
| [analysis/evidence/MCR-03-HEADLESS-WINE.md](../analysis/evidence/MCR-03-HEADLESS-WINE.md) | Isolated headless Wine runtime. |
| [analysis/evidence/MCR-03-RECORD-LINEAGE.md](../analysis/evidence/MCR-03-RECORD-LINEAGE.md) | Record lineage and consumer tracing. |
| [analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md) | Vehicle-model resource reconstruction. |
| [analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md) | Native renderer evidence. |
| [analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md) | MCR-06 appearance evidence (large; search by `FUN_` name). |
| [analysis/evidence/MCR-06-STAGE-MATRIX.md](../analysis/evidence/MCR-06-STAGE-MATRIX.md) | 104-resource stage matrix: one generator-owned marked block plus hand-maintained dated evidence; regeneration refuses to overwrite manual content. |
| [analysis/evidence/MCR-07-COURSE-WORLD.md](../analysis/evidence/MCR-07-COURSE-WORLD.md) | Course loader and spatial consumers, visible tile-raster implementation, one-state runtime comparison, and remaining gaps. |
| [analysis/evidence/MCR-08-RACE-SCENE.md](../analysis/evidence/MCR-08-RACE-SCENE.md) | Race-scene composition evidence, integration plan, and remaining camera and pose questions. |
| [analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md) | Pinned-binary input/update path, bounded original A1 observation, native driving/replay, and approximation boundary. |
| [analysis/evidence/MCR-10-VEHICLE-PHYSICS.md](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md) | Static 8-model attribute table, driver update order, grip/slide state, and original skid raster, lifetime, and composition trace. |
| [analysis/evidence/MCR-10-COURSE-CONTACT.md](../analysis/evidence/MCR-10-COURSE-CONTACT.md) | Course-face spatial query, model-derived transformed vehicle anchors and XY bounds, center-point ground contact, skid-anchor use, edge clipping, and heightfield fallback. |
| [analysis/evidence/MCR-10-RUNTIME-COMPARISON.md](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md) | `process_vm_readv` telemetry and launch replay history, plus telemetry-seeded constant-control comparisons with input and state limitations. |
| [analysis/evidence/MCR-10-QA-MATRIX.md](../analysis/evidence/MCR-10-QA-MATRIX.md) | Current independent status for start grid, camera, bounded C2 background pixel comparison, driving, synchronization, contact, collision, shadows, skid rendering, and active replay. |
| [analysis/evidence/MCR-10-START-GRID-QA.md](../analysis/evidence/MCR-10-START-GRID-QA.md) | Original coordinator start-array evidence, A1/A5/C2 corrected slot-1 numeric candidates, bounded static-background image check, explicit 35-course status matrix, and current native/start-selection boundary. |
| [analysis/evidence/MCR-10-START-GRID-DATA.md](../analysis/evidence/MCR-10-START-GRID-DATA.md) | DAT-backed eight-slot start-table decoder, A1/A5/C2 corrected pose candidates, reconstructed camera path, and limits of original player-row validation. |
| [docs/MCR-10-TIME-TRIAL-REPORT.md](MCR-10-TIME-TRIAL-REPORT.md) | Status matrix of the Time Trial goal outcomes with reproduction commands, limitations and a merge-boundary recommendation. |
| [docs/MCR-10-AIRBORNE-RENDER-REPORT.md](MCR-10-AIRBORNE-RENDER-REPORT.md) | Status of the course-4 airborne body/ground-shadow parity goal: recovered rules, per-item acceptance evidence, commands, the bounded shadow-edge residual and the next step. |
| [analysis/evidence/MCR-10-RACE-LIFECYCLE.md](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md) | Countdown stages, start-line false-start destruction, respawn and finish control lock recovered from x86, with native `TimeTrialSession`. |
| [analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md) | Course-4 (A5) ramp + green-booster jump: record geometry, booster push trace (dead z-component), the airborne yaw-snap divergence root cause, and the official original/native compare match over takeoff, flight, landing and 510 post-touchdown ticks. |
| [analysis/evidence/MCR-10-COURSE-4-BOUNCE.md](../analysis/evidence/MCR-10-COURSE-4-BOUNCE.md) | Course-4 (A5) manual-bounce parity: scenario fixture verification, instrument-streamed driver inputs excluding the input-latch phase, x86 term-by-term movement verification, the unresolved first-turn residual, the 512-byte v2 telemetry diagnostic record, and the first decode of the off-map tile blit. |
| [analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md) | Course-4 (A5) airborne screen-space parity: the binary proof that the body path consumes no height above ground (the removed inferred `*119.0` anchor shift), the instruction-verified `v118` sun displacement applied equally to the shadow quad's x and y, dense-capture frame measurements before and after the fix, the focused height-step regression test, and the bounded mid-flight shadow-edge residual. |
| [analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md) | Drift inclination (aligned `pitch`/`roll`, `FUN_0040b9c0` body lean, Branch B signed `lat_accel`), `0x45c61c` wheel-anchor/skid recenter fix, `FUN_0040b460` 72-tick off-road dust, and `FUN_0043a7d0`/`FUN_0043a090`/`0x46484c` smoke/dust ribbon compositor. |
| [analysis/evidence/MCR-10-C21-DISAPPEARANCE.md](../analysis/evidence/MCR-10-C21-DISAPPEARANCE.md) | Course-21 rear-view partial-car disappearance: aligned yellow-mask counts and bounding boxes proving the original does the same, official compare MATCH numbers, the surface/layer trigger at original tick 3244, and the batch-end versus trimmed exact-tick capture artifact. |
| [analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md) | Post-HUD 640x480 capture hook, recovered Time Trial HUD layout/dataflow, corrected HUD sprite and minimap decoding, status strip/health bar, countdown lamp stages, hidden-vehicle arrow and the full-frame comparison script. |
| [analysis/evidence/MCR-11-2-COLLISION-SPARK.md](../analysis/evidence/MCR-11-2-COLLISION-SPARK.md) | Course-0 spark investigation and collision audio lead. |
| [analysis/evidence/MCR-11-2-RACE-AUDIO.md](../analysis/evidence/MCR-11-2-RACE-AUDIO.md) | Race-audio tracing, format evidence and mapping status. |
| [analysis/evidence/MCR-10-VOLCANIC-SURFACE.md](../analysis/evidence/MCR-10-VOLCANIC-SURFACE.md) | Theme-9 volcanic off-road rule recovered from `FUN_00408590` `0x408883..0x40897c` (`FUN_0040d190` lava hop, `FUN_0040ef00` health damage, velocity-derived timer/kick), the correction of the `surface_layer`/`surface_index` premise, and the course-27 compare match. |
| [docs/MCR-10-VOLCANIC-AND-C21-REPORT.md](MCR-10-VOLCANIC-AND-C21-REPORT.md) | Status report for the volcanic/course-21 goal: per-item Verified/Blocked classification, commands, measured peaks, limitations and next step. |
| [analysis/evidence/MCR-10-START-GRID-COMPARISON.md](../analysis/evidence/MCR-10-START-GRID-COMPARISON.md) | Automated original-vs-native start-grid pixel comparison across all 35 courses, 8 models, and 7 start directions (44 retained in-race pairs). |
| [analysis/evidence/MCR-10-ORIGINAL-CAMERA.md](../analysis/evidence/MCR-10-ORIGINAL-CAMERA.md) | Pinned-binary camera path, C2 numeric transform, bounded static-background pixel comparison, native helper integration, and unresolved full camera parity. |
| [analysis/evidence/MCR-07-TRACK-INVENTORY.md](../analysis/evidence/MCR-07-TRACK-INVENTORY.md) | Static selector-table candidate matrix and per-resource evidence coverage; full UI inventory remains open. |
| [analysis/evidence/ROUTE-PROGRESS.md](../analysis/evidence/ROUTE-PROGRESS.md) | What counts as a lap after jumps and shortcuts, what raises "Wrong Way", the case matrix and the instruction differential on all courses. |
| [analysis/evidence/MOON-JUMP-PROGRESS.md](../analysis/evidence/MOON-JUMP-PROGRESS.md) | The booster jump of the first Moon race: rotation, landing and the lost place, compared tick by tick with the original, with a reproduction matrix and the reasons for changing nothing. |
| [analysis/evidence/MCR-15-DIRECTION.md](../analysis/evidence/MCR-15-DIRECTION.md) | Versus warning history, prepared turn and three-lap coverage. |
| [analysis/evidence/MCR-15-SETUP.md](../analysis/evidence/MCR-15-SETUP.md) | Championship entry, roster and course schedule evidence. |
| [analysis/evidence/MCR-15-ACCOUNTING.md](../analysis/evidence/MCR-15-ACCOUNTING.md) | Championship award and qualification investigation. |
| [analysis/evidence/MCR-15-ROSTER.md](../analysis/evidence/MCR-15-ROSTER.md) | CPU profiles, initial garage budgets and purchase order. |
| [analysis/evidence/MCR-15-PROGRESSION.md](../analysis/evidence/MCR-15-PROGRESSION.md) | Advancement, replacement budget and promotion save intent. |
| [analysis/evidence/MCR-15-LOCAL.md](../analysis/evidence/MCR-15-LOCAL.md) | Local driver mapping, simultaneous input and viewport evidence. |
| [analysis/evidence/MCR-15-BOUNDARIES.md](../analysis/evidence/MCR-15-BOUNDARIES.md) | Race-to-race steering, cancelling wall normals, reactivation and terrain precision. |
| [analysis/evidence/MCR-15-MOON.md](../analysis/evidence/MCR-15-MOON.md) | Moon resources and vehicle setup adjustments. |
| [analysis/evidence/MCR-15-RESTORE.md](../analysis/evidence/MCR-15-RESTORE.md) | Saved roster and CPU queue setup during a load. |
| [analysis/evidence/MCR-15-ENDING.md](../analysis/evidence/MCR-15-ENDING.md) | Terminal qualification sequence and DAT 359 playback. |
| [analysis/evidence/MCR-15-VIEWS.md](../analysis/evidence/MCR-15-VIEWS.md) | Split-screen viewport geometry and per-seat rendering. |
| [analysis/evidence/MCR-15-PICKUPS.md](../analysis/evidence/MCR-15-PICKUPS.md) | Cash placement, contested contact, consumption and award timing. |
| [analysis/evidence/MCR-15-SEASONS.md](../analysis/evidence/MCR-15-SEASONS.md) | Full-season keyboard journals, original observations and comparison policy. |
| [analysis/evidence/MCR-15-SMOKE.md](../analysis/evidence/MCR-15-SMOKE.md) | Isolated native Championship gameplay checks. |
| [analysis/evidence/MCR-14-CPU.md](../analysis/evidence/MCR-14-CPU.md) | Opponent baseline, decision protocol, parity matrix and iteration history. |
| [analysis/evidence/MCR-14-RESULTS.md](../analysis/evidence/MCR-14-RESULTS.md) | Versus live rank, ties, runout, awards, HUD and results-panel evidence. |
| [analysis/evidence/MCR-14-SETUP.md](../analysis/evidence/MCR-14-SETUP.md) | Controller setup, profile parameters and difficulty transforms. |
| [analysis/evidence/MCR-14-TACTICS.md](../analysis/evidence/MCR-14-TACTICS.md) | Rear-item and reaction gates. |
| [analysis/evidence/MCR-14-ROUTE.md](../analysis/evidence/MCR-14-ROUTE.md) | Course route links, vectors and interaction records. |
| [analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md) | Native window ownership, renderer handoff checks and remaining desktop verification. |
| [analysis/evidence/MCR-14-MODES.md](../analysis/evidence/MCR-14-MODES.md) | Versus and Fun mode settings, roster and difficulty evidence. |
| [analysis/evidence/QA-STATE-ORACLE.md](../analysis/evidence/QA-STATE-ORACLE.md) | Deterministic original repeats, closed-loop physics, paired Fun exports and single-step RNG evidence. |
| [analysis/evidence/QA-DIFFERENTIAL-HARNESS.md](../analysis/evidence/QA-DIFFERENTIAL-HARNESS.md) | Canonical `75df2508...` PE hook signatures, telemetry offsets, and differential QA validation. |
| [analysis/evidence/MCR-11-EXECUTABLE-INVENTORY.md](../analysis/evidence/MCR-11-EXECUTABLE-INVENTORY.md) | Provenance and validation record for the pinned Ghidra function inventory: analysis configuration, deterministic export hashes, reconciliation findings, representative checks and discovery gaps. |
| [analysis/evidence/MCR-16-NETWORK.md](../analysis/evidence/MCR-16-NETWORK.md) | Paired DirectPlay sessions, role-specific screens and the network input queue. |
| [analysis/evidence/MCR-18-DETERMINISM.md](../analysis/evidence/MCR-18-DETERMINISM.md) | C library and x87 differences between Linux, Windows and ARM64, the deterministic math layer, fidelity checks and the arithmetic fingerprint. |
| [analysis/evidence/LAN-PORTABILITY.md](../analysis/evidence/LAN-PORTABILITY.md) | One arithmetic for Intel, AMD and ARM64 LAN races, and races that go on while a computer or the link is interrupted: measurements before and after. |
| [analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md) | World Tour balance: how the simulation of whole campaigns works, strength of the 64 drivers, places by money, the numbers and their results. |
| [analysis/evidence/MCRE-01-DRIVING.md](../analysis/evidence/MCRE-01-DRIVING.md) | Measured steering, throttle, braking and CPU behavior with the Enhanced player input adapter. |
| [analysis/evidence/CHAMPIONSHIP-LAPPING-BONUS.md](../analysis/evidence/CHAMPIONSHIP-LAPPING-BONUS.md) | Exact x86 reconstruction and Unicorn verification of the circuit Lapping Bonus, retired guard, audio 422 and DAT 237 HUD banner. |
| [analysis/evidence/INDICATOR-ARROW-FIDELITY.md](../analysis/evidence/INDICATOR-ARROW-FIDELITY.md) | Exact x86 reconstruction and 22-pose Unicorn verification of the 3D hidden-vehicle indicator arrow across all race modes. |
| [analysis/evidence/OFF-THE-ROAD-REVIEW.md](../analysis/evidence/OFF-THE-ROAD-REVIEW.md) | The owner's 42 notes on the first 30 league tracks: causes, changes, checks, and the driving before and after. |

## Architecture decisions

| Document | Purpose |
| --- | --- |
| [decisions/0001-ASPHALT-DUELL-REFERENCE.md](decisions/0001-ASPHALT-DUELL-REFERENCE.md) | Asphalt Duell as canonical reference. |
| [decisions/0002-NATIVE-VEHICLE-RENDERER.md](decisions/0002-NATIVE-VEHICLE-RENDERER.md) | SDL3 and OpenGL for the viewer. |
| [decisions/0004-LAUNCHER.md](decisions/0004-LAUNCHER.md) | Launcher, installation and update architecture. |
| [decisions/0003-NATIVE-LAN.md](decisions/0003-NATIVE-LAN.md) | Native LAN session roles, identity and synchronization. |
| [decisions/0005-ENHANCED.md](decisions/0005-ENHANCED.md) | Shared game architecture, feature availability, save isolation and adding a new enhancement. |
| [decisions/0006-CHAMPIONSHIP-TOUR.md](decisions/0006-CHAMPIONSHIP-TOUR.md) | Replaced by ADR-0009. Championship Tour: reused campaign rules, original menu parts, generated scenery and the multiplayer boundary. |
| [decisions/0007-ASSET-PACKAGES.md](decisions/0007-ASSET-PACKAGES.md) | Why new art is released apart from the game, and how released launchers keep working. |
| [decisions/0008-DRIVER-STATISTICS.md](decisions/0008-DRIVER-STATISTICS.md) | Driver statistics: reading finished ticks, finding a driver without an id, provisional money, LAN results and a file of their own. |
| [decisions/0009-WORLD-TOUR.md](decisions/0009-WORLD-TOUR.md) | World Tour: separation from the Championship, what a race reports, leagues as data, permanent progress, economy, and how to add a league. |
| [decisions/0010-EXPERIMENTAL-LEAGUE.md](decisions/0010-EXPERIMENTAL-LEAGUE.md) | New tracks as an experimental league: computed courses, records of their own, two physics extensions, and the boundary to all other modes. |

## Historical milestones

| Document | Purpose |
| --- | --- |
| [HANDOFF-HISTORY.md](HANDOFF-HISTORY.md) | Earlier milestone notes and historical validation results through MCR-14. |
| [MCRE-03-REPORT.md](MCRE-03-REPORT.md) | Record of the Championship Tour, which the World Tour replaced: its economy, saves, separate download and limits. |
| [ARCHITECTURE-HISTORY.md](ARCHITECTURE-HISTORY.md) | Early platform observations, subsystem design and alternatives through MCR-12. |
| [GOAL-00.md](GOAL-00.md) | Original MCR-00 brief (historical). |
| [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md) | MCR-06 milestone record (historical; current state is in [HANDOFF.md](HANDOFF.md)). |

## Document ownership

| Document | Single responsibility |
| --- | --- |
| `AGENTS.md` | Mandatory agent rules and safety invariants |
| `README.md` | Human-facing introduction |
| `docs/INDEX.md` | Documentation discovery |
| `docs/HANDOFF.md` | Current state and immediate next steps |
| `docs/ROADMAP.md` | Milestones and exit gates |
| `docs/WORKFLOW.md` | Repeatable reconstruction process |
| `docs/ARCHITECTURE.md` | Evidence-supported architecture |
| `docs/CI.md` | Automatic CI jobs, platforms and reproduction |
| `docs/FUNCTION_MAP.md` | Function inventory and reconstruction state |
| `docs/EXECUTABLE-INVENTORY.md` | Recognized-function inventory, classification and recognition gaps |
| `docs/PRESERVATION-AUDIT.md` | Independent preservation/fidelity audit and next priorities |
| `docs/RACE-PATH-MAP.md` | Curated single-player race execution path |
| `analysis/inventory/` | Machine-readable inventory, reconciliation and preservation data |
| `docs/COMPARISON.md` | Fidelity verification methodology |
| `docs/DEVIATIONS.md` | Intentional differences |
| `docs/RESEARCH-LOG.md` | Historical investigation record |
| `analysis/evidence/` | Detailed evidence and provenance |
| `formats/` | Binary format specifications |
| `docs/decisions/` | Architecture decision records |

## Frontmatter

Every tracked Markdown file below the repository root starts with the block
below. Root documents (`README.md`, `AGENTS.md`, `CONTRIBUTING.md`) carry no
frontmatter; the validator rejects it there.

```yaml
---
title: "Human-readable title"
summary: "What it contains and when to read it."
category: evidence
status: current
tags:
  - rendering
---
```

`category` is one of: `agent-instructions`, `overview`, `index`, `handoff`,
`plan`, `workflow`, `architecture`, `tracking`, `methodology`, `evidence`,
`specification`, `decision`, `guide`, `policy`, `template`, `directory-guide`.

`status` is one of: `current` (maintained, authoritative), `historical` (dated
record; its current-state statements may be superseded), `superseded` (replaced
by another document, which the summary names), `in-progress`.

Filenames of tracked `.md` files use uppercase letters (digits, hyphens and
underscores are kept). Keep volatile results out of frontmatter.
