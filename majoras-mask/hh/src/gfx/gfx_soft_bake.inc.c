/* Two textures made into one, eight texels at a time (included by gfx_soft.c; the same file in Ocarina of Time and Majora's
 * Mask). gfx_soft_blend_textures and gfx_soft_eval_texels both come down to, per channel, (a - b) * c / 255 + d with every
 * operand one of the two texels' channels or a constant; their NEON loops did one texel at a time (a table look-up, 32-bit
 * products): 60 to 110 cycles a texel, 7 million for the two 256x256 grounds of Termina Field. Here the two texels' rows are laid
 * out first (tile 1 filtered if it is coarser, in runs that share their two source texels), then eight texels are split into their
 * channels: |a - b| * c in 16 bits, floor(x / 255) = (x + 1 + (x >> 8)) >> 8 (exact for x <= 65025, tools' tpe_test compares the
 * whole of it), and the result added or taken off with saturation, which is the RDP's clamp. The same texels.
 * OOT_BAKE8=0: the loops as before. */
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#define BK_W (BLEND_MAXW + 16)
static uint32_t sBk0[BK_W] SAVESTATE_EXCLUDE, sBk1[BK_W] SAVESTATE_EXCLUDE, sBkV[2][BK_W] SAVESTATE_EXCLUDE;

