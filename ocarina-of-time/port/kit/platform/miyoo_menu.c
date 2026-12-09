extern void miyoo_glyph_extended(unsigned cp, unsigned char rows[11]);
/**
 * Miyoo Mini in-game menu (MENU button) -- the handheld_menu.h API on a 640x480 screen.
 *
 * The Mini's OS already owns volume and brightness, so the menu has none. It needs nothing from the card: an 8x8
 * bitmap font (miyoo_font.h) scaled up, drawn over a dimmed snapshot of the last game frame.
 *
 * Items: RESUME, SAVE STATE, LOAD STATE, CONTROLS (miyoo_remap.c), OPTIONS (miyoo_options.c: the game's settings,
 * its hh_options.c table), EXIT GAME.
 * Keys (the Mini's SDL): up/down choose, left/right change the slot, A (Space) activates
 * (twice where it asks "Are you sure?"), B (Left Ctrl) backs out of a question or resumes,
 * MENU (Escape) resumes.
 * Notifications (SAVED SLOT n, ...) show for two seconds in the top-left corner of the game
 * picture: gfx_sdl12.c draws them on each presented frame (miyoo_menu_overlay).
 */
#if defined(MIYOO)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <SDL/SDL.h>
#include "hh_game.h"
#include "handheld_menu.h"
#include "savestate.h"
#include "miyoo_font.h"
#include "miyoo_remap.h"
#include "miyoo_options.h"
#include "versions.h"
#if OOT_PAL
#include "miyoo_guide.h"
#include "oot_image_adapter.h"
#include <sys/stat.h>
#include <unistd.h>
extern int port_guide_auto_query(void *, const char *);
extern int port_guide_auto_supported(const char *);
extern int port_oot_language(void);
extern const char *port_save_dir(void);
extern const char *port_save_path(const char *);
#endif
#if OOT_PAL
#include "miyoo_i18n.h"
extern void port_request_reset(void);
#endif
#if defined(MIYOO)
#include "miyoo_sleepsave.h"
#endif

#ifndef HH_GAME_TITLE
#define HH_GAME_TITLE HH_GAME_ID /* the heading: hh_game.h's HH_GAME_TITLE ("OCARINA OF TIME") */
#endif

#define SCREEN_W 640
#define SCREEN_H 480
#define FPS_MENU 30
#define NOTICE_MS 2000

extern void gfx_sdl12_set_display_mode(int mode);
extern void gfx_sdl12_set_res_dynamic(int on);
extern void gfx_sdl12_set_res_pct(int pct);
extern int gfx_soft_bilinear, gfx_soft_magbilin;
extern void port_request_exit(void);
extern void port_audio_out_set_muted(int muted);
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern void controller_handheld_key(int sym, int down) __attribute__((weak));
extern int gfx_miyoo_term_pending(void); /* gfx_sdl12.c: the OS has sent SIGTERM (not yet handled) */

#if OOT_PAL
enum { I_RESUME, I_SAVE, I_LOAD, I_CONTROLS, I_OPTIONS, I_GUIDE, I_LANGUAGE, I_RESET, I_EXIT, I_COUNT };
static const enum miyoo_text_id ITEM[I_COUNT] = { MT_RESUME, MT_SAVE, MT_LOAD, MT_CONTROLS, MT_OPTIONS, MT_GUIDE, MT_LANGUAGE, MT_RESET_GAME, MT_EXIT };
#else
enum { I_RESUME, I_SAVE, I_LOAD, I_CONTROLS, I_OPTIONS, I_EXIT, I_COUNT };
static const char *ITEM[I_COUNT] = { "RESUME", "SAVE STATE", "LOAD STATE", "CONTROLS", "OPTIONS", "EXIT GAME" };
#endif
#define SLOT_MIN 1
#define SLOT_MAX 9

static SDL_Surface *sScreenPtr SAVESTATE_EXCLUDE;
static SDL_Surface *sBackup SAVESTATE_EXCLUDE, *sDraw SAVESTATE_EXCLUDE; /* dimmed frozen frame, compose */
static int sSlot SAVESTATE_EXCLUDE = SLOT_MIN;
static int sAutoSel SAVESTATE_EXCLUDE; /* LOAD: the auto save (EXIT GAME / SIGTERM), one step left of slot 1 */
static int sInited SAVESTATE_EXCLUDE;
#if OOT_PAL
static char sNotice[96] SAVESTATE_EXCLUDE;
#else
static char sNotice[40] SAVESTATE_EXCLUDE;
#endif
static volatile uint32_t sNoticeUntil SAVESTATE_EXCLUDE;
#define AUTO_AVAILABLE() savestate_slot_valid(QUICKSAVE_SLOT)

