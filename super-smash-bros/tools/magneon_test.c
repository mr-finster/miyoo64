/* magneon_test.c: SSB64_MAGNEON (gfx_soft.c: a magnified 2D draw's u-lerp on NEON, the backdrops lerped straight into the
 * picture) through the real renderer (lerprows_test.c's harness, included whole) -- no ROM. Random magnified rectangles,
 * a part of them over the edges: 32-bit and 16-bit textures, repeating or clamped, power of two or not, blended or not,
 * white or tinted. Each frame drawn with the switch off and on: every pixel must be equal, and enough pixels of the
 * new loops must have been drawn.
 *   sh tools/magneon_test.sh [frames] */
#define main lerprows_main
#include "lerprows_test.c"
#undef main

static long rows_pair, rows_other, rects;
static void mag_frame(uint32_t seed, int count) {
    rs = seed; gfx_soft_2d_bilin = true;
    gfx_soft_start_frame();
    rect2d(T_BACK, 0, 0, 240, 240, 64, 64);
    for (int i = 0; i < 24; i++) {
        const int tex = (int)(rnd() % 6), clampx = chance(30);
        Vtx2D q[2]; memset(q, 0, sizeof q);
        const int x0 = clampx ? 0 : (int)(rnd() % 200), y0 = (int)(rnd() % 200), w = 1 + (int)(rnd() % 239), h = 1 + (int)(rnd() % 100);
        q[0].x = (uint16_t)x0; q[0].y = (uint16_t)y0; q[1].x = (uint16_t)(x0 + w); q[1].y = (uint16_t)(y0 + h);
        q[0].u = (int16_t)((int)(rnd() % 12) - 6); q[0].v = (int16_t)((int)(rnd() % 12) - 6);
        q[1].u = (int16_t)(q[0].u + (int)(rnd() % (unsigned)(w + 1)) * (chance(10) ? -1 : 1));
        q[1].v = (int16_t)(q[0].v + (int)(rnd() % (unsigned)(h + 1)));
        const bool white = chance(60);
        q[1].r = white ? 255 : (uint8_t)rnd(); q[1].g = white ? 255 : (uint8_t)rnd(); q[1].b = white ? 255 : (uint8_t)rnd();
        q[1].a = white ? 255 : (uint8_t)rnd();
        const bool blend = chance(35), rin = chance(50), ain = chance(50), atex = chance(80);
        gfx_scegu_set_phase(0);
        state_reset(); sDepthTest = false; sDepthMask = false; sUseAlpha = blend;
        gSh.cc.used_textures[0] = true; gSh.rgb_tex = true; gSh.a_tex = atex; gSh.rgb_in = rin; gSh.a_in = ain;
        gSh.cc.num_inputs = 1;
        sCurShader = &gSh; sBoundTex[0] = gTex[tex];
        gfx_scegu_draw_triangles_2d((float *)q, 0, 1);
        if (count) {
            rects++;
#if defined(HH_CM_NEON)
            for (int g = 0; g < w / 4 && g < 60; g++) if (sMagPair[g] && !sTex[gTex[tex]].is16) rows_pair++; else rows_other++;
#endif
        }
    }
    gfx_soft_end_frame();
}
int main(int argc, char **argv) {
    const int frames = argc > 1 ? atoi(argv[1]) : 2000;
    static uint32_t fb0[W * H];
    long bad = 0; uint32_t h = 2166136261u;
    setup();
    for (int fr = 0; fr < frames; fr++) {
        const uint32_t seed = 0x9E3779B9u * (uint32_t)(fr + 1);
        gfx_soft_magneon = 0; mag_frame(seed, 0); memcpy(fb0, sNatFB, sizeof fb0);
        gfx_soft_magneon = 1; mag_frame(seed, 1);
        for (int i = 0; i < W * H; i++) bad += fb0[i] != sNatFB[i];
        h = fnv(h, sNatFB, sizeof fb0);
    }
    printf("magneon: %d frames, %ld rectangles, hash %08x, %ld pixels differ, groups of four read as pairs %ld, one by one %ld\n",
           frames, rects, (unsigned)h, bad, rows_pair, rows_other);
    return bad != 0;
}
