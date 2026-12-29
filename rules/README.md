# Rules

Spielerische Regeln für Drum-Clips in Bitwig. Zwei Teile gehören zusammen:

- **Rules.clap**: das Plugin. Oberfläche, Rechenkern und Gedächtnis (die Regeln liegen im Projekt).
- **Rules.bwextension**: die Extension. Liest Pad-Namen, Taktart und den gewählten Launcher-Clip, schreibt Noten und Länge.

```
src/core   Regeln (pattern) und Abgleich mit dem Clip (document), ohne Bitwig testbar
src/link   die Leitung zur Extension
src/ui     Oberfläche (surface), Zeichenbefehle (canvas), Mac-Fenster (window_mac)
extension  Java-Teil; test/Sim.java spielt Bitwig nach
```

Bauen: `cmake -S . -B build && cmake --build build && ctest --test-dir build`, die Extension mit `extension/build.sh <extension-api.jar> <ziel>`.
Gebaut wird bei jedem Hochladen auf GitHub (`.github/workflows/rules.yml`).
