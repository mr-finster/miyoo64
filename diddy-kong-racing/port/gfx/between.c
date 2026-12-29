/* between.h: the picture halfway between two frames. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "between.h"
#include "port.h"
#ifdef TARGET_HANDHELD
#include "savestate.h"
#else
#define SAVESTATE_EXCLUDE
#endif

/* the game's records (decomp include/structs.h) */
typedef struct { s16 x, y, z; u8 r, g, b, a; } Vertex;
typedef struct { u8 flags, vi0, vi1, vi2; s16 uv[6]; } Triangle;
_Static_assert(sizeof(Vertex) == 10 && sizeof(Triangle) == 16 && sizeof(Mtx) == 64, "the game's records");

#define RECS 640           /* the matrix pools hold up to 600 (thread3_main.c gNumHudMatPerPlayer) */
#define ANCHORS 1024       /* the vertex pools up to 900 */
#define MESHES 192
#define ALTS 12000
#define VIEWS 16
#define TABLE 2048
#define FLAKES 1024
#define NOBODY 0xFFFF
#define DEPTH 8

typedef float Mat[4][4];

typedef struct {
    u32 key;               /* whose, which and seen by which camera */
    u32 who, follows;
    s16 parent;            /* the matrix it stands on, or -1: the world */
    s16 pair;              /* the older frame's, or -1 */
    u16 slot, vtx;         /* vtx: a sprite's vertex + 1 */
    s8 view, kind;
    float pos[3];          /* a sprite's place */
    Mat local;
} Rec;
typedef struct { int cam; Mat v, p; float eye[3]; } View;
typedef struct {
    u32 key;
    const Vertex *v;
    const Triangle *tris;
    int n, nt;
    float pos[3];
} Mesh;
typedef struct {
    u32 frame;             /* sFrame when it was filled */
    int n, views, meshes, flakes;
    const Mtx *mtx; const Vertex *vtx;
    int mode, level, layout;
    const Vertex *snow;
    u16 of[RECS];          /* slot -> rec + 1 */
    u16 anchor[ANCHORS];   /* vertex -> rec + 1 */
    Rec r[RECS];
    View v[VIEWS];
    Mesh m[MESHES];
    s16 flake[FLAKES];
} Frame;

static Frame sF[2] SAVESTATE_EXCLUDE;      /* the game's pools take turns, so the frame before is still whole */
static Frame *sB SAVESTATE_EXCLUDE;        /* the one that is being filled */
static u32 sFrame SAVESTATE_EXCLUDE = 1;
static u32 sWho SAVESTATE_EXCLUDE, sFollows SAVESTATE_EXCLUDE;
static int sView SAVESTATE_EXCLUDE, sMvp SAVESTATE_EXCLUDE;
static s16 sStack[DEPTH] SAVESTATE_EXCLUDE;
/* How often something was made at an address: another thing there later is not the same one. By the address itself, each with a place of
 * its own: when two things shared a counter, a shot fired took the picture halfway from whatever it shared it with. */
#define LIVES 2048 /* a power of two */
static struct { u32 who, born; u8 life; } sLife[LIVES] SAVESTATE_EXCLUDE; /* born: the frame it was made in */
static int sLives SAVESTATE_EXCLUDE;
unsigned gBetweenCount[4] SAVESTATE_EXCLUDE; /* the log: matrices halfway, new ones, too far apart; cuts */

static int life_at(u32 who) { /* its place, or a free one */
    u32 h = ((who >> 2) * 2654435761u) >> 21;
    while (sLife[h].who != 0 && sLife[h].who != who) h = (h + 1) & (LIVES - 1);
    return (int) h;
}
static inline u32 life_of(u32 who) { return who > 0xFFFF ? sLife[life_at(who)].life : 0; }
static inline u32 mix(u32 h, u32 x) { h = (h ^ x) * 2654435761u; return h ^ (h >> 15); }
static inline u32 name(u32 who, u32 kind, u32 what, u32 cam) {
    const u32 h = mix(mix(mix(mix(0x9E3779B9u, who), life_of(who)), what), kind | cam << 8);
    return h ? h : 1;
}

