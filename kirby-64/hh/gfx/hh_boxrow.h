/* The area filter of shrunk 2D sprites (box_row, box_rows_v) in NEON, included by gfx_soft.c after box_row (BOXNEON8=0: the loops there).
 *
 * Kirby 64's effects (fire, ice, sparks, the smoke of a stone) are texture rectangles drawn smaller than their textures, a new size each
 * picture, so their rows are never found in box_row_cached's store: each pixel is a sum over the texels it covers, then four integer divisions,
 * once along the row and once down it. That was up to a third of a picture's work with an ability in use. The same numbers here, to the bit:
 *   - along the row a pixel is the difference of two running sums: with p = colour x alpha, P[t] = the sum of 256 p before texel t, the pixel from s
 *     to e is P[te] + p[te] (frac(e) >> 8) - P[ts] - p[ts] ((frac(s) + 255) >> 8). These are box_row's weights: its first texel's
 *     is (65536 - frac(s)) >> 8, its last one's frac(e) >> 8, those between 256. The sums may wrap, their difference does not;
 *   - down it, eight pixels of each row at a time;
 *   - floor(x / d) with x <= 255 d (box_quot): x times 1 / d in floats, a hundredth less, is that or one less; the rest says which. */
#ifndef HH_BOXROW_H
#define HH_BOXROW_H
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#define HH_BOXROW 1
#include <malloc.h>
static int sBoxNeon8 SAVESTATE_EXCLUDE = -1;
static inline bool box_neon(void) {
    if (__builtin_expect(sBoxNeon8 < 0, 0)) { const char *e = getenv(HH_ENV("BOXNEON8")); sBoxNeon8 = !(e && e[0] == '0'); }
    return sBoxNeon8 > 0;
}
/* four pixels: B, G, R over kd and A over sw, rounded down, as one word each; 0 where kd is 0 (in assembly: this compiler copies the sums about, and
 * alone each of these waits for the one before) */
