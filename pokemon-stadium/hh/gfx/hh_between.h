/* hh_between.h: 60 pictures a second from a game that makes 30. Each of the game's frames is drawn twice: first the picture
 * halfway from the frame before (every matrix halfway), then the frame as it is, a refresh of the panel apart. The game, its
 * clock and its sound know nothing of it: the first picture takes its time from the wait at the frame's end, writes nothing
 * into the N64's memory and leaves the renderer's state as it was (gfx_pc.c gfx_between_keep).
 *
 * hh_between.c finds the frame before's matrix for each of this frame's (hh_between_frame), decides whether both pictures fit
 * (hh_between_go) and hands the matrices halfway to the interpreter (hh_between_matrix). What only the game knows is in its
 * hh_between_game (its hooks file, hh_k64.c). <GAME>_BETWEEN=0, or fps=30 in debug.cfg: off, one picture a frame. */
#ifndef HH_BETWEEN_H
#define HH_BETWEEN_H
#include <stdint.h>

struct hh_between_game {
    /* a matrix's own place, the same in every frame for as long as the thing it moves exists: its address, or for a pool that
     * is one of two in turn the offset in it. 0: this address says nothing (a matrix written wherever the list stands). NULL: never */
    uint32_t (*place)(uint32_t addr);
    /* 1: memory the game writes anew each frame (display lists, vertices it computes): no name for what is drawn */
    int (*fresh)(uint32_t addr);
    /* a number for the scene (its level, room, camera set): another number is a cut. NULL: none */
    uint32_t (*scene)(void);
    /* 1: vertices the game computes each frame, in the same order while the thing is the same (a shadow laid on the ground):
     * they go halfway too. Only for these: each is copied. NULL: none */
    int (*computed)(uint32_t addr);
    float vert;      /* ... unless one went further than this: then its thing stays where the newer frame has it */
    float far;       /* nothing goes further than this in one frame, in the units of the game's world: beyond it, it is newly placed */
    float near;      /* and what is paired by its looks or its place alone no further than this */
    float cut_far;   /* a camera that went further than this in one frame was cut */
    float cut_turn;  /* or turned by more than the angle with this cosine */
    int flat;        /* 1: what is drawn without perspective moves halfway too, 0: it stays the newer frame's (the HUD) */
    /* 1: a colour image on the side, drawn for the game to read, not a frame buffer: the picture halfway leaves it out (and what
     * is copied into it from the frame buffer). NULL: a frame that draws one is not drawn twice */
    int (*aside)(uint32_t image);
    /* a game that has its camera in the modelview and can say which: the camera (world into its space) that the matrix loaded
     * from this address was multiplied with, and a number that is the same for it in every frame. Its things then go halfway in
     * the world and are seen from halfway between the two cameras. NULL (the function, or what it gives): not known */
    const float *(*view)(uint32_t addr, uint32_t *key);
    /* a game whose figures have no matrices one under the other, each part's holds its place in the world: parts that follow each
     * other in the list, no further than this from the first and with their pictures close together in memory, are one figure. It turns
     * about with its first part and does not come apart. 0: there are none */
    float body;
    /* a game that loads its camera (a modelview matrix, kept this many bytes behind the projection's) right after the projection:
     * the matrices loaded after it were multiplied with it: as if view had said so. 0: not so */
    uint32_t behind;
    /* 1: the picture halfway is drawn after the frame's own, when all of it is known (a frame of several tasks): "since" of
     * hh_between_go is then what the frame took so far, and there is only the one picture still to come */
    int after;
    float deep;      /* scenes of very different sizes: far is at most this share of a thing's way from the camera, and near less in
                      * the same measure (no less than a quarter of them). 0: they are as they are */
    uint32_t twins;  /* a model may have several lists, one for when some of it is out of the picture: lists no further apart than this
                      * can be the same model, if it stands much the same way, near where it was going. 0: none */
    /* 1: a game that multiplies its matrices itself (Star Wars Episode I: Racer): each modelview matrix holds a thing's place in the world, for
     * its lights, and gSPForceMatrix loads the product with the camera after it. The projection loaded before them holds the way the
     * camera looks but not where it stands: that is worked out from the products. The product halfway is made from the thing's matrix
     * and the camera, both halfway. 0: not so */
    int forced;
    /* a texture rectangle (its command, and the texture) that follows a thing on the screen by the game's own reckoning, a name over a player or a
     * lens flare: 1: by whole pixels, 2: by quarters. It goes halfway from the same one in the frame before. NULL: none */
    int (*label)(const uint32_t *cmd, uint32_t tex);
    /* (forced) 1: this source is a puff of a trail: one is left behind at each frame, stands where it is and grows. So the camera that follows meets the
     * trail at the same places in every frame, and halfway between two frames it would meet it at others: a puff just before the eye
     * in every picture halfway and in none of the frames' own, a flicker. Each goes with the one that lay there, seen from the camera,
     * in the frame before. NULL: none */
    int (*trail)(uint32_t src);
    /* (forced) 1: this source is a spark: where a pod touches a wall the game puts one, turned another way each time, and it is half in the wall. One
     * that was not in the frame before is not in the picture halfway: a little beside its place it came out of the wall, a beam that was in
     * neither of the two frames. NULL: none */
    int (*spark)(uint32_t src);
    float leap;      /* a camera that went this much further in one frame than three times its way in the frame before was cut. 0: by cut_far alone */
    int spare;       /* what the frame still has to do after its drawing, us, where that is much (the game's own work); 0: little */
};
extern const void *hh_between_list;                 /* the frame's display list, for fresh() */
extern struct hh_between_game hh_between_game; /* (hh_between_due may set its limits for the scene) */

