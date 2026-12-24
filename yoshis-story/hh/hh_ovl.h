/* hh_ovl.h: code overlays for the recompiled game (hh_ovl.c). Shared runtime; model: librecomp's load_overlays (MIT).
 *
 * The recompiler's tools write the tables (tools/q64recomp/gen_syms.py -> <gen>/q64_functable.c): the static code's
 * functions (hh_func_table), and per code overlay its ROM range, its load address and its functions. Several
 * overlays can share one address; the game's own loads say which one is there (hh_ovl_dma, from the PI DMA). */
#ifndef HH_OVL_H
#define HH_OVL_H
#include <stdint.h>
#include "recomp.h"

struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };
struct hh_ovl_ent {
    uint32_t rom, size, vram;            /* the overlay's bytes in the ROM, and where the game loads them */
    const struct hh_func_ent *funcs;     /* its functions, by address */
    unsigned count;
};
extern const struct hh_func_ent *const hh_func_table; /* the static code (main segment) */
extern const unsigned hh_func_count;
extern const struct hh_ovl_ent hh_ovl_table[];         /* ends with a zero entry */
extern const unsigned hh_ovl_count;

/* The game copied ROM bytes [rom, rom+size) to vram (any address form): every overlay that range overwrites is gone,
 * and an overlay whose own bytes land at its own address is live (a load in pieces makes it live at its first). */
void hh_ovl_dma(uint32_t rom, uint32_t vram, uint32_t size);
/* The function at vram in a live overlay; NULL when no live overlay holds one there. */
recomp_func_t *hh_ovl_lookup(uint32_t vram);
/* For a game-specific hook (an overlay that is decompressed or copied from RAM rather than DMAed): the overlay that
 * starts at ROM rom is now at its address. */
void hh_ovl_set_live(uint32_t rom);
/* The live overlay at vram's (index, or -1), for logs. */
int hh_ovl_live_at(uint32_t vram);
#endif
