# Star Wars Episode I: Racer for the Miyoo Mini

A native port of Star Wars Episode I: Racer to the Miyoo Mini family, made by **static recompilation** of your own ROM:
the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the
Mini's ARM CPU. It runs on this repository's handheld layer (libultra's OS on coroutine threads, the software renderer,
the audio microcode in C, the Miyoo kit). No decompilation and no symbols of the game are used: the functions are found
in the ROM itself.

**0.1.0, a beta.** It was played for a few minutes on a Miyoo Mini: a race, at 60 pictures a second when the field is spread out (about 62 % of
that race) and at 30 otherwise. The rest was tested on a PC and in an emulator of the Mini's processor. Please report what you find. What was seen working on the PC build of the same code and, where it says so, on the ARM program:

- power-on, the films, the title and all menus; a tournament race with its results, winnings and the next course; Watto's shop (a part
  bought), the junkyard, the pit droids, the hangar; Time Attack; Free Play on all 25 tracks, four of them for five and a half minutes each, two to the finish;
- the pictures, compared with the N64's at the same moments of a race on nine tracks with an exact N64 renderer; the sound of the
  intro, the menus and a race, measured against the N64's;
- on the ARM program: the first minute of races on several tracks (the PC build's pictures but for a few pixels), the port's menu with
  save states, CONTROLS, EXIT GAME and RESUME GAME, MENU+POWER, both screen sizes, and the starts of the released program.

**No game data is included**, here or in the zip. The executable holds the game's code recompiled to ARM, but none of the
ROM's data or assets: the pictures, models, sounds and text are read from your ROM on the Miyoo, and the release checks
make sure that no 32-byte block of the ROM is in the zip. This repository holds no code generated from the ROM at all. You
need your own ROM.

## Your ROM

- **Star Wars Episode I: Racer (USA)**, SHA-1 `3542d5597c8a56ea8f5c63bceae97a24c4c08d58` (32 MB, the .z64 byte order)
- .z64, .v64 or .n64. Other dumps, the European and the Japanese one among them, are refused; the screen says why.

## Controls

The game's own default layout, one key for each button.

| Miyoo | In a race | In the menus | The N64's button |
|---|---|---|---|
| D-pad | steer, nose down (up) and up (down) | move | stick |
| A | throttle, and boost (below) | OK | A |
| B | air brake | back | B |
| L1 | slide | | Z |
| R1 | repair the engines (it slows you down) | | R |
| X / Y | the view / look back | | C-up / C-down |
| L2 / R2 | roll left / right | | C-left / C-right |
| SELECT | | | L |
| START | pause | OK | START |
| MENU | the port's menu | the same | none: save states, controls, exit |

Boost: hold UP at full speed until the light at the speed turns green, then let go of A and press it again. The engines get
hot while you boost: let go before they burn.

MENU > CONTROLS moves any of the keys to another button. The port's menu opens as MENU is let go, so MENU+POWER, the OS's
screenshot, takes the game's picture and not the menu's.

## Saves

The game saves to the cartridge (four players and the records), and the port keeps that in `data/eeprom.bin`. PRACTICE saves nothing. Save states
are separate.

## Known issues

- The long races and the busiest tracks were not tried on a Mini yet. 60 pictures a second hold when the field is spread out. At the start,
  with many pods near, there is no time for two pictures a frame, and it is 30. `fps=30` in [`debug.cfg`](README_MIYOO.md#settings): always 30.
- Snow and rain near the eye, the dots on the map and moving textures still change 30 times a second.
- One controller, so no race for two players: the game does not offer one. No Rumble Pak.
- The game runs as on an N64 without the Expansion Pak: the other pods have fewer parts, and OPTIONS > RESOLUTION stays at LO-RES.
- Edges are harder than on the N64, whose picture output softens them; only the cables of a pod are drawn soft.
- Only the USA ROM: the replaced libultra calls are a list of its addresses.

## How it is made

- `tools/racerrecomp/analyze.py`: finds the functions and the jump tables of the game's one section of code. `gen_syms.py`
  writes from them the symbols and the configuration N64Recomp reads. libultra's functions (`racer_us_hle.txt`: threads, message
  queues, timers, PI/SI/VI/AI/SP, EEPROM) are renamed so that the runtime's own take their place.
- `hh/`: the runtime. What this game needed: the combined matrix it loads itself, the texture axes that count from the next
  matrix on, thin cables drawn by how much of a pixel they cover (`gfx/`), the depth it reads for its lens flares
  (`hh_racer.c`), and the keys (`hh_input.c`).

The zip has no text file (the packer lets only the game's own files in). What a player needs from here is in the program: MENU >
CONTROLS lists the keys, the first start ends on a page with the boost, and `data/console.log` starts with the credits and the
licence.

## Building

With Python 3.11 or later, git, cmake, a C++ compiler and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit -> <dir>/gen
    make -C <dir> -f $PWD/hh/Makefile.handheld GEN=gen PLAT=pc BUILD_DIR=build/pc       # headless 32-bit x86, for tests
    make -C <dir> -f $PWD/hh/Makefile.handheld GEN=gen PLAT=miyoo BUILD_DIR=build/miyoo # needs /opt/miyoomini-toolchain
    tools/build_miyoo.sh <dir> [zip]    # the zip and the release checks

The C in `<dir>/gen` is made from the ROM: it stays in the build tree and is never committed or shipped (keep `<dir>` out
of this repository).

## Credits

- The port is built on yughias' Cruis'n USA port ([cruisn-usa](../cruisn-usa/)) and the runtime shared by this
  repository's recompiled games, by way of the [Rush 2](../rush-2/) port.
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The renderer comes from the Super Mario 64 PC port's Fast3D.

## Licence

This project's own code (`hh/`, `miyoo/`, `tools/`) is MIT, as the rest of this repository ([LICENSE](../LICENSE)).
Third-party files in it keep their own notices and terms (the libultra headers in `hh/include/ultra`, the clipping code
from the Irrlicht Engine in `hh/gfx/gfx_pc.c`).

Star Wars Episode I: Racer belongs to its rights holders. This is an unofficial port, not connected to Lucasfilm, Nintendo or
Miyoo.
