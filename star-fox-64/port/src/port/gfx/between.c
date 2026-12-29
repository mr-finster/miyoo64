/* between.h: the picture halfway between two frames. */
#if defined(TARGET_HANDHELD)
#include "global.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "between.h"
#include "../port.h"
#include "../sdl/savestate.h"

#define SLOTS ((int) ARRAY_COUNT(gGfxPools[0].mtx))
#define VIEWS 16
#define TABLE 4096
#define KEY(kind) ((u64) (kind) << 56)
#define KEY_KIND(k) ((int) ((k) >> 56))
#define NOBODY 0xFFFF

typedef float Mat[4][4];

typedef struct {
    u64 key;          /* whose: kind, screen, mirrored, life, address; 0: nobody's */
    const Gfx* cmd;
    uintptr_t src;    /* the first model drawn with it */
    float period;
    u16 slot, next;   /* next: of the same name, in the older frame */
    s16 pair;         /* the older frame's, or -1 */
    s8 view;          /* the camera it was seen by (1...), 0: none */
    s8 axis;
} Rec;

typedef struct { float r[3][3], eye[3]; } View;

typedef struct {
    u32 frame;        /* sFrame when it was filled */
    int n, views;
    u16 of[SLOTS];    /* slot -> rec + 1 */
    Rec r[SLOTS];
    View v[VIEWS];
    s32 state, draw, level, mode, sources;
    float path;
    struct { Gfx* cmd; float x, y, period; } scroll[8];
    struct { Gfx *first, *end; float x, y, roll; int n, y0, y1; } stars[2];
    struct { Vtx *now, *before; int n; } verts[10];
    int scrolls, fields, meshes;
} Frame;

static Frame sF[2] SAVESTATE_EXCLUDE; /* pool 0 and 1 take turns, so the frame before is still whole */
static u32 sFrame SAVESTATE_EXCLUDE = 1;
static u64 sKey SAVESTATE_EXCLUDE;
static int sView SAVESTATE_EXCLUDE, sAxis SAVESTATE_EXCLUDE;
static float sPeriod SAVESTATE_EXCLUDE;
static Matrix* sViewAt SAVESTATE_EXCLUDE;
/* How often something was made at an address: another thing there later is not the same one. By the address itself, each with a place of
 * its own: when two things shared a counter, a shot fired took the picture halfway from whatever it shared it with. */
#define LIVES 2048 /* a power of two */
static struct { u32 who, born; u8 life; } sLife[LIVES] SAVESTATE_EXCLUDE; /* born: the frame it was made in */
static int sLives SAVESTATE_EXCLUDE;
unsigned gBetweenCount[4] SAVESTATE_EXCLUDE; /* the log: matrices halfway, new ones, too far apart; cuts */

static inline int pool_now(void) { return gGfxPool == &gGfxPools[1]; }
static int life_at(u32 who) { /* its place, or a free one */
    u32 h = ((who >> 2) * 2654435761u) >> 21;
    while (sLife[h].who != 0 && sLife[h].who != who) h = (h + 1) & (LIVES - 1);
    return (int) h;
}
static inline u32 life_of(u32 who) { return who > 0xFFFF ? sLife[life_at(who)].life : 0; }

void between_frame(void) {
    Frame* f = &sF[pool_now()];
    f->frame = ++sFrame;
    f->n = f->views = f->scrolls = f->fields = f->meshes = f->sources = 0;
    memset(f->of, 0, sizeof(f->of));
    f->state = -1;
    sKey = 0; sView = 0; sViewAt = NULL; sPeriod = 0.0f;
}
void between_reset(void) {
    sF[0].frame = sF[1].frame = 0;
    sFrame += 2;
}
void between_born(const void* who) {
    static u8 sNo SAVESTATE_EXCLUDE;
    const u32 w = (u32) (uintptr_t) who;
    int h = life_at(w);
    if (sLife[h].who == 0) {
        if (sLives >= LIVES * 3 / 4) { memset(sLife, 0, sizeof(sLife)); sLives = 0; h = life_at(w); } /* (everything is new for one frame) */
        sLives++; sLife[h].who = w; sLife[h].life = sNo++;
    }
    sLife[h].life++; sLife[h].born = sFrame;
}

