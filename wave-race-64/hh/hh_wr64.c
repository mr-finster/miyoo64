/* hh_wr64.c: what the shared runtime asks of the game (Wave Race 64): no static texture region (every texture is in N64
 * RAM), the stage number for the log lines, test switches, and the Controller Pak.
 *
 * The Controller Pak: the game's own file system code (libultra pfs, recompiled) runs on a 32 KB image kept in
 * <save dir>/controller_pak.mpk (the format the emulators use: 1024 pages of 32 bytes, as the pak's RAM). Only the
 * page transfer and the pak's status are replaced (__osContRamRead/__osContRamWrite/__osPfsGetStatus, hh_recomp.c).
 * A new file is a freshly formatted pak. The image is written whole (.tmp, fsync, rename, the folder synced) once the
 * game has written no page for half a second, and at exit: a pfs call writes several pages, and a power cut keeps
 * either the old pak or the new one. The image is outside the save states (a state load does not take the pak back,
 * nor does an N64's). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "hh_xram.h"
#include "savestate.h"
#include "handheld_menu.h" /* handheld_menu_notify */

const char *hh_plat_save_dir(void);

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

/* the "stage" in PERF/STALL/HITCH lines (the BK port's map): none yet */
int32_t hh_bk_map(void) { return 0; }
void hh_heap_check(void) {}

/* a test switch read once per name (cached by the literal's address) */
int hh_dbg_env(const char *name)
{
    static const char *names[16];
    static signed char vals[16];
    int i;
    for (i = 0; i < 16 && names[i]; i++)
        if (names[i] == name) return vals[i];
    {
        const char *e = getenv(name);
        int v = e && e[0] && e[0] != '0';
        if (i < 16) { names[i] = name; vals[i] = (signed char)v; }
        return v;
    }
}

/* ---- the Controller Pak ------------------------------------------------------------------------------------- */
#define PAK_SIZE 0x8000
#define PAK_PAGES (PAK_SIZE / 32)
#define PFS_ERR_NOPACK 1
#define PAK_IDLE_VIS 30 /* retraces with no page written before the image goes to the card */

static uint8_t sPak[PAK_SIZE] SAVESTATE_EXCLUDE;
static char sPakPath[600] SAVESTATE_EXCLUDE;
static int sPakOpen SAVESTATE_EXCLUDE, sPakDirty SAVESTATE_EXCLUDE;
static unsigned sPakLastWrite SAVESTATE_EXCLUDE;
static unsigned sPakWait SAVESTATE_EXCLUDE = PAK_IDLE_VIS; /* longer after a write that failed: a full card is not tried every retrace */
static int sPakKeep SAVESTATE_EXCLUDE; /* why the file could not be read at the start: nothing replaces it this session; 0: it was */
int hh_cont_pak_present = 1; /* hh_hw.c: the pad reports a pak inserted */
extern unsigned int hh_vicount;

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }

/* A pak as it comes formatted: the label page, the ID block four times (checksum over its first 28 bytes as
 * big-endian halfwords, and the sum of their complements), the inode page and its mirror with pages 5-127 free (3)
 * and the low byte of their byte sum in entry 0, an empty directory. One bank of 128 pages of 256 bytes. */
static void pak_format(uint8_t *p)
{
    uint8_t id[32];
    unsigned i, sum = 0, isum = 0;
    memset(p, 0, PAK_SIZE);
    p[0] = 0x81;
    for (i = 1; i < 32; i++)
        p[i] = (uint8_t)i;
    memset(id, 0, sizeof id);
    memset(id, 0xFF, 4);                 /* repaired */
    put16(id + 4, 0x051A); put16(id + 6, 0x5F13); /* random */
    put16(id + 24, 0x0001);              /* deviceid: bit 0 set */
    id[26] = 1;                          /* banks */
    id[27] = 0;                          /* version */
    for (i = 0; i < 28; i += 2) {
        unsigned d = (unsigned)id[i] << 8 | id[i + 1];
        sum = (sum + d) & 0xFFFF;
        isum = (isum + (~d & 0xFFFF)) & 0xFFFF;
    }
    put16(id + 28, sum);
    put16(id + 30, isum);
    memcpy(p + 0x20, id, 32);
    memcpy(p + 0x60, id, 32);
    memcpy(p + 0x80, id, 32);
    memcpy(p + 0xC0, id, 32);
    {
        uint8_t inode[256];
        unsigned s = 0;
        memset(inode, 0, sizeof inode);
        for (i = 5; i < 128; i++) {
            inode[2 * i + 1] = 3;
            s += 3;
        }
        inode[1] = (uint8_t)s;
        memcpy(p + 0x100, inode, 256);
        memcpy(p + 0x200, inode, 256);
    }
}

