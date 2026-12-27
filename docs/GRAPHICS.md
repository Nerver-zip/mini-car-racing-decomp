---
title: "Sharper and wider pictures in Enhanced"
summary: "Player guide to high resolution rendering, widescreen, enhanced artwork and texture filtering: choices, artwork files, commands and problems."
category: guide
status: current
tags:
  - launcher
  - enhanced
  - rendering
  - textures
---

# Sharper and wider pictures in Enhanced

Enhanced can use every pixel of your screen, fill a wide screen and show
sharper artwork. **Classic always keeps the original 640x480 picture.** None of
these settings changes how cars drive, how opponents think, or what counts in a
race or a save.

Open **Experience > Graphics and artwork** in the [launcher](LAUNCHER.md). The button is part of
**Enhanced graphics**, the main switch for everything here.

## Choosing a look

| Look | What you see |
| --- | --- |
| **Original look** | The original picture and artwork, with your other Enhanced features. The same as **Enhanced graphics** off |
| **Sharp** | Every pixel of your screen, wide on a wide screen, original artwork |
| **Full** (default) | The same with enhanced artwork, where it has been made |

Or switch the four features one by one. They work in every combination.

- **High resolution rendering** draws cars, text and menus at the size of your
  window or screen. Off, the picture is drawn on original pixels and enlarged.
- **Widescreen** shows more of the course to the left and right, up to
  1140x480 original pixels, a little wider than 21:9. The race display moves to
  the edges. Menus keep their shape and stay in the middle; a soft, dark copy
  of the screen fills the sides. Opponents, weapons and items act as they do in
  Classic, however much of the course you see.
- **Enhanced textures** uses the artwork described below. Whatever has not been
  made yet appears in its original form.
- **Enhanced texture filtering** keeps artwork smooth when it is enlarged and
  steady when it is seen at an angle.

On the **Picture** page, choose **On the whole monitor**, or a
window size. Wide sizes such as 1920x1080 fill the window with **Widescreen**
on; otherwise there are bars at the sides.

## Making the enhanced artwork

The artwork of the original game is not part of the download. Your computer makes it from your own
game files, without internet. It stays on this computer. The original files are
only read.

1. On the **Graphics** page, choose what to make. Start with **Race graphics**,
   **Menus and garage** and the cars; they are small. Courses take most of the
   time and space. The page shows the free space and what each group needs.
2. Select **Make** beside a group, or **Make all artwork**. The page shows the progress and the time left.
3. Play whenever you like. Making pauses while the game runs and continues
   afterwards. New artwork appears the next time you start the game.

**Stop making artwork** keeps everything finished so far. The next start
continues with the next picture, also after a crash or power loss.
**Show before and after** compares both versions of some pictures.

- **Size.** *Standard (2x)* suits Full HD. *Large (4x)* looks a little finer on
  4K screens and takes four times the space.
- **Made with.** The launcher uses the graphics card if it can do the work and
  the processor otherwise. Both make the same kind of artwork; the processor
  takes longer. All of it at 2x takes about an hour on a GeForce GTX 1060 and
  about three and a half on a laptop's Intel Iris Xe.
- **Removing** artwork frees its space. The game then shows the original
  artwork and you can make it again at any time.

## Off the Road in high definition

The tracks of [Off the Road](EXPERIMENTAL-LEAGUE.md) are this project's own, so nothing has to be enlarged:
every scene was drawn a second time with four pixels for one. These pictures are a download. Under
**Off the Road in high definition** on the **Graphics** page, select **Download**; the button names the
size. They appear with **Enhanced textures** switched on, at 2x also when you
chose *Large (4x)*. Without them the tracks show their normal picture. Cars and the race display in these
races are the original's and use the artwork that your computer makes.

**Remove these pictures** frees the space again.

## Files

Artwork lies in `enhanced-art` in your user folder: `%APPDATA%\mini-car-racing`
on Windows, `$XDG_DATA_HOME/mini-car-racing` (normally
`~/.local/share/mini-car-racing`) on Linux. Each file belongs to one entry of
the original archive and names the entry, the recipe and the size it was made
for. A file that is damaged, or made from other game data or by an older
recipe, is not used: the original artwork appears and the launcher offers to
make it again. While you choose a world or open the Championship menu, the game
already reads the files of the race that comes next, so that it starts sooner
from a hard disk. Please do not share these files. They are derived from the
original game, which is not free to copy.

## Without the launcher

```text
mini-car-racing --experience enhanced --display-mode borderless
mini-car-racing --art status
mini-car-racing --art make --art-groups race,menus,cars
mini-car-racing --art remove --art-groups courses
mini-car-racing --art device
```

`--art-scale 2|4` selects the size and `--art-backend auto|graphics|processor`
where the work is done. Ctrl+C stops safely. The feature switches are stored in
`enhancements.json` in the user folder.

## If something is wrong

- **The picture still looks like the original.** Check that **Enhanced** is
  selected and that **High resolution rendering** is on. The game log says why
  if it had to use the Classic picture, for example without OpenGL 3.3.
- **Some places are less sharp.** Their artwork has not been made yet, or a
  course is still loading.
- **Making artwork uses the processor** although there is a graphics card. The
  page names the reason. Updating the graphics driver often helps.
- **The game is slow.** Choose a smaller window, or turn off
  **Enhanced texture filtering** first.
