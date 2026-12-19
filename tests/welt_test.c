/* Prüfung von plattform/welt.c: auf dem PC Zufallsfälle gegen eine langsame Vergleichsfassung, auf dem Atari wenige Fälle und die Zeit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "System.h"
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

#define ZEILEN 410
#define RAND 64                                       /* Bytes vor und hinter dem Bild, die niemand anfassen darf */
static unsigned char *Roh, *Soll; static unsigned long Gr; static AnzeigeZiel T;
static unsigned char Offen[23][23];                   /* muss noch gezeichnet werden */
static unsigned Steht[23][23];                        /* Nummer + 4096 * umgedreht, wie zuletzt gezeigt */

static unsigned Nummer(void) { unsigned a = Z(40); return a == 0 ? 1024 + Z(500) : a == 1 ? 160 + Z(96) : a == 2 ? 416 + Z(96) : a == 3 ? 672 + Z(352) : a < 15 ? Z(160) : a < 28 ? 256 + Z(160) : 512 + Z(160); }
static const uint16_t *Bild(unsigned n) { if (n >= ErinnertBild && n - ErinnertBild < MaxSprites) return FelderSprite[n - ErinnertBild];      /* Erinnertes (patches/25): das Bild des Feldes */
	SpriteType *b = n < 256 ? FelderSprite : n < 512 ? MonsterSprite : SystemSprite; unsigned i = n < 256 ? n : n < 512 ? n - 256 : n < 1024 ? n - 512 : 0; return b[i < MaxSprites ? i : 0]; }
static unsigned Jetzt(unsigned x, unsigned y) { return OldScreen[x][y] + (SichtUmgedrehtAm(x, y) ? 4096 : 0); }
/* Zwei verschiedene Nummern mit demselben (Ersatz-)Bild: ob das eine Aenderung ist, laesst der Auftrag offen, also kommt es nicht vor. */
static void Setze(unsigned x, unsigned y, unsigned n)
{
	unsigned st = Steht[x][y] == ~0u ? n : Steht[x][y] & 4095;
	if ((n != OldScreen[x][y] && Bild(n) == Bild(OldScreen[x][y])) || (n != st && Bild(n) == Bild(st))) return;
	OldScreen[x][y] = n;
}
static void SollKachel(unsigned x, unsigned y)
{
	const uint16_t *b = Bild(OldScreen[x][y]); int inv = SichtUmgedrehtAm(x, y), j;
	for (j = 0; j < 16; j++) { unsigned v = inv ? (unsigned)(~b[j] & 0xFFFF) : OldScreen[x][y] >= ErinnertBild ? b[j] | (j & 1 ? 0x5555u : 0xAAAAu) : b[j]; unsigned char *p = Soll + RAND + ((y + 1) * 16 + j) * T.zeile + (x + 1) * 2; p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; }
}
static int Vergleiche(int nr, const char *was, int alles, const KachelRechteck *f)
{
	unsigned long i;
	if (!memcmp(Roh, Soll, Gr)) return 0;
	for (i = 0; Roh[i] == Soll[i]; i++) ;
	printf("DIFF Fall %d, %s: WeltZeichnen(alles=%d, ", nr, was, alles); if (f) printf("frei=(%u,%u)-(%u,%u)", f->x1, f->y1, f->x2, f->y2); else printf("frei=NULL"); printf("), zeile=%u\n", T.zeile);
	if (i < RAND || i >= Gr - RAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
	else {
		unsigned long o = i - RAND, py = o / T.zeile, pb = o % T.zeile; long kx = (long)(pb / 2) - 1, ky = (long)(py / 16) - 1; printf("  Punktzeile %lu, Byte %lu: ist %02x, soll %02x\n", py, pb, Roh[i], Soll[i]);
		if (kx >= 0 && kx < 23 && ky >= 0 && ky < 23) printf("  Sichtkachel x=%ld y=%ld (Schirmkachel %ld,%ld): OldScreen=%u, umgedreht=%d, %s\n", kx, ky, kx + 1, ky + 1, OldScreen[kx][ky], SichtUmgedrehtAm((unsigned)kx, (unsigned)ky), Offen[kx][ky] == 2 ? "durfte nicht gezeichnet werden (unveraendert oder im freien Rechteck)" : "musste gezeichnet werden");
		else printf("  liegt ausserhalb des Spielfelds\n");
	}
	return 1;
}
static void BildFuellen(void) { int i, j; for (i = 0; i < MaxSprites; i++) for (j = 0; j < 16; j++) { FelderSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); MonsterSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); SystemSprite[i][j] = (uint16_t)(Z(256) << 8 | Z(256)); } }
static void Zielwechsel(void)
{
	static const unsigned zl[3] = { 80, 160, 96 }; unsigned long i;
	free(Roh); free(Soll); T.zeile = zl[Z(3)]; Gr = (unsigned long)T.zeile * ZEILEN + 2 * RAND; Roh = malloc(Gr); Soll = malloc(Gr);
	for (i = 0; i < Gr; i++) Roh[i] = (unsigned char)Z(256);
	T.basis = Roh + RAND;
}

