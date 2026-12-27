/* hh_cusa.c: what the shared runtime asks of the game (Cruis'n USA): no static texture region (every texture is in N64
 * RAM), the stage number for the log lines, test switches. */
#include <stdint.h>
#include <stdlib.h>
#include "recomp.h"
#include "hh_xram.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE */

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

int32_t hh_bk_map(void) { return (int32_t)hh_rd32(0x80150990); } /* the "stage" in PERF/STALL/HITCH lines: the track, 0 = Golden Gate Park */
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

/* CUSA_HOLD=<address>:<word>[@<address>:<word>],... (tests, all hex): these words of N64 RAM written again at every
 * retrace from CUSA_HOLD_FROM on, one with an @ only while that other word holds that value. 8015097C:42700000 keeps the
 * race's clock at 60 s; 80150984:0@8014C6C0:80026F7C, on the results screen, lets the tour go on after a lost race. */
void hh_test_hold(uint32_t vi)
{
    static struct { uint32_t a, v, ca, cv; } h[8];
    static int n = -1;
    static uint32_t from;
    if (n < 0) {
        const char *e = getenv("CUSA_HOLD"), *f = getenv("CUSA_HOLD_FROM");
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
