/* Prüfgerüst für Teile der Anzeige, die aus Textzellen (8x16 Punkte, 80 Spalten, 25 Zeilen) und Kacheln (zwei Zellen) bestehen. Das Testprogramm liefert:
     TeilSoll()        trägt mit SollZeichen/SollKachel ein, was dort stehen muss; alles andere gehört nicht zum Teil
     TeilAendern(nr, alles)  Daten zufällig ändern
     TeilText(puffer)  Beschreibung der Daten für die Fehlermeldung
     TEIL_ZEICHNEN, TEIL_VERGESSEN, TEIL_NAME
   Geprüft wird Byte für Byte, je Zelle: richtiger Inhalt, nur Geändertes angefasst, Rechteck `frei`, alles, Vergessen, Zeilenlänge. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include <stdint.h>
#include "Charset.h"
#include "Graphics.h"
#include "Global.h"
#include "Output.h"
#include "System.h"
#include "Anzeige.h"
#include "plattform.h"
#include "anzeige.h"
#ifdef __MINT__
#include <mint/osbind.h>
static long Hz(void) { return *(volatile long *)0x4baL; }
#endif
int __argc; char **__argv;
void ProbeEnde(int ergebnis) { exit(ergebnis); }
static unsigned long S = 1;
static unsigned Z(unsigned n) { S = (S * 1103515245UL + 12345UL) & 0x7FFFFFFFUL; return (unsigned)((S >> 8) % n); }
static void TeilSoll(void);
static void TeilAendern(int nr, int alles);
static void TeilText(char *p);

#define ZEILEN 410
#define RAND 64
static unsigned char *Roh, *Soll; static unsigned long Gr; static AnzeigeZiel T;
static unsigned char Steht[80][25][16], Da[80][25], War[80][25];      /* zuletzt gezeigt; Da: steht wirklich dort; War: musste gezeichnet werden */
static unsigned char Zs[80][25][16], Gehoert[80][25]; static char Was[80][25][24];
static void SollZeichen(unsigned zx, unsigned zy, unsigned cp) { memcpy(Zs[zx][zy], GlyphFor(cp), 16); Gehoert[zx][zy] = 1; if (cp > 32 && cp < 127) sprintf(Was[zx][zy], "Zeichen '%c'", (int)cp); else sprintf(Was[zx][zy], "Zeichen U+%04X", cp); }
static void SollKachel(unsigned tx, unsigned ty, const uint16_t *b, const char *was) { int j; for (j = 0; j < 16; j++) { Zs[tx * 2][ty][j] = (unsigned char)(b[j] >> 8); Zs[tx * 2 + 1][ty][j] = (unsigned char)b[j]; } Gehoert[tx * 2][ty] = Gehoert[tx * 2 + 1][ty] = 1; snprintf(Was[tx * 2][ty], 24, "%s", was); snprintf(Was[tx * 2 + 1][ty], 24, "%s", was); }
/* Text ab Zelle zx, höchstens bis vor Zelle ende; liefert die Zahl der gesetzten Zeichen */
static unsigned SollText(unsigned zx, unsigned zy, const char *t, unsigned ende) { unsigned n = 0; while (*t && zx < ende) { size_t l; unsigned c = Utf8Codepoint(t, &l); SollZeichen(zx++, zy, c); t += l; n++; } return n; }

static void BildFuellen(void) { int i, j; for (i = 0; i < MaxSprites; i++) for (j = 0; j < 16; j++) { FelderSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); MonsterSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); SystemSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); GegenSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); } }
static void Zielwechsel(void)
{
	static const unsigned zl[3] = { 80, 160, 96 }; unsigned long i;
	free(Roh); free(Soll); T.zeile = zl[Z(3)]; Gr = (unsigned long)T.zeile * ZEILEN + 2 * RAND; Roh = malloc(Gr); Soll = malloc(Gr);
	for (i = 0; i < Gr; i++) Roh[i] = (unsigned char)Z(256);
	T.basis = Roh + RAND;
}
static int In(const KachelRechteck *r, unsigned x, unsigned y) { return x >= r->x1 && x <= r->x2 && y >= r->y1 && y <= r->y2; }
static void Rechteck(KachelRechteck *r) { r->x1 = Z(36); r->y1 = Z(22); r->x2 = r->x1 + Z(40 - r->x1); r->y2 = r->y1 + Z(25 - r->y1); }

