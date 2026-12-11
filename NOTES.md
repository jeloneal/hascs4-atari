# Notizen

## Vorgaben (Nutzer, 08.12.2026)
- Mindestens 68030, **4 MB, keine FPU**. Alles darüber höchstens später als Option. Vorhanden zum Testen: ein TT und ein Falcon (beide mindestens 4 MB, FPU da).
- Möglichst vom lokalen Modell bauen lassen (Aufseher wie im Projekt `~/archaeologie`); Claude baut Gerüst, Prüfer und Aufgaben.
- Nicht übernommen werden fließendes Wasser, Flackern, Helligkeitsstufen und weiches Gleiten (gab es in HASCS I bis III nicht). Licht als Spielregel bleibt.

## Bedienung
```
make pc atari          # denselben Prüfstand für PC und Atari bauen
make vergleich         # alle Skripte in tests/ auf PC, Falcon und TT (Hatari, EmuTOS, 4 MB, ohne FPU) spielen und vergleichen; S=tests/x.skr für eines
```
Der Prüfstand (`plattform/probe.c`) spielt mit festem Zufall ein Eingabeskript und schreibt vor jeder Eingabe den Spielzustand (Figur, Level, Sicht, Monster, Meldungen, Fensterinhalt als Prüfsumme).
PC und Atari müssen Zeile für Zeile gleich sein. `TAKT.TXT` im Laufordner (`build/lauf/`) enthält auf dem Atari die Zeit je Eingabe.

## Aufseher (lokales Modell)
Aufgaben liegen in `aufgaben/<id>.toml` (erlaubte Dateien) und `.md` (Auftrag), der Prüfer ist `make pruefe A=<id>` (`werkzeuge/pruefe.py`). Das Gerüst kommt aus `~/archaeologie` (Adapter `c_port`), das Protokoll liegt in `laeufe/`.
Das Modell arbeitet im eigenen Worktree `~/hascs-iv-atari-arbeiter/hascs4-1`; geprüft wird nur mit den erlaubten Dateien, Treffer kommen als Commit auf den Branch hier.
```
cd ~/archaeologie && uv run archaeologie lauf ~/hascs-iv-atari/projekt.toml --trocken
systemd-run --user --unit hascs4-lauf --setenv=PATH="$PATH" --working-directory ~/archaeologie uv run archaeologie lauf ~/hascs-iv-atari/projekt.toml --worktree --aufgaben leinwand --anzahl 2
journalctl --user -u hascs4-lauf -f; systemctl --user stop hascs4-lauf
```
Erste Aufgabe `leinwand`: Prüfer mit vier absichtlichen Fehlern getestet, schlichte Vergleichslösung von Claude beim Fenster 11-mal so schnell (verlangt 12), nicht im Repo.

**Dashboard:** (nur lokal), Dienst `hascs4-dashboard` (User-Unit, startet mit dem Rechner), Quelle `~/archaeologie/werkzeuge/port_dashboard.py`, nur lesend.
**Messwerte:** `make messen ANLASS="…"` (2 bis 4 min) hängt Zugzeiten, Größe und freien Speicher an `messwerte.jsonl` an, nach jeder gelösten Aufgabe einmal. Titel einer Aufgabe im Dashboard: `titel` in `aufgaben/<id>.toml`.

## Befunde
- **Stand 08.12.2026 abends:** Logik läuft auf Falcon und TT (Hatari) mit 4 MB ohne FPU; HASCS I (Eritra), II (Große Flut) und III (Grab) gleich wie auf dem PC, 4 Skripte, 312 Zustände. Noch keine Anzeige, keine echte Eingabe, kein Ton, nichts auf echter Hardware.
- **Größe:** Code 564 KB, feste Daten 1.257 KB (vor dem Kürzen 2.520 KB). Nach dem Laden frei: 1,3 MB (Falcon) und 1,5 MB (TT) bei Eritra, rund 0,24 MB weniger bei der Flut. Noch zu kürzen: Spielkatalog doppelt (2 x 115 KB), Monsterwerte-Tabelle 143 KB, Puffer des Konverters, miniz 63 KB.
- **Tempo:** Logik ist nicht das Problem, sondern `LeinwandKopieren` und vermutlich `ScrollUp` (Graphics.c): verschieben Fenster byteweise über Funktionsaufrufe. Züge im Mittel auf dem Falcon 0,7 s (Eritra) und 2,8 s (Flut, einzelne 26 s). TT etwa doppelt so schnell. Erste Aufgabe: wortweise kopieren, Ergebnis punktgenau gleich.
- **Aufgabe `leinwand` gelöst (08.12.2026, lokales Modell, 1. Versuch, 30 min):** Fenster 19,5-, ScrollUp 17,6-, Bildstreifen 9,6-mal so schnell, 449 Zeilen, plus 32 KB Puffer. Zugzeit Falcon: Flut 2,8 → 1,5 s im Mittel (Spitze 27 → 3,5 s), Eritra 710 → 652 ms, Grab 374 → 396 ms.
  Die Spitzen kamen also vom Kopieren, der Rest der Zugzeit nicht: Als Nächstes auf dem Atari messen, wo er bleibt (Profil in Hatari statt auf dem PC).
