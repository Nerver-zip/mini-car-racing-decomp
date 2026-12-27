<div align="center">

<img src="packaging/icon/mini-car-racing.png" alt="" width="96">

# Mini Car Racing

**Asphalt Duell, rebuilt to run natively on Windows and Linux.**

[![CI](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Nerver-zip/mini-car-racing-decomp?label=download)](https://github.com/Nerver-zip/mini-car-racing-decomp/releases/latest)
![Windows and Linux, x86-64](https://img.shields.io/badge/platform-Windows%20%7C%20Linux-informational)
![C++20](https://img.shields.io/badge/C%2B%2B-20-informational)

[**Download**](https://github.com/Nerver-zip/mini-car-racing-decomp/releases/latest) ·
[Install](#install) ·
[How to play](#how-to-play) ·
[Build from source](docs/DEVELOPMENT.md) ·
[Documentation](docs/INDEX.md)

</div>

https://github.com/user-attachments/assets/3e832dd2-6cf6-442b-bff6-657055941153

Asphalt Duell is a top-down combat racer from 2001: eight small cars, ramps,
oil slicks, missiles and a garage to spend your winnings in. This project
reconstructs the game in C++20 from the original Windows program, one function
at a time, and checks the result against recordings of the original.

The download contains no game data. **You need your own Asphalt Duell disc**,
an ISO image of it, or a folder with its files.

| | | |
| :---: | :---: | :---: |
| ![Cars sliding through a desert bend](https://github.com/user-attachments/assets/83329865-a57a-493f-9561-b50e0aa3edce) | ![Eight cars on a snowy bridge](https://github.com/user-attachments/assets/df1c9e5f-780c-4b1c-894c-a5d5ca616a5e) | ![The field leaving a junction beside a tunnel](https://github.com/user-attachments/assets/0d9ffde8-893c-4e48-ad66-2f2ac3da5453) |
| ![Cars jumping beside a lava lake](https://github.com/user-attachments/assets/df13ac25-351a-4556-b154-6ef2d037fe60) | ![Two players in split screen](https://github.com/user-attachments/assets/b89deaf3-7db7-4b0d-b9b4-20618f8d870d) | ![Upgrading a car in the garage](https://github.com/user-attachments/assets/5dc24b49-359b-4a36-8aca-a152c6a55d1b) |

## What you get

- **Championship**, alone or with up to four people on one computer, from the
  first league to the final races on the Moon.
- **Versus** against up to seven computer drivers at three difficulties, on 35
  tracks, with the original cars, upgrades and weapons.
- **Fun modes**: Deathmatch, Capture the Flag and Keep the Flag on 11 arenas,
  against other people on a LAN or alone for practice.
- **Time Trial** with saved course records.
- **[Off the Road](#off-the-road)**: 21 new tracks for the Time Trial, made for this
  project (starting with 0.4.0).
- **LAN play** for Versus, the Fun modes and Championship. Windows and Linux
  computers can race each other.
- **Optional Enhanced mode** (starting with 0.4.0): high-resolution rendering,
  widescreen, locally generated [enhanced textures](#enhanced), texture
  filtering and gamepad support, without changing the simulation. Classic
  keeps the original 640x480 picture and saves.
- **A launcher** that installs from your disc or ISO image, updates, repairs,
  and goes back to the previous version when a new one does not start.

## Install

1. Get the setup program from the
   [latest release](https://github.com/Nerver-zip/mini-car-racing-decomp/releases/latest):

   | System | File |
   | --- | --- |
   | Windows 10 (1903 or newer) or 11, 64-bit | `MiniCarRacing-Setup-VERSION-windows-x86_64.exe` |
   | Linux x86-64 with glibc 2.39 or newer, such as Ubuntu 24.04, Debian 13 or Fedora 40 | `MiniCarRacing-Setup-VERSION-linux-x86_64.tar.gz` |

2. Run it and show it your disc, your `.iso` file or a folder that holds
   `datfile.dat` and `AsphaltDuell.exe`. Both files are checked and copied.
   Nothing on the disc is changed or run.
3. Choose a folder and press **Play**. The disc is not needed again.

You need a graphics driver with OpenGL 3.3 and about 600 MB of disk space.
No administrator rights are needed.

Windows may warn about an unknown publisher, because the program has no
code-signing certificate. Compare the file with `SHA256SUMS` from the same
release first. With the [GitHub CLI](https://cli.github.com) you can also check
that it was built here from the public source:

```sh
gh attestation verify FILE --repo Nerver-zip/mini-car-racing-decomp
```

The [launcher guide](docs/LAUNCHER.md) covers picture settings, updates, moving
saves, troubleshooting and uninstalling.

## How to play

Create a driver under **Drivers** first. The default keys of a new driver are
below. Change them under **Drivers > Controls**, for example when several people
share a keyboard.

| Keys | Action |
| --- | --- |
| Arrow keys | Steer, accelerate, brake |
| Left Ctrl, Left Shift, Caps Lock | Front weapons |
| Left Alt | Rear weapon |
| Space | Special item, such as Nitro or Jumpjets |
| Escape | Race menu |

- **Race the computer:** Multiplayer, one driver, no network, Versus-Mode.
- **Championship:** Single Player, your driver, New Championship.
- **LAN:** Multiplayer, your drivers, TCP/IP. One player creates the game and
  the others join. Discovery uses UDP port 45816. Use a network you trust,
  because the connection is neither encrypted nor authenticated.

Both computers in a LAN race must compute exactly the same simulation. The game
checks this first and refuses a pair that differs. Intel and AMD processors use
the same arithmetic in LAN races and can join each other; automated tests
compare it, but a race between two such computers has not been tried yet
([details](analysis/evidence/LAN-PORTABILITY.md)). If one computer stalls or
loses its connection for a moment, the others keep racing.

## Enhanced

Starting with 0.4.0, choose **Experience** in the launcher. **Classic** is the
default and keeps the original 640x480 picture with your existing drivers and
records. **Enhanced** runs the same simulation and adds optional features that
can be toggled individually or via the **Original look**, **Sharp** and **Full**
presets:

- **High resolution rendering:** draws cars, menus and text at your window or
  monitor size instead of enlarging 640x480 pixels.
- **Widescreen:** shows more of the course left and right (up to 1140x480
  original pixels, slightly wider than 21:9), moves the race display to the
  edges and keeps menus centered over a soft, dark side fill.
- **Enhanced textures:** upscaled locally and offline from your own game files
  using bundled Real-ESRGAN weights (run in this project's own OpenGL 3.3
  shaders, or on the processor as fallback), so nothing derived from the game
  is shipped in the download. Choose *Standard (2x)* or *Large (4x)* per group
  in the launcher; generation pauses while you play and resumes where it
  stopped.
- **Enhanced texture filtering:** keeps artwork smooth when enlarged and steady
  at an angle.
- **Gamepads and saves:** optional support for up to four controllers with
  analog steering, throttle and brake, vibration, remapping and calibration.
  LAN races carry proportional controls and mix keyboards, digital pads and
  analog pads. Enhanced uses separate saves by default, or can share your
  Classic progress.

**Want only the original game, but sharp?** Choose Enhanced, switch **Custom modes** off, and pick
*Share Classic* to keep your drivers. World Tour and Off the Road then stay out of the menus.

See the [graphics guide](docs/GRAPHICS.md) and the
[controller and save guide](docs/ENHANCED.md) for details. Enhanced also has a
campaign of its own around the Earth and to the Moon: see [World Tour](docs/WORLD-TOUR.md).
It also keeps [statistics and personal bests](docs/DRIVER-STATISTICS.md) for each
driver.

## Off the Road

Twenty-one tracks that the original never had, each a place of its own: a dish of pasta by
candlelight, a chess board come apart, a container port, a steelworks. They were modelled and
rendered from code in this repository, in the same view as the original's courses, and drive with
the same physics.

| | | |
| :---: | :---: | :---: |
| ![Checkmate: a road over the squares of a wooden chess board](docs/images/off-the-road/checkmate.jpg) | ![Midnight Snack: pasta roads between meatballs](docs/images/off-the-road/midnight.jpg) | ![Orbital: a road around a space station with a garden under glass](docs/images/off-the-road/orbital.jpg) |
| ![Caldera Run: a road along the rim of a lava lake](docs/images/off-the-road/caldera.jpg) | ![Coral Deep: a road under water around an octopus](docs/images/off-the-road/coral.jpg) | ![Clockwork: a road around the face of a clock among gears](docs/images/off-the-road/clockwork.jpg) |

*Sections of the tracks in high definition, without the cars.*

They belong to the **Time Trial** of Enhanced, are all open from the start, and keep best times of
their own.

1. In the launcher choose **Experience > Enhanced**, and **Download** under *Off the Road* (about 80 MB).
2. For the picture above, open **Graphics and artwork** and download them in high definition as well (about 330 MB).
3. In the game: **Single Player**, your driver, **Time Trial**, a car, then `>>` until after League G.

The [guide](docs/EXPERIMENTAL-LEAGUE.md) describes every track with its times, and shows how to build
them yourself. The [track studio](docs/TRACK-STUDIO.md) is where they are made.

## How faithful is it?

The simulation follows the original's machine code, including its x87
arithmetic, tick rate and random number order. Recorded original races are
replayed in the new engine and compared value by value; complete 80-race
Championship seasons have been checked this way. This covers specific recorded
scenarios and does not prove that every situation matches.

Known differences are listed in [DEVIATIONS.md](docs/DEVIATIONS.md), and
[COMPARISON.md](docs/COMPARISON.md) explains what each kind of check can show.
The eGames edition sold as *Mini Car Racing* has not been checked and is out of
scope.

## Build from source

The portable core needs CMake 3.21, Ninja, a C++20 compiler and Python 3 with
NumPy. It builds and tests without the game:

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core --output-on-failure
```

[DEVELOPMENT.md](docs/DEVELOPMENT.md) describes the complete build with SDL3 and
OpenGL, the player packages and running from a checkout. The
[code map](docs/ARCHITECTURE.md#where-to-change-something) shows where things
are, and [CONTRIBUTING.md](CONTRIBUTING.md) says what a pull request needs.

When you report a bug, give the version, your system, and what you did. Never
attach files from the game.

## Legal

This is an unofficial project. It is not affiliated with or endorsed by the
developers, publishers or rights holders of Asphalt Duell or Mini Car Racing,
whose names belong to their owners. The repository and the downloads contain no
original program, artwork, sound or track data, and the pictures at the top show the
engine running with the files of an original disc. The tracks of Off the Road are this
project's own work. See [LEGAL.md](docs/LEGAL.md).

The project's own code and notes are under the [MIT license](LICENSE). It does
not cover the original game. Libraries in `third_party/` keep their own licenses.

## Credits

Built with [SDL3](https://www.libsdl.org),
[Dear ImGui](https://github.com/ocornut/imgui), and the other libraries listed
in [third_party](third_party/README.md). Investigated with
[REA](https://github.com/morluto/rea) and
[Ghidra](https://github.com/NationalSecurityAgency/ghidra). The
[PCGamingWiki page](https://www.pcgamingwiki.com/wiki/Mini_Car_Racing) has more
on the original game.
