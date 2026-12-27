/* hh_d64_data.c: Doom 64's data, made once from the player's ROM and read from the data folder after that.
 *
 * First start (hh_boot.c, after hh_card.c found and checked the USA 1.0 ROM): the four files the N64 build links in
 * as raw segments are cut out of the ROM and converted for a little-endian CPU:
 *   doom64.wad  the IWAD with every lump decompressed (the Jaguar and D64 LZ codings) and its big-endian headers
 *               (sprites, textures, screens, palettes, demos) in host order. Pixel data and palettes stay as the RDP
 *               reads them (N64 byte order: the renderer reads textures as the N64 does). Map lumps are little-endian
 *               already (the N64 code swaps them with LONGSWAP/LITTLESHORT, a no-op here).
 *   doom64.wmd  the WESS module: header, patch group, patches, patchmaps, sample infos, loops and ADPCM books in host
 *               order (the libultra synthesizer reads books and loop states as host s16).
 *   doom64.wsd  the WESS sequences: header, sequence table, track headers and label lists in host order (the track
 *               streams are bytes, read low byte first by the sequencer on both CPUs).
 *   doom64.wdd  the sample data: ADPCM frames (bytes) as they are.
 *   data.ok     the format stamp below: a changed converter rebuilds the files at the next start.
 * The ROM copy is not needed afterwards and is removed (hh_card.c keeps none once data.ok is there).
 *
 * Run time: the game still reads its data through the PI at the addresses of its link symbols. They are set
 * (hh_doom64.c) to the windows 0x10000000 (wad), 0x20000000 (wmd), 0x30000000 (wsd) and 0x40000000 (wdd), and
 * hh_rom_read (hh_hw.c) reads those from the files, mapped here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "hh_romscreen.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (kit) */

#define D64_DATA_STAMP "doom64-data 4"

/* USA 1.0 (dm64ex.c's table) */
#define ROM_WAD_OFF 0x63D10
#define ROM_WAD_LEN 0x5D18B0
#define ROM_WMD_OFF 0x6355C0
#define ROM_WMD_LEN 0xB9E0
#define ROM_WSD_OFF 0x640FA0
#define ROM_WSD_LEN 0x142F8
#define ROM_WDD_OFF 0x6552A0
#define ROM_WDD_LEN 0x1716C4
#define WDD_PAD 0x1000

static const char *const kNames[4] = { "doom64.wad", "doom64.wmd", "doom64.wsd", "doom64.wdd" };

void hh_DecodeD64(unsigned char *input, unsigned char *output);
int hh_d64_GetOutputSize(void);

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static void sw16(uint8_t *p) { uint16_t v = be16(p); memcpy(p, &v, 2); }
static void sw32(uint8_t *p) { uint32_t v = be32(p); memcpy(p, &v, 4); }
static void sw16n(uint8_t *p, int n) { while (n-- > 0) { sw16(p); p += 2; } }
static void sw32n(uint8_t *p, int n) { while (n-- > 0) { sw32(p); p += 4; } }

/* the Jaguar LZ (decodes.c DecodeJaguar), bounded: the bytes written, or -1 past out_len */
static int jag_decode(const uint8_t *in, const uint8_t *in_end, uint8_t *out, int out_len)
{
    int getid = 0, idbyte = 0, n = 0;
    for (;;) {
        if (in >= in_end) return -1;
        if (!getid) idbyte = *in++;
        getid = (getid + 1) & 7;
        if (idbyte & 1) {
            int pos, len, i;
            if (in + 1 >= in_end) return -1;
            pos = (in[0] << 4) | (in[1] >> 4);
            len = (in[1] & 0xF) + 1;
            in += 2;
            if (len == 1) break;
            if (pos + 1 > n || n + len > out_len) return -1;
            for (i = 0; i < len; i++, n++) out[n] = out[n - pos - 1];
        } else {
            if (n >= out_len) return -1;
            out[n++] = *in++;
        }
        idbyte >>= 1;
    }
    return n;
}

/* ------------------------------------------------------------------------------------ */
/* the WAD */

typedef struct { int32_t filepos, size; char name[8]; } lump_t;

static int lump_is(const lump_t *l, const char *name)
{
    char n[9];
    memcpy(n, l->name, 8);
    n[8] = 0;
    n[0] &= 0x7F;
    return strcmp(n, name) == 0;
}