- Gerüstfehler dabei: `version.h` war durch `.gitignore` nicht eingecheckt, die Endprüfung scheiterte zu Unrecht. Behoben; der Aufseher baut jetzt vor jeder Sitzung den Ausgangsstand (`make vorpruefung`). Protokolleintrag berichtigt (`extra.korrektur`).
- **Profil auf dem Atari (`make profil S=eritra2 M=falcon`, 200-Hz-Takt, nur Spielzeit):** Bis 08.12. fraß `NahtPruefen` 72 % (Eritra) bis 81 % (Flut) jedes Zugs, im Grab `WaermeQuelle` samt `SichtLevelUmrechnung` 68 %. Beides dient fast nur der Anzeige von HASCS IV:
  `NahtPruefen` flutet jeden Zug das ganze Level, um zu wissen, ob es in der Anzeige umläuft (in den Originalen läuft es immer um); `WaermeQuelle` rechnet den warmen Schein der Fackeln.
- **`SPARSAM` (patches 09 und 10, Standard):** Naht immer offen wie im Original; Wärme nur für das Feld des Helden, weil Monster ihn unter einer Lampe weiter sehen. Auf dem PC gegen die volle Fassung (`make VOLL=1 pc`) verglichen: 120 zufällige Verläufe, rund 41.000 Zustände, keine Abweichung.
  In Leveln, deren Rand man nicht überschreiten kann, könnte am Rand mehr zu sehen sein als in HASCS IV (in diesen Verläufen kam es nicht vor).
- **Aufgabe `welt` gelöst (08.12.2026, lokales Modell, 1. Versuch, 37 min):** ganzes Feld 9,3 ms, nichts geändert 3,6 ms, Schritt 10,6 ms auf dem TT. Im Spiel kostet die Anzeige je Zug 7 ms (TT) bis 15 ms (Falcon).
  Befund des Modells: gcc 4.6 bindet kleine Funktionen nicht mehr ein, sobald sie an zwei Stellen gerufen werden; in inneren Schleifen `__attribute__((always_inline))` setzen und im Maschinencode nachsehen.
- **Aufgabe `rahmen` gelöst (08.12.2026, lokales Modell, 1. Versuch, 4,7 min):** alles neu 2,75 ms, nichts geändert 0,03 ms, neuer Levelname 0,8 ms auf dem TT, schneller als die Vergleichslösung von Claude. Bild im Emulator gleich mit der Vorschau.
- **Aufgaben `meldungen` und `werte` gelöst (08.12.2026, lokales Modell, je 1. Versuch, 3,0 und 6,6 min):** auf dem TT Meldungen alles 9,1 / nichts 0,7 / neue Zeile 8,6 ms, Werte alles 21,9 / nichts 0,3 / nur TP 4,2 ms. Im Spiel zusammen 2 bis 4 ms je Zug (TT), 3 bis 8 ms (Falcon). Bild gleich mit der Vorschau. Kleinigkeit: `werte.c` malt jede Kachel zweimal (je Textzelle einmal), schadet nicht.
- **Aufgabe `fenster` gelöst (09.12.2026, lokales Modell, 1. Versuch, rund 49 min):** zeigt die Fensterleinwand (Menüs, Rucksack mit markierter Zeile, Gespräche, Tastenhilfe), macht beim Schließen und Verschieben die Teile darunter fällig.
  TT, Fenster 28x21: alles 5,5 / nichts 5,5 / Markierung 6,0 ms, schneller als die Vergleichslösung von Claude (8 ms). Spielläufe in allen drei Spielen Bild für Bild gleich mit dem Neuzeichnen von allem; Emulatorbild gleich mit der Vorschau. Zugzeiten unverändert, 34 KB weniger frei (Tabelle der Fensterkacheln).
- **Karte und Systemmenü (09.12.2026, Claude):** Taste K zeigt Kirchners Karte aus `Magic.c` (`Vision(44, 1, …)`, Ersatz in `plattform/ersatz.c`), Pfeile und Ziffern schieben sie. `patches/12-karte.patch`: Die Legende stand
  in Atari-Bytefolge (auf dem PC falsche Muster); das Verschieben um vier Punkte per `Copy` ging nicht, weil die Leinwand bytebreit kopiert, darum jetzt die ganze Karte neu, je vier Felder als ein Wort direkt in die Fensterleinwand
  (vorher fast 1 s je Schritt auf dem TT, jetzt 60 ms, Falcon 115 ms; in allen drei Spielen punktgleich mit dem Weg über `SetSpritePart`). `patches/11-atari-menue.patch`: „Neue Grafik“ und „Vollbild“ aus dem Systemmenü,
  Fenster vier Zeilen kürzer; Exportieren und Importieren bleiben (Spielstände als Datei, damit vielleicht zwischen PC und Atari tauschbar, nicht geprüft). Neues Skript `tests/karte.skr`.
