# Wave Race 64 on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 1.0.0, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the N64's picture is wider than a TV's shape, inside a black frame. The Mini draws the same picture at the same scale with a
  little more of the sky above and the water below, so it fills the whole panel and nothing is stretched.
- **Speed:** races at 30 pictures a second, or an even 20 where 30 do not fit (MENU > FRAME RATE; the choice is kept). The game's own
  pace is the N64's at both.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, FRAME RATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own records go to `data/eeprom.bin`, and what it writes to the Controller Pak goes to `data/controller_pak.mpk`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `WaveRace64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/WaveRace64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Wave Race 64 (USA)**,
   the first version (rev 0, not 1.1), SHA-1 `887ab588c2ecc64c52fb2065f06b0a1ee4af13dc` (the .z64 byte order), 8 MB. Any
   byte order works.
3. Start **Wave Race 64**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/WaveRace64/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/WaveRace64/data/wr64.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/WaveRace64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Wave Race 64.port`, `Roms/PORTS/Imgs/Wave Race 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Wave Race 64 (WR64)/`, `Emus/miyoomini/WR64.pak/` |
| Allium | Apps | `Apps/Wave Race 64.pak/` |

Everything the game writes stays in `App/WaveRace64/data/`: the ROM copy, the game's saves (`eeprom.bin`,
`controller_pak.mpk`), the save states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), the
choice from MENU > FRAME RATE (`framerate.cfg`), `console.log` from the last session (its first line names the build,
`SESSION wr64 Wave Race 64 1.0.0 version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/WaveRace64/data/debug.cfg`, one `WR64_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `WR64_TALLVIEW` | 1 | `0`: the N64's own part of the picture, stretched to fill the panel as in 1.0.0; with `WR64_FILL=0` too, in its black frame |
| `WR64_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `WR64_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `WR64_PANEL` | 1 | `0` shows each picture as soon as it is ready, not at its own refresh of the panel |
| `WR64_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/wr64recomp`) is this project's
own. The renderer, the Miyoo kit and the save states come from this project's other ports and are shared with them. This
port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). Wave Race 64 belongs to its rights holders; this project
ships none of its data and is not connected to any rights holder or to Miyoo.
