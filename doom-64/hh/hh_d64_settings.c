/* hh_d64_settings.c: the Options menus' settings kept across restarts (the port's; the N64 kept none).
 *
 * <save dir>/options.sav, 32 bytes:
 *   0  "D64O"            4  version (1)        5  field bytes (22)
 *   6  brightness 0-100  7  music volume 0-100  8  sound volume 0-100  9  stick sensitivity 0-100
 *   10 Center Display x -16..24 (s8)          11 Center Display y -20..12 (s8)
 *   12 messages 0/1      13 status bar 0/1      14 Control Pad's "Default n" 0-4
 *   15-27 the Control Pad's 13 actions: each one's button as its bit number in the game's PAD_ masks
 *   28 CRC-32 of bytes 0-27 (little-endian)
 * A missing, short, foreign or damaged file (size, tag, version, CRC) gives the defaults: the N64's, but Brightness 100
 * (the N64's 0 is too dark on the Mini's screen). A good file's values are clamped to the menus' ranges; a button that
 * is not one of the pad's 13, or one used twice, gives that "Default n" layout.
 *
 * Loaded at the game's start (D_DoomMain, before I_Init: S_Init sets the volumes from it, the first level's fade-in
 * goes to its brightness). Written (miyoo_sleepsave_write_file: .tmp, fsync, rename) when a value changed and has
 * stayed for half a second (a held slider writes once), and at exit. Not while a demo plays (G_PlayDemoPtr swaps in
 * the demo's buttons and sensitivity). A save state restores the game's memory, these values in it: the file's values
 * are put back after the load (the settings win, so an older state can't darken the game or undo a volume change).
 * The Controller Pak, passwords and save states are not touched.
 * D64_SETTINGS=0 (tests): none of this; the N64's defaults (Brightness 0), no file read or written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hh_plat.h"
#include "savestate.h"
#include "miyoo_sleepsave.h"

#define OPT_SIZE 32
#define OPT_VERSION 1
#define OPT_FIELDS 22
#define OPT_BRIGHT_DEFAULT 100 /* also the Display menu's Default (m_main.c, PORT) */

extern int brightness, MusVolume, SfxVolume, M_SENSITIVITY, Display_X, Display_Y, ConfgNumb;
extern int enable_messages, enable_statusbar; /* boolean */
extern int ActualConfiguration[13], DefaultConfiguration[5][13];
extern int demoplayback;
extern void P_RefreshBrightness(void);
extern void S_SetMusicVolume(int volume);
extern void S_SetSoundVolume(int volume);
extern void I_MoveDisplay(int x, int y);

typedef struct {
    int bright, mus, sfx, sens, dx, dy, msg, bar, cfg, pad[13];
} opts_t;

static opts_t sSaved SAVESTATE_EXCLUDE;   /* the values on the card (or the defaults until a first write) */
static opts_t sPending SAVESTATE_EXCLUDE; /* a change waiting to settle */
static unsigned sPendingVi SAVESTATE_EXCLUDE;
static int sOn SAVESTATE_EXCLUDE, sHavePending SAVESTATE_EXCLUDE, sReapply SAVESTATE_EXCLUDE;
static char sPath[600] SAVESTATE_EXCLUDE;

