extern void miyoo_glyph_extended(unsigned cp, unsigned char rows[11]);
/**
 * Miyoo Mini in-game menu (MENU button) -- the handheld_menu.h API on a 640x480 screen.
 *
 * The Mini's OS owns volume and brightness, so this menu needs nothing from the card: an 8x8
 * bitmap font (miyoo_font.h) scaled up, drawn over a dimmed snapshot of the last game frame.
 *
 * Items: RESUME, SAVE STATE, LOAD STATE, EXIT GAME.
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
#if defined(MIYOO)
#include "miyoo_sleepsave.h"
#endif
#include "miyoo_panel.h"
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
#include "miyoo_text_layout.h"
#include "miyoo_i18n.h"
#include "miyoo_guide.h"
#include "guide/guide.h"
#include <sys/stat.h>
#include <dirent.h>
extern int pm_guide_slot(void);
extern int pm_guide_file_menu(void);
extern void __real_fio_save_game(int slot);

/* PAL file selection writes a slot only on creation or copy. Leave
 * ordinary saves and the source of a copy alone. */
void __wrap_fio_save_game(int slot) {
    __real_fio_save_game(slot);
    if(!pm_guide_file_menu() || slot<0 || slot>=4)return;
    DIR *dir=opendir("guide/progress");
    if(!dir)return;
    struct dirent *entry;
    char suffix[16],path[320];
    snprintf(suffix,sizeof suffix,".slot%d",slot);
    while((entry=readdir(dir))){
        size_t n=strlen(entry->d_name);
        if(strncmp(entry->d_name,"pm.txt.",7) || n<strlen(suffix) ||
           strcmp(entry->d_name+n-strlen(suffix),suffix))continue;
        snprintf(path,sizeof path,"guide/progress/%s",entry->d_name);
        if(progress_archive(path,"old"))fprintf(stderr,"Cannot archive %s\n",path);
    }
    closedir(dir);
}
extern int pm_guide_supported(const char *id);
extern int pm_guide_live_query(void *ctx, const char *id);
extern int pm_guide_image_action(void *ctx);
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
extern void port_game_soft_reset_request(void);
#endif
extern void port_audio_out_set_muted(int muted);
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
extern void controller_handheld_key(int sym, int down) __attribute__((weak));

#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
enum { I_RESUME, I_SAVE, I_LOAD, I_CONTROLS, I_LANGUAGE, I_GUIDE, I_RESET, I_EXIT, I_COUNT };
static const enum miyoo_text_id ITEM[I_COUNT] = { MT_RESUME, MT_SAVE, MT_LOAD, MT_CONTROLS, MT_LANGUAGE, MT_GUIDE, MT_RESET_GAME, MT_EXIT };
static int guide_available SAVESTATE_EXCLUDE;
#else
enum { I_RESUME, I_SAVE, I_LOAD, I_CONTROLS, I_EXIT, I_COUNT };
static const char *ITEM[I_COUNT] = { "RESUME", "SAVE STATE", "LOAD STATE", "CONTROLS", "EXIT GAME" };
#endif
#define SLOT_MIN 1
#define SLOT_MAX 9

