/* The rows of a textured triangle, eight pixels at a time (included by gfx_soft.c after cm_row_lean_v and t2_row, whose rows these
 * are; DKR_ROW8=0: those functions'). After Star Fox 64's hh_row8.h.
 *
 * The lean rows make one pixel after the other: on the Cortex-A7 nearly every instruction of a pixel waits for the one before it.
 * Here eight pixels go side by side, a colour a register (vld4 / vst4):
 *   - depths: eight compared at once; where none passes, nothing else is done;
 *   - texels: a magnified texture stays in one cell (the same four texels) for many pixels, then only the weights differ. Eight pixels
 *     over up to seven columns and two rows of cells take theirs from two or three pieces of the texture's lines, eight texels each, by
 *     a table lookup. Else (across a repeated texture's side, or drawn smaller) each pixel's two pairs are loaded;
 *   - lerps, products and the blend are the lean rows' to the bit: a (256 - f) + b f as a << 8 + b f - a f (mod 2^16, the sum is
 *     0..65280), (m + 1 + (m >> 8)) >> 8 as shift-accumulate and add-narrow-high;
 *   - the water's two textures are read at the same place with the same weights: one set of indices does.
 * A span (16 pixels) has the same set-up from the same floats, so every pixel gets the same numbers: the same picture. */
#define ROW8_D255(m) ({ const uint16x8_t m_ = (m); vaddhn_u16(vsraq_n_u16(m_, m_, 8), one); })
/* a + (b - a) f >> 8 */
#define ROW8_LERP(a, b, f) vshrn_n_u16(vmlsl_u8(vmlal_u8(vshll_n_u8(a, 8), b, f), a, f), 8)
/* the same from a << 8 and b - a of the one cell, f in 16 bits */
#define ROW8_CELL(A8, BA, ch) vshrn_n_u16(vreinterpretq_u16_s16(vmlaq_lane_s16(vdupq_lane_s16(A8, ch), f16, BA, ch)), 8)
static const uint8_t kRow8Tail[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0 };
static int sRow8 SAVESTATE_EXCLUDE = -1, sRow8Min SAVESTATE_EXCLUDE = 6; /* rows shorter than this stay on the old ones: the set-up costs more than it saves */
static bool row8_on(void) {
    if (__builtin_expect(sRow8 < 0, 0)) { const char *e = getenv("DKR_ROW8"), *m = getenv("DKR_ROW8MIN"); sRow8 = !(e && e[0] == '0'); if (m && m[0]) sRow8Min = atoi(m); }
    return sRow8;
}
enum { ROW8_NORMAL, ROW8_WATER, ROW8_WATERSOLID };
/* ALPHA: tested and blended; ZT: depth tested; SM: the shade changes along the row; FOGV: 0 no fog, 1 CmTri.fog says; MASK: the deferred
 * sky, only where nothing is drawn; PAIR: two textures (t2_water). room: pixels to the target's right edge. A: { b, g, r, a }, B: { z, u/w,
 * v/w, 1/w } at the row's first pixel, rw: 1 / (1/w) there. */
