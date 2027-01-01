/* hh_input.c: the handheld keys (the Miyoo Mini's, and SFRUSH_PADSCRIPT's letters) -> controller 1, for San Francisco Rush.
 *
 * The game's own layout (SETUP > CONTROLS) is on the pad's buttons, one key for each, so that screen still says what
 * a button does and can still change it:
 *                 on the road                          everywhere else
 *   d-pad         stick and d-pad: steer               stick and d-pad
 *   A             A: gas                               A: OK
 *   B             B: brake                             B: back
 *   X             L: view                              C-up
 *   Y             C-down: reverse                      C-down
 *   L1 / R1       Z / R: gear down / up                L / R (both: DEFAULTS on the CONTROLS screen)
 *   L2            B: brake, a second key               C-left
 *   R2            A: gas, a second key                 C-right
 *   SELECT        C-up: abort (a wrecked or stuck      Z
 *                 car is put back on the road)
 *   START         START: pause                         START
 *   MENU          the kit's game menu (the window backend) */
#include <ultra64.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "hh_hw.h"
#include "hh_os.h"
#include "hh_plat.h"
#include "hh_xram.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (kit) */
#if defined(TARGET_MIYOO)
#include "miyoo_remap.h"
#endif

#define ADDR_PAUSED 0x80021604u /* a byte: 0 on the road, else the pause menu's page */
#define STICK_FULL 80 /* a full push of the N64 stick */
#define STEER_VIS 8   /* retraces from the middle to a full push */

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

/* SFRUSH_PADSCRIPT's letters: d-pad u/d/l/r, A/B/X/Y = a/b/x/y, L1 = m, R1 = n, START = s, L2 = k, R2 = o, SELECT = w. */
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
/* MENU > CONTROLS: the layout above, by what the keys do on the road (and in the menus). */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_TEXT, MB_A, 0, 0, "GAS, OK" },
    { MR_TEXT, MB_B, 0, 0, "BRAKE, BACK" },
    { MR_TEXT, MB_X, 0, 0, "VIEW" },
    { MR_TEXT, MB_Y, 0, 0, "REVERSE" },
    { MR_TEXT, MB_R1, 0, 0, "GEAR UP" },
    { MR_TEXT, MB_L1, 0, 0, "GEAR DOWN" },
    { MR_TEXT, MB_R2, 0, 0, "GAS, 2ND KEY" },
    { MR_TEXT, MB_L2, 0, 0, "BRAKE, 2ND KEY" },
    { MR_TEXT, MB_SELECT, 0, 0, "ABORT, RESET CAR" },
    { MR_START, MB_START, 0, 0, "PAUSE, START" },
    { MR_STICK, MB_DPAD, 0, 0, "STEER, MENUS" },
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

/* BK_PADSCRIPT (tests): "<vi>:<keys>,<vi>:<keys>,..." holds <keys> (the letters above) from VI tick <vi> until the
 * next entry; "<vi>:" lets go of everything. Example: "400:s,410:,700:a,710:" presses START, then A. */
#define HH_SCRIPT_MAX 4096
static struct {
    u32 vi;
    char keys[16];
} sScript[HH_SCRIPT_MAX] SAVESTATE_EXCLUDE;
static int sScriptAt SAVESTATE_EXCLUDE;
static char sScriptHeld[16] SAVESTATE_EXCLUDE;

#if defined(TARGET_MIYOO)
#include <SDL/SDL.h>
/* SFRUSH_PADSCRIPT_SDL=1 (tests): the script's keys go in as SDL key events with the Mini's key syms, so they take the
 * device's path (gfx_sdl12's event loop at the next frame, the CONTROLS remap, controller_handheld_key) */
