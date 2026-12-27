/* hh_ovl.h: the overlays the game loads again and again, put back at each load (hh_snap.c; the table is made by
 * hh/tools/ovl.py from the N64 link's map: build/hh-PLAT/ovl/ovl_table.c) */
#ifndef HH_OVL_H
#define HH_OVL_H

typedef struct {
    const char *name;
    unsigned int rom, vram;          /* the segment's ROM start (what dmaLoadOverlay / dmaReadVPK0 pass) and N64 VRAM */
    unsigned char *data, *data_end;  /* its .data here: the C objects' and relink.py's blobs' */
    unsigned char *bss, *bss_end;    /* its .bss here */
} HhOvl;

extern const HhOvl hh_ovl_table[];
extern const int hh_ovl_count;

void hh_ovl_init(void);                 /* after hh_recipes_apply, before any game code or save state */
void snap_ovl_reset(unsigned int rom);  /* sys/dma.c under SNAP_PORT */

/* hh_recipes.c: the words of [lo, hi) the recipe fills from the ROM (bit per word from lo), and that fill again */
void hh_recipes_mark(unsigned char *lo, unsigned char *hi, unsigned char *bits);
void hh_recipes_replay(unsigned char *lo, unsigned char *hi);

#endif
