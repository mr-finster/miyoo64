/* hh_racer.c: what the shared runtime asks of the game (Star Wars Episode I: Racer): no static texture region (every
 * texture is in N64 RAM), the stage number for the log lines, and test switches. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "recomp.h"
#include "hh_xram.h"
#include "savestate.h"
#include "handheld_menu.h" /* handheld_menu_notify */
#if defined(HH_BETWEEN)
#include "gfx/hh_between.h"
#endif

const char *hh_plat_save_dir(void);

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

/* the "stage" in the PERF, STALL and HITCH lines: in a race the circuit (1 to 4) and the track on it (1 to 7), as 23; else 0.
 * A race: the first camera ('cMan' 0x800A2120, +0xF4) follows a pod ('Test'). */
int32_t hh_bk_map(void)
{
    const uint32_t cam = hh_rd32(0x800A2130u);
    uint32_t pod = 0;
    if (cam - 0x80100000u < 0x300000u && (cam & 3) == 0) pod = hh_rd32(cam + 0xF4);
    if (!(pod - 0x80100000u < 0x300000u && (pod & 3) == 0) || hh_rd32(pod) != 0x54657374u) return 0;
    return (int32_t)((hh_rd8(0x800D73E5u) + 1) * 10 + hh_rd32(0x8011A270u) + 1);
}
void hh_heap_check(void) {}

/* a test switch read once per name (cached by the literal's address) */
int hh_dbg_env(const char *name)
{
    static const char *names[16];
    static signed char vals[16];
    int i;
    for (i = 0; i < 16 && names[i]; i++)
        if (names[i] == name) return vals[i];
    {
        const char *e = getenv(name);
        int v = e && e[0] && e[0] != '0';
        if (i < 16) { names[i] = name; vals[i] = (signed char)v; }
        return v;
    }
}

/* every retrace (hh_hw.c): the test switches */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    static const char *poke SAVESTATE_EXCLUDE = (const char *)-1;
    if (poke == (const char *)-1)
        poke = getenv(HH_ENV("POKE")); /* RACER_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
    while (poke != NULL && *poke) {
        char *end;
        unsigned long v = strtoul(poke, &end, 10);
        uint32_t a, bits;
        if (*end != ':' || v > vicount)
            break;
        a = (uint32_t)strtoul(end + 1, &end, 16);
        {
            const char op = *end;
            bits = op == '|' || op == '=' ? (uint32_t)strtoul(end + 1, &end, 16) : 0;
            hh_wr32(a, op == '=' ? bits : hh_rd32(a) | bits);
            printf("poke vi %u: %08X %c= %08X\n", vicount, (unsigned)a, op == '=' ? ' ' : '|', (unsigned)bits);
        }
        poke = *end == ',' ? end + 1 : NULL;
    }
    if (nw < 0) { /* RACER_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
        const char *e = getenv(HH_ENV("WATCH"));
        nw = 0;
        while (e && *e && nw < 8) {
            char *end;
            wa[nw++] = (uint32_t)strtoul(e, &end, 16);
            e = *end == ',' ? end + 1 : end;
            if (end == e && *e != 0) break;
        }
    }
    if (nw > 0) {
        int i;
        printf("watch vi %u:", vicount);
        for (i = 0; i < nw; i++)
            printf(" %08X", (unsigned)hh_rd32(wa[i]));
        printf("\n");
    }
    {
        /* RACER_RAMDUMP=<vi>:<file>,...: the 8 MB of N64 RAM in the N64's byte order at that retrace (tests) */
        static const char *md SAVESTATE_EXCLUDE = (const char *)-1;
        if (md == (const char *)-1)
            md = getenv(HH_ENV("RAMDUMP"));
        while (md != NULL && *md) {
            char *end, path[256];
            unsigned long v = strtoul(md, &end, 10);
            size_t n = 0;
            FILE *f;
            if (*end != ':' || v > vicount)
                break;
            md = end + 1;
            while (*md && *md != ',' && n + 1 < sizeof(path))
                path[n++] = *md++;
            path[n] = 0;
            if (*md == ',')
                md++;
            f = fopen(path, "wb");
            if (f != NULL) {
                static uint8_t buf[4096];
                uint32_t a;
                for (a = 0; a < HH_RDRAM_SIZE; a += sizeof(buf)) {
                    hh_xram_get(buf, HH_RDRAM + a, sizeof(buf));
                    fwrite(buf, 1, sizeof(buf), f);
                }
                fclose(f);
                printf("ramdump vi %u: %s\n", vicount, path);
            }
        }
    }
}

