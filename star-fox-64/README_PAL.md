# Lylat Wars PAL on Miyoo Mini

This is a separate European build of the Star Fox 64 port. It uses Lylat Wars (Europe, Rev 0), supports English, French and German text, and retains the original EU language screen with separate normal and Lylat voice choices. The Miyoo menu follows the game's text language by default; its Language entry also offers an independent manual override. The startup resume prompt reads the saved text language before the game starts.

## Install

Unzip `StarFox64PAL-miyoo.zip` onto the SD card. It installs to `App/LylatWarsPAL/` and uses distinct launcher names, so it can coexist with the US `App/StarFox64/` port. Supply your own **Lylat Wars (Europe, Rev 0)** ROM, 12,582,912 bytes; normalized `.z64` SHA-1 `05b307b8804f992af1a1e2fbafbd588501fdf799`. The package does not contain a ROM. Put it in `Roms/N64/`, or at `App/LylatWarsPAL/rom.z64`. The loader also searches the card and verifies the entire normalized ROM before first-start reconstruction; other revisions are refused.

The first run constructs its image from the ROM. `App/LylatWarsPAL/data/` holds the generated image, EEPROM progress, save states, logs and `menu-language.cfg`; it is separate from the US port's data. Save states are tied to the build that created them and cannot be transferred between different builds. The upstream sleep-save seal and recovery mechanism is retained: a complete sealed temporary state can be recovered after an interrupted write; an incomplete or invalid one leaves the previous state in place. The in-game EU language screen changes the game's text and voice selections; MENU > LANGUAGE changes only the Miyoo menu language. RESET GAME in the same menu restarts the game, after a warning that unsaved progress is lost. Invalid game text-language values fall back to English.

As in the US port, the game runs at 30 frames a second and is shown at 60 pictures a second where there is time for it; `fps=30` in `App/LylatWarsPAL/sf64_display.cfg` turns the second picture off ([README_MIYOO.md](README_MIYOO.md) has the other settings).

## Build

The normal Star Fox 64 host tools, Miyoo ARM toolchain and Python dependencies are required; see [README_MIYOO.md](README_MIYOO.md) and `tools/fetch_tools.sh`. The following starts with the verified EU ROM in z64 byte order at `port/baserom.eu.rev0.z64`. Extraction and build outputs contain ROM data and must remain local.

```sh
cd star-fox-64
./tools/fetch_tools.sh
make -C port toolchain
make -C port VERSION=eu REV=rev0 decompress
make -C port VERSION=eu REV=rev0 extract
cd port
tools/Torch/cmake-build-release/torch code baserom.eu.rev0.uncompressed.z64
tools/Torch/cmake-build-release/torch header baserom.eu.rev0.uncompressed.z64
make VERSION=eu REV=rev0 build/starfox64.eu.rev0.elf -j2
make -f Makefile.handheld PLAT=miyoo BUILD_DIR=build/miyoo-pal BANK_DIR=build/banks-miyoo-pal \
  N64_ELF=build/starfox64.eu.rev0.elf N64_LD=linker_scripts/eu/rev0/starfox64.ld \
  BASEROM_U=baserom.eu.rev0.uncompressed.z64 \
  'DEFINES=F3DEX_GBI=1 _LANGUAGE_C=1 VERSION_EU=1 NON_MATCHING=1 AVOID_UB=1 NDEBUG=1 _MIPS_SZLONG=32 PORT_PROFILE=1 TARGET_HANDHELD=1 HANDHELD=1 TARGET_MIYOO=1 MIYOO=1' -j2
cd ..
./tools/build_miyoo_pal.sh
```

The finished ZIP is written to `port/build/release-pal/StarFox64PAL-miyoo.zip`. The release script validates the 57 bank replays, checks source provenance and the asset sections, scans the unstripped executable and every package file against the ROM and reconstructed image with a zero-byte budget, and refuses ROMs or private saves in the ZIP. A successful scan is a technical check, not a legal determination. The upstream build deliberately generates a new random build stamp for save-state safety; therefore separate clean builds are not expected to have identical binary or ZIP hashes even with the same inputs.

## Test status

A prior isolated M2.31 build was tested on a Miyoo Mini Plus: startup, basic gameplay, the EU language screen, English/French/German text, both voice choices, automatic and manual Miyoo menu language, the German resume prompt, and return to Onion. On the release branch, QEMU tests covered sealed complete and incomplete temporary states, corrupt or missing seals, recovery with and without a previous state, and preservation of an incompatible older build's state. The release-branch build, physical sleep/wake and other layouts still need hardware testing. This does not establish full level coverage, long-term stability, all save/load cases or performance in every scene.
