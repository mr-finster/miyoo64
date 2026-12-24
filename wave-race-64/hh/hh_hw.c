/* hh_hw.c: the N64 hardware behind libultra's device calls -- cartridge (PI), controllers
 * (SI), EEPROM, audio interface, video interface, RDP registers, caches and TLB.
 * Everything completes immediately; completions are delivered as the same messages the
 * N64 would send (hh_os.c). */
#include <ultra64.h>
#include <PR/os.h>
#include <PR/os_internal.h>
#include <PR/rcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#if defined(MP3)
#include <time.h>
#endif
#include "hh_os.h"
#include "hh_hw.h"
#include "hh_plat.h"
#include "hh_xram.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (port/kit) */
#include "handheld_menu.h" /* handheld_menu_notify: the OS caption (a no-op off the handheld) */

/* ------------------------------------------------------------------------------------ */
/* system                                                                               */

s32 osTvType = OS_TV_NTSC;
s32 osResetType = 0; /* cold reset */
u32 osMemSize = 0x400000;
u64 osClockRate = 62500000ull;

void osInitialize(void) {}

u32 __osGetFpcCsr(void) { return 0; }
u32 __osSetFpcCsr(u32 value) { (void)value; return 0; }

/* Everything the game can hand to the RCP sits in KSEG0: the 4 MB DRAM block at
 * 0x80000000 and this binary above it (notes/m2-design.md). */
u32 osVirtualToPhysical(void *addr)
{
    u32 a = (u32)(uintptr_t)addr;
    if (a >= 0x80000000u && a < 0xC0000000u)
        return a & 0x1FFFFFFFu;
    if (a != 0) {
        static int warned;
        if (warned++ < 8)
            fprintf(stderr, "[hh_hw] osVirtualToPhysical(%08x): outside KSEG0\n", a);
    }
    return a;
}

void osWritebackDCache(void *p, s32 n) { (void)p; (void)n; }
void osWritebackDCacheAll(void) {}
void osInvalDCache(void *p, s32 n) { (void)p; (void)n; }
void osInvalICache(void *p, s32 n) { (void)p; (void)n; }
void osUnmapTLB(s32 i) { (void)i; }
void osUnmapTLBAll(void) {}


/* ------------------------------------------------------------------------------------ */
/* cartridge                                                                            */

const u8 *hh_rom SAVESTATE_EXCLUDE;   /* big-endian (z64) image, set up by hh_boot.c */
u32 hh_rom_size SAVESTATE_EXCLUDE;

/* The ROM pages (4 KB) read for the first time this session, a running total (the STALL line, hh_gfx.c): the ROM
 * is mapped from the card (hh_boot.c), so a first read of a page waits for the card unless it was read ahead. */
u32 hh_rom_cold_pages SAVESTATE_EXCLUDE;
#if defined(MP3)
static u32 sRomSeen[(32u << 20) / 4096 / 32] SAVESTATE_EXCLUDE;
#else /* Q64 MM64 DRM */
static u32 sRomSeen[(16u << 20) / 4096 / 32] SAVESTATE_EXCLUDE;
#endif
static void hh_rom_touch(u32 off, u32 len)
{
    u32 pg, last;
    if (len == 0)
        return;
    last = (off + len - 1) >> 12;
    for (pg = off >> 12; pg <= last && pg < sizeof(sRomSeen) * 8; pg++)
        if (!(sRomSeen[pg >> 5] & (1u << (pg & 31)))) {
            sRomSeen[pg >> 5] |= 1u << (pg & 31);
            hh_rom_cold_pages++;
        }
}

void hh_rom_read(void *dst, u32 romaddr, u32 len)
{
    u32 off = romaddr & 0x0FFFFFFFu;
    if (off >= hh_rom_size || len > hh_rom_size - off) {
        fprintf(stderr, "[hh_hw] ROM read %08x+%x past the end (%x)\n", romaddr, len, hh_rom_size);
        memset(dst, 0, len);
        if (off < hh_rom_size)
            memcpy(dst, hh_rom + off, hh_rom_size - off);
        return;
    }
    hh_rom_touch(off, len);
    memcpy(dst, hh_rom + off, len);
}

void osCreatePiManager(OSPri pri, OSMesgQueue *cmdQ, OSMesg *cmdBuf, s32 cmdMsgCnt)
{
    (void)pri; (void)cmdQ; (void)cmdBuf; (void)cmdMsgCnt;
}

s32 osPiStartDma(OSIoMesg *mb, s32 priority, s32 direction, u32 devAddr, void *dramAddr, u32 size,
                 OSMesgQueue *mq)
{
    (void)priority;
    if (direction != OS_READ)
        hh_fatal("PI write to the cartridge (%08x)", devAddr);
    hh_rom_read(dramAddr, devAddr, size);
    mb->hdr.type = OS_MESG_TYPE_DMAREAD;
    mb->hdr.retQueue = mq;
    mb->dramAddr = dramAddr;
    mb->devAddr = devAddr;
    mb->size = size;
    if (mq != NULL)
        osSendMesg(mq, (OSMesg)mb, OS_MESG_NOBLOCK);
    return 0;
}

/* osPiStartDma / osEPiStartDma from the recompiled game: the ROM bytes into N64 RAM (its word layout), the OSIoMesg
 * filled in (hdr.type at 0, retQueue 4, dramAddr 8, devAddr 12, size 16) and sent to the queue */
