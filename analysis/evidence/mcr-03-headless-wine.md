# Evidence: isolated headless Wine runtime

- Date: 2026-10-31 local time
- Game EXE SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Environment: Wine 11.21, Bubblewrap 0.13.1, Xvfb and xauth on Arch Linux

## Isolation and smoke test

The default runner starts Xvfb inside a Bubblewrap network, PID and IPC
namespace with a private `/tmp` and masked `/run/user`. The environment is
cleared before the private `DISPLAY` and `XAUTHORITY` are set. Xvfb receives a
new cookie before it starts; it listens without TCP. The host's X11 socket,
Wayland socket, graphical authentication, and `/dev/input` are not exposed.
The dedicated prefix and per-run directory are the only writable host-backed
paths; a lock prevents concurrent runner use of that prefix. Other system and
mounted-media paths outside `/home` remain visible read-only.

The smoke test opened the 1024×768×24 virtual display from inside Bubblewrap,
confirmed a client without the cookie was rejected, and observed `:99` in a
Wine `cmd` process. It sent one virtual key and one virtual mouse click to a
Tk test window using the installed libXtst; both were received. The test ran
before the game and did not address host input devices. Its local ignored log
is `analysis/raw/runtime-traces/mcr03/followup/20261101T021730Z-639460/smoke.log`.
The game session repeats its X11 and authority checks before launching Wine;
the same directory contains `game-display-check.log` for that check. Each
display check automatically captures `smoke.png` from the private Xvfb display,
independent of the gameplay screenshot setting; it never captures the host
desktop.

The installed `xvfb-run` was available, but its local implementation starts
Xvfb before adding the authority cookie. A negative authentication check
showed an unauthenticated client could connect in that configuration. The
runner instead creates the authority file first and launches Xvfb itself. A
failed smoke test stops before the game and never selects host mode.

Explicit host mode was checked against a separate Xvfb server inside another
isolated Bubblewrap environment: its X11 connection probe succeeded and the
bounded run reached its timeout. No host desktop was opened or captured.
Wayland host-mode rendering was not exercised.

## Controlled game observation

The 40-second run used a Wine virtual desktop of 640×480 inside Xvfb. The
trace recorded `CreateFileW` opening `Y:\\datfile.dat`, successful reads,
DirectDraw enumeration including 640×480×16, `SetDisplayMode`, and surface
creation. A screenshot taken at 25 seconds shows the trailer in the virtual
display. The maintainer reports that skipping the trailer reaches the main
menu; this automated run did not send input to the game or capture that menu,
so the transition is user-reported rather than independently verified. The
process reached the deadline and required the configured
kill escalation; the runner reported timeout status `124`. No experiment
Xvfb process remained. EXE and DAT hashes matched before and after.

Local ignored evidence is under
`analysis/raw/runtime-traces/mcr03/followup/20261101T021730Z-639460/`,
including `smoke.log`, `wine.log`, `file-access.log`, `hash-checks.txt`, and
the automatic `smoke.png`. Optional gameplay capture writes `screen.png` only
when `MCR03_CAPTURE_SCREEN=1` (disabled by default). Both images come from the
private virtual display and remain untracked under the ignored run directory.
Wine also logged Vulkan device enumeration and DirectPlay provider errors;
their impact is unverified. The trailer capture does not establish controls,
sound, timing, or gameplay compatibility.

A previous direct Xvfb run exposed only 1024×768 DirectDraw modes and yielded
a black frame. Wine's virtual desktop supplied 640×480 modes and produced the
observed intro image. This is an environment-specific observation, not a claim
that all Wine/Xvfb configurations render correctly.

## Reproduction and future interaction

See [the workflow](../../docs/workflow.md#3-dynamic-reference-observation-isolated-environment)
for smoke, headless capture, and explicit host-mode commands. The headless
runner caps each diagnostic stream at 16 MiB while continuing to drain it.
Its screenshot client connects only to the private X server. XTEST and Xlib
can support future virtual input and window inspection; `xdotool`, `xwininfo`,
and `xdpyinfo` were unavailable on this host. Reproducible menu navigation is
not implemented or verified. No additional tools were installed.