void between_is(int kind, uintptr_t who) {
    sKey = kind == BTW_NONE ? 0
         : KEY(kind) | ((u64) (gPlayerNum & 3) << 40) | ((u64) (gReflectY < 0) << 42) |
               ((u64) life_of((u32) who) << 48) | (u32) who;
}
void between_period(int axis, float length) { sAxis = axis; sPeriod = length; }

void between_note(const Gfx* cmd) {
    Frame* f = &sF[pool_now()];
    const int s = (int) (gGfxMtx - gGfxPool->mtx);
    Rec* r;
    if (s < 0 || s >= SLOTS || f->n >= SLOTS) return;
    r = &f->r[f->n];
    r->key = sKey; r->cmd = cmd; r->slot = (u16) s;
    r->view = (s8) sView;
    r->axis = (s8) sAxis; r->period = sPeriod; sPeriod = 0.0f;
    f->of[s] = (u16) ++f->n;
}

void between_view(const void* mtx, float x, float y, float z) {
    const Matrix* m = (const Matrix*) mtx;
    Frame* f = &sF[pool_now()];
    View* v;
    int i, j;
    if (m != gGfxMatrix || f->views >= VIEWS) return;
    v = &f->v[f->views++];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) v->r[i][j] = m->m[i][j];
    v->eye[0] = x; v->eye[1] = y; v->eye[2] = z;
    sView = f->views; sViewAt = gGfxMatrix;
}
void between_popped(const void* stack) {
    if (stack == (const void*) &gGfxMatrix && gGfxMatrix < sViewAt) { sView = 0; sViewAt = NULL; }
}
void between_scroll(Gfx* cmd, float x, float y, float period) {
    Frame* f = &sF[pool_now()];
    if (f->scrolls >= (int) ARRAY_COUNT(f->scroll)) return;
    f->scroll[f->scrolls].cmd = cmd; f->scroll[f->scrolls].x = x; f->scroll[f->scrolls].y = y;
    f->scroll[f->scrolls++].period = period;
}
void between_stars(Gfx* first, Gfx* end, int n, int y0, int y1) {
    Frame* f = &sF[pool_now()];
    if (f->fields >= (int) ARRAY_COUNT(f->stars) || first == end) return;
    f->stars[f->fields].first = first; f->stars[f->fields].end = end; f->stars[f->fields].n = n;
    f->stars[f->fields].x = gStarfieldX; f->stars[f->fields].y = gStarfieldY; f->stars[f->fields].roll = gStarfieldRoll;
    f->stars[f->fields].y0 = y0; f->stars[f->fields++].y1 = y1;
}
void between_vertices(Vtx* now, Vtx* before, int n) {
    Frame* f = &sF[pool_now()];
    if (f->meshes >= (int) ARRAY_COUNT(f->verts)) return;
    f->verts[f->meshes].now = now; f->verts[f->meshes].before = before; f->verts[f->meshes++].n = n;
}

/* ---------------------------------------------------------------- the picture */
static int sOn SAVESTATE_EXCLUDE;
static Frame *sC SAVESTATE_EXCLUDE, *sO SAVESTATE_EXCLUDE; /* the newer frame and the older */
static struct {
    int cut;
    float to[3][3], by[3];     /* the older frame's camera space into the newer's, for a thing that stands still */
    float half[3][3], hby[3];  /* the newer frame's into the camera halfway */
    float slide[3];            /* ... and what a still thing slides in half a frame on rails */
} sV[VIEWS] SAVESTATE_EXCLUDE;

