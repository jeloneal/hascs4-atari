## Task: the mouse pointer

HASCS IV is a role-playing game engine in C that we port to the Atari TT and Falcon (68030, 32 or 16 MHz, 4 MB, no FPU). The display is done; now the input. A wait loop (written separately) asks the BIOS for keys and the
line-A variables for the mouse and uses two small routines, which are your task here. The header with both:

```c
/* Eingabe auf dem Atari: Tastatur über das BIOS, Maus über die Line-A-Variablen, ein eigener Mauszeiger. Die Warteschleife (eingabe_atari.c) setzt das zusammen. */
#ifndef EINGABE_H
#define EINGABE_H
#include <stdint.h>
#include "anzeige.h"

/* tastatur.c: eine Taste, wie Bconin(2) sie liefert (Bits 16-23 Scancode, Bits 0-7 ASCII-Zeichen in Atari-Zeichensatz), und die Umschalttasten aus Kbshift(-1)
   (Bit 0 rechte, Bit 1 linke Umschalttaste, Bit 2 Control, Bit 3 Alternate, Bit 4 CapsLock), übersetzt für die Engine. */
typedef struct {
	char ch;              /* das Zeichen für WaitInput, 0: keins */
	unsigned cp;          /* bei einem Zeichen ab 128 sein Unicode-Codepoint (WaitInputCodepoint), sonst 0 */
	int pfeil;            /* 1: eine Pfeiltaste (TastePfeil) */
	int umschalt;         /* 1: eine Umschalttaste gehalten (TasteUmschalt) */
	int ziffernblock;     /* 1: eine Ziffer des Ziffernblocks (TasteZiffernblock) */
	int ende;             /* 1: Control-Q, das Programm beenden */
} TasteTyp;
int TasteUebersetzen(unsigned long bios, unsigned shift, TasteTyp *t);      /* 1, wenn die Taste etwas bedeutet; sonst 0 und *t ganz 0 */

/* zeiger.c: der Mauszeiger, 16x16 Punkte, die Spitze oben links. Wo die Maske gesetzt ist, steht der Punkt des Bildes (1 schwarz), sonst bleibt der Schirm. */
static const uint16_t ZeigerBild[16]  = { 0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00, 0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000 };
static const uint16_t ZeigerMaske[16] = { 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80, 0xFFC0, 0xFE00, 0xEF00, 0xCF00, 0x0780, 0x0780, 0x0380, 0x0000 };
void ZeigerZeigen(const AnzeigeZiel *z, int x, int y);     /* Zeiger mit der Spitze auf Punkt x, y (0-639, 0-399) zeichnen; stand er schon, vorher wegnehmen */
void ZeigerWeg(const AnzeigeZiel *z);                      /* wegnehmen: was darunter stand, wieder hinschreiben; stand er nicht, nichts tun */
void ZeigerVergessen(void);                                /* der Schirm wurde neu gezeichnet: er steht nicht mehr, nichts wiederherstellen */
#endif
```

File: `plattform/zeiger.c`, the three functions `ZeigerZeigen`, `ZeigerWeg` and `ZeigerVergessen`. At the moment they do nothing.

The screen: `z->basis` points to point line 0, the next point line begins `z->zeile` bytes later (`z->zeile` is not always 80). A line has 640 points in 80 bytes, a set bit is black, the highest bit of a byte is the leftmost point. 400 lines.

### What to draw
`ZeigerZeigen(z, x, y)`: the pointer with its tip at point x, y (x 0 to 639, y 0 to 399). For j and i from 0 to 15: if bit (15 - i) of `ZeigerMaske[j]` is set, point (x + i, y + j) becomes bit (15 - i) of `ZeigerBild[j]`;
where the mask bit is 0 the point stays as it is. Points beyond the screen (x + i > 639 or y + j > 399) are not drawn, and nothing beyond byte 79 of a line or line 399 may be written.
Before drawing, keep what stands there, so that `ZeigerWeg` can put it back. If the pointer was shown already, take it away first (as `ZeigerWeg` does), then draw it at the new place.

`ZeigerWeg(z)`: write back what stood under the pointer, exactly the bytes you changed. If no pointer is shown: do nothing.

`ZeigerVergessen()`: the screen was drawn anew, the pointer is not there any more. Afterwards `ZeigerWeg` does nothing, and the next `ZeigerZeigen` does not write anything old back.

### What the rest of the program promises, and what you must take care of
While the pointer is shown, nobody else writes into the bytes x / 8 to (x + 15) / 8 of the lines y to y + 15. **Everything else on the screen can change** between your calls. So save and restore only these bytes:
when x is a multiple of 8, the pointer covers two bytes per line, not three, and a third byte you saved may be out of date when you write it back.

### Speed on the TT
Moving the pointer (`ZeigerZeigen` while it is shown) at most 0.4 ms, showing and taking it away at most 0.4 ms. No division or multiplication in the inner loop; shift a 16-bit mask word into a 24-bit value once per line.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC with AddressSanitizer.

### What the check does (`make pruefe A=zeiger`, about 20 seconds)
20000 random cases on the PC, many near the right and lower edge: show, move, take away, forget, while other bytes of the screen change. It prints the first wrong byte with what is, what should be and what stood there without pointer. Then the speed in the emulator.

Start now: write the three functions, run `make pruefe A=zeiger`, then fix what it shows.