static const uint32_t C_TEXT = 0xFFECECECu, C_DIM = 0xFF808080u, C_SEL = 0xFFFFC040u, C_PANEL = 0xFF101418u,
                      C_EDGE = 0xFF505860u;

/// -------- drawing (32-bit 0xAARRGGBB surfaces) --------
static void fill(SDL_Surface *s, int x, int y, int w, int h, uint32_t c) {
    SDL_Rect r = { (Sint16)x, (Sint16)y, (Uint16)w, (Uint16)h };
    SDL_FillRect(s, &r, SDL_MapRGB(s->format, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
}

/* Text with its top-left at x, y, each font pixel k x k screen pixels. Needs the surface locked
 * (sDraw and sBackup are software surfaces: never). */
/* exported for the first-start screens (hh_romscreen.c) */
void miyoo_text(SDL_Surface *s, int x, int y, int k, const char *t, uint32_t c) {
    const uint32_t px = SDL_MapRGB(s->format, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
    const int bpp = s->format->BytesPerPixel;
#if OOT_PAL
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
#if OOT_PAL
        for (int gy = -3; gy < 8; gy++)
#else
        for (int gy = 0; gy < 8; gy++)
#endif
            for (int gx = 0; gx < 8; gx++) {
                if (!(g[gy] & (1u << gx))) continue;
                for (int dy = 0; dy < k; dy++) {
                    const int yy = y + gy * k + dy;
                    if (yy < 0 || yy >= s->h) continue;
#if OOT_PAL
                    if (yy < s->clip_rect.y || yy >= s->clip_rect.y + s->clip_rect.h) continue;
#endif
                    uint8_t *row = (uint8_t *)s->pixels + yy * s->pitch;
                    for (int dx = 0; dx < k; dx++) {
                        const int xx = x + gx * k + dx;
                        if (xx < 0 || xx >= s->w) continue;
#if OOT_PAL
                        if (xx < s->clip_rect.x || xx >= s->clip_rect.x + s->clip_rect.w) continue;
#endif
                        if (bpp == 4) ((uint32_t *)row)[xx] = px;
                        else if (bpp == 2) ((uint16_t *)row)[xx] = (uint16_t)px;
                    }
                }
            }
#if OOT_PAL
        x += 8 * k;
#endif
    }
}
int miyoo_text_w(const char *t, int k) {
#if OOT_PAL
    return miyoo_utf8_width(t, k);
#else
    return (int)strlen(t) * 8 * k;
#endif
}
static void text_centered(SDL_Surface *s, int cy, int k, const char *t, uint32_t c) {
    miyoo_text(s, (s->w - miyoo_text_w(t, k)) / 2, cy - 4 * k, k, t, c);
}
#if OOT_PAL
static void text_centered_fit(SDL_Surface *s, int cy, int k, int max_w, const char *t, uint32_t c) {
    if (miyoo_text_w(t, k) > max_w && k > 1) k = 1;
    text_centered(s, cy, k, t, c);
}
#endif


/* The menu's surfaces at w x h: 640x480, or the panel's size on a larger Mini v4 / Flip panel. 0: not possible (the
 * old ones kept). */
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

extern int gfx_miyoo_backdrop_size(int *w, int *h); /* gfx_sdl12.c: the frame as the larger panel shows it */
extern int gfx_miyoo_backdrop(uint32_t *dst, int w, int h, int pitch);

/* The last game frame, dimmed to 40%, doubled to the screen -- on a larger Mini v4 / Flip panel (752x560) the frame as
 * the game showed it there, the whole panel (gfx_miyoo_backdrop), the menu drawn at its centre. */
static void snapshot_game_frame(void) {
    int w = 0, h = 0;
    if (gfx_miyoo_backdrop_size(&w, &h) && (w != SCREEN_W || h != SCREEN_H) && menu_size(w, h) &&
        gfx_miyoo_backdrop((uint32_t *)sBackup->pixels, w, h, sBackup->pitch)) {
        for (int y = 0; y < h; y++) {
            uint32_t *d = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
            for (int x = 0; x < w; x++) {
                const uint32_t p = d[x];
                d[x] = 0xFF000000u | (((p >> 16 & 0xFF) * 2 / 5) << 16) | (((p >> 8 & 0xFF) * 2 / 5) << 8) | ((p & 0xFF) * 2 / 5);
            }
        }
        return;
    }
    if (!menu_size(SCREEN_W, SCREEN_H)) return;
    uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
    if (!sBackup) return;
    for (int y = 0; y < SCREEN_H; y++) {
        uint32_t *dst = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
        if (!fb || w <= 0 || h <= 0) { memset(dst, 0, SCREEN_W * 4); continue; }
        const uint32_t *src = fb + (y * h / SCREEN_H) * w;
        for (int x = 0; x < SCREEN_W; x++) {
            const uint32_t p = src[x * w / SCREEN_W];
            dst[x] = 0xFF000000u | (((p >> 16 & 0xFF) * 2 / 5) << 16) | (((p >> 8 & 0xFF) * 2 / 5) << 8) | ((p & 0xFF) * 2 / 5);
        }
    }
}

static void panel(SDL_Surface *s, int x, int y, int w, int h) {
    fill(s, x - 2, y - 2, w + 4, h + 4, C_EDGE);
    fill(s, x, y, w, h, C_PANEL);
}

static void slot_label(char *buf, size_t n, int item) {
#if OOT_PAL
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf, n, "%s", miyoo_i18n(MT_AUTO_SAVE));
    else snprintf(buf, n, miyoo_i18n(MT_SLOT), sSlot);
#else
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf, n, "<  AUTO SAVE  >");
    else snprintf(buf, n, "<   SLOT %d   >", sSlot);
#endif
}

