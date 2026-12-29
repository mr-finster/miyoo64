/**
 * Miyoo Mini window backend: SDL 1.2, the game's output size (320x240, or the square size with
 * screen= in the settings file) scaled to the panel by miyoo_video.c, 16bpp, triple buffering.
 *
 * - The soft rasterizer renders ARGB8888 at gfx_current_dimensions; present
 *   converts to the screen format. A dynamic-resolution ladder (RES_LADDER)
 *   renders smaller under load and NN-upscales in the same pass.
 * - Pacing: 30 fps via SDL_GetTicks, up to FRAMESKIP_MAX skipped renders in
 *   a row when behind (logic always runs).
 * - MENU (ESCAPE) opens the modal overlay in handheld_menu.c.
 * - Power: the OS's SIGTERM at power-off (or any other kill) takes the EXIT GAME path -- auto save,
 *   then quit -- so the next start offers RESUME GAME.
 */
#if defined(HANDHELD)

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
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
#include <ucontext.h>
#include <poll.h>
#include <time.h>

#include "gfx_window_manager_api.h"
#include "handheld_menu.h"
#include "handheld_screen.h"
#if defined(MIYOO)
#include "miyoo_video.h"
#include "miyoo_worker.h"
#include "miyoo_watchdog.h"
#include "miyoo_clock.h"
#endif
#include "savestate.h"
#include "../port.h"
extern u32 port_time_us(void);
#if defined(MIYOO)
#ifndef HH_ENV
#define HH_ENV(name) "DKR_" name
#endif
unsigned long long hh_host_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000000ull + (unsigned long long)ts.tv_nsec;
}
#include "hh_lead.h" /* DKR_PANEL: each picture at its own refresh of the panel */

/* port_vi_fields (ultra_port.c): with DKR_PANEL (hh_lead.h) the fields are the panel's refreshes (the European game's 20 ms:
 * two or three refreshes for its two), so what the game moves on by is what its picture stays up. Waits until `min` have
 * passed since the last call; how many did, or 0: the caller's own clock. */
static int sTwoWas SAVESTATE_EXCLUDE; /* the last frame drawn had two pictures */
int gfx_wm_wait_fields(int min, int field_us) {
    static uint64_t sPrev SAVESTATE_EXCLUDE;  /* the last call's refresh */
    static double sPart SAVESTATE_EXCLUDE;    /* the European fields' remainder, in refreshes */
    extern int port_fps60(void);
    const double f = field_us > 18000 && sLeadP > 0 ? field_us * 1e3 / sLeadP : 1.0; /* a field, in refreshes */
    const double want = sPart + min * f;
    const int vis = (int)(want + 0.001);
    int n = min, k;
    if (sPrev) sLeadUp = sPrev + (uint64_t)(vis * sLeadP);
    const int64_t late = lead_late();
    if (late == LEAD_OLD) { sPrev = 0; sPart = 0; return 0; }
    if (late < 0) lead_wait();
    k = sLeadTwo; /* (two of these calls a frame) */
    /* two pictures a frame, one a refresh: the first can't be started more than 1.85 refreshes ahead */
    lead_begin_step(0, port_fps60() || sTwoWas ? 1.85 : 2.85, (int64_t)sLeadP);
    sLeadTwo = k;
    k = sPrev ? (int)((double)(int64_t)(sLeadUp - sPrev) / sLeadP + 0.5) : vis;
    sPart = want - vis;
    if (k > vis) { n = min + (int)((k - vis) / f + sPart); if (f > 1.0) sPart += k - vis - (n - min) * f; } /* a late frame: what passed */
    if (sPart < 0) sPart = 0;
    sPrev = sLeadUp;
    return n;
}
#endif

/* Mirror of gfx_pc.h's GfxDimensions (that header drags in Gfx/ultra types).
 * gfx_pc reads it only at init; the res ladder pokes it directly. */
struct GfxDimensions { uint32_t width, height; float aspect_ratio; };
extern struct GfxDimensions gfx_current_dimensions;

/* The output size: 320x240, or the square size with screen= in the settings file
 * (handheld_screen.c). Set once in gfx_sdl12_init, before anything draws. */
static int sScrW SAVESTATE_EXCLUDE = 240, sScrH SAVESTATE_EXCLUDE = 240;
#define SCREEN_W sScrW
#define SCREEN_H sScrH
#define SCREEN_MAX_W 320
#if defined(DKR_PAL264)
#define SCREEN_MAX_H 264
#else
#define SCREEN_MAX_H 240
#endif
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
static uint16_t sStage[SCREEN_MAX_W * SCREEN_MAX_H] SAVESTATE_EXCLUDE;
#if defined(MIYOO)
/* Miyoo: the frame as rendered, 32 bits, which the present thread doubles and turns straight onto
 * the panel (miyoo_draw32): no RGB565 stage, so no banding and less work (GoldenEye's present).
 * sStage32W 0: this frame went the 565 way (a panel miyoo_draw32 can't take). */
