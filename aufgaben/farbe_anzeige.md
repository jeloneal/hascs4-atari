## Task: make the colour display fast

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). The game picture is drawn in black and white into memory (640x400, one bit per point, 40x25 tiles of 16x16 points).
`plattform/farbe_anzeige.c` puts it on the colour screen tile by tile: where a picture stands, its colour image from FARBE.DAT; text and everything else in two colours. **It works, but it is too slow**: on the TT a step of the hero costs 169 ms in it, a picture where nothing changed 67 ms.
Your task: make it fast. **What it draws must stay exactly the same, byte for byte, and the same tiles must be drawn and left alone** (the check compares with the current version, `tests/farbe_ref.inc`, an unchanged copy of it).
File: `plattform/farbe_anzeige.c`. You may change everything in it, keep the functions of the header:

```c
/* farbe_anzeige.c: das Schwarzweiß-Bild farbig auf den Farbschirm */
#ifndef FARBE_ANZEIGE_H
#define FARBE_ANZEIGE_H
#include "anzeige.h"
#include "farbe.h"
void FarbeSchirm(const FarbZiel *z);                 /* ab jetzt in Farbe auf diesen Schirm */
int FarbeAktiv(void);
const FarbZiel *FarbeZiel(void);
const unsigned char *FarbeLaden(const char *ordner); /* FARBE.DAT des Spiels (Ordner mit / am Ende); die Palette (16 oder 256 x RGB) oder NULL */
void FarbeFreigeben(void);
void FarbeZeichnen(const AnzeigeZiel *bild, int alles, int spielfeld);    /* spielfeld 0: vor dem Spiel, Bilder nur in Fenstern */
#endif
```
```c
/* Farbe auf TT (640x480, 16 Farben, 4 Ebenen) und Falcon (640x480, 256 Farben, 8 Ebenen). Der Atari legt Farbbilder in verschränkten Ebenen ab:
   in jeder Punktzeile für je 16 Punkte `ebenen` Worte hintereinander, das erste Wort trägt Bit 0 der Farbnummer, das nächste Bit 1 und so fort; das höchste Bit eines Wortes ist der linke Punkt.
   Das Spielbild entsteht weiter schwarzweiß (anzeige.h); farbe_anzeige.c setzt es Kachel für Kachel auf den Farbschirm. */
#ifndef FARBE_H
#define FARBE_H
#include <stdint.h>

/* Der Farbschirm: basis zeigt auf das erste Byte der ersten Punktzeile des Spielbilds (640x400), die nächste beginnt `zeile` Bytes weiter. basis und zeile sind gerade. ebenen ist 4 oder 8. */
typedef struct { unsigned char *basis; unsigned zeile; int ebenen; } FarbZiel;

/* farbkachel.c */
/* Ein Bild aus 16x16 Farbnummern (Zeile um Zeile, je ein Byte, nur die unteren `ebenen` Bits zählen) in Ebenen umrechnen: planar bekommt 16 Zeilen zu je `ebenen` Worten,
   Wort j * ebenen + e ist Ebene e von Zeile j, in der Bytefolge des Rechners (das höchste Bit ist der linke Punkt). */
void PlanarAusFarben(const unsigned char farben[256], int ebenen, uint16_t *planar);
/* Ein so umgerechnetes Bild auf eine Kachel malen. p: das erste Byte der Kachel im Farbschirm (Kachel tx, ty: basis + ty * 16 * zeile + tx * 2 * ebenen). */
void PlanarZeichnen(unsigned char *p, unsigned zeile, int ebenen, const uint16_t *planar);
/* Eine Schwarzweiß-Kachel (32 Bytes, Zeile um Zeile zwei Bytes, wie im Schwarzweiß-Bild) zweifarbig malen: gesetzte Punkte in Farbe tinte, die anderen in Farbe papier. */
void ZweifarbigZeichnen(unsigned char *p, unsigned zeile, int ebenen, const unsigned char bits[32], unsigned tinte, unsigned papier);

/* farbzeiger.c: der Mauszeiger auf dem Farbschirm, Bild und Maske wie in eingabe.h: wo die Maske gesetzt ist, ein Punkt des Bildes in Farbe 1 (schwarz), sonst in Farbe 0 (weiß); ohne Maske bleibt der Punkt. */
void FarbZeigerZeigen(const FarbZiel *z, int x, int y);       /* Spitze auf Punkt x, y (0-639, 0-399); stand er schon, vorher wegnehmen */
void FarbZeigerWeg(const FarbZiel *z);                        /* wieder hinschreiben, was darunter stand; stand er nicht, nichts */
void FarbZeigerVergessen(void);                               /* der Schirm wurde neu gezeichnet */
#endif
```
`PlanarAusFarben`, `PlanarZeichnen` and `ZweifarbigZeichnen` are fast already (farbkachel.c); use them.

