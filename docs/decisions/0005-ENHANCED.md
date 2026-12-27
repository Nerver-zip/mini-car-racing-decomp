---
title: "ADR-0005: Optional enhancements on the shared reconstruction"
summary: "Execution profiles, capabilities, settings, input, output and graphics boundaries, persistence, and a contributor recipe for adding a feature."
category: decision
status: current
tags:
  - architecture
  - enhanced
  - launcher
---

# ADR-0005: Optional enhancements on the shared reconstruction

MCRE-01 builds on the [launcher lifecycle](0004-LAUNCHER.md). The public
[v0.3.0 tag](https://github.com/Nerver-zip/mini-car-racing-decomp/tree/v0.3.0)
at `669267668e93618857a2764c653f1f6c5a318a58` identifies the last release
before Enhanced. It is the reference for **preserving the reconstruction**.
The [pinned original](0001-ASPHALT-DUELL-REFERENCE.md) remains the reference
for historical claims. Controller behavior is a new design.

## One game, two progress histories

The launcher requests Enhanced explicitly with `--experience enhanced`.
A bare game command runs Classic. A Classic launch omits the new argument
so older executables remain usable. Both start the same frontend, use the
same game data and run the same simulation.

Resolve the experience before opening a profile. Classic retains the user
folder's existing `AsphaltDuell.ini`. Enhanced starts with a new driver
prompt under `enhanced/`, unless the command also says `--progress classic`:
then Enhanced opens the Classic save (MCRE-01 follow-up). The command alone
selects the save; the game never reads the preference to choose one. The
launcher derives the command from `EnhancementSettings::progress`, which
defaults to separate when absent. An unknown or unreadable value blocks
Play rather than selecting either save, and a game that does not advertise
the `classic-progress` launch capability is refused rather than started on
the separate save. A disconnected device, an all-off feature set or a later
settings change cannot redirect progress. Switching never copies, merges or
deletes a save, so returning to separate progress reopens the untouched
Enhanced save. Enhanced rejects
an explicit Classic `--profile` override. Classic also rejects an override
into the Enhanced save folder. The disposable `--no-profile`
option still works. The game owns profile contents. The launcher can copy
whole files and their schema markers for [backup and recovery](../LAUNCHER.md).
Before opening Enhanced or backing up both profiles, reject paths that
resolve to the same folder, save, marker or backup directory. Both builds use
the original schema 1 (no marker needed). A future save layout must raise
the marker before writing incompatible contents. Keep the separate schema
checks at game entry, launch and version switching.

## How a choice becomes behavior

| Question | Authority | Lifetime |
| --- | --- | --- |
| Which progress is open? | Launch command: `Experience` and `--progress` | Session |
| What can this build implement? | Registry compiled into the game and advertised through `--build-info` and the package | Selected version |
| What does the player want? | `EnhancementSettings` in the user folder | Until edited |
| What is enabled? | `resolve_enhancements` producing `RuntimeEnhancements` | Session |
| Can the current device perform it? | SDL gamepad snapshot and success of output calls | Connection and poll |
| Is the action valid here? | Mode-specific input boundary, including LAN quantization | Race |

The launcher discovers support from the selected game's
[package metadata](../../formats/LAUNCHER-PACKAGES.md). A missing feature
list means Classic only. A present, empty list permits Enhanced progress
with no optional features. Ignore unfamiliar keys. Check the manifest
against the packaged program during installation. If the installed manifest
and the version record disagree, compare the manifest to the retained
package after checking its recorded digest. This handles a record rewritten
by an older launcher and detects changed feature declarations. Repair can
restore the manifest itself. Selection and availability remain separate on
rollback. A missing capability cannot silently move a
session into Classic.

Check the game's minimum launcher version independently of the feature
list. It applies to both experiences. For a paired upgrade, record a
dependent game as pending before selecting the new launcher. The first
window confirms the launcher and permits the game switch, including both
backups. Rolling back the launcher cancels the switch. The downloaded
game can stay on disk, so check the requirement again during offline
selection and against the running launcher at Play.

The shared [registry](../../include/mcr/app/enhancements.hpp) gives each
feature a stable key, user-facing name, description, default and optional
prerequisite. Definitions are checked at compile time. A single ordered pass
intersects requested and supported features with the resolved prerequisite.
Classic returns an empty set. The launcher shows the result from its known
keys and the installed list. The game calculates the result from its own
build and takes one snapshot at startup. Device absence never changes the
saved preferences.

A prerequisite is also a category in the launcher: `custom-modes` for everything
that adds something to play, `graphics` for the picture and `gamepad` for
controllers. Its options are shown while it is on. New features start on, so
without such a switch a player who wants the original modes would have to
switch off every later one. The graphics features and the World Tour were
released before their categories. Their definitions say so
(`older_than_dependency`), and a game without the category keeps them.

The launcher writes `enhancements.json` durably. Schema 1 accepts missing
fields, uses named keys and retains unknown feature choices on edits. Future
incompatible versions are read-only. Decode calibration and bindings with
bounds checks for each seat. Only controller preferences belong here.
Original key bindings and driver state stay in the selected game profile.

## Input and feedback

The [SDL service](../../src/platform/sdl_gamepads.cpp) owns handles and
produces standardized snapshots. SDL reports [sticks and triggers on
different ranges](https://wiki.libsdl.org/SDL3/SDL_GetGamepadAxis).
Normalize the negative and positive stick extrema separately and use the
unipolar trigger range. Keep calibration, action mapping, hysteresis and
seat ownership in [portable code](../../src/app/gamepad.cpp). A device
instance identifies a live connection. Persist a serial, path or
distinguishable occurrence with the device GUID instead. Two otherwise
identical pads without persistent hardware identities can still swap
across application launches. On race entry, focus return and reconnection,
each seat tracks the buttons and axes already held. A held control must
return to rest before the next activation. For this release check only,
allow at least 1% noise around calibrated center, even when a player has
set the deadzone to zero. Other controls remain available.
Menu navigation accepts one press across assigned seats per poll and
repeats only directional input after 350 ms, then every 85 ms.

[Human vehicle commands](../../include/mcr/app/player_vehicle_input.hpp)
enter the existing signed target path. It already implements smoothing,
wheel response, acceleration, braking and reversing. Treat equal trigger
pressures as neutral. Keep CPU decisions, 120 Hz integration, RNG and
vehicle parameters unchanged. See the
[driving measurements](../../analysis/evidence/MCRE-01-DRIVING.md).

LAN protocol 3 sends each driver's flags and two axes, quantized to
1/1024 by the sender and held for four ticks. Quantization happens *before*
submission, and every participant, the sender included, applies the
transmitted integers: replaying a local float privately would change the
next deterministic state. Each computer resolves its own drivers with the
offline rules and its own switches, so the steering and pedal features
decide what is sent, not what others apply. Keyboard commands are the exact
endpoints of protocol 2's digital mask. The handshake compares the exact
game version first, so peers never negotiate features or fall back to the
digital protocol. See the [protocol specification](../../formats/NATIVE-LAN.md).

The `classic-progress` key in a package's feature list is a launch
capability, not a player feature: it has no switch and only says that the
game accepts `--progress`. The 0.3.0 installer rewrites the installed
manifest without the feature list. Launcher 0.4.0 restores it once, under
the installation lock, from the retained package after checking the
recorded digest, and only when the manifest differs in nothing else.

[Haptics](../../src/app/haptics.cpp) read completed states and accepted
equipment changes. Each local car has its own observer, outside the
simulation, checkpoints and LAN state. Independent impact, boost, recoil
and tire pulses decay on fixed steps. Take the peak on each motor, limit
repeats and let a stronger impulse interrupt a lesser one. A short attack
also accommodates the on/off high motor in SDL's
[PS3 HIDAPI implementation](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_ps3.c).
The output adapter renews short [SDL rumble requests](https://wiki.libsdl.org/SDL3/SDL_RumbleGamepad)
and explicitly stops them on interruption. An unsupported output is silent.

## Graphics

MCRE-02 adds four features: `hd-rendering`, `widescreen`,
`enhanced-textures` and `texture-filtering`. The
[MCRE-02 plan](../MCRE-02-PLAN.md#architecture) lists the decisions. These
are the boundaries other work must keep:

- **A second renderer, not a changed one.** `src/hd` draws the state that the
  Classic renderer draws and never writes to it. The Classic renderer has no HD
  branch and stays the reference for comparisons with the original.
- **Fallback.** If it cannot start, or fails while drawing, the game logs
  `enhanced_graphics=off reason=...` and goes on with the Classic picture.
- **Artwork is a cache.** It is made on the player's computer, never shipped, and
  can be deleted at any time. A picture that is missing, damaged or made from
  other files is replaced by the original art.
- **The game makes it, the launcher starts it.** `--art` runs as its own process
  and reports JSON lines. The launcher shows no artwork controls for a game
  whose feature list lacks `enhanced-textures`.

## Adding another enhancement

1. Give the feature an enum value before `Feature::count` and one
   `feature_definitions` entry. Choose a stable, unique lowercase key.
   Place any prerequisite earlier. It is the category that shows the feature:
   a new mode or track depends on `custom_modes`. Keep existing keys stable across UI
   renames. Decide whether an existing Enhanced user should get it by default.
2. Register only capabilities the build implements. The build-info feature
   list and launcher switches come from these entries. Check availability
   with a package lacking the key and with a Classic-only package. Include
   a meaningful explanation for an unavailable or inactive feature.
3. The default switch persists by key. For a new parameter, define a
   bounded default in `EnhancementSettings`, extend the
   [schema reader and writer](../../src/app/enhancements.cpp), add an
   accessible control to the [launcher](../../src/launcher/ui/experience.cpp)
   and copy the effective value into the session snapshot. Bump the schema
   for incompatible changes. Preserve unrelated choices.
4. Consume the snapshot at the narrowest suitable boundary. Keep Classic's
   path intact. Hardware detection belongs in a platform service. Local
   effects observe simulation output. For gameplay changes, decide how LAN,
   CPU drivers, replays and progression behave before enabling the feature.
5. Extend the [resolution matrix](../../tests/app/enhancements_test.cpp),
   version and profile tests, and a focused behavior test. Run both CMake
   presets, the applicable [state comparisons](../QA-HARNESS.md), and the
   actual launcher with a new and an older installation. Record measured
   effects and limitations in the milestone report and update the
   [player guide](../ENHANCED.md).
