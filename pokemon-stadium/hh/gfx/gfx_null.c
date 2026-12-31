/* gfx_null.c: the window manager of the headless x86 proxy (PLAT=pc): no window, no input; the renderer draws into
 * its own frame and hh_gfx.c dumps it (BK_DUMP). Same interface as gfx_sdl12.c. */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "gfx_window_manager_api.h"
#include "savestate.h" /* the test knobs below stay out of states */

static void n_init(const char *game_name, bool fs) { (void)game_name; (void)fs; }
static void n_set_keyboard_callbacks(bool (*d)(int), bool (*u)(int), void (*a)(void)) { (void)d; (void)u; (void)a; }
static void n_set_fullscreen_changed_callback(void (*cb)(bool)) { (void)cb; }
static void n_set_fullscreen(bool e) { (void)e; }
static void n_main_loop(void (*it)(void)) { it(); }
static void n_get_dimensions(uint32_t *w, uint32_t *h) { *w = 320; *h = 240; }
static void n_handle_events(void) {}
static bool n_start_frame(void) { return true; }
#include <stdio.h>
#include <stdlib.h>
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern unsigned int hh_vicount;
/* BK_DUMP=<dir>: every BK_DUMP_EVERY'th frame (default 60) from BK_DUMP_FROM, as <dir>/f<frame>_v<vi>.ppm;
 * BK_DUMP_AT=<frame>,<frame>,...: just those */
