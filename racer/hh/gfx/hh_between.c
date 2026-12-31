/* hh_between.c: the picture halfway between two frames (hh_between.h).
 *
 * The matrices have no names, so each frame's list is read before it is drawn, and every G_MTX in it is noted with
 *  - its parent: the matrix it is multiplied with (the modelview stack is followed as the microcode does),
 *  - its place: the address of the matrix, where the game keeps an object's matrix for as long as the object lives,
 *  - its source: the first thing drawn with it, or with one of its children (the model's list or vertices, never memory that
 *    is written anew each frame).
 * A matrix and one of the frame before belong together when their parents do and place and source are the same; then the same
 * source (in order, or the nearest if their number changed); then the same place with another source (a model that changes
 * with its animation), if it is near. Nothing is paired further apart than something can move. What has no partner is drawn as
 * the newer frame has it, and so is what hangs from it.
 *
 * Halfway: the matrices themselves, not their products (a limb turns about its joint), turned and not squashed; the camera by
 * its place and its direction. A game that has the camera in the modelview: the camera's move is what most matrices have in
 * common, taken out before and put back halfway; or the game names its cameras (hh_between_game.view). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <PR/gbi.h>
extern unsigned int hh_vicount; /* hh_plat.c: retraces */
#include "port.h"
#include "savestate.h"
#include "hh_between.h"
#ifndef HH_ENV
#include "hh_game.h" /* the prefix of the settings */
#endif

typedef float Mat[4][4];
enum { K_MODEL, K_PROJ, K_CALL, K_RECT, K_VTX, K_FORCE };
#define MAX_NODES 6144
#define MAX_MATS 1536
#define MAX_RECTS 512
#define MAX_VERTS 2048
#define STACK 32
#define MAX_CAMS 24
#define MAX_EYES 8

struct node {
    const void *cmd;
    uint32_t place, src;
    int16_t parent, first, last, next; /* the matrices multiplied onto it, in order; -1: none */
    int16_t pair;                      /* the frame before's, -1: none */
    int16_t m;                         /* its number in mat[], out[] */
    int16_t end;                       /* K_CALL: the node after the call's; K_VTX: how many */
    int16_t vtx;                       /* the first of the vertices the game made for it (K_VTX, the others by next); K_FORCE: its camera (frame.eye) */
    uint8_t kind, load, own, persp, drawn, used, act;
    int8_t cam;                        /* the camera in it or in what it hangs from (frame.cam), -1: not known */
    float went;                        /* how far it went from the frame before, -1: it was new */
    int16_t body;                      /* the first part of the figure it belongs to, -1: none (hh_between_game.body) */
    int16_t lo[3], hi[3];              /* (with body) the corners of what is drawn with it, lo[0] > hi[0]: nothing */
};
/* a texture rectangle with a depth of its own: a particle the game has put on the screen itself. The depth tells where it is
 * in the world, so it is seen by the camera halfway like the rest. */
struct rect {
    uint32_t tex;
    int16_t node, proj;      /* its note and the projection's */
    float x, y, z;           /* its middle on the screen and its depth, -1 to 1 */
    float w[3];              /* its place in the world */
    float dx, dy;            /* how far the one halfway is moved on the screen, quarter pixels */
    float vs[2], vt[2];      /* the viewport */
    int label;               /* (hh_between_game.label) x and y are its corner, in quarters of a pixel; proj -2 */
};
struct frame {
    int n, nm, nr, nv, ok;
    int head[2], tail[2]; /* the matrices without a parent */
    uint32_t scene;
    uint32_t img;         /* the colour image */
    struct node node[MAX_NODES];
    Mat mat[MAX_MATS], world[MAX_MATS];
    struct rect rect[MAX_RECTS];
    int16_t vert[MAX_VERTS][3];
    int nc;               /* the cameras the game named */
    struct { uint32_t key; int from; Mat m; } cam[MAX_CAMS]; /* from: the frame before's */
    int ne;               /* (forced) the cameras: the projection's note, where it stands, the product nearest to it */
    struct eye { int proj, near_; float best, at[3], went; } eye[MAX_EYES];
};

int hh_between_drawing SAVESTATE_EXCLUDE;
const void *hh_between_list SAVESTATE_EXCLUDE;
static float sLeapt[2] SAVESTATE_EXCLUDE; /* (leap) how far the cameras went, at the most: in the frame before, in this one; < 0: not known */
const void *hh_between_at SAVESTATE_EXCLUDE;
static struct frame *sF[2] SAVESTATE_EXCLUDE; /* [0] the frame before, [1] this one */
static Mat *sOut SAVESTATE_EXCLUDE;
static struct { Mat p; float at[3]; int ok; } sEye[MAX_EYES] SAVESTATE_EXCLUDE; /* (forced) the cameras halfway */
static Mat sCamMove[MAX_CAMS] SAVESTATE_EXCLUDE, sCamBack[MAX_CAMS] SAVESTATE_EXCLUDE; /* a named camera's move, and from the newer one to the one halfway */
static int16_t sVert[MAX_VERTS][3] SAVESTATE_EXCLUDE; /* the vertices halfway */
static int sHave SAVESTATE_EXCLUDE;           /* sF[1] is the last frame drawn */
static int sCursor SAVESTATE_EXCLUDE;
static uint32_t sImg[4] SAVESTATE_EXCLUDE; static int sImgAge[4] SAVESTATE_EXCLUDE; /* the last frames' colour images, and how many frames ago */
static int sLog SAVESTATE_EXCLUDE;
static int sSame SAVESTATE_EXCLUDE = -1; /* tests, below */
/* the log: matrices halfway, without a partner, too far; frames cut, frames whose list can't be drawn twice, matrices not found again, frames in which
 * nothing moved, particles halfway */
static unsigned sCount[8] SAVESTATE_EXCLUDE;

