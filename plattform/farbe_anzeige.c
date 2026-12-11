/* Das Schwarzweiß-Bild (anzeige.c) farbig auf den Schirm: Kachel für Kachel, nur was sich geändert hat. Wo ein Bild steht (Spielfeld, Rahmen, Symbole, Bildkacheln eines Fensters),
   kommt sein Farbbild aus FARBE.DAT (werkzeuge/farbe.py: HASCS IV ordnet Farbbilder über crc32 der 32 Bytes zu); Text und alles ohne Farbbild zweifarbig, schwarz auf weiß.
   Durchsichtige Bilder (Monster, Gegenstände) auf dem Spielfeld liegen über dem Farbbild ihres Bodens. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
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

/* Die 32 Bytes einer Kachel als 16 Big-Endian-Worte (die Byteschrift des Bildes selbst, über die FARBE.DAT hascht).
   Auf dem Atari (großer Rechner) liefert ein Wortladen genau diesen Wert, auf dem kleinendischen PC werden die
   zwei Bytes zusammengesteckt. */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define BildWort(p) (*(const uint16_t *)(const void *)(p))
#else
#define BildWort(p) ((uint16_t)((unsigned)(p)[0] << 8 | (unsigned)(p)[1]))
#endif

/* Ein Wort auf den Schirm, dasselbe wie htons(w) in der Byteschrift beider Rechner (Zeichenschleifen). */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define SchirmWort(p, w) (*(uint16_t *)(void *)(p) = (uint16_t)(w))
#else
#define SchirmWort(p, w) do { uint16_t _w = (uint16_t)(w); unsigned char *_p = (unsigned char *)(p); _p[0] = (unsigned char)(_w >> 8); _p[1] = (unsigned char)_w; } while (0)
#endif
/* 32 Bit über zwei Ebenen hinweg: AND, OR und NOT tragen nicht aus der einen Hälfte in die andere,
   darum gilt dieselbe Rechnung in beiden Byteschriften (Zeichenroutinen, MerkSuchen). */
typedef uint32_t __attribute__((may_alias)) Lang;
static FarbEintrag *Tab; static unsigned TabZahl; static uint16_t *TabPlanar;
static FarbZiel FZ; static int FarbeAn;
static unsigned char Pal16[16][3], Pal256[256][3]; static int Grau = 1;      /* Farbe unter durchsichtigen Bildern außerhalb von Spielfeld und Fenstern: die dem Dunkelgrau (60,60,60) nächste */
/* Was auf jeder Kachel steht: die 32 Bytes des Schwarzweiß-Bilds zuletzt (400 Punktzeilen zu 80 Bytes, wie das Bild selbst),
   die Art (0 fällig, 1 zweifarbig, 2 Farbbild), bei durchsichtigen der Boden (Eintrag und seine Feldnummer) und
   der zuletzt für die Kopie der Kachel gefundene Eintrag (EintragDa: gefunden; derselbe Inhalt ergibt immer denselben Eintrag) */
static unsigned char Kopie[400][80];
static unsigned char Art[25][40]; static const FarbEintrag *Boden[25][40]; static unsigned GrundFeld[25][40];
static const FarbEintrag *Eintrag[25][40]; static unsigned char EintragDa[25][40];
/* Merkt nachgeschlagene Kacheln (Inhalt -> Eintrag, auch für "nicht gefunden"): dieselben 32 Bytes ergeben immer denselben Eintrag.
   Der Inhalt liegt als 16 Worte vor (jedes die Big-Endian-Wert der beiden Bildbytes), so ist der Vergleich ausgerichtet und wortweise.
   Die Auffüllung macht den Eintrag zu 64 Bytes, damit der Index eine einfache Shift wird. */
#define MerkPlatz 1024
static struct { uint32_t summe; const FarbEintrag *e; unsigned char da; unsigned char pad[22]; uint16_t b[16]; } Merk[MerkPlatz];

