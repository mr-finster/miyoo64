# Super Mario 64 on the Miyoo Mini

Super Mario 64 for the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), with a software
renderer, save states and the decompiled game code. **There is no game data in it.** The first time you run it, it builds what it needs from
your own US ROM.

**Status:** version 1.1.11; what changed in each version is in the [changelog](../CHANGELOG.md). The
platform code follows the other Miyoo ports (Mario Kart 64, Diddy Kong Racing, Ocarina of Time,
GoldenEye: their folders in this repository) with the modules of the shared Miyoo kit.

## How it plays

- **Screen:** the game draws the N64's own 320x240, and each frame is doubled to fill the 640x480
  panel. On a bigger panel (752x560 on the Mini v4 and the Flip) the picture is scaled up to fill
  the screen; `SM64_FLIPFILL=0` in `launch.sh` shows it at 640x480 with black borders. The HUD, text
  and menus are where the N64 puts them.
- **Frame rate:** the game runs at 30 frames a second, its own rate on the N64, and the Mini shows 60
  pictures: each frame is drawn twice, first with the camera, Mario and everything else halfway from
  the frame before, then as the game made it. Nothing is blended, so nothing ghosts. Text, the
  counters, screen wipes, blinking eyes and the frames of flames and smoke still change 30 times a
  second, and the file select and the star select stay at 30. When there isn't time for both pictures, the game goes back to an
  even 30 until there is, and a single frame that takes too long only has one picture; `fps=30` keeps it there (see Settings). A frame that takes longer than
  that plays a little slower, as on the console.
