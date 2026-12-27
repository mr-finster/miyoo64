/* The picture between two frames (between.h): what is where in a frame's display list, paired with the frame before's.
 *
 * The game keeps two sets of its lists, matrices and written vertices and uses them by turns. between_frame reads the main list
 * once it is built (only the commands the game wrote for this frame, not the models' own lists) and keeps a copy of each matrix,
 * the vertices it wrote itself and the textures' scroll, with whose it is: the scene's drawing goes through one sorted list of tasks
 * (model.c execute_render_tasks), each a function and the thing it draws, so that is the name. Pairs are the same thing's, drawn with
 * the same model, in order; or the nearest ones when it has another number of them now.
 * The camera is in the projection (view * perspective): halfway between the two of them, elementwise, each point is halfway in the
 * camera's space. A thing without a partner stays where the frame has it, and the camera halfway sees it there.
 * As the frame has them: everything flat (the status bar, menus, text, the curtains), pictures of an animation, colours.
 * Game side, but outside the save states (tools/port/gen_build.py DONTSAVE_OBJS). */
#include "common.h"
#include "camera.h"
#include "model.h"
#include "effects.h"
#include "game_modes.h"
#include "port.h"
#include "between.h"

char *getenv(const char *);
void *calloc(unsigned int, unsigned int);

extern s8 gBackroundWaveEnabled;
extern ModelLocalVertexCopyList *gCurrentModelLocalVtxBuffers;

int gBetweenOn;

#define LOCALS ARRAY_COUNT(*gCurrentModelLocalVtxBuffers)

#define LIST_MAX ARRAY_COUNT(((DisplayContext *) 0)->mainGfx)
#define RECS 1400
#define VTXS 6000
#define TASKS 400
#define SPRITES 400
#define NONE (-1)
enum { K_VIEW, K_MODEL, K_VERTS, K_TILE };

typedef struct {
    u32 owner, src;       /* whose, and what is drawn with it (a list, vertices or a texture) */
    const void *at;       /* the matrix, the vertices or the command */
    s16 next, pair, data; /* the next with the same name; its partner in the frame before; its matrix / first vertex */
    s16 sprite;           /* K_MODEL: the sprite's part (Notes.sprite) or NONE */
    u8 kind, cam, mul, n;
    u32 w0, w1;           /* K_TILE */
} Rec;
typedef struct { Matrix4f parent; const void *image; } Part;
typedef struct { Vec3f eye, at; u8 on; } View;
typedef struct {
    s32 ok, nrec, nmtx, nvtx;
    u32 frame;
    s32 scene;
    View view[ARRAY_COUNT(gCameras)];
    const void *bgRaster;
    s32 bgX, bgMaxX, bgMinX, bgMinY;
    s8 local[LOCALS]; /* which copy of its vertices each local model drew */
    Rec rec[RECS];
    Matrix4f mtx[RECS];
    Vtx vtx[VTXS];
    Part part[SPRITES];
} Frame;

/* what the game says while it builds the list */
static struct { u16 at; u32 owner, arg; } sTask[TASKS];
static struct { u16 at; } sPartAt[SPRITES];
static s32 sTasks, sParts;
static u32 sBorn[64];
static s32 sBorns;

static Frame *sNew, *sOld;
static s32 sOn = -1;

/* the halves, by address */
#define HASH 2048
static s16 sHead[HASH];
static struct { const void *at; s16 next, n; f32 m[4][4]; } *sHalf;
static s32 sHalves;
static Vtx *sHalfVtx;
static s32 sHalfVtxs;
static u32 hash_of(u32 a) { return (a * 2654435761u) >> 21; }

