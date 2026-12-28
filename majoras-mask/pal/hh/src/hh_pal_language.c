#include "z64save.h"
#include "miyoo_language.h"

/* Read on demand, including after flash or state restoration. */
int port_pal_language(void) {
    switch (gSaveContext.options.language) {
        case LANGUAGE_GER: return MIYOO_MENU_DE;
        case LANGUAGE_FRE: return MIYOO_MENU_FR;
        case LANGUAGE_SPA: return MIYOO_MENU_ES;
        case LANGUAGE_ENG:
        default: return MIYOO_MENU_EN;
    }
}