static void mtx_get(Mat d, const Mtx* m) {
    const int32_t* a = (const int32_t*) m;
    int i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j += 2) {
            const int32_t hi = a[i * 2 + j / 2];
            const uint32_t lo = (uint32_t) a[8 + i * 2 + j / 2];
            d[i][j] = (int32_t) (((uint32_t) hi & 0xffff0000u) | (lo >> 16)) / 65536.0f;
            d[i][j + 1] = (int32_t) (((uint32_t) hi << 16) | (lo & 0xffff)) / 65536.0f;
        }
    }
}
static void mul3(float d[3][3], float a[3][3], float b[3][3]) {
    int i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) d[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
}
static int inv3(float d[3][3], float m[3][3]) {
    const float c0 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c1 = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                c2 = m[1][0] * m[2][1] - m[1][1] * m[2][0], det = m[0][0] * c0 + m[0][1] * c1 + m[0][2] * c2;
    float k;
    if (!(fabsf(det) > 1e-9f)) return 0;
    k = 1.0f / det;
    d[0][0] = c0 * k; d[1][0] = c1 * k; d[2][0] = c2 * k;
    d[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k;
    d[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k;
    d[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k;
    d[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k;
    d[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k;
    d[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k;
    return 1;
}
static void vec3(float d[3], const float v[3], float m[3][3]) {
    int j;
    for (j = 0; j < 3; j++) d[j] = v[0] * m[0][j] + v[1] * m[1][j] + v[2] * m[2][j];
}

/* Three axes halfway: each averaged, at the length between the two. A turn of more than 60 degrees, or a size more than
 * twice the other: the newer's (returns 0). */
static int turn(float d[][4], float a[][4], float b[][4]) {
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
        d[i][3] = 0.0f;
    }
    d[3][3] = 1.0f;
    return !whole;
}

#define CUT_TURN 25.0f    /* a camera that turned by more degrees than this in a frame, and by half more than in the frame before, was cut */
#define CUT_WHOLE 55.0f   /* ... and by more than this in any case */
#define CUT_JUMP 70.0f    /* ... or that moved further than this, and by more than it had in the frame before by half */

static int sLog SAVESTATE_EXCLUDE = -1; /* SF64_BTWLOG=1 (tests): every cut, and every matrix that moved far */
static int log_on(void) {
    if (sLog < 0) { const char* e = getenv("SF64_BTWLOG"); sLog = e != NULL ? atoi(e) : 0; }
    return sLog;
}

/* the cameras of the two frames: 0, none can be halfway */
static int views(void) {
    static float sMoved[VIEWS] SAVESTATE_EXCLUDE, sTurned[VIEWS] SAVESTATE_EXCLUDE;
    static u32 sMovedAt SAVESTATE_EXCLUDE;
    const float slid = sC->path - sO->path;
    int k, i, j, any = 0;
    for (k = 0; k < sC->views; k++) {
        View *a = &sO->v[k], *b = &sC->v[k];
        float inv[3][3], h[4][4], ra[4][4], rb[4][4], h3[3][3], e[3], d2 = 0.0f, dot, la = 0.0f, lb = 0.0f, d, was, by, turned;
        memset(&sV[k], 0, sizeof(sV[k]));
        for (i = 0; i < 3; i++) { e[i] = b->eye[i] - a->eye[i]; d2 += e[i] * e[i]; }
        dot = a->r[0][2] * b->r[0][2] + a->r[1][2] * b->r[1][2] + a->r[2][2] * b->r[2][2];
        for (i = 0; i < 3; i++) { la += a->r[i][2] * a->r[i][2]; lb += b->r[i][2] * b->r[i][2]; }
        d = sqrtf(d2);
        was = sMovedAt == sFrame - 1 ? sMoved[k] : 0.0f;
        dot = la * lb > 0.0f ? dot / sqrtf(la * lb) : 1.0f;
        by = dot >= 1.0f ? 0.0f : dot <= 0.0f ? 90.0f : acosf(dot) * (180.0f / (float) M_PI);
        turned = sMovedAt == sFrame - 1 ? sTurned[k] : 0.0f;
        sMoved[k] = d;
        sTurned[k] = by;
        sV[k].cut = by > CUT_WHOLE || (by > CUT_TURN && by > 1.5f * turned + 5.0f) || (d > CUT_JUMP && d > 1.5f * was + CUT_JUMP);
        if (log_on() && (sV[k].cut || sLog > 2)) port_log("btw: frame %u view %d: moved %.1f (before %.1f) turned %.1f (%.1f)%s\n", (unsigned) gSysFrameCount, k, d, was, by, turned, sV[k].cut ? " CUT" : "");
        if (sV[k].cut) { sMoved[k] = d < 600.0f ? d : 0.0f; gBetweenCount[3]++; continue; }
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) { ra[i][j] = a->r[i][j]; rb[i][j] = b->r[i][j]; }
        turn(h, ra, rb);
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) h3[i][j] = h[i][j];
        if (!inv3(inv, a->r)) { sV[k].cut = 1; continue; }
        mul3(sV[k].to, inv, b->r);
        for (i = 0; i < 3; i++) e[i] = a->eye[i] - b->eye[i];
        vec3(sV[k].by, e, b->r);
        if (!inv3(inv, b->r)) { sV[k].cut = 1; continue; }
        mul3(sV[k].half, inv, h3);
        for (i = 0; i < 3; i++) e[i] = 0.5f * (b->eye[i] - a->eye[i]);
        vec3(sV[k].hby, e, h3);
        if (fabsf(slid) < 600.0f) {
            e[0] = e[1] = 0.0f; e[2] = -0.5f * slid;
            vec3(sV[k].slide, e, h3);
        }
        any = 1;
    }
    sMovedAt = sFrame;
    return any;
}

int between_ready(void) {
    const int c = pool_now();
    sC = &sF[c]; sO = &sF[c ^ 1];
    sC->state = gGameState; sC->draw = gDrawMode; sC->level = gCurrentLevel; sC->mode = gLevelMode;
    sC->path = gPathProgress;
    if (sC->frame != sFrame || sO->frame != sFrame - 1) return 0;
    if (gVIsPerFrame != 2 || gPlayState == PLAY_PAUSE || gGameState == GSTATE_MENU) return 0; /* (the main menu is mostly flat cards) */
    if (sO->state != sC->state || sO->draw != sC->draw || sO->level != sC->level || sO->mode != sC->mode) return 0;
    if (sC->views == 0 || sC->views != sO->views) return 0;
    return views();
}

/* The first model or vertices after a matrix in its list. The list with the drawing mode that comes before it says nothing. */
static uintptr_t source(const Gfx* g) {
    int i;
    for (i = 0; i < 40; i++) {
        const u32 op = (u32) g[1 + i].words.w0 >> 24;
        const uintptr_t w1 = (uintptr_t) g[1 + i].words.w1;
        if (op == (u8) G_DL) {
            if (w1 >= (uintptr_t) gRcpSetupDLs && w1 < (uintptr_t) gRcpSetupDLs + sizeof(gRcpSetupDLs)) continue;
            return w1;
        }
        if (op == (u8) G_VTX) return w1;
        if (op == (u8) G_MTX || op == (u8) G_ENDDL) break;
    }
    return 0;
}
static void sources(Frame* f) {
    int i;
    if (f->sources) return;
    f->sources = 1;
    for (i = 0; i < f->n; i++) f->r[i].src = KEY_KIND(f->r[i].key) == BTW_PROJECTION ? 0 : source(f->r[i].cmd);
}

/* names -> the older frame's matrices, in order */
static struct { u64 key; uintptr_t src; u16 used, first, last, old, now; } sT[TABLE] SAVESTATE_EXCLUDE;
#define SRC_LEFT ((uintptr_t) 1) /* a thing's matrices whose model has no partner */
static int name(u64 key, uintptr_t src) {
    u32 h = ((u32) key * 2654435761u) ^ ((u32) (key >> 32) * 40503u * 65537u) ^ ((u32) (src >> 3) * 3266489917u);
    h ^= h >> 15;
    for (h &= TABLE - 1; sT[h].used; h = (h + 1) & (TABLE - 1)) if (sT[h].key == key && sT[h].src == src) return (int) h;
    sT[h].used = 1; sT[h].key = key; sT[h].src = src; sT[h].first = sT[h].last = NOBODY; sT[h].old = sT[h].now = 0;
    return (int) h;
}
static void append(int t, int i) {
    sO->r[i].next = NOBODY;
    if (sT[t].last == NOBODY) sT[t].first = (u16) i; else sO->r[sT[t].last].next = (u16) i;
    sT[t].last = (u16) i;
    sT[t].old++;
}
static u64 kin(u64 key) { return key & (((u64) 0xFF << 48) | ((u64) 3 << 40) | 0xFFFFFFFFu); } /* all of a player's kinds */

/* A thing that draws the same model several times (a boss's lights) and draws another number of them in this frame: which
 * is which goes by the nearest. */
#define FEW 16
static void nearest(int t, const u16* at, int from, u8* taken) {
    float now[FEW][3], old[FEW][3];
    u16 ni[FEW], oi[FEW];
    int nn = 0, on = 0, i, j, k;
    Mat m;
    for (i = from; i < sC->n && nn < FEW; i++) {
        if (at[i] != t || KEY_KIND(sC->r[i].key) == BTW_ALONE) continue;
        mtx_get(m, &gGfxPools[sC - sF].mtx[sC->r[i].slot]);
        for (j = 0; j < 3; j++) now[nn][j] = m[3][j];
        ni[nn++] = (u16) i;
    }
    for (i = sT[t].first; i != NOBODY && on < FEW; i = sO->r[i].next) {
        const int v = sO->r[i].view - 1;
        mtx_get(m, &gGfxPools[sO - sF].mtx[sO->r[i].slot]);
        if (v >= 0 && !sV[v].cut) { /* as the newer camera would have seen it */
            vec3(old[on], m[3], sV[v].to);
            for (j = 0; j < 3; j++) old[on][j] += sV[v].by[j];
        } else {
            for (j = 0; j < 3; j++) old[on][j] = m[3][j];
        }
        oi[on++] = (u16) i;
    }
    for (k = nn < on ? nn : on; k > 0; k--) {
        float least = 1e30f;
        int a = -1, b = -1;
        for (i = 0; i < nn; i++) {
            if (ni[i] == NOBODY) continue;
            for (j = 0; j < on; j++) {
                const float x = now[i][0] - old[j][0], y = now[i][1] - old[j][1], z = now[i][2] - old[j][2], d2 = x * x + y * y + z * z;
                if (oi[j] != NOBODY && d2 < least) { least = d2; a = i; b = j; }
            }
        }
        if (a < 0) break;
        sC->r[ni[a]].pair = (s16) oi[b];
        taken[oi[b]] = 1;
        ni[a] = oi[b] = NOBODY;
    }
    sT[t].first = NOBODY;
}

static void pairs(void) {
    static u8 taken[SLOTS] SAVESTATE_EXCLUDE;
    static u16 at[SLOTS] SAVESTATE_EXCLUDE;
    int i, t;
    memset(sT, 0, sizeof(sT));
    memset(taken, 0, sizeof(taken));
    sources(sO); sources(sC);
    for (i = 0; i < sO->n; i++)
        if (KEY_KIND(sO->r[i].key) != BTW_ALONE) append(name(sO->r[i].key, sO->r[i].src), i);
    for (i = 0; i < sC->n; i++) {
        sC->r[i].pair = -1;
        if (KEY_KIND(sC->r[i].key) != BTW_ALONE) sT[at[i] = (u16) name(sC->r[i].key, sC->r[i].src)].now++;
    }
    for (i = 0; i < sC->n; i++) { /* the same model of the same thing */
        if (KEY_KIND(sC->r[i].key) == BTW_ALONE) continue;
        t = at[i];
        if (sT[t].first == NOBODY || (sC->r[i].key == 0 && (sT[t].old != sT[t].now || sC->r[i].src == 0))) continue;
        if (sT[t].old != sT[t].now && sT[t].old <= FEW && sT[t].now <= FEW && KEY_KIND(sC->r[i].key) < BTW_BACKDROP) { nearest(t, at, i, taken); continue; }
        sC->r[i].pair = (s16) sT[t].first;
        taken[sT[t].first] = 1;
        sT[t].first = sO->r[sT[t].first].next;
    }
    for (i = 0; i < sO->n; i++) /* what is left of a thing (an explosion's next image): in order, if it is as many */
        if (!taken[i] && sO->r[i].key != 0 && KEY_KIND(sO->r[i].key) != BTW_ALONE) append(name(sO->r[i].key, SRC_LEFT), i);
    for (i = 0; i < sC->n; i++)
        if (sC->r[i].pair < 0 && sC->r[i].key != 0 && KEY_KIND(sC->r[i].key) != BTW_ALONE) sT[at[i] = (u16) name(sC->r[i].key, SRC_LEFT)].now++;
    for (i = 0; i < sC->n; i++) {
        if (sC->r[i].pair >= 0 || sC->r[i].key == 0 || KEY_KIND(sC->r[i].key) == BTW_ALONE) continue;
        t = at[i];
        if (sT[t].old != sT[t].now || sT[t].first == NOBODY) continue;
        sC->r[i].pair = (s16) sT[t].first;
        sT[t].first = sO->r[sT[t].first].next;
    }
}

/* the part of the same thing nearest to a new one, of those that have a partner */
static const Rec* nearest_part(const Rec* r, Mat b) {
    const u64 k = kin(r->key);
    const Rec* best = NULL;
    float least = 1e30f;
    int i, j;
    for (i = 0; i < sC->n; i++) {
        const Rec* q = &sC->r[i];
        Mat m;
        float d2 = 0.0f;
        if (q->pair < 0 || q == r || q->view != r->view || kin(q->key) != k || KEY_KIND(q->key) == BTW_ALONE) continue;
        mtx_get(m, &gGfxPools[sC - sF].mtx[q->slot]);
        for (j = 0; j < 3; j++) d2 += (m[3][j] - b[3][j]) * (m[3][j] - b[3][j]);
        if (d2 < least) { least = d2; best = q; }
    }
    return best;
}

static struct { Gfx* at; Gfx was; } sPatch[16] SAVESTATE_EXCLUDE;
static int sPatches SAVESTATE_EXCLUDE;
static Vtx sVtxWas[640] SAVESTATE_EXCLUDE;
static Gfx sStarDL[2 * (1000 * 3 + 1)] SAVESTATE_EXCLUDE;

static float around(float a, float b, float period) { /* b, and halfway back to a on a circle */
    float d = a - b;
    d -= period * floorf(d / period + 0.5f);
    return b + 0.5f * d;
}
static void patch(Gfx* at) {
    sPatch[sPatches].at = at;
    sPatch[sPatches++].was = *at;
}
static void stars(int k) {
    const int n = sC->stars[k].n < 1000 ? sC->stars[k].n : 1000;
    Gfx *g = &sStarDL[k * (1000 * 3 + 1)], *const list = g;
    const float x = around(sO->stars[k].x, sC->stars[k].x, 480.0f), y = around(sO->stars[k].y, sC->stars[k].y, 360.0f),
                roll = around(sO->stars[k].roll, sC->stars[k].roll, 2.0f * (float) M_PI), co = __cosf(roll), si = __sinf(roll);
    int i;
    for (i = 0; i < n; i++) { /* as Background_DrawStarfield */
        float bx = gStarOffsetsX[i] + x, by = gStarOffsetsY[i] + y;
        s16 vx, vy;
        if (bx >= 1.25f * SCREEN_WIDTH) bx -= 1.5f * SCREEN_WIDTH;
        if (by >= 1.25f * SCREEN_HEIGHT) by -= 1.5f * SCREEN_HEIGHT;
        bx -= SCREEN_WIDTH / 2.0f; by -= SCREEN_HEIGHT / 2.0f;
        vx = (s16) (co * bx + si * by + SCREEN_WIDTH / 2.0f);
        vy = (s16) (-si * bx + co * by + SCREEN_HEIGHT / 2.0f);
        if (vx >= 0 && vx < SCREEN_WIDTH && vy > sC->stars[k].y0 && vy < sC->stars[k].y1) {
            gDPPipeSync(g++);
            gDPSetFillColor(g++, gStarFillColors[i]);
            gDPFillRectangle(g++, vx, vy, vx, vy);
        }
    }
    gSPBranchList(g++, sC->stars[k].end);
    patch(sC->stars[k].first);
    gSPBranchList(sC->stars[k].first, list);
}

void between_begin(void) {
    int i, j, k, used = 0;
    pairs();
    sOn = 1;
    sPatches = 0;
    if (sC->scrolls == sO->scrolls) {
        for (i = 0; i < sC->scrolls; i++) {
            const float p = sC->scroll[i].period;
            const int x = (int) floorf(around(sO->scroll[i].x, sC->scroll[i].x, p)), y = (int) floorf(around(sO->scroll[i].y, sC->scroll[i].y, p));
            patch(sC->scroll[i].cmd);
            gDPSetTileSize(sC->scroll[i].cmd, G_TX_RENDERTILE, x, y, 31 << G_TEXTURE_IMAGE_FRAC, 31 << G_TEXTURE_IMAGE_FRAC);
        }
    }
    if (sC->fields == sO->fields) {
        for (i = 0; i < sC->fields; i++) if (sC->stars[i].n == sO->stars[i].n) stars(i);
    }
    for (k = 0; k < sC->meshes; k++) {
        Vtx *v = sC->verts[k].now, *const o = sC->verts[k].before;
        const int n = sC->verts[k].n;
        if (used + n > (int) ARRAY_COUNT(sVtxWas)) { sC->verts[k].n = 0; continue; }
        memcpy(&sVtxWas[used], v, (size_t) n * sizeof(Vtx));
        used += n;
        for (i = 0; i < sO->meshes; i++) if (sO->verts[i].now == o && sO->verts[i].n == n) break;
        if (i == sO->meshes) continue;
        for (i = 0; i < n; i++, v++) {
            for (j = 0; j < 3; j++) {
                v->n.ob[j] = (s16) ((v->n.ob[j] + o[i].n.ob[j]) >> 1);
                v->n.n[j] = (s8) ((v->n.n[j] + o[i].n.n[j]) >> 1);
            }
        }
    }
}
void between_end(void) {
    int k, used = 0;
    while (sPatches > 0) { sPatches--; *sPatch[sPatches].at = sPatch[sPatches].was; }
    for (k = 0; k < sC->meshes; k++) {
        memcpy(sC->verts[k].now, &sVtxWas[used], (size_t) sC->verts[k].n * sizeof(Vtx));
        used += sC->verts[k].n;
    }
    sOn = 0;
}

/* a still thing, seen by the camera halfway (out may be b) */
static void still(float out[4][4], float b[4][4], const Rec* r) {
    const int k = r->view - 1, kind = KEY_KIND(r->key);
    Mat t;
    int i, j;
    for (i = 0; i < 4; i++) vec3(t[i], b[i], sV[k].half);
    for (j = 0; j < 3; j++) t[3][j] += sV[k].hby[j] + (kind != BTW_GROUND && kind != BTW_LAND ? sV[k].slide[j] : 0.0f);
    for (i = 0; i < 4; i++) t[i][3] = i == 3 ? 1.0f : 0.0f;
    memcpy(out, t, sizeof(t));
}

/* the matrix halfway of one that has a partner; 0: they are too far apart */
static int halfway(float out[4][4], const Rec* r, const Rec* o) {
    const int kind = KEY_KIND(r->key);
    float far = r->key == 0 ? 200.0f : 800.0f;
    float d2 = 0.0f, w2 = 0.0f;
    Mat a, b;
    int i, j;
    mtx_get(a, &gGfxPools[sO - sF].mtx[o->slot]);
    mtx_get(b, &gGfxPools[sC - sF].mtx[r->slot]);
    if (kind == BTW_NONE && r->view != o->view) return 0;
    if (kind == BTW_PROJECTION) {
        if (a[3][3] != b[3][3] || a[2][3] != b[2][3] || fabsf(a[0][0] - b[0][0]) > 0.5f * fabsf(b[0][0])) return 0;
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) out[i][j] = 0.5f * (a[i][j] + b[i][j]);
        return 1;
    }
    /* a thing that passes the camera, or a shot that starts behind it: halfway it would fill the picture, as in neither of the
     * two frames (what stands still loses nothing: it is where still() has it) */
    if (r->view != 0 && kind != BTW_NONE && kind != BTW_GROUND && (a[3][2] > -15.0f) != (b[3][2] > -15.0f)) return 0;
    if (r->period != 0.0f) {
        /* a row of pieces that starts over: the older place along each axis, the row's a whole number of pieces off */
        float at[3];
        const int same = turn(out, a, b);
        for (i = 0; i < 3; i++) {
            const float la = a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2], lb = b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2];
            float pa = (a[3][0] * a[i][0] + a[3][1] * a[i][1] + a[3][2] * a[i][2]) / la;
            const float pb = (b[3][0] * b[i][0] + b[3][1] * b[i][1] + b[3][2] * b[i][2]) / lb;
            if (!(la > 1e-9f && lb > 1e-9f)) return 0;
            if (i == r->axis) pa += r->period * floorf((pb - pa) / r->period + 0.5f);
            at[i] = same ? 0.5f * (pa + pb) : pb;
        }
        for (j = 0; j < 3; j++) out[3][j] = at[0] * out[0][j] + at[1] * out[1][j] + at[2] * out[2][j];
        return 1;
    } else {
        if (kind == BTW_RETICLE) far = 2400.0f; /* (the far one is 2400 away) */
        if (kind == BTW_MARK) far = 100.0f + 0.12f * fabsf(b[3][2]); /* (another target) */
        for (j = 0; j < 3; j++) d2 += (a[3][j] - b[3][j]) * (a[3][j] - b[3][j]);
        if (kind == BTW_BACKDROP && d2 > 200.0f * 200.0f) return 0; /* (a sky with one thing in it, that comes in again on the other side) */
        if (d2 > far * far) {
            if (r->view != 0 && r->view == o->view) { /* as the newer camera would have seen it */
                float w[3];
                vec3(w, a[3], sV[r->view - 1].to);
                for (j = 0; j < 3; j++) { w[j] += sV[r->view - 1].by[j] - b[3][j]; w2 += w[j] * w[j]; }
            } else {
                w2 = d2;
            }
            if (w2 > far * far) {
                if (log_on()) port_log("btw: frame %u kind %d who %X src %X: %.0f apart (%.0f)\n", (unsigned) gSysFrameCount, kind, (unsigned) (u32) r->key, (unsigned) r->src, sqrtf(w2), sqrtf(d2));
                return 0;
            }
        }
        if (sLog > 1 && d2 > 150.0f * 150.0f && kind != 0) port_log("btw: frame %u kind %d who %X src %X: moved %.0f\n", (unsigned) gSysFrameCount, kind, (unsigned) (u32) r->key, (unsigned) r->src, sqrtf(d2));
    }
    if (!turn(out, a, b) && r->view != 0 && kind != BTW_MARK) /* turned too far (a camera that rolls, too): as the camera halfway sees the newer's */
        for (i = 0; i < 3; i++) vec3(out[i], b[i], sV[r->view - 1].half);
    for (j = 0; j < 3; j++) out[3][j] = 0.5f * (a[3][j] + b[3][j]);
    return 1;
}