#if OOT_PAL
static int sScrollItem SAVESTATE_EXCLUDE = -1;
static uint32_t sScrollSince SAVESTATE_EXCLUDE;
#endif

static void compose_menu(int cur, int confirm) {
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
#if OOT_PAL
    /* One extra OoT entry needs another row beyond Paper Mario's 374px panel. */
    const int pw = 420, ph = 429, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
#else
    const int pw = 420, ph = 418, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
#endif
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, py + 34, 3, HH_GAME_TITLE, C_TEXT);
    fill(sDraw, px + 30, py + 62, pw - 60, 2, C_EDGE);
#if OOT_PAL
    int label_scale = 3;
    for (int i = 0; i < I_COUNT; ++i)
        while (label_scale > 1 && miyoo_text_w(miyoo_i18n(ITEM[i]), label_scale) > pw - 56) --label_scale;
#endif
    for (int i = 0; i < I_COUNT; i++) {
#if OOT_PAL
        const int cy = py + 92 + i * 31;
        const char *label = miyoo_i18n(ITEM[i]);
        if (i == cur) fill(sDraw, px + 20, cy - 14, pw - 40, 28, 0xFF283038u);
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
        const int cy = py + 100 + i * 44;
        if (i == cur) fill(sDraw, px + 20, cy - 18, pw - 40, 36, 0xFF283038u);
        text_centered(sDraw, cy, 3, ITEM[i], i == cur ? C_SEL : C_TEXT);
#endif
    }
    char buf[48];
    const int info_y = py + ph - 44;
    if (cur == I_SAVE || cur == I_LOAD) {
        const int au = cur == I_LOAD && sAutoSel && AUTO_AVAILABLE();
        slot_label(buf, sizeof(buf), cur);
        text_centered(sDraw, info_y - 12, 2, buf, C_TEXT);
#if OOT_PAL
        text_centered(sDraw, info_y + 14, 2, miyoo_i18n(confirm ? MT_SURE : (au || savestate_slot_valid(sSlot)) ? MT_USED : MT_FREE), confirm ? C_SEL : C_DIM);
    } else if (cur == I_RESET && confirm) {
        text_centered_fit(sDraw, info_y - 22, 2, pw - 40, miyoo_i18n(MT_RESET_WARNING), C_TEXT);
        text_centered(sDraw, info_y - 3, 2, miyoo_i18n(MT_RESET_SURE), C_SEL);
        text_centered(sDraw, info_y + 18, 2, miyoo_i18n(MT_RESET_CANCEL), C_DIM);
    } else if (cur == I_EXIT && confirm) {
        text_centered(sDraw, info_y, 2, miyoo_i18n(MT_SURE), C_SEL);
    } else {
        text_centered_fit(sDraw, info_y, 2, pw - 40, miyoo_i18n(MT_BACK_HINT), C_DIM);
#else
        text_centered(sDraw, info_y + 14, 2, confirm ? "ARE YOU SURE? (A)" : (au || savestate_slot_valid(sSlot)) ? "USED" : "FREE",
                      confirm ? C_SEL : C_DIM);
    } else if (cur == I_EXIT && confirm) {
        text_centered(sDraw, info_y, 2, "ARE YOU SURE? (A)", C_SEL);
    } else {
        text_centered(sDraw, info_y, 2, "A: SELECT   B/MENU: BACK", C_DIM);
#endif
    }
}

