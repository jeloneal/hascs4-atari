/* Prüfung von plattform/rahmen.c */
#define TEIL_NAME "Rahmen"
#define TEIL_ZEICHNEN RahmenZeichnen
#define TEIL_VERGESSEN RahmenVergessen
#include "teil_test.h"
extern unsigned (*KnopfFrage)(void); static unsigned Knoepfe; static unsigned TestKnoepfe(void) { return Knoepfe; }

static const char *const Zeichen[] = { "a", "b", "Z", "M", "q", "X", " ", " ", "_", "-", "7", "'", "\xc3\xa4", "\xc3\x96", "\xc3\xbc", "\xc3\x84", "\xc3\xb6", "\xc3\x9c", "\xc3\x9f", "\xc3\xa9" };
static void Wort(char *z, unsigned max) { unsigned n = Z(6) ? Z(13) : Z(max + 1); *z = 0; while (n--) strcat(z, Z(3) ? Zeichen[Z(6)] : Zeichen[Z(sizeof Zeichen / sizeof *Zeichen)]); }
static int Buchstabe(const char *s, unsigned stelle)
{
	while (*s) { size_t l; unsigned c = Utf8Codepoint(s, &l); if (!stelle--) { if (c < 128 && c >= 'a' && c <= 'z') c -= 32; return c >= 'A' && c <= 'Z' ? (int)(80 + c - 'A') : c == 0xC4 || c == 0xE4 ? 106 : c == 0xD6 || c == 0xF6 ? 107 : c == 0xDC || c == 0xFC ? 108 : c == '_' ? 1 : 0; } s += l; }
	return -1;
}
static const uint16_t *NameBild(const char *s, unsigned tx, unsigned mitte, unsigned links, unsigned breite)
{
	unsigned n = (unsigned)Utf8Length(s), a; int b;
	if (n > breite) n = breite;
	a = mitte - n / 2; if (a < links) a = links;
	if (tx < a || tx >= a + n) return SystemSprite[9];
	b = Buchstabe(s, tx - a); return SystemSprite[b < 0 ? 9 : b];
}
static const uint16_t *TeilBild(unsigned x, unsigned y)
{
	if (y == 0 && x >= 1 && x <= 23) return NameBild(LevelName, x, 12, 1, 23);
	if (y == 0 && x >= 25 && x <= 38) return NameBild(AnzeigeTitel ? "" : Spieler.Name, x, 32, 25, 14);
	if (y == 0 || y == 24 || x == 0 || x == 24 || x == 39 || (x > 24 && (y == 12 || y == 15))) return SystemSprite[9];
	if (x >= 25 && x <= 38 && (y == 13 || y == 14)) {
		static uint16_t matt[8][16]; static unsigned n; const uint16_t *b = GegenSprite[128 + (x - 25) / 2 * 4 + (x - 25) % 2 + (y - 13) * 2]; unsigned j;
		if (Knoepfe >> (x - 25) / 2 & 1) return b;
		n = (n + 1) % 8; for (j = 0; j < 16; j++) matt[n][j] = (uint16_t)(b[j] | (j & 1 ? 0x5555 : 0xAAAA));      /* geht gerade nicht: gerastert */
		return matt[n];
	}
	return NULL;
}
static void TeilAendern(int nr)
{
	KnopfFrage = TestKnoepfe; if (Z(5) == 0) Knoepfe = Z(128);
	if (nr % 50 == 0 || Z(4) == 0) Wort(LevelName, 20);
	if (nr % 50 == 0 || Z(4) == 0) Wort(Spieler.Name, 20);
	if (Z(15) == 0) AnzeigeTitel = !AnzeigeTitel;
}
static void TeilText(char *p) { sprintf(p, "LevelName='%s' Spieler.Name='%s' AnzeigeTitel=%d", LevelName, Spieler.Name, AnzeigeTitel); }
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	strcpy(LevelName, "Allein in Eritra"); strcpy(Spieler.Name, "Lew"); AnzeigeTitel = 0; RahmenZeichnen(&T, 1, NULL);
	MESSEN(f, "alles", 100, RahmenZeichnen(&T, 1, NULL))
	MESSEN(f, "nichts", 3000, RahmenZeichnen(&T, 0, NULL))
	MESSEN(f, "name", 300, (strcpy(LevelName, i_ & 1 ? "Hoehle" : "Allein in Eritra"), RahmenZeichnen(&T, 0, NULL)))
}
#endif