int FarbeAktiv(void) { return FarbeAn; }
const FarbZiel *FarbeZiel(void) { return &FZ; }
void FarbeSchirm(const FarbZiel *z) { FZ = *z; FarbeAn = 1; memset(Art, 0, sizeof Art); }

static unsigned Be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static uint32_t Be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

void FarbeFreigeben(void) { free(Tab); free(TabPlanar); Tab = NULL; TabPlanar = NULL; TabZahl = 0; memset(Art, 0, sizeof Art); memset(Merk, 0, sizeof Merk); memset(EintragDa, 0, sizeof EintragDa); memset(Boden, 0, sizeof Boden); memset(GrundFeld, 0, sizeof GrundFeld); }

/* FARBE16.DAT (4 Ebenen) bzw. FARBE256.DAT (8 Ebenen) aus dem Ordner des Spiels (werkzeuge/farbe.py): die Bilder liegen dort schon in Ebenen,
   wie im Farbschirm, und werden Eintrag für Eintrag gelesen, ohne Umrechnen. Liefert die Palette (16 oder 256 Farben, je drei Bytes) oder NULL. */
const unsigned char *FarbeLaden(const char *ordner)
{
	char pfad[300]; FILE *f; unsigned char kopf[8], e[6 + 32 + 256]; unsigned i, j, n, eb = (unsigned)FZ.ebenen, groesse = 6 + 32 + 32 * eb;
	unsigned char *pal = eb == 8 ? &Pal256[0][0] : &Pal16[0][0];
	FarbeFreigeben();
	if (!FarbeAn) return NULL;
	snprintf(pfad, sizeof pfad, "%sFARBE%u.DAT", ordner, 1u << eb);
	if (!(f = fopen(pfad, "rb"))) return NULL;
	if (fread(kopf, 1, 8, f) != 8 || memcmp(kopf, eb == 8 ? "HFB8" : "HFB4", 4) || Be16(kopf + 4) != 1
	 || fread(pal, 3, 1u << eb, f) != 1u << eb) { fclose(f); return NULL; }
	n = Be16(kopf + 6);
	Tab = malloc(n * sizeof *Tab); TabPlanar = malloc((size_t)n * 16 * eb * 2);
	if (!Tab || !TabPlanar) { fclose(f); FarbeFreigeben(); return NULL; }
	for (i = 0; i < n; i++) {
		if (fread(e, 1, groesse, f) != groesse) { fclose(f); FarbeFreigeben(); return NULL; }
		Tab[i].hash = Be32(e); Tab[i].durch = e[4]; Tab[i].planar = TabPlanar + (size_t)i * 16 * eb;
		for (j = 0; j < 16; j++) Tab[i].maske[j] = (uint16_t)Be16(e + 6 + 2 * j);
		for (j = 0; j < 16 * eb; j++) Tab[i].planar[j] = (uint16_t)Be16(e + 38 + 2 * j);
	}
	fclose(f);
	TabZahl = n;
	{ long best = -1; for (i = 0; i < (1u << eb); i++) { long dr = pal[3 * i] - 60, dg = pal[3 * i + 1] - 60, db = pal[3 * i + 2] - 60, d2 = dr * dr + dg * dg + db * db; if (best < 0 || d2 < best) { best = d2; Grau = (int)i; } } }
	return pal;
}

static const FarbEintrag *Suchen(uint32_t h)
{
	unsigned lo = 0, hi = TabZahl;
	while (lo < hi) { unsigned m = (lo + hi) / 2; if (Tab[m].hash < h) lo = m + 1; else hi = m; }
	return lo < TabZahl && Tab[lo].hash == h ? &Tab[lo] : NULL;
}

/* Sucht den Eintrag zu 32 Bytes (k = deren 16 Big-Endian-Worte, summe ihre Summe) im Merk und nur bei einem Miss im
   crc32-Suchbaum; merkt auch "nicht gefunden" (e == NULL), damit dasselbe Bild nie zweimal gesucht wird. */
