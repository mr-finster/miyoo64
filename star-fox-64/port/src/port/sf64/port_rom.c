/**
 * The port's "cartridge": sf64.rom, an image with the decompressed ROM's
 * layout in which every asset bank has been replaced by the port's own build
 * of it (native byte order, same size and symbol addresses as the N64 bank --
 * tools/handheld/make_portrom.py on the desktop, the first-boot builder on the
 * device). Audio and everything else keep the ROM's bytes.
 *
 * Because the layout is the decompressed ROM's, the game's own DMA table and
 * its *_ROM_START symbols (rom_syms.ld) are file offsets here, and every PI
 * DMA (Lib_DmaRead, the audio loader's osEPiStartDma) is a memcpy out of a
 * read-only mapping: page cache the kernel can drop, never counted as heap.
 *
 * The image is never in the game folder: it is built from the player's ROM.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <ultra64.h>
#include "port.h"
#include "savestate.h"
#if defined(VERSION_EU) && defined(TARGET_HANDHELD)
#include "sf64dma.h"
#include "sf64audio.h"

/* EU rev 0's DMA segment contains 75 entries followed by 26 zero slots.
 * This is process-lifetime ROM metadata, not game state. */
enum { EU_DMA_OFFSET = 0xE0570, EU_DMA_ENTRIES = 75, EU_DMA_SLOTS = 101 };
DmaEntry gDmaTable[EU_DMA_SLOTS] SAVESTATE_EXCLUDE;

static u32 dma_be32(const u8* p) {
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}
static u16 rom_be16(const u8* p) { return (u16)((u16)p[0] << 8 | p[1]); }

/* EU audio table headers and entries are big-endian in the verified image.
 * A zero-sized entry is an index alias; other entries must stay inside their
 * corresponding audio DMA segment. */
static int port_eu_audio_table(const u8* image, size_t size, u32 offset, u32 count,
                               unsigned dma, AudioTable* table) {
    const u8* p;
    u32 i, segment_size;
    if (offset > size || (count + 1u) * 16u > size - offset) return 0;
    p = image + offset;
    if (rom_be16(p) != count) return 0;
    segment_size = (u32)((uintptr_t)gDmaTable[dma].pRom.end - (uintptr_t)gDmaTable[dma].pRom.start);
    for (i = 0; i < count; i++) {
        const u8* e = p + 16u * (i + 1u);
        u32 start = dma_be32(e), length = dma_be32(e + 4);
        if (length ? (start > segment_size || length > segment_size - start) : start >= count) return 0;
    }
    table->base.numEntries = (s16)rom_be16(p);
    table->base.medium = (s16)rom_be16(p + 2);
    table->base.romAddr = (uintptr_t)dma_be32(p + 4);
    memcpy(table->base.pad, p + 8, sizeof(table->base.pad));
    for (i = 0; i < count; i++) {
        const u8* e = p + 16u * (i + 1u);
        AudioTableEntry* dst = &table->entries[i];
        dst->romAddr = (uintptr_t)dma_be32(e);
        dst->size = dma_be32(e + 4);
        dst->medium = (s8)e[8]; dst->cachePolicy = (s8)e[9];
        dst->shortData1 = (s16)rom_be16(e + 10);
        dst->shortData2 = (s16)rom_be16(e + 12);
        dst->shortData3 = (s16)rom_be16(e + 14);
    }
    return 1;
}

static int port_eu_audio_tables_init(const u8* image, size_t size) {
    const u32 offset = 0xC53E0u, bytes = 288u;
    unsigned i, j;
    if (offset > size || bytes > size - offset) return 0;
    for (i = 0; i < 67; i++) {
        u32 pos = rom_be16(image + offset + i * 2u), count;
        if (pos >= bytes) return 0;
        count = image[offset + pos];
        if (count > bytes - pos - 1u) return 0;
        for (j = 0; j < count; j++) if (image[offset + pos + 1u + j] >= 34) return 0;
    }
    if (!port_eu_audio_table(image, size, 0xC4D20u, 4, 5, (AudioTable*)&gSampleBankTableInit) ||
        !port_eu_audio_table(image, size, 0xC4D70u, 67, 3, (AudioTable*)&gSeqTableInit) ||
        !port_eu_audio_table(image, size, 0xC51B0u, 34, 4, (AudioTable*)&gSoundFontTableInit)) return 0;
    memcpy(gSeqFontTableInit, image + offset, bytes);
    return 1;
}

