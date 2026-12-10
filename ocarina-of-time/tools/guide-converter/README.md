# OoT PAL image converter

This converter is based on the [UniversalGuide OoT PAL converter](https://github.com/SunnyBoon/universal-guide-miyoo64/tree/main/tools/converters/oot-pal), distributed under the MIT license in `guide/LICENSE`. The PAL build includes the ARM binary at `guide/tools/oot-pal-image-converter`. It accepts a private PAL 1.0 ROM and an existing output directory, verifies the canonical ROM SHA-256, and writes the missing `heart-tile.bmp`, `skulltula-tile.bmp` and `world-map.bmp` files. Existing images are not replaced. z64, v64 and n64 byte orders are normalized while reading; no ROM copy is made.

The guide searches for the ROM using the game's normal ROM search and creates images in `guide/images/`. The converter invokes the system `sha256sum` program. If that program is unavailable, image generation reports an error and the guide remains usable. No ROM or generated image is included in the repository or release.
