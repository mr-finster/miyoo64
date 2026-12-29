/* sc64_s2dex.c: StarCraft 64's graphics on the CPU -- the S2DEX2 display lists the game sends (backgrounds, object
 * texture loads, texture and fill rectangles) and the RDP work they stand for, drawn straight into the game's colour
 * image in N64 RAM, in command order.
 *
 * A C port of StarCraft64-recomp's renderer (native/gfx_core: interpreter.cpp, software.cpp, tmem.cpp), which is
 *
 *   MIT License. Copyright (c) 2026 StarCraft 64 native port contributors
 *   (github.com/n0madic/StarCraft64-recomp; the full text is in LICENSE.StarCraft64-recomp here)
 *
 * Differences from the original, for a 32-bit handheld with an older compiler: C, not C++20; the RDP work is drawn as
 * it is read (the original builds a draw list from a RAM snapshot, then rasterizes it, and refuses a texture load
 * that reads pixels drawn earlier in the same list -- here such a load reads them, as the RDP does); backgrounds are
 * sampled from their source image as they are drawn, not decoded first; and an operation the original refuses is
 * logged once and skipped, so the game goes on.
 *
 * N64 RAM is the recompiler's layout: host-order words, so the byte at a canonical address is at addr ^ 3
 * (hh_rd8/hh_wr16, hh_xram.h). Addresses here are physical (0 .. 8 MB).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hh_xram.h"

#define RAM_SIZE 0x800000u

typedef struct { int r, g, b, a; } Color;
typedef struct {
    unsigned format, size, line, tmem, palette;
    unsigned cms, cmt, masks, maskt, shifts, shiftt;
    int sl, tl, sh, th; /* unsigned 10.2 tile limits */
} Tile;
typedef struct { unsigned address, width, format, size; } Image;
typedef struct { int x0, y0, x1, y1; unsigned field; } Scissor;
typedef struct {
    uint64_t combine;
    uint32_t other_hi, other_lo;
    Color primitive, environment, blend, fog;
    uint32_t fill;
    Scissor scissor;
} State;
typedef struct {
    int x0, y0, x1, y1; /* screen 10.2, exclusive ends */
    int s, t;           /* signed 10.5 */
    int dsdx, dtdy;     /* signed 5.10, COPY already divided by four */
    int flip;
} Rect;

/* a background: its source image, read as it is drawn */
typedef struct {
    Image img;
    unsigned width, height, palette, tlut_mode;
} Background;

static uint8_t sTmem[4096];
static Tile sTiles[8];
static unsigned sSegments[16];
static Image sTexImage, sTarget;
unsigned sc64_s2dex_width;
static int sProfOn; /* SC64_RPROF: this frame is being listed */ /* the width of the colour image sc64_s2dex_run last drew into */
static State sState;
static int sFillSet;
static unsigned sPc;
static unsigned sTargetsUsed; /* the colour image the frame drew into last (sc64_s2dex_target) */

uint64_t sc64_s2dex_pixels; /* pixels written, running total (the PERF line's kpx) */

/* ---- logging: an unsupported operation, once per message --------------------------------------------------------- */
static __thread int tlWorker; /* set while the second core draws a share: warn() keeps quiet there */
static void warn(const char *what, uint32_t hi, uint32_t lo)
{
    static const char *seen[64];
    static unsigned n;
    unsigned i;
    if (tlWorker) return; /* the second core: the game thread's own share logs the same thing */
    for (i = 0; i < n; i++)
        if (seen[i] == what) return;
    if (n < 64) seen[n++] = what;
    fprintf(stderr, "s2dex: %s at PC %08X words %08X %08X (skipped; logged once)\n", what, sPc, (unsigned)hi,
            (unsigned)lo);
}

/* ---- RAM ----------------------------------------------------------------------------------------------------------- */
static int in_ram(uint32_t a, uint32_t n) { return a <= RAM_SIZE && n <= RAM_SIZE - a; }
static unsigned rd8(uint32_t a) { return a < RAM_SIZE ? hh_rd8(a) : 0; }
static unsigned rd16(uint32_t a) { return (rd8(a) << 8) | rd8(a + 1); }
static uint32_t rd32(uint32_t a) { return (uint32_t)rd16(a) << 16 | rd16(a + 2); }
static inline __attribute__((always_inline)) int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int mini(int a, int b) { return a < b ? a : b; }
static int maxi(int a, int b) { return a > b ? a : b; }
/* floor(n / d) for a power-of-two d (every caller's): an arithmetic shift, the same result as the division, without the
 * 64-bit division call it cost on the Mini's 32-bit ARM, several times a pixel */
static inline int floor_div(int64_t n, int d) { return (int)(n >> __builtin_ctz((unsigned)d)); }

/* ---- colours ------------------------------------------------------------------------------------------------------- */
static inline __attribute__((always_inline)) Color rgba16(unsigned v)
{
    Color c;
#define EXP5(x) (((x) << 3) | ((x) >> 2))
    c.r = EXP5((v >> 11) & 31); c.g = EXP5((v >> 6) & 31); c.b = EXP5((v >> 1) & 31); c.a = (v & 1) * 255;
#undef EXP5
    return c;
}
static inline __attribute__((always_inline)) unsigned encode_rgba16(Color c)
{
    return ((clampi(c.r, 0, 255) >> 3) << 11) | ((clampi(c.g, 0, 255) >> 3) << 6) | ((clampi(c.b, 0, 255) >> 3) << 1) |
           (c.a != 0);
}
static Color rgba(int r, int g, int b, int a) { Color c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }
static Color color32(unsigned v) { return rgba(v >> 24, v >> 16 & 255, v >> 8 & 255, v & 255); }

static int decode(unsigned format, unsigned size, unsigned v, Color *out)
{
    if (format == 0 && size == 2) { *out = rgba16(v); return 1; }
    if (format == 0 && size == 3) { *out = color32(v); return 1; }
    if (format == 3) {
        if (size == 0) { unsigned w = v & 14; int i = (w << 4) | (w << 1) | (w >> 2); *out = rgba(i, i, i, (v & 1) * 255); return 1; }
        if (size == 1) { int i = (v >> 4) * 17; *out = rgba(i, i, i, (v & 15) * 17); return 1; }
        if (size == 2) { int i = v >> 8; *out = rgba(i, i, i, v & 255); return 1; }
    }
    if (format == 4 && size <= 1) { int i = size == 0 ? v * 17 : v; *out = rgba(i, i, i, i); return 1; }
    return 0;
}

/* ---- TMEM ---------------------------------------------------------------------------------------------------------- */
static unsigned tmem_palette(unsigned index)
{
    unsigned a = 2048 + (index & 255) * 8;
    return (sTmem[a] << 8) | sTmem[a + 1];
}
static int palette_color(unsigned entry, unsigned mode, Color *out)
{
    unsigned v = tmem_palette(entry);
    if (mode == 2) { *out = rgba16(v); return 1; }
    return decode(3, 2, v, out);
}

static int tmem_load_tlut(const Image *img, unsigned head, unsigned count, int sl, int tl)
{
    uint32_t src;
    unsigned i, bank;
    if (img->size != 2 || head < 256 || head > 511 || count > 512 - head || sl < 0 || tl < 0)
        return 0;
    src = img->address + ((uint32_t)(tl / 4) * img->width + sl / 4) * 2;
    for (i = 0; i < count; i++) {
        const unsigned v = rd16(src + i * 2);
        for (bank = 0; bank < 4; bank++) {
            const unsigned a = (head + i) * 8 + bank * 2;
            sTmem[a] = v >> 8; sTmem[a + 1] = v & 255;
        }
    }
    return 1;
}

static int tmem_load_tile(const Image *img, const Tile *tile, int sl, int tl, int sh, int th)
{
    unsigned w, h, x, y;
    if (sh < sl || th < tl || img->width == 0 || img->size > 3 || sl < 0 || tl < 0)
        return 0;
    w = (sh >> 2) - (sl >> 2) + 1; h = (th >> 2) - (tl >> 2) + 1;
    if (w > 1024 || h > 1024 || (uint64_t)w * h > 1048576) return 0;
    for (y = 0; y < h; y++) {
        const unsigned base = tile->tmem * 8 + y * tile->line * 8, swap = (y & 1) ? 4 : 0;
        for (x = 0; x < w; x++) {
            const uint32_t texel = (uint32_t)((tl >> 2) + y) * img->width + (sl >> 2) + x;
            if (img->size == 3) { /* RG halfwords in bank 0, BA in bank 1; each with the 16-bit stride */
                const unsigned a = ((base + x * 2) ^ swap) & 2047;
                unsigned j;
                for (j = 0; j < 2; j++) {
                    sTmem[(a + j) & 2047] = rd8(img->address + texel * 4 + j);
                    sTmem[2048 + ((a + j) & 2047)] = rd8(img->address + texel * 4 + j + 2);
                }
            } else if (img->size == 0) {
                unsigned v = rd8(img->address + texel / 2);
                const unsigned a = ((base + x / 2) ^ swap) & 4095;
                v = (texel & 1) ? (v & 15) : (v >> 4);
                if (x & 1) sTmem[a] = (sTmem[a] & 240) | v;
                else sTmem[a] = (sTmem[a] & 15) | (v << 4);
            } else {
                const unsigned n = 1u << (img->size - 1);
                unsigned j;
                for (j = 0; j < n; j++)
                    sTmem[((base + x * n + j) ^ swap) & 4095] = rd8(img->address + texel * n + j);
            }
        }
    }
    return 1;
}