/* RACER_HOLD=<address>:<word>[@<address>:<word>],... (tests, all hex): these words of N64 RAM written again at every
 * retrace from RACER_HOLD_FROM on, one with an @ only while that other word holds that value. */
void hh_test_hold(uint32_t vi)
{
    static struct { uint32_t a, v, ca, cv; } h[8];
    static int n = -1;
    static uint32_t from;
    if (n < 0) {
        const char *e = getenv("RACER_HOLD"), *f = getenv("RACER_HOLD_FROM");
        n = 0;
        from = f ? (uint32_t)strtoul(f, NULL, 10) : 0;
        while (e != NULL && *e && n < 8) {
            char *end;
            h[n].a = (uint32_t)strtoul(e, &end, 16);
            if (*end != ':') break;
            h[n].v = (uint32_t)strtoul(end + 1, &end, 16);
            if (*end == '@') {
                h[n].ca = (uint32_t)strtoul(end + 1, &end, 16);
                if (*end != ':') break;
                h[n].cv = (uint32_t)strtoul(end + 1, &end, 16);
            }
            n++;
            e = *end == ',' ? end + 1 : NULL;
        }
    }
    if (vi >= from)
        for (int i = 0; i < n; i++)
            if (h[i].ca == 0 || hh_rd32(h[i].ca) == h[i].cv) hh_wr32(h[i].a, h[i].v);
}

/* The game reads pixels of the depth buffer (0x80114528: its address) to see whether the sun or a lamp is hidden: before each
 * such read (hooks in gen_syms.py) the word it is about to read gets the renderer's depth there. */
void hh_zread(uint32_t addr)
{
    extern uint16_t gfx_soft_n64_depth(int x, int y);
    const uint32_t zb = hh_rd32(0x80114528u), n = (addr - zb) / 2;
    if (addr >= zb && n < 320 * 240)
        hh_wr16(addr, gfx_soft_n64_depth((int)(n % 320), (int)(n / 320)));
}

#if defined(HH_BETWEEN)
/* ---- the picture halfway between two frames (gfx/hh_between.h) ------------------------------------------------- */
extern unsigned int hh_vicount;
/* hh_gfx.c: one before this frame's own? Where the game made the frame two retraces after the last. since: how long ago the
 * retrace it was begun at is, < 0: unpaced (tests) */
int hh_between_due(long *since_us, long *period_us)
{
    extern int hh_vi_black_game;
    extern uint64_t hh_vi_host_ns(unsigned v);
    extern unsigned long long hh_host_ns(void);
    static unsigned last SAVESTATE_EXCLUDE;
    const unsigned step = hh_vicount - last;
    uint64_t at, now;
    last = hh_vicount;
    if (step != 2) return 0;
    *period_us = 33333; *since_us = -1;
    if ((at = hh_vi_host_ns(hh_vicount)) == 0) return 1;
    now = hh_host_ns();
    if (now < at || now - at > 30000000u) return 0;
    *since_us = (long)((now - at) / 1000u);
    return 1;
}
/* What the game writes anew each frame lies in its own data (the display lists, the matrices); the lists there that never change only
 * set the drawing up for the next thing. The models and their lists are on the heap or in the tables at 0x800D0000. */