void between_frame(int task, const void *matrices, const void *vertices) {
    Frame *f = sB = &sF[task & 1];
    f->frame = ++sFrame;
    f->n = f->views = f->meshes = f->flakes = 0;
    f->mtx = (const Mtx *) matrices; f->vtx = (const Vertex *) vertices;
    f->snow = NULL;
    memset(f->of, 0, sizeof(f->of));
    memset(f->anchor, 0, sizeof(f->anchor));
    sWho = sFollows = 0; sView = 0; sMvp = -1;
    memset(sStack, 0xFF, sizeof(sStack));
}
void between_reset(void) {
    sF[0].frame = sF[1].frame = 0;
    sFrame += 2;
    sB = NULL;
}
void between_born(const void *who) {
    static u8 sNo SAVESTATE_EXCLUDE;
    const u32 w = (u32) (uintptr_t) who;
    int h = life_at(w);
    if (sLife[h].who == 0) {
        if (sLives >= LIVES * 3 / 4) { memset(sLife, 0, sizeof(sLife)); sLives = 0; h = life_at(w); } /* (everything is new for one frame) */
        sLives++; sLife[h].who = w; sLife[h].life = sNo++;
    }
    sLife[h].life++; sLife[h].born = sFrame;
}
void between_is(unsigned long who) { sWho = (u32) who; sFollows = 0; }
void between_follows(const void *who) { sFollows = (u32) (uintptr_t) who; }
void between_new_of(const void *who) { const int h = life_at(sWho); if (sLife[h].who != 0 && sLife[h].born == sFrame) sFollows = (u32) (uintptr_t) who; }

void between_view(int cam, const void *view, const void *persp, float x, float y, float z) {
    View *v;
    int i;
    sView = 0;
    if (sB == NULL || view == NULL) return;
    for (i = 0; i < sB->views; i++)
        if (sB->v[i].cam == cam && memcmp(sB->v[i].v, view, sizeof(Mat)) == 0 && memcmp(sB->v[i].p, persp, sizeof(Mat)) == 0) { sView = i + 1; return; }
    if (sB->views >= VIEWS) return;
    v = &sB->v[sB->views++];
    v->cam = cam;
    memcpy(v->v, view, sizeof(Mat));
    memcpy(v->p, persp, sizeof(Mat));
    v->eye[0] = x; v->eye[1] = y; v->eye[2] = z;
    sView = sB->views;
}

