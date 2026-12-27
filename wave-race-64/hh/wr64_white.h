/* wr64_white.h (gfx_soft.c includes this, WR64, NEON): the spray, wake and foam sprites' pixels, eight at a time.
 * They are white 32x32 textures (only the alpha varies) on flat-coloured quads of thousands of pixels, blended, depth
 * tested, no depth write: 40-110 thousand pixels in a race's frame, one at a time through four 32-bit taps and four
 * channels' lerps. White's lerps are 255 and white x shade is the shade, so only the alpha has to be sampled: the
 * four alphas of every texel's 2x2 neighbourhood lie together in a table (made once a texture, alpha_rows), one
 * load a pixel. The same sums as LEAN_CMB_LOOP(2, LEAN_BIL32S), so the same pixels. WR64_WHITE=0: that loop. */
#define WHITE_MAX (32 * 64)
static uint8_t sWhite[AROWS_N][65 * 33 * 4 + 4] SAVESTATE_EXCLUDE __attribute__((aligned(8)));
static bool white_make(int slot, const SoftTex *t)
{
    static int on = -1;
    const int w = t->w, h = t->h;
    uint8_t *q = sWhite[slot];
    if (on < 0) { const char *e = getenv(HH_ENV("WHITE")); on = !(e && e[0] == '0'); }
    if (!on || t->is16 || w * h > WHITE_MAX || (w & (w - 1)) || (h & (h - 1))) return false;
    const uint32_t *p = (const uint32_t *)t->px;
    for (int i = 0; i < w * h; i++) if ((p[i] & 0xFFFFFFu) != 0xFFFFFFu) return false;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++, q += 4) {
            const int x1 = (x + 1) & (w - 1), y1 = (y + 1) & (h - 1);
            q[0] = p[y * w + x] >> 24; q[1] = p[y * w + x1] >> 24; q[2] = p[y1 * w + x] >> 24; q[3] = p[y1 * w + x1] >> 24;
        }
    return true;
}
/* n pixels from fb, zb; uf, vf biased by -0x8000; acc: the flat shade, 16.16 { b, g, r, a } */
static void __attribute__((noinline)) white_span(uint32_t *fb, const uint16_t *zb, int n, int32_t uf, int32_t vf, int32_t duf,
                                                 int32_t dvf, int32_t zq, int32_t zdq, const uint8_t *quad, int mu, int mv,
                                                 int32x4_t acc, int amin)
{
    static const int32_t kI[4] = { 0, 1, 2, 3 };
    const int32x4_t i4 = vld1q_s32(kI);
    const uint16x4_t S = vmin_u16(vqshrun_n_s32(acc, 16), vdup_n_u16(255));
    const uint8x8_t S8 = vmovn_u16(vcombine_u16(S, S));
    const uint8x8_t sb = vdup_lane_u8(S8, 0), sg = vdup_lane_u8(S8, 1), sr = vdup_lane_u8(S8, 2);
    const uint16x8_t sa = vdupq_lane_u16(S, 3), one = vdupq_n_u16(1);
    const uint8x8_t vmin = vdup_n_u8((uint8_t)amin), ff = vdup_n_u8(255);
    int32x4_t u = vmlaq_n_s32(vdupq_n_s32(uf), i4, duf), v = vmlaq_n_s32(vdupq_n_s32(vf), i4, dvf);
    int32x4_t z = vmlaq_n_s32(vdupq_n_s32(zq), i4, zdq);
    const int32x4_t du4 = vdupq_n_s32(4 * duf), dv4 = vdupq_n_s32(4 * dvf), dz4 = vdupq_n_s32(4 * zdq);
    const int32x4_t vmu = vdupq_n_s32(mu << 2), vmv = vdupq_n_s32(mv * (mu + 1) << 2);
    const int32x4_t row = vdupq_n_s32(__builtin_ctz((unsigned)mu + 1) + 2 - 16); /* v >> 16 << log2(w) << 2 */
    const uint32x4_t base = vdupq_n_u32((uint32_t)(uintptr_t)quad);
    for (; n > 0; n -= 8, fb += 8, zb += 8) {
        const int32x4_t u1 = vaddq_s32(u, du4), v1 = vaddq_s32(v, dv4), z1 = vaddq_s32(z, dz4);
        const uint16x8_t uz = vcombine_u16(vqshrun_n_s32(z, 8), vqshrun_n_s32(z1, 8));
        uint32_t tf[8];
        uint16_t tz[8] = { 0 };
        uint32_t *f = fb;
        uint16x8_t dz;
        if (n >= 8) dz = vld1q_u16(zb);
        else { memcpy(tz, zb, (size_t)n * 2); dz = vld1q_u16(tz); }
        uint8x8_t m = vmovn_u16(vcleq_u16(uz, dz));
        if (n < 8) m = vand_u8(m, vcreate_u8(~0ull >> (64 - 8 * n)));
        if (vget_lane_u64(vreinterpret_u64_u8(m), 0) != 0) {
            const uint32x4_t a0 = vaddq_u32(base, vreinterpretq_u32_s32(vorrq_s32(vandq_s32(vshrq_n_s32(u, 14), vmu), vandq_s32(vshlq_s32(v, row), vmv))));
            const uint32x4_t a1 = vaddq_u32(base, vreinterpretq_u32_s32(vorrq_s32(vandq_s32(vshrq_n_s32(u1, 14), vmu), vandq_s32(vshlq_s32(v1, row), vmv))));
            uint32_t p[8] __attribute__((aligned(16)));
            uint8x8x4_t t;
            vst1q_u32(p, a0); vst1q_u32(p + 4, a1);
            {
                uint8x16_t q0, q1;
                const uint32_t *const w = p;
                uint32x4_t w0 = vdupq_n_u32(*(const uint32_t *)(uintptr_t)w[0]), w1 = vdupq_n_u32(*(const uint32_t *)(uintptr_t)w[4]);
                w0 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[1], w0, 1); w1 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[5], w1, 1);
                w0 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[2], w0, 2); w1 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[6], w1, 2);
                w0 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[3], w0, 3); w1 = vld1q_lane_u32((const uint32_t *)(uintptr_t)w[7], w1, 3);
                q0 = vreinterpretq_u8_u32(w0); q1 = vreinterpretq_u8_u32(w1);
                {
                    const uint8x16_t any = vorrq_u8(q0, q1);
                    const uint8x8_t a = vorr_u8(vget_low_u8(any), vget_high_u8(any));
                    if (vget_lane_u64(vreinterpret_u64_u8(a), 0) == 0) goto next; /* eight pixels of alpha 0 */
                }
                { /* bytes abcd abcd ... -> a, b, c, d of eight pixels */
                    const uint8x16x2_t x = vuzpq_u8(q0, q1);          /* ac ac.., bd bd.. */
                    const uint8x8x2_t y = vuzp_u8(vget_low_u8(x.val[0]), vget_high_u8(x.val[0]));
                    const uint8x8x2_t y2 = vuzp_u8(vget_low_u8(x.val[1]), vget_high_u8(x.val[1]));
                    t.val[0] = y.val[0]; t.val[2] = y.val[1]; t.val[1] = y2.val[0]; t.val[3] = y2.val[1];
                }
            }
            {
                const uint16x8_t fu = vmovl_u8(vmovn_u16(vcombine_u16(vmovn_u32(vreinterpretq_u32_s32(vshrq_n_s32(u, 8))), vmovn_u32(vreinterpretq_u32_s32(vshrq_n_s32(u1, 8))))));
                const uint16x8_t fv = vmovl_u8(vmovn_u16(vcombine_u16(vmovn_u32(vreinterpretq_u32_s32(vshrq_n_s32(v, 8))), vmovn_u32(vreinterpretq_u32_s32(vshrq_n_s32(v1, 8))))));
                const uint16x8_t h0 = vshrq_n_u16(vmlaq_u16(vshll_n_u8(t.val[0], 8), vsubl_u8(t.val[1], t.val[0]), fu), 8);
                const uint16x8_t h1 = vshrq_n_u16(vmlaq_u16(vshll_n_u8(t.val[2], 8), vsubl_u8(t.val[3], t.val[2]), fu), 8);
                const uint16x8_t T = vshrq_n_u16(vmlaq_u16(vshlq_n_u16(h0, 8), vsubq_u16(h1, h0), fv), 8);
                uint16x8_t A = vmulq_u16(T, sa);
                A = vaddq_u16(vsraq_n_u16(A, A, 8), one);
                const uint8x8_t fa = vshrn_n_u16(A, 8);
                m = vand_u8(m, vcge_u8(fa, vmin));
                if (vget_lane_u64(vreinterpret_u64_u8(m), 0) == 0) goto next;
                if (n < 8) { memcpy(tf, fb, (size_t)n * 4); f = tf; }
                {
                    uint8x8x4_t D = vld4_u8((const uint8_t *)f);
                    const uint8x8_t na = vsub_u8(ff, fa);
#define WHITE_CH(k, s)                                                                                   \
                    {                                                                                    \
                        uint16x8_t x = vmlal_u8(vmull_u8(s, fa), D.val[k], na);                          \
                        x = vaddq_u16(vsraq_n_u16(x, x, 8), one);                                        \
                        D.val[k] = vbsl_u8(m, vshrn_n_u16(x, 8), D.val[k]);                              \
                    }
                    WHITE_CH(0, sb) WHITE_CH(1, sg) WHITE_CH(2, sr)
#undef WHITE_CH
                    D.val[3] = vorr_u8(D.val[3], m); /* A = 255 where drawn */
                    vst4_u8((uint8_t *)f, D);
                }
                if (n < 8) memcpy(fb, tf, (size_t)n * 4);
            }
        }