/* the whole image, safely: <path>.tmp written and synced, renamed over the file, the folder synced */
static int pak_write_file(void)
{
    char tmp[640], dir[600], *slash;
    int fd;
    ssize_t n;
    snprintf(tmp, sizeof tmp, "%s.tmp", sPakPath);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return 0;
    n = write(fd, sPak, PAK_SIZE);
    if (n != PAK_SIZE || fsync(fd) != 0) {
        const int e = n >= 0 && n != PAK_SIZE ? ENOSPC : errno; /* a short write sets none */
        close(fd);
        unlink(tmp);
        errno = e;
        return 0;
    }
    close(fd);
    if (rename(tmp, sPakPath) != 0) {
        unlink(tmp);
        return 0;
    }
    snprintf(dir, sizeof dir, "%s", sPakPath);
    slash = strrchr(dir, '/');
    if (slash) {
        *slash = 0;
        fd = open(dir, O_RDONLY);
        if (fd >= 0) { fsync(fd); close(fd); }
    }
    return 1;
}

static void pak_flush(void)
{
    if (!sPakDirty)
        return;
    if (sPakKeep) {
        sPakDirty = 0;
        fprintf(stderr, "[pak] not saving %s: it could not be read at the start (%s); kept as it is\n", sPakPath, strerror(sPakKeep));
        handheld_menu_notify("GAME SAVE FAILED");
        return;
    }
    if (pak_write_file()) {
        sPakDirty = 0;
        sPakWait = PAK_IDLE_VIS;
        printf("[pak] %s written\n", sPakPath);
    } else {
        fprintf(stderr, "[pak] %s not written (%s); the previous pak is kept\n", sPakPath, strerror(errno));
        sPakLastWrite = hh_vicount;
        sPakWait = 600;
        handheld_menu_notify("GAME SAVE FAILED");
    }
    fflush(stdout);
}

static void pak_open(void)
{
    FILE *f;
    size_t n = 0;
    if (sPakOpen)
        return;
    sPakOpen = 1;
    snprintf(sPakPath, sizeof sPakPath, "%s/controller_pak.mpk", hh_plat_save_dir());
    {   /* a rename the power-off cut in two: a whole .tmp and no pak file */
        char tmp[640];
        FILE *t;
        snprintf(tmp, sizeof tmp, "%s.tmp", sPakPath);
        if (access(sPakPath, F_OK) != 0 && (t = fopen(tmp, "rb")) != NULL) {
            long sz;
            fseek(t, 0, SEEK_END);
            sz = ftell(t);
            fclose(t);
            if (sz == PAK_SIZE)
                rename(tmp, sPakPath);
        }
    }
    errno = 0;
    f = fopen(sPakPath, "rb");
    if (f) {
        n = fread(sPak, 1, PAK_SIZE, f);
        if (ferror(f))
            sPakKeep = errno ? errno : EIO;
        fclose(f);
    } else if (errno != ENOENT) {
        sPakKeep = errno ? errno : EIO;
    }
    if (sPakKeep) { /* there, but the card would not read it: not a new pak, whose first save would replace it */
        pak_format(sPak);
        fprintf(stderr, "[pak] %s cannot be read (%s): kept as it is, no game save replaces it this session\n", sPakPath, strerror(sPakKeep));
    } else if (n == 0) {
        pak_format(sPak);
        sPakDirty = 1;
        printf("[pak] %s: a new Controller Pak, formatted\n", sPakPath);
        pak_flush();
    } else {
        if (n < PAK_SIZE)
            memset(sPak + n, 0, PAK_SIZE - n); /* a short file (cut, or an emulator's): zeros after */
        printf("[pak] %s (%d bytes)\n", sPakPath, (int)n);
    }
    atexit(pak_flush);
}

uint32_t hh_pak_sp; /* hh_recomp.c: the caller's sp at the page transfer (WR64_PAKLOG) */
static int pak_log(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("PAKLOG")); on = e && e[0] == '1'; }
    if (on) { /* WR64_PAKDUMP=<n>:<file> (tests): the N64 RAM, N64 order, at the n'th page transfer */
        static long op, at = -2; static const char *f;
        if (at == -2) { const char *e = getenv(HH_ENV("PAKDUMP")); at = e && strchr(e, ':') ? atol(e) : -1; f = e ? strchr(e, ':') + 1 : NULL; }
        printf("[pak] op %ld sp %08X\n", op, (unsigned)hh_pak_sp);
        if (op++ == at) {
            FILE *o = fopen(f, "wb");
            uint32_t a;
            for (a = 0; o && a < 0x800000; a++) fputc(hh_rd8(0x80000000u + a), o);
            if (o) fclose(o);
        }
    }
    return on;
}

