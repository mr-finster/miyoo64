/* hh_input.c: the handheld keys (the Miyoo Mini's, and Q64_PADSCRIPT's letters) -> controller 1, for Quest 64.
 *
 * Quest 64 reads the control stick, A, B, Z, L, R, START and all four C buttons (the four spirits in battle), and
 * never the d-pad, so the d-pad drives the stick. Layout:
 *   d-pad   control stick (a full push; diagonals)
 *   A       A (attack, talk, OK)      B       B (cancel)
 *   X       C-up                      Y       C-left
 *   R2      C-down                    SELECT  C-right
 *   L1      L                         R1      R
 *   L2      Z                         START   START (menu)
 *   MENU    the kit's game menu (the window backend) */
#include <ultra64.h>
#include <stdbool.h>
#if defined(MP3) || defined(WR64)
#include <stdio.h>
#endif
#include <stdlib.h>
#include <string.h>
#include "hh_hw.h"
#include "hh_os.h"
#include "hh_plat.h"
#if defined(MP3) || defined(WR64)
#include "hh_xram.h"
#endif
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
    hh_input_key(key, down != 0);
}

#if defined(TARGET_MIYOO)
/* MENU > CONTROLS: the layout above, with what each does in Quest 64 (tried in the field: the C buttons open the
 * spell window of their spirit, fire/earth/water/wind; R the item window; Z a swing of the staff; B turns the camera
 * behind Brian; L does nothing). */
