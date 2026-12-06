/* Host dummy-SDL check of PAL reset confirmation and cancellation. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <SDL/SDL.h>
#include "miyoo_menu.c"
static int resets, exits, saves, loads;
int gfx_soft_bilinear, gfx_soft_magbilin;
int port_pal_language(void) { return MIYOO_DE; }
const char *port_save_path(const char *n) { static char p[512]; snprintf(p,sizeof p,"%s/%s",getenv("SF64_TEST_DIR"),n); return p; }
void gfx_sdl12_set_display_mode(int x) { (void)x; }
void gfx_sdl12_set_res_dynamic(int x) { (void)x; }
void gfx_sdl12_set_res_pct(int x) { (void)x; }
void port_request_exit(void) { exits++; }
void port_request_reset(void) { resets++; }
void port_audio_out_set_muted(int x) { (void)x; }
uint32_t *gfx_soft_get_framebuffer(int *w, int *h) { *w = *h = 0; return NULL; }
int miyoo_panel_backdrop_size(int *w,int *h) { (void)w;(void)h;return 0; }
int miyoo_panel_backdrop(uint32_t *p,int w,int h,int pitch) { (void)p;(void)w;(void)h;(void)pitch;return 0; }
void miyoo_panel_show_full(SDL_Surface *s) { (void)s; }
int handheld_power_pending(void) { return 0; }
int miyoo_sleepsave_menu_should_close(void) { return 0; }
int savestate_slot_valid(int x) { (void)x; return 0; }
void savestate_request_save(int x) { (void)x; saves++; }
void savestate_request_load(int x) { (void)x; loads++; }
void savestate_request_exit_save(void) { saves++; }
void miyoo_remap_screen(SDL_Surface *a, SDL_Surface *b, void (*c)(void), void (*d)(int,int), int (*e)(void)) { (void)a;(void)b;(void)c;(void)d;(void)e; }
void miyoo_remap_test_dump(SDL_Surface *a, SDL_Surface *b, const char *c) { (void)a; (void)b; (void)c; }
static void key(int k) { SDL_Event e = {0}; e.type=SDL_KEYDOWN; e.key.keysym.sym=k; assert(SDL_PushEvent(&e)==0); }
int main(void) {
    assert(getenv("SF64_TEST_DIR")); setenv("SDL_VIDEODRIVER", "dummy", 1); assert(!SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *s=SDL_SetVideoMode(640,480,32,SDL_SWSURFACE); assert(s); handheld_menu_init(s);
    assert(!strcmp(miyoo_i18n(MT_RESET_GAME), "SPIEL ZURÜCKSETZEN"));
    { const char *want[] = {"BRAKE", "BREMSEN", "FREINER"};
      for (int l=MIYOO_EN; l<=MIYOO_FR; l++) { miyoo_i18n_preview(l); assert(!strcmp(miyoo_remap_translate("BRAKE"),want[l])); }
      miyoo_i18n_preview(MIYOO_MANUAL_AUTO); }
    assert(!strcmp(miyoo_i18n(MT_SAVE), "SPIELSTAND SPEICHERN"));
    assert(!strcmp(miyoo_i18n(MT_BACK_HINT), "A: OK  B/MENU: ZURÜCK"));
    assert(miyoo_text_w(miyoo_i18n(MT_SAVE), 3) > 364);
    sScrollItem = -1; compose_menu(I_SAVE, 0); assert(sScrollItem == I_SAVE);
    size_t bytes = (size_t)sDraw->pitch * sDraw->h;
    void *first = malloc(bytes); assert(first); memcpy(first, sDraw->pixels, bytes);
    sScrollSince = SDL_GetTicks() - 1500; compose_menu(I_SAVE, 0);
    assert(memcmp(first, sDraw->pixels, bytes)); free(first);
    sScrollItem = -1; compose_menu(I_LOAD, 0); assert(sScrollItem == I_LOAD);
    for (int i=0;i<5;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_LCTRL); key(SDLK_ESCAPE);
    handheld_menu_run(s); assert(!resets && !exits && !saves && !loads);
    for (int i=0;i<5;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_SPACE);
    handheld_menu_run(s); assert(resets==1 && !exits && !saves && !loads);
    SDL_Quit(); return 0;
}
