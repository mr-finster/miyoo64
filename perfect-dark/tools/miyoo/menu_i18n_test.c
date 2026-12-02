/* Standalone host check of the PAL catalog, font and persisted choice. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "constants.h"
#include "miyoo_i18n.h"
int g_LanguageId;
static char path[1024];
const char *port_save_path(const char *name) {
    snprintf(path, sizeof path, "%s/%s", getenv("M7_TEST_DIR"), name);
    return path;
}
int main(int argc, char **argv) {
    assert(getenv("M7_TEST_DIR"));
    if (argc > 1 && !strcmp(argv[1], "persist")) {
        assert(menu_language_manual() == ML_IT);
        assert(menu_language() == ML_IT);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "auto")) {
        g_LanguageId = 1; /* German bank offset */
        assert(menu_language_manual() == ML_AUTO && menu_language() == ML_DE);
        return 0;
    }
    assert(menu_language_manual() == ML_AUTO);
    /* Actual bank offsets reached by langSetEuropean for selections
     * English, German, French, Spanish, Italian, respectively. */
    const int ids[] = { 0, 1, 2, 3, 4 };
    const int langs[] = { ML_EN, ML_DE, ML_FR, ML_ES, ML_IT };
    for (unsigned i=0; i<5; i++) {
        g_LanguageId = ids[i];
        assert(menu_language() == langs[i]);
        for (int j=0; j<MT_COUNT; j++) assert(menu_tr(j) && *menu_tr(j));
    }
    g_LanguageId = 2;
    assert(!strcmp(menu_tr(MT_SLOT), "< SLOT %d >"));
    assert(!strcmp(menu_tr(MT_CONFIG_FAILED), "ÉCHEC RÉGLAGE"));
    g_LanguageId = -2; assert(menu_language() == ML_EN);
    for (int i=ML_EN; i<ML_COUNT; i++) {
        assert(menu_language_choose(i));
        for (int j=0; j<5; j++) { g_LanguageId = ids[j]; assert(menu_language() == i); }
    }
    const char *u = "ÄÖÜäöüßéèêàçñíóú¿¡";
    assert(miyoo_utf8_width(u, 2) == 18 * 16);
    while (*u) { uint8_t g[8], q[8]; unsigned cp=miyoo_utf8_next(&u); miyoo_glyph(cp,g); miyoo_glyph('?',q); assert(memcmp(g,q,8)); }
    for (int i=ML_EN; i<ML_COUNT; i++) {
        assert(menu_language_choose(i));
        for (int j=0; j<MT_COUNT; j++) {
            const char *s = menu_tr(j);
            while (*s) { uint8_t g[8], q[8]; unsigned cp=miyoo_utf8_next(&s); assert(cp != '?' || s[-1] == '?'); if (cp >= 128) { miyoo_glyph(cp, g); miyoo_glyph('?', q); assert(memcmp(g, q, 8)); } }
        }
        assert(miyoo_utf8_width(menu_tr(MT_BACK),2) <= 480);
        assert(miyoo_utf8_width(menu_tr(MT_AUTOSAVE),2) <= 480);
        assert(miyoo_utf8_width(menu_tr(MT_LOADED_AUTO),1) <= 304);
        assert(miyoo_utf8_width(menu_tr(MT_RESET_ALL),1) <= 560);
        for (int id=MT_RESUME; id<=MT_EXIT; id++) assert(miyoo_utf8_width(menu_tr(id),2) <= 435);
        for (int id=MT_NEXT_WEAPON; id<=MT_WALK; id++) assert(miyoo_utf8_width(menu_tr(id),1) <= 192);
        for (int id=MT_SAVED; id<=MT_LOADED_AUTO; id++) assert(miyoo_utf8_width(menu_tr(id),1) <= 296);
    }
    assert(menu_language_choose(ML_IT));
    const char *dir = getenv("M7_TEST_DIR"); char saved[1024]; snprintf(saved, sizeof saved, "%s", dir);
    assert(setenv("M7_TEST_DIR", "/nonexistent/pd-m7", 1) == 0);
    assert(!menu_language_choose(ML_DE)); assert(menu_language_manual() == ML_IT);
    assert(setenv("M7_TEST_DIR", saved, 1) == 0);
    return 0;
}