- **Aufgabe `spielwahl` gelöst (09.12.2026, lokales Modell, 1. Versuch, 7 min):** Liste der Spiele in den Gruppen von HASCS IV als Fenster der Engine (`ReserveScreen`, `PrintAt`, `FensterMarkieren`), Tasten wie in HASCS IV (8/2, 9/3, 7/1, Buchstabe, Return/5, Esc), Sprachwahl danach.
  TT: Öffnen 155 ms, Taste unter 5 ms (das Modell setzt nur die Markierung neu, wenn der Ausschnitt bleibt). Prüfstand: Spielname `*` zeigt die Auswahl (`tests/wahl.skr`); die Anzeige zeigt Bilder ohne Spielfeld als leeren Schirm mit Fenster.
  Ohne `games.json` sind die Titel die Ordnernamen; die MiNT-Bibliothek liefert sie unter TOS klein, der Prüfstand schreibt sie groß. Für die echte Fassung `games.json` mitliefern (Titel, Gruppen, Autor).
- **Tastatur und Maus (09.12.2026):** Aufgaben `tastatur` (Tasten des BIOS für die Engine) und `zeiger` (eigener Mauszeiger) vom lokalen Modell je im 1. Versuch gelöst (unter 2 min); Warteschleife `plattform/eingabe_atari.c` von Claude:
  Tasten über Bconin/Kbshift, Maus über die Line-A-Variablen (GCURX/GCURY/MOUSE_BT; VDI-Zeiger versteckt, Grenzen auf 640x400), gehaltener Knopf wiederholt (400, dann 200 ms). Skriptname `-` in PROBE.INF schaltet den Handbetrieb ein (`TASTEN.TXT` schreibt jede Eingabe mit).
  `werkzeuge/hand.py` spielt in Hatari von Hand (Tasten und Klicks über `--cmd-fifo`, die Maus lässt sich dort nicht bewegen): Zustand auf TT und Falcon über ganze Läufe gleich mit dem PC-Skript derselben Tasten, auch mit Klicks.
  `werkzeuge/paket.py` baut `build/hascs4-test.zip` für echte Hardware (alle Namen 8.3). Offen: Test auf echtem TT und Falcon; Falcon-Desktop mit anderer Auflösung (Mausgrenzen); Doppelklick von Hatari kam als ein Klick an.
- **Speicher beim „Speichern“ geklärt (09.12.2026):** Es war nicht Speichern, sondern **Exportieren**: Eine Ziffer wählt im Systemmenü den n-ten Knopf, „5“ ist Exportieren. Speichern kostet rund 39 KB vom größten freien Block,
  Exportieren rund 680 KB (miniz packt alle Spielstände im Speicher). Kein Leck: Die MiNT-Bibliothek gibt große Blöcke nach `free` nicht an GEMDOS zurück, sondern behält sie im eigenen Heap und nimmt sie wieder (dreimal Exportieren kostet nicht mehr als einmal).
  `Malloc(-1)` misst nur, was GEMDOS noch frei hat. Außerdem tut Exportieren auf dem Atari nichts: `DateiAnbieten` und `DateiHolen` sind leere Ersatzfunktionen („Nicht exportiert.“), Importieren ebenso.
- **Titelbild (09.12.2026, Claude):** Laden und Vorspann (6 s, Taste oder Klick beendet) gab es schon in der Engine (`Image.c`, `Start.c`); `anzeige.c` kopiert jetzt `TitelbildPunkte` (640x400, eine Ebene) auf den Schirm, solange `TitelbildVorspannAktiv`. Von unseren Spielen hat nur die Flut eins (`HASCS_II.PIC`).
  Im Skriptbetrieb läuft der Vorspann nicht sichtbar ab (EingabeBis mit Frist endet sofort); geprüft mit `hand.py FLUT tt "warte foto !s57"` auf TT und Falcon (neu in hand.py: `foto`, `!` für Tasten ohne Warten mit Zustand).
