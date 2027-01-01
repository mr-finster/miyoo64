# San Francisco Rush: Extreme Racing for the Miyoo Mini

A native port of San Francisco Rush: Extreme Racing to the Miyoo Mini family, made by **static recompilation** of your own ROM:
the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the
Mini's ARM CPU. It runs on this repository's handheld layer (libultra's OS on coroutine threads, the software renderer,
the audio microcode in C, the Miyoo kit). No decompilation and no symbols of the game are used: the functions are found
in the ROM itself.

**0.1.0, a beta.** It was played on a Miyoo Mini and ran well. The rest was tested on a PC and in an emulator of the Mini's processor. Please
report what you find. What was seen working on the PC build of the same code and, where it says so, on the ARM program:

- one race on all six tracks and on the hidden seventh, whole races of three laps with the computer's cars, and the six backwards, mirrored and in
  heavy fog; practice; a circuit of several races; records, setup and the pause menu;
- the pictures, compared with the N64's at the same moment of a race on every track with an exact N64 renderer; the
  sound, measured against the N64's;
- the players and their records on the Controller Pak, kept over a restart; the save states;
- on the ARM program, the one in the zip: a whole race from the title through the menus to the place, the lap times and the name, the
  first minutes of all seven tracks (the same pictures as the PC build's), the port's menu, the auto save and RESUME GAME, and
  paced starts.

**No game data is included**, here or in the zip. The executable holds the game's code recompiled to ARM, but none of the
ROM's data or assets: the pictures, models, sounds and text are read from your ROM on the Miyoo, and the release checks
make sure that no 32-byte block of the ROM is in the zip. This repository holds no code generated from the ROM at all. You
need your own ROM.

## Your ROM

- **San Francisco Rush: Extreme Racing (USA)**, SHA-1 `cc62539cb30b180c3c7e0aa927786ed061d8d9ab` (8 MB, the .z64 byte order)
- .z64, .v64 or .n64. Other dumps, the European one among them, are refused; the screen says why.

## Controls

The keys are the game's own layout, one for each button; its CONTROLS screen (SETUP, or the pause) can still change it.

| Miyoo | On the road | In the menus | The N64's button on the road |
|---|---|---|---|
| D-pad | steer | move | stick |
| A | gas | OK | A |
| B | brake | back | B |
| X | view | C-up | L |
| Y | reverse | C-down | C-down |
| R1 | gear up | R | R |
| L1 | gear down | L | Z |
| R2 | gas, a second key | C-right | A |
| L2 | brake, a second key | C-left | B |
| SELECT | abort: gives up a stuck car and puts it back on the road | Z | C-up |
| START | pause | OK | START |
| MENU | the port's menu | the same | none: save states, controls, exit |

Laps, the number of cars, backward, mirror, fog, wind, difficulty and damage ("deaths") are in SETUP > OPTIONS; the music can be chosen in
SETUP > AUDIO. On SELECT CAR, left and right choose the car, up and down its
colours, and SELECT (the N64's Z) the automatic or the manual gearbox.

MENU > CONTROLS moves any of the keys to another button. The port's menu opens as MENU is let go, so MENU+POWER, the OS's
screenshot, takes the game's picture and not the menu's.

## Saves

The cartridge has no memory of its own: the game saves on a Controller Pak, and the port keeps one in the file
`data/controller_pak.mpk` (the usual format of the emulators). With JUST PLAY nothing is saved. CREATE PLAYER > CONTROLLER 1
makes a player on the pak (there is room for five); that player's records, settings and circuit are saved and
are there again at the next start. ENTER CODE and the circuit's codes are the game's own.

## Known issues

- Played for a short while on a Mini. The start of a race, with all cars and their smoke, is the heaviest moment and may drop below 30 pictures a second.
- A circuit of 24 races was not played to its end.
- One controller, so no game for two players. The Rumble Pak is not there either.
- Only the USA ROM: the replaced libultra calls are a list of its addresses.

## How it is made

- `tools/sfrushrecomp/analyze.py`: unpacks the packed part of the cartridge (the game, in the game's own LZSS)
  and finds the functions and jump tables of the two sections. `gen_syms.py` writes from them the symbols and
  configuration N64Recomp reads. libultra's functions (`sfrush_us_hle.txt`: threads, message queues, timers, PI/SI/VI/AI/SP)
  are renamed so that the runtime's own take their place.
- `hh/`: the runtime. The game's own hooks are in `hh_sfrush.c` (the Controller Pak as a file, test switches) and
  `hh_input.c` (the keys).

The zip has no text file (the packer lets only the game's own files in). What a player needs from here is in the program: MENU >
CONTROLS lists the keys, the first start ends on a page with SELECT, the players and the credits, and `data/console.log`
starts with the credits and the licence.

## Building

With Python 3.11 or later, git, cmake, a C++ compiler and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit -> <dir>/gen
    make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc BUILD_DIR=build/pc       # headless 32-bit x86, for tests
    make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=miyoo BUILD_DIR=build/miyoo # needs /opt/miyoomini-toolchain

The C in `<dir>/gen` is made from the ROM: it stays in the build tree and is never committed or shipped (keep `<dir>` out
of this repository).

## Credits

- The port is built on yughias' Cruis'n USA port ([cruisn-usa](../cruisn-usa/)) and the runtime shared by this
  repository's recompiled games, by way of [Rush 2](../rush-2/), the next game of the same engine.
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The renderer comes from the Super Mario 64 PC port's Fast3D.

## Licence

This project's own code (`hh/`, `miyoo/`, `tools/`) is MIT, as the rest of this repository ([LICENSE](../LICENSE)).
Third-party files in it keep their own notices and terms (the libultra headers in `hh/include/ultra`, the clipping code
from the Irrlicht Engine in `hh/gfx/gfx_pc.c`).

San Francisco Rush is its owners'. This is an unofficial port, not connected to Midway, Atari Games, Nintendo or Miyoo.