/* n texels of a texture's row, 32-bit */
static void bk_row(uint32_t *d, const void *px, bool is16, int at, int n) {
    if (!is16) { memcpy(d, (const uint32_t *)px + at, (size_t)n * 4); return; }
    const uint16_t *s = (const uint16_t *)px + at;
    for (; n >= 8; n -= 8, s += 8, d += 8) { /* unpack5551 */
        const uint16x8_t c = vld1q_u16(s);
        const uint8x8_t r = vshl_n_u8(vmovn_u16(c), 3), g = vshrn_n_u16(c, 2), b = vshrn_n_u16(c, 7);
        uint8x8x4_t o;
        o.val[0] = vsri_n_u8(b, b, 5); o.val[1] = vsri_n_u8(g, g, 5); o.val[2] = vsri_n_u8(r, r, 5);
        o.val[3] = vmovn_u16(vreinterpretq_u16_s16(vshrq_n_s16(vreinterpretq_s16_u16(c), 15)));
        vst4_u8((uint8_t *)d, o);
    }
    for (; n > 0; n--) *d++ = texel_at(s++, true, 0);
}
/* d[i] = hh_lerp_argb(a[i], b[i], w), 0 < w < 256 */
static void bk_vlerp(uint32_t *d, const uint32_t *a, const uint32_t *b, int w, int n) {
    const uint8x8_t q = vdup_n_u8((uint8_t)w), iq = vdup_n_u8((uint8_t)(255 - w));
    for (int i = 0; i < n; i += 2) { /* (rows have room past their end) */
        const uint8x8_t x = vreinterpret_u8_u32(vld1_u32(a + i)), y = vreinterpret_u8_u32(vld1_u32(b + i));
        vst1_u32(d + i, vreinterpret_u32_u8(vshrn_n_u16(vaddw_u8(vmlal_u8(vmull_u8(x, iq), y, q), x), 8)));
    }
}
/* Tile 1's columns: taps and weights per output texel (hh_tile_taps), in groups of g neighbours with the same two taps */
typedef struct { const int *a, *b, *w; int head, g, n, seq; } BkCols; /* n: texels made, the row repeats after them */
/* the column of texel 0 if the row reads neighbours one by one (round its end), else -1; and such a row */
static int bk_seq(const int *c, int W, int w1) {
    for (int x = 1; x < W; x++) if (c[x] != (c[x - 1] + 1 == w1 ? 0 : c[x - 1] + 1)) return -1;
    return c[0];
}
static uint32_t sBkQ[BK_W] SAVESTATE_EXCLUDE; /* the weights, one in all four bytes */
static void bk_cols_setup(BkCols *C, const int *a, const int *b, const int *w, int W, int per) {
    C->a = a; C->b = b; C->w = w;
    C->n = per > 0 && per < W ? per : W;
    int head = 0, g = 4;
    while (head + 1 < C->n && a[head] == a[head + 1]) head++;
    head = (head + 1) & 3; /* where the runs begin, modulo 4 */
    for (int i = head; g > 1 && i + g <= C->n; i += g)
        for (int j = 1; j < g; j++) if (a[i + j] != a[i] || b[i + j] != b[i]) { g >>= 1; head &= g - 1; i = head - g; break; }
    C->head = g > 1 ? head : 0; C->g = g; C->seq = -1;
    for (int i = 0; i < C->n; i++) sBkQ[i] = (uint32_t)w[i] * 0x01010101u;
}
static const uint32_t *bk_repeat(uint32_t *d, const uint32_t *s, int n, int W);
static void bk_hlerp(uint32_t *d, const uint32_t *v, const BkCols *C, int W) {
    const int *const ca = C->a, *const cb = C->b, *const cw = C->w; const int n = C->n;
    int x = 0;
    for (; x < C->head; x++) d[x] = hh_lerp_argb(v[ca[x]], v[cb[x]], cw[x]);
    if (C->g == 4) {
        for (; x + 4 <= n; x += 4) {
            const uint32x2_t a = vld1_dup_u32(v + ca[x]), b = vld1_dup_u32(v + cb[x]);
            const uint8x16_t w = vreinterpretq_u8_u32(vld1q_u32(sBkQ + x)), iw = vmvnq_u8(w);
            const uint8x8_t A = vreinterpret_u8_u32(a), B = vreinterpret_u8_u32(b);
            const uint8x8_t l = vshrn_n_u16(vaddw_u8(vmlal_u8(vmull_u8(A, vget_low_u8(iw)), B, vget_low_u8(w)), A), 8);
            const uint8x8_t h = vshrn_n_u16(vaddw_u8(vmlal_u8(vmull_u8(A, vget_high_u8(iw)), B, vget_high_u8(w)), A), 8);
            vst1q_u32(d + x, vreinterpretq_u32_u8(vcombine_u8(l, h)));
        }
    } else if (C->g == 2) {
        for (; x + 2 <= n; x += 2) {
            const uint8x8_t A = vreinterpret_u8_u32(vld1_dup_u32(v + ca[x])), B = vreinterpret_u8_u32(vld1_dup_u32(v + cb[x]));
            const uint8x8_t w = vreinterpret_u8_u32(vld1_u32(sBkQ + x));
            vst1_u32(d + x, vreinterpret_u32_u8(vshrn_n_u16(vaddw_u8(vmlal_u8(vmull_u8(A, vmvn_u8(w)), B, w), A), 8)));
        }
    }
    for (; x < n; x++) d[x] = cw[x] ? hh_lerp_argb(v[ca[x]], v[cb[x]], cw[x]) : v[ca[x]];
    for (; x < W; x += n) memcpy(d + x, d, (size_t)(W - x < n ? W - x : n) * 4);
}
/* a row repeated every n texels, W texels of it */
static const uint32_t *bk_repeat(uint32_t *d, const uint32_t *s, int n, int W) {
    if (n >= W) return s;
    if (s != d) memcpy(d, s, (size_t)n * 4);
    for (int x = n; x < W; x += n) memcpy(d + x, d, (size_t)(W - x < n ? W - x : n) * 4);
    return d;
}
/* W texels of a row of w1 (at r1 in px) from column c on, round its end */
static void bk_pieces(uint32_t *d, const void *px, bool is16, int r1, int c, int w1, int W) {
    int n = w1 - c < W ? w1 - c : W;
    bk_row(d, px, is16, r1 + c, n);
    if (n < W && n < w1) { const int m = W - n < c ? W - n : c; bk_row(d + n, px, is16, r1, m); n += m; }
    bk_repeat(d, d, n, W);
}