- **Farbe (09.12.2026):** `werkzeuge/farbe.py` baut je Spiel `FARBE.DAT` aus den Farbbildern von HASCS IV (crc32 der 32 Bytes einer Kachel, 48x48 → 16x16, Paletten 16 und 256 nach Häufigkeit in den Testläufen gewichtet; Spieldaten nicht im Repo, neu erzeugen).
  Farbmonitor → TT 640x480 mit 16 Farben, Falcon VGA 640x480 mit 256 (sonst 640x400 interlaced); Bild mittig, Rand schwarz; `SCHWARZ.INF` erzwingt schwarzweiß. Schwarzweiß-Anzeige unverändert ins Speicherbild, `farbe_anzeige.c` setzt Geändertes farbig um
  (Bildorte und Fensterkacheln mit Bank → Farbbild, durchsichtige über dem Boden aus `SichtBereich`, sonst über Grau bzw. Fensterpapier; Text zweifarbig). Modell: `farbkachel`, `farbzeiger` (je 1. Versuch).
  **`farbe_anzeige` (schneller machen): Modell in 2 Versuchen knapp gescheitert** (Schritt 83,5 statt 60 ms), Ergebnis aber byte-gleich und im Spiel stark: Zug TT Grab 183 → 104 ms (schwarzweiß 77), Eritra 183 → 130 (100), Flut 220 → 178 (150); Falcon 371 → 219, 376 → 279, 450 → 371.
  Claude hat den Entwurf übernommen (`laeufe/entwuerfe/20261209-112557-…`) und die Grenze „Schritt“ auf 90 ms gesetzt: Die Messung enthält 10,5 ms Testschleife, der Prüfstand hat ein Drittel durchsichtiger Bilder. Kosten: rund 60 KB mehr Speicher; Falcon Flut nur noch 352 KB frei. `werkzeuge/takt.py` misst schwarzweiß gegen Farbe.
  **Seit 09.12. mittags `FARBE16.DAT` (TT) und `FARBE256.DAT` (Falcon) statt `FARBE.DAT`:** schon in Bitebenen, mit Maske, Eintrag für Eintrag gelesen, ohne Umrechnen (Nutzeridee). Laden bis „Spiel aktiviert“ TT 6,8 → 6,5 s, Falcon 7,4–7,6 → 6,4–6,7 s;
  frei danach Grab TT 889 → 1.053 KB, Falcon 435 → 566 KB, Flut Falcon 394 → 443 KB. Auf der Diskette 66–85 KB bzw. 118–152 KB je Spiel. Bild byte-gleich wie vorher.
- **Ton (09.12.2026, Claude):** Kirchners Ton-Schicht (`engine/Sound.c`) lädt die Samples der HASCS-III-Spiele (SMP, WAV, HSN; 8 Bit mit Vorzeichen, mono; gerundet auf die STE-Raten). `patches/14-ton-ohne-sdl.patch` nimmt nur den SDL-Teil heraus,
  `plattform/ton.c` spielt über die STE-kompatiblen DMA-Register von TT und Falcon (Kopie im ST-RAM, 6258 Hz verdoppelt auf 12517 Hz, weil der Falcon die niedrigste Rate nicht kann; neuer Ton ersetzt den alten, Schleife für `LoopSoundN`).
  Ton gibt es nur in vier HASCS-III-Spielen (29 Samples, 736 KB, 28 mit 12517 Hz). Zustand enthält eine Zeile `Ton …` (Zahl, Länge, Prüfsumme, Rate, Schleife): PC und Atari lösen in allen Skripten dieselben Töne aus.
  `werkzeuge/tonprobe.py` schneidet in Hatari als WAV mit: Falcon stimmt mit dem Sample überein (Korrelation 1,0), TT etwa 0,6 bei richtiger Rate und richtigem Sample (vermutlich Klangregler LMC1992 in Hatari; auf echter Hardware prüfen).
- **Speicher (09.12.2026):** `patches/15-speicher-bei-bedarf.patch`: 13 große statische Felder in Funktionen (Konverter `Native.c`, `Dialog.c`, `Disk.c`, zweite Katalogkopie in `GameMenu.c`) holen ihren Speicher erst beim ersten Aufruf
  (calloc, genullt wie vorher, danach behalten; Zeiger auf das ganze Feld plus Makro mit altem Namen, damit `sizeof` stimmt); die Monstertabelle wächst in 128er-Schritten statt fest 2048 Zeilen (143 KB, gebraucht ~800).
  BSS 1.487 → 949 KB; frei am Ende der Testläufe Falcon in Farbe: Flut 443 → 761 KB, Grab 566 → 849 KB, Eritra 977 KB; Zugzeiten unverändert, Vergleiche gleich.
  **Spielkatalog** (115 KB, je Spiel 9,6 KB, meist Beschreibungstexte für die SDL-Auswahl) liegt seit 09.12. auf dem Heap und wird nach `SpielAktivieren` freigegeben (hascs4.c, probe.c): ActivateGame übernimmt alles,
  die Engine behält keinen Zeiger (nur Spielwahl.c, nicht übersetzt). Mit AddressSanitizer alle Testskripte ohne Fehler. Frei Falcon in Farbe danach: Flut 850, Grab 953, Eritra 1.066 KB.
  Für alle 26 Spiele später: schlanker Index für die Auswahl (gut 0,5 KB je Spiel), volle Einträge erst für das gewählte Spiel. **games.json wird bei uns nicht gelesen** (GameMenu.c lädt sie, unser Hauptprogramm ruft das nicht);
  Name ist nicht 8.3 (TOS: GAMES.JSO), ebenso rules.json/texts.json in Spielordnern: bei der Verteilung umbenennen oder über eigenen Namen laden.
  Noch groß: Merk 64 KB (Farbe), mehrere 32-KB-Bilder (Puffer, Kopie, Gemalt, alter Schirm, Titelbild).
