/* hh_ys_s2dex.inc: S2DEX 1 (GBI 1 command numbers) for the renderer, included by hh/gfx/gfx_pc.c: object sprites and
 * rectangles, their texture loads, the 2D matrix and the status words. The structures are read as the recompiled game
 * keeps them (each 32-bit word in host order: a halfword at a ^ 2, a byte at a ^ 3). */
#define S2_U16(p, o) (*(const uint16_t *) (((uintptr_t) (p) + (o)) ^ 2))
#define S2_S16(p, o) ((int16_t) S2_U16(p, o))
#define S2_U32(p, o) (*(const uint32_t *) ((uintptr_t) (p) + (o)))
#define S2_U8(p, o) (*(const uint8_t *) (((uintptr_t) (p) + (o)) ^ 3))
enum { S2_NOTXCLAMP = 1, S2_XLU = 2, S2_AA = 4, S2_BILERP = 8, S2_SHRINK1 = 0x10, S2_SHRINK2 = 0x20, S2_WIDEN = 0x40 };
static struct {
    int32_t a, b, c, d; /* s15.16 */
    int16_t x, y;       /* s10.2 */
    uint16_t bsx, bsy;  /* u5.10 */
    uint32_t status[4];
    uint32_t rm;
} s2;
static int s2_warned;

/* what the microcode's data holds when it is loaded */
static void gfx_s2_reset(void) {
    s2.a = s2.d = 0x10000; s2.b = s2.c = 0;
    s2.x = s2.y = 0;
    s2.bsx = s2.bsy = 1024;
    memset(s2.status, 0, sizeof s2.status);
    s2.rm = 0;
}

static void gfx_s2_movemem(uint32_t w0, const void *p) {
    const uint32_t len = (w0 >> 16) & 0xFF, idx = w0 & 0xFFFF;
    if (idx == 0 && len == 0x17) { /* gSPObjMatrix */
        s2.a = (int32_t) S2_U32(p, 0); s2.b = (int32_t) S2_U32(p, 4);
        s2.c = (int32_t) S2_U32(p, 8); s2.d = (int32_t) S2_U32(p, 12);
        s2.x = S2_S16(p, 16); s2.y = S2_S16(p, 18);
        s2.bsx = S2_U16(p, 20); s2.bsy = S2_U16(p, 22);
    } else if (idx == 2 && len == 7) { /* gSPObjSubMatrix */
        s2.x = S2_S16(p, 0); s2.y = S2_S16(p, 2);
        s2.bsx = S2_U16(p, 4); s2.bsy = S2_U16(p, 6);
    } else if (!s2_warned++) port_log("gfx: S2DEX move memory %08X\n", (unsigned) w0);
}