static uint8_t *wad_convert(const uint8_t *wad, uint32_t wad_len, uint32_t *out_len, char *err, size_t errlen)
{
    int32_t numlumps = (int32_t)le32(wad + 4), infoofs = (int32_t)le32(wad + 8), i;
    int32_t s_start = -1, s_end = -1, t_start = -1, t_end = -1;
    lump_t *dir, *ndir;
    uint8_t *out;
    uint32_t cap, pos;
    if (memcmp(wad, "IWAD", 4) != 0 || numlumps <= 0 || infoofs <= 0 || (uint32_t)infoofs + numlumps * 16u > wad_len) {
        snprintf(err, errlen, "the IWAD header is not Doom 64's");
        return NULL;
    }
    dir = malloc(numlumps * sizeof(lump_t));
    ndir = malloc(numlumps * sizeof(lump_t));
    memcpy(dir, wad + infoofs, numlumps * sizeof(lump_t));
    for (i = 0; i < numlumps; i++) {
        if (lump_is(&dir[i], "S_START")) s_start = i;
        if (lump_is(&dir[i], "S_END")) s_end = i;
        if (lump_is(&dir[i], "T_START")) t_start = i;
        if (lump_is(&dir[i], "T_END")) t_end = i;
    }
    if (s_start < 0 || s_end < 0 || t_start < 0 || t_end < 0) {
        snprintf(err, errlen, "the IWAD's sprite/texture markers are missing");
        free(dir); free(ndir);
        return NULL;
    }
    cap = 16u << 20;
    out = malloc(cap);
    pos = 16;
    for (i = 0; i < numlumps; i++) {
        lump_t *l = &dir[i];
        int compressed = (l->name[0] & 0x80) != 0;
        int32_t size = l->size;
        uint8_t *dst;
        char name[9];
        memcpy(name, l->name, 8);
        name[8] = 0;
        name[0] &= 0x7F;
        if (size < 0 || l->filepos < 0 || (uint32_t)l->filepos > wad_len) {
            snprintf(err, errlen, "lump %d (%s) is out of range", (int)i, name);
            free(dir); free(ndir); free(out);
            return NULL;
        }
        while (pos + (uint32_t)size + 64 > cap) {
            cap *= 2;
            out = realloc(out, cap);
        }
        dst = out + pos;
        if (compressed) {
            const uint8_t *src = wad + l->filepos;
            int32_t clen = dir[i + 1].filepos - l->filepos;
            int d64 = (i > t_start && i < t_end) || strncmp(name, "MAP", 3) == 0 || strncmp(name, "DEMO", 4) == 0;
            if (d64) {
                /* the decoder reads past the end of its input in its last bit buffer: a padded copy */
                uint8_t *tmp = calloc(1, clen + 64);
                uint8_t *big = malloc(size + 4096);
                memcpy(tmp, src, clen);
                hh_DecodeD64(tmp, big);
                if (hh_d64_GetOutputSize() != size) {
                    snprintf(err, errlen, "lump %s decodes to %d bytes, not %d", name, hh_d64_GetOutputSize(), (int)size);
                    free(tmp); free(big); free(dir); free(ndir); free(out);
                    return NULL;
                }
                memcpy(dst, big, size);
                free(tmp);
                free(big);
            } else {
                int n = jag_decode(src, wad + wad_len, dst, size);
                if (n != size) {
                    snprintf(err, errlen, "lump %s decodes to %d bytes, not %d", name, n, (int)size);
                    free(dir); free(ndir); free(out);
                    return NULL;
                }
            }
        } else {
            memcpy(dst, wad + l->filepos, size);
        }
        /* the big-endian headers to host order */
        if (size >= 8) {
            int head16 = 0, head8 = 0;
            if (i > s_start && i < s_end)
            {
                if (strncmp(name, "PAL", 3) == 0) head8 = 1; else head16 = 1;
            }
            else if (i > t_start && i < t_end)
                head8 = 1; /* textureN64_t */
            else if (!strcmp(name, "SFONT") || !strcmp(name, "STATUS") || !strcmp(name, "SPACE") ||
                     !strncmp(name, "MOUNT", 5))
                head16 = 1; /* spriteN64_t */
            else if (!strcmp(name, "SYMBOLS") || !strcmp(name, "USLEGAL") || !strcmp(name, "TITLE") ||
                     !strcmp(name, "EVIL") || !strncmp(name, "IDCRED", 6) || !strncmp(name, "WMSCRED", 7) ||
                     !strcmp(name, "FINAL") || !strcmp(name, "FIRE") || !strcmp(name, "CLOUD"))
                head8 = 1; /* gfxN64_t, and the skies' 8-byte headers */
            else if (!strncmp(name, "DEMO", 4))
                sw32n(dst, size / 4); /* the recorded pad words */
            if (head16 && size >= 16) sw16n(dst, 8);
            if (head8) sw16n(dst, 4);
        }
        ndir[i] = *l;
        ndir[i].name[0] &= 0x7F;
        ndir[i].filepos = (int32_t)pos;
        pos += ((uint32_t)size + 7) & ~7u;
    }
    /* markers at the end keep their place: filepos of a marker is where the next lump starts */
    memcpy(out, "IWAD", 4);
    memcpy(out + 4, &numlumps, 4);
    memcpy(out + 8, &pos, 4);
    memset(out + 12, 0, 4);
    if (pos + numlumps * sizeof(lump_t) > cap) out = realloc(out, pos + numlumps * sizeof(lump_t));
    memcpy(out + pos, ndir, numlumps * sizeof(lump_t));
    *out_len = pos + numlumps * sizeof(lump_t);
    free(dir);
    free(ndir);
    return out;
}

