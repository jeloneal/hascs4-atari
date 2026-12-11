## Task: colour tiles in bit planes

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). It runs in black and white; now it gets colour: the TT shows 640x480 with 16 colours (4 bit planes), the Falcon 640x480 with 256 colours (8 bit planes).
The game picture is still drawn in black and white into memory, and another part puts it on the colour screen tile by tile (16x16 points). The header:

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

The layout of the colour screen ("interleaved bit planes"): in every point line, each group of 16 points takes `ebenen` words one after another; word 0 holds bit 0 of the colour number of the 16 points, word 1 bit 1, and so on.
The highest bit of a word is the leftmost point, and in memory the high byte comes first (on the PC and on the Atari; `htons` from `<arpa/inet.h>` turns a number into this order and costs nothing on the Atari).
So point x of line y has its bits in the words at byte `y * zeile + (x / 16) * 2 * ebenen + 2 * e`, bit `15 - x % 16`, for e = 0 to ebenen - 1.

File: `plattform/farbkachel.c`, the three functions `PlanarAusFarben`, `PlanarZeichnen` and `ZweifarbigZeichnen` (see the header for what each does). At the moment they do nothing.

### Details
- `PlanarAusFarben`: `planar` is an array of `uint16_t` in the byte order of the machine (a number, not bytes): word `j * ebenen + e` has bit (15 - x) set if bit e of `farben[j * 16 + x]` is set. It writes exactly `16 * ebenen` words. Bits of a colour number above `ebenen` are ignored.
  It runs when a game loads, about 500 times; it may be slower than the others.
- `PlanarZeichnen`: line j of the tile gets the words `planar[j * ebenen]` to `planar[j * ebenen + ebenen - 1]`, high byte first. 16 lines, `zeile` bytes apart. Nothing else may be written.
- `ZweifarbigZeichnen`: `bits[2 * j]` and `bits[2 * j + 1]` are the 16 points of line j (first byte left, highest bit leftmost). A set point gets colour `tinte`, the others colour `papier`: for plane e that is the word
  (bits if bit e of tinte is set, else 0) OR (the inverted bits if bit e of papier is set, else 0). tinte and papier are below `1 << ebenen`.

`p` is even, `zeile` is even and not always 160 or 320. Write words with `*(uint16_t *)q = htons(w)` or byte by byte.

### Speed on the TT (measured in the emulator, per call)
- `PlanarZeichnen`: 4 planes at most 40 us, 8 planes at most 70 us. These are 64 or 128 words: copy, nothing else.
- `ZweifarbigZeichnen`: 4 planes at most 60 us, 8 planes at most 100 us. Decide once per call which of the four words (0, bits, inverted bits, all set) each plane gets, not per line.
- `PlanarAusFarben` with 8 planes: at most 1.7 ms.
A whole screen has 1000 tiles, so this matters. No division or multiplication in the inner loops.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=farbkachel`, about 20 seconds)
20000 random cases on the PC against a slow reference, point by point, with random bytes around the tile that must stay; it prints the first wrong byte with the colour numbers of that line. Then the speed in the emulator.

Start now: write the three functions, run `make pruefe A=farbkachel`, then fix what it shows and make it fast.
