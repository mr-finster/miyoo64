/* The rows of a textured triangle, eight pixels at a time (included by gfx_soft.c after cm_row_neon, whose rows these are; SF64_ROW8=0:
 * that function's).
 *
 * cm_row_neon makes one pixel after the other: on the Cortex-A7 nearly every instruction of a pixel waits for the one before it. An
 * explosion lays sheet over sheet of blended, magnified texture over the picture (a smart bomb two to three screens of them), and that
 * loop was what the picture's time went into. Here eight pixels go side by side, a colour a register (vld4 / vst4):
 *   - depths: eight compared at once; where none passes, nothing else is done;
 *   - texels: a magnified texture stays in one cell (the same four texels) for many pixels, then only the weights differ. Eight pixels
 *     over up to seven columns and two rows of cells take theirs from two or three pieces of the texture's lines, eight texels each, by a
 *     table lookup. Else (across an edge of the texture, or drawn smaller) the four are looked up by pixel, a cell once. A cell too
 *     transparent to pass (CmTri.cthr) is left out as a whole;
 *   - lerps, products and the blend are cm_row_neon's to the bit: a (256 - f) + b f as a << 8 + b f - a f (mod 2^16, the sum is 0..65280),
 *     (m + 1 + (m >> 8)) >> 8 as shift-accumulate and add-narrow-high;
 *   - a colour of 255 is not multiplied (div255(255 t) = t), one shade a triangle steps nothing.
 * A span (16 pixels) has the same set-up from the same floats, so every pixel gets the same numbers: the same picture. */
