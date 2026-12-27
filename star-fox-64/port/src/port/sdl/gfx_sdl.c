/**
 * SDL2 window backend (desktop debug). Presents the software rasterizer's
 * framebuffer and feeds input/quit events. The handheld build uses the SDL 1.2
 * variant with the dynamic-resolution ladder (gfx_sdl12.c); this one keeps it simple:
 * a fixed WxH window showing the rasterizer output 1:1.
 *
 * Headless (SDL_VIDEODRIVER=dummy): renderer creation may fail; that is
 * non-fatal — frames are still rasterized and can be dumped to PPM via
 * gfx_soft_dump_ppm() (see SF64_DUMP handling below).
 */
#ifndef HANDHELD /* the handheld build uses the SDL 1.2 backend in gfx_sdl12.c */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "port.h"
#include <stdbool.h>
#include <string.h>

#include <SDL2/SDL.h>

#include "gfx_window_manager_api.h"
#include "savestate.h"

/* Framebuffer owned by the rasterizer (gfx_soft.c). */
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern void gfx_soft_dump_ppm(const char *path); /* dumps current FB; no-op if none */

/* Input + lifecycle hooks (controller_sdl.c / main.c). */
extern void controller_sdl_key(int sdl_scancode, bool down);
extern void port_request_exit(void);

static SDL_Window   *sWindow   SAVESTATE_EXCLUDE;
static SDL_Renderer *sRenderer SAVESTATE_EXCLUDE;
static SDL_Texture  *sTexture  SAVESTATE_EXCLUDE;
static int sW = 320, sH = 240;      /* internal render resolution (N64 4:3) */
static int sScale = 2;              /* desktop window zoom */
static int sTexW SAVESTATE_EXCLUDE, sTexH SAVESTATE_EXCLUDE; /* texture size = rasterizer FB size */
static const char *sDumpDir SAVESTATE_EXCLUDE; /* SF64_DUMP: dir to write frame PPMs into */
static long sDumpEvery SAVESTATE_EXCLUDE, sFrame SAVESTATE_EXCLUDE; /* dump counter must not rewind on load */
static long sDumpFrom SAVESTATE_EXCLUDE;   /* SF64_DUMP_FROM: first frame eligible for a dump */
static int sIntPct SAVESTATE_EXCLUDE = 100;    /* SF64_INTRES=<pct>: 3D internal size, for testing the 2D-native composite */
extern void gfx_soft_set_render_res(int nat_w, int nat_h, int int_w, int int_h);

static void gfx_sdl_init(const char *game_name, bool start_in_fullscreen) {
    (void)start_in_fullscreen;
    const char *env;
    if ((env = getenv("SF64_W"))) sW = atoi(env);
    if ((env = getenv("SF64_H"))) sH = atoi(env);
    if ((env = getenv("SF64_SCALE"))) sScale = atoi(env);
    sDumpDir = getenv("SF64_DUMP");
    sDumpEvery = (env = getenv("SF64_DUMP_EVERY")) ? atol(env) : 60;
    sDumpFrom = (env = getenv("SF64_DUMP_FROM")) ? atol(env) : 0;
    if ((env = getenv("SF64_INTRES"))) { sIntPct = atoi(env); if (sIntPct < 25 || sIntPct > 100) sIntPct = 100; }
    /* SF64_CONV=1 (test only): the device's CONVERT layout (gfx_sdl12.c apply_res) -- the 3D renders
     * 240 wide for the square panel (gfx_persp_aspect 1) under a 320x240 2D -- so a desktop sweep
     * compares with the device binary's under qemu pixel for pixel (x86 = ARM, round 11). */
    int conv_w = sW;
    if ((env = getenv("SF64_CONV")) && env[0] == '1') { extern float gfx_persp_aspect; gfx_persp_aspect = 1.0f; conv_w = sH; }
    gfx_soft_set_render_res(sW, sH, (conv_w * sIntPct / 100) & ~1, (sH * sIntPct / 100) & ~1);
    { extern int gfx_soft_bilinear; const char *b = getenv("SF64_BILINEAR"); if (b && b[0]) gfx_soft_bilinear = (b[0] == '1'); } /* unset = keep the SMOOTH default (round 13: it used to force SHARP) */
    { extern int gfx_soft_magbilin; const char *b = getenv("SF64_MAGBILIN"); if (b && b[0]) gfx_soft_magbilin = (b[0] == '1'); }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    }
    sWindow = SDL_CreateWindow(game_name ? game_name : "MK64",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               sW * sScale, sH * sScale, SDL_WINDOW_SHOWN);
    if (sWindow) {
        sRenderer = SDL_CreateRenderer(sWindow, -1, SDL_RENDERER_SOFTWARE);
        if (!sRenderer) fprintf(stderr, "SDL_CreateRenderer failed: %s (headless?)\n", SDL_GetError());
    }
    SDL_ShowCursor(SDL_DISABLE);
}

static void gfx_sdl_get_dimensions(uint32_t *width, uint32_t *height) {
    *width = (uint32_t)sW;
    *height = (uint32_t)sH;
}

static void gfx_sdl_handle_events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
            case SDL_QUIT:
                port_request_exit();
                break;
            case SDL_KEYDOWN:
                if (e.key.keysym.sym == SDLK_ESCAPE) { port_request_exit(); break; }
                controller_sdl_key(e.key.keysym.scancode, true);
                break;
            case SDL_KEYUP:
                controller_sdl_key(e.key.keysym.scancode, false);
                break;
            default: break;
        }
    }
}

