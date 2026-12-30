# Pokemon Snap on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), built on the
[ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap) decompilation. It uses a software renderer and has save
states. **There is no game data in it.** It reads everything from your own USA ROM.

**Status:** version 1.0.2, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its N64 picture (320x240) and the Mini doubles it to the panel. On a Mini v4 or Mini Flip
  it fills the panel's full height. It is turned 180 degrees, as the panel is mounted.
- **Speed:** the game runs at the N64's pace (30 frames a second in the courses, from the same 60 Hz retrace count), and the
  Mini shows 60 pictures where it can: each frame is drawn twice, first with the camera and everything in it halfway from the
  frame before, then as the game made it. Nothing is blended, so nothing ghosts. Moving textures, such as water, still change
  30 times a second. When there isn't time for both pictures, the game goes back to an even 30 until there is (a
  single frame that takes too long only has one picture). The photos are
  always the game's own pictures. `fps=30` turns it off (below). The CPU clock is raised while the game runs (1500 MHz on a
  Mini and a Mini Flip, 1800 MHz on a Mini Plus) and put back at exit.
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first (sealed once whole on the
  card).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own save and album (the N64 cartridge's 128 KB Flash RAM) go to `data/flash.bin`, in the
  host's byte order (not an emulator's .fla). Save states are separate and only load in the build that made them.
- **Sound:** the game's own mixer (libultra's classic audio), handed to the OS at 48 kHz.

## Install

1. Unzip `PokemonSnap-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/PokemonSnap/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Pokemon Snap
   (USA)**, SHA-1 `edc7c49cc568c045fe48be0d18011c30f393cbaf` (the .z64 byte order), 16 MB. Any byte order works.
3. Start **Pokemon Snap**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/PokemonSnap/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/PokemonSnap/data/snap.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/PokemonSnap/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Pokemon Snap.port`, `Roms/PORTS/Imgs/Pokemon Snap.png` |
| MinUI, MyMinUI | the home screen | `Roms/Pokemon Snap (SNAP)/`, `Emus/miyoomini/SNAP.pak/` |
| Allium | Apps | `Apps/Pokemon Snap.pak/` |

Everything the game writes stays in `App/PokemonSnap/data/`: the ROM copy, the game's save (`flash.bin`), the save
states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last
session (its first line names the build, `SESSION snap Pokemon Snap 1.0.2 version <commit> ...`) and `launch.log`.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/PokemonSnap/data/debug.cfg`, one `name=value` per line (the `SNAP_` ones also in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `SNAP_OUTFREQ` | 48000 | the sound's output rate in Hz (the OS mixer's own) |
| `SNAP_AUDIO` | 1 | `0`: no sound at all (the game's audio thread only reports ready) |
| `SNAP_FLIPFILL` | 1 | `0`: on a Mini v4 / Flip, the 640x480 picture as on a Mini |
| `fps=30` | | 30 pictures a second in the courses, as on the N64; without it 60, when there is time for them |
| `SNAP_STEADY` | 1 | `0`: the intro, title and main menu draw whenever they can, 20 to 60 pictures a second. With `1` a scene that can't hold 60 stays at an even 30 |
| `SNAP_PQ` | 1 | `0`: the cores split each batch of triangles and wait for each other at its end |
| `SNAP_CPUCLOCK` | | the CPU clock in MHz; `0` leaves it alone |

Test switches (not for play): `SNAP_SCENE=<n>` starts in a scene (`include/enums.h`: 0 the Beach), `SNAP_PADSCRIPT`,
`SNAP_DUMP=<dir>` / `SNAP_DUMP_EVERY=<n>` (frames as PPM), `SNAP_EXIT_AT=<retrace>`, `SNAP_NOPACE=1` (unpaced),
`SNAP_ROM=<file>` (no card search), `SNAP_RECIPES=<file>`, `SNAP_OVLRESET=0` (overlays keep their data between
loads: wrong, for tracking down a difference), `SNAP_OVLLOG=1` (every overlay load in `console.log`, not only the first two).

## Credits and licence

The game code is the [ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap) decompilation, which has no licence
file; `decomp.patch` is this port's change to it. The renderer, the Miyoo kit, the OS layer, the audio microcode and
the save states come from this project's GoldenEye 007, Banjo-Kazooie and Pilotwings 64 ports and are shared with them.
