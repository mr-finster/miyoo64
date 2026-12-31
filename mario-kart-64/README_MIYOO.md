# Mario Kart 64 on the Miyoo Mini

A port of Mario Kart 64 to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), with a
software renderer, save states and an in-game menu. **There is no game data in it.** It builds
everything from your own US ROM the first time you run it.

**Status:** version 1.1.12; what changed in each version is in the [changelog](../CHANGELOG.md). It
plays well on a Mini Plus with Onion. One-player races show up to 60 pictures a second, the rest 30.

## How it works on the Mini

- **Screen:** the game draws at 320x240, the N64's own width, and each frame is doubled to fill the
  640x480 panel. On a bigger panel (752x560 on the Mini v4 and the Flip) the picture is scaled up to
  fill the screen; `MK64_FLIPFILL=0` in `launch.sh` shows it at 640x480 with black borders.
- **Power:** when the OS shuts the game down (the power button, or any
  kill), the game saves the auto save and quits, and the next start asks RESUME GAME or NEW GAME,
  the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or 50 s with no button, writes the auto save first, so RESUME
  GAME brings you back even if the Mini then powers itself off while asleep (`MK64_SLEEPSAVE=0` in
  launch.sh turns it off; [Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports (GoldenEye's `miyoo_menu.c`): RESUME, SAVE STATE,
  LOAD STATE, CONTROLS, EXIT GAME, in a built-in 8x8 font at 640x480. Volume and brightness are left
  to the OS. Notices like SAVED SLOT 1 show in the top-left corner for two seconds.
- **Two cores:** the Mini has two Cortex-A7s. The game runs on the first,
  and the second draws half of every big 3D triangle (its odd rows) while the first draws the
  other half, and shows the frames. The picture is the same pixel for pixel either way (see
  "The second core" below); `threads=1` in the settings file goes back to one core.

## Install

1. Unzip `MarioKart64-miyoo.zip` onto the SD card's root (let it merge with the folders there).
2. Put your ROM in `Roms/N64/`. It must be **Mario Kart 64 (USA)**, SHA-1
   `579c48e211ae952530ffc8738709f078d5dd215e`, as `.z64`, `.v64` or `.n64`, with any file name.
   The game also takes `App/MarioKart64/rom.z64`, and looks anywhere on the card down to two
   folders deep.
3. Start **Mario Kart 64**. The first start builds the game data
   (`App/MarioKart64/assets.bin`, about 13 MB). Later starts skip that step.

The same zip works on every Miyoo OS. The game itself is in `App/MarioKart64/`, and every other
entry only starts that folder, so they all share one copy and one save folder:

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/MarioKart64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Mario Kart 64.port`, `Roms/PORTS/Imgs/Mario Kart 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Mario Kart 64 (MK64)/`, `Emus/miyoomini/MK64.pak/` |
| Allium | Apps | `Apps/Mario Kart 64.pak/` |

The Ports entry needs Onion's Ports Collection (Apps > Package Manager > Verified). If it doesn't
show after the update, run `~Import ports` at the bottom of the Ports list (it keeps this entry) or
delete `Roms/PORTS/Shortcuts/Shortcuts_cache6.db`. The zip also makes an empty `Roms/PORTS/Games/`,
which that import needs; nothing of the game is copied there.
Allium also lists Onion's `Roms/PORTS` (as Ports Collection), where this entry starts nothing: on
Allium, start the game from Apps.

Folders for other OSes just sit unused. Everything the game writes stays in
`App/MarioKart64/`: `assets.bin`, the settings, `console.log` from the last session plus the two
before it, and in `data/` the save states, the auto save, and `launch.log` and
`games_launch.log`, which record each start.

Builds before 2026-10-12 also put a Games entry on Onion (`Emu/MARIOKART64/`, `Roms/MARIOKART64/`);
this zip no longer has it (the game is in Apps and Ports), so delete those two folders when you
update, or the game is listed twice.
The first Ports entry (also 2026-10-12) sat in `Roms/PORTS/Shortcuts/_N64/`: delete that folder too.

The zip comes from `miyoo/tools/miyoo_pack.py` (shared by all the ports, from the shared Miyoo kit) with this port's `miyoo/game.json`. Given `--rom`, it checks the dump and puts it in as
`App/MarioKart64/rom.z64`, the zip a ROM-builder page hands back.

## Controls

| Miyoo | Does |
|---|---|
| D-pad | steer |
| A | accelerate |
| B | brake / reverse |
| R1 or X | hop / power slide |
| L1 or Y | use item |
| L2 | music volume; OPTION on the main menu (N64 L) |
| R2 | switch the race HUD (C-right) |
| SELECT | camera near or far (C-up) |
| START | pause |
| MENU | the game menu (resume, save/load state, controls, exit) |

In the menu: up and down pick an entry, left and right change the slot, A or START selects, and
B backs out of a confirmation or closes the menu (so does MENU).

## Settings

An optional settings file, `App/MarioKart64/mk64_display.cfg`, takes one `key=value` per line:

| Key | Default | Meaning |
|---|---|---|
| `rotate180=` | `1` | `0` draws the picture unturned, for an SDL that turns the panel itself |
| `fps=` | `60` | `30` shows one picture for each frame of a race, as on the N64; `60` adds the one halfway between two frames when there is time to draw it |
| `threads=` | `2` | `1` draws on one core only, as before (for an A/B on the device) |
| `cpuclock=` | (the model's) | the CPU clock in MHz: 1500 on the Mini and the Mini Flip, 1800 on the Mini Plus by default (the stock clock is 1200), `0` leaves it as the OS set it; put back when the game quits |
| `unsquish3d=` | `1` | `1` draws the 3D at its true shape; `0` is the older squeezed view |
| `hud=` | `1` | `1` draws the race HUD at its true shape; `0` is the older squeezed HUD |
| `neon=` | on | `0` turns off the ARM NEON speed-ups (for troubleshooting only) |

Environment variables for testing (set them in `launch.sh`):
- `MK64_MIYOO_MODE=640x480` forces the panel mode.
- `MK64_ROTATE=0` or `1` overrides `rotate180=` (the MinUI launcher sets 0: MinUI's SDL turns the
  panel itself).
- `MK64_FILLROWS=0` draws the triangles without a texture (the sky's colours in a race, shadows) as before, not eight pixels
  at a time.
- `MK64_LOG=0` keeps the output on the terminal.
- `MK64_THREADS=1` or `2` overrides `threads=`.
- `MK64_CPUCLOCK=<MHz>` overrides `cpuclock=`.
- `MK64_WATCHDOG=<s>`: the stall report after that many seconds without a picture (default 3; 0
  turns it off). See "If it freezes" below.
- `MK64_SPLIT=<px>` is the smallest triangle (in pixels of area) shared with the second core
  (default 64; with at least 4 rows).
- `MK64_OUTFREQ=<Hz>` is the sound's output rate (default 48000, the OS mixer's own rate, so the game's
  mix is resampled once, in the game; `32000` hands the OS 32 kHz as before).

## Building

`docker/Dockerfile` installs the union Miyoo Mini toolchain (the one Onion and MinUI build with: GCC
8.3, glibc 2.28, and the device's SDL 1.2 in the sysroot) at `/opt/miyoomini-toolchain`. Build the
image once, then:

    ./dev.sh 'cd /work/base-psp && make -f Makefile.handheld PLAT=miyoo -j8'
    ./dev.sh 'sh /work/build_miyoo.sh'          # MarioKart64-miyoo.zip + the release gates

`recipes.bin` needs recipes for this build's asset layout. With no
`tools/handheld/recipes_miyoo.json`, the build uses `tools/handheld/recipes_handheld.json`, and `emit_recipes.py`
compares the layout id. If the layout differs, the build stops and asks for:

    ./dev.sh 'cd /work/base-psp && make -f Makefile.handheld PLAT=miyoo assets-recipes'

which writes `tools/handheld/recipes_miyoo.json` (numbers only, safe to commit).

**A card-ready copy for yourself** (your ROM goes inside, so there's nothing else to copy):

    docker build -t mk64hh:build docker/    # once
    ./dev.sh 'cd /work/base-psp && make -f Makefile.handheld PLAT=miyoo -j8 && PERSONAL=1 sh /work/build_miyoo.sh'

Unzip `MarioKart64-miyoo-PERSONAL.zip` onto the card's root. It contains your ROM (as
`App/MarioKart64/rom.z64`), so keep it to yourself (git ignores it).

`build_miyoo.sh` runs the release gates: provenance, NOBITS asset region,
no libc variables in the save-state region, the ROM leak scan, no host paths, and only the files
`miyoo/game.json` lists. The packer refuses authoring metadata or host paths in anything it zips.

## Where the code is

- `base-psp/src/port/sdl/miyoo_video.c/.h`: the 320x240 surface, and the 2x scale to the
  32 bpp panel, turned 180 degrees.
- `base-psp/src/port/sdl/miyoo_menu.c`, `miyoo_font.h`: the menu, the resume prompt and the notices,
  ported from GoldenEye's so every Miyoo port has the same menu.
- `base-psp/src/port/sdl/miyoo_worker.c/.h`: the second core (the shared Miyoo kit, the same
  file in every port): one worker thread on core 1, the game thread on core 0, a handoff that
  spins briefly before sleeping.
- `MIYOO` blocks in the existing platform files handle the rest:
  - `gfx_soft.c`: the row split (`raster_tri`), and the PERF line's `mt` counts
  - `controller_sdl.c`: buttons
  - `gfx_sdl12.c`: MENU and SIGTERM; starts the worker and moves the present thread to core 1
  - `assets_handheld.c`: ROM search, and the first-start screen in the menu's font
  - `savestate.c`: no OS resume; keeps glibc's stdio across a load
  - `audio_sdl.c`: uses the sample rate SDL grants
  - `main.c`: data folder and log
- `HANDHELD` is defined for the Miyoo build too: everything else is the shared platform layer.

## The second core

Both cores draw a picture together while the game thread (core 0) is still reading its display list. What
is to be drawn, the 3D and the flat pictures of the menus and the race display, goes into a queue (`hh_rowq.h`), in the display list's order, and the
screen is divided into bands of 16 lines. The worker (core 1) takes a band nobody has, draws in it what has come since it was
last looked at, and goes on to the next; the game thread does the same once the display list is read, or when the queue is
full. A pixel is in one band, so it is written in the same order as on one core, by the same code from the same
values: the pictures are the same to the bit. The present thread is on core 1 too; while it doubles a picture onto the panel the
worker leaves that core to it. Before 1.1.12 one triangle at a time was shared, and one core waited for the other at each.
`MK64_QUEUE2D=0`: the flat pictures are drawn by the game thread, after everything in the queue, as before.

The PERF lines in `console.log` end with the counts, e.g. `| mt on queue 1500 jobs 520000, second core 60% px, waited 180.0 ms,
full 12`: how often the queue was emptied (once a picture, or a little more), the triangles and flat pictures that went through it, the worker's share of the
pixels, how long the game thread waited for it at those ends in all, and how often there was no place left. `threads=1` (or
`MK64_THREADS=1`) prints `mt off` and draws exactly the same frames. `MK64_QUEUE=0` shares one triangle at a time as before; `MK64_SPLIT`
counts only then.

## Speed

- **The CPU clock.** The game runs the CPU at 1500 MHz on the Mini and the Mini Flip, and 1800 MHz
  on the Mini Plus (the stock clock is 1200 MHz; Onion's own ceilings for its heaviest cores are
  1600 and 1900), by the same PLL sequence as Onion's `cpuclock`, and puts the clock and governor
  back when it quits (also after a crash). `console.log` says `clock: 1200 -> 1500 MHz (model 283;
  ...)`. `cpuclock=` in the settings file picks another clock, `cpuclock=0` leaves it alone. A game
  killed outright (not quit) leaves the clock up until the OS sets it again.
- **Frame rate: the game runs at the console's 30 frames a second, and a one-player race shows 60 pictures.**
  MK64 makes a frame for every two 60 Hz logic ticks (`gTickSpeed = 2` in one-player races, 2 to 4 in
  split screen), and much of what moves (animations, the camera, the HUD, effects) steps once per
  frame, so the game itself stays as it is. Each frame of a race is drawn twice: first with the
  camera and everything in the course halfway from the frame before (`src/port/gfx/between.c`), then
  as the game made it, one refresh of the panel apart. Nothing is blended, so nothing ghosts. The
  HUD's numbers and the characters' poses still step 30 times a second, and a race is shown one
  refresh (17 ms) later than before. When there isn't time for both pictures the game goes back to
  an even 30 until there is; a single frame that takes too long only has one picture. Split screen, menus and the pause screen are as they were. `fps=30` in
  the settings file turns it off; the TWO line in `console.log` counts the frames of each kind.
- **Both cores** draw the 3D (see "The second core" above).
- **The speed round** (`fastrows=`, `spanvec=`, `shadepx=`, `zskip=`, `wraprr=`, the
  same pixels either way, all on) runs on both cores' rows. On the Mini it is unmeasured. `speedbench=1` in the settings file cycles them per PERF
  window (AB lines in console.log) for a device A/B; a race drifts, so read many windows.

## Save states and sound

- **A state keeps the game's save:** after a load the card's `eeprom.bin` goes back over the state's
  copy when it is newer, so loading an older state never rolls back records or cups, nor writes old
  progress over newer (`MK64_SAVEREAPPLY=0`: as before). console.log says `eeprom: ...` after each load.
- **No click:** the sound fades out (3 ms) and back in (10 ms) around the menu, a load and an empty
  buffer, at whatever rate the Mini's SDL grants (`MK64_DECLICK=0`: as before).
- **After a load the renderer starts clean** (`MK64_LOADSYNC=0`: as before), and at boot its depth flags
  match its cache (`MK64_BOOTSYNC=0`). **RESUME GAME shows no boot frames** before the state loads
  (`MK64_LOADPIC=0`: as before).

## The panel's clock

The game waits for the panel, not for the CPU's clock: each picture stays up for two refreshes, an even 30, and the
buttons are read just before the frame is played, not one frame earlier. `MK64_PANEL=0`: the CPU's clock, each picture
as soon as it is drawn, for more or fewer refreshes by turns, as before. The PERF block's `SHOWN refreshes` line in
console.log counts for how many refreshes the pictures stayed up.

## If it freezes

A watchdog thread (`src/port/sdl/miyoo_watchdog.c`, the same as Diddy Kong Racing's) watches the
pictures. Once the first one is up, if none follows for 3 seconds outside the menu, it writes a
block of `WATCHDOG` lines to `console.log` and syncs it to the card: what the game thread is
waiting on (its own code, the worker's rows of a triangle, the present thread) with the loop's
stage, iteration and game state; the second core's handoff (jobs handed and done, which side is
asleep, the job it runs); the present thread (waiting, drawing, flipping); the audio ring and the
backstop mixer; each thread's program counter (`addr2line -f -e mk64 <pc> <lr>`); every thread of
the game from `/proc` (state, CPU time, cores, the kernel function it sleeps in); and every running
or real-time process on the device. Again every 10 seconds while it lasts (three blocks at most);
at 6 seconds one recovery step (`WATCHDOG recovery`: the handoff woken, every thread allowed on
both cores), and `WATCHDOG over` says when pictures came back. Please send `console.log` from any
freeze. (MK64's own `STALL <n> ms:` lines are slow frames, not freezes.)

## Things to check on a new OS

- **The picture is upside down:** set `rotate180=0` (or `MK64_ROTATE=0` in that OS's launcher).
- **It doesn't start:** look in `App/MarioKart64/data/`. No `games_launch.log` means the OS never
  ran the launcher; a `launch.log` with no fresh `App/MarioKart64/console.log` means the game
  didn't start.
- **No sound:** `console.log` shows the rate SDL granted (`audio: SDL out ... Hz`), and
  `launch.log` shows whether `libpadsp.so` was preloaded.
