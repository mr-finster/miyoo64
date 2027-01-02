# Pokémon Snap PAL auf dem Miyoo Mini Plus

## Installation

1. Sichere bei einem Update zuerst den Ordner `App/PokemonSnapPAL/data`. Speichere zusätzlich im Spiel bei Professor Eich. Savestates gelten jeweils nur für die passende Version des Programms und die passende ROM.
2. Entpacke `PokemonSnapPAL.zip` ins Hauptverzeichnis der Onion-SD-Karte. Danach muss `App/PokemonSnapPAL/launch.sh` vorhanden sein. Die US-App bleibt in ihrem eigenen Verzeichnis.
3. Lege eine oder mehrere eigene Original-ROMs entpackt unter `Roms/N64` oder direkt in `App/PokemonSnapPAL` ab. Verwende die Dateiendung `.z64`, `.v64` oder `.n64`. Die ROM selbst ist im ZIP nicht enthalten.
4. Starte unter **Apps** den Eintrag **Pokemon Snap PAL**. Bei einer passenden ROM startet das Spiel direkt. Bei mehreren Versionen wählst du mit dem Steuerkreuz oben oder unten die Sprache und bestätigst mit A. B kehrt zu Onion zurück. Die letzte gültige Auswahl bleibt markiert.

Unterstützt werden ausschließlich die Originalfassungen Deutschland (NPFD), Frankreich (NPFF), Italien (NPFI) und Spanien (NPFS), jeweils Revision 0. Die Sprache des Miyoo-Menüs folgt der ausgewählten ROM. Wenn eine Version fehlt, prüfe die Dateigröße von 16.777.216 Bytes und die [Prüfsummen](README.md). Eine bloße Umbenennung ändert den Inhalt der ROM nicht.

## Spielen

| Taste | Funktion |
|---|---|
| Steuerkreuz | Umsehen und zielen |
| SELECT halten | Langsamer zielen |
| X halten, dann A drücken | Kamera anlegen und Foto aufnehmen |
| L1, L2, R2 | Nach vorn, links oder rechts blicken |
| A, B, Y, R1 | Futter, Rauchball, Flöte und Beschleunigung nach Freischaltung |
| START | Spielpause |
| MENU | Fortsetzen, Zustand speichern oder laden, Tasten belegen, beenden |

Die regulären Spielstände liegen unter `data/<Game-ID>/flash.bin`. Zustände und Tastenbelegungen sind ebenfalls nach Game-ID getrennt. Nutze zum Beenden den Eintrag im MENU-Menü und warte auf Onion, bevor du die Karte entnimmst.

## Kurze manuelle Abnahme pro Sprache

1. Öffne das Spiel, höre den ersten Professor-Dialog und prüfe Sprache, Musik und störungsfreie Wiedergabe. Kontrolliere die Beschriftung mit der physischen MENU-Taste.
2. Nimm am Strand ein Foto auf. Speichere und lade einen Zustand über MENU. Drücke POWER kurz und wecke das Gerät wieder auf. Prüfe Bild, Ton und Steuerung.
3. Lass das Foto bewerten. Speichere im Labor und beende über MENU. Prüfe nach dem Neustart den Report. Wiederhole die Prüfung mit der nächsten Sprache.

Ein kompletter Durchlauf mit allen Freischaltungen und dem Ende ist eine separate Langzeitprüfung.