static int between_fresh(uint32_t a) { return a - 0x80098000u < 0x18000u || a - 0x80110000u < 0x3D800u; }
/* The position over each opponent (the small letters, 0x8009E8E8; the map's dots, two pixels wide, are of them too), and the suns and lens rings */
static int between_label(const uint32_t *c, uint32_t tex)
{
    const int w = (int)((c[0] >> 12) & 0xFFF) - (int)((c[1] >> 12) & 0xFFF);
    const int ds = (int16_t)(c[5] >> 16), dt = (int16_t)c[5];
    if (tex == 0x8009E8E8u) return w >= 20;
    return (ds != 1024 && ds != -1024) || (dt != 1024 && dt != -1024) ? 2 : 0; /* drawn larger or smaller: a part of the display that is stands still */
}
/* The puffs behind the engines, spray on water, dust, exhaust: sixteen models of one sort, 20 vertices behind their list and a test whether
 * they are in the picture */
static int between_trail(uint32_t a)
{
    return a - 0x80150000u < 0x250000u && (a & 7) == 0 && hh_rd32(a) == 0x01014028u && hh_rd32(a + 4) == a + 0x48 && hh_rd32(a + 8) == 0x03000000u && hh_rd32(a + 12) == 0x26u;
}
/* The spark where a pod touches a wall: one square, its four vertices behind its list */
static int between_spark(uint32_t a)
{
    return a - 0x80150000u < 0x250000u && (a & 7) == 0 && hh_rd32(a) == 0x01004008u && hh_rd32(a + 4) == a + 0x20 && hh_rd32(a + 8) == 0x03000000u && hh_rd32(a + 12) == 6u
        && hh_rd32(a + 16) == 0x06060002u && hh_rd32(a + 20) == 0x00060204u && hh_rd32(a + 24) == 0xDF000000u;
}
/* The race's camera (hh_bk_map's), its view (+0x7C: 1, 4, 5, 2 by the camera's button) and its pod: another one is a cut */
static uint32_t between_scene(void)
{
    const uint32_t cam = hh_rd32(0x800A2130u);
    return cam - 0x80100000u < 0x300000u && (cam & 3) == 0 ? hh_rd32(cam + 0xF4) + (hh_rd32(cam + 0x7C) << 24) : 0;
}
/* Every object loads its place in the world, and then its product with the camera itself (forced). */
struct hh_between_game hh_between_game = { .fresh = between_fresh, .scene = between_scene, .forced = 1, .label = between_label, .trail = between_trail, .spark = between_spark, .far = 200.0f, .near = 40.0f, .cut_far = 30.0f, .cut_turn = 0.85f, .twins = 0x4000 };
#endif

#if defined(HH_BETWEEN)
/* The game's own work, some 5 ms, comes after the drawing: how long, for the rule that says whether two pictures fit. drawn 1: a frame's
 * pictures are done, 0: the game waits for the next frame's time */
void hh_step_busy(int drawn)
{
    static uint64_t at SAVESTATE_EXCLUDE;
    static int us SAVESTATE_EXCLUDE;
    extern unsigned long long hh_host_ns(void);
    if (!hh_between_wanted()) return;
    if (drawn) { at = hh_host_ns(); return; }
    if (at) {
        const int t = (int)((hh_host_ns() - at) / 1000u);
        if (t < 30000) us = us ? us + (t - us) / (t > us ? 4 : 16) : t; /* (sooner up than down) */
        hh_between_game.spare = us;
        at = 0;
    }
}
#else
void hh_step_busy(int drawn) { (void)drawn; }
#endif
/* The game moves by the time from one picture's start to the next (0x80081360), and reads it after the picture before is drawn, as whole
 * retraces: with two pictures one more of them has gone by. So a frame with two after one with one moved three retraces, the
 * next way round one, and the pictures did not move evenly. With pictures halfway wanted the time is that of the retrace the last picture was
 * begun at. seconds: 46.875 MHz counts */
void hh_step_clock(double *seconds)
{
#if defined(HH_BETWEEN)
    extern int hh_begun_ago(unsigned long long *counts);
    unsigned long long ago;
    if (hh_between_wanted() && hh_begun_ago(&ago)) *seconds -= (double)ago / 46875000.0;
#else
    (void)seconds;
#endif
}
