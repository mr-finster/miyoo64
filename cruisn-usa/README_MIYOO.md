# Cruis'n USA on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). It uses a software renderer and has save states. **There is no
game data in it.** It reads the game's data from your own USA V1.2 ROM.

**Status:** version 1.0.0, a beta. A version before it was played on a Mini v4. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its 320x240 N64 picture and the Mini scales it to the panel.
- **Speed:** the game runs at the N64's pace, up to 30 pictures a second. On a Mini v4 the menus and the races ran at
  30, with a single slower picture now and then; the PERF lines of `console.log` have the rate. Each picture stays up
  for the same number of the screen's refreshes (the SHOWN lines).
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first
  ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves (the N64 cartridge's EEPROM) go to `data/eeprom.bin`. In LOAD CRUIS'N GAME go up from
  NO SAVE to a free line and press A: the tour and the unlocked races are then kept, and CRUISE THE USA offers to go on
  from the race you reached. Save states are separate and only load in the build that made them.

## Install

1. Unzip `CruisnUSA-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/CruisnUSA/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Cruis'n USA (USA)
   (Rev 2)**, also called V1.2, SHA-1 `54a875ee0b482036fa401a6bc2b242699f0259f7` (the .z64 byte order), 8 MB. Any byte
   order works.
3. Start **Cruis'n USA**. The first start finds and checks the ROM, once, with a bar on the screen.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/CruisnUSA/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Cruis'n USA.port`, `Roms/PORTS/Imgs/Cruis'n USA.png` |
| MinUI, MyMinUI | the home screen | `Roms/Cruis'n USA (CUSA)/`, `Emus/miyoomini/CUSA.pak/` |
| Allium | Apps | `Apps/Cruis'n USA.pak/` |

Everything the game writes stays in `App/CruisnUSA/data/`: the ROM copy, the game's saves (`eeprom.bin`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last session
(its first line names the build; its PERF lines have the frame rate) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/CruisnUSA/data/debug.cfg`, one `CUSA_NAME=value` per line (or in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `CUSA_BILINEAR` | 0 | `1`: smooth (bilinear) texture filtering, as on the N64, instead of sharp; slower |
| `CUSA_MIPS` | 0 | `1`: smaller textures of the port's own in the distance; calmer, but the road's lines blur together |
| `CUSA_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `CUSA_OUTFREQ` | 48000 | the sound's output rate in Hz |
| `CUSA_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

[README.md](README.md#credits). Cruis'n USA belongs to Nintendo and Midway; this project ships none of its data and is
not connected to them or to Miyoo.