const struct miyoo_remap_row miyoo_remap_rows[] = {
#if defined(MP3)
    { MR_A, MB_A, 0, 0, "HIT DICE BLOCK, OK" },
    { MR_B, MB_B, 0, 0, "USE ITEM, BACK" },
    { MR_CUP, MB_X, 0, 0, "ITEM LIST (AFTER B)" },
    { MR_CLEFT, MB_Y, 0, 0, "ITEM LIST: PREVIOUS" },
    { MR_CDOWN, MB_R2, 0, 0, "NOT USED" },
    { MR_CRIGHT, MB_SELECT, 0, 0, "ITEM LIST: NEXT" },
    { MR_Z, MB_L1, 0, 0, "BOARD VIEW, MINIGAMES" },
    { MR_L, MB_L2, 0, 0, "VOICE (ON THE BOARDS)" },
    { MR_R, MB_R1, 0, 0, "VIEW MAP, END PRACTICE" },
    { MR_START, MB_START, 0, 0, "PAUSE, START MINIGAME" },
    { MR_STICK, MB_DPAD, 0, 0, "MOVE, PICK, MENUS" },
#elif defined(MM64)
    { MR_A, MB_A, 0, 0, "JUMP, OK" },
    { MR_B, MB_B, 0, 0, "BUSTER, CANCEL" },
    { MR_Z, MB_L1, 0, 0, "SLIDE LEFT, +R LOCK ON" },
    { MR_R, MB_R1, 0, 0, "SLIDE RIGHT, +Z LOCK ON" },
    { MR_CDOWN, MB_Y, 0, 0, "INVESTIGATE" },
    { MR_CUP, MB_X, 0, 0, "MAP ON, OFF" },
    { MR_CLEFT, MB_L2, 0, 0, "KICK, SPECIAL WEAPON" },
    { MR_CRIGHT, MB_R2, 0, 0, "CLOSE VIEW (HOLD)" },
    { MR_L, MB_SELECT, 0, 0, "SLIDE LEFT (AS Z)" },
    { MR_START, MB_START, 0, 0, "PAUSE, SUB-SCREEN" },
    { MR_STICK, MB_DPAD, 0, 0, "WALK, TURN, MENUS" },
#elif defined(DRM)
    { MR_A, MB_A, 0, 0, "ROTATE, OK" },
    { MR_B, MB_B, 0, 0, "ROTATE BACK, CANCEL" },
    { MR_CUP, MB_X, 0, 0, "LANDING GUIDE" },
    { MR_CDOWN, MB_Y, 0, 0, "LANDING GUIDE" },
    { MR_Z, MB_L2, 0, 0, "S-HARD, PASSWORD" },
    { MR_CRIGHT, MB_R2, 0, 0, "LANDING GUIDE" },
    { MR_L, MB_L1, 0, 0, "MARATHON: RAISE VIRUSES" },
    { MR_R, MB_R1, 0, 0, "MARATHON: RAISE VIRUSES" },
    { MR_START, MB_START, 0, 0, "PAUSE, START" },
    { MR_TEXT, MB_SELECT, 0, 0, "HOLD: D-PAD AS STICK" },
    { MR_DPAD, MB_DPAD, 0, 0, "MOVE CAPSULE, MENUS" },
#elif defined(WR64)
    { MR_A, MB_A, 0, 0, "ACCELERATE, OK" },
    { MR_B, MB_B, 0, 0, "CROUCH, BACK" },
    { MR_R, MB_R1, 0, 0, "TIGHT TURN" },
    { MR_Z, MB_L1, 0, 0, "ACCELERATE (AS A)" },
    { MR_CUP, MB_X, 0, 0, "NEAR VIEW" },
    { MR_CDOWN, MB_Y, 0, 0, "FAR VIEW" },
    { MR_CLEFT, MB_L2, 0, 0, "CAMERA TILT ON, OFF" },
    { MR_CRIGHT, MB_R2, 0, 0, "CAMERA TILT ON, OFF" },
    { MR_L, MB_SELECT, 0, 0, "NOT USED" },
    { MR_START, MB_START, 0, 0, "PAUSE, OK" },
    { MR_STICK, MB_DPAD, 0, 0, "STEER, LEAN, MENUS" },
#else /* Q64 */
    { MR_A, MB_A, 0, 0, "ATTACK, TALK, OK" },
    { MR_B, MB_B, 0, 0, "CANCEL, CAMERA" },
    { MR_CUP, MB_X, 0, 0, "FIRE SPELLS" },
    { MR_CLEFT, MB_Y, 0, 0, "EARTH SPELLS" },
    { MR_CDOWN, MB_R2, 0, 0, "WATER SPELLS" },
    { MR_CRIGHT, MB_SELECT, 0, 0, "WIND SPELLS" },
    { MR_Z, MB_L2, 0, 0, "ATTACK, TALK (AS A)" },
    { MR_L, MB_L1, 0, 0, "FIELD CAMERA NEAR, FAR" },
    { MR_R, MB_R1, 0, 0, "ITEMS" },
    { MR_START, MB_START, 0, 0, "MENU" },
    { MR_STICK, MB_DPAD, 0, 0, "WALK, MENUS" },
#endif
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

/* BK_PADSCRIPT (tests): "<vi>:<keys>,<vi>:<keys>,..." holds <keys> (the letters above) from VI tick <vi> until the
 * next entry; "<vi>:" lets go of everything. Example: "400:s,410:,700:a,710:" presses START, then A. */
#define HH_SCRIPT_MAX 512
static struct {
    u32 vi;
    char keys[16];
#if defined(DRM)
} sScript[HH_SCRIPT_MAX];
#else /* Q64 MP3 MM64 */
} sScript[HH_SCRIPT_MAX] SAVESTATE_EXCLUDE; /* a state load must not bring back the saving run's script */
#endif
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

#if defined(MP3) || defined(WR64)
/* MP3_PADPOLL=1 (tests): the script's and MP3_PADAUTO's times count the game's controller reads (as m64ref_input's
 * M64REF_PADSCRIPT does on mupen64plus) instead of retraces, so one script drives both to the same game frames. */
u32 hh_pollcount; /* the game's controller reads so far: game state (a state load brings it back) */
static int pad_poll_clock(void)
{
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("PADPOLL")); on = e && e[0] == '1'; }
    return on;
}
#define PAD_CLOCK() (pad_poll_clock() ? hh_pollcount : hh_vicount)

