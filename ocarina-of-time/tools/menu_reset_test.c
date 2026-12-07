/* Host dummy-SDL check of PAL menu reset navigation; no game or ROM needed. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <SDL/SDL.h>
#include "miyoo_menu.c"
static int resets, exits, saves, loads;
int gfx_soft_bilinear, gfx_soft_magbilin;
int port_oot_language(void) { return MIYOO_DE; }
const char *port_save_path(const char *n) { static char p[512]; snprintf(p,sizeof p,"%s/%s",getenv("OOT_TEST_DIR"),n); return p; }
void gfx_sdl12_set_display_mode(int x) { (void)x; }
void gfx_sdl12_set_res_dynamic(int x) { (void)x; }
void gfx_sdl12_set_res_pct(int x) { (void)x; }
void port_request_exit(void) { exits++; }
void port_request_reset(void) { resets++; }
void port_audio_out_set_muted(int x) { (void)x; }
uint32_t *gfx_soft_get_framebuffer(int *w, int *h) { *w = *h = 0; return NULL; }
int gfx_miyoo_backdrop_size(int *w, int *h) { (void)w; (void)h; return 0; }
int gfx_miyoo_backdrop(uint32_t *p, int w, int h, int pitch) { (void)p;(void)w;(void)h;(void)pitch;return 0; }
int gfx_miyoo_rotate(void) { return 0; }
int gfx_miyoo_term_pending(void) { return 0; }
int miyoo_sleepsave_menu_should_close(void) { return 0; }
int savestate_slot_valid(int x) { (void)x; return 0; }
void savestate_request_save(int x) { (void)x; saves++; }
void savestate_request_load(int x) { (void)x; loads++; }
void savestate_request_exit_save(void) { saves++; }
void miyoo_remap_screen(SDL_Surface *a, SDL_Surface *b, void (*c)(void), void (*d)(int,int), int (*e)(void)) { (void)a;(void)b;(void)c;(void)d;(void)e; }
void miyoo_options_screen(SDL_Surface *a, SDL_Surface *b, void (*c)(void), void (*d)(int,int), int (*e)(void)) { (void)a;(void)b;(void)c;(void)d;(void)e; }
static void key(int k) { SDL_Event e = {0}; e.type=SDL_KEYDOWN; e.key.keysym.sym=k; assert(SDL_PushEvent(&e)==0); }
int main(void) {
    assert(getenv("OOT_TEST_DIR")); setenv("SDL_VIDEODRIVER", "dummy", 1); assert(!SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *s=SDL_SetVideoMode(640,480,32,SDL_SWSURFACE); assert(s); handheld_menu_init(s);
    assert(!strcmp(miyoo_i18n(MT_RESET_GAME), "SPIEL ZURÜCKSETZEN"));
    /* The translated Style help must fit two normal 2x lines at spaces. */
    const char *style="MODERN: X JUMPS (C-LEFT ON SELECT), RUN AFTER A ROLL, STEER ROLLS";
    for (int l=MIYOO_EN; l<=MIYOO_FR; l++) {
        miyoo_i18n_preview(l); const char *t=miyoo_option_text(style); int fit=0;
        for (const char *q=t; *q; ++q) if (*q==' ') {
            char left[96]; size_t n=(size_t)(q-t); assert(n<sizeof left);
            memcpy(left,t,n); left[n]=0;
            if (miyoo_text_w(left,2)<=560 && miyoo_text_w(q+1,2)<=560) fit=1;
        }
        assert(fit);
    }
    miyoo_i18n_preview(MIYOO_MANUAL_AUTO);
    for (int i=0;i<6;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_LCTRL); key(SDLK_ESCAPE);
    handheld_menu_run(s); assert(!resets && !exits && !saves && !loads);
    for (int i=0;i<6;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_SPACE);
    handheld_menu_run(s); assert(resets==1 && !exits && !saves && !loads);
    SDL_Quit(); return 0;
}