static void n_swap_begin(void)
{
    { extern void hh_gfx_vi_black_apply(void); hh_gfx_vi_black_apply(); }
#if defined(HH_BETWEEN)
    { /* PKS_POPDUMP=<dir> (tests): every picture from PKS_POPFROM on, frame_<n>.ppm, and those halfway, between_<n>.ppm; PKS_POPEVERY=<n>: of
       * every n-th frame, PKS_POPBURST=<n>: and the next ones */
        extern int hh_between_drawing; extern void gfx_soft_dump_ppm(const char *path);
        static const char *pd SAVESTATE_EXCLUDE = (const char *)1; static long pn SAVESTATE_EXCLUDE, pf SAVESTATE_EXCLUDE, pe SAVESTATE_EXCLUDE, pb SAVESTATE_EXCLUDE;
        if (pd == (const char *)1) { const char *e = getenv(HH_ENV("POPEVERY")); pd = getenv(HH_ENV("POPDUMP")); pf = getenv(HH_ENV("POPFROM")) ? atol(getenv(HH_ENV("POPFROM"))) : 0; pe = e ? atol(e) : 1; e = getenv(HH_ENV("POPBURST")); pb = e ? atol(e) : 1; }
        { /* PKS_PICSUM=<file>: as gfx_sdl12.c's */
            static FILE *sf SAVESTATE_EXCLUDE; static int init SAVESTATE_EXCLUDE; static unsigned n SAVESTATE_EXCLUDE;
            if (!init) { const char *e = getenv(HH_ENV("PICSUM")); init = 1; if (e && e[0]) sf = fopen(e, "w"); }
            if (sf) {
                int w = 0, h = 0, i; const uint32_t *p = gfx_soft_get_framebuffer(&w, &h); uint64_t s = 14695981039346656037ull, r = 0;
                for (i = 0; p && i < w * h; i++) s = (s ^ (p[i] & 0xFFFFFFu)) * 1099511628211ull;
                if (!hh_between_drawing && (n & 63) == 0) { const uint32_t *const m = (const uint32_t *)(uintptr_t)0x80000000u; r = 1; for (i = 0; i < 0x100000; i++) r = (r ^ m[i]) * 1099511628211ull; }
                if (!hh_between_drawing) n++;
                fprintf(sf, "%u %s %016llx %llx\n", hh_vicount, hh_between_drawing ? "half" : "own", (unsigned long long)s, (unsigned long long)r);
                fflush(sf);
            }
        }
        if (pd && pn >= pf && (pn - pf) % pe <= pb) { /* the frame before, too */
            char p[512]; snprintf(p, sizeof p, "%s/%s_%06ld.ppm", pd, hh_between_drawing ? "between" : "frame", pn);
            if (!hh_between_drawing || (pn - pf) % pe >= 1 || pe == 1) gfx_soft_dump_ppm(p);
        }
        if (hh_between_drawing) return;
        pn++;
    }
#endif
    static long n SAVESTATE_EXCLUDE, every SAVESTATE_EXCLUDE = -1, from SAVESTATE_EXCLUDE;
    static const char *dir SAVESTATE_EXCLUDE, *at SAVESTATE_EXCLUDE;
    char path[512];
    long f = n++;
    { static long t SAVESTATE_EXCLUDE = -2; extern int gfx_trace_frames;
      if (t == -2) t = getenv(HH_ENV("TRACE_AT")) ? atol(getenv(HH_ENV("TRACE_AT"))) : -1;
      if (t >= 0 && f + 1 == t) gfx_trace_frames = 1;
      { static long tv SAVESTATE_EXCLUDE = -2, fired SAVESTATE_EXCLUDE; /* BK_TRACE_VI=<vi>: the first frame at or after that VI */
        if (tv == -2) tv = getenv(HH_ENV("TRACE_VI")) ? atol(getenv(HH_ENV("TRACE_VI"))) : -1;
        if (tv >= 0 && !fired && (long)hh_vicount >= tv) { gfx_trace_frames = 1; fired = 1; } } }
    { /* Q64_MEMDUMP=<vi>:<file> (tests): the 4 MB of N64 RAM (host order where the port swapped data) at that VI */
        static long mv SAVESTATE_EXCLUDE = -2; static const char *mf SAVESTATE_EXCLUDE;
        if (mv == -2) { const char *e = getenv(HH_ENV("MEMDUMP")); mv = -1; if (e && strchr(e, ':')) { mv = atol(e); mf = strchr(e, ':') + 1; } }
        if (mv >= 0 && (long)hh_vicount >= mv) {
            FILE *o = fopen(mf, "wb");
            if (o) { fwrite((const void *)0x80000000u, 1, 0x400000, o); fclose(o); }
            mv = -1;
        }
    }
    { /* PKS_MEMDUMPS=<vi>,<vi>,...:<dir> (tests): the same at each VI, as <dir>/m<vi>.bin */
        static const char *ml SAVESTATE_EXCLUDE = (const char *)-1, *md SAVESTATE_EXCLUDE;
        if (ml == (const char *)-1) { ml = getenv(HH_ENV("MEMDUMPS")); md = ml ? strchr(ml, ':') : NULL; if (!md) ml = NULL; else md++; }
        while (ml && *ml != ':' && (long)hh_vicount >= atol(ml)) {
            char mp[600];
            FILE *o;
            snprintf(mp, sizeof(mp), "%s/m%06ld.bin", md, atol(ml));
            if ((o = fopen(mp, "wb")) != NULL) { fwrite((const void *)0x80000000u, 1, 0x400000, o); fclose(o); }
            while (*ml && *ml != ',' && *ml != ':') ml++;
            if (*ml == ',') ml++;
        }
    }
    if (every < 0) {
        dir = getenv(HH_ENV("DUMP"));
        at = getenv(HH_ENV("DUMP_AT"));
        every = getenv(HH_ENV("DUMP_EVERY")) ? atol(getenv(HH_ENV("DUMP_EVERY"))) : 60;
        from = getenv(HH_ENV("DUMP_FROM")) ? atol(getenv(HH_ENV("DUMP_FROM"))) : 0;
        if (every <= 0) every = 1;
    }
    { /* BK_DUMP_VI=<first>:<step>: the first frame at or after each VI target, as <dir>/vi<target>.ppm (to pair
       * with mupen64plus --testshots, which counts VIs) */
        static long vnext SAVESTATE_EXCLUDE = -2, vstep SAVESTATE_EXCLUDE;
        if (vnext == -2) {
            const char *e = getenv(HH_ENV("DUMP_VI"));
            vnext = e ? atol(e) : -1;
            vstep = (e && strchr(e, ':')) ? atol(strchr(e, ':') + 1) : 60;
        }
        if (vnext >= 0 && getenv(HH_ENV("DUMP")) && (long)hh_vicount >= vnext) {
            int w, h, i;
            uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
            FILE *o;
            snprintf(path, sizeof(path), "%s/vi%06ld.ppm", getenv(HH_ENV("DUMP")), vnext);
            while ((long)hh_vicount >= vnext) vnext += vstep;
            if (fb != NULL && (o = fopen(path, "wb")) != NULL) {
                fprintf(o, "P6\n%d %d\n255\n", w, h);
                for (i = 0; i < w * h; i++) {
                    unsigned char px[3] = { (unsigned char)(fb[i] >> 16), (unsigned char)(fb[i] >> 8), (unsigned char)fb[i] };
                    fwrite(px, 1, 3, o);
                }
                fclose(o);
            }
        }
    }
    if (dir == NULL || f < from)
        return;
    if (at != NULL) {
        char key[24];
        const char *p = at;
        int hit = 0;
        while (*p) { if (atol(p) == f) hit = 1; while (*p && *p != ',') p++; if (*p) p++; }
        (void)key;
        if (!hit) return;
    } else if ((f - from) % every != 0)
        return;
    {
        int w, h, i;
        uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
        FILE *o;
        snprintf(path, sizeof(path), "%s/f%06ld_v%06u.ppm", dir, f, hh_vicount);
        if (fb == NULL || (o = fopen(path, "wb")) == NULL) return;
        fprintf(o, "P6\n%d %d\n255\n", w, h);
        for (i = 0; i < w * h; i++) {
            unsigned char px[3] = { (unsigned char)(fb[i] >> 16), (unsigned char)(fb[i] >> 8), (unsigned char)fb[i] };
            fwrite(px, 1, 3, o);
        }
        fclose(o);
    }
}
static void n_swap_end(void) {}
void hh_even_begin(void) {} /* (gfx_sdl12.c's, the panel's refreshes) */
void hh_even_two(void) {}
static double n_get_time(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }

struct GfxWindowManagerAPI gfx_sdl = { n_init, n_set_keyboard_callbacks, n_set_fullscreen_changed_callback, n_set_fullscreen,
                                       n_main_loop, n_get_dimensions, n_handle_events, n_start_frame, n_swap_begin,
                                       n_swap_end, n_get_time };