#ifndef HH_ROW8_H
#define HH_ROW8_H
#define ROW8_D255(m) ({ const uint16x8_t m_ = (m); vaddhn_u16(vsraq_n_u16(m_, m_, 8), one); })
/* a + (b - a) f >> 8 */
#define ROW8_LERP(a, b, f) vshrn_n_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(a, 8), b, f), a, f), 8)
/* the same from a << 8 and b - a of the one cell, f in 16 bits */
#define ROW8_CELL(A8, BA, ch) vshrn_n_u16(vreinterpretq_u16_s16(vmlaq_lane_s16(vdupq_lane_s16(A8, ch), f16, BA, ch)), 8)
static const uint8_t kRow8Tail[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0 };
/* ALPHA: tested and blended; ZT: depth tested; SM: the shade changes along the row; GEN: texel lerp or fog */
static inline __attribute__((always_inline)) void
row8_body(const CmTri *T, uint32_t *fb, uint16_t *zp, int n, int xc, float zf, float cr, float cg, float cb, float ca, float uw, float vw,
          float sw, float rw, const int ALPHA, const int ZT, const int SM, const int GEN) {
    static const int32_t k0123_[4] = { 0, 1, 2, 3 };
    const uint16x8_t one = vdupq_n_u16(1);
    const uint32_t *const px32 = (const uint32_t *)T->px;
    const int tw = T->w, th = T->h, ws = T->ws, wt = T->wt, mu = T->mu, mv = T->mv;
    const float swdx = T->swdx, uwdx = T->uwdx, vwdx = T->vwdx, zdx = T->zdx;
    const float32x4_t tsz = { T->ftw, T->fth, T->ftw, T->fth };
    const int32x4_t k0123 = vld1q_s32(k0123_);
    const bool rr = ws == WRAP_REPEAT && wt == WRAP_REPEAT && mu >= 0 && mv >= 0, persp = T->persp, bil = T->bilin;
    const int cthr = ALPHA ? T->cthr : 0, amode = T->amode, ablend = T->ablend;
    const bool white = T->white, tlerp = GEN && T->texlerp, fog = GEN && T->fog, dmask = ZT && T->dmask;
    const int32x4_t zr = vmulq_n_s32(k0123, T->zdq), z4 = vdupq_n_s32((int32_t)((uint32_t)T->zdq * 4u));
    int room = T->fbw - xc; /* pixels to the target's right edge */
    uint8x8_t Sb = vdup_n_u8(255), Sg = Sb, Sr = Sb, Sa = Sb;
    int32_t bk_u = INT32_MIN, bk_v = 0; /* the cell in hand */
    uint32_t ta = 0, tb = 0, tc = 0, td = 0;
    bool rej = false, inneon = false;
    int16x4_t A8 = vdup_n_s16(0), C8 = A8, BA = A8, DC = A8;
    if (!SM) {
        const float32x4_t cq = { cb, cg, cr, ca };
        const uint8x8_t s = vqmovn_u16(vcombine_u16(vqshrun_n_s32(vcvtq_n_s32_f32(cq, 16), 16), vdup_n_u16(0)));
        Sb = vdup_lane_u8(s, 0); Sg = vdup_lane_u8(s, 1); Sr = vdup_lane_u8(s, 2); Sa = vdup_lane_u8(s, 3);
    }
#define ROW8_NEWCELL do {                                                                                        \
        int iu0, iu1, b0, b1;                                                                                   \
        bk_u = su >> 16; bk_v = sv >> 16; inneon = false;                                                       \
        if (rr) { iu0 = bk_u & mu; iu1 = (bk_u + 1) & mu; b0 = (bk_v & mv) * tw; b1 = ((bk_v + 1) & mv) * tw; }    \
        else { iu0 = wrapf(bk_u, tw, ws, mu); iu1 = wrapf(bk_u + 1, tw, ws, mu); b0 = wrapf(bk_v, th, wt, mv) * tw; b1 = wrapf(bk_v + 1, th, wt, mv) * tw; } \
        ta = px32[b0 + iu0]; tb = px32[b0 + iu1]; tc = px32[b1 + iu0]; td = px32[b1 + iu1];                      \
        if (cthr) { const uint32_t m0 = (ta > tb ? ta : tb) >> 24, m1 = (tc > td ? tc : td) >> 24; rej = (int)(m0 > m1 ? m0 : m1) < cthr; } \
    } while (0)
    /* {u / w, v / w} at the span's start, their steps, and u, v there: this span's end is the next one's start */
    float32x2_t uvw = { uw, vw }, uvA = vdup_n_f32(0.0f);
    const float32x2_t duvw = { uwdx, vwdx };
    uvA = persp ? vmul_n_f32(uvw, rw) : uvw;
    while (n > 0) {
        const int span = n > PERSP_SPAN ? PERSP_SPAN : n;
        const float fspan = (float)span;
        const float sw_b = sw + swdx * fspan;
        const float32x2_t uvw_b = vadd_f32(uvw, vmul_n_f32(duvw, fspan));
        float32x2_t uvB = uvw_b, duv = duvw;
        if (persp) {
            const float rw_b = (sw_b > 1e-12f) ? 1.0f / sw_b : 0.0f;
            uvB = vmul_n_f32(uvw_b, rw_b);
            duv = vsub_f32(uvB, uvA);
            if (span == PERSP_SPAN) duv = vmul_f32(duv, vdup_n_f32(1.0f / PERSP_SPAN));
            else duv = (float32x2_t){ vget_lane_f32(duv, 0) / fspan, vget_lane_f32(duv, 1) / fspan };
        }
        const int32x4_t tq = vcvtq_n_s32_f32(vminq_f32(vmaxq_f32(vmulq_f32(vcombine_f32(uvA, duv), tsz), vdupq_n_f32(-16000.0f)), vdupq_n_f32(16000.0f)), 16);
        int32_t su, sv, duf, dvf;
        __asm__("vmov %0, %1, %e4\n\tvmov %2, %3, %f4" : "=r"(su), "=r"(sv), "=r"(duf), "=r"(dvf) : "w"(tq));
        if (bil) { su -= 0x8000; sv -= 0x8000; }
        const bool slow = (uint32_t)(duf + 0xFFFF) <= 0x1FFFEu && (uint32_t)(dvf + 0xFFFF) <= 0x1FFFEu; /* less than a texel a pixel */
        const int32x4_t rU = vmulq_n_s32(k0123, duf), rV = vmulq_n_s32(k0123, dvf), rU4 = vaddq_s32(rU, vdupq_n_s32(duf * 4)), rV4 = vaddq_s32(rV, vdupq_n_s32(dvf * 4));
        int32x4_t Z = zr, acc = zr;
        if (ZT) {
            const float32x2_t zc = vmin_f32(vmax_f32(vdup_n_f32(zf), vdup_n_f32(-1.0f)), vdup_n_f32(2.0f));
            Z = vaddq_s32(vdupq_lane_s32(vcvt_s32_f32(vmul_n_f32(zc, 65535.0f * 256.0f)), 0), zr);
        }
        if (SM) { const float32x4_t cq = { cb, cg, cr, ca }; acc = vcvtq_n_s32_f32(cq, 16); }
        for (int left = span; ; ) {
            uint8x8_t keep = vdup_n_u8(255);
            uint16x8_t uz = one, zold = one;
            uint32_t *fo = fb; uint16_t *zo = zp;
            uint32_t ftmp[8] __attribute__((aligned(16))); uint16_t ztmp[8] __attribute__((aligned(16)));
            uint32_t m0 = ~0u, m1 = ~0u;
            if (left < 8) {
                keep = vld1_u8(kRow8Tail + 8 - left); m1 = 0; /* (not all of them) */
                if (__builtin_expect(room < 8, 0)) { /* past the target's edge is the next line, maybe the other core's */
                    for (int i = 0; i < 8; i++) { ftmp[i] = i < left ? fb[i] : 0; if (ZT) ztmp[i] = i < left ? zp[i] : 0; }
                    fo = ftmp; zo = ztmp;
                }
            }
            if (ZT) {
                zold = vld1q_u16(zo);
                uz = vcombine_u16(vqshrun_n_s32(Z, 8), vqshrun_n_s32(vaddq_s32(Z, z4), 8));
                keep = vand_u8(keep, vmovn_u16(vcleq_u16(uz, T->zbias ? vqaddq_u16(zold, vdupq_n_u16((uint16_t)T->zbias)) : zold)));
                __asm__("vmov %0, %1, %P2" : "=r"(m0), "=r"(m1) : "w"(keep));
                if ((m0 | m1) == 0) goto next;
            }
            {
                uint8x8_t B, G, R, A = vdup_n_u8(255), FA = A;
                uint8x8x4_t old;
                if (bil) {
                    const int last = left < 8 ? left - 1 : 7;
                    const int32_t se = su + duf * last, te = sv + dvf * last; /* the last pixel's */
                    int32_t u0 = su, v0 = sv; /* what the coordinates below count from */
                    int col = 0, line = 0, over = -1; /* the pieces of the lines: where, and how many lines of cells more than one */
                    if (slow) {
                        if ((((uint32_t)(su ^ se) | (uint32_t)(sv ^ te)) >> 16) == 0) { /* all in one cell */
                            if ((su >> 16) != bk_u || (sv >> 16) != bk_v) ROW8_NEWCELL;
                            if (cthr && rej) goto next;
                            over = -2;
                        } else {
                            const int i0 = (su < se ? su : se) >> 16, i1 = (su < se ? se : su) >> 16, j0 = (sv < te ? sv : te) >> 16, j1 = (sv < te ? te : sv) >> 16;
                            col = ws == WRAP_REPEAT && mu >= 0 ? i0 & mu : i0; line = wt == WRAP_REPEAT && mv >= 0 ? j0 & mv : j0;
                            if (col >= 0 && line >= 0 && i1 - i0 <= 6 && j1 - j0 <= 1 && col + i1 - i0 + 1 < tw && line + j1 - j0 + 1 < th && tw >= 8) {
                                const int more = col + 8 > tw ? col + 8 - tw : 0; /* eight texels from there: not past the line's end */
                                col -= more; u0 = su - ((i0 - more) << 16); v0 = sv - (j0 << 16); over = j1 - j0;
                            }
                        }
                    }
                    /* the weights: bits 8 to 15; above them, from the pieces' first texel on, the texel */
                    const int32x4_t du = vdupq_n_s32(u0), dv = vdupq_n_s32(v0);
                    const uint16x8_t U = vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(du, rU), 8)), vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(du, rU4), 8)));
                    const uint16x8_t V = vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(dv, rV), 8)), vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(dv, rV4), 8)));
                    const uint8x8_t fu = vmovn_u16(U), fv = vmovn_u16(V);
                    if (over == -2) {
                        if (!inneon) {
                            const uint8x8_t ac = vreinterpret_u8_u32(vset_lane_u32(tc, vdup_n_u32(ta), 1)), bd = vreinterpret_u8_u32(vset_lane_u32(td, vdup_n_u32(tb), 1));
                            const int16x8_t h = vreinterpretq_s16_u16(vshll_n_u8(ac, 8)), d = vreinterpretq_s16_u16(vsubl_u8(bd, ac));
                            A8 = vget_low_s16(h); C8 = vget_high_s16(h); BA = vget_low_s16(d); DC = vget_high_s16(d);
                            inneon = true;
                        }
                        const int16x8_t f16 = vreinterpretq_s16_u16(vmovl_u8(fu));
                        if (ALPHA) { const uint8x8_t t = ROW8_CELL(A8, BA, 3), b = ROW8_CELL(C8, DC, 3); A = ROW8_LERP(t, b, fv); }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 0), b = ROW8_CELL(C8, DC, 0); B = ROW8_LERP(t, b, fv); }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 1), b = ROW8_CELL(C8, DC, 1); G = ROW8_LERP(t, b, fv); }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 2), b = ROW8_CELL(C8, DC, 2); R = ROW8_LERP(t, b, fv); }
                    } else if (over >= 0) {
                        const uint32_t *const l0 = px32 + line * tw + col;
                        const uint8x8x4_t r0 = vld4_u8((const uint8_t *)l0), r1 = vld4_u8((const uint8_t *)(l0 + tw));
                        uint8x8_t i0 = vshrn_n_u16(U, 8);
                        if (over == 0) {
                            const uint8x8_t i1 = vadd_u8(i0, vdup_n_u8(1));
#define ROW8_LINES(ch) ({ const uint8x8_t a_ = vtbl1_u8(r0.val[ch], i0), b_ = vtbl1_u8(r0.val[ch], i1), c_ = vtbl1_u8(r1.val[ch], i0), d_ = vtbl1_u8(r1.val[ch], i1); \
                            const uint8x8_t t_ = ROW8_LERP(a_, b_, fu), u_ = ROW8_LERP(c_, d_, fu); ROW8_LERP(t_, u_, fv); })
                            if (ALPHA) A = ROW8_LINES(3);
                            B = ROW8_LINES(0); G = ROW8_LINES(1); R = ROW8_LINES(2);
