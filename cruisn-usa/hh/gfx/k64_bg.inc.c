/* gSPBgRectCopy / gSPBgRect1Cyc on the recompiled game's RAM (included by gfx_pc.c). Kirby 64 draws its menus, logos,
 * texts and cutscene borders with them, blended and combined like any rectangle, so the picture goes through the
 * texture-rectangle path in bands of rows (as the microcode slices it to TMEM), each a texture of its own. The image
 * wraps at its edges. */
int hh_s2dex; /* the microcode in the RSP is S2DEX2 (hh_gfx.c at the task's start, G_LOAD_UCODE in gfx_run_dl) */
static void gfx_dp_texture_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls, int16_t ult, int16_t dsdx, int16_t dtdy, bool flip);
static void gfx_s2dex_bg(bool copy, const void *ptr) {
    const uint32_t a = (uint32_t) (uintptr_t) ptr;
    const uint8_t *img;
    int img_w, img_h, fx, fy, fw, fh, fmt, siz, pal, flip, bpr, band, dy;
    int32_t ix, iy, sw = 1024, sh = 1024;
    const bool cyc_copy = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY;
    const int32_t edge = cyc_copy ? 4 : 0; /* copy mode's lower-right corner is inclusive */
    if (ptr == NULL || a < PORT_REAL_PTR_MIN) return;
    ix = hh_rd16(a); img_w = hh_rd16(a + 2) / 4;        /* u10.5, u10.2 */
    fx = (int16_t) hh_rd16(a + 4); fw = hh_rd16(a + 6); /* s10.2, u10.2 */
    iy = hh_rd16(a + 8); img_h = hh_rd16(a + 10) / 4;
    fy = (int16_t) hh_rd16(a + 12); fh = hh_rd16(a + 14);
    img = (const uint8_t *) seg_addr(hh_rd32(a + 16));
    fmt = hh_rd8(a + 22); siz = hh_rd8(a + 23);
    pal = hh_rd16(a + 24); flip = hh_rd16(a + 26) & 1;
    if (!copy) { sw = hh_rd16(a + 28); sh = hh_rd16(a + 30); }
    if (img == NULL || (uintptr_t) img < PORT_REAL_PTR_MIN) { gfx_log_unresolved("G_BG", hh_rd32(a + 16)); return; }
    if (gfx_debug_frame)
        port_log("  bg %s img %p %dx%d fmt %d siz %d at (%d,%d) %dx%d from %d,%d scale %d,%d flip %d\n", copy ? "copy" : "1cyc",
                 img, img_w, img_h, fmt, siz, fx / 4, fy / 4, fw / 4, fh / 4, (int) ix / 32, (int) iy / 32, (int) sw, (int) sh, flip);
    if (img_w <= 0 || img_h <= 0 || sw == 0 || sh == 0) return;
    bpr = ((img_w << siz) + 1) / 2;
    band = 64;
    while (band > 4 && ((band + 1) * img_w > GFX_MAX_IMPORT_TEXELS || (band + 1) * bpr > 0xF000)) band /= 2;
    gfx_dp_set_tile((uint8_t) fmt, siz, (bpr + 7) / 8, 0, 0, pal, G_TX_CLAMP, 0, 0, G_TX_CLAMP, 0, 0);
    fw = (fw + 3) & ~3; fh = (fh + 3) & ~3;
    gfx_hash_whole = true; /* the level's status panel is one 320x48 picture the CPU draws small changes into */
    for (dy = 0; dy < fh / 4;) {
        /* this line's source row in 1/1024ths, and the band of rows it starts */
        const int64_t v = (((int64_t) iy << 5) + (int64_t) dy * sh) % ((int64_t) img_h << 10);
        const int r0 = (int) (v >> 10);
        int r1 = r0 + band < img_h ? r0 + band : img_h, dx, n;
        n = (int) ((((int64_t) r1 << 10) - v + sh - 1) / sh);
        if (n < 1) n = 1;
        if (dy + n > fh / 4) n = fh / 4 - dy;
        if (r1 < img_h) r1++; /* the filter's next row */
        {
            const int slot = gfx_lt_slot_for_load(0);
            rdp.loaded_texture[slot].addr = img + r0 * bpr;
            rdp.loaded_texture[slot].size_bytes = (r1 - r0) * bpr;
            rdp.loaded_texture[slot].stride_bytes = bpr;
            rdp.loaded_texture[slot].oddswap = false;
            gfx_dp_set_tile_size(0, 0, 0, (uint16_t) ((img_w - 1) << 2), (uint16_t) ((r1 - r0 - 1) << 2));
            rdp.textures_changed[0] = rdp.textures_changed[1] = true;
        }
        for (dx = 0; dx < fw / 4;) {
            const int64_t u = (((int64_t) ix << 5) + (int64_t) dx * sw) % ((int64_t) img_w << 10);
            int m = (int) ((((int64_t) img_w << 10) - u + sw - 1) / sw), px;
            if (m < 1) m = 1;
            if (dx + m > fw / 4) m = fw / 4 - dx;
            px = flip ? fx + fw - (dx + m) * 4 : fx + dx * 4;
            gfx_dp_texture_rectangle(px, fy + dy * 4, px + m * 4 - edge, fy + (dy + n) * 4 - edge, 0,
                                     (int16_t) (flip ? (u + (int64_t) (m - 1) * sw) >> 5 : u >> 5),
                                     (int16_t) ((v - ((int64_t) r0 << 10)) >> 5),
                                     (int16_t) ((flip ? -sw : sw) * (cyc_copy ? 4 : 1)), (int16_t) sh, false);
            dx += m;
        }
        dy += n;
    }
    gfx_hash_whole = false;
}

/* gSPObjLoadTxtr: the pictures' palettes (uObjTxtrTLUT: type, image, phead = 256 + the first entry, pnum - 1). The
 * texture types (block, tile) are for S2DEX's sprites, which this game has not been seen to use. */
static void gfx_s2dex_loadtxtr(const void *ptr) {
    const uint32_t a = (uint32_t) (uintptr_t) ptr;
    uint32_t type;
    if (ptr == NULL || a < PORT_REAL_PTR_MIN) return;
    type = hh_rd32(a);
    if (type != 0x30) {
        static int n;
        if (n++ < 4) port_log("gfx: S2DEX2 texture load of type %08X is not done\n", (unsigned) type);
        return;
    }
    tri_state.valid = false;
    rdp.tlut_base = (const uint8_t *) seg_addr(hh_rd32(a + 4));
    rdp.tlut_tmem = hh_rd16(a + 8);
    gfx_palette_update(rdp.texture_tile.siz);
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}