static int tmem_fetch(const Tile *tile, int s, int t, unsigned mode, Color *out)
{
    const unsigned base = (tile->tmem + tile->line * (t & 255)) * 8, swap = (t & 1) ? 4 : 0;
    const unsigned mask = tile->format == 2 && (mode == 2 || mode == 3) ? 2047 : 4095;
    unsigned v;
    if (tile->size == 3) {
        const unsigned a = ((base + s * 2) ^ swap) & 2047;
        v = (unsigned)sTmem[a] << 24 | (unsigned)sTmem[(a + 1) & 2047] << 16 | (unsigned)sTmem[2048 + a] << 8 |
            sTmem[2048 + ((a + 1) & 2047)];
    } else if (tile->size == 0) {
        /* the wrapped unsigned address, so a negative odd S rounds down as in TMEM */
        const unsigned off = (uint32_t)s >> 1;
        v = sTmem[((base + off) ^ swap) & mask];
        v = (s & 1) ? (v & 15) : (v >> 4);
    } else {
        const unsigned n = 1u << (tile->size - 1), a = ((base + s * n) ^ swap) & mask;
        v = sTmem[a];
        if (n == 2) v = (v << 8) | sTmem[(a + 1) & 4095];
    }
    if (tile->format == 2) {
        if (tile->size > 1 || (mode != 2 && mode != 3)) return 0;
        return palette_color(tile->size == 0 ? tile->palette * 16 + v : v, mode, out);
    }
    return decode(tile->format, tile->size, v, out);
}

static int source_texel(const Image *img, unsigned x, unsigned y, unsigned pal, unsigned mode, Color *out)
{
    const uint32_t pos = y * img->width + x;
    unsigned v;
    if (img->size == 0) { v = rd8(img->address + pos / 2); v = (pos & 1) ? v & 15 : v >> 4; }
    else if (img->size == 1) v = rd8(img->address + pos);
    else if (img->size == 2) v = rd16(img->address + pos * 2);
    else v = rd32(img->address + pos * 4);
    if (img->format == 2) {
        if (img->size > 1 || (mode != 2 && mode != 3)) return 0;
        return palette_color(img->size == 0 ? pal * 16 + v : v, mode, out);
    }
    return decode(img->format, img->size, v, out);
}

/* ---- sampling ------------------------------------------------------------------------------------------------------ */
static inline __attribute__((always_inline)) int tex_address(int value, unsigned mask, unsigned mode, int maximum, int copy)
{
    int coord;
    if (!copy && ((mode & 2) || mask == 0)) value = clampi(value, 0, maximum * 32);
    coord = floor_div(value, 32);
    if (mask) {
        const unsigned bit = mask < 10 ? mask : 10;
        if ((mode & 1) && ((coord >> bit) & 1)) coord = ~coord;
        coord &= ((1u << mask) - 1) & 1023;
    }
    return coord;
}
static inline __attribute__((always_inline)) int shifted(int v, unsigned shift)
{
    v = (int16_t)v;
    if (shift <= 10) return floor_div(v, 1 << shift);
    return (int16_t)(v * (1 << (16 - shift)));
}

/* what a rectangle samples: a tile of TMEM, or a background image */
typedef struct {
    int background;
    Tile tile;
    unsigned tlut_mode;
    Background bg;
} Source;

static int fetch(const Source *src, int s, int t, int copy, Color *out)
{
    if (src->background) {
        int x = floor_div(s, 32), y = floor_div(t, 32);
        if ((unsigned)x >= src->bg.width) x = (x % (int)src->bg.width + (int)src->bg.width) % (int)src->bg.width;
        if ((unsigned)y >= src->bg.height) y = (y % (int)src->bg.height + (int)src->bg.height) % (int)src->bg.height;
        return source_texel(&src->bg.img, (unsigned)x, (unsigned)y, src->bg.palette, src->bg.tlut_mode, out);
    }
    return tmem_fetch(&src->tile, tex_address(s, src->tile.masks, src->tile.cms, (src->tile.sh - src->tile.sl) / 4, copy),
                      tex_address(t, src->tile.maskt, src->tile.cmt, (src->tile.th - src->tile.tl) / 4, copy),
                      src->tlut_mode, out);
}

static int sample(const Source *src, int s, int t, int filter, int copy, Color *out)
{
    Color c, a, b, d;
    int fs, ft, wa, wb, wd;
    if (!src->background) {
        s = shifted(s, src->tile.shifts) - src->tile.sl * 8;
        t = shifted(t, src->tile.shiftt) - src->tile.tl * 8;
    }
    if (!fetch(src, s, t, copy, &c)) return 0;
    if (!filter) { *out = c; return 1; }
    /* the RDP's three-point interpolation, in 5-bit fractions */
    fs = s - floor_div(s, 32) * 32; ft = t - floor_div(t, 32) * 32;
    if (fs + ft < 32) {
        a = c;
        if (!fetch(src, s + 32, t, copy, &b) || !fetch(src, s, t + 32, copy, &d)) return 0;
        wa = 32 - fs - ft; wb = fs; wd = ft;
    } else {
        if (!fetch(src, s + 32, t + 32, copy, &a) || !fetch(src, s, t + 32, copy, &b) || !fetch(src, s + 32, t, copy, &d))
            return 0;
        wa = fs + ft - 32; wb = 32 - fs; wd = 32 - ft;
    }
    out->r = (a.r * wa + b.r * wb + d.r * wd + 16) / 32;
    out->g = (a.g * wa + b.g * wb + d.g * wd + 16) / 32;
    out->b = (a.b * wa + b.b * wb + d.b * wd + 16) / 32;
    out->a = (a.a * wa + b.a * wb + d.a * wd + 16) / 32;
    return 1;
}

/* ---- the colour combiner (one cycle; angrylion combiner.c's input tables) ---------------------------------------- */
static int channel(Color c, unsigned i) { return i == 0 ? c.r : i == 1 ? c.g : i == 2 ? c.b : c.a; }
/* kind: 0 subtract A, 1 subtract B, 2 multiply C, 3 add D; -1: an input this model does not have */
static int cc_rgb(unsigned code, unsigned lane, unsigned kind, Color tex, const State *st)
{
    if (code == 1 || code == 2) return channel(tex, lane);
    if (code == 3) return channel(st->primitive, lane);
    if (code == 4) return 0; /* rectangle shade: zero */
    if (code == 5) return channel(st->environment, lane);
    if (code == 0) return -1;
    switch (kind) {
    case 0: return code == 6 ? 256 : code == 7 ? -1 : 0;
    case 1: return code == 6 || code == 7 ? -1 : 0;
    case 2:
        if (code == 8 || code == 9) return tex.a;
        if (code == 10) return st->primitive.a;
        if (code == 11) return 0;
        if (code == 12) return st->environment.a;
        if (code <= 15) return -1;
        return 0;
    default: return code == 6 ? 256 : 0;
    }
}
static int cc_alpha(unsigned code, int mul, Color tex, const State *st)
{
    if (code == 1 || code == 2) return tex.a;
    if (code == 3) return st->primitive.a;
    if (code == 5) return st->environment.a;
    if (code == 6 && !mul) return 256;
    if (code == 0 || (code == 6 && mul)) return -1;
    return 0;
}
static inline __attribute__((always_inline)) int cc_calc(int a, int b, int c, int d) { return clampi(((a - b) * c + d * 256 + 128) >> 8, 0, 255); }

static int combine(Color tex, const State *st, Color *out)
{
    const unsigned hi = (unsigned)(st->combine >> 32), lo = (unsigned)st->combine;
    const unsigned a = hi >> 5 & 15, b = lo >> 24 & 15, c = hi & 31, d = lo >> 6 & 7;
    const unsigned aa = lo >> 21 & 7, ab = lo >> 3 & 7, ac = lo >> 18 & 7, ad = lo & 7;
    int v[3], i, av, x, y, z, w;
    for (i = 0; i < 3; i++) {
        const int cv = cc_rgb(c, i, 2, tex, st), dv = cc_rgb(d, i, 3, tex, st);
        if (cv < 0 || dv < 0) return 0;
        if (cv) {
            const int av2 = cc_rgb(a, i, 0, tex, st), bv = cc_rgb(b, i, 1, tex, st);
            if (av2 < 0 || bv < 0) return 0;
            v[i] = cc_calc(av2, bv, cv, dv);
        } else {
            v[i] = clampi(dv, 0, 255);
        }
    }
    out->r = v[0]; out->g = v[1]; out->b = v[2];
    av = cc_alpha(ac, 1, tex, st); w = cc_alpha(ad, 0, tex, st);
    if (av < 0 || w < 0) return 0;
    if (av) {
        x = cc_alpha(aa, 0, tex, st); y = cc_alpha(ab, 0, tex, st);
        if (x < 0 || y < 0) return 0;
        z = cc_calc(x, y, av, w);
    } else {
        z = clampi(w, 0, 255);
    }
    out->a = z;
    return 1;
}

