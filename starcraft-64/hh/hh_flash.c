/* hh_flash.c: the cartridge's 128 KiB FlashRAM (StarCraft 64's save chip, at PI 0x08000000), as StarCraft64-recomp's
 * FlashDevice models it: the Macronix command set at 0x08010000, array / page / status / silicon-ID read modes, and a
 * program or erase kept on the card (data/flash.bin: a temporary file, synced, then renamed over the old one, so a
 * cut-off write leaves the previous save). A thread of its own writes it: SAVE THIS GAME programs some 390 pages one
 * after the other, and each used to write, sync and rename the whole file, with the game standing still.
 *
 * The chip's contents are not part of a save state: loading an old state and saving after it put that state's old saved
 * games over the newer ones on the card.
 *
 * Commands (the top byte of a word written to 0x08010000):
 *   4B <sector>  pick a sector to erase      3C  pick the whole chip      78  erase what was picked
 *   B4           load the page buffer        A5 <page>  program the page buffer into a 128-byte page
 *   E1           read the silicon ID         F0  read the array           D2  status (twice in a row)
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "hh_xram.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE */

#define FLASH_SIZE 0x20000u
#define FLASH_PAGE 128u
#define FLASH_SECTOR 0x4000u

enum { M_ARRAY, M_PAGE, M_STATUS, M_SILICON };
enum { E_NONE, E_SECTOR, E_CHIP };

static uint8_t sData[FLASH_SIZE] SAVESTATE_EXCLUDE;
static uint8_t sPage[FLASH_PAGE];
static char sPath[512] SAVESTATE_EXCLUDE;
static int sMode = M_ARRAY, sErase = E_NONE, sPendingStatus;
static int sReady SAVESTATE_EXCLUDE;
static unsigned sSector;
static const uint8_t kSilicon[8] = { 0x11, 0x11, 0x80, 0x01, 0x00, 0xC2, 0x00, 0x1D };

void hh_fatal(const char *fmt, ...) __attribute__((noreturn));

void hh_flash_init(const char *path)
{
    FILE *f;
    memset(sData, 0xFF, sizeof(sData));
    memset(sPage, 0xFF, sizeof(sPage));
    snprintf(sPath, sizeof(sPath), "%s", path);
    f = fopen(sPath, "rb");
    if (f != NULL) {
        size_t n = fread(sData, 1, sizeof(sData), f);
        fclose(f);
        if (n != sizeof(sData)) {
            fprintf(stderr, "flash: %s is not 128 KiB (%u bytes): starting empty\n", sPath, (unsigned)n);
            memset(sData, 0xFF, sizeof(sData));
        }
    }
    sMode = M_ARRAY;
    sErase = E_NONE;
    sPendingStatus = 0;
    sReady = 1;
}

/* the whole image, to a temporary file next to the save, synced, then renamed over it */
static void flash_store(const uint8_t *img)
{
    extern void handheld_menu_notify(const char *text) __attribute__((weak));
    static char tmp[600] SAVESTATE_EXCLUDE;
    const char *stage = "open";
    int fd;
    snprintf(tmp, sizeof(tmp), "%s.pending", sPath);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        stage = write(fd, img, FLASH_SIZE) != (ssize_t)FLASH_SIZE ? "write" : fsync(fd) != 0 ? "sync" : NULL;
        close(fd);
        if (stage == NULL && rename(tmp, sPath) != 0) stage = "rename";
    }
    if (stage == NULL) { sync(); return; }
    fprintf(stderr, "flash: saving %s failed at %s: %s; the last save is kept\n", sPath, stage, strerror(errno));
    unlink(tmp);
    if (handheld_menu_notify != NULL) handheld_menu_notify("GAME SAVE FAILED");
}

/* The writer: sDirty counts the changes, sStored is the count the card has. It waits a moment first, for the rest of a
 * save. All of it outside save states, as the EEPROM games' writer (hh_hw.c). */
static pthread_mutex_t sMu SAVESTATE_EXCLUDE = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t sCv SAVESTATE_EXCLUDE = PTHREAD_COND_INITIALIZER, sDone SAVESTATE_EXCLUDE = PTHREAD_COND_INITIALIZER;
static unsigned sDirty SAVESTATE_EXCLUDE, sStored SAVESTATE_EXCLUDE;
static int sWriter SAVESTATE_EXCLUDE, sExit SAVESTATE_EXCLUDE;
static uint8_t sImg[FLASH_SIZE] SAVESTATE_EXCLUDE;

static void *flash_writer(void *arg)
{
    (void)arg;
    for (;;) {
        unsigned n;
        int hurry;
        pthread_mutex_lock(&sMu);
        while (sDirty == sStored) pthread_cond_wait(&sCv, &sMu);
        hurry = sExit;
        pthread_mutex_unlock(&sMu);
        if (!hurry) usleep(100000);
        pthread_mutex_lock(&sMu);
        n = sDirty;
        memcpy(sImg, sData, sizeof(sImg));
        pthread_mutex_unlock(&sMu);
        flash_store(sImg);
        pthread_mutex_lock(&sMu);
        fprintf(stderr, "flash: saved (%u changes)\n", n - sStored);
        sStored = n;
        pthread_cond_broadcast(&sDone);
        pthread_mutex_unlock(&sMu);
    }
    return NULL;
}