int32_t hh_pak_status(uint32_t channel)
{
    if (pak_log())
        printf("[pak] status ch %u vi %u\n", (unsigned)channel, hh_vicount);
    if (channel != 0)
        return PFS_ERR_NOPACK;
    pak_open();
    return 0;
}

int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf)
{
    if (pak_log())
        printf("[pak] read ch %u page %03X vi %u\n", (unsigned)channel, (unsigned)page, hh_vicount);
    if (channel != 0)
        return PFS_ERR_NOPACK;
    pak_open();
    if (page < PAK_PAGES)
        hh_xram_put(buf, sPak + page * 32, 32);
    else {
        static const uint8_t zero[32];
        hh_xram_put(buf, zero, 32); /* past bank 0 (a bigger pak's banks, the bank register): nothing */
    }
    return 0;
}

int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf)
{
    uint8_t b[32];
    if (pak_log())
        printf("[pak] write ch %u page %03X vi %u\n", (unsigned)channel, (unsigned)page, hh_vicount);
    if (channel != 0)
        return PFS_ERR_NOPACK;
    pak_open();
    if (page >= PAK_PAGES)
        return 0;
    hh_xram_get(b, buf, 32);
    if (getenv(HH_ENV("PAKLOG")) && memcmp(sPak + page * 32, b, 32) != 0) { /* WR64_PAKLOG=1: what a write changes */
        int i;
        printf("[pak]   page %03X was", (unsigned)page);
        for (i = 0; i < 32; i++) printf(" %02X", sPak[page * 32 + i]);
        printf("\n[pak]   page %03X now", (unsigned)page);
        for (i = 0; i < 32; i++) printf(" %02X", b[i]);
        printf("\n");
    }
    if (memcmp(sPak + page * 32, b, 32) != 0) {
        memcpy(sPak + page * 32, b, 32);
        sPakDirty = 1;
    }
    sPakLastWrite = hh_vicount;
    return 0;
}

static void rate_vi(unsigned vicount);
/* every retrace (hh_hw.c): the image to the card once the writes have stopped */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    static const char *poke SAVESTATE_EXCLUDE = (const char *)-1;
    if (poke == (const char *)-1)
        poke = getenv(HH_ENV("POKE")); /* WR64_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
    while (poke != NULL && *poke) {
        char *end;
        unsigned long v = strtoul(poke, &end, 10);
        uint32_t a, bits;
        if (*end != ':' || v > vicount)
            break;
        a = (uint32_t)strtoul(end + 1, &end, 16);
        {
            const char op = *end;
            bits = op == '|' || op == '=' ? (uint32_t)strtoul(end + 1, &end, 16) : 0;
            hh_wr32(a, op == '=' ? bits : hh_rd32(a) | bits);
            printf("poke vi %u: %08X %c= %08X\n", vicount, (unsigned)a, op == '=' ? ' ' : '|', (unsigned)bits);
        }
        poke = *end == ',' ? end + 1 : NULL;
    }
    if (nw < 0) { /* WR64_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
        const char *e = getenv(HH_ENV("WATCH"));
        nw = 0;
        while (e && *e && nw < 8) {
            char *end;
            wa[nw++] = (uint32_t)strtoul(e, &end, 16);
            e = *end == ',' ? end + 1 : end;
            if (end == e && *e != 0) break;
        }
    }
    if (nw > 0) {
        int i;
        printf("watch vi %u:", vicount);
        for (i = 0; i < nw; i++)
            printf(" %08X", (unsigned)hh_rd32(wa[i]));
        printf("\n");
    }
    {
        /* WR64_RAMDUMP=<vi>:<file>,...: the 8 MB of N64 RAM in the N64's byte order at that retrace (tests) */
        static const char *md SAVESTATE_EXCLUDE = (const char *)-1;
        if (md == (const char *)-1)
            md = getenv(HH_ENV("RAMDUMP"));
        while (md != NULL && *md) {
            char *end, path[256];
            unsigned long v = strtoul(md, &end, 10);
            size_t n = 0;
            FILE *f;
            if (*end != ':' || v > vicount)
                break;
            md = end + 1;
            while (*md && *md != ',' && n + 1 < sizeof(path))
                path[n++] = *md++;
            path[n] = 0;
            if (*md == ',')
                md++;
            f = fopen(path, "wb");
            if (f != NULL) {
                static uint8_t buf[4096];
                uint32_t a;
                for (a = 0; a < HH_RDRAM_SIZE; a += sizeof(buf)) {
                    hh_xram_get(buf, HH_RDRAM + a, sizeof(buf));
                    fwrite(buf, 1, sizeof(buf), f);
                }
                fclose(f);
                printf("ramdump vi %u: %s\n", vicount, path);
            }
        }
    }
    if (sPakDirty && vicount - sPakLastWrite >= sPakWait)
        pak_flush();
    rate_vi(vicount);
}

