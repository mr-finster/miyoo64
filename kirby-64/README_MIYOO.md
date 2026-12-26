# Kirby 64: The Crystal Shards on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). It uses a software renderer and has save states. **There is no
game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 0.0.5, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its 320x240 N64 picture and the Mini scales it to the panel. The black border the N64 game
  leaves around its picture (meant for a TV's edges) is cropped; `K64_FILL=0` shows it.
- **Speed:** the game runs at the N64's pace. On a Mini v4 play holds 30 fps, the game's own rate, and the story scenes
  run at 55 to 60.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first
  ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME.
- **Saves:** the game's own saves (the N64 cartridge's EEPROM) go to `data/eeprom.bin`. Save states are separate and
  only load in the build that made them.

## Install

1. Unzip `Kirby64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/Kirby64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Kirby 64 - The Crystal
   Shards (USA)**, SHA-1 `6cea2d46b929a3bb347b060a77fccc83526fb855` (the .z64 byte order), 32 MB. Any byte order works.
3. Start **Kirby 64**. The first start finds and checks the ROM, once, with a bar on the screen.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, the stock OS, spruce | Apps | `App/Kirby64/` |
| Onion, with its Ports Collection | Ports | `Roms/PORTS/Shortcuts/Kirby 64.port`, `Roms/PORTS/Imgs/Kirby 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Kirby 64 (K64)/`, `Emus/miyoomini/K64.pak/` |
| Allium | Apps | `Apps/Kirby 64.pak/` |

Everything the game writes stays in `App/Kirby64/data/`: the ROM copy, the game's saves (`eeprom.bin`), the save states
and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last session (its
first line names the build; its PERF lines have the frame rate) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/Kirby64/data/debug.cfg`, one `K64_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `K64_BILINEAR` | 0 | `1`: smooth (bilinear) texture filtering instead of sharp |
| `K64_FILL` | 1 | `0`: the N64's whole picture, with the game's black border |
| `K64_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `K64_OUTFREQ` | 48000 | the sound's output rate in Hz |
| `K64_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

[README.md](README.md#credits). Kirby 64 belongs to Nintendo and HAL Laboratory; this project ships none of its data and
is not connected to them or to Miyoo.
