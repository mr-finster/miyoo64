/* The world's rows, eight pixels at a time (included by gfx_soft.c after cm_row_leanb; the same file in Ocarina of Time and Majora's
 * Mask; after hh_row8.h of Star Fox 64). The rows of cm_row_lean, cm_row_leana, cm_row_leanac, cm_row_leanl, cm_row_leanb and cm_row_leanz: bilinear,
 * z-tested or not, solid or blended, with fog, the second texture layer and the tints.
 *
 * Those make one pixel after the other, and on the Cortex-A7 nearly every instruction of a pixel waits for the one before it: about 110
 * cycles a pixel, 175 with the second layer, 290 blended and fogged. Here eight go side by side, a colour a register (vld4 / vst4):
 * eight depths compared at once (where none passes nothing else is done), the texels' places as vectors, the four texels a pixel read
 * straight while the eight stay clear of the texture's sides, and lerps, products and blends that give the old loops' numbers to the bit.
 * A span (16 pixels) has the same set-up from the same floats as CM_ROW's, so every pixel gets the same numbers: the same picture.
 * OOT_ROW8=0: the loops as before. */
#define R8_D255(m) ({ const uint16x8_t m_ = (m); vaddhn_u16(vsraq_n_u16(m_, m_, 8), one); })
/* ((a << 8) + (b - a) f) >> 8, 16 bits: 0..65280 */
#define R8_LERP(a, b, f) vshrn_n_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(a, 8), b, f), a, f), 8)
static const uint8_t kR8Tail[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0 };
static const int32_t kR8Four[4] = { 0, 1, 2, 3 };
/* eight cells lo..hi of a texture's side clear of its end, every cell's second texel too: *org, what to take off them */
static inline bool r8_clear(int a, int b, int size, int mode, int mask, int *org) {
    const int lo = a < b ? a : b, hi = a < b ? b : a;
    if (mode == WRAP_REPEAT && mask >= 0) { const int c = lo & mask; *org = lo - c; return (unsigned)(hi - lo) < (unsigned)mask && c + (hi - lo) < mask; }
    *org = 0;
    return lo >= 0 && hi < size - 1;
}
/* Eight bilinear texels, a colour a register. U, V: the coordinates less half a texel, 16.16; ua..vb: the first and the last pixel's
 * cells; sane: the steps are small enough for the two ends to bound the ones between (else, and across a side: by pixel) */
