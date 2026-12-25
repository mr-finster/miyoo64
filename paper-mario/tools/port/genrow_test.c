/* genrow_test.c: PM64_GENROW (the generic combiner's table as NEON rows), PM64_TEXROW (texel-only draws in texture x
 * shade's rows) and PM64_OWNROWS (the owned edges' triangles in tri_rows) through the real renderer, 2026-12-25.
 * Includes bench/kit/gfx_soft.c and draws random triangles (textures of random size, wrap and texels, random shades,
 * depths and perspective) with random combines (the operand table and the fast paths) and plain shaders, blended and not,
 * depth tested and not, with the owned-edge rule and without. Prints a hash for every 50 triangles, and how many triangles
 * had a combine only the table covers. No ROM.
 *
 *   genrow_test [seed] [triangles]   run it with the three switches 0 and 1: the output must be the same
 * Build and run: tools/port/genrow_test.sh (ARM under qemu-arm). */
#include "gfx_soft.c"

#include <stdarg.h>

u32 gPortProfFrame[PROF_COUNT];
struct GfxDimensions gfx_current_dimensions = { 320, 240, 1.0f };
int gfx_trace_frames;
void port_fb_tile_note(void *t, unsigned int b) { (void)t; (void)b; }
void port_log(const char *fmt, ...) { (void)fmt; }
void port_log_always(const char *fmt, ...) { (void)fmt; }
u32 port_time_us(void) { return 0; }
void gfx_cc_get_features(uint32_t id, struct CCFeatures *cc) { (void)id; memset(cc, 0, sizeof(*cc)); }

