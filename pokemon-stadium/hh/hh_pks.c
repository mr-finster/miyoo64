/* hh_pks.c: what the shared runtime asks of the game (Pokemon Stadium): no static texture region (every texture is in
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
int hh_cont_pak_present = 0; /* hh_hw.c: the pad reports no pak (Pokemon Stadium saves to its FlashRAM) */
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
        poke = getenv(HH_ENV("POKE")); /* PKS_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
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
    { /* PKS_POKE_WHEN=<hex addr>=<hex word>[,<hex addr>=<hex word>]:<hex addr>=<hex word> (tests): the write once, at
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
    { /* PKS_CHEAT=<hex addr><w|h|b><hex value>,... (tests): written every retrace, as a GameShark code is (h: a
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
    if (nw < 0) { /* PKS_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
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

/* ---- the FlashRAM chip as the game drives it: command words at 0x08010000, the status word and the data at 0x08000000
 * (its code is libultra 2.0's, compiled into the game). A command works at once: never busy. */
extern uint8_t *hh_rom;
extern uint32_t hh_rom_size;
uint32_t hh_rom_word(uint32_t off)
{
    return off + 4 <= hh_rom_size ? (uint32_t)hh_rom[off] << 24 | (uint32_t)hh_rom[off + 1] << 16 | (uint32_t)hh_rom[off + 2] << 8 | hh_rom[off + 3] : 0;
}
static struct { uint32_t mode, page, status; } sChip; /* the last mode command, its page, the status bits */
uint32_t hh_flash_io_read(void) { return 0x11118000u | sChip.status; }
void hh_flash_io_write(uint32_t off, uint32_t v)
{
    if (off < 0x10000u) { /* the status register: cleared */
        sChip.status = 0;
        return;
    }
    switch (v >> 24) {
        case 0x4B: sChip.mode = 0x4B; sChip.page = v & 0xFFFF; break;      /* a sector to erase */
        case 0x3C: sChip.mode = 0x3C; break;                              /* the whole chip */
        case 0x78:                                                        /* erase */
            if (sChip.mode == 0x3C || sChip.mode == 0x4B)
                hh_flash_erase(sChip.mode == 0x3C ? -1 : (int32_t)sChip.page);
            sChip.status = 0x08;
            sChip.mode = 0xE1;
            break;
        case 0xB4: sChip.mode = 0xB4; break;                              /* fill the page buffer */
        case 0xA5: hh_flash_write_page(v & 0xFFFF); sChip.status = 0x04; sChip.mode = 0xE1; break;
        case 0xD2: break;                                                 /* do it: done */
        case 0xE1: sChip.mode = 0xE1; break;                              /* status and id */
        case 0xF0: sChip.mode = 0xF0; break;                              /* read */
        default: fprintf(stderr, "[flash] command %08X\n", (unsigned)v); break;
    }
}
void hh_flash_dma(int32_t dir, uint32_t off, uint32_t dram, uint32_t size)
{
    if (dir != 0) { /* the page buffer */
        hh_flash_write_buffer(dram);
        return;
    }
    if (sChip.mode == 0xE1) {
        hh_wr32(dram, 0x11118001u); /* the chip's id: 1 Mbit of Macronix */
        if (size >= 8) hh_wr32(dram + 4, 0x00C2001Eu);
        return;
    }
    flash_open();
    off *= 2; /* this chip is addressed in 16-bit words: libultra halves the offset for its id */
    if (flash_log())
        printf("[flash] read %05x, %x bytes vi %u\n", (unsigned)off, (unsigned)size, hh_vicount);
    if (off < FLASH_SIZE)
        hh_xram_put(dram, sFlash + off, size < FLASH_SIZE - off ? size : FLASH_SIZE - off);
}

/* ---- hooks in the recompiled code (tools/pksrecomp/pks_us_hle.txt) ------------------------------------------ */
#include "recomp.h"
/* AI_LEN as the sound thread reads it itself */
uint32_t osAiGetLength(void);
void hh_pks_ai_len(uint8_t *rdram, recomp_context *ctx) { *(volatile uint32_t *)(uintptr_t)0xA4500004u = osAiGetLength(); }