static s32 between_on(void) {
    if (sOn < 0) {
        const char *e = getenv("PM64_BETWEEN");
        sOn = !(e != nullptr && e[0] == '0');
        if (sOn) {
            sNew = calloc(1, sizeof(Frame));
            sOld = calloc(1, sizeof(Frame));
            sHalf = calloc(RECS, sizeof(*sHalf));
            sHalfVtx = calloc(VTXS, sizeof(Vtx));
            if (sNew == nullptr || sOld == nullptr || sHalf == nullptr || sHalfVtx == nullptr) sOn = 0;
        }
    }
    return sOn;
}

static s32 list_pos(void) { return gMainGfxPos - gDisplayContext->mainGfx; }

void between_task(const void *draw, const void *arg) {
    const s32 at = list_pos();
    if (sOn <= 0 || at < 0 || at >= LIST_MAX) return;
    if (sTasks > 0 && at < sTask[sTasks - 1].at) sTasks = sParts = 0; /* a list begun and not drawn */
    if (sTasks >= TASKS) return;
    sTask[sTasks].at = at;
    sTask[sTasks].arg = (u32) arg;
    sTask[sTasks++].owner = draw == nullptr ? 0 : ((u32) draw * 31u) ^ (u32) arg ^ ((u32) gCurrentCamID << 28);
}
void between_sprite(const void *parent, const void *image) {
    const s32 at = list_pos();
    if (sOn <= 0 || at < 0 || at >= LIST_MAX) return;
    if (sParts > 0 && at < sPartAt[sParts - 1].at) sTasks = sParts = 0;
    if (sParts >= SPRITES) return;
    sPartAt[sParts].at = at;
    __builtin_memcpy(sNew->part[sParts].parent, parent, sizeof(Matrix4f));
    sNew->part[sParts++].image = image;
}
void between_born(const void *arg) {
    if (sOn > 0 && arg != nullptr && sBorns < ARRAY_COUNT(sBorn)) sBorn[sBorns++] = (u32) arg;
}

/* ---------------------------------------------------------------- a frame's list */
static u32 sSeen[LIST_MAX / 32 + 1];

static void read_matrix(const Mtx *m, Matrix4f out) {
    const s32 *a = (const s32 *) m;
    s32 i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j += 2) {
            const u32 hi = a[i * 2 + j / 2], lo = a[8 + i * 2 + j / 2];
            out[i][j] = (s32) ((hi & 0xffff0000) | (lo >> 16)) / 65536.0f;
            out[i][j + 1] = (s32) ((hi << 16) | (lo & 0xffff)) / 65536.0f;
        }
    }
}

static s32 local_copy(const void *list, s32 *which) {
    s32 i, k;
    for (i = 0; i < LOCALS; i++) {
        const ModelLocalVertexCopy *c = (*gCurrentModelLocalVtxBuffers)[i];
        if (c == nullptr) continue;
        for (k = 0; k < 2; k++) if (c->gfxCopy[k] == list && list != nullptr) { *which = k; return i; }
    }
    return NONE;
}

static s32 allowed(void) { /* the scenes with a picture between: the field, battles, the story's scenes */
    switch (get_game_mode()) {
        case GAME_MODE_WORLD:
        case GAME_MODE_BATTLE:
        case GAME_MODE_INTRO:
        case GAME_MODE_DEMO:
            return true;
    }
    return false;
}