- **Tempo Falcon (09.12.2026, Claude):** Profil in Farbe (`PROFIL_BILD=1 python3 werkzeuge/profil.py flut1 falcon`, `PROFIL_SCHWARZ=1` für schwarzweiß): Die Zeit verteilt sich, rund die Hälfte Sicht der Engine
  (`MakeLine`, `SetzeLicht`, `SichtLevelUmrechnung`, `SceneCels`, `SetNewSprite`), ein Viertel Farbumsetzung (`FarbeZeichnen`, `KachelNeu`), der Rest Leinwand und Kleinkram.
  `patches/16-sicht-schneller.patch`: unter SPARSAM kein Lichtfeld (`SichtLicht` liest nur der Renderer von HASCS IV; damit fallen `SetzeLicht` und das Merken fürs Gleiten weg),
  `SichtLevelUmrechnung` ohne Division (zyklische Level) und in Global.c eingebunden, `MakeLine` holt das Feld einmal statt fünfmal. 30 Zufallsverläufe à 250 Schritte (PC) Zustand für Zustand gleich wie vorher, `make vergleich` gleich.
  Zug im Mittel (takt.py), schwarzweiß / Farbe: Falcon Grab 152 → 136 / 219 → 200, Eritra 198 → 159 / 275 → 236, Flut 299 → 237 / 370 → 306 ms; TT Grab 68 / 95, Eritra 79 / 109, Flut 118 / 145 ms.
  Farbe kostet am Falcon weiter 64–77 ms je Zug (8 Ebenen, je Kachel 256 Bytes); mit 16 Farben auch am Falcon wäre es etwa die Hälfte (nicht umgesetzt, Entscheidung des Nutzers: Falcon 256).
  Weiter ginge es nur mit größerem Umbau: Sicht nur für geänderte Kacheln neu rechnen (Engine), oder die Farbumsetzung bekommt von `welt.c` gesagt, welche Kacheln neu sind, statt das Bild zu vergleichen.
- **Marken statt Bildvergleich (09.12.2026, Claude):** Jeder Teil meldet, welche Kacheln er ins Schwarzweiß-Bild schreibt (`KachelFaellig`, `AnzeigeAllesFaellig` in anzeige.h; welt, rahmen, werte, meldungen, fenster, anzeige);
  `FarbeZeichnen` vergleicht nur noch markierte und fällige Kacheln mit der Kopie (`GruppenPruefen` entfällt). Auf dem PC prüft es jede unmarkierte Kachel nach und bricht ab, wenn sie sich doch geändert hat.
  Alle Testskripte mit `HASCS_FARBE=4` und `8`: Farbbilder Byte für Byte gleich wie vorher; 60 Zufallsverläufe ohne fehlende Marke; Teil-Prüfer gleich. `welt.c` setzt die Marken nach der inneren Schleife (Bitmaske):
  direkt darin kostete es auf dem TT 3 ms (vermutlich Befehlscache); auch so „Schritt“ 9,6 → 12,3 ms, Grenze darum 11 → 13 ms (im Spiel schwarzweiß kaum messbar, +0–3 ms).
- **Falcon mit 16 Farben (`FARBE16.INF` im Programmordner):** 640x480x4 (VGA) bzw. 640x400x4 interlaced, Farben aus `FARBE16.DAT` wie am TT. Zug Falcon (takt.py) schwarzweiß / 256 / 16 Farben:
  Grab 139 / 184 / 176, Eritra 162 / 222 / 206, Flut 239 / 289 / 274 ms; frei 951 / 1.165, 1.063 / 1.261, 847 / 1.061 KB. Das Schreiben der Ebenen war also nicht der Hauptposten; 16 Farben bringen vor allem Speicher.
  TT Farbe jetzt Grab 87, Eritra 102, Flut 136 ms (vorher 95 / 109 / 145). `hand.py`: `HAND_FARBE16=1`; behoben: mit `HAND_SCHWARZ` fehlte dem Prüfstand die PROBE.INF.