static Rec *note(int kind, const void *mtx, const void *what, const void *local, int stack) {
    const int s = sB != NULL ? (int) ((const Mtx *) mtx - sB->mtx) : -1;
    Rec *r;
    if (s < 0 || s >= RECS || sB->n >= RECS) return NULL;
    r = &sB->r[sB->n];
    r->kind = (s8) kind;
    r->who = sWho; r->follows = sFollows;
    r->view = (s8) sView;
    r->slot = (u16) s; r->vtx = 0;
    r->parent = kind == BTW_HEAD ? (s16) sMvp : stack > 1 && stack <= DEPTH && kind != BTW_SHEAR ? sStack[stack - 1] : -1;
    r->key = name(sWho, (u32) kind, (u32) (uintptr_t) what, sView ? (u32) sB->v[sView - 1].cam : 99);
    if (local != NULL) memcpy(r->local, local, sizeof(Mat));
    sB->of[s] = (u16) ++sB->n;
    return r;
}
void between_note(int kind, const void *mtx, const void *what, const void *local, int stack) {
    const int i = note(kind, mtx, what, local, stack) != NULL ? sB->n - 1 : -1;
    if (kind == BTW_MODEL && stack >= 0 && stack < DEPTH) sStack[stack] = (s16) i;
    if (kind == BTW_MODEL || kind == BTW_SHEAR) sMvp = i;
}
void between_sprite(const void *mtx, const void *vtx, const void *what, const void *local, int stack, float x, float y, float z) {
    Rec *r = note(BTW_SPRITE, mtx, what, local, stack);
    const int s = r != NULL ? (int) ((const Vertex *) vtx - sB->vtx) : -1;
    if (r == NULL) return;
    r->pos[0] = x; r->pos[1] = y; r->pos[2] = z;
    if (s < 0 || s >= ANCHORS) return;
    r->vtx = (u16) (s + 1);
    sB->anchor[s] = (u16) sB->n;
}
static Mesh *mesh(const void *vtx, int n, const void *what) {
    Mesh *m;
    int i;
    if (sB == NULL || n <= 0) return NULL;
    for (i = sB->meshes - 1; i >= 0; i--) if (sB->m[i].v == (const Vertex *) vtx) return NULL; /* (split screen) */
    if (sB->meshes >= MESHES) return NULL;
    m = &sB->m[sB->meshes++];
    m->key = name(sWho, 0x80, (u32) (uintptr_t) what, 0);
    m->v = (const Vertex *) vtx; m->n = n; m->tris = NULL; m->nt = -1;
    return m;
}
void between_mesh(const void *vtx, int n, const void *what) { mesh(vtx, n, what); }
void between_around(const void *vtx, int n, const void *tris, int nt, const void *what, float x, float y, float z) {
    Mesh *m = mesh(vtx, n, what);
    if (m == NULL) return;
    m->pos[0] = x; m->pos[1] = y; m->pos[2] = z;
    m->tris = (const Triangle *) tris; m->nt = nt;
}
void between_snow(const void *vtx, int n, const short *which) {
    if (sB == NULL || n > FLAKES) return;
    sB->snow = (const Vertex *) vtx; sB->flakes = n;
    memcpy(sB->flake, which, (size_t) n * sizeof(s16));
}

/* ---------------------------------------------------------------- the picture */
static int sOn SAVESTATE_EXCLUDE;
static Frame *sC SAVESTATE_EXCLUDE, *sO SAVESTATE_EXCLUDE; /* the newer frame and the older */
static struct {
    int pair;                  /* the older frame's, or -1: a cut */
    int same;                  /* it hasn't moved */
    Mat vp;                    /* the camera halfway */
    float now[4], old[4];      /* how far in front of each frame's camera a place in the world is */
} sV[VIEWS] SAVESTATE_EXCLUDE;
enum { NOT_YET, HALF, AS_IT_IS };
static u8 sDone[RECS] SAVESTATE_EXCLUDE;
static Mat sHalf[RECS] SAVESTATE_EXCLUDE;  /* halfway, in the world */
static Vertex sAlt[ALTS] SAVESTATE_EXCLUDE;
static struct { const Vertex *v, *alt; int n; } sR[MESHES + 1] SAVESTATE_EXCLUDE;
static int sRs SAVESTATE_EXCLUDE;
static Vertex sAnchor SAVESTATE_EXCLUDE;

static void mul(Mat d, Mat a, Mat b) {
    Mat t;
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
    memcpy(d, t, sizeof(Mat));
}

/* Three axes halfway: each averaged, at the length between the two. A turn of more than 60 degrees, or a size more than
 * twice the other: the newer's (returns 0). */
