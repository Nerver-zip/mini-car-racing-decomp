---
title: "Choosing an experience and setting up controllers"
summary: "Player guide to Classic and Enhanced saves, gamepad setup, analog driving, vibration, local seats and LAN play."
category: guide
status: current
tags:
  - launcher
  - gamepads
  - enhanced
---

# Choosing an experience and setting up controllers

For sharper and wider pictures, see the [graphics guide](GRAPHICS.md). To play
a campaign around the world without points or knockout, see
[World Tour](WORLD-TOUR.md). For what each driver has achieved, see
[Driver Statistics](DRIVER-STATISTICS.md).

Open **Experience** in the [launcher](LAUNCHER.md). In version 0.4.0 and
later, both choices run the same game. The launcher remembers your choice.

| | Classic | Enhanced |
| --- | --- | --- |
| Progress | Your existing drivers, records and Championships | Separate drivers, records and Championships |
| Picture | The original 640x480 picture | [Sharper and wider](GRAPHICS.md), or the original look |
| Campaign | The original Championship | The original Championship and the [World Tour](WORLD-TOUR.md) |
| Time Trial | The original's 35 courses | The same, and the 21 tracks of [Off the Road](EXPERIMENTAL-LEAGUE.md), an optional download |
| Statistics | None | [Career and personal bests](DRIVER-STATISTICS.md) of each driver |
| Shortcuts that do not count | You are not told | [*Illegal Shortcut! Go Back!*](SHORTCUT-WARNING.md) on the screen |
| Keyboard and mouse | Original game controls | Same controls |
| Game controllers | Launcher only | Optional in menus and races |
| Starting the game directly | Default | Add `--experience enhanced` |

**Classic is the default.** Changing experience never copies drivers, converts
a save or starts a new Championship in the other experience. On your first
Enhanced run, create a driver. You can accept the supplied name with the
controller or use a keyboard to type a different name.

## Choosing what you want

Select **Enhanced** to see its options; with **Classic** selected, the page compares the two. The features
come in three categories. Each has a main switch, and shows its options while it is on.

