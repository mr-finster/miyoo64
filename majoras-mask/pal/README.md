# Majora's Mask Europe Rev 1

Build `2783A09F` passed user-confirmed hardware testing on December 28, 2026. The exact ROM gate has open findings and is not passed. Use only a local copy of the supported Europe Rev 1 ROM. Do not commit ROMs, extracted assets, generated game content or private evidence. See [ROM-SCANNER.md](ROM-SCANNER.md) and [NOTICE.md](NOTICE.md).

Use a Linux host with make, GCC/G++, libpng development headers, Python 3 with numpy, crunch64 and colorama, and the Miyoo ARM hard-float GCC toolchain. Set MIYOO_TOOLCHAIN to the toolchain directory. Run from the repository root.

```sh
bash majoras-mask/pal/fetch.sh /path/to/new-source-cache
bash majoras-mask/pal/build.sh "$PAL_ROM" /path/to/new-source-cache /path/to/new-build
```

The offline build verifies both source archives before use. It applies the MM port and PAL patches, derives the DMA list and text metadata, corrects the PAL XML layouts, builds ZAPD, extracts and converts assets, compiles ARM resources and audio tables, then builds the pack, recipe, executable and private ZIP. The build directory must be new. A second build in another new directory can use the same verified archives.

The launcher requires App/MajorasMaskPAL and looks for a ROM in the app, its data folder or the card's Roms tree. Older states are rejected by build ID. Keep old data in the original app. For the gate, set MM_PAL_TEST_ZIP to the absolute package path and run the policy tests in this directory. Use pal_rom_gate.py with the archive, ROM, report path, --policy pal_rom_ranges.tsv, --elf and --pack pointing to the private build outputs. A failed gate blocks release.

The original miyoo64 port is MIT. Keep the project's notices and check the separate terms for upstream code, guide content, graphics and data. The PAL layout files are fetched from the pinned 2Ship archive. They are used locally. The source archives and generated outputs are outside the repository.

## Exact review

Run from the repository root with OUT set to the absolute build directory.

```sh
pal=majoras-mask/pal
export MM_PAL_TEST_ZIP="$OUT/private/MajorasMaskPAL-miyoo.zip"
(cd "$pal" && python3 -B -m unittest -q test_pal_rom_review)
python3 -B "$pal/pal_rom_gate.py" "$MM_PAL_TEST_ZIP" "$PAL_ROM" "$OUT/exact.json" \
  --policy "$pal/pal_rom_ranges.tsv" --elf "$OUT/private/mm/build/hh-miyoo/mm" \
  --pack "$OUT/private/stage/pack.bin" --link-map "$OUT/private/analysis/rc1.map"
```

The PAL extraction ledger identifies input sections by object, section name, range and digest. A zapd entry covers the entire section. The packaging tool excludes ARM ABS32 relocations and requires every other word to be recoverable at the specified pack offset using the existing byte permutations. Relocation records come from the corresponding ARM object. Retain the objects until packaging finishes.

The optional linker map supplies the reviewed fill layout. Only zero fills shorter than 16 bytes adjacent to an independently verified range can extend the verified range. Both executables must contain zeros there. An unknown layout fails review. Omitting the map leaves the additional boundary windows unresolved. The build stamp identifies the linked game. Always record the archive and shipped ELF digests separately as packaging can change both without relinking.

The PAL ledger also supports a verified AnimationInfo conversion. Each entry covers one complete 24-byte-record table. The first four words and final word use 32-bit byte reversal. The mode byte and its padding retain their byte order. The ledger binds each table to its ARM input section, exact pack offset and SHA-256. Packaging rejects any mismatch. The startup loader checks each restored table's CRC before refreshing overlay snapshots. Test builds have also compared the live ARM memory against the full linked sections, including pointer values.
