/* Vergleichsfassung für tests/farbe_anzeige_test.c: plattform/farbe_anzeige.c vom 09.12.2026 (Claude), unverändert bis auf diese Zeile und eine Berichtigung vom 18.12.2026:
   Auch ein durchsichtiges Bild, unter dem kein Farbboden lag (DurchDa), wird neu gezeichnet, wenn sich der Boden ändert. Vorher blieb der Held auf Dunkelgrau stehen. */
/* Das Schwarzweiß-Bild (anzeige.c) farbig auf den Schirm: Kachel für Kachel, nur was sich geändert hat. Wo ein Bild steht (Spielfeld, Rahmen, Symbole, Bildkacheln eines Fensters),
   kommt sein Farbbild aus FARBE.DAT (werkzeuge/farbe.py: HASCS IV ordnet Farbbilder über crc32 der 32 Bytes zu); Text und alles ohne Farbbild zweifarbig, schwarz auf weiß.
   Durchsichtige Bilder (Monster, Gegenstände) auf dem Spielfeld liegen über dem Farbbild ihres Bodens. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"
#include <stdint.h>
#include "Graphics.h"
#include "Global.h"
#include "anzeige.h"
#include "farbe.h"
#include "farbe_anzeige.h"
#include "Anzeige.h"
#include "third_party/miniz/miniz.h"

typedef struct { uint32_t hash; int durch; uint16_t *planar; uint16_t maske[16]; } FarbEintrag;      /* planar: 16 * ebenen Worte */
static FarbEintrag *Tab; static unsigned TabZahl; static uint16_t *TabPlanar;
static FarbZiel FZ; static int FarbeAn;
static unsigned char Pal16[16][3], Pal256[256][3]; static int Grau = 1;      /* Farbe unter durchsichtigen Bildern außerhalb von Spielfeld und Fenstern: die dem Dunkelgrau (60,60,60) nächste */
/* Was auf jeder Kachel steht: die 32 Bytes des Schwarzweiß-Bilds, die Art (0 fällig, 1 zweifarbig, 2 Farbbild) und bei durchsichtigen der Boden */
static unsigned char Bits[25][40][32], Art[25][40], DurchDa[25][40]; static const FarbEintrag *Boden[25][40];
#define MischPlatz 64
static struct { const FarbEintrag *oben, *unten; int grund; uint16_t planar[128]; unsigned long alter; } Misch[MischPlatz]; static unsigned long MischUhr;

int FarbeAktiv(void) { return FarbeAn; }
const FarbZiel *FarbeZiel(void) { return &FZ; }
void FarbeSchirm(const FarbZiel *z) { FZ = *z; FarbeAn = 1; memset(Art, 0, sizeof Art); }

static unsigned Be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static uint32_t Be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

void FarbeFreigeben(void) { free(Tab); free(TabPlanar); Tab = NULL; TabPlanar = NULL; TabZahl = 0; memset(Misch, 0, sizeof Misch); memset(Art, 0, sizeof Art); }

