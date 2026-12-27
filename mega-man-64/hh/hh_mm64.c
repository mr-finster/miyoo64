/* hh_mm64.c: what the shared runtime asks of the game (Mega Man 64): no static texture region (every texture is in
 * N64 RAM), the stage number for the log lines, test switches, the FlashRAM save, and the Controller Pak's page calls
 * (no pak is reported: the game's rumble and pak code find none).
 *
 * The FlashRAM: the game saves through libultra's flash calls (osFlashInit ... osFlashReadArray), replaced in
 * hh_recomp.c and served here from a 128 KB image kept in <save dir>/flashram.fla (the chip's bytes in order: 1024
 * pages of 128, sectors of 128 pages; erased bytes are 0xFF; a missing file is an erased chip). The image is written
 * whole (.tmp, fsync, rename, the folder synced) once the game has written nothing for half a second, and at exit: a
 * save writes several pages, and a power cut keeps either the old image or the new one. The image is outside the save
 * states (a state load does not take the save back, nor does an N64's).
 *
 * The Controller Pak: as Quest 64's file (<save dir>/controller_pak.mpk), kept for the shared runtime's page calls;
 * hh_cont_pak_present = 0, so the pad reports no pak and __osPfsGetStatus says so. */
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
#if defined(HH_BETWEEN)
#include "gfx/hh_between.h"
#endif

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
int hh_cont_pak_present = 0; /* hh_hw.c: the pad reports no pak (Mega Man 64 saves to its FlashRAM) */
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

/* a whole image, safely: <path>.tmp written and synced, renamed over the file, the folder synced */
static int image_write_file(const char *path, const uint8_t *data, size_t size)
{
    char tmp[640], dir[600], *slash;
    int fd;
    ssize_t n;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return 0;
    n = write(fd, data, size);
    if (n != (ssize_t)size || fsync(fd) != 0) {
        const int e = n >= 0 && n != (ssize_t)size ? ENOSPC : errno; /* a short write sets none */
        close(fd);
        unlink(tmp);
        errno = e;
        return 0;
    }
    close(fd);
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    snprintf(dir, sizeof dir, "%s", path);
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
    if (image_write_file(sPakPath, sPak, PAK_SIZE)) {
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

static int pak_log(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("PAKLOG")); on = e && e[0] == '1'; }
    return on;
}

int32_t hh_pak_status(uint32_t channel)
{
    if (pak_log())
        printf("[pak] status ch %u vi %u\n", (unsigned)channel, hh_vicount);
    if (channel != 0 || !hh_cont_pak_present)
        return PFS_ERR_NOPACK;
    pak_open();
    return 0;
}

int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf)
{
    if (pak_log())
        printf("[pak] read ch %u page %03X vi %u\n", (unsigned)channel, (unsigned)page, hh_vicount);
    if (channel != 0 || !hh_cont_pak_present)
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
    if (channel != 0 || !hh_cont_pak_present)
        return PFS_ERR_NOPACK;
    pak_open();
    if (page >= PAK_PAGES)
        return 0;
    hh_xram_get(b, buf, 32);
    if (memcmp(sPak + page * 32, b, 32) != 0) {
        memcpy(sPak + page * 32, b, 32);
        sPakDirty = 1;
    }
    sPakLastWrite = hh_vicount;
    return 0;
}


/* ---- the FlashRAM ---------------------------------------------------------------------------------------------- */
#define FLASH_SIZE 0x20000
#define FLASH_PAGE 128
#define FLASH_SECTOR (128 * FLASH_PAGE)
#define FLASH_IDLE_VIS 30 /* retraces with nothing written before the image goes to the card */

static uint8_t sFlash[FLASH_SIZE] SAVESTATE_EXCLUDE;
static uint8_t sFlashBuf[FLASH_PAGE] SAVESTATE_EXCLUDE; /* the chip's page buffer (osFlashWriteBuffer) */
static char sFlashPath[600] SAVESTATE_EXCLUDE;
static int sFlashOpen SAVESTATE_EXCLUDE, sFlashDirty SAVESTATE_EXCLUDE;
static unsigned sFlashLastWrite SAVESTATE_EXCLUDE;
static unsigned sFlashWait SAVESTATE_EXCLUDE = FLASH_IDLE_VIS; /* as the pak's */
static int sFlashKeep SAVESTATE_EXCLUDE;

