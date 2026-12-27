/* between.h: the picture halfway between two frames. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sm64.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/object_list_processor.h"
#include "game/rendering_graph_node.h"
#include "between.h"
#include "port.h"
#include "savestate.h"

extern int gfx_ui_active; /* gfx_pc.c: a menu screen */

#define RECS 1024          /* a frame has 200 to 500 */
#define POOL (sizeof(((struct GfxPool *) 0)->buffer) / 8)
#define TABLE 2048
#define MESHES 256
#define ALTS 2400
#define FLAKES 200
#define NOBODY 0xFFFF
#define DEPTH 32

enum { LOCAL, BILLBOARD, HELD, SHADOW, CAMERA, PLAIN, COPY };

typedef struct {
    u32 key;               /* whose, and which of its parts */
    s16 parent;            /* the matrix it stands on, or -1: none */
    s16 thing;             /* HELD: the one that holds it */
    s16 mesh;              /* SHADOW: its vertices */
    u8 kind;
    float roll;
    Vec3f scale;           /* (BILLBOARD, HELD) */
    Mat4 local;            /* before what it stands on; CAMERA: the view */
} Rec;
typedef struct {
    const Vtx *v;
    u32 key;
    int n, what;
    float pos[3];
} Mesh;
typedef struct {
    u32 frame;             /* sFrame when it was filled */
    const u8 *pool;
    int n, meshes, logo, head, camera;
    u16 of[POOL];          /* matrix, by its place in the pool -> rec + 1 */
    Rec r[RECS];
    Mesh m[MESHES];
    Vec3f eye;
    const void *area;
    int level, tick;
    const Vtx *flake[FLAKES / 5];
    int flakes;
    u8 fresh[FLAKES];
    struct { const Gfx *list; float x, y; int player, background, color; } sky;
} Frame;

static Frame *sF SAVESTATE_EXCLUDE;        /* two, taking turns */
static Frame *sB SAVESTATE_EXCLUDE;        /* the one that is being filled */
static u32 sFrame SAVESTATE_EXCLUDE = 1;
static s16 sStack[DEPTH] SAVESTATE_EXCLUDE;
static s16 sThing SAVESTATE_EXCLUDE;       /* the object that is being drawn */
static u8 sLife[OBJECT_POOL_CAPACITY] SAVESTATE_EXCLUDE;
unsigned gBetweenCount[4] SAVESTATE_EXCLUDE; /* the log: matrices halfway, new ones, too far apart; cuts */
int gBetweenOn SAVESTATE_EXCLUDE;

static inline u32 mix(u32 h, u32 x) { h = (h ^ x) * 2654435761u; return h ^ (h >> 15); }
static u32 life(const void *obj) {
    const struct Object *o = (const struct Object *) obj;
    return o >= gObjectPool && o < gObjectPool + OBJECT_POOL_CAPACITY ? sLife[o - gObjectPool] : 0;
}
static u32 name(const void *node, u32 kind) {
    u32 h = mix(mix(0x9E3779B9u, (u32) (uintptr_t) node + kind), life(node));
    if (gCurGraphNodeObject != NULL) h = mix(mix(h, (u32) (uintptr_t) gCurGraphNodeObject), life(gCurGraphNodeObject));
    if (gCurGraphNodeHeldObject != NULL) {
        const void *held = gCurGraphNodeHeldObject->objNode;
        h = mix(mix(h, (u32) (uintptr_t) held + 1), life(held));
    }
    return h ? h : 1;
}

/* The game has one buffer for its lists and vertices (GFX_NUM_POOLS): the last frame's vertices are kept before this one's
 * are written over them */
static Vtx *sKept SAVESTATE_EXCLUDE;
static void keep(Frame *f) {
    int i, used = 0;
    for (i = 0; i < f->meshes; i++) {
        Mesh *m = &f->m[i];
        if (used + m->n > ALTS) { m->n = 0; continue; } /* (no room: no partner for the next frame's) */
        memcpy(&sKept[used], m->v, (size_t) m->n * sizeof(Vtx));
        m->v = &sKept[used]; used += m->n;
    }
    for (i = 0; i < f->flakes; i += 5) {
        if (used + 15 > ALTS) { f->flakes = i; break; }
        memcpy(&sKept[used], f->flake[i / 5], 15 * sizeof(Vtx));
        f->flake[i / 5] = &sKept[used]; used += 15;
    }
}

static int room(void);
void between_frame(void) {
    Frame *f = sB;
    if (sF == NULL && !room()) return;
    if (f != NULL && f->frame == sFrame) keep(f);
    f = sB = &sF[++sFrame & 1];
    f->frame = sFrame;
    f->pool = (const u8 *) gGfxPool->buffer;
    f->n = f->meshes = f->logo = f->head = f->flakes = 0;
    f->camera = -1;
    f->sky.list = NULL;
    memset(f->of, 0, sizeof(f->of));
    memset(f->fresh, 0, sizeof(f->fresh));
    memset(sStack, 0xFF, sizeof(sStack));
    sThing = -1;
}
void between_reset(void) {
    if (sF != NULL) sF[0].frame = sF[1].frame = 0;
    sFrame += 2;
    sB = NULL;
}
void between_born(const void *obj) {
    const struct Object *o = (const struct Object *) obj;
    if (o >= gObjectPool && o < gObjectPool + OBJECT_POOL_CAPACITY) sLife[o - gObjectPool]++;
}