- **Starter mit Farbwahl (09.12.2026, Claude):** `HASCS16.PRG` und `HASCS256.PRG` (`plattform/starter.S`, 451 Bytes, ohne C-Bibliothek: Mshrink, Pexec von HASCS4.PRG aus demselben Ordner mit Kommandozeile `16`/`256`, Meldung wenn es fehlt).
  HASCS4.PRG liest die Zeile aus der Basepage (nicht argv, damit ein geerbtes ARGV des Desktops nicht stört): `16`, `256`, `SW`; sie geht vor SCHWARZ.INF/FARBE16.INF (`BildschirmWahl`). Wahl im Systemmenü verworfen: Moduswechsel im Spiel bräuchte für 256 Farben 300 KB am Stück.
  In Hatari geprüft (Farben im Bildschirmfoto gezählt): Falcon HASCS16 14, HASCS256 179 Farben; TT mit beiden 16 Farben. `hand.py`: `HAND_PRG=hascs16`/`hascs256`. Ebenfalls geprüft (09.12.): SW über einen Starter `make build/atari/hascssw.prg` (kleine Buchstaben, wegen hand.py), TT und Falcon an VGA schwarzweiß 640x400; fehlendes HASCS4.PRG (`HAND_OHNE4=1`): Meldung auf gelöschtem Schirm (ESC E, sonst stand sie über dem Desktop), eine Taste führt am TT und Falcon zurück zum Desktop.
- **Tempo Falcon, zweite Runde (09.12.2026, Claude):** vier Schritte, alle unter SPARSAM bzw. in der Atari-Anzeige:
  `patches/17-sicht-in-einem-zug.patch`: `PrintSichtBereich` ruft nicht mehr 529-mal `SetNewSprite` → `SceneCels` → `SceneTileInWorld`/`SichtWiederholung`/`SichtLevelUmrechnung`, sondern `SichtAllesSetzen`: Der Mono-Weg kennt nur „sichtbar mit oberstem Bild“ oder 513, und Rand, Wiederholung und Level-Koordinaten hängen je nur von Spalte oder Zeile ab (einmal je Achse gerechnet, `SichtAchsen`, auch in `CopySichtBereich`). Kachel des Spielers weiter über `SetNewSprite`. Auf dem PC wird jede Kachel gegen `SceneCels` nachgeprüft (Abbruch bei Abweichung).
  `patches/18-mono-zeilen.patch`: `SetMonoSprite`/`SetMonoChar` rechnen die Adresse einmal je Kachel statt `LwWort`/`LwByte` je Punktzeile.
  `patches/19-strahlen-tabelle.patch`: die Sichtstrahlen (93 Steigungen × 4 bei Radius 11) einmal je Radius als Feldtabelle (Bytepaare, rund 8 KB), `StrahlenGehen` läuft sie in derselben Reihenfolge ab (wichtig: der erste Strahl auf einem Feld entscheidet über LevelBekannt).
  `farbe_anzeige.c`: eigene Zeichner für 8 Ebenen (`PlanarZeichnen8`, `Zweifarbig8`, Mischen), auf dem Atari mit Langworten.
  Geprüft: 30 Zufallsverläufe Zustand gleich, Farbbilder aller Skripte (4 und 8 Ebenen) Byte für Byte gleich, `make vergleich` gleich, `make pruefe A=farbe_anzeige` MATCH (Atari-Fälle zur Hälfte 8 Ebenen).
  Der Aufruf von `LeinwandKopieren` in flut1 ist der Einleitungsdialog (68 Zeilen Text, V2Dialog scrollt sein Fenster), nicht der Spielzug; das Profil von flut1 enthält viel Vorspann.
  Zug (takt.py) Falcon schwarzweiß / 256 / 16 Farben: Grab 139 → 66 / 184 → 107 / 176 → 103, Eritra 162 → 98 / 222 → 150 / 206 → 143, Flut 239 → 156 / 289 → 198 / 274 → 194 ms; TT schwarzweiß / Farbe Grab 33 / 51, Eritra 48 / 71, Flut 77 / 96 ms. Speicher unverändert.
  Rest am Falcon (Profil Eritra, Farbe): Farbumsetzung `KachelNeu`/`FarbeZeichnen` gut 20 % (die Weltkacheln ändern sich bei jedem Schritt alle), `WeltZeichnen`, `SichtAllesSetzen`, Zustandsprotokoll des Prüfstands (`vfprintf`/`fwrite`, nur im Test).
- **HASCS4.PRG (09.12.2026):** das Programm zum Spielen (`plattform/hascs4.c`, `make atari` baut es mit, ohne Symbole 615 KB): Spielauswahl aus SPIELE, Handbetrieb, Zufall aus dem 200-Hz-Takt, Ende im Titelmenü oder Control-Q (Desktop wird wiederhergestellt).
  Keine Steuerdateien; `PROTOKOL.INF` schaltet ZUSTAND.TXT, TASTEN.TXT und TAKT.TXT ein. Lademeldung (`AnzeigeLademeldung`) beim Suchen und Laden statt weißem Schirm. Behoben dabei: Startpalette im Farbmodus wurde nie gesetzt (Text war am Falcon rot).
  `hand.py`: `HAND_PRG=hascs4`, `HAND_SCHWARZ=1`, Ereignis `^q`. Geprüft in Hatari: Falcon Farbe (Auswahl, Sprachwahl, Lademeldung, Titelbild, Spiel), TT schwarzweiß, Control-Q. `paket.py` liefert jetzt HASCS4.PRG.