/* ---- the announcer's voice codec (GSM 06.10's integer arithmetic; the game's is hand-written assembly) ----------- */
#define S16(a) ((int32_t)(int16_t)hh_rd16(a))
#define MULR(a, b) ((int32_t)((uint32_t)(a) * (uint32_t)(b) + 0x4000u) >> 15)
/* (block amplitude, grid position, 13 samples, 40 samples out): the regular pulses */
void hle_pks_voice_pulses(uint8_t *rdram, recomp_context *ctx)
{
    static const int8_t small[8] = { (int8_t)0xC7, (int8_t)0xD7, (int8_t)0xE3, (int8_t)0xE7, (int8_t)0xF1, (int8_t)0xF3, (int8_t)0xF5, (int8_t)0xF7 };
    const int32_t amp = (int32_t)ctx->r4;
    const uint32_t grid = (uint32_t)ctx->r5, in = (uint32_t)ctx->r6, out = (uint32_t)ctx->r7;
    const int32_t ex = amp > 7 ? (amp - 8) >> 3 : small[amp & 7] >> 4, man = amp > 7 ? amp & 7 : small[amp & 7] & 7;
    const int32_t scale = (man << 11) + 0x47FF, shift = 6 - ex, half = (int32_t)(1u << ((shift - 1) & 31));
    int i;
    for (i = 0; i < 13; i++) {
        const int32_t x = (int32_t)((uint32_t)S16(in + 2 * i) << 13) - 0x7000;
        hh_wr16(in + 2 * i, (uint16_t)((MULR(x, scale) + half) >> (shift & 31)));
    }
    for (i = 0; i < 40; i++)
        hh_wr16(out + 2 * i, 0);
    for (i = 0; i < 13; i++)
        hh_wr16(out + 2 * grid + 6 * i, hh_rd16(in + 2 * i));
}
/* (state, lag, gain, 40 pulses): the long-term prediction, onto the state's 120 past samples */
void hle_pks_voice_pitch(uint8_t *rdram, recomp_context *ctx)
{
    static const uint16_t gains[4] = { 0x0CCD, 0x2CCD, 0x5333, 0x7FFF };
    const uint32_t st = (uint32_t)ctx->r4, pulses = (uint32_t)ctx->r7;
    int32_t lag = (int32_t)ctx->r5;
    const int32_t gain = gains[ctx->r6 & 3];
    int i;
    if (lag < 40 || lag > 120)
        lag = S16(st + 0x166);
    hh_wr16(st + 0x166, (uint16_t)lag);
    for (i = 0; i < 120; i++)
        hh_wr16(st + 2 * i, hh_rd16(st + 0x50 + 2 * i));
    for (i = 0; i < 40; i++)
        hh_wr16(st + 0xF0 + 2 * i, (uint16_t)(MULR(S16(st + 0xF0 + 2 * i - 2 * lag), gain) + S16(pulses + 2 * i)));
}
/* (state, 160 samples in, 160 samples out): the short-term filter, its coefficients blended from the last frame's to
 * this one's over the first 40 samples, and the de-emphasis */
