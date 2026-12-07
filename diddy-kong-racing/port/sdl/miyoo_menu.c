extern void miyoo_glyph_extended(unsigned cp, unsigned char rows[11]);
/**
 * Miyoo Mini in-game menu (MENU button): the handheld_menu.h API, drawn the same as the other
 * Miyoo ports' (GoldenEye's miyoo_menu.c, miyoo64 goldeneye-007/), so every game on the
 * card has one menu.
 *
 * the handheld OS's menu (handheld_menu.c) draws with the OS's own fonts and card images and drives the
 * OS's shell commands (volume, brightness, keymap, notif); the Mini has none of them, and its OS
 * already owns volume and brightness. This one needs nothing from the card: an 8x8 bitmap font
 * (miyoo_font.h) scaled up, drawn at the panel's 640x480 over a dimmed snapshot of the last game
 * frame. miyoo_show_full (miyoo_video.c) puts it on the panel, turned as the game is.
 *
 * Items: RESUME, SAVE STATE, LOAD STATE, EXIT GAME.
 * Keys (the Mini's SDL): up/down choose, left/right change the slot, A (Space) or START
 * activates (twice where it asks "Are you sure?"), B (Left Ctrl) backs out of a question or
 * resumes, MENU (Escape) resumes.
 * Notifications (SAVED SLOT n, ...) show for two seconds in the top-left corner of the game
 * picture: miyoo_flip draws them on each frame (miyoo_menu_overlay).
 */
#if defined(MIYOO)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <SDL/SDL.h>
#include "handheld_menu.h"
#include "miyoo_video.h"
#include "savestate.h"
#include "miyoo_font.h"
#include "miyoo_remap.h"
#include "dkr_menu_language.h"
#if defined(VERSION_pal_v80)
#include "miyoo_utf8.h"
#define TR(s) dkr_menu_tr((s), 1)
#define START_TR(s) dkr_menu_tr((s), 0)
#else
#define TR(s) (s)
#define START_TR(s) (s)
#endif
#if defined(MIYOO)
#include "miyoo_sleepsave.h"
#endif

#define MENU_W 640
#define MENU_H 480
#define FPS_MENU 30
#define NOTICE_MS 2000
#define GAME_TITLE "DIDDY KONG RACING"

extern void gfx_sdl12_set_display_mode(int mode);
extern void gfx_sdl12_set_res_dynamic(int on);
extern void gfx_sdl12_set_res_pct(int pct);
extern int gfx_soft_bilinear, gfx_soft_magbilin;
extern void port_request_exit(void);
#if defined(VERSION_pal_v80)
extern void port_request_reset(void);
#endif
extern void port_audio_out_set_muted(int muted);
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern void controller_handheld_key(int sym, int down);

enum { I_RESUME, I_SAVE, I_LOAD, I_CONTROLS,
#if defined(VERSION_pal_v80)
I_LANGUAGE, I_RESET,
#endif
I_EXIT, I_COUNT };
static const char *ITEM[I_COUNT] = { "RESUME", "SAVE STATE", "LOAD STATE", "CONTROLS",
#if defined(VERSION_pal_v80)
"LANGUAGE", "RESET GAME",
#endif
"EXIT GAME" };
#if defined(VERSION_pal_v80)
static int sLanguageSaveFailed;
#endif
#define SLOT_MIN 1
#define SLOT_MAX 9

static SDL_Surface *sBackup SAVESTATE_EXCLUDE, *sDraw SAVESTATE_EXCLUDE; /* dimmed frozen frame, compose */
static int sSlot SAVESTATE_EXCLUDE = SLOT_MIN;
static int sAutoSel SAVESTATE_EXCLUDE; /* LOAD: the auto save (EXIT GAME / SIGTERM), one step left of slot 1 */
static int sInited SAVESTATE_EXCLUDE;
static char sNotice[40] SAVESTATE_EXCLUDE;
static volatile uint32_t sNoticeUntil SAVESTATE_EXCLUDE;
#define AUTO_AVAILABLE() savestate_slot_valid(QUICKSAVE_SLOT)

static const uint32_t C_TEXT = 0xFFECECECu, C_DIM = 0xFF808080u, C_SEL = 0xFFFFC040u, C_PANEL = 0xFF101418u,
                      C_EDGE = 0xFF505860u;

