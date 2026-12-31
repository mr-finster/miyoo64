/**
 * Software rasterizer backend for the handheld / desktop port.
 *
 * Consumes the screen-space vertices beckerd's gfx_pc.c now emits (after the CPU
 * projection restored in gfx_emit_vertex): a 24-byte psp_fast_t {float u,v; RGBA
 * color; float x,y,z}, x/y in pixels, z in 0..1, u/v in texels, color packed 8888.
 *
 * Implements struct GfxRenderingAPI gfx_soft_api plus the texman / gfx_scegu
 * helpers gfx_pc.c calls directly (a thin compat layer over this cache/state).
 * Correctness-first: bounding-box edge-function rasterizer, nearest sampling,
 * affine u/v (the pipeline is already post-perspective-divide, like the PSP GU).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "savestate.h"
#include "../port.h"
extern u32 port_time_us(void);
extern void port_log(const char *fmt, ...);
#define PROF_BEGIN() const u32 _pt0 = port_time_us()
#define PROF_END(slot) PORT_PROF_ADD(slot, port_time_us() - _pt0)
#include <math.h>

#include <PR/gbi.h>
#include "gfx_pc.h"
#include "gfx_cc.h"
#include "gfx_rendering_api.h"

/* GU pixel formats (values match gfx_pc.c's compat defines / pspgu.h). */
#define GU_PSM_5551 1
#define GU_PSM_8888 3

/* Vertex as emitted by gfx_pc.c (must match psp_fast_t byte layout, incl. the
 * non-PSP invw field used for perspective-correct texturing). */
typedef struct { float u, v; uint8_t r, g, b, a; float x, y, z; float invw; } SoftVtx;

/* -------------------------------------------------------------- framebuffer --- */
/* Current target (aliases of the native or internal buffers, see the frame
 * section). All excluded from savestates: they describe live allocations. */
static uint32_t *sFB SAVESTATE_EXCLUDE;  /* ARGB8888 (malloc'd -- keep live over load) */
static uint16_t *sZB SAVESTATE_EXCLUDE;  /* 0..65535, larger = farther (malloc'd) */
static int sW SAVESTATE_EXCLUDE, sH SAVESTATE_EXCLUDE;
static uint32_t *sNatFB SAVESTATE_EXCLUDE; /* native target (defined with the frame section) */


/* -------------------------------------------------------------- textures --- */
enum { WRAP_REPEAT = 0, WRAP_CLAMP = 1, WRAP_MIRROR = 2 };
#define MAX_TEXTURES 4096
#define TEXARENA_SZ  (12 * 1024 * 1024) /* generous on 64 MB; tighten later */

typedef struct {
    const void *px;     /* is16 ? uint16 RGBA5551 : uint32 ARGB8888, w*h */
    int w, h;
    int wrap_s, wrap_t;
    bool valid;
    bool is16;          /* device round 10: 5551 stored 16-bit, not expanded */
} SoftTex;

/* Texture arena + table excluded from savestates: 12 MB would bloat every
 * state, and the cache is flushed on load so textures re-import from the
 * restored course data anyway. Byte-addressed: the N64's RGBA16/CI textures
 * (the road/kart/scenery fill that dominates the memory-bound raster) are
 * stored 16-bit rather than expanded to 32-bit, halving their cache
 * footprint; IA/I textures stay 32-bit ARGB. */
static SoftTex sTex[MAX_TEXTURES] SAVESTATE_EXCLUDE;
/* Heap, not a static array: a named section is PROGBITS even when zero-
 * initialised, so the arena was 12 MB of zeros in the ELF (M6: the shipped
 * zip is code only and should be ~1 MB). Allocated once in gfx_soft_init. */
static uint8_t *sTexArena SAVESTATE_EXCLUDE;
static size_t sArenaUsed SAVESTATE_EXCLUDE; /* bytes */

/* RGBA5551 (a<<15|b<<10|g<<5|r, gfx_pc's layout) -> ARGB8888. 5->8 bits by
 * replication (x<<3|x>>2): cheap, and we are trading a cache miss for a few
 * ALU ops on a memory-bound path, so it is a clear win. */
static inline uint32_t unpack5551(uint16_t c) {
    const uint32_t r5 = c & 0x1f, g5 = (c >> 5) & 0x1f, b5 = (c >> 10) & 0x1f;
    /* Place x<<3 in each byte, then OR in all three x>>2 replication nibbles
     * with one shift+mask (bits 19-23 >> 5 land in 16-18, etc.; the lanes can't
     * cross because each byte's low 3 bits are still zero). Alpha is branchless:
     * -(c>>15) is 0 or all-ones. Bit-identical to the per-channel form. */
    uint32_t out = (r5 << 19) | (g5 << 11) | (b5 << 3);
    out |= (out >> 5) & 0x00070707u;
    return out | ((uint32_t)-(int32_t)(c >> 15) & 0xFF000000u);
}
/* unpack5551 as two table lookups, one per byte of the texel: every output
 * bit depends on one byte only (r5 and alpha sit in one byte each, b5 in the
 * other, and G's replication splits cleanly: with g5 = gl | gh<<3, the byte
 * gl<<3 | gl>>2 | gh<<6 | gh<<1 has no overlapping terms), so
 * unpack5551(c) == lut[c & 0xff] | lut[256 + (c >> 8)] for all 65536 c
 * (checked exhaustively). 5 ops instead of 11 on the raster's hottest path.
 * Filled once in gfx_soft_init. */
static uint32_t sUnpackLut[512] SAVESTATE_EXCLUDE;
static void unpack_lut_init(void) {
    for (int x = 0; x < 256; x++) {
        sUnpackLut[x] = unpack5551((uint16_t)x);
        sUnpackLut[256 + x] = unpack5551((uint16_t)(x << 8));
    }
}
/* TEX32 (device A/B): expand 16-bit textures to 8888 at upload, so the pixel
 * loops never unpack (bit-identical: the same unpack5551, done once per
 * texel) at the cost of twice the arena bytes and cache footprint. 1 = every
 * 16-bit texture, 2 = only small ones (<= TEX32_SMALL texels: the course and
 * kart textures most pixels sample, while menus/backdrops stay 16-bit). Build
 * default PORT_TEX32 (0 unless set); MK64_TEX32=0/1/2 overrides at run time. */
#ifndef PORT_TEX32
#define PORT_TEX32 0
#endif
#define TEX32_SMALL 4096
static int tex32_mode(void) {
    static int mode SAVESTATE_EXCLUDE = -1;
    if (mode < 0) { const char *e = getenv("MK64_TEX32"); mode = (e && e[0] >= '0' && e[0] <= '2') ? e[0] - '0' : PORT_TEX32; }
    return mode;
}
/* Whether a 16-bit texture of this many texels is stored expanded. */
static bool tex32_expand(size_t texels) {
    const int m = tex32_mode();
    return m == 1 || (m == 2 && texels <= TEX32_SMALL);
}
/* One texel as ARGB8888 from either storage format. */
static inline uint32_t texel_at(const void *px, bool is16, int idx) {
    if (!is16) return ((const uint32_t *)px)[idx];
    const uint32_t c = ((const uint16_t *)px)[idx];
    return sUnpackLut[c & 0xff] | sUnpackLut[256 + (c >> 8)];
}
/* Ids are handed out from 1 and recycled on every cache reset (texman_clear):
 * gfx_pc drops its whole node pool on a reset and asks for fresh ids, so a
 * monotonic counter ran out (4096) after ~25 arena resets -- every later
 * texture got id 0, never uploaded, and drew as a white block. Long sessions
 * hit it around the 4-minute mark; it looked like save states "slowly
 * corrupting textures" because those were the long sessions. */
static uint32_t sNextTexId SAVESTATE_EXCLUDE = 1; /* 0 = none */
/* Every upload stamps its id with a fresh generation (ids are recycled by texman_clear), so a
 * cache keyed by id + generation (the span skip's alpha rows) never reads a replaced texture. */
static uint32_t sTexGen[MAX_TEXTURES] SAVESTATE_EXCLUDE, sTexGenNext SAVESTATE_EXCLUDE;
static uint32_t sBoundTex[2] SAVESTATE_EXCLUDE;   /* per tile */
static int sTexUploadTile SAVESTATE_EXCLUDE;      /* tile targeted by the next upload (select_texture) */

