# Dr. Mario 64 for the Miyoo Mini

A native port of Dr. Mario 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, the way the PC recompilations such as Zelda 64: Recompiled are made: the game's MIPS
code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the Mini's ARM
CPU. It runs on this repository's handheld layer (libultra's OS on coroutine threads, the software renderer, the
classic audio microcode in C, the Miyoo kit).

**No decompilation is used.** The Dr. Mario 64 decompilation project asks not to be used for ports, and this port
uses none of it: the game's functions are found by our own analysis of the ROM (`tools/drmrecomp`), and the
libultra calls the runtime replaces were identified by us from the code's call graph and hardware accesses.

**Version 1.0.2, a beta:** the title, every single-player mode (Classic, Story, Vs. Computer, Flash, Marathon, Score
Attack) and the 4-player game with computer players, the game's saves and save states. The pictures were compared
against an N64 renderer (angrylion) and the sound against the game's real audio microcode, run in an emulator. It has
had little play on real devices yet. Please report what you find.

**No game data is included**, here or in the zip. As with the PC recompilations, the executable holds the game's code
recompiled to ARM, but none of the ROM's data or assets: the game's pictures, sounds, text and tables are read from
your ROM on the Miyoo, and the release gates check that no 32-byte block of the ROM is in the zip. This
repository holds no code generated from the ROM at all. You need your own ROM.

Download `DrMario64-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Dr. Mario 64 (USA)**
- SHA-1 `a130d3622ce40e0158db2da4247101f6e92206fc` (4 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/DrMario64/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM. A ROM that is not `App/DrMario64/rom.z64` is copied, in the N64's own byte order, to
  `App/DrMario64/data/drm.z64` (4 MB). The game reads its pictures, sounds and other data from that copy, or from
  `rom.z64`, while it runs, so keep that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | D-pad | Move the capsule, menus |
| SELECT (hold) | Stick | The d-pad as the stick |
| A | A | Rotate, OK |
| B | B | Rotate the other way, back |
| X / Y / R2 | C-up / C-down / C-right | Landing guide on and off |
| L1 / R1 | L / R | Marathon: bring the next viruses up at once. Against the computer, L1 held + A or B on the character select: a stronger computer. Ranking: turn the pages |
| L2 | Z | Story, on HARD: S-HARD on and off. Held with L, R and left at a game's end: the game's password |
| START | START | Pause |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- The title and the menus may run at 30 fps on the Mini (play runs at 60).
- 2P cannot be played: it needs a second controller, and the Mini is one controller (the game has no computer player
  there). The 4-player game takes computer players.
- Only the USA ROM: the replaced libultra calls are a list of its addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/drmrecomp/analyze.py`, `gen_syms.py`: our own analysis of the ROM. The boot code, and the main segment
  (which the game inflates from the ROM at boot); functions by recursive descent from the entry points along calls,
  branches and jump tables, then pointers to code and a sweep of the gaps. The result is a symbols file for
  N64Recomp and the code image it reads.
- `tools/drmrecomp/drm_us_hle.txt`: the libultra functions (threads, message queues, timers, PI/SI/VI/AI/SP, EEPROM)
  that the runtime replaces with its own, by address, as we identified them.
- `tools/drmrecomp/run_recomp.sh`: N64Recomp on that; the few libultra internals it cannot translate (COP0, TLB)
  become stubs that stop with a message if the game ever calls one (it never does in any mode played).
- `hh/`: the runtime. `hh_recomp.c` (the function lookup, the replaced libultra calls, the threads' MIPS contexts),
  `hh_drm.c` (the game's pad read in C, so presses are not lost or doubled below 60 fps), the renderer (`gfx/`), the
  audio microcode (`audio/`) and the Miyoo kit (`kit/`).

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3, git, cmake and a C++
compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit + our analysis -> <dir>/gen
    tools/build_miyoo.sh <dir>          # DrMario64-miyoo.zip + the release gates

`tools/setup.sh` clones N64Recomp at commit `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` into `<dir>`, builds it,
checks the ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the
build tree and is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds
with this repository's commit as the version (the first line `console.log` writes, `SESSION drm Dr. Mario 64
<version> version <commit>`) and runs the release gates: the version line is in the executable; a leak scan of every
shipped file against the ROM and every compressed stream in it inflated, in the N64's byte order and the Mini's (no
32-byte block at all, in any file); no host paths or authoring metadata; no co-author lines in the commit history;
and exactly the files `miyoo/game.json` lists (no ROM, no data).

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for
tests, `<dir>/build/hh-pc/drmario64`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer (libultra's OS on coroutine threads, the renderer, the Miyoo kit) comes from this repository's
  Pilotwings 64, Banjo-Kazooie and GoldenEye 007 ports, and the renderer from the Super Mario 64 PC port's Fast3D.

Dr. Mario 64 is Nintendo's. This is an unofficial port, not connected to Nintendo, Newcom or Miyoo.