static inline __attribute__((always_inline)) void
row8_body(const CmTri *T, uint32_t *fb, uint16_t *zp, int n, int room, float32x4_t C, float32x4_t P, const float rw0,
          const int ALPHA, const int ZT, const int SM, const int FOGV, const int MASK, const int PAIR) {
    static const int32_t k0123_[4] = { 0, 1, 2, 3 };
    const uint16x8_t one = vdupq_n_u16(1);
    const uint32_t *const px32 = (const uint32_t *)T->px, *const pw32 = (const uint32_t *)T->px1;
    const int tw = T->w, th = T->h, ws = T->ws, wt = T->wt, mu = T->mu, mv = T->mv;
    const float32x4_t tsz = { T->ftw, T->fth, T->ftw, T->fth };
    const int32x4_t k0123 = vld1q_s32(k0123_);
    const bool rr = PAIR || (ws == WRAP_REPEAT && wt == WRAP_REPEAT && mu >= 0 && mv >= 0), persp = T->persp, ps = SM && T->ps;
    const int amode = T->amode;
    const bool ablend = PAIR || T->ablend != 0, fog = FOGV && T->fog, dmask = ZT && T->dmask;
    const bool opaque = !ALPHA && !MASK;
    const int32x4_t zr = vmulq_n_s32(k0123, T->zdq), z4 = vdupq_n_s32((int32_t)((uint32_t)T->zdq * 4u));
    const float32x4_t DA = T->da, DB = T->db;
    const AlphaRows *const arows = ALPHA && !PAIR ? T->arows : NULL;
    int32x4_t dacc = T->dacc;
    int zsk = ZT ? tZsk : 0;
    uint8x8_t Sb = vdup_n_u8(255), Sg = Sb, Sr = Sb, Sa = Sb;
    int32_t bk_u = INT32_MIN, bk_v = 0; /* the cell in hand */
    int16x4_t A8 = vdup_n_s16(0), C8 = A8, BA = A8, DC = A8;
    if (!SM) {
        const uint8x8_t s = vqmovn_u16(vcombine_u16(vqshrun_n_s32(vcvtq_n_s32_f32(C, 16), 16), vdup_n_u16(0)));
        Sb = vdup_lane_u8(s, 0); Sg = vdup_lane_u8(s, 1); Sr = vdup_lane_u8(s, 2); Sa = vdup_lane_u8(s, 3);
    }
    /* {u / w, v / w} at the span's start, their steps, and u, v there: this span's end is the next one's start */
    const float32x2_t duvw = vget_low_f32(vextq_f32(DB, DB, 1));
    float rw = rw0;
    float32x2_t uvA = vget_low_f32(vextq_f32(P, P, 1));
    if (persp) uvA = vmul_n_f32(uvA, rw);
/* the shade of the eight, one colour */
#define ROW8_SHADE(ch) ({ const int32x4_t s0 = vmlaq_lane_s32(vdupq_lane_s32(ch < 2 ? vget_low_s32(acc) : vget_high_s32(acc), ch & 1), k0123, ch < 2 ? vget_low_s32(dacc) : vget_high_s32(dacc), ch & 1); \
        const int32x4_t s4 = vdupq_lane_s32(vshl_n_s32(ch < 2 ? vget_low_s32(dacc) : vget_high_s32(dacc), 2), ch & 1); \
        vqmovn_u16(vcombine_u16(vqshrun_n_s32(s0, 16), vqshrun_n_s32(vaddq_s32(s0, s4), 16))); })
    while (n > 0) {
        const int span = n > PERSP_SPAN ? PERSP_SPAN : n;
        const float fspan = (float)span;
        const float32x4_t fsv = vdupq_n_f32(fspan);
        const float32x4_t Pn = vmlaq_f32(P, DB, fsv);
        const float32x2_t uvw_b = vget_low_f32(vextq_f32(Pn, Pn, 1));
        float rw_b = 0.0f;
        float32x2_t uvB = uvw_b;
        int32x4_t Z = zr;
        if (persp) {
            const float sw_b = vgetq_lane_f32(Pn, 3);
            rw_b = (sw_b > 1e-12f) ? 1.0f / sw_b : 0.0f;
            uvB = vmul_n_f32(uvw_b, rw_b);
        }
        if (ZT) {
            const float32x2_t zc = vmin_f32(vmax_f32(vdup_lane_f32(vget_low_f32(P), 0), vdup_n_f32(-1.0f)), vdup_n_f32(2.0f));
            const int32x2_t zqv = vcvt_s32_f32(vmul_n_f32(zc, 65535.0f * 256.0f));
            Z = vaddq_s32(vdupq_lane_s32(zqv, 0), zr);
            if (zsk > 0 && span >= 8) { /* DKR_ZSKIP: the span behind the depth buffer all along (cm_row_lean_v) */
                const int32_t zq = vget_lane_s32(zqv, 0);
                const int uz0 = clamp16_sh8(zq), uz1 = clamp16_sh8(zq + (span - 1) * T->zdq);
                const uint16x8_t m8 = vmaxq_u16(vld1q_u16(zp), vld1q_u16(zp + span - 8));
                uint16x4_t m4 = vmax_u16(vget_low_u16(m8), vget_high_u16(m8));
                m4 = vpmax_u16(m4, m4); m4 = vpmax_u16(m4, m4);
                if ((uz0 < uz1 ? uz0 : uz1) > (int)vget_lane_u16(m4, 0) + T->zbias) {
                    zsk = 4; fb += span; zp += span; room -= span;
                    goto spanend;
                }
                zsk--;
            }
        }
        if (MASK && span_drawn(fb, span)) { fb += span; room -= span; goto spanend; }
        {
        float32x2_t duv = duvw;
        if (persp) {
            duv = vsub_f32(uvB, uvA);
            if (span == PERSP_SPAN) duv = vmul_n_f32(duv, 1.0f / PERSP_SPAN);
            else duv = (float32x2_t){ vget_lane_f32(duv, 0) / fspan, vget_lane_f32(duv, 1) / fspan };
        }
        const int32x4_t tq = vcvtq_n_s32_f32(vminq_f32(vmaxq_f32(vmulq_f32(vcombine_f32(uvA, duv), tsz), vdupq_n_f32(-16000.0f)), vdupq_n_f32(16000.0f)), 16);
        int32_t su, sv, duf, dvf;
        __asm__("vmov %0, %1, %e4\n\tvmov %2, %3, %f4" : "=r"(su), "=r"(sv), "=r"(duf), "=r"(dvf) : "w"(tq));
        if (arows && span_clear(arows, su, sv, duf, dvf, span, ws, wt)) {
            SK_SPANS++; SK_PX += (uint64_t)span; fb += span; zp += span; room -= span;
            goto spanend;
        }
        su -= 0x8000; sv -= 0x8000;
        const bool slow = (uint32_t)(duf + 0xFFFF) <= 0x1FFFEu && (uint32_t)(dvf + 0xFFFF) <= 0x1FFFEu; /* less than a texel a pixel */
        const int32x4_t rU = vmulq_n_s32(k0123, duf), rV = vmulq_n_s32(k0123, dvf);
        const int32x4_t rU4 = vaddq_s32(rU, vdupq_n_s32((int32_t)((uint32_t)duf * 4u))), rV4 = vaddq_s32(rV, vdupq_n_s32((int32_t)((uint32_t)dvf * 4u)));
        int32x4_t acc = zr;
        if (SM) {
            float32x4_t cq = C;
            if (ps) { cq = vmulq_n_f32(C, rw); dacc = ps_dacc(cq, vmulq_n_f32(vmlaq_f32(C, DA, fsv), rw_b), span, fspan); }
            acc = vcvtq_n_s32_f32(cq, 16);
        }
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
                keep = vand_u8(keep, vmovn_u16(vcleq_u16(uz, vqaddq_u16(zold, vdupq_n_u16((uint16_t)T->zbias)))));
                __asm__("vmov %0, %1, %P2" : "=r"(m0), "=r"(m1) : "w"(keep));
                if ((m0 | m1) == 0) goto next;
            }
            {
                uint8x8_t B, G, R, A = vdup_n_u8(255), FA = A;
                uint8x8_t B2 = A, G2 = A, R2 = A; /* PAIR: the second texture's */
                uint8x8x4_t old;
                if (MASK) {
                    old = vld4_u8((const uint8_t *)fo);
                    keep = vand_u8(keep, vceq_u8(old.val[3], vdup_n_u8(0)));
                    __asm__("vmov %0, %1, %P2" : "=r"(m0), "=r"(m1) : "w"(keep));
                    if ((m0 | m1) == 0) goto next;
                }
                if (SM && (ALPHA || FOGV)) Sa = ROW8_SHADE(3);
                {
                    const int last = left < 8 ? left - 1 : 7;
                    int32_t u0 = su, v0 = sv; /* what the coordinates below count from */
                    int col = 0, line = 0, over = -1; /* the pieces of the lines: where, and how many lines of cells more than one */
                    bool side = false; /* some of the columns are past a clamped side */
                    if (slow) {
                        const int32_t se = su + duf * last, te = sv + dvf * last; /* the last pixel's */
                        if (!PAIR && (((uint32_t)(su ^ se) | (uint32_t)(sv ^ te)) >> 16) == 0) over = -2; /* all in one cell */
                        else {
                            const int i0 = (su < se ? su : se) >> 16, i1 = (su < se ? se : su) >> 16, j0 = (sv < te ? sv : te) >> 16, j1 = (sv < te ? te : sv) >> 16;
                            if (tw >= 8 && i1 - i0 <= 6 && j1 - j0 <= 1) {
                                bool in = true;
                                int at = i0;
                                if (ws == WRAP_REPEAT && mu >= 0) { col = i0 & mu; in = col + (i1 - i0) < mu; }
                                else if (i0 >= 0 && i1 + 1 < tw) col = i0;
                                else if (ws == WRAP_CLAMP && i0 > -64 && i1 < tw + 64) { col = i0 < 0 ? 0 : i0 >= tw ? tw - 1 : i0; at = col; side = true; }
                                else in = false;
                                if (in) {
                                    const int more = col + 8 > tw ? col + 8 - tw : 0; /* eight texels from there: not past the line's end */
                                    col -= more; u0 = su - (int32_t)((uint32_t)(at - more) << 16); v0 = sv - (int32_t)((uint32_t)j0 << 16); line = j0; over = j1 - j0;
                                }
                            }
                        }
                    }
                    /* the weights: bits 8 to 15; above them, from the pieces' first texel on, the texel */
                    const int32x4_t du = vdupq_n_s32(u0), dv = vdupq_n_s32(v0);
                    const uint16x8_t U = vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(du, rU), 8)), vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(du, rU4), 8)));
                    const uint16x8_t V = vcombine_u16(vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(dv, rV), 8)), vreinterpret_u16_s16(vshrn_n_s32(vaddq_s32(dv, rV4), 8)));
                    const uint8x8_t fu = vmovn_u16(U), fv = vmovn_u16(V);