static inline __attribute__((always_inline)) void
r8_texels(const void *const px, const int tw, const int th, const int ws, const int wt, const int mu, const int mv, const bool t16, const int32x4x2_t U, const int32x4x2_t V, int ua, int ub, int va, int vb, bool sane, int n, const bool ALPHA, uint8x8x4_t *o) {
    uint32_t ab[16] __attribute__((aligned(16))), cd[16] __attribute__((aligned(16)));
    int32_t ix[8] __attribute__((aligned(16)));
    const uint8x8_t fu = vmovn_u16(vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(U.val[0], 8)), vreinterpret_u16_s16(vshrn_n_s32(U.val[1], 8))));
    const uint8x8_t fv = vmovn_u16(vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(V.val[0], 8)), vreinterpret_u16_s16(vshrn_n_s32(V.val[1], 8))));
    int ou, ov;
    if (__builtin_expect(sane && r8_clear(ua, ub, tw, ws, mu, &ou) && r8_clear(va, vb, th, wt, mv, &ov), 1)) {
        const int32x2_t w = vdup_n_s32(tw); const int at = ou + ov * tw; /* (one table: q[0], q[1], and tw on) */
        vst1q_s32(ix, vmlaq_lane_s32(vshrq_n_s32(U.val[0], 16), vshrq_n_s32(V.val[0], 16), w, 0));
        vst1q_s32(ix + 4, vmlaq_lane_s32(vshrq_n_s32(U.val[1], 16), vshrq_n_s32(V.val[1], 16), w, 0));
        if (!t16) {
            const uint32_t *const p = (const uint32_t *)px - at;
#define R8_AT(i, x) { const uint32_t *const q = p + (x); vst1_u32(ab + 2 * (i), vld1_u32(q)); vst1_u32(cd + 2 * (i), vld1_u32(q + tw)); }
#define R8_TAKE(i) { const uint32_t *const q = p + ix[i]; vst1_u32(ab + 2 * (i), vld1_u32(q)); vst1_u32(cd + 2 * (i), vld1_u32(q + tw)); }
            switch (n) {
            case 8: { const int a = ix[0], b = ix[1], c = ix[2], d = ix[3]; R8_AT(0, a) R8_AT(1, b) R8_AT(2, c) R8_AT(3, d) }
                    { const int a = ix[4], b = ix[5], c = ix[6], d = ix[7]; R8_AT(4, a) R8_AT(5, b) R8_AT(6, c) R8_AT(7, d) } break;
            case 6: R8_TAKE(5) /* fall through */
            case 5: R8_TAKE(4) /* fall through */
            case 4: R8_TAKE(3) /* fall through */
            case 3: R8_TAKE(2) /* fall through */
            case 2: R8_TAKE(1) /* fall through */
            case 1: R8_TAKE(0) break;
            default: R8_TAKE(6) R8_TAKE(5) R8_TAKE(4) R8_TAKE(3) R8_TAKE(2) R8_TAKE(1) R8_TAKE(0)
            }
#undef R8_TAKE
#undef R8_AT
        } else {
            const uint16_t *const p = (const uint16_t *)px - at;
            for (int i = 0; i < n; i++) {
                const uint16_t *const q = p + ix[i], *const r = q + tw;
                ab[2 * i] = texel_at(q, true, 0); ab[2 * i + 1] = texel_at(q, true, 1); cd[2 * i] = texel_at(r, true, 0); cd[2 * i + 1] = texel_at(r, true, 1);
            }
        }
    } else if (!t16 && ws == WRAP_REPEAT && wt == WRAP_REPEAT && mu >= 0 && mv >= 0) {
        /* across a side of a repeated texture: every place masked; a pixel in the last column takes its second texels from the first */
        int32_t iy[8] __attribute__((aligned(16))), iu[8] __attribute__((aligned(16)));
        const int32x4_t m_u = vdupq_n_s32(mu), m_v = vdupq_n_s32(mv), w = vdupq_n_s32(tw), i1 = vdupq_n_s32(1);
        for (int i = 0; i < 2; i++) {
            const int32x4_t u = vandq_s32(vshrq_n_s32(U.val[i], 16), m_u), y = vshrq_n_s32(V.val[i], 16);
            vst1q_s32(iu + 4 * i, u);
            vst1q_s32(ix + 4 * i, vmlaq_s32(u, vandq_s32(y, m_v), w)); vst1q_s32(iy + 4 * i, vmlaq_s32(u, vandq_s32(vaddq_s32(y, i1), m_v), w));
        }
        const uint32_t *const p = (const uint32_t *)px; const int m = mu;
        for (int i = 0; i < n; i++) {
            const uint32_t *const q = p + ix[i], *const r = p + iy[i];
            if (iu[i] < m) { vst1_u32(ab + 2 * i, vld1_u32(q)); vst1_u32(cd + 2 * i, vld1_u32(r)); }
            else { ab[2 * i] = q[0]; ab[2 * i + 1] = q[-m]; cd[2 * i] = r[0]; cd[2 * i + 1] = r[-m]; }
        }
    } else {
        int32_t iv[8] __attribute__((aligned(16)));
        vst1q_s32(ix, vshrq_n_s32(U.val[0], 16)); vst1q_s32(ix + 4, vshrq_n_s32(U.val[1], 16));
        vst1q_s32(iv, vshrq_n_s32(V.val[0], 16)); vst1q_s32(iv + 4, vshrq_n_s32(V.val[1], 16));
        const bool rr = ws == WRAP_REPEAT && wt == WRAP_REPEAT && mu >= 0 && mv >= 0;
        for (int i = 0; i < n; i++) {
            int u0, u1, b0, b1;
            if (rr) { u0 = ix[i] & mu; u1 = (ix[i] + 1) & mu; b0 = (iv[i] & mv) * tw; b1 = ((iv[i] + 1) & mv) * tw; }
            else { u0 = wrapf(ix[i], tw, ws, mu); u1 = wrapf(ix[i] + 1, tw, ws, mu); b0 = wrapf(iv[i], th, wt, mv) * tw; b1 = wrapf(iv[i] + 1, th, wt, mv) * tw; }
            ab[2 * i] = texel_at(px, t16, b0 + u0); ab[2 * i + 1] = texel_at(px, t16, b0 + u1);
            cd[2 * i] = texel_at(px, t16, b1 + u0); cd[2 * i + 1] = texel_at(px, t16, b1 + u1);
        }
    }
    const uint8x8x4_t x0 = vld4_u8((const uint8_t *)ab), x1 = vld4_u8((const uint8_t *)(ab + 8));
    const uint8x8x4_t y0 = vld4_u8((const uint8_t *)cd), y1 = vld4_u8((const uint8_t *)(cd + 8));
#define R8_CH(c) { const uint8x8x2_t p_ = vuzp_u8(x0.val[c], x1.val[c]), q_ = vuzp_u8(y0.val[c], y1.val[c]);          \
        const uint8x8_t t_ = R8_LERP(p_.val[0], p_.val[1], fu), b_ = R8_LERP(q_.val[0], q_.val[1], fu); o->val[c] = R8_LERP(t_, b_, fv); }
    R8_CH(0) R8_CH(1) R8_CH(2)
    if (ALPHA) R8_CH(3) else o->val[3] = o->val[2];
#undef R8_CH
}
#if defined(R8_TWOTERM) /* cm_bil, one channel */
#define R8_BIL(c, S_, T_) ({ const int16x8_t s7_ = vreinterpretq_s16_u16(vshll_n_u8(S_, 7)), t7_ = vreinterpretq_s16_u16(vshll_n_u8(T_, 7)); \
        const int16x8_t m_ = vqaddq_s16(vqrdmulhq_lane_s16(s7_, T->bil[0], c), vdupq_lane_s16(T->bil[1], c));                      \
        const int16x8_t k_ = vqaddq_s16(vqrdmulhq_lane_s16(s7_, T->bil[2], c), vdupq_lane_s16(T->bil[3], c));                      \
        vqrshrun_n_s16(vqaddq_s16(vqrdmulhq_s16(t7_, m_), k_), 4); })
