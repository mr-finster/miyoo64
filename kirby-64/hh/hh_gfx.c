#include <sched.h>
#include <time.h>
/* hh_gfx.c: GoldenEye's glue for the handheld kit renderer (hh/gfx/, copied from
 * the OoT port 0921936: gfx_pc.c display-list interpreter + gfx_soft.c rasterizer +
 * gfx_sdl.c desktop / gfx_sdl12.c handheld). The port.h services the kit expects, the
 * desktop proxy's keyboard, and the RSP-task hook that runs a frame's display list. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <ultra64.h>
#include "gfx/gfx_pc.h"
#include "gfx/gfx_rendering_api.h"
#include "gfx/gfx_window_manager_api.h"
#include "gfx/port.h"
#include "hh_os.h"
#include "hh_hw.h"
#include "hh_plat.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (port/kit) */
#if defined(HH_BETWEEN)
#include "gfx/hh_between.h"
#endif

extern struct GfxRenderingAPI gfx_soft_api;
extern struct GfxWindowManagerAPI gfx_sdl; /* gfx_sdl.c (desktop) or gfx_sdl12.c (handheld) */

uint32_t gPortProfFrame[PROF_COUNT];
uint32_t gPortProfLast[PROF_COUNT];
volatile uint32_t gPortProfFlipUs SAVESTATE_EXCLUDE;
/* all the time a frame's start waited for the screen to take the last one (gfx_sdl12.c gfx_miyoo_present_fence): not
 * drawing, though it falls inside the drawing's time. PERF counted it as render until 2026-12-24. */
uint32_t hh_fence_us SAVESTATE_EXCLUDE;

/* gfx_pc.c resets the projection and model-view stacks to this. */
float identity_matrix[4][4] = {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 0.0f, 0.0f, 0.0f, 1.0f },
};

static int sQuiet SAVESTATE_EXCLUDE = -1;

void port_log(const char *fmt, ...)
{
    va_list ap;
    if (sQuiet < 0)
        sQuiet = getenv(HH_ENV("QUIET")) != NULL;
    if (sQuiet)
        return;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}

void port_log_always(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}

/* ns / 1000 without the libgcc 64-bit division (__udivmoddi4, ~170 instructions on the A7; the renderer's timers call
 * this thousands of times a frame): long division in 16-bit digits, each step a 32-bit divide. Exact. */
static inline uint64_t div1000_u64(uint64_t n)
{
    uint32_t r = 0, q3, q2, q1, q0, d;
    d = (uint32_t)(n >> 48);                    q3 = d / 1000u; r = d - q3 * 1000u;
    d = r << 16 | (uint32_t)(n >> 32 & 0xFFFF); q2 = d / 1000u; r = d - q2 * 1000u;
    d = r << 16 | (uint32_t)(n >> 16 & 0xFFFF); q1 = d / 1000u; r = d - q1 * 1000u;
    d = r << 16 | (uint32_t)(n & 0xFFFF);       q0 = d / 1000u;
    return (uint64_t)q3 << 48 | (uint64_t)q2 << 32 | (uint64_t)q1 << 16 | q0;
}
uint64_t port_time_us64(void) { return div1000_u64(hh_host_ns()); }
uint32_t port_time_us(void) { return (uint32_t)port_time_us64(); }

const char *port_save_dir(void) { return hh_plat_save_dir(); }

const char *port_save_path(const char *name)
{
    static char path[640] SAVESTATE_EXCLUDE; /* host state, as hh_plat_save_dir's folder */
    snprintf(path, sizeof(path), "%s/%s", hh_plat_save_dir(), name);
    return path;
}

int port_fs_mkdir(const char *path) { return mkdir(path, 0755); }

/* A segment address the RSP table does not resolve: segment bases are 0 until the game
 * sets them, so the RSP reads it as a physical address. */
void *port_seg_to_ptr(uintptr_t addr)
{
    if (addr >= 0xA0000000u && addr < 0xC0000000u) /* KSEG1, uncached: same memory */
        return (void *)(uintptr_t)(addr - 0x20000000u);
    if (addr >= PORT_REAL_PTR_MIN)
        return (void *)addr;
    return (void *)(uintptr_t)(0x80000000u + (addr & 0x00FFFFFFu));
}

void port_gfx_overlay(void) {}

/* The keyboard and handheld keys: hh_input.c. */

/* The way out: EXIT GAME (after the kit's exit save), the menu's SDL_QUIT, a failed power-off.
 * SDL comes down first on every exit, not just the bench child's (hh_plat.c BK_EXIT_AT):
 * SDL 1.2's fbcon otherwise leaves the console, keyboard and video modes set up, and the next
 * SDL program (the launcher after EXIT GAME) can hang at its first flip, as the bench's second
 * run did (X50, the OoT port sweep-2026-10-01: OoT froze on EXIT GAME on the device).
 * From inside the menu this thread already holds the present lock: SDL 1.2 mutexes are
 * recursive. The exit line goes to console.log (stdout, hh_card.c) so the log shows we got out.
 * Before SDL: the kit's savestate_shutdown, which every other port runs after its game loop and
 * GoldenEye (which exit()s from here) never did: it marks the game loop as ended. Once only:
 * power_off_now comes back here. */
void port_request_exit(void)
{
    extern int gfx_wm_shutdown(void) __attribute__((weak)); /* gfx_sdl12.c (the device) */
    static int sExiting SAVESTATE_EXCLUDE;
    port_log_always("hh: exit after %u frames\n", hh_frames);
    if (sExiting++ == 0)
        savestate_shutdown();
    if (gfx_wm_shutdown != NULL)
        port_log_always(gfx_wm_shutdown() ? "exit: SDL shut down\n" : "exit: SDL left up (a flip still running)\n");
#if defined(TARGET_MIYOO)
    { extern void miyoo_clock_restore(void); miyoo_clock_restore(); } /* the CPU clock as found (kit miyoo_clock.c) */
#endif
    fflush(stdout);
    exit(0);
}

void hh_gfx_init(void)
{
#if defined(MP3)
    gfx_init(&gfx_sdl, &gfx_soft_api, "Mario Party 3", false);
#elif defined(MM64)
    gfx_init(&gfx_sdl, &gfx_soft_api, "Kirby 64", false);
#elif defined(DRM)
    gfx_init(&gfx_sdl, &gfx_soft_api, "Dr. Mario 64", false);
#else /* Q64 */
    gfx_init(&gfx_sdl, &gfx_soft_api, "Quest 64", false);
#endif
    { extern int gfx_soft_bilinear; const char *b = getenv(HH_ENV("BILINEAR")); if (b && b[0]) gfx_soft_bilinear = (b[0] == '1'); }
}