/// -------- drawing --------
static void fill(SDL_Surface *s, int x, int y, int w, int h, uint32_t c) {
    SDL_Rect r = { (Sint16)x, (Sint16)y, (Uint16)w, (Uint16)h };
    SDL_FillRect(s, &r, SDL_MapRGB(s->format, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
}

/* Text with its top-left at x, y, each font pixel k x k surface pixels, on a 16 or 32 bpp
 * software surface (also the first-start screen's, assets_dkr.c). */
void miyoo_text(SDL_Surface *s, int x, int y, int k, const char *t, uint32_t c) {
    const uint32_t px = SDL_MapRGB(s->format, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
    const int bpp = s->format->BytesPerPixel;
#if defined(VERSION_pal_v80)
    while (*t) {
        uint8_t glyph[11];
        miyoo_glyph_extended(miyoo_utf8_next(&t), glyph);
        const uint8_t *g = glyph + 3;
#else
    for (; *t; t++, x += 8 * k) {
        const unsigned ch = (unsigned char)*t;
        if (ch < 0x20 || ch > 0x7E) continue;
        const uint8_t *g = kMiyooFont[ch - 0x20];
#endif
#if defined(VERSION_pal_v80)
        for (int gy = -3; gy < 8; gy++)
#else
        for (int gy = 0; gy < 8; gy++)
#endif
            for (int gx = 0; gx < 8; gx++) {
                if (!(g[gy] & (1u << gx))) continue;
                for (int dy = 0; dy < k; dy++) {
                    const int yy = y + gy * k + dy;
                    if (yy < 0 || yy >= s->h) continue;
#if defined(VERSION_pal_v80)
                    if (yy < s->clip_rect.y || yy >= s->clip_rect.y + s->clip_rect.h) continue;
#endif
                    uint8_t *row = (uint8_t *)s->pixels + yy * s->pitch;
                    for (int dx = 0; dx < k; dx++) {
                        const int xx = x + gx * k + dx;
                        if (xx < 0 || xx >= s->w) continue;
#if defined(VERSION_pal_v80)
                        if (xx < s->clip_rect.x || xx >= s->clip_rect.x + s->clip_rect.w) continue;
#endif
                        if (bpp == 4) ((uint32_t *)row)[xx] = px;
                        else if (bpp == 2) ((uint16_t *)row)[xx] = (uint16_t)px;
                    }
                }
            }
#if defined(VERSION_pal_v80)
        x += 8 * k;
#endif
    }
}
#if defined(VERSION_pal_v80)
int miyoo_text_w(const char *t, int k) { return miyoo_utf8_width(t, k); }
#else
int miyoo_text_w(const char *t, int k) { return (int)strlen(t) * 8 * k; }
#endif
static void text_centered(SDL_Surface *s, int cy, int k, const char *t, uint32_t c) {
    miyoo_text(s, (s->w - miyoo_text_w(t, k)) / 2, cy - 4 * k, k, t, c);
}
#if defined(VERSION_pal_v80)
static void text_centered_fit(SDL_Surface *s, int cy, int k, int max_w, const char *t, uint32_t c) {
    if (miyoo_text_w(t, k) > max_w && k > 1) k = 1;
    text_centered(s, cy, k, t, c);
}
#endif


/* The menu's surfaces at w x h: 640x480, or the panel's size on a filled Mini v4 / Flip. 0: not possible (the old
 * ones kept). */
static int menu_size(int w, int h) {
    if (sBackup && sDraw && sBackup->w == w && sBackup->h == h) return 1;
    SDL_Surface *b = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    SDL_Surface *d = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    if (!b || !d) { if (b) SDL_FreeSurface(b); if (d) SDL_FreeSurface(d); return 0; }
    if (sBackup) SDL_FreeSurface(sBackup);
    if (sDraw) SDL_FreeSurface(sDraw);
    sBackup = b; sDraw = d;
    return 1;
}

/* The last game frame, dimmed to 40%, scaled to the menu's 640x480 -- on a filled Mini v4 / Flip panel (752x560) the
 * frame as the game showed it there, the whole panel (miyoo_menu_backdrop), the menu drawn at its centre. */
static void snapshot_game_frame(void) {
    int w = 0, h = 0;
    if (miyoo_menu_backdrop_size(&w, &h) && (w != MENU_W || h != MENU_H) && menu_size(w, h) &&
        miyoo_menu_backdrop((uint32_t *)sBackup->pixels, w, h, sBackup->pitch)) {
        for (int y = 0; y < h; y++) {
            uint32_t *d = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
            for (int x = 0; x < w; x++) {
                const uint32_t p = d[x];
                d[x] = 0xFF000000u | (((p >> 16 & 0xFF) * 2 / 5) << 16) | (((p >> 8 & 0xFF) * 2 / 5) << 8) | ((p & 0xFF) * 2 / 5);
            }
        }
        return;
    }
    if (!menu_size(MENU_W, MENU_H)) return;
    uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
    if (!sBackup) return;
    for (int y = 0; y < MENU_H; y++) {
        uint32_t *dst = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
        if (!fb || w <= 0 || h <= 0) { memset(dst, 0, MENU_W * 4); continue; }
        const uint32_t *src = fb + (y * h / MENU_H) * w;
        for (int x = 0; x < MENU_W; x++) {
            const uint32_t p = src[x * w / MENU_W];
            dst[x] = 0xFF000000u | (((p >> 16 & 0xFF) * 2 / 5) << 16) | (((p >> 8 & 0xFF) * 2 / 5) << 8) | ((p & 0xFF) * 2 / 5);
        }
    }
}

static void panel(SDL_Surface *s, int x, int y, int w, int h) {
    fill(s, x - 2, y - 2, w + 4, h + 4, C_EDGE);
    fill(s, x, y, w, h, C_PANEL);
}

static void slot_label(char *buf, size_t n, int item) {
#if defined(VERSION_pal_v80)
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf, n, "%s", TR("<  AUTO SAVE  >"));
#else
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf, n, "<  AUTO SAVE  >");
#endif
    else snprintf(buf, n, TR("<   SLOT %d   >"), sSlot);
}

#if defined(VERSION_pal_v80)
static int sScrollItem SAVESTATE_EXCLUDE = -1;
static uint32_t sScrollSince SAVESTATE_EXCLUDE;
#endif

static void compose_menu(int cur, int confirm) {
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
#if defined(VERSION_pal_v80)
    const int pw = 420, ph = 374, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
#else
    const int pw = 460, ph = 374, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2; /* centred (640x480 or the panel) */
#endif
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, py + 34, 3, GAME_TITLE, C_TEXT);
    fill(sDraw, px + 30, py + 62, pw - 60, 2, C_EDGE);
#if defined(VERSION_pal_v80)
    int label_scale = 3;
    for (int i = 0; i < I_COUNT; ++i)
        while (label_scale > 1 && miyoo_text_w(TR(ITEM[i]), label_scale) > pw - 56) --label_scale;
#endif
    for (int i = 0; i < I_COUNT; i++) {
        #if defined(VERSION_pal_v80)
        const int cy = py + 92 + i * 31;
#else
        const int cy = py + 100 + i * 44;
#endif
#if defined(VERSION_pal_v80)
        if (i == cur) fill(sDraw, px + 20, cy - 14, pw - 40, 28, 0xFF283038u);
        const char *label = TR(ITEM[i]);
        { /* Paper Mario PAL: selected scale 3, 500 ms pause, 35 ms/pixel marquee. */
            const int avail = pw - 56, left = px + 28, w = miyoo_text_w(label, 3);
            const int k = i == cur ? 3 : label_scale;
            SDL_Rect old_clip = sDraw->clip_rect, lane = { (Sint16)left, (Sint16)(cy - 21), (Uint16)avail, 35 };
            if (i == cur && w > avail) {
                uint32_t now = SDL_GetTicks(); int offset = 0;
                if (sScrollItem != i) { sScrollItem = i; sScrollSince = now; }
                if ((int32_t)(now - sScrollSince) > 500) {
                    const int span = w - avail + 24, phase = (int)((now - sScrollSince - 500) / 35) % (span + 48);
                    offset = phase < span ? phase : phase < span + 48 ? span : span - (phase - span - 48);
                }
                fill(sDraw, left, cy - 14, avail, 28, 0xFF283038u);
                SDL_SetClipRect(sDraw, &lane);
                miyoo_text(sDraw, left - offset, cy - 12, k, label, C_SEL);
            } else {
                SDL_SetClipRect(sDraw, &lane);
                text_centered(sDraw, cy, k, label, i == cur ? C_SEL : C_TEXT);
            }
            SDL_SetClipRect(sDraw, &old_clip);
        }
#else
        if (i == cur) fill(sDraw, px + 20, cy - 18, pw - 40, 36, 0xFF283038u);
        text_centered(sDraw, cy, 3, TR(ITEM[i]), i == cur ? C_SEL : C_TEXT);
#endif
    }
    char buf[48];
    const int info_y = py + ph - 44;
    if (cur == I_SAVE || cur == I_LOAD) {
        const int au = cur == I_LOAD && sAutoSel && AUTO_AVAILABLE();
        slot_label(buf, sizeof(buf), cur);
        text_centered(sDraw, info_y - 12, 2, buf, C_TEXT);
        text_centered(sDraw, info_y + 14, 2, TR(confirm ? "ARE YOU SURE? (A)" : (au || savestate_slot_valid(sSlot)) ? "USED" : "FREE"),
                      confirm ? C_SEL : C_DIM);
    #if defined(VERSION_pal_v80)
    } else if (cur == I_RESET && confirm) {
        text_centered_fit(sDraw, info_y - 22, 2, pw - 40, TR("UNSAVED PROGRESS WILL BE LOST"), C_TEXT);
        text_centered(sDraw, info_y - 3, 2, TR("Sure? (A)"), C_SEL);
        text_centered(sDraw, info_y + 18, 2, TR("B/MENU: CANCEL"), C_DIM);
#endif
    } else if (cur == I_EXIT && confirm) {
        text_centered(sDraw, info_y, 2, TR("ARE YOU SURE? (A)"), C_SEL);
    } else {
#if defined(VERSION_pal_v80)
        text_centered_fit(sDraw, info_y, 2, pw - 40, TR("A: OK  B/MENU: BACK"), C_DIM);
#else
        text_centered(sDraw, info_y, 2, TR("A: SELECT   B/MENU: BACK"), C_DIM);
#endif
    }
}

/* A key let go while the menu is up must be let go in the game too. */
static void pass_key_up(const SDL_Event *ev) { controller_handheld_key(ev->key.keysym.sym, 0); }

/// -------- public API (handheld_menu.h) --------
#if defined(VERSION_pal_v80)
static void compose_language(int choice) {
    static const char *const names[] = { "AUTO", "English", "Deutsch", "Français" };
    const int pw = 300, ph = 220, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, py + 34, 3, TR("LANGUAGE"), C_TEXT);
    for (int i = 0; i < 4; i++) {
        int cy = py + 78 + i * 34;
        if (i == choice) fill(sDraw, px + 18, cy - 16, pw - 36, 32, 0xFF283038u);
        text_centered(sDraw, cy, 2, names[i], i == choice ? C_SEL : C_TEXT);
    }
}
#endif

