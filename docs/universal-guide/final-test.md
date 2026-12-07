# Universal Guide – isolierte Hardwaretestkandidaten

Quellstand Experimental `e7e2de3deb5593aeb3c6bb715e309bd93de3af27`; Guide-Daten/Converter `fa7b558241feaa787f0690a4722e2e150a709454`. Die folgenden Pakete sind lokale Testkandidaten, keine Hardwareabnahme oder Stable-Übernahme.

| Paket unter `.release-artifacts/guide-final/` | ZIP-SHA-256 | App-Binary-SHA-256 |
| --- | --- | --- |
| `PaperMarioPALGuideFinalTest.zip` | `7d487a29acde9b53414c6c843ac6efd24df9d73d41e82d237ffcb80266a1f53e` | `2319445d549f239c88625f044fa31f3b04a0d20e00e9b8f6ffccfbfdfba36407` |
| `OcarinaOfTimePALGuideFinalTest.zip` | `01f3baa8f7a8bc0ecb97ae62ad601ce56b84268cfefbb430885bae23e8a46ca7` | `d422713b64b0d4cf68ffcb2c1d6362aaf9437d471be738a46c1730921fbe0713` |
| `UniversalGuideFinalTestResources.zip` | `ccbc7bf91c8f4dd23f521bcd45c3c88042fa3b34277260496f79661893ec1452` | — |

Das Ressourcen-ZIP enthält `UniversalGuideFinalTest/MANIFEST.sha256` mit den Hashes aller enthaltenen Dateien. Die gemeinsame DejaVu-Sans-Teilmenge ist 109.016 Bytes groß, SHA-256 `cca1c0a7f18fa06228467e0a9d167d755b9d29cbca0885f0a69b6d9189d2b0a0`; ihre Lizenz liegt daneben. Sie deckt die Zeichen der Guide-TSV-Dateien und der Guide-Oberfläche ab und war Teil des hardwarebestätigten OoT-M3.6b. Die regulären Menüs nutzen weiterhin ihre Bitmap-Schrift.

## Struktur und Isolation

Standardmäßig verwendet die Engine `/mnt/SDCARD/UniversalGuide/`. Die beiden Test-Launcher setzen `GUIDE_RESOURCE_ROOT=/mnt/SDCARD/UniversalGuideFinalTest` und teilen sich dort:

```text
fonts/DejaVuSans.ttf, DejaVu-LICENSE.txt
catalog/ca-bundle.crt, CA-COPYRIGHT.txt
guides/PaperMarioPAL/standard/
guides/OcarinaOfTimePAL/standard/
settings/paper-mario-pal.ini, ocarina-of-time-pal.ini
progress/paper-mario-pal.txt, ocarina-of-time-pal.txt
tools/PaperMarioPAL/guide-pal-rom-converter
```

Für zusätzliche heruntergeladene Guides wird die Spielkennung auch bei den Fortschrittsdateien und Paketverzeichnissen beibehalten; `icons/` ist vorbereitet und leer. Das Ressourcenpaket enthält weder ROM noch erzeugte Spielbilder. OoT legt seine optional erzeugten Bilder app-spezifisch ab. Die App-Pakete enthalten keine zweite Schrift und keine Kopie der Guide-TSV-Daten. Paper Mario verwendet sein eigenes `PM64_DATA`; OoT setzt `OOT_DATA` und `OOT_ASSETS` beide auf das `data`-Verzeichnis der eigenen Test-App. Bestehende Guide-Daten, Spielstände und Einstellungen werden nicht migriert.

Der angepasste Paper-Mario-Konverter liegt im Ressourcenpaket. Sein Checker installiert oder überschreibt keinen vorhandenen Konverter. Das bisherige veröffentlichte Konverterarchiv ist an den alten Pfad gebunden und kann für diese Struktur nicht automatisch nachgeladen werden; falls die neue Konverterdatei fehlt, muss das Ressourcenpaket nach Prüfung des Zielverzeichnisses erneut manuell bereitgestellt werden. Der Online-Katalog und die Installation von Guide-Inhalt selbst bleiben erhalten.

