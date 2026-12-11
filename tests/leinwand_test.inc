/* Prüfung der Kopierroutinen, ans Ende von Graphics.c angehängt (nur im Prüfprogramm): neu gegen alt, Byte für Byte. */
#ifdef __MINT__
#include <mint/osbind.h>
static long LtHz(void) { return *(volatile long *)0x4baL; }
#endif
static unsigned long LtS = 1;
static unsigned LtZ(unsigned n) { LtS = (LtS * 1103515245UL + 12345UL) & 0x7FFFFFFFUL; return (unsigned)((LtS >> 8) % n); }

typedef struct { uint16_t *pix; unsigned *text; unsigned char *um; TileInfo *k; unsigned long np, nt, nk; } LtBild;
static void LtGroesse(const LeinwandTyp *L, LtBild *b) { b->np = (unsigned long)L->b * L->h * KachelKante; b->nt = (unsigned long)LeinwandZellenX(L) * LeinwandZellenY(L); b->nk = (unsigned long)L->b * L->h; }
static void LtMerken(const LeinwandTyp *L, LtBild *b)
{
	LtGroesse(L, b);
	b->pix = malloc(b->np * sizeof *b->pix); b->text = malloc(b->nt * sizeof *b->text); b->um = malloc(b->nt); b->k = malloc(b->nk * sizeof *b->k);
	memcpy(b->pix, L->pix, b->np * sizeof *b->pix); memcpy(b->text, L->text, b->nt * sizeof *b->text); memcpy(b->um, L->umgedreht, b->nt); memcpy(b->k, L->kachel, b->nk * sizeof *b->k);
}
static void LtZurueck(LeinwandTyp *L, const LtBild *b) { memcpy(L->pix, b->pix, b->np * sizeof *b->pix); memcpy(L->text, b->text, b->nt * sizeof *b->text); memcpy(L->umgedreht, b->um, b->nt); memcpy(L->kachel, b->k, b->nk * sizeof *b->k); }
static void LtFrei(LtBild *b) { free(b->pix); free(b->text); free(b->um); free(b->k); }
static const char *LtGleich(const LeinwandTyp *L, const LtBild *b)
{
	if (memcmp(L->pix, b->pix, b->np * sizeof *b->pix)) return "Punkte (pix)";
	if (memcmp(L->text, b->text, b->nt * sizeof *b->text)) return "Textebene (text)";
	if (memcmp(L->umgedreht, b->um, b->nt)) return "Textebene (umgedreht)";
	if (memcmp(L->kachel, b->k, b->nk * sizeof *b->k)) return "Kacheln (kachel)";
	return NULL;
}
static void LtFuellen(LeinwandTyp *L)
{
	LtBild b; unsigned long i; LtGroesse(L, &b);
	for (i = 0; i < b.np; i++) L->pix[i] = (uint16_t)(LtZ(256) | LtZ(256) << 8);
	for (i = 0; i < b.nt; i++) { L->text[i] = LtZ(3) ? 32 + LtZ(90) : 0; L->umgedreht[i] = LtZ(2); }
	for (i = 0; i < b.nk; i++) { L->kachel[i].bank = (int)LtZ(5) - 1; L->kachel[i].index = (int)LtZ(160); }
}

/* Ein Fall: art 0 = Kopie in sich, 1 = Bild, 2 = ScrollUp. Liefert 0 bei Gleichheit. */
static int LtFall(int nr, int art, const unsigned char *bild, int pitch, int a, int b, int c, int d, int e, int f)
{
	LtBild f0, s0, f1, s1; unsigned x0 = NewXMin, x1 = NewXMax, y0 = NewYMin, y1 = NewYMax, r[4]; unsigned long leer = InsLeereGeschrieben, leerAlt; const char *was, *wo = "Fenster";
	if (FensterLwOffen) LtMerken(&FensterLw, &f0);
	LtMerken(&Schirm, &s0);
	if (art == 2) ScrollUpAlt(a, b, c, d); else LeinwandKopierenAlt(art ? bild : NULL, art ? pitch : 0, a, b, c, d, e, f);
	if (FensterLwOffen) LtMerken(&FensterLw, &f1);
	LtMerken(&Schirm, &s1); r[0] = NewXMin; r[1] = NewXMax; r[2] = NewYMin; r[3] = NewYMax; leerAlt = InsLeereGeschrieben - leer;
	if (FensterLwOffen) LtZurueck(&FensterLw, &f0);
	LtZurueck(&Schirm, &s0); NewXMin = x0; NewXMax = x1; NewYMin = y0; NewYMax = y1; InsLeereGeschrieben = leer;
	if (art == 2) ScrollUp(a, b, c, d); else LeinwandKopieren(art ? bild : NULL, art ? pitch : 0, a, b, c, d, e, f);
	was = FensterLwOffen ? LtGleich(&FensterLw, &f1) : NULL;
	if (!was) { wo = "Schirm"; was = LtGleich(&Schirm, &s1); }
	if (!was && (r[0] != NewXMin || r[1] != NewXMax || r[2] != NewYMin || r[3] != NewYMax)) { wo = "global"; was = "schmutziger Bereich (NewXMin ...)"; }
	if (!was && InsLeereGeschrieben - leer != leerAlt) { wo = "global"; was = "InsLeereGeschrieben (Aufruf von Ziel)"; }
	if (was) {
		printf("DIFF Fall %d: %s verschieden auf: %s\n  ", nr, was, wo);
		if (art == 2) printf("ScrollUp(x=%d, y=%d, w=%d, h=%d)", a, b, c, d); else printf("LeinwandKopieren(%s, pitch=%d, sx=%d, sy=%d, width=%d, height=%d, dx=%d, dy=%d)", art ? "bild" : "NULL", art ? pitch : 0, a, b, c, d, e, f);
		if (FensterLwOffen) printf(", Fenster offen: ox=%u oy=%u b=%u h=%u", FensterLw.ox, FensterLw.oy, FensterLw.b, FensterLw.h); else printf(", kein Fenster offen");
		printf(", AltschirmBeschreiben=%d\n", AltschirmBeschreiben);
	}
	if (FensterLwOffen) { LtFrei(&f0); LtFrei(&f1); }
	LtFrei(&s0); LtFrei(&s1);
	return was != NULL;
}