/* ---------------------------------------------------------------- affine matrices, row vectors: v' = v * M */
static void mat_mul(Mat d, const Mat a, const Mat b)
{
    Mat t;
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
    memcpy(d, t, sizeof t);
}
static int aff_inv(Mat d, const Mat m)
{
    const float c0 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c1 = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                c2 = m[1][0] * m[2][1] - m[1][1] * m[2][0], det = m[0][0] * c0 + m[0][1] * c1 + m[0][2] * c2;
    float k;
    int j;
    if (fabsf(det) < 1e-12f) return 0;
    k = 1.0f / det;
    d[0][0] = c0 * k; d[1][0] = c1 * k; d[2][0] = c2 * k;
    d[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k;
    d[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k;
    d[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k;
    d[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k;
    d[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k;
    d[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k;
    for (j = 0; j < 3; j++) d[3][j] = -(m[3][0] * d[0][j] + m[3][1] * d[1][j] + m[3][2] * d[2][j]);
    d[0][3] = d[1][3] = d[2][3] = 0.0f; d[3][3] = 1.0f;
    return 1;
}
static int is_affine(const Mat m) { return fabsf(m[0][3]) + fabsf(m[1][3]) + fabsf(m[2][3]) < 1e-4f && fabsf(m[3][3] - 1.0f) < 1e-3f; }
static int is_one(const Mat m)
{
    int k;
    for (k = 0; k < 16; k++) if (m[k / 4][k % 4] != (k % 5 == 0 ? 1.0f : 0.0f)) return 0;
    return 1;
}
/* halfway from a to b, each axis turned and stretched for itself; more than 60 degrees, or a size that changed by more than
 * half: b's. The place is the middle of the two. */
static void halfway(Mat d, const Mat a, const Mat b)
{
    float la[3], lb[3];
    int i, j, whole = 0;
    for (i = 0; i < 3; i++) {
        const float dot = a[i][0] * b[i][0] + a[i][1] * b[i][1] + a[i][2] * b[i][2];
        la[i] = sqrtf(a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2]);
        lb[i] = sqrtf(b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2]);
        if (dot < 0.5f * la[i] * lb[i] || la[i] > 2.0f * lb[i] || lb[i] > 2.0f * la[i]) whole = 1;
    }
    for (i = 0; i < 3; i++) {
        if (whole) for (j = 0; j < 3; j++) d[i][j] = b[i][j];
        else {
            float l, k;
            for (j = 0; j < 3; j++) d[i][j] = 0.5f * (a[i][j] + b[i][j]);
            l = sqrtf(d[i][0] * d[i][0] + d[i][1] * d[i][1] + d[i][2] * d[i][2]);
            k = l > 1e-9f ? 0.5f * (la[i] + lb[i]) / l : 1.0f;
            for (j = 0; j < 3; j++) d[i][j] *= k;
        }
        d[i][3] = 0.0f;
    }
    for (j = 0; j < 3; j++) d[3][j] = 0.5f * (a[3][j] + b[3][j]);
    d[3][3] = 1.0f;
}

/* ---------------------------------------------------------------- reading a frame's list */
static struct {
    struct frame *f;
    int left, bad;
    int top[STACK], sp, proj; /* the node whose matrix each level of the stack holds; the projection's */
    uint32_t z, tex;
    uint32_t projat;  /* (hh_between_game.behind) where the projection just loaded was read from */
    Mat view; int seen; /* and the camera after it; 1: there is one */
    int aside, screen; /* an image on the side is drawn now; the texture is the frame buffer */
    int depth;        /* G_SETPRIMDEPTH since the last rectangle, -1: none */
    int model;        /* (forced) the matrix loaded last was a thing's */
    int product;      /* (forced) the note of the product loaded after it, -1: none */
    int prim;         /* the depth is that one: G_ZS_PRIM was set, and no render mode since (the HUD's own drawing begins with one) */
    float vs[3], vt[3]; /* the viewport */
} R SAVESTATE_EXCLUDE;

#ifdef F3DEX_GBI_2
#define OP_MTX_PUSH(w0) ((((w0) & 0xFF) ^ G_MTX_PUSH) & G_MTX_PUSH)
#define OP_MTX_BITS(w0) ((w0) & 0xFF)
#else
#define OP_MTX_PUSH(w0) (((w0) >> 16) & G_MTX_PUSH)
#define OP_MTX_BITS(w0) (((w0) >> 16) & 0xFF)
#endif

static void mtx_get(Mat d, const int32_t *a)
{
#ifndef GBI_FLOATS
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j += 2) {
        const int32_t hi = a[i * 2 + j / 2];
        const uint32_t lo = (uint32_t)a[8 + i * 2 + j / 2];
        d[i][j] = (int32_t)(((uint32_t)hi & 0xffff0000u) | (lo >> 16)) / 65536.0f;
        d[i][j + 1] = (int32_t)(((uint32_t)hi << 16) | (lo & 0xffff)) / 65536.0f;
    }
#else
    memcpy(d, a, sizeof(Mat));
#endif
}

static struct node *add(int kind, const void *cmd)
{
    struct node *n;
    if (R.f->n >= MAX_NODES || ((kind == K_MODEL || kind == K_PROJ) && R.f->nm >= MAX_MATS)) { R.bad = 1; return NULL; }
    n = &R.f->node[R.f->n++];
    memset(n, 0, sizeof *n);
    n->cmd = cmd; n->kind = (uint8_t)kind;
    n->parent = n->first = n->last = n->next = n->pair = n->m = n->vtx = n->body = -1; n->cam = -1; n->went = -1.0f; n->lo[0] = 1; n->hi[0] = 0;
    return n;
}

static void read_matrix(const void *cmd, uint32_t bits, int push, const int32_t *addr)
{
    struct frame *f = R.f;
    const int proj = (bits & G_MTX_PROJECTION) != 0, load = (bits & G_MTX_LOAD) != 0;
    struct node *n = add(proj ? K_PROJ : K_MODEL, cmd);
    const int i = f->n - 1;
    if (!n) return;
    n->m = (int16_t)f->nm++;
    n->load = (uint8_t)load;
    mtx_get(f->mat[n->m], addr);
    n->place = hh_between_game.place ? hh_between_game.place((uint32_t)(uintptr_t)addr) : 0;
    if (!proj && push && R.sp < 10) { R.top[R.sp + 1] = R.top[R.sp]; R.sp++; }
    if (!load) n->parent = (int16_t)(proj ? R.proj : R.top[R.sp]);
    if (n->parent >= 0) {
        struct node *p = &f->node[n->parent];
        if (p->last >= 0) f->node[p->last].next = (int16_t)i; else p->first = (int16_t)i;
        p->last = (int16_t)i;
        mat_mul(f->world[n->m], f->mat[n->m], f->world[p->m]);
    } else {
        if (f->tail[proj] >= 0) f->node[f->tail[proj]].next = (int16_t)i; else f->head[proj] = i;
        f->tail[proj] = i;
        memcpy(f->world[n->m], f->mat[n->m], sizeof(Mat));
    }
    if (hh_between_game.behind) {
        const uint32_t a = (uint32_t)(uintptr_t)addr;
        if (proj) { R.projat = load ? a : 0; R.seen = 0; }
        else if (load && R.projat && a == R.projat + hh_between_game.behind) { memcpy(R.view, f->mat[n->m], sizeof(Mat)); R.seen = 1; }
        else if (load) R.projat = 0;
    }
    if (!proj && load && (hh_between_game.view || R.seen)) {
        uint32_t key = (uint32_t)R.proj; /* (a camera of behind goes with its projection) */
        const float *v = R.seen ? &R.view[0][0] : hh_between_game.view((uint32_t)(uintptr_t)addr, &key);
        int c;
        for (c = 0; v && c < f->nc; c++) if (f->cam[c].key == key && memcmp(f->cam[c].m, v, sizeof(Mat)) == 0) break;
        if (v && c == f->nc && c < MAX_CAMS) { f->cam[c].key = key; memcpy(f->cam[c].m, v, sizeof(Mat)); f->nc++; }
        if (v && c < f->nc) n->cam = (int8_t)c;
    }
    if (!proj && n->parent >= 0) n->cam = f->node[n->parent].cam;
    if (proj) R.proj = i; else R.top[R.sp] = i;
    R.model = !proj; R.product = -1;
}
/* (hh_between_game.forced) the product of the thing's matrix and its camera */
static void read_forced(const void *cmd, const int32_t *addr)
{
    struct frame *f = R.f;
    struct node *n;
    struct eye *e;
    const float (*p)[4], (*m)[4];
    float d = 0.0f;
    int k;
    if (R.f->nm >= MAX_MATS || (n = add(K_FORCE, cmd)) == NULL) { R.bad = 1; return; }
    n->m = (int16_t)f->nm++;
    mtx_get(f->mat[n->m], addr);
    if (!R.model || R.top[R.sp] < 0 || R.proj < 0) return;
    p = f->mat[f->node[R.proj].m]; m = f->mat[n->m];
    if (fabsf(p[0][3]) + fabsf(p[1][3]) + fabsf(p[2][3]) <= 0.01f) return; /* a flat one */
    for (k = f->ne - 1; k >= 0 && f->eye[k].proj != R.proj; k--) {}
    if (k < 0) {
        if (f->ne >= MAX_EYES) return;
        k = f->ne++;
        f->eye[k].proj = R.proj; f->eye[k].near_ = -1; f->eye[k].went = -1.0f;
    }
    e = &f->eye[k];
    n->parent = (int16_t)R.top[R.sp]; n->vtx = (int16_t)k; R.product = f->n - 1;
    d = fabsf(m[3][0] - p[3][0]) + fabsf(m[3][1] - p[3][1]) + fabsf(m[3][3] - p[3][3]);
    if (e->near_ < 0 || d < e->best) { e->near_ = f->n - 1; e->best = d; }
}
static int aff_inv(Mat d, const Mat m);
/* where each camera stands: a product's last row is (the thing's place - the camera's) by the projection; by the nearest thing, whose way
 * from the camera is the most exact. 0: not to be told */
static int find_eyes(struct frame *f)
{
    int i, j, k;
    for (i = 0; i < f->ne; i++) {
        struct eye *e = &f->eye[i];
        const struct node *n = &f->node[e->near_];
        const float (*p)[4] = f->mat[f->node[e->proj].m], (*m)[4] = f->mat[n->m], *t = f->mat[f->node[n->parent].m][3];
        static const int col[3] = { 0, 1, 3 };
        float d[3];
        Mat a, v;
        memset(a, 0, sizeof a); a[3][3] = 1.0f;
        for (k = 0; k < 3; k++) { d[k] = m[3][col[k]] - p[3][col[k]]; for (j = 0; j < 3; j++) a[j][k] = p[j][col[k]]; }
        if (!aff_inv(v, a)) return 0;
        for (j = 0; j < 3; j++) e->at[j] = t[j] - (d[0] * v[0][j] + d[1] * v[1][j] + d[2] * v[2][j]);
    }
    return 1;
}
/* the camera halfway: it turns (each axis keeps its length), and stands halfway. 0: a cut */
static int halfway_eye(int i, const struct frame *a, const struct eye *x, const struct frame *b, struct eye *y)
{
    const float (*p)[4] = a->mat[a->node[x->proj].m], (*q)[4] = b->mat[b->node[y->proj].m];
    float d = 0.0f, dot = 0.0f, l[3][4];
    int j, k;
    for (j = 0; j < 4; j++) {
        l[0][j] = sqrtf(p[0][j] * p[0][j] + p[1][j] * p[1][j] + p[2][j] * p[2][j]);
        l[1][j] = sqrtf(q[0][j] * q[0][j] + q[1][j] * q[1][j] + q[2][j] * q[2][j]);
    }
    for (k = 0; k < 3; k++) { d += (x->at[k] - y->at[k]) * (x->at[k] - y->at[k]); dot += p[k][3] * q[k][3]; sEye[i].at[k] = 0.5f * (x->at[k] + y->at[k]); }
    dot /= l[0][3] * l[1][3];
    if (sLog & 2) port_log_always("between: vi %u camera %.1f %.1f %.1f went %.2f, cosine %.4f, width %.3f %.3f\n", hh_vicount, y->at[0], y->at[1], y->at[2], sqrtf(d), dot, l[0][0], l[1][0]);
    y->went = d = sqrtf(d);
    /* (a camera behind a pod goes as fast as that: a leap is much further than it went the frame before) */
    if (d > (x->went < 0.0f ? 4.0f : 1.0f) * hh_between_game.cut_far + 3.0f * x->went || dot < hh_between_game.cut_turn || l[0][0] > 1.5f * l[1][0] || l[1][0] > 1.5f * l[0][0]) return 0;
    for (j = 0; j < 4; j++) for (k = 0; k < 4; k++) sEye[i].p[k][j] = 0.5f * (p[k][j] + q[k][j]);
    for (j = 0; j < 4; j++) {
        float s = sqrtf(sEye[i].p[0][j] * sEye[i].p[0][j] + sEye[i].p[1][j] * sEye[i].p[1][j] + sEye[i].p[2][j] * sEye[i].p[2][j]);
        s = s > 1e-6f ? 0.5f * (l[0][j] + l[1][j]) / s : 1.0f;
        for (k = 0; k < 3; k++) sEye[i].p[k][j] *= s;
    }
    return 1;
}

/* something is drawn with the matrices as they are: src its name, 0: none */
static void read_source(uint32_t src)
{
    struct frame *f = R.f;
    int i, persp = 0;
    if (R.proj >= 0) {
        const float *w = f->world[f->node[R.proj].m][0];
        persp = fabsf(w[3]) + fabsf(w[7]) + fabsf(w[11]) > 0.01f;
        for (i = R.proj; i >= 0; i = f->node[i].parent) { f->node[i].drawn = 1; if (persp) f->node[i].persp = 1; }
    }
    for (i = R.top[R.sp]; i >= 0; i = f->node[i].parent) {
        struct node *n = &f->node[i];
        if (n->src == 0 && src) { n->src = src; n->own = i == R.top[R.sp]; }
        if (persp) n->persp = 1;
        n->drawn = 1;
    }
}
static void read_viewport(const void *vp)
{
    int k;
    for (k = 0; k < 6; k++) if ((k & 3) != 3) {
#if defined(HH_XRAM)
        const int16_t v = *(const int16_t *)(((uintptr_t)vp + (uintptr_t)k * 2) ^ 2); /* (32-bit words in the host's order) */
#else
        const int16_t v = ((const int16_t *)vp)[k];
#endif
        if (k < 3) R.vs[k] = v; else R.vt[k - 4] = v;
    }
    R.vt[2] = R.vs[2]; /* the depth's middle, as every game has it */
}
static void read_rect(const void *cmd, uint32_t w0, uint32_t w1)
{
    struct frame *f = R.f;
    struct node *n;
    struct rect *r;
    const int d = R.depth;
    const uint32_t *const c = (const uint32_t *)cmd;
    const int label = hh_between_game.label ? hh_between_game.label(c, R.tex) : 0;
    R.depth = -1;
    if (label) {
        if (f->nr >= MAX_RECTS || (n = add(K_RECT, cmd)) == NULL) return;
        r = &f->rect[f->nr];
        n->m = (int16_t)f->nr++;
        r->node = (int16_t)(f->n - 1); r->proj = -2; r->label = label;
        r->tex = R.tex ^ (label == 1 ? c[3] * 2654435761u : (c[5] & 0x80008000u) >> 1);
        r->x = (float)((w1 >> 12) & 0xFFF); r->y = (float)(w1 & 0xFFF);
        if (label == 2 && r->x < 3584.0f && r->y < 3584.0f) { /* by where its texture begins, the part in the picture may be cut off at an edge */
            const float ds = (float)(int16_t)(c[5] >> 16), dt = (float)(int16_t)c[5];
            if (ds != 0.0f) r->x -= (float)(int16_t)(c[3] >> 16) * 128.0f / ds;
            if (dt != 0.0f) r->y -= (float)(int16_t)c[3] * 128.0f / dt;
        }
        return;
    }
    if (d < 0 || !R.prim || R.proj < 0 || R.vs[0] == 0.0f || R.vs[1] == 0.0f || R.vs[2] == 0.0f || f->nr >= MAX_RECTS) return;
    { const float *w = f->world[f->node[R.proj].m][0]; if (fabsf(w[3]) + fabsf(w[7]) + fabsf(w[11]) <= 0.01f) return; }
    if ((n = add(K_RECT, cmd)) == NULL) return;
    r = &f->rect[f->nr];
    n->m = (int16_t)f->nr++;
    r->node = (int16_t)(f->n - 1); r->proj = (int16_t)R.proj; r->tex = R.tex;
    r->vs[0] = R.vs[0]; r->vs[1] = R.vs[1]; r->vt[0] = R.vt[0]; r->vt[1] = R.vt[1];
    r->x = ((float)(((w0 >> 12) & 0xFFF) + ((w1 >> 12) & 0xFFF)) * 0.5f - R.vt[0]) / R.vs[0];
    r->y = -((float)((w0 & 0xFFF) + (w1 & 0xFFF)) * 0.5f - R.vt[1]) / R.vs[1];
    r->z = ((float)d / 32.0f - R.vt[2]) / R.vs[2];
}
#ifdef F3DEX_GBI_2
#define OP_VTX_N(w0) (int)(((w0) >> 12) & 0xFF)
#elif defined(F3DEX_GBI) || defined(F3DLP_GBI)
#define OP_VTX_N(w0) (int)(((w0) >> 10) & 0x3F)
#else
#define OP_VTX_N(w0) (int)(((w0) & 0xFFFF) / 16)
#endif
/* vertices the game computes each frame (a shadow on the ground under a thing): they go halfway with their matrix */
static void read_vertices(const void *cmd, uint32_t v, int n)
{
    struct frame *f = R.f;
    struct node *y, *p;
    int i, k;
    if (R.top[R.sp] < 0 || v < PORT_REAL_PTR_MIN || n <= 0 || f->nv + n > MAX_VERTS || (y = add(K_VTX, cmd)) == NULL) return;
    y->m = (int16_t)f->nv; y->end = (int16_t)n;
    for (i = 0; i < n; i++, f->nv++) {
#if defined(HH_XRAM)
        const uint32_t *w = (const uint32_t *)(uintptr_t)v + i * 4;
        f->vert[f->nv][0] = (int16_t)(w[0] >> 16); f->vert[f->nv][1] = (int16_t)w[0]; f->vert[f->nv][2] = (int16_t)(w[1] >> 16);
#else
        memcpy(f->vert[f->nv], ((const Vtx *)(uintptr_t)v)[i].v.ob, 6);
#endif
    }
    p = &f->node[R.top[R.sp]];
    if (p->vtx < 0) { p->vtx = (int16_t)(f->n - 1); return; }
    for (k = p->vtx; f->node[k].next >= 0; k = f->node[k].next) {}
    f->node[k].next = (int16_t)(f->n - 1);
}
/* four vertices, before a camera: do they cover the whole picture? A shade or a flash the game lays before the eye (Surf's blue in Pokemon
 * Stadium): its corners are worked out for this frame's camera, and the one halfway would see past an edge. Noted, for cover() */
static int fresh(uint32_t a);
static int inside(const float p[4][2], float x, float y)
{
    int i, k;
    for (i = 0; i < 4; i++) { /* in one of the four triangles they make */
        int neg = 0, pos = 0;
        for (k = 0; k < 3; k++) {
            const float *a = p[(i + 1 + k) & 3], *b = p[(i + 1 + (k + 1) % 3) & 3];
            const float d = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
            if (d < 0.0f) neg = 1; else pos = 1;
        }
        if (!(neg && pos)) return 1;
    }
    return 0;
}
static void vertex(float d[3], uint32_t v)
{
    int k;
    for (k = 0; k < 3; k++) {
#if defined(HH_XRAM)
        d[k] = *(const int16_t *)(((uintptr_t)v + (uintptr_t)(k * 2)) ^ 2); /* (32-bit words in the host's order) */
#else
        d[k] = ((const int16_t *)(uintptr_t)v)[k];
#endif
    }
}
static int covers(const Mat w, const float v[4][3], float size)
{
    float p[4][2];
    int i, k;
    for (i = 0; i < 4; i++) {
        float q[4];
        for (k = 0; k < 4; k++) q[k] = v[i][0] * w[0][k] + v[i][1] * w[1][k] + v[i][2] * w[2][k] + w[3][k];
        if (q[3] < 1e-3f) return 0;
        p[i][0] = q[0] / q[3]; p[i][1] = q[1] / q[3];
    }
    return inside(p, size, size) && inside(p, size, -size) && inside(p, -size, size) && inside(p, -size, -size);
}
static void read_cover(const void *cmd, uint32_t v)
{
    struct frame *f = R.f;
    struct node *y;
    const float *p;
    float c[4][3];
    Mat w;
    int i, k;
    if (R.top[R.sp] < 0 || R.proj < 0 || v < PORT_REAL_PTR_MIN || f->nv + 4 > MAX_VERTS) return;
    p = f->world[f->node[R.proj].m][0];
    if (fabsf(p[3]) + fabsf(p[7]) + fabsf(p[11]) <= 0.01f) return; /* a flat one: it stands anyway */
    if (R.product >= 0) memcpy(w, f->mat[f->node[R.product].m], sizeof w);
    else mat_mul(w, f->world[f->node[R.top[R.sp]].m], f->world[f->node[R.proj].m]);
    for (i = 0; i < 4; i++) vertex(c[i], v + (uint32_t)i * 16);
    if (!covers(w, (const float (*)[3])c, 0.9f) || (y = add(K_VTX, cmd)) == NULL) return;
    y->m = (int16_t)f->nv; y->end = 4; y->own = 1; y->load = (uint8_t)fresh(v);
    y->parent = (int16_t)R.top[R.sp]; y->first = (int16_t)R.proj; y->last = (int16_t)R.product;
    for (i = 0; i < 4; i++, f->nv++) for (k = 0; k < 3; k++) f->vert[f->nv][k] = (int16_t)c[i][k];
}
/* those of y, x's in the frame before: 1: halfway, 0: they are not the same ones, or went too far. *moved: they moved. rest: a
 * vertex is a whole number, and half a unit is enough to lose a shadow in the ground: what they miss, for their matrix */
static int halfway_vertices(const struct frame *a, const struct node *x, struct frame *b, const struct node *y, int *moved, float rest[3])
{
    int i = x->vtx, j = y->vtx, n, k, all = 0, odd[3] = { 0, 0, 0 };
    for (; i >= 0 && j >= 0; i = a->node[i].next, j = b->node[j].next) {
        const int16_t *p = a->vert[a->node[i].m], *q = b->vert[b->node[j].m];
        int16_t *o = sVert[b->node[j].m];
        n = b->node[j].end * 3;
        if (a->node[i].end * 3 != n) return 0;
        for (k = 0; k < n; k++) {
            if ((float)abs(p[k] - q[k]) > hh_between_game.vert) return 0;
            if (p[k] != q[k]) *moved = 1;
            o[k] = (int16_t)((p[k] + q[k]) >> 1);
            odd[k % 3] += (p[k] + q[k]) & 1;
        }
        all += b->node[j].end;
    }
    for (k = 0; k < 3; k++) rest[k] = all ? 0.5f * (float)odd[k] / (float)all : 0.0f;
    return i < 0 && j < 0;
}
/* (tests) the vertices the game changed since they were last drawn from the same place */
static void log_vertices(uint32_t v, uint32_t w0)
{
    static struct { uint32_t a, h; } t[8192] SAVESTATE_EXCLUDE; /* a: the address and the number (it is a multiple of 8) */
    const int n = OP_VTX_N(w0);
    const uint32_t *p = (const uint32_t *)(uintptr_t)v;
    uint32_t h = 2166136261u;
    int i, k = (int)((v >> 3) % 8192);
    const uint32_t key = v ^ ((uint32_t)n << 25) ^ (uint32_t)(n & 7);
    if (v < PORT_REAL_PTR_MIN) return;
    for (i = 0; i < n; i++) { h = (h ^ p[i * 4]) * 16777619u; h = (h ^ (p[i * 4 + 1] >> 16)) * 16777619u; }
    while (t[k].a && t[k].a != key) k = (k + 1) & 8191;
    if (t[k].a && t[k].h != h) port_log_always("between: vi %u vertices %08X, %d of them, have moved, matrix %08X\n", hh_vicount, v, n, R.top[R.sp] >= 0 ? R.f->node[R.top[R.sp]].place : 0);
    t[k].a = key; t[k].h = h;
}
static int fresh(uint32_t a) { return hh_between_game.fresh && hh_between_game.fresh(a); }

/* (hh_between_game.body) where a part's vertices are */
static void read_corners(uint32_t v, int n)
{
    struct node *y = R.top[R.sp] >= 0 ? &R.f->node[R.top[R.sp]] : NULL;
    int i, k;
    if (!y || v < PORT_REAL_PTR_MIN) return;
    for (i = 0; i < n; i++) for (k = 0; k < 3; k++) {
#if defined(HH_XRAM)
        const int16_t p = *(const int16_t *)(((uintptr_t)v + (uintptr_t)(i * 16 + k * 2)) ^ 2); /* (32-bit words in the host's order) */
#else
        const int16_t p = ((const int16_t *)(uintptr_t)v)[i * 8 + k];
#endif
        if (k == 0 && y->lo[0] > y->hi[0]) { y->lo[0] = y->hi[0] = p; y->lo[1] = y->lo[2] = 32767; y->hi[1] = y->hi[2] = -32768; }
        if (p < y->lo[k]) y->lo[k] = p;
        if (p > y->hi[k]) y->hi[k] = p;
    }
}

static void read_list(const uint32_t *c, int depth, int s2d)
{
    uint32_t half1 = 0;
    for (;; c += 2) {
        const uint32_t w0 = c[0], w1 = c[1];
        if (--R.left <= 0) { R.bad = 1; return; }
#if defined(K64)
        if (s2d) { /* S2DEX's own commands: only what leads to other lists, or reads a picture */
            switch (w0 >> 24) {
                case 0x01: case 0x02: case 0x05: case 0x06: case 0x07: case 0x08: case 0x0B: case 0xDA: case 0xDC: case 0xE4: continue;
                case 0x04: continue; /* G_SELECT_DL: not used by this game */
                case 0x09: case 0x0A: R.tex = (uint32_t)(uintptr_t)gfx_between_addr(((const uint32_t *)gfx_between_addr(w1))[4]); goto image;
            }
        }
#endif
        switch (w0 >> 24) {
            case (uint8_t)G_ENDDL: return;
            case (uint8_t)G_DL: {
                const uint32_t *to = (const uint32_t *)gfx_between_addr(w1);
                if ((uintptr_t)to < PORT_REAL_PTR_MIN) { if ((w0 >> 16) & 1) return; break; }
                if (!s2d && !fresh((uint32_t)(uintptr_t)to)) read_source((uint32_t)(uintptr_t)to);
                if ((w0 >> 16) & 1) { c = to - 2; break; }
                if (depth < 18) {
                    struct node *n = add(K_CALL, c);
                    if (!n) return;
                    read_list(to, depth + 1, s2d);
                    n->end = (int16_t)R.f->n;
                    if (R.bad) return;
                }
                break;
            }
            case (uint8_t)G_MTX:
                if (!s2d) read_matrix(c, OP_MTX_BITS(w0), OP_MTX_PUSH(w0) != 0, (const int32_t *)gfx_between_addr(w1));
                if (R.bad) return;
                break;
            case (uint8_t)G_POPMTX: {
#ifdef F3DEX_GBI_2
                int k = (int)(w1 / 64);
#else
                int k = 1;
#endif
                while (k-- > 0 && R.sp > 0) R.sp--;
                break;
            }
            case (uint8_t)G_MOVEWORD: {
#ifdef F3DEX_GBI_2
                const uint32_t idx = (w0 >> 16) & 0xFF, off = w0 & 0xFFFF;
#else
                const uint32_t idx = w0 & 0xFF, off = (w0 >> 8) & 0xFFFF;
#endif
                if (idx == G_MW_SEGMENT) gfx_between_segments()[(off >> 2) & 15] = w1;
                break;
            }
            case (uint8_t)G_VTX: {
                const uint32_t v = (uint32_t)(uintptr_t)gfx_between_addr(w1);
                if (sLog & 64) log_vertices(v, w0);
                if (R.screen && !R.aside) { R.bad = 2; return; }
                if (hh_between_game.body > 0.0f && !s2d) read_corners(v, OP_VTX_N(w0));
                if (hh_between_game.computed && !s2d && hh_between_game.computed(v)) {
                    read_vertices(c, v, OP_VTX_N(w0));
                    if (R.bad) return;
                    read_source(R.tex ? R.tex ^ 0x40000000u : 1);
                    break;
                }
                if (!s2d && OP_VTX_N(w0) == 4) { read_cover(c, v); if (R.bad) return; }
                read_source(!fresh(v) ? v : R.tex ? R.tex ^ 0x40000000u : 0);
                break;
            }
#ifdef F3DEX_GBI_2
            case 0x04: { /* G_BRANCH_Z: either way, by a depth not known here: as a call, then what follows */
                const uint32_t *to = (const uint32_t *)gfx_between_addr(half1);
                struct node *n;
                if ((uintptr_t)to < PORT_REAL_PTR_MIN || depth >= 18) break;
                if ((n = add(K_CALL, c)) == NULL) return;
                read_list(to, depth + 1, s2d);
                n->end = (int16_t)R.f->n;
                if (R.bad) return;
                break;
            }
#if defined(K64)
            case 0xDD: { extern int gfx_between_is_s2d(uint32_t); s2d = gfx_between_is_s2d(w1); break; } /* another microcode */
#endif
#endif
            case (uint8_t)G_RDPHALF_1: half1 = w1; break;
            case (uint8_t)G_MOVEMEM:
#ifdef F3DEX_GBI_2
                if (hh_between_game.forced && (w0 & 0xFF) == G_MV_MATRIX) { read_forced(c, (const int32_t *)gfx_between_addr(w1)); if (R.bad) return; break; }
#endif
#ifdef F3DEX_GBI_2
                if (!s2d && (w0 & 0xFF) == G_MV_VIEWPORT) read_viewport(gfx_between_addr(w1));
#else
                if (((w0 >> 16) & 0xFF) == G_MV_VIEWPORT) read_viewport(gfx_between_addr(w1));
#endif
                break;
            case (uint8_t)G_SETPRIMDEPTH: R.depth = (int)((w1 >> 16) & 0x7FFF); break;
            case (uint8_t)G_SETOTHERMODE_L: {
#ifdef F3DEX_GBI_2
                const int len = (int)(w0 & 0xFF) + 1, sft = 32 - (int)((w0 >> 8) & 0xFF) - len;
#else
                const int len = (int)(w0 & 0xFF), sft = (int)((w0 >> 8) & 0xFF);
#endif
                if (sft <= 2 && sft + len > 2) R.prim = (w1 >> 2) & 1;
                else if (sft == 3) R.prim = 0;
                break;
            }
            case (uint8_t)G_RDPSETOTHERMODE: R.prim = (w1 >> 2) & 1; break;
            case (uint8_t)G_TEXRECT:
                if (R.screen) { if (!R.aside) { R.bad = 2; return; } R.screen = 0; }
                if (!s2d && !R.aside) read_rect(c, w0, w1);
                break;
            case (uint8_t)G_SETZIMG: R.z = (uint32_t)(uintptr_t)gfx_between_addr(w1); break;
            case (uint8_t)G_SETCIMG: {
                const uint32_t a = (uint32_t)(uintptr_t)gfx_between_addr(w1);
                if (a == R.z) break;
                if (hh_between_game.aside && (R.aside = hh_between_game.aside(a)) != 0) break;
                if ((w0 & 0xFFF) + 1 < 256 || (w0 & 0xFFF) + 1 > 320 || (R.f->img && R.f->img != a)) { R.bad = 2; return; } /* a picture made for later */
                R.f->img = a;
                break;
            }
            case (uint8_t)G_SETTIMG:
                R.tex = (uint32_t)(uintptr_t)gfx_between_addr(w1);
#if defined(K64)
            image:
#endif
            {
                int i;
                for (i = 0; i < 4; i++) if (sImg[i] && R.tex - sImg[i] < 320u * 230u * 2u) { /* a frame buffer as a texture */
                    if (!hh_between_game.aside) { R.bad = 2; return; }
                    break;
                }
                R.screen = i < 4;
                break;
            }
        }
    }
}

/* ---------------------------------------------------------------- pairing */
static float apart(const struct frame *a, const struct node *x, const struct frame *b, const struct node *y, const Mat *move)
{
    const float *p = a->world[x->m][3], *q = b->world[y->m][3];
    float d = 0.0f;
    int j;
    if (y->cam >= 0) move = (const Mat *)&sCamMove[y->cam];
    for (j = 0; j < 3; j++) {
        const float v = move ? p[0] * (*move)[0][j] + p[1] * (*move)[1][j] + p[2] * (*move)[2][j] + (*move)[3][j] : p[j];
        d += (v - q[j]) * (v - q[j]);
    }
    return d;
}
/* a part that stays where it was on its body, however far the body went */
static int on_body(const struct frame *a, const struct node *x, const struct frame *b, const struct node *y)
{
    const float *p = a->mat[x->m][3], *q = b->mat[y->m][3], n = hh_between_game.near;
    return y->parent >= 0 && b->node[y->parent].pair == x->parent && (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]) <= n * n;
}
/* they are seen by the same camera */
static int same_cam(const struct node *x, const struct frame *b, const struct node *y) { return y->cam < 0 ? x->cam < 0 : x->cam == b->cam[y->cam].from; }
/* a limit (far, near) for this thing (hh_between_game.deep) */
static float reach(float l, const struct frame *b, const struct node *y)
{
    const float *p = b->world[y->m][3];
    float d;
    if (hh_between_game.deep <= 0.0f || !y->persp) return l;
    d = hh_between_game.deep * sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (d < 0.25f * hh_between_game.far) d = 0.25f * hh_between_game.far;
    return d >= hh_between_game.far ? l : l * d / hh_between_game.far;
}
static int within(float far, float d, const struct node *n) { return n->kind == K_PROJ || !n->persp || d <= far * far; }

/* could the one projection be the other a frame later? The field of view hardly changes in a frame (the columns' lengths say it,
 * whichever way a camera multiplied into it looks), and depth stays depth */
static int like_proj(const Mat m0, const Mat m1)
{
    int c;
    if ((fabsf(m0[0][3]) + fabsf(m0[1][3]) + fabsf(m0[2][3]) > 0.01f) != (fabsf(m1[0][3]) + fabsf(m1[1][3]) + fabsf(m1[2][3]) > 0.01f)) return 0;
    for (c = 0; c < 2; c++) {
        const float p = m0[0][c] * m0[0][c] + m0[1][c] * m0[1][c] + m0[2][c] * m0[2][c], q = m1[0][c] * m1[0][c] + m1[1][c] * m1[1][c] + m1[2][c] * m1[2][c];
        if (p > 1.5f * q || q > 1.5f * p) return 0;
    }
    return 1;
}
/* Things that share a source and have no place to go by (a cloud of a few hundred sparks): those of the frame before that have no partner yet and
 * this frame's, each sorted along x, so that the nearest is found without going through all of them for each */
static struct {
    const struct node *of;   /* one of them; NULL: none are held */
    uint32_t src; int load, cam;
    int na, nb;              /* without a partner */
    int first, n[2], sorted; /* the first of a's without one, in the list's order (an index of at[0]) */
    int16_t at[2][MAX_NODES], by[2][MAX_NODES]; /* the notes in the list's order, and by x */
    float pos[2][MAX_NODES][3];                 /* (by the note) where they are, the frame before's moved with the camera */
} G SAVESTATE_EXCLUDE;
static int by_x(const void *p, const void *q, int k)
{
    const float x = G.pos[k][*(const int16_t *)p][0], y = G.pos[k][*(const int16_t *)q][0];
    return x < y ? -1 : x > y ? 1 : *(const int16_t *)p - *(const int16_t *)q;
}
static int by_x0(const void *p, const void *q) { return by_x(p, q, 0); }
static int by_x1(const void *p, const void *q) { return by_x(p, q, 1); }
static void group(const struct frame *a, int ha, const struct frame *b, int hb, const struct node *y, const Mat *move)
{
    int j, k;
    if (G.of && G.src == y->src && G.load == y->load && G.cam == y->cam) return;
    G.of = y; G.src = y->src; G.load = y->load; G.cam = y->cam;
    G.n[0] = G.n[1] = G.first = G.sorted = 0;
    if (y->cam >= 0) move = (const Mat *)&sCamMove[y->cam];
    for (j = ha; j >= 0; j = a->node[j].next) {
        const struct node *x = &a->node[j];
        const float *p = a->world[x->m][3];
        if (x->used || x->src != y->src || x->load != y->load || !same_cam(x, b, y)) continue;
        for (k = 0; k < 3; k++) G.pos[0][j][k] = move ? p[0] * (*move)[0][k] + p[1] * (*move)[1][k] + p[2] * (*move)[2][k] + (*move)[3][k] : p[k];
        G.at[0][G.n[0]++] = (int16_t)j;
    }
    for (j = hb; j >= 0; j = b->node[j].next) {
        const struct node *z = &b->node[j];
        if (z->pair >= 0 || z->used == 2 || z->src != y->src || z->load != y->load || z->cam != y->cam) continue;
        memcpy(G.pos[1][j], b->world[z->m][3], sizeof G.pos[1][j]);
        G.at[1][G.n[1]++] = (int16_t)j;
    }
    G.na = G.n[0]; G.nb = G.n[1];
}
/* the nearest to p of the k's that has no partner yet (the first in the list's order of two as near), not the note but, nearer than bd: its note, or -1 */
static int nearest(const struct frame *f, int k, const float p[3], int but, float *bd)
{
    const int16_t *const by = G.by[k];
    int lo = 0, hi = G.n[k], best = -1, l, r;
    while (lo < hi) { const int m = (lo + hi) / 2; if (G.pos[k][by[m]][0] < p[0]) lo = m + 1; else hi = m; }
    for (l = lo - 1, r = lo; l >= 0 || r < G.n[k]; ) {
        const float dl = l >= 0 ? p[0] - G.pos[k][by[l]][0] : 1e30f, dr = r < G.n[k] ? G.pos[k][by[r]][0] - p[0] : 1e30f;
        const int left = dl <= dr, j = left ? by[l--] : by[r++];
        const float dx = left ? dl : dr, *const q = G.pos[k][j];
        float d;
        if (*bd >= 0.0f && dx * dx > *bd) break;
        if (j == but || (k == 0 ? f->node[j].used != 0 : f->node[j].pair >= 0 || f->node[j].used == 2)) continue;
        d = (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]);
        if (*bd < 0.0f || d < *bd || (best >= 0 && d == *bd && j < best)) { *bd = d; best = j; }
    }
    return best;
}
/* (hh_between_game.trail) each puff with the one that lay nearest to the same place before the camera, and was as large */
static float size2(const Mat m) { int k; float s = 0.0f; for (k = 0; k < 9; k++) s += m[k / 3][k % 3] * m[k / 3][k % 3]; return s; }
static void pair_trail(struct frame *a, int ha, struct frame *b, int hb)
{
    int i, j;
    for (i = hb; i >= 0; i = b->node[i].next) {
        struct node *y = &b->node[i];
        const float *q = b->mat[y->m][3], sy = size2(b->mat[y->m]);
        int best = -1;
        float bd = 36.0f; /* 6 units */
        if (y->pair >= 0 || !y->persp || !y->src || !hh_between_game.trail(y->src)) continue;
        for (j = ha; j >= 0; j = a->node[j].next) {
            const struct node *x = &a->node[j];
            const float *p = a->mat[x->m][3];
            float d = 0.0f, sx;
            int k;
            if (x->used || !x->src || x->load != y->load || !hh_between_game.trail(x->src)) continue;
            sx = size2(a->mat[x->m]);
            if (sx > 1.7f * sy || sy > 1.7f * sx) continue;
            for (k = 0; k < 3; k++) { const float v = (p[k] - a->eye[0].at[k]) - (q[k] - b->eye[0].at[k]); d += v * v; }
            if (d < bd) { bd = d; best = j; }
        }
        if (best >= 0) { y->pair = (int16_t)best; a->node[best].used = 1; }
    }
}
/* the matrices under one parent (heads of the two lists) */
static void pair_list(struct frame *a, int ha, struct frame *b, int hb, const Mat *move)
{
    static int16_t sum1[1024] SAVESTATE_EXCLUDE, sumn[MAX_NODES] SAVESTATE_EXCLUDE;
    int i, j, at = ha, again, summed = 0;
#define MAT_SUM(m, src) ({ uint32_t w_[16], h_ = (src); int k_; memcpy(w_, (m), 64); for (k_ = 0; k_ < 16; k_++) h_ = (h_ << 5 | h_ >> 27) ^ w_[k_]; (h_ * 2654435761u) >> 22; })
    for (i = hb; i >= 0; i = b->node[i].next) { /* the same place and source */
        struct node *y = &b->node[i];
        int k;
        if (!y->place) continue;
        for (k = 0, j = at; k < 2; k++, j = ha) { /* from after the last one found, then from the start */
            for (; j >= 0; j = a->node[j].next) {
                struct node *x = &a->node[j];
                if (x->used || x->place != y->place || x->src != y->src || x->load != y->load || !same_cam(x, b, y)) continue;
                if (!within(reach(hh_between_game.far, b, y), apart(a, x, b, y, move), y) && !on_body(a, x, b, y)) { y->used = 2; continue; }
                y->pair = (int16_t)j; x->used = 1; at = x->next;
                break;
            }
            if (y->pair >= 0) break;
        }
    }
    for (i = hb; i >= 0; i = b->node[i].next) { /* no place to go by: what stands still. (One tree more or less at the edge of the
                                                 * picture would make each the next one's partner) */
        struct node *y = &b->node[i];
        if (y->pair >= 0 || y->place || (!y->src && y->kind != K_PROJ)) continue;
        if (!summed) { /* (those of the frame before, in the list's order under each sum) */
            static int16_t last[1024] SAVESTATE_EXCLUDE;
            memset(sum1, 0xFF, sizeof sum1);
            for (j = ha; j >= 0; j = a->node[j].next) {
                const uint32_t h = MAT_SUM(a->mat[a->node[j].m], a->node[j].src);
                sumn[j] = -1;
                if (sum1[h] < 0) sum1[h] = (int16_t)j; else sumn[last[h]] = (int16_t)j;
                last[h] = (int16_t)j;
            }
            summed = 1;
        }
        for (j = sum1[MAT_SUM(b->mat[y->m], y->src)]; j >= 0; j = sumn[j]) {
            struct node *x = &a->node[j];
            if (x->used || x->src != y->src || x->load != y->load || !same_cam(x, b, y) || memcmp(a->mat[x->m], b->mat[y->m], sizeof(Mat)) != 0) continue;
            y->pair = (int16_t)j; x->used = 1;
            break;
        }
    }
    G.of = NULL;
    do for (again = 0, i = hb; i >= 0; i = b->node[i].next) { /* the same source */
        struct node *y = &b->node[i];
        int na = 0, nb = 0, best = -1;
        float bd = 0.0f;
        if (y->pair >= 0 || !y->src || (!y->place && y->used == 2)) continue;
        if (!y->place) {
            group(a, ha, b, hb, y, move);
            na = G.na; nb = G.nb;
            if (!na) continue;
            if (na == nb) { /* as many as before: in order */
                while (a->node[G.at[0][G.first]].used) G.first++;
                best = G.at[0][G.first];
                { const float *p = G.pos[0][best], *q = G.pos[1][i]; bd = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]); }
            } else {
                float od;
                if (!G.sorted) {
                    memcpy(G.by, G.at, sizeof(int16_t) * (size_t)G.n[0]); memcpy(G.by[1], G.at[1], sizeof(int16_t) * (size_t)G.n[1]);
                    qsort(G.by[0], (size_t)G.n[0], sizeof(int16_t), by_x0); qsort(G.by[1], (size_t)G.n[1], sizeof(int16_t), by_x1);
                    G.sorted = 1;
                }
                bd = -1.0f; best = nearest(a, 0, G.pos[1][i], -1, &bd);
                od = bd;
                if (best >= 0 && nearest(b, 1, G.pos[0][best], i, &od) >= 0) { again = 1; continue; } /* one that is nearer still to another of this frame's is that one's */
            }
            /* no place to go by: one that hardly moved doesn't leap off now: it is gone, and this is a new one like it */
            if (y->persp && a->node[best].went >= 0.0f) { const float l = reach(hh_between_game.near, b, y) + 4.0f * a->node[best].went; if (bd > l * l) { y->used = 2; G.nb--; continue; } }
            if (!within(reach(hh_between_game.far, b, y), bd, y)) { y->used = 2; G.nb--; continue; }
            y->pair = (int16_t)best; a->node[best].used = 1; G.na--; G.nb--;
            continue;
        }
        for (j = ha; j >= 0; j = a->node[j].next) if (!a->node[j].used && a->node[j].src == y->src && a->node[j].load == y->load && same_cam(&a->node[j], b, y)) na++;
        if (!na) continue;
        for (j = i; j >= 0; j = b->node[j].next) if (b->node[j].pair < 0 && b->node[j].src == y->src && b->node[j].load == y->load && b->node[j].cam == y->cam) nb++;
        for (j = ha; j >= 0; j = a->node[j].next) {
            struct node *x = &a->node[j];
            float d;
            if (x->used || x->src != y->src || x->load != y->load || !same_cam(x, b, y)) continue;
            d = apart(a, x, b, y, move);
            if (best < 0 || d < bd) { best = j; bd = d; }
            if (na == nb) break;
        }
        if (!within(reach(hh_between_game.near, b, y), bd, y)) { y->used = 2; continue; } /* another place: made anew, a like thing or the same */
        y->pair = (int16_t)best; a->node[best].used = 1;
        G.of = NULL;
    } while (again);
    for (i = hh_between_game.twins ? hb : -1; i >= 0; i = b->node[i].next) { /* another list of the same model */
        struct node *y = &b->node[i];
        int best = -1;
        float bd = 0.0f;
        if (y->pair >= 0 || !y->src || y->place || !y->persp) continue;
        for (j = ha; j >= 0; j = a->node[j].next) {
            const struct node *x = &a->node[j];
            const uint32_t s = x->src > y->src ? x->src - y->src : y->src - x->src;
            const float d = x->used || !x->src || s == 0 || s > hh_between_game.twins || x->load != y->load || !same_cam(x, b, y) ? -1.0f : apart(a, x, b, y, move);
            float l = reach(hh_between_game.near, b, y) + (x->went > 0.0f ? 2.0f * x->went : 0.0f), t = 0.0f;
            int k;
            if (d < 0.0f || d > l * l || (best >= 0 && d >= bd)) continue;
            for (k = 0; k < 9; k++) t += fabsf(a->mat[x->m][k / 3][k % 3] - b->mat[y->m][k / 3][k % 3]);
            if (t < 0.4f) { best = j; bd = d; }
        }
        if (best >= 0) { y->pair = (int16_t)best; y->used = 0; a->node[best].used = 1; }
    }
    for (i = hb; i >= 0; i = b->node[i].next) { /* the same place, or for want of places the same number: something else is drawn with it */
        struct node *y = &b->node[i];
        if (y->pair >= 0) continue;
        for (j = ha; j >= 0; j = a->node[j].next) {
            struct node *x = &a->node[j];
            if (x->used || x->load != y->load || x->place != y->place || !same_cam(x, b, y)) continue;
            if (!y->place && y->own) break;
            if (!y->place && y->kind == K_PROJ && !like_proj(a->mat[x->m], b->mat[y->m])) continue; /* another camera: one more or one less in this frame */
            if (!within(reach(hh_between_game.near, b, y), apart(a, x, b, y, move), y)) { y->used = 2; break; }
            y->pair = (int16_t)j; x->used = 1;
            break;
        }
    }
}