/* The audio thread's retrace queue (osCreateMesgQueue at 0x80047560, hh_recomp.c): 8 deep instead of 1.
 * WR64_AUTICKS=1: the N64's (tests). */
uint32_t wr64_audio_queue = 0x80153E48u;
int wr64_audio_ticks(void)
{
    static int n SAVESTATE_EXCLUDE;
    if (n == 0) { const char *e = getenv("WR64_AUTICKS"); n = e && atoi(e) >= 1 && atoi(e) <= 8 ? atoi(e) : 8; }
    return n;
}

/* ---- FRAME RATE 30 -------------------------------------------------------------------------------------------
 * The race runs at 20 frames a second: Main_Thread counts retraces (800D4390), posts the next frame's message when
 * 800D4398 of them have passed since the last (800D4394) and sets 800D4398 back to gVIsPerFrame (800D439C: 3 in a
 * race, 2 in the menus, which are 30 already). A frame's step is fixed, so the game is left alone and pictures are
 * drawn between its frames (wr64_interp.h): three to two frames, two retraces apart, at 2/3, 1 1/3 and 2 frames.
 *   frame A: drawn once, at 2/3 of the way from the frame before it
 *   frame B: drawn twice, at 1/3 and at its own place
 * and the frames are posted 2 and 4 retraces apart (6 to two frames, as 3 and 3), A's 2 retraces before its only
 * picture is due, B's 2 before its first. The picture goes to the panel at its due time (gfx_sdl12.c). When B comes
 * too late for its first picture that one is left out; the game's speed never depends on it. */
#define VI_COUNT 0x800D4390u
#define VI_POSTED 0x800D4394u
#define VI_WAIT 0x800D4398u
#define VI_PER_FRAME 0x800D439Cu
#define FRAME_QUEUE_N (0x80153E60u + 8) /* the frame message queue's validCount */

int wr64_fps30 SAVESTATE_EXCLUDE = -1; /* the FRAME RATE row */
int wr64_draw_record SAVESTATE_EXCLUDE;
int wr64_draw_idx SAVESTATE_EXCLUDE;   /* the picture in hand: 0 the game's own rate, 1 A's, 2 and 3 B's */
unsigned wr64_n_mid SAVESTATE_EXCLUDE, wr64_n_skip SAVESTATE_EXCLUDE, wr64_n_late SAVESTATE_EXCLUDE;
static int sPhase = 2;                 /* the frame last posted: 0 A, 1 B, 2 a plain one */
static uint64_t sSlot SAVESTATE_EXCLUDE;
static uint32_t sDrawUs SAVESTATE_EXCLUDE; /* a draw's usual time */
uint64_t hh_vi_host_ns(unsigned v);
uint64_t hh_host_ns(void);

/* MENU > FRAME RATE: 30 (the default) or 20, the N64's; kept in <data>/framerate.cfg. WR64_FPS30=0/1 (tests) goes before it. */
static void rate_path(char *b, size_t n) { const char *d = getenv(HH_ENV("DATA")); snprintf(b, n, "%s/framerate.cfg", d && d[0] ? d : "."); }
static void wr64_rate_load(void)
{
    const char *e = getenv(HH_ENV("FPS30"));
    char p[512];
    FILE *f;
    int v = 30;
    if (e && e[0]) { wr64_fps30 = e[0] != '0'; return; }
    rate_path(p, sizeof p);
    f = fopen(p, "r");
    if (f) { if (fscanf(f, "%d", &v) != 1) v = 30; fclose(f); }
    wr64_fps30 = v != 20;
}
int wr64_rate_get(void) { if (wr64_fps30 < 0) wr64_rate_load(); return wr64_fps30 ? 30 : 20; }
void wr64_rate_set(int fps)
{
    char p[512];
    FILE *f;
    wr64_fps30 = fps != 20;
    rate_path(p, sizeof p);
    f = fopen(p, "w");
    if (f) { fprintf(f, "%d\n", wr64_fps30 ? 30 : 20); fclose(f); }
}
int wr64_fps30_on(void)
{
    if (wr64_fps30 < 0) wr64_rate_load();
    { /* WR64_FPS30FROM=<read> (tests): 20 before it, so that a run at 30 comes to the race as one at 20 does (the
       * title's camera cuts on the music, and a frame of 2 or 4 retraces takes the cue in another frame) */
        static int from SAVESTATE_EXCLUDE = -1;
        extern unsigned int hh_pollcount;
        if (from < 0) { const char *e = getenv(HH_ENV("FPS30FROM")); from = e ? atoi(e) : 0; }
        if ((int)hh_pollcount < from) return 0;
    }
    return wr64_fps30 && hh_rd32(VI_PER_FRAME) == 3;
}

