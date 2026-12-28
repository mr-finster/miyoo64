# Ocarina of Time PAL 1.0 (alpha)

This is the European (PAL) version, an alpha beside the US one. It requires your
own unmodified European PAL 1.0 ROM, as .z64, .v64 or .n64 (the checksums here
are of the .z64 order). Its SHA-256 is
`f29d21e10f77c44d933f07ff6d0f593d4267925f1e6834ce55e239b6037549e7` (SHA-1
`328a1f1beba30ce5e178f031662019eb32c5f3b5`). ROMs and extracted game assets are
not distributed with the port.

The validated build used the existing `oot-pal-m1-build:local` Docker image,
an existing populated `port/.venv`, and the existing IDO and EGCS tools. In a
clean checkout, make those tools available and place your ROM at
`port/baseroms/pal-1.0/baserom.z64`. With `ocarina-of-time` mounted as `/work`
in that container, run the following from `/work/port`:

```sh
make -o venv setup VERSION=pal-1.0 -j4
make VERSION=pal-1.0 REGION=EU -j4 asset_files \
  build/pal-1.0/assets/text/message_data.enc.nes.h \
  build/pal-1.0/assets/text/message_data_staff.enc.nes.h
make VERSION=pal-1.0 REGION=EU -j4 build/pal-1.0/assets/audio/sequence_sizes.h
make -f Makefile.handheld PLAT=miyoo VERSION=pal-1.0 -j4
cd /work
VERSION=pal-1.0 tools/build_miyoo.sh
```

`-o venv` reuses the populated environment and skips package installation; the
tools must already be available. The previous broad N64 make invocation also
started N64 compilation, which produced IDO errors. That compilation is not
needed for the handheld build: the explicit targets above generate its asset,
text and sequence-size inputs. A clean isolated ARM32 build of commit
`5b26c72590cdffdc6e09e7538b0b6fa14d35665f` succeeded with this sequence.

That previous candidate’s release gates passed: binary/recipe stamp match,
independently derived recipes and roundtrip, source provenance, `.hhassets`
NOBITS, save-state COPY relocations, embedded and whole-ROM leak budgets,
host-path/metadata checks, and package contents. The package ZIP integrity check
also passed. The leak checks reported 6 matching windows (budget 16) and 61 KiB
attributed to existing decomp source tables (budget 80 KiB); they are not a
claim of zero matches. That previous candidate has stamp `926C0645` and was not
itself tested on hardware; the build that was is described at the end of this
page.

The output is `OcarinaOfTimePAL-miyoo.zip`; the app folder is
`OcarinaOfTimePAL`. PAL and US currently share handheld build and generated
directories: use a clean separate checkout when switching versions. Install it
as the [README](../README.md#install) says: the zip has the launchers for
Onion's Apps and Ports, MinUI and Allium. Put your own matching ROM on the card,
in `Roms/N64/` or as `App/OcarinaOfTimePAL/rom.z64`. Keep its data directory
separate from other builds and back up your saves.

The in-game menu (MENU) also has LANGUAGE, for the menu's own language, and
RESET GAME, which warns before unsaved progress is lost.

MENU > GUIDE is a guide to the 36 heart pieces and 100 gold skulltulas, in English,
German and French and without a network ([README_MIYOO.md](README_MIYOO.md#pal-offline-guide)).
Building it needs the `kit-guide` and `kit-i18n` folders beside `ocarina-of-time`, so
mount the whole repository when you build in Docker.

On a Miyoo Mini Plus with Onion OS, SunnyBoon reports successful startup, German
text, graphics, controls, music and sound effects, completing the first Deku
Tree including its boss and reaching the exit of Kokiri Forest. Normal in-game
saving and loading worked within this PAL port. In a hardware A/B test, the 50
Hz PAL audio thread improved audible synchronization: ring snapshots at 48 kHz
fell from 32416, 31568 and 31744 to 2233, 1682 and 2506 output frames. These are
snapshots, not end-to-end latency measurements. Occasional underruns remain. The
video scheduler and NTSC audio timing are unchanged.

Later regions and dungeons, a complete playthrough, PAL/US save compatibility,
save-state compatibility between builds, and long-term stability beyond the
tested route remain unverified. No compatibility or stability guarantee is made.
The hardware-tested build had stamp `00DE7880`; a rebuild uses its own stamp.
