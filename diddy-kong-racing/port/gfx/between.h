/* In-between pictures: the game runs at 30 frames a second, as on the console, and is shown at 60 pictures a second. Between
 * two frames the port draws the newer frame's display list once more, with the camera, the objects and the vertices the game
 * writes anew each frame halfway between where the two frames have them (gfx_pc.c gfx_run, between.c).
 *
 * The game's code (camera.c mostly) says what each matrix is made of; nothing here changes what the game computes or draws:
 *   BETWEEN(who)            what is drawn from here on belongs to who (an address, or a small number)
 *   BETWEEN_END()           ... up to here
 *   between_follows(who)    what is new of the thing that is drawn now goes along with who (a racer), instead of standing still
 *   between_new_of(who)     the same, for what was made in this very frame (a puff of smoke)
 *   between_born(who)       the memory of an object is used again: another thing from now on */
#ifndef PORT_BETWEEN_H
#define PORT_BETWEEN_H

enum { BTW_ORIGIN, BTW_MODEL, BTW_PART, BTW_HEAD, BTW_SHEAR, BTW_SPRITE };

#define BETWEEN(who) between_is((unsigned long) (who))
#define BETWEEN_END() between_is(0)

void between_frame(int task, const void *matrices, const void *vertices); /* a frame's display list begins */
void between_is(unsigned long who);
void between_follows(const void *who);
void between_new_of(const void *who);
void between_born(const void *who);
/* the camera from here on: its number, view and perspective matrices, and place; view NULL: a flat or a fixed one */
void between_view(int cam, const void *view, const void *persp, float x, float y, float z);
/* a matrix is written at mtx: local * (the one at stack - 1) * camera; what: tells apart the matrices of one thing */
void between_note(int kind, const void *mtx, const void *what, const void *local, int stack);
/* a sprite that faces the camera: its flat matrix, and the vertex it hangs on, at x y z of the matrix at stack - 1 */
void between_sprite(const void *mtx, const void *vtx, const void *what, const void *local, int stack, float x, float y, float z);
/* n vertices that are written anew each frame, in another place than the frame before's */
void between_mesh(const void *vtx, int n, const void *what);
/* n vertices around a thing at x y z that are made anew each frame: they go along with it. tris: along the ground they lie on */
void between_around(const void *vtx, int n, const void *tris, int nt, const void *what, float x, float y, float z);
void between_snow(const void *vtx, int n, const short *which); /* flakes of 4 vertices, already seen by the camera */

/* gfx_pc.c */
void between_reset(void);                       /* a state was loaded: the frames before it are no partners */
int between_ready(int task);                    /* the frame and the one before can have a picture between them */
void between_begin(void);
void between_end(void);
int between_matrix(const void *addr, float out[4][4]);   /* 1: out is the matrix to use */
const void *between_vertices(const void *src, int n, int *newer); /* the vertices to use, or NULL: src's; *newer: with the newer frame's own matrix */
#endif