static Rec *note(int kind, const Mtx *mtx, int depth, u32 key) {
    Rec *r;
    if (depth >= 0 && depth < DEPTH) sStack[depth] = -1;
    if (sB == NULL || sB->n >= RECS) return NULL;
    r = &sB->r[sB->n];
    r->kind = (u8) kind;
    r->key = key;
    r->parent = depth > 0 && depth <= DEPTH ? sStack[depth - 1] : -1;
    r->thing = r->mesh = -1;
    if (mtx != NULL) {
        const u32 at = (u32) ((const u8 *) mtx - sB->pool) / 8;
        if (at < POOL) sB->of[at] = (u16) (sB->n + 1);
    }
    if (depth >= 0 && depth < DEPTH) sStack[depth] = (s16) sB->n;
    sB->n++;
    return r;
}
void between_camera(const Mtx *mtx, int depth, const void *node, Mat4 view, const Vec3f eye) {
    Rec *r = note(CAMERA, mtx, depth, name(node, CAMERA));
    if (r == NULL) return;
    r->parent = -1;
    memcpy(r->local, view, sizeof(Mat4));
    sB->camera = (int) (r - sB->r);
    memcpy(sB->eye, eye, sizeof(Vec3f));
    sB->area = gCurrentArea; sB->level = gCurrLevelNum; sB->tick = gAreaUpdateCounter;
}
void between_same(const Mtx *mtx, int depth) {
    Rec *r;
    if (depth < 0 || depth >= DEPTH - 1) return;
    r = note(COPY, mtx, depth + 1, 0);
    if (r == NULL) return;
    if (r->parent < 0) r->kind = CAMERA; /* (never: as it is) */
}
static void scaled(Mat4 d, Mat4 local, const Vec3f scale) {
    int i, j;
    memcpy(d, local, sizeof(Mat4));
    for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) d[i][j] *= scale[i]; d[i][3] = 0.0f; }
    d[3][3] = 1.0f;
}
static const Vec3f sOne = { 1.0f, 1.0f, 1.0f };
void between_local(const Mtx *mtx, int depth, const void *node, Mat4 local, const Vec3f scale) {
    Rec *r = note(LOCAL, mtx, depth, name(node, LOCAL));
    if (r == NULL) return;
    scaled(r->local, local, scale != NULL ? scale : sOne);
    if (scale != NULL) sThing = (s16) (r - sB->r); /* (the game scales an object's own matrix only) */
}
void between_scale(const Mtx *mtx, int depth, const void *node, float scale) {
    static const Mat4 one = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
    const Vec3f s = { scale, scale, scale };
    Rec *r = note(LOCAL, mtx, depth, name(node, LOCAL));
    if (r != NULL) scaled(r->local, (float (*)[4]) one, s);
}
void between_billboard(const Mtx *mtx, int depth, const void *node, const Vec3f pos, s16 roll, const Vec3f scale) {
    Rec *r = note(BILLBOARD, mtx, depth, name(node, BILLBOARD));
    if (r == NULL) return;
    memcpy(r->local[3], pos, sizeof(Vec3f));
    r->roll = roll;
    memcpy(r->scale, scale != NULL ? scale : sOne, sizeof(Vec3f));
    if (gCurGraphNodeObject == NULL) sThing = (s16) (r - sB->r);
}
void between_held(const Mtx *mtx, int depth, const void *node, const Vec3f pos, const Vec3f scale) {
    Rec *r = note(HELD, mtx, depth, name(node, HELD));
    if (r == NULL) return;
    r->thing = sThing;
    memcpy(r->local[3], pos, sizeof(Vec3f));
    memcpy(r->scale, scale, sizeof(Vec3f));
}
static Mesh *mesh(const Vtx *v, int n, u32 key, int what) {
    Mesh *m;
    if (sB == NULL || v == NULL || n <= 0 || sB->meshes >= MESHES) return NULL;
    m = &sB->m[sB->meshes++];
    m->v = v; m->n = n; m->key = key; m->what = what;
    return m;
}
void between_shadow(const Mtx *mtx, int depth, const void *node, const Vec3f pos, const Gfx *list) {
    Rec *r;
    Mesh *m;
    if (sB == NULL || depth <= 0 || depth >= DEPTH || (r = note(SHADOW, mtx, depth, name(node, SHADOW))) == NULL) return;
    r->parent = (s16) sB->camera;
    memset(r->local, 0, sizeof(Mat4));
    r->local[0][0] = r->local[1][1] = r->local[2][2] = r->local[3][3] = 1.0f;
    memcpy(r->local[3], pos, sizeof(Vec3f));
    /* the list: its shape's, then its 9 or 4 vertices (shadow.c add_shadow_to_display_list) */
    if ((list[1].words.w0 >> 24) != (u8) G_VTX) return;
    m = mesh((const Vtx *) (uintptr_t) list[1].words.w1, ((list[1].words.w0 >> 20) & 15) + 1, r->key, 0);
    if (m == NULL) return;
    memcpy(m->pos, pos, sizeof(m->pos));
    m->key ^= (u32) list[0].words.w1; /* (a square doesn't turn round) */
    if (m->n == 4 || m->n == 9) r->mesh = (s16) (m - sB->m); else sB->meshes--;
}
static void decode(Mat4 d, const Mtx *mtx) {
    const s32 *a = (const s32 *) mtx;
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j += 2) {
        const u32 w = (u32) a[i * 2 + j / 2], f = (u32) a[8 + i * 2 + j / 2];
        d[i][j] = (s32) ((w & 0xffff0000) | (f >> 16)) / 65536.0f;
        d[i][j + 1] = (s32) ((w << 16) | (f & 0xffff)) / 65536.0f;
    }
}
void between_plain(const Mtx *mtx, const void *key) {
    Rec *r = mtx != NULL ? note(PLAIN, mtx, -1, name(key, PLAIN)) : NULL;
    if (r != NULL) decode(r->local, mtx);
}
void between_head(void) { if (sB != NULL) sB->head = 1; }
void between_logo(const Mtx *mtx, const void *key) {
    between_plain(mtx, key);
    if (sB != NULL) sB->logo = 1;
}
void between_mesh(const Vtx *v, int n, const void *key, int what) { mesh(v, n, name(key, 0x80), what); }
void between_flakes(const Vtx *v, int first) {
    if (sB == NULL || v == NULL || first < 0 || first % 5 != 0 || first + 5 > FLAKES) return;
    sB->flake[first / 5] = v;
    if (first == sB->flakes) sB->flakes = first + 5;
}
void between_flake_new(int i) { if (sB != NULL && i >= 0 && i < FLAKES) sB->fresh[i] = 1; }
void between_sky(const Gfx *list, float x, float y, int player, int background, int color) {
    if (sB == NULL) return;
    sB->sky.list = list; sB->sky.x = x; sB->sky.y = y;
    sB->sky.player = player; sB->sky.background = background; sB->sky.color = color;
}

