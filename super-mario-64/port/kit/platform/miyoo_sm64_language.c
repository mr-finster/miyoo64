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
    { "A: YES  B: NO", "A: JA B: NEIN", "A: OUI B: NON" },
    {MIYOO_RESET_ALL_3},
    {MIYOO_RESET_HINT_3},
    {MIYOO_FIXED_3},
    {MIYOO_CHANGE_3},
    { "JUMP", "SPRINGEN", "SAUTER" },
    { "PUNCH, KICK", "SCHLAG, TRITT", "FRAPPER" },
    { "CROUCH, POUND", "DUCKEN, STOSS", "BAISSER, CHARGE" },
    { "CAMERA MODE", "KAMERAMODUS", "MODE CAMÉRA" },
    { "PAUSE", "PAUSE", "PAUSE" },
    { "LOOK AROUND", "UMSEHEN", "REGARDER" },
    { "HOLD: WALK", "LANGSAM", "LENTEMENT" },
    { "CAMERA BACK", "KAMERA ZURÜCK", "CAMÉRA ARRIÈRE" },
    { "CAMERA LEFT", "KAMERA LINKS", "CAMÉRA GAUCHE" },
    { "CAMERA RIGHT", "KAMERA RECHTS", "CAMÉRA DROITE" },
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
#include "miyoo_glyph.inc"

#endif
