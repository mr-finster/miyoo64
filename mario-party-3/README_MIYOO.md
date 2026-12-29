# Mario Party 3 on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 1.0.1, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its 320x240 N64 picture and the Mini scales it to the panel, nearest-neighbour. On a Mini
  v4 or Mini Flip it fills the panel's full height.
- **Speed:** the game runs at the N64's own pace. All of it makes 30 frames a second, and the Mini shows 60 pictures: each
  frame is drawn twice, once with the camera and everything in it halfway from the frame before, and once as the game made
  it. Nothing is blended, so nothing ghosts. Moving textures and faces still change 30 times a second. When there isn't
  time for both pictures, the game goes back to an even 30 until there is: the busier minigames stay at 30. A single
  frame that takes too long only has one picture. The party
  boards' scrolling moves an even step at every refresh of the screen even then. `fps=30` turns the second drawing off
  (below).
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves (the N64 cartridge's EEPROM) go to `data/eeprom.bin`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `MarioParty3-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/MarioParty3/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Mario Party 3
   (USA)**, SHA-1 `6beb80ff822b96bcf85dcdb512e8b2b7969d8259` (the .z64 byte order), 32 MB. Any byte order works.
3. Start **Mario Party 3**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/MarioParty3/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/MarioParty3/data/mp3.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/MarioParty3/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Mario Party 3.port`, `Roms/PORTS/Imgs/Mario Party 3.png` |
| MinUI, MyMinUI | the home screen | `Roms/Mario Party 3 (MP3)/`, `Emus/miyoomini/MP3.pak/` |
| Allium | Apps | `Apps/Mario Party 3.pak/` |

Everything the game writes stays in `App/MarioParty3/data/`: the ROM copy, the game's saves (the cartridge's EEPROM: `eeprom.bin`),
the save states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last
session (its first line names the build, `SESSION mp3 Mario Party 3 1.0.1 version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/MarioParty3/data/debug.cfg`, one `name=value` per line (the `MP3_` ones also in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `fps=30` | | 30 pictures a second, as on the N64 (the party boards' scrolling stays even); without it 60, when there is time for them |
| `MP3_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `MP3_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `MP3_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/mp3recomp`) is this project's
own. The renderer, the Miyoo kit and the save states come from this project's other ports and are shared with them. This
port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). Mario Party 3 is Nintendo's; this project
ships none of its data and is not connected to any rights holder or to Miyoo.