static int turn(Mat d, Mat a, Mat b) {
    float la[3], lb[3];
    int i, j, whole = 0;
    for (i = 0; i < 3; i++) {
        const float dot = a[i][0] * b[i][0] + a[i][1] * b[i][1] + a[i][2] * b[i][2];
        la[i] = sqrtf(a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2]);
        lb[i] = sqrtf(b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2]);
        if (dot < 0.5f * la[i] * lb[i] || la[i] > 2.0f * lb[i] || lb[i] > 2.0f * la[i]) whole = 1;
    }
    for (i = 0; i < 3; i++) {
        if (whole) {
            for (j = 0; j < 3; j++) d[i][j] = b[i][j];
        } else {
            float l, k;
            for (j = 0; j < 3; j++) d[i][j] = 0.5f * (a[i][j] + b[i][j]);
            l = sqrtf(d[i][0] * d[i][0] + d[i][1] * d[i][1] + d[i][2] * d[i][2]);
            k = l > 1e-6f ? 0.5f * (la[i] + lb[i]) / l : 1.0f;
            for (j = 0; j < 3; j++) d[i][j] *= k;
        }
        d[i][3] = b[i][3];
    }
    return !whole;
}

#define CUT_TURN 25.0f    /* a camera that turned by more degrees than this in a frame, and by half more than in the frame before, was cut */
#define CUT_WHOLE 55.0f   /* ... and by more than this in any case */
#define CUT_JUMP 120.0f   /* ... or that moved further than this, and by more than it had in the frame before by half */

/* the cameras of the two frames: 0, none can be halfway */
static int views(void) {
    static float sMoved[8] SAVESTATE_EXCLUDE, sTurned[8] SAVESTATE_EXCLUDE;
    static u32 sMovedAt[8] SAVESTATE_EXCLUDE;
    int k, i, j, any = 0;
    for (k = 0; k < sC->views; k++) {
        View *a = NULL, *b = &sC->v[k];
        const int c = b->cam & 7;
        float d = 0.0f, dot, was, by, turned, eye[3];
        Mat v, p;
        sV[k].pair = -1;
        for (i = j = 0; i < k; i++) if (sC->v[i].cam == b->cam) j++; /* (menus look at two things with one camera) */
        for (i = 0; i < sO->views; i++) if (sO->v[i].cam == b->cam && (a == NULL || j > 0)) { if (a != NULL) j--; a = &sO->v[i]; }
        if (a == NULL) continue;
        for (i = 0; i < 3; i++) d += (b->eye[i] - a->eye[i]) * (b->eye[i] - a->eye[i]);
        d = sqrtf(d);
        dot = a->v[0][2] * b->v[0][2] + a->v[1][2] * b->v[1][2] + a->v[2][2] * b->v[2][2]; /* (the way it looks) */
        by = dot >= 1.0f ? 0.0f : dot <= 0.0f ? 90.0f : acosf(dot) * 57.29578f;
        was = sMovedAt[c] == sFrame - 1 || sMovedAt[c] == sFrame ? sMoved[c] : 0.0f;
        turned = sMovedAt[c] == sFrame - 1 || sMovedAt[c] == sFrame ? sTurned[c] : 0.0f;
        i = by > CUT_WHOLE || (by > CUT_TURN && by > 1.5f * turned + 5.0f) || (d > CUT_JUMP && d > 1.5f * was + CUT_JUMP) ||
            fabsf(a->p[0][0] - b->p[0][0]) > 0.3f * fabsf(b->p[0][0]);
        if (sMovedAt[c] != sFrame) { sMoved[c] = i && d > 600.0f ? 0.0f : d; sTurned[c] = by; sMovedAt[c] = sFrame; }
        if (i) { gBetweenCount[3]++; continue; }
        sV[k].pair = (int) (a - sO->v);
        sV[k].same = memcmp(a->v, b->v, sizeof(Mat)) == 0 && memcmp(a->p, b->p, sizeof(Mat)) == 0;
        /* the view matrix's columns are the camera's axes */
        {
            Mat ta, tb, th;
            for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) { ta[i][j] = a->v[j][i]; tb[i][j] = b->v[j][i]; }
            ta[0][3] = ta[1][3] = ta[2][3] = tb[0][3] = tb[1][3] = tb[2][3] = 0.0f;
            turn(th, ta, tb);
            for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) v[i][j] = th[j][i];
        }
        for (i = 0; i < 3; i++) { eye[i] = 0.5f * (a->eye[i] + b->eye[i]); v[i][3] = 0.0f; }
        for (j = 0; j < 3; j++) v[3][j] = -(eye[0] * v[0][j] + eye[1] * v[1][j] + eye[2] * v[2][j]);
        v[3][3] = 1.0f;
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) p[i][j] = 0.5f * (a->p[i][j] + b->p[i][j]);
        mul(sV[k].vp, v, p);
        for (i = 0; i < 4; i++) { sV[k].old[i] = -a->v[i][2]; sV[k].now[i] = -b->v[i][2]; }
        any = 1;
    }
    return any;
}

