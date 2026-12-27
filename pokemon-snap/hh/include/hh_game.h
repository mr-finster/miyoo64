/* hh_game.h -- Pokemon Snap: the per-game settings the kit's platform files read, and the helpers game code
 * gets under TARGET_HANDHELD (force-included into every game TU by hh/Makefile.handheld). */
#ifndef HH_GAME_H
#define HH_GAME_H

#define HH_GAME_ID   "snap"          /* file names, the state build id, the fallback program name */
#define HH_ENV(name) "SNAP_" name     /* environment knobs: SNAP_DATA, SNAP_RESUME_ANSWER, SNAP_MENU_TEST */
#define HH_SS_MAGIC  0x534E5353u      /* 'SNSS': save-state header magic */
#define HH_SS_SPARSE 1                /* states skip all-zero 4 KB pages */
#define HH_SS_LEAN 1                  /* states leave out the ROM's data where it is unchanged (hh_snap.c) */
#define HH_DEFAULT_3D_PCT 100
#define HH_BETWEEN 1                  /* 60 pictures a second where the game makes 30: gfx/hh_between.h (SNAP_BETWEEN=0: off) */

/* hh_os.c: HAL's object manager runs every GObj process as a thread of its own (om.c: priority 51, ids from
 * 10000000, created and destroyed as Pokemon come and go), so Snap needs far more threads than the Rare games. */
#define HH_OS_MAX_THREADS 256
#define HH_OS_STACK_POOL (40u << 20)
/* the stack a game thread gets: the GObj processes 64 KB, thread 5 (the game's main loop, which runs the object
 * manager and the scene code) 1 MB, the service threads 256 KB */
#define HH_OS_STACK_SIZE(id, pri) ((pri) == 51 ? (64u << 10) : (id) == 5 ? (1u << 20) : (256u << 10))

#if !defined(__ASSEMBLER__)
#include <stddef.h>
#include "hh_port.h"
#if !defined(HH_PORT_LAYER)
#undef NULL
#define NULL 0 /* the decomp (IDO) uses NULL as a plain 0, also for floats and enums */
#endif
#endif

#endif

/* a 16-bit value as the N64 stores it (frame buffers and textures stay in its byte order) */
#define HH_BE16(x) ((unsigned short)__builtin_bswap16((unsigned short)(x)))
/* a big-endian 16/32-bit word the game reads from ROM data, on the little-endian host (decomp.patch) */
#define PORT_BE16(x) __builtin_bswap16(x)
#define PORT_BE32(x) __builtin_bswap32(x)

/* a test switch read once (hh_snap.c): game code's debug logs check it in hot paths */
int hh_dbg_env(const char *name);
void hh_idle_forever(void);
