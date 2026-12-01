/* Host dummy-SDL test of the actual PAL menu's reset confirmation. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <SDL/SDL.h>
#include "miyoo_menu.c"
static int resets, exits, saves, loads;
int get_language(void) { return 0; }
const char *port_save_dir(void) { return "/nonexistent/pal-reset-test"; }
int gfx_soft_bilinear, gfx_soft_magbilin;
void gfx_sdl12_set_display_mode(int x) { (void)x; }
void gfx_sdl12_set_res_dynamic(int x) { (void)x; }
void gfx_sdl12_set_res_pct(int x) { (void)x; }
void port_request_exit(void) { exits++; }
void port_request_reset(void) { resets++; }
void port_audio_out_set_muted(int x) { (void)x; }
uint32_t *gfx_soft_get_framebuffer(int *w, int *h) { *w = *h = 0; return NULL; }
void controller_handheld_key(int a, int b) { (void)a; (void)b; }
int miyoo_menu_backdrop_size(int *w, int *h) { (void)w; (void)h; return 0; }
int miyoo_menu_backdrop(uint32_t *p, int w, int h, int pitch) { (void)p;(void)w;(void)h;(void)pitch;return 0; }
void miyoo_show_full(SDL_Surface *s) { (void)s; }
int handheld_power_pending(void) { return 0; }
int miyoo_sleepsave_menu_should_close(void) { return 0; }
int savestate_slot_valid(int x) { (void)x; return 0; }
void savestate_request_save(int x) { (void)x; saves++; }
void savestate_request_load(int x) { (void)x; loads++; }
void savestate_request_exit_save(void) { saves++; }
void miyoo_remap_screen(SDL_Surface *a, SDL_Surface *b, void (*c)(void), void (*d)(int,int), int (*e)(void)) { (void)a;(void)b;(void)c;(void)d;(void)e; }
static void key(int k) { SDL_Event e = {0}; e.type=SDL_KEYDOWN; e.key.keysym.sym=k; assert(SDL_PushEvent(&e)==0); }
int main(void) {
    setenv("SDL_VIDEODRIVER", "dummy", 1); assert(!SDL_Init(SDL_INIT_VIDEO));
    SDL_Surface *s=SDL_SetVideoMode(640,480,32,SDL_SWSURFACE); assert(s); handheld_menu_init(s);
    { uint8_t umlaut[8], unknown[8];
      assert(miyoo_text_w("ZURÜCK", 2) == 6 * 16);
      miyoo_glyph(0x00dc, umlaut); miyoo_glyph('?', unknown);
      assert(memcmp(umlaut, unknown, sizeof umlaut));
      assert(!strcmp(TR("Sure? (A)"), "Sure? (A)")); }
    for (int i=0;i<5;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_LCTRL); key(SDLK_ESCAPE);
    handheld_menu_run(s); assert(!resets && !exits && !saves && !loads);
    for (int i=0;i<5;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_SPACE);
    handheld_menu_run(s); assert(resets==1 && !exits && !saves && !loads);
    SDL_Quit(); return 0;
}