### What the file does now (read it first, it is short)
Per call, for each of the 1000 tiles: copy its 32 bytes out of the black-and-white picture, decide whether a picture stands there (`BildOrt`, or in an open window the `kachel` info of its canvas), and compare with what was drawn there last time.
If changed: crc32 of the 32 bytes (`mz_crc32`), binary search in the table; found: draw its planes, for a transparent image mixed with the colour image of its ground (on the playing field `SichtBereich[tx - 1][ty - 1].Feld`, its picture `FelderSprite[Feld]`) or a fixed colour. Not found or no picture place: two colours.
Unchanged transparent tiles on the playing field are checked every time: crc32 of their ground and a search. That is why even an unchanged picture is slow.

### Where the time goes, and ideas
- crc32 of 32 bytes with `mz_crc32` is slow on the 68030. Remember results: the same 32 bytes always give the same entry. A small hash table (for example 512 or 1024 slots, keyed by a cheap sum of the 16 words, storing the 32 bytes and the entry pointer) answers most questions with one comparison.
  A table-driven crc32 (256 entries, standard polynomial 0xEDB88320, same results as `mz_crc32`) is also much faster if you still need it.
- For the ground check, remember the `Feld` number you used, not the image: if `SichtBereich[tx - 1][ty - 1].Feld` is the same number as last time, the ground is the same (`FelderSprite` only changes when a game is loaded, and then `FarbeLaden` runs).
- Compare the 16 lines of a tile directly in the black-and-white picture against your copy as 16-bit words, without copying first; copy only when it changed.
- Everything is decided per tile; nothing needs division or multiplication in the loops (`ty * 16 * zeile` once per row of tiles).

### Exactly what must stay the same
A tile is drawn when, and only when: `alles` is set or it was never drawn; or its 32 bytes differ from last time; or whether it is a picture place (`BildOrt`, window `kachel` bank) changed; or it shows a transparent image on the playing field mixed with a ground, and that ground image changed.
What is drawn: as now (see the file). The check puts spots on the colour screen and compares everything.

### Speed on the TT (measured in the emulator, 4 planes, no window)
- `alles` 1: at most 90 ms (now 189).
- nothing changed: at most 15 ms (now 67).
- a step, all 529 tiles of the playing field changed: at most 60 ms (now 169).

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer. Static data is fine, a few tens of KB more too.
The engine already has many global names (`Text`, `Fenster`, `Tabelle` ...); make your own helpers `static`.

### What the check does (`make pruefe A=farbe_anzeige`, about 30 seconds)
20000 random cases on the PC: pictures from tiles with and without colour image, transparent ones, text, inverted tiles, windows with picture and text tiles, grounds that change, `AnzeigeTitel`, 4 and 8 planes.
Your version and the old one draw on two screens with the same spots; the first different byte is printed with its tile and what stands there. Then the speed in the emulator.

Start now: read the file, run `make pruefe A=farbe_anzeige` once to see the times, then make it faster step by step and run the check after each step.
