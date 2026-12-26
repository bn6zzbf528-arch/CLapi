# CLapi

Das **Modulation Lab** als CLAP-Plugin für Bitwig: polymetrische Tonhöhenkurven,
eine Volume-Lane aus Perc- und Hold-Ereignissen und eine Regelkette für Drums.
Das Plugin erzeugt keinen Klang, sondern **Noten** für das Instrument dahinter.

Version 0.1 ist der erste Test: Fenster, Synchronisation und Notenausgabe.

## Installation (macOS)

1. Auf GitHub oben **Actions** öffnen, den neuesten Lauf anklicken und unten bei
   *Artifacts* eine der Dateien **CLapi-0.1-macOS-…** herunterladen (dafür muss
   man angemeldet sein). Sie sind gleichwertig und laufen auf Intel und Apple Silicon.
2. Entpacken, bis `CLapi.clap` da ist.
3. Im Finder *Gehe zu → Gehe zum Ordner…* `~/Library/Audio/Plug-Ins/CLAP`
   öffnen und `CLapi.clap` hineinlegen.
4. Einmal im Terminal, weil das Plugin nicht bei Apple registriert ist:

   ```
   xattr -cr ~/Library/Audio/Plug-Ins/CLAP/CLapi.clap
   ```
5. In Bitwig liegt **CLapi** bei den Note-Effekten. Es gehört **vor** ein Instrument.

## Benutzung

- **Bitwig starten:** Das Plugin spielt samplegenau zum Transport, die Anzeige blättert mit.
- **Preview** spielt bei stehendem Bitwig von vorn.
- **Play** wählt, was diese Instanz spielt: *Curves* oder *Drum rules*
  (Kick 36, Rim 37, Snare 38, Closed Hat 42, Pedal Hat 44, Open Hat 46).
- **Notes as** legt fest, wie Tonhöhe und Lautstärke mit jeder Note reisen:
  - *Note expressions*: hochaufgelöst, Tuning und Volume pro Note
  - *MPE*: Pitch Bend (±48 Halbtöne) und Pressure, je Note ein eigener Kanal
- **Volume curve** aus: Die Volume-Kurve wird nicht gesendet, nur die Velocity folgt dem Pegel.
- **Cycle** in der Volume-Lane: Nach dieser Länge wiederholt sie sich, unabhängig von den anderen Kurven.
- Jeder Start eines Perc- oder Hold-Ereignisses ist ein neuer Anschlag.
- Alles wird im Bitwig-Projekt gespeichert.

## Für Neugierige

Wie es aufgebaut ist, steht in [docs/ARCHITEKTUR.md](docs/ARCHITEKTUR.md).
Die CLAP-Schnittstelle (MIT-Lizenz) kommt von [free-audio/clap](https://github.com/free-audio/clap).