static SDL_Surface *sScreenPtr SAVESTATE_EXCLUDE;
static SDL_Surface *sBackup SAVESTATE_EXCLUDE, *sDraw SAVESTATE_EXCLUDE; /* dimmed frozen frame, compose */
static int sSlot SAVESTATE_EXCLUDE = SLOT_MIN;
static int sAutoSel SAVESTATE_EXCLUDE; /* LOAD: the auto save (EXIT GAME / SIGTERM), one step left of slot 1 */
static int sInited SAVESTATE_EXCLUDE;
static uint32_t sScrollSince;
static int sScrollItem = -1;
static char sNotice[40] SAVESTATE_EXCLUDE;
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    const SDL_Rect clip=s->clip_rect;
    while (*t) {
        unsigned ch = miyoo_utf8_next(&t);
        uint8_t glyph[11]; miyoo_glyph_extended(ch,glyph);
        /* The Paper Mario guide data also contains typographic punctuation and œ.
           Keep the existing 8x8 cells and their width; ordinary menu text is unchanged. */
        if (ch==0x00b7 || ch==0x2013 || ch==0x2014 || ch==0x2019 || ch==0x2026 || ch==0x2192 || ch==0x0153) {
            memset(glyph,0,sizeof glyph);
            if (ch==0x00b7) glyph[6]=0x0c;
            else if (ch==0x2013 || ch==0x2014) glyph[7]=0x3f;
            else if (ch==0x2019) { glyph[3]=0x0c; glyph[4]=0x0c; glyph[5]=0x06; }
            else if (ch==0x2026) glyph[9]=0x2a;
            else if (ch==0x2192) { glyph[5]=0x08; glyph[6]=0x10; glyph[7]=0x3f; glyph[8]=0x10; glyph[9]=0x08; }
            else { glyph[5]=0x36; glyph[6]=0x49; glyph[7]=0x79; glyph[8]=0x09; glyph[9]=0x76; }
        }
        for (int gy = -3; gy < 8; gy++)
            for (int gx = 0; gx < 8; gx++) {
                if (!(glyph[gy + 3] & (1u << gx))) continue;
                for (int dy = 0; dy < k; dy++) {
                    const int yy = y + gy * k + dy;
                    if (yy < 0 || yy >= s->h || yy < clip.y || yy >= clip.y+clip.h) continue;
                    uint8_t *row = (uint8_t *)s->pixels + yy * s->pitch;
                    for (int dx = 0; dx < k; dx++) {
                        const int xx = x + gx * k + dx;
                        if (xx < 0 || xx >= s->w || xx < clip.x || xx >= clip.x+clip.w) continue;
                        if (bpp == 4) ((uint32_t *)row)[xx] = px;
                        else if (bpp == 2) ((uint16_t *)row)[xx] = (uint16_t)px;
                    }
                }
            }
        x += 8 * k;
    }
 #else
    for (; *t; t++, x += 8*k) {
        const unsigned ch=(unsigned char)*t;
        if (ch<0x20 || ch>0x7E) continue;
        const uint8_t *g=kMiyooFont[ch-0x20];
        for(int gy=0;gy<8;gy++) for(int gx=0;gx<8;gx++) if(g[gy]&(1u<<gx))
            for(int dy=0;dy<k;dy++) { int yy=y+gy*k+dy; if(yy<0||yy>=s->h) continue;
                uint8_t *row=(uint8_t*)s->pixels+yy*s->pitch;
                for(int dx=0;dx<k;dx++){int xx=x+gx*k+dx;if(xx<0||xx>=s->w)continue;
                    if(bpp==4)((uint32_t*)row)[xx]=px;else if(bpp==2)((uint16_t*)row)[xx]=(uint16_t)px;}}
    }
#endif
}
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
int miyoo_text_w(const char *t, int k) { return miyoo_utf8_width(t, k); }
#else
int miyoo_text_w(const char *t, int k) { return (int)strlen(t) * 8 * k; }
#endif
static void text_centered(SDL_Surface *s, int cy, int k, const char *t, uint32_t c) {
    miyoo_text(s, (s->w - miyoo_text_w(t, k)) / 2, cy - 4 * k, k, t, c);
}
static void text_centered_fit(SDL_Surface *s,int cy,int k,int max_w,const char *t,uint32_t c) {
    if(miyoo_text_w(t,k)>max_w && k>1) k=1;
    text_centered(s,cy,k,t,c);
}

/* The port's view of its frame on the panel (weak, optional): the source rectangle (x, y, w, h) its present scales
 * over the screen, so the menu's backdrop is the picture as shown (Paper Mario's fill, port_sdl.c); 0 or absent: the
 * whole frame. */
extern int miyoo_menu_view_rect(float r[4]) __attribute__((weak));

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