#endif
static void hh_input_script(void)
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
#if defined(MP3) || defined(WR64)
    while (sScriptAt < sScriptN && PAD_CLOCK() >= sScript[sScriptAt].vi) {
#else /* Q64 MM64 DRM */
    while (sScriptAt < sScriptN && hh_vicount >= sScript[sScriptAt].vi) {
#endif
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

#if defined(MP3) || defined(WR64)
/* MP3_PADAUTO (tests): "<from>-<to>/<period>/<hold>:<keys>[@<hex addr>=<hex word>];..." also presses <keys> (the
 * script's letters) for <hold> VIs of every <period> from VI <from> to <to>, and with a condition only while that word
 * of N64 RAM holds that value: a whole game's A presses without a script entry for each, START only on the rules
 * screens (tools/m64ref_mp3.c's M64REF_PADAUTO does the same on mupen64plus). */
static void hh_input_auto(u16 *btn, int *sx, int *sy, int full)
{
    static int n SAVESTATE_EXCLUDE = -1;
    static struct { u32 from, to, period, hold, ca, cv; int cond; char keys[8]; } r[16] SAVESTATE_EXCLUDE;
    if (n < 0) {
        const char *e = getenv(HH_ENV("PADAUTO"));
        n = 0;
        while (e && *e && n < 16) {
            unsigned f, t, p, h;
            int used = 0;
            if (sscanf(e, "%u-%u/%u/%u:%n", &f, &t, &p, &h, &used) < 4 || used == 0 || p == 0)
                break;
            r[n].from = f; r[n].to = t; r[n].period = p; r[n].hold = h; r[n].cond = 0;
            e += used;
            int k = 0;
            while (*e && *e != ';' && *e != '@') { if (k < 7) r[n].keys[k++] = *e; e++; }
            r[n].keys[k] = 0;
            if (*e == '@') {
                char *end;
                r[n].ca = (u32)strtoul(e + 1, &end, 16);
                r[n].cv = *end == '=' ? (u32)strtoul(end + 1, &end, 16) : 0;
                r[n].cond = 1;
                e = end;
            }
            n++;
            while (*e && *e != ';') e++;
            if (*e == ';') e++;
        }
    }
    const u32 now = PAD_CLOCK();
    for (int i = 0; i < n; i++) {
        if (now < r[i].from || now >= r[i].to || (now - r[i].from) % r[i].period >= r[i].hold)
            continue;
        if (r[i].cond && hh_rd32(r[i].ca) != r[i].cv)
            continue;
        for (const char *p = r[i].keys; *p; p++) switch (*p) {
        case 'a': *btn |= A_BUTTON; break;     case 'b': *btn |= B_BUTTON; break;
        case 's': *btn |= START_BUTTON; break;
#if defined(WR64) /* the pad script's letters: m L1 (L), k L2 (Z) */
        case 'm': *btn |= L_TRIG; break;       case 'k': *btn |= Z_TRIG; break;
#else
        case 'm': *btn |= Z_TRIG; break;       case 'k': *btn |= L_TRIG; break;
#endif
        case 'n': *btn |= R_TRIG; break;
        case 'x': *btn |= U_CBUTTONS; break;   case 'y': *btn |= L_CBUTTONS; break;
        case 'o': *btn |= D_CBUTTONS; break;   case 'w': *btn |= R_CBUTTONS; break;
        case 'l': *sx = -full; break;          case 'r': *sx = full; break;
        case 'u': *sy = full; break;           case 'd': *sy = -full; break;
        }
    }
}

#elif defined(MM64)
/* MM64_GOTO (tests): "<vi>:<x>:<z>[:<keys>]/<x>:<z>[:<keys>]/..." from that VI walks Mega Man to each point of the
 * field in turn (his position and heading read from RAM each poll: x 0x80204B6C, z 0x80204B74, heading 0x80204A06,
 * 4096 a turn), turning on the stick and pushing it forward once facing it, the keys held on the way (e.g. "b" fires);
 * a point is reached within 48 units. Then the pad script has the pad again. The game sees an ordinary pad, so the polls
 * MM64_PADLOG prints replay the walk on the N64 reference. MM64_GOTO_LOG=1 prints each step. */
#include "hh_xram.h"
#include <math.h>
#include <stdio.h>
static void hh_input_goto(int *sx, int *sy, u16 *btn)
{
    static const char *g SAVESTATE_EXCLUDE = (const char *)-1;
    static int logit SAVESTATE_EXCLUDE;
    static unsigned stuck SAVESTATE_EXCLUDE, polls SAVESTATE_EXCLUDE;
    static int32_t lastx SAVESTATE_EXCLUDE, lastz SAVESTATE_EXCLUDE;
    if (g == (const char *)-1) {
        g = getenv(HH_ENV("GOTO"));
        logit = getenv(HH_ENV("GOTO_LOG")) != NULL;
    }
    if (g == NULL || *g == 0 || hh_vicount < (unsigned)strtoul(g, NULL, 10))
        return;
    {
        const char *p = strchr(g, ':');
        char *end;
        long tx, tz;
        char keys[16] = "";
        int k = 0;
        if (p == NULL) { g = NULL; return; }
        tx = strtol(p + 1, &end, 10);
        if (*end != ':') { g = NULL; return; }
        tz = strtol(end + 1, &end, 10);
        if (*end == ':')
            for (end++; *end && *end != '/' && k < 15; end++)
                keys[k++] = *end;
        keys[k] = 0;
        {
            const int32_t x = (int32_t)hh_rd32(0x80204B6C), z = (int32_t)hh_rd32(0x80204B74);
            const int h = hh_rd16(0x80204A06) & 4095;
            const double dx = (double)(tx - x), dz = (double)(tz - z);
            /* heading 0 walks toward -z; a smaller heading is a turn to the left (stick left) */
            const int want = (int)lround(atan2(-dx, -dz) * 4096.0 / (2.0 * M_PI)) & 4095;
            int diff = ((want - h + 2048) & 4095) - 2048;
            polls++;
            if (dx * dx + dz * dz < 48.0 * 48.0 || (polls > 30 && stuck > 90)) {
                if (logit) printf("goto vi %u: at %d,%d for %ld,%ld%s\n", hh_vicount, x, z, tx, tz, stuck > 90 ? " (stuck)" : "");
                g = *end == '/' ? end + 1 : NULL; /* the next point: same form without the vi */
                if (g) {
                    static char buf[2][1024] SAVESTATE_EXCLUDE;
                    static int nb SAVESTATE_EXCLUDE;
                    nb ^= 1;
                    snprintf(buf[nb], sizeof(buf[nb]), "0:%s", g);
                    g = buf[nb];
                }
                stuck = polls = 0;
                return;
            }
            if (abs(x - lastx) + abs(z - lastz) < 2) stuck++; else stuck = 0;
            lastx = x; lastz = z;
            *sx = diff < -40 ? -STICK_FULL : diff > 40 ? STICK_FULL : 0; /* full pushes only: the reference pad has no other */
            *sy = abs(diff) < 400 ? STICK_FULL : 0;
            for (k = 0; keys[k]; k++) {
                switch (keys[k]) {
                case 'a': *btn |= A_BUTTON; break;
                case 'b': *btn |= B_BUTTON; break;
                case 'm': *btn |= Z_TRIG; break; /* the pad script's letters: m L1 (Z), n R1 (R) */
                case 'n': *btn |= R_TRIG; break;
                }
            }
            if (logit) printf("goto vi %u: %d,%d h %d want %d -> %ld,%ld\n", hh_vicount, x, z, h, want, tx, tz);
        }
    }
}


#else /* Q64 DRM */
#endif
#if defined(WR64)
/* WR64_PPOKE "<read>:<hex addr>=<hex word>,..." (tests): pokes by controller read, as the N64 side's; read 0: from
 * osContInit, right after the game seeds its random numbers from the clock */
void wr64_ppoke(void)
{
    static const char *pp SAVESTATE_EXCLUDE = (const char *)1;
    if (pp == (const char *)1) pp = getenv(HH_ENV("PPOKE"));
    while (pp && *pp) {
        char *end;
        unsigned long n = strtoul(pp, &end, 10), a, v;
        if (*end != ':' || hh_pollcount < n) break;
        a = strtoul(end + 1, &end, 16);
        v = *end == '=' ? strtoul(end + 1, &end, 16) : 0;
        *(volatile u32 *)(uintptr_t)a = (u32)v;
        pp = *end == ',' ? end + 1 : NULL;
    }
}
#endif
/* osContGetReadData: the pad the game sees this poll. */
void hh_input_poll(void)
{
    u16 btn = 0;
    int sx = 0, sy = 0, full;

#if defined(MP3) || defined(WR64)
    hh_pollcount++;
    {
        static int every SAVESTATE_EXCLUDE = -1;
        if (every < 0) every = getenv(HH_ENV("POLLLOG")) ? atoi(getenv(HH_ENV("POLLLOG"))) : 0;
        if (every > 0 && hh_pollcount % (u32)every == 0) printf("poll %u vi %u\n", (unsigned)hh_pollcount, (unsigned)hh_vicount);
    }
#endif
#if defined(WR64)
#if defined(__linux__) && !defined(HH_RELEASE)
    { /* WR64_QMARK "<poll>,<poll>,..." (tests): marks for the instruction counting plugin (tools/insnmark.c) */
        static const char *qm SAVESTATE_EXCLUDE = (const char *)1;
        extern int prctl(int, ...);
        if (qm == (const char *)1) qm = getenv(HH_ENV("QMARK"));
        while (qm && *qm) {
            char *end;
            unsigned long n = strtoul(qm, &end, 10);
            if (hh_pollcount < n) break;
            prctl(0x57523634, n);
            qm = *end == ',' ? end + 1 : NULL;
        }
    }
#endif
    { /* WR64_RAMLOAD=<read>:<file> (tests): at that read, the N64's memory (the reference's M64REF_RAMPOLL dump), but
         * for the kernel's own (threads, queues, libultra), the sound's and the picture's, and the graphics pools */
        static const char *rl SAVESTATE_EXCLUDE = (const char *)1;
        if (rl == (const char *)1) rl = getenv(HH_ENV("RAMLOAD"));
        if (rl && strtoul(rl, NULL, 10) <= hh_pollcount) {
            static const u32 keep[][2] = {{0x80000000, 0x80046500}, {0x800E8370, 0x800F4B30}, {0x8011F640, 0x8014F000},
                {0x80151600, 0x80154050}, {0x801D7800, 0x801DAD00}, {0x802A3000, 0x802C5800}, {0x80380000, 0x80400000}};
            FILE *f = fopen(strchr(rl, ':') + 1, "rb");
            for (u32 a = 0x80000000; f && a < 0x80400000; a += 4) {
                u32 w, k;
                if (fread(&w, 4, 1, f) != 1) break;
                for (k = 0; k < sizeof(keep) / sizeof(keep[0]) && !(a >= keep[k][0] && a < keep[k][1]); k++) {}
                if (k == sizeof(keep) / sizeof(keep[0])) *(volatile u32 *)(uintptr_t)a = w;
            }
            printf("RAMLOAD at read %u: %s\n", (unsigned)hh_pollcount, f ? "ok" : "no file");
            if (f) fclose(f);
            { extern int wr64_pilot_reset; wr64_pilot_reset = 1; }
            rl = NULL;
        }
    }
    { /* WR64_RAMPOLL "<dir>:<read>,<read>,..." (tests): the 4 MB of RDRAM at these controller reads */
        static const char *dl SAVESTATE_EXCLUDE = (const char *)1; static char dir[256];
        if (dl == (const char *)1) { dl = getenv(HH_ENV("RAMPOLL")); if (dl) { const char *c = strchr(dl, ':'); snprintf(dir, sizeof(dir), "%.*s", (int)(c - dl), dl); dl = c + 1; } }
        while (dl && *dl && strtoul(dl, NULL, 10) <= hh_pollcount) {
            char f[320]; FILE *o; snprintf(f, sizeof(f), "%s/%06lu.ram", dir, (unsigned long)hh_pollcount);
            if ((o = fopen(f, "wb")) != NULL) { fwrite((const void *)0x80000000u, 1, 4u << 20, o); fclose(o); }
            dl = strchr(dl, ','); if (dl) dl++;
        }
    }
    wr64_ppoke();
#endif
    hh_input_script();
    /* a key pressed and let go between two polls still reaches this one (the title and menus poll every two or three
     * retraces on the Mini when they run at 30 or 20 fps, and a quick tap fell between them) */
    bool key[K_COUNT];
    for (int k = 0; k < K_COUNT; k++) {
        key[k] = sKey[k] || sTap[k];
        sTap[k] = false;
    }
    full = STICK_FULL;
#if defined(DRM)
    if (key[K_SELECT]) { /* the d-pad as the control stick */
        if (key[K_LEFT] && !key[K_RIGHT]) sx = -full;
        if (key[K_RIGHT] && !key[K_LEFT]) sx = full;
        if (key[K_UP] && !key[K_DOWN]) sy = full;
        if (key[K_DOWN] && !key[K_UP]) sy = -full;
    } else {
        if (key[K_UP]) btn |= U_JPAD;
        if (key[K_DOWN]) btn |= D_JPAD;
        if (key[K_LEFT]) btn |= L_JPAD;
        if (key[K_RIGHT]) btn |= R_JPAD;
    }
#else /* Q64 MP3 MM64 */
    if (key[K_LEFT] && !key[K_RIGHT]) sx = -full;
    if (key[K_RIGHT] && !key[K_LEFT]) sx = full;
    if (key[K_UP] && !key[K_DOWN]) sy = full;
    if (key[K_DOWN] && !key[K_UP]) sy = -full;
#endif
    if (key[K_A]) btn |= A_BUTTON;
    if (key[K_B]) btn |= B_BUTTON;
#if defined(MP3) || defined(MM64) || defined(WR64)
    if (key[K_L]) btn |= Z_TRIG;
#else /* Q64 DRM */
    if (key[K_L]) btn |= L_TRIG;
#endif
    if (key[K_R]) btn |= R_TRIG;
#if defined(MM64) || defined(WR64)
    if (key[K_Y]) btn |= D_CBUTTONS;
#endif
    if (key[K_X]) btn |= U_CBUTTONS;
#if defined(MP3)
    if (key[K_Y]) btn |= L_CBUTTONS;
    if (key[K_R2]) btn |= D_CBUTTONS;
    if (key[K_SELECT]) btn |= R_CBUTTONS;
    if (key[K_L2]) btn |= L_TRIG;
#elif defined(MM64) || defined(WR64)
    if (key[K_L2]) btn |= L_CBUTTONS;
    if (key[K_R2]) btn |= R_CBUTTONS;
    if (key[K_SELECT]) btn |= L_TRIG;
#elif defined(DRM)
    if (key[K_Y]) btn |= D_CBUTTONS;
    if (key[K_L2]) btn |= Z_TRIG;
    if (key[K_R2]) btn |= R_CBUTTONS;
#else /* Q64 */
    if (key[K_Y]) btn |= L_CBUTTONS;
    if (key[K_R2]) btn |= D_CBUTTONS;
    if (key[K_SELECT]) btn |= R_CBUTTONS;
    if (key[K_L2]) btn |= Z_TRIG;
#endif
    if (key[K_START]) btn |= START_BUTTON;
#if defined(MP3) || defined(WR64)
    hh_input_auto(&btn, &sx, &sy, full);
#endif

#if defined(MM64)
    hh_input_goto(&sx, &sy, &btn);
#endif
#if defined(WR64)
    { extern void wr64_pilot(u16 *btn, int *sx, int *sy); wr64_pilot(&btn, &sx, &sy); } /* tests */
#endif
    hh_pad_buttons = btn;
    hh_pad_stick_x = (s8)sx;
    hh_pad_stick_y = (s8)sy;
}
#if defined(WR64) && defined(WR64_SKIPTEST) /* measuring only: bit mask of draw functions left out */
int wr_skip(int b) { static int m = -1; if (m < 0) m = getenv(HH_ENV("SKIP")) ? atoi(getenv(HH_ENV("SKIP"))) : 0; return m & b; }
#endif