void handheld_menu_notify(const char *msg) {
    snprintf(sNotice, sizeof(sNotice), "%s", msg);
    sNoticeUntil = SDL_GetTicks() + NOTICE_MS;
    if (sNoticeUntil == 0) sNoticeUntil = 1;
}

/* A notice the process quits right after (EXIT GAME's "SAVE FAILED"): no frame follows to carry
 * it, so it goes on the panel now, over the dimmed last frame, for a moment. */
void handheld_menu_notify_wait(const char *msg) {
    handheld_menu_notify(msg);
    if (!sInited) return;
    snapshot_game_frame();
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    const int pw = 420, ph = 120, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, sDraw->h / 2, 3, msg, C_SEL);
    miyoo_show_full(sDraw);
    SDL_Delay(1500);
}

/* miyoo_flip, on the game's 320x240 frame before it is doubled and turned: the current
 * notification, if any (the same box GoldenEye draws at 640x480, halved). */
void miyoo_menu_overlay(SDL_Surface *screen) {
    const uint32_t until = sNoticeUntil;
    if (!until || !screen) return;
    if ((int32_t)(SDL_GetTicks() - until) >= 0) { sNoticeUntil = 0; return; }
    char msg[sizeof(sNotice)];
    memcpy(msg, sNotice, sizeof(msg));
    msg[sizeof(msg) - 1] = 0;
    const int k = screen->w >= 640 ? 2 : 1, m = 4 * k, w = miyoo_text_w(msg, k) + 8 * k, h = 14 * k, bpp = screen->format->BytesPerPixel;
    for (int y = m; y < m + h && y < screen->h; y++)
        memset((uint8_t *)screen->pixels + y * screen->pitch + m * bpp, 0, (size_t)((w < screen->w - m ? w : screen->w - m) * bpp));
    miyoo_text(screen, m + 4 * k, m + 3 * k, k, msg, C_TEXT);
}

