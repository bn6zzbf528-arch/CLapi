# Wie CLapi funktioniert

```
  Fenster (ui/index.html)            Plugin (src/plugin)
  zeichnen, ziehen, Regeln   ──►  Partitur als Text  ──►  Spieler (src/core)  ──►  Noten an Bitwig
            ▲                                                   ▲
            └───────── Position, Tempo ◄──── Transport von Bitwig
```

| Teil | Ordner | Aufgabe |
|---|---|---|
| Oberfläche | `ui/index.html` | Alles Sichtbare. Läuft auch allein im Browser, dann ohne Notenausgabe. |
| Kern | `src/core` | `score` wertet die Kurven aus, `player` macht daraus samplegenaue Noten. Weiß nichts von Bitwig. |
| Fenster | `src/gui` | Zeigt die Oberfläche in einer WebView und reicht Texte hin und her. |
| Hülle | `src/plugin` | Verbindung zu Bitwig: Transport, Noten, Speichern. |

**Die Partitur.** Bei jeder Änderung schickt die Oberfläche eine Zahlenliste: Kurven,
Ereignisse, Drum-Schläge. Der Kern rechnet damit selbst weiter. Deshalb spielt das
Plugin auch bei geschlossenem Fenster, und das Timing hängt nicht an der Grafik.

**Gleiche Formeln an zwei Stellen.** Oberfläche und Kern rechnen dasselbe. Damit das
so bleibt, schreibt `tests/ui_test.js` Vergleichswerte aus der Oberfläche, und
`tests/core_test.cc` prüft den Kern dagegen. Wer in `ui/index.html` an den Kurven
oder an `scoreText()` etwas ändert, muss `src/core/score.cc` nachziehen und die
Vergleichswerte neu schreiben.

**Noten.** Die Taste ist der gerundete Zielton beim Anschlag, der Rest der Linie
reist als Tuning mit. Bei eingeschalteter Volume-Kurve ist die Velocity fest 80 %,
damit der Pegel nicht doppelt wirkt.

## Als Nächstes

- Extension (Java) als Brücke zur Bitwig-API: Noten direkt in Launcher-Clips schreiben
- Werkzeuge für Harmonien
