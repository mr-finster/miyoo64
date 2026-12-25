/* FZX_SOA (gfx_soft.c): hot_span with its eight-at-a-time loops against its scalar passes, on random spans, pixel for pixel and
 * depth for depth: every combiner kind, opaque and translucent, textures from 1x1 to 128x128 inside, repeating and clamped, with
 * and without fog, whole spans and masked ones. tools/soa_test.sh builds and runs it. usage: soa_test [spans] */
#include "gfx_soft.c"
#include <stdio.h>
static uint32_t X = 12345;
static uint32_t R(void) { X ^= X << 13; X ^= X >> 17; X ^= X << 5; return X; }
static int rr_(int a, int b) { return a + (int)(R() % (uint32_t)(b - a + 1)); }
int main(int argc, char **argv) { sHotNeon = 0; sHotNeonA = 0; sHotFuse = 0; sQuad = 0;
    static uint32_t px[128 * 128]; const long N = argc > 1 ? atol(argv[1]) : 3000000; long bad = 0, spans = 0, pix = 0, kinds[6] = {0};
    for (long it = 0; it < N; it++) {
        if (it % 20000 == 0) for (int i = 0; i < 128 * 128; i++) px[i] = (it / 20000) % 4 == 3 ? ((R() & 1 ? 0xFFu : 0) | (R() & 1 ? 0xFF00u : 0) | (R() & 1 ? 0xFF0000u : 0) | (R() & 1 ? 0xFF000000u : 0)) : R();
        HotSpan h; memset(&h, 0, sizeof h);
        const int inside = R() & 1, npot = inside && (R() & 1);
        h.tw = npot ? rr_(3, 100) : 1 << rr_(0, 7); h.th = npot ? rr_(3, 100) : 1 << rr_(0, 7); h.px = px;
        { const int cl = npot || R() % 3 == 0; h.ws = h.wt = cl ? WRAP_CLAMP : WRAP_REPEAT; h.mu = cl ? -1 : h.tw - 1; h.mv = cl ? -1 : h.th - 1; }
        h.bilin = true; h.zwrite = R() & 1; h.ztest = (R() & 7) == 0; h.postfog = R() & 1;
        h.pfr = R() & 255; h.pfg = R() & 255; h.pfb = R() & 255;
        h.kind = R() % 6; h.alpha = h.kind == HOT_SHADEA || (R() & 1); h.amode = R() % 3; h.amin = R() & 1 ? 8 : 0x55; if (R() & 3) h.zwrite = h.zwrite && !h.alpha;
        h.l2br = R() & 255; h.l2bg = R() & 255; h.l2bb = R() & 255; h.l2dr = rr_(-h.l2br, 255 - h.l2br); h.l2dg = rr_(-h.l2bg, 255 - h.l2bg); h.l2db = rr_(-h.l2bb, 255 - h.l2bb);
        h.lkr = R() & 255; h.lkg = R() & 255; h.lkb = R() & 255;
        const int span = R() & 1 ? 16 : rr_(1, 16); int32_t a[12];
        if (inside && h.tw > 1 && h.th > 1) { /* a line between two points inside */
            const int64_t u0 = R() % ((uint32_t)(h.tw - 1) << 16), u1 = R() % ((uint32_t)(h.tw - 1) << 16), v0 = R() % ((uint32_t)(h.th - 1) << 16), v1 = R() % ((uint32_t)(h.th - 1) << 16);
            a[0] = (int32_t)u0 + 0x8000; a[1] = (int32_t)v0 + 0x8000; a[2] = (int32_t)((u1 - u0) / 16); a[3] = (int32_t)((v1 - v0) / 16);
        } else for (int i = 0; i < 4; i++) a[i] = R() % 5 ? (int32_t)R() >> rr_(4, 20) : (int32_t)R();
        for (int i = 4; i < 8; i++) a[i] = R() % 6 ? rr_(-20, 280) * 65536 + (int)(R() & 65535) : (int32_t)R();
        for (int i = 8; i < 12; i++) a[i] = R() % 6 ? rr_(-30, 30) * 65536 + (int)(R() & 65535) : (int32_t)R();
        if (R() % 5 == 0) { a[7] = 0; a[11] = 0; }
        uint32_t d0[2][24]; uint16_t z0[2][24];
        for (int i = 0; i < 24; i++) { d0[0][i] = d0[1][i] = R(); z0[0][i] = z0[1][i] = (uint16_t)R(); }
        uint32_t pm = SPAN_FULL(span); const int m = R() % 4;
        if (m == 1) pm &= (uint32_t)(((1u << rr_(1, 16)) - 1) << rr_(0, 15)); else if (m == 2) pm &= R();
        const int32_t zq = (int32_t)(R() & 0xFFFFFF), zdq = (int32_t)R() >> 14;
        for (int s = 0; s < 2; s++) { gfx_soft_soa = s; hot_span(&h, d0[s] + 4, z0[s] + 4, span, a[0], a[1], a[2], a[3], zq, zdq, a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], pm); }
        spans++;  pix += span; kinds[h.kind]++;
        if (memcmp(d0[0], d0[1], sizeof d0[0]) || memcmp(z0[0], z0[1], sizeof z0[0])) { if (bad++ < 5) printf("bad: it %ld kind %d tw %d th %d in %d span %d pm %x\n", it, h.kind, h.tw, h.th, inside, span, pm); }
    }
    printf("%ld spans, %ld pixels (mod %ld, tl2 %ld, tex %ld, decal %ld, shadea %ld, tlerp %ld): %ld spans different\n", spans, pix, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], bad);
    return bad != 0;
}