static inline __attribute__((always_inline)) void dither(Color *c, unsigned mode, int x, int y)
{
    static const int magic[16] = { 0, 6, 1, 7, 4, 2, 5, 3, 3, 5, 2, 4, 7, 1, 6, 0 };
    static const int bayer[16] = { 0, 4, 1, 5, 4, 0, 5, 1, 3, 7, 2, 6, 7, 3, 6, 2 };
    int v;
    if (mode == 3 || mode == 2) return; /* none; noise dither is not modelled (the original refuses it) */
    v = (mode == 0 ? magic : bayer)[(y & 3) * 4 + (x & 3)];
    if ((c->r & 7) > v) c->r = mini(255, (c->r & 248) + 8);
    if ((c->g & 7) > v) c->g = mini(255, (c->g & 248) + 8);
    if ((c->b & 7) > v) c->b = mini(255, (c->b & 248) + 8);
}

/* COPY's alpha compare into a 16-bit target tests bit 0 of the raw 16-bit texel or TLUT entry */
static int copy_alpha_bit(const Source *src, unsigned tlut, Color c, int *bit)
{
    const int palette = tlut == 2 || tlut == 3;
    const unsigned format = src->background ? src->bg.img.format : src->tile.format;
    const unsigned size = src->background ? src->bg.img.size : src->tile.size;
    if (format == 2 && palette) { *bit = tlut == 2 ? c.a != 0 : (c.a & 1) != 0; return 1; }
    if (!palette && size == 2 && format == 0) { *bit = c.a != 0; return 1; }
    if (!palette && size == 2 && format == 3) { *bit = (c.a & 1) != 0; return 1; }
    return 0;
}

static inline __attribute__((always_inline)) Color blend(Color color, Color memory, const State *st)
{
    const unsigned lo = st->other_lo;
    unsigned p, a, m, b;
    Color first, second, out;
    int weight, weight2;
    if (!(lo & (1u << 14))) return color;
    p = lo >> 30 & 3; a = lo >> 26 & 3; m = lo >> 22 & 3; b = lo >> 18 & 3;
    first = p == 0 ? color : p == 1 ? memory : p == 2 ? st->blend : st->fog;
    second = m == 0 ? color : m == 1 ? memory : m == 2 ? st->blend : st->fog;
    weight = a == 0 ? color.a : a == 1 ? st->fog.a : 0;
    weight2 = b == 0 ? 255 - weight : b == 1 ? memory.a : b == 2 ? 255 : 0;
    if (weight == 255) return first;
#define BV(x, y) clampi(((x) * (weight >> 3) + (y) * ((weight2 >> 3) + 1)) >> 5, 0, 255)
    out.r = BV(first.r, second.r); out.g = BV(first.g, second.g); out.b = BV(first.b, second.b); out.a = color.a;
#undef BV
    return out;
}

/* ---- rasterization ------------------------------------------------------------------------------------------------- */
#define COMBINE_SHADE_ONLY 0xfcfffffffffdf6fbULL /* the combiner that draws the rectangle's (zero) shade */

/* A rectangle's rows, in shares: everything the rows read is fixed before they start (the state, the palette LUT, the
 * constant colour), each share writes only its own rows and keeps its own cache and counters, so the Mini's second core
 * can draw the bottom half while this core draws the top (kit miyoo_worker.h) with the same picture pixel for pixel. */
enum { ROWS_GENERIC, ROWS_FILL, ROWS_CONSTANT, ROWS_BGPAL, ROWS_FAST };
typedef struct { uint32_t key; uint16_t val; } CacheEnt;
typedef struct {
    const Rect *r;
    const Source *src;
    unsigned cycle, tlut, kind;
    int x0, x1, ya, yb;
    Color cconst;    /* ROWS_CONSTANT */
    int dith;        /* ROWS_CONSTANT, ROWS_BGPAL: ordered dither on */
    CacheEnt *cache; /* ROWS_CONSTANT: this share's own */
    uint64_t pixels;
} RowJob;

static CacheEnt sCache[2][4096]; /* the constant-colour results, one per share */
/* ROWS_BGPAL: per palette index, set up before the shares start */
static Color sPalLut[256];
static uint8_t sPalSkip[256], sPalFixed[256];
static uint16_t sPalEnc[256];


static void rows_bgpal(RowJob *j)
{
    const State *st = &sState;
    const Rect *r = j->r;
    const Image *img = &j->src->bg.img;
    const unsigned dmode = st->other_hi >> 6 & 3, w = j->src->bg.width, h = j->src->bg.height;
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        const int dy = y - r->y0 / 4;
        const int t = r->t + floor_div((int64_t)dy * r->dtdy, 32);
        int ty = floor_div(t, 32);
        uint32_t tbase;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        if ((unsigned)ty >= h) ty = (ty % (int)h + (int)h) % (int)h;
        tbase = (uint32_t)ty * img->width;
        for (x = j->x0; x < j->x1; x++) {
            const uint32_t a = row + (uint32_t)x * 2;
            const int dx = x - r->x0 / 4;
            const int s = r->s + floor_div((int64_t)dx * r->dsdx, 32);
            int tx = floor_div(s, 32);
            unsigned v;
            if ((unsigned)tx >= w) tx = (tx % (int)w + (int)w) % (int)w;
            if (img->size == 1) v = rd8(img->address + tbase + (uint32_t)tx);
            else { const uint32_t pos = tbase + (uint32_t)tx;
                   v = rd8(img->address + pos / 2); v = (pos & 1) ? v & 15 : v >> 4; }
            if (sPalSkip[v]) continue;
            if (j->cycle == 2 || (sPalFixed[v] && !j->dith)) {
                hh_wr16(a, sPalEnc[v]);
            } else {
                Color c = sPalLut[v], memory = rgba16(hh_rd16(a));
                memory.r &= 248; memory.g &= 248; memory.b &= 248;
                c = blend(c, memory, st);
                dither(&c, dmode, x, y);
                c.a = 255;
                hh_wr16(a, (uint16_t)encode_rgba16(c));
            }
        }
        j->pixels += (uint64_t)(j->x1 - j->x0);
    }
}

/* The fast path for the palette backgrounds (CI4/CI8, point sampled, not flipped), COPY and 1-cycle: the texel's
 * colour, combined, and its alpha tests depend only on the palette index, so they are worked out once per index; only
 * the blend with the framebuffer and the dither stay per pixel. The same arithmetic as the general path. 0: not this
 * case (the general path draws it). */
static int setup_bgpal(const Rect *r, const Source *src, unsigned cycle, RowJob *j)
{
    const State *st = &sState;
    const Image *img = &src->bg.img;
    const unsigned lo = st->other_lo, dmode = st->other_hi >> 6 & 3, tlut = (st->other_hi >> 14) & 3;
    const unsigned n = img->size == 0 ? 16 : 256, w = src->bg.width, h = src->bg.height;
    const int blend_on = (lo & (1u << 14)) != 0, dith = cycle == 0 && dmode < 2;
    unsigned i;
    if (img->format != 2 || img->size > 1 || (src->bg.tlut_mode != 2 && src->bg.tlut_mode != 3) || r->flip || !w || !h)
        return 0;
    if (cycle == 0 && (st->other_hi & (1u << 13))) return 0; /* filtered */
    for (i = 0; i < n; i++) {
        Color c;
        if (!palette_color(img->size == 0 ? src->bg.palette * 16 + i : i, src->bg.tlut_mode, &c)) return 0;
        sPalSkip[i] = 0;
        if (cycle == 2) {
            if (lo & 1) {
                int bit;
                if (!copy_alpha_bit(src, tlut, c, &bit)) return 0;
                sPalSkip[i] = !bit;
            }
            sPalEnc[i] = (uint16_t)encode_rgba16(c);
            sPalFixed[i] = 1;
        } else {
            if (!combine(c, st, &c)) return 0;
            if ((lo & (1u << 12)) && c.a < 32) sPalSkip[i] = 1;
            if ((lo & 1) && c.a < st->blend.a) sPalSkip[i] = 1;
            /* the blend's result without the framebuffer: blending off, or full weight on a first input that is not
             * the framebuffer */
            {
                const unsigned p = lo >> 30 & 3, a = lo >> 26 & 3;
                const int weight = a == 0 ? c.a : a == 1 ? st->fog.a : 0;
                sPalFixed[i] = !blend_on || (weight == 255 && p != 1);
            }
            sPalLut[i] = c;
            if (sPalFixed[i] && !dith) {
                Color o = blend(c, rgba(0, 0, 0, 0), st);
                o.a = 255;
                sPalEnc[i] = (uint16_t)encode_rgba16(o);
            }
        }
    }
    j->kind = ROWS_BGPAL;
    j->dith = dith;
    return 1;
}

static void rows_fill(RowJob *j)
{
    const State *st = &sState;
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        for (x = j->x0; x < j->x1; x++) { /* FILL: the raw halfword by address parity */
            const uint32_t a = row + (uint32_t)x * 2;
            hh_wr16(a, (uint16_t)(a & 2 ? st->fill : st->fill >> 16));
        }
        j->pixels += (uint64_t)(j->x1 - j->x0);
    }
}

/* a constant colour (the shade-only rectangle): each pixel's result depends only on the framebuffer value under it and
 * the dither position, so the whole pipeline runs once per distinct pair */
