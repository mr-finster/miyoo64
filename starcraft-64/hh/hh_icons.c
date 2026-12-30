/* hh_icons.c: the command hints' button pictures (the HUD's four yellow C arrows and the green B) as the Miyoo's.
 *
 * The game paints its hints into a 136x60 canvas of palette indices when they change (0x80007B50) and shows it every
 * frame. The recipe's HUD hooks run inside that: at each hint's label the 12x11 picture is already in the canvas, so
 * it is read there (its two colours come from it: no palette of ours, no game art here), and once the canvas is done,
 * the letters of the button that gives the command are drawn in its place. The buttons are the ones the player
 * presses, MENU > CONTROLS included. While R2 is held (hh_input.c: the face buttons are the C buttons) the pictures
 * follow. One player only: the split screen's canvas has its own size and keeps the N64's pictures. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "recomp.h"
#include "hh_xram.h"
#include "miyoo_remap.h"

#define CANVAS_DESC 0x800DE1E0u /* width, height (halfwords), pixels (word) */
#define CANVAS_CUR  0x800AFD60u /* the canvas being painted */
#define LAYOUT_CUR  0x800A2E18u /* the C hint's layout record: +14 / +16 its picture's place */
#define CW 136
#define CH 60
#define IW 12
#define IH 11

int hh_input_c_layer(void); /* hh_input.c: R2 is held */

/* the canvas's hints: part of the game's picture, so a saved state keeps them */
static struct { uint8_t on, x, y, fill, ink, px[IW * IH]; } sHint[5]; /* C-up, C-left, C-right, C-down, B */
static int sShown = -1, sPendingB;

static int rd16(uint32_t a) { return (int16_t)(hh_rd8(a) << 8 | hh_rd8(a + 1)); }
static uint32_t rd32(uint32_t a) { return (uint32_t)(uint16_t)rd16(a) << 16 | (uint16_t)rd16(a + 2); }

static uint32_t canvas(void)
{
    const uint32_t p = rd32(CANVAS_DESC + 4);
    if (rd16(CANVAS_DESC) != CW || rd16(CANVAS_DESC + 2) != CH || p < 0x80000000u || p > 0x80800000u - CW * CH)
        return 0;
    return p;
}

/* the button to press for what the button `mb` does in the port's own layout */
static int pressed_for(int mb)
{
#if defined(TARGET_MIYOO)
    static const int sym[] = { 0, 32, 306, 304, 308, 'e', 9, 't', 8, 13, 305 }; /* by MB_* (miyoo_remap.c kSym) */
    for (int b = MB_A; b <= MB_SELECT; b++)
        if (miyoo_remap_key(sym[b]) == sym[mb]) return b;
#endif
    return mb;
}

/* 5x7 letters for the face buttons, 4x7 pairs for the others; a row is its bits, the leftmost highest */
static const uint8_t kFace[4][7] = {
    { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 }, /* A */
    { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E }, /* B */
    { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 }, /* X */
    { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 }, /* Y */
};
static const uint8_t kSmall[7][7] = {
    { 0x8, 0x8, 0x8, 0x8, 0x8, 0x8, 0xF }, /* L */
    { 0xE, 0x9, 0x9, 0xE, 0xA, 0x9, 0x9 }, /* R */
    { 0x2, 0x6, 0x2, 0x2, 0x2, 0x2, 0x7 }, /* 1 */
    { 0x6, 0x9, 0x1, 0x2, 0x4, 0x8, 0xF }, /* 2 */
    { 0x7, 0x8, 0x8, 0x6, 0x1, 0x1, 0xE }, /* S */
    { 0x7, 0x2, 0x2, 0x2, 0x2, 0x2, 0x2 }, /* T */
    { 0xF, 0x8, 0x8, 0xE, 0x8, 0x8, 0xF }, /* E */
};
static const uint8_t kPair[6][2] = { { 0, 2 }, { 0, 3 }, { 1, 2 }, { 1, 3 }, { 4, 5 }, { 4, 6 } }; /* MB_L1 .. MB_SELECT */

static void glyph(uint8_t *px, const uint8_t *rows, int w, int x0, uint8_t ink)
{
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < w; x++)
            if (rows[y] >> (w - 1 - x) & 1) px[(y + 2) * IW + x0 + x] = ink;
}

