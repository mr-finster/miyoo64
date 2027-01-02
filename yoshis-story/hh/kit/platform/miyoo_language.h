/* Semantic language IDs for PAL menu text; never use engine IDs directly. */
#ifndef MIYOO_MENU_LANGUAGE_H
#define MIYOO_MENU_LANGUAGE_H
enum miyoo_menu_language {
    MIYOO_MENU_AUTO = -1,
    MIYOO_MENU_EN = 0, MIYOO_MENU_DE, MIYOO_MENU_FR,
    MIYOO_MENU_ES, MIYOO_MENU_IT, MIYOO_MENU_LANGUAGE_COUNT
};
#define MIYOO_MENU_MASK(lang) (1u << (lang))
#define MIYOO_MENU_EN_DE_FR (MIYOO_MENU_MASK(MIYOO_MENU_EN) | MIYOO_MENU_MASK(MIYOO_MENU_DE) | MIYOO_MENU_MASK(MIYOO_MENU_FR))
#define MIYOO_MENU_EN_DE_FR_ES (MIYOO_MENU_EN_DE_FR | MIYOO_MENU_MASK(MIYOO_MENU_ES))
#define MIYOO_MENU_ALL (MIYOO_MENU_EN_DE_FR_ES | MIYOO_MENU_MASK(MIYOO_MENU_IT))
static inline int miyoo_menu_resolve(int manual, int game, unsigned supported) {
    int language = manual == MIYOO_MENU_AUTO ? game : manual;
    if (language < MIYOO_MENU_EN || language >= MIYOO_MENU_LANGUAGE_COUNT ||
        !(supported & MIYOO_MENU_MASK(language))) return MIYOO_MENU_EN;
    return language;
}
#endif
