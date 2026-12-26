/* hh_input.c: the handheld keys (the Miyoo Mini's, and BK_PADSCRIPT's letters) -> controller 1.
 *
 * Layout (The New Tetris reads the N64's D-pad; the stick only mirrors it):
 *   d-pad   D-pad: move, soft drop (down), hard drop (up), menus
 *   A / X   A (rotate)            B / Y   B (rotate the other way)
 *   L1, R1, L2, R2  L (hold piece; R1 gives R and L2 / R2 give Z as well, which the game does not read)
 *   START   START (pause)         SELECT  C-down (the game does not read it)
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

#define STICK_FULL 80 /* a full push of the N64 stick (Banjo-Kazooie reads +-80 as full) */
#define STICK_WALK 36 /* SELECT held */

enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_L, K_R, K_START, K_L2, K_R2, K_SELECT, K_COUNT };

static bool sKey[K_COUNT] SAVESTATE_EXCLUDE;
static int sScriptN SAVESTATE_EXCLUDE = -1; /* BK_PADSCRIPT entries (below); -1 until read */

static void hh_input_key(int key, bool down)
{
    if (key < 0 || key >= K_COUNT)
        return;
    sKey[key] = down;
}

/* BK_PADSCRIPT's letters: d-pad u/d/l/r, A/B/X/Y = a/b/x/y, L1 = m, R1 = n, START = s, L2 = k, R2 = o, SELECT = w. */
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
/* MENU > CONTROLS: the layout above. */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_A, MB_A, MB_X, 0, "ROTATE, OK" },
    { MR_B, MB_B, MB_Y, 0, "ROTATE BACK, BACK" },
    { MR_L, MB_L1, 0, 0, "HOLD PIECE" },
    { MR_R, MB_R1, 0, 0, "HOLD PIECE" },
    { MR_Z, MB_L2, MB_R2, 0, "HOLD PIECE" },
    { MR_START, MB_START, 0, 0, "PAUSE" },
    { MR_CDOWN, MB_SELECT, 0, 0, "NOT USED" },
    { MR_DPAD, MB_DPAD, 0, 0, "MOVE, DROP (UP/DOWN)" },
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

/* BK_PADSCRIPT (tests): "<vi>:<keys>,<vi>:<keys>,..." holds <keys> (the letters above) from VI tick <vi> until the
 * next entry; "<vi>:" lets go of everything. Example: "400:s,410:,700:a,710:" presses START, then A. */
#define HH_SCRIPT_MAX 512
static struct {
    u32 vi;
    char keys[16];
} sScript[HH_SCRIPT_MAX];
static int sScriptAt SAVESTATE_EXCLUDE;
static char sScriptHeld[16] SAVESTATE_EXCLUDE;

static void hh_input_script(void)
{
    if (sScriptN < 0) {
        const char *e = getenv("TNT_PADSCRIPT");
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
            if (strchr(keys, *p) == NULL)
                controller_handheld_key(*p, 0);
        for (p = keys; *p; p++)
            if (strchr(sScriptHeld, *p) == NULL)
                controller_handheld_key(*p, 1);
        strcpy(sScriptHeld, keys);
    }
}

/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;
    int sx = 0, sy = 0, full;

    hh_input_script();
    full = sKey[K_SELECT] ? STICK_WALK : STICK_FULL;
    if (sKey[K_LEFT] && !sKey[K_RIGHT]) sx = -full;
    if (sKey[K_RIGHT] && !sKey[K_LEFT]) sx = full;
    if (sKey[K_UP] && !sKey[K_DOWN]) sy = full;
    if (sKey[K_DOWN] && !sKey[K_UP]) sy = -full;
    if (sx != 0 && sy != 0) { /* a diagonal: the stick's round gate, not the square's corner */
        sx = sx * 7 / 10;
        sy = sy * 7 / 10;
    }
    if (sKey[K_A] || sKey[K_X]) btn |= A_BUTTON;
    if (sKey[K_B] || sKey[K_Y]) btn |= B_BUTTON;
    if (sKey[K_L] || sKey[K_R] || sKey[K_L2] || sKey[K_R2]) btn |= L_TRIG; /* any shoulder holds: the game reads only L for it (tetris.c) */
    if (sKey[K_R]) btn |= R_TRIG;
    if (sKey[K_L2] || sKey[K_R2]) btn |= Z_TRIG;
    if (sKey[K_SELECT]) btn |= D_CBUTTONS;
    if (sKey[K_START]) btn |= START_BUTTON;
    if (sKey[K_UP] && !sKey[K_DOWN]) btn |= U_JPAD;
    if (sKey[K_DOWN] && !sKey[K_UP]) btn |= D_JPAD;
    if (sKey[K_LEFT] && !sKey[K_RIGHT]) btn |= L_JPAD;
    if (sKey[K_RIGHT] && !sKey[K_LEFT]) btn |= R_JPAD;
    sx = sy = 0; /* the D-pad only: the game reads both, and the stick would move pieces twice in some menus */

    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = (s8)sy;
}