/* ------------------------------------------------------------------------------------ */
/* the WESS module (wessarc.h layouts; n64cmd.c N64_DriverInit walks the data the same way) */

static uint8_t *wmd_convert(const uint8_t *src, uint32_t len, char *err, size_t errlen)
{
    uint8_t *m = malloc(len), *d;
    uint32_t data_size, extra, o;
    unsigned patches, patchmaps, patchinfo, drummaps, i, raw, adpcm;
    memcpy(m, src, len);
    if (memcmp(m, "SN64", 4) != 0 || be32(m + 4) != 2 || m[16] != 0) {
        snprintf(err, errlen, "the WESS module is not the expected one");
        free(m);
        return NULL;
    }
    data_size = be32(m + 24);
    /* module_header: id, version, pad1 (words), pad2, sequences (halves), 4 bytes, compress_size, data_size, pad6 */
    sw32n(m, 3); sw16n(m + 12, 2); sw32n(m + 20, 3);
    /* patch_group_header (24 bytes at 32): load_flags, 8 halves, extra_data_size */
    d = m + 32;
    patches = be16(d + 4); patchmaps = be16(d + 8); patchinfo = be16(d + 12); drummaps = be16(d + 16);
    extra = be32(d + 20);
    if (be16(d + 6) != 4 || be16(d + 10) != 20 || be16(d + 14) != 24 || 56 + data_size > len) {
        snprintf(err, errlen, "the WESS patch group has an unexpected layout");
        free(m);
        return NULL;
    }
    sw32(d); sw16n(d + 4, 8); sw32(d + 20);
    d = m + 56; /* the data: 8-aligned in memory, so the offsets below are the N64's */
    o = 0;
    for (i = 0; i < patches; i++, o += 4) sw16(d + o + 2);
    o = (o + 7) & ~7u;
    for (i = 0; i < patchmaps; i++, o += 20) sw16n(d + o + 10, 4);
    o = (o + 7) & ~7u;
    for (i = 0; i < patchinfo; i++, o += 24) { sw32n(d + o, 2); sw32n(d + o + 12, 3); }
    o = (o + 7) & ~7u;
    o += drummaps * 4; /* none in Doom 64 */
    o = (o + 7) & ~7u;
    raw = be16(d + o + 2);
    adpcm = be16(d + o + 4);
    sw16n(d + o, 4);
    o += 8;
    for (i = 0; i < raw; i++, o += 16) sw32n(d + o, 4);
    for (i = 0; i < adpcm; i++, o += 48) { sw32n(d + o, 3); sw16n(d + o + 12, 16); sw32(d + o + 44); }
    for (i = 0; i < patchinfo; i++, o += 264) { sw32n(d + o, 2); sw16n(d + o + 8, 128); }
    if (o > data_size) {
        snprintf(err, errlen, "the WESS data runs past its size (%u > %u, extra %u)", o, data_size, extra);
        free(m);
        return NULL;
    }
    return m;
}