/* ---------------------------------------------------------------- the title screen's head */
/* It is drawn by a library with display lists, matrices and joints of its own (src/goddard), the same ones in the same order
 * in every frame but for the sparkles, which are paired by their own names. So here the drawing itself is noted: every
 * matrix and every vertex load of a frame's own picture; in the next frame's picture between, the first of each is averaged
 * with the first, and so on. A frame with a matrix or a load more or less (the hand comes or goes) has one picture. */
#define HEAD_MATS 256
#define HEAD_LOADS 1200
#define HEAD_VTX 6000
typedef struct {
    u32 frame;
    int mats, loads, vtx;
    Mat4 m[HEAD_MATS];
    struct { u16 at, n; } l[HEAD_LOADS];
    Vtx v[HEAD_VTX];
    struct { const void *who; float at[3]; } p[HEAD_MATS];
    int ps;
} Head;
#define OWNERS 4096
static struct { const Mtx *mtx; const void *who; } *sOwner SAVESTATE_EXCLUDE; /* the sparkles' matrices, by address */
void between_particle(const Mtx *mtx, const void *particle) {
    const u32 h = (u32) ((uintptr_t) mtx / sizeof(Mtx)) & (OWNERS - 1);
    if (sF == NULL || (particle == NULL && sOwner[h].mtx != mtx)) return;
    sOwner[h].mtx = mtx; sOwner[h].who = particle;
}
static Head *sHeadP SAVESTATE_EXCLUDE;     /* the last frame's */
#define sHead (*sHeadP)
static int sHeadSkip SAVESTATE_EXCLUDE;    /* a sparkle's matrix came last: its vertices aren't counted */
static int sHeadM SAVESTATE_EXCLUDE, sHeadL SAVESTATE_EXCLUDE; /* how far the picture between is */

static int affine(Mat4 m) { return m[0][3] == 0.0f && m[1][3] == 0.0f && m[2][3] == 0.0f && m[3][3] == 1.0f; }

/* ---------------------------------------------------------------- the picture */
enum { OFF, BETWEEN, BETWEEN_HEAD, NOTE_HEAD }; /* gBetweenOn */
static Frame *sC SAVESTATE_EXCLUDE, *sO SAVESTATE_EXCLUDE; /* the newer frame and the older */
enum { NOT_YET, HALF, SAME, NEWER };       /* SAME: it and all it stands on are where they were. NEWER: as the newer frame has it */
static u8 sDone[RECS] SAVESTATE_EXCLUDE;
static Mat4 *sHalf SAVESTATE_EXCLUDE;
static u16 sT[TABLE] SAVESTATE_EXCLUDE;    /* names -> the older frame's matrices */
static Vtx *sAlt SAVESTATE_EXCLUDE;
static struct { const Vtx *v, *alt; int n; } sR[MESHES + FLAKES / 5] SAVESTATE_EXCLUDE;
static int sRs SAVESTATE_EXCLUDE;
static Gfx *sSkyList SAVESTATE_EXCLUDE;

/* half a megabyte, not in the program's file and not in a save state */
static int room(void) {
    static int tried SAVESTATE_EXCLUDE;
    if (tried++) return 0;
    sKept = calloc(ALTS, sizeof(*sKept)); sOwner = calloc(OWNERS, sizeof(*sOwner)); sHeadP = calloc(1, sizeof(*sHeadP));
    sHalf = calloc(RECS, sizeof(*sHalf)); sAlt = calloc(ALTS, sizeof(*sAlt));
    if (sKept != NULL && sOwner != NULL && sHeadP != NULL && sHalf != NULL && sAlt != NULL) sF = calloc(2, sizeof(*sF));
    return sF != NULL;
}