extern ReverbSettings sCoTrReverbSettings[2];
extern ReverbSettings sMeReverbSettings[2];
extern ReverbSettings sTiReverbSettings[2];
extern ReverbSettings sSxReverbSettings[2];
extern ReverbSettings sZoReverbSettings[2];
extern ReverbSettings sA6ReverbSettings[2];
extern ReverbSettings sVeReverbSettings[2];
extern ReverbSettings sSyReverbSettings[2];
extern ReverbSettings sFoReverbSettings[2];
extern ReverbSettings sSoReverbSettings[2];
extern ReverbSettings sBoReverbSettings[2];
extern ReverbSettings sKaReverbSettings[2];
extern ReverbSettings sAqReverbSettings[2];
extern ReverbSettings sSzReverbSettings[2];
extern ReverbSettings sMaReverbSettings[2];
extern ReverbSettings sAndReverbSettings[3];
extern ReverbSettings sVsReverbSettings[2];
extern ReverbSettings sVsLastReverbSettings[2];
extern ReverbSettings sSpec18ReverbSettings[2];
extern ReverbSettings sSpec19ReverbSettings[2];
extern ReverbSettings sSpec20ReverbSettings[2];
extern ReverbSettings sSpec21ReverbSettings[2];
extern ReverbSettings sOpeningReverbSettings[2];
extern ReverbSettings sTitleReverbSettings[2];
extern ReverbSettings sMapReverbSettings[2];
extern ReverbSettings sGameOverReverbSettings[2];
extern ReverbSettings sSpec26ReverbSettings[2];
extern ReverbSettings sEndingReverbSettings[2];
extern ReverbSettings D_800C76A8[4];
extern f32 D_menu_801AF1BC, D_menu_801AF1C0, D_menu_801AF1C4, D_menu_801AF1C8;
extern f32 D_menu_801AF1CC, D_menu_801AF1D0, D_menu_801AF1D4, D_menu_801AF1D8;

/* EU menu data D_menu_801B4F28..44: BE IEEE-754 floats. */
static void port_eu_menu_constants(const u8* image) {
    f32* positions[] = { &D_menu_801AF1BC, &D_menu_801AF1C0, &D_menu_801AF1C4, &D_menu_801AF1C8,
                         &D_menu_801AF1CC, &D_menu_801AF1D0, &D_menu_801AF1D4, &D_menu_801AF1D8 };
    unsigned i;
    for (i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
        u32 bits = dma_be32(image + 0xEE6398u + i * 4u);
        memcpy(positions[i], &bits, sizeof(bits));
    }
}

/* EU rev 0 main's original eight-byte ReverbSettings records contain two
 * bytes followed by three BE u16s. Populate before audio initialization. */
static int port_eu_constants_init(const u8* image, size_t size) {
    struct ReverbSource { u32 offset, count; ReverbSettings* dst; };
    const struct ReverbSource rev[] = {
        { 0xC8C60, 2, sCoTrReverbSettings },
        { 0xC8C70, 2, sMeReverbSettings },
        { 0xC8C80, 2, sTiReverbSettings },
        { 0xC8C90, 2, sSxReverbSettings },
        { 0xC8CA0, 2, sZoReverbSettings },
        { 0xC8CB0, 2, sA6ReverbSettings },
        { 0xC8CC0, 2, sVeReverbSettings },
        { 0xC8CD0, 2, sSyReverbSettings },
        { 0xC8CE0, 2, sFoReverbSettings },
        { 0xC8CF0, 2, sSoReverbSettings },
        { 0xC8D00, 2, sBoReverbSettings },
        { 0xC8D10, 2, sKaReverbSettings },
        { 0xC8D20, 2, sAqReverbSettings },
        { 0xC8D30, 2, sSzReverbSettings },
        { 0xC8D40, 2, sMaReverbSettings },
        { 0xC8D50, 3, sAndReverbSettings },
        { 0xC8D68, 2, sVsReverbSettings },
        { 0xC8D78, 2, sVsLastReverbSettings },
        { 0xC8D88, 2, sSpec18ReverbSettings },
        { 0xC8D98, 2, sSpec19ReverbSettings },
        { 0xC8DA8, 2, sSpec20ReverbSettings },
        { 0xC8DB8, 2, sSpec21ReverbSettings },
        { 0xC8DC8, 2, sOpeningReverbSettings },
        { 0xC8DD8, 2, sTitleReverbSettings },
        { 0xC8DE8, 2, sMapReverbSettings },
        { 0xC8DF8, 2, sGameOverReverbSettings },
        { 0xC8E08, 2, sSpec26ReverbSettings },
        { 0xC8E18, 2, sEndingReverbSettings },
        { 0xC8E28, 4, D_800C76A8 },
    };
    unsigned i, j;
    if (size < 0xEE63B8u) return 0;
    for (i = 0; i < sizeof(rev) / sizeof(rev[0]); i++) {
        for (j = 0; j < rev[i].count; j++) {
            const u8* p = image + rev[i].offset + j * 8u;
            ReverbSettings* dst = &rev[i].dst[j];
            dst->downsampleRate = p[0]; dst->windowSize = p[1];
            dst->decayRatio = (u16)((u16)p[2] << 8 | p[3]);
            dst->leakRtL = (u16)((u16)p[4] << 8 | p[5]);
            dst->leakLtR = (u16)((u16)p[6] << 8 | p[7]);
        }
    }
    port_eu_menu_constants(image);
    return 1;
}

