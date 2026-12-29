# Doom 64 on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), built on
[DOOM64-RE](https://github.com/Erick194/DOOM64-RE). It uses a software renderer and has save states. **There is no game
data in it.** It makes the game's data from your own USA 1.0 ROM.

**Status:** version 1.0.1, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its N64 picture (320x240) and the Mini scales it to the panel, nearest-neighbour. On a Mini
  v4 or Mini Flip it fills the panel's full height.
- **Speed:** the game runs at the N64's pace, 30 steps a second. In play each step is drawn twice, the first time with everything halfway, so movement is up to 60 fps; a scene without room for that holds 30. The title's opening demo is the heaviest scene.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves (the N64's Controller Pak) go to `data/controller_pak.mpk`, and passwords work both
  ways with the cartridge's. Save states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `Doom64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/Doom64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Doom 64 (USA), version
   1.0**, SHA-1 `799a588d73da3fcce8031026a8187da92b91c817` (the .z64 byte order), 8 MB. Any byte order works.
3. Start **Doom 64**. The first start finds and checks the ROM and makes the game's data from it in `App/Doom64/data/`,
   once, with a bar on the screen.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/Doom64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Doom 64.port`, `Roms/PORTS/Imgs/Doom 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Doom 64 (D64)/`, `Emus/miyoomini/D64.pak/` |
| Allium | Apps | `Apps/Doom 64.pak/` |

Everything the game writes stays in `App/Doom64/data/`: its data from the ROM (`doom64.wad`, `.wmd`, `.wsd`, `.wdd`), the
Controller Pak (`controller_pak.mpk`), the Options (`options.sav`), the save states and the auto save, the button layout
from MENU > CONTROLS (`controls.cfg`), `console.log` from the last session (its first line names the build, `SESSION
doom64 Doom 64 1.0.0 version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves and options carry over. Save states and the auto save
belong to the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/Doom64/data/debug.cfg`, one `D64_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `D64_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `D64_SMOOTH` | 1 | In-between pictures in play: the view, the monsters, shots, lifts, doors and the weapon halfway between two of the game's steps. `0`: one picture a step, 30 fps |
| `D64_PANEL` | 1 | `0`: a picture goes up as soon as it is drawn, for 1, 2 or 3 refreshes of the panel by turns. With `1` each one that is ready in time stays up for as many as the game gives it (one is 60 pictures a second, two an even 30); it goes up at most one refresh (17 ms) later |
| `D64_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `D64_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game code is [DOOM64-RE](https://github.com/Erick194/DOOM64-RE) (Erick194 and contributors, GPL-3.0); `decomp.patch`
is this port's change to it. This folder is GPL-3.0 as well ([LICENSE](LICENSE), [README.md](README.md#licence)). The
renderer, the Miyoo kit and the save states come from this project's other ports.
