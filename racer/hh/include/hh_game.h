/* hh_game.h -- Star Wars Episode I: Racer: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.handheld). */
#ifndef HH_GAME_H
#define HH_GAME_H

#define HH_GAME_ID   "racer"          /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "RACER_" name      /* environment knobs: RACER_DATA, RACER_RESUME_ANSWER, RACER_MENU_TEST */
#define HH_SS_MAGIC  0x52414352u      /* 'RACR': save-state header magic */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_DEFAULT_3D_PCT 100
#define HH_NEARCLIP_DEFAULT 0        /* F3DEX.NoN: nothing is clipped at the near plane */
#define HH_EVEN 1                    /* a picture goes up a fixed number of refreshes after its retrace (gfx/hh_even.h; RACER_PANEL=0: off) */
#define HH_BETWEEN 1                 /* two pictures a frame, the first halfway from the one before (gfx/hh_between.h), with fps=60 in debug.cfg */
#define HH_BETWEEN_FPS 30            /* and without that line: one */
#define HH_TITLE_CAPS "EPISODE I RACER" /* the menu's and the ROM screen's title */

#if !defined(__ASSEMBLER__)
#include <stddef.h>
#include "hh_port.h"
#endif

#endif

/* a 16-bit value as the N64 stores it (frame buffers and textures stay in its byte order) */
#define HH_BE16(x) ((unsigned short)__builtin_bswap16((unsigned short)(x)))

/* a test switch read once (hh_bk.c): game code's debug logs check it in hot paths */
int hh_dbg_env(const char *name);
void hh_idle_forever(void);