/* PERF: one line per 60 rendered frames (MK64/OoT format + the stage and the 3D size):
 * the frame interval the player sees, the render (interpreter + raster + present), the
 * kit's buckets, the time the pacer slept, and 3D triangles / span kilopixels per frame. */
extern s32 hh_bk_map(void);
extern uint64_t gfx_soft_span_px, gfx_soft_tris;
extern void gfx_soft_get_internal_size(int *w, int *h);
static uint32_t sPerfFrames SAVESTATE_EXCLUDE, sPerfRenderUs SAVESTATE_EXCLUDE, sPerfMaxRenderUs SAVESTATE_EXCLUDE,
    sPerfLastUs SAVESTATE_EXCLUDE, sPerfIntervalUs SAVESTATE_EXCLUDE, sPerfMaxIntervalUs SAVESTATE_EXCLUDE;
static uint32_t sPerfIntervals SAVESTATE_EXCLUDE; /* intervals summed this window: 59 in the first, 60 after (the OoT port) */
static uint32_t sPerfBuckets[PROF_COUNT] SAVESTATE_EXCLUDE;

/* The device bench's child runs (hh_bench.c): the frames from VI $BK_BENCH_FROM to the exit,
 * summed, and one BENCH line at the exit (hh_bench_report, from hh_plat.c). */
static int sBench SAVESTATE_EXCLUDE = -1;
static uint32_t sBenchFrom SAVESTATE_EXCLUDE, sBenchFrames SAVESTATE_EXCLUDE, sBenchT0 SAVESTATE_EXCLUDE, sBenchT1 SAVESTATE_EXCLUDE;
static uint64_t sBenchRender SAVESTATE_EXCLUDE, sBenchR3d SAVESTATE_EXCLUDE, sBenchR2d SAVESTATE_EXCLUDE, sBenchPres SAVESTATE_EXCLUDE;
static uint64_t sBenchPx SAVESTATE_EXCLUDE, sBenchTris SAVESTATE_EXCLUDE;

void hh_sprof_start(void);
void hh_sprof_stop(void);

extern volatile uint32_t hh_audio_underruns, hh_audio_overruns; /* hh_audio_sdl.c: running totals */
extern uint32_t hh_rsp_yields; /* hh_os.c (BK_RSPYIELD): times a graphics task handed the host back, running total */
void hh_bench_report(void)
{
    const float n = sBenchFrames > 1 ? (float)(sBenchFrames - 1) : 1.0f;
    if (sBench != 1)
        return;
    hh_sprof_stop(); /* BK_SPROF: the device profile of the window (hh_sprof.c) */
    sBenchTris += gfx_soft_tris; sBenchPx += gfx_soft_span_px; /* since the last PERF line */
    port_log_always("BENCH %s | frames %u | wall %.2f ms | render %.2f r3d %.2f r2d %.2f pres %.2f | tris %.0f kpx %.1f"
                    " | aud dry %u yield %u\n",
                    getenv(HH_ENV("BENCH_CHILD")), (unsigned)sBenchFrames, (sBenchT1 - sBenchT0) / n / 1000.0f,
                    sBenchRender / n / 1000.0f, sBenchR3d / n / 1000.0f, sBenchR2d / n / 1000.0f, sBenchPres / n / 1000.0f,
                    sBenchTris / n, sBenchPx / n / 1000.0f, (unsigned)hh_audio_underruns, (unsigned)hh_rsp_yields);
}

extern uint32_t hh_ai_drops;                                      /* hh_hw.c */
uint32_t hh_audio_fill_ms(void);
extern uint32_t hh_rsp_away_us; /* and this task's time spent so */
static uint32_t sPerfYields SAVESTATE_EXCLUDE;
#if defined(MIYOO)
static uint32_t sPerfSteps SAVESTATE_EXCLUDE; /* the window's frame steps (speedgraphframes), summed */
#endif

/* The handheld menu runs inside a frame's render (gfx_sdl12.c handle_events, from gfx_start_frame): its time, set
 * there, is left out of the render figures here (2026-10-02: the PERF line's "render max 3380" at the Dam was the
 * menu open for a volume change, not a slow frame). */
uint32_t hh_menu_us SAVESTATE_EXCLUDE;

/* HITCH: one line for a frame whose render took over 500 ms (wall, menu included), naming where the time went: the
 * menu, the kit's buckets inside the render, and the rest (the display list interpreter, texture hashing, deferred
 * resolves). gPortProfFrame's sleep bucket also holds the pacer's sleeps before this render, so it is not used. */
#define HH_HITCH_US 500000u
static void hh_hitch_line(uint32_t render_us, uint32_t menu_us)
{
    const uint32_t *b = gPortProfFrame;
    const uint32_t named = menu_us + b[PROF_R3D] + b[PROF_R2D] + b[PROF_TEX] + b[PROF_COMP] + b[PROF_CLR] + b[PROF_PRES];
    port_log_always("HITCH stage %d vi %u frame %u: render %.1f ms = menu %.1f + r3d %.1f r2d %.1f tex %.1f comp %.1f "
                    "clr %.1f pres %.1f + other %.1f | aud dry %u | audio and scheduler during it %.1f (not counted)\n",
                    (int)hh_bk_map(), hh_vicount, hh_frames, render_us / 1000.0f, menu_us / 1000.0f,
                    b[PROF_R3D] / 1000.0f, b[PROF_R2D] / 1000.0f, b[PROF_TEX] / 1000.0f, b[PROF_COMP] / 1000.0f,
                    b[PROF_CLR] / 1000.0f, b[PROF_PRES] / 1000.0f,
                    render_us > named ? (render_us - named) / 1000.0f : 0.0f, (unsigned)hh_audio_underruns,
                    hh_rsp_away_us / 1000.0f);
}