#if OOT_PAL
static void compose_language(int choice) {
    static const enum miyoo_text_id ids[] = { MT_AUTO, MT_ENGLISH, MT_GERMAN, MT_FRENCH };
    const int pw = 300, ph = 220, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, py + 34, 3, miyoo_i18n(MT_LANGUAGE), C_TEXT);
    for (int i = 0; i < 4; i++) {
        int cy = py + 78 + i * 34;
        if (i == choice) fill(sDraw, px + 18, cy - 16, pw - 36, 32, 0xFF283038u);
        text_centered(sDraw, cy, 2, miyoo_i18n(ids[i]), i == choice ? C_SEL : C_TEXT);
    }
}
#endif

extern int gfx_miyoo_rotate(void); /* gfx_sdl12.c: the panel wants the picture turned 180 degrees */

static void dump_ppm(SDL_Surface *s, const char *path);
/* <GAME>_MENU_SHOT=<dir> (tests): every picture the menu shows (CONTROLS and OPTIONS too) to <dir>/shot_NNNN.ppm */
static void shot(void) {
    static const char *dir SAVESTATE_EXCLUDE;
    static int n SAVESTATE_EXCLUDE = -1;
    char path[512];
    if (n < 0) { dir = getenv(HH_ENV("MENU_SHOT")); n = 0; }
    if (!dir || !dir[0]) return;
    snprintf(path, sizeof(path), "%s/shot_%04d.ppm", dir, n++);
    dump_ppm(sDraw, path);
}

