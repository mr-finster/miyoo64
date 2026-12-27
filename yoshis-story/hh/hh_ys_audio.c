/* Yoshi's Story sound command lists ("NEAD Yoshi", the 24-entry command set of its RSP program at 0x80094260, data
 * 0x800B4080). Written from the behaviour of that program in the cartridge, command by command; the filter table is
 * read from the game's RAM, not stored here. Halfwords in dmem are host order, bytes are at ^1. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t dmem[0x1000 + 0x400] __attribute__((aligned(16)));
static int16_t lut[64][4], book[16][16], fir[8], firstate[8];
static int lut_ok;
static struct { uint16_t in, out, count; uint32_t loop; uint16_t env[6], denv[3]; int firn; } st;

#define S(a) ((int16_t *)(dmem + ((a) & 0xFFE)))
static inline int16_t c16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }
static inline const uint32_t *ramw(uint32_t a) { return (const uint32_t *)(uintptr_t)(0x80000000u | (a & 0x7FFFF8u)); }

static void rd(int16_t *d, uint32_t a, int bytes)
{
    const uint32_t *s = ramw(a);
    int i, n = (bytes + 7) & ~7;
    for (i = 0; i < n; i += 4, d += 2) { const uint32_t w = *s++; d[0] = (int16_t)(w >> 16); d[1] = (int16_t)w; }
}
static void wr(uint32_t a, const int16_t *s, int bytes)
{
    uint32_t *d = (uint32_t *)ramw(a);
    int i, n = (bytes + 7) & ~7;
    for (i = 0; i < n; i += 4, s += 2) *d++ = (uint32_t)(uint16_t)s[0] << 16 | (uint16_t)s[1];
}

static void adpcm(unsigned fl, uint32_t state)
{
    unsigned in = st.in;
    int n = st.count, two = (fl & 4) != 0, k, l, j;
    int16_t *o = S(st.out);
    if (fl & 1) memset(o, 0, 32); else rd(o, (fl & 2) ? st.loop : state, 32);
    o += 16;
    for (; n > 0; n -= 32) {
        const uint8_t h = dmem[(in++ & 0xFFF) ^ 1];
        const int16_t *b = book[h & 15];
        int sh = (two ? 14 : 12) - (h >> 4);
        int32_t e[16];
        if (sh < 0) sh = 0;
        if (two)
            for (k = 0; k < 16; k += 4) {
                const uint8_t c = dmem[(in++ & 0xFFF) ^ 1];
                e[k] = (int16_t)(c << 8 & 0xC000) >> sh; e[k + 1] = (int16_t)(c << 10 & 0xC000) >> sh;
                e[k + 2] = (int16_t)(c << 12 & 0xC000) >> sh; e[k + 3] = (int16_t)(c << 14 & 0xC000) >> sh;
            }
        else
            for (k = 0; k < 16; k += 2) {
                const uint8_t c = dmem[(in++ & 0xFFF) ^ 1];
                e[k] = (int16_t)(c << 8 & 0xF000) >> sh; e[k + 1] = (int16_t)(c << 12 & 0xF000) >> sh;
            }
        for (j = 0; j < 16; j += 8, o += 8) {
            const int32_t p2 = o[-2], p1 = o[-1];
            const int32_t *x = e + j;
            for (k = 0; k < 8; k++) {
                int32_t a = b[k] * p2 + b[8 + k] * p1 + x[k] * 2048;
                for (l = 0; l < k; l++) a += b[8 + k - 1 - l] * x[l];
                o[k] = c16(a >> 11);
            }
        }
    }
    wr(state, o - 16, 32);
}

static void pcm8(unsigned fl, uint32_t state)
{
    unsigned in = st.in;
    int n = st.count, k;
    int16_t *o = S(st.out);
    if (fl & 1) memset(o, 0, 32); else rd(o, (fl & 2) ? st.loop : state, 32);
    for (o += 16; n > 0; n -= 32, o += 16)
        for (k = 0; k < 16; k++) o[k] = (int16_t)(dmem[(in++ & 0xFFF) ^ 1] << 8);
    wr(state, o - 16, 32);
}

static void resample(unsigned fl, unsigned pitch, uint32_t state)
{
    int16_t sv[16];
    int16_t *in = S(st.in), *o = S(st.out);
    int n = st.count, k;
    uint32_t frac = 0;
    if (fl & 1) memset(sv, 0, sizeof(sv)); else { rd(sv, state, 32); frac = (uint16_t)sv[4]; }
    if (fl & 2) { in -= 2; in[0] = sv[0]; in[1] = sv[2]; }
    else if (fl & 4) { in -= 8; for (k = 0; k < 8; k++) in[k] = sv[k >> 1]; }
    else { in -= 4; for (k = 0; k < 4; k++) in[k] = sv[k]; }
    pitch *= 2;
    for (; n > 0; n -= 16)
        for (k = 0; k < 8; k++) {
            const int16_t *c = lut[frac >> 10];
            const int32_t a = c16(((in[0] * c[0] + 0x4000) >> 15) + ((in[1] * c[1] + 0x4000) >> 15));
            const int32_t b = c16(((in[2] * c[2] + 0x4000) >> 15) + ((in[3] * c[3] + 0x4000) >> 15));
            *o++ = c16(a + b);
            frac += pitch; in += frac >> 16; frac &= 0xFFFF;
        }
    for (k = 0; k < 4; k++) sv[k] = in[k];
    sv[4] = (int16_t)frac;
    wr(state, sv, 32);
}

static void envmix(uint32_t w0, uint32_t w1)
{
    const int16_t *in = S(w0 >> 12 & 0xFF0);
    int n = w0 >> 8 & 0xFF, i, h;
    int16_t *dl = S(w1 >> 20 & 0xFF0), *dr = S(w1 >> 12 & 0xFF0), *wl = S(w1 >> 4 & 0xFF0), *wr_ = S(w1 << 4 & 0xFF0);
    const int32_t nl = (w0 & 2) ? -1 : 0, nr = (w0 & 1) ? -1 : 0;
    if (w0 & 4) { int16_t *t = wl; wl = wr_; wr_ = t; }
    for (; n > 0; n -= 16) {
        for (h = 0; h < 2; h++) {
            const int32_t vl = st.env[h], vr = st.env[2 + h], vw = st.env[4 + h];
            for (i = 0; i < 8; i++) {
                const int32_t l = ((in[i] * vl) >> 16) ^ nl, r = ((in[i] * vr) >> 16) ^ nr;
                dl[i] = c16(dl[i] + l); dr[i] = c16(dr[i] + r);
                wl[i] = c16(wl[i] + ((l * vw) >> 16)); wr_[i] = c16(wr_[i] + ((r * vw) >> 16));
            }
            in += 8; dl += 8; dr += 8; wl += 8; wr_ += 8;
        }
        for (i = 0; i < 6; i++) st.env[i] += 2 * st.denv[i >> 1];
    }
}

static void filter(unsigned fl, uint32_t w0, uint32_t w1)
{
    int16_t x[16], *b = S(w0);
    int n, i, k;
    if (fl > 1) { st.firn = w0 & 0xFFFF; rd(fir, w1, 16); return; }
    if (fl) memset(firstate, 0, 16); else rd(firstate, w1, 16);
    memcpy(x, firstate, 16);
    for (n = st.firn; n > 0; n -= 16, b += 8) {
        memcpy(x + 8, b, 16);
        for (i = 0; i < 8; i++) {
            int64_t a = 0x4000;
            for (k = 0; k < 8; k++) a += (int32_t)fir[k] * x[8 + i - k];
            a >>= 15;
            b[i] = a > 32767 ? 32767 : a < -32768 ? -32768 : (int16_t)a;
        }
        memcpy(x, x + 8, 16);
    }
    wr(w1, x, 16);
}

#if defined(__i386__) /* tests on the PC: YS_AUCHECK=1 checks each list against the game's own RSP program */
#define YS_RSPCHECK 1
extern void rspcheck(const uint32_t *cmd, int count, uint32_t data);
#endif