int LeinwandTest(int faelle)
{
	static unsigned char bild[80 * 400]; int i, fehler = 0; unsigned k;
	for (k = 0; k < sizeof bild; k++) bild[k] = (unsigned char)LtZ(256);
	for (i = 0; i < faelle && fehler < 3; i++) {
		int art = i % 3, gerade = LtZ(4) != 0, q = gerade ? 16 : 1, sx, sy, bw, bh, dx, dy;
		if (LtZ(20) == 0 || !i) {
			FensterLeinwandSchliessen();
			if (LtZ(4)) { unsigned fx = LtZ(30), fy = LtZ(18); FensterLeinwandOeffnen(fx, fy, fx + 1 + LtZ(39 - fx), fy + 1 + LtZ(24 - fy)); }
			AltschirmBeschreiben = (int)LtZ(2);
			if (FensterLwOffen) LtFuellen(&FensterLw);
			LtFuellen(&Schirm);
		}
		if (art == 2) {
			sx = (int)LtZ(40); sy = (int)LtZ(25); bw = 1 + (int)LtZ(40 - sx); bh = 1 + (int)LtZ(25 - sy);
			if (FensterLwOffen && LtZ(2)) { sx = (int)FensterLw.ox; sy = (int)FensterLw.oy; bw = (int)FensterLw.b; bh = (int)FensterLw.h; }
			fehler += LtFall(i, 2, NULL, 0, sx, sy, bw, bh, 0, 0); continue;
		}
		sx = (int)LtZ(640 / q) * q; sy = (int)LtZ(400 / q) * q; bw = (1 + (int)LtZ((640 - sx + q - 1) / q)) * q; bh = (1 + (int)LtZ((400 - sy + q - 1) / q)) * q;
		if (bw > 640 - sx) bw = 640 - sx;
		if (bh > 400 - sy) bh = 400 - sy;
		dx = (int)LtZ(640 / q) * q; dy = (int)LtZ(400 / q) * q;
		if (LtZ(2)) { dx = sx; dy = sy >= 16 ? sy - 16 : sy + 16; }             /* der häufige Fall: um eine Zeile verschieben */
		if (art == 1 && bw + sx > 632) bw = 632 - sx;                             /* das alte Programm liest sonst ein Byte neben dem Bild */
		if (bw <= 0) continue;
		fehler += LtFall(i, art, bild, 80, sx, sy, bw, bh, dx, dy);
	}
	printf("Zufallsfaelle: %d geprueft, %d verschieden\n", i, fehler);
	return fehler;
}

#ifdef __MINT__
static long LtMessen(int art, int neu, int n, const unsigned char *bild)
{
	long t = Supexec(LtHz); int i;
	for (i = 0; i < n; i++)
		if (art == 0) { if (neu) LeinwandKopieren(NULL, 0, 80, 80, 464, 256, 80, 64); else LeinwandKopierenAlt(NULL, 0, 80, 80, 464, 256, 80, 64); }
		else if (art == 1) { if (neu) LeinwandKopieren(bild, 60, 0, 16, 480, 16, 80, 48); else LeinwandKopierenAlt(bild, 60, 0, 16, 480, 16, 80, 48); }
		else { if (neu) ScrollUp(6, 1, 28, 23); else ScrollUpAlt(6, 1, 28, 23); }
	return (Supexec(LtHz) - t) * 5;
}
/* Zeiten in Mikrosekunden je Aufruf, alt und neu, für die drei Fälle, die im Spiel vorkommen */
void LeinwandZeit(FILE *f)
{
	static unsigned char bild[60 * 64]; int a;
	static const char *name[3] = { "Fenster 464x256 um 16 Zeilen hoch", "Bildstreifen 480x16", "ScrollUp 28x23 Kacheln" };
	AltschirmBeschreiben = 0;
	FensterLeinwandSchliessen(); FensterLeinwandOeffnen(4, 1, 35, 23); LtFuellen(&FensterLw);
	for (a = 0; a < 3; a++) {
		int na = a == 1 ? 20 : 4, nn = a == 1 ? 400 : 60; long ta = LtMessen(a, 0, na, bild), tn = LtMessen(a, 1, nn, bild);
		fprintf(f, "ZEIT %s: alt %ld us, neu %ld us\n", name[a], ta * 1000 / na, tn * 1000 / nn);
	}
}
#endif
