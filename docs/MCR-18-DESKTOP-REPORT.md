---
title: "MCR-18 desktop packages and cross-platform LAN"
summary: "Windows and Linux packages, player instructions, Windows–Linux LAN cross-play, the Android headless build, the verification matrix and the remaining gaps."
category: tracking
status: in-progress
tags:
  - mcr-18
  - packaging
  - multiplayer
  - determinism
  - report
---

# Desktop packages and cross-platform LAN

MCR-18 ships one simulation on three targets: Windows x86-64, Linux
x86-64 and a headless Android arm64-v8a build. A Linux machine and a
Windows machine can play the same LAN race. Either one can host. Both
run the same lockstep session as MCR-16 and must agree on every tick.

The [determinism note](../analysis/evidence/MCR-18-DETERMINISM.md) records
why the C libraries had to leave the simulation and what replaced them.
Deviation [D-54](DEVIATIONS.md) records the one accepted difference from
the original.

## Packages

> MCR-19 replaced these portable archives with a setup program and update
> packages ([launcher guide](LAUNCHER.md)). The table describes the artifacts
> tested for MCR-18.

| Package | Built in | Runtime floor | Contents |
| --- | --- | --- | --- |
| `mini-car-racing-<version>-windows-x86_64.zip` | `mcr-mingw:24.04` (MinGW-w64 GCC 13-posix, SDL 3.4.22) | Windows 10 x64 with an OpenGL 3.3 driver | `mini-car-racing.exe`, `SDL3.dll`, `data/`, `README.txt`, `NOTICES.txt`, `BUILD-INFO.txt` |
| `mini-car-racing-<version>-linux-x86_64.tar.gz` | `mcr-linux:24.04` (Ubuntu 24.04, GCC 13.3, glibc 2.39, SDL 3.4.22) | glibc 2.39 (Ubuntu 24.04 LTS) with X11 or Wayland and OpenGL 3.3 | `mini-car-racing`, `lib/libSDL3.so.0`, `data/`, `README.txt`, `NOTICES.txt`, `BUILD-INFO.txt` |

Tested artifacts, built from commit
`53975ed9659004a6511613c62cf29c4acd9bcd2d` (local `dist/`, not published).
Linux code is unchanged since the certified 733f68c: `cmake --build
--preset core` has no work to do at 53975ed.

| File | SHA-256 |
| --- | --- |
| `mini-car-racing-0.1.0-research-53975ed96590-windows-x86_64.zip` | `aa6c532b36dbc905f2eb379bc7a093ea23a28b102c5bd2951c625a9b74e1dee9` |
| ↳ `mini-car-racing.exe` | `fa129ee2c508465dadbd221f7c2d9977103839cd09f97a1a6d6c988a94c77d65` |
| ↳ `SDL3.dll` | `40f56011c81eb3512cd75576dc7ced2db20f4a49290a0e1b8e36129cff3cceda` |
| `mini-car-racing-0.1.0-research-53975ed96590-linux-x86_64.tar.gz` | `c2be10ba98f0d7e3753b471144c5d72c06f57adcefbc3e39a30c9b02b6191df9` |
| ↳ `mini-car-racing` | `16f0746d2fd3e74091ca9c71760dcf75672fa9445cecdf8dca7fd95df2cb4cee` |
| ↳ `lib/libSDL3.so.0` | `995895ceaf27d682a412a63dd09bef432fed641d3676fad9cd24a985f9230d97` |
| `mini-car-racing-0.1.0-research-53975ed96590-windows-x86_64-tests.zip` (113 asset-free test programs) | `ecba2aa261059554351c71c26e9f8f2f0c71dfb7d821822d21470eff04ab45d1` |

Neither package contains game data. The player copies `datfile.dat` and
`AsphaltDuell.exe` from the Asphalt Duell CD into `data/`, or passes
`--data FOLDER`. The game reads the menu fonts from `AsphaltDuell.exe`
and caches them in the user's profile folder. Without data it shows a
message that lists every folder it searched and how to fix it.