static uint32_t sStage32[SCREEN_MAX_W * SCREEN_MAX_H] SAVESTATE_EXCLUDE;
static int sStage32W SAVESTATE_EXCLUDE, sStage32H SAVESTATE_EXCLUDE;
static volatile int sPinPresent SAVESTATE_EXCLUDE; /* the worker is on: the present thread moves to core 1 */
static int sWdPresent SAVESTATE_EXCLUDE;           /* the present thread has registered with the watchdog */
#endif
static SDL_mutex *sPresentLock SAVESTATE_EXCLUDE;
static SDL_cond *sPresentCond SAVESTATE_EXCLUDE;
static SDL_Thread *sPresentThread SAVESTATE_EXCLUDE;
static volatile int sPresentPending SAVESTATE_EXCLUDE, sPresentBusy SAVESTATE_EXCLUDE;
/* The speed round (2026-09-26; the F-Zero X port dc2c6d6, -0.4 ms a picture on its device): at 1:1 the
 * picture is converted straight into the screen surface and the thread only flips, instead of
 * converting into sStage for the thread to copy. DKR_PRES=0: through sStage. */
static int sPresMode SAVESTATE_EXCLUDE = -1;
static volatile int sPresentDirect SAVESTATE_EXCLUDE; /* the pending picture is already in the surface */
void gfx_wm_set_present_mode(int mode) { sPresMode = mode ? 1 : 0; } /* main.c's pres=both (gfx_sdl.c: a no-op) */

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
 * composites the two (gfx_soft.c). DKR_DYNRES=0 disables the ladder. */
static const int sResPct[] = { 100, 95, 90, 85, 80, 75, 70, 65, 60 };
#define RES_STEPS ((int)(sizeof(sResPct) / sizeof(sResPct[0])))
static int sResIdx SAVESTATE_EXCLUDE;     /* current ladder position */
static int sResEnabled SAVESTATE_EXCLUDE; /* DKR_DYNRES=0 disables the ladder */

extern void gfx_soft_set_render_res(int nat_w, int nat_h, int int_w, int int_h);

static void apply_res(int idx) {
    if (idx < 0) idx = 0;
    if (idx >= RES_STEPS) idx = RES_STEPS - 1;
    sResIdx = idx;
    /* 320x240 screen: the N64's own size, presented 1:1 whatever the display mode says */
    const int base_w = (SCREEN_W == 320 || gHandheldDisplayMode != HH_DISPLAY_CONVERT) ? 320 : 240;
#if defined(DKR_PAL264)
    const int base_h = 264;
#else
    const int base_h = 240;
#endif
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
    if (sResEnvForced) return; /* DKR_DYNRES pins it for testing */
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
    if (sResEnvForced && sResEnabled) return; /* DKR_DYNRES=1 pins the ladder for testing */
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
/* A fatal signal leaves one line in console.log (stderr is the log on the device): the signal, the
 * iteration, and on ARM where it happened -- pc, lr (usually the caller) and the faulting address.
 * The binary is non-PIE and keeps its symbols, so `addr2line -f -e dkr <pc> <lr>` names them.
 * main.c installs its own line for these signals (on_signal), but this handler replaced it at init,
 * so a crash on the device left nothing: the log just stopped. Only write() and arithmetic here
 * (signal context), then the panel unpanned and the default action, as before. */
extern u32 port_frame_count(void);
static char *fatal_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *fatal_hex(char *p, unsigned long v) {
    for (int s = 28; s >= 0; s -= 4) *p++ = "0123456789abcdef"[(v >> s) & 15];
    return p;
}
static char *fatal_dec(char *p, unsigned long v) {
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 12);
    while (n) *p++ = t[--n];
    return p;
}
static void fatal_handler(int sig, siginfo_t *si, void *ucv) {
    char buf[160], *p = buf;
    p = fatal_str(p, "FATAL: signal "); p = fatal_dec(p, (unsigned long)sig);
    p = fatal_str(p, " at iteration "); p = fatal_dec(p, port_frame_count());
#if defined(__arm__)
    {
        const ucontext_t *uc = (const ucontext_t *)ucv;
        p = fatal_str(p, ", pc "); p = fatal_hex(p, uc->uc_mcontext.arm_pc);
        p = fatal_str(p, " lr "); p = fatal_hex(p, uc->uc_mcontext.arm_lr);
    }
#else
    (void)ucv;
#endif
    if (si && si->si_code > 0) { /* a fault the kernel raised (not abort() / raise()): the address */
        p = fatal_str(p, " addr "); p = fatal_hex(p, (unsigned long)(uintptr_t)si->si_addr);
    }
    *p++ = '\n';
    (void)!write(2, buf, (size_t)(p - buf));
    fb_unpan();
#if defined(MIYOO)
    miyoo_clock_restore(); /* the clock the OS had (miyoo_clock.c: open/mmap/write only) */
#endif
    signal(sig, SIG_DFL);
    raise(sig);
}
static void fatal_handlers_install(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = fatal_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL); sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);  sigaction(SIGABRT, &sa, NULL);
}

/* The OS's power-off (and any plain kill) sends SIGTERM: the game saves the auto save at the next
 * iteration boundary and quits (savestate.c). When the signal came, so savestate.c can log how long
 * the save took after it: monotonic ms since init + 1 (0 = no signal yet); clock_gettime is
 * async-signal-safe. */