int between_matrix(const void* addr, float out[4][4]) {
    const Mtx* m = (const Mtx*) addr;
    const Rec* r;
    int s;
    if (!sOn || m < gGfxPools[sC - sF].mtx || m >= gGfxPools[sC - sF].mtx + SLOTS) return 0;
    s = sC->of[m - gGfxPools[sC - sF].mtx];
    if (s == 0) return 0;
    r = &sC->r[s - 1];
    if (r->view != 0 && sV[r->view - 1].cut) return 0;
    if (r->view != 0 && (KEY_KIND(r->key) == BTW_ACTOR || KEY_KIND(r->key) == BTW_EFFECT || KEY_KIND(r->key) == BTW_SHOT)) {
        /* smoke, a shot or an enemy at the camera, or behind it, in one of the frames: where the newer has it. Halfway it would fill the picture. */
        Mat a, b;
        mtx_get(b, m);
        if (r->pair >= 0) mtx_get(a, &gGfxPools[sO - sF].mtx[sO->r[r->pair].slot]);
        else still(a, b, r);
        if (a[3][2] > -45.0f || b[3][2] > -45.0f) return 0;
    }
    if (r->pair >= 0 && KEY_KIND(r->key) != BTW_LAND) {
        if (halfway(out, r, &sO->r[r->pair])) { gBetweenCount[0]++; return 1; }
        gBetweenCount[2]++;
    } else if (r->view != 0) {
        gBetweenCount[1]++;
    }
    if ((u32) r->key >= 0x10000 && KEY_KIND(r->key) != BTW_ALONE) { /* a new part of a thing goes along with the thing */
        const Rec* q;
        Mat b, h, m1;
        mtx_get(m1, m);
        q = nearest_part(r, m1);
        if (q != NULL) {
            float i3[3][3], b3[3][3], h3[3][3], d3[3][3];
            int i, j;
            mtx_get(b, &gGfxPools[sC - sF].mtx[q->slot]);
            for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) b3[i][j] = b[i][j];
            if (halfway(h, q, &sO->r[q->pair]) && inv3(i3, b3)) {
                for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) h3[i][j] = h[i][j];
                mul3(d3, i3, h3);
                for (j = 0; j < 3; j++) m1[3][j] -= b[3][j];
                for (i = 0; i < 4; i++) { vec3(out[i], m1[i], d3); out[i][3] = i == 3 ? 1.0f : 0.0f; }
                for (j = 0; j < 3; j++) out[3][j] += h[3][j];
                return 1;
            }
        }
    }
    if (r->view != 0) {
        Mat b;
        mtx_get(b, m);
        still(out, b, r);
        return 1;
    }
    return 0;
}
#endif
