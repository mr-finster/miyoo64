#ifndef SNAP_PAL_MENU_H
#define SNAP_PAL_MENU_H
#include <stdint.h>
#include "../../kit-i18n/miyoo_common_text.h"
#include "../../kit-i18n/miyoo_utf8.h"
void miyoo_glyph(unsigned cp, uint8_t rows[8]);
/* kit-i18n columns are EN DE FR ES IT. The launcher binds this build to one digest. */
#if SNAP_REGION == 'D'
#define SNAP_COL(en,de,fr,es,it) de
#elif SNAP_REGION == 'F'
#define SNAP_COL(en,de,fr,es,it) fr
#elif SNAP_REGION == 'S'
#define SNAP_COL(en,de,fr,es,it) es
#elif SNAP_REGION == 'I'
#define SNAP_COL(en,de,fr,es,it) it
#else
#error Unknown Snap region
#endif
#define SNAP_EXPAND(...) SNAP_COL(__VA_ARGS__)
#define TR(id) SNAP_EXPAND(MIYOO_##id##_5)
#define PAL(de,fr,es,it) SNAP_COL("", de,fr,es,it)
#define SNAP_SLOT PAL("< PLATZ %d >", "< SLOT %d >", "< RANURA %d >", "< SLOT %d >")
#define SNAP_AUTO PAL("< AUTOSAVE >", "< SAUVEGARDE AUTO >", "< AUTOGUARDADO >", "< SALVATAGGIO AUTO >")
#define SNAP_WAIT PAL("BITTE WARTEN","VEUILLEZ PATIENTER","ESPERA","ATTENDI")
#define SNAP_SWAP PAL("%s %s? A: JA B: NEIN","%s %s ? A: OUI B: NON","%s %s? A: SÍ B: NO","%s %s? A: SÌ B: NO")
#define SNAP_SHOOT PAL("FOTO / POKÉMON-FUTTER","PHOTO / NOURRITURE","FOTO / COMIDA POKÉMON","FOTO / CIBO POKÉMON")
#define SNAP_THROW PAL("RAUCHBALL / ZURÜCK","AGASS'BALL / RETOUR","PESTEBALL / ATRÁS","PESTER BALL / INDIETRO")
#define SNAP_AIM PAL("ZIELEN (KAMERA)","VISER (APPAREIL)","APUNTAR (CÁMARA)","MIRA (FOTOCAMERA)")
#define SNAP_DASH PAL("BESCHLEUNIGEN","ACCÉLÉRER","ACELERAR","ACCELERA")
#define SNAP_AHEAD PAL("NACH VORN SCHAUEN","REGARDER DEVANT","MIRAR AL FRENTE","GUARDA AVANTI")
#define SNAP_FLUTE PAL("POKÉFLÖTE","POKÉFLÛTE","POKÉ FLAUTA","POKÉFLAUTO")
#define SNAP_LEFT PAL("NACH LINKS SCHAUEN","REGARDER À GAUCHE","MIRAR A LA IZQUIERDA","GUARDA A SINISTRA")
#define SNAP_RIGHT PAL("NACH RECHTS SCHAUEN","REGARDER À DROITE","MIRAR A LA DERECHA","GUARDA A DESTRA")
#define SNAP_PAUSE PAL("PAUSE","PAUSE","PAUSA","PAUSA")
#define SNAP_SLOW PAL("FEINZIELEN (HALTEN)","VISÉE FINE (TENIR)","PRECISIÓN (MANTÉN)","MIRA FINE (TIENI)")
#define SNAP_LOOK PAL("UMSEHEN / ZIELEN","REGARDER / VISER","MIRAR / APUNTAR","GUARDA / MIRA")
#endif