static time_t sPowerBaseSec SAVESTATE_EXCLUDE;
static volatile sig_atomic_t sPowerFirstMs SAVESTATE_EXCLUDE;
static int power_ms_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int)((ts.tv_sec - sPowerBaseSec) * 1000 + ts.tv_nsec / 1000000);
}
int handheld_power_signal_ms(void) { return sPowerFirstMs ? power_ms_now() - (sPowerFirstMs - 1) : -1; }
int handheld_power_pending(void) { return sResumeSave; }

static void resume_save_handler(int sig) {
    (void)sig;
    const int saved_errno = errno;
    if (!sPowerFirstMs) sPowerFirstMs = power_ms_now() + 1;
    sResumeSave = 1; /* the save is handled at the next swap, outside the signal context */
    errno = saved_errno;
}

/* 16bpp, else the 32bpp fallback */
static SDL_Surface *set_video_mode(int w, int h) {
    /* the 320x240 RGB565 surface everything draws into; miyoo_video.c scales it to the panel */
    SDL_Surface *s = miyoo_set_video_mode(w, h, 16, SDL_HWSURFACE | SDL_TRIPLEBUF);
    return s;
}

static void gfx_sdl12_init(const char *game_name, bool start_in_fullscreen) {
    (void)game_name; (void)start_in_fullscreen;
    SDL_Init(SDL_INIT_VIDEO /* no SDL_INIT_TIMER: its thread woke every 1 ms and nothing uses SDL timers */);
    SDL_ShowCursor(SDL_DISABLE);
    sScrW = handheld_screen_w(); sScrH = handheld_screen_h();
#if defined(DKR_PAL264)
    sScrW = 320; sScrH = 264;
#endif
    sScreen = set_video_mode(SCREEN_W, SCREEN_H);
#if defined(DKR_PAL264)
    if (sScreen && (sScreen->w != SCREEN_W || sScreen->h != SCREEN_H)) sScreen = NULL;
#else
    if (SCREEN_W != 240 && (!sScreen || sScreen->w != SCREEN_W || sScreen->h != SCREEN_H)) {
        /* the display can't do 320x240: back to the square size */
        handheld_screen_confirm(sScreen ? sScreen->w : 0, sScreen ? sScreen->h : 0);
        sScrW = handheld_screen_w(); sScrH = handheld_screen_h();
        sScreen = set_video_mode(SCREEN_W, SCREEN_H);
    }
#endif
    if (!sScreen) {
        fprintf(stderr, "gfx_sdl12: SDL_SetVideoMode failed: %s\n", SDL_GetError());
        exit(1);
    }
    { /* Resolution: FULL 240 by default (device round 7: native res is now
       * cheap -- the unified backend drops the composite at 240 -- so lock it
       * and never change resolution. The DYNAMIC ladder is a menu option for
       * a track that can't hold 30 at native. DKR_DYNRES overrides for tests:
       * =1 forces dynamic, =0 forces full; unset uses the saved setting
       * (loaded by handheld_menu_init -> gfx_sdl12_set_res_dynamic). */
        const char *e = getenv("DKR_DYNRES");
        if (e) { sResEnabled = (e[0] != '0'); sResEnvForced = 1; }
        else   sResEnabled = 0; /* saved setting applied at menu init */
    }
    apply_res(0);
    atexit(fb_unpan);
    fatal_handlers_install();
    /* The OS's power-off (and any plain kill) sends SIGTERM: auto save and quit. */
    { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); sPowerBaseSec = ts.tv_sec; }
    signal(SIGTERM, resume_save_handler);
    signal(SIGHUP, resume_save_handler);
    sPresentLock = SDL_CreateMutex();
    sPresentCond = SDL_CreateCond();
    sPresentThread = SDL_CreateThread(present_thread, NULL);
    if (!sPresentThread) fprintf(stderr, "gfx_sdl12: present thread failed: %s\n", SDL_GetError());
    handheld_menu_init(sScreen);
    { /* Headless menu-layout check: render every zone to PPM and exit. */
        const char *td = getenv("DKR_MENU_TEST");
        if (td && td[0]) { handheld_menu_test_dump(td); exit(0); }
    }
#if defined(MIYOO)
    /* The second core (gfx_soft.c splits each big 3D triangle's rows with it): started last, so the
     * present and audio threads made above keep both cores; the game thread is pinned to core 0, the
     * worker to core 1, and the present thread joins the worker there (sPinPresent). DKR_THREADS=1/2
     * wins, then threads=1/2 in dkr_display.cfg; with one core online it stays off by itself. */
    {
        const char *e = getenv("DKR_THREADS");
        if (!(e && e[0]) && handheld_cfg_threads() == 1) fprintf(stderr, "worker: off (threads=1 in the cfg)\n");
        else if (miyoo_worker_start()) sPinPresent = 1;
    }
    miyoo_wd_start(); /* a stall report in console.log if no picture comes for 3 s (miyoo_watchdog.c) */