static inline uint32_t argb(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static uint32_t gfx_soft_new_texture(void) {
    if (sNextTexId >= MAX_TEXTURES) return 0;
    return sNextTexId++;
}

static void gfx_soft_select_texture(int tile, uint32_t texture_id) {
    if (tile < 0 || tile > 1) return;
    sBoundTex[tile] = texture_id;
    sTexUploadTile = tile;
}

/* type: GU_PSM_8888 (RGBA bytes) or GU_PSM_5551 (u16). 5551 is stored 16-bit
 * as-is; 8888 is normalised to ARGB8888. */
static void gfx_soft_upload_texture(const uint8_t *buf, int width, int height, unsigned int type) {
    PROF_BEGIN();
    uint32_t id = sBoundTex[sTexUploadTile];
    if (id == 0 || id >= MAX_TEXTURES || width <= 0 || height <= 0) return;
    const size_t n = (size_t)width * height;
    const bool src16 = (type == GU_PSM_5551);
    const bool is16 = src16 && !tex32_expand(n);
    const size_t bytes = ((n * (is16 ? 2 : 4)) + 15u) & ~(size_t)15; /* keep 16-byte alignment */
    if (sArenaUsed + bytes > TEXARENA_SZ) {
        /* Never wrap in place: older SoftTex entries point into the arena and
         * would alias. gfx_pc checks texman_can_hold() before importing and
         * does a coordinated cache flush (gfx_texture_cache_reset ->
         * texman_clear) under pressure, so landing here means a direct-call
         * upload raced past that check — drop the upload and say so. */
        static int sFullLogs;
        if (sFullLogs < 8) { sFullLogs++; port_log("gfx_soft: tex arena full, dropping %dx%d upload\n", width, height); }
        return;
    }
    void *dst = &sTexArena[sArenaUsed];
    sArenaUsed += bytes;
    if (is16) {
        memcpy(dst, buf, n * 2); /* store 5551 verbatim, unpacked lazily at fetch */
    } else if (src16) {
        uint32_t *d = (uint32_t *)dst; const uint16_t *s16 = (const uint16_t *)buf;
        for (size_t i = 0; i < n; i++) d[i] = unpack5551(s16[i]);
    } else { /* GU_PSM_8888: RGBA bytes -> ARGB8888 */
        uint32_t *d = (uint32_t *)dst;
        for (size_t i = 0; i < n; i++) d[i] = argb(buf[i*4+0], buf[i*4+1], buf[i*4+2], buf[i*4+3]);
    }
    sTex[id].px = dst; sTex[id].is16 = is16; sTex[id].w = width; sTex[id].h = height; sTex[id].valid = true;
    sTexGen[id] = ++sTexGenNext;
    { /* MK64_TEXDUMP=<dir>: every upload as RGB PPM + alpha PGM (debug). */
        static const char *sTd; static int sTdInit;
        if (!sTdInit) { sTdInit = 1; sTd = getenv("MK64_TEXDUMP"); }
        if (sTd) {
            static int sTdN; char path[512];
            snprintf(path, sizeof(path), "%s/tex_%04d_id%u_%dx%d.ppm", sTd, sTdN, id, width, height);
            FILE *f = fopen(path, "wb");
            if (f) { fprintf(f, "P6\n%d %d\n255\n", width, height); for (size_t i = 0; i < n; i++) { uint32_t p = texel_at(dst, is16, (int)i); uint8_t c[3] = { (uint8_t)(p >> 16), (uint8_t)(p >> 8), (uint8_t)p }; fwrite(c, 1, 3, f); } fclose(f); }
            snprintf(path, sizeof(path), "%s/tex_%04d_id%u_%dx%d_a.pgm", sTd, sTdN, id, width, height);
            f = fopen(path, "wb");
            if (f) { fprintf(f, "P5\n%d %d\n255\n", width, height); for (size_t i = 0; i < n; i++) { uint8_t a = (uint8_t)(texel_at(dst, is16, (int)i) >> 24); fwrite(&a, 1, 1, f); } fclose(f); }
            sTdN++;
        }
    }
    PROF_END(PROF_TEX);
}

static void gfx_soft_set_sampler_parameters(int tile, bool linear, uint32_t cms, uint32_t cmt) {
    (void)linear;
    if (tile < 0 || tile > 1) return;
    uint32_t id = sBoundTex[tile];
    if (id && id < MAX_TEXTURES) {
        /* Same mapping as gfx_scegu's gfx_cm_to_opengl: CLAMP -> clamp, everything
         * else (incl. G_TX_MIRROR — the mirror copy is baked in doubled) -> repeat. */
        sTex[id].wrap_s = (cms & G_TX_CLAMP) ? WRAP_CLAMP : WRAP_REPEAT;
        sTex[id].wrap_t = (cmt & G_TX_CLAMP) ? WRAP_CLAMP : WRAP_REPEAT;
    }
}


/* Per-pixel wrap with the power-of-two mask hoisted (mask = size-1, else -1).
 * REPEAT on a power-of-two size is one AND -- the common case for N64
 * textures; CLAMP two compares. Only odd sizes/MIRROR take the slow path. */
static inline int wrapf(int c, int size, int mode, int mask) {
    if (mode == WRAP_REPEAT) {
        if (mask >= 0) return c & mask;
        c %= size; if (c < 0) c += size; return c;
    }
    return c < 0 ? 0 : (c >= size ? size - 1 : c); /* WRAP_CLAMP (MIRROR unreachable) */
}
static inline int pow2mask(int size) { return (size > 0 && (size & (size - 1)) == 0) ? size - 1 : -1; }
/* float texel coordinate -> 16.16, clamped so the shift never overflows */
static inline int32_t to_fix16(float f) {
    if (f > 16000.0f) f = 16000.0f; else if (f < -16000.0f) f = -16000.0f;
    return (int32_t)(f * 65536.0f);
}
/* MK64_SPANCVT (default off since v1.5.0, no device gain measured; the final speed sweep, 2026-10-04; ARM only, 1 = on, ab = alternate per PERF
 * window; spancvt= in mk64_display.cfg): every 16-pixel span converts its texel u/v and steps (to_fix16, four a span)
 * and its depth to fixed point, and each clamped the float first: two float compares each, every one a VMRS that
 * waits for the VFP pipeline to drain on the A7 -- ~10 a span. The same value comes from converting first and clamping
 * the integer: the VFP's vcvt saturates (and gives 0 for NaN), the product is monotonic, and the clamp bounds
 * (16000 * 65536 and 65535 * 256 * {-1, 2}) are exact floats, so for every input, NaN and infinities included,
 * clamp_int(vcvt(f * k)) == vcvt(clamp_float(f) * k). The x86 proxy keeps the float clamps (its conversion does not
 * saturate), so the ARM sweep under qemu-arm is this switch's proof. */
#if defined(__arm__)
static int sSpanCvt SAVESTATE_EXCLUDE = -1;
static inline int32_t vcvt_s32(float f) { /* the VFP's saturating conversion, spelled out (no UB for the compiler) */
    __asm__("vcvt.s32.f32 %0, %0" : "+t"(f));
    int32_t r;
    memcpy(&r, &f, sizeof(r));
    return r;
}
static inline int32_t to_fix16_i(float f) {
    const int32_t c = vcvt_s32(f * 65536.0f);
    return c > 1048576000 ? 1048576000 : c < -1048576000 ? -1048576000 : c; /* +-16000 << 16 */
}
static inline int32_t z_fix_i(float zf) {
    const int32_t c = vcvt_s32(zf * (65535.0f * 256.0f));
    return c > 33553920 ? 33553920 : c < -16776960 ? -16776960 : c; /* [-1, 2] * 65535 * 256 */
}
#endif
/* float -> int32 as the device's VFP converts (vcvt saturates, NaN gives 0), so the x86 proxy
 * agrees with it where a plain cast is undefined: a near-degenerate triangle's colour step can
 * reach ~1e10 in 16.16, and x86's cvttss2si gives INT_MIN there (make PLAT=pc UBSAN=1 finds it). */
static inline int32_t sat_i32(float f) {
    return f != f ? 0 : f >= 2147483648.0f ? INT32_MAX : f <= -2147483648.0f ? INT32_MIN : (int32_t)f;
}

/* 3D bilinear filtering (menu "3D FILTER: SMOOTH"; off by default). uf/vf are
 * 16.16 texel coordinates at the pixel centre; sample the 2x2 texel
 * neighbourhood offset by half a texel and blend by the fractions. */
int gfx_soft_bilinear SAVESTATE_EXCLUDE = 1; /* default SMOOTH (bilinear); 0 = SHARP nearest */
/* The magnified-only bilinear gate (round 13): 1 = nearest on minified (distant) surfaces, 4-tap where a
 * texel covers >= ~1 px. P17 (round 2, kit k1.2) turns it off for every textured pixel bilinear: on
 * DKR the gate's border flashed floors (-31% flicker, +3.7% instructions), but in MK64 it cost +6.5%
 * qemu instructions on DK and moved no flicker (+-0%), and the user wants no speed lost (2026-09-25):
 * MK64 keeps the gate. MK64_MAGBILIN=0: every pixel bilinear (A/B; distant surfaces smoother, as z64). */
int gfx_soft_magbilin SAVESTATE_EXCLUDE = 1;
/* (internal area) / (native area): the magnified-only test measures screen
 * area in the 3D target's pixels, but what the eye sees is the native upscale,
 * so at 80% 3D RES a texel that covers 0.8 internal px covers a whole native
 * px and should still be bilinear. 1.0 when unified. Set with the targets. */
static float sGateScale SAVESTATE_EXCLUDE = 1.0f;
uint64_t gfx_soft_span_px SAVESTATE_EXCLUDE; /* 3D span pixels this window (overdraw proxy) */
uint64_t gfx_soft_tris SAVESTATE_EXCLUDE;   /* 3D triangles rasterized this window (setup proxy) */
/* Lerp two 8-bit channels packed in bits 0-7 and 16-23 of x/y by f (0..255).
 * Bit-identical to the per-channel  a + (((b-a)*f) >> 8)  used before: since
 * 256*a is a multiple of 256, floor((256a + (b-a)f)/256) == a + floor((b-a)f/256)
 * -- and here every term is non-negative and each lane's sum <= 255*256, so
 * nothing carries between lanes. */
static inline uint32_t lerp2(uint32_t x, uint32_t y, int f) {
    return ((x * (uint32_t)(256 - f) + y * (uint32_t)f) >> 8) & 0x00FF00FFu;
}
/* GCC declined to inline the old struct-pointer version (it was a 1.3KB
 * separate function with a full register-save prologue per bilinear pixel);
 * scalar params + the packed lerps make it small, always_inline pins it. */
static inline __attribute__((always_inline)) uint32_t
bilerp(const void *px, bool i16, int w, int h, int ws, int wt, int32_t uf, int32_t vf, int mu, int mv) {
    const int32_t su = uf - 0x8000, sv = vf - 0x8000;
    const int iu0 = wrapf(su >> 16, w, ws, mu), iu1 = wrapf((su >> 16) + 1, w, ws, mu);
    const int iv0 = wrapf(sv >> 16, h, wt, mv), iv1 = wrapf((sv >> 16) + 1, h, wt, mv);
    const int fu = (su >> 8) & 0xff, fv = (sv >> 8) & 0xff;
    const int b0 = iv0 * w, b1 = iv1 * w;
    const uint32_t a = texel_at(px, i16, b0 + iu0), b = texel_at(px, i16, b0 + iu1);
    const uint32_t c = texel_at(px, i16, b1 + iu0), d = texel_at(px, i16, b1 + iu1);
    /* even lanes = B,R ; odd lanes = G,A (shifted down 8) */
    const uint32_t te = lerp2(a & 0x00FF00FFu, b & 0x00FF00FFu, fu), to = lerp2((a >> 8) & 0x00FF00FFu, (b >> 8) & 0x00FF00FFu, fu);
    const uint32_t ue = lerp2(c & 0x00FF00FFu, d & 0x00FF00FFu, fu), uo = lerp2((c >> 8) & 0x00FF00FFu, (d >> 8) & 0x00FF00FFu, fu);
    return lerp2(te, ue, fv) | (lerp2(to, uo, fv) << 8);
}

/* The sprite span skip (round 3; the GoldenEye port ac941f3 via the DKR port 49840aa): a blended span
 * whose every texel tap reads alpha 0 draws nothing, so it is skipped whole. Exact: such a pixel's
 * texel alpha is 0, so its alpha (the texel's, or texel x shade) is 0 and the alpha reject (fa <
 * amin, amin >= 8) drops it before any colour or depth write -- the z test before it only reads.
 * raster_tri takes it only there: blended, the alpha from the texture, no constant fog alpha in its
 * place. Nearest samples too: floor(u) is one of bilinear's taps floor(u - 0.5) and the next, so the
 * box below covers both. Per texture, each row's first and last texel with alpha != 0, keyed by id
 * and generation. MK64_SPANSKIP=0: off; MK64_SPANSKIP_CENSUS=1: the totals at exit. */
#define AROWS_N 256  /* direct-mapped by texture id (64 thrashed on the karts' frames: 2137 -> 460 scans on DK) */
#define AROWS_K 7    /* row ranges up to 64 */
#define AROWS_H 64   /* the tallest texture tried (every sprite span MK64 skips is on one <= 64 rows) */
/* lo[k][y] / hi[k][y]: the first / last texel with alpha != 0 over rows y .. y + 2^k - 1 (a sparse
 * table: any run of up to 64 rows is two lookups). A row with none has lo = w, hi = -1. */
typedef struct { uint32_t id, gen; int w, h; bool never; int16_t lo[AROWS_K][AROWS_H], hi[AROWS_K][AROWS_H]; } AlphaRows;
static AlphaRows sARows[AROWS_N] SAVESTATE_EXCLUDE;
static int sSpanSkip SAVESTATE_EXCLUDE = -1;
uint64_t gfx_soft_spanskip_spans SAVESTATE_EXCLUDE, gfx_soft_spanskip_px SAVESTATE_EXCLUDE, gfx_soft_spanskip_scans SAVESTATE_EXCLUDE;
uint64_t gfx_soft_spanskip_tried SAVESTATE_EXCLUDE;
static void spanskip_census(void) {
    port_log_always("SPANSKIP %s: %llu of %llu spans, %llu px skipped; %llu texture scans\n", sSpanSkip ? "on" : "off",
                    (unsigned long long)gfx_soft_spanskip_spans, (unsigned long long)gfx_soft_spanskip_tried,
                    (unsigned long long)gfx_soft_spanskip_px, (unsigned long long)gfx_soft_spanskip_scans);
}
static void queue_drain(void); /* the picture queue (hh_rowq.h): everything given to it is drawn */
static unsigned sARowsUse[AROWS_N] SAVESTATE_EXCLUDE; /* the queue (its number) that a table was last given to */
static unsigned queue_epoch(void);
static const AlphaRows *alpha_rows(uint32_t id, const SoftTex *t) {
    if (__builtin_expect(sSpanSkip < 0, 0)) {
        const char *e = getenv("MK64_SPANSKIP"); sSpanSkip = !(e && e[0] == '0');
        if ((e = getenv("MK64_SPANSKIP_CENSUS")) && e[0] == '1') atexit(spanskip_census);
    }
    if (!sSpanSkip || id == 0 || id >= MAX_TEXTURES || t->w > 4096 || t->h > AROWS_H) return NULL;
    AlphaRows *r = &sARows[id % AROWS_N], *const r2 = &sARows[(id % AROWS_N) ^ (AROWS_N / 2)];
    if (r2->id == id) r = r2;
    if (r->id == id && r->gen == sTexGen[id] && r->w == t->w && r->h == t->h) { sARowsUse[r - sARows] = queue_epoch(); return r->never ? NULL : r; }
    if (sARowsUse[r - sARows] == queue_epoch()) { /* the picture queue may draw with the table in this place: the other one, or wait */
        if (sARowsUse[r2 - sARows] != queue_epoch()) r = r2; else queue_drain();
    }
    sARowsUse[r - sARows] = queue_epoch();
    r->id = id; r->gen = sTexGen[id]; r->w = t->w; r->h = t->h;
    gfx_soft_spanskip_scans++;
    bool never = true; /* every row opaque from its first column to its last: no box can clear */
    for (int y = 0; y < t->h; y++) {
        int lo = t->w, hi = -1;
        for (int x = 0; x < t->w; x++)
            if (texel_at(t->px, t->is16, y * t->w + x) >> 24) { if (x < lo) lo = x; hi = x; }
        r->lo[0][y] = (int16_t)lo; r->hi[0][y] = (int16_t)hi;
        if (lo != 0 || hi != t->w - 1) never = false;
    }
    r->never = never;
    if (never) return NULL;
    for (int k = 1; k < AROWS_K; k++) {
        const int half = 1 << (k - 1);
        for (int y = 0; y + (1 << k) <= t->h; y++) {
            const int16_t a = r->lo[k - 1][y], b = r->lo[k - 1][y + half];
            const int16_t c = r->hi[k - 1][y], d = r->hi[k - 1][y + half];
            r->lo[k][y] = a < b ? a : b; r->hi[k][y] = c > d ? c : d;
        }
    }
    return r;
}
/* The texel range [lo, hi] as the sampler wraps it (wrapf): one or two ranges in out[], 0 = unknown. */
static inline __attribute__((always_inline)) int wrap_range(int lo, int hi, int size, int mode, int out[4]) {
    if (mode == WRAP_CLAMP) {
        out[0] = lo < 0 ? 0 : (lo >= size ? size - 1 : lo);
        out[1] = hi < 0 ? 0 : (hi >= size ? size - 1 : hi);
        return 1;
    }
    if (mode != WRAP_REPEAT) return 0;
    if (lo >= 0 && hi < size) { out[0] = lo; out[1] = hi; return 1; }
    if (hi - lo + 1 >= size) { out[0] = 0; out[1] = size - 1; return 1; }
    const int m = size - 1; /* a power of two wraps with a mask (as wrapf), the rest with % */
    const int a = (size & m) == 0 ? (lo & m) : ((lo % size) + size) % size, b = (size & m) == 0 ? (hi & m) : ((hi % size) + size) % size;
    if (a <= b) { out[0] = a; out[1] = b; return 1; }
    out[0] = a; out[1] = size - 1; out[2] = 0; out[3] = b;
    return 2;
}
/* The hull of the alpha != 0 texels over rows [y0, y1] (<= 64 rows): two table lookups. */
static inline __attribute__((always_inline)) void rows_hull(const AlphaRows *r, int y0, int y1, int *lo, int *hi) {
    const int n = y1 - y0 + 1, k = 31 - __builtin_clz((unsigned)n), y2 = y1 - (1 << k) + 1;
    const int a = r->lo[k][y0], b = r->lo[k][y2], c = r->hi[k][y0], d = r->hi[k][y2];
    *lo = a < b ? a : b; *hi = c > d ? c : d;
}
/* Every texel tap of span pixels 0..n-1, at (uf + i duf, vf + i dvf), reads alpha 0? The taps lie in
 * the box of the end pixels' 2x2 neighbourhoods (the coordinates step linearly along the span), taken
 * with int64 end points so a span whose steps wrap int32 is never skipped; a box over more than 64
 * rows is not tried. Exact wherever it says clear (the hull holds every alpha != 0 texel of those
 * rows). */
static bool span_clear(const AlphaRows *r, int32_t uf, int32_t vf, int32_t duf, int32_t dvf, int n, int ws, int wt) {
    int32_t ub, vb;
    if (__builtin_expect((uint32_t)(duf + (1 << 26)) < (1u << 27) && (uint32_t)(dvf + (1 << 26)) < (1u << 27), 1)) {
        /* |step| < 2^26 over <= 15 steps, from |uf|, |vf| <= 16000 << 16 (to_fix16): no int32 overflow */
        ub = uf + duf * (n - 1); vb = vf + dvf * (n - 1);
    } else {
        const int64_t u2 = (int64_t)uf + (int64_t)duf * (n - 1), v2 = (int64_t)vf + (int64_t)dvf * (n - 1);
        if (u2 < (int64_t)INT32_MIN + 0x8000 || u2 > INT32_MAX || v2 < (int64_t)INT32_MIN + 0x8000 || v2 > INT32_MAX) return false;
        ub = (int32_t)u2; vb = (int32_t)v2;
    }
    const int ulo = ((uf < ub ? uf : ub) - 0x8000) >> 16, uhi = (((uf < ub ? ub : uf) - 0x8000) >> 16) + 1;
    const int vlo = ((vf < vb ? vf : vb) - 0x8000) >> 16, vhi = (((vf < vb ? vb : vf) - 0x8000) >> 16) + 1;
    const int w = r->w, h = r->h;
    int lo, hi;
    if (__builtin_expect(vlo >= 0 && vhi < h && ulo >= 0 && uhi < w, 1)) { /* inside: no wrap either way */
        if (vhi - vlo + 1 > 64) return false;
        rows_hull(r, vlo, vhi, &lo, &hi);
        return hi < lo || uhi < lo || ulo > hi;
    }
    int cr[4], rr[4];
    const int nc = wrap_range(ulo, uhi, w, ws, cr), nr = wrap_range(vlo, vhi, h, wt, rr);
    if (nc == 0 || nr == 0) return false;
    for (int k = 0; k < nr; k++) {
        const int y0 = rr[2 * k], y1 = rr[2 * k + 1];
        if (y1 - y0 + 1 > 64) return false;
        rows_hull(r, y0, y1, &lo, &hi);
        if (hi < lo) continue;
        for (int j = 0; j < nc; j++) if (!(cr[2 * j + 1] < lo || cr[2 * j] > hi)) return false;
    }
    return true;
}

/* -------------------------------------------------------------- shaders --- */
/* Per-channel texel use, derived from the combiner (device round 6b): the
 * cloud sprites are I4 textures used ONLY for alpha -- RGB = SHADE (white).
 * Multiplying the texel's grey intensity into RGB painted the soft edge grey. */
struct ShaderProgram { uint32_t shader_id; struct CCFeatures cc; bool rgb_tex, rgb_in, a_tex, a_in, rgb_texa, rgb_decal; };
#define MAX_SHADERS 64
static struct ShaderProgram sShaders[MAX_SHADERS];
static int sNumShaders;
static struct ShaderProgram *sCurShader;

static bool gfx_soft_z_is_from_0_to_1(void) { return true; }
static void gfx_soft_unload_shader(struct ShaderProgram *old) { if (sCurShader == old || !old) sCurShader = NULL; }
static void gfx_soft_load_shader(struct ShaderProgram *p) { sCurShader = p; }
static struct ShaderProgram *gfx_soft_create_and_load_new_shader(uint32_t shader_id) {
    struct ShaderProgram *p = &sShaders[sNumShaders < MAX_SHADERS ? sNumShaders++ : MAX_SHADERS - 1];
    p->shader_id = shader_id;
    gfx_cc_get_features(shader_id, &p->cc);
    p->rgb_tex = p->rgb_in = p->a_tex = p->a_in = p->rgb_texa = p->rgb_decal = false;
    for (int i = 0; i < 4; i++) {
        const int c0 = p->cc.c[0][i], c1 = p->cc.c[1][i];
        if (c0 == SHADER_TEXEL0 || c0 == SHADER_TEXEL1) p->rgb_tex = true;
        if (c0 == SHADER_TEXEL0A) { p->rgb_tex = true; p->rgb_texa = true; }
        if (c0 >= SHADER_INPUT_1 && c0 <= SHADER_INPUT_4) p->rgb_in = true;
        if (c1 == SHADER_TEXEL0 || c1 == SHADER_TEXEL0A || c1 == SHADER_TEXEL1) p->a_tex = true;
        if (c1 >= SHADER_INPUT_1 && c1 <= SHADER_INPUT_4) p->a_in = true;
    }
    /* (TEXEL0 - X) * TEXEL0_ALPHA + X = the texture decaled over input X by its
     * own alpha (G_CC_BLENDRGBA, the Sherbet Land penguin eyes; gfx_pc hands
     * us X as the vertex colour). Replacing the texel RGB with its alpha drew
     * every opaque eye texel white -- no pupils. */
    {
        const uint8_t *c = p->cc.c[0];
        if (c[0] == SHADER_TEXEL0 && c[2] == SHADER_TEXEL0A && c[1] == c[3] && c[1] >= SHADER_INPUT_1 && c[1] <= SHADER_INPUT_4) {
            p->rgb_decal = true;
            p->rgb_texa = false;
        }
    }
    sCurShader = p;
    return p;
}
static struct ShaderProgram *gfx_soft_lookup_shader(uint32_t shader_id) {
    for (int i = 0; i < sNumShaders; i++) if (sShaders[i].shader_id == shader_id) return &sShaders[i];
    return NULL;
}
static void gfx_soft_shader_get_info(struct ShaderProgram *p, uint8_t *num_inputs, bool used_textures[2]) {
    *num_inputs = p->cc.num_inputs;
    used_textures[0] = p->cc.used_textures[0];
    used_textures[1] = p->cc.used_textures[1];
}

/* -------------------------------------------------------------- state --- */
static bool sDepthTest = true, sDepthMask = true, sZDecal, sUseAlpha;
static int sVpX, sVpY, sVpW, sVpH;
static int sScX0, sScY0, sScX1, sScY1;
static bool sTexAdd;       /* texel x shade + sAddR/G/B (gfx_pc gfx_cc_tint; the GE's ADD was texel + shade) */
static int sAddR, sAddG, sAddB;
/* Per-pixel fog (gfx_pc fog_px): the vertex alpha is the fog factor; the pixel goes to
 * lerp(colour, sFogR/G/B, factor) after the combine, as the RDP's cycle-1 fog blend does.
 * sFogA >= 0: the combiner's constant alpha (PRIM/ENV, 0/1), which the factor displaced. */
static bool sFogPx;
static int sFogR, sFogG, sFogB, sFogA = -1;
/* (X - Y) * TEXEL0 + Y with Y a constant (gfx_pc: the particle combiner): the
 * texel lerps from Y = sLerpR/G/B (texel 0) to the shade colour, which carries X. */
static bool sTexLerp;
static bool sEdgeOpaque SAVESTATE_EXCLUDE; /* gfx_soft_set_edge_opaque */
static bool sOwnTri SAVESTATE_EXCLUDE;     /* gfx_soft_set_own_edges (MK64_FILLRULE) */
static int sLerpR, sLerpG, sLerpB;

static void gfx_soft_set_depth_test(bool d) { sDepthTest = d; }
static void gfx_soft_set_depth_mask(bool m) { sDepthMask = m; }
static void gfx_soft_set_zmode_decal(bool d) { sZDecal = d; }
static void gfx_soft_set_use_alpha(bool a) { sUseAlpha = a; }
extern int gfx_trace_frames;
static void gfx_soft_set_viewport(int x, int y, int w, int h) {
    sVpX=x; sVpY=y; sVpW=w; sVpH=h;
    if (gfx_trace_frames > 0) port_log("  soft: viewport %d,%d %dx%d (target %dx%d %s)\n", x, y, w, h, sW, sH, sFB == sNatFB ? "native" : "internal");
}
static void gfx_soft_set_scissor(int x, int y, int w, int h) {
    sScX0 = x < 0 ? 0 : x; sScY0 = y < 0 ? 0 : y;
    sScX1 = (x + w > sW) ? sW : x + w; sScY1 = (y + h > sH) ? sH : y + h;
    if (gfx_trace_frames > 0) port_log("  soft: scissor %d,%d %dx%d -> [%d,%d)x[%d,%d) (target %dx%d)\n", x, y, w, h, sScX0, sScX1, sScY0, sScY1, sW, sH);
}

/* -------------------------------------------------------------- raster --- */
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
/* port_ifloorf/port_iceilf (port.h) replace floorf/ceilf (libm calls on
 * ARMv7). fmin3/fmax3 avoid fminf/fmaxf, whose NaN semantics force a call; the
 * coords here are finite (bounded by the W_MIN near clip in gfx_pc.c). */
#define ifloorf port_ifloorf
#define iceilf  port_iceilf
static inline float fmin3(float a, float b, float c) { float m = a < b ? a : b; return m < c ? m : c; }
static inline float fmax3(float a, float b, float c) { float m = a > b ? a : b; return m > c ? m : c; }
/* Per-pixel saturating clamps of a fixed-point value: clamp(q >> 16, 0..255)
 * for the 16.16 colours and clamp(q >> 8, 0..65535) for 24.8 z. On ARMv6+ each
 * is ONE branchless USAT with the shift folded in; the C form (what the desktop
 * proxy compiles) is bit-identical by USAT's definition. GCC only pattern-
 * matches the signed-compare shape -- the old ((unsigned)v > 255u) macro
 * compiled to a compare + conditional branch per channel, x4 per pixel. */
#if defined(__ARM_ARCH) && (__ARM_ARCH >= 6) && !defined(__thumb__)
static inline int clamp8_sh16(int32_t q) { int r; __asm__("usat %0, #8, %1, asr #16" : "=r"(r) : "r"(q)); return r; }
static inline int clamp16_sh8(int32_t q) { int r; __asm__("usat %0, #16, %1, asr #8" : "=r"(r) : "r"(q)); return r; }
#else
static inline int clamp8_sh16(int32_t q) { int v = q >> 16; return v < 0 ? 0 : (v > 255 ? 255 : v); }
static inline int clamp16_sh8(int32_t q) { int v = q >> 8;  return v < 0 ? 0 : (v > 65535 ? 65535 : v); }
#endif
/* x/255, exact for 0 <= x <= 65534 (verified exhaustively; the first failure
 * is 65535, which no caller can produce: every input is an 8-bit product or a
 * blend taken under fa < 255). Three barrel-shifted ALU ops instead of a
 * umull by a magic constant that raster_tri had spilled to the stack. */
/* The cross-port speed round (2026-10-07, branch mk64-next2; the SM64 port's six exact speedups, e914b1a), ARM only:
 * MK64_FASTROWS, MK64_SPANVEC, MK64_SHADEPX, MK64_ZSKIP, MK64_WRAPRR (see tri_rows and gfx_soft_span_neon.h's rows),
 * each default 1; 0 = off, ab = off/on every PERF window (main.c port_switch_mode); fastrows= .. wraprr= in
 * mk64_display.cfg. SHADEPX, ZSKIP and WRAPRR live in SPANVEC's rows, and SPANVEC in FASTROWS' rows. Same pixels.
 * MK64_SPEEDBENCH=1 (speedbench=1; on by default in the Bench build, PORT_SPEEDBENCH=1): the PERF windows cycle all
 * on, then each of the five off ("fastrows-off" is the whole round off), one window each, the AB line naming it. */
#if defined(__ARM_NEON)
#ifndef PORT_SPEEDBENCH
#define PORT_SPEEDBENCH 0
#endif
enum { SR_FASTROWS, SR_SPANVEC, SR_SHADEPX, SR_ZSKIP, SR_WRAPRR, SR_N };
static int sSrMode[SR_N] SAVESTATE_EXCLUDE = { -1, -1, -1, -1, -1 };
static int sSrBench SAVESTATE_EXCLUDE;
static const char *const sSrName[SR_N] = { "fastrows", "spanvec", "shadepx", "zskip", "wraprr" };
static void speed_round_read(void) {
    extern int port_switch_mode(const char *env, int cfg, int dflt);
    static const char *const env[SR_N] = { "MK64_FASTROWS", "MK64_SPANVEC", "MK64_SHADEPX", "MK64_ZSKIP", "MK64_WRAPRR" };
#if defined(HANDHELD)
    extern int handheld_cfg_speed(int k);
    for (int i = 0; i < SR_N; i++) sSrMode[i] = port_switch_mode(env[i], handheld_cfg_speed(3 + i), 1);
    sSrBench = port_switch_mode("MK64_SPEEDBENCH", handheld_cfg_speed(8), PORT_SPEEDBENCH) > 0;
#else
    for (int i = 0; i < SR_N; i++) sSrMode[i] = port_switch_mode(env[i], -1, 1);
    sSrBench = port_switch_mode("MK64_SPEEDBENCH", -1, PORT_SPEEDBENCH) > 0;
#endif
}
/* switch i in this PERF window (the bench: window w % (SR_N + 1) == 0 all on, else switch w % (SR_N + 1) - 1 off) */
static inline int speed_round_on(int i) {
    extern int gPortAbPhase, gPortAbWindow;
    if (sSrBench) { const int w = gPortAbWindow % (SR_N + 1); return w != i + 1; }
    return sSrMode[i] == 2 ? gPortAbPhase : sSrMode[i] > 0;
}
#endif
/* main.c's PERF writer: the ARM speed switches set to ab, and the bench window ("" when none) */
int gfx_soft_ab_line(char *buf, int n) {
    int k = 0;
    buf[0] = '\0';
#if defined(__arm__)
    extern int gPortAbPhase, gPortAbWindow;
#define AB_PUT(...) do { if (k < n) { const int w_ = snprintf(buf + k, (size_t)(n - k), __VA_ARGS__); k = w_ < 0 ? k : (k + w_ < n ? k + w_ : n - 1); } } while (0)
    if (sSpanCvt == 2) AB_PUT(" spancvt=%d", gPortAbPhase);
#if defined(__ARM_NEON)
    if (sSrMode[0] >= 0) {
        if (sSrBench) { const int w = gPortAbWindow % (SR_N + 1); AB_PUT(" speed=%s%s", w ? sSrName[w - 1] : "all", w ? "-off" : "-on"); }
        else for (int i = 0; i < SR_N; i++) if (sSrMode[i] == 2) AB_PUT(" %s=%d", sSrName[i], gPortAbPhase);
    }
#endif
#undef AB_PUT
#endif
    (void)n;
    return k;
}
static inline int div255(int x) { return (x + 1 + (x >> 8)) >> 8; }
/* Round 27: the z-tested texture x shade span four pixels at a time in NEON
 * (see gfx_soft_span_neon.h; bit-identical, 8888 power-of-two textures).
 * MK64_NEON=0 keeps the scalar loop (A/B). */
#if defined(__ARM_NEON)
#include "gfx_soft_span_neon.h"
#define GFX_SOFT_NEON_SPAN 1
#ifndef PORT_NEON_MODE
#define PORT_NEON_MODE 1
#endif
/* MK64_NEON=0 scalar, 1 four-pixel spans (round 27), 2 per-pixel rows (the OoT port c935b73) */
static int sNeonMode SAVESTATE_EXCLUDE = -1;
#endif
static inline float edge(const SoftVtx *a, const SoftVtx *b, float px, float py) {
    return (px - a->x) * (b->y - a->y) - (py - a->y) * (b->x - a->x);
}
/* MK64_FILLRULE (2026-10-03; the OoT port a7c4909, the Deku Tree's vision: a one-pixel bright diagonal across
 * Ganondorf's flames): the row solve in raster_tri is biased toward inclusion, and a pixel centre exactly on
 * an edge counts as inside, so a pixel on the edge two triangles share is drawn by both. Opaque, that is
 * invisible; blended, the pixel is blended twice. The RDP without AA_EN writes a pixel only when one fixed
 * sample of it is covered (angrylion blender.c: cvbit, the mask's bit 7), and the edges split the samples
 * exactly, so exactly one triangle draws each pixel. Here, for such draws (gfx_pc: blended or alpha-tested,
 * no AA_EN), each row's ends are decided per pixel by edge functions taken in a canonical vertex order (the
 * lower y, then the lower x, first), so the two triangles of a shared edge compute the same float there and
 * only its sign differs; a centre exactly on the edge goes to the triangle the edge is a left (or top) edge
 * of. Other draws keep the inclusive solve, bit-identical. */
typedef struct { float px, py, ex, ey, sg; bool tie; } OwnEdge;
typedef struct { OwnEdge e[3]; } OwnTri;
static inline void own_edge(OwnEdge *o, const SoftVtx *a, const SoftVtx *b, float s) {
    const bool fwd = a->y < b->y || (a->y == b->y && a->x < b->x);
    const SoftVtx *p = fwd ? a : b, *q = fwd ? b : a;
    o->px = p->x; o->py = p->y; o->ex = q->x - p->x; o->ey = q->y - p->y;
    o->sg = fwd ? s : -s; /* the triangle's inside is where sg * e > 0 */
    o->tie = o->sg * o->ey > 0.0f || (o->ey == 0.0f && o->sg * o->ex < 0.0f); /* left edge, or top (y down) */
}
static inline bool own_px(const OwnTri *t, int x, float py) {
    const float fx = (float)x + 0.5f;
    for (int i = 0; i < 3; i++) {
        const OwnEdge *o = &t->e[i];
        const float e = (fx - o->px) * o->ey - (py - o->py) * o->ex;
        if (!(o->sg * e > 0.0f || (e == 0.0f && o->tie))) return false;
    }
    return true;
}

/* HUD quads at 1:1 (X27, from the SM64 port eb0a164): the unsquished race HUD is drawn one texel a
 * pixel, and the N64 samples it G_TF_POINT, but raster_tri took the 3D path's bilinear, half a texel
 * off, so every 1-texel stroke spread over two pixels at half strength. On the 2D pass, a textured
 * triangle flat on the screen (1/w equal at the corners) stepping 1 texel a pixel along x on one
 * texture axis and none on the other samples nearest; gfx_pc.c puts these on whole pixels (hud_snap).
 * MK64_HUDPIXEL=0: bilinear and the unsnapped placement, as before. */
static bool sPhase3D SAVESTATE_EXCLUDE; /* this batch goes to the 3D target (see the frame section) */
int gfx_soft_hud_box SAVESTATE_EXCLUDE = -1;     /* MK64_HUDFILTER (box_row) */
int gfx_soft_hud_pixel(void) {
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv("MK64_HUDPIXEL"); on = !(e && e[0] == '0'); }
    return on;
}