/* the WESS sequences: module_header, then per sequence a sequence_data {u16 tracks, u16 decomp_type, u32
 * trkinfolength, u32 fileposition, a pointer slot}, the track infos from after the table (seqload.c:
 * seq_loader_offset = the header's data_size + 32) */
static uint8_t *wsd_convert(const uint8_t *src, uint32_t len, char *err, size_t errlen)
{
    uint8_t *m = malloc(len), *t;
    unsigned nseq, s, base;
    memcpy(m, src, len);
    if (memcmp(m, "SSEQ", 4) != 0 || be32(m + 4) != 2) {
        snprintf(err, errlen, "the WESS sequences are not the expected ones");
        free(m);
        return NULL;
    }
    nseq = be16(m + 14);
    base = 32 + be32(m + 24);
    if (m[16] != 0 || nseq * 16 > base - 32) {
        snprintf(err, errlen, "the WESS sequence table has an unexpected layout");
        free(m);
        return NULL;
    }
    sw32n(m, 3); sw16n(m + 12, 2); sw32n(m + 20, 3);
    for (s = 0; s < nseq; s++) {
        uint8_t *h = m + 32 + s * 16;
        unsigned tracks = be16(h), decomp = be16(h + 2), info = be32(h + 4), fpos = be32(h + 8), k, o;
        if (decomp != 0 || base + fpos + info > len) {
            snprintf(err, errlen, "sequence %u is compressed or out of range", s);
            free(m);
            return NULL;
        }
        sw16n(h, 2); sw32n(h + 4, 2);
        t = m + base + fpos;
        o = 0;
        for (k = 0; k < tracks; k++) {
            /* track_header: 4 bytes... u16 initpatchnum (2), u16 initpitch_cntrl (4), bytes 6-9, u16 initppq (10),
             * u16 initqpm (12), u16 labellist_count (14), u32 data_size (16) */
            uint8_t *th = t + o;
            unsigned labels = be16(th + 14), dsize = be32(th + 16);
            sw16n(th + 2, 2); sw16n(th + 10, 3); sw32(th + 16);
            sw32n(th + 20, labels);
            o += 20 + labels * 4 + dsize;
            if (o > info) {
                snprintf(err, errlen, "sequence %u's tracks run past its size", s);
                free(m);
                return NULL;
            }
        }
    }
    return m;
}

/* ------------------------------------------------------------------------------------ */

static int write_file(const char *dir, const char *name, const void *p, uint32_t n)
{
    char path[600], tmp[620];
    FILE *f;
    int ok;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (f == NULL) return 0;
    ok = fwrite(p, 1, n, f) == n;
    ok = fflush(f) == 0 && ok;
    ok = fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    ok = ok && rename(tmp, path) == 0;
    if (!ok) remove(tmp);
    return ok;
}

/* the files are there and from this converter */
int hh_d64_data_ok(const char *dir)
{
    char path[600], line[64] = { 0 };
    FILE *f;
    struct stat st;
    int i;
    snprintf(path, sizeof(path), "%s/data.ok", dir);
    f = fopen(path, "r");
    if (f == NULL) return 0;
    if (fgets(line, sizeof(line), f) == NULL) line[0] = 0;
    fclose(f);
    if (strncmp(line, D64_DATA_STAMP, strlen(D64_DATA_STAMP)) != 0) return 0;
    for (i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "%s/%s", dir, kNames[i]);
        if (stat(path, &st) != 0 || st.st_size < 1024) return 0;
    }
    return 1;
}