#endif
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
                    { const u32 t0 = port_time_us();
#if defined(MIYOO)
                      gMiyooWdGame = WD_PRESENT_WAIT; /* a present thread stuck in its flip is still reported */
#endif
                      present_acquire();
#if defined(MIYOO)
                      gMiyooWdGame = WD_MENU;
#endif
                      handheld_menu_run(sScreen);
                      present_release();
#if defined(MIYOO)
                      gMiyooWdGame = WD_RUN;
#endif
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
    if (sResumeSave) {
        /* the OS's power-off (SIGTERM): the auto save at the next iteration boundary, then quit.
         * EEPROM writes already hit disk. */
        sResumeSave = 0;
        fprintf(stderr, "gfx_sdl12: SIGTERM: auto save, then quit\n");
        savestate_request_exit_save(); /* the Miyoo's power-off: EXIT GAME's save */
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

static u32 sFirstUs SAVESTATE_EXCLUDE; /* what the last frame's first picture of two took (below) */
static void ladder_step(void) {
    extern int gfx_soft_last_frame_had_3d;
    /* Only rendered frames with 3D carry information: a skipped iteration is
     * cheap by construction, and a menu frame costs the same at every rung. */
    if (!sDoRender || !gfx_soft_last_frame_had_3d) { sOverCount = 0; return; }
    u32 work_us = gPortProfLast[PROF_ITER] > gPortProfLast[PROF_SLEEP] ? gPortProfLast[PROF_ITER] - gPortProfLast[PROF_SLEEP] : 0;
    const int two = sFirstUs > 0; /* the picture between is left out before the resolution goes down */
    work_us = work_us > sFirstUs ? work_us - sFirstUs : 0;
    const float work = work_us / 1000.0f; /* iteration WORK: pacing sleep/menu/save excluded */
    const float r3d  = gPortProfLast[PROF_R3D] / (two ? 2000.0f : 1000.0f);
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

static bool gfx_sdl12_start_frame(void) {
    { /* DKR_TRACE_AT=<frame>: arm gfx_pc's per-draw trace for 2 frames there (as gfx_sdl.c) */
        static long sTraceAt = -2, sTraceFrame;
        if (sTraceAt == -2) { const char *e = getenv("DKR_TRACE_AT"); sTraceAt = e ? atol(e) : -1; }
        if (sTraceAt >= 0 && sTraceFrame == sTraceAt) { extern int gfx_trace_frames; gfx_trace_frames = 2; }
        sTraceFrame++;
    }
    if (sResEnabled) ladder_step();
#if 1
    /* DKR: the game paces itself (fb_update counts 60 Hz fields, port_vi_fields)
     * and scales its simulation by the fields that passed, so it neither needs
     * nor wants a second pacer here: render every frame, never sleep. */
    sDoRender = true; sSkipsInARow = 0;
    sLastFrameMs = SDL_GetTicks();
    return true;
#endif

    const uint32_t now = SDL_GetTicks();
    if (sDeadlineMs == 0) sDeadlineMs = now;
    const int late = (int)(now - sDeadlineMs); /* < 0: early */
    if (late <= 0) {
        if (late < 0) { SDL_Delay((uint32_t)(-late)); PORT_PROF_ADD(PROF_SLEEP, (u32)(-late) * 1000u); }
        sDoRender = true; sSkipsInARow = 0;
        sDeadlineMs += FRAME_TIME_MS;
    } else if (late < LATE_SLOWDOWN_MS || sSkipsInARow >= FRAMESKIP_MAX) {
        sDoRender = true; sSkipsInARow = 0;
        sDeadlineMs = now + FRAME_TIME_MS; /* slow-motion: no debt carried */
    } else {
        sDoRender = false; sSkipsInARow++;   /* spike: one cheap logic-only iteration... */
        sDeadlineMs = now;                   /* ...then render at once, no sleep */
    }
    sLastFrameMs = now;
    return sDoRender;
}

/* Two pictures for a frame of two fields (../gfx/between.h): the one halfway from the frame before, then the frame's own, a
 * refresh apart: 60 a second, with the game at its 30. Only while both fit: a frame that would take more than the two refreshes
 * it has is drawn once, for both; the third such frame within a second, and they are all drawn once until there has been room
 * for a while: 20 frames, and twice as long each time it didn't last 10 seconds, up to 80 (an even 30 a second looks better
 * than one that jumps between the two). The European game's frames are 40 ms, two refreshes or three: its own picture has what
 * the picture between leaves of them. fps=30 in dkr_display.cfg or DKR_BETWEEN=0: one picture a frame, as before; fps=60 (the
 * game itself without its hold): the same. DKR_FAST=1 (tests): always two. */
static int sTwo SAVESTATE_EXCLUDE = -1, sTwoOn SAVESTATE_EXCLUDE = 1, sTwoRoom SAVESTATE_EXCLUDE,
           sTwoNeed SAVESTATE_EXCLUDE = 20, sTwoLasted SAVESTATE_EXCLUDE = 1000;
static float sTwoMiss SAVESTATE_EXCLUDE;
static u32 sDrawT0 SAVESTATE_EXCLUDE, sDrawUs SAVESTATE_EXCLUDE, sDrawAvg SAVESTATE_EXCLUDE; /* what one picture takes to draw: the most lately, and about */
static int sIsFirst SAVESTATE_EXCLUDE;
unsigned gPortTwo[4] SAVESTATE_EXCLUDE; /* the log: frames of two fields with two pictures, with one: a cut or a start, no room, held at 30 */
#if defined(MIYOO)
static u32 frame_us(void) { return sLeadT2 ? (u32)((hh_host_ns() - sLeadT2) / 1000u) : 0; } /* since the frame's time */
#endif

/* A new scene or a camera cut starts afresh: its first pictures are slow (textures made for the first time) and say nothing about
 * the rest. For its first 2 seconds what a picture takes is learnt faster, and once 4 frames with room are enough to come back;
 * without that a level began at 30 for up to 5 seconds. After a cut in the same scene, how it went so far still counts. */
unsigned gTwoWhy[4] SAVESTATE_EXCLUDE; /* the log: the frames that had no room: how many, us that weren't drawing, a picture's us, how often 30 was gone back to */
#define TWO_FRESH 60 /* frames; a new start counts only this long and half as long again after the last */
static int sTwoSince SAVESTATE_EXCLUDE = 1000, sTwoSoon SAVESTATE_EXCLUDE, sTwoNeedWas SAVESTATE_EXCLUDE = 20, sTwoNot SAVESTATE_EXCLUDE;
static u32 sTwoAt SAVESTATE_EXCLUDE;
static __attribute__((unused)) void two_ready(void) { /* there is a picture between this frame and the last; sTwoNot: for how many there was none */
    const u32 now = port_time_us(), gap = now - sTwoAt;
    sTwoAt = now;
    if (gap > 150000) sTwoNot += 5; /* (something was loaded) */
    if (sTwoNot) {
        const int scene = sTwoNot >= 5; /* else a camera cut */
        sTwoNot = 0;
        if (sTwoSince > TWO_FRESH + TWO_FRESH / 2 || sTwoSince < 2) {
            if (scene) { sTwoNeedWas = 20; if (sTwoNeed > 20) sTwoNeed = 20; }
            sTwoSince = 0; sTwoSoon = 1;
            if (!sTwoOn && sTwoNeed > 4) { sTwoNeedWas = sTwoNeed; sTwoNeed = 4; sTwoSoon = 0; }
        }
    }
    if (sTwoSince < 1000) sTwoSince++;
}
static __attribute__((unused)) void two_hold(void) { /* one picture a frame from here, until there was room for sTwoNeed frames */
    sTwoOn = 0; sTwoRoom = 0;
    if (sTwoNeed < 20) sTwoNeed = sTwoNeedWas; /* (the quick way back didn't last: on from where it was) */
    sTwoNeed = sTwoLasted >= 300 ? 20 : sTwoNeed < 80 ? sTwoNeed * 2 : 80;
    if (sTwoSoon && sTwoSince < TWO_FRESH) { sTwoNeedWas = sTwoLasted >= 300 ? 20 : sTwoNeed / 2; sTwoNeed = 4; }
    sTwoSoon = 0;
}

int port_gfx_two_pictures(void) {
    extern int between_ready(int task), port_fps60(void);
    extern s32 gSPTaskNum, gPortRate;
    static int nopace SAVESTATE_EXCLUDE = -1;
    int two = 0;
    sFirstUs = 0; sIsFirst = 0; sTwoWas = 0;
#if defined(MIYOO)
    sLeadTwo = 0;
#endif
    if (sTwo < 0) {
        const char *e = getenv("DKR_BETWEEN"), *n = getenv("DKR_FAST"), *f = getenv("DKR_FPS");
        sTwo = e ? e[0] != '0' : (f && f[0] ? atoi(f) : handheld_cfg_fps()) != 30;
        nopace = n && n[0] == '1';
        fprintf(stderr, "between: %s\n", sTwo ? "two pictures a frame while there is time (fps=30: one)" : "one picture a frame");
    }
    sDrawT0 = port_time_us();
    if (!sTwo || port_fps60() || gPortRate < 2) { sTwoNot++; return 0; }
#if defined(MIYOO)
    { extern int port_bench_on(void); if (port_bench_on()) return 0; } /* (the Bench measures one picture a frame) */
    if (savestate_boot_load_pending()) return 0; /* (not shown) */
#endif
    if (!between_ready((int)gSPTaskNum)) { gPortTwo[1]++; sTwoNot++; return 0; }
    two_ready();
    if (nopace) two = 1;
#if defined(MIYOO)
    else if (__atomic_load_n(&sLeadBehind, __ATOMIC_RELAXED) >= 2) two = 0; /* every picture a refresh late: a frame with one catches up */
    else if (sLeadT2) {
        /* the drawing comes first in the loop: what the rest took in the last frame is still to come */
        const u32 busy = gPortProfLast[PROF_SLEEP] + gPortProfLast[PROF_GFX],
                  other = gPortProfLast[PROF_ITER] > busy ? gPortProfLast[PROF_ITER] - busy : 0,
                  room = (u32)(2.0 * sLeadP / 1000.0) - 1200, /* 1.2 ms for what isn't counted */
                  rest = frame_us() + other, need = rest + 2 * sDrawUs;
        sTwoMiss *= 0.97f;
        if (sTwoOn) {
            two = need <= room;
            if (sTwoLasted < 1000) sTwoLasted++;
            if (!two) { gTwoWhy[0]++; gTwoWhy[1] += rest; gTwoWhy[2] += sDrawUs; }
            if (!two && (sTwoMiss += 1.0f) > 2.5f) { gTwoWhy[3]++; two_hold(); }
        } else {
            /* a frame counts for more the more room it has: where it is clear, 60 is back at once; where it is close, not */
            sTwoRoom += rest + 2 * sDrawAvg + 2500 > room ? (sTwoRoom > 4 ? -4 : -sTwoRoom) : need + 5000 <= room ? 8 : need + 3500 <= room ? 3 : 1;
            if (sTwoRoom >= sTwoNeed) { sTwoOn = 1; sTwoMiss = 0.0f; sTwoLasted = 0; }
        }
    }
#endif
    gPortTwo[two ? 0 : sTwoOn ? 2 : 3]++;
    sIsFirst = sTwoWas = two;
    return two;
}
void port_gfx_first_picture_done(void) {
#if defined(MIYOO)
    lead_again();
#endif
    sFirstUs = port_time_us() - sDrawT0;
    sIsFirst = 0;
    sDrawT0 = port_time_us();
}
/* a picture is drawn (before it waits for the screen) */
static void draw_timed(void) {
    const u32 us = port_time_us() - sDrawT0 + 600; /* and the copy */
    if (us >= 60000) return; /* (a load) */
    /* (one slow picture counts for a quarter of what it took more, a millisecond at most) */
    const int slow = sTwoSince < TWO_FRESH ? 3 : 8;
    sDrawUs = us <= sDrawUs ? sDrawUs - (sDrawUs - us) / (u32)slow : sDrawUs ? sDrawUs + ((us - sDrawUs) / 4 < 1000 ? (us - sDrawUs) / 4 : 1000) : us;
    sDrawAvg = sDrawAvg ? (u32)((int32_t)sDrawAvg + ((int32_t)us - (int32_t)sDrawAvg) / slow) : us;
}

/* ARGB8888 -> RGB565 for one contiguous row of n pixels. NEON on the device
 * (8 px/iter, no gather): the per-frame present conversion was ~2 ms scalar. */
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
static void argb_row_to_565(uint16_t *dst, const uint32_t *src, int n) {
    int x = 0;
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

/* ARGB8888 (render res) -> RGB565 staging -> screen, on a PRESENT THREAD.
 * The game thread converts the frame into a staging buffer (one generic NN
 * mapper covers all modes: CONVERT/STRETCH use the full source width, CROP a
 * centred 240/320 window) and signals; the thread copies staging to the video
 * surface and calls SDL_Flip. Whatever SDL_Flip does on this SDL (device
 * round 5: near-empty menu frames measured 22 ms of "render", i.e. the flip
 * was waiting for the panel's vsync inside the frame) now costs the game
 * thread nothing -- on a single core a blocked thread is free. The menu takes
 * the screen directly, under the same lock, once the thread is idle. */

static void blit_stage_to_screen(void) {
    if (SDL_MUSTLOCK(sScreen)) SDL_LockSurface(sScreen);
    if (sScreen->format->BitsPerPixel == 16) {
        for (int y = 0; y < SCREEN_H; y++)
            memcpy((uint8_t *)sScreen->pixels + y * sScreen->pitch, &sStage[y * SCREEN_W], SCREEN_W * 2);
    } else { /* 32bpp fallback */
        for (int y = 0; y < SCREEN_H; y++) {
            uint32_t *dst = (uint32_t *)((uint8_t *)sScreen->pixels + y * sScreen->pitch);
            const uint16_t *src = &sStage[y * SCREEN_W];
            for (int x = 0; x < SCREEN_W; x++) {
                const uint16_t p = src[x];
                dst[x] = ((uint32_t)(p & 0xF800) << 8) | ((uint32_t)(p & 0x07E0) << 5) | ((uint32_t)(p & 0x001F) << 3);
            }
        }
    }
    if (SDL_MUSTLOCK(sScreen)) SDL_UnlockSurface(sScreen);
}

#if defined(MIYOO)
extern volatile int gMiyooPresBlit; /* miyoo_worker.c */
#endif
static int present_thread(void *arg) {
    (void)arg;
    SDL_mutexP(sPresentLock);
    for (;;) {
#if defined(MIYOO)
        gMiyooWdPresent = WD_PRESENT_IDLE;
#endif
        while (!sPresentPending) SDL_CondWait(sPresentCond, sPresentLock);
#if defined(MIYOO)
        gMiyooWdPresent = WD_PRESENT_DRAW;
        if (!sWdPresent) { sWdPresent = 1; miyoo_wd_register("present"); }
        if (sPinPresent) { sPinPresent = 0; miyoo_worker_pin_self(1); } /* core 1, beside the worker: core 0 is the game's */
#endif
        sPresentPending = 0;
        sPresentBusy = 1;
#if defined(MIYOO)
        lead_take();
        const int d32 = sStage32W > 0;
        gMiyooPresBlit = 1;
        if (d32) miyoo_draw32(sStage32, sStage32W, sStage32H);
        else
#endif
        if (!sPresentDirect) blit_stage_to_screen();
#if defined(MIYOO)
        gMiyooPresBlit = 0;
#endif
        sPresentDirect = 0;
        SDL_mutexV(sPresentLock);          /* the flip may block: never hold the lock */
#if defined(MIYOO)
        lead_hold();                       /* until the picture's refresh is the next */
#endif
        const uint32_t t0 = port_time_us();
        gMiyooWdPresent = WD_PRESENT_FLIP;
        if (d32) miyoo_flip_panel();
        else miyoo_flip(sScreen); /* the 565 surface, scaled and turned onto the panel */
#if defined(MIYOO)
        lead_up();
#endif
        gPortProfFlipUs += port_time_us() - t0;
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
    uint32_t *fb = gfx_soft_get_framebuffer(&rw, &rh);
    if (!fb || rw <= 0 || rh <= 0) return;

    int win_w = rw, x0 = 0;
    if (gHandheldDisplayMode == HH_DISPLAY_CROP && SCREEN_W == 240) {
        win_w = rw * 240 / 320;
        x0 = (rw - win_w) / 2;
    }
    const uint32_t t0 = port_time_us();
    if (sPresMode < 0) { const char *e = getenv("DKR_PRES"); sPresMode = !(e && e[0] == '0'); }
    const int direct = (win_w == SCREEN_W && rh == SCREEN_H); /* 1:1 (native convert / crop@native) */
    const int surf = sPresMode && direct && sScreen->format->BitsPerPixel == 16;
#if defined(MIYOO)
    lead_ready();
#endif
    SDL_mutexP(sPresentLock);
#if defined(MIYOO)
    /* the 32-bit frame for the present thread, doubled and turned straight onto the panel */
    gMiyooWdGame = WD_PRESENT_WAIT;
    while (sPresentPending) SDL_CondWait(sPresentCond, sPresentLock); /* the last frame still unread */
    gMiyooWdGame = WD_RUN;
    lead_taken();
    lead_due();
    sStage32W = 0;
    if (direct && miyoo_can_draw32(SCREEN_W, SCREEN_H)) {
        for (int y = 0; y < SCREEN_H; y++) memcpy(&sStage32[y * SCREEN_W], fb + y * rw + x0, SCREEN_W * 4);
        sStage32W = SCREEN_W; sStage32H = SCREEN_H;
        sPresentPending = 1;
        SDL_CondBroadcast(sPresentCond);
        SDL_mutexV(sPresentLock);
        miyoo_wd_frame();
        PORT_PROF_ADD(PROF_PRES, port_time_us() - t0);
        return;
    }
#endif
    /* the staging buffer still unread; for the surface, also a flip in progress (it moves
     * sScreen->pixels to the next buffer) */
    while (sPresentPending || (surf && sPresentBusy)) SDL_CondWait(sPresentCond, sPresentLock);
    if (surf) {
        if (SDL_MUSTLOCK(sScreen)) SDL_LockSurface(sScreen);
        if (sScreen->pitch == SCREEN_W * 2 && rw == SCREEN_W && x0 == 0) {
            argb_row_to_565((uint16_t *)sScreen->pixels, fb, SCREEN_W * SCREEN_H); /* one run: rows are contiguous */
        } else {
            for (int y = 0; y < SCREEN_H; y++)
                argb_row_to_565((uint16_t *)((uint8_t *)sScreen->pixels + y * sScreen->pitch), fb + y * rw + x0, SCREEN_W);
        }
        if (SDL_MUSTLOCK(sScreen)) SDL_UnlockSurface(sScreen);
        sPresentDirect = 1;
        sPresentPending = 1;
        SDL_CondBroadcast(sPresentCond);
        SDL_mutexV(sPresentLock);
        PORT_PROF_ADD(PROF_PRES, port_time_us() - t0);
        return;
    }
    for (int y = 0; y < SCREEN_H; y++) {
        const uint32_t *src = fb + (direct ? y : y * rh / SCREEN_H) * rw + x0;
        uint16_t *dst = &sStage[y * SCREEN_W];
        if (direct) {
            argb_row_to_565(dst, src, SCREEN_W); /* NEON on device */
        } else { /* exact NN (x * win_w / 240): no 16.16 drift at panel edges */
            for (int x = 0; x < SCREEN_W; x++) {
                const uint32_t s = src[x * win_w / SCREEN_W];
                dst[x] = (uint16_t)(((s >> 8) & 0xF800) | ((s >> 5) & 0x07E0) | ((s >> 3) & 0x001F));
            }
        }
    }
    sPresentPending = 1;
    SDL_CondBroadcast(sPresentCond);
    SDL_mutexV(sPresentLock);
    PORT_PROF_ADD(PROF_PRES, port_time_us() - t0);
#if defined(MIYOO)
    miyoo_wd_frame();
#endif
}
#if defined(MIYOO)
/* the watchdog's present line (plain reads from its thread) */
int miyoo_wd_detail_present(char *buf, int n) {
    return snprintf(buf, n, "picture pending %d, present thread busy %d, 32-bit frame %dx%d", (int) sPresentPending, (int) sPresentBusy,
                    sStage32W, sStage32H);
}
#endif

/* Take the screen for direct drawing (menu): wait until the thread is idle
 * and hold the lock so it stays idle until present_release(). */
static void present_acquire(void) {
    if (!sPresentLock) return;
    SDL_mutexP(sPresentLock);
    while (sPresentPending || sPresentBusy) SDL_CondWait(sPresentCond, sPresentLock);
}
static void present_release(void) { if (sPresentLock) SDL_mutexV(sPresentLock); }

/* X50 (the OoT port, the user's EXIT GAME freeze, 2026-10-01): main.c's way out, every exit. The
 * present thread idle and held (it must not be inside SDL_Flip as SDL goes), the console unpanned,
 * SDL shut down. Without SDL_Quit, SDL 1.2's fbcon leaves the console, keyboard and video modes
 * set up, and the next SDL program (the launcher after EXIT GAME) can hang at its first flip, as
 * GoldenEye's second bench run did. Never released: the process ends right after. *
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

/* DKR_PICSUM=<file> (tests): a line for every picture, the halfway ones too: which it is and a sum of its pixels. Two builds that
 * draw the same write the same file. */
static void picsum(void) {
    static FILE *f SAVESTATE_EXCLUDE; static int init SAVESTATE_EXCLUDE; static unsigned n SAVESTATE_EXCLUDE;
    if (!init) { const char *e = getenv("DKR_PICSUM"); init = 1; if (e && e[0]) f = fopen(e, "w"); }
    if (!f) return;
    int w = 0, h = 0;
    const uint32_t *p = gfx_soft_get_framebuffer(&w, &h);
    uint64_t s = 14695981039346656037ull;
    for (int i = 0; p && i < w * h; i++) s = (s ^ (p[i] & 0xFFFFFFu)) * 1099511628211ull;
    fprintf(f, "%u %s %016llx\n", n, sIsFirst ? "half" : "own", (unsigned long long)s);
    if (!sIsFirst) n++;
    fflush(f);
}
static void gfx_sdl12_swap_buffers_begin(void) {
    draw_timed();
    picsum();
#if defined(MIYOO)
    {   /* DKR_LOADPIC (the handheld ports' round of 2026-10-10): a start that resumes the auto save loads it a few
         * frames in (savestate.c BOOT_LOAD_FRAME), and those frames -- the game's boot and title -- flashed up
         * before the race. Not shown: the panel keeps the RESUME GAME screen until the first frame after the load.
         * DKR_LOADPIC=0: as before. */
        static int sOn = -1, sHidden;
        if (sOn < 0) { const char *e = getenv("DKR_LOADPIC"); sOn = !(e && e[0] == '0'); }
        if (sOn && savestate_boot_load_pending()) { sHidden++; return; }
        if (sHidden > 0) { fprintf(stderr, "loadpic: %d frames before the resume not shown\n", sHidden); sHidden = -1; }
    }
#endif
    present();

    { /* DKR_DUMP=<dir> [DKR_DUMP_EVERY=n]: PPM dumps of the render buffer
       * (same contract as the desktop backend; drives the qemu smoke test).
       * Counts rendered frames -- dropped frames never reach the swap. */
        extern void gfx_soft_dump_ppm(const char *path);
        static const char *sDumpDir SAVESTATE_EXCLUDE; static long sEvery SAVESTATE_EXCLUDE = -1; static long sFrame SAVESTATE_EXCLUDE, sFrom SAVESTATE_EXCLUDE;
        if (sEvery < 0) {
            sDumpDir = getenv("DKR_DUMP");
            const char *e = getenv("DKR_DUMP_EVERY");
            sEvery = e ? atol(e) : 60;
            if (sEvery <= 0) sEvery = 60;
            e = getenv("DKR_DUMP_FROM");
            sFrom = e ? atol(e) : 0;
        }
        if (sDumpDir && sFrame >= sFrom && (sFrame % sEvery) == 0) {
            char path[512];
            /* (between_N: the picture before frame N, halfway from frame N-1) */
            snprintf(path, sizeof(path), "%s/%s_%06ld.ppm", sDumpDir, sIsFirst ? "between" : "frame", sFrame);
            gfx_soft_dump_ppm(path);
            /* DKR_SCREEN_DUMP=1 (with DKR_PRES=0, so the frame goes through the staging buffer; the
             * direct present writes the same pixels): also what went to the screen, at its size */
            static int sScreenDump SAVESTATE_EXCLUDE = -1;
            if (sScreenDump < 0) { const char *e = getenv("DKR_SCREEN_DUMP"); sScreenDump = e && e[0] == '1'; }
            if (sScreenDump) {
                snprintf(path, sizeof(path), "%s/%s_%06ld.ppm", sDumpDir, sIsFirst ? "screenbtw" : "screen", sFrame);
                FILE *f = fopen(path, "wb");
                if (f) {
                    present_acquire();
                    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
                    for (int y = 0; y < SCREEN_H; y++)
                        for (int x = 0; x < SCREEN_W; x++) {
                            const uint16_t c = sStage[y * SCREEN_W + x];
                            const uint8_t rgb[3] = { (uint8_t) ((c >> 8) & 0xF8), (uint8_t) ((c >> 3) & 0xFC), (uint8_t) (c << 3) };
                            fwrite(rgb, 1, 3, f);
                        }
                    present_release();
                    fclose(f);
                }
            }
        }
        if (!sIsFirst) sFrame++;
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