void between_frame(const void *list) {
    const Gfx *base = gDisplayContext->mainGfx, *cmd = base, *back[12];
    s32 depth = 0, cam = NONE, task = 0, part = 0, waiting = 0, i, budget = 20000;
    Frame *f;
    if (!between_on()) return;
    f = sNew;
    f->ok = false;
    f->nrec = f->nmtx = f->nvtx = 0;
    if (list != base) goto end;
    __builtin_memset(sSeen, 0, sizeof(sSeen));
    __builtin_memset(f->local, -1, sizeof(f->local));
    f->frame = port_frame;
    f->scene = get_game_mode() | gGameStatusPtr->areaID << 8 | gGameStatusPtr->mapID << 16;
    f->bgRaster = (gGameStatusPtr->backgroundFlags & BACKGROUND_FLAG_TEXTURE) && !gBackroundWaveEnabled ? gGameStatusPtr->backgroundRaster : nullptr;
    f->bgX = gGameStatusPtr->backgroundXOffset;
    f->bgMaxX = gGameStatusPtr->backgroundMaxX;
    f->bgMinX = gGameStatusPtr->backgroundMinX;
    f->bgMinY = gGameStatusPtr->backgroundMinY;
    for (i = 0; i < ARRAY_COUNT(gCameras); i++) {
        f->view[i].on = false;
        f->view[i].eye = gCameras[i].lookAt_eye;
        f->view[i].at = gCameras[i].lookAt_obj;
    }
    if (!allowed()) goto end;
    for (; budget > 0; budget--, cmd++) {
        const s32 at = cmd - base;
        const u32 w0 = cmd->words.w0, w1 = cmd->words.w1, op = w0 >> 24;
        u32 owner = 0, src = 0;
        s32 fresh;
        Rec *r;
        if (at < 0 || at >= LIST_MAX) goto end;
        fresh = !(sSeen[at >> 5] >> (at & 31) & 1); /* (the floor's reflection draws the same commands again) */
        if (op == G_ENDDL) {
            if (depth == 0) break;
            cmd = back[--depth];
            continue;
        }
        if (op == G_DL) {
            const Gfx *to = (const Gfx *) w1;
            if (to >= base && to < base + LIST_MAX) {
                if ((w0 >> 16 & 1) == 0) {
                    if (depth >= ARRAY_COUNT(back)) goto end;
                    back[depth++] = cmd;
                }
                cmd = to - 1;
                continue;
            }
            src = w1;
            if (fresh) {
                s32 k, c = local_copy(to, &k);
                if (c != NONE) { f->local[c] = k; src = 0x10 + c; }
            }
        } else if (op != G_MTX && op != G_VTX && op != G_SETTILESIZE && op != G_SETTIMG) {
            continue;
        }
        if (!fresh) {
            if (op == G_MTX && (w0 & G_MTX_PROJECTION)) goto view;
            continue;
        }
        sSeen[at >> 5] |= 1u << (at & 31);
        while (task < sTasks && sTask[task].at <= at) task++;
        if (task > 0) {
            owner = sTask[task - 1].owner;
            for (i = 0; i < sBorns; i++) if (sBorn[i] == sTask[task - 1].arg) owner += port_frame * 2654435761u; /* a new thing, with no frame before */
        }
        if (op == G_MTX) {
            const u32 how = (w0 & 0xFF) ^ G_MTX_PUSH;
            const Mtx *m = (const Mtx *) w1;
            if (how & G_MTX_PROJECTION) {
view:
                if (((w0 & 0xFF) ^ G_MTX_PUSH) & G_MTX_LOAD) {
                    cam = (const Mtx *) w1 - gDisplayContext->camPerspMatrix;
                    if (cam < 0 || cam >= CAM_HUD) cam = NONE;
                    else if (!f->view[cam].on && !(gCameras[cam].flags & CAMERA_FLAG_ORTHO)) {
                        if (f->nrec >= RECS) goto end;
                        f->view[cam].on = true;
                        r = &f->rec[f->nrec++];
                        r->kind = K_VIEW; r->cam = cam; r->at = (const void *) w1; r->owner = cam; r->src = 1; r->n = 0; r->mul = 0;
                        r->sprite = NONE; r->data = f->nmtx;
                        read_matrix((const Mtx *) w1, f->mtx[f->nmtx++]);
                    }
                    if (cam != NONE && !f->view[cam].on) cam = NONE; /* a flat one */
                }
                continue;
            }
            while (part < sParts && sPartAt[part].at < at) part++;
            if (cam == NONE) continue;
            if (f->nrec >= RECS) goto end;
            r = &f->rec[f->nrec++];
            r->kind = K_MODEL; r->cam = cam; r->at = m; r->owner = owner; r->src = 0; r->n = 0; r->mul = !(how & G_MTX_LOAD);
            r->sprite = part < sParts && sPartAt[part].at == at ? part : NONE;
            r->data = f->nmtx;
            read_matrix(m, f->mtx[f->nmtx++]);
            waiting++;
            continue;
        }
        if (op == G_SETTILESIZE) {
            if (cam == NONE || owner == 0) continue;
            if (f->nrec >= RECS) goto end;
            r = &f->rec[f->nrec++];
            r->kind = K_TILE; r->cam = cam; r->at = cmd; r->owner = owner; r->src = w1 >> 24; r->n = 0; r->mul = 0; r->sprite = NONE; r->data = 0;
            r->w0 = w0; r->w1 = w1;
            continue;
        }
        if (op == G_VTX) {
            const s32 n = w0 >> 12 & 0xFF;
            if (cam != NONE && n > 0 && f->nvtx + n <= VTXS && f->nrec < RECS) {
                r = &f->rec[f->nrec++];
                r->kind = K_VERTS; r->cam = cam; r->at = (const void *) w1; r->owner = owner; r->src = n; r->n = n; r->mul = 0; r->sprite = NONE;
                r->data = f->nvtx;
                __builtin_memcpy(&f->vtx[f->nvtx], (const void *) w1, n * sizeof(Vtx));
                f->nvtx += n;
            }
            src = 1; /* (its address is another each frame) */
        }
        if (op == G_SETTIMG) src = 2; /* (so is a picture's, sometimes) */
        for (i = f->nrec - 1; waiting > 0 && i >= 0; i--) {
            if (f->rec[i].kind == K_MODEL && f->rec[i].src == 0) { f->rec[i].src = src; waiting--; }
        }
    }
    f->ok = budget > 0;
end:
    sTasks = sParts = sBorns = 0;
}