static void mul(Mat4 d, Mat4 a, Mat4 b) { /* (as mtxf_mul) */
    Mat4 t;
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (i == 3 ? b[3][j] : 0.0f);
    t[0][3] = t[1][3] = t[2][3] = 0.0f; t[3][3] = 1.0f;
    memcpy(d, t, sizeof(Mat4));
}

/* Three axes halfway: each averaged, at the length between the two. A turn of more than 60 degrees, or a size more than twice
 * the other: the newer's. */
static void turn(Mat4 d, Mat4 a, Mat4 b) {
    float la[3], lb[3];
    int i, j, whole = 0;
    for (i = 0; i < 3; i++) {
        const float dot = a[i][0] * b[i][0] + a[i][1] * b[i][1] + a[i][2] * b[i][2];
        la[i] = sqrtf(a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2]);
        lb[i] = sqrtf(b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2]);
        if (dot < 0.5f * la[i] * lb[i] || la[i] > 2.0f * lb[i] || lb[i] > 2.0f * la[i]) whole = 1;
    }
    for (i = 0; i < 3; i++) {
        d[i][3] = 0.0f;
        if (whole) {
            for (j = 0; j < 3; j++) d[i][j] = b[i][j];
        } else {
            float l, k;
            for (j = 0; j < 3; j++) d[i][j] = 0.5f * (a[i][j] + b[i][j]);
            l = sqrtf(d[i][0] * d[i][0] + d[i][1] * d[i][1] + d[i][2] * d[i][2]);
            k = l > 1e-6f ? 0.5f * (la[i] + lb[i]) / l : 1.0f;
            for (j = 0; j < 3; j++) d[i][j] *= k;
        }
    }
    d[3][3] = 1.0f;
}

static int head_matrix(const void *addr, float out[4][4]) {
    Mat4 m;
    const u32 h = (u32) ((uintptr_t) addr / sizeof(Mtx)) & (OWNERS - 1);
    const void *who = sOwner[h].mtx == (const Mtx *) addr ? sOwner[h].who : NULL;
    int i, k;
    decode(m, (const Mtx *) addr);
    sHeadSkip = who != NULL;
    if (who != NULL) {
        if (gBetweenOn == NOTE_HEAD) {
            if (sHead.ps < HEAD_MATS) { sHead.p[sHead.ps].who = who; memcpy(sHead.p[sHead.ps++].at, m[3], sizeof(float) * 3); }
            return 0;
        }
        for (i = 0; i < sHead.ps && sHead.p[i].who != who; i++) { }
        if (i == sHead.ps || fabsf(sHead.p[i].at[0] - m[3][0]) + fabsf(sHead.p[i].at[1] - m[3][1]) + fabsf(sHead.p[i].at[2] - m[3][2]) > 100.0f) return 0;
        memcpy(out, m, sizeof(Mat4));
        for (k = 0; k < 3; k++) out[3][k] = 0.5f * (m[3][k] + sHead.p[i].at[k]);
        return 1;
    }
    i = sHeadM++;
    if (gBetweenOn == NOTE_HEAD) {
        if (i < HEAD_MATS) { memcpy(sHead.m[i], m, sizeof(Mat4)); sHead.mats = i + 1; }
        return 0;
    }
    if (i >= sHead.mats || !affine(m) || !affine(sHead.m[i]) || memcmp(m, sHead.m[i], sizeof(Mat4)) == 0) return 0;
    turn(out, sHead.m[i], m);
    out[3][0] = 0.5f * (m[3][0] + sHead.m[i][3][0]); out[3][1] = 0.5f * (m[3][1] + sHead.m[i][3][1]); out[3][2] = 0.5f * (m[3][2] + sHead.m[i][3][2]);
    out[3][3] = 1.0f;
    return 1;
}
static const Vtx *head_vertices(const Vtx *src, int n) {
    int i, j, k;
    if (sHeadSkip) return src;
    i = sHeadL++;
    if (gBetweenOn == NOTE_HEAD) {
        if (i >= HEAD_LOADS || i != sHead.loads || sHead.vtx + n > HEAD_VTX) return src;
        sHead.l[i].at = (u16) sHead.vtx; sHead.l[i].n = (u16) n;
        memcpy(&sHead.v[sHead.vtx], src, (size_t) n * sizeof(Vtx));
        sHead.vtx += n; sHead.loads++;
        return src;
    }
    if (i >= sHead.loads || sHead.l[i].n != n || memcmp(&sHead.v[sHead.l[i].at], src, (size_t) n * sizeof(Vtx)) == 0 || n > 64) return src;
    {
        const Vtx *a = &sHead.v[sHead.l[i].at];
        Vtx *d = sAlt; /* (loaded at once) */
        for (j = 0; j < n; j++) {
            for (k = 0; k < 2; k++) if (a[j].v.tc[k] != src[j].v.tc[k]) return src; /* another part */
            for (k = 0; k < 3; k++) if (abs(a[j].v.ob[k] - src[j].v.ob[k]) > 2000) return src;
            d[j] = src[j];
            for (k = 0; k < 3; k++) {
                d[j].v.ob[k] = (s16) ((a[j].v.ob[k] + src[j].v.ob[k]) >> 1);
                d[j].n.n[k] = (s8) ((a[j].n.n[k] + src[j].n.n[k]) >> 1);
            }
        }
        return d;
    }
}

