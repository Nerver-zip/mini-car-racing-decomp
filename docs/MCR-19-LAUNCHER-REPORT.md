---
title: "MCR-19 launcher, installation and updates"
summary: "What was delivered, how each acceptance row was checked and where, how to repeat it, and what is unverified or left to the owner."
category: tracking
status: in-progress
tags:
  - mcr-19
  - launcher
  - packaging
  - report
---

# Launcher, installation and updates: results

MCR-19 gives players a setup program and a launcher for Windows and Linux. It
copies the two original files from the player's disc, and from then on neither
the disc, the checkout nor the internet is needed. Player behavior is in the
[launcher guide](LAUNCHER.md), reasons are in
[ADR-0004](decisions/0004-LAUNCHER.md), and making a release is in
[RELEASING.md](RELEASING.md).

The simulation did not change. No evidence, inventory or fidelity record
changed either.

## Where each result comes from

These words mean one thing each in this report.

| Word | Meaning |
| --- | --- |
| Linux | The shipped package on Linux, in a desktop container without network, compiler or checkout, or on the development machine with everything else hidden |
| Wine | The shipped Windows package under Wine 10.0 in such a container |
| Unit | CTest with synthetic files, on Linux |
| **Not run** | No result. The [checklist](#what-only-real-machines-can-show) has the steps |

Native Windows has **not run** for this milestone. Wine is not Windows: it has
no SmartScreen, antivirus, Explorer, real graphics driver or NTFS.

## Acceptance

| Row | Linux | Wine | Notes |
| --- | --- | --- | --- |
| **Fresh install**: folder with spaces and `é`, cancel and retry, too little space, read-only media, wrong pair, unrelated file in the target, missing drive | passed | passed | Real pointer and keys |
| Migration from the MCR-18 folder, with drivers and a saved Championship | passed | not run | Same code; the profile format is shared |
| Setup over an existing installation, without the disc | passed | not run | Asks for the disc only when the copy is damaged |
| **Source removal**: disc, setup program and download deleted, no network, other working directory, launcher and direct start | passed | passed | Open files are checked: none outside the installation |
| Full Time Trial and Versus races, results, two complete Championship races (one and two players), saved driver, Championship load, from the installed copy after update, repeated setup and repair | passed | not run | Checkout, disc, `/home` and network hidden; installation read-only |
| **Picture**: standard, 960x720, whole steps, borderless 1280x800, damaged settings, monitor gone; four corners, bars and *Quit* clicked in each | passed | not run | Also with a monitor at scale 2 on Wayland |
| Pause, results, split screen, keyboard and pointer routes in the game | passed | not run | [Scenario runner](QA-HARNESS.md) on the packaged game |
| Controller in the launcher | **not run** | **not run** | No virtual controller reaches the container |
| **Repair**: deleted cache, damaged program, damaged originals, read-only profile kept | passed | passed | Program repair works offline |
| **Updates**: find, put off, resume, switch, restart, go back, select again, launcher replaces itself, both together | passed | passed | Two real versions with different contents |
| Bad signature, altered bytes, wrong system, old feed, malformed and oversized archives | passed | passed | Archives: unit tests |
| Killed during installation and at 40 random moments of an update | passed | not run | The old or the new version always worked |
| Version that does not start, launcher that does not start | passed | passed | Both return by themselves |
| Running game during an update; locked programs | passed | passed | Switching waits for the game |
| **LAN** between installed copies on different screens: race, results, rematch, either system as host | passed | passed | Linux with Windows under Wine, both directions |
| LAN with other rules: refused, then the matching version selected and raced | passed | — | |
| **Later graphics**: larger synthetic menu picture, other output size, same clicks and game data, fallback to the original | passed | — | `visual-source`, `presentation`, `native-renderer-smoke` |

## Problems that only the packaged checks showed

| Problem | Fix |
| --- | --- |
| The Windows launcher could not read the start report while the game had it open, so each start looked failed | Readers share read, write and delete access |
| The Windows game mixed Direct3D menus and an OpenGL race in one window and crashed under Wine | Menus use OpenGL there too |
| Short clicks arrived twice on X11 with click-to-focus window managers | XInput2 is off |
| A new version could fail to install on Windows, because the program just checked was still closing | Moving a folder into place retries for a few seconds |
| A newer setup program asked for the disc again | It uses the installed copy |
| A start right after a killed launcher did nothing | The second start waits for an answer or takes over; the game waits for its lock |
| Temporary files of a killed process could block a later one with the same process number | The next free name is used |

## Repeat it

```sh
for base in ubuntu:24.04 debian:13; do
  docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=$base \
    -t mcr-desktop:${base#*:} packaging/docker
done
docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=debian:13 \
  --build-arg WINE=1 -t mcr-desktop:wine packaging/docker

packaging/make-test-releases.sh build/e2e/releases linux
packaging/make-test-releases.sh build/e2e/releases windows
python3 analysis/qa_harness/launcher_e2e.py build/e2e/releases \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:24.04 --display x11 --suite main --out build/e2e/x11
```

Use `--suite hard` and `--suite storm` for the other two walkthroughs,
`--display wayland` or `wayland-hidpi` for the other screens, and
`--image mcr-desktop:wine --windows` for the Windows package. The `main` suite
is the A to B and back demonstration: it installs 0.2.0, removes the source,
updates the launcher and the game, returns to 0.2.0 without a network and
selects 0.3.0 again, with the same profile throughout.

## What only real machines can show

Use a clean account. Compare the SHA-256 of the download first.

**Windows 10 or 11**

1. Run the setup program. Note what SmartScreen and the antivirus say.
2. Install from the disc into a folder with a space and an accent. Cancel once,
   then finish. Eject the disc and restart the computer.
3. Start from the Start menu. Play a race with sound. Try borderless on a
   second monitor and at 150 % scaling. Click in the corners and the bars.
4. Plug in a controller. Move through the launcher with it, then play.
5. Race against a Linux computer, once as host and once as guest. Accept the
   firewall question. Rematch.
6. Delete `game\VERSION\SDL3.dll`, open *Repair* and repair it offline.

**Linux (Ubuntu 24.04 or newer, Debian 13)**: the same steps, with the desktop's
own session for step 3 and the menu entry instead of the Start menu.

## Left to the owner

- Create the production keys offline and put the root into the build
  ([RELEASING.md](RELEASING.md)). Until then a production launcher says that it
  knows no update service; a newer setup program updates the installation.
- Choose and test the HTTPS host for the feed. Only a local server was used.
- Decide on a Windows code-signing certificate. Without one, SmartScreen warns.
- Review and merge the pull request, then publish.

## Known limits

- Screen readers cannot read the launcher window; text size, contrast, reduced
  motion and full keyboard use are provided.
- Intel and AMD processors may refuse each other in a LAN race, as in MCR-18.
- Downloads are whole packages of 2 to 4 MB, without deltas.