## Offline-Nachweise und Grenzen

Dashboard-Evidence-Import: `hist-0bbf7ee3077845acb8117ca456828ee2` (Offline-Nachweise, keine Hardwarebestätigung). Die Originaldateien bleiben unter `.release-artifacts/guide-final/`.

* Beide PAL-ARM32-Binaries mit passenden Rezepten gebaut; Paper-Mario-Rezeptrekonstruktion über 11.448.320 Bytes und vorhandener Binary/Asset/Rezept-Paarcheck bestanden, OoT-Rezeptrundlauf bestanden. Beide gepackten Binaries starteten unter QEMU mit der zentralen PAL-ROM 20 Frames. Logs: `paper-qemu-console.log`, `oot-qemu.log`.
* ZIP-CRC und Ressourcenmanifest bestanden. Die Paper-Mario-Dateien lagen beim ROM-Scan bei 2 KiB unter 48 KiB, gemeinsame Ressourcen bei 0 KiB. OoT mit gemeinsamen Ressourcen und unkomprimiertem Rezeptstrom: 61 KiB unter 80 KiB; Embedded-Fenstervergleich 6 unter Budget 16. Logs liegen im selben Artefaktverzeichnis. Der vollständige unveränderte Standard-PAL-Paketvalidator erwartet andere feste App-Namen und Payloads; für diese Test-ZIPs wurden Integrität, Dateien und Scans gesondert geprüft.
* Dummy-SDL-Tests öffneten beide Guide-Datensätze, kehrten zurück und prüften manuelle Speicherung sowie fremde Fortschrittsdateien. Portdispatch prüfte neue Pfade und OoT-Spielsprachübernahme; Gruppen-/Filtertest prüfte 136 OoT-Einträge und volatile automatische gegen persistente manuelle Zustände. Adaptertest prüfte 98 Skulltula- und 29 Herzteil-Fälle. Das Datenpaket mit DE/EN/FR bestand den Strukturvalidator. Paper Mario enthält DE/EN/FR/ES.
* Lokaler Online-Katalogtest bestand Installation, Update, Portfilter und Fehlerfälle. Host-Konvertertests erzeugten in zwei isolierten Wurzeln je 72 Bilder und erhielten sie beim Wiederholungslauf; der neue ARM-Konverter erzeugte unter QEMU ebenfalls 72 Bilder. Die drei Sync-Prüfungen und Datenrepository-Distributionstests waren vor dieser Änderung bestanden; die beiden US-Menüpräprozessor-Ausgaben sind gegenüber dem Ausgangsstand unverändert.
* Keine Online-Verbindung auf dem Gerät, keine vollständige interaktive Hardwareprüfung oder Hardwareabnahme dieser Kombination. Hosttests und QEMU ersetzen diese nicht. Die Lesbarkeit der kleineren Schrift in allen Sprachen und das Verhalten alter OoT-Savestates bleiben auf Hardware zu prüfen. ROM-Fensterscans beweisen nicht das Fehlen aller anderen möglichen Datenübereinstimmungen.

## Installationsplan nach gesonderter Freigabe

1. Auf der ausgeschalteten bzw. ausgehängten SD-Karte prüfen, ob `UniversalGuideFinalTest`, `App/PaperMarioPALGuideFinalTest` oder `App/OcarinaOfTimePALGuideFinalTest` bereits existieren. Bei einem Konflikt anhalten und nichts überschreiben.
2. Das Ressourcen-ZIP einmal ins SD-Wurzelverzeichnis entpacken; das Manifest prüfen. Danach beide App-ZIPs ins SD-Wurzelverzeichnis entpacken. Keine ROMs oder vorhandenen Speicherstände aus den ZIPs erwarten.
3. Sicherstellen, dass die jeweils passende persönliche PAL-ROM für die vorhandene ROM-Suche verfügbar ist; keine ROM oder bestehende App ersetzen. Bei OoT gegebenenfalls den ROM-Pfad gemäß Launcher/Portkonvention bereitstellen.
4. Erst nach Freigabe auf Hardware testen. Kein automatischer Austausch des produktiven Guide-Stamms und keine Stable-Übernahme.