next:
        u = vaddq_s32(u1, du4); v = vaddq_s32(v1, dv4); z = vaddq_s32(z1, dz4);
    }
}

/* The water's shine and the other blended textures with a flat shade (LEAN_CMB_LOOP(2, LEAN_BIL32S) again), four pixels
 * at a time: rows of 5-10 pixels, 40-60 thousand in a frame. The four taps come by two pair loads a pixel from a copy
 * of the texture with its first column and row once more at the end (no wrap), then all lerps, the shade and the blend
 * run on four pixels of one channel. The same sums, the same pixels. WR64_WATER=0: that loop. */
static const uint8_t *water_make(int slot, const SoftTex *t)
{
    static int on = -1;
    const int w = t->w, h = t->h;
    /* 64x128 (Twilight City's walls and reflections): a pool of 16, the oldest taken from its texture */
    static uint32_t big[16][65 * 129 + 1] SAVESTATE_EXCLUDE;
    static int owner[16] SAVESTATE_EXCLUDE, next SAVESTATE_EXCLUDE;
    uint32_t *q = (uint32_t *)sWhite[slot];
    if (on < 0) { const char *e = getenv(HH_ENV("WATER")); on = !(e && e[0] == '0'); }
    if (!on || t->is16 || (w + 1) * (h + 1) > 65 * 129 || w < 2 || (w & (w - 1)) || (h & (h - 1))) return NULL;
    if ((w + 1) * (h + 1) > 65 * 33) {
        const int b = next++ & 15;
#if defined(HH_PQ)
        if (owner[b] && sARowsUse[owner[b] - 1] == sPqEpoch) pq_drain(); /* a triangle in the queue reads it */
#endif
        q = big[b];
        if (owner[b] && sARows[owner[b] - 1].water == (const uint8_t *)q) sARows[owner[b] - 1].water = NULL;
        owner[b] = slot + 1;
    }
    uint32_t *const q0 = q;
    const uint32_t *p = (const uint32_t *)t->px;
    for (int y = 0; y <= h; y++)
        for (int x = 0; x <= w; x++) *q++ = p[(y & (h - 1)) * w + (x & (w - 1))];
    return (const uint8_t *)q0;
}
typedef struct { const uint8_t *tex; int mu, mv, amin; int32_t duf, dvf, zdq; bool cut; } WaterK; /* cut: a cut-out: opaque from amin up, depth written */
static void __attribute__((noinline)) water_span(uint32_t *fb, uint16_t *zb, int n, int32_t uf, int32_t vf, int32_t zq,
                                                 const WaterK *k, uint16x4_t S)
{
    static const int32_t kI[4] = { 0, 1, 2, 3 };
    const int32x4_t i4 = vld1q_s32(kI);
    int32x4_t u = vmlaq_n_s32(vdupq_n_s32(uf), i4, k->duf), v = vmlaq_n_s32(vdupq_n_s32(vf), i4, k->dvf);
    int32x4_t z = vmlaq_n_s32(vdupq_n_s32(zq), i4, k->zdq);
    const int32x4_t du4 = vdupq_n_s32(4 * k->duf), dv4 = vdupq_n_s32(4 * k->dvf), dz4 = vdupq_n_s32(4 * k->zdq);
    const int32x4_t vmu = vdupq_n_s32(k->mu), vmv = vdupq_n_s32(k->mv);
    const uint32x4_t base = vdupq_n_u32((uint32_t)(uintptr_t)k->tex);
    const int st4 = (k->mu + 2) * 4;
    const uint16x4_t one = vdup_n_u16(1), vamin = vdup_n_u16((uint16_t)k->amin), v255 = vdup_n_u16(255);
    for (; n > 0; n -= 4, fb += 4, zb += 4, u = vaddq_s32(u, du4), v = vaddq_s32(v, dv4), z = vaddq_s32(z, dz4)) {
        const uint16x4_t uz = vqshrun_n_s32(z, 8), dz = vld1_u16(zb);
        uint16x4_t m = vcle_u16(uz, dz);
        if (n < 4) m = vand_u16(m, vcreate_u16(~0ull >> (64 - 16 * n)));
        if (vget_lane_u64(vreinterpret_u64_u16(m), 0) == 0) continue;
        const uint32x4_t ad = vaddq_u32(vmlaq_n_u32(base, vreinterpretq_u32_s32(vandq_s32(vshrq_n_s32(v, 16), vmv)), (uint32_t)st4),
                                        vreinterpretq_u32_s32(vshlq_n_s32(vandq_s32(vshrq_n_s32(u, 16), vmu), 2)));
        const uint32_t *p0, *p1, *p2, *p3;
        register uint32x4_t r0a __asm__("q8"), r0b __asm__("q9"), r1a __asm__("q10"), r1b __asm__("q11"); /* vld2's lanes want neighbours */
#define W_ST(p) ((const uint32_t *)((const uint8_t *)(p) + st4))
        __asm__("vmov %0, %1, %e2" : "=r"(p0), "=r"(p1) : "w"(ad));
        __asm__("vmov %0, %1, %f2" : "=r"(p2), "=r"(p3) : "w"(ad));
        __asm__("vld2.32 {%e0[0], %e1[0]}, [%2]\n\tvld2.32 {%e0[1], %e1[1]}, [%3]\n\t"
                "vld2.32 {%f0[0], %f1[0]}, [%4]\n\tvld2.32 {%f0[1], %f1[1]}, [%5]"
                : "=&w"(r0a), "=&w"(r0b) : "r"(p0), "r"(p1), "r"(p2), "r"(p3), "m"(*(const uint32_t (*)[65 * 129])k->tex));
        __asm__("vld2.32 {%e0[0], %e1[0]}, [%2]\n\tvld2.32 {%e0[1], %e1[1]}, [%3]\n\t"
                "vld2.32 {%f0[0], %f1[0]}, [%4]\n\tvld2.32 {%f0[1], %f1[1]}, [%5]"
                : "=&w"(r1a), "=&w"(r1b) : "r"(W_ST(p0)), "r"(W_ST(p1)), "r"(W_ST(p2)), "r"(W_ST(p3)), "m"(*(const uint32_t (*)[65 * 129])k->tex));
#undef W_ST
        /* {a, c} and {b, d} of four pixels, a channel in a register */
        const uint8x16x2_t x = vuzpq_u8(vreinterpretq_u8_u32(r0a), vreinterpretq_u8_u32(r1a));
        const uint8x16x2_t y = vuzpq_u8(vreinterpretq_u8_u32(r0b), vreinterpretq_u8_u32(r1b));
        const uint8x8x2_t xga = vuzp_u8(vget_low_u8(x.val[1]), vget_high_u8(x.val[1])), yga = vuzp_u8(vget_low_u8(y.val[1]), vget_high_u8(y.val[1]));
        const uint16x4_t vff = vdup_n_u16(0xff);
        const uint16x4_t fu = vand_u16(vshrn_n_u32(vreinterpretq_u32_s32(u), 8), vff), fv = vand_u16(vshrn_n_u32(vreinterpretq_u32_s32(v), 8), vff);
        const uint16x8_t fu2 = vcombine_u16(fu, fu);
#define W_TEX(M, X, Y, lane)                                                                             \
        uint16x4_t M;                                                                                    \
        {                                                                                                \
            const uint16x8_t h_ = vshrq_n_u16(vmlaq_u16(vshll_n_u8(X, 8), vsubl_u8(Y, X), fu2), 8);      \
            M = vshr_n_u16(vmla_u16(vshl_n_u16(vget_low_u16(h_), 8), vsub_u16(vget_high_u16(h_), vget_low_u16(h_)), fv), 8); \
            M = vmul_lane_u16(M, S, lane);                                                               \
            M = vshr_n_u16(vadd_u16(vsra_n_u16(M, M, 8), one), 8);                                       \
        }
        W_TEX(fa, xga.val[1], yga.val[1], 3)
        m = vand_u16(m, vcge_u16(fa, vamin));
        if (vget_lane_u64(vreinterpret_u64_u16(m), 0) == 0) continue;
        {
            const uint8x8x2_t xbr = vuzp_u8(vget_low_u8(x.val[0]), vget_high_u8(x.val[0])), ybr = vuzp_u8(vget_low_u8(y.val[0]), vget_high_u8(y.val[0]));
            W_TEX(B, xbr.val[0], ybr.val[0], 0)
            W_TEX(G, xga.val[0], yga.val[0], 1)
            W_TEX(R, xbr.val[1], ybr.val[1], 2)
            uint8x8x4_t D;
            const uint16x4_t na = vsub_u16(v255, fa);
            const uint8x8_t m8 = vmovn_u16(vcombine_u16(m, m));
            const uint8x8x2_t d0 = vuzp_u8(vld1_u8((const uint8_t *)fb), vld1_u8((const uint8_t *)(fb + 2))); /* BR.., GA.. */
            const uint8x8x2_t dbr = vuzp_u8(d0.val[0], d0.val[0]), dga = vuzp_u8(d0.val[1], d0.val[1]);
#define W_BLEND(o, M, d)                                                                                 \
            {                                                                                            \
                uint16x4_t x_ = vmla_u16(vmul_u16(M, fa), vget_low_u16(vmovl_u8(d)), na);                \
                x_ = vadd_u16(vsra_n_u16(x_, x_, 8), one);                                               \
                o = vbsl_u8(m8, vshrn_n_u16(vcombine_u16(x_, x_), 8), d);                                \
            }
            if (k->cut) {
#define W_CUT(o, M, d) o = vbsl_u8(m8, vmovn_u16(vcombine_u16(M, M)), d);
                W_CUT(D.val[0], B, dbr.val[0]) W_CUT(D.val[1], G, dga.val[0]) W_CUT(D.val[2], R, dbr.val[1])
#undef W_CUT
                const uint16x4_t nz = vbsl_u16(m, uz, dz);
                if (n >= 4) vst1_u16(zb, nz);
                else { zb[0] = vget_lane_u16(nz, 0); if (n > 1) zb[1] = vget_lane_u16(nz, 1); if (n > 2) zb[2] = vget_lane_u16(nz, 2); }
            } else {
                W_BLEND(D.val[0], B, dbr.val[0]) W_BLEND(D.val[1], G, dga.val[0]) W_BLEND(D.val[2], R, dbr.val[1])
            }
            D.val[3] = vorr_u8(dga.val[1], m8);
#undef W_BLEND
            if (n >= 4) {
                const uint8x8x2_t bg = vzip_u8(D.val[0], D.val[1]), ra = vzip_u8(D.val[2], D.val[3]);
                const uint16x4x2_t o = vzip_u16(vreinterpret_u16_u8(bg.val[0]), vreinterpret_u16_u8(ra.val[0]));
                vst1_u8((uint8_t *)fb, vreinterpret_u8_u16(o.val[0])); vst1_u8((uint8_t *)(fb + 2), vreinterpret_u8_u16(o.val[1]));
            } else {
                vst4_lane_u8((uint8_t *)fb, D, 0);
                if (n > 1) vst4_lane_u8((uint8_t *)(fb + 1), D, 1);
                if (n > 2) vst4_lane_u8((uint8_t *)(fb + 2), D, 2);
            }
        }
#undef W_TEX
    }
}