static int flash_log(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv(HH_ENV("FLASHLOG")); on = e && e[0] == '1'; }
    return on;
}

static void flash_flush(void)
{
    if (!sFlashDirty)
        return;
    if (sFlashKeep) {
        sFlashDirty = 0;
        fprintf(stderr, "[flash] not saving %s: it could not be read at the start (%s); kept as it is\n", sFlashPath, strerror(sFlashKeep));
        handheld_menu_notify("GAME SAVE FAILED");
        return;
    }
    if (image_write_file(sFlashPath, sFlash, FLASH_SIZE)) {
        sFlashDirty = 0;
        sFlashWait = FLASH_IDLE_VIS;
        printf("[flash] %s written\n", sFlashPath);
    } else {
        fprintf(stderr, "[flash] %s not written (%s); the previous save is kept\n", sFlashPath, strerror(errno));
        sFlashLastWrite = hh_vicount;
        sFlashWait = 600;
        handheld_menu_notify("GAME SAVE FAILED");
    }
    fflush(stdout);
}

static void flash_open(void)
{
    FILE *f;
    size_t n = 0;
    if (sFlashOpen)
        return;
    sFlashOpen = 1;
    memset(sFlash, 0xFF, FLASH_SIZE);
    snprintf(sFlashPath, sizeof sFlashPath, "%s/flashram.fla", hh_plat_save_dir());
    {   /* a rename the power-off cut in two: a whole .tmp and no save file */
        char tmp[640];
        FILE *t;
        snprintf(tmp, sizeof tmp, "%s.tmp", sFlashPath);
        if (access(sFlashPath, F_OK) != 0 && (t = fopen(tmp, "rb")) != NULL) {
            long sz;
            fseek(t, 0, SEEK_END);
            sz = ftell(t);
            fclose(t);
            if (sz == FLASH_SIZE)
                rename(tmp, sFlashPath);
        }
    }
    errno = 0;
    f = fopen(sFlashPath, "rb");
    if (f) {
        n = fread(sFlash, 1, FLASH_SIZE, f);
        if (ferror(f))
            sFlashKeep = errno ? errno : EIO;
        fclose(f);
        printf("[flash] %s (%d bytes)\n", sFlashPath, (int)n);
    } else if (errno != ENOENT) {
        sFlashKeep = errno ? errno : EIO;
    }
    if (sFlashKeep) { /* there, but the card would not read it: not an erased chip, whose first save would replace it */
        memset(sFlash, 0xFF, FLASH_SIZE);
        fprintf(stderr, "[flash] %s cannot be read (%s): kept as it is, no game save replaces it this session\n", sFlashPath, strerror(sFlashKeep));
    } else if (!f) {
        printf("[flash] %s: none yet (an erased chip)\n", sFlashPath);
    }
    atexit(flash_flush);
}

static void flash_written(void)
{
    sFlashDirty = 1;
    sFlashLastWrite = hh_vicount;
}

void hh_flash_erase(int32_t page) /* page < 0: the whole chip */
{
    flash_open();
    if (flash_log())
        printf("[flash] erase %s %d vi %u\n", page < 0 ? "all" : "sector of page", (int)page, hh_vicount);
    if (page < 0)
        memset(sFlash, 0xFF, FLASH_SIZE);
    else if ((uint32_t)page * FLASH_PAGE < FLASH_SIZE)
        memset(sFlash + ((uint32_t)page * FLASH_PAGE & ~(uint32_t)(FLASH_SECTOR - 1)), 0xFF, FLASH_SECTOR);
    flash_written();
}

void hh_flash_write_buffer(uint32_t dram)
{
    flash_open();
    hh_xram_get(sFlashBuf, dram, FLASH_PAGE);
}

void hh_flash_write_page(uint32_t page)
{
    flash_open();
    if (flash_log())
        printf("[flash] write page %u vi %u\n", (unsigned)page, hh_vicount);
    if (page * FLASH_PAGE < FLASH_SIZE && memcmp(sFlash + page * FLASH_PAGE, sFlashBuf, FLASH_PAGE) != 0) {
        memcpy(sFlash + page * FLASH_PAGE, sFlashBuf, FLASH_PAGE);
        flash_written();
    }
}