/* the pixels' alphas: which pass. (amode 3: CmTri.fga times the texel's) */
#define ROW8_PASS do {                                                                                          \
                        FA = amode == 0 ? ROW8_D255(vmull_u8(A, Sa)) : amode == 1 ? A : Sa;                    \
                        if (fog && T->fga >= 0) { FA = vdup_n_u8((uint8_t)T->fga); if (amode == 3) FA = ROW8_D255(vmull_u8(A, FA)); } \
                        keep = vand_u8(keep, vcge_u8(FA, vdup_n_u8((uint8_t)T->amin)));                       \
                        if (arows) { uint32_t k0, k1; __asm__("vmov %0, %1, %P2" : "=r"(k0), "=r"(k1) : "w"(keep)); if ((k0 | k1) == 0) goto next; } \
                    } while (0)
                    if (!PAIR && over == -2) {
                        if ((su >> 16) != bk_u || (sv >> 16) != bk_v) {
                            int iu0, iu1, b0, b1;
                            bk_u = su >> 16; bk_v = sv >> 16;
                            if (rr) { iu0 = bk_u & mu; iu1 = (bk_u + 1) & mu; b0 = (bk_v & mv) * tw; b1 = ((bk_v + 1) & mv) * tw; }
                            else { iu0 = wrapf(bk_u, tw, ws, mu); iu1 = wrapf(bk_u + 1, tw, ws, mu); b0 = wrapf(bk_v, th, wt, mv) * tw; b1 = wrapf(bk_v + 1, th, wt, mv) * tw; }
                            const uint8x8_t ac = vreinterpret_u8_u32(vld1_lane_u32(px32 + b1 + iu0, vld1_dup_u32(px32 + b0 + iu0), 1));
                            const uint8x8_t bd = vreinterpret_u8_u32(vld1_lane_u32(px32 + b1 + iu1, vld1_dup_u32(px32 + b0 + iu1), 1));
                            const int16x8_t h = vreinterpretq_s16_u16(vshll_n_u8(ac, 8)), d = vreinterpretq_s16_u16(vsubl_u8(bd, ac));
                            A8 = vget_low_s16(h); C8 = vget_high_s16(h); BA = vget_low_s16(d); DC = vget_high_s16(d);
                        }
                        const int16x8_t f16 = vreinterpretq_s16_u16(vmovl_u8(fu));
                        if (ALPHA) { const uint8x8_t t = ROW8_CELL(A8, BA, 3), b = ROW8_CELL(C8, DC, 3); A = ROW8_LERP(t, b, fv); ROW8_PASS; }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 0), b = ROW8_CELL(C8, DC, 0); B = ROW8_LERP(t, b, fv); }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 1), b = ROW8_CELL(C8, DC, 1); G = ROW8_LERP(t, b, fv); }
                        { const uint8x8_t t = ROW8_CELL(A8, BA, 2), b = ROW8_CELL(C8, DC, 2); R = ROW8_LERP(t, b, fv); }
                    } else if (over >= 0) {
#define ROW8_LINE(k) ((rr ? (line + (k)) & mv : wrapf(line + (k), th, wt, mv)) * tw + col)
                        const int l0 = ROW8_LINE(0), l1 = ROW8_LINE(1), l2 = over ? ROW8_LINE(2) : 0;
                        const uint8x8x4_t r0 = vld4_u8((const uint8_t *)(px32 + l0)), r1 = vld4_u8((const uint8_t *)(px32 + l1));
                        uint8x8_t i0 = vshrn_n_u16(U, 8), i1 = vadd_u8(i0, vdup_n_u8(1));
                        if (side) { /* past a clamped side: its last texel */
                            const int8x8_t lo = vdup_n_s8((int8_t)-col), hi = vdup_n_s8((int8_t)(tw - 1 - col > 7 ? 7 : tw - 1 - col));
                            i0 = vreinterpret_u8_s8(vmin_s8(vmax_s8(vreinterpret_s8_u8(i0), lo), hi)); i1 = vreinterpret_u8_s8(vmin_s8(vmax_s8(vreinterpret_s8_u8(i1), lo), hi));
                        }
                        if (over == 0) {
#define ROW8_LINES(r0, r1, ch) ({ const uint8x8_t a_ = vtbl1_u8(r0.val[ch], i0), b_ = vtbl1_u8(r0.val[ch], i1), c_ = vtbl1_u8(r1.val[ch], i0), d_ = vtbl1_u8(r1.val[ch], i1); \
                            const uint8x8_t t_ = ROW8_LERP(a_, b_, fu), u_ = ROW8_LERP(c_, d_, fu); ROW8_LERP(t_, u_, fv); })
                            if (ALPHA) { A = ROW8_LINES(r0, r1, 3); ROW8_PASS; }
                            B = ROW8_LINES(r0, r1, 0); G = ROW8_LINES(r0, r1, 1); R = ROW8_LINES(r0, r1, 2);
                            if (PAIR) {
                                const uint8x8x4_t q0 = vld4_u8((const uint8_t *)(pw32 + l0)), q1 = vld4_u8((const uint8_t *)(pw32 + l1));
                                B2 = ROW8_LINES(q0, q1, 0); G2 = ROW8_LINES(q0, q1, 1); R2 = ROW8_LINES(q0, q1, 2);
                            }