int hh_between_wanted(void);                        /* the switch */
void hh_between_reset(void);                        /* forget the frame before (a state loaded, a picture left out, 60 a second) */
void hh_between_start(int scene);                   /* 1: no such picture this time (5 in a row: a new scene), 0: a camera cut */
int hh_between_held(void);                          /* 1: held at one picture a frame for some frames yet: the list need not be read */
int hh_between_frame(const void *dl, int s2d);      /* read a frame's list; 1: a picture halfway can be drawn */
void hh_between_read(uint32_t us);                  /* what that took */
int hh_between_go(long since_us, long period_us);   /* 1: it fits. since: how long ago the frame's time was, < 0: tests without a clock */
void hh_between_drawn(uint32_t us, int first);      /* what a picture took to draw */
void hh_between_perf(void);                         /* the TWO line of the log */
void hh_between_none(void);                         /* one picture: a cut, the first frame */
void hh_between_late(void);                         /* the picture halfway came too late for its refresh and was left out */
void hh_between_look(const uint32_t *fb, int w, int h); /* a frame's own picture, drawn: a flash has to stay up for two refreshes */

/* while the picture halfway is drawn (gfx_pc.c) */
extern int hh_between_drawing;                      /* 1: this picture is the one halfway */
extern const void *hh_between_at;                   /* the display list command being run */
void hh_between_begin(void);
void hh_between_end(void);
void hh_between_matrix(float m[4][4]);              /* the matrix of a G_MTX: replaced by the one halfway */
int hh_between_forced(float m[4][4]);               /* a forced matrix: 1: m is the one halfway */
void hh_between_rect(int32_t *ulx, int32_t *uly, int32_t *lrx, int32_t *lry); /* a texture rectangle's corners */
const void *hh_between_vertices(const void *vertices, int n); /* the vertices of a G_VTX, or those halfway */
int hh_between_call(const void *cmd);               /* a display list called, and back from it (it may have ended early) */
void hh_between_back(int call);

/* gfx_pc.c, for the reading */
uintptr_t *gfx_between_segments(void);
void *gfx_between_addr(uintptr_t a);
void gfx_between_keep(int restore);
#endif
