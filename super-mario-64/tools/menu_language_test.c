/* Standalone host check: cc -DMIYOO -DVERSION_EU -Iport/kit/platform -Iport/src/hh
 * tools/menu_language_test.c port/kit/platform/miyoo_sm64_language.c -o /tmp/sm64-language-test */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sm64_menu_language.h"
static unsigned short game_language;
static int saved_language;
static const char *directory;
const char *port_save_dir(void) { return directory; }
unsigned short eu_get_language(void) { return game_language; }
int port_sm64_saved_language(void) { return saved_language; }
int main(int argc, char **argv) {
    assert(argc == 3); directory = argv[1];
    if (!strcmp(argv[2], "read")) {
        assert(sm64_menu_choice() == 3);
        assert(!strcmp(sm64_menu_tr("CONTROLS"), "COMMANDES"));
        puts("persistent French choice: ok"); return 0;
    }
    game_language = 2;
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "CONTROLS"));
    saved_language = 2;
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "STEUERUNG"));
    saved_language = 1;
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "COMMANDES"));
    saved_language = 0;
    assert(sm64_menu_set(3));
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "COMMANDES"));
    assert(sm64_menu_set(0));
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "CONTROLS"));
    sm64_menu_game_ready();
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "STEUERUNG"));
    game_language = 1; assert(!strcmp(sm64_menu_tr("CONTROLS"), "COMMANDES"));
    game_language = 0; assert(!strcmp(sm64_menu_tr("CONTROLS"), "CONTROLS"));
    game_language = 99; assert(!strcmp(sm64_menu_tr("CONTROLS"), "CONTROLS"));
    assert(sm64_menu_set(2)); game_language = 1;
    assert(!strcmp(sm64_menu_tr("CONTROLS"), "STEUERUNG"));
    assert(sm64_menu_set(1)); assert(!strcmp(sm64_menu_tr("CONTROLS"), "CONTROLS"));
    assert(sm64_menu_set(3)); assert(!strcmp(sm64_menu_tr("CONTROLS"), "COMMANDES"));
    assert(!strcmp(sm64_menu_tr("<  AUTO SAVE  >"), "< SAUVEGARDE AUTO >"));
    assert(!strcmp(sm64_menu_tr("A: SELECT"), "A : VALIDER"));
    assert(!strcmp(sm64_menu_tr("B/MENU: BACK"), "B/MENU : RETOUR"));
    assert(!sm64_menu_set(4)); assert(sm64_menu_choice() == 3);
    const char *s = "äöüßéèêàçù"; unsigned cp[] = {0xe4,0xf6,0xfc,0xdf,0xe9,0xe8,0xea,0xe0,0xe7,0xf9};
    assert(miyoo_utf8_width(s, 2) == 160);
    for (unsigned i = 0; i < sizeof(cp)/sizeof(cp[0]); ++i) {
        unsigned char glyph[8], unknown[8];
        assert(miyoo_utf8_next(&s) == cp[i]); miyoo_glyph(cp[i], glyph); miyoo_glyph('?', unknown);
        assert(memcmp(glyph, unknown, 8));
    }
    assert(!*s); s = "\xc3X"; assert(miyoo_utf8_next(&s) == '?'); assert(*s == 'X');
    puts("AUTO, fallback, manual, UTF-8 glyphs: ok"); return 0;
}