s32 hh_pi_dma(void *mbp, s32 direction, u32 devAddr, u32 dram, u32 size, OSMesgQueue *mq)
{
#if defined(DRM)
    static u8 *tmp;
    static u32 tmp_size;
#else /* Q64 MP3 MM64 */
    static u8 *tmp SAVESTATE_EXCLUDE; /* host memory: a state load must not bring back an old pointer */
    static u32 tmp_size SAVESTATE_EXCLUDE;
#endif
    const u32 mb = (u32)(uintptr_t)mbp;
    u32 off = devAddr & 0x0FFFFFFFu;
    if (direction != OS_READ)
        hh_fatal("PI write to the cartridge (%08x)", devAddr);
    if (off + size <= hh_rom_size && ((dram | off | size) & 3) == 0) {
        const u8 *src = hh_rom + off;
        u32 i;
        hh_rom_touch(off, size);
        for (i = 0; i < size; i += 4)
            hh_wr32(dram + i, (u32)src[i] << 24 | (u32)src[i + 1] << 16 | (u32)src[i + 2] << 8 | src[i + 3]);
    } else {
        if (size > tmp_size) { free(tmp); tmp = malloc(size); tmp_size = size; }
        hh_rom_read(tmp, devAddr, size);
        hh_xram_put(dram, tmp, size);
    }
#if defined(MM64)
    { extern void hh_ovl_dma(uint32_t rom, uint32_t vram, uint32_t size); hh_ovl_dma(off, dram, size); } /* hh_ovl.c */
    { /* MM64_DMALOG=1 (tests): each cartridge read */
        static int log SAVESTATE_EXCLUDE = -1;
        if (log < 0) log = getenv(HH_ENV("DMALOG")) != NULL;
        if (log) { extern unsigned int hh_vicount; printf("dma vi %u rom %06X ram %08X size %X\n", hh_vicount, (unsigned)off, (unsigned)dram, (unsigned)size); }
    }
#elif defined(DRM)
#else /* Q64 MP3 */
    { extern void hh_ovl_dma(uint32_t rom, uint32_t vram, uint32_t size); hh_ovl_dma(off, dram, size); } /* hh_ovl.c */
#endif
    if (mb != 0) {
        hh_wr16(mb, OS_MESG_TYPE_DMAREAD);
        hh_wr32(mb + 4, (u32)(uintptr_t)mq);
        hh_wr32(mb + 8, dram);
        hh_wr32(mb + 12, devAddr);
        hh_wr32(mb + 16, size);
    }
    if (mq != NULL)
        osSendMesg(mq, (OSMesg)mbp, OS_MESG_NOBLOCK);
    return 0;
}

s32 osPiRawStartDma(s32 direction, u32 devAddr, void *dramAddr, u32 size)
{
    if (direction != OS_READ)
        hh_fatal("PI raw write to the cartridge (%08x)", devAddr);
    hh_rom_read(dramAddr, devAddr, size);
    return 0;
}

u32 osPiGetStatus(void) { return 0; }

/* The development command line (token.c tokenReadIo: 160 words at 0xFFB000, past the end
 * of the cartridge). BK_ARGS supplies it, e.g. "-level_33" (Dam) or "-level_34 -hard2".
 * The game stores the words and then reads them as a byte string, so the bytes are packed
 * in host order here. Without BK_ARGS the buffer reads as empty. */
#define HH_TOKEN_IO 0xFFB000u
#define HH_TOKEN_IO_LEN (160 * 4)

s32 osPiReadIo(u32 devAddr, u32 *data)
{
    u8 b[4];
    if (devAddr >= HH_TOKEN_IO && devAddr < HH_TOKEN_IO + HH_TOKEN_IO_LEN) {
        const char *a = getenv(HH_ENV("ARGS"));
        u32 off = devAddr - HH_TOKEN_IO, n = a ? (u32)strlen(a) : 0, k;
        for (k = 0; k < 4; k++)
            b[k] = (off + k < n && off + k + 1 < HH_TOKEN_IO_LEN) ? (u8)a[off + k] : 0;
        memcpy(data, b, 4);
        return 0;
    }
    /* PW64 stores the word and reads it as bytes (memory.c _uvMediaCopy): ROM byte order */
    hh_rom_read(b, devAddr, 4);
    memcpy(data, b, 4);
    return 0;
}

/* ------------------------------------------------------------------------------------ */
/* controllers: one standard controller in port 1 (a pak if the game says so)                             */

u16 hh_pad_buttons;
s8 hh_pad_stick_x, hh_pad_stick_y;

static void hh_cont_status(OSContStatus *status)
{
    int i;
    for (i = 0; i < MAXCONTROLLERS; i++) {
        status[i].type = i == 0 ? CONT_TYPE_NORMAL : 0;
        status[i].status = 0;
        status[i].errnum = i == 0 ? 0 : CONT_NO_RESPONSE_ERROR;
    }
}

s32 osContInit(OSMesgQueue *mq, u8 *bitpattern, OSContStatus *status)
{
    (void)mq;
    *bitpattern = 1;
    hh_cont_status(status);
    return 0;
}

s32 osContStartQuery(OSMesgQueue *mq)
{
    (void)mq;
    hh_os_post_event(OS_EVENT_SI);
    return 0;
}

void osContGetQuery(OSContStatus *status) { hh_cont_status(status); }
s32 osContSetCh(u8 ch) { (void)ch; return 0; }

s32 osContStartReadData(OSMesgQueue *mq)
{
    (void)mq;
    hh_os_post_event(OS_EVENT_SI);
    return 0;
}

