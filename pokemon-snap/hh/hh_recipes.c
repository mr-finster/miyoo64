/* hh_recipes.c: the game's data, from the player's ROM, before anything runs.
 *
 * The shipped binary carries no game data: hh/tools/recipes.py zeroed every word the build took from the ROM
 * (display lists, vertices, textures, animation scripts, the tables the decomp keeps as N64 bytes) and wrote
 * snap.rcp beside it: spans of "the words at address A come from ROM offset R", one byte order per word. Here the
 * spans are replayed from the ROM in memory, and the result is checked against the CRC-32 the build took of the
 * original bytes: a different ROM, or a recipe from another build, stops the game with a message instead of
 * running it on wrong data.
 *
 * The file: 'SRCP', version 2, the build stamp of its binary, span count, word count, CRC-32, VPK0 stream count; per
 * stream (ROM offset, where its inflated bytes go after the ROM, their size); then per span (address, source offset,
 * words) and the words' byte orders, 4 bits each, padded to 4 bytes (recipes.py). The source is the ROM followed by
 * its VPK0 streams inflated with the game's own decoder (the main menu's and the intro's models and sprites).
 * A test binary linked with its data (build/hh-PLAT/snap.full) has no snap.full.rcp: then nothing is done.
 *
 * The recipe, the ROM (kept by hh_boot.c) and the inflated streams stay in memory after the start: an overlay the game
 * loads again gets its words from them once more (hh_recipes_replay, from hh_snap.c's snap_ovl_reset), so only the
 * words no recipe fills need a copy (hh_recipes_mark).
 *
 * SNAP_RECIPES=<path>: the recipe file (tests); default the executable's own path plus ".rcp" (snap.rcp). */
#include <ultra64.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/mman.h>
#include "hh_crc32.h"
#include "hh_romscreen.h"
#include "hh_ovl.h"
#include "savestate.h"

extern const unsigned int port_build_stamp;
void dmaDecodeVPK0(u16 *data, u32 size, void (*updateStream)(void), u8 *outBuffer); /* src/sys/dma.c */
static void no_refill(void) {} /* the whole stream is in memory */

/* native bytes from ROM bytes r0..r3, per order (recipes.py PERM) */
static const unsigned char kPerm[5][4] = { { 0, 1, 2, 3 }, { 3, 2, 1, 0 }, { 1, 0, 3, 2 }, { 1, 0, 2, 3 }, { 0, 1, 3, 2 } };

/* kept for hh_recipes_mark / hh_recipes_replay (process memory, never in a save state) */
static unsigned char *sSpans SAVESTATE_EXCLUDE, *sSpansEnd SAVESTATE_EXCLUDE; /* the spans, in the file's form */
static const u8 *sRom SAVESTATE_EXCLUDE;
static u32 sRomSize SAVESTATE_EXCLUDE;
static u8 *sStreams SAVESTATE_EXCLUDE;  /* the source past the ROM: the VPK0 streams inflated */
static u32 sSrcSize SAVESTATE_EXCLUDE;

/* the source's 4 bytes at o: the ROM, or the streams after it */
static const u8 *src_word(u32 o, u8 tmp[4])
{
    if (o + 4 <= sRomSize)
        return sRom + o;
    if (o >= sRomSize)
        return sStreams + (o - sRomSize);
    for (int i = 0; i < 4; i++)
        tmp[i] = o + i < sRomSize ? sRom[o + i] : sStreams[o + i - sRomSize];
    return tmp;
}

static unsigned char *next_span(unsigned char *p, unsigned int sp[3])
{
    memcpy(sp, p, 12);
    return p + 12 + (((sp[2] + 1) / 2 + 3) & ~3u);
}