/* FARBE.DAT aus dem Ordner des Spiels; liefert die Palette für die eingestellte Ebenenzahl (16 oder 256 Farben, je drei Bytes) oder NULL */
const unsigned char *FarbeLaden(const char *ordner)
{
	char pfad[300]; FILE *f; long l; unsigned char *d, *e; unsigned i, n, eb = (unsigned)FZ.ebenen;
	FarbeFreigeben();
	if (!FarbeAn) return NULL;
	snprintf(pfad, sizeof pfad, "%sFARBE.DAT", ordner);
	if (!(f = fopen(pfad, "rb"))) return NULL;
	fseek(f, 0, SEEK_END); l = ftell(f); fseek(f, 0, SEEK_SET);
	d = malloc((size_t)l);
	if (!d || fread(d, 1, (size_t)l, f) != (size_t)l || l < 8 + 48 + 768 || memcmp(d, "HFRB", 4) || Be16(d + 4) != 1) { fclose(f); free(d); return NULL; }
	fclose(f);
	n = Be16(d + 6);
	if ((unsigned long)l < 8 + 48 + 768 + (unsigned long)n * 421) { free(d); return NULL; }
	memcpy(Pal16, d + 8, 48); memcpy(Pal256, d + 56, 768);
	Tab = malloc(n * sizeof *Tab); TabPlanar = malloc((size_t)n * 16 * eb * 2);
	if (!Tab || !TabPlanar) { free(d); FarbeFreigeben(); return NULL; }
	for (i = 0, e = d + 824; i < n; i++, e += 421) {
		unsigned char farben[256]; unsigned j;
		Tab[i].hash = Be32(e); Tab[i].durch = e[4]; Tab[i].planar = TabPlanar + (size_t)i * 16 * eb;
		if (eb == 8) memcpy(farben, e + 5, 256); else for (j = 0; j < 128; j++) { farben[2 * j] = e[261 + j] >> 4; farben[2 * j + 1] = e[261 + j] & 15; }
		PlanarAusFarben(farben, (int)eb, Tab[i].planar);
		for (j = 0; j < 16; j++) Tab[i].maske[j] = (uint16_t)Be16(e + 389 + 2 * j);
	}
	TabZahl = n; free(d);
	{ const unsigned char *pal = eb == 8 ? &Pal256[0][0] : &Pal16[0][0]; long best = -1; for (i = 0; i < (1u << eb); i++) { long dr = pal[3 * i] - 60, dg = pal[3 * i + 1] - 60, db = pal[3 * i + 2] - 60, d2 = dr * dr + dg * dg + db * db; if (best < 0 || d2 < best) { best = d2; Grau = (int)i; } } }
	return eb == 8 ? &Pal256[0][0] : &Pal16[0][0];
}

static const FarbEintrag *Suchen(uint32_t h)
{
	unsigned lo = 0, hi = TabZahl;
	if (h == 0x32ee875aUL) return NULL;      /* Ecke des Fensterrahmens, siehe farbe_anzeige.c */
	while (lo < hi) { unsigned m = (lo + hi) / 2; if (Tab[m].hash < h) lo = m + 1; else hi = m; }
	return lo < TabZahl && Tab[lo].hash == h ? &Tab[lo] : NULL;
}

/* Ein durchsichtiges Bild über seinem Boden, in den Ebenen gemischt: (oben & Maske) | (unten & ~Maske); gemerkt in einem kleinen Vorrat */
static const uint16_t *Gemischt(const FarbEintrag *oben, const FarbEintrag *unten, int grund)
{
	unsigned i, alt = 0, j, e, eb = (unsigned)FZ.ebenen;
	for (i = 0; i < MischPlatz; i++) {
		if (Misch[i].oben == oben && Misch[i].unten == unten && Misch[i].grund == grund) { Misch[i].alter = ++MischUhr; return Misch[i].planar; }
		if (Misch[i].alter < Misch[alt].alter) alt = i;
	}
	Misch[alt].oben = oben; Misch[alt].unten = unten; Misch[alt].grund = grund; Misch[alt].alter = ++MischUhr;
	for (j = 0; j < 16; j++) for (e = 0; e < eb; e++) {
		uint16_t m = oben->maske[j], o = oben->planar[j * eb + e], u = unten ? unten->planar[j * eb + e] : (uint16_t)(grund >> e & 1 ? 0xFFFF : 0);
		Misch[alt].planar[j * eb + e] = (uint16_t)((o & m) | (u & ~m));      /* ohne Boden: Farbe grund */
	}
	return Misch[alt].planar;
}

