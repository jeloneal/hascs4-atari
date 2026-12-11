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
