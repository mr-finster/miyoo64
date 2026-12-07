/* Run with: cc -Ipaper-mario/kit/platform kit-i18n/tests/glyph_overlay_test.c -o /tmp/glyph-test && /tmp/glyph-test */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../miyoo_glyph.inc"

int main(void) {
    uint8_t g[11];
    const struct { unsigned cp; char base; } upper[] = {
        {0xc0,'A'},{0xc1,'A'},{0xc2,'A'},{0xc4,'A'}, {0xc7,'C'},
        {0xc8,'E'},{0xc9,'E'},{0xca,'E'}, {0xcc,'I'},{0xcd,'I'},{0xce,'I'},
        {0xd1,'N'},{0xd3,'O'},{0xd4,'O'},{0xd6,'O'},
        {0xd9,'U'},{0xda,'U'},{0xdb,'U'},{0xdc,'U'}
    };
    for (unsigned cp=0x20; cp<=0x7e; cp++) {
        miyoo_glyph_extended(cp,g);
        assert(!g[0] && !g[1] && !g[2]);
        assert(!memcmp(g+3,kMiyooFont[cp-0x20],8));
    }
    for (unsigned i=0; i<sizeof(upper)/sizeof(upper[0]); i++) {
        miyoo_glyph_extended(upper[i].cp,g);
        assert(!memcmp(g+3,kMiyooFont[upper[i].base-0x20],7));
        if (upper[i].cp==0xc7) assert(g[10] && !g[0] && !g[1]);
        else assert((g[0] || g[1]) && !g[2]);
    }
    miyoo_glyph_extended(0xe7,g); assert(!memcmp(g+3,kMiyooFont['c'-0x20],7) && g[10]);
    miyoo_glyph_extended(0xf1,g); assert(!memcmp(g+5,kMiyooFont['n'-0x20]+2,5));
    miyoo_glyph_extended('g',g); assert(g[10] == kMiyooFont['g'-0x20][7] && g[10]);
    return 0;
}
