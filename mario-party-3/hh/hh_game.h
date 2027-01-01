/* hh_game.h -- Mario Party 3: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.common). The runtime itself is shared
 * (the repo's hh/); where the games still differ, it reads the game's macro (Q64, MP3, MM64, DRM: the Makefile's
 * GAME_DEFS) or a default set here. docs/hh-merge.md lists them. */
#ifndef HH_GAME_H
#define HH_GAME_H

#ifdef MP3_PAL
#define MP3_REGION "Europe"
#define MP3_CODE 'P'
#define MP3_SHA1 "9e1ddfe872c6d43ae51010a9e8a6fe2d2e634b50"
#define MP3_TV 0
#define MP3_HZ 50u
#define MP3_CLOCK 49656530u
#define MP3_OVERLAY 0x800CE080u
#define MP3_MG_INDEX 0x800CCEE8u
#define MP3_MG_KIND 0x800A6BD4u
#define HH_SS_MAGIC 0x4D503350u /* MP3P */
#else
#define MP3_REGION "USA"
#define MP3_CODE 'E'
#define MP3_SHA1 "6beb80ff822b96bcf85dcdb512e8b2b7969d8259"
#define MP3_TV 1
#define MP3_HZ 60u
#define MP3_CLOCK 48681812u
#define MP3_OVERLAY 0x800CE200u
#define MP3_MG_INDEX 0x800CD068u
#define MP3_MG_KIND 0x800A6D44u
#define HH_SS_MAGIC 0x4D503353u /* MP3S */
#endif

#define HH_GAME_ID   "mp3"           /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "MP3_" name      /* environment knobs: MP3_DATA, MP3_RESUME_ANSWER, MP3_MENU_TEST */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_DEFAULT_3D_PCT 100
#define HH_BETWEEN 1                 /* 60 pictures a second where the game makes 30: gfx/hh_between.h (MP3_BETWEEN=0: off) */
#define HH_TITLE_CAPS "MARIO PARTY 3"   /* the menu's and the ROM screen's title */
#define HH_OVL_MAX   256             /* overlays (hh_ovl.c; the others 64) */

/* per-game defaults of shared renderer rules (each still has its <PFX>_ env switch) */
#define HH_NEARCLIP_DEFAULT 0        /* clip at the near plane (F3DEX 1.23 does; GoldenEye's F3D does not) */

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
