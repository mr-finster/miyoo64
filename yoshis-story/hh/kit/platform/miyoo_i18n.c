/* Paper Mario PAL's menu-language.cfg convention, restricted to NYSP. */
#include "miyoo_i18n.h"
#include "savestate.h"
#include "miyoo_glyph.inc"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern const char *port_save_path(const char *name);
static const char *const code[] = { "AUTO", "EN", "DE", "FR" };
static int manual SAVESTATE_EXCLUDE = MIYOO_MENU_AUTO;
static int loaded SAVESTATE_EXCLUDE;

int miyoo_i18n_manual(void) {
    if (!loaded) {
        loaded = 1;
        FILE *f = fopen(port_save_path("menu-language.cfg"), "r");
        if (f) {
            char line[16];
            if (fgets(line, sizeof(line), f)) {
                line[strcspn(line, "\r\n")] = 0;
                for (int i = MIYOO_MENU_AUTO; i <= MIYOO_MENU_FR; i++)
                    if (!strcmp(line, code[i + 1])) manual = i;
            }
            fclose(f);
        }
    }
    return manual;
}

int miyoo_i18n_language(void) {
    return miyoo_menu_resolve(miyoo_i18n_manual(), port_pal_language(), MIYOO_MENU_EN_DE_FR);
}

void miyoo_i18n_log(const char *event) {
    if (getenv("YS_LOGVERBOSE"))
        fprintf(stderr, "[menu] %s game=%s manual=%s effective=%s\n", event,
                code[port_pal_language() + 1], code[miyoo_i18n_manual() + 1],
                code[miyoo_i18n_language() + 1]);
}

int miyoo_i18n_set(int language) {
    if (language < MIYOO_MENU_AUTO || language > MIYOO_MENU_FR) return 0;
    if (language != miyoo_i18n_manual()) {
        const char *path = port_save_path("menu-language.cfg");
        char tmp[656];
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *f = fopen(tmp, "w");
        if (!f) return 0;
        int ok = fprintf(f, "%s\n", code[language + 1]) > 0 && !fflush(f) && !fsync(fileno(f));
        if (fclose(f) || !ok || rename(tmp, path)) {
            remove(tmp);
            return 0;
        }
        manual = language;
    }
    miyoo_i18n_log("selection");
    return 1;
}
