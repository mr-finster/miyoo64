# Star Wars Episode I: Racer on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). It uses a software renderer and has save states. **There is no
game data in it.** It reads the game's data from your own USA ROM.

**Status:** 0.1.0, a beta ([README.md](README.md)).

## How it plays

- **Screen:** the game draws its picture, 304x224, inside a black frame that a TV hid. The Mini shows the picture without the
  frame, over the whole panel, in its own shape: 640x480, or 752x560 on the Mini v4 and the Mini Flip. Only the films before a race and
  at the start have black bars above and below, as on the N64.
- **Speed:** the game runs at 30 frames a second and is shown at 60 pictures a second where there is time for it: each frame is then drawn
  twice, first with everything halfway from the one before. That is when the field is spread out; where many pods are near it holds 30.
  In a race we measured on a Mini it was 60 for about 62 % of the time. `fps=30` turns it off (below). The game measures how long each
  picture took and moves by it, so where the drawing takes longer the pods and the clock keep their speed. The PERF lines of
  `console.log` have the rate, the TWO lines how many frames had two pictures.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first
  ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE and LOAD STATE (nine slots and the auto save), CONTROLS
  and EXIT GAME. EXIT GAME shows SAVING... PLEASE WAIT while it writes. The menu opens as MENU is let go; MENU+POWER (the
  OS's screenshot) does not open it.
- **Saves:** the game saves by itself (four players, their money and parts, the records); the port keeps the cartridge's memory as the
  file `data/eeprom.bin`. Save states are separate and only load in the build that made them.

## Install

1. Unzip `Racer-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/Racer/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Star Wars Episode I:
   Racer (USA)**, SHA-1 `3542d5597c8a56ea8f5c63bceae97a24c4c08d58` (the .z64 byte order), 32 MB. Any byte order works.
3. Start **Episode I Racer**. The first start finds and checks the ROM, once, with a bar on the screen, and ends on a short page with the
   most useful keys; any button closes it.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/Racer/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Episode I Racer.port`, `Roms/PORTS/Imgs/Episode I Racer.png` |
| MinUI, MyMinUI | the home screen | `Roms/Episode I Racer (RACER)/`, `Emus/miyoomini/RACER.pak/` |
| Allium | Apps | `Apps/Episode I Racer.pak/` |

Everything the game writes stays in `App/Racer/data/`: the ROM copy, the game's saves (`eeprom.bin`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last session
(its first line names the build; its PERF lines have the frame rate) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/Racer/data/debug.cfg`, one `RACER_NAME=value` per line (or in `launch.sh`). A short name without `RACER_`, as in `fps=30`, does the same:

| Setting | Default | What |
|---|---|---|
| `RACER_BILINEAR` | 1 | smooth (bilinear) textures, as on the N64; `0`: sharp ones |
| `RACER_MIPS` | 1 | smaller textures in the distance, on what the N64 draws so; `0`: only the full ones, which flicker there |
| `fps=30` | | 30 pictures a second, as on the N64; without it 60, when there is time for them. The game, its clock and its sound are the same |
| `RACER_STEP` | 2 | refreshes of the screen for a picture, at least; `1`: up to 60 frames of the game itself a second where there is time, uneven where there is not (to try) |
| `RACER_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `RACER_OUTFREQ` | 48000 | the sound's output rate in Hz |
| `RACER_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

[README.md](README.md#credits). Star Wars Episode I: Racer belongs to its rights holders; this project ships none of its data and is
not connected to them or to Miyoo.