static void rows_constant(RowJob *j)
{
    const State *st = &sState;
    CacheEnt *const cache = j->cache;
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        const int dpos = j->dith ? (y & 3) * 4 : 0;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        for (x = j->x0; x < j->x1; x++) {
            const uint32_t a = row + (uint32_t)x * 2;
            const uint16_t m = hh_rd16(a);
            const uint32_t key = ((uint32_t)m << 4 | (uint32_t)(j->dith ? dpos + (x & 3) : 0)) + 1;
            const unsigned slot = (key * 2654435761u) >> 20;
            if (cache[slot].key != key) {
                Color memory = rgba16(m), c = j->cconst;
                memory.r &= 248; memory.g &= 248; memory.b &= 248;
                c = blend(c, memory, st);
                dither(&c, st->other_hi >> 6 & 3, x, y);
                c.a = 255;
                cache[slot].key = key;
                cache[slot].val = (uint16_t)encode_rgba16(c);
            }
            if (cache[slot].val != m) hh_wr16(a, cache[slot].val);
        }
        j->pixels += (uint64_t)(j->x1 - j->x0);
    }
}

static void rows_generic(RowJob *j)
{
    const State *st = &sState;
    const Rect *r = j->r;
    const Source *src = j->src;
    const unsigned cycle = j->cycle, tlut = j->tlut;
    const int filter = cycle == 0 && (st->other_hi & (1u << 13));
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        for (x = j->x0; x < j->x1; x++) {
            const uint32_t a = row + (uint32_t)x * 2;
            const int dx = x - r->x0 / 4, dy = y - r->y0 / 4;
            const int s = r->s + floor_div((int64_t)(r->flip ? dy : dx) * r->dsdx, 32);
            const int t = r->t + floor_div((int64_t)(r->flip ? dx : dy) * r->dtdy, 32);
            Color c = rgba(0, 0, 0, 0), memory;
            if (!(st->combine == COMBINE_SHADE_ONLY && cycle == 0)) {
                if (!sample(src, s, t, filter, cycle == 2, &c)) {
                    warn("texture format the renderer does not decode", src->tile.format, src->tile.size);
                    return;
                }
            }
            if (cycle == 0 && !combine(c, st, &c)) {
                warn("combiner input the renderer does not model", (uint32_t)(st->combine >> 32), (uint32_t)st->combine);
                return;
            }
            if (cycle == 0 && (st->other_lo & (1u << 12)) && c.a < 32) continue;
            if (st->other_lo & 1) {
                if (cycle == 2) {
                    int bit;
                    if (!copy_alpha_bit(src, tlut, c, &bit)) { warn("COPY alpha compare texel", 0, 0); return; }
                    if (!bit) continue;
                } else if (c.a < st->blend.a) {
                    continue;
                }
            }
            memory = rgba16(hh_rd16(a));
            /* framebuffer reads zero-extend the five bits; TMEM fetches replicate them */
            memory.r &= 248; memory.g &= 248; memory.b &= 248;
            if (cycle == 0) {
                c = blend(c, memory, st);
                dither(&c, st->other_hi >> 6 & 3, x, y);
                c.a = 255;
            }
            hh_wr16(a, (uint16_t)encode_rgba16(c));
            j->pixels++;
        }
    }
}


/* ---- the fast general path: a rectangle's texture decoded once, its combiner's inputs chosen once ------------------- */
/* An operand of the compiled combiner: a constant, the texel's channel of the lane, or the texel's alpha */
enum { OP_K, OP_LANE, OP_TEXA };
typedef struct { uint8_t kind; int16_t k[3]; } Operand; /* k: per lane (rgb) or k[0] (alpha) */
typedef struct { Operand a[3], b[3], c[3], d[3]; Operand aa, ab, ac, ad; } Compiled;

static int operand_rgb(unsigned code, unsigned kind, const State *st, Operand *o)
{
    unsigned i;
    o->kind = OP_K;
    if (code == 1 || code == 2) { o->kind = OP_LANE; return 1; }
    if (kind == 2 && (code == 8 || code == 9)) { o->kind = OP_TEXA; return 1; }
    for (i = 0; i < 3; i++) {
        const Color z = rgba(0, 0, 0, 0);
        const int v = cc_rgb(code, i, kind, z, st); /* not a texel input: the same for every texel */
        if (v < 0) return 0;
        o->k[i] = (int16_t)v;
    }
    return 1;
}
static int operand_alpha(unsigned code, int mul, const State *st, Operand *o)
{
    const Color z = rgba(0, 0, 0, 0);
    int v;
    o->kind = OP_K;
    if (code == 1 || code == 2) { o->kind = OP_TEXA; return 1; }
    v = cc_alpha(code, mul, z, st);
    if (v < 0) return 0;
    o->k[0] = o->k[1] = o->k[2] = (int16_t)v;
    return 1;
}
/* 0: an input the model does not have, which the general path reports (and stops at) */
static int compile_combiner(const State *st, Compiled *cc)
{
    const unsigned hi = (unsigned)(st->combine >> 32), lo = (unsigned)st->combine;
    const unsigned a = hi >> 5 & 15, b = lo >> 24 & 15, c = hi & 31, d = lo >> 6 & 7;
    const unsigned aa = lo >> 21 & 7, ab = lo >> 3 & 7, ac = lo >> 18 & 7, ad = lo & 7;
    unsigned i;
    for (i = 0; i < 3; i++) {
        if (!operand_rgb(a, 0, st, &cc->a[i]) || !operand_rgb(b, 1, st, &cc->b[i]) || !operand_rgb(c, 2, st, &cc->c[i]) ||
            !operand_rgb(d, 3, st, &cc->d[i]))
            return 0;
    }
    return operand_alpha(ac, 1, st, &cc->ac) && operand_alpha(ad, 0, st, &cc->ad) && operand_alpha(aa, 0, st, &cc->aa) &&
           operand_alpha(ab, 0, st, &cc->ab);
}
static inline int op_val(const Operand *o, unsigned lane, int tl, int ta)
{
    return o->kind == OP_K ? o->k[lane] : o->kind == OP_LANE ? tl : ta;
}
/* the same as combine() for a compiled combiner (cc_calc with C = 0 is the clamp of D, combine()'s other branch) */
static inline Color combine_fast(const Compiled *cc, Color t)
{
    Color o;
    const int tl[3] = { t.r, t.g, t.b };
    int i, v[3];
    for (i = 0; i < 3; i++)
        v[i] = cc_calc(op_val(&cc->a[i], i, tl[i], t.a), op_val(&cc->b[i], i, tl[i], t.a), op_val(&cc->c[i], i, tl[i], t.a),
                       op_val(&cc->d[i], i, tl[i], t.a));
    o.r = v[0]; o.g = v[1]; o.b = v[2];
    o.a = cc_calc(op_val(&cc->aa, 0, 0, t.a), op_val(&cc->ab, 0, 0, t.a), op_val(&cc->ac, 0, 0, t.a), op_val(&cc->ad, 0, 0, t.a));
    return o;
}

#define GRID_MAX 65536
static Color sGrid[GRID_MAX]; /* a tile's texels, decoded: [ct * gw + cs] over the wrapped/clamped coordinates */
static Color sBgLut[256];     /* a palette background's colours */
typedef struct {
    int tile, gw, gh;  /* tile: grid sizes; else a palette background */
    int filter, copy, compiled;
    Compiled cc;
} Fast;
static Fast sFastJob;

static int setup_fast(const Source *src, unsigned cycle, int64_t pixels)
{
    const State *st = &sState;
    Fast *f = &sFastJob;
    f->filter = cycle == 0 && (st->other_hi & (1u << 13));
    f->copy = cycle == 2;
    f->compiled = 0;
    if (cycle == 0) {
        if (!compile_combiner(st, &f->cc)) return 0;
        f->compiled = 1;
    }
    if (src->background) {
        const Image *img = &src->bg.img;
        const unsigned n = img->size == 0 ? 16 : 256;
        unsigned i;
        if (img->format != 2 || img->size > 1 || (src->bg.tlut_mode != 2 && src->bg.tlut_mode != 3) || !src->bg.width ||
            !src->bg.height)
            return 0;
        for (i = 0; i < n; i++)
            if (!palette_color(img->size == 0 ? src->bg.palette * 16 + i : i, src->bg.tlut_mode, &sBgLut[i])) return 0;
        f->tile = 0;
        return 1;
    } else {
        const Tile *t = &src->tile;
        const int maxs = (t->sh - t->sl) / 4, maxt = (t->th - t->tl) / 4;
        int gw, gh, cs, ct;
        /* the coordinates tex_address can give: the mask's range, or 0..max when clamped (COPY with no mask does not
         * clamp: unbounded, the general path) */
        if (t->masks) gw = 1 << (t->masks < 10 ? t->masks : 10); else if (!f->copy) gw = maxs + 1; else return 0;
        if (t->maskt) gh = 1 << (t->maskt < 10 ? t->maskt : 10); else if (!f->copy) gh = maxt + 1; else return 0;
        if (gw <= 0 || gh <= 0 || (int64_t)gw * gh > GRID_MAX) return 0;
        if ((int64_t)gw * gh > 2 * pixels) return 0; /* decoding all of it would cost more than drawing */
        for (ct = 0; ct < gh; ct++)
            for (cs = 0; cs < gw; cs++)
                if (!tmem_fetch(t, cs, ct, src->tlut_mode, &sGrid[ct * gw + cs])) return 0;
        f->tile = 1; f->gw = gw; f->gh = gh;
        return 1;
    }
}