#endif
/* what a row keeps from span to span */
typedef struct { uint8x8x4_t S; bool flat, bil; } R8Row; /* flat: one shade, S; bil: the two-term combine */
static inline __attribute__((always_inline)) void
r8_block(const CmTri *T, const R8Row *R, uint32_t *fb, uint16_t *zp, int n, const bool edge, int32_t uf, int32_t duf, int32_t vf, int32_t dvf,
         const int32x4_t kU, const int32x4_t kV, uint8x8_t keep, uint32_t m0, uint32_t m1, const uint16x8_t uz, const uint16x8_t zold,
         const int32x4_t acc, const int32x4_t dacc, uint8_t *pm, const int ALPHA, const int DETAIL, const int TINT) {
    const uint16x8_t one = vdupq_n_u16(1);
    const int32x4_t k4 = vld1q_s32(kR8Four);
    const int amode = T->amode; const bool fog = T->fog, dmask = T->dmask && T->lean2 != 4;
    const bool a0 = ALPHA && (amode == 0 || amode == 1 || amode == 4); /* the texel's alpha is read */
    uint32_t *fo = fb; uint16_t *zo = zp;
    uint32_t ftmp[8] __attribute__((aligned(16))); uint16_t ztmp[8] __attribute__((aligned(16)));
    if (__builtin_expect(edge, 0)) { /* past the target's edge is the next line, maybe the other core's */
        for (int i = 0; i < 8; i++) { ftmp[i] = i < n ? fb[i] : 0; ztmp[i] = i < n ? zp[i] : 0; }
        fo = ftmp; zo = ztmp;
    }
    int32x4x2_t U, V;
    U.val[0] = vaddq_s32(vdupq_n_s32(uf), kU); U.val[1] = vaddq_s32(U.val[0], vdupq_n_s32((int32_t)((uint32_t)duf * 4u)));
    V.val[0] = vaddq_s32(vdupq_n_s32(vf), kV); V.val[1] = vaddq_s32(V.val[0], vdupq_n_s32((int32_t)((uint32_t)dvf * 4u)));
    uint8x8x4_t X, S;
    const int32_t ue = (int32_t)((uint32_t)uf + (uint32_t)duf * (uint32_t)(n - 1)), ve = (int32_t)((uint32_t)vf + (uint32_t)dvf * (uint32_t)(n - 1));
    const int32x4_t half = vdupq_n_s32(0x8000);
    const bool sane = (uint32_t)(duf + (1 << 22)) <= 1u << 23 && (uint32_t)(dvf + (1 << 22)) <= 1u << 23;
    {
        const int32x4x2_t u = {{ vsubq_s32(U.val[0], half), vsubq_s32(U.val[1], half) }}, v = {{ vsubq_s32(V.val[0], half), vsubq_s32(V.val[1], half) }};
        r8_texels(T->px, T->w, T->h, T->ws, T->wt, T->mu, T->mv, T->t16, u, v, (uf - 0x8000) >> 16, (ue - 0x8000) >> 16, (vf - 0x8000) >> 16, (ve - 0x8000) >> 16, sane, n, a0, &X);
    }
    if (DETAIL) { /* CM_LDETAIL_1: tile 1's texel, and the two mixed by the weights or multiplied */
        const int32x4_t sr = vdupq_n_s32(-T->dsrs), sl = vdupq_n_s32(T->dsls), tr = vdupq_n_s32(-T->dsrt), tl = vdupq_n_s32(T->dslt);
#if defined(R8_HELD)
        const bool hs = T->lean2 == 7 && T->dhis != 0, ht = T->lean2 == 7 && T->dhit != 0; /* (set for those rows only) */
        const uint32_t os = hs ? (uint32_t)T->dls : T->doffs, ot = ht ? (uint32_t)T->dlt : T->dofft;
#else
        const uint32_t os = T->doffs, ot = T->dofft;
#endif
        const int32x4_t o_s = vdupq_n_s32((int32_t)os), o_t = vdupq_n_s32((int32_t)ot);
        int32x4x2_t u, v; uint8x8x4_t Y;
        for (int i = 0; i < 2; i++) { u.val[i] = vaddq_s32(vshlq_s32(vshlq_s32(U.val[i], sr), sl), o_s); v.val[i] = vaddq_s32(vshlq_s32(vshlq_s32(V.val[i], tr), tl), o_t); }
#define R8_T1(c, r, l, o) ((int32_t)(((uint32_t)((c) >> (r)) << (l)) + (o)))
        int32_t u0 = R8_T1(uf, T->dsrs, T->dsls, os), u1 = R8_T1(ue, T->dsrs, T->dsls, os), v0 = R8_T1(vf, T->dsrt, T->dslt, ot), v1 = R8_T1(ve, T->dsrt, T->dslt, ot);
#undef R8_T1
        bool sane1 = (uint32_t)(duf + (1 << 22 >> T->dsls)) <= 2u << 22 >> T->dsls && (uint32_t)(dvf + (1 << 22 >> T->dslt)) <= 2u << 22 >> T->dslt;
#if defined(R8_HELD)
        if (hs) { const int32x4_t hi = vdupq_n_s32(T->dhis); for (int i = 0; i < 2; i++) u.val[i] = vminq_s32(vmaxq_s32(u.val[i], half), hi); u0 = cm_dhold(u0, T->dhis); u1 = cm_dhold(u1, T->dhis); }
        if (ht) { const int32x4_t hi = vdupq_n_s32(T->dhit); for (int i = 0; i < 2; i++) v.val[i] = vminq_s32(vmaxq_s32(v.val[i], half), hi); v0 = cm_dhold(v0, T->dhit); v1 = cm_dhold(v1, T->dhit); }
#endif
        for (int i = 0; i < 2; i++) { u.val[i] = vsubq_s32(u.val[i], half); v.val[i] = vsubq_s32(v.val[i], half); }
        r8_texels(T->dpx, T->dw, T->dmv + 1, WRAP_REPEAT, WRAP_REPEAT, T->dmu, T->dmv, false, u, v, (u0 - 0x8000) >> 16, (u1 - 0x8000) >> 16, (v0 - 0x8000) >> 16, (v1 - 0x8000) >> 16, sane1, n, a0, &Y);
#define R8_MIX(c) X.val[c] = vrshrn_n_u16(vmlaq_lane_u16(vshll_n_u8(X.val[c], 8), vsubl_u8(Y.val[c], X.val[c]), T->dwt, c), 8)
#if defined(R8_HELD)
        if (T->dmul) {
#define R8_MUL(c) { const uint16x8_t y_ = vmovl_u8(Y.val[c]); X.val[c] = vrshrn_n_u16(vmulq_u16(vmovl_u8(X.val[c]), vqsubq_u16(vsraq_n_u16(y_, y_, 7), vdupq_lane_u16(T->dless, c))), 8); }
            R8_MUL(0) R8_MUL(1) R8_MUL(2)
#undef R8_MUL
        } else
#endif
        { R8_MIX(0); R8_MIX(1); R8_MIX(2); }
        if (a0) R8_MIX(3);
#undef R8_MIX
    }
    if (ALPHA && T->lean2 == 4) { const uint8x8_t w = vdup_lane_u8(vreinterpret_u8_u16(T->white), 0); X.val[0] = vorr_u8(X.val[0], w); X.val[1] = vorr_u8(X.val[1], w); X.val[2] = vorr_u8(X.val[2], w); }
    /* the shade */
    if (R->flat) S = R->S;
    else {
        const int32x2_t al = vget_low_s32(acc), ah = vget_high_s32(acc), dl = vget_low_s32(dacc), dh = vget_high_s32(dacc);
        const int32x2_t el = vshl_n_s32(dl, 2), eh = vshl_n_s32(dh, 2);
#define R8_SHADE(a, d, e, l) ({ const int32x4_t s0_ = vmlaq_lane_s32(vdupq_lane_s32(a, l), k4, d, l);                    \
        vqmovn_u16(vcombine_u16(vqshrun_n_s32(s0_, 16), vqshrun_n_s32(vaddq_s32(s0_, vdupq_lane_s32(e, l)), 16))); })
        S.val[0] = R8_SHADE(al, dl, el, 0); S.val[1] = R8_SHADE(al, dl, el, 1); S.val[2] = R8_SHADE(ah, dh, eh, 0);
        if (fog || (ALPHA && (amode == 0 || amode == 2))) S.val[3] = R8_SHADE(ah, dh, eh, 1); else S.val[3] = S.val[2];
