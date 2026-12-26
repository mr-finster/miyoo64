# Kirby 64: The Crystal Shards for the Miyoo Mini

A native port of Kirby 64: The Crystal Shards to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by
**static recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) is: the game's MIPS code is translated to
C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) and compiled for the Mini's ARM CPU. It runs on this
repository's handheld layer (libultra's OS on coroutine threads, the software renderer, the audio microcode in C, the
Miyoo kit).

The functions' names and addresses, which N64Recomp needs, come from the symbol file of
[HALBERD](https://github.com/JR3DFUL/HALBERD), the PC recompilation of the game (GPL-3.0-or-later). It is fetched when
building and is not in this repository. See [Licence](#licence).

**Version 0.0.5, a beta.** Played on a Mini v4 with Onion 4.3.1: the menus, the story scenes and the first level's
stages. On a PC build, every stage's rooms and bosses were entered and looked at, and the first room of all 29
stages and all 35 copy abilities (the seven and their combinations) were compared with an accurate N64 renderer
(angrylion). It has not been played from start to end, and not on a Mini, Mini Plus or Flip.
Please report what you find.

**No game data is included**, here or in the zip. The executable holds the game's code recompiled to ARM, but none of
the ROM's data or assets: the pictures, models, sounds and text are read from your ROM on the Miyoo, and the release
gates check that no 32-byte block of the ROM is in the zip. This repository holds no code generated from the ROM at
all. You need your own ROM.

## Your ROM

- **Kirby 64 - The Crystal Shards (USA)**
- SHA-1 `6cea2d46b929a3bb347b060a77fccc83526fb855` (32 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/Kirby64/` (as `rom.z64` it is used where it is), in `Roms/N64/`, or
  anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM. Unless it is `App/Kirby64/rom.z64` in the .z64 byte order, a copy (32 MB) is kept in
  `App/Kirby64/data/`. The game reads its data from it while it runs.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | D-pad | Walk, climb, crouch, menus |
| SELECT (hold) | Stick | The d-pad as the stick |
| A | A | Jump, fly, OK |
| B | B | Inhale, spit, use the ability, back |
| L1 / R1 | L / R | Lift, throw |
| X / Y / R2 | C-up / C-down / C-right | Lift, throw |
| L2 | Z | Z |
| START | START | Pause |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- Only the USA ROM: the replaced libultra calls and the game's patches are lists of its addresses.
- The mini-games' 2 to 4 player modes need more controllers than the Miyoo has.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/k64recomp/gen_syms.py`: from the ROM and HALBERD's symbol file, the symbols and configuration N64Recomp reads.
  libultra's functions (threads, message queues, timers, PI/SI/VI/AI/SP, EEPROM) are renamed so that the runtime's own
  take their place; a few instructions are patched (each is checked against the ROM first).
- The game loads its code in overlays that share addresses. `hh/hh_recomp.c` follows the game's own loads and calls the
  function of the overlay that is in memory.
- `hh/`: the runtime, from Dr. Mario 64's. What Kirby 64 needed: S2DEX backgrounds (`gfx/k64_bg.inc.c`), the F3DEX
  2.04H clipping, tile clamps, the alpha compare and a second form of fog (`gfx/gfx_pc.c`, `gfx/gfx_soft.c`), its audio
  microcode (`audio/hh_aspmain.c`), graphics tasks that give way to the audio (`hh_os.c`, `osSpTaskYield`), and the
  game's hooks (`hh_k64.c`).

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3.11 or later, numpy, git,
cmake and a C++ compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp and HALBERD at the pinned commits -> <dir>/gen
    tools/build_miyoo.sh <dir>          # Kirby64-miyoo.zip + the release gates

`tools/setup.sh` clones both at the commits in [DECOMP_COMMIT](DECOMP_COMMIT) into `<dir>`, builds N64Recomp, checks the
ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree and
is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version and runs the release gates, the same as Dr. Mario 64's: the version line, the leak
scan of every shipped file against the ROM, no host paths or authoring metadata, no co-author lines in the commit
history, and exactly the files `miyoo/game.json` lists.

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for
tests, `<dir>/build/hh-pc/kirby64`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- [HALBERD](https://github.com/JR3DFUL/HALBERD) (GPL-3.0-or-later): the symbols, and what its configuration says of the
  functions that cannot be recompiled.
- The handheld layer comes from this repository's Dr. Mario 64 port and the ports before it.

## Licence

The handheld layer (`hh/`, `miyoo/`, `tools/`) is MIT, as the rest of this repository ([LICENSE](../LICENSE)). The
executable is built with HALBERD's symbols, so treat the **built program** (`kirby64`, `Kirby64-miyoo.zip`) as
GPL-3.0-or-later ([COPYING](COPYING)): whoever distributes it offers these sources with it.

Kirby 64 is Nintendo's and HAL Laboratory's. This is an unofficial port, not connected to Nintendo, HAL Laboratory or
Miyoo.