#undef ROW8_LINES
                        } else {
                            const uint8x8x4_t r2 = vld4_u8((const uint8_t *)(px32 + l2));
                            const uint8x8_t down = vshl_n_u8(vshrn_n_u16(V, 8), 3); /* the pixel's line of cells: 8 texels on */
                            i0 = vadd_u8(i0, down); i1 = vadd_u8(i1, down);
#define ROW8_LINES(r0, r1, r2, ch) ({ const uint8x8x2_t h_ = {{ r0.val[ch], r1.val[ch] }}, l_ = {{ r1.val[ch], r2.val[ch] }}; \
                            const uint8x8_t a_ = vtbl2_u8(h_, i0), b_ = vtbl2_u8(h_, i1), c_ = vtbl2_u8(l_, i0), d_ = vtbl2_u8(l_, i1); \
                            const uint8x8_t t_ = ROW8_LERP(a_, b_, fu), u_ = ROW8_LERP(c_, d_, fu); ROW8_LERP(t_, u_, fv); })
                            if (ALPHA) { A = ROW8_LINES(r0, r1, r2, 3); ROW8_PASS; }
                            B = ROW8_LINES(r0, r1, r2, 0); G = ROW8_LINES(r0, r1, r2, 1); R = ROW8_LINES(r0, r1, r2, 2);
                            if (PAIR) {
                                const uint8x8x4_t q0 = vld4_u8((const uint8_t *)(pw32 + l0)), q1 = vld4_u8((const uint8_t *)(pw32 + l1)), q2 = vld4_u8((const uint8_t *)(pw32 + l2));
                                B2 = ROW8_LINES(q0, q1, q2, 0); G2 = ROW8_LINES(q0, q1, q2, 1); R2 = ROW8_LINES(q0, q1, q2, 2);
                            }