static inline __attribute__((always_inline)) uint32x4_t box_quot(uint32x4_t B, uint32x4_t G, uint32x4_t R, uint32x4_t A, uint32x4_t kd, uint32x4_t sw) {
    uint32x4_t t0, t1, t2, t3, t4, t5, t6, t7;
    __asm__("vcvt.f32.u32 %q8, %q12\n\tvcvt.f32.u32 %q9, %q13\n\tvcvt.f32.u32 %q4, %q0\n\tvrecpe.f32 %q10, %q8\n\tvrecpe.f32 %q11, %q9\n\t"
            "vcvt.f32.u32 %q5, %q1\n\tvrecps.f32 %q8, %q8, %q10\n\tvrecps.f32 %q9, %q9, %q11\n\tvcvt.f32.u32 %q6, %q2\n\tvcvt.f32.u32 %q7, %q3\n\t"
            "vmul.f32 %q10, %q10, %q8\n\tvmul.f32 %q11, %q11, %q9\n\t"
            "vmul.f32 %q4, %q4, %q10\n\tvmul.f32 %q5, %q5, %q10\n\tvmul.f32 %q6, %q6, %q10\n\tvmul.f32 %q7, %q7, %q11\n\t"
            "vadd.f32 %q4, %q4, %q14\n\tvadd.f32 %q5, %q5, %q14\n\tvadd.f32 %q6, %q6, %q14\n\tvadd.f32 %q7, %q7, %q14\n\t"
            "vcvt.u32.f32 %q4, %q4\n\tvcvt.u32.f32 %q5, %q5\n\tvcvt.u32.f32 %q6, %q6\n\tvcvt.u32.f32 %q7, %q7\n\t"
            "vmls.i32 %q0, %q4, %q12\n\tvmls.i32 %q1, %q5, %q12\n\tvmls.i32 %q2, %q6, %q12\n\tvmls.i32 %q3, %q7, %q13\n\t"
            "vtst.32 %q8, %q12, %q12\n\t"
            "vcge.u32 %q0, %q0, %q12\n\tvcge.u32 %q1, %q1, %q12\n\tvcge.u32 %q2, %q2, %q12\n\tvcge.u32 %q3, %q3, %q13\n\t"
            "vsub.i32 %q4, %q4, %q0\n\tvsub.i32 %q5, %q5, %q1\n\tvsub.i32 %q6, %q6, %q2\n\tvsub.i32 %q7, %q7, %q3\n\t"
            "vsli.32 %q4, %q5, #8\n\tvsli.32 %q6, %q7, #8\n\tvsli.32 %q4, %q6, #16\n\tvand %q4, %q4, %q8"
            : "+&w"(B), "+&w"(G), "+&w"(R), "+&w"(A), "=&w"(t0), "=&w"(t1), "=&w"(t2), "=&w"(t3), "=&w"(t4), "=&w"(t5), "=&w"(t6), "=&w"(t7)
            : "w"(kd), "w"(sw), "w"(vdupq_n_f32(-0.01f)));
    return t0;
}
/* n pixels (out has room to the next multiple of 8) */
static void __attribute__((noinline)) box_row_neon(uint32_t *out, int n, const void *px, bool t16, int rowbase, int32_t uf, int32_t duf, int tw, int ws,
                                                   int mu, bool premul) {
    uint32_t sum[4 * (BOX_MAX + 8)] __attribute__((aligned(16)));
    uint32_t swv[BOX_MAX + 8] __attribute__((aligned(16)));
    static __thread uint32_t *work; /* kept for good, one a thread: a row's texels, their products and the running sums */
    enum { TEX = 3 * BOX_MAX + 16 };
    if (work == NULL && (work = memalign(64, TEX * 4 * (1 + 2 + 4))) == NULL) { box_row(out, n, px, t16, rowbase, uf, duf, tw, ws, mu, premul); return; }
    uint32_t *const tx = work; uint16_t *const p = (uint16_t *)(work + TEX); uint32_t *const P = work + 3 * TEX;
    const int32_t u0 = uf - duf / 2;
    const int t0 = u0 >> 16, nt = ((u0 + n * duf) >> 16) - t0 + 1;
    const uint32_t *t = tx;
    if (!t16 && t0 >= 0 && t0 + nt <= tw) t = (const uint32_t *)px + rowbase + t0;
    else if (ws == WRAP_REPEAT) {
        int wi = wrapf(t0, tw, ws, mu);
        if (!t16) for (int i = 0, k; i < nt; i += k, wi = 0) { k = nt - i < tw - wi ? nt - i : tw - wi; memcpy(tx + i, (const uint32_t *)px + rowbase + wi, (size_t)k * 4); }
        else for (int i = 0; i < nt; i++) { tx[i] = texel_at(px, true, rowbase + wi); if (++wi == tw) wi = 0; }
    } else { /* past the sides: the side's texel */
        const int a = t0 < 0 ? (-t0 < nt ? -t0 : nt) : 0, b = t0 + nt > tw ? (tw - t0 > a ? tw - t0 : a) : nt;
        const uint32_t l = texel_at(px, t16, rowbase), r = texel_at(px, t16, rowbase + tw - 1);
        for (int i = 0; i < a; i++) tx[i] = l;
        if (!t16) memcpy(tx + a, (const uint32_t *)px + rowbase + t0 + a, (size_t)(b - a) * 4);
        else for (int i = a; i < b; i++) tx[i] = texel_at(px, true, rowbase + t0 + i);
        for (int i = b; i < nt; i++) tx[i] = r;
    }
    {
        uint32x4_t acc = vdupq_n_u32(0);
        const uint8x8_t v255 = vdup_n_u8(255);
        for (int i = 0; i < nt; i += 8) {
            uint32_t last[8];
            const uint32_t *s = t + i;
            if (i + 8 > nt) { for (int k = 0; k < 8; k++) last[k] = i + k < nt ? s[k] : 0; s = last; }
            const uint8x8x4_t c = vld4_u8((const uint8_t *)s);
            const uint8x8_t a = premul ? c.val[3] : v255;
            uint16x8x4_t m;
            m.val[0] = vmull_u8(c.val[0], a); m.val[1] = vmull_u8(c.val[1], a); m.val[2] = vmull_u8(c.val[2], a); m.val[3] = vmovl_u8(c.val[3]);
            vst4q_u16(p + i * 4, m);
#define BOX_2(k) do { const uint16x8_t q_ = vld1q_u16(p + (i + (k)) * 4); const uint32x4_t a_ = vaddq_u32(acc, vshll_n_u16(vget_low_u16(q_), 8)); \
                vst1q_u32(P + (i + (k)) * 4, acc); vst1q_u32(P + (i + (k)) * 4 + 4, a_); acc = vaddq_u32(a_, vshll_n_u16(vget_high_u16(q_), 8)); } while (0)
            BOX_2(0); BOX_2(2); BOX_2(4); BOX_2(6);
#undef BOX_2
        }
    }
    { /* the sum up to s, to e: the second is the next pixel's first, whose weight is rounded up instead of down */
        int32_t s = u0;
        unsigned at = ((unsigned)(s & 0xFFFF) + 255u) >> 8; /* the places in 1/256 of a texel, from t0 */
        uint32x4_t S = vmull_n_u16(vld1_u16(p), (uint16_t)at);
        uint32_t *o = sum, *so = swv;
        for (int i = n; i > 0; i--) {
            const int32_t e = s + duf;
            const int te = (e >> 16) - t0;
            const uint16x4_t pe = vld1_u16(p + te * 4);
            const uint32x4_t E = vmlal_n_u16(vld1q_u32(P + te * 4), pe, (uint16_t)((e >> 8) & 255));
            const unsigned to = (unsigned)((e - (t0 << 16)) >> 8);
            vst1q_u32(o, vsubq_u32(E, S)); o += 4;
            *so++ = to - at;
            S = E; at = to;
            if (e & 255) { S = vaddw_u16(S, pe); at++; }
            s = e;
        }
    }
    for (int i = n; i & 3; i++) { sum[i * 4] = sum[i * 4 + 1] = sum[i * 4 + 2] = sum[i * 4 + 3] = 0; swv[i] = 256; }
    for (int i = 0; i < n; i += 4) {
        const uint32x4x4_t x = vld4q_u32(sum + i * 4);
        const uint32x4_t sw = vld1q_u32(swv + i), kd = premul ? x.val[3] : vsubq_u32(vshlq_n_u32(sw, 8), sw);
        const uint32x2_t any = vorr_u32(vget_low_u32(kd), vget_high_u32(kd));
        vst1q_u32(out + i, vget_lane_u64(vreinterpret_u64_u32(any), 0) == 0 ? kd : box_quot(x.val[0], x.val[1], x.val[2], x.val[3], kd, sw)); /* (four clear ones: 0) */
    }
}
/* box_rows_v's sum and division: k rows of n pixels, their weights, sw their sum */
static void __attribute__((noinline)) box_mix_neon(uint32_t *out, int n, const uint32_t *const *row, const uint32_t *w, int k, uint32_t sw, bool premul) {
    const uint32x4_t vsw = vdupq_n_u32(sw), k255 = vdupq_n_u32(255u * sw);
    for (int i = 0; i < n; i += 8) {
        uint32x4_t b0 = vdupq_n_u32(0), b1 = b0, g0 = b0, g1 = b0, r0 = b0, r1 = b0, a0 = b0, a1 = b0;
        const uint32_t *const *q = row; const uint32_t *v = w; int j = k;
        do {
            const uint8x8x4_t c = vld4_u8((const uint8_t *)(*q++ + i));
            const uint16_t wj = (uint16_t)*v++;
            const uint8x8_t a = premul ? c.val[3] : vdup_n_u8(255);
            const uint16x8_t b = vmull_u8(c.val[0], a), g = vmull_u8(c.val[1], a), r = vmull_u8(c.val[2], a), al = vmovl_u8(c.val[3]);
            b0 = vmlal_n_u16(b0, vget_low_u16(b), wj); b1 = vmlal_n_u16(b1, vget_high_u16(b), wj);
            g0 = vmlal_n_u16(g0, vget_low_u16(g), wj); g1 = vmlal_n_u16(g1, vget_high_u16(g), wj);
            r0 = vmlal_n_u16(r0, vget_low_u16(r), wj); r1 = vmlal_n_u16(r1, vget_high_u16(r), wj);
            a0 = vmlal_n_u16(a0, vget_low_u16(al), wj); a1 = vmlal_n_u16(a1, vget_high_u16(al), wj);
        } while (--j);
        if (premul) {
            const uint32x4_t any = vorrq_u32(a0, a1);
            if (vget_lane_u64(vreinterpret_u64_u32(vorr_u32(vget_low_u32(any), vget_high_u32(any))), 0) == 0) { vst1q_u32(out + i, any); vst1q_u32(out + i + 4, any); continue; } /* eight clear ones */
        }
        vst1q_u32(out + i, box_quot(b0, g0, r0, a0, premul ? a0 : k255, vsw));
        vst1q_u32(out + i + 4, box_quot(b1, g1, r1, a1, premul ? a1 : k255, vsw));
    }
}
#define BOX_ROW(o, n, px, t16, rb, uf, duf, tw, ws, mu, pm) do { if (box_neon()) box_row_neon(o, n, px, t16, rb, uf, duf, tw, ws, mu, pm); \
        else box_row(o, n, px, t16, rb, uf, duf, tw, ws, mu, pm); } while (0)
#else
#define BOX_ROW box_row
#endif
#endif