int between_ready(int task) {
    extern s32 gGameMode, gPlayableMapId;
    extern s8 gIsPaused;
    extern s32 cam_get_viewport_layout(void);
    sC = &sF[task & 1]; sO = &sF[(task & 1) ^ 1];
    sC->mode = gGameMode; sC->level = gPlayableMapId; sC->layout = cam_get_viewport_layout();
    if (sC->frame != sFrame || sO->frame != sFrame - 1) return 0;
    if (gIsPaused || sO->mode != sC->mode || sO->level != sC->level || sO->layout != sC->layout) return 0;
    if (sC->views == 0) return 0;
    return views();
}

/* names -> the older frame's matrices, in order */
static struct { u32 key; u16 first, last, old, now; } sT[TABLE] SAVESTATE_EXCLUDE;
static u16 sNext[RECS] SAVESTATE_EXCLUDE, sAt[RECS] SAVESTATE_EXCLUDE;
static int find(u32 key) {
    u32 h = key & (TABLE - 1);
    for (; sT[h].key != 0; h = (h + 1) & (TABLE - 1)) if (sT[h].key == key) return (int) h;
    sT[h].key = key; sT[h].first = sT[h].last = NOBODY;
    return (int) h;
}
static float apart(const Rec *a, const Rec *b) {
    const float *p = a->kind == BTW_SPRITE ? a->pos : a->local[3], *q = b->kind == BTW_SPRITE ? b->pos : b->local[3];
    return (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
}
static void pairs(void) {
    int i, j, t;
    memset(sT, 0, sizeof(sT));
    for (i = 0; i < sO->n; i++) {
        if (sO->r[i].kind == BTW_ORIGIN) continue;
        t = find(sO->r[i].key);
        sNext[i] = NOBODY;
        if (sT[t].last == NOBODY) sT[t].first = (u16) i; else sNext[sT[t].last] = (u16) i;
        sT[t].last = (u16) i;
        sT[t].old++;
    }
    for (i = 0; i < sC->n; i++) {
        sC->r[i].pair = -1;
        if (sC->r[i].kind != BTW_ORIGIN) sT[sAt[i] = (u16) find(sC->r[i].key)].now++;
    }
    for (i = 0; i < sC->n; i++) {
        if (sC->r[i].kind == BTW_ORIGIN) continue;
        t = sAt[i];
        if (sT[t].old == 0) ;
        else if (sT[t].old == sT[t].now) { /* as many as before: in order */
            j = sT[t].first;
            sC->r[i].pair = (s16) j;
            sT[t].first = sNext[j];
        } else if (sC->r[i].who != 0 || sC->r[i].kind == BTW_SPRITE) { /* another number of them: the nearest */
            float least = 100.0f * 100.0f;
            for (j = sT[t].first; j != NOBODY; j = sNext[j]) {
                const float d = apart(&sC->r[i], &sO->r[j]);
                if (d < least) { least = d; sC->r[i].pair = (s16) j; }
            }
        }
    }
}

static float depth(const float at[4], const float p[3]) { return p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + at[3]; }
#define NEARBY 45.0f /* in front of the camera: a glow or a flake halfway to behind it would fill the picture */
#define FAR 600.0f

/* what the thing it goes along with has moved by, back to halfway */
static int followed(const Rec *r, float by[3]) {
    const u32 key = name(r->follows, BTW_MODEL, 0, (u32) sC->v[r->view - 1].cam);
    int i, j;
    if (r->follows == 0) return 0;
    for (i = 0; i < sC->n; i++) {
        const Rec *q = &sC->r[i];
        if (q->key != key || q->kind != BTW_MODEL) continue;
        if (q->pair < 0) return 0;
        for (j = 0; j < 3; j++) by[j] = 0.5f * (sO->r[q->pair].local[3][j] - q->local[3][j]);
        return by[0] * by[0] + by[1] * by[1] + by[2] * by[2] < FAR * FAR;
    }
    return 0;
}

/* a thing in the world, at p now and o before: 0 halfway, 1 it passes the camera, or it is another place: as the newer has it, 2 it stands still */
static int moves(const Rec *r, const float p[3], const float o[3]) {
    const int k = r->view - 1;
    const float d2 = (p[0] - o[0]) * (p[0] - o[0]) + (p[1] - o[1]) * (p[1] - o[1]) + (p[2] - o[2]) * (p[2] - o[2]);
    if (d2 > FAR * FAR) {
        gBetweenCount[2]++;
        return 2;
    }
    if (r->kind == BTW_SPRITE) return depth(sV[k].now, p) < NEARBY || depth(sV[k].old, o) < NEARBY;
    return d2 > 0.0f && (depth(sV[k].now, p) > 20.0f) != (depth(sV[k].old, o) > 20.0f);
}

/* a matrix halfway, in the world */
static int world(int i) {
    Rec *r = &sC->r[i];
    int j;
    if (sDone[i] != NOT_YET) return sDone[i];
    sDone[i] = AS_IT_IS;
    if (r->view == 0 || sV[r->view - 1].pair < 0) return AS_IT_IS;
    if (r->parent >= 0) {
        if (world(r->parent) == AS_IT_IS) return AS_IT_IS;
        if (r->pair >= 0) { /* on a thing: halfway on it */
            const Rec *o = &sO->r[r->pair];
            Mat h;
            turn(h, (float(*)[4]) o->local, r->local);
            for (j = 0; j < 3; j++) h[3][j] = 0.5f * (o->local[3][j] + r->local[3][j]);
            h[3][3] = 1.0f;
            mul(sHalf[i], h, sHalf[r->parent]);
            gBetweenCount[0]++;
        } else {
            mul(sHalf[i], r->local, sHalf[r->parent]);
            gBetweenCount[1]++;
        }
        return sDone[i] = HALF;
    }
    memcpy(sHalf[i], r->local, sizeof(Mat));
    if (r->pair >= 0) {
        const Rec *o = &sO->r[r->pair];
        const int m = moves(r, r->local[3], o->local[3]);
        if (m == 1) return AS_IT_IS;
        if (m == 0) {
            if (memcmp(o->local, r->local, sizeof(Mat)) != 0) {
                turn(sHalf[i], (float(*)[4]) o->local, r->local);
                for (j = 0; j < 3; j++) sHalf[i][3][j] = 0.5f * (o->local[3][j] + r->local[3][j]);
            } else if (sV[r->view - 1].same) {
                return AS_IT_IS;
            }
            gBetweenCount[0]++;
        }
    } else {
        float by[3];
        if (followed(r, by)) for (j = 0; j < 3; j++) sHalf[i][3][j] += by[j];
        gBetweenCount[1]++;
    }
    return sDone[i] = HALF;
}

static void as_the_game(float out[4][4]) { /* to the N64's 16.16 numbers, as math_util.c mtxf_to_mtx */
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) out[i][j] = (float) (int) (out[i][j] * 65536.0f) / 65536.0f;
}