The Windows executable links libstdc++, libgcc and winpthreads
statically. It imports only `SDL3.dll` and Windows system DLLs
(`KERNEL32`, `msvcrt`, `SHELL32`, `WS2_32`, `IPHLPAPI`). `SDL3.dll`
imports only system DLLs. The packaging script fails on any other import.
The Linux binary links libstdc++ and libgcc statically. It needs
`libc.so.6`, `libm.so.6` and the bundled `libSDL3.so.0`, found through
`RUNPATH=$ORIGIN/lib`. The script fails on a symbol version above
GLIBC_2.39 or on any other library. SDL loads X11 or Wayland, OpenGL and
the audio server at run time.

Profiles are per user: `%APPDATA%\mini-car-racing\AsphaltDuell.ini` on
Windows and `$XDG_DATA_HOME/mini-car-racing/AsphaltDuell.ini` (default
`~/.local/share`) on Linux. `--profile FILE` and `--no-profile` still
work, as do `--dat`, `--font8`, `--data`, `--version` and `--help`.
Development builds keep their old discovery. Run from a checkout, they
find `extracted/asphalt-duell` and the checkout profile.

### Build the packages

```sh
docker build -t mcr-mingw:24.04 -f packaging/docker/windows-mingw.Dockerfile packaging/docker
docker build -t mcr-linux:24.04 -f packaging/docker/linux-ubuntu2404.Dockerfile packaging/docker
packaging/package-windows.sh dist
packaging/package-linux.sh dist
```

Builds run as the calling user with the network off. Both scripts name
the package after the commit (with `-dirty` for an unclean tree). They
write `BUILD-INFO.txt` with the compiler, SDL revision, dynamic
dependencies and the SHA-256 of every file. The archives are
reproducible: sorted entries, fixed times and owners. The Windows
executable is linked with `--no-insert-timestamp`, and `strip` sets
the PE time stamp to the commit time (`SOURCE_DATE_EPOCH`). Two
consecutive builds of each package gave byte-identical archives.

## Play over the LAN

Every machine needs the same build. `mini-car-racing --version` prints
the LAN rules version, the protocol version and the arithmetic
fingerprint. Two builds can play together only if all three match. The
host lists the session. Other builds see it with the reason they cannot
join.

The game uses UDP port 45816 for discovery and one TCP port that the
host picks. On Windows, allow `mini-car-racing.exe` on **Private**
networks when the firewall asks, or add an inbound program rule.
Windows treats a new network as Public, so the network must be set to
Private. On Linux with ufw, allow UDP 45816 and the host's TCP port
range from the LAN subnet (example in the Linux `README.txt`). If the
host does not appear, disable VPN adapters that capture broadcasts.

## Admission

Hello carries the rules version, feature set, content digest and, since
protocol 2, a 64-bit arithmetic fingerprint. The fingerprint hashes
results of the simulation's elementary functions and of mixed
float/double/long double arithmetic. A build with a different compiler
mode, libm or rounding produces a different value. Discovery listings
keep the version 1 layout, so a protocol 1 (MCR-16) game still sees a
protocol 2 session and reports it as incompatible. The reverse is true
as well.

## Verification

Each result names its platform. **Wine** means Wine 11.23 on the Arch
host (Intel Core i5-1135G7), isolated prefix, private Xvfb, no sound
server. **Native Windows** has not been run (see the gaps).

### Desktop packages