#undef ROW8_LINES
                        }
#undef ROW8_LINE
                    } else {
                        /* each pixel's pairs of texels, the upper row's and the lower one's: p[2 i], p[2 i + 1] left and right */
                        uint32_t p[32] __attribute__((aligned(16))), w[32] __attribute__((aligned(16)));
                        uint32_t u = (uint32_t)su, v = (uint32_t)sv;
                        if (rr) for (int i = 0; i < 16; i += 2, u += (uint32_t)duf, v += (uint32_t)dvf) {
                            const int iu = ((int32_t)u >> 16) & mu, b0 = (((int32_t)v >> 16) & mv) * tw + iu, b1 = ((((int32_t)v >> 16) + 1) & mv) * tw + iu;
                            if (__builtin_expect(iu != mu, 1)) {
                                vst1_u32(p + i, vld1_u32(px32 + b0)); vst1_u32(p + 16 + i, vld1_u32(px32 + b1));
                                if (PAIR) { vst1_u32(w + i, vld1_u32(pw32 + b0)); vst1_u32(w + 16 + i, vld1_u32(pw32 + b1)); }
                            } else {
                                p[i] = px32[b0]; p[i + 1] = px32[b0 - mu]; p[i + 16] = px32[b1]; p[i + 17] = px32[b1 - mu];
                                if (PAIR) { w[i] = pw32[b0]; w[i + 1] = pw32[b0 - mu]; w[i + 16] = pw32[b1]; w[i + 17] = pw32[b1 - mu]; }
                            }
                        } else for (int i = 0; i < 16; i += 2, u += (uint32_t)duf, v += (uint32_t)dvf) {
                            const int iu0 = wrapf((int32_t)u >> 16, tw, ws, mu), iu1 = wrapf(((int32_t)u >> 16) + 1, tw, ws, mu);
                            const int b0 = wrapf((int32_t)v >> 16, th, wt, mv) * tw, b1 = wrapf(((int32_t)v >> 16) + 1, th, wt, mv) * tw;
                            p[i] = px32[b0 + iu0]; p[i + 1] = px32[b0 + iu1]; p[i + 16] = px32[b1 + iu0]; p[i + 17] = px32[b1 + iu1];
                        }
                        /* the weights the same way: twice each, then the pairs' lerp */
#define ROW8_PAIRS(t, b, x0, x1, x2, x3, ch) ({ const uint8x8x2_t t_ = vuzp_u8(x0.val[ch], x1.val[ch]), b_ = vuzp_u8(x2.val[ch], x3.val[ch]); \
                            t = ROW8_LERP(t_.val[0], t_.val[1], fu); b = ROW8_LERP(b_.val[0], b_.val[1], fu); ROW8_LERP(t, b, fv); })
                        uint8x8_t t, b;
                        {
                            const uint8x8x4_t x0 = vld4_u8((const uint8_t *)p), x1 = vld4_u8((const uint8_t *)(p + 8)), x2 = vld4_u8((const uint8_t *)(p + 16)), x3 = vld4_u8((const uint8_t *)(p + 24));
                            if (ALPHA) { A = ROW8_PAIRS(t, b, x0, x1, x2, x3, 3); ROW8_PASS; }
                            B = ROW8_PAIRS(t, b, x0, x1, x2, x3, 0); G = ROW8_PAIRS(t, b, x0, x1, x2, x3, 1); R = ROW8_PAIRS(t, b, x0, x1, x2, x3, 2);
                        }
                        if (PAIR) {
                            const uint8x8x4_t x0 = vld4_u8((const uint8_t *)w), x1 = vld4_u8((const uint8_t *)(w + 8)), x2 = vld4_u8((const uint8_t *)(w + 16)), x3 = vld4_u8((const uint8_t *)(w + 24));
                            B2 = ROW8_PAIRS(t, b, x0, x1, x2, x3, 0); G2 = ROW8_PAIRS(t, b, x0, x1, x2, x3, 1); R2 = ROW8_PAIRS(t, b, x0, x1, x2, x3, 2);
                        }
