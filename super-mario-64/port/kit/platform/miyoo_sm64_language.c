#include "sm64_menu_language.h"
#if defined(MIYOO) && defined(VERSION_EU)
#include "miyoo_common_text.h"
#include "miyoo_language.h"
#include <stdio.h>
#include <string.h>
#include "savestate.h"
#include "miyoo_font.h"
extern const char *port_save_dir(void);
extern unsigned short eu_get_language(void);
extern int port_sm64_saved_language(void);
static int choice SAVESTATE_EXCLUDE, loaded SAVESTATE_EXCLUDE, ready SAVESTATE_EXCLUDE;
static const char *const codes[] = { "AUTO", "EN", "DE", "FR" };
static int path(char *out, size_t n) {
    const char *dir = port_save_dir();
    int len;
    if (!dir || !*dir) return 0;
    len = snprintf(out, n, "%s/menu-language.cfg", dir);
    return len >= 0 && (size_t)len < n;
}
int sm64_menu_choice(void) {
    char name[512], line[32]; FILE *f;
    if (loaded) return choice;
    loaded = 1;
    if (!path(name, sizeof(name)) || !(f = fopen(name, "r"))) return choice;
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        for (int i = 0; i < 4; ++i) if (!strcmp(line, codes[i])) { choice = i; break; }
    }
    fclose(f); return choice;
}
int sm64_menu_set(int value) {
    char name[512], tmp[520]; FILE *f; int n, ok;
    if (value < 0 || value > 3 || !path(name, sizeof(name))) return 0;
    n = snprintf(tmp, sizeof(tmp), "%s.tmp", name);
    if (n < 0 || (size_t)n >= sizeof(tmp) || !(f = fopen(tmp, "w"))) return 0;
    ok = fprintf(f, "%s\n", codes[value]) > 0;
    if (fclose(f)) ok = 0;
    if (!ok || rename(tmp, name)) { remove(tmp); return 0; }
    choice = value; loaded = 1; return 1;
}
void sm64_menu_game_ready(void) { ready = 1; }
/* eu_get_language order: English, French, German. */
static int language(void) {
    int c = sm64_menu_choice();
    int game = MIYOO_MENU_EN;
    if (!c) {
        switch (ready ? eu_get_language() : port_sm64_saved_language()) {
        case 1: game = MIYOO_MENU_FR; break;
        case 2: game = MIYOO_MENU_DE; break;
        }
    }
    return miyoo_menu_resolve(c ? c - 1 : MIYOO_MENU_AUTO, game, MIYOO_MENU_EN_DE_FR);
}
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
    { "<  AUTO SAVE  >", "< AUTOSAVE >", "< SAUVEGARDE AUTO >" },
    { "<   SLOT %d   >", "< PLATZ %d >", "< SLOT %d >" },
    {MIYOO_SURE_3},
    {MIYOO_USED_3},
    {MIYOO_FREE_3},
    { "A: OK  B/MENU: BACK", "A: OK  B/MENU: ZURÜCK", "A: OK  B/MENU: RETOUR" },
    {MIYOO_ACCEPT_3},
    {MIYOO_BACK_3},
    { MIYOO_RESUME_GAME_3 },
    { MIYOO_NEW_GAME_3 },
    { MIYOO_RESET_GAME_3 },
 {MIYOO_RESET_SURE_3},
 {MIYOO_RESET_CANCEL_3},
    { MIYOO_RESET_WARNING_3 },
    {MIYOO_SAVING_3},
    {MIYOO_SAVE_FAILED_3},
    {MIYOO_LOAD_FAILED_3},
    {MIYOO_SAVED_3},
    {MIYOO_LOADED_3},
    {MIYOO_LOADED_AUTO_3},
    {MIYOO_RESET_DEFAULT_3},
    {MIYOO_PRESS_3},
    {MIYOO_PRESS_NEW_3},
    {MIYOO_SWAP_3},
    {MIYOO_TAKE_3},
    { "%s %.10s? A: YES  B: NO", "%s %.10s? A: JA B: NEIN", "%s %.10s? A: OUI B: NON" },
    {MIYOO_RESET_ALL_3},
    {MIYOO_RESET_HINT_3},
    {MIYOO_FIXED_3},
    {MIYOO_CHANGE_3},
    { "JUMP", "SPRINGEN", "SAUTER" },
    { "PUNCH, KICK", "SCHLAG, TRITT", "FRAPPER" },
    { "CROUCH, POUND", "DUCKEN, STOSS", "BAISSER, CHARGE" },
    { "CAMERA MODE", "KAMERAMODUS", "MODE CAMÉRA" },
    { "PAUSE", "PAUSE", "PAUSE" },
    { "CAMERA", "KAMERA", "CAMÉRA" },
    { "MOVE", "BEWEGEN", "BOUGER" },
    { "LEFT/RIGHT: CHANGE", "LINKS/RECHTS: ÄNDERN", "GAUCHE/DROITE: MODIFIER" },
    { "CONFIG SAVE FAILED", "EINSTELLUNG FEHLER", "ÉCHEC RÉGLAGE" },
    { "Looking on the SD card", "Suche auf der SD-Karte", "Recherche sur la carte SD" },
    { "First start: building the game", "Erster Start: Spiel wird erstellt", "Premier lancement : création du jeu" },
    { "data from your ROM.", "Daten aus deiner ROM.", "Données de votre ROM." },
    { "This happens once.", "Dies geschieht nur einmal.", "Une seule fois." },
    { "Press any button to quit.", "Taste drücken zum Beenden.", "Appuyez pour quitter." },
    { "Looking for your ROM", "ROM wird gesucht", "Recherche de la ROM" },
    { "Reading the ROM", "ROM wird gelesen", "Lecture de la ROM" },
    { "Checking the ROM", "ROM wird geprüft", "Vérification de la ROM" },
    { "Extracting", "Entpacken", "Extraction" },
    { "Checking the data", "Daten werden geprüft", "Vérification des données" },
    { "Linking the data", "Daten werden verknüpft", "Liaison des données" },
    { "Saving", "Speichern", "Enregistrement" },
    { "Finishing the copy", "Kopie wird abgeschlossen", "Fin de la copie" },
    { "Done", "Fertig", "Terminé" },
    { "No usable Super Mario 64 ROM.", "Keine nutzbare Super Mario 64 ROM.", "ROM Super Mario 64 inutilisable." },
    { "No Super Mario 64 ROM found.", "Keine Super Mario 64 ROM gefunden.", "ROM Super Mario 64 introuvable." },
    { "Put your Europe ROM on the SD card.", "Europe-ROM auf SD-Karte ablegen.", "Placez la ROM Europe sur la carte SD." },
    { "anywhere on the SD card.", "Auf der SD-Karte.", "Sur la carte SD." },
    { "It must be the Europe cart's dump.", "Eine Europe-ROM wird benötigt.", "Une ROM Europe est nécessaire." },
    { "Cannot extract the game data:", "Spieldaten können nicht entpackt werden:", "Extraction des données impossible :" },
    { "recipes.bin is corrupt.", "recipes.bin ist beschädigt.", "recipes.bin est corrompu." },
    { "This isn't the expected ROM data.", "ROM-Daten stimmen nicht.", "Les données ROM sont incorrectes." },
    { "It must be the Europe cart.", "Eine Europe-ROM wird benötigt.", "Une ROM Europe est nécessaire." },
    { "See console.log for details.", "Details stehen in console.log.", "Détails dans console.log." },
};
const char *sm64_menu_tr(const char *text) {
    int lang = language();
    for (unsigned i = 0; i < sizeof(catalog)/sizeof(catalog[0]); ++i)
        if (!strcmp(text, catalog[i][0])) return catalog[i][lang];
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
