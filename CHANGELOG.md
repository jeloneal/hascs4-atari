# Änderungen

Was sich für Spieler geändert hat, das Neueste zuerst. Jeder Abschnitt entspricht einer Veröffentlichung in diesem Repository.
Technische Einzelheiten stehen in `NOTES.md`.

## 19.12.2026 (3)

- Systemmenü: „Bekanntes zeigen“ steht direkt unter „Hunger“ und „Sound“.
- Alle Knöpfe des Systemmenüs sind genau mittig beschriftet.

## 19.12.2026 (2)

Nach Tests auf einem echten Falcon:

- Läuft mit geladenem NVDI auch über die Starter `HASCS16.PRG` und `HASCS256.PRG` und mit der Farbwahl per Taste. Vorher blieb der Bildschirm dabei grau oder weiß.
- Textseiten blättern noch einmal etwa doppelt so schnell.
- Fackeln, Truhen, Büsche und Türen stehen auf dem Boden ihrer Umgebung statt auf einer grauen Fläche.
- „Bekanntes zeigen“ gibt es auch in Schwarzweiß, dort gerastert.
- Wenn das Spiel nach einem Feld fragt, etwa bei der Fallensuche, zeigt ein Rahmen das Feld unter der Maus. Auch die Markierungen beim Zielen sind jetzt zu sehen.
- Die Knöpfe für Leiter, Reiten und Ausruhen sind hell, wenn sie gerade etwas bewirken, sonst matt.
- Behoben: „Welcome“ war doppelt zu hören.
- Behoben: In der linken unteren Ecke der Fenster saß ein falsches Bildstück.

## 19.12.2026 (1)

- Schon gesehenes Gelände bleibt in Farbe abgedunkelt sichtbar, ohne Monster und Gegenstände. Abschaltbar im Systemmenü mit „Bekanntes zeigen“, die Wahl bleibt gespeichert.
- Behoben: Unbekanntes Gelände ist ganz schwarz, vorher schimmerten Farben durch.
- Behoben: Um die Spielfigur blieb manchmal ein grauer Kasten stehen.

## 18.12.2026

Nach dem ersten Test auf einem echten Falcon:

- Farbwahl beim Start: Control gedrückt halten für 16 Farben, Alternate für Schwarzweiß.
- Textseiten erscheinen deutlich schneller, ebenso der Beginn eines neuen Spiels.
- Spielzüge sind schneller.
- `LIESMICH.TXT` ist so umbrochen, dass sie auf den Bildschirm passt.

## 12.12.2026

- Behoben: Dateipfade enthielten doppelte Trennzeichen, mit denen das Dateisystem eines echten TOS nicht zurechtkommt.
- Neues Werkzeug `werkzeuge/disketten.sh`: baut zwei HD-Disketten-Images für echte Hardware.

## 11.12.2026

- Erste Veröffentlichung: HASCS IV für Atari TT und Falcon, in Schwarzweiß und Farbe, mit Ton, Tastatur und Maus. Bis dahin nur im Emulator Hatari getestet.