static inline Color fast_fetch(const Fast *f, const Source *src, int s, int t)
{
    if (f->tile) {
        const Tile *tl = &src->tile;
        const int cs = tex_address(s, tl->masks, tl->cms, (tl->sh - tl->sl) / 4, f->copy);
        const int ct = tex_address(t, tl->maskt, tl->cmt, (tl->th - tl->tl) / 4, f->copy);
        return sGrid[ct * f->gw + cs];
    } else {
        const Image *img = &src->bg.img;
        int x = floor_div(s, 32), y = floor_div(t, 32);
        uint32_t pos;
        unsigned v;
        if ((unsigned)x >= src->bg.width) x = (x % (int)src->bg.width + (int)src->bg.width) % (int)src->bg.width;
        if ((unsigned)y >= src->bg.height) y = (y % (int)src->bg.height + (int)src->bg.height) % (int)src->bg.height;
        pos = (uint32_t)y * img->width + (uint32_t)x;
        if (img->size == 1) v = rd8(img->address + pos);
        else { v = rd8(img->address + pos / 2); v = (pos & 1) ? v & 15 : v >> 4; }
        return sBgLut[v];
    }
}
/* sample() with the decoded texels */
static inline Color fast_sample(const Fast *f, const Source *src, int s, int t)
{
    Color c, a, b, d, out;
    int fs, ft, wa, wb, wd;
    if (!src->background) {
        s = shifted(s, src->tile.shifts) - src->tile.sl * 8;
        t = shifted(t, src->tile.shiftt) - src->tile.tl * 8;
    }
    c = fast_fetch(f, src, s, t);
    if (!f->filter) return c;
    fs = s & 31; ft = t & 31; /* s - floor(s / 32) * 32 */
    if (fs + ft < 32) {
        a = c; b = fast_fetch(f, src, s + 32, t); d = fast_fetch(f, src, s, t + 32);
        wa = 32 - fs - ft; wb = fs; wd = ft;
    } else {
        a = fast_fetch(f, src, s + 32, t + 32); b = fast_fetch(f, src, s, t + 32); d = fast_fetch(f, src, s + 32, t);
        wa = fs + ft - 32; wb = 32 - fs; wd = 32 - ft;
    }
    out.r = (a.r * wa + b.r * wb + d.r * wd + 16) / 32;
    out.g = (a.g * wa + b.g * wb + d.g * wd + 16) / 32;
    out.b = (a.b * wa + b.b * wb + d.b * wd + 16) / 32;
    out.a = (a.a * wa + b.a * wb + d.a * wd + 16) / 32;
    return out;
}

/* rows_fast for a rectangle that is not flipped: T is the same along a row, so its half of the texel addressing (the
 * wrapped/clamped rows of both filter taps) is worked out once a row; per pixel only S's half. The same taps, weights
 * and arithmetic as fast_sample. */
static void rows_fast_rows(RowJob *j)
{
    const State *st = &sState;
    const Fast *f = &sFastJob;
    const Rect *r = j->r;
    const Source *src = j->src;
    const Tile *tl = &src->tile;
    const Image *img = &src->bg.img;
    const unsigned cycle = j->cycle, tlut = j->tlut, dmode = st->other_hi >> 6 & 3;
    const int atest = cycle == 0 && (st->other_lo & (1u << 12)), acmp = (st->other_lo & 1) != 0;
    const int maxs = (tl->sh - tl->sl) / 4, maxt = (tl->th - tl->tl) / 4;
    const unsigned bw = src->bg.width, bh = src->bg.height;
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        const int dy = y - r->y0 / 4;
        int t = r->t + floor_div((int64_t)dy * r->dtdy, 32), ft;
        const Color *g0 = NULL, *g1 = NULL;
        uint32_t b0 = 0, b1 = 0;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        if (f->tile) {
            t = shifted(t, tl->shiftt) - tl->tl * 8;
            g0 = sGrid + tex_address(t, tl->maskt, tl->cmt, maxt, f->copy) * f->gw;
            g1 = sGrid + tex_address(t + 32, tl->maskt, tl->cmt, maxt, f->copy) * f->gw;
        } else {
            int y0 = floor_div(t, 32), y1 = floor_div(t + 32, 32);
            if ((unsigned)y0 >= bh) y0 = (y0 % (int)bh + (int)bh) % (int)bh;
            if ((unsigned)y1 >= bh) y1 = (y1 % (int)bh + (int)bh) % (int)bh;
            b0 = (uint32_t)y0 * img->width; b1 = (uint32_t)y1 * img->width;
        }
        ft = t & 31;
        for (x = j->x0; x < j->x1; x++) {
            const uint32_t a = row + (uint32_t)x * 2;
            const int dx = x - r->x0 / 4;
            int s = r->s + floor_div((int64_t)dx * r->dsdx, 32);
            Color c, memory;
            if (f->tile) {
                int c0, c1;
                s = shifted(s, tl->shifts) - tl->sl * 8;
                c0 = tex_address(s, tl->masks, tl->cms, maxs, f->copy);
                if (!f->filter) {
                    c = g0[c0];
                } else {
                    const int fs = s & 31;
                    Color ta, tb, td;
                    int wa, wb, wd;
                    c1 = tex_address(s + 32, tl->masks, tl->cms, maxs, f->copy);
                    if (fs + ft < 32) { ta = g0[c0]; tb = g0[c1]; td = g1[c0]; wa = 32 - fs - ft; wb = fs; wd = ft; }
                    else { ta = g1[c1]; tb = g1[c0]; td = g0[c1]; wa = fs + ft - 32; wb = 32 - fs; wd = 32 - ft; }
                    c.r = (ta.r * wa + tb.r * wb + td.r * wd + 16) / 32;
                    c.g = (ta.g * wa + tb.g * wb + td.g * wd + 16) / 32;
                    c.b = (ta.b * wa + tb.b * wb + td.b * wd + 16) / 32;
                    c.a = (ta.a * wa + tb.a * wb + td.a * wd + 16) / 32;
                }
            } else {
#define BGTEX(base, xx) (img->size == 1 ? sBgLut[rd8(img->address + (base) + (uint32_t)(xx))] \
        : sBgLut[((base) + (uint32_t)(xx)) & 1 ? rd8(img->address + ((base) + (uint32_t)(xx)) / 2) & 15 \
                                               : rd8(img->address + ((base) + (uint32_t)(xx)) / 2) >> 4])
                int x0 = floor_div(s, 32);
                if ((unsigned)x0 >= bw) x0 = (x0 % (int)bw + (int)bw) % (int)bw;
                if (!f->filter) {
                    c = BGTEX(b0, x0);
                } else {
                    const int fs = s & 31;
                    int x1 = floor_div(s + 32, 32), wa, wb, wd;
                    Color ta, tb, td;
                    if ((unsigned)x1 >= bw) x1 = (x1 % (int)bw + (int)bw) % (int)bw;
                    if (fs + ft < 32) { ta = BGTEX(b0, x0); tb = BGTEX(b0, x1); td = BGTEX(b1, x0); wa = 32 - fs - ft; wb = fs; wd = ft; }
                    else { ta = BGTEX(b1, x1); tb = BGTEX(b1, x0); td = BGTEX(b0, x1); wa = fs + ft - 32; wb = 32 - fs; wd = 32 - ft; }
                    c.r = (ta.r * wa + tb.r * wb + td.r * wd + 16) / 32;
                    c.g = (ta.g * wa + tb.g * wb + td.g * wd + 16) / 32;
                    c.b = (ta.b * wa + tb.b * wb + td.b * wd + 16) / 32;
                    c.a = (ta.a * wa + tb.a * wb + td.a * wd + 16) / 32;
                }
#undef BGTEX
            }
            if (cycle == 0) c = combine_fast(&f->cc, c);
            if (atest && c.a < 32) continue;
            if (acmp) {
                if (cycle == 2) {
                    int bit;
                    if (!copy_alpha_bit(src, tlut, c, &bit)) { warn("COPY alpha compare texel", 0, 0); return; }
                    if (!bit) continue;
                } else if (c.a < st->blend.a) {
                    continue;
                }
            }
            if (cycle == 0) {
                memory = rgba16(hh_rd16(a));
                memory.r &= 248; memory.g &= 248; memory.b &= 248;
                c = blend(c, memory, st);
                dither(&c, dmode, x, y);
                c.a = 255;
            }
            hh_wr16(a, (uint16_t)encode_rgba16(c));
            j->pixels++;
        }
    }
}

static void rows_fast(RowJob *j)
{
    if (!j->r->flip) { rows_fast_rows(j); return; }
    const State *st = &sState;
    const Fast *f = &sFastJob;
    const Rect *r = j->r;
    const Source *src = j->src;
    const unsigned cycle = j->cycle, tlut = j->tlut, dmode = st->other_hi >> 6 & 3;
    const int atest = cycle == 0 && (st->other_lo & (1u << 12)), acmp = (st->other_lo & 1) != 0;
    int x, y;
    for (y = j->ya; y < j->yb; y++) {
        const uint32_t row = sTarget.address + (uint32_t)y * sTarget.width * 2;
        if (!in_ram(row + (uint32_t)j->x0 * 2, (uint32_t)(j->x1 - j->x0) * 2)) { warn("framebuffer outside RAM", row, 0); return; }
        for (x = j->x0; x < j->x1; x++) {
            const uint32_t a = row + (uint32_t)x * 2;
            const int dx = x - r->x0 / 4, dy = y - r->y0 / 4;
            const int s = r->s + floor_div((int64_t)(r->flip ? dy : dx) * r->dsdx, 32);
            const int t = r->t + floor_div((int64_t)(r->flip ? dx : dy) * r->dtdy, 32);
            Color c = fast_sample(f, src, s, t), memory;
            if (cycle == 0) c = combine_fast(&f->cc, c);
            if (atest && c.a < 32) continue;
            if (acmp) {
                if (cycle == 2) {
                    int bit;
                    if (!copy_alpha_bit(src, tlut, c, &bit)) { warn("COPY alpha compare texel", 0, 0); return; }
                    if (!bit) continue;
                } else if (c.a < st->blend.a) {
                    continue;
                }
            }
            if (cycle == 0) {
                memory = rgba16(hh_rd16(a));
                memory.r &= 248; memory.g &= 248; memory.b &= 248;
                c = blend(c, memory, st);
                dither(&c, dmode, x, y);
                c.a = 255;
            }
            hh_wr16(a, (uint16_t)encode_rgba16(c));
            j->pixels++;
        }
    }
}

