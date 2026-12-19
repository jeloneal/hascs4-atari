/* Marken über dem Spielfeld, solange das Spiel nach einem Feld fragt: ein Rahmen um das Feld unter der Maus ("Wo suchst du?", patches/28) und der Zielmodus der
   Engine (ZielBild, Global.h): Eckwinkel um das gewählte Feld und Nummern an den Zielen. HASCS IV zeichnet beides in SceneRender.c (MausKachelZeichnen, ZielZeichnen).
   Wie der Mauszeiger gehören sie nicht zum Bild: was darunter stand, wird aufgehoben und vor jedem Zeichnen zurückgeschrieben. Sie liegen unter dem Zeiger. */
#include <string.h>
#include <arpa/inet.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "anzeige.h"
#include "farbe.h"
#include "farbe_anzeige.h"

int FeldFrage, FeldNah;      /* FeldFrage 1: ein Feld des Spielfelds ist gefragt, 2: nur eins neben dem Helden oder sein eigenes */
#define MarkenMax (ZielMarkenMax + 2)
static struct { unsigned char *p; uint16_t alt[16 * 8]; } Marke[MarkenMax]; static int Zahl; static unsigned Zeile, Ebenen;
static int MausX = -1, MausY = -1;      /* Schirmkachel des Rahmens, -1: keiner */

/* Ziffern 1 bis 9, fünf Punkte breit, sieben hoch */
static const unsigned char Ziffer[9][7] = {
	{ 4, 12, 4, 4, 4, 4, 14 }, { 14, 17, 1, 2, 4, 8, 31 }, { 31, 2, 4, 2, 1, 17, 14 }, { 2, 6, 10, 18, 31, 2, 2 }, { 31, 16, 30, 1, 1, 17, 14 },
	{ 6, 8, 16, 30, 17, 17, 14 }, { 31, 1, 2, 4, 8, 8, 8 }, { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15, 1, 2, 12 } };

static int Sichtbar(int tx, int ty)      /* auf dem Spielfeld und unter keinem Fenster */
{
	const LeinwandTyp *l = FensterLeinwand();
	if (tx < 1 || tx > 23 || ty < 1 || ty > 23) return 0;
	return !(l && tx >= (int)l->ox && tx < (int)(l->ox + l->b) && ty >= (int)l->oy && ty < (int)(l->oy + l->h));
}
/* schwarz, weiss: je Punktzeile die Punkte, die so werden. Schwarz ist in allen Farbmodi Farbe 1, Weiß Farbe 0. */
static void Setzen(int tx, int ty, const uint16_t *schwarz, const uint16_t *weiss)
{
	unsigned char *p; uint16_t *a; unsigned j, e;
	if (Zahl == MarkenMax || !Sichtbar(tx, ty)) return;
	if (FarbeAktiv()) { const FarbZiel *z = FarbeZiel(); Zeile = z->zeile; Ebenen = (unsigned)z->ebenen; p = z->basis; }
	else { const AnzeigeZiel *z = AnzeigeBild(); Zeile = z->zeile; Ebenen = 1; p = z->basis; }
	p += (unsigned)ty * 16 * Zeile + (unsigned)tx * 2 * Ebenen;
	Marke[Zahl].p = p; a = Marke[Zahl++].alt;
	for (j = 0; j < 16; j++, p += Zeile) {
		uint16_t *q = (uint16_t *)p, weg = htons((uint16_t)~(schwarz[j] | weiss[j]));
		for (e = 0; e < Ebenen; e++) { *a++ = q[e]; q[e] &= weg; }
		q[0] |= htons(schwarz[j]);
	}
}
void AuswahlWeg(void)
{
	while (Zahl) {      /* rückwärts: Marken können auf demselben Feld liegen */
		unsigned char *p = Marke[--Zahl].p; const uint16_t *a = Marke[Zahl].alt; unsigned j, e;
		for (j = 0; j < 16; j++, p += Zeile) for (e = 0; e < Ebenen; e++) ((uint16_t *)p)[e] = *a++;
	}
	MausX = MausY = -1;
}
static void MausFeld(int x, int y, int *tx, int *ty)
{
	*tx = x / 16; *ty = y / 16;
	if ((!FeldFrage && !ZielBild.aktiv) || !Sichtbar(*tx, *ty)
	 || (FeldFrage == 2 && (*tx < 11 || *tx > 13 || *ty < 11 || *ty > 13))) *tx = *ty = -1;
}
int AuswahlAnders(int x, int y) { int tx, ty; MausFeld(x, y, &tx, &ty); return tx != MausX || ty != MausY; }
void AuswahlZeigen(int x, int y)
{
	uint16_t s[16], w[16]; unsigned i, j; int tx, ty;
	AuswahlWeg();
	if (ZielBild.aktiv) {
		for (i = 0; i < ZielBild.n; i++) {      /* Nummer weiß auf schwarzem Schild, oben links */
			memset(s, 0, sizeof s); memset(w, 0, sizeof w);
			for (j = 0; j < 9; j++) { w[j] = j >= 1 && j <= 7 ? (uint16_t)(Ziffer[i][j - 1] << 10) : 0; s[j] = 0xFE00 & (uint16_t)~w[j]; }
			Setzen(ZielBild.vx[i] + 1, ZielBild.vy[i] + 1, s, w);
		}
		for (j = 0; j < 16; j++) {              /* Eckwinkel, außen weiß, innen schwarz: auf jedem Boden zu sehen */
			unsigned k = j < 8 ? j : 15 - j;
			w[j] = k == 0 ? 0xFC3F : k < 6 ? 0x8001 : 0; s[j] = k == 1 ? 0x7C3E : k > 1 && k < 6 ? 0x4002 : 0;
		}
		Setzen(ZielBild.kx + 1, ZielBild.ky + 1, s, w);
	}
	MausFeld(x, y, &tx, &ty); MausX = tx; MausY = ty;
	if (tx < 0) return;
	for (j = 0; j < 16; j++) {                      /* außen schwarz, innen weiß: auf jedem Boden und auch schwarzweiß zu sehen */
		if (j == 0 || j == 15) { s[j] = 0xFFFF; w[j] = 0; }
		else { s[j] = 0x8001; w[j] = j == 1 || j == 14 ? 0x7FFE : 0x4002; }
	}
	Setzen(tx, ty, s, w);
}
