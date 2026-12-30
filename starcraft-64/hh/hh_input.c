/* hh_input.c: the handheld keys (the Miyoo Mini's, and SC64_PADSCRIPT's letters) -> controller 1, for StarCraft 64.
 *
 * Layout:
 *   d-pad   the control stick (the cursor), ramping up while held; SELECT held: the N64 d-pad instead
 *   A       A (select, OK); twice on a unit of yours: R + A, every unit of its type on screen
 *   B       B (order, back)
 *   X       C-up                    Y       C-left
 *   L1      C-down (tapped); held with the d-pad: a faster cursor and edge scroll
 *   R2      C-right (tapped)
 *   R2 held: the face buttons are the C buttons, placed as on the HUD: X up, Y left, A right, B down
 *   L2      Z (with the d-pad: scrolls the map, at the stick's far end)
 *   R1      R
 *   SELECT  L
 * Every N64 button has a button of its own: the game reads Z, R and L as held modifiers of all four C buttons
 * (R + C sets a group, Z + C recalls it, L + C is a set of its own), of each other (Z + R build, Z + L minimap) and of
 * A (R + A), so none of them can share one.
 *   START   START (pause)           MENU    the kit's game menu (the window backend) */
#include <ultra64.h>
#include <stdbool.h>
#include <stdio.h>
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
#define STICK_FAST 127 /* past it: the game scales its cursor and map scroll by the stick with no limit of its own */

enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_X, K_Y, K_L, K_R, K_START, K_L2, K_R2, K_SELECT, K_COUNT };

static bool sKey[K_COUNT] SAVESTATE_EXCLUDE;
static bool sTap[K_COUNT] SAVESTATE_EXCLUDE; /* pressed since the last poll (a tap shorter than the gap between polls) */
static int sPressA SAVESTATE_EXCLUDE; /* presses of A no poll has dealt with: two quick ones can fall between two polls */
static int sScriptN SAVESTATE_EXCLUDE = -1; /* BK_PADSCRIPT entries (below); -1 until read */

static void hh_input_key(int key, bool down)
{
    if (key < 0 || key >= K_COUNT)
        return;
    sKey[key] = down;
    if (down)
        sTap[key] = true;
    if (down && key == K_A && sPressA < 2)
        sPressA++;
}

/* SC64_PADSCRIPT's letters: d-pad u/d/l/r, A/B/X/Y = a/b/x/y, L1 = m, R1 = n, START = s, L2 = k, R2 = o, SELECT = w. */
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
/* MENU > CONTROLS: the layout above. What the game does with each button in a mission is in its controller dispatch
 * (0x80038D1C): the C buttons are the commands shown on the HUD, alone or with Z, R or L held. */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_A, MB_A, 0, 0, "SELECT. TWICE: TYPE" },
    { MR_B, MB_B, 0, 0, "ORDER, BACK" },
    { MR_CUP, MB_X, 0, 0, "COMMAND" },
    { MR_CLEFT, MB_Y, 0, 0, "COMMAND" },
    { MR_CDOWN, MB_L1, 0, 0, "COMMAND. HOLD: FASTER" },
    { MR_CRIGHT, MB_R2, 0, 0, "COMMAND. HOLD: ABXY = C" },
    { MR_Z, MB_L2, 0, 0, "HOLD: SCROLL, +C GROUP" },
    { MR_R, MB_R1, 0, 0, "NEXT TYPE, +Z BUILD" },
    { MR_L, MB_SELECT, 0, 0, "+Z MINIMAP" },
    { MR_START, MB_START, 0, 0, "PAUSE" },
    { MR_DPAD, MB_DPAD, 0, 0, "CURSOR (STICK)" },
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

/* BK_PADSCRIPT (tests): "<vi>:<keys>,<vi>:<keys>,..." holds <keys> (the letters above) from VI tick <vi> until the
 * next entry; "<vi>:" lets go of everything. Example: "400:s,410:,700:a,710:" presses START, then A. */
