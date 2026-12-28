# StarCraft 64 on the Miyoo Mini

A port to the Miyoo Mini family, made by static recompilation of your own ROM. **There is no game data in it.** It reads
the game's data from your own USA ROM.

**Status:** version 0.9.0, an early beta. Known issues: [README.md](README.md#known-issues).

## How it plays

- **Screen:** the game's 320x240 picture at twice the size, over the whole panel. The menus, 640x480 on the N64, are
  drawn at half that size.
- **Speed:** about 30 pictures a second in play on a Mini Plus.
- **Power, sleep and the menu:** as in the other Miyoo ports here ([Sleep and wake](../docs/SLEEP-AND-WAKE.md)).
- **Saves:** the game's own saves go to `data/flash.bin` and carry over between versions. Save states are separate and
  only load in the build that made them.
- **CPU:** 1500 MHz on the Mini, 1800 MHz on the Mini Plus.

## Install

1. Unzip `StarCraft64-miyoo.zip` onto the SD card's root, letting it merge with the folders there.
2. Put your ROM in `App/StarCraft64/` as `rom.z64`, or in `Roms/N64/` under any name. It must be **StarCraft 64 (USA)**,
   SHA-1 `a36d91b5aac7bb95df0d7de5f9814f5270e25c2b` (the .z64 byte order), 32 MB.
3. Start **StarCraft 64**. The first start finds and checks the ROM, once.

Everything the game writes stays in `App/StarCraft64/data/`: the game's saves (`flash.bin`), the save states, the button
layout from MENU > CONTROLS, `console.log` from the last session (its first line names the build) and `launch.log`.

## Controls

[README.md](README.md#controls).

## Settings

In `App/StarCraft64/data/debug.cfg`, one `SC64_NAME=value` per line:

| Setting | Default | What |
|---|---|---|
| `SC64_FLIPFILL` | 1 | Mini v4 / Flip: `0` gives the 640x480 picture with a border |
| `SC64_CPUCLOCK` | | the CPU clock in MHz, instead of the model's default; `0` leaves it alone |
