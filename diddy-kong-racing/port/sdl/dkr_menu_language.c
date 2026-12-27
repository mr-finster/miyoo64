#include "dkr_menu_language.h"
#if defined(MIYOO) && defined(VERSION_pal_v80)
#include "miyoo_common_text.h"
#include "miyoo_language.h"
#include "miyoo_font.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* 0=AUTO, 1=DE, 2=EN, 3=FR. Port state is outside the saved game sections. */
static int choice, loaded;
extern int get_language(void);
extern const char *port_save_dir(void) __attribute__((weak));
extern const char *miyoo_data_dir(void) __attribute__((weak));
static const char *const codes[] = { "AUTO", "DE", "EN", "FR" };

/* Before game startup sEepromSettings is not initialized. Read only the
 * original settings block; never invoke EEPROM recovery or write the save.
 * save_data.c documents the big-endian block and its nibble checksum. */
static int startup_game_language(void) {
    char path[512]; unsigned char b[8]; unsigned sum = 5; FILE *f;
    const char *dir = port_save_dir ? port_save_dir() : NULL;
    if (!dir || snprintf(path, sizeof(path), "%s/eeprom.bin", dir) >= (int)sizeof(path)) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fseek(f, 0x78, SEEK_SET) == 0 && fread(b, 1, sizeof(b), f) == sizeof(b);
    fclose(f);
    if (!ok) return 0;
    for (int i = 1; i < 8; ++i) sum += (b[i] >> 4) + (b[i] & 15);
    if (sum != b[0]) return 0;
    switch (b[7] & 12) { case 4: return 1; case 8: return 2; default: return 0; }
}

static int config_path(char *path, size_t size) {
    const char *dir = port_save_dir ? port_save_dir() : miyoo_data_dir ? miyoo_data_dir() : NULL;
    int n;
    if (!dir || !*dir) return 0;
    n = snprintf(path, size, "%s/menu-language.cfg", dir);
    return n >= 0 && (size_t)n < size;
}
int dkr_menu_language_choice(void) {
    char path[512], line[32];
    FILE *f;
    if (loaded) return choice;
    loaded = 1;
    if (!config_path(path, sizeof(path)) || !(f = fopen(path, "r"))) return choice;
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        for (int i = 0; i < 4; i++) if (!strcmp(line, codes[i])) { choice = i; break; }
    }
    fclose(f);
    return choice;
}
int dkr_menu_language_set(int value) {
    char path[512], tmp[520];
    FILE *f;
    int n, ok;
    if (value < 0 || value > 3 || !config_path(path, sizeof(path))) return 0;
    n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof(tmp) || !(f = fopen(tmp, "w"))) return 0;
    ok = fprintf(f, "%s\n", codes[value]) > 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) { remove(tmp); return 0; }
    choice = value; loaded = 1;
    return 1;
}
int dkr_menu_language(int game_ready) {
    int selected = dkr_menu_language_choice();
    static const int choice_to_semantic[] = { MIYOO_MENU_AUTO, MIYOO_MENU_DE, MIYOO_MENU_EN, MIYOO_MENU_FR };
    int manual = selected >= 0 && selected < 4 ? choice_to_semantic[selected] : MIYOO_MENU_AUTO;
    /* DKR's live EN/DE/FR order matches the semantic order. */
    int game = manual == MIYOO_MENU_AUTO ? (game_ready ? get_language() : startup_game_language()) : MIYOO_MENU_EN;
    return miyoo_menu_resolve(manual, game, MIYOO_MENU_EN_DE_FR);
}
#endif
#if defined(MIYOO) && defined(VERSION_pal_v80)
/* UTF-8 strings for the handheld bitmap font. Each format string keeps its arguments. */
static const char *const catalog[][3] = {
 {MIYOO_RESUME_3},
 {MIYOO_SAVE_3},
 {MIYOO_LOAD_3},
 {MIYOO_CONTROLS_3},
 {MIYOO_EXIT_3},
 {MIYOO_LANGUAGE_3},
 {"<  AUTO SAVE  >", "< AUTOSAVE >", "< SAUVEGARDE AUTO >"},
 {"<   SLOT %d   >", "< PLATZ %d >", "< SLOT %d >"},
 {MIYOO_SURE_3},
 {MIYOO_USED_3}, {MIYOO_FREE_3},
 { "A: OK  B/MENU: BACK", "A: OK  B/MENU: ZURÜCK", "A: OK  B/MENU: RETOUR" },
 {MIYOO_ACCEPT_3}, {MIYOO_BACK_3},
 {MIYOO_RESUME_GAME_3},
 {MIYOO_NEW_GAME_3},
 {MIYOO_RESET_GAME_3},
 {MIYOO_RESET_SURE_3},
 {MIYOO_RESET_CANCEL_3},
 {MIYOO_RESET_WARNING_3},
 {MIYOO_SAVING_3},
 {MIYOO_SAVE_FAILED_3},
 {MIYOO_GAME_SAVE_FAILED_3},
 {MIYOO_LOAD_FAILED_3},
 {MIYOO_SAVED_3},
 {MIYOO_LOADED_3},
 {MIYOO_LOADED_AUTO_3},
 {MIYOO_RESET_DEFAULT_3},
 {MIYOO_PRESS_3},
 {MIYOO_PRESS_NEW_3},
 {MIYOO_SWAP_3},
 {MIYOO_TAKE_3},
 {"A: YES  B: NO", "A: JA B: NEIN", "A: OUI B: NON"},
 {MIYOO_RESET_ALL_3},
 {MIYOO_RESET_HINT_3},
 {MIYOO_FIXED_3},
 {MIYOO_CHANGE_3},
 {"ACCELERATE", "GAS", "ACCÉLÉRER"}, {"BRAKE", "BREMSE", "FREIN"},
 {"FIRE ITEM, HORN", "ITEM, HUPE", "OBJET, KLAXON"}, {"COURSE ARROWS", "KURSPFEILE", "FLÈCHES"},
 {"MAP, SPEEDOMETER", "KARTE, TACHO", "CARTE, COMPTEUR"}, {"HOP, POWERSLIDE", "SPRUNG, DRIFT", "SAUT, DÉRAPAGE"},
 {"PAUSE", "PAUSE", "PAUSE"}, {"CAMERA", "KAMERA", "CAMÉRA"}, {"STEER", "LENKEN", "DIRIGER"},
 {"LEFT/RIGHT: CHANGE", "LINKS/RECHTS: ÄNDERN", "GAUCHE/DROITE: MODIFIER"},
 {"CONFIG SAVE FAILED", "EINSTELLUNG FEHLER", "ÉCHEC RÉGLAGE"}
};
const char *dkr_menu_tr(const char *text, int game_ready) {
    int language = dkr_menu_language(game_ready);
    for (unsigned i = 0; i < sizeof(catalog) / sizeof(catalog[0]); i++)
        if (!strcmp(text, catalog[i][0])) return catalog[i][language];
    return text;
}
#endif

#if defined(MIYOO) && defined(VERSION_pal_v80)
#include "miyoo_glyph.inc"

#endif
