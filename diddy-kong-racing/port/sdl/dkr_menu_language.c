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
 {"English", "Englisch", "Anglais"},
 {"Deutsch", "Deutsch", "Allemand"},
 {"Français", "Französisch", "Français"},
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
 {"%s %.10s? A: YES  B: NO", "%s %.10s? A: JA B: NEIN", "%s %.10s? A: OUI B: NON"},
 {MIYOO_RESET_ALL_3},
 {MIYOO_RESET_HINT_3},
 {MIYOO_FIXED_3},
 {MIYOO_CHANGE_3},
 {"ACCELERATE", "GAS", "ACCÉLÉRER"}, {"BRAKE", "BREMSE", "FREIN"},
 {"FIRE ITEM", "ITEM", "OBJET"}, {"HOP, POWERSLIDE", "SPRUNG, DRIFT", "SAUT, DÉRAPAGE"},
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
void miyoo_glyph(unsigned cp, uint8_t out[8]) {
    unsigned base='?'; int mark=0;
    switch(cp) {
    case 0x00C4:case 0x00E4: base=cp==0x00C4?'A':'a';mark=1;break;
    case 0x00D6:case 0x00F6: base=cp==0x00D6?'O':'o';mark=1;break;
    case 0x00DC:
        memcpy(out,kMiyooFont['U'-0x20],8);
        out[0]=0x24; out[1]=0x18; out[2]=0x33;
        return;
    case 0x00FC: base='u';mark=1;break;
    case 0x00DF: memcpy(out,kMiyooFont['B'-0x20],8);out[0]=0;out[1]=0x3E;out[2]=0x63;out[3]=0x3E;out[4]=0x63;out[5]=0x63;out[6]=0x3E;out[7]=0;return;
    case 0x00C9:case 0x00E9: base=cp==0x00C9?'E':'e';mark=2;break;
    case 0x00C1:case 0x00E1: base=cp==0x00C1?'A':'a';mark=2;break;
    case 0x00C8:case 0x00E8: base=cp==0x00C8?'E':'e';mark=3;break;
    case 0x00CA:case 0x00EA: base=cp==0x00CA?'E':'e';mark=4;break;
    case 0x00C0:case 0x00E0: base=cp==0x00C0?'A':'a';mark=3;break;
    case 0x00C2:case 0x00E2: base=cp==0x00C2?'A':'a';mark=4;break;
    case 0x00CE:case 0x00EE: base=cp==0x00CE?'I':'i';mark=4;break;
    case 0x00D4:case 0x00F4: base=cp==0x00D4?'O':'o';mark=4;break;
    case 0x00DB:case 0x00FB: base=cp==0x00DB?'U':'u';mark=4;break;
    case 0x00D9:case 0x00F9: base=cp==0x00D9?'U':'u';mark=3;break;
    case 0x00D1:case 0x00F1: base=cp==0x00D1?'N':'n';mark=1;break;
    case 0x00CD:case 0x00ED: base=cp==0x00CD?'I':'i';mark=2;break;
    case 0x00DA:case 0x00FA: base=cp==0x00DA?'U':'u';mark=2;break;
    case 0x00C7:case 0x00E7: base=cp==0x00C7?'C':'c';mark=5;break;
    case 0x00BF:case 0x00A1: base='?';mark=0;memcpy(out,kMiyooFont['?'-0x20],8);out[0]=cp==0x00BF?0x18:0;out[1]=cp==0x00BF?0x18:0;out[6]=cp==0x00A1?0x18:0;out[7]=cp==0x00A1?0x18:0;return;
    default: memcpy(out,kMiyooFont[(cp>=0x20&&cp<=0x7E?cp:'?')-0x20],8);return;
    }
    memcpy(out,kMiyooFont[base-0x20],8);
    if(mark==1){out[0]=0x24;out[1]=0x18;}
    else if(mark==2){out[0]=0x18;out[1]=0x30;}
    else if(mark==3){out[0]=0x30;out[1]=0x18;}
    else if(mark==4){out[0]=0x18;out[1]=0x24;}
    else if(mark==5){out[6]=0x0C;out[7]=0x18;}
}

#endif
