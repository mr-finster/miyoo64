/* hh_frag.c: the game's code fragments (tools/pksrecomp/fragments.py): which are loaded and where, the function at an
 * address in one, and the models' own bits of code.
 *
 * A fragment is code and data linked for an address of its own (0x81000000 up, a megabyte apart) that the game loads
 * into its heap and relocates there. It tells its own table (gFragments: address and size, by number) in one function,
 * replaced here (hle_pks_frag_set), so the runtime knows as well. The recompiled code of a fragment makes every address
 * in a fragment with hh_frag_delta[number]: where that fragment is less where it was linked.
 *
 * Fragment 0xEF and a few others are not in the program's tables: the 298 model files, packed data whose few functions
 * pick a piece of it (up to 0x238 bytes of code, many files loaded at a time). Their code is run from N64 RAM by a small
 * interpreter, so any number of copies anywhere is right by itself. */
#include <stdio.h>
#include <stdlib.h>
#include "hh_ovl.h"
#include "hh_xram.h"
#include "pks_hle.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE */

#define FRAGS 240
#define FRAG_TABLE 0x800A58F0u /* gFragments: { address, size } by number */
#define LINK(id) (((uint32_t)(id) + 0x10u) << 20 | 0x80000000u)

void hh_fatal(const char *fmt, ...) __attribute__((noreturn));
extern unsigned int hh_vicount;
int32_t hh_frag_delta[256];
static uint32_t sBase[FRAGS], sSize[FRAGS]; /* where each is; size 0: not loaded */
static short sEnt[FRAGS] SAVESTATE_EXCLUDE;  /* its entry in hh_ovl_table + 1 */
static unsigned char sLoaded[FRAGS];        /* the loaded ones that have recompiled code */
static int sLoadedN;
static int sLog SAVESTATE_EXCLUDE = -1;

static uint32_t kseg0(uint32_t a) { return (a & 0x1FFFFFFFu) | 0x80000000u; }

static void list_loaded(void)
{
    int i;
    sLoadedN = 0;
    for (i = 0; i < FRAGS; i++)
        if (sSize[i] != 0 && sEnt[i] != 0)
            sLoaded[sLoadedN++] = (unsigned char)i;
}

static void init(void)
{
    unsigned i;
    const char *e = getenv("HH_OVLLOG");
    sLog = e && e[0] == '1';
    for (i = 0; i < hh_ovl_count; i++)
        sEnt[(hh_ovl_table[i].vram >> 20 & 0xFF) - 0x10] = (short)(i + 1);
}

/* Memmap_SetFragmentMap(number, address, size) */
void hle_pks_frag_set(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t id = (uint32_t)ctx->r4, a = kseg0((uint32_t)ctx->r5), n = (uint32_t)ctx->r6;
    int i;
    (void)rdram;
    if (id >= FRAGS)
        hh_fatal("fragment %u loaded at %08X", (unsigned)id, (unsigned)a);
    if (sLog < 0) init();
    hh_wr32(FRAG_TABLE + 8 * id, (uint32_t)ctx->r5);
    hh_wr32(FRAG_TABLE + 8 * id + 4, n);
    for (i = 0; i < FRAGS; i++) /* what was there is gone, told or not */
        if (sSize[i] != 0 && a < sBase[i] + sSize[i] && sBase[i] < a + n)
            sSize[i] = 0;
    for (i = 0; i < FRAGS; i++) /* the game relocates the new one now: what it names in a fragment that is not loaded stays as linked, not where that one was last */
        if (sSize[i] == 0)
            hh_frag_delta[i] = 0;
    sBase[id] = a;
    sSize[id] = n;
    hh_frag_delta[id] = (int32_t)(a - LINK(id));
    list_loaded();
    if (sLog)
        printf("[frag] vi %u: %02X (%08X) at %08X size %X\n", hh_vicount, (unsigned)id, (unsigned)LINK(id), (unsigned)a, (unsigned)n);
}

/* Memmap_ClearFragmentMemmap(number). The offset stays: code of the fragment can still be running. */
void hle_pks_frag_clear(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t id = (uint32_t)ctx->r4;
    (void)rdram;
    if (id >= FRAGS)
        return;
    if (sLog < 0) init();
    hh_wr32(FRAG_TABLE + 8 * id, 0);
    hh_wr32(FRAG_TABLE + 8 * id + 4, 0);
    sSize[id] = 0;
    list_loaded();
    if (sLog)
        printf("[frag] vi %u: %02X (%08X) gone\n", hh_vicount, (unsigned)id, (unsigned)LINK(id));
}

static recomp_func_t *find(const struct hh_ovl_ent *o, uint32_t a)
{
    unsigned lo = 0, hi = o->count;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        if (o->funcs[m].vram < a) lo = m + 1;
        else hi = m;
    }
    return lo < o->count && o->funcs[lo].vram == a ? o->funcs[lo].fn : NULL;
}

/* The function at an address in a fragment. Some fragments start with a table of jumps to the functions they lend, which
 * the game takes the addresses of: there the function is the jump's target (as linked, or where the game moved it to). */
static recomp_func_t *in_frag(unsigned id, uint32_t off)
{
    recomp_func_t *fn = find(&hh_ovl_table[sEnt[id] - 1], LINK(id) + off);
    if (fn == NULL && off < sSize[id] && (off & 3) == 0) {
        const uint32_t w = hh_rd32(sBase[id] + off);
        if (w >> 26 == 2)
            fn = hh_ovl_lookup(0x80000000u | (w & 0x3FFFFFFu) << 2);
    }
    return fn;
}

