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