/* the figures whose parts have no matrix above them (hh_between_game.body) */
static void find_bodies(struct frame *f)
{
    const float far = hh_between_game.body * hh_between_game.body;
    int i, k, at_ = -1;
    if (far <= 0.0f) return;
    for (i = f->head[0]; i >= 0; i = f->node[i].next) {
        struct node *n = &f->node[i], *o = at_ >= 0 ? &f->node[at_] : NULL;
        float d = 0.0f;
        if (!n->persp || !n->load || !is_affine(f->mat[n->m])) continue;
        if (!n->src) continue; /* (nothing of its own: it is neither in it nor the end of it) */
        for (k = 0; o && k < 3; k++) d += (f->mat[n->m][3][k] - f->mat[o->m][3][k]) * (f->mat[n->m][3][k] - f->mat[o->m][3][k]);
        if (!o || n->src == o->src || n->src - o->src + 0x8000u > 0x10000u || d > far) o = n, at_ = i;
        n->body = (int16_t)at_;
    }
}
/* the middle of what is drawn with y, by m */
static void middle(float c[3], const struct node *y, const Mat m)
{
    float p[3];
    int k;
    for (k = 0; k < 3; k++) p[k] = y->lo[0] > y->hi[0] ? 0.0f : 0.5f * ((float)y->lo[k] + (float)y->hi[k]);
    for (k = 0; k < 3; k++) c[k] = p[0] * m[0][k] + p[1] * m[1][k] + p[2] * m[2][k] + m[3][k];
}
/* A part of such a figure. Its matrix turns it about a point that may lie far from it, so halfway between the two places alone
 * put it beside the rest of the figure: it is its middle that goes halfway, and it turns by half the angle, however wide. */
