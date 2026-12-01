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
    [MT_RESUME] = {"RESUME", "FORTSETZEN", "REPRENDRE", "CONTINUAR", "RIPRENDI"},
    [MT_SAVE] = {"SAVE STATE", "STATUS SPEICHERN", "SAUVER ÉTAT", "GUARDAR ESTADO", "SALVA STATO"},
    [MT_LOAD] = {"LOAD STATE", "STATUS LADEN", "CHARGER ÉTAT", "CARGAR ESTADO", "CARICA STATO"},
    [MT_CONTROLS] = {"CONTROLS", "STEUERUNG", "COMMANDES", "CONTROLES", "COMANDI"},
    [MT_LANGUAGE] = {"LANGUAGE", "SPRACHE", "LANGUE", "IDIOMA", "LINGUA"},
    [MT_EXIT] = {"EXIT GAME", "SPIEL BEENDEN", "QUITTER", "SALIR DEL JUEGO", "ESCI DAL GIOCO"},
    [MT_SLOT] = {"< SLOT %d >", "< PLATZ %d >", "< EMPLACEMENT %d >", "< RANURA %d >", "< SLOT %d >"},
    [MT_AUTOSAVE] = {"< AUTO SAVE >", "< AUTOSAVE >", "< SAUVEGARDE AUTO >", "< GUARDADO AUTO >", "< SALVATAGGIO AUTO >"},
    [MT_SURE] = {"ARE YOU SURE? (A)", "SICHER? (A)", "CONFIRMER ? (A)", "¿SEGURO? (A)", "SICURO? (A)"},
    [MT_USED] = {"USED", "BELEGT", "UTILISÉ", "USADO", "OCCUPATO"},
    [MT_FREE] = {"FREE", "FREI", "LIBRE", "LIBRE", "LIBERO"},
    [MT_BACK] = {"A: SELECT  B/MENU: BACK", "A: OK  B/MENU: ZURÜCK", "A: OK  B/MENU: RETOUR", "A: OK  B/MENU: ATRÁS", "A: OK  B/MENU: INDIETRO"},
    [MT_RESUME_GAME] = {MIYOO_RESUME_GAME_5},
    [MT_NEW_GAME] = {MIYOO_NEW_GAME_5},
    [MT_RESET_GAME] = {MIYOO_RESET_GAME_5},
    [MT_RESET_WARNING] = {MIYOO_RESET_WARNING_5},
    [MT_RESET_DEFAULT] = {"RESET TO DEFAULT", "STANDARDWERTE", "PAR DÉFAUT", "VALORES INICIALES", "RIPRISTINA"},
    [MT_PRESS] = {"PRESS...", "DRÜCKEN...", "APPUYEZ...", "PULSAR...", "PREMI..."},
    [MT_PRESS_NEW] = {"PRESS BUTTON  MENU: CANCEL", "TASTE DRÜCKEN  MENU: ABBRUCH", "APPUYEZ  MENU: ANNULER", "PULSA  MENU: CANCELAR", "PREMI  MENU: ANNULLA"},
    [MT_SWAP] = {"SWAP WITH", "TAUSCHEN MIT", "ÉCHANGER AVEC", "CAMBIAR CON", "SCAMBIA CON"},
    [MT_TAKE] = {"TAKE FROM", "ÜBERNEHMEN VON", "PRENDRE À", "TOMAR DE", "PRENDI DA"},
    [MT_YESNO] = {"A: YES B: NO", "A: JA B: NEIN", "A: OUI B: NON", "A: SÍ B: NO", "A: SÌ B: NO"},
    [MT_RESET_ALL] = {"RESET ALL? A: YES B: NO", "ALLES LÖSCHEN? A: JA B: NEIN", "TOUT RÉINITIALISER ? A: OUI B: NON", "¿REINICIAR TODO? A: SÍ B: NO", "RIPRISTINARE? A: SÌ B: NO"},
    [MT_RESET_HINT] = {"A: RESET  B: BACK", "A: RESET  B: ZURÜCK", "A: RÉINIT.  B: RETOUR", "A: REINICIAR  B: ATRÁS", "A: RESET  B: INDIETRO"},
    [MT_FIXED] = {"FIXED  B: BACK", "FEST  B: ZURÜCK", "FIXE  B: RETOUR", "FIJO  B: ATRÁS", "FISSO  B: INDIETRO"},
    [MT_CHANGE] = {"A: CHANGE  B: BACK", "A: ÄNDERN  B: ZURÜCK", "A: MODIFIER  B: RETOUR", "A: CAMBIAR  B: ATRÁS", "A: CAMBIA  B: INDIETRO"},
    [MT_SAVED] = {"SAVED SLOT %d", "PLATZ %d GESPEICHERT", "EMPL. %d SAUVÉ", "RANURA %d GUARDADA", "SLOT %d SALVATO"},
    [MT_LOADED] = {"LOADED SLOT %d", "PLATZ %d GELADEN", "EMPL. %d CHARGÉ", "RANURA %d CARGADA", "SLOT %d CARICATO"},
    [MT_SAVE_FAILED] = {"SAVE FAILED", "SPEICHERN FEHLER", "ÉCHEC SAUVEGARDE", "ERROR AL GUARDAR", "ERRORE SALVATAGGIO"},
    [MT_LOAD_FAILED] = {"LOAD FAILED", "LADEN FEHLER", "ÉCHEC CHARGEMENT", "ERROR AL CARGAR", "ERRORE CARICAMENTO"},
    [MT_SAVING] = {"SAVING", "SPEICHERN", "SAUVEGARDE", "GUARDANDO", "SALVATAGGIO"},
    [MT_LOADED_AUTO] = {"LOADED AUTO SAVE", "AUTOSAVE GELADEN", "SAUVE AUTO CHARGÉE", "GUARDADO AUTO CARGADO", "SALVATAGGIO AUTO CARICATO"},
    [MT_CONFIG_FAILED] = {"SETTING NOT SAVED", "EINSTELLUNG FEHLER", "ERREUR RÉGLAGE", "ERROR AL GUARDAR", "ERRORE IMPOSTAZIONE"},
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
int menu_language(void) {
    load_config();
    /* langGetFileNumOffset uses this value as an index into PAL banks in
     * file.c: P (English), g, f, s, i. The LANGUAGE_PAL_* names describe
     * the selection order, not the language of these file offsets. */
    int game = g_LanguageId >= 0 && g_LanguageId < MIYOO_MENU_LANGUAGE_COUNT ? g_LanguageId : MIYOO_MENU_EN;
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