/* The last frames posted: the retrace, and what each is: 0 A, 1 B, 2 a plain frame of the even 20 (3 and 3 retraces) */
typedef struct { unsigned vi; int kind; } Post;
static Post sPosted[4];
static unsigned sPostN;
static Post sTask SAVESTATE_EXCLUDE;   /* the one being drawn */
/* 30 or, while it cannot be held, an even 20. The TEST2 fault (device log, 2026-12-23): the usual time of a draw was only
 * measured when an in-between picture was drawn, so one slow first draw (a race's textures) left out every later one, and
 * the frames went on 2 and 4 retraces apart: 33 and 67 ms in turn. Now every draw is measured, and when an in-between
 * picture cannot be in time the frames are posted 3 and 3 apart until it can. */
static int sHold SAVESTATE_EXCLUDE;       /* even 20 for this many frames more, at least; 0: 30 */
static int sHoldNext SAVESTATE_EXCLUDE;   /* the next hold's length: doubled each time 30 fails soon after a return */
static int sGood SAVESTATE_EXCLUDE, sBad SAVESTATE_EXCLUDE;
static uint32_t sDrawDev SAVESTATE_EXCLUDE, sLagUs SAVESTATE_EXCLUDE; /* its spread; from a frame's retrace to its draw */
static uint64_t sStart SAVESTATE_EXCLUDE;
static int sK20 SAVESTATE_EXCLUDE = 2, sK20Ok SAVESTATE_EXCLUDE; /* a plain frame's picture: this many retraces after its post */
unsigned wr64_n_plain SAVESTATE_EXCLUDE, wr64_n_fall SAVESTATE_EXCLUDE;
static int hold_on(void) { return sHold > 0; }
static void fall_back(void)
{
    if (sHold > 0) return;
    if (sHoldNext < 20 || sGood > 200) sHoldNext = 20; /* a second; again within ten: two, four, ... 16 */
    sHold = sHoldNext;
    if (sHoldNext < 320) sHoldNext *= 2;
    sGood = sBad = 0;
    wr64_n_fall++;
}
/* would 30 hold now? all three pictures of two frames in time, with some to spare. When only their sum fits, the pictures
 * go out one retrace later (sAhead): each may then take longer than its own 33 ms, as long as the others make up for it */
static int sAhead SAVESTATE_EXCLUDE, sEasy SAVESTATE_EXCLUDE;
/* A load is not slow drawing (the owner's logs of 2026-12-24: a course's 550 ms load, then a second at 20): more than 120 ms
 * between two pictures, and the next twelve -- their textures are new too -- do not count for or against 30. WR64_GRACE=0: as before */
static uint64_t sLastDone SAVESTATE_EXCLUDE;
static int sGrace SAVESTATE_EXCLUDE;
static void load_seen(uint64_t now)
{
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("GRACE")); on = !(e && e[0] == '0'); }
    if (!on || !sLastDone || now - sLastDone < 120000000u) return;
    sGrace = 12; sBad = 0; sHoldNext = 0;
    if (sHold > 10) sHold = 10; /* another scene: asked again soon */
}
static int can_hold(void)
{
    const uint32_t d = sDrawUs + sDrawDev;
    sEasy = 0;
    if (sLagUs + d <= 32000u && sLagUs + 2 * d <= 62000u && 2 * sLagUs + 3 * d <= 92000u) { sAhead = 0; return 1; }
    if (sLagUs + d <= 46000u && 2 * sLagUs + 3 * sDrawUs + 2 * sDrawDev <= 97000u) { sAhead = 1; return 1; }
    return 0;
}
/* a state load: the measured times stay (the same game), the hold ends */
void wr64_pace_reset(void) { sHold = sGood = sBad = 0; sStart = 0; }

