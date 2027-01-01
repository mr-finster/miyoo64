Paper Mario PAL native image converter, adapted from SunnyBoon/universal-guide-miyoo64,
`tools/converters/paper-mario-pal/guide_pal_rom_native.c` (source SHA-256
`3fb975292ad67989d943b2c92e73a52ebc7f70d408a2c6a19bf1cefab7d5022b`).
The upstream G3.12 source and device-tested binary provenance are documented in
that repository. Its owner describes the original converter as project-authored
and MIT-licensed under the notice reproduced in `paper-mario/guide/LICENSE`.
The separate LICENSE.miyoo64 preserves the existing miyoo64 port-code notice;
its stated scope does not independently license third-party material. These
statements describe source history. The upstream source hash was checked
against the project snapshot identified in `guide/README.md`. This check
does not determine third-party rights.

This port uses an app-local output directory, the pinned recipe and the PAL
port's normalized z64, v64, n64 and 48 MiB mirror handling. It contains no ROM
or generated images. The ROM and recipe are verified before image creation.
