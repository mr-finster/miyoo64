# Yoshi's Story on the Miyoo Mini Plus (Europe, development build)

The default target remains the [USA 1.0.1 beta](README_MIYOO.md). Use a separate
build tree, app folder and saves for Europe. This target shares the existing static
recompiler, handheld runtime, software renderer and Onion launcher. Keep the ROM,
generated files, executable and test data local.

## Supported cartridge

Only NYSP revision 0 is accepted. The normalized big-endian image has the title
`YOSHI STORY`, length 16,777,216 bytes, header CRC1/CRC2 `D3F97D49 6924135B`,
file CRC32 `F9FFC760` and SHA-1 `5b56ec1da78456f968129baddc1f233e1fb4f4f3`.
Both setup and the runtime normalize the standard three byte orders.

Use a fresh `App/YoshisStoryPAL/` folder. Its own `data/` holds EEPROM,
states, the resume file and menu settings. Leave `App/YoshisStory/` (USA)
and any earlier PAL installation intact. If the target already exists,
back it up and keep it separate before installing. Nothing migrates automatically.

To carry over regular game progress from `App/YoshisStoryEurope/`, exit
the game, back up both folders and copy only the PAL `data/eeprom.bin`
(2 KiB) into the new, empty `data/` before first launch. Never overwrite
an existing save. Leave manual states and quick saves with their original
executable. A new build stamp invalidates even earlier YSP1 states.

Choose **Options → Language** in the game and confirm with A. English, Deutsch
and Français use the cartridge's menus and text. The game stores this choice
in EEPROM for the next launch. In the 2 KiB test saves, bytes 0 and 1024
were both 00 for English, 0C for German and 08 for French. The game also
updates other bytes. Leave the whole EEPROM under game control. A save state
can restore an earlier language choice. In the cross-device test, a German
state over a French test EEPROM restored German. Leaving Options wrote the
German settings back to disk. Back up the entire data directory before
testing old states.

## Miyoo menu

Use MENU → LANGUAGE to choose AUTO (default), English, Deutsch or Français.
A or START confirms. B or MENU cancels. Only the handheld UI reads
`data/menu-language.cfg`. Its AUTO/EN/DE/FR selection lives outside state
snapshots. The original options menu still controls the game and its EEPROM.

NYSP reads bits 27–26 of the word at `800F95F4` (load at `800686FC`,
then left 4 and right 30). EN is 0, DE is 3 and FR is 2. A reserved value
falls back to English. AUTO reads that word on every redraw and after a load.
Only before the first game read does it use the EEPROM setting for the boot
prompt. The shared text, language IDs, UTF-8 reader and extended glyphs
come from [kit-i18n](../kit-i18n). Use its `sync.sh --check` to verify the local copies.

## Save states

The PAL target keeps the kit's existing 4 KiB sparse maps. YSP1 writes up
to 16 consecutive present pages per LZ4 block using acceleration 4 and a
4 KiB compressor table. Each block has a 32-bit length. A full-length
block is raw. The last page may be short. The XXH32
footer covers all maps, lengths and block payloads. The reader validates
the header, build and ranges, bounds the input size and checks the footer,
spare bits, lengths and decompressed sizes before applying any bytes.
Absent pages restore as zero. The reader skips the process's live
stdin, stdout and stderr pointers even while clearing pages or decompressing
blocks. The [host regression test](tools/test/ys_state_streams.c) exercises
these paths while another thread logs. The YSP1 format is unchanged.

The normal temporary file, CRC-32 seal,
fsync, rename and directory sync remain in use. A sleep save hands the
completed temporary file to the kit worker for sealing and sync.

Keep the previous app and its saves intact. States from the earlier YSP0
build and other link stamps cannot be loaded here. Occupied manual slots
require confirmation to replace. Incompatible automatic saves are retained
with a `.rejected` suffix, numbered on collision. Use only a fresh app
directory. This build has no state conversion tool.

## Build a private test app