- **Exportieren/Importieren umgebaut (09.12.2026, Nutzerwunsch):** beide zeigen jetzt ein Fenster, wie man Spielstände von Hand zwischen Atari und PC kopiert (`plattform/austausch_hinweis.c`, `patches/13-austausch-hinweis.patch`; im Systemmenü wird vorher gespeichert).
  Geprüft: auf dem PC gespeichert und auf dem Atari geladen ergibt denselben Zustand wie das Laden auf dem PC, und umgekehrt. Dateien: `NAME.sav` (JSON, Zeilenende egal) und `NAME.001` usw. (byte-gleich).
  Fallen: TOS schreibt `NAME.SAV` groß, Linux sucht `NAME.sav`; TOS kennt nur 8 Zeichen; die Browserfassung exportiert eine `.hascs4save` (ZIP mit denselben Dateien und `spielstand.json`). Testskript `tests/austausch.skr`.
- **Echter Bildschirm (`plattform/bildschirm.c`):** ST-High 640x400 auf TT (`Setscreen(…, 2)`) und Falcon (`VsetScreen` mit STMODES|COL80|BPS1), Bildspeicher im ST-RAM. TT: Farben 254/255, und Bit 1 im Farbregister 0 kehrt das ganze Bild um, muss gelöscht sein.
  Ansehen: `python3 werkzeuge/zeige.py eritra2 tt 60` (Foto aus Hatari nach 60 Eingaben). Beide Rechner liefern dasselbe Bild. Auf echter Hardware noch nicht getestet.
- **FPU:** 68882 auf dem TT bringt nichts Nennenswertes (Eritra 344 statt 363 ms je Zug, Grab 218 statt 186 ms). Vorerst ohne.
- Binden gegen die 68000er-Bibliotheken (`BIB`): die Variante m68020-60 der MiNT-Werkzeuge benutzt immer die FPU und stürzt ohne sie beim Start ab.
- `SetzeZufall(0)` stellt bei uns den Stand vor der Entschlüsselung wieder her statt die Uhrzeit zu nehmen; sonst hängt das Spiel von der Reihenfolge im Dateisystem ab.
- Ein HASCS-III-Spiel muss im Spielordner liegen, aus ihm kommen Zeichensatz und Fensterbilder.

## Vorlage für die Anzeige
`~/hascs-original/hascs3-c-2012`: C-Portierung von HASCS III 1.43 (Lew Palm und Peter Backes, 2012, SDL 1, GPL 3 oder neuer, öffentlich als `rattacresh/hascs` auf GitHub), der Vorläufer von HASCS IV. 14 von 16 geprüften Modulen übersetzen unverändert für den 68030,
zusammen rund 76 KB Code; nur `HASCSSystem.c` und `Sound.c` brauchen SDL. Enthält die in HASCS IV entfernten Routinen `PrintCharakter`, `PrintMenue`, `PrintLevelName`, `SetOldSprite`/`SetNewSprite` und das Textfenster (`BeginOutput`) für 640x400 in Schwarzweiß.
Spielt nur HASCS III, nicht I und II. Plan: die Logik von HASCS IV behalten und diese Routinen als Vorlage für unsere Anzeige nehmen.

## Aufbau der Anzeige (`plattform/anzeige.h`)
Bild 640x400, eine Ebene, Aufteilung wie HASCS III. Jeder Teil ist eine eigene Datei und Aufgabe und zeichnet nur Geändertes direkt in den Bildspeicher; `anzeige.c` setzt sie vor jedem Warten zusammen.
Reihenfolge: `welt` (Spielfeld aus `OldScreen`), `rahmen` (Rahmen, Levelname, Heldenname, Symbolleiste), `werte`, `meldungen`, `fenster` (1-Bit-Leinwand des offenen Fensters darüber). Aufgaben mit `bereit = false` sind nur vorgemerkt: Auftrag und Prüfer schreibt Claude, wenn sie dran sind.
Gemeinsam: `plattform/kachel.h` (Kachel malen, Schleife aus der Aufgabe `welt`), `tests/teil_test.h` (Prüfgerüst für Teile aus ganzen Kacheln), `tests/zellen_test.h` (dasselbe für Textzellen von 8x16 Punkten), Zeitgrenzen in `werkzeuge/pruefe.py` (`GRENZE`). Vor dem Start jeder Aufgabe: Vergleichslösung, absichtliche Fehler, Bild im Emulator ansehen.
Bilder aus dem Prüfstand auf dem PC: `HASCS_BILDER=<ordner>` legt vor jeder Eingabe ein PBM ab. Zeitgrenzen der Aufgabe `welt` stammen aus einer schlichten Vergleichslösung von Claude (nicht im Repo): alles neu rund 8 ms, nichts geändert rund 4 ms auf dem TT.