| Category | Options |
| --- | --- |
| **Custom modes** | [World Tour](WORLD-TOUR.md) and [Off the Road](EXPERIMENTAL-LEAGUE.md) |
| **Enhanced graphics** | High resolution, widescreen, enhanced textures and texture filtering, see the [graphics guide](GRAPHICS.md) |
| **Gamepad support** | Steering, throttle and brake, vibration, see [Tuning the controls](#tuning-the-controls) |

[Driver Statistics](DRIVER-STATISTICS.md) and the [shortcut warning](SHORTCUT-WARNING.md) have a switch each.
A category that is off stays off when an update adds something to it, and its options stay as you left
them for when you switch it on again.

### The original game with a better picture

1. Under **Experience** select **Enhanced**, and switch **Custom modes** off.
2. Select **Share Classic** if you want to go on with your Classic drivers, records and Championships.

The menus then offer the original's modes and courses and nothing else. Everything you did in the new modes
is still there when you switch them on again.

## Playing with one controller

1. Connect a controller and select **Enhanced**. All controller features start on.
   Player 1 automatically uses an available controller.
2. Open **Configure controllers**. In **Live input**, move the stick and
   squeeze each trigger. The stick diagrams and trigger bars show the raw
   input. Compare them with the **Driving preview** after calibration.
   In **Calibration**, try **Test vibration** if the device supports it.
3. Return to **Play**. Use the D-pad to move, the bottom face button to
   choose and the right face button to go back. A keyboard is useful for
   entering names, addresses and chat. Use the launcher's controller options
   for gamepad bindings. **Drivers > Controls** still edits keyboard keys.

### Default layout

| Action | DualShock 3 | Standard position |
| --- | --- | --- |
| Steer | Left stick or D-pad | Left stick X or D-pad left/right |
| Accelerate | R2 | Right trigger |
| Brake, then reverse | L2 | Left trigger |
| Front weapons 1, 2, 3 | Cross, Square, Triangle | South, West, North |
| Rear weapon | Circle | East |
| Special item | R1 | Right shoulder |
| Race menu | Start | Start |
| Move around menus | D-pad | D-pad |
| Choose / go back | Cross / Circle | South / East |

Some controllers print different letters on the same buttons. The positions
in this table refer to the default SDL layout. Test the controls on your
device before racing. In the driver picker, move onto the list and use
up or down to highlight a driver. Confirm once to move to **OK**, then
confirm the selection. On a slider, use left and right to adjust its value.
In the garage, move up or down between the car's slots, Buy and Sell,
categories, items and OK. Move left or right to pick a control in that row.
The pointer shows which item you can buy or sell. In a race, press Start
to pause. Use the right face button to resume. Wait for green before
accelerating. Partial throttle can still cause a false start.

## Tuning the controls

- **Gamepad support** enables game input and navigation. Switching it off
  also turns off analog control and vibration. Their saved switches stay as
  you left them. Turning every switch off still uses Enhanced progress.
- **Analog steering** lets a small movement request a shallow turn. The car
  still has its own steering speed, grip and wheel limits. With the switch
  off, the stick acts like the left and right keys.
- **Analog throttle and brake** uses pressure on both triggers. Equal amounts
  cancel. Squeezing the brake harder slows the car and eventually reverses
  it. Turn this off for full power once a trigger crosses its threshold.
- **Controller vibration** gives short pulses on impacts, destruction, hard
  landings, boosts, weapon use and changes in grip. Adjust the strength or
  turn this off independently. The launcher can test vibration even when
  racing vibration is off.

Each player has separate bindings and calibration. Select the player first.
Open **Bindings**, select a slot and deliberately press a button, squeeze
a trigger or move a stick. For **Steering**, move the axis you want to use
in both directions. For individual actions, move it in the direction you
want to use. A second slot provides another way to perform that action.
Menu and race actions can share a button. For two actions in the same
context, choose **Keep both**, move the control from the previous action
or cancel. **Cancel capture**, Escape or waiting 12 seconds keeps the old
binding. To start over, choose **Calibration > Reset this controller >
Restore defaults**. This resets both bindings and calibration for the
selected player and keeps their device assignment.

Release the sticks before setting their center. The **Analog preview** in
Calibration shows the effect of your adjustments as you make them, using
both analog features. **Live input** shows how your current feature choices
affect the same controls. If a car steers or moves
while the controller is resting, increase the corresponding deadzone just
enough to make the processed command stay at zero. Higher sensitivity makes
small stick movements stronger. Inversion reverses the main **Steering**
axis and leaves **Steer left** and **Steer right** alone. You can also bind
these two directions to separate triggers for proportional steering. When
you use both steering methods at once, the stronger input wins. In digital
mode, a press begins at the higher threshold and ends below the lower one.
The gap prevents flickering near the threshold.

## Playing together

Split-screen Championship and LAN support multiple local drivers. As in
the previous release, offline Versus and Fun accept one local human.
Select **Player 1** through **Player 4** in local driver selection order.
Choose a specific controller for each seat or leave a seat on the keyboard.
Explicit choices have priority over automatic assignment. The launcher
shows each connected controller separately. With identical controllers,
open **Live input** and squeeze a trigger or move a stick. The launcher
shows the device number and owner, even for an unassigned pad. Only
one player can use a particular controller. Keep each driver's keyboard
bindings distinct if you share a keyboard.

A controller without a serial number may be identified by its connection or
by the order in which identical devices appear. Recheck assignments after
swapping ports or reconnecting several identical controllers. Missing
devices produce no input. Keyboard controls remain available. Any assigned
player can navigate the shared menus. After reconnecting or switching back
to the game, release any held controls before using them again.

**LAN races carry proportional controls.** Each computer sends its drivers'
steering and throttle as values in 1/1024 steps, and every computer,
including the sender, drives with the transmitted value. Your own switches
still decide what you send: with **Analog steering** or **Analog throttle
and brake** off, your controller sends full-scale directions, as offline.
Keyboard drivers always send exact digital values, so keyboards, digital
controllers and analog controllers can share one race. Weapons, controller
navigation and local vibration work as offline. Classic and Enhanced use the
same [LAN compatibility checks](../formats/NATIVE-LAN.md): every computer
needs the same game version, rules and arithmetic. A different version is
listed but refused when you join, with "The other computer runs a different
game version." Version 0.3.0 and earlier cannot join a 0.4.0 race.

## Saves and older versions

The game keeps `AsphaltDuell.ini` in the user folder for Classic and in
`enhanced/` beneath that folder for Enhanced. Each has its own save schema
marker and backups. World Tours are in `WorldTour.json` and
[statistics](DRIVER-STATISTICS.md) in `DriverStats.json` beside it. The folder is `%APPDATA%\mini-car-racing` on Windows
or `$XDG_DATA_HOME/mini-car-racing` on Linux, normally
`~/.local/share/mini-car-racing`. The launcher writes preferences to
`enhancements.json`. Deleting or replacing that file loses settings and
assignments. Your drivers stay where they are. If you edit settings after
a read error, the launcher keeps a copy of malformed JSON under
`enhancements.json.invalid` with a numeric suffix if needed. Settings from
a newer, incompatible launcher stay read-only.

### Sharing Classic progress

Under **Experience**, **Enhanced progress** chooses which save Enhanced
opens. **Separate** is the default, also for players who updated from an
earlier version and for settings without this choice. **Share Classic**
makes Enhanced open the Classic `AsphaltDuell.ini`: drivers, records and
Championships made in either experience then appear in both. The choice is
stored as `"progress": "classic"` or `"separate"` in `enhancements.json`.

- Switching copies, merges, migrates and deletes nothing. Your separate
  Enhanced save stays as you left it. Choose **Separate** to open it again.
- **Play** names the save before you start ("Enhanced · Classic progress"),
  and **Saves** shows "Save in use". Backups and restore act on the save in
  use: while sharing, restoring a backup replaces the Classic save and leaves
  the Enhanced save alone.
- Every version change backs up both saves, whichever one Enhanced uses.
- The game checks the schema marker of the save it actually opens, and it
  refuses to open the Classic save under the Enhanced folder's name (or the
  reverse) through a custom path or link.