/* What each lane (B G R A) reads: 0-3 tile 0's lanes, 4-7 tile 1's, 8 + slot: the constant k[lane][slot] */
typedef struct { uint8_t src[4][4], k[4][4]; int mul; /* gfx_soft_eval_mul's bits, 0 none */ } BkSpec;
static inline uint8x8_t bk_div255(uint16x8_t m) { return vaddhn_u16(vsraq_n_u16(m, m, 8), vdupq_n_u16(1)); } /* div255 */
static inline uint8x8_t bk_abcd(uint8x8_t a, uint8x8_t b, uint8x8_t c, uint8x8_t d) {
    const uint16x8_t m = vmull_u8(vabd_u8(a, b), c);
    const uint8x8_t q = bk_div255(m);
    return vbsl_u8(vclt_u8(a, b), vqsub_u8(d, q), vqadd_u8(d, q));
}
/* mode 1: colour and alpha of tile 0 toward tile 1 by constants; 2: the colour, tile 0's alpha; 0: as S says */
static inline __attribute__((always_inline)) void bk_eval_(uint32_t *out, const uint32_t *p0, const uint32_t *p1, int W, const BkSpec *S, const int mode) {
    uint8_t pl[8][8], kv[4][4][8]; const uint8_t *P[4][4];
    uint8x8_t K0, K1, K2, K3;
    if (mode == 0) {
        for (int l = 0; l < 4; l++) for (int s = 0; s < 4; s++) {
            const int i = S->src[l][s];
            P[l][s] = i < 8 ? pl[i] : kv[l][s];
            if (i >= 8) memset(kv[l][s], S->k[l][s], 8);
        }
    } else { K0 = vdup_n_u8(S->k[0][2]); K1 = vdup_n_u8(S->k[1][2]); K2 = vdup_n_u8(S->k[2][2]); K3 = vdup_n_u8(S->k[3][2]); }
    uint8_t pass[4];
    for (int l = 0; l < 4; l++) pass[l] = S->src[l][0] == S->src[l][1] && S->src[l][0] < 8 ? 1 : S->src[l][2] >= 8 && S->k[l][2] == 0;
    const int mul = S->mul;
    for (int x = 0; x < W; x += 8) { /* (out: the caller has room, or takes the last eight itself) */
        const uint8x8x4_t a = vld4_u8((const uint8_t *)(p0 + x)), b = vld4_u8((const uint8_t *)(p1 + x));
        uint8x8x4_t o;
        if (mode != 0) {
            o.val[0] = bk_abcd(b.val[0], a.val[0], K0, a.val[0]);
            o.val[1] = bk_abcd(b.val[1], a.val[1], K1, a.val[1]);
            o.val[2] = bk_abcd(b.val[2], a.val[2], K2, a.val[2]);
            o.val[3] = mode == 2 ? a.val[3] : bk_abcd(b.val[3], a.val[3], K3, a.val[3]);
        } else {
            vst1q_u8(pl[0], vcombine_u8(a.val[0], a.val[1])); vst1q_u8(pl[2], vcombine_u8(a.val[2], a.val[3]));
            vst1q_u8(pl[4], vcombine_u8(b.val[0], b.val[1])); vst1q_u8(pl[6], vcombine_u8(b.val[2], b.val[3]));
#define BK_LANE(l) o.val[l] = pass[l] ? vld1_u8(P[l][3]) : bk_abcd(vld1_u8(P[l][0]), vld1_u8(P[l][1]), vld1_u8(P[l][2]), vld1_u8(P[l][3]))
            BK_LANE(0); BK_LANE(1); BK_LANE(2); BK_LANE(3);
#undef BK_LANE
        }
        if (mul) {
            if (mul & 3) for (int l = 0; l < 3; l++) o.val[l] = bk_div255(vmull_u8(o.val[l], mul & 1 ? b.val[l] : a.val[l]));
            if (mul & 12) o.val[3] = bk_div255(vmull_u8(o.val[3], mul & 4 ? b.val[3] : a.val[3]));
        }
        vst4_u8((uint8_t *)(out + x), o);
    }
}
static void __attribute__((noinline)) bk_eval0(uint32_t *out, const uint32_t *p0, const uint32_t *p1, int W, const BkSpec *S) { bk_eval_(out, p0, p1, W, S, 0); }
static void __attribute__((noinline)) bk_eval1(uint32_t *out, const uint32_t *p0, const uint32_t *p1, int W, const BkSpec *S) { bk_eval_(out, p0, p1, W, S, 1); }
static void __attribute__((noinline)) bk_eval2(uint32_t *out, const uint32_t *p0, const uint32_t *p1, int W, const BkSpec *S) { bk_eval_(out, p0, p1, W, S, 2); }

/* the bake: tile 0's texel (x % w0, y % h0); tile 1's (NULL: zeros) at column col1[x], or filtered if ca is not NULL (columns ca,
 * cb by cw, rows by hh_tile_taps with the quarter texels f0t, f1t; clampt: no first row after the last) */
