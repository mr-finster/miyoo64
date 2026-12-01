#ifndef SM64_MENU_LANGUAGE_H
#define SM64_MENU_LANGUAGE_H
#if defined(MIYOO) && defined(VERSION_EU)
#include <stdint.h>
int sm64_menu_choice(void);
int sm64_menu_set(int choice);
void sm64_menu_game_ready(void);
const char *sm64_menu_tr(const char *text);
unsigned miyoo_utf8_next(const char **p);
int miyoo_utf8_width(const char *s, int k);
void miyoo_glyph(unsigned cp, uint8_t out[8]);
#define MIYOO_REMAP_TRANSLATE(s) sm64_menu_tr(s)
#define SM64_MENU_TR(s) sm64_menu_tr(s)
#else
#define SM64_MENU_TR(s) (s)
#endif
#endif