## Hardwaretestmatrix

| Prüfung | Paper Mario PAL | Ocarina of Time PAL |
| --- | --- | --- |
| Start und Menü | Start, Resume, Save/Load, Sprache, Reset; Guide öffnen und ins Spiel zurückkehren | Start, Resume, Save/Load, Optionen, Sprache, Reset; Guide öffnen und zurückkehren |
| Guide | DE/EN/FR/ES, Filter, Gruppen, Hinweise und Bilder | DE/EN/FR mit aktiver Spielsprache, Filter, Gruppen, Hinweise und Bilder |
| Fortschritt | Manuell markieren, schließen, Neustart, Persistenz prüfen | Manuell und automatisch erkannte Einträge vergleichen; Filter und Persistenz nach Neustart prüfen |
| Online/Bilder | Katalog, geeigneten Download und Bilderzeugung mit eigener ROM prüfen | Katalog und Bilderzeugung prüfen; Download nur bei verfügbarem kompatiblem Katalogeintrag |
| Isolation | Testfortschritt und App-Saves getrennt; produktiven Guide nicht verändern | Dasselbe, einschließlich getrenntem `OOT_ASSETS` und `OOT_DATA` |

## Hardwaremeldung vom 6. Dezember 2026

Der Nutzer meldet erfolgreiche Installation und vollständige Hashverifizierung der drei Pakete. Paper Mario: **20/20 ohne Auffälligkeit**. OoT: **23/23 markiert**, jedoch mit OOT-GUIDE-001: Die Oberfläche ist übersetzt, die Guide-Inhalte laut Nutzer nicht. Gemeinsame Ressourcen: **4/4 markiert**; tatsächliche gemeinsame Ressourcenauflösung und Unverändertheit des produktiven Stamms wurden nur angenommen. Dies ist keine uneingeschränkte 47/47-Abnahme.

Die EN-/FR-Daten sind bytegleich mit M3.6b und enthalten konkrete Übersetzungen. Das für den Kandidaten kompilierte ARM-Guideobjekt rendert lokal unter QEMU mit den paketierten Daten GS001-Titel, Beschreibung und Hinweise in DE, EN und FR korrekt. Die Ursache des Gerätebefunds ist daher noch offen; Gerätepfade und Dateihashes müssen geprüft werden, bevor ein Fix oder ein Ressourcen-/Binary-Update bestimmt werden kann. Details und die vorbereitete rein lesende Prüfung stehen in [OOT-GUIDE-001](oot-guide-001.md). Der offene Online-Nachinstallationspunkt des Paper-Mario-Konverters bleibt separat bestehen.

## Korrektur der Hardwarezuordnung vom 6. Dezember 2026

Die zuerst berichteten Ergebnisse 20/20, 23/23 und 4/4 beziehen sich auf versehentlich gestartete ältere Guide-Integrationskandidaten, nicht auf die Final-Kandidaten. Der Nutzer meldet anschließend für die tatsächlich gestarteten Final-Kandidaten Paper Mario mit erfolgreich geprüften Funktionen und OoT mit funktionierenden Guide-Inhalten in allen drei Sprachen. OOT-GUIDE-001 ist am Final-Kandidaten nicht reproduzierbar und geschlossen. Diese Korrektur bewahrt die ursprüngliche Meldung als historischen Eintrag; die gemeinsame Ressourcenauflösung und historische Unverändertheit produktiver Daten sind damit nicht unabhängig bewiesen.

OOT-GUIDE-002 wurde lokal für einen gezielten OoT-Nachtest behoben; die Hardwarebestätigung steht aus. Details, neues Paket und Nachtestmatrix stehen in [OOT-GUIDE-002](oot-guide-002.md). Die Online-Nachinstallation des Paper-Mario-Konverters bleibt ein separater Release-Punkt.