int between_matrix(const void *addr, float out[4][4]) {
    const Mtx *m = (const Mtx *) addr;
    Rec *r;
    int i;
    if (!sOn || m < sC->mtx || m >= sC->mtx + RECS || (i = sC->of[m - sC->mtx]) == 0) return 0;
    r = &sC->r[--i];
    if (r->view == 0 || sV[r->view - 1].pair < 0) return 0;
    if (r->kind == BTW_SPRITE) { /* flat: its size and tilt */
        const Rec *o;
        if (r->pair < 0) return 0;
        o = &sO->r[r->pair];
        if (memcmp(o->local, r->local, sizeof(Mat)) == 0 || !turn(out, (float(*)[4]) o->local, r->local)) return 0;
        memcpy(out[3], r->local[3], sizeof(out[3]));
        as_the_game(out);
        return 1;
    }
    if (r->kind == BTW_ORIGIN) {
        if (sV[r->view - 1].same) return 0;
        memcpy(out, sV[r->view - 1].vp, sizeof(Mat));
    } else {
        if (world(i) == AS_IT_IS) return 0;
        mul(out, sHalf[i], sV[r->view - 1].vp);
    }
    as_the_game(out);
    return 1;
}

static inline s16 whole(float x) { return (s16) (int) floorf(x + 0.5f); }