#define CUT_TURN 25.0f    /* a camera that turned by more degrees than this in a frame, and by half more than in the frame before, was cut */
#define CUT_WHOLE 55.0f   /* ... and by more than this in any case */
#define CUT_JUMP 150.0f   /* ... or that moved further than this, and by more than it had in the frame before by half */

/* how many matrices and vertex loads the frame's list has, the sparkles' aside */
static void head_count(const Gfx *c, int depth, int count[3]) {
    int left = 20000;
    for (; left > 0; left--, c++) {
        const u32 op = c->words.w0 >> 24;
        if (op == ((u32) G_ENDDL & 0xFF)) return;
        if (op == ((u32) G_DL & 0xFF)) {
            const Gfx *l = (const Gfx *) port_seg_to_ptr(c->words.w1);
            if ((c->words.w0 >> 16) & 1) c = l - 1; /* a branch */
            else if (depth < 12) head_count(l, depth + 1, count);
        } else if (op == ((u32) G_MTX & 0xFF)) {
            const Mtx *m = (const Mtx *) port_seg_to_ptr(c->words.w1);
            const u32 h = (u32) ((uintptr_t) m / sizeof(Mtx)) & (OWNERS - 1);
            count[2] = sOwner[h].mtx == m && sOwner[h].who != NULL;
            if (!count[2]) count[0]++;
        } else if (op == ((u32) G_VTX & 0xFF) && !count[2]) count[1]++;
    }
}

int between_ready(const Gfx *list) {
    static float sMoved SAVESTATE_EXCLUDE, sTurned SAVESTATE_EXCLUDE;
    static u32 sMovedAt SAVESTATE_EXCLUDE;
    const Rec *a, *b;
    float d = 0.0f, by, dot, was, turned;
    int i, cut;
    if (sB == NULL) return 0;
    sC = sB; sO = &sF[(sFrame & 1) ^ 1];
    if (sC->head) {
        int count[3] = { 0, 0, 0 };
        if (!sO->head || sO->frame != sFrame - 1 || sHead.frame != sFrame - 1) return 0;
        head_count(list, 0, count);
        return count[0] == sHead.mats && count[1] == sHead.loads; /* the hand comes or goes: one picture */
    }
    if (sO->frame != sFrame - 1 || sO->camera < 0 || sC->camera < 0) return 0;
    if (gfx_ui_active && !(sC->logo && sO->logo)) return 0; /* a menu: labels of their own on its buttons */
    if (sO->area != sC->area || sO->level != sC->level) return 0;
    if (sO->tick == sC->tick && !sC->logo) return 0; /* the game is paused */
    a = &sO->r[sO->camera]; b = &sC->r[sC->camera];
    if (a->key != b->key) return 0;
    for (i = 0; i < 3; i++) d += (sC->eye[i] - sO->eye[i]) * (sC->eye[i] - sO->eye[i]);
    d = sqrtf(d);
    dot = a->local[0][2] * b->local[0][2] + a->local[1][2] * b->local[1][2] + a->local[2][2] * b->local[2][2]; /* (the way it looks) */
    by = dot >= 1.0f ? 0.0f : dot <= 0.0f ? 90.0f : acosf(dot) * 57.29578f;
    was = sMovedAt == sFrame - 1 ? sMoved : 0.0f;
    turned = sMovedAt == sFrame - 1 ? sTurned : 0.0f;
    cut = !(d < 1e6f) || by > CUT_WHOLE || (by > CUT_TURN && by > 1.5f * turned + 5.0f) || (d > CUT_JUMP && d > 1.5f * was + CUT_JUMP);
    sMoved = cut && d > 600.0f ? 0.0f : d; sTurned = cut ? 0.0f : by; sMovedAt = sFrame;
    if (cut) { gBetweenCount[3]++; return 0; }
    return 1;
}

static const Rec *before(const Rec *r) { /* the same matrix of the older frame, or NULL */
    u32 h = r->key & (TABLE - 1);
    for (; sT[h] != NOBODY; h = (h + 1) & (TABLE - 1)) if (sO->r[sT[h]].key == r->key) return &sO->r[sT[h]];
    return NULL;
}

#define FAR 300.0f     /* a thing that moved further than this in a frame was put somewhere else */
#define NEARBY 60.0f   /* in front of the camera: a flat picture halfway to behind it would fill the screen */

static float ahead(Mat4 view, const float p[3]) { return -(p[0] * view[0][2] + p[1] * view[1][2] + p[2] * view[2][2] + view[3][2]); }