Run in `yoshis-story/` on Linux with the [USA build prerequisites](README.md#building-the-miyoo-zip)
and NumPy for the scan. Use a fresh private directory outside the checkout.
Set ROM to your own dump. Set N64RECOMP to an absolute path for an existing
pinned executable or let setup build it. With CMake 4 the pinned dependencies
may require `export CMAKE_POLICY_VERSION_MINIMUM=3.5`.
PAL setup also checks out LZ4 v1.10.0 at
`ebb370ca83af193212df4dcbadcc5d87bc0de2f0` under `$TREE/lz4`.
Keep the library and xxHash BSD notices with any local staging materials.

```bash
set -eu
umask 077
TREE=$(mktemp -d "$HOME/ys-pal.XXXXXXXX")
REGION=pal tools/setup.sh "$TREE" "${ROM:?set ROM to your own European dump}"
make -C "$TREE" -f "$PWD/hh/Makefile.handheld" PLAT=miyoo REGION=pal \
    GEN=gen BUILD_DIR=build/pal HH_VERSION="$(git rev-parse --short HEAD)" -j3
TC=${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}
"$TC/usr/bin/arm-linux-gnueabihf-strip" -o "$TREE/yoshistory-pal" \
    "$TREE/build/pal/yoshistory-pal"
python3 tools/stage_pal.py "$TREE/yoshistory-pal" "$TREE/local" > "$TREE/local.sha256"
APP="$TREE/local/App/YoshisStoryPAL"
(cd "$APP" && sha256sum -c "$TREE/local.sha256")
python3 tools/leak_scan.py "$TREE/rom.z64" 0 "$APP/yoshistory-pal" \
    "$APP/launch.sh" "$APP/icon.png" "$APP/full_resolution" "$APP/config.json"
```

Staging refuses an existing app directory. The scan compares aligned 32-byte
source blocks with at least eight distinct bytes against every destination
offset, including swapped orders, inflated streams and decoded SMSR00 resources.
It cannot detect translated code. The executable contains translated game code.
Keep it out of release packages. The USA zip tool is for USA trees only.

For a first local install, copy the five staged files into a fresh
`App/YoshisStoryPAL/` and place your dump there separately as `rom.z64`.
Start **Yoshi's Story (Europe)** from Onion Apps. Saves and logs go in that app's
`data/`. Each link creates a new build stamp. Keep the matching executable
for any saved states you intend to use. The PAL state magic is `59535031`.

## ROM and runtime checks

* Header PC `80200400` minus the boot adjustment gives `80000400` at ROM
  `1000`. The main entry is `80067D6C`. Main length is `B5050`, text ends
  at `80091C50` and BSS spans `800B5450..80113860` (exclusive end).
* The existing traversal found 3,275 main functions and 7,652 more in 305
  overlays, linked at `80400040..807D8E30`. USA has 304 ending at `807C6D00`.
  No direct overlay call lacked a target. This leaves indirect paths to test.
* [PAL replacements](tools/ysrecomp/ys_pal_hle.txt) cover 54 library routines
  and four game routines. The library starts agree with the USA list plus
  `6E0` and the PAL traversal. Cross-checks include the send/recv/jam group
  using interrupt control at `8008D420/8008D440`, the SI lock pair
  `80085C30/80085C74` in the EEPROM paths, SP load/start at
  `8008314C/800832B4` and AI frequency/length at `8008C4E0/8008F5C0`.
* Game-specific checks are listed below. The PAL heap release and membership
  checks at `800651A0/800652B0` inspect the header 16 bytes before the
  allocation. The block marker is `0913`.
* N64Recomp translates 10,862 functions. [Seven stop stubs](tools/ysrecomp/pal_stubs.txt)
  cover COP0 operations at `800844C0`, `80084C34`, `800889E0`, `8008C820`,
  `8008F770` and the long conversions at `80091190/800911AC`. None fired
  during the recorded tests. A new translation failure stops setup.
  The stack check separately allows 15 unreachable loop epilogues and the
  context switch fallthrough at `80084ADC`.

| Game function | USA | Europe | PAL evidence |
|---|---|---|---|
| AI buffer | 8000AD10 | 8000AD10 | Reads AI status at A450000C and writes address and length |
| Boot word | 8006F500 | 8006FAF0 | Reads ROM 458/45C and writes 801090E0 |
| Overlay loader | 80081744 | 80081E24 | Calls allocator 800650EC and relocation code 80081D7C |
| Display thread | 80071974 | 8007206C | Receives a record at SP+3C and calls the PAL mode helper 80071F74 |

Queue setup at `800721EC` supplies `8010ADB8`, `8010AD70` and `8010AD90`.
The frame hold byte at `800A8C90` feeds the display record at offset 14 hex.
Observed framebuffers were `80113880`, `80139080` and `8015E880`.
The runtime sets PAL TV type, 937,500 counts per VI (50 Hz) and a 49,656,530 Hz
AI clock. The game requested audio yielding 31,995 Hz, mixed to 48 kHz on the
Mini Plus. The frame cap offers 50 or 25. The USA WIN and BOSS test writes
are disabled for PAL.

## Validation scope

A previous PAL build was tested on a Mini Plus with physical MENU,
game language changes, sleep and wake, and a longer session. Repeat
these checks after changes to the renderer or power handling. In
particular, try a page turn, a manual save, resuming after sleep and
an exit to Onion. A complete unassisted PAL story run is still open.
