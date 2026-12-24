/* ys_rows.h: Yoshi's Story's rows on NEON, included by gfx_soft.c. The game is all sprites and boards: rows of texels
 * (nearest, or averaged by the box filter) with texel, colour, texel x colour, a lerp or a sum, alpha-tested and
 * blended, which the general loops did a channel at a time. The texels of a row are gathered first, then combined and
 * blended eight pixels a step. The same values as the loops (div255 is exact for 0..65,025). YS_ROWNEON=0: the loops. */
typedef struct {
    int32_t q[4], dq[4];     /* the colour, 16.16: b g r a, and its step (all 0: one colour) */
    int32_t lk[3];           /* texlerp's other end: b g r */
    uint8_t rgb;             /* 0 colour, 1 texel, 2 texel x colour, 3 lerp, 4 sum */
    uint8_t alp;             /* 0 colour, 1 texel, 2 texel x colour */
    bool texa, blend, nb;    /* the texel's alpha as its colour; alpha-tested (and, without nb, blended) */
    int amin;
} YsRow;
static int sYsRow SAVESTATE_EXCLUDE = -1;
static inline bool ys_row_on(void) {
    if (sYsRow < 0) { const char *e = getenv(HH_ENV("ROWNEON")); sYsRow = !(e && e[0] == '0'); }
    return sYsRow;
}
static inline __attribute__((always_inline)) uint8x8_t ys_d255(uint16x8_t x) {
    return vshrn_n_u16(vaddq_u16(vsraq_n_u16(x, x, 8), vdupq_n_u16(1)), 8);
}
#define YS_COL(i) (v = q0[i], vqmovn_u16(vcombine_u16(vqmovun_s32(vshrq_n_s32(v, 16)), vqmovun_s32(vshrq_n_s32(vaddq_s32(v, d4[i]), 16)))))
static void ys_row8(uint32_t *fb, const uint32_t *t, int n, const YsRow *r, const uint8x8_t *C, int32x4_t *q0, const int32x4_t *d4, const int32x4_t *d8) {
    const uint8x8_t amin = vdup_n_u8((uint8_t)(r->amin > 255 ? 255 : r->amin < 0 ? 0 : r->amin));
    const int rgb = r->rgb, alp = r->alp;
    uint8x8x4_t S;
    if (C) { S.val[0] = C[0]; S.val[1] = C[1]; S.val[2] = C[2]; S.val[3] = C[3]; }
    if (r->blend && r->amin > 255) return;
    for (; n > 0; n -= 8, fb += 8, t += 8) {
        uint8x8x4_t T, O;
        if (alp && r->blend && !(((t[0] | t[1] | t[2] | t[3] | t[4] | t[5] | t[6] | t[7]) >> 24)) && r->amin > 0) {
            if (!C) { q0[0] = vaddq_s32(q0[0], d8[0]); q0[1] = vaddq_s32(q0[1], d8[1]); q0[2] = vaddq_s32(q0[2], d8[2]); q0[3] = vaddq_s32(q0[3], d8[3]); }
            continue; /* nothing in these eight */
        }
        if (!C) {
            int32x4_t v;
            S.val[0] = YS_COL(0); S.val[1] = YS_COL(1); S.val[2] = YS_COL(2); S.val[3] = YS_COL(3);
            q0[0] = vaddq_s32(q0[0], d8[0]); q0[1] = vaddq_s32(q0[1], d8[1]); q0[2] = vaddq_s32(q0[2], d8[2]); q0[3] = vaddq_s32(q0[3], d8[3]);
        }
        T = vld4_u8((const uint8_t *)t);
        if (r->texa) T.val[0] = T.val[1] = T.val[2] = T.val[3];
        if (rgb == 2) {
            O.val[0] = ys_d255(vmull_u8(T.val[0], S.val[0])); O.val[1] = ys_d255(vmull_u8(T.val[1], S.val[1])); O.val[2] = ys_d255(vmull_u8(T.val[2], S.val[2]));
        } else if (rgb == 1) { O.val[0] = T.val[0]; O.val[1] = T.val[1]; O.val[2] = T.val[2]; }
        else if (rgb == 0) { O.val[0] = S.val[0]; O.val[1] = S.val[1]; O.val[2] = S.val[2]; }
        else if (rgb == 4) { O.val[0] = vqadd_u8(T.val[0], S.val[0]); O.val[1] = vqadd_u8(T.val[1], S.val[1]); O.val[2] = vqadd_u8(T.val[2], S.val[2]); }
        else { /* k + (s - k) * t / 255, the quotient towards zero */
            int c;
            for (c = 0; c < 3; c++) {
                const uint8x8_t k = vdup_n_u8((uint8_t)r->lk[c]);
                const uint8x8_t m = ys_d255(vmull_u8(vabd_u8(S.val[c], k), T.val[c]));
                O.val[c] = vbsl_u8(vcge_u8(S.val[c], k), vadd_u8(k, m), vsub_u8(k, m));
            }
        }
        if (r->blend) {
            const uint8x8_t fa = alp == 0 ? S.val[3] : alp == 1 ? T.val[3] : ys_d255(vmull_u8(T.val[3], S.val[3]));
            const uint8x8_t m = vcge_u8(fa, amin);
            const uint8x8x4_t D = vld4_u8((const uint8_t *)fb);
            if (!r->nb) {
                const uint8x8_t ia = vmvn_u8(fa);
                O.val[0] = ys_d255(vmlal_u8(vmull_u8(O.val[0], fa), D.val[0], ia));
                O.val[1] = ys_d255(vmlal_u8(vmull_u8(O.val[1], fa), D.val[1], ia));
                O.val[2] = ys_d255(vmlal_u8(vmull_u8(O.val[2], fa), D.val[2], ia));
            }
            O.val[0] = vbsl_u8(m, O.val[0], D.val[0]); O.val[1] = vbsl_u8(m, O.val[1], D.val[1]); O.val[2] = vbsl_u8(m, O.val[2], D.val[2]);
            O.val[3] = vorr_u8(m, D.val[3]);
        } else O.val[3] = vdup_n_u8(255);
        vst4_u8((uint8_t *)fb, O);
    }
}
/* n pixels: whole eights in place, the rest in a copy */
static void ys_row(uint32_t *fb, const uint32_t *t, int n, const YsRow *r) {
    const int whole = n & ~7, rest = n & 7;
    const bool flat = !(r->dq[0] | r->dq[1] | r->dq[2] | r->dq[3]);
    uint8x8_t C[4];
    int32x4_t q0[4], d4[4], d8[4];
    static const int32_t step[4] = { 0, 1, 2, 3 };
    int i;
    for (i = 0; i < 4; i++) {
        if (flat) { const int c = r->q[i] >> 16; C[i] = vdup_n_u8((uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c)); }
        else {
            q0[i] = vmlaq_n_s32(vdupq_n_s32(r->q[i]), vld1q_s32(step), r->dq[i]);
            d4[i] = vdupq_n_s32((int32_t)((uint32_t)r->dq[i] * 4u)); d8[i] = vdupq_n_s32((int32_t)((uint32_t)r->dq[i] * 8u));
        }
    }
    if (whole) ys_row8(fb, t, whole, r, flat ? C : NULL, q0, d4, d8);
    if (rest) {
        uint32_t f[8], s[8] = { 0 };
        for (i = 0; i < rest; i++) { f[i] = fb[whole + i]; s[i] = t[whole + i]; }
        for (; i < 8; i++) f[i] = 0;
        ys_row8(f, s, 8, r, flat ? C : NULL, q0, d4, d8);
        for (i = 0; i < rest; i++) fb[whole + i] = f[i];
    }
}
/* the nearest texels of n pixels: the texture itself where it runs along the row, else into o */
static const uint32_t *ys_gather(uint32_t *o, int n, const void *px, bool t16, int tw, int th, int ws, int wt, int mu, int mv,
                                 int32_t uf, int32_t vf, int32_t duf, int32_t dvf) {
    int i;
    if (dvf == 0) {
        const int base = wrapf(vf >> 16, th, wt, mv) * tw;
        const int64_t e = (int64_t)uf + (int64_t)duf * (n - 1);
        if (uf >= 0 && e >= 0 && (uf >> 16) < tw && (e >> 16) < tw) { /* inside: no wrap */
            if (!t16) {
                const uint32_t *const p = (const uint32_t *)px + base;
                if (duf == 65536) return p + (uf >> 16);
                for (i = 0; i < n; i++, uf += duf) o[i] = p[uf >> 16];
            } else {
                const uint16_t *const p = (const uint16_t *)px + base;
                if (duf == 65536) { /* RGBA5551 along the row */
                    const uint16_t *q = p + (uf >> 16);
                    for (i = 0; i < n; i += 8, q += 8) {
                        uint8x8x4_t c;
                        uint16x8_t v;
                        if (n - i < 8) { for (; i < n; i++, q++) { const uint32_t k = *q; o[i] = sUnpackLut[k & 0xff] | sUnpackLut[256 + (k >> 8)]; } break; }
                        v = vld1q_u16(q);
                        c.val[0] = vshrn_n_u16(v, 7); c.val[1] = vshrn_n_u16(v, 2); c.val[2] = vmovn_u16(vshlq_n_u16(v, 3));
                        c.val[0] = vsri_n_u8(c.val[0], c.val[0], 5); c.val[1] = vsri_n_u8(c.val[1], c.val[1], 5); c.val[2] = vsri_n_u8(c.val[2], c.val[2], 5);
                        c.val[3] = vreinterpret_u8_s8(vshrn_n_s16(vreinterpretq_s16_u16(v), 8)); c.val[3] = vreinterpret_u8_s8(vshr_n_s8(vreinterpret_s8_u8(c.val[3]), 7));
                        vst4_u8((uint8_t *)(o + i), c);
                    }
                    return o;
                }
                for (i = 0; i < n; i++, uf += duf) { const uint32_t c = p[uf >> 16]; o[i] = sUnpackLut[c & 0xff] | sUnpackLut[256 + (c >> 8)]; }
            }
            return o;
        }
        for (i = 0; i < n; i++, uf += duf) o[i] = texel_at(px, t16, base + wrapf(uf >> 16, tw, ws, mu));
        return o;
    }
    for (i = 0; i < n; i++, uf += duf, vf += dvf) o[i] = texel_at(px, t16, wrapf(vf >> 16, th, wt, mv) * tw + wrapf(uf >> 16, tw, ws, mu));
    return o;
}
/* n bilinear texels (32-bit textures), the renderer's bilerp's values: across first, then down, each (a * (256 - f) +
 * b * f) >> 8. Two pixels a step share the step down. */