void hh_recipes_mark(unsigned char *lo, unsigned char *hi, unsigned char *bits)
{
    unsigned char *p;
    unsigned int sp[3], k;
    for (p = sSpans; p != NULL && p < sSpansEnd;) {
        unsigned char *q = next_span(p, sp), *nib = p + 12, *dst = (unsigned char *)(uintptr_t)sp[0];
        if (dst < hi && dst + 4 * sp[2] > lo)
            for (k = 0; k < sp[2]; k++) {
                unsigned char *w = dst + 4 * k;
                size_t i;
                if (w < lo || w >= hi || ((nib[k >> 1] >> (4 * (k & 1))) & 15) == 15)
                    continue;
                i = (size_t)(w - lo) >> 2;
                bits[i >> 3] |= (unsigned char)(1u << (i & 7));
            }
        p = q;
    }
}

void hh_recipes_replay(unsigned char *lo, unsigned char *hi)
{
    unsigned char *p;
    unsigned int sp[3], k;
    u8 tmp[4];
    for (p = sSpans; p != NULL && p < sSpansEnd;) {
        unsigned char *q = next_span(p, sp), *nib = p + 12, *dst = (unsigned char *)(uintptr_t)sp[0];
        if (dst < hi && dst + 4 * sp[2] > lo)
            for (k = 0; k < sp[2]; k++) {
                unsigned o = (nib[k >> 1] >> (4 * (k & 1))) & 15;
                unsigned char *w = dst + 4 * k;
                const u8 *r;
                if (w < lo || w >= hi || o > 4)
                    continue;
                r = src_word(sp[1] + 4 * k, tmp);
                w[0] = r[kPerm[o][0]];
                w[1] = r[kPerm[o][1]];
                w[2] = r[kPerm[o][2]];
                w[3] = r[kPerm[o][3]];
            }
        p = q;
    }
}


static int fail(const char *l1, const char *l2)
{
    fprintf(stderr, "FATAL: %s %s\n", l1, l2);
    hh_romscreen_fail("snap.rcp", l1, l2, "Reinstall the zip, or check the ROM.");
    return -1;
}