/* a texture load (uObjTxtr), unless its status word says it is there already */
static void gfx_s2_loadtxtr(const void *p) {
    const uint32_t type = S2_U32(p, 0), sid = (S2_U16(p, 14) >> 2) & 3, flag = S2_U32(p, 16), mask = S2_U32(p, 20);
    const void *img = seg_addr(S2_U32(p, 4));
    const uint32_t tmem = S2_U16(p, 8), a = S2_U16(p, 10), b = S2_U16(p, 12);
    if ((s2.status[sid] & mask) == flag) return;
    s2.status[sid] = (s2.status[sid] & ~mask) | (flag & mask);
    if (type == 0x00001033) { /* G_OBJLT_TXTRBLOCK: a = 64-bit words - 1, b = dxt */
        gfx_dp_set_texture_image(G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, img);
        gfx_dp_set_tile(G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, tmem, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
        gfx_dp_load_block(G_TX_LOADTILE, 0, 0, a * 4 + 3, b);
    } else if (type == 0x00FC1034) { /* G_OBJLT_TXTRTILE: a = 16-bit texels - 1, b = (lines - 1) * 4 + 3 */
        const uint32_t w16 = a + 1;
        gfx_dp_set_texture_image(G_IM_FMT_RGBA, G_IM_SIZ_16b, w16 - 1, img);
        gfx_dp_set_tile(G_IM_FMT_RGBA, G_IM_SIZ_16b, w16 >> 2, tmem, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
        gfx_dp_load_tile(G_TX_LOADTILE, 0, 0, (w16 - 1) << 2, b & ~3u);
    } else if (type == 0x00000030) { /* G_OBJLT_TLUT: tmem = 256 + the first colour, a = colours - 1 */
        gfx_dp_set_texture_image(G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, img);
        gfx_dp_set_tile(G_IM_FMT_RGBA, G_IM_SIZ_4b, 0, tmem, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
        gfx_dp_load_tlut(G_TX_LOADTILE, a, 0, 0);
    } else if (!s2_warned++) port_log("gfx: S2DEX texture load type %08X\n", (unsigned) type);
}

/* tile 0 for a sprite's piece of texture memory */
static void gfx_s2_tile(const void *p) {
    const uint32_t cm = (s2.rm & S2_NOTXCLAMP) ? G_TX_WRAP : G_TX_CLAMP;
    const int w = (S2_U16(p, 4) >> 5), h = (S2_U16(p, 12) >> 5);
    gfx_dp_set_tile(S2_U8(p, 20), S2_U8(p, 21), S2_U16(p, 16), S2_U16(p, 18), 0, S2_U8(p, 22), cm, 0, 0, cm, 0, 0);
    gfx_dp_set_tile_size(0, 0, 0, (uint16_t) ((w > 0 ? w - 1 : 0) << 2), (uint16_t) ((h > 0 ? h - 1 : 0) << 2));
}

static int gfx_s2_shrink(void) { return (s2.rm & S2_SHRINK2) ? 32 : (s2.rm & S2_SHRINK1) ? 16 : 0; }

/* G_OBJ_RECTANGLE (r 0) and G_OBJ_RECTANGLE_R (r 1: through the 2D matrix's place and scale): a texture rectangle */
static void gfx_s2_rect(const void *p, int r) {
    int32_t sw = S2_U16(p, 2), sh = S2_U16(p, 10), iw = S2_U16(p, 4), ih = S2_U16(p, 12), fl = S2_U8(p, 23);
    int32_t x = S2_S16(p, 0), y = S2_S16(p, 8), x1, y1, s, t;
    const int sk = gfx_s2_shrink();
    int32_t fx = 0, fy = 0;
    if (sw == 0 || sh == 0) return;
    if (r) {
        const int32_t bx = s2.bsx ? s2.bsx : 1024, by = s2.bsy ? s2.bsy : 1024;
        fx = (int32_t) (((int64_t) x << 20) / bx); /* the place, 22.10: a corner's fraction counts for the other one too */
        fy = (int32_t) (((int64_t) y << 20) / by);
        x = s2.x + (fx >> 10); fx &= 1023;
        y = s2.y + (fy >> 10); fy &= 1023;
        sw = sw * s2.bsx >> 10;
        sh = sh * s2.bsy >> 10;
        if (sw == 0 || sh == 0) return;
    }
    /* texels (10.5) over texels a pixel (5.10) in quarter pixels: << 10 >> 5 << 2. The shrink takes its texels off the
     * far end of the size and moves the texture's start: the near corner stays where the object is. */
    x1 = x + (int32_t) ((((int64_t) (iw - 2 * sk) << 17) / sw + fx) >> 10);
    y1 = y + (int32_t) ((((int64_t) (ih - 2 * sk) << 17) / sh + fy) >> 10);
    if (x1 <= 0 || y1 <= 0 || x1 <= x || y1 <= y) return;
    { /* a filtered texel is centred on its number: half a texel less */
        const int s0 = sk && (s2.rm & S2_BILERP) ? sk - 16 : sk;
        s = (fl & 1) ? iw - 32 - s0 : s0;
        t = (fl & 0x10) ? ih - 32 - s0 : s0;
    }
    { /* off the left or top edge: the step begins further in (the RDP's coordinates have no sign) */
        const int32_t ds = (fl & 1) ? -sw : sw, dt = (fl & 0x10) ? -sh : sh;
        if (x < 0) { s += (int32_t) ((int64_t) -x * ds >> 7); x = 0; }
        if (y < 0) { t += (int32_t) ((int64_t) -y * dt >> 7); y = 0; }
        else if (r && (y & 3)) t -= (int32_t) ((int64_t) (y & 3) * dt >> 7); /* the RDP takes T for the row's top, S it corrects itself */
        gfx_s2_tile(p);
        gfx_dp_texture_rectangle(x, y, x1, y1, 0, (int16_t) s, (int16_t) t, (int16_t) ds, (int16_t) dt, false);
    }
}

/* G_OBJ_SPRITE: two triangles, the object's corners through the 2D matrix. */
static void gfx_s2_sprite(const void *p) {
    if (gfx_ys_skip) return;
    const int32_t sw = S2_U16(p, 2), sh = S2_U16(p, 10), iw = S2_U16(p, 4), ih = S2_U16(p, 12), fl = S2_U8(p, 23);
    const int sk = gfx_s2_shrink();
    const int off = (s2.rm & S2_SHRINK1) ? 2 : 0; /* quarter pixels: the microcode's half pixel less without it */
    int32_t x[2], y[2];
    float u[2], v[2];
    struct LoadedVertex *q = &rsp.loaded_vertices[MAX_VERTICES - 4];
    int k;
    if (sw == 0 || sh == 0) return;
    x[0] = S2_S16(p, 0);
    y[0] = S2_S16(p, 8);
    x[1] = x[0] + (int32_t) (((int64_t) (iw - 2 * sk) << 7) / sw);
    y[1] = y[0] + (int32_t) (((int64_t) (ih - 2 * sk) << 7) / sh);
    u[(fl & 1) != 0] = (float) sk; u[(fl & 1) == 0] = (float) (iw - sk);
    v[(fl & 0x10) != 0] = (float) sk; v[(fl & 0x10) == 0] = (float) (ih - sk);
    if (!(rdp.other_mode_h & (1U << G_MDSFT_TEXTPERSP))) /* read at half scale then (gfx_tri_rebuild_state) */
        for (k = 0; k < 2; k++) { u[k] *= 2.0f; v[k] *= 2.0f; }
    gfx_s2_tile(p);
    for (k = 0; k < 4; k++) {
        const int64_t ox = x[k & 1], oy = y[k >> 1];
        const int32_t px = (int32_t) ((s2.a * ox + s2.b * oy) >> 16) + s2.x + off, py = (int32_t) ((s2.c * ox + s2.d * oy) >> 16) + s2.y + off;
        memset(&q[k], 0, sizeof q[k]);
        q[k]._x = q[k].x = (float) px / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
        q[k]._y = q[k].y = 1.0f - (float) py / (4.0f * HALF_SCREEN_HEIGHT);
        q[k]._w = q[k].w = 1.0f;
        q[k].u = u[k & 1];
        q[k].v = v[k >> 1];
        q[k].color.r = q[k].color.g = q[k].color.b = q[k].color.a = 255;
    }
    {
        const struct XYWidthHeight full = { 0, 0, gfx_current_dimensions.width, gfx_current_dimensions.height }, saved = rdp.viewport;
        const uint32_t gm = rsp.geometry_mode;
        const bool pe = rsp.is_persp;
        rdp.viewport = full; rdp.viewport_or_scissor_changed = true;
        rsp.geometry_mode = 0; rsp.is_persp = false;
        tri_state.valid = false;
        gfx_sp_tri1(MAX_VERTICES - 4, MAX_VERTICES - 3, MAX_VERTICES - 1);
        gfx_sp_tri1(MAX_VERTICES - 4, MAX_VERTICES - 1, MAX_VERTICES - 2);
        gfx_flush();
        rsp.geometry_mode = gm; rsp.is_persp = pe;
        rdp.viewport = saved; rdp.viewport_or_scissor_changed = true;
        tri_state.valid = false;
    }
}

/* The combiner's answer for every palette entry: a background's inputs are its texel and constants, so the whole pixel
 * pipeline is one table look-up a pixel. bl: 1 = blended by the pixel's alpha (FORCE_BL), 0 = opaque where it draws. */
static int gfx_s2_lut(uint32_t *lut, const uint8_t *tlut) {
    const struct RGBA white = { 255, 255, 255, 255 };
    const int two = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
    const int thr = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_THRESHOLD ? (hh_blend_a ? hh_blend_a : 1) : 0;
    const int bl = (rdp.other_mode_l & FORCE_BL) != 0;
    const bool na = gfx_noise_alpha(bl); /* as the triangles */
    int i, ch;
    for (i = 0; i < 256; i++) {
        const uint16_t p = S2_U16(tlut, i * 2);
        const uint8_t t[3] = { (uint8_t) ((p >> 11) << 3 | p >> 13), (uint8_t) (((p >> 6) & 31) << 3 | ((p >> 8) & 7)), (uint8_t) (((p >> 1) & 31) << 3 | ((p >> 3) & 7)) };
        const int ta = (p & 1) ? 255 : 0;
        uint8_t o[4] = { 0, 0, 0, 0 }, r[4];
        for (ch = 0; ch < 3; ch++) {
            static const uint8_t none[4];
            raw_cycle_ref(rdp.cc1, &white, 0, none, t[ch], ta, r);
            if (two) { uint8_t c[4]; memcpy(c, r, 4); raw_cycle_ref(rdp.cc2, &white, 0, c, t[ch], ta, r); }
            o[ch] = r[ch]; o[3] = r[3];
        }
        if (na) o[3] = (uint8_t) ((o[3] * o[3] + 127) / 255);
        if (o[3] < thr || ((rdp.other_mode_l & CVG_X_ALPHA) && o[3] == 0)) lut[i] = 0;
        else lut[i] = (uint32_t) (bl ? o[3] : 255) << 24 | (uint32_t) o[0] << 16 | (uint32_t) o[1] << 8 | o[2];
    }
    return bl;
}

extern void gfx_soft_ys_bg8(const uint8_t *img, int stride, int iw, int ih, const uint32_t *lut, int bl, int x0, int y0, int x1, int y1,
                            int32_t u, int32_t v, int32_t du, int32_t dv);

/* G_BG_1CYC / G_BG_COPY: an image larger than texture memory, the frame's corner at (imageX, imageY) of it, wrapping
 * round both ways. The game's are its scrolling layers: 336 x 256 pixels of 8-bit indices it draws from 16 x 16 tiles
 * (gfx_s2_tile8). */
static void gfx_s2_bg(const void *p, int copy) {
    const int32_t ix = S2_U16(p, 0), iw = S2_U16(p, 2), fx = S2_S16(p, 4), fw = S2_U16(p, 6), iy = S2_U16(p, 8), ih = S2_U16(p, 10),
                  fy = S2_S16(p, 12), fh = S2_U16(p, 14), flip = S2_U16(p, 26) & 1;
    const uint8_t *img = seg_addr(S2_U32(p, 16));
    const int fmt = S2_U8(p, 22), siz = S2_U8(p, 23);
    const int32_t sw = copy ? 1024 : S2_U16(p, 28), sh = copy ? 1024 : S2_U16(p, 30);
    int32_t w, h;
    static uint32_t lut[256];
    int bl;
    if (gfx_ys_skip || sw == 0 || sh == 0 || iw < 4 || ih < 4) return;
    if (fmt != G_IM_FMT_CI || siz != G_IM_SIZ_8b || flip) {
        static int n;
        if (n++ < 8) port_log("gfx: S2DEX background format %d size %d flip %d not drawn\n", fmt, siz, (int) flip);
        return;
    }
    w = fw; h = fh;
    if (w > (int32_t) (((int64_t) iw << 10) / sw)) w = (int32_t) (((int64_t) iw << 10) / sw);
    if (h > (int32_t) (((int64_t) ih << 10) / sh)) h = (int32_t) (((int64_t) ih << 10) / sh);
    gfx_flush();
    gfx_set_phase(false);
    bl = gfx_s2_lut(lut, rdp.tlut_base);
    { /* the scissor of the 2D path */
        rdp.viewport_or_scissor_changed = true;
        gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
    }
    { static int on = -1; extern u32 hh_vicount; if (on < 0) on = getenv(HH_ENV("BGLOG")) != NULL; /* YS_BGLOG=1 (tests) */
      if (on) port_log("bg vi %u img %08X copy %d i %d %d %d %d f %d %d %d %d s %d %d bl %d omh %08X\n", (unsigned) hh_vicount, (unsigned) (uintptr_t) img, copy, (int) ix, (int) iy, (int) iw, (int) ih, (int) fx, (int) fy, (int) fw, (int) fh, (int) sw, (int) sh, bl, (unsigned) rdp.other_mode_h); }
    gfx_soft_ys_bg8(img, iw >> 2, iw >> 2, ih >> 2, lut, bl, (fx + 3) >> 2, (fy + 3) >> 2, (fx + w + 3) >> 2, (fy + h + 3) >> 2, ix << 11, iy << 11, sw << 6, sh << 6);
}

/* A texture rectangle while the colour image is one of those 8-bit layers: the texel indices go to memory as they are.
 * 1: done. */
static int gfx_s2_tile8(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, int32_t s, int32_t t, int32_t dsdx, int32_t dtdy) {
    const int slot = gfx_tex_slot(0);
    const uint8_t *src = rdp.loaded_texture[slot].addr;
    const uint32_t line = rdp.texture_tile.line_size_bytes;
    const int tw = ((rdp.texture_tile.lrs - rdp.texture_tile.uls) >> 2) + 1, th = ((rdp.texture_tile.lrt - rdp.texture_tile.ult) >> 2) + 1;
    int x, y;
    if (rdp.texture_tile.siz != G_IM_SIZ_8b || src == NULL || line == 0) {
        static int n;
        if (n++ < 8) port_log("gfx: a rectangle of %d-bit texels into an 8-bit image not drawn\n", 4 << rdp.texture_tile.siz);
        return 1;
    }
    if (ulx < rdp_sc8[0]) { s += (rdp_sc8[0] - ulx) * dsdx >> 7; ulx = rdp_sc8[0]; }
    if (uly < rdp_sc8[1]) { t += (rdp_sc8[1] - uly) * dtdy >> 7; uly = rdp_sc8[1]; }
    if (lrx > rdp_sc8[2]) lrx = rdp_sc8[2];
    if (lry > rdp_sc8[3]) lry = rdp_sc8[3];
    for (y = uly >> 2; y < lry >> 2; y++, t += dtdy >> 5) {
        int v = t >> 5, u = s;
        const uint32_t d = hh_cimg_addr + (uint32_t) (y * hh_cimg_w);
        if (v < 0) v = 0; if (v >= th) v = th - 1;
        for (x = ulx >> 2; x < lrx >> 2; x++, u += dsdx >> 5) {
            int c = u >> 5;
            if (c < 0) c = 0; if (c >= tw) c = tw - 1;
            *(uint8_t *) (uintptr_t) ((d + (uint32_t) x) ^ 3) = S2_U8(src, (uint32_t) v * line + (uint32_t) c);
        }
    }
    return 1;
}

/* One command of S2DEX's own; 0: not one of them. *branch: the list G_SELECT_DL goes on with, *push: as a call. */
static int gfx_s2_cmd(const Gfx *cmd, Gfx **branch, int *push) {
    static uint32_t half0_w0, half0_w1;
    const uint32_t w0 = cmd->words.w0, w1 = cmd->words.w1;
    { /* YS_S2LOG=<vi>-<vi> (tests): the objects of those retraces */
        static int lo SAVESTATE_EXCLUDE = -1, hi SAVESTATE_EXCLUDE;
        extern u32 hh_vicount;
        if (lo < 0) { const char *e = getenv(HH_ENV("S2LOG")); lo = 0; if (e) sscanf(e, "%d-%d", &lo, &hi); }
        if (hi && (int) hh_vicount >= lo && (int) hh_vicount <= hi && ((w0 >> 24) >= 0xC1 && (w0 >> 24) <= 0xC4)) {
            const char *q = seg_addr(w1);
            port_log("s2 vi %u %02X rm %02X oml %08X omh %08X T %08X img %08X tmem %d %d %d sid %d fl %X %X", (unsigned) hh_vicount, (unsigned) (w0 >> 24), (unsigned) s2.rm, (unsigned) rdp.other_mode_l, (unsigned) rdp.other_mode_h,
                     (unsigned) S2_U32(q, 0), (unsigned) S2_U32(q, 4), S2_U16(q, 8), S2_U16(q, 10), S2_U16(q, 12), S2_U16(q, 14), (unsigned) S2_U32(q, 16), (unsigned) S2_U32(q, 20));
            if ((w0 >> 24) != 0xC1) { q += 24; port_log(" O xy %d %d s %d %d i %d %d stride %d adr %d fmt %d siz %d pal %d fl %X M %X %X %X %X %d %d %d %d", S2_S16(q, 0), S2_S16(q, 8), S2_U16(q, 2), S2_U16(q, 10), S2_U16(q, 4), S2_U16(q, 12), S2_U16(q, 16), S2_U16(q, 18), S2_U8(q, 20), S2_U8(q, 21), S2_U8(q, 22), S2_U8(q, 23), (unsigned) s2.a, (unsigned) s2.b, (unsigned) s2.c, (unsigned) s2.d, s2.x, s2.y, s2.bsx, s2.bsy); }
            port_log("\n");
        }
    }
    switch (w0 >> 24) {
        case 0x05: gfx_s2_movemem(w0, seg_addr(w1)); return 1;
        case 0x03: gfx_s2_rect(seg_addr(w1), 0); return 1;
        case 0xB2: gfx_s2_rect(seg_addr(w1), 1); return 1;
        case 0x04: gfx_s2_sprite(seg_addr(w1)); return 1;
        case 0xC1: gfx_s2_loadtxtr(seg_addr(w1)); return 1;
        case 0xC2: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_sprite(p + 24); return 1; }
        case 0xC3: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_rect(p + 24, 0); return 1; }
        case 0xC4: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_rect(p + 24, 1); return 1; }
        case 0xB1: s2.rm = w1; return 1;
        case 0xE4: /* G_RDPHALF_0 in front of G_SELECT_DL, else a texture rectangle (its next words are G_RDPHALF_1) */
            if (cmd[1].words.w0 >> 24 != 0xB0) return 0;
            half0_w0 = w0; half0_w1 = w1; return 1;
        case 0xB0: { /* gSPSelectDL */
            const uint32_t sid = ((half0_w0 >> 18) & 0x3F) & 3, flag = half0_w1;
            if ((s2.status[sid] & w1) == flag) return 1;
            s2.status[sid] = (s2.status[sid] & ~w1) | (flag & w1);
            *branch = seg_addr((w0 & 0xFFFF) << 16 | (half0_w0 & 0xFFFF));
            *push = ((w0 >> 16) & 0xFF) == 0;
            return 1;
        }
        case 0xBC:
            if ((w0 & 0xFF) == 8) { s2.status[((w0 >> 8) >> 2) & 3] = w1; return 1; } /* G_MW_GENSTAT */
            return 0;
        case 0x01: gfx_s2_bg(seg_addr(w1), 0); return 1;
        case 0x02: gfx_s2_bg(seg_addr(w1), 1); return 1;
    }
    return 0;
}