static int half(int i) {
    const Rec *r = &sC->r[i], *o;
    const int p = r->parent;
    int at = SAME, j;
    if (sDone[i] != NOT_YET) return sDone[i];
    sDone[i] = NEWER;
    if (r->kind == CAMERA) {
        const Rec *q = &sO->r[sO->camera];
        Mat4 ta, tb, th;
        Vec3f eye;
        if (i != sC->camera) return NEWER;
        if (memcmp(q->local, r->local, sizeof(Mat4)) == 0) { memcpy(sHalf[i], r->local, sizeof(Mat4)); return sDone[i] = SAME; }
        for (j = 0; j < 9; j++) { ta[j / 3][j % 3] = q->local[j % 3][j / 3]; tb[j / 3][j % 3] = r->local[j % 3][j / 3]; } /* the view's columns are the camera's axes */
        turn(th, ta, tb);
        for (j = 0; j < 9; j++) sHalf[i][j / 3][j % 3] = th[j % 3][j / 3];
        for (j = 0; j < 3; j++) { eye[j] = 0.5f * (sO->eye[j] + sC->eye[j]); sHalf[i][j][3] = 0.0f; }
        for (j = 0; j < 3; j++) sHalf[i][3][j] = -(eye[0] * sHalf[i][0][j] + eye[1] * sHalf[i][1][j] + eye[2] * sHalf[i][2][j]);
        sHalf[i][3][3] = 1.0f;
        return sDone[i] = HALF;
    }
    if (r->kind == PLAIN) {
        o = before(r);
        if (o == NULL || memcmp(o->local, r->local, sizeof(Mat4)) == 0) return NEWER;
        for (j = 0; j < 16; j++) sHalf[i][j / 4][j % 4] = 0.5f * (o->local[j / 4][j % 4] + r->local[j / 4][j % 4]);
        return sDone[i] = HALF;
    }
    if (p < 0 || (at = half(p)) == NEWER) return NEWER;
    if (r->kind == COPY) { memcpy(sHalf[i], sHalf[p], sizeof(Mat4)); return sDone[i] = (u8) at; }
    o = before(r);
    if (o != NULL && p == sC->camera && r->kind != HELD) { /* a thing in the world */
        float d = 0.0f;
        for (j = 0; j < 3; j++) d += (r->local[3][j] - o->local[3][j]) * (r->local[3][j] - o->local[3][j]);
        if (!(d < FAR * FAR)) { gBetweenCount[2]++; o = NULL; }
        else if (r->kind == BILLBOARD && (ahead(sC->r[p].local, r->local[3]) < NEARBY || ahead(sO->r[sO->camera].local, o->local[3]) < NEARBY)) return NEWER;
    }
    gBetweenCount[o != NULL ? 0 : 1]++;
    if (o == NULL) o = r; /* new: it stands still on what it stands on */
    if (r->kind == LOCAL || r->kind == SHADOW) {
        if (memcmp(o->local, r->local, sizeof(Mat4)) == 0) {
            mul(sHalf[i], (float (*)[4]) r->local, sHalf[p]);
            if (o == r) at = HALF;
        } else {
            Mat4 h;
            turn(h, (float (*)[4]) o->local, (float (*)[4]) r->local);
            for (j = 0; j < 3; j++) h[3][j] = 0.5f * (o->local[3][j] + r->local[3][j]);
            mul(sHalf[i], h, sHalf[p]);
            at = HALF;
        }
        if (r->mesh >= 0) at = HALF; /* (its vertices are put round its place) */
        return sDone[i] = (u8) at;
    }
    { /* BILLBOARD, HELD: a place on what it stands on, and axes of its own */
        Mat4 h, axes;
        Vec3f s;
        for (j = 0; j < 3; j++) {
            h[3][j] = 0.5f * (o->local[3][j] + r->local[3][j]);
            s[j] = o->scale[j] > 2.0f * r->scale[j] || r->scale[j] > 2.0f * o->scale[j] ? r->scale[j] : 0.5f * (o->scale[j] + r->scale[j]);
        }
        memset(axes, 0, sizeof(axes));
        if (r->kind == BILLBOARD) {
            if (at == SAME && o != r && memcmp(o->local[3], r->local[3], sizeof(Vec3f)) == 0 && memcmp(o->scale, r->scale, sizeof(Vec3f)) == 0) at = SAME; else at = HALF;
            axes[0][0] = axes[1][1] = coss((s16) r->roll);
            axes[0][1] = sins((s16) r->roll); axes[1][0] = -axes[0][1];
            axes[2][2] = 1.0f;
            memcpy(axes[3], sHalf[p][3], sizeof(Vec3f));
            for (j = 0; j < 3; j++) sHalf[i][3][j] = h[3][0] * sHalf[p][0][j] + h[3][1] * sHalf[p][1][j] + h[3][2] * sHalf[p][2][j] + sHalf[p][3][j];
        } else {
            if (r->thing < 0 || half(r->thing) == NEWER) return NEWER;
            memcpy(axes, sHalf[r->thing], sizeof(axes));
            memcpy(axes[3], sHalf[p][3], sizeof(Vec3f));
            for (j = 0; j < 3; j++) sHalf[i][3][j] = h[3][0] * axes[0][j] + h[3][1] * axes[1][j] + h[3][2] * axes[2][j] + axes[3][j];
            at = HALF;
        }
        for (j = 0; j < 9; j++) sHalf[i][j / 3][j % 3] = axes[j / 3][j % 3] * s[j / 3];
        sHalf[i][0][3] = sHalf[i][1][3] = sHalf[i][2][3] = 0.0f; sHalf[i][3][3] = 1.0f;
    }
    return sDone[i] = (u8) at;
}

int between_matrix(const void *addr, float out[4][4]) {
    const u32 at = (u32) ((const u8 *) addr - sC->pool) / 8;
    int i, j;
    if (gBetweenOn != BETWEEN) return gBetweenOn != OFF ? head_matrix(addr, out) : 0;
    if (!gBetweenOn || (const u8 *) addr < sC->pool || at >= POOL || (i = sC->of[at]) == 0 || half(i - 1) != HALF) return 0;
    for (j = 0; j < 16; j++) out[j / 4][j % 4] = (float) (s32) (sHalf[i - 1][j / 4][j % 4] * 65536.0f) / 65536.0f; /* (the N64's numbers, as guMtxF2L) */
    return 1;
}

