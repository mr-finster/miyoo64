# How it was made

## The approach

17 of the games start from their community decompilation: C source that the decomp project has matched against the original game, function by function. The other 13 (Dr. Mario 64, Mario Party 3, Mega Man 64, Quest 64, Wave Race 64, Kirby 64, Yoshi's Story, Cruis'n USA, Star Wars Episode I: Racer, Rush 2: Extreme Racing USA, San Francisco Rush: Extreme Racing, Pokemon Stadium and StarCraft 64) use none: N64Recomp turns the code in the player's own ROM into C. That code is what runs on the Miyoo. It is compiled for the Mini's ARM CPU, not emulated.

What this project adds around it:

- **A port layer per game.** It stands in for the N64 hardware and OS calls the game expects (threads, timers, controller, cartridge reads, audio), on Linux and the Mini's SDL 1.2.
- **A software renderer.** It descends from the Super Mario 64 PC port's Fast3D and reads the game's own display lists. Its 3D rasteriser is written for the Mini, and it splits each frame's drawing across both cores.
- **A shared kit** for the panel, the in-game menu, save states, the CPU clock and the second-core worker. It is copied into each game.
- **Asset rebuilding on the device.** A game can't ship its data. 9 of the games carry "recipes": offsets, sizes and conversions, numbers only, and on first start they read the player's ROM and rebuild what they need. The others check the ROM and read their data from it, or from a file they make out of it.
- **Packaging.** One packer builds the same zip layout for every game and every Miyoo OS.

## How it's checked against the original game

- **The game's own code is the reference.** Game logic is the decomp's, or the ROM's own code recompiled, so gameplay matches the original. Port changes stay in the port layer, the renderer, or clearly marked handheld fixes.
- **Frame comparisons.** Each game has deterministic test modes (scripted input, fixed timing). Under qemu-arm, a new build's frames are compared byte for byte against the previous build's. A renderer change that's meant to alter the picture is checked against reference frames: the pictures of an exact N64 renderer (angrylion), from the same moment of the game. Fixes listed on the site are checked against the original game's look.
- **A fault found in one game is looked for in all of them.** The games share a renderer and a kit, so a fix goes into every game that has the same code, and each is tested again.
- **Two cores against one.** A game is run with one core and with two, and the pictures have to be the same, pixel for pixel.
- **Release gates.** Before a zip is made, scripts check:
  - provenance: every source file is tracked;
  - no ROM-derived data in the binary or zip (a leak scan matches every file against the ROM);
  - no host paths or metadata;
  - the exact file list.
- **Device runs.** Builds are played on a Miyoo Mini. Each game writes a console log with frame timings, memory use and, on a crash, where it happened.

## Working with AI

The ports were written with Claude Code, Anthropic's coding agent.

- **Agents run headless.** They build, run games under qemu, dump frames and compare them, and repeat until the result checks out.
- **Device testing is human.** Builds go on a real Miyoo. Logs, photos and "this feels wrong" reports come back and drive the next round.
- **Long memory lives in the repo.** Commit messages and code comments are detailed on purpose. They record what was measured, what was tried and why a change is shaped the way it is, so a new session doesn't have to rediscover it.
- **A person does QA and makes the decisions:** what to work on, what's good enough, what ships.

## Working with other people

Seven people have code in Miyoo64. New games and fixes come in as pull requests, and each is built, read and compared with the N64 like our own work. A pull request goes in as it was sent, with its author in the history, and our changes go on top. An idea that helps one game is tried in the others, with the name of the person it came from. Who did what: [Credits](../README.md#credits).

## Problems worth knowing about

| Symptom | Cause | Fix |
|---|---|---|
| Frames late by up to ~10 ms | Any short sleep on the Mini's kernel lasts a full ~10 ms tick | Pacers sleep only waits longer than 12 ms, then yield on the monotonic clock up to the deadline |
| Crash (bus error) on ARM only | Converted data written back to back left some structs misaligned | Converters align every item; crash handlers log the fault address |
| Black screen in the launcher after quitting | SDL 1.2 left the framebuffer console in graphics mode | Every game shuts SDL down on exit, with a watchdog |
| Picture boxed in with a border | The game's own viewport was smaller than the frame | The renderer scales the game's viewport to fill the panel |
| Text drawn as solid blocks | IA16 palette entries read in the wrong byte order | Palette reads match the game's layout |
| Rooms lit from the wrong side in Majora's Mask | A lamp's place was read as a direction | The light is worked out from where the lamp is, as the N64's microcode does it |
| A cloud of smoke in a triangle with hard edges | Two textures made into one had the size of the first, so the second repeated | The one made of both goes as far as the triangle does |
| Gun drawn through walls | A mid-frame depth clear was a no-op in the renderer | Depth is cleared when the game asks for it |
| Game won't start with a ROM whose SHA-1 is right | The copy on the SD card was damaged in transfer | The log shows the data check failing; recopy the file |
| Slow game and choppy sound after the Mini sleeps and wakes | Onion's sleep left the CPU at 400 MHz on wake | A watch thread puts the clock back within a second of waking: [Sleep and wake](SLEEP-AND-WAKE.md) |

## Where to look in the code

| Path | What it does |
|---|---|
| `<game>/miyoo/game.json` | The game's packaging description: folder, files, ROM check |
| `<game>/miyoo/tools/miyoo_pack.py` | Builds the zip for every Miyoo OS (Apps, Onion Ports, MinUI, Allium) |
| `<game>/miyoo/templates/` | `launch.sh` and the per-OS launchers |
| `goldeneye-007/port/hh/gfx/gfx_pc.c` | Display-list interpreter (the Fast3D descendant) |
| `goldeneye-007/port/hh/gfx/gfx_soft.c` | Software rasteriser, with the two cores' sharing of a picture |
| `goldeneye-007/port/hh/gfx/gfx_sdl12.c` | Panel output, input and pacing on SDL 1.2 |
| `goldeneye-007/port/kit/platform/` | Shared kit: menu, save states, CPU clock (and its watch after a sleep), worker thread |
| `goldeneye-007/port/hh/hh_os.c` | The N64 OS layer: threads, timers, retrace |
| `goldeneye-007/tools/build_miyoo.sh` | Build plus release gates |
| `goldeneye-007/tools/leak_scan.py` | Refuses a zip that contains anything matching the ROM |

The other games follow the same shape; each game's README lists its own files.
