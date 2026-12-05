/* PAL-only Miyoo menu translations. */
#ifndef PD_MIYOO_I18N_H
#define PD_MIYOO_I18N_H
#include <stdint.h>
enum { ML_AUTO, ML_EN, ML_DE, ML_FR, ML_ES, ML_IT, ML_COUNT };
enum menu_text { MT_RESUME, MT_SAVE, MT_LOAD, MT_CONTROLS, MT_LANGUAGE, MT_EXIT, MT_SLOT, MT_AUTOSAVE, MT_SURE, MT_USED, MT_FREE, MT_BACK, MT_RESUME_GAME, MT_NEW_GAME, MT_RESET_DEFAULT, MT_PRESS, MT_PRESS_NEW, MT_SWAP, MT_TAKE, MT_YESNO, MT_RESET_ALL, MT_RESET_HINT, MT_FIXED, MT_CHANGE, MT_SAVED, MT_LOADED, MT_SAVE_FAILED, MT_LOAD_FAILED, MT_SAVING, MT_LOADED_AUTO, MT_CONFIG_FAILED, MT_NEXT_WEAPON, MT_ACTION, MT_FIRE, MT_AIM, MT_PAUSE, MT_LOOK_UP, MT_LOOK_DOWN, MT_STRAFE_LEFT, MT_STRAFE_RIGHT, MT_MENUS, MT_WALK, MT_RESET_GAME, MT_RESET_WARNING, MT_RESET_SURE, MT_RESET_CANCEL, MT_ACCEPT_HINT, MT_NAV_BACK_HINT, MT_COUNT };
int menu_language(void);
int menu_language_manual(void);
int menu_language_choose(int selection);
const char *menu_language_name(int selection);
const char *menu_tr(enum menu_text id);
unsigned miyoo_utf8_next(const char **p);
int miyoo_utf8_width(const char *s, int scale);
void miyoo_glyph(unsigned cp, uint8_t rows[8]);
#endif