## Offen, der Reihe nach
Aufstellung der Masken: `MASKEN.md`. Fast alle kommen fertig aus der Fensterleinwand, eine Kopierroutine (`fenster`) zeigt sie; eigene Arbeit brauchen Karte und Spielauswahl.
1. Anzeige fertig, mit Titelbild (`welt`, `rahmen`, `werte`, `meldungen`, `fenster`, `spielwahl`, Karte, Systemmenü).
2. Erster Test auf echtem TT und Falcon (`build/hascs4-test.zip`), mit Farbe und Ton. 3. Später: Verteilung der Spiele (Festplatte, Disketten-Images).
4. Später, Tempo (vorgemerkt 09.12.2026): Farbumsetzung der Spielfeldkacheln ohne Bildvergleich. Heute ordnet `KachelNeu` jede geänderte Kachel über ihr Schwarzweiß-Muster (16 Worte, Summe, `MerkSuchen`, crc32) ihrem Farbbild zu; bei jedem Schritt ändern sich alle 529 Weltkacheln, das ist gut 20 % der Zugzeit am Falcon (Eritra, Farbe).
   Idee: `welt.c` kennt die Bildnummer jeder Kachel (OldScreen) und gibt sie mit; die Farbumsetzung nimmt den Eintrag dann über eine Tabelle Bildnummer → Farbeintrag (einmal je Spiel gefüllt) und braucht weder Schlüssel noch Suche. Umgedrehte Kacheln und Fenster über dem Spielfeld müssen weiter über das Muster gehen. Gewinn geschätzt 15–25 ms je Zug am Falcon.
   Dazu, erst zusammen mit dem Umbau (zusammen geschätzt 5–10 ms je Zug am Falcon, nicht gemessen):
   a) `MischZeichnen` (8 Ebenen): zwei Ebenen je Langwort, Maske doppelt (`m << 16 | m`); UND/ODER haben keinen Übertrag zwischen den Hälften, halbiert die Rechenbefehle. Nur durchsichtige Kacheln.
   b) `MerkSuchen`: Vergleich der 16 Musterworte als 8 Langworte (liegen am Stück); Schlüssel über Langworte oder per XOR statt Summe (kein Übertrag; überall gleich bilden, auch in `BodenGleich`). Ein schlechterer Schlüssel kostet nur einen Vergleich mehr.
   c) Zwei Nachbarkacheln je Langwort: im Schwarzweiß-Bild liegt eine Kachelzeile (2 Bytes) neben der der rechten Nachbarin; Änderungsprüfung (`KachelGleich`) und Kopie in `Kopie` paarweise, 16 statt 32 Zugriffe für zwei Kacheln.
   d) `SichtAllesSetzen`: „im Level und keine Wiederholung“ je Spalte als Bitmaske (23 Bit), Bittest statt Prüfung je Kachel; kostet dort nur noch rund 5 %, also zuletzt.
   Blitter (Falcon) hilft hier nicht: die Zeit geht ins Zuordnen, nicht ins Kopieren; Kacheln zu klein für den Einrichtaufwand, am Falcon nicht schneller als die CPU, der TT hat keinen.
   Stand 09.12. abends: a) und b) als Aufgabe `farbe_langwort` fürs lokale Modell (Nachtlauf). Prüfer misst jetzt auch 8 Ebenen (`alles8`, `nichts8`, `schritt8`, Test `tests/farbe_anzeige_test.c`); Vergleichslösung (außerhalb des Repos) schritt8 95 → 88,5 ms am TT. c) gemessen und verworfen: macht „nichts geändert“ langsamer (6,8 → 9,5 ms).
   Ergebnis 09.12. 21:45: das lokale Modell hat `farbe_langwort` im ersten Versuch nach 9 Minuten gelöst (db74dbd; a, b, dazu `PlanarZeichnen4` mit Langworten). Nachgeprüft: Farbbilder aller Skripte gleich, `make vergleich` gleich. Zug Falcon 256 Farben (takt.py): Grab 107 → 107, Eritra 150 → 147, Flut 198 → 193 ms; 16 Farben 103 / 141 / 188 ms.
   **Bildnummer gemessen und verworfen (09.12. abends):** Prototyp auf dem lokalen Zweig `nummer-proto` (db9a613, Skript `werkzeuge/proto/bildnummer_proto.py`): welt.c gibt die Nummer je Kachel mit (`AnzeigeNummer`), farbe_anzeige.c nimmt den Eintrag aus einer Tabelle Nummer → Eintrag. Farbbilder gleich, der Nummernweg greift bei 64 % der neu gezeichneten Kacheln (Eritra), trotzdem langsamer: Falcon 256 Farben Grab 107 → 117, Eritra 147 → 153, Flut 193 → 198 ms, schwarzweiß +3–4 ms (Speichern der Nummer in der inneren Schleife von welt.c). Das Nachschlagen war nicht der teure Teil, sondern das Zeichnen der Farbkacheln; zusätzliche Buchführung kostet auf dem 68030 (256 Bytes Befehls- und Datencache) mehr, als sie spart.
