/* YSP1. Each range starts with the kit's LSB-first page map. Store each
 * present run (up to 16 pages) as a u32 length and an independent LZ4
 * block, raw if incompressible. The footer checks all maps and blocks.
 * All lengths are little endian like the existing ARM32 save header. */
#include <lz4.h>
#define XXH_INLINE_ALL
#include <xxhash.h>

#define YS_BLOCK (16 * SS_PAGE)
static double ss_ms(void);

static size_t ys_run(const unsigned char *map, size_t p, size_t np) {
    size_t q = p + 1;
    while (q < np && q - p < 16 && (map[q >> 3] & (1u << (q & 7)))) q++;
    return q;
}

static int ys_put(FILE *f, XXH32_state_t *hash, const void *buf, size_t len) {
    XXH32_update(hash, buf, len);
    return fwrite(buf, 1, len, f) == len;
}

static int ys_pack(FILE *f, const SsRange *r, int n) {
    unsigned char map[2048];
    char *block = malloc(YS_BLOCK);
    if (!block) return 0;
    XXH32_state_t hash;
    XXH32_reset(&hash, 0);
    int ok = 0;
    size_t pages = 0, zeros = 0;
    double scan = 0, pack = 0, io = 0;
    for (int i = 0; i < n; i++) {
        const size_t np = ss_pages(r[i].size), nb = (np + 7) / 8;
        if (nb > sizeof(map)) goto done;
        double t = ss_ms();
        memset(map, 0, nb);
        pages += np;
        for (size_t p = 0; p < np; p++) {
            if (ss_page_zero(r[i].base + p * SS_PAGE, ss_page_len(r + i, p))) zeros++;
            else map[p >> 3] |= 1u << (p & 7);
        }
        scan += ss_ms() - t;
        if (!ys_put(f, &hash, map, nb)) goto done;
        for (size_t p = 0; p < np;) {
            if (!(map[p >> 3] & (1u << (p & 7)))) { p++; continue; }
            size_t q = ys_run(map, p, np);
            uint32_t len = (q - p - 1) * SS_PAGE + ss_page_len(r + i, q - 1);
            const char *src = r[i].base + p * SS_PAGE;
            t = ss_ms();
            int compressed = LZ4_compress_fast(src, block, len, len - 1, 4);
            uint32_t written = compressed ? (uint32_t)compressed : len;
            pack += ss_ms() - t;
            t = ss_ms();
            if (!ys_put(f, &hash, &written, sizeof(written)) ||
                !ys_put(f, &hash, compressed ? block : src, written)) goto done;
            io += ss_ms() - t;
            p = q;
        }
    }
    uint32_t footer = XXH32_digest(&hash);
    ok = fwrite(&footer, 1, sizeof(footer), f) == sizeof(footer);
    fprintf(stderr, "YSP1 zero %zu/%zu scan %.2f pack %.2f hash+write %.2f ms\n",
            zeros, pages, scan, pack, io);
done:
    free(block);
    return ok;
}

/* Consume the complete block, skipping the same live bytes as ss_fread.
 * A null source represents an absent page. */
static void ys_copy(char *dst, const char *src, size_t len) {
    while (len) {
        size_t skip;
        size_t run = ss_writable(dst, len, &skip);
        if (src) {
            memcpy(dst, src, run);
            src += run + skip;
        } else {
            memset(dst, 0, run);
        }
        dst += run + skip;
        len -= run + skip;
    }
}

/* Validate all lengths, spare bits and LZ4 output sizes before touching the
 * first live byte. Restore from the same immutable buffer, with no second
 * card read and no snapshot of the 13 MB writable address space. */
static int ys_walk(const SsRange *r, int n, const unsigned char *at,
                   const unsigned char *end, char *scratch, int restore) {
    for (int i = 0; i < n; i++) {
        const size_t np = ss_pages(r[i].size), nb = (np + 7) / 8;
        if ((size_t)(end - at) < nb) return 0;
        const unsigned char *map = at;
        at += nb;
        if ((np & 7) && (map[nb - 1] >> (np & 7))) return 0;
        for (size_t p = 0; p < np;) {
            char *dst = r[i].base + p * SS_PAGE;
            if (!(map[p >> 3] & (1u << (p & 7)))) {
                size_t len = ss_page_len(r + i, p++);
                if (restore && !ss_page_zero(dst, len)) ys_copy(dst, NULL, len);
                continue;
            }
            size_t q = ys_run(map, p, np);
            uint32_t len = (q - p - 1) * SS_PAGE + ss_page_len(r + i, q - 1);
            uint32_t stored;
            if ((size_t)(end - at) < sizeof(stored)) return 0;
            memcpy(&stored, at, sizeof(stored));
            at += sizeof(stored);
            if (!stored || stored > len || stored > (size_t)(end - at)) return 0;
            if (stored == len) {
                if (restore) ys_copy(dst, (const char *)at, len);
            } else {
                size_t skip;
                /* On restore, stage only blocks that overlap a stream. */
                char *out = restore && ss_writable(dst, len, &skip) == len ? dst : scratch;
                if (LZ4_decompress_safe((const char *)at, out, stored, len) != (int)len) return 0;
                if (restore && out == scratch) ys_copy(dst, scratch, len);
            }
            at += stored;
            p = q;
        }
    }
    return at == end;
}

static int ys_read(FILE *f, const SsRange *r, int n, int restore) {
    size_t max = layout_bytes(r, n);
    for (int i = 0; i < n; i++) {
        size_t np = ss_pages(r[i].size);
        max += (np + 7) / 8 + np * sizeof(uint32_t);
    }
    long pos = ftell(f);
    if (pos < 0 || fseek(f, 0, SEEK_END)) return STATE_UNREADABLE;
    long limit = ftell(f);
    if (limit < 0 || fseek(f, pos, SEEK_SET)) return STATE_UNREADABLE;
    snprintf(sMismatch, sizeof(sMismatch), "invalid YSP1 length, checksum or block");
    if (limit < pos + 4 || (size_t)(limit - pos - 4) > max) return STATE_MISMATCH;
    size_t bytes = limit - pos - 4;
    unsigned char *data = malloc(bytes + YS_BLOCK);
    if (!data) return STATE_UNREADABLE;
    uint32_t footer;
    int status = STATE_MISMATCH;
    if (fread(data, 1, bytes, f) != bytes || fread(&footer, 4, 1, f) != 1)
        status = STATE_UNREADABLE;
    else if (XXH32(data, bytes, 0) == footer &&
             ys_walk(r, n, data, data + bytes, (char *)data + bytes, 0)) {
        if (restore) fprintf(stderr, "YSP1 load staging %zu bytes\n", bytes + YS_BLOCK);
        if (!restore || ys_walk(r, n, data, data + bytes, (char *)data + bytes, 1))
            status = STATE_OK;
    }
    free(data);
    return status;
}
