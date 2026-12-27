/* between.h: the picture halfway between two frames. */
#if defined(TARGET_HANDHELD) && !defined(TARGET_PSP)
#include <ultra64.h>
#include <mk64.h>
#include <macros.h>
#include <common_structs.h>
#include <defines.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "main.h"
#include "objects.h"
#include "code_800029B0.h"
#include "between.h"
#include "../port.h"
#include "../sdl/savestate.h"

extern Object gObjectList[];

typedef float Mat[4][4];

#define SLOTS ((int) (offsetof(struct GfxPool, gfxPool) / sizeof(Mtx)))
#define SLOT_LOOKAT ((int) (offsetof(struct GfxPool, mtxLookAt) / sizeof(Mtx)))
#define SLOT_PERSP ((int) (offsetof(struct GfxPool, mtxPersp) / sizeof(Mtx)))
#define SLOT_SHADOW ((int) (offsetof(struct GfxPool, mtxShadow) / sizeof(Mtx)))
#define SLOT_EFFECT ((int) (offsetof(struct GfxPool, mtxEffect) / sizeof(Mtx))) /* mtxShadow and mtxKart end here: a slot a kart */
#define HASH 4096
#define KEY_KIND(k) ((k) >> 27)

u32 gBetweenKey SAVESTATE_EXCLUDE, gBetweenN SAVESTATE_EXCLUDE;

/* what each frame's pool holds (pool 0 and 1 take turns, so the frame before is still whole) */
static struct {
    u32 frame;             /* sFrame when it was filled */
    u32 key[SLOTS];        /* whose; 0: nobody's */
    u32 at[SLOTS];         /* the frame it was written in */
    u16 hash[HASH];        /* key -> slot + 1 */
    void* sky;
    s32 row;
} sP[2] SAVESTATE_EXCLUDE;
static u32 sFrame SAVESTATE_EXCLUDE = 1;
static u32 sLimbKey SAVESTATE_EXCLUDE, sNext SAVESTATE_EXCLUDE;
static struct { u32 frame, n; } sObj[OBJECT_LIST_SIZE] SAVESTATE_EXCLUDE;
static struct { s16 timer; u16 life; } sPart[8][4][10] SAVESTATE_EXCLUDE;
unsigned gBetweenCount[4] SAVESTATE_EXCLUDE; /* the log: matrices halfway, as they are (no partner), too far apart; cuts */

static inline u32 hash_of(u32 k) { return (k * 2654435761u) >> 20; }
static inline int pool_now(void) { return gGfxPool == &gGfxPools[1]; }

void between_frame(void) {
    const int p = pool_now();
    sFrame++;
    sP[p].frame = sFrame;
    memset(sP[p].hash, 0, sizeof(sP[p].hash));
    sP[p].sky = NULL;
    gBetweenKey = 0; sLimbKey = 0; sNext = 0;
}

void between_reset(void) {
    sP[0].frame = sP[1].frame = 0;
    sFrame += 2;
}

static void note(const void* mtx, u32 key) {
    const int p = pool_now();
    const int s = (int) ((const Mtx*) mtx - (const Mtx*) gGfxPool);
    u32 h;
    if (s < 0 || s >= SLOTS) return;
    if (s >= SLOT_SHADOW && s < SLOT_EFFECT) key = 0; /* found by its slot */
    sP[p].at[s] = sFrame;
    sP[p].key[s] = key;
    if (key == 0) return;
    for (h = hash_of(key); sP[p].hash[h] != 0; h = (h + 1) & (HASH - 1)) {
        if (sP[p].key[sP[p].hash[h] - 1] == key) return; /* (cannot happen: a name is used once a frame) */
    }
    sP[p].hash[h] = (u16) (s + 1);
}

/* the name of the next matrix of the thing named: one counts up, the 64th and later have none */
static u32 key_next(void) { return gBetweenKey != 0 && gBetweenN < 63 ? gBetweenKey | ++gBetweenN : 0; }

void between_note(const void* mtx) {
    const u32 key = gBetweenKey != 0 ? key_next() : sNext;
    sLimbKey = gBetweenKey != 0 ? 0 : sNext;
    sNext = 0;
    note(mtx, key);
}

