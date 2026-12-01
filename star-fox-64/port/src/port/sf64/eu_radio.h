#ifndef SF64_EU_RADIO_H
#define SF64_EU_RADIO_H
#include <stddef.h>
#include <stdint.h>

/* Rebuild one verified language bank into 32-bit little-endian ARM memory.
 * Recipe is numeric SF64EUR1 metadata, image is the decompressed EU ROM.
 * lookup_offset receives the bank-relative message lookup table location. */
int eu_radio_relocate(const uint8_t *image, size_t image_size,
                      const uint8_t *recipe, size_t recipe_size,
                      uint8_t *dest, size_t dest_size, uint32_t *lookup_offset);
/* Prepare each verified language once; buffers retain stable addresses across
 * state loads. Invalid text language selects English in eu_radio_lookup. */
int eu_radio_prepare(unsigned language, const uint8_t *image, size_t image_size,
                     const uint8_t *recipe, size_t recipe_size);
void *eu_radio_lookup(unsigned text_language);
/* EU font: 32 groups of four 16x13 CI4 glyphs in the main ROM segment. */
extern uint8_t gTextCharTextures[32][104];
int eu_radio_load_font(const uint8_t *image, size_t image_size);
#endif
