/* Prüfung von plattform/tastatur.c gegen die Regeln aus aufgaben/tastatur.md, Fall für Fall. */
#define TEIL_EIGEN
#include "teil_test.h"
#include "eingabe.h"

static int SollTaste(unsigned long bios, unsigned shift, TasteTyp *t)
{
	unsigned s = (unsigned)(bios >> 16) & 0xFF, a = (unsigned)bios & 0xFF;
	static const char kp[10] = { '7', '8', '9', '4', '5', '6', '1', '2', '3', '0' };      /* Scancodes 0x67 bis 0x70 */
	memset(t, 0, sizeof *t);
	if (s == 0x48) t->ch = '8'; else if (s == 0x50) t->ch = '2'; else if (s == 0x4B) t->ch = '4'; else if (s == 0x4D) t->ch = '6';
	if (t->ch) t->pfeil = 1;
	else if (s >= 0x67 && s <= 0x70) { t->ch = kp[s - 0x67]; t->ziffernblock = 1; }
	else if (s == 0x72) t->ch = 13;
	else if (s == 0x62) t->ch = '?';
	else if (s == 0x61) t->ch = 27;
	else if (s == 0x3F) t->ch = 0x15;
	else if (s == 0x43) t->ch = 0x19;
	else if ((s >= 0x3B && s <= 0x44) || (s >= 0x54 && s <= 0x5D)) t->ch = 0;
	else if (a == 0) t->ch = 0;
	else if (a < 32) {
		if (shift & 4) {
			if (a == 0x13) t->ch = 0x15; else if (a == 0x0F) t->ch = 0x19; else if (a == 0x14) t->ch = 0x14; else if (a == 0x11) t->ende = 1; else if (a == 0x06 && (shift & 8)) t->ch = 0x06;
		} else if (a == 8 || a == 9 || a == 13 || a == 27) t->ch = (char)a;
	} else if (a < 128) t->ch = (char)a;
	else { t->ch = (char)a; t->cp = AtariCodepoint((unsigned char)a); }
	if (!t->ch && !t->ende) { memset(t, 0, sizeof *t); return 0; }
	t->umschalt = (shift & 3) != 0;
	return 1;
}
static const char *TastenName(unsigned s)
{
	switch (s) { case 0x48: return "Pfeil hoch"; case 0x50: return "Pfeil runter"; case 0x4B: return "Pfeil links"; case 0x4D: return "Pfeil rechts"; case 0x72: return "Enter (Ziffernblock)"; case 0x62: return "Help"; case 0x61: return "Undo"; case 0x3F: return "F5"; case 0x43: return "F9"; }
	if (s >= 0x67 && s <= 0x70) return "Ziffernblock"; if (s >= 0x3B && s <= 0x44) return "F-Taste"; if (s >= 0x54 && s <= 0x5D) return "F-Taste mit Umschalt"; return "";
}
static int Fall(unsigned long bios, unsigned shift)
{
	TasteTyp ist, soll; int ri, rs;
	memset(&ist, 0x5A, sizeof ist); ri = TasteUebersetzen(bios, shift, &ist); rs = SollTaste(bios, shift, &soll);
	if (ri == rs && ist.ch == soll.ch && ist.cp == soll.cp && ist.pfeil == soll.pfeil && ist.umschalt == soll.umschalt && ist.ziffernblock == soll.ziffernblock && ist.ende == soll.ende) return 0;
	printf("DIFF TasteUebersetzen(0x%08lx, 0x%02x): Scancode 0x%02lx %s, ASCII %lu, Umschalt %u Control %u Alternate %u\n", bios, shift, (bios >> 16) & 0xFF, TastenName((unsigned)(bios >> 16) & 0xFF), bios & 0xFF, shift & 3, (shift >> 2) & 1, (shift >> 3) & 1);
	printf("  ist:  %d, ch=%d cp=%u pfeil=%d umschalt=%d ziffernblock=%d ende=%d\n", ri, ist.ch, ist.cp, ist.pfeil, ist.umschalt, ist.ziffernblock, ist.ende);
	printf("  soll: %d, ch=%d cp=%u pfeil=%d umschalt=%d ziffernblock=%d ende=%d\n", rs, soll.ch, soll.cp, soll.pfeil, soll.umschalt, soll.ziffernblock, soll.ende);
	return 1;
}
static int Test(int faelle)
{
	int nr = 0; unsigned s, a, sh;
	for (s = 0; s < 0x80; s++) for (a = 0; a < 256; a += (faelle < 1000 ? 17 : 1)) for (sh = 0; sh < 32; sh += (faelle < 1000 ? 7 : 1), nr++) if (Fall((unsigned long)s << 16 | a | (unsigned long)Z(256) << 24, sh)) goto aus;
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr); return 0;
aus: printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); return 1;
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	static const unsigned long k[8] = { 0x480000, 0x1E0061, 0x6D0031, 0x1C000D, 0x1A0081, 0x3F0000, 0x1F0013, 0x390020 }; TasteTyp t; long s = 0;
	MESSEN(f, "taste", 20000, (s += TasteUebersetzen(k[i_ & 7], (unsigned)i_ & 15, &t)))
	if (s < 0) fprintf(f, "x");
}
#endif