static u32 object_key(int i) {
    if (sObj[i].frame != sFrame) { sObj[i].frame = sFrame; sObj[i].n = 0; }
    return sObj[i].n < 63 ? ((u32) BTW_OBJECT << 27) | ((u32) i << 16) | ++sObj[i].n : 0;
}

void between_note_limb(const void* mtx) {
    note(mtx, gBetweenKey != 0 ? key_next() : sLimbKey != 0 ? object_key((sLimbKey >> 16) & 0x7FF) : 0);
}

void between_pos(const void* pos) {
    const uintptr_t d = (uintptr_t) pos - (uintptr_t) gObjectList;
    sNext = d < (uintptr_t) OBJECT_LIST_SIZE * sizeof(Object) ? object_key((int) (d / sizeof(Object))) : 0;
}

void between_particle(s32 player, s32 pool, s32 i, s32 timer) {
    player &= 7; pool &= 3;
    if (i < 0 || i > 9) { BETWEEN_END(); return; }
    if (timer < sPart[player][pool][i].timer) sPart[player][pool][i].life++;
    sPart[player][pool][i].timer = (s16) timer;
    BETWEEN(BTW_PARTICLE, (player << 6) | (pool << 4) | i, sPart[player][pool][i].life);
}

void between_sky(void* skybox, s32 row) {
    const int p = pool_now();
    if (sP[p].sky != NULL) return; /* the first screen's */
    sP[p].sky = skybox; sP[p].row = row;
}

/* ---------------------------------------------------------------- the picture */
static int sOn SAVESTATE_EXCLUDE, sWorld SAVESTATE_EXCLUDE;
static int sCur SAVESTATE_EXCLUDE;       /* the newer frame's pool */
static Mat sView SAVESTATE_EXCLUDE;      /* the camera halfway */
static Mat sTo[2] SAVESTATE_EXCLUDE;     /* from the older and the newer frame's camera into it */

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
static inline const Mtx* slot(int pool, int s) { return (const Mtx*) &gGfxPools[pool] + s; }

/* rows' affine product and inverse (row vectors: v' = v * M; the last column is 0 0 0 1) */
static void aff_mul(Mat d, const Mat a, const Mat b) {
    int i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 3; j++) d[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (i == 3 ? b[3][j] : 0.0f);
        d[i][3] = i == 3 ? 1.0f : 0.0f;
    }
}
static int aff_inv(Mat d, const Mat m) {
    const float c0 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c1 = m[1][2] * m[2][0] - m[1][0] * m[2][2],
                c2 = m[1][0] * m[2][1] - m[1][1] * m[2][0], det = m[0][0] * c0 + m[0][1] * c1 + m[0][2] * c2;
    float k;
    int j;
    if (fabsf(det) < 1e-6f) return 0;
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
static void average(Mat d, const Mat a, const Mat b) {
    int i, j;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) d[i][j] = 0.5f * (a[i][j] + b[i][j]);
}

#define CUT_FAR 90.0f   /* a camera that moved further than this in a frame, or turned by more than 25 degrees, was cut */
#define CUT_TURN 0.906f
#define FAR 70.0f       /* nothing the race moves goes this far in a frame */

int between_ready(void) {
    const int c = pool_now(), o = c ^ 1;
    Mat v0, v1, inv;
    float d2 = 0.0f, dot = 0.0f;
    int j;
    if (sP[c].frame != sFrame || sP[o].frame != sFrame - 1) return 0;
    if (gActiveScreenMode != SCREEN_MODE_1P || (gGamestate != RACING && gGamestate != ENDING && gGamestate != CREDITS_SEQUENCE)) return 0;
    if (gIsGamePaused != 0) return 0;
    if (sP[c].at[SLOT_LOOKAT] != sFrame || sP[o].at[SLOT_LOOKAT] != sFrame - 1) return 0;
    mtx_get(v0, slot(o, SLOT_LOOKAT));
    mtx_get(v1, slot(c, SLOT_LOOKAT));
    average(sView, v0, v1);
    if (!aff_inv(inv, sView)) return 0;
    aff_mul(sTo[0], v0, inv);
    aff_mul(sTo[1], v1, inv);
    /* the older camera's place and direction, as the newer sees them */
    if (!aff_inv(inv, v0)) return 0;
    for (j = 0; j < 3; j++) {
        const float t = inv[3][0] * v1[0][j] + inv[3][1] * v1[1][j] + inv[3][2] * v1[2][j] + v1[3][j];
        d2 += t * t;
        dot += v0[j][2] * v1[j][2];
    }
    if (d2 > CUT_FAR * CUT_FAR || dot < CUT_TURN) { gBetweenCount[3]++; return 0; }
    return 1;
}

