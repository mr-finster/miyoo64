/**
 * Miyoo Mini window backend: SDL 1.2, a 640x480 32 bpp screen; the game renders its own 320x240
 * and the present thread doubles it.
 *
 * - The soft rasterizer renders ARGB8888 at gfx_current_dimensions; present
 *   converts to the screen format. A dynamic-resolution ladder (RES_LADDER)
 *   renders smaller under load and NN-upscales in the same pass.
 * - Pacing: 30 fps via SDL_GetTicks, up to FRAMESKIP_MAX skipped renders in
 *   a row when behind (logic always runs).
 * - MENU (Escape) opens the overlay (miyoo_menu.c).
 * - Power: SIGTERM (the OS shutting the app down) exit-saves, so the next start offers RESUME GAME.
 */
#if defined(HANDHELD)

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <SDL/SDL.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include <poll.h>
#include <time.h>

#include "gfx_window_manager_api.h"
#include "handheld_menu.h"
#include "savestate.h"
#if defined(HH_BETWEEN)
#include "hh_between.h"
#endif
#include "port.h"

/* Mirror of gfx_pc.h's GfxDimensions (that header drags in Gfx/ultra types).
 * gfx_pc reads it only at init; the res ladder pokes it directly. */
struct GfxDimensions { uint32_t width, height; float aspect_ratio; };
extern struct GfxDimensions gfx_current_dimensions;

/* Miyoo Mini: a 640x480 panel. The game renders its own 320x240 (4:3, so hh_screen.c keeps the
 * N64's projections and the HUD as laid out) and the present thread doubles it on the second
 * core (notes/miyoo.md). */
#define SCREEN_W 640
#define SCREEN_H 480
#define BASE_W 320
#define BASE_H 240
#define FRAMERATE 30
#define FRAME_TIME_MS (1000 / FRAMERATE)
/* Max consecutive skipped renders. 1 (not 2): when the device can't hold
 * 30 fps, render-skip-render-skip is a steady 15 fps; allowing 2 skips
 * makes 3-frame stutter bursts that read as "choppy". */
#define FRAMESKIP_MAX 1

#ifndef SDL_TRIPLEBUF
#define SDL_TRIPLEBUF SDL_DOUBLEBUF
#endif

extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern void port_request_exit(void);
extern void controller_handheld_key(int sym, int down);

static SDL_Surface *sScreen SAVESTATE_EXCLUDE; /* live SDL video surface */
static void present_acquire(void);
static void present_release(void);
static int present_thread(void *arg);
static uint32_t sStage32[BASE_W * BASE_H] SAVESTATE_EXCLUDE; /* the frame at the render size */
static int sStageW SAVESTATE_EXCLUDE, sStageH SAVESTATE_EXCLUDE;
static SDL_mutex *sPresentLock SAVESTATE_EXCLUDE;
static SDL_cond *sPresentCond SAVESTATE_EXCLUDE;
static SDL_Thread *sPresentThread SAVESTATE_EXCLUDE;
static volatile int sPresentPending SAVESTATE_EXCLUDE, sPresentBusy SAVESTATE_EXCLUDE;
/* The present (round 19, FZX 1b73772..bbeb879 / its round-12 device bench: staging 2.0-2.1 ms,
 * direct 1.6, direct + prefetch 1.5): default 2 converts a native picture straight into
 * the 16-bit screen surface with the source prefetched ahead; BK_PRES=0: through sStage as
 * before, 1: direct without the prefetch. The same pixels either way. */
static int sPresMode SAVESTATE_EXCLUDE = -1;
static volatile int sPresentDirect SAVESTATE_EXCLUDE; /* the pending picture is already in the surface */

static bool sDoRender SAVESTATE_EXCLUDE = true;
static int sSkipsInARow SAVESTATE_EXCLUDE;
static uint32_t sLastFrameMs SAVESTATE_EXCLUDE; /* pacing: wall clock, never restore */
static volatile sig_atomic_t sResumeSave SAVESTATE_EXCLUDE;

/* Display modes (handheld menu "DISPLAY"):
 *  CONVERT (default): render at the output size -- 3D FOV adapts via aspect
 *      ratio, 2D/HUD maps onto the output width, nothing clipped.
 *  STRETCH: render internal 320x240 (N64 aspect), squash to 240 on present.
 *  CROP: render 320x240, present the centered 240 columns 1:1 -- authentic
 *      proportions, HUD edges clipped (the SM64 port's approach). */
int gHandheldDisplayMode SAVESTATE_EXCLUDE = HH_DISPLAY_CONVERT; /* a setting, not game state */

/* Dynamic resolution ladder as a percentage of the base render size
 * (index 0 = native). Only the 3D (perspective) pass renders at this size;
 * 2D (HUD, text, menus) always renders at the base size and the backend
 * composites the two (gfx_soft.c). MK64_DYNRES=0 disables the ladder. */
static const int sResPct[] = { 100, 95, 90, 85, 80, 75, 70, 65, 60, 55, 50, 45, 40, 35, 30 }; /* 55..30: the user's 30% look, 2026-09-27 */
#define RES_STEPS ((int)(sizeof(sResPct) / sizeof(sResPct[0])))
static int sResIdx SAVESTATE_EXCLUDE;     /* current ladder position */
static int sResEnabled SAVESTATE_EXCLUDE; /* MK64_DYNRES=0 disables the ladder */

extern void gfx_soft_set_render_res(int nat_w, int nat_h, int int_w, int int_h);

static void apply_res(int idx) {
    if (idx < 0) idx = 0;
    if (idx >= RES_STEPS) idx = RES_STEPS - 1;
    sResIdx = idx;
    const int base_w = BASE_W, base_h = BASE_H; /* always the N64's 4:3 */
    const int int_w = (base_w * sResPct[idx] / 100) & ~1;
    const int int_h = (base_h * sResPct[idx] / 100) & ~1;
    /* gfx_pc's dimensions are the NATIVE size; the backend swaps them to the
     * internal size for the duration of each 3D batch. */
    gfx_current_dimensions.width = (uint32_t)base_w;
    gfx_current_dimensions.height = (uint32_t)base_h;
    gfx_current_dimensions.aspect_ratio = (float)base_w / (float)base_h;
    gfx_soft_set_render_res(base_w, base_h, int_w, int_h);
}

void gfx_sdl12_set_display_mode(int mode) {
    if (mode < 0 || mode > HH_DISPLAY_CROP) mode = HH_DISPLAY_CONVERT;
    gHandheldDisplayMode = mode;
    apply_res(sResIdx); /* re-derive the render size for the new base */
}

/* Menu "RESOLUTION": FULL (locked native, default) vs DYNAMIC (the ladder). */
static int sResEnvForced SAVESTATE_EXCLUDE;
void gfx_sdl12_set_res_dynamic(int on) {
    if (sResEnvForced) return; /* MK64_DYNRES pins it for testing */
    sResEnabled = on ? 1 : 0;
    if (!sResEnabled) apply_res(0); /* back to native and stay there */
}
int gfx_sdl12_get_res_dynamic(void) { return sResEnabled; }

/* Menu "3D RES" (device round 14): a FIXED internal 3D size the user steps
 * through by hand -- the ladder stays off. 100 = native (unified backend, the
 * cheapest rung); anything lower renders the 3D world smaller and nearest-
 * upscales it under the crisp native 2D/HUD, at a ~2 ms composite cost, so 95
 * is not worth it -- the first useful step is 90. Persisted as intres= in
 * mk64_display.cfg; the shipped default is 85 (chosen on hardware, round 15). */
void gfx_sdl12_set_res_pct(int pct) {
    int best = 0;
    for (int i = 0; i < RES_STEPS; i++) if (abs(sResPct[i] - pct) < abs(sResPct[best] - pct)) best = i;
    if (sResEnvForced && sResEnabled) return; /* MK64_DYNRES=1 pins the ladder for testing */
    sResEnabled = 0;
    apply_res(best);
}
int gfx_sdl12_get_res_pct(void) { return sResPct[sResIdx]; }
int gfx_sdl12_step_res_pct(int dir) { /* dir: -1 = smaller (next rung), +1 = larger */
    int idx = sResIdx + (dir < 0 ? 1 : -1);
    if (idx < 0) idx = 0;
    if (idx >= RES_STEPS) idx = RES_STEPS - 1;
    gfx_sdl12_set_res_pct(sResPct[idx]);
    return sResPct[sResIdx];
}

/* SDL_TRIPLEBUF flips by panning /dev/fb0 across three pages. A process that
 * dies panned to page 2 or 3 leaves the display there, and the next app
 * (the launcher) draws into page 1 while the panel shows another page: a "split"
 * screen that a screenshot (which reads page 1) shows as normal. Pan back to
 * page 1 on the way out -- a normal exit and any crash. open/ioctl/close only,
 * so it is safe inside a signal handler. */
static void fb_unpan(void) {
    const int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) return;
    struct fb_var_screeninfo v;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0 && v.yoffset != 0) {
        v.yoffset = 0;
        ioctl(fd, FBIOPAN_DISPLAY, &v);
    }
    close(fd);
}
/* A fatal signal: give the panel back, then the port's report (hh_boot.c: where it died,
 * the threads) and the default action. */
extern void hh_crash_handler_chain(int sig, siginfo_t *si, void *uc);
static void fatal_handler(int sig, siginfo_t *si, void *uc) {
    fb_unpan();
    hh_crash_handler_chain(sig, si, uc);
}

/* Onion / the stock OS end an app with SIGTERM (the power button's shut down): the handler asks
 * the game loop for an exit save and a quit, as EXIT GAME does, so RESUME GAME picks up there next
 * time. */
static volatile sig_atomic_t sTermRequested SAVESTATE_EXCLUDE;
/* When it came (CLOCK_MONOTONIC, ms; clock_gettime is async-signal-safe): the log says how long the game took
 * to reach the frame boundary that saves. Onion SIGKILLs ~1.4 s after its SIGTERM (onion_sim, 2026-10-16). */
static volatile long sTermAtMs SAVESTATE_EXCLUDE;
static long term_now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000; }
static void term_handler(int sig) { (void)sig; if (!sTermRequested) sTermAtMs = term_now_ms(); sTermRequested = 1; }
/* The MENU overlay and the RESUME GAME prompt step aside when it comes (as in the other ports' kits): up to
 * 1.1.1 they ignored it, and with the menu open Onion's power-off (a sleep left with the menu up) killed the
 * game ~1.4 s later with no auto save. */
int handheld_power_pending(void) { return sTermRequested; }

/* The panel, opened at its size (also hh_romscreen.c's first-start screens, so they fill a Mini v4 / Flip as the game
 * does and the game's mode switch keeps the size). */
SDL_Surface *gfx_miyoo_open_panel(void) {
    /* the Mini's SDL (MI_GFX) is 32 bpp and turns the picture for the panel itself */
    SDL_Surface *s = NULL;
    { /* Mini v4 / Mini Flip: a 750x560 panel (752x560 framebuffer). BK_FLIPFILL (default on): the panel opened at
       * /dev/fb0's visible size (BK_MIYOO_MODE=<w>x<h> forces one, tests) and the picture scaled to its full height
       * (blit_stage_to_screen); a Mini's 640x480 keeps the exact 2x. BK_FLIPFILL=0: 640x480 as before (the OS
       * shows it with a border). */
        int mw = 0, mh = 0;
        const char *e = getenv(HH_ENV("FLIPFILL"));
        const int fill = !(e && e[0] == '0');
        const char *m = getenv(HH_ENV("MIYOO_MODE"));
        if (m && sscanf(m, "%dx%d", &mw, &mh) != 2) mw = mh = 0;
        if (!mw) {
            const int fd = open("/dev/fb0", O_RDONLY);
            if (fd >= 0) {
                struct fb_var_screeninfo vi;
                if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) == 0) { mw = (int)vi.xres; mh = (int)vi.yres; }
                close(fd);
            }
        }
        fprintf(stderr, "gfx_sdl12: panel %dx%d%s\n", mw, mh, m ? " (BK_MIYOO_MODE)" : " (/dev/fb0)");
        if (fill && mw >= SCREEN_W && mh >= SCREEN_H && (mw != SCREEN_W || mh != SCREEN_H) && mw <= 1280 && mh <= 960) {
            s = SDL_SetVideoMode(mw, mh, 32, SDL_HWSURFACE | SDL_DOUBLEBUF);
            if (!s) fprintf(stderr, "gfx_sdl12: %dx%d refused (%s); 640x480\n", mw, mh, SDL_GetError());
        }
    }
    if (!s) s = SDL_SetVideoMode(SCREEN_W, SCREEN_H, 32, SDL_HWSURFACE | SDL_DOUBLEBUF);
    if (!s) {
        s = SDL_SetVideoMode(SCREEN_W, SCREEN_H, 16, SDL_HWSURFACE | SDL_DOUBLEBUF);
    }
    if (s) fprintf(stderr, "gfx_sdl12: %dx%d, %d bpp, pitch %d\n", s->w, s->h, s->format->BitsPerPixel, s->pitch);
    return s;
}

