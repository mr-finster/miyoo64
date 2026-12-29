/* hh_aspneon.h: the audio microcode's commands (hh/audio/hh_aspclassic.c, which includes this) in NEON: the same
 * sums on the same values, so the same samples and the same state. <GAME>_ASPNEON=0: the C loops; <GAME>_ASPCHECK=1
 * (tests): every command by both, compared. */
#include <arm_neon.h>

#if defined(ASP_NATIVE) /* the game's memory as this machine has it (a decompiled game) */
static inline void n_load16(int16_t *d, uint32_t a, int n) { memcpy(d, ram(a), (size_t)n * 2); }
#else
static inline void n_load16(int16_t *d, uint32_t a, int n)
{
    int i = 0;
    if ((a & 3) == 0)
        for (; i + 8 <= n; i += 8) vst1q_s16(d + i, vrev32q_s16(vld1q_s16((const int16_t *)ram(a + 2 * i))));
    for (; i < n; i++) d[i] = rd16(a + 2 * i);
}
static inline void n_save16(uint32_t a, const int16_t *s, int n)
{
    int i = 0;
    if ((a & 3) == 0)
        for (; i + 8 <= n; i += 8) vst1q_s16((int16_t *)ram(a + 2 * i), vrev32q_s16(vld1q_s16(s + i)));
    for (; i < n; i++) wr16(a + 2 * i, s[i]);
}
#endif
/* acc[k] += sum over l < k of h[k - 1 - l] * x[l], k 0-7 */
#define N_TAPS(lo, hi, h, x)                                                                             \
    do {                                                                                                 \
        const int16x8_t z_ = vdupq_n_s16(0);                                                             \
        const int16x4_t xl_ = vget_low_s16(x), xh_ = vget_high_s16(x);                                   \
        int16x8_t s_;                                                                                    \
        s_ = vextq_s16(z_, h, 7); lo = vmlal_lane_s16(lo, vget_low_s16(s_), xl_, 0); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xl_, 0); \
        s_ = vextq_s16(z_, h, 6); lo = vmlal_lane_s16(lo, vget_low_s16(s_), xl_, 1); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xl_, 1); \
        s_ = vextq_s16(z_, h, 5); lo = vmlal_lane_s16(lo, vget_low_s16(s_), xl_, 2); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xl_, 2); \
        s_ = vextq_s16(z_, h, 4); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xl_, 3);                    \
        s_ = vextq_s16(z_, h, 3); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xh_, 0);                    \
        s_ = vextq_s16(z_, h, 2); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xh_, 1);                    \
        s_ = vextq_s16(z_, h, 1); hi = vmlal_lane_s16(hi, vget_high_s16(s_), xh_, 2);                    \
    } while (0)

static void n_adpcm(uint32_t flags, uint32_t state)
{
    int16_t *hist = ram(state), last[16];
    uint32_t out = st.out;
    const uint8_t *in = adpcm_in;
    const int n = (st.count + 31) / 32;
    int i, j;
    int16x8_t o;
    int16x4_t p;
    if (out + 32 + (uint32_t)n * 32 > 0x1000 ) { adpcm(flags, state); return; } /* the DMEM's end: the C loop wraps */
    if (flags & 1) memset(last, 0, sizeof last);
    else if (flags & 2) n_load16(last, st.loop, 16);
    else memcpy(last, hist, sizeof last);
    adpcm_take();
    memcpy(S(out), last, 32);
    p = vdup_n_s16(last[14]);
    p = vset_lane_s16(last[15], p, 1); /* {p2, p1} */
    for (i = 0; i < n; i++) {
        const uint8_t hdr = in[0];
        const int sh = (hdr >> 4) > 12 ? 12 : hdr >> 4;
        const int16_t *bk = st.book[hdr & 0xF];
        const int16x8_t b0 = vld1q_s16(bk), b1 = vld1q_s16(bk + 8);
        int16x8_t ins[2];
        {
            const int8x8_t b = vreinterpret_s8_u8(vld1_u8(in + 1));
            const int8x8x2_t z = vzip_s8(vshr_n_s8(b, 4), vshr_n_s8(vshl_n_s8(b, 4), 4));
            const int16x8_t s = vdupq_n_s16((int16_t)sh);
            ins[0] = vshlq_s16(vmovl_s8(z.val[0]), s);
            ins[1] = vshlq_s16(vmovl_s8(z.val[1]), s);
        }
        in += 9;
        for (j = 0; j < 2; j++) {
            const int16x8_t x = ins[j];
            int32x4_t lo = vshll_n_s16(vget_low_s16(x), 11), hi = vshll_n_s16(vget_high_s16(x), 11);
            lo = vmlal_lane_s16(lo, vget_low_s16(b0), p, 0); hi = vmlal_lane_s16(hi, vget_high_s16(b0), p, 0);
            lo = vmlal_lane_s16(lo, vget_low_s16(b1), p, 1); hi = vmlal_lane_s16(hi, vget_high_s16(b1), p, 1);
            N_TAPS(lo, hi, b1, x);
            o = vcombine_s16(vqshrn_n_s32(lo, 11), vqshrn_n_s32(hi, 11));
            vst1q_s16(S(out + 32), o);
            out += 16;
            vst1q_s16(last + 8 * j, o);
            p = vext_s16(vget_high_s16(o), vget_high_s16(o), 2);
        }
    }
    memcpy(hist, last, 32);
}

