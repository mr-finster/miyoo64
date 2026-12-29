# Quest 64 for the Miyoo Mini

A native port of Quest 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) here is and as the PC recompilations such as Zelda
64: Recompiled are: the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT)
and compiled for the Mini's ARM CPU. It runs on this repository's handheld layer.

**No decompilation is used.** The game's functions are found by our own analysis of the ROM (`tools/q64recomp`), and the
libultra calls the runtime replaces were identified by us from the code's call graph and hardware accesses.

**Version 1.0.1, a beta:** the towns and fields, battles, the four spell types, the START menu, inn saves on the
game's own Controller Pak, and save states. The pictures were compared against an exact N64 renderer (angrylion): a
tour of the game's maps (most opened directly, not by playing up to them), the spells, and the boss Solvaring. Earlier
test builds were played on a Miyoo Mini. Please report what you find.

**No game data is included**, here or in the zip. As with the PC recompilations, the executable holds the game's code
recompiled to ARM, but none of the ROM's data or assets: the pictures, sounds, text and tables are read from your ROM on
the Miyoo, and the release gates check that no 32-byte block of the ROM is in the zip. This repository holds no code
generated from the ROM at all. You need your own ROM.

Download `Quest64-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Quest 64 (USA)**
- SHA-1 `91b96e938c6d91699057fad91d726ee5a23ce33a` (16 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/Quest64/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM. A ROM that is not `App/Quest64/rom.z64` is copied, in the N64's own byte order, to
  `App/Quest64/data/q64.z64` (16 MB). The game reads its data from that copy, or from `rom.z64`, while it runs, so keep
  that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | Stick | Walk, menus |
| A | A | Attack, talk, OK |
| B | B | Cancel, camera behind Brian |
| X | C-up | Fire spells |
| Y | C-left | Earth spells |
| R2 | C-down | Water spells |
| SELECT | C-right | Wind spells |
| L2 | Z | Attack, talk, as A |
| R1 | R | Items |
| L1 | L | Camera near or far (in the open fields) |
| START | START | Menu |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- Not checked: the other bosses, shops, talking to every townsperson, and most of the spells.
- On one test the card took about 20 seconds to take EXIT GAME's save. The screen now says SAVING... PLEASE WAIT while it
  writes, but a long wait can still happen.
- Walking, talking and battles run at the N64's 30 frames a second and show 60 pictures, one of them halfway between two
  frames, when the Mini has time for both (`fps=30` in [`debug.cfg`](README_MIYOO.md#settings): one a frame). Villages, big
  fields and battles mostly stay at 30. Moving textures still change 30 times a second.
- Only the USA ROM: the replaced libultra calls are a list of its addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/q64recomp/analyze.py`, `overlays.py`, `gen_syms.py`: our own analysis of the ROM. The boot code, the main
  segment and its three code overlays; functions by recursive descent from the entry points along calls, branches and
  jump tables, then a sweep of the gaps. The result is a symbols file for N64Recomp.
- `tools/q64recomp/q64_us_hle.txt`: the libultra functions the runtime replaces with its own, by address, as we
  identified them.
- `tools/q64recomp/run_recomp.sh`: N64Recomp on that; the few functions it cannot translate (COP0, TLB) become stubs
  that stop with a message if the game ever calls one.
- `hh/`: the runtime. `hh_recomp.c` (the function lookup, the replaced libultra calls, the threads' MIPS contexts),
  `hh_ovl.c` (which overlay is loaded where), `hh_q64.c` (the Controller Pak file and this game's hooks), the renderer
  (`gfx/`), the classic audio microcode in C (`audio/`) and the Miyoo kit (`kit/`).

`hh/` is the same runtime in the Quest 64, Mega Man 64 and Mario Party 3 folders (a game's own parts are behind `Q64`,
`MM64` and `MP3`); each folder has its copy, so it builds on its own.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3, git, cmake and a C++
compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit + our analysis -> <dir>/gen
    tools/build_miyoo.sh <dir>          # Quest64-miyoo.zip + the release gates

`tools/setup.sh` clones N64Recomp at commit `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` into `<dir>`, builds it, checks
the ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree
and is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version (the first line `console.log` writes, `SESSION q64 Quest 64 <version> version
<commit>`) and runs the release gates: the version line is in the executable; a leak scan of every shipped file against
the ROM and every compressed stream in it inflated, in the N64's byte order and the Mini's (no 32-byte block at all, in
any file); no host paths or authoring metadata; no co-author lines in the commit history; and exactly the files
`miyoo/game.json` lists (no ROM, no data).

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for tests,
`<dir>/build/hh-pc/quest64`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer comes from this repository's Dr. Mario 64, Pilotwings 64, Banjo-Kazooie and GoldenEye 007 ports,
  and the renderer from the Super Mario 64 PC port's Fast3D.

Quest 64 belongs to its rights holders. This is an unofficial port, not
connected to any rights holder or to Miyoo.
