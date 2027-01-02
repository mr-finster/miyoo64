# Pokémon Snap PAL for Onion

One app starts one of four native ARM builds. The ROM supplies the game language, voice data, text, fonts, sound banks, levels and pictures. The Miyoo menu follows the selected cartridge. This is a separate app from the USA port.

## Install and play

1. Extract the local ZIP at the root of the Onion card. The launcher belongs at `App/PokemonSnapPAL/launch.sh`. Keep the USA app in its own folder.
2. Place an original, uncompressed revision 0 cartridge dump in `Roms/N64` or the PAL app directory. The shared Miyoo64 search also checks other card folders up to its usual depth. Use a .z64, .v64 or .n64 extension. Rename the file freely. A ZIP archive is not a cartridge.
3. Start **Pokemon Snap PAL** from Apps. A single supported cartridge starts directly. With several cartridges press up or down to highlight one, A to play, B to return. The last valid ID is highlighted on the next launch. Multiple copies of the same version give one entry.
4. Hold X to aim and press A to shoot. The D-pad looks around. Hold SELECT for fine aim. L1 faces forward, L2 and R2 turn left and right. START pauses. A, B, Y and R1 use food, pester balls, the flute and dash once available.
5. Press MENU for resume, save state, load state, controls and exit. Use the laboratory's save option for cartridge progress. Exit through MENU before removing the card.

If nothing starts, check `data/launch.log` and the table below. An incorrect dump, wrong revision or unsupported cartridge is rejected. Europe, Australia and USA are excluded. The app does not download, rewrite or persist a normalized copy of the ROM.

Back up the whole `App/PokemonSnapPAL/data` directory. Each ID has its own `flash.bin` (131072 bytes), control mapping, states and resume data. State files are tied to the exact build and region. Save in the laboratory before updating. Do not copy states or cartridge saves between languages. No reconstructed asset cache is needed.

## Verified inputs

All four local images are 16 MiB and revision 0. Checksums are over big-endian bytes. The last four bytes of the ID-bearing header field are checked independently of the filename.

| Cartridge | ID | CRC1 / CRC2 | SHA-1 |
|---|---|---|---|
| Germany | NPFD | 5753720D / 2A8A884D | f1fe20e26c3803c0e4ea33711be5e0edf8e9c4be |
| France | NPFF | BA6C293A / 9FAFA338 | 9ee1ed91ad6e00cc50e1a1513a256ccceb9a41df |
| Italy | NPFI | C0C85046 / 61051B05 | a4dae7f86e463fe5351b3e74a1d044a95f3cbf41 |
| Spain | NPFS | 817D286A / EF417416 | 24da787140662d1fb40d8e17199ce6412d72dedc |

## Why there are four executables