static void gfx_sdl12_init(const char *game_name, bool start_in_fullscreen) {
    (void)game_name; (void)start_in_fullscreen;
    /* No SDL_INIT_TIMER: nothing uses SDL timers (SDL_GetTicks/SDL_Delay work
     * without it), and SDL 1.2's threaded timer wakes every 1 ms for good. */
    SDL_Init(SDL_INIT_VIDEO);
    { /* debug.cfg bilinear=0 / magbilin=0 (-> OOT_*): the desktop backend's A/B switches */
        extern int gfx_soft_bilinear, gfx_soft_magbilin;
        const char *b = getenv(HH_ENV("BILINEAR"));
        if (b && b[0]) gfx_soft_bilinear = (b[0] == '1');
        b = getenv(HH_ENV("MAGBILIN"));
        if (b && b[0]) gfx_soft_magbilin = (b[0] == '1');
    }
    SDL_ShowCursor(SDL_DISABLE);
    sScreen = gfx_miyoo_open_panel();
    if (!sScreen) {
        fprintf(stderr, "gfx_sdl12: SDL_SetVideoMode failed: %s\n", SDL_GetError());
        exit(1);
    }
    { /* Resolution: FULL 240 by default (device round 7: native res is now
       * cheap -- the unified backend drops the composite at 240 -- so lock it
       * and never change resolution. The DYNAMIC ladder is a menu option for
       * a track that can't hold 30 at native. MK64_DYNRES overrides for tests:
       * =1 forces dynamic, =0 forces full; unset uses the saved setting
       * (loaded by handheld_menu_init -> gfx_sdl12_set_res_dynamic). */
        const char *e = getenv(HH_ENV("DYNRES"));
        if (e) { sResEnabled = (e[0] != '0'); sResEnvForced = 1; }
        else   sResEnabled = 0; /* saved setting applied at menu init */
    }
    apply_res(0);
    { /* 3D internal resolution in percent (BK_INTRES, debug.cfg, a developer knob for A/B):
       * 100 unless set. The user's call for every port (2026-09-24): no 3D options, the 3D at
       * 100% with SMOOTH, and the M3 gate read there. */
        const char *e = getenv(HH_ENV("INTRES"));
        gfx_sdl12_set_res_pct(e && atoi(e) > 0 ? atoi(e) : 100);
    }
    atexit(fb_unpan);
    {
        struct sigaction sa;
        const int sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT };
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = fatal_handler;
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK; /* the port's alternate stack (hh_boot.c) */
        sigemptyset(&sa.sa_mask);
        for (unsigned i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) sigaction(sigs[i], &sa, NULL);
    }
    signal(SIGTERM, term_handler);
    { extern int miyoo_worker_start(void); (void)miyoo_worker_start(); } /* the second core (gfx_soft.c SplitJob); BK_THREADS=1: off */
    sPresentLock = SDL_CreateMutex();
    sPresentCond = SDL_CreateCond();
    sPresentThread = SDL_CreateThread(present_thread, NULL);
    if (!sPresentThread) fprintf(stderr, "gfx_sdl12: present thread failed: %s\n", SDL_GetError());
    handheld_menu_init(sScreen);
    { /* Headless menu-layout check: render every zone to PPM and exit. */
        const char *td = getenv(HH_ENV("MENU_TEST"));
        if (td && td[0]) { handheld_menu_test_dump(td); exit(0); }
    }
}

static void gfx_sdl12_set_keyboard_callbacks(bool (*on_key_down)(int scancode),
                                             bool (*on_key_up)(int scancode),
                                             void (*on_all_keys_up)(void)) {
    (void)on_key_down; (void)on_key_up; (void)on_all_keys_up; /* unused (beckerd path) */
}

static void gfx_sdl12_set_fullscreen_changed_callback(void (*cb)(bool)) { (void)cb; }
static void gfx_sdl12_set_fullscreen(bool enable) { (void)enable; }
static void gfx_sdl12_main_loop(void (*run_one_game_iter)(void)) { run_one_game_iter(); }

static void gfx_sdl12_get_dimensions(uint32_t *width, uint32_t *height) {
    *width = gfx_current_dimensions.width ? gfx_current_dimensions.width : SCREEN_W;
    *height = gfx_current_dimensions.height ? gfx_current_dimensions.height : SCREEN_H;
}

extern int miyoo_menu_key(int down); /* miyoo_sleepsave.c: the menu opens as MENU is let go; MENU+POWER is a screenshot */
static void gfx_sdl12_handle_events(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_KEYDOWN:
                if (event.key.keysym.sym == SDLK_ESCAPE) { (void)miyoo_menu_key(1); break; } /* MENU: on its release, below */
                controller_handheld_key(event.key.keysym.sym, 1);
                break;
            case SDL_KEYUP:
                if (event.key.keysym.sym == SDLK_ESCAPE) { /* MENU button */
                    if (!miyoo_menu_key(0)) break;
                    if (savestate_boot_load_pending()) break; /* nor as the menu's backdrop: the resume is a few frames away */
                    { extern void hh_input_menu(void); hh_input_menu(); } /* a test's script ends (hh_input.c) */
                    { const u32 t0 = port_time_us();
                      present_acquire();
                      handheld_menu_run(sScreen);
                      present_release();
                      { extern void hh_os_rebase_clock(void); hh_os_rebase_clock(); } /* the menu's time is not game time */
                      { extern uint32_t hh_menu_us; hh_menu_us += port_time_us() - t0; } /* nor render time (hh_gfx.c) */
                      PORT_PROF_ADD(PROF_SLEEP, port_time_us() - t0); }
                    sLastFrameMs = SDL_GetTicks(); /* don't count menu time as lag */
                    break;
                }
                controller_handheld_key(event.key.keysym.sym, 0);
                break;
            case SDL_QUIT:
                port_request_exit();
                break;
        }
    }
#if defined(MIYOO)
    if (sTermRequested) {
        sTermRequested = 0;
        fprintf(stderr, "gfx_sdl12: SIGTERM %ld ms ago, exit save\n", term_now_ms() - sTermAtMs);
        savestate_request_exit_save();
    }
#endif
    if (sResumeSave) {
        /* the OS's power-off (SIGTERM): the auto save at the next iteration boundary, then quit.
         * EEPROM writes already hit disk. */
        sResumeSave = 0;
        savestate_request_resume_save();
    }
}

/* Pacing lives HERE and not in swap_buffers_begin: gfx_run skips the whole
 * render (including the swap) on a dropped frame, so state that only advances
 * in the swap would wedge into skipping forever after the first skip.
 * start_frame runs every logic frame.
 *
 * LOCKED-30 STRATEGY. Reactive skip-counting never held a lock; we PREDICT
 * from the measured frame profile (port.h buckets): work = iter - pacing, and
 * the ladder keeps work under budget at the HIGHEST resolution that fits.
 *
 * Device round 7 log finding: work is nearly FLAT across 144..216 (~26 ms
 * each) because the 3D raster is per-triangle-setup bound, not fill bound --
 * it barely scales with resolution. The old area-ratio prediction assumed
 * cost ~ pixels and so refused to climb past ~192. Now each rung REMEMBERS
 * its measured cost and the ladder trusts that: it probes upward whenever the
 * next rung is known (or estimated) to fit, and drops immediately on real
 * over-budget frames. The top rung (native, unified backend, no composite) is
 * usually the cheapest, so this settles at or near native. */
#define BUDGET_MS    31.5f  /* work ceiling; ~1.8 ms margin under the 33.3 ms frame */
#define UP_MARGIN_MS 2.0f   /* the next rung's estimate must beat budget by this */
#define EMA_ALPHA    0.18f
#define DROP_CONFIRM 3      /* consecutive raw over-budget rendered frames -> drop now */
#define UP_CONFIRM   24     /* ~0.8 s settled at a rung before probing up */
#define SETTLE       6      /* frames at a rung before its cost is "known" */

static float sEmaWork SAVESTATE_EXCLUDE = 16.0f, sEmaR3d SAVESTATE_EXCLUDE = 4.0f;
static float sRungMs[RES_STEPS] SAVESTATE_EXCLUDE; /* measured work EMA per rung (0 = unknown) */
static int sOverCount SAVESTATE_EXCLUDE, sRungFrames SAVESTATE_EXCLUDE;

/* Predicted work at rung `to` given the current scene: only the 3D raster
 * bucket moves, and it scales far weaker than pixel area (setup-bound), so
 * blend the linear and area ratios rather than assuming area. */
static float predict_work(int from, int to) {
    const float lin = (float)sResPct[to] / (float)sResPct[from];
    const float scale = 0.4f * lin + 0.6f * lin * lin;
    return sEmaWork - sEmaR3d + sEmaR3d * scale;
}

static void ladder_step(void) {
    extern int gfx_soft_last_frame_had_3d;
    /* Only rendered frames with 3D carry information: a skipped iteration is
     * cheap by construction, and a menu frame costs the same at every rung. */
    if (!sDoRender || !gfx_soft_last_frame_had_3d) { sOverCount = 0; return; }
    const u32 work_us = gPortProfLast[PROF_ITER] > gPortProfLast[PROF_SLEEP] ? gPortProfLast[PROF_ITER] - gPortProfLast[PROF_SLEEP] : 0;
    const float work = work_us / 1000.0f; /* iteration WORK: pacing sleep/menu/save excluded */
    const float r3d  = gPortProfLast[PROF_R3D] / 1000.0f;
    sEmaWork = sEmaWork * (1.0f - EMA_ALPHA) + work * EMA_ALPHA;
    sEmaR3d  = sEmaR3d  * (1.0f - EMA_ALPHA) + r3d  * EMA_ALPHA;
    sOverCount = (work > BUDGET_MS) ? sOverCount + 1 : 0;
    if (++sRungFrames >= SETTLE) sRungMs[sResIdx] = sEmaWork; /* remember this rung's real cost */

    /* Behind budget (sustained, or a short burst of over-budget frames): drop
     * a rung now. Seed the new rung's EMA from its remembered cost if known. */
    if ((sEmaWork > BUDGET_MS || sOverCount >= DROP_CONFIRM) && sResIdx < RES_STEPS - 1) {
        const int lo = sResIdx + 1;
        const float ar = (float)(sResPct[lo] * sResPct[lo]) / (float)(sResPct[sResIdx] * sResPct[sResIdx]);
        apply_res(lo);
        sEmaR3d *= ar;
        sEmaWork = sRungMs[lo] > 0.0f ? sRungMs[lo] : predict_work(sResIdx - 1, lo);
        sOverCount = 0; sRungFrames = 0;
        return;
    }
    /* Room to spare: probe one rung up when it's known (or estimated) to fit. */
    if (sResIdx > 0 && sRungFrames >= UP_CONFIRM) {
        const int hi = sResIdx - 1;
        const float est = sRungMs[hi] > 0.0f ? sRungMs[hi] : predict_work(sResIdx, hi);
        if (est < BUDGET_MS - UP_MARGIN_MS) {
            apply_res(hi);
            const float ar = (float)(sResPct[hi] * sResPct[hi]) / (float)(sResPct[sResIdx + 1] * sResPct[sResIdx + 1]);
            sEmaR3d *= ar; sEmaWork = est;
            sOverCount = 0; sRungFrames = 0;
        }
    }
}

/* Device round 14: deadline pacer. The old "min 33 ms between frame starts"
 * pacer skipped the NEXT render whenever a frame ran over 33 ms, and then
 * slept a full 31 ms after the 2 ms logic-only iteration -- so a course that
 * needs 36 ms per frame showed one picture every ~70 ms (a 15 fps cadence,
 * the v18 DK Jungle log: rendered 75/150 every window), and a 70 ms spike was
 * displayed for ~103 ms. The N64 itself never skips: it slows down. So:
 *   - on time            -> sleep to the deadline, render, deadline += 33
 *   - a little late      -> render NOW (the game runs slightly slow, smooth),
 *                           and the deadline restarts from now (no catch-up)
 *   - badly late (spike) -> one logic-only iteration, then render immediately
 *                           (no sleep after a skip -- that was the dead time)
 * A 36 ms course therefore renders every frame at ~28 fps instead of 15. */
#define LATE_SLOWDOWN_MS 24 /* late by up to this: render anyway (slow-mo floor ~17 fps... 33+24 = 57 ms) */
static uint32_t sDeadlineMs SAVESTATE_EXCLUDE;

/* OoT: frame pacing is the game scheduler's (hh_sched.c paces each gfx task to
 * 16.67 ms x R_UPDATE_RATE, like the N64 VI), so the window never sleeps or
 * skips here. (MK64's deadline pacer above stays for reference; unused.) */
static bool gfx_sdl12_start_frame(void) {
    (void)sDeadlineMs;
#if HH_EVEN == 1
    { extern void hh_even_begin(void); hh_even_begin(); } /* hh_even.h: the retrace this picture is begun at */
#endif
    sDoRender = true;
    sSkipsInARow = 0;
    sLastFrameMs = SDL_GetTicks();
    return true;
}

/* ARGB8888 -> RGB565 for one contiguous row of n pixels. NEON on the device
 * (8 px/iter, no gather): the per-frame present conversion was ~2 ms scalar. */
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
static void argb_row_to_565(uint16_t *dst, const uint32_t *src, int n) {
    int x = 0;
    if (sPresMode == 2) { /* the same loop with the source prefetched 512 bytes ahead */
        for (; x + 8 <= n; x += 8) {
            __builtin_prefetch(src + x + 128);
            const uint8x8x4_t p = vld4_u8((const uint8_t *)(src + x));
            const uint16x8_t r = vshll_n_u8(p.val[2], 8), g = vshll_n_u8(p.val[1], 8), b = vshll_n_u8(p.val[0], 8);
            vst1q_u16(dst + x, vorrq_u16(vorrq_u16(vandq_u16(r, vdupq_n_u16(0xF800)), vshrq_n_u16(vandq_u16(g, vdupq_n_u16(0xFC00)), 5)),
                                         vshrq_n_u16(vandq_u16(b, vdupq_n_u16(0xF800)), 11)));
        }
    }
    for (; x + 8 <= n; x += 8) {
        const uint8x8x4_t p = vld4_u8((const uint8_t *)(src + x)); /* .val[0]=B .1=G .2=R .3=A */
        const uint16x8_t r = vshll_n_u8(p.val[2], 8); /* R<<8 */
        const uint16x8_t g = vshll_n_u8(p.val[1], 8); /* G<<8 */
        const uint16x8_t b = vshll_n_u8(p.val[0], 8); /* B<<8 */
        const uint16x8_t out = vorrq_u16(vorrq_u16(
            vandq_u16(r, vdupq_n_u16(0xF800)),
            vshrq_n_u16(vandq_u16(g, vdupq_n_u16(0xFC00)), 5)),
            vshrq_n_u16(vandq_u16(b, vdupq_n_u16(0xF800)), 11));
        vst1q_u16(dst + x, out);
    }
    for (; x < n; x++) {
        const uint32_t s = src[x];
        dst[x] = (uint16_t)(((s >> 8) & 0xF800) | ((s >> 5) & 0x07E0) | ((s >> 3) & 0x001F));
    }
}
#else
static void argb_row_to_565(uint16_t *dst, const uint32_t *src, int n) {
    for (int x = 0; x < n; x++) {
        const uint32_t s = src[x];
        dst[x] = (uint16_t)(((s >> 8) & 0xF800) | ((s >> 5) & 0x07E0) | ((s >> 3) & 0x001F));
    }
}
#endif

/* The panel's 16 bits with an ordered dither (round 39, the user: "bad color banding" in the
 * skies). Dropping the low bits turned smooth gradients -- the half-resolution sky's bilinear doubling
 * most of all -- into visible steps; the N64 dithers its 16-bit frame buffer for the same reason. A 4x4
 * Bayer offset (0..7 on the 5-bit channels, 0..3 on green) is added, saturating, before the bits are
 * dropped: a colour the panel can show exactly stays exact, one between two levels comes out as the right
 * mix of both. y: the row's screen line (the pattern). BK_DITHER=0: plain truncation. */
