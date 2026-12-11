/* Prüfung von plattform/farbzeiger.c: Zeigen, Wegnehmen, Vergessen auf einem Farbschirm mit 4 oder 8 Ebenen, auch am Rand, mit Flecken drumherum. */
#define TEIL_EIGEN
#include "teil_test.h"
#include "eingabe.h"
#include "farbe.h"

#define FRAND 64
static unsigned char *FRoh, *FSoll, *Grund; static unsigned long FGr; static FarbZiel FZ;
static int FStehe, Zx, Zy;
static void PunktSetzen(unsigned char *b, int x, int y, unsigned c) { unsigned char *w = b + FRAND + (long)y * FZ.zeile + x / 16 * 2 * FZ.ebenen, m = (unsigned char)(0x80 >> (x % 8)); int e; for (e = 0; e < FZ.ebenen; e++) { unsigned char *q = &w[2 * e + (x % 16) / 8]; if (c >> e & 1) *q |= m; else *q &= (unsigned char)~m; } }
static void SollBauen(void)
{
	int i, j;
	memcpy(FSoll, Grund, FGr);
	if (FStehe) for (j = 0; j < 16 && Zy + j < 400; j++) for (i = 0; i < 16 && Zx + i < 640; i++) if (ZeigerMaske[j] >> (15 - i) & 1) PunktSetzen(FSoll, Zx + i, Zy + j, ZeigerBild[j] >> (15 - i) & 1);
}
static int Kasten(long o) { long y = o / FZ.zeile, b = o % FZ.zeile, g = b / (2 * FZ.ebenen); return FStehe && y >= Zy && y < Zy + 16 && g >= Zx / 16 && g <= (Zx + 15) / 16 && b < 80 * FZ.ebenen; }
static void Stelle(int *x, int *y) { *x = Z(4) ? (int)Z(640) : Z(2) ? 620 + (int)Z(20) : (int)Z(16) * (Z(2) ? 16 : 1) % 640; *y = Z(4) ? (int)Z(400) : Z(2) ? 380 + (int)Z(20) : (int)Z(8); }
static void Wechsel(void)
{
	unsigned long i;
	free(FRoh); free(FSoll); free(Grund);
	FZ.ebenen = Z(2) ? 4 : 8; FZ.zeile = 80 * (unsigned)FZ.ebenen + 2 * (unsigned)Z(3) * 8; FGr = (unsigned long)FZ.zeile * 400 + 2 * FRAND;
	FRoh = malloc(FGr); FSoll = malloc(FGr); Grund = malloc(FGr);
	for (i = 0; i < FGr; i++) FRoh[i] = Grund[i] = (unsigned char)Z(256);
	FZ.basis = FRoh + FRAND;
}
static int Test(int faelle)
{
	int nr, k; char tat[200]; long i;
	for (nr = 0; nr < faelle; nr++) {
		if (nr % 50 == 0) { FarbZeigerVergessen(); Wechsel(); FStehe = 0; }
		for (k = 0; k < 40; k++) { long o = (long)Z(400) * FZ.zeile + Z(FZ.zeile); if (!Kasten(o)) { Grund[FRAND + o] ^= 0x5A; FRoh[FRAND + o] ^= 0x5A; } }
		k = (int)Z(10);
		if (k < 6) { int x, y; Stelle(&x, &y);
			if (FStehe) sprintf(tat, "FarbZeigerZeigen(z, %d, %d), der Zeiger stand vorher bei %d,%d, ebenen=%d, zeile=%u", x, y, Zx, Zy, FZ.ebenen, FZ.zeile);
			else sprintf(tat, "FarbZeigerZeigen(z, %d, %d), der Zeiger stand nicht, ebenen=%d, zeile=%u", x, y, FZ.ebenen, FZ.zeile);
			FarbZeigerZeigen(&FZ, x, y); FStehe = 1; Zx = x; Zy = y; }
		else if (k < 9) { if (FStehe) sprintf(tat, "FarbZeigerWeg(z), der Zeiger stand bei %d,%d, ebenen=%d, zeile=%u", Zx, Zy, FZ.ebenen, FZ.zeile); else sprintf(tat, "FarbZeigerWeg(z), der Zeiger stand nicht"); FarbZeigerWeg(&FZ); FStehe = 0; }
		else { unsigned long q; sprintf(tat, "FarbZeigerVergessen(), dann neu gezeichnet und FarbZeigerWeg(z): darf nichts aendern"); FarbZeigerVergessen(); FStehe = 0;
			for (q = FRAND; q < FGr - FRAND; q++) Grund[q] = FRoh[q] = (unsigned char)Z(256);
			FarbZeigerWeg(&FZ); }
		SollBauen();
		if (!memcmp(FRoh, FSoll, FGr)) continue;
		for (i = 0; FRoh[i] == FSoll[i]; i++) ;
		printf("DIFF Fall %d: %s\n", nr, tat);
		if (i < FRAND || i >= (long)FGr - FRAND) printf("  Schreibzugriff ausserhalb des Bildspeichers\n");
		else { long o = i - FRAND, y = o / FZ.zeile, b = o % FZ.zeile, g = b / (2 * FZ.ebenen); printf("  Punktzeile %ld, Byte %ld: Punktgruppe %ld (Punkte %ld bis %ld), Ebene %ld, %s Haelfte: ist %02x, soll %02x, ohne Zeiger stand dort %02x\n", y, b, g, g * 16, g * 16 + 15, (b % (2 * FZ.ebenen)) / 2, b % 2 ? "rechte" : "linke", FRoh[i], FSoll[i], Grund[i]); if (b >= 80 * FZ.ebenen) printf("  liegt rechts neben dem Bild (Punkt 640 und weiter)\n"); }
		printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); return 1;
	}
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr); return 0;
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	FarbZeigerVergessen(); FZ.ebenen = 4; FZ.zeile = 320; FZ.basis = malloc(320 * 400);
	MESSEN(f, "bewegen4", 1000, FarbZeigerZeigen(&FZ, 3 + i_ % 600, 7 + i_ % 380))
	FarbZeigerWeg(&FZ); FarbZeigerVergessen(); FZ.ebenen = 8;
	MESSEN(f, "bewegen8", 1000, FarbZeigerZeigen(&FZ, 3 + i_ % 600, 7 + i_ % 380))
	FarbZeigerWeg(&FZ);
}
#endif