static void halfway_part(Mat d, const Mat a, const Mat b, const struct node *y)
{
    float ca[3], cb[3], c[3], la[3], lb[3], q[3][3], w, x, u, z, l;
    int i, j, k, like = 1;
    halfway(d, a, b);
    for (i = 0; i < 3; i++) {
        la[i] = sqrtf(a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2]); lb[i] = sqrtf(b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2]);
        if (la[i] < 1e-9f || lb[i] < 1e-9f || la[i] > 2.0f * lb[i] || lb[i] > 2.0f * la[i]) like = 0;
    }
    if (like) { /* the turn from a to b, as a quaternion, and half of it (its axes at right angles, or it is left as it was) */
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) for (q[i][j] = 0.0f, k = 0; k < 3; k++) q[i][j] += a[k][i] * b[k][j] / (la[k] * lb[k]);
        w = 1.0f + q[0][0] + q[1][1] + q[2][2]; x = q[1][2] - q[2][1]; u = q[2][0] - q[0][2]; z = q[0][1] - q[1][0];
        l = sqrtf(w * w + x * x + u * u + z * z);
        if (w > 0.05f && fabsf(l * l - 4.0f * w) < 0.1f * w) {
            w = w / l + 1.0f; x /= l; u /= l; z /= l;
            l = sqrtf(w * w + x * x + u * u + z * z); w /= l; x /= l; u /= l; z /= l;
            const float h[3][3] = { { 1 - 2 * (u * u + z * z), 2 * (x * u + w * z), 2 * (x * z - w * u) }, { 2 * (x * u - w * z), 1 - 2 * (x * x + z * z), 2 * (u * z + w * x) }, { 2 * (x * z + w * u), 2 * (u * z - w * x), 1 - 2 * (x * x + u * u) } };
            for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) d[i][j] = 0.5f * (la[i] + lb[i]) / la[i] * (a[i][0] * h[0][j] + a[i][1] * h[1][j] + a[i][2] * h[2][j]);
        }
    }
    middle(ca, y, a); middle(cb, y, b); middle(c, y, d);
    for (k = 0; k < 3; k++) d[3][k] += 0.5f * (ca[k] + cb[k]) - c[k];
}
/* A figure put somewhere else: most of its parts are too far from where they were. Then none of it goes halfway, or an arm that went
 * far before (a longer way allowed) takes the rest along. */