| Check | Windows package | Linux package |
| --- | --- | --- |
| Launch outside the checkout, path with spaces and non-ASCII characters (final artifacts at 53975ed, unpacked under `/var/tmp/mcr18-pkgtest`) | Wine: `…/Jogos de Corrida ü/mini car racing é/` | Ubuntu 24.04.5 container (read-only package mount) and Arch host: `…/Jogo de Corrida é/` |
| Dynamic dependencies | `objdump -p`: system DLLs and `SDL3.dll` only | `ldd` on Ubuntu 24.04: bundled `libSDL3.so.0` through RUNPATH, glibc; highest symbol GLIBC_2.38 |
| Intro, menus, Versus race to Results, second race, return to menu (`mcr-versus-frontend-smoke.py --finish`) | PASS under Wine | PASS on Ubuntu 24.04.5 (no compiler, no SDL installed) and on Arch (glibc 2.44) |
| Race frames at ticks 100, 380, 410, 480, 1800, 2950 and 3000 | byte-identical to the Linux package on Ubuntu and Arch (same input script) | byte-identical to the Windows package |
| Keyboard in the menus | Wine: Escape and Return reach the game | Ubuntu and Arch |
| Audio (private SDL `disk` driver, race start) | Wine: 40,960 of 79,872 samples non-zero, peak 1.0. The mixer event log (`audio.csv`) is identical to Linux apart from line endings | Arch: 26,624 of 63,488 non-zero, peak 1.0. Capture length depends on real time, so the PCM is not compared sample by sample |
| Settings saved and reloaded after restart | Wine: Options → Excellent persisted in `%APPDATA%\mini-car-racing\AsphaltDuell.ini` | Arch: Options → Excellent persisted in `$XDG_DATA_HOME/mini-car-racing/AsphaltDuell.ini` |
| Missing data | Wine, executable alone in `…/sem dados ü/`: dialog names the files to copy and lists every folder searched, non-ASCII names intact | Linux, executable alone (no display): the same text on standard error, exit status 1 |
| `--version` | `LAN rules 6, protocol 2, arithmetic 259051f19e1a9626` | same on Ubuntu and Arch |

The race smoke drives menus with real keys and clicks. The race itself
replays a recorded input script (`MCR_QA_INPUT_SCRIPT`), not live keys.
Live keys drive the LAN races below. Audio was never sent to a sound
device. Wine has no audio driver in the test prefix. Every run also
points PulseAudio and PipeWire at a nonexistent socket. A monitor sampled
the host's playback streams every 0.3 s during the Wine and Linux audio
runs and saw no new client.

The game itself reads its command line and environment as wide
strings, so it worked from non-ASCII folders from the start. The test
tools take narrow `argv`. MinGW's libstdc++ decodes narrow strings as
UTF-8, but Windows passes them in the ANSI code page (1252 under Wine).
So `mcr_vehicle_replay.exe` threw `filesystem_error` on a fixture under
`…\testes ü\…`. Every Windows executable now embeds a manifest that sets
the process code page to UTF-8 (`packaging/windows/utf8.manifest`,
Windows 10 1903 and later; Wine honours it). The `narrow-paths` test
checks the code page and a non-ASCII round trip through
`std::filesystem` and `fopen`. The packaging script refuses an
executable without the manifest.

### Cross-platform LAN

Endpoint processes (`lan_processes`, real sockets, no display):

| Pairing | Cases | Result |
| --- | --- | --- |
| Linux host, Windows guests (Wine) | pair, 4+4 slow, 2+1+2 slow, leave, corrupt, kill, hang | PASS, 7 of 7 |
| Windows host, Linux guests | same | PASS, 7 of 7 |
| Windows only | same | PASS, 7 of 7 |

Live frontends: packaged games, real keys and clicks, one private
display per peer, loopback sockets (`mcr-frontend-scenario.py --lan`).
Every Windows peer ran under Wine. Each race compares every committed
tick record, the pause ticks, the awards and the ledger between peers,
then the timing limits (p95 frame ≤130 ms, p99 wait ≤100 ms, max wait
≤750 ms, ≥110 Hz).

Final artifacts (53975ed), Versus with finish, awards and a rematch
with pause and resume, on a quiet machine:

| Host | Guest | Race 1 | Rematch |
| --- | --- | --- | --- |
| Linux | Windows | PASS, 3,902 ticks, 120 Hz, p95 48/48 ms, max wait 22 ms | PASS, 1,400 ticks |
| Windows | Linux | PASS, 3,902 ticks, 120 Hz, p95 47/42 ms, max wait 8 ms | PASS, 1,408 ticks |
| Windows | Windows | PASS, 3,902 ticks, 120 Hz, p95 49/49 ms, max wait 24 ms | PASS, 1,428 ticks |

