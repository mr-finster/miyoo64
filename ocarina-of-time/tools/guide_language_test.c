#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <SDL/SDL.h>
#include "handheld_menu.h"
#include "miyoo_i18n.h"
#include "miyoo_guide.h"
#include "miyoo_options.h"
#include "miyoo_remap.h"
static int game=2, guide=-1, saves,loads,controls,options;
static const char *dir;
int port_oot_language(void){return game;}
void port_request_reset(void){}
int port_guide_auto_query(void *x,const char*y){(void)x;(void)y;return -1;}
int port_guide_auto_supported(const char*y){(void)y;return 0;}
const char *port_save_dir(void){return dir;}
const char *port_save_path(const char *n){static char p[512];snprintf(p,sizeof p,"%s/%s",dir,n);return p;}
int gfx_soft_bilinear,gfx_soft_magbilin;
void gfx_sdl12_set_display_mode(int x){(void)x;} void gfx_sdl12_set_res_dynamic(int x){(void)x;} void gfx_sdl12_set_res_pct(int x){(void)x;}
int gfx_miyoo_backdrop_size(int *w,int*h){(void)w;(void)h;return 0;} int gfx_miyoo_backdrop(uint32_t *p,int w,int h,int pitch){(void)p;(void)w;(void)h;(void)pitch;return 0;}
uint32_t *gfx_soft_get_framebuffer(int*w,int*h){*w=*h=0;return NULL;} int gfx_miyoo_rotate(void){return 0;} int gfx_miyoo_term_pending(void){return 0;}
void port_request_exit(void){} void port_audio_out_set_muted(int x){(void)x;} int miyoo_sleepsave_menu_should_close(void){return 0;}
int savestate_slot_valid(int x){return x==1;} void savestate_request_save(int x){saves=x;} void savestate_request_load(int x){loads=x;} void savestate_request_exit_save(void){}
void miyoo_guide_set_language(int x){guide=x;} void miyoo_guide_set_capability(int (*f)(const char*)){(void)f;}
void miyoo_guide_set_auto(int (*f)(void*,const char*),void*c){(void)f;(void)c;} void miyoo_guide_set_auto_package(const char*a,const char*b){(void)a;(void)b;}
void miyoo_guide_set_image_action(MiyooGuideImageAction f,void*c){(void)f;(void)c;} void miyoo_guide_set_shared_images(const char*a,const char*b,const char*c,const char*d){(void)a;(void)b;(void)c;(void)d;}
int miyoo_guide_packages(SDL_Surface*s,void(*sh)(void),void(*k)(int,int),int(*cl)(void),const MiyooGuideConfig*c,const char*p){(void)s;(void)sh;(void)k;(void)cl;(void)c;(void)p;return 0;}
int oot_image_action(void*p){(void)p;return 0;}
void miyoo_remap_screen(SDL_Surface*a,SDL_Surface*b,void(*c)(void),void(*d)(int,int),int(*e)(void)){(void)a;(void)b;(void)c;(void)d;(void)e;controls++;}
void miyoo_options_screen(SDL_Surface*a,SDL_Surface*b,void(*c)(void),void(*d)(int,int),int(*e)(void)){(void)a;(void)b;(void)c;(void)d;(void)e;options++;}
static void key(int k){SDL_Event e;memset(&e,0,sizeof e);e.type=SDL_KEYDOWN;e.key.keysym.sym=k;assert(SDL_PushEvent(&e)==0);}
static void open_guide(SDL_Surface *s,int expected) {
    guide=-1; for(int i=0;i<5;i++)key(SDLK_DOWN);key(SDLK_SPACE);key(SDLK_LCTRL);
    handheld_menu_run(s); assert(guide==expected);
}
int main(int argc,char **argv){
    assert(argc==3);dir=argv[1];setenv("GUIDE_RESOURCE_ROOT",dir,1);
    setenv("SDL_VIDEODRIVER","dummy",1);assert(SDL_Init(SDL_INIT_VIDEO)==0);
    SDL_Surface*s=SDL_SetVideoMode(640,480,32,SDL_SWSURFACE);assert(s);handheld_menu_init(s);
    if(!strcmp(argv[2],"restart")) {
        game=MIYOO_DE;assert(miyoo_i18n_manual()==MIYOO_FR);open_guide(s,MIYOO_FR);assert(game==MIYOO_DE);
        miyoo_i18n_choose(MIYOO_AUTO);open_guide(s,MIYOO_DE);assert(game==MIYOO_DE);
    } else {
        game=MIYOO_DE;miyoo_i18n_choose(MIYOO_EN);open_guide(s,MIYOO_EN);assert(game==MIYOO_DE);
        game=MIYOO_EN;miyoo_i18n_choose(MIYOO_FR);open_guide(s,MIYOO_FR);assert(game==MIYOO_EN);
        game=MIYOO_FR;miyoo_i18n_choose(MIYOO_DE);open_guide(s,MIYOO_DE);assert(game==MIYOO_FR);
        miyoo_i18n_choose(MIYOO_AUTO);open_guide(s,MIYOO_FR);game=MIYOO_EN;open_guide(s,MIYOO_EN);
        /* Simulate a state restore changing only the game language: AUTO follows it,
           while the separately saved manual setting remains selected. */
        game=MIYOO_DE;open_guide(s,MIYOO_DE);miyoo_i18n_choose(MIYOO_FR);
        game=MIYOO_EN;open_guide(s,MIYOO_FR);assert(game==MIYOO_EN);
    }
    SDL_Quit();puts("PASS: OoT guide effective language, AUTO and unchanged game language");return 0;
}
void miyoo_remap_test_dump(SDL_Surface*a,SDL_Surface*b,const char*c){(void)a;(void)b;(void)c;}
void miyoo_options_test_dump(SDL_Surface*a,SDL_Surface*b,const char*c){(void)a;(void)b;(void)c;}
