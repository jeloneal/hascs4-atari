/* Prüfgerüst für Teile der Anzeige, die aus ganzen Kacheln bestehen. Das Testprogramm liefert:
     TeilBild(tx, ty)  welches Bild auf Schirmkachel tx,ty gehört (16 Worte), NULL: gehört nicht zum Teil
     TeilAendern(nr)   Daten zufällig ändern
     TeilText(puffer)  Beschreibung der Daten für die Fehlermeldung
     TEIL_ZEICHNEN, TEIL_VERGESSEN, TEIL_NAME; mit TEIL_EIGEN stattdessen nur eine eigene Schleife Test()
   Geprüft wird Byte für Byte: richtige Bilder, nur Geändertes angefasst (Flecken auf allem anderen bleiben), Rechteck `frei`, alles, Vergessen, Zeilenlänge. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include <stdint.h>
#include "Charset.h"
#include "Graphics.h"
#include "Global.h"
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
static const uint16_t *TeilBild(unsigned tx, unsigned ty);
static void TeilAendern(int nr);
static void TeilText(char *p);

#define ZEILEN 410
#define RAND 64
static unsigned char *Roh, *Soll; static unsigned long Gr; static AnzeigeZiel T;
static uint16_t Steht[40][25][16]; static unsigned char Da[40][25], War[40][25];      /* zuletzt gezeigtes Bild; Da: steht wirklich dort; War: 1 musste, 0 durfte nicht gezeichnet werden */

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

#ifdef TEIL_EIGEN                /* das Testprogramm bringt seine eigene Schleife mit */
static int Test(int faelle);
#else
static int Test(int faelle)
{
	int nr, fehler = 0; unsigned x, y, j, k; unsigned long i; char text[700];
	for (nr = 0; nr < faelle && !fehler; nr++) {
		int neu = nr % 50 == 0, alles = neu || Z(25) == 0, mitFrei = Z(3) == 0; KachelRechteck f, r;
		if (neu) { BildFuellen(); Zielwechsel(); }
		TeilAendern(nr); Rechteck(&f);
		if (Z(6) == 0) { Rechteck(&r); TEIL_VERGESSEN(&r); for (x = 0; x < 40; x++) for (y = 0; y < 25; y++) if (In(&r, x, y)) Da[x][y] = 0; }
		for (k = 0; k < 60; k++) T.basis[(unsigned long)Z(ZEILEN) * T.zeile + Z(T.zeile)] ^= 0x5A;
		memcpy(Soll, Roh, Gr);
		for (x = 0; x < 40; x++) for (y = 0; y < 25; y++) {
			const uint16_t *b = TeilBild(x, y);
			War[x][y] = 0;
			if (alles) Da[x][y] = 0;
			if (!b || (mitFrei && In(&f, x, y)) || (Da[x][y] && !memcmp(Steht[x][y], b, 32))) continue;
			memcpy(Steht[x][y], b, 32); Da[x][y] = War[x][y] = 1;
			for (j = 0; j < 16; j++) { unsigned char *p = Soll + RAND + (y * 16 + j) * T.zeile + x * 2; p[0] = (unsigned char)(b[j] >> 8); p[1] = (unsigned char)b[j]; }
		}
		TEIL_ZEICHNEN(&T, alles, mitFrei ? &f : NULL);
		if (!memcmp(Roh, Soll, Gr)) continue;
		fehler = 1; for (i = 0; Roh[i] == Soll[i]; i++) ;
		printf("DIFF Fall %d: " TEIL_NAME "Zeichnen(alles=%d, ", nr, alles); if (mitFrei) printf("frei=(%u,%u)-(%u,%u)", f.x1, f.y1, f.x2, f.y2); else printf("frei=NULL");
		TeilText(text); printf("), zeile=%u\n  %s\n", T.zeile, text);
		if (i < RAND || i >= Gr - RAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
		else {
			unsigned long o = i - RAND, py = o / T.zeile, pb = o % T.zeile; x = (unsigned)(pb / 2); y = (unsigned)(py / 16); printf("  Punktzeile %lu, Byte %lu: ist %02x, soll %02x\n", py, pb, Roh[i], Soll[i]);
			if (x >= 40 || y >= 25) printf("  liegt rechts oder unterhalb des Bildes\n");
			else if (!TeilBild(x, y)) printf("  Schirmkachel %u,%u gehoert nicht zu diesem Teil und darf nicht angefasst werden\n", x, y);
			else { const uint16_t *b = TeilBild(x, y); printf("  Schirmkachel %u,%u, richtiges Bild: ", x, y); if (b >= SystemSprite[0] && b < SystemSprite[0] + 16 * MaxSprites) printf("SystemSprite[%d]", (int)(b - SystemSprite[0]) / 16); else if (b >= GegenSprite[0] && b < GegenSprite[0] + 16 * MaxSprites) printf("GegenSprite[%d]", (int)(b - GegenSprite[0]) / 16); printf(", %s\n", War[x][y] ? "musste gezeichnet werden" : "durfte nicht angefasst werden (unveraendert oder im freien Rechteck)"); }
		}
	}
	printf("Zufallsfaelle: %d geprueft, %d verschieden\n", nr, fehler);
	return fehler;
}
#endif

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
