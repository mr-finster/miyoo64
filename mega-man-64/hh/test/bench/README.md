# Frame timing on the PC

The Mini's own display code (gfx_sdl12.c, hh_panel.h) in the native 32-bit test build, on a simulated panel, with a small
stand-in for SDL. qemu is too slow to hold real time in a level.

- `link.sh <tree> <game dir> <program> <out>`: after `tools/setup.sh`.
- `run.sh <y|k> <program> <name> VAR=..`: a level, at speed to retrace AT, then in real time.
- `<GAME>_SIMPANEL=59.763` the panel, `_PANEL=0 _SIMTICK=1` the old way (a sleep rounded to the Mini's 10 ms),
  `_NODRAW=<ms>:<ms>..` nothing drawn, each picture takes so long; `YS_LOGICMS` the game's own work, `YS_MARGINLOG` the time to spare.

2026-12-24, pictures that stayed up the right number of refreshes: Kirby 1-1 71.7% before (the owner's Mini: 74%), 99.0% after.