/* 2D quads drawn smaller than their texture (the text of a time trial's "RACE DATA CANNOT BE SAVED FOR GHOST" at 0.45, the
 * ghost messages and records at 0.6 to 0.8, zoomed menu pictures). More than 2x smaller by area they were read nearest
 * (gfx_soft_magbilin, meant for the distant road): at 2.2 texels a pixel more than half of a letter's columns and rows
 * were left out, strokes missing, others doubled, stepped edges. The N64 filters them. Such a quad reads a copy of its
 * texture in which each texel is the average over the pixel's footprint (its size less what the bilinear read adds), so
 * every column counts, as in the 2D sprites (box_row). Alpha is premultiplied: transparent texels do not darken an edge.
 * Copies are kept by texture, step and format (texture data never changes in place; texman_clear empties this too). 1:1
 * and enlarged quads and everything in 3D are untouched. MK64_QUADBOX=0: off. */
#define SHRUNK_PX (96 * 1024)
#define SHRUNK_N  512
typedef struct { const void *px; uint32_t key; int off; } Shrunk;
static uint32_t *sShrunkPx SAVESTATE_EXCLUDE;
static Shrunk sShrunk[SHRUNK_N] SAVESTATE_EXCLUDE; /* open addressing on the pointer and key */
static int sShrunkUsed SAVESTATE_EXCLUDE, sShrunkCnt SAVESTATE_EXCLUDE, sShrunkOn SAVESTATE_EXCLUDE = -1;
static void queue_drain(void);
static void shrunk_clear(void) { queue_drain(); /* (it may read them) */ sShrunkUsed = sShrunkCnt = 0; memset(sShrunk, 0, sizeof(sShrunk)); }
/* One axis: texel i of n averages [i + 0.5 - bw / 2, i + 0.5 + bw / 2), weights of 256ths summing to 256. */
static int shrunk_taps(int i, float bw, int n, int ws, int *idx, int *wgt) {
    const float a = (float)i + 0.5f - bw * 0.5f, b = a + bw;
    const int i0 = ifloorf(a), i1 = iceilf(b);
    int k = 0, sum = 0, big = 0;
    for (int t = i0; t < i1 && k < 10; t++) {
        const float lo = a > (float)t ? a : (float)t, hi = b < (float)(t + 1) ? b : (float)(t + 1);
        const int w = (int)((hi - lo) / bw * 256.0f + 0.5f);
        if (w <= 0) continue;
        idx[k] = ws == WRAP_REPEAT ? ((t % n) + n) % n : t < 0 ? 0 : t >= n ? n - 1 : t;
        wgt[k] = w; sum += w;
        if (w > wgt[big]) big = k;
        k++;
    }
    if (k == 0) { idx[0] = i; wgt[0] = 256; return 1; }
    wgt[big] += 256 - sum;
    return k;
}
static const uint32_t *tex_shrunk(const SoftTex *t, float su, float sv, bool premul) {
    const int qu = su > 1.05f ? (int)(su * 16.0f + 0.5f) : 16, qv = sv > 1.05f ? (int)(sv * 16.0f + 0.5f) : 16; /* steps of 1/16 */
    const uint32_t key = (uint32_t)qu | (uint32_t)qv << 8 | (uint32_t)premul << 16 | (uint32_t)(t->wrap_s & 3) << 17 | (uint32_t)(t->wrap_t & 3) << 19;
    const int w = t->w, h = t->h;
    if (sShrunkOn < 0) { const char *e = getenv("MK64_QUADBOX"); sShrunkOn = !(e && e[0] == '0'); }
    if (!sShrunkOn || w * h > 128 * 128 || w > 512 || h > 512 || (qu <= 16 && qv <= 16)) return NULL;
    if (!sShrunkPx) { sShrunkPx = malloc(SHRUNK_PX * sizeof(*sShrunkPx)); if (!sShrunkPx) { sShrunkOn = 0; return NULL; } }
    uint32_t i = (((uint32_t)(uintptr_t)t->px >> 4) * 0x9E3779B1u ^ key * 0x85EBCA77u) >> 23; /* 9 bits: SHRUNK_N */
    while (sShrunk[i].px) {
        if (sShrunk[i].px == t->px && sShrunk[i].key == key) return sShrunkPx + sShrunk[i].off;
        i = (i + 1) & (SHRUNK_N - 1);
    }
    if (sShrunkUsed + w * h > SHRUNK_PX || sShrunkCnt >= SHRUNK_N / 2) return shrunk_clear(), tex_shrunk(t, su, sv, premul);
    uint32_t *const out = sShrunkPx + sShrunkUsed;
    static uint16_t row[512][4]; /* one output row's columns averaged down the texture: B G R A, 8.8 */
    const float bu = qu > 21 ? (float)qu / 16.0f - 1.0f : 0.3f, bv = qv > 21 ? (float)qv / 16.0f - 1.0f : 0.3f; /* 1 texel: the bilinear read's */
    for (int y = 0; y < h; y++) {
        int iy[10], wy[10];
        const int ny = qv > 16 ? shrunk_taps(y, bv, h, t->wrap_t, iy, wy) : (iy[0] = y, wy[0] = 256, 1);
        for (int x = 0; x < w; x++) {
            uint32_t c[4] = { 0, 0, 0, 0 };
            for (int k = 0; k < ny; k++) {
                const uint32_t p = texel_at(t->px, t->is16, iy[k] * w + x), a = p >> 24, m = premul ? a + (a >> 7) : 256u;
                c[0] += (p & 0xff) * m / 256u * (uint32_t)wy[k]; c[1] += ((p >> 8) & 0xff) * m / 256u * (uint32_t)wy[k];
                c[2] += ((p >> 16) & 0xff) * m / 256u * (uint32_t)wy[k]; c[3] += a * (uint32_t)wy[k];
            }
            for (int k = 0; k < 4; k++) row[x][k] = (uint16_t)c[k];
        }
        for (int x = 0; x < w; x++) {
            int ix[10], wx[10];
            const int nx = qu > 16 ? shrunk_taps(x, bu, w, t->wrap_s, ix, wx) : (ix[0] = x, wx[0] = 256, 1);
            uint32_t c[4] = { 0, 0, 0, 0 };
            for (int k = 0; k < nx; k++) for (int ch = 0; ch < 4; ch++) c[ch] += (uint32_t)row[ix[k]][ch] * (uint32_t)wx[k];
            const uint32_t a = (c[3] + 32768u) >> 16;
            uint32_t o = a << 24;
            for (int ch = 0; ch < 3; ch++) {
                uint32_t v = !premul ? (c[ch] + 32768u) >> 16 : c[3] < 256u ? 0 : (uint32_t)(((uint64_t)c[ch] * 255u + (c[3] >> 1)) / c[3]);
                o |= (v > 255u ? 255u : v) << (8 * ch);
            }
            out[y * w + x] = o;
        }
    }
    sShrunk[i].px = t->px; sShrunk[i].key = key; sShrunk[i].off = sShrunkUsed;
    sShrunkUsed += w * h; sShrunkCnt++;
    return out;
}
/* A flat 2D quad of two triangles, as the display draws many: *one: it is drawn 1:1; else, if it is upright and drawn smaller, the copy of
 * its texture to read (tex_shrunk). Kept apart so that the picture queue can have the copy made by the game thread before the triangle is given:
 * the core that draws it then only finds it. */
static const uint32_t *quad_shrunk(const SoftTex *tex, const SoftVtx *v0, const SoftVtx *v1, const SoftVtx *v2, float inv_area, bool ua, bool *one) {
    const float iw0 = v0->invw; const bool persp = iw0 > 0.0f; /* (the three are the same) */
    const float uw0 = persp ? v0->u * iw0 : v0->u, uw1 = persp ? v1->u * iw0 : v1->u, uw2 = persp ? v2->u * iw0 : v2->u;
    const float vw0 = persp ? v0->v * iw0 : v0->v, vw1 = persp ? v1->v * iw0 : v1->v, vw2 = persp ? v2->v * iw0 : v2->v;
    const float w0dx = (v2->y - v1->y) * inv_area, w1dx = (v0->y - v2->y) * inv_area, w2dx = (v1->y - v0->y) * inv_area;
    const float uwdx = w0dx*uw0 + w1dx*uw1 + w2dx*uw2, vwdx = w0dx*vw0 + w1dx*vw1 + w2dx*vw2, k = persp ? 1.0f / iw0 : 1.0f;
    const float su = fabsf(uwdx * k * (float)tex->w), sv = fabsf(vwdx * k * (float)tex->h);
    *one = (fabsf(su - 1.0f) <= 0.02f && sv < 1.0f / 64.0f) || (fabsf(sv - 1.0f) <= 0.02f && su < 1.0f / 64.0f);
    if (*one || gfx_soft_hud_box == 0 || !(su > 1.05f || sv > 1.05f || su < 1.0f / 64.0f)) return NULL;
    const float w0dy = (v1->x - v2->x) * inv_area, w1dy = (v2->x - v0->x) * inv_area, w2dy = (v0->x - v1->x) * inv_area;
    const float tu = fabsf((w0dy*uw0 + w1dy*uw1 + w2dy*uw2) * k * (float)tex->w), tv = fabsf((w0dy*vw0 + w1dy*vw1 + w2dy*vw2) * k * (float)tex->h);
    if (sv < 1.0f / 64.0f && tu < 1.0f / 64.0f && su <= 8.0f && tv <= 8.0f) return tex_shrunk(tex, su, tv, ua);
    if (su < 1.0f / 64.0f && tv < 1.0f / 64.0f && tu <= 8.0f && sv <= 8.0f) return tex_shrunk(tex, tu, sv, ua); /* turned by 90 degrees */
    return NULL;
}

/* Span rasterizer. Per row: solve the three half-plane constraints for an
 * x-interval (no per-pixel inside tests), then walk the span with
 * incrementally stepped z / shade / (u/w, v/w, 1/w). Perspective division
 * happens every PERSP_SPAN pixels with linear u,v between (the N64-plugin
 * standard; MK64's ground polygons are huge, so the per-pixel fdiv the old
 * loop did dominated the race profile). Row bases are recomputed from the
 * vertex data each row, so precision stays within one mul-add of exact and
 * shared triangle edges stay crack-free. */
#define PERSP_SPAN 16
#if defined(GFX_SOFT_NEON_SPAN)
#include "hh_fillrow.h"
static int sFillRows SAVESTATE_EXCLUDE = -1; /* MK64_FILLROWS=0: rows without a texture by the plain loop, as before */
#endif
#if defined(GFX_SOFT_NEON_SPAN)
#include "gfx_soft_row_neon.h"
#endif
#if defined(GFX_SOFT_NEON_SPAN)
_Static_assert(SPAN_ROW_PERSP == PERSP_SPAN, "gfx_soft_span_neon.h's rows step PERSP_SPAN pixels a span");
/* MK64_FASTROWS (2026-10-07, branch mk64-next2; the SM64 port SM64_FASTROWS; default 1, ARM): raster_tri's row loop,
 * for the triangles whose spans go to the NEON four-pixel groups (neon_cm), in a small function of its own: raster_tri
 * keeps ~45 values live across its row and span loops and reloaded or spilled most of them every row and span
 * (raster_tri itself was 49% of DK's qemu instructions, the NEON spans 28%). Here each row is one call of a NEON row function
 * (gfx_soft_span_neon.h span_row / span_row_v, picked once per triangle), which draws every span's pixels, its last
 * n & 3 too, as NEON groups (the scalar loop drew those before: the same pixels, NEON == scalar). The row setup is
 * raster_tri's: the same bases, edge solve and snap, the snap's three tests and the row's start values (depth,
 * shade, u/w, v/w, 1/w: 24 multiplies and 16 adds) as NEON lanes, multiply then add, each rounded as the VFP rounds
 * them; the edge kinds (w_i_dx > 0, < 0, == 0) once a triangle. A row whose function refuses a span (span_fits16, a
 * short group before the framebuffer) is handed back to raster_tri's own loop, which finishes it from the state
 * reached; tri_rows takes the next rows again. MK64_FILLRULE's owned edges and the sprite span skip as raster_tri
 * takes them.
 * 0: raster_tri's own loop (and so SPANVEC, SHADEPX, ZSKIP, WRAPRR off). Same pixels. */
typedef struct {
    float32x4_t va0, va1, va2, vb0, vb1, vb2; /* each vertex's {z, r, g, b} and {a, u/w, v/w, 1/w} */
    float32x4_t fa, fb;                       /* flat: {-, r0, g0, b0}, {a0, -, -, -} in place of the sums */
    float e0c, e0x, e0y, e1c, e1x, e1y, e2c, e2x, e2y, inv_area, w0dx, w1dx, w2dx;
    int minx, maxx, sw, persp, flat;
    int ek[3];                                /* each edge's w_i_dx: 0 > 0, 1 < 0, 2 == 0 */
    const OwnTri *own;                        /* MK64_FILLRULE's owned edges, or NULL */
    SpanRowFn fn; SpanCM *k; const SpanRowT *t;
} TriRows;
typedef struct { SpanRowF f; int x, xe, idx; uint32_t px; } TriRowsOut;
/* x < 0.0f for a float that is not NaN, from its bits (no VFP compare: each waits on a vmrs). No value here is NaN:
 * the vertices are finite and the area is not 0. */
static inline int f_neg(float f) { uint32_t u; memcpy(&u, &f, 4); return u > 0x80000000u; }
/* Rows y.. of the triangle, each exactly as raster_tri's loop draws it. Returns maxy when every row is done, else the
 * row whose function refused a span: o holds that row's state there. o->px: the span pixels. */
static inline __attribute__((always_inline)) int
tri_rows_t(const TriRows *T, int y, const int maxy, TriRowsOut *o, const int FLAT, const int OWN) {
    const float e0c = T->e0c, e0x = T->e0x, e0y = T->e0y, e1c = T->e1c, e1x = T->e1x, e1y = T->e1y;
    const float e2c = T->e2c, e2x = T->e2x, e2y = T->e2y, inv_area = T->inv_area;
    const float w0dx = T->w0dx, w1dx = T->w1dx, w2dx = T->w2dx;
    const int minx = T->minx, maxx = T->maxx, ek0 = T->ek[0], ek1 = T->ek[1], ek2 = T->ek[2];
    const float32x4_t D3 = { w0dx, w1dx, w2dx, 0.0f };
    uint32_t px = 0;
    for (; y < maxy; y++) {
        const float py = y + 0.5f;
        const float b0 = (e0c - (py - e0y) * e0x) * inv_area;
        const float b1 = (e1c - (py - e1y) * e1x) * inv_area;
        const float b2 = (e2c - (py - e2y) * e2x) * inv_area;
        int xs = minx, xe = maxx;
        /* raster_tri's solve, as it is there, its ds tests made once per triangle (ek: 0 ds > 0, 1 ds < 0, 2 ds == 0) */
#define TRI_EDGE(EK, BS, DS)                                                                                     \
        if (EK == 0) {                                                                                          \
            if (f_neg(BS)) {                                                                                     \
                float q = -(BS) / (DS) - 1e-5f; if (q > 1e6f) q = 1e6f;                                          \
                const int a = minx + iceilf(q);                                                                  \
                if (a > xs) xs = a;                                                                              \
            }                                                                                                    \
        } else if (EK == 1) {                                                                                   \
            float q = -(BS) / (DS) + 1e-5f; if (q > 1e6f) q = 1e6f;                                              \
            const int a = minx + 1 + ifloorf(q);                                                                 \
            if (a < xe) xe = a;                                                                                  \
        } else if (f_neg(BS)) continue; /* the row outside this edge: nothing (xs = xe there) */
        TRI_EDGE(ek0, b0, w0dx)
        TRI_EDGE(ek1, b1, w1dx)
        TRI_EDGE(ek2, b2, w2dx)
#undef TRI_EDGE
        if (xs >= xe) continue;
        const float32x4_t B3 = vcombine_f32(vset_lane_f32(b1, vdup_n_f32(b0), 1), vset_lane_f32(0.0f, vdup_n_f32(b2), 1));
        float32x4_t W;
        if (OWN) { /* MK64_FILLRULE: the row's ends by the owned-edge test, one pixel either side (raster_tri's) */
            xs = xs > minx ? xs - 1 : minx; xe = xe < maxx ? xe + 1 : maxx;
            while (xs < xe && !own_px(T->own, xs, py)) xs++;
            while (xe > xs && !own_px(T->own, xe - 1, py)) xe--;
            if (xs >= xe) continue;
            W = vmlaq_f32(B3, D3, vdupq_n_f32((float)(xs - minx)));
        } else {
            /* the snap: b_i + (xs - minx) * w_i_dx >= 0 for all three, in three lanes (vmla is not fused: the VFP's sums) */
            for (;;) {
                W = vmlaq_f32(B3, D3, vdupq_n_f32((float)(xs - minx)));
                const uint32x4_t ge = vcgeq_f32(W, vdupq_n_f32(0.0f));
                const uint32x2_t g2 = vpmin_u32(vget_low_u32(ge), vget_high_u32(ge));
                if (vget_lane_u32(vpmin_u32(g2, g2), 0)) break;
                if (++xs >= xe) break;
            }
            if (xs >= xe) continue;
        }
        const int n = xe - xs;
        px += (uint32_t)n;
        /* w0*z0 + w1*z1 + w2*z2 for all eight (W: w0, w1, w2 as raster_tri makes them) */
        float32x4_t A = vmulq_lane_f32(T->va0, vget_low_f32(W), 0), B = vmulq_lane_f32(T->vb0, vget_low_f32(W), 0);
        A = vmlaq_lane_f32(A, T->va1, vget_low_f32(W), 1); B = vmlaq_lane_f32(B, T->vb1, vget_low_f32(W), 1);
        A = vmlaq_lane_f32(A, T->va2, vget_high_f32(W), 0); B = vmlaq_lane_f32(B, T->vb2, vget_high_f32(W), 0);
        if (FLAT) { /* the shade is the vertex colour */
            static const uint32_t ma[4] = { 0, ~0u, ~0u, ~0u }, mb[4] = { ~0u, 0, 0, 0 };
            A = vbslq_f32(vld1q_u32(ma), T->fa, A); B = vbslq_f32(vld1q_u32(mb), T->fb, B);
        }
        SpanRowF rf;
        vst1q_f32(&rf.zf, A); vst1q_f32(&rf.ca, B);
        const float sw = rf.sw;
        rf.rw = T->persp ? ((sw > 1e-12f) ? 1.0f / sw : 0.0f) : 0.0f;
        const int idx = y * T->sw + xs;
        const int d = T->fn(T->k, T->t, &rf, idx, n);
        if (d != n) { o->f = rf; o->x = xs + d; o->xe = xe; o->idx = idx + d; o->px = px; return y; }
    }
    o->px = px;
    return maxy;
}
static int __attribute__((noinline)) tri_rows_f(const TriRows *T, int y, const int maxy, TriRowsOut *o) { return tri_rows_t(T, y, maxy, o, 1, 0); }
static int __attribute__((noinline)) tri_rows_s(const TriRows *T, int y, const int maxy, TriRowsOut *o) { return tri_rows_t(T, y, maxy, o, 0, 0); }
static int __attribute__((noinline)) tri_rows_fo(const TriRows *T, int y, const int maxy, TriRowsOut *o) { return tri_rows_t(T, y, maxy, o, 1, 1); }
static int __attribute__((noinline)) tri_rows_so(const TriRows *T, int y, const int maxy, TriRowsOut *o) { return tri_rows_t(T, y, maxy, o, 0, 1); }
static inline int tri_rows(const TriRows *T, int y, const int maxy, TriRowsOut *o) {
    if (T->own) return T->flat ? tri_rows_fo(T, y, maxy, o) : tri_rows_so(T, y, maxy, o);
    return T->flat ? tri_rows_f(T, y, maxy, o) : tri_rows_s(T, y, maxy, o);
}
#endif

/* Returns the span pixels the triangle produced, or -1 if it was rejected
 * before span setup (the caller keeps the 3D-only profiling counters). */
/* A textured draw whose bound texture isn't valid comes out as a flat block of the combiner's colour
 * (OoT's sunset bar after a texture cache reset). Said on the console a few times a session, so a
 * device run catches it; MK64_UNTEX_CENSUS=1 prints the session's count at exit. Returns NULL. */
uint64_t gfx_soft_untex_draws SAVESTATE_EXCLUDE;
static void untex_census(void) { port_log_always("UNTEX %llu untextured draws\n", (unsigned long long)gfx_soft_untex_draws); }
static const SoftTex *__attribute__((noinline, cold)) untextured(const SoftTex *tex) {
    static int sLogs SAVESTATE_EXCLUDE, sCensus SAVESTATE_EXCLUDE = -1;
    if (sCensus < 0) { const char *e = getenv("MK64_UNTEX_CENSUS"); sCensus = e && e[0] == '1'; if (sCensus) atexit(untex_census); }
    gfx_soft_untex_draws++;
    if (sLogs < 4) {
        sLogs++;
        port_log_always("gfx: untextured draw: tex %u not valid (bound %u/%u, arena %d%%)\n", (unsigned)(tex - sTex),
                        (unsigned)sBoundTex[0], (unsigned)sBoundTex[1], (int)(sArenaUsed * 100 / TEXARENA_SZ));
    }
    return NULL;
}
/* The state a triangle is drawn with, taken when it is given: the picture queue draws it later, and on the other core. In raster_tri the
 * names of the renderer's state are its fields. */
typedef struct {
    uint32_t *fb; uint16_t *zb; int w, h;
    const struct ShaderProgram *sh; const SoftTex *texp; SoftTex tex; uint32_t bound;
    int scX0, scY0, scX1, scY1, vpX, vpY, vpW, vpH;
    int lerpR, lerpG, lerpB, addR, addG, addB, fogR, fogG, fogB, fogA; float gate;
    bool ua, dt, dm, dec, eo, own, tadd, tlerp, fogpx, p3;
} RasterState;
static void raster_state(RasterState *r) {
    r->fb = sFB; r->zb = sZB; r->w = sW; r->h = sH;
    r->sh = sCurShader; r->bound = sBoundTex[0];
    r->texp = sCurShader && sCurShader->cc.used_textures[0] ? &sTex[sBoundTex[0]] : NULL;
    r->scX0 = sScX0; r->scY0 = sScY0; r->scX1 = sScX1; r->scY1 = sScY1; r->vpX = sVpX; r->vpY = sVpY; r->vpW = sVpW; r->vpH = sVpH;
    r->lerpR = sLerpR; r->lerpG = sLerpG; r->lerpB = sLerpB; r->addR = sAddR; r->addG = sAddG; r->addB = sAddB;
    r->fogR = sFogR; r->fogG = sFogG; r->fogB = sFogB; r->fogA = sFogA; r->gate = sGateScale;
    r->ua = sUseAlpha; r->dt = sDepthTest; r->dm = sDepthMask; r->dec = sZDecal; r->eo = sEdgeOpaque; r->own = sOwnTri;
    r->tadd = sTexAdd; r->tlerp = sTexLerp; r->fogpx = sFogPx; r->p3 = sPhase3D;
}
#define RASTER_STATE_NAMES(R)                                                                                       \
    uint32_t *const sFB = (R)->fb; uint16_t *const sZB = (R)->zb; const int sW = (R)->w, sH = (R)->h;                    \
    const struct ShaderProgram *const sCurShader = (R)->sh; const uint32_t sBoundTex[1] = { (R)->bound };                 \
    const int sScX0 = (R)->scX0, sScY0 = (R)->scY0, sScX1 = (R)->scX1, sScY1 = (R)->scY1;                                  \
    const int sVpX = (R)->vpX, sVpY = (R)->vpY, sVpW = (R)->vpW, sVpH = (R)->vpH;                                          \
    const int sLerpR = (R)->lerpR, sLerpG = (R)->lerpG, sLerpB = (R)->lerpB, sAddR = (R)->addR, sAddG = (R)->addG, sAddB = (R)->addB; \
    const int sFogR = (R)->fogR, sFogG = (R)->fogG, sFogB = (R)->fogB, sFogA = (R)->fogA; const float sGateScale = (R)->gate; \
    const bool sUseAlpha = (R)->ua, sDepthTest = (R)->dt, sDepthMask = (R)->dm, sZDecal = (R)->dec, sEdgeOpaque = (R)->eo; \
    const bool sOwnTri = (R)->own, sTexAdd = (R)->tadd, sTexLerp = (R)->tlerp, sFogPx = (R)->fogpx, sPhase3D = (R)->p3;     \
    (void)sBoundTex; (void)sH; (void)sPhase3D