#undef ROW8_LINES
                        } else {
                            const uint8x8x4_t r2 = vld4_u8((const uint8_t *)(l0 + 2 * tw));
                            i0 = vadd_u8(i0, vshl_n_u8(vshrn_n_u16(V, 8), 3)); /* the pixel's line of cells: 8 texels on */
                            const uint8x8_t i1 = vadd_u8(i0, vdup_n_u8(1));
#define ROW8_LINES(ch) ({ const uint8x8x2_t h_ = {{ r0.val[ch], r1.val[ch] }}, l_ = {{ r1.val[ch], r2.val[ch] }}; \
                            const uint8x8_t a_ = vtbl2_u8(h_, i0), b_ = vtbl2_u8(h_, i1), c_ = vtbl2_u8(l_, i0), d_ = vtbl2_u8(l_, i1); \
                            const uint8x8_t t_ = ROW8_LERP(a_, b_, fu), u_ = ROW8_LERP(c_, d_, fu); ROW8_LERP(t_, u_, fv); })
                            if (ALPHA) A = ROW8_LINES(3);
                            B = ROW8_LINES(0); G = ROW8_LINES(1); R = ROW8_LINES(2);
#undef ROW8_LINES
                        }
                    } else {
                        uint32_t p[32] __attribute__((aligned(16)));
                        bool some = false;
                        const int32_t su0 = su, sv0 = sv;
                        for (int i = 0; i < 8; i++, su += duf, sv += dvf) {
                            if ((su >> 16) != bk_u || (sv >> 16) != bk_v) ROW8_NEWCELL;
                            if (cthr) some |= !rej;
                            p[i] = ta; p[i + 8] = tb; p[i + 16] = tc; p[i + 24] = td;
                        }
                        su = su0; sv = sv0;
                        if (cthr && !some) goto next;
                        uint8x8x4_t x = vld4_u8((const uint8_t *)p), y = vld4_u8((const uint8_t *)(p + 8));
                        const uint8x8_t t0 = ROW8_LERP(x.val[0], y.val[0], fu), t1 = ROW8_LERP(x.val[1], y.val[1], fu), t2 = ROW8_LERP(x.val[2], y.val[2], fu);
                        uint8x8_t t3 = t0;
                        if (ALPHA) t3 = ROW8_LERP(x.val[3], y.val[3], fu);
                        x = vld4_u8((const uint8_t *)(p + 16)); y = vld4_u8((const uint8_t *)(p + 24));
                        { const uint8x8_t b = ROW8_LERP(x.val[0], y.val[0], fu); B = ROW8_LERP(t0, b, fv); }
                        { const uint8x8_t b = ROW8_LERP(x.val[1], y.val[1], fu); G = ROW8_LERP(t1, b, fv); }
                        { const uint8x8_t b = ROW8_LERP(x.val[2], y.val[2], fu); R = ROW8_LERP(t2, b, fv); }
                        if (ALPHA) { const uint8x8_t b = ROW8_LERP(x.val[3], y.val[3], fu); A = ROW8_LERP(t3, b, fv); }
                    }
                } else {
                    uint32_t p[8] __attribute__((aligned(16)));
                    int32_t u = su, v = sv;
                    if (rr) for (int i = 0; i < 8; i++, u += duf, v += dvf) p[i] = px32[((v >> 16) & mv) * tw + ((u >> 16) & mu)];
                    else for (int i = 0; i < 8; i++, u += duf, v += dvf) p[i] = px32[wrapf(v >> 16, th, wt, mv) * tw + wrapf(u >> 16, tw, ws, mu)];
                    const uint8x8x4_t x = vld4_u8((const uint8_t *)p);
                    B = x.val[0]; G = x.val[1]; R = x.val[2]; A = x.val[3];
                }
                if (SM) { /* the shade of the eight, a colour after the other */
#define ROW8_SHADE(ch) ({ const int32x4_t s0 = vmlaq_lane_s32(vdupq_lane_s32(ch < 2 ? vget_low_s32(acc) : vget_high_s32(acc), ch & 1), k0123, ch < 2 ? vget_low_s32(T->dacc) : vget_high_s32(T->dacc), ch & 1); \
        const int32x4_t s4 = vdupq_lane_s32(vshl_n_s32(ch < 2 ? vget_low_s32(T->dacc) : vget_high_s32(T->dacc), 2), ch & 1); \
        vqmovn_u16(vcombine_u16(vqshrun_n_s32(s0, 16), vqshrun_n_s32(vaddq_s32(s0, s4), 16))); })
                    Sb = ROW8_SHADE(0); Sg = ROW8_SHADE(1); Sr = ROW8_SHADE(2);
                    if (ALPHA || GEN) Sa = ROW8_SHADE(3);
                }
                if (ALPHA) {
                    if (GEN && fog && T->fga >= 0) { FA = vdup_n_u8((uint8_t)T->fga); if (T->fgatex) FA = ROW8_D255(vmull_u8(A, FA)); }
                    else FA = amode == 0 ? ROW8_D255(vmull_u8(A, Sa)) : amode == 1 ? A : Sa;
                    keep = vand_u8(keep, vcge_u8(FA, vdup_n_u8((uint8_t)T->amin)));
                }
                if (GEN && tlerp) { /* K + (S - K) T / 255, the division toward 0: on the size, with the sign put back */
#define ROW8_TL(C, S, k) do { const uint8x8_t K = vdup_n_u8((uint8_t)vget_lane_s16(T->lerpk, k)), q = ROW8_D255(vmull_u8(C, vabd_u8(S, K))); C = vbsl_u8(vcge_u8(S, K), vadd_u8(K, q), vsub_u8(K, q)); } while (0)
                    ROW8_TL(B, Sb, 0); ROW8_TL(G, Sg, 1); ROW8_TL(R, Sr, 2);
                } else if (!white) { B = ROW8_D255(vmull_u8(B, Sb)); G = ROW8_D255(vmull_u8(G, Sg)); R = ROW8_D255(vmull_u8(R, Sr)); }
                if (GEN && fog) {
                    const uint8x8_t ns = vmvn_u8(Sa), fc = vmovn_u16(vcombine_u16(T->fogc, T->fogc));
                    B = ROW8_D255(vmlal_u8(vmull_u8(B, ns), Sa, vdup_lane_u8(fc, 0)));
                    G = ROW8_D255(vmlal_u8(vmull_u8(G, ns), Sa, vdup_lane_u8(fc, 1)));
                    R = ROW8_D255(vmlal_u8(vmull_u8(R, ns), Sa, vdup_lane_u8(fc, 2)));
                }
                if (!ALPHA && (m0 & m1) == ~0u) { /* all eight are written */
                    old.val[0] = B; old.val[1] = G; old.val[2] = R; old.val[3] = vdup_n_u8(255);
                    vst4_u8((uint8_t *)fo, old);
                    if (dmask) vst1q_u16(zo, uz);
                } else {
                    old = vld4_u8((const uint8_t *)fo);
                    if (ALPHA && ablend) {
                        uint8x8_t F = FA;
                        if (ablend == 2) F = vorr_u8(F, vceq_u8(old.val[3], vdup_n_u8(0))); /* nothing under it: as it is */
                        const uint8x8_t N = vmvn_u8(F);
                        B = ROW8_D255(vmlal_u8(vmull_u8(B, F), old.val[0], N));
                        G = ROW8_D255(vmlal_u8(vmull_u8(G, F), old.val[1], N));
                        R = ROW8_D255(vmlal_u8(vmull_u8(R, F), old.val[2], N));
                    }
                    old.val[0] = vbsl_u8(keep, B, old.val[0]); old.val[1] = vbsl_u8(keep, G, old.val[1]); old.val[2] = vbsl_u8(keep, R, old.val[2]);
                    old.val[3] = vorr_u8(old.val[3], keep);
                    vst4_u8((uint8_t *)fo, old);
                    if (dmask) vst1q_u16(zo, vbslq_u16(vreinterpretq_u16_s16(vmovl_s8(vreinterpret_s8_u8(keep))), uz, zold));
                    if (__builtin_expect(fo != fb, 0)) for (int i = 0; i < left; i++) { fb[i] = ftmp[i]; if (dmask) zp[i] = ztmp[i]; }
                }
            }
        next:
            if (left <= 8) { fb += left; zp += left; room -= left; break; }
            left -= 8; fb += 8; zp += 8; room -= 8;
            su += duf * 8; sv += dvf * 8;
            if (ZT) Z = vaddq_s32(vaddq_s32(Z, z4), z4);
            if (SM) acc = vaddq_s32(acc, vshlq_n_s32(T->dacc, 3));
        }
        zf += zdx * fspan;
        if (SM) { cr += T->crdx * fspan; cg += T->cgdx * fspan; cb += T->cbdx * fspan; ca += T->cadx * fspan; }
        uvw = uvw_b; uvA = uvB; sw = sw_b;
        n -= span;
    }
}
#undef ROW8_NEWCELL
#undef ROW8_SHADE
#undef ROW8_TL
#undef ROW8_CELL
#undef ROW8_LERP
#undef ROW8_D255
typedef void (*Row8Fn)(const CmTri *, uint32_t *, uint16_t *, int, int, float, float, float, float, float, float, float, float, float);
#define ROW8_FN(N, AL, ZT, SM, GEN) static void __attribute__((noinline)) N(const CmTri *T, uint32_t *fb, uint16_t *zp, int n, int xc, float zf, \
    float cr, float cg, float cb, float ca, float uw, float vw, float sw, float rw) { row8_body(T, fb, zp, n, xc, zf, cr, cg, cb, ca, uw, vw, sw, rw, AL, ZT, SM, GEN); }