static void figure_moved(struct frame *b, int o)
{
    int i, far = 0, ok = 0;
    for (i = o; i >= 0; i = b->node[i].next) {
        if (b->node[i].body != o) { if (b->node[i].src) break; continue; }
        if (b->node[i].pair >= 0) ok++; else if (b->node[i].used == 2) far++;
    }
    if (far <= ok) return;
    for (i = o; i >= 0; i = b->node[i].next) {
        if (b->node[i].body != o) { if (b->node[i].src) break; continue; }
        b->node[i].pair = -1; b->node[i].used = 2; b->node[i].went = 0.0f; /* (and not far in the next frame) */
    }
}
/* a part a figure did not have before (another picture of its hand): on the part next to it, as in the newer frame */
static void halfway_new_part(const struct frame *b, struct node *y)
{
    const struct node *near_ = NULL;
    float best = 0.0f, c[3], cz[3];
    Mat t;
    int i, k;
    middle(c, y, b->mat[y->m]);
    for (i = y->body; i >= 0; i = b->node[i].next) {
        const struct node *z = &b->node[i];
        float d = 0.0f;
        if (z->body != y->body) { if (z->src) break; continue; }
        if (z->pair < 0) continue;
        middle(cz, z, b->mat[z->m]);
        for (k = 0; k < 3; k++) d += (cz[k] - c[k]) * (cz[k] - c[k]);
        if (!near_ || d < best) { near_ = z; best = d; }
    }
    if (!near_ || !near_->act || !aff_inv(t, b->mat[near_->m])) return;
    mat_mul(t, b->mat[y->m], t); mat_mul(sOut[y->m], t, sOut[near_->m]);
    y->act = 1;
}

/* the camera's move where it is part of the modelview: what most matrices have in common. 0: nothing in common */
static int view_move(const struct frame *a, const struct frame *b, Mat move)
{
    static Mat c[48] SAVESTATE_EXCLUDE; static int w[48] SAVESTATE_EXCLUDE;
    int i, j, n = 0, all = 0, best = -1;
    for (i = b->head[0]; i >= 0 && n < 48; i = b->node[i].next) {
        const struct node *y = &b->node[i];
        Mat inv;
        int k;
        if (y->pair < 0 || !y->persp || !is_affine(b->mat[y->m]) || !aff_inv(inv, a->mat[a->node[y->pair].m])) continue;
        mat_mul(inv, inv, b->mat[y->m]);
        for (j = 0; j < n; j++) {
            float d = 0.0f, e = 0.0f;
            for (k = 0; k < 9; k++) d += fabsf(inv[k / 3][k % 3] - c[j][k / 3][k % 3]);
            for (k = 0; k < 3; k++) e += fabsf(inv[3][k] - c[j][3][k]);
            if (d < 0.02f && e < hh_between_game.far * 0.05f) break;
        }
        if (j == n) { memcpy(c[n], inv, sizeof(Mat)); w[n++] = 0; }
        w[j]++; all++;
    }
    for (j = 0; j < n; j++) if (best < 0 || w[j] > w[best]) best = j;
    if (best < 0) return 0;
    memcpy(move, c[best], sizeof(Mat));
    return w[best] * 3 >= all;
}

/* the camera's move from a to b (world into the camera's space): 1: a cut */
static int is_cut(const Mat a, const Mat b)
{
    Mat ia, ib;
    float d = 0.0f, dot = 0.0f, la = 0.0f, lb = 0.0f;
    int j;
    if (!aff_inv(ia, a) || !aff_inv(ib, b)) return 1;
    for (j = 0; j < 3; j++) {
        d += (ia[3][j] - ib[3][j]) * (ia[3][j] - ib[3][j]);
        dot += a[j][2] * b[j][2]; la += a[j][2] * a[j][2]; lb += b[j][2] * b[j][2];
    }
    if (sLog & 2) port_log_always("between: camera moved %.1f, cosine %.4f\n", sqrtf(d), dot / sqrtf(la * lb));
    if (hh_between_game.leap > 0.0f) {
        const float w = sqrtf(d);
        if (w > sLeapt[1]) sLeapt[1] = w;
        if (w > hh_between_game.leap * (sLeapt[0] < 0.0f ? 4.0f : 1.0f) + 3.0f * (sLeapt[0] < 0.0f ? 0.0f : sLeapt[0])) return 1;
    }
    return d > hh_between_game.cut_far * hh_between_game.cut_far || dot < hh_between_game.cut_turn * sqrtf(la * lb);
}
/* (behind) Which camera of the frame before is which now? Many have the same projection, and one more or less among them moves the
 * others on by one: so the nearest two are the same, then the nearest of the rest. One too many goes with the nearest of all. */
static void pair_cameras(const struct frame *a, struct frame *b)
{
    static float d[MAX_CAMS][MAX_CAMS] SAVESTATE_EXCLUDE;
    uint32_t used = 0;
    int i, j, k, n;
    for (i = 0; i < b->nc; i++) b->cam[i].from = -1;
    for (j = 0; j < a->nc; j++) {
        Mat ia, t;
        const int ok = aff_inv(ia, a->cam[j].m);
        for (i = 0; i < b->nc; i++) {
            d[i][j] = 1e30f;
            if (!ok || !like_proj(a->mat[a->node[a->cam[j].key].m], b->mat[b->node[b->cam[i].key].m])) continue;
            mat_mul(t, ia, b->cam[i].m);
            for (k = 0, d[i][j] = 0.0f; k < 12; k++) d[i][j] += fabsf(t[k / 3][k % 3] - (k % 4 == 0 && k < 9 ? 1.0f : 0.0f)) * (k < 9 ? hh_between_game.cut_far : 1.0f);
        }
    }
    for (n = 0; n < b->nc; n++) {
        int bi = -1, bj = -1;
        for (i = 0; i < b->nc; i++) if (b->cam[i].from < 0) for (j = 0; j < a->nc; j++) if (!(used >> j & 1) && d[i][j] < 1e30f && (bi < 0 || d[i][j] < d[bi][bj])) { bi = i; bj = j; }
        if (bi < 0) break;
        b->cam[bi].from = bj; used |= 1u << bj;
    }
    for (i = 0; i < b->nc; i++) if (b->cam[i].from < 0) for (j = 0, k = -1; j < a->nc; j++) if (d[i][j] < 1e30f && (k < 0 || d[i][j] < d[i][k])) b->cam[i].from = k = j;
}
/* halfway between two cameras: by their places and directions */
static void halfway_camera(Mat d, const Mat a, const Mat b)
{
    Mat ia, ib, h;
    if (!aff_inv(ia, a) || !aff_inv(ib, b)) { memcpy(d, b, sizeof(Mat)); return; }
    halfway(h, ia, ib);
    if (!aff_inv(d, h)) memcpy(d, b, sizeof(Mat));
}

/* ---------------------------------------------------------------- particles */
static int mat_inv(Mat d, const Mat m)
{
    double a[4][8];
    int i, j, k;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) { a[i][j] = m[i][j]; a[i][j + 4] = i == j; }
    for (i = 0; i < 4; i++) {
        int p = i;
        double q;
        for (k = i + 1; k < 4; k++) if (fabs(a[k][i]) > fabs(a[p][i])) p = k;
        if (fabs(a[p][i]) < 1e-9) return 0;
        if (p != i) for (j = 0; j < 8; j++) { q = a[i][j]; a[i][j] = a[p][j]; a[p][j] = q; }
        q = 1.0 / a[i][i];
        for (j = 0; j < 8; j++) a[i][j] *= q;
        for (k = 0; k < 4; k++) if (k != i && a[k][i] != 0.0) { q = a[k][i]; for (j = 0; j < 8; j++) a[k][j] -= q * a[i][j]; }
    }
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) d[i][j] = (float)a[i][j + 4];
    return 1;
}
static void at(float d[4], const float p[3], const Mat m)
{
    int j;
    for (j = 0; j < 4; j++) d[j] = p[0] * m[0][j] + p[1] * m[1][j] + p[2] * m[2][j] + m[3][j];
}
/* where the frame's particles are in the world (or before its camera, if the modelview has the camera) */
static void place_rects(struct frame *f)
{
    Mat inv;
    int i, k, proj = -1, ok = 0;
    for (i = 0; i < f->nr; i++) {
        struct rect *r = &f->rect[i];
        const float c[3] = { r->x, r->y, r->z };
        float p[4];
        if (r->proj == -2) { r->dx = r->dy = 0.0f; continue; }
        if (r->proj != proj) { proj = r->proj; ok = mat_inv(inv, f->world[f->node[proj].m]); }
        r->dx = r->dy = 0.0f;
        if (!ok) { r->proj = proj = -1; continue; }
        at(p, c, inv);
        if (fabsf(p[3]) < 1e-9f) { r->proj = -1; proj = -1; continue; }
        for (k = 0; k < 3; k++) r->w[k] = p[k] / p[3];
    }
}
/* The game draws them in the order of its list, and new ones and gone ones leave the others' order as it is: each is paired
 * with the next one in the frame before that has its picture's kind of place, near enough. */