/* STALL: one line for a frame interval over 250 ms (the menu's time left out), split by where the host's time went
 * since the last frame (hh_os.c hh_acct): each game thread (thread_config.h: 3 main = the game's logic and display
 * lists, 4 audio = the mixer's command lists, 2 scheduler; other = the rest), the kernel's service (audio tasks, events), the graphics task
 * (the render), the frame hook (save states), the idle sleeps; the longest single turn of one thread (no OS call: no
 * retrace, no sound delivered in it); the process's own CPU time, page faults (card: waited for a read, the executable's code or the
 * ROM; mem: fresh memory), waits and preemptions, block reads/writes, and the ROM pages read for the first time
 * (hh_hw.c: the ROM is mapped from the card). BK_FRAMELOG=1: the same line for every frame. */
#include <sys/resource.h>
extern u32 hh_rom_cold_pages;
static uint32_t sStallAcct[HH_ACCT_N] SAVESTATE_EXCLUDE, sStallCold SAVESTATE_EXCLUDE, sStallLast SAVESTATE_EXCLUDE;
static struct rusage sStallRu SAVESTATE_EXCLUDE; /* at the last line (or the first frame) */
static int sStallRuOk SAVESTATE_EXCLUDE;
static int sFrameLog SAVESTATE_EXCLUDE = -1;
static float hh_tv_ms(const struct timeval *a, const struct timeval *b)
{
    return (float)(a->tv_sec - b->tv_sec) * 1000.0f + (float)(a->tv_usec - b->tv_usec) / 1000.0f;
}
/* For the STALL line: the system's free and available memory (kB, /proc/meminfo; the device has 64 MB and runs with
 * ~2 MB free: a reclaim, or the executable's code paged out and read back, is a wait) and the runnable tasks (/proc/loadavg's
 * 4th field: another process wanting the one core). -1 where unreadable (the desktop: whatever the host has). */
static void hh_stall_sys(long *free_kb, long *avail_kb, int *running)
{
    char line[128];
    FILE *f = fopen("/proc/meminfo", "r");
    *free_kb = *avail_kb = -1;
    *running = -1;
    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            if (strncmp(line, "MemFree:", 8) == 0)
                *free_kb = atol(line + 8);
            else if (strncmp(line, "MemAvailable:", 13) == 0)
                *avail_kb = atol(line + 13);
        }
        fclose(f);
    }
    f = fopen("/proc/loadavg", "r");
    if (f != NULL) {
        float a, b, c;
        int run = 0, tot = 0;
        if (fscanf(f, "%f %f %f %d/%d", &a, &b, &c, &run, &tot) == 5)
            *running = run;
        fclose(f);
    }
}

static void hh_stall_frame(uint32_t now, uint32_t menu, uint32_t render_us)
{
    const uint32_t iv = sStallLast ? now - sStallLast : 0;
    uint32_t d[HH_ACCT_N];
    struct rusage ru;
    int i;
    if (sFrameLog < 0)
        sFrameLog = getenv(HH_ENV("FRAMELOG")) != NULL && atoi(getenv(HH_ENV("FRAMELOG"))) > 0;
    sStallLast = now;
    for (i = 0; i < HH_ACCT_N; i++) {
        d[i] = hh_os_acct_us[i] - sStallAcct[i];
        sStallAcct[i] = hh_os_acct_us[i];
    }
    /* not a stall: an interval the kernel mostly slept through (every thread waiting on the clock: the boot's black
     * frames, the logos' pace) */
    if (((iv > menu && iv - menu >= 250000u && d[HH_ACCT_SLEEP] < (iv - menu) / 2) || sFrameLog) && sStallRuOk &&
        getrusage(RUSAGE_SELF, &ru) == 0) {
        long free_kb, avail_kb;
        int running;
        hh_stall_sys(&free_kb, &avail_kb, &running);
        /* cpu: this process's own time (user + system) in the interval: far below the interval = it waited (the
         * card, or another process had the CPU: "switches" forced = preempted, waits = blocked) */
        port_log_always("%s stage %d vi %u frame %u: %.1f ms = render %.1f menu %.1f | main %.1f audio %.1f sched %.1f "
                        "other %.1f | service %.1f draw %.1f hook %.1f sleep %.1f | longest turn %.1f (thread %d) "
                        "| cpu user %.1f sys %.1f | faults card %ld mem %ld | waits %ld preempted %ld | blocks in %ld out %ld "
                        "| rom pages %u | mem free %ld kB avail %ld kB, running %d | aud dry %u\n",
                        sFrameLog ? "FRAME" : "STALL", (int)hh_bk_map(), hh_vicount, hh_frames, iv / 1000.0f,
                        render_us / 1000.0f, menu / 1000.0f, d[3] / 1000.0f, d[4] / 1000.0f, d[2] / 1000.0f,
                        (d[0] + d[1] + d[5] + d[6] + d[7]) / 1000.0f,
                        d[HH_ACCT_SERVICE] / 1000.0f, d[HH_ACCT_DRAW] / 1000.0f, d[HH_ACCT_HOOK] / 1000.0f,
                        d[HH_ACCT_SLEEP] / 1000.0f, hh_os_slice_max_us / 1000.0f, hh_os_slice_max_id,
                        hh_tv_ms(&ru.ru_utime, &sStallRu.ru_utime), hh_tv_ms(&ru.ru_stime, &sStallRu.ru_stime),
                        ru.ru_majflt - sStallRu.ru_majflt, ru.ru_minflt - sStallRu.ru_minflt,
                        ru.ru_nvcsw - sStallRu.ru_nvcsw, ru.ru_nivcsw - sStallRu.ru_nivcsw,
                        ru.ru_inblock - sStallRu.ru_inblock, ru.ru_oublock - sStallRu.ru_oublock,
                        (unsigned)(hh_rom_cold_pages - sStallCold), free_kb, avail_kb, running,
                        (unsigned)hh_audio_underruns);
        sStallRu = ru;
    } else if (getrusage(RUSAGE_SELF, &ru) == 0) {
        sStallRu = ru; /* one syscall a frame (~2 us): the line covers exactly the long interval */
        sStallRuOk = 1;
    }
    sStallCold = hh_rom_cold_pages;
    hh_os_slice_max_us = 0;
}

static uint32_t sPerfWin SAVESTATE_EXCLUDE; /* frames per PERF line: 60 (Bench, BK_LOGVERBOSE) or 300 */