static void rows_run(RowJob *j)
{
    switch (j->kind) {
    case ROWS_FILL: rows_fill(j); break;
    case ROWS_CONSTANT: rows_constant(j); break;
    case ROWS_BGPAL: rows_bgpal(j); break;
    case ROWS_FAST: rows_fast(j); break;
    default: rows_generic(j); break;
    }
}

/* Whether a rectangle's rows can be drawn in two shares at once: not when it reads an image in the memory it writes.
 * StarCraft 64 expands its 8-bit map into the second half of the very frame buffer it draws to; top to bottom, as the
 * RDP draws, every source row is read before it is overwritten, but the second core's bottom share overwrote the
 * source while the top share still needed it (noise over the top of the screen, black menus). */
static int rows_splittable(const RowJob *j)
{
    if (j->src != NULL && j->src->background) {
        const Image *img = &j->src->bg.img;
        const uint32_t bpp_num = img->size == 0 ? 1 : img->size == 1 ? 2 : img->size == 2 ? 4 : 8; /* half-bytes */
        const uint32_t s0 = img->address, s1 = s0 + (img->width * j->src->bg.height * bpp_num + 1) / 2;
        const uint32_t t0 = sTarget.address + (uint32_t)j->ya * sTarget.width * 2;
        const uint32_t t1 = sTarget.address + (uint32_t)j->yb * sTarget.width * 2;
        if (s0 < t1 && t0 < s1) return 0;
    }
    return 1;
}

#if defined(MIYOO)
#include "miyoo_worker.h"
static void rows_worker(void *arg) { tlWorker = 1; rows_run((RowJob *)arg); tlWorker = 0; }
#endif

/* the rows of one rectangle: split between the two cores when it is big enough to be worth the handoff */
#include <time.h>
static double sKindMs[8]; static uint64_t sKindPx[8]; static unsigned sKindN[8];
static double now_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; }
static void rows_dispatch_inner(RowJob *j);
/* SC64_GAMEPROF=1 (tests): the time each kind of rows took, per 60 tasks */
static void rows_dispatch(RowJob *j)
{
    static int on = -1; static unsigned tasks_seen;
    extern unsigned sc64_task_count;
    if (on < 0) { const char *e = getenv("SC64_GAMEPROF"); if (!e) e = getenv("SC64_KPROF"); on = e && e[0] == '1'; }
    if (!on) { rows_dispatch_inner(j); return; }
    {
        const double t0 = now_ms();
        const uint64_t p0 = sc64_s2dex_pixels;
        const unsigned k = j->kind + (j->kind == ROWS_FAST && sFastJob.tile ? 1 : 0) + (j->kind == ROWS_FAST && sFastJob.filter ? 2 : 0);
        rows_dispatch_inner(j);
        sKindMs[k & 7] += now_ms() - t0; sKindPx[k & 7] += sc64_s2dex_pixels - p0; sKindN[k & 7]++;
    }
    if (sc64_task_count - tasks_seen >= 60) {
        static const char *names[8] = { "generic", "fill", "constant", "bgpal", "fast-bg", "fast-tile", "fast-bg-filt", "fast-tile-filt" };
        int i;
        tasks_seen = sc64_task_count;
        for (i = 0; i < 8; i++)
            if (sKindN[i]) fprintf(stderr, "kprof: %-14s %7.2f ms/task %8llu px/task %5u rects/task\n", names[i], sKindMs[i] / 60,
                                   (unsigned long long)(sKindPx[i] / 60), sKindN[i] / 60);
        memset(sKindMs, 0, sizeof(sKindMs)); memset(sKindPx, 0, sizeof(sKindPx)); memset(sKindN, 0, sizeof(sKindN));
    }
}
static void rows_dispatch_inner(RowJob *j)
{
#if defined(MIYOO)
    if (miyoo_worker_ready() && j->yb - j->ya >= 4 && (j->yb - j->ya) * (j->x1 - j->x0) >= 2048 && rows_splittable(j)) {
        RowJob bottom = *j;
        const int mid = j->ya + (j->yb - j->ya) / 2;
        bottom.ya = mid;
        bottom.cache = sCache[1];
        bottom.pixels = 0;
        if (j->kind == ROWS_CONSTANT) memset(sCache[1], 0, sizeof(sCache[1]));
        j->yb = mid;
        miyoo_worker_run(rows_worker, &bottom);
        rows_run(j);
        miyoo_worker_wait();
        sc64_s2dex_pixels += j->pixels + bottom.pixels;
        return;
    }
#endif
    { /* SC64_SPLITTEST=1 (tests, any build): the Mini's two shares, the bottom drawn before the top */
        static int test = -1;
        if (test < 0) { const char *e = getenv("SC64_SPLITTEST"); test = e && e[0] == '1'; }
        if (test && j->yb - j->ya >= 4 && (j->yb - j->ya) * (j->x1 - j->x0) >= 2048 && rows_splittable(j)) {
            RowJob bottom = *j;
            const int mid = j->ya + (j->yb - j->ya) / 2;
            bottom.ya = mid; bottom.cache = sCache[1]; bottom.pixels = 0;
            if (j->kind == ROWS_CONSTANT) memset(sCache[1], 0, sizeof(sCache[1]));
            j->yb = mid;
            tlWorker = 1; rows_run(&bottom); tlWorker = 0;
            rows_run(j);
            sc64_s2dex_pixels += j->pixels + bottom.pixels;
            return;
        }
    }
    rows_run(j);
    sc64_s2dex_pixels += j->pixels;
}

static int sFast = -1, sVerifying;
uint64_t sChecked, sDiffs;
static int constant_candidate(const State *st, unsigned cycle) { return cycle == 0 && st->combine == COMBINE_SHADE_ONLY; }

