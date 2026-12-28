# Ocarina of Time on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), with a software renderer,
save states and a first-start data builder. **There is no game data in it.** It builds everything
from your own USA 1.0 ROM the first time you run it.

**Status:** version 1.1.16. It plays on a Mini and a Mini Plus with Onion, with both cores drawing,
at 30 frames a second by default (the game itself updates 20 times a second, as on the N64); what
changed in each version is in the [changelog](../CHANGELOG.md). Please report anything odd on MinUI,
Allium or spruce.

## How it works on the Mini

- **Screen:** the game draws at 320x240, the N64's own size, and each frame is doubled to fill the
  640x480 panel, turned 180 degrees as the panel is mounted. On a Mini v4 or Mini Flip (752x560) it
  fills that panel too (`OOT_FLIPFILL=0` for the 640x480 picture with a border).
- **Power:** when the OS shuts the game down (the power button, or any
  SIGTERM), the game saves the auto save and quits, and the next start asks RESUME GAME or NEW
  GAME, the same as EXIT GAME in the menu. (At that question itself, a shutdown just quits and
  keeps the auto save.)
- **Sleep:** a POWER press to sleep, or 50 s with no button, writes the auto save first, so RESUME
  GAME brings you back even if the Mini then powers itself off while asleep (`OOT_SLEEPSAVE=0` in
  launch.sh turns it off; [Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports (GoldenEye's `miyoo_menu.c`): RESUME, SAVE STATE,
  LOAD STATE, CONTROLS, OPTIONS, EXIT GAME, in a built-in 8x8 font. Volume and brightness are left
  to the OS. Notices like SAVED SLOT 1 show in the top-left corner for two seconds.
- **First start:** screens while it looks for the ROM and builds the data, in the menu's font; full screen on
  a Mini v4 or Mini Flip too.
- **Both cores:** the Mini has two CPU cores. The two cores share the rows of every 3D triangle,
  with the picture the same pixel for pixel. `threads=1` in `debug.cfg` (below) draws on one core,
  for comparing.

## Install

1. Unzip `OcarinaOfTime-miyoo.zip` onto the SD card's root (let it merge with the folders there).
2. Put your ROM in `Roms/N64/`. It must be **The Legend of Zelda: Ocarina of Time (USA 1.0)**, SHA-1
   `ad69c91157f6705e8ab06c79fe08aad47bb57ba7` (the .z64 byte order), as `.z64`, `.v64`, `.n64`,
   `.u64`, `.rom` or `.bin`, with any file name. The game also takes `App/OcarinaOfTime/rom.z64`,
   and looks anywhere on the card down to two folders deep. Other versions (USA 1.1 / 1.2, European,
   Japanese) are refused with a message saying which one it is; the European 1.0 ROM has its own
   download, `OcarinaOfTimePAL-miyoo.zip`.
3. Start **Ocarina of Time**. The first start checks the ROM and builds the game data into
   `App/OcarinaOfTime/data/` (about 52 MB), once. After that the ROM is no longer needed (keep it
   on the card anyway: an update may need to rebuild).

The same zip works on every Miyoo OS. The game itself is in `App/OcarinaOfTime/`, and every other
entry only starts that folder, so they all share one copy and one save folder:

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/OcarinaOfTime/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Ocarina of Time.port`, `Roms/PORTS/Imgs/Ocarina of Time.png` |
| MinUI, MyMinUI | the home screen | `Roms/Ocarina of Time (OOT)/`, `Emus/miyoomini/OOT.pak/` |
| Allium | Apps | `Apps/Ocarina of Time.pak/` |

The Ports entry needs Onion's Ports Collection (Apps > Package Manager > Verified). If it doesn't
show after the update, run `~Import ports` at the bottom of the Ports list (it keeps this entry) or
delete `Roms/PORTS/Shortcuts/Shortcuts_cache6.db`. The zip also makes an empty `Roms/PORTS/Games/`,
which that import needs; nothing of the game is copied there.
Allium also lists Onion's `Roms/PORTS` (as Ports Collection), where this entry starts nothing: on
Allium, start the game from Apps.

Folders for other OSes just sit unused. Everything the game writes stays in
`App/OcarinaOfTime/data/`: the game data it built, the in-game save (`oot-psp-save.bin`), the save
states and the auto save, `console.log` from the last session, and `launch.log` and
`games_launch.log`, which record each start. To rebuild the game data, put an empty file named
`rebuild` in that folder; saves are not touched.

**Updating:** unzip the new zip over the old one. The game rebuilds what it needs by itself. The
in-game save carries over; save states don't, so save in-game before you update.

Builds before 2026-10-12 also put a Games entry on Onion (`Emu/OCARINA/`, `Roms/OCARINA/`); this zip
no longer has it (the game is in Apps and Ports), so delete those two folders when you update, or
the game is listed twice.
The first Ports entry (also 2026-10-12) sat in `Roms/PORTS/Shortcuts/_N64/`: delete that folder too.

The zip comes from `miyoo/tools/miyoo_pack.py` (shared by all the ports, from the shared Miyoo kit) with this port's `miyoo/game.json`. Given `--rom`, it checks the dump and puts it in as
`App/OcarinaOfTime/rom.z64`, the zip a ROM-builder page hands back.

## Controls

| Miyoo | N64 |
|---|---|
| D-pad | Stick (fine aim in first person and aiming, below) |
| A / B | A / B |
| L1 | Z (target) |
| R1 | R (shield) |
| X / Y | C-left / C-down |
| R2 | C-right |
| L2 | C-up (first person, Navi) |
| START (tap) | START (pause) |
| START + R1, or START + up | C-up |
| START + left / down / right | C-left / C-down / C-right |
| START + L1 | L (minimap on/off) |
| MENU | the game menu (resume, save/load state, controls, options, exit) |
| SELECT | with MENU > OPTIONS > CONTROLS > STYLE: MODERN (below), C-left, as X jumps |

While you play the ocarina, the d-pad is the four C notes and A is A; B puts the ocarina away.

**Fine aim:** in first person and while aiming (the C-up look, the slingshot, the bow, the hookshot, the
boomerang), the d-pad starts as a small push of the stick, 20% of full tilt, for the first quarter second,
then eases up to full tilt at one second (until 1.1.6: a third, full tilt at 0.4 s). A tap nudges the aim by
about 0.4 degrees (7.9 at full tilt); holding turns as fast as before. Walking, menus and every other view are
unchanged (full tilt). The port has no walk or half-stick button. For the same reason the ocarina has no pitch bend (no song needs it). `fineaim=0` in `debug.cfg` turns it off;
`fineaimpct=` (default 20) and `fineaimms=` (default 1000) tune it (SETTINGS.md).

MENU > OPTIONS > CONTROLS > STYLE (`controls=` in `debug.cfg`, ORIGINAL by default): MODERN gives Link a jump on
X (C-left moves to SELECT, and stays on START + left) and turns off the automatic jump and ledge grab at edges; A held after a roll
runs faster, and a roll or a landing goes straight into the run; A again near a roll's end rolls again, and the
d-pad steers rolls and, a little, jumps. Each part has its own key too (SETTINGS.md), to try them one at a time.

In the menu: up and down pick an entry, left and right change the slot, A or START selects, and
B backs out of a confirmation or closes the menu (so does MENU).

## Settings

The settings file is `App/OcarinaOfTime/data/debug.cfg`, one
`key=value` per line (the keys are in [SETTINGS.md](SETTINGS.md)). Miyoo only:
`rotate=0` draws the picture unturned, for an SDL that turns the panel itself. The same as an
environment variable in `launch.sh`: `OOT_ROTATE=0` (the MinUI launcher sets it: MinUI's SDL turns
the panel itself).

The second core and the clock, also Miyoo only (the same as `OOT_THREADS` / `OOT_SPLITPX` / `OOT_STEALROWS` / `OOT_BATCHBAND` / `OOT_STREAMDRAW` /
`OOT_CPUCLOCK` in `launch.sh`):

| Key | Default | Meaning |
|---|---|---|
| `threads=1` | off | draw on one core only, for an A/B (the picture is the same either way) |
| `splitpx=` | `800` | the pixels a triangle needs before both cores draw it (larger: fewer, bigger splits) |
| `stealrows=` | `4` | a split triangle's rows are taken this many at a time from both ends, each core from its own end until they meet, so the core that is ahead draws more (the picture is the same); `0` = cut once in the middle, as before 1.1.12 |
| `batchband=` | `8` | every 3D triangle's rows, not only a big one's, are drawn by both cores: the triangles set up wait, then both cores draw them together in bands of this many rows from both ends until they meet, each band in the game's order (the picture is the same); `0` = only big triangles shared, as before 1.1.12. `bandcarry=0`: what waits is drawn at the end of each batch of triangles (one render state) rather than when something next needs the picture |
| `streamdraw=` | `1` | with batchband: the second core draws the waiting triangles one after another while the first goes on reading the game's display lists, and both finish what is left together when the picture is needed (the picture is the same); `0` = the waiting triangles are drawn only then |
| `cpuclock=` | the model's | the CPU clock in MHz while the game runs: 1800 on the Mini Plus and 1500 on the Mini and the Mini Flip by default (with margin, below Onion's ceilings of 1900 / 1600); `0` leaves it as the OS set it. It goes back when the game quits. |

30 fps (on by default; `fps30=0`, or MENU > OPTIONS > PICTURE > 30 FPS, for the N64's 20): the game still updates 20 times a second,
so its speed is the same, and the frames in between are drawn with everything that moves blended between two updates.
Each picture is held by the panel's vsyncs, so it follows the panel's real rate (59.7 Hz on the Mini Plus). Where
three pictures don't fit in two updates, it steps down gradually (26.7, 25, 24, 23.3 fps) and only then to 20;
`fps30steps=0` goes straight from 30 to 20.

CRT overlay (`crtoverlay=1`, or MENU > OPTIONS > PICTURE > CRT OVERLAY; off by default, a test): a CRT look over the
picture, with a scanline at the bottom of every game line (so the lines never drift against the picture), a faint line
at the edge of every game pixel and rounded corners, for both the 640x480 and the 752x560 panels.

Sound, Miyoo only: `audiofill=0` (or `OOT_AUDIOFILL=0`) gives the old audio buffering. The default keeps one
more SDL callback's worth queued (+16 ms), so a late audio update no longer leaves a gap (the `underruns +N` on
the AUDIO lines in `console.log`).
`outfreq=` (or `OOT_OUTFREQ`, default 48000) is the sound's output rate: the OS mixer's own, so the game's 32 kHz
is resampled once, in the game; `outfreq=32000` hands the OS 32 kHz as before 1.1.8.

The Lens of Truth (since 1.1.9, [issue #12](https://github.com/mr-finster/miyoo64/issues/12)): inside its circle the
fake floors and walls are gone and the holes under them show; outside it they are drawn, and hidden things show
only inside it. `OOT_ZRECT=0` in `launch.sh` draws the lens as before 1.1.9 (fake floors everywhere).

The v1.0.2 switches (SETTINGS.md) are all on by default: `modifyvtx=0` (the model seams
as before), `declick=0` (no fades around the menu and loads), `savereapply=0`, `loadsync=0`, `bootsync=0`, `loadpic=0`,
`fastrows=0`, `zskip=0`. An `fps=` line from an older test build is ignored.

`console.log` shows `worker: on, 2 cores online` at the start, and each PERF line ends in
`wk <jobs a frame> sl <waits that slept a frame> split <share of the 3D pixels drawn by both>`.
`launch.sh` turns the second core on if the OS left it off, and `data/launch.log` lists the
cores online.

## Building

Needs the union Miyoo Mini toolchain (the one Onion and MinUI build with: GCC 8.3, glibc 2.28,
and the device's SDL 1.2 in the sysroot) at `/opt/miyoomini-toolchain` (or `MIYOO_TOOLCHAIN`).
With your ROM at `port/baseroms/ntsc-1.0/baserom.z64`:

    cd port
    make setup VERSION=ntsc-1.0
    make -k CC_CHECK=true VERSION=ntsc-1.0 REGION=US    # the generated headers
    make -f Makefile.handheld PLAT=miyoo -j4
    cd .. && tools/build_miyoo.sh                        # OcarinaOfTime-miyoo.zip + the release gates

The Miyoo build derives its own `oot_recipes.bin` (how the game data comes from the ROM, as
numbers only), within a fixed budget of literal words.

`tools/build_miyoo.sh` runs the release gates: the recipes belong to this
link and derive again byte for byte within the literal budget, source provenance, the ROM-data
region empty in the binary, no library variables in save-state memory, the embedded-data and
whole-ROM leak scans (including the recipes), no host paths or authoring metadata, and only the
files `miyoo/game.json` lists. The packer refuses authoring metadata or host paths in anything it
zips.

**A card-ready copy for yourself** (your ROM goes inside, so there's nothing else to copy):

    tools/build_miyoo.sh <your ROM>       # or PERSONAL=1 tools/build_miyoo.sh

Unzip `OcarinaOfTime-miyoo-PERSONAL.zip` onto the card's root. It contains your ROM (as
`App/OcarinaOfTime/rom.z64`), so keep it to yourself (git ignores it).

## Where the code is

- `port/kit/platform/miyoo_menu.c`, `miyoo_font.h`: the menu, the resume prompt and the notices,
  GoldenEye's, so every Miyoo port has the same menu (`handheld_menu.h`: the menu API the game calls).
- `port/kit/platform/miyoo_options.c/.h` (`kit-options/`), `port/src/port/hh/hh_options.c`: MENU > OPTIONS, the
  settings page, its rows and `debug.cfg` (docs/OPTIONS.md).
- `port/kit/platform/miyoo_worker.c/.h` (the shared Miyoo kit, 5eab41f): the second core's worker thread.
- `port/kit/platform/miyoo_clock.c/.h` (the shared Miyoo kit, 30024bc): the CPU clock (set at start from hh_convert.c, put back at exit).
- `MIYOO` blocks in the existing files handle the rest:
  - `gfx_soft.c`: the big triangles' rows split between the two cores (`raster_rows`, the row loop
    in `gfx_soft_rows.inc.c`)
  - `gfx_sdl12.c`: the 640x480 panel (the 2x NEON present on its own thread, turned 180
    degrees), MENU (Escape) and SIGTERM
  - `hh_input.c`: buttons
  - `hh_screen.c`: 320x240
  - `hh_romscreen.c`: the first-start screens in the menu's font
  - `hh_convert.c`: the ROM search (`rom.z64` next to the executable, the data folder,
    `Roms/N64`, the card)
  - `hh_port.c`: the data folder
  - `savestate.c`: SIGTERM saves the auto save
- `HANDHELD` is defined for the Miyoo build too (the shared port code: soft renderer, SDL 1.2, the kit).

## Things to check on a new OS

- **The picture is upside down:** set `rotate=0` in `data/debug.cfg` (or `OOT_ROTATE=0` in that
  OS's launcher).
- **It doesn't start:** look in `App/OcarinaOfTime/data/`. No `games_launch.log` means the OS
  never ran the launcher; a `launch.log` with no fresh `console.log` means the game didn't start.
- **No sound:** `launch.log` shows whether `libpadsp.so` was preloaded (it is whenever the OS's
  audioserver runs).

### PAL offline guide

The PAL package includes the standard guide, its English, German and French text, and the image converter under `App/OcarinaOfTimePAL/guide/`. No separate guide installation or network catalog is needed. The game creates `guide/progress/`, `guide/settings/` and, when requested, `guide/images/` locally. All 136 entries support automatic detection. Dampé’s piece is inferred from the dig flag and the remaining heart count after dialogue.

To build the PAL package, use the PAL 1.0 setup and generated headers, then run `make -f Makefile.handheld PLAT=miyoo VERSION=pal-1.0 -j4` in `port/` and `VERSION=pal-1.0 tools/build_miyoo.sh` from the game directory. The latter runs the same release gates and creates `OcarinaOfTimePAL-miyoo.zip` without a ROM or pre-generated guide images. The optional converter needs the player's own PAL 1.0 ROM; SHA-256 verification is built in.

### PAL Guide images

The PAL guide works offline without pictures. To add the optional category images, open the guide, press **SELECT**, then confirm **Add ROM images**. The game searches for the same PAL 1.0 ROM used for first-start setup and reads it locally; z64, v64 and n64 byte orders are accepted. It creates missing files and replaces malformed images in `guide/images/`. The converter checks ROM identity internally; the guide remains usable if image generation is unavailable. Progress and settings remain in their separate `guide/` folders.

Manual checks and selection use a separate .slotN file per loaded game. A new or copied file starts with fresh checks. Previous destination data is archived as .old.*. Legacy global files remain untouched since their owner is unknown. Malformed files are set aside as .bad.* and checks start empty. Keep backups before changing files. Filters remain shared. Loading a state selects its slot’s current manual checks, even for an older state. Automatic checks follow the restored game data.