void osContGetReadData(OSContPad *pad)
{
    int i;
    hh_input_poll();
    for (i = 0; i < MAXCONTROLLERS; i++) {
        pad[i].button = i == 0 ? hh_pad_buttons : 0;
        pad[i].stick_x = i == 0 ? hh_pad_stick_x : 0;
        pad[i].stick_y = i == 0 ? hh_pad_stick_y : 0;
        pad[i].errnum = i == 0 ? 0 : CONT_NO_RESPONSE_ERROR;
    }
}

#if defined(DRM)
/* the recompiled game's controller structures (OSContStatus: u16 type, u8 status, u8 errno; OSContPad: u16 button,
 * s8 x, s8 y, u8 errno, 6 bytes each) in N64 RAM */
void hh_cont_status_x(u32 a)
{
#else /* Q64 MP3 MM64 */
/* the recompiled game's controller structures (OSContStatus: u16 type, u8 status, u8 errno; OSContPad: u16 button,
 * s8 x, s8 y, u8 errno, 6 bytes each) in N64 RAM */
extern int hh_cont_pak_present; /* the game's: a Controller Pak in port 1 (CONT_CARD_ON) */
void hh_cont_status_x(u32 a)
{
#endif
    int i;
    for (i = 0; i < MAXCONTROLLERS; i++, a += 4) {
        hh_wr16(a, i == 0 ? CONT_TYPE_NORMAL : 0);
#if defined(DRM)
        hh_wr8(a + 2, 0);
#else /* Q64 MP3 MM64 */
        hh_wr8(a + 2, i == 0 && hh_cont_pak_present ? CONT_CARD_ON : 0);
#endif
        hh_wr8(a + 3, i == 0 ? 0 : CONT_NO_RESPONSE_ERROR);
    }
}
void hh_cont_read_x(u32 a)
{
    int i;
    hh_input_poll();
    for (i = 0; i < MAXCONTROLLERS; i++, a += 6) {
        hh_wr16(a, i == 0 ? hh_pad_buttons : 0);
        hh_wr8(a + 2, i == 0 ? (u8)hh_pad_stick_x : 0);
        hh_wr8(a + 3, i == 0 ? (u8)hh_pad_stick_y : 0);
        hh_wr8(a + 4, i == 0 ? 0 : CONT_NO_RESPONSE_ERROR);
    }
}

s32 osPfsInit(OSMesgQueue *mq, OSPfs *pfs, int channel)
{
    (void)mq; (void)pfs; (void)channel;
    return PFS_ERR_NOPACK;
}



/* ------------------------------------------------------------------------------------ */
/* EEPROM: 4 Kbit (64 blocks of 8 bytes), kept in <save dir>/eeprom.bin                   */

/* Here, after the controller code: <errno.h>'s errno macro breaks libultra's OSContPad.errno
 * member (hh_plat.h), and nothing below uses that member. */
#include <errno.h>

#if defined(MP3)
#define HH_EEP_BLOCKS 256
#else /* Q64 MM64 DRM */
#define HH_EEP_BLOCKS 64
#endif
static u8 g_eeprom[HH_EEP_BLOCKS * EEPROM_BLOCK_SIZE] SAVESTATE_EXCLUDE; /* the save file: never rolled back by a state */
static char g_eeprom_path[512] SAVESTATE_EXCLUDE;
int hh_eeprom_write_failed SAVESTATE_EXCLUDE; /* the platform shows a warning while set */
/* eeprom.bin was there at the start but could not be opened or read (a card read error): the image in
 * memory is not what it holds, so no write may replace it this session (the 2026-10-01 consistency
 * pass, the Paper Mario port 742bdb4). The game then sees an erased EEPROM and formats it: every write shows
 * GAME SAVE FAILED, and the file waits for a start that can read it. */
static int g_eeprom_keep SAVESTATE_EXCLUDE; /* that read's errno; 0: none */

/* 1 if path held a whole image (a short one is left in g_eeprom, the rest erased). *err: 0, or why
 * a file that is there could not be opened or read (a missing file is 0). */
static int hh_eeprom_read(const char *path, int *err)
{
    FILE *f;
    size_t n = 0;
    memset(g_eeprom, 0xFF, sizeof(g_eeprom)); /* erased */
    *err = 0;
    errno = 0;
    f = fopen(path, "rb");
    if (f != NULL) {
        n = fread(g_eeprom, 1, sizeof(g_eeprom), f);
        if (n != sizeof(g_eeprom) && ferror(f))
            *err = errno != 0 ? errno : EIO;
        fclose(f);
    } else if (errno != ENOENT) {
        *err = errno != 0 ? errno : EIO;
    }
    return n == sizeof(g_eeprom);
}

/* A rename onto eeprom.bin, on the card: the renamed file itself (fd, still open; -1: opened
 * here), then its folder. On the card's vfat (Linux 4.14 vfat_rename) a rename over an existing
 * file moves the new file into the OLD file's directory slot (a new name: a slot made with cluster 0
 * and size 0) and only marks its inode dirty: the slot's start cluster and size reach the card at
 * that inode's writeback (~30 s) or its own fsync. The folder's fsync writes the removed .tmp entry
 * and the FAT with the old file's clusters freed, not that slot, so a hard power cut in those ~30 s
 * (a hang and a forced power-off, a flat battery) left eeprom.bin pointing at the freed clusters of
 * the save before: the progress lost, the FAT inconsistent. The 2026-10-01 consistency pass, as
 * the SSB64 port cd5128c (sram.bin), the DKR port 9c91d40 and the Paper Mario port 20d93fc. */
static void hh_eeprom_sync_rename(int fd)
{
    char dir[512], *slash;
    int d;
    if (fd >= 0) {
        fsync(fd);
    } else if ((d = open(g_eeprom_path, O_RDONLY)) >= 0) {
        fsync(d);
        close(d);
    }
    snprintf(dir, sizeof(dir), "%s", g_eeprom_path);
    slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = 0;
        d = open(dir[0] ? dir : "/", O_RDONLY);
        if (d >= 0) {
            fsync(d);
            close(d);
        }
    }
}

