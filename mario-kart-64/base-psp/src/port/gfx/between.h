/* In-between pictures: the race runs at 30 frames a second, as on the console, and is shown at 60 pictures a second. Between
 * two frames the port draws the newer frame's display list once more, with the camera and every matrix halfway between the
 * two frames (gfx_pc.c gfx_run_between, between.c). The game's code tells whose matrix each one is, here, so a kart is only
 * ever paired with itself. Whatever has no name, or no partner in the frame before, is drawn where the newer frame has it.
 *
 * The game code's part (nothing here changes what the game computes or draws):
 *   BETWEEN(kind, a, b)  the matrices from here on belong to thing (kind, a, b); the first, second... of them are told apart
 *   BETWEEN_END()        ... up to here
 *   between_pos(pos)     the next matrix is the course object's whose position this is (gObjectList), and its limbs' */
#ifndef PORT_BETWEEN_H
#define PORT_BETWEEN_H
#if defined(TARGET_HANDHELD) && !defined(TARGET_PSP)
#include <ultra64.h>

enum { BTW_NONE, BTW_OBJECT, BTW_SHADOW, BTW_ACTOR, BTW_ITEMBOX, BTW_KART_GHOST, BTW_KART_ICE, BTW_KART_FX, BTW_PARTICLE,
       BTW_BOMB, BTW_CLOUD };

extern u32 gBetweenKey, gBetweenN;
#define BETWEEN(kind, a, b) (gBetweenKey = ((u32) (kind) << 27) | (((u32) (a) & 0x7FF) << 16) | (((u32) (b) & 0x3FF) << 6), gBetweenN = 0)
#define BETWEEN_END() (gBetweenKey = 0)

void between_frame(void);              /* a frame's matrices begin (config_gfx_pool) */
void between_note(const void* mtx);    /* a matrix is written into the frame's pool */
void between_note_limb(const void* mtx);
void between_pos(const void* pos);
void between_particle(s32 player, s32 pool, s32 i, s32 timer); /* BETWEEN for a kart's smoke, sparks...: a slot used again is another thing */
void between_sky(void* skybox, s32 row);                       /* the horizon's row in the sky's four corners */

/* gfx_pc.c */
void between_reset(void);              /* a state was loaded: the frames before it are no partners */
int between_ready(void);               /* the frame and the one before can have a picture between them */
void between_begin(void);
void between_end(void);
void between_projection(const void* addr, int load);
int between_matrix(const void* addr, int load, int projection, float out[4][4]); /* 1: out is the matrix to use */
#else
#define BETWEEN(kind, a, b) ((void) 0)
#define BETWEEN_END() ((void) 0)
#define between_frame() ((void) 0)
#define between_note(m) ((void) 0)
#define between_note_limb(m) ((void) 0)
#define between_pos(p) ((void) 0)
#define between_particle(a, b, c, d) ((void) 0)
#define between_sky(a, b) ((void) 0)
#endif
#endif