/* ---------------------------------------------------------------- pairs */
static s16 sName[HASH], sLast[HASH];

static u32 name_of(const Rec *r) { return (r->owner * 33u + r->src) * 33u + r->kind + r->cam * 8u + r->mul * 64u; }
static s32 same(const Rec *a, const Rec *b) {
    return a->owner == b->owner && a->src == b->src && a->kind == b->kind && a->cam == b->cam && a->mul == b->mul;
}
static f32 apart(s32 a, s32 b) { /* how far a matrix (a: this frame's) is from one of the last frame's */
    const f32 *p = sNew->mtx[a][3], *q = sOld->mtx[b][3];
    return SQ(p[0] - q[0]) + SQ(p[1] - q[1]) + SQ(p[2] - q[2]);
}
#define FAR SQ(120.0f) /* nothing goes further in a frame: another thing with the same name */

static void pair_up(void) {
    Frame *f = sNew, *o = sOld;
    s32 i, j;
    __builtin_memset(sName, -1, sizeof(sName));
    for (i = o->nrec - 1; i >= 0; i--) { /* the last frame's by name, in order */
        const u32 h = hash_of(name_of(&o->rec[i]));
        o->rec[i].next = sName[h];
        o->rec[i].pair = NONE;
        sName[h] = i;
    }
    __builtin_memset(sLast, -1, sizeof(sLast));
    for (i = f->nrec - 1; i >= 0; i--) {
        const u32 h = hash_of(name_of(&f->rec[i]));
        f->rec[i].next = sLast[h];
        f->rec[i].pair = NONE;
        sLast[h] = i;
    }
    for (i = 0; i < f->nrec; i++) {
        Rec *r = &f->rec[i];
        const u32 h = hash_of(name_of(r));
        s32 mine = 0, theirs = 0, a, b;
        if (r->pair != NONE) continue;
        for (j = i; j != NONE; j = f->rec[j].next) if (same(r, &f->rec[j])) { if (f->rec[j].pair != NONE) break; mine++; }
        if (j != NONE) continue; /* these are done */
        for (j = sName[h]; j != NONE; j = o->rec[j].next) if (same(r, &o->rec[j])) theirs++;
        if (theirs == 0) continue;
        if (mine == theirs) { /* as many: in order */
            for (a = i, b = sName[h]; a != NONE; a = f->rec[a].next) {
                if (!same(r, &f->rec[a])) continue;
                while (b != NONE && !same(r, &o->rec[b])) b = o->rec[b].next;
                if (b == NONE) break;
                if (r->kind != K_MODEL || r->owner != 0 || apart(f->rec[a].data, o->rec[b].data) < FAR) {
                    f->rec[a].pair = b;
                    o->rec[b].pair = a;
                }
                b = o->rec[b].next;
            }
        } else if (r->kind == K_MODEL && mine * theirs < 4000) { /* another number: the nearest */
            for (a = i; a != NONE; a = f->rec[a].next) {
                f32 best = FAR;
                s32 who = NONE;
                if (!same(r, &f->rec[a])) continue;
                for (b = sName[h]; b != NONE; b = o->rec[b].next) {
                    f32 d;
                    if (o->rec[b].pair != NONE || !same(r, &o->rec[b])) continue;
                    d = apart(f->rec[a].data, o->rec[b].data);
                    if (d < best) { best = d; who = b; }
                }
                if (who != NONE) { f->rec[a].pair = who; o->rec[who].pair = a; }
            }
        }
    }
}