void handheld_menu_init(struct SDL_Surface *screen) {
    (void)screen;
    sBackup = SDL_CreateRGBSurface(SDL_SWSURFACE, MENU_W, MENU_H, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    sDraw = SDL_CreateRGBSurface(SDL_SWSURFACE, MENU_W, MENU_H, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    sInited = sBackup != NULL && sDraw != NULL;
    /* the settings handheld_menu.c's settings_load makes: the 3D at 100%, every textured pixel
     * bilinear (SMOOTH, no magnified-only gate), and the same developer switches for A/B runs */
    gfx_sdl12_set_display_mode(HH_DISPLAY_CONVERT);
    gfx_sdl12_set_res_dynamic(0);
    gfx_sdl12_set_res_pct(100);
    gfx_soft_bilinear = 1;
    gfx_soft_magbilin = 0;
    { const char *e = getenv("DKR_INTRES"); if (e && e[0]) gfx_sdl12_set_res_pct(atoi(e)); }
    { const char *e = getenv("DKR_BILINEAR"); if (e && e[0]) gfx_soft_bilinear = e[0] == '1'; }
    { const char *e = getenv("DKR_MAGBILIN"); if (e && e[0]) gfx_soft_magbilin = e[0] == '1'; }
}

/* MENU > CONTROLS (miyoo_remap.c): the screen draws on the menu's surfaces */
static void remap_show(void) { miyoo_show_full(sDraw); }
static void remap_key(int sym, int down) { controller_handheld_key(sym, down); }
static int remap_close(void) { return handheld_power_pending() || miyoo_sleepsave_menu_should_close(); }

void handheld_menu_run(struct SDL_Surface *screen) {
    if (!sInited || !screen) return;
    port_audio_out_set_muted(1);
    snapshot_game_frame();
    int cur = I_RESUME, confirm = 0, running = 1, dirty = 1, exiting = 0;
#if defined(VERSION_pal_v80)
    int in_language = 0, sLangChoice = 0;
#endif
#if defined(VERSION_pal_v80)
    sScrollItem = -1;
#endif
    char notice[32] = "";
    while (running) {
        const uint32_t t0 = SDL_GetTicks();
        if (handheld_power_pending()) break; /* SIGTERM: back to the game loop, which exit-saves */
#if defined(MIYOO)
        if (miyoo_sleepsave_menu_should_close()) break; /* POWER: the game loop writes the resume state, then reopens this */
#endif
        SDL_Event ev;
        while (running && SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) { port_request_exit(); exiting = 1; running = 0; break; }
            if (ev.type == SDL_KEYUP) { pass_key_up(&ev); continue; }
            if (ev.type != SDL_KEYDOWN) continue;
#if defined(VERSION_pal_v80)
            if (in_language) {
                switch (ev.key.keysym.sym) {
                case SDLK_ESCAPE: case SDLK_LCTRL: in_language = 0; dirty = 1; break;
                case SDLK_DOWN: sLangChoice = (sLangChoice + 1) % 4; dirty = 1; break;
                case SDLK_UP: sLangChoice = (sLangChoice + 3) % 4; dirty = 1; break;
                case SDLK_SPACE: case SDLK_RETURN: sLanguageSaveFailed = !dkr_menu_language_set(sLangChoice == 1 ? 2 : sLangChoice == 2 ? 1 : sLangChoice); if (sLanguageSaveFailed) handheld_menu_notify(TR("CONFIG SAVE FAILED")); in_language = 0; dirty = 1; break;
                default: break;
                }
                continue;
            }
#endif
            switch (ev.key.keysym.sym) {
            case SDLK_ESCAPE:
                running = 0;
                break;
            case SDLK_LCTRL: /* B */
                if (confirm) { confirm = 0; dirty = 1; }
                else running = 0;
                break;
            case SDLK_DOWN:
                cur = (cur + 1) % I_COUNT;
#if defined(VERSION_pal_v80)
                sScrollItem = -1;
#endif
                confirm = 0; dirty = 1;
                break;
            case SDLK_UP:
                cur = (cur + I_COUNT - 1) % I_COUNT;
#if defined(VERSION_pal_v80)
                sScrollItem = -1;
#endif
                confirm = 0; dirty = 1;
                break;
            case SDLK_LEFT:
                if (cur == I_SAVE || cur == I_LOAD) {
                    if (cur == I_LOAD && sAutoSel) { sAutoSel = 0; sSlot = SLOT_MAX; }
                    else if (cur == I_LOAD && sSlot == SLOT_MIN && AUTO_AVAILABLE()) sAutoSel = 1;
                    else sSlot = sSlot > SLOT_MIN ? sSlot - 1 : SLOT_MAX;
                    confirm = 0; dirty = 1;
                }
                break;
            case SDLK_RIGHT:
                if (cur == I_SAVE || cur == I_LOAD) {
                    if (cur == I_LOAD && sAutoSel) { sAutoSel = 0; sSlot = SLOT_MIN; }
                    else if (cur == I_LOAD && sSlot == SLOT_MAX && AUTO_AVAILABLE()) sAutoSel = 1;
                    else sSlot = sSlot < SLOT_MAX ? sSlot + 1 : SLOT_MIN;
                    confirm = 0; dirty = 1;
                }
                break;
            case SDLK_SPACE: /* A */
            case SDLK_RETURN: /* START */
#if defined(VERSION_pal_v80)
                if (cur == I_LANGUAGE) { sLangChoice = (dkr_menu_language_choice() == 1 ? 2 : dkr_menu_language_choice() == 2 ? 1 : dkr_menu_language_choice()); in_language = 1; dirty = 1; break; }
#endif
                if (cur == I_RESUME) running = 0;
                else if (cur == I_CONTROLS) { miyoo_remap_screen(sDraw, sBackup, remap_show, remap_key, remap_close); confirm = 0; dirty = 1; }
                else if (cur == I_SAVE) {
                    if (confirm || !savestate_slot_valid(sSlot)) {
                        savestate_request_save(sSlot);
                        snprintf(notice, sizeof(notice), TR("SAVED SLOT %d"), sSlot);
                        running = 0;
                    } else { confirm = 1; dirty = 1; }
                } else if (cur == I_LOAD) {
                    const int au = sAutoSel && AUTO_AVAILABLE();
                    if (!au && !savestate_slot_valid(sSlot)) break; /* FREE: nothing to load */
                    if (confirm) {
                        savestate_request_load(au ? QUICKSAVE_SLOT : sSlot);
                        if (au) {
#if defined(VERSION_pal_v80)
                            snprintf(notice, sizeof(notice), "%s", TR("LOADED AUTO SAVE"));
#else
                            snprintf(notice, sizeof(notice), "LOADED AUTO SAVE");
#endif
                        }
                        else snprintf(notice, sizeof(notice), TR("LOADED SLOT %d"), sSlot);
                        running = 0;
                    } else { confirm = 1; dirty = 1; }
#if defined(VERSION_pal_v80)
                } else if (cur == I_RESET) {
                    if (confirm) { port_request_reset(); exiting = 1; running = 0; }
                    else { confirm = 1; dirty = 1; }
#endif
                } else if (cur == I_EXIT) {
                    if (confirm) { savestate_request_exit_save(); exiting = 1; running = 0; }
                    else { confirm = 1; dirty = 1; }
                }
                break;
            default:
                break;
            }
        }
        if (dirty && running) {
#if defined(VERSION_pal_v80)
            if (in_language) { compose_language(sLangChoice); } else
#endif
            { compose_menu(cur, confirm); } miyoo_show_full(sDraw); dirty = 0; }
#if defined(VERSION_pal_v80)
        else if (running && !in_language && miyoo_text_w(TR(ITEM[cur]), 3) > 364) { compose_menu(cur, confirm); miyoo_show_full(sDraw); }
#endif
        const uint32_t dt = SDL_GetTicks() - t0;
        if (dt < 1000 / FPS_MENU) SDL_Delay(1000 / FPS_MENU - dt);
    }
    /* EXIT GAME: muted through the exit save, as on the handheld */
    if (!exiting) port_audio_out_set_muted(0);
    if (notice[0]) handheld_menu_notify(notice);
}

/* At launch with an auto save on the card: RESUME GAME / NEW GAME (NEW asks first: it deletes
 * the auto save). 1 = resume, 0 = new game, -1 = the OS is shutting the game down. */
int handheld_menu_resume_prompt(void) {
    if (!sInited) return 1;
    static const char *OPT[2] = { "RESUME GAME", "NEW GAME" };
    int opt = 0, confirm = 0, dirty = 1, result = -2;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) { } /* anything held from the launch */
    while (result == -2) {
        if (dirty) {
            const int oy = (sDraw->h - MENU_H) / 2; /* 0; the panel's size after a menu on a Mini v4 / Flip */
            SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0));
            text_centered(sDraw, oy + 120, 4, GAME_TITLE, C_TEXT);
            for (int i = 0; i < 2; i++) text_centered(sDraw, oy + 240 + i * 60, 3, START_TR(OPT[i]), i == opt ? C_SEL : C_DIM);
            if (confirm) text_centered(sDraw, oy + 400, 2, START_TR("ARE YOU SURE? (A)"), C_SEL);
            miyoo_show_full(sDraw);
            dirty = 0;
        }
        if (handheld_power_pending()) { result = -1; break; }
        if (!SDL_PollEvent(&ev)) { SDL_Delay(15); continue; }
        if (ev.type == SDL_QUIT) { port_request_exit(); result = 1; break; }
        if (ev.type == SDL_KEYUP) { pass_key_up(&ev); continue; }
        if (ev.type != SDL_KEYDOWN) continue;
        switch (ev.key.keysym.sym) {
        case SDLK_UP: case SDLK_DOWN:
            opt ^= 1; confirm = 0; dirty = 1;
            break;
        case SDLK_SPACE: case SDLK_RETURN:
            if (opt == 0) result = 1;
            else if (confirm) result = 0;
            else { confirm = 1; dirty = 1; }
            break;
        case SDLK_LCTRL:
            if (confirm) { confirm = 0; dirty = 1; }
            break;
        default:
            break;
        }
    }
    if (result >= 0) { SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0)); miyoo_show_full(sDraw); }
    return result;
}