static void n_resample(uint32_t flags, uint32_t pitch, uint32_t state)
{
    int16_t *sv = ram(state);
    const uint32_t i0 = (st.in >> 1) - 4, o0 = st.out >> 1;
    const int n = ((st.count + 15) & ~15) >> 1;
    const uint32_t i1 = i0 + (uint32_t)(((uint64_t)n * (pitch << 1) + 0xFFFF) >> 16) + 5;
    int16_t *d = (int16_t *)dmem, *ip, *op;
    uint32_t accu = 0;
    int i;
    if (i0 >= 0x800 || i1 > 0x800 || o0 + (uint32_t)n > 0x800 || (o0 < i1 && i0 < o0 + (uint32_t)n)) { resample(flags, pitch, state); return; } /* wraps, or the output lies in the input */
    pitch <<= 1;
    ip = d + i0; op = d + o0;
    if (flags & 1) vst1_s16(ip, vdup_n_s16(0));
    else { memcpy(ip, sv, 8); accu = (uint16_t)sv[5]; }
#define N_STEP(r) { r = vmull_s16(vld1_s16(ip), vld1_s16(resample_table[(accu >> 10) & 0x3F])); accu += pitch; ip += accu >> 16; accu &= 0xFFFF; }
    for (i = 0; i < n; i += 4) { /* n is a multiple of 8 */
        int32x4_t a, b, c, e;
        N_STEP(a) N_STEP(b) N_STEP(c) N_STEP(e)
        {
            const int32x2_t p0 = vpadd_s32(vget_low_s32(a), vget_high_s32(a)), p1 = vpadd_s32(vget_low_s32(b), vget_high_s32(b));
            const int32x2_t p2 = vpadd_s32(vget_low_s32(c), vget_high_s32(c)), p3 = vpadd_s32(vget_low_s32(e), vget_high_s32(e));
            vst1_s16(op, vqshrn_n_s32(vcombine_s32(vpadd_s32(p0, p1), vpadd_s32(p2, p3)), 15));
            op += 4;
        }
    }
#undef N_STEP
    memcpy(sv, ip, 8);
    sv[5] = (int16_t)accu;
}

static void n_envmixer(uint32_t flags, uint32_t state)
{
    int32_t *sv = ram(state);
    int32_t val[2], tgt[2], rate[2], seq[2], step[2], dry, wet;
    const int n = st.count >> 1;
    int i, c, k;
    int16_t *in = S(st.in), *dl = S(st.out), *dr = S(st.dry_right), *wl = S(st.wet_left), *wr = S(st.wet_right);
    static const int32_t ramp[4] = { 1, 2, 3, 4 };
    if (n & 7) { envmixer(flags, state); return; }
    if (flags & 1) {
        for (c = 0; c < 2; c++) {
            val[c] = st.vol[c] * 65536;
            tgt[c] = st.target[c] * 65536;
            rate[c] = st.rate[c];
            seq[c] = (int32_t)((int64_t)st.vol[c] * rate[c]);
        }
        dry = st.dry;
        wet = st.wet;
    } else {
        for (c = 0; c < 2; c++) { val[c] = sv[c]; tgt[c] = sv[2 + c]; rate[c] = sv[4 + c]; seq[c] = sv[6 + c]; }
        dry = (int16_t)sv[8];
        wet = (int16_t)sv[9];
    }
    for (c = 0; c < 2; c++) step[c] = tgt[c] - val[c];
    for (i = 0; i < n; i += 8) {
        int16x8_t g[2];
        const int16x8_t s = vld1q_s16(in + i);
        for (c = 0; c < 2; c++) {
            if (step[c] != 0) {
                seq[c] = (int32_t)(((int64_t)seq[c] * rate[c]) >> 16);
                step[c] = (int32_t)(((int64_t)seq[c] - val[c]) >> 3);
            }
            {
                const int64_t end = (int64_t)val[c] + 8 * (int64_t)step[c];
                if (step[c] == 0 && val[c] == tgt[c])
                    g[c] = vdupq_n_s16((int16_t)(val[c] >> 16));
                else if (step[c] < 0 ? end > tgt[c] && end >= INT32_MIN : step[c] > 0 && end < tgt[c] && end <= INT32_MAX) {
                    const int32x4_t a = vmlaq_n_s32(vdupq_n_s32(val[c]), vld1q_s32(ramp), step[c]); /* no target on the way */
                    const int32x4_t b = vaddq_s32(a, vdupq_n_s32(4 * step[c]));
                    g[c] = vcombine_s16(vshrn_n_s32(a, 16), vshrn_n_s32(b, 16));
                    val[c] = (int32_t)end;
                } else {
                    int16_t gg[8];
                    for (k = 0; k < 8; k++) {
                        val[c] += step[c];
                        if (step[c] <= 0 ? val[c] <= tgt[c] : val[c] >= tgt[c]) { val[c] = tgt[c]; step[c] = 0; }
                        gg[k] = (int16_t)(val[c] >> 16);
                    }
                    g[c] = vld1q_s16(gg);
                }
            }
        }
        vst1q_s16(dl + i, vqaddq_s16(vld1q_s16(dl + i), vqdmulhq_s16(s, vqrdmulhq_n_s16(g[0], (int16_t)dry))));
        vst1q_s16(dr + i, vqaddq_s16(vld1q_s16(dr + i), vqdmulhq_s16(s, vqrdmulhq_n_s16(g[1], (int16_t)dry))));
        if (flags & 8) {
            vst1q_s16(wl + i, vqaddq_s16(vld1q_s16(wl + i), vqdmulhq_s16(s, vqrdmulhq_n_s16(g[0], (int16_t)wet))));
            vst1q_s16(wr + i, vqaddq_s16(vld1q_s16(wr + i), vqdmulhq_s16(s, vqrdmulhq_n_s16(g[1], (int16_t)wet))));
        }
    }
    for (c = 0; c < 2; c++) { sv[c] = val[c]; sv[2 + c] = tgt[c]; sv[4 + c] = rate[c]; sv[6 + c] = seq[c]; }
    sv[8] = dry;
    sv[9] = wet;
}

