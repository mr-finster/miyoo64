# Pokemon Stadium for the Miyoo Mini

A native port of Pokemon Stadium to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) here is and as the PC recompilations such as Zelda
64: Recompiled are: the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT)
and compiled for the Mini's ARM CPU. It runs on this repository's handheld layer.

**No decompilation is used.** The game's functions are found by our own analysis of the ROM (`tools/pksrecomp`), and the
libultra calls the runtime replaces were identified by us from the code's call graph and hardware accesses.

**0.0.1, a beta:** the menus and rental battles were played on a Mini v4 and on a Mini, the battles at the game's own
30 frames a second, with a second picture for each where there is time for it (it aims for 60). On the PC the cups, the Gym Leader Castle and the nine mini-games were played to their ends, and each
of the 151 Pokemon was put in a battle and looked at. What is not tried yet is under
[Known issues](#known-issues).

**No game data is included**, here or in the zip. As with the PC recompilations, the executable holds the game's code
recompiled to ARM, but none of the ROM's data or assets: the pictures, sounds, text and tables are read from your ROM on
the Miyoo, and the release gates check that no 32-byte block of the ROM is in the zip. This repository holds no code
generated from the ROM at all. You need your own ROM.

Download `PokemonStadium-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Pokemon Stadium (USA), 1.0** (the first print; the later revisions have their code at other addresses)
- SHA-1 `ed7bef5a306f88c0a6e96b15e71fee2ef32058f3` (32 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/PokemonStadium/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM. A ROM that is not `App/PokemonStadium/rom.z64` is copied, in the N64's own byte order, to
  `App/PokemonStadium/data/pks.z64` (32 MB). The game reads its data from that copy, or from `rom.z64`, while it runs, so
  keep that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | D-pad and stick | Menus, mini-games |
| A | A | OK; BATTLE; pick a Pokemon |
| B | B | Back; POKEMON; pick a Pokemon |
| X, Y, L2, R2 | C-up, C-down, C-left, C-right | The moves; pick a Pokemon |
| R1 | R | Check (held) |
| L1 | L | Cancel |
| SELECT | Z | |
| START | START | Start; RUN |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- Tried on a Mini v4 and a Mini. The menus, drawn at 640x480, run at 28 to 30 pictures a second on a Mini v4 (the game's own rate is 30).
- Battles and mini-games go between 60 and 30 pictures a second as there is time (`fps=30` in [`debug.cfg`](README_MIYOO.md#settings): always 30).
  The wind behind Razor Leaf and the names over the players in a mini-game still change 30 times a second.
- Two cup rounds, the whole Gym Leader Castle and the nine mini-games were played to the end on a PC build only.
- Ekans' Hoop Hurl always throws at full strength: the d-pad is the stick, and it has no half way.
- Not there: the Transfer Pak (and with it the GB Tower and your own Pokemon from a cartridge) and more than one player.
- Only the menus, the arenas and a battle were compared with the N64's own picture.
- Only the 1.0 USA ROM: the replaced libultra calls are a list of its addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/pksrecomp/analyze.py`, `fragments.py`, `gen_syms.py`: our own analysis of the ROM. The boot code, the main
  segment and its 77 relocatable code fragments; functions by recursive descent from the entry points along calls,
  branches and jump tables, then a sweep of the gaps. The result is a symbols file for N64Recomp. The Game Boy
  emulator's fragment is left out (the GB Tower).
- `tools/pksrecomp/pks_us_hle.txt`: the libultra functions the runtime replaces with its own, by address, as we
  identified them.
- `tools/pksrecomp/run_recomp.sh`: N64Recomp on that; the few functions it cannot translate (COP0, TLB) become stubs
  that stop with a message if the game ever calls one.
- `hh/`: the runtime. `hh_recomp.c` (the function lookup, the replaced libultra calls, the threads' MIPS contexts),
  `hh_frag.c` (which fragment is loaded where, and the small programs in the model files), `hh_pks.c` (the Flash RAM,
  the voice codec and this game's hooks), `hh_jpeg.c` (the JPEG microcode), the renderer (`gfx/`), the n_audio microcode in C (`audio/`) and the Miyoo kit (`kit/`).

`hh/` is the runtime of the Mega Man 64 folder (this game keeps its `MM64` switches on); each folder has its copy, so it
builds on its own.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3, git, cmake and a C++
compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit + our analysis -> <dir>/gen
    tools/build_miyoo.sh <dir>          # PokemonStadium-miyoo.zip + the release gates

`tools/setup.sh` clones N64Recomp at commit `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` into `<dir>`, builds it, checks
the ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree
and is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version (the first line `console.log` writes, `SESSION pks Pokemon Stadium <version> version
<commit>`) and runs the release gates: the version line is in the executable; a leak scan of every shipped file against
the ROM and every compressed stream in it inflated, in the N64's byte order and the Mini's (no 32-byte block at all, in
any file); no host paths or authoring metadata; no co-author lines in the commit history; and exactly the files
`miyoo/game.json` lists (no ROM, no data).

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for tests,
`<dir>/build/hh-pc/pokestadium`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer comes from this repository's Dr. Mario 64, Pilotwings 64, Banjo-Kazooie, GoldenEye 007 and Mega
  Man 64 ports, and the renderer from the Super Mario 64 PC port's Fast3D.

Pokemon Stadium is Nintendo's, Creatures' and GAME FREAK's. This is an unofficial port, not connected to any rights
holder or to Miyoo.