static void rate_vi(unsigned vicount)
{
    static int held; /* VI_WAIT is ours: given back when the race or FRAME RATE 30 ends (part of a save state) */
    uint32_t wait;
    const int race = hh_rd32(VI_PER_FRAME) == 3, on = wr64_fps30_on();
    int next; /* the next frame's kind */
    if (!race || !(on || held)) {
        if (held) { held = 0; hh_wr32(VI_WAIT, hh_rd32(VI_PER_FRAME)); }
        if (!race) { sPostN = 0; return; }
        if (hh_rd32(VI_COUNT) + 1 - hh_rd32(VI_POSTED) >= hh_rd32(VI_WAIT)) { /* the game's own 20: its pictures' slots */
            sPosted[sPostN & 3].vi = vicount; sPosted[sPostN & 3].kind = 2; sPostN++;
        }
        return;
    }
    if (!on) { held = 0; hh_wr32(VI_WAIT, hh_rd32(VI_PER_FRAME)); return; }
    held = 1;
    if (sPhase == 0) { wait = 2; next = 1; }                         /* B follows A */
    else { next = hold_on() ? 2 : 0; wait = sPhase == 1 ? 4 : 3; }   /* a pair or a plain frame is over */
    if (hh_rd32(FRAME_QUEUE_N) != 0) wait = 1000; /* the last one is not taken yet: posted now it would be lost */
    hh_wr32(VI_WAIT, wait);
    if (hh_rd32(VI_COUNT) + 1 - hh_rd32(VI_POSTED) >= wait) {
        sPhase = next;
        sPosted[sPostN & 3].vi = vicount; sPosted[sPostN & 3].kind = next; sPostN++;
    }
}

/* the pictures of the list the game just sent: how many, and where each lies; 0 = the game's own rate */
static int sHalf SAVESTATE_EXCLUDE = -1;
int wr64_draws(float t[2])
{
    sTask.kind = -1;
    wr64_draw_record = 0;
    if (hh_rd32(VI_PER_FRAME) != 3 || sPostN == 0) return 0;
    { const unsigned back = hh_rd32(FRAME_QUEUE_N) != 0 ? 2 : 1; if (sPostN < back) return 0; sTask = sPosted[(sPostN - back) & 3]; }
    { /* WR64_HALF=1 (tests): every frame twice, half way and at its own place */
        if (sHalf < 0) { const char *e = getenv(HH_ENV("HALF")); sHalf = e && e[0] == '1'; }
        if (sHalf && wr64_fps30_on()) { sTask.kind = 1; t[0] = 0.5f; t[1] = 1.0f; return 2; }
    }
    if (sHold > 0 && sTask.kind == 2 && --sHold == 0 && !can_hold()) sHold = 10; /* asked again in half a second */
    if (sTask.kind == 2) { wr64_n_plain++; wr64_draw_record = sHold == 0 && wr64_fps30_on(); return 0; } /* the last plain one: the next pair starts from it */
    if (sTask.kind == 0) { t[0] = 2.0f / 3.0f; return 1; }
    t[0] = 1.0f / 3.0f; t[1] = 1.0f;
    return 2;
}

/* hh_gfx.c: the waits for the screen to take the last picture. They fall inside a draw but are not drawing: a picture that is early
 * waits there for the one before it to go up, and counted as drawing it looked too slow for 30. The scaling itself stays in: the
 * next picture is drawn into the same memory. */