/* ---------------------------------------------------------------- halfway */
static void half_matrix(f32 out[4][4], f32 a[4][4], f32 b[4][4]) { /* a: this frame's */
    s32 i, k, turned = false;
    for (i = 0; i < 3; i++) {
        const f32 la = SQ(a[i][0]) + SQ(a[i][1]) + SQ(a[i][2]), lb = SQ(b[i][0]) + SQ(b[i][1]) + SQ(b[i][2]);
        const f32 dot = a[i][0] * b[i][0] + a[i][1] * b[i][1] + a[i][2] * b[i][2];
        if (la > 4.0f * lb || lb > 4.0f * la || dot < 0.0f || dot * dot < 0.25f * la * lb) turned = true; /* over 60 degrees, or twice as big */
    }
    for (i = 0; i < 4; i++) for (k = 0; k < 4; k++) out[i][k] = i < 3 && turned ? a[i][k] : (a[i][k] + b[i][k]) * 0.5f;
    if (!turned) {
        for (i = 0; i < 3; i++) { /* as long as the two are, not the shorter way through */
            const f32 la = sqrtf(SQ(a[i][0]) + SQ(a[i][1]) + SQ(a[i][2])) + sqrtf(SQ(b[i][0]) + SQ(b[i][1]) + SQ(b[i][2]));
            const f32 l = sqrtf(SQ(out[i][0]) + SQ(out[i][1]) + SQ(out[i][2]));
            if (l > 0.0f) for (k = 0; k < 3; k++) out[i][k] *= la * 0.5f / l;
        }
    }
}
/* a part of a sprite with another picture than before: its own place in the sprite as now, the sprite halfway */
static void half_part(f32 out[4][4], f32 a[4][4], const Part *pa, const Part *pb) {
    Matrix4f half;
    f32 (*p)[4] = ((Part *) pa)->parent, inv[3][3], l[3], det;
    s32 i, k;
    half_matrix(half, p, ((Part *) pb)->parent);
    inv[0][0] = p[1][1] * p[2][2] - p[1][2] * p[2][1];
    inv[0][1] = p[0][2] * p[2][1] - p[0][1] * p[2][2];
    inv[0][2] = p[0][1] * p[1][2] - p[0][2] * p[1][1];
    inv[1][0] = p[1][2] * p[2][0] - p[1][0] * p[2][2];
    inv[1][1] = p[0][0] * p[2][2] - p[0][2] * p[2][0];
    inv[1][2] = p[0][2] * p[1][0] - p[0][0] * p[1][2];
    inv[2][0] = p[1][0] * p[2][1] - p[1][1] * p[2][0];
    inv[2][1] = p[0][1] * p[2][0] - p[0][0] * p[2][1];
    inv[2][2] = p[0][0] * p[1][1] - p[0][1] * p[1][0];
    det = p[0][0] * inv[0][0] + p[0][1] * inv[1][0] + p[0][2] * inv[2][0];
    __builtin_memcpy(out, a, sizeof(Matrix4f));
    if (fabsf(det) < 1e-6f) {
        for (k = 0; k < 3; k++) out[3][k] = a[3][k] + half[3][k] - p[3][k];
        return;
    }
    for (i = 0; i < 4; i++) {
        f32 v[3];
        for (k = 0; k < 3; k++) v[k] = a[i][k] - (i == 3 ? p[3][k] : 0.0f);
        for (k = 0; k < 3; k++) l[k] = (v[0] * inv[0][k] + v[1] * inv[1][k] + v[2] * inv[2][k]) / det;
        for (k = 0; k < 3; k++) out[i][k] = l[0] * half[0][k] + l[1] * half[1][k] + l[2] * half[2][k] + (i == 3 ? half[3][k] : 0.0f);
    }
}
static void half_add(const void *at, s32 n) { /* (its matrix, or its vertices' place, is filled in already) */
    const u32 h = hash_of((u32) at);
    sHalf[sHalves].at = at;
    sHalf[sHalves].n = n;
    sHalf[sHalves].next = sHead[h];
    sHead[h] = sHalves++;
}
static s32 half_verts(const Vtx *a, const Vtx *b, Vtx *out, s32 n) { /* 0: they are the same, or not the same thing */
    s32 i, k, moved = false, big = 0, far = 0;
    s32 lo[3] = { 32767, 32767, 32767 }, hi[3] = { -32768, -32768, -32768 };
    for (i = 0; i < n; i++) {
        if (a[i].v.tc[0] != b[i].v.tc[0] || a[i].v.tc[1] != b[i].v.tc[1]) {
            if (abs(a[i].v.tc[0] - b[i].v.tc[0]) > 256 || abs(a[i].v.tc[1] - b[i].v.tc[1]) > 256) return 0;
        }
        for (k = 0; k < 3; k++) {
            const s32 d = abs(a[i].v.ob[k] - b[i].v.ob[k]);
            if (d > far) far = d;
            if (a[i].v.ob[k] < lo[k]) lo[k] = a[i].v.ob[k];
            if (a[i].v.ob[k] > hi[k]) hi[k] = a[i].v.ob[k];
        }
    }
    for (k = 0; k < 3; k++) if (hi[k] - lo[k] > big) big = hi[k] - lo[k];
    if (far == 0 || far > big + 32) return 0;
    for (i = 0; i < n; i++) {
        out[i] = a[i];
        for (k = 0; k < 3; k++) out[i].v.ob[k] = (a[i].v.ob[k] + b[i].v.ob[k]) / 2;
        moved = true;
    }
    return moved;
}

