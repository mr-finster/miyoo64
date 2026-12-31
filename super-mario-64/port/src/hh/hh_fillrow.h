/* hh_fillrow.h: a row of a triangle without a texture, eight pixels at a time (ARM, NEON). From the Diddy Kong Racing port:
 * row_fill is cacuracaptors' (MIT, pull request 91), row_fillz the same for a depth test, blending and fog.
 * The plain loop's fixed point: each span's start converted anew, the steps added modulo 2^32, clamped, div255: the same
 * pixels. Nothing outside the row is read or written, so two cores can draw neighbouring rows. */
#ifndef HH_FILLROW_H
#define HH_FILLROW_H
#include <arm_neon.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef struct {
    int32x4_t dacc;                 /* B G R A 16.16 steps a pixel */
    float32x4_t da;                 /* and as floats, for the next span's start */
    float zdx; int32_t zdq;
    int zbias, amin, fga;           /* fga: a fogged draw's constant alpha, -1 none */
    bool flat, alpha, ablend, fog, dmask;
    uint8_t fogb, fogg, fogr;
} FillRow;
#define FILLROW_SPAN 16             /* the renderer's PERSP_SPAN */
#define FILL8(V, V4) ({ const int32x4_t v1 = vaddq_s32(V, V4);                                          \
        const uint8x8_t o8 = vqmovn_u16(vcombine_u16(vqshrun_n_s32(V, 16), vqshrun_n_s32(v1, 16)));     \
        V = vaddq_s32(v1, V4); o8; })