Earlier builds of this branch (47a77b2, 733f68c), same simulation:

| Case | Host | Guests | Result |
| --- | --- | --- | --- |
| Versus, finish, awards, rematch with pause and resume | Windows | Linux | PASS. Race 1: 3,902 ticks, 117 Hz, p95 53/58 ms |
| Versus, same | Windows | Windows | PASS. Race 1: 3,903 ticks, 120 Hz, p95 64/64 ms |
| Versus, same | Linux | Windows | PASS on a quiet machine with the final packages: 3,902 ticks, 120 Hz, p95 54/49 ms, max wait 54 ms. Two earlier runs under heavy load (certification in the background) agreed exactly on every record but missed timing: max wait 824 ms > 750, and p95 137 ms > 130 |
| Fun mode, two rounds with pause | Windows | Linux | PASS. 8,159 ticks at 120 Hz |
| Championship, two races with pause | Linux | Windows | PASS. 11,566 ticks at 120 Hz |
| Disconnect in race: guest process killed | Linux | Windows | PASS: the host detects the loss, no results applied on the departed peer, saves intact; the restarted guest joins a fresh session |
| Disconnect in race: host leaves | Windows | Linux | PASS: the guest detects the loss, no awards on either side, saves intact; the guest hosts a fresh session and the Windows peer joins it |
| Admission, 4+2+2 seats | Windows | Linux, Linux | PASS |
| Admission, 4+4+1 seats (ninth seat refused) | Linux | Windows, Windows | PASS |
| Rejection: MCR-16 build (protocol 1) browses a protocol 2 session | Windows | Linux MCR-16 | PASS: listed as incompatible, Join refused before the lobby |

