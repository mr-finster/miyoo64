/* wr64_interp.h: pictures between two game frames (FRAME RATE 30), included by hh/gfx/gfx_pc.c.
 *
 * The game runs its race at 20 frames a second with a fixed step; that stays exactly as it is. For more pictures its
 * display list is drawn at a point t between the previous game frame (0) and this one (1). Everything needed is in the
 * two lists: the projection matrix holds the camera, each model-view matrix one part's place in the world, and the
 * water, the wakes and the spray are vertices in world coordinates in the game's per-frame buffers (segments 3, 5, 6).
 *
 * TEST1 paired each vertex load, as it was drawn, with the nearest matrix the same vertices had had: at racing speed
 * that is the other leg's (left and right share their vertices), so limbs flew off. Now wi_scan() walks the list before
 * it is drawn, so both frames are complete, and whole objects are paired, by identity where the game gives one:
 *   - a rider with the craft: the pool's fixed matrix slots, [limb][rider];
 *   - other objects (buoys, birds, fish, flags): from one G_MTX load to the next. The same vertices in the same order,
 *     and each the other's nearest by a clear margin, or as many of them as before, all near, in the same order;
 *   - an object whose parts all turned little is drawn between part by part (joints stay together: a point that two
 *     parts share is mixed alike in both). Otherwise the whole object keeps this frame's pose and only its place lies
 *     between. Without a certain partner it is this frame's as a whole;
 *   - the spray: each drop found again by its fading and its speed (wi_pair_spray); a new one goes with its craft;
 *   - the camera: the k'th perspective matrix between it and the previous list's, unless the view jumped;
 *   - the water's mesh follows the view: the previous surface is looked up at each point's place in the world.
 * What is drawn flat (the instruments, the texts) is this frame's. Nothing here is written back to the game. */

#define WI_LOADS 1536
#define WI_VERTS 8192
#define WI_TRIS 4096
#define WI_VIEWS 8
#define WI_CELLS 64
#define WI_OBJS 512
#define WI_LIMBS 18
#define WI_PRIMS 512
#define WI_SPRAY 0x51C0 /* segment 5: triangles of spray up to WI_PUFF, squares up to WI_WAKE, then the wakes' rows */
#define WI_SPLASH 0x81C0
#define WI_PUFF 0x8DC0
#define WI_WAKE 0x91C0
#define WI_CRAFT 3      /* limbs 0-2: hull, nose, handlebar; the rest the rider's */
#define WI_HIPS 4       /* the limb the rider's body goes by */
#define WI_POOL 0xE108u /* the pool's rider matrices: [18][4], 0x40 bytes each */

typedef struct { const void *cmd; uint32_t w1; short n, v, obj, limb, pair; float m[4][4]; } WiLoad; /* obj: -1 the world's, -2 - r rider r's */
typedef struct { int first, count, view, pair, mode; uint32_t key; float root[4][4], carry[4][4]; } WiObj;
typedef struct { uint32_t has; int mode[2]; float carry[2][4][4], limb[WI_LIMBS][4][4]; } WiRider;
typedef struct { short x, y, z, s, t; uint8_t c[4]; } WiVert;
typedef struct { short v, n, pair, fade; uint32_t kind; float at[3], vel[3], off[3]; } WiPrim; /* a triangle or square of spray */
typedef struct {
    int nload, nvert, ntri, nview, nobj, nprim, valid;
    WiPrim prim[WI_PRIMS];
    WiLoad load[WI_LOADS];
    WiObj obj[WI_OBJS];
    WiRider rider[4];
    WiVert vert[WI_VERTS];
    uint16_t tri[WI_TRIS][3];
    float view[WI_VIEWS][4][4];
    short vhead[256], vnext[WI_LOADS]; /* the per-frame buffers' loads by address */
    /* the water's triangles by place */
    float gx, gz, gsx, gsz;
    int nlink;
    short cell[WI_CELLS * WI_CELLS];
    short lnext[WI_TRIS * 8], ltri[WI_TRIS * 8];
} WiFrame;

static WiFrame wi_f[2] SAVESTATE_EXCLUDE;
static int wi_cur SAVESTATE_EXCLUDE;
static int wi_on SAVESTATE_EXCLUDE;            /* recording (FRAME RATE 30) */
static int wi_scanned SAVESTATE_EXCLUDE;       /* this list's scan is done */
static float wi_t SAVESTATE_EXCLUDE = 1.0f;    /* where the picture lies */
static int wi_at SAVESTATE_EXCLUDE;            /* the next load, while drawing */
static int wi_pseen SAVESTATE_EXCLUDE;         /* wi_pserial of the view in hand */
static int wi_vk SAVESTATE_EXCLUDE;            /* views so far */
static int wi_view_ok SAVESTATE_EXCLUDE;
static float wi_vp[4][4] SAVESTATE_EXCLUDE;    /* the view's in-between matrix */
static const float (*wi_ob)[3];                /* gfx_sp_vertex_raw: positions in place of the vertices' own */
/* loads, parts between, objects held in this frame's pose, objects as this frame's, drops found again, drops not (new),
 * water points as this frame's, cuts, loads the scan did not know */
unsigned wr64_interp_stat[9] SAVESTATE_EXCLUDE;

static void *seg_addr(uintptr_t w1);
static uintptr_t rsp_segments[16];

static inline unsigned wi_hash(uint32_t w1) { return ((w1 >> 4) ^ (w1 >> 12) ^ (w1 >> 21)) & 255; }

