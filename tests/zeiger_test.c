/* Prüfung von plattform/zeiger.c: Zeigen, Wegnehmen, Vergessen an zufälligen Stellen, auch am Rand, mit Flecken drumherum. */
#define TEIL_EIGEN
#include "teil_test.h"
#include "eingabe.h"

static unsigned char *Grund;          /* der Schirm ohne Zeiger */
static int ZStehe, Zx, Zy;             /* wo der Zeiger nach den Aufrufen stehen muss */
static void Punkt(unsigned char *b, int x, int y, int an) { unsigned char *p = b + RAND + (long)y * T.zeile + x / 8, m = (unsigned char)(0x80 >> (x & 7)); if (an) *p |= m; else *p &= (unsigned char)~m; }
static void SollBauen(void)
{
	int i, j;
	memcpy(Soll, Grund, Gr);
	if (ZStehe) for (j = 0; j < 16 && Zy + j < 400; j++) for (i = 0; i < 16 && Zx + i < 640; i++) if (ZeigerMaske[j] >> (15 - i) & 1) Punkt(Soll, Zx + i, Zy + j, ZeigerBild[j] >> (15 - i) & 1);
}
static int Kasten(long o) { long y = o / T.zeile, b = o % T.zeile; return ZStehe && y >= Zy && y < Zy + 16 && b >= Zx / 8 && b <= (Zx + 15) / 8; }
static void Stelle(int *x, int *y) { *x = Z(4) ? (int)Z(640) : Z(2) ? 620 + (int)Z(20) : (int)Z(8); *y = Z(4) ? (int)Z(400) : Z(2) ? 380 + (int)Z(20) : (int)Z(8); }
static int Test(int faelle)
{
	int nr, k; char tat[200]; long i;
	for (nr = 0; nr < faelle; nr++) {
		if (nr % 50 == 0) { ZeigerVergessen(); Zielwechsel(); free(Grund); Grund = malloc(Gr); memcpy(Grund, Roh, Gr); ZStehe = 0; }
		for (k = 0; k < 40; k++) { long o = (long)Z(ZEILEN) * T.zeile + Z(T.zeile); if (!Kasten(o)) { Grund[RAND + o] ^= 0x5A; Roh[RAND + o] ^= 0x5A; } }      /* andere zeichnen, nur nicht unter dem Zeiger */
		k = (int)Z(10);
		if (k < 6) { int x, y; Stelle(&x, &y); sprintf(tat, "ZeigerZeigen(z, %d, %d), der Zeiger stand nicht, zeile=%u", x, y, T.zeile);
			if (ZStehe) sprintf(tat, "ZeigerZeigen(z, %d, %d), der Zeiger stand vorher bei %d,%d, zeile=%u", x, y, Zx, Zy, T.zeile);
			ZeigerZeigen(&T, x, y); ZStehe = 1; Zx = x; Zy = y; }
		else if (k < 9) { if (ZStehe) sprintf(tat, "ZeigerWeg(z), der Zeiger stand bei %d,%d, zeile=%u", Zx, Zy, T.zeile); else sprintf(tat, "ZeigerWeg(z), der Zeiger stand nicht, zeile=%u", T.zeile); ZeigerWeg(&T); ZStehe = 0; }
		else { int y, x; sprintf(tat, "ZeigerVergessen(), dann neu gezeichnet und ZeigerWeg(z): darf nichts aendern"); ZeigerVergessen(); ZStehe = 0;
			for (y = 0; y < 400; y++) for (x = 0; x < 80; x++) Grund[RAND + (long)y * T.zeile + x] = Roh[RAND + (long)y * T.zeile + x] = (unsigned char)Z(256);
			ZeigerWeg(&T); }
		SollBauen();
		if (!memcmp(Roh, Soll, Gr)) continue;
		for (i = 0; Roh[i] == Soll[i]; i++) ;
		printf("DIFF Fall %d: %s\n", nr, tat);
		if (i < RAND || i >= (long)Gr - RAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
		else { long o = i - RAND, y = o / T.zeile, b = o % T.zeile; printf("  Punktzeile %ld, Byte %ld (Punkte %ld bis %ld): ist %02x, soll %02x, ohne Zeiger stand dort %02x\n", y, b, b * 8, b * 8 + 7, Roh[i], Soll[i], Grund[i]); if (b >= 80) printf("  liegt rechts neben dem Bild (Punkt 640 und weiter)\n"); }
		printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); return 1;
	}
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr); return 0;
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	ZeigerVergessen();
	MESSEN(f, "bewegen", 2000, ZeigerZeigen(&T, 3 + i_ % 600, 7 + i_ % 380))
	MESSEN(f, "weg", 2000, (ZeigerZeigen(&T, 100, 100), ZeigerWeg(&T)))
}
#endif
