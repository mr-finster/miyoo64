# OOT-GUIDE-002 – Sprachpriorität

Die Final-Hardwareprüfung bestätigte laut Nutzer alle drei OoT-Guide-Inhaltssprachen; OOT-GUIDE-001 ist geschlossen. OOT-GUIDE-002 betrifft die Priorität: Der Guide folgte bisher immer `port_oot_language()`, auch bei fester Miyoo-Menüsprache. Paper Mario übergibt bereits `miyoo_i18n_language()`. Der OoT-Guide verwendet nun dieselbe vorhandene effektive Auflösung: manuelle Auswahl vor Spielsprache, bei AUTO die aktuelle Spielsprache. Es gibt keine eigene Guide-Sprachkonfiguration und keinen Schreibzugriff auf die originale Spielsprache. Reguläre Menüs und Guide-Daten wurden nicht verändert.

Die ursprüngliche Hardware-Evidence bleibt erhalten; Korrektur im Dashboard: `hist-b18200657a0a48209167b04d2daa9372`. Die damaligen Zahlen betreffen ältere Integrationskandidaten. Paper Mario Final wurde anschließend vom Nutzer mit allen Funktionen erfolgreich gemeldet; OoT Final mit funktionierenden Inhaltssprachen. Der Paper-Mario-Konverter-Online-Nachinstallationspunkt bleibt separat offen.

## Isolierter OoT-Nachtest

* ZIP: `.release-artifacts/guide-language-fix/OcarinaOfTimePALGuideLanguageTest.zip`, SHA-256 `384b68144ae2ef7b0ef7b1b9abada3a84c61881ff2bfb2011a434129d418f1ee`.
* Gepacktes ARM-Binary `oot`: SHA-256 `11f7cc251eae1b988810e440e06690fef1e483d7a2dff51daf5f6ca20bd1bdc7`.
* Source-Fix `154a0bea`, Packager `9614104c`. Die App installiert unter `App/OcarinaOfTimePALGuideLanguageTest` und verwendet die bereits installierten Ressourcen unter `/mnt/SDCARD/UniversalGuideFinalTest`. Das bestehende Ressourcen-ZIP bleibt unverändert: SHA-256 `ccbc7bf91c8f4dd23f521bcd45c3c88042fa3b34277260496f79661893ec1452`. Der Launcher isoliert `OOT_DATA` und `OOT_ASSETS` im neuen App-Verzeichnis; Guide-Testfortschritt und Einstellungen bleiben im gemeinsamen Final-Teststamm und werden bei Nutzung des Guide weiterhin dort geschrieben.

## Offline geprüft

Dashboard-Evidence: `hist-f4890e2f9d12494ca1a861c2cdae5b8c` (kein Hardware-Nachtest).

Ein Dummy-SDL-Test öffnet den tatsächlichen OoT-Menü-Guide-Aufruf mehrfach: Spiel DE/Menü EN, Spiel EN/Menü FR, Spiel FR/Menü DE, Rückkehr zu AUTO sowie geänderte Spielsprache bei AUTO. Er prüft, dass die originale Spielsprachenvariable unverändert bleibt, und prüft nach neuem Prozessstart die Persistenz der festen Menüauswahl. Ein simulierter Spielsprachwechsel nach Savestate zeigt, dass AUTO folgt und eine feste Auswahl bestehen bleibt.

Ein ARM/QEMU-Test mit den für das Binary gebauten i18n- und Guideobjekten und den unveränderten Daten zeichnet die tatsächlichen SDL_ttf-Texte für GS001 auf. In den drei Kombinationen sowie bei AUTO stimmen Titel, Beschreibung und beide Hinweise mit der effektiven EN-/FR-/DE-Sprache überein. `oot-priority-render-*.log` enthält die Rendertexte.

Das gepackte Binary bootete unter QEMU; in einem zweiten Lauf wurde ein echter Savestate gespeichert und geladen. Die auf FR gesetzte Menüsprachdatei blieb erhalten. Diese Prüfung beweist nicht eigenständig, dass der Guide nach dem Laden auf Hardware die erwartete Sprache anzeigt; der entsprechende Dummy-SDL-Test simuliert die Rückkehr zur Guide-Auswahl. Das Rezept bestand den Rundlauf, ZIP-Inhalt und CRC sind geprüft; der gezielte OoT-ROM-Leakscan einschließlich Rezeptstrom meldet 61 KiB unter unverändertem 80-KiB-Budget. Die bisherigen, nicht betroffenen Hardwareprüfungen wurden nicht wiederholt.

## Kurzer Hardware-Nachtest

Nach gesonderter Installationsfreigabe prüfen, dass das neue App-Verzeichnis noch nicht existiert; bei Konflikt anhalten. Nur dieses OoT-ZIP installieren und die vorhandenen Final-Testressourcen weiterverwenden. Keine vorhandene App überschreiben. Persönliche PAL-ROM wie beim bisherigen Kandidaten bereitstellen.

1. Spielsprache DE, Miyoo-Menü EN: Guide erneut öffnen; Oberfläche, Titel, Beschreibung und Hinweise auf EN prüfen. Originale Spielsprache bleibt DE.
2. Spiel EN/Menü FR und Spiel FR/Menü DE genauso prüfen, jeweils unmittelbar nach der Menüauswahl.
3. AUTO wählen und Guide erneut öffnen: Er folgt wieder der aktiven Spielsprache. Spielsprache wechseln und erneut öffnen.
4. Feste Menüsprache nach Neustart prüfen; Savestate laden und den Guide erneut öffnen, sowohl mit fester Menüsprache als auch mit AUTO. Die originale Spielsprache und das erwartete Fortschrittsverhalten kontrollieren.

Der Fix ist bis zu diesem Nachtest nicht hardwareabgenommen. Keine Stable-Übernahme ohne bestätigte Abnahme.