static void hh_perf_frame(uint32_t render_us)
{
    uint32_t now = port_time_us();
    int i;
    {   /* the menu's time out of the render (see hh_menu_us); a frame over 500 ms says where its time went */
        const uint32_t menu = hh_menu_us;
        hh_menu_us = 0;
        /* ALPHA10: the menu's own time (the player choosing in it) is not a hitch: the ALPHA9 device log's "HITCH
         * 1.2-1.5 s = menu 1210-1460" lines were the MENU open for a save/load. Only the rest counts now. */
        if (render_us >= HH_HITCH_US + menu)
            hh_hitch_line(render_us, menu);
        hh_stall_frame(now, menu, render_us);
        render_us = render_us > menu ? render_us - menu : 0;
    }
    if (sBench < 0) {
        sBench = getenv(HH_ENV("BENCH_CHILD")) != NULL;
        sBenchFrom = getenv(HH_ENV("BENCH_FROM")) ? (uint32_t)atoi(getenv(HH_ENV("BENCH_FROM"))) : 0;
    }
    if (sBench && hh_vicount >= sBenchFrom) {
        if (sBenchFrames++ == 0) {
            sBenchT0 = now; /* the window opens at this frame's end: the next frames are counted */
            hh_sprof_start();
            gfx_soft_tris = gfx_soft_span_px = 0;
        } else {
            sBenchRender += render_us;
            sBenchR3d += gPortProfFrame[PROF_R3D];
            sBenchR2d += gPortProfFrame[PROF_R2D];
            sBenchPres += gPortProfFrame[PROF_PRES];
        }
        sBenchT1 = now;
    }
#if defined(Q64)
    { /* Q64_KPXLOG=1 (tests): one line per frame with its triangles and filled pixels, the device's draw-time measure
       * (~8.3 + 0.099 ms per kpx on the Mini), for short peaks a PERF window's average hides (spell effects) */
        static int on SAVESTATE_EXCLUDE = -1; static uint64_t lpx SAVESTATE_EXCLUDE, ltr SAVESTATE_EXCLUDE;
        if (on < 0) on = getenv(HH_ENV("KPXLOG")) != NULL;
        if (on) {
            if (gfx_soft_span_px < lpx || gfx_soft_tris < ltr) lpx = ltr = 0; /* a PERF line reset the counters */
            port_log_always("KPX vi %u tris %u kpx %.1f\n", hh_vicount, (unsigned)(gfx_soft_tris - ltr), (gfx_soft_span_px - lpx) / 1000.0f);
            lpx = gfx_soft_span_px; ltr = gfx_soft_tris;
        }
    }
#endif
    if (sPerfLastUs != 0) {
        uint32_t iv = now - sPerfLastUs;
        sPerfIntervalUs += iv;
        sPerfIntervals++;
        if (iv > sPerfMaxIntervalUs)
            sPerfMaxIntervalUs = iv;
    }
    sPerfLastUs = now;
#if defined(MIYOO)
    { sPerfSteps += 1; }
#endif
    sPerfRenderUs += render_us;
    if (render_us > sPerfMaxRenderUs)
        sPerfMaxRenderUs = render_us;
    for (i = 0; i < PROF_COUNT; i++) {
        sPerfBuckets[i] += gPortProfFrame[i];
        gPortProfLast[i] = gPortProfFrame[i];
        gPortProfFrame[i] = 0;
    }
    /* Normal play writes one PERF line per 300 frames (~10 s) instead of per 60; a Bench child and
     * BK_LOGVERBOSE=1 (debug.cfg: logverbose=1) keep the 60-frame window. */
    if (sPerfWin == 0) sPerfWin = (sBench || getenv(HH_ENV("LOGVERBOSE")) != NULL) ? 60 : 300;
#if defined(K64)
    { /* a line at least every 5 s, however few pictures were drawn in them */
        static uint32_t t0 SAVESTATE_EXCLUDE;
        if (sPerfFrames == 0) { t0 = now; if (!sBench && sPerfWin != 60) sPerfWin = 300; }
        else if (!sBench && now - t0 >= 5000000u) sPerfWin = sPerfFrames + 1;
    }
#endif
    if (++sPerfFrames == sPerfWin) {
        const float n = (float)sPerfWin, iv = sPerfIntervals ? sPerfIntervalUs / (float)sPerfIntervals / 1000.0f : 0.0f;
        int w = 0, h = 0;
        gfx_soft_get_internal_size(&w, &h);
#if defined(MIYOO)
        /* the second core (gfx_soft.c SplitJob), a frame: triangles split, jobs handed over, waits that slept */
        extern void miyoo_worker_stats(unsigned *jobs, unsigned *sleeps, unsigned long long *spins);
        extern int miyoo_worker_ready(void);
        extern unsigned gfx_soft_split_tris, gfx_soft_batch_splits;
        extern uint32_t gfx_soft_split_wpx;
        unsigned wk_jobs = 0, wk_sleeps = 0;
        miyoo_worker_stats(&wk_jobs, &wk_sleeps, NULL);
        const float wk_split = (float)gfx_soft_split_tris, wk_kpx = (float)gfx_soft_split_wpx / 1000.0f;
        const float wk_batch = (float)gfx_soft_batch_splits;
        gfx_soft_split_tris = 0;
        gfx_soft_batch_splits = 0;
        gfx_soft_split_wpx = 0;
        /* the clock as the PLL says now, the pacing, and the frame outside the render: the audio tasks */
        extern int miyoo_clock_mhz(void), hh_uncap(void), hh_minstep(void);
        /* the minimum frame step in force here (hh_plat.c: minstep=1 in the missions, 2 on the title stage) and
         * the mean step of the window's frames (retraces a frame: 2.00 under the cap, 1.00 to 2.00 with minstep 1) */
        const int ms_now = 1;
        port_log_always("PERF stage %d 3d %dx%d | fps %.1f iv %.1f max %.1f | render %.1f max %.1f | r3d %.1f r2d %.1f "
                        "tex %.1f clr %.1f pres %.1f gfx %.1f | sleep %.1f | tris %u kpx %.1f | aud dry %u over %u drop %u fill %u yield %u"
                        " | wk %s batch %.1f split %.1f kpx %.1f jobs %.1f sleeps %.2f | cpu %d MHz uncap %s aud %.1f"
                        " | minstep %d step %.2f\n",
                        (int)hh_bk_map(), w, h, iv > 0.0f ? 1000.0f / iv : 0.0f, iv, sPerfMaxIntervalUs / 1000.0f,
                        sPerfRenderUs / n / 1000.0f, sPerfMaxRenderUs / 1000.0f, sPerfBuckets[PROF_R3D] / n / 1000.0f,
                        sPerfBuckets[PROF_R2D] / n / 1000.0f, sPerfBuckets[PROF_TEX] / n / 1000.0f,
                        sPerfBuckets[PROF_CLR] / n / 1000.0f, sPerfBuckets[PROF_PRES] / n / 1000.0f,
                        sPerfBuckets[PROF_GFX] / n / 1000.0f, sPerfBuckets[PROF_SLEEP] / n / 1000.0f,
                        (unsigned)(gfx_soft_tris / sPerfWin), (float)gfx_soft_span_px / n / 1000.0f,
                        (unsigned)hh_audio_underruns, (unsigned)hh_audio_overruns, (unsigned)hh_ai_drops,
                        (unsigned)hh_audio_fill_ms(), (unsigned)(hh_rsp_yields - sPerfYields),
                        miyoo_worker_ready() ? "on" : "off", wk_batch / n, wk_split / n, wk_kpx / n, wk_jobs / n, wk_sleeps / n,
                        miyoo_clock_mhz(), hh_uncap() ? "on" : "off", sPerfBuckets[PROF_AUDIO] / n / 1000.0f,
                        ms_now, sPerfSteps / n);
#else
        port_log_always("PERF stage %d 3d %dx%d | fps %.1f iv %.1f max %.1f | render %.1f max %.1f | r3d %.1f r2d %.1f "
                        "tex %.1f clr %.1f pres %.1f gfx %.1f | sleep %.1f | tris %u kpx %.1f | aud dry %u over %u drop %u fill %u yield %u\n",
                        (int)hh_bk_map(), w, h, iv > 0.0f ? 1000.0f / iv : 0.0f, iv, sPerfMaxIntervalUs / 1000.0f,
                        sPerfRenderUs / n / 1000.0f, sPerfMaxRenderUs / 1000.0f, sPerfBuckets[PROF_R3D] / n / 1000.0f,
                        sPerfBuckets[PROF_R2D] / n / 1000.0f, sPerfBuckets[PROF_TEX] / n / 1000.0f,
                        sPerfBuckets[PROF_CLR] / n / 1000.0f, sPerfBuckets[PROF_PRES] / n / 1000.0f,
                        sPerfBuckets[PROF_GFX] / n / 1000.0f, sPerfBuckets[PROF_SLEEP] / n / 1000.0f,
                        (unsigned)(gfx_soft_tris / sPerfWin), (float)gfx_soft_span_px / n / 1000.0f,
                        (unsigned)hh_audio_underruns, (unsigned)hh_audio_overruns, (unsigned)hh_ai_drops,
                        (unsigned)hh_audio_fill_ms(), (unsigned)(hh_rsp_yields - sPerfYields));
#endif
#if defined(MIYOO)
        { extern void hh_audio_snd_line(void); hh_audio_snd_line(); }
#endif
#if defined(K64)
        { extern void k64_perf(void); k64_perf(); }
#endif
        sPerfYields = hh_rsp_yields;
#if defined(MIYOO)
        sPerfSteps = 0;
#endif
        if (sBench && sBenchFrames > 1) { sBenchTris += gfx_soft_tris; sBenchPx += gfx_soft_span_px; }
        { extern void gfx_soft_census_report(void); gfx_soft_census_report(); }
#if defined(MIYOO) && defined(HH_EVEN)
        { /* how many refreshes of the panel the pictures stayed up (gfx/hh_even.h) */
            extern unsigned hh_shown[4];
            if (hh_shown[0] + hh_shown[1] + hh_shown[2] + hh_shown[3])
                port_log_always("SHOWN refreshes 1: %u, 2: %u, 3: %u, more: %u\n", hh_shown[0], hh_shown[1], hh_shown[2], hh_shown[3]);
            memset(hh_shown, 0, sizeof hh_shown);
        }
#if defined(MP3) || defined(Q64) || defined(MM64)
        { /* the picture queue (gfx_soft.c <GAME>_PQ), a frame: drawn, batches, the game thread's time after its own rows (with what
           * it got of the other's), the second core's time without a batch, the times it took more rows, the times one gave the
           * other rows at the end; the rows left to the game thread */
            extern unsigned gfx_soft_pq_idle, gfx_soft_pq_n, gfx_soft_pq_wait, gfx_soft_pq_starve, gfx_soft_pq_strip, gfx_soft_pq_row, gfx_soft_pq_cmds, gfx_soft_pq_gave;
            if (gfx_soft_pq_n)
                port_log_always("QUEUE %.2f batches %.0f wait %.2f (idle %.2f) ms starve %.2f ms took %.1f gave %.1f rows %u\n", gfx_soft_pq_n / n, gfx_soft_pq_cmds / n,
                                gfx_soft_pq_wait / n / 1000.0f, gfx_soft_pq_idle / n / 1000.0f, gfx_soft_pq_starve / n / 1000.0f, gfx_soft_pq_strip / n, gfx_soft_pq_gave / n, gfx_soft_pq_row / gfx_soft_pq_n);
            gfx_soft_pq_idle = gfx_soft_pq_n = gfx_soft_pq_wait = gfx_soft_pq_starve = gfx_soft_pq_strip = gfx_soft_pq_gave = gfx_soft_pq_row = gfx_soft_pq_cmds = 0;
        }
#endif
#endif
        gfx_soft_tris = gfx_soft_span_px = 0;
        sPerfFrames = sPerfRenderUs = sPerfMaxRenderUs = sPerfIntervalUs = sPerfMaxIntervalUs = sPerfIntervals = 0;
        for (i = 0; i < PROF_COUNT; i++)
            sPerfBuckets[i] = 0;
    }
}