/* eeprom.bin, else a whole eeprom.bin.tmp: vfat renames over a file in two steps (drop the
 * old entry, rename the new one), so a power cut between them leaves only the .tmp -- written
 * and fsynced whole -- and the rename is finished here (MK64 65d7488), then synced as a save's. */
void hh_eeprom_load(const char *path)
{
    char tmp[520];
    int err;
    snprintf(g_eeprom_path, sizeof(g_eeprom_path), "%s", path);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    g_eeprom_keep = 0;
    if (hh_eeprom_read(path, &err))
        return;
    if (hh_eeprom_read(tmp, &err)) {
        fprintf(stderr, "[hh_hw] %s missing or short: using %s\n", path, tmp);
        if (rename(tmp, path) == 0)
            hh_eeprom_sync_rename(-1);
        return;
    }
    /* no save yet (erased: the game formats it), or a short file: keep what is there, the
     * game checks each record. One that is there but can't be read is never replaced. */
    if (!hh_eeprom_read(path, &err)) {
        if (err != 0) {
            g_eeprom_keep = err;
            fprintf(stderr, "[hh_hw] %s cannot be read (%s): kept as it is, no game save replaces it this session\n",
                    path, strerror(err));
        } else {
            fprintf(stderr, "[hh_hw] %s: no complete EEPROM image, starting from what is there\n", path);
        }
    }
}

/* Write the whole image to a temporary file and rename it over the old one, so a power
 * cut never leaves a torn save. Failures are reported, never silent (MK64 round 24): in the log,
 * and on the screen (the 2026-10-01 sweep: until then only the log said so, and the game ignores
 * the write's result, so a full or read-only card lost a mission's progress without a word). The
 * the handheld OS caption, as the kit shows SAVE FAILED for a state; a later write that works makes the
 * file whole again (it holds the whole image). The log line names the stage and the reason (the
 * consistency pass, as MK64 37c208f / DKR 8938223); a .tmp not known whole on the card (open, write
 * or fsync failed) is removed, so the load's .tmp fallback can never take it. One whose rename failed
 * is whole and fsynced: it stays, and is what that fallback takes if eeprom.bin is missing. */
static s32 hh_eeprom_flush_buf(const u8 *img)
{
    char tmp[520];
    const char *stage = NULL;
    int err = 0;
    FILE *f;
    if (g_eeprom_path[0] == 0)
        return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_eeprom_path);
    if (g_eeprom_keep != 0) {
        fprintf(stderr, "[hh_hw] not saving %s: it could not be read at the start (%s), and this image would "
                "replace a save it never saw; eeprom.bin kept\n", g_eeprom_path, strerror(g_eeprom_keep));
        stage = ""; /* logged */
    } else {
        errno = 0;
        f = fopen(tmp, "wb");
        if (f == NULL) {
            stage = "open";
            err = errno;
        } else {
            if (fwrite(img, 1, sizeof(g_eeprom), f) != sizeof(g_eeprom) || fflush(f) != 0) {
                stage = "write";
                err = errno != 0 ? errno : ENOSPC; /* a short write may set none */
            } else if (fsync(fileno(f)) != 0) { /* whole on the card before the rename */
                stage = "fsync";
                err = errno;
            } else if (rename(tmp, g_eeprom_path) != 0) {
                stage = "rename";
                err = errno;
            } else { /* and the rename itself: the file, still open, then its folder */
                hh_eeprom_sync_rename(fileno(f));
            }
            fclose(f); /* after the rename: its result never mattered after a good fsync */
            if (stage != NULL && strcmp(stage, "rename") != 0)
                remove(tmp);
        }
    }
    if (stage != NULL) {
        if (stage[0] != 0)
            fprintf(stderr, "[hh_hw] saving %s failed at %s: %s; eeprom.bin kept\n", g_eeprom_path, stage,
                    strerror(err != 0 ? err : EIO));
        handheld_menu_notify("GAME SAVE FAILED");
        hh_eeprom_write_failed = 1;
        return CONT_NO_RESPONSE_ERROR;
    }
    hh_eeprom_write_failed = 0;
    return 0;
}

/* The card writes run in a thread of their own (ALPHA3 on the device: 30-100 ms an fsync, six in a row when a new
 * game starts, a 427 ms stall): the game's write copies the image and goes on; the writer saves the latest image.
 * At exit the process waits for it (atexit). BK_EEPSYNC=1: in the game's thread, as before. */
#include <pthread.h>
/* All of the writer's state is outside save states: a state made while the writer waited on sEepCv put that wait
 * back into the condition on a load (the snapshot's futex words), the writer never woke again, later game saves
 * stayed in memory and the exit's wait for the writer blocked for good (tnt-miyoo hit it as an ARM hang at exit).
 * The image being written is the writer's own too. */
static pthread_mutex_t sEepMu SAVESTATE_EXCLUDE = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t sEepCv SAVESTATE_EXCLUDE = PTHREAD_COND_INITIALIZER, sEepIdle SAVESTATE_EXCLUDE = PTHREAD_COND_INITIALIZER;
static u8 sEepSnap[sizeof(g_eeprom)] SAVESTATE_EXCLUDE, sEepImg[sizeof(g_eeprom)] SAVESTATE_EXCLUDE;
static int sEepPending SAVESTATE_EXCLUDE, sEepBusy SAVESTATE_EXCLUDE, sEepStarted SAVESTATE_EXCLUDE;
static struct { u8 address; int nbytes; } sEepWhat SAVESTATE_EXCLUDE;