#define HH_SCRIPT_MAX 512
static struct {
    u32 vi;
    char keys[16];
} sScript[HH_SCRIPT_MAX] SAVESTATE_EXCLUDE;
static int sScriptAt SAVESTATE_EXCLUDE;
static char sScriptHeld[16] SAVESTATE_EXCLUDE;

#if defined(TARGET_MIYOO)
#include <SDL/SDL.h>
/* SC64_PADSCRIPT_SDL=1 (tests): the script's keys go in as SDL key events with the Mini's key syms, so they take the
 * device's path (gfx_sdl12's event loop at the next frame, the CONTROLS remap, controller_handheld_key) */
static int script_sdl_key(int c, int down)
{
    static int on = -1;
    int sym;
    SDL_Event ev;
    if (on < 0) { const char *e = getenv("SC64_PADSCRIPT_SDL"); on = e && e[0] == '1'; }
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
        const char *e = getenv("SC64_PADSCRIPT");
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

static bool sR2Was SAVESTATE_EXCLUDE;
static unsigned sR2Since SAVESTATE_EXCLUDE;

/* R2 is held, past a tap (hh_icons.c: the HUD's button pictures follow) */
int hh_input_c_layer(void) { return sR2Was && hh_vicount - sR2Since >= 8; }

/* A menu has the pad: any screen but the mission (0x800A5AB4: 3), or a dialog over it, as the pause menu or the advisor
 * (0x800F0C20, the game's own test in its controller dispatch, 0x80042970). */
static bool in_menu(void)
{
    return hh_rd8(0x800A5AB4u) != 0 || hh_rd8(0x800A5AB5u) != 3 || (hh_rd8(0x800F0C20u) | hh_rd8(0x800F0C21u)) != 0;
}

/* The map scroll at the screen's edges: 7 speeds (the game's option) of 7 steps, in map pixels (0x800C0988). Doubled
 * while L1 speeds things up; always written from the cartridge's own values, so a state saved meanwhile does no harm. */
#define EDGE_TABLE 0x800C0988u
static void edge_scroll(bool fast)
{
    const u8 *rom = hh_rom + (EDGE_TABLE - 0x80000400u) + 0x1000;
    if (hh_rd8(EDGE_TABLE + 48) == (u8)(fast ? rom[48] * 2 : rom[48]))
        return;
    for (u32 i = 0; i < 49; i++)
        hh_wr8(EDGE_TABLE + i, (u8)(fast ? rom[i] * 2 : rom[i]));
}

/* the selection's first unit, 0 without one (+28 / +2A its place on the map, +4C its owner) */
static u32 sel_unit(void)
{
    const u32 unit = hh_rd32(0x800C6C18u);
    return hh_rd8(0x800C6C14u) != 0 && unit >= 0x80000000u && unit < 0x80800000u - 0x118 ? unit : 0;
}

/* the cursor is on the selected unit, one of the player's (a building's half size at most) */
static bool on_own_unit(int x, int y)
{
    const u32 unit = sel_unit();
    return unit != 0 && hh_rd8(unit + 0x4C) == (u8)hh_rd32(0x800B00FCu) &&
           abs((int)hh_rd32(0x800A2EE8u) + x - (s16)hh_rd16(unit + 0x28)) <= 72 &&
           abs((int)hh_rd32(0x800A2EECu) + y - (s16)hh_rd16(unit + 0x2A)) <= 56;
}

/* A pressed twice on a unit of the player's: the second press goes to the game as R + A (its "every unit of this type
 * on screen"), R going down four retraces before A and up after it, as the chord needs. The game takes a few retraces
 * to select what the first press hit, so a quick second one waits for that; anywhere else it is an ordinary A. More
 * presses right after are dropped (the third of a triple would select the one unit again). Returns the buttons to send
 * in place of A, or -1: A is as it is. */
static int double_a(bool down, bool alone, bool dir)
{
    enum { NONE, R_DOWN, R_A, R_UP, WAIT, PLAIN };
    static const u8 len[4] = { 0, 4, 8, 6 };
    static bool armed SAVESTATE_EXCLUDE, swallow SAVESTATE_EXCLUDE;
    static unsigned first SAVESTATE_EXCLUDE, at SAVESTATE_EXCLUDE, done SAVESTATE_EXCLUDE;
    static int cx SAVESTATE_EXCLUDE, cy SAVESTATE_EXCLUDE, mx SAVESTATE_EXCLUDE, my SAVESTATE_EXCLUDE;
    static int step SAVESTATE_EXCLUDE, polls SAVESTATE_EXCLUDE; /* the polls of this step so far */
    static int since SAVESTATE_EXCLUDE; /* the polls since the first press: a long frame sees both late */
    const bool press = sPressA > 0;
    const int x = (s16)hh_rd16(0x800AFE18u), y = (s16)hh_rd16(0x800AFE1Au); /* the cursor */
    if (press) sPressA--;
    if (since < 100) since++;
    if (!alone) { sPressA = 0; armed = false; step = NONE; swallow = swallow && down; return swallow ? 0 : -1; }
    if (press && step == NONE) {
        const int camx = (int)hh_rd32(0x800A2EE8u), camy = (int)hh_rd32(0x800A2EECu);
        const bool same = abs(x - cx) <= 12 && abs(y - cy) <= 12 && camx == mx && camy == my;
        if (done != 0 && same && hh_vicount - done <= 20) {
            swallow = true; done = hh_vicount;
        } else if (armed && same && (hh_vicount - first <= 28 || since <= 2)) {
            step = WAIT; armed = false; swallow = true; polls = 0;
        } else {
            armed = true; done = 0; first = hh_vicount; since = 0; cx = x; cy = y; mx = camx; my = camy;
        }
    }
    if (step == WAIT) {
        if (on_own_unit(x, y)) { step = R_DOWN; polls = 0; at = hh_vicount; }
        else if (dir || (++polls > 10 && hh_vicount - first >= 36)) { step = PLAIN; polls = 0; } /* the d-pad: a box from here */
        else return 0;
    }
    if (step == PLAIN) {
        if (down || polls < 2) { polls++; return A_BUTTON; }
        step = NONE; swallow = false;
    }
    if (step != NONE && polls >= 2 && hh_vicount - at >= len[step]) {
        step = (step + 1) & 3; polls = 0; at = hh_vicount;
        if (step == NONE) done = hh_vicount;
    }
    if (step != NONE) {
        polls++;
        /* the game goes to the next unit type when R comes up, if this byte is set; R + A on bare ground leaves it so */
        if (step == R_UP) hh_wr8(0x800AFDB8u, 0);
        return step == R_A ? R_TRIG | A_BUTTON : R_TRIG;
    }
    if (!down) swallow = false;
    return swallow ? 0 : -1;
}

/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;
    int sx = 0, sy = 0, full;

    hh_input_script();
    {   /* SC64_WIN_AT=<vi> (tests): the mission is won at that retrace (bit 0x80 of the game's flags word 0x800A3440) */
        static long at SAVESTATE_EXCLUDE = -2;
        if (at == -2) { const char *e = getenv("SC64_WIN_AT"); at = e && e[0] ? atol(e) : -1; }
        if (at >= 0 && (long)hh_vicount >= at) { hh_wr32(0x800A3440u, hh_rd32(0x800A3440u) | 0x80u); at = -1; }
    }
    {   /* SC64_CURSOR=<vi>:<x>,<y> (tests): puts the cursor there at that retrace (what the game's 0x80037FE0 writes) */
        static int at SAVESTATE_EXCLUDE = -2, x SAVESTATE_EXCLUDE, y SAVESTATE_EXCLUDE;
        if (at == -2) { const char *e = getenv("SC64_CURSOR"); if (e == NULL || sscanf(e, "%d:%d,%d", &at, &x, &y) != 3) at = -1; }
        if (at >= 0 && (int)hh_vicount >= at) {
            const union { float f; u32 u; } fx = { (float)x }, fy = { (float)y };
            const u32 xy = (u32)x << 16 | (u32)y;
            hh_wr32(0x800AFDBCu, fx.u); hh_wr32(0x800AFDC4u, fy.u);
            hh_wr32(0x800AFDCCu, xy); hh_wr32(0x800AFE18u, xy);
            at = -1;
        }
    }
    /* a key pressed and let go between two polls still reaches this one (the title and menus poll every two or three
     * retraces on the Mini when they run at 30 or 20 fps, and a quick tap fell between them) */
    bool key[K_COUNT];
    for (int k = 0; k < K_COUNT; k++) {
        key[k] = sKey[k] || sTap[k];
        sTap[k] = false;
    }
    const bool menu = in_menu(), mission = !menu && hh_rd8(0x800C6A64u) == 0; /* 0x800C6A64: the build menu is open */
    bool l1_fast = false, cdown = key[K_L];
    {   /* L1 alone in a mission: tapped it is C-down (sent as it is let go, at least four retraces and two polls long);
         * held with the d-pad it speeds the cursor up. With Z, R or L held, or in a menu, it is C-down as it is. */
        static bool was SAVESTATE_EXCLUDE, plain SAVESTATE_EXCLUDE, moved SAVESTATE_EXCLUDE;
        static unsigned since SAVESTATE_EXCLUDE, tap_at SAVESTATE_EXCLUDE;
        static int tap SAVESTATE_EXCLUDE;
        const bool dir = key[K_UP] || key[K_DOWN] || key[K_LEFT] || key[K_RIGHT];
        if (cdown && !was) {
            since = hh_vicount; moved = false;
            plain = !mission || key[K_L2] || key[K_R] || key[K_SELECT];
        }
        if (cdown && dir) moved = true;
        if (!cdown && was && !plain && mission && hh_vicount - since < (moved ? 12u : 30u)) { tap = 2; tap_at = hh_vicount; }
        was = cdown;
        l1_fast = cdown && !plain && mission && dir;
        cdown = (cdown && plain) || tap > 0;
        if (tap > 0 && (tap > 1 || hh_vicount - tap_at >= 3)) tap--;
        edge_scroll(l1_fast);
    }
    {   /* StarCraft 64 moves its cursor with the stick: the d-pad is the stick, a third of a push at first for aiming,
         * a full push after half a second held (the ramp restarts when the d-pad is let go) */
        static unsigned held_since SAVESTATE_EXCLUDE;
        const bool dir = key[K_UP] || key[K_DOWN] || key[K_LEFT] || key[K_RIGHT];
        if (!dir || key[K_SELECT]) held_since = hh_vicount;
        {
            const unsigned held = hh_vicount - held_since; /* retraces, 60 a second */
            full = held >= 30 ? STICK_FULL : STICK_FULL / 3 + (int)((STICK_FULL - STICK_FULL / 3) * held / 30);
            /* L2 (the map) or L1 (the cursor) held: from a full push to past it in a quarter of a second */
            if (key[K_L2] || l1_fast)
                full = held >= 15 ? STICK_FAST : STICK_FULL + (int)((STICK_FAST - STICK_FULL) * held / 15);
        }
    }
    if (menu) {
        /* the N64 d-pad, a step a press: the stick's first third is below the menus' threshold, so taps did nothing.
         * A press lasts at least four retraces (the menus lose shorter ones). */
        static const u16 dpad[4] = { U_JPAD, D_JPAD, L_JPAD, R_JPAD };
        static const u8 from[4] = { K_UP, K_DOWN, K_LEFT, K_RIGHT };
        static unsigned since[4] SAVESTATE_EXCLUDE;
        static bool on[4] SAVESTATE_EXCLUDE;
        for (int i = 0; i < 4; i++) {
            const bool down = key[from[i]];
            if (down && !on[i]) since[i] = hh_vicount;
            on[i] = down || (on[i] && hh_vicount - since[i] < 4);
            if (on[i]) btn |= dpad[i];
        }
    } else if (!key[K_SELECT]) {
        if (key[K_LEFT] && !key[K_RIGHT]) sx = -full;
        if (key[K_RIGHT] && !key[K_LEFT]) sx = full;
        if (key[K_UP] && !key[K_DOWN]) sy = full;
        if (key[K_DOWN] && !key[K_UP]) sy = -full;
    } else { /* SELECT held: the N64 d-pad */
        if (key[K_UP]) btn |= U_JPAD;
        if (key[K_DOWN]) btn |= D_JPAD;
        if (key[K_LEFT]) btn |= L_JPAD;
        if (key[K_RIGHT]) btn |= R_JPAD;
    }
    {   /* R2: held, a face button pressed meanwhile is the C button in its place, and stays so until it is let go
         * (whichever of the two goes up first); let go within half a second with none pressed, it is a C-right press,
         * two polls and at least four retraces long. The game makes the group chords when the C button goes up with Z or
         * R still held (0x80039390, 0x80039644), so the Z or R that was held as R2 went down stays two polls longer */
        static const struct { u8 key; u16 plain, c; } face[4] = {
            { K_X, U_CBUTTONS, U_CBUTTONS }, { K_Y, L_CBUTTONS, L_CBUTTONS },
            { K_A, A_BUTTON, R_CBUTTONS }, { K_B, B_BUTTON, D_CBUTTONS } };
        static bool was[4] SAVESTATE_EXCLUDE, as_c[4] SAVESTATE_EXCLUDE;
        static bool r2_used SAVESTATE_EXCLUDE;
        static int tap SAVESTATE_EXCLUDE;     /* polls left: 4, 3 the press, 2, 1 the Z or R after it */
        static unsigned tap_at SAVESTATE_EXCLUDE; /* the retrace the press began at */
        static u16 chord SAVESTATE_EXCLUDE;
        const bool r2 = key[K_R2];
        if (r2 && !sR2Was) { sR2Since = hh_vicount; r2_used = false; chord = (key[K_R] ? R_TRIG : 0) | (key[K_L2] ? Z_TRIG : 0); }
        for (int i = 0; i < 4; i++) {
            const bool down = key[face[i].key];
            if (down && !was[i]) { as_c[i] = r2; if (r2) r2_used = true; }
            if (face[i].key == K_A) {
                const int twice = double_a(down && !as_c[i], mission && !(down && as_c[i]) && !r2 && !key[K_R] && !key[K_L2] && !key[K_SELECT],
                                           key[K_UP] || key[K_DOWN] || key[K_LEFT] || key[K_RIGHT]);
                if (twice >= 0) { btn |= (u16)twice; was[i] = down; continue; }
            }
            if (down) btn |= as_c[i] ? face[i].c : face[i].plain;
            was[i] = down;
        }
        if (!r2 && sR2Was && !r2_used && hh_vicount - sR2Since < 30) { tap = 4; tap_at = hh_vicount; }
        sR2Was = r2;
        if (tap > 0) {
            btn |= chord | (tap > 2 ? R_CBUTTONS : 0);
            if (tap != 3 || hh_vicount - tap_at >= 3) tap--;
        }
    }
    if (key[K_SELECT]) btn |= L_TRIG;
    if (key[K_R]) btn |= R_TRIG;
    if (cdown) btn |= D_CBUTTONS;
    if (key[K_L2]) btn |= Z_TRIG;
    if (key[K_START]) btn |= START_BUTTON;

    {   /* SC64_INLOG=1 (tests): what goes to the game, its cursor, camera and selection */
        static int on SAVESTATE_EXCLUDE = -1;
        if (on < 0) on = getenv("SC64_INLOG") != NULL;
        if (on)
            printf("[in] vi %u btn %04x stick %d,%d cur %d,%d cam %d,%d sel %d cap %d unit %d,%d\n", hh_vicount, btn, sx, sy,
                   (s16)hh_rd16(0x800AFE18u), (s16)hh_rd16(0x800AFE1Au), (int)hh_rd32(0x800A2EE8u), (int)hh_rd32(0x800A2EECu),
                   hh_rd8(0x800C6C14u), hh_rd8(EDGE_TABLE + 48),
                   sel_unit() ? (s16)hh_rd16(sel_unit() + 0x28) : -1, sel_unit() ? (s16)hh_rd16(sel_unit() + 0x2A) : -1);
    }
    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = (s8)sy;
}