/* Between the render and the present: the picture back into the N64 frame buffers, as RGBA16 in the N64's byte
 * order -- the game copies a frame buffer into textures (the jigsaw transitions, the pause and game-over
 * backgrounds) and draws into one with the CPU (framebufferdraw.c: the GAME OVER letters). Both buffers get it: the
 * game copies whichever it last displayed. Then the CPU pictures the game draws onto the displayed buffer
 * (hh_fb_post, set by code_5C240.c each frame it draws them) are drawn onto it again and the buffer shown.
 * BK_FBWRITE=0: off. */
void (*hh_fb_post)(s32 fb) = NULL;
static int hh_frame_black; /* osViBlack's state when the game submitted this frame (hh_gfx_run_task) */
/* At the present (the backends' swap_buffers_begin, before the picture is shown or dumped): a frame the game drew
 * under osViBlack(1) (the jigsaw fade-in, gctransition.c) shows black, as the N64's VI does; the port showed it (the
 * title flashed whole for a frame before its pieces flew in). The N64 buffer still gets the picture afterwards
 * (hh_gfx_before_swap): the fade-in copies it. BK_VIBLACK=0: off. */
static int sBlackDone;
void hh_gfx_before_swap(void);
int hh_gfx_vi_black_on(void) { return hh_frame_black; }
void hh_gfx_vi_black_apply(void)
{
    extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
    static int vb = -1;
    int w, h, i;
    uint32_t *fb;
    if (vb < 0) { const char *e = getenv(HH_ENV("VIBLACK")); vb = !(e && e[0] == '0'); }
    if (!vb || !hh_frame_black || (fb = gfx_soft_get_framebuffer(&w, &h)) == NULL)
        return;
    hh_gfx_before_swap(); /* the picture into the N64 buffer first, then the screen black */
    sBlackDone = 1;
    for (i = 0; i < w * h; i++)
        fb[i] = 0xFF000000u;
}
/* The buffer the frame's colour image named (gfx_dp_set_color_image), -1 if none. Only that buffer gets the picture,
 * as on the N64: the jigsaw's fade-in copies the displayed buffer (model_copyFramebufferToTextures) the frame after
 * one drawn black, and with both buffers written the copy got the black frame instead of the new scene (pieces
 * flew in black). BK_FBBOTH=1: both, as before. */