static int Test(int faelle)
{
	int nr, fehler = 0; unsigned x, y, k;
	for (nr = 0; nr < faelle && !fehler; nr++) {
		int alles = nr % 50 == 0 || Z(25) == 0, mitFrei = Z(3) == 0; KachelRechteck f;
		if (nr % 50 == 0) { BildFuellen(); Zielwechsel(); }
		for (k = Z(4) ? Z(30) : 529; k; k--) { unsigned sx = Z(23), sy = Z(23); Setze(sx, sy, Nummer()); }
		for (k = Z(3) ? 0 : Z(6); k; k--) InvertSicht(Z(23), Z(23));
		if (nr % 50 == 0) for (x = 0; x < 23; x++) for (y = 0; y < 23; y++) OldScreen[x][y] = Nummer();
		f.x1 = Z(36); f.y1 = Z(22); f.x2 = f.x1 + Z(40 - f.x1); f.y2 = f.y1 + Z(25 - f.y1);
		if (Z(6) == 0 && nr % 50) {                      /* ein Fenster hat etwas verdeckt */
			KachelRechteck r; r.x1 = Z(36); r.y1 = Z(22); r.x2 = r.x1 + Z(40 - r.x1); r.y2 = r.y1 + Z(25 - r.y1); WeltVergessen(&r);
			for (x = 0; x < 23; x++) for (y = 0; y < 23; y++) if (x + 1 >= r.x1 && x + 1 <= r.x2 && y + 1 >= r.y1 && y + 1 <= r.y2) Steht[x][y] = ~0u;
		}
		for (k = 0; k < 40; k++) T.basis[(unsigned long)Z(ZEILEN) * T.zeile + Z(T.zeile)] ^= 0x5A;      /* Flecken: wer Unveraendertes neu zeichnet, wischt sie weg */
		memcpy(Soll, Roh, Gr);
		for (x = 0; x < 23; x++) for (y = 0; y < 23; y++) {
			int drin = mitFrei && x + 1 >= f.x1 && x + 1 <= f.x2 && y + 1 >= f.y1 && y + 1 <= f.y2;
			Offen[x][y] = 2;
			if (alles) Steht[x][y] = ~0u;
			if (Steht[x][y] != Jetzt(x, y) && !drin) { SollKachel(x, y); Steht[x][y] = Jetzt(x, y); Offen[x][y] = 1; }
		}
		WeltZeichnen(&T, alles, mitFrei ? &f : NULL);
		fehler = Vergleiche(nr, "Bild falsch", alles, mitFrei ? &f : NULL);
	}
	printf("Zufallsfaelle: %d geprueft, %d verschieden\n", nr, fehler);
	return fehler;
}

int main(int argc, char **argv)
{
	int fehler;
	__argc = argc; __argv = argv;
	InitWorkstation("Test");
	if (MaxSichtweite != 11) { printf("Sichtweite %u statt 11\n", MaxSichtweite); return 2; }
#ifdef __MINT__
	{
		FILE *f; long t; int i; unsigned x, y;
		freopen("TEST.TXT", "w", stdout);
		fehler = Test(120); fflush(stdout); f = fopen("ZEIT.TXT", "w");
		if (!fehler) {
			T.zeile = 80; for (x = 0; x < 23; x++) for (y = 0; y < 23; y++) { OldScreen[x][y] = Z(160); SichtKachelNeu(x, y); }
			t = Supexec(Hz); for (i = 0; i < 60; i++) WeltZeichnen(&T, 1, NULL); t = Supexec(Hz) - t; fprintf(f, "ZEIT alles: %ld us\n", t * 5000 / 60);
			t = Supexec(Hz); for (i = 0; i < 300; i++) WeltZeichnen(&T, 0, NULL); t = Supexec(Hz) - t; fprintf(f, "ZEIT nichts: %ld us\n", t * 5000 / 300);
			t = Supexec(Hz); for (i = 0; i < 60; i++) { for (x = 0; x < 23; x++) for (y = 0; y < 23; y++) OldScreen[x][y] = (x * 3 + y + i) % 160; WeltZeichnen(&T, 0, NULL); } t = Supexec(Hz) - t; fprintf(f, "ZEIT schritt: %ld us\n", t * 5000 / 60);
		}
		fclose(f); f = fopen("ENDE.TXT", "w"); fprintf(f, "Ergebnis %d\n", fehler); fclose(f);
	}
#else
	fehler = Test(argc > 1 ? atoi(argv[1]) : 20000);
#endif
	return fehler != 0;
}
