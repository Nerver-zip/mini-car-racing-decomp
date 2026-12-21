Mini Car Racing
===============

An unofficial, unaffiliated reconstruction of the 2001 game Asphalt Duell for
Windows and Linux. It contains no game data: you need your own Asphalt Duell
disc, or a copy of its files.

Install
-------
Windows: run MiniCarRacing-Setup-VERSION-windows-x86_64.exe.
Linux:   unpack the archive and run MiniCarRacing-Setup.

1. Insert the disc, choose its ISO image (.iso), or choose a folder with
   datfile.dat and AsphaltDuell.exe. An image needs no mounting or unpacking.
   Both files are read, checked and copied. Nothing is changed or run.
2. Choose where to install. No administrator rights are needed.
3. Press Play.

Afterwards you can eject the disc and move or delete the image. The
game keeps its own copy in data/original inside the installation folder.
Keep that folder. A newer setup program uses it and does not need the disc.

Classic and Enhanced
--------------------
In Experience, keep Classic for your existing drivers and saves. Choose
Enhanced for separate progress and optional controllers, analog driving
and vibration. Open Configure controllers to assign a pad to each player,
change bindings and check its response. LAN races use digital commands.

Requirements
------------
Windows 10 version 1903 or newer, or Windows 11, 64-bit; or an x86-64 Linux
with glibc 2.39 or newer (Ubuntu 24.04, Debian 13, Fedora 40) and X11 or
Wayland. A graphics driver with OpenGL 3.3. About 600 MB of disk space.

Your files
----------
Drivers, records, Championship saves and settings are kept for you, outside
the installation:
    Windows: %APPDATA%\mini-car-racing
    Linux:   ~/.local/share/mini-car-racing
Updates, repairs and older versions do not touch them without a backup.
Classic keeps AsphaltDuell.ini here. Enhanced has its own copy in the
enhanced subfolder. Check the selected experience before restoring saves.

If something goes wrong
-----------------------
Open Repair in the launcher and press Check everything. If the launcher does
not open, run the setup program again and choose the same folder; nothing you
own is lost. You can also start game/VERSION/mini-car-racing directly.

Uninstall
---------
Turn off "Show in the applications menu" in Settings, then delete the
installation folder. Delete the folder under "Your files" too only if your
saves should go.

Privacy
-------
The launcher asks its update server for the list of versions, which you can
turn off in Settings. It sends nothing about you or your files.