static void ys_bilin(uint32_t *o, int n, const CmTex *t, int32_t uf, int32_t vf, int32_t duf, int32_t dvf) {
    const uint32_t *const px = (const uint32_t *)t->px;
    const int w = t->w, h = t->h;
    int32_t su = uf - 0x8000, sv = vf - 0x8000;
    const bool in = lean_np2_inside(uf, vf, duf, dvf, n, w, h);
    uint32_t *const e = o + n;
    if (in && dvf == 0) {
        const uint32_t *const r0 = px + (sv >> 16) * w, *const r1 = r0 + w;
        const uint8x8_t fv = vdup_n_u8((uint8_t)(sv >> 8));
        for (; o < e; o += 2) {
            uint8x8_t H0, H1;
            uint32x2x2_t m;
            {
                const int i = su >> 16;
                const uint32x2x2_t k = vtrn_u32(vld1_u32(r0 + i), vld1_u32(r1 + i));
                const uint8x8_t f = vdup_n_u8((uint8_t)(su >> 8)), x = vreinterpret_u8_u32(k.val[0]);
                H0 = vshrn_n_u16(vmlal_u8(vmlsl_u8(vshll_n_u8(x, 8), x, f), vreinterpret_u8_u32(k.val[1]), f), 8);
                su += duf;
            }
            if (o + 1 < e) {
                const int i = su >> 16;
                const uint32x2x2_t k = vtrn_u32(vld1_u32(r0 + i), vld1_u32(r1 + i));
                const uint8x8_t f = vdup_n_u8((uint8_t)(su >> 8)), x = vreinterpret_u8_u32(k.val[0]);
                H1 = vshrn_n_u16(vmlal_u8(vmlsl_u8(vshll_n_u8(x, 8), x, f), vreinterpret_u8_u32(k.val[1]), f), 8);
                su += duf;
            } else H1 = H0;
            m = vtrn_u32(vreinterpret_u32_u8(H0), vreinterpret_u32_u8(H1));
            H0 = vreinterpret_u8_u32(m.val[0]); H1 = vreinterpret_u8_u32(m.val[1]);
            H0 = vshrn_n_u16(vmlal_u8(vmlsl_u8(vshll_n_u8(H0, 8), H0, fv), H1, fv), 8);
            if (o + 1 < e) vst1_u32(o, vreinterpret_u32_u8(H0));
            else vst1_lane_u32(o, vreinterpret_u32_u8(H0), 0);
        }
        return;
    }
    for (; o < e; o++, su += duf, sv += dvf) {
        uint32x2_t A, B;
        uint8x8_t H, fu = vdup_n_u8((uint8_t)(su >> 8)), fv = vdup_n_u8((uint8_t)(sv >> 8));
        if (in) {
            const uint32_t *const p = px + (sv >> 16) * w + (su >> 16);
            A = vld1_u32(p); B = vld1_u32(p + w);
        } else {
            const int iu0 = wrapf(su >> 16, w, t->ws, t->mu), iu1 = wrapf((su >> 16) + 1, w, t->ws, t->mu);
            const uint32_t *const r0 = px + wrapf(sv >> 16, h, t->wt, t->mv) * w, *const r1 = px + wrapf((sv >> 16) + 1, h, t->wt, t->mv) * w;
            A = vld1_lane_u32(r0 + iu1, vld1_dup_u32(r0 + iu0), 1); B = vld1_lane_u32(r1 + iu1, vld1_dup_u32(r1 + iu0), 1);
        }
        {
            const uint32x2x2_t k = vtrn_u32(A, B);
            const uint8x8_t x = vreinterpret_u8_u32(k.val[0]);
            H = vshrn_n_u16(vmlal_u8(vmlsl_u8(vshll_n_u8(x, 8), x, fu), vreinterpret_u8_u32(k.val[1]), fu), 8);
            H = vshrn_n_u16(vmlal_u8(vmlsl_u8(vshll_n_u8(H, 8), H, fv), vreinterpret_u8_u32(vdup_lane_u32(vreinterpret_u32_u8(H), 1)), fv), 8);
            vst1_lane_u32(o, vreinterpret_u32_u8(H), 0);
        }
    }
}