/* The last game frame, dimmed to 40%, doubled to the screen -- on a filled Mini v4 / Flip panel (752x560) the frame as
 * the game showed it there, the whole panel (miyoo_panel_backdrop), the menu drawn at its centre. */
static void snapshot_game_frame(void) {
    int w = 0, h = 0;
    if (miyoo_panel_backdrop_size(&w, &h) && (w != SCREEN_W || h != SCREEN_H) && menu_size(w, h) &&
        miyoo_panel_backdrop((uint32_t *)sBackup->pixels, w, h, sBackup->pitch)) {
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
    float vr[4] = { 0, 0, (float)w, (float)h };
    if (!(miyoo_menu_view_rect && miyoo_menu_view_rect(vr)) || vr[2] <= 0 || vr[3] <= 0) { vr[0] = vr[1] = 0; vr[2] = (float)w; vr[3] = (float)h; }
    for (int y = 0; y < SCREEN_H; y++) {
        uint32_t *dst = (uint32_t *)((uint8_t *)sBackup->pixels + y * sBackup->pitch);
        if (!fb || w <= 0 || h <= 0) { memset(dst, 0, SCREEN_W * 4); continue; }
        int sy = (int)(vr[1] + (y + 0.5f) * vr[3] / SCREEN_H);
        sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
        const uint32_t *src = fb + sy * w;
        for (int x = 0; x < SCREEN_W; x++) {
            int sx = (int)(vr[0] + (x + 0.5f) * vr[2] / SCREEN_W);
            sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
            const uint32_t p = src[sx];
            dst[x] = 0xFF000000u | (((p >> 16 & 0xFF) * 2 / 5) << 16) | (((p >> 8 & 0xFF) * 2 / 5) << 8) | ((p & 0xFF) * 2 / 5);
        }
    }
}

static void panel(SDL_Surface *s, int x, int y, int w, int h) {
    fill(s, x - 2, y - 2, w + 4, h + 4, C_EDGE);
    fill(s, x, y, w, h, C_PANEL);
}

static void slot_label(char *buf, size_t n, int item) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf, n, "%s", miyoo_i18n(MT_AUTO_SAVE));
    else snprintf(buf, n, miyoo_i18n(MT_SLOT), sSlot);
#else
    if (item == I_LOAD && sAutoSel && AUTO_AVAILABLE()) snprintf(buf,n,"<  AUTO SAVE  >");
    else snprintf(buf,n,"<   SLOT %d   >",sSlot);
#endif
}

#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
/* The catalog changes only when the selected language changes, not the row. */
static int sLabelLanguage SAVESTATE_EXCLUDE = -1;
static int sLabelScale SAVESTATE_EXCLUDE = 3;
static int menu_unselected_scale(int available) {
    int language = miyoo_i18n_language();
    if (language != sLabelLanguage) {
        int scale = 3;
        for (int i = 0; i < I_COUNT; i++) {
            if (i == I_GUIDE && !guide_available) continue;
            int fit = miyoo_menu_label_scale(miyoo_text_w(miyoo_i18n(ITEM[i]),3),0,available);
            if (fit < scale) scale = fit;
        }
        sLabelLanguage = language;
        sLabelScale = scale;
    }
    return sLabelScale;
}
#endif