static const FarbEintrag *MerkSuchen(const uint16_t *k, uint32_t summe)
{
	unsigned i = (summe ^ (summe >> 9)) & (MerkPlatz - 1), j;
	if (Merk[i].da && Merk[i].summe == summe) {
		/* die 16 Worte liegen hintereinander im Speicher: als 8 Langworte vergleichen */
		const Lang *a = (const Lang *)(const void *)Merk[i].b, *b = (const Lang *)(const void *)k;
		if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]
		 && a[4] == b[4] && a[5] == b[5] && a[6] == b[6] && a[7] == b[7]) return Merk[i].e;
	}
	{
		unsigned char kb[32]; const FarbEintrag *e;
		for (j = 0; j < 16; j++) { kb[2 * j] = (unsigned char)(k[j] >> 8); kb[2 * j + 1] = (unsigned char)k[j]; }
		e = Suchen(mz_crc32(0, kb, 32));
		Merk[i].summe = summe; Merk[i].e = e; Merk[i].da = 1; memcpy(Merk[i].b, k, 32);
		return e;
	}
}

/* Schnelle Zeichenroutinen für vier Ebenen (der Regelfall): je Zeile vier Worte, mit festen Versätzen
   geschrieben. PlanarZeichnen4 entspricht PlanarZeichnen (farbkachel.c), Zweifarbig4 dem ZweifarbigZeichnen
   mit Tinte 1 und Papier 0 (Ebene 0 die Bildbyte, die andern leer). */
static void PlanarZeichnen4(unsigned char *p, unsigned zeile, const uint16_t *pl)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += zeile, pl += 4) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		const Lang *s = (const Lang *)(const void *)pl; Lang *d = (Lang *)(void *)p;
		d[0] = s[0]; d[1] = s[1];
#else
		SchirmWort(p, pl[0]);
		SchirmWort(p + 2, pl[1]);
		SchirmWort(p + 4, pl[2]);
		SchirmWort(p + 6, pl[3]);
#endif
	}
}

static void Zweifarbig4(unsigned char *p, unsigned psz, const unsigned char *q, unsigned qsz)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += psz, q += qsz) {
		SchirmWort(p, BildWort(q));
		SchirmWort(p + 2, 0);
		SchirmWort(p + 4, 0);
		SchirmWort(p + 6, 0);
	}
}

/* Dasselbe für acht Ebenen (Falcon, 256 Farben): je Zeile 16 Bytes. Auf dem Atari liegen die Ebenenworte schon in der
   Byteschrift des Schirms, dort werden ganze Langworte geschrieben (der 68030 schreibt sie auch an gerade, nicht durch
   vier teilbare Adressen). */
static void PlanarZeichnen8(unsigned char *p, unsigned zeile, const uint16_t *pl)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += zeile, pl += 8) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		const Lang *s = (const Lang *)(const void *)pl; Lang *d = (Lang *)(void *)p;
		d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
#else
		unsigned e;
		for (e = 0; e < 8; e++) SchirmWort(p + 2 * e, pl[e]);
#endif
	}
}

static void Zweifarbig8(unsigned char *p, unsigned psz, const unsigned char *q, unsigned qsz)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += psz, q += qsz) {
		SchirmWort(p, BildWort(q));
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		*(uint16_t *)(void *)(p + 2) = 0;
		((Lang *)(void *)(p + 4))[0] = 0; ((Lang *)(void *)(p + 4))[1] = 0; ((Lang *)(void *)(p + 4))[2] = 0;
#else
		memset(p + 2, 0, 14);
#endif
	}
}

/* Ein durchsichtiges Bild über seinem Boden direkt auf den Schirm malen: (oben & Maske) | (unten & ~Maske);
   ohne Boden (unten NULL) füllen die nicht durchsichtigen Punkte die Farbe `grund` (je Ebene ihr Bit).
   Zwei Ebenen pro 32-Bit-Wort: die Maske wird verdoppelt ((Lang)m * 0x10001), und AND/OR/NOT tragen nicht aus
   der einen Hälfte in die andere, beide Byteschriften rechnen gleich. Geschrieben wird auf dem Atari (große
   Endianness) pro Wortpaar ein Langwort, auf dem PC die beiden Hälften mit SchirmWort in der richtigen Reihenfolge. */
