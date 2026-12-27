---
title: "Architecture and code map"
summary: "Find the owner of a menu action, session, simulation step, frame or test, and follow data across the application."
category: architecture
status: current
tags:
  - architecture
  - design
  - testing
---

# Architecture and code map

The executable owns a window and a profile. The menu chooses a race,
a session carries state between races, and the simulation advances one
tick at a time. Renderers and audio consume the resulting state.
For fidelity and open work see the [handoff](HANDOFF.md),
[function map](FUNCTION_MAP.md) and [deviations](DEVIATIONS.md).

## Where to change something

| Task | Start here | Relevant checks |
| --- | --- | --- |
| Add a control or adjust focus | [Control definitions](../src/app/frontend/controls.cpp), [focus](../src/app/frontend/focus.cpp), [input](../src/app/frontend/input.cpp) | [Controls](../tests/app/frontend_controls_test.cpp), [navigation](../tests/app/navigation/) |
| Change a menu transition | [Action dispatch](../src/app/frontend_navigation.cpp) and the matching `*_actions.cpp` in [frontend](../src/app/frontend/) | [Navigation cases](../tests/app/navigation/), [transition coverage](FRONTEND-TRANSITION-COVERAGE.md) |
| Draw a screen or modal | [Screen dispatch](../src/app/frontend_compose.cpp), [screen functions](../src/app/frontend/screens/), [canvas](../include/mcr/render/frontend_canvas.hpp) | [Composition](../tests/app/frontend_compose_test.cpp) |
| Change a saved field | [Menu state](../include/mcr/app/frontend_state.hpp), [profile adapter](../src/app/frontend_profile.cpp), [binary layout](../src/formats/asphalt_duell_profile.cpp) | [Profile round trips](../tests/app/frontend_profile_test.cpp), [format tests](../tests/formats/) |
| Change the World Tour, or add a league | [Leagues, worlds and rewards](../src/app/world_tour/content.cpp), [rules](../src/app/world_tour/campaign.cpp), [opponents](../src/app/world_tour/opponents.cpp), [save](../src/app/world_tour/save.cpp), [menus](../src/app/frontend/tour_actions.cpp), [screens](../src/app/frontend/screens/tour.cpp), [scenery](../tools/tour_art/README.md) | `world-tour-*`, [balance lab](../tools/world_tour_lab.cpp), [decisions](decisions/0009-WORLD-TOUR.md) |
| Add a mode to Single Player | [Modes and layout](../include/mcr/app/mode_menu.hpp), [choices](../src/app/frontend/setup_actions.cpp), [screen](../src/app/frontend/screens/modes.cpp) | `world-tour-screens`, [decision](decisions/0009-WORLD-TOUR.md#the-way-in-single-player) |
| Add or change a track of the Experimental League | [Track studio](TRACK-STUDIO.md), [package and records](../src/app/experimental_league.cpp), [menu](../src/app/frontend/race_actions.cpp), [screen](../src/app/frontend/screens/setup.cpp), [surfaces](../include/mcr/simulation/original_physics.hpp), [seams](../src/simulation/time_trial_session.cpp) | `experimental-league`, `league-extensions`, `track-studio`, [all tracks](QA-HARNESS.md#experimental-league), [decisions](decisions/0010-EXPERIMENTAL-LEAGUE.md) |
| Add or change a statistic | [Numbers and joining](../include/mcr/app/driver_stats.hpp), [rules for a tick](../src/app/driver_recorder.cpp), [money and campaigns](../src/app/stats_keeper.cpp), [save](../src/app/driver_stats_store.cpp), [pages](../src/app/frontend/screens/stats.cpp) | `stats-*`, [reference](DRIVER-STATISTICS-REFERENCE.md), [decisions](decisions/0008-DRIVER-STATISTICS.md) |
| Change or add the project's own art | [Asset packages](../assets/README.md), [what a game accepts](../src/app/asset_package.cpp), [the Tour's reader](../src/app/tour_art.cpp) | `asset-package`, `launcher-assets`, [decisions](decisions/0007-ASSET-PACKAGES.md) |
| Pass settings or publish results | [Session contract](../include/mcr/app/race_session.hpp), [session implementation](../src/app/race_session.cpp), [options](../src/app/race/options.cpp) | [Session round trips](../tests/app/race_session_test.cpp), [menu and CLI options](../tests/app/race_options_test.cpp) |
| Change tick order, input or restart | [Drive loop](../src/app/drive/loop.cpp), [events](../src/app/drive/events.cpp), [replay](../src/app/drive/replay.cpp) | [Native loop](../tests/app/native_drive_loop_test.cpp), [simulation tests](../tests/simulation/) |
| Investigate a CPU command or race result | [Grid coordinator](../src/simulation/race_driver.cpp), [CPU driver](../src/simulation/cpu_driver.cpp), [awards](../src/simulation/versus_results.cpp) | [Versus tests](../tests/versus/), [same-seed comparisons](QA-HARNESS.md#same-seed-versus-comparisons) |
| Check a collision or motion calculation | [Motion](../src/simulation/original_physics.cpp), [course and contact](../src/simulation/physics/), [vehicle pairs](../src/simulation/vehicle_collision.cpp) | [Physics tests](../tests/simulation/original_physics_test.cpp), [state oracle](QA-HARNESS.md#differential-state-oracle) |
| Locate a sprite, layer or draw order | [Frame preparation](../src/app/race/scene/frame.cpp), [compositor](../src/app/race/scene/compositor.cpp), [scanline pass](../src/render/native/scanline_pass.cpp) | [Rendering tests](../tests/render/), [comparison rules](COMPARISON.md) |
| Change the race HUD | [Preparation](../src/app/race/scene/hud.cpp), [drawing](../src/app/race/scene/hud_frame.cpp) | [Deferred Versus drawing](../tests/app/native_race_hud_test.cpp), [layout](../tests/render/time_trial_hud_test.cpp) |
| Change when a shortcut is called illegal | [Rule](../src/app/shortcut_warning.cpp), [letters](../src/render/shortcut_banner.cpp) | `shortcut-*` tests, [real cars](SHORTCUT-WARNING.md#checks) |
| Trace a LAN update or a stalled peer | [Session](../include/mcr/lan/session.hpp), [endpoint](../src/platform/lan_endpoint.cpp), [race loop](../src/app/drive/lan.cpp) | [Protocol and process tests](../tests/lan/), [application matrix](QA-HARNESS.md#native-lan-checks) |
| Change simulation arithmetic (sin, atan2, sqrt, extended precision) | [Deterministic math](../include/mcr/simulation/deterministic_math.hpp), [extended type](../include/mcr/simulation/extended.hpp), [float environment](../include/mcr/simulation/float_environment.hpp) | `deterministic-math`, `extended`, `lan-rollback`, `simulation-math-imports`, [cross-build equality](QA-HARNESS.md#windows-peers-under-wine-mcr-18) |
| Build a player package or publish a release | [packaging/package.sh](../packaging/package.sh), [mcr_release](../tools/release.cpp) | [Release guide](RELEASING.md) |
| Change installation, repair or updates | [Model](../src/launcher/model.cpp) and the part it calls in [src/launcher](../src/launcher/) | [Launcher tests](../tests/launcher/), [packaged end-to-end check](QA-HARNESS.md#packaged-launcher-checks) |
| Change the launcher's look or a page | [Pages](../src/launcher/ui/pages.cpp), [controls and colors](../src/launcher/ui/theme.cpp) | `launcher-window`, `MCR_UI_TRACE` |
| Change the window, scaling or a display option | [Display settings](../include/mcr/app/display_settings.hpp), [placement](../include/mcr/render/presentation.hpp), [window](../src/app/frontend/screen.cpp) | `display-settings`, `presentation`, `native-renderer-smoke` |
| Find which file a resource comes from | [Data resolver](../src/app/game_data.cpp), `mini-car-racing --check-data` | [Resolver tests](../tests/app/game_data_test.cpp) |
| Follow a sound | [Race audio](../src/app/race/audio.cpp), [mixer](../src/audio/audio_mixer.cpp), [SDL output](../src/platform/sdl_audio_backend.cpp) | [Audio tests](../tests/audio/) |

## Follow a race

```text
mini-car-racing                           mcr_race_viewer
  native_frontend.cpp                       native_race_viewer_entry.cpp
  Menu → RaceSession::prepare               parse_options
  run_frontend_race → frontend_options           │
                    └───────────┬────────────────┘
                             Viewer
                         ┌──────┴──────┐
                     inspection    run_drive
                                       │
                               OriginalDrive
                                       │
                         DriveLoop → simulation
                              │          │
                              └─ callbacks
                                  │
                              DriveScene → NativeRenderer
```

### Menu and race lifetime

1. [main.cpp](../src/app/main.cpp) resolves paths. The
   [native frontend](../src/app/native_frontend.cpp) owns the profile,
   `FrontendNavigationState`, `RaceSession`, decoded menu media and SDL
   window across visits. The application creates the SDL renderer while that
   window is hidden and retains it across all menu visits and race GL contexts.
   A [Menu](../src/app/frontend/menu.cpp) owns its screen textures and state
   for one visit.
2. [Events](../src/app/frontend/events.cpp) translate an input into an
   [action](../include/mcr/app/frontend_navigation.hpp). Navigation updates
   [menu state](../include/mcr/app/frontend_state.hpp) and returns a transition
   with an effect. Accepting single-human Versus options calls `begin_versus`
   before vehicle purchase.
   This is where the roster and initial gameplay RNG state enter the session.
3. [play_race](../src/app/frontend/race.cpp) calls `prepare` to freeze the
   course, model, paint, options and bindings in a `RaceLaunch`. Its
   `FrontendRaceRecord` carries mode-specific data in both directions.
   The [viewer entry points](../src/app/native_race_viewer.cpp) share one
   runner. Menu launches are typed. Diagnostic flags stay in the CLI parser.
4. [Viewer](../src/app/race/viewer.hpp) owns the DAT reader, loaded
   resources, playback data, renderer and audio for a race. Decoded views
   borrow the corresponding [asset buffers](../src/app/race/assets/).
   Keep those buffers alive until every consumer is done.
5. On return, `complete` consumes the launch even on cancel or window close.
   It restores Versus state, applies the appropriate menu transition and
   reports whether to persist the profile. A finished Time Trial attempt
   can improve a record before a later attempt is cancelled.

[ChampionshipSession](../src/app/championship_session.cpp) owns the eight
participants across races. `RaceSession::prepare` stages the active roster
in the race record and maps each local driver's controls to a stable row.
The session keeps the last committed state until the launch returns. A
failed launch returns to the initiating screen without committing CPU
purchases, RNG draws or awards. Each launch can publish its results once.
[RaceDrivers](../src/simulation/race_driver.cpp) runs the shared Versus and
Championship grid. Both use the same `VersusResults` award calculation and
next-grid carry path, keeping per-race accounting in one implementation. The
[ledger](../include/mcr/simulation/championship_rewards.hpp) and
[qualification](../include/mcr/simulation/championship_progress.hpp) run
without SDL or profile I/O. Rating acknowledgement stages an eligible Single
Player promotion through the [profile adapter](../src/app/frontend_profile.cpp).
[Viewport layout](../include/mcr/app/championship_viewports.hpp) maps seats
to cameras and HUDs. The simulation advances once for the whole grid.

### Tick and frame lifetime

[run_drive](../src/app/race/loop.cpp) prepares the scene and chooses the
original drive adapter or the legacy diagnostic loop.
[OriginalDrive](../src/app/race/callbacks/original.hpp) connects pause,
finish, audio, capture and presentation callbacks to the
[public drive API](../include/mcr/app/native_original_drive_loop.hpp).

- [DriveLoop](../src/app/drive/loop.cpp) polls events, samples live
  controls, advances the fixed clock and runs zero or more 120 Hz updates
  before drawing. [Scripted input](../src/app/drive/script.cpp) and replay
  are indexed by tick. A capture, scripted pause or finish can end a batch
  early. The capture reads the rendered frame before the pause event.
- [Runtime](../src/app/drive/runtime.hpp) borrows the loop's context,
  options and callbacks. It holds the local car, controls, skid marks and
  visual effects. [Time Trial](../src/app/drive/time_trial.cpp) keeps its
  playback HUD copy separate from the replayed vehicle. [Fun](../src/app/drive/fun_step.cpp)
  and [Versus](../src/app/drive/versus.cpp) coordinate their own participants.
- Single-car physics runs motion then contact. Multi-car paths can insert
  a pair pass between those phases. [Vehicle setup](../src/simulation/physics/vehicle.cpp),
  [course queries](../src/simulation/physics/course.cpp),
  [contact](../src/simulation/physics/contact.cpp) and
  [effects](../src/simulation/physics/effects.cpp) share the public
  [vehicle types](../include/mcr/simulation/original_physics.hpp).
  Preserve arithmetic widths, spill points and RNG order.
- [Process RNGs](../src/app/race/random.cpp) outlive an individual viewer.
  Fun gameplay and cosmetic draws use separate streams. Versus retains
  its roster, grid, points and object RNG across the menu boundary.
- [Step callbacks](../src/app/race/callbacks/) consume emissions even when
  a batch draws only once. [Scene preparation](../src/app/race/scene/)
  projects the world and builds the presentation state.
  [NativeRenderer](../src/render/native_renderer.cpp) owns the OpenGL context.
  Its [private implementation](../src/render/native/) handles uploads,
  ordered scanline drawing, per-face rasterization and overlays.
- Time Trial draws its HUD immediately. Versus queues a
  [HudFrame](../src/app/race/scene/hud_frame.hpp) to draw after the sorted
  scene. The temporary compositor has already returned at that point.
  Each frame owns the rank, sprite copies and projected markers.
  [DriveScene](../src/app/race/scene/drive.cpp) keeps the shared HUD data
  alive and clears the queued draw before destroying it.

### LAN session lifetime

The [frontend network adapter](../src/app/frontend/network.cpp) owns
one portable session and a nonblocking endpoint. It opens sockets
on TCP/IP entry. Both the menu loop and the race loop service that
same endpoint. The [shared endpoint](../src/platform/lan_endpoint.cpp)
uses the interface chosen in the browser. Its socket primitives are
[POSIX](../src/platform/lan_posix.cpp) on Linux and
[Winsock](../src/platform/lan_winsock.cpp) on Windows. Discovery, stream framing,
version checks and the authority's menu commands have independent
[headless tests](../tests/lan/). The [session](../src/lan/session.cpp)
has no clock source, SDL dependency or sockets of its own.

The [navigation adapter](../src/app/frontend/lan_actions.cpp) translates
the session view into screens, menu actions into requests and driver
IDs into local profile slots. [Race preparation](../src/app/lan_race.cpp)
freezes the accepted roster. The [network race](../src/app/frontend/network_race.cpp)
uses a provisional copy of the continuing series. It compares setup
before the countdown, [four-tick command groups](../src/lan/lockstep.cpp)
while racing and a settlement receipt before publishing a new account
or grid. [Checkpoints](../src/lan/checkpoint.cpp) name the shared fields
in order. The camera, audio output and profile slots remain private.
A cancelled race discards the provisional copy.

During a race a [second thread](../src/app/drive/lan.cpp) carries messages and,
on the host, advances the session's race clock, so a stalled window cannot stop
the other players. The session is shared under `LanDrive::access`; the race
itself belongs to the window thread. A guest without windows continues on a
[copy of the race](../src/app/drive/lan_forecast.hpp). `resume_from` adopts the
confirmed state; members that point into their own race use
[Binding and Wired](../include/mcr/simulation/binding.hpp) so that the copy
keeps its own wiring. See the
[wire contract](../formats/NATIVE-LAN.md) for timeouts and phase changes.

### Picture and window

Three sizes stay separate ([presentation.hpp](../include/mcr/render/presentation.hpp)):

- **Logical:** 640x480. Menus, HUD, pointer positions and the race's 640x460
  view with its 20-pixel strip are laid out here.
- **Internal:** what is actually rendered. Today it always equals the logical
  size. The GL race draws into a framebuffer of this size.
- **Output:** where the finished picture goes in the window. `place_picture`
  computes it once for SDL and for GL; its inverse maps the pointer.

A later high-resolution world pass would raise only the internal size. Layout,
input and framing do not depend on it, which `presentation` and
`native-renderer-smoke` check with differing extents.

### Alternate artwork

Menu scenes pass through [resolve_visual](../include/mcr/render/visual_source.hpp).
The game supplies no `VisualSource`, so it always draws the original pixels. A
source can offer a picture of any density with the same shape; it is brought to
the original's size and is ignored when it is damaged, was made from other
bytes, or has another shape. The `visual-source` test does this with a synthetic
provider.

The boundary covers drawing only. Physics, collision, navigation, LAN content
checks and replays read the DAT themselves. More consumers should be added one
at a time, when something exists that would supply them.

**How a local art processor could work later.** It would be one more component
package beside the game and the launcher (`processor/VERSION/`), with the same
manifest, signature and trial rules, so it can be updated, rolled back and
removed on its own. The launcher would start it as a separate low-priority
process that reads `data/original`, and cancel it by ending it. It would write
to a per-user folder keyed by the SHA-256 of the original entry, the entry
number, the algorithm and its version, its parameters, the output size and the
pixel format. Each result is written under a temporary name and renamed with
its own digest, so an interrupted run leaves nothing that is believed. A
`VisualSource` in the game would look up that key. Turning it off, or deleting
the folder, brings the original pixels back. It never writes to the originals,
and changing the window size never starts it. Anything that altered
gameplay would be a different matter with its own LAN compatibility rule.

### Launcher

The launcher, the start program and the game are separate programs that share
`mcr_core`. [ADR-0004](decisions/0004-LAUNCHER.md) gives the reasons and
[LAUNCHER.md](LAUNCHER.md) the behavior.

```text
MiniCarRacing (start program, or setup program with packages appended)
  └─ launcher/VERSION/mini-car-racing-launcher
       ui/pages.cpp ── draws, calls ──> Model ─┬─ setup, originals, installation
                                               ├─ updater ─ trust, http, package
                                               └─ session ─ starts ─> game/VERSION/mini-car-racing
```

The game tells the launcher through `--ready-signal FILE` that its first
picture is on screen. Started directly, it needs neither.

## Build boundaries

[CMakeLists.txt](../CMakeLists.txt) selects targets. The included files keep
executable locations and CTest working directories at the build root.

| Registration | Responsibility |
| --- | --- |
| [Portable.cmake](../cmake/Portable.cmake) | `mcr_core` provides formats, audio logic and menu state. `mcr_vehicle_simulation` provides race rules. `mcr_race_session`, `mcr_race_options`, `mcr_frontend_compose` and `mcr_vehicle_render_data` also build without SDL or OpenGL. `mcr_race_read_ahead` reads the enhanced pictures of the next race in the background while a menu is open. |
| [Native.cmake](../cmake/Native.cmake) | `MCR_BUILD_VIEWER` adds SDL3, OpenGL, device adapters, the native frontend and viewers. |
| [Tools.cmake](../cmake/Tools.cmake) | CLI, replay, inspection and comparison producers. |
| [Tests.cmake](../cmake/Tests.cmake) | C++ test targets and registrations. The `mcr_unit_test` helper covers the conventional one-source case. |
| [AssetBinaries.cmake](../cmake/AssetBinaries.cmake) and [AssetTests.cmake](../cmake/AssetTests.cmake) | Local asset executables, fixture checks and skip rules. |
| [PythonTests.cmake](../cmake/PythonTests.cmake) and [OracleTests.cmake](../cmake/OracleTests.cmake) | Python checks, synthetic comparisons and private reference cases. |

Use `include/mcr/` for shared interfaces. Keep implementation-only headers
beside the sources that use them. The portable game logic receives data
from the caller and requires no window, file access or audio device.

## Focused tests

After building both [presets](HANDOFF.md#verify-a-change), use these
asset-free checks while editing. Run full suites for a handoff.

```sh
ctest --preset core --no-tests=error --output-on-failure \
  -R '^(frontend-(controls|navigation|compose|profile)|race-(session|options))$'
ctest --preset dev --no-tests=error --output-on-failure -R '^native-(drive-loop|race-hud)$'
ctest --preset core --no-tests=error --output-on-failure -R '^versus-seed-regression$'
```

The SDL dummy driver test exercises the public loop with a synthetic world,
a second binding, captures, restart and cancel. The HUD test draws the
same queued frame over two backgrounds after preparation returns. The
[transition dumper](../tools/frontend_edge_dump.cpp) and CTest share
[navigation cases](../tests/app/navigation/). Regenerate the tracked report
after changing the model or coverage with
`python3 analysis/scripts/mcr_frontend_transition_coverage.py --dumper build/dev/mcr_frontend_edge_dump`.

For history see the [earlier architecture assessment](ARCHITECTURE-HISTORY.md).
The [workflow](WORKFLOW.md) explains how to update the
[preservation audit](PRESERVATION-AUDIT.md) when paths or judgments change.
