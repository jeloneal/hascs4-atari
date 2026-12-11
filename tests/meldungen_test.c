/* Prüfung von plattform/meldungen.c. Das Makefile leitet MeldungsZeile und MeldungsZeileMittig auf die Fassungen hier um. */
#define TEIL_NAME "Meldungen"
#define TEIL_ZEICHNEN MeldungenZeichnen
#define TEIL_VERGESSEN MeldungenVergessen
#include "zellen_test.h"

static const char *const Zeichen[] = { "a", "e", "n", "r", "s", "T", "K", "i", "o", " ", "-", "7", "!", "\xc3\xa4", "\xc3\xb6", "\xc3\xbc", "\xc3\x9c", "\xc3\x9f", "\xc3\xa9", "#" };
static void Wort(char *z, unsigned max) { unsigned n = Z(max + 1); *z = 0; while (n--) strcat(z, Z(4) ? Zeichen[Z(10)] : Zeichen[Z(19)]); }
static char Zeile[8][200]; static unsigned char Mitte[8];
void MeldungsZeile(unsigned line, char *buf, unsigned bufsize) { if (!bufsize) return; if (line >= 8) { buf[0] = 0; return; } strncpy(buf, Zeile[line], bufsize - 1); buf[bufsize - 1] = 0; }
int MeldungsZeileMittig(unsigned line) { return line < 8 && Mitte[line]; }
static void TeilSoll(void)
{
	unsigned y, x, n; const char *t;
	for (y = 0; y < 8; y++) {
		for (x = 50; x < 78; x++) SollZeichen(x, 16 + y, ' ');
		t = Zeile[y]; n = (unsigned)Utf8Length(t); while (n > 28) { size_t l; Utf8Codepoint(t, &l); t += l; n--; }
		SollText(50 + (Mitte[y] ? (28 - n) / 2 : 0), 16 + y, t, 78);
	}
}
static void Neu(unsigned y) { Wort(Zeile[y], Z(3) ? 28 : 12); Mitte[y] = Z(6) == 0; }
static void TeilAendern(int nr, int alles)
{
	unsigned k, y; (void)alles;
	if (nr % 50 == 0) for (y = 0; y < 8; y++) Neu(y);
	for (k = Z(3); k; k--) { memmove(Zeile[0], Zeile[1], 7 * sizeof Zeile[0]); memmove(Mitte, Mitte + 1, 7); Neu(7); }      /* eine neue Meldung, alles rutscht hoch */
	if (Z(5) == 0) { if (Utf8Length(Zeile[7]) > 40) Zeile[7][0] = 0; strcat(Zeile[7], Zeichen[Z(19)]); if (Z(2)) strcat(Zeile[7], "_"); }      /* eine Eingabe wird getippt */
	if (Z(40) == 0) for (y = 0; y < 8; y++) { Zeile[y][0] = 0; Mitte[y] = 0; }
	if (Z(10) == 0) Mitte[Z(8)] ^= 1;
}
static void TeilText(char *p) { unsigned y; for (y = 0; y < 8; y++) p += sprintf(p, "  Zeile %u%s: '%s'\n", y, Mitte[y] ? " (mittig)" : "", Zeile[y]); }
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	static const char *const m[4] = { "Du triffst den Ork mit 7", "Schadenspunkten. Du siegst!", "Du findest 12 Goldst\xc3\xbc" "cke.", "Die T\xc3\xbcr ist verschlossen." }; unsigned y;
	for (y = 0; y < 8; y++) { strcpy(Zeile[y], m[y & 3]); Mitte[y] = 0; }
	MeldungenZeichnen(&T, 1, NULL);
	MESSEN(f, "alles", 40, MeldungenZeichnen(&T, 1, NULL))
	MESSEN(f, "nichts", 1000, MeldungenZeichnen(&T, 0, NULL))
	MESSEN(f, "neu", 60, (memmove(Zeile[0], Zeile[1], 7 * sizeof Zeile[0]), strcpy(Zeile[7], m[i_ & 3]), MeldungenZeichnen(&T, 0, NULL)))
}
#endif