- If the choice cannot be read (an unknown value or a malformed file), Play
  stays off until you choose an experience again. The launcher never falls
  back to another save by itself.
- An older game version cannot share. The launcher then explains why Play is
  unavailable instead of opening the separate save. Choose **Separate** or
  select a version that supports sharing.

Starting the game directly follows the same contract. `--experience
enhanced` opens the separate save, and `--experience enhanced --progress
classic` opens the Classic save. The game never reads the preference file
to choose a save. `--progress` without `--experience enhanced`, an unknown
value, or a custom `--profile` with Enhanced is refused before any window
opens.

Select the intended experience before opening **Saves**. When moving to
another computer, keep both folders and their markers together. An older
game may only support Classic. Choose Classic explicitly or switch back to
an Enhanced-capable version to resume Enhanced progress. See the
[recovery instructions](LAUNCHER.md) for restoring backups.

## When a pad is missing or only some controls work

The game uses the controllers the operating system exposes to SDL3. Connect
one device at a time and check the launcher. A device that appears only as a
joystick may need a standard [SDL gamepad mapping](https://wiki.libsdl.org/SDL3/SDL_HINT_GAMECONTROLLERCONFIG).
Button-only triggers can provide digital control. If the trigger reading
jumps directly from zero to full, try a stick direction for proportional
control. The game cannot recover pressure that the driver does not report.

For **DualShock 3**, check USB and Bluetooth separately. On Linux, check that
your account can use the controller and that the system recognizes it as a
gamepad. On Windows, the installed controller driver determines which
functions SDL can see. SDL documents its [PS3 HIDAPI backend](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_HIDAPI_PS3)
as off by default on both systems and has a
[separate option for Sony's Windows driver](https://wiki.libsdl.org/SDL3/SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER).
The game leaves those choices to SDL and your system. Working buttons alone
do not guarantee independent trigger axes or vibration. Check both trigger
readings and try the vibration test.

### Known controller issues and backlog

- **Launcher `/dev/hidraw*` release while racing (fixed in this branch):**
  Previously, the launcher kept `SDL_INIT_GAMEPAD` initialized while hidden
  during a race, which kept SDL3's HIDAPI `/dev/hidraw*` handle open alongside
  the game even after closing the ImGui gamepad handle. The launcher now
  releases `SDL_INIT_GAMEPAD` and any controller-page handles while hidden and
  re-initializes them on return. This eliminates launcher/game HID contention
  when launching through the launcher, **not** hardware or firmware freezes on
  the controller itself.
- **Periodic USB packet-counter freezes on certain DS4 hardware (external, not
  fixed by game/launcher changes):** On a tested DualShock 4 (`054c:09cc`,
  `hw_version=0x00006404`, `fw_version=0x00007008`) under Linux
  `hid-playstation` + `xhci_hcd`, the controller's internal USB report counter
  froze for `0.6–1.35 s` every `~61.4 s` even while idle in menus with zero
  rumble, zero USB disconnects, and only the game holding `/dev/hidraw*`.
  Rumble stops sent during such a freeze can appear delayed or extended and
  steering/input can briefly lag behind reality. Releasing the launcher's
  handle is **not** expected to fix that freeze; testing an external USB 2.0
  hub or Bluetooth is recommended. Switching between motherboard ports on the
  same `xhci_hcd` root hub has not yet been measured for a full multi-minute
  capture with `tools/gamepad_compare.py`.
- **Follow-up backlog items:**
  - Verify `tools/gamepad_compare.py` on Windows and document Windows usage if
    needed (currently Linux `evdev`/`hidraw` only for live physical capture).
  - Run a multi-minute `hidraw`-only capture (without SDL3/game open) on a
    controller exhibiting the `~61.4 s` counter freeze to separate
    controller-firmware vs. `hid-playstation` vs. `xhci_hcd` behavior.
  - Validate the launcher gamepad release/re-acquire cycle across hotplug,
    calibration, and rumble preview on Linux and native Windows.
