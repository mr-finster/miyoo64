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
extern int port_pal_language(void) __attribute__((weak));

/* Catalog columns: English, German, French, Spanish. Keep strings short enough for the panel;
 * format-bearing messages use the same %d placeholder in every column. */
static const char *const tr[MT_COUNT][4] = {
 [MT_RESUME]={MIYOO_RESUME_4},
 [MT_SAVE]={MIYOO_SAVE_4},
 [MT_LOAD]={MIYOO_LOAD_4},
 [MT_CONTROLS]={MIYOO_CONTROLS_4},
 [MT_LANGUAGE]={MIYOO_LANGUAGE_4},
 [MT_EXIT]={MIYOO_EXIT_4},
 [MT_AUTO]={"AUTO","AUTO","AUTO","AUTO"}, [MT_ENGLISH]={"English","Englisch","Anglais","Inglés"},
 [MT_GERMAN]={"Deutsch","Deutsch","Allemand","Alemán"}, [MT_FRENCH]={"Français","Französisch","Français","Francés"},
 [MT_SPANISH]={"Español","Spanisch","Espagnol","Español"},
 [MT_SLOT]={"<   SLOT %d   >","< PLATZ %d >","< SLOT %d >","< RANURA %d >"},
 [MT_AUTO_SAVE]={"< AUTO SAVE >","< AUTOSAVE >","< SAUVEGARDE AUTO >","< GUARDADO AUTO >"},
 [MT_SURE]={MIYOO_SURE_4},
 [MT_USED]={MIYOO_USED_4}, [MT_FREE]={MIYOO_FREE_4},
 [MT_BACK_HINT]={"A: SELECT   B/MENU: BACK","A: BESTÄTIGEN   B/MENU: ZURÜCK","A: CHOISIR   B/MENU: RETOUR","A: ELEGIR   B/MENU: ATRÁS"},
 [MT_RESUME_GAME]={MIYOO_RESUME_GAME_4}, [MT_NEW_GAME]={MIYOO_NEW_GAME_4},
 [MT_CONTROLS_TITLE]={"CONTROLS","STEUERUNG","COMMANDES","CONTROLES"}, [MT_N64]={"N64","N64","N64","N64"}, [MT_MIYOO]={"MIYOO","MIYOO","MIYOO","MIYOO"},
 [MT_PRESS]={MIYOO_PRESS_4}, [MT_RESET_DEFAULT]={MIYOO_RESET_DEFAULT_4},
 [MT_PRESS_NEW]={MIYOO_PRESS_NEW_4},
 [MT_MENU_CANCEL]={"MENU: CANCEL","MENU: ABBRUCH","MENU : ANNULER","MENU: CANCELAR"},
 [MT_SWAP_WITH]={MIYOO_SWAP_4}, [MT_TAKE_FROM]={MIYOO_TAKE_4},
 [MT_YES_NO]={"A: YES  B: NO","A: JA  B: NEIN","A: OUI  B: NON","A: SI  B: NO"},
 [MT_RESET_ALL]={MIYOO_RESET_ALL_4},
 [MT_FIXED_BACK]={MIYOO_FIXED_4},
 [MT_CHANGE_BACK]={MIYOO_CHANGE_4},
 [MT_SAVED_SLOT]={MIYOO_SAVED_4},
 [MT_LOADED_SLOT]={MIYOO_LOADED_4},
 [MT_SAVE_FAILED]={MIYOO_SAVE_FAILED_4},
 [MT_LOAD_FAILED]={MIYOO_LOAD_FAILED_4},
 [MT_GAME_SAVE_FAILED]={MIYOO_GAME_SAVE_FAILED_4},
 [MT_RESET_HINT]={MIYOO_RESET_HINT_4},
 [MT_SAVING]={MIYOO_SAVING_4},
 [MT_LOADED_AUTO]={MIYOO_LOADED_AUTO_4},
 [MT_RESET_GAME]={MIYOO_RESET_GAME_4},
 [MT_RESET_SURE]={MIYOO_RESET_SURE_4},
 [MT_RESET_CANCEL]={MIYOO_RESET_CANCEL_4},
 [MT_ACCEPT_HINT]={MIYOO_ACCEPT_4}, [MT_NAV_BACK_HINT]={MIYOO_BACK_4},
 [MT_RESET_WARNING]={MIYOO_RESET_WARNING_4}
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
    int game = selected == MIYOO_AUTO && port_pal_language ? port_pal_language() : MIYOO_MENU_EN;
    return miyoo_menu_resolve(selected, game, MIYOO_MENU_EN_DE_FR);
}
void miyoo_i18n_preview(int l) { preview=l==MIYOO_MANUAL_AUTO?MIYOO_MANUAL_AUTO:l==MIYOO_AUTO?MIYOO_AUTO:clamp_lang(l); }
const char *miyoo_i18n(enum miyoo_text_id id) {
    if ((unsigned)id>=MT_COUNT) return "?";
    if (id==MT_AUTO && miyoo_i18n_manual()==MIYOO_AUTO && preview==MIYOO_MANUAL_AUTO) return tr[id][MIYOO_EN];
    return tr[id][miyoo_i18n_language()];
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