static void pair_rects(struct frame *a, struct frame *b, const Mat *move, const Mat *back)
{
    int i, j, from = 0, proj = -1, k;
    Mat h;
    for (i = 0; i < b->nr; i++) {
        struct rect *r = &b->rect[i];
        float p[4], best = hh_between_game.near * hh_between_game.near, bw[3];
        int at_ = -1;
        if (r->proj < 0) continue;
        for (j = from; j < a->nr && j < from + 24; j++) {
            const struct rect *q = &a->rect[j];
            float d = 0.0f, w[4];
            if (q->proj < 0) continue;
            if (move) at(w, q->w, *move); else memcpy(w, q->w, sizeof q->w);
            for (k = 0; k < 3; k++) d += (w[k] - r->w[k]) * (w[k] - r->w[k]);
            if (d < best) { best = d; at_ = j; memcpy(bw, w, sizeof bw); if (d < 4.0f) break; }
        }
        if (at_ >= 0) from = at_ + 1; else memcpy(bw, r->w, sizeof bw);
        for (k = 0; k < 3; k++) bw[k] = 0.5f * (bw[k] + r->w[k]);
        if (back) { at(p, bw, *back); memcpy(bw, p, sizeof bw); }
        if (r->proj != proj) { /* the projection and camera halfway */
            const struct node *n = &b->node[proj = r->proj];
            memcpy(h, n->act ? sOut[n->m] : b->mat[n->m], sizeof h);
            while (n->parent >= 0) { n = &b->node[n->parent]; mat_mul(h, h, n->act ? sOut[n->m] : b->mat[n->m]); }
        }
        at(p, bw, h);
        if (p[3] < 1e-3f) continue;
        r->dx = (p[0] / p[3] - r->x) * r->vs[0];
        r->dy = -(p[1] / p[3] - r->y) * r->vs[1];
        if (fabsf(r->dx) > 160.0f || fabsf(r->dy) > 160.0f) r->dx = r->dy = 0.0f; /* 40 pixels: not this one */
        sCount[7]++;
        if (sLog & 32) port_log_always("between: vi %u particle %d of %d at %.1f %.1f %.1f, %s, by %.1f %.1f\n", hh_vicount, i, b->nr, r->w[0], r->w[1], r->w[2], at_ >= 0 ? "went" : "new", r->dx / 4.0f, r->dy / 4.0f);
    }
}

/* (hh_between_game.label) the nth of its picture in this frame is the nth in the one before, if there are as many */
static void pair_labels(const struct frame *a, struct frame *b)
{
    int i, j, k, n, m;
    for (i = 0; i < b->nr; i++) {
        struct rect *r = &b->rect[i];
        const struct rect *q = NULL;
        if (r->proj != -2) continue;
        for (j = 0, k = 0, n = 0; j < b->nr; j++) if (b->rect[j].proj == -2 && b->rect[j].tex == r->tex) { n++; if (j < i) k++; }
        for (j = 0, m = 0; j < a->nr; j++) if (a->rect[j].proj == -2 && a->rect[j].tex == r->tex) { if (m == k) q = &a->rect[j]; m++; }
        if (q == NULL || m != n || r->x >= 3584.0f || q->x >= 3584.0f || r->y >= 3584.0f || q->y >= 3584.0f) continue; /* (left of the edge) */
        if (fabsf(q->x - r->x) > 160.0f || fabsf(q->y - r->y) > 160.0f) continue; /* 40 pixels */
        r->dx = 0.5f * (q->x - r->x); r->dy = 0.5f * (q->y - r->y);
        if (r->label == 1) { r->dx = 4.0f * floorf(r->dx / 4.0f + 0.5f); r->dy = 4.0f * floorf(r->dy / 4.0f + 0.5f); }
    }
}

/* (read_cover) Where they have to be for the picture halfway: on the screen as in the frame, and a little larger, for they are whole numbers */
static void cover(struct frame *f, struct node *y)
{
    const struct node *n;
    float c[4][3], mid[3] = { 0.0f, 0.0f, 0.0f };
    Mat w, h, inv;
    int i, k;
    if (y->last >= 0) {
        n = &f->node[y->last];
        memcpy(w, f->mat[n->m], sizeof w); memcpy(h, n->act ? sOut[n->m] : f->mat[n->m], sizeof h);
    } else {
        n = &f->node[y->parent];
        mat_mul(w, f->world[n->m], f->world[f->node[y->first].m]);
        memcpy(h, n->act ? sOut[n->m] : f->mat[n->m], sizeof h);
        while (n->parent >= 0) { n = &f->node[n->parent]; mat_mul(h, h, n->act ? sOut[n->m] : f->mat[n->m]); }
        for (n = &f->node[y->first]; ; n = &f->node[n->parent]) { mat_mul(h, h, n->act ? sOut[n->m] : f->mat[n->m]); if (n->parent < 0) break; }
    }
    for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) c[i][k] = f->vert[y->m + i][k];
    if (covers((const float (*)[4])h, (const float (*)[3])c, 1.0f)) return; /* it does so as it is */
    if (sLog & 1) port_log_always("between: vi %u a shade over the picture does not cover the one halfway, source %08X%s\n", hh_vicount, f->node[y->parent].src, y->load ? "" : ", a model's: left");
    if (!y->load || !mat_inv(inv, h)) return; /* (a model's own vertices: a side of the sky, which turns) */
    mat_mul(w, w, inv);
    for (i = 0; i < 4; i++) {
        float p[3], q[4];
        for (k = 0; k < 3; k++) p[k] = f->vert[y->m + i][k];
        at(q, p, w);
        if (fabsf(q[3]) < 1e-6f) return;
        for (k = 0; k < 3; k++) mid[k] += 0.25f * (c[i][k] = q[k] / q[3]);
    }
    for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) {
        const float v = mid[k] + 1.06f * (c[i][k] - mid[k]);
        if (fabsf(v) > 32000.0f) return;
        sVert[y->m + i][k] = (int16_t)lrintf(v);
    }
    y->act = 1;
}