static void *hh_eeprom_writer(void *arg)
{
    u8 *img = sEepImg;
    extern s32 hh_bk_map(void);
    (void)arg;
    for (;;) {
        u8 address;
        int nbytes;
        u64 t0;
        pthread_mutex_lock(&sEepMu);
        while (!sEepPending)
            pthread_cond_wait(&sEepCv, &sEepMu);
        memcpy(img, sEepSnap, sizeof(sEepImg));
        address = sEepWhat.address;
        nbytes = sEepWhat.nbytes;
        sEepPending = 0;
        sEepBusy = 1;
        pthread_mutex_unlock(&sEepMu);
        t0 = hh_host_ns();
        hh_eeprom_flush_buf(img);
        fprintf(stderr, "[hh_hw] game save: blocks %u-%u written to the card in %.1f ms (stage %d, writer)\n",
                (unsigned)address, (unsigned)(address + (nbytes + EEPROM_BLOCK_SIZE - 1) / EEPROM_BLOCK_SIZE - 1),
                (hh_host_ns() - t0) / 1e6, (int)hh_bk_map());
        pthread_mutex_lock(&sEepMu);
        sEepBusy = 0;
        if (!sEepPending)
            pthread_cond_broadcast(&sEepIdle);
        pthread_mutex_unlock(&sEepMu);
    }
    return NULL;
}

void hh_eeprom_wait(void)
{
    if (!sEepStarted)
        return;
    pthread_mutex_lock(&sEepMu);
    while (sEepPending || sEepBusy)
        pthread_cond_wait(&sEepIdle, &sEepMu);
    pthread_mutex_unlock(&sEepMu);
}

static s32 hh_eeprom_flush(void) { return hh_eeprom_flush_buf(g_eeprom); }

/* Every game save on the card, timed */
static s32 hh_eeprom_flush_timed(u8 address, int nbytes)
{
    extern s32 hh_bk_map(void);
    const u64 t0 = hh_host_ns();
    s32 r;
    static int sync = -1;
    if (sync < 0) sync = getenv(HH_ENV("EEPSYNC")) != NULL;
    if (!sync && g_eeprom_path[0] != 0 && g_eeprom_keep == 0) {
        pthread_mutex_lock(&sEepMu);
        if (!sEepStarted) {
            pthread_t th;
            if (pthread_create(&th, NULL, hh_eeprom_writer, NULL) == 0) {
                pthread_detach(th);
                sEepStarted = 1;
                atexit(hh_eeprom_wait);
            }
        }
        if (sEepStarted) {
            memcpy(sEepSnap, g_eeprom, sizeof(g_eeprom));
            sEepWhat.address = address;
            sEepWhat.nbytes = nbytes;
            sEepPending = 1;
            pthread_cond_signal(&sEepCv);
            pthread_mutex_unlock(&sEepMu);
            return hh_eeprom_write_failed ? CONT_NO_RESPONSE_ERROR : 0;
        }
        pthread_mutex_unlock(&sEepMu);
    }
    r = hh_eeprom_flush();
    fprintf(stderr, "[hh_hw] game save: blocks %u-%u written to the card in %.1f ms (stage %d)\n", (unsigned)address,
            (unsigned)(address + (nbytes + EEPROM_BLOCK_SIZE - 1) / EEPROM_BLOCK_SIZE - 1),
            (hh_host_ns() - t0) / 1e6, (int)hh_bk_map());
    return r;
}

#if defined(MP3)
s32 osEepromProbe(OSMesgQueue *mq) { (void)mq; return EEPROM_TYPE_16K; }
#else /* Q64 MM64 DRM */
s32 osEepromProbe(OSMesgQueue *mq) { (void)mq; return EEPROM_TYPE_4K; }
#endif

/* In a state, on purpose (not SAVESTATE_EXCLUDE): whether the game had read its save when the state
 * was made (hh_game_save_reapply). */
int hh_eeprom_game_read;

s32 osEepromLongRead(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes)
{
    (void)mq;
    if (address >= HH_EEP_BLOCKS || nbytes < 0 || (u32)address * EEPROM_BLOCK_SIZE + nbytes > sizeof(g_eeprom))
        return -1;
    memcpy(buffer, g_eeprom + address * EEPROM_BLOCK_SIZE, nbytes);
    hh_eeprom_game_read = 1;
    return 0;
}

s32 osEepromRead(OSMesgQueue *mq, u8 address, u8 *buffer)
{
    return osEepromLongRead(mq, address, buffer, EEPROM_BLOCK_SIZE);
}

s32 osEepromLongWrite(OSMesgQueue *mq, u8 address, u8 *buffer, int nbytes)
{
    (void)mq;
    if (address >= HH_EEP_BLOCKS || nbytes < 0 || (u32)address * EEPROM_BLOCK_SIZE + nbytes > sizeof(g_eeprom))
        return -1;
    memcpy(g_eeprom + address * EEPROM_BLOCK_SIZE, buffer, nbytes);
    return hh_eeprom_flush_timed(address, nbytes);
}

