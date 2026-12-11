## Task: translate Atari keys for the engine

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

File: `plattform/tastatur.c`, the function `TasteUebersetzen`. At the moment it returns 0 for every key.

### The rules, checked in this order; the first that fits decides
Let `s = (bios >> 16) & 0xFF` (scancode) and `a = bios & 0xFF` (ASCII code). Bits 24-31 of `bios` mean nothing here.
1. Arrow keys, whatever `a` is: s 0x48 (up) gives '8', 0x50 (down) '2', 0x4B (left) '4', 0x4D (right) '6', and `pfeil` = 1.
2. Numeric keypad digits, whatever `a` is: s 0x67 '7', 0x68 '8', 0x69 '9', 0x6A '4', 0x6B '5', 0x6C '6', 0x6D '1', 0x6E '2', 0x6F '3', 0x70 '0', and `ziffernblock` = 1.
3. s 0x72 (Enter on the keypad) gives 13. s 0x62 (Help) gives '?'. s 0x61 (Undo) gives 27.
4. s 0x3F (F5) gives 0x15 (quick save), s 0x43 (F9) gives 0x19 (quick load). Every other function key, s 0x3B to 0x44 and with Shift 0x54 to 0x5D: nothing (return 0).
5. `a` is 0: nothing.
6. `a` from 1 to 31 (a control code):
   - Control held (`shift & 4`): a 0x13 (Control-S) gives 0x15, 0x0F (Control-O) gives 0x19, 0x14 (Control-T) gives 0x14, 0x11 (Control-Q) gives `ende` = 1 with `ch` 0, 0x06 (Control-F) gives 0x06 only if Alternate is held too (`shift & 8`). Every other: nothing.
   - Control not held: 8 (Backspace), 9 (Tab), 13 (Return) and 27 (Esc) give themselves. Every other: nothing.
7. `a` from 32 to 127: `ch` = a.
8. `a` from 128 to 255 (Atari characters such as umlauts): `ch` = (char)a and `cp` = `AtariCodepoint((unsigned char)a)` (Charset.h).

If the key gives something (`ch` not 0, or `ende`): return 1, and `umschalt` = 1 if a Shift key is held (`shift & 3`), also for arrows and keypad. `cp` is 0 except in rule 8, `pfeil` only in rule 1, `ziffernblock` only in rule 2.
If the key gives nothing: return 0 and every field of `*t` 0.

### Speed on the TT
At most 0.1 ms per call. A `switch` on the scancode is fine.

Plain C (gnu99, gcc 4.6 for the Atari), no assembler; the same file runs on the PC with AddressSanitizer.

### What the check does (`make pruefe A=tastatur`, about 20 seconds)
Every scancode 0 to 127 with every ASCII code and every shift state, compared with the rules above; it prints the first difference with what is and what should be. Then the speed in the emulator.

Start now: write the function, run `make pruefe A=tastatur`, then fix what it shows.
