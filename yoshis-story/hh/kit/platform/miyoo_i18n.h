#ifndef YS_MIYOO_I18N_H
#define YS_MIYOO_I18N_H
#include <stdint.h>
#include "miyoo_common_text.h"
#include "miyoo_language.h"
#include "miyoo_utf8.h"

int port_pal_language(void);
int miyoo_i18n_manual(void);
int miyoo_i18n_language(void);
int miyoo_i18n_set(int language);
void miyoo_i18n_log(const char *event);
void miyoo_glyph_extended(unsigned cp, uint8_t rows[11]);

#define YS_TR(...) ((const char *const[]){__VA_ARGS__}[miyoo_i18n_language()])
#define YS_TEXT(id) YS_TR(MIYOO_##id##_3)
#endif