static void compose_menu(int cur, int confirm) {
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    if (SDL_MUSTLOCK(sDraw)) SDL_LockSurface(sDraw);
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    const int pw = 420, ph = guide_available ? 405 : 374, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
#else
    const int pw = 420, ph = 374, px = (sDraw->w - pw) / 2, py = (sDraw->h - ph) / 2;
#endif /* centred (640x480 or the panel) */
    panel(sDraw, px, py, pw, ph);
    text_centered(sDraw, py + 34, 3, HH_GAME_TITLE, C_TEXT);
    fill(sDraw, px + 30, py + 62, pw - 60, 2, C_EDGE);
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    const int common_scale = menu_unselected_scale(pw-56);
#endif
    for (int i = 0; i < I_COUNT; i++) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
        if (i == I_GUIDE && !guide_available) continue;
        const int cy = py + 92 + (i - (!guide_available && i > I_GUIDE)) * 31;
#else
        const int cy = py + 100 + i * 44;
#endif
        if (i == cur) fill(sDraw, px + 20, cy - (I_COUNT>=7?14:18), pw - 40, I_COUNT>=7?28:36, 0xFF283038u);
        #if defined(PM64) && defined(PM64_ROM_REGION_PAL)
        {
            const char *label=miyoo_i18n(ITEM[i]);
            const int avail=pw-56, left=px+28, width=miyoo_text_w(label,3);
            int offset=0;
            const int scrolls=miyoo_menu_label_scrolls(width,avail);
            const int k=i==cur ? 3 : common_scale;
            if (i==cur && scrolls) {
                uint32_t now=SDL_GetTicks();
                if (sScrollItem!=i) { sScrollItem=i; sScrollSince=now; }
                if ((int32_t)(now-sScrollSince)>500) {
                    const int span=width-avail+24, phase=(int)((now-sScrollSince-500)/35)% (span+48);
                    offset=phase< span ? phase : phase<span+48 ? span : span-(phase-span-48);
                }
                if (SDL_MUSTLOCK(sDraw)) SDL_UnlockSurface(sDraw);
                fill(sDraw,left,cy-14,avail,28,0xFF283038u);
                SDL_Rect old_clip=sDraw->clip_rect, lane={ (Sint16)(px+28), (Sint16)(cy-21), (Uint16)avail, 35 };
                SDL_SetClipRect(sDraw,&lane);
                miyoo_text(sDraw,px+28-offset,cy-12,k,label,i==cur?C_SEL:C_TEXT);
                SDL_SetClipRect(sDraw,&old_clip);
                if (SDL_MUSTLOCK(sDraw)) SDL_LockSurface(sDraw);
            } else {
                SDL_Rect old_clip=sDraw->clip_rect, lane={ (Sint16)left, (Sint16)(cy-21), (Uint16)avail, 35 };
                SDL_SetClipRect(sDraw,&lane);
                text_centered(sDraw,cy,k,label,i==cur?C_SEL:C_TEXT);
                SDL_SetClipRect(sDraw,&old_clip);
            }
        }
        #else
        text_centered(sDraw,cy,3,ITEM[i],i==cur?C_SEL:C_TEXT);
        #endif
    }
    char buf[48];
    const int info_y = py + ph - 44;
    if (cur == I_SAVE || cur == I_LOAD) {
        const int au = cur == I_LOAD && sAutoSel && AUTO_AVAILABLE();
        slot_label(buf, sizeof(buf), cur);
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
        text_centered_fit(sDraw,info_y-12,2,pw-40,buf,C_TEXT);
        text_centered_fit(sDraw,info_y+14,2,pw-40,confirm?miyoo_i18n(MT_SURE):miyoo_i18n((au||savestate_slot_valid(sSlot))?MT_USED:MT_FREE),confirm?C_SEL:C_DIM);
#else
        text_centered(sDraw,info_y-12,2,buf,C_TEXT);
        text_centered(sDraw,info_y+14,2,confirm?"ARE YOU SURE? (A)":(au||savestate_slot_valid(sSlot))?"USED":"FREE",confirm?C_SEL:C_DIM);
#endif
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    } else if (cur == I_RESET && confirm) {
        text_centered_fit(sDraw,info_y-22,2,pw-40,miyoo_i18n(MT_RESET_WARNING),C_TEXT);
        text_centered_fit(sDraw,info_y-3,2,pw-40,miyoo_i18n(MT_RESET_SURE),C_SEL);
        text_centered_fit(sDraw,info_y+18,2,pw-40,miyoo_i18n(MT_RESET_CANCEL),C_DIM);
#endif
    } else if (cur == I_EXIT && confirm) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
        text_centered_fit(sDraw,info_y,2,pw-40,miyoo_i18n(MT_SURE),C_SEL);