static void raster(const Rect *r, const Source *src)
{
    const State *st = &sState;
    const unsigned cycle = st->other_hi >> 20 & 3;
    const unsigned tlut = (st->other_hi >> 14) & 3;
    int x0, y0, x1, y1;
    RowJob job;
    if (cycle == 1) { warn("2-cycle mode", st->other_hi, st->other_lo); return; }
    if (st->other_lo & 0x30) { warn("depth compare/update", st->other_hi, st->other_lo); return; }
    if (sTarget.width == 0 || sTarget.width > 1024 || sTarget.format != 0 || sTarget.size != 2) {
        warn("unsupported or unset colour image", sTarget.width, sTarget.address);
        return;
    }
    if (st->scissor.field != 0) { warn("interlaced scissor", 0, 0); return; }
    if (src != NULL && !src->background && (src->tile.sh < src->tile.sl || src->tile.th < src->tile.tl)) {
        warn("reversed tile size", 0, 0);
        return;
    }
    /* the integer pixels: the edges within the quarter-pixel scissor and the target width, ends exclusive */
    x0 = maxi(0, maxi((r->x0 + 3) / 4, (st->scissor.x0 + 3) / 4));
    y0 = maxi(0, maxi((r->y0 + 3) / 4, (st->scissor.y0 + 3) / 4));
    x1 = mini((int)sTarget.width, mini((r->x1 + 3) / 4, st->scissor.x1 / 4));
    y1 = mini((r->y1 + 3) / 4, st->scissor.y1 / 4);
    if (x1 <= x0 || y1 <= y0) return;
    if (y1 > 1024) { warn("raster height", 0, 0); return; }
    sTargetsUsed = sTarget.address;
    sc64_s2dex_width = sTarget.width;
    { /* SC64_RPROF=<vi> (tests): every raster of the first frames at or after that retrace */
        static long at = -2; extern unsigned int hh_vicount;
        if (at == -2) { const char *e = getenv("SC64_RPROF"); at = e ? atol(e) : -1; }
        if (at >= 0 && (long)hh_vicount >= at && sProfOn)
            fprintf(stderr, "rprof: cyc %u comb %08X%08X lo %08X hi %08X bg %d fmt %u/%u filt %d px %d (%dx%d) dsdx %d dtdy %d\n",
                    cycle, (unsigned)(st->combine >> 32), (unsigned)st->combine, st->other_lo, st->other_hi,
                    src ? src->background : -1, src ? (src->background ? src->bg.img.format : src->tile.format) : 99,
                    src ? (src->background ? src->bg.img.size : src->tile.size) : 99, (st->other_hi >> 12) & 3,
                    (x1 - x0) * (y1 - y0), x1 - x0, y1 - y0, r->dsdx, r->dtdy);
    }
    if (sFast < 0) { const char *e = getenv("SC64_FAST"); sFast = e ? atoi(e) : 1; } /* 0: off; 2: checked */
    static long check_at = -2; extern unsigned int hh_vicount;
    if (check_at == -2) { const char *e = getenv("SC64_CHECK_AT"); check_at = e ? atol(e) : 0; } /* SC64_FAST=2 from there */
    if (sFast == 2 && !sVerifying && (long)hh_vicount >= check_at) {
        /* each fast-path rectangle drawn both ways from the same framebuffer, the pixels that differ counted */
        static uint16_t before[640 * 480], fast[640 * 480];
        const int w = x1 - x0, h = y1 - y0;
        if (w * h <= 640 * 480 && (constant_candidate(st, cycle) || src != NULL)) {
            int i, k, diff = 0;
            for (k = 0; k < h; k++) for (i = 0; i < w; i++)
                before[k * w + i] = hh_rd16(sTarget.address + (uint32_t)((y0 + k) * (int)sTarget.width + x0 + i) * 2);
            sVerifying = 1; sFast = 1; raster(r, src); sFast = 2;
            for (k = 0; k < h; k++) for (i = 0; i < w; i++) {
                const uint32_t ad = sTarget.address + (uint32_t)((y0 + k) * (int)sTarget.width + x0 + i) * 2;
                fast[k * w + i] = hh_rd16(ad); hh_wr16(ad, before[k * w + i]);
            }
            sFast = 0; raster(r, src); sFast = 2; sVerifying = 0;
            for (k = 0; k < h; k++) for (i = 0; i < w; i++)
                diff += fast[k * w + i] != hh_rd16(sTarget.address + (uint32_t)((y0 + k) * (int)sTarget.width + x0 + i) * 2);
            sChecked += (uint64_t)w * h; sDiffs += (uint64_t)diff;
            if (diff) fprintf(stderr, "fastcheck: %d of %d pixels differ (cycle %u, %dx%d, bg %d)\n", diff, w * h, cycle, w, h,
                              src ? src->background : -1);
            return;
        }
    }
    memset(&job, 0, sizeof(job));
    job.r = r; job.src = src; job.cycle = cycle; job.tlut = tlut; job.kind = ROWS_GENERIC;
    job.x0 = x0; job.x1 = x1; job.ya = y0; job.yb = y1;
    job.cache = sCache[0];
    if (cycle == 3) {
        job.kind = ROWS_FILL;
    } else if (sFast && cycle == 0 && st->combine == COMBINE_SHADE_ONLY) {
        Color c = rgba(0, 0, 0, 0);
        if (!combine(c, st, &c)) {
            warn("combiner input the renderer does not model", (uint32_t)(st->combine >> 32), (uint32_t)st->combine);
            return;
        }
        if ((st->other_lo & (1u << 12)) && c.a < 32) return; /* every pixel fails the alpha test */
        if ((st->other_lo & 1) && c.a < st->blend.a) return;
        job.kind = ROWS_CONSTANT;
        job.cconst = c;
        job.dith = (st->other_hi >> 6 & 3) < 2;
        memset(sCache[0], 0, sizeof(sCache[0])); /* the state may differ from the last rectangle's */
    } else if (sFast && src != NULL && src->background && (cycle == 0 || cycle == 2)) {
        setup_bgpal(r, src, cycle, &job); /* ROWS_BGPAL, or the general path when it is not that case */
    }
    if (sFast && job.kind == ROWS_GENERIC && src != NULL && (cycle == 0 || cycle == 2) &&
        !(cycle == 0 && st->combine == COMBINE_SHADE_ONLY) && setup_fast(src, cycle, (int64_t)(x1 - x0) * (y1 - y0)))
        job.kind = ROWS_FAST;
    rows_dispatch(&job);
}

/* ---- addresses ----------------------------------------------------------------------------------------------------- */
static int resolve(uint32_t a, uint32_t *out)
{
    uint64_t v;
    if (a & 0x80000000u) { *out = a & 0x1FFFFFFFu; return 1; }
    if ((a >> 24) >= 16) return 0;
    v = (uint64_t)sSegments[a >> 24] + (a & 0xFFFFFF);
    if (v > 0x1FFFFFFFu) return 0;
    *out = (uint32_t)v;
    return 1;
}

/* ---- the RDP commands ---------------------------------------------------------------------------------------------- */
static void tile_source(Source *src, unsigned index)
{
    memset(src, 0, sizeof(*src));
    src->tile = sTiles[index & 7];
    src->tlut_mode = (sState.other_hi >> 14) & 3;
}

static void rdp(uint32_t hi, uint32_t lo, uint64_t params)
{
    const unsigned op = (hi >> 24) & 63, index = (lo >> 24) & 7;
    switch (op) {
    case 0x00: case 0x26: case 0x27: case 0x28: case 0x29: break; /* no-op, syncs */
    case 0x2D: {
        Scissor *s = &sState.scissor;
        s->x0 = hi >> 12 & 4095; s->y0 = hi & 4095; s->x1 = lo >> 12 & 4095; s->y1 = lo & 4095; s->field = (lo >> 24) & 3;
        break;
    }
    case 0x2F: sState.other_hi = hi & 0xFFFFFF; sState.other_lo = lo; break;
    case 0x35: {
        Tile *t = &sTiles[index];
        t->format = hi >> 21 & 7; t->size = hi >> 19 & 3; t->line = hi >> 9 & 511; t->tmem = hi & 511;
        t->palette = lo >> 20 & 15; t->cmt = lo >> 18 & 3; t->maskt = lo >> 14 & 15; t->shiftt = lo >> 10 & 15;
        t->cms = lo >> 8 & 3; t->masks = lo >> 4 & 15; t->shifts = lo & 15;
        break;
    }
    case 0x32: {
        Tile *t = &sTiles[index];
        t->sl = hi >> 12 & 4095; t->tl = hi & 4095; t->sh = lo >> 12 & 4095; t->th = lo & 4095;
        break;
    }
    case 0x34: { /* LOADTILE */
        const int sl = hi >> 12 & 4095, tl = hi & 4095, sh = lo >> 12 & 4095, th = lo & 4095;
        if (sh < sl || th < tl || !tmem_load_tile(&sTexImage, &sTiles[index], sl, tl, sh, th))
            warn("LOADTILE", hi, lo);
        break;
    }
    case 0x30: { /* LOADTLUT: one row, columns sl>>2 .. sh>>2 */
        const int sl = hi >> 12 & 4095, tl = hi & 4095, sh = lo >> 12 & 4095, th = lo & 4095;
        unsigned count;
        if ((sh >> 2) < (sl >> 2) || (th >> 2) != (tl >> 2)) { warn("LOADTLUT limits", hi, lo); break; }
        count = (sh >> 2) - (sl >> 2) + 1;
        if (count > 256 || !tmem_load_tlut(&sTexImage, sTiles[index].tmem, count, sl, tl)) warn("LOADTLUT", hi, lo);
        break;
    }
    case 0x3D: case 0x3F: { /* SETTIMG / SETCIMG: GBI pointers are segmented */
        uint32_t a;
        Image *img = op == 0x3D ? &sTexImage : &sTarget;
        if (!resolve(lo, &a)) { warn("segmented image address", hi, lo); break; }
        img->address = a; img->width = (hi & 1023) + 1; img->format = hi >> 21 & 7; img->size = hi >> 19 & 3;
        break;
    }
    case 0x3C: sState.combine = (uint64_t)hi << 32 | lo; break;
    case 0x38: sState.fog = color32(lo); break;
    case 0x39: sState.blend = color32(lo); break;
    case 0x3A: sState.primitive = color32(lo); break;
    case 0x3B: sState.environment = color32(lo); break;
    case 0x24: case 0x25: { /* TEXRECT / TEXRECTFLIP */
        const unsigned cycle = sState.other_hi >> 20 & 3;
        Rect r;
        Source src;
        if (cycle != 0 && cycle != 2) { warn("texture rectangle outside 1-cycle/COPY", hi, lo); break; }
        r.x0 = lo >> 12 & 4095; r.y0 = lo & 4095; r.x1 = hi >> 12 & 4095; r.y1 = hi & 4095;
        if ((r.x0 & 3) || (r.y0 & 3) || (cycle == 0 && ((r.x1 & 3) || (r.y1 & 3))) ||
            (cycle == 2 && ((r.x1 & 3) != 3 || (r.y1 & 3) != 3))) {
            warn("fractional rectangle edges", hi, lo);
            break;
        }
        if (cycle == 2) { r.x1 = (r.x1 | 3) + 1; r.y1 = (r.y1 | 3) + 1; } /* COPY includes the lower/right pixels */
        r.s = (int16_t)(params >> 48); r.t = (int16_t)(params >> 32);
        r.dsdx = (int16_t)(params >> 16); r.dtdy = (int16_t)params;
        if (cycle == 2) r.dsdx /= 4;
        r.flip = op == 0x25;
        tile_source(&src, index);
        raster(&r, &src);
        break;
    }
    case 0x37: sState.fill = lo; sFillSet = 1; break;
    case 0x36: { /* FILLRECT, FILL cycle only */
        Rect r;
        const Scissor *s = &sState.scissor;
        if ((sState.other_hi >> 20 & 3) != 3) { warn("FILLRECT outside FILL cycle", hi, lo); break; }
        if (sState.other_lo & 0x70) { warn("FILL with image read or depth", hi, lo); break; }
        if (!sFillSet) { warn("FILLRECT without a fill colour", hi, lo); break; }
        memset(&r, 0, sizeof(r));
        r.x0 = lo >> 12 & 4095; r.y0 = lo & 4095; r.x1 = hi >> 12 & 4095; r.y1 = hi & 4095;
        if ((r.x0 | r.y0 | r.x1 | r.y1) & 3) { warn("fractional FILL edges", hi, lo); break; }
        r.x1 += 4; r.y1 += 4; /* FILL includes the lower/right pixels */
        if (((s->x0 | s->y0 | s->x1 | s->y1) & 3) || r.x1 > s->x1) { warn("FILL scissor clipping", hi, lo); break; }
        raster(&r, NULL);
        break;
    }
    default: warn("RDP operation", hi, lo); break;
    }
}

