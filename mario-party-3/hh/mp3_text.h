#ifndef MP3_TEXT_H
#define MP3_TEXT_H
#ifdef MP3_PAL
#include <stdint.h>
#include "../../kit-i18n/miyoo_common_text.h"
#include "../../kit-i18n/miyoo_utf8.h"
void miyoo_glyph_extended(unsigned cp, uint8_t rows[11]);
int mp3_language(void);
#define MP3_TEXT(...) ((const char *const[]){__VA_ARGS__}[mp3_language()])
#define MP3_TR(id, us) MP3_TEXT(MIYOO_##id##_4)
#define MP3_WIDTH(s,k) miyoo_utf8_width(s,k)
static inline const uint8_t *mp3_glyph(const char **p, uint8_t rows[11]) {
    miyoo_glyph_extended(miyoo_utf8_next(p), rows);
    return rows + 3; /* keep the original baseline, with three rows above it for accents */
}
#else
#define MP3_TEXT(en,de,fr,es) en
#define MP3_TR(id, us) us
#define MP3_WIDTH(s,k) ((int)strlen(s) * 8 * (k))
#endif
/* Same order as the MP3 rows in hh_input.c. */
static inline const char *mp3_action(int row, const char *english)
{
#ifdef MP3_PAL
    static const char *const localized[][3] = {
        { "WÜRFELN, OK", "LANCER LE DÉ, OK", "TIRAR DADO, ACEPTAR" },
        { "ITEM BENUTZEN, ZURÜCK", "OBJET, RETOUR", "USAR OBJETO, ATRÁS" },
        { "ITEMLISTE (NACH B)", "LISTE OBJETS (APRÈS B)", "OBJETOS (TRAS B)" },
        { "VORIGES ITEM", "OBJET PRÉCÉDENT", "OBJETO ANTERIOR" },
        { "UNBENUTZT", "INUTILISÉ", "SIN USO" },
        { "NÄCHSTES ITEM", "OBJET SUIVANT", "OBJETO SIGUIENTE" },
        { "BRETTANSICHT, MINISPIEL", "PLATEAU, MINI-JEUX", "TABLERO, MINIJUEGOS" },
        { "STIMME (SPIELBRETT)", "VOIX (PLATEAU)", "VOZ (TABLERO)" },
        { "KARTE, ÜBUNG BEENDEN", "CARTE, FIN ESSAI", "MAPA, FIN PRÁCTICA" },
        { "PAUSE, MINISPIEL START", "PAUSE, DÉBUT MINI-JEU", "PAUSA, INICIAR JUEGO" },
        { "BEWEGEN, AUSWAHL, MENÜ", "DÉPLACEMENT, MENUS", "MOVER, ELEGIR, MENÚS" },
    };
    int lang = mp3_language();
    if (lang && (unsigned)row < sizeof localized / sizeof localized[0]) return localized[row][lang - 1];
#endif
    return english;
}
#endif