#undef R8_SHADE
    }
    uint8x8_t B, G, C, FA = keep;
    if (ALPHA) {
        const uint8x8_t fg = vdup_n_u8((uint8_t)T->fgac);
        FA = amode == 0 ? (
#if defined(R8_TWOTERM)
                           TINT && R->bil ? R8_BIL(3, S.val[3], X.val[3]) :
#endif
                           R8_D255(vmull_u8(X.val[3], S.val[3]))) : amode == 1 ? X.val[3] : amode == 3 ? fg : amode == 4 && fog ? R8_D255(vmull_u8(X.val[3], fg)) : S.val[3];
        if (T->amin > 0) {
            keep = vand_u8(keep, vcge_u8(FA, vdup_n_u8((uint8_t)T->amin)));
            __asm__("vmov %0, %1, %P2" : "=r"(m0), "=r"(m1) : "w"(keep));
            if ((m0 | m1) == 0) return;
        }
    }
    if (TINT) { /* K + (S - K) T / 255, the division toward 0; or the two-term combine (cm_bil) */
#if defined(R8_TWOTERM)
        if (R->bil) { B = R8_BIL(0, S.val[0], X.val[0]); G = R8_BIL(1, S.val[1], X.val[1]); C = R8_BIL(2, S.val[2], X.val[2]); } else
#endif
        {
            const uint8x8_t kk = vmovn_u16(vcombine_u16(T->lk, T->lk));
#define R8_TL(c) ({ const uint8x8_t k_ = vdup_lane_u8(kk, c), q_ = R8_D255(vmull_u8(X.val[c], vabd_u8(S.val[c], k_))); vbsl_u8(vcge_u8(S.val[c], k_), vadd_u8(k_, q_), vsub_u8(k_, q_)); })
            B = R8_TL(0); G = R8_TL(1); C = R8_TL(2);
#undef R8_TL
        }
    } else { B = R8_D255(vmull_u8(X.val[0], S.val[0])); G = R8_D255(vmull_u8(X.val[1], S.val[1])); C = R8_D255(vmull_u8(X.val[2], S.val[2])); }
    if (fog) {
        const uint8x8_t ns = vmvn_u8(S.val[3]), fc = vmovn_u16(vcombine_u16(T->fogv, T->fogv));
        B = R8_D255(vmlal_u8(vmull_u8(B, ns), S.val[3], vdup_lane_u8(fc, 0)));
        G = R8_D255(vmlal_u8(vmull_u8(G, ns), S.val[3], vdup_lane_u8(fc, 1)));
        C = R8_D255(vmlal_u8(vmull_u8(C, ns), S.val[3], vdup_lane_u8(fc, 2)));
    }
    uint8x8x4_t old;
    if (!ALPHA && (m0 & m1) == ~0u) { /* all eight are written */
        old.val[0] = B; old.val[1] = G; old.val[2] = C; old.val[3] = keep;
        vst4_u8((uint8_t *)fo, old);
        if (dmask) vst1q_u16(zo, uz);
        if (pm) vst1_u8(pm, vdup_n_u8(1));
    } else {
        old = vld4_u8((const uint8_t *)fo);
        if (ALPHA) {
            uint8x8_t F = FA;
            if (!T->ablend) { /* over nothing (the clear colour, no depth) it is written as it is */
                const uint32x4_t cm = vdupq_n_u32(T->cmask), cl = vdupq_n_u32(T->clr);
                const uint16x8_t e = vcombine_u16(vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32(fo), cm), cl)), vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32(fo + 4), cm), cl)));
                const uint8x8_t z = vmovn_u16(vandq_u16(e, vceqq_u16(zold, vdupq_n_u16(0xFFFF))));
                F = vorr_u8(F, z);
                if (T->enote) { /* OOT_EDGETINT's list, from left to right */
                    const uint8x8_t t = vand_u8(vand_u8(keep, z), vmvn_u8(vceq_u8(FA, vdup_n_u8(255))));
                    if (vget_lane_u64(vreinterpret_u64_u8(t), 0) != 0) {
                        uint8_t f[8], a[8]; uint16_t q[8];
                        vst1_u8(f, t); vst1_u8(a, FA); vst1q_u16(q, uz);
                        for (int i = 0; i < n; i++) if (f[i]) edge_note(fb + i, a[i], dmask ? q[i] : 0xFFFF);
                    }
                }
            }
            const uint8x8_t N = vmvn_u8(F);
            const uint16x8_t b = vmull_u8(B, F), g = vmull_u8(G, F), r = vmull_u8(C, F);
            B = R8_D255(vmlal_u8(b, old.val[0], N)); G = R8_D255(vmlal_u8(g, old.val[1], N)); C = R8_D255(vmlal_u8(r, old.val[2], N));
            if (T->extra) { B = R8_D255(vmlal_u8(b, B, N)); G = R8_D255(vmlal_u8(g, G, N)); C = R8_D255(vmlal_u8(r, C, N)); }
        }
        old.val[0] = vbsl_u8(keep, B, old.val[0]); old.val[1] = vbsl_u8(keep, G, old.val[1]); old.val[2] = vbsl_u8(keep, C, old.val[2]);
        old.val[3] = vorr_u8(old.val[3], keep);
        vst4_u8((uint8_t *)fo, old);
        if (dmask) vst1q_u16(zo, vbslq_u16(vreinterpretq_u16_s16(vmovl_s8(vreinterpret_s8_u8(keep))), uz, zold));
        if (__builtin_expect(fo != fb, 0)) for (int i = 0; i < n; i++) { fb[i] = ftmp[i]; if (dmask) zp[i] = ztmp[i]; }
        if (pm) { uint8_t k[8]; vst1_u8(k, keep); for (int i = 0; i < n; i++) if (k[i]) pm[i] = 1; }
    }
}
#define R8_1(n) 1.0f / (n)
static const float kR8Inv[PERSP_SPAN + 1] = { 0.0f, R8_1(1.0f), R8_1(2.0f), R8_1(3.0f), R8_1(4.0f), R8_1(5.0f), R8_1(6.0f), R8_1(7.0f), R8_1(8.0f),
    R8_1(9.0f), R8_1(10.0f), R8_1(11.0f), R8_1(12.0f), R8_1(13.0f), R8_1(14.0f), R8_1(15.0f), R8_1(16.0f) };