#else
        text_centered(sDraw,info_y,2,"ARE YOU SURE? (A)",C_SEL);
#endif
    } else {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
        text_centered_fit(sDraw,info_y,2,pw-40,miyoo_i18n(MT_BACK_HINT),C_DIM);
#else
        text_centered(sDraw,info_y,2,"A: SELECT   B/MENU: BACK",C_DIM);
#endif
    }
    if (SDL_MUSTLOCK(sDraw)) SDL_UnlockSurface(sDraw);
}

#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
static int sLangChoice;
static void compose_language(void) {
    static const enum miyoo_text_id ids[] = { MT_AUTO, MT_ENGLISH, MT_GERMAN, MT_FRENCH, MT_SPANISH };
    const int pw=300, ph=250, px=(sDraw->w-pw)/2, py=(sDraw->h-ph)/2;
    SDL_BlitSurface(sBackup,NULL,sDraw,NULL); panel(sDraw,px,py,pw,ph);
    text_centered(sDraw,py+34,3,miyoo_i18n(MT_LANGUAGE),C_TEXT);
    for (int i=0;i<5;i++) {
        int cy=py+78+i*34;
        if (i==sLangChoice) fill(sDraw,px+18,cy-16,pw-36,32,0xFF283038u);
        text_centered(sDraw,cy,2,miyoo_i18n(ids[i]),i==sLangChoice?C_SEL:C_TEXT);
    }
}
#endif

/* the panel: miyoo_panel.c (centred, turned, flipped) */
static void show(SDL_Surface *screen) { (void)screen; miyoo_panel_show_full(sDraw); }

/* A key let go while the menu is up must be let go in the game too (the kit's B6). */
static void pass_key_up(const SDL_Event *ev) {
    if (controller_handheld_key) controller_handheld_key(ev->key.keysym.sym, 0);
}

/// -------- public API (handheld_menu.h) --------
void handheld_menu_notify(const char *msg) {
    snprintf(sNotice, sizeof(sNotice), "%s", msg);
    sNoticeUntil = SDL_GetTicks() + NOTICE_MS;
    if (sNoticeUntil == 0) sNoticeUntil = 1;
}

/* A notice the process quits right after (EXIT GAME's "SAVE FAILED", k1.7): no frame follows to
 * carry it, so it goes on the panel now, over the dimmed last frame, for a moment. */
void handheld_menu_notify_wait(const char *msg) {
    handheld_menu_notify(msg);
    if (!sInited) return;
    snapshot_game_frame();
    SDL_BlitSurface(sBackup, NULL, sDraw, NULL);
    panel(sDraw, (sDraw->w - 420) / 2, (sDraw->h - 120) / 2, 420, 120);
    text_centered(sDraw, sDraw->h / 2, 3, msg, C_SEL);
    show(NULL);
    SDL_Delay(1500);
}

/* gfx_sdl12.c's present thread, on the frame before it is doubled and turned: the current
 * notification, if any. */
