/* PAL port-menu language selection. */
#ifndef DKR_MENU_LANGUAGE_H
#define DKR_MENU_LANGUAGE_H
#if defined(MIYOO) && defined(VERSION_pal_v80)
int dkr_menu_language(int game_ready);
int dkr_menu_language_choice(void);
int dkr_menu_language_set(int choice);
const char *dkr_menu_tr(const char *text, int game_ready);
#define MIYOO_REMAP_TRANSLATE(s) dkr_menu_tr((s), 1)
#endif
#endif