#undef ROW8_PAIRS
                    }
                }
                if (SM) { Sb = ROW8_SHADE(0); Sg = ROW8_SHADE(1); Sr = ROW8_SHADE(2); }
                if (PAIR == ROW8_WATER) { /* the first where the shade is 0, the second where it is 255 */
                    B = ROW8_D255(vmlal_u8(vmull_u8(B, vmvn_u8(Sb)), B2, Sb)); G = ROW8_D255(vmlal_u8(vmull_u8(G, vmvn_u8(Sg)), G2, Sg)); R = ROW8_D255(vmlal_u8(vmull_u8(R, vmvn_u8(Sr)), R2, Sr));
                } else if (PAIR) { /* rounded towards the first, then the tint */
                    const uint8x8_t m = vmovn_u16(vcombine_u16(T->t2m, T->t2m));
#define ROW8_TOWARDS(X, X2, S, k) do { const uint8x8_t q = ROW8_D255(vmull_u8(vabd_u8(X2, X), S)); X = ROW8_D255(vmull_u8(vbsl_u8(vcge_u8(X2, X), vadd_u8(X, q), vsub_u8(X, q)), vdup_lane_u8(m, k))); } while (0)
                    ROW8_TOWARDS(B, B2, Sb, 0); ROW8_TOWARDS(G, G2, Sg, 1); ROW8_TOWARDS(R, R2, Sr, 2);
#undef ROW8_TOWARDS
                } else { B = ROW8_D255(vmull_u8(B, Sb)); G = ROW8_D255(vmull_u8(G, Sg)); R = ROW8_D255(vmull_u8(R, Sr)); }
                if (FOGV && fog) {
                    const uint8x8_t ns = vmvn_u8(Sa), fc = vmovn_u16(vcombine_u16(T->fogc, T->fogc));
                    B = ROW8_D255(vmlal_u8(vmull_u8(B, ns), Sa, vdup_lane_u8(fc, 0)));
                    G = ROW8_D255(vmlal_u8(vmull_u8(G, ns), Sa, vdup_lane_u8(fc, 1)));
                    R = ROW8_D255(vmlal_u8(vmull_u8(R, ns), Sa, vdup_lane_u8(fc, 2)));
                }
                if (opaque && (m0 & m1) == ~0u) { /* all eight are written */
                    old.val[0] = B; old.val[1] = G; old.val[2] = R; old.val[3] = vdup_n_u8(255);
                    vst4_u8((uint8_t *)fo, old);
                    if (dmask) vst1q_u16(zo, uz);
                } else {
                    if (!MASK) old = vld4_u8((const uint8_t *)fo);
                    if (ALPHA && ablend) {
                        const uint8x8_t N = vmvn_u8(FA);
                        B = ROW8_D255(vmlal_u8(vmull_u8(B, FA), old.val[0], N));
                        G = ROW8_D255(vmlal_u8(vmull_u8(G, FA), old.val[1], N));
                        R = ROW8_D255(vmlal_u8(vmull_u8(R, FA), old.val[2], N));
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
            if (SM) acc = vaddq_s32(acc, vshlq_n_s32(dacc, 3));
        }
        }
    spanend:
        if (SM) C = vmlaq_f32(C, DA, fsv);
        P = Pn; uvA = uvB; rw = rw_b;
        n -= span;
    }
    if (ZT) tZsk = zsk; /* the triangle's run of misses, for its next row */
}
#undef ROW8_SHADE
#undef ROW8_PASS
#undef ROW8_CELL
#undef ROW8_LERP
#undef ROW8_D255
#define ROW8_FN(N, AL, ZT, SM, FOG, MASK, PAIR) static void __attribute__((noinline)) N(const CmTri *T, uint32_t *fb, uint16_t *zp, int n, int room, float32x4_t A, float32x4_t B, float rw) \
    { row8_body(T, fb, zp, n, room, A, B, rw, AL, ZT, SM, FOG, MASK, PAIR); }
