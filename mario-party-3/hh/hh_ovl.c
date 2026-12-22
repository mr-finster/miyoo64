/* hh_ovl.c: which code overlay is live (hh_ovl.h). Shared runtime: no game knowledge here, only the generated tables.
 *
 * N64Recomp translates each overlay as its own section. A call between functions of one overlay is a direct C call;
 * a call from elsewhere to an address several overlays share, or any call through a pointer, comes to get_function
 * (hh_recomp.c), which asks hh_ovl_lookup for the live overlay's function there.
 *
 * Live state: one flag per overlay, set by the game's own loads. The flags are plain data of this file, so a save
 * state carries them with the N64 RAM they describe. */
#include <stdio.h>
#include <stdlib.h>
#include "hh_ovl.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE */

#ifndef HH_OVL_MAX
#define HH_OVL_MAX 64 /* overlays a game may have (hh_game.h: Mario Party 3 256) */
#endif
static unsigned char sLive[HH_OVL_MAX];
static int sLog SAVESTATE_EXCLUDE = -1;
extern unsigned int hh_vicount;

static uint32_t kseg0(uint32_t a) { return (a & 0x1FFFFFFFu) | 0x80000000u; }

void hh_ovl_dma(uint32_t rom, uint32_t vram, uint32_t size)
{
    unsigned i;
    uint32_t v = kseg0(vram), end = v + size;
    rom &= 0x0FFFFFFFu;
    if (sLog < 0) { const char *e = getenv("HH_OVLLOG"); sLog = e && e[0] == '1'; }
    for (i = 0; i < hh_ovl_count && i < HH_OVL_MAX; i++) {
        const struct hh_ovl_ent *o = &hh_ovl_table[i];
        if (end <= o->vram || v >= o->vram + o->size)
            continue; /* not over this overlay's range */
        {
            const int mine = rom >= o->rom && rom < o->rom + o->size && rom - o->rom == v - o->vram;
            if (sLog && sLive[i] != mine)
                printf("[ovl] %u (rom %06X) %s at vi %u: dma rom %06X -> %08X size %X\n", i, (unsigned)o->rom,
                       mine ? "live" : "gone", hh_vicount, (unsigned)rom, (unsigned)v, (unsigned)size);
            sLive[i] = (unsigned char)mine;
        }
    }
}

void hh_ovl_set_live(uint32_t rom)
{
    unsigned i;
    for (i = 0; i < hh_ovl_count && i < HH_OVL_MAX; i++)
        if (hh_ovl_table[i].rom == (rom & 0x0FFFFFFFu))
            hh_ovl_dma(hh_ovl_table[i].rom, hh_ovl_table[i].vram, hh_ovl_table[i].size);
}

static recomp_func_t *find(const struct hh_func_ent *t, unsigned n, uint32_t a)
{
    unsigned lo = 0, hi = n;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        if (t[m].vram < a) lo = m + 1;
        else hi = m;
    }
    return lo < n && t[lo].vram == a ? t[lo].fn : NULL;
}

recomp_func_t *hh_ovl_lookup(uint32_t vram)
{
    unsigned i;
    const uint32_t a = kseg0(vram);
    for (i = 0; i < hh_ovl_count && i < HH_OVL_MAX; i++) {
        const struct hh_ovl_ent *o = &hh_ovl_table[i];
        if (sLive[i] && a >= o->vram && a < o->vram + o->size) {
            recomp_func_t *f = find(o->funcs, o->count, a);
            if (f)
                return f;
        }
    }
    return NULL;
}

int hh_ovl_live_at(uint32_t vram)
{
    unsigned i;
    const uint32_t a = kseg0(vram);
    for (i = 0; i < hh_ovl_count && i < HH_OVL_MAX; i++)
        if (sLive[i] && a >= hh_ovl_table[i].vram && a < hh_ovl_table[i].vram + hh_ovl_table[i].size)
            return (int)i;
    return -1;
}
