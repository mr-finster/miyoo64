# Wave Race 64 for the Miyoo Mini

A native port of Wave Race 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) here is and as the PC recompilations such as Zelda
64: Recompiled are: the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT)
and compiled for the Mini's ARM CPU. It runs on this repository's handheld layer.

**No decompilation is used.** The game's functions are found by our own analysis of the ROM (`tools/wr64recomp`), and the
libultra calls the runtime replaces were identified by us from the code's call graph and hardware accesses.

**Version 1.0.0, a beta:** the championship, time trials, two players' screens, the stunt mode and all eight courses, the options, the game's
own saves and save states. **Races are drawn at 30 pictures a second** where the N64 draws 20: the game itself keeps its
own 20 steps a second, and the pictures between two steps are worked out from both (MENU > FRAME RATE 20 gives the
original's). The pictures were compared against an exact N64 renderer (angrylion) on all eight courses. Test builds were
played on a Miyoo Mini. Please report what you find.

**No game data is included**, here or in the zip. As with the PC recompilations, the executable holds the game's code
recompiled to ARM, but none of the ROM's data or assets: the pictures, sounds, text and tables are read from your ROM on
the Miyoo, and the release gates check that no 32-byte block of the ROM is in the zip. This repository holds no code
generated from the ROM at all. You need your own ROM.

Download `WaveRace64-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Wave Race 64 (USA)** (the first version, rev 0)
- SHA-1 `887ab588c2ecc64c52fb2065f06b0a1ee4af13dc` (8 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/WaveRace64/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused, the later USA version (1.1) too; the screen says why.
- The first start checks the ROM. A ROM that is not `App/WaveRace64/rom.z64` is copied, in the N64's own byte order, to
  `App/WaveRace64/data/wr64.z64` (8 MB). The game reads its data from that copy, or from `rom.z64`, while it runs, so
  keep that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | Stick | Steer, lean, menus |
| A | A | Accelerate, OK |
| B | B | Crouch, back |
| R1 | R | Tight turn |
| L1 | Z | Accelerate (as A) |
| X | C-up | Near view |
| Y | C-down | Far view |
| L2, R2 | C-left, C-right | Camera tilt on and off |
| SELECT | L | Not used |
| START | START | Pause, OK |
| MENU | | Game menu: resume, save state, load state, frame rate, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- In the busiest scenes 30 pictures a second do not fit on the Mini. The game then goes to an even 20, as on the N64, until
  they fit again.
- The second player needs a second controller, which the Mini does not have.
- Only the USA ROM of the first version (rev 0): the replaced libultra calls are a list of its addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/wr64recomp/analyze.py`, `overlays.py`, `gen_syms.py`: our own analysis of the ROM. The boot code, the main
  segment, the second static segment and the 19 code overlays; functions by recursive descent from the entry points along calls, branches and
  jump tables, then a sweep of the gaps. The result is a symbols file for N64Recomp.
- `tools/wr64recomp/wr64_us_hle.txt`: the libultra functions the runtime replaces with its own, by address, as we
  identified them.
- `tools/wr64recomp/run_recomp.sh`: N64Recomp on that; the few functions it cannot translate (COP0, TLB) become stubs
  that stop with a message if the game ever calls one.
- `hh/`: the runtime. `hh_recomp.c` (the function lookup, the replaced libultra calls, the threads' MIPS contexts),
  `hh_ovl.c` (which overlay is loaded where), `hh_wr64.c` (this game's hooks), `wr64_interp.h` (the pictures between two steps), the renderer
  (`gfx/`), the classic audio microcode in C (`audio/`) and the Miyoo kit (`kit/`).

`hh/` is the runtime of the Quest 64, Mega Man 64 and Mario Party 3 folders too, with this game's own parts behind
`WR64`; each folder has its copy, so it builds on its own.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3, git, cmake and a C++
compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit + our analysis -> <dir>/gen
    tools/build_miyoo.sh <dir>          # WaveRace64-miyoo.zip + the release gates

`tools/setup.sh` clones N64Recomp at commit `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` into `<dir>`, builds it, checks
the ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree
and is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version (the first line `console.log` writes, `SESSION wr64 Wave Race 64 <version> version
<commit>`) and runs the release gates: the version line is in the executable; a leak scan of every shipped file against
the ROM and every compressed stream in it inflated, in the N64's byte order and the Mini's (no 32-byte block at all, in
any file); no host paths or authoring metadata; no co-author lines in the commit history; and exactly the files
`miyoo/game.json` lists (no ROM, no data).

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for tests,
`<dir>/build/hh-pc/waverace64`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer comes from this repository's Dr. Mario 64, Pilotwings 64, Banjo-Kazooie and GoldenEye 007 ports,
  and the renderer from the Super Mario 64 PC port's Fast3D.
- yughias, whose fix for their own port of Kirby 64 ([pull request 72](https://github.com/mr-finster/miyoo64/pull/72))
  also takes away the specks along the horizon in this game.

Wave Race 64 belongs to its rights holders. This is an unofficial port, not
connected to any rights holder or to Miyoo.
