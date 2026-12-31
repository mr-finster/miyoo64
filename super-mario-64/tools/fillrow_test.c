/* fillrow_test.c: hh_fillrow.h (the same file in the Mario Kart 64 port) against the plain loop: random rows, and that no
 * pixel beside the row changes. fillrow_test <seed> <rows>; for the Mini's processor, under qemu-arm:
 *   arm-linux-gnueabihf-gcc -O2 -std=gnu11 -march=armv7ve -mfpu=neon-vfpv4 -mfloat-abi=hard -Iport/src/hh tools/fillrow_test.c -o fillrow_test */
#include <stdio.h>
#include <stdlib.h>
#include "hh_fillrow.h"
static uint32_t S; static uint32_t rn(void) { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return S; }
static float rf(float a, float b) { return a + (b - a) * (float)(rn() & 0xFFFFF) / 1048575.0f; }
static int cl(int32_t q) { int v = q >> 16; return v < 0 ? 0 : v > 255 ? 255 : v; }
static int div255(int x) { return (x + 1 + (x >> 8)) >> 8; }
static int32_t cvt(float f) { return vget_lane_s32(vcvt_s32_f32(vdup_n_f32(f)), 0); }
static void plain(const FillRow *T, uint32_t *fb, uint16_t *zb, int n, float zf, float cr, float cg, float cb, float ca, const float *d) {
    for (int x = 0; x < n;) {
        const int span = n - x > 16 ? 16 : n - x;
        uint32_t zq = (uint32_t)cvt((zf < -1.0f ? -1.0f : zf > 2.0f ? 2.0f : zf) * (65535.0f * 256.0f));
        uint32_t bq = (uint32_t)cvt(cb * 65536.0f), gq = (uint32_t)cvt(cg * 65536.0f), rq = (uint32_t)cvt(cr * 65536.0f), aq = (uint32_t)cvt(ca * 65536.0f);
        for (int i = x; i < x + span; i++, zq += (uint32_t)T->zdq, bq += (uint32_t)vgetq_lane_s32(T->dacc, 0), gq += (uint32_t)vgetq_lane_s32(T->dacc, 1), rq += (uint32_t)vgetq_lane_s32(T->dacc, 2), aq += (uint32_t)vgetq_lane_s32(T->dacc, 3)) {
            int uz = (int32_t)zq >> 8; uz = uz < 0 ? 0 : uz > 65535 ? 65535 : uz;
            if (zb && uz > zb[i] + T->zbias) continue;
            int r = cl((int32_t)rq), g = cl((int32_t)gq), b = cl((int32_t)bq), a = cl((int32_t)aq), sa = a;
            if (T->fog) { r = div255(r * (255 - sa) + T->fogr * sa); g = div255(g * (255 - sa) + T->fogg * sa); b = div255(b * (255 - sa) + T->fogb * sa); if (T->fga >= 0) a = T->fga; }
            if (T->alpha) {
                if (a < T->amin) continue;
                if (a < 255 && T->ablend) { const uint32_t p = fb[i]; r = div255(r * a + (int)(p >> 16 & 255) * (255 - a)); g = div255(g * a + (int)(p >> 8 & 255) * (255 - a)); b = div255(b * a + (int)(p & 255) * (255 - a)); }
            }
            fb[i] = 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
            if (zb && T->dmask) zb[i] = (uint16_t)uz;
        }
        x += span; zf += T->zdx * (float)span; cb += d[0] * (float)span; cg += d[1] * (float)span; cr += d[2] * (float)span; ca += d[3] * (float)span;
    }
}
int main(int c, char **v) {
    static uint32_t a[700], b[700]; static uint16_t za[700], zb[700];
    const int N = c > 2 ? atoi(v[2]) : 100000; int bad = 0; long px = 0, ch = 0; S = (c > 1 ? (uint32_t)atoi(v[1]) : 1u) * 2654435761u | 1u;
    for (int t = 0; t < N; t++) {
        FillRow T; memset(&T, 0, sizeof T);
        const int n = 1 + (int)(rn() % (rn() & 1 ? 24 : 640)), at = 8 + (int)(rn() % 9); const bool z = rn() % 3 != 0;
        T.flat = rn() % 3 == 0; T.alpha = rn() & 1; T.ablend = rn() % 4 != 0; T.fog = rn() % 3 == 0; T.dmask = rn() & 1; T.fga = rn() % 3 ? -1 : (int)(rn() & 255); T.amin = rn() & 1 ? 8 : 0x55;
        T.zbias = rn() & 1 ? 0 : 4 << (rn() % 14); T.fogb = (uint8_t)rn(); T.fogg = (uint8_t)rn(); T.fogr = (uint8_t)rn();
        float s[4], d[4]; const float k = rn() & 1 ? 255.0f / (float)n : rn() & 1 ? 40.0f : 1e-6f;
        for (int i = 0; i < 4; i++) { s[i] = rn() % 4 ? rf(0, 255) : rf(-300, 600); d[i] = T.flat || rn() % 6 == 0 ? 0.0f : rf(-k, k); }
        if (rn() % 8 == 0) s[3] = rn() & 1 ? 0.0f : 255.0f;
        if (rn() % 50 == 0 && !T.flat) d[rn() & 3] = rf(-3e5f, 3e5f);
        int32_t q[4]; for (int i = 0; i < 4; i++) q[i] = cvt(d[i] * 65536.0f);
        T.dacc = vld1q_s32(q); T.da = vld1q_f32(d);
        const float zf = rn() % 8 ? rf(0, 1) : rf(-2, 3); T.zdx = rn() & 1 ? rf(-1, 1) / (float)n : rf(-0.1f, 0.1f); T.zdq = cvt((T.zdx < -1 ? -1 : T.zdx > 1 ? 1 : T.zdx) * (65535.0f * 256.0f));
        for (int i = 0; i < 700; i++) { a[i] = b[i] = rn(); za[i] = zb[i] = rn() & 1 ? (uint16_t)rn() : (uint16_t)(zf < 0 ? 0 : zf > 1 ? 65535 : zf * 65535.0f + (float)(rn() % 200) - 100.0f); }
        plain(&T, a + at, z ? za + at : NULL, n, zf, s[2], s[1], s[0], s[3], d);
        fill_row(&T, b + at, z ? zb + at : NULL, n, zf, (float32x4_t){ s[0], s[1], s[2], s[3] });
        if (memcmp(a, b, sizeof a) || memcmp(za, zb, sizeof za)) { if (bad++ < 5) { int i = 0; while (i < 699 && a[i] == b[i] && za[i] == zb[i]) i++; printf("row %d differs at %d of %d: %08x %08x z %u %u flat %d alpha %d blend %d fog %d z %d\n", t, i - at, n, a[i], b[i], za[i], zb[i], T.flat, T.alpha, T.ablend, T.fog, z); } }
        px += n; for (int i = 0; i < n; i++) ch += a[at + i] >> 24 == 255;
    }
    printf("%d rows, %ld pixels (%ld drawn), %d rows differ\n", N, px, ch, bad); return bad != 0;
}
