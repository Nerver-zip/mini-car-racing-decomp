# Changelog

Versions follow [Semantic Versioning](https://semver.org). The game and the
launcher are released together under one number.

## 0.4.0

Choose Classic or Enhanced in the launcher. Enhanced adds optional controller
support, analog steering, analog throttle and brake, and vibration. Classic
keeps your existing drivers and records. Enhanced starts with its own saves,
or shares your Classic progress if you choose.

- Assign up to four controllers, remap controls, adjust deadzones and test
  vibration in the launcher.
- LAN races carry proportional steering, throttle and brake. Keyboard and
  controller players can race together.
- All LAN players need the same game version. Version 0.3.0 cannot join a
  0.4.0 race, and the game says so when you try.
- **Enhanced progress** under Experience: keep Enhanced separate (the
  default) or share the Classic save. Switching copies and deletes nothing.
- The 0.3.0 launcher finds this version by itself. Your original files and
  Classic progress are kept.
- Update offers have a **What's new** button that opens the release page on
  GitHub, whose notes are now generated from the project history.
- Vibration and trigger support depend on your controller and its driver.

## 0.3.0

The first public release: Asphalt Duell running natively on Windows and Linux.

- Championship for one to four people on one computer, Versus against up to
  seven computer drivers, three Fun modes and Time Trial.
- LAN play between Windows and Linux in Versus, the Fun modes and Championship.
- A setup program that reads your own disc, ISO image or folder, and a launcher
  with picture settings, updates, repair and return to the previous version.

**You need the files of an original Asphalt Duell disc.** They are not part of
the download.

Known limits:

- An Intel and an AMD processor cannot race each other over the LAN. The game
  refuses the race.
- Windows may warn about an unknown publisher, since the program is not signed
  with a certificate. Compare `SHA256SUMS`.
- LAN traffic is neither encrypted nor authenticated. Use a network you trust.
- Screen readers cannot read the launcher window.