/* at exit: the last save reaches the card */
static void flash_wait(void)
{
    pthread_mutex_lock(&sMu);
    sExit = 1;
    while (sDirty != sStored) pthread_cond_wait(&sDone, &sMu);
    pthread_mutex_unlock(&sMu);
}

/* sData changed (the caller holds sMu) */
static void flash_changed(void)
{
    if (!sWriter) {
        pthread_t t;
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, 256 * 1024);
        if (pthread_create(&t, &a, flash_writer, NULL) == 0) {
            pthread_detach(t);
            sWriter = 1;
            atexit(flash_wait);
        }
        pthread_attr_destroy(&a);
    }
    if (!sWriter) { flash_store(sData); return; } /* no thread: here, as it was */
    sDirty++;
    pthread_cond_signal(&sCv);
}

static void flash_command(uint32_t v)
{
    const unsigned op = v >> 24;
    if (op == 0xD2 && !sPendingStatus) { sPendingStatus = 1; return; }
    sPendingStatus = 0;
    switch (op) {
    case 0x3C: sErase = E_CHIP; break;
    case 0x4B: sErase = E_SECTOR; sSector = (v & 0x3FFu) >> 7; break;
    case 0x78:
        pthread_mutex_lock(&sMu);
        if (sErase == E_CHIP) memset(sData, 0xFF, sizeof(sData));
        else if (sErase == E_SECTOR && sSector < FLASH_SIZE / FLASH_SECTOR)
            memset(sData + sSector * FLASH_SECTOR, 0xFF, FLASH_SECTOR);
        if (sErase != E_NONE) { flash_changed(); sMode = M_STATUS; }
        pthread_mutex_unlock(&sMu);
        sErase = E_NONE;
        break;
    case 0xA5: {
        const unsigned base = (v & 0x3FFu) * FLASH_PAGE;
        unsigned i;
        if (base + FLASH_PAGE <= FLASH_SIZE) {
            pthread_mutex_lock(&sMu);
            for (i = 0; i < FLASH_PAGE; i++) sData[base + i] &= sPage[i];
            flash_changed();
            pthread_mutex_unlock(&sMu);
        }
        memset(sPage, 0xFF, sizeof(sPage));
        sMode = M_STATUS;
        break;
    }
    case 0xB4: sMode = M_PAGE; break;
    case 0xD2: sMode = M_STATUS; break;
    case 0xE1: sMode = M_SILICON; break;
    case 0xF0: sMode = M_ARRAY; break;
    default: hh_fatal("FlashRAM command %02X (word %08X) is not supported", op, (unsigned)v);
    }
}

static void flash_read(uint32_t off, uint8_t *out, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        const uint32_t a = (off & ~0x7FFFu) | ((off + i) & 0x7FFFu); /* array bursts wrap in a 32 KiB window */
        switch (sMode) {
        case M_ARRAY: out[i] = a < FLASH_SIZE ? sData[a] : 0; break;
        case M_PAGE: out[i] = sPage[(off + i) & 0x7F]; break;
        case M_SILICON: out[i] = kSilicon[i & 7]; break;
        default: out[i] = (off & 0x20000u) ? 0xFF : ((i & 1) ? 0x8C : 0); break;
        }
    }
}

static void flash_write(uint32_t off, const uint8_t *in, uint32_t n)
{
    uint32_t i;
    if (sMode == M_PAGE)
        for (i = 0; i < n; i++) sPage[(off + i) & 0x7F] = in[i];
    else if (sMode != M_STATUS)
        hh_fatal("FlashRAM write at %05X outside the page-load mode", (unsigned)off);
}

static void flash_ready(void)
{
    if (!sReady) hh_fatal("FlashRAM used before hh_flash_init");
}

/* PI addresses: 0x08000000-0x0FFFFFFF (physical) */
int hh_flash_addr(uint32_t dev) { dev &= 0x1FFFFFFFu; return dev >= 0x08000000u && dev < 0x10000000u; }

uint32_t hh_flash_pio_read(uint32_t dev)
{
    uint8_t b[4];
    flash_ready();
    flash_read((dev & 0x1FFFFFFFu) - 0x08000000u, b, 4);
    return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
}

void hh_flash_pio_write(uint32_t dev, uint32_t v)
{
    const uint32_t off = (dev & 0x1FFFFFFFu) - 0x08000000u;
    flash_ready();
    if (off == 0x10000u) {
        flash_command(v);
    } else {
        const uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
        flash_write(off, b, 4);
    }
}

/* a DMA between N64 RAM (its word layout: byte at addr ^ 3) and the chip; write = 1: RAM -> chip */
void hh_flash_dma(int write, uint32_t dev, uint32_t dram, uint32_t size)
{
    static uint8_t buf[FLASH_SIZE];
    const uint32_t off = (dev & 0x1FFFFFFFu) - 0x08000000u;
    uint32_t i;
    flash_ready();
    if (size > sizeof(buf)) hh_fatal("FlashRAM DMA of %u bytes", (unsigned)size);
    if (write) {
        for (i = 0; i < size; i++) buf[i] = hh_rd8(dram + i);
        flash_write(off, buf, size);
    } else {
        flash_read(off, buf, size);
        for (i = 0; i < size; i++) hh_wr8(dram + i, buf[i]);
    }
}