static void MischZeichnen(unsigned char *p, unsigned zeile, int eb, const FarbEintrag *oben, const FarbEintrag *unten, unsigned grund)
{
	unsigned j, e;
	uint16_t gu[8] __attribute__((aligned(4)));
	if (eb == 4) {
		const uint16_t *om = oben->maske, *op = oben->planar;
		if (unten) {
			const uint16_t *up = unten->planar;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 4, up += 4) {
				uint32_t mm = (uint32_t)*om * 0x10001u, nm = ~mm;
				const Lang *o = (const Lang *)(const void *)op, *u = (const Lang *)(const void *)up;
				Lang r0 = (o[0] & mm) | (u[0] & nm), r1 = (o[1] & mm) | (u[1] & nm);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
				((Lang *)(void *)p)[0] = r0; ((Lang *)(void *)p)[1] = r1;
#else
				SchirmWort(p, (uint16_t)r0); SchirmWort(p + 2, (uint16_t)(r0 >> 16));
				SchirmWort(p + 4, (uint16_t)r1); SchirmWort(p + 6, (uint16_t)(r1 >> 16));
#endif
			}
		}
		else {
			for (e = 0; e < 4; e++) gu[e] = (grund >> e & 1) ? 0xFFFF : 0;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 4) {
				uint32_t mm = (uint32_t)*om * 0x10001u, nm = ~mm;
				const Lang *o = (const Lang *)(const void *)op, *u = (const Lang *)(const void *)gu;
				Lang r0 = (o[0] & mm) | (u[0] & nm), r1 = (o[1] & mm) | (u[1] & nm);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
				((Lang *)(void *)p)[0] = r0; ((Lang *)(void *)p)[1] = r1;
#else
				SchirmWort(p, (uint16_t)r0); SchirmWort(p + 2, (uint16_t)(r0 >> 16));
				SchirmWort(p + 4, (uint16_t)r1); SchirmWort(p + 6, (uint16_t)(r1 >> 16));
#endif
			}
		}
		return;
	}
	if (eb == 8) {
		const uint16_t *om = oben->maske, *op = oben->planar;
		if (unten) {
			const uint16_t *up = unten->planar;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 8, up += 8) {
				uint32_t mm = (uint32_t)*om * 0x10001u, nm = ~mm;
				const Lang *o = (const Lang *)(const void *)op, *u = (const Lang *)(const void *)up;
				Lang r0 = (o[0] & mm) | (u[0] & nm), r1 = (o[1] & mm) | (u[1] & nm);
				Lang r2 = (o[2] & mm) | (u[2] & nm), r3 = (o[3] & mm) | (u[3] & nm);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
				{ Lang *d = (Lang *)(void *)p; d[0] = r0; d[1] = r1; d[2] = r2; d[3] = r3; }
#else
				SchirmWort(p, (uint16_t)r0); SchirmWort(p + 2, (uint16_t)(r0 >> 16));
				SchirmWort(p + 4, (uint16_t)r1); SchirmWort(p + 6, (uint16_t)(r1 >> 16));
				SchirmWort(p + 8, (uint16_t)r2); SchirmWort(p + 10, (uint16_t)(r2 >> 16));
				SchirmWort(p + 12, (uint16_t)r3); SchirmWort(p + 14, (uint16_t)(r3 >> 16));
#endif
			}
		}
		else {
			for (e = 0; e < 8; e++) gu[e] = (grund >> e & 1) ? 0xFFFF : 0;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 8) {
				uint32_t mm = (uint32_t)*om * 0x10001u, nm = ~mm;
				const Lang *o = (const Lang *)(const void *)op, *u = (const Lang *)(const void *)gu;
				Lang r0 = (o[0] & mm) | (u[0] & nm), r1 = (o[1] & mm) | (u[1] & nm);
				Lang r2 = (o[2] & mm) | (u[2] & nm), r3 = (o[3] & mm) | (u[3] & nm);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
				{ Lang *d = (Lang *)(void *)p; d[0] = r0; d[1] = r1; d[2] = r2; d[3] = r3; }
#else
				SchirmWort(p, (uint16_t)r0); SchirmWort(p + 2, (uint16_t)(r0 >> 16));
				SchirmWort(p + 4, (uint16_t)r1); SchirmWort(p + 6, (uint16_t)(r1 >> 16));
				SchirmWort(p + 8, (uint16_t)r2); SchirmWort(p + 10, (uint16_t)(r2 >> 16));
				SchirmWort(p + 12, (uint16_t)r3); SchirmWort(p + 14, (uint16_t)(r3 >> 16));
#endif
			}
		}
		return;
	}
	for (e = 0; e < (unsigned)eb; e++) gu[e] = (grund >> e & 1) ? 0xFFFF : 0;
	for (j = 0; j < 16; j++, p += zeile) {
		uint16_t m = oben->maske[j], nm = (uint16_t)~m;
		const uint16_t *o = oben->planar + (unsigned)j * eb;
		unsigned char *pr = p;
		if (unten) {
			const uint16_t *u = unten->planar + (unsigned)j * eb;
			for (e = 0; e < (unsigned)eb; e++) {
				*(unsigned short *)pr = htons((uint16_t)((*o & m) | (*u & nm))); pr += 2; o++; u++;
			}
		}
		else {
			for (e = 0; e < (unsigned)eb; e++) {
				*(unsigned short *)pr = htons((uint16_t)((*o & m) | (gu[e] & nm))); pr += 2; o++;
			}
		}
	}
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