const Vtx *between_vertices(const Vtx *src, int n) {
    int i;
    if (gBetweenOn != BETWEEN) return gBetweenOn != OFF ? head_vertices(src, n) : src;
    if (!gBetweenOn || (const u8 *) src < sC->pool || (const u8 *) src >= sC->pool + 8 * POOL) return src;
    for (i = 0; i < sRs; i++) if (src >= sR[i].v && src + n <= sR[i].v + sR[i].n) return sR[i].alt + (src - sR[i].v);
    return src;
}
void *between_list(void *addr) { return gBetweenOn == BETWEEN && sSkyList != NULL && addr == (const void *) sC->sky.list ? sSkyList : addr; }

static s16 whole(float x) { return (s16) (int) floorf(x + 0.5f); }

/* A shadow lies on the floor: halfway along it. Its middle, and how much the floor rises to each side */
static void floor_of(const Mesh *m, float mid[3], float rise[2]) {
    const int e = m->n == 9 ? 2 : 1, r = m->n == 9 ? 6 : 2;
    const s16 *a = m->v[0].v.ob, *b = m->v[e].v.ob, *c = m->v[r].v.ob, *d = m->v[r + e].v.ob;
    float x[3], z[3], det;
    int j;
    for (j = 0; j < 3; j++) {
        mid[j] = m->pos[j] + 0.25f * (a[j] + b[j] + c[j] + d[j]);
        x[j] = 0.5f * (b[j] + d[j] - a[j] - c[j]);
        z[j] = 0.5f * (c[j] + d[j] - a[j] - b[j]);
    }
    det = x[0] * z[2] - x[2] * z[0];
    if (fabsf(det) < 1.0f) { rise[0] = rise[1] = 0.0f; return; }
    rise[0] = (x[1] * z[2] - z[1] * x[2]) / det;
    rise[1] = (x[0] * z[1] - z[0] * x[1]) / det;
}
static void shadow(Vtx *d, const Mesh *m, const Mesh *o, const float at[3]) {
    float now[3], old[3], rn[2], ro[2], x, z, yn, yo, y;
    int i, one;
    floor_of(m, now, rn); floor_of(o, old, ro);
    x = 0.5f * (now[0] + old[0]); z = 0.5f * (now[2] + old[2]);
    yn = now[1] + rn[0] * (x - now[0]) + rn[1] * (z - now[2]);
    yo = old[1] + ro[0] * (x - old[0]) + ro[1] * (z - old[2]);
    one = fabsf(yn - yo) < 40.0f; /* the same floor, or one that moves; else the newer frame's */
    y = one ? 0.5f * (yn + yo) : yn;
    for (i = 0; i < m->n; i++) {
        const s16 *a = o->v[i].v.ob, *b = m->v[i].v.ob;
        float q[3];
        int j;
        for (j = 0; j < 3; j++) q[j] = one ? 0.5f * (b[j] + m->pos[j] - now[j] + a[j] + o->pos[j] - old[j]) : b[j] + m->pos[j] - now[j];
        d[i] = m->v[i];
        d[i].v.ob[0] = whole(x + q[0] - at[0]); d[i].v.ob[1] = whole(y + q[1] - at[1]); d[i].v.ob[2] = whole(z + q[2] - at[2]);
        d[i].v.cn[3] = (u8) ((o->v[i].v.cn[3] + m->v[i].v.cn[3]) >> 1);
    }
}

