/* QEMU/SDL dummy smoke test of the actual PAL menu and startup prompt. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <SDL/SDL.h>
#include "handheld_menu.h"
#include "miyoo_i18n.h"
#include "miyoo_remap.h"
int g_LanguageId;
int gfx_soft_bilinear, gfx_soft_magbilin;
const struct miyoo_remap_row miyoo_remap_rows[] = {
    {MR_A,MB_X,0,0,"NEXT WEAPON"},{MR_B,MB_A,0,0,"ACTION, RELOAD"},
    {MR_Z,MB_B,0,0,"FIRE"},{MR_R,MB_Y,0,0,"AIM (HOLD)"},
    {MR_START,MB_START,0,0,"PAUSE"},{MR_CUP,MB_R2,0,0,"LOOK UP"},
    {MR_CDOWN,MB_L2,0,0,"LOOK DOWN"},{MR_CLEFT,MB_L1,0,0,"STRAFE LEFT"},
    {MR_CRIGHT,MB_R1,0,0,"STRAFE RIGHT"},{MR_L,MB_NONE,0,0,NULL},
    {MR_STICK,MB_DPAD,0,0,"WALK, TURN"},{MR_DPAD,MB_DPAD,0,MB_SELECT,"LOOK, STRAFE"}
};
const int miyoo_remap_nrows = sizeof miyoo_remap_rows / sizeof miyoo_remap_rows[0];
const char *port_save_dir(void) { return getenv("M7_TEST_DIR"); }
const char *port_save_path(const char *name) { static char path[512]; snprintf(path,sizeof path,"%s/%s",port_save_dir(),name); return path; }
void gfx_sdl12_set_display_mode(int v) { (void)v; }
void gfx_sdl12_set_res_dynamic(int v) { (void)v; }
void gfx_sdl12_set_res_pct(int v) { (void)v; }
void port_request_exit(void) { abort(); }
void port_audio_out_set_muted(int v) { (void)v; }
uint32_t *gfx_soft_get_framebuffer(int *w, int *h) { *w = 0; *h = 0; return NULL; }
int gfx_miyoo_backdrop_size(int *w, int *h) { (void)w; (void)h; return 0; }
int gfx_miyoo_backdrop(uint32_t *p, int w, int h, int pitch) { (void)p;(void)w;(void)h;(void)pitch;return 0; }
int gfx_miyoo_rotate(void) { return 0; }
void gfx_miyoo_present_now(void) { }
int handheld_power_pending(void) { return 0; }
int miyoo_sleepsave_menu_should_close(void) { return 0; }
int savestate_slot_valid(int slot) { (void)slot; return 0; }
void savestate_request_save(int slot) { (void)slot; }
void savestate_request_load(int slot) { (void)slot; }
void savestate_request_exit_save(void) { }
extern void miyoo_menu_overlay(SDL_Surface *screen);
extern void miyoo_menu_overlay_turned(SDL_Surface *screen, int rot);
static void check_overlay(void) {
    SDL_Surface *small = SDL_CreateRGBSurface(SDL_SWSURFACE,320,240,32,0x00ff0000,0x0000ff00,0x000000ff,0);
    SDL_Surface *large = SDL_CreateRGBSurface(SDL_SWSURFACE,640,480,32,0x00ff0000,0x0000ff00,0x000000ff,0);
    assert(small && large);
    handheld_menu_notify("¿ESPAÑOL? É Ù ó");
    SDL_FillRect(small,NULL,0); miyoo_menu_overlay(small);
    for (int rot=0;rot<2;rot++) {
        SDL_FillRect(large,NULL,0); miyoo_menu_overlay_turned(large,rot);
        for (int y=0;y<240;y++) for (int x=0;x<320;x++) {
            uint32_t a=((uint32_t *)((uint8_t *)small->pixels+y*small->pitch))[x]&0xffffff;
            int xx=rot?639-2*x:2*x, yy=rot?479-2*y:2*y;
            uint32_t b=((uint32_t *)((uint8_t *)large->pixels+yy*large->pitch))[xx]&0xffffff;
            assert(a==b);
        }
    }
    SDL_FreeSurface(small); SDL_FreeSurface(large);
}
static int keys(void *arg) {
    int menu = *(int *)arg; SDL_Event e;
    SDL_Delay(200); memset(&e, 0, sizeof e); e.type = SDL_KEYDOWN;
    if (menu == 1) {
        e.key.keysym.sym = SDLK_DOWN;
        for (int i=0;i<4;i++) SDL_PushEvent(&e);
        /* Language is a submenu: open it, move AUTO -> English, confirm. */
        e.key.keysym.sym = SDLK_SPACE; SDL_PushEvent(&e);
        e.key.keysym.sym = SDLK_DOWN; SDL_PushEvent(&e);
        e.key.keysym.sym = SDLK_SPACE; SDL_PushEvent(&e);
        e.key.keysym.sym = SDLK_ESCAPE; SDL_PushEvent(&e);
    } else if (menu == 2) {
        e.key.keysym.sym = SDLK_DOWN; SDL_PushEvent(&e);
        e.key.keysym.sym = SDLK_SPACE; SDL_PushEvent(&e); SDL_PushEvent(&e);
    } else { e.key.keysym.sym = SDLK_SPACE; SDL_PushEvent(&e); }
    return 0;
}
int main(int argc, char **argv) {
    assert(argc == 3 && getenv("M7_TEST_DIR"));
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    SDL_Surface *screen = SDL_SetVideoMode(640, 480, 32, SDL_SWSURFACE); assert(screen);
    handheld_menu_init(screen);
    int mode=0; SDL_Thread *t=SDL_CreateThread(keys,&mode); assert(t);
    assert(handheld_menu_resume_prompt() == 1); SDL_WaitThread(t,NULL);
    mode=2; t=SDL_CreateThread(keys,&mode); assert(t);
    assert(handheld_menu_resume_prompt() == 0); SDL_WaitThread(t,NULL);
    assert(menu_language_choose(ML_AUTO)); /* deterministic initial submenu selection */
    mode=1; t=SDL_CreateThread(keys,&mode); assert(t);
    handheld_menu_run(screen); SDL_WaitThread(t,NULL);
    assert(menu_language_manual() == ML_EN);
    check_overlay();
    assert(menu_language_choose(atoi(argv[2])));
    handheld_menu_test_dump(argv[1]);
    SDL_Quit(); puts("PAL startup prompt and menu navigation passed"); return 0;
}