/* Desktop: paced to the game's frame length (gVIsPerFrame x 1/60 s) unless
 * SF64_FAST=1 (headless test runs go as fast as the host allows). */
static uint32_t sFrameMs = 33;
void port_set_frame_vis(int vis) {
    if (vis < 1) vis = 1;
    if (vis > 4) vis = 4;
    sFrameMs = (uint32_t) (vis * 1000 + 30) / 60;
}

static bool gfx_sdl_start_frame(void) {
    static int sFast = -1;
    static uint32_t sDeadline;
    if (sFast < 0) { const char *e = getenv("SF64_FAST"); sFast = e && e[0] == '1'; }
    if (!sFast) {
        const uint32_t now = SDL_GetTicks();
        if (sDeadline == 0 || (int32_t) (now - sDeadline) > 100) sDeadline = now;
        if ((int32_t) (sDeadline - now) > 0) SDL_Delay(sDeadline - now);
        sDeadline += sFrameMs;
    }
    return true; /* no frameskip on desktop */
}

static void ensure_texture(int w, int h) {
    if (sTexture && sTexW == w && sTexH == h) return;
    if (sTexture) { SDL_DestroyTexture(sTexture); sTexture = NULL; }
    if (sRenderer) {
        sTexture = SDL_CreateTexture(sRenderer, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, w, h);
    }
    sTexW = w; sTexH = h;
}

/* the desktop build draws both pictures of a frame (../gfx/between.h) whenever there is one: SF64_BETWEEN=0, never */
static int sIsFirst SAVESTATE_EXCLUDE;
unsigned gPortTwo[4] SAVESTATE_EXCLUDE; /* (the log: gfx_sdl12.c) */
int port_gfx_two_pictures(void) {
    extern int between_ready(void);
    static int two SAVESTATE_EXCLUDE = -1;
    if (two < 0) { const char *e = getenv("SF64_BETWEEN"); two = !(e && e[0] == '0'); }
    sIsFirst = two && between_ready();
    gPortTwo[sIsFirst ? 0 : 1]++;
    return sIsFirst;
}
void port_gfx_first_picture_done(void) { sIsFirst = 0; }

static void gfx_sdl_swap_buffers_begin(void) {
    int w = 0, h = 0;
    uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
    if (!fb || w <= 0 || h <= 0) return;

    if (sRenderer) {
        ensure_texture(w, h);
        if (sTexture) {
            const unsigned char *g = port_vi_gamma8(); /* the N64 VI's gamma, when on */
            static uint32_t *sGammaFB SAVESTATE_EXCLUDE;
            static int sGammaN SAVESTATE_EXCLUDE;
            const uint32_t *show = fb;
            if (g) {
                if (sGammaN != w * h) { free(sGammaFB); sGammaFB = malloc((size_t)w * h * 4); sGammaN = sGammaFB ? w * h : 0; }
                if (sGammaFB) {
                    for (int i = 0; i < w * h; i++) {
                        const uint32_t p = fb[i];
                        sGammaFB[i] = (p & 0xFF000000u) | ((uint32_t)g[(p >> 16) & 0xFF] << 16) | ((uint32_t)g[(p >> 8) & 0xFF] << 8) | g[p & 0xFF];
                    }
                    show = sGammaFB;
                }
            }
            SDL_UpdateTexture(sTexture, NULL, show, w * (int)sizeof(uint32_t));
            SDL_RenderClear(sRenderer);
            SDL_RenderCopy(sRenderer, sTexture, NULL, NULL);
            SDL_RenderPresent(sRenderer);
        }
    }
    if (sDumpDir && sDumpEvery > 0 && sFrame >= sDumpFrom && (sFrame % sDumpEvery) == 0) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s_%06ld.ppm", sDumpDir, sIsFirst ? "between" : "frame", sFrame);
        gfx_soft_dump_ppm(path);
    }
    { /* SF64_TRACE_AT=<frame>: arm gfx_pc's per-draw trace for 2 frames there */
        static long sTraceAt = -2;
        if (sTraceAt == -2) { const char *e = getenv("SF64_TRACE_AT"); sTraceAt = e ? atol(e) : -1; }
        if (sTraceAt >= 0 && sFrame == sTraceAt && !sIsFirst) { extern int gfx_trace_frames; gfx_trace_frames = 2; }
    }
    if (!sIsFirst) sFrame++;
}

static void gfx_sdl_swap_buffers_end(void) { }

static double gfx_sdl_get_time(void) { return SDL_GetTicks() / 1000.0; }

/* Unused by gfx_pc.c on this backend — safe stubs. */
static void gfx_sdl_set_keyboard_callbacks(bool (*d)(int), bool (*u)(int), void (*a)(void)) { (void)d;(void)u;(void)a; }
static void gfx_sdl_set_fullscreen_changed_callback(void (*cb)(bool)) { (void)cb; }
static void gfx_sdl_set_fullscreen(bool e) { (void)e; }
static void gfx_sdl_main_loop(void (*run)(void)) { while (1) run(); }

struct GfxWindowManagerAPI gfx_sdl = {
    gfx_sdl_init,
    gfx_sdl_set_keyboard_callbacks,
    gfx_sdl_set_fullscreen_changed_callback,
    gfx_sdl_set_fullscreen,
    gfx_sdl_main_loop,
    gfx_sdl_get_dimensions,
    gfx_sdl_handle_events,
    gfx_sdl_start_frame,
    gfx_sdl_swap_buffers_begin,
    gfx_sdl_swap_buffers_end,
    gfx_sdl_get_time,
};

#endif /* !HANDHELD */