int hh_gfx_cimg_fb = -1;
unsigned int hh_fb_post_frame;
void hh_gfx_before_swap(void)
{
    /* the picture is already in the game's colour image (gfx_pc.c gfx_run, HH_XRAM) */
    sBlackDone = 0;
}

#if defined(K64)
/* K64_DRAWMS=<ms>[:<ms>...]@<from vi>,... (tests): each drawing takes at least so long, the times in turn, another list from another
 * retrace on. Waited for where the finished picture is handed to the panel (gfx_null.c), as on a slower machine. */
static uint32_t sDrawT0 SAVESTATE_EXCLUDE;
void k64_drawms_wait(void)
{
    static const char *e SAVESTATE_EXCLUDE = (const char *)1;
    static unsigned n SAVESTATE_EXCLUDE;
    extern unsigned int hh_vicount;
    const char *p, *q, *best = NULL;
    unsigned cnt = 1, k;
    uint32_t want;
    if (e == (const char *)1) e = getenv(HH_ENV("DRAWMS"));
    for (p = e; p; ) { const char *a = strchr(p, '@'); if (a && atol(a + 1) <= (long)hh_vicount) best = p; p = strchr(p, ','); if (p) p++; }
    if (!best) return;
    for (q = best; *q && *q != '@'; q++) cnt += *q == ':';
    for (q = best, k = n++ % cnt; k; k--) q = strchr(q, ':') + 1;
    want = (uint32_t)(atof(q) * 1000.0);
    while (port_time_us() - sDrawT0 < want) { struct timespec ts = { 0, 500000L }; nanosleep(&ts, NULL); }
}
#endif
#if defined(K64)
static void draw_picture(Gfx *dl, uint32_t t0)
{ /* K64_NODRAW=<ms>[:<ms>...] (tests): nothing is drawn, each picture takes so long, the times in turn, and goes to the
   * screen: under qemu, too slow to draw in time, the Mini's own frame timing */
    extern uint32_t hh_rsp_poll(void);
    static const char *no SAVESTATE_EXCLUDE = (const char *)1; static unsigned nn SAVESTATE_EXCLUDE;
    if (no == (const char *)1) no = getenv(HH_ENV("NODRAW"));
    gfx_start_frame();
    extern double hh_os_real_retraces(void);
    if (no) {
        unsigned cnt = 1, k; const char *q; uint32_t want, s0 = t0;
        for (q = no; *q; q++) cnt += *q == ':';
        for (q = no, k = nn++ % cnt; k; k--) q = strchr(q, ':') + 1;
        want = (uint32_t)(atof(q) * 1000.0);
        while (hh_os_real_retraces() >= 0 && port_time_us() - s0 < want) { sched_yield(); s0 += hh_rsp_poll(); } /* (a sleep ends on the Mini's 10 ms) */
        gfx_sdl.swap_buffers_begin();
    } else gfx_run(dl);
    gfx_end_frame();
}
#else
static void draw_picture(Gfx *dl, uint32_t t0) { (void)t0; gfx_start_frame(); gfx_run(dl); gfx_end_frame(); }
#endif

#if defined(HH_BETWEEN)
/* The picture halfway between the last frame and this one, if there is to be one (hh_between.h). The game's hooks say when the
 * frame is due and how long it has (hh_between_due: 0, no such picture: a scene at 60 a second, a black screen). */
extern void gfx_soft_between(int step);
static uint32_t sFirstFence SAVESTATE_EXCLUDE; /* waits for the panel during that picture */
static int hh_between_first(Gfx *dl)
{
    extern int hh_between_due(long *since_us, long *period_us);
#if defined(K64)
    extern int gfx_ucode_s2d;
    const int s2d = gfx_ucode_s2d;
#else
    const int s2d = 0;
#endif
    long since, period;
    uint32_t t0, fence;
    sFirstFence = 0;
    if (!hh_between_wanted()) return 0;
    if (!hh_between_due(&since, &period)) { hh_between_start(1); hh_between_reset(); return 0; }
    if (since >= 0 && hh_between_held()) { hh_between_reset(); hh_between_go(since, period); return 0; }
    t0 = port_time_us();
    if (!hh_between_frame(dl, s2d)) { hh_between_none(); return 0; }
    t0 = port_time_us() - t0; hh_between_read(t0);
    if (!hh_between_go(since < 0 ? since : since + (long)t0, period)) return 0;
    t0 = port_time_us(); fence = hh_fence_us;
#if defined(K64)
    sDrawT0 = t0;
#endif
    gfx_between_keep(0);
    gfx_soft_between(1);
    hh_between_begin();
    draw_picture(dl, t0);
    hh_between_end();
    gfx_soft_between(2);
    gfx_between_keep(1);
    sFirstFence = hh_fence_us - fence;
    hh_between_drawn(port_time_us() - t0 - sFirstFence, 1);
    return 1;
}
#endif