#if defined(MIYOO)
/* The Mini's second core (miyoo_worker.c, the shared miyoo/kit KM2). A 3D triangle with enough rows
 * is drawn by both cores at once: this one draws its even rows (from miny), the worker the odd ones.
 * Exact: each row below is computed from the triangle's constants and its own y alone (the row bases
 * are recomputed per row, nothing steps from one row to the next), so a row comes out the same
 * whichever core draws it, the two shares write disjoint rows of colour and depth, and the triangle
 * is finished (miyoo_worker_wait) before the next one starts. The worker redoes the setup itself, so
 * everything the setup reads is fixed first: this core's setup has already read the lazily set
 * switches, filled the span skip's alpha rows for this texture and logged an untextured draw (the
 * worker's setup only reads them back, and skips the log); what the rows write besides pixels (the
 * pixel count, the span skip's counts) is kept per share and added up after the wait.
 * MK64_THREADS=1 (or threads=1 in mk64_display.cfg): one core, as before (gfx_sdl12.c starts the
 * worker). MK64_SPLIT=<px>: the smallest triangle split, in pixels of area (default RT_SPLIT_PX). */
#include <unistd.h>
#include "miyoo_worker.h"
#include "miyoo_watchdog.h"
#define RT_SPLIT_PX   64  /* below this, the handoff and the worker's setup cost about what they save */
#define RT_SPLIT_ROWS 4
typedef struct {
    int y0, ystep;       /* the rows drawn: miny + y0, then every ystep-th */
    int worker;          /* 1: the worker's share (never splits again, logs nothing) */
    uint64_t sk[3];      /* the span skip's tried / spans / px counts of this share */
    int ya, yb;          /* the picture queue's band: only the lines ya <= y < yb ... */
    int band;            /* ... 1: such a call, 2: its line without the NEON rows (their groups write into the next line's or the last one's pixels) */
    const AlphaRows *arows; /* ... and the texture's table, made when the triangle was given */
} RtShare;
typedef struct { const RasterState *RS; const SoftVtx *v0, *v1, *v2; bool use_z; RtShare sh; int px; } RtJob;
static int sRtMinPx SAVESTATE_EXCLUDE = -1;
static uint32_t sRtTris SAVESTATE_EXCLUDE, sRtSplits SAVESTATE_EXCLUDE; /* the PERF line's split count */
static uint64_t sRtPx SAVESTATE_EXCLUDE, sRtSplitPx SAVESTATE_EXCLUDE;    /* ... and its share of the span pixels */
static int raster_tri_rows(const RasterState *RS, const SoftVtx *v0, const SoftVtx *v1, const SoftVtx *v2, bool use_z, RtShare *sh);
volatile int gMiyooStallWorker SAVESTATE_EXCLUDE; /* MK64_STALL_TEST=worker:<iteration>[:<s>] (main.c): the next split's worker share sleeps <s> s */
static void rt_job(void *arg) {
    RtJob *const j = (RtJob *)arg;
    if (gMiyooStallWorker) { const int s = gMiyooStallWorker; gMiyooStallWorker = 0; for (int i = 0; i < s * 10; i++) usleep(100000); }
    j->px = raster_tri_rows(j->RS, j->v0, j->v1, j->v2, j->use_z, &j->sh);
}
static int raster_tri(const RasterState *RS, const SoftVtx *v0, const SoftVtx *v1, const SoftVtx *v2, bool use_z) {
    RtShare sh = { 0, 1, 0, { 0, 0, 0 }, 0, 0x7fffffff, 0, NULL };
    return raster_tri_rows(RS, v0, v1, v2, use_z, &sh);
}
/* the second core is free for a share of the drawing (gfx_sdl12.c gMiyooPresBlit) */
static inline bool share_ok(void) {
    extern volatile int gMiyooPresBlit;
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv("MK64_PRESALONE"); on = !(e && e[0] == '0'); }
    return miyoo_worker_ready() && !(on && gMiyooPresBlit);
}
/* main.c's PERF line: this window's split triangles and the worker's jobs and sleeps */
int gfx_soft_mt_line(char *buf, int n) {
    { extern int gfx_soft_queue_line(char *buf, int n); const int r = gfx_soft_queue_line(buf, n); if (r) return r; }
    unsigned jobs = 0, sleeps = 0;
    unsigned long long spins = 0;
    miyoo_worker_stats(&jobs, &sleeps, &spins);
    const int r = snprintf(buf, n, " | mt %s split %u/%u tris %.0f%% px, jobs %u, sleeps %u", miyoo_worker_ready() ? "on" : "off",
                           (unsigned)sRtSplits, (unsigned)sRtTris, sRtPx ? 100.0 * (double)sRtSplitPx / (double)sRtPx : 0.0, jobs, sleeps);
    sRtSplits = sRtTris = 0;
    sRtPx = sRtSplitPx = 0;
    return r;
}
#define RASTER_TRI_DEF static int raster_tri_rows(const RasterState *RS, const SoftVtx *v0, const SoftVtx *v1, const SoftVtx *v2, bool use_z, RtShare *sh)
#define RT_UNTEXTURED(t) (sh->worker ? NULL : untextured(t))
#define RT_AROWS(t) (sh->band ? sh->arows : alpha_rows(sBoundTex[0], t))
#define RT_SK_TRIED sh->sk[0]
#define RT_SK_SPANS sh->sk[1]
#define RT_SK_PX    sh->sk[2]
#define RT_Y0 + rt_y0
#define RT_YNEXT y += rt_ystep
#else
#define RASTER_TRI_DEF static int raster_tri(const RasterState *RS, const SoftVtx *v0, const SoftVtx *v1, const SoftVtx *v2, bool use_z)
#define RT_UNTEXTURED(t) untextured(t)
#define RT_AROWS(t) alpha_rows(sBoundTex[0], t)
#define RT_SK_TRIED gfx_soft_spanskip_tried
#define RT_SK_SPANS gfx_soft_spanskip_spans
#define RT_SK_PX    gfx_soft_spanskip_px
#define RT_Y0
#define RT_YNEXT y++
#endif
RASTER_TRI_DEF {
    RASTER_STATE_NAMES(RS);
    float area = edge(v0, v1, v2->x, v2->y);
    if (area == 0.0f) return -1; /* (winding cull happens in gfx_sp_tri1; the GE cull mode is never set here) */

    /* Clip 3D geometry to scissor AND viewport. On N64 the RSP confines
     * geometry to the viewport (guard-band clip) and the RDP scissors to the
     * scissor rect; MK64's results / driver's-points / split-screen scenes
     * render into quadrant viewports and rely on that confinement. We do no
     * RSP clipping, and CONVERT's aspect widening pushes geometry past the
     * quadrant edge, so without the viewport bound the scenes (and their
     * depth-test-free sky pass) bled into neighbouring quadrants -- the
     * clouds/track fragments on the win screen. viewport==full-screen for 1P
     * racing, so this is a no-op there. Texrects (2D path) stay scissor-only,
     * matching the N64 (they bypass the viewport). */
    const bool vp_ok = sVpW > 0 && sVpH > 0;
    const int vpx0 = !vp_ok ? 0    : (sVpX < 0 ? 0 : sVpX);
    const int vpy0 = !vp_ok ? 0    : (sVpY < 0 ? 0 : sVpY);
    const int vpx1 = !vp_ok ? sW   : (sVpX + sVpW > sW ? sW : sVpX + sVpW);
    const int vpy1 = !vp_ok ? sH   : (sVpY + sVpH > sH ? sH : sVpY + sVpH);
    /* mins: a bare (int) truncation equals ifloorf under the >= 0 clamp that
     * follows (they differ only for negative x, which both clamp to 0). */
    int minx = imax(imax(imax((int)fmin3(v0->x, v1->x, v2->x), sScX0), vpx0), 0);
    int maxx = imin(imin(imin(iceilf (fmax3(v0->x, v1->x, v2->x)), sScX1), vpx1), sW);
    int miny = imax(imax(imax((int)fmin3(v0->y, v1->y, v2->y), sScY0), vpy0), 0);
    int maxy = imin(imin(imin(iceilf (fmax3(v0->y, v1->y, v2->y)), sScY1), vpy1), sH);
#if defined(MIYOO)
    if (sh->ya > miny) miny = sh->ya;
    if (sh->yb < maxy) maxy = sh->yb;
#endif
    if (minx >= maxx || miny >= maxy) return -1;
    /* Barycentrics = edge/area with SIGNED area: inside is all-w >= 0 for
     * either winding, no separate sign handling needed. (Divide sits after
     * the bbox reject so off-screen triangles don't pay for it.) */
    const float inv_area = 1.0f / area;

    const SoftTex *tex = RS->texp;
    if (tex && !tex->valid) tex = RT_UNTEXTURED(tex);
    const int tmask_u = tex ? pow2mask(tex->w) : -1, tmask_v = tex ? pow2mask(tex->h) : -1;
    const bool tex_edge = sUseAlpha && sCurShader && sCurShader->cc.opt_texture_edge;
    const bool ztest = use_z && sDepthTest;
    /* Magnified-only bilinear (device round 12, fixed round 13): the 4-tap
     * blend only helps when a texel covers >~1 screen pixel (close/magnified
     * surfaces). On minified surfaces (distant road/jungle) the 4 taps scatter
     * across cache lines for no visible gain, so sample nearest there.
     * Magnified when the screen-space triangle area is >= its TEXEL-space
     * area. u/v here are normalised (texture widths -- the fetch multiplies by
     * tw/th), so the uv cross product must be scaled by tw*th; round 12 forgot
     * that and compared px^2 to normalised^2, i.e. was always bilinear. Both
     * sides are 2x the signed area; the 2.0f bias keeps bilinear until ~2x
     * minified. (Screen area is in internal-target pixels: fine while the 3D
     * target is locked at native; with the res ladder it would want
     * hysteresis.) */
    bool use_bilin = gfx_soft_bilinear && tex;
    if (use_bilin && gfx_soft_magbilin) {
        const float uvcross = (v1->u - v0->u) * (v2->v - v0->v) - (v2->u - v0->u) * (v1->v - v0->v);
        const float scr = area < 0 ? -area : area;
        const float uvc = (uvcross < 0 ? -uvcross : uvcross) * (float)tex->w * (float)tex->h * sGateScale; /* texel^2, in native-px terms */
        use_bilin = scr * 2.0f >= uvc; /* bilinear until ~2x minified */
    }
    const int amin = tex_edge ? 0x55 : 8; /* alpha reject: texture-edge or near-zero (only under sUseAlpha) */
    const int ablend = !(tex_edge && sEdgeOpaque); /* 0: past amin, the pixel's own colour (X12) */
    const bool rgb_tex = tex && sCurShader && sCurShader->rgb_tex, rgb_in = !sCurShader || sCurShader->rgb_in;
    const bool a_tex = tex && sCurShader && sCurShader->a_tex, a_in = !sCurShader || sCurShader->a_in;
    const bool rgb_texa = sCurShader && sCurShader->rgb_texa, rgb_decal = sCurShader && sCurShader->rgb_decal;
    const void *texpx = tex ? tex->px : NULL; bool t16 = tex && tex->is16, shrunk = false;
    /* Flat shade (one vertex colour) skips the per-pixel colour stepping. */
    const bool flat = v0->r == v1->r && v1->r == v2->r && v0->g == v1->g && v1->g == v2->g &&
                      v0->b == v1->b && v1->b == v2->b && v0->a == v1->a && v1->a == v2->a;

    /* Vertex fields as locals (device round 13): the previous row's framebuffer
     * stores are an aliasing barrier under -fno-strict-aliasing, so GCC was
     * reloading -- and ARM->VFP transferring, ~10 stall cycles each -- all 18 of
     * these on EVERY scanline (12 ldrb + 12 vmov + 12 vcvt in the y-loop).
     * uint8->float and float copies are exact, so every use is bit-identical. */
    const float z0 = v0->z, z1 = v1->z, z2 = v2->z;
    const float r0 = v0->r, r1 = v1->r, r2 = v2->r, g0 = v0->g, g1 = v1->g, g2 = v2->g;
    const float bl0 = v0->b, bl1 = v1->b, bl2 = v2->b, a0 = v0->a, a1 = v1->a, a2 = v2->a;
    const float iw0 = v0->invw, iw1 = v1->invw, iw2 = v2->invw;

    const bool persp = tex && iw0 > 0.0f && iw1 > 0.0f && iw2 > 0.0f;
    const float uw0 = persp ? v0->u * iw0 : v0->u, uw1 = persp ? v1->u * iw1 : v1->u, uw2 = persp ? v2->u * iw2 : v2->u;
    const float vw0 = persp ? v0->v * iw0 : v0->v, vw1 = persp ? v1->v * iw1 : v1->v, vw2 = persp ? v2->v * iw2 : v2->v;

    /* Barycentric x-gradients (normalized by the signed area, so inside is
     * simply all-w >= 0 whichever way the triangle winds). */
    const float w0dx = (v2->y - v1->y) * inv_area;
    const float w1dx = (v0->y - v2->y) * inv_area;
    const float w2dx = (v1->y - v0->y) * inv_area;

    /* Per-pixel x-gradients: triangle-invariant, so build them once here rather
     * than rebuilding the identical values on every scanline (was ~24 mul + 16
     * add/row). Values are bit-identical -- same inputs, same order. */
    const float zdx  = w0dx * z0 + w1dx * z1 + w2dx * z2;
    float crdx = w0dx*r0 + w1dx*r1 + w2dx*r2;
    float cgdx = w0dx*g0 + w1dx*g1 + w2dx*g2;
    float cbdx = w0dx*bl0 + w1dx*bl1 + w2dx*bl2;
    float cadx = w0dx*a0 + w1dx*a1 + w2dx*a2;
    const float uwdx = w0dx*uw0 + w1dx*uw1 + w2dx*uw2;
    const float vwdx = w0dx*vw0 + w1dx*vw1 + w2dx*vw2;
    const float swdx = w0dx*iw0 + w1dx*iw1 + w2dx*iw2;
    if (gfx_soft_bilinear && tex && !sPhase3D && iw0 == iw1 && iw1 == iw2 && gfx_soft_hud_pixel()) { /* a 1:1 HUD quad: nearest (X27) */
        bool one;
        const uint32_t *const p = quad_shrunk(tex, v0, v1, v2, inv_area, sUseAlpha, &one);
        if (one) use_bilin = false;
        else if (p) { texpx = p; t16 = false; shrunk = use_bilin = true; } /* drawn smaller, upright: tex_shrunk */
    }
    if (flat) { crdx = cgdx = cbdx = cadx = 0.0f; } /* flat: no per-pixel colour step */
    /* Fixed-point deltas are invariant too (were rebuilt every 16-px span). */
    const int32_t zdq = (int32_t)((zdx < -1.0f ? -1.0f : zdx > 1.0f ? 1.0f : zdx) * (65535.0f * 256.0f));
    const int32_t rdq = sat_i32(crdx * 65536.0f), gdq = sat_i32(cgdx * 65536.0f), bdq = sat_i32(cbdx * 65536.0f), adq = sat_i32(cadx * 65536.0f);

    /* Flat triangles: the shade colour the pixel loop would clamp every pixel
     * (rq = (int32_t)(cr * 65536.0f) with cr == r0 on every row and span, since
     * every colour step is 0), clamped once. */
    const int fsr = clamp8_sh16((int32_t)(r0 * 65536.0f)), fsg = clamp8_sh16((int32_t)(g0 * 65536.0f));
    const int fsb = clamp8_sh16((int32_t)(bl0 * 65536.0f)), fsa = clamp8_sh16((int32_t)(a0 * 65536.0f));

    /* Per-pixel loop reloads these globals/fields otherwise (-fno-strict-aliasing
     * forces a reload after every framebuffer store): pin them to locals. */
    uint32_t *const fbuf = sFB; uint16_t *const zb = sZB;
    const int zbias = sZDecal ? 4 : 0; const bool dmask = sDepthMask, tlerp = sTexLerp, texmix = sTexAdd || rgb_decal || tlerp; /* the rare combines share one test */
    const int lyr = sLerpR, lyg = sLerpG, lyb = sLerpB, kar = sAddR, kag = sAddG, kab = sAddB;
    /* fogged per pixel: only triangles with some fog leave the fast paths (fog sits near the far plane),
     * and every triangle of a constant-alpha draw (sFogA >= 0): the plain loops would read its vertex
     * alpha -- the fog factor, 0 near the camera -- as the pixel's alpha, and a blended draw vanished
     * there (Star Fox, on the fog reference; MK64 has no such draw) */
    const bool fogtri = sFogPx && ((v0->a | v1->a | v2->a) != 0 || sFogA >= 0);
    const int fgr = sFogR, fgg = sFogG, fgb = sFogB, fga = sFogA;
    const bool cm_mod = rgb_tex && rgb_in && !texmix && !rgb_texa && !fogtri; /* texture x shade: see SPAN_LOOP_CM */
    /* the particle lerp alone, blended (CM=2: its own loop, and the NEON span when alpha is texel x shade) */
    const bool cm_lerp = tlerp && rgb_tex && rgb_in && !sTexAdd && !rgb_decal && !rgb_texa && sUseAlpha && !fogtri;
    /* texture x shade, fogged (CM=3: the fogged course geometry, and the NEON span when opaque) */
    const bool cm_fog = fogtri && rgb_tex && rgb_in && !texmix && !rgb_texa;
    const int tw = tex ? tex->w : 0, th = tex ? tex->h : 0;
    const int ws = tex ? tex->wrap_s : 0, wt = tex ? tex->wrap_t : 0;
    /* the sprite span skip (span_clear): blended, the alpha from the texture, and no constant fog
     * alpha in its place; not tried under 24 px wide, where a span's check costs about what it saves */
    const AlphaRows *const arows = (tex && !shrunk && sUseAlpha && a_tex && !(fogtri && fga >= 0) && maxx - minx >= 24) ? RT_AROWS(tex) : NULL;
#if defined(GFX_SOFT_NEON_SPAN)
    if (sNeonMode < 0) {
        const char *e = getenv("MK64_NEON");
        sNeonMode = (e && e[0] >= '0' && e[0] <= '2') ? e[0] - '0' : PORT_NEON_MODE;
#if defined(HANDHELD)
        { extern int handheld_cfg_neon(void); if (!e && handheld_cfg_neon() >= 0) sNeonMode = handheld_cfg_neon(); } /* neon= in the cfg: the device bench */
#endif
    }
    const bool neon_cm = sNeonMode == 1 && tex && ztest && (cm_mod || (cm_lerp && a_tex && a_in) || (cm_fog && !sUseAlpha)) &&
                         !t16 && tmask_u >= 0 && tmask_v >= 0;
    const bool cm_rows = sNeonMode == 2 && tex && ztest && cm_mod;
    CmTri cmt;
    if (cm_rows) {
        const int32_t d[4] = { bdq, gdq, rdq, adq };
        cmt.px = texpx; cmt.w = tw; cmt.h = th; cmt.ws = ws; cmt.wt = wt; cmt.mu = tmask_u; cmt.mv = tmask_v; cmt.t16 = t16;
        cmt.swdx = swdx; cmt.uwdx = uwdx; cmt.vwdx = vwdx; cmt.zdx = zdx;
        cmt.crdx = crdx; cmt.cgdx = cgdx; cmt.cbdx = cbdx; cmt.cadx = cadx;
        cmt.ftw = (float)tw; cmt.fth = (float)th;
        cmt.dacc = vld1q_s32(d); cmt.zdq = zdq; cmt.zbias = zbias;
        cmt.amode = !a_tex ? 2 : !a_in ? 1 : 0; /* OoT numbering: fa = !a_tex ? sa : !a_in ? ta : div255(ta*sa) */
        cmt.amin = amin; cmt.ablend = ablend; cmt.persp = persp; cmt.dmask = dmask; cmt.alpha = sUseAlpha; cmt.bilin = use_bilin;
    }
    SpanCM nk;
    if (neon_cm) {
        nk.fbuf = fbuf; nk.zb = zb; nk.tex = (const uint32_t *)texpx; nk.lw = __builtin_ctz((unsigned)tw);
        if (ws == WRAP_REPEAT) { nk.ulo = INT32_MIN; nk.uhi = INT32_MAX; nk.uand = tw - 1; } else { nk.ulo = 0; nk.uhi = tw - 1; nk.uand = -1; }
        if (wt == WRAP_REPEAT) { nk.vlo = INT32_MIN; nk.vhi = INT32_MAX; nk.vand = th - 1; } else { nk.vlo = 0; nk.vhi = th - 1; nk.vand = -1; }
        nk.zbias = (uint32_t)zbias; nk.dmask = dmask;
        nk.duf = nk.dvf = 0; nk.zdq = zdq; nk.rdq = rdq; nk.gdq = gdq; nk.bdq = bdq; nk.adq = adq;
        nk.fs = (uint32_t)fsb | (uint32_t)fsg << 8 | (uint32_t)fsr << 16 | (uint32_t)fsa << 24;
        nk.amin = (uint32_t)amin; nk.ablend = (uint32_t)ablend; nk.amode = !a_tex ? 0 : (!a_in ? 1 : 2);
        nk.ly = (uint32_t)lyb | (uint32_t)lyg << 8 | (uint32_t)lyr << 16;
        nk.fogc = (uint32_t)fgb | (uint32_t)fgg << 8 | (uint32_t)fgr << 16;
        nk.zskip = 0;
    }
#endif

    /* Row edge bases (device round 13): edge(a,b,fx,py) is
     *   (fx - a.x)*(b.y - a.y) - (py - a.y)*(b.x - a.x)
     * and fx never changes with y, so the first product is a whole-triangle
     * constant and (b.x - a.x) is triangle-invariant. Per row only the second
     * product and the final subtract/scale remain -- the SAME operations in the
     * same order as edge() (bit-identical, still no row-to-row accumulation, so
     * shared edges stay crack-free), minus 12 vertex loads + 9 subs + 3 muls. */
    const float fx = minx + 0.5f;
    const float e0c = (fx - v1->x) * (v2->y - v1->y), e0x = v2->x - v1->x, e0y = v1->y; /* edge(v1,v2) */
    const float e1c = (fx - v2->x) * (v0->y - v2->y), e1x = v0->x - v2->x, e1y = v2->y; /* edge(v2,v0) */
    const float e2c = (fx - v0->x) * (v1->y - v0->y), e2x = v1->x - v0->x, e2y = v0->y; /* edge(v0,v1) */
    uint32_t tri_px = 0; /* span pixels of this triangle (<= 57,600); folded into the global once below */
#if defined(__arm__)
    if (sSpanCvt < 0) { /* MK64_SPANCVT (see vcvt_s32) */
        extern int port_switch_mode(const char *env, int cfg, int dflt);
#if defined(HANDHELD)
        extern int handheld_cfg_spancvt(void);
        sSpanCvt = port_switch_mode("MK64_SPANCVT", handheld_cfg_spancvt(), 0);
#else
        sSpanCvt = port_switch_mode("MK64_SPANCVT", -1, 0);
#endif
    }
    extern int gPortAbPhase;
    const bool spancvt = sSpanCvt == 2 ? gPortAbPhase : sSpanCvt > 0;
#endif
    OwnTri oe; /* MK64_FILLRULE: the owned-edge test (see own_edge) */
    const bool own = sOwnTri;
    if (own) {
        const float s = area > 0.0f ? 1.0f : -1.0f;
        own_edge(&oe.e[0], v1, v2, s); own_edge(&oe.e[1], v2, v0, s); own_edge(&oe.e[2], v0, v1, s);
    }

#if defined(MIYOO)
    /* the handoff (see RtShare): everything above is this triangle's setup, the rows below its draw */
    RtJob job;
    int rt_y0 = sh->y0, rt_ystep = sh->ystep;
    bool rt_split = false;
    if (!sh->worker) {
        sRtTris++;
        if (sRtMinPx < 0) { const char *e = getenv("MK64_SPLIT"); sRtMinPx = e && e[0] ? atoi(e) : RT_SPLIT_PX; }
        rt_split = maxy - miny >= RT_SPLIT_ROWS && (area < 0.0f ? -area : area) >= 2.0f * (float)sRtMinPx && share_ok();
        if (rt_split) {
#if defined(GFX_SOFT_NEON_SPAN)
            if (sSrMode[0] < 0) speed_round_read(); /* MK64_FASTROWS & co: read before the worker's setup reads them */
#endif
            job.RS = RS; job.v0 = v0; job.v1 = v1; job.v2 = v2; job.use_z = use_z; job.px = 0;
            job.sh.y0 = 1; job.sh.ystep = 2; job.sh.worker = 1; job.sh.ya = 0; job.sh.yb = 0x7fffffff; job.sh.band = 0; job.sh.arows = NULL; job.sh.sk[0] = job.sh.sk[1] = job.sh.sk[2] = 0;
            rt_y0 = 0; rt_ystep = 2;
            sRtSplits++;
            miyoo_worker_run(rt_job, &job);
        }
    }
#endif
    int ystart = miny RT_Y0;
#if defined(GFX_SOFT_NEON_SPAN)
    /* MK64_FILLROWS: no texture (the sky's colours in every race, shadows) */
    if (__builtin_expect(sFillRows < 0, 0)) { const char *e = getenv("MK64_FILLROWS"); sFillRows = !(e && e[0] == '0'); }
    const bool fill = !tex && sFillRows > 0 && sNeonMode == 1;
    FillRow fr_t;
    if (fill) {
        const int32_t d[4] = { bdq, gdq, rdq, adq };
        fr_t.dacc = vld1q_s32(d); fr_t.da = (float32x4_t){ cbdx, cgdx, crdx, cadx }; fr_t.zdx = zdx; fr_t.zdq = zdq;
        fr_t.zbias = zbias; fr_t.amin = amin; fr_t.fga = fga; fr_t.flat = flat; fr_t.alpha = sUseAlpha; fr_t.ablend = ablend; fr_t.fog = fogtri; fr_t.dmask = dmask;
        fr_t.fogb = (uint8_t)fgb; fr_t.fogg = (uint8_t)fgg; fr_t.fogr = (uint8_t)fgr;
    }
    /* MK64_FASTROWS: the rows in tri_rows; a row it hands back (a span its row function refused) is finished below
     * from the state it reached, and tri_rows takes the next rows again */
    if (sSrMode[0] < 0) speed_round_read();
#if defined(MIYOO)
    /* not for a triangle shared with the second core: the NEON rows write whole four-pixel groups (masked
     * read-modify-write), and a group at a row's end reaches into the next row, which the other core draws (the
     * worker-on sweep showed even rows lost pixels). A triangle drawn by one core alone takes them as usual. */
    const bool fastrows = neon_cm && speed_round_on(SR_FASTROWS) && rt_ystep == 1 && sh->band != 2;
#else
    const bool fastrows = neon_cm && speed_round_on(SR_FASTROWS);
#endif
    TriRows trr;
    TriRowsOut tro;
    SpanRowT rt;
    bool resume = false;
    if (fastrows) {
        const int vec = speed_round_on(SR_SPANVEC) ? (speed_round_on(SR_SHADEPX) ? 2 : 1) : 0;
        trr.fn = span_row_pick(&nk, cm_mod ? 0 : cm_lerp ? 1 : 2, flat, use_bilin, sUseAlpha, vec,
                               speed_round_on(SR_WRAPRR) && ws == WRAP_REPEAT && wt == WRAP_REPEAT);
        nk.zskip = vec && speed_round_on(SR_ZSKIP) ? 4 : 0;
        rt.m = (float32x4_t){ (float)tw, (float)tw, (float)th, (float)th };
        rt.da = (float32x4_t){ zdx, crdx, cgdx, cbdx }; rt.db = (float32x4_t){ cadx, uwdx, vwdx, swdx };
        rt.swdx = swdx; rt.uwdx = uwdx; rt.vwdx = vwdx; rt.zdx = zdx;
        rt.crdx = crdx; rt.cgdx = cgdx; rt.cbdx = cbdx; rt.cadx = cadx;
        rt.ftw = (float)tw; rt.fth = (float)th; rt.persp = persp;
        trr.va0 = (float32x4_t){ z0, r0, g0, bl0 }; trr.vb0 = (float32x4_t){ a0, uw0, vw0, iw0 };
        trr.va1 = (float32x4_t){ z1, r1, g1, bl1 }; trr.vb1 = (float32x4_t){ a1, uw1, vw1, iw1 };
        trr.va2 = (float32x4_t){ z2, r2, g2, bl2 }; trr.vb2 = (float32x4_t){ a2, uw2, vw2, iw2 };
        trr.fa = (float32x4_t){ 0.0f, r0, g0, bl0 }; trr.fb = (float32x4_t){ a0, 0.0f, 0.0f, 0.0f };
        trr.e0c = e0c; trr.e0x = e0x; trr.e0y = e0y; trr.e1c = e1c; trr.e1x = e1x; trr.e1y = e1y;
        trr.e2c = e2c; trr.e2x = e2x; trr.e2y = e2y; trr.inv_area = inv_area;
        trr.w0dx = w0dx; trr.w1dx = w1dx; trr.w2dx = w2dx;
        trr.minx = minx; trr.maxx = maxx; trr.sw = sW; trr.persp = persp; trr.flat = flat;
        trr.ek[0] = w0dx > 0.0f ? 0 : w0dx < 0.0f ? 1 : 2;
        trr.ek[1] = w1dx > 0.0f ? 0 : w1dx < 0.0f ? 1 : 2;
        trr.ek[2] = w2dx > 0.0f ? 0 : w2dx < 0.0f ? 1 : 2;
        trr.k = &nk; trr.t = &rt; trr.own = own ? &oe : NULL;
        nk.arows = arows; nk.ws = ws; nk.wt = wt;
        ystart = tri_rows(&trr, miny, maxy, &tro); /* (Miyoo: only a triangle one core draws alone, rt_y0 0) */
        tri_px += tro.px;
        resume = ystart < maxy;
    }
#endif
    for (int y = ystart; y < maxy; RT_YNEXT) {
        int x, xe, idx;
        float zf, cr, cg, cb, ca, uw, vw, sw, rw;
#if defined(GFX_SOFT_NEON_SPAN)
        if (resume) { /* the row tri_rows handed back, from where its row function stopped */
            resume = false;
            x = tro.x; xe = tro.xe; idx = tro.idx;
            zf = tro.f.zf; cr = tro.f.cr; cg = tro.f.cg; cb = tro.f.cb; ca = tro.f.ca;
            uw = tro.f.uw; vw = tro.f.vw; sw = tro.f.sw; rw = tro.f.rw;
        } else
#endif
        {
        const float py = y + 0.5f;
        /* Row bases recomputed exactly each row (no row-to-row drift). */
        const float b0 = (e0c - (py - e0y) * e0x) * inv_area;
        const float b1 = (e1c - (py - e1y) * e1x) * inv_area;
        const float b2 = (e2c - (py - e2y) * e2x) * inv_area;

        /* Solve b_i + (x - minx) * w_i_dx >= 0 for the pixel interval. */
        int xs = minx;
        xe = maxx;
        {
            const float bs[3] = { b0, b1, b2 }, ds[3] = { w0dx, w1dx, w2dx };
            for (int i = 0; i < 3; i++) {
                /* Bias both bounds toward inclusion: a 1-px overlap between
                 * neighbouring triangles is invisible, a 1-px crack is not.
                 * The snap loop below restores exactness on the left edge. */
                /* A near-horizontal edge (|ds| ~ 1 ulp) on a large off-screen
                 * polygon makes the quotient ~1e11: the int conversion saturates
                 * to INT_MAX and `minx + 1 + INT_MAX` wrapped negative, so xe
                 * went to INT_MIN and the WHOLE triangle vanished for a frame
                 * (pre-existing; round 13). Clamping the float first is exact
                 * for every quotient that fits and just means "way past the
                 * screen" for the ones that do not. */
                if (ds[i] > 0.0f) {
                    if (bs[i] < 0.0f) {
                        float q = -bs[i] / ds[i] - 1e-5f; if (q > 1e6f) q = 1e6f;
                        int a = minx + iceilf(q);
                        if (a > xs) xs = a;
                    }
                } else if (ds[i] < 0.0f) {
                    float q = -bs[i] / ds[i] + 1e-5f; if (q > 1e6f) q = 1e6f;
                    int a = minx + 1 + ifloorf(q);
                    if (a < xe) xe = a;
                } else if (bs[i] < 0.0f) {
                    xs = xe; /* row entirely outside this edge */
                    break;
                }
            }
        }
        if (xs >= xe) continue;
        if (own) { /* MK64_FILLRULE: the row's ends by the owned-edge test, one pixel either side */
            xs = xs > minx ? xs - 1 : minx; xe = xe < maxx ? xe + 1 : maxx;
            while (xs < xe && !own_px(&oe, xs, py)) xs++;
            while (xe > xs && !own_px(&oe, xe - 1, py)) xe--;
        } else
        /* Snap against rounding from the divisions above so the first pixel
         * really is inside per the linear edge functions. */
        while (xs < xe) {
            const float o = (float)(xs - minx);
            if (b0 + o * w0dx >= 0 && b1 + o * w1dx >= 0 && b2 + o * w2dx >= 0) break;
            xs++;
        }
        if (xs >= xe) continue;
        tri_px += (uint32_t)(xe - xs); /* fill/overdraw proxy (before z-reject) */

        /* Barycentrics at the span start. */
        const float o = (float)(xs - minx);
        float w0 = b0 + o * w0dx;
        float w1 = b1 + o * w1dx;
        float w2 = b2 + o * w2dx;

        zf = w0*z0 + w1*z1 + w2*z2;
        if (flat) { cr = r0; cg = g0; cb = bl0; ca = a0; } /* constant: no barycentric build */
        else { cr = w0*r0 + w1*r1 + w2*r2; cg = w0*g0 + w1*g1 + w2*g2; cb = w0*bl0 + w1*bl1 + w2*bl2; ca = w0*a0 + w1*a1 + w2*a2; }
        uw = w0*uw0 + w1*uw1 + w2*uw2;
        vw = w0*vw0 + w1*vw1 + w2*vw2;
        sw = w0*iw0 + w1*iw1 + w2*iw2;

        idx = y * sW + xs;

        /* 1/w at the span start. The old loop recomputed it every span, but
         * the next span's start w IS this span's end w (same float op), so
         * carry the reciprocal forward: one divide per span instead of two.
         * Only perspective spans need it -- round 12 had hoisted the divides
         * out of that test, so untextured/affine spans paid a vdiv for nothing. */
        rw = 0.0f;
        if (persp) rw = (sw > 1e-12f) ? 1.0f / sw : 0.0f;
#if defined(GFX_SOFT_NEON_SPAN)
        if (cm_rows) { /* the whole row; flat triangles have zero colour steps, so rq.. clamp to the fs* */
            cm_row_neon(&cmt, fbuf + idx, zb + idx, xe - xs, zf, cr, cg, cb, ca, uw, vw, sw, rw);
            continue;
        }
        if (fill) { fill_row(&fr_t, fbuf + idx, ztest ? zb + idx : NULL, xe - xs, zf, (float32x4_t){ cb, cg, cr, ca }); continue; }
#endif
        x = xs;
        }
        while (x < xe) {
            int span = xe - x;
            if (span > PERSP_SPAN) span = PERSP_SPAN;
            const float fspan = (float)span;
            const float sw_b = sw + swdx * fspan;           /* == the old end-of-span  sw += swdx*span */
            float rw_b = 0.0f;
            /* Perspective: exact u,v at span start and end, lerp between. */
            float u_a, v_a, du, dv;
            if (tex) {
                if (persp) {
                    rw_b = (sw_b > 1e-12f) ? 1.0f / sw_b : 0.0f;
                    u_a = uw * rw; v_a = vw * rw;
                    const float nu = (uw + uwdx * fspan) * rw_b - u_a;
                    const float nv = (vw + vwdx * fspan) * rw_b - v_a;
                    /* /16 is an exact power of two: multiplying by 0.0625f is
                     * bit-identical and skips two divides on every full span.
                     * Only the last, partial span still divides. */
                    if (span == PERSP_SPAN) { du = nu * (1.0f / PERSP_SPAN); dv = nv * (1.0f / PERSP_SPAN); }
                    else                    { du = nu / fspan;               dv = nv / fspan; }
                } else {
                    u_a = uw; v_a = vw; du = uwdx; dv = vwdx;
                }
            } else { u_a = v_a = du = dv = 0.0f; }

            /* The pixel loop is integer-only (device round 6): every per-pixel
             * interpolant -- texel u/v, z, r/g/b/a -- steps in fixed point,
             * converted once per 16-pixel span. The float->int conversions
             * and compares that were in the loop stall the Cortex-A7's VFP;
             * z is 24.8 of the 16-bit depth, colours 16.16. */
            int32_t uf = 0, vf = 0, duf = 0, dvf = 0, zq;
#if defined(__arm__)
            if (spancvt) { /* MK64_SPANCVT: the same values without the float compares */
                if (tex) {
                    uf = to_fix16_i(u_a * (float)tw); duf = to_fix16_i(du * (float)tw);
                    vf = to_fix16_i(v_a * (float)th); dvf = to_fix16_i(dv * (float)th);
                }
                zq = z_fix_i(zf);
            } else
#endif
            {
            if (tex) {
                uf = to_fix16(u_a * (float)tw); duf = to_fix16(du * (float)tw);
                vf = to_fix16(v_a * (float)th); dvf = to_fix16(dv * (float)th);
            }
            zq = (int32_t)((zf < -1.0f ? -1.0f : zf > 2.0f ? 2.0f : zf) * (65535.0f * 256.0f));
            }
            int32_t rq = (int32_t)(cr * 65536.0f), gq = (int32_t)(cg * 65536.0f), bq = (int32_t)(cb * 65536.0f), aq = (int32_t)(ca * 65536.0f);

/* BILIN=1: 3-tap-style bilinear (4 texel taps, blended by the 16.16 fraction).
 * Only the 3D world uses it (2D/HUD/text stay nearest -- bilinear blurs text). */
#define FETCH_NEAREST                                                                                  \
                    const int iu = wrapf(uf >> 16, tw, ws, tmask_u);                                    \
                    const int iv = wrapf(vf >> 16, th, wt, tmask_v);                                    \
                    const uint32_t t = texel_at(texpx, t16, iv * tw + iu);
#define FETCH_BILINEAR  const uint32_t t = bilerp(texpx, t16, tw, th, ws, wt, uf, vf, tmask_u, tmask_v);
/* FLAT=1: one shade colour for the whole triangle (fsr..fsa, clamped once per
 * triangle above) -- the four colour accumulators and their steps drop out of
 * the pixel loop, which is what made it spill to the stack (13 ARM registers,
 * ~12 live accumulators + steps). Same values: flat => every step is 0. */
#define COLSTEP_0 , rq += rdq, gq += gdq, bq += bdq, aq += adq
#define COLSTEP_1
/* CM=1: the combiner is plain texture x shade ("modulate": rgb_tex && rgb_in
 * && !texmix && !rgb_texa -- over 90% of textured pixels in a race), so the
 * per-pixel walk of the combine flags (reloaded from the stack, three
 * conditional selects) drops out. CM=0 keeps the general combine. */
#define SPAN_LOOP(TEX, ZTEST, ALPHA, BILIN, FLAT) SPAN_LOOP_CM(TEX, ZTEST, ALPHA, BILIN, FLAT, 0)
#define SPAN_LOOP_CM(TEX, ZTEST, ALPHA, BILIN, FLAT, CM)                                               \
            for (int i = 0; i < span; i++, idx++, uf += duf, vf += dvf, zq += zdq COLSTEP_##FLAT) {     \
                const int uz = clamp16_sh8(zq);                                                         \
                if (ZTEST) { if (uz > zb[idx] + zbias) continue; }                                      \
                const int sr = FLAT ? fsr : clamp8_sh16(rq), sg = FLAT ? fsg : clamp8_sh16(gq);         \
                const int sb = FLAT ? fsb : clamp8_sh16(bq), sa = FLAT ? fsa : clamp8_sh16(aq);         \
                int fr, fg, fb, fa;                                                                     \
                if (TEX) {                                                                              \
                    FETCH_##BILIN                                                                       \
                    const int ta = (t>>24)&0xff;                                                        \
                    const int tr = (CM % 4 == 0 && rgb_texa) ? ta : (t>>16)&0xff, tg = (CM % 4 == 0 && rgb_texa) ? ta : (t>>8)&0xff, tb = (CM % 4 == 0 && rgb_texa) ? ta : t&0xff; \
                    if (CM == 1 || CM == 3) { fr=div255(tr*sr); fg=div255(tg*sg); fb=div255(tb*sb); }   \
                    else if (CM == 2)   { fr=div255(sr*tr + lyr*(255-tr)); fg=div255(sg*tg + lyg*(255-tg)); \
                                          fb=div255(sb*tb + lyb*(255-tb)); }                            \
                    else if (!rgb_tex)  { fr=sr; fg=sg; fb=sb; }                                        \
                    else if (!rgb_in)   { fr=tr; fg=tg; fb=tb; }                                        \
                    else if (texmix) {                                                          \
                        if (rgb_decal)  { fr=div255(tr*ta + sr*(255-ta)); fg=div255(tg*ta + sg*(255-ta)); \
                                          fb=div255(tb*ta + sb*(255-ta)); }                             \
                        else if (tlerp) { fr=div255(sr*tr + lyr*(255-tr)); fg=div255(sg*tg + lyg*(255-tg)); \
                                          fb=div255(sb*tb + lyb*(255-tb)); }                            \
                        else            { fr=div255(tr*sr)+kar; fg=div255(tg*sg)+kag; fb=div255(tb*sb)+kab; \
                                          fr = fr>255?255:fr; fg = fg>255?255:fg; fb = fb>255?255:fb; } \
                    }                                                                                   \
                    else                { fr=div255(tr*sr); fg=div255(tg*sg); fb=div255(tb*sb); }       \
                    fa = !a_tex ? sa : (!a_in ? ta : div255(ta*sa));                                    \
                } else { fr=sr; fg=sg; fb=sb; fa=sa; }                                                  \
                if (CM == 3 || CM == 4) { fr=div255(fr*(255-sa) + fgr*sa); fg=div255(fg*(255-sa) + fgg*sa); \
                                     fb=div255(fb*(255-sa) + fgb*sa);                                    \
                                     if (ALPHA && fga >= 0) fa = fga; } /* the constant alpha */          \
                if (ALPHA) {                                                                            \
                    if (fa < amin) continue;                                                            \
                    if (fa < 255 && ablend) {                                                           \
                        const uint32_t d = fbuf[idx];                                                   \
                        const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;                           \
                        fr = div255(fr*fa + dr*(255-fa));                                               \
                        fg = div255(fg*fa + dg*(255-fa));                                               \
                        fb = div255(fb*fa + db*(255-fa));                                               \
                    }                                                                                   \
                }                                                                                       \
                fbuf[idx] = argb((uint8_t)fr,(uint8_t)fg,(uint8_t)fb,255);                              \
                if (ZTEST && dmask) zb[idx] = (uint16_t)uz;                                             \
            }
            int span_left = span;
            if (arows) {
                RT_SK_TRIED++;
                if (span_clear(arows, uf, vf, duf, dvf, span, ws, wt)) { /* every tap alpha 0: nothing drawn */
                    idx += span; span_left = 0;
                    RT_SK_SPANS++; RT_SK_PX += (uint64_t)span;
                }
            }
#if defined(GFX_SOFT_NEON_SPAN)
            if (span_left && neon_cm && span >= 4) {
                const int n4 = span & ~3;
                nk.duf = duf; nk.dvf = dvf;
                if (cm_mod ? span_cm_neon(&nk, flat, use_bilin, sUseAlpha, idx, n4, uf, vf, zq, rq, gq, bq, aq)
                    : cm_lerp ? span_cm_lerp_neon(&nk, flat, use_bilin, idx, n4, uf, vf, zq, rq, gq, bq, aq)
                    : span_cm_fog_neon(&nk, flat, use_bilin, idx, n4, uf, vf, zq, rq, gq, bq, aq)) {
                    idx += n4; uf += n4 * duf; vf += n4 * dvf; zq += n4 * zdq;
                    if (!flat) { rq += n4 * rdq; gq += n4 * gdq; bq += n4 * bdq; aq += n4 * adq; }
                    span_left = span - n4;
                }
            }
#endif
            { const int span = span_left; /* the macros below run the rest (all of it off the NEON path) */
            if (tex && ztest && cm_mod) {
                /* the race's hot path: z-tested texture x shade */
                if (flat) {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 1, 1) else SPAN_LOOP_CM(1, 1, 0, BILINEAR, 1, 1) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, NEAREST, 1, 1)  else SPAN_LOOP_CM(1, 1, 0, NEAREST, 1, 1) }
                } else {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 0, 1) else SPAN_LOOP_CM(1, 1, 0, BILINEAR, 0, 1) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, NEAREST, 0, 1)  else SPAN_LOOP_CM(1, 1, 0, NEAREST, 0, 1) }
                }
            } else if (tex && ztest && cm_fog) {
                /* the fogged course: z-tested texture x shade, fogged */
                if (flat) {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 1, 3) else SPAN_LOOP_CM(1, 1, 0, BILINEAR, 1, 3) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, NEAREST, 1, 3)  else SPAN_LOOP_CM(1, 1, 0, NEAREST, 1, 3) }
                } else {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 0, 3) else SPAN_LOOP_CM(1, 1, 0, BILINEAR, 0, 3) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, NEAREST, 0, 3)  else SPAN_LOOP_CM(1, 1, 0, NEAREST, 0, 3) }
                }
            } else if (tex && ztest && cm_lerp) {
                /* the particles: z-tested, blended texel lerp */
                if (flat) { if (use_bilin) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 1, 2) else SPAN_LOOP_CM(1, 1, 1, NEAREST, 1, 2) }
                else      { if (use_bilin) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 0, 2) else SPAN_LOOP_CM(1, 1, 1, NEAREST, 0, 2) }
            } else if (tex && fogtri) {
                /* fogged, not texture x shade (decals, texture edges): the general loops with the fog step */
                if (ztest) {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, BILINEAR, 0, 4) else SPAN_LOOP_CM(1, 1, 0, BILINEAR, 0, 4) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 1, 1, NEAREST, 0, 4)  else SPAN_LOOP_CM(1, 1, 0, NEAREST, 0, 4) }
                } else {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP_CM(1, 0, 1, BILINEAR, 0, 4) else SPAN_LOOP_CM(1, 0, 0, BILINEAR, 0, 4) }
                    else           { if (sUseAlpha) SPAN_LOOP_CM(1, 0, 1, NEAREST, 0, 4)  else SPAN_LOOP_CM(1, 0, 0, NEAREST, 0, 4) }
                }
            } else if (tex) {
                if (flat && ztest) {
                    if (use_bilin) { if (sUseAlpha) SPAN_LOOP(1, 1, 1, BILINEAR, 1) else SPAN_LOOP(1, 1, 0, BILINEAR, 1) }
                    else           { if (sUseAlpha) SPAN_LOOP(1, 1, 1, NEAREST, 1) else SPAN_LOOP(1, 1, 0, NEAREST, 1) }
                } else if (use_bilin) {
                    if (ztest) { if (sUseAlpha) SPAN_LOOP(1, 1, 1, BILINEAR, 0) else SPAN_LOOP(1, 1, 0, BILINEAR, 0) }
                    else       { if (sUseAlpha) SPAN_LOOP(1, 0, 1, BILINEAR, 0) else SPAN_LOOP(1, 0, 0, BILINEAR, 0) }
                } else {
                    if (ztest) { if (sUseAlpha) SPAN_LOOP(1, 1, 1, NEAREST, 0) else SPAN_LOOP(1, 1, 0, NEAREST, 0) }
                    else       { if (sUseAlpha) SPAN_LOOP(1, 0, 1, NEAREST, 0) else SPAN_LOOP(1, 0, 0, NEAREST, 0) }
                }
            } else if (!ztest && !sUseAlpha && !fogtri && rdq == 0 && gdq == 0 && bdq == 0) {
                /* Constant-colour run (the sky/ground gradient quads: colour varies
                 * only down the screen, so each span is one colour): a plain fill.
                 * Same pixels -- with no z, no alpha and zero steps every pixel of
                 * the span is argb(clamp(rq), clamp(gq), clamp(bq), 255). */
                const uint32_t c = argb((uint8_t)clamp8_sh16(rq), (uint8_t)clamp8_sh16(gq), (uint8_t)clamp8_sh16(bq), 255);
                uint32_t *const row = fbuf + idx;
                for (int i = 0; i < span; i++) row[i] = c;
                idx += span;
            } else if (fogtri) {
                if (ztest) { if (sUseAlpha) SPAN_LOOP_CM(0, 1, 1, NEAREST, 0, 4) else SPAN_LOOP_CM(0, 1, 0, NEAREST, 0, 4) }
                else       { if (sUseAlpha) SPAN_LOOP_CM(0, 0, 1, NEAREST, 0, 4) else SPAN_LOOP_CM(0, 0, 0, NEAREST, 0, 4) }
            } else {
                if (ztest) { if (sUseAlpha) SPAN_LOOP(0, 1, 1, NEAREST, 0) else SPAN_LOOP(0, 1, 0, NEAREST, 0) }
                else       { if (sUseAlpha) SPAN_LOOP(0, 0, 1, NEAREST, 0) else SPAN_LOOP(0, 0, 0, NEAREST, 0) }
            }
            }
