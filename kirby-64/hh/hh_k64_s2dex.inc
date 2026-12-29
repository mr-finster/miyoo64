/* hh_k64_s2dex.inc: S2DEX 2 (GBI 2 command numbers) for the renderer, included by hh/gfx/gfx_pc.c: object sprites and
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
    if (sw == 0 || sh == 0) return;
    if (r) {
        x = s2.x + (int32_t) ((int64_t) x * 1024 / (s2.bsx ? s2.bsx : 1024));
        y = s2.y + (int32_t) ((int64_t) y * 1024 / (s2.bsy ? s2.bsy : 1024));
        sw = sw * s2.bsx >> 10;
        sh = sh * s2.bsy >> 10;
        if (sw == 0 || sh == 0) return;
    }
    /* texels (10.5) over texels a pixel (5.10) in quarter pixels: << 10 >> 5 << 2. The shrink takes its texels off the
     * far end of the size and moves the texture's start: the near corner stays where the object is. */
    x1 = x + (int32_t) (((int64_t) (iw - 2 * sk) << 7) / sw);
    y1 = y + (int32_t) (((int64_t) (ih - 2 * sk) << 7) / sh);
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
        gfx_s2_tile(p);
        gfx_dp_texture_rectangle(x, y, x1, y1, 0, (int16_t) s, (int16_t) t, (int16_t) ds, (int16_t) dt, false);
    }
}