static void make_halves(void) {
    s32 i;
    __builtin_memset(sHead, -1, sizeof(sHead));
    sHalves = sHalfVtxs = 0;
    for (i = 0; i < sNew->nrec; i++) {
        const Rec *r = &sNew->rec[i];
        const Rec *p = r->pair != NONE ? &sOld->rec[r->pair] : nullptr;
        if (p == nullptr || sHalves >= RECS) continue;
        if (r->kind == K_VIEW) {
            s32 y, x;
            for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) sHalf[sHalves].m[y][x] = (sNew->mtx[r->data][y][x] + sOld->mtx[p->data][y][x]) * 0.5f;
            half_add(r->at, 0);
        } else if (r->kind == K_MODEL) {
            f32 (*a)[4] = sNew->mtx[r->data], (*b)[4] = sOld->mtx[p->data];
            if (apart(r->data, p->data) >= FAR) continue;
            if (__builtin_memcmp(a, b, sizeof(Matrix4f)) == 0) continue;
            if (r->sprite != NONE && p->sprite != NONE && sNew->part[r->sprite].image != sOld->part[p->sprite].image) {
                half_part(sHalf[sHalves].m, a, &sNew->part[r->sprite], &sOld->part[p->sprite]);
            } else {
                half_matrix(sHalf[sHalves].m, a, b);
            }
            half_add(r->at, 0);
        } else if (r->kind == K_VERTS) {
            if (sHalfVtxs + r->n > VTXS || !half_verts(&sNew->vtx[r->data], &sOld->vtx[p->data], &sHalfVtx[sHalfVtxs], r->n)) continue;
            sHalf[sHalves].m[0][0] = sHalfVtxs;
            sHalfVtxs += r->n;
            half_add(r->at, r->n);
        } else if (r->kind == K_TILE && r->w0 != p->w0) {
            const s32 s = r->w0 >> 12 & 0xFFF, t = r->w0 & 0xFFF, ps = p->w0 >> 12 & 0xFFF, pt = p->w0 & 0xFFF;
            const s32 s1 = r->w1 >> 12 & 0xFFF, t1 = r->w1 & 0xFFF, ps1 = p->w1 >> 12 & 0xFFF, pt1 = p->w1 & 0xFFF;
            const s32 ds = (s - ps) / 2, dt = (t - pt) / 2;
            if (s1 - s != ps1 - ps || t1 - t != pt1 - pt || abs(s - ps) >= 64 || abs(t - pt) >= 64 || (ds == 0 && dt == 0)) continue; /* (16 texels or more: the next picture of an animation) */
            ((u32 *) sHalf[sHalves].m)[0] = (r->w0 & 0xFF000000) | (s - ds) << 12 | (t - dt);
            ((u32 *) sHalf[sHalves].m)[1] = (r->w1 & 0xFF000000) | (s1 - ds) << 12 | (t1 - dt);
            half_add(r->at, 0);
        }
    }
}

