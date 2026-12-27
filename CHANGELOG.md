# Changelog

Versions follow [Semantic Versioning](https://semver.org). The game and the
launcher are released together under one number. Asset packages, such as the
pictures of the World Tour, have numbers of their own.

## assets-experimental-league-1.0.0

*Off the Road*: 21 new tracks for the Time Trial in Enhanced, each a place of its own, from a
harbour causeway and a desk after hours to a chess board that has come apart. All of them are
open from the start and keep their own best times. Get them in the launcher under
**Experience > Off the Road**, then press `>>` after League G in the Time Trial.
They need version 0.4.0 of the game.

## assets-experimental-league-hd-1.0.0

The 21 tracks of *Off the Road* in high definition. Every scene was drawn again with four pixels
for one, not enlarged. Get them in the launcher under **Experience > Graphics and artwork**. They need
the tracks themselves, and appear with *Enhanced textures* switched on.

## assets-championship-tour-1.0.0

The first pictures of the Championship Tour: the Earth with the Moon, and a
landscape for every league.

## 0.4.0-beta.6

*Off the Road*: 21 new tracks for the Time Trial, also in high definition, made for this project. The Single
Player screen and the Experience page of the launcher are easier to find your way in.

- **Get the tracks** in the launcher under **Experience > Off the Road** (84 MB), and in high definition under
  **Experience > Graphics and artwork** (330 MB). In the game: **Single Player**, your driver, **Time Trial**, a
  car, then `>>` until after League G.
- **Single Player** asks for the mode first: Championship, World Tour or Time Trial. Then it shows your
  progress in it, with *Continue* ready when you have a saved game.
- **Experience** in the launcher groups its options: *Custom modes*, *Enhanced graphics* and *Gamepad support*. Each has
  one main switch. Without *Custom modes* you play the original game, only sharper.
- Your drivers, saves and settings stay as they are. In a LAN race every computer needs this version.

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
- **Intel and AMD computers** are no longer refused by each other in LAN races:
  both now compute the race with the same arithmetic. Tested with one computer of
  each kind, with either one hosting.
- **One slow computer no longer stops everyone** in a LAN race. If a player's
  game stalls, or the connection drops for up to two seconds, the others keep
  driving and the race corrects itself afterwards. Controls answer about
  0.02 seconds later than before in LAN races.
- LAN races need this version on every computer; earlier 0.4.0 betas are shown
  as an older network version.
- **Sharper and wider pictures** in Enhanced: draw races and menus at the full
  size of your screen and fill a wide screen. Your computer can also make
  sharper artwork from your own game files; start it on the launcher's
  *Graphics* page. Each choice can be switched off. Classic keeps the original
  picture.
- **World Tour** in Enhanced: a campaign of its own around the Earth, from League A to G, and
  to the Moon. Each of the 40 worlds says what it asks of you, from finishing the race to
  winning it. A world you have completed stays completed, opens the next one and can be raced
  again for less money. There are no points and nobody is knocked out. Best time, best lap and
  best place are kept for each world, and the money and car are the World Tour's own. The original
  Championship stays as it is. Switch World Tour off under Experience. Its pictures are a download of
  their own (4 MB), which the setup program contains and the launcher keeps up to date.
- **The Championship Tour of the earlier betas** has become the World Tour. Your car, your money and the
  leagues you had qualified from are taken over when you first start this version. An older
  version still finds the old Tour as you left it, but no longer shows your driver statistics once
  you have earned a World Tour reward.
- **Driver Statistics** in Enhanced: *Stats* in the main menu shows what each of your
  drivers has done, alone and over the LAN: places, wins, cars destroyed and lost, weapons, money,
  cars, all 40 tracks and 11 Fun tracks, and personal bests with car, mode and day. Counting
  starts with this version. Records you already hold are taken over.
- **Off the Road** in Enhanced: 21 new tracks for the Time Trial, made for this project, with best
  times of their own. They are a download of about 80 MB that you choose under Experience,
  and in high definition a second one under Graphics. The original's tracks and records stay as they are.
- **A clearer Single Player screen** in Enhanced: choose Championship, World Tour or Time Trial on the
  left, and see your progress and the buttons of that mode on the right. *Continue* is there whenever
  you have a saved game. With World Tour switched off, and in Classic, the original's screen stays.
- **Enhanced features in categories** under Experience: *Custom modes*, *Enhanced graphics* and *Gamepad
  support*. Each has one main switch, and shows its options while it is on. Switch *Custom modes* off to play
  the original game, its modes and its tracks, with high resolution, sharper artwork and controllers.
  Choose *Share Classic* as well to do so with your Classic drivers. Your options and everything you
  did in the new modes are kept. With Classic selected, the page compares the two instead.
- **Shortcut warning** in Enhanced: *Illegal Shortcut! Go Back!* appears when you take a
  shortcut that does not count, in every race and Time Trial. Before, your place just
  got worse without a word. It changes no rule. Switch it off under Experience.
- **Enhanced progress** under Experience: keep Enhanced separate (the
  default) or share the Classic save. Switching copies and deletes nothing.
- Circuit **Lapping Bonus** now matches the original executable: skips
  retired/disconnected opponents without latching `pair_max`, tracks the
  180-tick timer and combo (pausing while inactive), plays positional sound
  `422` (and corrects event-1 Attack Bonus to silent in `FUN_0040eb50`), and
  draws the `DAT 237` (`Lapping Bonus!`) banner between False Start and Cash
  Bonus in single-view and split-screen Championship/Versus.
- In-race **vehicle indicator arrow** now uses the reconstructed 3D
  projection (`VehicleIndicator`) across all modes (Time Trial, Solo Fun,
  Versus, 1P Championship including surviving non-zero seat, split-screen,
  and LAN) with exact `0x3fc90fda` quarter turn, subject paint color,
  viewport-local bounds testing, 120 Hz alpha fading, and pre-HUD RGB565
  blending (replacing the old 2D rigid-rotation approximation).
- Shortcuts, laps and *Wrong Way* were checked against the original on every
  course and needed no change. Two rare cases around a destroyed car now match it
  too: in Time Trial a wreck still hits the wall it lies against, and a car
  lost off the road before its first line returns to the last piece of road.
- **Cars in the shade** of bridges and other structures are dark again with *Enhanced
  texture filtering*, as in the original. Some cars had also turned dark in sunlight.
- **Pressed buttons** look right in Enhanced: the bright border of the resting
  button no longer shows around a held `Ok`, `Quit` or arrow, or around the
  selected `Buy` or `Sell`. Existing sharper artwork stays valid.
- A held radio button keeps its bright art, as in the original game.
- The 0.3.0 launcher finds this version by itself. Your original files and
  Classic progress are kept.
- Update offers have a **What's new** button that opens the release page on
  GitHub, whose notes are now generated from the project history. Every
  version in the list, also the one in use, has a **Release notes** button, and
  **All release notes** opens the full history.
- **Two installations** on one computer no longer take each other's entry in the
  applications menu. Switched off, setup and Settings leave the entry of another
  installation alone. Switched on, they say which one it opens now. On Linux the
  entry also keeps its icon after updates.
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
