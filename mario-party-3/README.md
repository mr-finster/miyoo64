# Mario Party 3 for the Miyoo Mini

A native port of Mario Party 3 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by **static
recompilation** of your own ROM, as [Dr. Mario 64](../dr-mario-64/) here is and as the PC recompilations such as Zelda
64: Recompiled are: the game's MIPS code is translated to C by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT)
and compiled for the Mini's ARM CPU. It runs on this repository's handheld layer.

**No decompilation is used.** The game's functions are found by our own analysis of the ROM (`tools/mp3recomp`), and the
libultra calls the runtime replaces were identified by us from the code's call graph and hardware accesses.

**Version 1.0.1, a beta:** Battle Royal against computer players, Story Mode, the boards and their minigames, the
game's own saves and save states. Pictures were compared against an exact N64 renderer (angrylion) on boards, in Story
Mode and in 49 of the minigames. Two whole Battle Royal games ran to their end on the test build. Earlier test builds
were played on a Miyoo Mini. Please report what you find.

**No game data is included**, here or in the zip. As with the PC recompilations, the executable holds the game's code
recompiled to ARM, but none of the ROM's data or assets: the pictures, sounds, text and tables are read from your ROM on
the Miyoo, and the release gates check that no 32-byte block of the ROM is in the zip. This repository holds no code
generated from the ROM at all. You need your own ROM.

Download `MarioParty3-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Europe (PAL)

Use the same two build commands below with a separate empty build directory. Setup checks the normalized
ROM digest and selects the corresponding library map. The European target produces
`MarioParty3PAL-miyoo.zip` for Onion Apps. Extract it to the card root and put your own ROM beside
`launch.sh` as `App/MarioParty3PAL/rom.z64`, or leave it in `Roms/N64/`. The PAL build uses the
verified cartridge in place. Keep it on the card. The PAL app keeps saves, states and ROM checks in
`App/MarioParty3PAL/data/`. Keep the two regions' build directories and saves separate.

* Mario Party 3 (Europe), NMVP revision 0, 32 MiB, SHA-1 `9e1ddfe872c6d43ae51010a9e8a6fe2d2e634b50` in z64 order.
  The runtime accepts .z64, .v64 and .n64 byte orders.
* The game offers English, French, German and Spanish at first boot. With existing save data,
  hold A while the game starts to show the language selection again. The Miyoo menu follows the
  confirmed choice. The resume prompt reads the cartridge save before the game starts.
* One ARM executable for all four languages. The original PAL code drives timers, text, minigames and
  overlays. The platform supplies PAL TV type, 50 retraces/s and the PAL audio clock. Two retraces per
  game image means 25 game images/s. Extra pictures are presentation only.
* Use the in-game save for progress across builds. Save states require the exact same executable.
  To continue a board after a restart, select EVERY TURN in the game's pause menu. The default can be DON'T SAVE.
  This is a hardware test candidate. The US validation numbers apply only to the USA version.

## Your ROM (USA)

- **Mario Party 3 (USA)**
- SHA-1 `6beb80ff822b96bcf85dcdb512e8b2b7969d8259` (32 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/MarioParty3/` (as `rom.z64` it is used where it is), in `Roms/N64/`,
  or anywhere on the card down to two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM. A ROM that is not `App/MarioParty3/rom.z64` is copied, in the N64's own byte order, to
  `App/MarioParty3/data/mp3.z64` (32 MB). The game reads its data from that copy, or from `rom.z64`, while it runs, so
  keep that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | Stick | Move, pick, menus |
| A | A | Hit the dice block, OK |
| B | B | Use an item, back |
| L1 | Z | Board view, minigames |
| R1 | R | View the map (scroll); ends a practice game |
| START | START | Pause, start a minigame |
| X | C-up | The list of all items (in the item window, after B) |
| Y / SELECT | C-left / C-right | Previous / next item in that list |
| L2 | L | Your character's voice (on the boards, while another player has their turn) |
| R2 | C-down | Not used |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)).

