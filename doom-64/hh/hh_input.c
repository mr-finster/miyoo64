/* hh_input.c: the handheld keys (the Miyoo Mini's, and D64_PADSCRIPT's letters) -> controller 1, for Doom 64's
 * default button layout ("Default 1": the N64 d-pad moves and turns, Z fires, C-right uses, L/R strafe, A/B change
 * weapon, C-up the automap, C-left runs, C-down makes the d-pad strafe).
 *
 * Layout:
 *   d-pad   move forward/back, turn          A       fire (N64 Z)
 *   B       use / open (C-right)             X / Y   previous / next weapon (N64 A / B)
 *   L1/R1   strafe left / right (N64 L / R)  L2      run (C-left)      R2   strafe with the d-pad (C-down)
 *   SELECT  automap (C-up)                   START   the game's menu   MENU the kit's game menu
 * MENU > CONTROLS remaps the ten buttons (kit miyoo_remap.c). */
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

#define STICK_FULL 80 /* a full push of the N64 stick (the autopilot's; the d-pad gives the N64 d-pad) */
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
    { MR_Z, MB_A, 0, 0, "FIRE" },
    { MR_CRIGHT, MB_B, 0, 0, "USE, OPEN" },
    { MR_A, MB_X, 0, 0, "PREVIOUS WEAPON" },
    { MR_B, MB_Y, 0, 0, "NEXT WEAPON" },
    { MR_L, MB_L1, 0, 0, "STRAFE LEFT" },
    { MR_R, MB_R1, 0, 0, "STRAFE RIGHT" },
    { MR_CLEFT, MB_L2, 0, 0, "RUN (HOLD)" },
    { MR_CDOWN, MB_R2, 0, 0, "STRAFE (HOLD)" },
    { MR_CUP, MB_SELECT, 0, 0, "AUTOMAP" },
    { MR_START, MB_START, 0, 0, "MENU, PAUSE" },
    { MR_DPAD, MB_DPAD, 0, 0, "MOVE, TURN" },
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
        const char *e = getenv("D64_PADSCRIPT");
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
    { /* the Options menus' settings to the card when they change (hh_d64_settings.c) */
        extern void hh_d64_settings_tick(void);
        hh_d64_settings_tick();
    }
    {   /* D64_SOAK (tests, hh_soak.c): its keys replace the script's while it runs */
        extern int hh_soak_on(void);
        extern void hh_soak_keys(char *keys);
        static char held[16] SAVESTATE_EXCLUDE;
        if (hh_soak_on()) {
            char keys[16];
            const char *p;
            hh_soak_keys(keys);
            for (p = held; *p; p++)
                if (strchr(keys, *p) == NULL)
                    controller_handheld_key(*p, 0);
            for (p = keys; *p; p++)
                if (strchr(held, *p) == NULL)
                    controller_handheld_key(*p, 1);
            strcpy(held, keys);
        }
    }
    (void)full;
    { /* the automap with B (use) held: the d-pad is the N64's stick too, which pans the map (the game reads only the stick there
       * and drops the movement itself, am_main.c) */
        extern int hh_d64_map_on(void);
        if (sKey[K_B] && hh_d64_map_on()) {
            sx = sKey[K_RIGHT] ? 80 : sKey[K_LEFT] ? -80 : 0;
            sy = sKey[K_UP] ? 80 : sKey[K_DOWN] ? -80 : 0;
        }
    }
    if (sKey[K_UP]) btn |= U_JPAD;
    if (sKey[K_DOWN]) btn |= D_JPAD;
    if (sKey[K_LEFT]) btn |= L_JPAD;
    if (sKey[K_RIGHT]) btn |= R_JPAD;
    if (sKey[K_A]) btn |= Z_TRIG;
    if (sKey[K_B]) btn |= R_CBUTTONS;
    if (sKey[K_X]) btn |= A_BUTTON;
    if (sKey[K_Y]) btn |= B_BUTTON;
    if (sKey[K_L]) btn |= L_TRIG;
    if (sKey[K_R]) btn |= R_TRIG;
    if (sKey[K_L2]) btn |= L_CBUTTONS;
    if (sKey[K_R2]) btn |= D_CBUTTONS;
    if (sKey[K_SELECT]) btn |= U_CBUTTONS;
    if (sKey[K_START]) btn |= START_BUTTON;

    { /* D64_AUTOPILOT (tests, hh_d64_auto.c) */
        extern void hh_d64_auto(u16 *btn, int *sx, int *sy);
        hh_d64_auto(&btn, &sx, &sy);
    }
    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = (s8)sy;
}