void miyoo_menu_overlay(SDL_Surface *screen) {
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
    /* the render settings: the 3D at 100% (or <GAME>_INTRES) with SMOOTH */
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
static int remap_close(void) { return handheld_power_pending() || miyoo_sleepsave_menu_should_close(); }

void handheld_menu_run(struct SDL_Surface *screen_) {
    SDL_Surface *screen = (SDL_Surface *)screen_;
    if (!sInited || !screen) return;
    port_audio_out_set_muted(1);
    snapshot_game_frame();
    sScrollItem=-1;
    int cur = I_RESUME, confirm = 0, running = 1, dirty = 1, exiting = 0, in_language = 0;
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    Guide *probe=guide_load_new("guide/content/guide.tsv");
    guide_available=probe && !strcmp(probe->game,"paper-mario-pal") && !strcmp(probe->guide,"sample");
    free(probe);
    sLabelLanguage=-1;
#endif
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
            switch (ev.key.keysym.sym) {
            case SDLK_ESCAPE:
                if (in_language) { in_language=0; dirty=1; }
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                else if (confirm) { confirm=0; dirty=1; }
#endif
                else running = 0;
                break;
            case SDLK_LCTRL: /* B */
                if (in_language) { in_language = 0; dirty = 1; }
                else if (confirm) { confirm = 0; dirty = 1; }
                else running = 0;
                break;
            case SDLK_DOWN:
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                if (in_language) { sLangChoice=(sLangChoice+1)%5; dirty=1; break; }
#endif
                cur = (cur + 1) % I_COUNT;
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                if (!guide_available && cur == I_GUIDE) cur = (cur + 1) % I_COUNT;
#endif
                sScrollItem=-1; confirm = 0; dirty = 1;
                break;
            case SDLK_UP:
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                if (in_language) { sLangChoice=(sLangChoice+4)%5; dirty=1; break; }
#endif
                cur = (cur + I_COUNT - 1) % I_COUNT;
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                if (!guide_available && cur == I_GUIDE) cur = (cur + I_COUNT - 1) % I_COUNT;
#endif
                sScrollItem=-1; confirm = 0; dirty = 1;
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                if (in_language) {
                    miyoo_i18n_choose(sLangChoice==0?MIYOO_AUTO:sLangChoice-1);
                    in_language=0; dirty=1; break;
                }
#endif
                if (cur == I_RESUME) running = 0;
                else if (cur == I_CONTROLS) { sRemapScreen = screen; miyoo_remap_screen(sDraw, sBackup, remap_show, remap_key, remap_close); confirm = 0; dirty = 1; }
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                else if (cur == I_LANGUAGE) { int l=miyoo_i18n_manual(); sLangChoice=l==MIYOO_AUTO?0:l+1; in_language=1; dirty=1; }
                else if (cur == I_GUIDE && guide_available) {
                    MiyooGuideConfig cfg={"paper-mario-pal","guide/content",NULL,"guide/progress/pm.txt","guide/settings/pm.ini",pm_guide_slot()};
                    mkdir("guide/progress",0700); mkdir("guide/settings",0700);
                    sRemapScreen=screen;
                    miyoo_guide_set_language(miyoo_i18n_language());
                    miyoo_guide_set_capability(pm_guide_supported);
                    miyoo_guide_set_auto(pm_guide_live_query,NULL);
                    miyoo_guide_set_shared_images("paper-mario-pal","sample","guide/images/map.tsv","guide/images");
                    miyoo_guide_set_symbol_size(128);
                    miyoo_guide_set_image_action(pm_guide_image_action,NULL);
                    int rc=miyoo_guide_packages(sDraw,remap_show,remap_key,remap_close,&cfg,"guide/content/guide.tsv");
                    miyoo_guide_set_auto(NULL,NULL); miyoo_guide_set_capability(NULL);
                    miyoo_guide_set_image_action(NULL,NULL); miyoo_guide_set_shared_images(NULL,NULL,NULL,NULL);
                    miyoo_guide_set_symbol_size(0);
                    if (rc<0) { port_request_exit(); exiting=1; running=0; }
                    confirm=0; dirty=1;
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                } else if (cur == I_RESET) {
                    if (confirm) {
                        savestate_cancel_boot_load();
                        port_game_soft_reset_request();
                        running = 0;
                    } else { confirm = 1; dirty = 1; }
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
            if (in_language) compose_language(); else
#endif
            compose_menu(cur, confirm); show(screen); dirty = 0;
        }
        else if (running && !in_language) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
            if (cur < I_COUNT && miyoo_text_w(miyoo_i18n(ITEM[cur]),3)>364) {
                if (SDL_MUSTLOCK(sDraw)) SDL_UnlockSurface(sDraw);
                compose_menu(cur,confirm); show(screen);
            }
#endif
        }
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    const enum miyoo_text_id opt_ids[2] = { MT_RESUME_GAME, MT_NEW_GAME };
#else
    const char *opt_labels[2] = { "RESUME GAME", "NEW GAME" };
#endif
    int opt = 0, confirm = 0, dirty = 1, result = -2;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) { } /* anything held from the launch */
    while (result == -2) {
        if (dirty) {
            const int oy = (sDraw->h - SCREEN_H) / 2; /* 0; the panel's size after a menu on a Mini v4 / Flip */
            SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0));
            text_centered(sDraw, oy + 120, 4, HH_GAME_TITLE, C_TEXT);
            for (int i = 0; i < 2; i++) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                text_centered_fit(sDraw,oy+240+i*60,3,SCREEN_W-32,miyoo_i18n(opt_ids[i]),i==opt?C_SEL:C_DIM);
#else
                text_centered(sDraw,oy+240+i*60,3,opt_labels[i],i==opt?C_SEL:C_DIM);
#endif
            }
            if (confirm) {
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
                text_centered(sDraw,oy+400,2,miyoo_i18n(MT_SURE),C_SEL);
#else
                text_centered(sDraw,oy+400,2,"ARE YOU SURE? (A)",C_SEL);
#endif
            }
            show(screen);
            dirty = 0;
        }
        if (handheld_power_pending()) { result = -1; break; } /* the OS is ending the game (SIGTERM) */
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
    if (result >= 0) { SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0)); show(screen); }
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
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    for (int lang=0; lang<4; lang++) {
        miyoo_i18n_preview(lang);
        for (int i = 0; i < I_COUNT; i++) {
            compose_menu(i, 0);
            snprintf(path, sizeof(path), "%s/menu_%d_%02d.ppm", dir, lang, i);
            dump_ppm(sDraw, path);
        }
        compose_menu(I_EXIT, 1);
        snprintf(path, sizeof(path), "%s/menu_%d_confirm.ppm", dir, lang);
        dump_ppm(sDraw, path);
        compose_menu(I_RESET,1);
        snprintf(path,sizeof path,"%s/menu_%d_reset_confirm.ppm",dir,lang);
        dump_ppm(sDraw,path);
    }
    miyoo_i18n_preview(MIYOO_MANUAL_AUTO);
