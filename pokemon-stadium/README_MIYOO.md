# Pokemon Stadium on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** a prototype; its menus and rental battles were played on a Mini v4. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** battles are the N64's 320x240 picture, scaled to the panel nearest-neighbour; the menus are 640x480, as on the
  N64. On a Mini v4 or Mini Flip it fills the panel's full height.
- **Speed:** the game's own rate is 30 frames a second. Battles and mini-games aim for 60 pictures: where there is time for it each
  frame is drawn twice, first with everything halfway from the one before, and where there is not it holds 30. The menus stay at 30
  (28 to 30 on a Mini v4). `fps=30` turns the second picture off (below). The TWO lines of `console.log` say how many frames had two.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves (the N64 cartridge's 128 KB Flash RAM) go to `data/flashram.fla`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `PokemonStadium-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/PokemonStadium/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Pokemon Stadium
   (USA) 1.0**, SHA-1 `ed7bef5a306f88c0a6e96b15e71fee2ef32058f3` (the .z64 byte order), 32 MB. Any byte order works.
3. Start **Pokemon Stadium**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/PokemonStadium/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/PokemonStadium/data/pks.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/PokemonStadium/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Pokemon Stadium.port`, `Roms/PORTS/Imgs/Pokemon Stadium.png` |
| MinUI, MyMinUI | the home screen | `Roms/Pokemon Stadium (PKS)/`, `Emus/miyoomini/PKS.pak/` |
| Allium | Apps | `Apps/Pokemon Stadium.pak/` |

Everything the game writes stays in `App/PokemonStadium/data/`: the ROM copy, the game's saves (its Flash RAM: `flashram.fla`),
the save states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last
session (its first line names the build, `SESSION pks Pokemon Stadium <version> version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/PokemonStadium/data/debug.cfg`, one `PKS_NAME=value` per line (or in `launch.sh`). A short name without `PKS_`, as in `fps=30`, does the same:

| Setting | Default | What |
|---|---|---|
| `fps=30` | | 30 pictures a second in battles and mini-games, as on the N64; without it 60, when there is time for them. The menus, the game, its clock and its sound are the same |
| `PKS_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `PKS_HIRES` | 2 | `1` draws the 640x480 menus at half size: quicker, the small text harder to read |
| `PKS_PANEL` | 1 | `0`: a picture goes up as soon as it is drawn, for more or fewer refreshes of the panel by turns. With `1` each one that is ready in time stays up for as many as the game gives it (two is an even 30, one is 60); it goes up at most one refresh (17 ms) later |
| `PKS_SOFTPEAK` | 1 | `0`: the loudest peaks (the announcer over the music) are cut flat, as on the N64, instead of rounded off |
| `PKS_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `PKS_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/pksrecomp`) is this project's
own. The renderer, the Miyoo kit and the save states come from this project's other ports and are shared with them. This
port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). Pokemon Stadium is Nintendo's, Creatures' and GAME FREAK's; this project
ships none of its data and is not connected to any rights holder or to Miyoo.
