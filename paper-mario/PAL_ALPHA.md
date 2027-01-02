# Native PAL support (current-main integration)

This branch adds PAL ROM identity, region-isolated generators, PAL message/title/language/HUD handling and the sprite return correction to current upstream. The general overlay implementation is retained; old per-ability resets are not added.

Supply your own canonical Paper Mario (Europe, PAL) ROM, SHA-1 2111d39265a317414d359e35a7d971c4dfa5f9e1. After configuring/splitting the pinned decomp for PAL, run tools/port/pal_build.py --rom <own-pal.z64> from paper-mario mounted at /work in the documented pm64hh:decomp environment (ARM toolchain plus PyYAML). --plan prints the region-specific pipeline without ROM or compiler access. Every build derives fresh matching recipes under ignored build/game/pal; no PAL recipes are committed.

The package definition miyoo/game-pal.json selects App/PaperMarioPAL with its own data directory. Run the fatal pal_release_gates.py checks on the final packaged app. Never substitute the historical alpha recipes for a newly linked overlay build.

A private build of PR head 9a867e0720744215b36a1fe9fa74ef994ffd243e passed 8/8 user-reported checks on Miyoo Mini Plus in its specific M14.44 test package (M14.45). This does not establish full-game stability or validate other devices, builds or packages. A new ARM binary/recipe pair and hardware regression are required for a new build. Preserve the pinned upstream source notices; upstream MIT covers port code only, not all decompiled/third-party code.

## Source build prerequisites

Use the pinned pmret/papermario commit ee321921df2debdaae4c9c00426b6ea84f26adb5 and apply game/patches/decomp.patch. Do not version the materialized refs tree. The historical build used the offline pm64hh:decomp image sha256:0c42a871ebcd90da2a7cde0ce981fd02dbd53683f9ff771c86af7b21ad1b0289 (extends the validated ARM build image and supplies PyYAML/Splat).

Mount `paper-mario` at `/work`, and the repository's `kit-guide` and
`kit-i18n` read-only at `/kit-guide` and `/kit-i18n`. Mount the canonical
PAL ROM read-only at `/work/refs/papermario/ver/pal/baserom.z64`.
For the release gates, run from the checkout with Git metadata and
`../tools/rom_scan.py` accessible. The image above ships Clang 14.
Use Clang 18 on PATH for the game objects to match the review below.
Keep the image's ARM GCC 8.3 for the host objects and guide converter.

Before ./configure pal, run `python3 -B tools/port/prepare_splat_provider.py`. It checks the installed splat64 0.31.0 provider and reproduces the exact validated Makefile adapter; it never downloads packages or replaces a different provider. Then run ./configure pal in refs/papermario, and its generated_code_pal / inc_img_bins_pal Ninja targets. Only after that run `python3 -B tools/port/pal_build.py --rom refs/papermario/ver/pal/baserom.z64` from /work.

The build forces game-object recompilation, emits a new nonzero buildstamp, and derives fresh recipes into ignored build/game/pal. No inherited US recipe or runtime cache is reused. Package with miyoo/game-pal-1.0.json and the packer's default launchers, as the US zip (`python3 -B miyoo/tools/miyoo_pack.py miyoo/game-pal-1.0.json --build <dir with pm64 and recipes.bin> -o PaperMarioPAL-miyoo.zip --check`: Onion's Apps and Ports, MinUI with the tag PM64PAL, Allium), run pal_release_gates.py and perform an independent hardware test. The provided historical alpha ZIP is a repackaging of the validated binary, not a fresh build from the new release metadata. Newly built binaries are not claimed to have its exact checksum or hardware validation.

## Exact ROM gate

Run `tools/port/pal_release_gates.py` from a checkout with the repository root
visible (mount the whole checkout when using Docker). The final ZIP must pass
both the legacy asset check and `tools/port/pal_rom_gate.py ZIP ROM REPORT`.
The latter writes a sibling `*.rom.json` during the release check. Use normal
Python 3 with GNU readelf. Allow several minutes and about 2 GiB of free RAM.

The shared `../tools/rom_scan.py ZIP ROM REPORT --sha256 HASH [--Yay0 N] [--MIO0 N]`
fails on any match by default. Ports select the decoders and pin counts of
decoded blocks at least 32 bytes long. PAL requires 2,290 Yay0 blocks.
The scanner intersects all overlapping 32-byte file windows with all offsets
in the raw and decoded streams in native, swapped 16/32 and mixed 211/112
orders. Each member offset counts once, including zero windows. The report
stores SHA-256, inclusive start intervals and the first matching stream,
transform and transformed offset. Group ends are exclusive.

Each row of `tools/port/pal_rom_ranges.tsv` covers one connected span of
overlapping or adjacent matches. Columns give the exact context, SHA-256
of the span and source rationale. Binary anchors are symbol-relative or
structural endpoints in App/PaperMarioPAL/pm64. Merged names use the unique
tik_18_shape key as an anchor. The anonymous compiler table pins the
preceding 16 bytes. For pointer boundaries the digest covers the fixed
bytes and the gate verifies the complete pointer against its named target.
Alignment gaps require a zero interior and pinned edges. Cover and guide converter rules pin the whole
packaged PNG or converter ELF and the span offset. A different converter
binary requires a fresh review of its matching spans. Each rule can be used once. Review changed spans
against the link map, disassembly or package generator before editing rules.
Never regenerate approvals from failing output.

The list belongs to one build of the port's code with one compiler (clang 18
for the game, the toolchain's GCC 8.3 for the port): nearly every change to
the port moves the names, compiler numbers and runs of zeros it holds, and it
has to be read again before the next release. What may be on it: constants the
compiler makes, graphics commands, padding, ELF structures, the port's own
start values, our cover picture, and the names the game looks its map files up
by. The gate does not see ROM data that was packed again, scrambled or
swapped in groups of eight, pieces under 32 bytes, or the ZIP's comment.

Run `python3 -B -m unittest test_pal_rom_gate test_pal_release_package`
from `tools/port` with a host C compiler.