static void meshes(void) {
    int i, j, k, used = 0;
    sRs = 0;
    for (i = 0; i < sC->n; i++) { /* the shadows: with their matrix */
        const Rec *r = &sC->r[i], *o;
        const Mesh *m;
        float at[3];
        if (r->kind != SHADOW || r->mesh < 0) continue;
        m = &sC->m[r->mesh];
        o = before(r);
        if (o == NULL || o->mesh < 0 || sO->m[o->mesh].n != m->n || sO->m[o->mesh].key != m->key || used + m->n > ALTS) continue;
        for (j = 0; j < 3; j++) at[j] = 0.5f * (r->local[3][j] + o->local[3][j]);
        if (fabsf(at[0] - r->local[3][0]) + fabsf(at[1] - r->local[3][1]) + fabsf(at[2] - r->local[3][2]) > 0.5f * FAR) continue;
        shadow(&sAlt[used], m, &sO->m[o->mesh], at);
        sR[sRs].v = m->v; sR[sRs].alt = &sAlt[used]; sR[sRs++].n = m->n;
        used += m->n;
    }
    for (i = 0; i < sC->meshes; i++) {
        const Mesh *m = &sC->m[i], *o = NULL;
        Vtx *d = &sAlt[used];
        if (m->what == 0) continue;
        if (i < sO->meshes && sO->m[i].key == m->key) o = &sO->m[i];
        for (j = 0; j < sO->meshes && o == NULL; j++) if (sO->m[j].key == m->key) o = &sO->m[j];
        if (o == NULL || o->n != m->n || used + m->n > ALTS) continue;
        for (j = 0; j < m->n; j++) {
            const Vtx *a = &o->v[j], *b = &m->v[j];
            d[j] = *b;
            if (m->what & BTW_PLACES) for (k = 0; k < 3; k++) d[j].v.ob[k] = (s16) ((a->v.ob[k] + b->v.ob[k]) >> 1);
            if (m->what & BTW_NORMALS) for (k = 0; k < 3; k++) d[j].n.n[k] = (s8) ((a->n.n[k] + b->n.n[k]) >> 1);
            if (m->what & (BTW_TEXTURE | BTW_TILE)) for (k = 0; k < 2; k++) {
                int by = (s16) (b->v.tc[k] - a->v.tc[k]);
                if (m->what & BTW_TILE) by -= 1024 * (int) floorf(by / 1024.0f + 0.5f);
                d[j].v.tc[k] = (s16) (b->v.tc[k] - by / 2);
            }
        }
        sR[sRs].v = m->v; sR[sRs].alt = d; sR[sRs++].n = m->n;
        used += m->n;
    }
    if (sC->flakes > 0 && half(sC->camera) != NEWER) { /* snow, bubbles, flowers */
        Mat4 *now = &sC->r[sC->camera].local, *old = &sO->r[sO->camera].local, *view = &sHalf[sC->camera];
        for (i = 0; i < sC->flakes; i++) {
            const Vtx *b = sC->flake[i / 5] + 3 * (i % 5), *a = i < sO->flakes ? sO->flake[i / 5] + 3 * (i % 5) : NULL;
            Vtx *d = &sAlt[used];
            float p[3], q[3];
            int still;
            if (i % 5 == 0) {
                if (used + 15 > ALTS) break;
                sR[sRs].v = sC->flake[i / 5]; sR[sRs].alt = d; sR[sRs++].n = 15;
            }
            used += 3;
            memcpy(d, b, 3 * sizeof(Vtx));
            still = a == NULL || sC->fresh[i];
            if (!still && (abs(a->v.ob[0] - b->v.ob[0]) > 400 || abs(a->v.ob[1] - b->v.ob[1]) > 400 || abs(a->v.ob[2] - b->v.ob[2]) > 400)) still = 1;
            for (j = 0; j < 3; j++) { p[j] = b->v.ob[j]; q[j] = still ? p[j] : a->v.ob[j]; }
            if (ahead(*now, p) < NEARBY || ahead(*old, q) < NEARBY) { /* close to the eye: seen as in the newer frame */
                for (k = 0; k < 3; k++) {
                    float c[3];
                    for (j = 0; j < 3; j++) c[j] = b[k].v.ob[0] * (*now)[0][j] + b[k].v.ob[1] * (*now)[1][j] + b[k].v.ob[2] * (*now)[2][j] + (*now)[3][j] - (*view)[3][j];
                    for (j = 0; j < 3; j++) d[k].v.ob[j] = whole(c[0] * (*view)[j][0] + c[1] * (*view)[j][1] + c[2] * (*view)[j][2]);
                }
            } else if (!still) {
                for (k = 0; k < 3; k++) for (j = 0; j < 3; j++) d[k].v.ob[j] = (s16) ((a[k].v.ob[j] + b[k].v.ob[j]) >> 1);
            }
        }
    }
}

/* the sky: nine tiles of a picture that goes round; halfway it may be another nine, so its list is made anew */
static void sky(void) {
    static Gfx sList[96 + 16 + 4 * 9 * 2 + 32] SAVESTATE_EXCLUDE;
    float x = sC->sky.x, y = sC->sky.y, ox = sO->sky.x;
    sSkyList = NULL;
    if (sC->sky.list == NULL || sO->sky.list == NULL || sC->sky.background != sO->sky.background || (x == ox && y == sO->sky.y)) return;
    if (ox - x > 640.0f) ox -= 1280.0f; else if (x - ox > 640.0f) ox += 1280.0f;
    x = 0.5f * (x + ox); y = 0.5f * (y + sO->sky.y);
    if (x > 1280.0f) x -= 1280.0f; else if (x <= 0.0f) x += 1280.0f;
    {
        extern Gfx *skybox_list_at(s8 player, s8 background, s8 color, f32 x, f32 y);
        Gfx *const head = gDisplayListHead;
        u8 *const end = gGfxPoolEnd;
        gDisplayListHead = sList; gGfxPoolEnd = (u8 *) (sList + sizeof(sList) / sizeof(sList[0]));
        sSkyList = skybox_list_at((s8) sC->sky.player, (s8) sC->sky.background, (s8) sC->sky.color, x, y);
        gDisplayListHead = head; gGfxPoolEnd = end;
    }
}

void between_begin(void) {
    int i;
    sHeadM = sHeadL = sHeadSkip = 0;
    if (sC->head) { gBetweenOn = BETWEEN_HEAD; return; }
    memset(sT, 0xFF, sizeof(sT));
    for (i = 0; i < sO->n; i++) {
        u32 h = sO->r[i].key & (TABLE - 1);
        if (sO->r[i].key == 0) continue;
        while (sT[h] != NOBODY && sO->r[sT[h]].key != sO->r[i].key) h = (h + 1) & (TABLE - 1);
        if (sT[h] == NOBODY) sT[h] = (u16) i;
    }
    memset(sDone, NOT_YET, (size_t) sC->n);
    meshes();
    sky();
    gBetweenOn = BETWEEN;
}
void between_own(void) {
    gBetweenOn = OFF;
    if (sB == NULL || !sB->head) return;
    sHeadM = sHeadL = sHeadSkip = 0;
    sHead.ps = sHead.mats = sHead.loads = sHead.vtx = 0;
    sHead.frame = sFrame;
    gBetweenOn = NOTE_HEAD;
}
void between_end(void) { gBetweenOn = OFF; }