static const uint8_t kBayer4[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static int sDither SAVESTATE_EXCLUDE = -1;
static inline int dither_on(void) {
    if (sDither < 0) { const char *e = getenv(HH_ENV("DITHER")); sDither = !(e && e[0] == '0'); }
    return sDither;
}
static inline uint16_t px565_dither(uint32_t s, int x, int y) {
    const int b = kBayer4[y & 3][x & 3];
    int r = (int)((s >> 16) & 0xFF) + (b >> 1), g = (int)((s >> 8) & 0xFF) + (b >> 2), bl = (int)(s & 0xFF) + (b >> 1);
    if (r > 255) r = 255; if (g > 255) g = 255; if (bl > 255) bl = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3));
}
static void argb_row_to_565_d(uint16_t *dst, const uint32_t *src, int n, int y) {
    if (!dither_on()) { argb_row_to_565(dst, src, n); return; }
    int x = 0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint8_t *row = kBayer4[y & 3];
    const uint8_t d5a[8] = { row[0] >> 1, row[1] >> 1, row[2] >> 1, row[3] >> 1, row[0] >> 1, row[1] >> 1, row[2] >> 1, row[3] >> 1 };
    const uint8_t d6a[8] = { row[0] >> 2, row[1] >> 2, row[2] >> 2, row[3] >> 2, row[0] >> 2, row[1] >> 2, row[2] >> 2, row[3] >> 2 };
    const uint8x8_t d5 = vld1_u8(d5a), d6 = vld1_u8(d6a);
    /* BK_PRES=2 (the default): the source prefetched 512 bytes ahead, as argb_row_to_565 does (round 19: 0.1 ms a
     * frame on the device); the dither path (round 39, on by default) had lost it. A prefetch reads nothing into
     * the pixels. */
    const int pf = sPresMode == 2;
    for (; x + 8 <= n; x += 8) {
        if (pf) __builtin_prefetch(src + x + 128);
        const uint8x8x4_t p = vld4_u8((const uint8_t *)(src + x)); /* .val[0]=B .1=G .2=R .3=A */
        const uint16x8_t r = vshll_n_u8(vqadd_u8(p.val[2], d5), 8);
        const uint16x8_t g = vshll_n_u8(vqadd_u8(p.val[1], d6), 8);
        const uint16x8_t b = vshll_n_u8(vqadd_u8(p.val[0], d5), 8);
        vst1q_u16(dst + x, vorrq_u16(vorrq_u16(vandq_u16(r, vdupq_n_u16(0xF800)), vshrq_n_u16(vandq_u16(g, vdupq_n_u16(0xFC00)), 5)),
                                     vshrq_n_u16(vandq_u16(b, vdupq_n_u16(0xF800)), 11)));
    }
#endif
    for (; x < n; x++) dst[x] = px565_dither(src[x], x, y);
}

/* ARGB8888 (render res) -> RGB565 staging -> screen, on a PRESENT THREAD.
 * The game thread converts the frame into a staging buffer (one generic NN
 * mapper covers all modes: CONVERT/STRETCH use the full source width, CROP a
 * centred 240/320 window) and signals; the thread copies staging to the video
 * surface and calls SDL_Flip. Whatever SDL_Flip does on this SDL (device
 * round 5: near-empty menu frames measured 22 ms of "render", i.e. the flip
 * was waiting for the panel's vsync inside the frame) now costs the game
 * thread nothing -- on a single core a blocked thread is free. The menu takes
 * the screen directly, under the same lock, once the thread is idle. */

/* Turned 180 degrees on the way out (the user's Mini Plus on Onion, 2026-09-30: the picture was
 * upside down -- that SDL hands us the panel as mounted). BK_ROTATE=0: as SDL gives it.
 * miyoo_menu.c turns its screens the same way. */
static int sRotate SAVESTATE_EXCLUDE = -1;
int gfx_miyoo_rotate(void) {
    if (sRotate < 0) { const char *e = getenv(HH_ENV("ROTATE")); sRotate = !(e && e[0] == '0'); }
    return sRotate;
}
static SDL_Surface *sStageSurf SAVESTATE_EXCLUDE; /* sStage32 as a surface: the notification is drawn on it */
/* The frame without the copy (BK_PRESCOPY=0, the default where the exact 2x applies): the present thread doubles the
 * renderer's own native frame, which present() hands over instead of copying it out (~300 KB a frame, ~1.4 ms of
 * the game thread on the Mini Plus: PERF pres). The renderer writes that frame again only after the fence at its
 * next frame's start (gfx_miyoo_present_fence, gfx_soft_start_frame), which waits until the present thread has
 * taken the frame -- its doubling runs under the lock, so taken is done. The notice is then drawn on the screen,
 * turned, instead of on the copy (miyoo_menu_overlay_turned: the same pixels). */
static const uint32_t *sPresSrc SAVESTATE_EXCLUDE; /* the frame to double: the renderer's, or NULL = sStage32 */
#if defined(MP3)
static uint32_t sHalfKeep[BASE_W * BASE_H], sHalfFB[BASE_W * BASE_H];
#endif
static int sPresCopy SAVESTATE_EXCLUDE = -1;
#if defined(K64)
static uint64_t sPresSlot SAVESTATE_EXCLUDE; /* the host time (ns) the handed-over picture is due, 0 at once */
#endif
extern void miyoo_menu_overlay_turned(SDL_Surface *screen, int rot);
#if defined(MP3)
/* the picture on its way to the panel is the present thread's own (half_job): the renderer's are free, no wait */
static int pres_own(void) {
    const uint32_t *const p = __atomic_load_n(&sPresSrc, __ATOMIC_ACQUIRE);
    return p != NULL && (p == sHalfKeep || p == sHalfFB);
}
#endif
void gfx_miyoo_present_fence(void) {
    if (!sPresentLock) return;
#if defined(MP3)
    if (pres_own()) return;
#endif
    extern uint32_t hh_fence_us;
    const uint32_t t0 = port_time_us();
    SDL_mutexP(sPresentLock);
    while (sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
    hh_fence_us += port_time_us() - t0;
    if (sPresSrc) { sPresSrc = NULL; sStageW = sStageH = 0; } /* the renderer's frame is about to change */
    SDL_mutexV(sPresentLock);
}
/* As the fence, but only while the present thread has that very picture to read */
void gfx_miyoo_present_fence_src(const uint32_t *px) {
    if (!sPresentLock) return;
#if defined(MP3)
    if (pres_own()) return;
#endif
    SDL_mutexP(sPresentLock);
    if (sPresSrc == px) {
        while (sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
        sPresSrc = NULL; sStageW = sStageH = 0;
    }
    SDL_mutexV(sPresentLock);
}
/* BK_PANELDUMP=<dir> (tests): every BK_PANELDUMP_EVERY'th presented frame (default 50), the screen as the panel gets
 * it (640x480, turned), as PPM, written by the present thread after the doubling */
static void panel_dump(void) {
    static const char *dir SAVESTATE_EXCLUDE;
#if defined(MP3) || defined(Q64)
    static int every SAVESTATE_EXCLUDE = -1, n SAVESTATE_EXCLUDE, from SAVESTATE_EXCLUDE;
    if (every < 0) {
        dir = getenv(HH_ENV("PANELDUMP")); const char *e = getenv(HH_ENV("PANELDUMP_EVERY")); every = e && atoi(e) > 0 ? atoi(e) : 50;
        e = getenv(HH_ENV("PANELDUMP_FROM")); from = e ? atoi(e) : 0; /* the first presented frame dumped */
    }
#else /* MM64 DRM */
    static int every SAVESTATE_EXCLUDE = -1, n SAVESTATE_EXCLUDE;
    if (every < 0) { dir = getenv(HH_ENV("PANELDUMP")); const char *e = getenv(HH_ENV("PANELDUMP_EVERY")); every = e && atoi(e) > 0 ? atoi(e) : 50; }
#endif
    if (!dir || !dir[0] || sScreen->format->BitsPerPixel != 32) return;
#if defined(MP3) || defined(Q64)
    if (n++ < from || (n - 1) % every) return;
#else /* MM64 DRM */
    if (n++ % every) return;
#endif
    char path[512];
    snprintf(path, sizeof(path), "%s/panel_%06d.ppm", dir, n - 1);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", sScreen->w, sScreen->h);
    for (int y = 0; y < sScreen->h; y++) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)sScreen->pixels + y * sScreen->pitch);
        for (int x = 0; x < sScreen->w; x++) {
            const uint8_t rgb[3] = { (uint8_t)(row[x] >> 16), (uint8_t)(row[x] >> 8), (uint8_t)row[x] };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

/* One 32-bit row of the render size onto two screen rows, each pixel twice (the exact 2x of
 * 320x240 on 640x480); alpha forced opaque for MI_GFX. rot: the row mirrored (d0/d1 are the
 * turned picture's rows). */
static void row_x2_32(uint32_t *d0, uint32_t *d1, const uint32_t *src, int n, int rot) {
    int x = 0;
    if (rot) {
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
        const uint32x4_t a = vdupq_n_u32(0xFF000000u);
        for (; x + 4 <= n; x += 4) {
            uint32x4_t p = vorrq_u32(vld1q_u32(src + x), a);
            p = vrev64q_u32(p);
            p = vcombine_u32(vget_high_u32(p), vget_low_u32(p)); /* p3 p2 p1 p0 */
            const uint32x4x2_t z = vzipq_u32(p, p);
            uint32_t *o0 = d0 + (n - x - 4) * 2, *o1 = d1 + (n - x - 4) * 2;
            vst1q_u32(o0, z.val[0]); vst1q_u32(o0 + 4, z.val[1]);
            vst1q_u32(o1, z.val[0]); vst1q_u32(o1 + 4, z.val[1]);
        }
#endif
        for (; x < n; x++) {
            const uint32_t p = src[x] | 0xFF000000u;
            const int o = (n - 1 - x) * 2;
            d0[o] = d0[o + 1] = d1[o] = d1[o + 1] = p;
        }
        return;
    }
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint32x4_t a = vdupq_n_u32(0xFF000000u);
    for (; x + 4 <= n; x += 4) {
        const uint32x4_t p = vorrq_u32(vld1q_u32(src + x), a);
        const uint32x4x2_t z = vzipq_u32(p, p);
        vst1q_u32(d0 + x * 2, z.val[0]); vst1q_u32(d0 + x * 2 + 4, z.val[1]);
        vst1q_u32(d1 + x * 2, z.val[0]); vst1q_u32(d1 + x * 2 + 4, z.val[1]);
    }
#endif
    for (; x < n; x++) {
        const uint32_t p = src[x] | 0xFF000000u;
        d0[x * 2] = d0[x * 2 + 1] = d1[x * 2] = d1[x * 2 + 1] = p;
    }
}

/* A larger panel (Mini v4 / Flip, BK_FLIPFILL): the frame (sw x sh) at the panel's full height onto pix (W x H, pitch
 * bytes), turned when rot: blit_stage_to_screen's, and the menu's backdrop (gfx_miyoo_backdrop, unturned). */
static void fill_frame(uint8_t *pix, int pitch, int W, int H, int rot, const uint32_t *stage, int sw, int sh) {
    static int mapW SAVESTATE_EXCLUDE, mapH SAVESTATE_EXCLUDE, mapSw SAVESTATE_EXCLUDE, mapSh SAVESTATE_EXCLUDE;
    static uint16_t xmap[1280] SAVESTATE_EXCLUDE, ymap[960] SAVESTATE_EXCLUDE;
    static int dw SAVESTATE_EXCLUDE, dx SAVESTATE_EXCLUDE;
    if (mapW != W || mapH != H || mapSw != sw || mapSh != sh) {
        dw = H * 4 / 3; if (dw > W || (W - dw) * 50 <= W) dw = W; /* a gap of 2% or less: the full width */
        dx = (W - dw) / 2;
        for (int x = 0; x < dw; x++) xmap[x] = (uint16_t)((x * sw + sw / 2) / dw < sw ? (x * sw + sw / 2) / dw : sw - 1);
        for (int y = 0; y < H; y++) ymap[y] = (uint16_t)((y * sh) / H);
        mapW = W; mapH = H; mapSw = sw; mapSh = sh;
        fprintf(stderr, "gfx_sdl12: %dx%d frame to %dx%d at x %d on the %dx%d panel\n", sw, sh, dw, H, dx, W, H);
    }
    for (int y = 0; y < H; y++) {
        uint32_t *dst = (uint32_t *)(pix + (rot ? H - 1 - y : y) * pitch);
        const uint32_t *src = stage + ymap[y] * sw;
        for (int x = 0; x < dx; x++) dst[x] = 0xFF000000u;
        for (int x = dx + dw; x < W; x++) dst[x] = 0xFF000000u;
        if (rot) { for (int x = 0; x < dw; x++) dst[W - 1 - dx - x] = src[xmap[x]] | 0xFF000000u; }
        else     { for (int x = 0; x < dw; x++) dst[dx + x] = src[xmap[x]] | 0xFF000000u; }
    }
}

/* PW64 (ALPHA9, the owner's first device run: "not full screen"): the game draws a 300x214 picture inside the 320x240
 * frame buffer (x 10..309, y 8..221) and leaves the
 * rest black for the TV's overscan to hide. On the panel that showed as a black frame around the picture. The picture
 * is now cropped to that area and scaled to the whole panel (nearest, precomputed maps; about 2.1x across, 2.2x down:
 * the TV's own slight stretch). Q64_FILL=0: the exact 2x of the whole frame (borders shown) as before. */
static int pw64_fill_on(void) {
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("FILL")); on = e && e[0] == '1'; } /* Dr. Mario fills the 320x240 frame: off */
    return on;
}
/* crop_fill's rows: W panel pixels by the map (turned: from the right), four a step: they lie in four source pixels side by side, so one table
 * look-up gives them. A source row goes to two or three panel rows: made once, then copied (the panel's memory is only written). */
