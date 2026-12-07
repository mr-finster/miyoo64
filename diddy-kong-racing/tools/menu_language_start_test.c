#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dkr_menu_language.h"

static int game_language;
int get_language(void) { return game_language; }
const char *port_save_dir(void) { return getenv("DKR_TEST_DIR"); }

int main(int argc, char **argv) {
    char path[512]; unsigned char data[128] = {0};
    assert(getenv("DKR_TEST_DIR"));
    if (argc > 1 && !strcmp(argv[1], "persist")) {
        assert(dkr_menu_language_choice() == 1);
        assert(!strcmp(dkr_menu_tr("RESUME GAME", 0), "SPIEL FORTSETZEN"));
        return 0;
    }
    snprintf(path, sizeof(path), "%s/eeprom.bin", port_save_dir());
    for (int language = 0; language < 3; ++language) {
        data[127] = language * 4;
        data[120] = 5 + data[127];
        FILE *f = fopen(path, "wb"); assert(f);
        assert(fwrite(data, 1, sizeof(data), f) == sizeof(data)); assert(!fclose(f));
        assert(dkr_menu_language(0) == language);
        game_language = language;
        assert(dkr_menu_language(1) == language);
    }
    assert(dkr_menu_language_set(1)); /* manual German overrides EEPROM */
    assert(dkr_menu_language(0) == 1);
    assert(!strcmp(dkr_menu_tr("RESUME GAME", 0), "SPIEL FORTSETZEN"));
    assert(!strcmp(dkr_menu_tr("NEW GAME", 0), "NEUES SPIEL"));
    assert(!strcmp(dkr_menu_tr("<  AUTO SAVE  >", 0), "< AUTOSAVE >"));
    assert(dkr_menu_language_set(3));
    assert(!strcmp(dkr_menu_tr("<  AUTO SAVE  >", 0), "< SAUVEGARDE AUTO >"));
    assert(!strcmp(dkr_menu_tr("CAMERA", 0), "CAMÉRA"));
    assert(!strcmp(dkr_menu_tr("A: SELECT", 0), "A : VALIDER"));
    assert(!strcmp(dkr_menu_tr("B/MENU: BACK", 0), "B/MENU : RETOUR"));
    assert(dkr_menu_language_set(0));
    data[120] ^= 1; /* invalid EEPROM checksum must fall back to English */
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(data, 1, sizeof(data), f) == sizeof(data)); assert(!fclose(f));
    assert(dkr_menu_language(0) == 0);
    assert(dkr_menu_language_set(1));
    return 0;
}