static uint32_t rs = 1;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float frnd(float a, float b) { return a + (b - a) * (float)(rnd() & 0xFFFFFF) / 16777216.0f; }
#define W 320
#define H 240
static struct ShaderProgram gProg;
/* the combines of the game's census that take the table, each used one time in three (else random) */
static const uint32_t kReal[][3] = {
    { 0x20A203, 0xFF13FF7F, 1 }, { 0xFFFE03, 0xFFFE79F8, 1 }, { 0x61A5FF, 0x1F10D23F, 1 }, { 0x10E5E0, 0x230B157F, 1 },
    { 0x6096C1, 0x332DFEFF, 0 }, { 0x119A40, 0x100D737F, 1 }, { 0x60B2C1, 0x3365FEFF, 0 }, { 0x262AC3, 0x10FC9238, 1 },
    { 0x5096A1, 0x332DFEFF, 0 }, { 0xFFFE60, 0xF50CF37F, 1 }, { 0x10FEA0, 0xF30FF2FF, 1 }, { 0x20A2AA, 0xF00FFE2D, 1 },
    { 0x251A47, 0x77FCAA3E, 1 },
};
int main(int argc, char **argv) {
    static uint32_t buf[64 * 64];
    static const int size[] = { 1, 8, 16, 32, 64, 24, 48, 7 };
    const int n = argc > 2 ? atoi(argv[2]) : 20000;
    uint32_t t[2]; long table = 0; uint64_t h = 1469598103934665603ull;
    if (argc > 1) rs = (uint32_t)atoi(argv[1]) * 2654435761u + 1u;
    gfx_soft_init();
    gfx_soft_set_viewport(0, 0, W, H); gfx_soft_set_scissor(0, 0, W, H);
    gProg.cc.used_textures[0] = gProg.cc.used_textures[1] = true;
    t[0] = gfx_soft_new_texture(); t[1] = gfx_soft_new_texture();
    gfx_soft_start_frame();
    for (int i = 0; i < n; i++) {
        if (i % 8 == 0)
            for (int k = 0; k < 2; k++) {
                const int w = size[rnd() % 8], hh = size[rnd() % 8], hard = rnd() % 3;
                for (int j = 0; j < w * hh; j++) buf[j] = hard ? rnd() : (rnd() & 1 ? 0xFFFFFFFFu : 0);
                gfx_soft_select_texture(k, t[k]);
                gfx_soft_upload_texture((uint8_t *)buf, w, hh, GU_PSM_8888);
                gfx_soft_set_sampler_parameters(k, true, rnd() % 3 ? 0 : rnd() % 3, rnd() % 3 ? 0 : rnd() % 3);
            }
        if (i % 2 == 0) {
            uint8_t p[4], e[4]; int32_t map[6];
            const uint32_t *const r = kReal[rnd() % (sizeof(kReal) / sizeof(kReal[0]))];
            const bool real = rnd() % 3 == 0;
            for (int k = 0; k < 4; k++) { p[k] = (uint8_t)(rnd() % 4 ? rnd() : 255); e[k] = (uint8_t)(rnd() % 4 ? rnd() : 0); }
            for (int k = 0; k < 2; k++) { map[3 * k] = rnd() % 2 ? 65536 : (int32_t)(rnd() % 131072); map[3 * k + 1] = (int32_t)(rnd() % (64 << 16)); map[3 * k + 2] = 0; }
            gfx_soft_pm_k4((uint16_t)rnd());
            gfx_soft_pm_generic(true, real ? r[0] : rnd() & 0xFFFFFF, real ? r[1] : rnd(), real ? r[2] : rnd() % 4 != 0, p, e, (uint8_t)rnd(), 0, 0, map);
            sGen.shroud = rnd() % 8 ? 0 : rnd() % 33;
            sGen.sh[0] = (uint8_t)rnd(); sGen.sh[1] = (uint8_t)rnd(); sGen.sh[2] = (uint8_t)rnd();
            if (rnd() % 4 == 0) { /* no generic combine: a plain shader */
                gfx_soft_pm_generic(false, 0, 0, false, p, e, 0, 0, 0, map);
                gProg.rgb_tex = rnd() % 5 != 0; gProg.rgb_in = rnd() % 3 == 0; gProg.a_tex = rnd() % 4 != 0; gProg.a_in = rnd() & 1;
                gProg.rgb_texa = rnd() % 8 == 0; gProg.rgb_decal = rnd() % 8 == 0;
            }
            gfx_soft_set_own_edges(rnd() & 1);
            gProg.cc.opt_alpha = rnd() % 3 != 0; gProg.cc.opt_texture_edge = gProg.cc.opt_alpha && rnd() % 4 == 0;
            sCurShader = &gProg;
            gfx_soft_set_use_alpha(gProg.cc.opt_alpha);
            gfx_soft_set_depth_test(rnd() % 4 != 0); gfx_soft_set_depth_mask(rnd() % 3 != 0); gfx_soft_set_zmode_decal(rnd() % 6 == 0);
            gfx_soft_bilinear = rnd() % 4 != 0;
        }
        table += sGen.on && sGen.fast == 0 && (sGen.t0 || sGen.t1);
        SoftVtx v[3]; memset(v, 0, sizeof(v));
        const float cx = frnd(0, W), cy = frnd(0, H), s = rnd() % 8 ? 40 : 200;
        const bool flatw = rnd() % 3 == 0, flatc = rnd() % 3 == 0;
        for (int k = 0; k < 3; k++) {
            v[k].x = cx + frnd(-s, s); v[k].y = cy + frnd(-s, s); v[k].z = frnd(0.0f, 1.0f); v[k].invw = flatw ? 1.0f : frnd(0.1f, 1.0f);
            v[k].u = frnd(-3, 3) * v[k].invw; v[k].v = frnd(-3, 3) * v[k].invw;
            v[k].r = (uint8_t)rnd(); v[k].g = (uint8_t)rnd(); v[k].b = (uint8_t)rnd(); v[k].a = (uint8_t)rnd();
            if (flatc && k) { v[k].r = v[0].r; v[k].g = v[0].g; v[k].b = v[0].b; v[k].a = v[0].a; }
        }
        gfx_soft_draw_triangles((float *)v, sizeof(v) / sizeof(float), 1);
        if (i % 50 == 49) {
            for (int k = 0; k < sW * sH; k++) { h = (h ^ sFB[k]) * 1099511628211ull; if (sZB) h = (h ^ sZB[k]) * 1099511628211ull; }
            printf("%d %016llx\n", i + 1, (unsigned long long)h);
        }
        if (i % 400 == 399) gfx_soft_clear_depth();
    }
    printf("triangles %d, through the table %ld, hash %016llx\n", n, table, (unsigned long long)h);
    return 0;
}