ROW8_FN(row8_oz, 0, 1, 0, 0, 0, 0)  ROW8_FN(row8_ozs, 0, 1, 1, 0, 0, 0)  ROW8_FN(row8_ozf, 0, 1, 1, 1, 0, 0)
ROW8_FN(row8_bz, 1, 1, 0, 0, 0, 0)  ROW8_FN(row8_bzs, 1, 1, 1, 1, 0, 0)
ROW8_FN(row8_o, 0, 0, 1, 1, 0, 0)   ROW8_FN(row8_b, 1, 0, 1, 1, 0, 0)
ROW8_FN(row8_sky, 0, 0, 1, 0, 1, 0)
ROW8_FN(row8_w, 1, 1, 1, 0, 0, ROW8_WATER) ROW8_FN(row8_wo, 0, 1, 1, 0, 0, ROW8_WATERSOLID)
#undef ROW8_FN
/* a triangle's rows, or NULL: as before. tgt: TR_*; flat: one shade */
static Row8Fn row8_pick(const CmTri *T, int tgt, bool flat) {
    if (!row8_on() || T->amin > 255 || T->fga > 255) return NULL;
    flat = flat && !T->ps;
    if (tgt == TR_T2) return T->alpha ? row8_w : row8_wo;
    if (tgt == TR_LEAN) return T->alpha ? (flat && !T->fog ? row8_bz : row8_bzs) : T->fog ? row8_ozf : flat ? row8_oz : row8_ozs;
    if (tgt == TR_LEANNOZ) return T->alpha ? row8_b : row8_o;
    return NULL;
}
/* The rows' ends, the three edges as the lanes of one vector (as in Star Fox 64; the fourth lane is an edge that is always passed). The scalar code takes one to three divisions a row and compares that each wait for their flags. Here an edge's
 * crossing -b / d is b (-1 / d) in 16.16: off by a few 1e-5 of a pixel at most, so it can only disagree where the crossing is that near
 * a whole pixel. Such a row (near), and one whose first pixel fails the test (neg), is left to the scalar code: the same ends.
 * With DKR_ROW8 as well. */
#define ROW8_ENDS 16
typedef struct { float32x4_t ec, ex, ey, inv, wdx, nrd, bias; uint32x4_t lm; int32x4_t nw; } Row8Tri;
typedef struct { float w[4]; int32_t xs, xe; uint32_t near, neg; } Row8End; /* the first pixel, minus the one past the last, from the box's left; the edges' values there */
static bool row8_tri(Row8Tri *k, const float *ec, const float *ex, const float *ey, const float *d, float inv, int width) {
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
static void __attribute__((noinline)) row8_ends(const Row8Tri *k, int y0, int n, Row8End *o) {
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
