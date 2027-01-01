/* hh_game.h -- San Francisco Rush: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.handheld). */
#ifndef HH_GAME_H
#define HH_GAME_H

#define HH_GAME_ID   "sfrush"          /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "SFRUSH_" name      /* environment knobs: SFRUSH_DATA, SFRUSH_RESUME_ANSWER, SFRUSH_MENU_TEST */
#define HH_SS_MAGIC  0x52555332u      /* 'RUS2': save-state header magic */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_DEFAULT_3D_PCT 100
#define HH_NEARCLIP_DEFAULT 0        /* F3DEX.NoN: nothing is clipped at the near plane */
#define HH_EVEN 1                    /* a picture goes up a fixed number of refreshes after its retrace (gfx/hh_even.h; SFRUSH_PANEL=0: off) */
#define HH_TITLE_CAPS "SAN FRANCISCO RUSH"     /* the menu's and the ROM screen's title */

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