extern uint32_t hh_fence_us;
uint32_t gfx_blit_us __attribute__((weak));
static uint32_t sFence0 SAVESTATE_EXCLUDE;
/* before picture i of n (n 0: the game's own one): sets when it is due; 0 = leave it out */
int wr64_draw_start(int i, int n)
{
    static uint64_t post SAVESTATE_EXCLUDE;
    const uint64_t now = hh_host_ns();
    const uint32_t d = sDrawUs + sDrawDev;
    sSlot = 0;
    sStart = now;
    sFence0 = hh_fence_us;
    wr64_draw_idx = 0;
    if (sTask.kind < 0) return 1;
    post = hh_vi_host_ns(sTask.vi);
    if (i == 0) load_seen(now);
    if (i == 0 && post && now > post && !sGrace) { /* from the retrace to here */
        const uint32_t lag = now - post < 40000000u ? (uint32_t)((now - post) / 1000u) : 40000u;
        if (n == 0 || (sTask.kind == 1 && lag < 20000u)) sLagUs = (sLagUs * 7 + lag) / 8;
    }
    if (n == 0) { if (post) sSlot = hh_vi_host_ns(sTask.vi + (unsigned)sK20); return 1; }
    wr64_draw_idx = sTask.kind == 0 ? 1 : 2 + i;
    sSlot = post ? hh_vi_host_ns(sTask.vi + 2 + (unsigned)sAhead + 2 * (unsigned)i) : 0;
    if (sHalf > 0) { sSlot = 0; return 1; } /* never left out: the same pictures on any machine */
    if (sTask.kind == 1 && i == 0 && sSlot &&
        now + 2 * d * 1000ull > hh_vi_host_ns(sTask.vi + 4 + (unsigned)sAhead) + 6000000u) { /* the frame's own picture would come late */
        wr64_n_skip++;
        if (sGrace) sGrace--;
        else if (sAhead) fall_back(); else sAhead = 1; /* one retrace more first */
        sStart = 0;
        return 0;
    }
    if (!(sTask.kind == 1 && i == 1)) wr64_n_mid++;
    return 1;
}
/* after the picture is handed over: its time and whether it was in time */
void wr64_draw_done(void)
{
    const uint64_t now = hh_host_ns();
    uint32_t us, dv;
    int late;
    if (!sStart || sTask.kind < 0) return;
    us = (uint32_t)((now - sStart) / 1000u);
    { /* WR64_HELDOUT=0 (tests): the waits counted as drawing, as TEST3 */
        static int out SAVESTATE_EXCLUDE = -1;
        const uint32_t held = hh_fence_us - sFence0, blit = gfx_blit_us, idle = held > blit ? held - blit : 0;
        if (out < 0) { const char *e = getenv(HH_ENV("HELDOUT")); out = !(e && e[0] == '0'); }
        if (out) us = us > idle ? us - idle : 0;
    }
    sStart = 0;
    sLastDone = now;
    if (sGrace > 0) {
        sGrace--;
        if (sSlot && now > sSlot + 3000000u) wr64_n_late++;
        if (sDrawUs) return;
    }
    if (sDrawUs && us > 2 * sDrawUs + 8000u) us = 2 * sDrawUs + 8000u; /* one stall (textures, the card) is not the usual time */
    if (!sDrawUs) { if (us > 25000u) us = 25000u; sDrawUs = us; }
    dv = us > sDrawUs ? us - sDrawUs : sDrawUs - us;
    sDrawUs = (sDrawUs * 7 + us) / 8;
    sDrawDev = (sDrawDev * 7 + dv) / 8;
    late = sSlot && now > sSlot + 3000000u;
    if (late) wr64_n_late++;
    if (sTask.kind == 2) { /* the even 20: the slot that can be kept */
        const uint64_t two = hh_vi_host_ns(sTask.vi + 2);
        if (!two) return;
        if (now > two + 1000000u) { sK20 = 3; sK20Ok = 0; }
        else if (now + 4000000u < two) { if (sK20 == 3 && ++sK20Ok >= 40) sK20 = 2; }
        else sK20Ok = 0;
        return;
    }
    if (sGood < 100000) sGood++;
    if (late) { if ((sBad += 3) >= 9) { sBad = 0; if (sAhead) fall_back(); else sAhead = 1; } }
    else if (sBad > 0) sBad--;
    if (sAhead && sTask.kind == 1) sEasy = sLagUs + sDrawUs + 2 * sDrawDev < 27000u ? sEasy + 1 : 0;
    if (sEasy > 150) { sEasy = 0; sAhead = 0; }
}
uint64_t wr64_present_slot(void) { return sSlot; }
/* gfx_sdl12.c's present thread, after a flip: how long after the one before (30 fps: 33 ms, 20: 50) */
unsigned wr64_gap[5] SAVESTATE_EXCLUDE; /* up to 36 ms, up to 53, up to 70, longer; [4] the longest, us */
void wr64_shown_at(uint64_t now)
{
    static uint64_t was SAVESTATE_EXCLUDE;
    static int log SAVESTATE_EXCLUDE = -1;
    const unsigned us = (unsigned)((now - was) / 1000u);
    if (log < 0) log = getenv(HH_ENV("GAPLOG")) != NULL; /* WR64_GAPLOG=1 (tests): each one */
    if (log) { extern unsigned int hh_pollcount; printf("GAP %u %.1f\n", hh_pollcount, us / 1000.0); }
    if (was) { wr64_gap[us <= 36000 ? 0 : us <= 53000 ? 1 : us <= 70000 ? 2 : 3]++; if (us > wr64_gap[4]) wr64_gap[4] = us; }
    was = now;
}
void wr64_shown(void) { wr64_shown_at(hh_host_ns()); }

/* WR64_PILOT=<n> (tests): rider n's course (1-3, a rider the game drives) driven after by the player, for a whole race:
 * full throttle, steering for the point of that rider's track some way ahead. Reads the game's memory only. */