/* rom: the checked ROM in z64 order. Fails on the screen (hh_romscreen_fail) and exits. */
void hh_d64_extract(const uint8_t *rom, uint32_t rom_len, const char *dir)
{
    char err[160] = { 0 }, path[600];
    uint8_t *wad, *wmd, *wsd, *wdd;
    uint32_t wad_len;
    const char *what = NULL;
    printf("[data] first start: building the game data from the ROM in %s\n", dir);
    snprintf(path, sizeof(path), "%s/data.ok", dir);
    remove(path);
    if (rom_len < ROM_WDD_OFF + ROM_WDD_LEN)
        hh_romscreen_fail(NULL, "The ROM is too short.", "", "");
    hh_romscreen_fill_begin();
    hh_romscreen_fill("Unpacking the WAD", 5);
    wad = wad_convert(rom + ROM_WAD_OFF, ROM_WAD_LEN, &wad_len, err, sizeof(err));
    if (wad == NULL) what = "WAD";
    hh_romscreen_fill("Converting the sound", 60);
    wmd = what ? NULL : wmd_convert(rom + ROM_WMD_OFF, ROM_WMD_LEN, err, sizeof(err));
    if (!what && wmd == NULL) what = "sound bank";
    wsd = what ? NULL : wsd_convert(rom + ROM_WSD_OFF, ROM_WSD_LEN, err, sizeof(err));
    if (!what && wsd == NULL) what = "music";
    if (what) {
        printf("FATAL: the %s could not be converted: %s\n", what, err);
        hh_romscreen_fail(NULL, "The game data could not be built:", err, "");
    }
    hh_romscreen_fill("Writing the game data", 75);
    /* the sample data, padded: the synthesizer's DMA reads whole 0x600-byte chunks, past the last sample's end */
    wdd = calloc(1, ROM_WDD_LEN + WDD_PAD);
    memcpy(wdd, rom + ROM_WDD_OFF, ROM_WDD_LEN);
    if (!write_file(dir, kNames[0], wad, wad_len) || !write_file(dir, kNames[1], wmd, ROM_WMD_LEN) ||
        !write_file(dir, kNames[2], wsd, ROM_WSD_LEN) || !write_file(dir, kNames[3], wdd, ROM_WDD_LEN + WDD_PAD) ||
        !write_file(dir, "data.ok", D64_DATA_STAMP "\n", strlen(D64_DATA_STAMP) + 1)) {
        printf("FATAL: the game data can't be written to %s\n", dir);
        hh_romscreen_fail(NULL, "Can't write the game data.", "", "Is the SD card full or locked?");
    }
    printf("[data] wad %u bytes (%u in the ROM), wmd %u, wsd %u, wdd %u: done\n", wad_len, ROM_WAD_LEN, ROM_WMD_LEN,
           ROM_WSD_LEN, ROM_WDD_LEN);
    free(wad);
    free(wmd);
    free(wsd);
    free(wdd);
    hh_romscreen_fill("Done", 100);
}

/* ------------------------------------------------------------------------------------ */
/* run time: the four files as PI windows */

/* The mappings are this process's own: out of the save states. A state written by another run of the game (RESUME GAME
 * after EXIT GAME or a power-off, LOAD STATE after a restart) brought that run's addresses back, and the next read of
 * a sprite, a sound or a level went to memory that is not the file here (a crash in the copy, or junk data). */
static const uint8_t *sFile[4] SAVESTATE_EXCLUDE;
static uint32_t sLen[4] SAVESTATE_EXCLUDE;

void hh_d64_data_map(const char *dir)
{
    int i;
    for (i = 0; i < 4; i++) {
        char path[600];
        struct stat st;
        int fd;
        snprintf(path, sizeof(path), "%s/%s", dir, kNames[i]);
        fd = open(path, O_RDONLY);
        if (fd < 0 || fstat(fd, &st) != 0) {
            fprintf(stderr, "FATAL: %s can't be opened (put a file named rebuild in %s to make it again)\n", path, dir);
            exit(1);
        }
        sFile[i] = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        sLen[i] = (uint32_t)st.st_size;
        close(fd);
        if (sFile[i] == MAP_FAILED) {
            fprintf(stderr, "FATAL: %s can't be mapped\n", path);
            exit(1);
        }
    }
    printf("[data] %s: wad %u, wmd %u, wsd %u, wdd %u bytes\n", dir, sLen[0], sLen[1], sLen[2], sLen[3]);
}

/* addr: 0x10000000 + offset (wad), 0x2.. (wmd), 0x3.. (wsd), 0x4.. (wdd); 1 when it was one of them */
int hh_d64_data_read(void *dst, uint32_t addr, uint32_t len)
{
    unsigned w = (addr >> 28) - 1;
    uint32_t off = addr & 0x0FFFFFFFu;
    if (w > 3 || sFile[w] == NULL)
        return 0;
    if (off >= sLen[w] || len > sLen[w] - off) {
        fprintf(stderr, "[data] read %08x+%x past the end of %s (%x)\n", addr, len, kNames[w], sLen[w]);
        memset(dst, 0, len);
        if (off < sLen[w]) memcpy(dst, sFile[w] + off, sLen[w] - off);
        return 1;
    }
    memcpy(dst, sFile[w] + off, len);
    return 1;
}
