/* Two pictures for one frame of the game: the one halfway from the frame before, then the frame's own, a refresh of the panel
 * apart (60 pictures a second, the game at its 30). Both are drawn from the frame's own display lists; for the first the
 * renderer takes the camera, the matrices and the vertices that moved from here, halfway between the two frames (between.c).
 * PM64_BETWEEN=0, or fps=30 in debug.cfg: one picture a frame. Used by the game's side and the renderer's: no other header. */
#ifndef PM64_BETWEEN_H
#define PM64_BETWEEN_H

extern int gBetweenOn; /* the picture being drawn is the one between two frames */

/* the game's side, while it builds a frame's list (decomp.patch) */
void between_task(const void *draw, const void *arg); /* what comes next belongs to this thing (NULL, NULL: to nobody) */
void between_sprite(const void *parent, const void *image); /* the next matrix: a part of a sprite, in this place, this picture */
void between_born(const void *arg); /* a new thing at this address: not the one that was there */

/* the port's side (port_gfx.c) */
void between_frame(const void *list);        /* the frame's list is built: note what is in it. Every frame */
int between_ready(void);                     /* 1: there is a picture between this frame and the last (after between_frame) */
const void *between_background(const void *list); /* the background's list, scrolled halfway */
void between_done(void);                     /* the frame is drawn: it is the last one now */
void between_reset(void);                    /* nothing is like the frame before (a save state) */

/* the renderer, while gBetweenOn (gfx_pc.c) */
int between_matrix(const void *addr, float out[4][4]);
const void *between_vertices(const void *v, int n);
void between_tile(const void *cmd, unsigned int *w0, unsigned int *w1);
#endif