/* the vertex a sprite hangs on */
static const Vertex *anchor(int i, int *newer) {
    const Rec *r = &sC->r[i], *o;
    const Vertex *v = &sC->vtx[r->vtx - 1];
    float by[3] = { 0.0f, 0.0f, 0.0f };
    int k;
    if (r->view == 0 || sV[r->view - 1].pair < 0) return NULL;
    if (r->parent >= 0 && world(r->parent) == AS_IT_IS) return NULL;
    sAnchor = *v;
    if (r->pair < 0) {
        if (r->parent >= 0 || !followed(r, by)) return NULL;
        sAnchor.x = whole(v->x + by[0]); sAnchor.y = whole(v->y + by[1]); sAnchor.z = whole(v->z + by[2]);
        return &sAnchor;
    }
    o = &sO->r[r->pair];
    if (r->parent < 0 && (k = moves(r, r->pos, o->pos)) != 0) {
        if (k == 1) *newer = 1;
        return k == 1 ? v : NULL;
    }
    sAnchor.x = whole(0.5f * (r->pos[0] + o->pos[0]) ); sAnchor.y = whole(0.5f * (r->pos[1] + o->pos[1])); sAnchor.z = whole(0.5f * (r->pos[2] + o->pos[2]));
    if (o->vtx != 0) { /* (the two vertices, so one that hardly moves doesn't shake) */
        const Vertex *w = &sO->vtx[o->vtx - 1];
        sAnchor.x = (s16) ((v->x + w->x) >> 1); sAnchor.y = (s16) ((v->y + w->y) >> 1); sAnchor.z = (s16) ((v->z + w->z) >> 1);
    }
    return &sAnchor;
}
const void *between_vertices(const void *src, int n, int *newer) {
    const Vertex *v = (const Vertex *) src;
    int i;
    *newer = 0;
    if (!sOn) return NULL;
    if (n == 1 && v >= sC->vtx && v < sC->vtx + ANCHORS && (i = sC->anchor[v - sC->vtx]) != 0) return anchor(i - 1, newer);
    for (i = 0; i < sRs; i++) if (v >= sR[i].v && v + n <= sR[i].v + sR[i].n) return sR[i].alt + (v - sR[i].v);
    return NULL;
}

