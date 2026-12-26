# Enter the Matrix: Recompiled 0.1.0-alpha

The first download: the PC version of Enter the Matrix as a native Linux game, with Vulkan graphics, widescreen,
controller support and an uncapped frame rate. You need your own copy of the game; nothing of it is in this download.

**It is generally untested.** Only the first levels have been played by a person, and nobody has finished the game
on it. The driving and hovercraft levels have had short scripted runs only.

## Setting it up
Make the AppImage executable and run it. Show it your copy, the folder or a .zip: it checks the files and builds the
game on your computer, once. That takes about 5 to 20 minutes and 5 GB of free space (3.5 GB stay in use). It needs a
graphics driver with Vulkan 1.3 and Linux from 2020 or later. On a Steam Deck, run it in Desktop Mode, choose "Add it to
the applications menu", then add that entry to Steam. There is no Windows download yet.

## Which copy of the game works
**This port was made from the 2004 repack of the game, a fan's repackaging of the 2004 re-release, and that is the copy it
is tested with.** Its Matrix.exe is version 1.2, by the repack's own readme, and has no copy protection. The fan-made
add-ons in the repack (widescreen fix, graphics, sound and controller wrappers) are not used: this port has its own.

Setup accepts only that exact Matrix.exe. It has not been compared with one from an original disc, so a copy installed
from a disc may be refused, and an unpatched 2003 copy will be. If yours is refused, a report with the code setup shows and the
edition you have would help a lot.

No game files are provided or linked here.

## What to test
- Playing on from the start, as Ghost and as Niobe: how far you get, and what goes wrong.
- The driving and hovercraft levels.
- Your graphics card, and the two renderers (Options, "Renderer": DXVK or the project's own Vulkan one).
- Your controller, including plugging one in while playing.

## Known gaps
- Starting "17.2 Elevator Escape" from Level Select crashes.
- With the HUD in the corners, tips can split on wide screens.
- Driving and the hovercraft run at 30 frames a second, as in the original.
- With the frame rate uncapped, cut scenes drew only about 50 frames a second on the one NVIDIA laptop card tried.

Settings are in the game's own Options menu. Saves, settings and last-run.log are in ~/.local/share/etm-native; to
remove the game, delete that folder and the applications-menu entry. Reports go to the issues page, with last-run.log.
Please never attach game files.
