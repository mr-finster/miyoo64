/* hh_game.h -- Kirby 64: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.common). The runtime itself is shared
 * (the repo's hh/); where the games still differ, it reads the game's macro (MM64 and K64: the Makefile's
 * GAME_DEFS) or a default set here. docs/hh-merge.md lists them. */
#ifndef HH_GAME_H
#define HH_GAME_H

#define HH_GAME_ID   "k64"           /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "K64_" name      /* environment knobs: K64_DATA, K64_RESUME_ANSWER, K64_MENU_TEST */
#define HH_SS_MAGIC  0x4B363453u      /* 'K64S': save-state header magic */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_DEFAULT_3D_PCT 100
#define HH_TITLE_CAPS "KIRBY 64"   /* the menu's and the ROM screen's title */

/* per-game defaults of shared renderer rules (each still has its <PFX>_ env switch) */
#define HH_NEARCLIP_DEFAULT 1        /* clip at the near plane (F3DEX 2.04H does; GoldenEye's F3D does not) */
#define HH_BETWEEN 1               /* 60 pictures a second where the game makes 30: gfx/hh_between.h (K64_BETWEEN=0: off) */
#define HH_DPGRACE_DEFAULT 0       /* ms a retrace waits for a graphics task in flight (K64_DPGRACE; hh_os.c hh_vi_hold) */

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
