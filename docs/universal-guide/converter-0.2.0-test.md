# UniversalGuide v0.2.0 – Konvertertestkandidaten

Die Kandidaten verwenden den getrennten Stamm `/mnt/SDCARD/UniversalGuideFinalTest`. Ihre Launcher legen für diesen Stamm einen temporären Dateikatalog unter `/tmp` an, der ausschließlich den jeweiligen unveränderten Konverter aus dem vorbereiteten v0.2.0-Archiv referenziert. Dies simuliert den Download mit den echten Katalogmetadaten und dem echten Archiv; es prüft **keine** HTTPS-Verbindung. Der Testkatalog enthält keine Guideangebote. Der produktive Katalog wird nicht verändert. Die temporären Dateien verbleiben bis zum Aufräumen von `/tmp` durch das System.

## Offline-Nachweise

Der bestehende Online-Backendpfad und der für ARM32 gebaute ZIP-Extraktor wurden mit beiden v0.2.0-Archiven, privaten PAL-ROMs und QEMU unter einem temporären Ressourcenstamm getestet: falsche Portzuordnung, fehlender Download und falscher Archivhash schlagen fehl; korrekte Zuordnung, Installation und erneute Verwendung funktionieren. Paper Mario erzeugte 72 Bilder, OoT drei; beim erneuten Aufruf blieben die Bilder bytegleich. Beispielhafte Fortschritts- und Einstellungsdateien blieben unverändert. Die Tests verwenden den lokalen Dateikatalog und prüfen keine externe Netzwerkverbindung. OoTs neuer ARM-Port wurde inkrementell gebaut; seine Rezeptrekonstruktion bestand. Paper Mario verwendet das hardwarevalidierte App-Binary mit aktualisierten Skripten und neuem ARM-Extraktor. ZIP-Integrität und Hashes der enthaltenen Konverterarchive wurden geprüft. Diese Prüfungen ersetzen keine Hardwareabnahme.

Reproduzierbarer Test mit lokalem `jq`, `unzip`, `sha256sum`, ARM-Laufzeit/QEMU und gesetzten privaten Variablen `MIYOO64_ROM_PAPER_MARIO_PAL` sowie `MIYOO64_ROM_OOT_PAL`:

```sh
python3 kit-guide/tools/test_converter_distribution.py --data-repo /pfad/zum/universal-guide-miyoo64 --extractor /pfad/zum/guide_zip_extract
```

## Hardwarecheck – noch offen

1. Testpakete ausschließlich in neue App-Verzeichnisse entpacken. Den vorhandenen Teststamm, Fortschritte, Einstellungen, Saves und erzeugte Bilder vorher sichern. Keine produktiven Dateien überschreiben. Die vorhandenen Guides, Schrift und CA müssen im Teststamm vorhanden sein.
2. Für den Erstinstallationstest jeweils den vorhandenen Testkonverter **und vorhandene Testbilder gesichert beiseitelegen**, damit der Test sie nicht überschreibt. Eigene PAL-ROM unverändert bereitstellen. Die Launcher verwenden nur den Teststamm.
3. Beide PAL-Apps starten, Guide öffnen und mit SELECT zur Guide-Auswahl wechseln. Mit Y Bilder ergänzen. Prüfen, dass der jeweilige Konverter unter `tools/PaperMarioPAL/` bzw. `tools/OcarinaOfTimePAL/` installiert wird und die Bilder sichtbar sind. Paper Mario kann beim ersten Y den Konverter installieren; gegebenenfalls Y erneut für die Bilderzeugung drücken. OoT legt Bilder im Datenverzeichnis seiner Test-App ab.
4. App und Guide erneut öffnen, Y wiederholen und prüfen, dass bestehender Konverter und Bilder erhalten bleiben. Manuelle Fortschritte, Einstellungen, Filter und Sprachwahl prüfen; bei OoT auch die Spielsprachpriorität.
5. Fehlerfall: eine gesicherte Kopie des Testarchivs verändern und ohne installierten Testkonverter erneut versuchen. Installation muss fehlschlagen, ohne vorhandene Dateien zu verändern. Anschließend die gesicherten Testdaten bewusst wiederherstellen.

Die abschließende Prüfung gegen den produktiven HTTPS-Katalog ist erst nach Bereitstellung der referenzierten Release-Assets möglich. Vor Veröffentlichung bleiben Rechteklärung, HTTPS-Ende-zu-Ende-Prüfung und Hardwarebestätigung beider Kandidaten offen.