static void unprotect(unsigned char *lo, unsigned char *hi)
{
    long pg = sysconf(_SC_PAGESIZE);
    uintptr_t a = (uintptr_t)lo & ~(uintptr_t)(pg - 1), b = ((uintptr_t)hi + pg - 1) & ~(uintptr_t)(pg - 1);
    /* .rodata shares the text segment's pages: writable for the fill, and executable for the code beside it */
    if (mprotect((void *)a, b - a, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
        fprintf(stderr, "[recipes] mprotect %08lx-%08lx: %s\n", (unsigned long)a, (unsigned long)b, strerror(errno));
}

int hh_recipes_apply(const u8 *rom, u32 romsize)
{
    char path[512];
    const char *e = getenv("SNAP_RECIPES");
    FILE *f;
    long n;
    unsigned char *buf, *p, *end;
    unsigned int hdr[7], i, crc = 0, words = 0;
    u32 srcsize = romsize;
    u8 tmp[4];
    unsigned char *lo = (unsigned char *)~(uintptr_t)0, *hi = NULL;

    if (e != NULL) {
        snprintf(path, sizeof(path), "%s", e);
    } else {
        ssize_t k = readlink("/proc/self/exe", path, sizeof(path) - 8);
        path[k > 0 ? k : 0] = 0;
        strcat(path, ".rcp"); /* snap -> snap.rcp; the test link snap.full has none */
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("[recipes] no %s: the binary carries its own data (a test build)\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(n > 0 ? (size_t)n : 1);
    if (buf == NULL || n < 28 || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return fail("The game's data table (snap.rcp)", "could not be read.");
    }
    fclose(f);
    memcpy(hdr, buf, sizeof(hdr));
    if (memcmp(buf, "SRCP", 4) != 0 || hdr[1] != 2)
        return fail("snap.rcp is not this port's", "data table.");
    if (hdr[2] != port_build_stamp)
        return fail("snap.rcp belongs to another build", "of the game.");
    end = buf + n;
    p = buf + 28;

    /* the source: the ROM, then its VPK0 streams inflated */
    if (p + 12 * hdr[6] > end)
        return fail("snap.rcp is cut short.", "");
    for (i = 0; i < hdr[6]; i++) {
        unsigned int st[3];
        memcpy(st, p + 12 * i, 12);
        if (st[1] + st[2] > srcsize)
            srcsize = st[1] + st[2];
    }
    sRom = rom;
    sRomSize = romsize;
    sSrcSize = srcsize;
    if (srcsize > romsize) { /* the streams' inflated bytes, after the ROM in the recipe's source */
        sStreams = calloc(1, srcsize - romsize + 16);
        if (sStreams == NULL)
            return fail("Not enough memory", "for the game's data.");
        for (i = 0; i < hdr[6]; i++) {
            unsigned int st[3];
            memcpy(st, p + 12 * i, 12);
            if (st[0] + 8 > romsize || (st[0] & 1) || memcmp(rom + st[0], "vpk0", 4) != 0 || st[1] < romsize ||
                ((u32)rom[st[0] + 4] << 24 | (u32)rom[st[0] + 5] << 16 | (u32)rom[st[0] + 6] << 8 | rom[st[0] + 7]) != st[2])
                return fail("The game's data does not match", "this ROM.");
            dmaDecodeVPK0((u16 *)(rom + st[0]), romsize - st[0], no_refill, sStreams + (st[1] - romsize));
        }
    }
    p += 12 * hdr[6];

    /* pass 1: the address range, so the pages can be made writable once */
    for (i = 0; i < hdr[3]; i++) {
        unsigned int sp[3];
        if (p + 12 > end)
            return fail("snap.rcp is cut short.", "");
        memcpy(sp, p, 12);
        if ((unsigned char *)(uintptr_t)sp[0] < lo) lo = (unsigned char *)(uintptr_t)sp[0];
        if ((unsigned char *)(uintptr_t)sp[0] + 4 * sp[2] > hi) hi = (unsigned char *)(uintptr_t)sp[0] + 4 * sp[2];
        p += 12 + (((sp[2] + 1) / 2 + 3) & ~3u);
    }
    if (hi != NULL)
        unprotect(lo, hi);

    /* pass 2: the words */
    p = buf + 28 + 12 * hdr[6];
    for (i = 0; i < hdr[3]; i++) {
        unsigned int sp[3], k;
        unsigned char *dst, *nib;
        memcpy(sp, p, 12);
        dst = (unsigned char *)(uintptr_t)sp[0];
        nib = p + 12;
        if (sp[1] > srcsize || 4 * sp[2] > srcsize - sp[1])
            return fail("snap.rcp reads past the end of the ROM.", "");
        for (k = 0; k < sp[2]; k++) {
            unsigned o = (nib[k >> 1] >> (4 * (k & 1))) & 15;
            const u8 *r;
            if (o == 15)
                continue;
            if (o > 4)
                return fail("snap.rcp has an unknown byte order.", "");
            r = src_word(sp[1] + 4 * k, tmp);
            dst[4 * k + 0] = r[kPerm[o][0]];
            dst[4 * k + 1] = r[kPerm[o][1]];
            dst[4 * k + 2] = r[kPerm[o][2]];
            dst[4 * k + 3] = r[kPerm[o][3]];
            crc = hh_crc32(crc, dst + 4 * k, 4);
            words++;
        }
        p += 12 + (((sp[2] + 1) / 2 + 3) & ~3u);
    }
    sSpans = buf + 28 + 12 * hdr[6]; /* kept: hh_recipes_replay (buf is never freed) */
    sSpansEnd = end;
    if (words != hdr[4] || crc != hdr[5]) {
        fprintf(stderr, "[recipes] %u words, CRC %08x; the build had %u words, CRC %08x\n", words, crc, hdr[4], hdr[5]);
        return fail("The game's data does not match", "this ROM.");
    }
    printf("[recipes] %u spans, %u words (%u KB) of game data from the ROM, CRC %08x\n", hdr[3], words, words >> 8, crc);
    return 0;
}
