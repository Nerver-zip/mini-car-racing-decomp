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

| Package | Built in | Runtime floor | Contents |
| --- | --- | --- | --- |
| `mini-car-racing-<version>-windows-x86_64.zip` | `mcr-mingw:24.04` (MinGW-w64 GCC 13-posix, SDL 3.4.22) | Windows 10 x64 with an OpenGL 3.3 driver | `mini-car-racing.exe`, `SDL3.dll`, `data/`, `README.txt`, `NOTICES.txt`, `BUILD-INFO.txt` |
| `mini-car-racing-<version>-linux-x86_64.tar.gz` | `mcr-linux:24.04` (Ubuntu 24.04, GCC 13.3, glibc 2.39, SDL 3.4.22) | glibc 2.39 (Ubuntu 24.04 LTS) with X11 or Wayland and OpenGL 3.3 | `mini-car-racing`, `lib/libSDL3.so.0`, `data/`, `README.txt`, `NOTICES.txt`, `BUILD-INFO.txt` |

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
reproducible: sorted entries, fixed times and owners.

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
| Launch outside the checkout, path with spaces and non-ASCII characters | Wine: `…/Jogos de Corrida ü/mini car racing é/` | Ubuntu 24.04.5 container (read-only package mount) and Arch host: `…/Jogos ü/Jogo de Corrida é/` |
| Dynamic dependencies | `objdump -p`: system DLLs and `SDL3.dll` only | `ldd` on Ubuntu 24.04: bundled `libSDL3.so.0` through RUNPATH, glibc; highest symbol GLIBC_2.38 |
| Intro, menus, Versus race to Results, second race, return to menu (`mcr-versus-frontend-smoke.py --finish`) | PASS under Wine | PASS on Ubuntu 24.04.5 (no compiler, no SDL installed) and on Arch (glibc 2.44) |
| Race frames at ticks 100, 380, 410, 480, 1800, 2950 and 3000 | byte-identical to the Linux package on Ubuntu (same input script) | byte-identical to the Windows package |
| Keyboard in the menus | Wine: Escape and Return reach the game | Ubuntu and Arch |
| Audio | Wine, private `disk` driver: 55,296 non-zero samples at race start; event sequence identical to Linux | Arch, private `disk` driver |
| Settings saved and reloaded after restart | Wine: Options → Excellent persisted in `%APPDATA%\mini-car-racing\AsphaltDuell.ini` | Arch: Options → Excellent persisted in `$XDG_DATA_HOME/mini-car-racing/AsphaltDuell.ini` |
| Missing data | Wine: dialog lists every folder searched and the fix | — |
| `--version` | `LAN rules 6, protocol 2, arithmetic 259051f19e1a9626` | same on Ubuntu and Arch |

The race smoke drives menus with real keys and clicks. The race itself
replays a recorded input script (`MCR_QA_INPUT_SCRIPT`), not live keys.
Live keys drive the LAN races below. Audio was never sent to a sound
device. Wine has no audio driver in the test prefix. Every run also
points PulseAudio and PipeWire at a nonexistent socket. A monitor sampled
the host's playback streams every 0.3 s during the Wine and Linux audio
runs and saw no new client.

### Cross-platform LAN

| Check | Result |
| --- | --- |
| Endpoint process matrix (pair, 4+4 slow, 2+1+2 slow, leave, corrupt, kill, hang), Linux host with Windows guests | PASS, all 7 cases (Wine guests) |
| Same matrix, Windows host with Linux guests | PASS, all 7 cases |
| Same matrix, Windows only | PASS, all 7 cases |
| Live Versus, Linux host and Windows guest, real keys, private loopback | Every tick record, pause tick, award and ledger agreed. The Wine guest missed the timing limit (p95 input 137 ms > 130 ms, 103 Hz < 110 Hz) on a loaded machine |

### Shared simulation

| Check | Result |
| --- | --- |
| Deterministic math self-test digest `ba6e300894d16d37` | Arch GCC 16, Ubuntu GCC 13, MinGW GCC 13 (Wine), Clang 23, NDK Clang (ARM64, qemu) |
| Cross-build equality: certification suite through `cross_build` shims (Linux core reference, Windows core candidate under Wine) | 155 tool calls compared so far, all byte-identical (run in progress) |

### Android (arm64-v8a, headless)

NDK r27c (`android-headless` preset), API 26, static executables. They
run under user-mode `qemu-aarch64` in a container, not on a device.

| Result | Tests |
| --- | --- |
| Compiled | All 146 executables (simulation, LAN, fixtures, tools) |
| Executed and passed | 115 of 118 CTest tests in the full run, then `simulation-math-imports` after allowing `sqrtl` (binary128) |
| Skipped by design | `asphalt-duell-course-tile-map-renderer`: the course tile table reproduces x87 extended arithmetic and refuses hosts without it (`unsupported_x87_host`). The test called `std::get` on that error and aborted; it now reports a skip |
| Did not finish | `texture-bank` (77 s on x86 dev): no result within 900 s under qemu |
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

## Remaining gaps

- **Native Windows** is unverified. Every Windows result above comes
  from Wine. Steps for a Windows 10/11 x64 machine: unzip the player
  package, copy the data, run `mini-car-racing.exe --version` from
  `cmd` (expect the fingerprint above), play a Versus race, change
  Options, restart. Unzip the test bundle and run
  `powershell -ExecutionPolicy Bypass -File run-tests.ps1`. It writes
  `results.txt` with the OS, CPU, counts and fingerprint. Then host and
  join a LAN race with a Linux machine in both directions.
- **AMD processors**: x87 transcendental results are not measured. A
  mismatch would show as a different fingerprint and refuse admission.
- **Android devices**: only qemu.
