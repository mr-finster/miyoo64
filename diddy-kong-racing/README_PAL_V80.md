# Diddy Kong Racing PAL 1.1

This is the European (PAL) version, beside the US one. It supports **Diddy Kong Racing (Europe) (En,Fr,De) (Rev 1)**,
commonly called European PAL 1.1, with English, French and German. It requires your own ROM as `.z64`, `.v64` or `.n64`
(12,582,912 bytes), SHA-1 `b7f628073237b3d211d40406aa0884ff8fdd70d5` (the .z64 byte order). No ROM or game data is
included.

## Install

1. Unzip `DiddyKongRacingPAL-miyoo.zip` onto the SD card's root.
2. Put your ROM in `Roms/N64/`, or at `App/DiddyKongRacingPAL/rom.z64`.
3. Start **Diddy Kong Racing PAL**. Its settings, game data and saves are in `App/DiddyKongRacingPAL/data/pal-v80`,
   apart from the US game's. Save states are specific to the build that made them.

The PAL loader validates the normalized ROM on first import. On subsequent starts it checks the cache size; set
`DKR_VERIFY=1` to check its full SHA-1.

MENU > LANGUAGE sets the Mini's menu to AUTO, English, German or French (AUTO follows the game). RESET GAME restarts the
game, after a warning that unsaved progress is lost.

The European game runs at 25 frames a second, as on the N64. Where there is time for it, each frame is shown as two
pictures, the first one halfway from the frame before, so 50 pictures a second; `fps=30` in
`App/DiddyKongRacingPAL/data/pal-v80/dkr_display.cfg` turns the second picture off
([README_MIYOO.md](README_MIYOO.md) has the other settings).

## Testing

An earlier build of this version was tested on a real Miyoo Mini Plus: startup, language selection, racing, HUD, audio,
saving, loading and return to Onion OS. It was merged in [PR #44](https://github.com/mr-finster/miyoo64/pull/44). That
was not a complete playthrough; split-screen and special views have not been comprehensively validated. The viewport
correction (below) may also shift HUD triangles or special views that share its exact viewport.

## PAL implementation and build

The PAL version uses the 50 Hz game path, PAL-specific ROM and asset-region
validation, and a 320x264 render target. Its output retains 4:3 display
proportions. The full-screen PAL viewport adjustment moves the
matching 3D viewport four source pixels right without changing its width.

With the toolchain described in [README.md](README.md#building-the-miyoo-zip),
build the current PAL configuration with:

```sh
./dev.sh 'make PLAT=miyoo VERSION=pal_v80 -j3'
```

The executable is `build/miyoo-pal-v80/dkr`. The standard package uses
`App/DiddyKongRacingPAL/` and `data/pal-v80`; its menu entry is
**Diddy Kong Racing PAL**. Use `VERSION=pal_v80 sh tools/build_miyoo.sh
/path/to/canonical-pal-rom.z64` to package and check it. Do not overwrite an
existing installation when testing an unverified build. Saves and settings
must be preserved when upgrading.

The DKR decompilation is CC0; see `decomp/LICENSE.md`. The existing port's
other credits and license notices are listed in [README.md](README.md#credits).
