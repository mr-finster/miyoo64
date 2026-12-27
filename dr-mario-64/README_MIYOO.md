# Dr. Mario 64 on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 1.0.2, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its 320x240 N64 picture and the Mini scales it to the panel, nearest-neighbour (the
  game's sprites are drawn 1:1, so it stays sharp). On a Mini v4 or Mini Flip it fills the panel's full height. It is
  turned 180 degrees, as the panel is mounted.
- **Speed:** the game runs at the N64's pace (its frames come from the same 60 Hz retrace count). Play runs at 60
  fps; the title and the menus may drop to 30 on the Mini, without losing button presses.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME.
- **Saves:** the game's own saves (the N64 cartridge's EEPROM: settings and records) go to `data/eeprom.bin`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `DrMario64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/DrMario64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Dr. Mario 64
   (USA)**, SHA-1 `a130d3622ce40e0158db2da4247101f6e92206fc` (the .z64 byte order), 4 MB. Any byte order works.
3. Start **Dr. Mario 64**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/DrMario64/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/DrMario64/data/drm.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/DrMario64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Dr. Mario 64.port`, `Roms/PORTS/Imgs/Dr. Mario 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Dr. Mario 64 (DRM)/`, `Emus/miyoomini/DRM.pak/` |
| Allium | Apps | `Apps/Dr. Mario 64.pak/` |

Everything the game writes stays in `App/DrMario64/data/`: the ROM copy, the game's saves (`eeprom.bin`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last
session (its first line names the build, `SESSION drm Dr. Mario 64 1.0.2 version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/DrMario64/data/debug.cfg`, one `DRM_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `DRM_BILINEAR` | 0 | `1`: smooth (bilinear) texture filtering instead of sharp |
| `DRM_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `DRM_PANEL` | 1 | `0`: a picture goes up as soon as it is drawn, and a second time when the game has put the falling capsule in, which can hold the game to 30 pictures a second while one falls. With `1` it goes up once, whole, evenly up to 60 a second |
| `DRM_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `DRM_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/drmrecomp`) is this
project's own. The renderer, the Miyoo kit and the save states come from this project's GoldenEye 007, Banjo-Kazooie
and Pilotwings 64 ports and are shared with them. This port's own code is MIT, as the rest of the project
([LICENSE](../LICENSE)). Dr. Mario 64 belongs to Nintendo; this project ships none of its data and is not connected
to Nintendo, Newcom or Miyoo.
