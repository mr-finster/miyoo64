/* Host dummy-SDL check of PAL menu reset navigation; no game or ROM needed. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <SDL/SDL.h>
#include "miyoo_menu.c"
static int resets, exits, saves, loads, guides;
const char *port_save_dir(void) { return getenv("OOT_TEST_DIR"); }
int port_guide_auto_query(void *c,const char *k){(void)c;(void)k;return -1;}
int port_guide_auto_supported(const char *k){(void)k;return 0;}
int oot_image_action(void *c){(void)c;return 0;}
void miyoo_guide_set_language(int l){(void)l;}
void miyoo_guide_set_capability(int (*f)(const char *)){(void)f;}
void miyoo_guide_set_auto(int (*f)(void *,const char *),void *c){(void)f;(void)c;}
void miyoo_guide_set_auto_package(const char *a,const char *b){(void)a;(void)b;}
void miyoo_guide_set_image_action(MiyooGuideImageAction a,void *c){(void)a;(void)c;}
void miyoo_guide_set_shared_images(const char *a,const char *b,const char *c,const char *d){(void)a;(void)b;(void)c;(void)d;}
int miyoo_guide_packages(SDL_Surface *s,void(*a)(void),void(*b)(int,int),int(*c)(void),const MiyooGuideConfig *d,const char *e){(void)s;(void)a;(void)b;(void)c;(void)d;(void)e;guides++;return 0;}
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
    { char dir[512],font[512]; snprintf(dir,sizeof dir,"%s/fonts",getenv("OOT_TEST_DIR")); assert(!mkdir(dir,0700)); snprintf(font,sizeof font,"%s/fonts/DejaVuSans.ttf",getenv("OOT_TEST_DIR")); FILE *f=fopen(font,"w"); assert(f); fclose(f); setenv("GUIDE_RESOURCE_ROOT",getenv("OOT_TEST_DIR"),1); }
    for (int i=0;i<I_GUIDE;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_ESCAPE);
    handheld_menu_run(s); assert(guides==1);
    for (int i=0;i<I_RESET;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_LCTRL); key(SDLK_ESCAPE);
    handheld_menu_run(s); assert(!resets && !exits && !saves && !loads);
    for (int i=0;i<I_RESET;i++) key(SDLK_DOWN); key(SDLK_SPACE); key(SDLK_SPACE);
    handheld_menu_run(s); assert(resets==1 && !exits && !saves && !loads);
    SDL_Quit(); return 0;
}
