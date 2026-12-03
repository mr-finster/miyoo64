/* ARM test against the actual bossfile reader, pak checksum and savebuffer. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <PR/os_eeprom.h>
#include "constants.h"
#include "types.h"
#include "game/pak.h"
#include "game/savebuffer.h"

static u8 image[EEP16K_MAXBLOCKS * 8];
static int readable = 1;
int port_read_eeprom_image(void *dst, size_t size) {
    assert(size == sizeof image);
    if (!readable) return 0;
    memcpy(dst, image, size); return 1;
}
extern int port_pd_saved_language(void);

static void put_header(size_t at, struct pakfileheader *h) {
    u16 sum[2];
    memcpy(image + at, h, sizeof *h);
    pakCalculateChecksum(image + at + sizeof(h->headersum) + sizeof(h->bodysum), image + at + sizeof *h, sum);
    h->headersum[0] = sum[0]; h->headersum[1] = sum[1];
    memcpy(image + at, h, sizeof *h);
}
static void fixture(int language) {
    struct savebuffer b; struct fileguid guid = {0};
    struct pakfileheader h = {0}, end = {0}; u16 sum[2];
    memset(image, 0, sizeof image); savebufferClear(&b);
    savebufferWriteGuid(&b, &guid);
    savebufferOr(&b, 0, 1);
    savebufferOr(&b, language, 4);
    h.filetype = PAKFILETYPE_BOSS; h.bodylen = 16; h.filelen = 32;
    h.occupied = 1; h.writecompleted = 1; h.fileid = 1;
    memcpy(image + sizeof h, b.bytes, h.bodylen);
    pakCalculateChecksum(image + sizeof h, image + sizeof h + h.bodylen, sum);
    h.bodysum[0] = sum[0]; h.bodysum[1] = sum[1]; put_header(0, &h);
    end.filetype = PAKFILETYPE_TERMINATOR; end.filelen = 16; end.writecompleted = 1;
    put_header(h.filelen, &end);
}
int main(void) {
    const int expected[] = {LANGUAGE_PAL_EN, LANGUAGE_PAL_DE, LANGUAGE_PAL_FR, LANGUAGE_PAL_ES, LANGUAGE_PAL_IT};
    for (int i = 0; i < 5; ++i) { fixture(i); assert(port_pd_saved_language() == expected[i]); }
    fixture(7); assert(port_pd_saved_language() == LANGUAGE_PAL_EN);
    fixture(2); image[sizeof(struct pakfileheader)] ^= 1; assert(port_pd_saved_language() == LANGUAGE_PAL_EN);
    fixture(2); image[0] ^= 1; assert(port_pd_saved_language() == LANGUAGE_PAL_EN);
    /* A real EEPROM terminator can extend past the physical end: only its
     * header is read by the pak filesystem. */
    fixture(2);
    { struct pakfileheader end = {0}; end.filetype = PAKFILETYPE_TERMINATOR;
      end.filelen = sizeof image; end.writecompleted = 1; put_header(32, &end); }
    assert(port_pd_saved_language() == LANGUAGE_PAL_FR);
    { const char *path = getenv("PD_REAL_EEPROM"), *want = getenv("PD_REAL_LANGUAGE");
      if (path && want) { FILE *f = fopen(path, "rb"); assert(f);
        assert(fread(image, 1, sizeof image, f) == sizeof image); fclose(f);
        assert(port_pd_saved_language() == atoi(want)); } }
    readable = 0; assert(port_pd_saved_language() == LANGUAGE_PAL_EN);
    puts("PD persisted PAL languages and invalid-image fallbacks: ok");
    return 0;
}
