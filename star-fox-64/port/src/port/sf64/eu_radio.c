#include "eu_radio.h"
#if defined(VERSION_EU)
#include <string.h>
#include <limits.h>
#include "savestate.h"

static uint32_t rd_le(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static uint32_t rd_be(const uint8_t *p, unsigned n) {
    uint32_t v = 0; while (n--) v = (v << 8) | *p++; return v;
}
static void wr_le(uint8_t *p, uint32_t v, unsigned n) {
    while (n--) { *p++ = (uint8_t)v; v >>= 8; }
}

int eu_radio_relocate(const uint8_t *image, size_t image_size,
                      const uint8_t *recipe, size_t recipe_size,
                      uint8_t *dest, size_t dest_size, uint32_t *lookup_offset) {
    uint32_t start, size, base, table, count, i, pos = 0;
    uintptr_t target = (uintptr_t)dest;
    if (!image || !recipe || !dest || !lookup_offset || recipe_size < 28 ||
        memcmp(recipe, "SF64EUR1", 8) || target > UINT32_MAX) return 0;
    start = rd_le(recipe+8); size = rd_le(recipe+12); base = rd_le(recipe+16);
    table = rd_le(recipe+20); count = rd_le(recipe+24);
    if (count > (recipe_size-28)/4 || start > image_size || size > image_size-start ||
        size > dest_size || size < 8 || table > size-8 ||
        (uint64_t)target + size > (uint64_t)UINT32_MAX + 1 || (target & 3)) return 0;
    for (i = 0; i < count; ++i) {
        uint32_t w = rd_le(recipe+28+4*i), len = w>>3, unit = w&7, j;
        unsigned step = unit == 2 ? 2 : 4;
        if ((unit != 2 && unit != 4 && unit != 5) || !len || len > size-pos || len%step) return 0;
        for (j = 0; j < len; j += step) {
            uint32_t v = rd_be(image+start+pos+j, step);
            if (unit == 5) {
                if (v < base || v-base >= size) return 0;
                v = (uint32_t)target + (v-base);
            }
            wr_le(dest+pos+j, v, step);
        }
        pos += len;
    }
    if (pos != size) return 0;
    *lookup_offset = table;
    return 1;
}
/* ROM-derived language banks are outside snapshots, like the original radio
 * asset region. All remain resident so previously stored message pointers
 * retain their meaning when a save state or language setting is restored. */
#define EU_RADIO_CAPACITY 65008u
/* Splat EU main.yaml: 0xDDA90..0xDE790. Message_DisplayChar computes
 * (character / 4) * 104 before using this inline texture data. */
uint8_t gTextCharTextures[32][104] SAVESTATE_EXCLUDE;
int eu_radio_load_font(const uint8_t *image, size_t image_size) {
    const size_t start = 0xDDA90;
    if (!image || start > image_size || sizeof(gTextCharTextures) > image_size-start) return 0;
    memcpy(gTextCharTextures, image+start, sizeof(gTextCharTextures));
    return 1;
}
static uint8_t sRadio[3][EU_RADIO_CAPACITY] SAVESTATE_EXCLUDE __attribute__((aligned(4)));
static uint32_t sLookup[3] SAVESTATE_EXCLUDE;
static unsigned sReady[3] SAVESTATE_EXCLUDE;

int eu_radio_prepare(unsigned language, const uint8_t *image, size_t image_size,
                     const uint8_t *recipe, size_t recipe_size) {
    /* EU DMA/symbol bounds and lookup addresses verified by the extractor. */
    static const uint32_t starts[3] = { 0xEFB1A0, 0xF08CF0, 0xDE12C0 };
    static const uint32_t sizes[3] = { 56144, 58640, 65008 };
    static const uint32_t tables[3] = { 0xC2EC, 0xCCA8, 0xE584 };
    uint32_t lookup;
    if (language >= 3 || sReady[language] || !recipe || recipe_size < 28 ||
        rd_le(recipe+8) != starts[language] || rd_le(recipe+12) != sizes[language] ||
        rd_le(recipe+16) != 0x8017B230 || rd_le(recipe+20) != tables[language]) return 0;
    if (!eu_radio_relocate(image, image_size, recipe, recipe_size, sRadio[language],
                           EU_RADIO_CAPACITY, &lookup)) return 0;
    sLookup[language] = lookup;
    sReady[language] = 1;
    return 1;
}

void *eu_radio_lookup(unsigned text_language) {
    unsigned language = text_language < 3 ? text_language : 0;
    return sReady[language] ? sRadio[language] + sLookup[language] : NULL;
}
#endif
