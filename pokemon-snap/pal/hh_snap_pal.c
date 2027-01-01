#include "menu.h"
/* Snap PAL's cartridge and the small subset of device services specific to it. */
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
#include "handheld_menu.h"
#include "snap_hle.h"

extern unsigned hh_vicount;
const char *hh_plat_save_dir(void);
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];
int32_t hh_bk_map(void) { return 0; }
void hh_heap_check(void) {}
int hh_dbg_env(const char *name) {
    const char *value = getenv(name);
    return value && *value && *value != '0';
}

int hh_cont_pak_present;
uint32_t hh_pak_sp;
int32_t hh_pak_status(uint32_t channel) { return 1; }
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }

#define NO_PAK(name) void hle_no_##name(uint8_t *ram, recomp_context *ctx) { ctx->r2 = 1; }
NO_PAK(pak_power)
NO_PAK(pak_connector)
NO_PAK(motor)
NO_PAK(motor_init)
NO_PAK(pak_init)
NO_PAK(pak_id)
NO_PAK(pak_state)
NO_PAK(pfs_init)
NO_PAK(pak_rw)
void hle_watchlo(uint8_t *ram, recomp_context *ctx) {}
void hle_dp_next(uint8_t *ram, recomp_context *ctx) { ctx->r2 = 0; }

/* Shared FlashRAM file handling from mega-man-64/hh/hh_mm64.c. */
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
        handheld_menu_notify(TR(GAME_SAVE_FAILED));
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
        handheld_menu_notify(TR(GAME_SAVE_FAILED));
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
    snprintf(sFlashPath, sizeof sFlashPath, "%s/flash.bin", hh_plat_save_dir());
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
        if (n != FLASH_SIZE || ferror(f))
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
    else if ((uint32_t)page < FLASH_SIZE / FLASH_PAGE)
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
    if (page < FLASH_SIZE / FLASH_PAGE && memcmp(sFlash + page * FLASH_PAGE, sFlashBuf, FLASH_PAGE) != 0) {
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
    if (page >= FLASH_SIZE / FLASH_PAGE)
        return;
    if (pages > (FLASH_SIZE - off) / FLASH_PAGE)
        n = FLASH_SIZE - off;
    hh_xram_put(dram, sFlash + off, n);
}

void hh_game_vi(unsigned vi)
{
    if (sFlashDirty && vi - sFlashLastWrite >= sFlashWait)
        flash_flush();
}

/* scFrameBuffers is in the common PAL scheduler. Offscreen targets include
 * the 8x8 detector, the album and the photo grading surfaces. */
extern void *osViGetNextFramebuffer(void);
int hh_snap_cimg_display(const void *addr)
{
    uint32_t any = 0;
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t fb = hh_rd32(0x80048500u + i * 4);
        if (fb == (uintptr_t)addr) return 1;
        any |= fb;
    }
    return !any || addr == osViGetNextFramebuffer();
}
/* Native 50 Hz VI deadlines, without the US interpolation queue. */
uint64_t hh_rate_slot(void) { return 0; }