/* hint i with button mb's picture (MB_NONE: none) */
static void paint(uint32_t cv, int i, int mb)
{
    uint8_t px[IW * IH];
    if (mb == MB_NONE) {
        memset(px, 0, sizeof(px));
    } else if (mb <= MB_Y) { /* the game's own disc, its sign painted over */
        for (int k = 0; k < IW * IH; k++) {
            const int x = k % IW, y = k / IW;
            px[k] = x >= 2 && x <= 8 && y >= 2 && y <= 8 ? sHint[i].fill : sHint[i].px[k];
        }
        glyph(px, kFace[mb - MB_A], 5, 3, sHint[i].ink);
    } else {
        memset(px, sHint[i].fill, sizeof(px));
        px[0] = px[IW - 1] = px[(IH - 1) * IW] = px[IH * IW - 1] = 0;
        glyph(px, kSmall[kPair[mb - MB_L1][0]], 4, 1, sHint[i].ink);
        glyph(px, kSmall[kPair[mb - MB_L1][1]], 4, 7, sHint[i].ink);
    }
    for (int k = 0; k < IW * IH; k++)
        hh_wr8(cv + (uint32_t)((sHint[i].y + k / IW) * CW + sHint[i].x + k % IW), px[k]);
}

static void paint_all(void)
{
    static const uint8_t plain[5] = { MB_X, MB_Y, MB_R2, MB_L1, MB_B }, held[5] = { MB_X, MB_Y, MB_A, MB_B, MB_NONE };
    const uint32_t cv = canvas();
    const int layer = hh_input_c_layer();
    if (cv == 0) return;
    for (int i = 0; i < 5; i++) {
        const int mb = (layer ? held : plain)[i];
        if (sHint[i].on) paint(cv, i, mb == MB_NONE ? MB_NONE : pressed_for(mb));
    }
    sShown = layer;
}

/* hint i's picture is in the canvas at x, y: keep it, and find its disc's and its sign's colours */
static void take(int i, int x, int y)
{
    const uint32_t cv = canvas();
    int n[256] = { 0 }, fill = 0, ink = 0;
    if (cv == 0 || x < 0 || y < 0 || x > CW - IW || y > CH - IH) return;
    for (int k = 0; k < IW * IH; k++) {
        const uint8_t p = hh_rd8(cv + (uint32_t)((y + k / IW) * CW + x + k % IW));
        sHint[i].px[k] = p;
        if (p) n[p]++;
    }
    for (int p = 1; p < 256; p++) if (n[p] > n[fill]) fill = p;
    memset(n, 0, sizeof(n));
    for (int k = 0; k < IW * IH; k++) /* the sign: the middle's most used other colour */
        if (k % IW >= 3 && k % IW <= 7 && k / IW >= 3 && k / IW <= 7 && sHint[i].px[k] != fill) n[sHint[i].px[k]]++;
    n[0] = 0;
    for (int p = 1; p < 256; p++) if (n[p] > n[ink]) ink = p;
    if (fill == 0 || ink == 0) return;
    sHint[i].x = (uint8_t)x; sHint[i].y = (uint8_t)y;
    sHint[i].fill = (uint8_t)fill; sHint[i].ink = (uint8_t)ink;
    sHint[i].on = 1;
    {   /* SC64_ICONLOG=1 (tests) */
        extern int hh_dbg_env(const char *name);
        static const char name[] = "SC64_ICONLOG";
        if (hh_dbg_env(name)) {
            printf("icon %d at %d,%d fill %02X ink %02X\n", i, x, y, fill, ink);
            for (int k = 0; k < IW * IH; k++) printf("%02X%s", sHint[i].px[k], k % IW == IW - 1 ? "\n" : " ");
        }
    }
}

static int one_player(recomp_context *ctx) { return (uint32_t)ctx->r30 == 0 && rd32(CANVAS_CUR) == CANVAS_DESC; }

void sc64_ui_hud_begin(uint8_t *r, recomp_context *ctx)
{
    (void)r; (void)ctx;
    for (int i = 0; i < 5; i++) sHint[i].on = 0;
    sPendingB = 0;
}

/* kind 0: a C hint's label is drawn (r17 the hint); 1: the B hint's is about to be; 2: past it (also when skipped) */
void sc64_ui_hud_font(uint8_t *r, recomp_context *ctx, unsigned kind)
{
    (void)r;
    if (kind == 1) { sPendingB = 1; return; }
    if (kind == 2) {
        if (sPendingB && one_player(ctx)) take(4, 34, 49);
        sPendingB = 0;
        return;
    }
    if (kind == 0 && one_player(ctx) && (uint32_t)ctx->r17 < 4) {
        const uint32_t rec = rd32(LAYOUT_CUR);
        if (rec == 0x800A2424u + (uint32_t)ctx->r17 * 18) take((int)ctx->r17, rd16(rec + 14), rd16(rec + 16));
    }
}

void sc64_ui_hud_end(uint8_t *r, recomp_context *ctx)
{
    (void)r;
    if (one_player(ctx)) paint_all();
}

/* every frame the canvas is shown */
void sc64_ui_hud_present(uint8_t *r, recomp_context *ctx)
{
    (void)r; (void)ctx;
    if (sShown >= 0 && sShown != hh_input_c_layer()) paint_all();
}
