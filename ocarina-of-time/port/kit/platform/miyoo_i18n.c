#include "miyoo_i18n.h"
#include "miyoo_common_text.h"
#include "miyoo_language.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "miyoo_font.h"
#include "savestate.h"

extern const char *port_save_path(const char *name) __attribute__((weak));
extern const char *miyoo_data_dir(void) __attribute__((weak));
extern int port_oot_language(void) __attribute__((weak));

/* Catalog columns: English, German, French, Spanish. Keep strings short enough for the panel;
 * format-bearing messages use the same %d placeholder in every column. */
static const char *const tr[MT_COUNT][4] = {
 [MT_RESUME]={"RESUME","FORTSETZEN","REPRENDRE","CONTINUAR"},
 [MT_SAVE]={"SAVE STATE","SPIELSTAND SPEICHERN","SAUVER L'ÉTAT","GUARDAR ESTADO"},
 [MT_LOAD]={"LOAD STATE","SPIELSTAND LADEN","CHARGER L'ÉTAT","CARGAR ESTADO"},
 [MT_CONTROLS]={"CONTROLS","STEUERUNG","COMMANDES","CONTROLES"},
 [MT_OPTIONS]={"OPTIONS","OPTIONEN","OPTIONS","OPCIONES"},
 [MT_LANGUAGE]={"LANGUAGE","SPRACHE","LANGUE","IDIOMA"},
 [MT_EXIT]={"EXIT GAME","SPIEL BEENDEN","QUITTER","SALIR DEL JUEGO"},
 [MT_AUTO]={"AUTO","AUTO","AUTO","AUTO"}, [MT_ENGLISH]={"English","Englisch","Anglais","Inglés"},
 [MT_GERMAN]={"Deutsch","Deutsch","Allemand","Alemán"}, [MT_FRENCH]={"Français","Französisch","Français","Francés"},
 [MT_SPANISH]={"Español","Spanisch","Espagnol","Español"},
 [MT_SLOT]={"<   SLOT %d   >","< PLATZ %d >","< SLOT %d >","< RANURA %d >"},
 [MT_AUTO_SAVE]={"< AUTO SAVE >","< AUTOSAVE >","< SAUVEGARDE AUTO >","< GUARDADO AUTO >"},
 [MT_SURE]={"ARE YOU SURE? (A)","SICHER? (A)","CONFIRMER ? (A)","¿SEGURO? (A)"},
 [MT_USED]={"USED","BELEGT","UTILISÉ","USADO"}, [MT_FREE]={"FREE","FREI","LIBRE","LIBRE"},
 [MT_BACK_HINT]={"A: SELECT   B/MENU: BACK","A: BESTÄTIGEN   B/MENU: ZURÜCK","A: CHOISIR   B/MENU: RETOUR","A: ELEGIR   B/MENU: ATRÁS"},
 [MT_RESUME_GAME]={MIYOO_RESUME_GAME_4}, [MT_NEW_GAME]={MIYOO_NEW_GAME_4},
 [MT_CONTROLS_TITLE]={"CONTROLS","STEUERUNG","COMMANDES","CONTROLES"}, [MT_N64]={"N64","N64","N64","N64"}, [MT_MIYOO]={"MIYOO","MIYOO","MIYOO","MIYOO"},
 [MT_PRESS]={"PRESS...","DRÜCKEN...","APPUYEZ...","PULSAR..."}, [MT_RESET_DEFAULT]={"RESET TO DEFAULT","STANDARDWERTE","PAR DÉFAUT","VALORES INICIALES"},
 [MT_PRESS_NEW]={"PRESS THE NEW BUTTON  MENU: CANCEL","NEUE TASTE DRÜCKEN  MENU: ABBRUCH","APPUYEZ  MENU : ANNULER","PULSE  MENU: CANCELAR"},
 [MT_MENU_CANCEL]={"MENU: CANCEL","MENU: ABBRUCH","MENU : ANNULER","MENU: CANCELAR"},
 [MT_SWAP_WITH]={"SWAP WITH","TAUSCHEN MIT","ÉCHANGER AVEC","CAMBIAR CON"}, [MT_TAKE_FROM]={"TAKE FROM","ÜBERNEHMEN VON","PRENDRE À","TOMAR DE"},
 [MT_YES_NO]={"A: YES  B: NO","A: JA  B: NEIN","A: OUI  B: NON","A: SI  B: NO"},
 [MT_RESET_ALL]={"RESET ALL? A: YES  B: NO","ALLE ZURÜCKSETZEN? A: JA B: NEIN","TOUT RÉINITIALISER ? A: OUI B: NON","¿REINICIAR TODO? A: SÍ B: NO"},
 [MT_FIXED_BACK]={"FIXED   B: BACK","FEST   B: ZURÜCK","FIXE   B: RETOUR","FIJO   B: ATRÁS"},
 [MT_CHANGE_BACK]={"A: CHANGE   B: BACK","A: ÄNDERN   B: ZURÜCK","A: MODIFIER   B: RETOUR","A: CAMBIAR   B: ATRÁS"},
 [MT_SAVED_SLOT]={"SAVED SLOT %d","PLATZ %d GESPEICHERT","SLOT %d SAUVE","RANURA %d GUARDADA"},
 [MT_LOADED_SLOT]={"LOADED SLOT %d","PLATZ %d GELADEN","SLOT %d CHARGE","RANURA %d CARGADA"},
 [MT_SAVE_FAILED]={"SAVE FAILED","SPEICHERN FEHLGESCHLAGEN","ECHEC SAUVEGARDE","ERROR AL GUARDAR"},
 [MT_LOAD_FAILED]={"LOAD FAILED","LADEN FEHLGESCHLAGEN","ECHEC CHARGEMENT","ERROR AL CARGAR"},
 [MT_GAME_SAVE_FAILED]={"GAME SAVE FAILED","SPIELSTAND FEHLER","ERREUR SAUVEGARDE","ERROR DE GUARDADO"},
 [MT_RESET_HINT]={"A: RESET   B: BACK","A: RESET   B: ZURÜCK","A: RÉINITIALISER   B: RETOUR","A: REINICIAR   B: ATRÁS"},
 [MT_SAVING]={"SAVING","SPEICHERN","SAUVEGARDE","GUARDANDO"},
 [MT_LOADED_AUTO]={"LOADED AUTO SAVE","AUTOSAVE GELADEN","SAUVEGARDE AUTO CHARGÉE","GUARDADO AUTO CARGADO"},
 [MT_RESET_GAME]={MIYOO_RESET_GAME_4},
 [MT_RESET_WARNING]={MIYOO_RESET_WARNING_4},
};
static int manual SAVESTATE_EXCLUDE = MIYOO_AUTO;
static int loaded SAVESTATE_EXCLUDE;
static int preview SAVESTATE_EXCLUDE = MIYOO_MANUAL_AUTO;
static int clamp_lang(int l) { return l >= MIYOO_EN && l <= MIYOO_FR ? l : MIYOO_EN; }
static void load_config(void) {
    char path[640], b[32]; FILE *f;
    if (loaded) return;
    loaded = 1;
    if (port_save_path) snprintf(path,sizeof path,"%s",port_save_path("menu-language.cfg"));
    else if (miyoo_data_dir) snprintf(path,sizeof path,"%s/menu-language.cfg",miyoo_data_dir());
    else return;
    f=fopen(path,"r"); if (!f) return;
    if (fgets(b,sizeof b,f)) { b[strcspn(b,"\r\n")]=0;
        if (!strcmp(b,"AUTO")) manual=MIYOO_AUTO;
        else if (!strcmp(b,"EN")) manual=MIYOO_EN; else if (!strcmp(b,"DE")) manual=MIYOO_DE;
        else if (!strcmp(b,"FR")) manual=MIYOO_FR;
    } fclose(f);
}
void miyoo_i18n_choose(int l) {
    static const char *const code[]={"EN","DE","FR","ES"}; char path[640],tmp[672]; FILE *f;
    manual = l == MIYOO_AUTO ? MIYOO_AUTO : clamp_lang(l); loaded=1;
    if (port_save_path) snprintf(path,sizeof path,"%s",port_save_path("menu-language.cfg"));
    else if (miyoo_data_dir) snprintf(path,sizeof path,"%s/menu-language.cfg",miyoo_data_dir());
    else return;
    snprintf(tmp,sizeof tmp,"%s.tmp",path); f=fopen(tmp,"w"); if (!f) return;
    fprintf(f,"%s\n",manual==MIYOO_AUTO?"AUTO":code[manual]);
    if (fclose(f)==0) rename(tmp,path); else remove(tmp);
}
int miyoo_i18n_manual(void) { load_config(); return manual; }
int miyoo_i18n_language(void) {
    load_config();
    int selected = preview != MIYOO_MANUAL_AUTO ? preview : manual;
    int game = selected == MIYOO_AUTO && port_oot_language ? port_oot_language() : MIYOO_MENU_EN;
    return miyoo_menu_resolve(selected, game, MIYOO_MENU_EN_DE_FR);
}
void miyoo_i18n_preview(int l) { preview=l==MIYOO_MANUAL_AUTO?MIYOO_MANUAL_AUTO:l==MIYOO_AUTO?MIYOO_AUTO:clamp_lang(l); }
const char *miyoo_i18n(enum miyoo_text_id id) {
    if ((unsigned)id>=MT_COUNT) return "?";
    if (id==MT_AUTO && miyoo_i18n_manual()==MIYOO_AUTO && preview==MIYOO_MANUAL_AUTO) return tr[id][MIYOO_EN];
    return tr[id][miyoo_i18n_language()];
}
const char *miyoo_option_text(const char *text) {
    static const char *const rows[][3] = {
        {"CONTROLS","STEUERUNG","COMMANDES"}, {"STYLE","STIL","STYLE"},
        {"FINE AIM","FEINES ZIELEN","VISEE FINE"}, {"FINE AIM START","ZIELEN START","VISEE DEBUT"},
        {"FINE AIM FULL AT","ZIELEN VOLL BEI","VISEE MAX A"}, {"PICTURE","BILD","IMAGE"},
        {"CRT OVERLAY","CRT-FILTER","FILTRE CRT"}, {"PRERENDERED ROOMS","VORGERENDERTE RAEUME","DECORS PRERENDUS"},
        {"DIALOG TEXT","DIALOGTEXT","TEXTE DIALOGUE"}, {"SMOOTH HUD","WEICHES HUD","HUD LISSE"},
        {"DEKU WATER GRAIN","DEKU-WASSERKORN","GRAIN EAU MOJO"}, {"SOUND","TON","SON"},
        {"SOFT SOUND CUTS","WEICHE TONBLENDEN","FONDUS SONORES"}, {"ON","AN","OUI"}, {"OFF","AUS","NON"},
        {"FOLLOW LINK","LINK FOLGEN","SUIVRE LINK"}, {"CENTRED","ZENTRIERT","CENTRE"},
        {"SQUEEZED","GESTAUCHT","COMPRIME"}, {"N64 SIZE","N64-GROESSE","TAILLE N64"}, {"NARROW","SCHMAL","ETROIT"},
        {"MODERN: X JUMPS (C-LEFT ON SELECT), RUN AFTER A ROLL, STEER ROLLS","MODERN: X SPRINGT (C-LINKS AUF SELECT), NACH ROLLE LAUFEN, ROLLE LENKEN","MODERNE : X SAUTE (C-GAUCHE SUR SELECT), COURIR APRES ROULADE, LA DIRIGER"},
        {"AIMING AND FIRST PERSON: THE D-PAD STARTS GENTLY, THEN SPEEDS UP","ZIELEN UND EGOSICHT: STEUERKREUZ STARTET LANGSAM UND WIRD SCHNELLER","VISEE ET VUE SUBJECTIVE : LA CROIX DEMARRE LENTEMENT PUIS ACCELERE"},
        {"FINE AIM: HOW HARD THE D-PAD PUSHES AT FIRST","FEINES ZIELEN: ANFANGSSTAERKE DES STEUERKREUZES","VISEE FINE : FORCE INITIALE DE LA CROIX"},
        {"FINE AIM: WHEN A HELD D-PAD REACHES FULL SPEED","FEINES ZIELEN: WANN DAS STEUERKREUZ VOLLE GESCHWINDIGKEIT ERREICHT","VISEE FINE : DELAI AVANT LA VITESSE MAXIMALE DE LA CROIX"},
        {"IN-BETWEEN FRAMES: SMOOTHER MOTION, THE SAME GAME SPEED","ZWISCHENBILDER: FLUESSIGERE BEWEGUNG BEI GLEICHER SPIELZEIT","IMAGES INTERMEDIAIRES : MOUVEMENT FLUIDE, MEME VITESSE DE JEU"},
        {"SCANLINES ON EVERY GAME LINE, ROUNDED CORNERS; A TEST","SCANLINES AUF JEDER SPIELZEILE, RUNDE ECKEN; TEST","LIGNES SUR CHAQUE LIGNE DU JEU, COINS ARRONDIS ; TEST"},
        {"TRUE SHAPE, THE VIEW FOLLOWING LINK OR CENTRED; OR SQUEEZED TO FIT","ORIGINALFORM MIT LINK ODER ZENTRIERT; ODER GESTAUCHT","FORME D'ORIGINE SUIVANT LINK OU CENTREE ; OU COMPRIMEE"},
        {"THE LETTERS AT THE N64'S SIZE, OR THE OLD NARROWER BOX","SCHRIFT IN N64-GROESSE ODER ALTES SCHMALES FENSTER","LETTRES A LA TAILLE N64 OU ANCIEN CADRE PLUS ETROIT"},
        {"HUD, SPRITES AND TEXT SMOOTHED; OFF: PLAIN SCALING","HUD, SPRITES UND TEXT GLAETTEN; AUS: EINFACHE SKALIERUNG","LISSER HUD, SPRITES ET TEXTE ; NON : MISE A L'ECHELLE SIMPLE"},
        {"THE DEKU TREE BASEMENT WATER'S FINE GRAIN; OFF IS A LITTLE FASTER","FEINES WASSERKORN IM DEKU-KELLER; AUS IST ETWAS SCHNELLER","GRAIN FIN DE L'EAU AU SOUS-SOL MOJO ; NON EST UN PEU PLUS RAPIDE"},
        {"SOUND FADES AROUND THE MENU AND LOADS; OFF: HARD CUTS","TON BEIM MENUE UND LADEN BLENDEN; AUS: HARTE SCHNITTE","FONDUS SONORES AU MENU ET AU CHARGEMENT ; NON : COUPURES NETTES"},
        {"* RESTART TO APPLY   B: BACK","* NEUSTART NOETIG   B: ZURUECK","* REDEMARRER   B: RETOUR"},
        {"APPLIES AFTER A RESTART   B: BACK","NACH NEUSTART AKTIV   B: ZURUECK","ACTIF APRES REDEMARRAGE   B: RETOUR"},
        {"LEFT/RIGHT: CHANGE   B: BACK","LINKS/RECHTS: AENDERN   B: ZURUECK","GAUCHE/DROITE: MODIFIER   B: RETOUR"},
        {"ACTION","AKTION","ACTION"}, {"SWORD","SCHWERT","EPEE"}, {"Z-TARGET","ZIELEN","CIBLAGE"},
        {"SHIELD","SCHILD","BOUCLIER"}, {"PAUSE (ON RELEASE)","PAUSE (LOSLASSEN)","PAUSE (RELACHER)"},
        {"FIRST PERSON, NAVI","EGOSICHT, NAVI","VUE SUBJECTIVE, NAVI"}, {"ITEM","OBJEKT","OBJET"},
        {"ITEM (MODERN: JUMP)","OBJEKT (MODERN: SPRUNG)","OBJET (MODERNE : SAUT)"},
        {"MAP","KARTE","CARTE"}, {"MOVE","BEWEGEN","BOUGER"}, {"OCARINA: D-PAD","OKARINA: STEUERKREUZ","OCARINA : CROIX"},
    };
    if (!text) return "";
    for (size_t i=0;i<sizeof rows/sizeof rows[0];i++) if (!strcmp(text,rows[i][0])) return rows[i][miyoo_i18n_language()];
    return text;
}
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