static void cut(void) { sCount[3]++; hh_between_start(0); }
int hh_between_frame(const void *dl, int s2d)
{
    struct frame *a, *b;
    uintptr_t seg[16], *const s = gfx_between_segments();
    int i, k, in_proj = 0, mv_view = 0, moved = 0;
    Mat move, back;
    if (!sF[0]) {
        const char *e = getenv(HH_ENV("BETWEENLOG")); /* (tests) 1: matrices without a partner, 2: the camera, 4: how far things went */
        sLog = e ? atoi(e) : 0;
        sF[0] = malloc(sizeof *sF[0]); sF[1] = malloc(sizeof *sF[1]); sOut = malloc(sizeof(Mat) * MAX_MATS);
        if (!sF[0] || !sF[1] || !sOut) return 0;
    }
    b = sF[0]; sF[0] = sF[1]; sF[1] = b; a = sF[0];
    hh_between_list = dl;
    sLeapt[0] = sHave && a->ok ? sLeapt[1] : -1.0f; sLeapt[1] = 0.0f;
    b->n = b->nm = b->nr = b->nv = b->nc = b->ne = 0; b->head[0] = b->head[1] = b->tail[0] = b->tail[1] = -1; b->img = 0;
    b->scene = hh_between_game.scene ? hh_between_game.scene() : 0;
    memset(&R, 0, sizeof R);
    R.f = b; R.left = 60000; R.proj = -1; R.product = -1; R.depth = -1; R.prim = 0;
    for (i = 0; i < STACK; i++) R.top[i] = -1;
    memcpy(seg, s, sizeof seg); memset(s, 0, sizeof seg);
    read_list((const uint32_t *)dl, 0, s2d);
    memcpy(s, seg, sizeof seg);
    if (b->img) { /* one not drawn for 8 frames is no longer one (Mega Man's films have buffers where a town's textures lie later) */
        for (i = 0, k = 0; i < 4; i++) { if (++sImgAge[i] > 8) sImg[i] = 0; if (sImgAge[i] > sImgAge[k]) k = i; }
        for (i = 0; i < 4 && sImg[i] != b->img; i++) {}
        if (i == 4) { i = k; sImg[i] = b->img; }
        sImgAge[i] = 0;
    }
    if ((hh_between_game.aside || hh_between_game.after) && !b->img) R.bad = 3; /* nothing of it is seen */
    b->ok = !R.bad;
    if (b->ok) { place_rects(b); find_bodies(b); }
    if (b->ok && hh_between_game.forced && !find_eyes(b)) { b->ok = 0; R.bad = 4; }
    k = sHave && a->ok; sHave = 1;
    if (!b->ok) { sCount[4]++; if (sLog & 1) port_log_always("between: vi %u not drawn twice (%d)\n", hh_vicount, R.bad); return 0; }
    if (!k) return 0;
    if (a->scene != b->scene) { cut(); return 0; }
    for (i = 0; i < a->n; i++) a->node[i].used = 0;

    /* the projections, and the cameras among them */
    pair_list(a, a->head[1], b, b->head[1], NULL);
    for (i = 0; i < b->n; i++) if (b->node[i].kind == K_PROJ) {
        struct node *y = &b->node[i];
        const float (*m0)[4], (*m1)[4];
        if (y->pair >= 0 && y->first >= 0) pair_list(a, a->node[y->pair].first, b, y->first, NULL);
        if (!y->drawn || (!y->persp && !hh_between_game.flat)) continue;
        if (y->pair < 0) { /* the same camera once more in this frame */
            int j;
            for (j = 0; j < i; j++) {
                const struct node *z = &b->node[j];
                if (z->kind != K_PROJ || z->pair < 0 || z->load != y->load || memcmp(b->mat[z->m], b->mat[y->m], sizeof(Mat)) != 0) continue;
                y->pair = z->pair; y->act = z->act;
                memcpy(sOut[y->m], sOut[z->m], sizeof(Mat));
                break;
            }
            if (j < i) continue;
        }
        if (y->pair < 0) { if (y->persp) { cut(); if (sLog & 1) port_log_always("between: vi %u a new camera\n", hh_vicount); return 0; } continue; }
        m0 = a->mat[a->node[y->pair].m]; m1 = b->mat[y->m];
        if (hh_between_game.forced && y->persp) { /* the camera is in it, and where it stands was worked out */
            int p, q;
            for (p = a->ne - 1; p >= 0 && a->eye[p].proj != y->pair; p--) {}
            for (q = b->ne - 1; q >= 0 && b->eye[q].proj != i; q--) {}
            if (q < 0) continue;
            if (p < 0 || !halfway_eye(q, a, &a->eye[p], b, &b->eye[q])) { cut(); return 0; }
            memcpy(sOut[y->m], sEye[q].p, sizeof(Mat));
            y->act = 1; in_proj = 1;
            if (memcmp(m0, m1, sizeof(Mat)) != 0 || memcmp(a->eye[p].at, b->eye[q].at, sizeof a->eye[p].at) != 0) moved = 1;
            continue;
        }
        if (y->persp && is_affine(m0) != is_affine(m1)) { cut(); return 0; } /* (a shake of the picture that is one matrix more, as it begins and ends) */
        if (y->load || !is_affine(m0) || !is_affine(m1)) {
            for (k = 0; k < 16; k++) sOut[y->m][k / 4][k % 4] = 0.5f * (m0[k / 4][k % 4] + m1[k / 4][k % 4]);
        } else {
            if (y->persp && !(is_one(m0) && is_one(m1))) { in_proj = 1; if (is_cut(m0, m1)) { cut(); return 0; } }
            halfway_camera(sOut[y->m], m0, m1);
        }
        y->act = 1;
        if (memcmp(m0, m1, sizeof(Mat)) != 0) moved = 1;
    }

    /* the cameras the game named */
    if (hh_between_game.behind) pair_cameras(a, b);
    for (i = 0; i < b->nc; i++) {
        Mat h, ia;
        int nth = 0, j;
        for (j = 0; j < i; j++) nth += b->cam[j].key == b->cam[i].key;
        if (hh_between_game.behind) j = b->cam[i].from >= 0 ? b->cam[i].from : a->nc;
        else
        for (j = 0; j < a->nc && (a->cam[j].key != b->cam[i].key || nth-- > 0); j++) {}
        if (j == a->nc || is_cut(a->cam[j].m, b->cam[i].m) || !aff_inv(ia, a->cam[j].m)) { cut(); return 0; }
        b->cam[i].from = j;
        mat_mul(sCamMove[i], ia, b->cam[i].m);
        halfway_camera(h, a->cam[j].m, b->cam[i].m);
        aff_inv(ia, b->cam[i].m); mat_mul(sCamBack[i], ia, h);
        if (memcmp(a->cam[j].m, b->cam[i].m, sizeof(Mat)) != 0) moved = 1;
    }

    /* the things: those without a parent, then under each pair of parents */
    if (hh_between_game.trail && a->ne && b->ne) pair_trail(a, a->head[0], b, b->head[0]);
    pair_list(a, a->head[0], b, b->head[0], NULL);
    if (!in_proj && !b->nc && b->head[0] >= 0) { /* the camera is in them */
        Mat one, h;
        for (i = b->head[0], k = 0; i >= 0; i = b->node[i].next) k |= b->node[i].persp;
        if (k) {
            if (!view_move(a, b, move)) { cut(); return 0; }
            memset(one, 0, sizeof one); one[0][0] = one[1][1] = one[2][2] = one[3][3] = 1.0f;
            if (is_cut(one, move)) { cut(); return 0; }
            for (i = 0; i < a->n; i++) a->node[i].used = 0; /* again, with the camera's move known */
            for (i = b->head[0]; i >= 0; i = b->node[i].next) { b->node[i].pair = -1; b->node[i].used = 0; }
            pair_list(a, a->head[0], b, b->head[0], (const Mat *)&move);
            halfway_camera(h, one, move);
            aff_inv(back, move); mat_mul(back, back, h); /* from the newer camera to the one halfway */
            mv_view = 1;
        }
    }
    for (i = b->head[0]; i >= 0; i = b->node[i].next) if (b->node[i].body == i && b->node[i].drawn) figure_moved(b, i);
    for (i = 0; i < b->n; i++) if (b->node[i].kind == K_MODEL) {
        struct node *y = &b->node[i];
        const float (*m0)[4], (*m1)[4] = b->mat[y->m];
        const int root = y->parent < 0 && (y->cam >= 0 || mv_view);
        const Mat *mv = y->cam >= 0 ? (const Mat *)&sCamMove[y->cam] : (const Mat *)&move, *bk = y->cam >= 0 ? (const Mat *)&sCamBack[y->cam] : (const Mat *)&back;
        int went = 0;
        float rest[3];
        if (y->pair >= 0 && y->first >= 0) pair_list(a, a->node[y->pair].first, b, y->first, NULL);
        if (!y->drawn || (!y->persp && !hh_between_game.flat)) continue;
        if (y->pair < 0) {
            sCount[y->used == 2 ? 2 : 1]++;
            if (sLog & 1) {
                float d = 0.0f; /* from what was drawn with this matrix before */
                for (k = 0; k < a->n && y->place; k++) if (a->node[k].kind == K_MODEL && a->node[k].place == y->place) { d = sqrtf(apart(a, &a->node[k], b, y, NULL)); break; }
                if (b->ne) d = sqrtf((m1[3][0] - b->eye[0].at[0]) * (m1[3][0] - b->eye[0].at[0]) + (m1[3][1] - b->eye[0].at[1]) * (m1[3][1] - b->eye[0].at[1]) + (m1[3][2] - b->eye[0].at[2]) * (m1[3][2] - b->eye[0].at[2])); /* (from the camera) */
                port_log_always("between: vi %u matrix %08X (%s) source %08X under %d, %.0f away: %s\n", hh_vicount, y->place, y->load ? "load" : "mul", y->src, y->parent, d,
                                y->used == 2 ? "too far" : "new");
            }
            if (root && y->persp) { mat_mul(sOut[y->m], m1, *bk); y->act = 1; }
            continue;
        }
        m0 = a->mat[a->node[y->pair].m];
        if (y->vtx >= 0) {
            if (!halfway_vertices(a, &a->node[y->pair], b, y, &went, rest)) { /* other ones: it stays where the newer frame has it */
                if (root && y->persp) { mat_mul(sOut[y->m], m1, *bk); y->act = 1; }
                continue;
            }
            for (k = y->vtx; went && k >= 0; k = b->node[k].next) b->node[k].act = 1;
            moved |= went;
        }
        y->went = sqrtf(apart(a, &a->node[y->pair], b, y, mv_view ? (const Mat *)&move : NULL));
        if (sLog & 4) { const float d = y->went; if (d > (hh_between_game.near < 60.0f ? 0.1f : 1.0f)) port_log_always("between: vi %u matrix %08X source %08X went %.1f\n", hh_vicount, y->place, y->src, d); }
        if (!(root && y->persp)) {
            if (!went && memcmp(m0, m1, sizeof(Mat)) == 0) continue; /* stands still */
            if (!is_affine(m0) || !is_affine(m1)) continue;
            if (y->body >= 0) halfway_part(sOut[y->m], m0, m1, y); else halfway(sOut[y->m], m0, m1);
        } else {
            Mat t;
            if (!is_affine(m0) || !is_affine(m1)) continue;
            mat_mul(t, m0, *mv);
            if (y->body >= 0) halfway_part(sOut[y->m], t, m1, y); else halfway(sOut[y->m], t, m1);
            mat_mul(sOut[y->m], sOut[y->m], *bk);
        }
        if (went) for (k = 0; k < 3; k++) sOut[y->m][3][k] += rest[0] * sOut[y->m][0][k] + rest[1] * sOut[y->m][1][k] + rest[2] * sOut[y->m][2][k];
        y->act = 1; moved = 1;
        sCount[0]++;
    }
    { /* <GAME>_BETWEENSAME=1 (tests): the picture halfway shows the newer frame, by its own way: the frame's own picture must come out */
        if (sSame < 0) { const char *e = getenv(HH_ENV("BETWEENSAME")); sSame = e ? atoi(e) : 0; if (sSame == 1) sSame = 7; } /* (or only 1: the things, 2: the camera's turn, 4: its place) */
        if (sSame) {
            for (i = 0; i < b->n; i++) if ((b->node[i].kind == K_MODEL && (sSame & 1)) || (b->node[i].kind == K_PROJ && (sSame & 2))) memcpy(sOut[b->node[i].m], b->mat[b->node[i].m], sizeof(Mat));
            for (i = 0; i < b->ne; i++) { if (sSame & 4) memcpy(sEye[i].at, b->eye[i].at, sizeof sEye[i].at); if (sSame & 2) memcpy(sEye[i].p, b->mat[b->node[b->eye[i].proj].m], sizeof(Mat)); }
        }
    }
    if (hh_between_game.forced && moved) for (i = 0; i < b->n; i++) if (b->node[i].kind == K_FORCE && b->node[i].parent >= 0) {
        struct node *y = &b->node[i];
        const struct node *t = &b->node[y->parent];
        const struct eye *e = &b->eye[y->vtx];
        Mat m;
        if (!b->node[e->proj].act) continue;
        memcpy(m, t->act ? sOut[t->m] : b->mat[t->m], sizeof m);
        if (hh_between_game.spark && t->pair < 0 && hh_between_game.spark(t->src)) { memset(sOut[y->m], 0, sizeof(Mat)); sOut[y->m][3][3] = 1.0f; y->act = 1; continue; } /* (all of it one point: nothing) */
        {   /* Something near the eye that was not in the frame before, a pod that comes up from behind: it goes about as fast as the camera, and stays
             * where it is seen from it. Placed in the world it was half a step ahead, in the middle of the picture before it came in. (Not the scenery
             * itself, whose place is 0.) */
            const float *const at1 = e->at;
            float d = 0.0f;
            for (k = 0; k < 3; k++) d += (m[3][k] - at1[k]) * (m[3][k] - at1[k]);
            const int with = t->pair < 0 && !t->act && d < 2.25f * hh_between_game.near * hh_between_game.near && (m[3][0] != 0.0f || m[3][1] != 0.0f || m[3][2] != 0.0f);
            for (k = 0; k < 3; k++) m[3][k] -= with ? at1[k] : sEye[y->vtx].at[k];
        }
        mat_mul(sOut[y->m], m, sEye[y->vtx].p);
        y->act = 1;
    }
    if (hh_between_game.body > 0.0f) for (i = b->head[0]; i >= 0; i = b->node[i].next) {
        struct node *y = &b->node[i];
        if (y->pair < 0 && y->drawn && y->persp && y->body >= 0) halfway_new_part(b, y);
    }
    if (moved) for (i = 0; i < b->n; i++) if (b->node[i].kind == K_VTX && b->node[i].own) cover(b, &b->node[i]);
    if (moved && hh_between_game.label && !(sSame & 7)) pair_labels(a, b);
    if (moved) pair_rects(a, b, b->nc ? (const Mat *)&sCamMove[0] : mv_view ? (const Mat *)&move : NULL, b->nc ? (const Mat *)&sCamBack[0] : mv_view ? (const Mat *)&back : NULL);
    if (sLog & 16) { /* (tests) each model's place in the picture halfway lies halfway between the two frames', or it is said */
        static Mat w[MAX_MATS] SAVESTATE_EXCLUDE;
        for (i = 0; i < b->n; i++) if (b->node[i].kind == K_MODEL) {
            const struct node *y = &b->node[i];
            const float (*m)[4] = y->act ? sOut[y->m] : b->mat[y->m];
            float d = 0.0f, l = 0.0f, e = 0.0f;
            if (y->parent < 0) memcpy(w[y->m], m, sizeof(Mat)); else mat_mul(w[y->m], m, w[b->node[y->parent].m]);
            if (!y->own || !y->persp || mv_view || b->nc) continue;
            for (k = 0; k < 3; k++) {
                const float q = b->world[y->m][3][k], p = y->pair >= 0 ? a->world[a->node[y->pair].m][3][k] : q, h = w[y->m][3][k] - 0.5f * (p + q);
                d += h * h; l += (p - q) * (p - q); e += (w[y->m][3][k] - q) * (w[y->m][3][k] - q);
            }
            d = sqrtf(d); l = sqrtf(l); e = sqrtf(e);
            if (d > 2.0f + 0.3f * l && e > 2.0f + 0.7f * l && e > 0.7f * hh_between_game.near) port_log_always("between: vi %u matrix %08X source %08X is off by %.1f, moved %.1f%s\n", hh_vicount, y->place, y->src, d, l, y->pair < 0 ? " (new)" : "");
        }
    }
    if (sLog & 8) for (i = 0; i < b->n; i++) if (b->node[i].kind != K_CALL) { /* (tests) the whole of it */
        const struct node *y = &b->node[i];
        const float (*m)[4] = b->mat[y->m], *o = y->pair >= 0 ? a->mat[a->node[y->pair].m][3] : m[3];
        port_log_always("btw vi %u %d %s%s %08X src %08X%s up %d pair %d%s | %.2f %.2f %.2f, %.2f %.2f %.2f, %.2f %.2f %.2f | %.2f %.2f %.2f was %.2f %.2f %.2f\n", hh_vicount, i, y->kind == K_PROJ ? "P" : "M", y->load ? "load" : "", y->place, y->src, y->own ? "" : "-",
                        y->parent, y->pair, y->act ? " half" : "", m[0][0], m[0][1], m[0][2], m[1][0], m[1][1], m[1][2], m[2][0], m[2][1], m[2][2], m[3][0], m[3][1], m[3][2], o[0], o[1], o[2]);
    }
    if (!moved) sCount[6]++;
    return moved;
}

void hh_between_reset(void) { sHave = 0; }

/* ---------------------------------------------------------------- while it is drawn */
/* The commands that have a note only sometimes (vertices, rectangles), as bits by their address: most have none, and were looked for through
 * all the notes left */
static uint32_t sMaybe[32] SAVESTATE_EXCLUDE;
#define MAYBE(c) (((uint32_t)(uintptr_t)(c) >> 3) & 1023)
static int sHadHalf SAVESTATE_EXCLUDE; /* this frame had a picture halfway (hh_between_look) */
void hh_between_begin(void)
{
    const struct frame *f = sF[1];
    sHadHalf = 1;
    hh_between_drawing = 1; sCursor = 0;
    memset(sMaybe, 0, sizeof sMaybe);
    for (int i = 0; i < f->n; i++) if (f->node[i].kind == K_VTX || f->node[i].kind == K_RECT) sMaybe[MAYBE(f->node[i].cmd) >> 5] |= 1u << (MAYBE(f->node[i].cmd) & 31);
}
static inline int maybe(void) { return sMaybe[MAYBE(hh_between_at) >> 5] >> (MAYBE(hh_between_at) & 31) & 1; }
void hh_between_end(void) { hh_between_drawing = 0; }
/* the note of the command being run: at the cursor, or after what this picture left out */
static struct node *find(int sure)
{
    struct frame *f = sF[1];
    int i;
    for (i = sCursor; i < f->n; i++) if (f->node[i].cmd == hh_between_at) { sCursor = i + 1; return &f->node[i]; }
    sCount[5] += (unsigned)sure;
    return NULL;
}
void hh_between_matrix(Mat m)
{
    const struct node *n = find(1);
    if (n && n->act) memcpy(m, sOut[n->m], sizeof(Mat));
}
int hh_between_forced(Mat m)
{
    const struct node *n;
    if (!hh_between_game.forced) return 0;
    n = find(1);
    if (!n || !n->act) return 0;
    memcpy(m, sOut[n->m], sizeof(Mat));
    return 1;
}
const void *hh_between_vertices(const void *vertices, int n)
{
    static Vtx out[64] SAVESTATE_EXCLUDE;
    if (!maybe()) return vertices;
    const int c = sCursor;
    const struct node *y = find(0);
    int i;
    if (!y || y->kind != K_VTX) { sCursor = c; return vertices; }
    if (!y->act || n > 64 || n > y->end) return vertices;
    memcpy(out, vertices, (size_t)n * sizeof(Vtx));
    for (i = 0; i < n; i++) memcpy(out[i].v.ob, sVert[y->m + i], 6);
    return out;
}
void hh_between_rect(int32_t *ulx, int32_t *uly, int32_t *lrx, int32_t *lry)
{
    if (!maybe()) return;
    const int c = sCursor;
    const struct node *n = find(0);
    if (n && n->kind == K_RECT) {
        const struct rect *r = &sF[1]->rect[n->m];
        const int32_t dx = (int32_t)lrintf(r->dx), dy = (int32_t)lrintf(r->dy);
        *ulx += dx; *lrx += dx; *uly += dy; *lry += dy;
    } else sCursor = c;
}
int hh_between_call(const void *cmd)
{
    const struct node *n;
    hh_between_at = cmd;
    n = find(1);
    return n ? n->end : -1;
}
void hh_between_back(int call) { if (call >= 0) sCursor = call; }

/* ---------------------------------------------------------------- an effect that lasts one frame */
/* A flash, a darkening (the camera's shutter in Pokemon Snap) lasts one frame of the game, two refreshes on the N64. With two pictures
 * a frame both show it; but a frame that had no time for its picture halfway (or got it too late for its refresh) puts its own up for
 * a single refresh, for the next frame's picture halfway comes right after it: half the flash. The next frame has one picture too then.
 * Seen in the pictures themselves, 320 pixels of each: the whole picture or a quarter of it much brighter or darker than in the frame
 * before (in play that is one frame in a hundred or fewer). Not where a frame's own picture keeps both refreshes: hh_between_game.after.
 * <GAME>_FLASHHOLD=0: as before, 2: in the log. */