#else
    for (int i=0; i<I_COUNT; i++) {
        compose_menu(i,0); snprintf(path,sizeof path,"%s/menu_%02d.ppm",dir,i); dump_ppm(sDraw,path);
    }
    compose_menu(I_EXIT,1);
    snprintf(path,sizeof path,"%s/menu_%02d_confirm.ppm",dir,I_EXIT);
    dump_ppm(sDraw,path);
#endif
    handheld_menu_notify("SAVED SLOT 1");
    miyoo_menu_overlay(sDraw);
    snprintf(path, sizeof(path), "%s/notice.ppm", dir);
    dump_ppm(sDraw, path);
    /* the launch prompt (handheld_menu_resume_prompt's screen, RESUME GAME selected) */
    SDL_FillRect(sDraw, NULL, SDL_MapRGB(sDraw->format, 0, 0, 0));
    text_centered(sDraw, 120, 4, HH_GAME_TITLE, C_TEXT);
#if defined(PM64) && defined(PM64_ROM_REGION_PAL)
    text_centered_fit(sDraw,240,3,SCREEN_W-32,miyoo_i18n(MT_RESUME_GAME),C_SEL);
    text_centered_fit(sDraw,300,3,SCREEN_W-32,miyoo_i18n(MT_NEW_GAME),C_DIM);
#else
    text_centered(sDraw,240,3,"RESUME GAME",C_SEL);
    text_centered(sDraw,300,3,"NEW GAME",C_DIM);
#endif
    snprintf(path, sizeof(path), "%s/resume_prompt.ppm", dir);
    dump_ppm(sDraw, path);
}

#endif /* MIYOO */