void hle_pks_voice_filter(uint8_t *rdram, recomp_context *ctx)
{
    static const unsigned char len[4] = { 13, 14, 13, 120 };
    const uint32_t st = (uint32_t)ctx->r4, swap = hh_rd16(st + 0x188) != 0;
    const uint32_t cur = st + (swap ? 0x178 : 0x168), old = st + (swap ? 0x168 : 0x178);
    uint32_t in = (uint32_t)ctx->r5, out = (uint32_t)ctx->r6;
    int32_t v[8], c[8], last = S16(st + 0x164);
    int part, i, n;
    for (i = 0; i < 8; i++) v[i] = (int32_t)hh_rd32(st + 0x140 + 4 * i);
    for (part = 0; part < 4; part++) {
        for (i = 0; i < 8; i++) {
            int32_t a = S16(cur + 2 * i), b = S16(old + 2 * i), x, y;
            switch (part) {
                case 0: x = (a >> 2) + (b >> 1) + (b >> 2); break;
                case 1: x = (a >> 1) + (b >> 1); break;
                case 2: x = (a >> 2) + (b >> 2) + (a >> 1); break;
                default: x = a; break;
            }
            y = x < 0 ? -x : x;
            y = y < 11059 ? y << 1 : y < 20070 ? y + 11059 : (y >> 2) + 26112;
            if (y > 32767) y = 32767;
            c[i] = (int16_t)(x < 0 ? -y : y);
        }
        for (n = 0; n < len[part]; n++, in += 2, out += 2) {
            int32_t s = S16(in), h;
            s -= MULR(v[7], c[7]);
            for (i = 6; i >= 0; i--) {
                s -= MULR(v[i], c[i]);
                v[i + 1] = MULR(c[i], s) + v[i];
            }
            v[0] = s;
            s += MULR(28180, last);
            last = s;
            s = (int32_t)((uint32_t)s << 1);
            h = ((s >> 15) + 1) >> 1;
            if (h != 0) s = h < 0 ? -0x8000 : 0x7FFF;
            hh_wr16(out, (uint16_t)(s & 0xFFF8));
        }
    }
    for (i = 0; i < 8; i++) hh_wr32(st + 0x140 + 4 * i, (uint32_t)v[i]);
    hh_wr16(st + 0x164, (uint16_t)last);
}

/* a turn of a busy wait (the hooks in pks_us_hle.txt) */
void hhSpinWait(void);
void hh_pks_wait(uint8_t *rdram, recomp_context *ctx) { hhSpinWait(); }

/* func_80001C90: 1 if no picture is being drawn (the graphics thread at 0x80083CA0: +0xAA0 it runs, +0xA2C its free
 * frames). The loader calls it in a tight loop before it hands over a JPEG picture. That thread and the RSP's events only
 * run when this one lets go: without the wait a picture still in flight hung the game (always done on a PC, not on a
 * Mini). The threads below stay parked, as on the N64. */
void hhSpinWaitHold(void);
void hle_pks_gfx_idle(uint8_t *rdram, recomp_context *ctx)
{
    const int idle = hh_rd32(0x80084740u) == 0 || (int32_t)hh_rd32(0x800846CCu) > 0;
    if (!idle)
        hhSpinWaitHold();
    ctx->r2 = (gpr)(int32_t)idle;
}

static void wait_retraces(unsigned n)
{
    extern unsigned int hh_vicount;
    const unsigned t = hh_vicount;
    while (hh_vicount - t < n)
        hhSpinWait();
}

/* the time the console takes to read the big sample bank: 8 retraces, for the voices to fade out */
void hh_pks_bank_wait(uint8_t *rdram, recomp_context *ctx) { wait_retraces(8); }

/* a retrace for 50000 turns of the wait for silence (its counter is s0: at a million it stops the sounds) */
void hh_pks_quiet_wait(uint8_t *rdram, recomp_context *ctx)
{
    const int32_t n = (int32_t)ctx->r16;
    wait_retraces(1);
    if (n < 1000000)
        ctx->r16 = n + 50000 < 1000000 ? n + 50000 : 1000000;
}

#if defined(HH_BETWEEN)
/* ---- the picture halfway between two frames (gfx/hh_between.h) ------------------------------------------------- */
/* hh_gfx.c: one before this frame's own? Where the game made the frame two retraces after the last. since: how long ago the
 * retrace it was begun at is, < 0: unpaced (tests) */
int hh_between_due(long *since_us, long *period_us)
{
    extern unsigned int hh_vicount;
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
/* A frame's list, its matrices and what else is made for it lie in one of two blocks of 128 KB by turns, the list at its start */
static int between_fresh(uint32_t a) { return a - (uint32_t)(uintptr_t)hh_between_list < 0x20000u; }
struct hh_between_game hh_between_game = { .fresh = between_fresh, .far = 200.0f, .near = 40.0f, .cut_far = 200.0f, .cut_turn = 0.85f, .leap = 15.0f };
#endif
