## Task: the mouse pointer on the colour screen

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

The black-and-white version of the pointer exists (`plattform/zeiger.c`, worth a look), with the image and mask from `plattform/eingabe.h`:
```c
static const uint16_t ZeigerBild[16]  = { 0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00, 0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000 };
static const uint16_t ZeigerMaske[16] = { 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80, 0xFFC0, 0xFE00, 0xEF00, 0xCF00, 0x0780, 0x0780, 0x0380, 0x0000 };
```
File: `plattform/farbzeiger.c`, the three functions `FarbZeigerZeigen`, `FarbZeigerWeg` and `FarbZeigerVergessen`. At the moment they do nothing.

### What to draw
`FarbZeigerZeigen(z, x, y)`: the pointer with its tip at point x, y (x 0 to 639, y 0 to 399). For j and i from 0 to 15: if bit (15 - i) of `ZeigerMaske[j]` is set, point (x + i, y + j) gets colour 1 if bit (15 - i) of `ZeigerBild[j]` is set, else colour 0;
that means plane 0 gets the image bit and every other plane gets 0. Where the mask bit is 0 the point stays. Points beyond the picture (x + i > 639 or y + j > 399) are not drawn, and nothing right of point 639 (byte 80 * ebenen of a line) or below line 399 may be written.
Before drawing, keep what stands there so that `FarbZeigerWeg` can put it back. If the pointer was shown already, take it away first, then draw it at the new place.
`FarbZeigerWeg(z)`: write back exactly what stood under the pointer. If no pointer is shown: nothing. `FarbZeigerVergessen()`: the screen was drawn anew; afterwards `FarbZeigerWeg` does nothing and the next `FarbZeigerZeigen` writes nothing old back.
`z` is the same in `FarbZeigerZeigen` and the following `FarbZeigerWeg`; `z->ebenen` is 4 or 8, `z->zeile` at least `80 * ebenen` and not always equal to it.

### What the rest of the program promises
While the pointer is shown, nobody else writes into the 16-point groups x / 16 to (x + 15) / 16 of lines y to y + 15 (all planes of these groups). Everything else on the screen can change between your calls.
So save and restore only these groups: when x is a multiple of 16 the pointer covers one group per line, not two, and a second group you saved may be out of date when you write it back.

### Speed on the TT
Moving the pointer (`FarbZeigerZeigen` while it is shown, which includes taking it away): with 4 planes at most 0.5 ms, with 8 planes at most 0.8 ms. Use whole words, shift the mask once per line into a 32-bit value; no memcpy for 8 or 16 bytes.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC (64 bit, little endian) with AddressSanitizer.

### What the check does (`make pruefe A=farbzeiger`, about 20 seconds)
20000 random cases on the PC, many near the right and lower edge and on multiples of 16, with 4 and 8 planes: show, move, take away, forget, while other bytes change. It prints the first wrong byte with the group, plane, what is, what should be and what stood there without pointer. Then the speed in the emulator.

Start now: write the three functions, run `make pruefe A=farbzeiger`, then fix what it shows.