- **Power:** when the OS shuts the game down (the power button, or any
  kill), the game writes the auto save and quits, and the next start asks RESUME GAME or NEW GAME,
  the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or 50 s with no button, writes the auto save first, so RESUME
  GAME brings you back even if the Mini then powers itself off while asleep (`SM64_SLEEPSAVE=0` in
  launch.sh turns it off; [Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS, EXIT
  GAME, in a built-in 8x8 font. Volume and brightness are left to the OS. Notices like SAVED SLOT 1
  show in the top-left corner for two seconds.
- **Camera:** L2 is C-up (look around) and R2 is C-down, plain buttons.
- **Two cores:** the Mini has two Cortex-A7s. The game runs on the first. The
  second draws half of every big 3D triangle (its odd rows) while the first draws the other half,
  scans half the screen for the mesh cracks, makes the frame's sound while the first draws, and copies,
  doubles and shows the finished frame and clears the next one's depth while the first runs the next
  frame's game logic. The picture and the sound are the same either way; `threads=1` goes back to one
  core.
- **The CPU clock:** 1500 MHz on the Mini and the Mini Flip, and 1800 MHz on the Mini Plus, while
  the game runs (the stock clock is 1200), put back when it quits.

## Install

1. Unzip `SuperMario64-miyoo.zip` onto the SD card's root (let it merge with the folders there).
2. Put your ROM in `Roms/N64/`. It must be **Super Mario 64 (USA)**, SHA-1
   `9bef1128717f958171a4afac3ed78ee2bb4e86ce`, 8,388,608 bytes, as `.z64`, `.v64` or `.n64` (`.rom`,
   `.bin` and `.u64` also work), with any file name. The European, Japanese and Shindou versions are
   refused. The game also takes `App/SuperMario64/rom.z64` (looked at first), and looks anywhere on
   the card down to two folders deep.
3. Start **Super Mario 64**. The first start builds the game data from the ROM
   (`App/SuperMario64/data/assets.bin`, about 10 MB). Later starts skip that step, and the ROM isn't
   read again. To redo it, put an empty file named `rebuild` in `App/SuperMario64/data/`.

The same zip works on every Miyoo OS. The game itself is in `App/SuperMario64/`, and every other entry
only starts that folder, so they all share one copy and one save folder:

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/SuperMario64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Super Mario 64.port`, `Roms/PORTS/Imgs/Super Mario 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Super Mario 64 (SM64)/`, `Emus/miyoomini/SM64.pak/` |
| Allium | Apps | `Apps/Super Mario 64.pak/` |

The Ports entry needs Onion's Ports Collection (Apps > Package Manager > Verified). If it doesn't
show after the update, run `~Import ports` at the bottom of the Ports list (it keeps this entry) or
delete `Roms/PORTS/Shortcuts/Shortcuts_cache6.db`. The zip also makes an empty `Roms/PORTS/Games/`,
which that import needs; nothing of the game is copied there.
Allium also lists Onion's `Roms/PORTS` (as Ports Collection), where this entry starts nothing: on
Allium, start the game from Apps.

Folders for other OSes just sit unused. Everything the game writes stays in `App/SuperMario64/data/`:
`assets.bin`, `eeprom.bin` (the four Mario files), `state_01.sav` to `state_09.sav` and `state_quick.sav` (the save
states and the auto save), the settings file, `console.log` and `log.txt` from the last session plus the two before
it, and `launch.log` and `games_launch.log`, which record each start.

Builds before 2026-10-12 also put a Games entry on Onion (`Emu/SUPERMARIO64/`,
`Roms/SUPERMARIO64/`); this zip no longer has it (the game is in Apps and Ports), so delete those
two folders when you update, or the game is listed twice.
The first Ports entry (also 2026-10-12) sat in `Roms/PORTS/Shortcuts/_N64/`: delete that folder too.

**Updating:** unzip the new zip over the old one. Game saves carry over. Save states only load in
the build that made them: an auto save from another version is not loaded and is kept as
`state_quick.sav.rejected`, and old slots are refused. An update may rebuild the game data from the
ROM, so keep the ROM on the card.

## Controls

| Miyoo | N64 | |
|---|---|---|
| D-pad | stick | full speed in 8 directions |
| A / B | A / B | jump / punch, kick, dive |
| X | Z | crouch, ground pound |
| Y | R | camera mode |
| L1 / R1 | C-left / C-right | turn the camera |
| L2 | C-up | look around |
| SELECT (held) | part of the stick's tilt | walk slowly, tiptoe |
| R2 | C-down | camera back |
| START | START | pause |
| MENU | | the game menu (resume, save/load state, controls, exit) |

In the menu: up and down pick an entry, left and right change the slot (LOAD also has the auto save,
one step left of slot 1), A or START selects, and B backs out of a confirmation or closes the menu (so
does MENU).

## Settings

`App/SuperMario64/data/sm64_display.cfg`, one `key=value` per line:

| Key | Default | Meaning |
|---|---|---|
| `threads=` | `2` | `1` draws on one core only (for an A/B on the device) |
| `fps=` | `60` | `30` shows one picture for each frame of the game, as on the N64 |
| `cpuclock=` | (the model's) | the CPU clock in MHz: 1500 on the Mini and the Mini Flip, 1800 on the Mini Plus by default; `0` leaves it as the OS set it |
| `hwblit=` | `0` | experimental: `1` the Mini's 2D engine (MI_GFX) doubles and turns each frame onto the panel instead of the CPU, the same picture (only where a check at start finds its output identical to the CPU's, pixel for pixel); `2` its smooth scaler (a softer picture; also fills a Mini v4 / Flip panel). Anything the engine can't do leaves the CPU drawing, with one `hwblit:` line in `console.log` saying why |

Environment variables for testing (set them in `launch.sh`): `SM64_THREADS=1|2` and
`SM64_CPUCLOCK=<MHz>` override the file; `SM64_BETWEEN=0` is `fps=30`, `SM64_BETWEEN=1` turns the second picture on; `SM64_ROTATE=0` draws the picture unturned (the MinUI launcher
sets it: MinUI's SDL turns the panel itself); `SM64_MIYOO_MODE=640x480` forces the panel mode;
`SM64_PANEL_CHECK=1` checks the first 30 presented frames against a scalar reference (the log says
how many pixels differ); `SM64_HWBLIT=0|1|2` (or `MIYOO_HWBLIT`, the same for every game that has it)
overrides `hwblit=`; `SM64_PANEL_TIME=1` logs the present's average time every 300 frames (`CPU`, or
`2D engine`: the time to hand the frame over, the engine finishing on its own before the flip); `SM64_SPLIT=<px>` is the smallest triangle (in pixels of area) shared with the
second core (default 64, with at least 4 rows); `SM64_FILLROWS=0` draws the triangles
without a texture (the fades to and from white or black, shadows) one pixel at a time, as before; `SM64_LOG=0` keeps the output on the terminal;
`SM64_PANEL=0` paces the game by the CPU's clock and shows a picture as soon as it is drawn, for more or fewer
refreshes of the panel by turns (on, the default, each of a frame's two pictures stays up for one refresh, or a single
picture for two, an even 30; in the European game a frame lasts two or three refreshes by turns; and the buttons are
read just before the frame is played);
`SM64_OUTFREQ=<Hz>` is the sound's output rate (default 48000, the OS mixer's own rate, so the game's
32 kHz mix is resampled once, in the game; `32000` hands it to the OS as before).

Both cores draw the scenery together from a queue, by bands of 16 lines, while the display list is still being read
(`hh_rowq.h`; the same pictures). The PERF lines in `console.log` (every 25 s) end with its counts, e.g. `| mt on queue 1500 jobs
990000, second core 62% px, waited 180.0 ms, full 12`: how often it was emptied, the triangles that went through it, the second core's share
of the pixels, how long the game thread waited for it in all, and how often there was no place left. The line starts with
`work X ms avg (iter Y ...) rendered N/M`: work is the time a frame takes without the pacing sleep, so
under 33.3 ms means 30 fps with room, over it means the game plays a little slower. The `TWO pictures`
line below it counts the frames drawn twice and those drawn once, and why.

Each part of the second core's work has its own switch (`=0`: as before, for an A/B):
`SM64_QUEUE` (the queue; `0`: one triangle at a time), `SM64_TWOFB` (two targets, so that a picture begins while the last
one is copied out), `SM64_PRESJOB` (the copy, doubling and depth clear on the second core; `1`: by the worker), `SM64_AUDIOJOB` (the frame's
sound there), `SM64_CRACKSPLIT` (the crack scan on both cores), `SM64_SPLITREF` (a share that hands a
row back goes on with its other rows), `SM64_SPLITEDGE` (keeps two cores from ever writing the same
pixel: leave it on).

**A/B on the device without a computer:** put `bench=1` in `App/SuperMario64/data/sm64_bench.cfg` and
play normally (a heavy level such as Jolly Roger Bay or Bob-omb Battlefield is best) for a few minutes.
The PERF lines then come every 5 s and alternate `bench all-on` with one switch off: `mt-off` (one
core, as `threads=1`), `presjob-off`, `audiojob-off`, `cracksplit-off`, `splitref-off`. Compare each
OFF window's `work` with the all-on windows next to it. Delete the file to go back to normal.

## Building

Needs the union Miyoo Mini toolchain (GCC 8.3, glibc 2.28, the device's SDL 1.2 in the sysroot) at
`/opt/miyoomini-toolchain` (or `MIYOO_TOOLCHAIN`), the decomp's data (`sh tools/decomp_data.sh`) and
your ROM as `port/baserom.us.z64` (the decomp's build extracts textures and sounds from it; none of
that ships):

    cd port && make PLAT=miyoo -j4                  # build/us_miyoo/sm64, assets.bin, recipes.bin
    make PLAT=miyoo assets-recipes                  # only when the asset layout changes (slow)
    cd .. && sh tools/build_miyoo.sh                # SuperMario64-miyoo.zip + the release gates
    PERSONAL=1 sh tools/build_miyoo.sh              # SuperMario64-miyoo-PERSONAL.zip: your ROM inside

`tools/build_miyoo.sh` runs the release gates on the files that ship: every compiled
source is tracked in git, the asset region carries no bytes, every code pointer in the game data lands
on a function, no library variable is copied into the save-state region (glibc's stdio aside), nothing
matches the ROM (the leak scan), no host paths or authoring metadata, only the listed files; then the
zip's own listing. The PERSONAL zip holds your ROM as `App/SuperMario64/rom.z64`: keep it to yourself.

## Where the code is

- `port/kit/platform/miyoo_panel.c/.h`, `miyoo_menu.c`, `miyoo_font.h`, `miyoo_worker.c/.h`,
  `miyoo_clock.c/.h`: the modules of the shared Miyoo kit, as they are: the panel and paths, the
  menu, the second core, the CPU clock.
- `MIYOO` blocks in the platform files:
  - `src/hh/gfx_soft.c`: the second core's row split (`raster_tri`'s NEON rows, `tri_rows`) and the
    PERF line's `mt` counts
  - `src/hh/gfx_sdl12.c`: 320x240, the present (the 32-bit frame straight to the panel), MENU,
    SIGTERM, the worker, `sm64_display.cfg`
  - `src/hh/hh_main.c`: the data folder and log, the clock
  - `src/hh/assets_handheld.c`: the ROM search, and the first-start screen in the menu's font
  - `src/hh/audio_sdl.c`: video before audio, the sample rate SDL grants
  - `src/hh/controller_sdl.c`: buttons
  - `kit/platform/savestate.c`: the power-off is SIGTERM's auto save
- `HANDHELD` and `MIYOO` are both defined for the Miyoo build; everything outside the `MIYOO` blocks is
  the common handheld code.
- `miyoo/`: the packer and its templates (the shared Miyoo kit) and this port's `game.json`.
