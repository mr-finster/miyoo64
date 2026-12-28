/* hh_sections.h: the recompiled code's sections (sc64_sections.c, made by tools/sc64_gen.py) and their functions by
 * address. StarCraft 64 has a resident section and two overlays (menu, game) that share one address range: which one
 * is in RAM is what the game last copied there from the cartridge (hh_overlay_dma). */
#pragma once
#include <stdint.h>
#include "recomp.h"

struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };
struct hh_section {
    const char *name;
    uint32_t rom, vram, size;
    const struct hh_func_ent *funcs; /* sorted by vram */
    unsigned count;
};
extern const struct hh_section hh_sections[];
extern const unsigned hh_section_count;

/* the cartridge DMA (hh_hw.c): a copy of rom[off, off + size) to dram may load an overlay */
void hh_overlay_dma(uint32_t off, uint32_t dram, uint32_t size);