static int script_sdl_key(int c, int down)
{
    static int on = -1;
    int sym;
    SDL_Event ev;
    if (on < 0) { const char *e = getenv("SFRUSH_PADSCRIPT_SDL"); on = e && e[0] == '1'; }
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
        const char *e = getenv("SFRUSH_PADSCRIPT");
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
    if (sdl < 0) { const char *e = getenv("SFRUSH_PADSCRIPT_SDL"); sdl = e && e[0] == '1'; }
    script_read(); /* (a key before the game first read its pad) */
    if (sScriptN <= 0 || sScriptAt >= sScriptN || sdl) return; /* (sdl: the script's keys come in as the player's) */
    for (p = held; *p; p++) {
        const char *k = strchr(script_letters, *p);
        if (k != NULL && (int)(k - script_letters) != key) hh_input_key((int)(k - script_letters), false);
    }
    sScriptHeld[0] = 0;
    sScriptAt = sScriptN;
    fprintf(stderr, "padscript: over at retrace %u, the player %s\n", hh_vicount, key == -1 ? "is in a race" : key < 0 ? "opened the menu" : "pressed a key");
}

/* MENU (gfx_sdl12.c): the keys pressed in our own menu do not come here, and a script that went on under it would play the game for them */
void hh_input_menu(void) { script_end(-2); }

