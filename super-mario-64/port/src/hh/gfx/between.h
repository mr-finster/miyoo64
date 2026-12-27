/* In-between pictures: the game runs at 30 frames a second, as on the console, and is shown at 60 pictures a second. Between
 * two frames the port draws the newer frame's display list once more, with the camera, the objects, their limbs and the
 * vertices the game writes anew each frame halfway between where the two frames have them (gfx_pc.c gfx_run, between.c).
 *
 * The game makes nearly every matrix in one file (rendering_graph_node.c), as a chain: a part * its thing * the camera. There
 * each says what it is made of, and whose it is; nothing here changes what the game computes or draws. */
#ifndef PORT_BETWEEN_H
#define PORT_BETWEEN_H
#include <PR/ultratypes.h>
#include <PR/gbi.h>
#include "types.h"

/* The game's side. depth: gMatStackIndex, the matrix's place in the chain; it stands on the one at depth - 1. mtx may be NULL: it
 * isn't drawn (out of view), but where it is is known to the next frame. */
void between_frame(void);                       /* a frame's display list begins (game_init.c) */
void between_head(void);                        /* the title screen's head is in this frame (src/goddard has matrices of its own) */
void between_particle(const Mtx *mtx, const void *particle); /* there: whose matrix this is (NULL: none of the sparkles') */
void between_logo(const Mtx *mtx, const void *key); /* as between_plain, for the logo at the start: a scene of its own */
void between_born(const void *obj);             /* an object's memory is used again: another thing from now on */
void between_camera(const Mtx *mtx, int depth, const void *node, Mat4 view, const Vec3f eye);
void between_same(const Mtx *mtx, int depth);   /* a copy of the matrix at depth */
/* local, or its axes scaled by scale when that isn't NULL */
void between_local(const Mtx *mtx, int depth, const void *node, Mat4 local, const Vec3f scale);
void between_scale(const Mtx *mtx, int depth, const void *node, float scale);
void between_billboard(const Mtx *mtx, int depth, const void *node, const Vec3f pos, s16 roll, const Vec3f scale);
/* what is held: the axes of the one that holds it, at the hand */
void between_held(const Mtx *mtx, int depth, const void *node, const Vec3f pos, const Vec3f scale);
void between_shadow(const Mtx *mtx, int depth, const void *node, const Vec3f pos, const Gfx *list);
/* a matrix that stands by itself (a lens, a size): halfway number by number */
void between_plain(const Mtx *mtx, const void *key);
/* n vertices that are written anew each frame */
enum { BTW_PLACES = 1, BTW_NORMALS = 2, BTW_TEXTURE = 4, BTW_TILE = 8 }; /* TILE: the texture coordinates jump back by one repeat (32 texels) */
void between_mesh(const Vtx *v, int n, const void *key, int what);
void between_flakes(const Vtx *v, int first); /* five of envfx's particles, from `first` on, three vertices each */
void between_flake_new(int i);                  /* that one is at a new place */
void between_sky(const Gfx *list, float x, float y, int player, int background, int color);

/* gfx_pc.c, gfx_sdl12.c */
void between_reset(void);                       /* a state was loaded: the frame before it is no partner */
int between_ready(const Gfx *list);                        /* the frame and the one before can have a picture between them */
void between_begin(void);
void between_own(void);                         /* the frame's own picture begins */
void between_end(void);
extern int gBetweenOn;                          /* the picture between is being drawn */
int between_matrix(const void *addr, float out[4][4]);      /* 1: out is the matrix to use */
const Vtx *between_vertices(const Vtx *src, int n);         /* the vertices to use */
void *between_list(void *addr);                             /* the display list to run */
#endif