static void show(SDL_Surface *screen) {
    if (!screen) return;
    shot();
    if (gfx_miyoo_rotate() && screen->format->BitsPerPixel == 32 && screen->w == SCREEN_W && screen->h == SCREEN_H) {
        if (SDL_MUSTLOCK(screen)) SDL_LockSurface(screen);
        for (int y = 0; y < SCREEN_H; y++) {
            const uint32_t *src = (const uint32_t *)((uint8_t *)sDraw->pixels + y * sDraw->pitch);
            uint32_t *dst = (uint32_t *)((uint8_t *)screen->pixels + (SCREEN_H - 1 - y) * screen->pitch);
            for (int x = 0; x < SCREEN_W; x++) dst[SCREEN_W - 1 - x] = src[x] | 0xFF000000u;
        }
        if (SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
    } else if (screen->format->BitsPerPixel == 32 && (screen->w > SCREEN_W || screen->h > SCREEN_H)) {
        /* a larger panel (Mini v4 / Flip, gfx_sdl12.c <GAME>_FLIPFILL): the menu (640x480 centred on black, or the panel's size
         * with the game's picture all over it, snapshot_game_frame), turned */
        const int W = screen->w, H = screen->h, MW = sDraw->w < W ? sDraw->w : W, MH = sDraw->h < H ? sDraw->h : H;
        const int ox = (W - MW) / 2, oy = (H - MH) / 2, rot = gfx_miyoo_rotate();
        if (SDL_MUSTLOCK(screen)) SDL_LockSurface(screen);
        for (int y = 0; y < H; y++) memset((uint8_t *)screen->pixels + y * screen->pitch, 0, (size_t)W * 4);
        for (int y = 0; y < MH; y++) {
            const uint32_t *src = (const uint32_t *)((uint8_t *)sDraw->pixels + y * sDraw->pitch);
            const int dy = rot ? H - 1 - (oy + y) : oy + y;
            uint32_t *dst = (uint32_t *)((uint8_t *)screen->pixels + dy * screen->pitch);
            for (int x = 0; x < MW; x++) dst[rot ? W - 1 - (ox + x) : ox + x] = src[x] | 0xFF000000u;
        }
        if (SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
    } else {
        SDL_BlitSurface(sDraw, NULL, screen, NULL);
    }
    SDL_Flip(screen);
}

/* A key let go while the menu is up must be let go in the game too (the kit's B6). */
static void pass_key_up(const SDL_Event *ev) {
    if (controller_handheld_key) controller_handheld_key(ev->key.keysym.sym, 0);
}

/// -------- public API (handheld_menu.h) --------
void handheld_menu_notify(const char *msg) {
#if OOT_PAL
    int slot, n = 0;
    if (sscanf(msg, "SAVED SLOT %d%n", &slot, &n) == 1 && msg[n] == '\0')
        snprintf(sNotice, sizeof(sNotice), miyoo_i18n(MT_SAVED_SLOT), slot);
    else if (sscanf(msg, "LOADED SLOT %d%n", &slot, &n) == 1 && msg[n] == '\0')
        snprintf(sNotice, sizeof(sNotice), miyoo_i18n(MT_LOADED_SLOT), slot);
    else {
        static const struct { const char *text; enum miyoo_text_id id; } labels[] = {
            {"SAVE FAILED", MT_SAVE_FAILED}, {"LOAD FAILED", MT_LOAD_FAILED},
            {"GAME SAVE FAILED", MT_GAME_SAVE_FAILED}, {"SAVING", MT_SAVING},
            {"LOADED AUTO SAVE", MT_LOADED_AUTO}
        };
        const char *translated = msg;
        for (unsigned i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i)
            if (!strcmp(msg, labels[i].text)) { translated = miyoo_i18n(labels[i].id); break; }
        snprintf(sNotice, sizeof(sNotice), "%s", translated);
    }
#else
    snprintf(sNotice, sizeof(sNotice), "%s", msg);
#endif
    sNoticeUntil = SDL_GetTicks() + NOTICE_MS;
    if (sNoticeUntil == 0) sNoticeUntil = 1;
}

/* A notice the process quits right after (EXIT GAME's "SAVE FAILED", kit k1.7): no frame follows to
 * carry it, so it goes on the screen now, over the dimmed last frame, for a moment (miyoo64
 * miyoo/kit/platform/miyoo_menu.c, with this file's own show()). */
void handheld_menu_notify_wait(const char *msg) {
    handheld_menu_notify(msg);
    if (!sInited || !sScreenPtr) return;
    snapshot_game_frame();
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    panel(sDraw, (sDraw->w - 420) / 2, (sDraw->h - 120) / 2, 420, 120);
#if OOT_PAL
    text_centered(sDraw, sDraw->h / 2, miyoo_text_w(sNotice, 3) <= 380 ? 3 : 1, sNotice, C_SEL);
#else
    text_centered(sDraw, sDraw->h / 2, 3, msg, C_SEL);
#endif
    show(sScreenPtr);
    SDL_Delay(1500);
}

/* <GAME>_MENU_KEYS="<frame>:<key> <key>...;<frame>:..." (tests): at that presented frame, the keys pushed as the
 * Mini's buttons are (menu up down left right a b x y start select), each a press and a release, so a headless run
 * can open the menu, walk its pages and leave. Counted on the present thread (miyoo_menu_overlay). */
static void key_script(void) {
    static const char *sScript SAVESTATE_EXCLUDE;
    static int sInit SAVESTATE_EXCLUDE, sFrame SAVESTATE_EXCLUDE;
    static const struct { const char *name; int sym; } kKeys[] = {
        { "menu", SDLK_ESCAPE }, { "up", SDLK_UP }, { "down", SDLK_DOWN }, { "left", SDLK_LEFT }, { "right", SDLK_RIGHT },
        { "a", SDLK_SPACE }, { "b", SDLK_LCTRL }, { "x", SDLK_LSHIFT }, { "y", SDLK_LALT }, { "start", SDLK_RETURN },
        { "select", SDLK_RCTRL },
    };
    if (!sInit) { sInit = 1; sScript = getenv(HH_ENV("MENU_KEYS")); }
    if (!sScript || !sScript[0]) return;
    sFrame++;
    for (const char *p = sScript; *p;) {
        const int at = atoi(p);
        const char *colon = strchr(p, ':'), *end = strchr(p, ';');
        if (!end) end = p + strlen(p);
        if (colon && colon < end && at == sFrame) {
            fprintf(stderr, "menu keys: frame %d: %.*s\n", sFrame, (int)(end - colon - 1), colon + 1);
            for (const char *k = colon + 1; k < end;) {
                while (k < end && *k == ' ') k++;
                const char *e = k;
                while (e < end && *e != ' ') e++;
                for (unsigned i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]); i++) {
                    if ((size_t)(e - k) != strlen(kKeys[i].name) || strncmp(k, kKeys[i].name, (size_t)(e - k)) != 0) continue;
                    SDL_Event ev;
                    memset(&ev, 0, sizeof(ev));
                    ev.type = SDL_KEYDOWN;
                    ev.key.state = SDL_PRESSED;
                    ev.key.keysym.sym = (SDLKey)kKeys[i].sym;
                    SDL_PushEvent(&ev);
                    ev.type = SDL_KEYUP;
                    ev.key.state = SDL_RELEASED;
                    SDL_PushEvent(&ev);
                }
                k = e;
            }
        }
        p = *end ? end + 1 : end;
    }
}

/* gfx_sdl12.c's present thread, on the frame before it is doubled and turned: the current
 * notification, if any. */