/* Ob auf Schirmkachel tx, ty ein Bild steht, außerhalb eines Fensters (Aufteilung wie rahmen.c und werte.c) */
static int BildOrt(unsigned tx, unsigned ty)
{
	if (ty == 0 || ty == 24 || tx == 0 || tx == 24 || tx == 39 || tx < 24) return 1;
	if (ty >= 12 && ty <= 15) return 1;
	if (AnzeigeTitel) return 0;
	if (ty == 4 || ty == 7) return 1;
	return ty >= 8 && ty <= 11 && (tx == 25 || tx == 27);
}

void FarbeZeichnen(const AnzeigeZiel *bild, int alles, int spielfeld)
{
	const LeinwandTyp *l = FensterLeinwand(); unsigned tx, ty, j, eb = (unsigned)FZ.ebenen;
	unsigned char k[32];
	if (!FarbeAn) return;
	if (alles) memset(Art, 0, sizeof Art);
	for (ty = 0; ty < 25; ty++) for (tx = 0; tx < 40; tx++) {
		const unsigned char *q = bild->basis + ty * 16 * bild->zeile + tx * 2; unsigned char *p = FZ.basis + ty * 16 * FZ.zeile + tx * 2 * eb;
		const FarbEintrag *e = NULL, *unten = NULL; int imFenster, bildOrt;
		for (j = 0; j < 16; j++) { k[2 * j] = q[j * bild->zeile]; k[2 * j + 1] = q[j * bild->zeile + 1]; }
		imFenster = l && tx >= l->ox && tx < l->ox + l->b && ty >= l->oy && ty < l->oy + l->h;
		bildOrt = imFenster ? l->kachel[(tx - l->ox) * l->h + ty - l->oy].bank >= 0 : spielfeld && BildOrt(tx, ty);
		if (Art[ty][tx] && !memcmp(Bits[ty][tx], k, 32) && (Art[ty][tx] == 2) == (bildOrt != 0)) {
			if (Art[ty][tx] != 2 || !DurchDa[ty][tx]) continue;
			/* durchsichtig auf dem Spielfeld: hat sich der Boden geändert? */
			if (spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich) {
				const uint16_t *g = FelderSprite[SichtBereich[tx - 1][ty - 1].Feld < MaxSprites ? SichtBereich[tx - 1][ty - 1].Feld : 0]; unsigned char gb[32];
				for (j = 0; j < 16; j++) { gb[2 * j] = (unsigned char)(g[j] >> 8); gb[2 * j + 1] = (unsigned char)g[j]; }
				{ const FarbEintrag *u = Suchen(mz_crc32(0, gb, 32)); if (u && u->durch) u = NULL; if (u == Boden[ty][tx]) continue; }
			} else continue;
		}
		memcpy(Bits[ty][tx], k, 32); Boden[ty][tx] = NULL; DurchDa[ty][tx] = 0;
		if (bildOrt && TabZahl) e = Suchen(mz_crc32(0, k, 32));
		if (!e) { ZweifarbigZeichnen(p, FZ.zeile, (int)eb, k, 1, 0); Art[ty][tx] = 1; continue; }
		Art[ty][tx] = 2;
		if (!e->durch) { PlanarZeichnen(p, FZ.zeile, (int)eb, e->planar); continue; }
		if (spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich) {
			const uint16_t *g = FelderSprite[SichtBereich[tx - 1][ty - 1].Feld < MaxSprites ? SichtBereich[tx - 1][ty - 1].Feld : 0]; unsigned char gb[32];
			for (j = 0; j < 16; j++) { gb[2 * j] = (unsigned char)(g[j] >> 8); gb[2 * j + 1] = (unsigned char)g[j]; }
			unten = Suchen(mz_crc32(0, gb, 32));
			if (unten && unten->durch) unten = NULL;
		}
		Boden[ty][tx] = unten; DurchDa[ty][tx] = spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23;
		PlanarZeichnen(p, FZ.zeile, (int)eb, Gemischt(e, unten, imFenster ? 0 : Grau));      /* ohne Boden: im Fenster auf weißem Papier, sonst auf Dunkelgrau */
	}
}