static bool bk_bake(uint32_t *out, const SoftTex *t0, const SoftTex *t1, int W, int H, int base_t, int ult1, int shs1, int sht1,
                    const int *col1, const int *ca, const int *cb, const int *cw, int f0t, int f1t, bool clampt, const BkSpec *S) {
    if (!sBake8 || W > BLEND_MAXW || (t1 != NULL && t1->w > BLEND_MAXW)) return false;
    const int n0 = t0->w < W ? t0->w : W, w1 = t1 != NULL ? t1->w : 0;
    BkCols C; int seq = -1, last = -1;
    if (ca != NULL) {
        bk_cols_setup(&C, ca, cb, cw, W, shs1 <= 8 ? w1 << shs1 : 0);
        if (shs1 == 0) C.seq = bk_seq(ca, W, w1); /* (no weights then) */
    } else if (t1 != NULL) seq = bk_seq(col1, W, w1);
    else memset(sBk1, 0, (size_t)W * 4);
    int mode = !S->mul ? 1 : 0;
    for (int l = 0; mode && l < 4; l++) {
        const uint8_t *s = S->src[l];
        if (l == 3 && S->src[3][3] == 3 && S->src[3][2] >= 8 && S->k[3][2] == 0) { mode = 2; break; }
        if (s[0] != 4 + l || s[1] != l || s[2] < 8 || s[3] != l) mode = 0;
    }
    uint32_t tail[8]; const int W8 = W & ~7;
    void (*const ev)(uint32_t *, const uint32_t *, const uint32_t *, int, const BkSpec *) = mode == 1 ? bk_eval1 : mode == 2 ? bk_eval2 : bk_eval0;
    for (int y = 0; y < H; y++) {
        const int r0 = (y % t0->h) * t0->w;
        const uint32_t *p0, *p1 = sBk1;
        if (t0->is16) { bk_row(sBk0, t0->px, true, r0, n0); p0 = bk_repeat(sBk0, sBk0, n0, W); }
        else p0 = bk_repeat(sBk0, (const uint32_t *)t0->px + r0, n0, W);
        if (ca != NULL) {
            int ra, rb, wt;
            hh_tile_taps(base_t + y, f0t, sht1, ult1, f1t, t1->h, true, &ra, &rb, &wt);
            if (clampt && rb < ra) rb = ra;
            const uint32_t *va = (const uint32_t *)t1->px + ra * w1, *vb = (const uint32_t *)t1->px + rb * w1;
            if (t1->is16) {
                bk_row(sBkV[0], t1->px, true, ra * w1, w1); va = sBkV[0];
                if (wt != 0) { bk_row(sBkV[1], t1->px, true, rb * w1, w1); vb = sBkV[1]; }
            }
            if (wt != 0) { bk_vlerp(sBkV[0], va, vb, wt, w1); va = sBkV[0]; }
            if (C.seq >= 0) bk_pieces(sBk1, va, false, 0, C.seq, w1, W);
            else bk_hlerp(sBk1, va, &C, W);
        } else if (t1 != NULL) {
            const int r1 = hh_wrap(hh_tile_coord(base_t + y, sht1) - ult1, t1->h) * w1;
            if (r1 != last) {
                last = r1;
                if (seq >= 0) bk_pieces(sBk1, t1->px, t1->is16, r1, seq, w1, W);
                else {
                    const uint32_t *q = (const uint32_t *)t1->px + r1;
                    if (t1->is16) { bk_row(sBkV[0], t1->px, true, r1, w1); q = sBkV[0]; }
                    for (int x = 0; x < W; x++) sBk1[x] = q[col1[x]];
                }
            }
        }
        uint32_t *const o = out + y * W;
        if (W8) ev(o, p0, p1, W8, S);
        if (W8 != W) { /* the row's last ones: in a row of eight with room behind it */
            if (p0 != sBk0) { memcpy(sBk0, p0 + W8, (size_t)(W - W8) * 4); p0 = sBk0; } else p0 += W8;
            ev(tail, p0, p1 + W8, 8, S);
            memcpy(o + W8, tail, (size_t)(W - W8) * 4);
        }
    }
    return true;
}
#endif
