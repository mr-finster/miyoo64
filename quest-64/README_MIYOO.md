# Quest 64 on the Miyoo Mini

A port to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip), made by static recompilation of your own ROM
with [N64Recomp](https://github.com/N64Recomp/N64Recomp). No decompilation is used. It uses a software renderer and
has save states. **There is no game data in it.** It reads the game's data from your own USA ROM.

**Status:** version 1.0.1, a beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game draws its 320x240 N64 picture and the Mini scales it to the panel, nearest-neighbour. On a Mini
  v4 or Mini Flip it fills the panel's full height.
- **Speed:** the game runs at the N64's own pace. Outside its logos and title it makes 30 frames a second, and the Mini shows
  60 pictures: each frame is drawn twice, first with the camera and everything in it halfway from the frame before, then as the
  game made it. Nothing is blended, so nothing ghosts. Moving textures still change 30 times a second. When there isn't time for
  both pictures, the game goes back to an even 30 until there is (a single frame that takes too long only has one picture). Heavy views (the villages, battles, the camera looking
  down in the fields) mostly stay at 30, and may drop below that. `fps=30` turns it off (below).
- **Power:** when the OS shuts the game down (the power button, or any SIGTERM), the game saves the auto save and
  quits. The next start asks RESUME GAME or NEW GAME, the same as EXIT GAME in the menu.
- **Sleep:** a POWER press to sleep, or a while with no button, writes the auto save first. A sleep save cut off by a
  flat battery is kept if it was written whole ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Menu:** the same menu as the other Miyoo ports: RESUME, SAVE STATE, LOAD STATE, CONTROLS and EXIT GAME. EXIT GAME
  shows SAVING... PLEASE WAIT while it writes.
- **Saves:** the game's own saves (the N64's Controller Pak, written at inns) go to `data/controller_pak.mpk`. Save
  states are separate and only load in the build that made them.
- **CPU:** 1500 MHz on the Mini and the Mini Flip, 1800 MHz on the Mini Plus.

## Install

1. Unzip `Quest64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/Quest64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **Quest 64
   (USA)**, SHA-1 `91b96e938c6d91699057fad91d726ee5a23ce33a` (the .z64 byte order), 16 MB. Any byte order works.
3. Start **Quest 64**. The first start finds and checks the ROM, once, with a bar on the screen. A `rom.z64` in
   `App/Quest64/` is used where it is, so leave it there. A ROM from anywhere else is copied to
   `App/Quest64/data/q64.z64`.

| OS | Where it shows up | From the zip |
|---|---|---|
| Onion, Red Onion, the stock OS, spruce | Apps | `App/Quest64/` |
| Onion or Red Onion, with the Ports Collection | Ports | `Roms/PORTS/Shortcuts/Quest 64.port`, `Roms/PORTS/Imgs/Quest 64.png` |
| MinUI, MyMinUI | the home screen | `Roms/Quest 64 (Q64)/`, `Emus/miyoomini/Q64.pak/` |
| Allium | Apps | `Apps/Quest 64.pak/` |

Everything the game writes stays in `App/Quest64/data/`: the ROM copy, the game's saves (its Controller Pak: `controller_pak.mpk`, the usual 32 KB .mpk layout),
the save states and the auto save, the button layout from MENU > CONTROLS (`controls.cfg`), `console.log` from the last
session (its first line names the build, `SESSION q64 Quest 64 1.0.1 version <commit> ...`) and `launch.log`.

**Updating:** unzip the new zip over the old one. The game's saves carry over. Save states and the auto save belong to
the build that made them.

## Controls

[README.md](README.md#controls). In the game menu, up and down pick an entry, and left and right change the slot. A or
START selects; B or MENU backs out.

## Settings

In `App/Quest64/data/debug.cfg`, one `name=value` per line (the `Q64_` ones also in `launch.sh`):

| Setting | Default | What |
|---|---|---|
| `Q64_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `Q64_PANEL` | 1 | `0`: a picture goes up as soon as it is drawn, for more or fewer refreshes of the panel by turns. With `1` each one that is ready in time stays up for as many as the game gives it (two is an even 30, one is 60); it goes up at most one refresh (17 ms) later |
| `Q64_OUTFREQ` | 48000 | the sound's output rate in Hz: the OS mixer's own, so the game's rate is resampled once, in the game |
| `fps=30` | | 30 pictures a second in play, as on the N64; without it 60, when there is time for them |
| `Q64_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |

## Credits and licence

The game's code is translated from your ROM by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and
contributors, MIT); `hh/recomp/recomp.h` is from it. The analysis that feeds it (`tools/q64recomp`) is this project's
own. The renderer, the Miyoo kit and the save states come from this project's other ports and are shared with them. This
port's own code is MIT, as the rest of the project ([LICENSE](../LICENSE)). Quest 64 belongs to its rights holders; this project
ships none of its data and is not connected to any rights holder or to Miyoo.
