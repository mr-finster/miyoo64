# OOT-GUIDE-001: Hardwarebeobachtung und Pfadprüfung

Die Guide-Oberfläche wurde auf Hardware übersetzt, die eigentlichen Inhalte laut Nutzer nicht. Korrektur: Der ursprüngliche Hardwarebefund stammt von einem versehentlich gestarteten älteren Integrationskandidaten; beim anschließend getesteten Final-Kandidaten funktionieren laut Nutzer alle drei Guide-Inhaltssprachen. OOT-GUIDE-001 ist für den Final-Kandidaten geschlossen. Die Nutzerergebnisse und lokalen Renderprotokolle sind im Dashboard unter `hist-daa936e88d304da3be9f6f21a34ad1c2` registriert. Die M3.6b-Daten und die Dateien des Final-Ressourcenpakets sind für `guide.tsv`, `hints.tsv` sowie beide Übersetzungsdateien bytegleich. Die Daten enthalten reale Übersetzungen; die vorhandene Engine ordnet sie über IDs zu und sucht sie neben dem geöffneten `guide.tsv`. Derselbe Sprachwert steuert Oberfläche und Overlay.

Mit dem für das Final-Testbinary gebauten ARM-Guideobjekt und den extrahierten Paketdateien wurden unter QEMU die an SDL_ttf übergebenen Texte aufgezeichnet: GS001 zeigt jeweils den deutschen, englischen und französischen Titel, die Beschreibung sowie beide Hinweise. Die Rohprotokolle liegen unter `.release-artifacts/guide-hardware-review/`. Der Nutzer hat die ursprüngliche Zuordnung anschließend korrigiert: Sie betraf ältere Integrationskandidaten. Die separate Sprachpriorität bei manueller Miyoo-Menüsprachauswahl wird unter OOT-GUIDE-002 behandelt.

## Optionale rein lesende SSH-Prüfung der Ressourcenisolation

Auf dem bereits autorisierten Miyoo per SSH den folgenden Block ausführen, während die OoT-Final-Test-App läuft. Er zeigt nur Pfade, Dateimetadaten, Hashes und ausgewählte Guide-Umgebungsvariablen; er schreibt keine Dateien. Fehlt ein Werkzeug oder eine Leseberechtigung, ist das Ergebnis entsprechend unvollständig. Die Ausgabe kann zur Auswertung übermittelt werden.

```sh
for base in /mnt/SDCARD/UniversalGuideFinalTest /mnt/SDCARD/UniversalGuide /mnt/SDCARD/App/UniversalGuide; do
  printf '\nROOT %s\n' "$base"
  ls -ld "$base" 2>/dev/null || true
  for file in \
    "$base/guides/OcarinaOfTimePAL/standard/guide.tsv" \
    "$base/guides/OcarinaOfTimePAL/standard/hints.tsv" \
    "$base/guides/OcarinaOfTimePAL/standard/translations-en.tsv" \
    "$base/guides/OcarinaOfTimePAL/standard/translations-fr.tsv" \
    "$base/progress/ocarina-of-time-pal.txt" \
    "$base/progress/ocarina-of-time-pal.txt.standard" \
    "$base/progress/paper-mario-pal.txt"; do
    if [ -f "$file" ]; then ls -l "$file"; sha256sum "$file"; fi
  done
done
printf '\nTEST-LAUNCHER\n'
ls -l /mnt/SDCARD/App/OcarinaOfTimePALGuideFinalTest/launch.sh /mnt/SDCARD/App/OcarinaOfTimePALGuideFinalTest/oot 2>/dev/null || true
sha256sum /mnt/SDCARD/App/OcarinaOfTimePALGuideFinalTest/launch.sh /mnt/SDCARD/App/OcarinaOfTimePALGuideFinalTest/oot 2>/dev/null || true
printf '\nRUNNING OOT ENVIRONMENT\n'
for p in /proc/[0-9]*; do
  [ "$(readlink "$p/exe" 2>/dev/null)" = /mnt/SDCARD/App/OcarinaOfTimePALGuideFinalTest/oot ] || continue
  printf 'PID %s\n' "${p##*/}"
  tr '\000' '\n' < "$p/environ" 2>/dev/null | sed -n '/^GUIDE_RESOURCE_ROOT=/p;/^OOT_DATA=/p;/^OOT_ASSETS=/p'
done
```

Für die vier OoT-Daten erwartet das Ressourcenmanifest diese SHA-256-Werte: `guide.tsv` `2a22d61b00aaf617461413b9f875ab8e785625d18638cb74329c47613a19ecb6`; `hints.tsv` `78efb495dd9623588f7f06a04a17f2938217b03aad2258457885d3b915a5184e`; EN `f7082502a81879aca74566a6aa7c18199e36a2fd7a7977a4ec4a9d5244b0d61f`; FR `82534f661cee8294872ea1b25190b062729102d95cf1b49b31f026ddfcb33e9d`. Das Binary des Finalpakets hat SHA-256 `d422713b64b0d4cf68ffcb2c1d6362aaf9437d471be738a46c1730921fbe0713`.

Die Pfade, Hashes und gegebenenfalls laufende Prozessumgebung können aktuelle Isolation belegen. Ohne frühere Vergleichshashes belegen sie nicht, dass produktive Daten historisch unverändert geblieben sind. Der Prozess kann beendet sein, ein anderes ausführbares Ziel verwenden oder durch Berechtigungen verborgen bleiben; fehlende Ausgabe beweist daher keinen abweichenden Pfad.
