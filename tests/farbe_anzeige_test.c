/* Prüfung von plattform/farbe_anzeige.c gegen die erste Fassung (tests/farbe_ref.inc): zufällige Schwarzweiß-Bilder aus Kacheln mit und ohne Farbbild, Text, umgedrehte Kacheln,
   Fenster, Böden unter durchsichtigen Bildern; beide setzen auf je einen eigenen Farbschirm, und beide müssen Byte für Byte gleich sein, auch mit Flecken auf unveränderten Kacheln. */
#include <arpa/inet.h>
#include <unistd.h>
#define TEIL_EIGEN
#include "teil_test.h"
#include "farbe.h"
#include "farbe_anzeige.h"
#include "Anzeige.h"
#define FarbeSchirm RefFarbeSchirm
#define FarbeAktiv RefFarbeAktiv
#define FarbeZiel RefFarbeZiel
#define FarbeLaden RefFarbeLaden
#define FarbeFreigeben RefFarbeFreigeben
#define FarbeZeichnen RefFarbeZeichnen
#include "farbe_ref.inc"
#undef FarbeSchirm
#undef FarbeAktiv
#undef FarbeZiel
#undef FarbeLaden
#undef FarbeFreigeben
#undef FarbeZeichnen

#define NB 120            /* Bilder mit Farbbild */
static unsigned char Bilder[NB + 40][32];     /* die letzten 40 ohne Farbbild */
static int Durch[NB];
static unsigned char Bild1[400 * 80]; static AnzeigeZiel B1 = { Bild1, 80 };
static unsigned char *Schirm[2]; static unsigned long SGr; static FarbZiel FZ2[2];
static LevelTyp *SB[23], SBBlock[23 * 23];
static char Ordner[64];
static void Datei(int eb)
{
	/* eine FARBE.DAT wie werkzeuge/farbe.py: Bilder 0..NB-1 zufällig, Hashes nach crc32 sortiert */
	static unsigned char e[NB][421]; FILE *f; int i, j, k; unsigned char kopf[8 + 48 + 768]; (void)eb;
	for (i = 0; i < NB; i++) {
		uint32_t h = (uint32_t)mz_crc32(0, Bilder[i], 32); e[i][0] = (unsigned char)(h >> 24); e[i][1] = (unsigned char)(h >> 16); e[i][2] = (unsigned char)(h >> 8); e[i][3] = (unsigned char)h;
		e[i][4] = (unsigned char)Durch[i];
		for (j = 0; j < 256; j++) e[i][5 + j] = (unsigned char)Z(256);
		for (j = 0; j < 128; j++) e[i][261 + j] = (unsigned char)Z(256);
		for (j = 0; j < 16; j++) { unsigned m = Durch[i] ? (unsigned)Z(65536) : 0xFFFF; e[i][389 + 2 * j] = (unsigned char)(m >> 8); e[i][390 + 2 * j] = (unsigned char)m; }
	}
	for (i = 1; i < NB; i++) for (k = i; k > 0 && memcmp(e[k - 1], e[k], 4) > 0; k--) { unsigned char t[421]; memcpy(t, e[k], 421); memcpy(e[k], e[k - 1], 421); memcpy(e[k - 1], t, 421); }
	memset(kopf, 0, sizeof kopf); memcpy(kopf, "HFRB", 4); kopf[5] = 1; kopf[7] = NB;
	for (i = 0; i < 48 + 768; i++) kopf[8 + i] = (unsigned char)Z(256);
	kopf[8 + 0] = kopf[8 + 1] = kopf[8 + 2] = 255;
#ifdef __MINT__
	Ordner[0] = 0;                 /* im Laufordner */
#else
	sprintf(Ordner, "/tmp/farbtest%d_", (int)getpid());
#endif
	{ char p[100]; sprintf(p, "%sFARBE.DAT", Ordner); f = fopen(p, "wb"); fwrite(kopf, 1, sizeof kopf, f); fwrite(e, 421, NB, f); fclose(f); }
	{       /* dieselben Bilder in Ebenen, wie werkzeuge/farbe.py sie seit 09.12.2026 schreibt: FARBE16.DAT und FARBE256.DAT */
		int eb2;
		for (eb2 = 4; eb2 <= 8; eb2 += 4) {
			char p[100]; unsigned char k2[8], farben[256]; uint16_t pl[128];
			sprintf(p, "%sFARBE%d.DAT", Ordner, 1 << eb2); f = fopen(p, "wb");
			memcpy(k2, eb2 == 8 ? "HFB8" : "HFB4", 4); k2[4] = 0; k2[5] = 1; k2[6] = 0; k2[7] = NB; fwrite(k2, 1, 8, f);
			fwrite(kopf + (eb2 == 8 ? 56 : 8), 3, 1u << eb2, f);
			for (i = 0; i < NB; i++) {
				unsigned char z[2] = { e[i][4], 0 };
				if (eb2 == 8) memcpy(farben, e[i] + 5, 256); else for (j = 0; j < 128; j++) { farben[2 * j] = e[i][261 + j] >> 4; farben[2 * j + 1] = e[i][261 + j] & 15; }
				PlanarAusFarben(farben, eb2, pl);
				fwrite(e[i], 1, 4, f); fwrite(z, 1, 2, f); fwrite(e[i] + 389, 1, 32, f);
				for (j = 0; j < 16 * eb2; j++) { unsigned char w[2] = { (unsigned char)(pl[j] >> 8), (unsigned char)pl[j] }; fwrite(w, 1, 2, f); }
			}
			fclose(f);
		}
	}
}
static void Kachel(unsigned tx, unsigned ty, const unsigned char *b) { unsigned j; KachelFaellig(ty, tx); for (j = 0; j < 16; j++) { Bild1[(ty * 16 + j) * 80 + tx * 2] = b[2 * j]; Bild1[(ty * 16 + j) * 80 + tx * 2 + 1] = b[2 * j + 1]; } }
static void Zufallskachel(unsigned tx, unsigned ty)
{
	unsigned char b[32]; unsigned k = Z(10), j;
	if (k < 6) Kachel(tx, ty, Bilder[Z(NB)]);
	else if (k < 8) Kachel(tx, ty, Bilder[NB + Z(40)]);
	else if (k < 9) { const unsigned char *q = Bilder[Z(NB)]; for (j = 0; j < 32; j++) b[j] = (unsigned char)~q[j]; Kachel(tx, ty, b); }
	else { for (j = 0; j < 32; j++) b[j] = (unsigned char)Z(256); Kachel(tx, ty, b); }
}
static void Neu(void)
{
	int i, j, eb = Z(2) ? 4 : 8; unsigned x, y;
	for (i = 0; i < NB + 40; i++) for (j = 0; j < 32; j++) Bilder[i][j] = (unsigned char)Z(256);
	for (i = 0; i < NB; i++) Durch[i] = Z(3) == 0;
	for (i = 0; i < MaxSprites; i++) for (j = 0; j < 16; j++) FelderSprite[i][j] = (uint16_t)(Bilder[i % NB][2 * j] << 8 | Bilder[i % NB][2 * j + 1]);      /* Böden: Feld n hat Bild n % NB */
	Datei(eb);
	SGr = 400UL * (80 * eb + 16) + 128;
	for (i = 0; i < 2; i++) { free(Schirm[i]); Schirm[i] = malloc(SGr); FZ2[i].basis = Schirm[i] + 64; FZ2[i].zeile = 80 * (unsigned)eb + 16; FZ2[i].ebenen = eb; }
	for (x = 0; x < SGr; x++) Schirm[0][x] = Schirm[1][x] = (unsigned char)Z(256);
	FarbeSchirm(&FZ2[0]); RefFarbeSchirm(&FZ2[1]);
	if (!FarbeLaden(Ordner) || !RefFarbeLaden(Ordner)) { printf("DIFF FarbeLaden liefert NULL fuer gueltige Dateien (%sFARBE16.DAT, FARBE256.DAT)\n", Ordner); exit(1); }
	for (y = 0; y < 25; y++) for (x = 0; x < 40; x++) Zufallskachel(x, y);
	for (x = 0; x < 23 * 23; x++) SBBlock[x].Feld = Z(MaxSprites + 20);
}
static int Test(int faelle)
{
	int nr; unsigned x, y, k; unsigned long i; char tat[400]; LevelTyp **altSB = SichtBereich;
	for (x = 0; x < 23; x++) SB[x] = SBBlock + 23 * x;
	SichtBereich = SB;
	for (nr = 0; nr < faelle; nr++) {
		int alles = 0, spielfeld = Z(6) != 0;
		if (nr % 40 == 0) { Neu(); alles = 1; }
		tat[0] = 0;
		k = Z(8);
		if (k == 0) { for (y = 1; y < 24; y++) for (x = 1; x < 24; x++) Zufallskachel(x, y); strcat(tat, " Schritt (ganzes Spielfeld neu);"); }
		else if (k < 4) { unsigned n = 1 + Z(30); while (n--) Zufallskachel(Z(40), Z(25)); strcat(tat, " einige Kacheln neu;"); }
		if (Z(4) == 0) { unsigned n = 1 + Z(40); while (n--) SBBlock[Z(23 * 23)].Feld = Z(MaxSprites + 20); strcat(tat, " Boeden geaendert;"); }
		if (Z(10) == 0) { AnzeigeTitel = !AnzeigeTitel; strcat(tat, AnzeigeTitel ? " AnzeigeTitel an;" : " AnzeigeTitel aus;"); }
		if (Z(8) == 0) {
			if (FensterLeinwand() && Z(2)) { FensterLeinwandSchliessen(); strcat(tat, " Fenster zu;"); }
			else { unsigned x1 = Z(30), y1 = Z(20), x2 = x1 + Z(10), y2 = y1 + Z(5); const LeinwandTyp *l; FensterLeinwandOeffnen(x1, y1, x2, y2); l = FensterLeinwand();
				for (x = 0; x < l->b * l->h; x++) ((LeinwandTyp *)l)->kachel[x] = (TileInfo){ Z(3) ? (int)Z(4) : -1, 0 }; strcat(tat, " Fenster auf;"); }
		}
		if (Z(30) == 0) { alles = 1; strcat(tat, " alles=1;"); }
		for (k = 0; k < 80; k++) { unsigned long o = 64 + (unsigned long)Z(400) * FZ2[0].zeile + Z(FZ2[0].zeile); Schirm[0][o] ^= 0x5A; Schirm[1][o] ^= 0x5A; }
		FarbeZeichnen(&B1, alles, spielfeld); RefFarbeZeichnen(&B1, alles, spielfeld);
		if (!memcmp(Schirm[0], Schirm[1], SGr)) continue;
		for (i = 0; Schirm[0][i] == Schirm[1][i]; i++) ;
		printf("DIFF Fall %d: FarbeZeichnen(bild, alles=%d, spielfeld=%d), ebenen=%d, zeile=%u. Seit dem letzten Aufruf:%s\n", nr, alles, spielfeld, FZ2[0].ebenen, FZ2[0].zeile, tat[0] ? tat : " nichts");
		if (i < 64 || i >= SGr - 64) printf("  Schreibzugriff ausserhalb des Farbschirms\n");
		else { unsigned long o = i - 64, py = o / FZ2[0].zeile, b = o % FZ2[0].zeile; unsigned tx = (unsigned)(b / (2 * FZ2[0].ebenen)), ty = (unsigned)(py / 16); const LeinwandTyp *l = FensterLeinwand();
			printf("  Punktzeile %lu, Byte %lu: Kachel %u,%u, Ebene %lu: ist %02x, soll %02x (wie die erste Fassung)\n", py, b, tx, ty, (b % (2 * FZ2[0].ebenen)) / 2, Schirm[0][i], Schirm[1][i]);
			if (tx < 40) { const unsigned char *q = Bild1 + ty * 16 * 80 + tx * 2; unsigned char kb[32]; unsigned j; int t = -1;
				for (j = 0; j < 16; j++) { kb[2 * j] = q[j * 80]; kb[2 * j + 1] = q[j * 80 + 1]; }
				for (j = 0; j < NB + 40; j++) if (!memcmp(kb, Bilder[j], 32)) t = (int)j;
				printf("  Schwarzweiss-Kachel: %s", t < 0 ? "kein bekanntes Bild (Text oder umgedreht)" : t < NB ? (Durch[t] ? "Bild mit Farbbild, durchsichtig" : "Bild mit Farbbild, deckend") : "Bild ohne Farbbild");
				if (l && tx >= l->ox && tx < l->ox + l->b && ty >= l->oy && ty < l->oy + l->h) printf("; im Fenster, bank %d", l->kachel[(tx - l->ox) * l->h + ty - l->oy].bank);
				if (tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23) printf("; Boden SichtBereich[%u][%u].Feld = %u", tx - 1, ty - 1, SB[tx - 1][ty - 1].Feld);
				printf("\n"); }
			else printf("  rechts neben dem Bild\n"); }
		printf("Zufallsfaelle: %d geprueft, 1 verschieden\n", nr + 1); SichtBereich = altSB; return 1;
	}
	printf("Zufallsfaelle: %d geprueft, 0 verschieden\n", nr); SichtBereich = altSB; return 0;
}
#ifdef __MINT__
/* 4 Ebenen, ein Bild ohne Fenster: alles neu, nichts geändert, ein Schritt (das ganze Spielfeld eine Kachel verschoben) */
static void Zeiten(FILE *f)
{
	unsigned x, y; int r;
	static LevelTyp *sb[23]; for (x = 0; x < 23; x++) sb[x] = SBBlock + 23 * x; SichtBereich = sb;
	S = 7; do Neu(); while (FZ2[0].ebenen != 4);
	if (FensterLeinwand()) FensterLeinwandSchliessen();
	AnzeigeTitel = 0;
	for (y = 0; y < 25; y++) for (x = 0; x < 40; x++) Kachel(x, y, Bilder[(x * 7 + y * 3) % (x >= 1 && x <= 23 && y >= 1 && y <= 23 ? NB : NB + 40)]);
	FarbeZeichnen(&B1, 1, 1);
	MESSEN(f, "alles", 5, FarbeZeichnen(&B1, 1, 1))
	MESSEN(f, "nichts", 20, FarbeZeichnen(&B1, 0, 1))
	MESSEN(f, "schritt", 10, ((r = (int)i_ + 1), ({ for (y = 1; y < 24; y++) for (x = 1; x < 24; x++) Kachel(x, y, Bilder[(x * 7 + y * 3 + (unsigned)r) % NB]); }), FarbeZeichnen(&B1, 0, 1)))
	/* Dasselbe mit 8 Ebenen, wie am Falcon mit 256 Farben (seit 09.12.2026, für die Langwort-Aufgabe) */
	do Neu(); while (FZ2[0].ebenen != 8);
	if (FensterLeinwand()) FensterLeinwandSchliessen();
	AnzeigeTitel = 0;
	for (y = 0; y < 25; y++) for (x = 0; x < 40; x++) Kachel(x, y, Bilder[(x * 7 + y * 3) % (x >= 1 && x <= 23 && y >= 1 && y <= 23 ? NB : NB + 40)]);
	FarbeZeichnen(&B1, 1, 1);
	MESSEN(f, "alles8", 5, FarbeZeichnen(&B1, 1, 1))
	MESSEN(f, "nichts8", 20, FarbeZeichnen(&B1, 0, 1))
	MESSEN(f, "schritt8", 10, ((r = (int)i_ + 1), ({ for (y = 1; y < 24; y++) for (x = 1; x < 24; x++) Kachel(x, y, Bilder[(x * 7 + y * 3 + (unsigned)r) % NB]); }), FarbeZeichnen(&B1, 0, 1)))
}
#endif
