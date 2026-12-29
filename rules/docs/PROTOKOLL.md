# Die Leitung zwischen Plugin und Extension

Textzeilen (UTF-8, Ende mit Zeilenumbruch) über 127.0.0.1, Anschluss 48753 bis 48757. Die Extension wartet, das Plugin verbindet sich.
`gen` ist die Nummer des gerade gezeigten Clips. Sie steigt bei jedem Wechsel; Zeilen mit alter Nummer werden verworfen.

**Extension → Plugin**

| Zeile | Bedeutung |
|---|---|
| `H 1 version` | Gruß, immer zuerst |
| `T drums name` | gewählte Spur, 1 = hat eine Drum Machine |
| `P pad da name` | Pad 0 (unten) bis 15 |
| `M zähler nenner` | Taktart des Projekts |
| `B tempo` | Schläge pro Minute |
| `X schritt` | Abspielposition in Sechzehnteln, -1 = steht |
| `O schlüssel wert` | Einstellung aus Bitwig, Auswahlen als Nummer ab 0 |
| `W` | gleich kommt ein anderer Clip, bis dahin gelten keine Meldungen |
| `C gen da szene name` | anderer Clip, danach folgen `L` und alle `N`, zum Schluss `E gen` |
| `L gen viertel` | Loop-Länge |
| `N gen pad schritt velocity dauer` | Note, Velocity 0 = leer |

**Plugin → Extension**

| Zeile | Bedeutung |
|---|---|
| `S gen pad schritt velocity dauer` | Note setzen, Velocity 0 = löschen |
| `L gen viertel` | Loop-Länge setzen |
| `A viertel` | Clip im gewählten leeren Slot anlegen |

**Hand oder Echo?** Alles, was das Plugin schreibt, meldet Bitwig kurz darauf zurück. Erst wenn es nach der letzten eigenen Änderung 300 ms und nach der letzten Meldung 90 ms ruhig war, gilt ein Unterschied als von Hand gemalt und gehört dann zum Grundstoff.