/* The validated image builder rewrites the cartridge table to uncompressed
 * VROM offsets. Reject a truncated or inconsistent table before game init. */
static int port_eu_dma_init(const u8* image, size_t size) {
    u32 previous_end = 0;
    unsigned i;
    if (size < EU_DMA_OFFSET + EU_DMA_SLOTS * 16u) return 0;
    for (i = 0; i < EU_DMA_SLOTS; i++) {
        const u8* p = image + EU_DMA_OFFSET + i * 16u;
        u32 v = dma_be32(p), start = dma_be32(p + 4), end = dma_be32(p + 8), flag = dma_be32(p + 12);
        if (i < EU_DMA_ENTRIES) {
            if (v != start || start != previous_end || end <= start || end > size || flag != 0) return 0;
            previous_end = end;
        } else if (v || start || end || flag) return 0;
    }
    if (previous_end != size) return 0;
    for (i = 0; i < EU_DMA_SLOTS; i++) {
        const u8* p = image + EU_DMA_OFFSET + i * 16u;
        gDmaTable[i].vRomAddress = (void*)(uintptr_t)dma_be32(p);
        gDmaTable[i].pRom.start = (void*)(uintptr_t)dma_be32(p + 4);
        gDmaTable[i].pRom.end = (void*)(uintptr_t)dma_be32(p + 8);
        gDmaTable[i].compFlag = dma_be32(p + 12);
    }
    port_log_always("port_rom: EU DMA table loaded and validated (%u slots)\n", EU_DMA_SLOTS);
    return 1;
}
#endif

static const u8* sRom SAVESTATE_EXCLUDE;   /* mapping: process lifetime, never saved */
static size_t sRomSize SAVESTATE_EXCLUDE;

int port_rom_open(void) {
    const char* path = getenv("SF64_ROM");
    struct stat st;
    int fd;

    if (path == NULL || path[0] == '\0') {
        path = port_save_path("sf64.rom");
    }
    fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < 0x100000) {
        port_log_always("port_rom: cannot open %s\n", path);
        if (fd >= 0) close(fd);
        return 0;
    }
    sRom = mmap(NULL, (size_t) st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (sRom == MAP_FAILED) {
        sRom = NULL;
        port_log_always("port_rom: mmap %s failed\n", path);
        return 0;
    }
    sRomSize = (size_t) st.st_size;
    { /* a device-built image ends in a trailer (port_romimage.c): not ROM space */
        extern u32 port_romimage_payload_size(u32 file_size, const u8* tail);
        const u32 payload = port_romimage_payload_size((u32) sRomSize, sRom + sRomSize - 24);
        if (payload != 0) sRomSize = payload;
    }
#if defined(VERSION_EU) && defined(TARGET_HANDHELD)
    if (!port_eu_dma_init(sRom, sRomSize)) {
        port_log_always("port_rom: invalid EU DMA table in %s\n", path);
        munmap((void*)sRom, (size_t)st.st_size);
        sRom = NULL;
        sRomSize = 0;
        return 0;
    }
    if (!port_eu_audio_tables_init(sRom, sRomSize)) {
        port_log_always("port_rom: invalid EU audio tables in %s\n", path);
        munmap((void*)sRom, (size_t)st.st_size);
        sRom = NULL;
        sRomSize = 0;
        return 0;
    }
    if (!port_eu_constants_init(sRom, sRomSize)) {
        port_log_always("port_rom: EU audio or menu data is truncated\n");
        munmap((void*)sRom, (size_t)st.st_size);
        sRom = NULL;
        sRomSize = 0;
        return 0;
    }
#endif
    port_log("port_rom: %s, %u bytes\n", path, (unsigned) sRomSize);
    return 1;
}

void port_rom_read(uintptr_t romAddr, void* dst, size_t size) {
    if (sRom == NULL || romAddr >= sRomSize || size > sRomSize - romAddr) {
        port_log_always("port_rom: read %08X+%X outside the image (%X)\n", (unsigned) romAddr, (unsigned) size,
                        (unsigned) sRomSize);
        memset(dst, 0, size);
        return;
    }
    memcpy(dst, sRom + romAddr, size);
}

#if defined(VERSION_EU)
/* The mapping stays valid for the process lifetime; radio setup reads its
 * unmodified EU message segments after the image is opened. */
const u8* port_rom_view(size_t* length) {
    if (length) *length = sRomSize;
    return sRom;
}
#if defined(TARGET_HANDHELD)
/* The menu overlay clears its BSS on every load. */
void port_eu_menu_constants_reload(void) {
    if (sRom && sRomSize >= 0xEE63B8u) port_eu_menu_constants(sRom);
}
#endif
#endif