#undef SPAN_LOOP
#undef SPAN_LOOP_CM
#undef COLSTEP_0
#undef COLSTEP_1
#undef FETCH_NEAREST
#undef FETCH_BILINEAR
            zf += zdx * fspan;
            cr += crdx * fspan; cg += cgdx * fspan; cb += cbdx * fspan; ca += cadx * fspan;
            uw += uwdx * fspan;
            vw += vwdx * fspan;
            sw = sw_b; rw = rw_b; /* identical to sw += swdx*span; reciprocal carried */
            x += span;
        }
#if defined(GFX_SOFT_NEON_SPAN)
        if (fastrows) { /* the handed-back row is done: the next rows in tri_rows again */
            const int yr = tri_rows(&trr, y + 1, maxy, &tro);
            tri_px += tro.px;
            if (yr >= maxy) break;
            resume = true;
            y = yr - 1;
        }
#endif
    }
#if defined(MIYOO)
    if (rt_split) { /* the worker's rows, then its counts */
        gMiyooWdGame = WD_WORKER_WAIT;
        miyoo_worker_wait();
        gMiyooWdGame = WD_RUN;
        if (job.px > 0) tri_px += (uint32_t)job.px;
        for (int k = 0; k < 3; k++) sh->sk[k] += job.sh.sk[k];
    }
    if (!sh->worker) {
        sRtPx += tri_px;
        if (rt_split) sRtSplitPx += tri_px;
        gfx_soft_spanskip_tried += sh->sk[0]; gfx_soft_spanskip_spans += sh->sk[1]; gfx_soft_spanskip_px += sh->sk[2];
    }