static void n_polef(uint32_t flags, int16_t gain, uint32_t state)
{
    int16_t *sv = ram(state), h2g[8];
    int16_t *src = S(st.in), *dst = S(st.out);
    const int16x8_t h1 = vld1q_s16(st.book[0]), h2 = vld1q_s16(st.book[0] + 8);
    int n = ((st.count + 15) & ~15) / 16, i;
    int16x4_t p = vdup_n_s16(0);
    int16x8_t g;
    for (i = 0; i < 8; i++) h2g[i] = (int16_t)(((int32_t)st.book[0][8 + i] * gain) >> 14);
    g = vld1q_s16(h2g);
    if (!(flags & 1)) { p = vset_lane_s16(sv[2], p, 0); p = vset_lane_s16(sv[3], p, 1); }
    while (n-- > 0) {
        const int16x8_t x = vld1q_s16(src);
        int32x4_t lo = vmull_n_s16(vget_low_s16(x), gain), hi = vmull_n_s16(vget_high_s16(x), gain);
        int16x8_t o;
        lo = vmlal_lane_s16(lo, vget_low_s16(h1), p, 0); hi = vmlal_lane_s16(hi, vget_high_s16(h1), p, 0);
        lo = vmlal_lane_s16(lo, vget_low_s16(h2), p, 1); hi = vmlal_lane_s16(hi, vget_high_s16(h2), p, 1);
        N_TAPS(lo, hi, g, x);
        o = vcombine_s16(vqshrn_n_s32(lo, 14), vqshrn_n_s32(hi, 14));
        vst1q_s16(dst, o);
        p = vext_s16(vget_high_s16(o), vget_high_s16(o), 2);
        src += 8;
        dst += 8;
    }
    memcpy(sv, dst - 4, 8);
}

static void n_mix(int16_t g, const int16_t *in, int16_t *out, int n)
{
    int i = 0;
    if (g != -32768)
        for (; i + 8 <= n; i += 8) vst1q_s16(out + i, vqaddq_s16(vld1q_s16(out + i), vqdmulhq_n_s16(vld1q_s16(in + i), g)));
    for (; i < n; i++) out[i] = clamp16(out[i] + ((in[i] * g) >> 15));
}
static void n_interleave(const int16_t *l, const int16_t *r, int16_t *o, int n)
{
    int16_t tmp[0x800 + 16];
    int i = 0;
    for (; i + 8 <= n && 2 * i + 16 <= 0x800; i += 8) { int16x8x2_t v = { { vld1q_s16(l + i), vld1q_s16(r + i) } }; vst2q_s16(tmp + 2 * i, v); }
    for (; i < n && 2 * i + 1 < 0x800; i++) { tmp[2 * i] = l[i]; tmp[2 * i + 1] = r[i]; }
    memcpy(o, tmp, (size_t)n * 4);
}