void hh_ysaudio_run(const uint32_t *cmd, int count, uint32_t ucode_data)
{
    int i, n;
#ifdef YS_RSPCHECK
    static int chk = -1, in;
    if (chk < 0) chk = getenv("YS_AUCHECK") != NULL;
    if (chk && !in) { in = 1; rspcheck(cmd, count, ucode_data); in = 0; return; }
#endif
    if (!lut_ok) { rd(&lut[0][0], ucode_data + 0xE0, 512); lut_ok = 1; }
    for (; count-- > 0; cmd += 2) {
        const uint32_t w0 = cmd[0], w1 = cmd[1];
        const unsigned fl = w0 >> 16 & 0xFF, lo = w0 & 0xFFFF, a = w1 >> 16, b = w1 & 0xFFFF;
        const int sz = w0 >> 12 & 0xFF0;
        switch (w0 >> 24) {
        case 0x01: adpcm(fl, w1); break;
        case 0x02: if (b) memset(dmem + (lo & 0xFFF), 0, (b + 15) & 0xFF0); break;
        case 0x04: { int16_t *s = S(a), *d = S(b); for (n = sz, i = 0; n > 0; n -= 64) { int e = i + 32; for (; i < e; i++) d[i] = c16(d[i] + s[i]); } break; }
        case 0x05: resample(fl, lo, w1); break;
        case 0x06: { /* no filter: the nearest earlier sample */
            uint32_t p = (uint32_t)st.in << 16 | b; int16_t *o = S(st.out);
            for (n = st.count; n > 0; n -= 8) for (i = 0; i < 4; i++) { *o++ = *S(p >> 16); p += lo << 2; }
            break; }
        case 0x07: filter(fl, w0, w1); break;
        case 0x08: st.in = lo; st.out = a; st.count = b; break;
        case 0x09: { uint8_t t[128]; memcpy(t, S(lo), 128); for (i = 0; i < (int)fl; i++) memcpy(S(a) + 64 * i, t, 128); break; }
        case 0x0A: { const uint8_t *s = dmem + (lo & 0xFFF); uint8_t *d = dmem + (a & 0xFFF); /* 16 bytes at a time, upwards */
            for (n = b; n > 0; n -= 16, s += 16, d += 16) { uint8_t t[16]; memcpy(t, s, 16); memcpy(d, t, 16); } break; }
        case 0x0B: rd(&book[0][0], w1, lo > sizeof(book) ? (int)sizeof(book) : (int)lo); break;
        case 0x0C: { const int16_t *s = S(a); int16_t *d = S(b); const int32_t g = (int16_t)lo;
            for (n = sz; n > 0; n -= 32, s += 16, d += 16)
                for (i = 0; i < 16; i++) {
                    if (g == 0x7FFF) { int64_t v = ((int64_t)d[i] + s[i]) * 0x7FFF + 0x4000; d[i] = c16((int32_t)(v >> 15)); }
                    else { int64_t v = (int64_t)(d[i] * 0x7FFF) + s[i] * g + 0x4000; d[i] = c16((int32_t)(v >> 15)); }
                }
            break; }
        case 0x0D: { const int16_t *l = S(a), *r = S(b); int16_t *o = S(lo); /* 4+4 samples read before each write */
            for (n = sz; n > 0; n -= 8, l += 4, r += 4, o += 8) {
                int16_t x[4], y[4]; memcpy(x, l, 8); memcpy(y, r, 8);
                for (i = 0; i < 4; i++) { o[2 * i] = x[i]; o[2 * i + 1] = y[i]; }
            }
            break; }
        case 0x0E: { int16_t *d = S(a); for (n = lo; n > 0; n -= 32, d += 16) for (i = 0; i < 16; i++) d[i] = c16((d[i] * (int)fl) >> 4); break; }
        case 0x0F: st.loop = w1 & 0xFFFFFF; break;
        case 0x10: { uint8_t *d = dmem + (a & 0xFFF); for (i = 0; i < (int)fl; i++) { memmove(d, dmem + (lo & 0xFFF), (b + 31) & ~31); d += (b + 31) & ~31; } break; }
        case 0x11: { const int16_t *s = S(a); int16_t *d = S(b); for (n = lo; n > 0; n -= 8, s += 16, d += 8) for (i = 0; i < 8; i++) d[i] = s[2 * i]; break; }
        case 0x12: st.env[4] = fl << 8; st.env[5] = st.env[4] + lo; st.denv[0] = a; st.denv[1] = b; st.denv[2] = lo; break;
        case 0x13: envmix(w0, w1); break;
        case 0x14: rd(S(lo), w1, sz); break;
        case 0x15: wr(w1, S(lo), sz); break;
        case 0x16: st.env[0] = a; st.env[1] = a + st.denv[0]; st.env[2] = b; st.env[3] = b + st.denv[1]; break;
        case 0x17: pcm8(fl, w1); break;
        default: { static uint32_t seen; const unsigned op = w0 >> 24;
            if (w0 | w1) if (!(seen >> (op & 31) & 1)) { seen |= 1u << (op & 31); printf("ys audio: command %08X %08X not handled\n", w0, w1); } }
        }
    }
}
#ifdef YS_RSPCHECK
#include "../tools/test/rspcheck.c"
#endif