#undef R8_1
/* Is a row of n pixels worth it? Its set-up, and a block for one pixel as for eight, against the pixels one by one */
static inline bool r8_worth(const CmTri *T, int n) { return n >= 7 ? n > 10 || n < 9 || T->detail || T->alpha : n == 6 && (T->detail || T->alpha); }
/* A row: CM_ROW's spans, the same floats in the same order (NEON's and the VFP's products and sums are the same), with the depths first:
 * where nothing passes, the rest of the set-up is left out. The end of a span is the next one's start. room: the pixels to the target's
 * right edge */
static inline __attribute__((always_inline)) void
r8_row(const CmTri *T, uint32_t *fb, uint16_t *zp, int n, float zf, float32x4_t C, float32x2_t uvw, float sw, float rw, int room,
       const int ALPHA, const int DETAIL, const int TINT) {
    const float swdx = T->swdx, zdx = T->zdx;
    const float32x2_t duvw = { T->uwdx, T->vwdx }, tsz = { T->ftw, T->fth };
    const float32x4_t dC = { T->cbdx, T->cgdx, T->crdx, T->cadx };
    const bool persp = T->persp, pshade = T->pshade && persp;
    const int32_t zdq = T->zdq;
    const int32x4_t k4 = vld1q_s32(kR8Four), kZ = vmulq_n_s32(k4, zdq), kZ4 = vaddq_s32(kZ, vdupq_n_s32((int32_t)((uint32_t)zdq * 4u)));
    const uint16x8_t bias = vdupq_n_u16((uint16_t)T->zbias);
    R8Row R;
    R.bil = TINT && T->lean2 == 6;
    R.flat = !pshade && T->crdx == 0.0f && T->cgdx == 0.0f && T->cbdx == 0.0f && T->cadx == 0.0f;
    if (R.flat) {
        const uint8x8_t s = vqmovn_u16(vcombine_u16(vqshrun_n_s32(vcvtq_n_s32_f32(C, 16), 16), vdup_n_u16(0)));
        R.S.val[0] = vdup_lane_u8(s, 0); R.S.val[1] = vdup_lane_u8(s, 1); R.S.val[2] = vdup_lane_u8(s, 2); R.S.val[3] = vdup_lane_u8(s, 3);
    }
    /* OOT_SKYDEFER: cm_row_lean's marking rows */
    uint8_t *pm = !ALPHA && !TINT && T->lean && sLeanZ && T->zbias == 0 && T->dmask && sDsMarking ? sDsMask + (fb - sDsFB) : NULL;
    const bool zt = T->lean2 != 4; /* cm_row_leanz's: no depth */
    bool fresh = true; /* uvA, cA are this span's */
    float32x2_t uvA = persp ? vmul_n_f32(uvw, rw) : uvw;
    float32x4_t cA = pshade ? vmulq_n_f32(C, rw) : C;
    while (n > 0) {
        const int span = n > PERSP_SPAN ? PERSP_SPAN : n;
        const float fspan = (float)span;
        const float32x2_t zc = vmin_f32(vmax_f32(vdup_n_f32(zf), vdup_n_f32(-8.0f)), vdup_n_f32(2.0f));
        int32x4_t Z = vdupq_lane_s32(vcvt_s32_f32(vmul_n_f32(zc, 65535.0f * 256.0f)), 0);
        if (__builtin_expect(span_z_out(zf), 0)) Z = vdupq_n_s32(span_zq_far(zf, zdx, span, zdq)); /* OOT_NEARW (span_zq_far) */
        uint16x8_t uz[2], zold[2]; uint8x8_t keep[2]; uint32_t m[2][2]; bool edge[2] = { false, false };
        const int blocks = span > 8 ? 2 : 1;
        for (int b = 0; b < blocks; b++) {
            const int left = span - 8 * b;
            const uint16_t *zo = zp + 8 * b; uint16_t ztmp[8] __attribute__((aligned(16)));
            keep[b] = vdup_n_u8(255);
            if (left < 8) {
                keep[b] = vld1_u8(kR8Tail + 8 - left);
                if (__builtin_expect(room - 8 * b < 8, 0)) { edge[b] = true; for (int i = 0; i < 8; i++) ztmp[i] = i < left ? zo[i] : 0; zo = ztmp; }
            }
            zold[b] = vld1q_u16(zo);
            uz[b] = vcombine_u16(vqshrun_n_s32(vaddq_s32(Z, kZ), 8), vqshrun_n_s32(vaddq_s32(Z, kZ4), 8));
            if (zt) keep[b] = vand_u8(keep[b], vmovn_u16(vcleq_u16(uz[b], vqaddq_u16(zold[b], bias))));
            __asm__("vmov %0, %1, %P2" : "=r"(m[b][0]), "=r"(m[b][1]) : "w"(keep[b]));
            Z = vaddq_s32(Z, vdupq_n_s32((int32_t)((uint32_t)zdq * 8u)));
        }
        const float sw_b = sw + swdx * fspan;
        const float32x2_t uvw_b = vadd_f32(uvw, vmul_n_f32(duvw, fspan));
        const float32x4_t C_b = vaddq_f32(C, vmulq_n_f32(dC, fspan));
        if ((m[0][0] | m[0][1]) == 0 && (blocks == 1 || (m[1][0] | m[1][1]) == 0)) fresh = false; /* all hidden */
        else {
            if (!fresh) {
                if (persp) { const float w = sw > 1e-12f ? 1.0f / sw : 0.0f; uvA = vmul_n_f32(uvw, w); cA = pshade ? vmulq_n_f32(C, w) : C; }
                else uvA = uvw;
                fresh = true;
            }
            float32x2_t uvB = uvw_b, duv = duvw; int32x4_t acc, dacc = T->dacc;
            float is = 1.0f / PERSP_SPAN, rw_b = 0.0f;
            if (persp) {
                rw_b = (sw_b > 1e-12f) ? 1.0f / sw_b : 0.0f;
                uvB = vmul_n_f32(uvw_b, rw_b);
                duv = vsub_f32(uvB, uvA);
                if (span == PERSP_SPAN) duv = vmul_f32(duv, vdup_n_f32(1.0f / PERSP_SPAN));
                else { duv = (float32x2_t){ vget_lane_f32(duv, 0) / fspan, vget_lane_f32(duv, 1) / fspan }; is = kR8Inv[span]; }
            }
            const float32x4_t fq = vmulq_f32(vcombine_f32(uvA, duv), vcombine_f32(tsz, tsz));
            const int32x4_t tq = vcvtq_n_s32_f32(vminq_f32(vmaxq_f32(fq, vdupq_n_f32(-16000.0f)), vdupq_n_f32(16000.0f)), 16);
            if (pshade) { /* CM_PSHADE_VCVT */
                const float32x4_t cB = vmulq_n_f32(C_b, rw_b), s16 = vdupq_n_f32(65536.0f);
                acc = vcvtq_s32_f32(vmulq_f32(cA, s16));
                dacc = vcvtq_s32_f32(vmulq_f32(vmulq_n_f32(vsubq_f32(cB, cA), is), s16));
                cA = cB;
            } else acc = vcvtq_n_s32_f32(C, 16);
            const int32x4_t kU = vmulq_lane_s32(k4, vget_high_s32(tq), 0), kV = vmulq_lane_s32(k4, vget_high_s32(tq), 1);
            int32_t uf, vf, duf, dvf;
            __asm__("vmov %0, %1, %e4\n\tvmov %2, %3, %f4" : "=r"(uf), "=r"(vf), "=r"(duf), "=r"(dvf) : "w"(tq));
            for (int b = 0; b < blocks; b++) {
                if ((m[b][0] | m[b][1]) != 0)
                    r8_block(T, &R, fb + 8 * b, zp + 8 * b, span - 8 * b < 8 ? span - 8 * b : 8, edge[b], uf, duf, vf, dvf, kU, kV,
                             keep[b], m[b][0], m[b][1], uz[b], zold[b], acc, dacc, pm ? pm + 8 * b : NULL, ALPHA, DETAIL, TINT);
                uf = (int32_t)((uint32_t)uf + (uint32_t)duf * 8u); vf = (int32_t)((uint32_t)vf + (uint32_t)dvf * 8u);
                acc = vaddq_s32(acc, vshlq_n_s32(dacc, 3));
            }
            uvA = uvB;
        }
        zf += zdx * fspan; C = C_b; uvw = uvw_b; sw = sw_b;
        fb += span; zp += span; room -= span; n -= span; if (pm) pm += span;
    }
}
#define R8_ROW(NAME, AL, DE, TI)                                                                        \
static void __attribute__((noinline))                                                                   \
NAME(const CmTri *T, uint32_t *fb, uint16_t *zp, int n,                                                 \
     float zf, float cr, float cg, float cb, float ca, float uw, float vw, float sw, float rw, int room) { \
    r8_row(T, fb, zp, n, zf, (float32x4_t){ cb, cg, cr, ca }, (float32x2_t){ uw, vw }, sw, rw, room, AL, DE, TI); \
}
R8_ROW(row8_o, 0, 0, 0)  R8_ROW(row8_od, 0, 1, 0)  R8_ROW(row8_a, 1, 0, 0)  R8_ROW(row8_ad, 1, 1, 0)
R8_ROW(row8_ot, 0, 0, 1) R8_ROW(row8_odt, 0, 1, 1) R8_ROW(row8_at, 1, 0, 1) R8_ROW(row8_adt, 1, 1, 1)
#undef R8_ROW
/* the triangle's rows, or NULL: the old ones (the filter must be on; no fastwater tint) */
static Row8Fn row8_pick(const CmTri *T) {
    static const Row8Fn f[2][2][2] = { { { row8_o, row8_od }, { row8_a, row8_ad } }, { { row8_ot, row8_odt }, { row8_at, row8_adt } } };
    const int k = T->lean2;
    if (!sRow8 || !T->bilin || (T->texonly && k != 4) || !(T->lean || k == 1 || k == 3 || k == 4 || k == 6 || k == 7)) return NULL;
    if ((k != 4 && T->zbias < 0) || T->tinta != 0 || T->extra < 0 || T->extra > 1 || (T->detail && !T->dbilin)) return NULL;
    if (T->alpha && (T->amin < 0 || T->amin > 255 || (T->amode >= 3 && (T->fgac < 0 || T->fgac > 255)))) return NULL;
    return f[k == 3 || k == 6][T->alpha ? 1 : 0][T->detail ? 1 : 0];
}
#undef R8_LERP
#undef R8_D255
#undef R8_BIL
/* The rows' ends, the three edges as the lanes of one vector (as in Star Fox 64; the fourth lane is an edge that is
 * always passed). The scalar code takes one to three divisions a row and compares that each wait for their flags. Here an edge's
 * crossing -b / d is b (-1 / d) in 16.16: off by a few 1e-5 of a pixel at most, so it can only disagree where the crossing is that near
 * a whole pixel. Such a row (near), and one whose first pixel fails the test (neg), is left to tri_rows' own code: the same ends. */