/* BildOrt haengt nur von spielfeld und AnzeigeTitel ab: als Bitmap vorgemerkt, nur bei Änderung der Schlüssel neu berechnet */
static unsigned char BoBits[25][40]; static int BoSpielfeld = -1, BoTitel = -1;
static void BoNeu(int spielfeld)
{
	unsigned tx, ty;
	BoSpielfeld = spielfeld; BoTitel = AnzeigeTitel;
	for (ty = 0; ty < 25; ty++) for (tx = 0; tx < 40; tx++) BoBits[ty][tx] = (unsigned char)(spielfeld && BildOrt(tx, ty));
}

/* Hat sich der Boden (Feldnummer unter einem durchsichtigen Bild) seit dem letzten Durchgang geaendert?
   1: Boden wie gemerkt, Kachel darf uebersprungen werden; 0: neu zeichnen. Dieselbe Feldnummer wie zuletzt heißt dasselbe Bild
   (FelderSprite ändert sich nur beim Laden eines Spiels, und dann läuft FarbeLaden mit FarbeFreigeben). */
static int __attribute__((noinline)) BodenGleich(unsigned ty, unsigned tx, int spielfeld, int imFenster)
{
	unsigned f, j; uint16_t gb[16] __attribute__((aligned(4))); const uint16_t *g; uint32_t summe = 0;
	if (!(spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich)) return 1;
	f = SichtBereich[tx - 1][ty - 1].Feld;
	if (f == GrundFeld[ty][tx]) return 1;
	g = FelderSprite[f < MaxSprites ? f : 0];
	for (j = 0; j < 16; j++) { uint32_t w = *g++; summe += w; gb[j] = (uint16_t)w; }
	if (MerkSuchen(gb, summe) == Boden[ty][tx]) { GrundFeld[ty][tx] = f; return 1; }
	return 0;
}

/* Vollständiger Durchlauf einer Kachel: zeichnen, auch wenn die Art zum Bildort passt. Ausserhalb der warmen Schleife, damit dort Register frei bleiben.
   q und c (Kachel im Schwarzweiß-Bild und ihre Kopie) kommen Zeiger gesetzt vom Aufrufer, damit hier kein mulsl noetig ist. */
