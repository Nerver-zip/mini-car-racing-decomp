Mini Car Racing reconstruction - Linux x86-64 build
====================================================

An unofficial, unaffiliated source port of the 2001 game Asphalt Duell.
This package contains no game data. Use your own copy of the game.

Requirements
------------
- An x86-64 Linux distribution with glibc 2.39 or newer (Ubuntu 24.04,
  Debian 13, Fedora 40 or newer), X11 or Wayland, and an audio server
  (PipeWire, PulseAudio or ALSA).
- A graphics driver with OpenGL 3.3 support (Mesa or vendor drivers).
- Your Asphalt Duell CD (or a copy of its files).

1. Add the game data
--------------------
Copy these two files from the root of your Asphalt Duell CD into the
"data" folder next to mini-car-racing:

    datfile.dat
    AsphaltDuell.exe   (only read for its fonts; it is never run)

You can also keep the files elsewhere and start the game with
    ./mini-car-racing --data /media/cdrom
or point at the files directly with --dat FILE --font8 FILE.
If something is missing, the game shows which folders it searched.

2. Play
-------
Run ./mini-car-racing (or double-click it in a file manager). Create a driver under Drivers > New
Driver. Its keys are shown and can be changed under Drivers > Controls;
check them for overlaps when several people share a keyboard. Escape
opens the race menu.

- Race the computer: Multiplayer, one driver, no network, Versus-Mode.
  Choose difficulty, laps, computers and budget, buy a car, press Start
  and choose a track.
- Championship: Single Player, a driver, New Championship.
- Fun modes (Deathmatch, Capture the Flag, Keep the Flag): practice
  alone, or play them on a LAN.

Settings, drivers, records and Championship saves are stored per user in
    ${XDG_DATA_HOME:-~/.local/share}/mini-car-racing/AsphaltDuell.ini
Use --profile FILE to choose another profile file.

3. Play on a LAN (Windows and Linux can play together)
------------------------------------------------------
All machines must run the same release (see "./mini-car-racing
--version": the LAN rules, protocol and arithmetic values
must match; a mismatched computer is refused before the race with
"Different simulation versions").

1. On every machine: Multiplayer, select the local drivers, TCP/IP, Ok.
   Check the network interface shown above the list (click to change).
2. One player clicks Create. The others select the game and click Join.
3. The host chooses Versus, Fun or Championship. Guests click Ready!,
   the host clicks Ok and sets up the race.
4. Buy cars, press Start for each local driver. The host picks the course.
5. Escape pauses for everyone. After the race press Ok on Results and
   Rating, then Start to race again, or Quit.

Firewall: the game uses UDP port 45816 for finding games and a TCP port
chosen by the host for the session. If a firewall is active (ufw,
firewalld), allow UDP 45816 and incoming TCP for the host, for example
    sudo ufw allow from 192.168.0.0/16 to any port 45816 proto udp
and allow the host's TCP port, or trust the LAN interface. Use a trusted home network: there is no authentication or
encryption. Public or guest Wi-Fi networks often block these broadcasts.

Command line
------------
    ./mini-car-racing --help       all options
    ./mini-car-racing --version    version and LAN compatibility values

Files
-----
    mini-car-racing       the game
    lib/libSDL3.so.0      SDL 3 runtime (zlib license)
    data/                 put your game files here
    NOTICES.txt           third-party licenses
    BUILD-INFO.txt        version, commit, toolchain and SHA-256 sums
