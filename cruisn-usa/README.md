# Cruis'n USA for the Miyoo Mini

A native port of Cruis'n USA to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) is: the game's MIPS code is translated to C by
[N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the Mini's ARM CPU. It runs on this
repository's handheld layer (libultra's OS on coroutine threads, the software renderer, the audio microcode in C, the
Miyoo kit). No decompilation and no symbols of the game are used: the functions are found in the ROM itself.

**Version 1.0.0, a beta.** The version before it was played on a Mini v4 (Onion 4.3.1): menus and races at 30 pictures
a second, the game's own rate, with a single slower picture now and then, and no gap in the sound. On a PC build the
whole Cruise the USA was driven, the 14 races from Golden Gate Park to Washington DC, with the ending and the credits
(the car's speed and the clock were held by a test switch, so that every race was won). The intro and all 14 tracks
were compared against an exact N64 renderer. Please report what you find.

**No game data is included**, here or in the zip. The executable holds the game's code recompiled to ARM, but none of
the ROM's data or assets: the pictures, models, sounds and text are read from your ROM on the Miyoo, and the release
gates check that no 32-byte block of the ROM is in the zip. This repository holds no code generated from the ROM at
all. You need your own ROM.

## Your ROM

- **Cruis'n USA (USA) (Rev 2)**, also called V1.2
- SHA-1 `54a875ee0b482036fa401a6bc2b242699f0259f7` (8 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/CruisnUSA/` (as `rom.z64` it is used where it is), in `Roms/N64/`, or
  anywhere on the card down to two folders deep
- Other dumps, the first USA versions and the European one among them, are refused; the screen says why.
- The first start checks the ROM. Unless it is `App/CruisnUSA/rom.z64` in the .z64 byte order, a copy (8 MB) is kept in
  `App/CruisnUSA/data/`. The game reads its data from it while it runs.

## Controls

| Miyoo | On the road | In the menus |
|---|---|---|
| D-pad left / right | Steer: the stick, pushed over about an eighth of a second | Choose |
| A / R2 | Gas | A: OK |
| B / L2 | Brake, reverse | B: options |
| X | View | C-up |
| Y | Radio | C-down |
| R1 / L1 | Gear up / down (manual transmission) | R / L |
| SELECT | Change the display | Z |
| START | Pause | START |
| MENU | Game menu: resume, save state, load state, controls, exit | The same: resume, save state, load state, controls, exit |

- The pause and the results only take START. A also answers START in the pause.
- To delete a saved game, hold L2 and R2 on it (the N64's C-left and C-right).
- Leave the game's own CONTROLLER SETUP as it is: the keys above are made for its default layout.

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- In races a single picture can take longer than its thirtieth of a second (up to about 46 ms on a Mini v4).
- Only the USA V1.2 ROM: the replaced libultra calls are a list of its addresses.
- The two player race needs a second controller, which the Miyoo does not have.
- No Controller Pak: the game saves to its cartridge (six games), and the pak's list stays empty.
- The Hot Times go back to the game's own when it is started again: a saved game holds the tour, the unlocked races and
  the options, not the tables. A save state keeps them.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/cusarecomp/analyze.py`: finds the functions and the jump tables of the main code and of the four overlays,
  which share addresses. `gen_syms.py` writes from them the symbols and configuration N64Recomp reads.
  libultra's functions (`cusa_us_hle.txt`: threads, message queues, timers, PI/SI/VI/AI/SP, EEPROM) are renamed so that
  the runtime's own take their place, and seven loops in which the game waits for an interrupt or a thread give the host
  back.
- `hh/hh_recomp.c` follows the game's own loads and calls the function of the overlay that is in memory.
- `hh/`: the runtime, from the Kirby 64 port, itself from Dr. Mario 64's. What Cruis'n USA needed: the original Fast3D
  commands (gSPModifyVertex, light colours), pictures drawn to the depth buffer (`gfx/gfx_pc.c`), the classic audio
  microcode (`audio/hh_aspclassic.c`), the d-pad as a stick (`hh_input.c`) and the game's hooks (`hh_cusa.c`).

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3.11 or later, numpy, git,
cmake and a C++ compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit -> <dir>/gen
    tools/build_miyoo.sh <dir>          # CruisnUSA-miyoo.zip + the release gates

`tools/setup.sh` clones N64Recomp at the commit in [DECOMP_COMMIT](DECOMP_COMMIT) into `<dir>`, builds it, checks the
ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree and
is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version and runs the release gates, the same as Dr. Mario 64's: the version line, the leak
scan of every shipped file against the ROM, no host paths or authoring metadata, no co-author lines in the commit
history, and exactly the files `miyoo/game.json` lists.

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for
tests, `<dir>/build/hh-pc/cruisnusa`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer comes from this repository's Dr. Mario 64 port and the ports before it, by way of the Kirby 64 port,
  and the renderer from the Super Mario 64 PC port's Fast3D.

## Licence

This project's own code (`hh/`, `miyoo/`, `tools/`) is MIT, as the rest of this repository ([LICENSE](../LICENSE)).
Third-party files in it keep their own notices and terms (the libultra headers in `hh/include/ultra`, the clipping code
from the Irrlicht Engine in `hh/gfx/gfx_pc.c`).

Cruis'n USA is Nintendo's and Midway's. This is an unofficial port, not connected to Nintendo, Midway or Miyoo.