#endif
    return (int)tri_px;
}
static bool sIntDirty SAVESTATE_EXCLUDE, sNatDirty SAVESTATE_EXCLUDE; /* see the frame section (sPhase3D: above raster_tri) */
static bool sHad3D SAVESTATE_EXCLUDE;         /* any 3D batch this frame */
/* Lazy colour clears: a race frame's opening full-screen fill and the
 * composite each overwrite every pixel of their target, so clearing both
 * targets up front was ~400 KB of stores a frame for nothing. A target is now
 * cleared just before its first write (target_ready), unless that write is a
 * full-target opaque fill. */
static bool sNatStale SAVESTATE_EXCLUDE;      /* native colour not cleared yet this frame */
static bool sIntStale SAVESTATE_EXCLUDE;      /* internal colour must be cleared (alpha 0) before its next write */
static bool sIntFull SAVESTATE_EXCLUDE;       /* every internal pixel is opaque: a full-target opaque fill since the last clear */
static void target_ready(void);
static void target_covered(void);
static bool sUnified SAVESTATE_EXCLUDE;       /* internal res == native: 3D draws straight to native (see frame section) */
int gfx_soft_last_frame_had_3d = 1;           /* read by the WM's res ladder */

/* MK64_PICK=<frame>,<x>,<y> (debug, the effect checks against the N64): every triangle drawn over pixel
 * (x, y) of rendered frame <frame> is logged with its vertices, its combiner and draw state, and the
 * pixel before and after it -- which draw made a pixel's colour, to compare with the N64's. */
extern u32 gfx_soft_frames_rendered;
static long sPickF SAVESTATE_EXCLUDE = -2;
static int sPickX SAVESTATE_EXCLUDE, sPickY SAVESTATE_EXCLUDE;
static bool pick_hit(const SoftVtx *a, const SoftVtx *b, const SoftVtx *c) {
    if (sPickF == -2) {
        const char *e = getenv("MK64_PICK");
        sPickF = -1;
        if (e) sscanf(e, "%ld,%d,%d", &sPickF, &sPickX, &sPickY);
    }
    if (sPickF < 0 || (long)gfx_soft_frames_rendered != sPickF) return false;
    const float px = sPickX + 0.5f, py = sPickY + 0.5f, ar = edge(a, b, c->x, c->y);
    if (ar == 0.0f) return false;
    const float w0 = edge(b, c, px, py) / ar, w1 = edge(c, a, px, py) / ar, w2 = edge(a, b, px, py) / ar;
    return w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f;
}
static void pick_log(const SoftVtx *v, int phase) {
    if (phase == 0) {
        const SoftTex *t = (sCurShader && sCurShader->cc.used_textures[0]) ? &sTex[sBoundTex[0]] : NULL;
        port_log_always("PICK f%ld (%d,%d) %s tri: shader %08X rgb_tex %d rgb_in %d a_tex %d a_in %d texa %d decal %d | tex %dx%d%s %s | "
                        "alpha %d ztest %d zmask %d decalz %d | fogpx %d fog %d,%d,%d a%d | lerp %d %d,%d,%d add %d %d,%d,%d\n",
                        sPickF, sPickX, sPickY, sPhase3D ? "3d" : "2d", sCurShader ? (unsigned)sCurShader->shader_id : 0u,
                        sCurShader && sCurShader->rgb_tex, sCurShader && sCurShader->rgb_in, sCurShader && sCurShader->a_tex,
                        sCurShader && sCurShader->a_in, sCurShader && sCurShader->rgb_texa, sCurShader && sCurShader->rgb_decal,
                        t ? t->w : 0, t ? t->h : 0, t && t->is16 ? " 16" : "", gfx_soft_bilinear ? "bilin" : "near",
                        sUseAlpha, sDepthTest, sDepthMask, sZDecal, sFogPx, sFogR, sFogG, sFogB, sFogA,
                        sTexLerp, sLerpR, sLerpG, sLerpB, sTexAdd, sAddR, sAddG, sAddB);
        for (int k = 0; k < 3; k++)
            port_log_always("PICK   v%d xy %.1f,%.1f z %.5f invw %.5f uv %.4f,%.4f rgba %u,%u,%u,%u\n", k, v[k].x, v[k].y, v[k].z, v[k].invw,
                            v[k].u, v[k].v, v[k].r, v[k].g, v[k].b, v[k].a);
    }
    const uint32_t c = sFB[sPickY * sW + sPickX];
    port_log_always("PICK   pixel %s %u,%u,%u z %u\n", phase == 0 ? "before" : "after", (c >> 16) & 255, (c >> 8) & 255, c & 255,
                    (unsigned)sZB[sPickY * sW + sPickX]);
}
/* A 2D sprite or rectangle with its set-up made: any of its lines can be drawn on their own, by either core (the picture queue; a filtered one
 * (boxf) only by the game thread: its rows come from a cache; see spr_unbox). In spr_rows the names of the renderer's state are its fields. */
typedef struct {
    uint32_t *fb; const void *texpx; float u0, v0, dudx, dvdy;
    int w, x0, y0, cx0, cx1, cy0, cy1, cr, cg, cb, ca, amin, tw, th, mu, mv, ws, wt, addR, addG, addB; int32_t duf;
    bool tex, t16, use_alpha, plain, boxf, rgb_tex, rgb_in, a_tex, a_in, rgb_texa, rgb_decal, tadd;
} SprJob;
static void spr_rows(const SprJob *j, int ya, int yb);
static void spr_unbox(SprJob *j, uint32_t *out);
#if defined(MIYOO)
/* What the picture queue holds: a triangle's vertices and where its state is. Its set-up is made for each band it is in: the job stays
 * small, and the game thread only notes it. */
typedef struct { union { SoftVtx v[3]; SprJob s; } u; const RasterState *st; const AlphaRows *arows; short minx, maxx; } RqJob; /* (st NULL: a 2D sprite) */
#define RQ_ENV "MK64_QUEUE" /* 0: one triangle at a time shared, as before */
#include "hh_rowq.h"
static __thread uint64_t tRqSk[3]; /* the span skip's counts */
static uint32_t rq_draw(RqJob *j, int y0, int y1) {
    if (!j->st) { spr_rows(&j->u.s, y0, y1); return 0; } /* (the pixels counted are the 3D's) */
    RtShare sh = { 0, 1, 1, { 0, 0, 0 }, y0, y1, 1, j->arows };
    int px = 0, n;
    /* The NEON rows end a line in groups of four pixels, masked: the lanes past the line's end are read and written back, and where that
     * is the screen's side they are the next line's, or the last one's: another band's, which the other core may be drawing. Such a line
     * at a band's edge is drawn by the scalar loop, the same pixels. */
    if (y0 % RQ_BAND == 0 && y0 > 0 && j->minx < 4) {
        sh.yb = y0 + 1; sh.band = 2;
        if ((n = raster_tri_rows(j->st, &j->u.v[0], &j->u.v[1], &j->u.v[2], true, &sh)) > 0) px += n;
        sh.ya = ++y0; sh.yb = y1; sh.band = 1;
    }
    const int last = y1 % RQ_BAND == 0 && j->maxx > j->st->w - 4 && y0 < y1;
    sh.yb = y1 - last;
    if (sh.ya < sh.yb && (n = raster_tri_rows(j->st, &j->u.v[0], &j->u.v[1], &j->u.v[2], true, &sh)) > 0) px += n;
    if (last) {
        sh.ya = y1 - 1; sh.yb = y1; sh.band = 2;
        if ((n = raster_tri_rows(j->st, &j->u.v[0], &j->u.v[1], &j->u.v[2], true, &sh)) > 0) px += n;
    }
    for (int k = 0; k < 3; k++) tRqSk[k] += sh.sk[k];
    return j->st->p3 ? (uint32_t)px : 0;
}
static uint64_t sRqSk[3] SAVESTATE_EXCLUDE;
static void rq_done(int worker) { (void)worker; for (int k = 0; k < 3; k++) { sRqSk[k] = tRqSk[k]; tRqSk[k] = 0; } }
#define RQ_STATES 1024
static RasterState *sRqState SAVESTATE_EXCLUDE;
static unsigned sRqStateN SAVESTATE_EXCLUDE, sRqStateOf SAVESTATE_EXCLUDE; /* the states in use, and since which drain */
static bool queue_2d(void) {
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv("MK64_QUEUE2D"); on = !(e && e[0] == '0'); }
    return on;
}
/* the queue takes the triangles while they go straight to the native target */
static inline bool queue_on(void) {
    if (!rq_ready() || !sUnified || (!sPhase3D && !queue_2d()) || sFB != sNatFB || sH > RQ_BAND * RQ_BANDS || sPickF != -1) return false;
    if (!sRqState && !(sRqState = (RasterState *)malloc(RQ_STATES * sizeof(RasterState)))) sRqOn = 0;
    return sRqState != NULL;
}
static void queue_drain(void) {
    if (!rq_held()) return;
    const u32 t0 = port_time_us();
    gMiyooWdGame = WD_WORKER_WAIT;
    sRqSk[0] = sRqSk[1] = sRqSk[2] = 0;
    gfx_soft_span_px += rq_drain();
    gfx_soft_spanskip_tried += sRqSk[0] + tRqSk[0]; gfx_soft_spanskip_spans += sRqSk[1] + tRqSk[1]; gfx_soft_spanskip_px += sRqSk[2] + tRqSk[2];
    tRqSk[0] = tRqSk[1] = tRqSk[2] = 0;
    gMiyooWdGame = WD_RUN;
    PORT_PROF_ADD(PROF_R3D, port_time_us() - t0);
}
static void queue_triangles(const SoftVtx *v, size_t num_tris) {
    if (sSrMode[0] < 0) speed_round_read(); /* (read before the second core reads them) */
    if (sRqStateOf != sRqEpoch) { sRqStateOf = sRqEpoch; sRqStateN = 0; }
    if (sRqStateN >= RQ_STATES) { queue_drain(); sRqStateOf = sRqEpoch; sRqStateN = 0; }
    RasterState *st = &sRqState[sRqStateN++];
    raster_state(st);
    if (st->texp) { /* as it is now: its entry may be another's before it is drawn */
        st->tex = *st->texp; st->texp = &st->tex;
        if (!st->tex.valid) { untextured(&sTex[st->bound]); st->texp = NULL; }
    }
    /* raster_tri's own bounds */
    const bool vp_ok = sVpW > 0 && sVpH > 0;
    const int ax0 = imax(imax(sScX0, vp_ok ? sVpX : 0), 0), ax1 = imin(imin(sScX1, vp_ok ? sVpX + sVpW : sW), sW);
    const int ay0 = imax(imax(sScY0, vp_ok ? sVpY : 0), 0), ay1 = imin(imin(sScY1, vp_ok ? sVpY + sVpH : sH), sH);
    const bool rows = st->texp && sUseAlpha && sCurShader && sCurShader->a_tex;
    for (size_t i = 0; i < num_tris; i++, v += 3) {
        if (edge(&v[0], &v[1], v[2].x, v[2].y) == 0.0f) continue;
        const int minx = imax((int)fmin3(v[0].x, v[1].x, v[2].x), ax0), maxx = imin(iceilf(fmax3(v[0].x, v[1].x, v[2].x)), ax1);
        const int miny = imax((int)fmin3(v[0].y, v[1].y, v[2].y), ay0), maxy = imin(iceilf(fmax3(v[0].y, v[1].y, v[2].y)), ay1);
        if (minx >= maxx || miny >= maxy) continue;
        if (!sPhase3D && st->texp && gfx_soft_bilinear && v[0].invw == v[1].invw && v[1].invw == v[2].invw && gfx_soft_hud_pixel()) { /* raster_tri's own condition */
            bool one;
            quad_shrunk(st->texp, &v[0], &v[1], &v[2], 1.0f / edge(&v[0], &v[1], v[2].x, v[2].y), sUseAlpha, &one); /* (may draw the queue first) */
        }
        const AlphaRows *const ar = rows && maxx - minx >= 24 ? alpha_rows(st->bound, st->texp) : NULL; /* (may draw the queue first) */
        if (sRqStateOf != sRqEpoch) { sRqStateOf = sRqEpoch; if (st != sRqState) { sRqState[0] = *st; st = &sRqState[0]; if (st->texp) st->texp = &st->tex; } sRqStateN = 1; }
        RqJob *const j = rq_slot();
        j->u.v[0] = v[0]; j->u.v[1] = v[1]; j->u.v[2] = v[2];
        j->st = st; j->arows = ar; j->minx = (short)minx; j->maxx = (short)maxx;
        rq_push(miny, maxy, sH, (unsigned)((maxy - miny) * (maxx - minx)) / 2u);
        if (sPhase3D) gfx_soft_tris++;
    }
}
static unsigned queue_epoch(void) { return sRqEpoch; }
/* a sprite for the frame: into the queue, unless it is empty and the sprite small. false: it is to be drawn at once. A filtered one (boxf)
 * has its rows made here, for they come from a cache that only the game thread may use: the queue's job reads the copy. */
#define RQ_BOXPX (96 * 1024)
static uint32_t *sRqBox SAVESTATE_EXCLUDE;
static unsigned sRqBoxN SAVESTATE_EXCLUDE, sRqBoxOf SAVESTATE_EXCLUDE; /* the copy's pixels in use, and since which drain */
static bool queue_sprite(const SprJob *s) {
    const int px = (s->cx1 - s->cx0) * (s->cy1 - s->cy0);
    if (!queue_2d() || !rq_ready() || !sUnified || s->fb != sNatFB || sH > RQ_BAND * RQ_BANDS) { queue_drain(); return false; }
    if (!rq_held() && px < 2000) return false;
    if (s->boxf) {
        if (!sRqBox) sRqBox = (uint32_t *)malloc(RQ_BOXPX * sizeof(*sRqBox));
        if (sRqBoxOf != sRqEpoch) { sRqBoxOf = sRqEpoch; sRqBoxN = 0; }
        if (!sRqBox || sRqBoxN + (unsigned)px > RQ_BOXPX) { queue_drain(); return false; }
    }
    RqJob *const j = rq_slot();
    j->u.s = *s;
    if (s->boxf) { spr_unbox(&j->u.s, sRqBox + sRqBoxN); sRqBoxN += (unsigned)px; }
    j->st = NULL; j->arows = NULL; j->minx = (short)s->cx0; j->maxx = (short)s->cx1;
    rq_push(s->cy0, s->cy1, sH, (unsigned)px / 2u);
    return true;
}
/* the PERF line: the queue (how often it was drained, jobs, the second core's share of the pixels, how long the game thread waited at the ends
 * in all, how often there was no place) */
int gfx_soft_queue_line(char *buf, int n) {
    if (!sRqLog[0]) return 0;
    const int r = snprintf(buf, n, " | mt on queue %u jobs %u, second core %.0f%% px, waited %.1f ms, full %u", sRqLog[0], sRqLog[1],
                           sRqLog[2] ? 100.0 * sRqLog[3] / sRqLog[2] : 0.0, sRqLog[4] / 1000.0, sRqLog[5]);
    memset(sRqLog, 0, sizeof(sRqLog));
    sRtSplits = sRtTris = 0; sRtPx = sRtSplitPx = 0;
    return r;
}
#else
static void queue_drain(void) { }
static unsigned queue_epoch(void) { return 1; }
static bool queue_sprite(const SprJob *s) { (void)s; return false; }
#endif
static void gfx_soft_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t num_tris) {
    (void)buf_vbo_len;
    PROF_BEGIN();
    const SoftVtx *v = (const SoftVtx *)buf_vbo;
    target_ready();
    if (!sUnified) { if (sPhase3D) sIntDirty = true; else sNatDirty = true; }
#if defined(MIYOO)
    if (queue_on()) { queue_triangles(v, num_tris); PROF_END(sPhase3D ? PROF_R3D : PROF_R2D); return; }
    queue_drain();
#endif
    RasterState now;
    raster_state(&now);
    for (size_t i = 0; i < num_tris; i++) {
        const bool pick = sPickF != -1 && pick_hit(&v[i*3+0], &v[i*3+1], &v[i*3+2]);
        if (pick) pick_log(&v[i*3], 0);
        const int px = raster_tri(&now, &v[i*3+0], &v[i*3+1], &v[i*3+2], true);
        if (pick) pick_log(&v[i*3], 1);
        /* Profiling counters are 3D-only: this path also serves the ortho
         * (2D-phase) batches, whose time lands in PROF_R2D, and counting their
         * pixels here understated the GFX3D line's ns/px (round 13). */
        if (sPhase3D && px >= 0) { gfx_soft_tris++; gfx_soft_span_px += (uint32_t)px; }
    }
    PROF_END(sPhase3D ? PROF_R3D : PROF_R2D);
}
/* gfx_pc tells us when a batch is real perspective geometry (the sky quads
 * also render on the internal target but must not count as "3D present"). */
void gfx_scegu_note_persp(void) { sHad3D = true; }
/* Nothing drawn on either target since start_frame (both uniformly clear). */
int gfx_soft_frame_blank(void) { return !sUnified && !sNatDirty && !sIntDirty; }