/* G_OBJ_SPRITE: two triangles, the object's corners through the 2D matrix. */
static void gfx_s2_sprite(const void *p) {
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

/* A background's combiner inputs are its texel and constants, one channel at a time: so the finished pixel is a table's.
 * Indexed and intensity texels: the whole pixel by the texel (lut). 16-bit ones: a table a channel (ch16). */
static int gfx_s2_bl(void) { return (rdp.other_mode_l & FORCE_BL) != 0; }
static uint32_t gfx_s2_texel(const uint8_t *t, int ta) {
    const struct RGBA white = { 255, 255, 255, 255 };
    const int two = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
    const int copy = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY;
    const int thr = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_THRESHOLD ? (hh_blend_a ? hh_blend_a : 1) : 0;
    uint8_t o[4] = { t[0], t[1], t[2], (uint8_t) ta }, r[4];
    int ch;
    static const uint8_t none[4];
    if (!copy) for (ch = 0; ch < 3; ch++) {
        raw_cycle_ref(rdp.cc1, &white, 0, none, t[ch], ta, r);
        if (two) { uint8_t c[4]; memcpy(c, r, 4); raw_cycle_ref(rdp.cc2, &white, 0, c, t[ch], ta, r); }
        o[ch] = r[ch]; o[3] = r[3];
    }
    if (o[3] < thr || ((rdp.other_mode_l & CVG_X_ALPHA) && o[3] == 0)) return 0;
    if (gfx_s2_bl() && o[3] == 0) return 0;
    return (uint32_t) (gfx_s2_bl() ? o[3] : 255) << 24 | (uint32_t) o[0] << 16 | (uint32_t) o[1] << 8 | o[2];
}
static uint32_t gfx_s2_rgba16(uint32_t p) {
    const uint8_t t[3] = { (uint8_t) ((p >> 11) << 3 | p >> 13), (uint8_t) (((p >> 6) & 31) << 3 | ((p >> 8) & 7)), (uint8_t) (((p >> 1) & 31) << 3 | ((p >> 3) & 7)) };
    return gfx_s2_texel(t, (p & 1) ? 255 : 0);
}
static void gfx_s2_lut(uint32_t *lut, int fmt, int siz, const uint8_t *tlut) {
    int i;
    for (i = 0; i < (siz == G_IM_SIZ_4b ? 16 : 256); i++) {
        if (fmt == G_IM_FMT_CI) lut[i] = gfx_s2_rgba16(S2_U16(tlut, i * 2));
        else {
            int v, a;
            uint8_t t[3];
            if (fmt == G_IM_FMT_IA) {
                if (siz == G_IM_SIZ_4b) { v = i >> 1; v = v << 5 | v << 2 | v >> 1; a = (i & 1) ? 255 : 0; }
                else { v = (i >> 4) * 17; a = (i & 15) * 17; }
            } else v = a = siz == G_IM_SIZ_4b ? i * 17 : i;
            t[0] = t[1] = t[2] = (uint8_t) v;
            lut[i] = gfx_s2_texel(t, a);
        }
    }
}

extern void gfx_soft_k64_bg(const uint8_t *img, int stride, int siz, int iw, int ih, uint32_t *lut, int bl, int x0, int y0, int x1,
                            int y1, int32_t u, int32_t v, int32_t du, int32_t dv);

/* G_BG_1CYC / G_BG_COPY: an image larger than texture memory, the frame's corner at (imageX, imageY) of it, wrapping
 * round both ways: this game's still pictures and all its text. */
static void gfx_s2_bg(const void *p, int copy) {
    const int32_t ix = S2_U16(p, 0), iw = S2_U16(p, 2), fx = S2_S16(p, 4), fw = S2_U16(p, 6), iy = S2_U16(p, 8), ih = S2_U16(p, 10),
                  fy = S2_S16(p, 12), fh = S2_U16(p, 14), flip = S2_U16(p, 26) & 1;
    const uint8_t *img = k64_texels_at(seg_addr(S2_U32(p, 16)));
    const int fmt = S2_U8(p, 22), siz = S2_U8(p, 23);
    const int32_t sw = copy ? 1024 : S2_U16(p, 28), sh = copy ? 1024 : S2_U16(p, 30);
    int32_t w, h;
    static uint32_t lut[65536 + 256]; /* 16-bit texels: by the texel's value, filled as they turn up (0xFFFFFFFE: not yet) */
    static int lut16_ok; static uint32_t lut16_key[4 + 8];
    if (sw == 0 || sh == 0 || iw < 4 || ih < 4) return;
    if (siz > G_IM_SIZ_16b || (siz == G_IM_SIZ_16b && fmt != G_IM_FMT_RGBA)) {
        static int n;
        if (n++ < 8) port_log("gfx: S2DEX background format %d size %d not drawn\n", fmt, siz);
        return;
    }
    w = fw; h = fh;
    if (w > (int32_t) (((int64_t) iw << 10) / sw)) w = (int32_t) (((int64_t) iw << 10) / sw);
    if (h > (int32_t) (((int64_t) ih << 10) / sh)) h = (int32_t) (((int64_t) ih << 10) / sh);
    gfx_flush();
    gfx_set_phase(false);
    if (siz == G_IM_SIZ_16b) {
        uint32_t key[12] = { rdp.other_mode_h, rdp.other_mode_l, hh_blend_a, rdp.prim_lod_frac };
        memcpy(&key[4], &rdp.prim_color, 4); memcpy(&key[5], &rdp.env_color, 4); memcpy(&key[6], rdp.cc1, 8); memcpy(&key[8], rdp.cc2, 8);
        if (!lut16_ok || memcmp(key, lut16_key, sizeof key)) {
            int i;
            for (i = 0; i < 65536; i++) lut[256 + i] = 0xFFFFFFFEu;
            memcpy(lut16_key, key, sizeof key); lut16_ok = 1;
        }
    } else { /* a 16-colour palette from wherever it was loaded last, as gfx_palette_update (the game only ever uses the first) */
        const int pal = S2_U16(p, 24) & 15;
        gfx_s2_lut(lut, fmt, siz, siz != G_IM_SIZ_4b ? rdp.tlut_base : rdp.tlut_slot[pal] ? rdp.tlut_slot[pal] : rdp.tlut_base + pal * 32);
    }
    { /* the scissor of the 2D path */
        rdp.viewport_or_scissor_changed = true;
        gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
    }
    gfx_soft_k64_bg(img, (((iw >> 2) << siz) + 15) / 16 * 8, siz, iw >> 2, ih >> 2, siz == G_IM_SIZ_16b ? lut + 256 : lut, gfx_s2_bl(), (fx + 3) >> 2, (fy + 3) >> 2,
                    (fx + w + 3) >> 2, (fy + h + 3) >> 2, flip ? (ix << 11) + (((fx + w + 3) >> 2) - ((fx + 3) >> 2) - 1) * (sw << 6) : ix << 11, iy << 11,
                    flip ? -(sw << 6) : sw << 6, sh << 6);
    /* The levels' status panel, 320x48 at x 7: its picture ends one column before the world does (308, the world 309), a black
     * line beside it that a TV hid and a panel shows. That one column takes the panel's last one. K64_SEAMFIX=0: off. */
    if (copy && !flip && siz == G_IM_SIZ_16b && iw == 320 << 2 && ih == 48 << 2 && fx == 7 << 2 && w == iw && gfx_seamfix())
        gfx_soft_k64_bg(img, 640, siz, 320, 48, lut + 256, gfx_s2_bl(), 309, (fy + 3) >> 2, 310, (fy + h + 3) >> 2, (ix << 11) + (301 << 16), iy << 11, 0, sh << 6);
}
uint32_t gfx_s2_rgba16_px(uint32_t p) { return gfx_s2_rgba16(p); }

/* One command of S2DEX's own; 0: not one of them. *branch: the list G_SELECT_DL goes on with, *push: as a call. */
static int gfx_s2_cmd(const Gfx *cmd, Gfx **branch, int *push) {
    static uint32_t half0_w0, half0_w1;
    const uint32_t w0 = cmd->words.w0, w1 = cmd->words.w1;
    { /* K64_S2LOG=<vi>-<vi> (tests): the objects of those retraces */
        static int lo SAVESTATE_EXCLUDE = -1, hi SAVESTATE_EXCLUDE;
        extern u32 hh_vicount;
        if (lo < 0) { const char *e = getenv(HH_ENV("S2LOG")); lo = 0; if (e) sscanf(e, "%d-%d", &lo, &hi); }
        if (hi && (int) hh_vicount >= lo && (int) hh_vicount <= hi && ((w0 >> 24) >= 1 && (w0 >> 24) <= 10 && (w0 >> 24) != 4)) {
            const char *q = seg_addr(w1);
            port_log("s2 vi %u %02X rm %02X oml %08X omh %08X T %08X img %08X tmem %d %d %d sid %d fl %X %X", (unsigned) hh_vicount, (unsigned) (w0 >> 24), (unsigned) s2.rm, (unsigned) rdp.other_mode_l, (unsigned) rdp.other_mode_h,
                     (unsigned) S2_U32(q, 0), (unsigned) S2_U32(q, 4), S2_U16(q, 8), S2_U16(q, 10), S2_U16(q, 12), S2_U16(q, 14), (unsigned) S2_U32(q, 16), (unsigned) S2_U32(q, 20));
            if ((w0 >> 24) >= 6 && (w0 >> 24) <= 8) { q += 24; port_log(" O xy %d %d s %d %d i %d %d stride %d adr %d fmt %d siz %d pal %d fl %X M %X %X %X %X %d %d %d %d", S2_S16(q, 0), S2_S16(q, 8), S2_U16(q, 2), S2_U16(q, 10), S2_U16(q, 4), S2_U16(q, 12), S2_U16(q, 16), S2_U16(q, 18), S2_U8(q, 20), S2_U8(q, 21), S2_U8(q, 22), S2_U8(q, 23), (unsigned) s2.a, (unsigned) s2.b, (unsigned) s2.c, (unsigned) s2.d, s2.x, s2.y, s2.bsx, s2.bsy); }
            port_log("\n");
        }
    }
    switch (w0 >> 24) {
        case 0xDC: gfx_s2_movemem(w0, seg_addr(w1)); return 1;
        case 0x01: gfx_s2_rect(seg_addr(w1), 0); return 1;
        case 0xDA: gfx_s2_rect(seg_addr(w1), 1); return 1;
        case 0x02: gfx_s2_sprite(seg_addr(w1)); return 1;
        case 0x05: gfx_s2_loadtxtr(seg_addr(w1)); return 1;
        case 0x06: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_sprite(p + 24); return 1; }
        case 0x07: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_rect(p + 24, 0); return 1; }
        case 0x08: { const char *p = seg_addr(w1); gfx_s2_loadtxtr(p); gfx_s2_rect(p + 24, 1); return 1; }
        case 0x0B: s2.rm = w1; return 1;
        case 0xE4: /* G_RDPHALF_0 in front of G_SELECT_DL, else a texture rectangle (its next words are G_RDPHALF_1) */
            if (cmd[1].words.w0 >> 24 != 0x04) return 0;
            half0_w0 = w0; half0_w1 = w1; return 1;
        case 0x04: { /* gSPSelectDL */
            const uint32_t sid = ((half0_w0 >> 18) & 0x3F) & 3, flag = half0_w1;
            if ((s2.status[sid] & w1) == flag) return 1;
            s2.status[sid] = (s2.status[sid] & ~w1) | (flag & w1);
            *branch = seg_addr((w0 & 0xFFFF) << 16 | (half0_w0 & 0xFFFF));
            *push = ((w0 >> 16) & 0xFF) == 0;
            return 1;
        }
        case 0xDB:
            if (((w0 >> 16) & 0xFF) == 8) { s2.status[((w0 & 0xFFFF) >> 2) & 3] = w1; return 1; } /* G_MW_GENSTAT */
            return 0;
        case 0x09: gfx_s2_bg(seg_addr(w1), 0); return 1;
        case 0x0A: gfx_s2_bg(seg_addr(w1), 1); return 1;
    }
    return 0;
}
