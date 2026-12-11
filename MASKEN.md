# Masken und Fenster (Aufstellung vom 09.12.2026)

**Befund:** Mit `NeueGrafik = 0` (so läuft unsere Fassung) zeichnet HASCS IV fast alle Masken in eine einzige 1-Bit-Leinwand. `ReserveScreen` öffnet sie samt Rahmen, `RestoreScreen` schließt sie, `FensterLeinwand()` liefert sie
(`pix`, Lage `ox`/`oy` und Größe `b`/`h` in Kacheln des alten Schirms, dazu `marke` für eine gewählte Zeile). Die Anzeige muss sie nur an ihre Stelle kopieren, jede Maske einzeln nachzubauen ist nicht nötig.
Ausprobiert mit einer schlichten Kopierschleife (nicht im Repo, nur PC-Fassung).

## Kommt alles aus der Fensterleinwand
| Maske | Quelle | im Probelauf gesehen |
|---|---|---|
| Titelmenü | `Start.c` Anfangsmaske | ja |
| Namenseingabe | `Start.c` StartGame | ja |
| Charakterbogen (Punkte, Klasse) | `Charakter.c` | ja |
| Vorgeschichte, Gespräche HASCS III, mit Bildern | `Dialog.c` OpenScreen | ja |
| Vorgeschichte, Gespräche HASCS II | `V2Dialog.c` V2OpenDisplay | nicht einzeln geprüft |
| Inschriften, Vorgeschichte HASCS I | `Disk.c` DoInschrift | ja (Vorgeschichte) |
| Systemmenü | `Spieler.c` DiskScreen | ja |
| Tastenhilfe (`?`) | `Game.c` TastenHilfe | ja |
| „Was tust du?“ (Return) | `Spieler.c` HeldMenue | ja |
| Rucksack | `Rucksack.c` | nur leer, ohne markierte Zeile |
| Schlüsselbund | `Spieler.c` ZeichneSchluesselbundSeite | nein |
| Gegenstand in der Hand | `Spieler.c` HandMenue | nein |
| Aufsteigen, Ansprechen oder Angreifen | `Spieler.c` | nein |
| Steigern oder Meister | `Global.c` FrageSteigern | nein |
| Spielstand wählen, neuer Name | `Disk.c` ShowSaveBrowser | nein |
| Überschreiben beim Import | `Austausch.c` | nein |
| Magische Sicht | `Magic.c` Vision, Art 2 | nein |

## Braucht eigene Arbeit
| Maske | Lage | Vorschlag |
|---|---|---|
| Karte (`K`) | `Karte.c` zeichnet mit SDL, bei uns ein leerer Ersatz: die Taste tut nichts | Kirchners Karte steckt noch in `Magic.c` (`Vision(44, 1, …)`), zeichnet in die Leinwand; `KarteZeigen` darauf umleiten (noch nicht ausprobiert) |
| Spielauswahl | `Spielwahl.c` zeichnet mit SDL, bei uns ein Ersatz, der das erste Spiel nimmt | eigene Maske mit `NewScreen`/`AddObject`, eigene Aufgabe |
| Titelbild | `TitelbildVorspann`, bei uns aus | später, 640x400 in einer Ebene passt genau |
| Fehlermeldungen | `Error` in `plattform/system_kern.c` | auf dem Atari prüfen, wo der Text landet |
| Sehr große Gesprächsfenster | `Dialog.c` OpenScreen öffnet bei Fenstern, die den ganzen Schirm brauchen, keine Leinwand | prüfen, ob ein Spiel das benutzt |

## Nebenbei aufgefallen
- Systemmenü: „Neue Grafik“ und „Vollbild“ ergeben auf dem Atari keinen Sinn, „Exportieren“ und „Importieren“ (auch im Titelmenü) wohl auch nicht; darunter steht „atari-0“ als Version.
- Klicks in Masken brauchen `MausImFenster` und `MausAnzeigeTeil` (im Prüfstand leer), das gehört zur Aufgabe Maus.

## Aufgabenteilung
1. `fenster` (Modell): Leinwand zeichnen, nur Geändertes; markierte Zeile umgedreht; beim Schließen, Verschieben oder Verkleinern die Teile darunter neu fällig machen (`…Vergessen`), das offene Fenster als `frei` an die anderen Teile geben.
2. Karte auf Kirchners Fassung umleiten (Claude, klein).
3. `spielauswahl` (Modell): Liste der Spiele als Maske.
4. Menüpunkte ohne Sinn ausblenden (Claude, kleiner Patch).

## Stand 09.12.2026
Erledigt: 1. `fenster` (Modell), 2. Karte, 4. Menüpunkte (Claude). 3. `spielwahl` (Modell) ebenfalls erledigt.
