/* hh_input.c: the handheld keys (the Miyoo Mini's, and PKS_PADSCRIPT's letters) -> controller 1, for Pokemon Stadium.
 *
 * The game's menus read the N64's d-pad and never the stick; some of the mini-games read the stick. The Mini's d-pad
 * is sent as both. Layout:
 *   d-pad   d-pad and control stick (a full push; diagonals)
 *   A       A                         B       B
 *   X       C-up                      Y       C-down
 *   L2      C-left                    R2      C-right
 *   L1      L                         R1      R
 *   SELECT  Z                         START   START
 *   MENU    the kit's game menu (the window backend) */
#include <ultra64.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "hh_hw.h"
#include "hh_os.h"
#include "hh_plat.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (kit) */
#if defined(TARGET_MIYOO)
#include "miyoo_remap.h"
#endif

#define STICK_FULL 80 /* a full push of the N64 stick */

enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_L, K_R, K_START, K_L2, K_R2, K_SELECT, K_COUNT };

static bool sKey[K_COUNT] SAVESTATE_EXCLUDE;
static bool sTap[K_COUNT] SAVESTATE_EXCLUDE; /* pressed since the last poll (a tap shorter than the gap between polls) */
static int sScriptN SAVESTATE_EXCLUDE = -1; /* BK_PADSCRIPT entries (below); -1 until read */

static void hh_input_key(int key, bool down)
{
    if (key < 0 || key >= K_COUNT)
        return;
    sKey[key] = down;
    if (down)
        sTap[key] = true;
}

static int sScriptKey SAVESTATE_EXCLUDE; /* the key comes from the script */
static void script_end(int sym);

/* Q64_PADSCRIPT's letters: d-pad u/d/l/r, A/B/X/Y = a/b/x/y, L1 = m, R1 = n, START = s, L2 = k, R2 = o, SELECT = w. */
void controller_handheld_key(int sym, int down)
{
    int key = -1;
#if defined(TARGET_MIYOO)
    sym = miyoo_remap_key(sym); /* MENU > CONTROLS (kit miyoo_remap.c); the letters above pass unchanged */
#endif
    switch (sym) {
    case 'u': key = K_UP; break;
    case 'd': key = K_DOWN; break;
    case 'l': key = K_LEFT; break;
    case 'r': key = K_RIGHT; break;
    case 'a': key = K_A; break;
    case 'b': key = K_B; break;
    case 'x': key = K_X; break;
    case 'y': key = K_Y; break;
    case 'm': key = K_L; break;
    case 'n': key = K_R; break;
    case 's': key = K_START; break;
    case 'k': key = K_L2; break;
    case 'o': key = K_R2; break;
    case 'w': key = K_SELECT; break;
#if defined(TARGET_MIYOO)
    /* the Miyoo Mini's SDL 1.2 keys (stock / Onion SDL); MENU (Escape) is the window backend's */
    case 273: key = K_UP; break;     /* SDLK_UP */
    case 274: key = K_DOWN; break;   /* SDLK_DOWN */
    case 276: key = K_LEFT; break;   /* SDLK_LEFT */
    case 275: key = K_RIGHT; break;  /* SDLK_RIGHT */
    case 32: key = K_A; break;       /* SDLK_SPACE: A */
    case 306: key = K_B; break;      /* SDLK_LCTRL: B */
    case 304: key = K_X; break;      /* SDLK_LSHIFT: X */
    case 308: key = K_Y; break;      /* SDLK_LALT: Y */
    case 'e': key = K_L; break;      /* L1 */
    case 't': key = K_R; break;      /* R1 */
    case 9: key = K_L2; break;       /* SDLK_TAB: L2 */
    case 8: key = K_R2; break;       /* SDLK_BACKSPACE: R2 */
    case 13: key = K_START; break;   /* SDLK_RETURN: START */
    case 305: key = K_SELECT; break; /* SDLK_RCTRL: SELECT */
#endif
    }
    if (down && !sScriptKey && key >= 0) script_end(key);
    hh_input_key(key, down != 0);
}

#if defined(TARGET_MIYOO)
/* MENU > CONTROLS: the layout above, with what each does */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_A, MB_A, 0, 0, "OK, BATTLE" },
    { MR_B, MB_B, 0, 0, "BACK, POKEMON" },
    { MR_L, MB_L1, 0, 0, "CANCEL" },
    { MR_R, MB_R1, 0, 0, "CHECK (HOLD)" },
    { MR_CDOWN, MB_Y, 0, 0, "MOVE, POKEMON" },
    { MR_CUP, MB_X, 0, 0, "MOVE, POKEMON" },
    { MR_CLEFT, MB_L2, 0, 0, "MOVE, POKEMON" },
    { MR_CRIGHT, MB_R2, 0, 0, "MOVE, POKEMON" },
    { MR_Z, MB_SELECT, 0, 0, "Z" },
    { MR_START, MB_START, 0, 0, "START, RUN" },
    { MR_STICK, MB_DPAD, 0, 0, "MENUS, MINI-GAMES" },
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

/* BK_PADSCRIPT (tests): "<vi>:<keys>,<vi>:<keys>,..." holds <keys> (the letters above) from VI tick <vi> until the
 * next entry; "<vi>:" lets go of everything. Example: "400:s,410:,700:a,710:" presses START, then A. */
#define HH_SCRIPT_MAX 4096
static struct {
    u32 vi;
    char keys[16];
} sScript[HH_SCRIPT_MAX] SAVESTATE_EXCLUDE; /* a state load must not bring back the saving run's script */
static int sScriptAt SAVESTATE_EXCLUDE;
static char sScriptHeld[16] SAVESTATE_EXCLUDE;