The [USA decompilation](https://github.com/ethteck/pokemonsnap) and [Snap64Recomp](https://github.com/JackandBeans/Snap64Recomp) were inspected as references. The US build uses a patched decompilation and a paired reconstruction recipe. Its symbols and asset placements do not represent these PAL cartridges.

The bytes from ROM 0x1000 through 0x415BF have the same SHA-1 in all four images, 143f190cb3ff212ba7645a417f93f2495fcf5532. The overlay manager at 0x415C0 and the table at 0x572A0 describe 31 segments. Seven have no substantial code. Of 24 executable overlays, 23 differ in their text bytes across at least two cartridges. Even the detector's focus-dot instruction moves by 32 bytes. A common binary using one overlay map would jump to incorrect functions. A single generator and runtime keep the code paths aligned.

| ID | App level ROM | Beach ROM | VPK0 stream offsets |
|---|---|---|---|
| NPFD | 4EFC40 | 55C2B0 | A0A170, A9BEE0, AA5970 |
| NPFF | 4EFCB0 | 55C310 | A09670, A9BEA0, AA5930 |
| NPFI | 4EFE60 | 55C4C0 | A09FB0, A9D140, AA6BD0 |
| NPFS | 4EFE60 | 55C4C0 | A09600, A9CA40, AA64D0 |

* `gen.py` reads each verified image and generates the DMA tables and function declarations using the shared static analysis in `mario-party-3/tools/mp3recomp`. Each build identifies 4473 functions. The eight entries in `stubs.txt` fail explicitly if reached. Unexercised paths need further play testing.
* `pal/runtime/` contains the PAL runtime sources. The virtual machine interfaces use the Q64 path. Code runs natively and cartridge data is read at the game's own DMA offsets. The generated tables are linked into their corresponding executable. There is no separate PAL recipe or extracted audio track.
* The renderer converts vertices, textures, palettes, lights and viewport data from the recompiler's word layout. Display buffers are distinguished from the detector, photo and depth targets via the PAL scheduler's framebuffer list. A full-size write to the detector corrupts live game objects. `hooks.py` also handles the two direct audio length reads and mirrors the game's focus indicator on the presented image.
* The retrace interval is 937500 ticks at 46875000 Hz. Courses normally advance every two retraces, giving 25 game frames per second. The audio clock is 49656530 Hz. The device mixer reported about 31995 Hz input and 48000 Hz output. PAL presents native frames without the US intermediate-picture path. The shared Miyoo clock code applies the model's default boost during gameplay and restores the previous clock and governor on exit. Set `SNAP_CPUCLOCK=0` before launch to opt out.
* The selector uses Miyoo64's ROM header, byte-order and whole-file SHA-1 routines. The chosen executable checks its input again. The native menu uses the shared `kit-i18n` strings, UTF-8 widths and Latin glyphs, plus Snap-specific mapping labels.

## Runtime ownership

The starting point is the private Snap PAL runtime assembled by `pal/build.sh` at
[`afd5ffeb`](https://github.com/mr-finster/miyoo64/commit/afd5ffebcf35fabacee34e22625a6e7783a9a79b)
after #95 and #97. The PAL display-list interpreter, framebuffer conversion and input
come from `pokemon-snap/hh`. The other local runtime files come from the handheld
recompiler layer in `mario-party-3/hh`, with the Snap adaptations already applied.
The project code is covered by the [repository licence](../../LICENSE). Original
file notices and [upstream credits](../../README.md#licence) still apply.

* Edit PAL routines directly in `pal/runtime/`. Keep the staged filenames, object
  order and compiler paths stable. The savestate build ID hashes the unstripped
  objects, including debug information. The inherited MP3 names in the local
  headers are internal to this copy.
* `build.sh` lists the unchanged files shared with Snap US, including the software
  rasterizer, SDL display, clock and sleep support. Menu strings and glyphs come
  from `kit-i18n`. The only inputs from Mario Party 3 are the existing libultra
  headers, `recomp.h` with `LICENSE.N64Recomp`, and the analysis helpers used by
  `gen.py`. No Mario Party 3 runtime source or makefile is compiled or patched.
* Review relevant upstream fixes individually, especially changes to the scheduler,
  audio, menu and savestate code. Apply them to the PAL sources and compare the
  four builds with the previous version before updating a device.

## Private builds

Work in `pokemon-snap`. Use a clean checkout and keep every build tree outside tracked sources. Required tools include Bash, Git, Python 3, NumPy, pyelftools, binutils and Docker with the repository's `conker-m53-arm` toolchain image. Set `IMAGE` to an equivalent local image if necessary. Use a built [N64Recomp](https://github.com/N64Recomp/N64Recomp) checkout at `ffb39cdad1da5de07eaaa48bd1db4a89a7986771` with `build/N64Recomp`. The leak scanner uses the codec from an ethteck/pokemonsnap checkout at `49e0b808541b180c659584f459e57dbd3d4cb647` with exactly the existing `decomp.patch` applied. No US ROM is used for PAL compilation.

Prepare `D/image.z64`, `F/image.z64`, `I/image.z64` and `S/image.z64` under the private input folder. Symlinks to originals work. Build input is in z64 order. Only the installed game accepts all three byte orders.

```bash
export N64RECOMP=/private/N64Recomp
export SNAP_TREE=/private/pokemonsnap
export ROM_DIR=/private/snap-inputs
mkdir -p .snap-work
pal/build.sh .snap-work/first
pal/build.sh .snap-work/second
python3 -B pal/package.py .snap-work/first .snap-work/second .snap-work/output
```

All three output paths must be new. Extract the ZIP next to the checksum file before running `sha256sum -c SHA256SUMS`. Gate P checks tool sources and decomp changes. Gate V checks the target ID, build stamp, version, original ROM and stripped output. The cartridge-specific code and lookup tables form one ELF. Both stages must be byte-identical. Gate 2 runs the upstream leak scanner against every cartridge including its three decompressed VPK0 streams with a zero-block budget for all shipped bytes. Gates M and 3 check metadata, paths, the exact file list and ZIP contents. The US release script is unchanged.

Never distribute the private build directories, dumps, logs, screenshots, states, generated C or ROMs. For validation scope and known limitations see [validation](VALIDATION.md).
