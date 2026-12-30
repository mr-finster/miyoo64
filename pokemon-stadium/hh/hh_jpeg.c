/* hh_jpeg.c: njpgdsp, the RSP's JPEG microcode (task type 4), in C: the game undoes the Huffman coding itself and hands
 * over a picture's macroblocks. The task's data: the first block's address, how many, the kind (2: 16x16, four Y blocks,
 * one U, one V; 0: 16x8, two, one, one), then the quantization tables of Y, U and V (64 halfwords in zigzag order, as
 * the coefficients are). Each block becomes 16-bit pixels, 16 to a row, at its own address.
 * The arithmetic is the microcode's (16-bit lanes, a product's high half rounded), so the pixels are the same. */
#include <stdint.h>
#include <stdio.h>
#include "hh_xram.h"

static uint32_t kseg0(uint32_t a) { return (a & 0x1FFFFFFFu) | 0x80000000u; }
static inline int32_t sat(int32_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }
#define MUL2(a, ka, b, kb) sat(((a) * (ka) + (b) * (kb) + 0x4000) >> 15)

/* one dimension on v[0], v[step] ... : the sums it ends with, in a (even part) and b (odd part): v[i] = a + b, v[7-i] = a - b */
static inline void idct1(const int16_t *v, int step, int32_t *a, int32_t *b)
{
    const int32_t r0 = v[0], r1 = v[step], r2 = v[2 * step], r3 = v[3 * step];
    const int32_t r4 = v[4 * step], r5 = v[5 * step], r6 = v[6 * step], r7 = v[7 * step];
    const int32_t c10 = MUL2(r3, 0x6A6E, r5, 0x471D), c11 = MUL2(r7, 0x18F9, r1, 0x7D8A);
    const int32_t c8 = MUL2(r1, 0x18F9, r7, -0x7D8A), c9 = MUL2(r5, 0x6A6E, r3, -0x471D);
    const int32_t d5 = sat(c11 - c10), d4 = sat(c8 - c9);
    const int32_t e4 = MUL2(r0, 0x5A82, r4, 0x5A82), e6 = MUL2(r0, 0x5A82, r4, -0x5A82);
    const int32_t e5 = MUL2(r6, 0x30FC, r2, 0x7642), e7 = MUL2(r2, 0x30FC, r6, -0x7642);
    a[0] = sat(e4 + e5); b[0] = sat(c11 + c10);
    a[1] = sat(e6 + e7); b[1] = MUL2(d5, 0x5A82, d4, 0x5A82);
    a[2] = sat(e6 - e7); b[2] = MUL2(d5, 0x5A82, d4, -0x5A82);
    a[3] = sat(e4 - e5); b[3] = sat(c8 + c9);
}

static void block(uint32_t src, const int16_t *q, int16_t *out)
{
    static const uint8_t zz[64] = { 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20,
        13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46,
        53, 60, 61, 54, 47, 55, 62, 63 };
    int16_t c[64], t[64];
    int32_t a[4], b[4];
    int i, k;
    for (i = 0; i < 64; i++)
        c[zz[i]] = (int16_t)(uint16_t)((uint32_t)sat((int16_t)hh_rd16(src + 2 * i) * q[i]) << 4);
    for (i = 0; i < 8; i++) { /* the rows first, as the microcode does (it works on the transposed block) */
        idct1(c + 8 * i, 1, a, b);
        for (k = 0; k < 4; k++) {
            t[8 * i + k] = (int16_t)sat(a[k] + b[k]);
            t[8 * i + 7 - k] = (int16_t)sat(a[k] - b[k]);
        }
    }
    for (i = 0; i < 8; i++) {
        idct1(t + i, 8, a, b);
        for (k = 0; k < 4; k++) {
            out[8 * k + i] = (int16_t)((a[k] + b[k] + 2) >> 2);
            out[8 * (7 - k) + i] = (int16_t)((a[k] - b[k] + 2) >> 2);
        }
    }
}

static inline uint32_t five(int32_t v) { return v <= 0 ? 0 : v >= 0xFF0 ? 31 : (uint32_t)v >> 7; }

void hh_jpeg_run(uint32_t data)
{
    uint32_t at, count, kind;
    int16_t q[3][64];
    int i, k, x, y;
    data = kseg0(data);
    at = kseg0(hh_rd32(data));
    count = hh_rd32(data + 4);
    kind = hh_rd32(data + 8);
    for (k = 0; k < 3; k++)
        for (i = 0; i < 64; i++)
            q[k][i] = (int16_t)hh_rd16(kseg0(hh_rd32(data + 12 + 4 * k)) + 2 * i);
    for (; count != 0; count--, at += kind != 0 ? 0x300 : 0x200) {
        const int ny = kind != 0 ? 4 : 2;
        int16_t p[6][64];
        for (k = 0; k < ny + 2; k++)
            block(at + 0x80 * k, q[k < ny ? 0 : k - ny + 1], p[k]);
        for (y = 0; y < 4 * ny; y++)
            for (x = 0; x < 16; x++) {
                const int ci = (kind != 0 ? y >> 1 : y) * 8 + (x >> 1);
                const int32_t l = p[(y >> 3) * 2 + (x >> 3)][(y & 7) * 8 + (x & 7)] + 0x800, u = p[ny][ci], v = p[ny + 1][ci];
                const uint32_t r = five(l + v + ((v * 0x670A) >> 16)), b = five(l + u + ((u * 0xC5E3) >> 16));
                const uint32_t g = five(l - ((u * 0x5824) >> 16) - ((v * 0xB6E3) >> 16));
                hh_wr16(at + 2 * (16 * y + x), (uint16_t)(r << 11 | g << 6 | b << 1 | 1));
            }
    }
}
