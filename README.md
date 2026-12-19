# HASCS IV für Atari TT und Falcon

Portierung von **HASCS IV** auf echte Atari-Rechner: TT und Falcon, 68030, 4 MB, ohne FPU. Schwarzweiß in 640 × 400,
in Farbe auf dem TT mit 16 und auf dem Falcon mit 256 Farben, mit Ton über den DMA-Ton.

**Stand: in Arbeit.** Die Spiellogik läuft im Emulator Hatari auf TT und Falcon Zug für Zug gleich wie auf dem PC.
Auf einem echten Falcon läuft das Spiel mit Farbe und Ton (erster Test Dezember 2026), der Test auf einem echten TT steht noch aus.

## Herkunft und Lizenz

- **HASCS I bis III** © 1987–1995 Alexander Kirchner. Er hat 2012 sämtlichen Quellcode von HASCS unter die GPL gestellt.
- **HASCS IV** © 2026 Lew Palm, C-Portierung © 2012 Peter Backes und Lew Palm. GPL 3 oder neuer, siehe `engine/LICENSE`.
- **Diese Portierung** steht ebenfalls unter der GNU General Public License, Version 3 oder (nach Wahl) jeder späteren
  Version, siehe `COPYING`.
- Mitgelieferte Bibliotheken unter `engine/third_party/` (cJSON, miniz) unter ihren eigenen Lizenzen.

## Aufbau

- `engine/` die Quellen von HASCS IV, ohne Editor und Demo. Unverändert bis auf diese Bereinigung beim
  Veröffentlichen: In zwei Kommentaren und einer nicht übersetzten Konstante (`engine/Spielwahl.c`) ist die Adresse
  der Testfassung von HASCS IV durch `<HASCS-IV-Seite>` ersetzt.
- `patches/` die Änderungen an der Engine für den Atari, beim Bauen auf eine Kopie angewandt.
- `plattform/` alles Eigene für den Atari: Anzeige, Farbe, Eingabe, Ton, Starter, Prüfstand.
- `werkzeuge/`, `tests/` Bauen und Starten in Hatari, Vergleich PC gegen Atari, Eingabeskripte, Umrechnung der Farbbilder.
- `aufgaben/` Aufträge und Prüfer für das lokale Sprachmodell, das große Teile der Atari-Anzeige geschrieben hat.
- `CHANGELOG.md` was sich von Veröffentlichung zu Veröffentlichung geändert hat.
- `NOTES.md` Arbeitsnotizen mit Befunden und Messwerten (Messwerte aus dem Emulator).
- Nicht enthalten: die Spieldateien. Sie stammen aus der Sammlung von HASCS IV.

## Bauen

Gebraucht werden der Cross-Compiler `m68k-atari-mint-gcc` mit MiNT-Bibliothek, ein C-Compiler für den PC und für die
Tests der Emulator Hatari mit EmuTOS.

```
make pc atari          # Prüfstand für PC und Atari bauen
make vergleich         # Testskripte auf PC, Falcon und TT spielen und Zustand für Zustand vergleichen
```

Einzelheiten und Fallen stehen in `NOTES.md`.

## Hinweis zur Veröffentlichung

Dieses Repository ist ein Abzug des Arbeitsstands. Die Entwicklung läuft in einem privaten Repository, jede
Veröffentlichung erscheint hier als ein Commit.