/* ---- the models' code ----------------------------------------------------------------------------------------- */
static uint32_t sInterpAt SAVESTATE_EXCLUDE; /* the address the lookup was asked for: called at once, by the same thread */

static void interp(uint8_t *rdram, recomp_context *ctx)
{
    uint32_t r[32], pc = sInterpAt, npc = pc + 4;
    const uint32_t start = pc;
    gpr *g = &ctx->r0;
    int k, steps;
    (void)rdram;
    for (k = 0; k < 32; k++) r[k] = (uint32_t)g[k];
    r[0] = 0;
    for (steps = 0; steps < 100000; steps++) {
        const uint32_t w = hh_rd32(pc), s = r[w >> 21 & 31], t = r[w >> 16 & 31];
        const uint32_t uimm = w & 0xFFFF, imm = (uint32_t)(int32_t)(int16_t)uimm;
        const unsigned rt = w >> 16 & 31, rd = w >> 11 & 31;
        uint32_t next = npc + 4;
        const uint32_t target = pc + 4 + (imm << 2);
        int likely = 0, taken = -1;
        switch (w >> 26) {
            case 0:
                switch (w & 63) {
                    case 0x00: r[rd] = t << (w >> 6 & 31); break;
                    case 0x02: r[rd] = t >> (w >> 6 & 31); break;
                    case 0x03: r[rd] = (uint32_t)((int32_t)t >> (w >> 6 & 31)); break;
                    case 0x08:
                        if ((w >> 21 & 31) == 31) { /* jr ra: the delay slot, then back to the recompiled caller */
                            next = 0;
                            break;
                        }
                        next = s;
                        break;
                    case 0x21: r[rd] = s + t; break;
                    case 0x23: r[rd] = s - t; break;
                    case 0x24: r[rd] = s & t; break;
                    case 0x25: r[rd] = s | t; break;
                    case 0x2A: r[rd] = (int32_t)s < (int32_t)t; break;
                    case 0x2B: r[rd] = s < t; break;
                    default: goto unknown;
                }
                break;
            case 0x02: next = (pc & 0xF0000000u) | (w & 0x3FFFFFFu) << 2; break;
            case 0x04: taken = s == t; break;
            case 0x05: taken = s != t; break;
            case 0x06: taken = (int32_t)s <= 0; break;
            case 0x07: taken = (int32_t)s > 0; break;
            case 0x14: taken = s == t; likely = 1; break;
            case 0x15: taken = s != t; likely = 1; break;
            case 0x09: r[rt] = s + imm; break;
            case 0x0A: r[rt] = (int32_t)s < (int32_t)imm; break;
            case 0x0B: r[rt] = s < imm; break;
            case 0x0C: r[rt] = s & uimm; break;
            case 0x0D: r[rt] = s | uimm; break;
            case 0x0F: r[rt] = uimm << 16; break;
            case 0x20: r[rt] = (uint32_t)(int32_t)(int8_t)hh_rd8(s + imm); break;
            case 0x21: r[rt] = (uint32_t)(int32_t)(int16_t)hh_rd16(s + imm); break;
            case 0x23: r[rt] = hh_rd32(s + imm); break;
            case 0x24: r[rt] = hh_rd8(s + imm); break;
            case 0x25: r[rt] = hh_rd16(s + imm); break;
            case 0x28: hh_wr8(s + imm, (uint8_t)t); break;
            case 0x29: hh_wr16(s + imm, (uint16_t)t); break;
            case 0x2B: hh_wr32(s + imm, t); break;
            default: goto unknown;
        }
        r[0] = 0;
        if (taken == 1) next = target;
        else if (taken == 0 && likely) { npc += 4; next = npc + 4; }
        pc = npc;
        npc = next;
        if (pc == 0) {
            for (k = 1; k < 32; k++) g[k] = (gpr)(int64_t)(int32_t)r[k];
            return;
        }
        continue;
unknown:
        hh_fatal("the code at %08X (from %08X, ra %08X): instruction %08X is not one of a model's", (unsigned)pc,
                 (unsigned)start, (unsigned)ctx->r31, (unsigned)w);
    }
    hh_fatal("the code at %08X does not end", (unsigned)start);
}

/* ---- the lookup (hh_recomp.c get_function, after the main segment's table) ------------------------------------- */
recomp_func_t *hh_ovl_lookup(uint32_t vram)
{
    int i;
    if (sLog < 0) init();
    if (vram >= 0x81000000u && vram < 0x90000000u) { /* as linked */
        const unsigned id = (vram >> 20 & 0xFF) - 0x10;
        if (sEnt[id] != 0)
            return in_frag(id, vram & 0xFFFFFu);
        if (sSize[id] == 0)
            return NULL;
        vram = sBase[id] + (vram & 0xFFFFFu);
    }
    vram = kseg0(vram);
    for (i = 0; i < sLoadedN; i++) {
        const unsigned id = sLoaded[i];
        if (vram - sBase[id] < sSize[id]) /* no function there: NULL, a start the analysis missed */
            return in_frag(id, vram - sBase[id]);
    }
    if (vram < 0x800A0000u || vram >= 0x80400000u || (vram & 3) != 0) /* not in the heap */
        return NULL;
    sInterpAt = vram;
    return interp;
}

int hh_ovl_live_at(uint32_t vram)
{
    int i;
    vram = kseg0(vram);
    for (i = 0; i < FRAGS; i++)
        if (sSize[i] != 0 && vram - sBase[i] < sSize[i])
            return i;
    return -1;
}
void hh_ovl_dma(uint32_t rom, uint32_t vram, uint32_t size) { (void)rom; (void)vram; (void)size; }
void hh_ovl_set_live(uint32_t rom) { (void)rom; }
