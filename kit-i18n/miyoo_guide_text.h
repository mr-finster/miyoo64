#ifndef GUIDE_STRINGS_H
#define GUIDE_STRINGS_H
#include "miyoo_i18n.h"
enum { GS_ALL,GS_OPEN,GS_BUILD,GS_EXPERT,GS_EXPLORER,GS_DISCOVER,GS_HINT,GS_SOLUTION,GS_NO_HINT,GS_EMPTY,GS_LIST,GS_DETAIL,GS_DETAIL_HINT,GS_ERROR,GS_FILTER,GS_CHOOSE,GS_CHOOSE_KEYS,GS_SWITCH,GS_SWITCH_SHORT,GS_NO_GUIDES,GS_FILTER_KEYS,GS_FILTER_EXTRA,GS_IMAGE_TITLE,GS_CONFIRM,GS_IMAGE_PREVIEW,GS_GROUPS,GS_CHOOSE_EMPTY_KEYS,GS_FILTER_SHORT,GS_COMPLETED,GS_SHOW_ALL,GS_AUTOMATIC,GS_MANUAL,GS_MANUAL_CHECK,GS_GENERATE_IMAGES,GS_CREATING_IMAGES,GS_IMAGE_DECIDE,GS_IMAGES_ADDED,GS_IMAGES_PRESENT,GS_IMAGES_NO_ROM,GS_IMAGES_WRONG_ROM,GS_IMAGES_NO_SHA,GS_IMAGES_NO_TOOL,GS_IMAGES_FAILED,GS_COUNT };
static const char *const guide_strings[GS_COUNT][4]={
 [GS_IMAGES_ADDED]={"Images added.","Bilder ergänzt.","Images ajoutées.","Imágenes añadidas."},
 [GS_IMAGES_PRESENT]={"Images already present.","Bilder bereits vorhanden.","Images déjà présentes.","Imágenes ya presentes."},
 [GS_IMAGES_NO_ROM]={"ROM missing or unreadable.","ROM fehlt oder ist nicht lesbar.","ROM absente ou illisible.","ROM ausente o ilegible."},
 [GS_IMAGES_WRONG_ROM]={"Wrong ROM revision.","Falsche ROM-Version.","Mauvaise version ROM.","Versión ROM incorrecta."},
 [GS_IMAGES_NO_SHA]={"sha256sum unavailable.","sha256sum fehlt.","sha256sum absent.","Falta sha256sum."},
 [GS_IMAGES_NO_TOOL]={"Converter missing or not executable.","Konverter fehlt oder ist nicht ausführbar.","Convertisseur absent.","Falta el conversor."},
 [GS_IMAGES_FAILED]={"Image generation failed or incomplete.","Bilderzeugung fehlgeschlagen oder unvollständig.","Génération échouée ou incomplète.","Generación fallida o incompleta."},
 [GS_IMAGE_DECIDE]={"A: Generate   B: Cancel","A: Erstellen   B: Abbrechen","A: Créer   B: Annuler","A: Crear   B: Cancelar"},
 [GS_GENERATE_IMAGES]={"Add ROM images","ROM-Bilder ergänzen","Ajouter les images ROM","Añadir imágenes ROM"},
 [GS_CREATING_IMAGES]={"Creating images...","Bilder werden erstellt...","Création des images...","Creando imágenes..."},
 [GS_COMPLETED]={"Completed","Erledigt","Terminés","Completados"},
 [GS_SHOW_ALL]={"Show all groups","Alle Gruppen anzeigen","Afficher tous les groupes","Mostrar todos los grupos"},
 [GS_AUTOMATIC]={"Automatic","Automatisch","Automatique","Automático"},
 [GS_MANUAL]={"Manual","Manuell","Manuel","Manual"},
 [GS_MANUAL_CHECK]={"Manual check","Manuell prüfen","Vérification manuelle","Comprobación manual"},
 [GS_FILTER_SHORT]={"Filter","Filter","Filtre","Filtro"},
 [GS_GROUPS]={"Groups","Gruppen","Groupes","Grupos"},
 [GS_CHOOSE_EMPTY_KEYS]={"B: Back","B: Zurück","B: Retour","B: Volver"},
 [GS_CONFIRM]={"A/B: Back","A/B: Zurück","A/B: Retour","A/B: Volver"},
 [GS_IMAGE_PREVIEW]={"Y: Image status","Y: Bildstatus","Y: État des images","Y: Estado de imágenes"},
 [GS_IMAGE_TITLE]={"Guide images","Guide-Bilder","Images du guide","Imágenes de guía"},
 [GS_FILTER_KEYS]={"UP/DOWN: Select   A: Apply   B/X: Back","AUF/AB: Auswahl   A: Anwenden   B/X: Zurück","HAUT/BAS: Choisir   A: Appliquer   B/X: Retour","ARRIBA/ABAJO: Elegir   A: Aplicar   B/X: Volver"},
 [GS_FILTER_EXTRA]={"Y: Only group   SELECT: Images","Y: Nur Gruppe   SELECT: Bilder","Y: Groupe seul   SELECT: Images","Y: Solo grupo   SELECT: Imágenes"},
 [GS_SWITCH]={"UP/DOWN: Move   B: Back   SELECT: Images","HOCH/RUNTER: Auswahl   B: Zurück   SELECT: Bilder","HAUT/BAS: Choisir   B: Retour   SELECT: Images","ARRIBA/ABAJO: Elegir   B: Volver   SELECT: Imágenes"},
 [GS_SWITCH_SHORT]={"SELECT: Images","SELECT: Bilder","SELECT : Images","SELECT: Imágenes"},
 [GS_NO_GUIDES]={"No guides installed","Kein Guide installiert","Aucun guide installé","No hay guías instaladas"},
 [GS_ALL]={"All","Alle","Tous","Todos"},
 [GS_OPEN]={"Open only","Nur offene","À faire","Pendientes"},
 [GS_BUILD]={"Peril build","Peril-Build","Mode péril","Modo peligro"},
 [GS_EXPERT]={"EXPERT","EXPERTE","EXPERT","EXPERTO"},
 [GS_EXPLORER]={"EXPLORER","ENTDECKER","EXPLORATEUR","EXPLORADOR"},
 [GS_DISCOVER]={"1 Explore","1 Entdecken","1 Découvrir","1 Descubrir"},
 [GS_HINT]={"2 Hint","2 Hinweis","2 Indice","2 Pista"},
 [GS_SOLUTION]={"3 Solution","3 Lösung","3 Solution","3 Solución"},
 [GS_NO_HINT]={"No hints yet. Press right to reach the solution.","Für diesen Eintrag sind noch keine gestuften Hinweise vorhanden. Rechts bis Stufe 3: Lösung.","Pas encore d’indices. À droite : solution.","Aún no hay pistas. Pulsa derecha para ver la solución."},
 [GS_EMPTY]={"No entries match this filter.","Keine Einträge für diesen Filter.","Aucune entrée pour ce filtre.","No hay entradas para este filtro."},
 [GS_LIST]={"A: Check   Y: Details   X: Filter   LEFT/RIGHT: Chapter","A: Haken   Y: Details   X: Filter   LINKS/RECHTS: Kapitel","A: Cocher   Y: Détails   X: Filtre   GAUCHE/DROITE: Chapitre","A: Marcar   Y: Detalles   X: Filtro   IZQ./DER.: Capítulo"},
 [GS_DETAIL]={"UP/DOWN: SCROLL   A: CHECK   B: BACK","HOCH/RUNTER: SCROLLEN   A: HAKEN   B: ZURÜCK","HAUT/BAS: DÉFILER   A: COCHER   B: RETOUR","ARRIBA/ABAJO: MOVER   A: MARCAR   B: VOLVER"},
 [GS_DETAIL_HINT]={"LEFT/RIGHT: Step   X: Mode   SELECT: Images","LINKS/RECHTS: Stufe   X: Modus   SELECT: Bilder","GAUCHE/DROITE: Étape   X: Mode   SELECT: Images","IZQ./DER.: Nivel   X: Modo   SELECT: Imágenes"},
 [GS_ERROR]={"PROGRESS SAVE/LOAD FAILED","FORTSCHRITT NICHT GELADEN/GESPEICHERT","ÉCHEC DE SAUVEGARDE DU GUIDE","ERROR AL GUARDAR EL PROGRESO"},
 [GS_FILTER]={"Choose filter","Filter auswählen","Choisir un filtre","Elegir filtro"},
 [GS_CHOOSE]={"CHOOSE GUIDE","GUIDE AUSWÄHLEN","CHOISIR UN GUIDE","ELEGIR GUÍA"},
 [GS_CHOOSE_KEYS]={"UP/DOWN: Select  A: Open  B: Back","HOCH/RUNTER: Auswahl   A: Öffnen   B: Zurück","HAUT/BAS: Choisir  A: Ouvrir  B: Retour","ARRIBA/ABAJO: Elegir  A: Abrir  B: Volver"},
};
static int guide_language=MIYOO_DE;
void miyoo_guide_set_language(int language) { guide_language=language>=MIYOO_EN&&language<=MIYOO_ES?language:MIYOO_EN; }
static const char *gs(int id) {return guide_strings[id][guide_language];}
#endif