static void hh_input_script(void)
{
    script_read();
    if (sScriptAt < sScriptN) { /* SFRUSH_PADSCRIPT_END=race: it is also over as soon as a race is there */
        static int race SAVESTATE_EXCLUDE = -1;
        extern int32_t hh_bk_map(void);
        if (race < 0) { const char *e = getenv("SFRUSH_PADSCRIPT_END"); race = e && strcmp(e, "race") == 0; }
        if (race && hh_bk_map() != 0) script_end(-1);
    }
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

static int sSteer SAVESTATE_EXCLUDE;
static u32 sSteerVi SAVESTATE_EXCLUDE;

/* tests: SFRUSH_PILOT=<path file> drives car 0 (tools/sfrush_pilot.h); SFRUSH_CARLOG=<n> prints every car's place each n polls */
#define PILOT_RD(a) hh_rd32(a)
#include "tools/sfrush_pilot.h"
u32 hh_pollcount; /* the game's pad reads so far (one a retrace) */
static int test_steer; /* SFRUSH_PILOT_KEYS=1: the driver has the d-pad's keys alone, as a player here has: -1, 0, 1 */
extern int hh_rsp_busy(void);
static void test_pad(u16 *btn)
{
    static const char *arg SAVESTATE_EXCLUDE = (const char *)1;
    static int every SAVESTATE_EXCLUDE;
    struct pilot_out o;
    if (arg == (const char *)1) {
        const char *e = getenv("SFRUSH_CARLOG");
        arg = getenv("SFRUSH_PILOT");
        every = e ? atoi(e) : 0;
    }
    if (every > 0 && hh_pollcount % (u32)every == 0 && hh_rd32(R2_MODE) == 3) {
        printf("cars %u", (unsigned)hh_pollcount);
        for (int i = 0; i < 8; i++) printf(" %.1f %.1f %.1f %.1f", pilot_f(R2_CAR(i) + CAR_X), pilot_f(R2_CAR(i) + CAR_Y), pilot_f(R2_CAR(i) + CAR_Z), CAR_V(R2_CAR(i)));
        printf("\n");
    }
    { /* SFRUSH_RAMLOAD=<read>:<file>:<hex from>-<hex to>,... : at that pad read, these ranges of the N64's own memory (the
         * reference's M64REF_RAMPOLL dump), so that both draw the same moment of a race */
        static const char *rl SAVESTATE_EXCLUDE = (const char *)1;
        if (rl == (const char *)1) rl = getenv("SFRUSH_RAMLOAD");
        if (rl && strtoul(rl, NULL, 10) <= hh_pollcount && !hh_rsp_busy()) { /* (not under a picture that is being drawn) */
            char file[300] = "", *end;
            const char *f = strchr(rl, ':'), *r = f ? strchr(f + 1, ':') : NULL;
            FILE *in = NULL;
            if (r) { snprintf(file, sizeof(file), "%.*s", (int)(r - f - 1), f + 1); in = fopen(file, "rb"); }
            while (in && r && *r) {
                u32 a = (u32)strtoul(r + 1, &end, 16), b = *end == '-' ? (u32)strtoul(end + 1, &end, 16) : a, w;
                fseek(in, (long)(a & 0x7FFFFF), SEEK_SET);
                for (; a < b && fread(&w, 4, 1, in) == 1; a += 4) hh_wr32(a, w);
                r = *end == ',' ? end : NULL;
            }
            printf("RAMLOAD at read %u: %s\n", (unsigned)hh_pollcount, in ? "ok" : "no file");
            if (in) { extern int hh_gfx_skip; fclose(in); hh_gfx_skip = 2; }
            rl = NULL;
        }
    }
    if (arg == NULL) return;
    o = sfrush_pilot(arg, hh_pollcount);
    if (!o.on) return;
    {
        static int keys SAVESTATE_EXCLUDE = -1;
        if (keys < 0) keys = getenv("SFRUSH_PILOT_KEYS") != NULL;
        if (keys) test_steer = o.sx > sSteer + 12 && o.sx > 0 ? 1 : o.sx < sSteer - 12 && o.sx < 0 ? -1 : 0;
        else sSteer = o.sx;
    }
    if (o.gas) *btn |= A_BUTTON;
    if (o.brake) *btn |= B_BUTTON;
    if (o.abort) *btn |= U_CBUTTONS;
    if (o.reverse) *btn |= D_CBUTTONS;
    if (o.view) *btn |= L_TRIG;
    if (o.horn) *btn |= R_CBUTTONS;
}

/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;

    hh_pollcount++;
    hh_input_script();
    /* a key pressed and let go between two polls still reaches this one */
    bool key[K_COUNT];
    for (int k = 0; k < K_COUNT; k++) {
        key[k] = sKey[k] || sTap[k];
        sTap[k] = false;
    }
    {
        const int want = (key[K_RIGHT] || test_steer > 0 ? STICK_FULL : 0) - (key[K_LEFT] || test_steer < 0 ? STICK_FULL : 0);
        /* the stick takes a moment to get there and back, as a thumb does: a tap is a small correction */
        const u32 gone = hh_vicount - sSteerVi < 8 ? hh_vicount - sSteerVi : 8;
        int step = (int)gone * STICK_FULL / STEER_VIS;
        if ((want > 0 && sSteer < 0) || (want < 0 && sSteer > 0)) sSteer = 0; /* the other way: from the middle */
        if (want == 0) step *= 2;
        if (sSteer < want) sSteer = sSteer + step < want ? sSteer + step : want;
        else if (sSteer > want) sSteer = sSteer - step > want ? sSteer - step : want;
    }
    sSteerVi = hh_vicount;
    if (key[K_UP]) btn |= U_JPAD;
    if (key[K_DOWN]) btn |= D_JPAD;
    if (key[K_LEFT]) btn |= L_JPAD;
    if (key[K_RIGHT]) btn |= R_JPAD;
    if (key[K_A]) btn |= A_BUTTON;
    if (key[K_B]) btn |= B_BUTTON;
    if (key[K_Y]) btn |= D_CBUTTONS;
    if (key[K_R]) btn |= R_TRIG;
    if (hh_rd32(R2_MODE) == R2_ROAD && hh_rd8(ADDR_PAUSED) == 0) {
        if (key[K_X]) btn |= L_TRIG;
        if (key[K_L]) btn |= Z_TRIG;
        if (key[K_L2]) btn |= B_BUTTON;
        if (key[K_R2]) btn |= A_BUTTON;
        if (key[K_SELECT]) btn |= U_CBUTTONS;
    } else {
        if (key[K_X]) btn |= U_CBUTTONS;
        if (key[K_L]) btn |= L_TRIG;
        if (key[K_L2]) btn |= L_CBUTTONS;
        if (key[K_R2]) btn |= R_CBUTTONS;
        if (key[K_SELECT]) btn |= Z_TRIG;
    }
    if (key[K_START]) btn |= START_BUTTON;

    test_pad(&btn);

    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sSteer;
    hh_pad_stick_y = (s8)((key[K_UP] ? STICK_FULL : 0) - (key[K_DOWN] ? STICK_FULL : 0));
}