/* the camera jumped to another place: no picture between the two */
static s32 cut(s32 i) {
    const View *a = &sNew->view[i], *b = &sOld->view[i];
    const f32 ax = a->at.x - a->eye.x, ay = a->at.y - a->eye.y, az = a->at.z - a->eye.z;
    const f32 bx = b->at.x - b->eye.x, by = b->at.y - b->eye.y, bz = b->at.z - b->eye.z;
    const f32 la = SQ(ax) + SQ(ay) + SQ(az), lb = SQ(bx) + SQ(by) + SQ(bz), dot = ax * bx + ay * by + az * bz;
    const f32 at = SQ(a->at.x - b->at.x) + SQ(a->at.y - b->at.y) + SQ(a->at.z - b->at.z);
    return at > SQ(150.0f) || dot < 0.0f || dot * dot < SQ(0.94f) * la * lb; /* 20 degrees */
}

int between_ready(void) {
    s32 i, cams = 0;
    if (sOn <= 0 || !sNew->ok || !sOld->ok || sNew->frame != sOld->frame + 1 || sNew->scene != sOld->scene) return 0;
    for (i = 0; i < CAM_HUD; i++) {
        if (sNew->view[i].on != sOld->view[i].on) return 0;
        if (!sNew->view[i].on) continue;
        cams++;
        if (cut(i)) return 0;
    }
    if (cams == 0) return 0;
    pair_up();
    make_halves();
    return 1;
}
void between_done(void) {
    Frame *f = sOld;
    if (sOn <= 0) return;
    sOld = sNew;
    sNew = f;
    f->ok = false;
}
void between_reset(void) {
    gBetweenOn = 0;
    if (sOn <= 0) return;
    sOld->ok = sNew->ok = false;
    sTasks = sParts = sBorns = 0;
}