/* Headless check (DKR_MENU_TEST=<dir>): every menu state, the prompt and a notice to PPM. */
static void dump_ppm(SDL_Surface *s, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", s->w, s->h);
    for (int y = 0; y < s->h; y++) {
        const uint32_t *row = (const uint32_t *)((uint8_t *)s->pixels + y * s->pitch);
        for (int x = 0; x < s->w; x++) {
            const uint8_t rgb[3] = { (uint8_t)(row[x] >> 16), (uint8_t)(row[x] >> 8), (uint8_t)row[x] };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

void handheld_menu_test_dump(const char *dir) {
    if (!sInited) return;
    char path[512];
    for (int y = 0; y < MENU_H; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
        for (int x = 0; x < MENU_W; x++) row[x] = 0xFF1A2640u;
    }
    miyoo_remap_test_dump(sDraw, sBackup, dir); /* MENU > CONTROLS */
    for (int i = 0; i < I_COUNT; i++) {
        compose_menu(i, 0);
        snprintf(path, sizeof(path), "%s/menu_%02d.ppm", dir, i);
        dump_ppm(sDraw, path);
    }
    compose_menu(I_EXIT, 1);
    snprintf(path, sizeof(path), "%s/menu_%02d_confirm.ppm", dir, I_EXIT);
    dump_ppm(sDraw, path);
    SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0));
    text_centered(sDraw, 120, 4, GAME_TITLE, C_TEXT);
    text_centered(sDraw, 240, 3, "RESUME GAME", C_SEL);
    text_centered(sDraw, 300, 3, "NEW GAME", C_DIM);
    snprintf(path, sizeof(path), "%s/prompt.ppm", dir);
    dump_ppm(sDraw, path);
    compose_menu(I_RESUME, 0);
    handheld_menu_notify("SAVED SLOT 1");
    miyoo_menu_overlay(sDraw);
    snprintf(path, sizeof(path), "%s/notice.ppm", dir);
    dump_ppm(sDraw, path);
}

#endif /* MIYOO */