#define FILLDIV(X) ({ const uint16x8_t x_ = (X); vshrn_n_u16(vaddq_u16(vaddq_u16(x_, vdupq_n_u16(1)), vshrq_n_u16(x_, 8)), 8); })
#define FILLMIX(C, X, F, Y) FILLDIV(vmlal_u8(vmull_u8(C, X), F, Y)) /* div255(C*X + F*Y) */
static inline int fill_ch(float32x2_t v, int lane) { const float f = lane ? vget_lane_f32(v, 1) : vget_lane_f32(v, 0); const int c = (int32_t)(f * 65536.0f) >> 16; return c < 0 ? 0 : c > 255 ? 255 : c; }
/* one colour over a whole row (a triangle of one shade, no depth test) */
static void row_fill1(const FillRow *T, uint32_t *fb, int n, float32x4_t A) {
    int b = fill_ch(vget_low_f32(A), 0), g = fill_ch(vget_low_f32(A), 1), r = fill_ch(vget_high_f32(A), 0), a = fill_ch(vget_high_f32(A), 1), i = 0;
    if (T->fog) {
#define FILLDIV1(X) ({ const uint32_t x_ = (uint32_t)(X); (int)((x_ + 1 + (x_ >> 8)) >> 8); })
        b = FILLDIV1(b * (255 - a) + T->fogb * a); g = FILLDIV1(g * (255 - a) + T->fogg * a); r = FILLDIV1(r * (255 - a) + T->fogr * a);
        if (T->fga >= 0) a = T->fga;
#undef FILLDIV1
    }
    if (T->alpha && a < T->amin) return;
    if (T->alpha && T->ablend && a < 255) {
        const uint16x8_t sb = vdupq_n_u16((uint16_t)(b * a)), sg = vdupq_n_u16((uint16_t)(g * a)), sr = vdupq_n_u16((uint16_t)(r * a));
        const uint8x8_t ia = vdup_n_u8((uint8_t)(255 - a));
        for (; i < n; i += 8) {
            uint32_t t[8], *f = fb + i;
            const int m = n - i;
            if (m < 8) { memset(t, 0, sizeof t); for (int k = 0; k < m; k++) t[k] = f[k]; f = t; }
            uint8x8x4_t o = vld4_u8((const uint8_t *)f);
            o.val[0] = FILLDIV(vmlal_u8(sb, o.val[0], ia)); o.val[1] = FILLDIV(vmlal_u8(sg, o.val[1], ia)); o.val[2] = FILLDIV(vmlal_u8(sr, o.val[2], ia));
            o.val[3] = vdup_n_u8(255);
            vst4_u8((uint8_t *)f, o);
            if (m < 8) for (int k = 0; k < m; k++) fb[i + k] = t[k];
        }
        return;
    }
    const uint32_t c = 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
    const uint32x4_t c4 = vdupq_n_u32(c);
    for (; i + 8 <= n; i += 8) { vst1q_u32(fb + i, c4); vst1q_u32(fb + i + 4, c4); }
    for (; i < n; i++) fb[i] = c;
}
/* opaque, no depth test: the shade alone */
static void row_fill(const FillRow *T, uint32_t *fb, int n, float32x4_t A) {
    static const int32_t k03[4] = { 0, 1, 2, 3 };
    const int32x4_t iota = vld1q_s32(k03), d = T->dacc;
    const int32x2_t dl = vget_low_s32(d), dh = vget_high_s32(d);
    const int32x4_t pb = vmulq_lane_s32(iota, dl, 0), pg = vmulq_lane_s32(iota, dl, 1), pr = vmulq_lane_s32(iota, dh, 0);
    const int32x4_t b4 = vshlq_n_s32(vdupq_lane_s32(dl, 0), 2), g4 = vshlq_n_s32(vdupq_lane_s32(dl, 1), 2), r4 = vshlq_n_s32(vdupq_lane_s32(dh, 0), 2);
    const bool one = (vgetq_lane_s32(d, 0) | vgetq_lane_s32(d, 1) | vgetq_lane_s32(d, 2)) == 0;
    while (n > 0) {
        const int span = n > FILLROW_SPAN ? FILLROW_SPAN : n;
        const int32x4_t q = vcvtq_n_s32_f32(A, 16);
        if (one) { /* the span's one colour */
            const uint8x8_t c8 = vqmovn_u16(vcombine_u16(vqshrun_n_s32(vsetq_lane_s32(255 << 16, q, 3), 16), vdup_n_u16(0)));
            const uint32x4_t c = vdupq_lane_u32(vreinterpret_u32_u8(c8), 0);
            int i = 0;
            for (; i + 4 <= span; i += 4) vst1q_u32(fb + i, c);
            for (; i < span; i++) fb[i] = vgetq_lane_u32(c, 0);
        } else {
            int32x4_t b = vaddq_s32(vdupq_lane_s32(vget_low_s32(q), 0), pb), g = vaddq_s32(vdupq_lane_s32(vget_low_s32(q), 1), pg), r = vaddq_s32(vdupq_lane_s32(vget_high_s32(q), 0), pr);
            for (int i = 0; i < span; i += 8) {
                uint8x8x4_t o;
                o.val[0] = FILL8(b, b4); o.val[1] = FILL8(g, g4); o.val[2] = FILL8(r, r4); o.val[3] = vdup_n_u8(255);
                if (span - i >= 8) vst4_u8((uint8_t *)(fb + i), o);
                else { uint32_t t[8]; vst4_u8((uint8_t *)t, o); for (int k = i; k < span; k++) fb[k] = t[k - i]; }
            }
        }
        A = vaddq_f32(A, vmulq_n_f32(T->da, (float)span));
        fb += span; n -= span;
    }
}
/* tested against the depth (zp, NULL: not), blended, fogged */
static void row_fillz(const FillRow *T, uint32_t *fb, uint16_t *zp, int n, float zf, float32x4_t A) {
    static const int32_t k03[4] = { 0, 1, 2, 3 };
    const int32x4_t iota = vld1q_s32(k03), d = T->dacc;
    const int32x2_t dl = vget_low_s32(d), dh = vget_high_s32(d);
    const int32x4_t pb = vmulq_lane_s32(iota, dl, 0), pg = vmulq_lane_s32(iota, dl, 1), pr = vmulq_lane_s32(iota, dh, 0), pa = vmulq_lane_s32(iota, dh, 1);
    const int32x4_t b4 = vshlq_n_s32(vdupq_lane_s32(dl, 0), 2), g4 = vshlq_n_s32(vdupq_lane_s32(dl, 1), 2);
    const int32x4_t r4 = vshlq_n_s32(vdupq_lane_s32(dh, 0), 2), a4 = vshlq_n_s32(vdupq_lane_s32(dh, 1), 2);
    const int32x4_t pz = vmulq_n_s32(iota, T->zdq), z4 = vdupq_n_s32((int32_t)((uint32_t)T->zdq << 2));
    const uint16x8_t bias = vdupq_n_u16((uint16_t)T->zbias);
    const uint8x8_t k255 = vdup_n_u8(255), amin = vdup_n_u8((uint8_t)T->amin);
    const uint8x8_t fgb = vdup_n_u8(T->fogb), fgg = vdup_n_u8(T->fogg), fgr = vdup_n_u8(T->fogr), fga8 = vdup_n_u8((uint8_t)T->fga);
    const bool fog = T->fog, fga = fog && T->fga >= 0, alpha = T->alpha, ablend = T->ablend, zw = zp && T->dmask;
    while (n > 0) {
        const int span = n > FILLROW_SPAN ? FILLROW_SPAN : n;
        const int32x4_t q = vcvtq_n_s32_f32(A, 16);
        int32x4_t b = vaddq_s32(vdupq_lane_s32(vget_low_s32(q), 0), pb), g = vaddq_s32(vdupq_lane_s32(vget_low_s32(q), 1), pg);
        int32x4_t r = vaddq_s32(vdupq_lane_s32(vget_high_s32(q), 0), pr), a = vaddq_s32(vdupq_lane_s32(vget_high_s32(q), 1), pa);
        int32x4_t z = vaddq_s32(vdupq_n_s32((int32_t)((zf < -1.0f ? -1.0f : zf > 2.0f ? 2.0f : zf) * (65535.0f * 256.0f))), pz);
        for (int i = 0; i < span; i += 8) {
            const int m = span - i;
            uint32_t tf[8]; uint16_t tz[8]; /* a short end goes by way of these */
            uint32_t *f = fb + i; uint16_t *zq = zp ? zp + i : NULL;
            uint8x8_t keep = k255;
            uint16x8_t uz = bias, zo = bias;
            if (m < 8) { for (int k = 0; k < 8; k++) tf[k] = k < m ? f[k] : 0; f = tf; }
            if (zp) {
                if (m < 8) { for (int k = 0; k < 8; k++) tz[k] = k < m ? zq[k] : 0; zq = tz; }
                const int32x4_t z1 = vaddq_s32(z, z4);
                uz = vcombine_u16(vqshrun_n_s32(z, 8), vqshrun_n_s32(z1, 8));
                z = vaddq_s32(z1, z4);
                zo = vld1q_u16(zq);
                keep = vmovn_u16(vcleq_u16(uz, vqaddq_u16(zo, bias)));
            }
            uint8x8x4_t o;
            o.val[0] = FILL8(b, b4); o.val[1] = FILL8(g, g4); o.val[2] = FILL8(r, r4); o.val[3] = k255;
            const uint8x8_t a8 = FILL8(a, a4), fa = fga ? fga8 : a8;
            if (alpha) keep = vand_u8(keep, vcge_u8(fa, amin));
            if (vget_lane_u64(vreinterpret_u64_u8(keep), 0) == 0) continue;
            if (fog) {
                const uint8x8_t ia = vmvn_u8(a8);
                o.val[0] = FILLMIX(o.val[0], ia, fgb, a8); o.val[1] = FILLMIX(o.val[1], ia, fgg, a8); o.val[2] = FILLMIX(o.val[2], ia, fgr, a8);
            }
            const uint8x8x4_t was = vld4_u8((const uint8_t *)f);
            if (alpha && ablend) { /* (255: the colour itself, as div255(255 * x) is) */
                const uint8x8_t ifa = vmvn_u8(fa);
                o.val[0] = FILLMIX(o.val[0], fa, was.val[0], ifa); o.val[1] = FILLMIX(o.val[1], fa, was.val[1], ifa); o.val[2] = FILLMIX(o.val[2], fa, was.val[2], ifa);
            }
            for (int k = 0; k < 4; k++) o.val[k] = vbsl_u8(keep, o.val[k], was.val[k]);
            vst4_u8((uint8_t *)f, o);
            if (zw) vst1q_u16(zq, vbslq_u16(vreinterpretq_u16_s16(vmovl_s8(vreinterpret_s8_u8(keep))), uz, zo));
            if (m < 8) {
                for (int k = 0; k < m; k++) fb[i + k] = tf[k];
                if (zw) for (int k = 0; k < m; k++) zp[i + k] = tz[k];
            }
        }
        A = vaddq_f32(A, vmulq_n_f32(T->da, (float)span));
        zf += T->zdx * (float)span;
        fb += span; if (zp) zp += span; n -= span;
    }
}
/* the row: A = the shade { b, g, r, a } and zf the depth at its first pixel; z: the depth row, NULL without a depth test */
static void __attribute__((noinline)) fill_row(const FillRow *T, uint32_t *fb, uint16_t *z, int n, float zf, float32x4_t A) {
    if (z) row_fillz(T, fb, z, n, zf, A);
    else if (T->flat) row_fill1(T, fb, n, A);
    else if (T->alpha || T->fog) row_fillz(T, fb, NULL, n, zf, A);
    else row_fill(T, fb, n, A);
}
#undef FILL8
#undef FILLDIV
#undef FILLMIX
#endif