#define R8_ENDS 16
typedef struct { float32x4_t ec, ex, ey, inv, wdx, nrd, bias; uint32x4_t lm; int32x4_t nw; } R8Ends;
typedef struct { float w[4]; int32_t xs, xe; uint32_t near, neg; } R8End; /* the first pixel, minus the one past the last, from the box's left; the edges' values there */
static bool r8_tri(R8Ends *k, const float *ec, const float *ex, const float *ey, const float *d, float inv, int width) {
    float nrd[4] = { 0, 0, 0, 0 }, bias[4] = { -0.5f, -0.5f, -0.5f, -0.5f }; uint32_t lm[4] = { ~0u, ~0u, ~0u, ~0u };
    if (width >= 1024) return false;
    for (int i = 0; i < 3; i++) {
        if (d[i] == 0.0f) continue;
        if (!(d[i] > 1e-6f || d[i] < -1e-6f)) return false; /* (nearly along the row, or no number) */
        nrd[i] = -1.0f / d[i]; bias[i] = d[i] > 0.0f ? -1e-5f : 1e-5f; lm[i] = d[i] > 0.0f ? ~0u : 0u;
    }
    k->ec = (float32x4_t){ ec[0], ec[1], ec[2], 0.0f }; k->ex = (float32x4_t){ ex[0], ex[1], ex[2], 0.0f }; k->ey = (float32x4_t){ ey[0], ey[1], ey[2], 0.0f };
    k->inv = vdupq_n_f32(inv); k->wdx = (float32x4_t){ d[0], d[1], d[2], 0.0f };
    k->nrd = vld1q_f32(nrd); k->bias = vld1q_f32(bias); k->lm = vld1q_u32(lm); k->nw = vdupq_n_s32(-width);
    return true;
}
static void __attribute__((noinline)) r8_ends(const R8Ends *k, int y0, int n, R8End *o) {
    const float32x4_t EC = k->ec, EX = k->ex, EY = k->ey, INV = k->inv, WDX = k->wdx, NRD = k->nrd, BIAS = k->bias;
    const uint32x4_t LM = k->lm; const int32x4_t NW = k->nw;
    float py = (float)y0 + 0.5f;
    for (; n > 0; n--, py += 1.0f, o++) {
        const float32x4_t B = vmulq_f32(vmlsq_f32(EC, vsubq_f32(vdupq_n_f32(py), EY), EX), INV);
        const int32x4_t F = vcvtq_n_s32_f32(vmlaq_f32(BIAS, B, NRD), 16); /* saturates far outside the box */
        /* (F + 64) & 0xFFFF under 128: near */
        const uint16x4_t sure = vtst_u16(vmovn_u32(vreinterpretq_u32_s32(vaddq_s32(F, vdupq_n_s32(64)))), vdup_n_u16(0xFF80));
        const int32x4_t A = vsraq_n_s32(vdupq_n_s32(1), F, 16);
        const int32x4_t L = vandq_s32(A, vreinterpretq_s32_u32(LM)), R = vbslq_s32(LM, NW, vmaxq_s32(vnegq_s32(A), NW));
        const int32x2_t E = vpmax_s32(vpmax_s32(vget_low_s32(L), vget_high_s32(L)), vpmax_s32(vget_low_s32(R), vget_high_s32(R)));
        const float32x4_t W = vmlaq_lane_f32(B, WDX, vcvt_f32_s32(E), 0);
        const uint16x4_t neg = vmovn_u32(vcltq_f32(W, vdupq_n_f32(0.0f)));
        vst1q_f32(o->w, W);
        vst1q_u32((uint32_t *)&o->xs, vcombine_u32(vreinterpret_u32_s32(E), vreinterpret_u32_u16(vpmax_u16(vpmax_u16(vmvn_u16(sure), vmvn_u16(sure)), vpmax_u16(neg, neg)))));
    }
}
