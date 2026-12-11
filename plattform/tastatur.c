/* Tasten des Atari für die Engine (siehe eingabe.h und aufgaben/tastatur.md). */
#include <string.h>
#include "compat.h"
#include "Charset.h"
#include "eingabe.h"

int TasteUebersetzen(unsigned long bios, unsigned shift, TasteTyp *t)
{
	unsigned s = (unsigned)(bios >> 16) & 0xFF, a = (unsigned)bios & 0xFF;
	static const char kp[10] = { '7', '8', '9', '4', '5', '6', '1', '2', '3', '0' };      /* Scancodes 0x67 bis 0x70 */

	memset(t, 0, sizeof *t);
	if (s == 0x48) { t->ch = '8'; t->pfeil = 1; }                                          /* Pfeil hoch */
	else if (s == 0x50) { t->ch = '2'; t->pfeil = 1; }                                     /* Pfeil runter */
	else if (s == 0x4B) { t->ch = '4'; t->pfeil = 1; }                                     /* Pfeil links */
	else if (s == 0x4D) { t->ch = '6'; t->pfeil = 1; }                                     /* Pfeil rechts */
	else if (s >= 0x67 && s <= 0x70) { t->ch = kp[s - 0x67]; t->ziffernblock = 1; }       /* Ziffernblock */
	else if (s == 0x72) t->ch = 13;                                                        /* Enter (Ziffernblock) */
	else if (s == 0x62) t->ch = '?';                                                       /* Help */
	else if (s == 0x61) t->ch = 27;                                                        /* Undo */
	else if (s == 0x3F) t->ch = 0x15;                                                      /* F5: Schnell-Speichern */
	else if (s == 0x43) t->ch = 0x19;                                                      /* F9: Schnell-Laden */
	else if ((s >= 0x3B && s <= 0x44) || (s >= 0x54 && s <= 0x5D)) { }                     /* andere F-Tasten: nichts */
	else if (a) {
		if (a < 32) {
			if (shift & 4) {                                                                /* Control gehalten */
				if (a == 0x13) t->ch = 0x15;                                               /* Control-S */
				else if (a == 0x0F) t->ch = 0x19;                                          /* Control-O */
				else if (a == 0x14) t->ch = 0x14;                                          /* Control-T */
				else if (a == 0x11) t->ende = 1;                                           /* Control-Q: Ende */
				else if (a == 0x06 && (shift & 8)) t->ch = 0x06;                           /* Control-F mit Alternate */
			} else if (a == 8 || a == 9 || a == 13 || a == 27) t->ch = (char)a;            /* Backspace, Tab, Return, Esc */
		} else if (a < 128) t->ch = (char)a;
		else { t->ch = (char)a; t->cp = AtariCodepoint((unsigned char)a); }                /* Atari-Zeichen wie Umlaute */
	}

	if (!t->ch && !t->ende) return 0;
	t->umschalt = (shift & 3) != 0;
	return 1;
}
