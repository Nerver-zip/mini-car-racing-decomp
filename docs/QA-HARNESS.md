---
title: "Original vs Native Differential QA Harness"
summary: "Architecture, PE32 dinput.dll shim design, 120 Hz telemetry/frame capture, batch scenarios, interactive agent play, and fast cached comparison workflow."
category: guide
status: current
tags:
  - qa-harness
  - workflow
  - runtime
  - native-viewer
---

# Original vs Native differential QA harness

The differential QA harness lets engineers and local agents run reproducible
120 Hz driving scenarios or interactive chunked play sessions in canonical
`AsphaltDuell.exe` inside the isolated Wine/Xvfb runner, then compare every
tick and pre-HUD frame against native `mcr_race_viewer`.

## Paired original LAN observations

Only use these commands for an authorized observation of the canonical
read-only disc. Follow the [isolation procedure](WORKFLOW.md) and see
[network evidence](../analysis/evidence/MCR-16-NETWORK.md). The
controller runs the dedicated DirectPlay smoke test first. One bounded
runner hosts two Wine servers on private loopback and a private Xvfb.
It rejects the host display and the offline shim configuration.
The test needs the ordinary headless prerequisites, Wine development
tools, Pillow and the [shim toolchain](#components) for input recording.

```bash
python3 -m analysis.qa_harness.lan_original lobby
python3 -m analysis.qa_harness.lan_original kick
python3 -m analysis.qa_harness.lan_original versus
python3 -m analysis.qa_harness.lan_original versus --capture inputs
cmake --build --preset core --target mcr_versus_tracks
python3 -m analysis.qa_harness.lan_original finish --capture inputs
python3 -m analysis.qa_harness.lan_original mixed --capture inputs
python3 -m analysis.qa_harness.lan_original seats --seats 21 --capture inputs
python3 -m analysis.qa_harness.lan_original seats --seats 44 --capture inputs
python3 -m analysis.qa_harness.lan_original withdraw --capture inputs
python3 -m analysis.qa_harness.lan_original death --capture inputs
python3 -m analysis.qa_harness.lan_original capture --capture inputs
python3 -m analysis.qa_harness.lan_original keep --capture inputs
cmake --build --preset core --target mcr_course_graph
python3 -m analysis.qa_harness.lan_original death --capture objectives
python3 -m analysis.qa_harness.lan_original capture --capture objectives
python3 -m analysis.qa_harness.lan_original keep --capture objectives
# Also capture per-seat command delivery for turning and off-road replays.
python3 -m analysis.qa_harness.lan_original capture --capture delivery
python3 -m analysis.qa_harness.lan_original keep --capture delivery
python3 -m analysis.qa_harness.lan_original championship --capture inputs
python3 -m analysis.qa_harness.lan_original league --capture inputs
python3 -m analysis.qa_harness.lan_ticks "$run"
python3 -m analysis.qa_harness.lan_ticks "$run" --repeat "$repeat"
```

Select the printed directory for each run. The default disc is
`/mnt/asphalt`. The lobby path accepts `--seats 21` for two host seats
and one guest seat. The `seats` route takes that arrangement through
a full Versus grid and tests one local surrender, continued split views,
the second driver's garage message and rematch. With `--seats 44`,
it checks both four-way views, all eight individual Surrender actions,
both end panels, Start for each local driver and host quit in a rematch.
The `versus` and
`finish` commands use one seat per peer.
`--split-displays` gives the guest a second private Xvfb (`:98`, its
own cookie, same options) inside the same sandbox. Use it when both games
must stay active at once, as on two machines: the original stops its
menu loop when its desktop loses focus, so on one shared display only
the raised peer advances. A raised window that does not repaint also
keeps the other peer's pixels, so its screenshots can show the other
game's screens
([host elimination](../analysis/evidence/MCR-16-NETWORK.md#host-fails-to-qualify)).
Two games on llvmpipe can starve each other's DirectPlay keepalive, so
split mode limits each Mesa pool to two threads.
Masks recorded on one display can include a pointer hover from the other
peer's click; `resume` moves the host pointer to reproduce it.
Screens mode uses the original input library. Inputs mode replaces
DirectInput in disposable copies, verifies three relative call targets,
supplies keyboard input per peer and records successful loop visits.
Clocks remain live. Screen grabs, keyboard delivery, file writes and
the input library can perturb timing. No operator writes to simulated
state are allowed in this paired route. Both games must disappear after
the Main Quit inputs. Then the driver stops residual Wine processes.
Use `games-exited`, `result.txt` and `pair.json` together.

The finish pilot derives waypoints from a native solo A1 run. Each pilot
reads only its own observations, identifies the driven row using staggered
starts, and sends accelerator and steering keys. The private
`pilot.jsonl` and requested masks record the actual inputs. This is a
feedback test. Different runs can start at different positions and
sample the same requested keys at different times.

The LNP3 observer records an initial coordinator step and every following
step at the network-loop call sites, in fixed-width little-endian words.
See [reader](../analysis/qa_harness/lan_ticks.py) and
[observer](../analysis/qa_harness/shim/qa_lan.h). By default the command
checks the **complete first race** and requires evidence of the following
launch. The intentionally interrupted second race can have unequal
lengths, which fail a complete comparison. Local wall time, key polls,
requested keys and failed queue polls stay outside the shared comparison.
A different repeat seed is reported as a difference. Do not infer exact
repeatability from agreement between peers in one run.

For the three Fun routes, `inputs` runs the one-minute match and
`objectives` runs a score-limited match with a pair of feedback drivers.
The Deathmatch driver buys five charges, backs up and turns towards the
second car. Shots can miss. The flag drivers use the first arena's
course graph and the observed flag position. Keep awards a point for
each completed hold interval. The lowest selectable limit means ten
Keep points and one point in either other mode. An unsuccessful pilot,
timeout or missed end panel counts as incomplete. Never splice runs.

With `objectives`, check both files for each peer. The second stream
starts with LNF2. It has eleven little-endian 32-bit words per LNP3
sample, in order of round, tick, variant, score limit, duration,
remaining time, owner (all bits set for nobody), three float coordinate
words, then the active Keep counter. Deathmatch positions and an
inactive counter are canonical zero. The reader checks every timestamp,
all three coordinates (also while carried), bounds on ownership, row
count and inactive fields. See [scope and reference instructions](../analysis/evidence/MCR-16-NETWORK.md#fun-objectives-and-the-runout-boundary).

The optional `delivery` observer includes the same LNP3 and LNF2
records plus `delivery.bin`. This file starts with LND1. Each four-tick
window contributes four little-endian 32-bit words giving the round,
window start tick, delivered-seat bits and retired-seat bits. The
observer reads only the presence, tag and sentinel tests on the group
returned at RVA `480ea`. It writes the masks after the caller releases
the queue lock. The reader rejects missing, extra or overlapping masks.
Keep each independent repeat on the same observer. LNP3 alone cannot
distinguish an unchanged target from a missing control update in a
nonempty group. A missing row and a zero key mask have different
effects on a sliding car. See [the original queue](../analysis/evidence/MCR-16-NETWORK.md#per-seat-delivery).

## Native LAN checks

The portable session, discovery directory, byte fixtures, menu actions,
synthetic circuit, nonblocking endpoints and process tests are in the
normal Linux core suite. The endpoint and process tests use ephemeral
ports and loopback. A separate opt-in run exercises broadcast across
two isolated namespaces. This uses unprivileged user namespaces,
`unshare`, `nsenter`, `setpriv`, iproute2 and the Linux netem qdisc.
Both applications drop capabilities. The temporary interfaces have
only connected routes. This path cannot run Wine.

```sh
cmake --preset core && cmake --build --preset core
ctest --preset core -R '^lan-' --output-on-failure
python3 -m analysis.qa_harness.lan_network build/core/mcr_lan_peer --degraded
cmake --preset release && cmake --build --preset release --target mini-car-racing
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case lobby
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case shop --network lan --seats 21
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case versus --offline
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case versus --network lan --swap --degraded
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case grid --network lan --seats 44
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case grid --seats 212 --course 1 --computers 3
```

Window tests require the local assets, Pillow, Xvfb, Xauthority, XTEST
and software GL used in the [Championship checks](../analysis/evidence/MCR-15-SMOKE.md).
Each digit of `--seats` is a computer's local driver count, host first.
Three machines use private loopback. On a virtual LAN, `--swap` reverses
the endpoints. `--degraded` applies 6 ± 1 ms delay, 0.25% loss, 0.5%
duplication and 3% reordering in **each** direction, with seeds 610 and
611. These settings are link impairments. TCP can hide duplication and
reordering from the game. Use `--guest-exe` for a second compiler build.

Each window gets a separate private X server and profile containing
unrelated solo saves. The worker checks the mapped window and keyboard
focus before sending input. `versus` uses independent feedback drivers
for the first race. The rematch and `grid` use physical key combinations
and check their delivery by seat, followed by Escape from each side,
chat, Ready, retirements and settlement. `--offline` then launches
Time Trial and returns to Main in the same window. An unsuccessful run
retains its logs under `analysis/raw/mcr16/native` but has no PASS
manifest. The manifest hashes the input, media, executables and journals.

`--statistics` runs Enhanced with the [Driver Statistics](DRIVER-STATISTICS-REFERENCE.md) and
without the enhanced picture, which software graphics draw too slowly for the time limits. It prints and records
what each computer counted for its own drivers.

For a controller on the Linux host, build the
[SDL virtual gamepad](MCRE-01-REPORT.md#reproducing-the-checks) and run
the grid test with the same partial stick and trigger inputs online and
offline. The first host seat uses the pad, the other seats use the keyboard.
With `--host-analog on` (the default) the test requires partial analog
commands in 1/1024 steps for the pad seat, with the same values in both
peers' consumed windows, and exact digital commands for keyboard seats. With
`--host-analog off` the host's analog switches are off and the pad seat must
send exact endpoints. The host's subsequent Time Trial must again show
fractional steering and throttle (or digital ones when off). The guest can
also be a [Windows build under Wine](#windows-peers-under-wine-mcr-18).

```sh
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case grid --seats 21 \
  --computers 5 --offline --host-gamepad analysis/raw/mcre-01/virtual-gamepad.so
python3 -m analysis.qa_harness.lan_application --case grid --seats 21 \
  --host-gamepad analysis/raw/mcre-01/virtual-gamepad.so --host-analog off
```

`--case release --guest-exe OTHER` joins a session from a build of the same
protocol but another game version (for example
`cmake --preset release -B build/v041 -DMCR_GAME_VERSION=0.4.1`). The guest
must return to the browser with "The other computer runs a different game
version." and never reach the lobby. `--case incompatible` does the same with
a build of another protocol, which the browser refuses before Join.

Run the complete native matrix by group. `--list` prints each command,
`--only` selects individual diagnosis rows. A filtered run cannot cover
the group. Inspect the printed directory's `suite.json` and per-row logs.

```sh
python3 -m analysis.qa_harness.lan_suite versus
python3 -m analysis.qa_harness.lan_suite seats
python3 -m analysis.qa_harness.lan_suite admission
python3 -m analysis.qa_harness.lan_suite recovery
cmake --build --preset release --target mcr_course_graph
python3 -m analysis.qa_harness.lan_suite fun
python3 -m analysis.qa_harness.lan_suite faults
```

For Versus the supervisor additionally recomputes the earnings from
finish order, money, destruction and lap-pass counters. It compares
the new balances and cumulative points with every results screen's
session trace. The `S` record gives the assigned starting slots.
`E` gives the model half extent. `B` records each car's origin and
forward vector before the initialization step can snap the yaw.
The rematch gate checks each place assignment and reconstructs both
course coordinates exactly when the same course repeats.

The recovery group interrupts either peer at the lobby, garage, load,
race and vote barriers. It uses the real exit prompts or a private
window close request, SIGKILL or SIGSTOP. It also exercises a host Kick
from the lobby and race. To hit the two short barriers reproducibly,
only the test target delays its load or vote by three seconds. No
session state is written. Check the reason, dropped rows, whether a
receipt exists, rehost on the surviving window and a new handshake.
The resumed race after a dropped guest must settle. A failed barrier
must leave all accounts uncommitted. Timing limits below apply to
the live races, independently of these fault injections.

The Fun group drives both limit types on each route with live keys.
It checks a second match, a split view and a carrier surrender followed
by a new scorer. The arena `U` record after each `G` gives the tick,
gameplay RNG, remaining time, limit, carrier (255 if absent), Keep
counter, ground presence and three position words. The referee checks
each participant's place, eliminations, self-destructions, score,
cumulative points and balance. Journal samples include initialization
and runout, including the last step before Results. The scripted drivers
steer in real time, so a match can end without a point. The suite plays
such a match again, at most twice, and lists it under `unscored`.

The Championship group plays A1 and A2 with live keys on one, two
and three machines, including four seats on each of two machines, and
a ten-race league that both machines lose. It checks the CPU grid,
shopping and upgrades, per-seat balances and points on every results
screen, the agreed ledger in the `Y` and `Z` records, Game Over and
the return to Main. Longer routes replay a pinned headless pilot
journal through both applications. Generate a journal with
`--retire-slot N` to surrender participant N after its first lap in
each race of league A:

```sh
python3 -m analysis.qa_harness.lan_suite championship
cmake --build --preset core --target mcr_versus_tracks
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --local-season 2 \
  --lan-pilot --max-ticks 60000 --record-season "$season"           # 0b370ab1…
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --local-season 2 \
  --lan-pilot --max-ticks 60000 --retire-slot 1 --record-season "$guest_out"  # ac9259df…
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --local-season 3 \
  --lan-pilot --max-ticks 60000 --retire-slot 0 --record-season "$host_split"  # d7f5a702…
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --local-season 2 \
  --lan-pilot --max-ticks 60000 --retire-slot 0 --record-season "$host_out"  # d0cc408f…
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case promotion --fast --reference "$guest_out" --network lan
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case promotion --fast --seats 21 --reference "$host_split"
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case promotion --host-out --fast --reference "$host_out" --network lan
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case season --fast --reference "$season" --network lan
```

`promotion` runs twelve races. In 1+1 the guest's only driver fails
league A: its window must show Results, Rating and Game Over, reach
Main with no socket, and the host must continue alone into league B
with a CPU in that row. In 2+1 the host keeps its second driver and
both machines continue. With `--host-out` (1+1, ten races) the host's
only driver fails league A. Both windows wait on Overall Rating; the
host's OK must put both on Game Over naming the host's driver, with no
notice on the guest. The guest's own OK must bring it to Main with no
notice while the host stays on Game Over; the host's OK must then bring
it to Main with no notice, and neither peer may keep a socket. `season` plays all 80 races to the ending
on both machines. Every race compares the classified journal round
with the peers' journals: course, roster, accounts, ticks,
awards and cumulative rating.

For a **separate** strict comparison use one completed, verified original
`finish`, `death`, `capture`, `keep`, `championship` or `league` directory. This replays delivered commands. It cannot replace
the independent keyboard test.

```sh
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case replay --reference "$run" --fast
python3 -m analysis.qa_harness.lan_differential "$run" "$native"
```

Set `native` to the printed native application directory. See the
[projection boundary](../analysis/evidence/MCR-16-NETWORK.md#versus-replay-and-quarter-turn-velocity).
The comparison reports per-field mismatches, first unequal bits and
maximum absolute errors. Results and rating masks check bright pixels in
the row areas. They cannot establish full-screen equivalence. A matching
MCRJ3 journal (MCRJ2 with protocol 3, MCRJ1 before) requires the same ordered state
and awards on all native peers. It records local input offers, consumed
windows with each row's flags, steering and throttle, shared state,
contacts, per-tick checkpoints and final receipts. Input times and
render counts remain local. Truncated rows, missing windows, unowned
commands and duplicate awards fail the reader.

### Interrupted computers and links

`--case faults` plays one live race on A1 while one computer misbehaves:

```sh
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case faults --host-faults all --fps 60
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case faults --guest-faults all --fps 60 \
  --network lan --degraded
python3 -m analysis.qa_harness.lan_faults RUN_DIRECTORY    # print a run again
```

`all` is the schedule in [lan_faults.py](../analysis/qa_harness/lan_faults.py):
a stopped window, slow pictures, no input, a stopped network thread, a cut
link, and the whole program stopped for one and for three seconds. A list
such as `window@700:1000,slow@1100:3000:120` selects others; the syntax is in
[lan_probe.hpp](../src/app/drive/lan_probe.hpp). The report has one row per
interruption and player. The run fails when the healthy computer exceeds a
limit in `lan_faults.py`, or when the two journals differ in any confirmed
tick, award or account. `--observe` prints the exceeded limits without
failing, for example to measure an older build given with `--exe`.

The harness can run one peer on a second Linux computer over SSH, on a private
display there. It copies itself, the game and the local game data to
`~/.cache/mcr-lan-peer` on that computer. `--remote-peer` chooses who hosts.
`--cable` links the two through a [private LAN](../analysis/qa_harness/lan_cable.py)
between two addresses. Leave it out to use the real LAN when no firewall is in
the way.

```sh
python3 -m analysis.qa_harness.lan_application --case versus \
  --remote SSH_HOST --remote-peer host --cable MY_ADDRESS ITS_ADDRESS
python3 -m analysis.qa_harness.lan_application --case faults --host-faults all --fps 60 \
  --remote SSH_HOST --remote-peer host --cable MY_ADDRESS ITS_ADDRESS
```

By hand on two physical computers, start the game on each with
`MCR_LAN_JOURNAL=race.txt MCR_LAN_TIMING=timing.txt`, optionally with
`MCR_LAN_FAULTS` on one of them, and race. Copy both journals to one computer
and compare them. The first difference is reported with its tick:

```sh
python3 -m analysis.qa_harness.lan_journal host/race.txt guest/race.txt
```

Do this with the Intel computer as host and again with the AMD one. Times in
the two timing files cannot be compared, since each has its own clock.

`MCR_LAN_STRICT=1` keeps a live race in strict lockstep: no host clock,
substitution or prediction. Scripted and `--fast` races always run that way.

### One race on every processor

`mcr_versus_tracks --shared-math --digests FILE` writes the LAN state digest
and all car positions of every tick. Equal files mean that two builds or
processors compute the same races. `--resume-check N` runs a second race that
adopts the first every N ticks, as a guest does after a wrong guess, and stops
at the first difference.

```sh
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --all-tracks \
  --computers 7 --shared-math --digests build/shared.txt && sha256sum build/shared.txt
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat --all-tracks \
  --computers 7 --shared-math --resume-check 240
```

The first difference between two files is found with `cmp` or `diff`. A line
is a tick, the digest and the x and y of each car.

### Native timing limits

Measure uninterrupted real-time keyboard play. The clock starts
at the first published tick and ends at the last. For the split-screen
grid, apply the same limits to the uninterrupted opening through the
first pause (at least 580 steps). Retain full-round timing separately,
including both panels. Require identical pause ticks at completed command
boundaries. Input delay runs from
sampling the game command to applying it at the first tick of its
window. It excludes physical keyboard and display latency. Waits run
from a due, blocked tick to receipt of the required window. The limits
in `lan_journal.py` were set before evaluating live pilots. Two
four-tick windows give 66.7 ms of input lead at 120 Hz. The normal p95
bound allows another frame on a 31 Hz display and one command interval.
The degraded case adds 50 ms for retransmission and scheduling. These
are native playability targets. The original captures have live clocks
and different capture overhead.

| Link | Minimum tick rate | Maximum p95 input | Maximum p99 wait | Longest permitted wait |
| --- | ---: | ---: | ---: | ---: |
| Ordinary | 110 Hz | 130 ms | 100 ms | 750 ms |
| Degraded | 96 Hz | 180 ms | 180 ms | 1,500 ms |

### Windows peers under Wine (MCR-18)

A Windows build joins these checks through a wrapper script that runs
the packaged `mini-car-racing.exe` with Wine in the isolated prefix
(`WINEPREFIX=build/wine-tests`, `WINEDEBUG=-all`,
`WINEDLLOVERRIDES=mscoree,mshtml,winepulse.drv,winealsa.drv,wineoss.drv=`,
no `WAYLAND_DISPLAY`). No test may play sound on the host. Wine removes
`SDL_AUDIO_DRIVER` from the inherited environment, so set it in the
prefix as well: `wine reg add 'HKCU\Environment' /v SDL_AUDIO_DRIVER /d dummy /f`
and an empty `Audio` value under `HKCU\Software\Wine\Drivers`. The wrapper
drops `--dat` and `--font8` so that the package finds its own `data`
folder. Pass `--wine host`, `guest` or `both` to name the peers that run
through Wine:

```sh
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case versus \
  --exe build/release/mini-car-racing --guest-exe "$wine_wrapper" --wine guest
python3 analysis/scripts/mcr-frontend-scenario.py --lan --case versus \
  --exe "$wine_wrapper" --guest-exe build/release/mini-car-racing --wine host
python3 -m analysis.qa_harness.lan_processes build/core/mcr_lan_peer build/windows-core/mcr_lan_peer.exe
```

Wine on a bare Xvfb (no window manager) delivers XTEST keys only when
its top-level window holds the X focus. The window under the pointer
is its OpenGL child. For a Wine peer, the worker sets
`MCR_X11_FOCUS_TOPLEVEL=1`. The key and click helpers then focus the
top-level window. The window monitor ignores Wine's unnamed
override-redirect helpers stacked below the game window: a 1×1 window
and the GL surface of the hidden car-preview window. A helper above the
game window still fails the run. Set the same variable for the
single-window smoke scripts. One wineserver binds one X display, so
two Wine peers sharing a prefix fail on their separate private displays
(`BadWindow` on `X_UnmapWindow`, then no input). For each Wine peer the
worker sets `MCR_WINE_PEER` to its directory name (`peer2`). The wrapper
copies the test prefix to `build/wine-tests-peers/<name>` once and runs
the peer there. `lan_processes` runs a `.exe` through Wine
directly. It needs `WINEPREFIX` and no display. The namespace LAN
(`--network lan`) cannot run Wine. Use loopback for mixed pairs.

Software GL under Wine is slower than on Linux. The timing limits
above apply unchanged. `lan_journal.compare` checks every shared
record, the pause ticks, the awards and the ledger before timing. A
timing failure after these checks therefore still shows exact peer
agreement for that round.

For cross-build equality of the headless tools, `cross_build` writes
shims that run a Linux build and a Windows build with the same
arguments and standard input. It compares exit status, standard output
and written files, and records the first differing line and CSV field:

```sh
python3 -m analysis.qa_harness.cross_build make --reference build/core \
  --candidate build/windows-core --shims build/cross-check --reports analysis/raw/mcr18/cross
TMPDIR=$PWD/analysis/raw/mcr18/tmp analysis/raw/qa-harness/oracle-v1/env/bin/python \
  analysis/scripts/mcr_qa_harness.py oracle-suite --profile certification --build build/cross-check --json
python3 -m analysis.qa_harness.cross_build summary --reports analysis/raw/mcr18/cross
```

## Design overview

```text
  scenario / interactive step ──▶ C:\qa-io\config.txt + step_cmd.txt
                                         │
                                         ▼
  AsphaltDuell.exe (bwrap + Xvfb + dinput.dll QA shim)
    ├─ 15 fail-closed call rel32 hooks in .text (0x41f103..0x4218c8)
    ├─ deterministic 120 Hz virtual clock (no wall-time drift/catch-up)
    ├─ COM IDirectInputDevice::GetDeviceState keyboard injection
    ├─ 256-byte (v1) / 512-byte (v2) telemetry stream ──▶ C:\qa-io\telemetry.bin
    └─ pre-HUD RGB565 frames     ──▶ C:\qa-io\frames\frame_NNNNNN.ppm
                                         │
                                         ▼
  analysis/scripts/mcr_qa_harness.py
    ├─ exports CSV / JSONL / replay.mcrtrace / PNG frames
    ├─ runs headless mcr_race_viewer (--drive-replay or --original-drive-replay)
    └─ aligns ticks, detects first divergence, writes diff_report.{json,md} & PNG triptychs
```

## Components

- **PE32 shim & builder:** [dinput_qa_shim.c](../analysis/qa_harness/shim/dinput_qa_shim.c),
  [qa_telemetry.h](../analysis/qa_harness/shim/qa_telemetry.h),
  [build_shim.py](../analysis/qa_harness/build_shim.py) (compiled freestanding via
  `clang --target=i686-pc-windows-msvc`, `llvm-dlltool`, and `lld-link` into
  ignored `analysis/raw/qa-harness/bin/dinput.dll`).
- **Isolated runner integration:** [run-mcr03-wine.sh](../analysis/scripts/run-mcr03-wine.sh)
  (`--qa-shim-config`, `--qa-io-dir`, read-write `--bind` only on `drive_c/qa-io`,
  post-`wineboot` `syswow64/dinput.dll` swap with `WINEDLLOVERRIDES=dinput=n`,
  and mandatory `EXIT` trap restoration) and
  [mcr03-headless-session.sh](../analysis/scripts/mcr03-headless-session.sh).
- **Python harness package:** [telemetry.py](../analysis/qa_harness/telemetry.py),
  [scenario.py](../analysis/qa_harness/scenario.py),
  [native_adapter.py](../analysis/qa_harness/native_adapter.py),
  [comparator.py](../analysis/qa_harness/comparator.py), and
  [interactive.py](../analysis/qa_harness/interactive.py), driven by
  [mcr_qa_harness.py](../analysis/scripts/mcr_qa_harness.py).
- **Local agent skills:** [qa-differential-harness](../.agents/skills/qa-differential-harness/SKILL.md),
  [agent-race-play](../.agents/skills/agent-race-play/SKILL.md), and
  [reconstruct-subsystem](../.agents/skills/reconstruct-subsystem/SKILL.md),
  mirrored under `.claude/skills/`.

For menu exploration without the shim, `run-mcr03-wine.sh --drive` executes
click, key and capture lines appended to the run's `drive.cmd`
([mcr-frontend-drive.py](../analysis/scripts/mcr-frontend-drive.py),
[post-race evidence](../analysis/evidence/FRONTEND-POSTRACE.md)).

`--native-directplay` (opt-in, headless, game only, not with the QA shim) uses
a separate ignored prefix with hash-pinned DirectPlay files from the read-only
media, a loopback-only namespace with a broadcast route and private name
resolution. `--drive` adds `spawn NAME` and `raise NAME` for a second instance
([network evidence](../analysis/evidence/FRONTEND-NETWORK.md)). Native network
screens are covered by the `frontend-network*` scenarios.

## Quickstart commands

Build the PE32 shim and verify exports:

```sh
python3 analysis/qa_harness/build_shim.py
```

List presets and run a full batch comparison (`idle_start`, `straight_launch`,
`left_turn`, `chicane`, `brake_reverse`, `false_start`):

```sh
python3 analysis/scripts/mcr_qa_harness.py list-scenarios
python3 analysis/scripts/mcr_qa_harness.py compare \
  --scenario left_turn --course 0 --model 2 \
  --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/left-turn
```

Useful comparison flags:

- `--native-backend auto|original|mcr09`: `auto` uses `MCR-ORIGINAL-REPLAY 1 1`
  with `--drive --original-drive-replay` when supported, and falls back to
  `MCRTRACE,2,1` (`--legacy-drive-replay` or `--drive-replay`).
- `--allow-false-start`: permits comparing captures containing pre-green jump
  starts instead of failing closed (`false_start` preset sets
  `ALLOW_FALSE_START=1`).

Iterate rapidly after C++ changes without re-running Wine (reuses cached
`original/` telemetry and frames):

```sh
cmake --build --preset dev --target mcr_race_viewer
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/left-turn/original \
  --out-dir analysis/raw/qa-harness/left-turn-recheck
```

Interactive agent play (keeps Wine paused cleanly between steps with virtual clock
frozen until `play stop` restores the prefix):

```sh
python3 analysis/scripts/mcr_qa_harness.py play start \
  --session-dir analysis/raw/qa-harness/play --course 0 --model 2 --iso /mnt/asphalt
python3 analysis/scripts/mcr_qa_harness.py play step \
  --session-dir analysis/raw/qa-harness/play --ticks 60 --keys up,left --compare-native
python3 analysis/scripts/mcr_qa_harness.py play stop \
  --session-dir analysis/raw/qa-harness/play
```

## Differential state oracle

Use this gate for changes to covered behavior. Keep the independent pixel
and audio comparisons for their respective claims. See the
[measured results and limitations](../analysis/evidence/QA-STATE-ORACLE.md).

### Capture once and iterate locally

Run from the repository root. Capture requires the canonical read-only
mount, authorization, and the usual isolated Wine runner. Stop on an
isolation failure. Use fresh output directories. Each new protocol needs
two independent original runs with identical inputs and the same shim.

```bash
qa=analysis/scripts/mcr_qa_harness.py
d=analysis/raw/qa-harness/oracle-v1
cmake --preset core && cmake --build --preset core --target mcr_state_oracle
python3 "$qa" oracle --schema
bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt
python3 "$qa" capture-original --rebuild-shim --scenario left_turn --out-dir "$d/left_turn"
python3 "$qa" capture-original --scenario left_turn --out-dir "$d/repeat"
python3 "$qa" oracle --original-run "$d/left_turn" --repeat-run "$d/repeat"
python3 "$qa" oracle --original-run "$d/left_turn"
```

Once captured, only rebuild the producer and rerun the last command.
No Wine, viewer or SDL is needed for replay. The native producer reads the
DAT index and the two selected resources. The Python driver checks the full
DAT hash once per batch. Use the following for the wider battery.

```bash
for name in brake_reverse wall_hit; do
  python3 "$qa" capture-original --scenario "$name" --out-dir "$d/$name" || exit 1
done
python3 "$qa" capture-original --scenario analysis/qa_harness/scenarios/c4_ramp_booster_jump.json \
  --out-dir "$d/c4_ramp_booster_jump"
for name in bridge_c10_round_trip c27_volcanic_ground lap_c0_finish_full; do
  python3 "$qa" capture-original --scenario "analysis/qa_harness/scenarios/$name.json" \
    --render-stride 20 --out-dir "$d/${name}_s20" || exit 1
done
python3 "$qa" oracle --json --original-run "$d/left_turn" "$d/brake_reverse" \
  "$d/wall_hit" "$d/c4_ramp_booster_jump" "$d/bridge_c10_round_trip_s20" \
  "$d/c27_volcanic_ground_s20" "$d/lap_c0_finish_full_s20" > "$d/results.json"
```

Stride 20 suppresses intermediate rendering except on requested frames.
Every update is still sampled. Keep stride fixed for repeat checks and
do not infer identical render-driven RNG consumption across strides.
Keep raw data, images, binary outputs, reports and snapshots in ignored
local storage. Never use a failed or partial capture as a shorter drive.

### Contract

- `mcr.time-trial.post-update.v1` uses the first car, Time Trial, model
  variant 8, 120 Hz, green starts and directional keys. Comparison starts
  after the initialization call. `tick` is zero-based `call_seq` including
  360 countdown updates. Driving tick 0 corresponds to sample 360 and
  native step 361. Sample after the coordinator update at the render hook.
  C++ independently constructs the grid and parameters, runs the initial
  neutral step, and advances the production session using only the plan
  and controls. There is no per-tick pose, contact or finish correction.
- The packed record stays v2, 512 bytes. Require semantics 4, `ORC1` in
  every sample and matching media, config, stream, hook and runner evidence.
  Older captures remain readable by the legacy tools. A repeat must have a
  different runner identity and identical plan, config and shim. It checks
  all 58 drive fields plus the original global RNG word at `0x470c4c`.
  Native private visual streams are separate. A repeat measures consistency,
  not the accuracy of the semantic mapping.
- [The schema](../analysis/qa_harness/drive_oracle.py) is executable.
  `oracle --schema` lists each original address, source, entity, comparison
  type and absolute tolerance. Integer fields, flags, controls and static
  parameters require identical representations. The projected lap count
  is clamped to a byte and grounded/active are predicates. Signed zero
  matters under exact rules. The default pose, speed, forward and velocity
  budget of 1e-5 retains the historical scale for accumulated integration
  differences. Slip, signed lateral acceleration and wheel rotation use
  the same conservative absolute bound, so a single float step at high
  magnitude can fail. Local attitude, slope, steering angle and traction
  threshold use 1e-6 because these are local calculations with binary32
  stores and trigonometry. These are review thresholds, not error proofs.
  `--strict` disables all budgets. Always inspect `first_bit_difference`.
- `--json` emits a list with run and producer hashes, the matching prefix,
  first failing entity/field, expected and actual values and bits, plus
  per-field failures, first failure, differing bits and maximum absolute
  error with its tick. Exit 0 means all requested comparisons passed,
  1 means divergence and 2 means invalid evidence or invocation. A stale
  hash, non-finite value, missing field, misaligned sample, incomplete pool
  or bad input invalidates the comparison. Start from the earliest writer
  with a changed value, including earlier in-budget fields.
- Both CTest presets run asset-free mutation, schema and producer checks.
  The `state-oracle-local-fun` test exercises the prepared cases below.
  Time Trial comparisons skip with 77 if their capture or required DAT
  is absent. `MCR_QA_ORACLE_DIR` overrides the control capture root.
  [Comparisons that need runner logs](#keep-the-capture-and-its-runner-logs)
  are registered only when those files are available at configure time.
  Present invalid evidence fails. Ordinary CI never starts Wine or obtains media.

### Optional single-step and prepared comparisons

The single-step check uses only the local hash-pinned RNG leaf in an
isolated Unicorn CPU. The dependency belongs in an ignored local venv.
No emulator is required for any other command.

```bash
python3 -m venv "$d/env"
"$d/env/bin/python" -m pip install unicorn==2.1.4
"$d/env/bin/python" "$qa" oracle-rng --cases 65536
```

`oracle-fun --pair-dir DIR [DIR ...] --json` reads existing MCR-13
`manifest.json`, `qa-io/`, `pair_compare.json` and `native_pair_replay.csv`
from each prepared case. For the standard nine MCR-13 cases, regenerate
the paired CSVs in a temporary directory from the current C++ libraries.
The existing damage and attribution checks run alongside the state oracle.

```bash
cmake --build --preset core --target mcr_fun_pair_replay
python3 analysis/qa_harness/check_fun_damage_replays.py \
  --native-bin build/core/mcr_fun_pair_replay --oracle
```

For a single R219 export set `pair` to a private working copy of that run.

```bash
python3 -I analysis/qa_harness/fun_pair_compare.py "$pair" \
  --native-bin build/core/mcr_fun_pair_replay --dat extracted/asphalt-duell/datfile.dat \
  --pose-at --rounds 1 --end-tick 700 --model0 4 --weapon 1 --model1 0 \
  --extra-models 4 --fire-tick 510 --hold-until 516
python3 "$qa" oracle-fun --pair-dir "$pair" --json
```

The adapter compares all declared drivers from the prepared tick through
the requested inclusive end. Counts and per-owner slot order matter.
Integers, timers, ammo, masks and layer are exact. The prepared replay
budgets are 1e-6 for driver XY/velocity and 2e-5 for binary32 shot and
rear-object motion, preserving the paired export's scale. Use `--strict`
for bit comparisons of the exported values. The adapter reports hashes
for every channel, including legacy files without an original digest in
`capture_unpinned`. `--end-tick` explicitly scopes a partial comparison.
It never repairs a missing tail. Do not infer unobserved inventory,
effects, RNG ordering or natural multiplayer parity from this adapter.

### Keep the capture and its runner logs

**Back up both directories together before cleaning ignored files.**
The MCR-03 runner writes outside the QA capture directory. A backup of
`analysis/raw/qa-harness/` alone loses the isolation checks. Avoid sweeping
`analysis/raw/` with `git clean -fdx` or deleting old `*.log` files by age.
Keep both trees private. A run may contain player data or proprietary frames.

| Keep | What reads it |
| --- | --- |
| `analysis/raw/qa-harness/readiness/<capture>/runner_stdout.log` and `qa-io/shim.log` | [Runner verification](../analysis/qa_harness/fun_capture.py) checks media hashes, the recorded evidence directory, hooks and clean exit for Fun, Keep, Versus, CPU and Championship comparisons. |
| `analysis/raw/runtime-traces/mcr03/followup/<run-id>/smoke.log`, `game-display-check.log` and `result.txt` | The same comparisons verify display isolation, the input smoke test and Wine exit status. The exact directory is `manifest.json` → `evidence_dir` in the capture. |
| That run's `qa-clicks.txt` and `picker-qa-1.ppm` through `picker-qa-N.ppm` | [Menu observations](../analysis/qa_harness/versus_capture.py) verify the order and a frame for every one of the N actions in `plan.json` → `qa_clicks`. |
| `analysis/raw/qa-harness/oracle-v1/<control>/` and `readiness/<boundary-or-route>/` | [Time Trial](../analysis/qa_harness/drive_oracle.py) uses the capture's own `runner_stdout.log` and `qa-io/shim.log` with its config and telemetry. It does not reopen the three follow-up files. |
| `analysis/raw/qa-harness/mcr13-*/` | [Prepared damage replays](../analysis/qa_harness/check_fun_damage_replays.py) use their own manifests and `qa-io/` streams. Preserve these separately. |
| `map-call-entry.log` beside the eight `mcr07-*` files in a tile capture | The [course tile renderer test](../tests/render/course_tile_renderer_test.cpp) with `--runtime-capture DIR` reads the original target, pitch, tile pointers and clipping bounds. |

Some tests need archived binaries even when they read no external log.
Keep the [projection test's three MCR-08 files](../cmake/AssetTests.cmake)
under `followup/20261110T223240Z-89518/`, the
[line and sprite captures](../cmake/Tests.cmake) and
[`cached-green-left-turn` and `verify-left-turn`](../tests/test_qa_harness_integration.py)
under `analysis/raw/qa-harness/`.

Keep the **entire** directories, including the plan, manifest, profile backups,
runner stderr, config, all `qa-io/` channels and frames. Each repeat has its own
capture and runner directory. Restore the exact recorded paths from a private
backup. Without a backup, use the [isolated runner](WORKFLOW.md#3-dynamic-reference-observation-isolated-environment)
to recapture the full scenario and its required independent repeat. A new
smoke test cannot attest to a past run. Never substitute another run's logs.

To find which tests need a particular log, configure either host preset.
[CMake](../cmake/OracleTests.cmake) writes the test-to-capture list to
`build/core/oracle-captures.tsv` for core. `oracle-evidence.json` next to it
lists each capture's runner directory, required logs and missing files.
The [inventory tool](../analysis/qa_harness/oracle_evidence.py) can include
the extra certification cases, including local Championship, Moon and leagues.

```sh
cmake --preset core
python3 analysis/qa_harness/oracle_evidence.py build/core/oracle-captures.tsv \
  --with-certification --check > build/core/oracle-retention.json
```

Exit 1 reports absent inputs, including missing manifests or plans.
Exit 2 reports unreadable or invalid metadata. Check the JSON in both
cases. With `jq` these lookups show the two runs for a repeat and the
consumers of one run. Replace the example run ID with the directory name
you are checking.

```sh
report=build/core/oracle-retention.json
jq '.tests["state-oracle-local-repeat-n1"][] as $c | .captures[$c]' "$report"
jq -r --arg id 'RUN-ID' '.captures as $c | .tests | to_entries[] |
  select(any(.value[]; ($c[.].runner // "") | endswith("/" + $id))) | .key' "$report"
```

The report covers comparisons that need the follow-up logs. Other evidence
can still be in use. **Absence from the report is no permission to delete.**
Reconfigure after restoring or moving captures or logs. CMake omits only
comparisons with unavailable inputs. Remaining media or interpreter checks
can still skip with 77. An omission is unverified. Empty or changed logs
still reach the normal validators. A metadata error does not suppress a
test. The unfiltered suite below always checks
its full registry, independent of CTest selection.

### Run a comparison suite

Build the full core or dev preset first. The [suite](../analysis/qa_harness/oracle_suite.py)
runs each selected producer anew and verifies the DAT once per batch.
Use a private path under `analysis/raw/` for any retained JSON output.
The league cases generate dense temporary CSV ledgers. If `/tmp` has
a per-user quota, use a private disk-backed `TMPDIR` with enough space for
the largest ledger. Free space reported by `df` can exceed the user's
remaining quota, and an `EDQUOT` write failure invalidates the producer.

```bash
qa=analysis/scripts/mcr_qa_harness.py
python3 "$qa" oracle-suite --profile synthetic --build build/core
python3 "$qa" oracle-suite --profile cached --case n1 --case n1-control
py=analysis/raw/qa-harness/oracle-v1/env/bin/python
"$py" "$qa" oracle-suite --profile cached --json
"$py" "$qa" oracle-suite --profile certification --json
```

`synthetic` needs no game. `cached` uses local original traces.
Install NumPy in the interpreter running the suite. On Ubuntu, use
`python3-numpy` for system Python. In the local Unicorn environment, use
`"$py" -m pip install numpy` or `uv pip install --python "$py" numpy`.
The synthetic image comparison tests use generated input arrays. Missing
NumPy skips those tests and invalidates the full synthetic and
certification runs.
E2, `e3-branches`, `e4-pool`, guided target selection and the deck edge
diagnostic use the same local Unicorn environment as the RNG leaf.
Build `mcr_pool_oracle` for the allocator trials.
Build `mcr_damage_oracle` for E3. The [branch trials](../analysis/qa_harness/damage_oracle.py)
run short SHA-checked instruction ranges with synthetic cars. Their
inputs include a controlled collision amount and elapsed updates.
A missing emulator or unrecognized executable invalidates that case.
The normal builds and synthetic tests have no emulator dependency.
`certification` adds strict repeats and all mandatory readiness checks.
The three `route-*` cases of [route_oracle.py](../analysis/qa_harness/route_oracle.py)
run the original's lap, checkpoint, direction and recovery code on the real
courses ([rules and case matrix](../analysis/evidence/ROUTE-PROGRESS.md)).
Build `mcr_route_replay` for them.
The registry currently has 27 synthetic checks, 119 cached cases
and 11 independent repeats. Only a complete 157-case run with
`certified=true` closes the [readiness checklist](QA-OPPONENT-READINESS.md).
Read `coverage` by work package and scenario row. A shared case contributes
once to the total. Exit 2 denotes invalid or missing evidence. Exit 1 denotes a valid comparison with a divergence. A
filtered pass returns 0 and always sets `certified` to false. A local
CTest skip (77) is a separate result.

### Championship

The unfiltered suite includes the three new Single Player launch pairs, a
driven first race through tick 1800, an input-only four-lap finish, Easy promotion loads for Leagues B
through H, a separate prepared B shopping pair, four additional lunar resources, twelve local launch pairs,
eighteen race ledger pairs and seven full league pairs,
prepared x86 qualification, pickup contention, accounting,
[profile initialization](../analysis/evidence/MCR-15-ROSTER.md#profile-initialization-on-a-fixed-car),
[shopping](../analysis/evidence/MCR-15-ROSTER.md#prepared-shopping-comparison) and
[flight controls](../analysis/evidence/MCR-15-MOON.md#prepared-flight-and-object-controls), and thirteen asset-free
native tests. The launch cases include independent original repeats in
their own reports. These are additional to the eleven standalone repeats.
The six x86 cases require the local Unicorn environment and pinned EXE.

The `mcr.championship-grid.v4` comparison reads the existing commands
and controller snapshots from two isolated originals. This changes the
native projections only. The [shared launch check](../analysis/qa_harness/circuit_launch.py)
runs the recorded CPU latches through the eight-car simulation before
running the live controllers. Only the tick, row, steering, throttle,
action bits and contact clear enter the recorded replay. The live run
receives no recorded decisions. Both runs use the same local key spans.
Each compares the motion of all eight cars. Exact checks cover the
ordered setup draws, roster identities, 16 initialized words per CPU,
inventory, decision fields, resolved target and applied controls.
The live observation comparison reports floating-point errors by field.
A strict original motion repeat and checks against both original traces
are required. Inspect the separate `recorded`, `live`, `observations`,
`decision`, `controls`, `targets` and `setup` reports to localize a failure.

The prepared profile check runs all 64 controllers on the same empty
equipment fixture at every difficulty. The separate `--profile-control`
option substitutes one controller's parameters **after** shopping in a
native diagnostic race. Its arguments are CPU row 1–7 and profile 0–63.
For example, compare profiles 2 and 17 in row 3 while holding seed,
opponents and loadout fixed. The output reports the original profile,
vehicle resource, finish tick and one-based place. A zero place and
tick −1 indicate a driver who did not finish. These input experiments
do not count as original captures.

```sh
track=build/core/mcr_versus_tracks
python3 -m analysis.qa_harness.championship_profiles "$track"
for id in 2 17; do
  "$track" extracted/asphalt-duell/datfile.dat --championship --course 0 \
    --difficulty easy --seed 10000 --pilot-profile 24 --pilot-start 8400 \
    --max-ticks 60000 --profile-control 3 "$id"
done
```

```sh
cmake --build --preset core --target mcr_versus_tracks mcr_championship_route_tests
for level in easy medium hard; do
  python3 -m analysis.qa_harness.championship_capture check "$level"
done
python3 -m analysis.qa_harness.championship_capture check easy --drive
python3 -m analysis.qa_harness.championship_finish check
for league in 1 2 3 4 5 6 7; do
  python3 -m analysis.qa_harness.championship_capture check easy --league "$league"
done
python3 -m analysis.qa_harness.championship_capture check easy --league 1 --shopping
```

The [grid projection](../analysis/qa_harness/championship_capture.py)
uses the same circuit, CPU, object, setup RNG and equipment comparisons
as Versus. For new traces substitute `capture` for `check` and make a
second independent capture with `--second`. Use the isolated runner
requirements above with a dedicated prefix. Run serially and keep
each output directory new. The original reads an isolated profile via
the normal picker. The B and H controls use prepared race results from
the route test. For C through G, use the Easy pilot 24 season below
with `--record-promotions DIR`, then add `--promotion DIR/league-N.ini`
to both capture commands for league index N. The checker verifies each
file's pinned hash and compares the two original launches separately.
An earned native checkpoint establishes a load route. A continuous
original promotion needs the dedicated league protocol below.

The [shopping control](../analysis/evidence/MCR-15-RESTORE.md#original-league-b-shopping-control)
uses `--league 1 --shopping` when capturing, repeating and checking.
It starts from the standard B snapshot, modifies the seven saved CPU
cars and balances before launch and uses the ledger observer. No runtime
participant is overwritten. Both the source snapshot and the altered
profile have pinned hashes. The ordinary B case rejects the altered file.

The finish check uses a pair of isolated original runs. For new evidence run
`python3 -m analysis.qa_harness.championship_finish capture` once and again
with `--second`. Each can take 15 minutes. The finish count, tick and runout
are compared for every published sample. The visible result rows and the
next balance use a [manual reference](../analysis/evidence/MCR-15-ACCOUNTING.md#input-only-finish-and-settlement).
Verify all four private menu frames separately. The second launch validates
the selected course, P0 inputs, vehicle resources, lap counts and 481
samples of all eight cars' motion. The first race's full event stream
and the second race's internal CPU decisions are outside this check.

For a prepared resource check append `--lunar-course 36` through
`--lunar-course 39` to the Easy League H capture, repeat and check commands.
The existing QA hook substitutes a single DAT ID immediately before loading.
The plan and log must show exactly one substitution from 35. This verifies
a resource on the prepared H grid, independent of schedule progression.

#### Championship local openings

Compare each isolated original pair to the headless simulation and the
release desktop renderer. Use the pinned private profile and DAT as above.
Run the two capture commands serially in fresh directories when collecting
new observations. Existing captures can be checked without Wine.

```sh
for seats in 1 2 3 4; do
  for level in easy medium hard; do
    python3 -m analysis.qa_harness.championship_local check \
      --players "$seats" --difficulty "$level"
    python3 -m analysis.qa_harness.championship_smoke \
      --exe build/release/mini-car-racing --route "local-$seats" \
      --difficulty "$level" --compare-local
  done
done
```

For a new pair replace `check` with `capture`, then repeat with `--second`.
The [opening matrix](../analysis/evidence/MCR-15-LOCAL.md#local-opening-matrix)
records run IDs and tolerances. The [image check](../analysis/evidence/MCR-15-VIEWS.md)
requires an exact full RGB565 frame and an independent original repeat,
including every view and the map. The oldest two-player Easy pair publishes
only the terminal frame at 489. The other eleven publish 0, 360 and 480.
Retain the private `frames.json` report under each native output directory.
A mismatch reports the first location and differing pixel count by crop.

#### Championship race ledgers

The [two-race comparison](../analysis/evidence/MCR-15-ACCOUNTING.md#two-race-account-and-event-traces)
uses `mcr.circuit-ledger.v1`. Single Player uses `--players 0` and local
Multiplayer uses 1–4. The original pair for each configuration is required
by the unfiltered certification suite. An absent pair skips its local
CTest only. The frozen pilot hash prevents a changed native decision from
silently moving a checkpoint. Both originals use the same seeded profile
and keyboard input. All discrete values and route indices compare exactly.
The seven motion fields per driver have absolute tolerance 1e-6. The
[reader](../analysis/qa_harness/circuit_records.py) checks release tick
and recipient, destruction matrix, ordered awards, settled and post-shop
accounts, and second launch in addition to the per-tick projection.

```sh
cmake --build --preset core --target mcr_versus_tracks
for level in easy medium hard; do
  for players in 0 1 2 3 4; do
    python3 -m analysis.qa_harness.championship_ledger check \
      --difficulty "$level" --players "$players"
  done
done
```

The additional Single Player Easy control runs the same route with a
different initial seed. Use `python3 -m analysis.qa_harness.championship_ledger
check --seed 20000`. The checker pins this pilot's separate input digest
and first finish at 11244. The call-site diagnostic in `write_fun_rng_row`
retains the seed and up to 511 calls. All gameplay draws in the recorded
comparison window still come from the full oracle RNG trace.

Seed 10041 selects the [contested cash pickup](../analysis/evidence/MCR-15-PICKUPS.md#two-cars-reach-the-same-cash-pickup).
Its first race ends at 11168. The ledger and oracle retain both launches.
Frames through tick 480 belong to the second launch, so the first surviving
image after the award is tick 481. The Unicorn command verifies the paired
ledger, then tests 28 prepared variants at the recorded positions.

```sh
python3 -m analysis.qa_harness.championship_ledger check --seed 10041
analysis/raw/qa-harness/oracle-v1/env/bin/python -m analysis.qa_harness.championship_pickups \
  build/core/mcr_championship_pickups_tests --contention
python3 -m analysis.qa_harness.championship_smoke --exe build/dev/mini-car-racing \
  --route single-new --difficulty easy --compare-ledger contention
```

To record a **new** pair in the authorized private environment, use
`python3 -m analysis.qa_harness.build_shim --circuit-ledger`. Replace
`check` by `capture` for the selected configuration and repeat with
`--second`. Keep the shell runner, QA DLL and dedicated prefix exclusive
throughout. Each run requires the isolation smoke check, records a bounded
strace with the seccomp BPF filter, waits for observed menu or settlement
publications before the private X11 inputs and checks profile restoration.
Restore the ordinary DLL via `python3 -m analysis.qa_harness.build_shim`
after capture. An existing pair can be checked without Wine.

To compare the desktop independently, build the release executable,
`mcr_versus_tracks` and `mcr_frontend_preview_states` together, then
use the same difficulty and `single-new` or
`local-N` in a fresh ignored output directory.

```sh
cmake --build --preset release --target mini-car-racing mcr_versus_tracks mcr_frontend_preview_states
python3 -m analysis.qa_harness.championship_smoke \
  --exe build/release/mini-car-racing --route single-new \
  --difficulty medium --compare-ledger \
  --output analysis/raw/mcr15/desktop-medium
```

For Single Player Easy, add `holdout` or `contention` after
`--compare-ledger` to run seed 20000 or 10041. The `events` variant
requires four-player Easy. See the [first-race comparisons](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons)
for the input and sample policy.

After a successful desktop comparison, recheck all pixels of Results,
Overall Rating and the first driver's next menu with the
[full-season cursor and course preview policy](#complete-championship-seasons).
The clean native templates come from `frontend-postrace-results`,
`frontend-postrace-rating` and `frontend-edges-gamemenu-bind`. The
offline check accepts multiple desktop directories. It reads the
original panel captures and writes JSON to stdout. It preserves
the desktop evidence.

```sh
python3 -m analysis.qa_harness.championship_frames \
  --preview build/release/mcr_frontend_preview_states \
  analysis/raw/mcr15/desktop-medium/single-new
```

Check `audio.json` for ordered event IDs and ticks on both launches and
`cosmetics.json` for the effects generator after every update. In
`panels.json` the two results tables and the next garage's name and account
regions must match. Each of the three 256×128 previews must match an
entire A2 animation frame in RGB565. The tool renders the 128 even
phases in each direction using `championship DAT OUTPUT 2`. The report retains
the raw differences and records the best phase, direction, number of
exact states and remaining error for each capture. Any error fails.
This checks course selection and image content independently of timing.
The original frame files use only the tick in their names, so the second
launch overwrites ticks 0, 360 and 480. Compare those three against race two
and the later samples against race one. The private `frames.json` includes
the race number, RGB565 mismatches, coordinates and hashes. The QA flag
`MCR_QA_RENDER_ONLY_CAPTURE_TICKS` limits scripted rendering and anchor
publication to the requested samples, matching the large original render
stride. Any frame or sound difference fails this separate desktop check.

The four-player Easy [event comparison](../analysis/evidence/MCR-15-VIEWS.md)
uses a separate pair with the same seed and keys. Its frame schedule
includes collections and destruction. Select this case explicitly in
both tools to keep the ordinary nine-frame comparison independent.

```sh
python3 -m analysis.qa_harness.championship_ledger check \
  --difficulty easy --players 4 --events --native build/release/mcr_versus_tracks
python3 -m analysis.qa_harness.championship_smoke \
  --exe build/release/mini-car-racing --route local-4 \
  --difficulty easy --compare-ledger events \
  --output analysis/raw/mcr15/desktop-four-events
```

#### Uninterrupted league observations

The separate `mcr.championship-league.v1` protocol records masks for
each launch, including both visits to each of the five courses.
`single-easy` uses keyboard pilot 27. `local-2-easy` and `local-4-hard`
use pilot 24. The journal hash covers the 20 ordered panels, threshold
flags, elimination sequence and promoted driver bindings. The initial
league comparison checks through tick 480 of the next league. Save
comparison covers each driver's 614-byte championship area. A local
promotion must leave all eight areas unchanged. Each race checks balances
directly after settlement, before any promotion resets the points. The
next league checks the replacement roster separately. A Moon capture
keeps its pinned input profile in the ignored observation directory for
subsequent offline comparisons.

Use the same authorized, isolated capture procedure as for the race
ledgers. With the ledger DLL installed, run `capture` once, repeat
it with `--second`, then run `check` on the pair. The check is offline.

```sh
python3 -m analysis.qa_harness.championship_league check single-easy \
  --native build/release/mcr_versus_tracks
```

To check local promotion and the first race with the surviving controls,
use the two corresponding original pairs. The desktop check starts with
New and uses the same stock cars. It compares all ten settlements and
the full unmasked image at tick 480 of the first race of league B.

```sh
b=build/release
dat=extracted/asphalt-duell/datfile.dat
dir=$(mktemp -d analysis/raw/mcr15-promotion-XXXXXXXX)
for players in 2 4; do
  if [ "$players" = 2 ]; then level=easy; else level=hard; fi
  name="local-$players-$level"
  python3 -m analysis.qa_harness.championship_league check "$name" \
    --native "$b/mcr_versus_tracks"
  "$b/mcr_versus_tracks" "$dat" --local-season "$players" --stock \
    --difficulty "$level" --max-ticks 60000 --record-league "$dir/$name.txt"
  python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
    --route "local-$players" --difficulty "$level" --league-journal "$dir/$name.txt" \
    --output "$dir/$name"
  python3 -m analysis.qa_harness.championship_season frames --players "$players" \
    --league-journal "$dir/$name.txt" --desktop "$dir/$name/local-$players"
done
```

The last command needs the pointer compositor and template scenarios
listed under [complete seasons](#complete-championship-seasons). It
checks all 21 or 24 panels against both original recordings. The
league observer retains only the last race image for each sampled
tick, so the image comparison covers course 5 at tick 480.

The cancellation cases use a separate observer built with
`--circuit-pause`. Capture `cancel-single` and `cancel-local-2`, each
with an independent `--second` repeat. Use the same `check` command
with the corresponding case name. The observer posts Escape after
1,200 updates of each race. The isolated runner clicks Cancel Race,
Results and Overall Rating in sequence. It waits for a recorded pause
request before the first click. The checker requires ten exact pause
boundaries, ten settlements, the expected elimination order and no
eleventh start. These are scripted inputs through the original dialog.
The observer never writes the standings or the cancellation result.

The [terminal variants](../analysis/evidence/MCR-15-ENDING.md#return-from-the-terminal-league)
use `--circuit-ending --batch-diagnostics` when building the private observer.
The batched build provides the larger RNG buffer needed for ten Moon races.
Use
`moon-win` or `moon-loss` with `--promotion PATH` pointing to the
corresponding hash-pinned native League H file. For example, get
the win fixture using `--season --difficulty easy --max-ticks 60000
--record-promotions DIR` with default pilot 24 and seed 10000.
The loss fixture came from the earlier recorded season. A hash
mismatch rejects a substituted file. The terminal cases use the
normal Load button and no course override. The ending observer includes
the [per-driver contact projection](../analysis/evidence/MCR-15-MOON.md#terminal-contact-projection).
A missing or truncated channel invalidates the terminal case. After the final Results
and Rating acknowledgements and any elimination notice, the harness
sends no further clicks. The final checkpoint is the dispatch back to
the frontend. Restore the ordinary DLL after all observations.
A missing or incomplete original pair cannot certify a league.

For a separate audio comparison add `--ending-audio` to each `capture
moon-win` invocation. It records the final Rating and film using the
isolated PipeWire server. The native `ending` route starts from a
prepared last rating. Each recording has its own unity calibration.
Both profiles must use the same volume. Keep the two signed-16-bit
recordings private. To check the repeat, append `-repeat` to the
original directory name.

```sh
work=$(mktemp -d analysis/raw/mcr15-movie-XXXXXXXX)
out="$work/native"
python3 -m analysis.qa_harness.championship_smoke --exe build/release/mini-car-racing \
  --route ending --ending-audio --output "$out" --timeout 350
python3 -m analysis.qa_harness.championship_soundtrack --native "$out/ending" \
  --original analysis/raw/qa-harness/readiness/championship-league-moon-win
```

The comparison measures nonoverlapping half-second windows of the decoded
104-second source. It uses a 50 ms onset probe and requires normalized
correlation of at least 0.90 for each counted window. At a gap the search
can look up to one additional second ahead. The gap remains in the report.
Compare matched duration, missed, clipped and quiet windows, per-channel
gain and clock drift. A matching movie call sequence cannot establish
audio continuity.

For a controlled native repeat, add `--audio-quantum 1024` to the
`championship_smoke` command. This sets the private PipeWire graph
cycle and records its minimum and maximum in `clock.log`. The audio
comparison reports runs of exact stereo silence lasting at least 5 ms
during source seconds 4 through 100. To exercise the direct SDL
PipeWire driver through the same private sink, add
`--audio-driver pipewire`. The capture records the requested SDL
driver and the comparison includes it in its JSON report. Use a fresh
output directory for each backend. The runner waits for the private
PipeWire server before starting its session manager and PulseAudio
bridge. Both options apply only to the isolated recording.

#### Complete Championship seasons

These [long runs](../analysis/evidence/MCR-15-SEASONS.md) are separate
from the short scenarios in the certification registry. Each
[native desktop season](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons)
starts a new campaign at seed 10000 in a fresh Xvfb session. Build
the release application and `mcr_versus_tracks` together. Choose a new
directory for each replay. Keep the promotion files beside the Single
Player journal as shown.

```sh
b=build/release
dat=extracted/asphalt-duell/datfile.dat
dir=$(mktemp -d analysis/raw/mcr15-replay-XXXXXXXX)
"$b/mcr_versus_tracks" "$dat" --season --difficulty easy --pilot-profile 32 \
  --pilot-start-at 73 378 --pilot-start-at 76 378 --pilot-start-at 77 372 --pilot-start-at 78 366 \
  --max-ticks 60000 --record-promotions "$dir/promotions" --record-season "$dir/single.txt"
"$b/mcr_versus_tracks" "$dat" --local-season 2 --difficulty easy \
  --pilot-start-at 73 366 --pilot-start-at 74 384 --pilot-start-at 75 366 \
  --pilot-start-at 77 366 --pilot-start-at 78 372 --pilot-start-at 79 366 --pilot-start-at 80 366 \
  --max-ticks 60000 --record-season "$dir/local.txt"
"$b/mcr_versus_tracks" "$dat" --local-season 2 --difficulty easy \
  --max-ticks 60000 --record-season "$dir/out.txt" || test "$?" -eq 1
"$b/mcr_versus_tracks" "$dat" --local-season 3 --difficulty medium \
  --pilot-start-at 71 366 --max-ticks 60000 --record-season "$dir/three.txt" || test "$?" -eq 1
"$b/mcr_versus_tracks" "$dat" --local-season 4 --difficulty easy \
  --max-ticks 60000 --record-season "$dir/four.txt" || test "$?" -eq 1
id=$(basename "$dir")
out=analysis/raw/mcr15/native-smoke
python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
  --route single-new --difficulty easy --season-journal "$dir/single.txt" --output "$out/$id-single"
python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
  --route local-2 --difficulty easy --season-journal "$dir/local.txt" --output "$out/$id-local"
python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
  --route local-2 --difficulty easy --season-journal "$dir/out.txt" --output "$out/$id-out"
python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
  --route local-3 --difficulty medium --season-journal "$dir/three.txt" --output "$out/$id-three"
python3 -m analysis.qa_harness.championship_smoke --exe "$b/mini-car-racing" \
  --route local-4 --difficulty easy --season-journal "$dir/four.txt" --output "$out/$id-four"
```

Each desktop route owns a private Xvfb process group and temporary authority
directory. A timeout or keyboard interrupt closes that process group and
removes the directory. Partial results and diagnostics remain in the chosen
output directory.

The pilot leaves the keys released until the specified tick of each
one-based race in `--pilot-start-at`. These timings were selected on
native test drives and frozen before the paired recordings. All other
races use the normal start. With the same two local players and no
delays, both lose the title. The [three-player Medium case](../analysis/evidence/MCR-15-BOUNDARIES.md#reproducible-alternate-start)
delays only the first Moon start. The corrected native journal has
SHA-256 `c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99` and
is the default Medium loss case for the season checker. Alpha and Bravo
leave after race 70. Charlie retains participant row 2 and keyboard
profile 2 for all ten remaining races and loses at the final rating.
The earlier three-seat journals remain identifiable by their hashes.
The four-player Easy
case uses the normal start and ends with all four eliminated. Exit 1 alone is
insufficient to identify a loss. The checker requires the exact
journal, all 80 ratings, each elimination notice, no film and a return
to the frontend.

Use the [season checker](../analysis/qa_harness/championship_season.py)
for a separate original comparison. The frozen journals fix menu
choices, per-driver inputs and upgrades. The checker reads result rows,
notices, ratings and accounts as expectations only. The observer
samples all 80 races. The rule for `--players`
is 0 for Single Player or the number of local drivers. Use
`--players 3 --outcome out` for the Medium case and
`--players 4 --outcome out` for four-player Easy. To acquire fresh evidence
in an authorized environment, first follow the isolation and smoke checks
above, build the observer using `--circuit-season --batch-diagnostics`, then use `capture`
once and once more with `--second`. Allow up to eight hours per capture.
Each run needs several GiB of private storage. On Linux with `/dev/fd`,
`check` streams the temporary native CSV into gzip and reopens the same
bytes for setup, race motion and lunar contact checks. Otherwise it
writes the uncompressed CSV. `capture` omits the native CSV altogether.
For a small system partition, set `TMPDIR` to an existing private
directory on a volume with space for the replay. Never share a prefix
between running instances. Restore the ordinary observer when finished.

For the offline comparison, use a filesystem with space for the dense
native history as `TMPDIR`. The frame check compares both original
samples at tick 480 of each race before comparing the native desktop
image in RGB565. It also checks the full results and rating screens for
all 80 races, all seven promotions and any final elimination notices.
The panel schedule comes from the verified clicks
in each independent recording. A repeat must use the same schedule.

Desktop v2 also records the menu just before each driver's Start click,
after that driver's purchases. The checker pairs all 80 menus per participating driver by race and seat. It checks the name and account fields separately
and requires the entire 256×128 preview to match one of the forward or
reverse animation states for that race. The original and native clocks
can select different states. The report keeps the direction, phase and
number of exact matches for each capture. Older v1 recordings lack these
native menus. Their menu scope is `original-previews-only` and covers
only the two original previews per turn.

The desktop screenshot and both original captures can each include a
different phase of the pointer. The comparator keeps the three raw
pairwise error totals and checks both tables independently. For the
32×32 tile at the previous click it uses the clean background from
the corresponding diagnostic frontend scenario. The scenario runner
captures the canvas before pointer drawing. The [native compositor](../tools/frontend_preview_states.cpp)
renders all 16 phases of DAT 139 over that tile. The input also includes
the pointer coordinates and the 32 background values at column zero
for the [clipped blend](../analysis/evidence/MCR-15-VIEWS.md#pointer-at-the-screen-edge).
Only pixels unchanged by every phase and identical in all three
captures can keep live content, such as a driver name extending into
the top of the tile. Each of the three
screens must match one of those phases or the unmodified background
between draws. Any residual pixel anywhere in the 640×480 surface fails.
This measures rendered shapes and leaves the animation clock open.
Use `--templates DIR` for a separate frontend-scenarios cache and
`--preview PATH` for a different build of the same compositor.

```sh
cmake --build --preset dev --target mcr_frontend_preview_states
for name in results rating new-league; do
  xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-frontend-scenario.py \
    "analysis/qa_harness/scenarios/frontend-postrace-$name.json" --exe "$b/mini-car-racing"
done
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-edges-gamemenu-bind.json --exe "$b/mini-car-racing"
for players in 0 2; do
  python3 -m analysis.qa_harness.championship_season check --players "$players" --native "$b/mcr_versus_tracks"
done
python3 -m analysis.qa_harness.championship_season check --players 2 --outcome out --native "$b/mcr_versus_tracks"
python3 -m analysis.qa_harness.championship_season frames --players 0 --desktop "$out/$id-single/single-new"
python3 -m analysis.qa_harness.championship_season frames --players 2 --desktop "$out/$id-local/local-2"
python3 -m analysis.qa_harness.championship_season frames --players 2 --outcome out --desktop "$out/$id-out/local-2"
```

#### Two-output window check

With Sway, wtype, grim and Pillow installed, run the native release in
a fresh headless compositor. The script supplies its own runtime directory,
Wayland and IPC sockets, two virtual outputs, virtual input and a disposable
profile. It disables Xwayland and uses software rendering and dummy audio.
The command writes per-mode logs and reports under an ignored directory.

```sh
python3 -m analysis.qa_harness.wayland_smoke \
  --exe build/release/mini-car-racing --rounds 5 --failed-launch
```

The default mode selection checks all seven playable routes. Omit
`--failed-launch` to exercise ordinary input throughout. The failure case
uses a missing QA script once per process, verifies recovery, then creates
the script and retries. Each round pauses, resumes, cancels and checks the
return. Each final launch checks closing while driving. Add `--mixed-scale`
to use one virtual output at 100% scale and one at 150%. The runner uses
the compositor's logical geometry for clicks and captures. See the
[window evidence](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md#two-virtual-wayland-outputs)
for the identities, fullscreen changes and limits.

#### Native endurance

Optional native endurance runs need only the DAT. The release build
is faster for multi-league playback. The pilot steers each local car
using discrete key states. These tests bypass display and audio.
A tick limit, elimination or a stalled pilot can end a run without a win.

```sh
cmake --preset release
cmake --build --preset release --target mcr_versus_tracks
track=build/release/mcr_versus_tracks
dat=extracted/asphalt-duell/datfile.dat
"$track" "$dat" --season --max-ticks 60000
"$track" "$dat" --local-season 2 --max-ticks 60000
"$track" "$dat" --local-season 4 --difficulty easy --max-ticks 60000
"$track" "$dat" --season --trade-at-moon 5 --max-ticks 60000
"$track" "$dat" --championship --all-tracks --upgrade 5 --max-ticks 60000
python3 -m analysis.qa_harness.championship_smoke --route all
```

For an earned Single Player promotion, append `--record-promotions DIR`
to a `--season` command. Use a new directory under ignored local storage.
The driver saves the ordinary profile bytes after each successful league.
To resume, use `--season --load-promotion DIR/league-7.ini --max-ticks 60000`
with the matching difficulty. These QA options are independent of the
production game's automatic promotion save and normal Load menu.

To inspect a copy of the saved Moon promotion, pass `--route moon-load
--moon-profile DIR/league-7.ini` to the desktop smoke. To check full movie
playback separately, use `--route ending`. This explicit diagnostic
prepares a winning rating. The ordinary OK action must play DAT 359
through completion and return to the menu. The timing log records
dropped frames. The six standard desktop routes do not use this shortcut.

The last track sweep starts each course with a fresh grid. The desktop
smoke uses a private Xvfb server and normal events. See the
[smoke evidence](../analysis/evidence/MCR-15-SMOKE.md) for route limits.

### Recorded Versus decisions

The tagged RTE1 fields use the remaining ORC1 padding. Old captures
remain readable. New route cases require the tag. Capture
`c0_start_return.json`, `lap_c0_finish_full.json` and
`bridge_c10_round_trip.json` at stride 20 under
`readiness/route-NAME` and repeat the first with suffix `_repeat`.
Do the same, without a repeat, for the six
[shortcut drives](../analysis/evidence/ROUTE-PROGRESS.md#how-it-was-checked)
(`c6_checkpoint_skip.json`, `c34_checkpoint_skip.json`,
`c15_jump_over_road.json`, `c18_neighbour_lines.json`,
`c5_reverse_neighbour.json` and `c30_wrong_way_recovery.json`).
The [maneuver checks](../analysis/qa_harness/drive_events.py) reject a
missing return, checkpoint, finish or bridge transition.

The Versus observation plans use the same dedicated prefix and private
menu references `readiness/entry-refs/main_menu.bin` and `mp_entry.bin`.
Use the isolated runner only. Retain the separate runner evidence for
each invocation. From the repository root, after building the shim and
with those references present, run the following once per new protocol.

```bash
python3 -m analysis.qa_harness.versus_capture capture versus-2
python3 -m analysis.qa_harness.versus_capture capture versus-lap
python3 -m analysis.qa_harness.versus_capture capture versus-lap --second
```

For daily checks use the saved originals with a fresh producer.

```bash
cmake --build --preset core --target mcr_versus_replay mcr_state_oracle
python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile certification \
  --case commands-versus --case computer-lap --case p1-substitution \
  --case repeat-computer-lap --json
```

`commands.bin` contains private before/after records for the controller
and common latch. The [decoder](../analysis/qa_harness/race_commands.py)
requires an ordered P0 poll every six ticks, P1 decisions every tick,
and unchanged held arguments between refreshes. It rejects unexpected
car writes in the sampled region. At tick −2 the producer constructs
the grid from the DAT. At −1 and each subsequent update the decision
source sees only the tick, participant, refresh flag, active flag,
forward X and checkpoint. See [the verified writers and open
reads](../analysis/evidence/QA-STATE-ORACLE.md#route-progress-and-the-first-recorded-opponent).
Use the returned `Decision` sequence as the offline comparison target
before enabling any live algorithm. Keep the recorded actions driving
the comparison. The substitution control uses the same native build
twice with P0 fixed and changes only P1 throttle at tick 360 in a third run.

### Native Versus controller

MCR-14 adds an independent CPU1 channel when `COMMAND_TRACE=2`.
Every pre/post record contains magic, command sequence, side, tick,
phase and a private 0x23c-byte copy of the controller. The command
stream format is unchanged. As above, use only a verified isolated
runner, a successful headless smoke, the canonical media and the built
shim. Preserve the archived shim when reproducing earlier protocols.
Run each new observation once in a fresh directory and then repeat
independently. The normal seeded profile contains one driver.

```sh
python3 -m analysis.qa_harness.versus_capture capture cpu-lap
python3 -m analysis.qa_harness.versus_capture capture cpu-lap --second
for level in medium hard; do
  python3 -m analysis.qa_harness.capture_mcr14_difficulty capture "$level"
  python3 -m analysis.qa_harness.capture_mcr14_difficulty capture "$level" --repeat
done
python3 -m analysis.qa_harness.capture_mcr14_course4 repeat
python3 -m analysis.qa_harness.capture_mcr14_max_roster capture
python3 -m analysis.qa_harness.capture_mcr14_max_roster repeat
python3 -m analysis.qa_harness.versus_capture capture cpu-gear
python3 -m analysis.qa_harness.versus_capture capture cpu-gear --second
```

For routine native comparisons, use the saved captures directly.

```sh
cmake --build --preset core --target mcr_versus_replay mcr_versus_grid_shadow mcr_versus_tracks
python3 -m analysis.qa_harness.cpu_comparison --phase replay
python3 -m analysis.qa_harness.cpu_comparison --phase substitution
for level in easy medium hard; do
  for phase in repeat offline live; do
    python3 -m analysis.qa_harness.cpu_comparison --level "$level" --phase "$phase"
  done
done
for scenario in gear course4; do
  for phase in repeat offline live; do
    python3 -m analysis.qa_harness.cpu_comparison --scenario "$scenario" --phase "$phase"
  done
done
for phase in offline live; do
  python3 -m analysis.qa_harness.versus_grid --phase "$phase" --shadow build/core/mcr_versus_grid_shadow
  python3 -m analysis.qa_harness.versus_grid --phase "$phase" --shadow build/core/mcr_versus_grid_shadow --repeat
done
ctest --preset core -R state-oracle-local-cpu- --output-on-failure
```

Offline uses the previous publication plus checked decision-time reads.
Two separate controller histories use original and native observations.
The recorded commands drive the race. Live reads the tick limit and two
human control fields per tick, rejects trailing input and obtains every
P1 decision from the production controller. The [matrix](../analysis/evidence/MCR-14-CPU.md)
lists the mandatory events and field budgets. The new tests supplement
the mandatory unfiltered oracle suite.

For graphical smoke, build the dev game. Use a **640×480** private
display so UI coordinates coincide with the window. The script refuses
a host display and takes a new ignored output path. It drives normal
menus with a temporary profile, resumes from a countdown pause, then
cancels and launches again. Pass `--finish PATH` with a recorded P0 lap
in native span format to test the results route instead.

```sh
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py analysis/raw/versus-easy
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py analysis/raw/versus-hard --level hard --computers 7
```

For private results and destruction evidence, prepare the P0 input
and use the same serial headless protocol as above. Reuse existing
recordings when available. Each capture refuses an existing output.

```sh
d=analysis/raw/mcr14
mkdir -p "$d"
build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 --emit-input >"$d/p0.txt"
build/core/mcr_versus_tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 --emit-input --format shim >"$d/versus-course0-easy-1cpu-input-shim.txt"
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py "$d/finish" --finish "$d/p0.txt"
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py "$d/grid" --computers 7 --idle
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py "$d/hard" --level hard --observe
python3 -m analysis.qa_harness.capture_mcr14_results capture
python3 -m analysis.qa_harness.capture_mcr14_results summarize
python3 -m analysis.qa_harness.capture_mcr14_difficulty capture hard --input-variant effects
python3 -m analysis.qa_harness.capture_mcr14_difficulty compare hard --input-variant effects
```

The result validator expects the fixed pilot spans and their observed finish
window. The interactive menu stays open to the runner deadline. This
visual-only protocol checks the runout and the selected frames independently
from the clean-exit oracle. Its first local run is preserved with the old
validator's failure and separately reviewed in [the results note](../analysis/evidence/MCR-14-RESULTS.md#natural-versus-results).

### Same-seed Versus comparisons

Start with the [asset-free CI case](CI.md#seeded-versus-regression).
For local race checks, keep the same seed, profile, grid, upgrades,
difficulty, track, laps, render stride and human inputs. Use the unsigned 32-bit seed argument at 0x4191a7
before any setup draws. The port accepts `MCR_QA_VERSUS_SEED` on roster creation. The original QA
shim accepts `FUN_ORACLE_SEED`. Neither side reseeds on course relaunch.

Reuse the saved primary and independent repeat. The Hard protocol leaves
the human stationary, compares seven computers through tick 4000 and
records every pair with `FUN_COLLISION_TRACE=2`. Mode 1 retains its
historical row cap. Offline feeds captured observations to the controller.
Live takes only setup, the time limit and P0 inputs. Compare the original
against each phase separately. The Medium protocol leaves all three
sliders at their defaults (four laps, seven CPUs, 10,000 credits).
It checks the first 4,000 ticks and adds exact binary32 comparisons
of the checkpoint fraction and previous/current front and rear probes
for all eight cars. This window ends during the race.

```sh
cmake --build --preset core --target mcr_versus_grid_shadow mcr_versus_replay mcr_versus_tracks
for seed in 25743 4294967295; do
  for phase in offline live; do
    python3 -m analysis.qa_harness.versus_grid --late-seed "$seed" --phase "$phase" --repeat
  done
done
for phase in offline live; do
  python3 -m analysis.qa_harness.versus_grid --late-seed 0 --defaults --phase "$phase" --repeat
done
python3 -m analysis.qa_harness.versus_grid --late-seed 4294967295 --effects --phase live --repeat
for phase in repeat offline live; do
  python3 -m analysis.qa_harness.cpu_comparison --scenario jump --phase "$phase"
done
python3 -m analysis.qa_harness.versus_rematch --repeat
python3 -m analysis.qa_harness.versus_grid_rematch --repeat
```

The effects case uses eleven existing render boundaries on the Hard
holdout and compares the shared cosmetic state, anchors, message timers
and active debris. The Jumpjet case uses one Hard CPU on course 9 with
162,000 credits and seed 18. The rematches start the human at tick 600.
With one Easy CPU and seed 10000 the first race ends at 3656. With seven
Hard CPUs and seed 42 it ends at 3596. Each comparison continues through
tick 960 of the second race. Both retain the gameplay RNG, command and
controller sequence across launches. Each separately checks the second
grid and finish samples. The eight-car protocol also checks all 127,680
pair calls and the counters underlying the results table.

To make **new** observations, follow the isolated runner requirements
above. Preserve existing captures, profiles and archived shims. Run each
capture serially with a fresh output path and a successful isolation smoke.
Generate both rematch scripts once and keep their exact hashes. The
seven-CPU results and rating frames use the QA runner's bounded extended
capture window. Keep other work off the isolated runner during capture.

```sh
d=analysis/raw/versus-rematch
mkdir -p "$d"
tracks=build/core/mcr_versus_tracks
"$tracks" /mnt/asphalt/datfile.dat --course 0 --computers 1 --pilot-start 600 --max-ticks 4000 --emit-input >"$d/p0.txt"
"$tracks" /mnt/asphalt/datfile.dat --course 0 --computers 1 --pilot-start 600 --max-ticks 4000 --emit-input --format shim >"$d/p0-shim.txt"
grid_input() {
  "$tracks" /mnt/asphalt/datfile.dat --difficulty hard --computers 7 --seed 42 --course 0 \
    --pilot-start 600 --max-ticks 3980 --money 11000 --laps 1 --emit-input "$@"
}
grid_input >"$d/grid-p0.txt"
grid_input --format shim >"$d/grid-shim.txt"
bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt
python3 -m analysis.qa_harness.versus_late_grid --seed 25743
python3 -m analysis.qa_harness.versus_late_grid --seed 25743 --repeat
python3 -m analysis.qa_harness.versus_rematch --input "$d/p0-shim.txt"
python3 -m analysis.qa_harness.versus_rematch --input "$d/p0-shim.txt" --repeat
python3 -m analysis.qa_harness.versus_grid_rematch --input "$d/grid-shim.txt"
python3 -m analysis.qa_harness.versus_grid_rematch --input "$d/grid-shim.txt" --repeat
python3 -m analysis.qa_harness.versus_jump
python3 -m analysis.qa_harness.versus_jump --repeat
```

Repeat the two grid commands with `--seed 4294967295` for the Hard holdout
and with `--seed 0 --defaults` for the Medium window. For the separate
effects capture use `--seed 4294967295 --effects` on both calls. Preserve the literal
zero in the config and native launch.
The private SDL smoke exercises normal menus, including pause and resume.
Use a fresh ignored directory per run. These checks read the same original
observations, compare command bits, target, health and activity exactly
and bound X/Y error at `1e-6`. The SDL `--effects` run also requires
identical PPM files from the original repeat and compares the entire
640×480 RGB565 image at each of the eleven ticks. The first difference
reports tick, pixel and both words. See the [crash and HUD comparison](../analysis/evidence/MCR-14-RESULTS.md#crash-and-hud-comparison)
for the diagnostic smoke observation and its separate scope.

```sh
smoke=analysis/scripts/mcr-versus-frontend-smoke.py
xvfb-run -a -s '-screen 0 640x480x24' python3 "$smoke" "$d/grid" --compare-grid --computers 7 --level hard --seed 25743
xvfb-run -a -s '-screen 0 640x480x24' python3 "$smoke" "$d/defaults" --compare-grid --computers 7 --level medium --money 10000 --laps 4 --seed 0
xvfb-run -a -s '-screen 0 640x480x24' python3 "$smoke" "$d/rematch" --compare-rematch "$d/p0.txt"
xvfb-run -a -s '-screen 0 640x480x24' python3 "$smoke" "$d/grid-rematch" --compare-rematch "$d/grid-p0.txt" --computers 7 --level hard --seed 42
xvfb-run -a -s '-screen 0 640x480x24' python3 "$smoke" "$d/effects" --compare-grid --computers 7 --level hard --seed 4294967295 --effects
```

For [checkpoint order](../analysis/evidence/MCR-14-CPU.md#v17-simultaneous-checkpoint-crossings),
run the asset-free session tests and the prepared course 30 test.
The latter requires the pinned DAT.

```sh
cmake --build --preset core --target mcr_time_trial_session_tests mcr_course_payload_asset_tests
ctest --preset core --no-tests=error -R '^(time-trial-session|course-candidate-local-asset)$' --output-on-failure
```

For the native sweep use a release build. Only the QA tool uses a
keyboard pilot. It generates P0 controls in six-tick spans. Each of
the other seven cars uses its own production controller.

```sh
cmake -S . -B build/mcr14-release -G Ninja -DMCR_BUILD_TESTS=ON -DMCR_BUILD_VIEWER=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/mcr14-release --target mcr_versus_tracks
for level in easy medium hard; do
  build/mcr14-release/mcr_versus_tracks /mnt/asphalt/datfile.dat --difficulty "$level" --all-tracks --computers 7 --max-ticks 16000
done
tracks=build/mcr14-release/mcr_versus_tracks
dat=/mnt/asphalt/datfile.dat
for i in 0 1 2 3 4 5 6 7; do
  "$tracks" "$dat" --model "$i" --upgrade "$((i % 6))" --computers "$((1 + i % 7))" \
    --money 162000 --seed "$((25743 + i))" --difficulty medium --course "$((i * 4))" --max-ticks 24000
done
"$tracks" "$dat" --difficulty hard --course 4 --computers 7 --money 162000 --model 7 --upgrade 5 --laps 8 --max-ticks 80000
"$tracks" "$dat" --difficulty medium --course 0 --computers 7 --money 10000 --laps 4 --max-ticks 48000
```

To repeat the [Hard Stallion regression](../analysis/evidence/MCR-14-RESULTS.md#hard-course-0-shadow-and-audio-regression)
through the normal frontend, use a new directory. The synthetic local
driver selects paint 8. The smoke test checks the countdown and finish
gates and verifies that each skid starts at its own wheel's projected
point or previous endpoint. It preserves first-race requests and trails
as `race1-audio.csv` and `race1-skids.csv`. Audio defaults to the dummy
driver. On Linux, `--record-audio` saves private SDL disk output through
tick 480 in `race1-start.raw` (48 kHz stereo float32 little-endian). For
this grid it also checks the [idle engine waveform](../analysis/evidence/MCR-14-RESULTS.md#vehicle-loops-and-wheel-trails).
Keep this recording with the ignored local captures.

```sh
cmake --preset release
cmake --build --preset release --target mini-car-racing mcr_versus_tracks
d=$(mktemp -d analysis/raw/versus-hard-XXXXXXXX)
build/release/mcr_versus_tracks /mnt/asphalt/datfile.dat --course 0 --computers 7 \
  --model 7 --money 162000 --difficulty hard --laps 4 --max-ticks 24000 --emit-input >"$d/control.txt"
xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py \
  "$d/run" --exe build/release/mini-car-racing --model 7 --emblem 8 --level hard \
  --computers 7 --money 162000 --laps 4 --record-audio --finish "$d/control.txt"
```

For the [Stallion launch and exhaust check](../analysis/evidence/MCR-14-RESULTS.md#stallion-launch-and-nitro-exhaust),
use the same build. This buys the upgrades in the garage, holds the
accelerator from green and, in the Nitro case, presses the extra key
at tick 420. The Versus QA script uses bit `0x400` for that action.
`MCR_QA_INPUT_PACED=1` uses the live clock. The smoke script requests
`MCR_QA_VERSUS_MOTION` for snapshots every six ticks through tick 600.

```sh
d=$(mktemp -d analysis/raw/versus-stallion-XXXXXXXX)
for cars in 0 7; do
  for launch in stock upgraded nitro; do
    xvfb-run -a -s '-screen 0 640x480x24' python3 analysis/scripts/mcr-versus-frontend-smoke.py \
      "$d/$cars-$launch" --exe build/release/mini-car-racing --model 7 --emblem 8 --level hard \
      --computers "$cars" --money 162000 --laps 4 --stallion "$launch"
  done
done
```

For the focused Clang address and undefined behavior checks use a separate build.

```sh
san=build/mcr14-san
cmake -S . -B "$san" -G Ninja -DMCR_BUILD_VIEWER=OFF -DMCR_BUILD_TESTS=ON \
  -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -gline-tables-only'
cmake --build "$san" --target mcr_versus_tracks mcr_versus_replay mcr_versus_grid_shadow \
  mcr_cpu_driver_tests mcr_versus_results_tests mcr_versus_roster_tests mcr_cpu_parameters_tests \
  mcr_opponent_course_navigation_tests mcr_fun_vehicle_collision_pass_tests \
  mcr_vehicle_render_data_tests mcr_versus_seed_regression_tests mcr_time_trial_session_tests \
  mcr_original_physics_tests mcr_fun_destruction_effects_tests mcr_fun_rear_pool_tests
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
ctest --test-dir "$san" --output-on-failure \
  -R '^(cpu-parameters|cpu-driver|opponent-course-navigation|versus-results|versus-roster|fun-vehicle-collision-pass|vehicle-render-data|versus-seed-regression|time-trial-session|original-physics|fun-destruction-effects|fun-rear-pool)$'
for course in 0 4; do
  "$san/mcr_versus_tracks" /mnt/asphalt/datfile.dat --computers 7 --difficulty hard --course "$course" --max-ticks 16000
done
"$san/mcr_versus_tracks" /mnt/asphalt/datfile.dat --computers 7 --difficulty easy --course 30 --max-ticks 16000
```

### Fun capture v2

Use [the scenario registry](../analysis/qa_harness/fun_cases.py) to
record the script before launching the game. Each case declares the
roster, purchases, controls, seed, optional writes and expected events.
Keep each Wine run isolated and serial in the dedicated prefix. Start
with a fresh ignored directory. The gate references are optional local
menu templates. Omit the gate option if they have not been calibrated.

```bash
orig=analysis/raw/qa-harness
cases=analysis/qa_harness/fun_cases.py
refs="$orig/gate-refs/mcr13-r11-calib-armor-a"
python3 analysis/qa_harness/build_shim.py
bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt
python3 -I "$cases" capture r225 --gate-refs "$refs"
python3 -I "$cases" capture r225 --second --gate-refs "$refs"
python3 -I "$cases" repeat r225 --json
cmake --build --preset core --target mcr_fun_pair_replay
python3 -I "$cases" replay r225 --json
```

The default root is `analysis/raw/qa-harness/readiness`. Suffixes
`a` and `b` identify independent launches. Use `--root` for a separate
batch. Other repeat cases include `n1` and `n1-control` with two scripted
drivers starting on the grid. The prepared CSV producer rejects these
cases. To reproduce the independent update, run both input-only captures
as above, substituting the case name, and then run the following checks.

```bash
cmake --build --preset core --target mcr_fun_grid
for name in n1 n1-control; do
  python3 -I "$cases" repeat "$name" --json
  python3 -I "$cases" grid "$name" --json
done
```

Keep the corresponding ignored runner directories with the captures.
Admission verifies the smoke, display check and result logs there.
The [grid comparison](../analysis/qa_harness/fun_grid.py) receives an
export freshly generated from the course, roster, loadouts, initial seed
and controls. The producer records object slots in index order and tags
each gameplay and cosmetic draw by consumer. Matching the final RNG
state alone is insufficient. For unshielded scripted pairs the
[contact adapter](../analysis/qa_harness/fun_grid_contact.py) also
requires a hashed, consecutive close-pair trace. It checks motion and
pair snapshots and uses damage-timer resets to detect zero-amount
requests. Do not use this interpretation for shielded drivers or
extrapolate beyond the last recorded pair.

The `mcr.fun-grid.v3` projection compares each driver's sampled action
bits, equipment identities, levels, inventory, low-health state and an ordered
timeline of reactivations, pair requests, rear deployments and destructions.
Each event carries tick, phase, sequence, kind, actor, subject, amount
and block flag. On these unsaturated runs the reference derives deployment
from the charge decrease and newly occupied owner slot. The native
producer emits coordinator events directly. This rule cannot infer a
refused allocation in a full pool. Run the input-only cases with

```bash
python3 "$qa" oracle-suite --profile cached --case n2-p0 --case n2-p1 --case n2-both --case n2-recovery
python3 "$qa" oracle-suite --profile certification --case repeat-n2-recovery
"$py" "$qa" oracle-suite --profile cached --case e3-branches
```

### Shared state and equipment

For input-only grids the global manager appends all launches before
processing slot zero. Compare shot motion in call order, then the live
post-sweep slots. Match every observed pair and every probed projectile
predicate in order. Preserve failed contact tests, immunity and prior
hit masks. The [case list](../analysis/qa_harness/fun_cases.py) binds
purchases and input plans to required witnesses. A fresh empty press
is a sampled rising edge with zero charges. A held level alone does
not demonstrate rejection. N3 and E1 use the following diagnostics.

```bash
"$py" "$qa" oracle-suite --profile cached --case n3-busy --case n3-persistent --case n3-retarget
"$py" "$qa" oracle-suite --profile cached --case e1-layer --case e4-pool
"$py" "$qa" oracle-suite --profile certification --case n4-keep --case repeat-n4-keep
```

Use `capture NAME` as for R225 with the new shim and an empty destination.
Capture independent repeats with `--second` for `n3-busy`, `n3-persistent`
and `e1-layer`. Run `grid` for input-only scripts and `replay` for the
prepared deck pose. The deck diagnostic identifies triangles by their
ordered vertex indices. It observes the original candidates and uses
the pinned selector in isolation. The independent native path receives
the DAT and setup. For prepared runs, compare gameplay placements from
the initial grid even if pose comparison starts later. Keep cosmetic
coverage of prepared cases separate from the two streams on grid runs.

Keep uses its own single-process plan. With the same smoke and menu
prerequisites as Versus, record two launches in sequence.

```bash
python3 -m analysis.qa_harness.keep_capture
python3 -m analysis.qa_harness.keep_capture --second
```

Retain both sets of subject, pool and draw records. The second match
starts with a fresh input schedule and the continuing process RNG.
The original re-enters the same track from the rating screen. Test the
native reset shortcut separately. See [measured windows](../analysis/evidence/QA-STATE-ORACLE.md#shared-state-and-equipment)
for case IDs and limits.

For a low-level repeat, use `oracle-fun --pair-dir A --repeat-run B`.
The comparison is strict. Grid state is indexed at −2, the initial
coordinator step at −1, and post-update observations at 0 through the
declared final tick. The two initial samples cover cars, projectiles and
RNG. World objects start at tick 0. Check the manifest, exact config and
the captured event predicates before interpreting a divergence. The
initial clock argument to the gameplay seed routine is fixed by
`--oracle-seed`. An input-only run must have no preparation directives.

The [recorder](../analysis/qa_harness/shim/qa_fun_oracle.h) and
[reader](../analysis/qa_harness/fun_capture.py) define the little-endian
`FUN2` checkpoint. Each header has 17 words followed by the car regions
and the manager's ordered, variable-length array of active 48-byte slots.
The legacy eight-shot trace remains a prefix cross-check. The separate
RNG stream records ordinal, phase, update, kind, call site, pre-state,
counter, post-state and value. The pre-race seed is a separate record.
Only the [declared projection](../analysis/qa_harness/fun_repeat.py)
enters repeat comparisons. Never compare private pointer values or
interpret free-slot payloads as live objects.

The versioned purchase runner records hashes of all output channels,
including refill. V2 prepared exports require `oracle-fun --pair-dir DIR
--native BIN` to verify the producer, source manifest and CSV. The
prepared policy still checks the narrower paired fields. Its passing
result does not establish the equivalence of every new reference field.

## Enhanced graphics against Classic

Enhanced pictures differ from the original on purpose, so these checks use
Classic as their reference and support no claim about the original game.

```bash
python3 -m analysis.qa_harness.enhanced_graphics race 0 3 34 --art DIR
python3 -m analysis.qa_harness.enhanced_graphics menus parity-local-fun pointer
```

`race` drives Time Trial laps offscreen with the autopilot three times: Classic,
Enhanced on whole original pixels (640x480, original art) and Enhanced with
every feature at `--size`. The simulation traces must be equal row by row in all
three. The first two pictures may differ in at most `--limit` percent of
pixels, which covers rounding along car edges and in smoke. `menus` runs a
frontend scenario from `analysis/qa_harness/scenarios` in Classic and on whole
pixels, on a private Xvfb display. Its screen states, sounds and save must be
equal. If the scenario saves race frames at exact ticks, those are compared and
its race screen shots are not, because the clock decides their tick. Without local game data the tool prints `SKIP` and exits with 77.
Pictures go to `analysis/raw/enhanced-graphics` and to the scenario runner's
folder.

`mcr-frontend-scenario.py --window WxH` replays a scenario in a larger window and
moves its pointer positions with the picture. Give `xvfb-run` a screen of the
same size. `enhanced_graphics game --window WxH --art DIR` starts the game with
that window and with the generated art in `DIR`. To send the same scenario to the
original game, run `mcr_frontend_walk_original.py NAME=CAPTURES`. It understands
clicks, keys and the `press`, `move` and `release` of held buttons.

### The Moon jump

`python3 -m analysis.qa_harness.moon_jump` plays whole Championship races on course 35
from recorded keys, records all eight cars in the original and compares every tick
(`keys`, `capture`, `check`, `story`). `matrix` varies the jump in the port, and
`attitude` compares the flight with the original's instructions. See
[MOON-JUMP-PROGRESS](../analysis/evidence/MOON-JUMP-PROGRESS.md#reproduce).

### Shortcuts

`mcr_shortcut_drives DAT [COURSE...]` checks the [shortcut warning](SHORTCUT-WARNING.md)
of Enhanced with real cars. Eight computer cars race three laps, then one car leaves the
road at 12 places of a lap towards 24 others and drives back if it is told to. It exits
with 1 after a wrong message. `enhanced_graphics game warning,...` starts the game with
the message. Without that name the picture comparisons leave it out.

### Experimental League

Two checks cover the [21 new tracks](EXPERIMENTAL-LEAGUE.md). Both need the owner's game data.

```bash
cmake --build --preset release --target experimental-league-check
python3 analysis/qa_harness/experimental_league.py --keys build/release/experimental-league/keys \
    --out build/evidence/league --car 4
```

The first drives every track with all eight cars, without a window: once well, on every way
that a track offers, and twice recklessly to see whether a car can be lost for good. It runs the
simulation of the game with a driver that plans ahead by trying out key presses. It fails if a car
does not finish, leaves the ground more than six times a lap besides the jumps, or if the picture hides
one for more than a second. It also fails if a car shows through a road above it
(`mcr_track_studio overpasses COURSE...` checks that alone).

The second plays the found key presses in the real game on a private display. It starts from the
main menu, picks each track with the mouse, and waits for the game's own message at the finish. It keeps
pictures of the menu, the race and the result, and prints the record that the game has saved. `--car`
chooses one of the eight, `--every N` takes a picture every N ticks for a recording, and
`--option` passes options to the game.

`league_drive_metrics.py OLD NEW` replays the found key presses of all eight cars on two builds of the
tracks with the detector of the [live review](LIVE-TRACK-REVIEW.md). It prints side by side how often and how
long the cars leave the ground, how long they are over nothing or hidden, and how often they crash.
`--at TRACK:U:V:HEIGHT` does it for one place. This compares tracks whose shape has changed; the recorded
input of a player no longer fits those, since nobody steers.

`experimental_league_times.py --out DIR --original 1 9 --tracks 1 5` compares what a frame costs on
original courses and new tracks. `mcr_physics_digest DATFILE` prints one hash for each original
course and car after 90 s of random driving. Two builds with the same output have the same physics there.

### Frame times

With `MCR_QA_FRAME_TIMES=1` a race reports its frame times when it ends:

```text
frame_times=draw frames=... median_ms=... mean_ms=... p99_ms=... max_ms=...
frame_times=work frames=... median_ms=... mean_ms=... p99_ms=... max_ms=...
frame_times=tick ticks=... median_ms=... mean_ms=... p99_ms=... max_ms=...
frame_times=stats ticks=... median_ms=... mean_ms=... p99_ms=... max_ms=...
```

`draw` is the drawing and `work` is everything since the last picture was shown,
the simulation included. Both wait for the graphics card, so the numbers are
comparable between renderers but higher than in normal play. Measure a release
build on an idle machine, without vertical sync.

`tick` is one step of the simulation, and `stats` the part of it that the
[Driver Statistics](DRIVER-STATISTICS-REFERENCE.md) take. The second line is
only there when they are collected. Diagnostic runs collect nothing, so that they cannot
add to a career. Set `MCR_QA_DRIVER_STATS=1` to collect in them.

## Post-HUD full-frame capture

The shim also captures the complete 640x480 presentation after `FUN_0043c390`
draws the race HUD. The fail-closed hook `hud_unlk` sits at the HUD unlock call
`0x43d45e` and writes `frames_full/frame_full_NNNNNN.ppm` before the unlock;
the pre-HUD 640x460 frames remain unchanged for renderer comparisons.
`capture-original` exports the full frames to `<out>/frames_full/*.png` and
lists them in `manifest.json` (`frames_full_png`, `frames_full_dir`).

Compare the native Time Trial full frame against those captures with:

```sh
python3 analysis/scripts/compare_mcr111_hud_frames.py \
  --original-run analysis/raw/qa-harness/hud-valid-start \
  --out-dir /tmp/opencode/hud-valid-compare --ticks 0,120,240,360
```

Pass `--start-stage 3` for retained traces whose first record is already green
(the bridge and lap-finish runs). Without it the HUD shadow session runs the
countdown that the trace does not contain, and the running-time field is 3.00 s
behind even though the other HUD elements match.

The script renders the native viewer at `--size 640 480` with
`--drive --time-trial --best-time-centis` (or `--profile <AsphaltDuell.ini>`
to read the persisted 200-entry tick table) from the retained original replay
(exact-tick trimmed replays), then reports full-frame, HUD top-left, minimap,
times, status-strip, health-slot and background-region metrics and writes
original/native/4x-difference triptychs. The background region is the
alignment control; a valid-start replay keeps it near-exact so HUD residuals
are not confused with camera differences. The original replay's countdown
phase is not stored in the trace, so runs whose QA capture skipped the frozen
countdown (the default non-`allow_false_start` path) are not valid for
lamp/timer comparisons; use an `allow_false_start` scenario for those.

### MCR-11.1 full-frame fixtures

Retained scenario files used by the MCR-11.1 comparison battery:

- `analysis/qa_harness/scenarios/hud_valid_start_full.json` and
  `hud_countdown_full.json` - static HUD, timer/lap/health, lamp stages.
- `false_start_full.json` / `false_start_banner_full.json` - false-start
  damage, destruction and the `False Start!` banner blink. The 6-tick banner
  run (`false-start-banner`) pins the on windows reported in
  [the MCR-11.1 evidence](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md).
- `destruction_dense_full.json` / `destruction_dump.json` - destruction
  flash/fireball/smoke frames and the particle-manager dump (the latter uses a
  research-only shim dump; it is not part of the default capture path).
- `bridge_c10_arrow_full.json` - course-10 round trip with full frames at the
  native visibility-run occlusion windows. The retained original frames show
  the car visibly present at those ticks, which is why the native arrow
  condition was tightened to full-body coverage.
- `c4_ramp_jump_full.json` - course-4 ramp/booster jump with full frames at
  takeoff, apex and landing for the airborne HUD/scene comparison.
- `c4_bounce_full.json` - course-4 ramp/deck-bounce run with full frames around
  the tick-2801 fatal landing, for the non-false-start destruction lifecycle.

The **default destruction fireball** is the real 25-frame `BM15` sprite bank in
DAT resource 357, decoded at startup by
`parse_bm15_sprite_bank`/`find_bm15_fire_bank`; the type-1 record's `+0x18`
byte selects the frame, drawn with the original 4-bit alpha blend. It measures
0.737..1.040 full-frame MAE (background/effect 1.83..2.77) on the dense
frames, better than the former fitted overlay. The fitted overlay
(`render::draw_explosion`) is only the missing-bank fallback.
`MCR_DESTRUCTION_TEXTURES=1` selects the experimental DAT 138 textured
destruction billboards; the fitted 2D overlay is the fallback because that
path compares worse on the dense destruction frames.
`MCR_DESTRUCTION_OBJECT_DUMP=<dir>` selects the historical object-map QA path,
loading `scene_frame_000040_<obj>_0.bin` arrays 5..13 and
`scene_atlas_000040.bin`; that path treated the 52-byte face records as 8-bit
maps, so it is superseded and retained only as a control.
`MCR_DESTRUCTION_MESHES=1` selects the static-mesh QA path: the five debris
meshes are decoded at runtime from the pinned executable
(`parse_asphalt_duell_destruction_meshes`), flat-shaded at the recovered
particle positions, and composited with the fitted flame.
`MCR_DESTRUCTION_MESH_SCALE` (default 0.002) and
`MCR_DESTRUCTION_MESH_DEPTH_SIGN` select the mesh scale and painter order.
`MCR_DESTRUCTION_FIREBALL=1` adds the recovered object-10 16-vertex sphere as a
soft radial fire gradient (`MCR_DESTRUCTION_FIREBALL_SCALE`,
`MCR_DESTRUCTION_FIREBALL_LIFT`); it measures 1.40..3.36 and remains a
diagnostic experiment.
When `--drive-capture-at` targets are present, the replay loop now renders
every tick so captures land on the requested tick instead of the next 30-tick
render boundary.
`MCR_DEBUG_SHADOW_STATE=1` prints the HUD shadow car pose/velocity after each
replay step (useful for the post-destruction respawn presentation).
`MCR_DEBUG_ARROW_DUMP=1` makes the native viewer print
`arrow tick=<n> visible=<0|1> centre=<x>,<y> pos=<x>,<y>,<z>` while replaying;
`MCR_DEBUG_HUD_FRAME_DUMP=<path>` writes the composited 640x480 frame,
`MCR_DEBUG_MINIMAP_MASK=<path>` writes the decoded course minimap coverage as
a PGM for coverage-masked anchor/blend tests, and
`MCR_DEBUG_FORCE_HEALTH=<n>` overrides the displayed health for isolated bar
comparisons. A scenario with `"scene_dump": true` sets `SCENE_DUMP=1` in the
shim config; the shim then writes the destruction scene-object table, object
records, frame-pointer targets and shared atlas to the ignored `qa-io`
directory at each captured tick (research-only, used for the destruction evidence). These are QA
aids only.

## Alignment, steering sign, and branch behavior

- `native_adapter.py` uses exact CLI flag regexes on `mcr_race_viewer --help` so
  the harness supports `MCR-10` (`--original-drive-replay` + the per-tick
  `OriginalVehicleState` CSV including `pos_z`/`vel_z`/`push_ticks` and
  `--legacy-drive --legacy-drive-replay`) as well
  as `MCR-09` (`--drive --drive-replay`). When reading `MCR-10` diagnostic CSVs,
  uncast `uint8_t grip_state` raw bytes (`\x00`/`\x01`) are normalized cleanly.
- **Steering sign:** Canonical `AsphaltDuell.exe` and `MCR-10`
  (`MCR-ORIGINAL-REPLAY 1 1`) use `-1.0 = left`, `+1.0 = right`, whereas legacy
  `MCR-09` (`MCRTRACE,2,1`) uses `+1.0 = left`, `-1.0 = right`.
  `telemetry.py` negates steering cleanly whenever translating between formats.
- **Countdown gating & false starts:** In `AsphaltDuell.exe`, `FUN_00420fb0`
  counts through stages `0..2` across `360` pre-green ticks before stage `3`
  lights green; `dinput_qa_shim.c` freezes injected driving keys during stages
  `0..2` across all race types unless `ALLOW_FALSE_START=1` is requested.
  `compare_runs()` fails closed on empty, truncated, non-contiguous, non-finite,
  or accidental false-start runs.
- Because `AsphaltDuell.exe` writes `QaTelemetryRecord` at the end of each
  unfrozen physics step starting at `sim_tick_index = 0` (`planar_vx/vy` at
  `car0+0x738/+0x740`), while `mcr_race_viewer` logs its first post-step CSV row
  at `tick = 1` (`vel_x/y`), `comparator.py` aligns
  `Original[sim_tick_index = k]` with `Native[tick = k + 1]` and matches
  `frame_<k>.ppm` against `native_<k+1>.ppm`.
- **Telemetry record semantics:** `capture-original` manifests record
  `telemetry_semantics`. Version `2` (the current shim) reads the green/red
  arrow booster push counter `car+0xa54` in the `0xfe` slot (formerly the
  coordinator lap total at `coord+0x41420`; the driver lap copy stays in
  `reserved0` at `car+0xac8`) and the dynamics vertical velocity `car+0x748`
  in the `vel_z` slot (the gravity block `0x408dbb` and the landing transform
  `0x40a439/0x40a4c4` read and write `+0x748`; pre-semantics-2 captures
  carried the decaying `+0x720` seed-triple member there). `compare_runs()`
  enforces the `vel_z` and `booster_push_ticks` channels only when the
  original manifest declares `telemetry_semantics >= 2`; earlier captures
  keep their recorded field meanings. The `vel_x`/`vel_y` slots still sample
  the decaying `car+0x710/+0x718` seed triple and are never compared.
- Because `native_drive_loop` (`trace_paced`) runs up to 30 ticks per rendered
  frame, `native_adapter.py` automatically runs a trimmed replay whenever a
  requested capture tick jumps past an exact boundary, ensuring 1-tick accuracy.

## Safety guarantees

- Original `AsphaltDuell.exe` and `datfile.dat` on the read-only ISO mount are
  never modified; SHA-256 checks run before and after every Wine session.
- All 15 `.text` hooks verify exact `e8 <rel32>` target bytes in Pass 1 before
  mutating any instruction in Pass 2 (`install_hooks_fail_closed`).
- All outputs under `analysis/raw/` remain Git-ignored.
- Unit tests cover the 256-byte v1 and 512-byte v2 binary codecs (the v2
  record appends the per-tick driver movement/slope inputs — slope
  magnitude/azimuth, gravity/mass factors, lateral threshold, slip, wall-drag
  and mini-push state — used by the MCR-10 course-4 bounce diagnosis),
  replay trim/conversion, PNG
  triptych math, interactive handshake, and runner isolation without requiring
  canonical game assets. `telemetry_semantics` 3 in a capture manifest marks
  v2 records; v1 captures parse unchanged.

## Fun mode state snapshots

For a hash-pinned isolated original run, add `FUN_TRACE=1` to the QA shim
configuration. The shim writes at most 12,000 post-update snapshots to
`qa-io/fun_state.bin`. Each current record contains 23 little-endian 32-bit
words: coordinator tick, race type, countdown, course resource, participant
count, mode variant, score limit, configured time, remaining time, carrier
index, three raw float32 objective coordinates, carrier counter, finished
count, first car score, attribution, health, pending pickup index, selected
face, candidate count, RNG state and RNG call count. Signed fields use two's
complement. Earlier run `20261203T130340Z-1402390` used a 19-word record;
do not decode it as the current layout. Snapshots begin after race entry and
cannot show initial placement calls. The shim changes timing and input, so
label such runs instrumented. A snapshot reports state, not event causation.

`FUN_PREPARE_PICKUP=1` is an explicit research-only state preparation. Once the
coordinator tick reaches 500 in a flag variant with no carrier, the shim writes
the three car position doubles from the current objective position immediately
before the original update, then disables the option and records the action in
`shim.log`. It does not set score or carrier. Label the resulting run
state-prepared: the discontinuous movement can itself trigger swept collision
or crossing logic, and a post-update snapshot cannot isolate intermediate
events. Do not treat it as naturally driven gameplay.

`FUN_PREPARE_PICKUP_TICK=<n>` (default 500) moves the `FUN_PREPARE_PICKUP`
write to the first pre-update tick `>= n` (for example a countdown tick below
359). `FUN_PREPARE_PICKUP_APPROACH=1` adds one earlier write, at tick
`pickup_tick - 1`, that parks car 0 2.0 units in -Y from the objective. Both are
state-prepared research probes; they change only car position before the
original update. A +2.5 Y approach was tested and destroyed the car off-track,
so the -2.0 offset is the recorded setting.

`FUN_PREPARE_FATAL_FLAG_CONTACT=1` works together with
`FUN_PREPARE_PICKUP=1`: at the same prepared contact it also writes vehicle
health -1 and source 0, and enables lifecycle tracing. The original still
performs contact, destruction, scoring and loss. This is an artificial state,
not evidence of a natural fatal projectile or collision.

`FUN_PREPARE_KEEP_SCORE=<n>` is a separate research-only Keep probe. After an
original update has assigned carrier 0, awarded its pickup point and set the
carrier counter to 239, the shim replaces only that player's score with `n`
(`2 <= n < 100000`) and records the action in `shim.log`. It leaves the carrier,
counter and subsequent periodic scoring to the original coordinator. This
prepares a score baseline; the prepared points were not earned in the run. If
the original pickup does not produce the expected carrier, score and counter,
the preparation does not occur. Use `FUN_TRACE=1` and `FUN_LIFECYCLE_TRACE=1`
to establish the pickup, injected baseline and later score transition. Do not
describe a prepared high-score award as a natural long-duration Keep run.

`FUN_PREPARE_KEEP_CARRIER_DESTRUCTION=1` is a research-only Keep probe. With
`FUN_TRACE=1`, it waits until variant 2 has carrier 0 and player 0 score at
least 2, then writes health `-1` once immediately before the original update.
It does not set the carrier, score, inactive flag, destruction request, or
replacement position. The original vehicle and coordinator updates process
the resulting destruction. The initial contact may be prepared separately by
`FUN_PREPARE_PICKUP=1`; describe that run as state-prepared. The shim log must
contain `prepared carrier health after score 2` before the run is used.

`FUN_LIFECYCLE_TRACE=1` writes bounded post-update rows to
`qa-io/fun_lifecycle.bin` (at most 12,000 rows). Every row is 19 little-endian
32-bit words (76 bytes): coordinator tick, mode variant, countdown, course
resource, participant count, score limit, configured time, remaining time,
carrier index, three raw float32 objective-coordinate words, carrier counter,
player 0 score, player 0 health, player 0 active field `+0x795`, coordinator
byte `+0x3b708`, and raw coordinator dwords `+0x41014` and `+0x40fec`.
Signed values use two's complement. The final two dwords are retained raw and
should not be assigned additional meaning from this trace alone. The lifecycle
trace does not change game state. Pair it with `FUN_TRACE` and the shim log to
correlate prepared inputs with original post-update state; it is an instrumented
run, not unmodified gameplay.

`FUN_PREPARE_REFILL` is research-only. Value `1` moves the first car to
an active definition-10 object at tick 500; value `2` additionally injects a
front-slot factor, multiplier and empty count `(3, 4, 0)` at tick 499. Value
`3` moves the car at tick 650, allowing a previously purchased weapon to be
fired first. These are state-prepared runs, not naturally driven pickups. The
shim logs the injection; discontinuous movement may affect collision order.

`FUN_PREPARE_TIME_EXPIRY=1` is a research-only time-limit probe. In a
flag mode with a nonzero configured duration, it sets only remaining time to
zero immediately before the original coordinator update at tick 499. The
original update performs the timer decrement, finish check and subsequent
result flow. This is a prepared timer value, not evidence of a naturally
elapsed match or its terminal tick. The run is usable only if `shim.log`
records both race entry and the preparation.

`FUN_FINISH_TRACE=1` enables a read-only seven-word post-update trace from
coordinator tick 499 through the bounded 12,000-tick capture window. Each row
contains tick, finished count, finish timer, score limit, remaining time,
first-participant score and the next participant's active byte. It changes no
game state and is useful for natural minute-limit runs. `FUN_TRACE=1` separately
records the 23-word coordinator snapshots described above, up to the same
12,000-row bound. These hooks alter timing through the virtual clock; label the
run instrumented even when no game-state preparation is enabled.

With `FUN_TRACE=1`, `fun_refill.bin` contains bounded post-update snapshots,
`fun_object_pool.bin` captures the initialized object pool, and
`fun_weapon_defs.bin` captures ten initialized 56-byte weapon definitions,
including the cluster fragment at ID 9. Full projectile-manager snapshots
also include ticks 612 and 613 for the prepared cluster-expiry experiment. The
projectile trace records tick, active count, and two 48-byte projectile slots
for ticks 500–710. The projectile-edge call hook records tick, slot, face count,
the dword at slot `+0x2c` before and after that call, and position words at ticks
540–550 and 565–575. The second window brackets the captured ID-3 count drop
at tick 570. These values refer to the pinned executable; neither post-update
samples nor an individual call hook alone establish the whole collision
sequence. `front1` in telemetry scripts supplies the original left Control input.

`FUN_PREPARE_SWARMER=1` prepares front slot 1 with ID 5, one round and a
negative firing interval before coordinator tick 499. A scripted front-1
press then exercises the original trigger and projectile manager. This does
not verify garage purchase or naturally obtained ammunition; projectile
snapshots at ticks 504 and 510 capture all six slots.

`rear` (mask `0x80`) sends the original default left-Alt rear-weapon key;
this research input is not yet represented by native replay buttons.
The separate native frontend smoke input script uses mask `0x200` for its
rear-weapon action; these masks belong to different input formats.
`FUN_PREPARE_REAR=N` for N=1..5 prepares rear ID N-1 with two charges before
tick 499; actual trigger and object creation remain original. It records
`fun_rear_objects.bin` at ticks 498–640: each 19,216-byte little-endian row
has four u32 values (tick, rear ID, ammunition, latch), followed by the full
600-entry, 32-byte object pool. `FUN_REAR_TRACE_END` optionally changes the
inclusive end tick (default 640, maximum 4000), without changing game state.
The purchase runner requests the scenario end. Fun capture v2 starts this
channel at tick 0.
`FUN_PREPARE_REAR_CONTACT=1` also moves the
car 0.20 units from the first active object of the prepared ID at tick 525 and back to it
at tick 540; the shim does not change the object, health or attribution.
`fun_rear_contact.bin` contains four u32 values per tick: tick, glue current,
glue previous, and the recovery counter.
Both are explicit prepared experiments, not natural gameplay. The pair replay can mirror the standard-mine owner movement with `FUN_PAIR_REAR_OWNER_RETURN=1`; it writes only the car position at ticks 525 and 540 and fails if no standard mine exists. See the round 32 rear-contact evidence for the complete comparison command.
`FUN_PREPARE_CLUSTER_HIT=1` additionally moves the owner 0.06 units ahead of
the first ID-9 fragment at tick 660, only if its owner immunity has expired.
It changes no projectile fields and does not represent natural driving.
`FUN_PREPARE_CLUSTER_EDGE=1` instead changes the already-created cluster
mine's Y to -0.34 at tick 505 on world 41, preserving X and lifetime; it
captures eight projectile slots at ticks 612–720 and logs original edge-call
direction changes. This prepared object location is not natural gameplay.
`FUN_PREPARE_EXTRA=1` or `2` prepares extra ID 0 or 1 with three charges at
tick 499. `fun_extra.bin` records 29 little-endian words per update at ticks
498–850: tick, ID, capacity, remaining, boost timer, boost float bits,
current/previous action masks, EMP mask, health and six raw double values
(position XY, velocity XY and forward XY), then three raw doubles (position Z,
velocity Z and pitch) and the ground-contact byte as a word. Input and physics remain original;
this prepared loadout does not validate a garage purchase.
`FUN_EXTRA_TRACE=1` enables the same trace without preparing or changing the
loadout; use it to observe items purchased through the original garage.
The optional `FUN_EXTRA_TRACE_END` sets the final inclusive trace tick (default
850, capped at 10000); it does not change the game's state.

`FUN_PREPARE_MISSILE=1` prepares front slot 1 with ID 3, one round and
interval -1 before tick 499; the original executes the scripted fire.

`FUN_PREPARE_DISRUPTOR=1` prepares front slot 1 with ID 8, one round and
interval -1 before tick 499. With `FUN_PREPARE_PROJECTILE_HIT=1`, the shim
subsequently moves the shooter XY into the projectile path; the original
performs firing, collision, damage and projectile lifetime updates. These are
prepared states and do not verify a natural purchase or hit.

`FUN_PREPARE_QUANTUM=1` similarly prepares front slot 1 with ID 7, one round
and interval -1 before tick 499; the original trigger and projectile manager
then execute the scripted press. This is a prepared slot, not a garage purchase.

`FUN_PREPARE_POSE_TICK=<n>`, `FUN_PREPARE_POSE=<x,y,z,yaw,fx,fy>` and
`FUN_PREPARE_POSE_WEAPON=<id>` (MCR-13, research-only) place the car before the
original update at coordinator tick `n`: the six values are signed decimal
micro-units (yaw in micro-radians, so each double is `v / 1000000.0`), the car
position, yaw, forward XY and planar velocity are overwritten, and front slot 1
receives weapon `id` with one round and interval -1 (valid IDs 0-8). The original
trigger, `FUN_00411390` and the projectile manager then run unchanged when a
scripted `front1` press (`KEY=...:0x40`) arrives. The pose is a prepared state:
the car is not driven there. `FUN_PROJ_STATE_TRACE=<end>` (with
`FUN_PROJ_STATE_FROM=<tick>`, default the pose tick) writes
`fun_proj_state.bin`: one 472-byte row per tick after the original update, holding
tick, active count, slots written, the car pose words (position, yaw, ground Z,
planar velocity, forward) and the first eight raw 48-byte manager slots. Slot
layout: float32 position XYZ at `+0`, direction XYZ at `+12`, speed `+24`, ground
height `+28`, weapon ID (int8) `+40`, layer (int8) `+43`, lifetime (int16) `+46`.
With `FUN_TRACE=1` the FUN_00412ad0 edge hook also writes
`fun_proj_edge_calls.bin` (32-byte rows: tick, slot, candidate count, lifetime
before and after the original call, post-call XYZ). `FUN_PROJ_STATE_TRACE` also
installs a call-through at the FUN_00412190 ground-routine call site `0x4118c5`
(`fun_proj_ground_calls.bin`, same 32-byte layout: tick, slot, count, lifetime
before and after, stored ground height before and after, slot Z after). These
two logs attribute a lifetime change to the edge or the ground routine; they do
not expose the face float that the ground routine compares. Both files are
instrumented research output and the hooks never alter the original's control
flow. The driver `analysis/qa_harness/fun_prepared_pose_run.py` builds the batch
config, runs the isolated runner with the world-N CTF route and writes
`manifest.json`. `analysis/qa_harness/fun_proj_compare.py` decodes the traces and
compares them with `analysis/qa_harness/fun_proj_native_replay.cpp`. The native
replay starts from the car words the original recorded at the tick before the
fire update, passed as exact double bit patterns. It also applies the 6-tick
input-poll alignment: a key at tick F first acts at the next multiple of 6. The
commanded pose is not the car state the original holds, because its yaw is
quantised right after the pose write (for example 0.4 rad became 0.3999855 rad).

The owner-contact ellipse comes from the vehicle model, and the model is selected,
not assumed. `fun_proj_compare.py` reads the car's collision-ellipse words
(`+0x7e0/+0x7e4/+0x7e8`) from `fun_launch_car.bin`, probes models 0–7 with the replay
(`FUN_PROJ_PRINT_ELLIPSE=1`) and requires exactly one match. It passes that index as
`FUN_PROJ_VEHICLE_MODEL`, and `compare_summary.json` records `vehicle_model` and
`snapshot_ellipse`. The prepared runs select model 0; a model-2 ellipse breaks the owner
immunity sequence (MCR-13 D4).

`FUN_PREPARE_HOMING=1` prepares the same fields for ID 1. A one-player run
can capture its no-target trajectory; it cannot verify acquisition or pursuit.

`FUN_HOMING_TARGET_XY=<six micro-unit values>` (MCR-13, research-only) overrides
the three fixture positions of the homing probe above. The default fixtures lie
behind the shot in the world-42 pose and do not steer it; the MCR-13 run
`mcr13-w42-homing-target` uses `5600000,3900000,5800000,-1800000,5480000,-3000000`.

`FUN_FACE_TRACE=1` (MCR-13, research-only) installs a call-site hook at
`0x41225f` (call to the height helper `FUN_00412430` on the containing-face path).
It writes `fun_proj_face_calls.bin` (32-byte rows: tick, slot index, third argument,
table entry before the call, returned height, stored ground before the routine,
table entry after the call, reserved). The hook does not change the original's
control flow; the state trace of a face-traced run is byte-identical to the
untraced run.

`FUN_HOMING_TARGET_PROBE=1`, together with `FUN_PREPARE_HOMING=1`, enables
a research-only call-site hook during ticks 504–510. It supplies three fixed
active synthetic target records to the original homing step and immediately
restores the actual participant array and count afterward. No real participant
is added; this does not reproduce natural multiplayer behavior. The hook
writes `fun_homing_target.bin`: seven 60-byte little-endian rows, each with
the coordinator tick followed by seven float32 words before the original
call and seven after it, in position XYZ, direction XYZ, speed order. See the
[homing evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#id-1-homing-missile-static-target-selection-and-solo-launch)
for the coordinates, trace hash, and validation limits.

For ticks 559–561 the same hook also writes `fun_edge_motion.bin`: each
60-byte row contains tick, projectile slot, candidate-face count, then six
raw float32 words for position and direction before the edge call and six
after it. This bounded trace is intended to identify whether the edge call
changes the sampled Plasma direction; it does not identify the chosen edge.
At tick 560 for slot 0, `fun_edge_candidates.bin` additionally stores a
two-word tick/count header followed by up to 32 existing 28-byte candidate
face records. The hook rejects null entries. This snapshot is private research
data, and its ordered candidates alone do not identify the edge selected.

`FUN_TRACE=1` also writes one `fun_launch_car.bin` snapshot of the first
vehicle fields `+0x560..+0xa7f` at post-update tick 504, if reached. This is
a bounded raw research snapshot of vehicle state and needs offset-aware
interpretation alongside the projectile trace; it is not a complete event log.

The native Fun smoke script accepts `--laser-fixture` to buy the Laser in its
isolated synthetic profile and fire front slot 1 with a tick-indexed input. Its
`--laser-physical` variant buys the same item and sends the selected default
left-Control key through the private display; it runs the simulation at real
time. Both check ammunition consumption and two initial projectiles in the
native log. These tests do not verify the other weapons or vehicle damage.

`FUN_PREPARE_PROJECTILE_HIT=1` is an optional research-only preparation for a
scripted Laser run. At coordinator tick 520, if two projectiles exist, it moves
the first car in XY onto their path before the original update and logs the
injection. It does not change projectile fields, hit masks, health or ownership.
The discontinuous car movement makes this a prepared self-hit experiment, not
natural driving or evidence of a multiplayer combat score.

Value `FUN_PREPARE_PROJECTILE_HIT=2` performs that same repositioning and
sets the protection byte `+0xb8c` to 1 before the update. The optional
`fun_shield.bin` records tick, post-update protection byte and health for
ticks 520–525. This is a synthetic protection state and must not be described
as an item bought in the original garage.
`--armor-fixture` selects a compatible car and buys both Laser and Active armor
in the native garage; it asserts that the race starts with one round and one
protection charge, then fires with scripted input. This is an integration
smoke check, not a natural original pickup or shield-refill comparison.

Value `FUN_PREPARE_PROJECTILE_HIT=3` requires two actual participants in the
original session. At tick 520 it places participant 1 in participant 0 Laser
path and sets participant 1 health to 30. It records post-update tick, both
scores and health values, victim attribution and active byte, and participant
count in eight-word little-endian `fun_duel.bin` rows through tick 800. This
preparation changes victim health and position, not projectile ownership or
score; label the result as a prepared two-participant experiment.
`--machinegun-fixture` buys the standard machine gun and uses the tick-indexed
front-slot input to check the first three ammunition decrements and their
24-update spacing. This checks native integration only; the original trace and
its comparison boundaries are documented separately.

`--plasma-fixture --mode capture --track-count 1` buys display cell 3 (weapon
ID 2) through the native garage and verifies one consumed round and one
projectile at tick 400. The companion `fun_mode_session` regression checks the
native reflection against a synthetic vertical edge. The separate canonical
world-41 asset regression compares original and native XY position, XY direction and
lifetime at ticks 504, 559, 560 and 561, spanning one original direction
change. A subsequent pre/post hook observes the direction change inside
FUN_00412ad0; the selected edge was not recorded.

`--missile-fixture --mode capture --track-count 1` buys display cell 3 (weapon
ID 3) and verifies the tick-400 firing event consumes its single round and
creates one projectile in the integrated native race path. The companion
`fun_mode_session` regression checks the captured row, horizontal launch
direction, six-update speed/lifetime and speed cap, and matches the first
seven world-41 projectile samples at original ticks 504–510. The original
projectile count falls from one at tick 569 to zero at tick 570. A second
run's post-call hook at `FUN_00412ad0` records slot 0's signed lifetime changing
from 32701 to -1 on that tick, directly observing edge-handler expiry for the
shot. The same hook row records post-call XYZ
`(5.482646465, -0.225300953, 0.0299999993)` and nine candidate faces, but not
the selected face/edge. Pinned x86 instructions rewind XYZ to the segment-edge
intersection before calling `FUN_004128f0`; the native canonical world-41 replay
matches the tick and X/Y. The integrated native path also matches original Z
through tick 569; the removed shot's exact contact state remains unverified.
The route wrapper
also rejected one redundant intro click before later route inputs completed.
This is bounded evidence, not full missile parity. See
`analysis/evidence/FUN-MISSILE-ACCELERATION.md`.

`--disruptor-fixture --mode capture --track-count 1` buys display cell 4
(weapon ID 8) and verifies that firing consumes one round and creates two
projectiles in the native manager. The portable `fun_mode_session` regression
also uses explicit prepared targets to check ID-8 damage, persistence after a
hit, and its participant hit mask. An original stationary Streetcruiser run
now matches both native projectile slots at ticks 504–510; multi-participant
impact remains unobserved. See
`analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md`.

Combine `--missile-fixture --ammo-pickup-fixture` to buy and fire ID 3, then
exercise the definition-10 Ammo Up contact. The smoke checks one consumed
round, prepared contact with an empty one-round slot, restoration to capacity,
and sound event 419. The pickup position is prepared in the native test; this
is not a natural collection run or an original-versus-native comparison.

Value `FUN_PREPARE_PROJECTILE_HIT=4` moves the first car into one active
projectile at tick 520 without changing its health or the projectile. Value
`5` requires two participants, prepares the victim as in value `3`, and sets
the source score to one below the configured score limit. The latter records
seven-word post-update rows in `fun_finish_trace.bin`: tick, finished count,
finish timer, score limit, remaining time, source score and victim active
byte. Both are explicitly prepared scenarios; value `5` is not evidence that
the preceding points were earned naturally.

`FUN_PREPARE_LIMIT_PICKUP=1`, used together with `FUN_PREPARE_PICKUP=1`,
sets the first car score to one below the configured score limit immediately
before the prepared flag contact. It does not directly set finished state; the
original contact, scoring and finish logic still run. It enables the same
bounded finish trace and must be identified as a score- and position-prepared
scenario.

The native frontend smoke accepts `--mode capture --objective-fixture
--finish-fixture --track-count 1`. This sets the native test session score
limit to one, uses the existing prepared flag contact and crossing, and checks
that normal score-limit termination reaches `Race results` followed by
`Overall Rating`, and the Fun course selector. It does not change normal session settings or prove the
original behavior without the separately documented original captures.

For UI-route experiments `FUN_PREPARE_LIMIT_PICKUP=2` instead directly sets
the score to the configured limit at tick 499. It leaves the finish and UI
logic to the original game, but is not evidence of a capture or of naturally
achieving that score.

The same `--finish-fixture --objective-fixture --track-count 1` scenario
accepts `--mode keep` and checks the prepared Keep scoring and result route.

`FUN_PREPARE_SELF_DESTRUCTION=1` is a research-only Deathmatch probe. At
tick 400 it sets the solo car health to -1 and source to itself, leaving the
original coordinator to process destruction. The post-update
`fun_self_matrix.bin` rows contain tick, health, source, self matrix entry,
lap fields, finish-lock byte, active byte and score. This directly prepares a
destruction and attribution; it is not evidence of a naturally delivered hit.

`FUN_PREPARE_SELF_DESTRUCTION=5` uses the same preparation at coordinator
tick 100, before green, and writes the same `fun_self_matrix.bin` layout.
It prepares health and source only, leaving the lap fields, finish lock,
countdown and matrix to the original. It is not a natural damage event.

`FUN_PREPARE_SELF_DESTRUCTION=3` is a separate cleanup probe. Before tick
400 it prepares health -1, source 0, electronics mask 1, first electronics
counter 360 and protection byte 1. After each original update through tick
525, `fun_destruction_cleanup.bin` records six little-endian 32-bit words:
tick, health, active byte, electronics mask, first counter, protection byte.
The setup is synthetic; it does not establish a natural cause of destruction.

`--mode deathmatch --finish-fixture --track-count 1` runs a bounded native
one-minute solo match and verifies the results, rating and course-selector
sequence without creating an opponent. This is a native integration test;
the reference result and self-destruction runs use prepared original state.

When `--capture-output` is combined with `--finish-fixture`, the smoke test
uses ImageMagick `import` on its private Xvfb display to save the results
and rating screens. The ordinary finish checks do not require `import`.

`FUN_RNG_TRACE=1` enables fail-closed call-site hooks for the conditional
seed call and the initial-item, flag and replacement-item placement draws. It records at most 512
five-word rows in `fun_rng_calls.bin`: call site, RNG state before, call
counter before, state after and returned value; for the seed call the last
word is the seed and the counter column is zero. The original routines still
run. Calls at other sites are not logged, so gaps in counters indicate
intervening draws rather than a complete global RNG trace.

`FUN_PREPARE_REFILL=4` prepares the first active definition-9 contact and
sets the car health to 20 immediately before the original update. It is a
damage- and position-prepared repair experiment; it does not establish a
naturally driven pickup. `fun_state.bin` records post-update health.
`FUN_PREPARE_ARMOR_LOW_HEALTH=1` separately sets health to 20 at tick 490 so
the original low-health latch can update before a later prepared contact.
`FUN_ARMOR_PICKUP_TRACE=1` records four post-update u32 words at ticks 480–520:
tick, maximum health, current health and the `+0xa14` latch byte. The trace is
read-only; the health preparation and any refill preparation are explicit
state injections.

Native `--mode capture --repair-fixture --track-count 1` prepares health 20
and contact with a definition-9 object, then checks that health reaches the
vehicle maximum. The smoke uses `MCR_QA_FUN_RNG_SEED=1` for repeatable
placement; the app normally seeds from a monotonic millisecond clock. The
fixture does not represent a naturally driven pickup.

`--mode capture --ammo-pickup-fixture --track-count 1` buys the level-one
Laser, fires it through the native trigger/projectile path to consume its one
round, then prepares only the car's contact with an ammunition object. It
checks that the actual pickup restores the round and requests native sound
event 419. This verifies native firing-to-pickup integration, not original
runtime parity or naturally driven collection. The repair fixture checks sound
event 420. These validate event requests, not acoustic equivalence.

## Purchased-upgrade runtime runs (MCR-13)

`FUN_UPGRADE_TRACE=1` (research-only, off by default) makes the shim write
`qa-io/fun_upgrade_car.bin`: car bytes `0x700..0xb0f` (0x410 bytes) at the
post-update coordinator tick 504. It covers the solver output (`+0x730`), top,
drag, roll and acceleration (`+0x848..+0x868`), the divisor `+0x8b8`, health
(`+0x904/+0x908`), nominal speed (`+0xaa8`) and the fourth-argument slot
(`+0xac0`). The existing `fun_launch_car.bin` ends at `+0xa7f` and does not reach
these fields. The shim changes no game state.

`analysis/qa_harness/fun_upgrade_runtime.py --name RUN --model M --motor A --tires B --armor C`
drives the original Fun Capture the Flag route on world 41. It sets the Fun options
money to high (needed: the default garage has 200 credits and purchases fail with
"Not enough money!"), selects the car with `>` in the vehicle selector, buys levels
in the championship garage, and runs a batch to tick 520. Garage clicks are spaced
by `--gap` seconds (default 3). Four seconds were needed for a 3/3/3 purchase (a
3-second gap stalled the menus in one run). It backs up and restores the isolated
prefix profile, and writes a compact `manifest.json` (requested levels, click
schedule, decoded snapshot, hashes) under the ignored `analysis/raw/qa-harness/RUN`.
`analysis/qa_harness/upgrade_runtime_compare.py RUN ...` compares the snapshot
with `from_model_index` through `analysis/qa_harness/upgrade_native_dump.cpp`
(build against `build/dev` as its header documents). Evidence:
[MCR-13 upgrade formulas, Runtime parity](../analysis/evidence/MCR-13-UPGRADE-FORMULAS.md#runtime-parity-purchased-levels-2026-12-07).

These are purchased-state runs: the purchases and driving are the original game's,
but the route, the level clicks and the snapshot are QA instrumentation. Models 0 to 7
are covered at purchased levels (models 4 and 6 added 2026-12-07). The driver expects
the clean prefix profile: a profile left in the two-driver Deathmatch seed by an
earlier run sends the single-player route nowhere (no snapshot, runner timeout). Check
the backup hash in `manifest.json` (`profile_sha_before`) before a run.

`--time-trial --model M` (levels must be 0/0/0) runs the Time Trial route instead.
Time Trial has no garage purchase, and its observed loadout is engine 2, tire 2,
armor 0; see the MCR-13 evidence note. The 4-second click gap is the minimum used;
a 5-second gap stalled before the race in one run.

`--special N` (N = 1..4) also buys one garage special before the back click:
the Special tab at (572,357), then list cell N at x = 54 + 66 * (N - 1), y = 402.
Cell 1 is Ram-Booster (3300), cell 2 Active armor (4000), cell 3 Jumpjets (routed to
the Extra slot) and cell 4 Nitro. The run writes `fun_upgrade_special.bin` (bytes
`0xb00..0xb8f` at tick 504, from the `FUN_UPGRADE_TRACE` hook), decoded as
`+0xb08` (Ram-Booster), `+0xb09` (Active armor) and `+0xb8c` (protection byte) in
`manifest.json` as `observed_special`. Use `--gap 4` for a purchase. Observed:
`mcr13-special-ram-m2-a` (cell 1, model 2) and `mcr13-special-armor-m2-a` (cell 2,
model 2); see the MCR-13 Ram-Booster evidence.

## Wall-aware route driver for natural CTF (MCR-12)

`analysis/qa_harness/fun_ctf_route_driver.py` drives a natural one-player CTF
run on the isolated runner. It reads only `telemetry.bin` and `fun_state.bin`,
sends 6-tick steering/throttle steps, and never writes game state. The route is
planned over the drivable face graph of the decoded course, so the car follows
the corridor instead of heading straight at the objective. The run uses the
synthetic profile fixture, restored by hash afterwards. The shim writes one
`frames/` and `frames_full/` PPM pair at each interactive step's stop tick, whatever
`CAPTURE_EVERY` or `RENDER_STRIDE` say (about 1.8 MB per step). The driver deletes
the PPMs in both directories after every step, so none persist; the bytes removed
are recorded in `events.jsonl`.

Controller parameters (final revision, `fun_ctf_route_driver.py`): lookahead
0.5 course units along the polyline; steering deadband 0.10 rad; brake-and-reverse
turn when the heading error exceeds 1.2 rad, ending below 0.5 rad; replan only
when the car is more than 0.6 units from the polyline or the goal changes; stuck
recovery when the car moves less than 0.08 units in 60 ticks and the goal is more
than `RECOVERY_MIN_GOAL` = 0.25 units away. Earlier revisions used 0.6, which left
a car that stopped 0.31 units short of a flag unrecovered (world 51); the 0.25
setting recovered that case in one run (MCR-12 evidence).

Prerequisites (ignored local data):

```sh
# 1. Build the native dump tool against the existing dev libraries.
cmake --build --preset dev
c++ -std=c++20 -O1 -Iinclude -o /tmp/course_graph_dump \
    analysis/qa_harness/course_graph_dump.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
# 2. Dump the courses (read-only DAT) into the ignored graph directory.
mkdir -p analysis/raw/qa-harness/course-graph
/tmp/course_graph_dump /mnt/asphalt/datfile.dat 44 > analysis/raw/qa-harness/course-graph/course44.txt
/tmp/course_graph_dump /mnt/asphalt/datfile.dat 51 > analysis/raw/qa-harness/course-graph/course51.txt
# Other worlds (42, 43, 45-50) use the same command with their resource number.
# 3. Offline planner checks (no Wine).
python3 -m unittest analysis/qa_harness/test_fun_course_route.py
```

Run: `python3 analysis/qa_harness/fun_ctf_route_driver.py --world 44 --captures 3 --max-tick 6900 --name <run-dir>`.
`--mode keep --world 44 --awards 3 --max-tick 4000` drives the same route with the
Keep mode and the default Score limit (slider value 1, stored limit 10), holds the
car neutral after the pickup, and stops after the requested number of periodic
awards. The CTF route selects Minutes (stored configured time 7200), not Score.
The isolated smoke test must pass first (`run-mcr03-wine.sh --smoke-only`);
the runner executes it before the game starts. The session writes `events.jsonl`
(start, route, pickup, score, carrier_lost, recovery, done) and
`route_summary.csv` (every 60 ticks) under `analysis/raw/qa-harness/<run-dir>/`.

Score-limit CTF (MCR-12, 2026-12-07): the repository CTF route stores the Minutes
limit. A Score-limit CTF run needs the Score radio `(199,193)` in place of the
Minutes click `(199,225)`, with the slider click `(245,299)` after it, in the
Keep route's order. The repository driver has no such option; the runs used an
uncommitted wrapper that imports it unchanged. At the default slider the stored
score limit is the slider value times one, so the first capture ends the match.
Evidence: [NATURAL-PICKUP](../analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md),
Score-limit section.

Two cautions for placement checks. Read `fun_state.bin` on every update rather than
the driver's 6-tick samples, which can lag an event by up to six ticks.
`analysis/qa_harness/fun_candidate_probe.cpp` prints X and Y only, so an XYZ check
needs a local copy that also prints Z. `--mode keep --awards N` counts the pickup
point as the first award, so `--awards 2` stops after one periodic award.

Planner facts (`fun_course_route.py`, observed in the dumps): worlds 44 and 51
each have one layer, one connected face component, and no cross-layer
neighbor links. Their face graphs are near-trees (world 44: 450 faces, 448
barrier edges, 451 undirected links). Waypoints are start, shared-edge
midpoints along the Dijkstra face path, then goal. Each leg is inside its
faces by construction and is checked by `validate_route`.

Car-face location uses geometry (point-in-triangle over the faces), not the
telemetry `ground_face_idx`. In the earlier world-44 and world-51 runs the
`ground_face_idx` field matched the geometric face in about 6 percent of rows
(428 of 6901 in world 44). The `current_layer` field equals the geometric face
in every world-51 row but only about half of the world-44 rows (the rest read
127). Its semantics are unresolved and it is not used by the controller.

World-50 lane hold (MCR-12, 2026-12-07): `fun_ctf_route_driver.py --lane-hold` is
opt-in and leaves the default controller unchanged. While the car holds the flag and
a barrier edge lies within 1.2 units (heading error at most 0.5 rad), it corrects
lateral offset from the planned polyline with a steer pulse followed by an opposite
pulse, and otherwise drives straight. Without the flag the controller is the one
used for the earlier worlds. A lane hold on the flag leg (no carrier) failed on a
low-flag placement (run `mcr12-ctf-score-w50-lane1`, 55 recoveries, no capture). With
the carrier gate, the Score-limit capture on world 50 passed
(`mcr12-ctf-score-w50-lane2`). The upper-corner stall was not re-tested on the upper route.
Evidence and unresolved limits: [NATURAL-PICKUP](../analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md),
world-50 section. Run with the Score wrapper as in the Score-limit section above, adding
`--lane-hold`. The wrapper is not committed.

## Two-driver Deathmatch car contact (MCR-13)

`analysis/qa_harness/fun_duel_run.py` builds a two-driver original Deathmatch
fixture on world 41 and steers participant 0 into a stationary participant 1.
It needs the canonical executable, DAT and the built `dinput.dll` (`build_shim.py`),
and the read-only ISO at `/mnt/asphalt`. Steps:

1. Build the shim with the collision probe and the native replay tool:

   ```sh
   python3 analysis/qa_harness/build_shim.py
   c++ -std=c++20 -O1 -Wall -Wextra -Iinclude -o analysis/raw/qa-harness/bin/collision_native_replay \
       analysis/qa_harness/collision_native_replay.cpp \
       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
   ```

2. Run the fixture. The script seeds the isolated prefix profile with two
   synthetic drivers, `Alpha` (participant 0, emblem 0) and `Bravo` (participant
   1, emblem 4), and sets players `[0, 1, -1, -1]`. It then follows the menu route
   (`ROUTE` in the script): multiplayer entry, split-screen Ok, Fun options,
   Deathmatch radio at `(319, 96)`, then each driver's vehicle selector and
   championship menu, the course selector and the start click. Participant 0
   is steered with 6-tick STEP commands toward participant 1 by the heading-error
   controller from `fun_ctf_route_driver.py`. The prefix profile is backed up
   first and restored by hash afterwards. Run it with the environment unset:

   ```sh
   env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER \
     python3 analysis/qa_harness/fun_duel_run.py --name RUN --timeout 900
   ```

   Options: `--ram-booster P --ram-tick T` (prepared state, see below),
   `--diagnose --capture-at S ...` (menu route with root-window captures and no
   stepping, for route debugging), `--start-timeout`.

3. Compare the captured contacts with the native port:

   ```sh
   python3 analysis/qa_harness/collision_compare.py analysis/raw/qa-harness/RUN \
     --json analysis/raw/qa-harness/RUN/collision_compare.json
   ```

The shim writes `qa-io/fun_collision_calls.bin` only with `FUN_COLLISION_TRACE=1`
(set by the script). Each row covers one ordered pair closer than 3 units: tick,
car indices, then the 0x418-byte car blocks from `+0x6f8` before and after
`FUN_0040d9b0`. `FUN_PREPARE_RAM_BOOSTER=P` and `FUN_PREPARE_RAM_TICK=T` set
participant P's source byte `+0xb08` once, at the first update at or after T. That
is research-only prepared state, not observed in any original race.

Route note: the menu sequence is timing-sensitive. A first attempt with 4-second
gaps stalled on the second driver's `Choose your car` screen when the `Buy car`
click at 87 s landed early. The current route uses 6-second gaps from 76 s. The
diagnostic captures showed the race entered at tick 0 (`STATE=PAUSED`,
course 41) with both participants in `fun_duel_pose.bin`.

Results (2026-12-07): both runs contact at ticks 468 and 497; damage amounts,
positions, yaw and grip match `resolve_vehicle_collision` within 2.2e-8 after the
restitution fix. The prepared Ram-Booster run gives damage 22 at tick 468, matched.
Evidence: [MCR-13 car collision](../analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md#runtime-capture-two-driver-deathmatch-2026-12-07).
Mine, oil, glue, EMP-mine, Disruptor, EMP-Missile, Swarmer and Homing contacts
with a second driver were not captured: they need P0 garage purchases and a
second participant placed in the projectile path, which this fixture does not do.

Not in the repository: the prefix profile, the canonical media and the captures.
The synthetic profile contains only the two fixture names.

Correction (observed, 2026-12-07): the shim gives every local driver the same
keyboard state, so with the default bindings participant 1 mirrors participant 0's
arrows. In `fun-duel-contact-b` and `fun-duel-contact-ram0`, participant 1 moves in
lockstep with participant 0 (constant 0.63-unit offset) once participant 0 starts
driving, so "participant 1 receives no input and stays on the grid" was wrong for those
runs. `fun_duel_run.py` now seeds driver 1 with W/A/S/D, Z (front 1) and X (rear)
(`P1_ISOLATED_BINDINGS`); in `fun-contact-emp-c` participant 1 stayed at its grid pose
for the whole run. The new runs also record `FUN_DUEL_EMP_TRACE` (both participants'
health, damage source, EMP mask and counters, glue flag, velocity; `fun_duel_emp.bin`,
shim gated, read-only) and `FUN_PROJ_STATE` (projectile slots).

Purchase option: `--buy weapon:N` (list cell 1..9), `--buy defense:N` (1..5; 5 is the cluster mine) or `--buy special:N` (1..4, Special tab) buys, or `--buy none` runs the same route with no garage purchase (control)
for P0 through the garage after setting Fun options money high (click 555,259).
The purchase driver `fun_purchase_contact_run.py` adds `--model N` (0..7, default 0),
which steps P0's car first; weapon 6 needs model 4, 5 or 6. The
`--attack front1|rear` policy coasts and pulses the key once P0 is aligned inside
`--fire-range`; `--fire-min` opens a standoff first.

Limit found: the grid start leaves participant 0 about 0.63 units from participant 1,
with a barrier about 0.5 units to the east. Neither a reverse back-off (hit the
barrier in `fun-contact-emp-b`) nor a forward arc (`fun-contact-emp-d`) reached a
standoff distance, so no projectile reached participant 1 in four pilots. The
projectile contacts listed above remain uncaptured by the interactive driver.

### Prepared standoff and per-driver input (MCR-13, 2026-12-07)

`analysis/qa_harness/fun_standoff_run.py` runs the same two-driver route in batch
mode. It places P0 with `FUN_PREPARE_POSE` (car 0 only) at an initial pose, gives
it one round of a front weapon in slot 1 (`FUN_PREPARE_POSE_WEAPON`) and holds the
scripted front-1 key. Those are initial conditions only; the shim writes no damage,
health, score or projectile field, and the manifest is labelled as prepared.

The shim has a per-driver input key, `P1KEY=START:END:0xMASK` (batch only). It uses
the same `QA_KEY_*` masks as `KEY` and sends them as the keys driver 1's seeded
bindings read (W/A/S/D, Z front 1, X rear). Driver 0 keeps the arrows, so the two
drivers can be steered independently. With no `P1KEY` span driver 1 is parked.
The shim and runner were rebuilt with this key; the `P1KEY` path is recorded in
the evidence note below.

Observed results (world 41, Deathmatch fixture):

- **EMP-Missile hit on an opponent (`mcr13-standoff-emp-d`, observed with prepared
  initial condition).** P0 at its own grid cell (5.482646, -2.439214) facing
  -X, with weapon ID 6 prepared at tick 499 and the front key held 500..506.
  The missile flew west and P1 (parked at 4.852646, -2.439214) lost 10 health at
  tick 531 (60 to 50), with damage source 0 recorded. `fun_duel_emp.bin` then shows
  the EMP flag (+0xa1c) set to 1 and the EMP counter (+0xa20) at 360 at tick 531,
  decreasing by one per tick (291 at tick 600, 51 at tick 840, 0 at tick 891, flag
  cleared at tick 892). The P1 x velocity is damped by the EMP. Not yet compared
  with a native replay.
- **P1 scripted input (`mcr13-p1key-left-a`, `mcr13-p1key-up-b`).** See the
  per-driver input status below.

Blockers and failed pilots (recorded per the three-pilot rule; no further pilots
were run on these paths):

1. **Standoff geometry.** The grid platform is isolated. P0 placed 6 units behind P1
   (`mcr13-standoff-emp-b`, pose y=-8.44) was destroyed at the pose tick (health -1,
   source 0). P0 placed 6 units ahead of P1 facing back (`mcr13-standoff-emp-c`,
   y=+3.56) sank from z=0 starting at tick 499 and was destroyed at tick 531 (z
   -0.117), so it was off the drivable surface. The only on-track standoff was the
   close shot from the grid cell (distance 0.63), which is a contact-range test, not
   a standoff. `mcr13-standoff-emp-a` did not reach the race (menu timing, runner
   timeout), so it is not evidence.
2. **Per-driver input.** The P1KEY channel is implemented (shim rebuilt). The first
   P1 pilot (`mcr13-p1key-left-a`, steer-only 500..520) left P1 at its grid pose
   and heading (fx/fy unchanged), so the steer alone had no visible effect on a
   stationary car. The throttle-plus-steer pilot (`mcr13-p1key-up-b`, 0x05 over
   500..540) is the test of whether driver 1 responds to scripted throttle; its
   result is recorded in the MCR-13 evidence note. Driver 1 scripting is therefore
   **unverified beyond the no-movement check** until that run shows a pose change.
3. **Not captured:** Swarmer, Disruptor persistence on an opponent, standard, oil,
   glue and EMP mines contacted by P1, and Homing against a moving P1. The
   standoff geometry above blocks them, and P1 scripted movement is unverified.
4. **Native comparison:** the two-car EMP hit has no native replay in the harness
   (`CombatScenario`/`FunFrontProjectileWorld` do not replay two cars against a
   prepared pose). That comparison is open.

### Garage-purchase contact pilots (MCR-13, 2026-12-07; the mine path was unblocked)

`analysis/qa_harness/fun_purchase_contact_run.py` is a batch driver for the
purchased-item case. It runs the original menu route with a garage purchase
(`--buy weapon:N` or `defense:N`, Fun options money high, P0 buys through the garage),
then races. It writes `KEY` (P0) and `P1KEY` (P1) spans, which must be at least 500
ticks so the race is in progress, and it prepares only the initial conditions. A
manifest records `purchase`, `p0_keys`, `p1_mode`, `p1_keys` and a summary of health,
EMP and pose changes. P1 is parked unless `--p1-key` spans are given
(`FUN_P1_INPUT_SCRIPT=1` in the shim config).

Pilots on the mine and EMP-Missile paths (3-pilot limit reached on the mine path):

| Run | Purchase | Outcome |
| --- | --- | --- |
| `mcr13-mine-buy-a` | defense:1 | Race entered; P1 parked; no contact recorded. |
| `mcr13-mine-buy-b` | defense:1 | Race entered; P1 steered to y ≈ 0.28; the drop was about 0.56 units off P1's lane. No contact. |
| `mcr13-mine-buy-c` (attempt 1) | defense:1 | Failed the headless smoke check. Not a game pilot; the failure was caused by starting it during the previous Wine teardown. |
| `mcr13-mine-buy-c` (attempt 2) | defense:1 | Game launched but no X11 window was found for the first click; `runner_failed` after 241 s. Race not entered. |
| `mcr13-emp-buy-a` | weapon:6 | Route ran to completion (16 clicks, all on stable windows) but the race was never entered; the runner timed out at 547 s (Wine status 124). No pose, EMP or projectile trace. |
| `mcr13-emp-buy-b` | weapon:6 | Pilot 2 (standoff pose for P0 at tick 499, EMP key 520:526, P1 parked, screenshots at 79 to 200 s). Every capture shows the main menu, so the Multiplayer click did not register (cause inferred as host load, load average about 18 on 8 cores). No race. Runner exit 0, 379 s. |
| `mcr13-emp-buy-c` | weapon:6 | Pilot 3 (same initial conditions, host load about 3). The race was entered and ran to tick 809, with the shim log showing the pose applied and no weapon round prepared. The garage captures show the cause: the default car is the Micro (model 0), and the EMP-Missile cell reads **"Not available for this car!"**. Money went from 160000 to 150200 for the Micro itself and stayed there. P0 bought no weapon, so P1 saw no EMP hit (the projectile slots in `fun_proj_state.bin` were not decoded), so no P0 EMP projectile exists (`fun_proj_state.bin`, `fun_duel_emp.bin`: P1 health 60 throughout, no EMP flag). Runner status `runner_failed` (Wine exit 1 after a clean shim session, cause not identified). |

Pilot 3 hit the three-pilot limit on the EMP-Missile path, so no further game
pilot was run. Parts (C) for Swarmer, Disruptor and Homing were not started.

Mine path, corrected (later the same day): the `mcr13-mine-buy-*` and `mcr13-mine-lane-a`
runs also used the Micro P0, which cannot mount the standard mine, and a press span of
500-502 that never reached a poll tick. The `mcr13-mine-m4-rear-b` and `mcr13-oil-m4-rear-a`
runs use model 4 and a 500:506 press; they observe the non-owner contacts. See the
"Non-owner rear-item contacts" section below.

Diagnosis (observed from the `-c` captures, `analysis/raw/qa-harness/mcr13-emp-buy-c/captures/`
and the static table in `include/mcr/app/frontend_vehicle_tables.hpp`):

- The route never chose a car that can mount weapon 6. The weapon-availability
  table gives `1` for weapon ID 6 only on models 4, 5 and 6; models 0 to 3 and 7 are
  `0`. The route stayed on the default Micro, which only has one front slot.
- Models that mount the other weapons: Swarmer (ID 5) on 3, 4, 5, 6; Disruptor
  (ID 8) on 2, 3, 7; Homing (ID 1) on 4, 5, 6, 7. A purchase on the wrong model
  leaves the money and the slot unchanged, so the failure is silent apart from the
  "Not available" text.
- `mcr13-emp-buy-b` stalled at the main menu (observed in every capture from 79 s),
  before the garage. `-a` has no menu captures; its runner timeout is recorded above.
  The click schedule matches the working `mcr13-mine-buy-a`, so the stall is
  consistent with host load (inferred, not measured): the fixed schedule has no
  menu-state gating, and `-c`, run at lower load with identical clicks, passed the menus.
- The purchase prefix profile was seeded correctly for `-a/-b/-c` (hash `828fed2a...`,
  restored afterwards). A separate profile pollution affected the upgrade runs
  (see the Purchased-upgrade section).

Route change (run in game 2026-12-07, see the round-2 section below): `fun_purchase_contact_run.py --model N`
(`build_route` in `fun_duel_run.py`) steps P0's selector with `>` (528,368) N times before
`Buy car`, with the same 3 s spacing the upgrade route uses.

Round-1 blockers, status after round 2: the EMP-Missile purchase and its native comparison are
resolved (`mcr13-emp-m4-a`). Mine contact on a second driver is still not captured (round 2 did
not run a mine pilot).

### Garage-purchase pilots, round 2 (MCR-13, 2026-12-07)

Setup, all runs: `fun_purchase_contact_run.py --buy weapon:N --model M --pose-um
5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --p0-key 500:506:0x40 --end-tick 900`.
P0 buys through the garage and is placed at the prepared standoff pose of `mcr13-standoff-emp-d`
(facing P1); P1 is parked at its grid pose. The prepared pose is an initial condition only. The
clean prefix profile (`4cf7647c...`) was checked before each run and restored by hash after.
The per-path limit was reset, so each path had up to three new pilots.

| Run | Weapon (ID), model | Outcome |
| --- | --- | --- |
| `mcr13-emp-m4-a` | EMP-Missile (6), Van (4) | Captured. Race entered, runner exit 0, 175 s. P1 60 to 50 at tick 529 (damage 10); EMP flag at 529, counter 360, cleared after 889 (mask 0 at 890). P0 ammunition 1 to 0 at tick 504. |
| `mcr13-swarmer-m4-a` | Swarmer (5), Van | No race. Runner timeout at 636 s (Wine 124) with all 20 clicks on stable windows; the shim logged no race entry. Cause not identified. No captures. |
| `mcr13-swarmer-m4-b` | Swarmer (5), Van; `--d27-probe`; captures at 104, 115, 140, 170, 210 s | Captured. P1 60 to 20 at tick 535 (two hits), 20 to -60 at tick 536 (four hits). The shim session finished cleanly; Wine then exited 1, so the manifest reads `runner_failed` (the same teardown condition as `mcr13-emp-buy-c`). |
| `mcr13-disruptor-m3-a` | Disruptor (8), Pickup (3) | Captured. Two projectiles hit P1 at tick 529 (60 to 20); no further change to tick 909. |
| `mcr13-homing-m4-a` | Homing (1), Van | Captured. One hit on P1 at tick 536 (60 to 20). |

Native comparison. `analysis/qa_harness/fun_pair_replay.cpp` runs `CombatScenario` with two real
DAT models: P0 starts at the pilot's pose at tick 0 (exact double words from `fun_duel_pose.bin`),
the front key acts at the 6-tick poll tick 504, and P1 is parked at its tick-0 pose. The upgrade
levels are 0/0/0, which the purchase profile has (`CombatScenario`'s default of 2/2/0 changes the
post-hit velocity by up to 0.029). Build and run (from the repository root):

```sh
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr13/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 -I analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/RUN \
    --native-bin /tmp/mcr13/fun_pair_replay --model0 4 --weapon 6 --rounds 1 --model1 0 \
    --fire-tick 504 --hold-until 506 --end-tick 900
```

It writes `pair_compare.json` and `native_pair_replay.csv` into the run directory. Results:

- EMP-Missile: P1 health, EMP mask, six EMP counters and velocity identical on 403 ticks
  (vx within 1.3e-16; x identical); P0 ammunition identical; missile slot 0 within 4.9e-9.
- Disruptor: P1 health, velocity and position identical; the persisting shots within 4.9e-9.
- Homing (parked P1): P1 health, velocity and position identical; the homing slot within 4.7e-9.
- Swarmer: ammunition identical; six slots within 2.4e-7 through tick 534. From tick 535 the
  original registers two hits and four more at 536. The native registers the same two hits
  after the D-29 predicate fix (the lateral-term asymmetry in `FUN_0040a680`); the
  `mcr13-swarmer-m4-c` two-car replay matches all 403 ticks.
- Predicate probe (`FUN_CONTACT_PROBE=1`, read-only, `fun_contact_pred.bin`): records each call
  to `FUN_0040a680` at the owner-contact call site 0x4118f8 with its inputs and result. The
  mcr13-swarmer-m4-c run has 392 rows. Vehicle identity is taken from health (100 = P0,
  60 = P1); the probe's vehicle index reads -1 and is a known limitation.
- P0 y differs before tick 499 by design: the native car starts at the prepared pose.
- P1 is model 0 (Micro): health 60 is armor 3 times 20. Model 1 (Kleinwagen, same armor) moves
  the EMP hit to tick 528, so model 0 is the one that matches.

Regression: `tests/fun/fun_emp_missile_pair_asset_test.cpp` (ctest `fun-emp-missile-pair-local-asset`)
checks the EMP-Missile rows above (health, EMP flag and counter, ammunition, slot x, velocity).
It skips with status 77 when the canonical DAT is absent.

D-27 probe (`FUN_D27_PROBE=1`, shim `fun_d27_edge.bin`; purchase runner `--d27-probe`). Each
Swarmer slot reads stored ground `+0x314 = 0` and `+0x318 = 0` at its first edge pass (tick 504),
and `+0x314` stays 0 through tick 536. The 20 prepared runs and the purchase runs all have car
ground 0, so the native seed (`car.ground_z`) and the stored value coincide in every observed
run. The question stays open; a conclusive probe needs a pose with nonzero car ground and a
wall within 0.05 of the first advance, or a reused slot. No native change was made.

Not run in round 2:

- **Homing against a moving P1** (`FUN_P1_INPUT_SCRIPT`): needs the native replay to drive P1
  from its recorded keys. Not attempted in round 2; round 4 ran it (`mcr13-homing-m4-mov-a`, hit at 537, native exact).
- **Mine contact on P1**: not attempted. The mine drop must land inside P1's ellipse, which needs
  a P0 pose behind P1 facing away. No pilot was run on the mine path in round 2.
- **Swarmer volley timing (D-29)**: the cause needs a per-shot probe in the hit routine for ticks
  535 and 536.

Tools added in round 2: `fun_pair_replay.cpp` (native two-car replay, probe-only environment
variables documented in its header), `fun_pair_compare.py` (runs the replay and compares the
original `fun_duel_emp.bin`, `fun_duel_pose.bin`, `fun_proj_state.bin` and `fun_refill.bin`),
and the `--d27-probe` option of `fun_purchase_contact_run.py`.


## Non-owner rear-item contacts (MCR-13, 2026-12-07)

`fun_purchase_contact_run.py --buy defense:N --model M --rear-trace` buys a
defense item (N = 1 standard mine, 2 Oil, 3 Glue, 4 EMP-mine, 5 Clustermine) in the
original garage for P0. `--rear-trace` sets `FUN_TRACE=1` and the shim key
`FUN_REAR_TRACE=1`. That key records `fun_rear_objects.bin` (the 600-slot pool
and the rear charge at ticks 498-640) and `fun_rear_contact.bin` without
preparing anything. It is trace only; the pre-existing `FUN_PREPARE_REAR` both
prepares the item and enables the trace. The run also writes
`fun_duel_recovery.bin` (oil recovery `+0x878` and the previous glue byte for
each participant, four u32 per tick), and its manifest carries `summary_rear`.

Rules learned from these runs (apply to every key span in the duel driver):

- **Input-poll alignment:** a press first acts at the next multiple of 6. A
  span such as `500:502:0x80` never reaches a poll tick and spends no charge.
  Use a span that contains a multiple of 6 (`500:506` covers tick 504).
- **Spans are half-open:** `500:600` is the same input as `500:599`. The
  original's P1 throttle span is therefore `500:599`.
- **Defense availability:** the garage mounts a defense item only if the car model
  allows it (`frontend_vehicle_tables.hpp`). The Micro car (model 0) can take only
  Oil; the standard mine needs model 2-7, model 4 takes mine, oil, glue and
  EMP-mine, and the cluster mine (defense:5) is bought with model 6.
- **Prepared pose:** `--pose-um 4852646,-1200000,0,1570796,0,1000000 --pose-tick 499`
  puts P0 on P1's parked lane at (4.852646, -1.2), facing +Y. This is prepared, and
  P0 is then driven away with `0x05` (`--p0-key 507:545:0x05`, after `500:506:0x85`).
  P1 is parked (model 0 at (4.852646, -2.439214)) and scripted with `--p1-key 500:599:0x01`
  where it is driven.

Runs (prepared pose, P0 purchase as listed, end tick as listed):

| Run | Purchase, P0 model | P1 | Result |
| --- | --- | --- | --- |
| `mcr13-mine-m4-rear-a` | mine, span 500:502 | scripted | no charge spent (poll tick missed); not contact evidence |
| `mcr13-mine-m4-rear-b` | `defense:1`, model 4 | scripted, end 640 | mine at tick 504, P1 hit at tick 600 (60 to 30, source P0), freed on hit |
| `mcr13-oil-m4-rear-a` | `defense:2`, model 4 | scripted, end 640 | oil at tick 504, P1 recovery 180 from tick 601, no damage, persists |
| `mcr13-emp-mine-m4-rear-a` | `defense:4`, model 4 | scripted `500:599:0x01`, end 640 | captured: EMP object consumed at 600 on P1, P1 60 to 50 (source 0), EMP mask 8 and counter 360 from 600, P1 velocity at 601 matched by native to 1e-8 |
| `mcr13-cluster-m6-rear-a` | `defense:5`, model 6 | parked (no keys), end 700 | captured: cluster live from 504 (lifetime 108), freed at 612 with eight front shots (fragments, deployer 0); no car hit |
| `mcr13-glue-m4-rear-a` | `defense:3`, model 4 | scripted, end 640 | `runner_failed` after 449 s: the game stayed at the main menu under host load (up to 8.4). Not contact evidence; counted against the pilot budget |
| `mcr13-glue-m4-rear-b` (round 4) | `defense:3`, model 4 | scripted `500:599:0x01`, end 640 | captured: glue charge 1 to 0 at 504; P1 glue flag at 601; P1 speed 1.907 at 601 and 0 at 602; health 60; native exact (MCR-13 rear-contact note, round 4) |
| `mcr13-cluster-m6-frag-a` (round 4) | `defense:5`, model 6; P0 pose 0.20 north of P1 | parked, end 760 | captured, but P0 overlaps P1's car-to-car envelope: the original moves P0 +0.015218 and P1 -0.015218 at tick 499 (D-31); P1 60 to 40 at 697 |
| `mcr13-cluster-m6-frag-b` (round 4) | `defense:5`, model 6; P0 pose (4.852646, -2.139214), 0.30 north of P1 | parked, end 800 | captured, no overlap: a fragment hits P1 at 739 (60 to 40, source 0); P0 unchanged; native exact |
| `mcr13-homing-m4-mov-a` (round 4) | `weapon:8` Homing, model 4; P0 pose (5.482646, -2.139) facing -X, fire 504 | scripted `500:560:0x01`, end 900 | captured: Homing hits the moving P1 once at 537 (60 to 20); native exact (position and velocity within 3e-16) |

Native comparison (`analysis/qa_harness/fun_pair_replay.cpp` and
`fun_pair_compare.py`, not in ctest except through the asset test):

- `FUN_PAIR_P0_KEYS` and `FUN_PAIR_P1_KEYS` take the shim's `START:END:MASK` spans
  for either car (0x40 front 1, 0x80 rear). `FUN_PAIR_REAR_ID` equips the rear item.
  The output adds `r,` rows for the live rear pool, and `p` rows now carry the glue
  flag (column 18) and the forward vector (columns 19, 20).
- `fun_pair_compare.py --rear-id N` runs the replay for a purchased rear item and
  compares the rear pool and the P0 keys from the manifest.
- `fun_pair_compare.py --collision` runs `CombatScenario` with `vehicle_collisions`
  on, for the car-to-car pair. The P0 flag comes from the original (`+0xb08`).
  Probe-only: `FUN_PAIR_VEHICLE_COLLISIONS`, `FUN_PAIR_COLLISION_P0` and
  `FUN_PAIR_COLLISION_P1` are opt-in and set the body extents, mass and `ram_booster`.
- The P0 steering agreement depends on the steering anchor binding in
  `CombatScenario`, which is described in `MCR-13-PAIR-REPLAY-STEERING.md`. Earlier
  "P0 about 2x" readings predate that fix.

Car-to-car runs (MCR-13, 2026-12-07; `fun_purchase_contact_run.py --model 4 --buy special:1`
for the purchase and `--buy none` for the control, with `FUN_COLLISION_TRACE=1`, end tick 700):

| Run | Purchase | Result |
| --- | --- | --- |
| `mcr13-ram-buy-m4-a` | `special:1` (Ram-Booster) | P0 flag `+0xb08 = 1` at 598; P1 victim 60 to 29 (damage 31) at 598 and 29 to 21 at 654; P0 damage 1 |
| `mcr13-ram-control-m4-a` | `none` | P1 60 to 53 (damage 7) at 598, no second contact; P0 damage 1 |

Both runs place P0 at (4.852646, -3.5) facing +Y at tick 499 with P0 throttle `500:640:0x01`.

The earlier `mcr13-mine-buy-*` and `mcr13-mine-lane-a` runs used the model 0 P0 and are
not contact evidence. Evidence: [MCR-13 rear contact](../analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md),
section "Observed purchased EMP mine and cluster" and "Observed non-owner contacts";
[MCR-13 car collision](../analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md), section
"Purchased Ram-Booster car-to-car contact". Regression: `tests/fun/fun_rear_pair_asset_test.cpp`
(`fun-rear-pair-local-asset`, status 77 when the DAT is absent).

Pilot budget (this round): rear path 3 of 3 used (`mcr13-glue-m4-rear-a` failed, glue not
captured); Ram path 2 of 3 used. One cluster launch started at host load 4.15 (gate is below 4);
this is a recorded process deviation.

Round 4 (MCR-13, 2026-12-07; glue, fragment hit and moving Homing, one session). Pilot
budget: glue 1 of 3, cluster 2 of 3, Homing 1 of 3. Each pilot was started only after a gate
passed: 1-minute load below 3 (the value was logged) and the clean prefix profile hash
`4cf7647c...`, checked again after the restore. A launch at load 5.06 was refused by the gate
before the runner started (no manifest, not counted). The gate script is a local wrapper that
loops on `/proc/loadavg`; it is not committed.

- Replay rule for compare runs: `fun_pair_compare.py` drops the 0x40 (front) bit from the
  manifest P0 spans and fires only in the `--fire-tick`..`--hold-until` window. A hand-typed
  replay that keeps 0x40 in `FUN_PAIR_P0_KEYS` fires early and does not match the original.
- Pose pitfall: a prepared P0 pose within about 0.2 of a parked P1 can overlap its car-to-car
  envelope. The original then moves both cars at tick 499 (round 4 observed; round 5 shows the
  pair step is exact). `fun_duel_pose.bin` rows at the pose tick are written **after** the tick's
  car-to-car call, so they hold post-contact positions. Do not start a native replay from them
  when a contact occurs at that tick. `fun_pair_compare.py --collision` starts both cars from the
  pre-call bodies in `fun_collision_calls.bin` and enables the step only from the pose tick
  (`FUN_PAIR_COLLISION_FIRST_TICK`, round 5). The purchased rear charge is now set in both modes
  (before round 5, `--collision` dropped it silently). Evidence:
  [MCR-13 rear contact, round 5](../analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md).
- Replay arguments: `fun_pair_replay` parses pose values as decimal micro-units unless they
  begin with `0x`. Pass floating-point values as exact bit patterns (`compare` does this).
- Regression: `tests/fun/fun_rear_pair_asset_test.cpp` (ctest `fun-rear-pair-local-asset`) now
  covers the glue, fragment-hit and moving-Homing cases, with the purchase-profile levels
  0,0,0 (the default 2,2,0 is wrong for these purchases).

## Rear-object sprite captures (MCR-13 pass V6)

`FUN_REAR_SPRITE_PIXELS=1` (research; needs `SCENE_DUMP=1`) records every type-1 blit whose sprite object is
scene slot 4..8 (the DAT 357 rear banks). It writes `qa-io/fun_rear_sprite_pixels.bin` (32-byte head
`{tick, pitch, height, flag, slot, object, 0, 0}`, the 0x80-byte sprite object, pre-blit and post-blit
640x220 rasters) and, with `FUN_SPRITE_VISIBILITY=1`, `qa-io/fun_rear_sprite_visibility.bin`. Render only the
ticks you need with `FUN_CAPTURE`. The verifier replays each capture with the native sprite compositor:

```sh
python3 analysis/qa_harness/build_shim.py
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER \
  python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-v1-mine-m4-a --buy defense:1 --model 4 \
  --p0-key 500:506:0x80 --end-tick 580 --rear-trace --keep-frames --shim SCENE_DUMP=1 \
  --shim FUN_REAR_SPRITE_PIXELS=1 --shim FUN_SPRITE_VISIBILITY=1 \
  --shim FUN_CAPTURE=520 --shim FUN_CAPTURE=540 --shim FUN_CAPTURE=560 --timeout 500
cmake --build --preset dev -j3 --target mcr_fun_rear_sprite_verify
./build/dev/mcr_fun_rear_sprite_verify --out analysis/raw/pr-evidence/mcr13-visual/mine-a-rasters \
  analysis/raw/qa-harness/mcr13-v1-mine-m4-a/qa-io/fun_rear_sprite_pixels.bin \
  analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin \
  analysis/raw/qa-harness/mcr13-v1-mine-m4-a/qa-io/fun_rear_sprite_visibility.bin
python3 analysis/qa_harness/fun_rear_sprite_sheet.py analysis/raw/pr-evidence/mcr13-visual/mine-a-rasters \
  analysis/raw/pr-evidence/mcr13-visual/mcr13-v1-mine-m4-a-sheet.png --title "Standard mine"
```

Runs `mcr13-v1-{mine-m4-a, oil-m4-a, glue-m4-a, emp-m4-a, cluster-m6-a}` (oil, glue and EMP mine with
`defense:2`, `3` and `4` at model 4; the clustermine with `defense:5` at model 6). The DAT 357 input is a local
resource copy, and `ctest -R fun-rear-sprite` skips with status 77 when a capture or that copy is absent.
Results and limits: [MCR-13 pass V6](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#rear-items-on-the-ground-pass-v6).
The purchase runs write no `telemetry.bin`, so per-view cameras are unavailable for placement checks.

## Terrain projectile pilots, round 5 (MCR-13, 2026-12-07)

Three new prepared-pose Original runs on world 43 (the budget for this round; one Wine session
at a time, isolated headless Xvfb, profile hash 4cf7647c checked before and after each run,
1-min load below 3 before each start). Each run uses `fun_prepared_pose_run.py` with pose tick
499, fire tick 500, fire hold to 620 and end tick 1100, then `fun_proj_compare.py` against the
native replay.

| Run | Weapon | Pose (um, x y z yaw fx fy) | Result (602 ticks) |
| --- | --- | --- | --- |
| `mcr13-t-w43-plasma-desc` | 2 Plasma | -1400000, 7200000, 750000, -1570796, 0, -1000000 | match; max XY 4.9e-8, z 4.6e-10; descending ramp 0.75 to -0.28; `--d27-probe` |
| `mcr13-t-w43-quantum-bank` | 7 Quantumtorpedo | 4800000, -3300000, 0, 0, 1000000, 0 | match after the round-6 fix (was z one tick early in native, D-32, resolved) |
| `mcr13-t-w43-missile-bound` | 3 Missile | 0, -9200000, -250000, -1570796, 0, -1000000 | match; edge removal at 543 on both sides |

- Flag: `--d27-probe` (`fun_prepared_pose_run.py`) sets `FUN_D27_PROBE=1` in the shim config and
  records `"d27_probe"` in the manifest. The shim writes `fun_d27_edge.bin` (9 u32 per row:
  tick, slot, count, stored `+0x314`, `+0x318`, lifetime before, position x, y, z words) at the
  edge gate call site `0x4118a2`. Read-only; it does not change the Original's output.
- Only pilot A ran with `--d27-probe`. Pilots B and C did not, so there is no stored-ground row
  for them.
- The pilot B name says "bank", but the path stays on flat ground (car ground 0, shot ground 0
  to -0.25). Use the name as a run label only.
- Gate waits: the first start waited about 10 minutes for the 1-min load to fall below 3
  (shared desktop activity and another session's ctest). Later starts passed at 2.80 and 2.39.
- Not run in round 5: world 40 bridge and overpass (outside the route_clicks set 41-51), the
  Laser pilot (w42 evidence only), crest, lateral bank, downward and upward firing. Native
  replay and compare need no Wine and were run on every captured run.

## Owner-immunity start and wall-bounce pilot, round 6 (MCR-13, 2026-12-08)

Native change first (no Original run): the owner-immunity start on the first pass of a shot
(DEVIATIONS D-32) was resolved by reproducing two float32 steps of the original. The muzzle
origin is the float32 car position plus the local offset, and the owner-contact predicate
stores the car position, the forward vector and each segment intermediate as float32. The
evidence and the static decode are in [MCR-13-TERRAIN-COVERAGE.md](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md)
sections 1.2 and 4.1.

`fun_proj_compare.py` now also compares the owner-immunity byte (slot `+0x2a` of the
Original's `fun_proj_state.bin`, the native CSV `immunity` column) on every tick. Before
this round it did not, which is why D-32 was not caught by the earlier checks. On the 21
prepared runs with a native CSV: 0 immunity mismatches.

Pilot A: a flat-ground Plasma wall bounce, world 41.

| Run | Weapon | Pose (micro-units, x y z yaw fx fy) | Result (602 ticks) |
| --- | --- | --- | --- |
| `mcr13-t-w41-plasma-bounce-a` | 2 Plasma | -4158753, 5352000, 0, 3356126, -977076, -212891 | five XY reflections at 526, 618, 740, 849, 959 (ground 0, z 0.04); native match, max XY 5e-9; immunity 480 rows, 0 mismatches |

- Pose: a native search over world 41 (scratch tool, not committed) for flat-ground Plasma
  shots with direction changes. The best double-precision pose has eight reflections; its
  micro-unit rounding keeps five. The pilot used the rounded pose; the comparison uses the
  car words recorded by the Original, so the rounding does not affect the native side.
- Gate: 1-minute load 2.42 before the start (logged), profile hash `4cf7647c...` before
  and after (the load after the run read 3.17, which gates only the start).
- Runner exit 0, pose applied at tick 499, shim SHA-256 `2846a38a...` (unchanged).

The Active armor path (an absorbed hit) is not run in round 6 (round 7 runs it; see below). The purchase route buys for P0 only, and
every preparation key writes car 0 (P0). `FUN_PREPARE_EXTRA` writes car 0 too
(`analysis/qa_harness/shim/dinput_qa_shim.c` 2594..2600). A hit on an armored P0 needs a
weapon round for P1, which the harness cannot stage, so there is no way to make the attacker
fire. Blocker recorded for the gallery; no pilot was spent.

Pilot C (sustained Standard MG): `mcr13-t-mg-sustained-a` (`fun_purchase_contact_run.py --buy weapon:2`, pose micro-units `5482646,-2439214,0,3141593,-1000000,0`, front key `500:1700:0x40`, end 1800) **failed at launch** (runner status `runner_failed`, Wine exit 1, race never entered; the shim logged only the hook install). The profile hash was clean (`4cf7647c`) before and after, and the shim config is identical to the successful purchase run `mcr13-disruptor-m3-a` apart from the window length. The DirectPlay `no service providers` lines also appear in the successful Pilot A log, so they are not the cause. The cause is not determined; no retry was run because the 1-min load was 4.9 (above the gate, from other desktop processes). Native replay was built (`/tmp`, not committed) but not compared. Machine-gun cadence, ammo decrement and P1 damage remained open after round 6; round 7 resolved them (see below).

## Sustained MG and Active-armor pilots, round 7 (MCR-13, 2026-12-08)

Order and gates: (0) the 33-session Fun frontend smoke on the current tree, (1) the sustained
Standard MG retry, (2) a shim change for car-1 preparation and the Active-armor pilot. One Wine
session at a time, headless only, the 1-minute load below 3 and prefix profile hash `4cf7647c`
checked before each start and after each restore. Each run's `manifest.json` records the shim
SHA-256 (`f129c92c...` for the round-7 DLL; `2846a38a...` before it).

**Step 0, frontend smoke (not a parity proof).** `env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode all`
on `build/dev/mini-car-racing` (SHA-256 prefix `ee6366a7`): **33 of 33 sessions PASS, 0 FAIL, exit 0**
(deathmatch, capture and keep modes over tracks 0 to 10). Log:
`analysis/raw/fun-smoke-matrix/smoke-current-tree-2026-12-08.log` (ignored).

**Step 1, sustained Standard MG (`mcr13-t-mg-sustained-b`).** The round-6 launch
(`mcr13-t-mg-sustained-a`, Wine exit 1, race never entered) was retried with the same purchase and
keys (`--buy weapon:2`, model 0, standoff pose, front hold 500:1700, end 1800) plus three
screenshot captures for diagnosis. It captured on the first retry (runner exit 0, 211 s). The
cause of the first failure is not determined; the Wine log and shim log of `-a` show the hooks
installed and nothing after, and no screenshots exist for it.

Observed (`fun_duel_emp.bin`, `fun_refill.bin`, `fun_proj_state.bin`): P0 ammunition 10 to 0 at
ticks 504, 528, ..., 720 (24-tick cadence, one round per shot, 10 rounds at level 1). P1 (parked,
Micro) loses 6 health per hit at 510, 534, ..., 726 (60 to 0; ten hits, source 0). Native
replay (`fun_pair_compare.py --weapon 0 --rounds 10 --fire-tick 504 --hold-until 1698`, which now
uses the span list from the manifest): P0 and P1 health, EMP words, velocity, position and ammo
identical on 1302 rows; projectile slots within 4.8e-9. No native change was needed.

**Step 2, car-1 preparation and Active armor.** Shim (`analysis/qa_harness/shim/dinput_qa_shim.c`,
gated; unset keys change nothing):

- `FUN_PREPARE_CAR=N` retargets the tick-499 pose, weapon, extra and front/rear item writes to
  participant N (default 0). Out-of-range participants are refused with an `ERROR` line.
- `FUN_PREPARE_ACTIVE_ARMOR=N` sets the purchased Active-armor state of participant N at tick 499:
  `+0xb09 = 1` and protection `+0xb8c = 1`.
- `FUN_PREPARE_FRONT_TICK=T`, `FUN_PREPARE_FRONT_CAR=N`, `FUN_PREPARE_FRONT_ID=ID` writes one round
  of front ID into slot 1 at tick T (a second prepared round).
- `FUN_PREPARE_EMP_SWEEP_TICK=T` (round 30, opt-in QA preparation) requires one live
  participant-0 EMP projectile at tick T. It clones that record into two slots, offsets
  their Y coordinates, clears cloned sound handles and sets all three countdowns to zero.
  The game retains its original projectile and compaction handlers. The native equivalent is
  `FUN_PAIR_EMP_SWEEP_AT=T`; `FUN_PAIR_PRINT_CUES=1` emits ordered `q` rows. See
  [round-30 evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-30-prepared-simultaneous-emp-removal-sweep).
- `FUN_PREPARE_MIXED_IMPACT_TICK=T` (round 31, opt-in) requires one live P0 EMP.
  It clones the record into an EMP near P1 and changes the original to a Plasma record
  below ground, so the original handlers process simultaneous ground and vehicle impacts.
  `FUN_PAIR_MIXED_IMPACT_AT=T` prepares the equivalent native fixture. See
  [round-31 evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-31-prepared-mixed-ground-and-vehicle-impacts).
- `FUN_DUEL_SPECIAL_TRACE=1` writes `fun_duel_special.bin` (read-only; nine u32 per tick and
  participant: health, source `+0xaf4`, last source `+0xa0c`, Ram-Booster `+0xb08`, Active armor
  `+0xb09`, protection `+0xb8c`, window `+0xb0c`).

The purchase runner gained `--shim KEY=VALUE` (repeatable, FUN_* only), `--special-trace` and a
`summary_special` manifest block. The pair replay gained `FUN_PAIR_P0_PROTECTION` and
`FUN_PAIR_P1_PROTECTION` (probe only), `FUN_PAIR_RELOAD=TICK:SLOT:REMAINING` (probe only, through
`CombatScenario::probe_set_front_remaining`) and `FUN_PAIR_FIRE_SPANS` (one window per press). The
pair compare reads the shim extras from the manifest and compares health and protection with
`fun_duel_special.bin` (`special` block).

Pilot `mcr13-t-armor-missile-a`: `--buy weapon:3 --model 0`, standoff pose of `mcr13-standoff-emp-d`,
P1 parked, `--shim FUN_PREPARE_ACTIVE_ARMOR=1`, a second Missile round prepared at tick 600 on P0,
front presses 500:506 and 620:626, `--special-trace`, end 900. Captured (runner exit 0, 156 s).

| Tick | Event (original, observed) | P1 health | P1 `+0xb8c` | P1 `+0xa0c` | P1 `+0xb0c` |
| --- | --- | --- | --- | --- | --- |
| 499 | armor state prepared on P1 | 60 | 1 | -1 | unchanged |
| 531 | Missile 1 hits P1 and is absorbed | 60 | 1 to 0 | -1 (not written) | not written |
| 651 | Missile 2 (prepared round) lands | 60 to 20 | 0 | 0 | 40 |

`+0xb09` stays 1 after the block. Native replay: protection and health identical on 402 ticks; P0
identical; projectile slots within 4.7e-9. Evidence: [MCR-13 damage handling, runtime observation](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md#runtime-observation-active-armor-absorbing-a-hit-mcr-13-round-7-2026-12-08).
The P1 armor is a prepared state; P1 was not run through a garage purchase.

Pilot budget (round 7): MG path 1 of 3 new pilots (`-b`); armor path 1 of 3 (`armor-missile-a`).
The round-6 Pilot C (`-a`) is counted in round 6.

**Step 3, Disruptor through two aligned vehicles: not run (blocker).** The shim can now place a
prepared front item on car N, but the harness seats two drivers only: `build_route` and the seed
profile have two participants, `FUN_PREPARE_POSE` places one car, and `fun_pair_replay` replays two
cars. The menus of one to four local players are observed (`FRONTEND-LOCAL-PLAYERS.md`), but no
three-driver Fun route or race is in the harness. A three-car pilot needs a three-driver route, a
second pose key for the third car, and a three-car native replay. Not attempted in this round.

**Step 4, bridge and overpass (world 40): not run (blocker, observed).** The Fun track list has
eleven tracks, worlds 41 to 51 (`FRONTEND-LOCAL-PLAYERS.md`, three Fun games). `<` on the first
track leaves the track unchanged, so world 40 cannot be reached through the Fun course selector.
Adding a click does not change this, so no pilot was spent. Terrain rows are updated in
[MCR-13 terrain coverage](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md).

Note on tick counts (round 7): re-running `fun_pair_compare.py` on `mcr13-emp-m4-a` with the
current tool reports 402 rows (ticks 499 to 900, the pose tick to the end tick), where the earlier
notes say 403 ticks. The maxima are unchanged (vx 1.3e-16, all other fields 0 or below 1e-8), so the
earlier figure is a counting difference from an older tick range, not a numerical change. The
earlier "403" notes are left as written.

## Reverse, brake and crest pilots, round 8 (MCR-13, 2026-12-08)

Order and gates: (0) the 33-session Fun frontend smoke on the current tree, (1) reverse and brake
for both drivers, (2) the terrain pilots on world 47. One Wine session at a time, headless only
(`env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY`, no SDL driver). Before each start the 1-minute
load was below 3 and the prefix profile hash was `4cf7647c...`; the hash was checked again after each
restore. No Monitor watchers were used.

**Step 0, frontend smoke (not a parity proof).** `xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py
--mode all` on the rebuilt dev tree: **33 of 33 PASS, 0 FAIL**, exit 0 (deathmatch, capture and keep
over tracks 0 to 10). Log: `analysis/raw/fun-smoke-matrix/smoke-r8-tree.log` (ignored).

**Step 1, reverse and brake (both drivers).** Pilot budget for this path: 3 new pilots, all used.

| Run | Purchase, model | Keys (half-open) | Outcome |
| --- | --- | --- | --- |
| `mcr13-rev-p0-rest-a` | `none`, Micro | P0 down 500:580 | **no race** (runner timeout 600 s; the shim logged only the hook install). Cause not identified; the same route with model 4 captured in round 2 |
| `mcr13-rev-both-a` | `defense:1`, Micro | P0 down 500:580; P1 up 500:560, down 560:620 | captured; native match to 1e-15 (both cars) |
| `mcr13-rev-both-b` | `defense:1`, Micro | P0 up 500:560, down 560:620; P1 down 500:580 | captured; native match to 1e-15 (both cars) |

Setup for both captured runs: `fun_purchase_contact_run.py --pose-um 5482646,-2439214,0,1570796,0,1000000
--pose-tick 499 --end-tick 700`, P0 facing +Y, P1 at its grid cell. Compare: `fun_pair_compare.py RUN
--native-bin /tmp/mcr13/fun_pair_replay --model0 0 --weapon -1 --rounds 0 --model1 0 --fire-tick 504
--hold-until 504 --end-tick 700 --world 41`. Evidence: [MCR-13 pair replay steering, round 8](../analysis/evidence/MCR-13-PAIR-REPLAY-STEERING.md#reverse-and-brake-round-8-2026-12-08-observed-and-native-compared).
No native change was needed. The replay tool (`analysis/qa_harness/fun_pair_replay.cpp`) now ORs the
masks of overlapping spans per tick before mapping to input (opposite keys cancel); the EMP and rear
captures compare identically before and after. Embedded regression: `combat-scenario`
(`kOriginalReverseTrace`, `kOriginalBrakeTrace`).

**Step 2, terrain (world 47, prepared poses).** Three new pilots, all used. Compare: `fun_proj_compare.py RUN
--native-bin /tmp/mcr13/fun_proj_native_replay --dat extracted/asphalt-duell/datfile.dat`.

| Run | Weapon | Pose (um) | Outcome (602 ticks) |
| --- | --- | --- | --- |
| `mcr13-t-w47-missile-crest-a` | 3 Missile | 0, 2400000, 0, 0, 1000000, 0 | match; climbs the ramp to the z 0.5 plateau; max z 5.9e-8 |
| `mcr13-t-w47-plasma-crest-a` | 2 Plasma | same | match; z held at 0.04 while the ground rises; removed after tick 600 on both sides |
| `mcr13-t-w47-missile-descend-a` | 3 Missile | 7000000, 2400000, 500000, 3141593, -1000000, 0 | match; down the crest, up the far ramp; alive to tick 781 |

Blockers recorded in [MCR-13 terrain coverage](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#43-round-8-world-47-crest-and-rising-slope-pilots-observed-prepared):
a pitched (downward or upward) shot cannot be staged, because the prepared pose has only yaw and
horizontal forward (`dz` is 0 in every capture); a lateral bank was not run (no pilot left); the
world-40 bridge and overpass remain unreachable through the Fun track list.

## Three-car Disruptor and P1 armor pilots, round 9 (MCR-13, 2026-12-08)

Three paths, one Wine session at a time, headless (`env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY
-u SDL_VIDEODRIVER -u SDL_AUDIODRIVER`, the runner's Xvfb). Shim DLL SHA-256 `65957c8b…6901896`
(the round-9 build; the earlier `f129c92c…` build is replaced). Before each start the 1-minute load was
read below 3 and the prefix profile hash was `4cf7647c…`; each run restored the profile by hash.
Launch exception: `mcr13-three-disruptor-diag-b` was started without a load read (the load read after the
launch was 4.74). It captured and the profile was restored, and it is counted as a pilot. The gate line of
the last terrain run (`mcr13-t-w47-ramp-fire-a`) read load 2.10 and profile `4cf7647c…` (03:17:08).

| Run | Path | Setup | Outcome |
| --- | --- | --- | --- |
| `mcr13-three-disruptor-a` | B | `--buy weapon:5 --drivers 3 --model 3`, P0 front tap 500:506, prepared pose P0 `5482646,-2439214,0,3141593,-1000000,0`, `FUN_PREPARE_POSE_CAR1` `4852646,…` and `CAR2` `4222646,…` (yaw 3141593) | **no race**: runner timeout 600 s, shim log holds only the hook install |
| `mcr13-three-disruptor-diag-b` | B | the same, with captures at 66, 74, 98, 116, 128, 136 s, `--special-trace` not set | **captured**; race entered at 181.8 s; native compare exact (below) |
| `mcr13-armor-p1-missile-a` | C | `--buy weapon:3 --model 0 --buy1 special:2`, P0 front tap 500:506, P0 pose as above, `--special-trace` | captured; P1 `+0xb09` and `+0xb8c` stay 0; the Missile hits P1 60 to 20 at 531 (not absorbed) |
| `mcr13-armor-p1-diag-b` | C | the same, captures at 121, 127, 133, 139 s | captured; the same (P1 armor 0, hit at 531) |
| `mcr13-armor-p1-prepared-c` | C | `--buy none --buy1 special:2 --shim FUN_PREPARE_POSE_WEAPON=3` (P0 Missile prepared, no P0 purchase) | captured; P1 armor 0; hit at 531 |
| `mcr13-t-w47-lateral-missile-a` | A | `fun_prepared_pose_run.py --world 47 --weapon 3`, pose `5000000,2200000,269231,1570796,0,1000000` (z set to the ramp, yaw π/2, along +Y) | captured; native compare **not matched** (below) |
| `mcr13-t-w47-ramp-fire-a` | A | `--world 47 --weapon 3`, pose `5000000,2200000,255308,0,1000000,0` (yaw 0, uphill) | captured; `fun_proj_compare.py` **refused**: "car has planar velocity before fire; native replay assumes rest" |

Pilot budget (round 9): path A 2 of 3 (the third was not run); path B 2 of 3; path C 3 of 3.

### Path B: Disruptor through two aligned cars (observed, native-compared)

Shim changes (round 9, [THREE-DRIVER-ROUTE.md](../analysis/qa_harness/THREE-DRIVER-ROUTE.md) sections
"Shim changes" and "Native and tool changes"): `P2KEY`, `FUN_PREPARE_POSE_CAR1..7`, the per-car traces
over the participant count, the N-car replay (`FUN_PAIR_EXTRA_CARS`) and the N-car compare
(`fun_pair_compare.py --extra-models 0`).

Observed in `mcr13-three-disruptor-diag-b` (shim log: `FUN_PREPARE_POSE applied tick=499`, `CAR applied car=1`,
`car=2`): P0 (Pickup, model 3) fires the garage Disruptor at 500. P1 (prepared at 4852646) goes 60 to 20 at
tick 528; P2 (prepared at 4222646) goes 60 to 20 at tick 548; P0 stays at 100. The shot passes P1 and
hits P2 twenty ticks later.

Native (`fun_pair_compare.py … --model0 3 --weapon 8 --rounds 1 --model1 0 --extra-models 0 --fire-tick 500
--hold-until 506 --end-tick 900 --world 41`): health, EMP words, glue, planar velocity and position of all three
cars equal the Original on 402 ticks each (max abs diff 0.0); the native health changes are P1 at 528 and P2 at
548; the P0 shot slots match within 4.9e-9. No native change was needed. Regression: the two-car
`mcr13-disruptor-m3-a` re-run through the new replay gives the same result (players identical, projectiles
4.9e-9).

Not established: the launch reproduced in one of two tries (the first try timed out in the menus; the second
had captures, and the difference is not explained); the driver-2 key path is implemented but not exercised;
no car-to-car effect is claimed (the parked cars never moved).

### Path C: P1 garage Active armor (blocker, not reproduced)

The route for participant 1 is built by `fun_duel_run.build_route(buy1=…)`: P1 Buy car (439,432), garage
(170,441), Special tab (572,357), cell 2 (120,402), Back (596,456), then Start (55,440). The clicks are
inferred from the P0 garage route (the same screens), and the three launches show no P1 Active armor:
`+0xb09` stays 0 and `+0xb8c` stays 0 in all three, so the Missile hits P1 at 531 with no absorb.

Probable cause (**not verified**): money. The seed writes credits only for a championship record
(`seeded_profile`: `credits if i == 0 else 0`), and FRONTEND-LOCAL-PLAYERS notes that each player's Buy car
opens that player's menu with that player's credits. P1 would then have no funds for the 4000 armor. The
route has no P1 screen capture (the runner keeps only the final race frame), so the P1 garage state is not
recorded. Next step: seed P1 credits (a `championships` entry for key 1) and capture P1's garage screens, or
add per-click captures to the runner.

### Path A: lateral bank and a shot from a slope (not matched)

Geometry (round 8 survey): world 47, the raised strip along X (y 2.07 to 2.74). At x 5.0 the height falls along X
and is constant along Y, so a shot along +Y is lateral to the slope. The Original ground at (5.0, 2.2) is
**0.255308** (`ground_z` of the trace), not the linear value 0.2692 used for the pose.

- `mcr13-t-w47-lateral-missile-a`: the car was prepared at z 0.269231 and sank and pitched on the slope:
  z 0.269023 (tick 499) to 0.264856 (504), and planar forward changed from (0, 1) to (-0.0, 0.999807) by tick 504.
  The projectile comparator starts the native car from the Original's tick-503 state, holds it fixed, and
  drops the forward z (not traced). First mismatch: tick 504, slot 0, y, Original 2.297437, native 2.298242
  (8.0e-4). Max abs diff over 602 ticks: y 1.0e-3, z 1.9e-3, dy 1.9e-4, ground 6.0e-8, speed 4.7e-9; immunity
  45 rows, 0 mismatches. **Not matched.**
- An opt-in probe (`FUN_PROJ_CAR_TRACE`, `FUN_PROJ_CAR_LAG`, `FUN_PROJ_FWD_Z_SIGN` in
  `analysis/qa_harness/fun_proj_native_replay.cpp`) takes the car's per-tick pose and planar forward from the trace,
  with forward z rebuilt from either sign and either lag. The first mismatch (tick 504, y 2.298242) did not move
  in any variant, so the car attitude alone does not explain the 8e-4 origin difference. Open.
- `mcr13-t-w47-ramp-fire-a`: the car at the ramp height (0.255308) still slid before the fire tick (ground 0.255308 at
  499, 0.255236 at 504, 0.233438 at 600, planar velocity nonzero), so the comparator refuses the run. A projectile-only
  replay cannot compare a shot from a sliding car; this needs the car's motion in the native replay (CombatScenario
  or a per-tick car input with forward z and pitch).
- Pitched shots: unchanged blocker. `FUN_PREPARE_POSE` writes forward z 0 and no pitch.
- Plasma lateral: not run (the third pilot of this path was not used, because a repeat would not separate the
  car-motion question).

### Blockers (round 9, exact; items 1 and 5 resolved in round 10 below)

1. P1 garage Active armor: not registered in three launches (`+0xb09` 0). Cause not determined; money suspected. (Round 10: cause found, the Micro has no Special slot; resolved.)
2. Three-driver launch reproducibility: one of two launches with the same clicks reached the race.
3. Sloped and lateral shots: the native projectile replay holds the car static, and prepared cars on the slope
   sink or slide within 1 to 5 ticks. The lateral run mismatches at 8.0e-4 (tick 504, y), with the cause not
   isolated. The ramp run is refused by the comparator.
4. Pitched shots: the shim pose has no pitch or forward z.
5. Driver 2 steering: `P2KEY` is implemented and not exercised. (Round 10: exercised, native-compared; see below.)

## Driver-1 Active armor and driver-2 steering pilots, round 10 (MCR-13, 2026-12-08)

Two paths, one Wine session at a time, headless (`env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER
-u SDL_AUDIODRIVER`, the runner's Xvfb). Before each launch the 1-minute load was read below 3 and logged
(`/tmp`, not committed), and the prefix profile hash `4cf7647c…` was checked before and after each run. No
Monitor watchers. Shim DLL unchanged (`65957c8b…`). Pilot budget: path A 3 of 3 used; path B 1 of 3 used.

### Diagnosis: why P1's garage Active armor did not register (round 9 blocker 1)

Not the money and not the click. The garage shows the player's own credits: Bravo's garage reads 150200 after its
Micro (9800) was bought from 160000 (`picker-121s` and `picker-133s` of `mcr13-armor-p1-diag-b`, runtime-traces
`followup/20261208T060529Z-389391`). The seed's
`credits` only apply to championship records, and the Fun money is per player, so the seed is not involved.

The cause is the car. P1's default car is the Micro (model 0), and the Micro has no Special slot (bottom slots
"Extra position only", [FRONTEND-GARAGE-ROUTES.md](../analysis/evidence/FRONTEND-GARAGE-ROUTES.md#car-selector-0x78)).
Special cell 2 (Active armor) therefore reads `Not available for this car!` after the click at 130 s
(`picker-133s`: the status line shows the message and no item is installed). The round-9 launches all bought Active armor
on the Micro. The P0 purchase that did register (`mcr13-special-armor-m2-a`) used model 2 (Streetcruiser, two
bottom slots). The same reason explains the round-6 EMP-Missile refusal on the Micro.

**Harness fix (configuration, not a physics change).** `fun_duel_run.build_route(..., model1=N)` and
`fun_purchase_contact_run.py --model1 N` step participant 1's vehicle selector with `>` (`(528,368)`, 3 s apart)
before its `Buy car` click. The route with `model1=0` is unchanged (checked against `ROUTE`). The manifest records
`model1`. The round-10 route for P1 is: Start 106, `>` 109 and 112, Buy car 118, garage 124, Special tab 130,
cell 2 at 136, Back 142, Start 148, course Ok 154.

### Pilots

| Run | Path | Setup | Outcome |
| --- | --- | --- | --- |
| `mcr13-p1-armor-m2-a` | A | `--buy weapon:3 --model 0 --buy1 special:2 --model1 2`; P0 front tap 500:506 and a second prepared Missile round (`FUN_PREPARE_FRONT_TICK=600`, `FUN_PREPARE_FRONT_ID=3`) with P0 front tap 620:626; prepared P0 pose of the round-7 standoff; `--special-trace`; captures 127, 133, 137, 141 s | **captured** (runner exit 0, 183 s, profile restored). Purchase registered (below). |
| `mcr13-p1-control-m2-a` | A | same, `--buy1 none` (control) | **no race**: the bounded run reached its 420 s limit (Wine exit 124). Final frame at the main menu. The executable opened at +35 s; the first click (intro skip) is at 35 s. 1-minute load 2.2 at launch, 5.3 at the end. |
| `mcr13-p1-control-m2-b` | A | same as `-a` (the third path-A pilot) | **no race**: the same 420 s limit (Wine exit 124, 441 s). Final frame at P1's `Choose your car` on the Micro, so the route was behind by about one screen. The executable opened at +10 s; 1-minute load 2.5 at launch, 3.1 at the end (5-minute average 4.9). |
| `mcr13-p2-steer-a` | B | `--buy none --drivers 3 --model 0`, P2 spans `500:520:0x01`, `520:560:0x05`, `560:600:0x01`, `600:640:0x02`, `640:680:0x06`, end 700 (P0 and P1 parked) | **captured** (race entered, runner exit 0, profile restored). Native-compared (below). |

The failed launches share one mechanism: the route uses fixed click times, so a menu that is not ready when its click
fires is never retried, and the route stays one screen behind. Measured from the runner's clock (the executable's
first `openat` in `file-access.log`, minus the first click's time less 35 s): the captured launches of rounds 9 and 10
opened the executable at +6.5 to +15.2 s; the five no-race or failed launches at +35.0 (`mcr13-three-disruptor-a`),
+28.7 (`mcr13-emp-buy-c`, runner failed), +35.0 (`-p1-control-m2-a`), +8.8 (`mcr13-rev-p0-rest-a`) and +10.1 s
(`-p1-control-m2-b`). A late start is therefore associated with three of the five failures, but not with the other two,
so it is not established as the cause. The 1-minute load was 3 to 5 during the two round-10 failures. Not fixed here:
readiness-gated clicks would be the change (see blockers).

### Result 1: P1 garage Active armor (observed, native-compared)

Observed in `mcr13-p1-armor-m2-a` (`qa-io/fun_duel_special.bin`, manifest `summary_special`):

| Tick | Event (original) | P1 health | P1 `+0xb09` | P1 `+0xb8c` |
| ---: | --- | ---: | ---: | ---: |
| 480 | garage purchase present (first row; Streetcruiser max health 80) | 80 | 1 | 1 |
| 530 | Missile 1 (P0 front tap 500:506) hits P1 and is absorbed | 80 | 1 | 1 to 0 |
| 650 | Missile 2 (prepared round, front tap 620:626) lands | 80 to 40 | 1 | 0 |

`+0xb09` stays 1 after the absorb, as in round 7 (the flag stays, the charge is spent). The second hit lands on the
same car after the charge is spent, so the absorb at 530 is attributable to the charge (a within-run control). P1
is pushed by the second hit: vx -0.31 and vy -0.35 at 650, then a decaying drift to y -3.06 at 900.

Native (`fun_pair_compare.py … --model0 0 --weapon 3 --rounds 1 --model1 2 --levels 0,0,0 --end-tick 900 --world 41`,
the P1 protection charge set from `buy1 special:2`): P0 and P1 health, protection, EMP words, planar velocity and
position identical on 402 ticks (max abs diff 0 for position and health; velocity 6e-17), P0 ammunition identical,
Missile slots within 4.7e-9. No native change was needed. Evidence: [MCR-13 damage handling](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md).

Not run: the unarmored control with the same model-2 route. Both attempts failed to launch (table above). The
unarmored Micro control in round 9 (`mcr13-armor-p1-prepared-c`, P1 Micro, no armor) took the Missile at 531
(60 to 20), in the same geometry but on a different model.

### Result 2: driver-2 steering (observed, native-compared)

Observed in `mcr13-p2-steer-a` (`fun_duel_pose.bin` and `fun_duel_emp.bin`, participant 2 is driver 2, Charlie).
Driver 2 starts on its grid cell (4.222646, -2.439214), heading +Y.

Spans (half-open, shim `P2KEY`): `500:520:0x01` throttle, `520:560:0x05` throttle + left, `560:600:0x01`
throttle, `600:640:0x02` down (brake, then reverse), `640:680:0x06` down + left, then no key from 680.

| Tick | Original driver 2 (x, y, vx, vy) | Native (identical to 6 decimals) | Key in force at this tick |
| ---: | --- | --- | --- |
| 520 | 4.222646, -2.387606, -0.000000, 0.683563 | same | `0x05` (throttle + left) |
| 540 | 4.200677, -2.214928, -0.373302, 1.287869 | same | `0x05` |
| 560 | 4.087937, -1.980945, -1.033470, 1.382695 | same | `0x01` (throttle) |
| 600 | 3.676176, -1.502314, -1.270679, 1.407707 | same | `0x02` (down: brake, speed falls) |
| 640 | 3.510703, -1.298993, 0.114792, -0.016430 | same | `0x06` (down + left: reverse) |
| 680 | 3.657998, -1.543155, 0.431714, -1.404821 | same | none (coasting) |
| 700 | 3.716386, -1.770135, 0.309431, -1.239750 | same | none |

Native (`fun_pair_compare.py … --model0 0 --weapon -1 --rounds 0 --model1 0 --extra-models 0 --fire-tick 500
--hold-until 500 --end-tick 700 --world 41 --levels 0,0,0`): driver 2 position and planar velocity equal the
Original on 207 ticks (494 to 700): largest difference 1.1e-8 (x), 5.6e-9 (y), 1.4e-8 (vx), 1.2e-8 (vy). Driver 0
and driver 1 stayed on their grid cells with no health change, and their native rows match. No car-to-car effect is
claimed: the native step is off, and the Original shows no health change for any car. The native replay reads the driver-2 spans from the new `FUN_PAIR_EXTRA_KEYS`, so the match is not a
neutral car matching a moving one (the trajectory above moves).

Evidence: [THREE-DRIVER-ROUTE.md](../analysis/qa_harness/THREE-DRIVER-ROUTE.md#driver-2-steering-round-10).

### Native and tool changes (round 10)

- `analysis/qa_harness/fun_duel_run.py`: `build_route(..., model1=)`; with `model1=0` the output is unchanged.
- `analysis/qa_harness/fun_purchase_contact_run.py`: `--model1`, manifest `model1`.
- `analysis/qa_harness/fun_pair_replay.cpp`: `FUN_PAIR_EXTRA_KEYS=ID=START:END:MASK[,...][;ID=...]` (probe-only,
  extra participants 2 and up, the same half-open grammar and overlap rule as `FUN_PAIR_P1_KEYS`). Regression: the
  recorded three-car run `mcr13-three-disruptor-diag-b` re-run through the new binary gives identical players and
  special state and projectile slots within 4.9e-9 (as recorded).
- `analysis/qa_harness/fun_pair_compare.py`: runs without a prepared P0 pose (every car starts at its traced tick-0
  pose; the window starts at tick 0); manifest `p2_keys` become `FUN_PAIR_EXTRA_KEYS` for participant 2.
- No change to `original_physics`, `CombatScenario`, the damage, projectile or front-world files. Both pilot results
  matched without one.
- `analysis/qa_harness/fun_proj_compare.py` and `fun_proj_native_replay.cpp` were modified in the same tree by
  another session during this round; this round does not use or change them (the compare imports
  `half_extent_bits` and `parse_proj_state` from `fun_proj_compare.py` and ran unchanged).

### Blockers (round 10, exact)

1. Launch reliability on the path-A route: 2 of 3 launches with P1's model-2 purchase route reached no race, with
   fixed-time clicks falling behind the menus under load 3 to 5. Fix not made: readiness-gated clicks (wait for the
   screen) in the runner, a change outside this round's budget.
2. The unarmored model-2 control is missing (see Result 1). The absorb is attributed to the spent charge by the
   second hit in the same run, not by a matched control run.
3. Driver 2: one steering run. Right steer (toward driver 1, 0.63 units away on the grid) and the front or rear keys
   for driver 2 are not run. No car-to-car contact is visible in this run (no health change in any car, and the native
   rows with the car-to-car step off match), but contact was not searched for directly.
4. Round-9 blockers 2 and 3 to 4 remain. Blocker 2 (three-driver launch reproducibility) now reads one timeout in three
   three-driver launches (`mcr13-three-disruptor-a`, `mcr13-three-disruptor-diag-b`, `mcr13-p2-steer-a`); the cause is
   not established. Blocker 3 (sloped, lateral and pitched shots) and 4 (pitched shots) are unchanged.

### Gates and validation (round 10)

- Gate log (kept in `/tmp`, not committed): 1-minute load and prefix profile `4cf7647c…` before each launch and after each
  restore. Launch loads: A1 1.85, A2 2.17, A3 2.52, B1 1.54 (all below 3). Profile hash matched after every run.
- Native build: `c++ -std=c++20 -O1 -Iinclude analysis/qa_harness/fun_pair_replay.cpp build/dev/libmcr_vehicle_simulation.a
  build/dev/libmcr_core.a` (to `/tmp`). Regression: the recorded `mcr13-three-disruptor-diag-b` compare reproduces.
- `cmake --build --preset dev` and `core` pass; `ctest --preset dev` 100% of 100 executed and `ctest --preset core` 100%
  of 97 executed, both excluding the display-backed tests; `check_docs.py` passes; `mcr_preservation_audit.py`
  regenerated, `--check` passes.

## Readiness-gated launches, driver 2 and the world-40 probe, round 11 (MCR-13, 2026-12-08)

Order: (1) gate tooling and calibration, (2) gated validation on the known-good armor route, (3) P1 unarmored
control, (4) three-driver runs with driver-2 steering, a front item and a rear item, (5) world-40 reachability,
(6) checks and the 33-session smoke matrix on the final tree. One Wine session at a time, headless. Before each
launch the 1-minute load was below 3 (logged in `/tmp/mcr13/pilot-gates.log`, not committed) and the prefix profile
hash `4cf7647c…` was checked before and after each run; `profile_restored` is true in every manifest below.

### Summary

- **Readiness gate (task 1): implemented and validated on one route.** A gated run of the known-good armor route
  (`mcr13-r11-gated-armor-a`) reached the race; its telemetry equals the calibration run and the round-7/10 capture
  `mcr13-p1-armor-m2-a` (1820 pose rows and 860 special rows, maximum difference 0.0; race entered at tick 0 in all three).
- **P1 unarmored control (task 2): captured, native exact.** Without the purchased armor the Missile takes P1 from 80 to 40
  at tick 530; the armored run absorbs the same hit (protection 1 to 0, health held at 80). The absorb is isolated.
- **Driver 2 (task 3): right steer, front item and rear item observed, native exact for driver-2 motion.** Driver 2
  steers right, fires a garage Missile with U, and drops a garage Oil with O. The native replay has no driver-2 shot and no
  driver-2 rear item, so those two effects are Original-only.
- **World 40 (task 4): not reachable through any menu; no pilot spent.** Stated below with the static evidence.
- **Native changes: none.** No Original mismatch was found that needed a native edit. The one projectile count difference
  (driver 2's shot) is a replay-scope limit, not a divergence.

### Readiness gate (how it works)

- Runner: `run-mcr03-wine.sh --click-gated SECONDS X Y REFERENCE|@visible TIMEOUT` (repeatable). The session script
  (`mcr03-headless-session.sh`) runs all gated clicks in one sequencer, so a waiting gate cannot let a later click fire
  first. Each gate starts at its nominal time, polls the root window (`import`) every 0.5 s, and clicks when the window
  matches its reference. A gate that reaches its timeout clicks anyway and is logged as `timeout`.
- Matcher (`analysis/scripts/mcr03-gate-wait.py`): 128x96 grayscale thumbnail, mean absolute difference below 6. Measured:
  measured on the calibration references: the two championship menus (P0, P1) differ by 0.01, the two selectors by 0.18,
  the Fun-options screen and its drive-mode variant by 0.01, and the main menu and multiplayer entry by 24.9. The intro
  reference `@visible` waits for a drawn frame (mean luminance at least 12).
- References (`analysis/qa_harness/fun_gate_refs.py`): a calibration run with `--capture-screens` takes a root capture one
  second before each click. The screen before each click is named by `plan_route` (`p<d>_sel_m<j>`, `p<d>_champ`,
  `p<d>_champ_bought`, `p<d>_garage_weapons|special|defense|bought`, `course_selector`). References are written to
  `analysis/raw/qa-harness/gate-refs/<NAME>/` (ignored). Driver-2 screens have no reference of their own; they use the
  driver-1 reference (same layout, the name differs). The manifest records each alias (`reference_alias`) and each fixed step.
- Without `--gate-refs` the route is the fixed-time route, unchanged (`build_route` matches the pre-round snapshot for 13
  configurations; unit test `PurchaseRouteModelTest.test_plan_route_names_each_click_and_keeps_the_clicks`).
- Blind spots (measured on the calibration references, threshold 6): the P0 and P1 championship menus differ by 0.01
  (0.07% of pixels at full resolution), the P0 and P1 selectors by 0.18, the Fun-options screen and its drive-mode variant by
  0.01, the Fun-options screen and its money step by 0.14, the P1 garage weapons and special tabs by 0.69, and the P1
  selector steps m0 and m1 by 0.76. All of these are far under the threshold, so the gate cannot tell them apart. A lost
  click that leaves one of these screens in place is not caught; it falls through to the next gate, which also matches
  (the next expected screen is distinct from the one before it only in some steps). The Fun-options radio click is not
  visible to any gate. Gating therefore protects against the launch-timing failures seen in round 10 (late start, slow
  menu), not against every lost click.

### Pilots (round 11: six new pilots, path A 3 of 3, path B 3 of 3, task 4 none)

| Run | Path | Setup | Outcome |
| --- | --- | --- | --- |
| `mcr13-r11-calib-armor-a` | A | armor route (`--buy weapon:3 --buy1 special:2 --model1 2`), fixed time, `--capture-screens` | **captured** (race entered). P1 protection 1 to 0 at 530; P1 80 to 40 at 650. Produced the 21 references. |
| `mcr13-r11-gated-armor-a` | A | same route, `--gate-refs gate-refs/mcr13-r11-calib-armor-a` (task 1 validation) | **captured**; 22 of 22 gates matched (intro after 10 polls, 5.1 s; the others at the first poll; no timeout). Equal to the calibration run and to `mcr13-p1-armor-m2-a`: 1820 pose rows and 860 special rows, maximum difference 0.0. |
| `mcr13-r11-p1-control-gated-a` | A | `--buy weapon:3 --buy1 none --model1 2`, gated (task 2) | **captured**; 17 of 18 gates at the first poll (intro 3.8 s). P1 80 to 40 at 530 with no absorb (protection 0 throughout). Native exact (below). |
| `mcr13-r11-p2-missile-a` | B | `--buy none --drivers 3 --buy2 weapon:3 --model2 0`; P2 keys `500:510:0x09`, `510:600:0x01`, `540:546:0x40` (U); gated | **captured**; driver 2 Missile bought; native compared (below). |
| `mcr13-r11-p2-glue-rear-b` | B | `--buy2 defense:3 --model2 0`, P2 rear `540:546:0x80` (O), `--rear-trace` | **no drop**. Glue is not mountable on the Micro (model 0 defense mask `010000000`; only Oil), so the purchase did not register. Counted as a pilot. |
| `mcr13-r11-p2-oil-rear-c` | B | `--buy2 defense:2 --model2 0`, same keys and trace | **captured**; one rear object of deployer 2 at tick 540 (kind 1; inferred Oil, the P0 glue run's kind is 2). Native compared (below). |

Gate timeouts: none in the five gated launches (the fallback path was not exercised). Fixed steps: the driver-2 defense-item
click in the two defense runs (no `p1_garage_defense` reference).

### Result 1: readiness gate on the armor route (task 1)

- All five gated launches reached the race (`gated-armor-a`, `p1-control-gated-a`, `p2-missile-a`, `p2-glue-rear-b`,
  `p2-oil-rear-c`). The fixed-time calibration run also reached it. Whether the gate removes the round-10 failures
  under load is not measured: this round did not run the fixed-time route under the same load.
- The intro gate waited 3.8 to 7.0 s in every launch: the first drawn frame appeared about 39 to 42 s after runner start, so the
  nominal intro-skip click (35 s) was early in each launch. Later gates matched at their first poll, so the menus stayed in step.
- Gated-run telemetry equals the calibration run and the round-10 capture (`mcr13-p1-armor-m2-a`) on every tick
  (pose 1820 rows, special 860 rows, both maximum differences 0.0). The race-start identity is the telemetry tick:
  race entry is tick 0 in all three.

### Result 2: P1 unarmored control (task 2)

- `mcr13-r11-p1-control-gated-a` (native: `fun_pair_compare.py --model0 0 --weapon 3 --rounds 1 --model1 2 --fire-tick 504
  --hold-until 506 --end-tick 900 --world 41 --levels 0,0,0`, replay rebuilt from the current libraries): P0 health and
  motion equal (402 ticks); P1 health change at 530 (80 to 40) equal; P1 protection rows equal (zero); projectile
  maximum difference 4.9e-9.
- Armor effect: the armored run and the control share P0's Missile, the front taps and the route, and differ only in P1's
  purchase. The armored P1 absorbs at 530 and takes 40 at 650 instead. Round-10 blocker 2 (unarmored control missing) is closed.

### Result 3: driver 2 in three-driver Fun (task 3)

Driver 2 starts at (4.22265, -2.43921), heading +Y. P0 (5.48265) and P1 (4.85265) are parked in all three runs.

| Tick | Original, `mcr13-r11-p2-missile-a` (driver 2 keys) | Native |
| ---: | --- | --- |
| 505 to 520 | right steer with throttle (`0x09` to 510, then `0x01`): forward x-component 0.0024 at 505, 0.0153 at 510, 0.0110 at 515 | equal (see below) |
| 540 | U tap (`0x40`): one projectile at (4.225, -2.101), flying +Y; gone by tick 640 | no driver-2 shot modelled: projectile count 1 (Original) against 0 (native) at tick 540 |
| 700 | driver 2 at (4.2284, -0.3226) (pose trace); no health change in any car | driver 2 position and velocity equal to 2.8e-11; P0 and P1 equal |

- `mcr13-r11-p2-oil-rear-c` (same route, Oil, O tap `540:546:0x80`): one new object in the rear pool at tick 540 with
  deployer 2 (kind 1); the P0 glue run (`mcr13-glue-m4-rear-b`) shows its P0 drop at tick 504 with deployer 0. Driver-2
  motion equal to native (2.8e-11); no health change; projectile and rear comparisons equal (no projectile is in the
  native run, so the object itself is not compared).
- Steer pattern, driver 2 right steer: x rises from 4.22265 to 4.22842 by tick 700 and the heading returns to straight after
  release. P1 is parked 0.63 units to the right; no car-to-car contact was seen.
- Purchase route for driver 2: feasible. The Missile (cell 3) and Oil (defense cell 2) install on the Micro; Glue does not
  (no Glue slot on model 0).

### Result 4: world 40 (task 4): not reachable, no pilot

- Time Trial and Versus use the Liga A to G resources, which the menus accept for resources 0 to 34 only
  ([MCR-07 course world](../analysis/evidence/MCR-07-COURSE-WORLD.md): "accepts only the 35 confirmed Liga A-G resources,
  0–34").
- Fun uses 41 to 51 (eleven tracks). `<` on the first track is clamped, and `Random` is `rand() % 11` over the same eleven
  tracks ([FRONTEND-LOCAL-PLAYERS](../analysis/evidence/FRONTEND-LOCAL-PLAYERS.md)).
- No menu route in the harness reaches 35 to 40. World 40 (the only multi-layer course, four layer-1 faces) therefore stays
  blocked for the bridge and overpass rows. The layered-course behaviour is verified on course 10 (Time Trial bridge round
  trip, MCR-10 `bridge-c10`, 6450 of 6450 MATCH). That is a different world and does not replace world 40.

### Validation (round 11)

- `build_route` output unchanged for the 13 snapshot configurations; `tests/test_fun_upgrade_runtime.py` 11 of 11 pass
  (new planner-name test included).
- Gate matcher offline on the earlier captures (no display): `picker-97s` against the `picker-91s` reference matches
  (0.07); `picker-79s` and `picker-127s` are rejected (23.6 and 23.6).
- Sequencer: the five gated launches each logged their gates in increasing time order, every click after its gate. A separate
  stub test of the sequencer was started, but its output was not kept, so it is not counted as validation.
- `cmake --build --preset dev` and `core` pass. `ctest --preset dev` 100 of 100 executed and `ctest --preset core` 97 of 97 executed, both excluding the display-backed tests. `inventory-audit-check` failed before the regeneration (the list gained the new `MCR-13-PR-DESCRIPTION.md`, one line in `analysis/inventory/reconciliation.json`) and passes after it. `check_docs.py` passes; `mcr_preservation_audit.py` regenerated and `--check` passes.
- Smoke matrix (task 5): `env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
  analysis/scripts/mcr-fun-frontend-smoke.py --mode all` on `build/dev/mini-car-racing` (SHA-256 `f52fcbe7…`):
  **33 of 33 PASS, 0 FAIL**, exit 0 (deathmatch, capture and keep over tracks 0 to 10). Log:
  `analysis/raw/fun-smoke-matrix/smoke-round11-tree.log` (ignored). The smoke is not a parity proof.

### Open after round 11

1. Gate blind spots above (look-alike screens; the Fun-options radio).
2. Driver-2 shot and rear item are Original-only: the native replay does not model a driver-2 weapon or rear object.
3. World 40 and its bridge and overpass rows: no menu route. A prepared run in another world would not cover world 40.
4. Four local drivers in Fun, pitched shots, and the sloped and lateral shot comparison (round-9 blocker 3) are unchanged.

## Damage, collision and upgrade driving pilots, round 12 (MCR-13, 2026-12-08)

Order: (A) Plasma against a parked P1, (B) a moving-target car contact with the car-to-car pass, (C) self and
environmental damage, (D) purchased engine driving, (E) final checks. One Wine session at a time, headless (the
runner's default virtual display). Before each launch the 1-minute load was below 3 and the prefix profile hash
`4cf7647c…` was checked; the same check was repeated after each run (`/tmp/mcr13/pilot-gates.log`, not committed).
The runner restored the profile in every manifest (`profile_restored` true), and the post-run hash was clean in each
case. Two launches waited on the load gate, and one post-run gate was logged by hand after the load gate blocked it
(the runner had already restored the profile). Machine load was often 6 to 11 from other builds on the same host.

### Summary

- **Path A, Plasma against a parked car: captured, native exact.** P0's Plasma (garage cell 4, runtime ID 2; the
  Micro mounts it) hits parked P1 at tick 517: P1 60 to 30, P0 unhurt. The native replay matches P1 and P0 health on
  every tick; projectile fields within 4.8e-9 and no count mismatch (the removal tick matches).
- **Path B, moving-target car contact: captured, native exact only with the car-to-car step.** P1 drives forward
  from its grid cell while P0 comes head-on from 1.44 units ahead; both cars take 7 damage at tick 569 (60 to 53).
  The native pair replay with `--collision` matches health on every tick and positions within 3e-8. Without the
  step the native replay diverges from tick 569 (health off by 7, P0 y off by 1.38), so the step is what the
  Original requires here. No native change was needed.
- **Path C, self and environmental damage: one environmental wall contact captured (incidental, in the Path D run);
  the type-2 hazard run is blocked.** See below.
- **Path D, purchased engine driving: captured, native exact at the purchased level.** A Micro with engine level 3
  drives straight on for 600 ticks (throttle from tick 500). The native replay with `FUN_PAIR_LEVELS=3,0,0` matches
  position, planar velocity and health on all 1100 ticks (max position difference 1.6e-6, the float32 telemetry
  precision; health exact). With level 0 the native car diverges from tick 504 (vy) and tick 631 (x), up to 1.5 units.
  This is the first Original evidence that the engine level changes the driven motion, not only the parameter values.
- **Native changes: none.** No Original mismatch needed a native edit (`vehicle_collision.*` and the Fun collision
  pass were not changed).

### Pilots (round 12)

| Run | Path | Setup | Outcome |
| --- | --- | --- | --- |
| `mcr13-plasma-veh-a` | A | `fun_purchase_contact_run.py --buy weapon:4 --model 0 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --p0-key 500:506:0x40 --end-tick 900 --gate-refs …/mcr13-r11-calib-armor-a --timeout 540` (gated) | **captured**. P1 60 to 30 at 517 (health 30 through 524 and beyond); P0 60. Native exact (below). |
| `mcr13-moving-contact-b` | B | `--buy none --model 0 --pose-um 4852646,-1000000,0,4712389,0,-1000000 --pose-tick 499 --p0-key 500:640:0x01 --p1-key 500:600:0x01 --end-tick 700` (gated) | **captured**. P0 and P1 both 60 to 53 at 569; manifest end poses P0 (4.85, -2.16), P1 (4.85, -2.36). Native exact with `--collision` (below). |
| `mcr13-upgrade-drive-m0-m3` | D | `fun_upgrade_runtime.py --model 0 --motor 3 --max-tick 1100 --p0-key 500:1100:0x01` (fixed time: no reference exists for the upgrade clicks) | **failed (menu stall)**. Hooks installed, no race entry logged; the runner timed out (exit 124) and no manifest was written. Its run directory was removed before the retry. Cause not identified (load 6 to 10 during the run). |
| `mcr13-upgrade-drive-m0-m3b` | D | same as above, retry | **captured**. Race entered; profile restored; 1100 telemetry ticks. Native compared (below). |

Pilot budget used: A 1 of 3, B 1 of 3, C 0 dedicated (the hazard attempt did not launch, see blockers), D 2 of 3 (one
stall). Gates: the gated launches (A, B) reached the race on the first attempt. The D runs have no readiness gate, since
the upgrade clicks have no reference screen.

### Result A: Plasma against a parked car (observed, native-compared)

- Setup: the Micro buys Plasma (cell 4 of the garage list, `frontend_weapon_order` maps cell 4 to runtime ID 2; the
  mount string of model 0 has `1` at index 2). P0 is placed at the standoff pose facing P1 (as in the Missile and EMP
  pilots) and fires once (`500:506:0x40`). P1 is parked at its grid cell.
- Original: P1 health 60 to 30 at 517; P0 unchanged. The P0 Plasma projectile is removed on the same tick in the
  Original and the native replay (no count mismatch).
- Native: `fun_pair_compare.py --model0 0 --weapon 2 --rounds 1 --model1 0 --fire-tick 504 --hold-until 506 --end-tick
  900 --world 41 --levels 0,0,0` against `/tmp/mcr13/fun_pair_replay_r12` (built from the current libraries): P0 and P1
  health, x, y and emp fields exact (max 0); P1 velocity within 2.8e-17; projectiles 4.8e-9.
- Not captured: the Plasma shot's attribution to a source (the run has one shooter, so it is implied, not separately
  checked); a moving target; a second hit.

### Result B: head-on moving target (observed, native-compared with collision)

- Setup: P0 is placed 1.44 units ahead of P1 facing it (`4712389` yaw, facing -Y) and throttles from 500 to 640; P1
  throttles from 500 to 600 from its grid cell (facing +Y). Both cars are Micro models.
- Original: both health 60 to 53 at tick 569 (7 each); no second contact to tick 709.
- Native: `fun_pair_compare.py --model0 0 --weapon -1 --rounds 0 --model1 0 --fire-tick 504 --hold-until 504 --end-tick
  700 --world 41 --levels 0,0,0 --collision`: health exact for both cars, x exact, y within 9e-9 and velocity within
  3e-8. Without `--collision` the native replay takes no damage (health 7 off at 569) and P0 y is 1.38 off at 569.
- What it covers: a moving-target contact at near-equal speeds, symmetric damage. What it does not: the `c > 0`
  restitution branch, unequal speeds or masses, and the spark (`FUN_00443fc0`, still not modelled or compared).

### Result C: environmental wall contact (observed, native-compared; incidental)

- The Path D retry (`mcr13-upgrade-drive-m0-m3b`, below) carries a course contact: P0 at speed 2.36 reaches the
  course edge and its health falls 60 to 52 at tick 631; a second contact at 662 takes it to 50. These are the
  environmental barrier steps of the matrix (the same 60 to 52 step as the right-steer barrier contact at tick 624
  in the parity matrix, section 6), inferred to be the course edge from the abrupt change of direction in the telemetry.
- Native (levels 3,0,0 replay): the health steps occur at 631 and 662 with the same values (health exact on every
  tick); positions match as in Result D. With levels 0,0,0 the native car reaches the edge in a different place
  (health off by 8 at 631), so the contact depends on the upgrade-driven path.
- Not captured: a deliberate wall-at-speed pilot; a type-2 hazard contact (see blockers). The hazard census of worlds
  41 to 51 (offline, `course` decode of the DAT, `/tmp/mcr13/hazcensus`, not committed): type-2 records exist on worlds
  24 (Time Trial, 8 records) and 46 (Fun, four records, first at (1.03138, -0.99992)); none on 41 to 45, 47 to 51
  (types 0, 1, 5 and 3 or 4 only elsewhere).

### Result D: purchased engine level 3 driving (observed, native-compared)

- Setup: `fun_upgrade_runtime.py --name mcr13-upgrade-drive-m0-m3b --model 0 --motor 3 --max-tick 1100 --p0-key
  500:1100:0x01` (new `--p0-key` option; throttle only, no steering). Start pose: the grid cell of P0.
- Original speed: 0 at tick 500, 0.46 at 510, 2.18 at 550, 2.36 at 600 (before the course-edge contact at 631).
- Native: `analysis/qa_harness/fun_drive_compare.py RUN --native-bin /tmp/mcr13/fun_pair_replay_r12 --levels 3,0,0
  --end-tick 1099` (new). Start pose and P0 keys from the run; P1 parked 60 units away. Over 1100 ticks: x max
  difference 1.6e-6, y 6.0e-7, planar vx 2.1e-6, vy 1.9e-6, health exact. Levels 0,0,0: first difference at 504 (vy)
  and 631 (x), up to 1.5 units. At tick 550 the native car at level 0 runs at 1.61 against 2.18 observed, so engine
  level 3 adds about a third to the early speed in this run.
- Not covered: tire and armor levels in motion, steering, braking and handling. Only the throttle, straight line from
  the grid and one course edge contact.

### Native and tool changes (round 12)

- No native source change (`src/`, `include/`, `vehicle_collision.*`, `fun_vehicle_collision_pass.*`, `fun_pair_replay.cpp`
  unchanged in behaviour; the replay binary was rebuilt from the current libraries).
- `analysis/qa_harness/fun_upgrade_runtime.py`: `--p0-key START:END:0xMASK` (repeatable, shim `KEY`), recorded in the
  manifest as `p0_keys`. Default: no driving input, as before.
- `analysis/qa_harness/fun_duel_run.py` and `fun_purchase_contact_run.py`: `--world 41..51` (course selector `>` clicks
  at (510,239) from world 41, two seconds apart; only world 41 has a gate reference for its selector). The default route
  for world 41 is unchanged (`build_route` output equal to the previous one; `tests/test_fun_upgrade_runtime.py` 11 of 11).
  The world 46 route itself was generated but not run.
- `analysis/qa_harness/fun_drive_compare.py` (new): native replay of a purchased-upgrade driving run from its P0 pose
  and keys, with per-tick comparison of position, planar velocity and health.

### Blockers (round 12, exact)

1. **Type-2 hazard (Path C) not reached.** `mcr_hazard_planner` on world 46 (type-2 record 0 at (1.03138, -0.99992), Micro):
   `NOHIT best 0.533564` at widths 300 and 1200 (the best approach was 0.36 at depth 100), and `NOHIT best 0.503357`
   with `PLANNER_ALLOW_DAMAGE=1`. No pilot was spent on it. The planner starts at (-0.2785, 7.2321) from the DAT; that start
   was not checked against the Fun grid, so the cause is not identified. The world-46 route option is ready (`--world 46`).
2. **Plasma: one shot.** No moving target, no second hit, no fire-to-impact sound.
3. **Car contact: one speed pair.** The `c > 0` branch, unequal speeds and masses, and the spark are open. The live Fun race
   with the car-to-car pass enabled was not run (the native viewer enables it only when a local collision is set).
4. **Driving: engine only, straight line.** Tire and armor levels in motion, steering and braking are open.
5. **Upgrade run stall.** One of two launches stalled in the menus (runner timeout, no manifest); the cause is not
   identified.

### Validation (round 12)

- Replay binary rebuilt from the current dev libraries (`/tmp/mcr13/fun_pair_replay_r12`, not committed).
- Tree settled before the final builds: the other agent's `src/` and `include/` edits were unchanged for more than 20
  minutes (last change 05:32). `cmake --build --preset dev` and `--preset core` pass on that tree.
- `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`: 100 of 100
  passed (one skipped, `native-race-projection-local-capture`).
- `ctest --preset core` with the same exclusions: 97 of 97 passed (`msd-local-asset` disabled, one skipped).
- `tests/test_fun_upgrade_runtime.py`: 11 of 11 pass.
- `analysis/scripts/check_docs.py`: passes. `mcr_preservation_audit.py` regenerated and `--check` passes
  (`generated artifacts are current`).
- Smoke matrix: `env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
  analysis/scripts/mcr-fun-frontend-smoke.py --mode all` on `build/dev/mini-car-racing` (SHA-256
  `8737246bf59c367b4623630da254b31ddbb24352be42d8d2a40b1a58bc5f7431`): **33 of 33 PASS, 0 FAIL**, exit 0 (11 deathmatch,
  11 capture, 11 keep). Log: `/tmp/mcr13/smoke-r12.log`. The smoke is not a parity proof.

## Hazard, two-driver, upgrade-drive and moving-Plasma pilots, round 13 (MCR-13, 2026-12-08)

Order: (A) type-2 hazard on world 46 by a prepared pose (three pilots), (B) two-driver car contacts with unequal
models and speeds (three pilots), (C) purchased tire and armor driving with a curve and a brake span, after a readiness
gate on the upgrade route (three pilots), (D) Plasma against a throttling P1 (one pilot), (E) checks. One Wine session
at a time, headless (the runner's default virtual display). Before each launch the 1-minute load was below 3 and the
prefix profile hash `4cf7647c…` was checked; the same check was logged after each run (`/tmp/mcr13/pilot-gates.log`,
not committed). Every run restored the prefix profile (the purchase runner's `profile_restored`; for the upgrade runs the restored hash equals the pre-run hash). The
load gate blocked several launches and the runs waited for it in the background. One launch did not wait, see
Blockers. Post-run load was often 4 to 13 from other builds on the same host.

### Summary

- **Path A, type-2 hazard (world 46): observed, native exact.** The round-12 planner blocker is bypassed by a prepared pose
  (`FUN_PREPARE_POSE`) on the hazard footprint (1.03138, -1.29992), heading +Y, throttle from 500. A pass-over hit at
  tick 539 takes P0 from 60 to 40, and the native replay matches health on all 202 ticks. A parked car on the footprint
  takes three hits at 499, 523 and 547 (60, 40, 20, 0): a 24-tick cooldown and 20 damage per hit, the native cadence
  (native hits 0, 24, 48 from its own start). The Original's sound enqueue carries id -1 (the call returned -1) once per contact
  entry (tick 539, and tick 499 when parked), and none at the cooldown re-hits.
- **Path B, two-driver contacts with unequal models and speeds: observed, native exact.** B1 (P1 model 2, health 80) and
  B2 (P0 model 2, the swap) both take head-on contacts at approach planar speeds of 1.95 and 1.07 (telemetry units). Damage is
  unequal (5 and 3), with the other driver as the damage source. Native exact with
  `--collision` on every tick (health exact; positions within 3e-8; velocities within 6e-8). B3, a parallel sideswipe, made
  no contact (closest approach 0.17 units). **The `c > 0` separating branch is not reached** (see Blockers).
- **Path C, purchased tire and armor driving: observed, native exact.** The round-11 gate was extended to the upgrade
  route: references are named by garage state (`p0_garage_m<M>t<T>a<A>`), and C1 (fixed-time, with captures) produced
  17 references. C2 (gated, engine level 3) is byte-identical to the round-12 capture (SHA-256 `b51790d1…`) with 18 of 18
  gates matched and no timeout. C3 (tire 3, armor 3; throttle, a right-steer curve, then a brake span): max health 120
  (armor 3, from 60), a wall or barrier contact at 597 (120 to 112, inferred from the course-edge pattern), and the native `fun_drive_compare` replay is exact over 680
  ticks (position 3.7e-8, velocity 7.3e-8, health exact). The brake span began after that contact, so the car reversed
  (see Blockers): this is a reverse-after-impact case, not a braking-from-speed case.
- **Path D, Plasma against a throttling P1: observed, native exact.** P0's Plasma (garage cell 4) hits P1 at tick 517
  (60 to 30). P1 is driving from tick 500 and has moved 0.035 units at impact, so the target is only marginally moving.
  Native exact over 402 ticks (positions and velocities within 2.2e-16; projectiles 4.8e-9; counts equal).
- **Native changes: none.** No Original mismatch was found. The replay was rebuilt from the current dev libraries
  (`/tmp/mcr13/fun_pair_replay_r13`), and every pair and drive comparison in this round was rerun on it with the same results
  (the round-12 binary is older than the collision edits of this session).

### Pilots (round 13, 10 new runs; budget per path: A 3 of 3, B 3 of 3, C 3 of 3, D 1 of 1)

| Run | Path | Setup | Outcome |
| --- | --- | --- | --- |
| `mcr13-r13-haz46-a` | A | `fun_purchase_contact_run.py --world 46 --buy none --pose-um 1031380,-1299920,0,1570796,0,1000000 --pose-tick 499 --p0-key 500:560:0x01 --end-tick 700` (gated menus, world-41 references) | **captured**; P0 60 to 40 at 539; native exact |
| `mcr13-r13-haz46-audio-a` | A | same, `--audio-trace` | **captured**; same health; sound request id -1 at 539 (call 0x4100f5) |
| `mcr13-r13-haz46-parked-a` | A | `--pose-um 1031380,-999920,0,0,1000000,0 --end-tick 560 --audio-trace` (no keys) | **captured**; P0 60, 40, 20, 0 at 499, 523, 547; one sound request (499) |
| `mcr13-r13-unequal-b` | B | `--buy none --model 0 --model1 2 --pose-um 4852646,-1000000,0,4712389,0,-1000000 --p0-key 500:640:0x01 --p1-key 500:600:0x01 --end-tick 700` | **captured**; contact at 585, P0 60 to 55, P1 80 to 77; native exact with `--collision` |
| `mcr13-r13-swapped-b` | B | as above with `--model 2 --model1 0` | **captured**; contact at 583, P0 80 to 77, P1 60 to 55; native exact |
| `mcr13-r13-sideswipe-b` | B | `--model1 0 --pose-um 5002700,-2900000,0,1570796,0,1000000` (P0 0.15 right, 0.46 behind), keys as above | **captured, no contact** (closest approach 0.17 at 700); native agrees (no damage) |
| `mcr13-r13-upg-calib-m3` | C | `fun_upgrade_runtime.py --model 0 --motor 3 --max-tick 1100 --p0-key 500:1100:0x01 --capture-screens` (fixed time) | **captured**; telemetry byte-identical to `mcr13-upgrade-drive-m0-m3b`; 17 references built |
| `mcr13-r13-upg-gated-m3` | C | same, `--gate-refs gate-refs/mcr13-r13-upg-refs-m3` (validation) | **captured**; 18 of 18 gates matched; telemetry byte-identical to the round-12 capture |
| `mcr13-r13-tire-armor-c` | C | `--tires 3 --armor 3 --max-tick 680 --p0-key 500:540:0x01 --p0-key 540:600:0x09 --p0-key 600:640:0x02 --gate-refs …/refs-m3 --capture-screens` | **captured**; 15 gated, 6 fixed (tire and armor clicks); native exact over 680 ticks |
| `mcr13-r13-plasma-moving-d` | D | `--buy weapon:4 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --p0-key 500:506:0x40 --p1-key 500:530:0x01 --end-tick 900` (gated) | **captured**; P1 60 to 30 at 517; native exact |

Gate timeouts: none in the gated launches. Calibration references: `analysis/raw/qa-harness/gate-refs/mcr13-r13-upg-refs-m3`
(engine states, from C1) and `…/mcr13-r13-upg-refs-t3a3` (tire and armor states, from C3; built but not used by a gated run).

### Path A details: why the planner was not needed

- The round-12 planner route (`mcr_hazard_planner`, world 46) starts at the DAT start (-0.2785, 7.2321) and never reaches the
  footprint (best approach 0.36). The pilot starts P0 on the footprint's approach by `FUN_PREPARE_POSE` at tick 499 (the
  original places the car there; the grid start is not used). The approach was chosen with the native replay (no
  Original run): a pose 1.0 unit before the footprint, heading +Y, with throttle from tick 0, passes over it and takes the hit;
  a parked car on the footprint hits every 24 ticks.
- The contact test is the type-2 record's point (radius 0): `original_object_contact` with radius 0 in
  `src/simulation/physics/contact.cpp` (the native code, not changed in this round). The damage path is `self_damage(20)` with
  `hazard_cooldown = 24`. The Original damage source is 0 (the own participant, `a0c` 0xFFFFFFFF to 0), as the native does.
- **Sound (observed request, inferred meaning).** `AUDIO_TRACE` logs one enqueue at `0x004100f5` on the contact tick. The
  call is in the per-record loop: the sound id is read from a per-kind table (`movsx edx, word [edi+0xc]`, then `[edx+esi+0x18]`)
  and it is -1 for kind 12, the type-2 record. So the Original asks for no key. The native has no hazard key for type 2
  (D3), which is consistent with that. The table entry itself was not read statically.

### Path B details

- B1 and B2 use the round-12 head-on geometry (P0 1.44 units ahead, facing -Y; P1 from its grid cell, facing +Y). The
  model changes the car's health, extents and mass: model 2 starts at 80 health, the Micro at 60.
  Approach speeds: P0 -1.95 and P1 +1.07 (B1, tick 584). Both are approaching (`c < 0`) before the contact.
- Native `--collision` requires the car-to-car step from the pose tick, as in round 12. The extents and masses come from
  the run's own collision trace (`fun_collision_calls.bin`), so the model-specific values are the Original's.

### Path C details

- C2 is the validation the brief asked for: the gated route reproduces the round-12 engine-3 capture byte for byte
  (`mcr13-upgrade-drive-m0-m3b`, telemetry SHA-256 `b51790d1…`). The gate matched all 18 screens, including the garage
  states `p0_garage_m1t0a0`, `m2t0a0` and `m3t0a0` (the back click).
- The gate's garage names carry only the purchased levels; the picture depends on the levels alone, so the same reference
  serves any route through that state. Its limitation: the adjacent garage states were not measured against the threshold of 6, so a premature match is possible.
  A premature match would change the click's timing, not its target. The gate therefore protects the menus and the garage
  entry; it is not measured to protect each bar step.
- C3 native comparison: `analysis/qa_harness/fun_drive_compare.py RUN --native-bin /tmp/mcr13/fun_pair_replay_r13 --levels 0,3,3
  --end-tick 679`. The curve (right steer with throttle, 0x09) and the brake (0x02, down) are both replayed.

### Native and tool changes (round 13)

- No native source change (`src/`, `include/`, and the collision files are the static agent's and were not edited).
- `analysis/qa_harness/fun_purchase_contact_run.py`: `--audio-trace` (shim `AUDIO_TRACE=1`, `qa-io/audio_events.txt` in the
  manifest outputs).
- `analysis/qa_harness/fun_upgrade_runtime.py`: `build_named_clicks()` gives the screen before each click with the same timing
  as `build_clicks()` (checked equal over 432 parameter sets; `build_clicks()` is now a wrapper). New `--gate-refs DIR`,
  `--gate-timeout` and `--capture-screens` (same protocol as the purchase runner); the manifest records `screens`, `gate`,
  `capture_at_seconds` and `evidence_dir`. Garage pages are named `p0_garage_m<M>t<T>a<A>`.
- `tests/test_fun_upgrade_runtime.py`: two new tests (`NamedClicksTest`): the named schedule keeps the fixed timings, and
  the garage names follow the purchased levels. 13 of 13 pass.

### Blockers (round 13, exact)

1. **`c > 0` (separating contact) not reached.** B1 and B2 are approach contacts (`c < 0`). B3 never touched. The trace does
   not give `c` directly; reaching it needs a contact that is still overlapping after it starts to separate, or an instrumented
   replay (the collision code is the static agent's).
2. **Live Fun race with the car-to-car pass: not compared.** The native side of every Path B run is `fun_pair_replay`
   (`CombatScenario` with `--collision`), not the viewer's Fun drive-loop pass.
3. **Fast moving target: not reached.** Key spans start at tick 500 and the pilot tooling does not set a car's velocity, so
   the P1 target in Path D is nearly stationary at impact (0.035 units). The shim's pose preparation sets position only.
4. **Braking from speed: not captured.** The brake span of C3 started after a barrier contact at 597; the car then reversed
   under the down key (speed 0.9 rising to 1.8). The reverse-after-impact path matched natively; a clean brake from a steady
   speed on a straight line is still open.
5. **Gate protocol breach.** `mcr13-r13-haz46-audio-a` was launched with the 1-minute load logged at 3.01 (the gate requires
   below 3). The gate log records it (`GATE-BREACH`). The launch did not disturb the run: its health and sound trace equal
   the first pass-over run `mcr13-r13-haz46-a`.
6. **Tire and armor state references are unvalidated.** `mcr13-r13-upg-refs-t3a3` was built from C3 and has no gated run.
7. **Load.** Post-run load was often above 3 (up to 13). The gate was checked before each launch only.

### Validation (round 13)

- Native pair and drive compares rerun on `/tmp/mcr13/fun_pair_replay_r13` (built from the current dev libraries):
  the table above. A3's health column differs at tick 499 only because the native applies the pose at tick 0 (its cadence,
  0, 24 and 48, matches the Original's 499, 523 and 547 with the same 20-point steps).
- `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`: 100 of 100 passed
  (`native-race-projection-local-capture` skipped by design). `ctest --preset core` with the same exclusions: 97 of 97
  (`msd-local-asset` disabled, `native-race-projection-local-capture` skipped by design).
- `tests/test_fun_upgrade_runtime.py`: 13 of 13 pass (pytest).
- Build: `cmake --build --preset dev` and `--preset core` pass. The src/ and include/ tree was unchanged for more than 10
  minutes before the dev build (last edit about 36 minutes before it); it was checked again before the smoke run.
- Smoke matrix: **33 of 33 PASS, 0 FAIL**, exit 0 (11 deathmatch, 11 capture, 11 keep) on `build/dev/mini-car-racing` (SHA-256 `bdbd7e057ee89f518750a706536af835fbe8565889c8481528f47f00bddc06bb`), run after the last build with src/ and include/ unchanged. Log: `/tmp/mcr13/r13-smoke.log` (not committed). The smoke is not a parity proof.

## Specials, EMP deferral, fast Plasma and separating contact, round 15 (MCR-13, 2026-12-08)

### Summary

- **Jumpjets, SPACE (path A):** observed on model 0 (`mcr13-r15-jump-space-a`). Native z within 1.7e-9 and vz within
  1.0e-8 over 700 ticks; the live charge goes 1 to 0 at 504 on both sides. Verdict: verified (bounded, stationary launch).
- **Nitro, SPACE (path B):** observed on model 7 (`mcr13-r15-nitro-space-b`). Native positions within 2.3e-7 and velocities
  within 2.3e-7 over 760 ticks; boost 504 to 671. Verdict: verified (bounded, model 7, levels 0).
- **EMP-latched press (path C):** observed in the Original (`mcr13-r15-emp-nitro-c2`). P0's Nitro press, latched at 702 during
  an EMP (527 to 887), activates at 888, the first tick after the clear. The native sampler now defers the edge the same way
  (`FunRearActionSampler`, unit-tested). No native end-to-end replay: `fun_pair_replay` cannot drive a P1 shooter.
- **Rear-end contact (path D):** `mcr13-r15-rearend-d1`. The only contact is the setup overlap at tick 499 (c = 0). Native
  exact on all rows with `--collision`. **c > 0 was not reached.**
- **Plasma at a fast P1 (path E):** `mcr13-r15-plasma-fast-e`. P1 at planar speed about 2.0 when hit at 635 (60 to 30). The
  native hit is at the same tick. With `--collision`, positions and velocities agree within 2e-7 and the projectile within
  4e-9 over 900 ticks.

### Pilots (round 15)

Budget per path: A 1 of 3, B 1 of 3, C 2 of 3, D 1 of 3, E 1 of 3. Launches that failed before Wine started (a parser
rejection and a refused reused run directory) are not counted; the first Wine run of C is counted (its geometry did not
produce an EMP hit). Every launch that reached Wine passed the 1-minute load gate (below 3) and the prefix profile hash
`4cf7647c` check before it; the post-run check logged `4cf7647c ok` after each one (`/tmp/mcr13/pilot-gates.log`, not
committed). Post-run loads reached 8.9, so the gate was checked only before launches.

| Run | Route | Key facts | Native comparison |
| --- | --- | --- | --- |
| `mcr13-r15-jump-space-a` | Jumpjets bought (cell 3, model 0, levels 0/0/0), `KEY 500:506:0x100` | live charge 1 to 0 at 504 | `fun_drive_compare`, 700 ticks |
| `mcr13-r15-nitro-space-b` | Nitro bought (cell 4, model 7, levels 0/0/0), `KEY 500:506:0x100` | boost 504 to 671, health 80 to 73 at 640 | `fun_drive_compare`, 760 ticks |
| `mcr13-r15-emp-nitro-c` | first attempt: P1 weapon 6 on model 0, P0 2.4 units away facing away | no EMP reached P0; P0 80 to 77 at 755 (not investigated) | none |
| `mcr13-r15-emp-nitro-c2` | P0 Nitro bought (model 7), P0 SPACE 700 to 1010; P1 EMP-Missile (model 4) front 1 at 504 to 510, P0 0.63 units ahead | EMP 527 to 887 on P0 (80 to 70); boost at 888 | unit tests only (no P1 shooter) |
| `mcr13-r15-rearend-d1` | P0 at y -2.49 facing +y, P1 forward at 500 to 600 | both cars 60 to 60; one contact at 499, c = 0 | `fun_pair_compare --collision`, 504 to 700 (0.0 on all rows) |
| `mcr13-r15-plasma-fast-e` | Plasma bought (model 0), P0 front 1 at 624 to 630; P1 forward at 500 to 700 | P1 hit at 635, speed 2.0 before | `fun_pair_compare --collision`, 900 ticks |

### Native and tool changes (round 15)

- **Native EMP deferral.** `FunRearActionSampler` (`include/mcr/simulation/fun_rear_mine_world.hpp`) latches the held bit on
  the six-tick poll regardless of EMP and evaluates the edge on every body tick. While the car's EMP mask is nonzero the edge
  and the copy to the previous state are skipped (`FUN_0040aef0` returns before both). The five call sites pass the EMP
  state: the drive loop (extra and rear), `CombatScenario` (extra and rear) and the hosted rear deployment
  (`fun_participant_combat.cpp`). Tests in `tests/fun/fun_mode_session_test.cpp`: a press latched during EMP fires at the first body
  tick after the clear; a press released before the clear does not; a press held through EMP is not a new edge; a Nitro
  activation at that edge spends one charge.
- **`analysis/qa_harness/fun_drive_compare.py`, charge column.** The charge was read from word 2 of `fun_extra.bin` (+0x974,
  the raw garage level). The live charge is word 3 (+0x978). Rounds 12 to 14 never fired a special in a compared run, so the
  error was not visible. The native model is now the run's `requested.model` (Nitro ran on model 7).
- **`analysis/qa_harness/fun_collision_sign.py`.** A call whose AABB stage passes (`aabb_overlap`) is counted as an overlap
  call even when no body changes. Contact counts are unchanged on the round-13 captures. The shim is unchanged.
- **`analysis/qa_harness/fun_purchase_contact_run.py`, `--p0-key`.** The P0 parser now accepts the `0x100` extra bit (masks
  up to `0x1FF`); the P1 parser is unchanged (`0xFF`). The shim already reads bit 8 for driver 0.
- **`analysis/qa_harness/fun_pair_replay.cpp`:** unchanged. The special is driven as the `0x100` extra bit with
  `FUN_EXTRA_DIK=0x39` (SPACE).

### Blockers (round 15, exact)

1. **`c > 0` (separating contact) not reached.** Path D's only contact is the setup overlap at tick 499 with zero relative
   velocity. The purchase runner's key spans start at tick 500, so a leader already moving away at the overlap cannot be set up.
   Two path-D pilots remain in budget; they were not run because the setup needs a different design, not a repeat.
2. **Native end-to-end EMP case.** `fun_pair_replay` supports only the P0 weapon and P0 extra, so a P1-shooter EMP has no
   native replay. The deferral is covered by unit tests on the native side.
3. **Unexplained health changes, not investigated.** `mcr13-r15-emp-nitro-c`: P0 80 to 77 at 755. `mcr13-r15-emp-nitro-c2`:
   P0 70 to 68 after the EMP and P1 100 to 97 at 1000.
4. **Still open from round 13:** a live Fun race with the car-to-car pass; braking from a steady speed; Nitro and Jumpjets on
   other models, levels, slopes, landing and horizontal air motion.
5. **Load.** The gate was checked before each launch. Loads after runs reached about 9 when other work ran; this is not a
   parity issue but it is not controlled either.

### Validation (round 15)

- Native compares rerun on `/tmp/mcr13/fun_pair_replay_r15` (built from the current dev libraries) for A, B, D and E. The
  numbers in the summary are from that run.
- Build: `cmake --build --preset dev` and `--preset core` pass. The src/ and include/ tree was unchanged for more than 10
  minutes before the smoke run (checked with a marker file: zero changed files).
- `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`: 100 of 100 passed
  (`native-race-projection-local-capture` skipped by design). `ctest --preset core` with the same exclusions: 97 of 97
  (`msd-local-asset` disabled, `native-race-projection-local-capture` skipped by design).
- `check_docs.py` passes. `mcr_preservation_audit.py` regenerated; `--check` passes.
- Smoke matrix (`env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
  analysis/scripts/mcr-fun-frontend-smoke.py --mode all`): **33 of 33 PASS, 0 FAIL** (11 deathmatch, 11 capture, 11 keep),
  exit 0, on `build/dev/mini-car-racing` (SHA-256 `c4171359d17a9c575669e9ad2cd215a55c68deded90ff68be452bd920868a819`).
  Log: `/tmp/mcr13/r15/smoke.log` (not committed). The smoke is not a parity proof.

## Separating contact, moving Jumpjets and the EMP health drops, round 16 (MCR-13, 2026-12-08)

Labels: **observed** = Original trace or native comparison in a run; **static** = pinned x86 read; **inferred** = reasoned
from observed rows. Native-only changes made in the same tree by another session are listed in
[MCR-13-ROUND16-NATIVE.md](../analysis/evidence/MCR-13-ROUND16-NATIVE.md); they are not repeated here.

### Summary

- **Task 1, separating car-to-car contact (`c > 0`): observed and native-compared.** Run `mcr13-r16-sep-a`: P1 drives
  forward from tick 480 and P0 is posed behind it at tick 499 (the round-15 rear-end geometry). The Original's collision
  calls give `c = +1` for both victims at tick 499 (zero damage) and `c = -1` at tick 500 (P1 60 to 59). The native
  `fun_pair_compare --collision` run matches health exactly on all 202 rows and positions and velocities within 1.5e-8.
- **Task 2, the unexplained EMP health drops: explained, no native bug.** P0 80 to 77 at 755 (run `mcr13-r15-emp-nitro-c`)
  is a barrier impact (self source). P0 70 to 68 and P1 100 to 97 at 1000 (run `mcr13-r15-emp-nitro-c2`) is one
  car-to-car contact in which the boosted P0 hits the parked P1. Both are reproduced by the native replay at the same ticks.
- **Task 3, moving Jumpjets: observed and native-compared, with a limit.** Run `mcr13-r16-jump-move-b`: Jumpjets bought,
  throttle from 500, SPACE with throttle at 534 at about 1.19 units/s. Native matches positions, velocities, z, vz and the
  charge over 620 ticks. The vertical term from horizontal motion is zero on this flat grid (see Limits).

### Native and harness changes (round 16)

- `analysis/qa_harness/fun_purchase_contact_run.py`: P1 key spans may start from tick 480 (P0 spans still start at 500 or
  later). The `--pose-tick` precedence rule now applies to P0 spans only. The manifest records `p1_leads_pose`.
- `analysis/qa_harness/fun_pair_compare.py` (round-16 part): with `--collision`, a P1 that is scripted before the pose tick
  starts from its tick-0 pose. Before this change the native P1 started from its pre-call state at the pose tick, which
  would have dropped its early drive. Runs without early P1 spans take the same path as before.
- No shim change. The round-16 native `--p1-weapon` and `--extra` options used for the EMP case are the other session's
  in-tree work (`fun_pair_replay.cpp`); the replay binary was rebuilt from the current source for these compares.

### Pilots (round 16)

Budget per path: 1 (separating contact), 0 (EMP health, no new run needed), 2 (moving Jumpjets). Every launch passed the
1-minute load gate below 3 and the prefix profile hash `4cf7647c` check before it, and the post-run check logged
`4cf7647c ok` (`/tmp/mcr13/pilot-gates.log`, not committed). Loads after runs reached 8 to 15 (Wine and Xvfb themselves).

| Run | Route | Key facts | Native comparison |
| --- | --- | --- | --- |
| `mcr13-r16-sep-a` | P1 model 0, `--p1-key 480:600:0x01`; P0 model 0 posed at 499 (`-2.49`, facing +y); no garage purchase | `c = +1` both victims at 499, no damage, P0 leaves at 0.776; `c = -1` at 500, P1 60 to 59 | `fun_pair_compare --collision`, 202 rows, health exact |
| `mcr13-r16-jump-move-a` | Jumpjets route, `KEY 500:530:0x01`, `530:536:0x101`, `536:620:0x01` | launch failed: the garage Jumpjets click (fixed time, tick 91) landed while the menu was behind the gated steps; the extra slot stayed empty | counted as a failed launch; native diverges at 534 (the native launch has no Original counterpart) |
| `mcr13-r16-jump-move-b` | same route as `-a` | Jumpjets id 0, charge 1 to 0 at 534; speed 1.19 at 534; vz 0.88 at 534 | `fun_drive_compare --extra-id 0`, 620 ticks, charge exact |

No new run for the EMP health drops: both source traces were read from the existing round-15 runs and the native replays
were run on them.

### Task 1: separating contact (observed, native-compared)

- **Observed (Original, `fun_collision_calls.bin`, `fun_collision_sign.py`).** At tick 499 the pair (P1 leading, P0 stationary
  behind, overlapping by about 0.05) gives `c = +1` for both victims. Neither car takes damage. The separating branch still
  reflects the velocity: the stationary P0 leaves at about 0.776 toward P1. At tick 500 the same pair is approaching
  (`c = -1`, P0 at 0.776, P1 at 0.06), and P1 takes 1 (60 to 59). Positions and the overlap clear by tick 501.
- **Native.** `fun_pair_compare --collision` over 202 rows (ticks 499 to 700): health exact on both; P0 x exact, velocity
  within 1e-13 (x) and 3e-18 (y); P1 y within 4.4e-9, velocity within 1.5e-8 in y. The contact at 499 is zero impulse on
  health but not on velocity, and the replay matches it.
- **Verdict:** verified (bounded: one separating call with planar speed about 0.8, one approach contact at 500, stationary
  follower). The round-13 blocker "c > 0 not reached" is closed for this geometry.
- **Not reached:** a separating contact at higher speed or with unequal masses; a live race with the pass enabled.

### Task 2: the EMP-run health drops (static and observed; no native change)

- **`mcr13-r15-emp-nitro-c`, P0 80 to 77 at 755.** The pose row has damage source `+0xa0c = 0` (self). P0 is alone in its
  path, and its x changes by about -0.008 per tick from 755, at y 0.38, during the boost (702 to 870). Static reading of
  `FUN_00409650` (`MCR-13-DAMAGE-HANDLING-EFFECTS.md`): a barrier impact with no open recent-hit window is attributed to
  the car itself. **Inferred:** barrier. Native (`fun_pair_compare`, `FUN_PAIR_EXTRA=1:1`, no collision step): P0 health
  identical on all 512 rows, and 77 at 755 on both sides.
- **`mcr13-r15-emp-nitro-c2`, P0 70 to 68 and P1 100 to 97 at 1000.** There is exactly one car-to-car call in the run, at
  1000, with `c = -1` for both victims: the boosted P0 pushes the parked P1 (P1 moves from about -2.49 to -2.79 by 1019).
  The source fields match the collision pass: P0 `+0xa0c = 1` (the other car), P1 `+0xa0c = 0`. The earlier 70 at 527 is
  the EMP missile from P1 (source 1). Native end to end (`--p1-weapon 6:1 --extra 1:1 --collision`, 512 rows): health exact
  on both cars at 527 and 1000, EMP mask exact, the charge exact over 352 rows, the boost timer exact over 512 rows
  (boost 888 to 1010 on both sides), P0 position within 6e-8 and the P1 projectile within 4.7e-9.
- **Verdict:** both drops are explained and reproduced. No native fix was needed in this round.

### Task 3: moving Jumpjets (observed, native-compared)

- **Observed, `mcr13-r16-jump-move-b`.** P0 accelerates from the grid under throttle from 500. At 534 (poll tick) SPACE
  is pressed with throttle held. The planar speed is 1.19 at 534 and 1.22 at 535, the charge goes 1 to 0 at 534, and
  vz is 0.88 at 534, then 0.855, 0.83, 0.73 and 0.23 at 535, 536, 540 and 560. z rises to about 0.12 by 560.
- **Native (`fun_drive_compare --extra-id 0 --levels 0,0,0`, 620 ticks).** x within 1e-11, y within 6e-12, vx within
  1e-20, vy within 6e-11, z within 1.3e-9, vz within 1.0e-8, charge exact (1 to 0 at 534, the press tick). Health unchanged.
- **Verdict:** verified (bounded: model 0, levels 0, flat grid, one press at speed about 1.2 units/s).
- **Limit.** The static formula is `+0x748 = dot * sin(pitch) + 0.88` with `dot` the forward dot planar velocity. At 534 the
  observed vz is exactly 0.88, so `dot * sin(pitch)` is zero on this grid (inferred: pitch 0 on flat ground). The moving
  car is therefore tested for position and velocity but the horizontal contribution to vz is not isolated. A slope or a
  banked start is needed for that.

### Blockers (round 16, exact)

1. **Horizontal-motion term of Jumpjets (dot * sin(pitch)) not isolated:** needs a slope or a pitched start.
2. **Garage purchase timing under load:** the Jumpjets route has one fixed-time click (tick 91) after gated steps. A slow
   gated step (`p0_sel_m0`, 24.6 s at load 15) moved the screen past it and the purchase was lost (`-a`). The fixed click
   needs a reference image (`--capture-screens` calibration) to be safe.
3. **Separating contact at higher speed:** not run; the purchase runner's key spans now allow a leader from 480 only.

### Validation (round 16)

- Native replays were rebuilt from the current `analysis/qa_harness/fun_pair_replay.cpp` with the same flags as the library
  build (`c++ -I include -O2 -std=c++20`, linked against `build/dev/libmcr_vehicle_simulation.a` and `libmcr_core.a`).
  The rebuilt binary reproduced the round-15 run-c numbers exactly.
- `cmake --build --preset dev` and `--preset core` pass. `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`: 101 of 101 passed. `ctest --preset core` with the same exclusions: 98 of 98 passed (`msd-local-asset` disabled by design).
- `check_docs.py` passes. `mcr_preservation_audit.py` regenerated; `--check` passes.
- The tree also contains the other session's uncommitted source, test and documentation edits; the builds and tests above include them. Nothing is committed.

## Unequal-model separation, Jumpjets on a ramp, course-24 recapture and the final smoke, round 17 (MCR-13, 2026-12-08)

Labels: **observed** = Original trace or native comparison in a run; **static** = pinned x86 read or the
static formula; **inferred** = reasoned from observed rows. Path budget: A 1 of 3 new pilots, B 1 of 3, C 1 of 3.
Every Wine launch passed the 1-minute load gate below 3 and the prefix profile hash `4cf7647c` check before it,
and the post-run check logged `4cf7647c ok` (`/tmp/mcr13/pilot-gates.log`, not committed). Loads after runs were
3 to 18 (Wine, Xvfb and the build). Native builds were refreshed from the final tree before the compares.

### Summary

- **Task 1, separating contact with unequal models: observed and native-compared; higher speed not reached.**
  Run `mcr13-r17-sep-m7-a`: P0 (follower) on model 7, P1 (leader) on model 0, the round-16 geometry. `c = +1` for
  victim 0 at tick 499 and `c = -1` for both victims at 500 (`fun_collision_sign.py`: 711 calls, 2 positive, 2 negative).
  Native `fun_pair_compare --collision --model0 7 --model1 0`: health exact on both (P0 80, model 7's health), positions
  within 4.4e-9, velocities within 1.5e-8. The leader is still at planar speed about 0.78 at contact, the same as
  round 16. **Not done: a leader at higher speed.** See Blockers.
- **Task 2, Jumpjets on a pitched ramp start: observed and native-compared; the vertical term is isolated.** Run
  `mcr13-r17-jump-slope-a` (world 47, ramp x 3.25 to 6.5, z 0 to 0.5): Jumpjets bought, model 0, levels 0, SPACE at 798
  while climbing at pitch 0.1655 rad. `fun_drive_compare` (502 ticks, 499 to 1000): x 1.5e-8, y exact, vx 1.0e-7,
  vy exact, z 9e-8, vz 2.9e-8, health exact, charge exact. At the charge-spend tick the observed `vel_z - 0.88` is
  0.311250 against `dot(forward, planar velocity) * sin(pitch) = 0.311250` (residual -1.1e-8).
- **Task 3, course-24 reverse drift: not reproduced in a fresh original capture.** The run named in
  `docs/DEVIATIONS.md` (`batch-c24-m7-left_turn`, absent since round 14) was recaptured. The native replay
  (`mcr_qa_harness.py compare --original-run`, no Wine) matches over 360 ticks: raw pose 4.9e-6 at most, speed 5.0e-6,
  `vel_z` 5.2e-7. The signed speed is negative from the reverse phase (-0.596 at tick 223), and the native matches
  there too. Over ticks 200 to 300 the positions agree within 6.8e-7, including the tick-283 wall window. The
  round-14 drift of about 0.001 per tick is therefore not present in this capture. What produced the older
  discrepancy is not known: the old file is not in this checkout, so it cannot be compared.
- **Task 4, final smoke on the final native tree: 33 of 33 PASS, 0 FAIL.** See the validation section.

### Pilots (round 17)

| Run | Route | Key facts | Native comparison |
| --- | --- | --- | --- |
| `mcr13-r17-sep-m7-a` | P0 model 7 (follower, parked, pose at 499 `4852646,-2490000,0,1570796,0,1000000`), P1 model 0 leader, `--p1-key 480:600:0x01`, no garage purchase | `c = +1` victim 0 at 499; `c = -1` both at 500; P1 60 to 59 at 500 in the native rows (P0 starts at 80, model 7) | `fun_pair_compare --collision --model0 7 --model1 0 --levels 0,0,0 --world 41`, 202 rows |
| `mcr13-r17-jump-slope-a` | Jumpjets bought (`--buy special:3`), model 0, world 47, pose `0,2400000,0,0,1000000,0` at 499 (ramp foot, facing +X), P1 parked at `-7000000,2400000,500000,...` on the far plateau (`FUN_PREPARE_POSE_CAR1`), keys `500:798:0x01`, `798:804:0x101`, `804:1000:0x01`, `FUN_EXTRA_DIK=0x39` | captured, race entered; no health change; the pitch at the press is 0.1655 rad | `fun_drive_compare --extra-id 0 --levels 0,0,0 --world 47 --end-tick 1000` (new pose and jump-term options, below) |
| `batch-c24-m7-left_turn` | solo time trial, course 24, model 7, scenario `left_turn` (the run named in DEVIATIONS) | `valid_drive`, 360 green ticks, max speed 3.33; signed speed negative from the reverse phase | `mcr_qa_harness.py compare --original-run`, diff report `batch-c24-m7-left_turn-native-r17` |

Runs with a parked P1 or a slope route: no native change was needed for any of them. Ignored raw captures are under
`analysis/raw/qa-harness/`.

### Native and tool changes (round 17)

- **No `src/` or `include/` change in this round.** The native changes in the tree (`race_voice.*`,
  `native_race_viewer.cpp` default car-to-car pass, `fun_vehicle_collision_pass.hpp`) were made by another session
  and are final; the quiet window below was measured after them.
- **`analysis/qa_harness/fun_drive_compare.py`, three additions (QA tool only):**
  1. `--pose-um X,Y,Z,YAW,FX,FY` or the manifest's `prepared_pose`: the native P0 starts at the prepared pose and the
     comparison begins at the pose tick. Before, the start was the tick-0 telemetry pose (the grid), which is wrong for a
     run that prepares a pose at 499.
  2. `parse_p0_keys` accepts the purchase runner's `[start, end, mask]` lists as well as the upgrade runner's strings.
     Before, the purchase manifests failed the compare.
  3. A `jump_term` block: at the charge-spend tick, observed `vel_z - 0.88` against `dot(forward, planar velocity) *
     sin(pitch)` from the telemetry pitch.
- **Collision default.** `MCR_FUN_VEHICLE_COLLISIONS` was left unset for all round-17 runs. A1 uses `fun_pair_replay`
  with `--collision` (the replay does not read that variable). B1 is a single car. The course-24 compare uses the viewer,
  and I recompared it with `MCR_FUN_VEHICLE_COLLISIONS=0`: `diff_report.json` `max_abs` is identical to the default run
  (raw pose 4.918e-6 both). The course is solo, so the pass has no partner.

### Blockers (round 17, exact)

1. **Higher leader speed (task 1) not reached.** P1 key spans start at 480 (the countdown ends there, inferred from the
   480 start), and the pose of the follower is applied at its tick (499 here). The leader is at about 0.78 units/s at
   that tick, the same as round 16. A faster leader needs the follower placed at the leader's later position, and the
   native replay applies the follower pose at tick 0. The replay would then have the follower on the leader's path
   before the pose tick, so it cannot match the Original without a pose-at-tick path. That needs a `CombatScenario`
   state setter (no public API exists), which is a library change and was not made after the native freeze.
2. **Separating contact at speed with a second unequal pair** not run: budget A 1 of 3 used; the blocker above applies.
3. **Jumpjets on the ramp:** the descent, the landing and a higher-speed launch are not run. The pose is at the ramp
   foot (flat), so the slope is reached while the car climbs (inferred from the pitch of 0.1655 rad at the press).
4. **Course-24 drift cause:** not located. The fresh capture does not show it, so there is nothing to fix from it.

### Validation (round 17)

- **Quiet window.** The coordinator's native freeze was at 16:23:14 UTC (marker `/tmp/mcr13/r17/quiet-start.marker`).
  `find src include -newer <marker>` returned 0 files at 16:33:20 (after 10 minutes), and 0 again after the smoke.
- **Dev rebuild.** `cmake --build --preset dev` rc 0 at 16:35 (after the window opened, no source change). Binary
  `build/dev/mini-car-racing` SHA-256 `740e628c58fec099937c39c0ad82b3f05894095727ef775d4e9145395bd71c4e`.
  The build printed `ninja: warning: premature end of file; recovering` and one `-Wunused-function` warning in
  `tests/fun/fun_damage_effects_test.cpp` (not in this round's files).
- **Smoke matrix.** `env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
  analysis/scripts/mcr-fun-frontend-smoke.py --mode all`: **33 of 33 PASS, 0 FAIL** (11 deathmatch, 11 capture, 11
  keep), exit 0, on the binary above. Profile hash `4cf7647c` before and after. Log `/tmp/mcr13/r17/smoke.log` (not
  committed). The smoke is not a parity proof.
- **Native builds.** `fun_pair_replay` rebuilt from `analysis/qa_harness/fun_pair_replay.cpp` against
  `build/dev/libmcr_vehicle_simulation.a` and `libmcr_core.a` after the final dev build.
- **Tests and documents.** `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`:
  102 of 103 passed, 1 skipped by design (`native-race-projection-local-capture`), exit 0. `ctest --preset core` with the
  same exclusions: 100 of 100 passed (`msd-local-asset` disabled by design), exit 0. `check_docs.py` passes.
  `mcr_preservation_audit.py` regenerated; `--check` passes.
- Nothing is committed.

## Upgrade drive for models 1 to 7, moving rear contacts and a natural contact, round 20 (MCR-13, 2026-12-10 and 2026-12-11)

### Summary

- **Upgrade drive, models 1 to 7 at levels 5/5/5.** Seven Original runs (`mcr13-upg-m<N>-555-drive`), 900 ticks each, with
  throttle, steering both ways, braking and reverse. Each matches natively on x, y, planar vx and vy at 2e-5 with no first
  mismatch (worst 8.0e-7). Results: [MCR-13-UPGRADE-DRIVE-PARITY.md, models 1 to 7](../analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md#models-1-to-7-at-levels-555-round-20).
- **Rear items with a moving P1.** `mcr13-mine-moving-a`, `mcr13-oil-moving-a`, `mcr13-emp-mine-moving-a` (native exact over
  142 rows each). Results: [MCR-13-MOVING-TARGET-PILOTS.md](../analysis/evidence/MCR-13-MOVING-TARGET-PILOTS.md).
- **Natural contact (no prepared pose).** `mcr13-mine-natural-a`: a car-to-car contact at 584 matches; the replay diverges
  from tick 628 before round 21; the per-tick order fix (the car-to-car pass runs before each car's contact pass, as in the Original) matches all 143 rows (`MCR-13-NATURAL-CONTACT-ORDER.md`).
- **Not run.** Oil and glue contact with upgraded tires: the purchase runner has no tire route for P1.

### Runs and commands

Drive runs (one per model; P0 keys are half-open spans):

```bash
python3 -I analysis/qa_harness/fun_upgrade_runtime.py --name mcr13-upg-m<N>-555-drive --model <N> \
  --motor 5 --tires 5 --armor 5 --gap 4 --max-tick 900 --timeout 420 \
  --p0-key 500:540:0x01 --p0-key 540:580:0x05 --p0-key 580:620:0x01 --p0-key 620:660:0x09 \
  --p0-key 660:700:0x02 --p0-key 700:760:0x02 --p0-key 760:800:0x06 --p0-key 800:840:0x0a
python3 -I analysis/qa_harness/fun_drive_compare.py analysis/raw/qa-harness/mcr13-upg-m<N>-555-drive \
  --native-bin analysis/raw/qa-harness/bin/fun_pair_replay --levels 5,5,5
```

Moving-car runs (glue layout; `--buy defense:1|2|4` with `--model 4`, `--pose-um 4852646,-2100000,0,1570796,0,1000000`,
`--p0-key 500:506:0x85 --p0-key 507:545:0x05 --p1-key 500:599:0x01 --end-tick 640`, gate refs
`analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a`). Native compare:
`fun_pair_compare.py RUN --native-bin ... --model0 4 --model1 0 --weapon 0 --rounds 0 --fire-tick 504 --hold-until 504 --end-tick 640 --rear-id N --pose-at --collision`
with `N` = 0 mine, 1 oil, 3 EMP mine.

The natural run has no `--pose-um` and no `--pose-at`: `--buy defense:1 --model 4 --p0-key 500:506:0x81 --p0-key 506:640:0x01
--p1-key 500:580:0x09 --p1-key 580:640:0x01`. It is compared with `--rear-id 0 --collision`, and the car-to-car calls with
`collision_compare.py RUN`.

### Native and tool changes

- `analysis/qa_harness/fun_drive_compare.py`: `check_purchased_armor` checks the requested armor against the snapshot's
  max health (`+0x904`, the native `model base + 20 * armor`). The result includes `observed_max_health`. Engine and tire
  checks are unchanged.
- `analysis/qa_harness/fun_upgrade_runtime.py`: the decode comment records that `+0xac0` reads 1 at every purchased level,
  so it is not the armor level.
- `tests/test_fun_drive_compare.py`: two armor cases added (six in total).
- `tests/fun/fun_upgrade_drive_asset_test.cpp`: the table `model_drive_cases` pins the Original rows for models 1 to 7. The
  case sets the armor-5 starting health explicitly, because `production_participant` reads the levels before the test sets
  them. No `src/` or `apps/` path does this.

### Blockers and open items

- **Natural car-to-car sequence diverges at 628.** The car-to-car calls match (`collision_compare.py` on
  `mcr13-mine-natural-a`: calls at 584, 616, 628, 629, 632 reproduce the Original's post-call velocities and damage). The
  full replay differs from 628: the Original's P0 loses 9 at 628 and its velocity changes inside that tick without any
  car-to-car impulse; native P0 loses 16 at 628. The source is suspected to be a course-boundary contact near (5.85, -1.28),
  which this run does not trace. Resolved in round 21 (`MCR-13-NATURAL-CONTACT-ORDER.md`): the boundary contact ran before the car-to-car pass; the per-tick order fix matches all 143 rows, with no new capture.
- **Oil and glue with upgraded tires:** not run (no tire purchase for P1 in `fun_purchase_contact_run.py`).
- **Mine removal on a moving car:** not compared (no `--rear-trace`).

### Validation (round 20)

- `cmake --build --preset dev -j3` rc 0; `ctest --preset dev --output-on-failure`: 100% of 125 (`native-race-projection-local-capture`
  skipped by design), exit 0, including `fun-upgrade-drive-local-asset` and `fun-drive-compare-unit`.
- `cmake --build --preset core -j3` rc 0; `ctest --preset core --output-on-failure`: 100% of 118 (`msd-local-asset` disabled,
  `native-race-projection-local-capture` skipped by design), exit 0.
- `python3 analysis/scripts/check_docs.py`: passes. `mcr_preservation_audit.py --check`: generated artifacts are current.
- Captures: the isolation smoke passed before the first run; each run used the pinned executable (SHA-256 `75df2508…`),
  the read-only ISO at `/mnt/asphalt`, and the profile hash `4cf7647c` before and after.
- Nothing is committed.

## Layered course override, course-10 pilots (MCR-13, 2026-12-11)

The shim's `FUN_COURSE_RESOURCE=N` setting makes the original load DAT resource `N` in place of the
selected Fun track. It hooks the three loader call sites (`0x4220d6`, `0x4223ba`, `0x422b43`) and writes
`N` into the course-ID word before the call; it is installed only when the setting is present. The media
are not modified. The menu still selects a Fun track, so `--world` must stay in 41-51 (`route_clicks`).

- Runner option: `fun_prepared_pose_run.py --course-resource N` (0-51). The config gets
  `FUN_COURSE_RESOURCE=N`. The manifest records `world` (the loaded resource), `track_stage_world` (the
  menu stage) and `course_resource_override`.
- Shim: `analysis/raw/qa-harness/bin/dinput.dll`, SHA-256
  `cae272d9246dd63e865351bc9b12f15ef8905525fa8a160c22a2ec952725670b`; the previous build is kept as
  `analysis/raw/qa-harness/dinput-pre-course-override.dll`.
- Observed: the loader log reads `previous=41 set=10` (course 10) and `previous=41 set=40` (world 40).

Course-10 pilots (passed, 2026-12-11). The values below are the manifest fields (`pose_tick` 499,
`fire_tick` 500, `fire_hold_until` 620, `end_tick` 700). The original invocation line was not retained,
so reproducing a run with these values is inferred:

```sh
# Quantumtorpedo on the layer-1 deck (pilot A)
python3 analysis/qa_harness/fun_prepared_pose_run.py --name mcr13-c10-quantum-deck-a \
  --world 41 --course-resource 10 --weapon 7 --pose-tick 499 \
  --pose-um 500000,1750000,500000,0,1000000,0 --fire-tick 500 --fire-hold-until 620 --end-tick 700
# Plasma into the north deck wall (pilot B)
python3 analysis/qa_harness/fun_prepared_pose_run.py --name mcr13-c10-plasma-deckwall-b \
  --world 41 --course-resource 10 --weapon 2 --pose-tick 499 \
  --pose-um 1000000,1450000,500000,1570796,0,1000000 --fire-tick 500 --fire-hold-until 620 --end-tick 700
# Plasma with the deck-wall sequence (pilot C)
python3 analysis/qa_harness/fun_prepared_pose_run.py --name mcr13-c10-plasma-deckwall-c \
  --world 41 --course-resource 10 --weapon 2 --pose-tick 499 \
  --pose-um 1000000,1450000,500000,1900000,-323290,946300 --fire-tick 500 --fire-hold-until 620 --end-tick 700
# Compare (writes compare_summary.json and native_replay.csv into the run directory)
python3 -I analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-c10-plasma-deckwall-c \
  --native-bin <BIN> --tolerance 2e-5
```

World 40 (blocked, 2026-12-11): `mcr13-c40-plasma-overpass-a` used `--world 41 --course-resource 40
--weapon 2 --pose-um -6430000,-10960000,0,1900000,-323290,946300`. The loader accepted 40, but the pose was
not applied. The Original crashed in `FUN_0044c6f0` ("Unhandled page fault", `wine.log`, and a Program Error
dialog in `screen.png`); the runner then reported Wine status 124 at its timeout. The wrapper returns 0 on a
timeout, so the manifest's `runner_exit` 0 is not a run success. Not retried. See
[MCR-13-LAYERED-TERRAIN.md](../analysis/evidence/MCR-13-LAYERED-TERRAIN.md) section 6. See [MCR-13-LAYERED-TERRAIN.md](../analysis/evidence/MCR-13-LAYERED-TERRAIN.md) section 6.

- Nothing is committed.

## Natural pickup drive-overs and flag onset (MCR-13, 2026-12-11)

- `analysis/qa_harness/fun_pickup_route_driver.py` (new) drives world 41 with a Laser garage purchase and
  targets equipment by nearest pickup: depleted Ammo Up, Armor Up, full Ammo Up, and retargeting after 900 ticks.
  Its run names are `mcr13-pickup-route-d` and `mcr13-pickup-route-f`. Both use the canonical profile when the
  fixture is absent and log `profile_source`.
- `fun_ctf_route_driver.py` now copies the profile fixture only when the file exists (the missing fixture no longer
  aborts the run) and accepts `--audio-trace`. Flag run: `mcr13-pickup-flag-audio-a` (flag key 421 at tick 2540).
- Results and the replacement regression are in [MCR-13-PICKUP-REPLACEMENT.md](../analysis/evidence/MCR-13-PICKUP-REPLACEMENT.md).
- The driver's `pickup` event tick is its poll tick (2544 for the flag); the state and audio ticks are authoritative.
- Runs are under the ignored `analysis/raw/qa-harness/`; nothing is committed.

## Active-armor absorb, Jumpjet press and control, Nitro raster identity (MCR-13, 2026-12-11)

- Isolation smoke first (`env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt`): passed, evidence `analysis/raw/runtime-traces/mcr03/followup/20261211T100052Z-1983647`. One run at a time, each with `profile_restored: true` and profile hash `4cf7647c`.
- Armor pair: `mcr13-v-armor-prot-a` (with `--shim FUN_PREPARE_ACTIVE_ARMOR=1`) and `mcr13-v-armor-ctrl-a` (without it). Both: `fun_purchase_contact_run.py --iso /mnt/asphalt --buy weapon:3 --model 0 --pose-um 5482646,-2439214,0,3141593,-1000000,0 --pose-tick 499 --p0-key 500:506:0x40 --p0-key 620:626:0x40 --shim FUN_PREPARE_FRONT_TICK=600 --shim FUN_PREPARE_FRONT_CAR=0 --shim FUN_PREPARE_FRONT_ID=3 --special-trace --end-tick 900 --keep-frames --shim FUN_CAPTURE=520 --shim FUN_CAPTURE=530 --shim FUN_CAPTURE=531 --shim FUN_CAPTURE=532 --shim FUN_CAPTURE=536 --shim FUN_CAPTURE=545 --timeout 540`.
- Jumpjet pair: `mcr13-v-jump-press-a` (`--p0-key 500:506:0x100`) and `mcr13-v-jump-ctrl-a` (no key). Both: `--buy special:3 --model 7 --end-tick 700 --keep-frames --shim FUN_EXTRA_TRACE=1 --shim FUN_EXTRA_DIK=0x39 --shim SCENE_DUMP=1 --shim FUN_SCENE_ORDER_TRACE=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=520 --shim FUN_CAPTURE=540 --shim FUN_CAPTURE=560 --timeout 540`.
- Analysis: `python3 analysis/qa_harness/mcr13_visual_frame_compare.py bands|crop|raster-match|blit-origins|scene-types|pose` (usage in the script docstring). Nitro raster identity uses `fun_nitro_pixels.bin` of `mcr13-nitro-m7-press-c` and the frames of `mcr13-nitro-m7-press-a`.
- Limits: the control of the Jumpjet pair launched with a 1-minute load of 3.04 (the notes' gate is below 3); both runs captured. No native frame compare was run. Results: [MCR-13-SPECIAL-VISUAL.md](../analysis/evidence/MCR-13-SPECIAL-VISUAL.md).

## Mine, EMP-mine, cluster and kill impact blits and cosmetic trace (MCR-13 round 21, 2026-12-11)

Runs are headless Wine runs under `analysis/raw/qa-harness/` (ignored). Each run uses the QA shim with `SCENE_DUMP=1`, `FUN_IMPACT_SPRITE_PIXELS=1` (pre- and post-blit RGB565 of every scene slot 11 to 25 object, plus `FUN_SPRITE_VISIBILITY=1`), and `FUN_COSMETIC_RNG_FULL=1` (every cosmetic LCG draw, 20-byte rows: tick, site, before, after, value).

- Standard mine contact: `fun_purchase_contact_run.py --name mcr13-x2-mine-contact-pix-a --buy defense:1 --model 4 --pose-um 4852646,-1200000,0,1570796,0,1000000 --pose-tick 499 --p0-key 500:506:0x85 --p0-key 507:545:0x05 --p1-key 500:600:0x01 --end-tick 640 --rear-trace --keep-frames` plus the shim keys and `FUN_CAPTURE=600,602,606,620`.
- EMP mine contact: the same with `--name mcr13-x2-emp-mine-pix-a --buy defense:4` and the same capture ticks.
- Cluster expiry and fragment hit: `fun_purchase_contact_run.py --name mcr13-x2-cluster-frag-pix-a --buy defense:5 --model 6 --pose-um 4852646,-2239214,0,1570796,0,1000000 --pose-tick 499 --p0-key 500:506:0x85 --p0-key 507:545:0x05 --end-tick 720 --rear-trace` with captures 613, 650, 698, 705.
- MG hit (slot 11): `fun_standoff_run.py --name mcr13-x2-mg-hit-pix-a --weapon 0 --pose-tick 499 --pose-um 4852646,-4439213,0,1570796,0,1000000 --fire-tick 500 --fire-hold-until 506 --end-tick 600` with captures 502, 505, 528, 529, 531, 535.
- Quantumtorpedo kill (slots 20, 22, 24): `fun_standoff_run.py --name mcr13-x2-quantum-kill-pix-a --weapon 7` (same pose) with `--end-tick 660` and captures 584, 585, 600, 616.
- Slot 14 (pose ambient): `fun_standoff_run.py --name mcr13-x2-slot14-pix-a --weapon 0 --pose-um 4852646,-8439213,0,1570796,0,1000000 --fire-tick 500 --fire-hold-until 506 --end-tick 540` with captures 502, 505, 510, 520.

RGB565 comparison: `./build/dev/mcr_fun_rear_sprite_verify --out analysis/raw/pr-evidence/mcr13-visual/RUN-raster RUN/qa-io/fun_impact_sprite_pixels.bin analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin RUN/qa-io/fun_impact_sprite_visibility.bin`. The impact bank table (slots 11 to 24) was added to the rear table; the rear path is unchanged. Sheets: `python3 -I analysis/qa_harness/fun_rear_sprite_sheet.py RASTER-DIR OUT.png --title TEXT`.

Cosmetic trace: `fun_cosmetic_full_calls.bin` holds every draw of the run. `analysis/qa_harness/fun_cosmetic_rng_trace.py` reads only four sites, so the full file (18 sites) is decoded directly (see the round-21 evidence note).

Native checks. `fun_pair_replay.cpp` gained `FUN_PAIR_PRINT_COSMETIC=1` (stderr `COSMETIC,tick,before,after` on each draw), read with `FUN_PAIR_PROJECTILE_RNG=<seed>`. Replays use the `native_command` saved in each `*-pair.txt`. The binary is built as `c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a`. The previous binary is kept as `fun_pair_replay-pre-cos`.

Results and limits: [MCR-13-PROJECTILE-IMPACT-SLOTS.md](../analysis/evidence/MCR-13-PROJECTILE-IMPACT-SLOTS.md#mine-emp-mine-cluster-and-kill-records-mcr-13-round-21-2026-12-11). The 86 blits match with 0 mismatches. The cosmetic draw differences (D-42) and the slot-14 and slot-24 producers (D-43) are open. The native mine, EMP and cluster replays draw nothing, as the Original does. The `--shim KEY=VALUE` pass-through of `fun_standoff_run.py` is described by its argparse help.

## Packaged launcher checks

[launcher_e2e.py](../analysis/qa_harness/launcher_e2e.py) uses the shipped
setup program as a player would, in a desktop container without network,
compiler or checkout. Real pointer and key events press the controls that the
launcher lists in `MCR_UI_TRACE`. The container gets disposable copies of the
two original files and the check deletes them after the import.

The controller fixture restores its virtual devices when SDL's gamepad
subsystem restarts after a race. The controller suite checks that restoration
and separately checks device replacement. The virtual device is a test fixture;
this does not establish behavior for physical controllers.

```sh
for base in ubuntu:24.04 debian:13; do
  docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=$base \
    -t mcr-desktop:${base#*:} packaging/docker
done
packaging/make-test-releases.sh build/launcher-e2e/releases
python3 analysis/qa_harness/launcher_e2e.py build/launcher-e2e/releases \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:24.04 --display x11 --out build/launcher-e2e/x11
```

`--suite hard` covers what a patient player does not: the MCR-18 folder as the
source with existing saves, setup and updates killed at many moments, every
picture option with clicks in all corners, damaged settings, an unplugged
monitor, and the setup program over an existing installation without the disc.
`--suite storm` kills one combined update 40 times at random moments. `--suite
production` installs and plays the real player downloads, which must lie in a
folder named `a`. `--suite controller` (Linux) goes from the start page to the
game with a virtual SDL gamepad only. `--suite image --iso IMAGE` (X11) gives
the container a copy of the disc image and no disc: setup refuses broken
images, takes the good one through the system's file dialog (Zenity, or Wine's
own), installs and repairs from it, and the game then plays without it.
`--suite standalone-update` takes the folder from
`packaging/make-upgrade-releases.sh` (A from the v0.3.0 tag, B from this
source, both with test keys): the 0.3.0 setup installs A, the 0.3.0
launcher refuses an altered B package and returns from a B launcher that
cannot start, then updates to B by itself. The new launcher must restore the
feature list, keep the Classic save byte for byte, default to separate
Enhanced progress, open the Classic save only after *Share Classic*, reopen
the untouched Enhanced save after *Separate*, open the signed release page of a later
offer with *What's new* (traced, so no browser starts), and go back to 0.3.0
offline.
See [RELEASING.md](RELEASING.md#updates-from-the-previous-release) for the
check with the published download.
`--keep` leaves the resulting installation in the output folder.

For the Windows packages, build the desktop image with `--build-arg WINE=1`
from `debian:13`, run `make-test-releases.sh RELEASES windows` and pass
`--windows`. The prefix is created in the container, audio drivers are off and
no Wine run uses the host display.

`mcr-frontend-scenario.py --lan --screens 1366x768,1600x1200` gives each LAN
peer its own borderless screen.

`--display wayland` uses a headless Sway session instead of Xvfb with Openbox,
and `wayland-hidpi` gives it two pixels per point.
`make-test-releases.sh` builds two real versions of both parts with disposable
keys. These programs say TEST BUILD and accept only `http://127.0.0.1:8765/`;
never hand them out. Files named `PRIVATE-*` may show original pictures.