static void crop_rows(uint8_t *pix, int pitch, int W, int H, int rot, const uint32_t *stage, int sw, const uint16_t *xmap, const uint16_t *ymap) {
    static uint32_t line[1280] __attribute__((aligned(16))) SAVESTATE_EXCLUDE;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    static uint16_t at[320] SAVESTATE_EXCLUDE;
    static uint8_t ix[320][16] __attribute__((aligned(16))) SAVESTATE_EXCLUDE;
    static uint32_t key SAVESTATE_EXCLUDE;
    static int ok SAVESTATE_EXCLUDE;
    uint32_t k = (uint32_t)(W * 2 + (rot != 0)) * 0x9E3779B1u + (uint32_t)sw;
    for (int x = 0; x < W; x++) k = k * 31u + xmap[x];
    if (k == 0) k = 1;
    if (k != key) {
        key = k; ok = (W & 3) == 0 && sw >= 4;
        for (int x = 0; ok && x < W; x += 4) {
            int a[4], lo = sw - 4;
            for (int i = 0; i < 4; i++) { a[i] = xmap[rot ? W - 1 - x - i : x + i]; if (a[i] < lo) lo = a[i]; }
            at[x / 4] = (uint16_t)lo;
            for (int i = 0; i < 4; i++) {
                if (a[i] - lo > 3) { ok = 0; break; }
                for (int b = 0; b < 4; b++) ix[x / 4][i * 4 + b] = (uint8_t)((a[i] - lo) * 4 + b);
            }
        }
    }
#endif
    int have = -1;
    for (int y = 0; y < H; y++) {
        uint32_t *dst = (uint32_t *)(pix + (rot ? H - 1 - y : y) * pitch);
        if (have != ymap[y]) {
            const uint32_t *src = stage + (have = ymap[y]) * sw;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
            if (ok) {
                const uint32x4_t op = vdupq_n_u32(0xFF000000u);
                const uint16_t *a = at;
                const uint8_t *q = ix[0];
                uint32_t *d = line;
                for (int n = W / 4; n > 0; n--) {
                    const uint32_t *f = src + *a++;
                    __asm__ volatile(
                        "vld1.32 {d0-d1}, [%[f]]\n\t"
                        "vld1.8 {d16-d17}, [%[q]:128]!\n\t"
                        "vtbl.8 d2, {d0-d1}, d16\n\t"
                        "vtbl.8 d3, {d0-d1}, d17\n\t"
                        "vorr q1, q1, %q[op]\n\t"
                        "vst1.32 {d2-d3}, [%[d]:128]!\n\t"
                        : [q] "+r" (q), [d] "+r" (d) : [f] "r" (f), [op] "w" (op) : "d0", "d1", "d2", "d3", "d16", "d17", "memory");
                }
            } else
#endif
            if (rot) { for (int x = 0; x < W; x++) line[W - 1 - x] = src[xmap[x]] | 0xFF000000u; }
            else     { for (int x = 0; x < W; x++) line[x] = src[xmap[x]] | 0xFF000000u; }
        }
        memcpy(dst, line, (size_t)W * 4);
    }
}
static void crop_fill(uint8_t *pix, int pitch, int W, int H, int rot, const uint32_t *stage, int sw, int sh) {
    static int mapW SAVESTATE_EXCLUDE, mapH SAVESTATE_EXCLUDE, mapSw SAVESTATE_EXCLUDE, mapSh SAVESTATE_EXCLUDE;
    static uint16_t xmap[1280] SAVESTATE_EXCLUDE, ymap[960] SAVESTATE_EXCLUDE;
    if (W > 1280 || H > 960) return;
    if (mapW != W || mapH != H || mapSw != sw || mapSh != sh) {
        /* the crop, in the staged frame's own scale (320x240 -> as given) */
        const int cx = 10 * sw / 320, cw = 300 * sw / 320, cy = 8 * sh / 240, ch = 214 * sh / 240;
        for (int x = 0; x < W; x++) { int v = cx + (x * cw + cw / 2) / W; xmap[x] = (uint16_t)(v < sw ? v : sw - 1); }
        for (int y = 0; y < H; y++) { int v = cy + (y * ch + ch / 2) / H; ymap[y] = (uint16_t)(v < sh ? v : sh - 1); }
        mapW = W; mapH = H; mapSw = sw; mapSh = sh;
#if defined(MP3)
        fprintf(stderr, "gfx_sdl12: the %dx%d picture at (%d,%d) of the %dx%d frame fills the %dx%d panel (MP3_FILL=0: off)\n",
#elif defined(MM64)
        fprintf(stderr, "gfx_sdl12: the %dx%d picture at (%d,%d) of the %dx%d frame fills the %dx%d panel (FILL=0: off)\n",
#elif defined(DRM)
        fprintf(stderr, "gfx_sdl12: the %dx%d picture at (%d,%d) of the %dx%d frame fills the %dx%d panel (DRM_FILL=0: off)\n",
#else /* Q64 */
        fprintf(stderr, "gfx_sdl12: the %dx%d picture at (%d,%d) of the %dx%d frame fills the %dx%d panel (Q64_FILL=0: off)\n",
#endif
                cw, ch, cx, cy, sw, sh, W, H);
    }
    crop_rows(pix, pitch, W, H, rot, stage, sw, xmap, ymap);
#if defined(MP3) || defined(MM64) || defined(Q64)
}

/* The frame's TV-safe box on the whole panel (gfx_pc.c gfx_present_box: the board's 288x216 at x 16, y 12; TEST1 slot 2,
 * "not full screen"): the box at one scale onto the panel's 4:3 (640x480: x2.22; a larger panel: its full height,
 * centred). Sharp bilinear: each source pixel keeps a solid core and only a one-pixel seam between two is blended, so
 * the HUD stays crisp without nearest's uneven 2-and-3 columns. Precomputed maps (index, weight 0..256) per column and
 * row; the blend is per channel pair on packed pixels. */
static uint32_t lerp_px(uint32_t a, uint32_t b, unsigned w) {
    if (w == 0) return a;
    if (w >= 256) return b;
    const uint32_t rb = ((a & 0xFF00FFu) * (256 - w) + (b & 0xFF00FFu) * w) >> 8;
    const uint32_t g = ((a & 0x00FF00u) * (256 - w) + (b & 0x00FF00u) * w) >> 8;
    return (rb & 0xFF00FFu) | (g & 0x00FF00u);
}
static void sharp_map(uint16_t *idx, uint16_t *wt, int n, int b0, int bn, int smax) {
    const float k = (float) bn / (float) n, sc = (float) n / (float) bn;
    for (int o = 0; o < n; o++) {
        float u = (float) b0 + ((float) o + 0.5f) * k - 0.5f;
        if (u < 0.0f) u = 0.0f;
        int i = (int) u;
        float f = u - (float) i;
        f = (f - 0.5f) * sc + 0.5f;
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        if (i >= smax - 1) { i = smax - 1; f = 0.0f; }
        idx[o] = (uint16_t) i;
        wt[o] = (uint16_t) (f * 256.0f + 0.5f);
    }
}
static int box_border_empty(const uint32_t *stage, int sw, int sh, int x0, int y0, int x1, int y1) {
    uint32_t any = 0;
    for (int y = 0; y < sh; y++) {
        const uint32_t *r = stage + (size_t) y * sw;
        if (y < y0 || y >= y1) for (int x = 0; x < sw; x++) any |= r[x];
        else { for (int x = 0; x < x0; x++) any |= r[x]; for (int x = x1; x < sw; x++) any |= r[x]; }
        if (any & 0xFFFFFFu) return 0;
    }
    return 1;
}
static int box_border_black(const uint32_t *stage, int sw, int sh, int x0, int y0, int x1, int y1) {
    for (int y = 0; y < sh; y++) {
        const uint32_t *r = stage + (size_t) y * sw;
        if (y < y0 || y >= y1) { for (int x = 0; x < sw; x++) if (r[x] & 0xF0F0F0u) return 0; }
        else {
            for (int x = 0; x < x0; x++) if (r[x] & 0xF0F0F0u) return 0;
            for (int x = x1; x < sw; x++) if (r[x] & 0xF0F0F0u) return 0;
        }
    }
    return 1;
}
static int sPresBox[5] SAVESTATE_EXCLUDE; /* the presented frame's box (present(): gfx_present_box) */
static int box_fill(uint8_t *pix, int pitch, int W, int H, int rot, const uint32_t *stage, int sw, int sh, const int *box) {
    static int mW SAVESTATE_EXCLUDE, mH SAVESTATE_EXCLUDE, mBox[4] SAVESTATE_EXCLUDE, mSw SAVESTATE_EXCLUDE, mSh SAVESTATE_EXCLUDE;
    static int dw SAVESTATE_EXCLUDE, dx SAVESTATE_EXCLUDE;
    static uint16_t xi[1280] SAVESTATE_EXCLUDE, xw[1280] SAVESTATE_EXCLUDE, yi[960] SAVESTATE_EXCLUDE, yw[960] SAVESTATE_EXCLUDE;
    static uint32_t t0[BASE_W + 1] SAVESTATE_EXCLUDE;
    const int x0 = box[0] * sw / BASE_W, y0 = box[1] * sh / BASE_H, x1 = box[2] * sw / BASE_W, y1 = box[3] * sh / BASE_H;
    if (W > 1280 || H > 960 || sw > BASE_W || x1 - x0 < 64 || y1 - y0 < 48 || x1 > sw || y1 > sh) return 0;
    if (sPresBox[0] != 3 && !box_border_black(stage, sw, sh, x0, y0, x1, y1)) return 0;
    if (mW != W || mH != H || mSw != sw || mSh != sh || mBox[0] != x0 || mBox[1] != y0 || mBox[2] != x1 || mBox[3] != y1) {
        dw = H * 4 / 3; if (dw > W || (W - dw) * 50 <= W) dw = W; /* as fill_frame: a gap of 2% or less, the full width */
        dx = (W - dw) / 2;
        sharp_map(xi, xw, dw, x0, x1 - x0, sw);
        sharp_map(yi, yw, H, y0, y1 - y0, sh);
        mW = W; mH = H; mSw = sw; mSh = sh; mBox[0] = x0; mBox[1] = y0; mBox[2] = x1; mBox[3] = y1;
        fprintf(stderr, "gfx_sdl12: the frame's %dx%d box at (%d,%d) fills %dx%d of the %dx%d panel\n",
                x1 - x0, y1 - y0, x0, y0, dw, H, W, H);
    }
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#if defined(MP3)
#define BOXNEON_DEF 1
#else
#define BOXNEON_DEF 0 /* until those games' pictures are compared: <GAME>_BOXNEON=1 */
#endif
    {   /* The same pixels, four at a time (<GAME>_BOXNEON=0: the loop below). The blit runs on the second core while the
         * game thread waits for it at its next graphics task (gfx_miyoo_present_fence), so it is on the frame's time.
         * Four output pixels come from two or three neighbouring source pixels: a table look-up picks a and b for the four
         * (tables in the panel's order, so a turned panel costs nothing), then a + (b - a) w / 256 per channel. */
        static int on SAVESTATE_EXCLUDE = -1, tW SAVESTATE_EXCLUDE, tDx SAVESTATE_EXCLUDE, tDw SAVESTATE_EXCLUDE, tRot SAVESTATE_EXCLUDE, tKey[4] SAVESTATE_EXCLUDE, ok SAVESTATE_EXCLUDE;
        static uint8_t ta[1280 / 4][32] SAVESTATE_EXCLUDE; /* a's and b's byte indices */
        static uint16_t tw[1280 / 4][8] SAVESTATE_EXCLUDE, ts[1280 / 4] SAVESTATE_EXCLUDE;
        if (on < 0) { const char *e = getenv(HH_ENV("BOXNEON")); on = e ? e[0] != '0' : BOXNEON_DEF; }
        if (on && (tW != W || tDx != dx || tDw != dw || tRot != rot || tKey[0] != x0 || tKey[1] != x1 || tKey[2] != sw)) {
            tW = W; tDx = dx; tDw = dw; tRot = rot; tKey[0] = x0; tKey[1] = x1; tKey[2] = sw;
            ok = (dw & 3) == 0;
            for (int b = 0; ok && b < dw / 4; b++) {
                int o[4], lo = 1 << 30;
                for (int k = 0; k < 4; k++) { o[k] = rot ? dw - 1 - (b * 4 + k) : b * 4 + k; if (xi[o[k]] < lo) lo = xi[o[k]]; }
                if (lo > sw - 4) lo = sw - 4;
                ts[b] = (uint16_t) lo;
                for (int k = 0; k < 4; k++) {
                    const int a = xi[o[k]] - lo, n = xw[o[k]] ? a + 1 : a;
                    if (n > 3) ok = 0; /* a shrunk picture: not this way */
                    for (int c = 0; c < 4; c++) { ta[b][k * 4 + c] = (uint8_t) (a * 4 + c); ta[b][16 + k * 4 + c] = (uint8_t) (n * 4 + c); }
                    tw[b][k * 2] = tw[b][k * 2 + 1] = xw[o[k]];
                }
            }
        }
        if (on && ok) {
            const int left = rot ? W - dx - dw : dx;
            const uint8x16_t opq = vreinterpretq_u8_u32(vdupq_n_u32(0xFF000000u));
            for (int y = 0; y < H; y++) {
                uint32_t *dst = (uint32_t *)(pix + (rot ? H - 1 - y : y) * pitch);
                const uint32_t *r0 = stage + (size_t) yi[y] * sw, *src = r0;
                if (yw[y]) { /* a seam row: the two source rows blended */
                    const uint32_t *r1 = r0 + sw;
                    const uint16x8_t w = vdupq_n_u16(yw[y]);
                    int x = x0;
                    for (; x + 4 <= x1 + 1 && x + 4 <= sw; x += 4) {
                        const uint8x16_t a = vld1q_u8((const uint8_t *) (r0 + x)), b = vld1q_u8((const uint8_t *) (r1 + x));
                        const uint16x8_t lo = vmlaq_u16(vshll_n_u8(vget_low_u8(a), 8), vsubl_u8(vget_low_u8(b), vget_low_u8(a)), w);
                        const uint16x8_t hi = vmlaq_u16(vshll_n_u8(vget_high_u8(a), 8), vsubl_u8(vget_high_u8(b), vget_high_u8(a)), w);
                        vst1q_u8((uint8_t *) (t0 + x), vcombine_u8(vshrn_n_u16(lo, 8), vshrn_n_u16(hi, 8)));
                    }
                    for (; x < x1 + 1 && x < sw; x++) t0[x] = lerp_px(r0[x], r1[x], yw[y]);
                    src = t0;
                }
                for (int x = 0; x < left; x++) dst[x] = 0xFF000000u;
                for (int x = left + dw; x < W; x++) dst[x] = 0xFF000000u;
                uint32_t *d = dst + left;
                for (int b = 0; b < dw / 4; b++, d += 4) {
                    const uint8x16_t s4 = vld1q_u8((const uint8_t *) (src + ts[b]));
                    const uint8x8x2_t t = { { vget_low_u8(s4), vget_high_u8(s4) } };
                    const uint8x16_t ia = vld1q_u8(ta[b]), ib = vld1q_u8(ta[b] + 16);
                    const uint16x8_t w = vld1q_u16(tw[b]);
                    const uint8x8_t a0 = vtbl2_u8(t, vget_low_u8(ia)), a1 = vtbl2_u8(t, vget_high_u8(ia));
                    const uint8x8_t b0 = vtbl2_u8(t, vget_low_u8(ib)), b1 = vtbl2_u8(t, vget_high_u8(ib));
                    /* two pixels share a half: their weights are lanes 0-1 and 2-3 of w, four channels each */
                    const uint16x4_t wl = vget_low_u16(w), wh = vget_high_u16(w);
                    const uint16x8_t w0 = vcombine_u16(vdup_lane_u16(wl, 0), vdup_lane_u16(wl, 2)), w1 = vcombine_u16(vdup_lane_u16(wh, 0), vdup_lane_u16(wh, 2));
                    const uint16x8_t lo = vmlaq_u16(vshll_n_u8(a0, 8), vsubl_u8(b0, a0), w0), hi = vmlaq_u16(vshll_n_u8(a1, 8), vsubl_u8(b1, a1), w1);
                    vst1q_u8((uint8_t *) d, vorrq_u8(vcombine_u8(vshrn_n_u16(lo, 8), vshrn_n_u16(hi, 8)), opq));
                }
            }
            return 1;
        }
    }
#endif
    for (int y = 0; y < H; y++) {
        uint32_t *dst = (uint32_t *)(pix + (rot ? H - 1 - y : y) * pitch);
        const uint32_t *r0 = stage + (size_t) yi[y] * sw, *src = r0;
        if (yw[y]) { /* a seam row: the two source rows blended */
            const uint32_t *r1 = r0 + sw;
            for (int x = x0; x < x1 + 1 && x < sw; x++) t0[x] = lerp_px(r0[x], r1[x], yw[y]);
            src = t0;
        }
        for (int x = 0; x < dx; x++) dst[x] = 0xFF000000u;
        for (int x = dx + dw; x < W; x++) dst[x] = 0xFF000000u;
        if (rot) { for (int x = 0; x < dw; x++) dst[W - 1 - dx - x] = lerp_px(src[xi[x]], src[xi[x] + 1], xw[x]) | 0xFF000000u; }
        else     { for (int x = 0; x < dw; x++) dst[dx + x] = lerp_px(src[xi[x]], src[xi[x] + 1], xw[x]) | 0xFF000000u; }
    }
    return 1;
#endif
}

#if defined(K64) || defined(RACER)
#define HH_FILLBOX 1 /* the game's picture inside its black frame, always the same box: on the whole panel */
#endif
#if defined(HH_FILLBOX)
/* Racer: every picture (intro, menus, races) lies in the box 304x224 at (8,8) of 320x240, black around it for the TV's
 * overscan to hide: x2.11, x2.14, so the shape stays. Kirby 64:
 * FULL SCREEN. The game draws every picture inside a black frame that a TV's overscan hid: x 10..309, y 10..229 of 320x240, in the
 * intro, the menus, the map and the levels alike; the levels' status panel ends at row 226 (the N64's own frame buffers show the
 * same). Level 5-1 leaves row 10 black (N64 too). The box that is filled in all of them, 300x216 at (10,11), goes on the whole panel (x2.13, x2.22). Sharp bilinear (as
 * Wave Race's and Yoshi's Story's): a picture's pixel stays solid and only the panel's one pixel over the seam of two is
 * blended. K64_FILL=0: the whole frame, x2. */
#if defined(RACER)
#define K64_X0 8
#define K64_Y0 8
#define K64_BW 304
#define K64_BH 224
#else
#define K64_X0 10
#define K64_Y0 11
#define K64_BW 300
#define K64_BH 216
#endif
static int k64_fill_on(void) {
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("FILL")); on = !(e && e[0] == '0'); }
    return on;
}
static void fill_map(uint16_t *idx, uint8_t *wt, int n, int b0, int bn) {
    const double k = (double)bn / n, sc = (double)n / bn;
    for (int o = 0; o < n; o++) {
        const double u = (o + 0.5) * k - 0.5; /* the source pixel's centre at whole numbers */
        int i = (int)floor(u);
        double f = (u - i - 0.5) * sc + 0.5;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        int w = (int)(f * 128 + 0.5);
        if (i < 0) { i = 0; w = 0; }
        if (i >= bn - 1) { i = bn - 2; w = 128; } /* never past the box: its neighbours are the black frame */
        idx[o] = (uint16_t)(b0 + i); wt[o] = (uint8_t)w;
    }
}
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
/* fill_row's pixels, four a step: they lie in four source pixels side by side, so two table look-ups give a pixel's two neighbours. The
 * steps repeat along the row (300 to 640: every 32 pixels), so the tables stay in the cache. ok 0: a scale where this does not hold */
static struct FillTab { const uint16_t *xi; uint32_t sum; int n, ok, period, shift; uint16_t at[320]; uint8_t t[320][64]; } sFillTab SAVESTATE_EXCLUDE;
static void fill_tab(struct FillTab *T, const uint16_t *xi, const uint8_t (*xw)[8], int n, uint32_t sum) {
    T->xi = xi; T->n = n; T->sum = sum; T->ok = (n & 3) == 0 && n <= 1280; T->period = n / 4; T->shift = 0;
    for (int g = 0; T->ok && g < n / 4; g++) {
        int lo = xi[g * 4], hi = lo;
        for (int k = 1; k < 4; k++) { const int v = xi[g * 4 + k]; if (v < lo) lo = v; if (v > hi) hi = v; }
        if (lo > BASE_W - 4) lo = BASE_W - 4;
        if (hi + 1 - lo > 3) { T->ok = 0; break; }
        T->at[g] = (uint16_t)lo;
        for (int k = 0; k < 4; k++) for (int c = 0; c < 4; c++) {
            const int a = (xi[g * 4 + k] - lo) * 4 + c;
            T->t[g][k * 4 + c] = (uint8_t)a; T->t[g][16 + k * 4 + c] = (uint8_t)(a + 4);
            T->t[g][32 + k * 4 + c] = xw[g * 4 + k][0]; T->t[g][48 + k * 4 + c] = xw[g * 4 + k][4];
        }
    }
    for (int p = 1; T->ok && p < n / 8; p++) {
        const int sh = T->at[p] - T->at[0]; int g = 0;
        for (; g + p < n / 4; g++) if (T->at[g + p] - T->at[g] != sh || memcmp(T->t[g], T->t[g + p], 64) != 0) break;
        if (g + p == n / 4) { T->period = p; T->shift = sh; break; }
    }
}
static int fill_row4(uint32_t *d, const uint32_t *s, const uint16_t *xi, const uint8_t (*xw)[8], int n) {
    struct FillTab *const T = &sFillTab;
    const uint32_t sum = xi[0] | (uint32_t)xi[n - 1] << 10 | (uint32_t)xi[n / 2] << 20;
    if (T->xi != xi || T->n != n || T->sum != sum) fill_tab(T, xi, xw, n, sum);
    if (!T->ok) return 0;
    const uint8x16_t op = vreinterpretq_u8_u32(vdupq_n_u32(0xFF000000u));
    /* (inline: this compiler copies the pair of a table look-up about) */
    const int period = T->period, shift = T->shift;
    for (int left = n / 4; left > 0; left -= period, s += shift) {
        const uint16_t *at = T->at; const uint8_t *q = T->t[0];
        int k = left < period ? left : period;
        for (; k >= 2; k -= 2) { /* two steps side by side: alone, each of a step's instructions waits for the one before */
            const uint32_t *f = s + at[0], *g = s + at[1];
            at += 2;
            __asm__ volatile(
                "vld1.32 {d0-d1}, [%[f]]\n\t"
                "vld1.8 {d16-d19}, [%[q]]!\n\t"
                "vld1.8 {d20-d23}, [%[q]]!\n\t"
                "vld1.32 {d2-d3}, [%[g]]\n\t"
                "vld1.8 {d24-d27}, [%[q]]!\n\t"
                "vld1.8 {d28-d31}, [%[q]]!\n\t"
                "vtbl.8 d4, {d0-d1}, d16\n\t"
                "vtbl.8 d5, {d0-d1}, d17\n\t"
                "vtbl.8 d6, {d0-d1}, d18\n\t"
                "vtbl.8 d7, {d0-d1}, d19\n\t"
                "vtbl.8 d8, {d2-d3}, d24\n\t"
                "vtbl.8 d9, {d2-d3}, d25\n\t"
                "vtbl.8 d10, {d2-d3}, d26\n\t"
                "vtbl.8 d11, {d2-d3}, d27\n\t"
                "vmull.u8 q8, d4, d20\n\t"
                "vmull.u8 q9, d5, d21\n\t"
                "vmull.u8 q12, d8, d28\n\t"
                "vmull.u8 q13, d9, d29\n\t"
                "vmlal.u8 q8, d6, d22\n\t"
                "vmlal.u8 q9, d7, d23\n\t"
                "vmlal.u8 q12, d10, d30\n\t"
                "vmlal.u8 q13, d11, d31\n\t"
                "vrshrn.i16 d16, q8, #7\n\t"
                "vrshrn.i16 d17, q9, #7\n\t"
                "vrshrn.i16 d18, q12, #7\n\t"
                "vrshrn.i16 d19, q13, #7\n\t"
                "vorr q8, q8, %q[op]\n\t"
                "vorr q9, q9, %q[op]\n\t"
                "vst1.32 {d16-d19}, [%[d]]!\n\t"
                : [q] "+r" (q), [d] "+r" (d) : [f] "r" (f), [g] "r" (g), [op] "w" (op)
                : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d8", "d9", "d10", "d11", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23",
                  "d24", "d25", "d26", "d27", "d28", "d29", "d30", "d31", "memory");
        }
        for (; k > 0; k--) {
            const uint32_t *f = s + *at++;
            __asm__ volatile(
                "vld1.32 {d0-d1}, [%[f]]\n\t"
                "vld1.8 {d16-d19}, [%[q]]!\n\t"
                "vld1.8 {d20-d23}, [%[q]]!\n\t"
                "vtbl.8 d2, {d0-d1}, d16\n\t"
                "vtbl.8 d3, {d0-d1}, d17\n\t"
                "vtbl.8 d4, {d0-d1}, d18\n\t"
                "vtbl.8 d5, {d0-d1}, d19\n\t"
                "vmull.u8 q12, d2, d20\n\t"
                "vmull.u8 q13, d3, d21\n\t"
                "vmlal.u8 q12, d4, d22\n\t"
                "vmlal.u8 q13, d5, d23\n\t"
                "vrshrn.i16 d24, q12, #7\n\t"
                "vrshrn.i16 d25, q13, #7\n\t"
                "vorr q12, q12, %q[op]\n\t"
                "vst1.32 {d24-d25}, [%[d]]!\n\t"
                : [q] "+r" (q), [d] "+r" (d) : [f] "r" (f), [op] "w" (op)
                : "d0", "d1", "d2", "d3", "d4", "d5", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", "d24", "d25", "d26", "d27", "memory");
        }
    }
    return 1;
}
#endif
static void fill_row(uint32_t *d, const uint32_t *s, const uint16_t *xi, const uint8_t (*xw)[8], int n) {
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    if (fill_row4(d, s, xi, xw, n)) return;
#endif
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint8x8_t a = vreinterpret_u8_u32(vdup_n_u32(0xFF000000u));
    int x = 0;
    for (; x + 4 <= n; x += 4) { /* two and two, the same sums */
        const uint16x8_t m0 = vmull_u8(vreinterpret_u8_u32(vld1_u32(s + xi[x])), vld1_u8(xw[x]));
        const uint16x8_t m1 = vmull_u8(vreinterpret_u8_u32(vld1_u32(s + xi[x + 1])), vld1_u8(xw[x + 1]));
        const uint16x8_t m2 = vmull_u8(vreinterpret_u8_u32(vld1_u32(s + xi[x + 2])), vld1_u8(xw[x + 2]));
        const uint16x8_t m3 = vmull_u8(vreinterpret_u8_u32(vld1_u32(s + xi[x + 3])), vld1_u8(xw[x + 3]));
        const uint16x8_t l = vcombine_u16(vadd_u16(vget_low_u16(m0), vget_high_u16(m0)), vadd_u16(vget_low_u16(m1), vget_high_u16(m1)));
        const uint16x8_t h = vcombine_u16(vadd_u16(vget_low_u16(m2), vget_high_u16(m2)), vadd_u16(vget_low_u16(m3), vget_high_u16(m3)));
        vst1q_u32(d + x, vreinterpretq_u32_u8(vcombine_u8(vorr_u8(vrshrn_n_u16(l, 7), a), vorr_u8(vrshrn_n_u16(h, 7), a))));
    }
    for (; x < n; x++) {
        const uint16x8_t m = vmull_u8(vreinterpret_u8_u32(vld1_u32(s + xi[x])), vld1_u8(xw[x]));
        const uint8x8_t p = vorr_u8(vrshrn_n_u16(vcombine_u16(vadd_u16(vget_low_u16(m), vget_high_u16(m)), vdup_n_u16(0)), 7), a);
        vst1_lane_u32(d + x, vreinterpret_u32_u8(p), 0);
    }
#else
    for (int x = 0; x < n; x++) {
        const uint32_t p = s[xi[x]], q = s[xi[x] + 1], w = xw[x][4], v = 128 - w;
        const uint32_t rb = ((p & 0xFF00FFu) * v + (q & 0xFF00FFu) * w + 0x400040u) >> 7, g = ((p & 0xFF00u) * v + (q & 0xFF00u) * w + 0x4000u) >> 7;
        d[x] = 0xFF000000u | (rb & 0xFF00FFu) | (g & 0xFF00u);
    }
#endif
}
static void fill_mix(uint32_t *d, const uint32_t *a, const uint32_t *b, int w, int n) {
    int x = 0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint8x8_t wb = vdup_n_u8((uint8_t)w), wa = vdup_n_u8((uint8_t)(128 - w));
    for (; x + 8 <= n; x += 8) { /* (not by the intrinsics: this compiler copies the four registers about) */
        const uint32_t *p = a + x, *q = b + x; uint32_t *o = d + x;
        __asm__ volatile(
            "vld1.32 {d0-d3}, [%[p]]\n\t"
            "vld1.32 {d4-d7}, [%[q]]\n\t"
            "vmull.u8 q8, d0, %P[wa]\n\t"
            "vmull.u8 q9, d1, %P[wa]\n\t"
            "vmull.u8 q10, d2, %P[wa]\n\t"
            "vmull.u8 q11, d3, %P[wa]\n\t"
            "vmlal.u8 q8, d4, %P[wb]\n\t"
            "vmlal.u8 q9, d5, %P[wb]\n\t"
            "vmlal.u8 q10, d6, %P[wb]\n\t"
            "vmlal.u8 q11, d7, %P[wb]\n\t"
            "vrshrn.i16 d16, q8, #7\n\t"
            "vrshrn.i16 d17, q9, #7\n\t"
            "vrshrn.i16 d18, q10, #7\n\t"
            "vrshrn.i16 d19, q11, #7\n\t"
            "vst1.32 {d16-d19}, [%[o]]\n\t"
            : : [p] "r" (p), [q] "r" (q), [o] "r" (o), [wa] "w" (wa), [wb] "w" (wb)
            : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", "memory");
    }
    for (; x + 4 <= n; x += 4) {
        const uint8x16_t p = vreinterpretq_u8_u32(vld1q_u32(a + x)), q = vreinterpretq_u8_u32(vld1q_u32(b + x));
        const uint16x8_t l = vmlal_u8(vmull_u8(vget_low_u8(p), wa), vget_low_u8(q), wb), h = vmlal_u8(vmull_u8(vget_high_u8(p), wa), vget_high_u8(q), wb);
        vst1q_u32(d + x, vreinterpretq_u32_u8(vcombine_u8(vrshrn_n_u16(l, 7), vrshrn_n_u16(h, 7))));
    }
#endif
    for (; x < n; x++) {
        const uint32_t p = a[x], q = b[x], v = (uint32_t)(128 - w);
        const uint32_t rb = ((p & 0xFF00FFu) * v + (q & 0xFF00FFu) * w + 0x400040u) >> 7, g = ((p & 0xFF00u) * v + (q & 0xFF00u) * w + 0x4000u) >> 7;
        d[x] = 0xFF000000u | (rb & 0xFF00FFu) | (g & 0xFF00u);
    }
}
static int k64_fill(uint8_t *pix, int pitch, int W, int H, int rot, const uint32_t *stage, int sw, int sh) {
    static struct { int W, H, rot; uint16_t xi[1280], yi[960]; uint8_t xw[1280][8], yw[960]; } M SAVESTATE_EXCLUDE, *const m = &M;
    static uint32_t line[2][1280] SAVESTATE_EXCLUDE;
    int have[2] = { -1, -1 };
    if (!k64_fill_on() || sw != BASE_W || sh != BASE_H || W > 1280 || H > 960) return 0;
    if (m->W != W || m->H != H || m->rot != rot) {
        uint8_t w[1280];
        fill_map(m->xi, w, W, K64_X0, K64_BW);
        fill_map(m->yi, m->yw, H, K64_Y0, K64_BH);
        if (rot) for (int x = 0; x < W / 2; x++) { /* turned: the row's maps the other way round */
            const uint16_t t = m->xi[x]; const uint8_t u = w[x];
            m->xi[x] = m->xi[W - 1 - x]; m->xi[W - 1 - x] = t; w[x] = w[W - 1 - x]; w[W - 1 - x] = u;
        }
        for (int x = 0; x < W; x++) for (int i = 0; i < 8; i++) m->xw[x][i] = (uint8_t)(i < 4 ? 128 - w[x] : w[x]);
        m->W = W; m->H = H; m->rot = rot;
        fprintf(stderr, "gfx_sdl12: the picture, %dx%d at (%d,%d), fills the %dx%d panel (FILL=0: off)\n", K64_BW, K64_BH, K64_X0, K64_Y0, W, H);
    }
    for (int y = 0; y < H; y++) {
        uint32_t *d = (uint32_t *)(pix + (rot ? H - 1 - y : y) * pitch);
        const int w = m->yw[y], a = m->yi[y] + (w == 128), b = m->yi[y] + 1; /* the rows needed: a, and b when mixed */
        if (have[a & 1] != a) { fill_row(line[a & 1], stage + (size_t)a * sw, m->xi, (const uint8_t (*)[8])m->xw, W); have[a & 1] = a; }
        if (w == 0 || w == 128) { memcpy(d, line[a & 1], (size_t)W * 4); continue; }
        if (have[b & 1] != b) { fill_row(line[b & 1], stage + (size_t)b * sw, m->xi, (const uint8_t (*)[8])m->xw, W); have[b & 1] = b; }
        fill_mix(d, line[a & 1], line[b & 1], w, W);
    }
    return 1;
}
#endif

/* Present thread: the staged frame onto the screen surface. 320x240 is doubled exactly; any
 * other size (never in play) is scaled nearest to fit. */
static void blit_stage_to_screen(void) {
    const int sw = sStageW, sh = sStageH, rot = gfx_miyoo_rotate();
    const uint32_t *const stage = sPresSrc ? sPresSrc : sStage32;
    if (sw <= 0 || sh <= 0) return;
    if (sw == BASE_W && sh == BASE_H && !sPresSrc
#if defined(HH_FILLBOX)
        && !k64_fill_on() /* (drawn on the panel, below: here it would be scaled with the picture) */
#endif
        ) {
        if (!sStageSurf)
            sStageSurf = SDL_CreateRGBSurfaceFrom(sStage32, BASE_W, BASE_H, 32, BASE_W * 4, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
        if (sStageSurf) miyoo_menu_overlay(sStageSurf); /* SAVED SLOT n, ...: on the picture, before the turn */
    }
    if (SDL_MUSTLOCK(sScreen)) SDL_LockSurface(sScreen);
    uint8_t *const pix = (uint8_t *)sScreen->pixels;
    const int pitch = sScreen->pitch;
    const SDL_PixelFormat *f = sScreen->format;
/* (built with -DMM64=1 as well, whose box is not this game's: its own full screen, below) */
#if (defined(MP3) || defined(MM64) || defined(Q64)) && !defined(K64)
#if defined(MP3)
    {   /* The box through a wipe (device report on 1.7.0's test: "between turns the game loses full screen for a moment"): a
         * wipe narrows the scissor from picture to picture, so those pictures (20 between two turns) had no 4:3 box of their
         * own and showed at 2x with the TV border, then jumped back. A picture without one keeps the last box as long as
         * nothing at all is drawn outside it, so a scene that uses the whole frame ends it. MP3_BOXKEEP=0: as before. */
        static int keep SAVESTATE_EXCLUDE = -1, last[4] SAVESTATE_EXCLUDE, has SAVESTATE_EXCLUDE, held SAVESTATE_EXCLUDE;
        if (keep < 0) { const char *e = getenv(HH_ENV("BOXKEEP")); keep = !(e && e[0] == '0'); }
        if (sPresBox[0] < 0) sPresBox[0] = has = 0; /* the loading picture drawn for the whole frame (gfx_pc.c wipe_box) */
        if (sPresBox[0]) {
            const int same = has && last[0] == sPresBox[1] && last[1] == sPresBox[2] && last[2] == sPresBox[3] && last[3] == sPresBox[4];
            for (int k = 0; k < 4; k++) last[k] = sPresBox[1 + k];
            has = 1;
            /* a sprite on its way in or out crosses the border a TV hides (the players' panels, the VS sign): the box
             * stays for up to 60 such pictures; a scene that goes on drawing there is shown whole */
            if (last[2] <= sw && last[3] <= sh && !box_border_black(stage, sw, sh, last[0], last[1], last[2], last[3])) {
                if (keep && same && held < 60) { held++; sPresBox[0] = 3; }
                else { has = 0; held = 60; }
            } else held = 0;
        }
        else if (keep && has) {
            if (last[2] <= sw && last[3] <= sh && box_border_empty(stage, sw, sh, last[0], last[1], last[2], last[3])) {
                sPresBox[0] = 2; for (int k = 0; k < 4; k++) sPresBox[1 + k] = last[k];
            } else has = 0;
        }
    }
    { /* MP3_BOXLOG=1 (tests): one line per presented frame: its box, and the first bright pixel outside it (black: none) */
        static int bl SAVESTATE_EXCLUDE = -1;
        extern unsigned int hh_vicount;
        if (bl < 0) bl = getenv(HH_ENV("BOXLOG")) != NULL;
        if (bl) {
            int ox = -1, oy = -1, n = 0;
            for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++)
                if ((x < sPresBox[1] || x >= sPresBox[3] || y < sPresBox[2] || y >= sPresBox[4]) && (stage[y * sw + x] & 0xF0F0F0u)) { if (!n++) { ox = x; oy = y; } }
            const char *const bd = getenv(HH_ENV("BOXDUMP")); unsigned lo = 0, hi = 0; char dir[256]; /* <dir>:<vi>:<vi>: those as pictures */
            if (bd && sscanf(bd, "%255[^:]:%u:%u", dir, &lo, &hi) == 3 && hh_vicount >= lo && hh_vicount <= hi) {
                char path[400]; snprintf(path, sizeof path, "%s/b%06u_%d_%d.ppm", dir, hh_vicount, sPresBox[0], n > 0);
                FILE *o = fopen(path, "wb");
                if (o) { fprintf(o, "P6\n%d %d\n255\n", sw, sh); for (int i = 0; i < sw * sh; i++) { putc(stage[i] >> 16 & 255, o); putc(stage[i] >> 8 & 255, o); putc(stage[i] & 255, o); } fclose(o); }
            }
            fprintf(stderr, "BOX vi %u box %d %d,%d-%d,%d out %d first %d,%d\n", hh_vicount, sPresBox[0], sPresBox[1], sPresBox[2], sPresBox[3], sPresBox[4], n, ox, oy);
        }
    }
#endif
    if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 && sPresBox[0] &&
        box_fill(pix, pitch, sScreen->w, sScreen->h, rot, stage, sw, sh, sPresBox + 1)) {
        if (sPresSrc && sScreen->w == SCREEN_W && sScreen->h == SCREEN_H) miyoo_menu_overlay_turned(sScreen, rot);
    } else if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 && pw64_fill_on() && sw >= 320 && sh >= 240) {
#elif defined(HH_FILLBOX)
    if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 &&
        k64_fill(pix, pitch, sScreen->w, sScreen->h, rot, stage, sw, sh)) {
        miyoo_menu_overlay_turned(sScreen, rot);
    } else if (0) {
#else /* Q64 MM64 DRM */
    if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 && pw64_fill_on() && sw >= 320 && sh >= 240) {
#endif
        crop_fill(pix, pitch, sScreen->w, sScreen->h, rot, stage, sw, sh);
        if (sPresSrc && sScreen->w == SCREEN_W && sScreen->h == SCREEN_H) miyoo_menu_overlay_turned(sScreen, rot);
    } else if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 && sw * 2 == SCREEN_W && sh * 2 == SCREEN_H &&
        sScreen->w == SCREEN_W && sScreen->h == SCREEN_H) {
        for (int y = 0; y < sh; y++) {
            const int oy = rot ? SCREEN_H - 2 - y * 2 : y * 2;
            row_x2_32((uint32_t *)(pix + oy * pitch), (uint32_t *)(pix + (oy + 1) * pitch), stage + y * sw, sw, rot);
        }
        if (sPresSrc) miyoo_menu_overlay_turned(sScreen, rot); /* the notice, on the screen (the frame is the renderer's) */
    } else if (f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0 &&
               (sScreen->w != SCREEN_W || sScreen->h != SCREEN_H)) {
        /* A larger panel (Mini v4 / Flip, BK_FLIPFILL): the 4:3 frame at the panel's full height, centred (750x560:
         * the whole 752x560, 0.8% wider than 4:3), nearest by precomputed maps (the 2.33x has no exact form; bilinear
         * would blur the HUD). The black sides are written every frame (cheap, and a menu may have drawn there). */
        fill_frame(pix, pitch, sScreen->w, sScreen->h, rot, stage, sw, sh);
    } else if (f->BitsPerPixel == 32) {
        for (int y = 0; y < SCREEN_H; y++) {
            uint32_t *dst = (uint32_t *)(pix + (rot ? SCREEN_H - 1 - y : y) * pitch);
            const uint32_t *src = stage + (y * sh / SCREEN_H) * sw;
            for (int x = 0; x < SCREEN_W; x++) {
                const uint32_t p = src[(rot ? SCREEN_W - 1 - x : x) * sw / SCREEN_W];
                dst[x] = SDL_MapRGB(sScreen->format, (p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF);
            }
        }
    } else { /* 16 bpp */
        for (int y = 0; y < SCREEN_H; y++) {
            uint16_t *dst = (uint16_t *)(pix + (rot ? SCREEN_H - 1 - y : y) * pitch);
            const uint32_t *src = stage + (y * sh / SCREEN_H) * sw;
            for (int x = 0; x < SCREEN_W; x++) dst[x] = px565_dither(src[(rot ? SCREEN_W - 1 - x : x) * sw / SCREEN_W], x, y);
        }
    }
    panel_dump();
    if (SDL_MUSTLOCK(sScreen)) SDL_UnlockSurface(sScreen);
}

/* The menu's backdrop on a larger panel (miyoo_menu.c; Mini v4 / Flip, BK_FLIPFILL): the last frame exactly as
 * fill_frame put it on the panel, unturned (the menu's show() turns it) and opaque, into dst (the panel's w x h, pitch
 * bytes), so the MENU's picture fills the panel as the game does. 0: a 640x480 panel (the menu keeps its 640x480; the
 * Mini's exact 2x) or no frame yet. */
int gfx_miyoo_backdrop_size(int *w, int *h) {
    if (!sScreen || sStageW <= 0 || sStageH <= 0) return 0;
    const SDL_PixelFormat *f = sScreen->format;
    if (!(f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0) || (sScreen->w == SCREEN_W && sScreen->h == SCREEN_H
#if defined(HH_FILLBOX)
        && !k64_fill_on() /* full screen: the menu's picture as the game's on every panel */
#endif
        ))
        return 0;
    *w = sScreen->w; *h = sScreen->h;
    return 1;
}
int gfx_miyoo_backdrop(uint32_t *dst, int w, int h, int pitch) {
    int pw, ph;
    if (!dst || !gfx_miyoo_backdrop_size(&pw, &ph) || w != pw || h != ph || w > 1280 || h > 960) return 0;
#if defined(HH_FILLBOX)
    if (k64_fill((uint8_t *)dst, pitch, w, h, 0, sPresSrc ? sPresSrc : sStage32, sStageW, sStageH)) return 1;
#endif
#if (defined(MP3) || defined(MM64) || defined(Q64)) && !defined(K64)
    if (sPresBox[0] > 0 && box_fill((uint8_t *)dst, pitch, w, h, 0, sPresSrc ? sPresSrc : sStage32, sStageW, sStageH, sPresBox + 1)) return 1;
#endif
    fill_frame((uint8_t *)dst, pitch, w, h, 0, sPresSrc ? sPresSrc : sStage32, sStageW, sStageH);
    return 1;
}

/* Even pictures (hh_even.h): a game that wants them, or the count of them only, sets HH_EVEN in its hh_game.h. Wave Race 64,
 * Kirby 64 and Yoshi's Story have their own times (patches/hh.patch). */
#if defined(HH_EVEN)
#include "hh_even.h"
#endif

#if defined(MP3)
/* The picture half way between two of a board's (gfx_pc.c gfx_half_plan), made by the present thread from the last one
 * and the new one. */
static uint32_t sHalfKeep[BASE_W * BASE_H] __attribute__((aligned(16))) SAVESTATE_EXCLUDE, sHalfFB[BASE_W * BASE_H] __attribute__((aligned(16))) SAVESTATE_EXCLUDE;
static int sHalfJob SAVESTATE_EXCLUDE, sHalfKept SAVESTATE_EXCLUDE; /* sHalfKept: the box of the kept picture's present, 0 none */
static float sHalfD[2] SAVESTATE_EXCLUDE;
static uint64_t sHalfMask[30] SAVESTATE_EXCLUDE;
/* d[x0..x1): the picture s at (x + mx/128, y + my/128), between its four pixels; a and b: its rows y and y + 1 */
static void half_row(uint32_t *d, const uint32_t *a, const uint32_t *b, int x0, int x1, int ix, int fx, int fy) {
    const int w11 = (fx * fy + 64) >> 7, w10 = fx - w11, w01 = fy - w11, w00 = 128 - fx - fy + w11;
    int x = x0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint8x8_t v00 = vdup_n_u8(w00), v10 = vdup_n_u8(w10), v01 = vdup_n_u8(w01), v11 = vdup_n_u8(w11);
    for (; x + 3 < x1; x += 4) {
        const uint8x16_t p = vld1q_u8((const uint8_t *)(a + x + ix)), q = vld1q_u8((const uint8_t *)(a + x + ix + 1));
        const uint8x16_t r = vld1q_u8((const uint8_t *)(b + x + ix)), t = vld1q_u8((const uint8_t *)(b + x + ix + 1));
        uint16x8_t l = vmull_u8(vget_low_u8(p), v00), h = vmull_u8(vget_high_u8(p), v00);
        l = vmlal_u8(l, vget_low_u8(q), v10); h = vmlal_u8(h, vget_high_u8(q), v10);
        l = vmlal_u8(l, vget_low_u8(r), v01); h = vmlal_u8(h, vget_high_u8(r), v01);
        l = vmlal_u8(l, vget_low_u8(t), v11); h = vmlal_u8(h, vget_high_u8(t), v11);
        vst1q_u8((uint8_t *)(d + x), vcombine_u8(vrshrn_n_u16(l, 7), vrshrn_n_u16(h, 7)));
    }
#endif
    for (; x < x1; x++) {
        const uint32_t p = a[x + ix], q = a[x + ix + 1], r = b[x + ix], t = b[x + ix + 1];
        const uint32_t e = (((p & 0xFF00FFu) * w00 + (q & 0xFF00FFu) * w10 + (r & 0xFF00FFu) * w01 + (t & 0xFF00FFu) * w11 + 0x400040u) >> 7) & 0xFF00FFu;
        const uint32_t g = ((((p >> 8) & 0xFF00FFu) * w00 + ((q >> 8) & 0xFF00FFu) * w10 + ((r >> 8) & 0xFF00FFu) * w01 + ((t >> 8) & 0xFF00FFu) * w11 + 0x400040u) >> 7) & 0xFF00FFu;
        d[x] = e | g << 8;
    }
}
static int half_dist(uint32_t a, uint32_t b) { /* the largest difference of a channel */
    int m = 0;
    for (int k = 0; k < 24; k += 8) { const int e = abs((int)(a >> k & 255) - (int)(b >> k & 255)); if (e > m) m = e; }
    return m;
}
/* blocks with something that is not the board's: where the last picture and the new one agree twice as well moved with
 * the board as in place, the board's (the mean of the two), else the new picture's own pixel */
static void half_pick(uint32_t *d, const uint32_t *a, const uint32_t *p, const uint32_t *n, int x0, int x1) {
    int x = x0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const uint32x4_t rgb = vdupq_n_u32(0xFFFFFFu);
    for (; x + 3 < x1; x += 4) {
        const uint8x16_t A = vld1q_u8((const uint8_t *)(a + x)), B = vld1q_u8((const uint8_t *)(d + x));
        const uint8x16_t P = vld1q_u8((const uint8_t *)(p + x)), N = vld1q_u8((const uint8_t *)(n + x));
        uint32x4_t w = vandq_u32(vreinterpretq_u32_u8(vabdq_u8(A, B)), rgb), s = vandq_u32(vreinterpretq_u32_u8(vabdq_u8(P, N)), rgb);
        /* the largest channel in the low byte */
        w = vreinterpretq_u32_u8(vmaxq_u8(vreinterpretq_u8_u32(w), vmaxq_u8(vreinterpretq_u8_u32(vshrq_n_u32(w, 8)), vreinterpretq_u8_u32(vshrq_n_u32(w, 16)))));
        s = vreinterpretq_u32_u8(vmaxq_u8(vreinterpretq_u8_u32(s), vmaxq_u8(vreinterpretq_u8_u32(vshrq_n_u32(s, 8)), vreinterpretq_u8_u32(vshrq_n_u32(s, 16)))));
        const uint32x4_t board = vcltq_u32(vshrq_n_u32(vshlq_n_u32(w, 24), 23), vshrq_n_u32(vshlq_n_u32(s, 24), 24));
        vst1q_u8((uint8_t *)(d + x), vbslq_u8(vreinterpretq_u8_u32(board), vrhaddq_u8(A, B), N));
    }
#endif
    for (; x < x1; x++) {
        if (half_dist(a[x], d[x]) * 2 < half_dist(p[x], n[x])) d[x] = (a[x] | d[x]) - (((a[x] ^ d[x]) >> 1) & 0x7F7F7F7Fu);
        else d[x] = n[x];
    }
}
static void half_make(uint32_t *d, const uint32_t *p, const uint32_t *n, const int *box) {
    const int X0 = box[0], Y0 = box[1], X1 = box[2], Y1 = box[3];
    const int hx = (int)lrintf(sHalfD[0] * 64.0f), hy = (int)lrintf(sHalfD[1] * 64.0f); /* half the step, 1/128 pixel */
    const int bx = hx >> 7, bfx = hx & 127, by = hy >> 7, bfy = hy & 127; /* where the new picture has it */
    const int ax = (-hx) >> 7, afx = (-hx) & 127, ay = (-hy) >> 7, afy = (-hy) & 127; /* and the last one */
    static uint32_t t[BASE_W] SAVESTATE_EXCLUDE;
    int l = X0, r = X1; /* the columns the new picture has; the others came into view and are in the last one only */
    if (X0 - bx > l) l = X0 - bx;
    if (X1 - 1 - bx < r) r = X1 - 1 - bx;
    memcpy(d, n, sizeof(sHalfFB));
    for (int y = Y0; y < Y1; y++) {
        uint32_t *const o = d + y * BASE_W;
        const uint32_t *const nr = n + y * BASE_W, *const pr = p + y * BASE_W;
        const int yb = y + by, ya = y + ay, inb = yb >= Y0 && yb + 1 < Y1, ina = ya >= Y0 && ya + 1 < Y1;
        const uint32_t *const a0 = p + (ina ? ya : y) * BASE_W, *const a1 = ina ? a0 + BASE_W : a0;
        const uint64_t m = sHalfMask[y >> 3];
        int al = X0, ar = X1;
        if (X0 - ax > al) al = X0 - ax;
        if (X1 - 1 - ax < ar) ar = X1 - 1 - ax;
        if (!inb) { if (ina) half_row(o, a0, a1, al, ar, ax, afx, afy); }
        else {
            const uint32_t *const b0 = n + yb * BASE_W;
            half_row(o, b0, b0 + BASE_W, l, r, bx, bfx, bfy);
            if (ina && l > X0) half_row(o, a0, a1, al > X0 ? al : X0, l, ax, afx, afy);
            if (ina && r < X1) half_row(o, a0, a1, r, ar, ax, afx, afy);
        }
        for (int c = X0 >> 3; c < (X1 + 7) >> 3; c++) {
            if (!(m >> c & 1)) continue;
            int e = c + 1;
            while (e < 40 && (m >> e & 1)) e++;
            int x0 = c * 8, x1 = e * 8;
            if (x0 < X0) x0 = X0;
            if (x1 > X1) x1 = X1;
            c = e;
            /* the strips at the edges, only one picture has: the pixel in place */
            const int u = x0 > al && x0 > l ? x0 : al > l ? al : l, v0 = ar < r ? ar : r, v = x1 < v0 ? x1 : v0;
            if (!ina || !inb || u >= v) { memcpy(o + x0, nr + x0, (size_t)(x1 - x0) * 4); continue; }
            half_row(t, a0, a1, u, v, ax, afx, afy);
            half_pick(o, t, pr, nr, u, v);
            if (u > x0) memcpy(o + x0, nr + x0, (size_t)(u - x0) * 4);
            if (v < x1) memcpy(o + v, nr + v, (size_t)(x1 - v) * 4);
        }
    }
}
/* the present thread, before the picture is enlarged; the renderer's buffer is free again after it (gfx_miyoo_present_fence) */
static void half_job(void) {
    const int job = sHalfJob;
    sHalfJob = 0;
    if (job == 3) return; /* the kept picture itself */
    if (job == 0 || !sPresSrc || sStageW != BASE_W || sStageH != BASE_H) { sHalfKept = 0; return; }
    const uint32_t *const n = sPresSrc;
    const uint32_t *show = sHalfKeep;
    if (job == 2 && sHalfKept && sPresBox[0] >= 1) { half_make(sHalfFB, sHalfKeep, n, sPresBox + 1); show = sHalfFB; }
    memcpy(sHalfKeep, n, sizeof(sHalfKeep));
    sHalfKept = 1;
    __atomic_store_n(&sPresSrc, show, __ATOMIC_RELEASE);
}
void gfx_miyoo_present_kept(void) {
    if (!sPresentLock) return;
    SDL_mutexP(sPresentLock);
    while (sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
    if (sHalfKept) {
        extern int gfx_present_box[5];
        sPresSrc = sHalfKeep; sStageW = BASE_W; sStageH = BASE_H; sHalfJob = 3;
        memcpy(sPresBox, gfx_present_box, sizeof(sPresBox));
        sPresentDirect = 0; sPresentPending = 1;
        SDL_CondBroadcast(sPresentCond);
    }
    SDL_mutexV(sPresentLock);
}
#endif

/* The staged frame again, with the notification on it, at once: for a notice no later frame will
 * carry (miyoo_menu.c handheld_menu_notify_wait: SAVE FAILED right before the quit). */
void gfx_miyoo_present_now(void) {
    if (!sScreen || !sPresentLock) return;
    present_acquire();
    blit_stage_to_screen();
    SDL_Flip(sScreen);
    present_release();
}

#if defined(K64)
extern uint64_t hh_host_ns(void), port_time_us64(void);
#endif
#if defined(K64)
#include "hh_panel.h"
#endif
static int present_thread(void *arg) {
    (void)arg;
#if defined(MIYOO)
    { /* made after the game thread took core 0 for its own, this thread had the same pin: the scaling to the panel (Wave Race
       * 3.7 ms a picture, Mega Man 6.2, PERF pres) ran there and the game waited. Core 1, as was meant. <GAME>_PRESCORE=0: as before. */
        extern void miyoo_worker_pin_self(int cpu); extern int miyoo_worker_ready(void);
        const char *e = getenv(HH_ENV("PRESCORE"));
        if (!(e && e[0] == '0') && miyoo_worker_ready()) miyoo_worker_pin_self(1);
    }
#endif
    SDL_mutexP(sPresentLock);
    for (;;) {
        while (!sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
        sPresentPending = 0;
        sPresentBusy = 1;
#if defined(MP3)
        half_job();
#endif
        if (!sPresentDirect) blit_stage_to_screen();
        sPresentDirect = 0;
#if defined(K64)
        const uint64_t slot = sPresSlot;
        SDL_mutexV(sPresentLock);
        panel_wait(slot); /* hh_panel.h: ready early, it goes up at its own refresh: even steps */
#else
#if defined(HH_EVEN)
        const uint64_t due = sPresSlot;
#endif
        SDL_mutexV(sPresentLock);          /* the flip may block: never hold the lock */
#endif
#if defined(HH_EVEN)
        even_wait(due); /* ready early, it goes up at its own refresh */
#endif
        const uint32_t t0 = port_time_us();
        SDL_Flip(sScreen);
        gPortProfFlipUs += port_time_us() - t0;
#if defined(HH_EVEN)
        even_up();
#endif
#if defined(K64)
        panel_up();
        { extern void k64_shown_at(uint64_t); k64_shown_at(hh_host_ns()); } /* the time between pictures on the screen, for the RATE line */
#endif
        SDL_mutexP(sPresentLock);
        sPresentBusy = 0;
        SDL_CondBroadcast(sPresentCond);
    }
    return 0;
}

/* Game thread: wait for the previous frame to leave the staging buffer, then
 * convert this one. Present is one frame behind the render at most. */
static void present(void) {
    int rw = 0, rh = 0;
    {   /* <GAME>_LOADPIC (as Diddy Kong Racing's, Perfect Dark's ...): RESUME GAME starts the game afresh and loads the state
         * a few frames in (savestate.c HH_BOOT_LOAD_FRAME). None of those frames reaches the panel, which stays black: they
         * showed as a flash of the title. LOADPIC=0: as before. */
        static int sOn SAVESTATE_EXCLUDE = -1, sHidden SAVESTATE_EXCLUDE;
        if (sOn < 0) { const char *e = getenv(HH_ENV("LOADPIC")); sOn = !(e && e[0] == '0'); }
        if (sOn && savestate_boot_load_pending()) { sHidden++; return; }
        if (sHidden > 0) { fprintf(stderr, "loadpic: %d frames before the resume not shown\n", sHidden); sHidden = -1; }
    }
    uint32_t *fb = gfx_soft_get_framebuffer(&rw, &rh);
    if (!fb || rw <= 0 || rh <= 0) return;
#if defined(HH_BETWEEN)
    hh_between_look(fb, rw, rh); /* (a frame's own: a flash stays up for two refreshes) */
    /* the picture halfway, too late for its own refresh: left out, or the frame's own would be late too */
    if (hh_between_drawing && !panel_in_time(even_halfway(), 4000000)) { hh_between_late(); return; }
#endif
#if defined(K64)
    { /* RESUME GAME: the game starts, and only some pictures in is the state loaded over it. The screen stays as the question
       * left it, black, and after MENU > LOAD STATE as the menu left it, until the first picture drawn from the state.
       * K64_LOADPIC=1: they are shown (tests) */
        extern int savestate_load_pending(void);
        static int show SAVESTATE_EXCLUDE = -1;
        if (show < 0) { const char *e = getenv(HH_ENV("LOADPIC")); show = e && e[0] == '1'; }
        if (!show && savestate_load_pending()) return;
    }
#endif
    { /* the game thread only copies the frame out (~0.3 ms); the scale and the flip run on the
       * present thread, on the Mini's second core */
        const uint32_t t0 = port_time_us();
        const int fw = rw;
        if (rw > BASE_W) rw = BASE_W; /* the native target is never bigger than the base */
        if (rh > BASE_H) rh = BASE_H;
        if (sPresCopy < 0) {
            const SDL_PixelFormat *f = sScreen->format;
            const char *e = getenv(HH_ENV("PRESCOPY"));
            sPresCopy = (e && e[0] == '1') || !(f->BitsPerPixel == 32 && f->Rshift == 16 && f->Gshift == 8 && f->Bshift == 0) ||
                        sScreen->w != SCREEN_W || sScreen->h != SCREEN_H; /* a larger panel scales the copy */
        }
        extern uint32_t hh_fence_us; /* hh_gfx.c: this wait is not drawing */
        const uint32_t w0 = port_time_us();
        SDL_mutexP(sPresentLock);
        while (sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
        const uint32_t held = port_time_us() - w0;
        hh_fence_us += held;
        if (!sPresCopy && fw == BASE_W && rw == BASE_W && rh == BASE_H) {
            sPresSrc = fb; /* doubled from where the renderer drew it (see sPresSrc) */
        } else {
            sPresSrc = NULL;
            for (int y = 0; y < rh; y++) memcpy(sStage32 + y * rw, fb + y * fw, (size_t)rw * 4);
        }
        sStageW = rw; sStageH = rh;
#if defined(K64)
        { extern uint64_t k64_present_slot(void); sPresSlot = k64_present_slot(); panel_follow(sPresSlot); }
#endif
#if defined(MP3)
        { extern int gfx_present_box[5]; memcpy(sPresBox, gfx_present_box, sizeof(sPresBox)); }
        {   extern int gfx_half_req; extern float gfx_half_d[2]; extern uint64_t gfx_half_mask[30];
            sHalfJob = gfx_half_req;
            if (sHalfJob == 2) { memcpy(sHalfD, gfx_half_d, sizeof(sHalfD)); memcpy(sHalfMask, gfx_half_mask, sizeof(sHalfMask)); } }
#elif defined(MM64) && !defined(K64)
        {   /* The title and the intro (stage 0, areas 0 and 1: the word at 0x801ACA5A): a Servbot waits at the right edge of
             * the frame, up to 12 pixels of it in view, where the N64's TV hid it (its overscan, about 5% a side). Those
             * two are cut to the middle 296x222 and fill the panel; the game itself is shown whole. MM64_TVBOX=0: off */
            static int on SAVESTATE_EXCLUDE = -1;
            if (on < 0) { const char *e = getenv("MM64_TVBOX"); on = !(e && e[0] == '0'); }
            const volatile uint8_t *const st = (const volatile uint8_t *)(uintptr_t)0x801ACA5Au;
            sPresBox[0] = on && st[0] == 0 && st[1] <= 1 ? 3 : 0;
            sPresBox[1] = 12; sPresBox[2] = 9; sPresBox[3] = 308; sPresBox[4] = 231;
        }
#elif defined(Q64) && !defined(K64)
        {   /* The game's modes that leave a black frame for the TV's overscan (the halfword at 0x8007B2E0): 2 the START
             * screens (274x196 of the 320x240), 3 the title with NEW/LOAD/DELETE and 4 the logos and the story (lines 1 to
             * 223, the logos' columns 10 to 309), 5 the ending. Those parts fill the panel; mode 1, the game itself, draws
             * the whole frame and is shown whole, and so is a picture with anything drawn above or below the part (the last
             * game picture as START opens). Q64_TVBOX=0: off */
            static const int box[4][4] = { {29, 22, 291, 218}, {10, 1, 310, 224}, {10, 1, 310, 224}, {10, 1, 304, 222} };
            static int on SAVESTATE_EXCLUDE = -1;
            if (on < 0) { const char *e = getenv("Q64_TVBOX"); on = !(e && e[0] == '0'); }
            static uint32_t last SAVESTATE_EXCLUDE;
            uint32_t st = *(const volatile uint32_t *)(uintptr_t)0x8007B2E0u >> 16;
            const uint32_t now = st;
            if (st < 2 || st > 5) st = last; /* the mode changes up to two pictures before its last one is shown */
            sPresBox[0] = 0;
            if (on && st >= 2 && st <= 5 && rw == BASE_W && rh == BASE_H) {
                uint32_t any = 0;
                for (int k = 0; k < 4; k++) sPresBox[1 + k] = box[st - 2][k];
                for (int y = 0; y < rh; y++) {
                    if (y >= sPresBox[2] - 1 && y <= sPresBox[4]) { y = sPresBox[4]; continue; }
                    for (int x = 0; x < rw; x++) any |= fb[y * fw + x];
                }
                if (now != st) /* that last one: black at the sides too */
                    for (int y = sPresBox[2]; y < sPresBox[4]; y++) any |= fb[y * fw] | fb[y * fw + 8] | fb[y * fw + rw - 9] | fb[y * fw + rw - 1];
                if (!(any & 0xF0F0F0u)) { sPresBox[0] = 3; last = st; }
                else if (now != st) last = 0;
            }
        }
#endif
        sPresentDirect = 0;
#if defined(HH_EVEN)
#if defined(HH_BETWEEN)
        if (hh_between_drawing) sPresSlot = even_halfway(); /* (the game's clock follows the panel by the frames' own pictures) */
        else
#endif
        even_due();
#endif
        sPresentPending = 1;
        SDL_CondBroadcast(sPresentCond);
        SDL_mutexV(sPresentLock);
        PORT_PROF_ADD(PROF_PRES, port_time_us() - t0 - held); /* (hh_gfx.c adds the waits) */
    }
}

/* Take the screen for direct drawing (menu): wait until the thread is idle
 * and hold the lock so it stays idle until present_release(). */
static void present_acquire(void) {
    if (!sPresentLock) return;
    SDL_mutexP(sPresentLock);
    while (sPresentPending || sPresentBusy) SDL_CondWait(sPresentCond, sPresentLock);
}
static void present_release(void) { if (sPresentLock) SDL_mutexV(sPresentLock); }

/* A clean end for a process that is followed by another SDL process on the same screen (the
 * device bench's runs, hh_bench.c): the present thread idle and held, the panel back on page 1,
 * then SDL_Quit, which gives the console back its text mode and keyboard. Without it the next
 * run's SDL came up and hung at its first flip (the user: "went to black after one test"). *
 * X50 (the same in every port): returns 1 once SDL is down, 0 if a flip was still running after
 * ~0.5 s (SDL left up rather than pulled from under it). The watchdog first (SSB64's port_exit):
 * SIGALRM's default action ends the process, so a flip or an SDL_Quit that never returns can't
 * keep the launcher from coming back. Never released: the process ends right after. */
int gfx_wm_shutdown(void) {
    static int sDone = -1;
    sigset_t s;

    if (sDone >= 0) return sDone; /* the bench's way out, then the exit's */
    signal(SIGALRM, SIG_DFL);
    sigemptyset(&s);
    sigaddset(&s, SIGALRM);
    sigprocmask(SIG_UNBLOCK, &s, NULL);
    alarm(5);
    if (sPresentLock) {
        SDL_mutexP(sPresentLock);
        for (int i = 0; (sPresentPending || sPresentBusy) && i < 50; i++)
            SDL_CondWaitTimeout(sPresentCond, sPresentLock, 10);
        if (sPresentBusy) return sDone = 0;
    }
    fb_unpan();
    SDL_Quit();
    return sDone = 1;
}

/* <GAME>_PICSUM=<file> (tests): a line for every picture, the halfway ones too: its retrace, which it is and a sum of its pixels; every 64th
 * of the frame's own also a sum of the N64's memory. Two builds that draw and play the same write the same file. */
static const uint32_t *sPicsumOf SAVESTATE_EXCLUDE; /* (another picture than the renderer's) */
static void picsum(int half) {
    static FILE *f SAVESTATE_EXCLUDE; static int init SAVESTATE_EXCLUDE; static unsigned n SAVESTATE_EXCLUDE;
    extern unsigned int hh_vicount;
    int w = 0, h = 0;
    if (!init) { const char *e = getenv(HH_ENV("PICSUM")); init = 1; if (e && e[0]) f = fopen(e, "w"); }
    if (!f) return;
    const uint32_t *p = gfx_soft_get_framebuffer(&w, &h);
    if (sPicsumOf) p = sPicsumOf;
    uint64_t s = 14695981039346656037ull, r = 0;
    for (int i = 0; p && i < w * h; i++) s = (s ^ (p[i] & 0xFFFFFFu)) * 1099511628211ull;
#if defined(HH_XRAM)
    if (!half && (n & 63) == 0) { const uint32_t *const m = (const uint32_t *)(uintptr_t)0x80000000u; r = 1; for (int i = 0; i < 0x100000; i++) r = (r ^ m[i]) * 1099511628211ull; }
#endif
    if (!half) n++;
    fprintf(f, "%u %s %016llx %llx\n", hh_vicount, half ? "half" : "own", (unsigned long long)s, (unsigned long long)r);
    fflush(f);
}
static void gfx_sdl12_swap_buffers_begin(void) {
#if defined(MIYOO)
    { /* BK_NOTICE_AT=<frame> (tests): a SAVED SLOT 1 notice from that presented frame on (the panel dumps' overlay) */
        static long at SAVESTATE_EXCLUDE = -2, n SAVESTATE_EXCLUDE;
        if (at == -2) { const char *e = getenv(HH_ENV("NOTICE_AT")); at = e && e[0] ? atol(e) : -1; }
        if (at >= 0 && n++ == at) handheld_menu_notify("SAVED SLOT 1");
    }
#endif
    { extern void hh_gfx_vi_black_apply(void); hh_gfx_vi_black_apply(); }
    present();
#if defined(HH_BETWEEN)
    picsum(hh_between_drawing != 0);
    if (hh_between_drawing) return; /* (the pictures halfway: the PC build's POPDUMP, gfx_null.c) */
#else
    picsum(0);
#endif

    { /* MK64_DUMP=<dir> [MK64_DUMP_EVERY=n]: PPM dumps of the render buffer
       * (same contract as the desktop backend; drives the qemu smoke test).
       * Counts rendered frames -- dropped frames never reach the swap. */
        extern void gfx_soft_dump_ppm(const char *path);
        static const char *sDumpDir SAVESTATE_EXCLUDE; static long sEvery SAVESTATE_EXCLUDE = -1; static long sFrame SAVESTATE_EXCLUDE;
        if (sEvery < 0) {
            sDumpDir = getenv(HH_ENV("DUMP"));
            const char *e = getenv(HH_ENV("DUMP_EVERY"));
            sEvery = e ? atol(e) : 60;
            if (sEvery <= 0) sEvery = 60;
        }
#if defined(MP3)
        { /* MP3_DUMP_VILIST=<vi>,<vi>,... (tests, as gfx_null): the first frame at or after each retrace, <dir>/vi<vi>.ppm,
           * instead of the frame count (the ARM build's frames against the x86 proxy's at the same VIs) */
            static const char *vl SAVESTATE_EXCLUDE; static int vinit SAVESTATE_EXCLUDE;
            extern unsigned int hh_vicount;
            if (!vinit) { vinit = 1; vl = getenv(HH_ENV("DUMP_VILIST")); if (vl && !*vl) vl = NULL; }
            if (sDumpDir && vl && (long)hh_vicount >= atol(vl)) {
                char path[512];
                snprintf(path, sizeof(path), "%s/vi%06ld.ppm", sDumpDir, atol(vl));
                gfx_soft_dump_ppm(path);
                while (vl && atol(vl) <= (long)hh_vicount) { vl = strchr(vl, ','); if (vl) vl++; }
            }
            if (vl || vinit == 2) { vinit = 2; sFrame++; return; }
        }
        if (sDumpDir && (sFrame % sEvery) == 0) {
#elif defined(MM64)
        static long sFromVi SAVESTATE_EXCLUDE = -1; /* MM64_DUMP_FROMVI=<vi> (tests): only from that retrace on */
        extern unsigned int hh_vicount;
        if (sFromVi < 0) sFromVi = getenv(HH_ENV("DUMP_FROMVI")) ? atol(getenv(HH_ENV("DUMP_FROMVI"))) : 0;
        if (sDumpDir && (sFrame % sEvery) == 0 && (long)hh_vicount >= sFromVi) {
#elif defined(DRM)
        if (sDumpDir && (sFrame % sEvery) == 0) {
#else /* Q64 */
        static long sViNext SAVESTATE_EXCLUDE = -2, sViStep SAVESTATE_EXCLUDE;
        extern unsigned int hh_vicount;
        if (sViNext == -2) { /* Q64_DUMP_VI=<first>:<step> (tests): the first frame at or after each VI target, as
                              * <dir>/vi<target>.ppm, as gfx_null's (to pair with the N64's captures) */
            const char *e = getenv(HH_ENV("DUMP_VI"));
            sViNext = -1;
            if (e && sscanf(e, "%ld:%ld", &sViNext, &sViStep) != 2) sViNext = -1;
            if (sViStep <= 0) sViStep = 60;
        }
        if (sDumpDir && sViNext >= 0) {
            if ((long)hh_vicount >= sViNext) {
                char path[512];
                while ((long)hh_vicount >= sViNext + sViStep) sViNext += sViStep;
                snprintf(path, sizeof(path), "%s/vi%06ld.ppm", sDumpDir, sViNext);
                gfx_soft_dump_ppm(path);
                sViNext += sViStep;
            }
        } else if (sDumpDir && (sFrame % sEvery) == 0) {
#endif
            char path[512];
            snprintf(path, sizeof(path), "%s/frame_%06ld.ppm", sDumpDir, sFrame);
            gfx_soft_dump_ppm(path);
        }
        sFrame++;
    }
}

static void gfx_sdl12_swap_buffers_end(void) { }
static double gfx_sdl12_get_time(void) { return SDL_GetTicks() / 1000.0; }

struct GfxWindowManagerAPI gfx_sdl = {
    gfx_sdl12_init,
    gfx_sdl12_set_keyboard_callbacks,
    gfx_sdl12_set_fullscreen_changed_callback,
    gfx_sdl12_set_fullscreen,
    gfx_sdl12_main_loop,
    gfx_sdl12_get_dimensions,
    gfx_sdl12_handle_events,
    gfx_sdl12_start_frame,
    gfx_sdl12_swap_buffers_begin,
    gfx_sdl12_swap_buffers_end,
    gfx_sdl12_get_time,
};

#endif /* HANDHELD */