/* vk_bilin_span_neon and vk_bilin_blend_span_neon eight pixels a step: K + (S - K) * T / 255, the quotient towards
 * zero, S and K stepped a pixel; depth-tested, alpha-tested and blended as asked. n <= 512. */
static void ys_vk_span(uint32_t *fb, uint16_t *zp, int n, int32_t uf, int32_t vf, int32_t duf, int32_t dvf, int32_t zq, int32_t zdq,
                       int zbias, bool dmask, bool ztest, bool texa, const CmTex *t, int32x4_t acc, int32x4_t dacc,
                       int32x4_t kacc, int32x4_t dkacc, bool alpha, bool a_tex, int amin, int blim) {
    uint32_t tx[512 + 8], fr[8];
    uint16_t zr[8];
    int32_t q[8], dq[8];
    int32x4_t c0[8], d4[8], d8[8];
    uint8x8_t C[8];
    static const int32_t step[4] = { 0, 1, 2, 3 };
    const uint8x8_t vmin = vdup_n_u8((uint8_t)(amin > 255 ? 255 : amin < 0 ? 0 : amin));
    int32x4_t Z = vmlaq_n_s32(vdupq_n_s32(zq), vld1q_s32(step), zdq);
    const int32x4_t Z4 = vdupq_n_s32((int32_t)((uint32_t)zdq * 4u)), Z8 = vdupq_n_s32((int32_t)((uint32_t)zdq * 8u));
    const uint16x8_t zb = vdupq_n_u16((uint16_t)zbias);
    int i, step_mask = 0;
    if (alpha && amin > 255) return;
    if (ztest) { /* all behind: no texel is read */
        int32x4_t z = Z;
        uint16x8_t any = vdupq_n_u16(0);
        for (i = 0; i + 8 <= n; i += 8, z = vaddq_s32(z, Z8))
            any = vorrq_u16(any, vcleq_u16(vcombine_u16(vqshrun_n_s32(z, 8), vqshrun_n_s32(vaddq_s32(z, Z4), 8)), vqaddq_u16(vld1q_u16(zp + i), zb)));
        if (i == n && !vget_lane_u64(vreinterpret_u64_u8(vmovn_u16(any)), 0)) return;
    }
    vst1q_s32(q, acc); vst1q_s32(q + 4, kacc); vst1q_s32(dq, dacc); vst1q_s32(dq + 4, dkacc);
    for (i = 0; i < 8; i++) {
        if (dq[i] == 0) { const int c = q[i] >> 16; C[i] = vdup_n_u8((uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c)); }
        else {
            step_mask |= 1 << i;
            c0[i] = vmlaq_n_s32(vdupq_n_s32(q[i]), vld1q_s32(step), dq[i]);
            d4[i] = vdupq_n_s32((int32_t)((uint32_t)dq[i] * 4u)); d8[i] = vdupq_n_s32((int32_t)((uint32_t)dq[i] * 8u));
        }
    }
    ys_bilin(tx, n, t, uf, vf, duf, dvf);
    for (i = 0; i < n; i += 8, zp += 8) {
        uint8x8x4_t T, D;
        uint8x8_t F[4], m = vdup_n_u8(255);
        uint16x8_t zn = vdupq_n_u16(0);
        uint32_t *f = fb + i;
        uint16_t *z = zp;
        int c;
        if (step_mask)
            for (c = 0; c < 8; c++)
                if (step_mask >> c & 1) {
                    C[c] = vqmovn_u16(vcombine_u16(vqmovun_s32(vshrq_n_s32(c0[c], 16)), vqmovun_s32(vshrq_n_s32(vaddq_s32(c0[c], d4[c]), 16))));
                    c0[c] = vaddq_s32(c0[c], d8[c]);
                }
        if (n - i < 8) { /* the last few in a copy */
            for (c = 0; c < 8; c++) { fr[c] = c < n - i ? f[c] : 0; if (ztest) zr[c] = c < n - i ? z[c] : 0; }
            f = fr; z = zr;
        }
        T = vld4_u8((const uint8_t *)(tx + i));
        D = vld4_u8((const uint8_t *)f);
        if (texa) T.val[0] = T.val[1] = T.val[2] = T.val[3];
        for (c = 0; c < 3 + (alpha && a_tex); c++) {
            const uint8x8_t S = C[c], K = C[4 + c], d = ys_d255(vmull_u8(vabd_u8(S, K), T.val[c]));
            F[c] = vbsl_u8(vcge_u8(S, K), vadd_u8(K, d), vsub_u8(K, d));
        }
        if (ztest) {
            zn = vcombine_u16(vqshrun_n_s32(Z, 8), vqshrun_n_s32(vaddq_s32(Z, Z4), 8));
            m = vmovn_u16(vcleq_u16(zn, vqaddq_u16(vld1q_u16(z), zb)));
            Z = vaddq_s32(Z, Z8);
        }
        if (alpha) {
            const uint8x8_t fa = a_tex ? F[3] : C[3];
            m = vand_u8(m, vcge_u8(fa, vmin));
            if (blim) { /* under blim it is blended; 255 blends to itself */
                const uint8x8_t ia = vmvn_u8(fa);
                for (c = 0; c < 3; c++) F[c] = ys_d255(vmlal_u8(vmull_u8(F[c], fa), D.val[c], ia));
            }
        }
        for (c = 0; c < 3; c++) D.val[c] = vbsl_u8(m, F[c], D.val[c]);
        D.val[3] = vorr_u8(D.val[3], m);
        vst4_u8((uint8_t *)f, D);
        if (ztest && dmask) vst1q_u16(z, vbslq_u16(vreinterpretq_u16_s16(vmovl_s8(vreinterpret_s8_u8(m))), zn, vld1q_u16(z)));
        if (n - i < 8) for (c = 0; c < n - i; c++) { fb[i + c] = fr[c]; if (ztest && dmask) zp[c] = zr[c]; }
    }
}