#if defined(TARGET_MIYOO)
#include <SDL/SDL.h>
/* Q64_PADSCRIPT_SDL=1 (tests): the script's keys go in as SDL key events with the Mini's key syms, so they take the
 * device's path (gfx_sdl12's event loop at the next frame, the CONTROLS remap, controller_handheld_key) */
static int script_sdl_key(int c, int down)
{
    static int on = -1;
    int sym;
    SDL_Event ev;
    if (on < 0) { const char *e = getenv(HH_ENV("PADSCRIPT_SDL")); on = e && e[0] == '1'; }
    if (!on)
        return 0;
    switch (c) {
    case 'u': sym = 273; break; case 'd': sym = 274; break; case 'l': sym = 276; break; case 'r': sym = 275; break;
    case 'a': sym = 32; break;  case 'b': sym = 306; break; case 'x': sym = 304; break; case 'y': sym = 308; break;
    case 'm': sym = 'e'; break; case 'n': sym = 't'; break; case 's': sym = 13; break;  case 'k': sym = 9; break;
    case 'o': sym = 8; break;   case 'w': sym = 305; break; default: return 0;
    }
    memset(&ev, 0, sizeof(ev));
    ev.type = ev.key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.sym = (SDLKey)sym;
    SDL_PushEvent(&ev);
    return 1;
}
#else
static int script_sdl_key(int c, int down) { (void)c; (void)down; return 0; }
#endif

static void script_read(void)
{
    if (sScriptN < 0) {
        const char *e = getenv(HH_ENV("PADSCRIPT"));
        sScriptN = 0;
        while (e != NULL && *e && sScriptN < HH_SCRIPT_MAX) {
            char *end;
            int k = 0;
            sScript[sScriptN].vi = (u32)strtoul(e, &end, 10);
            if (end == e || *end != ':')
                break;
            for (e = end + 1; *e && *e != ','; e++)
                if (k < 15)
                    sScript[sScriptN].keys[k++] = *e;
            sScript[sScriptN++].keys[k] = 0;
            if (*e == ',')
                e++;
        }
    }
}

/* The player has pressed a key of their own: the script is over for good. What it holds is let
 * go, but for the key the player holds now. (Before, it let go of keys the player held.) */
static const char script_letters[K_COUNT + 1] = "udlrabxymnskow"; /* as K_UP ... */
static void script_end(int key)
{
    const char *p, *held = sScriptHeld;
    static int sdl SAVESTATE_EXCLUDE = -1;
    if (sdl < 0) { const char *e = getenv(HH_ENV("PADSCRIPT_SDL")); sdl = e && e[0] == '1'; }
    script_read(); /* (a key before the game first read its pad) */
    if (sScriptN <= 0 || sScriptAt >= sScriptN || sdl) return; /* (sdl: the script's keys come in as the player's) */
    for (p = held; *p; p++) {
        const char *k = strchr(script_letters, *p);
        if (k != NULL && (int)(k - script_letters) != key) hh_input_key((int)(k - script_letters), false);
    }
    sScriptHeld[0] = 0;
    sScriptAt = sScriptN;
    fprintf(stderr, "padscript: over at retrace %u, the player %s\n", hh_vicount, key < 0 ? "opened the menu" : "pressed a key");
}

/* MENU (gfx_sdl12.c): the keys pressed in our own menu do not come here, and a script that went on under it would play the game for them */
void hh_input_menu(void) { script_end(-2); }

static void hh_input_script(void)
{
    script_read();
    while (sScriptAt < sScriptN && hh_vicount >= sScript[sScriptAt].vi) {
        const char *keys = sScript[sScriptAt++].keys, *p;
        sScriptKey = 1;
        for (p = sScriptHeld; *p; p++)
            if (strchr(keys, *p) == NULL && !script_sdl_key(*p, 0))
                controller_handheld_key(*p, 0);
        for (p = keys; *p; p++)
            if (strchr(sScriptHeld, *p) == NULL && !script_sdl_key(*p, 1))
                controller_handheld_key(*p, 1);
        sScriptKey = 0;
        strcpy(sScriptHeld, keys);
    }
}

/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;
    int sx = 0, sy = 0, full;

    hh_input_script();
    /* a key pressed and let go between two polls still reaches this one (the title and menus poll every two or three
     * retraces on the Mini when they run at 30 or 20 fps, and a quick tap fell between them) */
    bool key[K_COUNT];
    for (int k = 0; k < K_COUNT; k++) {
        key[k] = sKey[k] || sTap[k];
        sTap[k] = false;
    }
    full = STICK_FULL;
    if (key[K_LEFT] && !key[K_RIGHT]) sx = -full;
    if (key[K_RIGHT] && !key[K_LEFT]) sx = full;
    if (key[K_UP] && !key[K_DOWN]) sy = full;
    if (key[K_DOWN] && !key[K_UP]) sy = -full;
    if (sx < 0) btn |= L_JPAD;
    if (sx > 0) btn |= R_JPAD;
    if (sy > 0) btn |= U_JPAD;
    if (sy < 0) btn |= D_JPAD;
    if (key[K_A]) btn |= A_BUTTON;
    if (key[K_B]) btn |= B_BUTTON;
    if (key[K_L]) btn |= L_TRIG;
    if (key[K_R]) btn |= R_TRIG;
    if (key[K_Y]) btn |= D_CBUTTONS;
    if (key[K_X]) btn |= U_CBUTTONS;
    if (key[K_L2]) btn |= L_CBUTTONS;
    if (key[K_R2]) btn |= R_CBUTTONS;
    if (key[K_SELECT]) btn |= Z_TRIG;
    if (key[K_START]) btn |= START_BUTTON;

    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = (s8)sy;
}