/* the recompiled game's EEPROM calls: the buffer is in N64 RAM */
s32 hh_eeprom_rw(int write, u32 address, u32 buf, int nbytes)
{
    u8 tmp[HH_EEP_BLOCKS * EEPROM_BLOCK_SIZE];
    if (address >= HH_EEP_BLOCKS || nbytes < 0 || address * EEPROM_BLOCK_SIZE + nbytes > sizeof(g_eeprom))
        return -1;
    if (write) {
        hh_xram_get(tmp, buf, (u32)nbytes);
        return osEepromLongWrite(NULL, (u8)address, tmp, nbytes);
    }
    osEepromLongRead(NULL, (u8)address, tmp, nbytes);
    hh_xram_put(buf, tmp, (u32)nbytes);
    return 0;
}

s32 osEepromWrite(OSMesgQueue *mq, u8 address, u8 *buffer)
{
    return osEepromLongWrite(mq, address, buffer, EEPROM_BLOCK_SIZE);
}

/* statefix A (kit k1.8: after a state load, every game thread parked). Banjo-Kazooie keeps its save files in RAM
 * and writes them to the EEPROM when the game saves; putting a newer card save back over an older state's copy is not
 * done yet (ALPHA): a state from before a game save holds the older files, as the N64 would after a reset. */
void hh_game_save_reapply(void) {}

/* ------------------------------------------------------------------------------------ */
/* audio interface: a 2-deep DMA FIFO playing at the DAC rate, in game time               */

#define HH_VI_NTSC_CLOCK 48681812u
static u32 g_ai_dacrate = 2208;
/* The N64's FIFO is 2 deep; here up to HH_AI_FIFO (round 19). Game time moves in event steps,
 * so after a 35-45 ms frame the audio thread mixes its 2-3 waiting frames at one instant and the
 * third found the FIFO full: osAiSetNextBuffer returned -1 and the frame never reached the card
 * (about 7% of the sound at 13 fps). The audio manager's frame sizing (osAiGetLength, the
 * current buffer's remainder) keeps production at the DAC rate either way. BK_AIFIFO=2: before. */
#define HH_AI_FIFO 8
static struct { u32 len; u64 start; } g_ai[HH_AI_FIFO];
static int g_ai_n, g_ai_depth SAVESTATE_EXCLUDE;
/* The end of the last buffer queued (game time), kept when the FIFO runs empty (round 19, the
 * user: sound "still skips every few seconds"). After a 35-70 ms frame the FIFO often ran dry in
 * game time; the next buffer started at `now`, so the idle gap was never made up and a level
 * produced 97-99% of the sound the card plays -- the card's cushion drained and refilled every
 * few seconds. A buffer that finds the FIFO empty now starts where the last one ended, up to
 * HH_AI_CATCHUP behind: osAiGetLength then reads it as (partly) played and the audio manager's
 * frame sizing mixes longer frames until the sound is back in step. A longer gap (a load, a
 * menu) starts at `now` as before. BK_AICATCHUP=0: always `now`. */
static u64 g_ai_end;
static int g_ai_catchup SAVESTATE_EXCLUDE = -1;
#define HH_AI_CATCHUP (HH_COUNT_HZ / 4)
u32 hh_ai_drops SAVESTATE_EXCLUDE; /* buffers refused (the FIFO full): each is a skip */
u64 hh_ai_samples SAVESTATE_EXCLUDE; /* stereo samples accepted, running total (the [plat] line) */

static u64 hh_ai_duration(u32 len)
{
    /* len/4 stereo samples, each dacrate VI-clock ticks, in 46.875 MHz counts */
    return (u64)(len / 4) * g_ai_dacrate * HH_COUNT_HZ / HH_VI_NTSC_CLOCK;
}

static void hh_ai_update(u64 now)
{
    while (g_ai_n > 0 && now >= g_ai[0].start + hh_ai_duration(g_ai[0].len)) {
        u64 end = g_ai[0].start + hh_ai_duration(g_ai[0].len);
        int i;
        for (i = 1; i < g_ai_n; i++)
            g_ai[i - 1] = g_ai[i];
        g_ai_n--;
        if (g_ai_n > 0 && g_ai[0].start < end)
            g_ai[0].start = end;
    }
}

s32 osAiSetFrequency(u32 frequency)
{
    f32 f = HH_VI_NTSC_CLOCK / (f32)frequency + .5f;
    u32 dacRate = (u32)f;
    if (dacRate < AI_MIN_DAC_RATE)
        return -1;
    g_ai_dacrate = dacRate;
    return HH_VI_NTSC_CLOCK / (s32)dacRate;
}

u32 osAiGetLength(void)
{
    u64 now = hh_os_now(), played;
    hh_ai_update(now);
    if (g_ai_n == 0 || now < g_ai[0].start)
        return g_ai_n ? g_ai[0].len : 0;
    played = (now - g_ai[0].start) * HH_VI_NTSC_CLOCK / ((u64)g_ai_dacrate * HH_COUNT_HZ) * 4;
    played &= ~7ull; /* the AI DMA moves 8-byte units */
    return played >= g_ai[0].len ? 0 : g_ai[0].len - (u32)played;
}

#if defined(WR64)
/* The bytes left to play in all the buffers queued: what Wave Race's audio driver sizes its next buffer from. On the
 * N64 at most one is queued when it looks, the same number then; after a slow frame its thread adds two or three at one
 * instant, and counting only the one playing makes each of them the longest (Pokemon Snap 0015: buffers refused, a skip
 * each). WR64_AILEN=0: the one playing, as before. */
u32 hh_ai_queued(void)
{
    static int on SAVESTATE_EXCLUDE = -1;
    u32 n = osAiGetLength();
    int i;
    if (on < 0) { const char *e = getenv(HH_ENV("AILEN")); on = !(e && e[0] == '0'); }
    for (i = 1; on && i < g_ai_n; i++)
        n += g_ai[i].len;
    return n;
}
#endif