/* the ground's height under a vertex moved by x z: along the triangle it is in */
static float slope(const Mesh *m, int i, float x, float z) {
    int t;
    for (t = 0; t < m->nt; t++) {
        const Triangle *q = &m->tris[t];
        if (q->vi0 == i || q->vi1 == i || q->vi2 == i) {
            const Vertex *a, *b, *c;
            float ax, ay, az, bx, by, bz, ny, d;
            if (q->vi0 >= m->n || q->vi1 >= m->n || q->vi2 >= m->n) return 0.0f;
            a = &m->v[q->vi0]; b = &m->v[q->vi1]; c = &m->v[q->vi2];
            ax = b->x - a->x; ay = b->y - a->y; az = b->z - a->z;
            bx = c->x - a->x; by = c->y - a->y; bz = c->z - a->z;
            ny = az * bx - ax * bz;
            if (fabsf(ny) < 20.0f) continue; /* (a sliver) */
            d = -((ay * bz - az * by) * x + (ax * by - ay * bx) * z) / ny;
            if (fabsf(d) > 1.5f * (fabsf(x) + fabsf(z))) continue;
            return d;
        }
    }
    return 0.0f;
}
static void meshes(void) {
    int i, j, k, used = 0;
    sRs = 0;
    for (i = 0; i < sC->meshes; i++) {
        const Mesh *m = &sC->m[i], *o = NULL;
        Vertex *d = &sAlt[used];
        for (j = 0; j < sO->meshes && o == NULL; j++) if (sO->m[j].key == m->key) o = &sO->m[j];
        if (o == NULL || used + m->n > ALTS) continue;
        if (m->nt >= 0) {
            const float x = 0.5f * (o->pos[0] - m->pos[0]), y = 0.5f * (o->pos[1] - m->pos[1]), z = 0.5f * (o->pos[2] - m->pos[2]);
            if (o->nt < 0 || x * x + y * y + z * z > FAR * FAR * 0.25f || (x == 0.0f && y == 0.0f && z == 0.0f)) continue;
            for (j = 0; j < m->n; j++) {
                d[j] = m->v[j];
                d[j].x = whole(m->v[j].x + x); d[j].z = whole(m->v[j].z + z);
                d[j].y = whole(m->v[j].y + (m->nt > 0 ? slope(m, j, x, z) : y));
            }
        } else {
            if (o->n != m->n || o->v == m->v) continue;
            for (j = 0; j < m->n; j++) {
                d[j] = m->v[j];
                d[j].x = (s16) ((d[j].x + o->v[j].x) >> 1); d[j].y = (s16) ((d[j].y + o->v[j].y) >> 1); d[j].z = (s16) ((d[j].z + o->v[j].z) >> 1);
            }
        }
        sR[sRs].v = m->v; sR[sRs].alt = d; sR[sRs++].n = m->n;
        used += m->n;
    }
    if (sC->flakes > 0 && sO->flakes > 0 && sC->snow != sO->snow && used + 4 * sC->flakes <= ALTS) { /* flakes, in the order of their numbers */
        Vertex *d = &sAlt[used];
        for (i = j = 0; i < sC->flakes; i++) {
            const Vertex *v = &sC->snow[4 * i], *w;
            memcpy(&d[4 * i], v, 4 * sizeof(Vertex));
            while (j < sO->flakes && sO->flake[j] < sC->flake[i]) j++;
            if (j >= sO->flakes || sO->flake[j] != sC->flake[i]) continue;
            w = &sO->snow[4 * j];
            if (abs(v->x - w->x) > 150 || abs(v->y - w->y) > 150 || abs(v->z - w->z) > 150 || v->z > -NEARBY || w->z > -NEARBY) continue; /* (it came in again on the other side) */
            for (k = 0; k < 4; k++) {
                d[4 * i + k].x = (s16) ((v[k].x + w[k].x) >> 1); d[4 * i + k].y = (s16) ((v[k].y + w[k].y) >> 1); d[4 * i + k].z = (s16) ((v[k].z + w[k].z) >> 1);
            }
        }
        sR[sRs].v = sC->snow; sR[sRs].alt = d; sR[sRs++].n = 4 * sC->flakes;
    }
}

void between_begin(void) {
    pairs();
    memset(sDone, 0, (size_t) sC->n);
    meshes();
    sOn = 1;
}
void between_end(void) { sOn = 0; }