Two Wine peers on one machine need separate Wine prefixes, because
one wineserver binds one X display. With a shared prefix the second
peer died with `BadWindow`. The harness now gives each Wine peer its
own copy ([QA harness](QA-HARNESS.md#windows-peers-under-wine-mcr-18)).
This is a property of the test setup. Two Windows machines each have
their own.

### Shared simulation

| Check | Result |
| --- | --- |
| Deterministic math self-test digest `ba6e300894d16d37` | Arch GCC 16, Ubuntu GCC 13, MinGW GCC 13 (Wine), Clang 23, NDK Clang (ARM64, qemu) |
| Certification suite on `build/core` at f4e28ec, the candidate commit (Linux, against original captures). Later commits change tests, test tooling and CI only | `certified=true`, unfiltered: 148 of 148 passed, 0 invalid, 0 diverged, 0 skipped (also at 733f68c and 47a77b2). 25 cases use the strict original-repeat policy (exact discrete fields, motion 10⁻⁶) and 15 the strict policy; 54 carry an original repeat capture |
| Cross-build equality on the same suite: every tool call runs the Linux core build and the Windows core build (Wine) with the same arguments and input | 164 of 164 calls byte-identical (223,746,641 bytes of output and 33 written files); suite again `certified=true`, 148 of 148 |
| Windows test bundle (asset-free CTest programs) under Wine, unzipped to `/var/tmp/…/testes ü/` | 113 of 113 pass at 53975ed, fingerprint `259051f19e1a9626`. Before the fix below, two replay tests failed from this path |

### Android (arm64-v8a, headless)

NDK r27c (`android-headless` preset), API 26, static executables. They
run under user-mode `qemu-aarch64` in a container, not on a device.

| Result | Tests |
| --- | --- |
| Compiled | All 146 executables (simulation, LAN, fixtures, tools) |
| Executed and passed | 117 of 118: 115 in the full run, then `simulation-math-imports` after allowing `sqrtl` (binary128) and `texture-bank` alone (2,991 s under qemu, 77 s on x86) |
| Skipped by design | `asphalt-duell-course-tile-map-renderer`: the course tile table reproduces x87 extended arithmetic and refuses hosts without it (`unsupported_x87_host`). The test called `std::get` on that error and aborted; it now reports a skip |
| Not built | the SDL frontend, viewer and renderer (`MCR_BUILD_VIEWER=OFF`) |

The portable self-test digest is `ba6e300894d16d37`, as on the desktop
builds. The arithmetic fingerprint is `4ac94648f43e2186`. ARM64 long
double is binary128, not x87 extended, so original-physics long double
steps round differently there. The fingerprint keeps an ARM64 build out
of x86 sessions. Next steps: run the same executables on an arm64-v8a
device through `adb`, decide whether ARM64 should emulate x87 extended
precision for cross-play (the course tile renderer needs the same
before an Android frontend can draw courses), and add an APK shell.

```sh
docker build -t mcr-android-run:24.04 -f packaging/docker/android-run.Dockerfile packaging/docker
ANDROID_NDK_HOME=/opt/android-sdk/ndk/27.2.12479018 cmake --preset android-headless
cmake --build --preset android-headless
ANDROID_NDK_HOME=/opt/android-sdk/ndk/27.2.12479018 ctest --preset android-headless -j3
```

### Continuous integration

[CI](CI.md) runs on GitHub-hosted runners. It builds and tests the `dev`
and `core` presets on Ubuntu 26.04 and Fedora 43. It also builds `dev`
natively on Windows (MSYS2 MinGW-w64) and runs its CTest suite. It
builds both packages with the recipes above and runs the Windows test
bundle on native Windows, under Windows PowerShell 5.1 and PowerShell 7.
Finally it compares the arithmetic fingerprint of all eight x86-64
results per CPU vendor. The first runs found four problems and one
property of the hardware:

| Observation | Where | Outcome |
| --- | --- | --- |
| `simulation-math-imports` failed: the CMake script used `IN_LIST` without a policy version | Fedora 43, CMake 3.31 | Fixed; CMake 4 had hidden it |
| The test bundle was empty: without Wine on the host, CTest drops each command | `packages` job | Fixed; the bundler now refuses to write an empty bundle |
| Four Python host-tooling tests and `lan-processes` assumed a POSIX host | MSYS2 Windows | `lan-processes` now runs native Winsock peers on Windows; the four tools run on Linux only |
| `lan-processes` intermittently ended with "Connection lost." instead of the host's quit or desync reason: the endpoint closed a stream with unread input right after its Bye, and the reset can discard the Bye | native Windows, after the merge | Fixed: streams half-close and drain before closing. A probe on three Windows runners failed 13 of 75 runs with the old peer and 0 of 75 with the fix (CI run 50161767982); Linux passed 36 of 36 either way |
| Intel and AMD x87 `FCOS` differ in the last extended bit | Ubuntu, Fedora and Windows runners | Measured: fingerprint `259051f19e1a9626` on Intel, `df432dc5e314f283` on AMD EPYC 7763, 9V74 and 9V45; see the [determinism note](../analysis/evidence/MCR-18-DETERMINISM.md#observed-amd-and-intel-x87-results-differ-2026-12-17) |

On native Windows Server 2025 the release toolchain's test bundle passed
112 of 113 on AMD under both PowerShell versions; the failure was the
Intel-only slide value, now required only on Intel. The MSYS2 build
passed all 300 registered tests on an Intel Xeon Platinum 8573C with the
Intel fingerprint.

## Remaining gaps

- **Native Windows play** is unverified. The asset-free tests run on
  native Windows in CI; the player, a race and LAN play have run only
  under Wine. Steps for a Windows 10/11 x64 machine: unzip the player
  package, copy the data, run `mini-car-racing.exe --version` from
  `cmd` (expect the fingerprint of your CPU vendor above), play a
  Versus race, change Options, restart. Then host and join a LAN race
  with a Linux machine of the same CPU vendor in both directions.
- **Intel with AMD**: at the time of this report the two vendors'
  fingerprints differed and such machines could not play each other.
  Protocol 4 [changed this](../analysis/evidence/LAN-PORTABILITY.md).
- **Android devices**: only qemu.