#include <math.h>
#define RIDER_FRONT(n) (0x80192D74u + 0x1718u * (unsigned)(n))
static float rdf(uint32_t a) { union { uint32_t u; float f; } v; v.u = hh_rd32(a); return v.f; }
int wr64_pilot_reset SAVESTATE_EXCLUDE;
void wr64_pilot(uint16_t *btn, int *sx, int *sy)
{
    static int who SAVESTATE_EXCLUDE = -2, n SAVESTATE_EXCLUDE, at SAVESTATE_EXCLUDE;
    static float tr[8192][2] SAVESTATE_EXCLUDE;
    static unsigned last SAVESTATE_EXCLUDE;
    extern unsigned int hh_pollcount;
    extern int wr64_pilot_reset;
    float x, z, hx, hz, dx, dz, cr, d;
    const char *ea = getenv(HH_ENV("PILOTAHEAD"));
    const float ahead = ea ? (float)atof(ea) : 400.0f;
    if (who == -2) { const char *e = getenv(HH_ENV("PILOT")); who = e ? atoi(e) : -1; }
    if (who < 1 || hh_rd32(0x800DA8A4u) != 0x28 || hh_rd32(0x800D7EF0u) == 0) { n = at = 0; return; } /* not in the warm-up */
    if (hh_pollcount == last) return;
    last = hh_pollcount;
    if (wr64_pilot_reset) { wr64_pilot_reset = 0; n = at = 0; } /* WR64_RAMLOAD: another race's track */
    { /* WR64_PILOTLOAD=<file>: the track from a file another race wrote (WR64_PILOTSAVE), for modes without other riders */
        const char *e = getenv(HH_ENV("PILOTLOAD"));
        FILE *f = e && n == 0 ? fopen(e, "r") : NULL;
        if (f) { while (n < 8192 && fscanf(f, "%f %f", &tr[n][0], &tr[n][1]) == 2) n++; fclose(f); }
        if (e) goto steer;
    }
    x = rdf(RIDER_FRONT(who)); z = rdf(RIDER_FRONT(who) + 8);
    if (n < 8192 && (n == 0 || (x - tr[n - 1][0]) * (x - tr[n - 1][0]) + (z - tr[n - 1][1]) * (z - tr[n - 1][1]) > 400.0f)) {
        const char *e = getenv(HH_ENV("PILOTSAVE"));
        FILE *f = e ? fopen(e, n ? "a" : "w") : NULL;
        if (f) { fprintf(f, "%.1f %.1f\n", x, z); fclose(f); }
        tr[n][0] = x; tr[n++][1] = z;
    }
steer:
    x = rdf(RIDER_FRONT(0)); z = rdf(RIDER_FRONT(0) + 8);
    hx = x - rdf(RIDER_FRONT(0) - 0x28); hz = z - rdf(RIDER_FRONT(0) - 0x20);
    {   /* the nearest point of the track not yet passed, then 400 along it */
        int k, best = at;
        float bd = 1e30f, len = 0;
        for (k = at; k < n && k < at + 60; k++) {
            dx = tr[k][0] - x; dz = tr[k][1] - z; d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = k; }
        }
        { /* circling round a point it cannot turn in to: the next ones */
            static int was SAVESTATE_EXCLUDE, still SAVESTATE_EXCLUDE;
            still = best <= was + 1 && best >= was - 1 ? still + 1 : 0;
            if (still == 0) was = best;
            if (still > 60 && best + 10 < n) { best += 8; still = 0; was = best; }
        }
        at = best;
        for (k = at; k + 1 < n && len < ahead; k++)
            len += sqrtf((tr[k + 1][0] - tr[k][0]) * (tr[k + 1][0] - tr[k][0]) + (tr[k + 1][1] - tr[k][1]) * (tr[k + 1][1] - tr[k][1]));
        dx = tr[k][0] - x; dz = tr[k][1] - z;
    }
    d = sqrtf((dx * dx + dz * dz) * (hx * hx + hz * hz));
    if (d < 1.0f) return;
    cr = (hx * dz - hz * dx) / d;                 /* sine of the angle to the point, right positive */
    if (hx * dx + hz * dz < 0) cr = cr < 0 ? -1.0f : 1.0f;
    *btn = 0x8000;
    *sx = (int)(cr * 160.0f);
    if (*sx > 80) *sx = 80;
    if (*sx < -80) *sx = -80;
    *sy = 0;
    if (getenv(HH_ENV("PILOTLOG")) && hh_pollcount % (unsigned)(atoi(getenv(HH_ENV("PILOTLOG"))) > 1 ? 1 : 100) == 0) printf("pilot read %u at %.0f %.0f point %d of %d stick %d\n", hh_pollcount, x, z, at, n, *sx);
}

/* a race's plain frames in a row (gfx_pc.c wr64_fb_*): counted once a graphics task */
static int sRun SAVESTATE_EXCLUDE;
void wr64_task_begin(void)
{
    const uint32_t st = hh_rd32(0x800DA8A4u);
    sRun = (st == 0x28 || st == 0x07) && hh_rd32(0x800DA89Cu) == 0 ? sRun + 1 : 0;
}
int wr64_race_run(void) { return sRun; }

/* after a state load (gfx_savestate_fixup): nothing of the run before it is drawn between */
void wr64_state_loaded(void) { extern void wr64_interp_forget(void), wr64_fb_forget(void);
#if defined(MIYOO)
    { extern void gfx_soft_state_loaded(void); gfx_soft_state_loaded(); }
#endif
    wr64_interp_forget(); wr64_fb_forget(); wr64_pace_reset(); sRun = 0; }