/* ---- S2DEX2 -------------------------------------------------------------------------------------------------------- */
static void background(uint32_t desc, int copy)
{
    unsigned width, height, format, size, load, flip;
    uint32_t a;
    Source src;
    Rect r;
    State saved;
    if (!copy && (sState.other_hi >> 20 & 3) == 3) { warn("S2DEX background in FILL cycle", desc, 0); return; }
    if (!in_ram(desc, 40)) { warn("S2DEX background descriptor", desc, 0); return; }
    width = rd16(desc + 2) / 4; height = rd16(desc + 10) / 4;
    format = rd8(desc + 22); size = rd8(desc + 23);
    if (size > 3 || !((format == 0 && size >= 2) || (format == 2 && size <= 1) || (format == 3 && size <= 2) ||
                      (format == 4 && size <= 1))) {
        warn("S2DEX background format", format, size);
        return;
    }
    if (!width || !height || width > 1024 || height > 1024) { warn("S2DEX background size", width, height); return; }
    load = rd16(desc + 20); flip = rd16(desc + 26);
    if (load != 0xFFF4) { warn("S2DEX background load method", load, 0); return; }
    if (flip) { warn("S2DEX background flip", flip, 0); return; }
    if (!copy && rd32(desc + 32) != 0) { warn("S2DEX background imageYorig", rd32(desc + 32), 0); return; }
    if (!resolve(rd32(desc + 16), &a)) { warn("S2DEX background image address", rd32(desc + 16), 0); return; }
    memset(&src, 0, sizeof(src));
    src.background = 1;
    src.bg.img.address = a; src.bg.img.width = width; src.bg.img.format = format; src.bg.img.size = size;
    src.bg.width = width; src.bg.height = height; src.bg.palette = rd16(desc + 24);
    src.bg.tlut_mode = (sState.other_hi >> 14) & 3;
    src.tile.format = format; src.tile.size = size;
    memset(&r, 0, sizeof(r));
    r.x0 = (int16_t)rd16(desc + 4); r.y0 = (int16_t)rd16(desc + 12);
    r.x1 = r.x0 + rd16(desc + 6); r.y1 = r.y0 + rd16(desc + 14);
    if ((r.x0 & 3) || (r.y0 & 3) || (r.x1 & 3) || (r.y1 & 3)) { warn("fractional S2DEX frame", r.x0, r.y0); return; }
    r.s = rd16(desc); r.t = rd16(desc + 8);
    r.dsdx = copy ? 1024 : rd16(desc + 28); r.dtdy = copy ? 1024 : rd16(desc + 30);
    if (!r.dsdx || !r.dtdy) { warn("zero background scale", 0, 0); return; }
    if (!copy) { /* scalable S2DEX keeps one source texel for the filter's border (us2dex_emu.c) */
        const int wmax = (((int)rd16(desc + 2) * 1024 / r.dsdx) - 1) & ~3;
        const int hmax = (((int)rd16(desc + 10) * 1024 / r.dtdy) - 1) & ~3;
        r.x1 = r.x0 + mini((int)rd16(desc + 6), wmax);
        r.y1 = r.y0 + mini((int)rd16(desc + 14), hmax);
    }
    saved = sState;
    if (copy) sState.other_hi = (sState.other_hi & ~(3u << 20)) | (2u << 20); /* BG_COPY draws in COPY */
    raster(&r, &src);
    sState = saved;
}

static void object_texture(uint32_t a)
{
    Image img;
    unsigned sid;
    uint32_t addr;
    if (!in_ram(a, 24)) { warn("S2DEX object texture", a, 0); return; }
    if (rd32(a) != 0x30) { warn("S2DEX object texture type", rd32(a), 0); return; }
    sid = rd16(a + 14);
    if (sid > 12 || sid % 4) { warn("S2DEX texture state id", sid, 0); return; }
    if (!resolve(rd32(a + 4), &addr)) { warn("S2DEX object texture address", rd32(a + 4), 0); return; }
    img.address = addr; img.width = 1; img.format = 0; img.size = 2;
    if (!tmem_load_tlut(&img, rd16(a + 8), rd16(a + 10) + 1, 0, 0)) warn("S2DEX TLUT load", rd16(a + 8), rd16(a + 10));
}

/* One gfx task's display list (root: a KSEG0 or physical address). Returns the colour image the frame last drew
 * into (physical), or 0. */
unsigned sc64_task_count;
uint32_t sc64_s2dex_run(uint32_t root)
{
    sc64_task_count++;
    uint32_t pc = root & 0x1FFFFFFFu, stack[32];
    unsigned depth = 0, steps;
    memset(sSegments, 0, sizeof(sSegments));
    sTargetsUsed = 0;
    { static long at = -2; static int done; extern unsigned int hh_vicount;
      if (at == -2) { const char *e = getenv("SC64_RPROF"); at = e ? atol(e) : -1; }
      sProfOn = 0;
      if (at >= 0 && done < 30 && (long)hh_vicount >= at) { sProfOn = 1; done++; fprintf(stderr, "rprof: frame at vi %u\n", hh_vicount); } }
    for (steps = 0; steps < 100000; steps++) {
        uint32_t hi, lo, a;
        unsigned op;
        sPc = pc;
        if ((pc & 7) || !in_ram(pc, 8)) { warn("display-list PC", pc, 0); return sTargetsUsed; }
        hi = rd32(pc); lo = rd32(pc + 4); op = hi >> 24;
        pc += 8;
        switch (op) {
        case 0xDB: { /* MOVEWORD: segments only */
            unsigned i;
            if ((hi >> 16 & 255) != 6 || (hi & 3)) { warn("MOVEWORD", hi, lo); break; }
            i = (hi & 65535) / 4;
            if (i < 16) sSegments[i] = lo & 0x1FFFFFFFu;
            break;
        }
        case 0xDE: /* DL: call or branch */
            if ((hi >> 16 & 255) == 0) {
                if (depth >= 32) { warn("display-list stack", hi, lo); return sTargetsUsed; }
                stack[depth++] = pc;
            } else if ((hi >> 16 & 255) != 1) {
                warn("DL push flag", hi, lo);
                return sTargetsUsed;
            }
            if (!resolve(lo, &a)) { warn("DL address", hi, lo); return sTargetsUsed; }
            pc = a;
            break;
        case 0xDF: /* ENDDL */
            if (depth == 0) return sTargetsUsed;
            pc = stack[--depth];
            break;
        case 0x09: case 0x0A: /* BG_1CYC / BG_COPY */
            if (resolve(lo, &a)) background(a, op == 0x0A);
            else warn("background address", hi, lo);
            break;
        case 0x05: /* OBJ_LOADTXTR */
            if (resolve(lo, &a)) object_texture(a);
            else warn("object texture address", hi, lo);
            break;
        case 0xE2: case 0xE3: { /* SETOTHERMODE_L / _H */
            const unsigned n = (hi & 255) + 1, enc = hi >> 8 & 255;
            unsigned shift;
            uint32_t mask, *v;
            if (n > 32 || enc + n > 32) { warn("othermode mask", hi, lo); break; }
            shift = 32 - enc - n;
            mask = n == 32 ? 0xFFFFFFFFu : ((1u << n) - 1) << shift;
            v = op == 0xE2 ? &sState.other_lo : &sState.other_hi;
            *v = (*v & ~mask) | (lo & mask);
            break;
        }
        case 0xE4: case 0xE5: { /* TEXRECT: two half packets follow */
            const uint32_t p1 = rd32(pc), p2 = rd32(pc + 8);
            uint64_t params;
            if (p1 != 0xE1000000u || p2 != 0xF1000000u) { warn("rectangle half packets", p1, p2); pc += 16; break; }
            params = (uint64_t)rd32(pc + 4) << 32 | rd32(pc + 12);
            pc += 16;
            rdp(hi, lo, params);
            break;
        }
        default:
            if (op < 0xE6) { warn("GBI operation", hi, lo); break; }
            rdp(hi, lo, 0);
            break;
        }
    }
    warn("display-list budget", 0, 0);
    return sTargetsUsed;
}

void sc64_s2dex_reset(void)
{
    memset(sTmem, 0, sizeof(sTmem));
    memset(sTiles, 0, sizeof(sTiles));
    memset(&sState, 0, sizeof(sState));
    sState.primitive = rgba(255, 255, 255, 255);
    sState.scissor.x1 = sState.scissor.y1 = 4096;
    memset(&sTexImage, 0, sizeof(sTexImage));
    memset(&sTarget, 0, sizeof(sTarget));
    sFillSet = 0;
}