ROW8_FN(row8_o, 0, 0, 0, 0)   ROW8_FN(row8_os, 0, 0, 1, 0)
ROW8_FN(row8_oz, 0, 1, 0, 0)  ROW8_FN(row8_ozs, 0, 1, 1, 0)
ROW8_FN(row8_b, 1, 0, 0, 0)   ROW8_FN(row8_bs, 1, 0, 1, 0)
ROW8_FN(row8_bz, 1, 1, 0, 0)  ROW8_FN(row8_bzs, 1, 1, 1, 0)
ROW8_FN(row8_g, 0, 1, 1, 1)   ROW8_FN(row8_gb, 1, 1, 1, 1) /* texel lerp and fog, of any shade, depth tested */
ROW8_FN(row8_gbf, 1, 1, 0, 1) /* a blast's: one shade */
#undef ROW8_FN
static const Row8Fn kRow8[2][2][2] = { { { row8_o, row8_os }, { row8_oz, row8_ozs } }, { { row8_b, row8_bs }, { row8_bz, row8_bzs } } };
static int sRow8 SAVESTATE_EXCLUDE = -1;
#define ROW8_LEAST 4 /* pixels: a shorter row is no slower one by one */
static bool row8_on(void) {
    if (__builtin_expect(sRow8 < 0, 0)) { const char *e = getenv("SF64_ROW8"); sRow8 = !(e && e[0] == '0'); }
    return sRow8 && sBilCache;
}
/* the triangle's rows, or NULL: cm_row_neon's. Fills in the fields only these read. */
static Row8Fn row8_pick(CmTri *T, bool flat, float r0, float g0, float b0, int fbw) {
    if (!row8_on() || T->mask || T->t16 || T->amin > 255 || T->fga > 255) return NULL;
    T->fbw = fbw;
    T->white = T->texonly || (flat && r0 == 255.0f && g0 == 255.0f && b0 == 255.0f);
    if (T->fog || T->texlerp) return !T->ztest ? NULL : !T->alpha ? row8_g : flat ? row8_gbf : row8_gb;
    return kRow8[T->alpha][T->ztest][!flat && !(T->texonly && !T->alpha)];
}
#endif
