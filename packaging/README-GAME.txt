Mini Car Racing - the game
==========================

The launcher installs and starts this folder for you. It can also be used
alone: unpack it and start
    mini-car-racing --data FOLDER
where FOLDER holds datfile.dat and AsphaltDuell.exe from your Asphalt Duell
disc (the second is read for its fonts and never run). Without --data the
game looks in a "data" folder beside it, or, inside an installation, in the
installation's own copy. "--help" lists every option.

The Championship Tour needs its pictures, which are a download of their own:
unpack assets-championship-tour-VERSION.zip into
    assets/championship-tour/VERSION
beside the game. The launcher does this for you. Everything else, with the
original Championship, works without it.

Classic and Enhanced
--------------------
Starting the game directly uses Classic and your existing drivers. Add
--experience enhanced for separate drivers, records and Championship saves.
In the launcher, open Experience to choose a mode and set up controllers.
Enhanced uses the left stick to steer, the right trigger to accelerate and
the left trigger to brake. Use Start to pause. LAN commands stay digital.

Play
----
Create a driver under Drivers > New Driver. Its keys are shown and can be
changed under Drivers > Controls; check them for overlaps when several
people share a keyboard. Escape opens the race menu.

- Race the computer: Multiplayer, one driver, no network, Versus-Mode.
  Choose difficulty, laps, computers and budget, buy a car, press Start and
  choose a track.
- Championship: Single Player, a driver, New Championship.
- Fun modes (Deathmatch, Capture the Flag, Keep the Flag): practice alone,
  or play them on a LAN.

Play on a LAN (Windows and Linux can play together)
---------------------------------------------------
All computers need the same LAN rules, protocol and arithmetic values. The
launcher shows them under Versions, and "--version" prints them. A computer
that differs is refused before the race.

1. On every computer: Multiplayer, select the local drivers, TCP/IP, Ok.
   Check the network interface shown above the list (click to change).
2. One player clicks Create. The others select the game and click Join.
3. The host chooses Versus, Fun or Championship. Guests click Ready!, the
   host clicks Ok and sets up the race.
4. Buy cars, press Start for each local driver. The host picks the course.
5. Escape pauses for everyone. After the race press Ok on Results and
   Rating, then Start to race again, or Quit.

Firewall: finding games uses UDP port 45816, and the host chooses a TCP port
for the session. Windows asks the first time; allow it on private networks,
once for each version. On Linux with an active firewall allow UDP 45816 and
incoming TCP for the host from your own network, for example
    sudo ufw allow from 192.168.0.0/16 to any port 45816 proto udp
Use a trusted home network: there is no authentication or encryption. Guest
Wi-Fi often blocks these messages.