static int Test(int faelle)
{
	int nr, fehler = 0; unsigned x, y, j, k; unsigned long i; char text[3000];
	for (nr = 0; nr < faelle && !fehler; nr++) {
		int neu = nr % 50 == 0, alles = neu || Z(25) == 0, mitFrei = Z(3) == 0; KachelRechteck f, r;
		if (neu) { BildFuellen(); Zielwechsel(); }
		TeilAendern(nr, alles); Rechteck(&f);
		if (Z(6) == 0) { Rechteck(&r); TEIL_VERGESSEN(&r); for (x = 0; x < 80; x++) for (y = 0; y < 25; y++) if (In(&r, x / 2, y)) Da[x][y] = 0; }
		for (k = 0; k < 60; k++) T.basis[(unsigned long)Z(ZEILEN) * T.zeile + Z(T.zeile)] ^= 0x5A;
		for (k = 0; k < 30; k++) T.basis[(unsigned long)(16 + Z(368)) * T.zeile + 50 + Z(28)] ^= 0x5A;
		memcpy(Soll, Roh, Gr); memset(Gehoert, 0, sizeof Gehoert); TeilSoll();
		for (x = 0; x < 80; x++) for (y = 0; y < 25; y++) {
			War[x][y] = 0;
			if (alles) Da[x][y] = 0;
			if (!Gehoert[x][y] || (mitFrei && In(&f, x / 2, y)) || (Da[x][y] && !memcmp(Steht[x][y], Zs[x][y], 16))) continue;
			memcpy(Steht[x][y], Zs[x][y], 16); Da[x][y] = War[x][y] = 1;
			for (j = 0; j < 16; j++) Soll[RAND + (y * 16 + j) * T.zeile + x] = Zs[x][y][j];
		}
		TEIL_ZEICHNEN(&T, alles, mitFrei ? &f : NULL);
		if (!memcmp(Roh, Soll, Gr)) continue;
		fehler = 1; for (i = 0; Roh[i] == Soll[i]; i++) ;
		printf("DIFF Fall %d: " TEIL_NAME "Zeichnen(alles=%d, ", nr, alles); if (mitFrei) printf("frei=(%u,%u)-(%u,%u)", f.x1, f.y1, f.x2, f.y2); else printf("frei=NULL");
		TeilText(text); printf("), zeile=%u\n%s\n", T.zeile, text);
		if (i < RAND || i >= Gr - RAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
		else {
			unsigned long o = i - RAND, py = o / T.zeile; x = (unsigned)(o % T.zeile); y = (unsigned)(py / 16); printf("  Punktzeile %lu, Byte %u: ist %02x, soll %02x\n", py, x, Roh[i], Soll[i]);
			if (x >= 80 || y >= 25) printf("  liegt rechts oder unterhalb des Bildes\n");
			else if (!Gehoert[x][y]) printf("  Textzelle %u,%u (Kachel %u) gehoert nicht zu diesem Teil und darf nicht angefasst werden\n", x, y, x / 2);
			else printf("  Textzelle %u,%u (Kachel %u, Spalte %d des Feldes), richtiger Inhalt: %s, %s\n", x, y, x / 2, (int)x - 50, Was[x][y], War[x][y] ? "musste gezeichnet werden" : "durfte nicht angefasst werden (unveraendert oder im freien Rechteck)");
		}
	}
	printf("Zufallsfaelle: %d geprueft, %d verschieden\n", nr, fehler);
	return fehler;
}

#ifdef __MINT__
static void Zeiten(FILE *f);
#define MESSEN(f, name, n, befehl) { long t_ = Supexec(Hz); int i_; for (i_ = 0; i_ < (n); i_++) { befehl; } t_ = Supexec(Hz) - t_; fprintf(f, "ZEIT " name ": %ld us\n", t_ * 5000 / (n)); }
#endif
int main(int argc, char **argv)
{
	int fehler;
	__argc = argc; __argv = argv;
	InitWorkstation("Test");
#ifdef __MINT__
	{ FILE *f; freopen("TEST.TXT", "w", stdout); fehler = Test(120); fflush(stdout); f = fopen("ZEIT.TXT", "w"); if (!fehler) { T.zeile = 80; Zeiten(f); } fclose(f); f = fopen("ENDE.TXT", "w"); fprintf(f, "Ergebnis %d\n", fehler); fclose(f); }
#else
	fehler = Test(argc > 1 ? atoi(argv[1]) : 20000);
#endif
	return fehler != 0;
}