static void wi_grid(WiFrame *f)
{
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    int i, k, a, b;
    memset(f->cell, -1, sizeof f->cell);
    f->nlink = 0;
    for (i = 0; i < f->ntri; i++)
        for (k = 0; k < 3; k++) {
            const WiVert *v = &f->vert[f->tri[i][k]];
            if (v->x < x0) x0 = v->x;
            if (v->x > x1) x1 = v->x;
            if (v->z < z0) z0 = v->z;
            if (v->z > z1) z1 = v->z;
        }
    if (f->ntri == 0) return;
    f->gx = x0; f->gz = z0;
    f->gsx = (WI_CELLS - 0.01f) / (x1 - x0 + 1.0f);
    f->gsz = (WI_CELLS - 0.01f) / (z1 - z0 + 1.0f);
    for (i = 0; i < f->ntri; i++) {
        const WiVert *v0 = &f->vert[f->tri[i][0]], *v1 = &f->vert[f->tri[i][1]], *v2 = &f->vert[f->tri[i][2]];
        const int ax = v0->x < v1->x ? (v0->x < v2->x ? v0->x : v2->x) : (v1->x < v2->x ? v1->x : v2->x);
        const int bx = v0->x > v1->x ? (v0->x > v2->x ? v0->x : v2->x) : (v1->x > v2->x ? v1->x : v2->x);
        const int az = v0->z < v1->z ? (v0->z < v2->z ? v0->z : v2->z) : (v1->z < v2->z ? v1->z : v2->z);
        const int bz = v0->z > v1->z ? (v0->z > v2->z ? v0->z : v2->z) : (v1->z > v2->z ? v1->z : v2->z);
        const int cx0 = (int)((ax - x0) * f->gsx), cx1 = (int)((bx - x0) * f->gsx);
        const int cz0 = (int)((az - z0) * f->gsz), cz1 = (int)((bz - z0) * f->gsz);
        for (b = cz0; b <= cz1; b++)
            for (a = cx0; a <= cx1; a++) {
                if (f->nlink >= WI_TRIS * 8) return;
                f->ltri[f->nlink] = (short)i;
                f->lnext[f->nlink] = f->cell[b * WI_CELLS + a];
                f->cell[b * WI_CELLS + a] = (short)f->nlink++;
            }
    }
}

/* the previous surface at (x, z): height, texture position, colour; 0 where it was not */
static int wi_water_at(const WiFrame *f, float x, float z, float out[7])
{
    int cx, cz, l;
    if (f->ntri == 0) return 0;
    cx = (int)floorf((x - f->gx) * f->gsx);
    cz = (int)floorf((z - f->gz) * f->gsz);
    if (cx < 0 || cz < 0 || cx >= WI_CELLS || cz >= WI_CELLS) return 0;
    for (l = f->cell[cz * WI_CELLS + cx]; l >= 0; l = f->lnext[l]) {
        const uint16_t *t = f->tri[f->ltri[l]];
        const WiVert *a = &f->vert[t[0]], *b = &f->vert[t[1]], *c = &f->vert[t[2]];
        const float d = (float)(b->z - c->z) * (a->x - c->x) + (float)(c->x - b->x) * (a->z - c->z);
        float u, v, w;
        if (d == 0.0f) continue;
        u = ((b->z - c->z) * (x - c->x) + (c->x - b->x) * (z - c->z)) / d;
        v = ((c->z - a->z) * (x - c->x) + (a->x - c->x) * (z - c->z)) / d;
        w = 1.0f - u - v;
        if (u < -0.001f || v < -0.001f || w < -0.001f) continue;
        out[0] = u * a->y + v * b->y + w * c->y;
        out[1] = u * a->s + v * b->s + w * c->s;
        out[2] = u * a->t + v * b->t + w * c->t;
        out[3] = u * a->c[0] + v * b->c[0] + w * c->c[0];
        out[4] = u * a->c[1] + v * b->c[1] + w * c->c[1];
        out[5] = u * a->c[2] + v * b->c[2] + w * c->c[2];
        out[6] = u * a->c[3] + v * b->c[3] + w * c->c[3];
        return 1;
    }
    return 0;
}

/* the eye of a projection * view matrix: the point that maps to x = y = w = 0 */
static int wi_eye(const float m[4][4], float e[3])
{
    const float a[3][3] = { { m[0][0], m[1][0], m[2][0] }, { m[0][1], m[1][1], m[2][1] }, { m[0][3], m[1][3], m[2][3] } };
    const float r[3] = { -m[3][0], -m[3][1], -m[3][3] };
    const float c00 = a[1][1] * a[2][2] - a[1][2] * a[2][1], c01 = a[1][2] * a[2][0] - a[1][0] * a[2][2], c02 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    const float d = a[0][0] * c00 + a[0][1] * c01 + a[0][2] * c02;
    if (d > -1e-6f && d < 1e-6f) return 0;
    e[0] = (r[0] * c00 + a[0][1] * (a[1][2] * r[2] - r[1] * a[2][2]) + a[0][2] * (r[1] * a[2][1] - a[1][1] * r[2])) / d;
    e[1] = (a[0][0] * (r[1] * a[2][2] - a[1][2] * r[2]) + r[0] * c01 + a[0][2] * (a[1][0] * r[2] - r[1] * a[2][0])) / d;
    e[2] = (a[0][0] * (a[1][1] * r[2] - r[1] * a[2][1]) + a[0][1] * (r[1] * a[2][0] - a[1][0] * r[2]) + r[0] * c02) / d;
    return 1;
}

static int wi_view_near(const float a[4][4], const float b[4][4])
{
    const float la = sqrtf(a[0][3] * a[0][3] + a[1][3] * a[1][3] + a[2][3] * a[2][3]);
    const float lb = sqrtf(b[0][3] * b[0][3] + b[1][3] * b[1][3] + b[2][3] * b[2][3]);
    const float dot = a[0][3] * b[0][3] + a[1][3] * b[1][3] + a[2][3] * b[2][3];
    float ea[3], eb[3], d = 0;
    int i;
    if (la < 1e-6f || lb < 1e-6f || dot < 0.94f * la * lb) return 0; /* the view turned by more than 20 degrees */
    if (!wi_eye(a, ea) || !wi_eye(b, eb)) return 0;
    for (i = 0; i < 3; i++) d += (ea[i] - eb[i]) * (ea[i] - eb[i]);
    return d < 300.0f * 300.0f;
}

static void wi_mix(float out[4][4], const float a[4][4], const float b[4][4], float t)
{
    int i, j;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            out[i][j] = a[i][j] + (b[i][j] - a[i][j]) * t;
}

static int wi_is_id(const float m[4][4])
{
    int i, j;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            if (m[i][j] != (i == j ? 1.0f : 0.0f)) return 0;
    return 1;
}

