/* hh_sfrush.c: what the shared runtime asks of the game (San Francisco Rush): no static texture region (every texture is in N64
 * RAM), the stage number for the log lines, test switches, and the Controller Pak.
 *
 * The Controller Pak: the game's own file system code (libultra pfs, recompiled) runs on a 32 KB image kept in
 * <save dir>/controller_pak.mpk (the format the emulators use: 1024 pages of 32 bytes, as the pak's RAM). Only the
 * page transfer and the pak's status are replaced (__osContRamRead/__osContRamWrite/__osPfsGetStatus, hh_recomp.c).
 * A new file is a freshly formatted pak. The image is written whole (.tmp, fsync, rename, the folder synced) once the
 * game has written no page for half a second, and at exit: a pfs call writes several pages, and a power cut keeps
 * either the old pak or the new one. The image is outside the save states (a state load does not take the pak back,
 * nor does an N64's). From the Quest 64 port. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "recomp.h"
#include "hh_xram.h"
#include "savestate.h"
#include "handheld_menu.h" /* handheld_menu_notify */

const char *hh_plat_save_dir(void);

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

/* the "stage" in PERF/STALL/HITCH lines: the track, 1 to 6 and 7 the hidden one, while a race runs; else 0 */
int32_t hh_bk_map(void) { return hh_rd32(0x800EA428u) == 3 ? hh_rd8(0x80100050u) + 1 : 0; }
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

uint32_t hh_pak_sp; /* hh_recomp.c: the caller's sp at the page transfer (SFRUSH_PAKLOG) */
static int pak_log(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("PAKLOG")); on = e && e[0] == '1'; }
    if (on) { /* SFRUSH_PAKDUMP=<n>:<file> (tests): the N64 RAM, N64 order, at the n'th page transfer */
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
    if (getenv(HH_ENV("PAKLOG")) && memcmp(sPak + page * 32, b, 32) != 0) { /* SFRUSH_PAKLOG=1: what a write changes */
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

/* every retrace (hh_hw.c): the image to the card once the writes have stopped */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    { /* a race being loaded (the mode becomes 7), or the next track of the attract mode */
        extern void gfx_textures_old(void);
        static uint32_t mode SAVESTATE_EXCLUDE, track SAVESTATE_EXCLUDE;
        const uint32_t m = hh_rd32(0x800EA428u), t = hh_rd8(0x80100050u);
        if ((m != mode && m == 7) || (m == 0 && t != track)) gfx_textures_old();
        mode = m;
        track = t;
    }
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    static const char *poke SAVESTATE_EXCLUDE = (const char *)-1;
    if (poke == (const char *)-1)
        poke = getenv(HH_ENV("POKE")); /* SFRUSH_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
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
    if (nw < 0) { /* SFRUSH_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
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
        /* SFRUSH_RAMDUMP=<vi>:<file>,...: the 8 MB of N64 RAM in the N64's byte order at that retrace (tests) */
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
}

/* SFRUSH_HOLD=<address>:<word>[@<address>:<word>],... (tests, all hex): these words of N64 RAM written again at every
 * retrace from SFRUSH_HOLD_FROM on, one with an @ only while that other word holds that value. */
void hh_test_hold(uint32_t vi)
{
    static struct { uint32_t a, v, ca, cv; } h[8];
    static int n = -1;
    static uint32_t from;
    if (n < 0) {
        const char *e = getenv("SFRUSH_HOLD"), *f = getenv("SFRUSH_HOLD_FROM");
        n = 0;
        from = f ? (uint32_t)strtoul(f, NULL, 10) : 0;
        while (e != NULL && *e && n < 8) {
            char *end;
            h[n].a = (uint32_t)strtoul(e, &end, 16);
            if (*end != ':') break;
            h[n].v = (uint32_t)strtoul(end + 1, &end, 16);
            if (*end == '@') {
                h[n].ca = (uint32_t)strtoul(end + 1, &end, 16);
                if (*end != ':') break;
                h[n].cv = (uint32_t)strtoul(end + 1, &end, 16);
            }
            n++;
            e = *end == ',' ? end + 1 : NULL;
        }
    }
    if (vi >= from)
        for (int i = 0; i < n; i++)
            if (h[i].ca == 0 || hh_rd32(h[i].ca) == h[i].cv) hh_wr32(h[i].a, h[i].v);
}