static void sky_row(int pool, int row) {
    Vtx* v = (Vtx*) sP[pool].sky;
    if (v != NULL) v[1].v.ob[1] = v[2].v.ob[1] = v[4].v.ob[1] = v[7].v.ob[1] = (s16) row;
}

void between_begin(void) {
    sCur = pool_now();
    sOn = 1; sWorld = 0;
    if (sP[sCur].sky == sP[sCur ^ 1].sky) sky_row(sCur, (sP[sCur].row + sP[sCur ^ 1].row) >> 1);
}
void between_end(void) {
    sky_row(sCur, sP[sCur].row);
    sOn = 0;
}

void between_projection(const void* addr, int load) {
    if (!sOn) return;
    if (load) sWorld = 0;
    if ((const Mtx*) addr == slot(sCur, SLOT_LOOKAT)) sWorld = 1;
}

/* a turn of more than 60 degrees, or a size that changed by more than half: the newer frame's */
static void turn(Mat d, const Mat a, const Mat b) {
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
}

int between_matrix(const void* addr, int load, int projection, float out[4][4]) {
    const int s = (int) ((const Mtx*) addr - (const Mtx*) &gGfxPools[sCur]), o = sCur ^ 1;
    int os = -1, j;
    u32 key;
    float d2 = 0.0f;
    Mat a, b;
    if (!sOn || (const char*) addr < (const char*) &gGfxPools[sCur] || s >= SLOTS) return 0;
    if (s == SLOT_LOOKAT) {
        if (!projection) sWorld = 1; /* (the podium has the camera here) */
        memcpy(out, sView, sizeof(sView));
        return 1;
    }
    if (projection) {
        if (s != SLOT_PERSP) return 0;
        mtx_get(a, slot(o, s)); mtx_get(b, slot(sCur, s)); /* (the zoom) */
        average(out, a, b);
        return 1;
    }
    if (sP[sCur].at[s] != sFrame) return 0;
    key = sP[sCur].key[s];
    if (s >= SLOT_SHADOW && s < SLOT_EFFECT) {
        if (sP[o].at[s] == sFrame - 1) os = s;
    } else if (key != 0) {
        u32 h;
        for (h = hash_of(key); sP[o].hash[h] != 0; h = (h + 1) & (HASH - 1)) {
            const int c = sP[o].hash[h] - 1;
            if (sP[o].key[c] == key) { os = c; break; }
        }
    } else {
        return 0;
    }
    if (os < 0) { gBetweenCount[1]++; return 0; }
    if (load && sWorld && memcmp(slot(o, os), slot(sCur, s), sizeof(Mtx)) == 0) return 0; /* stands still */
    mtx_get(a, slot(o, os));
    mtx_get(b, slot(sCur, s));
    if (KEY_KIND(key) == BTW_CLOUD) { /* on the screen: a place in the picture, that wraps around the sky */
        if (fabsf(a[3][0] - b[3][0]) > 40.0f || fabsf(a[3][1] - b[3][1]) > 40.0f) { gBetweenCount[2]++; return 0; }
        average(out, a, b);
        gBetweenCount[0]++;
        return 1;
    }
    if (!sWorld) return 0; /* the HUD: the newer frame's */
    if (load) { /* as each frame's camera saw it, seen by the camera halfway */
        Mat t;
        aff_mul(t, a, sTo[0]); memcpy(a, t, sizeof(t));
        aff_mul(t, b, sTo[1]); memcpy(b, t, sizeof(t));
    }
    for (j = 0; j < 3; j++) d2 += (a[3][j] - b[3][j]) * (a[3][j] - b[3][j]);
    if (d2 > FAR * FAR) { gBetweenCount[2]++; return 0; }
    turn(out, a, b);
    for (j = 0; j < 3; j++) out[3][j] = 0.5f * (a[3][j] + b[3][j]);
    gBetweenCount[0]++;
    return 1;
}
#endif
