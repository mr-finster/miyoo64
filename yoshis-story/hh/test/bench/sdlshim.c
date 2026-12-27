/* The few SDL 1.2 calls of gfx_sdl12.c, for a native 32-bit test program without a screen (frame timing tests). The panel is
 * hh_panel.h's simulated one (<GAME>_SIMPANEL). */
#include <SDL/SDL.h>
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <errno.h>
static SDL_PixelFormat F = { .BitsPerPixel = 32, .BytesPerPixel = 4, .Rshift = 16, .Gshift = 8, .Bshift = 0, .Rmask = 0xFF0000, .Gmask = 0xFF00, .Bmask = 0xFF };
static SDL_Surface *surf(int w, int h, void *px) { SDL_Surface *s = calloc(1, sizeof *s); s->format = &F; s->w = w; s->h = h; s->pitch = (Uint16)(w * 4); s->pixels = px ? px : calloc(w * h, 4); return s; }
SDL_Surface *SDL_SetVideoMode(int w, int h, int b, Uint32 f) { (void)b; (void)f; return surf(w, h, 0); }
SDL_Surface *SDL_CreateRGBSurface(Uint32 f, int w, int h, int b, Uint32 r, Uint32 g, Uint32 bl, Uint32 a) { (void)f; (void)b; (void)r; (void)g; (void)bl; (void)a; return surf(w, h, 0); }
SDL_Surface *SDL_CreateRGBSurfaceFrom(void *p, int w, int h, int b, int pi, Uint32 r, Uint32 g, Uint32 bl, Uint32 a) { (void)b; (void)pi; (void)r; (void)g; (void)bl; (void)a; return surf(w, h, p); }
int SDL_Flip(SDL_Surface *s) { (void)s; return 0; }
int SDL_LockSurface(SDL_Surface *s) { (void)s; return 0; }
void SDL_UnlockSurface(SDL_Surface *s) { (void)s; }
void SDL_FreeSurface(SDL_Surface *s) { (void)s; }
int SDL_FillRect(SDL_Surface *s, SDL_Rect *r, Uint32 c) { (void)s; (void)r; (void)c; return 0; }
Uint32 SDL_MapRGB(const SDL_PixelFormat *f, Uint8 r, Uint8 g, Uint8 b) { (void)f; return (Uint32)r << 16 | (Uint32)g << 8 | b; }
int SDL_Init(Uint32 f) { (void)f; return 0; }
int SDL_InitSubSystem(Uint32 f) { (void)f; return 0; }
void SDL_Quit(void) {}
void SDL_WM_SetCaption(const char *a, const char *b) { (void)a; (void)b; }
int SDL_ShowCursor(int t) { return t; }
int SDL_PollEvent(SDL_Event *e) { (void)e; return 0; }
char *SDL_GetError(void) { return (char *)""; }
Uint32 SDL_GetTicks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
void SDL_Delay(Uint32 ms) { struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 }; nanosleep(&t, 0); }
int SDL_EnableKeyRepeat(int a, int b) { (void)a; (void)b; return 0; }
SDL_mutex *SDL_CreateMutex(void) { pthread_mutex_t *m = malloc(sizeof *m); pthread_mutex_init(m, 0); return (SDL_mutex *)m; }
int SDL_mutexP(SDL_mutex *m) { return pthread_mutex_lock((pthread_mutex_t *)m); }
int SDL_mutexV(SDL_mutex *m) { return pthread_mutex_unlock((pthread_mutex_t *)m); }
SDL_cond *SDL_CreateCond(void) { pthread_cond_t *c = malloc(sizeof *c); pthread_cond_init(c, 0); return (SDL_cond *)c; }
int SDL_CondWait(SDL_cond *c, SDL_mutex *m) { return pthread_cond_wait((pthread_cond_t *)c, (pthread_mutex_t *)m); }
int SDL_CondWaitTimeout(SDL_cond *c, SDL_mutex *m, Uint32 ms) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += (long)ms * 1000000; t.tv_sec += t.tv_nsec / 1000000000; t.tv_nsec %= 1000000000; return pthread_cond_timedwait((pthread_cond_t *)c, (pthread_mutex_t *)m, &t) == ETIMEDOUT; }
int SDL_CondBroadcast(SDL_cond *c) { return pthread_cond_broadcast((pthread_cond_t *)c); }
int SDL_CondSignal(SDL_cond *c) { return pthread_cond_signal((pthread_cond_t *)c); }
struct th { int (*f)(void *); void *a; };
static void *run(void *p) { struct th t = *(struct th *)p; free(p); t.f(t.a); return 0; }
SDL_Thread *SDL_CreateThread(int (*f)(void *), void *a) { pthread_t t; struct th *p = malloc(sizeof *p); p->f = f; p->a = a; pthread_create(&t, 0, run, p); return (SDL_Thread *)1; }
/* the menu and the drawing's second thread: not in this program */
int handheld_menu_init(void) { return 0; } int handheld_menu_run(void) { return 0; } int handheld_menu_test_dump(void) { return 0; }
void miyoo_menu_overlay(void *s) { (void)s; } void miyoo_menu_overlay_turned(void *s, int r) { (void)s; (void)r; } int miyoo_worker_start(void) { return 0; }
