/* hh_game.h -- Pokemon Stadium: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.common). The runtime itself is shared
 * (the repo's hh/); where the games still differ, it reads the game's macro (Q64, MP3, MM64, DRM: the Makefile's
 * GAME_DEFS) or a default set here. docs/hh-merge.md lists them. */
#ifndef HH_GAME_H
#define HH_GAME_H

#define HH_GAME_ID   "pks"          /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "PKS_" name      /* environment knobs: PKS_DATA, PKS_RESUME_ANSWER, PKS_MENU_TEST */
#define HH_SS_MAGIC  0x504B5331u      /* PKS1: save-state header magic */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_DEFAULT_3D_PCT 100
#define HH_EVEN 1                    /* a picture goes up a fixed number of refreshes after its retrace (gfx/hh_even.h; PKS_PANEL=0: off) */
#define HH_BETWEEN 1                 /* two pictures a frame, the first halfway from the one before (gfx/hh_between.h), with fps=60 in debug.cfg */
#define HH_BETWEEN_FPS 30            /* and without that line: one */
#define HH_TITLE_CAPS "POKEMON STADIUM"   /* the menu's and the ROM screen's title */

/* per-game defaults of shared renderer rules (each still has its <PFX>_ env switch) */
#define HH_NEARCLIP_DEFAULT 1        /* clip at the near plane (F3DEX 2.08 does; GoldenEye's F3D does not) */
/* while a picture is drawn (hh_os.c): the main thread (id 6, priority 20) waits, or it loads the next scene over the
 * display list in use; the idle thread (0) too. The loader of models and animations (id 7, priority 10) goes on, as beside
 * the N64's RSP: with a picture always in flight it never ran, and a battle stood still waiting for it */
#define HH_RSP_PARKED(pri) ((pri) == 20 || (pri) == 0)
/* ms a retrace waits for a graphics task in flight (PKS_DPGRACE; hh_os.c hh_vi_hold). Under the 16.7 ms between two
 * retraces: this game's sound thread makes one buffer of a near fixed size a retrace, and two retraces that arrive
 * together make one. At 24, pictures of 36 ms left a third of the sound unmade and the card ran dry (the 640x480 menus) */
#define HH_DPGRACE_DEFAULT 12
#define HH_VI_SETTLE 20              /* the threads above this priority are done with a retrace before the next one (hh_os.c) */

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