/* One gfx task = one frame's display list (rspGfxTaskStart: data_ptr = the first Gfx,
 * a KSEG0 pointer). */
void hh_gfx_run_task(OSTask *task)
{
    Gfx *dl = (Gfx *)task->t.data_ptr;
    uint32_t t0;
    if (dl == NULL)
        return;
#if defined(MP3) || defined(K64)
#if defined(K64)
    { extern void gfx_ucode_set(uint32_t); gfx_ucode_set((uint32_t)(uintptr_t)task->t.ucode); }
#endif
    { /* <GAME>_GBILOG=1 (tests): each microcode a task names, once */
        static int on = -1;
        static uint32_t seen[8];
        int i;
        if (on < 0) { const char *e = getenv(HH_ENV("GBILOG")); on = e ? atoi(e) : 0; }
        if (on >= 2) { extern unsigned int hh_vicount; port_log("GBI: vi %u task ucode %08X dl %08X\n", hh_vicount, (unsigned)(uintptr_t)task->t.ucode, (unsigned)(uintptr_t)dl); }
        for (i = 0; on && i < 8; i++) {
            if (seen[i] == (uint32_t)(uintptr_t)task->t.ucode) break;
            if (seen[i] == 0) { seen[i] = (uint32_t)(uintptr_t)task->t.ucode; port_log("GBI: task microcode %08X data %08X\n", seen[i], (unsigned)(uintptr_t)task->t.ucode_data); break; }
        }
    }
#if defined(K64)
    { /* K64_SLOWGFX=<ms> (tests): every frame's drawing takes at least so long, to see what a slow machine does to the game */
        extern unsigned long long hh_host_ns(void);
        static int slow SAVESTATE_EXCLUDE = -1;
        if (slow < 0) { const char *e = getenv(HH_ENV("SLOWGFX")); slow = e ? atoi(e) : 0; }
        if (slow > 0) { const unsigned long long t0 = hh_host_ns(); while (hh_host_ns() - t0 < slow * 1000000ull) {} }
    }
#endif
    { /* MP3_SKIPGFX_UNTIL=<vi> (tests): no drawing before that retrace (the game runs on; a slow host such as qemu-arm
       * gets to a late scene quickly for MP3_REPLAY's timings there) */
        static long until SAVESTATE_EXCLUDE = -2;
        extern unsigned int hh_vicount;
        if (until == -2) until = getenv(HH_ENV("SKIPGFX_UNTIL")) ? atol(getenv(HH_ENV("SKIPGFX_UNTIL"))) : -1;
        if (until > 0 && (long)hh_vicount < until)
            return;
    }
#endif
#if defined(K64)
    { extern int k64_skip_picture(unsigned dl); if (k64_skip_picture((unsigned)(uintptr_t)dl)) return; }
#endif
    { extern int hh_vi_black_game; hh_frame_black = hh_vi_black_game; }
#if defined(MP3)
    { /* which of the game's microcodes: the name string in the task's data */
        extern int gfx_ucode_rej, gfx_ucode_near, gfx_ucode_line;
        const char *d = (const char *)(uintptr_t)task->t.ucode_data;
        int i;
        static const char *last SAVESTATE_EXCLUDE; static int kind SAVESTATE_EXCLUDE;
        if (d != last) {
            for (last = d, kind = 0, i = 0; d && i < 0x400 && !kind; i++)
                if (d[i ^ 3] == 'F' && d[(i + 1) ^ 3] == '3' && d[(i + 2) ^ 3] == 'D' && (d[(i + 5) ^ 3] == ' ' || d[(i + 5) ^ 3] == '.'))
                    kind = d[(i + 5) ^ 3] == ' ' ? 1 : d[(i + 6) ^ 3] == 'R' ? 3 : 2; /* F3DEX, F3DLX.Rej, F3DEX.NoN */
                else if (d[i ^ 3] == 'L' && d[(i + 1) ^ 3] == '3' && d[(i + 2) ^ 3] == 'D' && d[(i + 3) ^ 3] == 'E')
                    kind = 4; /* L3DEX */
        }
        gfx_ucode_line = kind == 4;
        gfx_ucode_near = kind == 1;
        gfx_ucode_rej = kind == 3;
    }
#endif
#if defined(HH_BETWEEN)
    const int two = hh_between_first(dl);
#endif
    t0 = port_time_us();
#if defined(K64)
    sDrawT0 = t0;
#endif
    draw_picture(dl, t0);
#if defined(HH_BETWEEN)
    if (two) gfx_soft_between(0);
#endif
    {   /* Q64_GFXDELAY=<ms> (tests only, off): every frame's draw takes at least this long, as on the Mini's
         * slower scenes (25-40 ms), so a fast host reproduces the device's retrace/audio interleave */
        static int ms SAVESTATE_EXCLUDE = -1;
        static long from SAVESTATE_EXCLUDE = -1; /* Q64_GFXDELAY_FROM=<vi>: only from that retrace (menus walked at speed) */
        extern unsigned int hh_vicount;
        if (ms < 0) { const char *e = getenv(HH_ENV("GFXDELAY")), *f = getenv(HH_ENV("GFXDELAY_FROM")); ms = e ? atoi(e) : 0; from = f ? atol(f) : 0; }
        if (ms > 0 && (long)hh_vicount >= from) {
            const uint32_t want = (uint32_t)ms * 1000u;
            uint32_t el;
            extern uint32_t hh_rsp_poll(void);
            while ((el = port_time_us() - t0) < want) {
                struct timespec ts = { 0, 1000000L }; /* 1 ms steps, polled as the renderer polls */
                nanosleep(&ts, NULL);
                t0 += hh_rsp_poll();
            }
        }
    }
    {   /* BK_RSPYIELD (hh_os.c): the time the kernel ran the audio and the scheduler during this task is not render */
        extern uint32_t hh_rsp_away_us;
        static uint32_t fence0 SAVESTATE_EXCLUDE;
#if defined(HH_BETWEEN)
        fence0 += sFirstFence; /* (that one's time is not this one's) */
#endif
        const uint32_t held = hh_fence_us - fence0, full = port_time_us() - t0, all = full > held ? full - held : 0;
        fence0 = hh_fence_us;
        PORT_PROF_ADD(PROF_PRES, held);
#if defined(K64)
        { extern void k64_picture_drawn(uint32_t us); k64_picture_drawn(all); }
#endif
#if defined(HH_BETWEEN)
        if (hh_between_wanted()) hh_between_drawn(all, 0);
#endif
        hh_perf_frame(all > hh_rsp_away_us ? all - hh_rsp_away_us : 0);
#if defined(MP3)
        { extern uint64_t hh_render_us_total; hh_render_us_total += all > hh_rsp_away_us ? all - hh_rsp_away_us : 0; }
#endif
    }
#if defined(MP3) || defined(MM64) || defined(DRM)
    { /* BK_REPLAY=<vi>:<n>[:<frames>] (a microbenchmark, tests): from the first frame at or after VI <vi>, <frames>
       * frames (default 1) each drawn again <n> times right away -- the game waits, its display list and memory
       * unchanged -- each draw timed; the best and median per frame, the sum of the frames' best, and a hash of
       * each frame's last picture (the output check between builds) go to stdout, then the program exits. */
        static long at = -2, reps, nfr, done; static double sumbest; static uint32_t hall;
        if (at == -2) { const char *e = getenv(HH_ENV("REPLAY")); at = -1;
            if (e) { char *q; at = strtol(e, &q, 10); reps = *q == ':' ? strtol(q + 1, &q, 10) : 20; nfr = *q == ':' ? strtol(q + 1, &q, 10) : 1; } }
        extern unsigned int hh_vicount;
        if (at >= 0 && (long)hh_vicount >= at) {
#else /* Q64 */
    { /* BK_REPLAY=<vi>:<n>[:<frames>] (a microbenchmark, tests): from the first frame at or after VI <vi>, <frames>
       * frames (default 1) each drawn again <n> times right away -- the game waits, its display list and memory
       * unchanged -- each draw timed; the best and median per frame, the sum of the frames' best, and a hash of
       * each frame's last picture (the output check between builds) go to stdout, then the program exits. */
        static long at SAVESTATE_EXCLUDE = -2, reps SAVESTATE_EXCLUDE, nfr SAVESTATE_EXCLUDE, done SAVESTATE_EXCLUDE;
        static double sumbest SAVESTATE_EXCLUDE; static uint32_t hall SAVESTATE_EXCLUDE; /* a state load keeps the knob */
        if (at == -2) { const char *e = getenv(HH_ENV("REPLAY")); at = -1;
            if (e) { char *q; at = strtol(e, &q, 10); reps = *q == ':' ? strtol(q + 1, &q, 10) : 20; nfr = *q == ':' ? strtol(q + 1, &q, 10) : 1; } }
        extern unsigned int hh_vicount;
        if (at >= 0 && (long)hh_vicount >= at) {
#endif
            extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
            static uint32_t tt[1024]; int w, h, i, j; uint32_t hs = 2166136261u, *fb;
            if (reps > 1024) reps = 1024;
            { extern void hh_sprof_start(void); if (done == 0) hh_sprof_start(); }
            extern uint32_t gfx_soft_t_wait, gfx_soft_t_shared, gfx_soft_t_solo, gfx_soft_n_solo; extern unsigned gfx_soft_pend_draws, gfx_soft_pend_batches;
            gfx_soft_t_wait = gfx_soft_t_shared = gfx_soft_t_solo = gfx_soft_n_solo = 0; gfx_soft_pend_draws = gfx_soft_pend_batches = 0;
            for (i = 0; i < reps; i++) {
#if defined(Q64)
                /* Q64_REPLAYCPU=1: this thread's CPU time, not the wall clock (a shared host under qemu-arm: the time
                 * the thread waits for a host core is not counted; with Q64_THREADS=1 the whole draw is this thread) */
                static int cpu SAVESTATE_EXCLUDE = -1;
                struct timespec c0, c1;
                if (cpu < 0) cpu = getenv(HH_ENV("REPLAYCPU")) != NULL;
#endif
                const uint32_t a = port_time_us();
#if defined(Q64)
                if (cpu) clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
#endif
                { extern int gfx_soft_holdlog; gfx_soft_holdlog = getenv(HH_ENV("HOLDLOG")) && done == 0 && i == reps - 1; }
                gfx_start_frame(); gfx_run(dl); gfx_end_frame();
                tt[i] = port_time_us() - a;
#if defined(Q64)
                if (cpu) {
                    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
                    tt[i] = (uint32_t)((c1.tv_sec - c0.tv_sec) * 1000000 + (c1.tv_nsec - c0.tv_nsec) / 1000);
                }
#endif
                { extern int gfx_soft_holdlog; gfx_soft_holdlog = 0; }
            }
            for (i = 1; i < reps; i++) for (j = i; j > 0 && tt[j - 1] > tt[j]; j--) { uint32_t x = tt[j]; tt[j] = tt[j - 1]; tt[j - 1] = x; }
            fb = gfx_soft_get_framebuffer(&w, &h);
            if (fb) for (i = 0; i < w * h; i++) hs = (hs ^ fb[i]) * 16777619u;
            sumbest += tt[0] / 1000.0; hall = (hall ^ hs) * 16777619u;
            printf("REPLAY split frame %ld: per draw wait %.3f shared %.3f solo %.3f ms, solo tris %u, held draws %u in %u batches\n", done, gfx_soft_t_wait / 1000.0 / reps, gfx_soft_t_shared / 1000.0 / reps, gfx_soft_t_solo / 1000.0 / reps, gfx_soft_n_solo / (unsigned)reps, gfx_soft_pend_draws / (unsigned)reps, gfx_soft_pend_batches / (unsigned)reps);
            { extern const char *gfx_soft_flush_fn[16]; extern unsigned gfx_soft_flush_cnt[16]; for (int q = 0; q < 16 && gfx_soft_flush_fn[q]; q++) printf("  flush by %s %u\n", gfx_soft_flush_fn[q], gfx_soft_flush_cnt[q] / (unsigned)reps); }
            printf("REPLAY frame %ld vi %u: best %.3f ms median %.3f ms of %ld, picture %08x\n", done, hh_vicount, tt[0] / 1000.0, tt[reps / 2] / 1000.0, reps, (unsigned)hs);
            if (done + 1 >= nfr) { extern void hh_sprof_stop(void); hh_sprof_stop(); }
            if (++done >= nfr) { printf("REPLAY total best %.3f ms over %ld frames, pictures %08x\n", sumbest, nfr, (unsigned)hall); fflush(stdout); exit(0); }
            fflush(stdout);
        }
    }
}
