/* hh_game.h -- Yoshi's Story: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.common). The runtime itself is shared
 * (the repo's hh/); where the games still differ, it reads the game's macro (Q64, MP3, MM64, DRM: the Makefile's
 * GAME_DEFS) or a default set here. docs/hh-merge.md lists them. */
#ifndef HH_GAME_H
#define HH_GAME_H

#ifdef YS_PAL
#define HH_GAME_ID "yspal"
#define YS_PACKED_STATE 1
#define HH_SS_MAGIC 0x59535031u /* YSP1 */
#define YS_REGION "Europe"
#define YS_CART 'P'
#define YS_FULL 50
#define YS_HALF 25
#else
#define YS_REGION "USA"
#define YS_CART 'E'
#define YS_FULL 60
#define YS_HALF 30
#define HH_GAME_ID   "ys"           /* file names, the state build id, the fallback program name */
#define HH_SS_MAGIC  0x59535459u      /* 'YSTY': save-state header magic */
#endif
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_ENV(name) "YS_" name
#define HH_DEFAULT_3D_PCT 100
#define HH_TITLE_CAPS "YOSHI'S STORY"   /* the menu's and the ROM screen's title */

/* per-game defaults of shared renderer rules (each still has its <PFX>_ env switch) */
#define HH_NEARCLIP_DEFAULT 0        /* clip at the near plane (F3DEX 1.23 does; GoldenEye's F3D does not) */
#define HH_DPGRACE_DEFAULT 0        /* no hold: this game counts retraces itself, and a held one is late sound (hh_os.c hh_vi_hold) */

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