static int sFlash SAVESTATE_EXCLUDE;             /* the last frame was one, and had one picture */
static int sFlashOn SAVESTATE_EXCLUDE = -1;
static unsigned sFlashes SAVESTATE_EXCLUDE;      /* the log: frames given one picture for it */
void hh_between_look(const uint32_t *fb, int w, int h)
{
    static int was[4] SAVESTATE_EXCLUDE;
    int now[4] = { 0 }, x, y, k, all, before, part = 0, flash;
    if (hh_between_drawing || hh_between_game.after) return;
    if (sFlashOn < 0) { const char *e = getenv(HH_ENV("FLASHHOLD")); sFlashOn = e && e[0] ? e[0] - '0' : 1; }
    if (!sFlashOn || !hh_between_wanted() || fb == NULL || w < 40 || h < 32) { sFlash = 0; return; }
    for (y = 0; y < 16; y++) {
        const uint32_t *const row = fb + (size_t)((2 * y + 1) * h / 32) * w;
        for (x = 0; x < 20; x++) {
            const uint32_t p = row[(2 * x + 1) * w / 40];
            now[y / 8 * 2 + x / 10] += (int)((p & 255) + ((p >> 8) & 255) + ((p >> 16) & 255));
        }
    }
    all = now[0] + now[1] + now[2] + now[3]; before = was[0] + was[1] + was[2] + was[3];
    for (k = 0; k < 4; k++) { const int d = abs(now[k] - was[k]); if (d > part) part = d; was[k] = now[k]; }
    flash = abs(all - before) >= 12 * 960 || part >= 32 * 240 || (before - all >= 3 * 960 && all < before - before / 4); /* 960, 240: one of 255 */
    if (flash && sFlashOn == 2) port_log_always("flash: retrace %u: %d of 255 after %d, a quarter by %d, pictures %d\n", hh_vicount, all / 960, before / 960, part / 240, sHadHalf + 1);
    sFlash = flash && !sHadHalf;
    sHadHalf = 0;
}

/* ---------------------------------------------------------------- when */
#if !defined(HH_BETWEEN_FITS)
/* The rule is hh_two.h's: a frame that runs over only begins the next one late, so what counts is how late the frames get. One picture is left
 * out where two would end more than TWO_DEBT after the frame's time, and 30 it is only where that happens again and again.
 * Here the frame's time is a retrace of the game's clock, which waits for nothing: a frame late by five ms is followed by one that has five ms
 * less, and the frame's own picture, due at the retrace two on, still makes that refresh of the panel (its time falls in the middle between two).
 * The picture halfway has a refresh of its own, the one before: too late for that it would be left out after it was drawn, so
 * then it is not drawn. */
#include "hh_two.h"
#endif
#define SPARE_US 2200  /* what comes after the drawing: the sound, the game's other threads */
#define BLIT_US 4500   /* the picture halfway has to be on the panel's side before its refresh */
#define AFTER_US 3000  /* a picture halfway drawn last (hh_between_game.after): the frame may be this much less late, for it is the next to be shown */
static int sOn SAVESTATE_EXCLUDE = -1;
static unsigned sTwo[5] SAVESTATE_EXCLUDE; /* the log: frames with two pictures, with one: a cut or a start, no room, held at 30; pictures too late */
static uint32_t sWhy[3] SAVESTATE_EXCLUDE; /* the log: the frames that had no room: how many, begun so long after their time, a picture's time */
static uint32_t sSum[2] SAVESTATE_EXCLUDE, sRead[2] SAVESTATE_EXCLUDE;

#if defined(HH_BETWEEN_FITS) /* (Pokemon Snap's Makefile) a rule that lets no frame be late at all: the game waits for the picture before last, so a late one costs it a refresh */
/* Both pictures have to fit into the frame's two refreshes. One that would not is drawn once, for both; the third such frame
 * within a second, and all are drawn once until there has been room for a while: 20 frames (3 if there is much), and twice as long each time it
 * did not last 10 seconds, up to 80 (an even 30 looks better than one that jumps between the two).
 * A new scene or a camera cut starts afresh: its first pictures are slow (textures made for the first time) and say nothing
 * about the rest. For its first 2 seconds what a picture takes is learnt faster, and the way back is short once;
 * without that a level began at 30 for up to 5 seconds. */
#define FRESH 60       /* frames; and a new start counts only this long and half as long again after the last */
static int sTwoOn SAVESTATE_EXCLUDE = 1, sRoom SAVESTATE_EXCLUDE, sNeed SAVESTATE_EXCLUDE = 20, sLasted SAVESTATE_EXCLUDE = 1000;
static int sSince SAVESTATE_EXCLUDE = 1000; /* frames since the last start */
static int sSoon SAVESTATE_EXCLUDE, sWas SAVESTATE_EXCLUDE = 20; /* it may come back after 4 frames; what sNeed was before */
static int sNone SAVESTATE_EXCLUDE;            /* frames in a row the game wanted no picture between */
static float sMiss SAVESTATE_EXCLUDE;
static uint32_t sPeak SAVESTATE_EXCLUDE, sUsual SAVESTATE_EXCLUDE; /* a picture's time to draw: the most lately, and about */
static unsigned gTwoWhy[4] SAVESTATE_EXCLUDE; /* as hh_two.h's: [3] how often 30 was gone back to */
#endif

#ifndef HH_BETWEEN_FPS
#define HH_BETWEEN_FPS 60 /* without a line in debug.cfg (Pilotwings 64: 30, its Makefile) */
#endif
int hh_between_wanted(void)
{
    if (sOn < 0) {
        const char *e = getenv(HH_ENV("BETWEEN")), *f = getenv(HH_ENV("FPS")); /* fps=30 or fps=60 in debug.cfg */
        sOn = e && e[0] ? e[0] != '0' : (f && f[0] ? atoi(f) : HH_BETWEEN_FPS) != 30;
    }
    return sOn;
}
#if defined(HH_BETWEEN_FITS)
static int fits(long since, long period, uint32_t draw, long more)
{
    if (hh_between_game.after) return since + (long)draw + SPARE_US + more <= period;
    return since + 2 * (long)draw + SPARE_US + more <= period && since + (long)draw + BLIT_US + more <= period * 3 / 4;
}
void hh_between_start(int scene)
{
    if (scene && ++sNone < 5) return; /* (a frame without one now and then is no new scene) */
    if (sSince <= FRESH + FRESH / 2) { if (sSince < 2) sSince = 0; return; }
    sSince = 0;
    if (scene) { sWas = 20; if (sNeed > 20) sNeed = 20; } /* (a cut in the same scene: how that went so far still counts) */
    sSoon = 1;
    if (!sTwoOn && sNeed > 4) { sWas = sNeed; sNeed = 4; sSoon = 0; }
}
int hh_between_held(void) { return !sTwoOn && sRoom + 16 < sNeed; }
int hh_between_go(long since, long period)
{
    int two;
    if (sFlash) { sFlash = 0; sFlashes++; hh_between_none(); return 0; }
    { /* <GAME>_ALONE=<vi> (tests): no picture halfway in the two retraces from that one on */
        static long alone SAVESTATE_EXCLUDE = -1;
        if (alone < 0) { const char *e = getenv(HH_ENV("ALONE")); alone = e ? atol(e) : 0; }
        if (alone && (long)hh_vicount >= alone && (long)hh_vicount < alone + 2) { hh_between_none(); return 0; }
    }
    if (since < 0) { sTwo[0]++; return 1; } /* (tests) no clock */
    if (sSince < 1000) sSince++;
    sNone = 0;
    if (sPeak == 0) { sTwo[1]++; return 0; }
    sMiss *= 0.97f;
    if (sTwoOn) {
        two = fits(since, period, sPeak, 0);
        if (sLasted < 1000) sLasted++;
        if (!two) { sWhy[0]++; sWhy[1] += (uint32_t)since; sWhy[2] += sPeak; }
        if (!two && (sMiss += 1.0f) > 2.5f) {
            gTwoWhy[3]++;
            sTwoOn = 0; sRoom = 0;
            if (sNeed < 20) sNeed = sWas; /* (the quick way back didn't last: on from where it was) */
            sNeed = sLasted >= 300 ? 20 : sNeed < 80 ? sNeed * 2 : 80;
            if (sSoon && sSince < FRESH) { sWas = sLasted >= 300 ? 20 : sNeed / 2; sNeed = 4; }
            sSoon = 0;
        }
    } else {
        two = 0;
        /* a frame counts for more the more room it has: where it is clear, 60 is back at once; where it is close, not */
        sRoom += !(fits(since, period, sUsual, 1300) && fits(since, period, sPeak, 0)) ? (sRoom > 4 ? -4 : -sRoom)
               : fits(since, period, sPeak, 3000) ? 8 : fits(since, period, sPeak, 1500) ? 3 : 1;
        if (sRoom >= sNeed) { sTwoOn = 1; sMiss = 0.0f; sLasted = 0; }
    }
    sTwo[two ? 0 : sTwoOn ? 2 : 3]++;
    return two;
}
void hh_between_drawn(uint32_t us, int first)
{
    if (us >= 60000) return; /* (something was loaded) */
    sSum[0] += first ? us : 0; sSum[1] += first ? 1 : 0;
    /* one slow picture counts for a quarter of what it took more, a millisecond at most: the Mini's logs showed 60 lost for
     * seconds over three pictures of 13 ms among those of 10 */
    const int slow = sSince < FRESH ? 3 : 8;
    sPeak = us <= sPeak ? sPeak - (sPeak - us) / (uint32_t)slow : sPeak ? sPeak + ((us - sPeak) / 4 < 1000 ? (us - sPeak) / 4 : 1000) : us;
    sUsual = sUsual ? (uint32_t)((int32_t)sUsual + ((int32_t)us - (int32_t)sUsual) / slow) : us;
}
#else
void hh_between_start(int scene) { (void)scene; two_none(1); } /* (five of them in a row: a new scene) */
int hh_between_held(void) { return !sTwoOn && sTwoRoom + 2 < sTwoNeed; }
int hh_between_go(long since, long period)
{
    const long draw = (long)sDrawUs;
    const int on = sTwoOn;
    const long spare = hh_between_game.spare > SPARE_US ? hh_between_game.spare : SPARE_US;
    long late = since;
    int two;
    if (sFlash) { sFlash = 0; sFlashes++; hh_between_none(); return 0; }
    { /* <GAME>_ALONE=<vi> (tests): no picture halfway in the two retraces from that one on */
        static long alone SAVESTATE_EXCLUDE = -1;
        if (alone < 0) { const char *e = getenv(HH_ENV("ALONE")); alone = e ? atol(e) : 0; }
        if (alone && (long)hh_vicount >= alone && (long)hh_vicount < alone + 2) { hh_between_none(); return 0; }
    }
    if (since < 0) { sTwo[0]++; return 1; } /* (tests) no clock */
    if (!sDrawUs) { sTwo[1]++; return 0; }
    if (hh_between_game.after) late = since - draw + AFTER_US; /* (its own picture is drawn and in "since") */
    else if (on) { /* what the picture halfway is too late for its refresh counts as if the frame were too late by as much */
        const long over = since + draw + BLIT_US - period * 3 / 4, as = over + period + TWO_DEBT - spare - 2 * draw;
        if (as > late) late = as;
    }
    two = two_rule(late > 0 ? (u32)late : 0u, (u32)spare, (u32)period);
    if (on && !two) { sWhy[0]++; sWhy[1] += (uint32_t)since; sWhy[2] += (uint32_t)draw; }
    sTwo[two ? 0 : sTwoOn ? 2 : 3]++;
    return two;
}
void hh_between_drawn(uint32_t us, int first)
{
    if (us >= 60000) return; /* (something was loaded) */
    sSum[0] += first ? us : 0; sSum[1] += first ? 1 : 0;
    two_drawn(us);
}
#endif
void hh_between_read(uint32_t us) { sRead[0] += us; sRead[1]++; }
void hh_between_late(void) { sTwo[4]++; sHadHalf = 0; }
#if defined(HH_BETWEEN_FITS)
void hh_between_none(void) { sTwo[1]++; }
#else
void hh_between_none(void) { sTwo[1]++; sTwoAt = port_time_us(); }
#endif
void hh_between_perf(void)
{
    if (sTwo[0] | sTwo[1] | sTwo[2] | sTwo[3])
        port_log_always("TWO pictures: %u frames, one: %u (cut or start) %u (nothing moves) %u (no room) %u (held at 30), %u too late | %.1f ms each, %.2f ms to pair | matrices halfway %u, new %u, too far %u, cuts %u, unsuited %u, lost %u, particles %u\n",
                        sTwo[0], sTwo[1] - sCount[6], sCount[6], sTwo[2], sTwo[3], sTwo[4], sSum[1] ? sSum[0] / sSum[1] / 1000.0f : 0.0f, sRead[1] ? sRead[0] / sRead[1] / 1000.0f : 0.0f, sCount[0], sCount[1], sCount[2], sCount[3], sCount[4], sCount[5], sCount[7]);
    if (sWhy[0]) port_log_always("TWO no room: %u frames, begun %.1f ms after their time, %.1f ms a picture; back to 30 %u times\n", sWhy[0], sWhy[1] / sWhy[0] / 1000.0f, sWhy[2] / sWhy[0] / 1000.0f, gTwoWhy[3]);
    if (sFlashes) port_log_always("TWO flash: %u frames had one picture after a flash that had one\n", sFlashes);
    sFlashes = 0;
    memset(sWhy, 0, sizeof sWhy); memset(gTwoWhy, 0, sizeof gTwoWhy);
    memset(sTwo, 0, sizeof sTwo); memset(sSum, 0, sizeof sSum); memset(sRead, 0, sizeof sRead); memset(sCount, 0, sizeof sCount);
}
