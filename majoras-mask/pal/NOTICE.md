# PAL port provenance

The PAL port is based on miyoo64 1.7.0. Preserve the repository's root `LICENSE` and existing copyright notices when redistributing its own port code. Third-party and decompilation components keep their own terms.

The shared exact scanner `rom_scan.py` matches the scanner in SunnyBoon's miyoo64 PR #71, head `fee9e61c28e0afe0a6ce9bc6a8a9dd8a551be347`. Its source identifies reused Paper Mario decoders and byte permutations; related earlier code is present in miyoo64's `paper-mario/tools/leak_scan.py`. Retain the root project's notice for inherited project code and credit the separate scanner work. PR #71 remains independent of this port.

The guide implementation includes shared UniversalGuide code also present in SunnyBoon's open PR #66, with PAL-specific adaptations. The user expressly confirmed that all seven PAL guide data and translation files originate in the project's own UniversalGuide development and are authorized for distribution.

The build fetches pinned zeldaret/mm and 2Ship archives locally, verifies their SHA-256 values, and processes the player's own supported ROM. External archives, generated game assets, private evidence and ROMs are not part of this source tree. Consult each source archive's own license and notices; a repository-level license alone does not establish rights for every third-party or game-derived item.

The user expressly authorized publication of the operational offsets, sizes, transformations, mappings, and checksums in `pal_extract_ranges.tsv`, `hh/src/mm_images.inc`, and `pal_rom_ranges.tsv`. These operational records do not authorize publication of ROMs, original assets, or private ROM-diagnostic artifacts.
