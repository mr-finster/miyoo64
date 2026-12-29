# Majora's Mask on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), built on the
[zeldaret/mm](https://github.com/zeldaret/mm) decompilation. It uses a software renderer and has save
states and a first-start data builder. **There is no game data in it.** It builds everything from your
own USA ROM the first time you run it.

**Status:** version 1.0.21, a beta. It plays on the Mini (OG, 640x480) with Onion from Apps at the game's own 20
fps; test builds have been played on that device. Players have run it on a Mini Plus and a Mini Flip too. The
Mini v4, and Onion's Ports list, MinUI, Allium and spruce, still need a first run. Known issues:
[README.md](README.md#known-issues).

## How it works on the Mini

- **Screen:** the game draws at 320x240, the N64's own size. On a Mini each frame is doubled to fill the
  640x480 panel. On a Mini v4 or Mini Flip it is drawn at the panel's full height. Either way it is
  turned 180 degrees, as the panel is mounted.
- **Frame rate:** gameplay runs at 20 updates a second and the pause menu at 30, as on the N64. Frames are drawn in
  between, so that it shows at 30 fps (on by default; MENU > OPTIONS > PICTURE > 30 FPS turns that off). Frames go to
  the panel on its refresh, so they come out evenly.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the
  auto save and quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or 50 s with no button, writes the auto save first
  (`MM_SLEEPSAVE=0` in launch.sh turns it off; [Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS,
  OPTIONS and EXIT GAME, in a built-in 8x8 font. Volume and brightness are left to the OS.
- **Saves:** the in-game saves (owl statues, the Song of Time) go to `data/mm-flash.bin`, written off
  the frame. A copy that fails the game's own checksum is kept aside as `mm-flash.bin.bad-<time>`.
- **First start:** screens while it looks for the ROM and builds the data, in the menu's font. They
  are full screen on a Mini v4 or Mini Flip too.
- **Both cores:** the two cores share the rows of every 3D triangle, with the same picture pixel for
  pixel.

## Install

1. Unzip `MajorasMask-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in the game's folder as `App/MajorasMask/rom.z64`. It must be **The Legend of Zelda:
   Majora's Mask (USA)**, SHA-1 `d6133ace5afaa0882cf214cf88daba39e266c078` (the .z64 byte order); .v64 and
   .n64 dumps work too. The game also looks in `Roms/N64/` and anywhere on the card down to two folders
   deep, under any file name. Other versions are refused with a message.
3. Start **Majora's Mask**. The first start checks the ROM and builds the game data into
   `App/MajorasMask/data/` (about 49 MB), once.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/MajorasMask/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Majora's Mask.port`, `Roms/PORTS/Imgs/Majora's Mask.png` |
| MinUI, MyMinUI | the home screen | `Roms/Majora's Mask (MM)/`, `Emus/miyoomini/MM.pak/` |
| Allium | Apps | `Apps/Majora's Mask.pak/` |

Everything the game writes stays in `App/MajorasMask/data/`:
- the game data it built;
- the in-game save (`mm-flash.bin`);
- the save states and the auto save;
- `console.log` from the last session;
- `launch.log` and `games_launch.log`, which record each start.

**Updating:** unzip the new zip over the old one. The in-game save carries over. Save states and the auto
save belong to the build that made them: an auto save from an older version is kept aside as
`state_quick.sav.rejected`, not loaded. If the new version needs different game data, the next start
rebuilds it from your ROM (`data/mm_pack.id` records which data it is), so keep the ROM on the card.

## Controls

| Miyoo | N64 |
|---|---|
| D-pad | Stick (fine aim in first person and aiming, below) |
| A / B | A / B |
| L1 | Z (target) |
| R1 | R (shield) |
| X / Y | C-left / C-down |
| R2 | C-right |
| L2 | C-up (first person, Tatl) |
| START (tap) | START (pause) |
| START + R1, or START + up | C-up |
| START + left / down / right | C-left / C-down / C-right |
| START + L1 | L (the minimap on/off) |
| MENU | the game menu (resume, save/load state, controls, options, exit) |
| SELECT | with MENU > OPTIONS > CONTROLS > STYLE: MODERN (below), C-left, as X jumps |

While you play an instrument, the d-pad is the four C notes and A is A. B puts it away.

**Modern controls:** MENU > OPTIONS > CONTROLS > STYLE (`controls=` in `debug.cfg`, ORIGINAL by default): MODERN
gives Link a jump on X (C-left moves to SELECT, and stays on START + left) and turns off the automatic jump and
ledge grab at edges; A held after a roll runs faster, and a roll or a landing goes straight into the run; A again
near a roll's end rolls again, and the d-pad steers rolls and, a little, jumps. Only Link and the Fierce Deity get
them: Deku, Goron and Zora Link keep the N64's controls (X is C-left for them), as their A, their edges and their
water work their own way. Each part has its own key too (SETTINGS.md), to try them one at a time. Pad replays
(`MM_PAD_PLAY`) don't carry the X jump.

**Fine aim:** in first person and while aiming (the C-up look, the bow and its magic arrows, the hookshot,
Deku bubbles, Zora fins), the d-pad starts as a small push of the stick, 20% of full tilt, for the first
quarter second, then eases up to full tilt at one second. A tap nudges the aim by about 0.4 degrees (7.9
before); holding turns as fast as before. Walking, menus and every other view are unchanged (full tilt). The
port has no walk or half-stick button. For the same reason the ocarina has no pitch bend (no song needs it).

## Settings (in `launch.sh`)

MENU > OPTIONS changes the controls' style, the fine aim, the dialog text, the HUD filter, the sound's fades and 30
fps, and keeps them in `data/debug.cfg` ([SETTINGS.md](SETTINGS.md)). The variables below go in `launch.sh`.

30 fps (on by default since 1.0.21; MENU > OPTIONS > PICTURE > 30 FPS, or `fps30=0` for the N64's 20; it works at once, in the
middle of the game; what you had set there before still counts): the game still updates 20 times a second, so its speed is the same, and the frames in between are drawn with
everything that moves blended between two updates. Easiest to see when the camera turns or Link runs past a wall. The
clock and the other flat signs, the textures that change and the pause menu look as before.
Each picture is held by the panel's vsyncs, so it follows the panel's real rate (59.7 Hz on the Mini Plus). Where
three pictures don't fit in two updates, it steps down gradually (26.7, 25, 24, 23.3 fps) and only then to 20, and it
is back at 30 within half a second when they fit again; `OOT_FPS30STEPS=0` goes straight from 30 to 20.
`console.log` says how it goes: its `PERF fps` line, every 10 seconds, is near 30 with it on and near 20 with it off.
A new camera angle, a thing that is put somewhere else and the change into first person are not blended. If something
jumps or flickers out of place, tell us where (place and time of day).

- `MM_ROTATE=0`: draw the picture unturned, for an SDL that turns the panel itself (the MinUI launcher
  sets it).
- `MM_CPUCLOCK=<MHz>`: the CPU clock while the game runs. `0` leaves it as the OS set it.
- `MM_THREADS=1`: draw on one core.
- `MM_STEALROWS=0`: a big triangle is cut once in the middle for the two cores, as before 1.0.12 (default `4`: its
  rows are taken four at a time from both ends, each core from its own end, so the core that is ahead draws more).
- `MM_BATCHBAND=0`: only a big triangle's rows are shared by the two cores, as before 1.0.12 (default `8`: every 3D
  triangle's rows wait after its set-up and both cores draw them together in bands of 8 rows from both ends, each band
  in the game's order; the picture is the same). `MM_BANDCARRY=0`: what waits is drawn at the end of each batch of
  triangles rather than when something next needs the picture. `MM_STREAMDRAW=0`: those triangles are drawn only
  when the picture is needed (default `1`: the second core draws them one after another while the first goes on
  reading the game's display lists; the picture is the same).
- `MM_SKYRUNS=0`: the sky tested pixel by pixel where the world covers it, as before 1.0.12 (default: skipped 16
  pixels at a time).
- `MM_SKYLERP=0`: the sky's tint (Majora's Mask's sky is a texture tinted by the time of day, not a plain texture
  as Ocarina of Time's) in the general pixel loops, as before (default: in its own NEON rows; the picture is the same).
- `MM_SKYZ=0`: the sky drawn first, everywhere, as before (default: kept and drawn last, only where the depth buffer
  says nothing covered it; the picture is the same).
- `MM_ABFRAME=1`, with `MM_SKYRUNS=ab`, `MM_STEALROWS=ab`, `MM_BATCHBAND=ab`, `MM_BANDCARRY=ab` or `MM_STREAMDRAW=ab`: that switch off and on in turn, frame by frame, and an ABF line in
  `console.log` with each one's drawing time (for measuring; the pixels are the same either way).
- `MM_SLEEPSAVE=0`: no auto save before sleep.
- `MM_PACE=0`: frames go up when they are drawn rather than on the panel's refresh.
- `MM_FINEAIM=0`: no fine aim, the d-pad at full tilt when aiming too (as before 1.0.8).
  `MM_FINEAIMPCT=<5..100>` sets where it starts (default 20, percent of full tilt) and
  `MM_FINEAIMMS=<ms>` when it reaches full tilt (default 1000).
- `MM_OUTFREQ=<Hz>`: the sound's output rate (default 48000, the OS mixer's own, so the game's 32 kHz is
  resampled once, in the game; `32000` hands the OS 32 kHz as before 1.0.9).
- `MM_ZRECT=0`: the Lens of Truth as before 1.0.10, the things it reveals drawn on the whole screen instead of
  only inside its circle.
- `MM_SUNWHOLE=0`: the sun drawn from gSunDL's three strips as before 1.0.14 (a grid of small suns).
- For testing (the picture and the game are the same; off by default):
  - `MM_PAD_RECORD=<file>` writes the pad the game reads on each of its frames; `MM_PAD_PLAY=<file>` gives the game
    those pads back, frame by frame, instead of the buttons. With either, the random numbers start from a fixed seed,
    so the same start (`entrance=` in `debug.cfg`) plays the same game: a performance test repeats exactly.
  - `MM_FRAMEHASH=1`: a hash of every finished picture in `console.log` (`FHASH`), to compare two builds or settings
    picture by picture over the same pad replay.
  - `MM_SCALARSTAT=1` (`2`: the fast rows too): which 3D pixels take which row kind, every 300 frames (`SCALAR`).
  - `MM_FIDIAG=1`: with 30 fps, each step change and the draw times every 300 pictures (`FISTEP`, `FISTAT`).
  - `MM_FITEST=1`: with 30 fps, before each update's own picture the one halfway to it, whatever they cost (`OOT_DUMP`
    writes `between_<n>.ppm` and `frame_<n>.ppm`); `MM_FITEST=2`: the usual pictures, but it never steps down.
  - `OOT_PROF=1` (or `prof=1` in `debug.cfg`): the sampling profiler; `OOT_PROF_OUT=<file>`, `OOT_PROF_FROM=<frame>`,
    `OOT_PROF_CORE=0` (only the samples on the game thread's core).
- `MM_FLIPFILL=0`: on a Mini v4 or Mini Flip, keep the 2x picture with a border instead of the full height
  (`OOT_FLIPFILL`, the test builds' name, still works).

## Building

The steps and the release gates: [README.md](README.md#building-the-miyoo-zip).

## Credits

The game code is the [zeldaret/mm](https://github.com/zeldaret/mm) decompilation. The renderer, the
first-start builder and the Miyoo kit come from this project's Ocarina of Time port (itself built
with [z2442/oot-PSP](https://github.com/z2442/oot-PSP)) and are shared with the other ports. The 30
fps, the Modern controls, the light halos, the faster sky and the two cores sharing a frame's rows
are by [cacuracaptors](https://github.com/cacuracaptors) (Kooky). Majora's Mask is Nintendo's; this
project ships none of its data.
