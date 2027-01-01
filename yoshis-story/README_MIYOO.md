# Yoshi's Story on the Miyoo Mini

This guide covers the USA release. See [Europe, revision 0](README_PAL.md) for the separate PAL development build.

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 1.0.1, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game leaves a thin black edge around its picture that a TV hid. The Mini shows the picture without it, over the
  whole panel.
- **Speed:** the levels run at 60 pictures a second, as on the N64, the storybook and the menus at 30. Where 60 do not
  fit, the game shows an even 30, or an even 20 in the heaviest places, and keeps its pace. MENU > FRAME RATE 30 keeps
  the levels at 30 or below; the choice is kept.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, FRAME RATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves go to `data/eeprom.bin`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `YoshiStory-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/YoshisStory/` as `rom.z64`, or in `Roms/N64/` under any name. It must be
   **Yoshi's Story (USA)**, SHA-1 `b13072fef6c6df48c07d8822c01e5bc59036f6da` (the .z64 byte order), 16 MB. Any byte order works.
3. Start **Yoshi's Story**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/YoshisStory/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/YoshisStory/data/ys.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/YoshisStory/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Yoshi's Story.port`, `Roms/PORTS/Imgs/Yoshi's Story.png` |
| MinUI, MyMinUI | the home screen | `Roms/Yoshi's Story (YS)/`, `Emus/miyoomini/YS.pak/` |
| Allium | Apps | `Apps/Yoshi's Story.pak/` |

Everything the game writes stays in `App/YoshisStory/data/`: the ROM copy, the game's saves (`eeprom.bin`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), the choice from MENU > FRAME RATE
(`framerate.cfg`), `console.log` from the last session (its first line names the build, `SESSION ys Yoshi Story 1.0.1
version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/YoshisStory/data/debug.cfg`, one `YS_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `YS_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `YS_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `YS_PANEL` | 1 | `0` shows each picture as soon as it is ready, not at its own refresh of the panel |
| `YS_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/ysrecomp`) is this project's
own. The renderer, the Miyoo kit and the save states come from this project's other ports and are shared with them. This
port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). Yoshi's Story belongs to its rights holders; this project
ships none of its data and is not connected to any rights holder or to Miyoo.
