# StarCraft 64 for the Miyoo Mini

A native port of StarCraft 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) and [Kirby 64](../kirby-64/) here are: the game's
MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the Mini's
ARM CPU. It runs on this repository's handheld layer.

**No decompilation is used.** The names, addresses and sizes come from the recipe of
[StarCraft64-recomp](https://github.com/n0madic/StarCraft64-recomp) (MIT), a PC and Android port.

**Version 0.9.0, an early beta:** the menus, the Encyclopedia, briefings, missions, scenario maps, victory statistics,
the game's own saves and save states. Played on a Mini Plus and, for a few minutes, on a Mini, both with Onion. Please report what you find.

**No game data is included**, and no code generated from the ROM is in this repository. You need your own ROM.

## Your ROM

- **StarCraft 64 (USA)**
- SHA-1 `a36d91b5aac7bb95df0d7de5f9814f5270e25c2b` (32 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/StarCraft64/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.

## Controls

| Miyoo | N64 | In a mission |
|---|---|---|
| D-pad | Stick (menus: D-pad) | The cursor, speeding up while held |
| A | A | Select; hold and drag for a box; **twice on a unit: all of that type on screen** |
| B | B | Order, back |
| X, Y, R2 | C up, C left, C right | The commands shown on screen |
| L1 | C down | Tapped: the command shown on screen. **Held: the cursor and the edge scroll go faster** |
| L2 | Z | **Held, with the D-pad: scrolls the map, quicker the longer it is held** |
| R1 | R | Next unit type on screen |
| SELECT | L | Centre on the selected unit |
| START | START | Pause |
| MENU | | Game menu: resume, save state, load state, controls, exit |

- **Hold R2** and the face buttons are the C buttons, placed as on screen: X up, Y left, A right, B down.
- L2 + R1: the build menu. L2 + SELECT: the minimap on and off.
- R1 + a C button: set a group. L2 + a C button: recall it.
- SELECT + D-pad: the N64's D-pad (Encyclopedia).
- The command hints on screen show the Miyoo's buttons. They follow R2 and MENU > CONTROLS, which moves any of these to
  another button ([how](../README.md#controls)).

## Known issues

- Not played to the end: the later missions, the Protoss and Zerg campaigns and Brood War have not been checked.
- Two-player split screen needs a second controller, which the Mini does not have.
- Tested on a Mini Plus, and for a few minutes on a Mini. Not on a Mini v4 or a Mini Flip.
- Only the USA ROM: the replaced libultra calls are a list of its addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: saves, power and sleep, and the files on the card.

## How it is made

- `tools/sc64_gen.py`, `tools/sc64_hle.txt`: N64Recomp on StarCraft64-recomp's recipe, and the libultra functions the
  runtime replaces with its own. Functions that should never run become stubs that stop with their address.
- `hh/`: the runtime. `hh_recomp.c` (the function lookup with the game's overlays, the replaced libultra calls),
  `hh_flash.c` (FlashRAM), `hh_sc64.c` (this game's hooks), `hh_input.c` (the controls above), `hh_icons.c` (the Miyoo
  button hints), the renderer (`gfx/`), the audio microcode in C (`audio/`) and the Miyoo kit (`kit/`).
- `hh/gfx/sc64_s2dex.c`: the game's 2D microcode, a C port of StarCraft64-recomp's S2DEX2 renderer with fast paths and
  a two-core row split.

`hh/` started from the Dr. Mario 64 folder's runtime; each folder has its copy, so it builds on its own.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3 (and numpy, for the leak
scan), git, cmake and a C++20 compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # the recipe and N64Recomp at the pinned commits -> <dir>/gen
    tools/build_miyoo.sh <dir>          # StarCraft64-miyoo.zip + the release gates

`tools/setup.sh` writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree and
is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` runs the same gates as the
other recompiled ports here, with a leak scan of every shipped file against the ROM.

## Credits and licence

- [StarCraft64-recomp](https://github.com/n0madic/StarCraft64-recomp) (MIT): the recipe, and the S2DEX2 renderer that
  `hh/gfx/sc64_s2dex.c` is ported from (its notice is in the file).
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and contributors, MIT); `hh/recomp/recomp.h` is from it.
- This port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). The cover and icon in `miyoo/` are
  original.

StarCraft belongs to Blizzard Entertainment. This project ships none of its data and is not connected to Blizzard,
Nintendo or Miyoo.