s32 osAiSetNextBuffer(void *buf, u32 len)
{
    u64 now = hh_os_now();
    hh_ai_update(now);
#if defined(WR64)
    extern unsigned hh_audio_task_n(void);
    { /* WR64_AITRACE=<file> (tests): a line a buffer: the retrace, game time (ms), samples, buffers queued before it */
        static FILE *tr SAVESTATE_EXCLUDE;
        static int tried SAVESTATE_EXCLUDE;
        if (!tried) { const char *f = getenv(HH_ENV("AITRACE")); tried = 1; if (f) tr = fopen(f, "w"); }
        int stale = 0;
        if (tr) { /* the same sound as the last time this buffer was given (silence apart): not mixed again in between */
            static struct { u32 a, h; } seen[8] SAVESTATE_EXCLUDE;
            const u32 at = (u32)(uintptr_t)buf, *w = (const u32 *)hh_xa(at);
            u32 h = 0, any = 0, k;
            for (k = 0; k < 64; k++) { h = h * 31u + w[k]; any |= w[k]; }
            for (k = 0; k < 8 && seen[k].a != at && seen[k].a != 0; k++) ;
            if (k < 8) { stale = any && seen[k].a == at && seen[k].h == h; seen[k].a = at; seen[k].h = h; }
        }
        if (tr) fprintf(tr, "%u %.3f %u %d buf %08x tasks %u%s%s\n", (unsigned)hh_vicount, (double)now * 1000.0 / HH_COUNT_HZ, (unsigned)(len / 4),
                        g_ai_n, (unsigned)hh_xa((u32)(uintptr_t)buf), hh_audio_task_n(), stale ? " STALE" : "", g_ai_depth && g_ai_n == g_ai_depth ? " refused" : "");
    }
#endif
    if (g_ai_depth == 0) {
        const char *e = getenv(HH_ENV("AIFIFO"));
        g_ai_depth = e && atoi(e) >= 2 && atoi(e) <= HH_AI_FIFO ? atoi(e) : HH_AI_FIFO;
    }
    if (g_ai_n == g_ai_depth) {
        hh_ai_drops++; /* the PERF line's "aud ... drop" */
        return -1;
    }
    if (g_ai_catchup < 0)
        g_ai_catchup = !(getenv(HH_ENV("AICATCHUP")) && getenv(HH_ENV("AICATCHUP"))[0] == '0');
    g_ai[g_ai_n].len = len;
    if (g_ai_n > 0)
        g_ai[g_ai_n].start = g_ai[g_ai_n - 1].start + hh_ai_duration(g_ai[g_ai_n - 1].len);
    else if (g_ai_catchup && g_ai_end != 0 && g_ai_end < now && now - g_ai_end <= HH_AI_CATCHUP)
        g_ai[g_ai_n].start = g_ai_end; /* the FIFO ran dry: continue from where the sound left off */
    else
        g_ai[g_ai_n].start = now;
    g_ai_end = g_ai[g_ai_n].start + hh_ai_duration(len);
    g_ai_n++;
    hh_ai_samples += len / 4;
    { /* the samples in N64 order: each word holds left (high) and right (low) */
        static u32 out[0x2000];
        const u32 *in = (const u32 *)hh_xa((u32)(uintptr_t)buf);
        u32 i, n = len / 4 > 0x2000 ? 0x2000 : len / 4;
        for (i = 0; i < n; i++)
            out[i] = in[i] << 16 | in[i] >> 16;
        hh_plat_audio_out(out, n * 4, HH_VI_NTSC_CLOCK / g_ai_dacrate);
    }
    return 0;
}

/* ------------------------------------------------------------------------------------ */
/* video interface                                                                      */

static void *g_vi_cur_fb, *g_vi_next_fb;
OSViMode *hh_vi_mode;
int hh_vi_black = 1;
f32 hh_vi_xscale = 1.0f, hh_vi_yscale = 1.0f;
u32 hh_vi_features;

void osViSetMode(OSViMode *mode) { hh_vi_mode = mode; }
int hh_vi_black_game; /* the game's own osViBlack (the start value above is the boot's) */
void osViBlack(u8 active) { hh_vi_black = active; hh_vi_black_game = active; }
void osViSetSpecialFeatures(u32 func) { hh_vi_features = func; }
void osViSetXScale(f32 value) { hh_vi_xscale = value; }
void osViSetYScale(f32 value) { hh_vi_yscale = value; }
void osViRepeatLine(u8 active) { (void)active; }
void osViSwapBuffer(void *frameBufPtr) { g_vi_next_fb = frameBufPtr; }
void *osViGetCurrentFramebuffer(void) { return g_vi_cur_fb; }
void *osViGetNextFramebuffer(void) { return g_vi_next_fb; }

#if defined(MP3)
/* MP3_FTIME=<from>:<to>[,<from>:<to>...] (tests): the wall time per shown frame between two retraces, and the
 * render's part of it (the gfx tasks: interpreter and rasterizer), for each window in turn */
