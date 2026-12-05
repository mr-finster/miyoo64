#if PAL
#include "miyoo_i18n.h"
#include "miyoo_font.h"
#include "savestate.h"
#include "constants.h"
#include "miyoo_common_text.h"
#include "miyoo_language.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
extern int g_LanguageId;
extern const char *port_save_path(const char *name);
static const char *const catalog[MT_COUNT][5] = {
    [MT_RESUME] = {MIYOO_RESUME_5},
    [MT_SAVE] = {MIYOO_SAVE_5},
    [MT_LOAD] = {MIYOO_LOAD_5},
    [MT_CONTROLS] = {MIYOO_CONTROLS_5},
    [MT_LANGUAGE] = {MIYOO_LANGUAGE_5},
    [MT_EXIT] = {MIYOO_EXIT_5},
    [MT_SLOT] = {"< SLOT %d >", "< PLATZ %d >", "< SLOT %d >", "< RANURA %d >", "< SLOT %d >"},
    [MT_AUTOSAVE] = {"< AUTO SAVE >", "< AUTOSAVE >", "< SAUVEGARDE AUTO >", "< GUARDADO AUTO >", "< SALVATAGGIO AUTO >"},
    [MT_SURE] = {MIYOO_SURE_5},
    [MT_USED] = {MIYOO_USED_5},
    [MT_FREE] = {MIYOO_FREE_5},
    [MT_BACK] = {"A: OK  B/MENU: BACK", "A: OK  B/MENU: ZURÜCK", "A: OK  B/MENU: RETOUR", "A: OK  B/MENU: ATRÁS", "A: OK  B/MENU: INDIETRO"},
    [MT_ACCEPT_HINT] = {MIYOO_ACCEPT_5},
    [MT_NAV_BACK_HINT] = {MIYOO_BACK_5},
    [MT_RESUME_GAME] = {MIYOO_RESUME_GAME_5},
    [MT_NEW_GAME] = {MIYOO_NEW_GAME_5},
    [MT_RESET_GAME] = {MIYOO_RESET_GAME_5},
 [MT_RESET_SURE]={MIYOO_RESET_SURE_5},
 [MT_RESET_CANCEL]={MIYOO_RESET_CANCEL_5},
    [MT_RESET_WARNING] = {MIYOO_RESET_WARNING_5},
    [MT_RESET_DEFAULT] = {MIYOO_RESET_DEFAULT_5},
    [MT_PRESS] = {MIYOO_PRESS_5},
    [MT_PRESS_NEW] = {MIYOO_PRESS_NEW_5},
    [MT_SWAP] = {MIYOO_SWAP_5},
    [MT_TAKE] = {MIYOO_TAKE_5},
    [MT_YESNO] = {"A: YES B: NO", "A: JA B: NEIN", "A: OUI B: NON", "A: SÍ B: NO", "A: SÌ B: NO"},
    [MT_RESET_ALL] = {MIYOO_RESET_ALL_5},
    [MT_RESET_HINT] = {MIYOO_RESET_HINT_5},
    [MT_FIXED] = {MIYOO_FIXED_5},
    [MT_CHANGE] = {MIYOO_CHANGE_5},
    [MT_SAVED] = {MIYOO_SAVED_5},
    [MT_LOADED] = {MIYOO_LOADED_5},
    [MT_SAVE_FAILED] = {MIYOO_SAVE_FAILED_5},
    [MT_LOAD_FAILED] = {MIYOO_LOAD_FAILED_5},
    [MT_SAVING] = {MIYOO_SAVING_5},
    [MT_LOADED_AUTO] = {MIYOO_LOADED_AUTO_5},
    [MT_CONFIG_FAILED] = {"CONFIG SAVE FAILED", "EINSTELLUNG FEHLER", "ÉCHEC RÉGLAGE", "ERROR AL GUARDAR", "ERRORE IMPOSTAZIONE"},
    [MT_NEXT_WEAPON] = {"NEXT WEAPON", "NÄCHSTE WAFFE", "ARME SUIVANTE", "ARMA SIGUIENTE", "ARMA SUCCESSIVA"},
    [MT_ACTION] = {"ACTION, RELOAD", "AKTION, LADEN", "ACTION, RECHARGER", "ACCIÓN, RECARGAR", "AZIONE, RICARICA"},
    [MT_FIRE] = {"FIRE", "FEUERN", "TIRER", "DISPARAR", "SPARA"},
    [MT_AIM] = {"AIM (HOLD)", "ZIELEN (HALTEN)", "VISER (MAINTENIR)", "APUNTAR (MANTENER)", "MIRA (TIENI)"},
    [MT_PAUSE] = {"PAUSE", "PAUSE", "PAUSE", "PAUSA", "PAUSA"},
    [MT_LOOK_UP] = {"LOOK UP", "HOCHSEHEN", "REGARDER EN HAUT", "MIRAR ARRIBA", "GUARDA SU"},
    [MT_LOOK_DOWN] = {"LOOK DOWN", "RUNTERSEHEN", "REGARDER EN BAS", "MIRAR ABAJO", "GUARDA GIÙ"},
    [MT_STRAFE_LEFT] = {"STRAFE LEFT", "SEITWÄRTS LINKS", "PAS À GAUCHE", "PASO IZQUIERDA", "PASSO A SINISTRA"},
    [MT_STRAFE_RIGHT] = {"STRAFE RIGHT", "SEITWÄRTS RECHTS", "PAS À DROITE", "PASO DERECHA", "PASSO A DESTRA"},
    [MT_MENUS] = {"MENUS: L1", "MENÜS: L1", "MENUS : L1", "MENÚS: L1", "MENU: L1"},
    [MT_WALK] = {"WALK, TURN", "LAUFEN, DREHEN", "MARCHER, TOURNER", "ANDAR, GIRAR", "CAMMINA, GIRA"},
};
static int manual SAVESTATE_EXCLUDE = ML_AUTO;
static int loaded SAVESTATE_EXCLUDE;
static const char *const names[ML_COUNT] = {"AUTO", "ENGLISH", "DEUTSCH", "FRANÇAIS", "ESPAÑOL", "ITALIANO"};
static const char *const codes[ML_COUNT] = {"AUTO", "EN", "DE", "FR", "ES", "IT"};
static void load_config(void) {
    char line[32]; FILE *f;
    if (loaded) return;
    loaded = 1;
    f = fopen(port_save_path("miyoo-menu-language-pal.cfg"), "r");
    if (!f) return;
    if (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        for (int i = 0; i < ML_COUNT; i++) if (!strcmp(line, codes[i])) { manual = i; break; }
    }
    fclose(f);
}
int menu_language_manual(void) { load_config(); return manual; }
static int startup_game_language = -1;
void menu_startup_game_language(int language) { startup_game_language = language; }
int menu_language(void) {
    load_config();
    /* langGetFileNumOffset uses this value as an index into PAL banks in
     * file.c: P (English), g, f, s, i. The LANGUAGE_PAL_* names describe
     * the selection order, not the language of these file offsets. */
    int current = startup_game_language >= 0 ? startup_game_language : g_LanguageId;
    int game = current >= 0 && current < MIYOO_MENU_LANGUAGE_COUNT ? current : MIYOO_MENU_EN;
    int selected = manual == ML_AUTO ? MIYOO_MENU_AUTO : manual - ML_EN;
    return miyoo_menu_resolve(selected, game, MIYOO_MENU_ALL) + ML_EN;
}
int menu_language_choose(int selection) {
    char path[640], tmp[680]; FILE *f; int fd, ok;
    if (selection < 0 || selection >= ML_COUNT) return 0;
    snprintf(path, sizeof path, "%s", port_save_path("miyoo-menu-language-pal.cfg"));
    if (snprintf(tmp, sizeof tmp, "%s.tmp.XXXXXX", path) >= (int)sizeof tmp) return 0;
    fd = mkstemp(tmp); if (fd < 0) return 0;
    f = fdopen(fd, "w"); if (!f) { close(fd); unlink(tmp); return 0; }
    ok = fprintf(f, "%s\n", codes[selection]) > 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) == 0) { manual = selection; loaded = 1; return 1; }
    unlink(tmp); return 0;
}
const char *menu_language_name(int selection) { return selection >= 0 && selection < ML_COUNT ? names[selection] : "?"; }
const char *menu_tr(enum menu_text id) { return (unsigned)id < MT_COUNT ? catalog[id][menu_language()-ML_EN] : "?"; }
#include "miyoo_utf8.h"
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
    case 0x00D1:case 0x00F1: base=cp==0x00D1?'N':'n';mark=6;break;
    case 0x00CD:case 0x00ED: base=cp==0x00CD?'I':'i';mark=2;break;
    case 0x00D3:case 0x00F3: base=cp==0x00D3?'O':'o';mark=2;break;
    case 0x00CC:case 0x00EC: base=cp==0x00CC?'I':'i';mark=3;break;
    case 0x00DA:case 0x00FA: base=cp==0x00DA?'U':'u';mark=2;break;
    case 0x00C7:case 0x00E7: base=cp==0x00C7?'C':'c';mark=5;break;
    case 0x00BF: { const uint8_t g[8]={0x18,0,0x18,0x0c,0x06,0x06,0x3c,0}; memcpy(out,g,8); return; }
    case 0x00A1: { const uint8_t g[8]={0x18,0,0x18,0x18,0x18,0x18,0x18,0}; memcpy(out,g,8); return; }
    default: memcpy(out,kMiyooFont[(cp>=0x20&&cp<=0x7E?cp:'?')-0x20],8);return;
    }
    memcpy(out,kMiyooFont[base-0x20],8);
    if(mark==1){out[0]=0x24;out[1]=0x18;}
    else if(mark==2){out[0]=0x18;out[1]=0x30;}
    else if(mark==3){out[0]=0x30;out[1]=0x18;}
    else if(mark==4){out[0]=0x18;out[1]=0x24;}
    else if(mark==5){out[6]=0x0C;out[7]=0x18;}
    else if(mark==6){out[0]=0x2C;out[1]=0x1A;}
}

#endif /* PAL */