void hh_flash_read(uint32_t page, uint32_t dram, uint32_t pages)
{
    uint32_t off = page * FLASH_PAGE, n = pages * FLASH_PAGE;
    flash_open();
    if (flash_log())
        printf("[flash] read page %u x%u vi %u\n", (unsigned)page, (unsigned)pages, hh_vicount);
    if (off >= FLASH_SIZE)
        return;
    if (n > FLASH_SIZE - off)
        n = FLASH_SIZE - off;
    hh_xram_put(dram, sFlash + off, n);
}

/* every retrace (hh_hw.c): the images to the card once the writes have stopped */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    static const char *poke SAVESTATE_EXCLUDE = (const char *)-1;
    if (poke == (const char *)-1)
        poke = getenv(HH_ENV("POKE")); /* MM64_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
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
    { /* MM64_POKE_WHEN=<hex addr>=<hex word>[,<hex addr>=<hex word>]:<hex addr>=<hex word> (tests): the write once, at
       * the first retrace both conditions hold (as the N64 reference's poke plugin gates its pokes, so a warp lands at
       * the same game moment in both) */
        static const char *pw SAVESTATE_EXCLUDE = (const char *)-1;
        if (pw == (const char *)-1)
            pw = getenv(HH_ENV("POKE_WHEN"));
        if (pw != NULL) {
            const char *p = pw;
            int ok = 1;
            char *end;
            while (*p && *p != ':') {
                const uint32_t a = (uint32_t)strtoul(p, &end, 16);
                const uint32_t v = *end == '=' ? (uint32_t)strtoul(end + 1, &end, 16) : 0;
                if (hh_rd32(a) != v) ok = 0;
                p = *end == ',' ? end + 1 : end;
                if (*p != ':' && *p != 0 && p == end && *end != ',') break;
            }
            if (ok && *p == ':') {
                const uint32_t a = (uint32_t)strtoul(p + 1, &end, 16);
                const uint32_t v = *end == '=' ? (uint32_t)strtoul(end + 1, &end, 16) : 0;
                hh_wr32(a, v);
                printf("poke when, vi %u: %08X = %08X\n", vicount, (unsigned)a, (unsigned)v);
                pw = NULL;
            }
        }
    }
    { /* MM64_CHEAT=<hex addr><w|h|b><hex value>,... (tests): written every retrace, as a GameShark code is (h: a
       * halfword, b: a byte, w: a word) -- e.g. 80204A1Eh0050, the health the code list keeps full */
        static const char *ch SAVESTATE_EXCLUDE = (const char *)-1;
        const char *p;
        if (ch == (const char *)-1)
            ch = getenv(HH_ENV("CHEAT"));
        for (p = ch; p != NULL && *p;) {
            char *end;
            const uint32_t a = (uint32_t)strtoul(p, &end, 16);
            const char op = *end;
            const uint32_t val = (uint32_t)strtoul(end + 1, &end, 16);
            if (op == 'h') hh_wr16(a, (uint16_t)val);
            else if (op == 'b') hh_wr8(a, (uint8_t)val);
            else if (op == 'w') hh_wr32(a, val);
            else break;
            p = *end == ',' ? end + 1 : NULL;
        }
    }
    if (nw < 0) { /* MM64_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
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
    if (sPakDirty && vicount - sPakLastWrite >= sPakWait)
        pak_flush();
    if (sFlashDirty && vicount - sFlashLastWrite >= sFlashWait)
        flash_flush();
}

/* ---- hooks in the recompiled code (tools/mm64recomp/mm64_us_hle.txt) ------------------------------------------ */
#include "recomp.h"
void hhSpinWait(void), hhSpinWaitHold(void);
/* nusys's idle thread, after starting the game's main thread: "while (nuIdleFunc == NULL) ;" as a branch to itself on
 * a register loaded once. With no idle function it spins for good, the lowest thread, while the interrupts run the
 * rest; here it waits for the next event, for good (the other threads and the kernel run). */
void hh_mm64_hook_idle(uint8_t *rdram, recomp_context *ctx)
{
    (void)rdram;
    if (ctx->r2 == 0)
        for (;;)
            hhSpinWait();
}
/* nusys's nuGfxTaskAllEndWait (0x80092EB0): "while (nuGfxTaskSpool) ;" re-reads the count each turn. On the N64 the
 * RSP and RDP interrupts let the graphics thread in to count the frame's tasks done; here no game thread is preempted, so
 * the waiter sleeps to the next event while the count is not zero, the threads below it held off as on the N64 (hh_os.c
 * hhSpinWaitHold: the waiter is the loader thread, above the main thread that queues frames), then reads it again.
 * TEST1 on the device (paced) stayed black: a wait at the start spun for good. */
void hh_mm64_hook_gfxwait(uint8_t *rdram, recomp_context *ctx)
{
    static int spin SAVESTATE_EXCLUDE = -1; /* MM64_TEST_GFXSPIN=1 (tests of the hang watch): TEST1's spin */
    (void)rdram;
    if (spin < 0)
        spin = getenv(HH_ENV("TEST_GFXSPIN")) != NULL;
    if (ctx->r2 != 0 && !spin)
        hhSpinWaitHold();
}

#if defined(HH_BETWEEN)
/* ---- the picture halfway between two frames (gfx/hh_between.h) ------------------------------------------------- */
/* hh_gfx.c: one before this frame's own? Where the game made the frame two retraces after the last. since: how long ago the
 * retrace it was begun at is, < 0: unpaced (tests) */
int hh_between_due(long *since_us, long *period_us)
{
    extern int hh_vi_black_game;
    extern uint64_t hh_vi_host_ns(unsigned v);
    extern unsigned long long hh_host_ns(void);
    static unsigned last SAVESTATE_EXCLUDE;
    const unsigned step = hh_vicount - last;
    uint64_t at, now;
    last = hh_vicount;
    if (step != 2 || hh_vi_black_game) return 0;
    *period_us = 33333; *since_us = -1;
    if ((at = hh_vi_host_ns(hh_vicount)) == 0) return 1;
    now = hh_host_ns();
    if (now < at || now - at > 30000000u) return 0;
    *since_us = (long)((now - at) / 1000u);
    return 1;
}
/* The camera (the world into its space) is in every matrix of the world. The game keeps it at 801D4760 as the PlayStation did:
 * nine numbers of 4.12, then its place, three words. */
#define VIEW 0x801D4760u
static const float *between_view(uint32_t addr, uint32_t *key)
{
    static float m[4][4] SAVESTATE_EXCLUDE;
    static uint32_t was[8] SAVESTATE_EXCLUDE;
    uint32_t w[8];
    int i, j, ch = 0;
    (void)addr;
    for (i = 0; i < 8; i++) { w[i] = hh_rd32(VIEW + (uint32_t)i * 4); ch |= w[i] != was[i]; }
    *key = VIEW;
    if (!ch) return m[0];
    memcpy(was, w, sizeof was);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) { const int k = i * 3 + j; m[j][i] = (float)(int16_t)(w[k >> 1] >> (k & 1 ? 0 : 16)) / 4096.0f; }
        m[3][i] = (float)(int32_t)w[5 + i]; m[i][3] = 0.0f;
    }
    m[3][3] = 1.0f;
    return m[0];
}
/* No name for what is drawn: the two buffers of lists and vertices written anew each frame, the shadows' corners (two sets in
 * turn), and the program's short lists that only set how something is drawn. */
static int between_shadow(uint32_t a) { return a >= 0x80180B80u && a < 0x80183000u; }
static int between_buffer(uint32_t a) { return a >= 0x800D4000u && a < 0x80130000u; }
static int between_fresh(uint32_t a)
{
    int i;
    if (between_buffer(a) || between_shadow(a)) return 1;
    if (a < 0x800B0000u || a >= 0x800D0000u) return 0;
    for (i = 0; i < 16; i++) {
        const uint32_t op = hh_rd32(a + (uint32_t)i * 8) >> 24;
        if (op == 0xDFu) return 1;
        if (op < 0xD7u || op == 0xDAu || op == 0xDEu) return 0;
    }
    return 0;
}
static int between_computed(uint32_t a) { return between_buffer(a) || between_shadow(a); }
/* A tile of the ground is 512 wide; he runs about 40 a frame, the camera with him. */
struct hh_between_game hh_between_game = { .view = between_view, .fresh = between_fresh, .computed = between_computed,
    .vert = 100.0f, .far = 300.0f, .near = 100.0f, .cut_far = 300.0f, .cut_turn = 0.85f };
#endif