uint64_t hh_render_us_total;
static void hh_ftime(u32 vicount, int new_frame)
{
    static long from SAVESTATE_EXCLUDE = -2, to SAVESTATE_EXCLUDE;
    static const char *next SAVESTATE_EXCLUDE;
    static uint64_t t0 SAVESTATE_EXCLUDE, r0 SAVESTATE_EXCLUDE, c0 SAVESTATE_EXCLUDE;
    static unsigned n SAVESTATE_EXCLUDE;
    extern uint64_t port_time_us64(void);
    struct timespec ts;
    if (from == -2) {
        next = getenv(HH_ENV("FTIME"));
        from = -1;
    }
    if (from < 0 && next && strchr(next, ':')) {
        from = atol(next); to = atol(strchr(next, ':') + 1); t0 = 0;
        next = strchr(next, ',');
        if (next) next++;
    }
    if (from < 0 || (long)vicount < from) return;
    /* the process's CPU time too: what the frames cost whatever else the host runs (all threads, the second core's
     * worker included) */
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    const uint64_t cpu = (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
    if (t0 == 0) { t0 = port_time_us64(); r0 = hh_render_us_total; c0 = cpu; n = 0; return; }
    n += new_frame != 0;
    if ((long)vicount >= to && n > 0) {
        const double wall = (double)(port_time_us64() - t0) / 1000.0, rend = (double)(hh_render_us_total - r0) / 1000.0;
        printf("FTIME vi %ld-%u: %u frames, wall %.2f ms/frame, render %.2f ms/frame (%.0f%%), cpu %.2f ms/frame\n", from,
               (unsigned)vicount, n, wall / n, rend / n, wall > 0 ? 100.0 * rend / wall : 0.0, (double)(cpu - c0) / 1000.0 / n);
        fflush(stdout);
        from = -1;
    }
}

/* MP3_OVLTIME=1 (tests): at each change of the game's current overlay (the word at 0x800CE200: title, menus, boards,
 * each minigame), that scene's frames per second of retraces and its cost a frame (the process's CPU time, the
 * render's wall time), the mean and the worst second (60 retraces) */
static void hh_ovltime(u32 vicount, int new_frame)
{
    static int on SAVESTATE_EXCLUDE = -1;
    static u32 ovl SAVESTATE_EXCLUDE = 0xFFFFFFFF, v0 SAVESTATE_EXCLUDE, w0 SAVESTATE_EXCLUDE;
    static unsigned n SAVESTATE_EXCLUDE, wn SAVESTATE_EXCLUDE;
    static uint64_t c0 SAVESTATE_EXCLUDE, r0 SAVESTATE_EXCLUDE, wc0 SAVESTATE_EXCLUDE;
    static double worst SAVESTATE_EXCLUDE;
    struct timespec ts;
    if (on < 0) on = getenv(HH_ENV("OVLTIME")) && getenv(HH_ENV("OVLTIME"))[0] == '1';
    if (!on) return;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    const uint64_t cpu = (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
    const u32 cur = hh_rd32(0x800CE200);
    n += new_frame != 0;
    wn += new_frame != 0;
    if (vicount - w0 >= 60) {
        if (wn > 0 && (double)(cpu - wc0) / wn > worst) worst = (double)(cpu - wc0) / wn;
        w0 = vicount; wc0 = cpu; wn = 0;
    }
    if (cur != ovl) {
        if (ovl != 0xFFFFFFFF && n > 0 && vicount > v0)
            printf("OVLTIME ovl %02X vi %u-%u: %u frames (%.1f fps), cpu %.2f ms/frame (worst second %.2f), render %.2f ms/frame\n",
                   (unsigned)ovl, (unsigned)v0, (unsigned)vicount, n, 60.0 * n / (vicount - v0), (double)(cpu - c0) / 1000.0 / n,
                   worst / 1000.0, (double)(hh_render_us_total - r0) / 1000.0 / n);
        ovl = cur; v0 = vicount; n = 0; c0 = cpu; r0 = hh_render_us_total; worst = 0; w0 = vicount; wc0 = cpu; wn = 0;
    }
}

#endif
void hh_vi_retrace(u32 vicount)
{
    int new_frame = g_vi_next_fb != g_vi_cur_fb;
#if defined(MP3)
    hh_ftime(vicount, new_frame);
    hh_ovltime(vicount, new_frame);
    { extern void hh_pic_retrace(unsigned vicount, int new_frame); hh_pic_retrace(vicount, new_frame); }
#endif
    g_vi_cur_fb = g_vi_next_fb;
#if defined(MP3)
    { extern int gfx_present_vi; extern void gfx_present_fb(uint32_t fb, int new_frame);
      extern void gfx_vi_cpu_draw(uint32_t fb);
      if (gfx_present_vi) gfx_present_fb((uint32_t)(uintptr_t)g_vi_cur_fb, new_frame);
      else if (g_vi_cur_fb) gfx_vi_cpu_draw((uint32_t)(uintptr_t)g_vi_cur_fb); }
#else /* Q64 MM64 DRM */
    { extern void gfx_vi_cpu_draw(uint32_t fb); if (g_vi_cur_fb) gfx_vi_cpu_draw((uint32_t)(uintptr_t)g_vi_cur_fb); }
#endif
    hh_plat_vi(vicount, new_frame);
#if defined(Q64) || defined(MP3) || defined(MM64)
    { extern void hh_game_vi(unsigned vicount); hh_game_vi(vicount); } /* the game's own per-retrace work (hh_q64.c) */
#endif
}

/* ------------------------------------------------------------------------------------ */
/* RDP registers                                                                        */

void osDpSetStatus(u32 data) { (void)data; }
u32 osDpGetStatus(void) { return 0; } /* idle, not frozen */

s32 osDpSetNextBuffer(void *buf, u64 size)
{
    /* RDP-only (FIFO) tasks: the command list was already drawn with its RSP task */
    (void)buf; (void)size;
    hh_os_post_event(OS_EVENT_DP);
    return 0;
}

void osDpGetCounters(u32 *counters) { memset(counters, 0, 4 * sizeof(u32)); }