/* 2D path (HUD, menus, logo): gfx_pc.c emits PSP GU_SPRITES — TWO corners per
 * rect in a VertexColor {s16 u,v; RGBA; u16 x,y,z}: screen pixels + TEXEL UVs
 * (tile-origin already subtracted), combiner colour pre-folded by
 * gfx_eval_vertex_color. GU takes the sprite colour from the second vertex. */
typedef struct __attribute__((aligned(16))) {
    int16_t u, v; /* signed: a texrect may start left of or above its tile's origin */
    uint8_t r, g, b, a;
    uint16_t x, y, z;
} Vtx2D; /* must match gfx_pc.c's VertexColor layout/stride (16 bytes) */

/* HUD/menu sprites are laid out for the N64's 320-wide screen and land on 240
 * columns in CONVERT mode: 4 texels to 3 pixels. Nearest drops every fourth
 * texel column (strokes vanish or double: jaggy, low-res text and digits), so a
 * shrunk sprite takes the area average of exactly the texels each pixel covers -
 * every column counts, edges antialias. Alpha is premultiplied so transparent
 * texels do not darken the average. MK64_HUDFILTER=0 restores nearest (A/B).
 * (From the F-Zero X port ca8ef33.) */
/* (gfx_soft_hud_box: defined above) */
/* A sprite row at a time: pixel i covers texels [u0 + i*duf, u0 + (i+1)*duf),
 * u0 = uf - duf/2 (uf is the first pixel's centre). Walked once left to right,
 * each texel is fetched and unpacked once -- not once per pixel it touches --
 * and the wrap is stepped instead of recomputed (menu backdrops repeat at
 * non-power-of-two widths: a divide per texel). Coverage is 8.8 per texel. */
#define BOX_MAX 512
static void box_row(uint32_t *out, int n, const void *px, bool t16, int rowbase, int32_t uf, int32_t duf, int tw, int ws,
                    int mu, bool premul) {
    int32_t u = uf - duf / 2;
    int ti = u >> 16;                     /* the texel under u, unwrapped ... */
    int wi = wrapf(ti, tw, ws, mu);       /* ... and its column in the texture */
    uint32_t t = texel_at(px, t16, rowbase + wi);
    for (int i = 0; i < n; i++) {
        const int32_t end = u + duf;
        uint32_t sr = 0, sg = 0, sb = 0, sa = 0, sw = 0;
        for (;;) {
            int32_t next = (int32_t)(((uint32_t)ti + 1u) << 16);
            if (next > end) next = end;
            const uint32_t w = (uint32_t)(next - u) >> 8;
            const uint32_t a = t >> 24, k = premul ? a * w : 255u * w;
            sr += ((t >> 16) & 0xff) * k; sg += ((t >> 8) & 0xff) * k; sb += (t & 0xff) * k;
            sa += a * w; sw += w;
            u = next;
            if (u >= end) break;
            ti++; /* into the next texel */
            wi = ws == WRAP_REPEAT ? (wi + 1 == tw ? 0 : wi + 1) : (ti <= 0 ? 0 : ti >= tw ? tw - 1 : ti);
            t = texel_at(px, t16, rowbase + wi);
        }
        const uint32_t kd = premul ? sa : 255u * sw;
        out[i] = (sw == 0 || kd == 0) ? 0 : ((sa / sw) << 24) | ((sr / kd) << 16) | ((sg / kd) << 8) | (sb / kd);
    }
}

/* Boxed rows are kept across frames. A HUD or menu sprite row is the same
 * texels at the same scale and phase frame after frame (desktop proxy, square output:
 * 97-99% of boxed rows repeat the previous frame's; menus box ~100k px a frame,
 * a race ~7k), so after its first frame a row costs one hash probe instead of
 * the walk -- less than the nearest fetch it replaced. The key is everything
 * box_row reads: texture data pointer, row, start, step, width, wrap, formats.
 * Texture data never changes in place (the arena only bump-allocates and
 * texman_clear, its one reset, empties this cache too), so a hit is always
 * exactly the row box_row would compute. When the store fills, rows not used
 * this frame or the last are dropped (then all but this frame's, then all).
 * MK64_BOXCACHE=0 walks every row every frame (A/B). */
#define BOXC_PX   (192u * 1024u) /* filtered texels: 768 KB */
#define BOXC_ENTS 4096u
#define BOXC_HASH 8192u          /* power of two, 2x BOXC_ENTS */
typedef struct { uintptr_t px; int32_t rowbase, uf, duf; uint32_t misc, off, frame; } BoxEnt;
static uint32_t *sBoxPx SAVESTATE_EXCLUDE;
static BoxEnt *sBoxEnt SAVESTATE_EXCLUDE;
static uint16_t *sBoxHash SAVESTATE_EXCLUDE;   /* 1 + index into sBoxEnt, 0 = empty */
static uint32_t sBoxUsed SAVESTATE_EXCLUDE, sBoxN SAVESTATE_EXCLUDE;
static int sBoxState SAVESTATE_EXCLUDE;        /* 0 = not set up yet, 1 = on, -1 = off (A/B or no memory) */
extern u32 gfx_soft_frames_rendered;

static void box_cache_clear(void) {
    sBoxUsed = sBoxN = 0;
    if (sBoxHash) memset(sBoxHash, 0, BOXC_HASH * sizeof(*sBoxHash));
}
static inline uint32_t box_hash(uintptr_t px, int32_t rowbase, int32_t uf, int32_t duf, uint32_t misc) {
    uint32_t h = (uint32_t)px * 0x9E3779B1u ^ (uint32_t)rowbase * 0x85EBCA77u ^ (uint32_t)uf * 0xC2B2AE3Du ^
                 (uint32_t)duf * 0x27D4EB2Fu ^ misc;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    return h & (BOXC_HASH - 1);
}
/* Keep the rows used within the last `age` frames, in allocation order (so
 * every kept row moves down or stays), and rebuild the index. */
static void box_cache_compact(uint32_t now, uint32_t age) {
    uint32_t used = 0, n = 0;
    for (uint32_t i = 0; i < sBoxN; i++) {
        BoxEnt b = sBoxEnt[i];
        if (now - b.frame > age) continue;
        const uint32_t len = b.misc & 1023u;
        if (b.off != used) memmove(&sBoxPx[used], &sBoxPx[b.off], len * sizeof(*sBoxPx));
        b.off = used; used += len; sBoxEnt[n++] = b;
    }
    sBoxUsed = used; sBoxN = n;
    memset(sBoxHash, 0, BOXC_HASH * sizeof(*sBoxHash));
    for (uint32_t i = 0; i < n; i++) {
        const BoxEnt *b = &sBoxEnt[i];
        uint32_t h = box_hash(b->px, b->rowbase, b->uf, b->duf, b->misc);
        while (sBoxHash[h]) h = (h + 1) & (BOXC_HASH - 1);
        sBoxHash[h] = (uint16_t)(i + 1);
    }
}
/* box_row through the cache: the row's texels (into tmp only when the cache is off). */
static const uint32_t *box_row_cached(uint32_t *tmp, int n, const void *px, bool t16, int rowbase, int32_t uf, int32_t duf,
                                      int tw, int ws, int mu, bool premul) {
    if (sBoxState == 0) {
        const char *e = getenv("MK64_BOXCACHE");
        sBoxState = -1;
        if (!(e && e[0] == '0')) {
            sBoxPx = malloc(BOXC_PX * sizeof(*sBoxPx)); sBoxEnt = malloc(BOXC_ENTS * sizeof(*sBoxEnt));
            sBoxHash = calloc(BOXC_HASH, sizeof(*sBoxHash));
            if (sBoxPx && sBoxEnt && sBoxHash) sBoxState = 1;
            else { free(sBoxPx); free(sBoxEnt); free(sBoxHash); sBoxPx = NULL; sBoxEnt = NULL; sBoxHash = NULL; }
        }
    }
    if (sBoxState < 0) { box_row(tmp, n, px, t16, rowbase, uf, duf, tw, ws, mu, premul); return tmp; }
    const uintptr_t key = (uintptr_t)px;
    const uint32_t misc = (uint32_t)n | (uint32_t)ws << 10 | (uint32_t)premul << 12 | (uint32_t)t16 << 13 | (uint32_t)tw << 16;
    const uint32_t now = gfx_soft_frames_rendered;
    uint32_t h = box_hash(key, rowbase, uf, duf, misc);
    for (uint32_t e; (e = sBoxHash[h]) != 0; h = (h + 1) & (BOXC_HASH - 1)) {
        BoxEnt *b = &sBoxEnt[e - 1];
        if (b->px == key && b->rowbase == rowbase && b->uf == uf && b->duf == duf && b->misc == misc) {
            b->frame = now;
            return &sBoxPx[b->off];
        }
    }
    if (sBoxUsed + (uint32_t)n > BOXC_PX || sBoxN >= BOXC_ENTS) {
        box_cache_compact(now, 1);
        if (sBoxUsed + (uint32_t)n > BOXC_PX || sBoxN >= BOXC_ENTS) box_cache_compact(now, 0);
        if (sBoxUsed + (uint32_t)n > BOXC_PX || sBoxN >= BOXC_ENTS) box_cache_clear();
        h = box_hash(key, rowbase, uf, duf, misc);
        while (sBoxHash[h]) h = (h + 1) & (BOXC_HASH - 1);
    }
    BoxEnt *b = &sBoxEnt[sBoxN];
    b->px = key; b->rowbase = rowbase; b->uf = uf; b->duf = duf; b->misc = misc; b->off = sBoxUsed; b->frame = now;
    sBoxHash[h] = (uint16_t)++sBoxN;
    uint32_t *out = &sBoxPx[sBoxUsed];
    sBoxUsed += (uint32_t)n;
    box_row(out, n, px, t16, rowbase, uf, duf, tw, ws, mu, premul);
    return out;
}
/* box_row_cached's rows averaged down the pixel's footprint too, for a sprite the game shrinks in both directions (text
 * at three quarters of its size): a point sample down left out every third or fourth row of the letters, so strokes went
 * missing and edges were stepped. Ocarina of Time has had it since the staff roll's E read as an F (issue 31), the
 * recompiled games since GoldenEye's folder screens. Colour weighted by alpha x coverage; each texel row is still
 * filtered across once and kept. MK64_HUDVBOX=0: one row. */
static int sVBox SAVESTATE_EXCLUDE = -1;
static const uint32_t *box_rows_v(uint32_t *out, int n, const void *px, bool t16, float vc, float dv,
                                  int th, int wt, int mv, int32_t uf, int32_t duf, int tw, int ws, int mu, bool premul) {
    static uint32_t sr[BOX_MAX] SAVESTATE_EXCLUDE, sg[BOX_MAX] SAVESTATE_EXCLUDE, sb[BOX_MAX] SAVESTATE_EXCLUDE, sa[BOX_MAX] SAVESTATE_EXCLUDE;
    static uint32_t tmp[BOX_MAX] SAVESTATE_EXCLUDE;
    uint32_t sw = 0;
    int32_t v = to_fix16(vc - dv * 0.5f);
    const int32_t end = v + to_fix16(dv);
    memset(sr, 0, (size_t)n * sizeof(*sr)); memset(sg, 0, (size_t)n * sizeof(*sg));
    memset(sb, 0, (size_t)n * sizeof(*sb)); memset(sa, 0, (size_t)n * sizeof(*sa));
    while (v < end) {
        int32_t next = (int32_t)(((uint32_t)(v >> 16) + 1u) << 16);
        if (next > end) next = end;
        const uint32_t w = (uint32_t)(next - v) >> 8; /* 8.8 coverage of this texel row */
        const uint32_t *row = box_row_cached(tmp, n, px, t16, wrapf(v >> 16, th, wt, mv) * tw, uf, duf, tw, ws, mu, premul);
        for (int i = 0; i < n; i++) { /* used before the next call: row may be tmp */
            const uint32_t t = row[i], a = t >> 24, k = premul ? a * w : 255u * w;
            sr[i] += ((t >> 16) & 0xff) * k; sg[i] += ((t >> 8) & 0xff) * k; sb[i] += (t & 0xff) * k;
            sa[i] += a * w;
        }
        sw += w;
        v = next;
    }
    for (int i = 0; i < n; i++) {
        const uint32_t kd = premul ? sa[i] : 255u * sw;
        out[i] = (sw == 0 || kd == 0) ? 0 : ((sa[i] / sw) << 24) | ((sr[i] / kd) << 16) | ((sg[i] / kd) << 8) | (sb[i] / kd);
    }
    return out;
}
static bool box_v_on(float dvdy) {
    if (sVBox < 0) { const char *e = getenv("MK64_HUDVBOX"); sVBox = !(e && e[0] == '0'); }
    return sVBox && dvdy > 1.02f && dvdy <= 3.0f;
}

static void spr_rows(const SprJob *j, int ya, int yb) {
    const bool sTexAdd = j->tadd, tex = j->tex, t16 = j->t16, use_alpha = j->use_alpha, plain = j->plain, boxf = j->boxf;
    const bool rgb_tex = j->rgb_tex, rgb_in = j->rgb_in, a_tex = j->a_tex, a_in = j->a_in, rgb_texa = j->rgb_texa, rgb_decal = j->rgb_decal;
    const int sW = j->w, sAddR = j->addR, sAddG = j->addG, sAddB = j->addB, amin = j->amin;
    const int x0 = j->x0, y0 = j->y0, cx0 = j->cx0, cx1 = j->cx1, cy0 = ya > j->cy0 ? ya : j->cy0, cy1 = yb < j->cy1 ? yb : j->cy1;
    const int cr = j->cr, cg = j->cg, cb2 = j->cb, ca = j->ca, tw = j->tw, th = j->th, mu = j->mu, mv = j->mv, ws2 = j->ws, wt2 = j->wt;
    const float u0 = j->u0, v0 = j->v0, dudx = j->dudx, dvdy = j->dvdy; const int32_t duf = j->duf;
    const void *const texpx = j->texpx; uint32_t *const sFB = j->fb;
    for (int y = cy0; y < cy1; y++) {
        uint32_t *row = &sFB[y * sW];
        if (!tex) { /* solid rect */
            if (!use_alpha || ca >= 255) {
                const uint32_t c = argb((uint8_t)cr, (uint8_t)cg, (uint8_t)cb2, 255);
                for (int x = cx0; x < cx1; x++) row[x] = c;
            } else if (ca >= amin) {
                for (int x = cx0; x < cx1; x++) {
                    const uint32_t d = row[x];
                    const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;
                    row[x] = argb((uint8_t)((cr*ca + dr*(255-ca))/255), (uint8_t)((cg*ca + dg*(255-ca))/255), (uint8_t)((cb2*ca + db*(255-ca))/255), 255);
                }
            }
            continue;
        }
        const float v = v0 + (y - y0 + 0.5f) * dvdy;
        const int iv = wrapf(ifloorf(v), th, wt2, mv);
        const int trow_base = iv * tw; /* texel index of this scanline's row start */
        int32_t uf = to_fix16(u0 + (cx0 - x0 + 0.5f) * dudx);
        if (plain) {
            /* 1:1 copy inside the texture: straight run, no wrap per texel. */
            const int iu0 = uf >> 16;
            if (duf == 65536 && iu0 >= 0 && iu0 + (cx1 - cx0) <= tw) {
                const uint32_t *src = (const uint32_t *)texpx + trow_base + iu0;
                if (!use_alpha) {
                    for (int x = cx0; x < cx1; x++) row[x] = src[x - cx0] | 0xFF000000u;
                } else {
                    for (int x = cx0; x < cx1; x++) {
                        const uint32_t t = src[x - cx0]; const int ta = (int)(t >> 24);
                        if (ta < amin) continue;
                        if (ta >= 255) { row[x] = t | 0xFF000000u; continue; }
                        const uint32_t d = row[x];
                        const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;
                        row[x] = argb((uint8_t)((((t>>16)&0xff)*ta + dr*(255-ta))/255), (uint8_t)((((t>>8)&0xff)*ta + dg*(255-ta))/255), (uint8_t)(((t&0xff)*ta + db*(255-ta))/255), 255);
                    }
                }
                continue;
            }
            for (int x = cx0; x < cx1; x++, uf += duf) {
                const uint32_t t = texel_at(texpx, t16, trow_base + wrapf(uf >> 16, tw, ws2, mu));
                if (!use_alpha) { row[x] = t | 0xFF000000u; continue; }
                const int ta = (int)(t >> 24);
                if (ta < amin) continue;
                if (ta >= 255) { row[x] = t | 0xFF000000u; continue; }
                const uint32_t d = row[x];
                const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;
                row[x] = argb((uint8_t)((((t>>16)&0xff)*ta + dr*(255-ta))/255), (uint8_t)((((t>>8)&0xff)*ta + dg*(255-ta))/255), (uint8_t)(((t&0xff)*ta + db*(255-ta))/255), 255);
            }
            continue;
        }
        /* General: per-channel combiner (RGB and alpha each from the
         * texel, the input colour, or their product). */
        uint32_t boxtmp[BOX_MAX];
        const uint32_t *boxrow = boxf && box_v_on(dvdy)
                               ? box_rows_v(boxtmp, cx1 - cx0, texpx, t16, v, dvdy, th, wt2, mv, uf, duf, tw, ws2, mu, use_alpha)
                               : boxf ? box_row_cached(boxtmp, cx1 - cx0, texpx, t16, trow_base, uf, duf, tw, ws2, mu, use_alpha) : NULL;
        if (!rgb_tex && a_tex && use_alpha) {
            /* The input colour through the texel's alpha (the minimap's white track): the
             * pixel the general loop computes, without its per-pixel combiner branches --
             * mostly transparent texels, rejected on the alpha alone. */
            const uint32_t cc = argb((uint8_t)cr, (uint8_t)cg, (uint8_t)cb2, 255);
            const int iu0 = uf >> 16;
            const bool run = !boxf && duf == 65536 && iu0 >= 0 && iu0 + (cx1 - cx0) <= tw; /* 1:1 inside: no wrap */
            for (int x = cx0; x < cx1; x++, uf += duf) {
                const uint32_t t = boxf ? boxrow[x - cx0]
                                 : texel_at(texpx, t16, trow_base + (run ? iu0 + (x - cx0) : wrapf(uf >> 16, tw, ws2, mu)));
                const int ta = (int)(t >> 24), fa = a_in ? (ta * ca) / 255 : ta;
                if (fa < amin) continue;
                if (fa >= 255) { row[x] = cc; continue; }
                const uint32_t d = row[x];
                const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;
                row[x] = argb((uint8_t)((cr*fa + dr*(255-fa))/255), (uint8_t)((cg*fa + dg*(255-fa))/255), (uint8_t)((cb2*fa + db*(255-fa))/255), 255);
            }
            continue;
        }
        for (int x = cx0; x < cx1; x++, uf += duf) {
            const uint32_t t = boxf ? boxrow[x - cx0] : texel_at(texpx, t16, trow_base + wrapf(uf >> 16, tw, ws2, mu));
            const int ta = (t>>24)&0xff;
            const int tr = rgb_texa ? ta : (t>>16)&0xff, tg = rgb_texa ? ta : (t>>8)&0xff, tb = rgb_texa ? ta : t&0xff;
            int fr, fg, fb, fa;
            if (!rgb_tex)     { fr=cr; fg=cg; fb=cb2; }
            else if (!rgb_in) { fr=tr; fg=tg; fb=tb; }
            else if (rgb_decal) { fr=(tr*ta + cr*(255-ta))/255; fg=(tg*ta + cg*(255-ta))/255; fb=(tb*ta + cb2*(255-ta))/255; }
            else if (sTexAdd) { fr=(tr*cr)/255+sAddR; fg=(tg*cg)/255+sAddG; fb=(tb*cb2)/255+sAddB; if (fr>255)fr=255; if (fg>255)fg=255; if (fb>255)fb=255; }
            else              { fr=(tr*cr)/255; fg=(tg*cg)/255; fb=(tb*cb2)/255; }
            fa = !a_tex ? ca : (!a_in ? ta : (ta*ca)/255);
            if (use_alpha) {
                if (fa < amin) continue;
                if (fa < 255) {
                    const uint32_t d = row[x];
                    const int dr=(d>>16)&0xff, dg=(d>>8)&0xff, db=d&0xff;
                    fr = (fr*fa + dr*(255-fa))/255;
                    fg = (fg*fa + dg*(255-fa))/255;
                    fb = (fb*fa + db*(255-fa))/255;
                }
            }
            row[x] = argb((uint8_t)fr,(uint8_t)fg,(uint8_t)fb,255);
        }
    }
}

/* a filtered sprite's rows made (into out: its drawn columns times its drawn lines), and the sprite as one of that texture, texel by pixel */
static void spr_unbox(SprJob *j, uint32_t *out) {
    const int n = j->cx1 - j->cx0, h = j->cy1 - j->cy0;
    const int32_t uf = to_fix16(j->u0 + (j->cx0 - j->x0 + 0.5f) * j->dudx);
    uint32_t tmp[BOX_MAX];
    for (int i = 0; i < h; i++) { /* spr_rows' own steps */
        const float v = j->v0 + (j->cy0 + i - j->y0 + 0.5f) * j->dvdy;
        const uint32_t *const row = box_v_on(j->dvdy)
                                  ? box_rows_v(tmp, n, j->texpx, j->t16, v, j->dvdy, j->th, j->wt, j->mv, uf, j->duf, j->tw, j->ws, j->mu, j->use_alpha)
                                  : box_row_cached(tmp, n, j->texpx, j->t16, wrapf(ifloorf(v), j->th, j->wt, j->mv) * j->tw, uf, j->duf, j->tw, j->ws, j->mu, j->use_alpha);
        memcpy(out + i * n, row, (size_t)n * sizeof(*out));
    }
    j->texpx = out; j->t16 = false; j->boxf = false;
    j->x0 = j->cx0; j->y0 = j->cy0; j->u0 = j->v0 = 0.0f; j->dudx = j->dvdy = 1.0f; j->duf = 65536;
    j->tw = n; j->th = h; j->mu = j->mv = -1; j->ws = j->wt = WRAP_CLAMP;
}