static unsigned crc32_of(const unsigned char *p, int n)
{
    unsigned c = 0xffffffffu;
    int k;
    while (n-- > 0) {
        c ^= *p++;
        for (k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the pad's 13 buttons (the Control Pad menu's TempConfiguration): bit numbers */
static int pad_bit_ok(int bit)
{
    return (bit >= 16 && bit <= 21) || (bit >= 24 && bit <= 31 && bit != 28); /* not START (28) */
}

static void opts_get(opts_t *o)
{
    o->bright = brightness; o->mus = MusVolume; o->sfx = SfxVolume; o->sens = M_SENSITIVITY;
    o->dx = Display_X; o->dy = Display_Y; o->msg = enable_messages != 0; o->bar = enable_statusbar != 0;
    o->cfg = ConfgNumb;
    memcpy(o->pad, ActualConfiguration, sizeof o->pad);
}

static void opts_set(const opts_t *o)
{
    brightness = o->bright; MusVolume = o->mus; SfxVolume = o->sfx; M_SENSITIVITY = o->sens;
    Display_X = o->dx; Display_Y = o->dy; enable_messages = o->msg; enable_statusbar = o->bar;
    ConfgNumb = o->cfg;
    memcpy(ActualConfiguration, o->pad, sizeof o->pad);
}

static void opts_defaults(opts_t *o)
{
    memset(o, 0, sizeof *o);
    o->bright = OPT_BRIGHT_DEFAULT;
    o->mus = 80; o->sfx = 80; /* the Volume menu's Default */
    o->msg = 1; o->bar = 1;
    memcpy(o->pad, DefaultConfiguration[0], sizeof o->pad);
}

static void opts_pack(const opts_t *o, unsigned char *b)
{
    int i;
    unsigned c;
    memset(b, 0, OPT_SIZE);
    memcpy(b, "D64O", 4);
    b[4] = OPT_VERSION; b[5] = OPT_FIELDS;
    b[6] = (unsigned char)o->bright; b[7] = (unsigned char)o->mus; b[8] = (unsigned char)o->sfx;
    b[9] = (unsigned char)o->sens; b[10] = (unsigned char)(signed char)o->dx; b[11] = (unsigned char)(signed char)o->dy;
    b[12] = (unsigned char)o->msg; b[13] = (unsigned char)o->bar; b[14] = (unsigned char)o->cfg;
    for (i = 0; i < 13; i++)
        b[15 + i] = (unsigned char)(o->pad[i] ? __builtin_ctz((unsigned)o->pad[i]) : 0xff);
    c = crc32_of(b, 28);
    b[28] = c; b[29] = c >> 8; b[30] = c >> 16; b[31] = c >> 24;
}

/* 1 = a good file, values clamped into o; 0 = o is the defaults (why says what was wrong) */
static int opts_unpack(const unsigned char *b, long n, opts_t *o, const char **why)
{
    int i, k, bad = 0;
    unsigned used = 0;
    opts_defaults(o);
    if (n != OPT_SIZE) { *why = "not 32 bytes"; return 0; }
    if (memcmp(b, "D64O", 4) != 0) { *why = "not a settings file"; return 0; }
    if (b[4] != OPT_VERSION || b[5] != OPT_FIELDS) { *why = "another version"; return 0; }
    if (crc32_of(b, 28) != ((unsigned)b[28] | (unsigned)b[29] << 8 | (unsigned)b[30] << 16 | (unsigned)b[31] << 24)) {
        *why = "damaged (CRC)";
        return 0;
    }
    o->bright = clampi(b[6], 0, 100); o->mus = clampi(b[7], 0, 100); o->sfx = clampi(b[8], 0, 100);
    o->sens = clampi(b[9], 0, 100);
    o->dx = clampi((signed char)b[10], -16, 24); o->dy = clampi((signed char)b[11], -20, 12);
    o->msg = b[12] != 0; o->bar = b[13] != 0; o->cfg = clampi(b[14], 0, 4);
    for (i = 0; i < 13; i++) {
        k = b[15 + i];
        if (!pad_bit_ok(k) || (used & (1u << k))) { bad = 1; break; }
        used |= 1u << k;
        o->pad[i] = (int)(1u << k);
    }
    if (bad) /* a button the menu can't set: that Default's layout */
        memcpy(o->pad, DefaultConfiguration[o->cfg], sizeof o->pad);
    return 1;
}

static void opts_write(const opts_t *o)
{
    unsigned char b[OPT_SIZE];
    char why[96];
    opts_pack(o, b);
    if (miyoo_sleepsave_write_file(sPath, b, OPT_SIZE, why, sizeof why)) {
        sSaved = *o;
        printf("[options] saved: brightness %d, music %d, sound %d, sensitivity %d, display %d,%d, messages %d, "
               "status bar %d, pad %d\n", o->bright, o->mus, o->sfx, o->sens, o->dx, o->dy, o->msg, o->bar, o->cfg + 1);
    } else {
        fprintf(stderr, "[options] %s not written (%s)\n", sPath, why);
    }
}

static void opts_atexit(void)
{
    opts_t cur;
    if (!sOn || demoplayback)
        return;
    opts_get(&cur);
    if (memcmp(&cur, &sSaved, sizeof cur) != 0)
        opts_write(&cur);
}

/* D_DoomMain (PORT), before I_Init */
void hh_d64_settings_load(void)
{
    const char *e = getenv("D64_SETTINGS");
    unsigned char b[OPT_SIZE + 1];
    const char *why = "missing";
    long n = 0;
    opts_t o;
    FILE *f;
    if (e != NULL && e[0] == '0')
        return;
    sOn = 1;
    opts_defaults(&o);
    snprintf(sPath, sizeof sPath, "%s/options.sav", hh_plat_save_dir());
    miyoo_sleepsave_tmp_fallback(sPath, OPT_SIZE); /* a rename the power-off cut in two */
    f = fopen(sPath, "rb");
    if (f != NULL) {
        n = (long)fread(b, 1, sizeof b, f);
        fclose(f);
    }
    if (f != NULL && opts_unpack(b, n, &o, &why))
        printf("[options] %s: brightness %d, music %d, sound %d, sensitivity %d, display %d,%d, messages %d, "
               "status bar %d, pad %d\n", sPath, o.bright, o.mus, o.sfx, o.sens, o.dx, o.dy, o.msg, o.bar, o.cfg + 1);
    else
        printf("[options] %s %s: the defaults (brightness %d)\n", sPath, why, o.bright);
    opts_set(&o);
    sSaved = o; /* nothing to write until a value changes */
    atexit(opts_atexit);
}

/* each controller poll (hh_input.c), the game thread */
void hh_d64_settings_tick(void)
{
    opts_t cur;
    if (!sOn)
        return;
    if (sReapply) { /* after a state load: the file's values, not the state's */
        sReapply = 0;
        opts_set(&sSaved);
        if (sHavePending)
            opts_set(&sPending);
        S_SetMusicVolume(MusVolume);
        S_SetSoundVolume(SfxVolume);
        I_MoveDisplay(Display_X, Display_Y);
        P_RefreshBrightness();
    }
    if (demoplayback)
        return;
    opts_get(&cur);
    if (memcmp(&cur, &sSaved, sizeof cur) == 0) {
        sHavePending = 0;
        return;
    }
    if (!sHavePending || memcmp(&cur, &sPending, sizeof cur) != 0) {
        sPending = cur;
        sHavePending = 1;
        sPendingVi = hh_vicount;
        return;
    }
    if (hh_vicount - sPendingVi >= 30) { /* half a second unchanged */
        sHavePending = 0;
        opts_write(&cur);
    }
}

/* hh_os_state_loaded: the state brought its own copies back */
void hh_d64_settings_state_loaded(void)
{
    if (sOn)
        sReapply = 1;
}