static void __attribute__((noinline)) KachelNeu(unsigned ty, unsigned tx, unsigned char *ps,
	const unsigned char *q, unsigned char *c, unsigned zeile, unsigned eb, int spielfeld, int imFenster, int bo, int gleich)
{
	uint16_t k[16] __attribute__((aligned(4))); const FarbEintrag *e = NULL, *unten = NULL, *altBoden; unsigned j;
	altBoden = Boden[ty][tx];
	Boden[ty][tx] = NULL;
	if (bo && TabZahl) {
		/* unveraenderte Kachel: gemerkter Eintrag (Inhalt -> Eintrag) direkt verwenden, sonst Schluessel bauen und suchen */
		if (gleich && EintragDa[ty][tx]) e = Eintrag[ty][tx];
		else {
			uint32_t summe = 0;
			const unsigned char *qj = q; uint16_t *kj = k; unsigned char *cj = c;
			if (gleich) {
				for (j = 0; j < 16; j++) { uint32_t w = BildWort(qj); kj[j] = (uint16_t)w; summe += w; qj += zeile; }
			}
			else {
				for (j = 0; j < 16; j++) {
					uint32_t w = BildWort(qj);
					kj[j] = (uint16_t)w; summe += w;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
					*(uint16_t *)(void *)cj = w;      /* dieselben Bytes wie das Bild, Wort fuer Wort */
#else
					cj[0] = (unsigned char)(w >> 8); cj[1] = (unsigned char)w;
#endif
					cj += 80; qj += zeile;
				}
			}
			e = MerkSuchen(k, summe);
			Eintrag[ty][tx] = e; EintragDa[ty][tx] = 1;
		}
	}
	else if (!gleich) {
		const unsigned char *qj = q; unsigned char *cj = c;
		for (j = 0; j < 16; j++) { cj[0] = qj[0]; cj[1] = qj[1]; qj += zeile; cj += 80; }
		EintragDa[ty][tx] = 0;              /* Kopie hat sich geaendert: gemerkter Eintrag ist ungueltig */
	}
	if (!e) {
		if (eb == 4) { Zweifarbig4(ps, FZ.zeile, q, zeile); Art[ty][tx] = 1; return; }
		if (eb == 8) { Zweifarbig8(ps, FZ.zeile, q, zeile); Art[ty][tx] = 1; return; }
		unsigned char kb[32];
		const unsigned char *qj = q; unsigned char *kj = kb;
		for (j = 0; j < 16; j++) { kj[0] = qj[0]; kj[1] = qj[1]; qj += zeile; kj += 2; }
		ZweifarbigZeichnen(ps, FZ.zeile, (int)eb, kb, 1, 0); Art[ty][tx] = 1; return;
	}
	Art[ty][tx] = 2;
	if (!e->durch) { if (eb == 4) PlanarZeichnen4(ps, FZ.zeile, e->planar); else if (eb == 8) PlanarZeichnen8(ps, FZ.zeile, e->planar); else PlanarZeichnen(ps, FZ.zeile, (int)eb, e->planar); return; }
	if (spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich) {
		unsigned f = SichtBereich[tx - 1][ty - 1].Feld;
		/* gleiche Feldnummer wie zuletzt: Boden wie gemerkt uebernehmen (GrundFeld und Boden werden zusammen gesetzt) */
		if (f == GrundFeld[ty][tx] && altBoden) unten = altBoden;
		else {
			uint16_t gb[16] __attribute__((aligned(4))); const uint16_t *g = FelderSprite[f < MaxSprites ? f : 0]; uint32_t summe = 0;
			for (j = 0; j < 16; j++) { uint32_t w = *g++; summe += w; gb[j] = (uint16_t)w; }
			unten = MerkSuchen(gb, summe);
			if (unten && unten->durch) unten = NULL;
			GrundFeld[ty][tx] = f;
		}
	}
	Boden[ty][tx] = unten;                  /* ohne Boden prüft der nächste Durchgang nicht nach */
	MischZeichnen(ps, FZ.zeile, (int)eb, e, unten, imFenster ? 0 : Grau);      /* ohne Boden: im Fenster auf weißem Papier, sonst auf Dunkelgrau */
}