/* The background is a picture that scrolls with the camera's direction, in strips of two rectangles each */
const void *between_background(const void *list) {
    static Gfx half[ARRAY_COUNT(((DisplayContext *) 0)->backgroundGfx)];
    const Frame *f = sNew, *o = sOld;
    const Gfx *from = list;
    s32 d, x, i, second = false;
    if (f->bgRaster == nullptr || f->bgRaster != o->bgRaster || f->bgMaxX != o->bgMaxX || f->bgMinX != o->bgMinX || f->bgMinY != o->bgMinY || f->bgMaxX < 2) return list;
    d = (f->bgX - o->bgX) % f->bgMaxX;
    if (d > f->bgMaxX / 2) d -= f->bgMaxX;
    if (d < -f->bgMaxX / 2) d += f->bgMaxX;
    d /= 2;
    if (d == 0 || abs(d) > 40) return list;
    x = (f->bgX - d + f->bgMaxX) % f->bgMaxX;
    for (i = 0; i < ARRAY_COUNT(half); i++) {
        half[i] = from[i];
        if (from[i].words.w0 >> 24 == G_ENDDL) return half;
        if (from[i].words.w0 >> 24 != G_TEXRECT) continue;
        if (!second) { /* the left one: the picture's right end */
            half[i].words.w0 = (from[i].words.w0 & 0xFF000FFF) | (((x + f->bgMinX - 1) * 4) & 0xFFF) << 12;
            if (i + 1 >= ARRAY_COUNT(half)) break;
            i++;
            half[i] = from[i];
            half[i].words.w1 = (from[i].words.w1 & 0xFFFF) | (u32) ((f->bgMaxX - x) * 32) << 16;
        } else {
            half[i].words.w1 = (from[i].words.w1 & 0xFF000FFF) | (((x + f->bgMinX) * 4) & 0xFFF) << 12;
        }
        second = !second;
    }
    return list;
}

/* ---------------------------------------------------------------- the renderer asks */
static s32 half_of(const void *at, s32 n) {
    s32 i;
    for (i = sHead[hash_of((u32) at)]; i != NONE; i = sHalf[i].next) if (sHalf[i].at == at && sHalf[i].n == n) return i;
    return NONE;
}
int between_matrix(const void *addr, float out[4][4]) {
    const s32 i = half_of(addr, 0);
    if (i == NONE) return 0;
    __builtin_memcpy(out, sHalf[i].m, sizeof(sHalf[i].m));
    return 1;
}
const void *between_vertices(const void *v, int n) {
    static Vtx some[64];
    const s32 i = half_of(v, n);
    s32 c;
    if (i != NONE) return &sHalfVtx[(s32) sHalf[i].m[0][0]];
    for (c = 0; c < ARRAY_COUNT(sNew->local); c++) { /* a model whose vertices the game moves: two copies by turns */
        const s32 k = sNew->local[c];
        const ModelLocalVertexCopy *m;
        s32 at;
        if (k < 0 || sOld->local[c] != (k ^ 1)) continue;
        m = (*gCurrentModelLocalVtxBuffers)[c];
        if (m == nullptr) continue;
        at = (const Vtx *) v - m->vtxCopy[k];
        if (at < 0 || at + n > m->numVertices || n > ARRAY_COUNT(some)) continue;
        return half_verts(v, m->vtxCopy[k ^ 1] + at, some, n) ? some : v;
    }
    return v;
}
void between_tile(const void *cmd, unsigned int *w0, unsigned int *w1) {
    const s32 i = half_of(cmd, 0);
    if (i == NONE) return;
    *w0 = ((u32 *) sHalf[i].m)[0];
    *w1 = ((u32 *) sHalf[i].m)[1];
}