/* the inverse of a model matrix (its last column 0 0 0 1); 0 if it has none */
static int wi_inv(float o[4][4], const float m[4][4])
{
    const float c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2], c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const float d = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    int i;
    if (d > -1e-12f && d < 1e-12f) return 0;
    o[0][0] = c00 / d; o[1][0] = c01 / d; o[2][0] = c02 / d;
    o[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / d;
    o[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / d;
    o[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / d;
    o[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / d;
    o[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / d;
    o[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / d;
    for (i = 0; i < 3; i++) o[3][i] = -(m[3][0] * o[0][i] + m[3][1] * o[1][i] + m[3][2] * o[2][i]);
    o[0][3] = o[1][3] = o[2][3] = 0; o[3][3] = 1;
    return 1;
}

static float wi_dist2(const float a[4][4], const float b[4][4])
{
    const float x = a[3][0] - b[3][0], y = a[3][1] - b[3][1], z = a[3][2] - b[3][2];
    return x * x + y * y + z * z;
}

/* turned by less than 60 degrees, about as large as it was */
static int wi_turn_ok(const float a[4][4], const float b[4][4])
{
    int i;
    for (i = 0; i < 3; i++) {
        const float la = a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2];
        const float lb = b[i][0] * b[i][0] + b[i][1] * b[i][1] + b[i][2] * b[i][2];
        const float dot = a[i][0] * b[i][0] + a[i][1] * b[i][1] + a[i][2] * b[i][2];
        if (la == 0 && lb == 0) continue;
        if (dot <= 0 || dot * dot < 0.25f * la * lb || la > 2.25f * lb || lb > 2.25f * la) return 0;
    }
    return 1;
}

/* from this frame's place in the world to the one at t, for an object that goes by the part a (before) -> b (now) */
static void wi_carry(float o[4][4], const float a[4][4], const float b[4][4], float t)
{
    float m[4][4], n[4][4];
    int i, j;
    if (wi_turn_ok(a, b) && wi_inv(n, b)) {
        wi_mix(m, a, b, t);
        gfx_matrix_mul(o, n, m);
        return;
    }
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) o[i][j] = i == j ? 1.0f : 0.0f;
    for (i = 0; i < 3; i++) o[3][i] = (a[3][i] - b[3][i]) * (1.0f - t);
}

/* The view between two: the eye's place and the way it looks, each mixed by itself, so that the eye keeps to its path
 * while the view turns. */
static void wi_mix_view(float o[4][4], const float a[4][4], const float b[4][4], float t)
{
    float ea[3], eb[3], ca, cb;
    int i, j;
    wi_mix(o, a, b, t);
    if (!wi_eye(a, ea) || !wi_eye(b, eb)) return;
    for (j = 0; j < 4; j++) { /* the last row: the eye's own point (0 but for the depth), less the eye through the turn */
        ca = a[3][j]; cb = b[3][j];
        for (i = 0; i < 3; i++) { ca += ea[i] * a[i][j]; cb += eb[i] * b[i][j]; }
        o[3][j] = ca + (cb - ca) * t;
        for (i = 0; i < 3; i++) o[3][j] -= (ea[i] + (eb[i] - ea[i]) * t) * o[i][j];
    }
}

/* ---- the scan ---- */
static struct { float p[4][4], mv[12][4][4]; int depth, persp, serial, seen, view, obj, limb, dl; short slot[MAX_VERTICES + 4]; } wi_s SAVESTATE_EXCLUDE;

static void wi_scan_vtx(const Gfx *cmd)
{
    WiFrame *const c = &wi_f[wi_cur];
    const uint32_t w0 = (uint32_t)cmd->words.w0, w1 = (uint32_t)cmd->words.w1;
    const int n = (int)((w0 >> 9) & 127), dest = (int)((w0 >> 16) & 255) / 5, seg = (int)(w1 >> 24), dyn = seg == 3 || seg == 5 || seg == 6;
    const uintptr_t a = (uintptr_t)seg_addr(w1);
    float (*const mv)[4] = wi_s.mv[wi_s.depth];
    WiLoad *l;
    int i;
    for (i = 0; i < n && dest + i < MAX_VERTICES; i++) wi_s.slot[dest + i] = -1;
    if (!wi_s.persp || a < PORT_REAL_PTR_MIN || n > 64) return;
    if (wi_s.seen != wi_s.serial) { /* a new view */
        wi_s.seen = wi_s.serial;
        wi_s.view = c->nview;
        if (c->nview < WI_VIEWS) memcpy(c->view[c->nview++], wi_s.p, sizeof wi_s.p);
    }
    if (c->nload >= WI_LOADS || (dyn && c->nvert + n > WI_VERTS)) return;
    l = &c->load[c->nload];
    l->cmd = cmd; l->w1 = w1; l->n = (short)n; l->v = -1; l->pair = -1;
    memcpy(l->m, mv, sizeof l->m);
    l->obj = (short)(wi_is_id(mv) ? -1 : wi_s.obj);
    l->limb = (short)wi_s.limb;
    if (l->obj >= 0) {
        WiObj *o = &c->obj[l->obj];
        if (o->count == 0) o->first = c->nload;
        o->count++;
        o->view = wi_s.view;
        o->key = (o->key ^ (uint32_t)a ^ ((uint32_t)n << 24)) * 16777619u;
    }
    if (dyn) {
        const int water = seg == 3 && l->obj == -1;
        const uint32_t *w = (const uint32_t *)hh_xa((uint32_t)a);
        l->v = (short)c->nvert;
        for (i = 0; i < n; i++, w += 4) {
            WiVert *v = &c->vert[c->nvert++];
            v->x = (short)(w[0] >> 16); v->y = (short)w[0]; v->z = (short)(w[1] >> 16);
            v->s = (short)(w[2] >> 16); v->t = (short)w[2];
            v->c[0] = (uint8_t)(w[3] >> 24); v->c[1] = (uint8_t)(w[3] >> 16); v->c[2] = (uint8_t)(w[3] >> 8); v->c[3] = (uint8_t)w[3];
            if (water && dest + i < MAX_VERTICES) wi_s.slot[dest + i] = (short)(l->v + i);
        }
        if (seg == 5 && l->obj == -1 && (w1 & 0xFFFFFF) >= WI_SPRAY && (w1 & 0xFFFFFF) < WI_WAKE) {
            const int k = (w1 & 0xFFFFFF) < WI_PUFF ? 3 : 4;
            l->pair = (short)c->nprim;
            for (i = 0; i + k <= n && c->nprim < WI_PRIMS; i += k) {
                WiPrim *q = &c->prim[c->nprim++];
                int j;
                q->v = (short)(l->v + i); q->n = (short)k; q->pair = -1; q->fade = (short)(k == 4 ? 0 : (w1 & 0xFFFFFF) < WI_SPLASH ? 24 : 32); q->kind = (uint32_t)q->fade;
                for (j = 0; j < k; j++) q->kind = (q->kind ^ (uint16_t)c->vert[l->v + i + j].s ^ (uint32_t)(uint16_t)c->vert[l->v + i + j].t << 16) * 16777619u;
                for (j = 0; j < 3; j++) q->off[j] = q->vel[j] = q->at[j] = 0;
                for (j = 0; j < k; j++) {
                    const WiVert *x = &c->vert[q->v + j];
                    q->at[0] += (float)x->x / k; q->at[1] += (float)x->y / k; q->at[2] += (float)x->z / k;
                }
            }
        }
        c->vnext[c->nload] = c->vhead[wi_hash(w1)];
        c->vhead[wi_hash(w1)] = (short)c->nload;
    }
    c->nload++;
}

/* a triangle of the water */
static inline void wi_scan_tri(unsigned a, unsigned b, unsigned d)
{
    WiFrame *const f = &wi_f[wi_cur];
    a = (a & 255) / 5; b = (b & 255) / 5; d = (d & 255) / 5;
    if (wi_s.slot[a] < 0 || wi_s.slot[b] < 0 || wi_s.slot[d] < 0 || f->ntri >= WI_TRIS) return;
    f->tri[f->ntri][0] = (uint16_t)wi_s.slot[a];
    f->tri[f->ntri][1] = (uint16_t)wi_s.slot[b];
    f->tri[f->ntri++][2] = (uint16_t)wi_s.slot[d];
}

static void wi_scan_mtx(uint32_t w0, uint32_t w1)
{
    WiFrame *const c = &wi_f[wi_cur];
    const unsigned par = (w0 >> 16) & 255;
    const int32_t *a = (const int32_t *)seg_addr(w1);
    float m[4][4];
    int i, j;
    if ((uintptr_t)a < PORT_REAL_PTR_MIN) return;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j += 2) {
            const int32_t ip = a[i * 2 + j / 2];
            const uint32_t fp = a[8 + i * 2 + j / 2];
            m[i][j] = (int32_t)((ip & 0xffff0000) | (fp >> 16)) / 65536.0f;
            m[i][j + 1] = (int32_t)((ip << 16) | (fp & 0xffff)) / 65536.0f;
        }
    if (par & 1) { /* the projection */
        if (par & 2) memcpy(wi_s.p, m, sizeof m); else gfx_matrix_mul(wi_s.p, m, wi_s.p);
        wi_s.serial++;
        wi_s.persp = wi_s.p[0][3] * wi_s.p[0][3] + wi_s.p[1][3] * wi_s.p[1][3] + wi_s.p[2][3] * wi_s.p[2][3] > 0.01f;
        return;
    }
    if ((par & 4) && wi_s.depth < 10) { wi_s.depth++; memcpy(wi_s.mv[wi_s.depth], wi_s.mv[wi_s.depth - 1], sizeof m); }
    if (!(par & 2)) { gfx_matrix_mul(wi_s.mv[wi_s.depth], m, wi_s.mv[wi_s.depth]); return; }
    memcpy(wi_s.mv[wi_s.depth], m, sizeof m);
    if (w1 >= 0x03000000u + WI_POOL && w1 < 0x03000000u + WI_POOL + WI_LIMBS * 0x100u) {
        const unsigned k = (w1 - 0x03000000u - WI_POOL) >> 6;
        WiRider *r = &c->rider[k & 3];
        wi_s.obj = -2 - (int)(k & 3); wi_s.limb = (int)(k >> 2);
        r->has |= 1u << (k >> 2);
        memcpy(r->limb[k >> 2], m, sizeof m);
    } else if (c->nobj < WI_OBJS) {
        WiObj *o = &c->obj[c->nobj];
        o->first = 0; o->count = 0; o->view = 0; o->pair = -1; o->mode = 0; o->key = 2166136261u;
        memcpy(o->root, m, sizeof m);
        wi_s.obj = c->nobj++; wi_s.limb = 0;
    } else wi_s.obj = WI_OBJS - 1;
}

static void wi_scan_dl(const Gfx *cmd, int depth)
{
    int left = 60000;
    for (; left > 0; left--, cmd++) {
        const uint32_t w0 = (uint32_t)cmd->words.w0, w1 = (uint32_t)cmd->words.w1;
        switch (w0 >> 24) {
            case 0x01: wi_scan_mtx(w0, w1); break;
            case 0x04: wi_scan_vtx(cmd); break;
            case 0x06: {
                const Gfx *d = (const Gfx *)seg_addr(w1);
                if ((uintptr_t)d < PORT_REAL_PTR_MIN) { if (w0 & 0x10000) return; break; }
                if (w0 & 0x10000) cmd = d - 1;
                else if (depth < 16) wi_scan_dl(d, depth + 1);
                break;
            }
            case 0xB8: return;
            case 0xBC: if ((w0 & 255) == 6) rsp_segments[((w0 >> 8 & 0xFFFF) >> 2) & 15] = w1; break;
            case 0xBD: if (wi_s.depth > 0) wi_s.depth--; break;
            case 0xBF: wi_scan_tri(w1 >> 16, w1 >> 8, w1); break;
            case 0xB1: wi_scan_tri(w0 >> 16, w0 >> 8, w0); wi_scan_tri(w1 >> 16, w1 >> 8, w1); break;
            case 0xB5: wi_scan_tri(w1 >> 24, w1 >> 16, w1 >> 8); wi_scan_tri(w1 >> 24, w1 >> 8, w1); break;
        }
    }
}

/* ---- pairing ---- */
static void wi_pair_riders(WiFrame *c, const WiFrame *p)
{
    int r, g, k;
    for (r = 0; r < 4; r++) {
        WiRider *a = &c->rider[r];
        const WiRider *b = &p->rider[r];
        for (g = 0; g < 2; g++) {
            const int k0 = g ? WI_CRAFT : 0, k1 = g ? WI_LIMBS : WI_CRAFT, root = g ? WI_HIPS : 0;
            const uint32_t all = a->has >> k0 & ((1u << (k1 - k0)) - 1);
            const int by = b->has & a->has & 1u << root ? root : 0; /* a far rider can come without some limbs */
            a->mode[g] = 0;
            if (all == 0) continue;
            if (!(a->has & b->has & 1u << by) || wi_dist2(a->limb[by], b->limb[by]) > 250.0f * 250.0f) { wr64_interp_stat[3]++; continue; }
            a->mode[g] = 1;
            for (k = k0; k < k1; k++) {
                float d = 0;
                int i;
                if (!(a->has >> k & 1)) continue;
                if (!(b->has >> k & 1) || !wi_turn_ok(b->limb[k], a->limb[k])) { a->mode[g] = 2; break; }
                for (i = 0; i < 3; i++) { /* against the part the others go by */
                    const float e = a->limb[k][3][i] - b->limb[k][3][i] - a->limb[by][3][i] + b->limb[by][3][i];
                    d += e * e;
                }
                if (d > 60.0f * 60.0f) { a->mode[g] = 2; break; }
            }
            if (a->mode[g] == 2) wr64_interp_stat[2]++;
        }
    }
}

static void wi_pair_objects(WiFrame *c, WiFrame *p)
{
    int i, j, k;
    for (j = 0; j < p->nobj; j++) p->obj[j].pair = -1;
    for (i = 0; i < c->nobj; i++) {
        WiObj *o = &c->obj[i];
        int nc = 0, np = 0, at = 0, bj = -1, oj = -1, back = -1;
        float d1 = 1e30f, d2 = 1e30f, e1 = 1e30f;
        if (o->count == 0) continue;
        for (j = 0; j < c->nobj; j++)
            if (c->obj[j].count == o->count && c->obj[j].key == o->key && c->obj[j].view == o->view) { if (j < i) at++; nc++; }
        for (j = 0; j < p->nobj; j++) {
            const WiObj *q = &p->obj[j];
            float d;
            if (q->count != o->count || q->key != o->key || q->view != o->view) continue;
            if (np++ == at) oj = j;
            d = wi_dist2(q->root, o->root);
            if (d < d1) { d2 = d1; d1 = d; bj = j; } else if (d < d2) d2 = d;
        }
        if (bj < 0) { wr64_interp_stat[3]++; continue; }
        for (j = 0; j < c->nobj; j++) { /* and the other way round */
            const WiObj *q = &c->obj[j];
            float d;
            if (q->count != o->count || q->key != o->key || q->view != o->view) continue;
            d = wi_dist2(q->root, p->obj[bj].root);
            if (d < e1) { e1 = d; back = j; }
        }
        if (oj >= 0 && nc == np && wi_dist2(p->obj[oj].root, o->root) <= d1) o->pair = oj;            /* the same place in the order, and nearest */
        else if (back == i && d1 < 250.0f * 250.0f && d1 < 0.25f * d2) o->pair = bj;                    /* nearest by far */
        else if (oj >= 0 && nc == np && wi_dist2(p->obj[oj].root, o->root) < 60.0f * 60.0f) o->pair = oj; /* a flock: the order */
        if (o->pair >= 0 && wi_dist2(p->obj[o->pair].root, o->root) > 250.0f * 250.0f) o->pair = -1;
        if (o->pair < 0 || p->obj[o->pair].pair >= 0) { o->pair = -1; wr64_interp_stat[3]++; continue; }
        p->obj[o->pair].pair = i;
        o->mode = wi_turn_ok(p->obj[o->pair].root, o->root) ? 1 : 2;
        for (k = 0; k < o->count && o->mode == 1; k++)
            if (!wi_turn_ok(p->load[p->obj[o->pair].first + k].m, c->load[o->first + k].m)) o->mode = 2;
        if (o->mode == 2) wr64_interp_stat[2]++;
    }
}

static void wi_log(const WiFrame *c) /* WR64_WILOG=<read>-<read> (tests): the spray's and the wakes' vertices, and the objects */
{
    static int a SAVESTATE_EXCLUDE = -1, b SAVESTATE_EXCLUDE;
    extern unsigned int hh_pollcount;
    int i, k;
    if (a < 0) { const char *e = getenv(HH_ENV("WILOG")); a = b = 0; if (e) sscanf(e, "%d-%d", &a, &b); }
    if (!b || (int)hh_pollcount < a || (int)hh_pollcount > b) return;
    port_log_always("WS %u loads %u between %u pose held %u as this frame's %u drops found %u new %u water %u cuts %u unknown %u\n", hh_pollcount, wr64_interp_stat[0], wr64_interp_stat[1], wr64_interp_stat[2],
                    wr64_interp_stat[3], wr64_interp_stat[4], wr64_interp_stat[5], wr64_interp_stat[6], wr64_interp_stat[7], wr64_interp_stat[8]);
    for (i = 0; i < 4; i++) port_log_always("WR %u rider %d has %05X mode %d %d, %.0f from the craft\n", hh_pollcount, i, (unsigned)c->rider[i].has, c->rider[i].mode[0], c->rider[i].mode[1],
                                                    sqrtf(wi_dist2(c->rider[i].limb[0], c->rider[i].limb[WI_HIPS])));
    for (i = 0; i < c->nobj; i++) if (c->obj[i].count) port_log_always("WO %u obj %d loads %d key %08X view %d T %.0f %.0f %.0f pair %d mode %d\n", hh_pollcount, i, c->obj[i].count, (unsigned)c->obj[i].key, c->obj[i].view,
                                                    c->obj[i].root[3][0], c->obj[i].root[3][1], c->obj[i].root[3][2], c->obj[i].pair, c->obj[i].mode);
    for (i = 0; i < c->nprim; i++) { const WiPrim *q = &c->prim[i]; const WiVert *v = &c->vert[q->v];
        port_log_always("WP %u prim %d n%d a%d at %d %d %d vel %.0f %.0f %.0f pair %d off %.0f %.0f %.0f\n", hh_pollcount, i, q->n, v->c[3], v->x, v->y, v->z, q->vel[0], q->vel[1], q->vel[2], q->pair, q->off[0], q->off[1], q->off[2]); }
    for (i = 0; i < c->nload; i++) {
        const WiLoad *l = &c->load[i];
        if (l->v < 0 || (l->w1 >> 24 == 3 && l->obj == -1)) continue;
        port_log_always("WV %u %08X %d", hh_pollcount, (unsigned)l->w1, l->n);
        for (k = 0; k < l->n; k++) { const WiVert *v = &c->vert[l->v + k]; port_log_always(" %d,%d,%d,%d,%d,%d,%d,%d,%d", v->x, v->y, v->z, v->s, v->t, v->c[0], v->c[1], v->c[2], v->c[3]); }
        port_log_always("\n");
    }
}

/* The spray: triangles and squares in the game's buffer, packed anew each frame, so the place in the buffer says nothing
 * and the nearest one before is another drop (new ones come where the old ones were). What holds: a drop's texture
 * corners stay, its alpha falls by exactly 24 (the splashes' 32) a frame, and drops born together drift together. So one
 * is looked for where its own speed takes it, then where its neighbours' takes it, then where most of its age agree. */
static float wi_prim_d(const WiFrame *c, const WiFrame *p, const WiPrim *a, const WiPrim *b, const float *vel, float max)
{
    const WiVert *va = &c->vert[a->v], *vb = &p->vert[b->v];
    float d = 0;
    int k;
    for (k = 0; k < a->n && d < max; k++) {
        const float x = va[k].x - vb[k].x - vel[0], y = va[k].y - vb[k].y - vel[1], z = va[k].z - vb[k].z - vel[2];
        d += x * x + y * y + z * z;
    }
    return d;
}
static inline int wi_prim_may(const WiFrame *c, const WiFrame *p, const WiPrim *a, const WiPrim *b)
{
    int now, was;
    if (b->kind != a->kind || b->pair >= 0) return 0;
    now = c->vert[a->v].c[3]; was = p->vert[b->v].c[3];
    return now == (was > a->fade ? was - a->fade : 0);
}
static inline float wi_near2(const float *a, const float *b, const float *v)
{
    const float x = a[0] - b[0] - v[0], y = a[1] - b[1] - v[1], z = a[2] - b[2] - v[2];
    return x * x + y * y + z * z;
}

static void wi_pair_spray(WiFrame *c, WiFrame *p)
{
    static short best[WI_PRIMS], back[WI_PRIMS];
    static float bcost[WI_PRIMS], kcost[WI_PRIMS];
    static const float none[3];
    int i, j, k, pass;
    for (j = 0; j < p->nprim; j++) p->prim[j].pair = -1;
    for (pass = 0; pass < 5; pass++) { /* 0 its own speed, 1 and 2 the nearest found drop's, 3 the common drift, 4 again its neighbours' */
        const float tol = pass == 0 ? 18.0f : 25.0f;
        for (j = 0; j < p->nprim; j++) { back[j] = -1; kcost[j] = 1e30f; }
        for (i = 0; i < c->nprim; i++) {
            WiPrim *a = &c->prim[i];
            float vel[3] = { 0, 0, 0 }, nd = 300.0f * 300.0f;
            int have = pass == 0;
            best[i] = -1; bcost[i] = 1e30f;
            if (a->pair >= 0) continue;
            if (pass == 3) { /* which way did most of those near it, as old as it, go? */
                int most = 1;
                float md = 1e30f;
                for (j = 0; j < p->nprim; j++) {
                    float d[3], e = 0;
                    int i2, j2, n = 1;
                    if (!wi_prim_may(c, p, a, &p->prim[j]) || wi_near2(a->at, p->prim[j].at, none) > 90.0f * 90.0f) continue;
                    for (k = 0; k < 3; k++) { d[k] = a->at[k] - p->prim[j].at[k]; e += d[k] * d[k]; }
                    for (i2 = 0; i2 < c->nprim; i2++) {
                        const WiPrim *q = &c->prim[i2];
                        if (i2 == i || q->pair >= 0 || c->vert[q->v].c[3] != c->vert[a->v].c[3] || q->fade != a->fade || wi_near2(q->at, a->at, none) > 200.0f * 200.0f) continue;
                        for (j2 = 0; j2 < p->nprim; j2++)
                            if (j2 != j && wi_prim_may(c, p, q, &p->prim[j2]) && wi_near2(q->at, p->prim[j2].at, d) < 9.0f * 9.0f) { n++; break; }
                    }
                    if (n > most || (n == most && n > 1 && e < md)) { most = n; md = e; have = 1; memcpy(vel, d, sizeof vel); }
                }
            } else if (pass > 0)
                for (j = 0; j < c->nprim; j++) {
                    const WiPrim *q = &c->prim[j];
                    float d;
                    if (q->pair < 0) continue;
                    d = wi_near2(q->at, a->at, none);
                    if (d < nd) { nd = d; memcpy(vel, q->vel, sizeof vel); have = 1; }
                }
            if (!have) continue;
            for (j = 0; j < p->nprim; j++) {
                float d;
                if (!wi_prim_may(c, p, a, &p->prim[j])) continue;
                d = wi_prim_d(c, p, a, &p->prim[j], pass ? vel : p->prim[j].vel, bcost[i] > kcost[j] ? bcost[i] : kcost[j]);
                if (d < bcost[i]) { bcost[i] = d; best[i] = (short)j; }
                if (d < kcost[j]) { kcost[j] = d; back[j] = (short)i; }
            }
        }
        for (i = 0; i < c->nprim; i++) {
            WiPrim *a = &c->prim[i];
            j = best[i];
            if (j < 0 || back[j] != i || bcost[i] > (float)a->n * tol * tol) continue;
            a->pair = (short)j; p->prim[j].pair = (short)i;
            for (k = 0; k < 3; k++) a->vel[k] = a->at[k] - p->prim[j].at[k];
        }
    }
    for (i = 0; i < c->nprim; i++) { /* the new ones: with the nearest craft; the rest stay as they are */
        WiPrim *a = &c->prim[i];
        float bd = 250.0f * 250.0f;
        int r;
        if (a->pair >= 0) { wr64_interp_stat[4]++; continue; }
        wr64_interp_stat[5]++;
        if (c->vert[a->v].c[3] != 255) continue;
        for (r = 0; r < 4; r++) {
            const WiRider *x = &c->rider[r];
            float d;
            if (!(x->has & 1) || x->mode[0] == 0) continue;
            d = wi_near2(x->limb[0][3], a->at, none);
            if (d >= bd) continue;
            bd = d;
            for (k = 0; k < 3; k++) { a->off[k] = p->rider[r].limb[0][3][k] - x->limb[0][3][k]; a->vel[k] = -0.65f * a->off[k]; }
        }
    }
}

/* the whole list, once: the frame it makes, and who is who in the one before */
static void wi_scan(const Gfx *dl)
{
    WiFrame *const c = &wi_f[wi_cur], *const p = &wi_f[wi_cur ^ 1];
    uintptr_t seg[16];
    int r;
    c->nload = c->nvert = c->ntri = c->nview = c->nobj = c->nprim = 0;
    c->valid = 0;
    for (r = 0; r < 4; r++) c->rider[r].has = 0;
    memset(c->vhead, -1, sizeof c->vhead);
    memset(wi_s.slot, -1, sizeof wi_s.slot);
    memcpy(wi_s.p, rsp.P_matrix, sizeof wi_s.p);
    memcpy(wi_s.mv[0], rsp.modelview_matrix_stack[0], sizeof wi_s.mv[0]);
    wi_s.depth = 0; wi_s.serial = 1; wi_s.seen = 0; wi_s.view = 0; wi_s.obj = -1; wi_s.limb = 0;
    wi_s.persp = rsp.is_persp;
    memcpy(seg, rsp_segments, sizeof seg);
    wi_scan_dl(dl, 0);
    memcpy(rsp_segments, seg, sizeof seg);
    wr64_interp_stat[0] += (unsigned)c->nload;
    if (p->valid) { wi_pair_riders(c, p); wi_pair_objects(c, p); wi_pair_spray(c, p); }
    wi_log(c);
}

/* ---- drawing ---- */
/* the picture's matrices for the objects that go as a whole */
static void wi_carries(void)
{
    WiFrame *const c = &wi_f[wi_cur];
    const WiFrame *const p = &wi_f[wi_cur ^ 1];
    int i, r;
    for (r = 0; r < 4; r++) {
        WiRider *a = &c->rider[r];
        const int by = a->has & p->rider[r].has & 1u << WI_HIPS ? WI_HIPS : 0;
        if (a->mode[0]) wi_carry(a->carry[0], p->rider[r].limb[0], a->limb[0], wi_t);
        if (a->mode[1]) wi_carry(a->carry[1], p->rider[r].limb[by], a->limb[by], wi_t);
    }
    for (i = 0; i < c->nobj; i++)
        if (c->obj[i].count && c->obj[i].mode == 2) wi_carry(c->obj[i].carry, p->obj[c->obj[i].pair].root, c->obj[i].root, wi_t);
}

/* A vertex load under a perspective view, at t < 1: sets the matrices (rsp.MP_matrix and the model-view top, the caller
 * puts them back) and changes xv / wi_ob to the in-between vertices. */
static int wi_vertex(const void *cmd, uint32_t w1, int n, Vtx *xv)
{
    static float ob[64][3];
    WiFrame *const c = &wi_f[wi_cur], *const p = &wi_f[wi_cur ^ 1];
    float (*const mv)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];
    const WiLoad *l = NULL;
    float m[4][4];
    int i, k;
    if (wi_pseen != wi_pserial) { /* a new view */
        wi_pseen = wi_pserial;
        wi_view_ok = 0;
        k = wi_vk++;
        if (p->valid && k < c->nview && k < p->nview) {
            if (wi_view_near(p->view[k], c->view[k])) {
                wi_view_ok = 1;
                wi_mix_view(wi_vp, p->view[k], c->view[k], wi_t);
            } else wr64_interp_stat[7]++;
        }
    }
    if (wi_t >= 1.0f || !wi_view_ok) return 0;
    for (k = wi_at; k < c->nload; k++) /* the scan's entry: the loads come in its order, less the culled ones */
        if (c->load[k].cmd == cmd && memcmp(c->load[k].m, mv, sizeof c->load[k].m) == 0) { l = &c->load[k]; wi_at = k + 1; break; }
    if (l == NULL) wr64_interp_stat[8]++;
    if (l == NULL || l->obj == -1) memcpy(m, wi_vp, sizeof m);
    else {
        if (l->obj <= -2) {
            const int r = -2 - l->obj, g = l->limb >= WI_CRAFT;
            const WiRider *a = &c->rider[r];
            if (a->mode[g] == 1 && memcmp(a->limb[l->limb], l->m, sizeof l->m) == 0) { wi_mix(mv, p->rider[r].limb[l->limb], l->m, wi_t); wr64_interp_stat[1]++; }
            else if (a->mode[g] == 1) { float q[4][4]; wi_carry(q, p->rider[r].limb[l->limb], a->limb[l->limb], wi_t); gfx_matrix_mul(mv, l->m, q); }
            else if (a->mode[g] == 2) gfx_matrix_mul(mv, l->m, a->carry[g]);
        } else {
            const WiObj *o = &c->obj[l->obj];
            if (o->mode == 1) { wi_mix(mv, p->load[p->obj[o->pair].first + (int)(l - &c->load[o->first])].m, l->m, wi_t); wr64_interp_stat[1]++; }
            else if (o->mode == 2) gfx_matrix_mul(mv, l->m, o->carry);
        }
        gfx_matrix_mul(m, mv, wi_vp);
    }
    memcpy(rsp.MP_matrix, m, sizeof m);
    if (l == NULL || l->v < 0) return 1;
    if (l->obj == -1 && w1 >> 24 == 3) { /* the water */
        for (i = 0; i < n; i++) {
            Vtx_t *v = &xv[i].v;
            float o[7];
            ob[i][0] = v->ob[0]; ob[i][1] = v->ob[1]; ob[i][2] = v->ob[2];
            if (wi_water_at(p, v->ob[0], v->ob[2], o)) {
                ob[i][1] = o[0] + (v->ob[1] - o[0]) * wi_t;
                v->tc[0] = (short)(o[1] + (v->tc[0] - o[1]) * wi_t);
                v->tc[1] = (short)(o[2] + (v->tc[1] - o[2]) * wi_t);
                for (k = 0; k < 4; k++) v->cn[k] = (uint8_t)(o[3 + k] + (v->cn[k] - o[3 + k]) * wi_t + 0.5f);
            } else wr64_interp_stat[6]++;
        }
        wi_ob = (const float (*)[3])ob;
        return 1;
    }
    for (i = 0; i < n; i++) { ob[i][0] = xv[i].v.ob[0]; ob[i][1] = xv[i].v.ob[1]; ob[i][2] = xv[i].v.ob[2]; }
    if (l->pair >= 0) { /* the spray */
        int at = l->pair;
        for (i = 0; i < n && at < c->nprim; at++) {
            const WiPrim *a = &c->prim[at];
            if (a->v != l->v + i) break;
            for (k = 0; k < a->n; k++, i++) {
                Vtx_t *v = &xv[i].v;
                if (a->pair >= 0) {
                    const WiVert *q = &p->vert[p->prim[a->pair].v + k];
                    ob[i][0] = q->x + (v->ob[0] - q->x) * wi_t;
                    ob[i][1] = q->y + (v->ob[1] - q->y) * wi_t;
                    ob[i][2] = q->z + (v->ob[2] - q->z) * wi_t;
                    v->cn[3] = (uint8_t)(q->c[3] + (v->cn[3] - q->c[3]) * wi_t + 0.5f);
                } else {
                    ob[i][0] += a->off[0] * (1.0f - wi_t); ob[i][1] += a->off[1] * (1.0f - wi_t); ob[i][2] += a->off[2] * (1.0f - wi_t);
                }
            }
        }
        wi_ob = (const float (*)[3])ob;
        return 1;
    }
    for (k = p->vhead[wi_hash(w1)]; k >= 0; k = p->vnext[k]) /* the wakes: rows of points behind each craft, in their own places */
        if (p->load[k].w1 == w1 && p->load[k].n == n && p->load[k].obj == -1 && l->obj == -1) {
            const WiVert *const q = &p->vert[p->load[k].v];
            const int lit = (rsp.geometry_mode & G_LIGHTING) != 0;
            int ds, dt, j;
            for (i = 0; i < n; i++) {
                const int dx = xv[i].v.ob[0] - q[i].x, dy = xv[i].v.ob[1] - q[i].y, dz = xv[i].v.ob[2] - q[i].z, da = xv[i].v.cn[3] - q[i].c[3];
                if (dx > 200 || dx < -200 || dy > 200 || dy < -200 || dz > 200 || dz < -200 || da > 64 || da < -64) return 1;
            }
            /* a texture that runs along wraps by whole repeats: taken out by the first vertex */
            ds = xv[0].v.tc[0] - q[0].s; dt = xv[0].v.tc[1] - q[0].t;
            ds = (ds >= 0 ? ds + 512 : ds - 512) / 1024 * 1024;
            dt = (dt >= 0 ? dt + 512 : dt - 512) / 1024 * 1024;
            for (i = 0; i < n; i++) {
                Vtx_t *v = &xv[i].v;
                ob[i][0] = q[i].x + (v->ob[0] - q[i].x) * wi_t;
                ob[i][1] = q[i].y + (v->ob[1] - q[i].y) * wi_t;
                ob[i][2] = q[i].z + (v->ob[2] - q[i].z) * wi_t;
                v->tc[0] = (short)(q[i].s + ds + (v->tc[0] - q[i].s - ds) * wi_t);
                v->tc[1] = (short)(q[i].t + dt + (v->tc[1] - q[i].t - dt) * wi_t);
                if (!lit) for (j = 0; j < 4; j++) v->cn[j] = (uint8_t)(q[i].c[j] + (v->cn[j] - q[i].c[j]) * wi_t + 0.5f);
            }
            wi_ob = (const float (*)[3])ob;
            break;
        }
    return 1;
}

/* hh_gfx.c: before a list is drawn: the picture lies at t (1: the game's own); on 0: no recording */
void wr64_interp_begin(int on, float t, const void *dl)
{
    if (!on) {
        if (wi_on) wi_f[0].valid = wi_f[1].valid = 0;
        wi_on = 0; wi_t = 1.0f; wi_scanned = 0;
        return;
    }
    wi_on = 1; wi_t = t;
    if (!wi_scanned) { wi_scan((const Gfx *)dl); wi_scanned = 1; }
    if (t < 1.0f && wi_f[wi_cur ^ 1].valid) wi_carries();
    wi_pserial = 1; wi_pseen = 0; wi_view_ok = 0; wi_vk = 0; wi_at = 0;
}
/* after the last picture of a list: it is the previous one now */
void wr64_interp_end(void)
{
    if (!wi_on || !wi_scanned) return; /* every picture left out: no frame of it (the one before is still the nearest) */
    wi_f[wi_cur].valid = 1;
    wi_grid(&wi_f[wi_cur]);
    wi_cur ^= 1;
    wi_scanned = 0;
    wi_t = 1.0f;
}
/* no previous frame (a state load, a gap) */
void wr64_interp_forget(void) { wi_f[0].valid = wi_f[1].valid = 0; wi_scanned = 0; }
