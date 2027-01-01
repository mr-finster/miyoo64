# San Francisco Rush on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). It uses a software renderer and has save states. **There is no
game data in it.** It reads the game's data from your own USA ROM.

**Status:** 0.1.0, a first version to try: it was built and tested on a PC and in an emulator of the Mini's processor, not on a Mini yet ([README.md](README.md)).

## How it plays

- **Screen:** the game draws its picture, 296x220, inside a black frame that a TV hid. The Mini shows the picture without the
  frame, over the whole panel, in its own shape: 640x480, or 752x560 on the Mini v4 and the Mini Flip.
- **Speed:** up to 30 pictures a second, the N64's rate. Where the drawing takes longer the game goes down to an even 20 and keeps its
  speed: the clock and the cars run on time. By a model of the Mini's two cores all seven tracks stay within 30. The PERF lines of
  `console.log` have the rate and the track.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first
  ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE and LOAD STATE (nine slots and the auto save), CONTROLS
  and EXIT GAME. EXIT GAME shows SAVING... PLEASE WAIT while it writes. The menu opens as MENU is let go; MENU+POWER (the
  OS's screenshot) does not open it.
- **Saves:** the game saves to a Controller Pak; the port keeps one as the file `data/controller_pak.mpk`. Make a player with
  CREATE PLAYER > CONTROLLER 1: JUST PLAY saves nothing. Save states are separate and only load in the build that made them.

## Install

1. Unzip `SFRush-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/SFRush/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **San Francisco Rush: Extreme
   Racing (USA)**, SHA-1 `cc62539cb30b180c3c7e0aa927786ed061d8d9ab` (the .z64 byte order), 8 MB. Any byte order works.
3. Start **San Francisco Rush**. The first start finds and checks the ROM, once, with a bar on the screen, and ends on a short page with the
   most useful keys; any button closes it.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/SFRush/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/San Francisco Rush.port`, `Roms/PORTS/Imgs/San Francisco Rush.png` |
| MinUI, MyMinUI | the home screen | `Roms/San Francisco Rush (SFRUSH)/`, `Emus/miyoomini/SFRUSH.pak/` |
| Allium | Apps | `Apps/San Francisco Rush.pak/` |

Everything the game writes stays in `App/SFRush/data/`: the ROM copy, the game's saves (`controller_pak.mpk`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last session
(its first line names the build; its PERF lines have the frame rate) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/SFRush/data/debug.cfg`, one `SFRUSH_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `SFRUSH_BILINEAR` | 1 | smooth (bilinear) textures, as on the N64; `0`: sharp ones |
| `SFRUSH_MIPS` | 1 | smaller textures in the distance, on what the N64 draws so: the game's own, and averages of the full texture for the sizes the game has none of; `0`: only the full ones, which flicker there |
| `SFRUSH_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `SFRUSH_OUTFREQ` | 48000 | the sound's output rate in Hz |
| `SFRUSH_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

[README.md](README.md#credits). San Francisco Rush belongs to its rights holders; this project ships none of its data and is
not connected to them or to Miyoo.