## Known issues

- The Mini is one controller, so the other players are the computer's.
- Not checked: the Game Guy room, the results screens against the N64, and 22 of the minigames against the N64.
- The USA version runs at the N64's 30 frames a second and shows 60 pictures, one of them halfway between two frames, when the
  Mini has time for both (`fps=30` in [`debug.cfg`](README_MIYOO.md#settings): one a frame). The busier minigames stay at
  30; the party boards' scrolling is even at every refresh of the screen either way. Moving textures still change 30 times
  a second.
- Each build accepts its own region. The PAL and US versions have different libultra addresses.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## How it is made

- `tools/mp3recomp/analyze.py`, `overlays.py`, `gen_syms.py`: our own analysis of the ROM. The boot code, the main
  segment and its 130 US or 131 European code overlays (the menus, boards and minigames); functions by recursive descent from the entry
  points along calls, branches and jump tables, then a sweep of the gaps. The result is a symbols file for N64Recomp.
- `tools/mp3recomp/mp3_us_hle.txt` and `tools/mp3recomp/mp3_eu_hle.txt`: the libultra functions the runtime replaces with its own, by address, as we
  identified them.
- `tools/mp3recomp/run_recomp.sh`: N64Recomp on that; the few functions it cannot translate (COP0, TLB) become stubs
  that stop with a message if the game ever calls one.
- `hh/`: the runtime. `hh_recomp.c` (the function lookup, the replaced libultra calls, the threads' MIPS contexts),
  `hh_ovl.c` (which overlay is loaded where), `hh_mp3.c`, `hh_jmp.c` (the EEPROM and this game's hooks; its process
  scheduler's setjmp and longjmp on fibers), the renderer (`gfx/`), the n_audio microcode in C (`audio/`) and the
  Miyoo kit (`kit/`).

`hh/` is the same runtime in the Quest 64, Mega Man 64 and Mario Party 3 folders (a game's own parts are behind `Q64`,
`MM64` and `MP3`); each folder has its copy, so it builds on its own.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3, git, cmake and a C++
compiler, and your ROM:

    tools/setup.sh <dir> <your ROM>     # N64Recomp at the pinned commit + our analysis -> <dir>/gen
    tools/build_miyoo.sh <dir>          # MarioParty3-miyoo.zip (USA) or MarioParty3PAL-miyoo.zip (Europe)

`tools/setup.sh` clones N64Recomp at commit `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` into `<dir>`, builds it, checks
the ROM's SHA-1, and writes the recompiled C into `<dir>/gen`. That C is made from the ROM: it stays in the build tree
and is never committed or shipped (keep `<dir>` out of this repository). `tools/build_miyoo.sh` builds with this
repository's commit as the version (the first line `console.log` writes, `SESSION mp3 Mario Party 3 <version> version
<commit>`) and runs the release gates: the version line is in the executable; a leak scan of every shipped file against
the ROM and every compressed stream in it inflated, in the N64's byte order and the Mini's (no 32-byte block at all, in
any file); no host paths or authoring metadata; no co-author lines in the commit history; and exactly the files
`miyoo/game.json` lists (no ROM, no data).

`make -C <dir> -f $PWD/hh/Makefile.handheld PLAT=pc` (from this folder) builds a headless 32-bit x86 copy for tests,
`<dir>/build/hh-pc/marioparty3`.

## Credits

- [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors (MIT): the static recompiler.
  `hh/recomp/recomp.h` is from it (`hh/recomp/LICENSE.N64Recomp`).
- The handheld layer comes from this repository's Dr. Mario 64, Pilotwings 64, Banjo-Kazooie and GoldenEye 007 ports,
  and the renderer from the Super Mario 64 PC port's Fast3D.

Mario Party 3 is Nintendo's. This is an unofficial port, not
connected to any rights holder or to Miyoo.