void miyoo_menu_overlay(SDL_Surface *screen) {
    key_script();
    const uint32_t until = sNoticeUntil;
    if (!until || !screen) return;
    if ((int32_t)(SDL_GetTicks() - until) >= 0) { sNoticeUntil = 0; return; }
    char msg[sizeof(sNotice)];
    memcpy(msg, sNotice, sizeof(msg));
    msg[sizeof(msg) - 1] = 0;
    /* sized for the 640x480 screen: at 320x240 (the game's picture, doubled later) all halved */
    const int k = screen->w >= 640 ? 2 : 1, m = 4 * k, w = miyoo_text_w(msg, k) + 8 * k, h = 14 * k, bpp = screen->format->BytesPerPixel;
    for (int y = m; y < m + h && y < screen->h; y++) /* a black box, written directly: the surface may be locked */
        memset((uint8_t *)screen->pixels + y * screen->pitch + m * bpp, 0, (size_t)((w < screen->w - m ? w : screen->w - m) * bpp));
    miyoo_text(screen, m + 4 * k, m + 3 * k, k, msg, C_TEXT);
}

void handheld_menu_init(struct SDL_Surface *screen) {
    sScreenPtr = (SDL_Surface *)screen;
    sBackup = SDL_CreateRGBSurface(SDL_SWSURFACE, SCREEN_W, SCREEN_H, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    sDraw = SDL_CreateRGBSurface(SDL_SWSURFACE, SCREEN_W, SCREEN_H, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    sInited = sBackup != NULL && sDraw != NULL;
    /* the settings handheld_menu.c's settings_load makes: the 3D at 100% (or <GAME>_INTRES) with SMOOTH */
    { const char *b = getenv(HH_ENV("MAGBILIN")); gfx_soft_magbilin = (b && b[0] == '1'); }
    gfx_sdl12_set_display_mode(HH_DISPLAY_CONVERT);
    gfx_sdl12_set_res_dynamic(0);
    {
        const char *r = getenv(HH_ENV("INTRES"));
#ifndef HH_DEFAULT_3D_PCT
#define HH_DEFAULT_3D_PCT 100
#endif
        gfx_sdl12_set_res_pct(r && atoi(r) > 0 ? atoi(r) : HH_DEFAULT_3D_PCT);
    }
    gfx_soft_bilinear = 1;
}

/* MENU > CONTROLS (miyoo_remap.c): the screen draws on the menu's surfaces */
static SDL_Surface *sRemapScreen SAVESTATE_EXCLUDE;
static void remap_show(void) { show(sRemapScreen); }
static void remap_key(int sym, int down) { if (controller_handheld_key) controller_handheld_key(sym, down); }
static int remap_close(void) { return miyoo_sleepsave_menu_should_close(); }
/* MENU > OPTIONS (miyoo_options.c): the same surfaces; SIGTERM ends it too (the menu then returns to the game loop) */
static int options_close(void) { return miyoo_sleepsave_menu_should_close() || gfx_miyoo_term_pending(); }

void handheld_menu_run(struct SDL_Surface *screen_) {
    SDL_Surface *screen = (SDL_Surface *)screen_;
    if (!sInited || !screen) return;
    port_audio_out_set_muted(1);
    snapshot_game_frame();
    int cur = I_RESUME, confirm = 0, running = 1, dirty = 1, exiting = 0;
#if OOT_PAL
    int in_language = 0, sLangChoice = 0;
#endif
#if OOT_PAL
    sScrollItem = -1;
#endif
    while (running) {
        if (gfx_miyoo_term_pending()) break; /* SIGTERM: back to the game loop, which exit-saves */
#if defined(MIYOO)
        if (miyoo_sleepsave_menu_should_close()) break; /* POWER: the game loop writes the resume state, then reopens this */
#endif
        const uint32_t t0 = SDL_GetTicks();
        SDL_Event ev;
        while (running && SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) { port_request_exit(); exiting = 1; running = 0; break; }
            if (ev.type == SDL_KEYUP) { pass_key_up(&ev); continue; }
            if (ev.type != SDL_KEYDOWN) continue;
#if OOT_PAL
            if (in_language) {
                switch (ev.key.keysym.sym) {
                case SDLK_ESCAPE: case SDLK_LCTRL: in_language = 0; dirty = 1; break;
                case SDLK_DOWN: sLangChoice = (sLangChoice + 1) % 4; dirty = 1; break;
                case SDLK_UP: sLangChoice = (sLangChoice + 3) % 4; dirty = 1; break;
                case SDLK_SPACE: case SDLK_RETURN: miyoo_i18n_choose(sLangChoice - 1); in_language = 0; dirty = 1; break;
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
#if OOT_PAL
                sScrollItem = -1;
#endif
                confirm = 0; dirty = 1;
                break;
            case SDLK_UP:
                cur = (cur + I_COUNT - 1) % I_COUNT;
#if OOT_PAL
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
#if OOT_PAL
                if (cur == I_LANGUAGE) { sLangChoice = miyoo_i18n_manual() + 1; in_language = 1; dirty = 1; break; }
#endif
                if (cur == I_RESUME) running = 0;
                else if (cur == I_CONTROLS) { sRemapScreen = screen; miyoo_remap_screen(sDraw, sBackup, remap_show, remap_key, remap_close); confirm = 0; dirty = 1; }
                else if (cur == I_OPTIONS) { sRemapScreen = screen; miyoo_options_screen(sDraw, sBackup, remap_show, remap_key, options_close); confirm = 0; dirty = 1; }
#if OOT_PAL
                else if (cur == I_GUIDE) {
                    setenv("GUIDE_TOOLS_DIR", "./tools", 0);
                    setenv("GUIDE_RESOURCE_ROOT", miyoo_guide_resource_root(), 1);
                    char root[1024],font[1024],progress[1024],settings[1024];struct stat st;
                    if (!miyoo_guide_path(root,sizeof root,"guides/OcarinaOfTimePAL") ||
                        !miyoo_guide_path(font,sizeof font,"fonts/DejaVuSans.ttf") ||
                        !miyoo_guide_path(progress,sizeof progress,"progress/ocarina-of-time-pal.txt") ||
                        !miyoo_guide_path(settings,sizeof settings,"settings/ocarina-of-time-pal.ini")) {
                        handheld_menu_notify("GUIDE UNAVAILABLE"); break;
                    }
                    if(stat(font,&st) || !S_ISREG(st.st_mode) || access(font,R_OK)) {handheld_menu_notify_wait("GUIDE FONT MISSING");}
                    else if(stat(port_save_dir(),&st) || !S_ISDIR(st.st_mode)) {handheld_menu_notify("GUIDE DATA UNAVAILABLE");}
                    else {
                        MiyooGuideConfig cfg={"ocarina-of-time-pal",root,font,progress,settings};
                        char converter_path[1024],image_output[1024],symbol_map[1024],converter_installer[1024],ca[1024];
                        const char *tools=getenv("GUIDE_TOOLS_DIR"),*rom=getenv("OOT_ROM");
                        if(!tools)tools="./tools";
                        if(!rom || !*rom)rom="/mnt/SDCARD/Roms/N64/OcarinaOfTime-PAL-1.0.z64";
                        if(!miyoo_guide_path(converter_path,sizeof converter_path,"tools/OcarinaOfTimePAL/oot-pal-image-converter") || !miyoo_guide_path(ca,sizeof ca,"catalog/ca-bundle.crt") || !miyoo_guide_path(image_output,sizeof image_output,"guides/OcarinaOfTimePAL/standard/images")) {handheld_menu_notify("GUIDE UNAVAILABLE"); break;}
                        snprintf(converter_installer,sizeof converter_installer,"%s/guide_converter_install.sh",tools);
                        snprintf(symbol_map,sizeof symbol_map,"%s/oot-standard-symbols.tsv",tools);
                        OotImageAdapter image_adapter={converter_path,rom,image_output,converter_installer,root,ca};
                        miyoo_guide_set_shared_images("ocarina-of-time-pal","standard",symbol_map,image_output);
                        miyoo_guide_set_image_action(oot_image_action,&image_adapter);
                        sRemapScreen=screen;miyoo_guide_set_language(miyoo_i18n_language());miyoo_guide_set_auto(port_guide_auto_query,NULL);miyoo_guide_set_capability(port_guide_auto_supported);miyoo_guide_set_auto_package("ocarina-of-time-pal","standard");
                        int rc=miyoo_guide_packages(sDraw,remap_show,remap_key,options_close,&cfg,NULL);
                        miyoo_guide_set_image_action(NULL,NULL);
                        miyoo_guide_set_shared_images(NULL,NULL,NULL,NULL);
                        miyoo_guide_set_auto_package(NULL,NULL);miyoo_guide_set_auto(NULL,NULL);miyoo_guide_set_capability(NULL);
                        if(rc<0){port_request_exit();exiting=1;running=0;}else if(rc>0)handheld_menu_notify("GUIDE UNAVAILABLE");
                    }
                    confirm=0;dirty=1;
                }
#endif
                else if (cur == I_SAVE) {
                    if (confirm || !savestate_slot_valid(sSlot)) { savestate_request_save(sSlot); running = 0; }
                    else { confirm = 1; dirty = 1; }
                } else if (cur == I_LOAD) {
                    const int au = sAutoSel && AUTO_AVAILABLE();
                    if (!au && !savestate_slot_valid(sSlot)) break; /* FREE: nothing to load */
                    if (confirm) { savestate_request_load(au ? QUICKSAVE_SLOT : sSlot); running = 0; }
                    else { confirm = 1; dirty = 1; }
#if OOT_PAL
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
            /* one picture a key (a scripted test, <GAME>_MENU_KEYS, pushes several at once and looks at each) */
            if (dirty && running) {
#if OOT_PAL
            if (in_language) { compose_language(sLangChoice); } else
#endif
            { compose_menu(cur, confirm); } show(screen); dirty = 0; }
        }
        if (dirty && running) {
#if OOT_PAL
            if (in_language) { compose_language(sLangChoice); } else
#endif
            { compose_menu(cur, confirm); } show(screen); dirty = 0; }
#if OOT_PAL
        else if (running && !in_language && miyoo_text_w(miyoo_i18n(ITEM[cur]), 3) > 364) { compose_menu(cur, confirm); show(screen); }
#endif
        const uint32_t dt = SDL_GetTicks() - t0;
        if (dt < 1000 / FPS_MENU) SDL_Delay(1000 / FPS_MENU - dt);
    }
    /* EXIT GAME: muted through the exit save, as on the handheld */
    if (!exiting) port_audio_out_set_muted(0);
}

/* At launch with an auto save on the card: RESUME GAME / NEW GAME (NEW asks first: it deletes
 * the auto save). 1 = resume, 0 = new game. */
int handheld_menu_resume_prompt(void) {
    SDL_Surface *screen = sScreenPtr;
    if (!sInited || !screen) return 1;
#if OOT_PAL
    static const enum miyoo_text_id OPT[2] = { MT_RESUME_GAME, MT_NEW_GAME };
#else
    static const char *OPT[2] = { "RESUME GAME", "NEW GAME" };
#endif
    int opt = 0, confirm = 0, dirty = 1, result = -2;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) { } /* anything held from the launch */
    while (result == -2) {
        if (gfx_miyoo_term_pending()) {
            /* the OS is ending the game before it began: quit, the auto save as it was (nothing new
             * to save yet; the next start asks again) */
            fprintf(stderr, "miyoo_menu: SIGTERM at the resume prompt; auto save kept, quitting\n");
            fflush(NULL);
            SDL_Quit();
            exit(0);
        }
        if (dirty) {
            const int oy = (sDraw->h - SCREEN_H) / 2; /* 0; the panel's size after a menu on a Mini v4 / Flip */
            SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0));
#if OOT_PAL
            int title_scale = 4;
            while (title_scale > 1 && miyoo_text_w(HH_GAME_TITLE, title_scale) > sDraw->w - 32) --title_scale;
            text_centered(sDraw, oy + 120, title_scale, HH_GAME_TITLE, C_TEXT);
            for (int i = 0; i < 2; i++) text_centered(sDraw, oy + 240 + i * 60, 3, miyoo_i18n(OPT[i]), i == opt ? C_SEL : C_DIM);
            if (confirm) text_centered(sDraw, oy + 400, 2, miyoo_i18n(MT_SURE), C_SEL);
#else
            text_centered(sDraw, oy + 120, 4, HH_GAME_TITLE, C_TEXT);
            for (int i = 0; i < 2; i++) text_centered(sDraw, oy + 240 + i * 60, 3, OPT[i], i == opt ? C_SEL : C_DIM);
            if (confirm) text_centered(sDraw, oy + 400, 2, "ARE YOU SURE? (A)", C_SEL);
#endif
            show(screen);
            dirty = 0;
        }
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
    SDL_FillRect(screen, NULL, 0);
    SDL_Flip(screen);
    return result;
}

/* Headless check (<GAME>_MENU_TEST=<dir>): every menu state and the prompt to PPM. */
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
    for (int y = 0; y < SCREEN_H; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
        for (int x = 0; x < SCREEN_W; x++) row[x] = 0xFF1A2640u;
    }
    miyoo_remap_test_dump(sDraw, sBackup, dir); /* MENU > CONTROLS */
    miyoo_options_test_dump(sDraw, sBackup, dir); /* MENU > OPTIONS */
    for (int i = 0; i < I_COUNT; i++) {
        compose_menu(i, 0);
        snprintf(path, sizeof(path), "%s/menu_%02d.ppm", dir, i);
        dump_ppm(sDraw, path);
    }
    compose_menu(I_EXIT, 1);
    snprintf(path, sizeof(path), "%s/menu_%02d_confirm.ppm", dir, I_EXIT);
    dump_ppm(sDraw, path);
    handheld_menu_notify("SAVED SLOT 1");
    miyoo_menu_overlay(sDraw);
    snprintf(path, sizeof(path), "%s/notice.ppm", dir);
    dump_ppm(sDraw, path);
}

#endif /* MIYOO */