/* Vergleicht die 16 Zeilen einer Kachel (je zwei Bytes) zwischen Schwarzweiß-Bild und Kopie; früher Abbruch.
   basis und zeile sind gerade (anzeige.h), darum gerade Adressen. */
static int KachelGleich(const unsigned char *q, const unsigned char *c, unsigned zw)
{
	unsigned j;
	const uint16_t *wq = (const uint16_t *)q, *wc = (const uint16_t *)c;
	for (j = 0; j < 16; j++, wq += zw, wc += 40) if (*wq != *wc) return 0;
	return 1;
}

/* Die Marken der Anzeigeteile (anzeige.h): was seit dem letzten Bild in das Schwarzweiß-Bild geschrieben wurde. */
unsigned char AnzeigeFaellig[25][40];
void AnzeigeAllesFaellig(void) { memset(AnzeigeFaellig, 1, sizeof AnzeigeFaellig); }

void FarbeZeichnen(const AnzeigeZiel *bild, int alles, int spielfeld)
{
	const LeinwandTyp *l = FensterLeinwand(); unsigned tx, ty, eb = (unsigned)FZ.ebenen;
	const unsigned char *bor;
	unsigned zw = bild->zeile >> 1;
	if (!FarbeAn) return;
	if (spielfeld != BoSpielfeld || AnzeigeTitel != BoTitel) BoNeu(spielfeld);
	if (alles) memset(Art, 0, sizeof Art);
	for (ty = 0; ty < 25; ty++) {
		const unsigned char *qr = bild->basis + ty * 16 * bild->zeile; unsigned char *ps = FZ.basis + ty * 16 * FZ.zeile;
		unsigned char *cp = &Kopie[ty * 16][0];
		const unsigned char *fae = AnzeigeFaellig[ty];
		bor = BoBits[ty];
		for (tx = 0; tx < 40; tx++, ps += 2 * eb) {
			unsigned art = Art[ty][tx];
			int imFenster = l && tx >= l->ox && tx < l->ox + l->b && ty >= l->oy && ty < l->oy + l->h;
			int bo = imFenster ? l->kachel[(tx - l->ox) * l->h + ty - l->oy].bank >= 0 : bor[tx];
			/* Verglichen wird nur, was ein Teil seit dem letzten Bild beschrieben hat (oder was ohnehin fällig ist); das Übrige steht wie in der Kopie. */
			int gleich = (art && !fae[tx]) || KachelGleich(qr + tx * 2, cp + tx * 2, zw);
#ifndef __MINT__
			/* Auf dem PC die Gegenprobe: eine geänderte Kachel ohne Marke wäre ein Teil, der in das Bild schreibt, ohne es zu melden. */
			if (art && !fae[tx] && !KachelGleich(qr + tx * 2, cp + tx * 2, zw)) { fprintf(stderr, "farbe_anzeige: Kachel %u,%u geaendert ohne Marke (KachelFaellig fehlt)\n", tx, ty); abort(); }
#endif
			if (art && art == (unsigned)bo + 1) {      /* (Art == 2) == (bo != 0) */
				/* durchsichtig auf dem Spielfeld: bei geaendertem Boden voll durchlaufen, sonst ueberspringen */
				if (gleich && (art != 2 || !Boden[ty][tx] || BodenGleich(ty, tx, spielfeld, imFenster))) continue;
			}
			KachelNeu(ty, tx, ps, qr + tx * 2, cp + tx * 2, bild->zeile, eb, spielfeld, imFenster, bo, gleich);
		}
	}
	memset(AnzeigeFaellig, 0, sizeof AnzeigeFaellig);
}
