/* In-between pictures: the game runs at 30 frames a second, as on the console, and is shown at 60 pictures a second. Between
 * two frames the port draws the newer frame's display list once more, with every matrix halfway between where the two frames
 * have it (gfx_pc.c gfx_run, between.c). The game's code tells whose matrices they are, here, so a ship is only ever paired
 * with itself. Every matrix of this game holds the camera too (Matrix_SetGfxMtx), so one halfway has the camera halfway.
 *
 * The game code's part (nothing here changes what the game computes or draws):
 *   BETWEEN(kind, who)   the matrices from here on belong to who (its address, or a number); within it they are paired by the
 *                        model they draw. BTW_ALONE: never paired (things at a new random place each frame)
 *   BETWEEN_END()        ... up to here. Matrices of nobody are paired by their models too, while there are as many of each
 *   between_born(who)    an object's or a shot's slot is used again: another thing from now on
 *   between_period(axis, length)  the next matrix goes round: length along its own axis (0 x, 1 y, 2 z) is the same place */
#ifndef PORT_BETWEEN_H
#define PORT_BETWEEN_H
#if defined(TARGET_HANDHELD)
#include <ultra64.h>
#include <stdint.h>

enum { BTW_NONE, BTW_ALONE, BTW_PROJECTION, BTW_PLAYER, BTW_FEATURES, BTW_SHADOW, BTW_TRAIL, BTW_RETICLE, BTW_OBJECT, BTW_ACTOR, BTW_EFFECT, BTW_OBJSHADOW,
       BTW_SHOT, BTW_LINE, BTW_BONUS, BTW_BACKDROP, BTW_GROUND, BTW_LAND, BTW_MARK };

#define BETWEEN(kind, who) between_is(kind, (uintptr_t) (who))
#define BETWEEN_END() between_is(BTW_NONE, 0)

void between_frame(void);                       /* a frame's display list begins (Graphics_InitializeTask) */
void between_is(int kind, uintptr_t who);
void between_born(const void* who);
void between_period(int axis, float length);
void between_note(const Gfx* cmd);              /* cmd loads gGfxMtx, which is written */
void between_view(const void* m, float x, float y, float z); /* a camera at x y z is in m from here on */
void between_popped(const void* stack);        /* ... until it is popped */
void between_scroll(Gfx* cmd, float x, float y, float period); /* the G_SETTILESIZE of a floor that scrolls */
void between_stars(Gfx* first, Gfx* end, int n, int y0, int y1);  /* the starfield's rectangles */
void between_vertices(Vtx* now, Vtx* before, int n); /* a mesh that is written anew each frame, two taking turns */

/* gfx_pc.c */
void between_reset(void);                       /* a state was loaded: the frames before it are no partners */
int between_ready(void);                        /* the frame and the one before can have a picture between them */
void between_begin(void);
void between_end(void);
int between_matrix(const void* addr, float out[4][4]); /* 1: out is the matrix to use */
#else
#define BETWEEN(kind, who) ((void) 0)
#define BETWEEN_END() ((void) 0)
#define between_frame() ((void) 0)
#define between_born(w) ((void) 0)
#define between_period(a, l) ((void) 0)
#define between_note(c) ((void) 0)
#define between_view(m, x, y, z) ((void) 0)
#define between_popped(s) ((void) 0)
#define between_scroll(c, x, y, p) ((void) 0)
#define between_stars(f, e, n, y0, y1) ((void) 0)
#define between_vertices(a, b, n) ((void) 0)
#endif
#endif
