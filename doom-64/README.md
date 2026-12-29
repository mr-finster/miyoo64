# Doom 64 for the Miyoo Mini

A native port of Doom 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), built from Erick194's
[DOOM64-RE](https://github.com/Erick194/DOOM64-RE) (the N64 game's code, reverse engineered) on this repository's
handheld layer (libultra's OS on coroutine threads, the software renderer, the classic audio microcode in C, the Miyoo
kit).

**Version 1.0.1, a beta:** every map, the ending and the cast, passwords, the Controller Pak's saves and save states.
All 32 maps, the menus, the text screens and the whole cast were compared against the N64 game in an emulator with an
exact renderer (angrylion). Earlier test builds were played on a Miyoo Mini. Please report what you find.

**No game data is included**, here or in the zip. You need your own ROM.

Download `Doom64-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Doom 64 (USA), version 1.0** (not 1.1)
- SHA-1 `799a588d73da3fcce8031026a8187da92b91c817` (8 MB, the .z64 byte order)
- .z64, .v64 or .n64, under any name: in `App/Doom64/` (as `rom.z64`), in `Roms/N64/`, or anywhere on the card down to
  two folders deep
- Other dumps are refused; the screen says why.
- The first start checks the ROM and makes the game's data from it in `App/Doom64/data/` (13 MB).

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | D-pad | Move, turn, menus |
| A | Z | Fire |
| B | C-right | Use, open doors |
| X / Y | A / B | Previous weapon / next weapon |
| L1 / R1 | L / R | Strafe left / right |
| L2 (hold) | C-left | Run |
| R2 (hold) | C-down | Strafe |
| SELECT | C-up | Automap; hold B there: the D-pad moves the map, L1 / R1 zoom |
| START | START | Menu, pause |
| MENU | | Game menu: resume, save state, load state, controls, exit |

MENU > CONTROLS moves any of these to another button ([how](../README.md#controls)). On the Controller Pak screens, the
N64's two C buttons together are L2 + B. On the password screen, L2 deletes a character.

## What differs from the N64

- Brightness starts at 100 (the N64's 0 is very dark on the Mini's panel), and Display > Default puts it back to 100.
- The Options (brightness, volumes, stick, messages) are remembered in `options.sav`; the N64 forgets them.
- Movement in play is drawn at up to 60 pictures a second (the N64 draws 30), and at an even 30 where a scene is too
  heavy for that. The game's own speed is the same 30 steps a second.
- No edge smoothing: the N64 blends the 3D's outlines, the Mini draws them sharp.

## Known issues

- The title's opening demo is the heaviest scene and may drop below 30 fps in its busiest parts.
- A few thin lines at wall corners in some views (far fewer than in the test builds; the N64 shows some too).
- The attract demos drift from the N64's after a while.
- Not every weapon and monster was checked in a real fight on every map.
- Center Display does nothing, and the in-game Control Pad menu's own button list cannot be edited (MENU > CONTROLS does
  that job).
- Only the USA 1.0 ROM.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, and the files on the card.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`, as in the other games) with Python 3 and git:

    tools/setup.sh <dir>                       # DOOM64-RE and ultralib at the pinned commits + decomp.patch + hh/
    tools/build_miyoo.sh <dir> <your ROM>      # Doom64-miyoo.zip + the release gates

`tools/setup.sh` clones DOOM64-RE (`6931e678`) and [decompals/ultralib](https://github.com/decompals/ultralib)
(`e24c8367`, libultra's headers and C) into `<dir>` and applies `decomp.patch`, the port's changes to the game (behind
`PORT`). The game builds without the ROM; `tools/build_miyoo.sh` reads it for the leak gate only. It builds with this
repository's commit as the version (`console.log`'s first line, `SESSION doom64 Doom 64 <version> version <commit>`) and
runs the release gates: the version line is in the executable; a leak scan of every shipped file against the ROM and its
compressed chunks (the executable holds only small tables that DOOM64-RE's own C sources compile to; no texture, model,
sound or music data); no host paths or authoring metadata; exactly the files `miyoo/game.json` lists.

`make -C <dir> -f hh/Makefile.handheld PLAT=pc` builds a headless 32-bit x86 copy for tests.

## Licence

DOOM64-RE is under the GNU General Public License, version 3, and so is this folder ([LICENSE](LICENSE)): the port's
changes to it (`decomp.patch`), and the handheld layer and tools as they are used here. The handheld layer on its own is
MIT in the rest of the project. This folder, with the pinned sources `tools/setup.sh` fetches, is the source of the
`doom64` program in `Doom64-miyoo.zip`.

## Credits

- [Erick194/DOOM64-RE](https://github.com/Erick194/DOOM64-RE) by Erick194 and its contributors (GPL-3.0): the game's code.
- [decompals/ultralib](https://github.com/decompals/ultralib): libultra's headers and C, under its own terms.
- The handheld layer comes from this repository's Pilotwings 64, Banjo-Kazooie and GoldenEye 007 ports, and the renderer
  from the Super Mario 64 PC port's Fast3D.

Doom 64 belongs to its rights holders. This is an unofficial port, not connected to any of them or to Miyoo.
