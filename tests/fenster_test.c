/* Prüfung von plattform/fenster.c mit echten Fensterleinwänden der Engine. Das Makefile leitet die vier ...Vergessen auf die Fassungen hier um; sie schreiben nur mit. */
#include <arpa/inet.h>
#define TEIL_EIGEN
#include "teil_test.h"

static const char *const TeilName[4] = { "Welt", "Rahmen", "Werte", "Meldungen" };
static unsigned char Verg[4][40][25]; static int Rufe;
static void Notiere(int t, const KachelRechteck *r) { unsigned x, y; Rufe++; for (x = 0; x < 40; x++) for (y = 0; y < 25; y++) if (In(r, x, y)) Verg[t][x][y] = 1; }
void WeltVergessen(const KachelRechteck *r) { Notiere(0, r); }
void RahmenVergessen(const KachelRechteck *r) { Notiere(1, r); }
void WerteVergessen(const KachelRechteck *r) { Notiere(2, r); }
void MeldungenVergessen(const KachelRechteck *r) { Notiere(3, r); }

static uint16_t Muster[8][16]; static char Tat[300];
static void Kachel(const LeinwandTyp *l, unsigned x, unsigned y, const uint16_t *b) { unsigned j; for (j = 0; j < 16; j++) l->pix[(y * 16 + j) * l->b + x] = htons(b[j]); }
static void Fuellen(void) { const LeinwandTyp *l = FensterLeinwand(); unsigned x, y; for (x = 0; x < l->b; x++) for (y = 0; y < l->h; y++) Kachel(l, x, y, Muster[Z(8)]); }
static void Oeffnen(const KachelRechteck *r) { FensterLeinwandOeffnen(r->x1, r->y1, r->x2, r->y2); }
static void Lage(KachelRechteck *r) { const LeinwandTyp *l = FensterLeinwand(); r->x1 = l->ox; r->y1 = l->oy; r->x2 = l->ox + l->b - 1; r->y2 = l->oy + l->h - 1; }
static void Marke(void) { KachelRechteck r; unsigned a; Lage(&r); a = r.x1 + Z(r.x2 - r.x1 + 1); FensterMarkieren(a, r.y1 + Z(r.y2 - r.y1 + 1), a + Z(r.x2 - a + 1)); }
static void Aendern(void)
{
	const LeinwandTyp *l = FensterLeinwand(); KachelRechteck r; unsigned k = Z(12), n; uint16_t *alt;
	if (!l) { if (k < 5) { strcat(Tat, " nichts"); return; } k = 0; }
	if (k == 0) { Rechteck(&r); Oeffnen(&r); Fuellen(); if (Z(3) == 0) Marke(); strcat(Tat, " neues Fenster;"); }
	else if (k == 1) { FensterLeinwandSchliessen(); strcat(Tat, " Fenster geschlossen;"); }
	else if (k == 2) { strcat(Tat, " Fenster geschlossen und mit gleichem Inhalt wieder geoeffnet, vielleicht verschoben;");      /* auch die Adresse kann gleich bleiben */
		n = l->b * l->h * 32; alt = malloc(n); memcpy(alt, l->pix, n); Lage(&r);
		if (Z(2) && r.x2 < 39) { r.x1++; r.x2++; } if (Z(2) && r.y1 > 0) { r.y1--; r.y2--; }
		Oeffnen(&r); memcpy(l->pix, alt, n); free(alt); }
	else if (k == 3) { strcat(Tat, " Fenster an gleicher Ecke groesser oder kleiner;"); Lage(&r); r.x2 = r.x1 + Z(40 - r.x1); r.y2 = r.y1 + Z(25 - r.y1); Oeffnen(&r); Fuellen(); }
	else if (k < 7) { strcat(Tat, " einzelne Punkte im Fenster;"); for (n = 1 + Z(6); n; n--) ((unsigned char *)l->pix)[Z(l->b * l->h * 32)] ^= (unsigned char)(1 << Z(8)); }
	else if (k == 7) { strcat(Tat, " einige Kacheln im Fenster;"); for (n = 1 + Z(20); n; n--) Kachel(l, Z(l->b), Z(l->h), Muster[Z(8)]); }
	else if (k == 8) { strcat(Tat, " Markierung gesetzt;"); Marke(); }
	else if (k == 9) { strcat(Tat, " Markierung weg;"); FensterMarkeWeg(); }
	else strcat(Tat, " nichts;");
}
static int Test(int faelle)
{
	static uint16_t Soll1[16]; KachelRechteck alt = { 1, 1, 0, 0 }, neu = { 1, 1, 0, 0 }, r; int nr, t, hatte = 0; unsigned x, y, j, k; unsigned long i;
	for (nr = 0; nr < faelle; nr++) {
		int frisch = nr % 50 == 0, alles = frisch || Z(25) == 0, offen, rc; const LeinwandTyp *l;
		if (frisch) { Zielwechsel(); for (k = 0; k < 8; k++) for (j = 0; j < 16; j++) Muster[k][j] = (uint16_t)(Z(256) << 8 | Z(256)); }
		Tat[0] = 0; Aendern(); if (Z(4) == 0) Aendern();
		l = FensterLeinwand(); offen = l != NULL; if (offen) Lage(&neu);
		for (k = 0; k < 200; k++) T.basis[(unsigned long)Z(ZEILEN) * T.zeile + Z(T.zeile)] ^= 0x5A;
		memcpy(Soll, Roh, Gr); memset(Verg, 0, sizeof Verg); memset(&r, 0xEE, sizeof r);
#define KOPF { printf("DIFF Fall %d (alles=%d, zeile=%u). Seit dem letzten Bild:%s\n", nr, alles, T.zeile, Tat); \
	if (hatte) printf("  letztes Bild: Fenster (%u,%u)-(%u,%u)\n", alt.x1, alt.y1, alt.x2, alt.y2); else printf("  letztes Bild: kein Fenster\n"); \
	if (offen) printf("  jetzt: Fenster (%u,%u)-(%u,%u), b=%u h=%u, marke=%d (%u bis %u, Zeile %u)\n", neu.x1, neu.y1, neu.x2, neu.y2, l->b, l->h, l->marke, l->markeX1, l->markeX2, l->markeY); else printf("  jetzt: kein Fenster\n"); }
		rc = FensterBereich(&r);
		if ((rc != 0) != offen) { KOPF printf("  FensterBereich liefert %d\n", rc); goto ende; }
		if (offen && memcmp(&r, &neu, sizeof r)) { KOPF printf("  FensterBereich setzt (%u,%u)-(%u,%u)\n", r.x1, r.y1, r.x2, r.y2); goto ende; }
		if (memcmp(Roh, Soll, Gr)) { KOPF printf("  FensterBereich darf nicht zeichnen\n"); goto ende; }
		for (t = 0; t < 4; t++) for (x = 0; x < 40; x++) for (y = 0; y < 25; y++) {
			int war = hatte && In(&alt, x, y), ist = offen && In(&neu, x, y);
			if (war && !ist && !Verg[t][x][y]) { KOPF printf("  Kachel %u,%u lag unter dem alten Fenster und ist jetzt frei: %sVergessen fehlt in FensterBereich\n", x, y, TeilName[t]); goto ende; }
			if (!war && Verg[t][x][y]) { KOPF printf("  Kachel %u,%u lag nicht unter dem alten Fenster: %sVergessen ist dort falsch (wird unnoetig neu gezeichnet)\n", x, y, TeilName[t]); goto ende; }
		}
		Rufe = 0;
		for (x = 0; x < 40; x++) for (y = 0; y < 25; y++) {
			War[x][y] = 0;
			if (!offen || !In(&neu, x, y)) { Da[x][y] = 0; continue; }
			for (j = 0; j < 16; j++) Soll1[j] = ntohs(l->pix[((y - l->oy) * 16 + j) * l->b + x - l->ox]);
			if (l->marke && y - l->oy == l->markeY && x - l->ox >= l->markeX1 && x - l->ox <= l->markeX2) for (j = 0; j < 16; j++) Soll1[j] = (uint16_t)~Soll1[j];
			if (!alles && Da[x][y] && !memcmp(Steht[x][y], Soll1, 32)) continue;
			memcpy(Steht[x][y], Soll1, 32); Da[x][y] = War[x][y] = 1;
			for (j = 0; j < 16; j++) { unsigned char *p = Soll + RAND + (y * 16 + j) * T.zeile + x * 2; p[0] = (unsigned char)(Soll1[j] >> 8); p[1] = (unsigned char)Soll1[j]; }
		}
		FensterMalen(&T, alles);
		if (Rufe) { KOPF printf("  FensterMalen ruft ...Vergessen: zu spaet, die anderen Teile sind schon gezeichnet. Das gehoert in FensterBereich\n"); goto ende; }
		if (memcmp(Roh, Soll, Gr)) {
			KOPF for (i = 0; Roh[i] == Soll[i]; i++) ;
			if (i < RAND || i >= Gr - RAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
			else {
				unsigned long o = i - RAND, py = o / T.zeile, pb = o % T.zeile; x = (unsigned)(pb / 2); y = (unsigned)(py / 16); printf("  Punktzeile %lu, Byte %lu: ist %02x, soll %02x\n", py, pb, Roh[i], Soll[i]);
				if (x >= 40 || y >= 25) printf("  liegt rechts oder unterhalb des Bildes\n");
				else if (!offen || !In(&neu, x, y)) printf("  Schirmkachel %u,%u liegt nicht im Fenster und darf nicht angefasst werden\n", x, y);
				else printf("  Schirmkachel %u,%u, im Fenster Kachel %u,%u, %s\n", x, y, x - l->ox, y - l->oy, War[x][y] ? "musste gezeichnet werden" : "durfte nicht angefasst werden (unveraendert)");
			}
			goto ende;
		}
		hatte = offen; alt = neu;
	}
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr);
	return 0;
ende:
	printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1);
	return 1;
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	KachelRechteck r = { 6, 2, 33, 22 };      /* 28 x 21 Kacheln, etwa die Tastenhilfe */
	Oeffnen(&r); Fuellen(); FensterBereich(&r); FensterMalen(&T, 1);
	MESSEN(f, "alles", 40, (FensterBereich(&r), FensterMalen(&T, 1)))
	MESSEN(f, "nichts", 200, (FensterBereich(&r), FensterMalen(&T, 0)))
	MESSEN(f, "marke", 200, (FensterMarkieren(7, 4 + i_ % 16, 32), FensterBereich(&r), FensterMalen(&T, 0)))
}
#endif
