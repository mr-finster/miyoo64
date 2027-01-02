#ifndef HH_GAME_H
#define HH_GAME_H
#define HH_GAME_ID "snappal"
#define HH_ENV(name) "SNAP_" name
#define HH_SS_MAGIC (0x534E5000u + SNAP_REGION)
#define HH_SS_SPARSE 1
#define HH_DEFAULT_3D_PCT 100
#define HH_TITLE_CAPS "POKEMON SNAP PAL"
#define HH_NEARCLIP_DEFAULT 1
#define HH_DPGRACE_DEFAULT 24
/* Shared hh runtime PAL parameters. Snap uses the Q64 path, not MP3_PAL. */
#define MP3_TV 0
#define MP3_HZ 50u
#define MP3_CLOCK 49656530u
#define MP3_OVERLAY 0x800CE080u /* Only used by the MP3 overlay profiler. */
#include <stddef.h>
#include "hh_port.h"
#define HH_BE16(x) ((unsigned short)__builtin_bswap16((unsigned short)(x)))
int hh_dbg_env(const char *);
#endif
