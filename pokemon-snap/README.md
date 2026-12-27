# Pokemon Snap for the Miyoo Mini

A native port of Pokemon Snap, built from the [pokemonsnap decompilation](https://github.com/ethteck/pokemonsnap)
(ethteck and contributors) on top of this repository's Pilotwings 64 port (its libultra on coroutine threads with
the N64's priorities, the software renderer, the classic audio microcode in C, the Miyoo kit). It is meant for the
Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip).

**Version 1.0.1, a beta:** the seven courses, the camera check, Professor Oak's scoring, the PKMN Report, the album and
the gallery, the game's own save, and save states. The courses, the photo screens and the sound were compared against the
N64 game in an emulator with an exact renderer (angrylion); the same photo gets the same score. Earlier test builds were
played on a Miyoo Mini. Please report what you find.

**No game data is included**, here or in the zip. You need your own ROM.

Download `PokemonSnap-miyoo.zip` from https://miyoo-n64.pages.dev, and install it as the
[top-level README](../README.md#install) says.

## Your ROM

- **Pokemon Snap (USA)**
- SHA-1 `edc7c49cc568c045fe48be0d18011c30f393cbaf` (16 MB, the .z64 byte order; the decompilation's `checksum.sha1`)
- .z64, .v64 or .n64, under any name: in `App/PokemonSnap/` (as `rom.z64` it is used where it is), in `Roms/N64/`, or
  anywhere on the card down to two folders deep
- The first start checks the ROM. A ROM that is not `App/PokemonSnap/rom.z64` is copied, in the N64's own byte order, to
  `App/PokemonSnap/data/snap.z64` (16 MB). The game reads its pictures, sounds and other data from that copy, or from
  `rom.z64`, while it runs, so keep that file on the card.

## Controls

| Miyoo | N64 | Does |
|---|---|---|
| D-pad | Stick | Look around; aim |
| SELECT (hold) | | The stick at half tilt: slow aim |
| A | A | Shoot; throw Pokemon food |
| B | B | Throw a pester ball; back |
| X | Z | Aim (the camera): hold it and press A to shoot; the game's Options can make it a switch. With pictures: compare with the one Oak has, or show the full picture |
| R1 | R | Dash engine (once Oak has given it to you) |
| L1 | C-up | Look ahead |
| Y | C-down | Poke Flute (once Oak has given it to you) |
| L2 / R2 | C-left / C-right | Look left / right |
| START | START | Pause |
| MENU | | Game menu: resume, save state, load state, controls (each button with what it does here), exit |

## Known issues

- The courses run at the N64's 30 frames a second and show 60 pictures, one of them halfway between two frames, when the Mini has
  time for both (`fps=30` in [`debug.cfg`](README_MIYOO.md#settings): one a frame).
- PKMN Report > Best Shot with nothing in the report stops the game (the N64 stops there too). With one Pokemon in the
  report it works.
- The camera check counts the pictures up faster than the N64 (the N64's count waits on its graphics chip).
- Not checked: the gallery with photos in it, Rainbow Cloud's ending and the credits against the N64, and the Pokemon
  signs and bonus events.
- The Transfer Pak and the printer kiosk are not there.
- Only the USA ROM.

## More

[README_MIYOO.md](README_MIYOO.md) has the details: the screen, power and sleep, saves, the settings, and the build.

## Building the Miyoo zip

On the Miyoo Mini toolchain (`/opt/miyoomini-toolchain`), with Python 3.11+, ninja, the mips-linux-gnu binutils,
`pigment64` (`cargo install pigment64`) and your ROM:

    tools/setup.sh <dir> <your Pokemon Snap (USA) ROM>   # the decomp at the pinned commit + decomp.patch + hh/,
                                                         # extracted from the ROM and built once for the N64
    tools/build_miyoo.sh <dir>                           # PokemonSnap-miyoo.zip + the release gates

`tools/setup.sh` clones the decompilation at the commit this port is based on (`49e0b80`), applies `decomp.patch`
(every change behind `SNAP_PORT`; the N64 build still matches the ROM), copies `hh/`, and runs the decompilation's own
extraction and N64 build. The tree's path reaches the executable (source file names), so use a short neutral one.

The game's C includes the assets the extraction writes, so the native link carries game data. `hh/tools/recipes.py`
takes it out again: every word of the binary's data that is a word of the ROM (in the byte orders the port stores data
in) is zeroed, and `snap.rcp` records where it comes from (addresses, ROM offsets, byte orders, a CRC: numbers only).
At start the game reads your ROM and puts that data back (`hh/hh_recipes.c`), checked against the CRC.
`tools/build_miyoo.sh` builds from scratch with this repository's commit as the version and runs the release gates:
the tree is the pinned commit plus exactly `decomp.patch`; the executable carries the version and `snap.rcp` belongs to
it; a leak scan of every shipped file against the ROM and its VPK0 streams; no host paths or authoring metadata; exactly
the files `miyoo/game.json` lists.

## Credits

- [ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap), the Pokemon Snap decompilation (fetched at build time
  at a pinned commit). It has no licence file; the same position as the Super Smash Bros. decompilation this
  repository already builds on.
- The renderer lineage is sm64-port's; the platform kit, the OS layer and the audio microcode come from this
  repository's GoldenEye 007, Banjo-Kazooie and Pilotwings 64 ports.
