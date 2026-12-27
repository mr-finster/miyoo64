/* hh_input.c: the handheld keys (the Miyoo Mini's, and CUSA_PADSCRIPT's letters) -> controller 1, for Cruis'n USA.
 *
 * The game's own layout (OPTIONS > CONTROLLER SETUP) has the gas on Z, the brake on L and R, the gears on C-up and C-down,
 * the view on A and the radio on B, but A is also OK in every menu. So the keys mean one thing on the road and another
 * everywhere else (the menus, the pause):
 *
 *            on the road           elsewhere
 *   d-pad    steer (the stick)     d-pad
 *   A        gas (Z)               A (OK)
 *   B        brake (L)             B (options)
 *   X        view (A)              C-up
 *   Y        radio (B)             C-down
 *   R1 / L1  gear up / down (C)    R / L
 *   R2 / L2  gas / brake           C-right / C-left (held together: delete a saved game)
 *   SELECT   the display (C-right) Z
 *   START    START (pause)         START
 *   MENU     the kit's game menu (the window backend) */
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

#define STICK_FULL 80 /* a full push of the N64 stick */
#define STEER_VIS 8   /* retraces from the middle to a full push */

/* the function the game's main loop calls each frame, and the race overlay's ones for driving and for the pause */
#define ADDR_FRAME_FUNC 0x8014C6C0u
#define ROAD_FRAME 0x8002F7DCu
#define PAUSE_FRAME 0x8002ED04u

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

/* CUSA_PADSCRIPT's letters: d-pad u/d/l/r, A/B/X/Y = a/b/x/y, L1 = m, R1 = n, START = s, L2 = k, R2 = o, SELECT = w. */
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
    hh_input_key(key, down != 0);
}

#if defined(TARGET_MIYOO)
/* MENU > CONTROLS: the layout above, by what the keys do on the road (and in the menus). */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_TEXT, MB_A, 0, 0, "GAS, OK" },
    { MR_TEXT, MB_B, 0, 0, "BRAKE, OPTIONS" },
    { MR_TEXT, MB_X, 0, 0, "VIEW" },
    { MR_TEXT, MB_Y, 0, 0, "RADIO" },
    { MR_TEXT, MB_R1, 0, 0, "GEAR UP" },
    { MR_TEXT, MB_L1, 0, 0, "GEAR DOWN" },
    { MR_TEXT, MB_R2, 0, 0, "GAS, 2ND KEY" },
    { MR_TEXT, MB_L2, 0, 0, "BRAKE, 2ND KEY" },
    { MR_TEXT, MB_SELECT, 0, 0, "DISPLAY" },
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
/* CUSA_PADSCRIPT_SDL=1 (tests): the script's keys go in as SDL key events with the Mini's key syms, so they take the
 * device's path (gfx_sdl12's event loop at the next frame, the CONTROLS remap, controller_handheld_key) */
static int script_sdl_key(int c, int down)
{
    static int on = -1;
    int sym;
    SDL_Event ev;
    if (on < 0) { const char *e = getenv("CUSA_PADSCRIPT_SDL"); on = e && e[0] == '1'; }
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

static void hh_input_script(void)
{
    if (sScriptN < 0) {
        const char *e = getenv("CUSA_PADSCRIPT");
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
    while (sScriptAt < sScriptN && hh_vicount >= sScript[sScriptAt].vi) {
        const char *keys = sScript[sScriptAt++].keys, *p;
        for (p = sScriptHeld; *p; p++)
            if (strchr(keys, *p) == NULL && !script_sdl_key(*p, 0))
                controller_handheld_key(*p, 0);
        for (p = keys; *p; p++)
            if (strchr(sScriptHeld, *p) == NULL && !script_sdl_key(*p, 1))
                controller_handheld_key(*p, 1);
        strcpy(sScriptHeld, keys);
    }
}

/* keys held when the screen changed (the gas at the end of a race, or under START for the pause): off the road they count
 * again once let go. In the pause A is START, and a held one hid the START key: it did not go on until A was let go. */
static bool sOld[K_COUNT] SAVESTATE_EXCLUDE;
static u32 sFrameFunc SAVESTATE_EXCLUDE;

static int sSteer SAVESTATE_EXCLUDE;
static u32 sSteerVi SAVESTATE_EXCLUDE;

/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;
    int sx = 0;

    hh_input_script();
    /* a key pressed and let go between two polls still reaches this one (the title and menus poll every two or three
     * retraces on the Mini when they run at 30 or 20 fps, and a quick tap fell between them) */
    bool key[K_COUNT];
    for (int k = 0; k < K_COUNT; k++) {
        key[k] = sKey[k] || sTap[k];
        if (sTap[k] || !sKey[k]) sOld[k] = false;
        sTap[k] = false;
    }
    const u32 func = hh_rd32(ADDR_FRAME_FUNC);
    if (func != sFrameFunc && (func == ROAD_FRAME || func == PAUSE_FRAME || sFrameFunc == ROAD_FRAME || sFrameFunc == PAUSE_FRAME))
        for (int k = 0; k < K_COUNT; k++) sOld[k] = sKey[k];
    sFrameFunc = func;
    if (func == ROAD_FRAME) {
        const int want = (key[K_RIGHT] ? STICK_FULL : 0) - (key[K_LEFT] ? STICK_FULL : 0);
        /* the stick takes a moment to get there and back, as a thumb does: a tap is a small correction */
        const u32 gone = hh_vicount - sSteerVi < 8 ? hh_vicount - sSteerVi : 8;
        int step = (int)gone * STICK_FULL / STEER_VIS;
        if ((want > 0 && sSteer < 0) || (want < 0 && sSteer > 0)) sSteer = 0; /* the other way: from the middle */
        if (want == 0) step *= 2;
        if (sSteer < want) sSteer = sSteer + step < want ? sSteer + step : want;
        else if (sSteer > want) sSteer = sSteer - step > want ? sSteer - step : want;
        sx = sSteer;
        if (key[K_A] || key[K_R2]) btn |= Z_TRIG;
        if (key[K_B] || key[K_L2]) btn |= L_TRIG;
        if (key[K_X]) btn |= A_BUTTON;
        if (key[K_Y]) btn |= B_BUTTON;
        if (key[K_R]) btn |= U_CBUTTONS;
        if (key[K_L]) btn |= D_CBUTTONS;
        if (key[K_SELECT]) btn |= R_CBUTTONS;
    } else {
        sSteer = 0;
        for (int k = 0; k < K_COUNT; k++)
            if (k != K_START && sOld[k]) key[k] = false;
        if (key[K_UP]) btn |= U_JPAD;
        if (key[K_DOWN]) btn |= D_JPAD;
        if (key[K_LEFT]) btn |= L_JPAD;
        if (key[K_RIGHT]) btn |= R_JPAD;
        if (key[K_A]) btn |= func == PAUSE_FRAME ? START_BUTTON : A_BUTTON; /* the pause knows START alone */
        if (key[K_B]) btn |= B_BUTTON;
        if (key[K_X]) btn |= U_CBUTTONS;
        if (key[K_Y]) btn |= D_CBUTTONS;
        if (key[K_R]) btn |= R_TRIG;
        if (key[K_L]) btn |= L_TRIG;
        if (key[K_R2]) btn |= R_CBUTTONS;
        if (key[K_L2]) btn |= L_CBUTTONS;
        if (key[K_SELECT]) btn |= Z_TRIG;
    }
    sSteerVi = hh_vicount;
    if (key[K_START]) btn |= START_BUTTON;

    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = 0;
}
