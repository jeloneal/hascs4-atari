/* Prüfung von plattform/farbkachel.c gegen eine langsame Fassung Punkt für Punkt, mit Flecken um die Kachel. */
#define TEIL_EIGEN
#include "teil_test.h"
#include "farbe.h"

#define FZ 4000
static unsigned char *FRoh, *FSoll; static unsigned FZeile; static int Eb;
static unsigned PunktLesen(const unsigned char *b, unsigned x, unsigned y) { const unsigned char *w = b + y * FZeile + x / 16 * 2 * Eb; unsigned c = 0; int e; for (e = 0; e < Eb; e++) c |= (unsigned)((w[2 * e + (x % 16) / 8] >> (7 - x % 8)) & 1) << e; return c; }
static void PunktSetzen(unsigned char *b, unsigned x, unsigned y, unsigned c) { unsigned char *w = b + y * FZeile + x / 16 * 2 * Eb, m = (unsigned char)(0x80 >> (x % 8)); int e; for (e = 0; e < Eb; e++) { unsigned char *q = &w[2 * e + (x % 16) / 8]; if (c >> e & 1) *q |= m; else *q &= (unsigned char)~m; } }
static int Test(int faelle)
{
	int nr; unsigned i, x, y, j; static unsigned char farben[256], bits[32]; static uint16_t planar[128 + 8], soll[128];
	FRoh = malloc(64 + 16 * 2 * 8 * 64 + 64); FSoll = malloc(64 + 16 * 2 * 8 * 64 + 64);
	for (nr = 0; nr < faelle; nr++) {
		int art = (int)Z(3); unsigned tx, tinte = 0, papier = 0, groesse; char was[200];
		Eb = Z(2) ? 4 : 8; FZeile = (unsigned)(2 * Eb * (2 + Z(3))) + 2 * (unsigned)Z(3); tx = Z(FZeile / (2 * Eb) - 1); groesse = 16 * FZeile;
		for (i = 0; i < groesse + 128; i++) FRoh[i] = (unsigned char)Z(256);
		memcpy(FSoll, FRoh, groesse + 128);
		for (i = 0; i < 256; i++) farben[i] = (unsigned char)(Z(4) ? Z(1u << Eb) : Z(256));
		if (Z(5) == 0) for (i = 0; i < 256; i++) farben[i] = farben[0];
		for (i = 0; i < 32; i++) bits[i] = (unsigned char)Z(256);
		if (art == 0) {      /* PlanarAusFarben */
			for (i = 0; i < 128 + 8; i++) planar[i] = 0xA5A5;
			PlanarAusFarben(farben, Eb, planar);
			for (y = 0; y < 16; y++) for (j = 0; j < (unsigned)Eb; j++) { uint16_t w = 0; for (x = 0; x < 16; x++) w = (uint16_t)(w | ((farben[y * 16 + x] >> j & 1) << (15 - x))); soll[y * Eb + j] = w; }
			for (i = 0; i < 16u * Eb; i++) if (planar[i] != soll[i]) { printf("DIFF Fall %d: PlanarAusFarben(farben, ebenen=%d): Wort %u (Zeile %u, Ebene %u) ist %04x, soll %04x\n", nr, Eb, i, i / Eb, i % Eb, planar[i], soll[i]); printf("  farben der Zeile:"); for (x = 0; x < 16; x++) printf(" %u", farben[i / Eb * 16 + x]); printf("\nZufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); return 1; }
			for (i = 16u * Eb; i < 16u * Eb + 8; i++) if (planar[i] != 0xA5A5) { printf("DIFF Fall %d: PlanarAusFarben schreibt hinter die %d Worte (Wort %u)\nZufallsfaelle: %d geprueft, 1 verschieden\n", nr, 16 * Eb, i, nr + 1); return 1; }
			continue;
		}
		if (art == 1) {      /* PlanarZeichnen */
			for (y = 0; y < 16; y++) for (j = 0; j < (unsigned)Eb; j++) { uint16_t w = 0; for (x = 0; x < 16; x++) w = (uint16_t)(w | ((farben[y * 16 + x] >> j & 1) << (15 - x))); planar[y * Eb + j] = w; }
			PlanarZeichnen(FRoh + 64 + tx * 2 * Eb, FZeile, Eb, planar); sprintf(was, "PlanarZeichnen(p = Kachel %u, zeile=%u, ebenen=%d)", tx, FZeile, Eb);
			for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) PunktSetzen(FSoll + 64, tx * 16 + x, y, farben[y * 16 + x] & ((1u << Eb) - 1));
		} else {
			tinte = Z(1u << Eb); papier = Z(4) ? Z(1u << Eb) : tinte;
			ZweifarbigZeichnen(FRoh + 64 + tx * 2 * Eb, FZeile, Eb, bits, tinte, papier); sprintf(was, "ZweifarbigZeichnen(p = Kachel %u, zeile=%u, ebenen=%d, tinte=%u, papier=%u)", tx, FZeile, Eb, tinte, papier);
			for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) PunktSetzen(FSoll + 64, tx * 16 + x, y, (bits[y * 2 + x / 8] >> (7 - x % 8) & 1) ? tinte : papier);
		}
		if (memcmp(FRoh, FSoll, groesse + 128)) {
			for (i = 0; FRoh[i] == FSoll[i]; i++) ;
			printf("DIFF Fall %d: %s\n", nr, was);
			if (i < 64 || i >= 64 + groesse) printf("  Byte %d ausserhalb der 16 Punktzeilen veraendert\n", (int)i - 64);
			else { unsigned o = i - 64, yy = o / FZeile, b = o % FZeile, g = b / (2 * Eb); printf("  Punktzeile %u, Byte %u der Zeile: Punktgruppe %u (Kachel %s), Ebene %u, %s Haelfte: ist %02x, soll %02x\n", yy, b, g, g == tx ? "die gemalte" : "daneben, darf nicht angefasst werden", (b % (2 * Eb)) / 2, b % 2 ? "rechte" : "linke", FRoh[i], FSoll[i]);
				if (g == tx) { printf("  Punkte dieser Zeile, soll (Farbnummer):"); for (x = 0; x < 16; x++) printf(" %u", PunktLesen(FSoll + 64, tx * 16 + x, yy)); printf("\n  ist:"); for (x = 0; x < 16; x++) printf(" %u", PunktLesen(FRoh + 64, tx * 16 + x, yy)); printf("\n"); } }
			printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); return 1;
		}
	}
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr); return 0;
}
#ifdef __MINT__
static void Zeiten(FILE *f)
{
	static unsigned char farben[256], bits[32]; static uint16_t planar[128]; unsigned char *s = malloc(16 * 320 * 40); unsigned i;
	for (i = 0; i < 256; i++) farben[i] = (unsigned char)(i * 7); for (i = 0; i < 32; i++) bits[i] = (unsigned char)(i * 13);
	MESSEN(f, "umrechnen8", 400, PlanarAusFarben(farben, 8, planar))
	PlanarAusFarben(farben, 4, planar);
	MESSEN(f, "planar4", 2000, PlanarZeichnen(s + (i_ % 40) * 8, 160, 4, planar))
	PlanarAusFarben(farben, 8, planar);
	MESSEN(f, "planar8", 2000, PlanarZeichnen(s + (i_ % 40) * 16, 320, 8, planar))
	MESSEN(f, "zweifarbig4", 2000, ZweifarbigZeichnen(s + (i_ % 40) * 8, 160, 4, bits, 1, 0))
	MESSEN(f, "zweifarbig8", 2000, ZweifarbigZeichnen(s + (i_ % 40) * 16, 320, 8, bits, 1, 0))
	free(s);
}
#endif