void gfx_scegu_draw_triangles_2d(float buf_vbo[], size_t buf_vbo_len, size_t num_sprites) {
    (void)buf_vbo_len;
    const Vtx2D *q = (const Vtx2D *)buf_vbo;
    const SoftTex *tex = (sCurShader && sCurShader->cc.used_textures[0]) ? &sTex[sBoundTex[0]] : NULL;
    if (tex && !tex->valid) tex = untextured(tex);
    const bool modulate = !sCurShader || sCurShader->cc.num_inputs > 0;
    /* Normally the 2D phase (native); the opening full-screen fill of a race
     * frame lands on the internal target instead (gfx_pc gfx_rect_on_3d). */
    if (!sUnified && sPhase3D) sIntDirty = true; else sNatDirty = true;
    PROF_BEGIN();

    for (size_t s = 0; s < num_sprites; s++) {
        const Vtx2D *a = &q[s*2+0], *b = &q[s*2+1];
        {
            extern int gfx_trace_frames;
            extern void port_log(const char *fmt, ...);
            if (gfx_trace_frames > 0)
                port_log("  2d.s: (%u,%u)-(%u,%u) uv(%d,%d)-(%d,%d) col %02X%02X%02X%02X tex %u(%dx%d) ua=%d te=%d mod=%d add=%d\n",
                         a->x, a->y, b->x, b->y, a->u, a->v, b->u, b->v,
                         b->r, b->g, b->b, b->a,
                         tex ? sBoundTex[0] : 0, tex ? tex->w : 0, tex ? tex->h : 0,
                         (int)sUseAlpha,
                         (sCurShader && sCurShader->cc.opt_texture_edge) ? 1 : 0,
                         (int)modulate, (int)sTexAdd);
        }
        int x0 = a->x, x1 = b->x, y0 = a->y, y1 = b->y;
        float u0 = a->u, u1 = b->u, v0 = a->v, v1 = b->v;
        if (x1 < x0) { int t = x0; x0 = x1; x1 = t; float tu = u0; u0 = u1; u1 = tu; }
        if (y1 < y0) { int t = y0; y0 = y1; y1 = t; float tv = v0; v0 = v1; v1 = tv; }
        if (x1 <= x0 || y1 <= y0) continue;
        const float dudx = (u1 - u0) / (float)(x1 - x0);
        const float dvdy = (v1 - v0) / (float)(y1 - y0);
        int cx0 = imax(imax(x0, sScX0), 0), cx1 = imin(imin(x1, sScX1), sW);
        int cy0 = imax(imax(y0, sScY0), 0), cy1 = imin(imin(y1, sScY1), sH);
        if (cx0 >= cx1 || cy0 >= cy1) continue; /* wholly clipped (e.g. menu strips past the right edge) */
        const int cr = b->r, cg = b->g, cb2 = b->b, ca = b->a; /* GU: colour of 2nd vertex */
        /* Per-sprite constants hoisted out of the pixel loop. amin folds the
         * texture-edge (0x55) and near-zero (8) alpha rejects. "plain" = the
         * texel is the final colour (no combiner input, or a white opaque
         * prim, which is what nearly every HUD sprite and menu tile uses). */
        const bool use_alpha = sUseAlpha;
        const int amin = use_alpha ? ((sCurShader && sCurShader->cc.opt_texture_edge) ? 0x55 : 8) : 0;
        if (!tex && (!use_alpha || ca >= 255) && cx0 == 0 && cy0 == 0 && cx1 == sW && cy1 == sH) {
            target_covered(); /* this solid rect is about to overwrite the whole target */
        } else {
            target_ready();
        }
        const bool rgb_tex = tex && sCurShader && sCurShader->rgb_tex, rgb_in = !sCurShader || sCurShader->rgb_in;
        const bool a_tex = tex && sCurShader && sCurShader->a_tex, a_in = !sCurShader || sCurShader->a_in;
        const bool rgb_texa = sCurShader && sCurShader->rgb_texa, rgb_decal = sCurShader && sCurShader->rgb_decal;
        /* plain: the texel IS the pixel (both channels from the texture, no
         * input, or a white opaque input that changes nothing). */
        const bool t16 = tex && tex->is16; const void *texpx = tex ? tex->px : NULL;
        /* plain raw-copy fast path applies only to 8888 storage (16-bit needs
         * per-texel unpack, so those fall to the general loop below). */
        if (gfx_soft_hud_box < 0) { const char *e = getenv("MK64_HUDFILTER"); gfx_soft_hud_box = !(e && e[0] == '0'); }
        /* shrunk 1..3x along S: area-average (see box_row) */
        const bool boxf = tex && gfx_soft_hud_box && dudx > 1.02f && dudx <= 3.0f && cx1 - cx0 <= BOX_MAX;
        const bool plain = !boxf && tex && !t16 && rgb_tex && a_tex && !rgb_texa &&
                           ((!rgb_in && !a_in) || (!sTexAdd && cr == 255 && cg == 255 && cb2 == 255 && ca == 255));
        const int tw = tex ? tex->w : 0, th = tex ? tex->h : 0;
        const int mu = tex ? pow2mask(tw) : -1, mv = tex ? pow2mask(th) : -1;
        const int ws2 = tex ? tex->wrap_s : 0, wt2 = tex ? tex->wrap_t : 0; /* pinned: the row[] stores are an aliasing barrier */
        const int32_t duf = tex ? to_fix16(dudx) : 0;
        {
            SprJob j;
            j.fb = sFB; j.texpx = texpx; j.u0 = u0; j.v0 = v0; j.dudx = dudx; j.dvdy = dvdy;
            j.w = sW; j.x0 = x0; j.y0 = y0; j.cx0 = cx0; j.cx1 = cx1; j.cy0 = cy0; j.cy1 = cy1; j.cr = cr; j.cg = cg; j.cb = cb2; j.ca = ca; j.amin = amin;
            j.tw = tw; j.th = th; j.mu = mu; j.mv = mv; j.ws = ws2; j.wt = wt2; j.addR = sAddR; j.addG = sAddG; j.addB = sAddB; j.duf = duf;
            j.tex = tex != NULL; j.t16 = t16; j.use_alpha = use_alpha; j.plain = plain; j.boxf = boxf; j.rgb_tex = rgb_tex; j.rgb_in = rgb_in; j.a_tex = a_tex; j.a_in = a_in;
            j.rgb_texa = rgb_texa; j.rgb_decal = rgb_decal; j.tadd = sTexAdd;
            if (!queue_sprite(&j)) spr_rows(&j, cy0, cy1);
        }
    }
    PROF_END(PROF_R2D);
}

/* -------------------------------------------------------------- frame --- */
/* Two render targets (device round 5: "only downscale the 3D, keep text and
 * icons crisp"):
 *   NATIVE   -- the mode's base size (the output size for CONVERT / 320x240 STRETCH,CROP).
 *               All 2D (texrects, ortho HUD quads, menus) draws here, always
 *               full-resolution. This is what gets presented.
 *   INTERNAL -- native scaled by the dynamic-res ladder. Perspective 3D draws
 *               here. When the frame switches to a 2D draw (gfx_pc calls
 *               gfx_scegu_set_phase(0)) the internal image is nearest-upscaled
 *               INTO native, coverage-masked by its alpha (cleared to 0, the
 *               rasterizer writes 255), then cleared so later 3D batches can
 *               composite on top again. Depth stays per-target.
 * sFB/sZB/sW/sH always alias the CURRENT target so the raster code is
 * unchanged. gfx_current_dimensions follows the current target so gfx_pc's
 * viewport/scissor/2D mapping use the right size. */
static uint16_t *sNatZB SAVESTATE_EXCLUDE;
static uint32_t *sIntFB SAVESTATE_EXCLUDE; static uint16_t *sIntZB SAVESTATE_EXCLUDE;
static int sNatW SAVESTATE_EXCLUDE, sNatH SAVESTATE_EXCLUDE, sIntW SAVESTATE_EXCLUDE, sIntH SAVESTATE_EXCLUDE;
static int sWantNatW SAVESTATE_EXCLUDE, sWantNatH SAVESTATE_EXCLUDE, sWantIntW SAVESTATE_EXCLUDE, sWantIntH SAVESTATE_EXCLUDE; /* requested by the WM */
/* Internal size == native (ladder at 100%): the two-target split is pure
 * overhead there, so 3D draws STRAIGHT to native and every seed/composite is
 * skipped. This makes the top rung the CHEAPEST one (no ~2 ms composite), and
 * it's also the most correct compositing order -- sky, track, karts and the
 * alpha-blended item boxes all blend against what's actually beneath them on
 * one buffer, exactly as the N64 does. (sUnified is declared with the phase
 * flags above so the raster path can see it.) */
/* Exact nearest-neighbour maps between the targets (x * w_to / w_from with
 * integer division, no 16.16 truncation): quadrant edges land on the same
 * pixel in both, so the results-screen scenes meet their black panels with
 * no seam (device round 5). Rebuilt whenever a size changes. */
#define MAP_MAX 512
static uint16_t sN2I_x[MAP_MAX] SAVESTATE_EXCLUDE, sN2I_y[MAP_MAX] SAVESTATE_EXCLUDE; /* native px -> internal px */
static uint16_t sI2N_x[MAP_MAX] SAVESTATE_EXCLUDE, sI2N_y[MAP_MAX] SAVESTATE_EXCLUDE; /* internal px -> native px */
static void build_maps(void) {
    if (sNatW <= 0 || sNatH <= 0 || sIntW <= 0 || sIntH <= 0) return;
    for (int x = 0; x < sNatW && x < MAP_MAX; x++) sN2I_x[x] = (uint16_t)(x * sIntW / sNatW);
    for (int y = 0; y < sNatH && y < MAP_MAX; y++) sN2I_y[y] = (uint16_t)(y * sIntH / sNatH);
    for (int x = 0; x < sIntW && x < MAP_MAX; x++) sI2N_x[x] = (uint16_t)(x * sNatW / sIntW);
    for (int y = 0; y < sIntH && y < MAP_MAX; y++) sI2N_y[y] = (uint16_t)(y * sNatH / sIntH);
}
static void nat_ready(void) {
    if (sNatStale) { memset(sNatFB, 0, (size_t)sNatW * sNatH * 4); sNatStale = false; }
}
static void int_ready(void) {
    if (sIntStale) { memset(sIntFB, 0, (size_t)sIntW * sIntH * 4); sIntStale = false; }
}
/* Before writing the current target (sFB aliases one of the two). */
static void target_ready(void) { if (sFB == sNatFB) nat_ready(); else int_ready(); }
/* The next write is an opaque fill of the whole current target. */
static void target_covered(void) {
    if (sFB == sNatFB) sNatStale = false;
    else { sIntStale = false; sIntFull = true; }
}
/* Presented image: always the native target (composited at end_frame). */
uint32_t *gfx_soft_get_framebuffer(int *w, int *h) { queue_drain(); if (w) *w = sNatW; if (h) *h = sNatH; return sNatFB; }

static void alloc_target(uint32_t **fb, uint16_t **zb, int *w, int *h, int nw, int nh) {
    if (*fb && *w == nw && *h == nh) return;
    free(*fb); free(*zb);
    *w = nw; *h = nh;
    *fb = (uint32_t *)malloc((size_t)nw * nh * 4);
    *zb = (uint16_t *)malloc((size_t)nw * nh * 2);
}

static void select_target(bool is3d) {
    extern struct GfxDimensions gfx_current_dimensions;
    sPhase3D = is3d;
    if (is3d && !sUnified) { sFB = sIntFB; sZB = sIntZB; sW = sIntW; sH = sIntH; }
    else                   { sFB = sNatFB; sZB = sNatZB; sW = sNatW; sH = sNatH; }
    sScX0 = 0; sScY0 = 0; sScX1 = sW; sScY1 = sH;
    sVpX = 0; sVpY = 0; sVpW = sW; sVpH = sH;
    gfx_current_dimensions.width = (uint32_t)sW;
    gfx_current_dimensions.height = (uint32_t)sH;
    gfx_current_dimensions.aspect_ratio = sH ? (float)sW / (float)sH : 1.0f;
}

/* Nearest-upscale the internal 3D image into native where the 3D wrote
 * (alpha == 255), then clear it for any later 3D batch this frame. */
static void composite_internal(void) {
    if (!sIntFB || !sNatFB || sIntW <= 0 || sIntH <= 0) return;
    PROF_BEGIN();
    /* Every internal pixel opaque (a race frame opens with a full-screen fill
     * on this target): the alpha test would pass everywhere, so it is a plain
     * nearest upscale that overwrites all of native -- no clear of its own. */
    const bool full = sIntFull && !sIntStale;
    if (!full) nat_ready();
    if (full) {
        for (int y = 0; y < sNatH; y++) {
            const uint32_t *src = sIntFB + sN2I_y[y] * sIntW;
            uint32_t *dst = sNatFB + y * sNatW;
            for (int x = 0; x < sNatW; x++) dst[x] = src[sN2I_x[x]];
        }
        sNatStale = false;
    } else if (sIntW == sNatW && sIntH == sNatH) {
        for (int i = 0; i < sNatW * sNatH; i++) if (sIntFB[i] >> 24) sNatFB[i] = sIntFB[i];
    } else {
        for (int y = 0; y < sNatH; y++) {
            const uint32_t *src = sIntFB + sN2I_y[y] * sIntW;
            uint32_t *dst = sNatFB + y * sNatW;
            for (int x = 0; x < sNatW; x++) {
                const uint32_t p = src[sN2I_x[x]];
                if (p >> 24) dst[x] = p;
            }
        }
    }
    sIntStale = true; sIntFull = false; /* cleared before any later 3D write this frame */
    sIntDirty = false;
    sNatDirty = true;
    PROF_END(PROF_COMP);
}

/* WM -> backend: base (presented) size and the ladder's internal 3D size.
 * Buffers are (re)allocated lazily at the next start_frame. */
void gfx_soft_set_render_res(int nat_w, int nat_h, int int_w, int int_h) {
    sWantNatW = nat_w; sWantNatH = nat_h;
    sWantIntW = int_w > 0 ? int_w : nat_w;
    sWantIntH = int_h > 0 ? int_h : nat_h;
}
void gfx_soft_get_internal(int *w, int *h) { if (w) *w = sIntW; if (h) *h = sIntH; }

/* Entering 3D after 2D content exists (sky quads, menu backdrop): seed the
 * internal colour with a nearest-downsample of native so alpha-blended 3D
 * (item boxes, exhaust) blends against the real backdrop. Alpha is written 0
 * so those pixels still count as "not drawn" for the composite. */
static void seed_internal_from_native(void) {
    PROF_BEGIN();
    nat_ready();
    sIntStale = false; sIntFull = false; /* every internal pixel is rewritten, alpha 0 */
    if (sIntW == sNatW && sIntH == sNatH) {
        for (int i = 0; i < sIntW * sIntH; i++) sIntFB[i] = sNatFB[i] & 0x00FFFFFFu;
        PROF_END(PROF_COMP);
        return;
    }
    for (int y = 0; y < sIntH; y++) {
        const uint32_t *src = sNatFB + sI2N_y[y] * sNatW;
        uint32_t *dst = sIntFB + y * sIntW;
        for (int x = 0; x < sIntW; x++) dst[x] = src[sI2N_x[x]] & 0x00FFFFFFu;
    }
    PROF_END(PROF_COMP);
}

/* gfx_pc direct-call: switch the draw target for the next batch. */
void gfx_scegu_set_phase(int is3d) {
    if ((bool)is3d == sPhase3D) return;
    if (!sUnified) { /* unified: everything is already on native, nothing to move */
        queue_drain();
        if (!is3d && sIntDirty) composite_internal();
        if (is3d && sNatDirty) seed_internal_from_native();
    }
    select_target((bool)is3d);
}

static void ensure_targets(void) {
    extern struct GfxDimensions gfx_current_dimensions;
    if (sWantNatW <= 0) { /* no WM request yet: native = whatever gfx_pc has */
        sWantNatW = (int)gfx_current_dimensions.width; sWantNatH = (int)gfx_current_dimensions.height;
        sWantIntW = sWantNatW; sWantIntH = sWantNatH;
    }
    const int ow = sNatW, oh = sNatH, iw = sIntW, ih = sIntH;
    alloc_target(&sNatFB, &sNatZB, &sNatW, &sNatH, sWantNatW, sWantNatH);
    alloc_target(&sIntFB, &sIntZB, &sIntW, &sIntH, sWantIntW, sWantIntH);
    sUnified = (sIntW == sNatW && sIntH == sNatH);
    sGateScale = (sNatW > 0 && sNatH > 0) ? (float)((double)sIntW * sIntH / ((double)sNatW * sNatH)) : 1.0f;
    if (ow != sNatW || oh != sNatH || iw != sIntW || ih != sIntH) { build_maps(); sNatStale = sIntStale = true; sIntFull = false; }
}

static void gfx_soft_init(void) {
    unpack_lut_init();
    if (!sTexArena) {
        sTexArena = aligned_alloc(16, TEXARENA_SZ);
        if (!sTexArena) { fprintf(stderr, "gfx_soft: cannot allocate the %u MB texture arena\n", (unsigned) (TEXARENA_SZ >> 20)); abort(); }
    }
    ensure_targets(); select_target(false);
}
static void gfx_soft_on_resize(void) { queue_drain(); ensure_targets(); select_target(sPhase3D); }
u32 gfx_soft_frames_rendered SAVESTATE_EXCLUDE; /* frames that reached end_frame (frameskip excluded) */
static void gfx_soft_start_frame(void) {
    queue_drain();
    ensure_targets();
    PROF_BEGIN();
    memset(sNatZB, 0xFF, (size_t)sNatW * sNatH * 2);
    sNatStale = true; /* colour: cleared lazily (target_ready) */
    if (!sUnified) { /* the internal buffer is unused in unified mode */
        sIntStale = true;
        memset(sIntZB, 0xFF, (size_t)sIntW * sIntH * 2);
    }
    sIntFull = false;
    PROF_END(PROF_CLR);
    sIntDirty = false; sNatDirty = false; sHad3D = false;
    select_target(true); /* frames open in the 3D phase; gfx_pc flips as needed */
}
static void gfx_soft_end_frame(void) {
    queue_drain();
    if (!sUnified && sIntDirty) composite_internal();
    nat_ready(); /* nothing reached native this frame: present it cleared */
    gfx_soft_last_frame_had_3d = sHad3D;
    gfx_soft_frames_rendered++;
    select_target(false); /* leave native current for present/menu/dumps */
}
static void gfx_soft_finish_render(void) { }

/* -------------------------------------------------------------- shims --- */
/* gfx_pc.c calls these sceGu/texman helpers directly; software equivalents. */
void gfx_scegu_set_cull_mode(uint32_t cull) { (void)cull; /* GE-only API; winding cull lives in gfx_sp_tri1 */ }
void gfx_scegu_set_texfunc_add(bool on) { sTexAdd = on; }
void gfx_soft_set_texadd(bool on, int r, int g, int b) { sTexAdd = on; sAddR = r; sAddG = g; sAddB = b; }
void gfx_soft_set_fog(bool on, int r, int g, int b, int a) { sFogPx = on; sFogR = r; sFogG = g; sFogB = b; sFogA = a; }
void gfx_scegu_reset_texfunc_add(void) { sTexAdd = false; sTexLerp = false; sFogPx = false; sEdgeOpaque = false; }
/* TEX_EDGE without FORCE_BL (gfx_pc, X12 / OoT 7120396): the RDP never blends such a pixel with memory --
 * it is written as the texel's own colour past the alpha test, or not at all. */
void gfx_soft_set_edge_opaque(bool on) { sEdgeOpaque = on; }
/* MK64_FILLRULE: gfx_pc says when the draw is blended or alpha-tested without AA_EN (see own_edge) */
void gfx_soft_set_own_edges(bool on) { sOwnTri = on; }
void gfx_soft_set_texlerp(bool on, int r, int g, int b) { sTexLerp = on; sLerpR = r; sLerpG = g; sLerpB = b; }
void gfx_scegu_sync_pending(void) { }
void gfx_scegu_upload_texture(const uint8_t *buf, int w, int h, unsigned int type) { gfx_soft_upload_texture(buf, w, h, type); }
int  gfx_vram_space_available(void) { return 1; }

int  texman_usage_percent(void) { return (int)(sArenaUsed * 100 / TEXARENA_SZ); }
int  texman_can_hold(unsigned int num, unsigned int bytes) {
    (void)num;
    /* TEX32: an expanded 16-bit upload takes twice its source size (bytes is
     * sized by the source format, 2 bytes a texel; 32-bit sources are
     * over-counted, so it flushes early). */
    return sArenaUsed + (size_t) bytes * (tex32_expand(bytes / 2u) ? 2u : 1u) <= TEXARENA_SZ;
}
void texman_bind_tex(unsigned int num) { sBoundTex[sTexUploadTile] = num; }
void texman_clear(void) { queue_drain(); sArenaUsed = 0; memset(sTex, 0, sizeof(sTex)); sNextTexId = 1; box_cache_clear(); shrunk_clear(); }

/* Framebuffer readback (copy_framebuffer): the race-start wipe and the
 * stadium TV screens ask for small patches of the PREVIOUS frame at N64
 * 320x240 coordinates, stored as big-endian N64 RGBA16 tiles that re-enter
 * through the normal texture import next frame. The soft renderer owns its
 * framebuffer, so unlike the PSP's deferred GPU readback this is a direct
 * nearest-neighbour copy from sFB (which still holds the last rendered frame
 * while the game builds the next display list). The stub here was why the
 * transition wipe drew see-through and the Jumbotrons were blank. */
void port_fb_copy_request(int x, int y, int w, int h, uint16_t *target) {
    /* Always read the NATIVE (presented, composited) target -- the internal
     * 3D buffer is cleared once composited and may be a different size. */
    queue_drain();
    const uint32_t *fb = sNatFB; const int fw = sNatW, fh = sNatH;
    if (!fb || !target || w <= 0 || h <= 0 || w > 320 || h > 240 || fw <= 0 || fh <= 0) return;
    { extern void port_fb_tile_note(void *target, unsigned int bytes); port_fb_tile_note(target, (unsigned int)(w * h * 2)); } /* rewritten every frame: keeps its content hash */
    for (int ty = 0; ty < h; ty++) {
        int fy = (y + ty) * fh / 240;
        if (fy < 0) fy = 0;
        if (fy >= fh) fy = fh - 1;
        const uint32_t *row = &fb[fy * fw];
        for (int tx = 0; tx < w; tx++) {
            int fx = (x + tx) * fw / 320;
            if (fx < 0) fx = 0;
            if (fx >= fw) fx = fw - 1;
            const uint32_t p = row[fx];
            /* ARGB8888 -> N64 RGBA16 (r[15:11] g[10:6] b[5:1] a[0]=1), BE. */
            const uint16_t v = (uint16_t)(((p >> 8) & 0xF800) | ((p >> 5) & 0x07C0) | ((p >> 2) & 0x003E) | 1);
            target[ty * w + tx] = (uint16_t)((v >> 8) | (v << 8));
        }
    }
}

/* Debug: dump the framebuffer as a binary PPM (for headless verification). */
void gfx_soft_dump_ppm(const char *path) {
    if (!sNatFB) return;
    queue_drain();
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", sNatW, sNatH);
    for (int i = 0; i < sNatW * sNatH; i++) {
        uint32_t p = sNatFB[i];
        uint8_t rgb[3] = { (uint8_t)(p >> 16), (uint8_t)(p >> 8), (uint8_t)p };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

struct GfxRenderingAPI gfx_soft_api = {
    gfx_soft_z_is_from_0_to_1,
    gfx_soft_unload_shader,
    gfx_soft_load_shader,
    gfx_soft_create_and_load_new_shader,
    gfx_soft_lookup_shader,
    gfx_soft_shader_get_info,
    gfx_soft_new_texture,
    gfx_soft_select_texture,
    gfx_soft_upload_texture,
    gfx_soft_set_sampler_parameters,
    gfx_soft_set_depth_test,
    gfx_soft_set_depth_mask,
    gfx_soft_set_zmode_decal,
    gfx_soft_set_viewport,
    gfx_soft_set_scissor,
    gfx_soft_set_use_alpha,
    gfx_soft_draw_triangles,
    gfx_soft_init,
    gfx_soft_on_resize,
    gfx_soft_start_frame,
    gfx_soft_end_frame,
    gfx_soft_finish_render,
};
